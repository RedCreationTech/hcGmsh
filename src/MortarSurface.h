#pragma once
#include "PressureArea.h"
#include "gmp/MooseInputGenerator.h"
#include <Eigen/Geometry>
#include <QFile>
#include <array>
#include <limits>
#include <set>

namespace gmp::mortar {
using Point = Eigen::Vector3d;
using Edge = std::pair<size_t, size_t>;

struct Facet {
  std::vector<size_t> corners, nodes;
};

// Compare the actual perimeters in both directions. A long main edge may
// correspond to multiple short secondary edges. Equal areas alone cannot
// distinguish a complete interface from a translated or perforated one.
struct Patch {
  std::map<Edge, int> edges;
  std::vector<Facet> faces;
  std::vector<size_t> first;
  double lengthSum = 0;
  size_t facets = 0;
  bool read(int tag, int order, const std::map<size_t, Point> &xyz,
            double eps) {
    std::vector<int> entities;
    gmsh::model::getEntitiesForPhysicalGroup(2, tag, entities);
    for (int entity : entities) {
      std::vector<int> types;
      std::vector<std::vector<size_t>> elements, nodes;
      gmsh::model::mesh::getElements(types, elements, nodes, 2, entity);
      for (size_t i = 0; i < types.size(); ++i) {
        int n = types[i] == (order == 1 ? 2 : 9)    ? 3
                : types[i] == (order == 1 ? 3 : 16) ? 4
                                                    : 0;
        if (!n || nodes[i].size() != elements[i].size() * n * order)
          return false;
        for (size_t j = 0; j < nodes[i].size(); j += n * order) {
          auto v = nodes[i].data() + j;
          faces.push_back({{v, v + n}, {v, v + n * order}});
          if (order == 1) {
            auto length = [&](int a, int b) {
              return (xyz.at(v[a]) - xyz.at(v[b])).norm();
            };
            lengthSum +=
                n == 4 ? (length(0, 2) + length(1, 3)) / 2
                       : std::max({length(0, 1), length(1, 2), length(2, 0)});
            ++facets;
          }
          if (first.empty())
            first.assign(v, v + n);
          for (int k = 0; k < n; ++k) {
            auto a = v[k], b = v[(k + 1) % n];
            if ((xyz.at(a) - xyz.at(b)).norm() <= eps ||
                ++edges[std::minmax(a, b)] > 2)
              return false;
            if (order == 2 &&
                (xyz.at(v[n + k]) - .5 * (xyz.at(a) + xyz.at(b))).norm() > eps)
              return false;
          }
        }
      }
    }
    for (auto it = edges.begin(); it != edges.end();)
      if (it->second == 2)
        it = edges.erase(it);
      else
        ++it;
    return !edges.empty();
  }
  // After removing paired interior edges, no boundary vertex should touch
  // another edge unless the edges share that vertex by ID. Otherwise a
  // crack or a T-junction would be mistaken for an external trim.
  bool validPerimeter(const std::map<size_t, Point> &xyz, double eps) const {
    for (const auto &[edge, count] : edges) {
      const Point a = xyz.at(edge.first), d = xyz.at(edge.second) - a;
      for (const auto &[other, uses] : edges) {
        for (auto id : {other.first, other.second}) {
          if (id == edge.first || id == edge.second)
            continue;
          const Point delta = xyz.at(id) - a;
          const double t = std::clamp(delta.dot(d) / d.squaredNorm(), 0., 1.);
          if ((delta - t * d).norm() <= eps)
            return false;
        }
      }
    }
    return true;
  }
  bool coveredBy(const Patch &other, const std::map<size_t, Point> &xyz,
                 double eps) const {
    for (const auto &[e, count] : edges) {
      Point a = xyz.at(e.first), d = xyz.at(e.second) - a;
      double length = d.norm();
      d /= length;
      std::vector<std::pair<double, double>> intervals;
      for (const auto &[f, uses] : other.edges) {
        Point b = xyz.at(f.first) - a, c = xyz.at(f.second) - a;
        if (b.cross(d).norm() > eps || c.cross(d).norm() > eps)
          continue;
        double l = b.dot(d), r = c.dot(d);
        if (l > r)
          std::swap(l, r);
        if (r > eps && l < length - eps)
          intervals.emplace_back(std::max(0., l), std::min(length, r));
      }
      std::sort(intervals.begin(), intervals.end());
      double end = 0;
      for (auto [l, r] : intervals) {
        if (std::abs(l - end) > eps)
          return false;
        end = r;
      }
      if (std::abs(end - length) > eps)
        return false;
    }
    return true;
  }
};

using Polygon = std::vector<Point>;
inline double polygonArea(const Polygon &p) {
  Point sum = Point::Zero();
  for (size_t i = 2; i < p.size(); ++i)
    sum += (p[i - 1] - p[0]).cross(p[i] - p[0]);
  return .5 * sum.norm();
}

// Planar TRI/QUAD facets must be convex. Clip the entire footprint, not
// just its corners, so holes and concave patch boundaries remain visible.
inline Polygon polygon(const Facet &f, const std::map<size_t, Point> &xyz,
                       const Point &normal, double eps) {
  Polygon p;
  for (auto id : f.corners)
    p.push_back(xyz.at(id));
  if ((p[1] - p[0]).cross(p[2] - p[0]).dot(normal) < 0)
    std::reverse(p.begin(), p.end());
  for (size_t i = 0; i < p.size(); ++i) {
    const auto &a = p[i], &b = p[(i + 1) % p.size()],
               &c = p[(i + 2) % p.size()];
    if ((b - a).cross(c - b).dot(normal) <= eps * (b - a).norm())
      return {};
  }
  return p;
}

inline Polygon intersection(Polygon p, const Polygon &clip, const Point &normal,
                            double eps) {
  for (size_t i = 0; i < clip.size() && !p.empty(); ++i) {
    const auto &a = clip[i], &b = clip[(i + 1) % clip.size()];
    const Point inward = normal.cross(b - a).normalized();
    auto side = [&](const Point &v) {
      double d = inward.dot(v - a);
      return std::abs(d) < eps ? 0. : d;
    };
    Polygon out;
    Point prev = p.back();
    double d = side(prev);
    for (auto &v : p) {
      double t = side(v);
      if ((d < 0) != (t < 0))
        out.push_back(prev + (v - prev) * (d / (d - t)));
      if (t >= 0)
        out.push_back(v);
      prev = v;
      d = t;
    }
    p.swap(out);
  }
  return p;
}

inline double overlap(Polygon p, const Polygon &clip, const Point &normal,
                      double eps) {
  return polygonArea(intersection(std::move(p), clip, normal, eps));
}

struct Sample {
  Point point;
  double value; // Classification (0/1) or translation along a single axis.
  Sample(const Point &p, double v) : point(p), value(v) {}
};
// ParsedGenerateSideset tests the vertex average. Build a spatial decision
// tree from classified centroids, or from nodes for the initial adjustment.
// Never branch between points that the expression evaluator could confuse.
inline QString selector(std::vector<Sample> &samples, size_t begin, size_t end,
                        double eps) {
  Point lo = samples[begin].point, hi = lo;
  bool same = true;
  for (size_t i = begin + 1; i < end; ++i) {
    same &= samples[begin].value == samples[i].value;
    lo = lo.cwiseMin(samples[i].point);
    hi = hi.cwiseMax(samples[i].point);
  }
  if (same)
    return QString::number(samples[begin].value, 'g', 17);
  int axis = 0;
  (hi - lo).maxCoeff(&axis);
  auto x = [&](size_t i) { return samples[i].point[axis]; };
  std::sort(samples.begin() + begin, samples.begin() + end,
            [axis](const Sample &a, const Sample &b) {
              return a.point[axis] < b.point[axis];
            });
  size_t mid = begin, half = begin + (end - begin) / 2;
  for (size_t i = begin + 1; i < end; ++i)
    if (x(i) - x(i - 1) > 4 * eps &&
        (mid == begin || i <= half || (mid < half && i - half < half - mid)))
      mid = i;
  if (mid == begin)
    return {};
  double cut = x(mid - 1) + (x(mid) - x(mid - 1)) * .5;
  QString test = QString("%1<(%2)").arg(QString("xyz").mid(axis, 1),
                                        QString::number(cut, 'g', 17));
  auto left = selector(samples, begin, mid, eps),
       right = selector(samples, mid, end, eps);
  if (left.isEmpty() || right.isEmpty())
    return {};
  return QString("if(%1,%2,%3)").arg(test, left, right);
}

inline bool classify(const Patch &main, const Patch &secondary,
                     const Point &normal, const std::map<size_t, Point> &xyz,
                     double eps, double gap, std::set<size_t> &moved,
                     MooseInputGenerator::Input::MixedOrder &layout) {
  std::vector<Polygon> faces;
  for (const auto &f : main.faces) {
    auto p = polygon(f, xyz, normal, eps);
    if (p.empty())
      return false;
    faces.push_back(std::move(p));
  }
  std::vector<Sample> samples;
  std::set<size_t> bound;
  for (const auto &f : secondary.faces) {
    auto p = polygon(f, xyz, normal, eps);
    if (p.empty())
      return false;
    const double area = polygonArea(p);
    double common = 0;
    for (const auto &other : faces)
      common += overlap(p, other, normal, eps);
    const bool active = std::abs(common - area) <= area * 1e-9;
    if (!active && common > area * 1e-9) {
      layout.error = "主面轮廓穿过从面单元内部，请沿交界线切分从面并重新划网";
      return false;
    }
    if (active)
      bound.insert(f.nodes.begin(), f.nodes.end());
    Point center = Point::Zero();
    for (auto &v : p)
      center += v;
    samples.emplace_back(center / double(p.size()) + gap * normal, active);
  }
  if (bound.empty()) {
    layout.error = "主从面没有可绑定的投影区域";
    return false;
  }
  if (bound.size() == moved.size() &&
      std::all_of(samples.begin(), samples.end(),
                  [](const auto &s) { return s.value; }))
    return true;
  layout.tie_selector = selector(samples, 0, samples.size(), eps);
  if (layout.tie_selector.isEmpty())
    return false;
  double nearest = std::numeric_limits<double>::infinity();
  for (auto id : moved) {
    if (bound.count(id))
      continue;
    layout.tie_free.insert(id);
    const Point &node = xyz.at(id);
    for (const auto &[e, count] : main.edges) {
      const Point &a = xyz.at(e.first);
      const Point d = xyz.at(e.second) - a;
      const double t = std::clamp((node - a).dot(d) / d.squaredNorm(), 0., 1.);
      nearest = std::min(nearest, (node - a - d * t).norm());
    }
  }
  if (layout.tie_free.empty())
    return false;
  layout.tie_nearest_free = std::hypot(nearest, gap);
  moved.swap(bound);
  return true;
}

// Interpolate a point already projected to the main plane. Invert the
// isoparametric map, including the bilinear term of a general convex QUAD4.
inline QMap<quint64, double> interpolate(const Facet &face, const Point &p,
                                         const std::map<size_t, Point> &xyz,
                                         double eps) {
  const auto &c = face.corners;
  const Point a = xyz.at(c[0]), u = xyz.at(c[1]) - a, v = xyz.at(c.back()) - a;
  Point w = Point::Zero();
  if (c.size() == 4)
    w = xyz.at(c[2]) - a - u - v;
  double r = .5, s = .5;
  for (int i = 0; i < 20; ++i) {
    Point delta = p - a - u * r - v * s - w * r * s;
    if (delta.norm() <= eps * .001)
      break;
    Point dx = u + w * s, dy = v + w * r, n = dx.cross(dy);
    if (!(n.norm() > eps * eps))
      return {};
    r += delta.cross(dy).dot(n) / n.squaredNorm();
    s += dx.cross(delta).dot(n) / n.squaredNorm();
  }
  if (!std::isfinite(r + s) || (p - a - u * r - v * s - w * r * s).norm() > eps)
    return {};
  QMap<quint64, double> weights;
  if (c.size() == 3)
    weights = {{c[0], 1 - r - s}, {c[1], r}, {c[2], s}};
  else
    weights = {{c[0], (1 - r) * (1 - s)},
               {c[1], r * (1 - s)},
               {c[2], r * s},
               {c[3], (1 - r) * s}};
  for (auto &value : weights) {
    if (value < -1e-10 || value > 1 + 1e-10)
      return {};
    value = std::clamp(value, 0., 1.);
  }
  return weights;
}

// libMesh numbers the nodes of the replicated mesh in first-use order
// after converting Gmsh's edge ordering. This is a candidate map only.
// The generated input verifies it by boundary and coordinates before solve.
inline bool solverIndices(const QString &path,
                          const std::map<size_t, int> &owner,
                          QMap<quint64, int> &indices) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly) ||
      file.readLine().trimmed() != "$MeshFormat" ||
      file.readLine().simplified() != "2.2 0 8")
    return false;
  while (!file.atEnd() && file.readLine().trimmed() != "$Elements") {
  }
  bool ok = false;
  auto count = file.readLine().trimmed().toInt(&ok);
  if (!ok || count <= 0)
    return false;
  // SECOND_ORDER_NONFULL creates one midpoint per distinct linear edge.
  // The solver encounters those points before later cells' new corners.
  // Collect quadratic edge IDs first, since promotion reuses existing nodes.
  static constexpr int hexEdges[][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0},
                                        {0, 4}, {1, 5}, {2, 6}, {3, 7},
                                        {4, 5}, {5, 6}, {6, 7}, {7, 4}};
  static constexpr int tetEdges[][2] = {{0, 1}, {1, 2}, {2, 0},
                                        {0, 3}, {1, 3}, {2, 3}};
  std::vector<std::vector<size_t>> cells;
  std::map<Edge, size_t> quadratic;
  auto edgeOf = [&](const auto &cell, int i) -> Edge {
    const auto &e = cell.size() == 8 ? hexEdges[i] : tetEdges[i];
    return std::minmax(cell[e[0]], cell[e[1]]);
  };
  for (int k = 0; k < count; ++k) {
    auto line = file.readLine().simplified().split(' ');
    if (line.size() < 4)
      return false;
    int type = line[1].toInt();
    if (type != 4 && type != 5 && type != 11 && type != 17)
      continue;
    int start = 3 + line[2].toInt();
    int n = type == 4 ? 4 : type == 5 ? 8 : type == 11 ? 10 : 20;
    if (start < 3 || line.size() != start + n)
      return false;
    static constexpr int hex[] = {0,  1, 2,  3,  4,  5,  6,  7,  8,  11,
                                  13, 9, 10, 12, 14, 15, 16, 18, 19, 17};
    auto &cell = cells.emplace_back();
    int corners = type == 4 || type == 11 ? 4 : 8;
    cell.reserve(corners);
    for (int j = 0; j < n; ++j) {
      int pos = type == 17 ? hex[j] : type == 11 && j >= 8 ? 17 - j : j;
      auto tag = line[start + pos].toULongLong(&ok);
      if (!ok || !owner.count(tag))
        return false;
      if (j < corners)
        cell.push_back(tag);
      else if (quadratic.emplace(edgeOf(cell, j - corners), tag)
                   .first->second != tag)
        return false;
    }
  }
  std::set<Edge> promoted;
  int next = 0;
  auto number = [&](size_t tag) {
    if (!indices.contains(tag))
      indices.insert(tag, next++);
  };
  for (const auto &cell : cells) {
    for (auto tag : cell)
      number(tag);
    for (int j = 0; j < (cell.size() == 8 ? 12 : 6); ++j) {
      auto edge = edgeOf(cell, j);
      auto mid = quadratic.find(edge);
      if (mid != quadratic.end())
        number(mid->second);
      else if (promoted.insert(edge).second)
        ++next;
    }
  }
  return size_t(indices.size()) == owner.size() &&
         file.readLine().trimmed() == "$EndElements";
}

