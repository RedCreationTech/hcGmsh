#pragma once
#include "CaeNumericForm.h"
#include <QStringList>
class vtkMultiBlockDataSet;
class vtkPolyData;

namespace gmp::tensor {
// Keep the location in the internal key. A nodal tensor and an element
// tensor may have the same display name and unrelated values.
inline bool isComplex(const QString &id) { return id.startsWith("phasor:"); }
inline bool isTensor(const QString &id) {
  return id.startsWith("tensor:") || isComplex(id);
}
inline bool atNodes(const QString &id) {
  return !id.startsWith("tensor:C:") && !id.startsWith("phasor:C:");
}
inline QString name(const QString &id) { return isTensor(id) ? id.mid(9) : id; }
inline QString label(const QString &id) {
  if (!isTensor(id))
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
struct Options {
  QString field, displacement;
  int quantity = AllPrincipal;
  bool original = false, warped = false;
  double deformation = 1., factor = 1., offset[3] = {};
  history::NumericForm form;
};
bool evaluate(vtkMultiBlockDataSet *mesh, const Options &opts,
              vtkPolyData *output, double &cycleBound);
} // namespace gmp::tensor
