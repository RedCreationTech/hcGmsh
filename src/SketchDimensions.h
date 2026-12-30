#pragma once
#include "gmp/SketchDocument.h"
#include <cmath>
#include <optional>

namespace gmp::sketch_dimensions {
inline bool isDimension(SketchConstraintType type) {
  using C = SketchConstraintType;
  return type == C::Distance || type == C::Radius || type == C::Angle;
}

// For a placed angle End means that the ray starts at p2 and points to p1.
// Older constraints have None on both sides and use the drawn line directions.
inline bool supplementary(const SketchConstraint &c) {
  return (c.role1 == SketchPointRole::End) != (c.role2 == SketchPointRole::End);
}

// Use native units (mm, radians). Reference values follow the solved
// geometry, including changes made after moving from MCP to the editor.
inline std::optional<double> measure(const SketchDocument &doc,
                                     const SketchConstraint &c) {
  using C = SketchConstraintType;
  using E = SketchEntityType;
  auto a = doc.entity(c.entity1), b = doc.entity(c.entity2);
  if (!a)
    return {};
  if (c.type == C::Radius && (a->type == E::Circle || a->type == E::Arc))
    return a->radius;
  if (c.type == C::Angle && b && a->type == E::Line && b->type == E::Line) {
    const auto angle = [](const SketchEntity &e) {
      return std::atan2(e.p2.y - e.p1.y, e.p2.x - e.p1.x);
    };
    double value = angle(*b) - angle(*a);
    if (supplementary(c))
      value = std::fmod(value + std::acos(-1.), 2 * std::acos(-1.));
    return value < 0 ? value + 2 * std::acos(-1.) : value;
  }
  if (c.type != C::Distance)
    return {};
  SketchPoint2d p = a->p1, q = a->p2;
  if (c.entity2 >= 0) {
    if (!b || !SketchDocument::point_at_role(*a, c.role1, &p) ||
        !SketchDocument::point_at_role(*b, c.role2, &q))
      return {};
  } else if (a->type != E::Line)
    return {};
  return std::hypot(q.x - p.x, q.y - p.y);
}
} // namespace gmp::sketch_dimensions
