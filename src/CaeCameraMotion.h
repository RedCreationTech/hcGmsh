#pragma once

#include <array>
#include <cmath>
#include <vtkCamera.h>
#include <vtkMatrix4x4.h>

namespace gmp {

// A standard view gesture acts in screen coordinates. Each viewport keeps
// its own focal point, initial orientation and magnification.
struct CaeCameraMotion {
  using Vec = std::array<double, 3>;
  Vec position, focus, up;
  std::array<Vec, 3> basis;
  double scale, distance, angle;
  bool parallel;

  explicit CaeCameraMotion(vtkCamera *c)
      : scale(c->GetParallelScale()), distance(c->GetDistance()),
        angle(c->GetViewAngle()), parallel(c->GetParallelProjection()) {
    c->GetPosition(position.data());
    c->GetFocalPoint(focus.data());
    c->GetViewUp(up.data());
    auto matrix = c->GetViewTransformMatrix();
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j)
        basis[i][j] = matrix->GetElement(i, j);
  }
  bool operator==(const CaeCameraMotion &other) const {
    return position == other.position && up == other.up && focus == other.focus &&
           scale == other.scale && parallel == other.parallel && angle == other.angle;
  }
  double halfHeight() const {
    return parallel ? scale : distance * std::tan(angle * std::acos(-1.) / 360.);
  }
  void apply(const CaeCameraMotion &next, vtkCamera *camera) const {
    const CaeCameraMotion peer(camera);
    if (*this == peer) {
      // Avoid cumulative roundoff for identical views. Never copy clipping
      // or other renderer-specific properties from the source.
      camera->SetFocalPoint(next.focus.data());
      camera->SetPosition(next.position.data());
      camera->SetViewUp(next.up.data());
      camera->SetParallelProjection(next.parallel);
      camera->SetParallelScale(next.scale);
      camera->SetViewAngle(next.angle);
      return;
    }
    // Map world vectors through the previous screen basis into the peer.
    auto map = [&](Vec vector) {
      Vec out{};
      for (int i = 0; i < 3; ++i) {
        double component = 0;
        for (int j = 0; j < 3; ++j)
          component += vector[j] * basis[i][j];
        for (int j = 0; j < 3; ++j)
          out[j] += component * peer.basis[i][j];
      }
      return out;
    };
    Vec delta, point, eye;
    for (int i = 0; i < 3; ++i)
      delta[i] = next.focus[i] - focus[i];
    const auto pan = map(delta), back = map(next.basis[2]);
    const double ratio = peer.halfHeight() / halfHeight();
    for (int i = 0; i < 3; ++i) {
      point[i] = peer.focus[i] + pan[i] * ratio;
      eye[i] = point[i] + back[i] * (peer.distance * next.distance / distance);
    }
    camera->SetFocalPoint(point.data());
    camera->SetPosition(eye.data());
    camera->SetViewUp(map(next.basis[1]).data());
    if (parallel != next.parallel)
      camera->SetParallelProjection(next.parallel);
    if (parallel == next.parallel && peer.parallel != parallel) {
      // Translate magnification between perspective and orthographic views.
      if (peer.parallel)
        camera->SetParallelScale(peer.scale * next.halfHeight() / halfHeight());
      else
        camera->Dolly(scale / next.scale);
    } else {
      camera->SetParallelScale(peer.scale * (next.scale / scale));
      camera->SetViewAngle(peer.angle * (next.angle / angle));
    }
  }
};
} // namespace gmp
