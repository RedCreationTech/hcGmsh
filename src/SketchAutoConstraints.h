#pragma once
#include "SketchConstraintIndex.h"
#include "SketchTangency.h"
#include <QList>
#include <QMap>
#include <QRectF>
#include <QSet>
#include <cmath>

namespace gmp::auto_constraints {
struct Options {
  double angular = .01, linear = 1.e-6;
  bool parallel = true, perpendicular = true, coincident = true;
  bool tangent = true, concentric = true, equalRadius = true;
};

// A direction is already determined relative to every line in its connected
// component, whether the path consists of parallel or perpendicular edges.
// Use separate components for point coincidences and equality of radii.
template <class Key> class Components {
  QMap<Key, Key> parents;
  Key root(Key a) {
    auto start = a;
    while (parents.contains(a))
      a = parents.value(a);
    while (start != a) {
      auto next = parents.value(start);
      parents[start] = a;
      start = next;
    }
    return a;
  }

public:
  bool connected(Key a, Key b) { return root(a) == root(b); }
  bool join(Key a, Key b) {
    a = root(a);
    b = root(b);
    if (a == b)
      return false;
    parents[b] = a;
    return true;
  }
};

namespace detail {
inline QList<SketchConstraint> inferPairs(const SketchDocument &doc,
                                          const QSet<int> &selection,
                                          const Options &options,
                                          bool indexed) {
  using T = SketchConstraintType;
  using R = SketchPointRole;
  using E = SketchEntityType;
  QList<SketchConstraint> result;
  Components<QPair<int, int>> points;
  Components<int> axes, radii;
  QSet<QPair<int, int>> contacts;
  auto fresh = [&](const SketchConstraint &c) {
    switch (c.type) {
    case T::Coincident:
      return points.join({c.entity1, int(c.role1)}, {c.entity2, int(c.role2)});
    case T::Horizontal:
    case T::Vertical:
      return axes.join(0, c.entity1);
    case T::Parallel:
    case T::Perpendicular:
      return axes.join(c.entity1, c.entity2);
    case T::EqualRadius:
      return radii.join(c.entity1, c.entity2);
    case T::TangentInternal:
    case T::TangentExternal:
    case T::TangentSpline:
    case T::TangentLineCircle: {
      const auto key = qMakePair(std::min(c.entity1, c.entity2),
                                 std::max(c.entity1, c.entity2));
      if (contacts.contains(key))
        return false;
      contacts.insert(key);
      return true;
    }
    default:
      return false;
    }
  };
  for (const auto &c : doc.constraints())
    fresh(c);
  auto add = [&](T type, int a, int b, R r = R::None, R s = R::None) {
    SketchConstraint c;
    c.type = type;
    c.entity1 = a;
    c.entity2 = b;
    c.role1 = r;
    c.role2 = s;
    if (fresh(c))
      result.append(c);
  };
  const auto eps = options.linear;
  const auto sine = std::sin(options.angular * std::acos(-1.) / 180.);
  auto dist = [](SketchPoint2d a, SketchPoint2d b) {
    return std::hypot(a.x - b.x, a.y - b.y);
  };
  QList<const SketchEntity *> selected;
  const auto entities = doc.entities();
  for (const auto &e : entities)
    if (selection.contains(e.id))
      selected.append(&e);
  // A cubic stays inside its control hull. Disjoint bounds exclude
  // contact without the nested nearest-point search for every spline pair.
  QList<QRectF> boxes;
  for (const auto *e : selected) {
    if (tangency::circular(e->type)) {
      boxes.append(QRectF(e->center.x - e->radius, e->center.y - e->radius,
                          2 * e->radius, 2 * e->radius));
    } else if (e->type == E::Spline && !e->poles.empty()) {
      auto p = e->poles.front(), q = p;
      for (const auto &h : e->poles) {
        p.x = std::min(p.x, h.x);
        p.y = std::min(p.y, h.y);
        q.x = std::max(q.x, h.x);
        q.y = std::max(q.y, h.y);
      }
      boxes.append(QRectF(spline::point(p), spline::point(q)));
    } else
      boxes.append(
          QRectF(spline::point(e->p1), spline::point(e->p2)).normalized());
  }
  CandidateIndex spatial, directions, sizes;
  auto pointBox = [](double x, double y) { return QRectF(x, y, 0, 0); };
  // Double the angle so that reversed lines coincide and perpendicular
  // lines are antipodal. The chord length is twice the sine of the angle.
  auto direction = [](const SketchEntity &e) {
    const double theta = 2 * std::atan2(e.p2.y - e.p1.y, e.p2.x - e.p1.x);
    return QPointF(std::cos(theta), std::sin(theta));
  };
  const bool angles = options.parallel || options.perpendicular;
  const bool nearby =
      options.coincident || options.tangent || options.concentric;
  if (indexed) {
    for (int i = 0; i < selected.size(); ++i) {
      const auto &e = *selected[i];
      if (nearby)
        spatial.add(boxes[i], i);
      if (angles && e.type == E::Line) {
        const auto p = direction(e);
        directions.add(pointBox(p.x(), p.y()), i);
      }
      if (options.equalRadius && tangency::circular(e.type))
        sizes.add(pointBox(e.radius, 0), i);
    }
    spatial.build();
    directions.build();
    sizes.build();
  }

  std::vector<int> candidates;
  for (int i = 0; i < selected.size(); ++i) {
    candidates.clear();
    const auto &e = *selected[i];
    if (!indexed) {
      for (int j = i + 1; j < selected.size(); ++j)
        candidates.push_back(j);
    } else {
      // Conservatively pad the broad phase only. The original tests below
      // still decide acceptance, including for zero tolerances.
      const auto &box = boxes[i];
      const double pad =
          1.e-13 * std::max({1., std::abs(box.left()), std::abs(box.right()),
                             std::abs(box.top()), std::abs(box.bottom())});
      spatial.collect(box, eps + pad, i, candidates,
                      [](int, int) { return false; });
      if (angles && e.type == E::Line) {
        const auto p = direction(e);
        auto same = [&](int a, int b) {
          return axes.connected(selected[a]->id, selected[b]->id);
        };
        if (options.parallel)
          directions.collect(pointBox(p.x(), p.y()), 2 * sine + 1.e-13, i,
                             candidates, same);
        if (options.perpendicular)
          directions.collect(pointBox(-p.x(), -p.y()), 2 * sine + 1.e-13, i,
                             candidates, same);
      }
      if (options.equalRadius && tangency::circular(e.type))
        sizes.collect(
            pointBox(e.radius, 0), eps + pad, i, candidates, [&](int a, int b) {
              return radii.connected(selected[a]->id, selected[b]->id);
            });
      // Preserve the original pair order for constraint creation and undo.
      std::sort(candidates.begin(), candidates.end());
      candidates.erase(std::unique(candidates.begin(), candidates.end()),
                       candidates.end());
    }
    for (int j : candidates) {
      const auto &a = *selected[i], &b = *selected[j];
      if (a.type == E::Spline || b.type == E::Spline) {
        const auto &u = boxes[i], &v = boxes[j];
        if (u.left() > v.right() + eps || v.left() > u.right() + eps ||
            u.top() > v.bottom() + eps || v.top() > u.bottom() + eps)
          continue;
      }
      if (options.coincident && a.type != E::Circle && b.type != E::Circle) {
        for (auto r : {R::Start, R::End})
          for (auto s : {R::Start, R::End}) {
            SketchPoint2d p, q;
            if (SketchDocument::point_at_role(a, r, &p) &&
                SketchDocument::point_at_role(b, s, &q) && dist(p, q) <= eps)
              add(T::Coincident, a.id, b.id, r, s);
          }
      }
      if (a.type == E::Line && b.type == E::Line) {
        const auto x = a.p2.x - a.p1.x, y = a.p2.y - a.p1.y,
                   u = b.p2.x - b.p1.x, v = b.p2.y - b.p1.y;
        const double product = std::hypot(x, y) * std::hypot(u, v);
        if (product <= 1.e-14)
          continue;
        if (options.parallel && std::abs(x * v - y * u) <= sine * product)
          add(T::Parallel, a.id, b.id);
        else if (options.perpendicular &&
                 std::abs(x * u + y * v) <= sine * product)
          add(T::Perpendicular, a.id, b.id);
        continue;
      }
      if (a.type == E::Spline || b.type == E::Spline) {
        SketchConstraint c;
        if (options.tangent && tangency::splineContact(a, b, c) &&
            tangency::matchesSpline(c.entity1 == a.id ? a : b,
                                    c.entity2 == b.id ? b : a, c, eps, sine) &&
            fresh(c))
          result.append(c);
        continue;
      }
      if (tangency::circular(a.type) && tangency::circular(b.type)) {
        auto d = dist(a.center, b.center), diff = std::abs(a.radius - b.radius);
        if (options.concentric && d <= eps)
          add(T::Coincident, a.id, b.id, R::Center, R::Center);
        if (options.equalRadius && diff <= eps)
          add(T::EqualRadius, a.id, b.id);
        if (options.tangent && d > eps) {
          const bool internal =
              std::abs(d - diff) < std::abs(d - a.radius - b.radius);
          if (std::abs(d - (internal ? diff : a.radius + b.radius)) <= eps &&
              tangency::contact(a, b, internal))
            add(internal ? T::TangentInternal : T::TangentExternal, a.id, b.id);
        }
        continue;
      }
      if (!options.tangent)
        continue;
      const auto &line = a.type == E::Line ? a : b,
                 &curve = a.type == E::Line ? b : a;
      const double length = dist(line.p1, line.p2);
      if (length < 1.e-8 || curve.radius < 1.e-8)
        continue;
      const double ux = (line.p2.x - line.p1.x) / length,
                   uy = (line.p2.y - line.p1.y) / length;
      const double dx = curve.center.x - line.p1.x,
                   dy = curve.center.y - line.p1.y;
      const double t = ux * dx + uy * dy;
      if (t < -eps || t > length + eps)
        continue;
      const double along = std::clamp(t, 0., length);
      const double nx = along * ux - dx, ny = along * uy - dy;
      const double radius = std::hypot(nx, ny);
      if (std::abs(radius - curve.radius) <= eps &&
          std::abs(t - along) <= radius * sine + 1.e-12 &&
          tangency::accepts(curve, nx, ny))
        add(T::TangentLineCircle, line.id, curve.id);
    }
  }
  return result;
}
} // namespace detail

inline QList<SketchConstraint> infer(const SketchDocument &doc,
                                     const QSet<int> &selection,
                                     const Options &options) {
  return detail::inferPairs(doc, selection, options, selection.size() > 24);
}
} // namespace gmp::auto_constraints
