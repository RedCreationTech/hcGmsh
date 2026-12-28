#pragma once
#include "SketchAxis.h"
#include "SketchSpline.h"
#include <vtkCellArray.h>
#include <vtkPoints.h>

namespace gmp {
// 把单个图元离散成折线并追加到 polydata; 同时把特征点(端点/圆心)追加为顶点
inline void append_sketch_entity(const SketchEntity& e, vtkPoints* pts,
                          vtkCellArray* lines, vtkCellArray* verts) {
  if (!pts || !lines || !verts) {
    return;
  }
  auto add_point = [pts](const SketchPoint2d& p) {
    const vtkIdType id = pts->InsertNextPoint(p.x, p.y, 0.0);
    return id;
  };
  auto add_vertex = [pts, verts](const SketchPoint2d& p) {
    const vtkIdType id = pts->InsertNextPoint(p.x, p.y, 0.0);
    verts->InsertNextCell(1, &id);
  };
  if (e.type == SketchEntityType::Line) {
    auto segment = [&](SketchPoint2d a, SketchPoint2d b) {
      lines->InsertNextCell(2);
      lines->InsertCellPoint(add_point(a));
      lines->InsertCellPoint(add_point(b));
    };
    if (e.is_construction()) {
      draw_axis_segments(e, segment);
    } else {
      segment(e.p1, e.p2);
    }
    add_vertex(e.p1);
    add_vertex(e.p2);
    return;
  }
  if (e.type == SketchEntityType::Spline) {
    const int n = 32 * spline::spans(e);
    lines->InsertNextCell(n + 1);
    for (int i = 0; i <= n; ++i)
      lines->InsertCellPoint(add_point(spline::coord(spline::at(e, i / 32.))));
    for (int i = 0; i <= spline::spans(e); ++i)
      add_vertex(e.poles[3 * i]);
    return;
  }
  // Circle/Arc 离散为折线段
  constexpr double kTwoPi = 6.28318530717958647692;
  double start = 0.0;
  double sweep = kTwoPi;
  if (e.type == SketchEntityType::Arc) {
    start = e.start_angle;
    sweep = e.end_angle - e.start_angle;
    while (sweep <= 0.0) {
      sweep += kTwoPi;  // 约定逆时针为正
    }
  }
  int n = static_cast<int>(sweep / kTwoPi * 96.0);
  n = std::max(8, std::min(96, n));
  std::vector<vtkIdType> ids;
  ids.reserve(static_cast<size_t>(n) + 1);
  for (int i = 0; i <= n; ++i) {
    const double ang = start + sweep * static_cast<double>(i) / n;
    SketchPoint2d p{e.center.x + e.radius * std::cos(ang),
                    e.center.y + e.radius * std::sin(ang)};
    ids.push_back(add_point(p));
  }
  lines->InsertNextCell(static_cast<vtkIdType>(ids.size()));
  for (const vtkIdType id : ids) {
    lines->InsertCellPoint(id);
  }
  add_vertex(e.center);
  if (e.type == SketchEntityType::Arc) {
    SketchPoint2d p1, p2;
    if (SketchDocument::point_at_role(e, SketchPointRole::Start, &p1)) {
      add_vertex(p1);
    }
    if (SketchDocument::point_at_role(e, SketchPointRole::End, &p2)) {
      add_vertex(p2);
    }
  }
}

} // namespace gmp
