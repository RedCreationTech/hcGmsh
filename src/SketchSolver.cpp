#include "gmp/SketchSolver.h"
#include "SketchSpline.h"
#include "SketchDimensions.h"
#include "SketchTangency.h"
#include <QStringList>

#include "gmp/SketchDocument.h"

// WS2 实装: 把 SketchDocument 映射到 planegcs 的 GCS::System, 求解后回写。
//
// 策略: 每次 solve 全量重建 System (参数 double 内存/GCS 图元/约束对象全部
// 活在函数内的容器中, 保证 applySolution 前指针有效), 不做增量复用, 避免
// 状态腐烂。
//
// 注意点 (与 src/OccBridge.cpp 的 planegcs_smoke 一致):
//   - System::solve() 在内部参数副本上迭代, 必须 applySolution() 后参数内存
//     才是解;
//   - 参数内存用 std::deque<double>, push_back 不失效已取出的指针;
//   - 弧用 GCS::Arc (center/rad/startAngle/endAngle + start/end 点),
//     角度参数即极角 (Circle::Value(u) = center + r*(cos u, sin u)),
//     内部规则 addConstraintArcRules 打 tag=-1, 不计入诊断/冲突统计。

#include <GCS.h>
#include <Geo.h>

#include <cmath>
#include <deque>
#include <map>
#include <memory>
#include <set>
#include <unordered_map>
#include <vector>

namespace gmp {

namespace {

// One coordinate of a movable tangent arm on a composite cubic. The
// first point is B(t), the second B(t)+B'(t)/3. Sharing the same t in
// all four equations allows a contact to slide across span boundaries.
// Each handle follows its knot unless independently solved at an end.
class SplineCoordinate final : public GCS::Constraint {
  struct Pole {
    size_t index;
    double offset;
  };
  std::vector<Pole> poles;
  bool tip;
  double evaluate(double *wrt) const {
    const int count = int(poles.size() / 3);
    if (!std::isfinite(*pvec[0]))
      return std::numeric_limits<double>::quiet_NaN();
    const double t = std::clamp(*pvec[0], 0., double(count));
    const int span = std::min(int(t), count - 1);
    const double u = t - span, v = 1 - u;
    const double b[] = {v * v * v, 3 * u * v * v, 3 * u * u * v, u * u * u};
    const double d[] = {-3 * v * v, 3 * v * v - 6 * u * v,
                        6 * u * v - 3 * u * u, 3 * u * u};
    const double dd[] = {6 * v, 6 * u - 12 * v, 6 * v - 12 * u, 6 * u};
    double result = wrt ? -(wrt == pvec[1]) : -*pvec[1];
    for (int k = 0; k < 4; k++) {
      auto pole = poles[3 * span + k];
      auto coordinate = pvec[pole.index];
      double value = *coordinate + pole.offset;
      double weight = b[k] + (tip ? d[k] / 3 : 0);
      if (!wrt)
        result += weight * value;
      else if (wrt == coordinate)
        result += weight;
      else if (wrt == pvec[0])
        result += (d[k] + (tip ? dd[k] / 3 : 0)) * value;
    }
    return scale * result;
  }

public:
  SplineCoordinate(double *t, double *out, bool tip, int id) : tip(tip) {
    setTag(id);
    pvec = {t, out};
  }
  void append(double *coordinate, double offset) {
    // Adjacent poles often share a knot. Register its variable only once.
    if (pvec.back() != coordinate)
      pvec.push_back(coordinate);
    poles.push_back({pvec.size() - 1, offset});
  }
  void finish() { origpvec = pvec; }
  double error() override { return evaluate(nullptr); }
  double grad(double *p) override { return evaluate(p); }
};

// 一个图元在 GCS 中的视图: 参数指针 + GCS 图元对象 (均指向共享参数内存)。
struct GcsEntity {
  GCS::Circle &support() {
    return type == SketchEntityType::Arc ? static_cast<GCS::Circle &>(arc)
                                         : circle;
  }

