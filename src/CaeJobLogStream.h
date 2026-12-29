#pragma once
#include <QFile>
#include <QDir>
#include <QSaveFile>
#include <QRegularExpression>
#include <QStringList>
#include <utility>

namespace gmp::monitor {

inline QString cleanLog(QString text) {
  static const QRegularExpression ansi("\x1b\\[[0-9;]*m");
  return text.remove(ansi).replace("\r\n", "\n").replace('\r', '\n');
}

inline bool isMonitorRecord(QStringView line) {
  return line.contains(u"Time Step", Qt::CaseInsensitive) ||
         line.contains(u"Nonlinear |R|") || line.contains(u"Solve Converged!") ||
         line.contains(u"DIVERGED") || line.contains(u"did not converge", Qt::CaseInsensitive) ||
         line.contains(u"error", Qt::CaseInsensitive) || line.contains(u"fail", Qt::CaseInsensitive) ||
         line.contains(u"status=Crash") || line.contains(u"warn", Qt::CaseInsensitive);
}

// LIMS returns text without a byte offset. Keep the raw tail for display and
// only the progress/diagnostic lines that have scrolled out of it for parsing.
class LogStream {
  QString prefix;
  QStringList window;

  static void retain(QString &out, const QString &line) {
    if (isMonitorRecord(line)) {
      out += line;
      out += '\n';
    }
  }

public:
  static constexpr int limit = 2000;
  QString visible() const { return window.join('\n'); }
  QString records() const { return prefix + visible(); }

  // A local monitor snapshot is not a solver log. Bind it to this job,
  // keep the raw window separate from the compact history, and reject torn
  // files before replacing the last known progress.
  static QString monitorPath(const QDir &folder, const QString &id) {
    static const QRegularExpression safeId("^[A-Za-z0-9_-]{1,120}$");
    return safeId.match(id).hasMatch() ? folder.filePath("gmp-monitor-" + id + ".log") : QString();
  }

  QString saveMonitor(const QDir &folder, const QString &id) const {
    const auto path = monitorPath(folder, id);
    if (path.isEmpty() || window.isEmpty() || visible().isEmpty())
      return {};
    QSaveFile file(path);
    const auto history = prefix.toUtf8(), tail = visible().toUtf8();
    const auto header = "GMP-ISE monitor " + id.toUtf8() + "\n" +
                        QByteArray::number(history.size()) + " " + QByteArray::number(tail.size()) + "\n";
    if (!file.open(QIODevice::WriteOnly) || file.write(header) != header.size() ||
        file.write(history) != history.size() || file.write(tail) != tail.size() || !file.commit())
      return {};
    return path;
  }

  bool loadMonitor(const QString &path, const QString &id) {
    QFile file(path);
    if (path.isEmpty() || id.isEmpty() || !file.open(QIODevice::ReadOnly) ||
        file.readLine(256) != "GMP-ISE monitor " + id.toUtf8() + "\n")
      return false;
    const auto sizes = file.readLine(64).trimmed().split(' ');
    if (sizes.size() != 2)
      return false;
    bool ok = false;
    const auto n = sizes[0].toLongLong(&ok);
    const auto m = sizes[1].toLongLong();
    if (!ok || n < 0 || m <= 0 || file.size() - file.pos() - n != m)
      return false;
    const auto history = file.read(n), tail = file.read(m);
    if (history.size() != n || tail.size() != m)
      return false;
    const auto lines = QString::fromUtf8(tail).split('\n');
    if (lines.size() > limit)
      return false;
    prefix = QString::fromUtf8(history);
    window = lines;
    return true;
  }

  // Commit only a verifiable overlap. A reply may end midway through a line
  // even though the service always adds a trailing newline.
  bool accept(QString reply) {
    auto text = cleanLog(std::move(reply));
    if (text.endsWith('\n'))
      text.chop(1);
    if (text.isEmpty() && !window.isEmpty())
      return false;
    auto lines = text.split('\n');
    if (lines.size() < limit) {
      prefix.clear();
      window = std::move(lines);
      return true;
    }
    if (lines == window)
      return true;
    // Do not align on repeated residuals or blank lines. Match a unique
    // solver stamp and verify the complete overlap on both sides of it.
    for (qsizetype i = window.size() - 2; i >= 0; --i) {
      const auto &stamp = window[i];
      if (!stamp.contains("Time Step", Qt::CaseInsensitive))
        continue;
      const auto j = lines.indexOf(stamp);
      if (j < 0 || j > i || j != lines.lastIndexOf(stamp) || window.count(stamp) != 1)
        continue;
      const auto shift = i - j;
      for (auto k = shift; k < window.size(); ++k) {
        if (k == window.size() - 1 && lines[k - shift].startsWith(window[k]))
          break;
        if (lines[k - shift] != window[k])
          return false;
      }
      for (qsizetype k = 0; k < shift; ++k)
        retain(prefix, window[k]);
      window = std::move(lines);
      return true;
    }
    return false;
  }

  // Joining a running job or losing more than one window requires a fresh
  // snapshot. Replace the cache atomically, without appending a second copy.
  bool restore(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
      return false;
    LogStream fresh;
    while (!file.atEnd()) {
      auto line = cleanLog(QString::fromUtf8(file.readLine()));
      if (line.endsWith('\n'))
        line.chop(1);
      for (const auto &part : line.split('\n')) {
        fresh.window.append(part);
        if (fresh.window.size() > limit)
          retain(fresh.prefix, fresh.window.takeFirst());
      }
    }
    if (file.error() != QFileDevice::NoError || fresh.window.size() < limit)
      return false;
    *this = std::move(fresh);
    return true;
  }
};
} // namespace gmp::monitor
