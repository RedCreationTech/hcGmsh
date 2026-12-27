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
  bool nodal = false;
  bool hasNodeAxes() const { return displayAxes || !nodes.empty(); }
  std::optional<SessionFrame> movingFrame;
  bool includeDeformation = true;
  bool singular = false;
  QString angularName;
  QString rigidName;
  bool adjustShape = false;
  std::optional<tensor::RigidMotion> correction;
  bool relativeShape() const { return correction.has_value() && adjustShape; }
  static constexpr const char *relativeU = "__gmp_relative_U";
  QString rigidLabel(const QString &field) const {
    return correction &&
                   (field == "U" || (field == "COORD" && !contains("P:COORD")))
               ? QString("\n(RT: %1)").arg(rigidName)
               : QString();
  }
  // Components have different units. Keep the original vector for magnitudes,
  // warping and resultants. Only component plots select a derived scalar.
  static QByteArray angularKey(const QString &name, int component) {
    return "__gmp_at_" + name.toUtf8() + QByteArray::number(component);
  }
  QString angularLabel(int component) const;
  bool angularReady() const { return angularSpace.has_value(); }
  std::optional<tensor::Spatial> space, angularSpace;
  const tensor::Basis &nodeAxes(vtkIdType i) const {
    return nodes.empty() ? *displayAxes : nodes[i];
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
  void angularComponents(vtkPolyData *surface);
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
