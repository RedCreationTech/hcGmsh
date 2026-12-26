#pragma once
#include "gmp/ProjectStore.h"
#include <QSet>

namespace gmp {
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
  QMap<QString, QString> parts;
  for (const auto &e : model->model_entries)
    if (e.kind == "Parts")
      parts[e.name] = e.params.value("brep").toString();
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
        leaf["name"] = e.name + "." + leaf.value("name").toString();
        components.append(leaf);
      }
      continue;
    }
    auto d = e.params;
    d.remove("parent_poses");
    d["source_path"] = parts.value(d.value("part").toString());
    if (d.value("source_path").toString().isEmpty())
      return {};
    d["name"] = e.name;
    components << d;
  }
  return components;
}
} // namespace gmp
