#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "UiTourRecording.h"
#include "gmp/GmshPanel.h"
#include "gmp/MainWindow.h"
#include "gmp/MoosePanel.h"
#include "gmp/PropertyEditor.h"
#include "gmp/VtkViewer.h"
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepTools.hxx>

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
  main_split_->setSizes({235, width() - 235, 0});
  vertical_split_->setSizes({height() - 145, 110});
  auto module = [&](int i) {
    module_tabs_->setCurrentIndex(i);
    wait();
  };
  module(scenario == 0   ? 6
         : scenario == 1 ? 10
         : scenario == 2 ? 5
         : scenario == 3 ? 2
                         : 1);
  if (scenario < 2) {
    viewer_->apply_stage_view(4);
    viewer_->orbit_camera(-12, 5, 1.55);
  }
  wait();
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
    qInfo("cae_p1c_jobs PASS created=1 historical=2 jobs_started=0");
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
  }
}
} // namespace gmp
#endif
