#pragma once
#include "CaeXYData.h"
#include <QVariantMap>

namespace gmp::xy {
const QMap<QString, QStringList> &processingArguments();
Series process(const QString &name, const Series &source,
               const QVariantMap &params);
} // namespace gmp::xy
