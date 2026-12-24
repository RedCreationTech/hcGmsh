#pragma once
#include "gmp/ProjectStore.h"

namespace gmp {
// Resolve a one-level model instance from the other model's live assembly.
// Never substitute a similarly named part in the current model.
inline QVariantList assemblyComponents(const QMap<QString, ProjectData> &models,
                                       const QVariantMap &instance) {
  auto model = models.constFind(instance.value("model").toString());
  const QString workspace = instance.value("model_workspace").toString();
  if (!workspace.isEmpty()) {
    model = models.cbegin();
    while (model != models.cend() && model->workspace_id != workspace)
      ++model;
  }
  if (model == models.cend())
    return {};
  QMap<QString, QString> parts;
  for (const auto &e : model->model_entries)
    if (e.kind == "Parts")
      parts[e.name] = e.params.value("brep").toString();
  QVariantList components;
  for (const auto &e : model->model_entries) {
    if (e.kind != "Assembly" || !e.params.value("visible", true).toBool())
      continue;
    if (e.params.value("type") == "ModelInstance")
      return {};
    auto d = e.params;
    d["source_path"] = parts.value(d.value("part").toString());
    d["name"] = e.name;
    components << d;
  }
  return components;
}
} // namespace gmp
