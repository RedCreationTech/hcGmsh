#pragma once
#include "gmp/SketchDocument.h"

namespace gmp {
// VTK preview and the high-DPI editor overlay must leave the same gaps.
template <class Segment>
void draw_axis_segments(const SketchEntity& e, Segment segment) {
  const double dx = e.p2.x - e.p1.x, dy = e.p2.y - e.p1.y;
  auto at = [&](double t, double offset = 0.) {
    return SketchPoint2d{e.p1.x + t * dx - offset * dy, e.p1.y + t * dy + offset * dx};
  };
  for (int i = 0; i < 12; ++i)
    segment(at(i / 12.), at((i + .65) / 12.));
  segment(at(.94, .025), e.p2);
  segment(at(.94, -.025), e.p2);
}
} // namespace gmp
