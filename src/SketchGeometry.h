#pragma once
#include "SketchSpline.h"
#ifdef GMP_ENABLE_GMSH_GUI
#include <GCE2d_MakeSegment.hxx>
#include <Geom2dAPI_InterCurveCurve.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom2d_Circle.hxx>
#include <NCollection_Array1.hxx>
#include <Standard_Failure.hxx>
#include <gp_Pnt2d.hxx>
#endif
#include <QLineF>
#include <QList>
#include <cmath>

// Common finite-edge geometry for preselection and trimming, in sketch units.
namespace gmp::sketch_geometry {
constexpr double tau = 6.283185307179586;
constexpr double eps = 1e-7;
inline QPointF point(SketchPoint2d p) { return {p.x, p.y}; }
inline SketchPoint2d coord(QPointF p) { return {p.x(), p.y()}; }
inline double positive(double a) {
  a = std::fmod(a, tau);
  return a < 0 ? a + tau : a;
}
inline double sweep(const SketchEntity &e) {
  return e.type == SketchEntityType::Circle
             ? tau
             : positive(e.end_angle - e.start_angle);
}
inline QPointF radial(const SketchEntity &e, double a) {
  return point(e.center) + e.radius * QPointF(std::cos(a), std::sin(a));
}
inline double angle(const SketchEntity &e, QPointF q) {
  auto d = q - point(e.center);
  return std::atan2(d.y(), d.x());
}
inline bool contains(const SketchEntity &e, QPointF q) {
  return SketchDocument::distance_to_entity(e, coord(q)) <= eps;
}
inline QPointF projection(const SketchEntity &e, QPointF p) {
  auto u = point(e.p2) - point(e.p1);
  return point(e.p1) + u * (QPointF::dotProduct(p - point(e.p1), u) /
                            qMax(1e-30, QPointF::dotProduct(u, u)));
}
#ifdef GMP_ENABLE_GMSH_GUI
inline Handle(Geom2d_Curve) curve(const SketchEntity &e) {
  if (e.type == SketchEntityType::Line)
    return GCE2d_MakeSegment(gp_Pnt2d(e.p1.x, e.p1.y), gp_Pnt2d(e.p2.x, e.p2.y))
        .Value();
  if (e.type != SketchEntityType::Spline)
    return new Geom2d_Circle(
        gp_Ax2d(gp_Pnt2d(e.center.x, e.center.y), gp_Dir2d(1, 0)), e.radius);
  int n = spline::spans(e);
  NCollection_Array1<gp_Pnt2d> poles(1, 3 * n + 1);
  NCollection_Array1<double> knots(1, n + 1);
  NCollection_Array1<int> mult(1, n + 1);
  for (int i = 0; i <= 3 * n; ++i)
    poles(i + 1) = gp_Pnt2d(e.poles[i].x, e.poles[i].y);
  for (int i = 0; i <= n; ++i) {
    knots(i + 1) = i;
    mult(i + 1) = (i == 0 || i == n) ? 4 : 3;
  }
  return new Geom2d_BSplineCurve(poles, knots, mult, 3);
}
#endif
inline QList<QPointF> intersections(const SketchEntity &a,
                                    const SketchEntity &b) {
  QList<QPointF> out;
  auto offer = [&](QPointF q) {
    if (contains(a, q) && contains(b, q) &&
        (out.empty() || QLineF(q, out.first()).length() > eps))
      out << q;
  };
  if (a.type == SketchEntityType::Spline ||
      b.type == SketchEntityType::Spline) {
#ifdef GMP_ENABLE_GMSH_GUI
    try {
      Geom2dAPI_InterCurveCurve hits(curve(a), curve(b), 1e-9);
      for (int i = 1; i <= hits.NbPoints(); ++i) {
        auto p = hits.Point(i);
        offer({p.X(), p.Y()});
      }
    } catch (const Standard_Failure &) {
      return {};
    }
#endif
    return out;
  }
  if (a.type == SketchEntityType::Line) {
    QLineF l(point(a.p1), point(a.p2));
    if (l.length() < eps)
      return out;
    if (b.type == SketchEntityType::Line) {
      QPointF q;
      if (l.intersects(QLineF(point(b.p1), point(b.p2)), &q) !=
          QLineF::NoIntersection)
        offer(q);
    } else {
      auto q = projection(a, point(b.center));
      double d = QLineF(q, point(b.center)).length();
      if (d > b.radius + eps)
        return out;
      auto u = (l.p2() - l.p1()) *
               (std::sqrt(qMax(0., b.radius * b.radius - d * d)) / l.length());
      offer(q - u);
      offer(q + u);
    }
  } else if (b.type == SketchEntityType::Line)
    return intersections(b, a);
  else {
    QLineF centers(point(a.center), point(b.center));
    double d = centers.length();
    if (d < eps || d > a.radius + b.radius + eps ||
        d < std::abs(a.radius - b.radius) - eps)
      return out;
    double x = (a.radius * a.radius - b.radius * b.radius + d * d) / (2 * d);
    auto q = centers.pointAt(x / d);
    auto u = QPointF(-centers.dy(), centers.dx()) *
             (std::sqrt(qMax(0., a.radius * a.radius - x * x)) / d);
    offer(q + u);
    offer(q - u);
  }
  return out;
}
} // namespace gmp::sketch_geometry
