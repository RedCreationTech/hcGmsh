#pragma once
#include "gmp/SketchDocument.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace gmp::tangency {
inline bool circular(SketchEntityType type) {
  return type == SketchEntityType::Circle || type == SketchEntityType::Arc;
}

// Angles are counterclockwise. Include both endpoints, including the
// small negative round-off at the start of a sweep crossing zero.
inline bool accepts(const SketchEntity &curve, double dx, double dy) {
  if (curve.type == SketchEntityType::Circle)
    return true;
  if (curve.type != SketchEntityType::Arc || !(std::hypot(dx, dy) > 0))
    return false;
  constexpr double tau = 6.283185307179586;
  auto positive = [](double a) {
    double r = std::fmod(a, tau);
    return r < 0 ? r + tau : r;
  };
  const double span = positive(curve.end_angle - curve.start_angle);
  const double offset = positive(std::atan2(dy, dx) - curve.start_angle);
  return span > 1.e-10 && tau - span > 1.e-10 &&
         (offset <= span + 1.e-8 || tau - offset <= 1.e-8);
}

// A segment starting on a circular edge has a single tangent direction.
// Project onto that direction without moving the already committed anchor.
inline bool tangentAtStart(const SketchEntity &edge, SketchPoint2d start,
                           SketchPoint2d cursor, SketchPoint2d &end) {
  const double nx = start.x - edge.center.x, ny = start.y - edge.center.y;
  const double radius = std::hypot(nx, ny);
  if (!circular(edge.type) || !(radius > 1.e-8) ||
      std::abs(radius - edge.radius) > 1.e-8 || !accepts(edge, nx, ny))
    return false;
  const double ux = -ny / radius, uy = nx / radius;
  const double length = (cursor.x - start.x) * ux + (cursor.y - start.y) * uy;
  if (std::abs(length) < 1.e-8)
    return false;
  end = {start.x + length * ux, start.y + length * uy};
  return true;
}

// A circle through a radial contact point can be inside the old circle,
// enclose it, or be outside it. Reject concentric and zero-radius cases.
inline bool circleAtContact(const SketchEntity &edge, SketchPoint2d center,
                            bool farSide, SketchPoint2d &touch,
                            bool &internal) {
  const double dx = center.x - edge.center.x, dy = center.y - edge.center.y;
  const double d = std::hypot(dx, dy);
  if (!circular(edge.type) || !(d > 1.e-8 && edge.radius > 1.e-8) ||
      (!farSide && std::abs(d - edge.radius) < 1.e-8))
    return false;
  const double scale = (farSide ? -edge.radius : edge.radius) / d;
  if (!accepts(edge, dx * scale, dy * scale))
    return false;
  touch = {edge.center.x + dx * scale, edge.center.y + dy * scale};
  internal = farSide || d < edge.radius;
  return true;
}

// For internal contact the two radii point in the same direction,
// from the larger center towards the smaller one.
inline bool contact(const SketchEntity &a, const SketchEntity &b, bool internal,
                    SketchPoint2d *point = nullptr) {
  const double sign = internal && a.radius < b.radius ? -1 : 1;
  const double dx = sign * (b.center.x - a.center.x);
  const double dy = sign * (b.center.y - a.center.y);
  const double d = std::hypot(dx, dy);
  if (!(d > 1.e-9) || !accepts(a, dx, dy) ||
      !accepts(b, internal ? dx : -dx, internal ? dy : -dy))
    return false;
  if (point)
    *point = {a.center.x + a.radius * (dx / d),
              a.center.y + a.radius * (dy / d)};
  return true;
}

inline bool nearestInternal(const SketchEntity &a, const SketchEntity &b) {
  if (std::abs(a.radius - b.radius) <= 1.e-9 || !contact(a, b, true))
    return false;
  return !contact(a, b, false) ||
         std::hypot(a.center.x - b.center.x, a.center.y - b.center.y) <
             std::max(a.radius, b.radius);
}

// The endpoint derivative of a cubic Bezier span is parallel to its
// endpoint-to-control-point vector. Never substitute the whole spline chord.
inline bool arm(const SketchEntity &e, SketchPointRole r, SketchPoint2d &p,
                SketchPoint2d &h) {
  const auto n = e.poles.size();
  if (e.type != SketchEntityType::Spline || n < 4 || (n - 1) % 3 ||
      (r != SketchPointRole::Start && r != SketchPointRole::End))
    return false;
  p = e.poles[r == SketchPointRole::Start ? 0 : n - 1];
  h = e.poles[r == SketchPointRole::Start ? 1 : n - 2];
  return std::hypot(p.x - h.x, p.y - h.y) > 1.e-9;
}

inline bool splineContact(const SketchEntity &a, const SketchEntity &b,
                          SketchConstraint &c) {
  using E = SketchEntityType;
  using R = SketchPointRole;
  if (a.type != E::Spline && b.type == E::Spline)
    return splineContact(b, a, c);
  if (a.type != E::Spline || a.id == b.id)
    return false;
  double best = std::numeric_limits<double>::infinity();
  for (auto r : {R::Start, R::End}) {
    SketchPoint2d p, h;
    if (!arm(a, r, p, h))
      continue;
    auto consider = [&](double d, R t) {
      if (d >= best || !std::isfinite(d))
        return;
      best = d;
      c.type = SketchConstraintType::TangentSpline;
      c.entity1 = a.id;
      c.role1 = r;
      c.entity2 = b.id;
      c.role2 = t;
    };
    if (b.type == E::Spline) {
      for (auto t : {R::Start, R::End}) {
        SketchPoint2d q, k;
        if (arm(b, t, q, k))
          consider(std::hypot(p.x - q.x, p.y - q.y), t);
      }
    } else if (b.type == E::Line
                   ? std::hypot(b.p2.x - b.p1.x, b.p2.y - b.p1.y) > 1.e-9
                   : b.radius > 1.e-9)
      consider(SketchDocument::distance_to_entity(b, p), R::None);
  }
  return std::isfinite(best);
}

inline bool matchesSpline(const SketchEntity &a, const SketchEntity &b,
                          const SketchConstraint &c, double distance,
                          double sine) {
  SketchPoint2d p, h, q, k;
  if (!arm(a, c.role1, p, h))
    return false;
  if (b.type == SketchEntityType::Spline) {
    if (!arm(b, c.role2, q, k) || std::hypot(p.x - q.x, p.y - q.y) > distance)
      return false;
  } else {
    if (SketchDocument::distance_to_entity(b, p) > distance)
      return false;
    if (b.type == SketchEntityType::Line) {
      q = b.p1;
      k = b.p2;
    } else {
      double x = p.x - b.center.x, y = p.y - b.center.y;
      if (!(b.radius > 1.e-9) || !accepts(b, x, y))
        return false;
      q = {0, 0};
      k = {-y, x};
    }
  }
  double u = h.x - p.x, v = h.y - p.y, x = k.x - q.x, y = k.y - q.y;
  return std::hypot(x, y) > 1.e-9 &&
         std::abs(u * y - v * x) <= sine * std::hypot(u, v) * std::hypot(x, y);
}
} // namespace gmp::tangency
