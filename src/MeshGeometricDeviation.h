#pragma once
#include "ScopedGmshFileModel.h"
#include <QFile>
#include <QTemporaryDir>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <vtkCell.h>
#include <vtkIdList.h>
#include <vtkNew.h>
#include <vtkUnstructuredGrid.h>

namespace gmp::mesh_ui {
namespace deviation {
using Point = std::array<double, 3>;
using Edge = std::pair<vtkIdType, vtkIdType>;

struct Parent {
  int dim, tag;
  Point low, high;
  bool flat;

  Parent(int d, int id) : dim(d), tag(id) {
    gmsh::model::getBoundingBox(dim, tag, low[0], low[1], low[2], high[0],
                                high[1], high[2]);
    std::string kind;
    gmsh::model::getType(dim, tag, kind);
    flat = kind == "Line" || kind == "Plane";
  }

  double gap(const Point &p) const {
    std::vector<double> xyz, uv;
    gmsh::model::getClosestPoint(dim, tag, {p[0], p[1], p[2]}, xyz, uv);
    if (xyz.size() != 3)
      throw std::runtime_error("CAD projection failed");
    double distance = std::hypot(xyz[0] - p[0], xyz[1] - p[1], xyz[2] - p[2]);
    if (!std::isfinite(distance))
      throw std::runtime_error("Invalid CAD projection");
    return distance;
  }

  bool contains(const Point &p, double tol) const {
    for (int k = 0; k < 3; ++k)
      if (p[k] < low[k] - tol || p[k] > high[k] + tol)
        return false;
    return gap(p) <= tol;
  }

