#pragma once
#include "ScopedGmshFileModel.h"
#include "gmp/MooseSnapshot.h"
#include "gmp/PhysicalGroupManifest.h"
#include <QFileInfo>
#include <QSet>
#include <cmath>
#include <map>

namespace gmp::pressure {
// Count neighbours using the primary nodes, including neighbours of a
// different order. Only after that check may we match the full face.
using Face = std::vector<std::size_t>;

inline bool sameFace(const Face &a, const Face &b, int corners) {
  if (corners < 3 || corners > 4 || a.size() != b.size())
    return false;
  // Gmsh lists one midside node per successive edge for TRI6, QUAD8
  // and QUAD9. A reversed winding reverses the edge *before* each vertex.
  if (a.size() > size_t(2 * corners + 1)) {
    auto x = a, y = b;
    std::sort(x.begin(), x.end());
    std::sort(y.begin(), y.end());
    return x == y;
  }
  if (a.size() != size_t(corners) && a.size() != size_t(2 * corners) &&
      a.size() != size_t(2 * corners + 1))
    return false;
  if (a.size() == size_t(2 * corners + 1) && a.back() != b.back())
    return false;
  for (int i = 0; i < corners; ++i) {
    if (a[0] != b[i])
      continue;
    for (int d : {1, -1}) {
      bool match = true;
      for (int j = 0; j < corners; ++j) {
        int k = (i + d * j + corners) % corners;
        int edge = d == 1 ? k : (k + corners - 1) % corners;
        if (a[j] != b[k] || (a.size() > size_t(corners) &&
                             a[corners + j] != b[corners + edge])) {
          match = false;
          break;
        }
      }
      if (match)
        return true;
    }
  }
  return false;
}

// The norm of the cross product of two tangents is generally not a
// polynomial on a curved face. Compare a Gauss rule with four children
// on the same isoparametric element, refusing an unconverged estimate.
class AreaRule {
  bool triangle;
  std::vector<double> points, weights, local, jac, det, xyz;
  struct Patch {
    double x, y, scale;
  };
  double sample(std::size_t element, Patch p) {
    for (size_t i = 0; i < weights.size(); ++i) {
      local[3 * i] = p.x + p.scale * points[3 * i];
      local[3 * i + 1] = p.y + p.scale * points[3 * i + 1];
    }
    gmsh::model::mesh::getJacobian(element, local, jac, det, xyz);
    if (det.size() != weights.size())
      return 0;
    double sum = 0;
    for (size_t i = 0; i < weights.size(); ++i) {
      if (!std::isfinite(det[i]) || det[i] <= 0)
        return 0;
      sum += weights[i] * det[i];
    }
    return sum * p.scale * p.scale;
  }
  double refine(std::size_t element, Patch p, double coarse, int depth) {
    double h = p.scale * .5;
    // The middle triangle is a half-size copy rotated through 180 degrees.
    double x0 = triangle ? p.x : p.x - h;
    double y0 = triangle ? p.y : p.y - h;
    Patch parts[] = {{p.x + h, p.y + h, triangle ? -h : h},
                     {p.x + h, y0, h},
                     {x0, p.y + h, h},
                     {x0, y0, h}};
    double area[4], sum = 0;
    for (int i = 0; i < 4; ++i) {
      area[i] = sample(element, parts[i]);
      if (!(area[i] > 0))
        return 0;
      sum += area[i];
    }
    if (std::abs(sum - coarse) <= sum * 1.e-10)
      return sum;
    if (!depth)
      return 0;
    sum = 0;
    for (int i = 0; i < 4; ++i) {
      auto a = refine(element, parts[i], area[i], depth - 1);
      if (!(a > 0))
        return 0;
      sum += a;
    }
    return sum;
  }

public:
  AreaRule(int type, int corners) : triangle(corners == 3) {
    gmsh::model::mesh::getIntegrationPoints(type, "Gauss6", points, weights);
    local.resize(points.size());
  }
  double area(std::size_t element) {
    if (weights.empty() || points.size() != 3 * weights.size())
      return 0;
    Patch p{0, 0, 1};
    auto a = sample(element, p);
    return a > 0 ? refine(element, p, a, 6) : 0;
  }
};
inline QMap<QString, double>
exteriorAreas(const PhysicalGroupManifest &mesh, const QSet<QString> &names,
              QMap<QString, QString> *errors = nullptr, bool separateOrders = false) {
  if (errors)
    errors->clear();
  bool ok = false;
  if (names.isEmpty() || mesh.mesh_dim != 3 ||
      QFileInfo(mesh.mesh_path).suffix().toLower() != "msh" ||
      sha256_file_hex(mesh.mesh_path, &ok) != mesh.mesh_sha256 || !ok)
    return {};
  namespace m = gmsh::model::mesh;
  try {
    ScopedGmshFileModel file(mesh.mesh_path);
    gmsh::vectorpair groups;
    gmsh::model::getPhysicalGroups(groups, 2);
    QMap<QString, double> areas;
    struct Membership {
      QMap<QString, Face> groups;
      int owners = 0;
    };
    std::map<Face, Membership> requested;
    QSet<QString> invalid;
    auto reject = [&](const QString &name, const QString &reason) {
      invalid.insert(name);
      if (errors)
        errors->insert(name, reason);
    };
    for (auto [dim, tag] : groups) {
      std::string label;
      gmsh::model::getPhysicalName(dim, tag, label);
      auto name = QString::fromStdString(label);
      if (!names.contains(name) || !mesh.has_group(name, 2))
        continue;
      if (areas.contains(name))
        invalid.insert(name);
      std::vector<int> entities;
      gmsh::model::getEntitiesForPhysicalGroup(2, tag, entities);
      long double area = 0;
      for (int entity : entities) {
        std::vector<int> types;
        m::getElementTypes(types, 2, entity);
        for (int type : types) {
          Face elements, nodes;
          m::getElementsByType(type, elements, nodes, entity);
          if (elements.empty() || nodes.empty() ||
              nodes.size() % elements.size())
            return {};
          std::string kind;
          int dim, order, count, corners;
          std::vector<double> coords;
          m::getElementProperties(type, kind, dim, order, count, coords,
                                  corners);
          auto stride = nodes.size() / elements.size();
          if ((corners != 3 && corners != 4) || stride < size_t(corners))
            return {};
          AreaRule rule(type, corners);
          for (size_t i = 0; i < elements.size(); ++i) {
            auto it = nodes.begin() + i * stride;
            Face key(it, it + corners);
            std::sort(key.begin(), key.end());
            // A mixed-order tie has two traces with the same corners.
            // Pressure still counts all adjacent cells regardless of order.
            if (separateOrders)
              key.push_back(stride);
            auto &membership = requested[std::move(key)].groups;
            if (membership.contains(name))
              reject(name, "所选区域包含重复面。");
            membership.insert(name, Face(it, it + stride));
            if (type != 2) {
              auto a = rule.area(elements[i]);
              if (!(a > 0) || !std::isfinite(a))
                reject(name, "曲面面积未收敛，请检查单元质量。");
              area += a;
            }
          }
          if (type == 2) {
            // Constant Jacobian. Evaluate all linear triangles in one call.
            std::vector<double> jac, det, xyz;
            m::getJacobians(type, {1. / 3, 1. / 3, 0}, jac, det, xyz, entity);
            if (det.size() != elements.size())
              return {};
            for (double d : det) {
              if (!(d > 0) || !std::isfinite(d))
                reject(name, "三角形面积无效。");
              area += d * .5;
            }
          }
        }
      }
      if (std::isfinite(area) && area > 0)
        areas[name] = double(area);
    }
    if (requested.empty())
      return {};
    std::vector<int> volumes;
    m::getElementTypes(volumes, 3);
    for (int type : volumes) {
      std::string kind;
      int dim, order, count, corners;
      std::vector<double> local;
      m::getElementProperties(type, kind, dim, order, count, local, corners);
      Face elements, nodes;
      m::getElementsByType(type, elements, nodes);
      // Number of triangular and quadrilateral faces for each volume family.
      int tri = 0, quad = 0;
      switch (corners) {
      case 4:
        tri = 4;
        break;
      case 5:
        tri = 4;
        quad = 1;
        break;
      case 6:
        tri = 2;
        quad = 3;
        break;
      case 8:
        quad = 6;
        break;
      default:
        return {};
      }
      for (int shape : {3, 4}) {
        const auto n = elements.size() * (shape == 3 ? tri : quad);
        if (!n)
          continue;
        Face faces;
        m::getElementFaceNodes(type, shape, faces);
        if (faces.empty() || faces.size() % n)
          return {};
        const auto stride = faces.size() / n;
        if (stride < size_t(shape))
          return {};
        Face face;
        for (auto it = faces.begin(); it != faces.end(); it += stride) {
          face.assign(it, it + shape);
          std::sort(face.begin(), face.end());
          if (separateOrders)
            face.push_back(stride);
          auto found = requested.find(face);
          if (found == requested.end())
            continue;
          auto &member = found->second;
          ++member.owners;
          Face full(it, it + stride);
          for (auto group = member.groups.cbegin();
               group != member.groups.cend(); ++group)
            if (!sameFace(group.value(), full, shape))
              reject(group.key(),
                     "面节点与实体面不匹配，请检查单元阶次和边中点。");
        }
      }
    }
    for (const auto &entry : requested)
      if (entry.second.owners != 1)
        for (auto i = entry.second.groups.cbegin();
             i != entry.second.groups.cend(); ++i) {
          invalid.insert(i.key());
          if (errors)
            errors->insert(i.key(),
                           entry.second.owners > 1
                               ? "所选面有多个相邻实体，不能作为外表面。"
                               : "所选面没有相邻实体。");
        }
    for (const auto &name : invalid)
      areas.remove(name);
    return areas;
  } catch (...) {
    return {};
  }
}
} // namespace gmp::pressure
