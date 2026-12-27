#pragma once
#include "RateTable.h"
#include <QMap>
#include <QPointF>
#include <QStringList>
#include <algorithm>
#include <limits>

namespace gmp::xy {
// Snapshot points in visible row order. Repeated and decreasing X values
// matter for cyclic data, so never sort or deduplicate on capture.
struct Series {
  QString xLabel, yLabel;
  QList<QPointF> points;
  // Only an explicitly timed source may drive the animation clock.
  bool timeAxis = false, temporary = false;
  // Parametric histories retain acquisition order even when X reverses.
  QList<double> sampleTimes;
  // Acquisition unit survives an axis swap or a parametric combine.
  QString timeUnit;
  bool timed() const {
    return timeAxis ||
           (!sampleTimes.empty() && sampleTimes.size() == points.size());
  }
  double timeAt(int i) const {
    return timeAxis ? points.at(i).x() : sampleTimes.at(i);
  }
  int nearest(double t) const {
    if (!timed() || points.empty() || !std::isfinite(t))
      return -1;
    int lo = 0, hi = points.size();
    while (lo < hi) {
      int i = lo + (hi - lo) / 2;
      if (timeAt(i) < t)
        lo = i + 1;
      else
        hi = i;
    }
    if (lo && (lo == points.size() || t - timeAt(lo - 1) <= timeAt(lo) - t))
      --lo;
    return lo;
  }
  template <class Cell> QString read(int count, int x, int y, Cell cell) {
    if (x == y)
      return "请选择不同的 X 和 Y 列";
    QList<QPointF> draft;
    for (int i = 0; i < count; ++i) {
      QString a = cell(i, x).trimmed(), b = cell(i, y).trimmed();
      if (a.isEmpty() && b.isEmpty())
        continue;
      double u, v;
      if (!parseMaterialNumber(a, u) || !parseMaterialNumber(b, v))
        return QString("第 %1 行的 X、Y 必须成对填写有限数值").arg(i + 1);
      if (timeAxis && !draft.empty() && u <= draft.last().x())
        return "历史输出的时间必须严格递增";
      draft << QPointF(u, v);
    }
    if (draft.empty())
      return "请至少输入一对 X、Y 数值";
    if (!sampleTimes.empty() && points != draft)
      sampleTimes.clear();
    points = std::move(draft);
    return {};
  }
};

// Each viewport selects its own series from the same session repository.
struct Plots {
  QMap<int, QStringList> byView;
  void rename(const QString &from, const QString &to) {
    for (auto &names : byView)
      for (auto &name : names)
        if (name == from)
          name = to;
  }
  void prune(const QMap<QString, Series> &data) {
    for (auto &names : byView)
      names.removeIf([&](const QString &key) { return !data.contains(key); });
  }
};

struct Axis {
  double low = 0, high = 0;
  void include(double x) {
    low = std::min(low, x);
    high = std::max(high, x);
  }
  double fraction(double x) const {
    if (low == high)
      return 0.5;
    if (!std::isfinite(high - low))
      return (x / 2 - low / 2) / (high / 2 - low / 2);
    return (x - low) / (high - low);
  }
  int divisions(int target) const {
    if (low == high)
      return 0;
    // Prefer simple spacings when they divide the range exactly. Retain
    // both end points even when the range isn't a round number.
    double best = std::numeric_limits<double>::infinity();
    int count = target;
    for (int n = 2; n <= target + 1; ++n) {
      double delta = (high - low) / n;
      if (!(delta > 0) || !std::isfinite(delta))
        continue;
      double decade = std::floor(std::log10(delta));
      double mantissa = std::pow(10., std::log10(delta) - decade);
      for (double step : {1., 2., 2.5, 5., 10.}) {
        if (std::abs(mantissa - step) > 1e-8)
          continue;
        double score = std::abs(n - target) + (step == 2.5 ? .25 : 0);
        if (score < best) {
          best = score;
          count = n;
        }
      }
    }
    return count;
  }
  double tick(double t) const { return low * (1 - t) + high * t; }
};
} // namespace gmp::xy
