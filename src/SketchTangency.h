#pragma once
#include "SketchSpline.h"
#include <QMap>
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

inline bool contactArm(const SketchEntity &e, SketchPointRole r, double t,
                       SketchPoint2d &p, SketchPoint2d &h) {
  if (r != SketchPointRole::None)
    return arm(e, r, p, h);
  if (!spline::valid(e) || !(t > 0 && t < spline::spans(e)))
    return false;
  auto tangent = spline::at(e, t, true);
  p = spline::coord(spline::at(e, t));
  h = spline::coord(spline::point(p) + tangent / 3);
  return std::hypot(tangent.x(), tangent.y()) > 3.e-9;
}

// Abaqus selects the nearest pair. Only use the pick location to break
// numerical ties, never to promote a more distant local minimum.
inline bool splineContact(const SketchEntity &a, const SketchEntity &b,
                          SketchConstraint &c,
                          const QMap<int, QPointF> &picks = {}) {
  using E = SketchEntityType;
  using R = SketchPointRole;
  using namespace spline::projection;
  if (a.type != E::Spline && b.type == E::Spline)
    return splineContact(b, a, c, picks);
  if (a.type != E::Spline || a.id == b.id || !spline::valid(a))
    return false;
  if (b.type == E::Spline ? !spline::valid(b)
      : b.type == E::Line
          ? !(std::hypot(b.p2.x - b.p1.x, b.p2.y - b.p1.y) > 1.e-9)
          : !(b.radius > 1.e-9))
    return false;
  double best = std::numeric_limits<double>::infinity(), t1 = 0, t2 = 0,
         bias = best;
  auto hint = [&](int id) -> const QPointF * {
    auto it = picks.constFind(id);
    return it == picks.cend() ? nullptr : &it.value();
  };
  auto firstPick = hint(a.id), secondPick = hint(b.id);
  // At a crossing, distance and picked coordinates alone cannot identify
  // which branch the user meant. Project each pick once for the last tie.
  double pickA = firstPick ? spline::closest(a, *firstPick) : -1;
  double pickB =
      secondPick && b.type == E::Spline ? spline::closest(b, *secondPick) : -1;
  auto distance = [](QPointF v) { return std::hypot(v.x(), v.y()); };
  auto measure = [&](double t, bool candidate = true) {
    auto p = spline::at(a, t);
    double u = -1, d, offset = firstPick ? distance(p - *firstPick) : 0.;
    if (b.type == E::Spline) {
      u = spline::closest(b, p, secondPick, pickB);
      auto q = spline::at(b, u);
      d = distance(p - q);
      if (secondPick)
        offset += distance(q - *secondPick);
    } else {
      d = SketchDocument::distance_to_entity(b, spline::coord(p));
      if (!firstPick && secondPick)
        offset = distance(p - *secondPick);
    }
    auto branch = [&](double x, double y) {
      return (pickA >= 0 ? std::abs(x - pickA) : 0) +
             (pickB >= 0 ? std::abs(y - pickB) : 0);
    };
    bool preferred =
        offset < bias - 1.e-11 || (std::abs(offset - bias) <= 1.e-11 &&
                                   branch(t, u) < branch(t1, t2) - 1.e-11);
    if (candidate &&
        (d < best - 1.e-11 || (std::abs(d - best) <= 1.e-11 && preferred))) {
      best = d;
      bias = offset;
      t1 = t;
      t2 = u;
    }
    return d;
  };
  int n = spline::spans(a);
  // Check knots first so automatic and box selection retain a stable
  // endpoint in a tie. An exact first hit must not stop the search.
  for (int i = 0; i <= n; ++i)
    measure(i);
  for (int i = 0; i < n; ++i) {
    if (b.type != E::Spline) {
      Cubic span(a, i);
      auto check = [&](const Polynomial &poly) {
        for (double t : roots(poly))
          measure(i + t);
      };
      auto endpoint = [&](QPointF q) { check(derivative(span.squared(q))); };
      // On finite segments/arcs the closest point may instead be an end.
      if (b.type == E::Line) {
        auto x = spline::point(b.p1), y = spline::point(b.p2);
        auto side = span.side(x, y - x);
        check(side);
        check(derivative(side));
        endpoint(x);
        endpoint(y);
      } else {
        auto center = spline::point(b.center);
        auto radial = span.squared(center);
        radial[0] -= static_cast<long double>(b.radius) * b.radius;
        check(radial);
        check(derivative(radial));
        if (b.type == E::Arc)
          for (auto angle : {b.start_angle, b.end_angle})
            endpoint(center +
                     b.radius * QPointF(std::cos(angle), std::sin(angle)));
      }
      continue;
    }
    // For two splines project onto all spans of B, then refine each
    // local distance minimum along A. Keep searching after zero distance.
    constexpr int subdivisions = 24;
    double values[subdivisions + 1];
    auto at = [i](int k) { return i + k / double(subdivisions); };
    for (int k = 0; k <= subdivisions; ++k)
      values[k] = measure(at(k), false);
    for (int k = 0; k <= subdivisions; ++k) {
      if ((k > 0 && values[k] > values[k - 1]) ||
          (k < subdivisions && values[k] > values[k + 1]))
        continue;
      if (k > 0 && k < subdivisions && values[k] == values[k - 1] &&
          values[k] == values[k + 1])
        continue;
      double lo = at(std::max(0, k - 1)),
             hi = at(std::min(subdivisions, k + 1));
      for (int j = 0; j < 62; ++j) {
        auto x = (2 * lo + hi) / 3, y = (lo + 2 * hi) / 3;
        if (measure(x, false) < measure(y, false))
          hi = y;
        else
          lo = x;
      }
      measure((lo + hi) * .5);
    }
  }
  if (!std::isfinite(best))
    return false;
  auto assign = [](const SketchEntity &curve, double t, R &role,
                   double &parameter) {
    role = R::None;
    parameter = -1;
    if (curve.type != E::Spline)
      return true;
    if (t < 1.e-8)
      role = R::Start;
    else if (t > spline::spans(curve) - 1.e-8)
      role = R::End;
    else
      parameter = t;
    SketchPoint2d p, h;
    return contactArm(curve, role, parameter, p, h);
  };
  c.type = SketchConstraintType::TangentSpline;
  c.entity1 = a.id;
  c.entity2 = b.id;
  return assign(a, t1, c.role1, c.spline_t1) &&
         assign(b, t2, c.role2, c.spline_t2);
}

inline bool matchesSpline(const SketchEntity &a, const SketchEntity &b,
                          const SketchConstraint &c, double distance,
                          double sine) {
  SketchPoint2d p, h, q, k;
  if (!contactArm(a, c.role1, c.spline_t1, p, h))
    return false;
  if (b.type == SketchEntityType::Spline) {
    if (!contactArm(b, c.role2, c.spline_t2, q, k) ||
        std::hypot(p.x - q.x, p.y - q.y) > distance)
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
