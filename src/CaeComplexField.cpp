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
QString ComplexGeometry::angularLabel(int component) const {
  if (!angularReady())
    return {};
  const bool radians =
      component == 1 ||
      (component == 2 && angularSpace->system == tensor::System::Spherical);
  return QString(radians ? " [rad]\n(AT: %1)" : "\n(AT: %1)").arg(angularName);
}

#ifdef GMP_ENABLE_GMSH_GUI
void ComplexGeometry::angularComponents(vtkPolyData *surface) {
  if (!movingFrame || movingFrame->system == tensor::System::Cartesian)
    return;
  auto pose = movingFrame->locate(surface, 1., false);
  if (!pose)
    return;
  auto data = surface->GetPointData();
  const auto count = surface->GetNumberOfPoints();
  auto vector = [&](const char *name) -> vtkDataArray * {
    auto a = data->GetArray(name);
    return a && a->GetNumberOfComponents() == 3 &&
                   a->GetNumberOfTuples() == count
               ? a
               : nullptr;
  };
  auto u = vector("U"), coord = vector("COORD");
  if (!u && !coord)
    return;
  angularSpace =
      tensor::Spatial{movingFrame->system, pose->origin, pose->basis, true};
  const bool sphere = angularSpace->system == tensor::System::Spherical;
  auto polar = [&](SessionFrame::Point point) {
    for (int k = 0; k < 3; ++k)
      point[k] -= pose->origin[k];
    toLocal(pose->basis, point.data());
    const auto [x, y, z] = point;
    const double rho = std::hypot(x, y);
    bool axis = rho <= 1.e-12 * std::abs(z);
    singular |= axis;
    return SessionFrame::Point{
        sphere ? std::hypot(rho, z) : rho, axis ? 0. : std::atan2(y, x),
        sphere ? (rho == 0 && z == 0 ? 0. : std::atan2(z, rho)) : z};
  };
  // Both ends use the same current datum. Removing rigid motion would
  // instead compare two different poses. Never scale the physical endpoint.
  std::array<vtkNew<vtkDoubleArray>, 3> delta, position;
  for (int j = 0; j < 3; ++j) {
    auto add = [&](vtkDoubleArray *a, QString name) {
      a->SetName(angularKey(name, j).constData());
      a->SetNumberOfTuples(count);
      data->AddArray(a);
    };
    if (u)
      add(delta[j], "U");
    if (coord)
      add(position[j], "COORD");
  }
  for (vtkIdType i = 0; i < count; ++i) {
    SessionFrame::Point point;
    if (coord) {
      coord->GetTuple(i, point.data());
      auto p = polar(point);
      for (int j = 0; j < 3; ++j)
        position[j]->SetValue(i, p[j]);
    }
    if (u) {
      surface->GetPoint(i, point.data());
      auto start = polar(point);
      for (int j = 0; j < 3; ++j)
        point[j] += u->GetComponent(i, j);
      auto end = polar(point);
      for (int j = 0; j < 3; ++j) {
        auto diff = end[j] - start[j];
        if (j == 1)
          diff = std::remainder(diff, 2. * vtkMath::Pi());
        delta[j]->SetValue(i, diff);
      }
    }
  }
}
#endif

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
  const bool local = hasNodeAxes() && n == 3 && key.startsWith("P:");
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
  if (angularName.isEmpty() && movingFrame &&
      movingFrame->system != tensor::System::Cartesian) {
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
  // Keep selection metadata out of the contour, tensor and history lists.
  auto stash = [&](vtkDataSetAttributes *attributes, const char *key) {
    if (auto ids = attributes->GetArray(key)) {
      surface->GetFieldData()->AddArray(ids);
      attributes->RemoveArray(key);
    }
  };
  stash(surface->GetPointData(), "__gmp_pick_node");
  stash(surface->GetCellData(), "__gmp_pick_cell");
  space.reset();
  angularSpace.reset();
  correction.reset();
  nodes.clear();
  if (!nodal &&
      (!movingFrame || movingFrame->system == tensor::System::Cartesian))
    nodes.shrink_to_fit();
  singular = false;
  if (!angularName.isEmpty()) {
    displayAxes.reset();
    angularComponents(surface);
  } else if (movingFrame) {
    auto pose = movingFrame->locate(
        surface, includeDeformation || !rigidName.isEmpty() ? 1. : 0., false);
    if (pose && !rigidName.isEmpty()) {
      correction = movingFrame->correction(*pose);
      if (!includeDeformation)
        pose = movingFrame->reference;
    }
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
  tensor::extractNodalAxes(surface, nodal, nodes);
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
  if (hasNodeAxes()) {
    auto points = surface->GetPointData();
    for (int i = 0; i < points->GetNumberOfArrays(); ++i) {
      auto input = points->GetArray(i);
      if (!input || !input->GetName() || input->GetNumberOfComponents() != 3 ||
          contains("P:" + QString::fromUtf8(input->GetName())))
        continue;
      surface->GetFieldData()->AddArray(input);
      const QString name = QString::fromUtf8(input->GetName());
      const bool relative = correction && (name == "U" || name == "COORD");
      vtkSmartPointer<vtkDoubleArray> warp;
      if (relativeShape() && name == "U") {
        warp = vtkSmartPointer<vtkDoubleArray>::New();
        warp->SetName(relativeU);
        warp->SetNumberOfComponents(3);
        warp->SetNumberOfTuples(input->GetNumberOfTuples());
        surface->GetFieldData()->AddArray(warp);
      }
      vtkNew<vtkDoubleArray> projected;
      projected->SetName(input->GetName());
      projected->SetNumberOfComponents(3);
      projected->SetNumberOfTuples(input->GetNumberOfTuples());
      for (vtkIdType k = 0; k < input->GetNumberOfTuples(); ++k) {
        double v[3];
        input->GetTuple(k, v);
        if (relative) {
          if (name == "U") {
            double p[3];
            surface->GetPoint(k, p);
            correction->displacement(p, v);
            if (warp)
              warp->SetTuple(k, v);
          } else {
            correction->restore(v);
          }
          // The recovered endpoint is expressed in the original world frame.
          auto basis = nodeAxes(k);
          if (includeDeformation)
            for (auto &axis : basis)
              correction->rotate(axis.data());
          toLocal(basis, v);
        } else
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
