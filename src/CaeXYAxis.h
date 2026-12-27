#pragma once
#include "CaeXYData.h"

namespace gmp::xy {
// Bounds in the dialog use source units for logarithmic axes, displayed
// decibels for dB axes. The renderer always works in transformed space.
struct Scale {
  enum Kind { Linear, Log, Db10, Db20 } kind = Linear;
  enum Mode { Auto, Increment, Count } mode = Auto;
  bool autoMin = true, autoMax = true;
  double min = 0, max = 1, reference = 1, increment = 1;
  int count = 5, minor = 0;
  double transform(double v) const {
    if (kind == Linear)
      return v;
    if (v <= 0)
      return std::numeric_limits<double>::quiet_NaN();
    if (kind == Log)
      return std::log10(v);
    return (kind == Db10 ? 10. : 20.) * (std::log10(v) - std::log10(reference));
  }
  double bound(double v) const { return kind == Log ? std::log10(v) : v; }
  double automatic(double v) const { return kind == Log ? v : transform(v); }
  QString resolve(Axis source, Axis &out) const {
    if (kind >= Db10 && (!(reference > 0) || !std::isfinite(reference)))
      return "分贝参考值必须为有限正数";
    if (kind != Linear && source.low <= 0)
      return "对数和分贝坐标要求所有数据为正数";
    Axis next{autoMin ? transform(source.low) : bound(min),
              autoMax ? transform(source.high) : bound(max)};
    if (!std::isfinite(next.low) || !std::isfinite(next.high))
      return "请输入有效的坐标范围，对数轴上下限必须为正数";
    if (next.low > next.high ||
        (next.low == next.high && !(autoMin && autoMax)))
      return "最大值必须大于最小值";
    if (mode == Increment && (!(increment > 0) || !std::isfinite(increment)))
      return "刻度增量必须为有限正数";
    if (mode == Increment && ((next.high - next.low) / increment > 500 ||
                              next.low + increment == next.low))
      return "增量过小，请减少主刻度数量（最多 500 个间隔）";
    out = next;
    return {};
  }
  // Include the first major tick. A partial last interval never shifts
  // earlier tick positions or creates an extra labelled endpoint.
  QList<double> ticks(Axis range, int target) const {
    if (range.low == range.high)
      return {.5};
    int n = mode == Count ? count - 1 : range.divisions(target);
    double step = 1. / n;
    if (mode == Increment) {
      step = increment / (range.high - range.low);
      if (step > 1 || !std::isfinite(step))
        return {0.};
      n = std::min(500, int(std::floor(1. / step + 1.e-10)));
    }
    QList<double> result;
    for (int i = 0; i <= n; ++i)
      result << std::min(1., i * step);
    return result;
  }
  double value(double v) const { return kind == Log ? std::pow(10., v) : v; }
};

struct NumberLabel {
  enum Format {
    Automatic,
    Decimal,
    Engineering,
    Scientific
  } format = Automatic;
  int digits = 5;
  QString text(double v) const {
    if (format == Decimal)
      return QString::number(v, 'f', digits);
    if (format == Scientific)
      return QString::number(v, 'e', digits);
    if (format == Automatic)
      return QString::number(v, 'g', std::max(1, digits));
    if (v == 0)
      return QString::number(0., 'f', digits);
    auto exp = 3 * int(std::floor(std::log10(std::abs(v)) / 3.));
    auto scaled = [&] {
      return (v / std::pow(10., exp / 2)) / std::pow(10., exp - exp / 2);
    };
    auto mantissa = QString::number(scaled(), 'f', digits);
    if (std::abs(mantissa.toDouble()) >= 1000.) {
      exp += 3;
      mantissa = QString::number(scaled(), 'f', digits);
    }
    return mantissa + "e" + (exp >= 0 ? "+" : "") + QString::number(exp);
  }
};
} // namespace gmp::xy
