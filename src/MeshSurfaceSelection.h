#pragma once

#include <QHash>
#include <QList>
#include <QSet>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>
#include <vtkActor.h>
#include <vtkCell.h>
#include <vtkCellData.h>
#include <vtkDataArray.h>
#include <vtkDataSetMapper.h>
#include <vtkDataSetSurfaceFilter.h>
#include <vtkIdList.h>
#include <vtkMath.h>
#include <vtkNew.h>
#include <vtkProperty.h>
#include <vtkStaticCellLocator.h>
#include <vtkUnstructuredGrid.h>

namespace gmp {
// Keep the original element faces and edges, including midside nodes. A
// triangulated display skin would introduce diagonals and lose parent IDs.
class MeshSurfaceSelection {
  friend class MeshFeaturePicker;
  using Id = vtkIdType;
  using Nodes = QList<Id>;
  struct Face {
    Id cell;
    int local;
    Nodes nodes;
    QList<int> edges;
  };
  struct Edge {
    Nodes nodes;
    QList<int> faces;
    double fold = -1;
  };
  QList<Face> faces;
  QList<Edge> edges;
  QHash<Id, QList<int>> atNode, atCell, nodeFaces;
  struct Direction {
    double v[3]{};
    double angle(const Direction &other) const {
      if (!(vtkMath::Norm(v) > 0 && vtkMath::Norm(other.v) > 0))
        return -1;
      return vtkMath::DegreesFromRadians(
          vtkMath::AngleBetweenVectors(v, other.v));
    }
  };
  static Nodes ids(vtkCell *cell) {
    Nodes result;
    for (int i = 0; i < cell->GetNumberOfPoints(); ++i)
      result << cell->GetPointId(i);
    return result;
  }
  static Nodes sorted(Nodes nodes) {
    std::sort(nodes.begin(), nodes.end());
    return nodes;
  }
  // Use the same endpoint order for both faces even if their local edge
  // orientations are reversed.
  static Direction normal(vtkCell *face, const Nodes &nodes, double t) {
    auto coords = face->GetParametricCoords();
    if (!coords)
      return {};
    double mid[3]{};
    for (int k = 0; k < 2; ++k) {
      const auto i = face->GetPointIds()->IsId(nodes[k]);
      if (i < 0)
        return {};
      for (int j = 0; j < 3; ++j)
        mid[j] += coords[3 * i + j] * (k ? t : 1 - t);
    }
    return normalAt(face, mid);
  }
  static Direction normalAt(vtkCell *face, const double *mid) {
    const int n = int(face->GetNumberOfPoints());
    // The supported surface cells have at most nine nodes. Avoid a heap
    // allocation for every normal on a high-order mesh.
    double deriv[18]{};
    if (n > 9)
      return {};
    face->InterpolateDerivs(mid, deriv);
    double u[3]{}, v[3]{}, p[3], origin[3];
    face->GetPoints()->GetPoint(0, origin);
    for (int i = 0; i < n; ++i) {
      face->GetPoints()->GetPoint(i, p);
      for (int j = 0; j < 3; ++j) {
        u[j] += deriv[i] * (p[j] - origin[j]);
        v[j] += deriv[i + n] * (p[j] - origin[j]);
      }
    }
    Direction result;
    vtkMath::Cross(u, v, result.v);
    return result;
  }
  static vtkCell *part(vtkUnstructuredGrid *mesh, const Face &f) {
    auto cell = mesh->GetCell(f.cell);
    return f.local < 0 ? cell : cell->GetFace(f.local);
  }
  // Along a linear/quadratic triangle or quadrilateral edge the unnormalized
  // normal is cubic at most (a linear tangent crossed with a quadratic one).
  // Interpolate in the Bernstein basis so subdivision bounds the entire turn.
  using Normals = std::array<Direction, 4>;
  static Normals normals(vtkCell *face, const Nodes &nodes) {
    Normals n;
    for (int i = 0; i <= 3; ++i)
      n[i] = normal(face, nodes, i / 3.);
    for (int j = 0; j < 3; ++j) {
      const double a = n[0].v[j], b = n[1].v[j], c = n[2].v[j], d = n[3].v[j];
      n[1].v[j] = (-5 * a + 18 * b - 9 * c + 2 * d) / 6;
      n[2].v[j] = (2 * a - 9 * b + 18 * c - 5 * d) / 6;
    }
    return n;
  }
  struct Turn {
    Direction cross;
    double dot = 0;
    double angle() const {
      const double norm = vtkMath::Norm(cross.v);
      if (!std::isfinite(norm) || !std::isfinite(dot) || (!norm && !dot))
        return -1;
      return vtkMath::DegreesFromRadians(std::atan2(norm, dot));
    }
  };
  using Turns = std::array<Turn, 7>;
  static constexpr double eps = 1.e-7;
  static double peak(Turns t, double best, int depth = 0) {
    const double left = t.front().angle(), right = t.back().angle();
    if (left < 0 || right < 0)
      return -1;
    best = std::max({best, left, right});
    // Thresholds stop at 90 degrees. For positive dot products the ratio
    // |cross| / dot cannot exceed the largest control ratio (convexity).
    if (best > 90 + eps)
      return best;
    double bound = 0;
    double minDot = 0;
    for (const auto &v : t) {
      minDot = std::min(minDot, v.dot);
      bound = std::max(bound, v.angle());
    }
    // For a negative dot, bound |cross| from below instead. This also
    // terminates on constant right angles with roundoff on either side.
    if (minDot < 0) {
      Direction axis = t.front().cross;
      double lower = vtkMath::Normalize(axis.v);
      for (const auto &v : t)
        lower = std::min(lower, vtkMath::Dot(axis.v, v.cross.v));
      bound = lower <= 0
                  ? 180
                  : vtkMath::DegreesFromRadians(std::atan2(lower, minDot));
    }
    if (bound <= best + eps * .1 || (best >= 90 - eps && bound <= 90 + eps) ||
        depth == 24)
      return best;
    Turns second;
    second[6] = t[6];
    for (int i = 1; i <= 6; ++i) {
      for (int k = 6; k >= i; --k) {
        t[k].dot = .5 * (t[k].dot + t[k - 1].dot);
        for (int j = 0; j < 3; ++j)
          t[k].cross.v[j] = .5 * (t[k].cross.v[j] + t[k - 1].cross.v[j]);
      }
      second[6 - i] = t[6];
    }
    best = peak(t, best, depth + 1);
    return best < 0 ? -1 : peak(second, best, depth + 1);
  }
  double edgeFold(vtkUnstructuredGrid *mesh, const Edge &e) const {
    if (e.faces.size() != 2)
      return -1;
    if (faces[e.faces[0]].nodes.size() == 3 &&
        faces[e.faces[1]].nodes.size() == 3) {
      const auto n = normal(part(mesh, faces[e.faces[0]]), e.nodes, .5);
      return n.angle(normal(part(mesh, faces[e.faces[1]]), e.nodes, .5));
    }
    // GetCell can recycle storage. Finish each side before fetching the next.
    const auto a = normals(part(mesh, faces[e.faces[0]]), e.nodes);
    const auto b = normals(part(mesh, faces[e.faces[1]]), e.nodes);
    // Product of two cubic Bernstein polynomials has degree six.
    constexpr int cubic[] = {1, 3, 3, 1}, sextic[] = {1, 6, 15, 20, 15, 6, 1};
    Turns t{};
    for (int i = 0; i <= 3; ++i)
      for (int j = 0; j <= 3; ++j) {
        const double w = double(cubic[i] * cubic[j]) / sextic[i + j];
        auto &v = t[i + j];
        v.dot += w * vtkMath::Dot(a[i].v, b[j].v);
        double cross[3];
        vtkMath::Cross(a[i].v, b[j].v, cross);
        for (int k = 0; k < 3; ++k)
          v.cross.v[k] += w * cross[k];
      }
    return peak(t, 0);
  }
  Direction outgoing(vtkUnstructuredGrid *mesh, int index, Id vertex) const {
    const auto &p = edges[index].nodes;
    double a[3], b[3], m[3];
    mesh->GetPoint(vertex, a);
    mesh->GetPoint(p[0] == vertex ? p[1] : p[0], b);
    Direction d;
    vtkMath::Subtract(b, a, d.v);
    if (p.size() == 3) {
      mesh->GetPoint(p[2], m);
      for (int i = 0; i < 3; ++i)
        d.v[i] = 4 * (m[i] - a[i]) - d.v[i];
    }
    return d;
  }
  // Parabolic arc in the form p(t) = origin + chord*t + bend*t*(1-t).
  struct Arc {
    Direction origin, chord, bend;
    Arc(vtkUnstructuredGrid *mesh, const Nodes &n) {
      mesh->GetPoint(n[0], origin.v);
      double end[3];
      mesh->GetPoint(n[1], end);
      vtkMath::Subtract(end, origin.v, chord.v);
      if (n.size() == 3) {
        double m[3];
        mesh->GetPoint(n[2], m);
        for (int j = 0; j < 3; ++j)
          bend.v[j] = 4 * (m[j] - origin.v[j]) - 2 * chord.v[j];
      }
    }
    Direction point(double t) const {
      Direction p;
      for (int j = 0; j < 3; ++j)
        p.v[j] = origin.v[j] + t * (chord.v[j] + (1 - t) * bend.v[j]);
      return p;
    }
    // Project onto a direction perpendicular to bend, so the parameter
    // varies linearly even on a reversed or differently partitioned arc.
    bool overlaps(const Arc &other, double hit, double tol) const {
      Direction axis = chord;
      double bendLength = vtkMath::Norm(bend.v);
      if (bendLength > tol) {
        const double ratio =
            vtkMath::Dot(chord.v, bend.v) / (bendLength * bendLength);
        for (int j = 0; j < 3; ++j)
          axis.v[j] -= ratio * bend.v[j];
      }
      const bool straight = bendLength <= tol || vtkMath::Norm(axis.v) <= tol;
      if (straight)
        axis = chord;
      const auto length = vtkMath::Normalize(axis.v);
      if (length <= tol)
        return false;
      auto project = [&](const Direction &p) {
        double d[3];
        vtkMath::Subtract(p.v, origin.v, d);
        return vtkMath::Dot(d, axis.v) / length;
      };
      const double a = project(other.origin), b = project(other.point(1));
      const double low = std::max(0., std::min(a, b)),
                   high = std::min(1., std::max(a, b));
      const double t = straight ? project(point(hit)) : hit;
      if (high - low <= tol / length || t < low - tol / length ||
          t > high + tol / length)
        return false;
      // Three matching positions prove equality of quadratic polynomials
      // under affine reparameterization. For a line only collinearity matters.
      for (double u : {0., .5, 1.}) {
        auto p = other.point(u);
        auto expected = point(a + (b - a) * u);
        if (straight) {
          const double s = project(p);
          for (int j = 0; j < 3; ++j)
            expected.v[j] = origin.v[j] + s * chord.v[j];
        }
        if (vtkMath::Distance2BetweenPoints(p.v, expected.v) > tol * tol)
          return false;
      }
      return true;
    }
  };
  // Use the convex hull of the Bezier controls for broad-phase bounds.
  // Nodal bounds alone can miss a curved edge between its three nodes.
  mutable vtkSmartPointer<vtkStaticCellLocator> locator;
  vtkStaticCellLocator *edgeLocator(vtkUnstructuredGrid *mesh) const {
    if (!locator) {
      vtkNew<vtkUnstructuredGrid> hulls;
      vtkNew<vtkPoints> points;
      points->SetDataTypeToDouble();
      hulls->SetPoints(points);
      hulls->Allocate(edges.size());
      for (const auto &e : edges) {
        Arc arc(mesh, e.nodes);
        auto control = arc.point(.5);
        for (int j = 0; j < 3; ++j)
          control.v[j] += .25 * arc.bend.v[j];
        Id path[] = {points->InsertNextPoint(arc.origin.v),
                     points->InsertNextPoint(control.v),
                     points->InsertNextPoint(arc.point(1).v)};
        hulls->InsertNextCell(VTK_POLY_LINE, 3, path);
      }
      locator = vtkSmartPointer<vtkStaticCellLocator>::New();
      locator->SetDataSet(hulls);
      locator->BuildLocator();
    }
    return locator;
  }
  bool coincident(vtkUnstructuredGrid *mesh, int index, double t) const {
    if (index < 0)
      return false;
    const Arc source(mesh, edges[index].nodes);
    const double tol = vtkMath::Norm(source.chord.v) * 1.e-9;
    const auto p = source.point(t);
    double bounds[6];
    for (int j = 0; j < 3; ++j) {
      bounds[2 * j] = p.v[j] - tol;
      bounds[2 * j + 1] = p.v[j] + tol;
    }
    vtkNew<vtkIdList> candidates;
    edgeLocator(mesh)->FindCellsWithinBounds(bounds, candidates);
    for (Id i = 0; i < candidates->GetNumberOfIds(); ++i) {
      auto k = candidates->GetId(i);
      if (k != index && source.overlaps(Arc(mesh, edges[k].nodes), t, tol))
        return true;
    }
    return false;
  }
  int surfaceLevel = 1;
  // A quadratic arc deviates from its chord by |bend|/4 at t=1/2.
  // Each bisection quarters this deviation. Use exactly the same samples
  // for rendering, preselection and depth comparisons.
  static int segments(const Arc &arc, const Nodes &nodes) {
    if (nodes.size() != 3)
      return 1;
    const auto length = vtkMath::Norm(arc.chord.v);
    const auto bend = vtkMath::Norm(arc.bend.v);
    int count = 2;
    while (count < 64 && bend * 512 > count * count * length)
      count *= 2;
    return count;
  }

public:
  struct Selection {
    QSet<Id> nodes, cells;
    bool nonManifold = false;
    bool overlapping = false;
  };
  explicit MeshSurfaceSelection(vtkUnstructuredGrid *mesh,
                                const QList<int> &regions = {}) {
    auto physical = mesh->GetCellData()->GetArray("phys_id");
    auto eligible = [&](Id id) {
      return regions.empty() ||
             (physical && regions.contains(int(physical->GetTuple1(id))));
    };
    int dim = 0;
    for (Id i = 0; i < mesh->GetNumberOfCells() && dim < 3; ++i)
      dim = std::max(dim, mesh->GetCell(i)->GetCellDimension());
    if (dim < 2)
      return;
    // Cancel internal faces even across blocks. Coincident but disconnected
    // instances have different point IDs and are never joined by distance.
    QHash<Nodes, QPair<Id, int>> skin;
    for (Id i = 0; i < mesh->GetNumberOfCells(); ++i) {
      auto c = mesh->GetCell(i);
      if (c->GetCellDimension() != dim)
        continue;
      if (dim == 2) {
        if (eligible(i))
          faces.append(Face{i, -1, ids(c), {}});
        continue;
      }
      for (int j = 0; j < c->GetNumberOfFaces(); ++j) {
        auto key = sorted(ids(c->GetFace(j)));
        auto it = skin.find(key);
        if (it == skin.end())
          skin.insert(key, {i, j});
        else
          it->first = -1;
      }
    }
    // Restrict the graph before walking it, but only after cancelling
    // shared faces. Cutting the volume first would expose internal faces.
    for (auto it = skin.cbegin(); it != skin.cend(); ++it)
      if (it->first >= 0 && eligible(it->first))
        faces.append(Face{it->first, it->second, it.key(), {}});
    skin.clear();
    QHash<Nodes, int> pairs;
    for (int i = 0; i < faces.size(); ++i) {
      auto &f = faces[i];
      atCell[f.cell] << i;
      for (auto n : f.nodes)
        nodeFaces[n] << i;
      auto face = part(mesh, f);
      for (int j = 0; j < face->GetNumberOfEdges(); ++j) {
        auto nodes = ids(face->GetEdge(j));
        if (nodes.size() < 2) {
          f.edges << -1;
          continue;
        }
        auto key = sorted(nodes);
        auto k = pairs.value(key, -1);
        if (k < 0) {
          k = int(edges.size());
          pairs.insert(key, k);
          edges.append(Edge{nodes, {}, -1});
          for (auto id : nodes)
            atNode[id] << k;
        }
        edges[k].faces << i;
        f.edges << k;
      }
    }
    for (auto &e : edges) {
      e.fold = edgeFold(mesh, e);
      if (e.nodes.size() == 3) {
        const int count = segments(Arc(mesh, e.nodes), e.nodes);
        while ((1 << surfaceLevel) < count)
          ++surfaceLevel;
      }
    }
    // Bound recursive face tessellation. This is display-only and must
    // never change the grid used for node IDs or element quality.
    while (surfaceLevel > 1 &&
           double(mesh->GetNumberOfCells()) * 12 * (1 << (2 * surfaceLevel)) >
               1500000)
      --surfaceLevel;
  }
  bool curvedDisplay() const { return surfaceLevel > 1; }
  void mapSkin(vtkUnstructuredGrid *mesh, vtkDataSetMapper *mapper) const {
    if (!curvedDisplay()) {
      mapper->SetInputData(mesh);
      return;
    }
    vtkNew<vtkDataSetSurfaceFilter> skin;
    skin->SetInputData(mesh);
    skin->SetNonlinearSubdivisionLevel(surfaceLevel);
    mapper->SetInputConnection(skin->GetOutputPort());
  }
  // Keep interpolated samples in a private display grid. Only endpoints
  // and the original midside node are ever exposed to the load editor.
  void drawEdges(vtkUnstructuredGrid *mesh, vtkActor *actor) const {
    vtkNew<vtkUnstructuredGrid> lines;
    vtkNew<vtkPoints> samples;
    lines->SetPoints(mesh->GetPoints());
    lines->Allocate(edges.size());
    for (const auto &edge : edges) {
      const auto &n = edge.nodes;
      if (n.size() != 3) {
        lines->InsertNextCell(VTK_LINE, 2, n.constData());
        continue;
      }
      Arc arc(mesh, n);
      const int count = segments(arc, n);
      if (count > 2 && lines->GetPoints() != samples.GetPointer()) {
        samples->SetDataTypeToDouble();
        samples->DeepCopy(mesh->GetPoints());
        lines->SetPoints(samples);
      }
      Id path[65];
      path[0] = n[0];
      path[count] = n[1];
      path[count / 2] = n[2];
      for (int j = 1; j < count; ++j)
        if (j != count / 2)
          path[j] = samples->InsertNextPoint(arc.point(double(j) / count).v);
      lines->InsertNextCell(VTK_POLY_LINE, count + 1, path);
    }
    vtkNew<vtkDataSetMapper> mapper;
    mapper->SetInputData(lines);
    mapper->ScalarVisibilityOff();
    mapper->SetResolveCoincidentTopologyToPolygonOffset();
    mapper->SetRelativeCoincidentTopologyLineOffsetParameters(-2, -3);
    actor->SetMapper(mapper);
    actor->PickableOff();
    actor->GetProperty()->SetColor(.10, .22, .35);
    actor->GetProperty()->SetLineWidth(1.5);
  }
  Selection fromFace(vtkUnstructuredGrid *mesh, Id id, const double *hit,
                     double degrees) const {
    int start = -1;
    double best = std::numeric_limits<double>::infinity();
    for (int f : atCell.value(id)) {
      auto face = part(mesh, faces[f]);
      std::vector<double> weights(face->GetNumberOfPoints());
      double p[3], uv[3], d = 0;
      int sub = 0;
      if (face->EvaluatePosition(hit, p, sub, uv, d, weights.data()) >= 0 &&
          d < best) {
        best = d;
        start = f;
      }
    }
    return expand(mesh, start, false, degrees, true);
  }
  Selection fromNode(vtkUnstructuredGrid *mesh, Id id, bool feature,
                     double degrees, const double *view,
                     bool confirmed = false) const {
    int start = -1;
    if (feature) {
      // A corner shared by different ridges does not specify a direction.
      // Ask for a segment instead of silently picking an arbitrary branch.
      for (int k : atNode.value(id))
        if (edges[k].faces.size() > 2)
          return {{}, {}, true};
      for (int k : atNode.value(id))
        if (edges[k].fold > degrees + eps) {
          if (start >= 0) {
            const double turn =
                180 - outgoing(mesh, start, id).angle(outgoing(mesh, k, id));
            if (turn > degrees + eps)
              return {};
          }
          if (!confirmed) {
            const auto &n = edges[k].nodes;
            if (coincident(mesh, k, id == n[0] ? 0. : id == n[1] ? 1. : .5))
              return {{}, {}, false, true};
          }
          start = k;
        }
    } else {
      if (!nodeFaces.contains(id))
        return {};
      if (degrees == 0)
        return {{id}, {}};
      double best = -std::numeric_limits<double>::infinity();
      for (int f : nodeFaces.value(id)) {
        auto face = part(mesh, faces[f]);
        const auto uv = face->GetParametricCoords();
        const auto local = face->GetPointIds()->IsId(id);
        if (!uv || local < 0)
          continue;
        auto n = normalAt(face, uv + local * 3);
        if (!vtkMath::Normalize(n.v))
          continue;
        const double score = -vtkMath::Dot(n.v, view);
        if (score > best) {
          start = f;
          best = score;
        }
      }
    }
    return expand(mesh, start, feature, degrees);
  }

private:
  Selection expand(vtkUnstructuredGrid *mesh, int start, bool feature,
                   double degrees, bool includeCells = false) const {
    Selection result;
    if (feature && start >= 0 && edges[start].faces.size() > 2)
      return {{}, {}, true};
    if (start < 0 || (feature && edges[start].fold <= degrees + eps))
      return result;
    QSet<int> seen{start};
    QList<int> pending{start};
    auto add = [&](int n) {
      if (!seen.contains(n)) {
        seen.insert(n);
        pending << n;
      }
    };
    while (!pending.empty()) {
      int i = pending.takeLast();
      if (feature) {
        const auto &e = edges[i];
        for (auto n : e.nodes)
          result.nodes.insert(n);
        if (includeCells) {
          // A volume fan can also have interior elements touching the
          // ridge. Include those sharing every edge node, not just its ends.
          const auto owner = faces[e.faces.first()].cell;
          result.cells.insert(owner);
          vtkNew<vtkIdList> edge, neighbors;
          for (auto n : e.nodes)
            edge->InsertNextId(n);
          mesh->GetCellNeighbors(owner, edge, neighbors);
          for (Id j = 0; j < neighbors->GetNumberOfIds(); ++j)
            result.cells.insert(neighbors->GetId(j));
        }
        for (int end = 0; end < 2; ++end) {
          Id v = e.nodes[end];
          int next = -1;
          for (int k : atNode.value(v)) {
            if (edges[k].faces.size() > 2) {
              next = -1;
              break;
            }
            if (k == i || edges[k].fold <= degrees + eps)
              continue;
            if (next >= 0 ||
                180 - outgoing(mesh, i, v).angle(outgoing(mesh, k, v)) >
                    degrees + eps) {
              next = -1;
              break;
            }
            next = k;
          }
          if (next >= 0)
            add(next);
        }
      } else {
        const auto &f = faces[i];
        if (includeCells)
          result.cells.insert(f.cell);
        for (auto n : f.nodes)
          result.nodes.insert(n);
        for (int k : f.edges) {
          if (k < 0)
            continue;
          const auto &e = edges[k];
          if (e.fold >= 0 && e.fold < degrees - eps)
            for (int neighbor : e.faces)
              add(neighbor);
        }
      }
    }
    return result;
  }
};
} // namespace gmp
