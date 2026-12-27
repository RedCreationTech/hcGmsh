#ifdef GMP_ENABLE_VTK_VIEWER
#include "CaeComplexField.h"
#include <vtkCellData.h>
#include <vtkCompositeDataIterator.h>
#include <vtkDoubleArray.h>
#include <vtkFieldData.h>
#include <vtkInformation.h>
#include <vtkInformationVector.h>
#include <vtkMath.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkObjectFactory.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>

namespace gmp {
vtkStandardNewMacro(ComplexGeometry);

int ComplexGeometry::warpAssociation(vtkPolyData *frame, const char *name) {
  auto a = frame->GetFieldData()->GetArray(name);
  return a && a->GetNumberOfComponents() == 3 &&
                 a->GetNumberOfTuples() == frame->GetNumberOfPoints()
             ? vtkDataObject::FIELD_ASSOCIATION_NONE
             : vtkDataObject::FIELD_ASSOCIATION_POINTS;
}
vtkDataArray *ComplexGeometry::worldVector(vtkPolyData *frame,
                                           const char *name) {
  return warpAssociation(frame, name) == vtkDataObject::FIELD_ASSOCIATION_NONE
             ? frame->GetFieldData()->GetArray(name)
             : frame->GetPointData()->GetArray(name);
}
namespace {
void toLocal(const tensor::Basis &axes, double v[3]) {
  const double world[] = {v[0], v[1], v[2]};
  for (int j = 0; j < 3; ++j)
    v[j] = vtkMath::Dot(axes[j].data(), world);
}
} // namespace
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
  const bool local = displayAxes && n == 3 && key.startsWith("P:");
  vtkNew<vtkDoubleArray> world;
  if (local) {
    world->SetName(name.constData());
    world->SetNumberOfComponents(3);
    world->SetNumberOfTuples(result->GetNumberOfTuples());
    frame->GetFieldData()->AddArray(world);
  }
  for (vtkIdType i = 0; i < result->GetNumberOfTuples(); ++i) {
    double amplitude = 0;
    double real[3], imag[3];
    pair.real->GetTuple(i, real);
    pair.imag->GetTuple(i, imag);
    if (local) {
      for (int j = 0; j < 3; ++j)
        world->SetComponent(i, j,
                            rotated ? real[j] * c + imag[j] * s
                                    : numeric.value({real[j], imag[j]}));
      // For magnitude and envelopes, projection and rotation do not commute.
      toLocal(nodeAxes(i), real);
      toLocal(nodeAxes(i), imag);
    }
    for (int j = 0; j < n; ++j) {
      double re = real[j], im = imag[j];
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
  int extracted = 0;
#ifdef GMP_ENABLE_GMSH_GUI
  // Stage centroid coordinates only for position-dependent transforms.
  // Keep reader data immutable and release volume metadata after extraction.
  if (movingFrame && movingFrame->system != tensor::System::Cartesian) {
    auto source = vtkMultiBlockDataSet::GetData(in[0], 0);
    if (!source)
      return 0;
    vtkNew<vtkMultiBlockDataSet> staged;
    staged->CopyStructure(source);
    staged->GetFieldData()->ShallowCopy(source->GetFieldData());
    auto it =
        vtkSmartPointer<vtkCompositeDataIterator>::Take(source->NewIterator());
    for (it->InitTraversal(); !it->IsDoneWithTraversal(); it->GoToNextItem()) {
      auto grid = vtkDataSet::SafeDownCast(it->GetCurrentDataObject());
      if (!grid)
        continue;
      auto copy = vtkSmartPointer<vtkDataSet>::Take(grid->NewInstance());
      copy->ShallowCopy(grid);
      tensor::attachCenters(copy, includeDeformation);
      staged->SetDataSet(it, copy);
    }
    vtkNew<vtkInformation> info;
    info->Copy(in[0]->GetInformationObject(0));
    info->Set(vtkDataObject::DATA_OBJECT(), staged);
    vtkNew<vtkInformationVector> vector;
    vector->SetInformationObject(0, info);
    vtkInformationVector *input[] = {vector.GetPointer()};
    extracted = Superclass::RequestCompositeData(request, input, out);
  } else
#endif
  {
    extracted = Superclass::RequestCompositeData(request, in, out);
  }
  if (!extracted)
    return 0;
  auto surface = vtkPolyData::GetData(out);
#ifdef GMP_ENABLE_GMSH_GUI
  space.reset();
  nodes.clear();
  if (!movingFrame || movingFrame->system == tensor::System::Cartesian)
    nodes.shrink_to_fit();
  singular = false;
  if (movingFrame) {
    const auto pose =
        movingFrame->locate(surface, includeDeformation ? 1. : 0., false);
    displayAxes = pose ? tensor::Target(pose->basis) : std::nullopt;
    if (pose && movingFrame->system != tensor::System::Cartesian) {
      space = tensor::Spatial{movingFrame->system, pose->origin, pose->basis,
                              includeDeformation};
      const auto count = surface->GetNumberOfPoints();
      auto u =
          includeDeformation ? surface->GetPointData()->GetArray("U") : nullptr;
      if (u &&
          (u->GetNumberOfComponents() != 3 || u->GetNumberOfTuples() != count))
        u = nullptr;
      nodes.reserve(count);
      for (vtkIdType i = 0; i < count; ++i) {
        double p[3];
        surface->GetPoint(i, p);
        if (u)
          for (int j = 0; j < 3; ++j)
            p[j] += u->GetComponent(i, j);
        nodes.push_back(space->at(p, &singular));
      }
    }
  }
  tensor::transformSurface(surface, displayAxes, space, nodes, singular);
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
  if (displayAxes) {
    auto points = surface->GetPointData();
    for (int i = 0; i < points->GetNumberOfArrays(); ++i) {
      auto input = points->GetArray(i);
      if (!input || !input->GetName() || input->GetNumberOfComponents() != 3 ||
          contains("P:" + QString::fromUtf8(input->GetName())))
        continue;
      surface->GetFieldData()->AddArray(input);
      vtkNew<vtkDoubleArray> projected;
      projected->SetName(input->GetName());
      projected->SetNumberOfComponents(3);
      projected->SetNumberOfTuples(input->GetNumberOfTuples());
      for (vtkIdType k = 0; k < input->GetNumberOfTuples(); ++k) {
        double v[3];
        input->GetTuple(k, v);
        toLocal(nodeAxes(k), v);
        projected->SetTuple(k, v);
      }
      points->AddArray(projected);
    }
  }
  return 1;
}
} // namespace gmp
#endif
