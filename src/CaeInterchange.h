#pragma once
#include "CaeProgress.h"
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <IGESControl_Reader.hxx>
#include <IGESControl_Writer.hxx>
#include <NCollection_IndexedMap.hxx>
#include <NCollection_Sequence.hxx>
#include <QtCore>
#include <STEPControl_Reader.hxx>
#include <STEPControl_Writer.hxx>
#include <ShapeFix_Shape.hxx>
#include <TopExp.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS_Iterator.hxx>
#include <cmath>
#include <stdexcept>
#include <type_traits>
namespace gmp {
class CaeInterchange {
  static void require(bool ok, QString why) {
    if (!ok)
      throw std::runtime_error(why.toStdString());
  }
  struct Mesh {
    QMap<int, QList<double>> xyz;
    QMap<int, QList<int>> elements;
    int surfaces = 0;
    QMap<QString, QSet<int>> sets;
    QStringList losses;
    // Internal connectivity is always Abaqus order. Gmsh midside nodes
    // follow a different edge traversal for second-order solids.
    static QList<int> reorder(const QList<int> &nodes, bool fromGmsh) {
      static const QList<int> tet{0, 1, 2, 3, 4, 5, 6, 7, 9, 8};
      static const QList<int> hex{0,  1, 2,  3,  4,  5,  6,  7,  8,  11,
                                  13, 9, 16, 18, 19, 17, 10, 12, 14, 15};
      if (nodes.size() != 10 && nodes.size() != 20)
        return nodes;
      auto &order = nodes.size() == 10 ? tet : hex;
      auto result = nodes;
      for (int i = 0; i < order.size(); ++i)
        if (fromGmsh)
          result[i] = nodes[order[i]];
        else
          result[order[i]] = nodes[i];
      return result;
    }
    void validateSets() const {
      for (auto it = sets.cbegin(); it != sets.cend(); ++it) {
        require(QRegularExpression("^[NE]:[A-Z_][A-Z0-9_.-]{0,79}$")
                        .match(it.key())
                        .hasMatch() &&
                    !it->isEmpty(),
                "集合名称无效或集合为空 " + it.key());
        for (int id : *it)
          require(it.key().startsWith("N:") ? xyz.contains(id)
                                            : elements.contains(id),
                  "集合引用缺失编号 " + it.key() + " / " + QString::number(id));
      }
    }
    QByteArray metadata() const {
      QJsonObject json;
      for (auto it = sets.cbegin(); it != sets.cend(); ++it) {
        auto ids = it->values();
        std::sort(ids.begin(), ids.end());
        QJsonArray members;
        for (int id : ids)
          members.append(id);
        json[it.key()] = members;
      }
      return QJsonDocument(json).toJson(QJsonDocument::Compact);
    }
    void restore(const QByteArray &bytes) {
      if (bytes.isEmpty())
        return;
      auto doc = QJsonDocument::fromJson(bytes);
      require(doc.isObject(), "集合元数据已损坏");
      auto map = doc.object();
      for (auto it = map.begin(); it != map.end(); ++it) {
        auto &members = sets[it.key()];
        for (auto id : it.value().toArray())
          members.insert(id.toInt());
      }
      validateSets();
    }
    void parse(QString file, bool inp, CaeProgress &task) {
      QFile f(file);
      require(f.open(QIODevice::ReadOnly), "无法打开网格");
      QString block, group, elementType;
      bool generate = false;
      int partCount = 0;
      QMap<int, QString> volumes;
      QMap<int, QSet<int>> physical;
      int definitions = 0;
      int arity = 0;
      int remaining = 0;
      int line = 0;
      while (!f.atEnd() && !task.stop) {
        auto s = QString::fromUtf8(f.readLine()).trimmed().toUpper();
        if (++line % 128 == 0)
          task.percent = 5 + int(45 * f.pos() / qMax<qint64>(1, f.size()));
        QString error =
            QString("第 %1 行 · 无效编号、坐标或连接关系").arg(line);
        if (s.isEmpty() || s.startsWith("**"))
          continue;
        if (inp && s.startsWith('*')) {
          s.remove(' ');
          auto key = s.section(',', 0, 0);
          require(!s.contains("INPUT=") && !s.contains("SYSTEM="),
                  "不支持外部数据或局部坐标系");
          group.clear();
          auto option = [&](QString key) {
            for (auto item : s.split(','))
              if (item.startsWith(key + "="))
                return item.mid(key.size() + 1);
            return QString{};
          };
          if (key == "*NODE" || key == "*ELEMENT") {
            block = key == "*NODE" ? "N" : "E";
            auto label = option(block == "N" ? "NSET" : "ELSET");
            if (!label.isEmpty())
              group = block + ":" + label;
            if (block == "E") {
              elementType = option("TYPE");
              require(QStringList{"C3D4", "C3D8", "C3D10", "C3D20"}.contains(
                          elementType),
                      "不支持的体单元 " + elementType);
              arity = elementType.mid(3).toInt();
              definitions = 0;
            }
          } else if (key == "*NSET" || key == "*ELSET") {
            require(!s.contains("INSTANCE=") && !s.contains("UNSORTED") &&
                        !(key == "*NSET" && s.contains("ELSET=")),
                    "不支持实例、派生或无序集合");
            block = "S";
            group = (key == "*NSET" ? "N:" : "E:") + option(key.mid(1));
            generate = s.split(',').contains("GENERATE");
            sets[group];
          } else {
            block.clear();
            if (key == "*PART")
              require(++partCount == 1,
                      "多个部件的局部编号不能合并，请分部件导入");
            else if (key == "*HEADING") {
            } else if (!QStringList{"*ENDPART", "*MATERIAL", "*DENSITY",
                                    "*ELASTIC", "*SOLIDSECTION", "*STEP",
                                    "*STATIC", "*ENDSTEP", "*BOUNDARY",
                                    "*CLOAD", "*DLOAD", "*OUTPUT",
                                    "*NODEOUTPUT", "*ELEMENTOUTPUT", "*SURFACE",
                                    "*AMPLITUDE", "*PLASTIC"}
                            .contains(key))
              require(false,
                      "不支持 " + key +
                          "，请导出单个部件的独立网格，装配位置不会自动应用");
            if (key != "*HEADING" && !losses.contains(key))
              losses << key;
          }
          continue;
        }
        if (!inp && s.startsWith('$')) {
          require(remaining == 0, error);
          block.clear();
          if (s == "$PHYSICALNAMES")
            block = "P";
          if (s == "$MESHFORMAT")
            require(f.readLine().trimmed() == "2.2 0 8",
                    "请选择 MSH 2.2 ASCII 网格");
          if (s == "$NODES" || s == "$ELEMENTS") {
            block = s == "$NODES" ? "N" : "E";
            remaining = f.readLine().trimmed().toInt();
            require(remaining > 0, error);
          }
          continue;
        }
        if (block == "P") {
          auto m =
              QRegularExpression("^3 +([0-9]+) +\"([A-Z_][A-Z0-9_.-]{0,79})\"$")
                  .match(s);
          if (m.hasMatch())
            volumes[m.captured(1).toInt()] = m.captured(2);
          continue;
        }
        if (block.isEmpty())
          continue;
        if (!inp)
          require(--remaining >= 0, error);
        auto fields = inp ? s.split(',') : s.simplified().split(' ');
        if (block == "S") {
          if (fields.last().trimmed().isEmpty())
            fields.removeLast();
          require(!fields.empty(), error);
          if (generate) {
            require(fields.size() == 3, error);
            int a = fields[0].toInt(), b = fields[1].toInt(),
                inc = fields[2].toInt();
            require(
                a > 0 && b >= a && inc > 0 && (b - a) % inc == 0 &&
                    (b - a) / inc <
                        (group.startsWith("N:") ? xyz.size() : elements.size()),
                error);
            for (qint64 n = a; n <= b; n += inc)
              sets[group].insert(int(n));
          } else
            for (auto v : fields) {
              require(v.toInt() > 0, error);
              sets[group].insert(v.toInt());
            }
          continue;
        }
        if (inp && block == "E") {
          while (fields.last().trimmed().isEmpty() &&
                 fields.size() <= arity + 1 && !f.atEnd()) {
            fields.removeLast();
            ++line;
            auto more = QString::fromUtf8(f.readLine()).trimmed();
            require(!more.isEmpty() && !more.startsWith('*'), error);
            fields.append(more.split(','));
          }
          if (fields.last().trimmed().isEmpty())
            fields.removeLast();
        }
        auto id = fields.takeFirst().toInt();
        require(id > 0, error);
        if (!group.isEmpty())
          sets[group].insert(id);
        if (block == "N") {
          require(fields.size() == 3 && !xyz.contains(id), error);
          for (auto v : fields) {
            bool ok;
            auto n = v.toDouble(&ok);
            require(ok && std::isfinite(n), error);
            xyz[id] << n;
          }
        } else {
          if (!inp) {
            require(fields.size() >= 2, error);
            int type = fields.takeFirst().toInt();
            if (type == 1 || type == 2 || type == 3 || type == 8 || type == 9 ||
                type == 10 || type == 16 || type == 15) {
              surfaces++;
              continue;
            }
            arity = type == 4    ? 4
                    : type == 5  ? 8
                    : type == 11 ? 10
                    : type == 17 ? 20
                                 : 0;
            require(arity > 0,
                    "不支持的 MSH 单元类型 " + QString::number(type));
            bool ok;
            int tags = fields.takeFirst().toInt(&ok);
            require(ok && tags >= 0 && tags <= fields.size(), error);
            if (tags > 0)
              physical[fields[0].toInt()].insert(id);
            fields = fields.mid(tags);
          }
          require(fields.size() == arity && !elements.contains(id), error);
          QList<int> ids;
          for (auto v : fields) {
            int vertex = v.toInt();
            require(xyz.contains(vertex) && !ids.contains(vertex), error);
            ids << vertex;
          }
          elements[id] = inp ? ids : reorder(ids, true);
          ++definitions;
        }
      }
      if (task.stop)
        return;
      if (inp && !elementType.isEmpty())
        require(definitions > 0, elementType + " 未找到单元连接");
      require(remaining == 0 && !elements.empty(), "未找到完整体单元");
      for (auto it = physical.begin(); it != physical.end(); ++it)
        if (volumes.contains(it.key()))
          sets["E:" + volumes[it.key()]].unite(it.value());
      validateSets();
    }
    void write(QString path, bool inp) {
      QFile file(path);
      require(file.open(QIODevice::WriteOnly | QIODevice::NewOnly),
              "无法创建网格");
      QTextStream out(&file);
      out.setRealNumberPrecision(17);
      if (inp)
        out << "*Node\n";
      else
        out << "$MeshFormat\n2.2 0 8\n$EndMeshFormat\n$Nodes\n"
            << xyz.size() << "\n";
      for (auto i = xyz.cbegin(); i != xyz.cend(); ++i) {
        out << i.key();
        for (double v : i.value())
          out << (inp ? ", " : " ") << v;
        out << "\n";
      }
      if (!inp)
        out << "$EndNodes\n$Elements\n" << elements.size() << "\n";
      int last = 0;
      for (auto i = elements.cbegin(); i != elements.cend(); ++i) {
        int n = i.value().size();
        if (inp && last != n)
          out << "*Element, type=C3D" << n << "\n";
        last = n;
        out << i.key();
        if (!inp)
          out << " "
              << (n == 4    ? 4
                  : n == 8  ? 5
                  : n == 10 ? 11
                            : 17)
              << " 2 1 1";
        auto nodes = inp ? i.value() : reorder(i.value(), false);
        for (int j = 0; j < n; ++j) {
          if (inp && j == 15)
            out << ",\n";
          else
            out << (inp ? ", " : " ");
          out << nodes[j];
        }
        out << "\n";
      }
      if (!inp)
        out << "$EndElements\n";
      else
        for (auto it = sets.cbegin(); it != sets.cend(); ++it) {
          out << (it.key().startsWith("N:") ? "*Nset, nset=" : "*Elset, elset=")
              << it.key().mid(2) << "\n";
          auto ids = it->values();
          std::sort(ids.begin(), ids.end());
          for (int i = 0; i < ids.size(); ++i)
            out << ids[i]
                << ((i + 1) % 16 == 0 || i + 1 == ids.size() ? "\n" : ", ");
        }
      out.flush();
      require(out.status() == QTextStream::Ok && file.flush(), "网格写入失败");
    }
  };
  static QString stats(const TopoDS_Shape &shape) {
    require(!shape.IsNull(), "几何为空");
    NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> faces, solids;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    TopExp::MapShapes(shape, TopAbs_SOLID, solids);
    require(faces.Extent() > 0 && BRepCheck_Analyzer(shape).IsValid(),
            "拓扑无效，请修复源几何");
    Bnd_Box b;
    BRepBndLib::AddOptimal(shape, b, false, false);
    auto d = b.CornerMax().XYZ() - b.CornerMin().XYZ();
    return QString("%1 体 · %2 面 · %3 × %4 × %5")
        .arg(solids.Extent())
        .arg(faces.Extent())
        .arg(d.X(), 0, 'g', 8)
        .arg(d.Y(), 0, 'g', 8)
        .arg(d.Z(), 0, 'g', 8);
  }
  static int depth(const TopoDS_Shape &shape) {
    if (shape.ShapeType() != TopAbs_COMPOUND &&
        shape.ShapeType() != TopAbs_COMPSOLID)
      return 0;
    int levels = 0;
    for (TopoDS_Iterator it(shape); it.More(); it.Next())
      levels = qMax(levels, depth(it.Value()));
    return levels + 1;
  }
  QStringList fileUnits;
  template <class Reader> TopoDS_Shape load(QString path) {
    Reader reader;
    require(reader.ReadFile(path.toUtf8().constData()) == IFSelect_RetDone &&
                reader.TransferRoots() > 0,
            "格式不符或未找到可转换的几何");
    if constexpr (std::is_same_v<Reader, STEPControl_Reader>) {
      NCollection_Sequence<TCollection_AsciiString> lengths, angles,
          solidAngles;
      reader.FileUnits(lengths, angles, solidAngles);
      for (int i = 1; i <= lengths.Length(); ++i)
        fileUnits << QString::fromLatin1(lengths.Value(i).ToCString());
    }
    return reader.OneShape();
  }

public:
  QTemporaryDir folder;
  QString output, report, setData, meshDigest;
  QStringList losses, parts;
  static QString digest(QString path) {
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    require(file.open(QIODevice::ReadOnly) && hash.addData(&file),
            "无法核对网格");
    return QString::fromLatin1(hash.result().toHex());
  }
  void convert(QString file, int k, bool exporting, double scale,
               CaeProgress &task, bool repair = false, bool split = false) {
    require(folder.isValid(), "临时目录不可写");
    output = folder.filePath(k == 4 ? (exporting ? "mesh.inp" : "mesh.msh")
                             : !exporting ? "shape.brep"
                             : k == 2     ? "shape.step"
                                          : "shape.igs");
    if (k == 4) {
      Mesh mesh, verified;
      mesh.parse(file, !exporting, task);
      if (task.stop)
        return;
      if (exporting && !setData.isEmpty()) {
        require(!meshDigest.isEmpty() && digest(file) == meshDigest,
                "网格已改变，无法沿用原集合，请重新导入");
        mesh.restore(setData.toUtf8());
      }
      mesh.write(output, exporting);
      verified.parse(output, exporting, task);
      if (task.stop)
        return;
      if (!exporting && !mesh.sets.empty()) {
        setData = QString::fromUtf8(mesh.metadata());
        meshDigest = digest(output);
        verified.restore(setData.toUtf8());
      }
      require(mesh.xyz == verified.xyz && mesh.elements == verified.elements &&
                  mesh.sets == verified.sets,
              "节点、连接或集合回读不一致");
      losses = mesh.losses;
      QStringList types;
      for (const auto &nodes : mesh.elements) {
        auto name = "C3D" + QString::number(nodes.size());
        if (!types.contains(name))
          types << name;
      }
      report =
          QString(
              "回读一致 · %1 节点 · %2 体单元 (%3) · %4 个集合。坐标原值，INP "
              "无单位。未传递 %5 个低维单元、未命名分组及求解定义。")
              .arg(mesh.xyz.size())
              .arg(mesh.elements.size())
              .arg(types.join("/"))
              .arg(mesh.sets.size())
              .arg(mesh.surfaces);
      if (!mesh.sets.empty())
        report +=
            "\n工程保留（非独立 MSH） " + mesh.sets.keys().mid(0, 6).join("、");
      if (!losses.empty())
        report += "\n仅导入网格，忽略 " + losses.join("、");
      return;
    }
    auto cad = [&](QString path) {
      return k == 2 ? load<STEPControl_Reader>(path)
                    : load<IGESControl_Reader>(path);
    };
    auto brep = [](QString path) {
      TopoDS_Shape shape;
      BRep_Builder builder;
      require(BRepTools::Read(shape, path.toUtf8().constData(), builder),
              "BREP 读取失败");
      return shape;
    };
    task.percent = 5;
    auto shape = exporting ? brep(file) : cad(file);
    if (task.stop)
      return;
    task.percent = 35;
    if (repair && !exporting) {
      ShapeFix_Shape fixer(shape);
      fixer.Perform();
      shape = fixer.Shape();
    }
    auto before = stats(shape);
    if (!exporting && scale != 1.0) {
      gp_Trsf tr;
      tr.SetScale(gp_Pnt(0, 0, 0), scale);
      shape = BRepBuilderAPI_Transform(shape, tr, true).Shape();
    }
    if (!exporting && split) {
      NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> solids,
          faces, used;
      TopExp::MapShapes(shape, TopAbs_SOLID, solids);
      TopExp::MapShapes(shape, TopAbs_FACE, faces);
      require(solids.Extent() > 0, "未找到实体，请选择合并导入");
      for (int i = 1; i <= solids.Extent(); ++i) {
        if (task.stop)
          return;
        const auto &solid = solids.FindKey(i);
        TopExp::MapShapes(solid, TopAbs_FACE, used);
        auto part = folder.filePath(QString("body-%1.brep").arg(i));
        require(BRepTools::Write(solid, part.toUtf8().constData()) &&
                    stats(solid) == stats(brep(part)),
                "拆分部件回读失败");
        parts << part;
      }
      require(used.Extent() == faces.Extent(),
              "存在独立曲面，请选择合并导入以保留");
    }
    bool ok = false;
    auto path = output.toUtf8();
    if (!exporting)
      ok = BRepTools::Write(shape, path.constData());
    else if (k == 2) {
      STEPControl_Writer writer;
      ok = writer.Transfer(shape, STEPControl_AsIs) == IFSelect_RetDone &&
           writer.Write(path.constData()) == IFSelect_RetDone;
    } else {
      IGESControl_Writer writer("MM", 1);
      ok = writer.AddShape(shape) && writer.Write(path.constData());
    }
    require(ok, "写入失败");
    task.percent = 80;
    if (task.stop)
      return;
    auto after = stats(exporting ? cad(output) : brep(output));
    report = (repair ? QString("修复后 ") : QString()) +
             QString("转换前 %1\n回读后 %2\nCAD 按 mm 读取，倍率 "
                     "%3。%4不传递材料、集合、载荷、装配关系和特征历史。")
                 .arg(before, after)
                 .arg(exporting ? 1. : scale)
                 .arg(before == after || (!exporting && scale != 1.)
                          ? ""
                          : "尺寸或拓扑统计有变化。");
    if (!fileUnits.empty())
      report += "\nSTEP 文件单位 " + fileUnits.join("/");
    report +=
        QString(" · 几何复合层级 %1 · %2。装配名、约束与实例引用不重建。")
            .arg(depth(shape))
            .arg(parts.empty() ? "单个部件"
                               : QString("拆成 %1 个部件").arg(parts.size()));
  }
};
} // namespace gmp