// Isolate the stationary points of a bounded bilinear patch. Splitting at
// derivative roots gives monotone intervals. Also test the split points
// themselves so that repeated roots are not lost.
using Polynomial = std::array<long double, 6>;
inline std::vector<long double> unitRoots(const Polynomial &p, int degree) {
  while (degree && p[degree] == 0)
    --degree;
  if (!degree)
    return {};
  Polynomial derivative{};
  long double scale = std::abs(p[0]);
  for (int i = 1; i <= degree; ++i) {
    derivative[i - 1] = i * p[i];
    scale += std::abs(p[i]);
  }
  auto cuts = unitRoots(derivative, degree - 1);
  cuts.push_back(1);
  auto value = [&](long double t) {
    long double f = p[degree];
    for (int i = degree - 1; i >= 0; --i)
      f = f * t + p[i];
    return f;
  };
  std::vector<long double> roots;
  long double left = 0;
  for (auto right : cuts) {
    const auto l = value(left), h = value(right);
    if ((l < 0 && h > 0) || (l > 0 && h < 0)) {
      auto lo = left, hi = right;
      for (int i = 0; i < 64; ++i) {
        auto mid = (lo + hi) / 2;
        if (mid == lo || mid == hi)
          break;
        if ((value(mid) < 0) == (l < 0))
          lo = mid;
        else
          hi = mid;
      }
      roots.push_back((lo + hi) / 2);
    }
    if (right < 1 &&
        std::abs(h) <= 64 * std::numeric_limits<long double>::epsilon() * scale)
      roots.push_back(right);
    left = right;
  }
  return roots;
}

