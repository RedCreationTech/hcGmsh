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
                                      const QVariantList &planes) {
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
    shape = splitter.Shape();
  }
  return shape;
}
} // namespace gmp
