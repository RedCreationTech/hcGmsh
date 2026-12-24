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
#include <QtCore>
#include <STEPControl_Reader.hxx>
#include <STEPControl_Writer.hxx>
#include <ShapeFix_Shape.hxx>
#include <TopExp.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <cmath>
#include <stdexcept>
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
    void parse(QString file, bool inp, CaeProgress &task) {
      QFile f(file);
      require(f.open(QIODevice::ReadOnly), "无法打开网格");
      QString block;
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
          if (key == "*NODE")
            block = "N";
          else if (key == "*ELEMENT") {
            block = "E";
            auto type = s.section("TYPE=", 1, 1).section(',', 0, 0);
            arity = type == "C3D4" ? 4 : type == "C3D8" ? 8 : 0;
            require(arity > 0, "仅支持 C3D4、C3D8，发现 " + type);
          } else if (key == "*HEADING")
            block.clear();
          else
            require(false, "不支持 " + key + "，请仅导出独立体网格");
          continue;
        }
        if (!inp && s.startsWith('$')) {
          require(remaining == 0, error);
          block.clear();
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
        if (block.isEmpty())
          continue;
        if (!inp)
          require(--remaining >= 0, error);
        auto fields = inp ? s.split(',') : s.simplified().split(' ');
        auto id = fields.takeFirst().toInt();
        require(id > 0, error);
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
            if (type == 1 || type == 2 || type == 3 || type == 15) {
              surfaces++;
              continue;
            }
            arity = type == 4 ? 4 : type == 5 ? 8 : 0;
            require(arity > 0,
                    "不支持的 MSH 单元类型 " + QString::number(type));
            bool ok;
            int tags = fields.takeFirst().toInt(&ok);
            require(ok && tags >= 0 && tags <= fields.size(), error);
            fields = fields.mid(tags);
          }
          require(fields.size() == arity && !elements.contains(id), error);
          QList<int> ids;
          for (auto v : fields) {
            int vertex = v.toInt();
            require(xyz.contains(vertex) && !ids.contains(vertex), error);
            ids << vertex;
          }
          elements[id] = ids;
        }
      }
      require(remaining == 0 && !elements.empty(), "未找到完整体单元");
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
          out << (n == 4 ? " 4 2 1 1" : " 5 2 1 1");
        for (auto v : i.value())
          out << (inp ? ", " : " ") << v;
        out << "\n";
      }
      if (!inp)
        out << "$EndElements\n";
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
  template <class Reader> static TopoDS_Shape load(QString path) {
    Reader reader;
    require(reader.ReadFile(path.toUtf8().constData()) == IFSelect_RetDone &&
                reader.TransferRoots() > 0,
            "格式不符或未找到可转换的几何");
    return reader.OneShape();
  }

public:
  QTemporaryDir folder;
  QString output, report;
  void convert(QString file, int k, bool exporting, double scale,
               CaeProgress &task, bool repair = false) {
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
      mesh.write(output, exporting);
      verified.parse(output, exporting, task);
      require(mesh.xyz == verified.xyz && mesh.elements == verified.elements,
              "节点或单元回读不一致");
      report =
          QString(
              "回读一致 · %1 节点 · %2 体单元 · 坐标原值，无单位转换。未传递 "
              "%3 个低维单元、集合、分组、材料与边界条件。")
              .arg(mesh.xyz.size())
              .arg(mesh.elements.size())
              .arg(mesh.surfaces);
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
                 .arg(before == after ? "" : "尺寸或拓扑统计有变化。");
  }
};
} // namespace gmp
