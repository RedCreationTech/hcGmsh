#pragma once

#include "ContactVector.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <vector>
#include <QString>
#include <vtkCell.h>
#include <memory>
#include <vtkIdList.h>
#include <vtkLine.h>
#include <vtkNew.h>
#include <vtkPoints.h>
#include <vtkTriangle.h>
#include <vtkUnstructuredGrid.h>

namespace gmp::detection::mesh_distance {
using Cancel = std::atomic_bool;

struct Box {
  Point low, high;
  explicit Box(Point p) : low(p), high(p) {}
  void include(const Point &p) {
    for (int k = 0; k < 3; ++k) {
      low[k] = std::min(low[k], p[k]);
      high[k] = std::max(high[k], p[k]);
    }
  }
  double distance2(const Box &b) const {
    double sum = 0;
    for (int k = 0; k < 3; ++k) {
      double d = std::max({low[k] - b.high[k], b.low[k] - high[k], 0.});
      sum += d * d;
    }
    return sum;
  }
};

struct Triangle {
  Point p[3], normal;
  Box box;
  Triangle(Point a, Point b, Point c)
      : p{a, b, c}, normal(cross(minus(b, a), minus(c, a))), box(a) {
    if (!(vtkMath::Normalize(normal.data()) > 0.) ||
        !std::isfinite(dot(normal, normal)))
      throw QString("选定区域包含退化面，无法可靠计算间隙");
    box.include(b);
    box.include(c);
  }

  // Boundary minima are handled by the edge pairs below.
  void project(const Point &point, double &best) const {
    for (int k = 0; k < 3; ++k)
      if (dot(normal, cross(minus(p[(k + 1) % 3], p[k]), minus(point, p[k]))) <
          0.)
        return;
    const double height = dot(minus(point, p[0]), normal);
    best = std::min(best, height * height);
  }
};

inline Point pointAt(vtkPoints *points, vtkIdType i) {
  Point p;
  points->GetPoint(i, p.data());
  for (double x : p)
    if (!std::isfinite(x))
      throw QString("网格坐标无效");
  return p;
}

inline std::vector<Triangle> facets(vtkUnstructuredGrid *mesh,
                                    const Cancel &stop) {
  std::vector<Triangle> result;
  vtkNew<vtkIdList> indices;
  vtkNew<vtkPoints> points;
  points->SetDataTypeToDouble();
  for (vtkIdType i = 0; i < mesh->GetNumberOfCells(); ++i) {
    if (stop)
      throw QString();
    auto cell = mesh->GetCell(i);
    indices->Reset();
    points->Reset();
    if (cell->GetCellDimension() != 2 ||
        !cell->Triangulate(0, indices, points) ||
        !points->GetNumberOfPoints() || points->GetNumberOfPoints() % 3)
      throw QString("选定区域不能离散为网格面");
    for (vtkIdType j = 0; j < points->GetNumberOfPoints(); j += 3)
      result.emplace_back(pointAt(points, j), pointAt(points, j + 1),
                          pointAt(points, j + 2));
  }
  if (result.empty())
    throw QString("网格面为空");
  return result;
}

inline void closest(Triangle &a, Triangle &b, double &best) {
  if (a.box.distance2(b.box) >= best)
    return;
  if (vtkTriangle::TrianglesIntersect(a.p[0].data(), a.p[1].data(),
                                      a.p[2].data(), b.p[0].data(),
                                      b.p[1].data(), b.p[2].data())) {
    best = 0;
    return;
  }
  for (int i = 0; i < 3; ++i) {
    a.project(b.p[i], best);
    b.project(a.p[i], best);
    for (int j = 0; j < 3; ++j) {
      double u, v, p[3], q[3];
      best = std::min(best,
                      vtkLine::DistanceBetweenLineSegments(
                          a.p[i].data(), a.p[(i + 1) % 3].data(), b.p[j].data(),
                          b.p[(j + 1) % 3].data(), p, q, u, v));
    }
  }
}

// Visit nearer boxes first. The best distance is an upper bound for all
// remaining cells, independent of the tolerance used for automatic detection.
struct Tree {
  using Iter = std::vector<Triangle>::iterator;
  Iter begin, end;
  Box box;
  std::unique_ptr<Tree> left, right;
  Tree(Iter a, Iter b, const Cancel &stop) : begin(a), end(b), box(a->box) {
    if (stop)
      throw QString();
    for (auto it = a + 1; it != b; ++it) {
      box.include(it->box.low);
      box.include(it->box.high);
    }
    if (b - a <= 8)
      return;
    auto extent = minus(box.high, box.low);
    int k =
        int(std::max_element(extent.begin(), extent.end()) - extent.begin());
    auto mid = a + (b - a) / 2;
    std::nth_element(a, mid, b, [k](const Triangle &x, const Triangle &y) {
      return x.box.low[k] + x.box.high[k] < y.box.low[k] + y.box.high[k];
    });
    left = std::make_unique<Tree>(a, mid, stop);
    right = std::make_unique<Tree>(mid, b, stop);
  }
  void visit(Triangle &query, double &best, const Cancel &stop) const {
    if (stop)
      throw QString();
    if (box.distance2(query.box) >= best)
      return;
    if (!left) {
      for (auto it = begin; it != end; ++it)
        closest(*it, query, best);
      return;
    }
    auto a = left.get(), b = right.get();
    if (a->box.distance2(query.box) > b->box.distance2(query.box))
      std::swap(a, b);
    a->visit(query, best, stop);
    b->visit(query, best, stop);
  }
};

inline double meshGap(vtkUnstructuredGrid *a, vtkUnstructuredGrid *b,
                      const Cancel &stop) {
  auto first = facets(a, stop), other = facets(b, stop);
  if (first.size() < other.size())
    first.swap(other);
  Tree tree(first.begin(), first.end(), stop);
  double best = std::numeric_limits<double>::infinity();
  for (auto &query : other) {
    tree.visit(query, best, stop);
    if (best == 0.)
      break;
  }
  return std::sqrt(best);
}

} // namespace gmp::detection::mesh_distance
