#include "UiTourRecording.h"
#include "gmp/MainWindow.h"
#include "gmp/PropertyEditor.h"
#include "gmp/SketchDocument.h"
#include "gmp/VtkViewer.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QSplitter>
#include <QTabBar>
#include <QTableWidget>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <stdexcept>
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include <QVTKOpenGLNativeWidget.h>
#include <vtkCamera.h>
#include <vtkActor.h>
#include <vtkProperty.h>
#include <vtkUnstructuredGrid.h>
#include <vtkDataSetMapper.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkRendererCollection.h>
#endif

namespace gmp {
void MainWindow::run_part_ui_contract(bool beam, const QString &dir,
                                      int batchB) {
  auto check = [](bool ok, QString msg) {
    if (!ok)
      throw std::runtime_error(msg.toStdString());
  };
  action_new_->trigger();
  module_tabs_->setCurrentIndex(1);
  auto parts = find_root_item("Parts");
  auto features = find_root_item("Features");
  auto sketches = find_root_item("Sketches");
  const bool record = qEnvironmentVariableIsSet("GMP_PART_RECORD");
  QString clip = dir + (batchB == 5   ? "/definitions"
                        : batchB == 3 ? "/instances"
                        : batchB == 4 ? "/rebuild"
                        : batchB == 1 ? "/cut"
                        : batchB == 2 ? "/regions"
                        : beam        ? "/beam"
                                      : "/sketch");
  QTimer recorder;
  QElapsedTimer clock;
  QPoint pointer;
  if (record) {
    vertical_split_->setSizes({height() - 110, 80});
    main_split_->setSizes({246, width() - 246, 0});
    recordTourWindow(this, recorder, clock, pointer, clip);
  }
  auto wait = [&](int ms = 400) {
    QEventLoop loop;
    QTimer::singleShot(record ? ms : 65, &loop, &QEventLoop::quit);
    loop.exec();
  };
  auto mouse = [&](QWidget *widget, QPoint pos, QEvent::Type type,
                   Qt::MouseButton button, Qt::MouseButtons down) {
    auto global = widget->mapToGlobal(pos);
    pointer = mapFromGlobal(global);
    QMouseEvent ev(type, pos, global, button, down, Qt::NoModifier);
    QApplication::sendEvent(widget, &ev);
  };
  auto click = [&](QWidget *w, QPoint p, Qt::MouseButton b = Qt::LeftButton) {
    mouse(w, p, QEvent::MouseButtonPress, b, b);
    mouse(w, p, QEvent::MouseButtonRelease, b, Qt::NoButton);
  };
  auto button = [&](QString name) {
    QAbstractButton *w = nullptr;
    for (auto widget : findChildren<QAbstractButton *>(name))
      if (widget->isVisible()) {
        w = widget;
        break;
      }
    if (!w || !w->isEnabled())
      grab().save(dir + "/missing-" + name + ".png");
    check(w && w->isVisible() && w->isEnabled(),
          "missing button " + name + " module " +
              QString::number(module_tabs_->currentIndex()));
    for (QWidget *parent = w->parentWidget(); parent;
         parent = parent->parentWidget()) {
      if (auto area = qobject_cast<QScrollArea *>(parent))
        area->ensureWidgetVisible(w);
    }
    auto point = w->rect().center();
    if (qobject_cast<QCheckBox *>(w))
      point.setX(9);
    click(w, point);
    wait();
  };
  auto tool = [&](QString key) { button("stageTool_sketch-" + key); };
  auto *surface = viewer_->findChild<QWidget *>("sketchSurface");
  check(surface, "no sketch viewport");
  auto coord = [&](int x, int y) {
    auto input = findChild<QLineEdit *>("sketchCoordinates");
    check(input && input->isVisible(), "coordinate prompt hidden");
    input->setFocus();
    input->setText(QString("%1, %2").arg(x).arg(y));
    pointer = mapFromGlobal(input->mapToGlobal(input->rect().center()));
    wait(220);
    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(input, &enter);
    wait(310);
  };
  // Default Create Part size is 200 mm; the test deliberately uses a known
  // camera scale and drives the same VTK widget a user clicks.
  auto pt = [&](double x, double y) {
    double scale = surface->height() / 248.;
    return QPoint(qRound(surface->width() * .5 + x * scale),
                  qRound(surface->height() * .5 - y * scale) - 1);
  };
  auto doneTool = [&] {
    click(surface, pt(42, 18), Qt::MiddleButton);
    wait();
  };
  auto openRow = [&](QString key) {
    for (QTreeWidgetItemIterator it(part_tree_); *it; ++it) {
      if ((*it)->data(0, Qt::UserRole) != key)
        continue;
      part_tree_->scrollToItem(*it, QAbstractItemView::PositionAtCenter);
      auto pos = part_tree_->visualItemRect(*it).center();
      auto w = part_tree_->viewport();
      click(w, pos);
      mouse(w, pos, QEvent::MouseButtonDblClick, Qt::LeftButton,
            Qt::LeftButton);
      mouse(w, pos, QEvent::MouseButtonRelease, Qt::LeftButton, Qt::NoButton);
      return;
    }
    check(false, "missing tree row " + key);
  };
  auto key = [](QTreeWidgetItem *i) {
    return i->data(0, PropertyEditor::kObjectIdRole).toString();
  };
  auto params = [](QTreeWidgetItem *i) {
    return i->data(0, PropertyEditor::kParamsRole).toMap();
  };
  bool defer = false;
  auto dialog = [&](QString name, double expected, double value, auto invoke) {
    bool seen = false, match = true;
    QTimer timer;
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, this, [&] {
      auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      if (!d)
        return;
      seen = d->objectName() == name;
      if (auto depth = d->findChild<QDoubleSpinBox *>("extrudeDepth")) {
        match = std::abs(depth->value() - expected) < 1e-8;
        depth->setValue(value);
        if (defer) {
          auto toggle = d->findChild<QCheckBox *>("featureRegenerate");
          if (toggle && toggle->isEnabled())
            toggle->click();
          else
            match = false;
        }
        pointer = mapFromGlobal(depth->mapToGlobal(depth->rect().center()));
        if (record)
          wait(780);
      }
      auto box = d->findChild<QDialogButtonBox *>();
      auto ok = box ? box->button(QDialogButtonBox::Ok) : nullptr;
      if (!ok || !seen) {
        d->reject();
        return;
      }
      click(ok, ok->rect().center());
    });
    timer.start(record ? 1000 : 180);
    invoke();
    check(seen && match, "dialog or initial value differs: " + name);
    wait(720);
  };
  auto start = [&] {
    dialog("createPartDialog", 0, 0, [&] { openRow(key(parts)); });
    check(active_sketch_doc_ &&
              viewer_->sketch_document() == active_sketch_doc_,
          "not editing draft");
  };
  auto mark = [&](QString label) {
    if (!record)
      return;
    QFile file(clip + "/steps.txt");
    check(file.open(QIODevice::Append), "cannot save recording markers");
    QTextStream(&file) << clock.elapsed() << " " << label << "\n";
  };
  auto mcpCheck = [&] {
    mark("从独立 MCP 进程核对当前会话、读回对象和只读权限");
    const bool ownBridge = !action_mcp_bridge_->isChecked();
    const auto cleanup = qScopeGuard([&] {
      if (ownBridge)
        stop_mcp_bridge();
    });
    QString reason;
    check(!ownBridge || start_mcp_bridge(0, &reason), "MCP bridge " + reason);
    auto revision = model_session_.revision();
    button("caeExchange");
    button("mcpTest");
    QElapsedTimer deadline;
    deadline.start();
    while (!findChild<QWidget *>("mcpTest")->isEnabled() &&
           deadline.elapsed() < 17000)
      wait(120);
    auto report =
        qobject_cast<QLabel *>(findChild<QWidget *>("caeMessage"))->text();
    check(report.contains("MCP 只读自测通过") &&
              !allow_model_writes_->isChecked() &&
              model_session_.revision() == revision,
          "MCP partition: " + report);
    qInfo().noquote() << report;
    wait(1450);
    button("caeClose");
  };
  if (batchB == 4)
    mark("创建工字梁，准备验证特征依赖与重建");
  if (!batchB)
    mark("创建部件，进入草图编辑器");
  part_tree_->verticalScrollBar()->setValue(0);
  wait(550);
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
  if (batchB == 5) {
    QTimer warningGuard;
    QString unexpected;
    connect(&warningGuard, &QTimer::timeout, this, [&] {
      auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
      if (box) {
        unexpected = box->text();
        qInfo().noquote() << unexpected;
        box->reject();
      }
    });
    warningGuard.start(300);
    auto partDialog = [&](bool editing, QString choice) {
      bool matched = false;
      QTimer timer;
      timer.setSingleShot(true);
      connect(&timer, &QTimer::timeout, this, [&] {
        auto dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dlg)
          return;
        auto radio = [dlg](QString code) {
          return dlg->findChild<QRadioButton *>("part" + code);
        };
        auto size = dlg->findChild<QDoubleSpinBox *>("partApproximateSize");
        if (!size || !radio("3D")) {
          dlg->reject();
          return;
        }
        matched = size->minimum() == .001 && size->maximum() == 10000;
        if (editing) {
          matched &= dlg->objectName() == "editPartDialog" &&
                     radio("Axisymmetric")->isChecked() &&
                     radio("Shell")->isChecked() &&
                     radio("Planar")->isChecked() &&
                     !radio("Solid")->isEnabled() && size->value() == 320 &&
                     dlg->findChild<QCheckBox *>("partTwist")->isChecked();
          size->setValue(400);
        } else {
          matched &= size->value() == 200 && radio("3D")->isChecked() &&
                     radio("Solid")->isChecked() &&
                     radio("Extrude")->isChecked();
          if (choice == "Axisymmetric") {
            radio("2D")->click();
            matched &=
                !radio("Eulerian")->isEnabled() && !radio("Solid")->isEnabled();
            wait(550);
            radio(choice)->click();
            auto twist = dlg->findChild<QCheckBox *>("partTwist");
            matched &= twist->isVisible() && radio("Planar")->isChecked();
            twist->click();
            size->setValue(320);
          } else
            radio(choice)->click();
        }
        wait(950);
        auto ok =
            dlg->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        if (choice == "Point") {
          QTimer::singleShot(record ? 650 : 120, dlg, [&] {
            auto prompt =
                qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!prompt)
              return;
            auto input = prompt->findChild<QLineEdit *>("pointCoordinates");
            if (!input) {
              prompt->reject();
              return;
            }
            input->setText("12, 8, 5");
            wait(800);
            QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent(input, &enter);
          });
        }
        click(ok, ok->rect().center());
      });
      timer.start(record ? 850 : 120);
      openRow(editing ? key(find_root_item("Parts")->child(0))
                      : key(find_root_item("Parts")));
      check(matched && !module_work_window_->isVisible(),
            "part dialog options " + choice);
      wait(700);
    };
    mark("创建部件，核对空间与类型联动，选择轴对称壳、包含扭转，近似尺寸 320");
    partDialog(false, "Axisymmetric");
    check(active_sketch_doc_ && viewer_->sketch_grid_ == 16, "sketch size");
    mark("绘制轴对称平面截面，完成后直接生成壳");
    tool("rect");
    coord(10, -40);
    coord(60, 40);
    button("sketchDone");
    check(parts->childCount() == 1 && features->childCount() == 1 &&
              params(parts->child(0))["base_shape"] == "Shell" &&
              params(features->child(0))["type"] == "Planar" &&
              QFileInfo(params(parts->child(0))["brep"].toString()).isFile(),
          "shell");
    mark("双击部件，核对先前设置并将近似尺寸改为 400");
    partDialog(true, {});
    check(params(parts->child(0))["approximate_size"].toDouble() == 400,
          "part edit");
    mark("创建第二个部件，选择三维可变形实体旋转");
    partDialog(false, "Revolve");
    tool("rect");
    coord(15, -25);
    coord(40, 25);
    mark("绕草图 Y 轴旋转 180 度，双击特征再改为 270 度");
    dialog("extrudeDialog", 360, 180, [&] { button("sketchDone"); });
    check(features->childCount() == 2 &&
              params(features->child(1))["type"] == "Revolve",
          "revolve");
    auto fid = key(features->child(1));
    dialog("extrudeDialog", 180, 270, [&] { openRow(fid); });
    check(key(features->child(1)) == fid &&
              params(features->child(1))["distance"].toDouble() == 270,
          "angle");
    mark("从特征进入内嵌草图，取消后保留几何与对象身份");
    auto path = params(parts->child(1))["brep"];
    feature_action_(features->child(1), "sketch");
    wait(850);
    check(active_sketch_doc_ && active_sketch_doc_->entity_count() == 4,
          "profile edit");
    button("sketchCancel");
    check(!active_sketch_doc_ && params(parts->child(1))["brep"] == path,
          "cancel sketch");
    mark("新建扫掠实体，在部件内依次绘制路径和法向截面");
    partDialog(false, "Sweep");
    tool("line");
    coord(-30, 0);
    coord(30, 0);
    doneTool();
    doneTool();
    button("sketchDone");
    check(active_sketch_doc_ && !active_sketch_doc_->entity_count() &&
              draft_definition_.contains("path_yaml"),
          "sweep path");
    tool("rect");
    coord(-10, -8);
    coord(10, 8);
    button("sketchDone");
    check(parts->childCount() == 3 &&
              params(features->child(2))["type"] == "Sweep" &&
              !params(features->child(2))["path_sketch"].toString().isEmpty() &&
              params(parts->child(2))["gmsh_volume_tag"].toInt() > 0,
          "sweep solid");
    wait(750);
    mark("选择点和坐标，在提示区输入三维坐标");
    partDialog(false, "Point");
    check(parts->childCount() == 4 &&
              params(features->child(3))["coordinates"].toList() ==
                  QVariantList{12., 8., 5.},
          "point");
    check(viewer_->mesh_grid_ && viewer_->mesh_grid_->GetNumberOfPoints() == 1 &&
              viewer_->actor_->GetVisibility() &&
              viewer_->actor_->GetProperty()->GetPointSize() >= 10,
          "point marker not visible");
    wait(1050);
    mark("在特征内重开扫掠截面并确认，核对路径与特征 ID");
    auto sweepId = key(features->child(2));
    auto pathName = params(features->child(2))["path_sketch"];
    feature_action_(features->child(2), "sketch");
    wait(750);
    check(active_sketch_doc_ && active_sketch_doc_->entity_count() == 4,
          "reopen profile");
    button("sketchDone");
    check(!active_sketch_doc_ && key(features->child(2)) == sweepId &&
              params(features->child(2))["path_sketch"] == pathName &&
              features->childCount() == 4,
          "edit profile");
    mark("保存重开，复核轴对称设置、尺寸、旋转角度和稳定 ID");
    auto project = dir + "/definitions.gmp.yaml";
    check(save_project(project) && load_project(project), "reload parts");
    auto p = find_root_item("Parts");
    auto f = find_root_item("Features");
    check(p->childCount() == 4 && f->childCount() == 4 &&
              key(f->child(1)) == fid &&
              params(p->child(0))["include_twist"].toBool() &&
              params(p->child(0))["approximate_size"].toDouble() == 400 &&
              params(f->child(1))["distance"].toDouble() == 270,
          "reload properties");
    model_tree_->setCurrentItem(p->child(1));
    wait(900);
    mcpCheck();
    mark("隔离会话验证 MCP 授权、预检、幂等创建和删除测试材料");
    check(!action_mcp_bridge_->isChecked() && !allow_model_writes_->isChecked(),
          "isolated MCP test");
    auto state = native_model_rpc("cae_session_get", {});
    QJsonObject scope{{"session_id", state["session_id"]},
                      {"project_uuid", state["project_uuid"]}};
    auto rev = state["model_revision"].toInteger();
    auto apply = [&](QString request, qint64 revision, QJsonObject op,
                     bool dry = false) {
      auto args = scope;
      args.insert("request_id", request);
      args.insert("expected_revision", revision);
      args.insert("operations", QJsonArray{op});
      args.insert("dry_run", dry);
      return native_model_rpc("cae_model_apply", args);
    };
    QJsonObject fields{{"type", "ComputeIsotropicElasticityTensor"},
                       {"youngs_modulus", "30000000000"},
                       {"poissons_ratio", "0.2"}};
    QJsonObject create{{"op", "create"},
                       {"kind", "Materials"},
                       {"name", "R03_Check"},
                       {"alias", "test"},
                       {"set", fields}};
    check(apply("off", rev, create)["code"] == "READ_ONLY", "MCP read only");
    allow_model_writes_->trigger();
    auto revoke = qScopeGuard([&] { allow_model_writes_->setChecked(false); });
    check(apply("dry", rev, create, true)["ok"].toBool() &&
              !child_count("Materials"),
          "MCP dry run");
    auto result = apply("once", rev, create);
    auto mid = result["aliases"].toObject()["test"].toString();
    check(!mid.isEmpty() && apply("once", rev, create)["replayed"].toBool() &&
              child_count("Materials") == 1 &&
              apply("late", rev, create)["code"] == "REVISION_CONFLICT",
          "MCP idempotence");
    auto material = find_root_item("Materials")->child(0);
    check(key(material) == mid && params(material) == fields.toVariantMap(),
          "MCP UI material");
    model_tree_->setCurrentItem(material);
    wait(1150);
    check(apply("remove", rev + 1, {{"op", "delete"}, {"object_id", mid}})["ok"]
                  .toBool() &&
              !child_count("Materials"),
          "MCP cleanup");
    allow_model_writes_->setChecked(false);
    scope.insert("kind", "Features");
    const auto objects =
        native_model_rpc("cae_model_read", scope)["objects"].toArray();
    bool found = false;
    for (const auto &obj : objects) {
      auto row = obj.toObject();
      if (row["object_id"] == fid &&
          row["params"].toObject()["distance"].toVariant().toDouble() == 270)
        found = true;
    }
    check(found && objects.size() == 4, "MCP reread");
    qInfo("MCP R03 PASS readonly dry_run create replay stale_revision remove "
          "reread");
    check(unexpected.isEmpty(), unexpected);
    qInfo("part_ui_r03_base PASS axisymmetric shell twist size=400 revolve=270 "
          "sketch_cancel MCP");
    return;
  }