// On Q(r,s)=a+r*u+s*v+rs*w the first stationarity equation gives
// r=-B/A with A=|u+sw|², B=(a-p+sv).(u+sw). Substitution in the second
// gives (A*(a-p+sv)-B*(u+sw)).(A*v-B*w)=0, of degree at most five.
// The caller also minimizes on each straight edge of the bounded patch.
template <class Candidate>
inline void bilinearInterior(const Facet &face, const Point &p,
                             const std::map<size_t, Point> &xyz,
                             Candidate consider) {
  const auto &c = face.corners;
  const Point a = xyz.at(c[0]), u = xyz.at(c[1]) - a, v = xyz.at(c[3]) - a,
              w = xyz.at(c[2]) - a - u - v, e = a - p;
  const double scale = std::max({u.norm(), v.norm(), w.norm(), e.norm()});
  const Point U = u / scale, V = v / scale, W = w / scale, E = e / scale;
  const double A[] = {U.squaredNorm(), 2 * U.dot(W), W.squaredNorm()};
  const double B[] = {E.dot(U), V.dot(U) + E.dot(W), V.dot(W)};
  Polynomial f{};
  for (int i = 0; i < 3; ++i) {
    const Point q = A[i] * E - B[i] * U, d = A[i] * V - B[i] * W;
    for (int j = 0; j < 3; ++j) {
      const Point t = A[j] * V - B[j] * W;
      f[i + j] += q.dot(t);
      f[i + j + 1] += d.dot(t);
    }
  }
  for (double s : unitRoots(f, 5)) {
    const Point tangent = U + s * W;
    const double r = -(E + s * V).dot(tangent) / tangent.squaredNorm();
    if (r > 0 && r < 1) {
      Point q;
      for (int k = 0; k < 3; ++k)
        q[k] = std::fma(s, std::fma(r, w[k], v[k]), std::fma(r, u[k], a[k]));
      consider(q);
    }
  }
}

