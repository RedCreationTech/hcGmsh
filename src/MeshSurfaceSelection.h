#pragma once

#include <QHash>
#include <QList>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>
#include <vtkActor.h>
#include <vtkCell.h>
#include <vtkDataSetMapper.h>
#include <vtkIdList.h>
#include <vtkMath.h>
#include <vtkNew.h>
#include <vtkProperty.h>
#include <vtkUnstructuredGrid.h>

namespace gmp {
// Keep the original element faces and edges, including midside nodes. A
// triangulated display skin would introduce diagonals and lose parent IDs.
class MeshSurfaceSelection {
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
  // Evaluate the two surface tangents at the parametric midpoint of the
  // common edge. In particular, a curved quadratic face is not a flat quad.
  static Direction normal(vtkCell *face, const Nodes &nodes) {
    auto coords = face->GetParametricCoords();
    if (!coords)
      return {};
    double mid[3]{};
    for (int k = 0; k < 2; ++k) {
      const auto i = face->GetPointIds()->IsId(nodes[k]);
      if (i < 0)
        return {};
      for (int j = 0; j < 3; ++j)
        mid[j] += coords[3 * i + j] * .5;
    }
    return normalAt(face, mid);
  }
  static Direction normalAt(vtkCell *face, const double *mid) {
    const int n = int(face->GetNumberOfPoints());
    std::vector<double> deriv(2 * n);
    face->InterpolateDerivs(mid, deriv.data());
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
  static constexpr double eps = 1.e-7;

public:
  struct Selection {
    QSet<Id> nodes, cells;
  };
  explicit MeshSurfaceSelection(vtkUnstructuredGrid *mesh) {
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
    for (auto it = skin.cbegin(); it != skin.cend(); ++it)
      if (it->first >= 0)
        faces.append(Face{it->first, it->second, it.key(), {}});
    skin.clear();
    QHash<Nodes, int> pairs;
    QList<Direction> normals;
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
          normals.append(normal(face, nodes));
          for (auto id : nodes)
            atNode[id] << k;
        }
        auto &e = edges[k];
        if (!e.faces.empty())
          e.fold =
              e.faces.size() == 1 ? normals[k].angle(normal(face, nodes)) : -1;
        e.faces << i;
        f.edges << k;
      }
    }
  }
  // Renderer-generated triangles on quadratic faces have diagonals that
  // cannot be picked. Draw only the original surface edges in pick mode.
  void drawEdges(vtkUnstructuredGrid *mesh, vtkActor *actor) const {
    vtkNew<vtkUnstructuredGrid> lines;
    lines->SetPoints(mesh->GetPoints());
    lines->Allocate(edges.size());
    for (const auto &edge : edges) {
      const auto &n = edge.nodes;
      if (n.size() == 3) {
        const Id path[] = {n[0], n[2], n[1]};
        lines->InsertNextCell(VTK_POLY_LINE, 3, path);
      } else
        lines->InsertNextCell(VTK_LINE, 2, n.constData());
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
  Selection fromCell(vtkUnstructuredGrid *mesh, Id id, const double *hit,
                     bool feature, double degrees) const {
    int start = -1;
    double best = std::numeric_limits<double>::infinity();
    for (int f : atCell.value(id)) {
      auto face = part(mesh, faces[f]);
      for (int j = 0; j < (feature ? face->GetNumberOfEdges() : 1); ++j) {
        auto target = feature ? face->GetEdge(j) : face;
        std::vector<double> weights(target->GetNumberOfPoints());
        double p[3], uv[3], d = 0;
        int sub = 0;
        if (target->EvaluatePosition(hit, p, sub, uv, d, weights.data()) >= 0 &&
            d < best) {
          best = d;
          start = feature ? faces[f].edges[j] : f;
        }
      }
    }
    return expand(mesh, start, feature, degrees, true);
  }
  // A load region actor has its own cell ordering but keeps the original
  // mesh point IDs. Resolve the picked segment by connectivity, not cell ID.
  Selection fromSegment(vtkUnstructuredGrid *mesh, vtkCell *cell,
                        const double *hit, double tolerance,
                        double degrees) const {
    double best = tolerance * tolerance;
    int start = -1;
    for (int j = 0; j < cell->GetNumberOfEdges(); ++j) {
      auto edge = cell->GetEdge(j);
      double p[3], uv[3], d = 0;
      int sub = 0;
      std::vector<double> weights(edge->GetNumberOfPoints());
      if (edge->EvaluatePosition(hit, p, sub, uv, d, weights.data()) < 0 ||
          d > best)
        continue;
      best = d;
      start = -1;
      auto key = sorted(ids(edge));
      for (int k : atNode.value(edge->GetPointId(0)))
        if (sorted(edges[k].nodes) == key) {
          start = k;
          break;
        }
    }
    return expand(mesh, start, true, degrees);
  }
  Selection fromNode(vtkUnstructuredGrid *mesh, Id id, bool feature,
                     double degrees, const double *view) const {
    int start = -1;
    if (feature) {
      // A corner shared by different ridges does not specify a direction.
      // Ask for a segment instead of silently picking an arbitrary branch.
      for (int k : atNode.value(id))
        if (edges[k].fold > degrees + eps) {
          if (start >= 0) {
            const double turn =
                180 - outgoing(mesh, start, id).angle(outgoing(mesh, k, id));
            if (turn > degrees + eps)
              return {};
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
