#pragma once
#include <QFile>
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

  // Commit only a verifiable overlap. A reply may end midway through a line
  // even though the service always adds a trailing newline.
  bool accept(QString reply) {
    auto text = cleanLog(std::move(reply));
    if (text.endsWith('\n'))
      text.chop(1);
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
