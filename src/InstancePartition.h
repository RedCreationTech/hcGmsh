#pragma once
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <GProp_GProps.hxx>
#include <QVariantList>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <cmath>
#include <gp_Pln.hxx>
#include <stdexcept>

namespace gmp {
// Instance cuts are expressed in local coordinates before placement. Build
// and preview use the same operation and never overwrite the source BREP.
inline TopoDS_Shape partitionInstance(TopoDS_Shape shape,
                                      const QVariantList &planes,
                                      QList<int> *origins = nullptr) {
  if (origins) {
    TopTools_IndexedMapOfShape original;
    TopExp::MapShapes(shape, TopAbs_SOLID, original);
    origins->clear();
    for (int i = 0; i < original.Extent(); i++)
      origins->append(i);
  }
  auto measure = [](const TopoDS_Shape &s) {
    TopTools_IndexedMapOfShape bodies;
    TopExp::MapShapes(s, TopAbs_SOLID, bodies);
    GProp_GProps props;
    BRepGProp::VolumeProperties(s, props);
    return std::make_pair(bodies.Extent(), props.Mass());
  };
  for (auto &item : planes) {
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
    TopTools_ListOfShape args, tools;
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
      QList<int> next(to.Extent(), -1);
      for (int i = 1; i <= from.Extent(); ++i) {
        auto bind = [&](const TopoDS_Shape &part) {
          int k = to.FindIndex(part) - 1;
          if (k < 0 || next[k] != -1)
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
      if (next.contains(-1))
        throw std::runtime_error("无法追踪切分后的局部区域");
      *origins = next;
    }
    shape = splitter.Shape();
  }
  return shape;
}
} // namespace gmp