  // Use the same solved endpoint angles for checking and writing the arc.
  void readRound(SketchEntity &e) const {
    e.type = type;
    e.center = {*cx, *cy};
    e.radius = *rad;
    if (type == SketchEntityType::Arc) {
      e.start_angle = std::atan2(*arc.start.y - *cy, *arc.start.x - *cx);
      e.end_angle = std::atan2(*arc.end.y - *cy, *arc.end.x - *cx);
    }
  }
  int id = -1;
  SketchEntityType type = SketchEntityType::Line;
  double* cx = nullptr;   // Circle/Arc 圆心; Line 不用
  double* cy = nullptr;
  double* rad = nullptr;  // Circle/Arc 半径
  double* sa = nullptr;   // Arc 起/止极角
  double* ea = nullptr;
  std::vector<GCS::Point> knots;
  std::map<SketchPointRole, GCS::Line> arms;
  struct SlidingContact {
    GCS::Line arm;
    double *t = nullptr;
  };
  std::map<int, SlidingContact> sliding;
  GCS::Line *contact(const SketchConstraint &c, SketchPointRole role) {
    if (role == SketchPointRole::None) {
      auto it = sliding.find(c.id);
      return it == sliding.end() ? nullptr : &it->second.arm;
    }
    auto it = arms.find(role);
    return it == arms.end() ? nullptr : &it->second;
  }
  GCS::Line line;         // type==Line 时有效 (p1/p2 指向参数内存)
  GCS::Circle circle;     // type==Circle 时有效
  GCS::Arc arc;           // type==Arc 时有效
};

// 单次求解的完整上下文: 所有 GCS 相关内存的生命周期宿主。
struct SolveContext {
  std::deque<double> params;      // 参数内存 (deque: 指针永不失效)
  std::deque<GcsEntity> entities; // GCS 图元 (deque: 引用永不失效)
  std::unordered_map<int, GcsEntity*> by_id;
  std::vector<double*> unknowns;  // 传给 declareUnknowns 的参数指针表
  int skipped = 0;                // 不支持的约束组合被跳过的数量

  // 分配一个参数 double 并登记为未知量
  double* alloc(double init) {
    params.push_back(init);
    double* p = &params.back();
    unknowns.push_back(p);
    return p;
  }

  // 分配一个固定值参数 (驱动尺寸的目标值/Fixed 的锁定坐标):
  // 不登记为未知量, 求解器把它当常量, 约束方程才会真正钉住几何
  double* alloc_fixed(double init) {
    params.push_back(init);
    return &params.back();
  }

  bool addSliding(GCS::System &sys, GcsEntity &g, const SketchEntity &e, int id,
                  double t) {
    SketchPoint2d p, h;
    if (!tangency::contactArm(e, SketchPointRole::None, t, p, h))
      return false;
    auto &entry = g.sliding[id];
    entry.t = alloc(t);
    entry.arm.p1 = GCS::Point(alloc(p.x), alloc(p.y));
    entry.arm.p2 = GCS::Point(alloc(h.x), alloc(h.y));
    const int n = spline::spans(e);
    for (bool tip : {false, true})
      for (bool y : {false, true}) {
        auto out = tip ? entry.arm.p2 : entry.arm.p1;
        auto equation = std::make_unique<SplineCoordinate>(
            entry.t, y ? out.y : out.x, tip, id);
        for (int i = 0; i <= 3 * n; ++i) {
          int j = (i + 1) / 3;
          auto knot = j == 0   ? g.line.p1
                      : j == n ? g.line.p2
                               : g.knots.at(j - 1);
          auto role = j == 0 ? SketchPointRole::Start : SketchPointRole::End;
          if ((i == 1 || i == 3 * n - 1) && g.arms.count(role)) {
            auto control = g.arms.at(role).p2;
            equation->append(y ? control.y : control.x, 0.);
          } else {
            const auto a = e.poles[i], b = e.poles[3 * j];
            equation->append(y ? knot.y : knot.x, y ? a.y - b.y : a.x - b.x);
          }
        }
        equation->finish();
        sys.addConstraint(equation.release());
      }
    return true;
  }

