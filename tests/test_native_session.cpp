#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QTemporaryDir>
#include <cmath>

#include "gmp/McpServer.h"
#include "gmp/ModelSession.h"
#include "gmp/ProjectSchema.h"
#include "gmp/PropertyBag.h"

using namespace gmp;
using namespace gmp::core;

#define CHECK(x) do { if (!(x)) qFatal("line %d: %s", __LINE__, #x); } while (0)

static QByteArray read_fixture(const QString& name) {
  QFile file("tests/fixtures/native-m1/" + name);
  CHECK(file.open(QIODevice::ReadOnly));
  return file.readAll();
}

static ModelEdit add(QString kind, QString name, QVariantMap params = {}, QString status = {}) {
  ModelEdit edit;
  edit.kind = kind;
  edit.name = name;
  edit.params = params;
  edit.status = status;
  edit.alias = name;
  return edit;
}

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  // Frozen reference, independent of the historical out/ and the course directory.
  CHECK(read_fixture("bar.geo").contains("Physical Surface(\"right\", 3)"));
  CHECK(read_fixture("bar.i").contains("active = 'left_x sym_y sym_z'"));
  const auto row = read_fixture("free_out.csv").trimmed().split('\n').last().split(',');
  CHECK(row.size() == 4 && row[1].toDouble() == 313.15);
  CHECK(std::abs(row[3].toDouble() - 0.0002) < 1e-6 && std::abs(row[2].toDouble()) < 1e4);

  ProjectStore store;
  ProjectData data;
  ProjectDocument old;
  QString error;
  CHECK(store.load_file("tests/fixtures/project-v1-minimal.gmp.yaml", &data, &error, &old));
  CHECK(data.native_workflow.isEmpty() && !model_entries(old).isEmpty());
  ModelSession session;
  ProjectDocument doc;
  TransactionManager tx;
  ModelValidator rules;
  rules.profile = "hc_moose-opt";
  rules.displacements = "disp_x disp_y disp_z";
  CHECK(rules.mapping.load("templates/moose/mapping-hcmoose-v1.json"));
  rules.mesh.mesh_dim = 3;
  rules.mesh.mesh_sha256 = QString(64, 'a');
  rules.mesh.groups = {{"concrete", 3, {1}, 1, 805}, {"left", 2, {2}, 1, 14}};
  rules.mesh_path = "tests/fixtures/native-m1/bar.geo"; // existence only, no solver
  for (const auto& root : project_schema::model_root_nodes())
    doc.addObject(std::make_unique<ProjectObject>(root, root, ObjectId::root(root)));
  auto apply = [&](const QList<ModelEdit>& edits, bool dry_run = false) {
    return session.apply(doc, tx, edits, rules, ModelSession::Confirm, dry_run);
  };
  {
    ModelSession isolated;
    ProjectDocument scratch;
    TransactionManager transactions;
    scratch.addObject(std::make_unique<ProjectObject>("Variables", "Variables", ObjectId::root("Variables")));
    auto exercise = [&](const QList<ModelEdit>& edits, bool dry = false) {
      return isolated.apply(scratch, transactions, edits, rules, ModelSession::Confirm, dry);
    };
    QList<ModelEdit> journal;
    isolated.on_committed = [&](const QList<ModelEdit>& events) { journal.append(events); };
    auto create = add("Variables", "Temp", {{"initial_condition", "2"}});
    ModelEdit patch;
    patch.action = ModelEdit::Patch;
    patch.target_alias = create.alias;
    patch.params.insert("initial_condition", "5");
    auto bad = patch;
    bad.target_alias = "absent";
    CHECK(exercise({create, bad}).code == "UNKNOWN_ALIAS");
    CHECK(exercise({create, patch}, true).ok && journal.isEmpty() && isolated.revision() == 0);
    CHECK(scratch.children(ObjectId::root("Variables")).isEmpty());
    auto done = exercise({create, patch});
    CHECK(done.ok && journal.size() == 2 && journal[0].id == journal[1].id);
    auto id = journal[0].id;
    CHECK(scratch.object(id)->properties().to_variant_map().value("initial_condition") == "5");
    ModelEdit remove;
    remove.action = ModelEdit::Remove;
    remove.id = id;
    CHECK(exercise({remove}).ok && journal.size() == 3 && !scratch.contains(id));
    isolated.on_committed = {};
  }
  {
    ModelSession isolated;
    ProjectDocument pairs;
    TransactionManager history;
    for (const auto* k : {"Interactions", "Constraints"})
      pairs.addObject(std::make_unique<ProjectObject>(k, k, ObjectId::root(k)));
    auto edit = [&](const QList<ModelEdit>& batch) {
      return isolated.apply(pairs, history, batch, rules, ModelSession::Draft);
    };
    auto contact = add("Interactions", "A", {{"type", "Contact"}, {"primary", "Base"},
                                             {"secondary", "Roof"}, {"model", "frictionless"}});
    auto other = add("Constraints", "Taken", {{"type", "Tie"}});
    CHECK(edit({contact, other}).ok);
    ModelEdit convert;
    convert.action = ModelEdit::ConvertPair;
    convert.id = pairs.children(ObjectId::root("Interactions")).first();
    convert.kind = "Constraints";
    convert.name = "A";
    convert.params = {{"type", "Tie"}, {"primary", "Base"}, {"secondary", "Roof"}};
    const auto initial = pairs.to_variant_list();
    CHECK(edit({convert, other}).code == "DUPLICATE_NAME");
    CHECK(pairs.to_variant_list() == initial && isolated.revision() == 1);
    CHECK(edit({convert}).ok && pairs.parentOf(convert.id) == ObjectId::root("Constraints"));
    CHECK(pairs.object(convert.id)->properties().to_variant_map() == convert.params);
    convert.kind = "Interactions";
    convert.params = contact.params;
    CHECK(edit({convert}).ok && pairs.to_variant_list() == initial);
    ModelEdit later;
    later.action = ModelEdit::Patch;
    later.id = convert.id;
    later.params = {{"_cae_updates", "{\"step\":{\"_active\":false}}"}};
    CHECK(edit({later}).ok);
    convert.kind = "Constraints";
    convert.params["type"] = "Tie";
    CHECK(edit({convert}).code == "INVALID_PAIR_CONVERSION");
    CHECK(isolated.revision() == 4);
    qInfo("E05AT PASS pair conversion, rollback, stable identity and step guard");
  }
  auto first = apply({
      add("Materials", "elasticity", {{"type", "ComputeIsotropicElasticityTensor"},
                                      {"youngs_modulus", "3e10"}, {"poissons_ratio", "0.2"}}),
      add("Sections", "section", {{"type", "SolidSection"}, {"material", "elasticity"},
                                  {"block", "concrete"}}),
      add("Variables", "T", {{"initial_condition", "313.15"}}),
      add("Materials", "thermal", {{"type", "ComputeThermalExpansionEigenstrain"},
          {"temperature", "T"}, {"thermal_expansion_coeff", "1e-5"},
          {"eigenstrain_name", "thermal_expansion"}}),
      add("Physics", "solid", {{"action", "QuasiStatic"}, {"block", "concrete"}, {"strain", "SMALL"}}),
      add("BC", "left_x", {{"type", "DirichletBC"}, {"variable", "disp_x"},
                            {"boundary", "left"}, {"value", 0}}),
      add("Steps", "steady", {{"type", "Steady"}}), add("Outputs", "out")});
  CHECK(first.ok && session.revision() == 1 && tx.auditLog().size() == 1);
  CHECK(rules.validate(model_entries(doc)).isEmpty());
  auto incomplete = model_entries(doc);
  incomplete.removeIf([](const auto& entry) { return entry.kind == "Variables"; });
  const auto missing = rules.validate(incomplete);
  CHECK(missing.size() == 1 && missing.first().toMap()["field"] == "temperature" &&
        missing.first().toMap()["code"] == "INVALID_REFERENCE");
  auto mc01 = model_entries(doc);
  mc01.removeIf([](const auto& entry) { return entry.kind == "Physics"; });
  const auto sampler = rules.validate(mc01);
  CHECK(sampler.size() == 1 && sampler.first().toMap()["root"] == "VectorPostprocessors");
  auto bad = rules;
  bad.mesh.groups[1].dim = 3;
  const auto wrong_dim = bad.validate(model_entries(doc));
  CHECK(wrong_dim.size() == 1 && wrong_dim.first().toMap()["field"] == "boundary");
  CHECK(wrong_dim.first().toMap()["object_id"] == first.aliases["left_x"]);
  const auto id = [&](const QString& name) { return ObjectId(first.aliases.value(name).toString()); };
  auto derived = apply({add("Mesh", "mesh", {}, "Generated"),
                        add("Jobs", "R20", {}, "Success"), add("Results", "field")});
  CHECK(derived.ok);
  CHECK(apply({add("Input Cases", "input")}).ok && session.revision() == 1);
  const auto before = doc.to_variant_list();
  const auto mesh = session.mesh_token();
  ModelEdit patch;
  patch.id = id("T");
  patch.action = ModelEdit::Patch;
  patch.params = {{"initial_condition", "323.15"}};
  CHECK(apply({patch}, true).ok && before == doc.to_variant_list());
  auto restore = patch;
  restore.params["initial_condition"] = "313.15";
  CHECK(apply({patch, restore}).changed.isEmpty() && before == doc.to_variant_list());
  auto wrong = patch;
  wrong.params["initial_condition"] = "bad";
  ModelEdit rename;
  rename.action = ModelEdit::Rename;
  rename.id = id("elasticity");
  rename.name = "elastic";
  const auto failed = apply({rename, wrong});
  CHECK(!failed.ok && failed.field == "initial_condition" && !tx.inTransaction());
  CHECK(before == doc.to_variant_list() && session.revision() == 1);
  ModelEdit remove;
  remove.action = ModelEdit::Remove;
  remove.id = id("elasticity");
  CHECK(apply({remove}).code == "OBJECT_REFERENCED");
  const auto next = apply({rename, patch});
  CHECK(next.ok && next.invalidated.size() == 1 && session.revision() == 2);
  CHECK(doc.object(ObjectId(next.invalidated.first()))->kind() == "Input Cases");
  CHECK(doc.object(id("section"))->properties().get("material") == "elastic");
  CHECK(doc.object(ObjectId(derived.aliases["R20"].toString()))->statusText() == "Success");
  CHECK(session.mesh_token() == mesh);
  CHECK(apply({patch}).changed.isEmpty() && session.revision() == 2);
  CHECK(session.guard(session.session_id(), session.project_uuid(), 1, false) == "REVISION_CONFLICT");
  CHECK(session.guard(session.session_id(), session.project_uuid(), 2, true) == "EDITOR_BUSY");
  CHECK(apply({add("Parts", "bar")}).ok && mesh != session.mesh_token());
  CHECK(doc.object(ObjectId(derived.aliases["mesh"].toString()))->statusText() == "Stale");
  QTemporaryDir temp;
  const auto path = temp.filePath("roundtrip.gmp.yaml");
  ProjectData saved, restored;
  saved.native_workflow = session.metadata();
  saved.model_roots = project_schema::model_root_nodes();
  CHECK(temp.isValid() && store.save_file(path, saved, &error, &doc));
  ProjectDocument reopened;
  CHECK(store.load_file(path, &restored, &error, &reopened));
  CHECK(reopened.object(id("T")) != nullptr);
  const auto previous = session.session_id();
  const auto project = session.project_uuid();
  session.reset(restored.native_workflow);
  CHECK(session.project_uuid() == project && session.revision() == 3);
  CHECK(session.guard(previous, project, 3, false) == "SESSION_MISMATCH");
  McpServer server;
  bool is_error = false;
  CHECK(server.call_tool("cae_model_apply", {}, &is_error)["code"] == "GUI_REQUIRED" && is_error);
  const auto tools = server.handle_request({{"jsonrpc", "2.0"}, {"id", 1},
                                            {"method", "tools/list"}})["result"].toObject()["tools"].toArray();
  CHECK(tools.size() == 54);
  for (const auto& name : {"cae_part_revolve", "cae_part_sweep"}) {
    CHECK(server.call_tool(name, {}, &is_error)["code"] == "GUI_REQUIRED" && is_error);
    bool found = false;
    for (const auto& item : tools) {
      const auto tool = item.toObject();
      if (tool["name"] != name) continue;
      CHECK(!found);
      found = true;
      const auto schema = tool["inputSchema"].toObject();
      const auto req = schema["required"].toArray();
      const bool turn = QString(name) == "cae_part_revolve";
      const QString field = turn ? "angle_deg" : "path_id";
      CHECK(req.size() == 7 && req.contains("session_id") && req.contains("project_uuid") &&
            req.contains("request_id") && req.contains("expected_revision") &&
            req.contains("name") && req.contains("sketch_id") && req.contains(field));
      CHECK(schema["properties"].toObject()[field].toObject()["type"].toString() ==
            (turn ? "number" : "string"));
    }
    CHECK(found);
  }
  for (const auto& tool : {"cae_sketch_draw", "cae_part_extrude", "cae_sketch_edit"}) {
    CHECK(server.call_tool(tool, {}, &is_error)["code"] == "GUI_REQUIRED" && is_error);
    bool found = false;
    for (const auto& item : tools) {
      if (item.toObject()["name"] != tool) continue;
      const auto fields = item.toObject()["inputSchema"].toObject()["required"].toArray();
      CHECK(fields.contains("session_id") && fields.contains("project_uuid"));
      CHECK(fields.contains("request_id") && fields.contains("expected_revision"));
      CHECK(fields.contains(QString(tool) == "cae_sketch_draw" ? "entities" :
                            QString(tool) == "cae_part_extrude" ? "depth" : "operations"));
      if (QString(tool) == "cae_sketch_edit") {
        CHECK(fields.contains("sketch_id") && !fields.contains("depth"));
        const auto props = item.toObject()["inputSchema"].toObject()["properties"].toObject();
        const auto keep = props["keep_changes_for"].toObject();
        CHECK(!fields.contains("keep_changes_for") && keep["type"] == "array" &&
              keep["items"].toObject()["type"] == "string" &&
              keep["uniqueItems"].toBool() && keep["minItems"] == 1);
        CHECK(props["regenerate"].toObject()["type"] == "boolean" && !fields.contains("regenerate"));
        CHECK(props.contains("dry_run") && props["operations"].toObject()["maxItems"] == 64);
      }
      found = true;
    }
    CHECK(found);
  }
  for (const auto& name : {"cae_part_faces", "cae_part_machine"}) {
    CHECK(server.call_tool(name, {}, &is_error)["code"] == "GUI_REQUIRED" && is_error);
    bool found = false;
    for (const auto &entry : tools) {
      auto tool = entry.toObject();
      if (tool["name"] != name) continue;
      found = true;
      CHECK(tool["description"].toString().contains("cell_volumes"));
      auto schema = tool["inputSchema"].toObject();
      auto req = schema["required"].toArray();
      auto props = schema["properties"].toObject();
      CHECK(req.contains("session_id") && req.contains("project_uuid") && req.contains("part_id"));
      if (QString(name) == "cae_part_faces") {
        CHECK(!req.contains("request_id") && !props.contains("expected_revision"));
      } else {
        CHECK(req.contains("request_id") && req.contains("expected_revision") &&
              req.contains("face_id") && req.contains("operation") && req.contains("end_condition"));
        CHECK(props.contains("entities") && props.contains("profile_id") && props.contains("dry_run"));
        const auto targets = props["target_groups"].toObject();
        CHECK(targets["type"] == "array" && targets["uniqueItems"].toBool() &&
              targets["minItems"] == 1 && targets["items"].toObject()["type"] == "string");
      }
    }
    CHECK(found);
  }
  const QString blank = temp.filePath("中文/hello.gmp.yaml");
  auto createFile = [&](const QString& file) {
    return server.call_tool("cae_project_create", {{"project_path", file}}, &is_error);
  };
  CHECK(createFile("relative.gmp.yaml")["code"] == "INVALID_ARGUMENT" && is_error);
  CHECK(createFile(temp.filePath("bad.yaml"))["code"] == "INVALID_ARGUMENT" && is_error);
  CHECK(server.call_tool("cae_project_create", {{"project_path", blank}, {"sync_gui", "true"}},
                         &is_error)["code"] == "INVALID_ARGUMENT" && is_error);
  CHECK(server.call_tool("cae_project_save_as", {{"project_path", blank}}, &is_error)["code"] ==
        "GUI_REQUIRED" && is_error && !QFile::exists(blank));
  const auto result = createFile(blank);
  CHECK(!is_error && result["ok"].toBool() && result["gui_synced"] == false &&
        result["model_revision"] == 0 && result["object_count"] == 0);
  ProjectData empty;
  ProjectDocument emptyDoc;
  CHECK(store.load_file(blank, &empty, &error, &emptyDoc));
  CHECK(model_entries(emptyDoc).isEmpty() && empty.model_name == "Model-1" &&
        !result["project_uuid"].toString().isEmpty() &&
        empty.native_workflow["project_uuid"].toString() == result["project_uuid"].toString());
  CHECK(createFile(blank)["code"] == "PROJECT_EXISTS" && is_error);
  CHECK(!store.save_file(blank, saved, &error, &doc, true));
  CHECK(store.load_file(blank, &empty, &error) && empty.model_entries.isEmpty());
  const auto orphan = temp.filePath("orphan.gmp.yaml");
  CHECK(QDir().mkpath(project_case_work_dir(orphan)));
  CHECK(createFile(orphan)["code"] == "WORKSPACE_EXISTS" && is_error && !QFile::exists(orphan));
  CHECK(createFile(temp.filePath("other.gmp.yaml"))["project_uuid"] != result["project_uuid"] && !is_error);
  qInfo("MCP PASS headless blank creation, reload, distinct identity, path and file guards");
  qInfo("Native session, validation, rollback, dependencies and metadata passed");
}
