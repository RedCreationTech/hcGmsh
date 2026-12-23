#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "UiTourRecording.h"
#include "gmp/MainWindow.h"
#include "gmp/MoosePanel.h"
#include "gmp/VtkViewer.h"
#include <QVTKOpenGLNativeWidget.h>
#include <stdexcept>
#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkDataSetMapper.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkScalarBarActor.h>

namespace gmp {
void MainWindow::run_mesh_verification_contract(const QString &dir,
                                                bool repair) {
  action_new_->trigger();
  auto check = [&](bool ok, QString message) {
    if (!ok) {
      grab().save(dir + "/failure.png");
      throw std::runtime_error(
          (message + " · " + statusBar()->currentMessage()).toStdString());
    }
  };
  QString stage = repair ? "repair" : "verify", clip = dir + "/" + stage;
  const bool record = qEnvironmentVariableIsSet("GMP_PART_RECORD");
  QTimer recorder;
  QElapsedTimer clock;
  QPoint pointer;
  auto wait = [&](int ms = 590) {
    QEventLoop loop;
    QTimer::singleShot(record ? ms : 100, &loop, &QEventLoop::quit);
    loop.exec();
  };
  auto mark = [&](QString title) {
    if (!record)
      return;
    QFile f(clip + "/steps.txt");
    check(f.open(QIODevice::Append), "steps");
    QTextStream(&f) << clock.elapsed() << " " << title << "\n";
  };
  auto widget = [&](QString id) -> QWidget * {
    for (auto x : findChildren<QWidget *>(id))
      if (x->isVisible())
        return x;
    check(false, "Missing " + id);
    return nullptr;
  };
  auto click = [&](QWidget *x, QPoint p, Qt::MouseButton b = Qt::LeftButton) {
    auto global = x->mapToGlobal(p);
    pointer = mapFromGlobal(global);
    for (auto t : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
      QMouseEvent ev(t, p, global, b,
                     t == QEvent::MouseButtonPress ? b : Qt::NoButton,
                     Qt::NoModifier);
      QApplication::sendEvent(x, &ev);
    }
    wait();
  };
  auto button = [&](QString id) {
    auto x = widget(id);
    check(x->isEnabled(), "disabled " + id);
    auto p = x->rect().center();
    if (qobject_cast<QCheckBox *>(x))
      p.setX(9);
    click(x, p);
  };
  auto label = [&](QString id) {
    return qobject_cast<QLabel *>(widget(id))->text();
  };
  auto scope = [&](int i) {
    qobject_cast<QComboBox *>(widget("verifyScope"))->setCurrentIndex(i);
    wait();
  };
  auto tabs = [&](int i) {
    auto t = qobject_cast<QTabWidget *>(widget("verifyTabs"))->tabBar();
    click(t, t->tabRect(i).center());
  };
  auto spin = [&](QString id) {
    return qobject_cast<QDoubleSpinBox *>(widget(id));
  };
  auto surface = viewer_->findChild<QWidget *>("sketchSurface");
  auto finish = [&] {
    click(surface, surface->rect().center(), Qt::MiddleButton);
  };
  auto pick = [&](int offset) {
    auto r = viewer_->renderer_;
    r->SetWorldPoint(offset + 2, 2, 0, 1);
    r->WorldToDisplay();
    auto p = r->GetDisplayPoint();
    auto size = viewer_->render_window_->GetSize();
    click(surface,
          QPoint(qRound(p[0] * surface->width() / size[0]),
                 qRound((size[1] - 1 - p[1]) * surface->height() / size[1])));
  };
  // Sparse file tags deliberately differ from the zero-based VTK cell IDs.
  // The second tetrahedron has the opposite orientation. The third is thin.
  auto path = dir + "/" + stage + ".msh";
  auto write = [&](bool fixed) {
    QFile f(path);
    check(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "fixture write");
    QTextStream out(&f);
    out << "$MeshFormat\n2.2 0 8\n$EndMeshFormat\n$PhysicalNames\n2\n3 1 "
           "\"Core\"\n3 2 \"End\"\n$EndPhysicalNames\n$Nodes\n12\n";
    for (int n = 0; n < 3; n++) {
      int x = n * 14, i = n * 4 + 1;
      out << i << " " << x << " 0 0\n"
          << i + 1 << " " << x + 10 << " 0 0\n"
          << i + 2 << " " << x << " 10 0\n"
          << i + 3 << " " << x << " 0 " << (n == 2 ? .6 : 10.) << "\n";
    }
    out << "$EndNodes\n$Elements\n3\n101 4 2 1 11 1 2 3 4\n407 4 2 1 11 "
        << (fixed ? "5 6" : "6 5")
        << " 7 8\n903 4 2 2 22 9 10 11 12\n$EndElements\n";
  };
  write(false);
  upsert_mesh_item(path);
  moose_panel_->set_mesh_path(path);
  module_tabs_->setCurrentIndex(9);
  mesh_work_window_->hide();
  module_work_window_->hide();
  viewer_->set_mesh_file(path);
  vertical_split_->setSizes({height() - 190, 160});
  main_split_->setSizes({248, width() - 248, 0});
  wait(350);
  auto checkMeshView = [&] {
    check(viewer_->renderer_->GetGradientBackground() &&
              !viewer_->findChild<QWidget *>("viewerArrays")->isVisible() &&
              !viewer_->mapper_->GetScalarVisibility() &&
              !viewer_->scalar_bar_->GetVisibility() &&
              viewer_->actor_->GetVisibility() &&
              viewer_->actor_->GetProperty()->GetEdgeVisibility(),
          "Mesh entry or return restored the scalar view");
  };
  checkMeshView();
  check(!findChild<QAction *>("meshDataArrays"), "legacy mesh display toggle");
  module_tabs_->setCurrentIndex(11);
  check(viewer_->renderer_->GetGradientBackground() &&
            viewer_->mapper_->GetScalarVisibility() &&
            !viewer_->findChild<QWidget *>("viewerArrays")->isVisible() &&
            findChild<QComboBox*>("caePrimaryField") && findChild<QComboBox*>("caePrimaryField")->count()>0,
        "mesh data unavailable");
  module_tabs_->setCurrentIndex(1);
  module_tabs_->setCurrentIndex(9);
  mesh_work_window_->hide();
  viewer_->set_mesh_file(path);
  wait(350);
  checkMeshView();
  auto camera = viewer_->renderer_->GetActiveCamera();
  camera->ParallelProjectionOn();
  camera->SetFocalPoint(19, 5, 5);
  camera->SetPosition(21, -34, 85);
  camera->SetViewUp(0, 1, 0);
  viewer_->renderer_->ResetCamera();
  camera->Zoom(1.42);
  viewer_->render_window_->Render();
  if (record)
    recordTourWindow(this, recorder, clock, pointer, clip);
  wait(650);
  auto start = [&] { button("meshVerify"); };
  auto saveMessages = [&] {
    QFile f(dir + "/" + stage + ".txt");
    check(f.open(QIODevice::WriteOnly), "cannot save metrics");
    for (auto line : console_->toPlainText().split('\n'))
      if (line.startsWith(stage + ".msh") || line.contains("平均") ||
          line.startsWith("最小雅可比") || line.startsWith("四面体形状因子"))
        f.write((line + "\n").toUtf8());
  };
  auto verifyPart = [&] {
    start();
    scope(0);
    pick(0);
    finish();
    check(widget("verifyTabs"), "no dialog");
  };
  auto count = [&](QString name) {
    return widget("verifySummary")->property(name.toUtf8()).toInt();
  };
  auto issue = [&] {
    for (auto value : collect_workflow_issues())
      if (value.toMap()["code"] == "MESH_NONPOSITIVE_JACOBIAN")
        return true;
    return false;
  };
  if (!repair) {
    mark("网格 → 验证，逐个点查单元，按中键退出");
    start();
    scope(2);
    pick(0);
    check(console_->toPlainText().contains("单元 101"), "incorrect first tag");
    pick(14);
    check(console_->toPlainText().contains("单元 407") &&
              console_->toPlainText().contains("-1000"),
          "lost sign or tag");
    wait(1150);
    finish();
    mark("选择几何区域，按中键进入验证网格");
    start();
    scope(1);
    finish();
    check(label("verifyPrompt").contains("选择"), "empty selection accepted");
    pick(0);
    finish();
    button("verifyHighlight");
    check(count("tested") == 2 && count("errors") == 1 &&
              count("highlighted") == 1,
          "region statistics");
    wait(1100);
    mark("只检查右侧区域，确认全网格的反转阻断仍在");
    button("verifyReselect");
    pick(28);
    finish();
    button("verifyHighlight");
    check(count("tested") == 1 && count("errors") == 0 &&
              count("warnings") == 1 && issue(),
          "partial selection cleared full mesh blocker");
    wait(800);
    mark("重新选择整个部件，检查形状与尺寸条件");
    button("verifyReselect");
    scope(0);
    pick(0);
    finish();
    check(spin("verifyAspect")->value() == 10 &&
              std::abs(spin("verifyTet")->value() - .0001) < 1e-9,
          "shape defaults");
    spin("verifyAspect")->setValue(30);
    wait();
    tabs(1);
    button("enableShortest");
    spin("verifyShortest")->setValue(1);
    wait();
    tabs(2);
    wait();
    mark("同时高亮红色错误与黄色警告，创建异常单元集");
    button("verifyCreateSet");
    button("verifyHighlight");
    check(count("tested") == 3 && count("errors") == 1 &&
              count("warnings") == 1 && count("highlighted") == 2,
          "combined statistics");
    check(viewer_->property("verifyHighlighted").toStringList() ==
              QStringList{"407", "903"},
          "wrong highlighted elements");
    check(console_->toPlainText().contains("平均 8.79955 · 最差 23.5702") &&
              console_->toPlainText().contains("最短边 · 超限 1/3") &&
              console_->toPlainText().contains("有向体积 -166.667"),
          "missing metrics");
    wait(1350);
    mark("按单元编号定位，恢复默认条件后复查");
    auto result = qobject_cast<QTableWidget *>(widget("verifyResults"));
    check(result->rowCount() == 2 && result->item(0, 0)->text() == "407",
          "element IDs missing");
    click(result->viewport(),
          result->visualItemRect(result->item(0, 0)).center());
    check(viewer_->property("verifyLocated").toInt() == 407, "locate failed");
    wait(800);
    button("verifyDefaults");
    tabs(0);
    check(spin("verifyAspect")->value() == 10, "defaults not restored");
    button("verifyHighlight");
    wait(980);
    button("verifyDismiss");
    check(viewer_->property("verifyHighlighted").toStringList().isEmpty(),
          "overlay left behind");
    check(widget("verifySavedSets"), "missing set entry");
    mark("从单元集恢复 407 和 903 的高亮");
    button("verifySavedSets");
    check(viewer_->property("verifyHighlighted").toStringList() ==
              QStringList{"407", "903"},
          "set recall failed");
    wait(1150);
    button("verifyDismiss");
    saveMessages();
    qInfo("mesh_ui_p1a_verify PASS selected=2 total=3 errors=1 warnings=1 "
          "tags=407,903");
  } else {
    mark("尝试提交，预检发现反转单元 407，定位至网格");
    int jobs = child_count("Jobs");
    bool blocked = false;
    QTimer timer;
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, this, [&] {
      auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      if (!d)
        return;
      auto table = d->findChild<QTreeWidget *>("workflowValidationIssues");
      for (int i = 0; table && i < table->topLevelItemCount(); i++) {
        auto item = table->topLevelItem(i);
        if (item->data(0, Qt::UserRole).toMap()["code"] !=
            "MESH_NONPOSITIVE_JACOBIAN")
          continue;
        table->setCurrentItem(item);
        table->scrollToItem(item);
        blocked = item->text(3).contains("407");
        wait(1200);
        d->findChild<QPushButton *>("workflowValidationLocateButton")->click();
        return;
      }
      d->reject();
    });
    timer.start(record ? 900 : 150);
    start_submit_workflow();
    wait(1200);
    const auto gates = mesh_quality_issues_(false);
    check(gates.size() == 2 && gates.first().toMap()["severity"] == "error" &&
              gates.last().toMap()["severity"] == "warning",
          "incorrect error or warning severity");
    check(blocked && issue() && child_count("Jobs") == jobs,
          "submit not blocked by inversion");
    check(count("errors") == 1 &&
              viewer_->property("verifyLocated").toInt() == 407,
          "report locate failed");
    mark("隐藏错误高亮，确认提交阻断仍然有效");
    tabs(2);
    button("verifyErrors");
    button("verifyHighlight");
    wait(850);
    check(count("errors") == 1 && issue() && count("highlighted") == 1,
          "filter bypass");
    button("verifyDefaults");
    button("verifyDismiss");
    mark("替换为同路径修复网格，重新选择部件并检查");
    write(true);
    viewer_->set_mesh_file(path);
    wait(950);
    verifyPart();
    button("verifyHighlight");
    wait(1400);
    const auto checks = mesh_quality_issues_(true);
    check(checks.size() == 1 &&
              checks.first().toMap()["code"] == "MESH_ASPECT_WARNING" &&
              checks.first().toMap()["severity"] == "warning",
          "submit warning expected");
    check(count("errors") == 0 && count("warnings") == 1 && !issue(),
          "recheck failed");
    check(viewer_->property("verifyHighlighted").toStringList() ==
              QStringList{"903"},
          "unexpected tag after repair");
    mark("反转阻断已解除，薄单元 903 保留为警告");
    wait(1300);
    button("verifyDismiss");
    saveMessages();
    qInfo("mesh_ui_p1a_repair PASS blocked=407 after_repair=0 warnings=903 "
          "jobs_started=0");
  }
  checkMeshView();
}
} // namespace gmp
#endif
