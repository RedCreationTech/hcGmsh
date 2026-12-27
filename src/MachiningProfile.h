#pragma once
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepLib.hxx>
#include <BRepOffsetAPI_DraftAngle.hxx>
#include <BRepOffsetAPI_MakeOffset.hxx>
#include <BRepOffsetAPI_MakePipeShell.hxx>
#include <BRepOffsetAPI_MakeThickSolid.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <cmath>
#include <gp_Pln.hxx>
#include <stdexcept>
#include <vector>

namespace gmp::machining {
enum Mode {
  Straight,
  Draft,
  Twist,
  Revolve,
  Sweep,
  Loft,
  Wall,
  Guided,
  Thicken
};
constexpr double radians = 0.017453292519943295;
inline TopoDS_Wire outer(const TopoDS_Shape &base) {
  TopExp_Explorer it(base, TopAbs_WIRE);
  if (!it.More())
    throw std::runtime_error("缺少闭合截面");
  it.Next();
  if (it.More())
    throw std::runtime_error("请为此操作选择无内孔的单一截面");
  return BRepTools::OuterWire(TopoDS::Face(base));
}
// Sketch the spine first. Register its first tangent with the profile normal
// so the two sketches share the entry point, independent of drawing origin.
inline TopoDS_Wire spine(const std::vector<TopoDS_Shape> &edges) {
  BRepBuilderAPI_MakeWire path;
  for (const auto &edge : edges) {
    path.Add(TopoDS::Edge(edge));
    if (!path.IsDone())
      throw std::runtime_error("路径必须按顺序首尾相连");
  }
  if (edges.empty() || path.Wire().Closed())
    throw std::runtime_error("请绘制一条开放的扫掠路径");
  size_t count = 0;
  for (BRepTools_WireExplorer it(path.Wire()); it.More(); it.Next())
    ++count;
  if (count != edges.size())
    throw std::runtime_error("路径不能分支");
  return path.Wire();
}
inline TopoDS_Wire worldSpine(const TopoDS_Wire &path, const gp_Ax3 &frame,
                              double sign) {
  BRepTools_WireExplorer it(path);
  auto first = it.Current();
  BRepAdaptor_Curve c(first);
  gp_Pnt p;
  gp_Vec tangent;
  bool reversed = first.Orientation() == TopAbs_REVERSED;
  c.D1(reversed ? c.LastParameter() : c.FirstParameter(), p, tangent);
  if (reversed)
    tangent.Reverse();
  if (tangent.Magnitude() < 1e-9)
    throw std::runtime_error("路径起点没有有效切向");
  gp_Dir dir = sign > 0 ? frame.Direction() : frame.Direction().Reversed();
  gp_Trsf tr;
  tr.SetDisplacement(
      gp_Ax3(p, gp::DZ(), gp_Dir(tangent)),
      gp_Ax3(frame.Location(), dir.Crossed(frame.XDirection()), dir));
  return TopoDS::Wire(BRepBuilderAPI_Transform(path, tr, true).Shape());
}
inline TopoDS_Shape sweep(const TopoDS_Shape &base, const TopoDS_Wire &path,
                          const gp_Ax3 &frame, double sign, bool fixed) {
  BRepOffsetAPI_MakePipeShell pipe(worldSpine(path, frame, sign));
  if (fixed)
    pipe.SetMode(frame.Ax2());
  else
    pipe.SetMode(false);
  pipe.SetTransitionMode(BRepBuilderAPI_RightCorner);
  pipe.Add(outer(base), false, false);
  pipe.Build();
  if (!pipe.IsDone() || !pipe.MakeSolid())
    throw std::runtime_error("扫掠失败，请检查路径拐角和截面尺寸");
  return pipe.Shape();
}
// The frame and offsets are in sketch coordinates. All boolean operations
// consume the same tool during creation and subsequent feature regeneration.
inline TopoDS_Shape tool(int mode, const TopoDS_Shape &base,
                         const gp_Ax3 &frame, double distance, double value,
                         double x, double y,
                         const std::vector<TopoDS_Shape> &sections = {},
                         double tilt = 0, double endTilt = 0) {
  const auto axis = frame.Direction();
  const auto delta = gp_Vec(axis) * distance;
  const auto offset =
      gp_Vec(frame.XDirection()) * x + gp_Vec(frame.YDirection()) * y;
  const auto pivot = frame.Location().Translated(offset);
  if (mode == Revolve) {
    if (value <= 0 || value > 360)
      throw std::runtime_error("旋转角必须大于 0 且不超过 360°");
    auto line = frame.YDirection().Rotated(frame.Axis(), tilt * radians);
    return BRepPrimAPI_MakeRevol(base, gp_Ax1(pivot, line),
                                 std::copysign(value * radians, -distance),
                                 true)
        .Shape();
  }
  if (mode == Thicken) {
    if (std::abs(value) < 1e-7)
      throw std::runtime_error("请指定非零加厚量");
    auto sheet = BRepPrimAPI_MakePrism(base, delta).Shape();
    BRepOffsetAPI_MakeThickSolid solid;
    // Positive thickness is to the right of the directed sketch curve.
    solid.MakeThickSolidBySimple(sheet, distance > 0 ? -value : value);
    if (!solid.IsDone())
      throw std::runtime_error("壳加厚失败，请核对偏置方向或厚度");
    auto body = TopoDS::Solid(solid.Shape());
    if (!BRepLib::OrientClosedSolid(body))
      throw std::runtime_error("加厚后未形成封闭实体");
    return body;
  }
  if (mode == Sweep)
    return BRepPrimAPI_MakePrism(base, delta + offset).Shape();
  if (mode == Wall) {
    if (value <= 0)
      throw std::runtime_error("壁厚必须为正数");
    BRepOffsetAPI_MakeOffset inset(outer(base), GeomAbs_Intersection);
    inset.Perform(-value);
    if (!inset.IsDone() || inset.Shape().ShapeType() != TopAbs_WIRE)
      throw std::runtime_error("轮廓偏置失败，请减小壁厚");
    auto inner = BRepBuilderAPI_MakeFace(TopoDS::Wire(inset.Shape())).Shape();
    BRepAlgoAPI_Cut hollow(base, inner);
    if (!hollow.IsDone())
      throw std::runtime_error("无法构造薄壁截面");
    return BRepPrimAPI_MakePrism(hollow.Shape(), delta).Shape();
  }
  if (mode == Draft) {
    if (std::abs(value) >= 90 || std::abs(value) < 1e-6)
      throw std::runtime_error("拔模角须在 −90° 和 90° 之间且不能为零");
    BRepPrimAPI_MakePrism prism(base, delta);
    BRepOffsetAPI_DraftAngle draft(prism.Shape());
    for (TopExp_Explorer it(prism.Shape(), TopAbs_FACE); it.More(); it.Next()) {
      if (it.Current().IsSame(prism.FirstShape()) ||
          it.Current().IsSame(prism.LastShape()))
        continue;
      auto face = TopoDS::Face(it.Current());
      draft.Add(face, gp_Dir(delta), -value * radians,
                gp_Pln(frame.Location(), axis));
      if (!draft.AddDone())
        throw std::runtime_error("无法对该侧面拔模");
    }
    draft.Build();
    if (!draft.IsDone())
      throw std::runtime_error("拔模失败，请核对角度和深度");
    return draft.Shape();
  }
  if (mode == Twist || mode == Loft) {
    if (mode == Twist &&
        (std::abs(value) < 1e-7 || std::abs(distance / value) > 10))
      throw std::runtime_error("请指定非零螺距，扭转不得超过十圈");
    BRepOffsetAPI_ThruSections loft(true, false, 1e-7);
    if (mode == Loft) {
      if (sections.empty())
        throw std::runtime_error("请选择终止截面");
      loft.AddWire(outer(base));
      for (size_t i = 0; i < sections.size(); ++i) {
        gp_Trsf tr;
        tr.SetTranslation((delta + offset) * (double(i + 1) / sections.size()));
        if (i + 1 == sections.size() && endTilt != 0) {
          gp_Trsf rotation;
          rotation.SetRotation(gp_Ax1(frame.Location(), frame.XDirection()),
                               endTilt * radians);
          tr.Multiply(rotation);
        }
        loft.AddWire(TopoDS::Wire(
            BRepBuilderAPI_Transform(outer(sections[i]), tr, true).Shape()));
      }
    } else {
      auto wire = outer(base);
      loft.CheckCompatibility(false);
      int steps = std::max(4, int(std::ceil(24 * std::abs(distance / value))));
      for (int i = 0; i <= steps; ++i) {
        double t = double(i) / steps;
        gp_Trsf tr;
        tr.SetRotation(gp_Ax1(pivot, axis),
                       360 * radians * distance * t / value);
        tr.SetTranslationPart(tr.TranslationPart() + delta.XYZ() * t);
        loft.AddWire(
            TopoDS::Wire(BRepBuilderAPI_Transform(wire, tr, true).Shape()));
      }
    }
    loft.Build();
    if (!loft.IsDone())
      throw std::runtime_error("截面无法连接，请检查轮廓及螺距");
    return loft.Shape();
  }
  throw std::runtime_error("不支持此加工方式");
}
} // namespace gmp::machining
