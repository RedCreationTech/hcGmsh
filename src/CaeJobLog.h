#pragma once
#include "CaeJobLogStream.h"
#include <algorithm>
#include <QFile>
#include <QFileInfo>
#include <QPlainTextEdit>
#include <QTextCursor>

namespace gmp::monitor {

// Byte offsets address the file. Cursor positions count UTF-16 units after
// removing terminal colours and normalizing line endings.
class LogView : public QPlainTextEdit {
  struct Page {
    qint64 byte, character;
    bool continuation;
  };
  QList<Page> pages;
  QString fileName;
  int pageIndex = 0;

  static QString plain(QByteArray bytes) {
    auto text = QString::fromUtf8(bytes);
    if (!bytes.contains('\r') && !bytes.contains('\x1b'))
      return text;
    return cleanLog(std::move(text));
  }
  QString pageText(QFile &file, int index) const {
    if (index + 1 >= pages.size() || !file.seek(pages[index].byte))
      return {};
    return plain(file.read(pages[index + 1].byte - pages[index].byte));
  }

  // Prefer a whole line. If a single line fills the page, defer a split
  // UTF-8 code point, CRLF pair or incomplete ANSI colour sequence.
  static qsizetype boundary(const QByteArray &bytes) {
    if (bytes.size() <= pageBytes)
      return bytes.size();
    const auto newline = bytes.lastIndexOf('\n', pageBytes - 1);
    if (newline >= 0)
      return newline + 1;
    qsizetype end = pageBytes;
    while (end > 0 && (bytes[end] & 0xc0) == 0x80)
      --end;
    if (end == 0)
      return pageBytes; // malformed UTF-8 must still advance
    const auto escape = bytes.lastIndexOf('\x1b', end - 1);
    if (escape > 0 && (escape + 1 == end || bytes[escape + 1] == '[')) {
      auto i = escape + 2;
      while (i < end && ((bytes[i] >= '0' && bytes[i] <= '9') || bytes[i] == ';'))
        ++i;
      if (i >= end)
        return escape;
    }
    if (bytes[end - 1] == '\r' && bytes[end] == '\n')
      --end;
    return end;
  }

  // A diagnostic may itself span megabytes. Keep a single summary row
  // with context around each kind of marker. Its full text remains searchable
  // in the original log. Delay processing the tail until we have lookahead.
  struct LongLine {
    QString tail, excerpt;
    int found = 0;

    void append(QStringView part, bool last, QString &summary) {
      constexpr int context = 256;
      tail += part;
      const auto stop = last ? tail.size() : qMax(qsizetype(0), tail.size() - context);
      // Matrix/vector dumps commonly consist of long stretches of numbers.
      // All monitor keywords contain letters, so skip case folding those.
      static const QRegularExpression letter("[a-zA-Z]");
      if (letter.match(tail).hasMatch() && isMonitorRecord(tail)) {
        static const QStringList markers = {"Time Step", "Nonlinear |R|", "Solve Converged!",
            "DIVERGED", "did not converge", "error", "fail", "status=Crash", "warn"};
        QList<qsizetype> hits;
        for (int i = 0; i < markers.size(); ++i) {
          if (found & (1 << i))
            continue;
          const auto pos = tail.indexOf(markers[i], 0, Qt::CaseInsensitive);
          if (pos >= 0 && pos < stop) {
            found |= 1 << i;
            hits.append(pos);
          }
        }
        std::sort(hits.begin(), hits.end());
        qsizetype copied = 0;
        for (auto hit : hits) {
          auto begin = qMax(copied, hit - 64);
          auto end = qMin(tail.size(), hit + context);
          if (begin > 0 && begin < tail.size() && tail.at(begin).isLowSurrogate())
            --begin;
          if (end < tail.size() && tail.at(end).isLowSurrogate())
            ++end;
          if (begin > copied || (!excerpt.isEmpty() && !copied))
            excerpt += " … ";
          excerpt += QStringView(tail).mid(begin, end - begin);
          copied = end;
        }
      }
      if (last) {
        if (!excerpt.isEmpty())
          summary += excerpt + " …\n";
        *this = {};
      } else {
        tail = tail.mid(stop > 0 && tail.at(stop).isLowSurrogate() ? stop - 1 : stop);
      }
    }
  };

