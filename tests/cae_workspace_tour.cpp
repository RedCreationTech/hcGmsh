#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "UiTourRecording.h"
#include "gmp/GmshPanel.h"
#include "gmp/MainWindow.h"
#include "gmp/MoosePanel.h"
#include "gmp/McpBridgeServer.h"
#include "gmp/McpServer.h"
#include <QJsonArray>
#include "gmp/PropertyEditor.h"
#include "gmp/SketchDocument.h"
#include "gmp/VtkViewer.h"
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepTools.hxx>

#include <QScopeGuard>
#include <stdexcept>
namespace gmp {
void MainWindow::run_cae_contract(const QString &dir, int scenario) {
  action_new_->trigger();
  QString stage = QStringList{"steps",    "jobs",   "pattern",
                              "profiles", "models", "exchange"}[scenario],
          clip = dir + "/" + stage;
  bool recording = qEnvironmentVariableIsSet("GMP_PART_RECORD");
  auto check = [&](bool x, QString why) {
    if (x)
      return;
    grab().save(dir + "/failure.png");
    for (auto b : findChildren<QDialog *>("caeDialog"))
      if (b->isVisible())
        b->grab().save(dir + "/error.png");
    throw std::runtime_error(
        (why + " " + statusBar()->currentMessage()).toStdString());
  };
  QTimer recorder;
  QPoint pointer;
  QElapsedTimer clock;
  auto wait = [&](int ms = 610) {
    QEventLoop loop;
    QTimer::singleShot(recording ? ms : 110, &loop, &QEventLoop::quit);
    loop.exec();
  };
  auto mark = [&](QString title) {
    if (!recording)
      return;
    QFile f(clip + "/steps.txt");
    check(f.open(QIODevice::Append), "steps");
    QTextStream(&f) << clock.elapsed() << " " << title << "\n";
  };
  auto get = [&](QString name) -> QWidget * {
    for (auto b : findChildren<QWidget *>(name))
      if (b->isVisible())
        return b;
    check(false, "missing " + name);
    return nullptr;
  };
  auto click = [&](QWidget *b, QPoint pt) {
    auto global = b->mapToGlobal(pt);
    pointer = mapFromGlobal(global);
    for (auto t : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
      QMouseEvent e(t, pt, global, Qt::LeftButton,
                    t == QEvent::MouseButtonPress ? Qt::LeftButton
                                                  : Qt::NoButton,
                    Qt::NoModifier);
      QApplication::sendEvent(b, &e);
    }
    wait();
  };
  auto button = [&](QString key) {
    auto b = get(key);
    check(b->isEnabled(), "disabled " + key);
    click(b, b->rect().center());
  };
  auto input = [&](QString key, QString value) {
    auto e = qobject_cast<QLineEdit *>(get(key));
    check(e && e->isEnabled(), "input " + key);
    e->setText(value);
    wait(360);
  };
  auto select = [&](QString key, int i) {
    auto b = qobject_cast<QComboBox *>(get(key));
    check(b && i < b->count(), "select " + key);
    b->setCurrentIndex(i);
    wait();
  };
  auto table = [&] { return qobject_cast<QTableWidget *>(get("caeTable")); };
  auto cell = [&](int r, int c) {
    auto t = table();
    check(t && t->item(r, c), "cell " + QString::number(r));
    click(t->viewport(), t->visualItemRect(t->item(r, c)).center());
  };
  auto text = [&](int r, int c) {
    auto t = table();
    return t && t->item(r, c) ? t->item(r, c)->text() : QString();
  };
  auto params = [&](QString k, int i = 0) {
    auto r = find_root_item(k);
    check(r && r->childCount() > i, "missing " + k);
    return r->child(i)->data(0, PropertyEditor::kParamsRole).toMap();
  };
  QString src = QFileInfo(__FILE__).absolutePath() + "/fixtures/cae/";
  auto mesh = src + "bar.msh";
  setProperty("profileDirectory", dir);

  if (scenario == 2 || scenario == 3) {
    auto file = dir + "/Block.brep";
    check(BRepTools::Write(BRepPrimAPI_MakeBox(24, 10, 10).Shape(),
                           QFile::encodeName(file).constData()),
          "BREP");
    add_child_item(find_root_item("Parts"), "Block-A", "Parts",
                   {{"brep", file}, {"type", "Part"}});
    auto d = default_params_for_kind("Assembly");
    d["part"] = find_root_item("Parts")->child(0)->text(0);
    d["translate_x"] = 40;
    if (scenario == 2)
      add_child_item(find_root_item("Assembly"), "Block-1", "Assembly", d);
    model_tree_->setCurrentItem(find_root_item("Parts")->child(0));
  } else {
    viewer_->set_mesh_file(mesh);
    upsert_mesh_item(mesh);
    moose_panel_->set_mesh_path(mesh);
    mesh_snapshot_ = {};
    mesh_snapshot_.mesh_path = mesh;
    mesh_snapshot_.mesh_dim = 3;
    int tag = 2;
    for (QString name : {"left", "right", "ysym", "zsym", "concrete"}) {
      PhysicalGroupEntry e;
      e.name = name;
      e.dim = name == "concrete" ? 3 : 2;
      e.tags = {e.dim == 3 ? 1 : tag++};
      e.entity_count = 1;
      mesh_snapshot_.groups << e;
    }
  }
  auto original = dir + "/Model-A.gmp.yaml", copy = dir + "/Model-B.gmp.yaml";
  if (scenario == 4) {
    check(add_child_item(find_root_item("Materials"), "Steel", "Materials",
                         {{"type", "ComputeIsotropicElasticityTensor"},
                          {"youngs_modulus", "210000000000"},
                          {"poissons_ratio", "0.3"}}),
          "steel");
    for (QString key : {"free", "restrained"}) {
      check(add_child_item(find_root_item("Jobs"), key, "Jobs",
                           {{"type", "历史算例"},
                            {"status", "Completed"},
                            {"exodus", src + key + "_out.e"},
                            {"csv", src + key + "_out.csv"}}),
            "job");
    }
    active_model_name_ = "Model-A";
    project_path_ = original;
    check(save_project(original) && load_project(original), "source model");
    set_project_dirty(false);
    refresh_work_context();
  }
  if (scenario == 5) {
    SketchDocument profile;
    for (int i = 0; i < 4; i++) {
      SketchEntity edge;
      edge.p1 = {i == 1 || i == 2 ? 20. : 0., i >= 2 ? 10. : 0.};
      edge.p2 = {i < 2 ? 20. : 0., i == 1 || i == 2 ? 10. : 0.};
      profile.add_entity(edge);
    }
    check(add_child_item(find_root_item("Sketches"), "Rect-A", "Sketches",
                         {{"type", "Sketch2D"},
                          {"plane", "XY"},
                          {"data", profile.to_yaml_string()}}),
          "rectangle");
    auto file = dir + "/Input.brep";
    check(BRepTools::Write(BRepPrimAPI_MakeBox(16, 8, 4).Shape(),
                           QFile::encodeName(file).constData()),
          "BREP source");
    check(add_child_item(find_root_item("Parts"), "Part-A", "Parts",
                         {{"type", "Part"}, {"brep", file}}),
          "part");
    viewer_->set_mesh_file(mesh);
  }
  main_split_->setSizes({235, width() - 235, 0});
  vertical_split_->setSizes({height() - 145, 110});
  auto module = [&](int i) {
    module_tabs_->setCurrentIndex(i);
    wait();
  };
  module(scenario == 0                    ? 6
         : scenario == 1                  ? 10
         : scenario == 2                  ? 5
         : scenario == 3 || scenario == 4 ? 2
         : scenario == 5                  ? 9
                                          : 1);
  if (scenario < 2) {
    viewer_->apply_stage_view(4);
    viewer_->orbit_camera(-12, 5, 1.55);
  }
  wait();
  auto checkBridge = [&] {
    const auto revision = model_session_.revision();
    check(!allow_model_writes_->isChecked(), "self-test must start read only");
    button("mcpTest");
    QElapsedTimer deadline;
    deadline.start();
    while (!get("mcpTest")->isEnabled() && deadline.elapsed() < 17000)
      wait(120);
    auto report = qobject_cast<QLabel *>(get("caeMessage"))->text();
    check(report.contains("MCP 只读自测通过") &&
              !allow_model_writes_->isChecked() &&
              model_session_.revision() == revision,
          "MCP stdio: " + report);
    qInfo().noquote() << report;
    wait(1250);
  };
  if (recording)
    recordTourWindow(this, recorder, clock, pointer, clip);
  if (scenario == 0) {
    mark("创建分析步，核对周期与增量");
    button("caeSteps");
    button("caeNew");
    input("caeName", "Loading");
    button("caeOK");
    check(text(1, 0) == "Loading", "step");
    button("caeClose");
    mark("选择体区域并指定载荷大小");
    module(8);
    button("caeLoads");
    button("caeNew");
    input("caeValue", "12");
    button("caeOK");
    check(text(0, 3) == "已创建", "load");
    button("caeClose");
    button("caeBC");
    button("caeNew");
    select("caeStep", 0);
    button("caeOK");
    check(text(0, 3) == "已传递", "BC propagation");
    button("caeClose");
    mark("指定场输出频率和反力历史区域");
    module(6);
    button("caefield");
    button("caeNew");
    input("caeValue", "0.25");
    button("caeOK");
    button("caeClose");
    button("caehistory");
    button("caeNew");
    select("caeRegion", 1);
    button("caeOK");
    button("caeClose");
    auto result = MooseInputGenerator::generate(generator_input());
    check(result.times.contains("0.25") &&
              result.postprocessors.contains("right_reaction_x") &&
              result.loads.contains("12") && !result.loads.contains("_cae_"),
          "generated input");
    mark("复制步骤，检查继承并在新步骤修改载荷");
    button("caeSteps");
    button("caeCopy");
    input("caeName", "Holding");
    button("caeOK");
    check(text(2, 0) == "Holding" &&
              !MooseInputGenerator::generate(generator_input()).errors.empty(),
          "multi step guard");
    button("caeClose");
    module(8);
    button("caeLoads");
    check(text(0, 4) == "已传递", "propagation");
    cell(0, 4);
    button("caeEdit");
    input("caeValue", "24");
    button("caeOK");
    check(text(0, 4) == "已修改" && params("Loads")["value"].toString() == "12",
          "override leaked");
    mark("停用，恢复，再恢复传递");
    button("caeDisable");
    check(text(0, 4) == "已停用", "deactivate");
    button("caeDisable");
    button("caeReset");
    check(text(0, 4) == "已传递", "reset");
    button("caeClose");
    module(6);
    button("caeSteps");
    cell(2, 0);
    button("caeSuppress");
    check(text(2, 3) == "已抑制", "suppression");
    button("caeClose");
    mark("主从面分色，检查同面冲突与取消");
    module(7);
    button("caeInteractions");
    button("caeNew");
    select("caeSecondary", 0);
    button("caeOK");
    check(qobject_cast<QLabel *>(get("caeMessage"))->text().contains("不同"),
          "duplicate");
    select("caeSecondary", 1);
    button("caeSwap");
    button("caeOK");
    check(params("Interactions")["primary"] == "right", "swap");
    button("caeEdit");
    select("caeKind", 1);
    wait();
    select("caeKind", 2);
    wait();
    button("caeCancel");
    check(params("Interactions")["type"] == "Contact", "cancel");
    button("caeClose");
    qInfo("cae_p1c_steps PASS inheritance=12/24 suppressed=1 frequency=0.25 "
          "primary=right");
  } else if (scenario == 1) {
    mark("新建作业，提交前执行模型校验");
    button("caeJobs");
    button("caeNew");
    input("caeName", "Case-1");
    button("caeOK");
    check(text(0, 2) == "Created" && !active_job_item_, "created job ran");
    bool blocked = false;
    QTimer::singleShot(recording ? 1600 : 200, this, [&] {
      auto report = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      if (report && report->objectName() == "workflowValidationReport") {
        blocked = report->findChild<QTreeWidget *>("workflowValidationIssues")
                      ->topLevelItemCount() > 0;
        report->reject();
      }
    });
    button("caeSubmit");
    check(blocked, "validation report missing");
    check(!active_job_item_ && params("Jobs")["status"] == "Created",
          "blocked job ran");
    button("caeClose");
    mark("载入两次既有热膨胀分析记录");
    auto before = moose_panel_->moose_settings()["mesh_path"];
    for (QString key : {"free", "restrained"}) {

      QVariantMap p{{"type", "历史算例"},
                    {"status", "Completed"},
                    {"mesh", mesh},
                    {"input", src + key + ".i"},
                    {"exodus", src + key + "_out.e"},
                    {"log", src + key + ".txt"}};
      check(add_child_item(find_root_item("Jobs"), key, "Jobs", p),
            "job fixture");
    }
    module(10);
    button("caeJobs");
    for (int i : {1, 2}) {
      mark(i == 1 ? "自由膨胀，检查输入、网格与场结果"
                  : "约束膨胀，切换结果与时程，保留当前模型");
      cell(i, 0);
      button("caeEdit");
      auto t = qobject_cast<QTabWidget *>(get("caeMonitor"));
      for (int j : {1, 2})
        click(t->tabBar(), t->tabBar()->tabRect(j).center());
      button("caeResults");
      wait(1200);
      check(viewer_->current_file() == params("Jobs", i)["exodus"].toString(),
            "result source");
      check(!viewer_->findChild<QWidget *>("viewerArrays")->isVisible() &&
                get("caePrimaryField"),
            "legacy result UI");
      select("caeCurve", 2);
      wait(950);
      button("caeBack");
      check(moose_panel_->moose_settings()["mesh_path"] == before,
            "model mesh changed");
    }
    button("caeClose");
    mark("从结果树重开场结果，检查主变量与窗口");
    auto file = src + "free_out.e";
    upsert_result_item(file, "free");
    auto item = find_child_by_param(find_root_item("Results"), "path", file);
    check(item, "result tree");
    model_tree_->setCurrentItem(item);
    model_tree_->itemDoubleClicked(item, 0);
    wait(1450);
    check(viewer_->current_file() == file && get("caeCurve") &&
              get("caePrimaryField") && !results_work_window_->isVisible() &&
              !visualization_work_window_->isVisible() &&
              !findChild<QWidget *>("caeField"),
          "result reopening");
    button("caeBack");
    button("caeClose");
    qInfo("cae_p1c_jobs PASS created=1 historical=2 jobs_started=0 "
          "result_reopen=1");
  } else if (scenario == 2) {
    auto instances = find_root_item("Assembly");
    auto start = [&] {
      button("instanceRadial");
      auto view = viewer_->findChild<QWidget *>("sketchSurface");
      check(view, "viewport");
      click(view, view->rect().center());
      button("instanceDone");
      wait(950);
      check(viewer_->property("assemblyActorCount").toInt() == 4,
            "radial preview");
    };
    mark("选取原实例，预览整圆四等分");
    start();
    mark("缩小总角度，反转并取消");
    auto a = qobject_cast<QDoubleSpinBox *>(get("radialAngle"));
    a->setValue(180);
    wait(950);
    button("radialReverse");
    wait(800);
    button("instanceCancel");
    check(instances->childCount() == 1 &&
              viewer_->property("assemblyActorCount").toInt() == 1,
          "radial cancel");
    mark("确认阵列，检查位置与工程重开");
    start();
    button("instanceOk");
    wait();
    check(instances->childCount() == 4 &&
              std::abs(params("Assembly", 1)["translate_y"].toDouble() - 40) <
                  1e-6 &&
              std::abs(params("Assembly", 2)["translate_x"].toDouble() + 40) <
                  1e-6 &&
              std::abs(params("Assembly", 3)["translate_y"].toDouble() + 40) <
                  1e-6,
          "radial distribution");
    auto file = dir + "/ring.gmp.yaml";
    check(save_project(file) && load_project(file), "reopen array");
    module(5);
    wait(1250);
    check(find_root_item("Assembly")->childCount() == 4 &&
              viewer_->property("assemblyActorCount").toInt() == 4,
          "reopen actors");
    qInfo("cae_p1d_pattern PASS preview=4 cancel=1 reopen=4");
  } else if (scenario == 3) {
    mark("创建各向同性材料与均质实体截面");
    button("newMaterial");
    input("elasticE", "210000000000");
    input("elasticNu", "0.3");
    button("materialOk");
    button("newSection");
    select("sectionCategory", 2);
    check(!get("sectionContinue")->isEnabled(), "beam must be gated");
    select("sectionCategory", 0);
    button("sectionContinue");
    button("sectionOk");
    check(params("Sections")["material"] ==
              find_root_item("Materials")->child(0)->text(0),
          "material link");
    mark("填写正交各向异性刚度，拒绝非正定矩阵");
    button("newMaterial");
    select("elasticType", 1);
    for (auto key : {"1111", "1122", "1133", "2222", "2233", "3333", "2323",
                     "3131", "1212"}) {
      QString k = key;
      input("C" + k, k == "1111"   ? "-1"
                     : k == "2222" ? "20"
                     : k == "3333" ? "30"
                                   : "2");
    }
    button("materialOk");
    check(find_root_item("Materials")->childCount() == 1, "negative stiffness");
    input("C1111", "15");
    button("materialOk");
    check(params("Materials", 1)["C_ijkl"] == "15 2 2 20 2 30 2 2 2",
          "stiffness order");
    mark("矩形轮廓，核对截面面积和两个惯性矩");
    button("caeProfiles");
    wait(1400);
    auto result = get("profileResult");
    check(std::abs(result->property("area").toDouble() - 200) < 1e-6 &&
              std::abs(result->property("ix").toDouble() - 20000. / 12) <
                  1e-6 &&
              std::abs(result->property("iy").toDouble() - 80000. / 12) < 1e-6,
          "rectangle");
    mark("切换圆管轮廓，阻止无效壁厚");
    select("profileShape", 2);
    input("profileT", "11");
    check(!get("profileSave")->isEnabled(), "invalid thickness");
    input("profileT", "2");
    wait(900);
    check(std::abs(result->property("area").toDouble() - 36 * std::acos(-1.)) <
              1e-6,
          "pipe");
    mark("保存工字形轮廓，再从轮廓库中读取");
    select("profileShape", 4);
    button("profileSave");
    button("caeClose");
    button("caeProfiles");
    select("profileLibrary", 1);
    wait(1150);
    check(qobject_cast<QComboBox *>(get("profileShape"))->currentIndex() == 4,
          "profile restore");
    button("caeClose");
    qInfo("cae_p1d_profiles PASS A=200 Ix=1666.67 Iy=6666.67 pipe=36pi");
  } else if (scenario == 4) {
    auto combo = qobject_cast<QComboBox *>(get("workContextModel"));
    check(combo && combo->count() == 1 && combo->currentText() == "Model-A",
          "foreign files leaked into database");
    auto choose = [&](QString name) {
      int i = combo->findText(name);
      check(i >= 0, "missing model " + name);
      combo->showPopup();
      wait(540);
      auto list = combo->view();
      click(list->viewport(),
            list->visualRect(combo->model()->index(i, 0)).center());
      wait(750);
      check(active_model_name_ == name && combo->currentText() == name &&
                qobject_cast<QLabel *>(get("caeViewportTitle"))->text().endsWith(name),
            "context " + name);
    };
    auto mcp = [&] {
      button("caeExchange");
      checkBridge();
      button("caeClose");
    };
    const bool ownBridge = !action_mcp_bridge_->isChecked();
    const auto cleanup = qScopeGuard([&] {
      if (ownBridge)
        stop_mcp_bridge();
    });
    QString reason;
    check(!ownBridge || start_mcp_bridge(0, &reason), "test bridge " + reason);
    const auto firstMesh = mesh_snapshot_.mesh_path;
    const auto oldSession = native_model_rpc("cae_session_get", {});
    mark("模型管理器仅列出本库模型，拒绝重名并检查取消");
    button("caeModels");
    check(table()->rowCount() == 1 && !get("deleteModel")->isEnabled(),
          "manager");
    button("copyModel");
    input("modelName", "Model-A");
    button("caeOK");
    check(qobject_cast<QLabel *>(get("caeMessage"))->text().contains("已存在"),
          "duplicate name");
    button("caeCancel");
    check(combo->count() == 1 && model_session_.session_id() ==
                                     oldSession["session_id"].toString(),
          "cancel changed session");
    mark("在当前库复制 Model-B，保留源模型的作业与结果");
    button("copyModel");
    input("modelName", "Model-B");
    button("caeOK");
    wait(900);
    check(table()->rowCount() == 2, "manager model count");
    button("caeClose");
    const auto secondMesh = mesh_snapshot_.mesh_path;
    check(QFileInfo(secondMesh).isFile() && secondMesh != firstMesh &&
              secondMesh.startsWith(
                  project_case_work_dir(model_artifact_path()) + "/"),
          "copy mesh");
    check(project_path_ == original && !QFileInfo::exists(copy) &&
              find_root_item("Jobs")->childCount() == 0 &&
              viewer_->current_file() == secondMesh,
          "model copy or viewport");
    refresh_part_tree();
    auto root = part_tree_->topLevelItem(0);
    check(root->childCount() == 2 && root->child(1)->text(0) == "Model-B" &&
              root->child(1)->childCount() > 0 &&
              combo->currentText() == "Model-B",
          "tree model");
    check(!allow_model_writes_->isChecked() &&
              native_model_rpc("cae_model_read", oldSession)["code"] ==
                  "SESSION_MISMATCH" &&
              native_model_rpc("cae_model_apply", oldSession)["code"] ==
                  "SESSION_MISMATCH",
          "old MCP session retained");
    mark("修改副本钢材弹性模量为 70 GPa，暂不保存");
    module(2);
    model_tree_->setCurrentItem(find_root_item("Materials")->child(0));
    wait();
    button("editElastic");
    input("elasticE", "70000000000");
    button("materialOk");
    check(params("Materials")["youngs_modulus"].toDouble() == 7e10, "copy E");
    mark("MCP 独立进程读取 Model-B，核对会话和对象");
    mcp();
    mark("上下文栏切回 Model-A，核对钢材 210 GPa 和两份作业");
    choose("Model-A");
    check(project_path_ == original &&
              params("Materials")["youngs_modulus"].toDouble() == 2.1e11 &&
              find_root_item("Jobs")->childCount() == 2 &&
              mesh_snapshot_.mesh_path == firstMesh &&
              model_session_.session_id() !=
                  oldSession["session_id"].toString() &&
              model_session_.project_uuid() ==
                  oldSession["project_uuid"].toString(),
          "isolation");
    model_tree_->setCurrentItem(find_root_item("Materials")->child(0));
    button("editElastic");
    wait(1050);
    button("materialOk");
    mark("九个模块逐一切换，检查模型、树、对象和视口");
    check(module_selector_->count() == 9, "unexpected legacy modules");
    for (int tab : {1, 2, 5, 6, 7, 8, 9, 10, 11}) {
      int index = module_selector_->findData(tab);
      check(index >= 0, "missing module");
      module_selector_->setCurrentIndex(index);
      wait(780);
      const auto kind = context_root_for_module(tab);
      auto item = model_tree_->currentItem();
      check(module_tabs_->currentIndex() == tab &&
                combo->currentText() == "Model-A" &&
                context_object_selector_->property("contextRoot").toString() ==
                    kind &&
                item &&
                item->data(0, PropertyEditor::kKindRole).toString() == kind &&
                part_tree_->currentItem() &&
                part_tree_->currentItem()->data(0, Qt::UserRole).toString() ==
                    item->data(0, PropertyEditor::kObjectIdRole).toString() &&
                !module_work_window_->isVisible() &&
                !mesh_work_window_->isVisible() &&
                !visualization_work_window_->isVisible() &&
                !results_work_window_->isVisible() &&
                !job_work_window_->isVisible() &&
                !viewer_->array_list_->isVisible(),
            QString("module %1 context %2").arg(tab).arg(kind));
    }
    mark("回到副本，未保存的材料参数和对象选择仍在");
    module_selector_->setCurrentIndex(module_selector_->findData(2));
    choose("Model-B");
    check(params("Materials")["youngs_modulus"].toDouble() == 7e10 &&
              context_object_selector_->currentText() == "Steel",
          "selection memory");
    mark("保存并重开同一模型库，检查副本的网格、材料和作业");
    action_save_->trigger();
    check(!project_dirty_ && load_project(original), "save database");
    wait(850);
    check(combo->count() == 2 && combo->currentText() == "Model-B" &&
              context_object_selector_->currentText() == "Steel" &&
              find_root_item("Jobs")->childCount() == 0 &&
              mesh_snapshot_.mesh_path == secondMesh,
          "restore active model");
    ProjectData changed;
    QString error;
    check(project_store_.load_file(original, &changed, &error) &&
              changed.inactive_models.contains("Model-A"),
          "copy reopen");
    bool material = false;
    for (const auto &entry : changed.model_entries)
      if (entry.kind == "Materials")
        material = entry.params["youngs_modulus"].toDouble() == 7e10;
    check(material, "copy saved");
    mark("切回源模型，MCP 核对工程身份，比较原有两份历史工况");
    choose("Model-A");
    mcp();
    check(params("Materials")["youngs_modulus"].toDouble() == 2.1e11 &&
              find_root_item("Jobs")->childCount() == 2,
          "source after reopen");
    button("caeModels");
    button("modelCompare");
    select("caseField", 2);
    input("caseUnit", "m");
    button("compareNow");
    wait(1500);
    check(table()->rowCount() == 2 &&
              std::abs(text(1, 3).toDouble() + .0002) < 1e-10,
          "comparison");
    button("caeClose");
    mark("新建空白模型并重命名，检查未继承网格和作业");
    button("caeModels");
    button("createModel");
    input("modelName", "Draft");
    button("caeOK");
    check(table()->rowCount() == 3 && viewer_->current_file().isEmpty() &&
              !find_root_item("Materials")->childCount() &&
              !find_root_item("Jobs")->childCount(),
          "empty model");
    button("renameModel");
    input("modelName", "Draft-2");
    button("caeOK");
    check(combo->currentText() == "Draft-2", "rename model");
    // Use an authenticated, isolated loopback bridge while edit permission is
    // on.
    if (ownBridge)
      stop_mcp_bridge();
    check(!mcp_bridge_->is_listening(), "write test requires isolated bridge");
    McpBridgeServer bridge;
    bridge.set_handler([this](const QString &method, const QJsonObject &args) {
      return handle_mcp_bridge_rpc(method, args);
    });
    McpServerConfig config;
    config.gui_bridge_token = QUuid::createUuid().toString();
    bridge.set_auth_token(config.gui_bridge_token);
    check(bridge.start(0), "test bridge start");
    config.gui_bridge_url = QString("http://127.0.0.1:%1").arg(bridge.port());
    McpServer client(config);
    auto call = [&](QString method, QJsonObject args) {
      bool failed = false;
      auto reply = client.call_tool(method, args, &failed);
      check(failed != reply.value("ok").toBool(), "MCP result flag " + method);
      return reply;
    };
    auto state = call("cae_session_get", {});
    check(state["model_name"] == "Draft-2" && !state["write_enabled"].toBool(),
          "draft session");
    QJsonObject scope{{"session_id", state["session_id"]},
                      {"project_uuid", state["project_uuid"]}};
    QJsonObject fields{{"type", "ComputeIsotropicElasticityTensor"},
                       {"youngs_modulus", "30000000000"},
                       {"poissons_ratio", "0.2"}};
    QJsonArray ops{QJsonObject{{"op", "create"},
                               {"kind", "Materials"},
                               {"name", "MCP_Test"},
                               {"alias", "mat"},
                               {"set", fields}}};
    auto apply = [&](QString id, bool dry = false) {
      auto args = scope;
      args.insert("request_id", id);
      args.insert("expected_revision", state["model_revision"]);
      args.insert("operations", ops);
      args.insert("dry_run", dry);
      return call("cae_model_apply", args);
    };
    mark("临时模型执行 MCP 只读拒绝、授权预检、创建与重复提交检查");
    check(apply("off")["code"] == "READ_ONLY", "read-only guard");
    allow_model_writes_->trigger();
    const auto revoke =
        qScopeGuard([&] { allow_model_writes_->setChecked(false); });
    check(apply("preview", true)["ok"].toBool() && !child_count("Materials"),
          "dry run wrote to model");
    const auto result = apply("create");
    check(result["ok"].toBool() && apply("create")["replayed"].toBool() &&
              apply("stale")["code"] == "REVISION_CONFLICT" &&
              child_count("Materials") == 1,
          "replay or stale revision");
    auto objects = call("cae_model_read", scope)["objects"].toArray();
    check(objects.size() == 1 &&
              objects.first().toObject()["params"] == fields &&
              objects.first().toObject()["object_id"] ==
                  result["aliases"].toObject()["mat"] &&
              params("Materials") == fields.toVariantMap(),
          "readback after write");
    model_tree_->setCurrentItem(find_root_item("Materials")->child(0));
    wait(1550);
    qInfo("MCP loopback PASS read_only dry_run create replay stale_revision "
          "readback");
    mark("确认删除临时模型，返回源模型并复核 MCP 写权限已关闭");
    QTimer::singleShot(recording ? 940 : 100, this, [] {
      if (auto msg =
              qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
        msg->button(QMessageBox::Yes)->click();
    });
    button("deleteModel");
    check(combo->count() == 2 && combo->currentText() == "Model-A" &&
              !allow_model_writes_->isChecked() &&
              call("cae_model_read", scope)["code"] == "SESSION_MISMATCH" &&
              apply("obsolete")["code"] == "SESSION_MISMATCH" &&
              child_count("Materials") == 1 &&
              params("Materials")["youngs_modulus"].toDouble() == 2.1e11,
          "delete draft / invalidate session");
    button("caeClose");
    check(save_project(original), "final database");
    auto legacy = qEnvironmentVariable("GMP_R02_LEGACY");
    if (!legacy.isEmpty()) {
      mark("打开上一轮双部件工程，模型改名、另存后复核特征 ID 与归属");
      check(load_project(legacy), "previous project");
      auto ids = [&] {
        QStringList result;
        for (auto k : {"Parts", "Features", "Sketches"}) {
          auto root = find_root_item(k);
          check(root->childCount() == 2, "legacy object count");
          for (int i = 0; i < 2; ++i)
            result << root->child(i)
                          ->data(0, PropertyEditor::kObjectIdRole)
                          .toString();
        }
        return result;
      };
      const auto before = ids();
      check(params("Features")["part"] == "Part-1" &&
                params("Features", 1)["part"] == "Part-2",
            "original ownership");
      button("caeModels");
      button("renameModel");
      input("modelName", "Old-Parts");
      button("caeOK");
      button("caeClose");
      auto saved = dir + "/Old-Copy.gmp.yaml";
      check(save_project(saved) && load_project(saved) &&
                active_model_name_ == "Old-Parts" && ids() == before &&
                params("Features")["part"] == "Part-1" &&
                params("Features", 1)["part"] == "Part-2",
            "old save as");
      module(1);
      model_tree_->setCurrentItem(find_root_item("Parts")->child(0));
      wait(1350);
    }
    mark("旧工程重名部件保留待关联，唯一引用挂回正确部件");
    QFile fixture(dir + "/Legacy.gmp.yaml");
    check(fixture.open(QIODevice::WriteOnly), "open legacy fixture");
    fixture.write("version: 1\nmodel:\n  Parts: [{name: Beam}, {name: Beam}, "
                  "{name: Plate}]\n"
                  "  Features:\n    - {name: Base, params: {part: Beam}}\n"
                  "    - {name: Rib, params: {part: Plate}}\n");
    fixture.close();
    check(load_project(fixture.fileName()), "old project");
    auto verifyOwners = [&] {
      refresh_part_tree();
      auto parent = [&](QString name) {
        auto matches =
            part_tree_->findItems(name, Qt::MatchRecursive | Qt::MatchExactly);
        check(matches.size() == 1, "feature not unique " + name);
        return matches.first()->parent()->text(0);
      };
      check(parent("Base") == "待关联特征" && parent("Rib") == "Plate" &&
                params("Features")["unresolved_part"] == "Beam",
            "legacy projection");
      part_tree_->expandAll();
      part_tree_->scrollToTop();
      wait(1850);
    };
    verifyOwners();
    mark("另存并重开，歧义未被静默绑定，稳定 ID 保持不变");
    const auto stable = find_root_item("Features")
                            ->child(0)
                            ->data(0, PropertyEditor::kObjectIdRole);
    const auto saved = dir + "/Legacy-Copy.gmp.yaml";
    check(save_project(saved) && load_project(saved) && stable.isValid() &&
              find_root_item("Features")
                      ->child(0)
                      ->data(0, PropertyEditor::kObjectIdRole) == stable,
          "ambiguous ID");
    verifyOwners();
    qInfo("cae_p2a_models PASS models=2 E=210/70 jobs=2/0 delta=-0.0002 "
          "modules=9 MCP=2 stale=reject legacy=ok");
  } else if (scenario == 5) {
    mark("查看操作帮助，检查网格不透明度和会话状态");
    button("caeExchange");
    button("exchangeHelp");
    wait(950);
    auto slider = qobject_cast<QSlider *>(get("displayOpacity"));
    slider->setValue(35);
    wait(900);
    slider->setValue(100);
    button("mcpRead");
    check(get("caeMessage")->property("count").toInt() >= 3, "MCP");
    const bool ownBridge = !action_mcp_bridge_->isChecked();
    const auto cleanup = qScopeGuard([&] {
      if (ownBridge)
        stop_mcp_bridge();
    });
    if (ownBridge) {
      mark("桥接关闭时提示操作入口，保持只读");
      button("mcpTest");
      check(!action_mcp_bridge_->isChecked() &&
                qobject_cast<QLabel *>(get("caeMessage"))
                    ->text()
                    .contains("Live Bridge"),
            "self-test started a listener");
      wait(850);
      QString reason;
      check(start_mcp_bridge(0, &reason), "test bridge: " + reason);
    }
    mark("测试夹具连接本机桥接，独立 MCP 进程核对工具和工程");
    checkBridge();
    mark("导出矩形草图，预览后取消，确认没有新增对象");
    auto dest = dir + "/Rect-B.yaml";
    input("exchangePath", dest);
    button("exportFile");
    check(QFileInfo(dest).size() > 0, "export YAML");
    button("inspectFile");
    wait(900);
    button("stopImport");
    check(find_root_item("Sketches")->childCount() == 1, "cancel");
    mark("拒绝格式错误的文件，恢复后导入独立草图");
    input("exchangePath", src + "free.txt");
    button("inspectFile");
    wait();
    check(!get("acceptImport")->isEnabled(), "bad file");
    button("stopImport");
    input("exchangePath", dest);
    button("inspectFile");
    button("acceptImport");
    wait(950);
    auto s = params("Sketches", 1);
    check(s["data"] == params("Sketches")["data"], "sketch roundtrip");
    mark("导出 BREP，校验面数后重新导入");
    select("exchangeKind", 1);
    dest = dir + "/Block-B.brep";
    input("exchangePath", dest);
    button("exportFile");
    button("inspectFile");
    wait(850);
    check(qobject_cast<QLabel *>(get("caeMessage"))->text().contains("6 个面"),
          "faces");
    button("acceptImport");
    wait(1100);
    check(params("Parts", 1)["brep"] == dest, "BREP path");
    button("caeClose");
    mark("本地回放材料创建，检查只读保护和预检");
    button("caeExchange");
    button("caeReplay");
    auto editor = qobject_cast<QPlainTextEdit *>(get("caeScript"));
    editor->setPlainText(QString::fromUtf8(R"([
  { "op": "create", "kind": "Materials",
    "name": "Steel",
    "set": {
      "type": "ComputeIsotropicElasticityTensor",
      "youngs_modulus": "210000000000",
      "poissons_ratio": "0.3"
    }
  }
])"));
    button("checkScript");
    wait(850);
    check(!allow_model_writes_->isChecked() && !get("runScript")->isEnabled(),
          "read only");
    allow_model_writes_->trigger();
    button("checkScript");
    wait(900);
    check(get("runScript")->isEnabled() &&
              find_root_item("Materials")->childCount() == 0,
          "dry run");
    mark("执行已检查的操作，核对材料和版本回执");
    button("runScript");
    allow_model_writes_->setChecked(false);
    wait(1150);
    check(!get("runScript")->isEnabled() &&
              params("Materials")["youngs_modulus"].toDouble() == 2.1e11,
          "script response");
    button("caeClose");
    mark("撤回编辑授权，再次从独立进程读回新增材料与版本");
    button("caeExchange");
    checkBridge();
    button("caeClose");
    qInfo("cae_p2a_exchange PASS YAML=4 BREP=6 MCP=read+dry+create cancel=1 "
          "bad=1");
  }
}
} // namespace gmp
#endif
