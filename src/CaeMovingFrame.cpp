#ifdef GMP_ENABLE_VTK_VIEWER
#include "CaeMovingFrame.h"
#include "CaeComplexField.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vtkMath.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>

namespace gmp {
namespace {
using Point = SessionFrame::Point;
bool unit(Point &v) {
  auto length = vtkMath::Normalize(v.data());
  return std::isfinite(length) && length > 0;
}
Point difference(Point a, const Point &b) {
  for (int i = 0; i < 3; ++i)
    a[i] -= b[i];
  return a;
}
Point cross(const Point &a, const Point &b) {
  Point result;
  vtkMath::Cross(a.data(), b.data(), result.data());
  return result;
}
} // namespace
tensor::RigidMotion SessionFrame::correction(const Pose &current) const {
  tensor::RigidMotion result;
  result.initial = reference.origin;
  result.current = current.origin;
  // Basis rows are unit axes in world coordinates: R = B0^T * Bt.
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
      for (int k = 0; k < 3; ++k)
        result.rotation[i][j] += reference.basis[k][i] * current.basis[k][j];
  return result;
}
void tensor::RigidMotion::rotate(double *v) const {
  const double before[] = {v[0], v[1], v[2]};
  for (int i = 0; i < 3; ++i)
    v[i] = vtkMath::Dot(rotation[i].data(), before);
}
void tensor::RigidMotion::restore(double *point) const {
  for (int j = 0; j < 3; ++j)
    point[j] -= current[j];
  rotate(point);
  for (int j = 0; j < 3; ++j)
    point[j] += initial[j];
}
void tensor::RigidMotion::displacement(const double *origin,
                                       double *delta) const {
  double scale = 0;
  for (int j = 0; j < 3; ++j) {
    const double rest = origin[j] - initial[j];
    const double shift = current[j] - initial[j];
    scale =
        std::max({scale, std::abs(rest), std::abs(shift), std::abs(delta[j])});
    delta[j] = rest + (delta[j] - shift);
  }
  rotate(delta);
  for (int j = 0; j < 3; ++j) {
    delta[j] -= origin[j] - initial[j];
    if (std::abs(delta[j]) <
        32 * std::numeric_limits<double>::epsilon() * scale)
      delta[j] = 0.;
  }
}
std::optional<SessionFrame::Pose>
SessionFrame::through(const std::array<Point, 3> &p, bool circle) {
  Pose pose;
  pose.origin = p[0];
  auto &b = pose.basis;
  b[0] = difference(p[1], p[0]);
  auto v = difference(p[2], p[0]);
  const double length = vtkMath::Norm(b[0].data()),
               width = vtkMath::Norm(v.data());
  if (!unit(b[0]) || !unit(v))
    return {};
  b[2] = cross(b[0], v);
  if (vtkMath::Normalize(b[2].data()) < 1.e-10)
    return {};
  b[1] = cross(b[2], b[0]);
  if (circle) {
    // In the node plane the circumcenter lies on the perpendicular
    // bisectors. The ordered triple fixes the sign of the normal.
    double y = (width - length * vtkMath::Dot(v.data(), b[0].data())) /
               (2. * vtkMath::Dot(v.data(), b[1].data()));
    for (int j = 0; j < 3; ++j)
      pose.origin[j] += .5 * length * b[0][j] + y * b[1][j];
    b[0] = difference(p[0], pose.origin);
    if (!unit(b[0]))
      return {};
    b[1] = cross(b[2], b[0]);
  }
  return pose;
}
std::optional<SessionFrame::Pose> SessionFrame::locate(vtkPolyData *surface,
                                                       double scale,
                                                       bool projected,
                                                       bool relative) const {
  if (motion == Fixed)
    return reference;
  if (!surface)
    return {};
  auto vector = [&](const char *name) {
    return projected ? ComplexGeometry::worldVector(surface, name)
                     : surface->GetPointData()->GetArray(name);
  };
  auto u = vector(relative ? ComplexGeometry::relativeU : "U");
  if (scale != 0 && (!u || u->GetNumberOfComponents() != 3 ||
                     u->GetNumberOfTuples() != surface->GetNumberOfPoints()))
    return {};
  auto p = rest;
  for (int k = 0; k < (motion == Single ? 1 : 3); ++k) {
    auto id = nodes[k];
    if (id < 0 || id >= surface->GetNumberOfPoints())
      return {};
    Point current;
    surface->GetPoint(id, current.data());
    if (current != rest[k])
      return {};
    if (scale != 0)
      for (int j = 0; j < 3; ++j)
        p[k][j] += scale * u->GetComponent(id, j);
  }
  if (motion != Single)
    return through(p, motion == Circle);
  Pose pose;
  pose.origin = p[0];
  if (auto ur = vector("UR"); ur && scale != 0) {
    if (ur->GetNumberOfComponents() != 3 ||
        ur->GetNumberOfTuples() != surface->GetNumberOfPoints())
      return {};
    Point axis;
    ur->GetTuple(nodes[0], axis.data());
    const double angle = scale * vtkMath::Normalize(axis.data());
    if (!std::isfinite(angle))
      return {};
    if (angle != 0) {
      const double c = std::cos(angle), s = std::sin(angle);
      for (auto &row : pose.basis) {
        auto normal = cross(axis, row);
        double dot = vtkMath::Dot(axis.data(), row.data());
        for (int j = 0; j < 3; ++j)
          row[j] = row[j] * c + normal[j] * s + axis[j] * dot * (1 - c);
      }
    }
  }
  return pose;
}
} // namespace gmp
#endif