inline bool projectNodes(const Patch &main, const Point &shift,
                         std::map<size_t, Point> &xyz, double eps,
                         std::set<size_t> &moved,
                         std::map<size_t, Point> &original,
                         MooseInputGenerator::Input::MixedOrder &layout) {
  std::set<size_t> bound;
  std::vector<Sample> samples;
  double nearest = std::numeric_limits<double>::infinity();
  // At a shared edge both facets must describe the same displacement
  // interpolation. Comparing positions alone would silently weld a crack.
  std::vector<Eigen::AlignedBox3d> boxes(main.faces.size());
  for (size_t i = 0; i < main.faces.size(); ++i)
    for (auto tag : main.faces[i].corners)
      boxes[i].extend(xyz.at(tag));
  auto at = [&](size_t id, const Point &p) {
    QMap<quint64, double> chosen;
    for (size_t i = 0; i < main.faces.size(); ++i) {
      if (boxes[i].exteriorDistance(p) > eps)
        continue;
      auto weights = interpolate(main.faces[i], p, xyz, eps);
      if (weights.empty())
        continue;
      if (!chosen.isEmpty()) {
        // Zero-weight corners may differ. Make the choice of the full
        // TRI3/QUAD4 stencil independent of the order of the main faces.
        auto agreement = [](const auto &left, const auto &right) {
          for (auto it = left.cbegin(); it != left.cend(); ++it)
            if (std::abs(it.value() - right.value(it.key())) > 1e-10)
              return false;
          return true;
        };
        if (!agreement(chosen, weights) || !agreement(weights, chosen)) {
          layout.error = QString("从面节点 %1 "
                                 "在多个主面单元上的投影权重不一致，请检查共边"
                                 "节点编号或重叠面")
                             .arg(id);
          return QMap<quint64, double>{};
        }
        layout.tie_seams.insert(id);
        if (!std::lexicographical_compare(weights.keyBegin(), weights.keyEnd(),
                                          chosen.keyBegin(), chosen.keyEnd()))
          continue;
      }
      chosen = weights;
    }
    return chosen;
  };
  for (auto id : moved) {
    Point &p = xyz.at(id);
    const Point before = p + shift;
    // A shared node has two block-restricted displacement fields. Join
    // those once at the same solver index; never project the node again.
    const bool shared = layout.tie_shared.contains(id);
    auto weights = shared ? QMap<quint64, double>{{id, 1.}} : at(id, p);
    if (!layout.error.isEmpty())
      return false;
    if (weights.empty()) {
      double best = std::numeric_limits<double>::infinity();
      Point target = p;
      bool ambiguous = false;
      auto consider = [&](const Point &q) {
        double distance = (p - q).norm();
        if (distance < best - eps) {
          target = q;
          best = distance;
          ambiguous = false;
        } else if (std::abs(distance - best) <= eps &&
                   (q - target).norm() > eps)
          ambiguous = true;
      };
      auto segment = [&](size_t first, size_t last) {
        const Point a = xyz.at(first), d = xyz.at(last) - a;
        consider(a + d * std::clamp((p - a).dot(d) / d.squaredNorm(), 0., 1.));
      };
      if (layout.tie_folds || layout.tie_bilinear) {
        // Test every candidate facet, including its internal edges.
        // A QUAD4 lies in the convex hull of its four corners.
        for (size_t i = 0; i < main.faces.size(); ++i) {
          if (boxes[i].exteriorDistance(p) > best + eps)
            continue;
          const auto &face = main.faces[i];
          const auto &c = face.corners;
          if (layout.tie_bilinear) {
            bilinearInterior(face, p, xyz, consider);
            for (size_t j = 0; j < 4; ++j)
              segment(c[j], c[(j + 1) % 4]);
            continue;
          }
          const Point a = xyz.at(c.front());
          const Point n =
              (xyz.at(c[1]) - a).cross(xyz.at(c[2]) - a).normalized();
          const Point q = p - n.dot(p - a) * n;
          if (!interpolate(face, q, xyz, eps).isEmpty())
            consider(q);
          else
            for (size_t j = 0; j < c.size(); ++j)
              segment(c[j], c[(j + 1) % c.size()]);
        }
      } else
        for (const auto &[edge, _] : main.edges)
          segment(edge.first, edge.second);
      double distance = std::hypot(best, layout.tie_gap);
      if (distance > layout.tie_projection_limit) {
        nearest = std::min(nearest, distance);
        layout.tie_free.insert(id);
        samples.emplace_back(before, false);
        continue;
      }
      if (!ambiguous)
        weights = at(id, target);
      if (!layout.error.isEmpty())
        return false;
      if (ambiguous || weights.empty()) {
        layout.error = "主面最近点不唯一或无法插值，请检查分区";
        return false;
      }
      p = target;
      if (layout.tie_variable_gap) {
        ++layout.tie_offset_nodes;
        layout.tie_max_distance = std::max(layout.tie_max_distance, distance);
      } else
        ++layout.tie_edge_nodes;
    }
    if (!layout.tie_projection_adjust)
      p = before;
    if ((before - p).norm() > eps)
      original.emplace(id, before);
    if (!shared)
      bound.insert(id);
    samples.emplace_back(p, true);
    layout.tie_weights.insert(id, weights);
    auto save = [&](size_t tag) {
      const auto &pt = xyz.at(tag);
      layout.tie_points[tag] = QString("%1 %2 %3")
                                   .arg(QString::number(pt.x(), 'g', 17),
                                        QString::number(pt.y(), 'g', 17),
                                        QString::number(pt.z(), 'g', 17));
    };
    save(id);
    for (auto tag : weights.keys())
      save(tag);
  }
  if (bound.empty() &&
      (layout.tie_shared.isEmpty() || !layout.tie_free.isEmpty())) {
    layout.error = layout.tie_variable_gap && std::isfinite(nearest)
                       ? QString("所有从面节点超出位置容差，最近距离 %1")
                             .arg(nearest, 0, 'g', 9)
                       : QString("主从面没有可绑定的投影节点");
    return false;
  }
  if (!layout.tie_free.isEmpty()) {
    layout.tie_nearest_free = nearest;
    layout.tie_selector = selector(samples, 0, samples.size(), eps);
    if (layout.tie_selector.isEmpty())
      return false;
  }
  if (!layout.tie_shared.isEmpty()) {
    samples.clear();
    for (auto id : moved)
      samples.emplace_back(xyz.at(id), layout.tie_shared.contains(id));
    layout.tie_shared_selector = selector(samples, 0, samples.size(), eps);
    if (layout.tie_shared_selector.isEmpty()) {
      layout.error = "无法区分共享节点和投影节点";
      return false;
    }
  }
  moved.swap(bound);
  return true;
}

