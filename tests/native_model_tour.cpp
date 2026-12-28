#include "gmp/MainWindow.h"
#include "UiTourRecording.h"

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
  action_new_->trigger();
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
  // Exercise the same button instances and authenticated bridge as the desktop.
  {
    QTemporaryDir work;
    check(work.isValid(), "Cannot isolate project files");
    const auto out = qEnvironmentVariable("GMP_SCREENSHOT_DIR");
    const bool record = qEnvironmentVariableIsSet("GMP_PART_RECORD");
    QTimer recorder;
    QElapsedTimer clock;
    QPoint pointer;
    QFile steps(out + "/project_files/steps.txt");
    if (record) {
      recordTourWindow(this, recorder, clock, pointer, out + "/project_files");
      check(steps.open(QFile::WriteOnly), "Cannot record steps");
    }
    auto mark = [&](const QString& label) {
      statusBar()->showMessage(label);
      qApp->processEvents();
      if (!record) return;
      QTextStream(&steps) << clock.elapsed() << " " << label << "\n";
      QEventLoop loop;
      QTimer::singleShot(3450, &loop, &QEventLoop::quit);
      loop.exec();
    };
    const auto ids = QStringLiteral(
        "solidExtrude shellExtrude shellFromSolid cutExtrude cellPartition "
        "newMaterial editElastic newSection assignSection sectionManager "
        "materialOrientation beamOrientation previewInput instanceCreate instanceTranslate "
        "instanceRotate instanceMirror instanceLinear instanceRadial instanceSet "
        "instancePartition instanceBuild instanceIsolate mcPartSeed mcEdgeSeed "
        "mcControls mcType mcGenerate meshVerify verifySavedSets").split(' ');
    for (const auto& id : ids) {
      auto* b = findChild<QToolButton*>(id);
      check(b, qPrintable("Missing command " + id));
      const auto font = b->font();
      QFont large(font);
      large.setPixelSize(26);
      b->setFont(large);
      check(b->toolButtonStyle() == Qt::ToolButtonIconOnly &&
            !b->icon().pixmap(b->iconSize()).isNull() && b->size().width() >= b->iconSize().width() &&
            b->size().height() >= b->iconSize().height() && !b->accessibleName().isEmpty() &&
            !b->toolTip().isEmpty(), qPrintable("Clipped or missing icon " + id));
      b->setFont(font);
    }
    auto showTools = [&](int tab, const QString& id) {
      module_tabs_->setCurrentIndex(tab);
      qApp->processEvents();
      auto* b = findChild<QToolButton*>(id);
      check(b && b->isVisible(), qPrintable("Hidden command " + id));
      auto* bar = findChild<QWidget*>("moduleToolbar");
      check(bar, "No quick commands");
      int count = 0;
      for (auto* command : bar->findChildren<QPushButton*>()) {
        if (!command->isVisible()) continue;
        ++count;
        check(!command->icon().pixmap(20, 20).isNull() && command->text().isEmpty() &&
              !command->accessibleName().isEmpty() && !command->toolTip().isEmpty() &&
              bar->rect().contains(command->mapTo(bar, command->rect().bottomRight())),
              qPrintable("Invalid quick command " + command->accessibleName()));
      }
      if (tab == 1 || tab == 2) check(count == (tab == 1 ? 3 : 4), "Missing shortcuts");
      pointer = b->mapTo(this, b->rect().center());
      mark(b->toolTip());
      grab().save(out + "/" + id + ".png");
    };
    showTools(1, "solidExtrude");
    showTools(2, "assignSection");
    showTools(5, "instanceLinear");
    showTools(9, "mcEdgeSeed");
    module_tabs_->setCurrentIndex(1);
    pointer = statusBar()->mapTo(this, QPoint(4, 10));
    const auto current = call("cae_session_get", {});
    const auto path = work.filePath("中文/hello.gmp.yaml");
    QJsonObject args{{"session_id", current["session_id"]}, {"project_uuid", current["project_uuid"]},
                     {"expected_revision", 0}, {"request_id", "save"}, {"project_path", path}};
    auto save = [&] { return call("cae_project_save_as", args); };
    check(save()["code"] == "READ_ONLY" && !QFile::exists(path), "Save bypassed permission");
    allow_model_writes_->trigger();
    args["expected_revision"] = 1;
    check(save()["code"] == "REVISION_CONFLICT" && !QFile::exists(path), "Stale save accepted");
    args["expected_revision"] = 0;
    const auto saved = save();
    check(saved["ok"].toBool() && saved["gui_synced"].toBool() && !project_dirty_ &&
          project_path_ == path && save()["replayed"].toBool(), "Save or replay failed");
    ProjectData disk;
    QString error;
    check(project_store_.load_file(path, &disk, &error) && disk.model_entries.empty() &&
          disk.native_workflow.value("project_uuid").toString() == current["project_uuid"].toString(),
          "Save As did not preserve empty document identity");
    mark("cae_project_save_as   hello.gmp.yaml   空白工程已保存");
    args["request_id"] = "collision";
    check(save()["code"] == "PROJECT_EXISTS", "Overwrote existing project");
    mark("PROJECT_EXISTS   同名文件已保护");
    args["request_id"] = "new";
    args["project_path"] = work.filePath("blank.gmp.yaml");
    args["sync_gui"] = true;
    set_project_dirty(true);
    check(call("cae_project_create", args)["code"] == "UNSAVED_CHANGES" &&
          !QFile::exists(args["project_path"].toString()), "Discarded unsaved changes");
    set_project_dirty(false);
    const auto fresh = call("cae_project_create", args);
    check(fresh["gui_synced"].toBool() && !fresh["write_enabled"].toBool(true) &&
          !fresh["dirty"].toBool(true) && fresh["project_uuid"] != current["project_uuid"] &&
          fresh["session_id"] != current["session_id"] && fresh["model_revision"] == 0 &&
          fresh["project_path"] == args["project_path"] && fresh["object_count"] == 0 &&
          call("cae_project_create", args)["code"] == "SESSION_MISMATCH", "Unsafe new project");
    mark("cae_project_create   blank.gmp.yaml   已切换新工程");
    QJsonObject read{{"session_id", fresh["session_id"]}, {"project_uuid", fresh["project_uuid"]}};
    const auto model = call("cae_model_read", read);
    check(model["ok"].toBool() && model["objects"].toArray().isEmpty() &&
          !model["write_enabled"].toBool(true), "Blank project readback failed");
    mark("cae_model_read   Model-1   版本 0   对象 0   只读");
    recorder.stop();
    qInfo("E07AC PASS 30 command icons, 26px font, four modules");
    qInfo("MCP PASS Save As, replay, collision, stale revision, dirty guard, create, readback");
    action_new_->trigger();
  }
  // M1 exercises FloatingPropertyForm's SI conversion and validation directly.
  // The CAE material editor normally intercepts this kind before the form opens.
  QScopedValueRollback<decltype(cae_editor_)> formRoute(cae_editor_, nullptr);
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
  qInfo("native_model_session_contract PASS");
  qInfo("[M1] Live MCP, material form, transactions, workflow and external import passed");
}

}  // namespace gmp
