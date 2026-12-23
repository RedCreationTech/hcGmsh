#include "gmp/MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QTabWidget>
#include <stdexcept>

#include "gmp/FloatingPropertyForm.h"
#include "gmp/McpBridgeServer.h"
#include "gmp/McpServer.h"
#include "gmp/ModelTreeAdapter.h"
#include "gmp/PropertyEditor.h"

namespace gmp {

void MainWindow::run_native_model_session_contract() {
  auto check = [](bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
  };
  // Tour processes start with the diffusion demo. Use only a new unsaved model
  // in this process and a temporary loopback port, never the user's live window.
  clear_model_tree_children();
  set_project_dirty(false);
  McpBridgeServer bridge;
  bridge.set_handler([this](const QString& method, const QJsonObject& params) {
    return handle_mcp_bridge_rpc(method, params);
  });
  McpServerConfig config;
  config.gui_bridge_token = core::ObjectId::generate().toString();
  bridge.set_auth_token(config.gui_bridge_token);
  check(bridge.start(0), "Cannot start isolated Live Bridge");
  config.gui_bridge_url = QString("http://127.0.0.1:%1").arg(bridge.port());
  McpServer mcp(config);
  auto call = [&](const QString& tool, const QJsonObject& args) {
    bool error = false;
    auto result = mcp.call_tool(tool, args, &error);
    check(error != result.value("ok").toBool(), "MCP error flag mismatch");
    return result;
  };
  const auto state = call("cae_session_get", {});
  check(state["ok"].toBool() && !state["write_enabled"].toBool(), "Unsafe initial permissions");
  QJsonObject scope{{"session_id", state["session_id"]}, {"project_uuid", state["project_uuid"]}};
  auto apply = [&](QString request, int revision, QJsonArray operations, bool dry = false) {
    auto args = scope;
    args.insert("request_id", request);
    args.insert("expected_revision", revision);
    args.insert("operations", operations);
    args.insert("dry_run", dry);
    return call("cae_model_apply", args);
  };
  const QJsonObject values{{"type", "ComputeIsotropicElasticityTensor"},
                            {"youngs_modulus", "30000000000"}, {"poissons_ratio", "0.2"}};
  const QJsonArray create{QJsonObject{{"op", "create"}, {"kind", "Materials"},
                                      {"name", "M1_concrete"}, {"alias", "mat"}, {"set", values}}};
  check(apply("off", 0, create)["code"] == "READ_ONLY", "MCP write was not gated");
  allow_model_writes_->trigger();
  check(apply("preview", 0, create, true)["ok"].toBool() && !project_dirty_ &&
        child_count("Materials") == 0, "Dry run escaped into the document");
  const auto made = apply("first", 0, create);
  const auto key = made["aliases"].toObject()["mat"].toString();
  auto* item = model_tree_adapter_->item_for_id(core::ObjectId(key));
  check(item && made["model_revision"] == 1 && project_dirty_ &&
        item->data(0, PropertyEditor::kParamsRole).toMap() == values.toVariantMap(),
        "MCP creation did not project the material");
  check(apply("first", 0, create)["replayed"].toBool() && child_count("Materials") == 1,
        "Duplicate request changed the document");
  const QJsonObject update{{"op", "update"}, {"object_id", key},
                           {"set", QJsonObject{{"youngs_modulus", "32000000000"}}}};
  const QJsonObject invalid{{"op", "update"}, {"object_id", key},
                            {"set", QJsonObject{{"poissons_ratio", "0.6"}}}};
  auto fail = apply("batch", 1, {update, invalid});
  check(fail["code"] == "INVALID_FIELD" && fail["field"] == "poissons_ratio" &&
        model_session_.revision() == 1, "Failed batch advanced the model");
  auto flush = [] {
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    qApp->processEvents();
  };
  const auto rejected = apply("negative", 1, {QJsonObject{{"op", "update"}, {"object_id", key},
                                  {"set", QJsonObject{{"youngs_modulus", "-1000000"}}}}});
  check(rejected["code"] == "INVALID_FIELD" && rejected["field"] == "youngs_modulus",
        "MCP negative modulus was not localized");
  auto edit = [&](QString value, bool commit) {
    open_property_form(item);
    qApp->processEvents();
    auto* form = floating_property_form_;
    check(form != nullptr, "No manual property form");
    auto* field = form->findChild<QLineEdit*>("cdpYoungsModulusMpa");
    auto* ok = form->findChild<QPushButton*>("propertyFormOk");
    check(field && ok && field->text().toDouble() == 30000.0, "MCP SI to form MPa mismatch");
    if (!commit) {
      field->setText("-1");
      ok->click();
      auto* editor = form->findChild<PropertyEditor*>("floatingPropertyEditor");
      const auto rejected = call("cae_model_read", scope);
      check(form->isVisible() && editor && editor->property("validationCode") == "INVALID_FIELD" &&
            editor->property("validationField") == "youngs_modulus" &&
            rejected["model_revision"] == 1, "Form invalid field handling diverged");
    }
    field->setText(value);
    check(apply("busy", 1, {update})["code"] == "EDITOR_BUSY", "Live edit overwrote open form");
    if (commit) ok->click();
    else form->reject();
    flush();
  };
  edit("33000", false);
  check(model_session_.revision() == 1, "Cancel changed model revision");
  edit("31000", true);
  check(model_session_.revision() == 2 && apply("stale", 1, {update})["code"] == "REVISION_CONFLICT",
        "Manual confirmation did not invalidate stale writes");
  auto read = call("cae_model_read", scope);
  const auto rows = read["objects"].toArray();
  check(rows.size() == 1 && rows.first().toObject()["object_id"] == key &&
        rows.first().toObject()["params"].toObject()["youngs_modulus"].toString().toDouble() == 31e9,
        "MCP cannot see the manual SI edit");
  check(read["diagnostics"].toArray() == QJsonArray::fromVariantList(collect_workflow_issues()),
        "Workflow diagnostics differ");
  check(apply("fresh", 2, {update})["model_revision"] == 3 &&
        apply("noop", 3, {update})["changed"].toArray().isEmpty() &&
        model_session_.revision() == 3, "MCP patch/no-op failed");
  check(item->data(0, PropertyEditor::kParamsRole).toMap()["youngs_modulus"].toDouble() == 32e9,
        "Patched material did not reach the tree");
  open_property_form(item);
  qApp->processEvents();
  auto* form = floating_property_form_;
  auto* finalYoung = form ? form->findChild<QLineEdit*>("cdpYoungsModulusMpa") : nullptr;
  check(finalYoung && finalYoung->text().toDouble() == 32000.0, "Final form value differs from MCP");
  auto* tabs = form->findChild<QTabWidget*>("propertyEditorTabs");
  check(tabs, "No property editor tabs");
  tabs->setCurrentIndex(1);
  qApp->processEvents();
  check(finalYoung->isVisible(), "MCP material value not visible in Parameters");
  const QDir screenshotDir(qEnvironmentVariable("GMP_SCREENSHOT_DIR"));
  check(form->grab().save(screenshotDir.filePath("M1-material-32000-MPa.png")),
        "Unable to save the manual inspection evidence");
  form->reject();
  flush();
  const QJsonObject rename{{"op", "rename"}, {"object_id", key}, {"name", "M1_verified"}};
  check(apply("rename", 3, {rename})["model_revision"] == 4 && item->text(0) == "M1_verified",
        "Stable-ID rename failed");
  check(apply("delete", 4, {QJsonObject{{"op", "delete"}, {"object_id", key}}})["ok"].toBool() &&
        child_count("Materials") == 0, "Removal did not reach the tree");
  auto* manual = add_child_item(find_root_item("Materials"), "hand_material", "Materials",
                                 values.toVariantMap());
  const auto fresh = call("cae_model_read", scope)["objects"].toArray();
  check(manual && fresh.size() == 1 && fresh.first().toObject()["params"] == values,
        "Manual creation is not visible to MCP");
  auto* section = add_child_item(find_root_item("Sections"), "hand_section", "Sections",
                                  {{"type", "SolidSection"}, {"material", "hand_material"}});
  check(section && commit_object_edit(manual, "updated", values.toVariantMap(), ModelSession::Confirm),
        "Manual rename failed");
  check(section->data(0, PropertyEditor::kParamsRole).toMap()["material"] == "updated",
        "Rename did not propagate to section");
  const auto materialId = model_tree_adapter_->id_for_item(manual);
  remove_item(manual, ModelSession::Confirm);
  check(model_tree_adapter_->item_for_id(materialId) == manual,
        "Menu deleted a referenced material");
  check(apply("blocked", 8, {QJsonObject{{"op", "delete"}, {"object_id", materialId.toString()}}})
            ["code"] == "OBJECT_REFERENCED", "MCP deleted a referenced material");
  const QString csv = QDir::current().absoluteFilePath("tests/fixtures/native-m1/free_out.csv");
  check(QFileInfo::exists(csv), "Missing CSV fixture");
  handle_mcp_bridge_rpc("load_results", {{"csv_file", csv}});
  check(child_count("Results") == 1 && child_count("Jobs") == 0 &&
        model_session_.revision() == 8, "External import fabricated a job or model edit");
  clear_model_tree_children();
  check(call("cae_model_read", scope)["code"] == "SESSION_MISMATCH" &&
        !allow_model_writes_->isChecked(), "Project switch kept a stale session or permission");
  // Exercise the exact two-object handoff recipe in the new session.
  const auto second = call("cae_session_get", {});
  scope = QJsonObject{{"session_id", second["session_id"]}, {"project_uuid", second["project_uuid"]}};
  allow_model_writes_->trigger();
  auto batch = create;
  batch.append(QJsonObject{{"op", "create"}, {"kind", "Sections"}, {"name", "M1_section"},
                           {"alias", "sec"}, {"set", QJsonObject{{"type", "SolidSection"},
                                                                 {"material", "M1_concrete"}}}});
  check(apply("preview", 0, batch, true)["ok"].toBool() && child_count("Materials") == 0 &&
        child_count("Sections") == 0, "Cross-reference preview escaped");
  const auto receipt = apply("first", 0, batch);
  const auto aliases = receipt["aliases"].toObject();
  check(receipt["model_revision"] == 1 && aliases.size() == 2, "Cross-reference batch failed");
  const QJsonObject changeName{{"op", "rename"}, {"name", "M1_concrete_v2"},
                               {"object_id", aliases["mat"]}};
  check(apply("rename", 1, {changeName})["model_revision"] == 2, "MCP rename failed");
  auto sectionRead = scope;
  sectionRead.insert("object_id", aliases["sec"]);
  const auto sections = call("cae_model_read", sectionRead)["objects"].toArray();
  check(sections.size() == 1 && sections.first().toObject()["params"].toObject()["material"] ==
        "M1_concrete_v2", "MCP rename did not update reference");
  allow_model_writes_->setChecked(false);
  refresh_module_pages();
  qInfo("[M1] Live MCP, material form, transactions, workflow and external import passed");
}

}  // namespace gmp
