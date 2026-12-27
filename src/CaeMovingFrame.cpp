#ifdef GMP_ENABLE_VTK_VIEWER
#include "CaeMovingFrame.h"
#include "CaeOdbReader.h"
#include <QFile>
#include <QJsonArray>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <vtkMath.h>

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
// Read only the picked rows, including when no element remains visible.
// Shares a single step across the display triad, field and group consumers.
// Do not keep an open file handle across updates or ODB close.
struct SessionFrame::Anchors {
  QString file;
  qint64 count = 0;
  QJsonArray displacement, rotation;
  int cached = -1;
  std::array<Point, 3> u{};
  Point ur{};

  bool sample(const SessionFrame &frame, int step) {
    if (step < 0 || step >= displacement.size())
      return false;
    if (cached == step)
      return true;
    cached = -1;
    QFile input(file);
    if (!input.open(QIODevice::ReadOnly))
      return false;
    auto read = [&](const QJsonArray &offsets, qint64 node, Point &v) {
      const auto base = offsets.at(step).toInteger(-1);
      if (base < 0 || node < 0 || node >= count)
        return false;
      for (int j = 0; j < 3; ++j) {
        quint64 bits;
        if (!input.seek(base + 8 * (j * count + node)) ||
            input.read(reinterpret_cast<char *>(&bits), 8) != 8)
          return false;
        bits = qFromBigEndian(bits);
        std::memcpy(&v[j], &bits, sizeof(double));
        if (!std::isfinite(v[j]))
          return false;
      }
      return true;
    };
    for (int i = 0; i < (frame.motion == Single ? 1 : 3); ++i)
      if (!read(displacement, frame.nodes[i], u[i]))
        return false;
    if (frame.motion == Single && !rotation.isEmpty() &&
        !read(rotation, frame.nodes[0], ur))
      return false;
    cached = step;
    return true;
  }
};

void SessionFrame::bind(const CaeOdbReader &odb) {
  anchors = std::make_shared<Anchors>();
  anchors->file = odb.directory.filePath("fields.e");
  for (const auto &block : odb.elements["node_labels"].toArray())
    anchors->count += block.toArray().size();
  const auto fields = odb.elements["value_fields"].toObject();
  auto offsets = [&](const char *key) {
    const auto field = fields[key].toObject();
    return field["vector"].toBool() && !field["complex"].toBool()
               ? field["offsets"].toArray()
               : QJsonArray{};
  };
  anchors->displacement = offsets("P:U");
  anchors->rotation = offsets("P:UR");
}

std::optional<SessionFrame::Pose>
SessionFrame::locate(int step, double scale,
                     const tensor::RigidMotion *relative) const {
  if (motion == Fixed || scale == 0.)
    return reference;
  if (!anchors || !anchors->sample(*this, step))
    return {};
  auto p = rest;
  for (int k = 0; k < (motion == Single ? 1 : 3); ++k) {
    auto delta = anchors->u[k];
    if (relative)
      relative->displacement(rest[k].data(), delta.data());
    for (int j = 0; j < 3; ++j)
      p[k][j] += scale * delta[j];
  }
  if (motion != Single)
    return through(p, motion == Circle);
  Pose pose;
  pose.origin = p[0];
  if (!anchors->rotation.isEmpty()) {
    Point axis = anchors->ur;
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
