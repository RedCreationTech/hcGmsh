#pragma once
#include <QHash>
#include <QString>
#include <algorithm>

namespace gmp::shell_connectivity {
// Abaqus and MSH store corners, then edge nodes in perimeter order,
// followed by the face node (if present). Keep the INP type separately:
// arity alone cannot distinguish a shell, a membrane, or a solid.
inline int arity(const QString &type) {
  static const QHash<QString, int> sizes = {
      {"S3", 3},    {"S3R", 3},    {"STRI3", 3}, {"S4", 4},   {"S4R", 4},
      {"S4R5", 4},  {"STRI65", 6}, {"S8R", 8},   {"S8R5", 8}, {"S9R5", 9},
      {"M3D3", 3},  {"M3D4", 4},   {"M3D4R", 4}, {"M3D6", 6}, {"M3D8", 8},
      {"M3D8R", 8}, {"M3D9", 9},   {"M3D9R", 9}};
  return sizes.value(type);
}
inline int mshType(int n) {
  switch (n) {
  case 3:
    return 2;
  case 4:
    return 3;
  case 6:
    return 9;
  case 8:
    return 16;
  case 9:
    return 10;
  default:
    return 0;
  }
}
inline int corners(int n) { return n == 3 || n == 6 ? 3 : 4; }

// Keep corner 1 fixed. The closing edge becomes the first edge, so all
// midside nodes reverse. The optional ninth node stays at the center.
template <typename Iter> void reverseWinding(Iter first, int n) {
  const int count = corners(n);
  std::reverse(first + 1, first + count);
  if (n > count)
    std::reverse(first + count, first + 2 * count);
}
} // namespace gmp::shell_connectivity
