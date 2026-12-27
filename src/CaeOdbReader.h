#pragma once
#include "CaeMovingFrame.h"
#include <QJsonObject>
#include <QTemporaryDir>
#include <QVariantMap>

namespace gmp {
struct CaeProgress;
struct CaeOdbReader {
  QTemporaryDir directory;
  QVariantMap params;
  QJsonObject
      elements; // ODB labels, types and sets live only with the open database.
  QMap<QString, SessionFrame> datums;
  void open(const QString &path, CaeProgress &task);
  bool inputsCurrent(CaeProgress &task) const;

private:
  QMap<QString, QByteArray> deckFiles;
};
} // namespace gmp
