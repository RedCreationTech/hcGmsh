#pragma once
#include "McpSketch.h"
#include "SketchDimensions.h"
#include "SketchNames.h"
#include "SketchSpline.h"

namespace gmp::mcp_sketch {
inline double degrees(double radians) {
  return radians * 180. / std::acos(-1.);
}

inline QJsonObject describe(const SketchDocument &doc) {
  auto xy = [](SketchPoint2d p) { return QJsonArray{p.x, p.y}; };
  QJsonArray entities, constraints;
  for (const auto &e : doc.entities()) {
    QJsonObject row{{"entity_id", e.id},
                    {"shape_id", e.shape_id},
                    {"type", sketch_names::entity_type_str(e.type)}};
    switch (e.type) {
    case SketchEntityType::Line:
      if (e.revolution_axis) row["type"] = "axis";
      else if (e.construction) row["type"] = "construction_line";
      row["points"] = QJsonArray{xy(e.p1), xy(e.p2)};
      break;
    case SketchEntityType::Spline: {
      QJsonArray points;
      for (auto p : e.poles)
        points.append(xy(p));
      row["points"] = points;
      break;
    }
    case SketchEntityType::Arc:
      row["start_deg"] = degrees(e.start_angle);
      row["end_deg"] = degrees(e.end_angle);
      [[fallthrough]];
    case SketchEntityType::Circle:
      row["center"] = xy(e.center);
      row["radius"] = e.radius;
      break;
    }
    entities.append(row);
  }
  for (const auto &c : doc.constraints()) {
    QJsonObject row{{"constraint_id", c.id},
                    {"entity1", c.entity1},
                    {"type", sketch_names::constraint_type_str(c.type)}};
    if (c.entity2 > 0)
      row["entity2"] = c.entity2;
    if (c.role1 != SketchPointRole::None)
      row["role1"] = QString::fromStdString(sketch_names::role_str(c.role1));
    if (c.role2 != SketchPointRole::None)
      row["role2"] = QString::fromStdString(sketch_names::role_str(c.role2));
    if (sketch_dimensions::isDimension(c.type)) {
      row["driving"] = c.driving;
      const auto value =
          c.driving ? c.value
                    : sketch_dimensions::measure(doc, c).value_or(c.value);
      row["value"] =
          c.type == SketchConstraintType::Angle ? degrees(value) : value;
    }
    constraints.append(row);
  }
  return {{"entities", entities}, {"constraints", constraints}};
}

inline QString setDimension(SketchConstraint &c, const QJsonObject &op,
                            bool create) {
  if (!sketch_dimensions::isDimension(c.type))
    return "请选择距离、角度或半径尺寸";
  if (op.contains("driving") && !op["driving"].isBool())
    return "driving 须为布尔值";
  c.driving = op["driving"].toBool(c.driving);
  if (!c.driving) {
    if (op.contains("value") || (!create && !op.contains("driving")))
      return "参考尺寸只能测量，不能赋值";
    return {};
  }
  double value = op["value"].toDouble();
  if (!(value > 0 && value <= 1e8))
    return "请输入有效的驱动尺寸";
  if (c.type == SketchConstraintType::Angle) {
    if (value >= 360)
      return "角度必须小于 360 度";
    value *= std::acos(-1.) / 180.;
  }
  c.value = value;
  return {};
}

// PlaneGCS may ignore unsupported combinations. Validate each operation
// before solving the whole detached draft, including point roles.
inline QString editStep(SketchDocument &doc, const QJsonObject &op) {
  using C = SketchConstraintType;
  using E = SketchEntityType;
  using R = SketchPointRole;
  auto fieldsOK = [&](QStringList fields) {
    fields << "op";
    for (auto k : op.keys())
      if (!fields.contains(k))
        return false;
    return true;
  };
  const auto action = op["op"].toString();
  const int cid = op["constraint_id"].toInt(-1);
  if (action == "remove_constraint") {
    if (!fieldsOK({"constraint_id"}) || cid <= 0 || !doc.remove_constraint(cid))
      return "请仅指定要移除的现有 constraint_id";
    return {};
  }
  if (action == "dimension") {
    auto c = doc.constraint(cid);
    if (!fieldsOK({"constraint_id", "driving", "value"}) || !c || cid <= 0)
      return "请指定现有尺寸的 constraint_id 和要修改的值或模式";
    return setDimension(*c, op, false);
  }
  if (action == "replace") {
    const int id = op["entity_id"].toInt(-1);
    auto e = doc.entity(id);
    if (!fieldsOK({"entity_id", "geometry"}) || id <= 0 || !e)
      return "请指定现有 entity_id 和替换几何 geometry";
    for (const auto &c : doc.constraints())
      if (c.entity1 == id || c.entity2 == id)
        return "该图元已被约束，请修改驱动尺寸或先显式移除关联约束";
    const auto geometry = op["geometry"].toObject();
    const QString type = e->revolution_axis ? QString("axis") :
                         e->construction ? QString("construction_line") :
                                           sketch_names::entity_type_str(e->type);
    if (geometry["type"] != type)
      return "只能替换同类型的单个图元";
    SketchDocument single;
    const auto err = append(single, geometry);
    if (!err.isEmpty())
      return err;
    if (single.entity_count() != 1)
      return "替换几何无效";
    auto replacement = single.entities().front();
    replacement.id = e->id;
    replacement.shape_id = e->shape_id;
    replacement.trimmed = e->trimmed;
    *e = std::move(replacement);
    return {};
  }
  if (action != "constrain")
    return "未知的草图编辑操作";
  if (doc.constraints().size() >= limit)
    return "约束数已达上限";
  SketchConstraint c;
  if (!sketch_names::constraint_type_from_str(
          op["type"].toString().toStdString(), &c.type) ||
      c.type == C::TangentSpline)
    return "不支持的约束类型";
  const auto type = c.type;
  const bool twoPoints =
      type == C::Coincident || (type == C::Distance && op.contains("entity2"));
  const bool pair = twoPoints || type == C::Parallel ||
                    type == C::Perpendicular || type == C::EqualLength ||
                    type == C::EqualRadius || type == C::Angle ||
                    type == C::TangentExternal || type == C::TangentInternal ||
                    type == C::TangentLineCircle;
  QStringList keys{"type", "entity1"};
  if (pair)
    keys << "entity2";
  if (twoPoints || type == C::Fixed)
    keys << "role1";
  if (twoPoints)
    keys << "role2";
  if (sketch_dimensions::isDimension(type))
    keys << "value" << "driving";
  if (!fieldsOK(keys))
    return "约束含有不适用的字段";
  c.entity1 = op["entity1"].toInt(-1);
  c.entity2 = op["entity2"].toInt(-1);
  auto a = doc.entity(c.entity1), b = doc.entity(c.entity2);
  if (!a || c.entity1 <= 0 ||
      (pair && (!b || c.entity2 <= 0 || (!twoPoints && a == b))))
    return "图元编号不存在或重复";
  auto readPoint = [](QString name, const SketchEntity &e, R &role) {
    if (name != "start" && name != "end" && name != "center")
      return false;
    role = sketch_names::role_from_str(name.toStdString());
    SketchPoint2d pt;
    return !(role == R::Center && e.type == E::Line) &&
           SketchDocument::point_at_role(e, role, &pt);
  };
  auto round = [](const SketchEntity &e) {
    return e.type == E::Arc || e.type == E::Circle;
  };
  if (twoPoints || type == C::Fixed) {
    if (!readPoint(op["role1"].toString(), *a, c.role1) ||
        (twoPoints && (!readPoint(op["role2"].toString(), *b, c.role2) ||
                       (a == b && c.role1 == c.role2))))
      return "请选择有效且不同的端点或圆心";
  } else if (type == C::Radius || type == C::EqualRadius ||
             type == C::TangentInternal || type == C::TangentExternal) {
    if (!round(*a) || (pair && !round(*b)))
      return "请选择圆或圆弧";
  } else if (type == C::TangentLineCircle) {
    if (a->type != E::Line || !round(*b))
      return "按顺序选择线段和圆或圆弧";
  } else if (a->type != E::Line || (pair && b->type != E::Line))
    return "请选择直线";
  if (sketch_dimensions::isDimension(type)) {
    const auto error = setDimension(c, op, true);
    if (!error.isEmpty())
      return error;
  }
  doc.add_constraint(c);
  return {};
}

inline bool validSolution(const SketchDocument &doc) {
  auto validPoint = [](SketchPoint2d p) {
    return std::abs(p.x) <= 1e9 && std::abs(p.y) <= 1e9;
  };
  for (const auto &e : doc.entities()) {
    if (e.type == SketchEntityType::Line) {
      if (!validPoint(e.p1) || !validPoint(e.p2) || !separated(e.p1, e.p2))
        return false;
    } else if (e.type == SketchEntityType::Spline) {
      if (!spline::valid(e) ||
          !std::all_of(e.poles.begin(), e.poles.end(), validPoint))
        return false;
    } else {
      if (!validPoint(e.center) || !(e.radius > 1e-6 && e.radius <= 1e9))
        return false;
      if (e.type == SketchEntityType::Arc &&
          !(2 * e.radius *
                std::abs(std::sin((e.end_angle - e.start_angle) / 2)) >
            1e-6))
        return false;
    }
  }
  for (const auto &c : doc.constraints()) {
    if (!sketch_dimensions::isDimension(c.type))
      continue;
    const auto measured = sketch_dimensions::measure(doc, c);
    if (!measured || !std::isfinite(*measured))
      return false;
    if (c.driving &&
        std::abs(*measured - c.value) > 1e-6 * std::max(1., c.value))
      return false;
  }
  return true;
}
} // namespace gmp::mcp_sketch
