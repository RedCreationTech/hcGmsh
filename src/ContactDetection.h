#pragma once

#include <QMap>
#include <QSet>
#include <QString>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>
#include <vtkCell.h>
#include <vtkDataSet.h>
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

struct Facet {
  QString name;
  Point p[3], normal, low, high;
};

struct Pair {
  QString main, secondary;
  double gap;
};

// Named, oriented planar mesh faces. Require a positive projected area:
// an edge or corner alone cannot provide a contact patch.
inline bool overlap(const Facet &a, const Facet &b) {
  for (const auto *face : {&a, &b})
    for (int i = 0; i < 3; ++i) {
      const auto &origin = face->p[i];
      const auto axis = cross(face->normal, minus(face->p[(i + 1) % 3], origin));
      const auto &other = face == &a ? b : a;
      if (std::none_of(std::begin(other.p), std::end(other.p), [&](const Point &p) {
            return dot(minus(p, origin), axis) >
                   1.e-12 * dot(minus(face->p[(i + 2) % 3], origin), axis);
          }))
        return false;
    }
  return true;
}

class Search {
  std::vector<Facet> faces;
  QMap<QString, double> areas;
  QMap<QPair<QString, QString>, double> gaps;
  size_t i = 0, j = 1;
  double limit;

public:
  explicit Search(double distance) : limit(distance) {}
  int skipped = 0;

  void add(const QString &name, vtkDataSet *grid) {
    for (vtkIdType n = 0; n < grid->GetNumberOfCells(); ++n) {
      auto cell = grid->GetCell(n);
      if (cell->GetCellType() != VTK_TRIANGLE && cell->GetCellType() != VTK_QUAD) {
        ++skipped;
        continue;
      }
      Facet face;
      face.name = name;
      grid->GetPoint(cell->GetPointId(0), face.p[0].data());
      for (int k = 2; k < cell->GetNumberOfPoints(); ++k) {
        grid->GetPoint(cell->GetPointId(k - 1), face.p[1].data());
        grid->GetPoint(cell->GetPointId(k), face.p[2].data());
        face.normal = cross(minus(face.p[1], face.p[0]), minus(face.p[2], face.p[0]));
        const double twiceArea = vtkMath::Normalize(face.normal.data());
        if (!(twiceArea > 0) || !std::isfinite(twiceArea)) {
          ++skipped;
          continue;
        }
        areas[name] += twiceArea / 2;
        for (int d = 0; d < 3; ++d) {
          face.low[d] = std::min({face.p[0][d], face.p[1][d], face.p[2][d]});
          face.high[d] = std::max({face.p[0][d], face.p[1][d], face.p[2][d]});
        }
        faces.push_back(face);
      }
    }
  }

  void start() {
    std::sort(faces.begin(), faces.end(),
              [](const Facet &a, const Facet &b) { return a.low[0] < b.low[0]; });
  }

  // Yield to Qt between chunks so a long search can be stopped.
  bool advance() {
    for (int count = 0; count < 20000 && i < faces.size(); ++count) {
      const auto &a = faces[i];
      if (j == faces.size() || faces[j].low[0] > a.high[0] + limit) {
        j = ++i + 1;
        continue;
      }
      const auto &b = faces[j++];
      if (a.name == b.name || a.low[1] > b.high[1] + limit ||
          b.low[1] > a.high[1] + limit || a.low[2] > b.high[2] + limit ||
          b.low[2] > a.high[2] + limit || dot(a.normal, b.normal) > -0.99999999)
        continue;
      const double gap = dot(minus(b.p[0], a.p[0]), a.normal);
      if (gap < -1.e-12 || gap > limit || !overlap(a, b))
        continue;
      auto key = qMakePair(a.name, b.name);
      if (areas[a.name] < areas[b.name] ||
          (areas[a.name] == areas[b.name] && a.name > b.name))
        std::swap(key.first, key.second);
      gaps[key] = std::min(gaps.value(key, std::numeric_limits<double>::infinity()),
                           std::max(0., gap));
    }
    return i >= faces.size();
  }

  QList<Pair> results() const {
    QList<Pair> pairs;
    for (auto it = gaps.cbegin(); it != gaps.cend(); ++it)
      pairs << Pair{it.key().first, it.key().second, it.value()};
    std::stable_sort(pairs.begin(), pairs.end(),
                     [](const Pair &a, const Pair &b) { return a.gap < b.gap; });
    return pairs;
  }
};
} // namespace gmp::detection
