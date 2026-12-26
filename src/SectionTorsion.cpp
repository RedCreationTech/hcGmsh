#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "SectionProfile.h"
#include <Eigen/SparseCholesky>
#include <algorithm>
#include <vector>

namespace cae_profile {
// Minimise integral ((w,x - y)^2 + (w,y + x)^2) over the section.
// Continuous linear warping, free boundaries (including the hole in a box).
// Put grid lines on every wall edge, integrate the polar term exactly.
double torsion(int k, double b, double h, double t, double polar, double cx,
               double cy, int divisions) {
  const double step = std::max(b, h) / divisions;
  auto grid = [&](std::vector<double> breaks) {
    std::sort(breaks.begin(), breaks.end());
    std::vector<double> points{0};
    for (double end : breaks) {
      double start = points.back();
      if (end <= start)
        continue;
      int n = std::max(2, int(std::ceil((end - start) / step)));
      for (int i = 1; i <= n; i++)
        points.push_back(start + (end - start) * i / n);
    }
    return points;
  };
  auto xs = grid(k == 4   ? std::vector<double>{(b - t) / 2, (b + t) / 2, b}
                 : k == 3 ? std::vector<double>{t, b - t, b}
                          : std::vector<double>{t, b});
  auto ys = grid(k == 6 ? std::vector<double>{t, h}
                        : std::vector<double>{t, h - t, h});
  // Only active nodes are numbered. Pin one arbitrary node to remove the
  // additive constant without constraining the free warping at the boundary.
  std::vector<int> nodes(xs.size() * ys.size(), -1);
  int count = 0;
  auto node = [&](int i, int j) {
    auto &id = nodes[i * ys.size() + j];
    if (id < 0)
      id = count++;
    return id;
  };
  Eigen::VectorXd rhs = Eigen::VectorXd::Zero(nodes.size());
  std::vector<Eigen::Triplet<double>> terms;
  for (int i = 1; i < int(xs.size()); ++i)
    for (int j = 1; j < int(ys.size()); ++j) {
      double x = xs[i - 1], y = ys[j - 1], dx = xs[i] - x, dy = ys[j] - y;
      double u = x + dx / 2, v = y + dy / 2;
      if (v > t && (k == 6 || v < h - t) &&
          (k == 4 ? std::abs(u - b / 2) > t / 2
                  : u > t && (k != 3 || u < b - t)))
        continue;
      auto triangle = [&](int a, int b, int c, double s) {
        int ids[] = {a, b, c};
        double gx[] = {-s / dx, s / dx, 0}, gy[] = {-s / dy, 0, s / dy};
        double X = u - s * dx / 6 - cx, Y = v - s * dy / 6 - cy,
               area = dx * dy / 2;
        for (int m = 0; m < 3; ++m)
          if (ids[m]) {
            rhs[ids[m]] += area * (gx[m] * Y - gy[m] * X);
            for (int n = 0; n < 3; ++n)
              if (ids[n])
                terms.emplace_back(ids[m], ids[n],
                                   area * (gx[m] * gx[n] + gy[m] * gy[n]));
          }
      };
      int a = node(i - 1, j - 1), b1 = node(i, j - 1), c = node(i - 1, j),
          d = node(i, j);
      triangle(a, b1, c, 1);
      triangle(d, c, b1, -1);
    }
  if (!count)
    return 0;
  terms.emplace_back(0, 0, 1);
  Eigen::SparseMatrix<double> K(count, count);
  K.setFromTriplets(terms.begin(), terms.end());
  Eigen::SimplicialLDLT<Eigen::SparseMatrix<double>> solver(K);
  if (solver.info() != Eigen::Success)
    return 0;
  auto f = rhs.head(count);
  return polar - f.dot(solver.solve(f));
}
} // namespace cae_profile
#endif
