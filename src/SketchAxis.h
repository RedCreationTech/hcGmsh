#pragma once
#include "gmp/SketchDocument.h"

#include <cmath>

namespace gmp {
// A finite display span represents an infinite directed construction line.
inline SketchEntity construction_line(SketchPoint2d point, double degrees, double span) {
  const double a = std::remainder(degrees, 360.) * std::acos(-1.) / 180.;
  const double x = std::cos(a) * span / 2, y = std::sin(a) * span / 2;
  SketchEntity line;
  line.construction = true;
  line.p1 = {point.x - x, point.y - y};
  line.p2 = {point.x + x, point.y + y};
  return line;
}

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
