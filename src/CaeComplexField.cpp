#ifdef GMP_ENABLE_VTK_VIEWER
#include "CaeComplexField.h"
#include <vtkCellData.h>
#include <vtkDoubleArray.h>
#include <vtkObjectFactory.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>

namespace gmp {
vtkStandardNewMacro(ComplexGeometry);

double ComplexGeometry::amplitude(const QString &key, int component,
                                  double fallback) const {
  auto pair = pairs.constFind(key);
  if (pair == pairs.cend())
    return fallback;
  return component >= 0 && component < 3 ? pair->componentBounds[component]
                                         : pair->bound;
}

double ComplexGeometry::harmonicFrame(vtkPolyData *frame,
                                      const QString &primary,
                                      double angle) const {
  for (auto it = pairs.cbegin(); it != pairs.cend(); ++it)
    project(frame, it.key(), {Form::AtAngle, angle});
  return pairs.value(primary).bound;
}

double ComplexGeometry::project(vtkPolyData *frame, const QString &key,
                                Form numeric) const {
  auto it = pairs.constFind(key);
  if (it == pairs.cend())
    return 0;
  auto &pair = it.value();
  auto name = key.mid(2).toUtf8();
  vtkDataSetAttributes *fields = frame->GetPointData();
  if (key.startsWith("C:"))
    fields = frame->GetCellData();
  vtkNew<vtkDoubleArray> result;
  result->SetName(name.constData());
  int n = pair.real->GetNumberOfComponents();
  // Phase is defined for scalar components, never warp by an angle in degrees.
  if (n > 1 && numeric.mode == Form::Phase)
    numeric.mode = Form::Real;
  result->SetNumberOfComponents(n);
  result->SetNumberOfTuples(pair.real->GetNumberOfTuples());
  double bound = 0;
  bool rotated = numeric.mode == Form::AtAngle;
  auto c = numeric.value({1, 0}), s = numeric.value({0, 1});
  bool measure = !rotated || pair.bound == 0;
  auto dest = result->GetPointer(0);
  for (vtkIdType i = 0; i < result->GetNumberOfTuples(); ++i) {
    double amplitude = 0;
    for (int j = 0; j < n; ++j) {
      double re = pair.real->GetComponent(i, j),
             im = pair.imag->GetComponent(i, j);
      *dest++ = rotated ? re * c + im * s : numeric.value({re, im});
      if (measure) {
        auto value = std::hypot(re, im);
        amplitude = std::hypot(amplitude, value);
        pair.componentBounds[j] = std::max(pair.componentBounds[j], value);
      }
    }
    if (std::isfinite(amplitude))
      bound = std::max(bound, amplitude);
  }
  fields->AddArray(result);
  return bound;
}

int ComplexGeometry::RequestCompositeData(vtkInformation *request,
                                          vtkInformationVector **in,
                                          vtkInformationVector *out) {
  pairs.clear();
  if (!Superclass::RequestCompositeData(request, in, out))
    return 0;
  auto surface = vtkPolyData::GetData(out);
#ifdef GMP_ENABLE_GMSH_GUI
  tensor::transformSurface(surface, tensorTarget);
#endif
  auto collect = [&](vtkDataSetAttributes *fields, QString prefix) {
    QStringList bases;
    for (int i = 0; i < fields->GetNumberOfArrays(); ++i) {
      QString name = QString::fromUtf8(fields->GetArrayName(i));
      if (name.endsWith(".real") && name.size() > 5)
        bases << name.chopped(5);
    }
    for (const auto &base : bases) {
      auto real = (base + ".real").toUtf8(), imag = (base + ".imag").toUtf8();
      auto a = fields->GetArray(real.constData()),
           b = fields->GetArray(imag.constData());
      if (!a || !b || fields->HasArray(base.toUtf8().constData()) ||
          a->GetNumberOfTuples() != b->GetNumberOfTuples() ||
          a->GetNumberOfComponents() != b->GetNumberOfComponents() ||
          (a->GetNumberOfComponents() != 1 && a->GetNumberOfComponents() != 3))
        continue;
      pairs.insert(prefix + base, Pair{a, b});
      fields->RemoveArray(real.constData());
      fields->RemoveArray(imag.constData());
      auto bound = project(surface, prefix + base, form);
      pairs[prefix + base].bound = bound;
    }
  };
  collect(surface->GetPointData(), "P:");
  collect(surface->GetCellData(), "C:");
  return 1;
}
} // namespace gmp
#endif
