#pragma once
#include <QTemporaryDir>
#include <QVariantMap>

namespace gmp {
struct CaeProgress;
struct CaeOdbReader {
  QTemporaryDir directory;
  QVariantMap params;
  void open(const QString &path, CaeProgress &task);
};
} // namespace gmp
