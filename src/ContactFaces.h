#pragma once
#include <QSet>
#include <QStringList>

namespace gmp::contact {
// Contact surfaces use the same space-separated group names as mesh regions.
// Preserve order in the project, but compare membership independent of order.
inline QStringList members(const QString &side) {
  return side.simplified().split(' ', Qt::SkipEmptyParts);
}

inline QSet<QString> faces(const QString &side) {
  const auto names = members(side);
  return {names.begin(), names.end()};
}

inline bool validSide(const QString &side, const QStringList &boundaries) {
  const auto names = members(side);
  if (names.isEmpty() || (names.size() > 1 && boundaries.contains(side)))
    return false;
  for (const auto &name : names)
    if (!boundaries.contains(name))
      return false;
  return true;
}
} // namespace gmp::contact
