#include "gmp/SketchDocument.h"
#include "SketchSpline.h"
#include "SketchNames.h"

#include <yaml-cpp/yaml.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <set>

namespace gmp {
namespace {

constexpr double kPi = 3.14159265358979323846;

double dist(const SketchPoint2d& a, const SketchPoint2d& b) {
  return std::hypot(a.x - b.x, a.y - b.y);
}

// 点到线段最短距离
double dist_to_segment(const SketchPoint2d& pt, const SketchPoint2d& a,
                       const SketchPoint2d& b) {
  const double dx = b.x - a.x;
  const double dy = b.y - a.y;
  const double len2 = dx * dx + dy * dy;
  if (len2 < 1e-18) {
    return dist(pt, a);
  }
  double t = ((pt.x - a.x) * dx + (pt.y - a.y) * dy) / len2;
  t = std::max(0.0, std::min(1.0, t));
  return dist(pt, {a.x + t * dx, a.y + t * dy});
}

// 把角度归一化到 [0, 2pi)
double norm_angle(double a) {
  a = std::fmod(a, 2.0 * kPi);
  if (a < 0.0) {
    a += 2.0 * kPi;
  }
  return a;
}

// 判断角度 a 是否落在从 start 逆时针到 end 的范围内
bool angle_in_arc(double a, double start, double end) {
  a = norm_angle(a);
  start = norm_angle(start);
  end = norm_angle(end);
  if (start <= end) {
    return a >= start && a <= end;
  }
  return a >= start || a <= end;  // 跨越 0 度
}

SketchPoint2d arc_point(const SketchEntity& e, double angle) {
  return {e.center.x + e.radius * std::cos(angle),
          e.center.y + e.radius * std::sin(angle)};
}

}  // namespace

namespace sketch_names {
const char* entity_type_str(SketchEntityType t) {
  switch (t) {
    case SketchEntityType::Line: return "line";
    case SketchEntityType::Circle: return "circle";
    case SketchEntityType::Arc: return "arc";
    case SketchEntityType::Spline:
      return "spline";
    }
  return "line";
}

bool entity_type_from_str(const std::string& s, SketchEntityType* out) {
  if (s == "line") { *out = SketchEntityType::Line; return true; }
  if (s == "circle") { *out = SketchEntityType::Circle; return true; }
  if (s == "spline") {
    *out = SketchEntityType::Spline;
    return true;
  }
  if (s == "arc") { *out = SketchEntityType::Arc; return true; }
  return false;
}

std::string role_str(SketchPointRole r) {
  if (spline::index(r) > 0)
    return "knot:" + std::to_string(spline::index(r));
  switch (r) {
    case SketchPointRole::None: return "none";
    case SketchPointRole::Start: return "start";
    case SketchPointRole::End: return "end";
    case SketchPointRole::Center: return "center";
  }
  return "none";
}

SketchPointRole role_from_str(const std::string& s) {
  if (s.rfind("knot:", 0) == 0) {
    bool ok = false;
    int i = QString::fromStdString(s.substr(5)).toInt(&ok);
    if (!ok || i <= 0 || i > std::numeric_limits<int>::max() - 3)
      throw std::invalid_argument("Invalid spline knot");
    return spline::role(i);
  }
  if (s == "start") return SketchPointRole::Start;
  if (s == "end") return SketchPointRole::End;
  if (s == "center") return SketchPointRole::Center;
  return SketchPointRole::None;
}

const char* constraint_type_str(SketchConstraintType t) {
  switch (t) {
    case SketchConstraintType::Coincident: return "coincident";
    case SketchConstraintType::Horizontal: return "horizontal";
    case SketchConstraintType::Vertical: return "vertical";
    case SketchConstraintType::Parallel: return "parallel";
    case SketchConstraintType::Perpendicular: return "perpendicular";
    case SketchConstraintType::EqualLength: return "equal_length";
    case SketchConstraintType::EqualRadius: return "equal_radius";
    case SketchConstraintType::Fixed: return "fixed";
    case SketchConstraintType::Distance: return "distance";
    case SketchConstraintType::Radius: return "radius";
    case SketchConstraintType::TangentExternal:
      return "tangent_external";
    case SketchConstraintType::TangentInternal:
      return "tangent_internal";
    case SketchConstraintType::TangentLineCircle:
      return "tangent_line_circle";
    case SketchConstraintType::TangentSpline:
      return "tangent_spline";
    case SketchConstraintType::Angle: return "angle";
  }
  return "coincident";
}

bool constraint_type_from_str(const std::string& s, SketchConstraintType* out) {
  static const std::map<std::string, SketchConstraintType> kMap = {
      {"coincident", SketchConstraintType::Coincident},
      {"horizontal", SketchConstraintType::Horizontal},
      {"vertical", SketchConstraintType::Vertical},
      {"parallel", SketchConstraintType::Parallel},
      {"perpendicular", SketchConstraintType::Perpendicular},
      {"equal_length", SketchConstraintType::EqualLength},
      {"equal_radius", SketchConstraintType::EqualRadius},
      {"fixed", SketchConstraintType::Fixed},
      {"distance", SketchConstraintType::Distance},
      {"radius", SketchConstraintType::Radius},
      {"tangent_external", SketchConstraintType::TangentExternal},
      {"tangent_internal", SketchConstraintType::TangentInternal},
      {"tangent_spline", SketchConstraintType::TangentSpline},
      {"tangent_line_circle", SketchConstraintType::TangentLineCircle},
      {"angle", SketchConstraintType::Angle}};
  const auto it = kMap.find(s);
  if (it == kMap.end()) {
    return false;
  }
  *out = it->second;
  return true;
}

}  // namespace sketch_names

using namespace sketch_names;
namespace {
void write_point(YAML::Node& node, const char* key, const SketchPoint2d& p) {
  YAML::Node seq(YAML::NodeType::Sequence);
  seq.push_back(p.x);
  seq.push_back(p.y);
  node[key] = seq;
}

bool read_point(const YAML::Node& node, SketchPoint2d* out) {
  if (!node || !node.IsSequence() || node.size() != 2) {
    return false;
  }
  out->x = node[0].as<double>(0.0);
  out->y = node[1].as<double>(0.0);
  return true;
}

}  // namespace

bool operator==(const SketchPoint2d& a, const SketchPoint2d& b) {
  return a.x == b.x && a.y == b.y;
}

bool operator!=(const SketchPoint2d& a, const SketchPoint2d& b) {
  return !(a == b);
}

int SketchDocument::add_entity(const SketchEntity& e) {
  if (e.type == SketchEntityType::Spline && !spline::valid(e))
    return -1;
  SketchEntity copy = e;
  copy.id = next_entity_id_++;
  if (copy.shape_id <= 0) {
    copy.shape_id = next_shape_id_++;
  } else {
    next_shape_id_ = std::max(next_shape_id_, copy.shape_id + 1);
  }
  entities_.push_back(copy);
  return copy.id;
}

int SketchDocument::create_shape_id() {
  return next_shape_id_++;
}

bool SketchDocument::remove_entity(int id) {
  const auto it = std::find_if(entities_.begin(), entities_.end(),
                               [id](const SketchEntity& e) { return e.id == id; });
  if (it == entities_.end()) {
    return false;
  }
  entities_.erase(it);
  constraints_.erase(
      std::remove_if(constraints_.begin(), constraints_.end(),
                     [id](const SketchConstraint& c) {
                       return c.entity1 == id || c.entity2 == id;
                     }),
      constraints_.end());
  return true;
}

const SketchEntity* SketchDocument::entity(int id) const {
  for (const auto& e : entities_) {
    if (e.id == id) {
      return &e;
    }
  }
  return nullptr;
}

SketchEntity* SketchDocument::entity(int id) {
  for (auto& e : entities_) {
    if (e.id == id) {
      return &e;
    }
  }
  return nullptr;
}

int SketchDocument::add_constraint(const SketchConstraint& c) {
  SketchConstraint copy = c;
  copy.id = next_constraint_id_++;
  constraints_.push_back(copy);
  return copy.id;
}

bool SketchDocument::remove_constraint(int id) {
  const auto it =
      std::find_if(constraints_.begin(), constraints_.end(),
                   [id](const SketchConstraint& c) { return c.id == id; });
  if (it == constraints_.end()) {
    return false;
  }
  constraints_.erase(it);
  return true;
}

const SketchConstraint* SketchDocument::constraint(int id) const {
  for (const auto& c : constraints_) {
    if (c.id == id) {
      return &c;
    }
  }
  return nullptr;
}

SketchConstraint* SketchDocument::constraint(int id) {
  for (auto& c : constraints_) {
    if (c.id == id) {
      return &c;
    }
  }
  return nullptr;
}

void SketchDocument::clear() {
  entities_.clear();
  constraints_.clear();
  next_entity_id_ = 1;
  next_shape_id_ = 1;
  next_constraint_id_ = 1;
}

bool SketchDocument::point_at_role(const SketchEntity& e, SketchPointRole role,
                                   SketchPoint2d* out) {
  if (!out) {
    return false;
  }
  switch (e.type) {
  case SketchEntityType::Spline:
    if (!spline::valid(e))
      return false;
    if (int i = spline::index(role); i > 0 && i < spline::spans(e)) {
      *out = e.poles[3 * i];
      return true;
    }
    if (role == SketchPointRole::Start) {
      *out = e.poles.front();
      return true;
    }
    if (role == SketchPointRole::End) {
      *out = e.poles.back();
      return true;
    }
    return false;
  case SketchEntityType::Line:
    if (role == SketchPointRole::Start) {
      *out = e.p1;
      return true;
    }
    if (role == SketchPointRole::End) {
      *out = e.p2;
      return true;
    }
    if (role == SketchPointRole::Center) {
      *out = {(e.p1.x + e.p2.x) / 2.0, (e.p1.y + e.p2.y) / 2.0};
      return true;
    }
    return false;
  case SketchEntityType::Circle:
    if (role == SketchPointRole::Center) {
      *out = e.center;
      return true;
    }
    return false;
  case SketchEntityType::Arc:
    if (role == SketchPointRole::Start) {
      *out = arc_point(e, e.start_angle);
      return true;
    }
    if (role == SketchPointRole::End) {
      *out = arc_point(e, e.end_angle);
      return true;
    }
    if (role == SketchPointRole::Center) {
      *out = e.center;
      return true;
    }
    return false;
  }
  return false;
}

double SketchDocument::distance_to_entity(const SketchEntity& e,
                                          const SketchPoint2d& pt) {
  switch (e.type) {
    case SketchEntityType::Line:
      if (e.is_construction()) {
        const double dx = e.p2.x - e.p1.x, dy = e.p2.y - e.p1.y;
        const double length = std::hypot(dx, dy);
        if (length > 1.e-12)
          return std::abs(dx * (pt.y - e.p1.y) - dy * (pt.x - e.p1.x)) / length;
      }
      return dist_to_segment(pt, e.p1, e.p2);
    case SketchEntityType::Spline:
      return dist(pt, spline::coord(spline::at(
                          e, spline::closest(e, spline::point(pt)))));
    case SketchEntityType::Circle:
      return std::fabs(dist(pt, e.center) - e.radius);
    case SketchEntityType::Arc: {
      const double d = dist(pt, e.center);
      if (d < 1e-12) {
        return e.radius;
      }
      const double ang = std::atan2(pt.y - e.center.y, pt.x - e.center.x);
      if (angle_in_arc(ang, e.start_angle, e.end_angle)) {
        return std::fabs(d - e.radius);
      }
      // 角度范围外: 退化为到两端点的距离
      return std::min(dist(pt, arc_point(e, e.start_angle)),
                      dist(pt, arc_point(e, e.end_angle)));
    }
  }
  return std::numeric_limits<double>::max();
}

int SketchDocument::hit_test(const SketchPoint2d& pt, double tol) const {
  int best_id = -1;
  double best = tol;
  for (const auto& e : entities_) {
    const double d = distance_to_entity(e, pt);
    if (d <= best) {
      best = d;
      best_id = e.id;
    }
  }
  return best_id;
}

std::vector<int> SketchDocument::shape_entity_ids(int entity_id) const {
  const SketchEntity* hit = entity(entity_id);
  if (!hit) {
    return {};
  }
  std::vector<int> ids;
  for (const auto& e : entities_) {
    if (hit->shape_id > 0 ? e.shape_id == hit->shape_id : e.id == entity_id) {
      ids.push_back(e.id);
    }
  }
  return ids;
}

bool SketchDocument::translate_entities(const std::vector<int>& ids,
                                        double dx, double dy) {
  bool moved = false;
  for (const int id : ids) {
    SketchEntity* e = entity(id);
    if (!e) {
      continue;
    }
    if (e->type == SketchEntityType::Line) {
      e->p1.x += dx;
      e->p1.y += dy;
      e->p2.x += dx;
      e->p2.y += dy;
    } else if (e->type == SketchEntityType::Spline) {
      for (auto &p : e->poles) {
        p.x += dx;
        p.y += dy;
      }
    } else {
      e->center.x += dx;
      e->center.y += dy;
    }
    moved = true;
  }
  return moved;
}

const SketchEntity* SketchDocument::revolution_axis() const {
  for (const auto& e : entities_)
    if (e.revolution_axis) return &e;
  return nullptr;
}

int SketchDocument::resolve_axis(int requested) const {
  if (requested) {
    auto line = entity(requested);
    return line && line->is_construction() && line->type == SketchEntityType::Line
               ? requested : -1;
  }
  int candidate = 0;
  for (const auto& e : entities_) {
    if (!e.is_construction()) continue;
    if (candidate) return -1;
    candidate = e.id;
  }
  return candidate;
}

int SketchDocument::profile_count() const {
  return std::count_if(entities_.begin(), entities_.end(),
                       [](const auto& e) { return !e.is_construction(); });
}

std::vector<SketchEntity> SketchDocument::profile_entities() const {
  std::vector<SketchEntity> edges;
  for (const auto& e : entities_)
    if (!e.is_construction()) edges.push_back(e);
  return edges;
}

std::vector<std::vector<int>> SketchDocument::closed_loops(double tol) const {
  std::vector<std::vector<int>> loops;

  // 1) 圆自身成环
  for (const auto& e : entities_) {
    if (e.type == SketchEntityType::Circle) {
      loops.push_back({e.id});
    }
  }

  // 2) 线/弧端点聚类成图节点, 图元为边, 枚举简单环
  struct Edge {
    int entity_id;
    int node_a;
    int node_b;
  };
  std::vector<SketchPoint2d> nodes;
  auto find_or_add_node = [&](const SketchPoint2d& p) -> int {
    for (size_t i = 0; i < nodes.size(); ++i) {
      if (dist(nodes[i], p) <= tol) {
        return static_cast<int>(i);
      }
    }
    nodes.push_back(p);
    return static_cast<int>(nodes.size() - 1);
  };

  std::vector<Edge> edges;
  for (const auto& e : entities_) {
    if (e.is_construction()) continue;
    SketchPoint2d a, b;
    bool ok = false;
    if (e.type == SketchEntityType::Line) {
      a = e.p1;
      b = e.p2;
      ok = true;
    } else if (e.type == SketchEntityType::Spline) {
      a = e.poles.front();
      b = e.poles.back();
      ok = true;
    } else if (e.type == SketchEntityType::Arc) {
      a = arc_point(e, e.start_angle);
      b = arc_point(e, e.end_angle);
      ok = true;
    }
    if (!ok) {
      continue;
    }
    const int na = find_or_add_node(a);
    const int nb = find_or_add_node(b);
    if (na == nb) {
      loops.push_back({e.id});  // 退化: 首尾同点 (如整圆弧)
      continue;
    }
    edges.push_back({e.id, na, nb});
  }

  // 邻接表
  std::map<int, std::vector<int>> adj;  // node -> edge indices
  for (size_t i = 0; i < edges.size(); ++i) {
    adj[edges[i].node_a].push_back(static_cast<int>(i));
    adj[edges[i].node_b].push_back(static_cast<int>(i));
  }

  // DFS 枚举简单环, 以"排序后的实体 id 列表"去重
  std::set<std::multiset<int>> seen;
  std::vector<int> path_edges;   // edge indices
  std::vector<int> path_nodes;   // node sequence, path_nodes[0] 为起点

  std::function<void(int, int)> dfs = [&](int start, int cur) {
    for (const int ei : adj[cur]) {
      const Edge& e = edges[ei];
      const int nxt = (e.node_a == cur) ? e.node_b : e.node_a;
      if (nxt == start && !path_edges.empty()) {
        // A chord and an arc (or two different arcs) can bound a face.
        // Exclude retracing one edge and coincident copies of the same edge.
        if (path_edges.size() == 1) {
          if (ei == path_edges.front()) continue;
          auto midpoint = [](const SketchEntity &edge) {
            if (edge.type == SketchEntityType::Spline)
              return spline::coord(spline::at(edge, spline::spans(edge) * .5));
            if (edge.type == SketchEntityType::Line)
              return SketchPoint2d{(edge.p1.x + edge.p2.x) / 2,
                                   (edge.p1.y + edge.p2.y) / 2};
            return arc_point(edge, edge.start_angle +
                                       norm_angle(edge.end_angle - edge.start_angle) / 2);
          };
          const auto& other = edges[path_edges.front()];
          if (dist(midpoint(*entity(e.entity_id)), midpoint(*entity(other.entity_id))) <= tol)
            continue;
        }
        std::multiset<int> key;
        for (const int pe : path_edges) {
          key.insert(edges[pe].entity_id);
        }
        key.insert(e.entity_id);
        if (seen.insert(key).second) {
          std::vector<int> loop;
          for (const int pe : path_edges) {
            loop.push_back(edges[pe].entity_id);
          }
          loop.push_back(e.entity_id);
          loops.push_back(loop);
        }
        continue;
      }
      // 不重复经过节点 (除 start 外)
      if (std::find(path_nodes.begin(), path_nodes.end(), nxt) !=
          path_nodes.end()) {
        continue;
      }
      path_edges.push_back(ei);
      path_nodes.push_back(nxt);
      dfs(start, nxt);
      path_edges.pop_back();
      path_nodes.pop_back();
    }
  };

  for (size_t start = 0; start < nodes.size(); ++start) {
    path_edges.clear();
    path_nodes = {static_cast<int>(start)};
    dfs(static_cast<int>(start), static_cast<int>(start));
  }

  return loops;
}

QString SketchDocument::to_yaml_string() const {
  YAML::Node root;
  YAML::Node entities(YAML::NodeType::Sequence);
  for (const auto& e : entities_) {
    YAML::Node n;
    n["id"] = e.id;
    n["shape_id"] = e.shape_id;
    n["type"] = entity_type_str(e.type);
    if (e.revolution_axis) n["revolution_axis"] = true;
    else if (e.construction) n["construction"] = true;
    if (e.type == SketchEntityType::Line) {
      write_point(n, "p1", e.p1);
      write_point(n, "p2", e.p2);
    } else if (e.type == SketchEntityType::Spline) {
      for (auto p : e.poles) {
        YAML::Node pair;
        pair.push_back(p.x);
        pair.push_back(p.y);
        n["poles"].push_back(pair);
      }
      n["trimmed"] = e.trimmed;
    } else {
      write_point(n, "center", e.center);
      n["radius"] = e.radius;
      if (e.type == SketchEntityType::Arc) {
        n["start_angle"] = e.start_angle;
        n["end_angle"] = e.end_angle;
      }
    }
    entities.push_back(n);
  }
  if (grid_spacing > 0) root["grid_spacing"] = grid_spacing;
  if (!grid_visible) root["grid_visible"] = false;
  if (minor_intervals != 5) root["minor_intervals"] = minor_intervals;
  root["entities"] = entities;

  YAML::Node constraints(YAML::NodeType::Sequence);
  for (const auto& c : constraints_) {
    YAML::Node n;
    n["id"] = c.id;
    n["type"] = constraint_type_str(c.type);
    if (c.entity1 >= 0) {
      n["entity1"] = c.entity1;
      n["role1"] = role_str(c.role1);
    }
    if (c.entity2 >= 0) {
      n["entity2"] = c.entity2;
      n["role2"] = role_str(c.role2);
    }
    if (c.type == SketchConstraintType::TangentSpline) {
      if (c.spline_t1 >= 0)
        n["spline_t1"] = c.spline_t1;
      if (c.spline_t2 >= 0)
        n["spline_t2"] = c.spline_t2;
    }
    if (c.type == SketchConstraintType::Distance ||
        c.type == SketchConstraintType::Radius ||
        c.type == SketchConstraintType::Angle) {
      n["value"] = c.value;
      n["driving"] = c.driving;
      if (c.placed)
        write_point(n, "label", c.label);
    }
    constraints.push_back(n);
  }
  root["constraints"] = constraints;
  root["next_entity_id"] = next_entity_id_;
  root["next_shape_id"] = next_shape_id_;
  root["next_constraint_id"] = next_constraint_id_;

  return QString::fromStdString(YAML::Dump(root));
}

bool SketchDocument::from_yaml_string(const QString& yaml, QString* error) {
  SketchDocument tmp;
  try {
    const YAML::Node root = YAML::Load(yaml.toStdString());
    const double spacing = root["grid_spacing"].as<double>(0.);
    if (std::isfinite(spacing) && spacing >= 1e-6 && spacing <= 1e6)
      tmp.grid_spacing = spacing;
    tmp.grid_visible = root["grid_visible"].as<bool>(true);
    tmp.minor_intervals = std::clamp(root["minor_intervals"].as<int>(5), 1, 20);
    if (!root || !root.IsMap()) {
      if (error) *error = "sketch yaml is not a map";
      return false;
    }
    const YAML::Node entities = root["entities"];
    if (entities && entities.IsSequence()) {
      for (const auto& n : entities) {
        SketchEntity e;
        e.id = n["id"].as<int>(0);
        e.shape_id = n["shape_id"].as<int>(0);
        if (e.id <= 0 ||
            !entity_type_from_str(n["type"].as<std::string>(""), &e.type)) {
          continue;
        }
        e.revolution_axis = n["revolution_axis"].as<bool>(false);
        e.construction = n["construction"].as<bool>(false);
        if ((e.is_construction() && e.type != SketchEntityType::Line) ||
            (e.revolution_axis && (tmp.revolution_axis() || e.construction)))
          throw std::invalid_argument("Expected one straight construction axis");
        if (e.type == SketchEntityType::Line) {
          if (!read_point(n["p1"], &e.p1) || !read_point(n["p2"], &e.p2)) {
            continue;
          }
        } else if (e.type == SketchEntityType::Spline) {
          for (auto pair : n["poles"]) {
            SketchPoint2d p;
            if (!read_point(pair, &p))
              return false;
            e.poles.push_back(p);
          }
          if (!spline::valid(e))
            return false;
          e.trimmed = n["trimmed"].as<bool>(false);
        } else {
          if (!read_point(n["center"], &e.center)) {
            continue;
          }
          e.radius = n["radius"].as<double>(0.0);
          if (e.type == SketchEntityType::Arc) {
            e.start_angle = n["start_angle"].as<double>(0.0);
            e.end_angle = n["end_angle"].as<double>(0.0);
          }
        }
        tmp.entities_.push_back(e);
        tmp.next_entity_id_ = std::max(tmp.next_entity_id_, e.id + 1);
        if (e.shape_id > 0) {
          tmp.next_shape_id_ = std::max(tmp.next_shape_id_, e.shape_id + 1);
        }
      }
    }
    const YAML::Node constraints = root["constraints"];
    if (constraints && constraints.IsSequence()) {
      for (const auto& n : constraints) {
        SketchConstraint c;
        c.id = n["id"].as<int>(0);
        if (c.id <= 0 ||
            !constraint_type_from_str(n["type"].as<std::string>(""), &c.type)) {
          continue;
        }
        c.entity1 = n["entity1"].as<int>(-1);
        c.entity2 = n["entity2"].as<int>(-1);
        c.role1 = role_from_str(n["role1"].as<std::string>("none"));
        c.role2 = role_from_str(n["role2"].as<std::string>("none"));
        c.value = n["value"].as<double>(0.0);
        c.driving = n["driving"].as<bool>(true);
        c.placed = read_point(n["label"], &c.label);
        if (c.type == SketchConstraintType::TangentSpline) {
          auto readParameter = [&](int id, SketchPointRole role,
                                   const char *key, bool first) {
            auto e = tmp.entity(id);
            if (!e || (first && e->type != SketchEntityType::Spline))
              throw std::invalid_argument("Missing tangent spline");
            if (e->type != SketchEntityType::Spline) {
              if (role != SketchPointRole::None || n[key])
                throw std::invalid_argument("Unexpected spline parameter");
              return -1.;
            }
            if (role == SketchPointRole::Start ||
                role == SketchPointRole::End) {
              if (n[key])
                throw std::invalid_argument("Ambiguous spline endpoint");
              return -1.;
            }
            double t = n[key].as<double>(-1.);
            if (role != SketchPointRole::None ||
                !(t > 0 && t < spline::spans(*e)))
              throw std::invalid_argument("Spline contact outside curve");
            return t;
          };
          c.spline_t1 = readParameter(c.entity1, c.role1, "spline_t1", true);
          c.spline_t2 = readParameter(c.entity2, c.role2, "spline_t2", false);
        }
        for (auto pair : {std::make_pair(c.entity1, c.role1),
                          std::make_pair(c.entity2, c.role2)}) {
          if (spline::index(pair.second) <= 0)
            continue;
          SketchPoint2d p;
          auto entity = tmp.entity(pair.first);
          if (!entity || !point_at_role(*entity, pair.second, &p))
            throw std::invalid_argument("Spline knot out of range");
        }
        tmp.constraints_.push_back(c);
        tmp.next_constraint_id_ = std::max(tmp.next_constraint_id_, c.id + 1);
      }
    }
    if (root["next_entity_id"]) {
      tmp.next_entity_id_ =
          std::max(tmp.next_entity_id_, root["next_entity_id"].as<int>(1));
    }
    if (root["next_shape_id"]) {
      tmp.next_shape_id_ =
          std::max(tmp.next_shape_id_, root["next_shape_id"].as<int>(1));
    }
    // 旧草图没有 shape_id：通过 Coincident 约束恢复复合图形。这样旧版
    // Rectangle 的四条边升级后仍会作为一个整体选择；其余独立图元各自成组。
    std::map<int, int> parent;
    for (const auto& e : tmp.entities_) {
      if (e.shape_id <= 0) {
        parent[e.id] = e.id;
      }
    }
    std::function<int(int)> root_of = [&](int id) {
      auto it = parent.find(id);
      if (it == parent.end()) {
        return -1;
      }
      if (it->second != id) {
        it->second = root_of(it->second);
      }
      return it->second;
    };
    for (const auto& c : tmp.constraints_) {
      if (c.type != SketchConstraintType::Coincident ||
          !parent.count(c.entity1) || !parent.count(c.entity2)) {
        continue;
      }
      const int a = root_of(c.entity1);
      const int b = root_of(c.entity2);
      if (a >= 0 && b >= 0 && a != b) {
        parent[b] = a;
      }
    }
    std::map<int, int> shape_for_root;
    for (auto& e : tmp.entities_) {
      if (e.shape_id > 0) {
        continue;
      }
      const int root_id = root_of(e.id);
      auto [it, inserted] = shape_for_root.emplace(root_id, 0);
      if (inserted) {
        it->second = tmp.create_shape_id();
      }
      e.shape_id = it->second;
    }
    if (root["next_constraint_id"]) {
      tmp.next_constraint_id_ = std::max(tmp.next_constraint_id_,
                                         root["next_constraint_id"].as<int>(1));
    }
  } catch (const std::exception& e) {
    if (error) *error = QString::fromUtf8(e.what());
    return false;
  }
  *this = std::move(tmp);
  return true;
}

}  // namespace gmp
