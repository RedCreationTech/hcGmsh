#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeComplexField.h"
#include "CaeComplexValue.h"
#include "CaeNodalProbe.h"
#include "CaeOdbReader.h"
#include "CaeResultProjection.h"
#include <QBitArray>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtEndian>
#include <cmath>
#include <functional>
#include <limits>
#include <vtkMath.h>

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
// Each row of R is a local axis in world coordinates. Expressing all
// contributions in world axes before taking their mean is equivalent to
// averaging in a common local basis for rotation-invariant scalars.
Tensor transform(const Tensor &t, const double r[3][3], bool toWorld) {
  const double a[3][3] = {
      {t[0], t[3], t[4]}, {t[3], t[1], t[5]}, {t[4], t[5], t[2]}};
  double rt[3][3], tmp[3][3], b[3][3];
  vtkMath::Transpose3x3(r, rt);
  vtkMath::Multiply3x3(toWorld ? rt : r, a, tmp);
  vtkMath::Multiply3x3(tmp, toWorld ? r : rt, b);
  return {b[0][0], b[1][1], b[2][2], b[0][1], b[0][2], b[1][2]};
}
struct NodalMean {
  Tensor sum{}, imaginary{};
  double scalar = 0;
  double basis[3][3]{};
  int count = 0;
  void add(const Tensor &value, const Tensor &imag) {
    for (int j = 0; j < 6; ++j) {
      sum[j] += value[j];
      imaginary[j] += imag[j];
    }
    ++count;
  }
  Tensor mean(bool imag = false) const {
    auto out = imag ? imaginary : sum;
    for (auto &v : out)
      v /= count;
    return out;
  }
};
struct Rule {
  QString field;
  bool nodes;
  int mode, component, scalar = -1;
  double min, max;
  bool parse(const QString &key) {
    if (!key.startsWith("R:"))
      return false;
    const auto spec = QJsonDocument::fromJson(key.mid(2).toUtf8()).object();
    field = spec["field"].toString();
    nodes = spec["nodes"].toBool();
    mode = spec["mode"].toInt(-1);
    component = spec["component"].toInt(-3);
    if (component == -2) {
      for (int i = 0; i < int(std::size(invariants)); ++i)
        if (spec["invariant"].toString() == QLatin1String(invariants[i]))
          scalar = i;
      if (scalar < 0)
        return false;
    } else if (spec.contains("invariant"))
      return false;
    min = spec["min"].toDouble();
    max = spec["max"].toDouble();
    return (field.startsWith("P:") || field.startsWith("C:")) &&
           field.size() > 2 && spec["nodes"].isBool() && mode >= 0 &&
           mode <= 3 && component >= -2 && spec["min"].isDouble() &&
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
using Point = SessionFrame::Point;
using Columns = std::array<QVector<double>, 6>;
bool basisAt(const Columns &axes, qsizetype i, tensor::Basis &basis) {
  for (int j = 0; j < 6; ++j)
    basis[j / 3][j % 3] = axes[j][i];
  if (!vtkMath::Normalize(basis[0].data()))
    return false;
  vtkMath::Cross(basis[0].data(), basis[1].data(), basis[2].data());
  if (!vtkMath::Normalize(basis[2].data()))
    return false;
  vtkMath::Cross(basis[2].data(), basis[0].data(), basis[1].data());
  return true;
}

// Geometry contains only the current display group. Use the same datum
// but recover positions and preprocessing axes by the original node row.
struct Directions {
  Columns axes;
  std::array<QVector<double>, 3> coords, displacement;
  bool load(QFile &file, const QJsonObject &mesh, int frame, qsizetype count,
            const ComplexGeometry &g, bool point, bool angular) {
    if (point && g.nodal) {
      auto offsets = mesh["direction_offsets"].toArray();
      if (!offsets.isEmpty()) {
        auto loc = offsets.at(frame).toInteger(-1);
        if (loc < 0)
          return false;
        for (int j = 0; j < 6; ++j)
          if (!readValues(file, loc + 8LL * j * count, count, axes[j]))
            return false;
      }
    }
    if (g.space || angular || (point && g.correction)) {
      auto offsets = mesh["coordinate_offsets"].toArray();
      for (int j = 0; j < 3; ++j)
        if (!readValues(file, offsets.at(j).toInteger(-1), count, coords[j]))
          return false;
      const auto u = mesh["value_fields"].toObject()["P:U"].toObject();
      if (g.space && g.space->deformed && u["vector"].toBool() &&
          !u["complex"].toBool()) {
        auto loc = u["offsets"].toArray().at(frame).toInteger(-1);
        if (loc < 0)
          return false;
        for (int j = 0; j < 3; ++j)
          if (!readValues(file, loc + 8LL * j * count, count, displacement[j]))
            return false;
      }
    }
    return true;
  }
  bool at(const ComplexGeometry &g, qsizetype i, Point &p,
          tensor::Basis &basis) const {
    basis = g.displayAxes.value_or(tensor::globalAxes);
    if (!axes[0].empty())
      return basisAt(axes, i, basis);
    if (!coords[0].empty())
      for (int j = 0; j < 3; ++j)
        p[j] = coords[j][i];
    if (g.space) {
      auto location = p;
      if (!displacement[0].empty())
        for (int j = 0; j < 3; ++j)
          location[j] += displacement[j][i];
      basis = g.space->at(location.data());
    }
    return true;
  }
};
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
using Sink = std::function<void(qsizetype, int, int, bool, double)>;
static bool compute(const CaeOdbReader &odb, const Rule &rule, int frame,
                    const Options &options, history::NumericForm form,
                    const ComplexGeometry *geometry, QSet<QString> &members,
                    const Sink &sink = {},
                    const QSet<QString> *displayed = nullptr) {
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
  const bool average =
      !point && options.average && (options.after || options.threshold > 0);
  const bool isTensor = variable["tensor"].toBool();
  const bool engineering = variable["engineering"].toBool();
  const bool paired = variable["complex"].toBool();
  if (!paired)
    form = {};
  if (rule.component < 0 && form.mode == history::NumericForm::Phase)
    return false;
  const bool meanFirst =
      average && options.after && (paired || isTensor || rule.component == -1);
  if (rule.component >= width ||
      (rule.component == -1 && !variable["vector"].toBool()) ||
      (rule.scalar >= 0 &&
       (!isTensor || !variable["invariants"].toArray().contains(
                         QString::fromLatin1(invariants[rule.scalar])))))
    return false;

  QVector<double> values;
  const int stride = variable["vector"].toBool() ? 3 : width;
  auto readPair = [&](int index, QVector<double> &re, QVector<double> &im) {
    return readValues(input, offset + 8LL * index * n, n, re) &&
           (!paired ||
            readValues(input, offset + 8LL * (index + stride) * n, n, im));
  };
  std::array<QVector<double>, 6> real, imag, axes;
  int physical = -1;
  auto sample = [&](qsizetype k, bool imaginary) {
    Tensor t{};
    if (!imaginary || paired) {
      const auto &data = imaginary ? imag : real;
      for (int j = 0; j < width; ++j)
        t[j] = data[j][k] * (engineering && j >= 3 ? .5 : 1.);
    }
    return t;
  };
  const bool angular = geometry && point && !paired &&
                       !geometry->angularName.isEmpty() &&
                       (rule.field == "P:U" || rule.field == "P:COORD");
  const bool project = geometry && rule.component >= 0 &&
                       (isTensor || variable["vector"].toBool()) &&
                       ((point && (isTensor || geometry->nodal || angular)) ||
                        geometry->displayAxes);
  const bool direct = meanFirst && !project && !isTensor && rule.component >= 0;
  if (direct) {
    if (!readPair(rule.component, real[0], imag[0]))
      return false;
    physical = 0;
    width = 1;
  } else if (!project && rule.component >= 0 && !meanFirst) {
    QVector<double> other;
    if (!readPair(rule.component, values, other))
      return false;
    if (paired)
      for (qsizetype k = 0; k < n; ++k) {
        values[k] = form.value({values[k], other[k]});
        if (!std::isfinite(values[k]))
          return false;
      }
  } else {
    auto order = variable["order"].toArray();
    if (isTensor ? width != 6 || order.size() != 6 : width > 3)
      return false;
    for (int j = 0; j < width; ++j) {
      int index = isTensor ? order.at(j).toInt(-1) : j;
      if (index < 0 || index >= width || !readPair(index, real[j], imag[j]))
        return false;
      if (index == rule.component)
        physical = j;
      if (isTensor && (meanFirst || project) &&
          !readValues(input, offset + 8LL * ((paired ? 12 : 6) + j) * n, n,
                      axes[j]))
        return false;
    }
    if (rule.component >= 0 && physical < 0)
      return false;
    if (project) {
      const auto &g = *geometry;
      Directions directions;
      if (!directions.load(file, mesh, frame, count, g, point, angular))
        return false;
      const auto &polar = g.angularSpace;
      // No meaningful angular values for a collinear frame. Return a
      // valid empty operand so the plot never retains the previous step.
      if (angular && !polar)
        return true;
      QVector<quint32> nodes;
      if (!point && g.space) {
        nodes.resize(total);
        qsizetype at = 0;
        for (int b = 0; b < cells.size(); ++b) {
          auto info = connectivity.at(b).toArray();
          auto length = cells.at(b).toArray().size() * info.at(1).toInt();
          if (!readIds(file, info, length, nodes.data() + at))
            return false;
          at += length;
        }
      }
      if (!meanFirst)
        values.resize(n);
      for (qsizetype k = 0; k < n; ++k) {
        Point position{};
        tensor::Basis to, from;
        const qsizetype node = point           ? k
                               : nodes.empty() ? 0
                                               : qsizetype(nodes[k]) - 1;
        if (node < 0 || node >= count ||
            !directions.at(g, node, position, to) ||
            (isTensor && !basisAt(axes, k, from)))
          return false;
        auto component = [&](bool imaginary) {
          const auto raw = sample(k, imaginary);
          if (isTensor) {
            // sample already converted engineering shear to physical shear.
            const auto rotated = tensor::rotate(raw, from, to, false);
            return rotated[physical] * (engineering && physical >= 3 ? 2. : 1.);
          }
          Point vector{raw[0], raw[1], raw[2]};
          if (angular) {
            bool singular = false;
            auto result =
                rule.field == "P:U"
                    ? tensor::angularDelta(*polar, position, vector, singular)
                    : tensor::polar(*polar, vector, singular);
            return result[physical];
          }
          auto axis = to[physical];
          if (point && !paired && g.correction &&
              (rule.field == "P:U" || rule.field == "P:COORD")) {
            if (rule.field == "P:U")
              g.correction->displacement(position.data(), vector.data());
            else
              g.correction->restore(vector.data());
            if (g.includeDeformation)
              g.correction->rotate(axis.data());
          }
          return tensor::dot(axis, vector);
        };
        const double a = component(false), b = paired ? component(true) : 0.;
        if (meanFirst) {
          real[0][k] = a;
          if (paired)
            imag[0][k] = b;
        } else {
          values[k] = form.value({a, b});
          if (!std::isfinite(values[k]))
            return false;
        }
      }
      // At a given node each contribution is now in the same destination
      // basis. Average the two projected components before numeric reduction.
      if (meanFirst) {
        physical = 0;
        width = 1;
      }
    } else if (!meanFirst) {
      values.resize(n);
      for (qsizetype k = 0; k < n; ++k) {
        values[k] = complexInvariant(sample(k, false), sample(k, true),
                                     rule.scalar, form);
        if (!std::isfinite(values[k]))
          return false;
      }
    }
  }
  QBitArray matched(count);
  if (rule.nodes && point) {
    for (qsizetype i = 0; i < count; ++i)
      if (sink)
        sink(i, 0, 0, false, values[i]);
      else if (rule.accepts(values[i]))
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
    QHash<quint64, NodalMean> means;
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
        if (displayed && !displayed->contains("I:" + blocks[b]) &&
            !displayed->contains("E:" + QString::number(label.toInt()) + ":" +
                                 blocks[b])) {
          regions.append(-1);
          pos += width;
          continue;
        }
        regions.append(region);
        for (int j = 0; j < width; ++j, ++pos) {
          auto node = --ids[pos];
          if (node >= count)
            return false;
          if (meanFirst) {
            auto &mean = means[(quint64(region) << 32) | node];
            if (isTensor && !project) {
              double r[3][3];
              for (int k = 0; k < 6; ++k)
                r[k / 3][k % 3] = axes[k][pos];
              vtkMath::Normalize(r[0]);
              vtkMath::Cross(r[0], r[1], r[2]);
              if (!vtkMath::Normalize(r[2]))
                return false;
              vtkMath::Cross(r[2], r[0], r[1]);
              mean.add(transform(sample(pos, false), r, true),
                       transform(sample(pos, true), r, true));
              if (physical >= 0)
                for (int k = 0; k < 3; ++k)
                  for (int l = 0; l < 3; ++l)
                    mean.basis[k][l] += r[k][l];
            } else
              mean.add(sample(pos, false), sample(pos, true));
          } else if (average) {
            ranges[region].add(values[pos]);
            contributions[(quint64(region) << 32) | node].add(values[pos]);
          }
        }
      }
    }
    // Reduce once per (region,node), not once for each adjacent element.
    for (auto &mean : means) {
      auto m = mean.mean(), im = mean.mean(true);
      double scalar;
      if (rule.component < 0)
        scalar = complexInvariant(m, im, rule.scalar, form);
      else {
        if (isTensor && !project) {
          // Both halves share the same mean local basis.
          double q[4], r[3][3];
          vtkMath::Matrix3x3ToQuaternion(mean.basis, q);
          vtkMath::QuaternionToMatrix3x3(q, r);
          m = transform(m, r, false);
          im = transform(im, r, false);
        }
        const double factor = engineering && physical >= 3 ? 2. : 1.;
        scalar = form.value({factor * m[physical], factor * im[physical]});
      }
      if (!std::isfinite(scalar))
        return false;
      mean.scalar = scalar;
    }
    pos = 0;
    int index = 0;
    for (int b = 0; b < cells.size(); ++b) {
      const int width = connectivity.at(b).toArray().at(1).toInt();
      for (auto label : cells.at(b).toArray()) {
        bool hit = false;
        const int region = regions.at(index++);
        if (region < 0) {
          pos += width;
          continue;
        }
        for (int j = 0; j < width; ++j, ++pos) {
          auto node = ids.at(pos);
          double x =
              meanFirst
                  ? means.constFind((quint64(region) << 32) | node)->scalar
                  : values[point ? qsizetype(node) : pos];
          bool averaged = meanFirst;
          if (average && !meanFirst) {
            auto stats = contributions.value((quint64(region) << 32) | node);
            if (options.after || options.threshold == 100 ||
                stats.range() == 0 ||
                100 * stats.range() <
                    options.threshold * ranges.value(region).range()) {
              x = stats.sum / stats.count;
              averaged = true;
            }
          }
          if (sink)
            sink(node, label.toInt(), region, averaged, x);
          else if (rule.accepts(x)) {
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
  if (rule.nodes && !sink) {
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
bool evaluate(const CaeOdbReader &odb, const QString &key, int frame,
              const Options &options, history::NumericForm form,
              const ComplexGeometry *geometry, QSet<QString> &members) {
  Rule rule;
  if (!rule.parse(key))
    return false;
  return compute(odb, rule, frame, options, form, geometry, members);
}

bool NodalProbe::load(const CaeOdbReader &odb, int frame, QString field,
                      int component, int requested, const QString &deform,
                      Options options, history::NumericForm form,
                      const ComplexGeometry *geometry,
                      const QSet<QString> *displayed,
                      const CaeSectionState *state) {
  *this = {};
  const auto &mesh = odb.elements;
  auto labels = mesh["node_labels"].toArray(),
       links = mesh["connectivity"].toArray(), cells = mesh["labels"].toArray();
  qsizetype count = 0;
  for (auto part : labels)
    count += part.toArray().size();
  QFile file(odb.directory.filePath("fields.e"));
  if (!file.open(QIODevice::ReadOnly) || links.size() != cells.size() || !count)
    return false;
  auto coords = mesh["coordinate_offsets"].toArray();
  for (int k = 0; k < 3; ++k)
    if (!readValues(file, coords.at(k).toInteger(-1), count, original[k]))
      return false;
  QJsonObject section;
  if (state && field.startsWith("C:")) {
    auto frames = mesh["section_points"].toObject()["frames"].toArray();
    for (auto entry : frames.at(frame).toArray())
      for (auto col : entry.toObject()["arrays"].toArray())
        if (col.toArray().at(0).toString() == field.mid(2))
          section = entry.toObject();
  }
  layered = !section.isEmpty();
  QVector<QVector<quint32>> connectivity;
  adjacent.resize(count);
  for (int b = 0; b < cells.size(); ++b) {
    auto info = links.at(b).toArray(), rows = cells.at(b).toArray();
    int width = info.at(1).toInt();
    if (width < 1 || width > 256)
      return false;
    QVector<quint32> ids(width * rows.size());
    if (!readIds(file, info, ids.size(), ids.data()))
      return false;
    qsizetype i = 0;
    for (auto label : rows)
      for (int j = 0; j < width; ++j) {
        auto node = ids[i++] - 1;
        if (node >= count)
          return false;
        adjacent[node] << label.toInt();
      }
    if (layered)
      connectivity.append(std::move(ids));
  }
  auto fields = mesh["value_fields"].toObject();
  auto displacement = fields["P:" + deform].toObject();
  auto offset = displacement["offsets"].toArray().at(frame).toInteger(-1);
  if (offset >= 0 && displacement["vector"].toBool()) {
    std::array<QVector<double>, 3> xyz;
    for (int k = 0; k < 3; ++k) {
      QVector<double> im;
      if (!readValues(file, offset + 8LL * k * count, count, xyz[k]) ||
          (displacement["complex"].toBool() &&
           !readValues(file, offset + 8LL * (k + 3) * count, count, im)))
        return false;
      for (qsizetype i = 0; i < count; ++i)
        xyz[k][i] = original[k][i] +
                    (im.isEmpty() ? xyz[k][i] : form.value({xyz[k][i], im[i]}));
    }
    deformed = std::move(xyz);
  }
  title = field.mid(2);
  if (layered) {
    if (geometry && geometry->displayAxes)
      return false;
    return loadSection(odb, *state, section, connectivity, component, requested,
                       options, displayed);
  }
  Rule rule{};
  rule.nodes = true;
  rule.field = field;
  if (!fields.contains(field)) {
    for (auto it = fields.begin(); it != fields.end(); ++it) {
      if (!it.key().startsWith(field.left(2)))
        continue;
      int index =
          it.value().toObject()["labels"].toVariant().toStringList().indexOf(
              title);
      if (index >= 0) {
        rule.field = it.key();
        component = index;
        break;
      }
    }
  }
  auto variable = fields[rule.field].toObject();
  vector = variable["vector"].toBool();
  tensor = variable["tensor"].toBool();
  auto order = variable["order"].toArray();
  mode = tensor || (vector && requested == 1) ? requested : 0;
  columns =
      mode
          ? (vector ? std::min(3, int(variable["labels"].toArray().size())) : 3)
          : 1;
  if (!columns)
    return false;
  if (vector && !mode)
    title += component < 0 ? " (模)" : QString::number(component + 1);
  if (mode && tensor)
    options.after = true;
  if (!options.average || !options.displayedOnly)
    displayed = nullptr;
  QVector<QList<Reading>> result(count);
  QSet<QString> ignored;
  for (int column = 0; column < columns; ++column) {
    rule.component = vector || tensor ? component : 0;
    if (mode == 1)
      rule.component = vector ? column : order.at(column).toInt(-3);
    if (mode == 2) {
      rule.component = -2;
      rule.scalar = 4 + column;
    }
    if (rule.component < -2 || (rule.component == -2 && rule.scalar < 0))
      return false;
    // Every component visits contributions in the same connectivity order.
    QVector<int> cursor(count);
    auto collect = [&](qsizetype node, int element, int region, bool averaged,
                       double value) {
      auto &rows = result[node];
      if (!column)
        rows.append(Reading{element ? QList<int>{element} : QList<int>{},
                            region, averaged});
      auto &r = rows[cursor[node]++];
      r.averaged &= averaged;
      r.values[column] = value;
    };
    if (!compute(odb, rule, frame, options, form, geometry, ignored, collect,
                 displayed))
      return false;
  }
  for (auto &rows : result) {
    for (int i = 0; i < rows.size(); ++i) {
      if (!rows[i].averaged)
        continue;
      for (int j = i + 1; j < rows.size();) {
        if (rows[j].region == rows[i].region && rows[j].averaged) {
          rows[i].sources += rows[j].sources;
          rows.removeAt(j);
        } else
          ++j;
      }
    }
  }
  samples = std::move(result);
  return true;
}
} // namespace gmp::resultValue
#endif