// A nonplanar bilinear QUAD4 is a ruled surface A + rU + sV + rsW.
// In the independent basis (U,V,W), every point on it has t = rs.
// QUAD8 edges have already been checked for centered midside nodes.
// Require complete rectangles in the same chart: matching only the
// corners could otherwise accept a straight chord across a curved patch.
inline bool matchBilinear(Patch &main, const Patch &secondary,
                          const std::map<size_t, Point> &xyz,
                          const std::set<size_t> &surface,
                          const std::map<size_t, int> &owner, double eps,
                          MooseInputGenerator::Input::MixedOrder &layout) {
  const auto &c = main.faces.front().corners;
  const Point a = xyz.at(c[0]), u = xyz.at(c[1]) - a, v = xyz.at(c[3]) - a,
              w = xyz.at(c[2]) - a - u - v;
  const double det = u.cross(v).dot(w);
  if (!(std::abs(det) > eps * u.norm() * v.norm())) {
    layout.error = "曲面参数退化，请检查四边形扭曲或短边";
    return false;
  }
  const Point dr = v.cross(w) / det, ds = w.cross(u) / det,
              dt = u.cross(v) / det;
  std::map<size_t, Point> chart;
  std::set<size_t> mainNodes;
  for (const auto &face : main.faces)
    mainNodes.insert(face.nodes.begin(), face.nodes.end());
  int side = 0, gapSide = 0;
  for (const auto &[id, order] : owner) {
    const Point d = xyz.at(id) - a;
    const double r = d.dot(dr), s = d.dot(ds), residual = d.dot(dt) - r * s;
    if (!std::isfinite(residual))
      return false;
    if (surface.count(id)) {
      // Both faces are rectangular in this chart. Their difference
      // along w is bilinear on each secondary rectangle, so corner
      // signs bound the gap everywhere, even between sampled nodes.
      if (std::abs(residual) * w.norm() > eps) {
        if (mainNodes.count(id)) {
          layout.error =
              QString(
                  "主面节点 %1 附近四边形翘曲，节点 %2 不在同一双线性曲面上")
                  .arg(c.front())
                  .arg(id);
          return false;
        }
        int direction = residual > 0 ? 1 : -1;
        if (gapSide && gapSide != direction) {
          layout.error = QString("从面节点 %1 附近双线性曲面交叉").arg(id);
          return false;
        }
        gapSide = direction;
      }
      chart.emplace(id, Point(r * u.norm(), s * v.norm(), 0));
    } else {
      const int direction = (residual > 0 ? 1 : -1) * (order == 1 ? 1 : -1);
      if (std::abs(residual) <= eps * (dt - s * dr - r * ds).norm() ||
          (side && side != direction)) {
        layout.error = QString("节点 %1 未通过曲面两侧实体分离检查").arg(id);
        return false;
      }
      side = direction;
    }
  }
  if (gapSide && gapSide == side) {
    layout.error = "双线性曲面主从面穿透，请检查间隙方向";
    return false;
  }
  layout.tie_variable_gap = gapSide != 0;
  const Point z = Point::UnitZ();
  std::vector<Polygon> primary;
  bool intersects = false;
  for (const Patch *patch : {static_cast<const Patch *>(&main), &secondary}) {
    if (!patch->validPerimeter(chart, eps)) {
      layout.error = "双线性曲面含重合断边或 T 形连接，请检查分区与节点编号";
      return false;
    }
    std::vector<Polygon> rectangles;
    for (const auto &face : patch->faces) {
      const auto p = polygon(face, chart, z, eps);
      bool valid = p.size() == 4;
      for (size_t i = 0; valid && i < 4; ++i) {
        const Point edge = p[(i + 1) % 4] - p[i];
        valid = std::min(std::abs(edge.x()), std::abs(edge.y())) <= eps;
      }
      if (!valid) {
        layout.error = QString("节点 %1 附近的曲面单元未沿双线性曲面的母线划分")
                           .arg(face.corners.front());
        return false;
      }
      for (const auto &prior : rectangles) {
        if (overlap(p, prior, z, eps) >
            std::min(polygonArea(p), polygonArea(prior)) * 1.e-9) {
          layout.error =
              QString("节点 %1 附近曲面单元重叠").arg(face.corners.front());
          return false;
        }
      }
      if (patch == &secondary && !intersects)
        for (const auto &q : primary)
          if (overlap(p, q, z, eps) > eps * eps) {
            intersects = true;
            break;
          }
      rectangles.push_back(p);
    }
    if (patch == &main)
      primary.swap(rectangles);
  }
  if (!side || !intersects) {
    layout.error = "双线性曲面没有共同覆盖区域";
    return false;
  }
  layout.tie_bilinear = int(main.faces.size());
  return true;
}

// Piecewise-planar interfaces may use different subdivisions and gaps.
// Require a single-valued footprint with no interpenetration.
// Agreement at the secondary nodes alone would miss a ridge between nodes.
inline bool matchFolded(const Patch &main, const Patch &secondary,
                        const Point &axis, const std::map<size_t, Point> &xyz,
                        const std::set<size_t> &surface,
                        const std::map<size_t, int> &owner, double eps,
                        MooseInputGenerator::Input::MixedOrder &layout) {
  struct Plane {
    Polygon vertices, footprint;
    Point normal;
    double area = 0;
    size_t tag;
  };
  std::vector<Plane> primary, other;
  auto collect = [&](const Patch &patch, std::vector<Plane> &planes,
                     QString label) {
    std::map<Edge, Point> adjacent;
    for (const auto &face : patch.faces) {
      const auto tag = face.corners.front();
      Polygon vertices = polygon(face, xyz, axis, eps);
      if (vertices.empty()) {
        layout.error =
            QString("%1节点 %2 附近面片退化或折回").arg(label).arg(tag);
        return false;
      }
      const Point a = vertices.front();
      const Point n = (vertices[1] - a).cross(vertices[2] - a).normalized();
      Polygon outline;
      for (auto v : vertices) {
        if (std::abs(n.dot(v - a)) > eps) {
          layout.error = QString("%1节点 %2 附近四边形翘曲，请沿折线切分")
                             .arg(label)
                             .arg(tag);
          return false;
        }
        outline.push_back(v - axis * axis.dot(v));
      }
      const double area = polygonArea(outline);
      for (const auto &prior : planes) {
        if (overlap(outline, prior.footprint, axis, eps) >
            std::min(area, prior.area) * 1.e-9) {
          layout.error =
              QString("%1节点 %2 附近面片重叠或折回").arg(label).arg(tag);
          return false;
        }
      }
      if (&patch == &main) {
        for (size_t j = 0; j < face.corners.size(); ++j) {
          const auto edge = std::minmax(
              face.corners[j], face.corners[(j + 1) % face.corners.size()]);
          auto [it, first] = adjacent.emplace(edge, n);
          if (!first && it->second.cross(n).norm() > 1.e-10)
            ++layout.tie_folds;
        }
      }
      planes.push_back({std::move(vertices), std::move(outline), n, area, tag});
    }
    return true;
  };
  if (!collect(main, primary, "主面") || !collect(secondary, other, "从面"))
    return false;
  // Over each clipped footprint the two plane heights are affine. Their
  // difference reaches both extrema on vertices, including intersections
  // of edges which need not be nodes of either mesh.
  int gapSide = 0;
  bool intersects = false;
  for (const auto &a : primary)
    for (const auto &b : other) {
      auto common = intersection(b.footprint, a.footprint, axis, eps);
      if (polygonArea(common) <= std::min(a.area, b.area) * 1.e-9)
        continue;
      intersects = true;
      for (const auto &v : common) {
        auto height = [&](const Plane &p) {
          return p.normal.dot(p.vertices.front() - v) / p.normal.dot(axis);
        };
        const double delta = height(b) - height(a);
        if (std::abs(delta) <= eps)
          continue;
        const int direction = delta > 0 ? 1 : -1;
        if (!std::isfinite(delta) || (gapSide && direction != gapSide)) {
          layout.error = QString("主面节点 %1 附近折面未完全重合，两侧面片交叉")
                             .arg(a.tag);
          return false;
        }
        gapSide = direction;
      }
    }
  if (!intersects) {
    layout.error = "折面没有共同覆盖区域";
    return false;
  }
  // Infer the solid side from the main body first. A penetrating patch
  // must be diagnosed before extrapolating a tilted plane all the way
  // to unrelated nodes in the secondary volume.
  int side = 0;
  for (int family : {1, 2}) {
    for (const auto &p : primary)
      for (auto [id, order] : owner) {
        if (order != family || surface.count(id))
          continue;
        double d = p.normal.dot(xyz.at(id) - p.vertices.front());
        int direction = (d > 0 ? 1 : -1) * (order == 1 ? 1 : -1);
        if (!std::isfinite(d) || std::abs(d) <= eps ||
            (side && direction != side)) {
          layout.error = QString("节点 %1 未通过折面两侧实体分离检查").arg(id);
          return false;
        }
        side = direction;
      }
    if (gapSide && gapSide == side) {
      layout.error = "折面未完全重合，主从面穿透，请检查间隙和折线位置";
      return false;
    }
  }
  layout.tie_variable_gap = gapSide != 0;
  if (!side || !layout.tie_folds || !main.validPerimeter(xyz, eps) ||
      !secondary.validPerimeter(xyz, eps)) {
    layout.error = "折面边界不匹配，请检查断边或未连接的分区";
    return false;
  }
  return true;
}

