#pragma once
#include "CaeMovingFrame.h"
#include <QTemporaryDir>
#include <QVariantMap>

namespace gmp {
struct CaeProgress;
struct CaeOdbReader {
  QTemporaryDir directory;
  QVariantMap params;
  QMap<QString, SessionFrame> datums;
  void open(const QString &path, CaeProgress &task);
  bool inputsCurrent(CaeProgress &task) const;

private:
  QMap<QString, QByteArray> deckFiles;
};
} // namespace gmp
