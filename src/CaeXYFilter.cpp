#include "CaeXYProcessing.h"
#include <cmath>
#include <complex>

namespace gmp::xy {
namespace {
const QMap<QString, int> classes{{"sae60Filter", 100},
                                 {"sae100Filter", 165},
                                 {"sae180Filter", 300},
                                 {"sae600Filter", 1000},
                                 {"sae1000Filter", 1650}};
const QStringList conditions{"CONSTANT", "ZERO", "MIRROR", "REVERSE_MIRROR",
                             "TANGENTIAL"};
using Complex = std::complex<double>;
const double pi = std::acos(-1.);

struct Section {
  double b0, b1, b2, a1, a2, dc;
  // Direct form II transposed. Initialize each section at the steady state
  // of the projected first value, including any passband gain.
  void apply(QList<double> &values) const {
    double y = values.first() * dc;
    double s1 = y - b0 * values.first(), s2 = b2 * values.first() - a2 * y;
    for (double &sample : values) {
      y = b0 * sample + s1;
      s1 = b1 * sample - a1 * y + s2;
      s2 = b2 * sample - a2 * y;
      if (!std::isfinite(y))
        throw QString("滤波结果超出数值范围");
      sample = y;
    }
  }
};

QList<Section> design(const QString &name, int n, double normalized,
                      double ripple) {
  const bool type1 = name == "chebyshev1Filter",
             type2 = name == "chebyshev2Filter";
  const bool sine = name == "sineButterworthFilter";
  const double scale =
      sine ? std::sin(pi * normalized) : std::tan(pi * normalized);
  const double mu = type1   ? std::asinh(1 / ripple) / n
                    : type2 ? std::acosh(1 / ripple) / n
                            : 0;
  const double gain = type1 ? std::pow(std::hypot(1., ripple), -2. / n) : 1.;
  QList<Section> result;
  // Pair conjugate poles, with low-Q sections first. Bilinear transform
  // with prewarping except for the sine response, which maps sin^2(w/2)
  // to (2-z-1/z)/4 and retains the root inside the unit circle.
  for (int k = n / 2 - 1; k >= 0; --k) {
    double theta = pi * (2 * k + 1) / (2 * n);
    Complex p(-std::sin(theta), std::cos(theta));
    if (type1 || type2) {
      p = Complex(p.real() * std::sinh(mu), p.imag() * std::cosh(mu));
      if (type2)
        p = 1. / p;
    }
    p *= scale;
    Complex z;
    if (sine) {
      Complex root = std::sqrt(1. + p * p) - p;
      z = 1. / (root * root);
    } else
      z = (1. + p) / (1. - p);
    double a1 = -2 * z.real(), a2 = std::norm(z);
    if (!(a2 < 1 && 1 + a1 + a2 > 0 && 1 - a1 + a2 > 0))
      throw QString("截止频率或纹波超出稳定计算范围");
    double cross = 2;
    if (type2) {
      Complex zero(0, scale / std::cos(theta));
      cross = -2 * ((1. + zero) / (1. - zero)).real();
    }
    double sum = gain * (1 + a1 + a2);
    if (sine)
      result.append(Section{sum, 0, 0, a1, a2, gain});
    else {
      if (!(2 + cross > 0))
        throw QString("滤波零点超出数值范围");
      double b = sum / (2 + cross);
      result.append(Section{b, b * cross, b, a1, a2, gain});
    }
  }
  return result;
}

double project(const QList<QPointF> &points, int edge, int step, int i,
               const QString &mode) {
  double y = points[edge].y();
  if (mode == "ZERO")
    return 0;
  if (mode == "MIRROR")
    return points[edge + i * step].y();
  if (mode == "REVERSE_MIRROR")
    return 2 * y - points[edge + i * step].y();
  if (mode == "TANGENTIAL")
    return y + i * (y - points[edge + step].y());
  return y;
}
} // namespace

const QMap<QString, QStringList> &filterArguments() {
  static const auto args = [] {
    QMap<QString, QStringList> m;
    QStringList common{"startCondition", "endCondition", "interpolation",
                       "startslope",     "endslope",     "backwardPass"};
    m["butterworthFilter"] =
        QStringList{"cutoffFrequency", "filterOrder"} + common;
    m["sineButterworthFilter"] =
        m["butterworthFilter"] + QStringList{"samplingFrequency"};
    m["chebyshev1Filter"] =
        QStringList{"cutoffFrequency", "rippleFactor", "filterOrder"} + common;
    m["chebyshev2Filter"] = m["chebyshev1Filter"];
    m["saeGeneralFilter"] = QStringList{"cutoffFrequency"} + common;
    for (auto key : classes.keys())
      m[key] = QStringList{"timeScaleFactor"} + common;
    m["decimateFilter"] = {"decimationFactor", "cutoffFactor"};
    return m;
  }();
  return args;
}

Series filterSeries(const QString &name, const Series &source,
                    const QVariantMap &params, double minStep) {
  const bool decimate = name == "decimateFilter";
  const bool sine = name == "sineButterworthFilter";
  auto number = [&](QString key, double fallback = 0.) {
    return params.value(key, fallback).toDouble();
  };
  auto integer = [&](QString key, double fallback) {
    double x = number(key, fallback);
    if (x < 2 || x > std::numeric_limits<int>::max() || x != std::floor(x))
      throw key + " 需要不小于 2 的整数";
    return int(x);
  };
  int order = integer("filterOrder", sine ? 6 : decimate ? 4 : 2);
  if (order % 2 || order > 20)
    throw QString("filterOrder 需要 2 至 20 的偶数");
  double ripple = number("rippleFactor");
  if (name.startsWith("chebyshev") &&
      (ripple <= 0 || (name == "chebyshev2Filter" && ripple >= 1)))
    throw QString(name == "chebyshev2Filter" ? "II 型要求 0 < rippleFactor < 1"
                                             : "I 型要求 rippleFactor > 0");
  QString start = params.value("startCondition", "CONSTANT").toString(),
          end = params.value("endCondition", "CONSTANT").toString();
  QString pass = params.value("backwardPass", "True").toString();
  if (pass != "True" && pass != "False")
    throw QString("backwardPass 请选择 True 或 False");
  bool backward = pass == "True";
  if (!conditions.contains(start) || (backward && !conditions.contains(end)))
    throw QString("边界条件请选择 ") + conditions.join(" / ");
  auto method = params.value("interpolation", "QUADRATIC").toString();
  if (method != "QUADRATIC" && method != "LINEAR" && method != "CUBIC_SPLINE")
    throw QString("请选择 QUADRATIC、LINEAR 或 CUBIC_SPLINE");
  double dt = minStep;
  if (params.contains("samplingFrequency")) {
    double sampling = number("samplingFrequency");
    if (!(sampling > 0))
      throw QString("samplingFrequency 必须大于零");
    dt = .5 / sampling;
  }
  if (!(dt > 0 && std::isfinite(dt)))
    throw QString("采样间隔超出范围");
  int stride = 1;
  double fc = number("cutoffFrequency");
  if (decimate) {
    stride = integer("decimationFactor", 0);
    fc = 1. / dt / stride / integer("cutoffFactor", 3);
  } else if (classes.contains(name)) {
    double factor = number("timeScaleFactor");
    if (factor <= 0)
      throw QString("请指定正的时间比例因子 timeScaleFactor");
    fc = classes.value(name) * factor;
  }
  if (!(fc > 0 && fc * dt < .5))
    throw QString("截止频率必须大于 0 且低于采样率的一半（%1）").arg(.5 / dt);
  auto sections = design(name, order, fc * dt, ripple);
  Series grid = source;
  const auto &original = source.points;
  for (int i = 1; i < original.size(); ++i) {
    if (std::abs(original[i].x() - original[i - 1].x() - dt) <= 1.e-9 * dt)
      continue;
    auto interpolation = params;
    interpolation.insert("xIncrement", dt);
    grid = process("interpolate", source, interpolation);
    if (!source.sampleTimes.isEmpty() && source.timed() && !source.timeAxis) {
      int j = 1;
      for (auto q : std::as_const(grid.points)) {
        while (j < original.size() - 1 && q.x() > original[j].x())
          ++j;
        double t = (q.x() - original[j - 1].x()) /
                   (original[j].x() - original[j - 1].x());
        grid.sampleTimes << (1 - t) * source.timeAt(j - 1) +
                                t * source.timeAt(j);
      }
    }
    break;
  }
  const auto &points = grid.points;
  const int n = points.size();
  if (n < 2)
    throw QString("重采样后至少需要两个点");
  int padding = int(
      std::min<double>(n - 1, std::max(3. * order, std::ceil(3. / (fc * dt)))));
  QList<double> values;
  values.reserve(n + 2 * padding);
  for (int i = padding; i > 0; --i)
    values << project(points, 0, 1, i, start);
  for (auto q : points)
    values << q.y();
  if (backward)
    for (int i = 1; i <= padding; ++i)
      values << project(points, n - 1, -1, i, end);
  for (const auto &section : sections)
    section.apply(values);
  if (backward) {
    std::reverse(values.begin(), values.end());
    for (const auto &section : sections)
      section.apply(values);
    std::reverse(values.begin(), values.end());
  }
  Series out;
  out.timeUnit = grid.timeUnit;
  out.timeAxis = grid.timeAxis;
  out.xLabel = grid.xLabel;
  out.yLabel = grid.yLabel;
  out.points.reserve((n - 1) / stride + 1);
  for (qsizetype i = 0; i < n; i += stride) {
    out.points.append(QPointF(points[i].x(), values[padding + i]));
    if (!grid.sampleTimes.isEmpty() && grid.timed())
      out.sampleTimes << grid.timeAt(i);
  }
  return out;
}
} // namespace gmp::xy
