#pragma once
#include "ShellConnectivity.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <algorithm>
#include <array>
#include <cmath>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>
#include <stdexcept>
#include <vtkCellData.h>
#include <vtkGenericCell.h>
#include <vtkIdList.h>
#include <vtkUnstructuredGrid.h>

namespace gmp {
// Imported shell labels are sparse. Keep them independent of VTK's cell
// ordering and of any point elements used to encode node sets.
struct OrphanShell {
  struct Face {
    QList<vtkIdType> nodes;
    int cellType = VTK_EMPTY_CELL;
    gp_Vec normal;
    // Sample each element in its own reference space. Geometrically
    // coincident but disconnected midside nodes must never be welded.
    template <class Emit>
    void tessellate(vtkPoints *src, vtkGenericCell *cell, vtkPoints *out,
                    Emit triangle) const {
      cell->SetCellType(cellType);
      const bool tri = shell_connectivity::corners(nodes.size()) == 3;
      constexpr int steps = 8;
      vtkIdType ids[steps + 1][steps + 1];
      double xyz[9][3];
      for (int i = 0; i < nodes.size(); ++i)
        src->GetPoint(nodes[i], xyz[i]);
      for (int j = 0; j <= steps; ++j) {
        for (int i = 0; i <= (tri ? steps - j : steps); ++i) {
          const double uv[3] = {double(i) / steps, double(j) / steps, 0.};
          double w[9] = {}, point[3] = {};
          cell->InterpolateFunctions(uv, w);
          for (int k = 0; k < nodes.size(); ++k)
            for (int d = 0; d < 3; ++d)
              point[d] += xyz[k][d] * w[k];
          ids[j][i] = out->InsertNextPoint(point);
        }
      }
      for (int j = 0; j < steps; ++j) {
        for (int i = 0; i < (tri ? steps - j : steps); ++i) {
          triangle(ids[j][i], ids[j][i + 1], ids[j + 1][i]);
          if (!tri || i + j + 1 < steps)
            triangle(ids[j][i + 1], ids[j + 1][i + 1], ids[j + 1][i]);
        }
      }
    }
    // Interpolate the perimeter only. A face node is never a boundary node.
    template <class Append> void outline(vtkPoints *pts, Append append) const {
      const int n = shell_connectivity::corners(nodes.size());
      auto point = [&](int k) {
        double q[3];
        pts->GetPoint(nodes.at(k), q);
        return gp_XYZ(q[0], q[1], q[2]);
      };
      for (int i = 0; i < n; ++i) {
        auto a = point(i);
        append(gp_Pnt(a));
        if (nodes.size() == n)
          continue;
        auto m = point(n + i), b = point((i + 1) % n);
        for (int j = 1; j < 8; ++j) {
          const double t = j / 8.;
          append(gp_Pnt(a * ((1 - t) * (1 - 2 * t)) + m * (4 * t * (1 - t)) +
                        b * (t * (2 * t - 1))));
        }
      }
    }
  };
  QMap<int, Face> faces;
  // Store the unsigned dihedral at the shared edge, independent of winding.
  struct Neighbor {
    int label;
    double cosine;
  };
  QMap<int, QList<Neighbor>> neighbors;
  bool curved = false;
  QList<vtkIdType> solidCells;
  QString surfaceLabel;
  QMap<QString, QSet<int>> sets;
  QString digest;
  static void check(bool ok, const char *message) {
    if (!ok)
      throw std::runtime_error(message);
  }
  static QString hash(const QByteArray &bytes) {
    return QString::fromLatin1(
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
  }
  static gp_Vec surfaceNormal(vtkUnstructuredGrid *grid, vtkGenericCell *cell,
                              const double *uv) {
    const auto n = cell->GetNumberOfPoints();
    check(cell->GetCellDimension() == 2 && n >= 3 && n <= 9,
          "不支持的壳面插值类型");

    double d[18] = {};
    cell->InterpolateDerivs(uv, d);
    gp_Vec u(0, 0, 0), v(0, 0, 0);
    double origin[3];
    grid->GetPoint(cell->GetPointId(0), origin);
    for (int j = 1; j < n; ++j) {
      double p[3];
      grid->GetPoint(cell->GetPointId(j), p);
      gp_Vec q(p[0] - origin[0], p[1] - origin[1], p[2] - origin[2]);
      u += q * d[j];
      v += q * d[n + j];
    }
    auto normal = u.Crossed(v);
    check(normal.Magnitude() > 1e-12 * u.Magnitude() * v.Magnitude(),
          "单元中心或边中点退化，请先修复网格");
    return normal.Normalized();
  }
  void load(vtkUnstructuredGrid *grid, const QVariantMap &mesh) {
    const auto types =
        QJsonDocument::fromJson(mesh["inp_shell_types"].toByteArray()).object();
    digest = mesh["inp_mesh_hash"].toString();
    QFile file(mesh["path"].toString());
    check(file.open(QIODevice::ReadOnly) && hash(file.readAll()) == digest,
          "网格文件已改变，请重新导入");
    auto tags = grid->GetCellData()->GetArray("elem_tag");
    check(tags && !types.isEmpty(), "未找到孤立壳单元编号");
    struct Side {
      int label;
      gp_Vec normal;
    };
    QMap<std::array<vtkIdType, 3>, QList<Side>> edges;
    bool shells = false, membranes = false;
    vtkNew<vtkGenericCell> cell;
    for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
      const int label = int(tags->GetTuple1(i));
      const auto type = types.value(QString::number(label)).toString();
      if (type.isEmpty()) {
        if (grid->GetCell(i)->GetCellDimension() == 3)
          solidCells << i;
        continue;
      }
      grid->GetCell(i, cell);
      auto ids = cell->GetPointIds();
      int n = int(ids->GetNumberOfIds());
      check(!faces.contains(label) && n == shell_connectivity::arity(type) &&
                cell->GetCellDimension() == 2,
            "壳或膜单元类型已改变");
      if (type.startsWith("M3D"))
        membranes = true;
      else
        shells = true;
      auto &face = faces[label];
      face.cellType = cell->GetCellType();
      const int corners = shell_connectivity::corners(n);
      curved |= n > corners;
      for (int k = 0; k < n; ++k)
        face.nodes << ids->GetId(k);
      // Reference alignment uses the face center. Angle propagation uses
      // the tangents at the common edge midpoint, even for a bowed element.
      auto normalAt = [&](const double *uv) {
        return surfaceNormal(grid, cell, uv);
      };
      double center[3];
      cell->GetParametricCenter(center);
      face.normal = normalAt(center);
      const auto params = cell->GetParametricCoords();
      check(params, "缺少壳单元参考坐标");
      for (int k = 0; k < corners; ++k) {
        int next = (k + 1) % corners;
        const auto a = face.nodes[k], b = face.nodes[next];
        const vtkIdType mid = n > corners ? face.nodes[corners + k] : -1;
        double uv[3];
        for (int j = 0; j < 3; ++j)
          uv[j] = (params[3 * k + j] + params[3 * next + j]) * .5;
        edges[{std::min(a, b), std::max(a, b), mid}]
            << Side{label, normalAt(uv)};
      }
    }
    surfaceLabel = shells ? (membranes ? "壳与膜单元" : "壳单元") : "膜单元";
    for (const auto &edge : std::as_const(edges)) {
      if (edge.size() != 2)
        continue;
      const double dot = std::abs(edge[0].normal.Dot(edge[1].normal));
      neighbors[edge[0].label] << Neighbor{edge[1].label, dot};
      neighbors[edge[1].label] << Neighbor{edge[0].label, dot};
    }
    check(faces.size() == types.size(), "视口与网格中的壳单元编号不一致");
    QSet<int> solids;
    for (auto index : std::as_const(solidCells))
      solids.insert(int(tags->GetTuple1(index)));
    auto groups =
        QJsonDocument::fromJson(mesh["inp_sets"].toByteArray()).object();
    for (auto it = groups.begin(); it != groups.end(); ++it) {
      if (!it.key().startsWith("E:"))
        continue;
      for (const auto &entry : it.value().toArray()) {
        if (solids.contains(entry.toInt()))
          continue;
        check(faces.contains(entry.toInt()), "壳单元集已失效");
        sets[it.key().mid(2)].insert(entry.toInt());
      }
    }
  }
  QSet<int> connected(int seed, double degrees) const {
    QSet<int> result{seed};
    QList<int> todo{seed};
    const double limit = std::cos(degrees * std::acos(-1.) / 180.);
    while (!todo.empty()) {
      const auto adj = neighbors.value(todo.takeLast());
      for (const auto &neighbor : adj) {
        if (result.contains(neighbor.label))
          continue;
        if (neighbor.cosine > limit + 1e-12) {
          todo << neighbor.label;
          result.insert(neighbor.label);
        }
      }
    }
    return result;
  }
  // Change only the winding of the requested shell or membrane elements.
  // Preserve every other line, physical tag, point set and original INP
  // attachment.
  QByteArray flipped(const QString &source, QSet<int> pending) const {
    QFile input(source);
    check(input.open(QIODevice::ReadOnly), "无法打开壳网格");
    auto bytes = input.readAll();
    check(hash(bytes) == digest, "壳网格已改变，请重新导入");
    auto lines = bytes.split('\n');
    bool inside = false;
    for (auto &line : lines) {
      if (line.trimmed() == "$EndElements")
        break;
      if (!inside) {
        inside = line.trimmed() == "$Elements";
        continue;
      }
      auto fields = line.simplified().split(' ');
      if (fields.size() < 3)
        continue;
      int label = fields.first().toInt();
      if (!pending.remove(label))
        continue;
      const int n = int(faces.value(label).nodes.size());
      const int offset = 3 + fields[2].toInt();
      check(shell_connectivity::mshType(n) == fields[1].toInt() &&
                offset >= 3 && fields.size() == offset + n,
            "壳单元连接关系已改变");
      shell_connectivity::reverseWinding(fields.begin() + offset, n);
      line = fields.join(' ');
    }
    check(pending.isEmpty(), "网格中缺少所选壳单元");
    return lines.join('\n');
  }
};
} // namespace gmp