// A straight-edged QUAD8 with centred midsides has a bilinear geometry
// map, just like QUAD4. On a convex footprint, the tangent plane at the
// centre bounds its height to within |mixed term|/4 along the chart axis.
// Subdivide only for the separation proof. Projection and interpolation
// always use the original elements.
inline bool separatedQuads(const Polygon &lower, const Polygon &upper,
                           const Point &axis, double eps, int depth,
                           int &budget) {
  const auto common = intersection(lower, upper, axis, 0.);
  if (common.empty())
    return true;
  struct Bound {
    Point centre, slope;
    double error;
    Bound(const Polygon &p, const Point &axis) {
      centre = .25 * (p[0] + p[1] + p[2] + p[3]);
      slope = (p[2] - p[0]).cross(p[3] - p[1]);
      slope /= slope.dot(axis);
      error = .25 * std::abs(slope.dot((p[0] - p[1]) + (p[2] - p[3])));
    }
  };
  const Bound lo(lower, axis), hi(upper, axis);
  double minimum = std::numeric_limits<double>::infinity();
  for (const auto &v : common) {
    double gap = hi.slope.dot(hi.centre - v) - lo.slope.dot(lo.centre - v);
    if (!std::isfinite(gap))
      return false;
    minimum = std::min(minimum, gap);
  }
  if (minimum > lo.error + hi.error + eps)
    return true;
  if (minimum + lo.error + hi.error <= eps || !depth || --budget < 0)
    return false;
  bool splitLower = lo.error >= hi.error;
  const auto &p = splitLower ? lower : upper;
  for (int i = 0; i < 4; ++i) {
    Polygon child{p[i], .5 * (p[i] + p[(i + 1) % 4]),
                  splitLower ? lo.centre : hi.centre,
                  .5 * (p[i] + p[(i + 3) % 4])};
    if (!separatedQuads(splitLower ? child : lower, splitLower ? upper : child,
                        axis, eps, depth - 1, budget))
      return false;
  }
  return true;
}

// Both quadrilaterals are counterclockwise in one projection. A warped
// bilinear patch has two families of straight lines. In the first patch's
// coordinates the other must therefore be an axis-aligned rectangle,
// possibly rotated by a quarter turn. Reconstruct all four corners with
// that ONE affine reparameterization: bilinear interpolation then bounds
// the error everywhere, including between nodes and across subdivisions.
inline bool sameQuadSurface(const Polygon &a, const Polygon &b,
                            const Point &axis, double eps) {
  const Point u = a[1] - a[0], v = a[3] - a[0], w = a[2] - a[1] - v;
  const Point normal = u.cross(v);
  const double det = normal.dot(w);
  if (std::abs(det) <= eps * normal.norm()) {
    // In the planar case the parameter grids need not align.
    const double limit = eps * normal.dot(axis) * .5;
    if (std::abs(det) > limit)
      return false;
    return std::all_of(b.begin(), b.end(), [&](const Point &p) {
      return std::abs(normal.dot(p - a[0])) <= limit;
    });
  }
  const Point dr = v.cross(w) / det, ds = w.cross(u) / det;
  for (int start : {0, 1}) {
    const Point p = b[start] - a[0], q = b[start + 2] - a[0];
    const double r[] = {dr.dot(p), dr.dot(q)}, s[] = {ds.dot(p), ds.dot(q)};
    // Preserve the sign of the projected Jacobian. The opposite branch
    // of the same quadratic surface can project onto the same footprint.
    if (!((r[1] - r[0]) * (s[1] - s[0]) > 0))
      continue;
    bool aligned = true;
    for (int i = 0; i < 4; ++i) {
      const double x = r[i == 1 || i == 2], y = s[i >= 2];
      const Point target = a[0] + x * u + y * v + x * y * w;
      if (!((target - b[(start + i) % 4]).norm() <= eps) ||
          !((u + y * w).cross(v + x * w).dot(axis) > 0)) {
        aligned = false;
        break;
      }
    }
    if (aligned)
      return true;
  }
  return false;
}

