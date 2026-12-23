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
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <stdexcept>

namespace gmp {
void MainWindow::run_part_ui_contract(bool beam, const QString &dir) {
  auto check = [](bool ok, QString msg) {
    if (!ok)
      throw std::runtime_error(msg.toStdString());
  };
  action_new_->trigger();
  auto parts = find_root_item("Parts");
  auto features = find_root_item("Features");
  auto sketches = find_root_item("Sketches");
  const bool record = qEnvironmentVariableIsSet("GMP_PART_RECORD");
  QString clip = dir + (beam ? "/beam" : "/sketch");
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
    auto w = findChild<QAbstractButton *>(name);
    check(w && w->isVisible() && w->isEnabled(), "missing button " + name);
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
    viewer_->add_dimension_for_selection(int(SketchConstraintType::Distance), 80);
    check(active_sketch_doc_->constraints().size() == 6, "length not applied");
    auto dimensioned = active_sketch_doc_->to_yaml_string();
    viewer_->add_dimension_for_selection(int(SketchConstraintType::Distance), 70);
    check(dimensioned == active_sketch_doc_->to_yaml_string(),
          "a conflicting driving dimension changed the sketch");
    wait(900);
    action_undo_->trigger();
    check(active_sketch_doc_->constraints().size() == 5,
          "undo must remove the accepted dimension only");
    button("sketchDone");
    check(viewer_->sketch_selection().size() == 1 &&
              viewer_->sketch_selection().front() == active_sketch_doc_->entities().back().id,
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
