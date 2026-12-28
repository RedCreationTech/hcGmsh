#pragma once
#include "gmp/SketchDocument.h"
#include "SketchAxis.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <cmath>
#include <algorithm>

namespace gmp::mcp_sketch {
constexpr int limit = 512;
inline bool point(const QJsonValue &value, SketchPoint2d &p) {
  const auto xy = value.toArray();
  if (xy.size() != 2 || !xy[0].isDouble() || !xy[1].isDouble())
    return false;
  p = {xy[0].toDouble(), xy[1].toDouble()};
  return std::abs(p.x) <= 1e9 && std::abs(p.y) <= 1e9;
}
inline bool separated(SketchPoint2d p, SketchPoint2d q) {
  return std::hypot(p.x - q.x, p.y - q.y) > 1e-6;
}

// Only mutate a detached draft. A bad segment rejects the entire request.
inline QString append(SketchDocument &doc, const QJsonObject &item) {
  const auto type = item["type"].toString();
  QStringList fields{"type"};
  if (type == "circle" || type == "arc") {
    fields << "center" << "radius";
    if (type == "arc")
      fields << "start_deg" << "end_deg";
  } else if (type == "construction_line") {
    if (item.contains("points"))
      fields << "points";
    else
      fields << "origin" << "angle_deg";
  } else if (type == "line" || type == "axis" || type == "rectangle" || type == "polyline" ||
             type == "spline") {
    fields << "points";
    if (type == "polyline")
      fields << "closed";
  } else
    return "不支持的图元类型";
  for (const auto &key : item.keys())
    if (!fields.contains(key))
      return "图元字段不适用 " + key;
  if (doc.entity_count() >= limit)
    return "单张草图最多绘制 512 个图元";
  SketchEntity entity;
  if (type == "circle" || type == "arc") {
    entity.radius = item["radius"].toDouble();
    if (!point(item["center"], entity.center) ||
        !(entity.radius > 1e-6 && entity.radius <= 1e9))
      return "请提供有效圆心与正半径";
    entity.type = SketchEntityType::Circle;
    if (type == "arc") {
      if (!item["start_deg"].isDouble() || !item["end_deg"].isDouble())
        return "圆弧须提供 start_deg 和 end_deg";
      double a = item["start_deg"].toDouble(), b = item["end_deg"].toDouble();
      const double span = std::fmod(b - a, 360.);
      if (!std::isfinite(span) || std::abs(b - a) >= 360. ||
          std::abs(span) < 1e-8)
        return "圆弧角度差须小于一周且非零，整圆请使用 circle";
      const double rad = std::acos(-1.) / 180.;
      entity.type = SketchEntityType::Arc;
      entity.start_angle = std::fmod(a, 360.) * rad;
      entity.end_angle =
          entity.start_angle + (span < 0 ? span + 360 : span) * rad;
      if (2 * entity.radius * std::abs(std::sin(.5 * span * rad)) <= 1e-6)
        return "圆弧端点重合";
    }
    doc.add_entity(entity);
    return {};
  }
  if (type == "construction_line") {
    entity.construction = true;
    if (!item.contains("points")) {
      SketchPoint2d origin;
      const auto angle = item["angle_deg"];
      if (!point(item["origin"], origin) || !angle.isDouble() ||
          !std::isfinite(angle.toDouble()))
        return "构造线需要过点 origin 和角度 angle_deg，或仅给出两个点";
      entity = construction_line(origin, angle.toDouble(), 100.);
      if (std::max(std::abs(entity.p1.x), std::abs(entity.p2.x)) > 1e9 ||
          std::max(std::abs(entity.p1.y), std::abs(entity.p2.y)) > 1e9)
        return "构造线超出坐标范围";
      doc.add_entity(entity);
      return {};
    }
  }
  auto list = item["points"].toArray();
  if (list.size() < 2 || list.size() > limit)
    return "points 需包含 2 到 512 个坐标点";
  std::vector<SketchPoint2d> pts;
  for (auto value : list) {
    SketchPoint2d p;
    if (!point(value, p))
      return "坐标须为两个有限数 [x,y]，单位毫米";
    if (!pts.empty() && !separated(pts.back(), p))
      return "相邻点重合";
    pts.push_back(p);
  }
  if (type == "spline") {
    if (pts.size() < 4 || (pts.size() - 1) % 3)
      return "三次贝塞尔样条需 3n+1 个控制点";
    entity.type = SketchEntityType::Spline;
    entity.poles = pts;
    entity.p1 = pts.front();
    entity.p2 = pts.back();
    doc.add_entity(entity);
    return {};
  }
  if (type != "polyline" && pts.size() != 2)
    return "直线或矩形须提供两个点";
  if (type == "axis") {
    if (doc.revolution_axis()) return "每张草图只能指定一条旋转轴";
    entity.revolution_axis = true;
  }
  if (type == "rectangle") {
    const auto a = pts[0], b = pts[1];
    if (std::abs(a.x - b.x) <= 1e-6 || std::abs(a.y - b.y) <= 1e-6)
      return "矩形边长为零";
    pts = {a, {b.x, a.y}, b, {a.x, b.y}, a};
    entity.shape_id = doc.create_shape_id();
  }
  if (item.contains("closed") && !item["closed"].isBool())
    return "closed 须为布尔值";
  if (item["closed"].toBool()) {
    if (separated(pts.front(), pts.back()))
      pts.push_back(pts.front());
    if (pts.size() < 4)
      return "闭合折线至少需要三个顶点";
  }
  if (doc.entity_count() + pts.size() - 1 > limit)
    return "单张草图最多绘制 512 个图元";
  for (size_t i = 1; i < pts.size(); ++i) {
    entity.p1 = pts[i - 1];
    entity.p2 = pts[i];
    doc.add_entity(entity);
  }
  return {};
}
} // namespace gmp::mcp_sketch