// Require a common, single-valued chart. For coincident surfaces compare
// the original perimeters and check every positive-area overlap. Otherwise
// require a certified positive gap, without shared nodes.
inline bool matchQuadPanels(const Patch &main, const Patch &secondary,
                            const std::map<size_t, Point> &xyz,
                            const std::set<size_t> &surface,
                            const std::map<size_t, int> &owner, double eps,
                            MooseInputGenerator::Input::MixedOrder &layout) {
  Point axis = Point::Zero();
  for (const auto &face : main.faces) {
    const auto &c = face.corners;
    if (c.size() != 4)
      return false;
    const Point n =
        (xyz.at(c[2]) - xyz.at(c[0])).cross(xyz.at(c[3]) - xyz.at(c[1]));
    axis += axis.dot(n) < 0 ? -n : n;
  }
  if (!(axis.norm() > eps * eps))
    return false;
  axis.normalize();
  const Point origin = xyz.at(main.faces.front().corners.front());
  double low = 0, high = 0;
  std::map<size_t, Point> chart;
  for (auto id : surface) {
    const Point v = xyz.at(id) - origin;
    double h = axis.dot(v);
    chart.emplace(id, v - h * axis);
    low = std::min(low, h);
    high = std::max(high, h);
  }
  int sign = 0;
  for (const auto &[id, order] : owner) {
    if (surface.count(id))
      continue;
    double h = axis.dot(xyz.at(id) - origin);
    int direction = (h > high + eps  ? 1
                     : h < low - eps ? -1
                                     : 0) *
                    (order == 2 ? 1 : -1);
    if (!direction || (sign && sign != direction))
      return false;
    sign = direction;
  }
  if (!sign)
    return false;
  axis *= sign;
  std::vector<Polygon> primary, otherPanels;
  bool covered = false;
  bool coincident = main.coveredBy(secondary, xyz, eps) &&
                    secondary.coveredBy(main, xyz, eps);
  for (const Patch *patch : {&main, &secondary}) {
    if (!patch->validPerimeter(chart, eps))
      return false;
    std::vector<Polygon> footprints;
    for (const auto &face : patch->faces) {
      auto outline = polygon(face, chart, axis, eps);
      if (outline.size() != 4)
        return false;
      for (const auto &prior : footprints)
        if (overlap(outline, prior, axis, eps) >
            std::min(polygonArea(outline), polygonArea(prior)) * 1.e-9)
          return false;
      footprints.push_back(outline);
      auto panel = polygon(face, xyz, axis, eps);
      if (panel.size() != 4)
        return false;
      for (auto &v : panel)
        v -= origin;
      if (patch == &main) {
        primary.push_back(panel);
        continue;
      }
      otherPanels.push_back(panel);
      double area = 0.;
      for (const auto &other : primary) {
        double extent = overlap(outline, other, axis, 0.);
        if (extent <= eps * eps)
          continue;
        covered = true;
        if (coincident && sameQuadSurface(other, panel, axis, eps))
          area += extent;
      }
      const double expected = polygonArea(outline);
      coincident &= std::abs(area - expected) <= eps * std::sqrt(expected);
    }
  }
  if (!covered)
    return false;
  if (!coincident) {
    if (!layout.tie_shared.isEmpty())
      return false;
    for (size_t i = 0; i < otherPanels.size(); ++i)
      for (const auto &other : primary) {
        int budget = 8192;
        if (!separatedQuads(other, otherPanels[i], axis, eps, 16, budget)) {
          layout.error =
              QString(
                  "节点 %1 附近无法确认曲面正间隙，请检查穿透、交叉或过小间隙")
                  .arg(secondary.faces[i].corners.front());
          return false;
        }
      }
  }
  layout.tie_folds = 0;
  layout.tie_bilinear = int(main.faces.size());
  layout.tie_variable_gap = !coincident;
  layout.error.clear();
  return true;
}

