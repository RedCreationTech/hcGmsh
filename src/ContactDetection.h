#pragma once

#include "ContactMeshGap.h"
#include <QMap>
#include <QSet>
#include <QStringList>
#include <vtkPointSet.h>

namespace gmp::detection {

struct SearchOptions {
  double extension = 20.,
         merge = 20.; // negative disables the corresponding pass
  bool includeOverclosed = true, includeOffset = false;
};

struct Pair {
  QString main, secondary;
  double gap;
  bool overclosed = false;
};

using Key = QPair<QString, QString>;
using Triangle = mesh_distance::Triangle;

// Clip the projected triangle to the footprint of the other face. Distances
// retain their sign so a face crossing the plane differs from mere touch.
struct Projection {
  bool area = false, positive = false, negative = false;
};

inline Projection project(const Triangle &a, const Triangle &b) {
  Point in[8], out[8];
  int n = 3;
  std::copy_n(b.p, n, in);
  for (int i = 0; i < 3 && n >= 3; ++i) {
    const Point &origin = a.p[i];
    auto axis = cross(a.normal, minus(a.p[(i + 1) % 3], origin));
    int count = 0;
    for (int k = 0; k < n; ++k) {
      const auto &x = in[k], &y = in[(k + 1) % n];
      double u = dot(minus(x, origin), axis), v = dot(minus(y, origin), axis);
      if (u >= 0.)
        out[count++] = x;
      if ((u < 0. && v > 0.) || (u > 0. && v < 0.)) {
        for (int d = 0; d < 3; ++d)
          out[count][d] = x[d] + (y[d] - x[d]) * (u / (u - v));
        ++count;
      }
    }
    n = count;
    std::copy_n(out, n, in);
  }
  if (n < 3)
    return {};
  double area = 0.;
  for (int k = 2; k < n; ++k)
    area += dot(cross(minus(in[k - 1], in[0]), minus(in[k], in[0])), a.normal);
  const auto scale = minus(a.box.high, a.box.low);
  const double eps = 1.e-12 * std::sqrt(dot(scale, scale));
  Projection result;
  result.area = std::abs(area) > eps * eps;
  for (int k = 0; k < n; ++k) {
    double h = dot(minus(in[k], a.p[0]), a.normal);
    result.positive |= h > eps;
    result.negative |= h < -eps;
  }
  return result;
}

class Search {
  struct Facet {
    QString name;
    Triangle triangle;
  };
  struct Edge {
    QString name;
    Point normal;
    bool forward;
    int visits = 1;
  };
  struct Gap {
    double distance = std::numeric_limits<double>::infinity();
    bool crossed = false;
  };
  using Graph = QMap<QString, QSet<QString>>;
  std::vector<Facet> faces;
  QMap<QString, double> areas;
  QMap<Key, Gap> gaps;
  // IDs are local to the shared point array. Coincident but unconnected
  // instances must never become neighbors merely by position.
  QMap<quintptr, QMap<QPair<vtkIdType, vtkIdType>, Edge>> edges;
  Graph extension, merge;
  size_t i = 0, j = 1;
  double limit;
  SearchOptions options;

  void edge(quintptr mesh, vtkIdType a, vtkIdType b, const Facet &f) {
    if (options.extension < 0 && options.merge < 0)
      return;
    auto &map = edges[mesh];
    const auto key = qMakePair(std::min(a, b), std::max(a, b));
    auto it = map.find(key);
    if (it == map.end()) {
      map.insert(key, {f.name, f.triangle.normal, a < b});
      return;
    }
    auto &e = it.value();
    ++e.visits;
    if (e.visits != 2 || e.name == f.name || e.forward == (a < b))
      return;
    // Wait until all cells have been visited to reject non-manifold edges.
    neighbors.push_back({mesh, key, f.name, dot(e.normal, f.triangle.normal)});
  }

