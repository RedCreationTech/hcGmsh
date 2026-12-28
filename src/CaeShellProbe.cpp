#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeNodalProbe.h"
#include "CaeOdbReader.h"
#include "CaeResultProjection.h"
#include "CaeSectionState.h"
#include <QDataStream>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QMap>
#include <limits>
#include <numeric>
#include <vtkMath.h>

namespace gmp::resultValue {
namespace {
using Point = std::array<double, 3>;
struct Contribution {
  int element, region, layer;
  int prev, next;
  Point normal;
  Tensor raw{};
  tensor::Basis axes = tensor::globalAxes;
};
struct Range {
  double low = std::numeric_limits<double>::infinity(), high = -low;
  void add(double x) {
    low = std::min(low, x);
    high = std::max(high, x);
  }
  double span() const { return high - low; }
};
// A crease divides the fan of faces at this node. Compare only pairs sharing
// a real edge, then take the connected components along smooth edges.
QList<QList<int>> patches(const QList<Contribution> &rows,
                          const Options &options) {
  QVector<int> group(rows.size());
  std::iota(group.begin(), group.end(), 0);
  const double cosine = std::cos(options.featureAngle * std::acos(-1.) / 180.);
  for (int i = 0; options.average && i < rows.size(); ++i) {
    const auto &a = rows[i];
    for (int j = 0; j < i; ++j) {
      const auto &b = rows[j];
      if (group[i] == group[j] || a.region != b.region)
        continue;
      if (options.boundaries && options.featureEdges) {
        if (a.prev != b.prev && a.prev != b.next && a.next != b.prev &&
            a.next != b.next)
          continue;
        if (tensor::dot(a.normal, b.normal) + 1.e-12 < cosine)
          continue;
      }
      const int from = group[i], to = group[j];
      std::replace(group.begin(), group.end(), from, to);
    }
  }
  QMap<int, QList<int>> groups;
  for (int i = 0; i < group.size(); ++i)
    groups[group[i]].append(i);
  return groups.values();
}
Tensor meanTensor(const QList<Contribution> &rows, const QList<int> &patch) {
  Tensor mean{};
  double basis[3][3]{};
  for (int i : patch) {
    auto &r = rows[i];
    auto world = tensor::rotate(r.raw, r.axes, tensor::globalAxes, false);
    for (int k = 0; k < 6; ++k)
      mean[k] += world[k] / patch.size();
    for (int j = 0; j < 3; ++j)
      for (int k = 0; k < 3; ++k)
        basis[j][k] += r.axes[j][k];
  }
  // Use the nearest proper rotation, as for volume-element contributions.
  double q[4], rotation[3][3];
  vtkMath::Matrix3x3ToQuaternion(basis, q);
  vtkMath::QuaternionToMatrix3x3(q, rotation);
  tensor::Basis target;
  for (int j = 0; j < 3; ++j)
    for (int k = 0; k < 3; ++k)
      target[j][k] = rotation[j][k];
  return tensor::rotate(mean, tensor::globalAxes, target, false);
}
} // namespace

bool NodalProbe::loadSection(const CaeOdbReader &db,
                             const CaeSectionState &state,
                             const QJsonObject &record,
                             const QVector<QVector<quint32>> &links,
                             int component, int requested,
                             const Options &options,
                             const QSet<QString> *displayed) {
  if (state.selected.displayMode() == CaeSectionState::Envelope)
    return false;
  QStringList names;
  int selected = -1;
  for (auto entry : record["arrays"].toArray()) {
    auto col = entry.toArray();
    auto name = col.at(0).toString();
    int width = col.at(1).toInt();
    if (width != 1 && width != 3)
      return false;
    if (name == title) {
      selected = names.size();
      vector = width == 3;
    }
    for (int k = 0; k < width; ++k)
      names << name;
  }
  if (selected < 0)
    return false;
  const bool planar = record.contains("node_axes");
  const bool engineering = record["engineering"].toBool();
  const QString prefix = title.left(title.size() - 2);
  QList<int> order;
  for (QString suffix : {"11", "22", "33", "12", "13", "23"})
    order << names.indexOf(prefix + suffix);
  tensor = !vector && order.contains(selected) && order[0] >= 0 &&
           order[1] >= 0 && order[3] >= 0 &&
           (planar || (order[2] >= 0 && order[4] >= 0 && order[5] >= 0 &&
                       names.size() == 12));
  mode = tensor || (vector && requested == 1) ? requested : 0;
  columns = mode ? 3 : 1;
  if (vector && !mode)
    title += component < 0 ? " (模)" : QString::number(component + 1);
  if (vector && component >= 3)
    return false;
  auto range = record["node"].toArray();
  auto first = range.at(0).toInteger(-1), last = range.at(1).toInteger(-1);
  const qint64 stride = 16 + 8 * names.size();
  QFile values(db.directory.filePath("fields.envelope")),
      axes(db.directory.filePath("fields.contributions"));
  if (first < 0 || last <= first || (last - first) % stride ||
      !values.open(QIODevice::ReadOnly) || last > values.size() ||
      !values.seek(first))
    return false;
  if (planar && (!axes.open(QIODevice::ReadOnly) ||
                 !axes.seek(record["node_axes"].toInteger(-1)) ||
                 (last - first) / stride > (axes.size() - axes.pos()) / 48))
    return false;
  QDataStream in(&values), basis(&axes);
  const auto &mesh = db.elements;
  const auto owners = db.params["block_instances"].toStringList();
  auto cells = mesh["labels"].toArray(),
       widths = mesh["connectivity"].toArray();
  if (owners.size() != cells.size() || cells.size() != links.size())
    return false;
  QVector<int> labels;
  for (auto part : mesh["node_labels"].toArray())
    for (auto label : part.toArray())
      labels << label.toInt();
  QHash<int, QString> locations;
  for (auto category : state.categories)
    for (auto entry : category.toObject()["points"].toArray()) {
      auto p = entry.toObject();
      auto ply = p["ply"].toString();
      locations.insert(p["id"].toInt(),
                       QString::number(p["number"].toInt()) +
                           (ply.isEmpty() ? QString() : " / " + ply));
    }
  QHash<QString, QHash<int, int>> regions;
  if (options.boundaries) {
    auto sections = mesh["sections"].toObject();
    int id = 0;
    for (auto s = sections.begin(); s != sections.end(); ++s) {
      auto parts = s.value().toObject();
      for (auto part = parts.begin(); part != parts.end(); ++part) {
        ++id;
        for (auto label : part.value().toArray())
          regions[part.key()][label.toInt()] = id;
      }
    }
  }
  auto extract = [&](const Tensor &t) {
    Point result{};
    if (mode == 2) {
      for (int j = 0; j < 3; ++j)
        result[j] = invariant(t, j + 4);
    } else if (mode == 1)
      std::copy_n(t.begin(), 3, result.begin());
    else if (tensor) {
      int j = order.indexOf(selected);
      result[0] = t[j] * (engineering && j >= 3 ? 2. : 1.);
    } else if (vector)
      result[0] = component < 0 ? std::hypot(t[0], t[1], t[2]) : t[component];
    else
      result[0] = t[0];
    return result;
  };
  QVector<QList<Contribution>> rows(labels.size());
  QHash<int, Range> ranges;
  QVector<double> tuple(names.size());
  for (auto pos = first; pos < last; pos += stride) {
    quint32 block, row, layer, site;
    in >> block >> row >> layer >> site;
    for (auto &v : tuple)
      in >> v;
    Contribution r{};
    if (planar) {
      for (int j = 0; j < 2; ++j)
        for (auto &x : r.axes[j])
          basis >> x;
      if (basis.status() != QDataStream::Ok)
        return false;
    }
    if (in.status() != QDataStream::Ok || !block || block > links.size() ||
        !layer)
      return false;
    if (!state.active(int(layer)))
      continue;
    int b = int(block) - 1;
    auto ids = cells.at(b).toArray();
    int width = widths.at(b).toArray().at(1).toInt();
    if (row >= ids.size() || (width != 3 && width != 4))
      return false;
    r.element = ids.at(row).toInt();
    if (displayed && options.average && options.displayedOnly &&
        !displayed->contains("I:" + owners[b]) &&
        !displayed->contains("E:" + QString::number(r.element) + ":" +
                             owners[b]))
      continue;
    r.region = regions.value(owners[b]).value(r.element);
    r.layer = int(layer);
    // Element-nodal ODB values carry local labels. Restrict the lookup to
    // this exact element, even if other instances reuse the same labels.
    auto node = [&](int k) {
      return int(links[b][qsizetype(row) * width + k % width]) - 1;
    };
    int local = 0;
    while (local < width && labels[node(local)] != int(site))
      ++local;
    if (local == width)
      return false;
    int index = node(local);
    r.prev = node(local + width - 1);
    r.next = node(local + 1);
    Point u, v;
    for (int k = 0; k < 3; ++k) {
      u[k] = original[k][node(2)] - original[k][node(0)];
      v[k] = original[k][node(width - 1)] - original[k][node(1)];
    }
    vtkMath::Cross(u.data(), v.data(), r.normal.data());
    if (!vtkMath::Normalize(r.normal.data()))
      return false;
    if (tensor) {
      for (int j = 0; j < 6; ++j) {
        if (order[j] >= 0)
          r.raw[j] = tuple[order[j]] * (engineering && j >= 3 ? .5 : 1.);
        if (!planar)
          r.axes[j / 3][j % 3] = tuple[6 + j];
      }
      vtkMath::Cross(r.axes[0].data(), r.axes[1].data(), r.axes[2].data());
    } else
      std::copy_n(tuple.cbegin() + selected, vector ? 3 : 1, r.raw.begin());
    ranges[r.region].add(extract(r.raw)[0]);
    rows[index].append(r);
  }
  QVector<QList<Reading>> result(labels.size());
  for (qsizetype i = 0; i < rows.size(); ++i) {
    auto &list = rows[i];
    if (list.isEmpty())
      continue;
    std::sort(list.begin(), list.end(), [](const auto &a, const auto &b) {
      return a.element < b.element;
    });
    for (auto patch : patches(list, options)) {
      const auto &head = list[patch.first()];
      bool after = options.after || (tensor && mode);
      Range local;
      Point sum{};
      for (int j : patch) {
        auto x = extract(list[j].raw);
        local.add(x[0]);
        for (int k = 0; k < columns; ++k)
          sum[k] += x[k] / patch.size();
      }
      bool merge = patch.size() > 1 && options.average &&
                   (after || options.threshold == 100 ||
                    (options.threshold > 0 &&
                     (!local.span() ||
                      100 * local.span() <
                          options.threshold * ranges[head.region].span())));
      if (!merge) {
        for (int j : patch) {
          const auto &r = list[j];
          result[i].append(Reading{{r.element},
                                   r.region,
                                   false,
                                   extract(r.raw),
                                   locations.value(r.layer)});
        }
        continue;
      }
      if (tensor && after)
        sum = extract(meanTensor(list, patch));
      if (vector && after && !mode && component < 0) {
        Tensor mean{};
        for (int j : patch)
          for (int k = 0; k < 3; ++k)
            mean[k] += list[j].raw[k] / patch.size();
        sum = extract(mean);
      }
      Reading reading{{}, head.region, true, sum, {}};
      QStringList layers;
      for (int j : patch) {
        reading.sources << list[j].element;
        auto location = locations.value(list[j].layer);
        if (!layers.contains(location))
          layers << location;
      }
      reading.section = layers.join(", ");
      result[i].append(reading);
    }
  }
  samples = std::move(result);
  return true;
}
} // namespace gmp::resultValue
#endif
