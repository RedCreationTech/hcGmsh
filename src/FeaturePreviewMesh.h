#pragma once
#include "gmp/OccBridge.h"
#include <QScopeGuard>
#include <gmsh.h>

namespace gmp {

// A small bore can leave very thin tetrahedra between the two swept
// surfaces. Use Gmsh's optional second optimizer for those previews only.
// Never change the project's mesh recipe or require a separate executable.
inline bool mesh_feature_preview(const QString &path, QString *error, bool hollowHelix) {
  if (!hollowHelix)
    return mesh_current_model(path, error);
  double optimize = 0., netgen = 0.;
  std::string features;
  gmsh::option::getNumber("Mesh.Optimize", optimize);
  gmsh::option::getNumber("Mesh.OptimizeNetgen", netgen);
  gmsh::option::getString("General.BuildOptions", features);
  if (!optimize || netgen || features.find("Netgen") == std::string::npos)
    return mesh_current_model(path, error);
  gmsh::option::setNumber("Mesh.OptimizeNetgen", 1.);
  auto restore = qScopeGuard([&] { gmsh::option::setNumber("Mesh.OptimizeNetgen", netgen); });
  return mesh_current_model(path, error);
}

} // namespace gmp