  struct Neighbor {
    quintptr mesh;
    QPair<vtkIdType, vtkIdType> key;
    QString name;
    double cosine;
  };
  std::vector<Neighbor> neighbors;

  // Walking the extension graph may add faces that were not detected.
  // The merge graph instead connects only pairs that survived filtering.
  QMap<QString, QString> components() const {
    QMap<QString, QString> labels;
    for (auto it = extension.cbegin(); it != extension.cend(); ++it) {
      if (labels.contains(it.key()))
        continue;
      QStringList queue{it.key()};
      labels[it.key()] = it.key();
      for (int n = 0; n < queue.size(); ++n)
        for (const auto &next : extension.value(queue[n]))
          if (!labels.contains(next)) {
            labels[next] = it.key();
            queue << next;
          }
    }
    return labels;
  }

public:
  explicit Search(double distance, SearchOptions opt = {})
      : limit(distance), options(opt) {}
  int skipped = 0;

  void add(const QString &name, vtkDataSet *grid) {
    auto points = vtkPointSet::SafeDownCast(grid);
    if (!points || !points->GetPoints() || name.isEmpty() ||
        name.contains(' ')) {
      ++skipped;
      return;
    }
    const auto mesh = reinterpret_cast<quintptr>(points->GetPoints());
    vtkNew<vtkIdList> ids;
    vtkNew<vtkPoints> coords;
    coords->SetDataTypeToDouble();
    for (vtkIdType n = 0; n < grid->GetNumberOfCells(); ++n) {
      auto cell = grid->GetCell(n);
      ids->Reset();
      coords->Reset();
      if (cell->GetCellDimension() != 2 || !cell->Triangulate(0, ids, coords) ||
          !ids->GetNumberOfIds() || ids->GetNumberOfIds() % 3 ||
          ids->GetNumberOfIds() != coords->GetNumberOfPoints()) {
        ++skipped;
        continue;
      }
      for (vtkIdType k = 0; k < ids->GetNumberOfIds(); k += 3) {
        try {
          auto a = mesh_distance::pointAt(coords, k),
               b = mesh_distance::pointAt(coords, k + 1),
               c = mesh_distance::pointAt(coords, k + 2);
          faces.push_back({name, Triangle(a, b, c)});
          areas[name] += .5 * vtkMath::Norm(cross(minus(b, a), minus(c, a)).data());
          for (int m = 0; m < 3; ++m)
            edge(mesh, ids->GetId(k + m), ids->GetId(k + (m + 1) % 3),
                 faces.back());
        } catch (const QString &) {
          ++skipped;
        }
      }
    }
  }

  void start() {
    for (const auto &link : neighbors) {
      const auto e = edges.value(link.mesh).value(link.key);
      if (e.visits != 2)
        continue;
      auto connect = [&](Graph &graph, double angle) {
        if (angle >= 0 && link.cosine + 1.e-12 >=
                              std::cos(vtkMath::RadiansFromDegrees(angle))) {
          graph[e.name].insert(link.name);
          graph[link.name].insert(e.name);
        }
      };
      connect(extension, options.extension);
      connect(merge, options.merge);
    }
    edges.clear();
    neighbors.clear();
    std::sort(faces.begin(), faces.end(), [](const Facet &a, const Facet &b) {
      return a.triangle.box.low[0] < b.triangle.box.low[0];
    });
  }

