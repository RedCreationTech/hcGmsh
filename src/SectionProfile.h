#pragma once
#include <QPainterPath>
#include <QStandardPaths>
#include <QVariant>
#include <algorithm>
#include <cmath>
namespace cae_profile {
inline QString libraryPath(QObject *w) {
  auto folder = w->property("profileDirectory").toString();
  if (folder.isEmpty())
    folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  return folder + "/profiles.ini";
}
inline bool thick(int k, double b, double h, double t) {
  return k >= 3 && t >= .2 * std::min(b, h);
}
double torsion(int, double, double, double, double, double, double,
               int divisions);
struct Properties {
  double A, ix, iy, ixy, J, x, y;
  QPainterPath path;
};
inline Properties calculate(int k, double B, double H, double T,
                            int divisions = 0) {
  bool round = k == 1 || k == 2;
  double A = 0, ix = 0, iy = 0, ixy = 0, x = 0, y = 0;
  QPainterPath path;
  path.setFillRule(Qt::WindingFill);
  auto rect = [&](double u, double v, double a, double z) {
    double area = a * z;
    A += area;
    x += area * (u + a / 2);
    y += area * (v + z / 2);
    ix += area * (z * z / 12 + std::pow(v + z / 2, 2));
    iy += area * (a * a / 12 + std::pow(u + a / 2, 2));
    ixy += area * (u + a / 2) * (v + z / 2);
    path.addRect(u, v, a, z);
  };
  if (round) {
    double d = k == 2 ? B - 2 * T : 0;
    A = std::acos(-1.) * (B * B - d * d) / 4;
    ix = iy = A * (B * B + d * d) / 16;
    x = y = B / 2;
    path.setFillRule(Qt::OddEvenFill);
    path.addEllipse(QRectF(0, 0, B, B));
    if (d > 0)
      path.addEllipse(QRectF(T, T, d, d));
  } else {
    if (k == 0)
      rect(0, 0, B, H);
    else {
      rect(0, 0, B, T);
      if (k != 6)
        rect(0, H - T, B, T);
      rect(k == 4 ? (B - T) / 2 : 0, T, T, H - (k == 6 ? 1 : 2) * T);
      if (k == 3)
        rect(B - T, T, T, H - 2 * T);
    }
    x /= A;
    y /= A;
    ix -= A * y * y;
    iy -= A * x * x;
    ixy -= A * x * y;
  }

  double J = 0;
  if (round)
    J = ix + iy;
  else if (k == 0) {
    // Saint-Venant series for a rectangular section.
    const double a = std::max(B, H), b = std::min(B, H), pi = std::acos(-1.);
    double sum = 0;
    for (int n = 1; n < 100; n += 2)
      sum += std::tanh(n * pi * a / (2 * b)) / std::pow(n, 5);
    J = a * b * b * b / 3 * (1 - 192 * b * sum / (std::pow(pi, 5) * a));
  } else if (thick(k, B, H, T)) {
    // Keep the validated closed-box mesh. Open corners need finer resolution.
    J = torsion(k, B, H, T, ix + iy, x, y,
                divisions > 0 ? divisions : (k == 3 ? 64 : 128));
  } else if (k == 3) {
    // Bredt's closed thin wall formula along the median line.
    J = 2 * std::pow((B - T) * (H - T), 2) * T / (B + H - 2 * T);
  } else
    J = A * T * T / 3; // open, uniform thin walls
  return {A, ix, iy, ixy, J, x, y, path};
}
} // namespace cae_profile
