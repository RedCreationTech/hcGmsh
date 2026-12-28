#pragma once
#include "CaeResultValue.h"
#include <QVector>

namespace gmp {
class CaeSectionState;
}
namespace gmp::resultValue {
// Indexed by the original mesh row, never by a displayed vertex or local label.
struct NodalProbe {
  struct Reading {
    QList<int> sources;
    int region;
    bool averaged;
    std::array<double, 3> values{};
    QString section;
  };
  QVector<QList<int>> adjacent;
  std::array<QVector<double>, 3> original, deformed;
  QVector<QList<Reading>> samples;
  bool tensor = false, vector = false;
  int mode = 0, columns = 1;
  QString title;
  bool layered = false;
  bool load(const CaeOdbReader &, int frame, QString field, int component,
            int requested, const QString &deform, Options options,
            history::NumericForm form, const ComplexGeometry *geometry,
            const QSet<QString> *displayed, const CaeSectionState *state);

private:
  bool loadSection(const CaeOdbReader &, const CaeSectionState &,
                   const QJsonObject &,
                   const QVector<QVector<quint32>> &connectivity, int component,
                   int requested, const Options &,
                   const QSet<QString> *displayed);
};
} // namespace gmp::resultValue
