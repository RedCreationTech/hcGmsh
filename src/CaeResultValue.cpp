#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeResultValue.h"
#include "CaeOdbReader.h"
#include <QBitArray>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtEndian>
#include <cmath>
#include <limits>

namespace gmp::resultValue {
namespace {
struct Spread {
  double low = std::numeric_limits<double>::infinity(), high = -low;
  double sum = 0;
  int count = 0;
  void add(double x) {
    low = std::min(low, x);
    high = std::max(high, x);
    sum += x;
    ++count;
  }
  double range() const { return high - low; }
};
struct Rule {
  QString field;
  bool nodes;
  int mode, component;
  double min, max;
  bool parse(const QString &key) {
    if (!key.startsWith("R:"))
      return false;
    const auto spec = QJsonDocument::fromJson(key.mid(2).toUtf8()).object();
    field = spec["field"].toString();
    nodes = spec["nodes"].toBool();
    mode = spec["mode"].toInt(-1);
    component = spec["component"].toInt(-2);
    min = spec["min"].toDouble();
    max = spec["max"].toDouble();
    return (field.startsWith("P:") || field.startsWith("C:")) &&
           field.size() > 2 && spec["nodes"].isBool() && mode >= 0 &&
           mode <= 3 && component >= -1 && spec["min"].isDouble() &&
           spec["max"].isDouble() && (mode >= 2 || min <= max);
  }
  bool accepts(double x) const {
    if (mode == 0)
      return min <= x && x <= max;
    if (mode == 1)
      return x < min || x > max;
    return mode == 2 ? x > min : x < max;
  }
};
bool readValues(QFile &input, qint64 offset, qsizetype size,
                QVector<double> &data) {
  if (offset < 0 || !input.seek(offset) || size <= 0 ||
      size > (input.size() - offset) / 8)
    return false;
  data.resize(size);
  if (input.read(reinterpret_cast<char *>(data.data()), size * 8) != size * 8)
    return false;
  qFromBigEndian<quint64>(data.data(), size, data.data());
  return true;
}
bool readIds(QFile &file, const QJsonArray &info, qsizetype size,
             quint32 *ids) {
  if (size <= 0 || !file.seek(info.at(0).toInteger(-1)) ||
      file.read(reinterpret_cast<char *>(ids), 4 * size) != 4 * size)
    return false;
  qFromBigEndian<quint32>(ids, size, ids);
  return true;
}
} // namespace

// A saved expression may be evaluated on a different frame or with a
// different visible subset. Its implicit nodes must come from its own cells.
bool connectedNodes(const CaeOdbReader &odb, const QSet<QString> &elements,
                    QSet<QString> &members) {
  const auto &mesh = odb.elements;
  auto labels = mesh["node_labels"].toArray(),
       owners = mesh["node_owners"].toArray(), cells = mesh["labels"].toArray(),
       links = mesh["connectivity"].toArray();
  auto blocks = odb.params["block_instances"].toStringList();
  QFile file(odb.directory.filePath("fields.e"));
  if (labels.size() != owners.size() || cells.size() != blocks.size() ||
      links.size() != blocks.size() || !file.open(QIODevice::ReadOnly))
    return false;
  qsizetype count = 0;
  for (auto part : labels)
    count += part.toArray().size();
  QBitArray marked(count);
  for (int b = 0; b < blocks.size(); ++b) {
    auto info = links.at(b).toArray(), rows = cells.at(b).toArray();
    int width = info.at(1).toInt();
    if (width <= 0)
      return false;
    QVector<quint32> ids(rows.size() * width);
    if (!readIds(file, info, ids.size(), ids.data()))
      return false;
    bool whole = elements.contains("I:" + blocks[b]);
    qsizetype pos = 0;
    for (auto label : rows) {
      if (whole || elements.contains("E:" + QString::number(label.toInt()) +
                                     ":" + blocks[b])) {
        for (int j = 0; j < width; ++j) {
          auto node = ids[pos + j] - 1;
          if (node >= count)
            return false;
          marked.setBit(node);
        }
      }
      pos += width;
    }
  }
  qsizetype i = 0;
  for (int b = 0; b < labels.size(); ++b)
    for (auto label : labels.at(b).toArray())
      if (marked.testBit(i++))
        members.insert("N:" + QString::number(label.toInt()) + ":" +
                       owners.at(b).toString());
  return true;
}

bool valid(const QString &key) { return Rule{}.parse(key); }

// Work from the unfiltered frame, including hidden and orphan nodes. Element
// values are in the original ODB connectivity order before VTK surface
// extraction.
bool evaluate(const CaeOdbReader &odb, const QString &key, int frame,
              const Options &options, QSet<QString> &members) {
  Rule rule;
  if (!rule.parse(key))
    return false;
  const auto &mesh = odb.elements;
  const auto variable = mesh["value_fields"].toObject()[rule.field].toObject();
  const auto offset = variable["offsets"].toArray().at(frame).toInteger(-1);
  if (offset < 0)
    return false;
  const bool point = rule.field.startsWith("P:");
  const auto labels = mesh["node_labels"].toArray();
  const auto owners = mesh["node_owners"].toArray();
  const auto cells = mesh["labels"].toArray();
  const auto blocks = odb.params["block_instances"].toStringList();
  const auto connectivity = mesh["connectivity"].toArray();
  if (labels.size() != owners.size() || cells.size() != blocks.size() ||
      cells.size() != connectivity.size())
    return false;
  qsizetype count = 0, total = 0;
  for (auto part : labels)
    count += part.toArray().size();
  for (int i = 0; i < cells.size(); ++i)
    total += cells.at(i).toArray().size() *
             qsizetype(connectivity.at(i).toArray().at(1).toInt());
  QFile file(odb.directory.filePath("fields.e")),
      extra(odb.directory.filePath("fields.contributions"));
  if (!file.open(QIODevice::ReadOnly) ||
      (!point && !extra.open(QIODevice::ReadOnly)))
    return false;
  auto &input = point ? file : extra;
  auto components = variable["labels"].toArray();
  int width = std::max(1, int(components.size()));
  const qsizetype n = point ? count : total;
  QVector<double> values, next;
  if (rule.component >= width)
    return false;
  if (rule.component >= 0) {
    if (!readValues(input, offset + 8LL * rule.component * n, n, values))
      return false;
  } else {
    if (!variable["vector"].toBool() || !readValues(input, offset, n, values))
      return false;
    for (int j = 1; j < width; ++j) {
      if (!readValues(input, offset + 8LL * j * n, n, next))
        return false;
      for (qsizetype k = 0; k < n; ++k)
        values[k] = std::hypot(values[k], next[k]);
    }
  }
  QBitArray matched(count);
  if (rule.nodes && point) {
    for (qsizetype i = 0; i < count; ++i)
      if (rule.accepts(values[i]))
        matched.setBit(i);
  } else {
    // Group contributions by incident node and averaging region. Never merge
    // nodes just because they share a label or the same spatial position.
    QHash<QString, QHash<int, int>> assignments;
    if (!point && options.boundaries) {
      const auto sections = mesh["sections"].toObject();
      int region = 0;
      for (auto it = sections.begin(); it != sections.end(); ++it) {
        const auto parts = it.value().toObject();
        for (auto part = parts.begin(); part != parts.end(); ++part) {
          ++region;
          auto &dest = assignments[part.key()];
          for (auto label : part.value().toArray())
            dest[label.toInt()] = region;
        }
      }
    }
    QVector<quint32> ids(total);
    QVector<int> regions;
    QHash<int, Spread> ranges;
    QHash<quint64, Spread> contributions;
    const bool average = !point && options.average && options.threshold > 0;
    qsizetype pos = 0;
    for (int b = 0; b < cells.size(); ++b) {
      const auto info = connectivity.at(b).toArray();
      const auto rows = cells.at(b).toArray();
      const int width = info.at(1).toInt();
      auto size = rows.size() * width;
      if (!readIds(file, info, size, ids.data() + pos))
        return false;
      const auto regionMap = assignments.value(blocks[b]);
      for (auto label : rows) {
        const int region =
            options.boundaries ? regionMap.value(label.toInt(), 0) : 0;
        regions.append(region);
        for (int j = 0; j < width; ++j, ++pos) {
          auto node = --ids[pos];
          if (node >= count)
            return false;
          if (average) {
            ranges[region].add(values[pos]);
            contributions[(quint64(region) << 32) | node].add(values[pos]);
          }
        }
      }
    }
    pos = 0;
    int index = 0;
    for (int b = 0; b < cells.size(); ++b) {
      const int width = connectivity.at(b).toArray().at(1).toInt();
      for (auto label : cells.at(b).toArray()) {
        bool hit = false;
        const int region = regions.at(index++);
        for (int j = 0; j < width; ++j, ++pos) {
          auto node = ids.at(pos);
          double x = values[point ? qsizetype(node) : pos];
          if (average) {
            auto stats = contributions.value((quint64(region) << 32) | node);
            if (options.threshold == 100 || stats.range() == 0 ||
                100 * stats.range() <
                    options.threshold * ranges.value(region).range())
              x = stats.sum / stats.count;
          }
          if (rule.accepts(x)) {
            hit = true;
            matched.setBit(node);
          }
        }
        if (hit && !rule.nodes)
          members.insert("E:" + QString::number(label.toInt()) + ":" +
                         blocks[b]);
      }
    }
  }
  if (rule.nodes) {
    qsizetype i = 0;
    for (int b = 0; b < labels.size(); ++b) {
      auto owner = owners.at(b).toString();
      for (auto label : labels.at(b).toArray())
        if (matched.testBit(i++))
          members.insert("N:" + QString::number(label.toInt()) + ":" + owner);
    }
  }
  return true;
}
} // namespace gmp::resultValue
#endif
