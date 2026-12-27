#pragma once
#include "CaeXYData.h"
#include <QVariantMap>

namespace gmp::xy {
const QMap<QString, QStringList> &processingArguments();
const QMap<QString, QStringList> &filterArguments();
Series filterSeries(const QString &name, const Series &source,
                    const QVariantMap &params, double minStep);
Series process(const QString &name, const Series &source,
               const QVariantMap &params);
} // namespace gmp::xy
