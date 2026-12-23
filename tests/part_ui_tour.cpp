#include "gmp/MainWindow.h"
#include "gmp/PropertyEditor.h"
#include "gmp/VtkViewer.h"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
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
#include <vtkDataSetMapper.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkRenderer.h>
#endif

namespace gmp {
void MainWindow::run_part_ui_contract(bool beam, const QString &dir,
                                      int batchB) {
  auto check = [](bool ok, QString msg) {
    if (!ok)
      throw std::runtime_error(msg.toStdString());
  };
  action_new_->trigger();
  auto parts = find_root_item("Parts");
  auto features = find_root_item("Features");
  auto sketches = find_root_item("Sketches");
  const bool record = qEnvironmentVariableIsSet("GMP_PART_RECORD");
  QString clip = dir + (batchB == 1   ? "/cut"
                        : batchB == 2 ? "/regions"
                        : beam        ? "/beam"
                                      : "/sketch");
  QTimer recorder;
  QElapsedTimer clock;
  QPoint pointer;
  if (record) {
    vertical_split_->setSizes({height() - 110, 80});
    main_split_->setSizes({246, width() - 246, 0});
    QDir().mkpath(clip);
    clock.start();
    connect(&recorder, &QTimer::timeout, this, [&] {
      QImage frame(size(), QImage::Format_RGB32);
      frame.fill(Qt::white);
      QPainter paint(&frame);
      paint.drawPixmap(rect(), grab());
      for (auto w : QApplication::topLevelWidgets()) {
        if (w->isVisible() && qobject_cast<QDialog *>(w) && w->parentWidget() &&
            w->windowType() != Qt::Popup) {
          auto r = QRect(mapFromGlobal(w->mapToGlobal(QPoint())), w->size());
          paint.drawPixmap(r, w->grab());
          paint.setPen(QColor("#8394a6"));
          paint.drawRect(r);
        }
      }
      paint.setPen(QPen(QColor("#ffc13d"), 2));
      paint.setBrush(QColor(245, 154, 23, 65));
      paint.drawEllipse(pointer, 9, 9);
      paint.end();
      frame.save(clip + "/" + QString::number(clock.elapsed()) + ".jpg", "JPG",
                 94);
    });
    recorder.start(100);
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
    click(w, w->rect().center());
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
  part_tree_->verticalScrollBar()->setValue(0);
  wait(550);
  start();
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
  if (batchB) {
    auto mark = [&](QString label) {
      if (!record)
        return;
      QFile file(clip + "/steps.txt");
      check(file.open(QIODevice::Append), "cannot save recording markers");
      QTextStream(&file) << clock.elapsed() << " " << label << "\n";
    };
    mark("绘制矩形，建立 100 × 60 × 60 mm 实体");
    tool("rect");
    coord(-50, -30);
    coord(50, 30);
    dialog("extrudeDialog", 10, 60, [&] { button("sketchDone"); });
    check(parts->childCount() == 1, "missing test part");
    auto part = [&] { return find_root_item("Parts")->child(0); };
    auto prop = [&] { return params(part()); };
    auto view = [&] {
      auto camera = viewer_->renderer_->GetActiveCamera();
      camera->SetPosition(200, 145, 165);
      camera->SetFocalPoint(0, 0, 30);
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
    if (batchB == 1) {
      mark("形状 → 切削 → 拉伸，选取 YZ 端面和竖直参考边");
      button("cutExtrude");
      pick(50, 0, 30);
      pick(50, 30, 30);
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
      pick(50, 0, 30);
      check(features->childCount() == 1, "invalid face committed a feature");
      button("opBack");
      mark("选择贯穿，检查通孔与所属部件");
      choice("cutLimit", 2);
      button("cutOk");
      check(features->childCount() == 2 && parts->childCount() == 1 &&
                std::abs(volume() - (360000 - M_PI * 100 * 100)) < .01,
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
      const int prior = batchB == 1 ? 2 : 1;
      const double expected = batchB == 1 ? 360000 - M_PI * 100 * 100 : 360000;
      mark("工具 → 切分 → 体，使用点和法向定义平面");
      button("cellPartition");
      button("planeMethod");
      button("pointNormal");
      pick(0, 30, 60);
      pick(24, 30, 60);
      check(features->childCount() == prior, "premature partition");
      wait(600);
      if (batchB == 2) {
        mark("预览切面，取消后核对原实体，再重新创建");
        button("opCancel");
        check(parts->childCount() == 1 && features->childCount() == 1,
              "cancelled partition changed model");
        button("cellPartition");
        button("planeMethod");
        button("pointNormal");
        pick(0, 30, 60);
        pick(24, 30, 60);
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
      mark("重开工程，复核两组材料和截面引用");
      QString path =
          dir + (batchB == 1 ? "/cut.gmp.yaml" : "/regions.gmp.yaml");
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
    qInfo().noquote() << "part_ui_b_" + QString(batchB == 1 ? "cut" : "regions")
                      << "PASS" << "volume" << QString::number(volume(), 'f', 6)
                      << "groups" << groups();
    return;
  }
#endif
  if (!beam) {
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
    tool("rect");
    coord(-30, 40);
    coord(30, 50);
    coord(-30, -50);
    coord(30, -40);
    coord(-5, -45);
    coord(5, 45);
    check(active_sketch_doc_->entity_count() == 12, "rectangle input failed");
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
    check(variables->isVisible(), "Mesh must restore mesh arrays");
    module_tabs_->setCurrentIndex(1);
    wait(1100);
    check(!variables->isVisible() && viewer_->stage_data_visible(),
          "Part view restore failed");
  }
  qInfo("part_ui_a_%s PASS", beam ? "beam" : "sketch");
}
} // namespace gmp