  double factor(const Point &a, const Point &b, const Point *mid) const {
    Point delta{b[0] - a[0], b[1] - a[1], b[2] - a[2]}, bow{};
    double length = std::hypot(delta[0], delta[1], delta[2]);
    if (!(length > 0))
      throw std::runtime_error("Zero length edge");
    // A quadratic Lagrange edge interpolates the three nodes at 0, 1/2, 1.
    // A line or plane contains the entire polynomial if it contains all three.
    if (flat && (!mid || gap(*mid) <= 1.e-12 * length))
      return 0;
    if (mid) {
      for (int k = 0; k < 3; ++k)
        bow[k] = 4 * (((*mid)[k] - a[k]) - 0.5 * delta[k]);
      // Eight-point Gauss-Legendre integration of |dx/dt| over [0,1].
      constexpr double x[] = {.1834346424956498, .5255324099163290,
                              .7966664774136267, .9602898564975363};
      constexpr double w[] = {.3626837833783620, .3137066458778873,
                              .2223810344533745, .1012285362903763};
      length = 0;
      for (int i = 0; i < 4; ++i)
        for (double r : {-x[i], x[i]})
          length += .5 * w[i] *
                    std::hypot(delta[0] + r * bow[0], delta[1] + r * bow[1],
                               delta[2] + r * bow[2]);
      if (!(length > 0) || !std::isfinite(length))
        throw std::runtime_error("Invalid quadratic edge");
    }
    auto sample = [&](double t) {
      Point p;
      for (int k = 0; k < 3; ++k)
        p[k] = a[k] + t * (delta[k] + (1 - t) * bow[k]);
      return gap(p);
    };
    // A spline need not be symmetric about the chord midpoint. Refine
    // every sampled local maximum, retaining the exact midpoint for arcs.
    constexpr int n = 16;
    std::array<double, n + 1> values{};
    double worst = 0;
    for (int i = 1; i < n; ++i) {
      values[i] = sample(double(i) / n);
      worst = std::max(worst, values[i]);
    }
    if (worst < 1.e-12 * length)
      return 0;
    for (int i = 1; i < n; ++i) {
      if (values[i] < values[i - 1] || values[i] <= values[i + 1])
        continue;
      double lo = double(i - 1) / n, hi = double(i + 1) / n;
      for (int j = 0; j < 24; ++j) {
        double l = (2 * lo + hi) / 3, r = (lo + 2 * hi) / 3;
        double gl = sample(l), gr = sample(r);
        worst = std::max({worst, gl, gr});
        if (gl > gr)
          hi = r;
        else
          lo = l;
      }
    }
    return worst / length;
  }
};

struct Boundary {
  int count = 0;
  vtkIdType mid = -1;
  std::set<int> faces;
};

// The MSH may contain only volume elements. Recover exposed facets from
// connectivity and associate each whole facet with its parent CAD surface.
// Only a mesh boundary or a change of CAD face can identify a curve.
inline std::vector<double> factors(vtkUnstructuredGrid *grid,
                                   const QByteArray &brep,
                                   const std::vector<int> &regions) {
  QTemporaryDir dir;
  QFile snapshot(dir.filePath("parent.brep"));
  if (!dir.isValid() || !snapshot.open(QIODevice::WriteOnly) ||
      snapshot.write(brep) != brep.size() || !snapshot.flush())
    throw std::runtime_error("Cannot read CAD snapshot");
  snapshot.close();
  ScopedGmshFileModel model(snapshot.fileName());
  gmsh::vectorpair tags;
  gmsh::model::getEntities(tags, 2);
  std::map<int, Parent> surfaces, curves;
  std::map<int, std::set<int>> boundaries;
  for (auto [d, tag] : tags) {
    surfaces.try_emplace(tag, d, tag);
    gmsh::vectorpair lines;
    gmsh::model::getBoundary({{d, tag}}, lines, false, false, false);
    for (auto [dim, line] : lines) {
      boundaries[tag].insert(line);
      curves.try_emplace(line, dim, line);
    }
  }
  auto point = [&](vtkIdType id) {
    Point p;
    grid->GetPoint(id, p.data());
    return p;
  };
  const double tol = std::max(1.e-7, grid->GetLength() * 1.e-10);
  std::map<Edge, Boundary> edges;
  vtkNew<vtkIdList> neighbors;
  grid->BuildLinks();
  for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
    auto cell = grid->GetCell(i);
    const bool solid = cell->GetCellDimension() == 3;
    for (int j = 0; j < (solid ? cell->GetNumberOfFaces() : 1); ++j) {
      auto face = solid ? cell->GetFace(j) : cell;
      if (solid) {
        grid->GetCellNeighbors(i, face->GetPointIds(), neighbors);
        if (neighbors->GetNumberOfIds()) {
          auto other = neighbors->GetId(0);
          if (other < i || regions[i] == regions[other])
            continue;
        }
      }
      // Faces are triangles or quadrilaterals, with corners listed first.
      // Midside nodes may deviate from CAD and cannot identify the parent.
      const int count = face->GetNumberOfEdges();
      int match = 0;
      for (const auto &item : surfaces) {
        bool fits = true;
        for (int k = 0; k < count; ++k)
          if (!item.second.contains(point(face->GetPointId(k)), tol)) {
            fits = false;
            break;
          }
        if (!fits)
          continue;
        if (match)
          throw std::runtime_error("Ambiguous parent face");
        match = item.first;
      }
      if (!match)
        throw std::runtime_error("No parent face");
      for (int k = 0; k < count; ++k) {
        auto line = face->GetEdge(k);
        auto &edge =
            edges[std::minmax(line->GetPointId(0), line->GetPointId(1))];
        const auto mid =
            line->GetNumberOfPoints() == 3 ? line->GetPointId(2) : -1;
        if (edge.count && edge.mid != mid)
          throw std::runtime_error("Inconsistent midside nodes");
        edge.mid = mid;
        ++edge.count;
        edge.faces.insert(match);
      }
    }
  }
  std::map<Edge, double> ratios;
  for (const auto &[key, edge] : edges) {
    const Point a = point(key.first), b = point(key.second);
    const int first = *edge.faces.begin();
    const Parent *parent = nullptr;
    if (edge.count == 1 || edge.faces.size() > 1) {
      for (int id : boundaries.at(first)) {
        const auto &curve = curves.at(id);
        if (!curve.contains(a, tol) || !curve.contains(b, tol))
          continue;
        bool shared = true;
        for (int face : edge.faces)
          if (!boundaries.at(face).count(id))
            shared = false;
        if (!shared)
          continue;
        if (parent)
          throw std::runtime_error("Ambiguous parent curve");
        parent = &curve;
      }
      if (!parent)
        throw std::runtime_error("No parent curve");
    } else
      parent = &surfaces.at(first);
    Point mid{};
    if (edge.mid >= 0)
      mid = point(edge.mid);
    ratios.emplace(key, parent->factor(a, b, edge.mid >= 0 ? &mid : nullptr));
  }
  // Include every element incident to a boundary edge, even if the element
  // has no complete external face. Interior cells are absent from the mean.
  std::vector<double> result(grid->GetNumberOfCells(),
                             std::numeric_limits<double>::quiet_NaN());
  for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
    auto cell = grid->GetCell(i);
    for (int j = 0; j < cell->GetNumberOfEdges(); ++j) {
      auto line = cell->GetEdge(j);
      auto it =
          ratios.find(std::minmax(line->GetPointId(0), line->GetPointId(1)));
      if (it != ratios.end())
        result[i] = std::fmax(result[i], it->second);
    }
  }
  return result;
}
} // namespace deviation
} // namespace gmp::mesh_ui
