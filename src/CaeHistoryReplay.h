#pragma once
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QSet>
#include <QTemporaryFile>
#include <cmath>

namespace gmp::history {
struct Replay {
  QString path;
  QJsonArray times;
};

// A torn checkpoint can leave a converged CSV row ahead of the restart
// state. MPI reductions can change its low digits on recomputation. Use the
// new row only at a recorded append offset and exactly the same time.
inline Replay afterReplay(const QString &path, const QJsonArray &positions) {
  const Replay original{path, {}};
  if (positions.isEmpty())
    return original;
  QFile raw(path);
  if (!raw.open(QIODevice::ReadOnly))
    return original;
  QSet<qint64> boundaries;
  const auto size = raw.size();
  for (const auto &value : positions) {
    const auto offset = value.toInteger();
    if (offset > 0 && offset < size)
      boundaries.insert(offset);
  }
  if (boundaries.isEmpty())
    return original;
  const auto header = raw.readLine();
  if (!header.startsWith("time,"))
    return original;
  const auto columns = header.count(',') + 1;
  QTemporaryFile copy(QFileInfo(path).absoluteDir().filePath("recovered-XXXXXX.csv"));
  if (!copy.open() || copy.write(header) != header.size())
    return original;
  QByteArray pending;
  double last = 0;
  QJsonArray replaced;
  while (!raw.atEnd()) {
    const bool boundary = boundaries.contains(raw.pos());
    const auto line = raw.readLine();
    const auto fields = line.split(',');
    if (fields.size() != columns)
      return original;
    bool ok;
    const double time = fields.first().toDouble(&ok);
    if (!ok || !std::isfinite(time))
      return original;
    if (!pending.isEmpty() && time <= last) {
      if (!boundary || time != last)
        return original;
      for (const auto &field : fields) {
        const auto value = field.toDouble(&ok);
        if (!ok || !std::isfinite(value))
          return original;
      }
      replaced.append(time);
    } else if (copy.write(pending) != pending.size()) {
      return original;
    }
    pending = line;
    last = time;
  }
  if (replaced.isEmpty() || raw.error() != QFileDevice::NoError ||
      copy.write(pending) != pending.size() || !copy.flush())
    return original;
  copy.setAutoRemove(false);
  return {copy.fileName(), replaced};
}
} // namespace gmp::history