inline bool matchPlanes(int mainTag, int secondaryTag, double area, bool nodal,
                        const QVariantMap &options,
                        const std::map<size_t, int> &owner,
                        MooseInputGenerator::Input::MixedOrder &layout) {
  std::vector<size_t> ids;
  std::vector<double> coords, param;
  gmsh::model::mesh::getNodes(ids, coords, param, -1, -1, false, false);
  std::map<size_t, Point> xyz;
  for (size_t i = 0; i < ids.size(); ++i)
    xyz.emplace(ids[i], Point(&coords.at(3 * i)));
  const double eps = std::sqrt(area) * 1e-10;
  Patch main, secondary;
  if (!main.read(mainTag, 1, xyz, eps) ||
      !secondary.read(secondaryTag, 2, xyz, eps))
    return false;
  if (!layout.tie_shared.isEmpty()) {
    // Standard node-to-surface excludes common node IDs, including
    // quadratic edge nodes used as vertices by the linear side. Validate
    // the edge incidence before accepting a shared displacement DOF.
    QSet<quint64> primary, vertices, common;
    std::map<size_t, Edge> midpoint;
    for (const auto &f : main.faces)
      for (auto tag : f.corners)
        primary.insert(tag);
    for (const auto &f : secondary.faces) {
      const auto n = f.corners.size();
      for (size_t k = 0; k < n; ++k) {
        const auto a = f.corners[k], b = f.corners[(k + 1) % n],
                   mid = f.nodes[n + k];
        vertices.insert(a);
        if (primary.contains(a))
          common.insert(a);
        if (!primary.contains(mid))
          continue;
        const Edge edge = std::minmax(a, b);
        if (midpoint.emplace(mid, edge).first->second != edge) {
          layout.error = "共享边中点对应多条不同的边，请检查网格连接";
          return false;
        }
        common.insert(mid);
        layout.tie_shared_mids.insert(mid);
      }
    }
    if (vertices.intersects(layout.tie_shared_mids)) {
      layout.error = "从面节点同时作为角点和边中点，请检查网格连接";
      return false;
    }
    if (common != layout.tie_shared) {
      layout.error = "共享节点必须同时位于所选主从面上";
      return false;
    }
  }
  Point origin = xyz.at(main.first[0]);
  Point normal =
      (xyz.at(main.first[1]) - origin).cross(xyz.at(main.first[2]) - origin);
  if (!(normal.norm() > eps * eps))
    return false;
  normal.normalize();
  const Point second = xyz.at(secondary.first.front());
  double gap = normal.dot(second - origin);
  if (!std::isfinite(gap))
    return false;
  if (std::abs(gap) <= eps)
    gap = 0;
  std::set<size_t> surface, moved;
  for (int tag : {mainTag, secondaryTag}) {
    gmsh::model::mesh::getNodesForPhysicalGroup(2, tag, ids, coords);
    surface.insert(ids.begin(), ids.end());
    if (tag == secondaryTag)
      moved.insert(ids.begin(), ids.end());
  }
  const bool folded =
      std::any_of(surface.begin(), surface.end(), [&](size_t id) {
        return std::abs(normal.dot(xyz.at(id) -
                                   (moved.count(id) ? second : origin))) > eps;
      });
  if (folded) {
    if (!nodal) {
      layout.error = "非平面绑定请选择节点到面，并确认主从面没有穿透";
      return false;
    }
    // Fix both the local interpolation coordinates and the footprint axis
    // across permutations and reversed windings of the main facets.
    for (auto &face : main.faces) {
      auto &c = face.corners;
      std::rotate(c.begin(), std::min_element(c.begin(), c.end()), c.end());
      if (c[1] > c.back())
        std::reverse(c.begin() + 1, c.end());
      face.nodes = c;
    }
    std::sort(main.faces.begin(), main.faces.end(),
              [](const Facet &a, const Facet &b) { return a.corners < b.corners; });
    const auto &first = main.faces.front().corners;
    normal = (xyz.at(first[1]) - xyz.at(first[0]))
                 .cross(xyz.at(first[2]) - xyz.at(first[0]));
    if (!(normal.norm() > eps * eps))
      return false;
    normal.normalize();
    const bool warped =
        first.size() == 4 &&
        std::abs(normal.dot(xyz.at(first[3]) - xyz.at(first[0]))) > eps;
    const bool matched = warped ? matchBilinear(main, secondary, xyz, surface,
                                                owner, eps, layout)
                                : matchFolded(main, secondary, normal, xyz,
                                              surface, owner, eps, layout);
    if (!matched &&
        !matchQuadPanels(main, secondary, xyz, surface, owner, eps, layout))
      return false;
    gap = 0;
  } else {
    // The plane must separate the two volume families. Never tie through a
    // solid or leave an unselected, coincident region free to interpenetrate.
    int sign = gap == 0 ? 0 : (gap > 0 ? -1 : 1);
    for (auto [id, order] : owner) {
      double distance = normal.dot(xyz.at(id) - (order == 1 ? origin : second));
      if (!std::isfinite(distance))
        return false;
      if (surface.count(id)) {
        if (std::abs(distance) > eps)
          return false;
      } else {
        if (std::abs(distance) <= eps)
          return false;
        int direction = (distance > 0 ? 1 : -1) * (order == 1 ? 1 : -1);
        if (sign && direction != sign)
          return false;
        sign = direction;
      }
    }
    if (!sign)
      return false;
  }
  const Point shift = gap * normal;
  for (auto id : moved)
    xyz.at(id) -= shift;
  layout.tie_default_tolerance =
      (nodal ? .05 : .1) * main.lengthSum / main.facets;
  layout.tie_gap = std::abs(gap);
  std::map<size_t, Point> original;
  if (nodal) {
    if (!folded)
      for (const auto &f : main.faces)
        if (polygon(f, xyz, normal, eps).empty())
          return false;
    bool valid = false;
    double limit = options.value("tolerance", layout.tie_default_tolerance)
                       .toDouble(&valid);
    if (!valid || !std::isfinite(limit) || limit < 0) {
      layout.error = "绑定位置容差必须是非负有限数";
      return false;
    }
    layout.tie_projection_adjust = options.value("adjust", true).toBool();
    layout.tie_projection_limit = limit;
    if (!projectNodes(main, shift, xyz, eps, moved, original, layout))
      return false;
  } else if ((!main.coveredBy(secondary, xyz, eps) ||
              !secondary.coveredBy(main, xyz, eps)) &&
             !classify(main, secondary, normal, xyz, eps, gap, moved, layout))
    return false;
  for (auto id : moved)
    layout.tie_bound.insert(id);
  for (auto id : layout.tie_free)
    xyz.at(id) += shift;
  layout.tie_nodes = int(moved.size());
  if (nodal && (layout.tie_edge_nodes || layout.tie_offset_nodes)) {
    if (original.empty())
      return true;
    // ParsedNodeTransformGenerator evaluates all axes at the original
    // coordinates, for every mesh node. Include the zero-motion nodes.
    moved.clear();
    for (const auto &[id, before] : original)
      moved.insert(id);
    for (int axis = 0; axis < 3; ++axis) {
      std::vector<Sample> deltas;
      bool changed = false;
      for (const auto &[id, point] : xyz) {
        const Point &old = moved.count(id) ? original.at(id) : point;
        double delta = point[axis] - old[axis];
        changed |= delta != 0;
        deltas.emplace_back(old, delta);
      }
      if (!changed)
        continue;
      QString delta = selector(deltas, 0, deltas.size(), eps);
      if (delta.isEmpty()) {
        layout.tie_adjust_error = "无法区分边缘调整节点与其他网格节点";
        return true;
      }
      layout.tie_transform << QString("    %1_function = '(%1)+(%2)'")
                                  .arg(QString("xyz").mid(axis, 1), delta);
    }
  } else {
    if (!gap || (nodal && !layout.tie_projection_adjust))
      return true;

    // MOOSE applies the expression to the whole file mesh, before adding
    // midpoints. Prove that the selection slab contains only secondary nodes.
    for (const auto &[id, p] : xyz)
      if (!moved.count(id) && !layout.tie_free.contains(id) &&
          !(std::abs(normal.dot(p - second)) > 4 * eps)) {
        layout.tie_adjust_error = "从面附近存在其他节点，无法单独调整初始位置";
        return true;
      }
    auto num = [](double v) { return QString::number(v, 'g', 17); };
    QStringList terms;
    const QString axes = "xyz";
    for (int i = 0; i < 3; ++i)
      if (normal[i] != 0)
        terms << QString("(%1-(%2))*(%3)")
                     .arg(axes.mid(i, 1), num(second[i]), num(normal[i]));
    QString condition =
        QString("abs(%1)<%2").arg(terms.join('+'), num(2 * eps));
    if (!layout.tie_free.isEmpty()) {
      std::vector<Sample> nodes;
      for (auto id : moved)
        nodes.push_back({xyz.at(id) + shift, true});
      for (auto id : layout.tie_free)
        nodes.push_back({xyz.at(id), false});
      QString subset = selector(nodes, 0, nodes.size(), eps);
      if (subset.isEmpty()) {
        layout.tie_adjust_error = "无法区分绑定与未绑定的从面节点";
        return true;
      }
      condition = "(" + condition + ") & (" + subset + ")";
    }
    for (int i = 0; i < 3; ++i)
      if (shift[i] != 0)
        layout.tie_transform
            << QString("    %1_function = 'if(%2,%1-(%3),%1)'")
                   .arg(axes.mid(i, 1), condition, num(shift[i]));
  }

  namespace m = gmsh::model::mesh;
  gmsh::vectorpair faces;
  gmsh::model::getPhysicalGroups(faces, 2);
  for (auto [dim, tag] : faces) {
    m::getNodesForPhysicalGroup(dim, tag, ids, coords);
    if (std::any_of(ids.begin(), ids.end(),
                    [&](size_t id) { return moved.count(id); })) {
      std::string name;
      gmsh::model::getPhysicalName(dim, tag, name);
      layout.tie_adjacent.insert(QString::fromStdString(name));
    }
  }
  // Only the disposable ScopedGmshFileModel is modified for this preflight.
  for (auto id : moved) {
    const auto &p = xyz.at(id);
    m::setNode(id, {p.x(), p.y(), p.z()}, {});
  }
  std::vector<int> types;
  m::getElementTypes(types, 3);
  for (int type : types) {
    std::vector<size_t> cells, nodes;
    std::vector<double> det;
    m::getElementsByType(type, cells, nodes);
    m::getElementQualities(cells, det, "minDetJac");
    if (det.size() != cells.size() ||
        std::any_of(det.begin(), det.end(),
                    [](double d) { return !std::isfinite(d) || d <= 0; }))
      layout.tie_adjust_error = "调整初始位置后单元无效，请检查间隙或网格";
  }
  return true;
}
} // namespace gmp::mortar
