#pragma once
#include "CaeMovingFrame.h"
#include <QHash>
#include <vtkCompositeDataGeometryFilter.h>
#include <vtkSmartPointer.h>
class vtkDataArray;
namespace gmp {
// Retain the solver's two arrays for the current surface only. A harmonic
// frame projects into a shallow copy, never back into the reader or history.
class ComplexGeometry final : public vtkCompositeDataGeometryFilter {
public:
  static ComplexGeometry *New();
  vtkTypeMacro(ComplexGeometry, vtkCompositeDataGeometryFilter);
  using Form = history::NumericForm;
  Form form;
  tensor::Target displayAxes;
  std::optional<SessionFrame> movingFrame;
  bool includeDeformation = true;
  bool singular = false;
  std::optional<tensor::Spatial> space;
  const tensor::Basis &nodeAxes(vtkIdType i) const {
    return space ? nodes[i] : *displayAxes;
  }
  // Projected components are point data. The shape always uses world
  // vectors from the same frame, kept separate from the field selector.
  static int warpAssociation(vtkPolyData *frame, const char *name);
  static vtkDataArray *worldVector(vtkPolyData *frame, const char *name);
  bool available() const { return !pairs.isEmpty(); }
  bool contains(const QString &key) const { return pairs.contains(key); }
  double amplitude(const QString &key, int component, double fallback) const;
  double harmonicFrame(vtkPolyData *frame, const QString &primary,
                       double angle) const;

protected:
  int RequestCompositeData(vtkInformation *, vtkInformationVector **,
                           vtkInformationVector *) override;

private:
  double project(vtkPolyData *frame, const QString &key, Form numeric) const;
  struct Pair {
    vtkSmartPointer<vtkDataArray> real, imag;
    double bound = 0;
    mutable double componentBounds[3] = {};
  };
  std::vector<tensor::Basis> nodes;
  QHash<QString, Pair> pairs;
};
} // namespace gmp
