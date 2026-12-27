#pragma once

namespace gmp {
// VTK and Abaqus number these midside nodes by the same edge order.
// Entry i is the zero-based index of node i in Gmsh connectivity.
inline const int *quadraticSolidOrder(int nodes) {
  static constexpr int tet[] = {0, 1, 2, 3, 4, 5, 6, 7, 9, 8};
  static constexpr int hex[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 11,
                                13, 9, 16, 18, 19, 17, 10, 12, 14, 15};
  return nodes == 10 ? tet : nodes == 20 ? hex : nullptr;
}
} // namespace gmp