  bool advance() {
    for (int count = 0; count < 10000 && i < faces.size(); ++count) {
      auto &a = faces[i].triangle;
      if (j == faces.size() ||
          faces[j].triangle.box.low[0] > a.box.high[0] + limit) {
        j = ++i + 1;
        continue;
      }
      auto &other = faces[j++];
      auto &b = other.triangle;
      if (faces[i].name == other.name ||
          a.box.distance2(b.box) > limit * limit ||
          dot(a.normal, b.normal) > -std::sqrt(.5) + 1.e-12)
        continue;
      auto ab = project(a, b), ba = project(b, a);
      const bool crossed = (ab.area && ab.positive && ab.negative) ||
                           (ba.area && ba.positive && ba.negative);
      if (!crossed && !options.includeOffset && !(ab.area && !ab.negative) &&
           !(ba.area && !ba.negative))
        continue;
      double best = std::numeric_limits<double>::infinity();
      if (crossed)
        best = 0.;
      else
        mesh_distance::closest(a, b, best);
      if (best > limit * limit)
        continue;
      auto key = qMakePair(faces[i].name, other.name);
      if (areas[key.first] < areas[key.second] ||
          (areas[key.first] == areas[key.second] && key.first > key.second))
        std::swap(key.first, key.second);
      auto &gap = gaps[key];
      gap.distance = std::min(gap.distance, std::sqrt(best));
      gap.crossed |= crossed;
    }
    return i >= faces.size();
  }

  QList<Pair> results(const QString &domain = {},
                      const QSet<Key> &taken = {}) const {
    const auto labels = components();
    auto label = [&](const QString &s) { return labels.value(s, s); };
    QMap<QString, QStringList> groups;
    for (auto it = areas.cbegin(); it != areas.cend(); ++it)
      groups[label(it.key())] << it.key();
    Graph adjacent;
    for (auto it = merge.cbegin(); it != merge.cend(); ++it)
      for (const auto &other : it.value())
        adjacent[label(it.key())].insert(label(other));
    QMap<Key, Gap> detected;
    for (auto it = gaps.cbegin(); it != gaps.cend(); ++it) {
      const auto &key = it.key();
      if ((!domain.isEmpty() && key.first != domain && key.second != domain) ||
          taken.contains(key))
        continue;
      auto u = label(key.first), v = label(key.second);
      if (u == v)
        continue;
      if (v < u)
        std::swap(u, v);
      auto &g = detected[{u, v}];
      g.distance = std::min(g.distance, it->distance);
      g.crossed |= it->crossed;
    }
    QList<Pair> result;
    while (!detected.empty()) {
      const auto seed = detected.firstKey();
      QList<Key> queue{seed};
      Gap best = detected.take(seed);
      QSet<QString> left, right;
      for (int n = 0; n < queue.size(); ++n) {
        auto u = queue[n].first, v = queue[n].second;
        left.insert(u);
        right.insert(v);
        auto a = adjacent.value(u), b = adjacent.value(v);
        a.insert(u);
        b.insert(v);
        for (const auto &x : a)
          for (const auto &y : b) {
            if (x == y || left.contains(y) || right.contains(x))
              continue;
            auto k = qMakePair(std::min(x, y), std::max(x, y));
            if (!detected.contains(k))
              continue;
            const auto g = detected.take(k);
            best.distance = std::min(best.distance, g.distance);
            best.crossed |= g.crossed;
            left.insert(x);
            right.insert(y);
            queue << Key{x, y};
          }
      }
      auto flatten = [&](const QSet<QString> &keys) {
        QStringList names;
        double area = 0;
        for (const auto &s : keys)
          names << groups.value(s);
        names.sort();
        for (const auto &s : names)
          area += areas.value(s);
        return qMakePair(area, names);
      };
      auto a = flatten(left), b = flatten(right);
      if (a.first < b.first ||
          (a.first == b.first && a.second.first() > b.second.first()))
        std::swap(a, b);
      bool duplicate = false;
      for (const auto &x : a.second)
        for (const auto &y : b.second)
          duplicate |= taken.contains({x, y});
      // A single intersecting facet marks the entire assembled pair.
      if (!duplicate && (!best.crossed || options.includeOverclosed))
        result << Pair{a.second.join(' '), b.second.join(' '), best.distance,
                       best.crossed};
    }
    std::stable_sort(
        result.begin(), result.end(),
        [](const Pair &a, const Pair &b) { return a.gap < b.gap; });
    return result;
  }
};
} // namespace gmp::detection
