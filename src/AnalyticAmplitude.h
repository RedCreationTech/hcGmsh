#pragma once
#include <QStringList>
#include <QVariantMap>
#include <cmath>
#include <limits>

namespace gmp {
// Store numeric parameters in *AMPLITUDE order. The expression is derived
// again after time rebasing and scaling, never parsed from the user's text.
struct AnalyticAmplitude {
  QString kind;
  QList<double> values;
  static QString title(const QString &kind) {
    if (kind == "PERIODIC")
      return "周期";
    if (kind == "MODULATED")
      return "调制";
    if (kind == "DECAY")
      return "指数衰减";
    return {};
  }
  static AnalyticAmplitude read(const QVariantMap &p) {
    AnalyticAmplitude a{p.value("_cae_definition").toString(), {}};
    for (auto token :
         p.value("_cae_parameters").toString().simplified().split(' ')) {
      bool ok;
      double d = token.toDouble(&ok);
      if (!ok) {
        a.values.clear();
        break;
      }
      a.values << d;
    }
    return a;
  }
  QString error() const {
    const auto &v = values;
    for (double x : v)
      if (!std::isfinite(x))
        return "幅值参数必须是有限数值";
    if (kind == "PERIODIC") {
      if (v.size() < 6 || v.size() % 2 || v[0] != (v.size() - 4) / 2)
        return "周期项数须与 A、B 系数对数一致，至少一对";
      if (v[1] <= 0 || !std::isfinite(v[0] * v[1]))
        return "圆频率必须为正，各阶频率须有限";
    } else if (kind == "MODULATED") {
      if (v.size() != 5)
        return "调制幅值需要五个参数";
      if (v[3] <= 0 || v[4] <= 0)
        return "两个圆频率必须为正";
    } else if (kind == "DECAY") {
      if (v.size() != 4)
        return "指数衰减幅值需要四个参数";
      if (v[3] <= 0)
        return "衰减时间必须为正";
    } else
      return "无法识别幅值类型";
    return {};
  }
  double sample(double time) const {
    if (!error().isEmpty() || !std::isfinite(time))
      return std::numeric_limits<double>::quiet_NaN();
    const auto &v = values;
    const double elapsed = time - v[2];
    double out = kind == "PERIODIC" ? v[3] : v[0];
    if (elapsed < 0)
      return out;
    if (kind == "PERIODIC") {
      for (int i = 4; i < v.size(); i += 2) {
        double phase = ((i - 2) / 2) * v[1] * elapsed;
        out += v[i] * std::cos(phase) + v[i + 1] * std::sin(phase);
      }
      return out;
    }
    if (kind == "DECAY")
      return out + v[1] * std::exp(-elapsed / v[3]);
    return out + v[1] * std::sin(v[3] * elapsed) * std::sin(v[4] * elapsed);
  }
  static QString number(double x) { return QString::number(x, 'g', 17); }
  QString expression(const QString &time = "t", double scale = 1) const {
    if (time.isEmpty() || !error().isEmpty() || !std::isfinite(scale))
      return {};
    const auto &v = values;
    bool finite = true;
    auto coef = [&](int i) {
      double product = v[i] * scale;
      finite &= std::isfinite(product);
      return "(" + number(product) + ")";
    };
    const QString dt = "(" + time + "-(" + number(v[2]) + "))";
    const auto base = coef(kind == "PERIODIC" ? 3 : 0);
    QString sum = base;
    if (kind == "PERIODIC") {
      for (int i = 4; i < v.size(); i += 2) {
        auto phase = number(((i - 2) / 2) * v[1]) + "*" + dt;
        sum += "+" + coef(i) + "*cos(" + phase + ")+" + coef(i + 1) + "*sin(" +
               phase + ")";
      }
    } else if (kind == "DECAY")
      sum += "+" + coef(1) + "*exp(-" + dt + "/" + number(v[3]) + ")";
    else
      sum += "+" + coef(1) + "*sin(" + number(v[3]) + "*" + dt + ")*sin(" +
             number(v[4]) + "*" + dt + ")";
    if (!finite)
      return {};
    return "'if(" + time + "<(" + number(v[2]) + ")," + base + "," + sum + ")'";
  }
  QVariantMap parameters(bool total) const {
    QStringList raw;
    for (double value : values)
      raw << number(value);
    return {{"type", "ParsedFunction"},
            {"_cae_time", total ? "total" : "step"},
            {"_cae_definition", kind},
            {"_cae_parameters", raw.join(" ")},
            {"expression", expression()}};
  }
};
} // namespace gmp
