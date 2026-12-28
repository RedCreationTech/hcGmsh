#include "UiTourRecording.h"
#include "gmp/FloatingPropertyForm.h"
#include "gmp/MainWindow.h"
#include "gmp/McpBridgeServer.h"
#include "gmp/ModelTreeAdapter.h"
#include "gmp/MoosePanel.h"
#include "gmp/PropertyEditor.h"
#include "gmp/SketchDocument.h"
#include "gmp/VtkViewer.h"
#include <QAbstractButton>
#include <QLabel>
#include <QStatusBar>
#include <QTabWidget>

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QTreeWidget>
#include <stdexcept>
#ifdef GMP_ENABLE_GMSH_GUI
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <GProp_GProps.hxx>
#include <TopoDS_Shape.hxx>
#include <cmath>
#endif

namespace gmp {

void MainWindow::run_native_prism_contract(bool sketch) {
  auto check = [](bool ok, const QString& error) {
    if (!ok) throw std::runtime_error(error.toStdString());
  };
  auto flush = [] {
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    qApp->processEvents();
  };
  action_new_->trigger();
  project_path_ =
      QDir(qEnvironmentVariable("GMP_SCREENSHOT_DIR"))
          .filePath(sketch ? "hello.gmp.yaml" : "M2 prism.gmp.yaml");
  check(save_project(project_path_), "Save empty project failed");
  McpBridgeServer bridge;
  bridge.set_handler([this](const QString& method, const QJsonObject& params) {
    return handle_mcp_bridge_rpc(method, params);
  });
  const QString token = core::ObjectId::generate().toString();
  bridge.set_auth_token(token);
  check(bridge.start(0), "Cannot start isolated bridge");
  QProcess server;
  auto env = QProcessEnvironment::systemEnvironment();
  env.insert("GMP_MCP_BRIDGE_TOKEN", token);
  if (sketch) {
    env.insert("GMP_GMSH_EXECUTABLE", project_path_ + ".missing");
    env.insert("PATH", QCoreApplication::applicationDirPath());
  }
  server.setProcessEnvironment(env);
  server.start(QCoreApplication::applicationDirPath() + "/gmp_mcp",
               {"--gui-bridge", QString("http://127.0.0.1:%1").arg(bridge.port())});
  check(server.waitForStarted(), "Could not start gmp_mcp");
  int sequence = 0;
  auto rpc = [&](QString method, QJsonObject params) {
    QJsonObject request{{"id", ++sequence}, {"jsonrpc", "2.0"}, {"method", method}, {"params", params}};
    server.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + "\n");
    QElapsedTimer time;
    time.start();
    while (!server.canReadLine() && time.elapsed() < 30000 && server.state() == QProcess::Running)
      qApp->processEvents(QEventLoop::AllEvents, 10);
    auto response = QJsonDocument::fromJson(server.readLine()).object();
    check(response["id"] == sequence && response.contains("result"), "stdio RPC failed: " + method);
    return response["result"].toObject();
  };
  rpc("initialize", {{"protocolVersion", "2024-11-05"}});
  auto tools = rpc("tools/list", {})["tools"].toArray();
  check(tools.size() == 49, "Stale gmp_mcp binary");
  auto call = [&](QString name, QJsonObject args, QString expected = {}) {
    auto result = rpc("tools/call", {{"name", name}, {"arguments", args}});
    const auto raw = result["content"].toArray().first().toObject()["text"].toString();
    auto data = QJsonDocument::fromJson(raw.toUtf8()).object();
    check(expected.isEmpty() ? data["ok"].toBool() : data["code"] == expected, name + ": " + raw);
    return data;
  };
  allow_model_writes_->setChecked(true);
  const bool filming = qEnvironmentVariableIsSet("GMP_PART_RECORD");
  const QString clip = qEnvironmentVariable("GMP_SCREENSHOT_DIR") +
                       (sketch ? "/sketch" : "/native");
  QTimer recorder;
  QPoint pointer(-30, -30);
  QElapsedTimer clock;
  if (filming) recordTourWindow(this, recorder, clock, pointer, clip);
  auto hold = [&](int ms = 2400) {
    if (!filming) return;
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
  };
  auto mark = [&](const QString& text) {
    if (!filming) return;
    QFile out(clip + "/steps.txt");
    check(out.open(QIODevice::Append), "step file");
    QTextStream(&out) << clock.elapsed() << " " << text << "\n";
    qInfo().noquote() << text;
  };
  if (!sketch)
    mark("01  cae_session_get    "
         "启动独立客户端，核对工程、版本、权限和十项原生能力");
  auto state = call("cae_session_get", {});
  check(state["capabilities"].toArray().size() == 10 &&
            state["write_enabled"].toBool(),
        "Missing M2 tools");
  QJsonObject scope{{"project_uuid", state["project_uuid"]}, {"session_id", state["session_id"]}};
  auto write = [&](QString tool, QJsonObject extra, QString expected = {}) {
    for (const auto& key : scope.keys()) extra.insert(key, scope.value(key));
    extra.insert("expected_revision", call("cae_session_get", {})["model_revision"]);
    extra.insert("request_id", QString::number(sequence));
    return call(tool, extra, expected);
  };
  if (sketch) {
    auto step = [&](const QString &title) {
      mark(title);
      statusBar()->showMessage(title);
      flush();
      hold(3300);
    };
    const QString draw = "cae_sketch_draw", extrude = "cae_part_extrude";
    for (auto name : {draw, extrude}) {
      check(state["capabilities"].toArray().contains(name),
            "missing native capability " + name);
      bool found = false;
      for (auto tool : tools)
        if (tool.toObject()["name"] == name)
          found = true;
      check(found, "missing MCP tool " + name);
    }
    QFile sample(":/examples/mcp/dogbone.json");
    check(sample.open(QIODevice::ReadOnly), "missing dogbone example");
    auto profile = QJsonDocument::fromJson(sample.readAll()).object();
    auto shapes = profile["entities"].toArray();
    check(shapes.size() == 8, "dogbone example");
    auto read = [&](QString kind) {
      QJsonObject args = scope;
      args.insert("kind", kind);
      return call("cae_model_read", args)["objects"].toArray();
    };
    auto expect = [&](QString kind, QString id) {
      auto objects = read(kind);
      check(objects.size() == 1 && objects[0].toObject()["object_id"] == id,
            "wrong " + kind);
      return objects[0].toObject()["params"].toObject();
    };
    step("独立 MCP 进程连接空白工程，读取版本与绘图能力");
    allow_model_writes_->setChecked(false);
    write(draw, profile, "READ_ONLY");
    allow_model_writes_->setChecked(true);
    auto draft = profile;
    draft["dry_run"] = true;
    auto preview = write(draw, draft);
    check(preview["entity_count"] == 12 && preview["closed_loops"] == 1 &&
              preview["model_revision"] == state["model_revision"] &&
              read("Sketches").isEmpty(),
          "dry run mutated model");
    draft["entities"] = QJsonArray{
        QJsonObject{
            {"type", "rectangle"},
            {"points", QJsonArray{QJsonArray{-25, -10}, QJsonArray{25, 10}}}},
        QJsonObject{
            {"type", "circle"}, {"center", QJsonArray{0, 0}}, {"radius", 2}}};
    auto ring = write(draw, draft);
    check(ring["entity_count"] == 5 && ring["closed_loops"] == 2,
          "rectangle with hole");
    draft["entities"] = QJsonArray{QJsonObject{
        {"type", "spline"},
        {"points", QJsonArray{QJsonArray{0, 0}, QJsonArray{2, 3},
                              QJsonArray{4, 5}, QJsonArray{10, 5}}}}};
    check(write(draw, draft)["entity_count"] == 1, "spline");
    draft.remove("dry_run");
    auto malformed = shapes;
    malformed.append(QJsonObject{
        {"type", "line"},
        {"points", QJsonArray{QJsonArray{0, 0}, QJsonArray{0, 0}}}});
    draft["entities"] = malformed;
    write(draw, draft, "INVALID_ENTITY");
    check(read("Sketches").isEmpty(), "partial sketch after invalid segment");
    step("预演十二个图元和一个闭环，拒绝未授权写入与零长度线段");
    QJsonArray first;
    for (int j = 0; j < 4; ++j)
      first.append(shapes[j]);
    auto args = scope;
    args["name"] = profile["name"];
    args["entities"] = first;
    args["expected_revision"] = state["model_revision"];
    args["request_id"] = "dogbone-first";
    auto created = call(draw, args);
    const QString sketchId = created["sketch_id"].toString();
    check(!sketchId.isEmpty() && created["closed_loops"] == 0 &&
              created["entity_count"] == 6 &&
              call(draw, args)["replayed"].toBool(),
          "draw or replay");
    args["request_id"] = "stale";
    call(draw, args, "REVISION_CONFLICT");
    step("先画左夹持端、下侧圆弧和标距段，检查开口");
    QJsonObject solid{
        {"name", "Dogbone"}, {"sketch_id", sketchId}, {"depth", 5}};
    write(extrude, solid, "EXTRUSION_FAILED");
    check(read("Parts").isEmpty() && read("Features").isEmpty(),
          "open extrusion leaked");
    step("开放轮廓拒绝拉伸，保留原草图");
    QJsonArray second;
    for (int j = 4; j < 8; ++j)
      second.append(shapes[j]);
    QJsonObject more{{"sketch_id", sketchId}, {"entities", second}};
    auto done = write(draw, more);
    check(done["closed_loops"] == 1 && done["open_or_branch_points"] == 0 &&
              done["entity_count"] == 12 && done["sketch_id"] == sketchId,
          "append");
    SketchDocument doc;
    check(
        doc.from_yaml_string(expect("Sketches", sketchId)["data"].toString()) &&
            doc.entity_count() == 12 && doc.closed_loops().size() == 1,
        "stored sketch");
    check(viewer_->sketch_document() &&
              viewer_->sketch_document()->entity_count() == 12,
          "sketch preview missing");
    step("按同一草图编号续画，八条直线和四段圆弧组成闭环");
    auto result = write(extrude, solid);
    const auto partId = result["part_id"].toString(),
               featureId = result["feature_id"].toString();
    auto part = expect("Parts", partId),
         feature = expect("Features", featureId);
    check(!partId.isEmpty() && !featureId.isEmpty() &&
              part["sketch"] == profile["name"] &&
              feature["type"] == "Extrude" && feature["part"] == "Dogbone" &&
              feature["distance"].toVariant().toDouble() == 5 &&
              QFileInfo(part["brep"].toString()).size() > 0 &&
              QFileInfo(part["mesh"].toString()).size() > 0,
          "native extrusion");
#ifdef GMP_ENABLE_GMSH_GUI
    TopoDS_Shape body;
    BRep_Builder builder;
    check(BRepTools::Read(body, part["brep"].toString().toUtf8().constData(),
                          builder), "dogbone BREP");
    GProp_GProps properties;
    BRepGProp::VolumeProperties(body, properties);
    // Grip ends, parallel gauge and two 5 x 20 transitions minus four
    // quarter-circles. This also catches accidentally reversed arcs.
    const double expectedVolume = (40 * 20 + 50 * 10 + 10 * 20 - 25 * std::acos(-1.)) * 5;
    check(std::abs(properties.Mass() - expectedVolume) < 1e-5, "dogbone volume");
    qInfo("E07AD PASS BREP volume %.9f mm3", properties.Mass());
#endif
    step("沿正 Z 拉伸五毫米，显示原生实体部件");
    check(viewer_->sketch_document() == nullptr,
          "sketch overlay after extrusion");
    write(draw, more, "SKETCH_IN_USE");
    write(extrude, solid, "DUPLICATE_NAME");
    check(save_project(project_path_) && load_project(project_path_),
          "dogbone save/reopen");
    auto reopened = call("cae_session_get", {});
    scope["session_id"] = reopened["session_id"];
    scope["project_uuid"] = reopened["project_uuid"];
    check(expect("Sketches", sketchId)["data"].toString() ==
                  doc.to_yaml_string() &&
              expect("Features", featureId)["sketch"] == profile["name"] &&
              expect("Parts", partId)["feature"] == part["feature"],
          "reopen associations");
    step("保存重开，回读草图、特征和部件的稳定编号与关联");
    auto sketchItem =
        model_tree_adapter_->item_for_id(core::ObjectId(sketchId));
    check(sketchItem != nullptr, "sketch item");
    emit model_tree_->itemDoubleClicked(sketchItem, 0);
    flush();
    check(active_sketch_doc_ && active_sketch_doc_->entity_count() == 12,
          "manual sketch edit");
    allow_model_writes_->setChecked(true);
    write(draw, profile, "EDITOR_BUSY");
    step("进入手工草图编辑器，编辑期间拒绝并发写入");
    auto cancel = findChild<QAbstractButton *>("sketchCancel");
    check(cancel, "missing sketch cancel");
    cancel->click();
    flush();
    check(!active_sketch_doc_, "cancel sketch");
    allow_model_writes_->setChecked(false);
    server.closeWriteChannel();
    check(server.waitForFinished(), "MCP process exit");
    qInfo("E07AD PASS MCP 49 tools, native dogbone 12 edges, one loop, +5 mm, "
          "append, save, reopen, edit, permissions and rollback");
    qInfo("native_sketch_contract PASS");
    return;
  }
  auto input = [&](QString action, QString expected = {}) {
    return write("cae_input", {{"action", action}}, expected);
  };
  hold();
  mark("02  cae_model_read    读取已保存的空白工程，记录对象数和模型版本");
  auto empty = call("cae_model_read", scope);
  // Saving the blank project registers its input case even before geometry exists.
  check(empty["model_revision"] == state["model_revision"], "initial revision mismatch");
  for (auto entry : empty["objects"].toArray())
    check(entry.toObject()["kind"] == "Input Cases", "unexpected object before prism creation");
  hold();
  mark("03  cae_thermal_prism    创建自由热膨胀棱柱，重复创建应被拒绝");
  auto created = write("cae_thermal_prism", {});
  auto ids = created["aliases"].toObject();
  check(ids.size() == 21 && child_count("Materials") == 3 && child_count("Selections") == 5,
        "Native objects missing");
  write("cae_thermal_prism", {}, "PROJECT_NOT_EMPTY");
  input("validate", "INPUT_INVALID");
  hold();
  mark("04  cae_mesh_generate    划分三维网格，核对五个物理组和网格指纹");
  write("cae_mesh_generate", {});
  if (filming) {
    module_tabs_->setCurrentIndex(9);
    viewer_->set_mesh_file(mesh_snapshot_.mesh_path);
  }
  hold();
  const auto hash = mesh_snapshot_.mesh_sha256;
  check(mesh_snapshot_.groups.size() == 5 && mesh_snapshot_.mesh_dim == 3 && hash.size() == 64, "Missing mesh groups");
  for (const auto& group : mesh_snapshot_.groups)
    check(group.is_valid() && group.dim == (group.name == "concrete" ? 3 : 2), group.name);
  qInfo("M2 mesh %d nodes, %d elements, %s", mesh_snapshot_.node_count, mesh_snapshot_.element_count, qPrintable(hash));
  input("validate");
  mark("05  cae_input    验证、预览与生成，核对 313.15 K 以及重复生成的输入编号");
  const auto preview = input("preview")["input_text"].toString().trimmed();
  const auto r20 = input("generate");
  check(preview == r20["input_text"].toString().trimmed() && preview.contains("313.15"), "Preview mismatch");
  check(input("generate")["input_case"] == r20["input_case"] && child_count("Input Cases") == 1,
        "Duplicate or unstable input registration");
  hold();
  if (filming) {
    mark("22  capture_viewport_snapshot    请求当前视口并验证 PNG 内容");
    auto photo = rpc("tools/call", {{"name","capture_viewport_snapshot"},
        {"arguments",QJsonObject{{"target","viewport"}}}});
    bool png = false;
    for (auto value : photo["content"].toArray()) {
      auto item = value.toObject();
      if (item["mimeType"]=="image/png")
        png = !QImage::fromData(QByteArray::fromBase64(item["data"].toString().toLatin1()), "PNG").isNull();
    }
    check(png, "invalid MCP screenshot");
    hold();
    mark("31  record_gui_video    通过 MCP 开始录制测试窗口");
    call("record_gui_video", {{"action","start"},{"output_path",clip+"/bridge.mp4"},{"fps",10}});
    hold();
    mark("30  control_gui_viewport    让镜头逐步旋转，再按等轴视图复位");
    for (int i=0;i<6;++i) {
      call("control_gui_viewport", {{"azimuth",9.0},{"elevation",2.0}});
      hold(370);
    }
    call("control_gui_viewport", {{"view_preset",4}});
    hold(700);
    auto stop=call("record_gui_video", {{"action","stop"}});
    check(stop["frames"].toInt()>0 && stop["size_bytes"].toInteger()>0, "record GUI");
    qInfo() << "PASS MCP PNG control recording" << stop["frames"].toInt();
  }
  mark("输入保护    对调物理组，确认指纹检查阻止错误输入");
  QFile mesh(mesh_snapshot_.mesh_path);
  check(mesh.open(QIODevice::ReadOnly), "Missing bar.msh");
  const QByteArray original = mesh.readAll();
  mesh.close();
  auto write_mesh = [&](const QByteArray& bytes) {
    check(mesh.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
          mesh.write(bytes) == bytes.size(), "Mesh fixture write failed");
    mesh.close();
  };
  auto swapped = original;
  swapped.replace("\"left\"", "\"swap\"").replace("\"right\"", "\"left\"").replace("\"swap\"", "\"right\"");
  check(swapped != original && original.contains("2.2 0 8"), "Expected ASCII physical names");
  write_mesh(swapped);
  check(input("generate", "INPUT_INVALID")["error"].toString().contains("fingerprint"),
        "Swapped groups were not blocked");
  write_mesh(original);
  hold();
  mark("人工接手    在变量编辑器中试改温升，取消后读回原对象");
  auto edit = [&](const QString& path, QString control, QString value, bool accept) {
    auto* root = find_root_item(path.section('/',0,0));
    QTreeWidgetItem* item = nullptr;
    for (int i = 0; i < root->childCount(); ++i)
      if (root->child(i)->text(0) == path.section('/',1)) item = root->child(i);
    check(item != nullptr, "Missing " + path);
    model_tree_->setCurrentItem(item);
    model_tree_->itemDoubleClicked(item, 0);
    flush();
    auto* form = floating_property_form_;
    // Dedicated CAE editors replace the generic parameter tabs for these kinds.
    if (!form && control.isEmpty() && !accept) {
      const auto kind = path.section('/', 0, 0);
      const auto field = kind == "Materials" ? "materialOk" :
                         kind == "Sections" ? "sectionOk" : "caeMessage";
      QPointer<QDialog> editor;
      for (auto* dialog : findChildren<QDialog*>()) {
        if (dialog->isVisible() && dialog->findChild<QWidget*>(field)) {
          editor = dialog;
          break;
        }
      }
      qInfo() << "editor route" << path << editor << (model_tree_->currentItem()==item);
      check(editor, "Missing CAE editor for " + path);
      if (auto name = editor->findChild<QLineEdit*>("caeName"))
        check(name->text() == path.section('/',1), "Wrong editor target for " + path);
      else
        check(model_tree_->currentItem() == item, "Missing selected target " + path);
      qInfo().noquote() << "CAE editor" << path << editor->windowTitle();
      editor->reject();
      flush();
      check(!editor || !editor->isVisible(), "CAE editor did not close: " + path);
      return;
    }
    check(form && form->isVisible(), "No property form for " + path);
    auto* tabs = form->findChild<QTabWidget*>("propertyEditorTabs");
    check(tabs != nullptr, "Missing tabs " + path);
    tabs->setCurrentIndex(1);
    auto* quick = form->findChild<QWidget*>("propertyQuickParametersBox");
    check(quick && quick->isVisible(), "Missing quick parameters " + path);
    if (!control.isEmpty()) {
      auto* field = form->findChild<QLineEdit*>(control);
      check(field && field->isVisible(), "No visible " + control + " for " + path);
      if (control == "temperatureRiseK") check(field->text().toDouble() == 20, "Bad derived temperature");
      field->setText(value);
      if (control == "temperatureRiseK")
        check(form->findChild<QLineEdit*>("variableInitial")->text().toDouble() == 323.15, "Bad absolute temperature");
    }
    if (control == "temperatureRiseK") hold();
    if (accept) form->findChild<QPushButton*>("propertyFormOk")->click();
    else form->reject();
    flush();
    check(!floating_property_form_, "Form did not close: " + path);
  };
  const auto before = call("cae_model_read", scope);
  edit("Variables/T", "temperatureRiseK", "30", false);
  for (const auto& path : ids.keys()) {
    if (!path.startsWith("Assembly/") && !path.startsWith("Selections/") && path != "Variables/T")
      edit(path, {}, {}, false);
  }
  check(before["objects"] == call("cae_model_read", scope)["objects"], "Cancelled edit changed model");
  mark("人工确认    温升由 20 改为 30 K，检查初始温度变为 323.15 K");
  edit("Variables/T", "temperatureRiseK", "30", true);
  action_sync_->trigger();
  QString expected = preview;
  expected.replace("313.15", "323.15");
  check(moose_panel_->input_text().trimmed() == expected && mesh_snapshot_.mesh_sha256 == hash,
        "Manual R30 changed more than temperature");
  auto patch = [&](QString name, QString key, QString value) {
    QJsonObject op{{"op", "update"}, {"object_id", ids[name]}, {"set", QJsonObject{{key, value}}}};
    write("cae_model_apply", {{"operations", QJsonArray{op}}});
  };
  mark("06  cae_model_apply    以对象 ID 更新温度，核对人工与 MCP 输入一致");
  patch("Variables/T", "initial_condition", "313.15");
  hold();
  check(input("generate")["input_text"].toString().trimmed() == preview, "R20 not reproducible");
  patch("Variables/T", "initial_condition", "323.15");
  check(input("generate")["input_text"].toString().trimmed() == expected &&
        mesh_snapshot_.mesh_sha256 == hash, "MCP R30 differs from manual");
  patch("BC/left_x", "boundary", "right");
  input("generate", "INPUT_INVALID");
  patch("BC/left_x", "boundary", "left");
  mark("重划网格    更改长度使旧网格失效，重新生成并保存重开");
  edit("Parts/bar", "prismLength", "1.2", true);
  hold();
  input("generate", "INPUT_INVALID");
  action_mesh_->trigger();
  check(mesh_snapshot_.mesh_sha256 != hash, "Manual remesh failed");
  input("generate");
  check(child_count("Mesh") == 1 && child_count("Input Cases") == 1 && !child_count("Jobs"),
        "Repeated mesh or input created spurious objects");
  check(save_project(project_path_) && load_project(project_path_), "Cannot save and reopen native prism");
  check(preview_input().errors.isEmpty() && child_count("Materials") == 3 &&
        child_count("Input Cases") == 1, "Reopened prism failed validation: " + preview_input().errors.join(", "));
  const auto old_path = mesh_snapshot_.mesh_path;
  action_new_->trigger();
  project_path_ = QDir(qEnvironmentVariable("GMP_SCREENSHOT_DIR")).filePath("Manual prism.gmp.yaml");
  check(save_project(project_path_), "Cannot create second project");
  auto* create = findChild<QAction*>("thermalPrismAction");
  check(create && !allow_model_writes_->isChecked(), "Manual entry point or permission reset missing");
  create->trigger();
  check(child_count("Materials") == 3 && child_count("BC") == 3, "Manual creation incomplete");
  action_mesh_->trigger();
  action_sync_->trigger();
  auto manual = moose_panel_->input_text().trimmed();
  manual.replace(mesh_snapshot_.mesh_path, old_path);
  check(manual == preview, "Manual and MCP models did not produce equivalent R20 inputs");
  check(save_project(project_path_), "Cannot save manual project");
  check(!workflow_status_label_->text().contains("缺失") &&
        !workflow_status_label_->text().contains("missing"), "Misleading load/job status");
  mark("交接完成    新建手工工程核对同温升输入，无远端提交");
  hold(3000);
  server.closeWriteChannel();
  check(server.waitForFinished(), "stdio server did not exit");
  qInfo("M2 native prism contract passed: stdio MCP, Gmsh, manual forms, R20/R30, remesh, reopen.");
}
}  // namespace gmp