  static QString scan(const QString &path, QList<Page> *index) {
    QFile file(path);
    if (path.isEmpty() || !QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly))
      return {};
    if (index)
      index->append({0, 0, false});
    QString summary;
    LongLine line;
    qint64 characters = 0;
    bool continued = false;
    while (!file.atEnd()) {
      auto bytes = file.read(pageBytes + 1);
      if (bytes.isEmpty())
        break;
      const auto n = boundary(bytes);
      if (n < bytes.size() && !file.seek(file.pos() - bytes.size() + n))
        break;
      bytes.truncate(n);
      const auto text = plain(bytes);
      characters += text.size();
      qsizetype start = 0;
      while (start < text.size()) {
        const auto nl = text.indexOf('\n', start);
        const bool complete = nl >= 0 || file.atEnd();
        const auto part = QStringView(text).mid(start, nl < 0 ? -1 : nl - start);
        if (continued || !complete)
          line.append(part, complete, summary);
        else if (isMonitorRecord(part)) {
          summary += part;
          summary += '\n';
        }
        continued = !complete;
        if (nl < 0)
          break;
        start = nl + 1;
      }
      if (index)
        index->append({file.pos(), characters, continued});
    }
    if (file.error() != QFileDevice::NoError && index)
      index->clear();
    return summary;
  }

public:
  static constexpr int pageBytes = 32 * 1024;
  int pageCount() const { return qMax(1, int(pages.size()) - 1); }
  int page() const { return pageIndex; }
  bool continuedLine() const { return !pages.isEmpty() && pages[pageIndex].continuation; }

  static QString indexLog(const QString &path) { return scan(path, nullptr); }

  QString load(const QString &path, bool atEnd = true) {
    fileName = path;
    pages.clear();
    pageIndex = 0;
    auto summary = scan(path, &pages);
    if (pages.isEmpty())
      setPlainText("暂无对应文件");
    else if (pages.size() == 1)
      clear();
    else
      showPage(atEnd ? pageCount() - 1 : 0, atEnd);
    return summary;
  }

  void showPage(int index, bool atEnd = false) {
    if (index < 0 || index >= pageCount() || pages.size() < 2)
      return;
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly))
      return;
    pageIndex = index;
    setPlainText(pageText(file, index));
    moveCursor(atEnd ? QTextCursor::End : QTextCursor::Start);
  }

  bool search(const QString &term, bool backward, Qt::CaseSensitivity cs) {
    if (term.isEmpty())
      return false;
    const int count = pageCount();
    const auto cursor = textCursor();
    const bool disk = pages.size() > 1;
    QFile file(fileName);
    if (disk && !file.open(QIODevice::ReadOnly))
      return false;
    const qint64 origin = (disk ? pages[pageIndex].character : 0) +
                          (backward ? cursor.selectionStart() : cursor.selectionEnd());
    // A match belongs to the page where it starts. Look ahead by at most
    // term.size()-1 characters so it can never be reported by two pages.
    for (int pass = 0; pass <= count; ++pass) {
      const int index = (pageIndex + (backward ? -pass : pass) + count) % count;
      const bool wrapped = pass && (backward ? index >= pageIndex : index <= pageIndex);
      const qint64 offset = disk ? pages[index].character : 0;
      auto text = disk ? pageText(file, index) : toPlainText();
      const qsizetype length = text.size();
      if (!length)
        continue;
      // Don't read and decode a neighbouring page just to reject a match
      // that cannot start in this page's final characters.
      const auto suffix = QStringView(text).right(qMin(length, term.size() - 1));
      if (term.front().isHighSurrogate() || suffix.contains(term.front(), cs)) {
        for (int i = index + 1; i < count && pages[i].continuation &&
             text.size() < length + term.size() - 1; ++i)
          text += pageText(file, i).left(length + term.size() - 1 - text.size());
      }
      qsizetype pos;
      if (backward) {
        const auto before = wrapped ? text.size() : qMin<qint64>(text.size(), origin - offset);
        pos = before < term.size() ? -1 : text.lastIndexOf(term, before - term.size(), cs);
      } else {
        const auto from = wrapped ? 0 : qMax<qint64>(0, origin - offset);
        pos = text.indexOf(term, from, cs);
      }
      if (pos < 0)
        continue;
      if (disk) {
        pageIndex = index;
        text.truncate(qMax(length, pos + term.size()));
        if (toPlainText() != text)
          setPlainText(text);
      }
      auto hit = textCursor();
      hit.setPosition(int(pos));
      hit.setPosition(int(pos + term.size()), QTextCursor::KeepAnchor);
      setTextCursor(hit);
      centerCursor();
      setFocus();
      return true;
    }
    return false;
  }
};
} // namespace gmp::monitor
