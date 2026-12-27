#pragma once
#include <QPointF>
#include <QSet>
#include <QStringList>
#include <cmath>

namespace gmp::history {
struct NumericForm {
  enum Mode {
    Magnitude,
    Phase,
    Real,
    Imaginary,
    AtAngle,
    Minimum,
    Maximum,
    AbsMaximum
  };
  Mode mode = Real;
  double angle = 0;
  static QStringList names() {
    return {"幅值",         "相位角",       "实部",         "虚部",
            "指定角度的值", "包络：最小值", "包络：最大值", "包络：最大绝对值"};
  }
  QString label() const {
    return mode == AtAngle ? QString("角度 %1°").arg(angle, 0, 'g', 10)
                           : names().at(mode);
  }
  double value(QPointF pair) const {
    double re = pair.x(), im = pair.y();
    switch (mode) {
    case Real:
      return re;
    case Imaginary:
      return im;
    case Phase:
      return re == 0 && im == 0 ? 0 : std::atan2(im, re) * 180 / std::acos(-1.);
    case AtAngle: {
      double deg = std::remainder(angle, 360.);
      if (deg == 0)
        return re;
      if (deg == 90)
        return -im;
      if (deg == -90)
        return im;
      if (std::abs(deg) == 180)
        return -re;
      double radians = deg * std::acos(-1.) / 180.;
      return re * std::cos(radians) - im * std::sin(radians);
    }
    case Minimum:
      return -std::hypot(re, im);
    case Maximum:
    case AbsMaximum:
    case Magnitude:
      return std::hypot(re, im);
    }
    return re;
  }
  QString axis(QString name, QString unit) const {
    return QString("%1 · %2 %3")
        .arg(name, label(), mode == Phase ? "°" : unit)
        .trimmed();
  }
};

// Paired scalar/components are projected on read. Persisted XY objects
// contain only the selected numeric form. No pairing by column position.
struct Columns {
  QString axis, error;
  QStringList names;
  QSet<QString> paired;
  bool frequency() const { return axis == "frequency"; }
  explicit Columns(QStringList header) {
    axis = header.value(0);
    if (header.size() < 2 || (!frequency() && axis != "time")) {
      error = "历史输出要求 time 或 frequency 为首列";
      return;
    }
    header.removeFirst();
    QSet<QString> fields(header.cbegin(), header.cend());
    if (fields.size() != header.size() || fields.contains("") ||
        fields.contains(axis)) {
      error = "历史输出列名必须非空且唯一";
      return;
    }
    for (auto name : header) {
      if (name.endsWith(".real") || name.endsWith(".imag")) {
        auto base = name.chopped(5);
        if (base.isEmpty() || fields.contains(base) ||
            !fields.contains(base + ".real") ||
            !fields.contains(base + ".imag")) {
          error = "复数变量需要唯一的 .real 和 .imag 配对列：" + base;
          return;
        }
        if (name.endsWith(".imag"))
          continue;
        name = base;
        paired.insert(name);
      }
      names << name;
    }
  }
};
struct ComplexSamples {
  QString name, unit;
  QList<QPointF> pairs;
};
} // namespace gmp::history
