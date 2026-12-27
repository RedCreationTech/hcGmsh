#pragma once
#include "CaeTensorSymbols.h"

namespace gmp::tensor {
inline double dot(const std::array<double, 3> &a,
                  const std::array<double, 3> &b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// The unfiltered result reader and the surface pipeline must agree on
// component order, orientation and the engineering shear convention.
inline std::array<double, 6> rotate(std::array<double, 6> c,
                                    const Basis &source, const Target &target,
                                    bool engineering) {
  if (engineering)
    for (int k = 3; k < 6; ++k)
      c[k] *= .5;
  if (!target)
    return c;
  // Rows map global vectors to local coordinates. R = target * source^T.
  double R[3][3];
  for (int a = 0; a < 3; ++a)
    for (int b = 0; b < 3; ++b)
      R[a][b] = dot((*target)[a], source[b]);
  const double T[3][3] = {
      {c[0], c[3], c[4]}, {c[3], c[1], c[5]}, {c[4], c[5], c[2]}};
  constexpr int pairs[6][2] = {{0, 0}, {1, 1}, {2, 2}, {0, 1}, {0, 2}, {1, 2}};
  std::array<double, 6> rotated{};
  for (int k = 0; k < 6; ++k)
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j)
        rotated[k] += R[pairs[k][0]][i] * T[i][j] * R[pairs[k][1]][j];
  return rotated;
}

inline std::array<double, 3>
polar(const Spatial &space, std::array<double, 3> point, bool &singular) {
  for (int i = 0; i < 3; ++i)
    point[i] -= space.origin[i];
  const double x = dot(space.reference[0], point),
               y = dot(space.reference[1], point),
               z = dot(space.reference[2], point);
  const double rho = std::hypot(x, y);
  const bool axis = rho <= 1.e-12 * std::abs(z);
  singular |= axis;
  const bool sphere = space.system == System::Spherical;
  return {sphere ? std::hypot(rho, z) : rho, axis ? 0. : std::atan2(y, x),
          sphere ? (rho == 0 && z == 0 ? 0. : std::atan2(z, rho)) : z};
}
inline std::array<double, 3> angularDelta(const Spatial &space,
                                          std::array<double, 3> point,
                                          const std::array<double, 3> &u,
                                          bool &singular) {
  const auto start = polar(space, point, singular);
  for (int j = 0; j < 3; ++j)
    point[j] += u[j];
  auto end = polar(space, point, singular);
  for (int j = 0; j < 3; ++j)
    end[j] -= start[j];
  end[1] = std::remainder(end[1], 2. * std::acos(-1.));
  return end;
}
} // namespace gmp::tensor
