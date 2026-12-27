#pragma once
#include <QJsonObject>
#include <QSet>
#include <QString>

namespace gmp {
struct CaeOdbReader;
namespace resultValue {
struct Options {
  bool average = true;
  bool boundaries = true;
  int threshold = 75;
};
bool valid(const QString &rule);
bool evaluate(const CaeOdbReader &odb, const QString &rule, int frame,
              const Options &options, QSet<QString> &members);
} // namespace resultValue
} // namespace gmp
