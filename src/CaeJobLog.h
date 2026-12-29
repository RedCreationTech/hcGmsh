#pragma once
#include <QFile>
#include <QFileInfo>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QTextCursor>

namespace gmp::monitor {

// Keep complete lines together so UTF-8, solver stamps and search hits are
// never split at a page boundary. Only the visible page is a Qt document.
class LogView : public QPlainTextEdit {
  QList<qint64> offsets;
  QString fileName;
  int pageIndex = 0;

  static QString plain(QByteArray bytes) {
    static const QRegularExpression ansi("\x1b\\[[0-9;]*m");
    return QString::fromUtf8(bytes).remove(ansi).replace("\r\n", "\n").replace('\r', '\n');
  }
  QString pageText(int index) const {
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly) || !file.seek(offsets[index]))
      return {};
    return plain(file.read(offsets[index + 1] - offsets[index]));
  }

public:
  int pageCount() const { return qMax(1, int(offsets.size()) - 1); }
  int page() const { return pageIndex; }

  // Collect progress and diagnostics from the entire file, including earlier
  // recovery attempts. Ordinary console output stays on disk.
  static QString indexLog(const QString &path, QList<qint64> *pages = nullptr) {
    QFile file(path);
    if (path.isEmpty() || !QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly))
      return {};
    if (pages)
      pages->append(0);
    QString summary;
    while (!file.atEnd()) {
      auto bytes = file.read(256 * 1024);
      if (bytes.isEmpty())
        break;
      if (!bytes.endsWith('\n') && !file.atEnd())
        bytes += file.readLine();
      if (pages)
        pages->append(file.pos());
      const auto text = plain(bytes);
      for (const auto line : QStringView(text).split('\n')) {
        if (line.contains(u"Time Step", Qt::CaseInsensitive) ||
            line.contains(u"Nonlinear |R|") || line.contains(u"Solve Converged!") ||
            line.contains(u"DIVERGED") || line.contains(u"did not converge", Qt::CaseInsensitive) ||
            line.contains(u"error", Qt::CaseInsensitive) || line.contains(u"fail", Qt::CaseInsensitive) ||
            line.contains(u"status=Crash") || line.contains(u"warn", Qt::CaseInsensitive)) {
          summary += line;
          summary += '\n';
        }
      }
    }
    if (file.error() != QFileDevice::NoError && pages)
      pages->clear();
    return summary;
  }

  QString load(const QString &path, bool atEnd = true) {
    fileName = path;
    offsets.clear();
    pageIndex = 0;
    auto summary = indexLog(path, &offsets);
    if (offsets.isEmpty())
      setPlainText("暂无对应文件");
    else if (offsets.size() == 1)
      clear();
    else
      showPage(atEnd ? pageCount() - 1 : 0, atEnd);
    return summary;
  }

  void showPage(int index, bool atEnd = false) {
    if (index < 0 || index >= pageCount() || offsets.size() < 2)
      return;
    pageIndex = index;
    setPlainText(pageText(index));
    moveCursor(atEnd ? QTextCursor::End : QTextCursor::Start);
  }

  bool search(const QString &term, bool backward, Qt::CaseSensitivity cs) {
    if (term.isEmpty())
      return false;
    const int count = pageCount();
    const auto cursor = textCursor();
    // Search the remaining text, then other pages, then wrap once.
    for (int pass = 0; pass <= count; ++pass) {
      const int index = (pageIndex + (backward ? -pass : pass) + count) % count;
      const auto text = index == pageIndex ? toPlainText() : pageText(index);
      qsizetype pos;
      if (backward) {
        const auto before = pass == 0 ? cursor.selectionStart() : text.size();
        pos = before < term.size() ? -1 : text.lastIndexOf(term, before - term.size(), cs);
      } else {
        pos = text.indexOf(term, pass == 0 ? cursor.selectionEnd() : 0, cs);
      }
      if (pos < 0)
        continue;
      if (index != pageIndex) {
        pageIndex = index;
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
