#pragma once
#include "CaeNumericForm.h"
#include <QStringList>
#include <array>
#include <optional>
#include <vector>
class vtkMultiBlockDataSet;
class vtkDataSet;
class vtkPolyData;

namespace gmp::tensor {
// Keep the location in the internal key. A nodal tensor and an element
// tensor may have the same display name and unrelated values.
inline bool isCellVector(const QString &id) {
  return id.startsWith("vector:C:") || id.startsWith("vphase:C:");
}
inline bool isComplex(const QString &id) {
  return id.startsWith("phasor:") || id.startsWith("vphase:C:");
}
inline bool isTensor(const QString &id) {
  return id.startsWith("tensor:") || id.startsWith("phasor:");
}
inline bool atNodes(const QString &id) {
  return !isCellVector(id) && !id.startsWith("tensor:C:") &&
         !id.startsWith("phasor:C:");
}
inline QString name(const QString &id) {
  return isTensor(id) || isCellVector(id) ? id.mid(9) : id;
}
inline QString label(const QString &id) {
  if (!isTensor(id) && !isCellVector(id))
    return id;
  return (isComplex(id) ? "* " : "") + name(id) +
         (atNodes(id) ? " · 节点" : " · 单元形心");
}
enum Quantity {
  AllPrincipal = -1,
  Max,
  Mid,
  Min,
  AbsMax,
  AllDirect,
  D11,
  D22,
  D33
};
QStringList refinements(const QString &id);
QStringList fields(vtkMultiBlockDataSet *mesh);
using Basis = std::array<std::array<double, 3>, 3>;
inline constexpr Basis globalAxes{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
using Target = std::optional<Basis>;
enum class System { Cartesian, Cylindrical, Spherical };
struct Spatial {
  System system;
  std::array<double, 3> origin;
  Basis reference;
  bool deformed;
  Basis at(const double *point, bool *singular = nullptr) const;
};
void attachCenters(vtkDataSet *grid, bool deformed);
void extractNodalAxes(vtkPolyData *surface, bool enabled,
                      std::vector<Basis> &nodes);
void transformSurface(vtkPolyData *surface, const Target &target,
                      const std::optional<Spatial> &space,
                      const std::vector<Basis> &nodes, bool &singular);
// Map a point from the current moving frame back to its reference pose.
// Translation applies to positions only, never to forces or directions.
struct RigidMotion {
  Basis rotation{};
  std::array<double, 3> initial, current;
  void rotate(double *v) const;
  void restore(double *point) const;
  void displacement(const double *origin, double *delta) const;
};
struct Options {
  const RigidMotion *rigid = nullptr;
  std::optional<Spatial> space;
  Target target;
  bool nodalAxes = false;
  QString field, displacement;
  int quantity = AllPrincipal;
  bool original = false, warped = false;
  double deformation = 1., factor = 1., offset[3] = {};
  history::NumericForm form;
};
bool evaluate(vtkMultiBlockDataSet *mesh, const Options &opts,
              vtkPolyData *output, double &cycleBound);
} // namespace gmp::tensor
