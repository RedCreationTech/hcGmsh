#pragma once
#include "MeshControlGeometry.h"

namespace gmp::mesh_ui {

// The mesh algorithm consumes an edge union. A reusable geometry set must
// retain the selected faces and cells, including shared boundaries.
struct SeedSelection {
  QSet<int> edges, faces, cells;
  QSet<int> expanded(const Geometry &g) const {
    auto ids = edges;
    for (int f : faces)
      for (int e : g.faces.value(f))
        ids.insert(e);
    for (int r : cells)
      ids.unite(g.regionEdges(r));
    return ids;
  }
  void update(const Geometry &g, const SeedSelection &hit,
              Qt::KeyboardModifiers mods) {
    if (mods & Qt::ControlModifier) {
      // Removing an explicitly picked entity does not remove its neighbours'
      // shared edges. A partial subtraction splits the affected entities.
      const auto prior = expanded(g);
      const bool explicitHit = edges.intersects(hit.edges) ||
                               faces.intersects(hit.faces) ||
                               cells.intersects(hit.cells);
      edges.subtract(hit.edges);
      faces.subtract(hit.faces);
      cells.subtract(hit.cells);
      if (!explicitHit) {
        const auto removed = hit.expanded(g);
        for (int id : faces.values())
          if (SeedSelection{{}, {id}, {}}.expanded(g).intersects(removed))
            faces.remove(id);
        for (int id : cells.values())
          if (g.regionEdges(id).intersects(removed))
            cells.remove(id);
        edges.clear();
        edges = prior - removed - expanded(g);
      }
    } else if (mods & Qt::ShiftModifier) {
      edges.unite(hit.edges);
      faces.unite(hit.faces);
      cells.unite(hit.cells);
    } else {
      *this = hit;
    }
  }
  static QStringList tags(const QSet<int> &ids) {
    auto sorted = ids.values();
    std::sort(sorted.begin(), sorted.end());
    QStringList values;
    for (int id : sorted)
      values << QString::number(id);
    return values;
  }
  QVariantMap data(const Geometry &g, const QString &part,
                   const QString &feature, const QMap<int, bool> &end) const {
    QSet<int> reversed;
    const auto resolved = expanded(g);
    for (int id : resolved)
      if (end.value(id))
        reversed.insert(id);
    return {{"type", "MeshSeedSet"},
            {"geometry_key", g.key},
            {"part_id", part},
            {"feature_id", feature},
            {"edges", tags(edges)},
            {"faces", tags(faces)},
            {"cells", tags(cells)},
            {"resolved_edges", tags(resolved)},
            {"end_picks", tags(reversed)}};
  }
  bool restore(const QVariantMap &p, const Geometry &g, const QString &part,
               const QString &feature, QMap<int, bool> &end) {
    if (p.value("type") != "MeshSeedSet" || p.value("geometry_key") != g.key ||
        p.value("part_id").toString() != part ||
        p.value("feature_id").toString() != feature)
      return false;
    auto read = [&](const QString &key, const auto &entities, QSet<int> &ids) {
      const auto values = p.value(key).toStringList();
      if (!p.contains(key) || (!p.value(key).canConvert<QStringList>()))
        return false;
      for (const auto &s : values) {
        const int id = s.toInt();
        if (id <= 0 || !entities.contains(id) || ids.contains(id))
          return false;
        ids.insert(id);
      }
      return true;
    };
    SeedSelection candidate;
    QSet<int> reversed;
    if (!read("edges", g.edges, candidate.edges) ||
        !read("faces", g.faces, candidate.faces) ||
        !read("cells", g.regions, candidate.cells) ||
        (!candidate.cells.empty() && g.dim != 3))
      return false;
    const auto ids = candidate.expanded(g);
    if (ids.isEmpty() ||
        tags(ids) != p.value("resolved_edges").toStringList() ||
        !read("end_picks", ids, reversed))
      return false;
    *this = candidate;
    end.clear();
    for (int e : reversed)
      end[e] = true;
    return true;
  }
};
} // namespace gmp::mesh_ui
