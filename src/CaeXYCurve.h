#pragma once
#include <QLineF>
#include <QMap>
#include <QStringList>
#include <algorithm>
#include <optional>

namespace gmp::xy {
struct Curve {
  bool line = true, symbol = true, useDefault = true;
  bool autoLine = true, autoSymbol = true;
  int pattern = 0, width = 2, shape = 0, size = 7, frequency = 1;
  QString lineColor, symbolColor, legend;
  QString label(const QString &source) const {
    return useDefault ? source : legend;
  }
  bool marked(qsizetype i) const {
    return symbol && frequency > 0 && i % frequency == 0;
  }
};
using Curves = QMap<QString, Curve>;

// A batch edit acts only on the attribute the user touched. An absent
// common value means the corresponding control must show a mixed state.
template <class T>
std::optional<T> common(const Curves &curves, const QStringList &names,
                        T Curve::*field) {
  std::optional<T> result;
  for (const auto &name : names) {
    auto it = curves.constFind(name);
    if (it == curves.cend())
      return {};
    const auto &v = it.value().*field;
    if (result && *result != v)
      return {};
    result = v;
  }
  return result;
}
inline double distanceToSegment(QPointF point, QPointF a, QPointF b) {
  auto direction = b - a;
  auto norm = QPointF::dotProduct(direction, direction);
  if (norm == 0)
    return QLineF(point, a).length();
  auto t = std::clamp(QPointF::dotProduct(point - a, direction) / norm, 0., 1.);
  return QLineF(point, a + t * direction).length();
}
} // namespace gmp::xy
