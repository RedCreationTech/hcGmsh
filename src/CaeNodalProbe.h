#pragma once
#include "CaeResultValue.h"
#include <QVector>

namespace gmp::resultValue {
// Indexed by the original mesh row, never by a displayed vertex or local label.
struct NodalProbe {
  struct Reading {
    QList<int> sources;
    int region;
    bool averaged;
    std::array<double, 3> values{};
  };
  QVector<QList<int>> adjacent;
  std::array<QVector<double>, 3> original, deformed;
  QVector<QList<Reading>> samples;
  bool tensor = false, vector = false;
  int mode = 0, columns = 1;
  QString title;
  bool load(const CaeOdbReader &, int frame, QString field, int component,
            int requested, const QString &deform, Options options,
            history::NumericForm form, const ComplexGeometry *geometry,
            const QSet<QString> *displayed);
};
} // namespace gmp::resultValue
