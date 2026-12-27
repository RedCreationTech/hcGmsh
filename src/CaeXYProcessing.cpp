#include "CaeXYProcessing.h"
#include <cmath>

namespace gmp::xy {
const QMap<QString, QStringList> &processingArguments() {
  static const QMap<QString, QStringList> args{
      {"fit", {"typeOfFit", "numFitPoints"}},
      {"interpolate",
       {"xIncrement", "interpolation", "startslope", "endslope"}},
      {"linearize", {"component"}},
      {"smooth", {"radius"}},
      {"smooth2", {"factor"}},
      {"truncate", {"endX", "startX", "truncOrder", "truncTol"}}};
  return args;
}

namespace {
constexpr int maxSamples = 1000000;
int integer(double x, int min, int max, QString key) {
  if (x < min || x > max || std::floor(x) != x)
    throw QString("%1 需要 %2 至 %3 的整数").arg(key).arg(min).arg(max);
  return int(x);
}
double finiteValue(double x) {
  if (!std::isfinite(x))
    throw QString("曲线运算超出数值范围");
  return x;
}
using Points = QList<QPointF>;

// Solve the tridiagonal system for knot second derivatives. For a natural
// spline the first and last equations simply set the derivatives to zero.
QList<double> spline(const Points &p, bool clamped = false, double start = 0,
                     double end = 0) {
  const int n = p.size();
  QList<double> upper(n), rhs(n);
  auto h = [&](int i) { return p[i + 1].x() - p[i].x(); };
  auto slope = [&](int i) { return (p[i + 1].y() - p[i].y()) / h(i); };
  if (clamped) {
    upper[0] = .5;
    rhs[0] = 3 * (slope(0) - start) / h(0);
  }
  for (int i = 1; i < n - 1; ++i) {
    double d = 2 * (h(i - 1) + h(i)) - h(i - 1) * upper[i - 1];
    upper[i] = h(i) / d;
    rhs[i] = (6 * (slope(i) - slope(i - 1)) - h(i - 1) * rhs[i - 1]) / d;
  }
  if (clamped)
    rhs[n - 1] =
        (6 * (end - slope(n - 2)) / h(n - 2) - rhs[n - 2]) / (2 - upper[n - 2]);
  for (int i = n - 2; i >= 0; --i)
    rhs[i] = finiteValue(rhs[i] - upper[i] * rhs[i + 1]);
  return rhs;
}
double sample(const Points &p, double x, const QList<double> &second,
              bool quadratic = false) {
  auto pos = std::lower_bound(p.cbegin(), p.cend(), x,
                              [](QPointF a, double v) { return a.x() < v; });
  if (pos == p.cend())
    return p.last().y();
  if (pos == p.cbegin() || pos->x() == x)
    return pos->y();
  int j = pos - p.cbegin(), i = j - 1;
  double h = p[j].x() - p[i].x(), b = (x - p[i].x()) / h, a = 1 - b;
  double y = a * p[i].y() + b * p[j].y();
  if (!second.empty())
    y +=
        ((a * a * a - a) * second[i] + (b * b * b - b) * second[j]) * h * h / 6;
  else if (quadratic && p.size() >= 3) {
    // Divided differences on the bracketing interval and its nearer neighbour.
    int k =
        (i == 0 || (j + 1 < p.size() && p[j + 1].x() - x < x - p[i - 1].x()))
            ? j + 1
            : i - 1;
    double d = ((p[k].y() - p[j].y()) / (p[k].x() - p[j].x()) -
                (p[j].y() - p[i].y()) / h) /
               (p[k].x() - p[i].x());
    y += (x - p[i].x()) * (x - p[j].x()) * d;
  }
  return finiteValue(y);
}
} // namespace

Series process(const QString &name, const Series &source,
               const QVariantMap &params) {
  auto number = [&](QString key, double fallback) {
    return params.value(key, fallback).toDouble();
  };
  auto symbol = [&](QString key, QStringList choices) {
    auto value = params.value(key, choices.first()).toString();
    if (!choices.contains(value))
      throw key + " 请选择 " + choices.join(" / ");
    return value;
  };
  const auto &p = source.points;
  const int n = p.size();
  Series out = source;
  if (name == "smooth" || name == "smooth2") {
    // Only Y changes. Keep acquisition order, including parametric reversals.
    if (name == "smooth2") {
      double factor = number("factor", .75);
      if (factor < 0 || factor > 1)
        throw QString("指数平滑系数必须在 0 至 1 之间");
      double y = p.first().y();
      for (int i = 1; i < n; ++i) {
        y = finiteValue(factor * p[i].y() + (1 - factor) * y);
        out.points[i].setY(y);
      }
    } else {
      int r = integer(number("radius", 2), 1, maxSamples, "单侧点数");
      double total = 0;
      int lo = 0, hi = 0;
      for (int i = 0; i < n; ++i) {
        while (lo < i - r)
          total -= p[lo++].y();
        while (hi < n && hi - i <= r)
          total += p[hi++].y();
        out.points[i].setY(finiteValue(total / (hi - lo)));
      }
    }
    return out;
  }
  if (n < 2)
    throw QString("至少需要两个点");
  double x0 = p.first().x(), x1 = p.last().x(), span = finiteValue(x1 - x0);
  double minStep = span;
  for (int i = 1; i < n; ++i) {
    double dx = p[i].x() - p[i - 1].x();
    if (!(dx > 0))
      throw QString("X 必须严格递增，不能重复或回折");
    minStep = std::min(minStep, dx);
    if (name == "linearize" &&
        std::abs(dx - span / (n - 1)) > 1.e-8 * span / (n - 1))
      throw QString("线性化要求 X 等间距，请先使用 interpolate");
  }
  if (filterArguments().contains(name))
    return filterSeries(name, source, params, minStep);
  out.points.clear();
  out.sampleTimes.clear();
  auto add = [&](double x, double y) {
    if (!out.points.empty() && x <= out.points.last().x())
      throw QString("X 增量小于数值精度");
    out.points.append(QPointF(finiteValue(x), finiteValue(y)));
  };
  if (name == "linearize") {
    if (!params.contains("component"))
      throw QString("请选择 CONSTANT 或 LINEAR");
    bool linear = symbol("component", {"CONSTANT", "LINEAR"}) == "LINEAR";
    // Trapezoidal area and centred first moment, in normalized X coordinates.
    double mean = 0, moment = 0;
    for (int i = 0; i < n; ++i) {
      double w = (i == 0 || i == n - 1) ? .5 : 1.;
      double y = w * p[i].y() / (n - 1);
      mean += y;
      if (linear)
        moment += 6 * (double(i) / (n - 1) - .5) * y;
    }
    add(x0, mean - moment);
    add(x1, mean + moment);
  } else if (name == "fit") {
    bool cubic = symbol("typeOfFit",
                        {"LINEAR_LEAST_SQUARES_FIT", "SPLINE_INTERPOLATION"}) ==
                 "SPLINE_INTERPOLATION";
    int count = integer(number("numFitPoints", cubic ? 100 : 2), 2, maxSamples,
                        "numFitPoints");
    QList<double> second;
    double mx = 0, my = 0, xx = 0, xy = 0;
    if (cubic)
      second = spline(p);
    else {
      for (auto point : p) {
        mx += (point.x() - x0) / span / n;
        my += point.y() / n;
      }
      for (auto point : p) {
        double u = (point.x() - x0) / span - mx;
        xx += u * u;
        xy += u * (point.y() - my);
      }
    }
    for (int i = 0; i < count; ++i) {
      double u = double(i) / (count - 1),
             x = i == count - 1 ? x1 : x0 + span * u;
      add(x, cubic ? sample(p, x, second) : my + (u - mx) * xy / xx);
    }
  } else if (name == "interpolate") {
    double step = number("xIncrement", 0);
    if (step <= 0)
      step = minStep;
    auto method =
        symbol("interpolation", {"QUADRATIC", "CUBIC_SPLINE", "LINEAR"});
    double intervals = span / step;
    if (intervals >= maxSamples)
      throw QString("取样超过 100 万点，请增大 xIncrement");
    auto second =
        method == "CUBIC_SPLINE"
            ? spline(p, true, number("startslope", 0), number("endslope", 0))
            : QList<double>();
    for (int i = 0; i <= intervals + 1.e-10 && i < maxSamples; ++i) {
      double x = i > 0 && std::abs(i - intervals) < 1.e-10 ? x1 : x0 + i * step;
      add(x, sample(p, x, second, method == "QUADRATIC"));
    }
  } else if (name == "truncate") {
    if (!params.contains("endX") && !params.contains("startX"))
      throw QString("请指定截断上限或 startX");
    double a = std::max(x0, number("startX", x0)),
           b = std::min(x1, number("endX", x1));
    int order = integer(number("truncOrder", 2), 1, 3, "truncOrder");
    double tol = finiteValue(number("truncTol", .005) * (span / (n - 1)));
    if (a > b || tol < 0)
      throw QString("请检查截断区间和容差");
    auto second = order == 3 ? spline(p) : QList<double>();
    auto boundary = [&](double x) {
      if (order == 1)
        return;
      auto next =
          std::lower_bound(p.cbegin(), p.cend(), x,
                           [](QPointF q, double v) { return q.x() < v; });
      if ((next != p.cend() && next->x() - x <= tol) ||
          (next != p.cbegin() && x - (next - 1)->x() <= tol))
        return;
      add(x, sample(p, x, second));
    };
    boundary(a);
    for (auto point : p)
      if (point.x() >= a && point.x() <= b)
        add(point.x(), point.y());
    if (a < b)
      boundary(b);
    if (out.points.empty())
      throw QString("截断区间内没有数据");
  } else
    throw QString("未知曲线运算");
  return out;
}
} // namespace gmp::xy