  // 建图元: 分配参数内存, 构造 GCS 视图
  GcsEntity& add_entity(const SketchEntity& e) {
    entities.push_back(GcsEntity());
    GcsEntity& g = entities.back();
    g.id = e.id;
    g.type = e.type;
    switch (e.type) {
    case SketchEntityType::Spline: {
      for (int i = 1; i < spline::spans(e); ++i) {
        auto p = e.poles[3 * i];
        g.knots.emplace_back(alloc(p.x), alloc(p.y));
      }
      auto a = e.poles.front(), b = e.poles.back();
      g.line.p1 = GCS::Point(alloc(a.x), alloc(a.y));
      g.line.p2 = GCS::Point(alloc(b.x), alloc(b.y));
      break;
    }
      case SketchEntityType::Line:
        g.line.p1 = GCS::Point(alloc(e.p1.x), alloc(e.p1.y));
        g.line.p2 = GCS::Point(alloc(e.p2.x), alloc(e.p2.y));
        break;
      case SketchEntityType::Circle:
        g.cx = alloc(e.center.x);
        g.cy = alloc(e.center.y);
        g.rad = alloc(e.radius);
        g.circle.center = GCS::Point(g.cx, g.cy);
        g.circle.rad = g.rad;
        break;
      case SketchEntityType::Arc: {
        g.cx = alloc(e.center.x);
        g.cy = alloc(e.center.y);
        g.rad = alloc(e.radius);
        g.sa = alloc(e.start_angle);
        g.ea = alloc(e.end_angle);
        const double sx = e.center.x + e.radius * std::cos(e.start_angle);
        const double sy = e.center.y + e.radius * std::sin(e.start_angle);
        const double ex = e.center.x + e.radius * std::cos(e.end_angle);
        const double ey = e.center.y + e.radius * std::sin(e.end_angle);
        g.arc.center = GCS::Point(g.cx, g.cy);
        g.arc.rad = g.rad;
        g.arc.startAngle = g.sa;
        g.arc.endAngle = g.ea;
        g.arc.start = GCS::Point(alloc(sx), alloc(sy));
        g.arc.end = GCS::Point(alloc(ex), alloc(ey));
        break;
      }
    }
    by_id[g.id] = &g;
    return g;
  }

  // 取图元上某角色对应的 GCS 点; 不支持的组合返回 false
  // (Line 的 Center=中点没有对应 GCS 参数点, v1 不支持)
  bool point_at(int entity_id, SketchPointRole role, GCS::Point* out) {
    auto it = by_id.find(entity_id);
    if (it == by_id.end() || !out) return false;
    GcsEntity& g = *it->second;
    switch (g.type) {
    case SketchEntityType::Spline:
      if (int i = spline::index(role); i > 0 && i <= int(g.knots.size())) {
        *out = g.knots[i - 1];
        return true;
      }
      [[fallthrough]];
    case SketchEntityType::Line:
      if (role == SketchPointRole::Start) {
        *out = g.line.p1;
        return true;
      }
      if (role == SketchPointRole::End) {
        *out = g.line.p2;
        return true;
      }
      return false;
    case SketchEntityType::Circle:
      if (role == SketchPointRole::Center) {
        *out = g.circle.center;
        return true;
      }
      return false;
    case SketchEntityType::Arc:
      if (role == SketchPointRole::Start) {
        *out = g.arc.start;
        return true;
      }
      if (role == SketchPointRole::End) {
        *out = g.arc.end;
        return true;
      }
      if (role == SketchPointRole::Center) {
        *out = g.arc.center;
        return true;
      }
      return false;
    }
    return false;
  }

  GcsEntity* find(int entity_id) {
    auto it = by_id.find(entity_id);
    return it == by_id.end() ? nullptr : it->second;
  }

  // 取 GCS::Line 视图 (仅 Line 图元)
  GCS::Line* line_of(int entity_id) {
    GcsEntity* g = find(entity_id);
    return (g && g->type == SketchEntityType::Line) ? &g->line : nullptr;
  }

