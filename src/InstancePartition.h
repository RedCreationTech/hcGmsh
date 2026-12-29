#pragma once
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <GProp_GProps.hxx>
#include <NCollection_List.hxx>
#include <QSet>
#include <QStringList>
#include <QVariantList>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Shape.hxx>
#include <cmath>
#include <gp_Pln.hxx>
#include <stdexcept>

namespace gmp {
// A later cut inherits the source region and all previously selected cells.
// Names are local to one source instance, never Gmsh entity numbers.
struct InstanceCell {
  int origin = -1;
  QStringList ancestors;
  gp_Pnt centre;
};
// Instance cuts are expressed in local coordinates before placement. Build
// and preview use the same operation and never overwrite the source BREP.
inline TopoDS_Shape partitionInstance(TopoDS_Shape shape,
                                      const QVariantList &planes,
                                      QList<InstanceCell> *origins = nullptr) {
  if (origins) {
    TopTools_IndexedMapOfShape original;
    TopExp::MapShapes(shape, TopAbs_SOLID, original);
    origins->clear();
    for (int i = 0; i < original.Extent(); i++)
      origins->append(InstanceCell{i, {}, {}});
  }
  auto measure = [](const TopoDS_Shape &s) {
    TopTools_IndexedMapOfShape bodies;
    TopExp::MapShapes(s, TopAbs_SOLID, bodies);
    GProp_GProps props;
    BRepGProp::VolumeProperties(s, props);
    return std::make_pair(bodies.Extent(), props.Mass());
  };
  int depth = 0;
  for (auto &item : planes) {
    ++depth;
    auto d = item.toMap();
    bool ok = false;
    int axis = d.value("axis").toInt(&ok);
    if (!ok || axis < 0 || axis > 2)
      throw std::runtime_error("实例切分方向无效");
    double distance = d.value("offset").toDouble(&ok);
    if (!ok || !std::isfinite(distance))
      throw std::runtime_error("实例切分偏移无效");
    gp_Dir normal = axis == 0 ? gp::DZ() : axis == 1 ? gp::DX() : gp::DY();
    if (d.contains("normal")) {
      auto values = d["normal"].toList();
      double coordinates[3];
      for (int i = 0; i < 3; ++i) {
        coordinates[i] = values.value(i).toDouble(&ok);
        if (!ok || !std::isfinite(coordinates[i]))
          throw std::runtime_error("实例切面法向无效");
      }
      gp_Vec v(coordinates[0], coordinates[1], coordinates[2]);
      if (v.Magnitude() < 1e-12)
        throw std::runtime_error("切面法向不能为零");
      normal = gp_Dir(v);
    }
    NCollection_List<TopoDS_Shape> args, tools;
    args.Append(shape);
    tools.Append(
        BRepBuilderAPI_MakeFace(gp_Pln(gp_Pnt(normal.XYZ() * distance), normal))
            .Face());
    BRepAlgoAPI_Splitter splitter;
    splitter.SetArguments(args);
    splitter.SetTools(tools);
    splitter.Build();
    if (!splitter.IsDone() || !BRepCheck_Analyzer(splitter.Shape()).IsValid())
      throw std::runtime_error("实例切分失败");
    auto before = measure(shape), after = measure(splitter.Shape());
    if (after.first <= before.first ||
        std::abs(after.second - before.second) > before.second * 1e-7)
      throw std::runtime_error("切面未贯穿实例或体积不守恒");
    if (origins) {
      // Follow OCC history for each solid before placement. Never infer
      // membership from entity tags or the order of the split result.
      TopTools_IndexedMapOfShape from, to;
      TopExp::MapShapes(shape, TopAbs_SOLID, from);
      TopExp::MapShapes(splitter.Shape(), TopAbs_SOLID, to);
      QList<InstanceCell> next(to.Extent());
      for (int i = 1; i <= from.Extent(); ++i) {
        auto bind = [&](const TopoDS_Shape &part) {
          int k = to.FindIndex(part) - 1;
          if (k < 0 || next[k].origin != -1)
            throw std::runtime_error("切分后局部区域归属不唯一");
          next[k] = origins->at(i - 1);
        };
        auto &modified = splitter.Modified(from(i));
        if (modified.IsEmpty())
          bind(from(i));
        else
          for (const auto &piece : modified)
            if (piece.ShapeType() == TopAbs_SOLID)
              bind(piece);
      }
      QSet<QString> assigned;
      for (int i = 0; i < next.size(); ++i) {
        auto &cell = next[i];
        if (cell.origin < 0)
          throw std::runtime_error("无法追踪切分后的局部区域");
        GProp_GProps props;
        BRepGProp::VolumeProperties(to(i + 1), props);
        cell.centre = props.CentreOfMass();
        const auto &centre = cell.centre;
        // Match in part coordinates before placement. Include the cut depth
        // so that another split cannot silently reuse the original cell.
        QString key = QString("@cell:%1").arg(depth);
        for (double v : {props.Mass(), centre.X(), centre.Y(), centre.Z()})
          key += ":" + QString::number(std::abs(v) < 1e-10 ? 0. : v, 'g', 11);
        auto scoped = QString::number(cell.origin) + key;
        if (assigned.contains(scoped))
          throw std::runtime_error("切分子体体积与质心重合，无法唯一定位");
        assigned.insert(scoped);
        cell.ancestors << key;
      }
      *origins = next;
    }
    shape = splitter.Shape();
  }
  return shape;
}
} // namespace gmp
