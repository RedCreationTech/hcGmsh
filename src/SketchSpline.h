#pragma once
#include "gmp/SketchDocument.h"
#include <QPointF>
#include <algorithm>
#include <cmath>
#include <limits>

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
inline double closest(const SketchEntity &e, QPointF p) {
  auto dist = [&](double t) {
    auto d = at(e, t) - p;
    return QPointF::dotProduct(d, d);
  };
  double best = 0, score = dist(0);
  for (int j = 0; j < spans(e); ++j) {
    double local = j;
    for (int k = 1; k <= 16; ++k)
      if (dist(j + k / 16.) < dist(local))
        local = j + k / 16.;
    double lo = std::max(double(j), local - 1. / 16),
           hi = std::min(double(j + 1), local + 1. / 16);
    for (int k = 0; k < 60; ++k) {
      double a = (2 * lo + hi) / 3, b = (lo + 2 * hi) / 3;
      if (dist(a) < dist(b))
        hi = b;
      else
        lo = a;
    }
    for (auto t : {local, (lo + hi) * .5})
      if (dist(t) < score) {
        score = dist(t);
        best = t;
      }
  }
  return best;
}
} // namespace gmp::spline
