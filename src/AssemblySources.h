#pragma once
#include "gmp/ProjectStore.h"
#include <QSet>

namespace gmp {
inline bool isAssemblyRegion(const QVariantMap &params) {
  return params.value("type") == "InstanceSet" ||
         params.value("type") == "InstanceSurface";
}
// The side is relative to the source face, independent of the current
// camera and the temporary brown/purple colors used during editing.
inline QString surfaceSummary(const QVariantMap &params) {
  int total = 0, front = 0, back = 0, both = 0, missing = 0;
  const auto members = params.value("instance_regions").toMap();
  const auto sides = params.value("surface_sides").toMap();
  for (auto it = members.cbegin(); it != members.cend(); ++it) {
    const auto byFace = sides.value(it.key()).toMap();
    for (const auto &key : it.value().toStringList()) {
      ++total;
      if (!key.contains("@shell:") && !key.contains("@inner:"))
        continue;
      const auto side = byFace.value(key).toString();
      if (side == "Front")
        ++front;
      else if (side == "Back")
        ++back;
      else if (side == "Both" && key.contains("@shell:"))
        ++both;
      else
        ++missing;
    }
  }
  QString result = QString("几何表面 · %1 个面").arg(total);
  if (front || back || both)
    result += QString(" · 源面正侧 %1，反侧 %2，双侧 %3")
                  .arg(front)
                  .arg(back)
                  .arg(both);
  int exterior = total - front - back - both - missing;
  if (exterior && exterior != total)
    result += QString(" · 实体外表面 %1").arg(exterior);
  if (missing)
    result += QString(" · %1 个面需重新选侧").arg(missing);
  return result;
}
// The initial model uses the project directory and has no workspace UUID.
// Use one lookup key for its local sets, nested sets and assembly builder,
// without changing its workspace or paths on disk.
inline QString assemblyModelSource(const QVariantMap &instance) {
  auto workspace = instance.value("model_workspace").toString();
  const auto name = instance.value("model").toString();
  if (workspace.isEmpty() && !name.isEmpty())
    workspace = "@model:" + name;
  return workspace;
}
inline void assemblySourceRegions(QVariantMap &d, const QVariantMap &part) {
  const int dim = part.value("region_dim", 3).toInt();
  d["source_dim"] = dim;
  d["source_regions"] = part.value(dim == 3 ? "cell_groups" : "region_groups");
  d["source_shells"] = dim == 3 ? part.value("shell_groups") : QVariant{};
  d["source_shell_faces"] = dim == 3 ? part.value("shell_face_groups") : QVariant{};
  // Preserve the effective assignment per piece in source coordinates.
  // A later assignment wins. Suppression reveals the preceding one.
  QVariantMap assignments;
  for (const auto &item : part.value("section_assignments").toList()) {
    const auto a = item.toMap();
    if (a.contains("shell_ref") && !a.value("suppressed").toBool())
      assignments[a.value("region").toString()] = a;
  }
  d["source_shell_sections"] = assignments;
}

// One physical region includes the same face on every visible copy of
// the source part. Bind through the assembly boundary resolver so changed
// or ambiguous faces fail explicitly rather than moving to a sibling.
inline QVariantList shellSectionGroups(const QVariantList &instances) {
  QMap<QString, QVariantMap> groups;
  for (const auto &v : instances) {
    const auto spec = v.toMap();
    if (!spec.value("visible", true).toBool())
      continue;
    const bool nested = spec.value("type") == "ModelInstance";
    const auto id = spec.value("instance_id").toString();
    const auto source = spec.value(nested ? "model_workspace" : "source_id");
    const auto leaves =
        nested ? spec.value("components").toList() : QVariantList{spec};
    for (const auto &leaf : leaves) {
      const auto part = leaf.toMap();
      const auto assignments = part.value("source_shell_sections").toMap();
      const auto path = part.value("component_path").toString();
      for (auto it = assignments.cbegin(); it != assignments.cend(); ++it) {
        const auto a = it.value().toMap();
        auto ref = a.value("shell_ref").toString();
        auto &g = groups[it.key()];
        if (g.isEmpty()) {
          g["name"] = it.key();
          g["group_dim"] = 2;
          g["section_id"] = a.value("section_id");
          g["shell_ref"] = ref;
        }
        if (!ref.startsWith("@boundary:2:") || !ref.contains("@shell:") ||
            ref.contains("@component:") || (nested && path.isEmpty()) ||
            g["section_id"] != a.value("section_id") || g["shell_ref"] != ref)
          g["inheritance_error"] = "壳片指派冲突，请复核源截面与几何";
        if (nested)
          ref += "@component:" + path;
        auto members = g.value("instance_regions").toMap();
        auto refs = members.value(id).toStringList();
        refs.append(ref);
        members[id] = refs;
        auto owners = g.value("region_parts").toMap();
        owners[id] = source;
        g["instance_regions"] = members;
        g["instance_ids"] = members.keys();
        g["region_parts"] = owners;
      }
    }
  }
  QVariantList result;
  for (const auto &group : groups)
    result << group;
  return result;
}

// Resolve a mixed geometry set to dimension-specific Gmsh physical groups.
// The persisted set remains a single selection in the model tree.
inline QVariantList assemblyGroupSpecs(const QVariantMap &fields) {
  if (fields.value("type") == "InstanceSurface") {
    const auto members = fields.value("instance_regions").toMap();
    auto sides = fields.value("surface_sides").toMap();
    bool valid = true;
    for (auto it = members.cbegin(); it != members.cend(); ++it) {
      auto byFace = sides.take(it.key()).toMap();
      for (const auto &ref : it.value().toStringList()) {
        const bool shell = ref.contains("@shell:");
        if (!shell && !ref.contains("@inner:"))
          continue;
        const auto side = byFace.take(ref).toString();
        if (side != "Front" && side != "Back" && !(side == "Both" && shell))
          valid = false;
      }
      if (!byFace.isEmpty())
        valid = false;
    }
    if (!valid || !sides.isEmpty()) {
      auto invalid = fields;
      invalid["inheritance_error"] = fields.value("name").toString() +
                                     " · 面与选侧记录不匹配，请重新编辑表面";
      return {invalid};
    }
  }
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

// An inherited set is a read-only projection. Its identity belongs to the
// source model. Keep display paths and stable component paths separate.
struct InheritedAssemblySet {
  QString model;
  QStringList path;
  QString prefix;
  ProjectModelEntry entry;
  QMap<QString, QString> owners;
};

// Expand only live models. A missing child or a cycle invalidates the whole
// reference. Siblings can legally reuse the same model.
inline QVariantList
assemblyComponents(const QMap<QString, ProjectData> &models,
                   const QVariantMap &instance, QSet<QString> ancestors = {},
                   QList<InheritedAssemblySet> *sets = nullptr) {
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
  QMap<QString, QString> owners;
  QList<InheritedAssemblySet> inherited;
  for (const auto &e : model->model_entries) {
    if (e.kind != "Assembly" || !e.params.value("visible", true).toBool())
      continue;
    if (e.params.value("type") == "ModelInstance") {
      QList<InheritedAssemblySet> nested;
      const auto children = assemblyComponents(models, e.params, ancestors,
                                               sets ? &nested : nullptr);
      owners.insert(e.id, assemblyModelSource(e.params));
      for (auto &selection : nested) {
        selection.path.prepend(e.name);
        selection.prefix.prepend(e.id + "/");
        inherited.append(selection);
      }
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
    owners.insert(e.id, part.id);
    d["original_regions"] = d.value("source_regions");
    // A single-region part can regenerate with a new generated Cell_* name.
    // Keep the stable instance and part IDs, and verify cardinality at build.
    if (d["source_regions"].toString().simplified().count(' ') == 0)
      d["source_regions"] = "whole";
    if (d.value("source_path").toString().isEmpty())
      return {};
    d["name"] = e.name;
    components << d;
  }
  if (sets) {
    for (const auto &e : model->model_entries)
      if (e.kind == "Selections" && isAssemblyRegion(e.params))
        inherited.append(InheritedAssemblySet{model.key(), {}, {}, e, owners});
    sets->append(inherited);
  }
  return components;
}
// Resolve each inherited member through the same leaf paths used by picking.
// Never insert editable duplicates into the active document.
inline QVariantList
inheritedAssemblyGroups(const QVariantMap &instance,
                        const QList<InheritedAssemblySet> &sets) {
  QVariantList groups;
  const auto outer = instance.value("instance_id").toString();
  const auto source = instance.value("model_workspace").toString();
  // Index each leaf at each assembly level. A large whole-assembly set
  // should not rescan every sibling for each of its members.
  QMap<QString, QVariantList> descendants;
  if (sets.isEmpty())
    return groups;
  for (const auto &component : instance.value("components").toList()) {
    const auto path = component.toMap().value("component_path").toString();
    for (auto end = path.indexOf('/'); end >= 0;
         end = path.indexOf('/', end + 1))
      descendants[path.left(end + 1)].append(component);
  }
  for (const auto &set : sets) {
    auto fields = set.entry.params;
    auto names = set.path;
    names.prepend(instance.value("name").toString());
    names.append(set.entry.name);
    fields["name"] = names.join('.');
    for (const auto &group : assemblyGroupSpecs(fields)) {
      auto spec = group.toMap();
      const int dim = spec.value("group_dim").toInt();
      const auto local = spec.value("instance_regions").toMap();
      QStringList keys;
      QVariantMap sides;
      bool valid = true;
      for (const auto &member : spec.value("instance_ids").toStringList()) {
        const auto prefix = set.prefix + member + "/";
        const auto owner = set.owners.value(member);
        const auto refs = local.value(member).toStringList();
        const bool whole = !spec.contains("instance_regions");
        if (!set.owners.contains(member) ||
            (!whole &&
             (refs.empty() || owner.isEmpty() ||
              spec.value("region_parts").toMap().value(member).toString() !=
                  owner))) {
          valid = false;
          break;
        }
        int added = 0;
        for (const auto &component : descendants.value(prefix)) {
          const auto leaf = component.toMap();
          const auto path = leaf.value("component_path").toString();
          const auto names = leaf.value(dim == leaf.value("source_dim").toInt()
                                            ? "source_regions"
                                            : "source_shells")
                                 .toString()
                                 .split(' ', Qt::SkipEmptyParts);
          if (whole) {
            for (const auto &name : names) {
              keys << path + "/" + name;
              ++added;
            }
            continue;
          }
          const bool direct = path == prefix + owner;
          for (auto ref : refs) {
            if (ref.startsWith("@boundary:")) {
              // Only prefix a nested reference if it names this exact leaf.
              if (direct
                      ? ref.contains("@component:")
                      : !ref.endsWith("@component:" + path.mid(prefix.size())))
                continue;
              keys << ref.section("@component:", 0, 0) + "@component:" + path;
              if (ref.contains("@shell:") || ref.contains("@inner:")) {
                const auto side = spec.value("surface_sides")
                                      .toMap()
                                      .value(member)
                                      .toMap()
                                      .value(ref)
                                      .toString();
                sides[keys.last()] = side;
              }
            } else {
              if (!direct) {
                if (!ref.startsWith(path.mid(prefix.size()) + "/"))
                  continue;
                ref.remove(0, path.size() - prefix.size() + 1);
              } else if (names == QStringList{"whole"} &&
                         ref.section("@cell:", 0, 0) ==
                             leaf.value("original_regions")
                                 .toString()
                                 .trimmed()) {
                ref.replace(0, ref.section("@cell:", 0, 0).size(), "whole");
              }
              keys << path + "/" + ref;
            }
            ++added;
          }
        }
        if (whole ? !added : added != refs.size())
          valid = false;
      }
      if (!valid || keys.empty())
        spec["inheritance_error"] =
            "引用集的源区域已失效，请检查源模型 " + set.model;
      spec["instance_ids"] = QStringList{outer};
      spec["region_parts"] = QVariantMap{{outer, source}};
      spec["instance_regions"] = QVariantMap{{outer, keys}};
      if (spec.contains("surface_sides"))
        spec["surface_sides"] = QVariantMap{{outer, sides}};
      groups << spec;
    }
  }
  return groups;
}
} // namespace gmp
