#pragma once
#include "PressureArea.h"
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

inline bool coincident(int mainTag, int secondaryTag, double area,
                       const std::map<size_t, int> &owner) {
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
  std::set<size_t> surface;
  for (int tag : {mainTag, secondaryTag}) {
    gmsh::model::mesh::getNodesForPhysicalGroup(2, tag, ids, coords);
    surface.insert(ids.begin(), ids.end());
  }
  // The plane must separate the two volume families. Never tie through a
  // solid or leave an unselected, coincident region free to interpenetrate.
  int sign = 0;
  for (auto [id, order] : owner) {
    double distance = normal.dot(xyz.at(id) - origin);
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
  return sign && main.coveredBy(secondary, xyz, eps) &&
         secondary.coveredBy(main, xyz, eps);
}
} // namespace gmp::mortar
