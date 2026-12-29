#pragma once

#include <QString>
#include <cmath>

namespace gmp::material_units {
// Display factors relative to the persisted SI values. The second system
// uses N, mm, s, tonne, K (1 mJ = 1 N mm).
enum Quantity { Pressure, Compliance, Density, Expansion, Conductivity, Heat };
inline double factor(Quantity q, bool metric) {
  if (!metric) return 1.;
  switch (q) {
  case Pressure: return 1.e-6;
  case Compliance: return 1.e6;
  case Density: return 1.e-12;
  case Heat: return 1.e6;
  default: return 1.;
  }
}
inline QString unit(Quantity q, bool metric) {
  switch (q) {
  case Pressure: return metric ? "MPa" : "Pa";
  case Compliance: return metric ? "1/MPa" : "1/Pa";
  case Density: return metric ? "t/mm³" : "kg/m³";
  case Expansion: return "1/K";
  case Conductivity: return metric ? "mW/(mm·K)" : "W/(m·K)";
  case Heat: return metric ? "mJ/(t·K)" : "J/(kg·K)";
  }
  return {};
}
inline QString convert(QString text, Quantity q, bool toMetric) {
  if (text.trimmed().isEmpty() || factor(q, true) == 1.) return text;
  bool ok;
  double value = text.toDouble(&ok);
  if (!ok || !std::isfinite(value)) return text;
  return QString::number(toMetric ? value * factor(q, true) : value / factor(q, true), 'g', 15);
}
inline QString si(QString text, Quantity q, bool metric) {
  return metric ? convert(text, q, false) : text;
}
} // namespace gmp::material_units
