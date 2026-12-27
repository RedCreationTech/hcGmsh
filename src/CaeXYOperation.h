#pragma once
#include "CaeXYData.h"

namespace gmp::xy {
QStringList operators();
QStringList saveOperators(int count);
QString quoteName(QString name);
// Atomic evaluation: errors leave the output and session repository untouched.
QString evaluate(const QString &text, const QMap<QString, Series> &data,
                 Series &result);
} // namespace gmp::xy
