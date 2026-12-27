#pragma once
#include "ScopedGmshFileModel.h"
#include "gmp/MooseSnapshot.h"
#include "gmp/PhysicalGroupManifest.h"
#include <QFileInfo>
#include <QSet>
#include <cmath>
#include <map>

namespace gmp::pressure {
// A Gmsh physical surface alone says nothing about which side takes the load.
// Match all nodes (including midside nodes) to exactly one volume face.
using Face = std::vector<std::size_t>;
inline QMap<QString, double> exteriorAreas(const PhysicalGroupManifest &mesh,
                                           const QSet<QString> &names) {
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
      QSet<QString> groups;
      int owners = 0;
    };
    std::map<Face, Membership> requested;
    QSet<QString> invalid;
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
          auto stride = nodes.size() / elements.size();
          for (auto it = nodes.begin(); it != nodes.end(); it += stride) {
            Face face(it, it + stride);
            std::sort(face.begin(), face.end());
            auto &groups = requested[std::move(face)].groups;
            if (groups.contains(name))
              invalid.insert(name);
            groups.insert(name);
          }
          // Integrate on the undeformed isoparametric element, not its bounding
          // box.
          std::vector<double> local, weights, jac, det, xyz;
          m::getIntegrationPoints(type, "Gauss6", local, weights);
          m::getJacobians(type, local, jac, det, xyz, entity);
          if (weights.empty() || det.size() != weights.size() * elements.size())
            return {};
          for (size_t i = 0; i < det.size(); ++i) {
            if (!std::isfinite(det[i]) || det[i] <= 0)
              invalid.insert(name);
            area += det[i] * weights[i % weights.size()];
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
        Face face;
        for (auto it = faces.begin(); it != faces.end(); it += stride) {
          face.assign(it, it + stride);
          std::sort(face.begin(), face.end());
          auto found = requested.find(face);
          if (found != requested.end())
            ++found->second.owners;
        }
      }
    }
    for (const auto &entry : requested)
      if (entry.second.owners != 1)
        invalid.unite(entry.second.groups);
    for (const auto &name : invalid)
      areas.remove(name);
    return areas;
  } catch (...) {
    return {};
  }
}
} // namespace gmp::pressure
