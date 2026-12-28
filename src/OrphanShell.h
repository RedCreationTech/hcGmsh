#pragma once
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>
#include <stdexcept>
#include <vtkCellData.h>
#include <vtkIdList.h>
#include <vtkUnstructuredGrid.h>

namespace gmp {
// Imported shell labels are sparse. Keep them independent of VTK's cell
// ordering and of any point elements used to encode node sets.
struct OrphanShell {
  struct Face {
    QList<vtkIdType> nodes;
    gp_Vec normal;
  };
  QMap<int, Face> faces;
  QMap<QPair<vtkIdType, vtkIdType>, QList<int>> edges;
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
  void load(vtkUnstructuredGrid *grid, const QVariantMap &mesh) {
    const auto types =
        QJsonDocument::fromJson(mesh["inp_shell_types"].toByteArray()).object();
    digest = mesh["inp_mesh_hash"].toString();
    QFile file(mesh["path"].toString());
    check(file.open(QIODevice::ReadOnly) && hash(file.readAll()) == digest,
          "网格文件已改变，请重新导入");
    auto tags = grid->GetCellData()->GetArray("elem_tag");
    check(tags && !types.isEmpty(), "未找到孤立壳单元编号");
    vtkNew<vtkIdList> ids;
    for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
      const int label = int(tags->GetTuple1(i));
      const auto type = types.value(QString::number(label)).toString();
      if (type.isEmpty())
        continue;
      grid->GetCellPoints(i, ids);
      const int n = int(ids->GetNumberOfIds());
      check(!faces.contains(label) &&
                ((type == "S3" && n == 3) ||
                 ((type == "S4" || type == "S4R") && n == 4)),
            "壳单元类型已改变");
      auto &face = faces[label];
      for (int k = 0; k < n; ++k) {
        const auto a = ids->GetId(k), b = ids->GetId((k + 1) % n);
        face.nodes << a;
        edges[{std::min(a, b), std::max(a, b)}] << label;
      }
      auto point = [&](int j) {
        double p[3];
        grid->GetPoint(face.nodes[j], p);
        return gp_Pnt(p[0], p[1], p[2]);
      };
      // Diagonals give the area-weighted normal for a warped quadrilateral.
      auto u = gp_Vec(point(0), point(n == 3 ? 1 : 2));
      auto v = gp_Vec(point(n == 3 ? 0 : 1), point(n - 1));
      auto normal = u.Crossed(v);
      check(normal.Magnitude() > 1e-12 * u.Magnitude() * v.Magnitude(),
            "退化单元没有可靠法向，请先修复网格");
      face.normal = normal.Normalized();
    }
    check(faces.size() == types.size(), "视口与网格中的壳单元编号不一致");
    auto groups =
        QJsonDocument::fromJson(mesh["inp_sets"].toByteArray()).object();
    for (auto it = groups.begin(); it != groups.end(); ++it) {
      if (!it.key().startsWith("E:"))
        continue;
      for (const auto &entry : it.value().toArray()) {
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
      const auto &face = faces.constFind(todo.takeLast()).value();
      for (int k = 0; k < face.nodes.size(); ++k) {
        const auto a = face.nodes[k],
                   b = face.nodes[(k + 1) % face.nodes.size()];
        const auto &adj =
            edges.constFind({std::min(a, b), std::max(a, b)}).value();
        for (int id : adj) {
          if (result.contains(id))
            continue;
          // Compare the planes, so a backwards element in a flat patch can
          // be selected for repair. Equality stops traversal at the crease.
          const auto dot =
              std::abs(face.normal.Dot(faces.constFind(id)->normal));
          if (dot > limit + 1e-12) {
            todo << id;
            result.insert(id);
          }
        }
      }
    }
    return result;
  }
  // Change only the winding of the requested linear elements. Preserve every
  // other line, physical tag, point set and original INP attachment.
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
      check((n == 3 || n == 4) && fields[1].toInt() == n - 1 && offset >= 3 &&
                fields.size() == offset + n,
            "壳单元连接关系已改变");
      std::reverse(fields.begin() + offset + 1, fields.end());
      line = fields.join(' ');
    }
    check(pending.isEmpty(), "网格中缺少所选壳单元");
    return lines.join('\n');
  }
};
} // namespace gmp
