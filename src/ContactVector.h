#pragma once

#include <array>
#include <vtkMath.h>

namespace gmp::detection {
using Point = std::array<double, 3>;

inline Point minus(const Point &a, const Point &b) {
  return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

inline Point cross(const Point &a, const Point &b) {
  Point result;
  vtkMath::Cross(a.data(), b.data(), result.data());
  return result;
}

inline double dot(const Point &a, const Point &b) {
  return vtkMath::Dot(a.data(), b.data());
}

} // namespace gmp::detection