  // 添加一条约束; 不支持的组合跳过并计数 (返回 false)
  bool add_constraint(GCS::System& sys, const SketchConstraint& c) {
    const int tag = c.id;  // 用户约束用自身 id 作 tag, 供冲突诊断回溯
    switch (c.type) {
      case SketchConstraintType::Coincident: {
        GCS::Point p1, p2;
        if (!point_at(c.entity1, c.role1, &p1) ||
            !point_at(c.entity2, c.role2, &p2))
          return false;
        sys.addConstraintP2PCoincident(p1, p2, tag);
        return true;
      }
      case SketchConstraintType::Horizontal: {
        GCS::Line* l = line_of(c.entity1);
        if (!l) return false;
        sys.addConstraintHorizontal(*l, tag);
        return true;
      }
      case SketchConstraintType::Vertical: {
        GCS::Line* l = line_of(c.entity1);
        if (!l) return false;
        sys.addConstraintVertical(*l, tag);
        return true;
      }
      case SketchConstraintType::Parallel: {
        GCS::Line* l1 = line_of(c.entity1);
        GCS::Line* l2 = line_of(c.entity2);
        if (!l1 || !l2) return false;
        sys.addConstraintParallel(*l1, *l2, tag);
        return true;
      }
      case SketchConstraintType::Perpendicular: {
        GCS::Line* l1 = line_of(c.entity1);
        GCS::Line* l2 = line_of(c.entity2);
        if (!l1 || !l2) return false;
        sys.addConstraintPerpendicular(*l1, *l2, tag);
        return true;
      }
      case SketchConstraintType::EqualLength: {
        GCS::Line* l1 = line_of(c.entity1);
        GCS::Line* l2 = line_of(c.entity2);
        if (!l1 || !l2) return false;
        sys.addConstraintEqualLength(*l1, *l2, tag);
        return true;
      }
      case SketchConstraintType::TangentSpline: {
        auto a = find(c.entity1), b = find(c.entity2);
        if (!a || !b || a == b || !a->contact(c, c.role1))
          return false;
        auto &arm = *a->contact(c, c.role1);
        if (b->type == SketchEntityType::Spline) {
          if (!b->contact(c, c.role2))
            return false;
          auto &other = *b->contact(c, c.role2);
          sys.addConstraintP2PCoincident(arm.p1, other.p1, tag);
          sys.addConstraintParallel(arm, other, tag);
        } else if (c.role2 != SketchPointRole::None)
          return false;
        else if (b->type == SketchEntityType::Line) {
          auto &l = b->line;
          if (!(std::hypot(*l.p1.x - *l.p2.x, *l.p1.y - *l.p2.y) > 1.e-9))
            return false;
          sys.addConstraintPointOnLine(arm.p1, l, tag);
          sys.addConstraintParallel(arm, l, tag);
        } else {
          auto &center = b->support().center;
          if (!(*b->rad > 1.e-9 && std::hypot(*center.x - *arm.p1.x,
                                              *center.y - *arm.p1.y) > 1.e-9))
            return false;
          sys.addConstraintPointOnCircle(arm.p1, b->support(), tag);
          sys.addConstraintPerpendicular(arm.p1, arm.p2, center, arm.p1, tag);
        }
        return true;
      }
      case SketchConstraintType::TangentLineCircle: {
        auto line = line_of(c.entity1);
        auto circle = find(c.entity2);
        if (!line || !circle || !tangency::circular(circle->type) ||
            !(*circle->rad > 1.e-9))
          return false;
        const double dx = *line->p2.x - *line->p1.x,
                     dy = *line->p2.y - *line->p1.y;
        const double cross =
            dx * (*circle->cy - *line->p1.y) - dy * (*circle->cx - *line->p1.x);
        const double length = std::hypot(dx, dy);
        if (!(length > 1.e-9 && std::abs(cross) > 1.e-9 * length))
          return false;
        sys.addConstraintTangent(*line, circle->support(), tag);
        return true;
      }
      case SketchConstraintType::TangentExternal:
      case SketchConstraintType::TangentInternal: {
        auto a = find(c.entity1), b = find(c.entity2);
        if (!a || !b || a == b || !tangency::circular(a->type) ||
            !tangency::circular(b->type) || !(*a->rad > 0 && *b->rad > 0))
          return false;
        bool internal = c.type == SketchConstraintType::TangentInternal;
        // At zero separation the normalized center direction is undefined.
        if (!(std::hypot(*a->cx - *b->cx, *a->cy - *b->cy) > 1.e-9) ||
            (internal && std::abs(*a->rad - *b->rad) < 1.e-9))
          return false;
        sys.addConstraintTangentCircumf(a->support().center,
                                        b->support().center, a->rad, b->rad,
                                        internal, tag);
        return true;
      }
      case SketchConstraintType::EqualRadius: {
        GcsEntity* g1 = find(c.entity1);
        GcsEntity* g2 = find(c.entity2);
        if (!g1 || !g2 || g1->type == SketchEntityType::Spline ||
            g2->type == SketchEntityType::Spline ||
            g1->type == SketchEntityType::Line ||
            g2->type == SketchEntityType::Line)
          return false;
        sys.addConstraintEqualRadius(g1->support(), g2->support(), tag);
        return true;
      }
      case SketchConstraintType::Fixed: {
        // 锁定点的当前坐标: X/Y 各加一条等值约束, 目标值即当前值
        GCS::Point p;
        if (!point_at(c.entity1, c.role1, &p)) return false;
        sys.addConstraintCoordinateX(p, alloc_fixed(*p.x), tag);
        sys.addConstraintCoordinateY(p, alloc_fixed(*p.y), tag);
        return true;
      }
      case SketchConstraintType::Distance: {
        if (!c.driving) return true;  // 参考尺寸: 不加约束, 仅保留数据
        GCS::Point p1, p2;
        if (c.entity2 >= 0) {
          // 两点间距离
          if (!point_at(c.entity1, c.role1, &p1) ||
              !point_at(c.entity2, c.role2, &p2))
            return false;
        } else {
          // 单图元: 线长 (两端点距离); 圆/弧请用 Radius 约束
          GCS::Line* l = line_of(c.entity1);
          if (!l) return false;
          p1 = l->p1;
          p2 = l->p2;
        }
        sys.addConstraintP2PDistance(p1, p2, alloc_fixed(c.value), tag);
        return true;
      }
      case SketchConstraintType::Radius: {
        if (!c.driving) return true;  // 参考尺寸: 跳过
        GcsEntity* g = find(c.entity1);
        if (!g || g->type == SketchEntityType::Spline ||
            g->type == SketchEntityType::Line)
          return false;
        if (g->type == SketchEntityType::Arc)
          sys.addConstraintArcRadius(g->arc, alloc_fixed(c.value), tag);
        else
          sys.addConstraintCircleRadius(g->circle, alloc_fixed(c.value), tag);
        return true;
      }
      case SketchConstraintType::Angle: {
        if (!c.driving) return true;  // 参考尺寸: 跳过
        GCS::Line* l1 = line_of(c.entity1);
        GCS::Line* l2 = line_of(c.entity2);
        if (!l1 || !l2) return false;
        const double target = sketch_dimensions::supplementary(c)
            ? std::remainder(c.value + std::acos(-1.), 2 * std::acos(-1.))
            : c.value;
        sys.addConstraintL2LAngle(*l1, *l2, alloc_fixed(target), tag);
        return true;
      }
    }
    return false;
  }
};

}  // namespace

SketchSolver::SketchSolver() = default;
SketchSolver::~SketchSolver() = default;

bool SketchSolver::solve(SketchDocument& doc, QString* error) {
  fixed_.clear();
  conflicts_.clear();
  last_dof_ = -1;
  last_conflicts_ = 0;
  // 求解发生在鼠标/按钮事件处理链路上, 异常若逃逸进 Qt/AppKit 事件循环
  // 会经 objc_exception_rethrow 直接 terminate (SIGABRT), 这里兜底全捕获
  try {
  SolveContext ctx;
  GCS::System sys;

  // 1) 图元 -> GCS (参数内存全部在 ctx 内)
  const std::vector<SketchEntity> ents = doc.entities();
  std::vector<int> owners;
  using Endpoint = std::pair<int, SketchPointRole>;
  std::set<Endpoint> handles, locked;
  std::multimap<int, std::pair<int, double>> sliding;
  for (const auto &c : doc.constraints()) {
    if (c.type == SketchConstraintType::TangentSpline) {
      handles.emplace(c.entity1, c.role1);
      if (c.role1 == SketchPointRole::None)
        sliding.emplace(c.entity1, std::make_pair(c.id, c.spline_t1));
      if (c.spline_t2 >= 0)
        sliding.emplace(c.entity2, std::make_pair(c.id, c.spline_t2));
      if (c.role2 != SketchPointRole::None)
        handles.emplace(c.entity2, c.role2);
    } else if (c.type == SketchConstraintType::Fixed)
      locked.emplace(c.entity1, c.role1);
  }
  for (const SketchEntity& e : ents) {
    GcsEntity& g = ctx.add_entity(e);
    // Allocate a handle only at a constrained end. Preserve its length
    // while solving for the tangent direction. Fixed ends retain both.
    if (e.type == SketchEntityType::Spline) {
      for (auto role : {SketchPointRole::Start, SketchPointRole::End}) {
        SketchPoint2d p, h;
        if (!handles.count({e.id, role}) || !tangency::arm(e, role, p, h))
          continue;
        auto &l = g.arms[role];
        l.p1 = role == SketchPointRole::Start ? g.line.p1 : g.line.p2;
        if (locked.count({e.id, role}))
          l.p2 = GCS::Point(ctx.alloc_fixed(h.x), ctx.alloc_fixed(h.y));
        else {
          l.p2 = GCS::Point(ctx.alloc(h.x), ctx.alloc(h.y));
          sys.addConstraintP2PDistance(
              l.p1, l.p2, ctx.alloc_fixed(std::hypot(h.x - p.x, h.y - p.y)),
              -1);
        }
      }
      auto [first, last] = sliding.equal_range(e.id);
      for (auto it = first; it != last; ++it) {
        const auto [id, t] = it->second;
        if (!ctx.addSliding(sys, g, e, id, t)) {
          if (error)
            *error = "样条内部切点或切向无效";
          conflicts_.insert(e.id);
          return false;
        }
      }
    }
    owners.resize(ctx.unknowns.size(), e.id);
    if (e.type == SketchEntityType::Arc) {
      // 弧的内部规则: 起/止点钉在 Value(startAngle/endAngle) 上;
      // tag=-1 使其不参与自由度/冲突诊断
      sys.addConstraintArcRules(g.arc, -1);
    }
  }

  // 2) 约束 -> GCS
  for (const SketchConstraint& c : doc.constraints()) {
    if (!ctx.add_constraint(sys, c)) {
      if (c.type == SketchConstraintType::TangentSpline) {
        if (error)
          *error = "样条切向或目标图元退化，请调整端点与切线";
        conflicts_.insert(c.entity1);
        conflicts_.insert(c.entity2);
        return false;
      }
      if (c.type == SketchConstraintType::TangentLineCircle ||
          c.type == SketchConstraintType::TangentInternal ||
          c.type == SketchConstraintType::TangentExternal) {
        if (error)
          *error = c.type == SketchConstraintType::TangentLineCircle
                       ? "请选择有效线段和正半径圆或圆弧，直线不能穿过圆心"
                       : "相切需要不同圆心和正半径，内切时两半径不能相同";
        conflicts_.insert(c.entity1);
        conflicts_.insert(c.entity2);
        return false;
      }
      ++ctx.skipped;
    }
  }

  // 空文档/无可解对象: 直接成功
  if (ctx.unknowns.empty()) {
    last_dof_ = 0;
    return true;
  }

  // 3) 求解 (solve 不写参数内存, 成功后需 applySolution)
  sys.declareUnknowns(ctx.unknowns);
  sys.initSolution();
  sys.diagnose();  // 填充 dofs/conflicting 诊断
  last_dof_ = sys.dofsNumber();
  GCS::VEC_pD moving;
  sys.getDependentParams(moving);
  if (!ctx.skipped && (last_dof_ == 0 || !moving.empty())) {
    QSet<double *> freeParams(moving.begin(), moving.end());
    for (const auto &e : ents)
      fixed_.insert(e.id);
    for (size_t i = 0; i < ctx.unknowns.size(); ++i)
      if (freeParams.contains(ctx.unknowns[i]))
        fixed_.remove(owners[i]);
  }

  // 诊断出矛盾约束 (如同一线长驱动到两个值): 直接判失败, 不回写
  // (tag=0 的约束被 planegcs 视为高优先级不参与冲突检测, 我们的用户约束
  //  tag 都是 >=1 的约束 id, 不受影响)
  if (sys.hasConflicting()) {
    GCS::VEC_I conflicting;
    sys.getConflicting(conflicting);
    for (int tag : conflicting)
      if (auto c = doc.constraint(tag)) {
        conflicts_.insert(c->entity1);
        if (c->entity2 > 0)
          conflicts_.insert(c->entity2);
      }
    last_conflicts_ = static_cast<int>(conflicting.size());
    QStringList ids;
    for (int tag : conflicting)
      if (tag > 0) ids << QString::number(tag);
    if (error) {
      *error = QStringLiteral("约束矛盾 (冲突约束数: %1)")
                   .arg(last_conflicts_) + (ids.isEmpty() ? QString() : " · ID " + ids.join(", "));
    }
    return false;
  }

  const int ret = sys.solve();
  if (ret != GCS::Success && ret != GCS::Converged &&
      ret != GCS::SuccessfulSolutionInvalid) {
    // 失败: 重新诊断取冲突约束数, 文档保持原样
    sys.diagnose();
    GCS::VEC_I conflicting;
    sys.getConflicting(conflicting);
    for (int tag : conflicting)
      if (auto c = doc.constraint(tag)) {
        conflicts_.insert(c->entity1);
        if (c->entity2 > 0)
          conflicts_.insert(c->entity2);
      }
    last_conflicts_ = static_cast<int>(conflicting.size());
    QStringList ids;
    for (int tag : conflicting)
      if (tag > 0) ids << QString::number(tag);
    if (error) {
      *error = QStringLiteral(
          "约束求解失败 (矛盾或过约束, 冲突约束数: %1)")
          .arg(last_conflicts_) + (ids.isEmpty() ? QString() : " · ID " + ids.join(", "));
    }
    return false;
  }

  sys.applySolution();
  auto outsideArc = [&](const SketchConstraint &c) {
    if (error)
      *error = "切点超出圆弧范围，请调整圆弧端点或选择其他相切方向";
    conflicts_.insert(c.entity1);
    conflicts_.insert(c.entity2);
    return false;
  };
  for (auto &c : doc.constraints()) {
    if (c.type == SketchConstraintType::TangentLineCircle) {
      // PlaneGCS constrains the infinite supporting line. Do not claim
      // tangency if the nearest point is beyond either endpoint.
      auto line = ctx.line_of(c.entity1);
      auto circle = ctx.find(c.entity2);
      const double dx = *line->p2.x - *line->p1.x,
                   dy = *line->p2.y - *line->p1.y;
      const double x = *circle->cx - *line->p1.x, y = *circle->cy - *line->p1.y;
      const double length = std::hypot(dx, dy), radius = *circle->rad;
      const double dot = dx * x + dy * y;
      if (!(length > 1.e-9 && radius > 1.e-9 && dot >= -1.e-9 * length &&
            dot <= length * (length + 1.e-9) &&
            std::abs(std::abs(dx * y - dy * x) / length - radius) <
                1.e-7 * std::max(1., radius))) {
        if (error)
          *error = "切点超出线段或相切退化，请调整线段和圆的位置";
        conflicts_.insert(c.entity1);
        conflicts_.insert(c.entity2);
        return false;
      }
      SketchEntity curve;
      circle->readRound(curve);
      const double t = dot / (length * length);
      if (!tangency::accepts(curve, t * dx - x, t * dy - y))
        return outsideArc(c);
      continue;
    }
    if (c.type != SketchConstraintType::TangentInternal &&
        c.type != SketchConstraintType::TangentExternal)
      continue;
    auto a = ctx.find(c.entity1), b = ctx.find(c.entity2);
    const double distance = std::hypot(*a->cx - *b->cx, *a->cy - *b->cy);
    const double expected = c.type == SketchConstraintType::TangentInternal
                                ? std::abs(*a->rad - *b->rad)
                                : *a->rad + *b->rad;
    if (!(*a->rad > 1.e-9 && *b->rad > 1.e-9 && expected > 1.e-9 &&
          distance > 1.e-9 &&
          std::abs(expected - distance) < 1.e-7 * std::max(1., expected))) {
      if (error)
        *error = "相切结果退化，请检查半径和圆心位置";
      return false;
    }
    SketchEntity one, two;
    a->readRound(one);
    b->readRound(two);
    if (!tangency::contact(one, two,
                           c.type == SketchConstraintType::TangentInternal))
      return outsideArc(c);
  }

  // 4) 回写几何。样条需要对求解后的有限图元复核，复核前不写入原文档。
  SketchDocument draft;
  if (!handles.empty())
    draft = doc;
  auto &destination = handles.empty() ? doc : draft;
  for (const SketchEntity& e : ents) {
    GcsEntity* g = ctx.find(e.id);
    SketchEntity *me = destination.entity(e.id);
    if (!g || !me) continue;
    switch (g->type) {
    case SketchEntityType::Spline: {
      spline::moveKnot(*me, 0, {*g->line.p1.x, *g->line.p1.y});
      for (int i = 1; i < spline::spans(*me); ++i) {
        auto p = g->knots[i - 1];
        spline::moveKnot(*me, i, {*p.x, *p.y});
      }
      spline::moveKnot(*me, spline::spans(*me), {*g->line.p2.x, *g->line.p2.y});
      for (const auto &[id, entry] : g->sliding) {
        auto c = draft.constraint(id);
        if (c->entity1 == e.id)
          c->spline_t1 = *entry.t;
        else
          c->spline_t2 = *entry.t;
      }
      for (const auto &[role, l] : g->arms)
        me->poles[role == SketchPointRole::Start ? 1 : me->poles.size() - 2] = {
            *l.p2.x, *l.p2.y};
      break;
    }
      case SketchEntityType::Line:
        me->p1 = {*g->line.p1.x, *g->line.p1.y};
        me->p2 = {*g->line.p2.x, *g->line.p2.y};
        break;
      case SketchEntityType::Circle:
      case SketchEntityType::Arc:
        g->readRound(*me);
        break;
    }
  }

  if (!handles.empty()) {
    for (const auto &c : draft.constraints()) {
      if (c.type == SketchConstraintType::TangentSpline &&
          !tangency::matchesSpline(*draft.entity(c.entity1),
                                   *draft.entity(c.entity2), c, 1.e-6, 1.e-7)) {
        if (error)
          *error = "样条切点超出线段或圆弧，或曲线切向不一致";
        conflicts_.insert(c.entity1);
        conflicts_.insert(c.entity2);
        return false;
      }
    }
    doc = std::move(draft);
  }
  for (const auto &c : doc.constraints())
    if (!c.driving && sketch_dimensions::isDimension(c.type))
      if (auto value = sketch_dimensions::measure(doc, c))
        doc.constraint(c.id)->value = *value;
  // 冗余约束不算失败, 但把冗余数记入冲突计数供 UI 提示? 不: 语义分开,
  // last_conflicts_ 仅在失败时填冲突数, 成功时保持 0。
  return true;
  } catch (const std::exception& e) {
    if (error) {
      *error = QStringLiteral("求解器异常: %1").arg(QString::fromUtf8(e.what()));
    }
    return false;
  } catch (...) {
    if (error) {
      *error = QStringLiteral("求解器未知异常");
    }
    return false;
  }
}

bool SketchSolver::set_driving_value(SketchDocument& doc, int constraint_id,
                                     double value, QString* error) {
  SketchConstraint* c = doc.constraint(constraint_id);
  if (!c) {
    if (error) *error = QStringLiteral("约束不存在: id=%1").arg(constraint_id);
    return false;
  }
  const bool is_dimension =
      c->type == SketchConstraintType::Distance ||
      c->type == SketchConstraintType::Radius ||
      c->type == SketchConstraintType::Angle;
  if (!is_dimension) {
    if (error)
      *error = QStringLiteral("约束 id=%1 不是尺寸类约束").arg(constraint_id);
    return false;
  }
  if (!c->driving) {
    if (error)
      *error = QStringLiteral("约束 id=%1 是参考尺寸, 不能驱动").arg(constraint_id);
    return false;
  }
  c->value = value;
  return solve(doc, error);
}

}  // namespace gmp
