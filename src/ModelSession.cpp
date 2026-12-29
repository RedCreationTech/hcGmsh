#include "gmp/ThermalPrism.h"
#include "gmp/ModelSession.h"
#include "ContactProperties.h"

#include <algorithm>
#include <QSet>
#include <QUuid>

#include "gmp/DependencyGraph.h"
#include "gmp/PropertyBag.h"

namespace gmp {
using namespace core;
namespace {

QString uuid() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

bool geometry(const QString& kind) {
  static const QSet<QString> sources{"Parts", "Features", "Sketches", "Datums",
                                     "Assembly", "Selections"};
  return sources.contains(kind);
}

QStringList downstream(const QString& kind, bool native) {
  static const DependencyGraph graph = [] {
    DependencyGraph result;
    for (const auto& edge : legacy_stale_rule_edges())
      result.addDependency(edge.first, edge.second);
    return result;
  }();
  auto targets = graph.markStaleFrom(kind);
  if (native) {
    targets.removeAll("Jobs");
    if (!geometry(kind)) targets.removeAll("Mesh");
  }
  return targets;
}

// Only declared symbolic references are rewritten. Never substitute inside
// expressions, paths, or unrelated parameters with the same string value.
struct Reference { const char* source; const char* target; const char* key; };
const Reference references[] = {
    {"Materials", "Sections", "material"}, {"Parts", "Assembly", "part"},
    {"Parts", "Features", "part"}, {"Features", "Parts", "feature"},
    {"Features", "Features", "parent_feature"}, {"Sketches", "Features", "sketch"},
    {"Sketches", "Features", "path_sketch"}, {"Sketches", "Parts", "sketch"}, {"Functions", "BC", "function"},
    {"Functions", "Loads", "function"}, {"Variables", "BC", "variable"},
    {"Variables", "Loads", "variable"}, {"Variables", "Materials", "temperature"},
    {"Variables", "VectorPostprocessors", "variable"},
    {"Variables", "Outputs", "variable"}, {"Sections", "Materials", "region_section"},
    {"Assembly", "Selections", "instance"}, {"Variables", "Outputs", "hist_disp_variable"}};

}  // namespace

ModelSession::ModelSession() { reset(); }

void ModelSession::reset(const QVariantMap& metadata, bool legacy) {
  session_ = uuid();
  native_ = !legacy;
  project_ = metadata.value("project_uuid").toString();
  if (project_.isEmpty()) project_ = uuid();
  revision_ = metadata.value("model_revision").toLongLong();
  geometry_revision_ = 0;
}

QVariantMap ModelSession::metadata() const {
  if (!native_) return {};
  return {{"version", 1}, {"project_uuid", project_}, {"model_revision", revision_}};
}

QString ModelSession::mesh_token() const {
  return session_ + "/" + QString::number(geometry_revision_);
}

QString ModelSession::guard(const QString& session, const QString& project,
                            qint64 revision, bool editor_busy) const {
  if (session != session_ || project != project_) return "SESSION_MISMATCH";
  if (revision != revision_) return "REVISION_CONFLICT";
  if (editor_busy) return "EDITOR_BUSY";
  return {};
}

ModelChange ModelSession::apply(ProjectDocument& doc, TransactionManager& tx,
                                const QList<ModelEdit>& edits,
                                const ModelValidator& validator, Mode mode,
                                bool dry_run, bool propagate) {
  ModelChange out;
  out.dry_run = dry_run;
  if (edits.isEmpty() || !tx.begin("CAE model edit")) {
    out.code = edits.isEmpty() ? "EMPTY_BATCH" : "TRANSACTION_BUSY";
    return out;
  }
  auto abort = [&](QString code, QString message, QString field = QString()) {
    out.code = code;
    out.error = message;
    out.field = field;
    out.changed.clear();
    out.invalidated.clear();
    out.aliases.clear();
    if (!tx.rollback(&out.error)) out.code = "ROLLBACK_FAILED";
    else out.error = message;
    return out;
  };
  const auto before = edits.size() > 1 ? doc.to_variant_list() : QVariantList{};
  QString error;
  auto execute = [&](std::unique_ptr<Command> command) {
    return tx.execute(std::move(command), &error);
  };
  QSet<QString> sources;
  auto note = [&](const ObjectId& id, const QString& kind) {
    if (!out.changed.contains(id.toString())) out.changed << id.toString();
    sources.insert(kind);
  };

  QList<ModelEdit> journal;
  for (const ModelEdit& edit : edits) {
    // Internal assembly redo must restore the same object ID (sets and
    // subsequent member edits reference it). Normal creates always allocate.
    const bool restore = edit.action == ModelEdit::RestoreAssembly;
    if (restore && (edit.kind != "Assembly" || !edit.id.isValid() ||
                    edit.parent.isValid() || doc.contains(edit.id)))
      return abort("INVALID_RESTORE", "Cannot restore this assembly instance.");
    const bool create = edit.action == ModelEdit::Create || restore;
    ObjectId id = edit.action == ModelEdit::Create ? ObjectId::generate() : edit.id;
    if (!edit.target_alias.isEmpty()) {
      if (create || edit.id.isValid() || !out.aliases.contains(edit.target_alias))
        return abort("UNKNOWN_ALIAS", edit.target_alias);
      id = ObjectId(out.aliases.value(edit.target_alias).toString());
    }
    out.object_id = id.toString();
    const auto* object = doc.object(id);
    if (!create && (!object || !doc.parentOf(id).isValid()))
      return abort("OBJECT_NOT_FOUND", "Expected a non-root object.");
    const QString kind = create ? edit.kind : object->kind();
    const ObjectId parent = create ? (edit.parent.isValid() ? edit.parent : ObjectId::root(kind))
                                   : doc.parentOf(id);
    if (!doc.contains(parent)) return abort("INVALID_PARENT", kind);
    if (edit.action == ModelEdit::ConvertPair) {
      // A contact and a tie live under different roots. Replace the leaf in
      // this transaction, retaining the persistent ID through rollback/redo.
      const auto old = object->properties().to_variant_map();
      const bool toTie = kind == "Interactions" && old.value("type") == "Contact" &&
                         edit.kind == "Constraints" && edit.params.value("type") == "Tie";
      const bool toContact = kind == "Constraints" && old.value("type") == "Tie" &&
                             edit.kind == "Interactions" && edit.params.value("type") == "Contact";
      const auto destination = ObjectId::root(edit.kind);
      const auto title = edit.name.trimmed();
      if ((!toTie && !toContact) || parent != ObjectId::root(kind) ||
          !doc.contains(destination) || !doc.children(id).empty() || title.isEmpty() ||
          old.value("_cae_start", "Initial") != "Initial" ||
          !QStringList{"", "{}"}.contains(old.value("_cae_updates").toString().trimmed()))
        return abort("INVALID_PAIR_CONVERSION", "仅可转换无跨步修改的初始步面接触或绑定");
      for (const auto& sibling : doc.children(destination))
        if (doc.object(sibling)->name() == title)
          return abort("DUPLICATE_NAME", title, "name");
      auto converted = std::make_unique<ProjectObject>(edit.kind, title, id);
      converted->properties() = PropertyBag::from_variant_map(edit.params);
      if (!execute(std::make_unique<DeleteObjectCommand>(doc, id)) ||
          !execute(std::make_unique<CreateObjectCommand>(doc, std::move(converted), destination)))
        return abort("COMMAND_FAILED", error);
      if (on_committed) journal << edit;
      note(id, kind);
      note(id, edit.kind);
      out.structural = true;
      continue;
    }
    const bool rename = edit.action == ModelEdit::Rename || edit.action == ModelEdit::Replace;
    const QString name = (create || rename) ? edit.name.trimmed() : object->name();
    if (on_committed) {
      ModelEdit event = edit;
      event.kind = kind;
      event.parent = parent;
      event.id = id;
      event.name = name;
      if (create || edit.action == ModelEdit::Remove || edit.action == ModelEdit::MoveStep)
        journal << event;
      if (rename && name != object->name()) {
        event.action = ModelEdit::Rename;
        journal << event;
      }
      if (edit.action == ModelEdit::Patch || edit.action == ModelEdit::Replace) {
        event.action = ModelEdit::Patch;
        const auto old = object->properties().to_variant_map();
        for (auto it = event.params.begin(); it != event.params.end();) {
          if (old.value(it.key()) == it.value()) it = event.params.erase(it);
          else ++it;
        }
        if (!event.params.isEmpty()) journal << event;
      }
    }
    if (create || rename) {
      if (name.isEmpty()) return abort("INVALID_FIELD", "Name is required.", "name");
      for (const auto& sibling : doc.children(parent)) {
        if (sibling != id && doc.object(sibling)->name() == name)
          return abort("DUPLICATE_NAME", name, "name");
      }
    }
    if (create) {
      auto child = std::make_unique<ProjectObject>(kind, name, id);
      child->properties() = PropertyBag::from_variant_map(edit.params);
      if (!edit.status.isEmpty()) child->setStatusText(edit.status);
      if (!execute(std::make_unique<CreateObjectCommand>(doc, std::move(child), parent, edit.index)))
        return abort("COMMAND_FAILED", error);
      if (!edit.alias.isEmpty()) {
        if (out.aliases.contains(edit.alias)) return abort("DUPLICATE_ALIAS", edit.alias);
        out.aliases.insert(edit.alias, id.toString());
      }
      note(id, kind);
      out.structural = true;
      continue;
    }

    if (edit.action == ModelEdit::MoveStep) {
      // Keep the persistent ID and all propagation references. Both commands
      // participate in the same reversible transaction.
      if (kind != "Steps" || !doc.children(id).empty() || edit.index < 0 ||
          edit.index >= doc.children(parent).size())
        return abort("INVALID_STEP_POSITION", name);
      if (doc.children(parent).indexOf(id) == edit.index) continue;
      auto step = std::make_unique<ProjectObject>(kind, name, id);
      step->properties() = PropertyBag::from_variant_map(object->properties().to_variant_map());
      step->setStatusText(object->statusText());
      if (!execute(std::make_unique<DeleteObjectCommand>(doc, id)) ||
          !execute(std::make_unique<CreateObjectCommand>(doc, std::move(step), parent, edit.index)))
        return abort("COMMAND_FAILED", error);
      note(id, kind);
      out.structural = true;
      continue;
    }
    const bool remove = edit.action == ModelEdit::Remove;
    if (remove || name != object->name()) {
      const QString old_name = object->name();
      for (const auto& entry : model_entries(doc)) {
        const ObjectId target(entry.id);
        if (target == id || !doc.contains(target)) continue;
        auto params = entry.params;
        if (remove && kind == "InteractionProperties" && entry.kind == "Interactions" &&
            contact::references(params, id.toString()))
          return abort("OBJECT_REFERENCED", entry.name + " 正在引用此接触属性", "contact_property_id");
        if (kind == "Materials" && entry.kind == "Sections" && params.contains("plies")) {
          auto plies = params.value("plies").toList();
          for (auto& value : plies) {
            auto ply = value.toMap();
            if (ply.value("material").toString() != old_name) continue;
            if (remove) {
              if (mode == Confirm) out.references << entry.id;
              break;
            }
            ply["material"] = name;
            value = ply;
          }
          params["plies"] = plies;
        }
        if (kind == "Features" && entry.kind == "Features") {
          auto parents = params.value("additional_parents").toStringList();
          if (parents.contains(old_name)) {
            if (remove) {
              if (mode == Confirm) out.references << entry.id;
            } else {
              parents.replace(parents.indexOf(old_name), name);
              params.insert("additional_parents", parents);
            }
          }
        }
        for (const auto& ref : references) {
          if (kind != ref.source || entry.kind != ref.target ||
              params.value(ref.key).toString() != old_name) continue;
          if (!remove) {
            params.insert(ref.key, name);
          } else if (kind == "Parts" && entry.kind == "Features") {
            if (!execute(std::make_unique<DeleteObjectCommand>(doc, target)))
              return abort("COMMAND_FAILED", error);
            note(target, entry.kind);
          } else if (kind == "Features" && entry.kind == "Parts") {
            for (const auto* key : {"feature", "gmsh_volume_tag", "gmsh_volume_tags", "brep", "mesh"})
              params.remove(key);
          } else if (mode == Confirm) {
            out.references << entry.id;
          } else if (kind == "Parts" && entry.kind == "Assembly") {
            if (!execute(std::make_unique<SetStatusCommand>(doc, target, "Invalid")))
              return abort("COMMAND_FAILED", error);
            note(target, entry.kind);
          }
        }
        if (params != entry.params) {
          if (!execute(std::make_unique<SetPropertiesCommand>(doc, target, params)))
            return abort("COMMAND_FAILED", error);
          note(target, entry.kind);
        }
      }
      if (!out.references.isEmpty())
        return abort("OBJECT_REFERENCED", "Remove dependent references first.");
      if (remove) {
        if (!execute(std::make_unique<DeleteObjectCommand>(doc, id)))
          return abort("COMMAND_FAILED", error);
        out.structural = true;
      } else if (!execute(std::make_unique<RenameObjectCommand>(doc, id, name))) {
        return abort("COMMAND_FAILED", error);
      }
      note(id, kind);
    }
    if (edit.action == ModelEdit::Patch || edit.action == ModelEdit::Replace) {
      auto params = object->properties().to_variant_map();
      if (edit.action == ModelEdit::Patch) params.insert(edit.params);
      else params = edit.params;
      const auto original = object->properties().to_variant_map();
      if (kind == "Assembly" && original.value("locked").toBool() &&
          params.value("locked", true).toBool()) {
        for (const auto& key : original.keys() + params.keys()) {
          if ((key.startsWith("translate_") || key.startsWith("rotate_") ||
               key.startsWith("scale_") || key == "mirror_x" || key == "part" ||
               key == "model" || key == "model_workspace") &&
              params.value(key) != original.value(key))
            return abort("INSTANCE_LOCKED", "请先解锁实例位置");
        }
      }
      if (params != original) {
        if (!execute(std::make_unique<SetPropertiesCommand>(doc, id, params)))
          return abort("COMMAND_FAILED", error);
        // Orphan mesh assignments live on the part but change only the
        // material projection. Preserve the mesh and invalidate derived inputs.
        const bool assignment =
            kind == "Parts" && original.value("type") == "OrphanMesh" &&
            edit.action == ModelEdit::Patch && edit.params.size() == 1 &&
            edit.params.contains("section_assignments");
        // Reordering orphan shell connectivity updates its Mesh object in
        // the same transaction. Invalidate inputs, not that new mesh.
        const bool shellFlip = kind == "Parts" && original.value("type") == "OrphanMesh" &&
            edit.action == ModelEdit::Patch && edit.params.size() == 2 &&
            edit.params.contains("mesh") &&
            edit.params.contains("shell_normal_reversed") &&
            std::any_of(edits.cbegin(), edits.cend(), [&](const ModelEdit& other) {
              if (other.action != ModelEdit::Patch || other.kind != "Mesh" ||
                  !other.params.contains("inp_mesh_hash") ||
                  other.params.value("path") != edit.params.value("mesh"))
                return false;
              // The maximum dimension is 3 for a shell on a solid mesh.
              // Check the actual paired mesh, not the part dimension.
              const auto* mesh = doc.object(other.id);
              if (!mesh || mesh->kind() != "Mesh") return false;
              const auto data = mesh->properties().to_variant_map();
              return !data.value("inp_shell_types").toString().isEmpty() &&
                  (data.value("path") == original.value("mesh") ||
                   data.value("path") == other.params.value("path"));
            });
        note(id, assignment || shellFlip ? QString("Sections") : kind);
      }
    }
  }

  if (edits.size() > 1 && doc.to_variant_list() == before) {
    out.changed.clear();
    out.aliases.clear();
    sources.clear();
  }
  if (mode == Confirm) {
    const auto fields = validator.field_context(model_entries(doc));
    for (const auto& key : out.changed) {
      const auto* object = doc.object(ObjectId(key));
      if (!object) continue;
      const auto errors = fields.validate(object->kind(), object->properties().to_variant_map());
      if (!errors.isEmpty()) {
        out.object_id = key;
        const auto reason = errors.first();
        return abort(field_issue_code(reason),
                     reason, reason.section(' ', 0, 0));
      }
    }
  }

  bool model_changed = false;
  bool geometry_changed = false;
  QSet<QString> targets;
  for (const auto& source : sources) {
    if (source != "Jobs" && source != "Results" && source != "Input Cases" && source != "Mesh")
      model_changed = true;
    geometry_changed |= geometry(source);
    if (propagate) {
      for (const auto& kind : downstream(source, native_)) targets.insert(kind);
    }
  }
  // The prism instance references a live part, never a baked BREP.
  if (targets.contains("Assembly") && !ThermalPrism::geometry(model_entries(doc)).isEmpty())
    targets.remove("Assembly");
  if (!targets.isEmpty()) {
    for (const auto& entry : model_entries(doc)) {
      if (!targets.contains(entry.kind)) continue;
      const QString state = (entry.status.isEmpty() ? entry.params.value("status").toString()
                                                    : entry.status).toLower();
      if (state == "stale" || state == "invalid" || state.contains("run") ||
          state.contains("queue") || state.contains("submit")) continue;
      if (!execute(std::make_unique<SetStatusCommand>(doc, ObjectId(entry.id), "Stale")))
        return abort("COMMAND_FAILED", error);
      out.invalidated << entry.id;
    }
  }
  if (dry_run || out.changed.isEmpty()) {
    if (!tx.rollback(&out.error)) { out.code = "ROLLBACK_FAILED"; return out; }
  } else {
    if (!tx.commit()) return abort("COMMAND_FAILED", "Cannot commit batch.");
    if (model_changed) ++revision_;
    if (geometry_changed) ++geometry_revision_;
    if (on_committed) on_committed(journal);
  }
  out.ok = true;
  return out;
}

}  // namespace gmp