#endif
  start();
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
  if (batchB) {
    const bool integrated = batchB == 4;
    const double original = 400000 - M_PI * 100 * 10;
    auto instances = [&] { return find_root_item("Assembly"); };
    auto formChild = [&](QString id) -> QWidget * {
      for (auto widget : findChildren<QWidget *>(id))
        if (widget->isVisible())
          return widget;
      throw std::runtime_error(("missing field " + id).toStdString());
    };
    auto beginInstance = [&] {
      module_tabs_->setCurrentIndex(5);
      wait(650);
      button("instanceCreate");
      auto list = qobject_cast<QListWidget *>(formChild("instanceParts"));
      click(list->viewport(), list->visualItemRect(list->item(0)).center());
      wait(750);
    };
    auto displayCount = [&] {
      return viewer_->property("assemblyActorCount").toInt();
    };
    auto assemblyPoint = [&](double x, double y, double z) {
      auto scenes = viewer_->render_window_->GetRenderers();
      scenes->InitTraversal();
      while (auto r = scenes->GetNextItem()) {
        if (r == viewer_->renderer_ || !r->GetInteractive() || !r->GetDraw())
          continue;
        r->SetWorldPoint(x, y, z, 1);
        r->WorldToDisplay();
        auto q = r->GetDisplayPoint();
        auto size = viewer_->render_window_->GetSize();
        return QPoint(
            qRound(q[0] * surface->width() / size[0]),
            qRound((size[1] - 1 - q[1]) * surface->height() / size[1]));
      }
      throw std::runtime_error("missing assembly viewport");
    };
    if (batchB == 3) {
      mark("建立源部件，切换到装配模块");
      tool("rect");
      coord(-20, -15);
      coord(20, 15);
      dialog("extrudeDialog", 10, 48, [&] { button("sketchDone"); });
      mark("实例 → 创建，选择部件，应用后保留窗口");
      beginInstance();
      button("instanceApply");
      check(instances()->childCount() == 1 && displayCount() == 1,
            "Apply did not create first instance");
      auto list = qobject_cast<QListWidget *>(formChild("instanceParts"));
      click(list->viewport(), list->visualItemRect(list->item(0)).center());
      wait(850);
      check(qobject_cast<QLabel *>(formChild("instanceFeedback"))
                ->text()
                .contains("重合"),
            "missing overlap warning");
      mark("原位预览与重合提示，勾选自动错位后沿 X 放置");
      button("instanceOffset");
      wait(740);
      button("instanceOk");
      check(instances()->childCount() == 2 &&
                params(instances()->child(1))["translate_x"].toDouble() >= 40,
            "not offset");
      wait(750);
      remove_item(instances()->child(1));
      wait(600);
      auto seed = key(instances()->child(0));
      auto pattern = [&](bool verifyDirection) {
        button("instanceLinear");
        click(surface, surface->rect().center());
        wait(500);
        doneTool();
        if (verifyDirection) {
          button("patternPreview");
          check(displayCount() == 1, "hidden preview still rendered");
          button("pickLine1");
          click(surface, assemblyPoint(0, -15, 48));
          wait(450);
          auto axis = qobject_cast<QComboBox *>(formChild("direction1"));
          check(axis->currentIndex() == 3 &&
                    std::abs(axis->currentData().value<QVector3D>().x()) > .999,
                "straight edge not selected");
          button("reverse1");
          button("patternPreview");
          wait(500);
          axis->setCurrentIndex(0);
          button("reverse1");
        }
        for (int i : {1, 2}) {
          qobject_cast<QSpinBox *>(formChild("count" + QString::number(i)))
              ->setValue(i == 1 ? 2 : 3);
          qobject_cast<QDoubleSpinBox *>(
              formChild("spacing" + QString::number(i)))
              ->setValue(i == 1 ? 80 : 65);
          wait(620);
        }
        check(displayCount() == 6 && instances()->childCount() == 1,
              "pattern preview mutated the model");
      };
      mark("保留一个种子，视口选中后按中键，预览 2 × 3 并取消");
      pattern(true);
      button("instanceCancel");
      check(displayCount() == 1 && instances()->childCount() == 1,
            "cancel left copies");
      mark("再次创建阵列，数量包含种子，确认后共六个实例");
      pattern(false);
      button("instanceOk");
      wait(800);
      check(instances()->childCount() == 6 &&
                key(instances()->child(0)) == seed,
            "wrong pattern count");
      QSet<QString> ids;
      QList<QVariantMap> before;
      for (int i = 0; i < 6; i++) {
        auto row = instances()->child(i);
        ids << key(row);
        before << params(row);
        check(before.last()["translate_x"].toDouble() == (i % 2) * 80 &&
                  before.last()["translate_y"].toDouble() == (i / 2) * 65,
              "incorrect pattern position");
      }
      check(ids.size() == 6, "duplicate IDs");
      mark("双击一个阵列成员，单独平移和旋转，核对其余五个");
      auto moving = key(instances()->child(3));
      openRow(moving);
      wait(500);
      button("instanceLock");
      check(!formChild("translate_z")->isEnabled(), "lock failed");
      button("instanceLock");
      qobject_cast<QDoubleSpinBox *>(formChild("translate_z"))->setValue(23);
      qobject_cast<QDoubleSpinBox *>(formChild("rotate_z"))->setValue(30);
      wait(950);
      button("instanceOk");
      for (int i = 0; i < 6; i++)
        if (i != 3)
          check(before[i] == params(instances()->child(i)), "sibling changed");
      check(params(instances()->child(3))["translate_z"].toDouble() == 23,
            "translation missing");
      mark("隔离当前实例，再恢复全部实例");
      button("instanceIsolate");
      check(displayCount() == 1, "isolate failed");
      wait(700);
      button("instanceIsolate");
      check(displayCount() == 6, "restore failed");
      click(surface, assemblyPoint(0, -15, 25));
      wait(350);
      check(key(model_tree_->currentItem()) == seed,
            "viewport selection did not reach tree");
      auto path = dir + "/instances.gmp.yaml";
      check(save_project(path) && load_project(path),
            "instance project reopen failed");
      mark("重开后把源部件高度从 48 改为 64 mm，六个实例同步刷新");
      model_tree_->setCurrentItem(find_root_item("Parts")->child(0));
      wait(300);
      dialog("extrudeDialog", 48, 64,
             [&] { openRow(key(find_root_item("Features")->child(0))); });
      module_tabs_->setCurrentIndex(5);
      wait(1200);
      check(displayCount() == 6 &&
                std::abs(viewer_->property("assemblyMaxZ").toDouble() - 87) <
                    .01,
            "source update not reflected");
      for (int i = 0; i < 6; i++)
        check(ids.contains(key(instances()->child(i))) &&
                  params(instances()->child(i))["part"] ==
                      find_root_item("Parts")->child(0)->text(0),
              "identity lost");
      check(params(instances()->child(3))["rotate_z"].toDouble() == 30,
            "rotation lost");
      qInfo("part_ui_c_instances PASS 6 instances, 6 unique IDs, 1 part, Z max "
            "87");
      return;
    }
    if (integrated) {
      mark("绘制 12 边工字形截面，拉伸 200 mm");
      tool("line");
      for (QPoint q : QList<QPoint>{{-30, -50},
                                    {30, -50},
                                    {30, -40},
                                    {5, -40},
                                    {5, 40},
                                    {30, 40},
                                    {30, 50},
                                    {-30, 50},
                                    {-30, 40},
                                    {-5, 40},
                                    {-5, -40},
                                    {-30, -40},
                                    {-30, -50}})
        coord(q.x(), q.y());
      doneTool();
      doneTool();
      dialog("extrudeDialog", 10, 200, [&] { button("sketchDone"); });
    } else {
      mark("绘制矩形，建立 100 × 60 × 60 mm 实体");
      tool("rect");
      coord(-50, -30);
      coord(50, 30);
      dialog("extrudeDialog", 10, 60, [&] { button("sketchDone"); });
    }
    check(parts->childCount() == 1, "missing test part");
    auto part = [&] { return find_root_item("Parts")->child(0); };
    auto prop = [&] { return params(part()); };
    auto view = [&] {
      auto camera = viewer_->renderer_->GetActiveCamera();
      if (integrated)
        camera->SetPosition(510, 200, 260);
      else
        camera->SetPosition(200, 145, 165);
      camera->SetFocalPoint(0, 0, integrated ? 100 : 30);
      camera->SetViewUp(0, 0, 1);
      viewer_->renderer_->ResetCamera();
      viewer_->render_window_->Render();
      wait();
    };
    auto pick = [&](double x, double y, double z) {
      auto r = viewer_->renderer_;
      r->SetWorldPoint(x, y, z, 1);
      r->WorldToDisplay();
      auto q = r->GetDisplayPoint();
      auto size = viewer_->render_window_->GetSize();
      auto point =
          QPoint(qRound(q[0] * surface->width() / size[0]),
                 qRound((size[1] - 1 - q[1]) * surface->height() / size[1]));
      mouse(surface, point, QEvent::MouseMove, Qt::NoButton, Qt::NoButton);
      wait(320);
      click(surface, point);
      wait(680);
    };
    auto choice = [&](QString name, int index) {
      QComboBox *c = nullptr;
      for (auto widget : findChildren<QComboBox *>(name))
        if (widget->isVisible()) {
          c = widget;
          break;
        }
      check(c && c->isVisible() && index < c->count(),
            "missing choice " + name);
      c->setCurrentIndex(index);
      wait(620);
    };
    auto hint = [&] { return findChild<QLabel *>("operationHint")->text(); };
    auto volume = [&] { return prop().value("volume").toDouble(); };
    auto groups = [&] {
      return prop()
          .value("cell_groups")
          .toString()
          .split(" ", Qt::SkipEmptyParts);
    };
    view();
    if (batchB == 1 || integrated) {
      mark(integrated ? "形状 → 切削 → 拉伸，选取腹板平面和竖直参考边"
                      : "形状 → 切削 → 拉伸，选取 YZ 端面和竖直参考边");
      button("cutExtrude");
      if (integrated) {
        pick(5, 0, 100);
        pick(5, 40, 100);
      } else {
        pick(50, 0, 30);
        pick(50, 30, 30);
      }
      check(active_sketch_doc_ && viewer_->is_2d_mode(),
            "face did not align: " + hint());
      mark("在局部草图中画半径 10 mm 的圆");
      tool("circle");
      coord(0, 0);
      coord(10, 0);
      button("sketchDone");
      mark("核对深度、反向箭头与到指定面的拾取时机");
      button("cutFlip");
      button("cutFlip");
      choice("cutLimit", 1);
      button("cutOk");
      check(features->childCount() == 1 && hint().contains("终止面"),
            "target face requested out of order");
      if (integrated)
        pick(5, 0, 100);
      else
        pick(50, 0, 30);
      check(features->childCount() == 1, "invalid face committed a feature");
      button("opBack");
      mark("选择贯穿，检查通孔与所属部件");
      choice("cutLimit", 2);
      button("cutOk");
      check(features->childCount() == 2 && parts->childCount() == 1 &&
                std::abs(volume() -
                         (integrated ? original : 360000 - M_PI * 100 * 100)) <
                    .01,
            "wrong through cut: " + hint());
      check(groups().size() == 1 && sketches->childCount() == 2,
            "wrong cut history");
      view();
      wait(1300);
      check(!viewer_->mapper_->GetScalarVisibility(),
            "Part preview reverted to mesh scalar coloring");
      grab().save(dir + "/hole.png");
    }
    {
      const int prior = batchB == 2 ? 1 : 2;
      const double expected = integrated    ? original
                              : batchB == 1 ? 360000 - M_PI * 100 * 100
                                            : 360000;
      const auto initialPart = prop();
      auto readShape = [&] {
        QFile shape(prop()["brep"].toString());
        check(shape.open(QIODevice::ReadOnly), "cannot read BREP");
        return shape.readAll();
      };
      const auto initialShape = readShape();
      mark("工具 → 切分 → 体，使用点和法向定义平面");
      auto choosePlane = [&] {
        button("cellPartition");
        auto list = qobject_cast<QListWidget *>(formChild("partitionMethods"));
        check(list && list->item(0)->text() == "定义切割平面", "plane method");
        click(list->viewport(), list->visualItemRect(list->item(0)).center());
        wait(850);
        check(findChild<QPushButton *>("pointNormal")->isVisible() &&
                  !findChild<QPushButton *>("opDone")->isVisible(),
              "single cell should go directly to plane definition");
      };
      choosePlane();
      button("pointNormal");
      if (integrated) {
        pick(30, 50, 100);
        pick(30, 50, 135);
      } else {
        pick(0, 30, 60);
        pick(24, 30, 60);
      }
      check(features->childCount() == prior, "premature partition");
      wait(600);
      if (batchB == 2) {
        auto preview = findChild<QPushButton *>("createPartition");
        check(preview && preview->isVisible(), "missing initial preview");
        mark("预览切面，取消后核对原实体，再重新创建");
        button("opCancel");
        check(parts->childCount() == 1 && features->childCount() == 1 &&
                  prop() == initialPart && readShape() == initialShape,
              "cancelled partition changed model");
        mark("三点法：重复点与共线点均应被拒绝");
        choosePlane();
        button("threePoints");
        pick(-50, 30, 60);
        pick(-50, 30, 60);
        check(hint().contains("不同"), "duplicate point accepted");
        pick(0, 30, 60);
        pick(50, 30, 60);
        check(hint().contains("共线"), "collinear points accepted");
        mark("退回重选，用三个中点定义切面，预览后重选第三点");
        button("opBack");
        button("opBack");
        pick(0, 30, 60);
        pick(0, -30, 60);
        pick(0, 30, 0);
        check(preview->isVisible(), "three-point preview missing");
        button("opBack");
        check(!preview->isVisible() && hint().contains("第三"),
              "lost first two points");
        pick(0, 30, 0);
        check(preview->isVisible(), "three-point retry failed");
        button("opCancel");
        check(features->childCount() == 1 && prop() == initialPart &&
                  readShape() == initialShape,
              "cancelled three-point plane modified geometry");
        mark("垂直于边：选直边，拒绝边外点，改选边中点");
        choosePlane();
        button("normalToEdge");
        pick(24, 30, 60);
        pick(0, -30, 60);
        check(!preview->isVisible(), "off-edge point accepted");
        pick(0, 30, 60);
        check(preview->isVisible(), "normal-to-edge preview missing");
        button("opBack");
        check(!preview->isVisible() && hint().contains("该边"), "edge lost");
        pick(0, 30, 60);
        check(preview->isVisible(), "normal-to-edge retry failed");
        button("opCancel");
        check(features->childCount() == 1 && prop() == initialPart &&
                  readShape() == initialShape,
              "cancelled normal-to-edge modified part");
        mark("点和法向：选中点和直边，回退后重新选择法向");
        choosePlane();
        button("pointNormal");
        pick(0, 30, 60);
        pick(24, 30, 60);
        button("opBack");
        check(!preview->isVisible() && hint().contains("法向"), "point lost");
        pick(24, 30, 60);
        check(preview->isVisible(), "point and normal retry failed");
      }
      mark("创建切分，核对一个部件中的两个独立体域");
      button("createPartition");
      check(groups().size() == 2 && std::abs(volume() - expected) < .01 &&
                parts->childCount() == 1 && features->childCount() == prior + 1,
            "partition failed: " + hint());
      for (auto name : groups())
        check(mesh_snapshot_.group(name).is_valid(), "invalid group " + name);
      mark("属性模块中分别创建铜和钢材料与均质实体截面");
      module_tabs_->setCurrentIndex(2);
      wait(800);
      auto field = [&](QString id, QString value) {
        QLineEdit *e = nullptr;
        for (auto widget : findChildren<QLineEdit *>(id))
          if (widget->isVisible()) {
            e = widget;
            break;
          }
        check(e && e->isVisible(), "missing field " + id);
        e->setText(value);
      };
      for (int i = 0; i < 2; ++i) {
        button("newMaterial");
        field("materialName", i ? "Steel" : "Copper");
        field("elasticE", i ? "210000000000" : "110000000000");
        field("elasticNu", i ? "0.3" : "0.34");
        wait(700);
        button("materialOk");
        button("newSection");
        field("sectionName", i ? "SteelSolid" : "CopperSolid");
        button("sectionContinue");
        choice("sectionChoiceMaterial", i);
        button("sectionOk");
      }
      view();
      auto assign = [&](int index) {
        button("assignSection");
        if (integrated)
          pick(30, 45, index ? 150 : 50);
        else
          pick(index ? 25 : -25, 0, 60);
        doneTool();
        choice("assignChoice", index);
        button("assignOk");
        wait(600);
      };
      auto hasIssue = [&](QString code) {
        for (const auto &issue : collect_workflow_issues())
          if (issue.toMap()["code"] == code)
            return true;
        return false;
      };
      mark("选中第一个体，中键结束选择，指派铜截面");
      assign(0);
      check(hasIssue("CELL_SECTION_MISSING"),
            "unassigned region was not detected");
      if (batchB == 2) {
        mark("检查重复主截面的黄色提示，在管理器中删除重叠指派");
        button("assignSection");
        pick(-25, 0, 60);
        doneTool();
        choice("assignChoice", 1);
        button("assignOk");
        check(hasIssue("CELL_SECTION_OVERLAP"),
              "overlapping sections were not detected");
        wait(900);
        button("sectionManager");
        auto table = findChild<QTableWidget *>("assignmentTable");
        check(table && table->rowCount() == 3,
              "assignment manager lost overlap");
        for (int i = 0; i < table->rowCount(); ++i)
          if (table->item(i, 1)->text() == "SteelSolid")
            click(table->viewport(),
                  table->visualItemRect(table->item(i, 1)).center());
        wait(660);
        button("unassign");
        button("managerClose");
        check(!hasIssue("CELL_SECTION_OVERLAP"),
              "removed overlap is still present");
      }
      mark("选择另一个体并指派钢截面，检查两个体组");

      assign(1);
      check(!hasIssue("CELL_SECTION_MISSING") &&
                !hasIssue("CELL_SECTION_OVERLAP"),
            "unexpected section diagnostics");
      button("sectionManager");
      wait(1250);
      auto ss = find_root_item("Sections");
      auto a = params(ss->child(0))["block"].toString(),
           b = params(ss->child(1))["block"].toString();
      check(a != b && groups().contains(a) && groups().contains(b),
            "crossed or missing sections");
      auto input = build_materials_block(find_root_item("Materials"));
      QFile file(dir + (batchB == 1 ? "/cut-materials.i" : "/materials.i"));
      check(file.open(QIODevice::WriteOnly), "cannot write input");
      file.write(input.toUtf8());
      file.close();
      check(input.contains(a) && input.contains(b) &&
                input.contains("Copper") && input.contains("Steel"),
            "missing blocks in generated materials");
      grab().save(dir + "/assigned.png");
      button("managerClose");
      if (integrated) {
        mark("装配经过开孔和切分的工字梁，保存工程");
        beginInstance();
        button("instanceOk");
        wait(600);
        check(instances()->childCount() == 1, "assembly instance missing");
        mark("点选工字梁，沿 X 正向按 120 mm 间距放置两个实例");
        button("instanceLinear");
        click(surface, assemblyPoint(5, 0, 150));
        wait(500);
        doneTool();
        qobject_cast<QDoubleSpinBox *>(formChild("spacing1"))->setValue(120);
        wait(850);
        button("instanceOk");
        wait(600);
        check(instances()->childCount() == 2 && displayCount() == 2,
              "beam pattern failed");
      }
      mark("重开工程，复核两组材料和截面引用");
      QString path = dir + (integrated    ? "/beam200.gmp.yaml"
                            : batchB == 1 ? "/cut.gmp.yaml"
                                          : "/regions.gmp.yaml");
      check(save_project(path) && load_project(path), "cannot reopen");
      const auto restored = build_materials_block(find_root_item("Materials"));
      if (restored != input)
        qWarning().noquote()
            << "Input diff: before" << input << "after" << restored;
      check(params(find_root_item("Sections")->child(0))["block"] == a &&
                params(find_root_item("Sections")->child(1))["block"] == b,
            "reopened sections no longer own their blocks");
      check(groups().size() == 2 && restored == input,
            "section assignment not preserved");
      model_tree_->setCurrentItem(part());
      wait(420);
      module_tabs_->setCurrentIndex(2);
      wait(760);
      view();
      check(mesh_snapshot_.group(a).is_valid() &&
                mesh_snapshot_.group(b).is_valid(),
            "missing saved volume groups");
      button("sectionManager");
      wait(800);
      button("managerClose");
    }
    if (integrated) {
      auto parent = key(find_root_item("Features")->child(0));
      auto id = key(instances()->child(0));
      auto other = key(instances()->child(1));
      auto oldHash = mesh_snapshot_.mesh_sha256;
      auto originalGroups = groups();
      auto oldMesh = prop()["mesh"];
      auto material = build_materials_block(find_root_item("Materials"));
      mark("试改为 60 mm，使腹板孔失去支承面，检查失败回退");
      module_tabs_->setCurrentIndex(1);
      wait(400);
      dialog("extrudeDialog", 200, 60, [&] { openRow(parent); });
      check(prop()["mesh"] == oldMesh && std::abs(volume() - original) < .01 &&
                mesh_snapshot_.mesh_sha256 == oldHash &&
                findChild<QLabel *>("rebuildNotice")->isVisible() &&
                findChild<QLabel *>("rebuildNotice")
                    ->text()
                    .contains("父面引用失效"),
            "failed rebuild changed stable model");
      wait(1200);
      mark("从失败提示重新编辑，改为 240 mm，重放切削和切分");
      dialog("extrudeDialog", 200, 240, [&] { button("repairFeature"); });
      check(std::abs(volume() - original - 80000) < .01 &&
                oldMesh != prop()["mesh"],
            "regeneration failed: " + hint() + " " +
                findChild<QLabel *>("rebuildNotice")->text());
      check(groups().size() == 2 && groups().contains(originalGroups[0]) &&
                groups().contains(originalGroups[1]),
            "lost region references");
      wait(900);
      module_tabs_->setCurrentIndex(2);
      wait(550);
      button("sectionManager");
      wait(850);
      button("managerClose");
      mark("另存并重开，复核孔、体域、截面、实例与新网格");
      auto path = dir + "/beam240.gmp.yaml";
      check(save_project(path) && load_project(path), "save as failed");
      check(std::abs(volume() - original - 80000) < .01 &&
                key(instances()->child(0)) == id &&
                material == build_materials_block(find_root_item("Materials")),
            "handoff mismatch");
      module_tabs_->setCurrentIndex(5);
      wait(1450);
      auto state = [](QTreeWidgetItem *item) {
        return item->data(0, PropertyEditor::kStatusRole).toString();
      };
      auto inputs = find_root_item("Input Cases"),
           meshes = find_root_item("Mesh");
      check(inputs && inputs->childCount() == 2 &&
                state(inputs->child(0)) == "Stale" &&
                state(inputs->child(1)) == "Generated",
            "input freshness not preserved");
      check(meshes && meshes->childCount() >= 2 &&
                state(meshes->child(meshes->childCount() - 2)) == "Stale" &&
                state(meshes->child(meshes->childCount() - 1)) == "Generated" &&
                oldHash != mesh_snapshot_.mesh_sha256,
            "mesh freshness not preserved");
      check(displayCount() == 2 && key(instances()->child(1)) == other &&
                params(instances()->child(1))["translate_x"].toDouble() ==
                    120 &&
                std::abs(viewer_->property("assemblyMaxZ").toDouble() - 240) <
                    .01,
            "rebuilt assembly stale");
      module_tabs_->setCurrentIndex(1);
      wait(550);
      auto feature = [&](int i) {
        return find_root_item("Features")->child(i);
      };
      auto command = [&](int index, QString name, int answer = -1) {
        auto item = feature(index);
        model_tree_->setCurrentItem(item);
        wait(300);
        check(context_object_selector_->currentText()==part()->text(0),"feature lost owning part");
        QMenu menu(this);
        feature_menu_(&menu, item);
        auto action = menu.findChild<QAction *>("feature_" + name);
        check(action && action->isEnabled(), "feature command " + name);
        if (index == 0)
          check(!menu.findChild<QAction *>("feature_suppress")->isEnabled(),
                "base suppression");
        auto popup = part_tree_->viewport()->mapToGlobal(QPoint(140, 65));
        menu.move(popup);
        menu.show();
        menu.setActiveAction(action);
        pointer = mapFromGlobal(
            menu.mapToGlobal(menu.actionGeometry(action).center()));
        wait(550);
        QTimer answerTimer;
        answerTimer.setSingleShot(true);
        bool seen = false, impact = false;
        connect(&answerTimer, &QTimer::timeout, this, [&] {
          if (auto box = qobject_cast<QMessageBox *>(
                  QApplication::activeModalWidget())) {
            seen = true;
            impact = box->text().contains(feature(2)->text(0));
            auto b = box->button(answer < 0 ? QMessageBox::Ok
                                 : answer   ? QMessageBox::Yes
                                            : QMessageBox::No);
            if (b)
              b->click();
            else
              box->reject();
          }
        });
        answerTimer.start(record ? 1050 : 140);
        click(&menu,menu.actionGeometry(action).center());
        if (answer >= 0 || name == "children")
          check(seen && impact, "missing dependency warning");
        wait(820);
      };
      mark("双击切削与切分，核对父特征、终止条件及平面后取消");
      for (int i : {1, 2}) {
        QTimer timer;
        timer.setSingleShot(true);
        bool matched = false;
        connect(&timer, &QTimer::timeout, this, [&] {
          auto dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
          if (!dlg)
            return;
          auto end = dlg->findChild<QComboBox *>("featureEnd");
          auto amount = dlg->findChild<QDoubleSpinBox *>("featureAmount");
          matched = dlg->objectName() == "secondaryFeatureDialog" && amount &&
                    (i == 1 ? (end && end->currentIndex() == 2 &&
                               !amount->isEnabled())
                            : amount->value() == 0);
          dlg->reject();
        });
        timer.start(record ? 1150 : 160);
        openRow(key(feature(i)));
        check(matched && module_tabs_->currentIndex() == 1 &&
                  !module_work_window_->isVisible(),
              "secondary editor");
      }
      mark("显示基础特征的子项，确认贯穿孔与切分的依赖顺序");
      command(0, "children");
      auto stableMesh = prop()["mesh"];
      mark("尝试删除切削，核对下游切分受影响，选择取消");
      command(1, "delete", 0);
      check(feature(2) && prop()["mesh"] == stableMesh, "delete cancel");
      mark("抑制切削及其子项，恢复无孔工字梁");
      command(1, "suppress", 1);
      check(params(feature(1))["suppressed"].toBool() &&
                params(feature(2))["suppressed"].toBool() &&
                std::abs(volume() - 480000) < .01,
            "cascade suppression " + hint());
      auto paused = dir + "/suppressed.gmp.yaml";
      check(save_project(paused) && load_project(paused), "save suppressed");
      wait(600);
      check(params(feature(1))["suppressed"].toBool() &&
                params(feature(2))["suppressed"].toBool(),
            "suppression persisted");
      mark("重开后只恢复父特征，孔恢复、切分保持抑制");
      command(1, "resume");
      check(!params(feature(1))["suppressed"].toBool() &&
                params(feature(2))["suppressed"].toBool() &&
                groups().size() == 1 &&
                std::abs(volume() - original - 80000) < .01,
            "resume parent " + hint());
      mark("再次抑制父项，直接恢复子项，复核父项自动恢复和原体域标识");
      command(1, "suppress", 1);
      command(2, "resume");
      check(!params(feature(1))["suppressed"].toBool() &&
                !params(feature(2))["suppressed"].toBool() &&
                groups().size() == 2 && groups().contains(originalGroups[0]) &&
                groups().contains(originalGroups[1]),
            "resume chain " + hint());
      mark("关闭确定时重新生成，暂存 250 mm，原网格保持不变");
      stableMesh = prop()["mesh"];
      defer = true;
      dialog("extrudeDialog", 240, 250, [&] { openRow(parent); });
      defer = false;
      check(params(feature(0))["pending"].toBool() &&
                prop()["mesh"] == stableMesh,
            "defer");
      mark("特征 → 重新生成，检查体积和原截面指派");
      command(0, "regenerate");
      check(!params(feature(0))["pending"].toBool() &&
                std::abs(volume() - original - 100000) < .01 &&
                material == build_materials_block(find_root_item("Materials")),
            "deferred regeneration " + hint());
      mcpCheck();
      mark("在测试副本确认级联删除，核对仅保留基础拉伸");
      command(1, "delete", 1);
      check(find_root_item("Features")->childCount() == 1 &&
                key(feature(0)) == parent &&
                std::abs(volume() - 500000) < .01 &&
                prop()["feature"] == feature(0)->text(0),
            "delete cascade " + hint());
      wait(1150);
      qInfo(
          "R03 PASS parents cascade suppress resume save deferred delete MCP");
      qInfo().noquote() << "part_ui_c_rebuild PASS depth 200 -> 60 rejected -> "
                           "240 -> 250 final base volume"
                        << QString::number(volume(), 'f', 6) << groups();
      return;
    }
    if (batchB == 2)
      mcpCheck();
    qInfo().noquote() << "part_ui_b_" + QString(batchB == 1 ? "cut" : "regions")
                      << "PASS" << "volume" << QString::number(volume(), 'f', 6)
                      << "groups" << groups();
    return;
  }
