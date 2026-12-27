#pragma once
#include <QStringList>
#include <QVariantMap>
#include <cmath>

namespace gmp::smooth_step {
inline double weight(double u) { return u * u * u * (10 + u * (-15 + 6 * u)); }

// Generate only numeric literals and known operators. Keep the original
// intervals even if a step ends inside one: truncating the knot vector
// would change both the shape and the derivatives before that point.
inline QString expression(const QVariantMap &table) {
  auto x = table.value("x").toString().simplified().split(' ');
  auto y = table.value("y").toString().simplified().split(' ');
  if (x.size() < 2 || x.size() != y.size())
    return {};
  auto number = [](double v) { return QString::number(v, 'g', 17); };
  double previous = -1;
  for (int i = 0; i < x.size(); ++i) {
    bool a, b;
    double t = x[i].toDouble(&a), v = y[i].toDouble(&b);
    if (!a || !b || !std::isfinite(t) || !std::isfinite(v) || t < 0 ||
        t <= previous)
      return {};
    previous = t;
    x[i] = number(t);
    y[i] = number(v);
  }
  QString time = "t";
  double origin = table.value("_cae_origin").toDouble();
  if (!std::isfinite(origin))
    return {};
  if (origin != 0)
    time = "(t-(" + number(origin) + "))";
  if (table.contains("_cae_limit")) {
    double limit = table.value("_cae_limit").toDouble();
    if (!(limit > 0) || !std::isfinite(limit))
      return {};
    time = "min(" + time + "," + number(limit) + ")";
  }
  // Balanced branches keep parser nesting logarithmic in the point count.
  auto segment = [&](auto &&self, int lo, int hi) -> QString {
    if (hi - lo > 1) {
      int mid = lo + (hi - lo) / 2;
      return "if(" + time + "<" + x[mid] + "," + self(self, lo, mid) + "," +
             self(self, mid, hi) + ")";
    }
    auto width = number(x[hi].toDouble() - x[lo].toDouble());
    auto u = "((" + time + "-" + x[lo] + ")/" + width + ")";
    auto s = u + "^3*(10+" + u + "*(-15+6*" + u + "))";
    return "(" + y[lo] + ")+((" + y[hi] + ")-(" + y[lo] + "))*" + s;
  };
  return "'if(" + time + "<" + x.first() + "," + y.first() + ",if(" + time +
         ">=" + x.last() + "," + y.last() + "," +
         segment(segment, 0, x.size() - 1) + "))'";
}
} // namespace gmp::smooth_step
