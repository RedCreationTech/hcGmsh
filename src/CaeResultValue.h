#pragma once
#include "CaeNumericForm.h"
#include <QJsonObject>
#include <QSet>
#include <QString>
#include <algorithm>
#include <array>
#include <cmath>

namespace gmp {
struct CaeOdbReader;
class ComplexGeometry;
namespace resultValue {
// Persist the Abaqus identifier, not the row number in the field dialog.
inline constexpr const char *invariants[] = {
    "MISES",         "TRESCA",        "PRESS",        "INV3",
    "MAX_PRINCIPAL", "MID_PRINCIPAL", "MIN_PRINCIPAL"};
using Tensor = std::array<double, 6>; // 11,22,33,12,13,23 in physical shear
inline double invariant(const Tensor &a, int index) {
  // Scale before squaring or cubing. The principal values are the three
  // roots of the characteristic polynomial of the deviator plus the mean.
  double scale = 0;
  for (double x : a)
    scale = std::max(scale, std::abs(x));
  if (!scale)
    return 0.;
  if ((index == 1 || index >= 4) && a[3] == 0 && a[4] == 0 && a[5] == 0) {
    // Preserve exact endpoints (including repeated principal values) for
    // diagonal fields and exact-bound membership tests.
    std::array<double, 3> values{a[0], a[1], a[2]};
    std::sort(values.begin(), values.end());
    return index == 1 ? values.back() - values.front() : values[6 - index];
  }
  const double mean = (a[0] / scale + a[1] / scale + a[2] / scale) / 3;
  if (index == 2)
    return -mean * scale;
  const double x = a[0] / scale - mean, y = a[1] / scale - mean,
               z = a[2] / scale - mean;
  const double u = a[3] / scale, v = a[4] / scale, w = a[5] / scale;
  const double q =
      std::sqrt(1.5 * (x * x + y * y + z * z + 2 * (u * u + v * v + w * w)));
  if (index == 0)
    return q * scale;
  const double r3 =
      13.5 * (x * y * z + 2 * u * v * w - x * w * w - y * v * v - z * u * u);
  if (index == 3)
    return std::cbrt(r3) * scale;
  if (!q)
    return index == 1 ? 0. : mean * scale;
  const double theta = std::acos(std::clamp(r3 / (q * q * q), -1., 1.)) / 3;
  const double hi = 2 * q * std::cos(theta) / 3;
  const double lo = -2 * q * std::cos(std::acos(-1.) / 3 - theta) / 3;
  if (index == 1)
    return (hi - lo) * scale;
  return (mean + (index == 4 ? hi : index == 5 ? -hi - lo : lo)) * scale;
}
struct Options {
  bool average = true;
  bool boundaries = true;
  int threshold = 75;
  bool after = false;
  bool displayedOnly = false;
  bool featureEdges = true;
  int featureAngle = 20;
};
bool connectedNodes(const CaeOdbReader &odb, const QSet<QString> &elements,
                    QSet<QString> &members);
bool valid(const QString &rule);
bool evaluate(const CaeOdbReader &odb, const QString &rule, int frame,
              const Options &options, history::NumericForm form,
              const ComplexGeometry *geometry, QSet<QString> &members);
} // namespace resultValue
} // namespace gmp
