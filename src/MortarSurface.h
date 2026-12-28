#pragma once
#include "PressureArea.h"
#include "gmp/MooseInputGenerator.h"
#include <Eigen/Geometry>
#include <set>

namespace gmp::mortar {
using Point = Eigen::Vector3d;
using Edge = std::pair<size_t, size_t>;

// Compare the actual perimeters in both directions. A long main edge may
// correspond to multiple short secondary edges. Equal areas alone cannot
// distinguish a complete interface from a translated or perforated one.
struct Patch {
  std::map<Edge, int> edges;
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

inline bool matchPlanes(int mainTag, int secondaryTag, double area,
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
  const Point shift = gap * normal;
  for (auto id : moved)
    xyz.at(id) -= shift;
  if (!sign || !main.coveredBy(secondary, xyz, eps) ||
      !secondary.coveredBy(main, xyz, eps))
    return false;
  layout.tie_default_tolerance = .1 * main.lengthSum / main.facets;
  layout.tie_gap = std::abs(gap);
  layout.tie_nodes = int(moved.size());
  if (!gap)
    return true;

  // MOOSE applies the expression to the whole file mesh, before adding
  // midpoints. Prove that the selection slab contains only secondary nodes.
  for (const auto &[id, p] : xyz)
    if (!moved.count(id) && !(std::abs(normal.dot(p - second)) > 4 * eps)) {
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
  for (int i = 0; i < 3; ++i)
    if (shift[i] != 0)
      layout.tie_transform
          << QString("    %1_function = 'if(abs(%2)<%3,%1-(%4),%1)'")
                 .arg(axes.mid(i, 1), terms.join('+'), num(2 * eps),
                      num(shift[i]));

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
