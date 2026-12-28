#pragma once

#include <algorithm>
#include <cmath>
#include <gmsh.h>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>

namespace gmp::mesh_ui {

// HEX8 only, Gmsh/VTK corner order. Return a positive minimum only when
// the Bernstein convex hull proves that a corner attains the global minimum.
// Otherwise use Gmsh's adaptive minDetJac, including for any suspect cell.
inline std::optional<double> hexCornerMinimum(const double (&points)[8][3]) {
  // The three derivatives on [0,1]^3 are bilinear interpolants of the
  // four oriented edge vectors parallel to each reference axis.
  constexpr int corners[] = {0, 1, 3, 2, 4, 5, 7, 6};
  double u[4][3], v[4][3], w[4][3];
  double scale = 0;
  for (const auto &point : points)
    for (double x : point) {
      if (!std::isfinite(x))
        return {};
      scale = std::max(scale, std::abs(x));
    }
  if (scale < 1e-90 || scale > 1e90)
    return {};
  for (int n = 0; n < 4; ++n) {
    const int yz = n << 1, xz = (n & 1) + ((n & 2) << 1);
    for (int d = 0; d < 3; ++d) {
      u[n][d] = points[corners[yz + 1]][d] - points[corners[yz]][d];
      v[n][d] = points[corners[xz + 2]][d] - points[corners[xz]][d];
      w[n][d] = points[corners[n + 4]][d] - points[corners[n]][d];
    }
  }
  // Expanding det(u,v,w) gives 64 terms. In each variable the product
  // of two linear Bernstein factors is the quadratic factor at index
  // i+j scaled by 1/binom(2,i+j). The reference cube [-1,1]^3 adds 1/8.
  double coeff[3][3][3] = {};
  constexpr double weight[] = {1, .5, 1};
  for (int a = 0; a < 4; ++a)
    for (int b = 0; b < 4; ++b) {
      const double cx = u[a][1] * v[b][2] - u[a][2] * v[b][1];
      const double cy = u[a][2] * v[b][0] - u[a][0] * v[b][2];
      const double cz = u[a][0] * v[b][1] - u[a][1] * v[b][0];
      const int k = (a >> 1) + (b >> 1);
      for (int c = 0; c < 4; ++c) {
        const int i = (b & 1) + (c & 1), j = (a & 1) + (c >> 1);
        const double det = cx * w[c][0] + cy * w[c][1] + cz * w[c][2];
        coeff[i][j][k] += det * weight[i] * weight[j] * weight[k] * .125;
      }
    }
  double corner = std::numeric_limits<double>::infinity(), other = corner;
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
      for (int k = 0; k < 3; ++k) {
        auto &minimum = (i == 1 || j == 1 || k == 1) ? other : corner;
        minimum = std::min(minimum, coeff[i][j][k]);
      }
  // Reject near-degeneracies, poorly resolved offsets and ambiguous ties.
  const double guard =
      256 * std::numeric_limits<double>::epsilon() * scale * scale * scale;
  if (corner <= guard || other <= corner + guard)
    return {};
  return corner;
}
// Preserve tag order across the analytic and adaptive branches. Never call
// getElementQualities with an empty list (it can mean the entire model).
template <typename ReadPoints>
std::size_t hexMinDetJac(const std::vector<std::size_t> &tags, ReadPoints read,
                         std::vector<double> &values) {
  values.resize(tags.size());
  std::vector<std::size_t> unresolved, rows;
  for (std::size_t i = 0; i < tags.size(); ++i) {
    double points[8][3];
    if (read(tags[i], points)) {
      if (const auto minimum = hexCornerMinimum(points)) {
        values[i] = *minimum;
        continue;
      }
    }
    unresolved.push_back(tags[i]);
    rows.push_back(i);
  }
  if (!unresolved.empty()) {
    std::vector<double> adaptive;
    gmsh::model::mesh::getElementQualities(unresolved, adaptive, "minDetJac");
    if (adaptive.size() != rows.size())
      throw std::runtime_error("无法计算 minDetJac");
    for (std::size_t j = 0; j < rows.size(); ++j)
      values[rows[j]] = adaptive[j];
  }
  return tags.size() - rows.size();
}
} // namespace gmp::mesh_ui
