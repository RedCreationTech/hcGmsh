#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "../src/ViewportInternal.h"
#include "UiTourRecording.h"
#include "gmp/GmshPanel.h"
#include "gmp/MainWindow.h"
#include "gmp/VtkViewer.h"
#include <stdexcept>
#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkDataSetMapper.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>

namespace gmp {
void MainWindow::run_mesh_controls_contract(const QString &dir, bool hole) {
  action_new_->trigger();
  QString stage = hole ? "free" : "sweep", clip = dir + "/" + stage,
          path = clip + ".msh";
  auto check = [&](bool ok, QString message) {
    if (ok)
      return;
    grab().save(dir + "/failure.png");
    throw std::runtime_error(
        (message + " · " + statusBar()->currentMessage()).toStdString());
  };
  bool recording = qEnvironmentVariableIsSet("GMP_PART_RECORD");
  QTimer recorder;
  QElapsedTimer clock;
  QPoint pointer;
  auto wait = [&](int ms = 670) {
    QEventLoop loop;
    QTimer::singleShot(recording ? ms : 100, &loop, &QEventLoop::quit);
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
  auto click = [&](QWidget *x, QPoint p, Qt::MouseButton b = Qt::LeftButton,
                   Qt::KeyboardModifiers mods = Qt::NoModifier) {
    QPoint global = x->mapToGlobal(p);
    pointer = mapFromGlobal(global);
    for (auto t : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
      QMouseEvent e(t, p, global, b,
                    t == QEvent::MouseButtonPress ? b : Qt::NoButton, mods);
      QApplication::sendEvent(x, &e);
    }
    wait();
  };
  auto button = [&](QString id) {
    auto b = get(id);
    check(b->isEnabled(), "disabled " + id);
    click(b, b->rect().center());
  };
  auto combo = [&](QString id, int index) {
    auto box = qobject_cast<QComboBox *>(get(id));
    check(box && box->model()
                     ->flags(box->model()->index(index, 0))
                     .testFlag(Qt::ItemIsEnabled),
          "unavailable option " + id);
    box->setCurrentIndex(index);
    wait();
  };
  auto message = [&]() {
    return qobject_cast<QLabel *>(get("mcInfo"))->text();
  };
  auto view = viewer_->findChild<QWidget *>("sketchSurface");
  auto pick = [&](double x, double y, double z, bool add = false) {
    auto r = viewer_->renderer_;
    r->SetWorldPoint(x, y, z, 1);
    r->WorldToDisplay();
    auto p = r->GetDisplayPoint();
    auto size = viewer_->render_window_->GetSize();
    click(view,
          {qRound(p[0] * view->width() / size[0]),
           qRound((size[1] - 1 - p[1]) * view->height() / size[1])},
          Qt::LeftButton, add ? Qt::ShiftModifier : Qt::NoModifier);
  };
  auto done = [&]() { click(view, view->rect().center(), Qt::MiddleButton); };
  auto both = [&]() {
    pick(15, 10, 5);
    pick(45, 10, 5, true);
    done();
  };
  QDir().mkpath(dir);
  QFile geo(clip + ".geo");
  check(geo.open(QIODevice::WriteOnly | QIODevice::Truncate), "fixture");
  geo.write("SetFactory(\"OpenCASCADE\");\n");
  geo.write(
      hole ? "Box(1)={0,0,0,44,24,10}; Cylinder(2)={22,12,-1,0,0,12,5};\n"
             "v()=BooleanDifference{Volume{1};Delete;}{Volume{2};Delete;};"
             "\nPhysical Volume(\"Plate\")={v()};\n"
           : "Box(1)={0,0,0,30,20,10}; Box(2)={30,0,0,30,20,10};\n"
             "v()=BooleanFragments{Volume{1};Delete;}{Volume{2};Delete;};\n"
             "Physical Volume(\"Left\")={v(0)}; Physical "
             "Volume(\"Right\")={v(1)};\n");
  geo.close();
  check(gmsh_panel_->import_geometry(geo.fileName(), false),
        "import " + gmsh_panel_->last_import_error());
  gmsh_panel_->set_mesh_output_path(path);
  module_tabs_->setCurrentIndex(9);
  mesh_work_window_->hide();
  module_work_window_->hide();
  main_split_->setSizes({236, width() - 236, 0});
  vertical_split_->setSizes({height() - 156, 126});
  wait(480);
  check(!viewer_->renderer_->GetDraw() &&
            viewer_->renderer_->GetGradientBackground() &&
            !get("sketchSurface")->isHidden() &&
            !viewer_->findChild<QWidget *>("viewerArrays")->isVisible(),
        "legacy entry");
  if (recording)
    recordTourWindow(this, recorder, clock, pointer, clip);
  mark("种子 → 部件，预览白色全局种子");
  wait();
  button("mcPartSeed");
  qobject_cast<QDoubleSpinBox *>(get("mcSize"))->setValue(hole ? 3. : 5.);
  if (hole) {
    auto curve = qobject_cast<QCheckBox *>(get("mcCurvature"));
    if (!curve->isChecked())
      click(curve, {9, curve->height() / 2});
    check(get("mcDeviation")->isEnabled(), "curvature disabled");
    qobject_cast<QDoubleSpinBox *>(get("mcDeviation"))->setValue(.035);
  }
  button("mcApply");
  wait();
  button("mcOK");
  if (!hole) {
    mark("选择左段长边，中键完成，按数量播种");
    button("mcEdgeSeed");
    pick(15, 0, 10);
    done();
    combo("mcMethod", 1);
    qobject_cast<QSpinBox *>(get("mcCount"))->setValue(8);
    button("mcApply");
    check(message().contains("8"), "seed preview");
    wait();
    button("mcOK");
    mark("对边按尺寸播种产生冲突，取消保留原来的 8 段");
    button("mcEdgeSeed");
    pick(15, 20, 10);
    done();
    combo("mcMethod", 0);
    qobject_cast<QDoubleSpinBox *>(get("mcSize"))->setValue(3.);
    button("mcApply");
    check(message().contains("冲突") && !get("mcOK")->isEnabled(),
          "opposite-edge conflict missing");
    wait(1100);
    button("mcCancel");
    mark("再选原边，预览删除局部种子后取消");
    button("mcEdgeSeed");
    pick(15, 0, 10);
    done();
    check(qobject_cast<QSpinBox *>(get("mcCount"))->value() == 8,
          "cancel lost local seed");
    combo("mcMethod", 2);
    check(message().contains("恢复"), "local seed removal");
    button("mcCancel");
    mark("网格 → 控制，Shift 选择两个分区，指定六面体扫掠");
    button("mcControls");
    both();
    combo("mcTechnique", 1);
    button("mcRedefine");
    mark("为第一段指定源面和目标面，翻转后复核方向");
    button("mcFaces");
    pick(0, 10, 5);
    pick(30, 10, 5);
    button("mcFlip");
    button("mcFlip");
    button("mcAccept");
    mark("第二段另选扫掠边，接受高亮路径");
    button("mcNewEdge");
    pick(55, 0, 10);
    button("mcAccept");
    check(message().contains("→"), "sweep path missing");
    wait();
    button("mcOK");
  } else {
    mark("网格 → 控制，定位孔洞导致的映射限制");
    button("mcControls");
    check(message().contains("7") && message().contains("切分"),
          "invalid mapping not explained");
    check(!qobject_cast<QComboBox *>(get("mcTechnique"))
               ->model()
               ->flags(qobject_cast<QComboBox *>(get("mcTechnique"))
                           ->model()
                           ->index(1, 0))
               .testFlag(Qt::ItemIsEnabled),
          "invalid sweep enabled");
    wait(1350);
    combo("mcShape", 2);
    wait();
    button("mcOK");
  }
  mark("网格 → 单元类型，复核形状、阶次与分析限制");
  button("mcType");
  if (!hole)
    both();
  check(message().contains(hole ? "TET4" : "HEX8"), "wrong element type");
  combo("mcOrder", 1);
  check(message().contains(hole ? "TET10" : "HEX27"), "order filter");
  wait(900);
  combo("mcOrder", 0);
  wait();
  button("mcOK");
  check(!QFileInfo::exists(path), "generated before confirmation");
  mark("网格 → 部件，确认后才生成网格");
  action_mesh_->trigger();
  wait();
  button("mcAbort");
  check(!QFileInfo::exists(path), "cancel generated mesh");
  check(!viewer_->renderer_->GetDraw(), "cancel lost preview");
  auto cam = viewer_->renderer_->GetActiveCamera();
  double direction[3];
  cam->GetDirectionOfProjection(direction);
  button("mcGenerate");
  button("mcYes");
  check(viewer_->renderer_->GetDraw() &&
            std::abs(cam->GetDirectionOfProjection()[0] - direction[0]) < 1.e-5,
        "generation changed camera");
  check(QFileInfo(path).size() > 0 && viewer_->current_file() == path,
        "generation failed");
  check(!viewer_->mapper_->GetScalarVisibility() &&
            !viewer_->findChild<QWidget *>("viewerArrays")->isVisible(),
        "old data view after generation");
  {
    // Opening and cancelling Verify must never restore the legacy scalar view.
    mark("进入验证，再退出，检查网格视图和当前方向");
    button("meshVerify");
    button("meshVerify");
    check(viewer_->actor_->GetVisibility() &&
              viewer_->actor_->GetProperty()->GetEdgeVisibility() &&
              !viewer_->mapper_->GetScalarVisibility() &&
              !viewer_->findChild<QWidget *>("viewerArrays")->isVisible() &&
              std::abs(cam->GetDirectionOfProjection()[0] - direction[0]) <
                  1.e-5,
          "verification changed mesh presentation");
  }
  ScopedGmshFileModel file(path);
  gmsh::vectorpair groups;
  gmsh::model::getPhysicalGroups(groups, 3);
  check(groups.size() == (hole ? 1u : 2u), "physical groups");
  QMap<QString, QSet<size_t>> nodes;
  int count = 0;
  for (auto [dim, id] : groups) {
    std::string name;
    gmsh::model::getPhysicalName(dim, id, name);
    std::vector<int> entities;
    gmsh::model::getEntitiesForPhysicalGroup(dim, id, entities);
    check(entities.size() == 1, "group membership");
    std::vector<int> types;
    std::vector<std::vector<size_t>> elems, ids;
    gmsh::model::mesh::getElements(types, elems, ids, dim, entities.front());
    check(types.size() == 1 && types.front() == (hole ? 4 : 5),
          "unexpected element shape");
    auto key = QString::fromStdString(name);
    nodes[key] = QSet<size_t>(ids.front().begin(), ids.front().end());
    count += int(elems.front().size());
    if (!hole)
      check(elems.front().size() == (key == "Left" ? 64u : 48u),
            "incorrect edge divisions");
    std::vector<double> jac;
    gmsh::model::mesh::getElementQualities(elems.front(), jac, "minDetJac");
    check(!jac.empty() && *std::min_element(jac.begin(), jac.end()) > 0,
          "invalid Jacobian");
  }
  int common = (nodes["Left"] & nodes["Right"]).size();
  if (hole)
    check(nodes.contains("Plate") && count > 0, "plate missing");
  else {
    check(common == 15 && count == 112, "shared interface");
    QSet<QString> coordinates;
    for (auto id : nodes["Left"] & nodes["Right"]) {
      std::vector<double> xyz, uv;
      int d, tag;
      gmsh::model::mesh::getNode(id, xyz, uv, d, tag);
      check(xyz.size() == 3 && std::abs(xyz[0] - 30) < 1e-6,
            "shared node outside interface");
      coordinates << QString("%1,%2").arg(qRound(xyz[1])).arg(qRound(xyz[2]));
    }
    for (int y = 0; y <= 20; y += 5)
      for (int z = 0; z <= 10; z += 5)
        check(coordinates.contains(QString("%1,%2").arg(y).arg(z)),
              "interface spacing");
  }
  QString summary = hole
                        ? QString("带孔件 · %1 个 TET4 · 无反转单元").arg(count)
                        : "左段 64 + 右段 48 个 HEX8 · 界面共用 15 个节点";
  console_->appendPlainText(summary);
  mark(summary);
  wait(2100);
  qInfo("mesh_ui_p1b_%s PASS cells=%d shared=%d minDetJac>0", qPrintable(stage),
        count, common);
}
} // namespace gmp
#endif
