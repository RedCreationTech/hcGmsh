#pragma once
#include "gmp/SketchDocument.h"
#include <QPointF>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

// Cubic spans share their end poles. The sketch, OCC and the trim tool all
// use the same parameter (one unit per span), including after a split.
namespace gmp::spline {
inline QPointF point(SketchPoint2d p) { return {p.x, p.y}; }
inline SketchPoint2d coord(QPointF p) { return {p.x(), p.y()}; }
inline int spans(const SketchEntity &e) { return int(e.poles.size()) / 3; }
// Internal interpolation points have a one-based index, independent of handles.
inline SketchPointRole role(int i) {
  return static_cast<SketchPointRole>(int(SketchPointRole::Center) + i);
}
inline int index(SketchPointRole r) {
  return int(r) - int(SketchPointRole::Center);
}
inline std::vector<SketchPointRole> anchors(const SketchEntity &e) {
  std::vector<SketchPointRole> points{SketchPointRole::Start,
                                      SketchPointRole::End};
  for (int i = 1; i < spans(e); ++i)
    points.push_back(role(i));
  return points;
}
inline void moveKnot(SketchEntity &e, int i, SketchPoint2d pos) {
  auto delta = point(pos) - point(e.poles.at(3 * i));
  for (int k : {3 * i - 1, 3 * i + 1})
    if (k >= 0 && k < int(e.poles.size()))
      e.poles[k] = coord(point(e.poles[k]) + delta);
  e.poles[3 * i] = pos;
}
inline bool valid(const SketchEntity &e) {
  return e.poles.size() >= 4 && e.poles.size() % 3 == 1 &&
         std::all_of(e.poles.begin(), e.poles.end(), [](auto p) {
           return std::isfinite(p.x) && std::isfinite(p.y);
         });
}
inline SketchEntity interpolate(const std::vector<SketchPoint2d> &samples) {
  SketchEntity e;
  e.type = SketchEntityType::Spline;
  if (samples.size() < 2)
    return e;
  // Natural cubic interpolant: solve the tridiagonal system for tangents.
  int n = int(samples.size()) - 1;
  std::vector<double> diag(n + 1, 4);
  std::vector<QPointF> m(n + 1);
  diag[0] = diag[n] = 2;
  for (int i = 0; i <= n; ++i) {
    m[i] = 3 * (point(samples[std::min(i + 1, n)]) -
                point(samples[std::max(i - 1, 0)]));
    if (i) {
      diag[i] -= 1 / diag[i - 1];
      m[i] -= m[i - 1] / diag[i - 1];
    }
  }
  for (int i = n; i >= 0; --i)
    m[i] = (m[i] - (i < n ? m[i + 1] : QPointF())) / diag[i];
  e.poles.push_back(samples[0]);
  for (int i = 0; i < n; ++i) {
    e.poles.push_back(coord(point(samples[i]) + m[i] / 3));
    e.poles.push_back(coord(point(samples[i + 1]) - m[i + 1] / 3));
    e.poles.push_back(samples[i + 1]);
  }
  return e;
}
inline QPointF at(const SketchEntity &e, double t, bool tangent = false) {
  if (!spans(e))
    return {};
  t = std::clamp(t, 0., double(spans(e)));
  const int i = std::min(int(t), spans(e) - 1);
  auto p = &e.poles[3 * i];
  double u = t - i, v = 1 - u;
  auto a = point(p[0]) * v + point(p[1]) * u,
       b = point(p[1]) * v + point(p[2]) * u,
       c = point(p[2]) * v + point(p[3]) * u;
  auto l = a * v + b * u, r = b * v + c * u;
  return tangent ? 3 * (r - l) : l * v + r * u;
}
inline SketchEntity slice(const SketchEntity &e, double start, double end) {
  auto out = e;
  out.poles = {coord(at(e, start))};
  out.trimmed = true;
  for (double a = start; a < end;) {
    const double b = std::min(std::floor(a) + 1, end);
    out.poles.push_back(coord(at(e, a) + at(e, a, true) * ((b - a) / 3)));
    // At a reparameterized knot use this span's incoming derivative.
    auto incoming = at(e, std::nextafter(b, a), true);
    out.poles.push_back(coord(at(e, b) - incoming * ((b - a) / 3)));
    out.poles.push_back(coord(at(e, b)));
    a = b;
  }
  return out;
}
// The squared distance of a cubic span from a point has degree six.
// Its stationary points include all interior projections, even on a loop
// whose two minima occur within a single display sample.
namespace projection {
using Polynomial = std::array<long double, 7>;
inline Polynomial derivative(const Polynomial &p) {
  Polynomial out{};
  for (int i = 1; i <= 6; ++i)
    out[i - 1] = i * p[i];
  return out;
}
inline std::vector<double> roots(const Polynomial &p) {
  int degree = 6;
  while (degree && p[degree] == 0)
    --degree;
  if (!degree)
    return {};
  if (degree == 1) {
    auto t = -p[0] / p[1];
    if (t > 0 && t < 1)
      return {double(t)};
    return {};
  }
  // Consecutive critical points bracket monotone pieces. Check the
  // critical points themselves for even multiplicity (no sign change).
  auto cuts = roots(derivative(p));
  cuts.push_back(1.);
  auto value = [&](double t) {
    long double y = p[degree];
    for (int i = degree - 1; i >= 0; --i)
      y = y * t + p[i];
    return y;
  };
  long double norm = 0;
  for (auto c : p)
    norm += std::abs(c);
  const auto eps = 32 * std::numeric_limits<long double>::epsilon() * norm;
  std::vector<double> result;
  double start = 0;
  auto first = value(start);
  for (double end : cuts) {
    auto last = value(end);
    if (std::abs(first) > eps && std::abs(last) > eps &&
        (first < 0) != (last < 0)) {
      double lo = start, hi = end;
      for (int k = 0; k < 58; ++k) {
        double m = (lo + hi) * .5;
        if (m == lo || m == hi)
          break;
        if ((value(m) < 0) == (first < 0))
          lo = m;
        else
          hi = m;
      }
      result.push_back((lo + hi) * .5);
    }
    if (end < 1 && std::abs(last) <= eps)
      result.push_back(end);
    start = end;
    first = last;
  }
  return result;
}
struct Cubic {
  std::array<QPointF, 4> c;
  Cubic(const SketchEntity &e, int i) {
    const auto p = &e.poles[3 * i];
    auto d1 = point(p[1]) - point(p[0]), d2 = point(p[2]) - point(p[1]),
         d3 = point(p[3]) - point(p[2]);
    c = {point(p[0]), 3 * d1, 3 * (d2 - d1), d3 - 2 * d2 + d1};
  }
  Polynomial squared(QPointF center) const {
    Polynomial out{};
    auto v = c;
    v[0] -= center;
    for (int i = 0; i < 4; ++i)
      for (int j = 0; j < 4; ++j)
        out[i + j] += static_cast<long double>(v[i].x()) * v[j].x() +
                      static_cast<long double>(v[i].y()) * v[j].y();
    return out;
  }
  Polynomial side(QPointF start, QPointF direction) const {
    Polynomial out{};
    for (int i = 0; i < 4; ++i) {
      auto v = i ? c[i] : c[i] - start;
      out[i] = static_cast<long double>(v.x()) * direction.y() -
               static_cast<long double>(v.y()) * direction.x();
    }
    return out;
  }
};
} // namespace projection

inline double closest(const SketchEntity &e, QPointF p,
                      const QPointF *pick = nullptr,
                      double pickParameter = -1) {
  double best = 0, score = std::numeric_limits<double>::infinity(),
         bias = score;
  auto consider = [&](double t) {
    auto q = at(e, t), d = q - p;
    double distance = std::hypot(d.x(), d.y());
    double delta = pick ? std::hypot(q.x() - pick->x(), q.y() - pick->y()) : 0;
    // The two branches at a self-intersection share the same position.
    bool preferred =
        delta < bias - 1.e-11 ||
        (pickParameter >= 0 && std::abs(delta - bias) <= 1.e-11 &&
         std::abs(t - pickParameter) < std::abs(best - pickParameter));
    if (distance < score - 1.e-11 ||
        (std::abs(distance - score) <= 1.e-11 && preferred)) {
      score = distance;
      best = t;
      bias = delta;
    }
  };
  for (int j = 0; j <= spans(e); ++j)
    consider(j);
  for (int j = 0; j < spans(e); ++j) {
    // A Bezier span stays inside its control polygon. Skip projection
    // when even its bounding box is outside the current search radius.
    const auto *poles = &e.poles[3 * j];
    double x0 = poles[0].x, x1 = x0, y0 = poles[0].y, y1 = y0;
    for (int i = 1; i <= 3; ++i) {
      x0 = std::min(x0, poles[i].x);
      x1 = std::max(x1, poles[i].x);
      y0 = std::min(y0, poles[i].y);
      y1 = std::max(y1, poles[i].y);
    }
    if (std::hypot(p.x() - std::clamp(p.x(), x0, x1),
                   p.y() - std::clamp(p.y(), y0, y1)) > score + 1.e-11)
      continue;
    projection::Cubic span(e, j);
    for (auto u : projection::roots(projection::derivative(span.squared(p))))
      consider(j + u);
  }
  return best;
}
} // namespace gmp::spline
