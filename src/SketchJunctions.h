#pragma once
#include "gmp/SketchDocument.h"
#include <QList>
#include <algorithm>
#include <cmath>
namespace gmp {
struct SketchJunction {
  SketchPoint2d point;
  QList<int> edges;
  int degree = 0;
};
// A vertex on the interior of an unsplit edge is a branch too.
inline QList<SketchJunction> sketch_junctions(const SketchDocument &doc) {
  const auto entities = doc.profile_entities();
  QList<SketchJunction> nodes;
  for (const auto &e : entities) {
    for (auto role : {SketchPointRole::Start, SketchPointRole::End}) {
      SketchPoint2d p;
      if (!SketchDocument::point_at_role(e, role, &p))
        continue;
      auto it = std::find_if(nodes.begin(), nodes.end(), [&](const auto &j) {
        return std::hypot(j.point.x - p.x, j.point.y - p.y) <= 1e-6;
      });
      if (it == nodes.end()) {
        nodes.append({p, {e.id}, 1});
        continue;
      }
      ++it->degree;
      if (!it->edges.contains(e.id))
        it->edges << e.id;
    }
  }
  QList<SketchJunction> issues;
  for (auto &node : nodes) {
    for (const auto &e : entities) {
      if (!node.edges.contains(e.id) &&
          SketchDocument::distance_to_entity(e, node.point) <= 1e-6) {
        node.degree += 2;
        node.edges << e.id;
      }
    }
    if (node.degree != 2)
      issues << node;
  }
  return issues;
}
} // namespace gmp