#endif
  if (!beam) {
    mark("连续画线、撤销和闭合轮廓");
    tool("line");
    coord(-40, -25);
    coord(40, -25);
    coord(40, 25);
    action_undo_->trigger();
    wait();
    check(active_sketch_doc_->entity_count() == 1,
          "undo must remove last segment only");
    coord(40, 25);
    coord(-40, 25);
    coord(-40, -25);
    check(active_sketch_doc_->closed_loops().size() == 1 &&
              active_sketch_doc_->constraints().size() == 4,
          "line chain lost coincidences");
    doneTool();
    check(viewer_->sketch_tool() == SketchToolDrawLine,
          "first middle must keep Line");
    coord(-65, 0);
    coord(65, 0);
    doneTool();
    doneTool();
    check(viewer_->sketch_tool() == SketchToolSelect,
          "second middle did not exit");
    auto drag = [&](QPoint a, QPoint b) {
      mouse(surface, a, QEvent::MouseButtonPress, Qt::LeftButton,
            Qt::LeftButton);
      mouse(surface, b, QEvent::MouseMove, Qt::NoButton, Qt::LeftButton);
      wait(650);
      mouse(surface, b, QEvent::MouseButtonRelease, Qt::LeftButton,
            Qt::NoButton);
      wait(500);
    };
    auto box = [&] { drag(pt(-50, 33), pt(50, -33)); };
    box();
    check(viewer_->sketch_selection().size() == 5, "crossing selection failed");
    findChild<QComboBox *>("sketchFilter")->setCurrentIndex(1);
    box();
    check(viewer_->sketch_selection().size() == 4, "inside selection failed");
    auto filters = findChild<QComboBox *>("sketchFilter");
    for (int mode : {2, 3, 4}) {
      filters->setCurrentIndex(mode);
      box();
      check(viewer_->sketch_selection().size() == (mode == 4 ? 0 : 1),
            "incorrect crossing or exterior filter");
    }
    mark("选择过滤、水平约束与尺寸冲突检查");
    filters->setCurrentIndex(1);
    button("addConstraint");
    button("applyConstraint");
    drag(pt(-50, -18), pt(50, -32));
    check(active_sketch_doc_->constraints().size() == 5,
          "horizontal constraint not committed");
    viewer_->add_dimension_for_selection(int(SketchConstraintType::Distance),
                                         80);
    check(active_sketch_doc_->constraints().size() == 6, "length not applied");
    auto dimensioned = active_sketch_doc_->to_yaml_string();
    viewer_->add_dimension_for_selection(int(SketchConstraintType::Distance),
                                         70);
    check(dimensioned == active_sketch_doc_->to_yaml_string(),
          "a conflicting driving dimension changed the sketch");
    wait(900);
    action_undo_->trigger();
    check(active_sketch_doc_->constraints().size() == 5,
          "undo must remove the accepted dimension only");
    button("sketchDone");
    check(viewer_->sketch_selection().size() == 1 &&
              viewer_->sketch_selection().front() ==
                  active_sketch_doc_->entities().back().id,
          "open segment was not located");
    wait(700);
    check(active_sketch_doc_ && parts->childCount() == 0,
          "open contour must not commit");
    grab().save(dir + "/constraints.png");
    button("sketchCancel");
    check(!active_sketch_doc_ && !parts->childCount() &&
              !sketches->childCount() && !features->childCount(),
          "cancel left objects");
  } else {
    mark("绘制两个翼缘和腹板");
    tool("rect");
    coord(-30, 40);
    coord(30, 50);
    coord(-30, -50);
    coord(30, -40);
    coord(-5, -45);
    coord(5, 45);
    check(active_sketch_doc_->entity_count() == 12, "rectangle input failed");
    mark("预览裁剪，保留闭合工字形轮廓");
    tool("trim");
    for (int sign : {1, -1}) {
      for (QPointF xy : {QPointF(0, 40), QPointF(-5, 42.5), QPointF(5, 42.5),
                         QPointF(0, 45)}) {
        QPoint pos = pt(xy.x(), sign * xy.y());
        mouse(surface, pos, QEvent::MouseMove, Qt::NoButton, Qt::NoButton);
        wait(460);
        click(surface, pos);
        wait(280);
      }
    }
    doneTool();
    auto profile = active_sketch_doc_->to_yaml_string();
    action_undo_->trigger();
    wait();
    check(profile != active_sketch_doc_->to_yaml_string(), "trim undo failed");
    action_redo_->trigger();
    wait();
    check(profile == active_sketch_doc_->to_yaml_string(), "trim redo failed");
    auto loops = active_sketch_doc_->closed_loops();
    if (loops.size() != 1)
      qWarning().noquote() << active_sketch_doc_->to_yaml_string();
    check(loops.size() == 1 && loops[0].size() == 12 &&
              active_sketch_doc_->entity_count() == 12,
          "I profile must contain 12 perimeter edges");
    double area = 0;
    for (auto &e : active_sketch_doc_->entities())
      area += (e.p1.x * e.p2.y - e.p2.x * e.p1.y) * .5;
    check(std::abs(std::abs(area) - 2000) < 1e-6, "wrong I section area");
    grab().save(dir + "/profile.png");
    auto finish = [&](double depth) {
      dialog("extrudeDialog", 10, depth, [&] { button("sketchDone"); });
      check(!active_sketch_doc_ && viewer_->has_stage_data() &&
                viewer_->stage_data_visible() &&
                module_tabs_->currentIndex() == 1 &&
                viewer_->current_mesh_dimension() == 3,
            "missing solid preview");
    };
    mark("确认拉伸深度，创建实体部件");
    finish(200);
    check(parts->childCount() == 1 && features->childCount() == 1,
          "extrusion missing");
    auto first = key(features->child(0));
    auto partId = key(parts->child(0));
    part_tree_->expandAll();
    wait(1150);
    grab().save(dir + "/beam.png");
    start();
    tool("rect");
    coord(-16, -12);
    coord(16, 12);
    finish(35);
    mark("保存并重开两个部件，编辑首个拉伸特征");
    auto path = dir + "/two-parts.gmp.yaml";
    check(save_project(path) && load_project(path), "save/reopen failed");
    wait(850);
    parts = find_root_item("Parts");
    features = find_root_item("Features");
    sketches = find_root_item("Sketches");
    check(parts->childCount() == 2 && features->childCount() == 2 &&
              sketches->childCount() == 2,
          "object counts changed after reopen");
    check(key(parts->child(0)) == partId && key(features->child(0)) == first,
          "identity changed");
    part_tree_->expandAll();
    wait();
    dialog("extrudeDialog", 200, 240, [&] { openRow(first); });
    check(features->childCount() == 2 &&
              params(features->child(0))["distance"].toDouble() == 240 &&
              params(features->child(1))["distance"].toDouble() == 35,
          "edit changed wrong feature");
    check(
        params(parts->child(0))["mesh"] == params(features->child(0))["mesh"] &&
            params(parts->child(1))["mesh"] != params(parts->child(0))["mesh"],
        "wrong mesh owner");
    wait(1250);
    auto variables = surface->window()->findChild<QWidget *>("viewerArrays");
    check(variables && !variables->isVisible(), "Part must hide mesh arrays");
    module_tabs_->setCurrentIndex(9);
    wait(820);
    check(!variables->isVisible(), "Mesh must start without scalar arrays");
    check(!findChild<QAction *>("meshDataArrays"), "old viewport toggle");
    module_tabs_->setCurrentIndex(11);
    wait(850);
    auto field = findChild<QComboBox *>("caePrimaryField");
    check(!variables->isVisible() && field && field->isVisible() &&
              field->count() > 0,
          QString("Visualization primary field selector: legacy=%1 visible=%2 "
                  "entries=%3")
              .arg(variables->isVisible())
              .arg(field && field->isVisible())
              .arg(field ? field->count() : -1));
    module_tabs_->setCurrentIndex(1);
    wait(1100);
    check(!variables->isVisible() && viewer_->stage_data_visible(),
          "Part view restore failed");
  }
  qInfo("part_ui_a_%s PASS", beam ? "beam" : "sketch");
}
} // namespace gmp
