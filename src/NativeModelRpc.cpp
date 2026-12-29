#include "ContactProperties.h"
#include "McpProjectFiles.h"
#include "McpSketchEdit.h"
#include "gmp/SketchSolver.h"
#include "SketchJunctions.h"
#include "gmp/GmshPanel.h"
#include "gmp/MainWindow.h"
#include "gmp/MoosePanel.h"
#include "gmp/PropertyBag.h"
#include "gmp/ThermalPrism.h"
#include "gmp/VtkViewer.h"
#include <QDir>
#include <QDockWidget>
#include <QFileInfo>
#include <QTabBar>

#include <QAction>
#include <QApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTreeWidget>

#include "gmp/ModelTreeAdapter.h"
#include "gmp/PropertyEditor.h"

namespace gmp {
namespace {

// This is the protocol's writable surface, not a second set of CAE validation
// rules. File paths, generated objects and job/status fields are never writable.
const QMap<QString, QStringList> writable = {
    {"Parts", {"length", "width", "height", "mesh_size"}},
    {"Materials", {"type", "region_section", "block", "youngs_modulus", "poissons_ratio",
                   "temperature", "stress_free_temperature", "thermal_expansion_coeff",
                   "eigenstrain_name", "prop_names", "prop_values", "thermal_conductivity",
                   "specific_heat"}},
    {"Sections", {"type", "material", "block"}},
    {"Variables", {"role", "order", "family", "initial_condition"}},
    {"Functions", {"type", "expression", "x", "y"}},
    {"BC", {"type", "variable", "boundary", "value", "function"}},
    {"Steps", {"type", "solve_type", "dt", "end_time", "nl_abs_tol", "nl_rel_tol"}},
    {"Physics", {"action", "block", "strain", "add_variables",
                 "automatic_eigenstrain_names", "generate_output"}},
    {"Outputs", {"type", "role", "variable", "boundary", "block", "execute_on", "output_exodus", "output_csv", "field_outputs"}}};

QJsonObject failure(const QString& code, const QString& message = {},
                    const QString& field = {}) {
  return {{"ok", false}, {"code", code}, {"error", message.isEmpty() ? code : message},
          {"field", field}};
}
}  // namespace

QJsonObject MainWindow::native_model_rpc(const QString& method, const QJsonObject& params) {
  if (!model_tree_adapter_ || teardown_) return failure("GUI_REQUIRED");
  const bool writable_session = allow_model_writes_ && allow_model_writes_->isChecked();
  const bool busy = active_sketch_doc_ || floating_property_form_ ||
                    QApplication::activeModalWidget() ||
                    active_ui_context_.mesh_running || suppress_dirty_ ||
                    transaction_manager_.inTransaction();
  auto state = [&]() {
    return QJsonObject{{"ok", true}, {"scope", "active_document"},
                       {"project_uuid", model_session_.project_uuid()},
                       {"session_id", model_session_.session_id()},
                       {"model_revision", model_session_.revision()},
                       {"profile", application_profile_.value("id").toString()},
                       {"model_name", active_model_name_},
                       {"model_attributes", QJsonObject::fromVariantMap(model_attributes_)},
                       {"project_path", project_path_}, {"dirty", project_dirty_},
                       {"legacy", !model_session_.native()}, {"editor_busy", busy},
                       {"write_enabled", allow_model_writes_ && allow_model_writes_->isChecked()}};
  };
  if (method == "cae_session_get") {
    auto result = state();
    QJsonObject fields;
    for (auto it = writable.begin(); it != writable.end(); ++it)
      fields.insert(it.key(), QJsonArray::fromStringList(it.value()));
    result.insert("writable_fields", fields);
    result.insert(
        "capabilities",
        QJsonArray{"cae_session_get", "cae_model_read", "cae_model_apply",
                   "cae_project_create", "cae_project_save_as",
                   "cae_sketch_draw", "cae_part_extrude", "cae_sketch_edit",
                   "cae_part_faces", "cae_part_machine", "cae_part_revolve",
                   "cae_part_sweep", "cae_thermal_prism",
                   "cae_mesh_generate", "cae_input"});
    return result;
  }
  const QString session = params.value("session_id").toString();
  const QString project = params.value("project_uuid").toString();
  if (session != model_session_.session_id() ||
      project != model_session_.project_uuid())
    return failure("SESSION_MISMATCH");

  auto partGeometry = [&](const SketchDocument *doc) {
    if (!part_geometry_)
      return failure("GUI_REQUIRED");
    const auto id = params["part_id"].toString();
    auto item = model_tree_adapter_->item_for_id(core::ObjectId(id));
    if (id.isEmpty() || !item || item->parent() != find_root_item("Parts"))
      return failure("OBJECT_NOT_FOUND", "请选择当前模型的部件", "part_id");
    return part_geometry_(item, params, doc);
  };
  if (method == "cae_part_faces") {
    for (const auto &key : params.keys())
      if (!QStringList{"session_id", "project_uuid", "part_id", "offset", "limit", "material_probe"}.contains(key))
        return failure("UNSUPPORTED_FIELD", key, key);
    auto result = partGeometry(nullptr);
    result["model_revision"] = model_session_.revision();
    return result;
  }

  if (method == "cae_model_read") {
    auto result = state();
    QJsonArray objects;
    const QString kind = params.value("kind").toString();
    const QString id = params.value("object_id").toString();
    const auto entries = collect_model_entries();
    const auto properties = contact::index(entries);
    for (const auto &entry : entries) {
      if ((!id.isEmpty() && entry.id != id) ||
          (!kind.isEmpty() && entry.kind != kind))
        continue;
      QJsonObject object{{"object_id", entry.id},
                         {"kind", entry.kind},
                         {"name", entry.name},
                         {"status", entry.status},
                         {"parent_id", entry.parent_id},
                         {"params", QJsonObject::fromVariantMap(entry.params)}};
      const auto ref = entry.params.value("contact_property_id").toString();
      if (entry.kind == "Interactions" && !ref.isEmpty()) {
        auto pair = entry.params;
        if (contact::resolve(pair, properties)) {
          pair["contact_property_id"] = ref;
          pair["contact_property_name"] = properties.value(ref).name;
          object["params"] = QJsonObject::fromVariantMap(pair);
        } else {
          object["contact_property_error"] = "INVALID_CONTACT_PROPERTY";
        }
      }
      if (!id.isEmpty() && entry.kind == "Sketches") {
        SketchDocument doc;
        if (doc.from_yaml_string(entry.params.value("data").toString()))
          object["sketch"] = mcp_sketch::describe(doc);
      }
      objects.append(object);
    }
    if (!id.isEmpty() && objects.isEmpty())
      return failure("OBJECT_NOT_FOUND");
    result.insert("objects", objects);
    result.insert("diagnostics",
                  QJsonArray::fromVariantList(collect_workflow_issues()));
    return result;
  }

  if (!writable_session)
    return failure("READ_ONLY", "Enable Tools > Allow local MCP model edits.");
  const QString request = params.value("request_id").toString().trimmed();
  const auto revision = params.value("expected_revision");
  const auto operations = params.value("operations").toArray();
  const bool editSketch = method == "cae_sketch_edit";
  const bool turn = method == "cae_part_revolve";
  const bool sweep = method == "cae_part_sweep";
  const bool baseSolid = method == "cae_part_extrude" || turn || sweep;
  const QString parameter = turn ? "angle_deg" : sweep ? "path_id" : "depth";
  const bool regenerate = editSketch && params["regenerate"].toBool();
  if (editSketch && params.contains("regenerate") && !params["regenerate"].isBool())
    return failure("INVALID_FIELD", "regenerate 须为布尔值", "regenerate");
  QStringList keepChanges;
  if (editSketch && params.contains("keep_changes_for")) {
    const auto ids = params["keep_changes_for"].toArray();
    if (!regenerate || ids.empty())
      return failure("INVALID_FIELD", "保留更改需要重建和完整的特征编号列表", "keep_changes_for");
    for (const auto &value : ids) {
      const auto id = value.toString();
      if (id.trimmed().isEmpty() || keepChanges.contains(id))
        return failure("INVALID_FIELD", "特征编号须为非空且不重复的字符串", "keep_changes_for");
      keepChanges << id;
    }
  }
  if (request.isEmpty() || request.size() > 128 || !revision.isDouble() ||
      revision.toInteger(-1) < 0 ||
      ((method == "cae_model_apply" || editSketch) && operations.isEmpty()) ||
      operations.size() > 64 ||
      (params.contains("dry_run") && !params.value("dry_run").isBool()))
    return failure("INVALID_ARGUMENT");
  if (method != "cae_model_apply") {
    for (const auto &key : params.keys())
      if (!QStringList{"session_id", "project_uuid", "request_id",
                       "expected_revision"}
               .contains(key) &&
          !(method == "cae_sketch_draw" &&
            QStringList{"name", "sketch_id", "entities", "dry_run"}.contains(
                key)) &&
          !(editSketch &&
            QStringList{"sketch_id", "operations", "dry_run", "regenerate", "keep_changes_for"}.contains(key)) &&
          !(method == "cae_part_machine" &&
            QStringList{"part_id", "face_id", "origin", "edge_id", "orientation",
                        "operation", "entities", "profile_id", "end_condition",
                        "target_face_id", "target_groups", "flip", "depth", "dry_run",
                        "angle_deg", "axis_entity_id", "pitch", "flip_pitch", "normal_to_path", "keep_internal", "allow_shell_split"}.contains(key)) &&
          !(turn && QStringList{"shape", "axis_entity_id", "pitch", "flip_pitch", "normal_to_path"}.contains(key)) &&
          !(baseSolid && QStringList{"name", "sketch_id", parameter}.contains(key)) &&
          !(method == "cae_input" && key == "action") &&
          !(method == "cae_project_create" && key == "sync_gui") &&
          !((method == "cae_project_create" ||
             method == "cae_project_save_as") &&
            key == "project_path"))
        return failure("UNSUPPORTED_FIELD", key, key);
  }
  const auto payload = method.toUtf8() + QJsonDocument(params).toJson(QJsonDocument::Compact);
  const auto cached = model_requests_.constFind(request);
  if (cached != model_requests_.constEnd()) {
    if (cached->first != payload) return failure("REQUEST_CONFLICT");
    auto reply = cached->second;
    reply.insert("replayed", true);
    return reply;
  }
  const QString blocked = model_session_.guard(session, project, revision.toInteger(), busy);
  if (!blocked.isEmpty()) {
    auto result = failure(blocked);
    result.insert("model_revision", model_session_.revision());
    return result;
  }

  if (method != "cae_model_apply") {
    auto finish = [&](QJsonObject extra) {
      auto result = state();
      result.insert("request_id", request);
      for (const auto& key : extra.keys()) result.insert(key, extra.value(key));
      model_requests_.insert(request, {payload, result});
      return result;
    };
    if (method == "cae_project_create" || method == "cae_project_save_as") {
      if (active_sketch_doc_ || active_job_item_ || active_ui_context_.job_running) return failure("EDITOR_BUSY");
      const bool create = method == "cae_project_create";
      if (create && !params["sync_gui"].toBool()) return failure("INVALID_ARGUMENT");
      if (create && project_dirty_) return failure("UNSAVED_CHANGES", "请先保存桌面上尚未保存的修改");
      ProjectData data = create ? mcp_project::blank() : capture_model();
      if (!create) {
        data.inactive_models = inactive_models_;
        if (capture_viewports_) data.viewport_layout = capture_viewports_();
      }
      const auto receipt = mcp_project::publish(params["project_path"].toString(), data);
      if (!receipt["ok"].toBool()) return receipt;
      const QString path = receipt["project_path"].toString();
      if (create) {
        if (!apply_model(path, std::move(data), false))
          return failure("PROJECT_OPEN_FAILED", "空白文件已写入，桌面打开失败 " + path);
      } else {
        project_path_ = path;
        add_recent_project(path);
        set_project_dirty(false);
        update_window_title();
        update_project_status();
        push_context_to_moose_panel();
      }
      return finish({{"gui_synced", true}, {"object_count", receipt["object_count"]}});
    }
    if (method == "cae_part_machine") {
      if (active_job_item_ || active_ui_context_.job_running)
        return failure("EDITOR_BUSY");
      if (params.contains("profile_id") == params.contains("entities"))
        return failure("INVALID_ARGUMENT", "请选择已有草图或直接传入图元，二选一");
      SketchDocument profile;
      if (params.contains("profile_id")) {
        const auto key = params["profile_id"].toString();
        auto source = model_tree_adapter_->item_for_id(core::ObjectId(key));
        if (!source || source->parent() != find_root_item("Sketches"))
          return failure("OBJECT_NOT_FOUND", "轮廓草图不存在", "profile_id");
        const auto data = source->data(0, PropertyEditor::kParamsRole).toMap();
        if (data.value("plane", "XY") != "XY" ||
            !profile.from_yaml_string(data["data"].toString()) ||
            profile.entity_count() > mcp_sketch::limit)
          return failure("INVALID_SKETCH", "请使用有效的局部 XY 草图", "profile_id");
      } else {
        const auto entities = params["entities"].toArray();
        if (entities.isEmpty() || entities.size() > mcp_sketch::limit)
          return failure("INVALID_FIELD", "请传入 1 至 512 个图元", "entities");
        for (int i = 0; i < entities.size(); ++i) {
          auto err = mcp_sketch::append(profile, entities[i].toObject());
          if (!err.isEmpty())
            return failure("INVALID_ENTITY", err, QString("entities[%1]").arg(i));
        }
      }
      QSet<int> closed;
      for (const auto &loop : profile.closed_loops())
        for (int edge : loop)
          closed.insert(edge);
      const bool shell = params["operation"] == "shell" && params["end_condition"] == "revolve";
      if (!profile.profile_count() || !mcp_sketch::validSolution(profile) ||
          (!shell && (closed.isEmpty() || closed.size() != profile.profile_count() ||
                      !sketch_junctions(profile).empty())))
        return failure("INVALID_SKETCH", "加工轮廓需要闭合、无分支且尺寸有效");
      auto result = partGeometry(&profile);
      if (!result["ok"].toBool())
        return result;
      if (!params["dry_run"].toBool())
        push_context_to_moose_panel();
      return finish(result);
    }
    if (editSketch || method == "cae_sketch_draw" || baseSolid) {
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
      if (!viewer_ || !gmsh_panel_)
        return failure("GUI_REQUIRED");
      if (active_job_item_ || active_ui_context_.job_running)
        return failure("EDITOR_BUSY");
      const auto sketchId = params.value("sketch_id").toString();
      auto name = params.value("name").toString().trimmed();
      if (((baseSolid || editSketch || params.contains("sketch_id")) &&
           sketchId.isEmpty()) ||
          (!baseSolid && params.contains("name") == params.contains("sketch_id")))
        return failure("INVALID_ARGUMENT", "新建传 name，追加传 sketch_id");
      if (baseSolid || sketchId.isEmpty()) {
        static const QRegularExpression validName(
            QStringLiteral(R"(^[\p{L}\p{N}_][\p{L}\p{N}_. -]{0,79}$)"));
        if (!validName.match(name).hasMatch())
          return failure(
              "INVALID_FIELD",
              "名称须为 1 至 80 个字符，以字母、汉字、数字或下划线开头",
              "name");
        auto root = find_root_item(baseSolid ? "Parts" : "Sketches");
        if (!root)
          return failure("INVALID_PARENT");
        if (child_name_exists(root, name))
          return failure("DUPLICATE_NAME", name, "name");
      }
      QTreeWidgetItem *linked = nullptr;
      SketchDocument draft;
      if (!sketchId.isEmpty()) {
        auto item = model_tree_adapter_->item_for_id(core::ObjectId(sketchId));
        if (!item || item->parent() != find_root_item("Sketches"))
          return failure("OBJECT_NOT_FOUND", "找不到草图", "sketch_id");
        if (baseSolid) {
          const auto route = params.value("path_id").toString();
          const auto amount = params.value(parameter).toDouble();
          const bool translate = turn && params.contains("pitch");
          const double pitch = params.value("pitch").toDouble();
          if (translate && !(pitch >= 1.e-6 && pitch <= 1.e9))
            return failure("INVALID_FIELD", "螺距应在 1e-6 到 1e9 毫米之间", "pitch");
          for (const auto key : {"flip_pitch", "normal_to_path"})
            if (turn && params.contains(key) && (!translate || !params.value(key).isBool()))
              return failure("INVALID_FIELD", "需指定螺距并使用布尔值", key);
          const double maxAngle = translate ? 36000. : 360.;
          if (sweep) {
            if (route.isEmpty() || route == sketchId)
              return failure("INVALID_FIELD", "请另选一张路径草图", parameter);
            auto path = model_tree_adapter_->item_for_id(core::ObjectId(route));
            if (!path || path->parent() != find_root_item("Sketches"))
              return failure("OBJECT_NOT_FOUND", "找不到路径草图", parameter);
          } else if (!(std::abs(amount) >= 1e-6 &&
                       std::abs(amount) <= (turn ? maxAngle : 1e9))) {
            return failure("INVALID_FIELD", turn ? QString("转角的绝对值应在 1e-6 到 %1 度之间").arg(maxAngle)
                                                 : "拉伸深度的绝对值应在 1e-6 到 1e9 毫米之间",
                           parameter);
          }
          NativeExtrusion requestData{name, sketchId, amount, {}, {}, {},
                                      turn ? "Revolve" : sweep ? "Sweep" : "Extrude", route};
          if (turn && params.contains("shape")) {
            requestData.shape = params.value("shape").toString();
            if (requestData.shape != "Solid" && requestData.shape != "Shell")
              return failure("INVALID_FIELD", "旋转形状应为 Solid 或 Shell", "shape");
          }
          if (translate)
            requestData.revolution = {{"pitch", pitch}, {"flip_pitch", params.value("flip_pitch").toBool()},
                                      {"normal_to_path", params.value("normal_to_path").toBool()}};
          if (turn && params.contains("axis_entity_id")) {
            requestData.axisId = params["axis_entity_id"].toInt(-1);
            if (requestData.axisId <= 0)
              return failure("INVALID_FIELD", "请传入正整数构造线编号", "axis_entity_id");
          }
          if (!edit_extrusion(nullptr, &requestData))
            return failure(turn ? "REVOLUTION_FAILED" : sweep ? "SWEEP_FAILED" : "EXTRUSION_FAILED",
                           requestData.error, requestData.axisId < 0 ? "axis_entity_id" : "sketch_id");
          push_context_to_moose_panel();
          QJsonObject created{{"sketch_id", sketchId},
                         {"part_id", requestData.partId},
                         {"feature_id", requestData.featureId},
                         {parameter, params.value(parameter)},
                         {"name", name}};
          if (turn) created["shape"] = requestData.shape;
          if (requestData.axisId > 0) created["axis_entity_id"] = requestData.axisId;
          if (translate) {
            for (auto it = requestData.revolution.cbegin(); it != requestData.revolution.cend(); ++it)
              created.insert(it.key(), QJsonValue::fromVariant(it.value()));
            created["axial_travel"] = (created["flip_pitch"].toBool() ? -pitch : pitch)
                                      * std::abs(amount) / 360.;
          }
          return finish(created);
        }
        name = item->text(0);
        for (const auto &entry : collect_model_entries())
          if ((entry.kind == "Features" || entry.kind == "Parts") &&
              (entry.params.value("sketch") == name ||
               entry.params.value("path_sketch") == name)) {
            if (!regenerate)
              return failure("SKETCH_IN_USE",
                             "已关联部件，请用 cae_sketch_edit 并显式允许 regenerate 重建");
            linked = item;
            break;
          }
        if (regenerate && !linked)
          return failure("SKETCH_NOT_LINKED", "该草图未关联部件，请核对草图编号");
        const auto data = item->data(0, PropertyEditor::kParamsRole).toMap();
        if (data.value("plane", "XY") != "XY" ||
            !draft.from_yaml_string(data.value("data").toString()))
          return failure("INVALID_SKETCH", "仅支持 XY 草图");
      }
      if (editSketch) {
        if (draft.entity_count() > mcp_sketch::limit ||
            draft.constraints().size() > mcp_sketch::limit)
          return failure("INVALID_SKETCH", "草图超过编辑上限");
        for (int i = 0; i < operations.size(); ++i) {
          const auto error =
              mcp_sketch::editStep(draft, operations[i].toObject());
          if (!error.isEmpty())
            return failure("INVALID_SKETCH_EDIT", error,
                           QString("operations[%1]").arg(i));
        }
        SketchSolver solver;
        QString error;
        if (!solver.solve(draft, &error) || !mcp_sketch::validSolution(draft)) {
          auto result =
              failure("SKETCH_SOLVE_FAILED",
                      error.isEmpty() ? "求解后尺寸不符或图元退化" : error,
                      "operations");
          QJsonArray conflicts;
          for (int id : solver.conflicting_entities())
            if (id > 0)
              conflicts.append(id);
          result["conflicting_entities"] = conflicts;
          return result;
        }
      } else {
        const auto entities = params.value("entities").toArray();
        if (entities.isEmpty() || entities.size() > mcp_sketch::limit)
          return failure("INVALID_FIELD", "请传入 1 至 512 个图元", "entities");
        for (int i = 0; i < entities.size(); ++i) {
          const auto error = mcp_sketch::append(draft, entities[i].toObject());
          if (!error.isEmpty())
            return failure("INVALID_ENTITY", error,
                           QString("entities[%1]").arg(i));
        }
      }
      const auto loops = draft.closed_loops();
      const auto junctions = sketch_junctions(draft);
      QJsonObject result{{"name", name},
                         {"entity_count", draft.entity_count()},
                         {"closed_loops", int(loops.size())},
                         {"open_or_branch_points", int(junctions.size())},
                         {"dry_run", params.value("dry_run").toBool()}};
      QJsonArray candidates;
      for (const auto& line : draft.entities())
        if (line.is_construction()) candidates.append(line.id);
      if (!candidates.empty()) result["construction_line_ids"] = candidates;
      if (candidates.size() == 1) result["axis_entity_id"] = candidates.first();
      if (editSketch) {
        result["sketch_id"] = sketchId;
        result["sketch"] = mcp_sketch::describe(draft);
      }
      if (linked) {
        if (!regenerate_sketch_)
          return failure("GUI_REQUIRED");
        const bool preview = params["dry_run"].toBool();
        const auto rebuilt = regenerate_sketch_(linked, draft, preview, keepChanges);
        if (!rebuilt["ok"].toBool())
          return rebuilt;
        result["regeneration"] = rebuilt["regeneration"];
        result["invalidated"] = rebuilt["invalidated"];
        if (!preview)
          push_context_to_moose_panel();
        return finish(result);
      }
      if (params.value("dry_run").toBool())
        return finish(result);
      ModelEdit edit;
      edit.kind = "Sketches";
      edit.name = name;
      if (sketchId.isEmpty()) {
        edit.alias = "sketch";
        edit.params = normalize_params_for_kind(
            edit.kind, {{"type", "Sketch2D"},
                        {"plane", "XY"},
                        {"data", draft.to_yaml_string()}});
      } else {
        edit.id = core::ObjectId(sketchId);
        edit.action = ModelEdit::Patch;
        edit.params = {{"data", draft.to_yaml_string()}};
      }
      const auto change = apply_model_edits({edit}, ModelSession::Draft);
      if (!change.ok)
        return failure(change.code, change.error, change.field);
      const auto savedId = sketchId.isEmpty()
                               ? change.aliases.value("sketch").toString()
                               : sketchId;
      property_editor_->set_item(nullptr);
      model_tree_adapter_->project_document(core::ObjectId(savedId));
      refresh_module_pages();
      module_tabs_->setCurrentIndex(0);
      module_work_window_->hide();
      viewer_->set_sketch_preview(&draft);
      viewer_->set_sketch_size(200);
      result.insert("sketch_id", savedId);
      result.insert("invalidated",
                    QJsonArray::fromStringList(change.invalidated));
      return finish(result);
#else
      return failure("GUI_REQUIRED", "此构建未启用原生几何与视口");
#endif
    }
    if (method == "cae_thermal_prism") {
      const auto change = create_thermal_prism();
      if (!change.ok) return failure(change.code, change.error, change.field);
      return finish({{"aliases", QJsonObject::fromVariantMap(change.aliases)}});
    }
    if (!ThermalPrism::active(collect_model_entries()) || project_path_.isEmpty())
      return failure("THERMAL_PRISM_REQUIRED");
    if (method == "cae_mesh_generate") {
      if (!gmsh_panel_) return failure("GMSH_REQUIRED");
      bool ok = false;
      QString message;
      const auto connection = connect(gmsh_panel_, &GmshPanel::mesh_generation_finished,
          this, [&](bool success, QString detail) { ok = success; message = detail; });
      gmsh_panel_->generate_mesh();
      disconnect(connection);
      if (!ok) return failure("MESH_FAILED", message);
      auto manifest = mesh_snapshot_;
      manifest.mesh_path = QFileInfo(project_path_).dir().relativeFilePath(manifest.mesh_path);
      if (!manifest.is_valid() || manifest.groups.size() != 5)
        return failure("MESH_FAILED", "Invalid physical group manifest.");
      return finish({{"manifest", QJsonObject::fromVariantMap(mesh_snapshot_.to_variant_map())}});
    }
    const QString action = params.value("action").toString();
    if (!QStringList{"validate", "preview", "generate"}.contains(action))
      return failure("INVALID_ARGUMENT", "Expected validate, preview or generate", "action");
    const auto preview = preview_input();
    if (!preview.errors.isEmpty()) {
      auto result = failure("INPUT_INVALID", preview.errors.join("\n"));
      result.insert("diagnostics", QJsonArray::fromVariantList(collect_workflow_issues()));
      return result;
    }
    QJsonObject extra{{"action", action}, {"mesh_sha256", mesh_snapshot_.mesh_sha256}};
    if (action == "generate") {
      if (!sync_model_to_input()) return failure("INPUT_SYNC_FAILED");
      const auto path = moose_panel_->moose_settings().value("input_path").toString();
      auto* item = find_child_by_param(find_root_item("Input Cases"), "path", path);
      if (!item) return failure("INPUT_REGISTRATION_FAILED");
      extra.insert("input_case", QJsonObject::fromVariantMap(item->data(0, PropertyEditor::kParamsRole).toMap()));
    }
    if (action != "validate") {
      extra.insert("input_text", action == "generate" ? moose_panel_->input_text() : preview.text);
      extra.insert("report", preview.generated.generation_report);
    }
    return finish(extra);
  }

  const auto& doc = model_tree_adapter_->document();
  QList<ModelEdit> edits;
  QMap<QString, QString> createdKinds;
  for (const auto& operation : operations) {
    const QJsonObject data = operation.toObject();
    const QString op = data.value("op").toString();
    ModelEdit edit;
    edit.id = core::ObjectId(data.value("object_id").toString());
    edit.name = data.value("name").toString().trimmed();
    QStringList keys{"op"};
    if (op == "create") {
      edit.kind = data.value("kind").toString();
      edit.alias = data.value("alias").toString();
      keys << "kind" << "name" << "alias" << "set";
      if (!edit.alias.isEmpty()) createdKinds.insert(edit.alias, edit.kind);
    } else {
      if (data.contains("target_alias")) {
        keys << "target_alias";
        edit.target_alias = data.value("target_alias").toString();
        if (!createdKinds.contains(edit.target_alias)) return failure("UNKNOWN_ALIAS");
        edit.kind = createdKinds.value(edit.target_alias);
      } else {
        keys << "object_id";
        const auto* target = doc.object(edit.id);
        if (!target || doc.parentOf(edit.id) != core::ObjectId::root(target->kind()))
          return failure("OBJECT_NOT_FOUND");
        edit.kind = target->kind();
      }
      if (op == "update") {
        edit.action = ModelEdit::Patch;
        keys << "set";
      } else if (op == "rename") {
        edit.action = ModelEdit::Rename;
        keys << "name";
      } else if (op == "delete") {
        if (edit.target_alias.isEmpty() && !doc.children(edit.id).isEmpty()) return failure("OBJECT_HAS_CHILDREN");
        edit.action = ModelEdit::Remove;
      } else return failure("INVALID_OPERATION");
    }
    for (const auto& key : data.keys())
      if (!keys.contains(key)) return failure("UNSUPPORTED_FIELD", key, key);
    if (edit.kind == "Parts" && (op != "update" ||
        doc.object(edit.id)->properties().to_variant_map().value("type") != "ThermalPrism"))
      return failure("UNSUPPORTED_OPERATION");
    if (!writable.contains(edit.kind)) return failure("UNSUPPORTED_KIND", edit.kind);
    if (op == "create" || op == "rename") {
      static const QRegularExpression symbol("^[A-Za-z_][A-Za-z0-9_-]*$");
      if (!symbol.match(edit.name).hasMatch()) return failure("INVALID_FIELD", "Invalid name", "name");
    }
    if (data.contains("set") && !data.value("set").isObject()) return failure("INVALID_ARGUMENT");
    const auto values = data.value("set").toObject();
    if (op == "update" && values.isEmpty()) return failure("EMPTY_PATCH");
    if (op == "update" && edit.kind == "Sections" && doc.object(edit.id) &&
        doc.object(edit.id)->properties().to_variant_map().contains("plies") &&
        (values.contains("material") || values.contains("type")))
      return failure("UNSUPPORTED_FIELD", "Edit each composite ply in the section editor.", "plies");
    for (auto it = values.begin(); it != values.end(); ++it) {
      if (!writable.value(edit.kind).contains(it.key()))
        return failure("UNSUPPORTED_FIELD", it.key(), it.key());
      if (!it->isString() && !it->isDouble() && !it->isBool())
        return failure("INVALID_FIELD", "Expected a scalar", it.key());
      const auto value = it->toVariant().toString();
      if (value.contains('\n') || value.contains('\r'))
        return failure("INVALID_FIELD", "Expected a single line", it.key());
      edit.params.insert(it.key(), value);
    }
    if (op == "create") edit.params = normalize_params_for_kind(edit.kind, edit.params);
    edits << edit;
  }
  const auto change = apply_model_edits(edits, ModelSession::Confirm,
                                         params.value("dry_run").toBool());
  if (!change.ok) {
    auto result = failure(change.code, change.error, change.field);
    result.insert("object_id", change.object_id);
    result.insert("references", QJsonArray::fromStringList(change.references));
    result.insert("model_revision", model_session_.revision());
    return result;
  }
  if (!change.dry_run && !change.changed.isEmpty()) {
    property_editor_->set_item(nullptr);
    if (change.structural) {
      const core::ObjectId first(change.changed.first());
      model_tree_adapter_->project_document(doc.contains(first) ? first :
                                            core::ObjectId::root(edits.first().kind));
    }
    property_editor_->set_item(model_tree_->currentItem());
    push_context_to_moose_panel();
    refresh_module_pages();
  }
  auto result = state();
  result.insert("request_id", request);
  result.insert("dry_run", change.dry_run);
  result.insert("changed", QJsonArray::fromStringList(change.changed));
  result.insert("invalidated", QJsonArray::fromStringList(change.invalidated));
  result.insert("aliases", QJsonObject::fromVariantMap(change.aliases));
  model_requests_.insert(request, {payload, result});
  return result;
}

}  // namespace gmp
