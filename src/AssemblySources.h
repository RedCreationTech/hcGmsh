#pragma once
#include "gmp/ProjectStore.h"
#include <QSet>

namespace gmp {
inline void assemblySourceRegions(QVariantMap &d, const QVariantMap &part) {
  const int dim = part.value("region_dim", 3).toInt();
  d["source_dim"] = dim;
  d["source_regions"] = part.value(dim == 3 ? "cell_groups" : "region_groups");
  d["source_shells"] = dim == 3 ? part.value("shell_groups") : QVariant{};
}

// Resolve a mixed geometry set to dimension-specific Gmsh physical groups.
// The persisted set remains a single selection in the model tree.
inline QVariantList assemblyGroupSpecs(const QVariantMap &fields) {
  if (!fields.contains("regions_by_dim"))
    return {fields};
  QVariantList groups;
  const auto byDim = fields.value("regions_by_dim").toMap();
  static const QStringList suffixes{"_vertices", "_edges", "_faces", "_cells"};
  for (int dim : {3, 2, 1, 0}) {
    if (!byDim.contains(QString::number(dim)))
      continue;
    auto group = fields;
    auto members = byDim.value(QString::number(dim)).toMap();
    group.remove("regions_by_dim");
    group["group_dim"] = dim;
    group["instance_ids"] = members.keys();
    group["instance_regions"] = members;
    group["name"] = fields.value("name").toString() + suffixes.at(dim);
    groups << group;
  }
  return groups;
}

// Expand only live models. A missing child or a cycle invalidates the whole
// reference. Siblings can legally reuse the same model.
inline QVariantList assemblyComponents(const QMap<QString, ProjectData> &models,
                                       const QVariantMap &instance,
                                       QSet<QString> ancestors = {}) {
  auto model = models.constFind(instance.value("model").toString());
  const QString workspace = instance.value("model_workspace").toString();
  if (!workspace.isEmpty()) {
    model = models.cbegin();
    while (model != models.cend() && model->workspace_id != workspace)
      ++model;
  }
  if (model == models.cend() || ancestors.contains(model.key()))
    return {};
  ancestors.insert(model.key());
  QMap<QString, ProjectModelEntry> parts;
  for (const auto &e : model->model_entries)
    if (e.kind == "Parts")
      parts[e.name] = e;
  QVariantList components;
  for (const auto &e : model->model_entries) {
    if (e.kind != "Assembly" || !e.params.value("visible", true).toBool())
      continue;
    if (e.params.value("type") == "ModelInstance") {
      const auto children = assemblyComponents(models, e.params, ancestors);
      if (children.isEmpty())
        return {};
      for (const auto &child : children) {
        auto leaf = child.toMap();
        // Retain the ordered transforms. Non-uniform scales followed by
        // rotations cannot in general be folded back into one Euler pose.
        auto chain = leaf.value("parent_poses").toList();
        chain.append(e.params);
        leaf["parent_poses"] = chain;
        leaf["component_path"] = e.id + "/" + leaf["component_path"].toString();
        leaf["name"] = e.name + "." + leaf.value("name").toString();
        components.append(leaf);
      }
      continue;
    }
    auto d = e.params;
    d.remove("parent_poses");
    const auto part = parts.value(d.value("part").toString());
    d["source_path"] = part.params.value("brep").toString();
    d["component_path"] = e.id + "/" + part.id;
    assemblySourceRegions(d, part.params);
    // A single-region part can regenerate with a new generated Cell_* name.
    // Keep the stable instance and part IDs, and verify cardinality at build.
    if (d["source_regions"].toString().simplified().count(' ') == 0)
      d["source_regions"] = "whole";
    if (d.value("source_path").toString().isEmpty())
      return {};
    d["name"] = e.name;
    components << d;
  }
  return components;
}
} // namespace gmp
