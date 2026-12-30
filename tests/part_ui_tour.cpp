#include "../src/SketchTangency.h"
#include "UiTourRecording.h"
#include "gmp/GmshPanel.h"
#include "gmp/MainWindow.h"
#include "gmp/McpBridgeServer.h"
#include <QProcess>
#include "gmp/ModelTreeAdapter.h"
#include "gmp/MooseInputGenerator.h"
#include "gmp/PropertyEditor.h"
#include "gmp/SketchDocument.h"
#include "gmp/VtkViewer.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QContextMenuEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QGroupBox>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <stdexcept>
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "../src/ScopedGmshFileModel.h"
#include "../src/SectionProfile.h"
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <QVTKOpenGLNativeWidget.h>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Shape.hxx>
#include <array>
#include <gmsh.h>
#include <map>
#include <set>
#include <vtkActor.h>
#include <vtkActorCollection.h>
#include <vtkCamera.h>
#include <vtkOrientationMarkerWidget.h>
#include <vtkCellData.h>
#include <vtkDataArray.h>
#include <vtkDataSetMapper.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkIdList.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkRendererCollection.h>
#include <vtkTetra.h>
#include <vtkUnstructuredGrid.h>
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
  const bool shellHistory = batchB == 40;
  const bool shellMerge = batchB == 41;
  const bool sides = batchB == 58;
  const bool arrows = batchB == 59;
  const bool shellNormal = batchB == 44 || sides;
  const bool missingWire = batchB == 56;
  const bool missingMixed = batchB == 57;
  const bool beamQuery = batchB == 54 || missingWire || arrows;
  const bool axisLabels = batchB == 55;
  const bool nodalShell = batchB == 73;
  const bool rotationField = batchB == 76;
  const bool plyField = batchB == 75 || rotationField;
  const bool byElement = batchB == 74 || plyField;
  const bool beforeShell = batchB == 72 || nodalShell || byElement;
  const bool pickPly = batchB == 79;
  const bool polarPly = batchB == 78 || pickPly;
  const bool plyCsys = batchB == 77 || polarPly;
  const bool laminate = batchB == 71 || beforeShell || plyCsys;
  const bool mixedProps = batchB == 70 || laminate;
  const bool narrowPick = batchB == 68, equalDepth = batchB == 69;
  const bool finePick = narrowPick || equalDepth;
  const bool layerPick = mixedProps || batchB == 66 || equalDepth,
             layerDrag = batchB == 67 || narrowPick;
  const bool mixedShell = batchB == 64, mixedMembrane = batchB == 65;
  const bool mixedGrid = mixedShell || mixedMembrane;
  const bool quadraticShell = batchB == 62 || mixedShell, membrane = batchB == 63 || mixedMembrane;
  const bool curvedOrphan = quadraticShell || membrane;
  const bool orphanAngle = batchB == 60 || quadraticShell, orphanSet = batchB == 61 || membrane;
  const bool properties = batchB == 82 || layerPick || layerDrag || batchB == 13 || shellNormal || beamQuery || orphanAngle || orphanSet;
  const bool conePoles = batchB == 52;
  const bool trimPoles = batchB == 53 || axisLabels;
  const bool shellDatum = batchB == 50;
  const bool pieceDatum = batchB == 51;
  const bool polarAxes = batchB == 49;
  const bool datumPick = batchB == 48;
  const bool solidAxes = batchB == 47;
  const bool shellCone = batchB == 46 || shellDatum || conePoles;
  const bool shellCurved = batchB == 45 || pieceDatum || trimPoles;
  const bool shellFrame = batchB == 43 || shellCurved;
  const bool shellSupport = batchB == 42 || shellFrame;
  const bool recut = batchB == 39 || missingMixed || shellHistory || shellMerge || shellSupport;
  // E07AY already covers preparation. Record E07AZ from its reopened project.
  bool record = !shellNormal && !beamQuery && !recut && qEnvironmentVariableIsSet("GMP_PART_RECORD");
  QString clip = dir + (batchB == 83 ? "/sector" : batchB == 84 ? "/position" : batchB == 80 ? "/assembly" : batchB == 81 ? "/guides" : batchB == 82 ? "/units" : plyField ? "/weight" : byElement ? "/gauge" : nodalShell ? "/taper" : beforeShell ? "/before" : laminate ? "/plies" : mixedProps ? "/assigned" : narrowPick ? "/near" : equalDepth ? "/depth" : layerPick ? "/pick" : layerDrag ? "/drag" : quadraticShell ? "/quadratic" : membrane ? "/membrane" : orphanAngle ? "/angle" : orphanSet ? "/elset" : sides ? "/shellsides" : arrows ? "/wirearrows" : missingWire ? "/missingwire" : missingMixed ? "/missingmixed" : beamQuery ? "/beamquery" : axisLabels ? "/axislabels" : conePoles ? "/conepoles" : trimPoles ? "/trimpoles" : shellDatum ? "/datumcone" : pieceDatum ? "/datumpieces" : polarAxes ? "/polar" : datumPick ? "/datumpick" : solidAxes ? "/solidaxes" : shellCone ? "/cone" : shellCurved ? "/curved" : shellNormal ? "/normal" : shellFrame ? "/frame" : shellSupport ? "/support" : shellMerge ? "/merge" : shellHistory ? "/history" : recut ? "/recut" : batchB == 38 ? "/sections" : batchB == 37 ? "/shellpieces" : batchB == 36 ? "/shellgroups" : batchB == 35 ? "/split" : batchB == 34 ? "/combined" : batchB == 33 ? "/turn" : batchB == 32   ? "/partitiontypes"
                        : batchB == 31 ? "/interiorcycle"
                        : batchB == 30 ? "/mixedsides"
                        : batchB == 29 ? "/mirrorsides"
                        : batchB == 28 ? "/surfacesides"
                        : batchB == 27 ? "/bulkconstraints"
                        : batchB == 26 ? "/foldtangent"
                        : batchB == 25 ? "/contactsurfaces"
                        : batchB == 24 ? "/inheritedsets"
                        : batchB == 23 ? "/nestedboundary"
                        : batchB == 22 ? "/mirroredset"
                        : batchB == 21 ? "/slidingtangent"
                        : batchB == 20 ? "/splinetangent"
                        : batchB == 19 ? "/auto-constraints"
                        : batchB == 18 ? "/inference"
                        : batchB == 16 ? "/cuts"
                        : batchB == 17 ? "/beams"
                        : batchB == 14 ? "/placement"
                        : batchB == 15 ? "/patterns"
                        : batchB == 12 ? "/regions"
                        : batchB == 13 ? "/properties"
                        : batchB == 10 ? "/beams"
                        : batchB == 11 ? "/methods"
                        : batchB == 8  ? "/cuts"
                        : batchB == 9  ? "/solids"
                        : batchB == 6  ? "/interactions"
                        : batchB == 7  ? "/reuse"
                        : batchB == 5  ? "/definitions"
                        : batchB == 3  ? "/instances"
                        : batchB == 4  ? "/rebuild"
                        : batchB == 1  ? "/cut"
                        : batchB == 2  ? "/regions"
                        : beam         ? "/beam"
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
                   Qt::MouseButton button, Qt::MouseButtons down,
                   Qt::KeyboardModifiers mods = Qt::NoModifier) {
    auto global = widget->mapToGlobal(pos);
    pointer = mapFromGlobal(global);
    QMouseEvent ev(type, pos, global, button, down, mods);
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
    if (qobject_cast<QCheckBox *>(w) || qobject_cast<QRadioButton *>(w))
      point.setX(9);
    click(w, point);
    wait();
  };
  auto tool = [&](QString key) { button("stageTool_sketch-" + key); };
  auto *surface = viewer_->findChild<QWidget *>("sketchSurface");
  check(surface, "no sketch viewport");
  auto coord = [&](double x, double y) {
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
    timer.start(record ? 1000 : (batchB >= 6 ? 420 : 180));
    invoke();
    check(seen && match, "dialog or initial value differs: " + name + " / " +
                             findChild<QLabel *>("sketchHint")->text());
    wait(720);
  };
  auto start = [&] {
    dialog("createPartDialog", 0, 0, [&] { openRow(key(parts)); });
    check(active_sketch_doc_ &&
              viewer_->sketch_document() == active_sketch_doc_,
          "not editing draft");
    if (batchB == 6 || batchB == 7 || batchB == 18 || batchB == 19 ||
        batchB == 20 || batchB == 21 || batchB == 26 || batchB == 27) {
      auto *done = findChild<QPushButton *>("sketchDone");
      check(!findChild<QPushButton *>("finishSketchEditButton") &&
                !findChild<QPushButton *>("gmpIcon_dim_distance") &&
                !findChild<QPushButton *>("sketchTool_5") &&
                done && done->isVisible() && module_work_window_ &&
                !module_work_window_->isVisible(),
            "viewport-only sketch controls");
      qInfo("R17 PASS viewport-only sketch controls");
    }
  };
  auto mark = [&](QString label) {
    if (batchB == 4 || batchB == 5)
      qInfo().noquote() << "R16" << label;
    if (batchB >= 6)
      qInfo().noquote() << (batchB >= 80 && batchB <= 84 ? "CLIENT" : rotationField                 ? "E07BZ"
                            : plyField                    ? "E07BY"
                            : byElement                   ? "E07BX"
                            : nodalShell                  ? "E07BW"
                            : beforeShell                 ? "E07BV"
                            : pickPly                     ? "E07CC"
                            : polarPly                    ? "E07CB"
                            : plyCsys                     ? "E07CA"
                            : laminate                    ? "E07BU"
                            : mixedProps                  ? "E07BT"
                            : finePick                    ? "E07BS"
                            : layerPick || layerDrag      ? "E07BR"
                            : mixedGrid                   ? "E07BQ"
                            : curvedOrphan                ? "E07BP"
                            : orphanAngle || orphanSet    ? "E07BO"
                            : sides || arrows             ? "E07BN"
                            : missingWire || missingMixed ? "E07BM"
                            : beamQuery || axisLabels     ? "E07BL"
                            : conePoles || trimPoles      ? "E07BK"
                            : shellDatum || pieceDatum    ? "E07BJ"
                            : polarAxes                   ? "E07BI"
                            : datumPick                   ? "E07BH"
                            : solidAxes                   ? "E07BG"
                            : shellCone || shellCurved    ? "E07BF"
                            : shellNormal                 ? "E07BE"
                            : shellFrame                  ? "E07BD"
                            : shellSupport                ? "E07BC"
                            : shellMerge                  ? "E07BB"
                            : shellHistory                ? "E07BA"
                            : recut                       ? "E07AZ"
                            : batchB == 38                ? "E07AY"
                            : batchB == 37                ? "E03O"
                            : batchB == 36                ? "E03N"
                            : batchB == 35                ? "E07AX"
                            : batchB == 34                ? "E07AW"
                            : batchB == 33                ? "E07AV"
                            : batchB == 32                ? "E04K"
                            : batchB == 31                ? "E03M"
                            : batchB == 30                ? "E03L"
                            : batchB == 29                ? "E03K"
                            : batchB == 28                ? "E03J"
                            : batchB == 27                ? "E02K"
                            : batchB == 26                ? "E02J"
                            : batchB == 25                ? "E03I"
                            : batchB == 24                ? "E03H"
                            : batchB == 23                ? "E03G"
                            : batchB == 22                ? "E03F"
                            : batchB == 21                ? "E02I"
                            : batchB == 20                ? "E02H"
                            : batchB == 19                ? "E02G"
                            : batchB == 18                ? "E02F"
                            : batchB >= 16                ? "R18B"
                            : batchB >= 14                ? "R20"
                            : batchB >= 12                ? "R19B"
                            : batchB >= 10                ? "R06"
                            : batchB >= 8                 ? "R05"
                                                          : "R17")
                        << label;
    if (!record)
      return;
    QFile file(clip + "/steps.txt");
    check(file.open(QIODevice::Append), "cannot save recording markers");
    QTextStream(&file) << clock.elapsed() << " " << label << "\n";
  };
  auto captureAxes = [&](const QString &name) {
    auto overlay = findChild<QWidget *>("partOperationOverlay");
    check(overlay && overlay->isVisible(), "missing axes layer");
    auto image = overlay->grab().toImage();
    check(!image.isNull() && image.save(dir + "/" + name + ".ppm", "PPM"),
          "cannot capture orientation labels");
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
    // Closing a tool window can leave it pending deferred deletion during
    // the tour. Check the same visible window that receives the click.
    QPointer<QAbstractButton> testButton;
    for (auto widget : findChildren<QAbstractButton *>("mcpTest"))
      if (widget->isVisible()) {
        testButton = widget;
        break;
      }
    button("mcpTest");
    QElapsedTimer deadline;
    deadline.start();
    while (testButton && !testButton->isEnabled() && deadline.elapsed() < 17000)
      wait(120);
    check(testButton && testButton->isVisible() && testButton->isEnabled(),
          "MCP window closed or timed out");
    auto report =
        testButton->window()->findChild<QLabel *>("caeMessage")->text();
    check(report.contains("MCP 只读自测通过") &&
              report.endsWith(QString("版本 %1").arg(revision)) &&
              !allow_model_writes_->isChecked() &&
              model_session_.revision() == revision,
          "MCP partition: " + report);
    qInfo().noquote() << report;
    wait(1450);
    button("caeClose");
  };
  if (batchB >= 8 && !properties)
    mark("创建实体部件，进入内嵌草图");
  if (batchB == 4)
    mark("创建工字梁，准备验证特征依赖与重建");
  if (!batchB)
    mark("创建部件，进入草图编辑器");
  part_tree_->verticalScrollBar()->setValue(0);
  wait(550);
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
  auto rpcFields = [&](QString kind, QString id) {
    auto state = native_model_rpc("cae_session_get", {});
    auto read = native_model_rpc("cae_model_read",
                                 {{"session_id", state["session_id"]},
                                  {"project_uuid", state["project_uuid"]},
                                  {"kind", kind}});
    for (auto item : read["objects"].toArray()) {
      auto row = item.toObject();
      if (row["object_id"] == id)
        return row["params"].toObject();
    }
    throw std::runtime_error(("MCP missing " + kind).toStdString());
  };
  auto visibleList = [&](QString name) -> QListWidget * {
    for (auto list : findChildren<QListWidget *>(name))
      if (list->isVisible())
        return list;
    throw std::runtime_error(("missing " + name).toStdString());
  };
  auto queryMissing = [&](int count, QString stage) {
    auto revision = model_session_.revision();
    auto before = console_->toPlainText().size();
    auto menu = findChild<QMenu *>("toolsMenu");
    auto action = findChild<QAction *>("propertyQueryAction");
    check(action && action->isVisible() && action->isEnabled(), "query unavailable");
    menu->popup(mapToGlobal(QPoint(185, 42)));
    menu->setActiveAction(action);
    wait(720);
    click(menu, menu->actionGeometry(action).center());
    wait(850);
    auto list = visibleList("propertyQueries");
    check(list && list->isVisible(), "missing query list");
    auto hits = list->findItems("缺失截面的区域", Qt::MatchExactly);
    check(hits.size() == 1, "missing query option");
    click(list->viewport(), list->visualItemRect(hits.first()).center());
    wait(1300);
    auto report = console_->toPlainText().mid(before);
    QLineEdit *name = nullptr;
    for (auto edit : findChildren<QLineEdit *>("missingSetName"))
      if (edit->isVisible())
        name = edit;
    check(report.contains(count ? QString("共 %1 个区域需要指派截面").arg(count)
                                : QString("所有区域均已指派截面")) &&
              revision == model_session_.revision(), "unexpected query " + report);
    check(count ? name && name->isVisible() && !name->isEnabled() && !name->text().isEmpty()
                : !name || !name->isVisible(), "save set controls");
    if (stage == "orphan")
      return report;
    auto layer = findChild<QWidget *>("partOperationOverlay");
    auto image = layer->grab().toImage().convertToFormat(QImage::Format_RGB32);
    int red = 0;
    for (int y = 0; y < image.height(); ++y) {
      const auto line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
      for (int x = 0; x < image.width(); ++x)
        red += line[x] == qRgb(237, 57, 28);
    }
    check(count ? red > 30 : !red, "missing red highlight " + stage + QString::number(red));
    qInfo().noquote() << "E07BM highlight" << stage << count << red;
    check(image.save(dir + "/" + stage + ".png"), "save missing highlight");
    if (!count)
      button("opCancel");
    return report;
  };
  auto chooseMissing = [&](QString label, int expected) {
    button("chooseSets");
    auto list = visibleList("regionSets");
    auto matches = list->findItems(label, Qt::MatchStartsWith);
    check(matches.size() == 1 &&
              matches.first()->data(Qt::UserRole).toStringList().size() == expected &&
              matches.first()->flags().testFlag(Qt::ItemIsEnabled), "invalid set " + label);
    list->scrollToItem(matches.first());
    click(list->viewport(), list->visualItemRect(matches.first()).center());
    wait(1200);
    button("chooseSetOk");
    wait(750);
  };
  auto mcpWrite = [&](QString fid, double depth, int expected) {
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
                       {"name", "Tour_Check"},
                       {"alias", "test"},
                       {"set", fields}};
    const auto materialsBefore = child_count("Materials");
    QStringList originalMaterials;
    for (int i = 0; i < materialsBefore; ++i)
      originalMaterials << key(find_root_item("Materials")->child(i));
    check(apply("off", rev, create)["code"] == "READ_ONLY", "MCP read only");
    allow_model_writes_->trigger();
    auto revoke = qScopeGuard([&] { allow_model_writes_->setChecked(false); });
    check(apply("dry", rev, create, true)["ok"].toBool() &&
              child_count("Materials") == materialsBefore,
          "MCP dry run");
    auto result = apply("once", rev, create);
    auto mid = result["aliases"].toObject()["test"].toString();
    check(!mid.isEmpty() && apply("once", rev, create)["replayed"].toBool() &&
              child_count("Materials") == materialsBefore + 1 &&
              apply("late", rev, create)["code"] == "REVISION_CONFLICT",
          "MCP idempotence");
    auto material = find_root_item("Materials")->child(materialsBefore);
    check(key(material) == mid && params(material) == fields.toVariantMap(),
          "MCP UI material");
    model_tree_->setCurrentItem(material);
    wait(1150);
    check(apply("remove", rev + 1, {{"op", "delete"}, {"object_id", mid}})["ok"]
                  .toBool() &&
              child_count("Materials") == materialsBefore,
          "MCP cleanup");
    for (int i = 0; i < materialsBefore; ++i)
      check(key(find_root_item("Materials")->child(i)) == originalMaterials[i],
            "MCP material identity");
    allow_model_writes_->setChecked(false);
    scope.insert("kind", "Features");
    const auto objects =
        native_model_rpc("cae_model_read", scope)["objects"].toArray();
    bool found = false;
    for (const auto &obj : objects) {
      auto row = obj.toObject();
      if (row["object_id"] == fid &&
          row["params"].toObject()["distance"].toVariant().toDouble() == depth)
        found = true;
    }
    check(found && objects.size() == expected, "MCP reread");
    qInfo("MCP PASS readonly dry_run create replay stale_revision remove "
          "reread");
  };
  if (batchB == 6 || batchB == 7 || batchB == 18 || batchB == 19 ||
      batchB == 20 || batchB == 21 || batchB == 26 || batchB == 27 || batchB == 81 || batchB == 83) {
    auto pressReturn = [&](QWidget *w) {
      QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
      QApplication::sendEvent(w, &enter);
      wait(580);
    };
    auto options = [&](QString id, auto prepare, auto invoke) {
      bool seen = false;
      QTimer timer;
      timer.setSingleShot(true);
      connect(&timer, &QTimer::timeout, this, [&] {
        auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!d)
          return;
        if (d->objectName() != id) {
          d->reject();
          return;
        }
        seen = prepare(d);
        if (!d->isVisible())
          return;
        wait(850);
        auto box = d->findChild<QDialogButtonBox *>();
        auto ok = box ? box->button(QDialogButtonBox::Ok) : nullptr;
        if (ok && seen)
          click(ok, ok->rect().center());
        else
          d->reject();
      });
      timer.start(record ? 850 : 140);
      invoke();
      check(seen, "unexpected dialog: " + id);
    };
    auto hoverAt = [&](double x, double y) {
      mouse(surface, pt(x, y), QEvent::MouseMove, Qt::NoButton, Qt::NoButton);
      wait(650);
    };
    auto drawAt = [&](double x, double y) {
      hoverAt(x, y);
      click(surface, pt(x, y));
      wait(500);
    };
    auto drag = [&](QPoint a, QPoint b) {
      mouse(surface, a, QEvent::MouseButtonPress, Qt::LeftButton,
            Qt::LeftButton);
      mouse(surface, b, QEvent::MouseMove, Qt::NoButton, Qt::LeftButton);
      wait(920);
      mouse(surface, b, QEvent::MouseButtonRelease, Qt::LeftButton,
            Qt::NoButton);
      wait(650);
    };
    auto choose = [&](QString key, int mode) {
      auto f = findChild<QComboBox *>(key);
      check(f && f->isVisible(), "missing " + key);
      f->setCurrentIndex(mode);
      wait(340);
    };
    auto undo = [&] {
      action_undo_->trigger();
      wait(500);
    };
    auto redo = [&] {
      action_redo_->trigger();
      wait(500);
    };
    auto data = [&] { return active_sketch_doc_->to_yaml_string(); };
    auto count = [&] { return active_sketch_doc_->entity_count(); };
    auto close = [&](double depth) {
      dialog("extrudeDialog", 10, depth, [&] { button("sketchDone"); });
      check(!active_sketch_doc_, "feature not committed");
    };
    auto refreshRoots = [&] {
      sketches = find_root_item("Sketches");
      parts = find_root_item("Parts");
      features = find_root_item("Features");
    };
    auto valueInput = [&] {
      auto field = findChild<QLineEdit *>("sketchDimensionValue");
      check(field && field->isVisible(),
            "missing dimension prompt " +
                findChild<QLabel *>("sketchHint")->text());
      return field;
    };
    if (batchB == 83) {
      start();
      auto doc = active_sketch_doc_;
      mark("01 · 绘制一条水平线和一条斜线，公共端点在原点");
      tool("line");
      coord(-60, 0);
      coord(0, 0);
      coord(45, 45);
      doneTool();
      doneTool();
      check(count() == 2, "angle sample");
      auto original = data();
      auto place = [&](bool reverse, bool outside, bool commit) {
        tool("select");
        drawAt(70, -40);
        button("sketchDimension");
        for (bool slant : {reverse, !reverse})
          drawAt(slant ? 25 : -35, slant ? 25 : 0);
        drawAt(-20, outside ? -38 : 38);
        auto field = valueInput();
        double expected = outside ? 225 : 135;
        check(std::abs(field->text().toDouble() - expected) < .001,
              "sector " + field->text());
        wait(1500);
        if (commit) {
          pressReturn(field);
          check(!field->isVisible() && doc->constraints().back().type == SketchConstraintType::Angle &&
                    std::abs(doc->constraints().back().value - expected * M_PI / 180) < 1.e-7,
                "angle commit");
          const auto end = doc->entities().back().p2;
          check(std::hypot(end.x - 45, end.y - 45) < 1.e-5, "unexpected line flip");
        } else {
          if (!reverse && !outside) {
            button("sketchAlternate");
            check(std::abs(field->text().toDouble() - 225) < .001, "reverse sweep");
            wait(680);
          }
          QKeyEvent cancel(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
          QApplication::sendEvent(field, &cancel);
          check(data() == original, "cancel leaked");
        }
      };
      mark("01 · 先选水平线，内侧放置，读数 135°");
      place(false, false, false);
      mark("01 · 交换选线顺序，内侧仍为 135°");
      place(true, false, false);
      mark("01 · 鼠标移到外侧，读数 225°");
      place(false, true, false);
      mark("01 · 反选后确认外角，撤销并重做");
      place(true, true, true);
      auto saved = data();
      undo();
      check(data() == original, "angle undo");
      redo();
      check(data() == saved, "angle redo");
      mark("01 · 保存草图并通过 MCP 核对角度约束");
      tool("save");
      auto name = findChild<QLineEdit *>("sketchSaveName");
      check(name && name->isVisible(), "missing sketch name");
      name->setText("Corner");
      wait(850);
      pressReturn(name);
      button("sketchCancel");
      refreshRoots();
      SketchDocument copy;
      check(sketches->childCount() == 1 &&
            copy.from_yaml_string(rpcFields("Sketches", key(sketches->child(0)))["data"].toString()) &&
            copy.to_yaml_string() == saved, "MCP angle round trip");
      qInfo("C1230 PASS 01 both orders 135/225 cancel commit undo redo MCP round trip");
      mcpCheck();
      qInfo("part_ui_1230_angle PASS");
      return;
    }
    if (batchB == 81) {
      start();
      auto doc = active_sketch_doc_;
      mark("01 · 定义构造线，点击两点范围以外的延长线");
      tool("axis");
      coord(-10, 72);
      coord(10, 72);
      drawAt(80, 72);
      check(count()==1 && viewer_->sketch_selection().size()==1 &&
            doc->hit_test({-1000,72}, .01)>0 && doc->closed_loops().empty(),
            "extended guide hit");
      drawAt(88, 47);
      mark("02 · 绘制四条斜线，框选左侧两条");
      tool("line");
      for (double x : {-72.,-32.,20.,60.}) {
        coord(x, -5);
        coord(x+8, 43);
        doneTool();
      }
      doneTool();
      tool("select");
      drag(pt(-82, 50), pt(-12,-12));
      check(viewer_->sketch_selection().size()==2, "preselection");
      auto vertical = [&] {
        button("addConstraint");
        choose("constraintType", 1);
        button("applyConstraint");
        wait(800);
      };
      mark("02 · 预选后一次应用垂直约束，核对两条线");
      vertical();
      check(doc->constraints().size()==2, "preselected constraints");
      doneTool();
      mark("02 · 先选择垂直约束，连续点选右侧两条线");
      vertical();
      drawAt(24,19);
      drawAt(64,19);
      check(doc->constraints().size()==4, "continuous constraints");
      for (auto &edge : doc->entities())
        if (!edge.is_construction())
          check(std::abs(edge.p1.x-edge.p2.x)<1e-6, "not vertical");
      auto stable = data();
      drawAt(64,19);
      check(stable==data(), "duplicate constraint");
      QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
      QApplication::sendEvent(surface,&escape);
      mark("03 · 打开圆弧菜单，选圆上三点，依次输入两个端点");
      auto arc = findChild<QToolButton *>("stageTool_sketch-arc");
      auto menu = arc->menu();
      auto command = menu->findChild<QAction *>("sketchArcThreePoints");
      check(command, "missing 3-point arc");
      menu->popup(arc->mapToGlobal(QPoint(arc->width(),0)));
      wait(950);
      click(menu,menu->actionGeometry(command).center());
      wait(450);
      coord(-75,-60);
      coord(-15,-60);
      coord(-45,-60);
      check(count()==5 && viewer_->sketch_stage_==2, "collinear arc");
      mark("03 · 共线点不成弧，重新指定上侧弧点，再画下侧大弧");
      hoverAt(-45,-30);
      coord(-45,-30);
      check(count()==6 && doc->hit_test({-45,-30},.001)>0 &&
            doc->hit_test({-45,-90},.001)<0, "upper arc");
      coord(15,-40);
      coord(65,-40);
      hoverAt(40,-100);
      coord(40,-100);
      check(count()==7 && doc->hit_test({40,-100},.001)>0, "major arc");
      auto complete = data();
      undo();
      check(count()==6, "arc undo");
      redo();
      check(data()==complete, "arc redo");
      mark("03 · 保存独立草图，从模型接口核对七个图元和四条约束");
      tool("save");
      auto name = findChild<QLineEdit *>("sketchSaveName");
      check(name && name->isVisible(), "missing sketch name");
      name->setText("GuideArc");
      wait(850);
      pressReturn(name);
      button("sketchCancel");
      refreshRoots();
      check(sketches->childCount() == 1, "standalone sketch");
      SketchDocument copy;
      check(copy.from_yaml_string(rpcFields("Sketches", key(sketches->child(0)))["data"].toString()) &&
                copy.to_yaml_string() == complete && copy.entity_count()==7 &&
                copy.constraints().size()==4, "MCP sketch round trip");
      qInfo("CLIENT PASS 01 02 03 guide preselection repeat arcs undo redo MCP 7 entities 4 constraints");
      mcpCheck();
      qInfo("part_ui_client_sketch PASS");
      return;
    }
    if (batchB == 27) {
      using C = SketchConstraintType;
      start();
      mark("载入测试草图，共 12 列 10 行。每组有一条线段和一个相切圆");
      constexpr int cells = 120;
      for (int i = 0; i < cells; ++i) {
        double x = (i % 12 - 5.5) * 14, y = (i / 12 - 4.5) * 13;
        SketchEntity line, circle;
        line.type = SketchEntityType::Line;
        line.p1 = {x - 5, y - 3};
        line.p2 = {x + 5, y - 3};
        circle.type = SketchEntityType::Circle;
        circle.center = {x, y};
        circle.radius = 3;
        active_sketch_doc_->add_entity(line);
        active_sketch_doc_->add_entity(circle);
      }
      viewer_->refresh_sketch();
      emit viewer_->sketch_modified();
      wait(1080);
      const auto before = data();
      auto hint = [&] { return findChild<QLabel *>("sketchHint")->text(); };
      auto selectAll = [&] {
        tool("auto");
        drag(pt(-92, 76), pt(92, -76));
        check(viewer_->sketch_selection().size() == 2 * cells,
              "whole grid " +
                  QString::number(viewer_->sketch_selection().size()));
      };
      auto apply = [&](const char *stage) {
        auto done = findChild<QPushButton *>("sketchDone");
        check(done && done->isVisible(), "Done");
        QElapsedTimer timer;
        timer.start();
        click(done, done->rect().center());
        qInfo("E02K %s 240 entities %.3f ms", stage,
              timer.nsecsElapsed() / 1.e6);
        wait(1250);
      };
      auto verify = [&](const SketchDocument &doc) {
        QMap<C, int> counts;
        for (const auto &c : doc.constraints()) {
          ++counts[c.type];
          if (c.type == C::TangentLineCircle) {
            auto a = doc.entity(c.entity1), b = doc.entity(c.entity2);
            check(
                a && b &&
                    std::abs(SketchDocument::distance_to_entity(*a, b->center) -
                             b->radius) < 1.e-7,
                "tangent residual");
          }
        }
        check(doc.entity_count() == 2 * cells &&
                  doc.constraints().size() == 3 * cells - 2 &&
                  counts[C::Parallel] == cells - 1 &&
                  counts[C::EqualRadius] == cells - 1 &&
                  counts[C::TangentLineCircle] == cells,
              "bulk constraint counts " +
                  QString::number(doc.constraints().size()) + " " + hint());
      };
      mark("自动约束 → 框选 240 个图元，按 Esc 取消，确认图元及约束保持原样");
      selectAll();
      QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
      QApplication::sendEvent(surface, &escape);
      wait(560);
      check(data() == before && viewer_->sketch_selection().empty(),
            "cancel selection");
      mark("重新框选，在提示区按完成。检查 119 条平行、119 条等半径与 120 "
           "条相切");
      selectAll();
      apply("apply");
      verify(*active_sketch_doc_);
      const auto after = data();
      mark("关闭约束符号，查看线段与圆的相切位置。隐藏符号不改变约束");
      button("sketchSymbols");
      check(!findChild<QCheckBox *>("sketchSymbols")->isChecked() &&
                data() == after,
            "symbols");
      wait(800);
      mark("重复全选并完成。确认没有新增或重复的约束");
      selectAll();
      apply("repeat");
      check(data() == after && hint().contains("没有"),
            "idempotence " + hint());
      mark("一次撤销全部 358 条约束，重做后恢复。重新显示约束符号");
      undo();
      check(data() == before, "undo bulk");
      wait(710);
      redo();
      check(data() == after, "redo bulk");
      button("sketchSymbols");
      verify(*active_sketch_doc_);
      wait(870);
      mark("另存为 Grid-120，关闭后从树中重开。核对图元、约束和相切误差");
      tool("save");
      auto name = findChild<QLineEdit *>("sketchSaveName");
      check(name && name->isVisible(), "save name");
      name->setText("Grid-120");
      wait(630);
      pressReturn(name);
      button("sketchCancel");
      refreshRoots();
      check(sketches->childCount() == 1, "saved");
      auto id = key(sketches->child(0));
      part_tree_->expandAll();
      wait();
      openRow(id);
      wait(900);
      check(active_sketch_doc_, "reopen grid");
      verify(*active_sketch_doc_);
      check(data() == after, "reopen data");
      button("sketchCancel");
      SketchDocument copy;
      check(
          copy.from_yaml_string(rpcFields("Sketches", id)["data"].toString()) &&
              copy.to_yaml_string() == after,
          "MCP bulk read");
      verify(copy);
      qInfo("E02K PASS 240 entities, 358 constraints, cancel, repeat, symbols, "
            "undo, redo, reopen and MCP data");
      mcpCheck();
      qInfo("part_ui_e02_bulk_constraints PASS");
      return;
    }
    if (batchB == 26) {
      using C = SketchConstraintType;
      auto hint = [&] { return findChild<QLabel *>("sketchHint")->text(); };
      auto begin = [&](int index = 8) {
        button("addConstraint");
        choose("constraintType", index);
        button("applyConstraint");
      };
      auto pick = [&](int x, int y,
                      Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        auto pos = pt(x, y);
        pointer = mapFromGlobal(surface->mapToGlobal(pos));
        for (auto kind :
             {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
          QMouseEvent ev(kind, pos, surface->mapToGlobal(pos), Qt::LeftButton,
                         kind == QEvent::MouseButtonPress ? Qt::LeftButton
                                                          : Qt::NoButton,
                         modifiers);
          QApplication::sendEvent(surface, &ev);
        }
        wait(970);
      };
      auto verify = [&](const SketchDocument &doc, int sign) {
        auto cs = doc.constraints();
        check(cs.size() == 6 && cs.back().type == C::TangentSpline,
              "tangent count " + QString::number(cs.size()) + " " + hint());
        auto c = cs.back();
        auto curve = doc.entity(c.entity1), line = doc.entity(c.entity2);
        double t = c.spline_t1;
        check(curve && line && curve->poles.size() == 13 &&
                  (sign > 0 ? (t > 3 && t < 4) : (t > 0 && t < 1)) &&
                  tangency::matchesSpline(*curve, *line, c, 1.e-6, 1.e-7),
              "wrong branch " + QString::number(t) + " " + hint());
        auto contact = spline::at(*curve, t);
        auto dir =
            spline::at(*curve, t + 1.e-6) - spline::at(*curve, t - 1.e-6);
        auto edge = spline::point(line->p2) - spline::point(line->p1);
        double sine =
            std::abs(edge.x() * dir.y() - edge.y() * dir.x()) /
            (std::hypot(dir.x(), dir.y()) * std::hypot(edge.x(), edge.y()));
        check(sine < 1.e-6 && sign * contact.x() > 30,
              "finite difference or side");
        qInfo("E02J contact t=%.10f x=%.8f y=%.8f sine=%.3g", t, contact.x(),
              contact.y(), sine);
        return c;
      };
      mark("新建草图。依次输入五个通过点，绘制左右对称的回折样条");
      start();
      tool("spline");
      coord(-76, 0);
      coord(-38, 32);
      coord(0, -12);
      coord(38, 32);
      coord(76, 0);
      doneTool();
      doneTool();
      mark("固定五个通过点，在两个波峰上方绘制等距的水平线段");
      begin(6);
      drag(pt(-95, 82), pt(95, -56));
      check(active_sketch_doc_->constraints().size() == 5,
            "five anchors " + hint());
      tool("line");
      coord(-85, 46);
      coord(85, 46);
      doneTool();
      doneTool();
      auto initial = data();
      mark("添加约束 → 相切。先点右峰，按 Esc 取消，检查未添加约束");
      begin();
      pick(38, 32);
      check(viewer_->sketch_selection().size() == 1 &&
                hint().contains("第二个"),
            "first pick " + hint());
      QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
      QApplication::sendEvent(surface, &escape);
      wait(710);
      check(data() == initial && viewer_->sketch_selection().empty(),
            "cancel changed sketch");
      mark("重新应用相切，依次点左峰和线段。切点应落在左侧，检查相切标记");
      begin();
      pick(-38, 32);
      pick(0, 46);
      auto left = verify(*active_sketch_doc_, -1);
      wait(950);
      mark("撤销。先选线段，再点右峰。等距时按样条点选位置选择右侧");
      undo();
      check(data() == initial, "left undo");
      begin();
      pick(0, 46);
      pick(38, 32);
      auto right = verify(*active_sketch_doc_, 1);
      check(left.entity1 == right.entity1 && left.entity2 == right.entity2,
            "stable curve and line IDs");
      auto saved = data();
      wait(850);
      mark("撤销再重做，核对右侧切点。再次撤销后框选，检查无点选偏好时的顺序");
      undo();
      redo();
      check(data() == saved, "right redo");
      verify(*active_sketch_doc_, 1);
      undo();
      begin();
      drag(pt(-95, 82), pt(95, -56));
      verify(*active_sketch_doc_, -1);
      mark("撤销。单击右峰，按 Shift 加选线段。中键确认前草图应保持原样");
      undo();
      begin();
      pick(38, 32);
      pick(0, 46, Qt::ShiftModifier);
      check(data() == initial && viewer_->sketch_selection().size() == 2,
            "shift selection");
      doneTool();
      auto final = verify(*active_sketch_doc_, 1);
      check(std::abs(final.spline_t1 - right.spline_t1) < 1.e-8,
            "shift branch differs");
      mark("另存为 Fold-G1，关闭并从模型树重开。核对切点在右侧且图元编号未变");
      tool("save");
      auto name = findChild<QLineEdit *>("sketchSaveName");
      check(name && name->isVisible(), "name");
      name->setText("Fold-G1");
      wait(640);
      pressReturn(name);
      button("sketchCancel");
      refreshRoots();
      check(sketches->childCount() == 1, "one saved fold");
      auto id = key(sketches->child(0));
      part_tree_->expandAll();
      wait();
      openRow(id);
      wait(1150);
      check(active_sketch_doc_, "reopen");
      auto loaded = verify(*active_sketch_doc_, 1);
      check(loaded.entity1 == right.entity1 &&
                loaded.entity2 == right.entity2 &&
                std::abs(loaded.spline_t1 - right.spline_t1) < 1.e-9,
            "loaded branch");
      button("sketchCancel");
      SketchDocument copy;
      check(copy.from_yaml_string(rpcFields("Sketches", id)["data"].toString()),
            "MCP data");
      auto rpc = verify(copy, 1);
      check(rpc.entity1 == right.entity1 && rpc.entity2 == right.entity2 &&
                std::abs(rpc.spline_t1 - right.spline_t1) < 1.e-9,
            "MCP branch");
      qInfo("E02J PASS left, reversed right, Escape, Shift, box, undo redo, "
            "finite difference, reload and MCP parameters");
      mcpCheck();
      qInfo("part_ui_e02_fold_tangent PASS");
      return;
    }
    if (batchB == 21) {
      using E = SketchEntityType;
      auto drawSpline = [&] {
        tool("spline");
        coord(-70, -12);
        coord(-15, 23);
        coord(56, 15);
        doneTool();
        doneTool();
      };
      auto drawLine = [&] {
        tool("line");
        coord(-72, 30);
        coord(69, 30);
        doneTool();
        doneTool();
      };
      auto apply = [&](int index = 8) {
        button("addConstraint");
        choose("constraintType", index);
        button("applyConstraint");
        drag(pt(-95, 88), pt(95, -80));
        wait(880);
      };
      auto hint = [&] { return findChild<QLabel *>("sketchHint")->text(); };
      auto verify = [&](const SketchDocument &doc, E type) {
        auto cs = doc.constraints();
        if (type == E::Line) {
          check(cs.size() == 4 && cs[0].type == SketchConstraintType::Fixed &&
                    cs[1].type == SketchConstraintType::Fixed &&
                    cs[2].type == SketchConstraintType::Fixed,
                "anchors preserved " + hint());
          cs.erase(cs.begin(), cs.begin() + 3);
        }
        check(cs.size() == 1,
              "sliding count " + QString::number(cs.size()) + " " + hint());
        auto c = cs.at(0);
        auto a = doc.entity(c.entity1), b = doc.entity(c.entity2);
        check(a && b && c.type == SketchConstraintType::TangentSpline &&
                  a->poles.size() == 7 && b->type == type && c.spline_t1 > 0 &&
                  c.spline_t1 < 2 &&
                  (type != E::Spline || (c.spline_t2 > 0 && c.spline_t2 < 2)) &&
                  tangency::matchesSpline(*a, *b, c, 1.e-6, 1.e-7),
              "interior " + QString::number(c.spline_t1) + " " +
                  QString::number(c.spline_t2) + " " + hint());
        // Independent central difference against the actual rendered curve.
        auto diff = [](const SketchEntity &e, double t) {
          return (spline::at(e, t + 1.e-6) - spline::at(e, t - 1.e-6)) / 2.e-6;
        };
        auto p = spline::at(*a, c.spline_t1), d = diff(*a, c.spline_t1);
        QPointF v;
        if (type == E::Line)
          v = spline::point(b->p2) - spline::point(b->p1);
        else if (type == E::Spline)
          v = diff(*b, c.spline_t2);
        else
          v = QPointF(b->center.y - p.y(), p.x() - b->center.x);
        check(std::abs(d.x() * v.y() - d.y() * v.x()) <
                  1.e-6 * std::hypot(d.x(), d.y()) * std::hypot(v.x(), v.y()),
              "central difference");
        qInfo("sliding parameters %.10f %.10f, contact %.8f %.8f", c.spline_t1,
              c.spline_t2, p.x(), p.y());
        return c;
      };
      mark("绘制样条，固定三个通过点。在弧顶上方画线段，保留间隙");
      start();
      drawSpline();
      apply(6);
      check(active_sketch_doc_->constraints().size() == 3,
            "pin spline " + hint());
      drawLine();
      const auto source = data();
      mark("添加相切并框选，复核切点落在第二、第三个通过点之间");
      apply();
      auto c = verify(*active_sketch_doc_, E::Line);
      check(c.spline_t1 > 1.01 && c.spline_t1 < 1.99,
            "interior of second span");
      auto overlay = surface->findChild<QWidget *>("sketchOverlay");
      check(overlay && overlay->isVisible(), "sketch constraint overlay");
      auto view = overlay->grab().toImage();
      const double scale = view.devicePixelRatio();
      for (auto anchor : {pt(-70, -12), pt(-15, 23), pt(56, 15)}) {
        int matches = 0;
        for (int i = 4; i <= 19; ++i)
          for (int j = 3; j <= 16; ++j)
            if (view.pixelColor(qRound((anchor.x() + i) * scale),
                                qRound((anchor.y() - j) * scale)) ==
                QColor("#99edcb"))
              ++matches;
        check(matches > 45, "missing fixed badge at " +
                                QString::number(anchor.x()) + " count " +
                                QString::number(matches));
      }
      qInfo("E02I PASS three fixed badges adjacent to their individual "
            "interpolation points");
      auto first = data();
      undo();
      check(data() == source, "contact undo");
      redo();
      check(data() == first, "contact redo");
      mark("拖动线段右端，切点沿样条滑动。撤销和重做同时复原切点位置");
      button("stageTool_pan");
      auto endPoint = active_sketch_doc_->entity(c.entity2)->p2;
      drag(pt(endPoint.x, endPoint.y), pt(69, 41));
      auto moved = verify(*active_sketch_doc_, E::Line);
      auto dragged = active_sketch_doc_->entity(moved.entity2)->p2;
      qInfo("dragged endpoint %.9f %.9f", dragged.x, dragged.y);
      check(dragged.y > 38 && moved.entity1 == c.entity1 &&
                moved.entity2 == c.entity2 &&
                std::abs(c.spline_t1 - moved.spline_t1) > 1.e-4,
            "parameter must move " + hint());
      auto final = data();
      undo();
      check(data() == first, "drag undo");
      redo();
      check(data() == final, "drag redo");
      mark("保存为 Sliding-G1，保留通过点数量、图元编号与曲线参数");
      tool("save");
      auto name = findChild<QLineEdit *>("sketchSaveName");
      check(name && name->isVisible(), "save sketch");
      name->setText("Sliding-G1");
      wait(580);
      pressReturn(name);
      button("sketchCancel");
      refreshRoots();
      check(sketches->childCount() == 1, "one saved spline");
      auto id = key(sketches->child(0));
      mark("先画圆，再画样条。选择最近位置相切，检查切线与半径垂直");
      start();
      tool("circle");
      coord(4, 50);
      coord(24, 50);
      doneTool();
      drawSpline();
      apply();
      verify(*active_sketch_doc_, E::Circle);
      wait(920);
      button("sketchCancel");
      mark("把圆换成下半圆弧，检查切点在实际弧段内");
      start();
      drawSpline();
      tool("arc");
      coord(4, 50);
      coord(-16, 50);
      coord(24, 50);
      doneTool();
      apply();
      verify(*active_sketch_doc_, E::Arc);
      wait(920);
      button("sketchCancel");
      mark("绘制相向弯曲的两条样条，检查内部切点重合、两侧切向平行");
      start();
      drawSpline();
      tool("spline");
      coord(-65, 65);
      coord(15, 32);
      coord(68, 54);
      doneTool();
      doneTool();
      apply();
      verify(*active_sketch_doc_, E::Spline);
      wait(920);
      button("sketchCancel");
      mark("固定样条与上方的线段，再尝试相切，冲突时保留所有坐标和固定关系");
      start();
      drawSpline();
      drawLine();
      apply(6);
      check(active_sketch_doc_->constraints().size() == 5,
            "fixed anchors " + hint());
      auto locked = data();
      apply();
      check(data() == locked && hint().contains("未应用"),
            "fixed rollback " + hint());
      wait(920);
      button("sketchCancel");
      mark("重开 Sliding-G1，通过模型树和 MCP 复核拖动后的切点");
      part_tree_->expandAll();
      wait();
      openRow(id);
      wait(980);
      check(active_sketch_doc_, "reopen sketch");
      check(std::abs(verify(*active_sketch_doc_, E::Line).spline_t1 -
                     moved.spline_t1) < 1.e-9,
            "reopen parameter");
      button("sketchCancel");
      SketchDocument saved;
      check(
          saved.from_yaml_string(rpcFields("Sketches", id)["data"].toString()),
          "MCP spline");
      auto copy = verify(saved, E::Line);
      check(copy.entity1 == moved.entity1 && copy.entity2 == moved.entity2 &&
                std::abs(copy.spline_t1 - moved.spline_t1) < 1.e-9,
            "MCP contact");
      qInfo(
          "E02I PASS line circle arc and spline interiors, finite difference, "
          "sliding, stable IDs, undo redo, fixed rollback, reload and MCP");
      mcpCheck();
      qInfo("part_ui_e02_sliding_tangent PASS");
      return;
    }
    if (batchB == 20) {
      using R = SketchPointRole;
      using E = SketchEntityType;
      auto drawSpline = [&] {
        tool("spline");
        coord(-70, 40);
        coord(-40, 15);
        coord(-10, 10);
        doneTool();
        doneTool();
      };
      auto constrain = [&] {
        button("addConstraint");
        choose("constraintType", 8);
        button("applyConstraint");
        drag(pt(-95, 80), pt(95, -80));
        wait(830);
      };
      auto hint = [&] { return findChild<QLabel *>("sketchHint")->text(); };
      auto verify = [&](const SketchDocument &doc, E type) {
        auto cs = doc.constraints();
        check(cs.size() == 1, "spline contact count " +
                                  QString::number(cs.size()) + " " + hint());
        auto c = cs.at(0);
        auto a = doc.entity(c.entity1), b = doc.entity(c.entity2);
        check(a && b && c.type == SketchConstraintType::TangentSpline &&
                  c.role1 == R::End && b->type == type &&
                  c.role2 == (type == E::Spline ? R::Start : R::None) &&
                  tangency::matchesSpline(*a, *b, c, 1.e-6, 1.e-7),
              "endpoint and derivative " + hint());
      };
      mark("输入三个通过点绘制样条，再在末端下方画一条线段");
      start();
      drawSpline();
      tool("line");
      coord(-28, 5);
      coord(65, 5);
      doneTool();
      doneTool();
      auto before = data();
      auto length = [&] {
        auto v = active_sketch_doc_->entities().at(0).poles;
        return std::hypot(v[6].x - v[5].x, v[6].y - v[5].y);
      };
      auto prior = length();
      mark("选择相切的最近位置，框选样条和线段，检查末端与线段的接触和方向");
      constrain();
      verify(*active_sketch_doc_, E::Line);
      check(std::abs(length() - prior) < 1.e-6, "handle length changed");
      auto after = data();
      mark("撤销恢复间隙，重做恢复切向。再次添加同一约束应被拒绝");
      undo();
      check(data() == before, "spline tangent undo");
      redo();
      check(data() == after, "spline tangent redo");
      constrain();
      check(data() == after && hint().contains("重复"), "duplicate " + hint());
      mark("保存为 Spline-G1，退出草图");
      tool("save");
      auto name = findChild<QLineEdit *>("sketchSaveName");
      check(name && name->isVisible(), "save sketch");
      name->setText("Spline-G1");
      wait(580);
      pressReturn(name);
      button("sketchCancel");
      refreshRoots();
      check(sketches->childCount() == 1, "one saved sketch");
      auto id = key(sketches->child(0));
      mark("先画圆再画样条，选择两个图元，让末端切线与切点半径垂直");
      start();
      tool("circle");
      coord(-10, -14);
      coord(10, -14);
      doneTool();
      drawSpline();
      constrain();
      verify(*active_sketch_doc_, E::Circle);
      wait(970);
      button("sketchCancel");
      mark("换成上半圆弧，复核相切点确实落在两端之间");
      start();
      drawSpline();
      tool("arc");
      coord(-10, -14);
      coord(10, -14);
      coord(-30, -14);
      doneTool();
      constrain();
      verify(*active_sketch_doc_, E::Arc);
      wait(970);
      button("sketchCancel");
      mark("绘制两条样条，就近连接末端和起点并对齐两侧切向");
      start();
      drawSpline();
      tool("spline");
      coord(-5, 9);
      coord(30, 15);
      coord(68, 38);
      doneTool();
      doneTool();
      constrain();
      verify(*active_sketch_doc_, E::Spline);
      wait(980);
      button("sketchCancel");
      mark("故意选择一条短线。切点落在延长线上时保持原草图");
      start();
      drawSpline();
      tool("line");
      coord(30, 10);
      coord(70, 10);
      doneTool();
      doneTool();
      auto invalid = data();
      constrain();
      check(data() == invalid && hint().contains("超出"),
            "outside segment " + hint());
      wait(940);
      button("sketchCancel");
      mark("从模型树重开 Spline-G1，对照相切符号和 MCP "
           "返回的端点、控制柄及约束");
      part_tree_->expandAll();
      wait();
      openRow(id);
      wait(980);
      check(active_sketch_doc_, "reopen spline sketch");
      verify(*active_sketch_doc_, E::Line);
      button("sketchCancel");
      SketchDocument saved;
      check(
          saved.from_yaml_string(rpcFields("Sketches", id)["data"].toString()),
          "MCP spline");
      verify(saved, E::Line);
      qInfo("E02H PASS endpoint tangency line, circle, arc, spline, handle "
            "length, duplicate, undo redo, finite segment rollback, reopen and "
            "MCP");
      mcpCheck();
      qInfo("part_ui_e02_spline_tangent PASS");
      return;
    }
    if (batchB == 19) {
      using C = SketchConstraintType;
      auto configure = [&](bool tangent, double angle, bool defaults = false) {
        options(
            "sketchOptionsDialog",
            [&](QDialog *d) {
              auto tabs = d->findChild<QTabWidget *>("sketchOptionTabs");
              if (!tabs)
                return false;
              auto bar = tabs->tabBar();
              click(bar, bar->tabRect(2).center());
              wait(490);
              auto angleBox = d->findChild<QDoubleSpinBox *>("autoAngular");
              auto on = d->findChild<QCheckBox *>("autoTangent");
              if (!on || !on->isVisible() || !angleBox)
                return false;
              if (defaults) {
                if (angleBox->value() != .01 ||
                    d->findChild<QDoubleSpinBox *>("autoLinear")->value() !=
                        1.e-6)
                  return false;
                for (auto id :
                     {"autoParallel", "autoPerpendicular", "autoCoincident",
                      "autoConcentric", "autoTangent", "autoEqualRadius"})
                  if (!d->findChild<QCheckBox *>(id)->isChecked())
                    return false;
              }
              if (on->isChecked() != tangent)
                click(on, {10, on->height() / 2});
              angleBox->setValue(angle);
              return true;
            },
            [&] { button("sketchOptions"); });
      };
      auto selectAll = [&](int n) {
        tool("auto");
        drag(pt(-85, 70), pt(85, -60));
        check(viewer_->sketch_selection().size() == n && active_sketch_doc_,
              "selected entities " +
                  QString::number(viewer_->sketch_selection().size()));
      };
      auto tally = [&](C type) {
        int n = 0;
        for (const auto &c : active_sketch_doc_->constraints())
          n += c.type == type;
        return n;
      };
      auto hint = [&] { return findChild<QLabel *>("sketchHint")->text(); };
      start();
      mark("画一条线、两只等半径圆和一个同心圆。先关闭相切筛选");
      tool("line");
      coord(-60, 0);
      coord(70, 0);
      doneTool();
      tool("circle");
      coord(0, 20);
      coord(20, 20);
      coord(0, 20);
      coord(10, 20);
      coord(50, 20);
      coord(70, 20);
      configure(false, .01, true);
      auto source = data();
      mark("自动约束 → 框选后取消。返回当前草图，四个图元都不变");
      selectAll(4);
      button("sketchCancel");
      check(active_sketch_doc_ && data() == source, "cancel auto");
      mark("再次框选，按完成。只加一条同心和一条等半径关系");
      selectAll(4);
      button("sketchDone");
      check(active_sketch_doc_ && tally(C::Coincident) == 1 &&
                tally(C::EqualRadius) == 1 &&
                active_sketch_doc_->constraints().size() == 2,
            "first auto " + hint());
      auto two = data();
      wait(1040);
      mark("一次撤销移除整批，再重做。启用相切筛选，按中键完成");
      undo();
      check(data() == source, "batch undo");
      redo();
      check(data() == two, "batch redo");
      configure(true, .01);
      selectAll(4);
      doneTool();
      check(active_sketch_doc_ && tally(C::TangentLineCircle) == 2 &&
                active_sketch_doc_->constraints().size() == 4,
            "tangent auto " + hint());
      auto four = data();
      wait(1020);
      mark("重复选择全部图元，不能添加重复关系。查看四条约束");
      selectAll(4);
      button("sketchDone");
      check(data() == four && hint().contains("没有"), "idempotent " + hint());
      button("addConstraint");
      auto tree = findChild<QTreeWidget *>("sketchConstraintTree");
      check(tree && tree->topLevelItemCount() == 4, "batch tree");
      wait(1180);
      tree->window()->close();
      tool("save");
      auto name = findChild<QLineEdit *>("sketchSaveName");
      name->setText("Auto-01");
      wait(570);
      pressReturn(name);
      button("sketchCancel");
      refreshRoots();
      check(sketches->childCount() == 1, "independent auto sketch");
      auto id = key(sketches->child(0));
      mark("两条线夹角约 0.41°，默认容差 0.01° 时保持原状");
      start();
      tool("line");
      coord(-70, -40);
      coord(70, -40);
      doneTool();
      coord(-70, -15);
      coord(70, -14);
      doneTool();
      auto lines = data();
      selectAll(2);
      button("sketchDone");
      check(data() == lines && hint().contains("没有"), "outside tolerance");
      mark("改为 0.5°，自动添加平行关系，复核求解后的方向");
      configure(true, .5);
      selectAll(2);
      button("sketchDone");
      check(tally(C::Parallel) == 1, "angular " + hint());
      auto edges = active_sketch_doc_->entities();
      auto direction = [](const SketchEntity &e) {
        return std::atan2(e.p2.y - e.p1.y, e.p2.x - e.p1.x);
      };
      check(std::abs(direction(edges[0]) - direction(edges[1])) < 1.e-6,
            "parallel solve");
      wait(1100);
      undo();
      check(data() == lines, "angular rollback");
      mark("固定两条线再尝试自动平行。冲突应保留全部坐标和原约束");
      button("addConstraint");
      choose("constraintType", 6);
      button("applyConstraint");
      drag(pt(-85, 70), pt(85, -60));
      check(tally(C::Fixed) == 4, "fixed pair " + hint());
      auto locked = data();
      selectAll(2);
      button("sketchDone");
      check(data() == locked && hint().contains("未添加约束"),
            "atomic rejection " + hint());
      wait(1240);
      qInfo("E02G PASS conflicting fixed pair preserves coordinates and "
            "constraints");
      button("sketchCancel");
      refreshRoots();
      mark("重开 Auto-01，通过 MCP 核对保存的同心、等半径和两条相切");
      part_tree_->expandAll();
      wait();
      openRow(id);
      wait(980);
      check(active_sketch_doc_ && tally(C::Coincident) == 1 &&
                tally(C::EqualRadius) == 1 && tally(C::TangentLineCircle) == 2,
            "auto reopen");
      button("sketchCancel");
      SketchDocument saved;
      check(saved.from_yaml_string(
                rpcFields("Sketches", id)["data"].toString()) &&
                saved.constraints().size() == 4,
            "auto MCP YAML");
      qInfo("E02G PASS six defaults, selection cancel, filters, middle click, "
            "undo redo, repeated selection, solve, reload, MCP");
      mcpCheck();
      qInfo("part_ui_e02_auto_constraints PASS");
      return;
    }
    if (batchB == 18) {
      using C = SketchConstraintType;
      auto settings = [&](bool enabled, bool accept = true) {
        options(
            "sketchOptionsDialog",
            [&](QDialog *d) {
              auto tabs = d->findChild<QTabWidget *>("sketchOptionTabs");
              if (!tabs)
                return false;
              auto bar = tabs->tabBar();
              click(bar, bar->tabRect(2).center());
              wait(550);
              auto on = d->findChild<QCheckBox *>("addConstraintsOnCreate");
              if (!on || !on->isVisible())
                return false;
              if (on->isChecked() != enabled)
                click(on, {10, on->height() / 2});
              if (!accept) {
                wait(550);
                auto cancel = d->findChild<QDialogButtonBox *>()->button(
                    QDialogButtonBox::Cancel);
                click(cancel, cancel->rect().center());
              }
              return true;
            },
            [&] { button("sketchOptions"); });
      };
      auto circle = [&] {
        start();
        tool("circle");
        coord(0, 0);
        coord(20, 0);
      };
      auto checkRelation = [&](C type) {
        SketchDocument saved;
        check(saved.from_yaml_string(data()) && saved.entity_count() == 2 &&
                  saved.constraints().size() == 1 &&
                  saved.constraints().front().type == type,
              "one persistent relation " + data());
        auto c = saved.constraints().front();
        auto a = saved.entity(c.entity1), b = saved.entity(c.entity2);
        check(a && b && a != b, "missing tangent target");
        if (type == C::TangentLineCircle) {
          auto dx = a->p2.x - a->p1.x, dy = a->p2.y - a->p1.y;
          auto t =
              ((b->center.x - a->p1.x) * dx + (b->center.y - a->p1.y) * dy) /
              (dx * dx + dy * dy);
          check(a->type == SketchEntityType::Line && t >= -1.e-7 &&
                    t <= 1 + 1.e-7 &&
                    std::abs(std::hypot(a->p1.x + t * dx - b->center.x,
                                        a->p1.y + t * dy - b->center.y) -
                             b->radius) < 1.e-7,
                "finite tangent");
        } else {
          double target = type == C::TangentInternal
                              ? std::abs(a->radius - b->radius)
                              : a->radius + b->radius;
          check(std::abs(std::hypot(a->center.x - b->center.x,
                                    a->center.y - b->center.y) -
                         target) < 1.e-7,
                "center separation");
        }
      };
      mark("绘制下半圆弧，从外部画线。预选弧中点时同时提示相切");
      start();
      tool("arc");
      coord(0, 20);
      coord(-20, 20);
      coord(20, 20);
      doneTool();
      tool("line");
      coord(-55, 0);
      auto before = data();
      hoverAt(.8, .5);
      check(viewer_->sketch_snap_label_.contains("相切"),
            "arc feedback " + viewer_->sketch_snap_label_);
      click(surface, pt(.8, .5));
      wait(730);
      checkRelation(C::TangentLineCircle);
      auto after = data();
      doneTool();
      doneTool();
      mark("撤销同时移除线段和约束，重做后核对有限切点与约束列表");
      undo();
      check(data() == before, "undo inference");
      redo();
      check(data() == after, "redo inference");
      button("addConstraint");
      auto tree = findChild<QTreeWidget *>("sketchConstraintTree");
      check(tree && tree->topLevelItemCount() == 1, "inferred tree");
      wait(850);
      tree->window()->close();
      button("sketchCancel");
      mark("改画上半圆弧，下侧切点已被截掉，落笔不得添加相切");
      start();
      tool("arc");
      coord(0, 20);
      coord(20, 20);
      coord(-20, 20);
      doneTool();
      tool("line");
      coord(-55, 0);
      drawAt(0, 0);
      check(count() == 2 && active_sketch_doc_->constraints().empty(),
            "off arc");
      button("sketchCancel");
      mark("从圆上起笔，沿切线方向移动鼠标，单击后保留相切");
      circle();
      tool("line");
      coord(20, 0);
      drawAt(21, 55);
      checkRelation(C::TangentLineCircle);
      button("sketchCancel");
      mark("先画直线，再以鼠标指定圆的半径，自动对齐垂足");
      start();
      tool("line");
      coord(-55, 0);
      coord(55, 0);
      doneTool();
      tool("circle");
      coord(0, 30);
      drawAt(1, 0);
      checkRelation(C::TangentLineCircle);
      button("sketchCancel");
      mark("从外侧画圆，捕捉外切点。两圆半径之和等于圆心距");
      circle();
      coord(50, 0);
      drawAt(20, .5);
      checkRelation(C::TangentExternal);
      button("sketchCancel");
      mark("从内侧画圆，捕捉内切点。两圆半径之差等于圆心距");
      circle();
      coord(8, 0);
      drawAt(20, .5);
      checkRelation(C::TangentInternal);
      button("sketchCancel");
      mark("新圆弧的起点捕捉外切点。取消半绘制的圆弧不应留下约束");
      circle();
      tool("arc");
      coord(50, 0);
      drawAt(20, .5);
      check(count() == 1 && active_sketch_doc_->constraints().empty(),
            "premature arc constraint");
      doneTool();
      check(count() == 1 && active_sketch_doc_->constraints().empty(),
            "canceled arc constraint");
      mark("重新画弧，拒绝重合的终点。改选下方终点后保留外切关系");
      tool("arc");
      coord(50, 0);
      drawAt(20, .5);
      coord(20, 0);
      check(count() == 1 && viewer_->sketch_stage_ == 2, "zero sweep");
      coord(50, -30);
      checkRelation(C::TangentExternal);
      check(active_sketch_doc_->entities().back().type == SketchEntityType::Arc,
            "new arc");
      button("sketchCancel");
      mark("草图选项 → 约束，关闭创建时自动约束，只保留几何捕捉");
      circle();
      settings(false);
      tool("line");
      coord(-55, 20);
      drawAt(.8, 20.5);
      check(count() == 2 && active_sketch_doc_->constraints().empty() &&
                std::abs(active_sketch_doc_->entities().back().p2.x) < 1.e-7,
            "snap only");
      button("sketchCancel");
      mark("新草图沿用会话设置。勾选后取消，原设置不变");
      circle();
      settings(true, false);
      tool("line");
      coord(-55, 20);
      drawAt(.8, 20.5);
      check(count() == 2 && active_sketch_doc_->constraints().empty(),
            "cancel options");
      doneTool();
      doneTool();
      undo();
      mark("重新启用自动约束，按住 Alt 暂停捕捉，坐标输入也不强制相切");
      settings(true);
      tool("line");
      coord(-55, 20);
      auto pos = pt(.8, 20.5);
      for (auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
        QMouseEvent e(type, pos, surface->mapToGlobal(pos), Qt::LeftButton,
                      type == QEvent::MouseButtonPress ? Qt::LeftButton
                                                       : Qt::NoButton,
                      Qt::AltModifier);
        QApplication::sendEvent(surface, &e);
      }
      wait(640);
      check(count() == 2 && active_sketch_doc_->constraints().empty(),
            "Alt bypass");
      doneTool();
      doneTool();
      undo();
      tool("line");
      coord(-55, 20);
      coord(0, 20);
      check(count() == 2 && active_sketch_doc_->constraints().empty(),
            "exact bypass");
      doneTool();
      doneTool();
      undo();
      mark("再用鼠标捕捉切点，把带约束的轮廓另存为独立草图");
      tool("line");
      coord(-55, 20);
      drawAt(.8, 20.5);
      doneTool();
      doneTool();
      checkRelation(C::TangentLineCircle);
      tool("save");
      auto name = findChild<QLineEdit *>("sketchSaveName");
      name->setText("Tangent-01");
      wait(830);
      pressReturn(name);
      button("sketchCancel");
      refreshRoots();
      check(sketches->childCount() == 1, "saved profile");
      auto sketchId = key(sketches->child(0));
      mark("重开草图并检查切点，使用 MCP 按对象标识读回约束");
      part_tree_->expandAll();
      wait();
      openRow(sketchId);
      wait(950);
      check(active_sketch_doc_ != nullptr, "reopen inference");
      checkRelation(C::TangentLineCircle);
      button("sketchCancel");
      SketchDocument copy;
      check(copy.from_yaml_string(
                rpcFields("Sketches", sketchId)["data"].toString()) &&
                copy.constraints().size() == 1 &&
                copy.constraints().front().type == C::TangentLineCircle,
            "MCP inferred YAML");
      qInfo("E02F PASS finite line, arc, circle directions, options, bypass, "
            "undo, redo and MCP YAML");
      mcpCheck();
      qInfo("part_ui_e02_inference PASS");
      return;
    }
    if (batchB == 6) {
      mark("从创建部件进入视口草图，检查默认网格、几何预选和捕捉");
      start();
      check(!module_work_window_->isVisible() && viewer_->sketch_grid_snap_ &&
                viewer_->sketch_preselect_,
            "legacy editor or snap defaults");
      mark("草图选项：主间距 20、次网格二等分，容差 8 像素");
      options(
          "sketchOptionsDialog",
          [&](QDialog *d) {
            auto automatic = d->findChild<QCheckBox *>("gridAuto");
            if (!automatic || !automatic->isChecked())
              return false;
            automatic->click();
            d->findChild<QDoubleSpinBox *>("gridSpacing")->setValue(20);
            d->findChild<QSpinBox *>("gridMinor")->setValue(2);
            d->findChild<QSpinBox *>("snapPixels")->setValue(8);
            return true;
          },
          [&] { button("sketchOptions"); });
      check(viewer_->sketch_grid_ == 20 && viewer_->sketch_snap_pixels_ == 8 &&
                viewer_->sketch_snap_grid() == 10,
            "grid interval");
      auto grid = data();
      undo();
      check(viewer_->sketch_grid_ == 10, "undo grid");
      redo();
      check(data() == grid, "redo grid");
      mark("连续点击五个网格点，最后吸附首点闭合，检查四个重合约束");
      tool("line");
      for (auto p : {QPoint(-60, -30), QPoint(60, -30), QPoint(60, 30),
                     QPoint(-60, 30), QPoint(-60, -30)})
        drawAt(p.x(), p.y());
      auto doc = active_sketch_doc_;
      check(count() == 4 && doc->closed_loops().size() == 1 &&
                doc->constraints().size() == 4,
            "mouse polygon not closed");
      check(doc->entities()[0].p1 == SketchPoint2d{-60, -30},
            "grid click precision");
      mark("中键结束当前线链，再按中键退出画线");
      doneTool();
      check(!viewer_->sketch_stage_ &&
                viewer_->sketch_tool() == SketchToolDrawLine,
            "end chain");
      doneTool();
      check(viewer_->sketch_tool() == SketchToolSelect, "exit line");
      mark("展开约束列表，定位重合点，删除其中一项后撤销");
      button("addConstraint");
      auto tree = findChild<QTreeWidget *>("sketchConstraintTree");
      check(tree && tree->isVisible() && tree->topLevelItemCount() == 4 &&
                tree->topLevelItem(0)->text(0).contains("Coincident"),
            "coincident tree");
      click(tree->viewport(),
            tree->visualItemRect(tree->topLevelItem(0)).center());
      wait(730);
      button("removeConstraint");
      check(doc->constraints().size() == 3, "remove coincidence");
      tree->window()->close();
      undo();
      check(doc->constraints().size() == 4, "restore coincidence");
      mark("拖动重合角点，检查两边共用顶点，撤销再重做");
      button("stageTool_pan");
      auto square = data();
      drag(pt(60, 30), pt(70, 40));
      auto moved = data();
      check(square != moved && doc->closed_loops().size() == 1 &&
                std::hypot(doc->entities()[1].p2.x - 70,
                           doc->entities()[1].p2.y - 40) < 1e-5,
            "corner separated");
      undo();
      check(data() == square, "undo drag");
      redo();
      check(data() == moved, "redo drag");
      undo();
      for (int zoom : {1, 2}) {
        mark(
            QString("缩放 %1 倍，检查 8 像素容差内外，框选矩形并拖动角点后撤销")
                .arg(zoom));
        viewer_->set_sketch_size(200. / zoom);
        wait(440);
        const double unit = 248. / (surface->height() * zoom);
        auto at = [&](double x, double y) { return pt(x * zoom, y * zoom); };
        tool("line");
        auto inside = viewer_->sketch_snap({60., 30. + 7 * unit});
        auto outside = viewer_->sketch_snap({60., 30. + 9 * unit});
        check(inside == SketchPoint2d{60, 30} && outside.y > 30 + 8 * unit,
              "logical snap tolerance " + QString::number(zoom));
        mouse(surface, at(60, 30) + QPoint(0, -7), QEvent::MouseMove,
              Qt::NoButton, Qt::NoButton);
        wait(480);
        tool("select");
        choose("sketchFilter", 5);
        drag(at(-66, 36), at(66, -36));
        check(viewer_->sketch_selection().size() == 4, "scaled window");
        button("stageTool_pan");
        drag(at(60, 30), at(70, 40));
        check(doc->closed_loops().size() == 1 &&
                  doc->entities()[1].p2 == SketchPoint2d{70, 40},
              "scaled drag");
        undo();
        check(data() == square, "scaled undo");
      }
      viewer_->set_sketch_size(200);
      qInfo("R17 PASS snap zoom 1x 2x box drag undo");
      mark("给矩形接一条支线，完成时区分开口与分支，撤销支线");
      tool("line");
      coord(60, 30);
      coord(90, 60);
      doneTool();
      doneTool();
      button("sketchDone");
      auto issue = findChild<QLabel *>("sketchHint")->text();
      check(active_sketch_doc_ && issue.contains("开口 1") &&
                issue.contains("分支 1"),
            "branch marker " + issue);
      wait(1200);
      undo();
      check(data() == square, "branch undo");
      qInfo("R17 PASS open and branch location");
      mark("CAD 扩展：双击结束线链，空坐标回车结束下一条线链");
      tool("line");
      drawAt(-80, 0);
      drawAt(80, 0);
      mouse(surface, pt(80, 0), QEvent::MouseButtonDblClick, Qt::LeftButton,
            Qt::LeftButton);
      mouse(surface, pt(80, 0), QEvent::MouseButtonRelease, Qt::LeftButton,
            Qt::NoButton);
      check(!viewer_->sketch_stage_ && count() == 5, "double click");
      coord(10, -50);
      coord(10, 50);
      pressReturn(findChild<QLineEdit *>("sketchCoordinates"));
      check(!viewer_->sketch_stage_ && count() == 6, "empty return");
      doneTool();
      mark("CAD 方向框选：向右实线框只选完全包含的四条边");
      choose("sketchFilter", 5);
      drag(pt(-70, 40), pt(70, -40));
      check(viewer_->sketch_selection().size() == 4, "window");
      mark("反向拉同一区域，虚线框加选两条穿越线");
      drag(pt(70, -40), pt(-70, 40));
      check(viewer_->sketch_selection().size() == 6, "crossing");
      tool("circle");
      coord(110, 0);
      coord(130, 0);
      tool("line");
      auto snap = [&](QString label, double x, double y) {
        hoverAt(x, y);
        auto q = viewer_->sketch_snap({x + .1, y + .1});
        check(viewer_->sketch_snap_label_ == label &&
                  std::hypot(q.x - x, q.y - y) <
                      (label == "最近点" ? .15 : 1e-6),
              QString("snap %1 got %2 %3 %4")
                  .arg(label, viewer_->sketch_snap_label_)
                  .arg(q.x)
                  .arg(q.y));
        auto stage = viewer_->sketch_stage_;
        auto n = count();
        click(surface, pt(x, y));
        wait(320);
        auto clicked = viewer_->sketch_anchor1_;
        check(viewer_->sketch_stage_ &&
                  std::hypot(clicked.x - x, clicked.y - y) <
                      (label == "最近点" ? 1. : 1e-5),
              "click snap " + label);
        if (stage) {
          check(count() == n + 1, "expected new line");
          undo();
        } else
          doneTool();
        qInfo().noquote() << "R04 snap" << label << q.x << q.y;
      };
      mark("捕捉检查：端点、中点、圆心、交点，几何优先于网格");
      snap("端点", -60, -30);
      snap("中点", 0, 30);
      snap("圆心", 110, 0);
      snap("交点", 10, 0);
      mark("从已知起点检查垂足、圆切点、最近点和网格点");
      coord(-32, 60);
      snap("垂足", -32, 30);
      doneTool();
      coord(110, 40);
      snap("切点 · 相切", 110 + std::sqrt(300.), 10);
      doneTool();
      snap("最近点", -25, -30);
      snap("网格点", -90, 50);
      mark("按住 Alt 临时关闭捕捉，检查容差外的点不跳动");
      QMouseEvent bypass(QEvent::MouseMove, pt(-60, -30),
                         surface->mapToGlobal(pt(-60, -30)), Qt::NoButton,
                         Qt::NoButton, Qt::AltModifier);
      QApplication::sendEvent(surface, &bypass);
      check(viewer_->sketch_snap({-59.9, -30.1}) == SketchPoint2d{-59.9, -30.1},
            "snap bypass");
      wait(600);
      hoverAt(-85, 55);
      check(viewer_->sketch_snap({-85, 55}) == SketchPoint2d{-85, 55} &&
                viewer_->sketch_snap_label_.isEmpty(),
            "snap tolerance");
      button("sketchCancel");
      mark("两条独立线批量施加水平、等长约束并显示符号");
      start();
      doc = active_sketch_doc_;
      tool("line");
      coord(-40, 25);
      coord(40, 25);
      doneTool();
      coord(-40, -25);
      coord(40, -25);
      doneTool();
      doneTool();
      auto constrain = [&](int type) {
        button("addConstraint");
        choose("constraintType", type);
        button("applyConstraint");
        drag(pt(-50, 35), pt(50, -35));
        wait(550);
      };
      constrain(0);
      check(doc->constraints().size() == 2, "batch horizontal");
      constrain(2);
      check(doc->constraints().size() == 3, "equal length");
      auto constrained = data();
      mark("尝试批量垂直，品红色标记两处冲突，保持原几何和撤销栈");
      constrain(1);
      auto msg = findChild<QLabel *>("sketchHint")->text();
      check(msg.contains("线 1") && msg.contains("线 2") &&
                data() == constrained,
            "conflicts " + msg);
      wait(950);
      mark("打开约束列表，按冲突状态定位第二条线；关闭后撤销、重做");
      button("addConstraint");
      auto locate = findChild<QComboBox *>("constraintLocate");
      check(locate && locate->itemText(2).contains("冲突"),
            "conflicting entity");
      locate->setCurrentIndex(2);
      emit locate->activated(2);
      wait(950);
      check(viewer_->sketch_selection() == QList<int>{2}, "locate conflict");
      locate->window()->close();
      undo();
      check(doc->constraints().size() == 2, "undo after conflict");
      redo();
      check(data() == constrained, "redo constraint");
      button("sketchSymbols");
      button("sketchSymbols");
      mark("撤销等长和水平，批量垂直后恢复，核对删除与重做");
      undo();
      undo();
      check(doc->constraints().empty(), "undo batch");
      constrain(1);
      check(doc->constraints().size() == 2 &&
                std::abs(doc->entities()[0].p2.y - doc->entities()[0].p1.y) >
                    79.99,
            "batch vertical");
      undo();
      tool("delete");
      drawAt(-15, 25);
      check(count() == 1, "delete one");
      undo();
      redo();
      undo();
      check(count() == 2, "undo delete");
      button("sketchCancel");
      mark("固定一条线，检查绿色完全约束与另一条线的剩余自由度");
      start();
      doc = active_sketch_doc_;
      tool("line");
      coord(-60, -20);
      coord(20, -20);
      doneTool();
      coord(-60, 20);
      coord(0, 50);
      doneTool();
      doneTool();
      button("addConstraint");
      choose("constraintType", 6);
      button("applyConstraint");
      drawAt(-20, -20);
      button("addConstraint");
      auto state = findChild<QLabel *>("constraintState");
      check(locate->itemText(1).contains("完全约束") &&
                locate->itemText(2).contains("欠约束") &&
                state->text().contains("自由度 4"),
            "dof " + state->text() + locate->itemText(1) + locate->itemText(2));
      wait(1050);
      locate->window()->close();
      mark("选择两条直线，放置角度尺寸，预览两种方向并取消");
      click(surface, pt(90, 40));
      button("sketchDimension");
      drawAt(-20, -20);
      drawAt(-30, 35);
      drawAt(25, 40);
      auto originalAngle = data();
      auto field = valueInput();
      field->setText("45");
      wait(850);
      auto *hint = findChild<QLabel *>("sketchHint");
      check(hint && hint->text().contains("自由度"), "angle preview");
      button("sketchAlternate");
      wait(900);
      check(hint->text().contains("自由度") && data() == originalAngle,
            "alternate angle preview");
      QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
      QApplication::sendEvent(field, &esc);
      check(!field->isVisible() && data() == originalAngle,
            "angle preview leaked");
      mark("在提示区输入 45 度并按回车确认，撤销和重做后核对角度");
      button("sketchDimension");
      drawAt(25, 40);
      field = valueInput();
      field->setText("45");
      wait(600);
      pressReturn(field);
      check(!field->isVisible() && doc->constraints().size() == 3 &&
                std::abs(doc->constraints().back().value - M_PI / 4) < 1e-6,
            "angle commit " + findChild<QLabel *>("sketchHint")->text());
      auto withAngle = data();
      undo();
      check(data() == originalAngle, "angle undo");
      redo();
      check(data() == withAngle, "angle redo");
      qInfo("R17 PASS conflict locator fixed free dof angle preview cancel "
            "commit undo redo");
      button("sketchCancel");
      mark("两圆按最近位置相切，核对外切圆心距等于半径之和，撤销回原位");
      start();
      doc = active_sketch_doc_;
      tool("circle");
      coord(-12, 0);
      coord(-32, 0);
      coord(12, 0);
      coord(22, 0);
      doneTool();
      check(count() == 2, "two circles");
      auto circles = data();
      auto tangency = [&](bool inside) {
        constrain(inside ? 9 : 8);
        SketchDocument saved;
        check(saved.from_yaml_string(doc->to_yaml_string()) &&
                  saved.constraints().size() == 1,
              "tangent " + findChild<QLabel *>("sketchHint")->text());
        auto a = saved.entities().at(0), b = saved.entities().at(1);
        double d = std::hypot(a.center.x - b.center.x, a.center.y - b.center.y);
        check(saved.constraints()[0].type ==
                      (inside ? SketchConstraintType::TangentInternal
                              : SketchConstraintType::TangentExternal) &&
                  std::abs(d - (inside ? std::abs(a.radius - b.radius)
                                       : a.radius + b.radius)) < 1.e-5,
              "tangent distance");
      };
      tangency(false);
      undo();
      check(data() == circles, "undo external");
      mark("选择内切，回读圆心距等于半径差的绝对值，检查撤销与重做");
      tangency(true);
      auto inside = data();
      undo();
      redo();
      check(data() == inside, "redo internal");
      button("sketchCancel");
      mark("同心圆没有唯一切向，拒绝约束并保留两个原圆");
      start();
      doc = active_sketch_doc_;
      tool("circle");
      coord(0, 0);
      coord(20, 0);
      coord(0, 0);
      coord(10, 0);
      doneTool();
      auto concentric = data();
      constrain(9);
      check(count() == 2 && data() == concentric &&
                findChild<QLabel *>("sketchHint")->text().contains("不同圆心"),
            "concentric guard " + findChild<QLabel *>("sketchHint")->text());
      button("sketchCancel");
      mark("两个等半径圆强制内切应拒绝，改用外切后圆心距等于半径之和");
      start();
      doc = active_sketch_doc_;
      tool("circle");
      coord(-15, 0);
      coord(-25, 0);
      coord(15, 0);
      coord(25, 0);
      doneTool();
      auto equal = data();
      constrain(9);
      check(count() == 2 && data() == equal &&
                findChild<QLabel *>("sketchHint")->text().contains("两半径"),
            "equal radii guard");
      constrain(10);
      check(doc->constraints().size() == 1 &&
                doc->constraints().at(0).type ==
                    SketchConstraintType::TangentExternal,
            "external retry");
      qInfo("E02C PASS nearest external internal YAML undo redo concentric "
            "equal retry");
      button("sketchCancel");
      auto lineAndCircle = [&](int x, int y, int startX, bool reverse) {
        start();
        doc = active_sketch_doc_;
        auto circle = [&] {
          tool("circle");
          coord(x, y);
          coord(x + 10, y);
          doneTool();
        };
        if (reverse)
          circle();
        tool("line");
        coord(startX, 0);
        coord(35, 0);
        doneTool();
        if (!reverse)
          circle();
        check(count() == 2, "line and circle");
      };
      for (bool reverse : {false, true}) {
        mark(reverse
                 ? "先画圆再画线，选择下侧圆与直线，就近相切并核对符号"
                 : "选择直线和上方圆，按最近位置相切，检查切点、撤销与重做");
        lineAndCircle(0, reverse ? -13 : 13, -35, reverse);
        auto before = data();
        constrain(8);
        SketchDocument saved;
        check(saved.from_yaml_string(data()) &&
                  saved.constraints().size() == 1 &&
                  saved.constraints().front().type ==
                      SketchConstraintType::TangentLineCircle,
              "line tangency " + findChild<QLabel *>("sketchHint")->text());
        const auto c = saved.constraints().front();
        const auto *line = saved.entity(c.entity1),
                   *circle = saved.entity(c.entity2);
        check(line && circle && line->type == SketchEntityType::Line &&
                  circle->type == SketchEntityType::Circle,
              "line role");
        QPointF delta(line->p2.x - line->p1.x, line->p2.y - line->p1.y);
        QPointF offset(circle->center.x - line->p1.x,
                       circle->center.y - line->p1.y);
        double along = QPointF::dotProduct(offset, delta) /
                       QPointF::dotProduct(delta, delta);
        auto normal = offset - along * delta;
        check(along > 0 && along < 1 &&
                  (reverse ? normal.y() < 0 : normal.y() > 0) &&
                  std::abs(std::hypot(normal.x(), normal.y()) -
                           circle->radius) < 1.e-6,
              "tangent point");
        auto after = data();
        undo();
        check(data() == before, "undo line tangent");
        redo();
        check(data() == after, "redo line tangent");
        constrain(8);
        check(data() == after &&
                  findChild<QLabel *>("sketchHint")->text().contains("重复"),
              "duplicate line tangent");
        button("sketchCancel");
      }
      mark("直线穿过圆心，拒绝不确定的相切方向并保留原图");
      lineAndCircle(0, 0, -35, false);
      auto diameter = data();
      constrain(8);
      check(data() == diameter &&
                findChild<QLabel *>("sketchHint")->text().contains("穿过圆心"),
            "centerline line tangent");
      button("sketchCancel");
      mark("圆只与延长线相切，提示切点超出线段，检查原图不变");
      lineAndCircle(-22, 10, 5, false);
      auto extension = data();
      constrain(8);
      check(data() == extension &&
                findChild<QLabel *>("sketchHint")->text().contains("超出线段"),
            "extension line tangent " +
                findChild<QLabel *>("sketchHint")->text());
      qInfo("E02D PASS segment circle both sides, YAML undo redo duplicate "
            "centerline and off-segment rollback");
      button("sketchCancel");
      auto hintText = [&] { return findChild<QLabel *>("sketchHint")->text(); };
      auto arcLine = [&](int side) {
        start();
        doc = active_sketch_doc_;
        tool("arc");
        coord(0, 13);
        coord(10 * side, 13);
        coord(-10 * side, 13);
        doneTool();
        tool("line");
        coord(-35, 0);
        coord(35, 0);
        doneTool();
        check(count() == 2, "arc and line");
      };
      mark("先画下半圆弧再画线段，添加约束 → 相切，框选两个图元");
      arcLine(-1);
      auto beforeArc = data();
      constrain(8);
      {
        SketchDocument saved;
        check(saved.from_yaml_string(data()) &&
                  saved.constraints().size() == 1 &&
                  saved.constraints().front().type ==
                      SketchConstraintType::TangentLineCircle,
              "line arc " + hintText());
        const auto c = saved.constraints().front();
        const auto &l = *saved.entity(c.entity1),
                   &arc = *saved.entity(c.entity2);
        double dx = l.p2.x - l.p1.x, dy = l.p2.y - l.p1.y;
        double t =
            ((arc.center.x - l.p1.x) * dx + (arc.center.y - l.p1.y) * dy) /
            (dx * dx + dy * dy);
        check(l.type == SketchEntityType::Line &&
                  arc.type == SketchEntityType::Arc && t > 0 && t < 1 &&
                  SketchDocument::distance_to_entity(
                      arc, {l.p1.x + t * dx, l.p1.y + t * dy}) < 1.e-6,
              "projected contact on finite arc");
      }
      mark("撤销并重做，复核切点和约束，重复添加时原草图应保持不变");
      auto arcSolution = data();
      undo();
      check(data() == beforeArc, "line arc undo");
      redo();
      check(data() == arcSolution, "line arc redo");
      constrain(8);
      check(data() == arcSolution && hintText().contains("重复"),
            "line arc duplicate " + hintText());
      button("sketchCancel");
      mark("换成上半圆弧，切点落在被截去的半圆上，检查拒绝提示与回滚");
      arcLine(1);
      beforeArc = data();
      constrain(8);
      check(data() == beforeArc && hintText().contains("超出圆弧"),
            "off arc " + hintText());
      button("sketchCancel");
      qInfo("E02E PASS segment arc YAML undo redo duplicate and off-arc "
            "rollback");
      auto rightArc = [&](int x, int r) {
        tool("arc");
        coord(x, 0);
        coord(x, -r);
        coord(x, r);
        doneTool();
      };
      auto checkArcPair = [&](bool internal) {
        SketchDocument saved;
        check(saved.from_yaml_string(data()) &&
                  saved.constraints().size() == 1 &&
                  saved.constraints().front().type ==
                      (internal ? SketchConstraintType::TangentInternal
                                : SketchConstraintType::TangentExternal),
              "round arc branch " + hintText());
        auto entities = saved.entities();
        auto &a = entities[0], &b = entities[1];
        if (internal && a.radius < b.radius)
          std::swap(a, b);
        double dx = b.center.x - a.center.x, dy = b.center.y - a.center.y,
               d = std::hypot(dx, dy);
        SketchPoint2d contact{a.center.x + a.radius * dx / d,
                              a.center.y + a.radius * dy / d};
        check(d > 1.e-7 &&
                  std::abs(d - a.radius + (internal ? b.radius : -b.radius)) <
                      1.e-6 &&
                  SketchDocument::distance_to_entity(a, contact) < 1.e-6 &&
                  SketchDocument::distance_to_entity(b, contact) < 1.e-6,
              "same point on both finite curves");
      };
      mark("画两条相向圆弧，最近位置外切，核对跨零度的弧和共同切点");
      start();
      doc = active_sketch_doc_;
      rightArc(-13, 10);
      tool("arc");
      coord(13, 0);
      coord(13, 10);
      coord(13, -10);
      doneTool();
      constrain(8);
      checkArcPair(false);
      wait(1100);
      button("sketchCancel");
      mark("画朝右的圆弧和大圆，强制外切应拒绝，核对没有留下无效约束");
      start();
      doc = active_sketch_doc_;
      rightArc(6, 6);
      tool("circle");
      coord(-6, 0);
      coord(-26, 0);
      doneTool();
      beforeArc = data();
      constrain(10);
      check(data() == beforeArc && hintText().contains("超出圆弧"),
            "circle arc wrong branch " + hintText());
      mark("改用最近位置，圆弧与大圆内切，检查撤销后回到未约束状态");
      constrain(8);
      checkArcPair(true);
      wait(1100);
      undo();
      check(data() == beforeArc, "round arc rollback");
      redo();
      checkArcPair(true);
      qInfo(
          "E02E PASS wrapped arc pair external and circle arc internal retry");
      button("sketchCancel");
      mark("圆与直线相交，悬停上半圆，删除段并验证撤销、重做");
      start();
      doc = active_sketch_doc_;
      tool("circle");
      coord(0, 0);
      coord(40, 0);
      tool("line");
      coord(-70, 0);
      coord(70, 0);
      auto full = data();
      tool("trim");
      drawAt(0, 40);
      check(count() == 2 &&
                doc->entities().back().type == SketchEntityType::Arc &&
                doc->hit_test({0, -40}, .01) > 0 &&
                doc->hit_test({0, 40}, .01) < 0,
            "trim circle");
      auto half = data();
      undo();
      check(data() == full, "circle undo");
      redo();
      check(data() == half, "circle redo");
      mark("保留直径段，检查半圆闭环和裁剪边界");
      choose("trimMode", 1);
      drawAt(0, 0);
      check(doc->closed_loops().size() == 1 && count() == 2, "retain diameter");
      auto semi = data();
      mark("绘制另一条裁剪边界，裁剪圆弧后逐步恢复半圆");
      tool("line");
      coord(0, -55);
      coord(0, 15);
      tool("trim");
      choose("trimMode", 0);
      drawAt(-28, -28);
      check(doc->hit_test({-28.284, -28.284}, .01) < 0 &&
                doc->hit_test({28.284, -28.284}, .01) > 0,
            "trim arc");
      undo();
      undo();
      check(data() == semi, "arc undo");
      mark("角部裁剪：依次选两条保留侧，再撤销并删除孤边");
      tool("line");
      coord(-50, 25);
      coord(50, 25);
      doneTool();
      coord(15, 10);
      coord(15, 45);
      auto cross = data();
      tool("trim");
      choose("trimMode", 2);
      drawAt(-30, 25);
      drawAt(15, 38);
      check(data() != cross && doc->hit_test({35, 25}, .1) < 0 &&
                doc->hit_test({15, 15}, .1) < 0,
            "corner trim");
      undo();
      check(data() == cross, "undo corner");
      undo();
      tool("trim");
      choose("trimMode", 0);
      drawAt(-25, 25);
      check(count() == 2 && doc->closed_loops().size() == 1, "isolated edge");
      mark("提交裁剪后的闭合半圆，拉伸 25 mm，回到三维视口");
      close(25);
      check(viewer_->current_mesh_dimension() == 3 &&
                !module_work_window_->isVisible(),
            "solid from arc");
      wait(1200);
      mcpCheck();
      qInfo("part_ui_r04_sketch PASS chain grid snaps drag conflicts trim undo "
            "redo MCP");
      return;
    }
    mark("从部件草图另存独立二维截面，取消建件，保留另存结果");
    start();
    tool("rect");
    coord(-50, -30);
    coord(50, 30);
    tool("save");
    auto input = findChild<QLineEdit *>("sketchSaveName");
    check(input && input->isVisible(), "save sketch field");
    input->setText("Profile-01");
    wait(850);
    pressReturn(input);
    button("sketchCancel");
    refreshRoots();
    check(sketches->childCount() == 1 && !parts->childCount(), "standalone");
    auto profile = key(sketches->child(0));
    auto initial = params(sketches->child(0))["data"].toString();
    auto insert = [&](bool link) {
      options(
          "retrieveSketchDialog",
          [&](QDialog *d) {
            auto mode = d->findChild<QCheckBox *>("linkSketch");
            if (!mode || mode->isChecked() || !mode->isEnabled() ||
                d->findChild<QComboBox *>("sourceSketch")->currentText() !=
                    "Profile-01")
              return false;
            if (link)
              mode->click();
            return true;
          },
          [&] { tool("retrieve"); });
      check(count() == 4, "retrieve");
      wait(750);
    };
    mark("从草图树打开独立草图，验证内嵌编辑和取消");
    part_tree_->expandAll();
    wait();
    openRow(profile);
    wait();
    check(active_sketch_doc_ && count() == 4 &&
              !module_work_window_->isVisible(),
          "standalone editor");
    tool("circle");
    coord(0, 0);
    coord(6, 0);
    button("sketchCancel");
    refreshRoots();
    check(params(sketches->child(0))["data"] == initial, "cancel profile");
    mark("默认叠加副本，修改、撤销及重做不改变源轮廓");
    start();
    insert(false);
    tool("circle");
    coord(0, 0);
    coord(8, 0);
    undo();
    undo();
    check(!count(), "undo insert");
    redo();
    check(count() == 4 && params(sketches->child(0))["data"] == initial,
          "redo insert");
    button("sketchCancel");
    for (int depth : {25, 45}) {
      mark(QString("关联原草图创建 %1 mm 拉伸，保留同一草图引用").arg(depth));
      start();
      insert(true);
      close(depth);
      refreshRoots();
      wait(850);
    }
    check(sketches->childCount() == 1 && features->childCount() == 2 &&
              parts->childCount() == 2,
          "shared counts");
    auto fid = key(features->child(0));
    auto before = [&](int index) {
      return params(parts->child(index))["mesh"].toString();
    };
    QString m0 = before(0), m1 = before(1);
    mark("编辑共享轮廓并增加圆孔，核对受影响的两个部件和特征");
    feature_action_(features->child(0), "sketch");
    wait(750);
    check(active_sketch_doc_ && !module_work_window_->isVisible(),
          "shared editing");
    tool("circle");
    coord(0, 0);
    coord(10, 0);
    auto proposed = data();
    auto impact = [&](bool commit) {
      bool saw = false, accepted = false;
      QTimer timer;
      bool handling = false;
      connect(&timer, &QTimer::timeout, this, [&] {
        if (handling)
          return;
        QScopedValueRollback<bool> guard(handling, true);
        auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!d)
          return;
        if (auto msg = qobject_cast<QMessageBox *>(d)) {
          saw = msg->objectName() == "sharedSketchImpact" &&
                msg->text().contains(parts->child(0)->text(0)) &&
                msg->text().contains(parts->child(1)->text(0));
          auto b = msg->button(commit ? QMessageBox::Ok : QMessageBox::Cancel);
          if (!b || !saw) {
            msg->reject();
            return;
          }
          click(b, b->rect().center());
        } else if (d->objectName() == "extrudeDialog") {
          accepted =
              d->findChild<QDoubleSpinBox *>("extrudeDepth")->value() == 25;
          auto ok =
              d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
          click(ok, ok->rect().center());
        } else
          d->reject();
      });
      timer.start(record ? 1350 : 150);
      button("sketchDone");
      timer.stop();
      check(saw && accepted == commit,
            "missing dependents or depth confirmation");
      refreshRoots();
    };
    impact(false);
    check(active_sketch_doc_ && before(0) == m0 && before(1) == m1 &&
              params(sketches->child(0))["data"] == initial,
          "cancel impact");
    mark("取消不写入，再次确认后两个拉伸同时重新生成");
    impact(true);
    check(!active_sketch_doc_ && before(0) != m0 && before(1) != m1 &&
              QFileInfo::exists(before(0)) && QFileInfo::exists(before(1)),
          "shared geometry");
    mark("保存并重开，核对共用 ID、孔、两种深度和关联引用");
    auto path = dir + "/shared.gmp.yaml";
    check(save_project(path) && load_project(path), "shared reload");
    refreshRoots();
    check(sketches->childCount() == 1 && key(sketches->child(0)) == profile &&
              params(sketches->child(0))["data"] == proposed,
          "shared persistence");
    for (int i : {0, 1}) {
      auto f = params(features->child(i));
      check(f["sketch"] == "Profile-01" &&
                f["distance"].toDouble() == (i ? 45 : 25) &&
                params(parts->child(i))["mesh"] == f["mesh"],
            "shared refs");
      model_tree_->setCurrentItem(parts->child(i));
      wait(950);
    }
    mcpCheck();
    mcpWrite(fid, 25, 2);
    mark("在新草图中绘制半圆弧，放置半径尺寸并在提示区确认");
    module_tabs_->setCurrentIndex(1);
    refreshRoots();
    start();
    tool("arc");
    coord(0, 0);
    coord(40, 0);
    coord(-40, 0);
    doneTool();
    button("sketchDimension");
    drawAt(0, 40);
    drawAt(55, 55);
    auto field = valueInput();
    field->setText("40");
    pressReturn(field);
    check(active_sketch_doc_->constraints().size() == 1, "radius dimension");
    tool("line");
    coord(0, -20);
    coord(0, 60);
    doneTool();
    doneTool();
    auto beforeCorner = data();
    mark("角部工具选择圆弧右侧和直线下段，检查半径迁移再撤销");
    tool("trim");
    choose("trimMode", 2);
    drawAt(28, 28);
    drawAt(0, 10);
    auto arcDoc = active_sketch_doc_;
    check(data() != beforeCorner && arcDoc->constraints().size() == 1 &&
              arcDoc->entity(arcDoc->constraints().front().entity1)->type ==
                  SketchEntityType::Arc &&
              arcDoc->hit_test({-28.284, 28.284}, .1) < 0 &&
              arcDoc->hit_test({0, 52}, .1) < 0,
          "curve corner");
    undo();
    check(data() == beforeCorner, "corner restore");
    mark("裁剪或延伸只改变第一条边，并在交点切开第二条边");
    tool("trim");
    choose("trimMode", 3);
    drawAt(28, 28);
    drawAt(0, 10);
    check(count() == 3 && arcDoc->constraints().size() == 1,
          "trim extend boundary");
    undo();
    button("sketchCancel");
    qInfo("R17 PASS arc line corner radius trim extend split");
    mark("用上一步退回误放点，输入五个通过点，中键完成样条，再按中键退出");
    start();
    tool("spline");
    coord(-80, -30);
    coord(-40, 0);
    coord(0, 32);
    coord(26, 12);
    button("splinePrevious");
    coord(40, 0);
    coord(80, -30);
    doneTool();
    doneTool();
    auto curve = active_sketch_doc_;
    check(count() == 1 && curve->entities()[0].type == SketchEntityType::Spline &&
              curve->entities()[0].poles.size() == 13,
          "draw spline");
    mark("拖动样条中间通过点，撤销回到原曲线");
    button("stageTool_pan");
    auto originalSpline = data();
    drag(pt(0, 32), pt(0, 40));
    check(std::abs(curve->entities()[0].poles[6].y - 40) < 1,
          "move spline knot");
    undo();
    check(data() == originalSpline, "undo knot");
    mark("固定样条全部五个通过点，检查内部点锁定及工程序列化");
    button("addConstraint");
    choose("constraintType", 6);
    button("applyConstraint");
    drawAt(0, 32);
    auto lockedSpline = data();
    SketchDocument roundTrip;
    check(curve->constraints().size() == 5 && lockedSpline.contains("knot:2") &&
              roundTrip.from_yaml_string(lockedSpline) &&
              roundTrip.to_yaml_string() == lockedSpline,
          "fixed knot roundtrip");
    button("stageTool_pan");
    drag(pt(0, 32), pt(0, 40));
    check(data() == lockedSpline, "fixed spline moved");
    undo();
    check(data() == originalSpline, "undo fix spline");
    qInfo("E02 PASS spline drag fixed five anchors reload undo");
    mark("绘制 120 mm 弦线并标注驱动尺寸，中键确认");
    tool("line");
    coord(-60, 0);
    coord(60, 0);
    doneTool();
    doneTool();
    button("sketchDimension");
    drawAt(0, 0);
    drawAt(0, -20);
    field = valueInput();
    field->setText("120");
    doneTool();
    check(curve->constraints().size() == 1, "length placed");
    auto untrimmed = data();
    mark("自动裁剪样条左尾与右尾，保留原拱形，检查撤销与重做");
    tool("trim");
    choose("trimMode", 0);
    drawAt(-79, -29);
    drawAt(79, -29);
    auto clipped = data();
    check(count() == 2 && curve->hit_test({0, 32}, .001) > 0 &&
              curve->hit_test({-80, -30}, .01) < 0 &&
              curve->hit_test({80, -30}, .01) < 0,
          "spline trim");
    undo();
    undo();
    check(data() == untrimmed, "spline undo");
    redo();
    redo();
    check(data() == clipped, "spline redo");
    mark("保留两交点间的弦线，核对闭合与驱动尺寸迁移至 80 mm");
    tool("trim");
    choose("trimMode", 1);
    drawAt(0, 0);
    check(
        curve->closed_loops().size() == 1 && curve->constraints().size() == 1 &&
            std::abs(curve->constraints()[0].value - 80) < 1e-5 &&
            curve->entity(curve->constraints()[0].entity1),
        "migrate trimmed length " + findChild<QLabel *>("sketchHint")->text());
    auto curveYaml = data();
    mark("将闭合样条截面拉伸 20 mm，保存并重新打开工程核对几何和尺寸");
    close(20);
    refreshRoots();
    auto splinePath = dir + "/spline.gmp.yaml";
    check(save_project(splinePath) && load_project(splinePath),
          "spline reload");
    refreshRoots();
    check(parts->childCount() == 3 &&
              params(sketches->child(1))["data"] == curveYaml &&
              viewer_->current_mesh_dimension() == 3,
          "spline extrusion reload");
    auto curvedId = key(features->child(2));
    mark("将关联拉伸深度改为 30 mm，重放样条并确认标识和原尺寸");
    module_tabs_->setCurrentIndex(1);
    model_tree_->setCurrentItem(parts->child(2));
    part_tree_->expandAll();
    dialog("extrudeDialog", 20, 30, [&] { openRow(curvedId); });
    refreshRoots();
    check(key(features->child(2)) == curvedId &&
              params(features->child(2))["distance"].toDouble() == 30 &&
              params(sketches->child(1))["data"] == curveYaml,
          "spline regenerate");
    qInfo("R17 PASS spline exact trim length migrate closed extrusion reopen "
          "regenerate");
    mcpCheck();
    qInfo(
        "part_ui_r04_reuse PASS save copy linked cancel regenerate reload MCP");
    return;
  }
  if (batchB == 5 || properties) {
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
            mark("三维解析刚体只允许拉伸或旋转壳，二维改为平面线");
            radio("AnalyticalRigid")->click();
            matched &=
                radio("Shell")->isChecked() && !radio("Solid")->isEnabled() &&
                !radio("Sweep")->isEnabled() && radio("Revolve")->isEnabled();
            wait(940);
            radio("2D")->click();
            matched &= radio("Wire")->isChecked() &&
                       radio("Planar")->isChecked() &&
                       !radio("Point")->isEnabled();
            wait(810);
            mark("切换离散刚体，检查线和点选项，再恢复可变形轴对称壳");
            radio("DiscreteRigid")->click();
            matched &=
                radio("Point")->isEnabled() && !radio("Shell")->isEnabled();
            wait(850);
            radio("Deformable")->click();
            radio("Shell")->click();
            radio("2D")->click();
            matched &=
                !radio("Eulerian")->isEnabled() && !radio("Solid")->isEnabled();
            wait(550);
            radio(choice)->click();
            auto twist = dlg->findChild<QCheckBox *>("partTwist");
            matched &= twist->isVisible() && radio("Planar")->isChecked();
            twist->click();
            size->setValue(320);
          } else if (choice == "AxisWire") {
            radio("Axisymmetric")->click();
            radio("Wire")->click();
            matched &= radio("Wire")->isChecked() && radio("Planar")->isChecked();
          } else if (choice == "Cylinder") {
            radio("Shell")->click();
            radio("Extrude")->click();
          } else {
            radio(choice)->click();
            if (properties)
              radio("Planar")->click();
          }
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
    if (properties) {
      auto prior = property("profileDirectory");
      setProperty("profileDirectory", dir);
      auto restore =
          qScopeGuard([&] { setProperty("profileDirectory", prior); });
      auto widget = [&](QString id) -> QWidget * {
        for (auto w : findChildren<QWidget *>(id))
          if (w->isVisible())
            return w;
        throw std::runtime_error(("missing " + id + " " +
                                  findChild<QLabel *>("operationHint")->text() +
                                  " " + unexpected)
                                     .toStdString());
      };
      auto field = [&](QString id, QString v) {
        qobject_cast<QLineEdit *>(widget(id))->setText(v);
      };
      auto combo = [&](QString id) {
        return qobject_cast<QComboBox *>(widget(id));
      };
      auto select = [&](QString id, int i) {
        combo(id)->setCurrentIndex(i);
        wait(540);
      };
      auto extraPage = [&](QString id, QString value) {
        auto action = findChild<QAction *>(id + "Action");
        auto menu = action ? qobject_cast<QMenu *>(action->parent()) : nullptr;
        check(menu && action->isEnabled(), "missing property menu " + id);
        auto panel = widget("materialMenus");
        menu->popup(panel->mapToGlobal(QPoint(45,panel->height())));
        wait(530);
        click(menu, menu->actionGeometry(action).center());
        wait(520);
        field(id, value);
        wait(640);
      };
      if (batchB == 82) {
        mark("04 · 新建材料，在弹性页填写杨氏模量与泊松比");
        module_tabs_->setCurrentIndex(2);
        wait(620);
        button("newMaterial");
        field("materialName","Steel");
        field("elasticE","210000000000");
        field("elasticNu","0.3");
        wait(960);
        mark("04 · 逐项添加密度、热膨胀、热导率和比热");
        extraPage("materialDensity","7850");
        extraPage("materialExpansion","0.000012");
        extraPage("materialConductivity","52");
        extraPage("materialHeat","460");
        auto list = qobject_cast<QListWidget *>(widget("materialBehaviors"));
        auto page = [&](int i) {
          list->scrollToItem(list->item(i));
          wait(240);
          click(list->viewport(), list->visualItemRect(list->item(i)).center());
          wait(720);
        };
        mark("04 · 核对五项已添加属性，右下角切换为毫米、吨、兆帕");
        auto units = combo("materialUnits");
        auto change = [&](int i) {
          units->showPopup();
          wait(710);
          auto view = units->view();
          click(view->viewport(), view->visualRect(units->model()->index(i,0)).center());
          wait(920);
          check(units->currentIndex()==i, "unit picker");
        };
        change(1);
        auto number = [&](QString id) {
          return qobject_cast<QLineEdit *>(widget(id))->text().toDouble();
        };
        check(number("materialHeat")==460000000 && list->count()==5 &&
              list->item(2)->text().contains("1/K") && list->item(3)->text().contains("mW"),"thermal units");
        page(1);
        check(std::abs(number("materialDensity")-7.85e-9)<1e-18, "density conversion");
        page(0);
        check(number("elasticE")==210000 && number("elasticNu")==.3, "elastic conversion");
        wait(1600);
        mark("04 · 用兆帕修改模量，保存后读回原始单位");
        field("elasticE","200000");
        wait(760);
        button("materialOk");
        auto materials = find_root_item("Materials");
        check(materials->childCount()==1, "material missing");
        auto row = materials->child(0);
        auto saved = params(row);
        auto props = saved["cae_behavior"].toMap();
        check(saved["youngs_modulus"].toDouble()==2.e11 &&
              props["density"].toDouble()==7850 && props["expansion"].toDouble()==.000012 &&
              props["conductivity"].toDouble()==52 && props["heat"].toDouble()==460,
              "material SI save");
        check(rpcFields("Materials",key(row))["youngs_modulus"].toVariant().toDouble()==2.e11,
              "MCP material read");
        mark("04 · 重新打开材料，切回帕，核对五项属性");
        model_tree_->setCurrentItem(row);
        wait(450);
        button("editElastic");
        check(number("elasticE")==200000,"reopen units");
        list = qobject_cast<QListWidget *>(widget("materialBehaviors"));
        change(0);
        check(number("elasticE")==2.e11, "SI display");
        page(1);
        check(number("materialDensity")==7850, "SI density");
        wait(1500);
        button("materialOkCancel");
        check(params(row)==saved, "cancel write");
        qInfo("CLIENT PASS 04 E 200000 MPa = 200000000000 Pa density 7850 heat 460 SI MCP");
        mcpCheck();
        qInfo("part_ui_client_material PASS");
        return;
      }
      auto queryDirections = [&](bool normals) {
        auto rev = model_session_.revision();
        auto menu = findChild<QMenu *>("toolsMenu");
        auto action = findChild<QAction *>("propertyQueryAction");
        check(action && action->isVisible() && action->isEnabled(), "query unavailable");
        menu->popup(mapToGlobal(QPoint(185, 42)));
        menu->setActiveAction(action);
        wait(800);
        click(menu, menu->actionGeometry(action).center());
        wait(930);
        auto list = visibleList("generalDirections");
        auto hits = list->findItems(normals ? "壳单元法向" : "梁单元切向", Qt::MatchExactly);
        check(hits.size() == 1, "missing general query");
        click(list->viewport(), list->visualItemRect(hits.first()).center());
        wait(950);
        auto hint = findChild<QLabel *>("operationHint")->text();
        check(rev == model_session_.revision() && hint.contains("Esc"), "read only query " + hint);
      };
      auto meshDirections = [&](bool normals, const QString &id) {
        const auto path = viewer_->current_file();
        module_tabs_->setCurrentIndex(9);
        wait(800);
        check(active_part_item() && key(active_part_item()) == id && viewer_->current_file() == path,
              "mesh context " + path + " -> " + viewer_->current_file());
        auto mesh = findChild<QMenu *>("meshMenu");
        auto menu = findChild<QMenu *>("meshOrientation");
        auto action = findChild<QAction *>(normals ? "meshElementNormal" : "meshElementTangent");
        check(menu && menu->menuAction()->isVisible() && action && action->isEnabled() &&
                  !action->icon().isNull(), "mesh orientation menu");
        bool invoked = false;
        const auto hook = connect(action, &QAction::triggered, this, [&] { invoked = true; });
        const auto cleanup = qScopeGuard([&] { disconnect(hook); });
        mesh->popup(mapToGlobal(QPoint(220, 43)));
        mesh->setActiveAction(menu->menuAction());
        wait(720);
        if (!menu->isVisible())
          menu->popup(mesh->mapToGlobal(mesh->actionGeometry(menu->menuAction()).topRight()));
        menu->setActiveAction(action);
        wait(750);
        click(menu, menu->actionGeometry(action).center());
        wait(850);
        auto prompt = findChild<QLabel *>("operationHint");
        qInfo().noquote() << "E07BN mesh" << action->objectName() << invoked << prompt->isVisible()
                          << prompt->text() << module_tabs_->currentIndex() << viewer_->current_file();
        check(invoked && prompt->isVisible() && prompt->text().contains("反向"), "mesh orientation prompt");
      };
      auto planarCamera = [&](bool front) {
        auto r = viewer_->renderer_;
        auto camera = r->GetActiveCamera();
        camera->SetPosition(0., 0., front ? 350. : -350.);
        camera->SetFocalPoint(0., 0., 0.);
        camera->SetViewUp(0., 1., 0.);
        camera->ParallelProjectionOn();
        r->ResetCamera();
        viewer_->render_window_->Render();
        wait(850);
      };
      if (layerPick || layerDrag) {
        const auto path = dir + "/Layers.gmp.yaml";
        check(save_project(path), "prepare layers");
        QByteArray deck =
            "*Node\n1,-48,-23,10\n2,-2,-23,10\n3,-2,23,10\n4,-48,23,10\n"
            "5,-25,-23,10\n6,-2,0,10\n7,-25,33,10\n8,-48,0,10\n"
            "9,-42,-14,0\n10,-10,-14,0\n11,-10,14,0\n12,-42,14,0\n"
            "13,-45,-19,-20\n14,-6,-19,-20\n15,-6,19,-20\n16,-45,19,-20\n"
            "17,13,-18,0\n18,51,-18,0\n19,13,18,0\n"
            "20,10,-22,10\n21,54,-22,10\n22,54,22,10\n23,10,22,10\n"
            "24,10,-22,18\n25,54,-22,18\n26,54,22,18\n27,10,22,18\n"
            "*Element,type=S8R\n21,1,2,3,4,5,6,7,8\n"
            "*Element,type=M3D4\n42,9,10,11,12\n"
            "*Element,type=S4\n10,13,16,15,14\n"
            "*Element,type=M3D3\n70,17,18,19\n"
            "*Element,type=C3D8\n50,20,21,22,23,24,25,26,27\n"
            "*Elset,elset=Stack\n10,21,42\n*Elset,elset=Covered\n50,70\n";
        if (finePick) {
          deck.replace(
              "9,-42,-14,0\n10,-10,-14,0\n11,-10,14,0\n12,-42,14,0\n",
              "9,-42,-14,10\n10,-10,-14,10\n11,-10,14,10\n12,-42,14,10\n");
          deck.insert(
              deck.indexOf("*Element"),
              "28,-1,-15,10\n29,-0.95,-15,10\n30,-0.95,15,10\n31,-1,15,10\n"
              "*Element,type=M3D4\n8,28,29,30,31\n");
          deck += "*Elset,elset=Narrow\n8\n";
        }
        if (mixedProps)
          deck += "*Elset,elset=Skin\n21\n*Elset,elset=Film\n42,70\n"
                  "*Elset,elset=Core\n50\n*Material,name=Alloy\n"
                  "*Elastic\n71000,0.33\n*Density\n2.7e-9\n"
                  "*Material,name=Foil\n*Elastic\n3500,0.3\n"
                  "*Solid Section,elset=Core,material=Alloy\n,\n"
                  "*Shell Section,elset=Skin,material=Alloy\n1.25,7\n"
                  "*Membrane Section,elset=Film,material=Foil\n0.2,\n";
        if (laminate)
          deck.replace("*Shell Section,elset=Skin,material=Alloy\n1.25,7\n",
                       "*Shell Section,elset=Skin,composite,layup=Shield\n"
                       "0.25,,Alloy,0,Outer\n0.5,3,Foil,45,Inner\n");
        if (beforeShell)
          deck += "*Elset,elset=Back\n10\n*Shell "
                  "Section,elset=Back,material=Alloy\n0.625,7\n";
        if (nodalShell) {
          deck.replace("composite,layup=Shield",
                       "composite,layup=Shield,nodal thickness");
          deck += "*Nset,nset=Mid\n5,6,7,8\n*Nodal "
                  "Thickness\n1,1\n4,1.75\nMid,1.125\n*Nodal "
                  "Thickness,generate\n1,4,3,1\n";
        }
        if (byElement) {
          deck.replace("composite,layup=Shield",
                       "composite,layup=Shield,shell thickness=ShellGauge");
          deck += "*Distribution "
                  "Table,name=Scalar\nLENGTH\n*Distribution,name=ShellGauge,"
                  "location=element,table=Scalar\n,0.625\nSkin,1.25\n21,1.75\n";
        }
        if (plyField) {
          deck.replace("0.25,,Alloy,0,Outer", "OuterGauge,,Alloy,0,Outer");
          deck += "*Distribution,name=OuterGauge,location=element,table="
                  "Scalar\n,0.25\nSkin,0.5\n";
        }
        if (rotationField) {
          deck.replace("OuterGauge,,Alloy,0,Outer",
                       "OuterGauge,,Alloy,OuterSpin,Outer");
          deck += "*Distribution "
                  "Table,name=Rotations\nANGLE\n*Distribution,name=OuterSpin,"
                  "location=ELEMENT,table=Rotations\n,0\nSkin,45\n21,-30\n";
        }
        if (plyCsys) {
          deck.replace("composite,layup=Shield",
                       "composite,layup=Shield,orientation=panel");
          deck.replace("0.25,,Alloy,0,Outer", "0.25,,Alloy,Warp,Outer");
          deck +=
              "*Orientation,name=Panel,system=RECTANGULAR\n1,0,0,0,1,0\n3,5\n"
              "*Orientation,name=Warp,definition=coordinates\n1,1,0,-1,1,0\n3,"
              "15\n";
        }
        if (polarPly)
          deck.replace("*Orientation,name=Warp,definition=coordinates\n1,1,0,-"
                       "1,1,0\n3,15\n",
                       "*Orientation,name=Warp,system=cylindrical\n-35,5,0,-35,"
                       "5,20\n3,15\n");
        const auto batchName = pickPly         ? "E07CC"
                               : polarPly      ? "E07CB"
                               : plyCsys       ? "E07CA"
                               : rotationField ? "E07BZ"
                               : plyField      ? "E07BY"
                               : byElement     ? "E07BX"
                               : nodalShell    ? "E07BW"
                               : beforeShell   ? "E07BV"
                               : laminate      ? "E07BU"
                               : mixedProps    ? "E07BT"
                               : finePick      ? "E07BS"
                                               : "E07BR";
        const auto fileName = QString(rotationField ? "Rotations.inp"
                                      : plyField    ? "LayersField.inp"
                                      : byElement   ? "Gauge.inp"
                                      : nodalShell  ? "Taper.inp"
                                      : beforeShell ? "Before.inp"
                                      : pickPly     ? "PickPly.inp"
                                      : polarPly    ? "PolarPly.inp"
                                      : plyCsys     ? "PlyAxes.inp"
                                      : laminate    ? "StackTest.inp"
                                      : mixedProps  ? "LaminateTest.inp"
                                      : finePick    ? "Proximity.inp"
                                                    : "Layers.inp");
        QFile input(dir + "/" + fileName);
        check(input.open(QIODevice::WriteOnly) &&
                  input.write(deck) == deck.size(),
              "write Layers");
        input.close();
        mark(rotationField ? "导入外层旋转角和两份厚度分布"
             : plyField    ? "导入外层分布和截面总厚度分布"
             : byElement   ? "导入具名单元厚度场，检查集合与单元覆盖"
             : nodalShell  ? "导入节点集与插值定义的变厚度壳"
             : beforeShell ? "导入复合壳与均质壳，比较两种积分时机"
             : polarPly    ? "导入带柱面外层的复合壳"
             : plyCsys     ? "导入带铺层基准与单层命名方向的复合壳"
             : laminate    ? "导入两层复合壳与相邻实体、膜单元"
             : mixedProps  ? "导入含实体、壳和膜截面的独立网格"
             : narrowPick  ? "导入含窄膜的试样，宽度为 0.05 个模型单位"
             : equalDepth  ? "导入两片等深壳膜和一片后层壳"
             : layerPick   ? "导入三层重叠壳膜和被实体遮住的三角膜"
                           : "打开同一份混合网格，进入单元法向指派");
        findChild<QAction *>("importModel")->trigger();
        wait(700);
        auto fileDialog =
            qobject_cast<QFileDialog *>(widget("modelFileDialog"));
        fileDialog->setDirectory(dir);
        field("fileNameEdit", fileName);
        wait(890);
        check(QMetaObject::invokeMethod(fileDialog, "accept"), "import");
        wait(790);
        if (mixedProps) {
          mark(beforeShell ? "核对四组指派和源单位，五个单元都已指派"
                           : "核对三类指派和一个未指派单元，选择源单位");
          auto report = qobject_cast<QPlainTextEdit *>(widget("inpModelReport"))
                            ->toPlainText();
          if (plyCsys)
            check(report.contains("铺层方向 Panel") &&
                      report.contains("层 Outer 方向 Warp（轴 3，15°）") &&
                      (!polarPly || report.contains("15°） · 柱面")),
                  report);
          if (rotationField)
            check(report.contains("层 Outer 旋转角场 OuterSpin（默认 0°）"),
                  report);
          if (plyField)
            check(report.contains("层 Outer 厚度场 OuterGauge（默认 0.25）"),
                  report);
          if (byElement)
            check(report.contains(
                      "单元分布 ShellGauge · 默认 0.625 · 覆盖 1 个单元"),
                  report);
          if (nodalShell)
            check(report.contains("节点厚度 1～1.75（8 个节点）"), report);
          check(report.contains(beforeShell ? "0 个未指派" : "1 个未指派") &&
                    report.contains("壳截面 Skin") &&
                    report.contains("膜截面 Film") &&
                    (laminate ? report.contains("2 层 · 辛普森")
                              : report.contains("辛普森 7 点")) &&
                    report.contains("实体截面 Core"),
                "section preview " + report);
          select("inpModelE", 2);
          select("inpModelRho", 2);
          wait(1400);
        }
        button("inpModelOk");
        wait(900);
        auto part = [&] { return find_root_item("Parts")->child(0); };
        auto mesh = [&] { return find_root_item("Mesh")->child(0); };
        check(part() && mesh() &&
                  mesh_snapshot_.element_count == (finePick ? 6 : 5),
              "Layers import");
        const auto original = mesh_snapshot_.mesh_sha256;
        model_tree_->setCurrentItem(part());
        module_tabs_->setCurrentIndex(2);
        wait(640);
        auto section = [&](QString name) {
          auto root = find_root_item("Sections");
          for (int i = 0; i < root->childCount(); ++i)
            if (root->child(i)->text(0).compare(name, Qt::CaseInsensitive) == 0)
              return root->child(i);
          throw std::runtime_error(("section missing " + name).toStdString());
        };
        auto verifySections = [&](double size, int points) {
          auto skin = rpcFields("Sections", key(section("Skin")));
          auto film = rpcFields("Sections", key(section("Film")));
          auto core = rpcFields("Sections", key(section("Core")));
          qInfo().noquote() << batchName << "Sections" << skin << film << core;
          if (beforeShell) {
            auto back = rpcFields("Sections", key(section("Back")));
            qInfo().noquote() << batchName << "Back" << back;
            auto plies = skin["plies"].toArray();
            bool pre = points == 9;
            if (byElement) {
              const auto field = skin.value("element_thickness").toObject();
              const auto sheet = film.value("element_thickness").toObject();
              auto overrides = field.value("overrides").toObject();
              check(field["name"] == "ShellGauge" &&
                        field["default"].toDouble() == (pre ? .875 : .625) &&
                        overrides.size() == 1 &&
                        overrides.value("21").toDouble() ==
                            (pre ? 2.25 : 1.75) &&
                        !skin.contains("nodal_thickness") &&
                        !back.contains("nodal_thickness") &&
                        !film.contains("nodal_thickness"),
                    "element field");
              if (pre) {
                const auto filmValues = sheet["overrides"].toObject();
                check(back.value("element_thickness").toObject() == field &&
                          sheet["name"] == "FoilGauge" &&
                          sheet["default"].toDouble() == .2 &&
                          filmValues.size() == 1 &&
                          filmValues["42"].toDouble() == .3 &&
                          !filmValues.contains("70"),
                      "shared and distinct fields");
              } else
                check(!back.contains("element_thickness") && sheet.empty(),
                      "initial uniform");
            }
            if (nodalShell) {
              auto field = skin["nodal_thickness"].toObject();
              auto other = back.value("nodal_thickness").toObject();
              check(field.size() == 8 && field["2"].toDouble() == 1.25 &&
                        field["3"].toDouble() == 1.5 &&
                        field["7"].toDouble() == (pre ? 2.25 : 1.125) &&
                        field["8"].toDouble() == 1.125 &&
                        (!pre ? !back.contains("nodal_thickness")
                              : (other.size() == 4 &&
                                 other["14"].toDouble() == .875 &&
                                 other["15"].toDouble() == .625)) &&
                        !film.contains("nodal_thickness"),
                    "nodal section properties");
            }
            check(plies.size() == 2 && skin["layup"] == "Shield" &&
                      skin["thickness"].toDouble() ==
                          (pre && !plyField ? 1.5 : .75) &&
                      skin["symmetric"].toBool() == (pre && !plyField) &&
                      back["block"] == "BACK" &&
                      back["thickness"].toDouble() == .625 &&
                      back["material"] == "Alloy",
                  "general properties");
            if (pre) {
              for (auto data : {skin, back})
                check(data["integration_method"] == "BEFORE_ANALYSIS" &&
                          !data.contains("section_integration") &&
                          !data.contains("integration_points"),
                      "stale method fields");
              check(skin["idealization"] == "SMEAR_ALL_LAYERS" &&
                        back["idealization"] == "BENDING",
                    "idealization");
            } else
              check(back["integration_points"].toInt() == 7, "initial seven");
            int layerIndex = 0;
            for (auto p : plies) {
              auto layer = p.toObject();
              if (plyField) {
                const auto f = layer.value("element_thickness").toObject();
                if (layerIndex == 0 || pre)
                  check(
                      f["name"] == (layerIndex ? "InnerGauge" : "OuterGauge") &&
                          f["default"].toDouble() == (layerIndex ? .5 : .25) &&
                          f["overrides"].toObject().value("21").toDouble() ==
                              (layerIndex ? .25 : .5) &&
                          f["default"] == layer["thickness"],
                      "per-ply distribution");
                else
                  check(f.isEmpty(), "initial inner layer uniform");
                if (rotationField) {
                  const auto angle = layer.value("element_angle").toObject();
                  if (layerIndex == 0 || pre)
                    check(angle["name"] ==
                                  (layerIndex ? "InnerSpin" : "OuterSpin") &&
                              angle["quantity"] == "ANGLE" &&
                              angle["default"] == layer["angle"] &&
                              angle["overrides"]
                                      .toObject()
                                      .value("21")
                                      .toDouble() ==
                                  (layerIndex ? -62.5 : -30.),
                          "rotation values");
                  else
                    check(angle.isEmpty(), "uniform rotation");
                }
              }
              check((pre ? !layer.contains("integration_points")
                         : layer["integration_points"].toInt() == 3) &&
                        layer["material"] == (layerIndex ? "Foil" : "Alloy") &&
                        layer["name"] == (layerIndex ? "Inner" : "Outer") &&
                        layer["angle"].toDouble() ==
                            (layerIndex ? (rotationField && pre ? 12.5 : 45.)
                                        : 0.),
                    "layer fields");
              ++layerIndex;
            }
          } else if (laminate) {
            auto plies = skin["plies"].toArray();
            const bool edited = points == 9;
            check(plies.size() == (edited ? 3 : 2) &&
                      skin["layup"] == "Shield" &&
                      skin["symmetric"].toVariant().toBool() == edited &&
                      skin["section_integration"] ==
                          (edited ? "GAUSS" : "SIMPSON") &&
                      skin["thickness"].toVariant().toDouble() ==
                          (edited ? 1.75 : .75),
                  "stack");
            if (plyCsys) {
              auto base = skin["orientation"].toObject();
              auto outer = plies.at(0).toObject()["orientation"].toObject();
              auto inner = plies.at(1).toObject()["orientation"].toObject();
              check(base["name"] == "Panel" &&
                        base["normal_axis"].toInt() == 3 &&
                        base["rotation"].toDouble() == 5 &&
                        outer["name"] == "Warp" &&
                        outer["rotation"].toDouble() == 15,
                    "base and outer direction");
              if (polarPly) {
                check(outer["system"] == "CYLINDRICAL" &&
                          outer["points"].toArray() ==
                              QJsonArray{-35, 5, 0, -35, 5, 20},
                      "cylindrical frame");
                if (edited)
                  check(inner["system"] == "SPHERICAL", "spherical frame");
              }
              if (edited)
                check(inner["name"] == "Weft" &&
                          inner["points"].toArray() ==
                              (polarPly ? QJsonArray{-28, 1, 10, -28, 0, 10}
                                        : QJsonArray{11, 1, 0, 10, 1, 1, 10, 1,
                                                     0}) &&
                          inner["normal_axis"].toInt() == 2 &&
                          inner["rotation"].toDouble() == -20 &&
                          !plies.at(2).toObject().contains("orientation"),
                      "independent override and relative ply");
              else
                check(inner.empty(), "initial relative angle");
            }
            int i = 0;
            for (auto p : plies) {
              auto layer = p.toObject();
              check(layer["material"] == (i == 1 ? "Foil" : "Alloy") &&
                        layer["thickness"].toVariant().toDouble() ==
                            (i == 0   ? .25
                             : i == 1 ? .5
                                      : .125) &&
                        layer["angle"].toVariant().toDouble() ==
                            (i == 0   ? (plyCsys ? 15 : 0)
                             : i == 1 ? (edited && plyCsys ? -20 : 45)
                                      : -45) &&
                        layer["integration_points"].toVariant().toInt() ==
                            (edited ? (i == 2 ? 4 : 2) : 3) &&
                        layer["name"] == (i == 0   ? "Outer"
                                          : i == 1 ? "Inner"
                                                   : "Bond"),
                    "ply");
              ++i;
            }
          } else
            check(skin["material"] == "Alloy" &&
                      skin["thickness"].toVariant().toDouble() == size &&
                      skin["integration_points"].toVariant().toInt() == points,
                  "homogeneous");
          check(skin["type"] == "ShellSection" && skin["block"] == "SKIN" &&
                    film["type"] == "MembraneSection" &&
                    film["material"] == "Foil" && film["block"] == "FILM" &&
                    film["thickness"].toVariant().toDouble() == .2 &&
                    core["type"] == "SolidSection" && core["block"] == "CORE" &&
                    core["material"] == "Alloy",
                "section readback");
          for (auto name :
               {"SKIN", "FILM", "CORE", beforeShell ? "BACK" : "UNASSIGNED"}) {
            auto g = mesh_snapshot_.group(name);
            check(g.dim == (g.name == "CORE" ? 3 : 2) &&
                      g.element_count == (g.name == "FILM" ? 2 : 1),
                  "group dimension or count " + g.name);
          }
        };
        auto checkMaterialAxes = [&](bool reversed) {
          mark(reversed ? "反转后核对外层，第二方向反号"
                        : "选择二十一号单元，核对柱面外层材料方向");
          select("stackThicknessNode", 1);
          check(combo("stackThicknessNode")
                    ->currentText()
                    .contains("单元 21 · 总厚度 1.75"),
                "symmetric height");
          auto stack = qobject_cast<QTableWidget *>(widget("plyStack"));
          auto inspect = [&](int row, QString first, QString second) {
            auto cell = stack->item(row, 0);
            stack->scrollToItem(cell);
            wait(230);
            click(stack->viewport(), stack->visualItemRect(cell).center());
            wait(830);
            auto axes =
                qobject_cast<QLabel *>(widget("plyMaterialAxes"))->text();
            qInfo().noquote() << "E07CB axes" << (reversed ? "after" : "before")
                              << axes.simplified();
            check(axes.startsWith(cell->text()) &&
                      axes.contains("单元 21 中心 (-25, 5, 10)") &&
                      axes.contains("方向 1 (" + first + ", 0.0000)") &&
                      axes.contains("方向 2 (" + second + ", 0.0000)"),
                  "projected axes " + axes);
            wait(900);
          };
          inspect(5, "0.9659, 0.2588",
                  reversed ? "0.2588, -0.9659" : "-0.2588, 0.9659");
          mark(reversed ? "重导后检查球面层的两条材料轴"
                        : "检查球面内层，第二轴为环向");
          // Axis 3 = radial (0.6, 0.8, 0) cross circumferential (+Z).
          // Rotate (0.8, -0.6, 0) by -20 degrees about axis 2.
          inspect(4, "0.5465, -0.8374",
                  reversed ? "-0.8374, -0.5465" : "0.8374, 0.5465");
          mark(reversed ? "反向法向下，相对角变换后为五十度"
                        : "相对铺层基准转负四十五度，合成负四十度");
          inspect(3, reversed ? "0.6428, 0.7660" : "0.7660, -0.6428",
                  reversed ? "0.7660, -0.6428" : "0.6428, 0.7660");
        };
        if (mixedProps) {
          verifySections(1.25, 7);
          mark("在属性模块选择壳截面，打开编辑窗口");
          model_tree_->setCurrentItem(section("Skin"));
          findChild<QAction *>("editSection")->trigger();
          wait(1200);
          if (beforeShell) {
            auto t = qobject_cast<QTableWidget *>(widget("plyTable"));
            auto rev = model_session_.revision();
            check(t && !t->isColumnHidden(3), "during points");
            if (plyField) {
              auto context = [&](int row, int col = 1) {
                auto at = t->visualItemRect(t->item(row, col)).center();
                QTimer::singleShot(record ? 830 : 30, this, [&] {
                  auto menu =
                      qobject_cast<QMenu *>(QApplication::activePopupWidget());
                  if (!menu)
                    return;
                  auto action = menu->findChild<QAction *>(
                      col == 2 ? "editPlyAngle" : "editPlyThickness");
                  if (!action) {
                    menu->close();
                    return;
                  }
                  click(menu, menu->actionGeometry(action).center());
                });
                QContextMenuEvent event(QContextMenuEvent::Mouse, at,
                                        t->viewport()->mapToGlobal(at));
                QApplication::sendEvent(t->viewport(), &event);
                wait(700);
              };
              mark("右键外层厚度，打开编辑厚度");
              check(!widget("plySymmetric")->isEnabled() &&
                        t->item(0, 1)->text() == "OuterGauge (D)",
                    "distributed layer prevents symmetry");
              context(0);
              check(combo("plyFieldPicker")->currentData() == "OUTERGAUGE",
                    "outer distribution");
              mark("临时改成指定值，取消后保留外层分布");
              button("plySpecifyValue");
              field("plyUniformThickness", "0.8");
              wait(850);
              button("plyThicknessCancel");
              check(t->item(0, 1)->text() == "OuterGauge (D)" &&
                        model_session_.revision() == rev,
                    "cancel ply edit");
              mark("右键内层厚度，从指定值切换为分布");
              context(1);
              button("plyDistribution");
              wait(700);
              mark("创建 InnerGauge，默认厚度保留 0.5");
              button("plyFieldEdit");
              field("elementFieldName", "InnerGauge");
              check(
                  qobject_cast<QLineEdit *>(widget("elementDefault"))->text() ==
                      "0.5",
                  "new field default");
              wait(970);
              mark("二十一号单元的内层改为 0.25，确认两级对话框");
              auto data =
                  qobject_cast<QTableWidget *>(widget("elementThicknessData"));
              check(data && data->rowCount() == 1 &&
                        data->item(0, 0)->text() == "21",
                    "local element label");
              data->item(0, 1)->setText("0.25");
              wait(730);
              button("thicknessFieldOk");
              wait(750);
              button("plyThicknessOk");
              wait(890);
              check(t->item(1, 1)->text() == "InnerGauge (D)" &&
                        !widget("plySymmetric")->isEnabled() &&
                        combo("elementFieldPicker")->currentData() ==
                            "SHELLGAUGE" &&
                        model_session_.revision() == rev,
                    "separate drafts");
              if (rotationField) {
                mark("右键外层旋转角，核对离散场列表");
                context(0, 2);
                auto choices = combo("plyFieldPicker");
                check(choices->count() == 2 &&
                          choices->currentData() == "OUTERSPIN" &&
                          choices->findData("OUTERGAUGE") == -1,
                      "angle picker");
                mark("试选九十度，取消后保留原场");
                button("plyAngle90");
                wait(800);
                button("plyAngleCancel");
                check(t->item(0, 2)->text() == "OuterSpin (D)", "angle cancel");
                mark("编辑内层旋转角，预设负四十五度");
                context(1, 2);
                button("plyAngle-45");
                wait(780);
                button("plyAngleOk");
                check(t->item(1, 2)->text() == "-45", "preset");
                mark("选择均匀，输入十二点五度");
                context(1, 2);
                button("plySpecifyValue");
                field("plyUniformAngle", "12.5");
                wait(860);
                button("plyAngleOk");
                check(t->item(1, 2)->text() == "12.5", "uniform angle");
                mark("新建内层离散场，沿用均匀角作为默认值");
                context(1, 2);
                button("plyDistribution");
                button("plyFieldEdit");
                field("elementFieldName", "InnerSpin");
                check(qobject_cast<QLineEdit *>(widget("elementDefault"))
                              ->text() == "12.5",
                      "angle default");
                wait(850);
                mark("输入非法角度，确认后定位错误单元");
                auto angles =
                    qobject_cast<QTableWidget *>(widget("elementAngleData"));
                check(angles && angles->rowCount() == 1 &&
                          angles->item(0, 0)->text() == "21",
                      "angle domain");
                angles->item(0, 1)->setText("oops");
                button("thicknessFieldOk");
                check(angles->currentColumn() == 1 &&
                          qobject_cast<QLabel *>(widget("nodalThicknessError"))
                              ->text()
                              .contains("单元 21"),
                      "angle validation");
                wait(1150);
                mark("改成负六十二点五度，确认后检查两列场名");
                angles->item(0, 1)->setText("-62.5");
                wait(850);
                button("thicknessFieldOk");
                wait(760);
                button("plyAngleOk");
                check(t->item(1, 2)->text() == "InnerSpin (D)" &&
                          t->item(1, 1)->text() == "InnerGauge (D)" &&
                          combo("elementFieldPicker")->findData("INNERSPIN") ==
                              -1 &&
                          model_session_.revision() == rev,
                      "angle draft isolation");
                wait(920);
              }
            }
            if (byElement) {
              mark("编辑 ShellGauge，核对二十一号单元最后一次赋值");
              check(combo("thicknessDistribution")->currentIndex() == 1 &&
                        combo("elementFieldPicker")->currentData() ==
                            "SHELLGAUGE",
                    "field picker");
              button("editThicknessField");
              auto data =
                  qobject_cast<QTableWidget *>(widget("elementThicknessData"));
              check(data && data->rowCount() == 1 &&
                        data->item(0, 0)->text() == "21" &&
                        data->item(0, 1)->text() == "1.75",
                    "override order");
              wait(1050);
              mark("清空默认厚度，确认时定位必填项");
              field("elementDefault", "");
              button("thicknessFieldOk");
              check(model_session_.revision() == rev &&
                        qobject_cast<QLabel *>(widget("nodalThicknessError"))
                            ->text()
                            .contains("默认厚度"),
                    "default missing");
              wait(970);
              mark("恢复默认值，单元二十一改为 2.25");
              field("elementDefault", "0.625");
              data->item(0, 1)->setText("2.25");
              wait(1100);
              button("thicknessFieldOk");
              wait(600);
              check(model_session_.revision() == rev, "draft changed project");
            }
            if (nodalShell) {
              mark("编辑节点离散场，核对插值和四个中间节点");
              check(combo("thicknessDistribution")->currentIndex() == 2,
                    "nodal mode");
              button("editThicknessField");
              auto data =
                  qobject_cast<QTableWidget *>(widget("nodalThicknessData"));
              check(data && data->rowCount() == 8 &&
                        data->item(6, 0)->text() == "7" &&
                        data->item(6, 1)->text() == "1.125",
                    "nodal rows");
              wait(970);
              mark("把七号节点厚度改为负值，检查错误定位");
              data->item(6, 1)->setText("-1");
              button("thicknessFieldOk");
              check(data->currentRow() == 6 &&
                        model_session_.revision() == rev &&
                        qobject_cast<QLabel *>(widget("nodalThicknessError"))
                            ->text()
                            .contains("节点 7"),
                    "negative thickness");
              wait(950);
              mark("改为 2.25，确认离散场，暂不提交截面");
              data->item(6, 1)->setText("2.25");
              wait(760);
              button("thicknessFieldOk");
              check(model_session_.revision() == rev, "premature field commit");
              wait(720);
            }
            mark("选择分析前，积分点列隐藏，复合壳有四种理想化");
            button("shellBefore");
            auto opts = combo("shellIdealization");
            check(t->isColumnHidden(3) && opts->count() == 4 &&
                      opts->currentData() == "NO_IDEALIZATION",
                  "composite options");
            select("shellIdealization", 1);
            wait(850);
            mark("临时切回分析过程中，检查两层积分点都恢复");
            button("shellDuring");
            check(!t->isColumnHidden(3) && !opts->isVisible() &&
                      t->item(0, 3)->text() == "3" &&
                      t->item(1, 3)->text() == "3",
                  "restore rule");
            wait(1080);
            mark(plyField     ? "按两层局部比例缩放，核对单元二十一的分界"
                 : byElement  ? "启用对称，查看二十一号单元的四层厚度"
                 : nodalShell ? "启用对称，检查七号节点的四层实际厚度"
                              : "回到分析前，保留铺层均化，启用对称并确定");
            button("shellBefore");
            check(opts->currentData() == "SMEAR_ALL_LAYERS", "draft ideal");
            if (!plyField)
              button("plySymmetric");
            wait(1010);
            if (nodalShell || byElement) {
              auto tabs =
                  qobject_cast<QTabWidget *>(widget("compositeShellTabs"));
              auto bar = tabs->tabBar();
              click(bar, bar->tabRect(1).center());
              wait(780);
              if (rotationField) {
                auto base = qobject_cast<QTableWidget *>(widget("plyStack"));
                check(base && base->rowCount() == 2 &&
                          base->item(0, 2)->text() == "12.5" &&
                          base->item(1, 2)->text() == "0",
                      "default rotations");
                mark("单元二十一的两层角度分别为负三十和负六十二点五度");
              }
              select("stackThicknessNode", byElement ? 1 : 7);
              if (byElement)
                check(combo("stackThicknessNode")
                          ->currentText()
                          .contains("单元 21"),
                      "stack element label");
              auto view = qobject_cast<QTableWidget *>(widget("plyStack"));
              if (plyField) {
                check(view && view->rowCount() == 2 &&
                          view->item(0, 4)->text() == "1.125" &&
                          view->item(0, 3)->text() == "0.375" &&
                          view->item(1, 4)->text() == "0.375" &&
                          view->item(1, 3)->text() == "-1.125" &&
                          view->item(0, 0)->text().contains("InnerGauge"),
                      "local distribution ratio");
                if (rotationField) {
                  check(view->item(1, 2)->text() == "-30" &&
                            view->item(0, 2)->text() == "-62.5",
                        "local rotations");
                  qInfo("E07BZ preview element=21 bottom=-1.125 "
                        "interface=0.375 top=1.125 outer=-30 inner=-62.5");
                  wait(1500);
                }
                qInfo("E07BY preview element=21 bottom=-1.125 interface=0.375 "
                      "top=1.125");
              } else
                check(view && view->rowCount() == 4 &&
                          view->item(0, 4)->text() == "1.125" &&
                          view->item(0, 3)->text() == "0.75" &&
                          view->item(1, 3)->text() == "0" &&
                          view->item(2, 3)->text() == "-0.75" &&
                          view->item(3, 3)->text() == "-1.125",
                      "local layer scaling");
              wait(1250);
            }
            button("sectionOk");
            wait(680);
            check(model_session_.revision() == rev + 1, "composite commit");
            mark("编辑背面均质壳，查看原来的七个积分点");
            model_tree_->setCurrentItem(section("Back"));
            findChild<QAction *>("editSection")->trigger();
            wait(950);
            auto n = qobject_cast<QLineEdit *>(widget("sectionPoints"));
            check(n && n->text() == "7", "original back");
            if (byElement) {
              mark("均质壳选择单元分布，复用 ShellGauge");
              select("thicknessDistribution", 1);
              select("elementFieldPicker",
                     combo("elementFieldPicker")->findData("SHELLGAUGE"));
              check(combo("elementFieldPicker")->currentData() == "SHELLGAUGE",
                    "shared field");
              wait(720);
              mark("十号单元留空，默认厚度改为 0.875");
              button("editThicknessField");
              auto data =
                  qobject_cast<QTableWidget *>(widget("elementThicknessData"));
              check(data->rowCount() == 2 && data->item(0, 0)->text() == "10" &&
                        data->item(0, 1)->text().isEmpty() &&
                        data->item(1, 1)->text() == "2.25",
                    "inherit and preserve");
              field("elementDefault", "0.875");
              wait(1210);
              button("thicknessFieldOk");
              wait(620);
            }
            if (nodalShell) {
              mark("均质壳从均匀切到节点分布，创建离散场");
              select("thicknessDistribution", 2);
              button("editThicknessField");
              auto data =
                  qobject_cast<QTableWidget *>(widget("nodalThicknessData"));
              check(data && data->rowCount() == 4 &&
                        data->item(1, 0)->text() == "14" &&
                        data->item(1, 1)->text() == "0.625",
                    "uniform to field");
              wait(880);
              mark("把十四号节点改为 0.875，另外三点不变");
              data->item(1, 1)->setText("0.875");
              wait(900);
              button("thicknessFieldOk");
              wait(640);
            }
            mark("选择分析前，均质壳不提供铺层均化");
            button("shellBefore");
            opts = combo("shellIdealization");
            check(opts->count() == 3 &&
                      opts->findData("SMEAR_ALL_LAYERS") < 0 && !n->isVisible(),
                  "homogeneous choices");
            select("shellIdealization", 1);
            wait(800);
            mark("从仅膜改成仅弯曲，保留厚度和材料");
            select("shellIdealization", 2);
            wait(790);
            button("sectionOk");
            wait(690);
            check(model_session_.revision() == rev + 2, "back commit");
            if (byElement) {
              mark("编辑膜截面，选择单元分布并创建独立离散场");
              model_tree_->setCurrentItem(section("Film"));
              findChild<QAction *>("editSection")->trigger();
              wait(800);
              select("thicknessDistribution", 1);
              button("editThicknessField");
              wait(730);
              mark("命名 FoilGauge，默认厚度保留 0.2");
              field("elementFieldName", "FoilGauge");
              auto data =
                  qobject_cast<QTableWidget *>(widget("elementThicknessData"));
              check(data->rowCount() == 2 && data->item(0, 0)->text() == "42" &&
                        data->item(1, 0)->text() == "70" &&
                        qobject_cast<QLineEdit *>(widget("elementDefault"))
                                ->text() == "0.2",
                    "membrane field");
              wait(1000);
              mark("四十二号改为 0.3，七十号继承默认值");
              data->item(0, 1)->setText("0.3");
              wait(900);
              button("thicknessFieldOk");
              wait(740);
              button("sectionOk");
              wait(910);
              check(model_session_.revision() == rev + 3, "membrane commit");
            }
          } else if (laminate) {
            auto revision = model_session_.revision();
            auto t = qobject_cast<QTableWidget *>(widget("plyTable"));
            check(t && t->rowCount() == 2 && t->item(0, 3)->text() == "3",
                  "initial plies");
            if (plyCsys) {
              auto context = [&](int row, QString id) {
                auto at = t->visualItemRect(t->item(row, 5)).center();
                QTimer::singleShot(record ? 840 : 30, this, [&, id] {
                  auto menu =
                      qobject_cast<QMenu *>(QApplication::activePopupWidget());
                  if (!menu)
                    return;
                  auto action = menu->findChild<QAction *>(id);
                  if (!action) {
                    menu->close();
                    return;
                  }
                  click(menu, menu->actionGeometry(action).center());
                });
                QContextMenuEvent e(QContextMenuEvent::Mouse, at,
                                    t->viewport()->mapToGlobal(at));
                QApplication::sendEvent(t->viewport(), &e);
                wait(700);
              };
              if (pickPly) {
                auto originAt = [&](double x, double y) {
                  auto r = viewer_->renderer_;
                  r->SetWorldPoint(x, y, 0., 1.);
                  r->WorldToDisplay();
                  auto q = r->GetDisplayPoint();
                  auto size = viewer_->render_window_->GetSize();
                  return QPoint(qRound(q[0] * surface->width() / size[0]),
                                qRound((size[1] - 1 - q[1]) *
                                       surface->height() / size[1]));
                };
                auto selectFrame = [&](double x, double y) {
                  auto pt = originAt(x, y);
                  mouse(surface, pt, QEvent::MouseMove, Qt::NoButton,
                        Qt::NoButton);
                  wait(940);
                  click(surface, pt);
                  wait(900);
                };
                auto rotation = [&] {
                  return qobject_cast<QLineEdit *>(widget("plyCsysRotation"))
                      ->text();
                };
                auto pickName = [&](QString name) {
                  auto names = visibleList("plyFrameNames");
                  check(names->count() == (name == "Warp" ? 2 : 3),
                        "candidate filtering");
                  qInfo().noquote()
                      << "E07CC prompt candidates" << names->count() << name;
                  auto found =
                      names->findItems(name + " · ", Qt::MatchStartsWith);
                  check(found.size() == 1, "datum list " + name);
                  click(names->viewport(),
                        names->visualItemRect(found.front()).center());
                  wait(1000);
                  button("plyFrameListOk");
                  wait(780);
                  check(combo("plyCsysSource")->currentText() == name,
                        "named selection " + name);
                };
                mark("从铺层基准进入视口，定位两个坐标系");
                planarCamera(true);
                button("layupCsys");
                field("plyCsysRotation", "23.5");
                button("pickPlyCsys");
                wait(1080);
                mark("点击空白，检查提示且保持拾取");
                click(surface, QPoint(22, 42));
                wait(1060);
                check(findChild<QLabel *>("operationHint")
                          ->text()
                          .contains("未选中"),
                      "missed hit");
                mark("按 Esc 回到原对话框，保留未确认角度");
                QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
                QApplication::sendEvent(surface, &esc);
                wait(1250);
                check(rotation() == "23.5" &&
                          combo("plyCsysSource")->currentText() == "Panel",
                      "draft on escape");
                button("plyCsysCancel");
                mark("右键外层编辑坐标系，单击直角坐标系原点");
                context(0, "editPlyCsys");
                button("pickPlyCsys");
                wait(900);
                selectFrame(0, 0);
                check(combo("plyCsysSource")->currentText() == "Panel" &&
                          rotation() == "15" &&
                          !widget("plyCsysRotation")->isEnabled(),
                      "CSYS retains angle");
                mark("只改坐标系时角度不变，取消后检查外层");
                wait(1060);
                button("plyCsysCancel");
                check(t->item(0, 5)->text() == "Warp · 3" &&
                          t->item(0, 2)->text() == "15",
                      "cancel outer");
                mark("右键内层编辑方向，选择柱面坐标系");
                context(1, "editPlyOrientation");
                button("pickPlyCsys");
                wait(830);
                selectFrame(-35, 5);
                check(combo("plyCsysSource")->currentText() == "Warp" &&
                          rotation() == "15" &&
                          combo("plyCsysAxis")->currentIndex() == 2,
                      "picked Warp");
                mark("核对轴向定义，单改内层角度建立独立副本");
                field("plyCsysRotation", "-30");
                wait(1040);
                button("plyCsysOk");
                wait(750);
                check(t->item(1, 5)->text() == "PlyCSYS-1 · 3" &&
                          t->item(1, 2)->text() == "-30" &&
                          t->item(0, 2)->text() == "15",
                      "angle isolation");
                mark("基准坐标系列表中取消，返回视口");
                context(1, "editPlyOrientation");
                button("pickPlyCsys");
                wait(860);
                button("plyFrameList");
                wait(1000);
                button("plyFrameListCancel");
                wait(850);
                check(widget("plyFrameList")->isVisible(),
                      "back from datum list");
                mark("单击重合的轴，从列表选择原始方向");
                selectFrame(-35, 5);
                pickName("Warp");
                check(rotation() == "15", "original angle");
                mark("提示区按名称直接选择副本，核对负三十度");
                button("pickPlyCsys");
                wait(900);
                button("plyFrameList");
                wait(760);
                pickName("PlyCSYS-1");
                check(rotation() == "-30", "picked copy");
                mark("取消拾取，确认截面提交前版本保持不变");
                button("pickPlyCsys");
                wait(870);
                button("opCancel");
                wait(810);
                check(rotation() == "-30" &&
                          model_session_.revision() == revision,
                      "draft revision");
                button("plyCsysOk");
                mark("提交一次，检查独立方向和原始网格");
                button("sectionOk");
                wait(1210);
                check(model_session_.revision() == revision + 1,
                      "section not committed");
                auto readFrames = [&] {
                  auto skin = rpcFields("Sections", key(section("Skin")));
                  auto plies = skin["plies"].toArray();
                  auto outer =
                      plies.at(0).toObject().value("orientation").toObject();
                  auto inner =
                      plies.at(1).toObject().value("orientation").toObject();
                  check(skin["orientation"].toObject()["name"] == "Panel" &&
                            skin["orientation"]
                                    .toObject()["rotation"]
                                    .toDouble() == 5 &&
                            outer["name"] == "Warp" &&
                            outer["rotation"].toDouble() == 15 &&
                            inner["name"] == "PlyCSYS-1" &&
                            inner["rotation"].toDouble() == -30 &&
                            inner["normal_axis"].toInt() == 3 &&
                            inner["system"] == "CYLINDRICAL" &&
                            inner["points"] == outer["points"] &&
                            mesh_snapshot_.mesh_sha256 == original,
                        "frame roundtrip");
                  qInfo().noquote() << "E07CC committed" << skin;
                  qInfo().noquote() << "E07CC mesh" << original;
                };
                readFrames();
                mark("保存重开，核对基准和两个独立方向");
                check(save_project(path) && load_project(path),
                      "reopen ply selection");
                wait(1340);
                readFrames();
                mark("导出当前截面，检查各层引用及三张方向卡");
                findChild<QAction *>("exportPart")->trigger();
                wait(770);
                select("exchangeKind", 4);
                select("exchangeSource",
                       combo("exchangeSource")->findText(mesh()->text(0)));
                button("exportAssignedInp");
                field("exchangePath", dir + "/changed.inp");
                wait(760);
                button("exportFile");
                wait(910);
                QFile out(dir + "/changed.inp");
                check(out.open(QIODevice::ReadOnly), "missing export");
                auto bytes = out.readAll();
                check(bytes.count("*Orientation,") == 3 &&
                          bytes.contains("0.5, 3, Foil, PlyCSYS-1, Inner") &&
                          bytes.contains("0.25, 3, Alloy, Warp, Outer"),
                      "exported frames " + QString::fromUtf8(bytes.right(460)));
                mcpCheck();
                qInfo("E07CC PASS viewport and list, ambiguity, cancellation, "
                      "isolation, save, reopen and export");
                qInfo("part_ui_e07_ply_pick PASS");
                return;
              }
              mark("打开铺层方向，核对基准坐标系和五度附加旋转");
              button("layupCsys");
              check(combo("plyCsysSource")->currentData() == "PANEL" &&
                        combo("plyCsysAxis")->currentIndex() == 2 &&
                        qobject_cast<QLineEdit *>(widget("plyCsysRotation"))
                                ->text() == "5",
                    "layup frame");
              wait(1050);
              button("plyCsysCancel");
              mark("右键外层编辑坐标系，试换法向轴后取消");
              context(0, "editPlyCsys");
              check(combo("plyCsysSource")->currentData() == "WARP" &&
                        !widget("plyCsysRotation")->isEnabled(),
                    "csys only");
              select("plyCsysAxis", 0);
              button("plyCsysCancel");
              check(t->item(0, 5)->text() == "Warp · 3" &&
                        t->item(0, 2)->text() == "15",
                    "cancel frame");
              mark("右键内层编辑方向，选用外层的坐标系");
              context(1, "editPlyOrientation");
              select("plyCsysSource", combo("plyCsysSource")->findData("WARP"));
              wait(750);
              button("plyCsysOk");
              check(t->item(1, 5)->text() == "Warp · 3" &&
                        t->item(1, 2)->text() == "15",
                    "reuse");
              mark("单改内层角度，确认外层仍为十五度");
              t->item(1, 2)->setText("-20");
              wait(1450);
              check(t->item(0, 2)->text() == "15" &&
                        t->item(0, 5)->text() == "Warp · 3" &&
                        t->item(1, 5)->text().startsWith("PlyCSYS-"),
                    "shared rotation isolation");
              if (polarPly) {
                mark("临时新建穿过单元中心的柱面极轴");
                context(1, "editPlyOrientation");
                select("plyCsysSource",
                       combo("plyCsysSource")->findData("+CYLINDRICAL"));
                field("plyCsysName", "Pole");
                field("plyCsysPoint0", "-25,5,0");
                field("plyCsysPoint1", "-25,5,1");
                select("plyCsysAxis", 2);
                wait(750);
                button("plyCsysOk");
                mark("单元中心在极轴上，环向不唯一");
                auto tabs =
                    qobject_cast<QTabWidget *>(widget("compositeShellTabs"));
                auto bar = tabs->tabBar();
                click(bar, bar->tabRect(1).center());
                wait(520);
                select("stackThicknessNode", 1);
                auto stack = qobject_cast<QTableWidget *>(widget("plyStack"));
                click(stack->viewport(),
                      stack->visualItemRect(stack->item(0, 0)).center());
                wait(1200);
                auto message =
                    qobject_cast<QLabel *>(widget("plyMaterialAxes"))->text();
                check(message.contains("极轴上") && !message.contains("方向 1"),
                      "undefined pole " + message);
                qInfo().noquote() << "E07CB pole" << message;
                click(bar, bar->tabRect(0).center());
                wait(520);
              }
              mark(polarPly ? "新建球面方向，输入球心和极轴点"
                            : "新建内层直角坐标系，原点移动到十、一、零");
              context(1, "editPlyOrientation");
              select("plyCsysSource",
                     combo("plyCsysSource")
                         ->findData(polarPly ? "+SPHERICAL" : "+"));
              field("plyCsysName", "Weft");
              if (!polarPly)
                field("plyCsysPoint2", "10, 1, 0");
              else
                check(!combo("plyCsysSource")
                           ->window()
                           ->findChild<QLineEdit *>("plyCsysPoint2")
                           ->isVisible(),
                      "no third point");
              field("plyCsysPoint0", polarPly ? "-28, 1, 10" : "11, 1, 0");
              field("plyCsysPoint1", polarPly ? "-28, 1, 10" : "12, 1, 0");
              wait(1160);
              mark(polarPly ? "球心与极轴点重合，保持草稿"
                            : "三点共线时拦截，保持截面草稿");
              button("plyCsysOk");
              check(qobject_cast<QLabel *>(widget("plyCsysError"))
                            ->text()
                            .contains(polarPly ? "重合" : "共线") &&
                        model_session_.revision() == revision,
                    "collinear rejected");
              wait(1150);
              mark(polarPly ? "修正极轴点，选择环向轴和负二十度"
                            : "修正平面点，选择第二轴和负二十度");
              field("plyCsysPoint1", polarPly ? "-28, 0, 10" : "10, 1, 1");
              select("plyCsysAxis", 1);
              field("plyCsysRotation", "-20");
              check(qobject_cast<QLabel *>(widget("plyCsysError"))
                        ->text()
                        .isEmpty(),
                    "obsolete direction warning");
              wait(1160);
              button("plyCsysOk");
              check(t->item(1, 5)->text() == "Weft · 2" &&
                        t->item(1, 2)->text() == "-20",
                    "new frame");
              mark("分析前积分不接受逐层命名方向，切回分析过程中");
              button("shellBefore");
              button("sectionOk");
              check(qobject_cast<QLabel *>(widget("sectionOkError"))
                            ->text()
                            .contains("分析前积分") &&
                        model_session_.revision() == revision,
                    "reject preintegrated named ply");
              wait(1290);
              button("shellDuring");
              wait(810);
            }
            mark("右键在内层下方插入一层，输入厚度和方向角");
            auto at = t->visualItemRect(t->item(1, 1)).center();
            QTimer::singleShot(record ? 850 : 25, this, [&] {
              auto menu =
                  qobject_cast<QMenu *>(QApplication::activePopupWidget());
              if (!menu || menu->objectName() != "plyRowMenu")
                return;
              click(menu, menu->actionGeometry(menu->actions().at(1)).center());
            });
            QContextMenuEvent event(QContextMenuEvent::Mouse, at,
                                    t->viewport()->mapToGlobal(at));
            QApplication::sendEvent(t->viewport(), &event);
            check(t->rowCount() == 3, "insert row");
            auto setCell = [&](int col, QString value) {
              t->setCurrentCell(2, col);
              t->item(2, col)->setText(value);
              wait(440);
            };
            setCell(1, "0.125");
            setCell(2, "-45");
            setCell(4, "Bond");
            mark("辛普森规则下输入四点，检查错误和版本");
            setCell(3, "4");
            button("sectionOk");
            wait(950);
            check(model_session_.revision() == revision && t->isVisible() &&
                      qobject_cast<QLabel *>(widget("sectionOkError"))
                          ->text()
                          .contains("奇数"),
                  "invalid count");
            mark("改用高斯积分，启用对称铺层");
            button("plyGauss");
            button("plySymmetric");
            wait(940);
            check(qobject_cast<QLabel *>(widget("sectionOkError"))->text().isEmpty(),
                  "obsolete Simpson warning");
            mark("核对六层顺序、镜像中心和总厚度");
            auto tabs =
                qobject_cast<QTabWidget *>(widget("compositeShellTabs"));
            auto bar = tabs->tabBar();
            click(bar, bar->tabRect(1).center());
            wait(1600);
            auto view = qobject_cast<QTableWidget *>(widget("plyStack"));
            check(view->rowCount() == 6 &&
                      view->item(0, 0)->text() == "Sym_Outer" &&
                      view->item(2, 0)->text() == "Sym_Bond" &&
                      view->item(3, 0)->text() == "Bond" &&
                      view->item(5, 0)->text() == "Outer" &&
                      view->item(0, 4)->text() == "0.875" &&
                      view->item(5, 3)->text() == "-0.875",
                  "stack view");
            if (plyCsys)
              check(view->item(0, 5)->text() == "Warp · 3" &&
                        view->item(1, 5)->text() == "Weft · 2" &&
                        view->item(2, 5)->text() == "Panel · 3" &&
                        view->item(4, 2)->text() == "-20",
                    "stack axes");
            if (polarPly)
              checkMaterialAxes(false);
            button("sectionOk");
            wait(830);
            check(model_session_.revision() == revision + 1, "stack revision");
          } else {
            mark("厚度改为 1.75，先输入偶数积分点检查拦截");
            field("sectionSize", "1.75");
            field("sectionPoints", "6");
            auto rev = model_session_.revision();
            button("sectionOk");
            wait(1050);
            check(model_session_.revision() == rev &&
                      widget("sectionPoints")->isVisible(),
                  "invalid Simpson accepted");
            mark("改用九个积分点，保留膜厚和实体材料");
            field("sectionPoints", "9");
            wait(850);
            button("sectionOk");
            wait(900);
          }
          verifySections(1.75, 9);
          model_tree_->setCurrentItem(part());
          module_tabs_->setCurrentIndex(2);
          wait(640);
          mark("指派单元法向，选择最前方的弧边壳");
        }
        button("elementNormal");
        planarCamera(true);
        const auto version = model_session_.revision();
        auto closest = qobject_cast<QToolButton *>(widget("shellClosest"));
        check(closest && closest->isChecked() && !closest->icon().isNull() &&
                  combo("shellDragRule")->currentIndex() == 1,
              "selection defaults");
        auto pos = [&](double x, double y) {
          auto r = viewer_->renderer_;
          r->SetWorldPoint(x, y, 0., 1.);
          r->WorldToDisplay();
          auto q = r->GetDisplayPoint();
          auto size = viewer_->render_window_->GetSize();
          return QPoint(
              qRound(q[0] * surface->width() / size[0]),
              qRound((size[1] - 1 - q[1]) * surface->height() / size[1]));
        };
        auto expect = [&](QString text) {
          wait(740);
          auto actual = findChild<QLabel *>("operationHint")->text();
          check(actual.contains(text + " ·"), text + " / " + actual);
          qInfo().noquote() << batchName << "prompt" << actual;
        };
        auto pick = [&](QPoint p, Qt::KeyboardModifiers keys = Qt::NoModifier) {
          pointer = mapFromGlobal(surface->mapToGlobal(p));
          for (auto type :
               {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent e(type, p, surface->mapToGlobal(p), Qt::LeftButton,
                          type == QEvent::MouseButtonPress ? Qt::LeftButton
                                                           : Qt::NoButton,
                          keys);
            QApplication::sendEvent(surface, &e);
          }
        };
        auto escape = [&] {
          QKeyEvent key(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
          QApplication::sendEvent(surface, &key);
          wait(450);
        };
        auto ink = [&](QString id) {
          auto view = widget("partOperationOverlay")->grab().toImage();
          int n = 0;
          for (int y = 0; y < view.height(); ++y)
            for (int x = 0; x < view.width(); ++x) {
              auto c = view.pixelColor(x, y);
              if (c.alpha() > 160 && c.blue() > 210 && c.green() > 210 &&
                  c.red() < 80)
                ++n;
            }
          check(n > 110, "candidate overlay " + id);
          qInfo().noquote() << batchName << "overlay" << id << n;
          return n;
        };
        auto center = pos(-25, 0), hidden = pos(20, -9);
        if (mixedProps) {
          pick(center);
          expect("编号 21");
          doneTool();
        } else if (narrowPick) {
          auto camera = viewer_->renderer_->GetActiveCamera();
          auto scale = [&](double ppu) {
            camera->SetFocalPoint(-2, 0, 0);
            camera->SetPosition(-2, 0, 350);
            camera->SetParallelScale(.5 * surface->height() / ppu);
            viewer_->renderer_->ResetCameraClippingRange();
            viewer_->render_window_->Render();
            wait(780);
            auto left = pos(-2.5, 0);
            auto edge = pos(-.95, 0);
            auto dx = edge.x() - left.x();
            check(qAbs(dx - 1.55 * ppu) < 1.1, "projection scale");
            qInfo() << "E07BS gap" << ppu << dx;
          };
          mark("在窄膜右侧偏三像素拾取，偏六像素清空");
          scale(2);
          auto probe = [&](int pixels) {
            pick(pos(-.95, 0) + QPoint(pixels, 0));
            expect(pixels == 3 ? "编号 8" : "已选 0");
          };
          probe(3);
          probe(6);
          mark("点击外凸壳边内侧，指针落点优先于近邻");
          pick(pos(-2.5, 0));
          expect("编号 21");
          mark("关闭最近优先，检查相邻的 21 和 8 均高亮");
          button("shellClosest");
          auto nearPixel = pos(-2.5, 0);
          mouse(surface, nearPixel, QEvent::MouseMove, Qt::NoButton,
                Qt::NoButton);
          wait(740);
          ink("near");
          pick(nearPixel);
          expect("1 / 2 · 单元 21");
          mark("切换到亚像素宽的 8 号膜，按中键确认");
          button("shellNext");
          expect("2 / 2 · 单元 8");
          doneTool();
          expect("编号 8");
          mark("放大四倍，点相同模型位置，只命中 21");
          scale(8);
          pick(pos(-2.5, 0));
          expect("编号 21");
          mark("放大后重复三像素与六像素偏移");
          probe(3);
          probe(6);
          mark("在窄膜右上角斜向偏三像素，核对方形拾取范围");
          pick(pos(-.95, 15) + QPoint(3, -3));
          expect("编号 8");
          mark("切回全图，完成选择，准备反转窄膜");
          planarCamera(true);
          doneTool();
        } else if (equalDepth) {
          mark("开启最近优先，重合处仍有 21 和 42 两个候选");
          mouse(surface, center, QEvent::MouseMove, Qt::NoButton, Qt::NoButton);
          wait(820);
          ink("coplanar");
          pick(center);
          expect("1 / 2 · 单元 21");
          button("shellNext");
          expect("2 / 2 · 单元 42");
          mark("视角改变后放弃旧候选，防止误确认");
          planarCamera(false);
          doneTool();
          expect("已选 0");
          mark("从背面单击，最近的单元变为 10");
          pick(pos(-25, 0));
          expect("编号 10");
          mark("关掉最近优先，从背面按深度逐层切换");
          button("shellClosest");
          pick(pos(-25, 0));
          expect("1 / 3 · 单元 10");
          button("shellNext");
          expect("2 / 3 · 单元 21");
          button("shellNext");
          expect("3 / 3 · 单元 42");
          escape();
          expect("编号 10");
          mark("换到透视视图，从正面选择共面的 42");
          planarCamera(true);
          auto camera = viewer_->renderer_->GetActiveCamera();
          camera->ParallelProjectionOff();
          viewer_->renderer_->ResetCamera();
          viewer_->render_window_->Render();
          wait(850);
          center = pos(-25, 0);
          pick(center);
          expect("1 / 3 · 单元 21");
          button("shellNext");
          expect("2 / 3 · 单元 42");
          button("shellAccept");
          expect("编号 42");
          mark("检查实体遮挡，开启最近优先时无法加选 70");
          button("shellClosest");
          pick(pos(20, -9), Qt::ShiftModifier);
          expect("编号 42");
          mark("关闭最近优先，临时加选 70，再移除");
          button("shellClosest");
          pick(pos(20, -9), Qt::ShiftModifier);
          expect("编号 42、70");
          pick(pos(20, -9), Qt::ControlModifier);
          expect("编号 42");
          mark("中键完成，指定后层的 10 为参考法向");
          doneTool();
          button("shellSelectNormal");
          pick(center);
          button("shellPrevious");
          expect("3 / 3 · 单元 10");
          doneTool();
          expect("参考单元 10");
        } else if (layerPick) {
          mark("最近优先只取前层，灰色实体挡住右侧膜");
          pick(center);
          expect("编号 21");
          pick(hidden, Qt::ShiftModifier);
          expect("编号 21");
          pick(pos(0, 33));
          expect("已选 0");
          mark("关闭最近优先，移到三层重叠区查看预选轮廓");
          button("shellClosest");
          mouse(surface, center, QEvent::MouseMove, Qt::NoButton, Qt::NoButton);
          wait(980);
          auto all = ink("all");
          mark("单击从最近的 21 开始，用右键菜单预览 42");
          pick(center);
          expect("1 / 3 · 单元 21");
          auto first = ink("front");
          click(surface, center, Qt::RightButton);
          wait(600);
          auto menu = qobject_cast<QMenu *>(widget("shellCandidateMenu"));
          check(menu && menu->actions().size() == 3 &&
                    menu->actions()[1]->text() == "下一个",
                "cycle menu");
          auto next = menu->actions()[1];
          menu->setActiveAction(next);
          wait(690);
          click(menu, menu->actionGeometry(next).center());
          expect("2 / 3 · 单元 42");
          check(all > first && first > ink("middle"), "preview outlines");
          mark("回到前层，再向前循环至最深的 10，取消候选");
          button("shellPrevious");
          button("shellPrevious");
          expect("3 / 3 · 单元 10");
          escape();
          expect("已选 0");
          mark("重新选最深层，按中键只确认候选");
          pick(center);
          button("shellPrevious");
          doneTool();
          expect("编号 10");
          mark("Shift 加选中层，Ctrl 再移除，原选区不变");
          pick(center, Qt::ShiftModifier);
          button("shellNext");
          button("shellAccept");
          expect("编号 10、42");
          pick(center, Qt::ControlModifier);
          button("shellNext");
          doneTool();
          expect("编号 10");
          mark("穿过实体加选 70，点取消保留已有选区");
          pick(hidden, Qt::ShiftModifier);
          expect("编号 10、70");
          pick(center);
          button("opCancel");
          expect("编号 10、70");
          pick(hidden, Qt::ControlModifier);
          expect("编号 10");
          mark("中键结束选区，选择法向，循环查看参考单元");
          doneTool();
          button("shellSelectNormal");
          pick(center);
          button("shellNext");
          expect("2 / 3 · 单元 42");
          button("shellPrevious");
          doneTool();
          expect("参考单元 21");
        } else {
          auto drag = [&](QPoint a, QPoint b) {
            mouse(surface, a, QEvent::MouseButtonPress, Qt::LeftButton,
                  Qt::LeftButton);
            mouse(surface, b, QEvent::MouseMove, Qt::NoButton, Qt::LeftButton);
            wait(710);
            mouse(surface, b, QEvent::MouseButtonRelease, Qt::LeftButton,
                  Qt::NoButton);
          };
          auto a = pos(-47, 25), b = pos(-4, -25);
          mark("默认内部及相交，正反两次拖动都选三层");
          drag(a, b);
          expect("编号 10、21、42");
          drag(b, a);
          expect("编号 10、21、42");
          mark("仅内部保留两层，切到仅相交只选外层");
          select("shellDragRule", 0);
          drag(a, b);
          expect("编号 10、42");
          select("shellDragRule", 2);
          drag(a, b);
          expect("编号 21");
          mark("外部及相交选两片，仅外部只剩被遮挡的 70");
          select("shellDragRule", 3);
          drag(a, b);
          expect("编号 21、70");
          select("shellDragRule", 4);
          drag(a, b);
          expect("编号 70");
          mark("框住三角膜包围盒的空角，检查没有误选");
          select("shellDragRule", 1);
          drag(pos(38, 14), pos(48, 7));
          expect("已选 0");
          mark("改用圆形，仅内部只选中层 42");
          select("shellDragShape", 1);
          select("shellDragRule", 0);
          drag(pos(-26, 0), pos(-2, 0));
          expect("编号 42");
          mark("拖多边形首边，按 Esc 放弃，保留 42");
          select("shellDragShape", 2);
          select("shellDragRule", 1);
          drag(pos(-33, 26), pos(-17, 26));
          escape();
          expect("编号 42");
          mark("沿弧边内部画三角形，中键闭合，只选中 21");
          drag(pos(-33, 26), pos(-17, 26));
          pick(pos(-25, 31));
          wait(780);
          doneTool();
          expect("编号 21");
          mark("关闭最近优先，Shift 加选实体背后的 70");
          button("shellClosest");
          pick(hidden, Qt::ShiftModifier);
          expect("编号 21、70");
          doneTool();
        }
        check(model_session_.revision() == version &&
                  original == mesh_snapshot_.mesh_sha256,
              "premature write");
        mark(mixedProps   ? "仅反转 21 号壳，检查截面仍绑定原单元集"
             : narrowPick ? "确认反转，只有 8 号膜改变方向"
             : equalDepth ? "对齐后仅 42 号膜反转，21 保持不变"
             : layerPick  ? "确定参考方向，仅反转最深层的 10"
                          : "全部反转，检查弧边壳和被遮挡的三角膜");
        button(layerPick && !mixedProps ? "shellConfirmNormal"
                                        : "shellFlipAll");
        wait(1100);
        doneTool();
        check(!closest->isVisible() && model_session_.revision() == version + 1,
              "selection toolbar or revision");
        const auto hash = mesh_snapshot_.mesh_sha256;
        auto verify = [&] {
          auto flips = rpcFields("Parts", key(part()))["shell_normal_reversed"]
                           .toObject();
          auto data = rpcFields("Mesh", key(mesh()));
          check(hash != original && data["inp_mesh_hash"].toString() == hash &&
                    hash == mesh_snapshot_.mesh_sha256 &&
                    flips.keys() == (mixedProps   ? QStringList{"21"}
                                     : equalDepth ? QStringList{"42"}
                                     : narrowPick ? QStringList{"8"}
                                     : layerPick  ? QStringList{"10"}
                                                  : QStringList{"21", "70"}),
                "layers metadata");
          for (auto f : flips)
            check(f.toBool(), "inactive reversal");
          qInfo().noquote()
              << batchName << "MCP" << flips.keys().join(",") << hash;
        };
        verify();
        mark("保存重开，核对 MCP 反转记录与网格摘要");
        check(save_project(path) && load_project(path), "reopen Layers");
        wait(1080);
        verify();
        if (mixedProps) {
          verifySections(1.75, 9);
          mark(beforeShell ? "导出当前截面，核对两张分析前积分卡片"
               : laminate  ? "导出当前铺层和材料，检查只写三行加对称标记"
                           : "导出独立网格，选择当前均质截面与弹性材料");
        } else
          mark(finePick ? "导出 INP，核对六个单元的连接与集合"
                        : "导出当前 INP，逐个核对五个单元的连接");
        findChild<QAction *>("exportPart")->trigger();
        wait(700);
        select("exchangeKind", 4);
        auto list = combo("exchangeSource");
        select("exchangeSource", list->findText(mesh()->text(0)));
        if (mixedProps) {
          button("exportOriginalInp");
          wait(650);
          button("exportAssignedInp");
          check(!qobject_cast<QCheckBox *>(widget("exportOriginalInp"))
                        ->isChecked() &&
                    qobject_cast<QCheckBox *>(widget("exportAssignedInp"))
                        ->isChecked(),
                "exclusive export");
        }
        field("exchangePath", dir + "/changed.inp");
        wait(680);
        button("exportFile");
        wait(900);
        QFile output(dir + "/changed.inp");
        check(output.open(QIODevice::ReadOnly), "export Layers");
        auto bytes = output.readAll();
        if (mixedProps) {
          check(
              bytes.contains("21, 1, 4, 3, 2, 8, 7, 6, 5\n") &&
                  bytes.contains("50, 20, 21, 22, 23, 24, 25, 26, 27\n") &&
                  (rotationField
                       ? bytes.contains(
                             "shell thickness=ShellGauge, SMEAR ALL LAYERS, "
                             "layup=Shield\nOuterGauge, , Alloy, OuterSpin, "
                             "Outer\nInnerGauge, , Foil, InnerSpin, Inner\n") &&
                             bytes.count("*Distribution,") == 6 &&
                             bytes.count("*Distribution Table,") == 2 &&
                             !bytes.contains("symmetric") &&
                             bytes.contains("\n, 0\n21, -30\n") &&
                             bytes.contains("\n, 12.5\n21, -62.5\n") &&
                             bytes.contains("\n, 0.25\n21, 0.5\n") &&
                             bytes.contains("\n, 0.5\n21, 0.25\n")
                   : plyField
                       ? bytes.contains(
                             "shell thickness=ShellGauge, SMEAR ALL LAYERS, "
                             "layup=Shield\nOuterGauge, , Alloy, 0, "
                             "Outer\nInnerGauge, , Foil, 45, Inner\n") &&
                             bytes.count("*Distribution,") == 4 &&
                             !bytes.contains("symmetric") &&
                             bytes.contains("\n, 0.25\n21, 0.5\n") &&
                             bytes.contains("\n, 0.5\n21, 0.25\n")
                   : byElement
                       ? bytes.contains(
                             "composite, shell thickness=ShellGauge, SMEAR ALL "
                             "LAYERS, symmetric, layup=Shield") &&
                             bytes.contains(
                                 "material=Alloy, shell thickness=ShellGauge, "
                                 "BENDING ONLY") &&
                             bytes.count("*Distribution Table") == 1 &&
                             bytes.count("*Distribution,") == 2 &&
                             bytes.contains("\n, 0.875\n21, 2.25\n") &&
                             bytes.contains("\n, 0.2\n42, 0.3\n")
                   : nodalShell
                       ? bytes.contains("*Shell General Section, elset=SKIN, "
                                        "composite, nodal thickness, SMEAR ALL "
                                        "LAYERS, symmetric, layup=Shield") &&
                             bytes.contains("material=Alloy, nodal thickness, "
                                            "BENDING ONLY") &&
                             bytes.count("*Nodal Thickness") == 1 &&
                             bytes.contains("\n7, 2.25\n") &&
                             bytes.contains("\n14, 0.875\n")
                   : beforeShell
                       ? bytes.contains(
                             "*Shell General Section, elset=SKIN, composite, "
                             "SMEAR ALL LAYERS, symmetric, layup=Shield\n0.25, "
                             ", Alloy, 0, Outer\n0.5, , Foil, 45, Inner\n") &&
                             bytes.contains(
                                 "*Shell General Section, elset=BACK, "
                                 "material=Alloy, BENDING ONLY\n0.625\n")
                   : plyCsys
                       ? bytes.contains(
                             "*Shell Section, elset=SKIN, composite, "
                             "orientation=Panel, symmetric, section "
                             "integration=GAUSS, layup=Shield\n0.25, 2, "
                             "Alloy, Warp, Outer\n0.5, 2, Foil, Weft, "
                             "Inner\n0.125, 4, Alloy, -45, Bond\n") &&
                             bytes.count("*Orientation,") == 3 &&
                             (polarPly
                                  ? bytes.contains(
                                        "name=Warp, system=CYLINDRICAL\n-35, "
                                        "5, 0, -35, 5, 20\n3, 15\n") &&
                                        bytes.contains(
                                            "name=Weft, system=SPHERICAL\n-28, "
                                            "1, 10, -28, 0, 10\n2, -20\n") &&
                                        !bytes.contains("name=Pole,")
                                  : bytes.contains(
                                        "name=Weft, system=RECTANGULAR\n11, 1, "
                                        "0, 10, 1, 1, 10, 1, 0\n2, -20\n")) &&
                             !bytes.contains("PlyCSYS-")
                   : laminate
                       ? bytes.contains(
                             "*Shell Section, elset=SKIN, composite, "
                             "symmetric, section integration=GAUSS, "
                             "layup=Shield\n"
                             "0.25, 2, Alloy, 0, Outer\n0.5, 2, Foil, 45, "
                             "Inner\n0.125, 4, Alloy, -45, Bond\n") &&
                             !bytes.contains("Sym_")
                       : bytes.contains("*Shell Section, elset=SKIN, "
                                        "material=Alloy\n1.75, 9\n")) &&
                  bytes.contains(
                      byElement
                          ? "*Membrane Section, elset=FILM, material=Foil, "
                            "membrane thickness=FoilGauge\n*"
                          : "*Membrane Section, elset=FILM, "
                            "material=Foil\n0.2") &&
                  bytes.contains(
                      "*Solid Section, elset=CORE, material=Alloy") &&
                  bytes.contains("71000, ") && bytes.contains("*Density"),
              "deck properties " + QString::fromUtf8(bytes));
          button("caeClose");
          mark("将新文件重新导入为模型，检查导出后的截面参数");
          findChild<QAction *>("importModel")->trigger();
          wait(760);
          auto dialog = qobject_cast<QFileDialog *>(widget("modelFileDialog"));
          dialog->setDirectory(dir);
          field("fileNameEdit", "changed.inp");
          wait(820);
          check(QMetaObject::invokeMethod(dialog, "accept"), "import edited");
          wait(890);
          select("inpModelE", 2);
          select("inpModelRho", 2);
          wait(960);
          auto report = qobject_cast<QPlainTextEdit *>(widget("inpModelReport"))
                            ->toPlainText();
          check(
              (!nodalShell ||
               (report.contains("节点厚度 1～2.25（8 个节点）") &&
                report.contains("节点厚度 0.625～0.875（4 个节点）"))) &&
                  report.contains(plyField      ? "厚度 0.75"
                                  : beforeShell ? "厚度 1.5"
                                                : "厚度 1.75") &&
                  (plyField
                       ? report.contains("2 层 · 分析前积分 · 铺层均化") &&
                             report.contains("层 Outer 厚度场 OuterGauge") &&
                             (!rotationField ||
                              (report.contains("层 Outer 旋转角场 OuterSpin") &&
                               report.contains(
                                   "层 Inner 旋转角场 InnerSpin"))) &&
                             report.contains("层 Inner 厚度场 InnerGauge") &&
                             report.contains("分析前积分 · 仅弯曲")
                   : beforeShell
                       ? report.contains(
                             "4 层（对称） · 分析前积分 · 铺层均化") &&
                             report.contains("分析前积分 · 仅弯曲")
                   : laminate ? report.contains("6 层（对称） · 高斯") &&
                                    (!plyCsys ||
                                     (report.contains("铺层方向 Panel") &&
                                      report.contains(
                                          "层 Inner 方向 Weft（轴 2，-20°）")))
                              : report.contains("辛普森 9 点")) &&
                  report.contains("膜截面 FILM") &&
                  (byElement
                       ? report.count("单元分布 ShellGauge · 默认 0.875") ==
                                 2 &&
                             report.contains("单元分布 FoilGauge · 默认 0.2")
                       : report.contains("厚度 0.2")),
              report);
          qInfo().noquote() << batchName << "reimport" << report;
          button("inpModelOk");
          wait(1150);
          verifySections(1.75, 9);
          if (polarPly) {
            check(report.contains("-20°） · 球面") &&
                      report.contains("15°） · 柱面"),
                  report);
            module_tabs_->setCurrentIndex(2);
            model_tree_->setCurrentItem(section("Skin"));
            findChild<QAction *>("editSection")->trigger();
            wait(1050);
            auto bar = qobject_cast<QTabWidget *>(widget("compositeShellTabs"))
                           ->tabBar();
            click(bar, bar->tabRect(1).center());
            wait(560);
            checkMaterialAxes(true);
            button("sectionOkCancel");
            wait(700);
          }
          if (beforeShell) {
            mark("重导后打开复合壳，检查分析前与铺层均化");
            module_tabs_->setCurrentIndex(2);
            model_tree_->setCurrentItem(section("Skin"));
            findChild<QAction *>("editSection")->trigger();
            wait(1200);
            auto t = qobject_cast<QTableWidget *>(widget("plyTable"));
            check(t && t->isColumnHidden(3) &&
                      combo("shellIdealization")->currentData() ==
                          "SMEAR_ALL_LAYERS",
                  "reimport mode");
            if (plyField)
              check(t->item(0, 1)->text() == "OuterGauge (D)" &&
                        t->item(1, 1)->text() == "InnerGauge (D)" &&
                        !widget("plySymmetric")->isEnabled(),
                    "reimport ply thickness");
            if (rotationField)
              check(t->item(1, 2)->text() == "InnerSpin (D)" &&
                        t->item(0, 2)->text() == "OuterSpin (D)",
                    "reimport angle");
            if (byElement) {
              mark("重导后检查共享场，临时改成均匀厚度");
              check(combo("elementFieldPicker")->currentData() == "SHELLGAUGE",
                    "reimported field");
              button("editThicknessField");
              check(
                  qobject_cast<QLineEdit *>(widget("elementDefault"))->text() ==
                      "0.875",
                  "shared update");
              wait(940);
              button("thicknessFieldOk");
              select("thicknessDistribution", 0);
            }
            if (nodalShell) {
              mark("重导后检查七号节点，再暂时切成均匀厚度");
              button("editThicknessField");
              auto data =
                  qobject_cast<QTableWidget *>(widget("nodalThicknessData"));
              check(data && data->item(6, 1)->text() == "2.25",
                    "node 7 after reimport");
              wait(700);
              button("thicknessFieldOk");
              select("thicknessDistribution", 0);
            }
            mark("临时切换到分析过程中，取消后仍保留分析前设置");
            auto rev = model_session_.revision();
            button("shellDuring");
            wait(1050);
            button("sectionOkCancel");
            wait(660);
            check(model_session_.revision() == rev, "cancel changed mode");
            verifySections(1.5, 9);
            if (rotationField) {
              qInfo("E07BZ PASS angle presets, uniform, distribution, invalid "
                    "rotation, cancel, preview and roundtrip");
              mcpCheck();
              qInfo("part_ui_e07_ply_rotation PASS");
              return;
            }
            if (plyField) {
              qInfo("E07BY PASS per-ply thickness, right-click and cancel, "
                    "symmetry guard, local scaling and reimport");
              mcpCheck();
              qInfo("part_ui_e07_ply_thickness PASS");
              return;
            }
            if (byElement) {
              qInfo("E07BX PASS field selection, default, shared update, "
                    "membrane, layer scaling, reversal, reopen and reimport");
              mcpCheck();
              qInfo("part_ui_e07_element_thickness PASS");
              return;
            }
            if (nodalShell) {
              qInfo("E07BW PASS nodal fields, interpolation, conflict-free "
                    "merge, reversal and reimport");
              mcpCheck();
              qInfo("part_ui_e07_nodal_thickness PASS");
              return;
            }
            qInfo("E07BV PASS method drafts, idealization, reversal, reopen "
                  "and reimport");
            mcpCheck();
            qInfo("part_ui_e07_preintegrated PASS");
            return;
          }
          if (laminate) {
            mark("从创建截面进入壳、复合，取消并核对版本");
            module_tabs_->setCurrentIndex(2);
            wait(700);
            auto rev = model_session_.revision();
            button("newSection");
            field("sectionName", "Trial");
            select("sectionCategory", 1);
            select("sectionMethod", 1);
            wait(650);
            button("sectionContinue");
            wait(1030);
            check(widget("plyTable")->isVisible(), "create stack");
            button("sectionOkCancel");
            wait(680);
            check(model_session_.revision() == rev &&
                      find_root_item("Sections")->childCount() == 3,
                  "cancel stack");
            if (polarPly) {
              qInfo("E07CB PASS cylindrical and spherical, pole, symmetry, "
                    "projected axes before and after reversal, reimport");
              mcpCheck();
              qInfo("part_ui_e07_ply_polar PASS");
              return;
            }
            if (plyCsys) {
              qInfo("E07CA PASS base axis, named ply, reference isolation, "
                    "invalid points, integration guard, mirror, reversal, "
                    "reopen, reimport");
              mcpCheck();
              qInfo("part_ui_e07_ply_csys PASS");
              return;
            }
            qInfo("E07BU PASS creation cancel, plies, symmetry, reversal, "
                  "reopen and reimport");
            mcpCheck();
            qInfo("part_ui_e07_composite_shell PASS");
            return;
          }
          qInfo("E07BT PASS typed groups, edit, reversal, reopen, reimport and "
                "MCP");
          mcpCheck();
          qInfo("part_ui_e07_mixed_properties PASS");
          return;
        }
        if (finePick) {
          check(bytes.contains("10, 13, 16, 15, 14\n") &&
                    bytes.contains("21, 1, 2, 3, 4, 5, 6, 7, 8\n") &&
                    bytes.contains("50, 20, 21, 22, 23, 24, 25, 26, 27\n") &&
                    bytes.contains("70, 17, 18, 19\n") &&
                    bytes.contains(narrowPick ? "8, 28, 31, 30, 29\n"
                                              : "8, 28, 29, 30, 31\n") &&
                    bytes.contains(equalDepth ? "42, 9, 12, 11, 10\n"
                                              : "42, 9, 10, 11, 12\n") &&
                    bytes.contains("elset=NARROW\n8\n"),
                "proximity connectivity");
          button("caeClose");
          qInfo("E07BS PASS proximity, depth, revision, connectivity and MCP");
          mcpCheck();
          qInfo("%s PASS", narrowPick ? "part_ui_e07_narrow_pick"
                                      : "part_ui_e07_equal_depth");
          return;
        }
        check(bytes.contains(layerPick ? "10, 13, 14, 15, 16\n"
                                       : "10, 13, 16, 15, 14\n") &&
                  bytes.contains(layerPick ? "21, 1, 2, 3, 4, 5, 6, 7, 8\n"
                                           : "21, 1, 4, 3, 2, 8, 7, 6, 5\n") &&
                  bytes.contains(layerPick ? "70, 17, 18, 19\n"
                                           : "70, 17, 19, 18\n") &&
                  bytes.contains("42, 9, 10, 11, 12\n") &&
                  bytes.contains("50, 20, 21, 22, 23, 24, 25, 26, 27\n"),
              "mixed output " + QString::fromUtf8(bytes));
        button("caeClose");
        qInfo("E07BR PASS selection, revision, connectivity and MCP");
        mcpCheck();
        qInfo("%s PASS",
              layerPick ? "part_ui_e07_layer_pick" : "part_ui_e07_layer_drag");
        return;
      }
      if (orphanAngle || orphanSet) {
        const auto path = dir + "/Folded.gmp.yaml";
        check(save_project(path), "prepare shell project");
        const auto batchId = mixedGrid      ? "E07BQ"
                             : curvedOrphan ? "E07BP"
                                            : "E07BO";
        const auto filename = QString(mixedMembrane    ? "Skin"
                                      : mixedShell     ? "Hybrid"
                                      : membrane       ? "Membrane"
                                      : quadraticShell ? "Quadratic"
                                                       : "Fold") +
                              ".inp";
        QByteArray source =
            curvedOrphan
                ? QByteArray(
                      "*Node\n1,-60,-20,0\n2,-20,-20,0\n3,-20,20,0\n4,-60,20,"
                      "0\n"
                      "5,20,-20,0\n6,20,20,0\n7,40,0,20\n8,60,20,0\n"
                      "9,-40,-30,0\n10,-20,0,0\n11,-40,20,0\n12,-60,0,0\n"
                      "13,0,20,0\n14,20,0,0\n15,0,-20,0\n16,0,0,4\n"
                      "17,30,-10,10\n18,30,10,10\n19,30,10,10\n20,50,10,10\n21,"
                      "40,20,0\n"
                      "*Element,type=Q8\n11,1,2,3,4,9,10,11,12\n"
                      "*Element,type=Q9\n37,2,3,6,5,10,13,14,15,16\n"
                      "*Element,type=T6\n79,5,7,6,17,18,14\n101,6,7,8,19,20,"
                      "21\n"
                      "*Elset,elset=Patch\n11,37\n*Elset,elset=Tips\n79,101\n"
                      "*Nset,nset=Edge\n2,3,10\n*Nset,nset=Center\n16\n")
                      .replace("Q8", membrane ? "M3D8R" : "S8R")
                      .replace("Q9", membrane ? "M3D9R" : "S9R5")
                      .replace("T6", membrane ? "M3D6" : "STRI65")
                : QByteArray(
                      "*Node\n1,-60,-20,0\n2,-20,-20,0\n3,-20,20,0\n4,-60,20,"
                      "0\n"
                      "5,20,-20,0\n6,20,20,0\n7,40,0,20\n8,60,20,0\n9,40,40,0\n"
                      "*Element,type=S4\n11,1,2,3,4\n*Element,type=S4R\n37,2,3,"
                      "6,5\n"
                      "*Element,type=S3\n79,5,7,6\n101,6,8,9\n"
                      "*Elset,elset=Patch\n11,37\n*Elset,elset=Tips\n79,101\n*"
                      "Nset,nset="
                      "Edge\n2,3\n");
        if (mixedGrid) {
          // The top of the brick shares nodes 1,2 and overlaps part of
          // the shell. The tetrahedron shares 5. Labels are interleaved.
          QByteArray solid =
              "22,-60,-50,-20\n23,-20,-50,-20\n24,-20,-20,-20\n25,-60,-20,-20\n"
              "26,-60,-50,0\n27,-20,-50,0\n28,20,-50,0\n29,50,-50,0\n30,20,-50,"
              "15\n";
          solid +=
              mixedShell
                  ? "31,35,-50,0\n32,35,-35,0\n33,20,-35,0\n34,20,-50,7.5\n"
                    "35,35,-50,7.5\n36,20,-35,7.5\n"
                    "*Element,type=C3D8\n12,22,23,24,25,26,27,2,1\n"
                    "*Element,type=C3D10\n80,28,29,5,30,31,32,33,34,35,36\n"
                  : "31,-40,-50,-20\n32,-20,-35,-20\n33,-40,-20,-20\n34,-60,-"
                    "35,-20\n"
                    "35,-40,-50,0\n36,-20,-35,0\n37,-40,-20,0\n38,-60,-35,0\n"
                    "39,-60,-50,-10\n40,-20,-50,-10\n41,-20,-20,-10\n42,-60,-"
                    "20,-10\n"
                    "*Element,type=C3D20\n12,22,23,24,25,26,27,2,1,31,32,33,34,"
                    "35,36,37,\n"
                    "38,39,40,41,42\n*Element,type=C3D4\n80,28,29,5,30\n";
          source.insert(source.indexOf("*Element"), solid);
          source.replace("Patch\n11,37", "Patch\n11,12,37");
          source += "*Elset,elset=Core\n12,80\n*Nset,nset=Shared\n1,2,5\n";
        }
        QFile input(dir + "/" + filename);
        check(input.open(QIODevice::WriteOnly) &&
                  input.write(source) == source.size(),
              "fixture");
        input.close();
        mark(mixedMembrane ? "导入二次膜、二十节点六面体及四节点四面体"
             : mixedShell  ? "导入二次壳、八节点六面体及十节点四面体"
             : membrane    ? "导入二次膜网格，核对 M3D8R、M3D9R 和 M3D6"
             : quadraticShell
                 ? "导入二次壳网格，核对 S8R、S9R5 和 STRI65"
                 : "文件 → 导入模型，选择含三角形与四边形壳的 Fold.inp");
        findChild<QAction *>("importModel")->trigger();
        wait(700);
        auto fileDialog =
            qobject_cast<QFileDialog *>(widget("modelFileDialog"));
        fileDialog->setDirectory(dir);
        field("fileNameEdit", filename);
        wait(940);
        check(QMetaObject::invokeMethod(fileDialog, "accept"), "import dialog");
        wait(960);
        auto report = qobject_cast<QPlainTextEdit *>(widget("inpModelReport"))
                          ->toPlainText();
        if (mixedGrid)
          check(report.contains("2 个体单元") &&
                    report.contains(membrane ? "4 个膜单元" : "4 个壳单元") &&
                    report.contains(membrane ? "C3D20" : "C3D10") &&
                    report.contains(membrane ? "M3D8R" : "S8R"),
                report);
        else if (curvedOrphan)
          check(report.contains(membrane ? "4 个膜单元" : "4 个壳单元") &&
                    report.contains(membrane ? "M3D8R" : "S8R") &&
                    report.contains(membrane ? "M3D9R" : "S9R5") &&
                    report.contains(membrane ? "M3D6" : "STRI65"),
                report);
        else
          check(report.contains("4 个壳单元") && report.contains("S4R") &&
                    report.contains("S3"),
                report);
        button("inpModelOk");
        wait(1200);
        auto part = [&] { return find_root_item("Parts")->child(0); };
        auto mesh = [&] { return find_root_item("Mesh")->child(0); };
        check(part() && mesh() &&
                  params(part())["region_dim"].toInt() == (mixedGrid ? 3 : 2) &&
                  mesh_snapshot_.mesh_dim == (mixedGrid ? 3 : 2) &&
                  mesh_snapshot_.element_count == (mixedGrid ? 6 : 4),
              "orphan model");
        if (curvedOrphan) {
          const auto group = mesh_snapshot_.group(
              mixedGrid ? "UNASSIGNED_SURFACE" : "UNASSIGNED");
          if (mixedGrid) {
            auto solid = mesh_snapshot_.group("UNASSIGNED");
            check(group.dim == 2 && solid.dim == 3 &&
                      solid.element_count == 2 && solid.entity_count == 2,
                  "mixed manifest");
          }
          check(group.tags.size() == 3 && group.entity_count == 3 &&
                    group.element_count == 4,
                "quadratic physical group entities");
        }
        auto id = key(part());
        const auto initial = params(mesh())["inp_mesh_hash"].toString();
        auto enter = [&] {
          model_tree_->setCurrentItem(part());
          module_tabs_->setCurrentIndex(2);
          wait(610);
          planarCamera(true);
        };
        enter();
        auto pos = [&](double x, double y = 0., double z = 0.) {
          auto r = viewer_->renderer_;
          r->SetWorldPoint(x, y, z, 1.);
          r->WorldToDisplay();
          auto xy = r->GetDisplayPoint();
          auto size = viewer_->render_window_->GetSize();
          return QPoint(
              qRound(xy[0] * surface->width() / size[0]),
              qRound((size[1] - 1 - xy[1]) * surface->height() / size[1]));
        };
        auto colors = [&](QString stage, QString expected) {
          wait(1090);
          auto image = viewer_->vtk_widget_->grabFramebuffer();
          QString actual;
          for (auto p : {pos(-40, curvedOrphan ? -26 : 0),
                         pos(0, 0, curvedOrphan ? 4 : 0), pos(28, 0, 8),
                         curvedOrphan ? pos(40, 12, 8) : pos(40, 26)}) {
            auto c =
                image.pixelColor(p.x() * image.width() / surface->width(),
                                 p.y() * image.height() / surface->height());
            actual +=
                c.red() > c.green() + 40 && c.green() > c.blue() + 20 ? 'B'
                : c.blue() > c.red() + 25 && c.red() > c.green() + 40 ? 'P'
                                                                      : '?';
          }
          if (curvedOrphan) {
            int tested = 0, bad = 0;
            auto probe = [&](int index, double x, double y, double z) {
              auto p = pos(x, y, z);
              auto c =
                  image.pixelColor(p.x() * image.width() / surface->width(),
                                   p.y() * image.height() / surface->height());
              bool brown =
                  c.red() > c.green() + 40 && c.green() > c.blue() + 20;
              bool purple = c.blue() > c.red() + 25 && c.red() > c.green() + 40;
              ++tested;
              if (!(expected[index] == 'B' ? brown : purple))
                ++bad;
            };
            for (int i = -16; i <= 16; i += 4)
              for (int j = -16; j <= 16; j += 4) {
                probe(0, i - 40, j, 0);
                probe(1, i, j, 4 * (1. - i * i / 400.) * (1. - j * j / 400.));
              }
            for (int i = 2; i <= 16; i += 2)
              for (int j = -16 + i; j <= 16 - i; j += 2) {
                probe(2, 20 + i, j, i);
                probe(3, 40 + j, 20 - i, i);
              }
            if (mixedGrid) {
              for (auto p : {pos(-40, -40), pos(26, -42)}) {
                auto c = image.pixelColor(
                    p.x() * image.width() / surface->width(),
                    p.y() * image.height() / surface->height());
                check(qAbs(c.red() - 153) < 4 && qAbs(c.green() - 173) < 4 &&
                          qAbs(c.blue() - 189) < 4,
                      "solid " + stage + " " + c.name());
              }
              qInfo().noquote() << batchId << "solid" << stage << "brick tetra";
            }
            qInfo().noquote()
                << batchId << "interior" << stage << tested << bad;
            if (bad)
              image.save(dir + "/bad.png");
            check(!bad,
                  stage + " missing surface samples " + QString::number(bad));
          }
          qInfo().noquote() << batchId << "sides" << stage << actual;
          if (actual != expected)
            image.save(dir + "/bad.png");
          check(actual == expected, stage + " " + actual);
        };
        auto outline = [&](bool reference) {
          auto layer = widget("partOperationOverlay")->grab().toImage();
          int ink = 0;
          for (int y = 0; y < layer.height(); ++y)
            for (int x = 0; x < layer.width(); ++x) {
              auto c = layer.pixelColor(x, y);
              if (c.alpha() > 180 &&
                  (reference ? c.green() > 220 && c.blue() > 220 && c.red() < 50
                             : c.red() > 230 && c.green() > 140 && c.green() < 200 && c.blue() < 50))
                ++ink;
            }
          qInfo() << batchId << "outline"
                  << (reference ? "reference" : "selection") << ink;
          check(ink > 90, "missing shell outline");
        };
        auto count = [&](int n) {
          auto hint = findChild<QLabel *>("operationHint")->text();
          check(hint.contains("已选 " + QString::number(n)), hint);
          qInfo().noquote() << batchId << "count" << n;
          wait(930);
          outline(false);
        };
        auto rpc = [&](QStringList labels) {
          auto state = rpcFields("Parts", key(part()))["shell_normal_reversed"]
                           .toObject();
          auto meta = rpcFields("Mesh", key(mesh()));
          if (curvedOrphan) {
            const auto types = QJsonDocument::fromJson(
                                   meta["inp_shell_types"].toString().toUtf8())
                                   .object();
            const auto sets =
                QJsonDocument::fromJson(meta["inp_sets"].toString().toUtf8())
                    .object();
            check(types.size() == 4 &&
                      types["11"] == (membrane ? "M3D8R" : "S8R") &&
                      types["37"] == (membrane ? "M3D9R" : "S9R5") &&
                      types["79"] == (membrane ? "M3D6" : "STRI65") &&
                      types["101"] == types["79"] &&
                      sets["N:EDGE"].toArray() == QJsonArray{2, 3, 10} &&
                      sets["N:CENTER"].toArray() == QJsonArray{16},
                  "MCP quadratic types/sets");
            if (mixedGrid)
              check(sets["E:CORE"].toArray() == QJsonArray{12, 80} &&
                        sets["E:PATCH"].toArray() == QJsonArray{11, 12, 37} &&
                        sets["N:SHARED"].toArray() == QJsonArray{1, 2, 5} &&
                        sets["E:UNASSIGNED"].toArray() == QJsonArray{12, 80} &&
                        sets["E:UNASSIGNED_SURFACE"].toArray() ==
                            QJsonArray{11, 37, 79, 101},
                    "mixed set lost from MCP");
          }
          const auto digest = meta["inp_mesh_hash"].toString();
          check(state.keys() == labels &&
                    digest == mesh_snapshot_.mesh_sha256 && digest != initial &&
                    mesh_snapshot_.mesh_path == params(part())["mesh"] &&
                    params(mesh())["path"] == params(part())["mesh"] &&
                    mesh()->data(0, PropertyEditor::kStatusRole).toString() !=
                        "Stale",
                "shell metadata " +
                    QString::fromUtf8(QJsonDocument(meta).toJson()));
          for (auto label : labels)
            check(state[label].toBool(), "MCP flip " + label);
          qInfo().noquote() << batchId << "MCP labels" << labels.join(",")
                            << "hash" << digest;
        };
        mark(mixedGrid ? "查询法向，检查棕紫两面及灰色的两块实体"
             : curvedOrphan
                 ? "查询单元法向，检查弧边外凸区域与紫色的 37 号单元"
                 : "常规查询壳法向，核对四个单元，编号 37 背向观察者");
        queryDirections(true);
        colors("initial", "BPBB");
        button("opCancel");
        const auto before = model_session_.revision();
        if (orphanAngle) {
          mark("指派单元法向，按角度选取，零度只选起始单元");
          button("elementNormal");
          if (mixedGrid) {
            click(surface, pos(-40, -40));
            wait(650);
            check(findChild<QLabel *>("operationHint")->text().contains("已选 0"),
                  "solid selected");
            qInfo("E07BQ solid pick excluded");
          }
          select("shellPickMethod", 1);
          auto angle =
              qobject_cast<QDoubleSpinBox *>(widget("shellAngleLimit"));
          check(angle && angle->minimum() == 0 && angle->maximum() == 90,
                "angle range");
          if (quadraticShell) {
            auto pickLimit = [&](double value, int expected) {
              angle->setValue(value);
              click(surface, pos(-40, -26));
              count(expected);
            };
            pickLimit(0, 1);
            mark("中心抬高四个单位，输入 21 度，选区停在第一条共边");
            pickLimit(21, 1);
            mark("输入 22 度，选中两片四边形壳");
            pickLimit(22, 2);
            mark("输入 66 度，停在第二条共边");
            pickLimit(66, 2);
            mark("输入 67 度，加入 79，重合边中点编号不同的 101 不加入");
            pickLimit(67, 3);
          } else {
            angle->setValue(0);
            click(surface, pos(-40));
            count(1);
            mark("阈值为 45 度，选中共面壳，在折边停止");
            angle->setValue(45);
            click(surface, pos(-40));
            count(2);
            mark("调到 46 度，跨过折边，单点相连的三角形不加入");
            angle->setValue(46);
            click(surface, pos(-40));
            count(3);
          }
          auto modify = [&](QPoint p, Qt::KeyboardModifiers mods) {
            pointer = mapFromGlobal(surface->mapToGlobal(p));
            for (auto type :
                 {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
              QMouseEvent e(type, p, surface->mapToGlobal(p), Qt::LeftButton,
                            type == QEvent::MouseButtonPress ? Qt::LeftButton
                                                             : Qt::NoButton,
                            mods);
              QApplication::sendEvent(surface, &e);
            }
          };
          mark("Shift 加选单元 101，Ctrl 移除，保持三个单元");
          modify(curvedOrphan ? pos(40, 12, 8) : pos(40, 26),
                 Qt::ShiftModifier);
          count(4);
          modify(curvedOrphan ? pos(40, 12, 8) : pos(40, 26),
                 Qt::ControlModifier);
          count(3);
          mark("中键完成，点击选择法向，以 11 号单元为参考");
          doneTool();
          button("shellSelectNormal");
          check(!widget("shellConfirmNormal")->isEnabled(), "no reference");
          click(surface, pos(-40));
          wait(1090);
          outline(true);
          check(model_session_.revision() == before, "reference must await OK");
          mark("确定后仅 37 反向，四个单元正面均为棕色");
          button("shellConfirmNormal");
          colors("aligned", "BBBB");
          doneTool();
          rpc({"37"});
        } else {
          mark(membrane ? "网格 → 方向 → 法向，在外凸弧边内点选膜单元 11"
                        : "网格 → 方向 → 法向，逐个选择单元 11");
          meshDirections(true, id);
          check(combo("shellPickMethod")->currentIndex() == 0,
                "individual default");
          click(surface, pos(-40, membrane ? -26 : 0));
          count(1);
          doneTool();
          mark("取消本次操作，核对连接、会话版本和网格摘要");
          button("opCancel");
          check(model_session_.revision() == before &&
                    initial == mesh_snapshot_.mesh_sha256,
                "cancel mutation");
          mark(mixedGrid ? "选择含实体的 PATCH，确认只选两片膜"
                         : "再进法向指派，从单元集选 PATCH，点击继续");
          module_tabs_->setCurrentIndex(2);
          wait(660);
          button("elementNormal");
          button("chooseSets");
          auto list = visibleList("regionSets");
          auto hits = list->findItems("PATCH", Qt::MatchExactly);
          if (mixedGrid)
            check(
                list->findItems("CORE", Qt::MatchExactly).isEmpty() &&
                    list->findItems("UNASSIGNED", Qt::MatchExactly).isEmpty() &&
                    list->findItems("UNASSIGNED_SURFACE", Qt::MatchExactly)
                            .size() == 1,
                "solid-only set advertised");
          check(hits.size() == 1 &&
                    list->findItems("EDGE", Qt::MatchExactly).isEmpty(),
                "sets filtered");
          click(list->viewport(), list->visualItemRect(hits.first()).center());
          wait(730);
          button("chooseSetOk");
          count(2);
          mark(membrane ? "反转两片四边形膜，检查弧形边与中心节点"
                        : "全部反转，只交换两片四边形壳的正反面");
          button("shellFlipAll");
          colors("flipped", "PBBB");
          mark(membrane ? "继续选择 TIPS，反转两片六节点三角形膜"
                        : "在自动重开的集合列表选 TIPS，反转两片三角形壳");
          auto more = visibleList("regionSets");
          auto tips = more->findItems("TIPS", Qt::MatchExactly);
          check(tips.size() == 1, "set continuation");
          click(more->viewport(), more->visualItemRect(tips.first()).center());
          wait(870);
          button("chooseSetOk");
          count(2);
          button("shellFlipAll");
          colors("tips", "PBPP");
          mark("切回视口，空选中键结束");
          check(visibleList("regionSets"), "set continuation");
          button("chooseSets");
          doneTool();
          rpc({"101", "11", "37", "79"});
        }
        check(model_session_.revision() == before + (orphanAngle ? 1 : 2),
              "one change per flip");
        mark("保存并重新打开工程，核对单元方向和 MCP 网格摘要");
        check(save_project(path) && load_project(path), "shell reload");
        wait(960);
        enter();
        queryDirections(true);
        colors("reopen", orphanAngle ? "BBBB" : "PBPP");
        button("opCancel");
        rpc(orphanAngle ? QStringList{"37"}
                        : QStringList{"101", "11", "37", "79"});
        mark(mixedGrid ? "导出 INP，核对实体连接、混合集与共享节点" : "导出当前网格为 INP，核对连接次序、单元类型和集合");
        auto exportMesh = [&](bool original) {
          auto dest = dir + (original ? "/original.inp" : "/changed.inp");
          findChild<QAction *>("exportPart")->trigger();
          wait(660);
          select("exchangeKind", 4);
          auto list = combo("exchangeSource");
          select("exchangeSource", list->findText(mesh()->text(0)));
          if (original)
            button("exportOriginalInp");
          field("exchangePath", dest);
          wait(860);
          button("exportFile");
          wait(1100);
          QFile file(dest);
          check(file.open(QIODevice::ReadOnly), "export INP");
          auto bytes = file.readAll();
          button("caeClose");
          return bytes;
        };
        auto output = exportMesh(false);
        if (mixedGrid) {
          auto compact = output;
          compact.replace(" ", "").replace(",\n", ",");
          check(compact.contains(
                    membrane
                        ? "*Element,type=C3D20\n12,22,23,24,25,26,27,2,1,31,32,"
                          "33,34,35,36,37,38,39,40,41,42\n"
                        : "*Element,type=C3D8\n12,22,23,24,25,26,27,2,1\n") &&
                    compact.contains(membrane
                                         ? "*Element,type=C3D4\n80,28,29,5,30\n"
                                         : "*Element,type=C3D10\n80,28,29,5,30,"
                                           "31,32,33,34,35,36\n") &&
                    compact.contains("elset=CORE\n12,80\n") &&
                    compact.contains("nset=SHARED\n1,2,5\n"),
                "mixed connectivity " + QString::fromUtf8(output));
        }
        if (curvedOrphan) {
          check(
              output.contains(membrane ? "11, 1, 4, 3, 2, 12, 11, 10, 9\n"
                                       : "11, 1, 2, 3, 4, 9, 10, 11, 12\n") &&
                  output.contains("37, 2, 5, 6, 3, 15, 14, 13, 10, 16\n") &&
                  output.contains(membrane ? "79, 5, 6, 7, 14, 18, 17\n"
                                           : "79, 5, 7, 6, 17, 18, 14\n") &&
                  output.contains(membrane ? "101, 6, 8, 7, 21, 20, 19\n"
                                           : "101, 6, 7, 8, 19, 20, 21\n") &&
                  output.contains(membrane ? "type=M3D9R\n" : "type=S9R5\n") &&
                  output.contains(membrane ? "type=M3D8R\n" : "type=S8R\n") &&
                  output.contains(membrane ? "type=M3D6\n" : "type=STRI65\n") &&
                  output.contains("nset=EDGE\n2, 3, 10") &&
                  output.contains("nset=CENTER\n16") &&
                  output.contains(mixedGrid ? "elset=PATCH\n11, 12, 37"
                                            : "elset=PATCH\n11, 37") &&
                  output.contains("elset=TIPS\n79, 101"),
              "quadratic export " + QString::fromUtf8(output));
        } else
          check(output.contains(orphanAngle ? "11, 1, 2, 3, 4"
                                            : "11, 1, 4, 3, 2") &&
                    output.contains("37, 2, 5, 6, 3") &&
                    output.contains(orphanAngle ? "79, 5, 7, 6"
                                                : "79, 5, 6, 7") &&
                    output.contains(orphanAngle ? "101, 6, 8, 9"
                                                : "101, 6, 9, 8") &&
                    output.contains("type=S4\n") &&
                    output.contains("type=S4R") && output.contains("type=S3") &&
                    output.contains("elset=PATCH\n11, 37") &&
                    output.contains("nset=EDGE\n2, 3") &&
                    output.contains("elset=TIPS\n79, 101"),
                "connectivity " + QString::fromUtf8(output));
        if (orphanSet) {
          mark("另存导入时的 INP 原件，逐字节核对原始数据");
          check(exportMesh(true) == source, "original inp");
        }
        check(input.open(QIODevice::ReadOnly) && input.readAll() == source,
              "input changed");
        if (curvedOrphan) {
          if (mixedGrid) {
            qInfo("E07BQ PASS mixed solids unchanged, shell/membrane normals, "
                  "sets, MCP and INP");
            mcpCheck();
            qInfo("%s PASS", membrane ? "part_ui_e07_mixed_membrane"
                                      : "part_ui_e07_mixed_shell");
            return;
          }
          qInfo("E07BP PASS curved pick, quadratic INP labels, midside and "
                "center nodes, MCP and sets");
          mcpCheck();
          qInfo("%s PASS", membrane ? "part_ui_e07_membrane_flip"
                                    : "part_ui_e07_quadratic_shell");
          return;
        }
        qInfo("E07BO PASS shell INP connectivity, S3 S4 S4R, ELSET, NSET and "
              "unchanged source");
        mcpCheck();
        qInfo("%s PASS", orphanAngle ? "part_ui_e07_orphan_angle"
                                     : "part_ui_e07_orphan_set");
        return;
      }
      auto createPart = [&](QString shape) {
        module_tabs_->setCurrentIndex(1);
        wait();
        partDialog(false, shape);
        if (shape == "Shell") {
          tool("rect");
          coord(-50, -30);
          coord(50, 30);
        } else {
          tool("line");
          coord(-50, 0);
          coord(50, 0);
          doneTool();
          doneTool();
        }
        button("sketchDone");
        wait(850);
        auto root = find_root_item("Parts");
        check(root->childCount() == (shape == "Shell" ? 1 : 2),
              "part " + shape + " " + unexpected);
        auto p = root->child(root->childCount() - 1);
        check(!params(p)["region_groups"].toString().isEmpty(), "empty groups");
        model_tree_->setCurrentItem(p);
        module_tabs_->setCurrentIndex(2);
        wait();
      };
      check(!findChild<QWidget *>("materialPageScroll") &&
                !findChild<QWidget *>("sectionPageScroll"),
            "legacy property pages");
      mark("创建三维平面壳，进入属性模块");
      createPart("Shell");
      mark("打开无物理组的旧壳网格，确认恢复面域，保留原文件");
      auto shellPart = [&] { return find_root_item("Parts")->child(0); };
      auto legacy = dir + "/legacy.msh";
      std::string previous;
      gmsh::model::getCurrent(previous);
      gmsh::model::add("legacy");
      gmsh::merge(params(shellPart())["mesh"].toString().toStdString());
      gmsh::model::removePhysicalName(
          params(shellPart())["region_groups"].toString().toStdString());
      gmsh::model::removePhysicalGroups();
      gmsh::write(legacy.toStdString());
      gmsh::model::remove();
      gmsh::model::setCurrent(previous);
      auto readMesh = [](QString path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
      };
      auto before = readMesh(legacy);
      ModelEdit old;
      old.kind = "Parts";
      old.action = ModelEdit::Patch;
      old.id = model_tree_adapter_->id_for_item(shellPart());
      old.name = shellPart()->text(0);
      old.params = {{"mesh", legacy}, {"region_groups", ""}};
      check(!before.isEmpty() &&
                apply_model_edits({old}, ModelSession::Draft).ok,
            "legacy fixture");
      model_tree_->setCurrentItem(shellPart());
      module_tabs_->setCurrentIndex(2);
      wait(500);
      button("assignSection");
      wait(770);
      button("migrateRegions");
      wait(700);
      auto migrated = params(shellPart());
      auto name = migrated["region_groups"].toString();
      check(!name.isEmpty() && migrated["mesh"] != legacy &&
                readMesh(legacy) == before &&
                mesh_snapshot_.has_group(name, 2) &&
                readMesh(migrated["mesh"].toString()).contains(name.toUtf8()),
            "legacy migration " + name + " " +
                findChild<QLabel *>("operationHint")->text());
      button("opCancel");
      qInfo("R19 PASS legacy shell migrated into a separate mesh, original "
            "unchanged");
      mark("编辑材料，检查塑性应变从零起算，添加密度、热膨胀与热参数");
      button("newMaterial");
      field("materialName", "Plastic");
      select("elasticType", 2);
      field("elasticE", "210000000000");
      field("elasticNu", "0.3");
      auto plastic = qobject_cast<QTableWidget *>(widget("plasticTable"));
      plastic->setItem(0, 0, new QTableWidgetItem("250"));
      plastic->setItem(0, 1, new QTableWidgetItem("0.01"));
      button("materialOk");
      check(!child_count("Materials"), "initial plastic strain");
      plastic->item(0, 0)->setText("250000000");
      plastic->item(0, 1)->setText("0");
      button("plasticAdd");
      plastic->setItem(1, 0, new QTableWidgetItem("320000000"));
      plastic->setItem(1, 1, new QTableWidgetItem("0.02"));
      extraPage("materialDensity", "7850");
      extraPage("materialExpansion", "0.000012");
      extraPage("materialConductivity", "52");
      extraPage("materialHeat", "460");
      wait(1050);
      button("materialOk");
      auto section = [&](QString name, int i, int material, QString value) {
        button("newSection");
        field("sectionName", name);
        select("sectionCategory", i);
        button("sectionContinue");
        select("sectionChoiceMaterial", material);
        if (i != 2)
          field("sectionSize", value);
        wait(580);
        button("sectionOk");
      };
      auto set = [&] {
        button("chooseSets");
        auto list = qobject_cast<QListWidget *>(widget("regionSets"));
        check(list->count() == 1, "set count");
        click(list->viewport(), list->visualItemRect(list->item(0)).center());
        wait(550);
        button("chooseSetOk");
      };
      auto assign = [&](QString name) {
        button("assignSection");
        if (name == "Girder" || name == "Film") {
          auto r = viewer_->renderer_;
          r->SetWorldPoint(0, 0, 0, 1);
          r->WorldToDisplay();
          auto q = r->GetDisplayPoint();
          auto size = viewer_->render_window_->GetSize();
          QPoint point(
              qRound(q[0] * surface->width() / size[0]),
              qRound((size[1] - 1 - q[1]) * surface->height() / size[1]));
          click(surface, point);
          wait(650);
          doneTool();
        } else
          set();
        auto c = combo("assignChoice");
        check(c->findText(name) >= 0 && ((name == "Girder" || name == "Rod")
                                             ? c->findText("Skin") == -1
                                             : c->findText("Skin") >= 0),
              "dimension mismatch");
        c->setCurrentText(name);
        wait(620);
        button("assignOk");
        wait(580);
      };
      auto preview = [&](QString label, QStringList expected) {
        button("previewInput");
        auto text = qobject_cast<QPlainTextEdit *>(widget("propertyInput"))
                        ->toPlainText();
        for (auto key : expected)
          check(text.contains(key), "missing " + key + " in " + text);
        QFile f(dir + "/" + label + ".inp");
        check(f.open(QIODevice::WriteOnly), "save fragment");
        f.write(text.toUtf8());
        f.close();
        wait(1400);
        button("previewClose");
      };
      if (beamQuery) {
        record = !arrows && qEnvironmentVariableIsSet("GMP_PART_RECORD");
        if (record) {
          vertical_split_->setSizes({height() - 205, 170});
          main_split_->setSizes({246, width() - 246, 0});
          recordTourWindow(this, recorder, clock, pointer, clip);
        }
        mark("创建线部件，画一段直线和相邻的半圆弧");
        module_tabs_->setCurrentIndex(1);
        partDialog(false, "Wire");
        tool("line");
        coord(-40, -32);
        coord(-40, 0);
        doneTool();
        doneTool();
        tool("arc");
        coord(0, 0);
        coord(40, 0);
        coord(-40, 0);
        button("sketchDone");
        wait(800);
        auto wire = [&] { return find_root_item("Parts")->child(1); };
        check(wire(), "missing wire");
        const auto wireId = key(wire());
        model_tree_->setCurrentItem(wire());
        module_tabs_->setCurrentIndex(2);
        wait(800);
        if (missingWire) {
          const auto revision = model_session_.revision();
          auto sets = [&] { return find_root_item("Selections"); };
          const int original = sets()->childCount();
          mark("工具 → 查询 → 缺失截面的区域，查看两条红色边");
          queryMissing(2, "wire");
          mark("不勾选保存，确认后模型不变");
          wait(1080);
          button("missingOk");
          wait(1000);
          mark("再次查询，勾选保存后取消");
          queryMissing(2, "cancel");
          button("saveMissingSet");
          wait(680);
          button("missingOkCancel");
          check(revision == model_session_.revision() && sets()->childCount() == original,
                "cancel modified model");
          mark("采用默认名称保存两条边，核对集合成员");
          queryMissing(2, "default");
          button("saveMissingSet");
          auto name = qobject_cast<QLineEdit *>(widget("missingSetName"))->text();
          wait(1050);
          button("missingOk");
          check(sets()->childCount() == original + 1 && sets()->child(original)->text(0) == name,
                "default set not created " + name);
          auto setId = key(sets()->child(original));
          auto data = rpcFields("Selections", setId);
          const auto regions = rpcFields("Parts", wireId)["region_groups"].toString().split(' ', Qt::SkipEmptyParts);
          check(data["type"] == "PartSet" && data["part_id"] == wireId && regions.size() == 2 &&
                    data["part_regions"].toObject()["1"].toArray() == QJsonArray::fromStringList(regions),
                "wire set mismatch " + QString::fromUtf8(QJsonDocument(data).toJson()));
          mark("重复名称被拒绝，保留原有集合");
          model_tree_->setCurrentItem(wire());
          module_tabs_->setCurrentIndex(2);
          wait(410);
          auto savedRev = model_session_.revision();
          queryMissing(2, "duplicate");
          button("saveMissingSet");
          field("missingSetName", name);
          button("missingOk");
          wait(1250);
          check(qobject_cast<QLabel *>(widget("missingOkError"))->text().contains("名称已存在") &&
                    model_session_.revision() == savedRev &&
                    rpcFields("Selections", setId) == data, "duplicate accepted");
          button("missingOkCancel");
          mark("创建桁架截面，指定截面积");
          section("Rod", 3, 0, "12.5");
          model_tree_->setCurrentItem(wire());
          module_tabs_->setCurrentIndex(2);
          wait(410);
          mark("选择刚保存的边集，指派桁架截面");
          button("assignSection");
          chooseMissing(name + " · 部件集合", 2);
          button("assignOk");
          model_tree_->setCurrentItem(wire());
          module_tabs_->setCurrentIndex(2);
          wait(410);
          check(rpcFields("Parts", wireId)["section_assignments"].toArray().size() == 2,
                "wire assignment count");
          mark("重新查询，已无缺失区域");
          queryMissing(0, "complete");
          check(rpcFields("Selections", setId) == data, "snapshot changed");
          qInfo("E07BM PASS wire, skip, cancel, default, duplicate, reuse, no missing");
          mcpCheck();
          qInfo("part_ui_e07_missing_wire PASS");
          return;
        }
        auto edges = [&](int index) {
          button("chooseSets");
          auto list = qobject_cast<QListWidget *>(widget("regionSets"));
          check(list->count() == 2, "need two beam regions");
          if (index < 0)
            list->selectAll();
          else
            click(list->viewport(), list->visualItemRect(list->item(index)).center());
          wait(800);
          button("chooseSetOk");
        };
        auto queryBeam = [&](QString stage, int index) {
          const auto rev = model_session_.revision();
          const auto saved = rpcFields("Parts", wireId);
          const auto priorSize = console_->toPlainText().size();
          auto menu = findChild<QMenu *>("toolsMenu");
          auto action = findChild<QAction *>("propertyQueryAction");
          check(action && action->isVisible() && action->isEnabled(), "query unavailable");
          menu->popup(mapToGlobal(QPoint(185, 42)));
          menu->setActiveAction(action);
          wait(800);
          click(menu, menu->actionGeometry(action).center());
          wait(900);
          auto list = qobject_cast<QListWidget *>(widget("propertyQueries"));
          auto matches = list->findItems("梁方向", Qt::MatchExactly);
          check(matches.size() == 1, "missing beam query");
          click(list->viewport(), list->visualItemRect(matches.first()).center());
          wait(700);
          edges(index);
          wait(1400);
          auto report = console_->toPlainText().mid(priorSize);
          check(report.contains("梁方向") && report.count("▶ ") == (index < 0 ? 2 : 1),
                "selection " + report);
          QFile log(dir + "/" + stage + ".txt");
          check(log.open(QIODevice::WriteOnly), "write query");
          log.write(report.toUtf8());
          captureAxes(stage);
          button("opCancel");
          check(rev == model_session_.revision() && saved == rpcFields("Parts", wireId),
                "beam query changed model");
          return report;
        };
        mark("工具 → 查询 → 梁方向，先检查未指派的两条边");
        check(queryBeam("empty", -1).count("未指派截面") == 2, "empty beam");
        mark("创建弹性材料和工字形轮廓");
        button("newMaterial");
        field("materialName", "Aluminium");
        field("elasticE", "70000000000");
        field("elasticNu", "0.3");
        button("materialOk");
        button("caeProfiles");
        select("profileShape", 4);
        field("profileName", "I20");
        button("profileSave");
        button("caeClose");
        mark("创建梁截面 Girder，指派给两条边");
        section("Girder", 2, 0, {});
        button("assignSection");
        edges(-1);
        combo("assignChoice")->setCurrentText("Girder");
        button("assignOk");
        mark("查询单边，消息区列出两处未指派的梁方向");
        check(queryBeam("unset", 0).count("未指派梁方向") == 2, "missing orientation");
        mark("输入斜向参考轴，预览直梁与曲梁的方向");
        button("beamOrientation");
        edges(-1);
        field("beamDirection", "0,1,1");
        wait(750);
        button("directionOk");
        wait(1600);
        button("directionConfirm");
        if (arrows) {
          record = qEnvironmentVariableIsSet("GMP_PART_RECORD");
          if (record) {
            vertical_split_->setSizes({height() - 205, 170});
            main_split_->setSizes({246, width() - 246, 0});
            recordTourWindow(this, recorder, clock, pointer, clip);
          }
          auto layer = findChild<QWidget *>("partOperationOverlay");
          auto screen = [&](double x, double y) {
            auto r = viewer_->renderer_;
            r->SetWorldPoint(x, y, 0., 1.);
            r->WorldToDisplay();
            auto xy = r->GetDisplayPoint();
            auto size = viewer_->render_window_->GetSize();
            return QPointF(xy[0] * layer->width() / size[0],
                           (size[1] - 1 - xy[1]) * layer->height() / size[1]);
          };
          auto inspectArrows = [&](QString stage, int straight, int arc) {
            wait(1150);
            auto image = layer->grab().toImage().convertToFormat(QImage::Format_ARGB32);
            check(image.save(dir + "/" + stage + ".png"), "arrow pixels");
            // Compare cyan arrowhead ink in the two halves of the shaft.
            auto sign = [&](QPointF center, bool horizontal) {
              int negative = 0, positive = 0;
              double scale = image.devicePixelRatio();
              for (int y = 0; y < image.height(); ++y) {
                if (std::abs(y/scale - center.y()) > 30.) continue;
                for (int x = 0; x < image.width(); ++x) {
                  if (std::abs(x/scale - center.x()) > 30.) continue;
                  const auto c = image.pixelColor(x,y);
                  if (c.alpha() < 128 || c.red() > 25 || c.green() < 230 || c.blue() < 230)
                    continue;
                  auto d = horizontal ? x/scale - center.x() : center.y() - y/scale;
                  if (d < -1) ++negative;
                  if (d > 1) ++positive;
                }
              }
              qInfo().noquote() << "E07BN ink" << stage << center << positive << negative;
              check(std::abs(positive - negative) > 8, "no arrow " + stage);
              return positive > negative ? 1 : -1;
            };
            if (straight)
              check(sign(screen(-40,-16), false) == straight, "straight " + stage);
            if (arc)
              check(sign(screen(0,40), true) == arc, "arc " + stage);
            if (!straight && !arc)
              check(sign(screen(30,0), true) == (stage == "axial" ? -1 : 1), "normal " + stage);
          };
          mark("常规查询梁单元切向，检查直边和半圆弧");
          planarCamera(true);
          queryDirections(false);
          inspectArrows("initial", 1, -1);
          button("opCancel");
          mark("指派单元切向，点选直边，中键反转");
          button("elementTangent");
          click(surface, screen(-40,-16).toPoint());
          wait(850);
          doneTool();
          inspectArrows("single", -1, -1);
          const auto before = rpcFields("Parts", wireId);
          auto ids = before["region_groups"].toString().split(' ', Qt::SkipEmptyParts);
          auto flips = before["beam_tangent_reversed"].toObject();
          check(ids.size() == 2 && flips.size() == 1 && flips[ids.first()].toBool(), "wire reversal");
          mark("继续通过集合选择圆弧，反转曲梁切向");
          edges(1);
          inspectArrows("both", -1, 1);
          mark("保持集选择，切回视口后点完成");
          check(visibleList("regionSets")->count() == 2, "repeat sets");
          button("chooseSets");
          wait(900);
          button("opDone");
          mark("核对反向后的梁局部第二轴");
          auto report = queryBeam("changed", -1).replace("-0.0000", "0.0000");
          check(report.contains("n₂ (-1.0000,") && report.contains("n₂ (0.0000, -0.7071, 0.7071)"),
                "beam basis " + report);
          mark("保存重开，检查两条切向和梁方向记录");
          const auto path = dir + "/wire-arrows.gmp.yaml";
          check(save_project(path) && load_project(path), "wire reopen");
          model_tree_->setCurrentItem(wire());
          module_tabs_->setCurrentIndex(2);
          wait(700);
          planarCamera(true);
          auto state = rpcFields("Parts", wireId);
          check(state["beam_tangent_reversed"].toObject().size() == 2 &&
                    state["beam_axes"] == before["beam_axes"], "beam axes overwritten");
          queryDirections(false);
          inspectArrows("reloaded", -1, 1);
          button("opCancel");
          mark("网格 → 方向 → 切向，多选两条边恢复原切向");
          meshDirections(false, wireId);
          planarCamera(true);
          edges(-1);
          inspectArrows("reset", 1, -1);
          button("chooseSetOkCancel");
          doneTool();
          check(rpcFields("Parts", wireId)["beam_tangent_reversed"].toObject().isEmpty(), "reset");
          mark("建立轴对称线部件，在对称轴右侧画竖线");
          module_tabs_->setCurrentIndex(1);
          partDialog(false, "AxisWire");
          tool("line");
          coord(30, -35);
          coord(30, 35);
          button("sketchDone");
          wait(820);
          auto axisPart = find_root_item("Parts")->child(2);
          check(axisPart && params(axisPart)["modeling_space"] == "Axisymmetric", "no axial wire");
          const auto axisId = key(axisPart);
          model_tree_->setCurrentItem(axisPart);
          module_tabs_->setCurrentIndex(2);
          wait(750);
          planarCamera(true);
          mark("查询壳单元法向，向上的线对应向左的法向");
          queryDirections(true);
          inspectArrows("axial", 0, 0);
          button("opCancel");
          mark("反转轴对称法向，核对向右的青色箭头");
          button("elementNormal");
          click(surface, screen(30,0).toPoint());
          wait(780);
          doneTool();
          inspectArrows("axialReverse", 0, 0);
          button("opDone");
          auto data = rpcFields("Parts", axisId);
          check(data["shell_normal_reversed"].toObject().size() == 1 &&
                    !data.contains("beam_tangent_reversed"), "axial flags");
          qInfo("E07BN PASS beam tangent pixels, local axes, repeated selection, reload and axial normal");
          mcpCheck();
          qInfo("part_ui_e07_wire_arrows PASS");
          return;
        }
        mark("保存重开，查询全部梁方向及沿程局部轴");
        const auto path = dir + "/beams.gmp.yaml";
        check(save_project(path) && load_project(path), "beam reopen");
        model_tree_->setCurrentItem(wire());
        module_tabs_->setCurrentIndex(2);
        wait(850);
        const auto report = queryBeam("both", -1);
        check(report.count("参数中点 n₁") == 2 && report.count("Girder") == 2, report);
        auto axes = rpcFields("Parts", wireId)["beam_axes"].toObject();
        QFile json(dir + "/axes.json");
        check(axes.size() == 2 && json.open(QIODevice::WriteOnly), "MCP axes");
        json.write(QJsonDocument(axes).toJson());
        mark("只选一条边，对照高亮与消息区选中标记");
        check(queryBeam("one", 1).count("参数中点 n₁") == 2, "partial report");
        mark("一条边改用桁架截面，保留另一条梁");
        section("Rod", 3, 1, "12.5");
        button("assignSection");
        edges(0);
        combo("assignChoice")->setCurrentText("Rod");
        button("assignOk");
        mark("重查两条边，桁架仅显示杆轴");
        const auto final = queryBeam("truss", -1);
        check(final.count("参数中点 n₁") == 1 && final.count("桁架，仅有杆轴") == 1, final);
        qInfo("E07BL PASS beam query two edges, missing, unset, single, both and truss, MCP unchanged");
        mcpCheck();
        qInfo("part_ui_e07_beam_query PASS");
        return;
      }
      mark("创建均质壳并从集选择面，核对厚度、塑性和热参数关键字");
      section("Skin", 1, 0, "2.5");
      assign("Skin");
      if (shellNormal) {
        record = qEnvironmentVariableIsSet("GMP_PART_RECORD");
        if (record) {
          vertical_split_->setSizes({height() - 110, 80});
          main_split_->setSizes({246, width() - 246, 0});
          recordTourWindow(this, recorder, clock, pointer, clip);
        }
        const auto flatId = key(shellPart());
        auto page = [&](QString id) {
          auto state = native_model_rpc("cae_session_get", {});
          const auto rev = model_session_.revision();
          auto result = native_model_rpc(
              "cae_part_faces", {{"session_id", state["session_id"]},
                                 {"project_uuid", state["project_uuid"]},
                                 {"part_id", id},
                                 {"limit", 1}});
          check(result["ok"].toBool() && result["face_count"].toInt() == 1 &&
                    result["shell_face_count"].toInt() == 1 &&
                    result["cell_groups"].toArray().isEmpty() &&
                    !result.contains("next_offset") &&
                    std::abs(result["shell_area"].toDouble() - 6000.) < 1e-5 &&
                    rev == model_session_.revision(),
                "pure shell MCP " +
                    QString::fromUtf8(QJsonDocument(result).toJson()));
          return result["faces"].toArray().first().toObject();
        };
        auto openDirection = [&] {
          button("materialOrientation");
          set();
          check(combo("materialCsys")->currentIndex() == 0 &&
                    combo("materialDefinition")->currentIndex() == 0,
                "expected global coordinate system");
        };
        QString confirmation;
        auto inspect = [&](QString id, int a, int degrees, bool flat) {
          const auto face = page(id);
          const auto group = face["shell_region"].toString();
          auto part = rpcFields("Parts", id);
          check(!group.isEmpty() && group == face["shell_group"] &&
                    !face["effective_section_id"].toString().isEmpty() &&
                    part["material_normal_axes"].toObject()[group].toInt() ==
                        a &&
                    face["material_normal_axis"].toInt() == a &&
                    face["material_angle"].toDouble() == degrees,
                "MCP normal axis");
          const auto n = face["normal"].toArray();
          auto one = face["material_direction_1"].toArray();
          auto two = face["material_direction_2"].toArray();
          auto base = face["material_axis"].toArray();
          check(n.size() == 3 && one.size() == 3 && two.size() == 3 &&
                    base.size() == 3,
                "missing directions");
          // Build the expected vector directly in part coordinates.
          double v[3] = {};
          v[a % 3] = std::cos(degrees * M_PI / 180.);
          v[(a + 1) % 3] = std::sin(degrees * M_PI / 180.);
          double projection = 0., len = 0.;
          for (int j = 0; j < 3; ++j) {
            check(std::abs(n[j].toDouble() -
                           (flat ? double(j == 2) : 1. / std::sqrt(3.))) <
                          1e-7 &&
                      base[j].toDouble() == double(j == a % 3),
                  "unexpected frame or surface normal");
            projection += v[j] * n[j].toDouble();
          }
          for (int j = 0; j < 3; ++j) {
            v[j] -= projection * n[j].toDouble();
            len += v[j] * v[j];
          }
          for (int j = 0; j < 3; ++j) {
            int k = (j + 1) % 3, l = (j + 2) % 3;
            check(std::abs(one[j].toDouble() - v[j] / std::sqrt(len)) < 1e-7 &&
                      std::abs(two[j].toDouble() - (n[k].toDouble() * v[l] -
                                                    n[l].toDouble() * v[k]) /
                                                       std::sqrt(len)) < 1e-7,
                  "projection or handedness");
          }
          const auto label =
              flat ? QString("Flat") : "Slope" + QString::number(a);
          QFile file(dir + "/" + label + ".json");
          auto bytes = QJsonDocument(face).toJson();
          check(file.open(QIODevice::WriteOnly) &&
                    file.write(bytes) == bytes.size(),
                "MCP capture");
          if (!confirmation.isEmpty()) {
            for (const auto &vector : {one, two}) {
              QStringList components;
              for (auto x : vector)
                components << QString::number(x.toDouble(), 'f', 4);
              check(confirmation.contains("(" + components.join(", ") + ")"),
                    "confirmation differs from MCP " + confirmation);
            }
            confirmation.clear();
          }
          qInfo("E07BE PASS axis %d angle %d, shell area 6000, direction 1 "
                "(%.7f, %.7f, %.7f), right handed",
                a, degrees, one[0].toDouble(), one[1].toDouble(),
                one[2].toDouble());
        };
        auto apply = [&](int a, int degrees) {
          button("materialNormal" + QString::number(a));
          qobject_cast<QDoubleSpinBox *>(widget("materialAngle"))
              ->setValue(degrees);
          wait(1300);
          button("directionOk");
          confirmation =
              qobject_cast<QLabel *>(widget("materialProjection"))->text();
          check(confirmation.contains("部件坐标") &&
                    confirmation.count('(') == 2,
                "no confirmation values");
          wait(2200);
          button("directionConfirm");
        };
        if (sides) {
          mark("给平壳指定材料方向，绕第三轴旋转三十度");
          openDirection();
          apply(3, 30);
          const auto original = page(flatId);
          auto readNormal = [&](bool flip) {
            auto face = page(flatId);
            auto n = face["shell_normal"].toArray();
            check(face["shell_normal_reversed"].isBool() &&
                      face["shell_normal_reversed"].toBool() == flip &&
                      n.size() == 3 && n[2].toDouble() == (flip ? -1. : 1.) &&
                      face["normal"] == original["normal"] &&
                      face["material_direction_1"] == original["material_direction_1"],
                  "geometry or axis changed " + QString::fromUtf8(QJsonDocument(face).toJson()));
            auto second = face["material_direction_2"].toArray();
            auto expected = original["material_direction_2"].toArray();
            check(second.size() == 3 && expected.size() == 3, "missing material axis");
            for (int i = 0; i < 3; ++i)
              check(std::abs(second[i].toDouble() - expected[i].toDouble() *
                                 (flip ? -1 : 1)) < 1.e-7, "normal did not drive material");
            qInfo("E07BN shell normal Z %d material second %.6f %.6f",
                  flip ? -1 : 1, second[0].toDouble(), second[1].toDouble());
          };
          auto tint = [&](QString stage, bool brown) {
            wait(780);
            auto image = viewer_->vtk_widget_->grabFramebuffer().convertToFormat(QImage::Format_RGB32);
            check(image.save(dir + "/" + stage + ".png"), "shell framebuffer");
            auto c = image.pixelColor(image.width()/2, image.height()/2);
            qInfo().noquote() << "E07BN shell tint" << stage << c.name();
            check(brown ? c.red() > c.green() + 40 && c.green() > c.blue() + 20
                        : c.blue() > c.red() + 25 && c.red() > c.green() + 40,
                  stage + " side " + c.name());
          };
          readNormal(false);
          planarCamera(true);
          const auto count = viewer_->renderer_->GetActors()->GetNumberOfItems();
          auto visible = viewer_->actor_->GetVisibility();
          auto restored = [&] {
            check(viewer_->actor_->GetVisibility() == visible &&
                      viewer_->renderer_->GetActors()->GetNumberOfItems() == count,
                  "render style not restored");
          };
          mark("工具 → 查询 → 壳单元法向，查看棕色正面");
          queryDirections(true);
          tint("front", true);
          mark("转到背面，检查紫色着色");
          planarCamera(false);
          tint("back", false);
          mark("退出查询，恢复原显示和视角控制");
          button("opCancel");
          restored();
          planarCamera(true);
          mark("指派单元法向，点选壳面，中键反向");
          button("elementNormal");
          click(surface, surface->rect().center());
          wait(950);
          doneTool();
          tint("reverse", false);
          readNormal(true);
          mark("空选时中键结束，检查材料局部轴已更新");
          doneTool();
          restored();
          wait(1350);
          mark("保存重开，核对几何法向和单元法向");
          auto path = dir + "/sides.gmp.yaml";
          check(save_project(path) && load_project(path), "sides reopen");
          model_tree_->setCurrentItem(shellPart());
          module_tabs_->setCurrentIndex(2);
          wait(780);
          planarCamera(true);
          readNormal(true);
          queryDirections(true);
          tint("reloaded", false);
          button("opCancel");
          mark("通过集合选择同一壳面，继续后再次反向");
          button("elementNormal");
          set();
          tint("reset", true);
          readNormal(false);
          check(visibleList("regionSets")->count() == 1, "repeat shell selection");
          button("chooseSetOkCancel");
          button("opDone");
          mark("网格 → 方向 → 法向，检查另一入口");
          meshDirections(true, flatId);
          planarCamera(true);
          tint("mesh", true);
          click(surface, surface->rect().center());
          wait(780);
          doneTool();
          tint("meshReverse", false);
          readNormal(true);
          mark("再次点选壳面反向，中键结束");
          click(surface, surface->rect().center());
          wait(720);
          doneTool();
          tint("meshRestore", true);
          doneTool();
          readNormal(false);
          module_tabs_->setCurrentIndex(2);
          wait(600);
          planarCamera(true);
          mark("复查正面，并验证退出时未修改模型");
          auto rev = model_session_.revision();
          queryDirections(true);
          tint("checked", true);
          button("opCancel");
          check(rev == model_session_.revision() && page(flatId) == original,
                "normal roundtrip");
          qInfo("E07BN PASS brown and purple framebuffer, viewport and set, section basis, MCP, reload");
          mcpCheck();
          qInfo("part_ui_e07_shell_sides PASS");
          return;
        }
        mark("水平壳选择全局坐标系，核对默认法向轴三");
        openDirection();
        auto checked = [&](int a) {
          return qobject_cast<QRadioButton *>(
                     widget("materialNormal" + QString::number(a)))
              ->isChecked();
        };
        check(checked(3), "initial normal");
        auto rev = model_session_.revision();
        mark("误选切向的轴一，检查提示与原有指派");
        button("materialNormal1");
        button("directionOk");
        wait(1600);
        check(findChild<QLabel *>("operationHint")->text().contains("法向轴") &&
                  rev == model_session_.revision() &&
                  !rpcFields("Parts", flatId).contains("material_normal_axes"),
              "invalid normal committed");
        mark("改回轴三，旋转三十度后检查第一方向");
        apply(3, 30);
        inspect(flatId, 3, 30, true);
        mark("预览水平壳的坐标基、轴三和三十度");
        preview("Flat",
                {"*ORIENTATION, NAME=Ori_1\n1, 0, 0, 0, 1, 0\n3, 30\n"});
        mark("载入斜壳测试件，法向三个分量相同");
        module_tabs_->setCurrentIndex(1);
        auto mesh = dir + "/tilt.msh", brep = dir + "/tilt.brep";
        gmsh::model::getCurrent(previous);
        gmsh::model::add("tilt");
        auto tag = gmsh::model::occ::addRectangle(-50, -30, 0, 100, 60);
        gmsh::model::occ::rotate({{2, tag}}, 0, 0, 0, -1, 1, 0,
                                 std::acos(1. / std::sqrt(3.)));
        gmsh::model::occ::synchronize();
        gmsh::write(brep.toStdString());
        gmsh::model::addPhysicalGroup(2, {tag}, -1, "Sloping");
        gmsh::model::mesh::generate(2);
        gmsh::write(mesh.toStdString());
        gmsh::model::remove();
        gmsh::model::setCurrent(previous);
        ModelEdit sloping;
        sloping.kind = "Parts";
        sloping.name = "Slope";
        sloping.params = {{"region_dim", 2},
                          {"region_groups", "Sloping"},
                          {"base_shape", "Shell"},
                          {"mesh", mesh},
                          {"brep", brep}};
        check(apply_model_edits({sloping}, ModelSession::Draft).ok,
              "sloping shell");
        model_tree_adapter_->project_document();
        refresh_part_tree();
        auto focusSlope = [&] {
          auto row = find_root_item("Parts")->child(1);
          model_tree_->setCurrentItem(row);
          module_tabs_->setCurrentIndex(2);
          wait(1000);
          return key(row);
        };
        const auto slopeId = focusSlope();
        assign("Skin");
        for (int a : {1, 2, 3}) {
          const int degrees = a == 2 ? -30 : 30;
          mark(QString("选择轴 %1，旋转 %2 度后投影轴 %3")
                   .arg(a)
                   .arg(degrees)
                   .arg(a % 3 + 1));
          openDirection();
          check(checked(a == 1 ? 3 : a - 1), "reopen axis");
          apply(a, degrees);
          inspect(slopeId, a, degrees, false);
          mark(QString("检查方向关键字的原始坐标基和法向轴 %1").arg(a));
          preview(
              "Slope" + QString::number(a),
              {QString("*ORIENTATION, NAME=Ori_1\n1, 0, 0, 0, 1, 0\n%1, %2\n")
                   .arg(a)
                   .arg(degrees)});
          auto path = dir + "/normal" + QString::number(a) + ".gmp.yaml";
          check(save_project(path) && load_project(path) &&
                    focusSlope() == slopeId,
                "axis reload");
          inspect(slopeId, a, degrees, false);
          inspect(flatId, 3, 30, true);
        }
        mark("切换到指定参考向量，清除原法向轴选择");
        openDirection();
        select("materialDefinition", 1);
        field("beamDirection", "1,1,0");
        button("directionOk");
        wait(1200);
        button("directionConfirm");
        auto face = page(slopeId);
        check(!face.contains("material_normal_axis") &&
                  !face.contains("material_direction_1") &&
                  !rpcFields("Parts", slopeId)["material_normal_axes"]
                       .toObject()
                       .contains("Sloping"),
              "stale axis after vector assignment");
        mark("再试轴一，取消预览，保留已确认的向量");
        rev = model_session_.revision();
        button("materialOrientation");
        set();
        check(combo("materialDefinition")->currentIndex() == 1,
              "vector mode lost");
        select("materialDefinition", 0);
        button("materialNormal1");
        button("directionOk");
        wait(1200);
        qobject_cast<QDialog *>(widget("materialProjection")->window())
            ->reject();
        wait(900);
        check(rev == model_session_.revision() && page(slopeId) == face,
              "cancelled preview changed material orientation");
        qInfo("E07BE PASS preview matches MCP, cancel preserves vector and "
              "revision");
        qInfo("E07BE PASS reject tangent, preserve flat, three inclined "
              "normals, reload and reset");
        mcpCheck();
        qInfo("part_ui_e07_shell_normal PASS");
        return;
      }
      mark("指派 → 材料方向，拒绝面法线后输入平面内对角线，预览并确认");
      button("materialOrientation");
      set();
      select("materialDefinition", 1);
      field("beamDirection", "0,0,1");
      button("directionOk");
      check(findChild<QLabel *>("operationHint")->text().contains("面法向"),
            "parallel normal");
      field("beamDirection", "1,1,0");
      button("directionOk");
      wait(1150);
      button("directionConfirm");
      preview("Skin",
              {"*ORIENTATION, NAME=Ori_1", "ORIENTATION=Ori_1", "0.70710678",
               "*SHELL SECTION", "\n2.5", "*PLASTIC", "320000000, 0.02",
               "*DENSITY", "*EXPANSION", "*CONDUCTIVITY", "*SPECIFIC HEAT"});
      mark("切换超弹性材料，指派膜截面并核对最后生效的属性");
      button("newMaterial");
      field("materialName", "Rubber");
      select("elasticType", 3);
      qobject_cast<QPlainTextEdit *>(widget("materialData"))
          ->setPlainText("2.5, 0.01");
      wait(710);
      button("materialOk");
      section("Film", 4, 1, "0.4");
      assign("Film");
      preview("Film", {"*MEMBRANE SECTION", "ORIENTATION=Ori_1",
                       "*HYPERELASTIC, NEO HOOKE", "\n0.4"});
      mark("检查一阶超泡沫与一般各向异性，按顺序核对 21 个刚度分量");
      auto behavior = [&](QString name, int k, QString data, int index,
                          QString keyword) {
        button("newMaterial");
        field("materialName", name);
        select("elasticType", k);
        qobject_cast<QPlainTextEdit *>(widget("materialData"))
            ->setPlainText(data);
        wait(730);
        button("materialOk");
        section(name + "Layer", 1, index, "1.2");
        assign(name + "Layer");
        preview(name, {keyword});
      };
      behavior("Foam", 4, "0.5, 2, 0.1", 2, "*HYPERFOAM, N=1");
      behavior("Crystal", 5, "10 1 10 1 1 10 0 0 0 3 0 0 0 0 3 0 0 0 0 0 3", 3,
               "*ELASTIC, TYPE=ANISOTROPIC");
      mark("创建线部件及弹性材料，复核七种轮廓的面积、惯性矩和扭转常数");
      createPart("Wire");
      button("newMaterial");
      field("materialName", "Aluminium");
      field("elasticE", "70000000000");
      field("elasticNu", "0.3");
      button("materialOk");
      button("caeProfiles");
      const double reference[][4] = {
          {200, 1666.666667, 6666.666667, 4573.633542},
          {314.159265, 7853.981634, 7853.981634, 15707.963268},
          {59.690260, 2700.984284, 2700.984284, 5401.968568},
          {56, 898.666667, 2778.666667, 2088.642857},
          {48, 856, 1334, 16},
          {48, 856, 1935.666667, 16},
          {29, 217.589080, 1227.589080, 9.666667}};
      for (int i = 0; i < 7; ++i) {
        select("profileShape", i);
        int j = 0;
        for (auto key : {"area", "ix", "iy", "j"})
          check(std::abs(widget("profileResult")->property(key).toDouble() -
                         reference[i][j++]) < 1e-5,
                QString("profile %1 %2").arg(i).arg(key));
      }
      qInfo("R19 PASS shell membrane material axes normal rejected keyword "
            "projection");
      mark("箱形轮廓加厚至 4 mm，再逼近实心矩形，校核扭转常数");
      select("profileShape", 3);
      field("profileT", "4");
      wait(850);
      auto j = [&] {
        return widget("profileResult")->property("j").toDouble();
      };
      double thickJ = j();
      check(thickJ > 2088.64 && thickJ < 4573.64, "thick box torsion");
      field("profileT", "4.999");
      wait(950);
      qInfo() << "R19 torsion box t4" << thickJ << "t4.999" << j()
              << "reference" << reference[0][3];
      check(std::abs(j() / reference[0][3] - 1) < .003, "solid limit");
      mark("工字、槽形和角形厚壁截面，核对两级网格的扭转常数");
      field("profileT", "4");
      QFile convergence(dir + "/torsion.txt");
      check(convergence.open(QIODevice::WriteOnly), "torsion output");
      for (int k = 4; k <= 6; ++k) {
        select("profileShape", k);
        double coarse = cae_profile::calculate(k, 20, 10, 4, 64).J;
        double fine = j();
        auto line = QString("%1 %2 %3")
                        .arg(QString("ICL").mid(k - 4, 1))
                        .arg(coarse, 0, 'g', 12)
                        .arg(fine, 0, 'g', 12);
        qInfo().noquote() << "R19B torsion" << line;
        check(std::abs(coarse / fine - 1) < .02 &&
                  std::abs(fine / QList<double>{940.61345, 879.48191,
                                                518.94268}[k - 4] -
                           1) < .01,
              "torsion convergence " + line);
        convergence.write(line.toUtf8() + "\n");
        wait(740);
      }
      convergence.close();
      field("profileT", "1");
      mark("保存工字形轮廓，创建梁截面，检查边域只提供兼容截面");
      select("profileShape", 4);
      field("profileName", "I20");
      button("profileSave");
      button("caeClose");
      section("Girder", 2, 0, {});
      assign("Girder");
      mark("指派梁截面方向，拒绝平行向量，再确认局部轴并核对输入");
      button("beamOrientation");
      set();
      field("beamDirection", "1,0,0");
      button("directionOk");
      field("beamDirection", "0,1,0");
      button("directionOk");
      wait(900);
      button("directionConfirm");
      preview("Girder", {"*BEAM GENERAL SECTION", "48, 856, 0, 1334, 16",
                         "0, 1, 0", "70000000000, 26923"});
      mark("创建桁架截面，检查截面积和材料，确认 MOOSE 不会降级套用实体截面");
      section("Rod", 3, 4, "12.5");
      assign("Rod");
      preview("Rod", {"*SOLID SECTION", "MATERIAL=Aluminium", "\n12.5"});
      check(build_materials_block(find_root_item("Materials"))
                .trimmed()
                .isEmpty(),
            "global material leak");
      mark("桁架只显示杆轴，尝试指派梁方向应被拒绝");
      button("beamOrientation");
      set();
      check(findChild<QLabel *>("operationHint")->text().contains("桁架"),
            "truss axis");
      button("opCancel");
      module_tabs_->setCurrentIndex(1);
      mark("创建半圆曲梁，沿整条边检查方向，不能只看中点");
      partDialog(false, "Wire");
      tool("arc");
      coord(0, 0);
      coord(40, 0);
      coord(-40, 0);
      button("sketchDone");
      wait(750);
      auto curved = find_root_item("Parts")->child(2);
      check(curved, "curved part");
      model_tree_->setCurrentItem(curved);
      module_tabs_->setCurrentIndex(2);
      wait(680);
      button("assignSection");
      set();
      combo("assignChoice")->setCurrentText("Girder");
      button("assignOk");
      button("beamOrientation");
      set();
      field("beamDirection", "0,1,0");
      button("directionOk");
      check(findChild<QLabel *>("operationHint")->text().contains("切向"),
            "end tangent");
      field("beamDirection", "1,0.45,0");
      button("directionOk");
      check(widget("beamDirection")->isVisible() &&
                findChild<QLabel *>("operationHint")->text().contains("切向"),
            "interior tangent " + findChild<QLabel *>("operationHint")->text());
      mark("沿程五处预览局部轴，确认方向后保存重开，核对梁关键字");
      field("beamDirection", "0,0,1");
      button("directionOk");
      wait(1400);
      button("directionConfirm");
      auto saved = dir + "/curved.gmp.yaml";
      auto curveId = key(find_root_item("Parts")->child(2));
      check(save_project(saved) && load_project(saved), "curved reload");
      module_tabs_->setCurrentIndex(1);
      model_tree_->setCurrentItem(find_root_item("Parts")->child(2));
      module_tabs_->setCurrentIndex(2);
      wait(850);
      check(key(find_root_item("Parts")->child(2)) == curveId,
            "curve identity");
      preview("Curved", {"*BEAM GENERAL SECTION", "0, 0, 1"});
      check(!rpcFields("Parts", curveId)["beam_axes"].toObject().isEmpty(),
            "MCP beam axes");
      qInfo("R19 PASS MCP beam_axes");
      qInfo("R19 PASS curved beam end tangent rejection reload truss axial");
      mark("用半圆草图拉伸圆柱壳，指派壳截面");
      module_tabs_->setCurrentIndex(1);
      partDialog(false, "Cylinder");
      tool("arc");
      coord(0, 0);
      coord(40, 0);
      coord(-40, 0);
      dialog("extrudeDialog", 10, 60, [&] { button("sketchDone"); });
      wait(700);
      auto openPart = [&](int index) {
        module_tabs_->setCurrentIndex(1);
        auto p = find_root_item("Parts")->child(index);
        check(p, "missing part " + QString::number(index) + " " + unexpected);
        model_tree_->setCurrentItem(p);
        module_tabs_->setCurrentIndex(2);
        wait(700);
        return key(p);
      };
      auto shellId = openPart(3);
      assign("Skin");
      mark("圆柱壳拒绝与局部法向平行的参考向量，改用轴向并附加旋转 25°");
      button("materialOrientation");
      set();
      select("materialDefinition", 1);
      field("beamDirection", "0,1,0");
      button("directionOk");
      check(findChild<QLabel *>("operationHint")->text().contains("面法向"),
            "cylinder normal");
      field("beamDirection", "0,0,1");
      qobject_cast<QDoubleSpinBox *>(widget("materialAngle"))->setValue(25);
      wait(860);
      button("directionOk");
      wait(1500);
      button("directionConfirm");
      preview("Cylinder", {"*SHELL SECTION", "ORIENTATION=Ori_1", "3, 25"});
      mark("载入三维样条线夹具，在空间曲梁上指派工字形截面");
      module_tabs_->setCurrentIndex(1);
      auto mesh = dir + "/spatial.msh", brep = dir + "/spatial.brep";
      gmsh::model::add("spatial");
      std::vector<int> poles;
      for (const auto &p : std::vector<std::array<double, 3>>{{0, 0, 0},
                                                              {22, 36, 5},
                                                              {40, -12, 32},
                                                              {66, 19, 48},
                                                              {85, -10, 3}})
        poles.push_back(gmsh::model::occ::addPoint(p[0], p[1], p[2], 3));
      int edgeTag = gmsh::model::occ::addBSpline(poles);
      gmsh::model::occ::synchronize();
      gmsh::write(brep.toStdString());
      gmsh::model::addPhysicalGroup(1, {edgeTag}, -1, "SpatialEdge");
      gmsh::model::mesh::generate(1);
      gmsh::write(mesh.toStdString());
      ModelEdit wire;
      wire.kind = "Parts";
      wire.name = "Spatial";
      wire.params = {{"region_dim", 1},
                     {"region_groups", "SpatialEdge"},
                     {"base_shape", "Wire"},
                     {"mesh", mesh},
                     {"brep", brep}};
      check(apply_model_edits({wire}, ModelSession::Draft).ok,
            "spatial fixture");
      model_tree_adapter_->project_document();
      refresh_part_tree();
      auto beamId = openPart(4);
      button("assignSection");
      set();
      combo("assignChoice")->setCurrentText("Girder");
      button("assignOk");
      mark("沿三维曲线预览局部轴，保存重开核对曲面附加转角与梁参考方向");
      button("beamOrientation");
      set();
      field("beamDirection", "0,0,1");
      button("directionOk");
      wait(1450);
      button("directionConfirm");
      auto path = dir + "/axes.gmp.yaml";
      check(save_project(path) && load_project(path), "spatial reload");
      check(openPart(4) == beamId, "spatial id");
      preview("Spatial",
              {"*BEAM GENERAL SECTION", "ELSET=SpatialEdge", "0, 0, 1"});
      check(openPart(3) == shellId, "cylinder id");
      preview("Cylinder", {"*SHELL SECTION", "ORIENTATION=Ori_1", "3, 25"});
      auto angles = rpcFields("Parts", shellId)["material_angles"].toObject();
      check(angles.size() == 1 && angles.begin().value().toDouble() == 25 &&
                rpcFields("Parts", beamId)["beam_axes"]
                        .toObject()["SpatialEdge"]
                        .toArray()
                        .size() == 3,
            "MCP orientations");
      qInfo("R19B PASS cylinder shell rotation spatial spline beam interior "
            "tangent rejection reload MCP");
      mcpCheck();
      qInfo("part_ui_r07_properties PASS shell membrane beam truss profiles "
            "orientation keywords MCP");
      return;
    }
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
    check(active_sketch_doc_ && active_sketch_doc_->profile_count() == 4 &&
              active_sketch_doc_->entity_count() == 5 &&
              active_sketch_doc_->resolve_axis() == params(features->child(1))["axis_entity_id"].toInt() &&
              active_sketch_doc_->resolve_axis() > 0, "profile edit with default axis");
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
    check(viewer_->mesh_grid_ &&
              viewer_->mesh_grid_->GetNumberOfPoints() == 1 &&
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
    mark("旋转体延迟修改为 300 度，手动重新生成后改回 270 度");
    auto before = params(p->child(1))["brep"];
    part_tree_->expandAll();
    defer = true;
    dialog("extrudeDialog", 270, 300, [&] { openRow(fid); });
    defer = false;
    check(params(f->child(1))["pending"].toBool() &&
              params(p->child(1))["brep"] == before,
          "deferred revolution");
    feature_action_(f->child(1), "regenerate");
    check(!params(f->child(1))["pending"].toBool() &&
              params(f->child(1))["distance"].toDouble() == 300 &&
              params(p->child(1))["brep"] != before && key(f->child(1)) == fid,
          "revolve replay " + findChild<QLabel *>("rebuildNotice")->text());
    wait(900);
    dialog("extrudeDialog", 300, 270, [&] { openRow(fid); });
    mark("重放扫掠基体，核对原路径、实体文件和稳定标识");
    before = params(p->child(2))["brep"];
    feature_action_(f->child(2), "regenerate");
    check(key(f->child(2)) == sweepId &&
              params(f->child(2))["path_sketch"] == pathName &&
              params(p->child(2))["brep"] != before &&
              params(p->child(2))["volume"].toDouble() > 0,
          "sweep replay " + findChild<QLabel *>("rebuildNotice")->text());
    model_tree_->setCurrentItem(p->child(1));
    wait(900);
    qInfo("R16 PASS rigid matrix revolve sweep replay");
    mcpCheck();
    mcpWrite(fid, 270, 4);
    mark("选择旋转体，用 XZ 基准面切分，再把旋转角度从 270 改为 300 度");
    module_tabs_->setCurrentIndex(1);
    model_tree_->setCurrentItem(p->child(1));
    wait(600);
    button("cellPartition");
    auto methods = findChild<QListWidget *>("partitionMethods");
    check(methods && methods->count() >= 2, "partition methods");
    click(methods->viewport(),
          methods->visualItemRect(methods->item(1)).center());
    wait(500);
    auto planes = findChild<QComboBox *>("partitionDatum");
    check(planes && planes->findText("XZ 基准面") >= 0, "principal plane");
    planes->setCurrentIndex(planes->findText("XZ 基准面"));
    button("pickDatum");
    wait(800);
    button("createPartition");
    check(f->childCount() == 5 &&
              params(f->child(4))["parent_feature"] == f->child(1)->text(0),
          "revolve partition");
    auto split = key(f->child(4));
    auto tags = params(f->child(4))["cell_groups"];
    auto previous = params(f->child(4))["brep"];
    part_tree_->expandAll();
    dialog("extrudeDialog", 270, 300, [&] { openRow(fid); });
    check(key(f->child(4)) == split &&
              params(f->child(4))["cell_groups"] == tags &&
              params(f->child(4))["brep"] != previous &&
              params(f->child(1))["distance"].toDouble() == 300,
          "revolve downstream " + findChild<QLabel *>("rebuildNotice")->text());
    qInfo("R16 PASS downstream revolve partition");
    mark("创建离散刚体实体，装配时检查转壳提示并取消");
    module_tabs_->setCurrentIndex(1);
    partDialog(false, "DiscreteRigid");
    tool("rect");
    coord(-20, -15);
    coord(20, 15);
    dialog("extrudeDialog", 10, 30, [&] { button("sketchDone"); });
    check(p->childCount() == 5 &&
              params(p->child(4))["part_type"] == "DiscreteRigid",
          "rigid solid");
    module_tabs_->setCurrentIndex(5);
    wait(600);
    button("instanceCreate");
    auto sources = findChild<QListWidget *>("instanceParts");
    check(sources && sources->count() == 5, "instance sources");
    sources->setCurrentRow(4);
    wait(1100);
    button("instanceOk");
    auto feedback = findChild<QLabel *>("instanceFeedback");
    check(feedback && feedback->text().contains("转换为壳") &&
              !find_root_item("Assembly")->childCount(),
          "invalid rigid instance");
    button("instanceCancel");
    qInfo("R16 PASS discrete rigid instance rejected");
    mark("形状 → 壳 → 从实体，点选后退回上一步，取消并检查原实体");
    module_tabs_->setCurrentIndex(1);
    auto rigid = [&] { return find_root_item("Parts")->child(4); };
    auto conversion = [&] { return find_root_item("Features")->child(6); };
    auto hint = [&] { return findChild<QLabel *>("operationHint")->text(); };
    auto notice = [&] { return findChild<QLabel *>("rebuildNotice")->text(); };
    model_tree_->setCurrentItem(rigid());
    wait(700);
    auto solid = params(rigid())["brep"];
    auto revision = model_session_.revision();
    auto selectCell = [&] {
      button("shellFromSolid");
      wait(700);
      click(surface, surface->rect().center());
      wait(820);
      check(hint().contains("已选 1"), "select solid " + hint());
    };
    selectCell();
    button("opBack");
    check(hint().contains("已选 0"), "back from shell selection");
    button("opCancel");
    check(model_session_.revision() == revision &&
              params(rigid())["brep"] == solid,
          "shell cancel");
    mark("重新点选，按中键完成转换，核对六个壳面和零实体");
    selectCell();
    doneTool();
    wait(900);
    auto checkShell = [&] {
      auto props = params(rigid());
      check(conversion() && params(conversion())["type"] == "ShellFromSolid" &&
                props["region_dim"].toInt() == 2 &&
                props["gmsh_volume_tags"].toList().isEmpty() &&
                props["cell_groups"].toString().isEmpty() &&
                props["region_groups"].toString().split(' ').size() == 6 &&
                std::abs(props["shell_area"].toDouble() - 6600.) < .01,
            "shell topology " + hint() + " " + notice());
      BRep_Builder builder;
      TopoDS_Shape result;
      check(BRepTools::Read(
                result, props["brep"].toString().toUtf8().constData(), builder),
            "read shell");
      TopTools_IndexedMapOfShape bodies, faces;
      TopExp::MapShapes(result, TopAbs_SOLID, bodies);
      TopExp::MapShapes(result, TopAbs_FACE, faces);
      check(bodies.IsEmpty() && faces.Extent() == 6, "shell BREP");
    };
    checkShell();
    auto shellId = key(conversion());
    auto faces = params(rigid())["region_groups"];
    auto suppress = [&] {
      warningGuard.stop();
      bool confirmed = false;
      QTimer timer;
      connect(&timer, &QTimer::timeout, this, [&] {
        if (auto box = qobject_cast<QMessageBox *>(
                QApplication::activeModalWidget())) {
          confirmed = box->text().contains(conversion()->text(0));
          box->button(QMessageBox::Yes)->click();
        }
      });
      timer.start(record ? 950 : 140);
      feature_action_(conversion(), "suppress");
      warningGuard.start();
      check(confirmed, "shell suppression dialog");
      wait(900);
    };
    mark("抑制转壳特征，检查实体体积恢复为 36 000 mm³");
    suppress();
    check(params(conversion())["suppressed"].toBool() &&
              params(rigid())["region_dim"].toInt() == 3 &&
              std::abs(params(rigid())["volume"].toDouble() - 36000) < .01,
          "solid recovery " + notice());
    mark("保存并重开，再恢复转壳特征，检查特征标识和面域");
    auto shellPath = dir + "/shell.gmp.yaml";
    check(save_project(shellPath) && load_project(shellPath), "shell reopen");
    module_tabs_->setCurrentIndex(1);
    model_tree_->setCurrentItem(rigid());
    wait(750);
    feature_action_(conversion(), "resume");
    wait(1100);
    checkShell();
    check(key(conversion()) == shellId &&
              params(rigid())["region_groups"] == faces,
          "shell identity");
    mark("装配 → 创建实例，选择同一个离散刚体，检查实例创建成功");
    module_tabs_->setCurrentIndex(5);
    wait(700);
    button("instanceCreate");
    auto source = findChild<QListWidget *>("instanceParts");
    check(source && source->count() == 5, "rigid instance sources");
    source->setCurrentRow(4);
    wait(1200);
    button("instanceOk");
    wait(900);
    auto assembly = find_root_item("Assembly");
    check(assembly->childCount() == 1 &&
              params(assembly->child(0))["part"] == rigid()->text(0),
          "shell instance");
    mark("已有实例时尝试抑制转壳，检查引用提示，撤销更改");
    module_tabs_->setCurrentIndex(1);
    model_tree_->setCurrentItem(rigid());
    wait(700);
    revision = model_session_.revision();
    suppress();
    check(notice().contains(conversion()->text(0)) &&
              notice().contains(assembly->child(0)->text(0)) &&
              model_session_.revision() == revision,
          "instance protection " + notice());
    button("discardRebuild");
    checkShell();
    qInfo("R16B PASS shell cancel topology suppress resume reopen instance "
          "guard");
    mcpCheck();

    check(unexpected.isEmpty(), unexpected);
    qInfo("part_ui_r03_base PASS axisymmetric shell twist size=400 revolve=270 "
          "sketch_cancel MCP");
    return;
  }
#endif
  start();
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
  if (batchB) {
    const bool integrated =
        batchB == 4 || batchB == 10 || batchB == 12 || batchB == 32;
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
    if (batchB == 84 || batchB == 80 || batchB == 14 || batchB == 15 || batchB == 17 || batchB == 22 ||
        batchB == 23 || batchB == 24 || batchB == 25 || batchB == 28 ||
        batchB == 29 || batchB == 30 || batchB == 31) {
      check(!findChild<QWidget *>("assemblyPageScroll"),
            "legacy assembly workspace");
      if (batchB == 29 || batchB == 30 || batchB == 31) {
        mark("绘制半径 20 mm 的圆，拉伸 48 mm");
        tool("circle");
        coord(0, 0);
        coord(20, 0);
      } else {
        mark("创建偏心矩形部件，拉伸 48 mm");
        tool("rect");
        coord(0, -15);
        coord(40, 15);
      }
      if (batchB == 15) {
        tool("rect");
        coord(8, -10);
        coord(32, 10);
      }
      dialog("extrudeDialog", 10, 48, [&] { button("sketchDone"); });
      auto id = key(find_root_item("Features")->child(0));
      auto count = [&] { return instances()->childCount(); };
      auto item = [&](int i) {
        check(i >= 0 && i < count(), "instance " + QString::number(i));
        return instances()->child(i);
      };
      auto data = [&](int i) { return params(item(i)); };
      auto numeric = [&](QString name, double value) {
        qobject_cast<QDoubleSpinBox *>(formChild(name))->setValue(value);
        wait(450);
      };
      auto spin = [&](QString name, int value) {
        qobject_cast<QSpinBox *>(formChild(name))->setValue(value);
        wait(520);
      };
      auto combo = [&](QString name) {
        return qobject_cast<QComboBox *>(formChild(name));
      };
      auto input = [&](QString s) {
        auto edit = qobject_cast<QLineEdit *>(formChild("assemblyInput"));
        edit->setText(s);
        if (batchB == 80) {
          QKeyEvent shortcut(QEvent::ShortcutOverride, Qt::Key_Return, Qt::NoModifier);
          shortcut.ignore();
          QApplication::sendEvent(edit, &shortcut);
          check(shortcut.isAccepted(), "global shortcut still active");
        }
        wait(520);
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(edit, &enter);
        wait(680);
      };
      auto hint = [&] { return findChild<QLabel *>("assemblyHint")->text(); };
      auto selected = [&] {
        return viewer_->property("assemblySelected").toInt();
      };
      auto pick = [&](double x, double y, double z) {
        click(surface, assemblyPoint(x, y, z));
        wait(560);
      };
      auto drag = [&](QPoint from, QPoint to) {
        mouse(surface, from, QEvent::MouseButtonPress, Qt::LeftButton,
              Qt::LeftButton);
        for (int i = 1; i <= 6; ++i) {
          mouse(surface, from + (to - from) * i / 6, QEvent::MouseMove,
                Qt::NoButton, Qt::LeftButton);
          wait(100);
        }
        wait(510);
        mouse(surface, to, QEvent::MouseButtonRelease, Qt::LeftButton,
              Qt::NoButton);
        wait(700);
      };
      auto undo = [&] {
        check(action_undo_->isEnabled(), "undo unavailable " + hint());
        action_undo_->trigger();
        wait(700);
      };
      auto redo = [&] {
        check(action_redo_->isEnabled(), "redo unavailable " + hint());
        action_redo_->trigger();
        wait(700);
      };
      auto updatePart = [&] {
        model_tree_->setCurrentItem(find_root_item("Parts")->child(0));
        module_tabs_->setCurrentIndex(1);
        wait(550);
        dialog("extrudeDialog", 48, 64, [&] { openRow(id); });
        module_tabs_->setCurrentIndex(5);
        wait(950);
      };
      auto reload = [&](QString name) {
        auto file = dir + "/" + name + ".gmp.yaml";
        check(save_project(file) && load_project(file), "assembly reload");
        module_tabs_->setCurrentIndex(5);
        wait(1150);
      };
      auto selectPart = [&] {
        auto l = qobject_cast<QListWidget *>(formChild("instanceParts"));
        check(l->count() > 0, "source list");
        click(l->viewport(), l->visualItemRect(l->item(0)).center());
        wait(750);
      };
      auto group = [&] {
        auto g = qobject_cast<QGroupBox *>(formChild("initialPlacement"));
        click(g, QPoint(11, 12));
        if (!g->isChecked())
          g->setChecked(true);
        wait(410);
      };
      auto feedback = [&] {
        return qobject_cast<QLabel *>(formChild("instanceFeedback"))->text();
      };
      auto subassembly = [&](QString name, QString original, double lift,
                             double angle) {
        button("caeModels");
        button("createModel");
        qobject_cast<QLineEdit *>(formChild("modelName"))->setText(name);
        button("caeOK");
        wait(750);
        button("caeClose");
        module_tabs_->setCurrentIndex(5);
        wait();
        button("instanceCreate");
        button("fromModels");
        auto list = qobject_cast<QListWidget *>(formChild("instanceParts"));
        auto matches = list->findItems(original, Qt::MatchExactly);
        check(matches.size() == 1, "reference " + original);
        click(list->viewport(), list->visualItemRect(matches.first()).center());
        wait(670);
        group();
        numeric("translate_z", lift);
        if (angle)
          numeric("rotate_z", angle);
        button("instanceOk");
        check(count() == 1 && data(0)["type"] == "ModelInstance",
              "nested member");
      };
      auto switchTo = [&](QString name) {
        auto model = findChild<QComboBox *>("workContextModel");
        int index = model->findText(name);
        check(index >= 0, "model switch " + name + " available " +
                              database_models().join(","));
        model->showPopup();
        wait(550);
        auto view = model->view();
        click(view->viewport(),
              view->visualRect(model->model()->index(index, 0)).center());
        wait(950);
        check(active_model_name_ == name, "wrong model");
      };
      auto faceFilter = [&](int mode) {
        auto tool = qobject_cast<QToolButton *>(formChild("surfaceFilter"));
        check(tool && tool->menu(), "position tool");
        bool seen = false;
        QTimer timer;
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, this, [&] {
          auto menu = tool->menu();
          for (auto a : menu->actions())
            if (a->data() == mode) {
              seen = menu->isVisible();
              click(menu, menu->actionGeometry(a).center());
              return;
            }
          menu->close();
        });
        timer.start(record ? 760 : 50);
        click(tool, tool->rect().center());
        wait(460);
        check(seen, "position menu");
      };
      if (batchB == 29 || batchB == 30 || batchB == 31) {
        const auto base = active_model_name_;
        mark("从实体生成壳，检查圆柱侧面和两个平端面");
        module_tabs_->setCurrentIndex(1);
        model_tree_->setCurrentItem(find_root_item("Parts")->child(0));
        wait(620);
        button("shellFromSolid");
        click(surface, surface->rect().center());
        wait(680);
        doneTool();
        wait(680);
        auto part = params(find_root_item("Parts")->child(0));
        check(part["region_dim"].toInt() == 2 &&
                  part["region_groups"]
                          .toString()
                          .split(' ', Qt::SkipEmptyParts)
                          .size() == 3,
              "cylindrical shell");
        auto sets = [&] { return find_root_item("Selections"); };
        auto faces = [&] {
          return qobject_cast<QListWidget *>(formChild("surfaceFaces"));
        };
        auto addFace = [&](QPoint p,
                           Qt::KeyboardModifiers mods = Qt::ShiftModifier) {
          const auto global = surface->mapToGlobal(p);
          pointer = mapFromGlobal(global);
          for (auto type :
               {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent e(type, p, global, Qt::LeftButton,
                          type == QEvent::MouseButtonPress ? Qt::LeftButton
                                                           : Qt::NoButton,
                          mods);
            QApplication::sendEvent(surface, &e);
          }
          wait(700);
        };
        if (batchB == 30 || batchB == 31) {
          const bool interior = batchB == 31;
          mark("新建 30 × 30 mm 的方形截面，拉伸 48 mm 作为实体");
          start();
          tool("rect");
          coord(-15, -15);
          coord(15, 15);
          dialog("extrudeDialog", 10, 48, [&] { button("sketchDone"); });
          mark("创建独立壳实例。沿 X、Y、Z 分别缩放 1.5、0.75、1.25");
          beginInstance();
          button("instanceIndependent");
          numeric("instanceSeed", 4);
          button("instanceOk");
          const auto shell = key(item(0));
          openRow(shell);
          wait(580);
          numeric("scale_x", 1.5);
          numeric("scale_y", .75);
          numeric("scale_z", 1.25);
          button("instanceOk");
          check(data(0)["scale_y"].toDouble() == .75, "shell scale " + hint());
          mark("装入独立实体，向 X 正向平移 70 mm");
          button("instanceCreate");
          auto list = qobject_cast<QListWidget *>(formChild("instanceParts"));
          check(list->count() == 2, "two parts");
          click(list->viewport(), list->visualItemRect(list->item(1)).center());
          wait(680);
          button("instanceIndependent");
          numeric("instanceSeed", 4);
          group();
          numeric("translate_x", 70);
          button("instanceOk");
          const auto solid = key(item(1));
          if (interior) {
            mark("选方块实例，以局部 XY 平面偏移 24 mm 切成两个体");
            button("instancePartition");
            auto targets =
                qobject_cast<QListWidget *>(formChild("partitionInstance"));
            check(targets->count() == 2, "independent pair");
            click(targets->viewport(),
                  targets->visualItemRect(targets->item(1)).center());
            numeric("instancePlaneOffset", 24);
            button("previewInstanceCut");
            check(feedback().contains("2 个体"), "partition " + feedback());
            button("instanceOk");
            mark("创建 Mixed，默认仅外部、最近优先。先选椭圆柱侧壁");
          } else
            mark("工具 → 表面 → 创建 Mixed。选椭圆柱侧面，Shift 加选方块顶面");
          auto action = findChild<QAction *>("createAssemblySurface");
          check(action && action->isEnabled(), "surface command");
          action->trigger();
          wait(480);
          qobject_cast<QLineEdit *>(formChild("surfaceName"))->setText("Mixed");
          wait(510);
          button("instanceOk");
          check(faces()->count() == (interior ? 14 : 9),
                "shell and solid face count " +
                    QString::number(faces()->count()));
          auto wallPoint = [&] {
            return assemblyPoint(30 / std::sqrt(2.), -15 / std::sqrt(2.), 30);
          };
          click(surface, wallPoint());
          wait(600);
          if (interior) {
            auto cut = [&] { return assemblyPoint(76, 0, 24); };
            auto selectedFaces = [&] {
              QStringList labels;
              for (int i = 0; i < faces()->count(); ++i) {
                auto f = faces()->item(i);
                if (f->isSelected())
                  labels << f->text();
              }
              return labels;
            };
            check(selectedFaces().size() == 1 &&
                      selectedFaces().first().contains("壳"),
                  "select shell");
            check(qobject_cast<QToolButton *>(formChild("surfaceClosest"))
                          ->isChecked() &&
                      qobject_cast<QToolButton *>(formChild("surfaceFilter"))
                              ->text() == "仅外部",
                  "selection defaults");
            mark("切换到仅内部，Shift 加选切面。检查之前选中的壳面仍在");
            faceFilter(2);
            addFace(cut());
            check(selectedFaces().size() == 2 &&
                      selectedFaces().last().contains("内部"),
                  "add internal " + hint());
            mark("Ctrl 减去切面，改为内外全部，关闭最近优先");
            addFace(cut(), Qt::ControlModifier);
            check(selectedFaces().size() == 1 &&
                      selectedFaces().first().contains("壳"),
                  "remove internal");
            faceFilter(0);
            button("surfaceClosest");
            mark("中心视线经过两条棱，候选五面。向右移动后只穿过三面");
            auto hover = [&](QPoint point) {
              mouse(surface, point, QEvent::MouseMove, Qt::NoButton,
                    Qt::NoButton);
              wait(940);
            };
            hover(assemblyPoint(70, 0, 24));
            check(hint().contains("5 个候选面"), "edge hover " + hint());
            hover(cut());
            check(hint().contains("3 个候选面"), "hover " + hint());
            mark("Shift 单击，逐个预览三个候选面。按 Esc 返回原选区");
            addFace(cut());
            check(hint().contains("1 / 3") && hint().contains("(85, 0, 36)"),
                  "front " + hint());
            button("candidatePrevious");
            check(hint().contains("3 / 3") && hint().contains("(70, 15, 12)"),
                  "back " + hint());
            qInfo("E03M PASS edge ray 5 faces, offset ray 3 faces, nearest "
                  "X=85 and farthest Y=15");
            QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(surface, &esc);
            wait(650);
            check(selectedFaces().size() == 1 &&
                      !findChild<QPushButton *>("candidateAccept")->isVisible(),
                  "cancel candidate");
            mark("再次 Shift 单击，右键选下一个。按中键确认内部面");
            addFace(cut());
            bool menuHit = false;
            QTimer menuTimer;
            menuTimer.setSingleShot(true);
            connect(&menuTimer, &QTimer::timeout, this, [&] {
              auto menu =
                  qobject_cast<QMenu *>(QApplication::activePopupWidget());
              if (!menu)
                return;
              for (auto a : menu->actions())
                if (a->text() == "下一个") {
                  menuHit = true;
                  click(menu, menu->actionGeometry(a).center());
                  return;
                }
              menu->close();
            });
            menuTimer.start(record ? 850 : 50);
            click(surface, cut(), Qt::RightButton);
            wait(690);
            check(menuHit && hint().contains("2 / 3") &&
                      hint().contains("内部"),
                  "cycle internal " + hint());
            qInfo("E03M PASS previous, escape, right-click next to internal "
                  "face 2/3");
            doneTool();
            check(selectedFaces().size() == 2 &&
                      selectedFaces().last().contains("内部"),
                  "confirm selected " + hint());
            mark("再按中键完成。含内部面时只有单侧，单独翻转切面");
            doneTool();
            wait(650);
            check(!findChild<QPushButton *>("surfaceBoth")->isVisible() &&
                      hint().contains("内部面"),
                  "no double side " + hint());
            button("surfaceFlip");
            click(surface, cut());
            wait(1000);
            button("surfaceBrown");
            check(sets()->childCount() == 1, "save mixed internal " + hint());
            auto uid = key(sets()->child(0));
            auto verify = [&](bool reverse) {
              auto fields = rpcFields("Selections", uid);
              auto sides = fields["surface_sides"].toObject();
              auto members = fields["instance_regions"].toObject();
              check(members.size() == 2 && sides.size() == 2, "signed pair");
              for (auto id : {shell, solid}) {
                auto refs = members[id].toArray();
                check(refs.size() == 1 &&
                          refs.first().toString().contains(
                              id == shell ? "@shell:" : "@inner:") &&
                          sides[id].toObject().size() == 1 &&
                          sides[id].toObject()[refs.first().toString()] ==
                              ((id == shell) != reverse ? "Front" : "Back"),
                      "wrong side " + id);
              }
              qInfo().noquote() << "E03M PASS MCP shell/internal"
                                << (reverse ? "Back Front" : "Front Back");
            };
            verify(false);
            mark("重开，双击 Mixed。棕色保留原侧，点紫色反选两个面");
            reload("pair");
            verify(false);
            part_tree_->expandAll();
            wait(440);
            openRow(uid);
            wait(680);
            check(selectedFaces().size() == 2, "lost hidden interior");
            doneTool();
            wait(850);
            button("surfacePurple");
            verify(true);
            mark("再次重开，确认反选结果，构建装配并核对相邻实体数");
            reload("reverse");
            verify(true);
          } else {
            addFace(assemblyPoint(70, 0, 48));
            check(faces()->selectedItems().size() == 2, "joint pick " + hint());
            auto choose = [&] {
              doneTool();
              wait(640);
              check(hint().contains("壳面") &&
                        hint().contains("1 个橙色实体外表面方向固定"),
                    "mixed prompt " + hint());
              check(formChild("surfaceBoth")->isVisible(), "both on shell");
            };
            mark("中键完成。棕紫两色只用于壳面，橙色实体外表面方向固定");
            choose();
            button("surfaceBack");
            check(faces()->selectedItems().size() == 2, "back lost faces");
            choose();
            button("surfaceBoth");
            check(sets()->childCount() == 1, "save mixed " + hint());
            auto uid = key(sets()->child(0));
            auto verify = [&](QString side) {
              auto fields = rpcFields("Selections", uid);
              auto members = fields["instance_regions"].toObject(),
                   sides = fields["surface_sides"].toObject();
              auto refs = members[shell].toArray();
              check(
                  members.size() == 2 && refs.size() == 1 &&
                      refs.first().toString().contains("@shell:") &&
                      members[solid].toArray().size() == 1 &&
                      sides.size() == 1 &&
                      sides[shell].toObject().size() == 1 &&
                      sides[shell].toObject()[refs.first().toString()] == side,
                  "mixed MCP " + QString::fromUtf8(QJsonDocument(fields).toJson(
                                     QJsonDocument::Compact)));
              qInfo().noquote() << "E03L PASS MCP shell" << side
                                << "and fixed solid exterior";
            };
            verify("Both");
            auto edit = [&] {
              part_tree_->expandAll();
              wait(410);
              openRow(uid);
              wait(600);
              check(faces()->selectedItems().size() == 2, "restore two faces");
              choose();
            };
            mark("保存重开，双击 Mixed。把壳面从两侧改为紫色一侧");
            reload("both");
            verify("Both");
            edit();
            button("surfacePurple");
            verify("Back");
            mark("再次重开。确认上次选侧已恢复，取消编辑并复核 MCP");
            reload("back");
            edit();
            button("assemblyCancel");
            verify("Back");
          }
          auto checkOwners = [&] {
            if (!interior)
              return;
            gmsh::vectorpair groups;
            gmsh::model::getPhysicalGroups(groups, 2);
            QList<int> counts;
            for (auto [d, t] : groups) {
              std::string name;
              gmsh::model::getPhysicalName(d, t, name);
              if (!QString::fromStdString(name).endsWith("Mixed"))
                continue;
              std::vector<int> faces;
              gmsh::model::getEntitiesForPhysicalGroup(d, t, faces);
              for (int tag : faces) {
                std::vector<int> up, down;
                gmsh::model::getAdjacencies(d, tag, up, down);
                counts << int(up.size());
              }
            }
            std::sort(counts.begin(), counts.end());
            check(counts == QList<int>{0, 2}, "owners");
            qInfo("E03M PASS shell and interior face with 0 and 2 adjacent "
                  "volumes");
          };
          button("instanceBuild");
          check(hint().contains("构建完成"), "mixed build " + hint());
          checkOwners();
          mcpCheck();
          mark("在 Top 引用源模型，上移 12 mm，绕 Z 轴旋转 90°");
          subassembly("Top", base, 12, 90);
          reload("top");
          QVariantList groups;
          assembly_instance_specs(&groups);
          check(groups.size() == 1, "one inherited surface");
          auto mixed = groups.first().toMap();
          auto outer = key(item(0));
          auto members =
              mixed["instance_regions"].toMap()[outer].toStringList();
          auto sides = mixed["surface_sides"].toMap()[outer].toMap();
          if (interior) {
            check(members.size() == 2 && sides.size() == 2, "two nested refs");
            for (auto ref : members) {
              bool skin = ref.contains("@shell:");
              check((skin || ref.contains("@inner:")) &&
                        ref.contains("@component:" + (skin ? shell : solid) +
                                     "/") &&
                        sides[ref] == (skin ? "Back" : "Front"),
                    "nested polarity");
            }
          } else
            check(members.size() == 2 &&
                      members.join("|").contains("@component:" + solid + "/") &&
                      sides.size() == 1 &&
                      sides.firstKey().contains("@component:" + shell + "/") &&
                      sides.first() == "Back" &&
                      members.contains(sides.firstKey()),
                  "nested shell and solid paths");
          if (interior)
            mark("生成三维网格，核对侧壁、共享切面和两侧实体单元");
          else
            mark("构建装配，生成三维网格。核对椭圆柱侧壁和实体顶面节点");
          button("instanceBuild");
          check(hint().contains("构建完成"), "top build " + hint());
          checkOwners();
          auto settings = gmsh_panel_->gmsh_settings();
          settings["mesh_size"] = 4.;
          gmsh_panel_->apply_gmsh_settings(settings);
          const auto file = dir + "/mixed.msh";
          gmsh_panel_->set_mesh_output_path(file);
          gmsh_panel_->set_mesh_generation_dim(3);
          gmsh_panel_->generate_mesh();
          wait(910);
          {
            ScopedGmshFileModel mesh(file);
            gmsh::vectorpair physical;
            gmsh::model::getPhysicalGroups(physical, 2);
            int walls = 0, tops = 0;
            for (auto [dim, tag] : physical) {
              std::string label;
              gmsh::model::getPhysicalName(dim, tag, label);
              if (!QString::fromStdString(label).endsWith(".Mixed"))
                continue;
              std::vector<size_t> ids;
              std::vector<double> xyz;
              gmsh::model::mesh::getNodesForPhysicalGroup(dim, tag, ids, xyz);
              check(xyz.size() == 3 * ids.size(), "node coordinates");
              for (size_t j = 0; j < ids.size(); ++j) {
                double x = xyz[3 * j], y = xyz[3 * j + 1], z = xyz[3 * j + 2];
                if (std::abs(std::hypot(x / 15., y / 30.) - 1) < 1.e-5 &&
                    z >= 12 - 1.e-5 && z <= 72 + 1.e-5)
                  ++walls;
                else if (std::abs(z - (interior ? 36 : 60)) < 1.e-5 &&
                         std::abs(x) <= 15 + 1.e-5 &&
                         std::abs(y - 70) <= 15 + 1.e-5)
                  ++tops;
                else
                  check(
                      false,
                      QString("unexpected node %1 %2 %3").arg(x).arg(y).arg(z));
              }
            }
            check(walls && tops, "both regions meshed");
            qInfo() << (interior ? "E03M PASS nested mesh, wall nodes"
                                 : "E03L PASS nested mixed mesh, wall nodes")
                    << walls << (interior ? "internal nodes" : "top nodes")
                    << tops;
          }
          mcpCheck();
          if (interior)
            qInfo("part_ui_e03_interior_cycle PASS");
          else
            qInfo("part_ui_e03_mixed_sides PASS");
          return;
        }
        mark("装配独立壳件，种子 4 mm。沿 X=35 镜像并保留原件");
        beginInstance();
        button("instanceIndependent");
        numeric("instanceSeed", 4);
        button("instanceOk");
        button("instanceMirror");
        pick(0, 0, 48);
        doneTool();
        numeric("mirrorOffset", 35);
        button("instanceOk");
        check(count() == 2 && data(1)["mirror_x"].toBool() &&
                  std::abs(data(1)["translate_x"].toDouble() - 70) < 1.e-6,
              "mirror " + hint());
        const auto left = key(item(0)), right = key(item(1));
        const double a = 20 / std::sqrt(2.);
        auto wall = [&](int i, bool nested = false) {
          return nested ? assemblyPoint(a, 70 * i - a, 48)
                        : assemblyPoint(70 * i + a, -a, 24);
        };
        auto beginSurface = [&](QString name) {
          auto action = findChild<QAction *>("createAssemblySurface");
          check(action && action->isEnabled(), "surface action");
          action->trigger();
          wait(480);
          qobject_cast<QLineEdit *>(formChild("surfaceName"))->setText(name);
          wait(500);
          button("instanceOk");
          faceFilter(3);
          check(faces()->count() == 6, "six faces");
          wait(540);
        };
        auto colors = [&](QString label, bool nested = false) {
          wait(650);
          auto img = surface->grab().toImage().scaled(surface->size());
          auto classify = [&](QPoint p) {
            check(img.rect().contains(p), "sample outside viewport");
            const auto c = img.pixelColor(p);
            if (c.red() > c.green() + 45 && c.green() > c.blue() + 25)
              return QString("brown");
            if (c.blue() > c.red() + 20 && c.red() > c.green() + 45)
              return QString("purple");
            return c.name();
          };
          auto values =
              QStringList{classify(wall(0, nested)), classify(wall(1, nested)),
                          classify(nested ? assemblyPoint(0, 0, 72)
                                          : assemblyPoint(0, 0, 48))};
          qInfo().noquote() << "E03K colors" << label << values.join(" ");
          return values;
        };
        mark("工具 → 表面 → 创建 Pair。按 Shift 加选镜像件侧面和原件顶面");
        beginSurface("Pair");
        click(surface, wall(0));
        wait(530);
        addFace(wall(1));
        addFace(assemblyPoint(0, 0, 48));
        check(faces()->selectedItems().size() == 3,
              "mixed selection " + hint());
        doneTool();
        auto initial = colors("initial");
        check(initial == QStringList{"brown", "brown", "brown"},
              "mirrored outer sides");
        mark("翻转一个面。只点右侧圆柱，检查左侧圆柱和顶面未变");
        button("surfaceFlip");
        click(surface, wall(1));
        auto flipped = colors("flipped");
        check(flipped[0] == initial[0] && flipped[2] == initial[2] &&
                  flipped[1] != initial[1] &&
                  (flipped[1] == "purple" || flipped[1] == "brown"),
              "single flip");
        qInfo().noquote()
            << "E03K PASS original, mirror, top colors before and after flip"
            << initial.join(" ") << "->" << flipped.join(" ");
        wait(580);
        button("surfaceBrown");
        check(sets()->childCount() == 1, "save pair " + hint());
        const auto uid = key(sets()->child(0));
        auto sides = [&] {
          return rpcFields("Selections", uid)["surface_sides"].toObject();
        };
        auto original = sides();
        check(original[left].toObject().size() == 2 &&
                  original[right].toObject().size() == 1,
              "pair cardinality");
        auto curved = original[right].toObject().keys().first();
        check(original[left].toObject()[curved] == "Front" &&
                  original[right].toObject()[curved] == "Back",
              "pair signed refs");
        mark("保存重开，双击 Pair，按中键。棕色对应上次保留的一侧");
        reload("pair");
        auto edit = [&](QString id) {
          part_tree_->expandAll();
          wait(390);
          openRow(id);
          wait(630);
          check(faces()->selectedItems().size() == 3, "restore three");
          doneTool();
        };
        edit(uid);
        check(colors("edit") == flipped, "restored visual sides");
        button("surfaceBrown");
        check(sides() == original, "saved pair signs");
        button("instanceBuild");
        check(hint().contains("构建完成"), "curved build " + hint());
        mcpCheck();
        mark("Middle 上移 11 mm。Top 上移 13 mm，绕 Z 轴转 90°");
        subassembly("Middle", base, 11, 0);
        subassembly("Top", "Middle", 13, 90);
        reload("nested");
        const auto outer = key(item(0));
        mark("在顶层新建 LocalPair，点选相同的三个面，检查嵌套镜像方向");
        beginSurface("LocalPair");
        click(surface, wall(0, true));
        wait(590);
        addFace(wall(1, true));
        addFace(assemblyPoint(0, 0, 72));
        check(faces()->selectedItems().size() == 3, "nested pick " + hint());
        doneTool();
        check(colors("nested", true) == initial, "nested appearance");
        mark("顶层只翻转镜像件侧面，选棕色，保存 LocalPair");
        button("surfaceFlip");
        click(surface, wall(1, true));
        check(colors("nestedFlip", true) == flipped, "nested flip");
        wait(650);
        button("surfaceBrown");
        check(sets()->childCount() == 1, "save local " + hint());
        auto local = key(sets()->child(0));
        mark("重开顶层，对照本地表面和继承表面，再用紫色反选全部面");
        reload("top");
        auto compare = [&](bool reversed) {
          QVariantList groups;
          assembly_instance_specs(&groups);
          check(groups.size() == 2, "two groups");
          QVariantMap inherited;
          for (auto g : groups)
            if (g.toMap()["name"].toString().endsWith(".Pair"))
              inherited =
                  g.toMap()["surface_sides"].toMap().value(outer).toMap();
          const auto own = rpcFields("Selections", local)["surface_sides"]
                               .toObject()[outer]
                               .toObject();
          check(inherited.size() == 3 && own.size() == 3, "three sides");
          for (auto it = inherited.cbegin(); it != inherited.cend(); ++it) {
            check(it.key().contains("@component:") && own.contains(it.key()) &&
                      it.value().toString() ==
                          (it.key().contains("/" + right + "/") ? "Back"
                                                                : "Front") &&
                      own[it.key()].toString() ==
                          (reversed ? (it.value() == "Front" ? "Back" : "Front")
                                    : it.value().toString()),
                  "surface path or polarity " + it.key());
          }
        };
        auto checkTree = [&](QString name, int front, int back) {
          auto rows = part_tree_->findItems(name, Qt::MatchExactly |
                                                      Qt::MatchRecursive);
          check(rows.size() == 1 && rows.first()->toolTip(0).contains(
                                        QString("3 个面 · 源面正侧 %1，反侧 %2")
                                            .arg(front)
                                            .arg(back)),
                "side overview " + name);
        };
        compare(false);
        checkTree("Pair", 2, 1);
        checkTree("LocalPair", 2, 1);
        edit(local);
        check(colors("nestedEdit", true) == flipped,
              "reopen nested appearance");
        button("surfacePurple");
        reload("reverse");
        compare(true);
        checkTree("Pair", 2, 1);
        checkTree("LocalPair", 1, 2);
        mark("再次打开，检查三面反选，确认继承表面未变。取消退出");
        edit(local);
        auto opposite = colors("opposite", true);
        for (int i = 0; i < 3; ++i)
          check(opposite[i] == (flipped[i] == "brown" ? "purple" : "brown"),
                "opposite face");
        qInfo().noquote() << "E03K PASS nested mirror, source orientation and "
                             "reversed local orientation"
                          << flipped.join(" ") << "->" << opposite.join(" ");
        wait(750);
        button("assemblyCancel");
        mark("构建装配，生成二维网格。核对两个圆柱侧面和一张顶面");
        button("instanceBuild");
        check(hint().contains("构建完成"), "nested build " + hint());
        auto settings = gmsh_panel_->gmsh_settings();
        settings["mesh_size"] = 4.;
        gmsh_panel_->apply_gmsh_settings(settings);
        const auto file = dir + "/curves.msh";
        gmsh_panel_->set_mesh_output_path(file);
        gmsh_panel_->set_mesh_generation_dim(2);
        gmsh_panel_->generate_mesh();
        wait(920);
        {
          ScopedGmshFileModel mesh(file);
          gmsh::vectorpair physical;
          gmsh::model::getPhysicalGroups(physical, 2);
          QList<QSet<qulonglong>> members;
          for (auto [dim, tag] : physical) {
            std::string label;
            gmsh::model::getPhysicalName(dim, tag, label);
            const auto name = QString::fromStdString(label);
            if (name != "LocalPair" && !name.endsWith(".Pair"))
              continue;
            std::vector<size_t> ids;
            std::vector<double> xyz;
            gmsh::model::mesh::getNodesForPhysicalGroup(dim, tag, ids, xyz);
            check(ids.size() > 0 && xyz.size() == ids.size() * 3, "mesh group");
            int leftCount = 0, rightCount = 0, capCount = 0;
            QSet<qulonglong> nodes;
            for (size_t j = 0; j < ids.size(); ++j) {
              const double x = xyz[3 * j], y = xyz[3 * j + 1],
                           z = xyz[3 * j + 2];
              const double r0 = std::hypot(x, y), r1 = std::hypot(x, y - 70);
              check(24 - 1.e-5 <= z && z <= 72 + 1.e-5, "height");
              if (std::abs(r0 - 20) < 1.e-5)
                ++leftCount;
              else if (std::abs(r1 - 20) < 1.e-5)
                ++rightCount;
              else if (r0 < 20 && std::abs(z - 72) < 1.e-5)
                ++capCount;
              else
                check(false, "node off cylinder");
              nodes.insert(ids[j]);
            }
            check(leftCount && rightCount && capCount, "incomplete geometry");
            members << nodes;
            qInfo() << "E03K PASS" << name << "wall nodes" << leftCount
                    << rightCount << "cap interior" << capCount;
          }
          check(members.size() == 2 && members[0] == members[1],
                "different mesh memberships");
        }
        mcpCheck();
        qInfo("E03K PASS cylinder, cap, direct and nested mirror, side "
              "reversal, reload, mesh and MCP");
        qInfo("part_ui_e03_mirror_sides PASS");
        return;
      }
      if (batchB == 28) {
        auto sets = [&] { return find_root_item("Selections"); };
        auto baseName = active_model_name_;
        const QString raw = dir + "/before.gmp.yaml";
        check(save_project(raw), "solid snapshot");
        mark("创建独立实例，在 Z=24 mm 预览并切成两个实体");
        beginInstance();
        button("instanceIndependent");
        numeric("instanceSeed", 6);
        button("instanceOk");
        auto original = key(item(0));
        button("instancePartition");
        auto targets =
            qobject_cast<QListWidget *>(formChild("partitionInstance"));
        click(targets->viewport(),
              targets->visualItemRect(targets->item(0)).center());
        numeric("instancePlaneOffset", 24);
        button("previewInstanceCut");
        check(feedback().contains("2 个体"), "preview " + feedback());
        button("instanceOk");
        auto faces = [&] {
          return qobject_cast<QListWidget *>(formChild("surfaceFaces"));
        };
        auto create = [&](QString name, int filter) {
          auto a = findChild<QAction *>("createAssemblySurface");
          check(a && a->isEnabled(), "tools surface action");
          a->trigger();
          wait(480);
          qobject_cast<QLineEdit *>(formChild("surfaceName"))->setText(name);
          wait(560);
          button("instanceOk");
          faceFilter(filter);
          wait(600);
        };
        auto saved = [&](QString id, QString member) {
          auto obj = rpcFields("Selections", id);
          check(obj["surface_side"] == "Oriented", "missing orientation");
          return obj["surface_sides"].toObject()[member].toObject();
        };
        auto edit = [&](QString id) {
          part_tree_->expandAll();
          wait(430);
          openRow(id);
          wait(540);
          check(!faces()->selectedItems().empty(), "restore selection");
          doneTool();
          wait(600);
        };
        auto checkPaint = [&](int expected) {
          auto scenes = viewer_->render_window_->GetRenderers();
          scenes->InitTraversal();
          int colored = 0;
          while (auto r = scenes->GetNextItem()) {
            if (r == viewer_->renderer_ || !r->GetInteractive() ||
                !r->GetDraw())
              continue;
            auto actors = r->GetActors();
            actors->InitTraversal();
            while (auto a = actors->GetNextActor()) {
              if (!a->GetPickable() || !a->GetBackfaceProperty())
                continue;
              const auto f = a->GetProperty()->GetColor()[2];
              const auto b = a->GetBackfaceProperty()->GetColor()[2];
              check(std::abs(f - b) > .5, "identical side colors");
              ++colored;
            }
          }
          check(colored == expected,
                "colored faces " + QString::number(colored) + " " + hint());
        };
        mark("工具 → 表面 → 创建 Interface。筛选内部面，点选切面后按中键");
        create("Interface", 2);
        pick(20, 0, 24);
        check(faces()->selectedItems().size() == 1, "pick internal " + hint());
        doneTool();
        checkPaint(1);
        check(!findChild<QPushButton *>("surfaceBoth")->isVisible(),
              "internal both");
        mark("退回上一步，检查选面保留。中键完成后选紫色，保存单侧");
        button("surfaceBack");
        check(faces()->selectedItems().size() == 1, "back");
        doneTool();
        wait(700);
        button("surfacePurple");
        check(sets()->childCount() == 1, "interface saved " + hint());
        auto id = key(sets()->child(0));
        auto first = saved(id, original);
        check(first.size() == 1 && first.keys().first().contains("@inner:") &&
                  first.begin().value() == "Back",
              "interface purple");
        mark("双击表面。原侧改为棕色，再选棕色应保持同一侧");
        edit(id);
        button("surfaceBrown");
        check(first == saved(id, original),
              "editing brown preserves old purple");
        mark("再次编辑，选紫色切到另一侧，保存重开并构建装配");
        edit(id);
        button("surfacePurple");
        reload("internal");
        check(saved(id, original)[first.keys().first()] == "Front",
              "reverse interface");
        button("instanceBuild");
        check(hint().contains("构建完成"), "internal build " + hint());
        auto checkGroup = [&](QString name, int n, int owners) {
          gmsh::vectorpair groups;
          gmsh::model::getPhysicalGroups(groups, 2);
          for (auto [d, t] : groups) {
            std::string label;
            gmsh::model::getPhysicalName(d, t, label);
            if (QString::fromStdString(label) != name)
              continue;
            std::vector<int> members;
            gmsh::model::getEntitiesForPhysicalGroup(d, t, members);
            check(int(members.size()) == n, "group count " + name);
            for (auto tag : members) {
              std::vector<int> up, down;
              gmsh::model::getAdjacencies(2, tag, up, down);
              check(int(up.size()) == owners, "surface owners " + name);
            }
            qInfo() << "E03J PASS physical group" << name << "faces" << n
                    << "owners per face" << owners;
            return;
          }
          check(false, "missing surface " + name);
        };
        checkGroup("Interface", 1, 2);
        mcpCheck();
        mark("重开切分前副本。形状 → 壳 → 从实体，点选并中键完成");
        check(load_project(raw), "reload source");
        module_tabs_->setCurrentIndex(1);
        model_tree_->setCurrentItem(find_root_item("Parts")->child(0));
        wait(750);
        button("shellFromSolid");
        wait(600);
        click(surface, surface->rect().center());
        wait(700);
        doneTool();
        wait(830);
        check(params(find_root_item("Parts")->child(0))["region_dim"].toInt() ==
                  2,
              "shell conversion");
        mark("装配壳件，创建 Skin。点选顶面，按 Shift 加选右侧面");
        beginInstance();
        button("instanceIndependent");
        numeric("instanceSeed", 6);
        button("instanceOk");
        auto shell = key(item(0));
        auto choosePair = [&] {
          pick(20, 0, 48);
          auto point = assemblyPoint(40, 0, 24);
          auto global = surface->mapToGlobal(point);
          pointer = mapFromGlobal(global);
          for (auto type :
               {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event(type, point, global, Qt::LeftButton,
                              type == QEvent::MouseButtonPress ? Qt::LeftButton
                                                               : Qt::NoButton,
                              Qt::ShiftModifier);
            QApplication::sendEvent(surface, &event);
          }
          wait(680);
          check(faces()->selectedItems().size() == 2,
                "two shell faces " + hint());
          doneTool();
          wait(780);
          checkPaint(2);
        };
        create("Skin", 3);
        choosePair();
        mark("点翻转一个面，再点右侧面。核对双色预览，选棕色");
        button("surfaceFlip");
        pick(40, 0, 24);
        wait(850);
        button("surfaceBrown");
        check(sets()->childCount() == 1, "skin created " + hint());
        auto skin = key(sets()->child(0));
        const auto pair = saved(skin, shell);
        check(pair.size() == 2, "shell pair");
        for (auto it = pair.begin(); it != pair.end(); ++it) {
          const bool top = it.key().startsWith("@boundary:2:20:0:48:");
          check((top || it.key().startsWith("@boundary:2:40:0:24:")) &&
                    it.value().toString() == (top ? "Front" : "Back"),
                "flipped wrong face");
          qInfo().noquote() << "E03J PASS" << it.key() << it.value().toString();
        }
        mark("双击 Skin，预览后取消。再次编辑并选棕色，原成员和方向均应保留");
        edit(skin);
        button("assemblyCancel");
        check(pair == saved(skin, shell), "cancel edit");
        edit(skin);
        button("surfaceBrown");
        check(pair == saved(skin, shell), "keep flipped pair");
        mark("新建 DoubleSkin，翻转顶面后选两侧，核对两面均为双侧");
        create("DoubleSkin", 3);
        choosePair();
        button("surfaceFlip");
        pick(20, 0, 48);
        button("surfaceBoth");
        check(sets()->childCount() == 2, "double sided " + hint());
        auto dual = key(sets()->child(1));
        auto values = saved(dual, shell);
        check(values.keys() == pair.keys() &&
                  values.begin().value() == "Both" &&
                  (values.begin() + 1).value() == "Both",
              "both ignores flip");
        reload("shells");
        check(saved(skin, shell) == pair && saved(dual, shell) == values,
              "reopened sides");
        mcpCheck();
        mark("模型实例上移 11 mm，再绕 Z 轴转 90°。顶层保存并重开");
        subassembly("Middle", baseName, 11, 0);
        subassembly("Top", "Middle", 13, 90);
        reload("top");
        const auto outer = key(item(0));
        QVariantList specs;
        assembly_instance_specs(&specs);
        check(specs.size() == 2, "nested surface count");
        mark("构建装配。核对两份只读表面、四项方向和网格面归属");
        part_tree_->expandAll();
        button("instanceBuild");
        check(hint().contains("构建完成"), "shell build " + hint());
        QStringList names;
        for (const auto &row : specs) {
          auto spec = row.toMap();
          auto name = spec["name"].toString();
          names << name;
          auto sides = spec["surface_sides"].toMap()[outer].toMap();
          check(sides.size() == 2 && !spec.contains("inheritance_error"),
                "inherit sides");
          for (auto it = sides.cbegin(); it != sides.cend(); ++it) {
            auto k = it.key().section("@component:", 0, 0);
            check(it.key().contains("@component:") &&
                      it.value().toString() ==
                          (name.endsWith(".DoubleSkin") ? values : pair)[k]
                              .toString(),
                  "nested side " + name);
          }
          checkGroup(name, 2, 0);
        }
        auto settings = gmsh_panel_->gmsh_settings();
        settings["mesh_size"] = 6.;
        gmsh_panel_->apply_gmsh_settings(settings);
        gmsh_panel_->set_mesh_output_path(dir + "/sides.msh");
        gmsh_panel_->set_mesh_generation_dim(2);
        gmsh_panel_->generate_mesh();
        wait(850);
        check(mesh_snapshot_.mesh_dim == 2 &&
                  mesh_snapshot_.has_group(names[0], 2) &&
                  mesh_snapshot_.has_group(names[1], 2),
              "shell groups on mesh");
        {
          ScopedGmshFileModel mesh(dir + "/sides.msh");
          gmsh::vectorpair groups;
          gmsh::model::getPhysicalGroups(groups, 2);
          int verified = 0;
          for (auto [d, t] : groups) {
            std::string label;
            gmsh::model::getPhysicalName(d, t, label);
            if (!names.contains(QString::fromStdString(label)))
              continue;
            std::vector<size_t> ids;
            std::vector<double> xyz;
            gmsh::model::mesh::getNodesForPhysicalGroup(d, t, ids, xyz);
            check(!ids.empty() && xyz.size() == ids.size() * 3,
                  "empty shell mesh");
            bool top = false, right = false;
            for (size_t i = 0; i < ids.size(); ++i) {
              const bool onTop = std::abs(xyz[3 * i + 2] - 72) < 1.e-5;
              const bool onRight = std::abs(xyz[3 * i + 1] - 40) < 1.e-5;
              check(onTop || onRight, "wrong shell node plane");
              top |= onTop && !onRight;
              right |= onRight && !onTop;
            }
            check(top && right, "missing shell plane");
            ++verified;
            qInfo() << "E03J PASS" << QString::fromStdString(label)
                    << "nodes on Z=72 or Y=40" << ids.size();
          }
          check(verified == 2, "mesh group count");
        }
        qInfo() << "E03J PASS shell mesh nodes" << mesh_snapshot_.node_count;
        mcpCheck();
        mark("测试夹具引用有向面。检查接触和压力输入均拦截，移除夹具");
        auto reject = [&](QString kind, QVariantMap values, QString message) {
          ModelEdit e;
          e.kind = kind;
          e.name = "CheckSide";
          e.params = values;
          auto result = apply_model_edits({e}, ModelSession::Draft);
          check(result.ok, "create guard fixture " + result.error);
          model_tree_adapter_->project_document();
          statusBar()->clearMessage();
          bool synced = sync_model_to_input();
          const auto reason = statusBar()->currentMessage();
          check(!synced && reason.contains(message) &&
                    reason.contains(names[0]),
                "missing side rejection " + reason);
          wait(1450);
          e.action = ModelEdit::Remove;
          e.id =
              model_tree_adapter_->id_for_item(find_root_item(kind)->child(0));
          check(apply_model_edits({e}, ModelSession::Draft).ok, "remove guard");
          model_tree_adapter_->project_document();
          check(!child_count(kind), "fixture retained");
          qInfo().noquote() << "E03J PASS" << reason;
        };
        reject("Interactions",
               {{"type", "Contact"},
                {"primary", "Outside"},
                {"secondary", names[0]}},
               "接触映射");
        reject("Loads", {{"type", "PressureAction"}, {"boundary", names[0]}},
               "压力映射");
        qInfo("E03J PASS internal side, Brown preserves Purple, shell face "
              "flip, cancel, both sides, nested references and MCP");
        qInfo("part_ui_e03_surface_sides PASS");
        return;
      }
      if (batchB == 23 || batchB == 25) {
        const auto baseName = active_model_name_;
        mark("创建独立实例，种子 6 mm。保留原件，沿 X=40 的平面镜像");
        beginInstance();
        button("instanceIndependent");
        numeric("instanceSeed", 6);
        button("instanceOk");
        auto original = key(item(0));
        button("instanceMirror");
        pick(20, 0, 48);
        doneTool();
        numeric("mirrorOffset", 40);
        button("instanceOk");
        check(count() == 2 && data(1)["mirror_x"].toBool() &&
                  data(1)["translate_x"].toDouble() == 80,
              "adjacent mirror " + hint());
        const auto copyId = key(item(1));
        if (batchB == 25) {
          auto tools = findChild<QMenu *>("toolsMenu");
          auto menu = tools ? tools->findChild<QMenu *>("assemblySurfaceMenu")
                            : nullptr;
          auto create =
              menu ? menu->findChild<QAction *>("createAssemblySurface")
                   : nullptr;
          check(create && menu->menuAction()->isVisible() &&
                    create->isEnabled(),
                "Tools Surface Create");
          auto startSurface = [&](QString title) {
            create->trigger();
            wait(630);
            qobject_cast<QLineEdit *>(formChild("surfaceName"))->setText(title);
            wait(650);
            button("instanceOk");
          };
          auto faces = [&] {
            if (!findChild<QListWidget *>("surfaceFaces"))
              grab().save(dir + "/surface-state.png");
            return qobject_cast<QListWidget *>(formChild("surfaceFaces"));
          };
          auto sets = [&] { return find_root_item("Selections"); };
          mark("工具 → 表面 → 创建。输入 Trial，继续，检查空选提示和视口点选");
          startSurface("Trial");
          check(faces()->count() == 12, "twelve solid faces");
          doneTool();
          check(hint().contains("至少") && !sets()->childCount(),
                "empty surface");
          pick(20, 0, 48);
          check(faces()->selectedItems().size() == 1, "picked top");
          mark("按 Shift 加选副本顶面，Ctrl 减选原顶面。按 Esc "
               "取消，不留下表面");
          auto modify = [&](int x, Qt::KeyboardModifiers mods) {
            auto where = assemblyPoint(x, 0, 48);
            auto global = surface->mapToGlobal(where);
            pointer = mapFromGlobal(global);
            for (auto type :
                 {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
              QMouseEvent e(type, where, global, Qt::LeftButton,
                            type == QEvent::MouseButtonPress ? Qt::LeftButton
                                                             : Qt::NoButton,
                            mods);
              QApplication::sendEvent(surface, &e);
            }
            wait(690);
          };
          modify(60, Qt::ShiftModifier);
          check(faces()->selectedItems().size() == 2, "add");
          modify(20, Qt::ControlModifier);
          check(faces()->selectedItems().size() == 1 &&
                    faces()->selectedItems().first()->data(Qt::UserRole) ==
                        copyId,
                "subtract");
          QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
          QApplication::sendEvent(surface, &escape);
          wait(670);
          check(!sets()->childCount(), "cancel surface");
          auto selectContactFace = [&](int index, QString id) {
            combo("surfaceOwner")->setCurrentIndex(index);
            wait(670);
            auto list = faces();
            auto rows = list->findItems("(40, 0, 24)", Qt::MatchContains);
            check(rows.size() == 2, "touching faces");
            auto r = rows.first()->isHidden() ? rows.last() : rows.first();
            check(!r->isHidden() && r->data(Qt::UserRole) == id,
                  "filtered owner");
            list->scrollToItem(r);
            click(list->viewport(), list->visualItemRect(r).center());
            wait(690);
            doneTool();
          };
          auto makeContactSurface = [&](QString name, int index, QString id) {
            startSurface(name);
            selectContactFace(index, id);
            check(sets()->childCount() == index, "create surface " + hint());
            auto row = sets()->child(index - 1);
            auto values = rpcFields("Selections", key(row));
            check(values["type"] == "InstanceSurface" &&
                      values["group_dim"] == 2 &&
                      values["surface_side"] == "Exterior" &&
                      values["instance_ids"].toArray() == QJsonArray{id} &&
                      values["instance_regions"]
                              .toObject()[id]
                              .toArray()
                              .size() == 1,
                  "surface MCP");
          };
          mark("创建 MainFace。按原件筛选，选择质心为 (40, 0, 24) "
               "的面，中键完成");
          makeContactSurface("MainFace", 1, original);
          mark("检查重名保护。换成 OtherFace，在镜像件上选择同一位置的另一侧");
          startSurface("MainFace");
          check(feedback().contains("重复") && sets()->childCount() == 1,
                "duplicate");
          button("instanceCancel");
          makeContactSurface("OtherFace", 2, copyId);
          mark("双击本地表面，核对已有高亮。试选顶面后取消，保留贴合面");
          auto firstId = key(sets()->child(0));
          const auto before = rpcFields("Selections", firstId);
          part_tree_->expandAll();
          wait(400);
          openRow(firstId);
          check(module_tabs_->currentIndex() == 5,
                "wrong module on surface click");
          wait(700);
          check(faces()->selectedItems().size() == 1, "edit selection");
          pick(20, 0, 48);
          button("instanceCancel");
          check(before == rpcFields("Selections", firstId),
                "surface cancel edit");
          mark("保存顶面修改，再改回贴合面。两次编辑均保留原表面编号");
          auto editFirst = [&] {
            part_tree_->expandAll();
            wait(400);
            openRow(firstId);
            wait(600);
            check(faces()->selectedItems().size() == 1,
                  "edit existing surface");
          };
          editFirst();
          pick(20, 0, 48);
          doneTool();
          check(rpcFields("Selections", firstId)["instance_regions"] !=
                    before["instance_regions"],
                "edit surface " + hint());
          editFirst();
          selectContactFace(1, original);
          check(sets()->childCount() == 2 &&
                    rpcFields("Selections", firstId)["instance_regions"] ==
                        before["instance_regions"],
                "restore contact face " + hint());
          mcpCheck();
        }
        mark("中间模型引用两件，上移 11 mm。顶层再上移 13 mm，绕 Z 转 90°");
        subassembly("Middle", baseName, 11, 0);
        auto middle = key(item(0));
        subassembly("Top", "Middle", 13, 90);
        auto outer = key(item(0));
        if (batchB == 25) {
          mark("顶层展开表面，复核两条只读来源。重开、构建装配并生成三维网格");
          reload("contact-geometry");
          auto names = QStringList{"MainFace", "OtherFace"};
          QStringList groups;
          for (auto name : names) {
            auto rows = part_tree_->findItems(name, Qt::MatchExactly |
                                                        Qt::MatchRecursive);
            check(rows.size() == 1 &&
                      rows.first()->parent()->text(0) == "表面" &&
                      rows.first()->childCount() == 1,
                  "inherited surface " + name);
            auto r = rows.first();
            groups << r->child(0)->toolTip(0);
            for (auto q = r; q; q = q->parent())
              q->setExpanded(true);
            part_tree_->scrollToItem(r, QAbstractItemView::PositionAtCenter);
          }
          wait(1100);
          button("instanceBuild");
          check(hint().contains("构建完成"), "contact build " + hint());
          gmsh::vectorpair physical, solids;
          gmsh::model::getEntities(solids, 3);
          gmsh::model::getPhysicalGroups(physical, 2);
          QSet<int> seen;
          for (auto [d, t] : physical) {
            std::string label;
            gmsh::model::getPhysicalName(d, t, label);
            int side = groups.indexOf(QString::fromStdString(label));
            if (side < 0)
              continue;
            std::vector<int> members;
            gmsh::model::getEntitiesForPhysicalGroup(d, t, members);
            check(members.size() == 1 && !seen.contains(members.front()),
                  "distinct contact faces");
            seen << members.front();
            double x, y, z;
            gmsh::model::occ::getCenterOfMass(d, members.front(), x, y, z);
            check(std::hypot(x, y - 40, z - 48) < 1.e-5, "interface position");
            std::vector<int> up, down;
            gmsh::model::getAdjacencies(d, members.front(), up, down);
            check(up.size() == 1, "external face");
            gmsh::model::occ::getCenterOfMass(3, up.front(), x, y, z);
            check(std::abs(y - (side ? 60 : 20)) < 1.e-5, "contact side");
          }
          check(seen.size() == 2 && solids.size() == 2,
                "two faces on two solids");
          auto settings = gmsh_panel_->gmsh_settings();
          settings["mesh_size"] = 6.;
          gmsh_panel_->apply_gmsh_settings(settings);
          gmsh_panel_->set_mesh_output_path(dir + "/contact.msh");
          gmsh_panel_->set_mesh_generation_dim(3);
          bool success = false;
          QString report;
          auto link = connect(gmsh_panel_, &GmshPanel::mesh_generation_finished,
                              this, [&](bool ok, const QString &message) {
                                success = ok;
                                report = message;
                              });
          gmsh_panel_->generate_mesh();
          disconnect(link);
          check(success, "mesh generation " + report);
          wait(970);
          check(mesh_snapshot_.mesh_dim == 3 &&
                    mesh_snapshot_.has_group(groups[0], 2) &&
                    mesh_snapshot_.has_group(groups[1], 2),
                "inherited contact mesh " +
                    mesh_snapshot_.group_names().join(","));
          {
            ScopedGmshFileModel mesh(dir + "/contact.msh");
            gmsh::vectorpair pairs;
            gmsh::model::getPhysicalGroups(pairs, 2);
            QSet<size_t> nodes[2];
            for (auto [dim, tag] : pairs) {
              std::string label;
              gmsh::model::getPhysicalName(dim, tag, label);
              int side = groups.indexOf(QString::fromStdString(label));
              if (side < 0)
                continue;
              std::vector<size_t> ids;
              std::vector<double> xyz;
              gmsh::model::mesh::getNodesForPhysicalGroup(dim, tag, ids, xyz);
              check(!ids.empty() && xyz.size() == ids.size() * 3,
                    "contact nodes");
              for (size_t i = 0; i < ids.size(); ++i) {
                check(std::abs(xyz[3 * i + 1] - 40) < 1.e-5, "contact Y");
                nodes[side].insert(ids[i]);
              }
            }
            check(!nodes[0].empty() && !nodes[1].empty() &&
                      !nodes[0].intersects(nodes[1]),
                  "merged contact nodes");
            qInfo() << "E03I PASS distinct nodes at Y=40" << nodes[0].size()
                    << nodes[1].size();
          }
          qInfo() << "E03I PASS 3D mesh" << mesh_snapshot_.node_count
                  << mesh_snapshot_.element_count << groups;
          mark("相互作用 → 创建表面与表面接触。主面选 "
               "MainFace，同一面不能同时作为从面");
          module_tabs_->setCurrentIndex(7);
          wait(650);
          button("caeInteractions");
          button("caeNew");
          qobject_cast<QLineEdit *>(formChild("caeName"))->setText("Joint");
          button("caeContinue");
          combo("caePrimary")->setCurrentText(groups[0]);
          wait(780);
          button("caeContinue");
          combo("caeSecondary")->setCurrentText(groups[0]);
          button("caeContinue");
          check(qobject_cast<QLabel *>(formChild("caeMessage"))
                    ->text()
                    .contains("不同"),
                "same surface");
          mark("从面改选 OtherFace，交换主从面再复原，保存并重开检查接触输入");
          combo("caeSecondary")->setCurrentText(groups[1]);
          wait(720);
          button("caeContinue");
          button("caeSwap");
          check(combo("caePrimary")->currentText() == groups[1], "swap");
          button("caeSwap");
          button("caeOK");
          button("caeClose");
          reload("contact-pair");
          auto interactions = find_root_item("Interactions");
          check(interactions && interactions->childCount() == 1,
                "saved contact");
          auto pair = rpcFields("Interactions", key(interactions->child(0)));
          auto generated =
              MooseInputGenerator::generate(generator_input()).interactions;
          check(pair["primary"] == groups[0] &&
                    pair["secondary"] == groups[1] &&
                    generated.contains("primary = " + groups[0]) &&
                    generated.contains("secondary = " + groups[1]),
                "contact input " + generated);
          mcpCheck();
          qInfo("E03I PASS two inherited solid surfaces, different owners, "
                "contact editor, generated input, reopen and MCP");
          qInfo("part_ui_e03_contact_surfaces PASS");
          return;
        }
        mark("创建 MirrorJoint，选中整个子装配。两件在 Y=40 处贴合");
        button("instanceSet");
        pick(0, 20, 72);
        doneTool();
        qobject_cast<QLineEdit *>(formChild("instanceSetName"))
            ->setText("MirrorJoint");
        button("instanceLocal");
        combo("instanceRegionScope")->setCurrentIndex(2);
        auto list = qobject_cast<QListWidget *>(formChild("instanceTopology"));
        auto owner = combo("instanceRegionComponent");
        auto filter = combo("instanceRegionFilter");
        check(owner->count() == 3 && owner->itemData(2).toString().contains(
                                         middle + "/" + copyId + "/"),
              "component paths");
        filter->setCurrentIndex(2);
        wait(600);
        auto matching = [&](QString text) {
          QList<QListWidgetItem *> visible;
          for (int i = 0; i < list->count(); ++i)
            if (!list->item(i)->isHidden() &&
                list->item(i)->text().contains(text))
              visible << list->item(i);
          return visible;
        };
        check(matching("(0, 40, 48)").size() == 2,
              "expected two coincident faces");
        mark("按子实例路径筛选镜像件，选取贴合面。切回全部，检查只选了一侧");
        owner->setCurrentIndex(2);
        wait(750);
        auto rows = matching("(0, 40, 48)");
        check(rows.size() == 1, "ambiguous face filter");
        auto face = rows.front();
        list->scrollToItem(face);
        wait(350);
        click(list->viewport(), list->visualItemRect(face).center());
        owner->setCurrentIndex(0);
        wait(740);
        check(face->isSelected() && list->selectedItems().size() == 1 &&
                  matching("(0, 40, 48)").size() == 2,
              "lost face");
        owner->setCurrentIndex(2);
        auto add = [&](int dim, double x, QString point) {
          filter->setCurrentIndex(4 - dim);
          wait(550);
          auto where = assemblyPoint(x, 40, 72);
          auto global = surface->mapToGlobal(where);
          pointer = mapFromGlobal(global);
          for (auto type :
               {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent e(type, where, global, Qt::LeftButton,
                          type == QEvent::MouseButtonPress ? Qt::LeftButton
                                                           : Qt::NoButton,
                          Qt::ShiftModifier);
            QApplication::sendEvent(surface, &e);
          }
          wait(700);
          auto matches = matching(point);
          check(matches.size() == 1 && matches.front()->isSelected(),
                "nested pick " + point + " " + hint());
        };
        mark("仅在镜像件上按 Shift 加选贴合面的上边，再点选右端顶点");
        add(1, 0, "(0, 40, 72)");
        add(0, 15, "(15, 40, 72)");
        mark("对照源部件局部顶点 (40, −15, "
             "48)。恢复全部实例与全部类型，中键完成");
        combo("instanceRegionCoordinates")->setCurrentIndex(1);
        wait(850);
        check(matching("(40, -15, 48)").size() == 1 &&
                  matching("(40, -15, 48)").first()->isSelected(),
              "local endpoint");
        combo("instanceRegionCoordinates")->setCurrentIndex(0);
        owner->setCurrentIndex(0);
        filter->setCurrentIndex(0);
        wait(820);
        check(list->selectedItems().size() == 3, "mixed count");
        QJsonObject expected;
        for (auto row : list->selectedItems()) {
          auto ref = row->data(Qt::UserRole + 1).toString();
          check(ref.contains("@component:" + middle + "/" + copyId + "/") &&
                    !ref.contains(original + "/"),
                "wrong path " + ref);
          expected[row->data(Qt::UserRole + 2).toString()] =
              QJsonObject{{outer, QJsonArray{ref}}};
        }
        doneTool();
        auto sets = find_root_item("Selections");
        check(sets && sets->childCount() == 1, "missing nested set " + hint());
        auto setId = key(sets->child(0));
        auto verifyJoint = [&](int y, bool mesh) {
          auto fields = rpcFields("Selections", setId);
          check(key(item(0)) == outer &&
                    fields["group_name"] == "MirrorJoint" &&
                    fields["regions_by_dim"].toObject() == expected &&
                    expected.size() == 3,
                "MCP nested set changed");
          button("instanceBuild");
          wait(550);
          check(hint().contains("构建完成"), "joint build " + hint());
          gmsh::vectorpair solids, groups;
          gmsh::model::getEntities(solids, 3);
          check(solids.size() == 2, "two solids");
          QSet<int> owners[2][3];
          for (auto solid : solids) {
            double a, b, c;
            gmsh::model::occ::getCenterOfMass(3, solid.second, a, b, c);
            int side = b > 40;
            check(std::abs(b - (side ? y + 20 : 20)) < 1.e-5,
                  "wrong solid centre");
            gmsh::vectorpair roots{solid};
            for (int d = 2; d >= 0; --d) {
              gmsh::vectorpair children;
              gmsh::model::getBoundary(roots, children, false, false, false);
              for (auto child : children)
                owners[side][d] << child.second;
              roots = children;
            }
          }
          gmsh::model::getPhysicalGroups(groups);
          if (mesh)
            gmsh::model::mesh::generate(3);
          QSet<int> seen;
          for (auto [dim, tag] : groups) {
            std::string name;
            gmsh::model::getPhysicalName(dim, tag, name);
            if (name.rfind("MirrorJoint_", 0) != 0)
              continue;
            std::vector<int> tags;
            gmsh::model::getEntitiesForPhysicalGroup(dim, tag, tags);
            check(dim <= 2 && tags.size() == 1 && !owners[0][dim].isEmpty() &&
                      owners[1][dim].contains(tags.front()) &&
                      !owners[0][dim].contains(tags.front()),
                  "wrong joint side");
            double cx, cy, cz;
            if (dim) {
              gmsh::model::occ::getCenterOfMass(dim, tags.front(), cx, cy, cz);
            } else {
              std::vector<double> coords;
              gmsh::model::getValue(0, tags.front(), {}, coords);
              cx = coords.at(0);
              cy = coords.at(1);
              cz = coords.at(2);
            }
            check(std::hypot(cx - (dim ? 0 : 15), cy - y,
                             cz - (dim == 2 ? 48 : 72)) < 1.e-5,
                  "wrong joint coordinates");
            seen << dim;
            if (!mesh)
              continue;
            std::vector<size_t> ids;
            std::vector<double> xyz;
            gmsh::model::mesh::getNodesForPhysicalGroup(dim, tag, ids, xyz);
            check(!ids.empty() && (dim || ids.size() == 1) &&
                      xyz.size() == 3 * ids.size(),
                  "joint nodes");
            for (size_t i = 0; i < xyz.size(); i += 3)
              check(std::abs(xyz[i + 1] - y) < 1.e-5 &&
                        std::abs(xyz[i]) <= 15.00001 &&
                        xyz[i + 2] >= 23.99999 && xyz[i + 2] <= 72.00001 &&
                        (dim == 2 || std::abs(xyz[i + 2] - 72) < 1.e-5) &&
                        (dim || std::abs(xyz[i] - 15) < 1.e-5),
                    "misplaced joint nodes");
            qInfo() << "E03G PASS nodes" << dim << ids.size() << "Y" << y;
          }
          check(seen.size() == 3, "three joint groups");
          qInfo() << "E03G PASS mirror only, all three dimensions Y" << y;
        };
        mark("构建后分别遍历两个实体的边界，确认三组均只属于镜像件");
        verifyJoint(40, false);
        reload("coincident");
        verifyJoint(40, false);
        mcpCheck();
        mark("回到源模型，把镜像件的 X 平移从 80 改成 100，原件不动");
        switchTo(baseName);
        module_tabs_->setCurrentIndex(5);
        wait(650);
        openRow(copyId);
        wait(450);
        numeric("translate_x", 100);
        button("instanceOk");
        check(data(1)["translate_x"].toDouble() == 100 &&
                  key(item(0)) == original,
              "move leaf");
        mark("返回顶层，镜像件沿 Y 移动 20 mm。重建并核对三个成员仍属于副本");
        switchTo("Top");
        module_tabs_->setCurrentIndex(5);
        wait(650);
        verifyJoint(60, false);
        mark("保存重开，生成三维网格。逐节点核对 Y=60，顶点为 (15, 60, 72)");
        reload("moved-leaf");
        verifyJoint(60, true);
        mcpCheck();
        qInfo("E03G PASS coincident mirror interface, three models, moved "
              "child, reload and MCP");
        qInfo("part_ui_e03_nested_boundary PASS");
        return;
      }
      if (batchB == 22 || batchB == 24) {
        mark("创建独立实例，网格尺寸为 6 mm。以点和法向定义镜像平面");
        beginInstance();
        button("instanceIndependent");
        numeric("instanceSeed", 6);
        button("instanceOk");
        check(count() == 1, "instance count " + hint());
        auto originalId = key(item(0));
        button("instanceMirror");
        pick(20, 0, 48);
        doneTool();
        mark("通过点 (−40, 0, 0)，法向 (1, 1, 0)。保留原实例并确认斜面镜像");
        combo("mirrorPlane")->setCurrentIndex(3);
        numeric("mirrorPoint_x", -40);
        numeric("mirrorNormal_y", 1);
        wait(920);
        button("instanceOk");
        check(count() == 2 && data(1)["mirror_source_id"] == originalId &&
                  data(1)["mirror_x"].toBool(),
              "mirror " + hint());
        auto reflected = key(item(1));
        mark("装配 → 创建集。选中镜像实例，中键完成，命名为 MirrorRim");
        button("instanceSet");
        pick(-40, -60, 48);
        doneTool();
        qobject_cast<QLineEdit *>(formChild("instanceSetName"))
            ->setText("MirrorRim");
        button("instanceLocal");
        combo("instanceRegionScope")->setCurrentIndex(2);
        wait(740);
        auto list = qobject_cast<QListWidget *>(formChild("instanceTopology"));
        auto coordinates = combo("instanceRegionCoordinates");
        auto selectBoundary = [&](int dim, double x, double y, QString expected,
                                  QString local) {
          combo("instanceRegionFilter")->setCurrentIndex(4 - dim);
          wait(520);
          auto where = assemblyPoint(x, y, 48);
          auto global = surface->mapToGlobal(where);
          pointer = mapFromGlobal(global);
          for (auto t :
               {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent e(t, where, global, Qt::LeftButton,
                          t == QEvent::MouseButtonPress ? Qt::LeftButton
                                                        : Qt::NoButton,
                          dim == 2 ? Qt::NoModifier : Qt::ShiftModifier);
            QApplication::sendEvent(surface, &e);
          }
          wait(800);
          QListWidgetItem *picked = nullptr;
          for (int i = 0; i < list->count(); ++i) {
            auto r = list->item(i);
            if (r->isSelected() && r->data(Qt::UserRole + 2).toInt() == dim)
              picked = r;
          }
          check(picked && picked->data(Qt::UserRole) == reflected &&
                    picked->text().contains(expected),
                "assembly coordinates " + expected + " got " +
                    (picked ? picked->text() : hint()));
          auto signature = picked->data(Qt::UserRole + 1).toString();
          coordinates->setCurrentIndex(1);
          wait(780);
          check(picked->isSelected() && picked->text().contains(local) &&
                    picked->data(Qt::UserRole + 1) == signature,
                "local coordinates " + picked->text());
          coordinates->setCurrentIndex(0);
          wait(700);
          check(picked->isSelected() && picked->text().contains(expected),
                "restore world");
          return signature;
        };
        mark("几何范围 → 面。选择顶面，在装配与局部坐标之间切换，检查选区不变");
        auto face =
            selectBoundary(2, -40, -60, "(-40, -60, 48)", "(20, 0, 48)");
        mark("切换到边，按 Shift 加选顶面的长边。核对装配坐标 (−25, −60, 48)");
        auto edge =
            selectBoundary(1, -25, -60, "(-25, -60, 48)", "(20, -15, 48)");
        mark("切换到顶点，按 Shift 加选端点。局部 (0, −15, 48) 映射到 (−25, "
             "−40, 48)");
        auto vertex =
            selectBoundary(0, -25, -40, "(-25, -40, 48)", "(0, -15, 48)");
        combo("instanceRegionFilter")->setCurrentIndex(0);
        wait(680);
        check(list->selectedItems().size() == 3, "selected boundary count");
        doneTool();
        auto sets = find_root_item("Selections");
        check(sets && sets->childCount() == 1, "selection created " + hint());
        auto setId = key(sets->child(0));
        if (batchB == 24) {
          const auto baseName = active_model_name_;
          const auto sourceRefs =
              rpcFields("Selections", setId)["regions_by_dim"].toObject();
          check(sourceRefs.size() == 3, "source set");
          mark("新建 Middle 引用源模型，上移 11 mm。为整个子装配创建体集 Both");
          subassembly("Middle", baseName, 11, 0);
          const auto innerName = item(0)->text(0);
          button("instanceSet");
          pick(20, 0, 59);
          doneTool();
          qobject_cast<QLineEdit *>(formChild("instanceSetName"))
              ->setText("Both");
          wait(710);
          button("instanceOk");
          check(find_root_item("Selections")->childCount() == 1,
                "own selection");
          mark("在 Top 中引用 Middle，绕 Z 转 90°，上移 13 "
               "mm。展开装配实例下的集");
          subassembly("Top", "Middle", 13, 90);
          auto parentName = item(0)->text(0);
          auto prefix = parentName + "." + innerName + ".MirrorRim_";
          auto inherited = [&](QString title, QString source, int groups) {
            auto rows = part_tree_->findItems(title, Qt::MatchExactly |
                                                         Qt::MatchRecursive);
            check(rows.size() == 1,
                  "tree count " + title + " " + QString::number(rows.size()));
            auto row = rows.front();
            check(row->parent()->text(0) == "集" &&
                      row->data(0, Qt::UserRole + 4) == source &&
                      row->data(0, Qt::UserRole).toString().isEmpty() &&
                      row->childCount() == groups,
                  "readonly " + title);
            for (auto r = row; r; r = r->parent())
              r->setExpanded(true);
            part_tree_->scrollToItem(row, QAbstractItemView::PositionAtCenter);
            return row;
          };
          auto inspect = [&] {
            check(!find_root_item("Selections")->childCount(),
                  "inherited sets copied");
            auto both = inherited("Both", "Middle", 1);
            check(both->child(0)->text(0) == "体" &&
                      both->child(0)->toolTip(0) == parentName + ".Both",
                  "whole path");
            auto rim = inherited("MirrorRim", baseName, 3);
            check(rim->parent()->parent()->text(0) == innerName &&
                      rim->child(0)->text(0) == "面" &&
                      rim->child(1)->text(0) == "边" &&
                      rim->child(2)->text(0) == "顶点" &&
                      rim->child(0)->toolTip(0) == prefix + "faces",
                  "nested path");
            part_tree_->scrollToItem(rim->child(0),
                                     QAbstractItemView::PositionAtCenter);
            auto where = part_tree_->visualItemRect(rim->child(0)).center();
            check(part_tree_->viewport()->rect().contains(where),
                  "tree detail is clipped");
            click(part_tree_->viewport(), where);
            wait(920);
            check(hint().contains(prefix + "faces"),
                  "group path status " + hint());
          };
          auto verify = [&](int height, bool mesh) {
            button("instanceBuild");
            wait(780);
            check(hint().contains("构建完成"), "inherited build " + hint());
            gmsh::vectorpair physical;
            gmsh::model::getPhysicalGroups(physical);
            if (mesh)
              gmsh::model::mesh::generate(3);
            QSet<int> seen;
            for (auto [dim, tag] : physical) {
              std::string raw;
              gmsh::model::getPhysicalName(dim, tag, raw);
              auto label = QString::fromStdString(raw);
              if (!label.startsWith(prefix) && label != parentName + ".Both")
                continue;
              std::vector<int> members;
              gmsh::model::getEntitiesForPhysicalGroup(dim, tag, members);
              check(!seen.contains(dim), "duplicate group");
              seen << dim;
              if (dim == 3) {
                check(label == parentName + ".Both" && members.size() == 2,
                      "inherited whole");
                continue;
              }
              check(
                  members.size() == 1 &&
                      label ==
                          prefix +
                              QStringList{"vertices", "edges", "faces"}.at(dim),
                  "inherited dimensional name");
              double x, y, z;
              if (dim)
                gmsh::model::occ::getCenterOfMass(dim, members.front(), x, y,
                                                  z);
              else {
                std::vector<double> p;
                gmsh::model::getValue(0, members.front(), {}, p);
                x = p.at(0);
                y = p.at(1);
                z = p.at(2);
              }
              check(std::hypot(x - (dim ? 60 : 40), y + (dim == 2 ? 40 : 25),
                               z - height) < 1.e-5,
                    "wrong nested centre");
              if (!mesh)
                continue;
              std::vector<size_t> ids;
              std::vector<double> xyz;
              gmsh::model::mesh::getNodesForPhysicalGroup(dim, tag, ids, xyz);
              check(!ids.empty() && ids.size() * 3 == xyz.size() &&
                        (dim || ids.size() == 1),
                    "missing inherited nodes");
              for (size_t i = 0; i < xyz.size(); i += 3)
                check(std::abs(xyz[i + 2] - height) < 1.e-5 &&
                          xyz[i] > 39.9999 && xyz[i] < 80.0001 &&
                          xyz[i + 1] > -55.0001 && xyz[i + 1] < -24.9999 &&
                          (dim == 2 || std::abs(xyz[i + 1] + 25) < 1.e-5) &&
                          (dim || std::abs(xyz[i] - 40) < 1.e-5),
                      "inherited node leak");
              qInfo() << "E03H PASS mesh" << label << ids.size() << height;
            }
            check(seen.size() == 4, "inherited groups");
            qInfo() << "E03H PASS inherited Both and MirrorRim Z" << height;
          };
          wait(700);
          inspect();
          mark("构建并重开。Both 含两个实体，MirrorRim "
               "的三个边界组仅来自镜像件");
          verify(72, false);
          reload("inherited");
          inspect();
          verify(72, false);
          mcpCheck();
          mark("在模型树搜索 MirrorRim。双击只读集合，切回拥有它的源模型");
          model_tree_filter_->setText("MirrorRim");
          wait(790);
          auto rim = inherited("MirrorRim", baseName, 3);
          auto pos = part_tree_->visualItemRect(rim).center();
          auto tree = part_tree_->viewport();
          click(tree, pos);
          mouse(tree, pos, QEvent::MouseButtonDblClick, Qt::LeftButton,
                Qt::LeftButton);
          mouse(tree, pos, QEvent::MouseButtonRelease, Qt::LeftButton,
                Qt::NoButton);
          wait(1100);
          check(
              active_model_name_ == baseName &&
                  rpcFields("Selections", setId)["regions_by_dim"].toObject() ==
                      sourceRefs,
              "source context");
          model_tree_filter_->clear();
          module_tabs_->setCurrentIndex(5);
          wait(720);
          mark("只在源模型把镜像件上移 10 mm，核对原集合引用和 MCP 会话");
          openRow(reflected);
          wait(520);
          numeric("translate_z", 10);
          button("instanceOk");
          check(
              data(1)["translate_z"].toDouble() == 10 &&
                  rpcFields("Selections", setId)["regions_by_dim"].toObject() ==
                      sourceRefs,
              "source motion");
          mcpCheck();
          mark("返回 Top，重开并划网格。继承的面、边、顶点都移到 Z=82");
          switchTo("Top");
          module_tabs_->setCurrentIndex(5);
          wait(720);
          reload("inherited-moved");
          inspect();
          verify(82, true);
          mcpCheck();
          qInfo("E03H PASS readonly tree paths, source switch, four derived "
                "groups, movement, reload and MCP");
          qInfo("part_ui_e03_inherited_sets PASS");
          return;
        }
        auto buildRim = [&](int z, bool mesh) {
          auto ref = rpcFields("Selections", setId);
          auto by = ref["regions_by_dim"].toObject();
          check(
              count() == 2 && key(item(0)) == originalId &&
                  key(item(1)) == reflected &&
                  ref["group_name"] == "MirrorRim" &&
                  ref["instance_ids"].toArray() == QJsonArray{reflected} &&
                  by.size() == 3 &&
                  by["2"].toObject()[reflected].toArray() == QJsonArray{face} &&
                  by["1"].toObject()[reflected].toArray() == QJsonArray{edge} &&
                  by["0"].toObject()[reflected].toArray() == QJsonArray{vertex},
              "MCP mirrored references " +
                  QString::fromUtf8(QJsonDocument(ref).toJson()));
          button("instanceBuild");
          wait(620);
          gmsh::vectorpair groups;
          gmsh::model::getPhysicalGroups(groups);
          check(!groups.empty(), "mirror build " + hint());
          if (mesh)
            gmsh::model::mesh::generate(3);
          QSet<int> seen;
          for (auto [dim, tag] : groups) {
            std::string group;
            gmsh::model::getPhysicalName(dim, tag, group);
            if (group.rfind("MirrorRim_", 0) != 0)
              continue;
            check(dim <= 2 &&
                      QString::fromStdString(group) ==
                          "MirrorRim_" +
                              QStringList{"vertices", "edges", "faces"}.at(dim),
                  "boundary dim");
            std::vector<int> tags;
            gmsh::model::getEntitiesForPhysicalGroup(dim, tag, tags);
            check(tags.size() == 1, "wrong number of entities");
            double x, y, h;
            if (dim)
              gmsh::model::occ::getCenterOfMass(dim, tags.front(), x, y, h);
            else {
              std::vector<double> coord;
              gmsh::model::getValue(0, tags.front(), {}, coord);
              x = coord.at(0);
              y = coord.at(1);
              h = coord.at(2);
            }
            check(std::hypot(x + (dim == 2 ? 40 : 25), y + (dim == 0 ? 40 : 60),
                             h - z) < 1.e-6,
                  QString("wrong mirror %1 %2 %3 %4")
                      .arg(dim)
                      .arg(x)
                      .arg(y)
                      .arg(h));
            seen << dim;
            if (mesh) {
              std::vector<size_t> ids;
              std::vector<double> points;
              gmsh::model::mesh::getNodesForPhysicalGroup(dim, tag, ids,
                                                          points);
              check(!ids.empty() && (dim != 0 || ids.size() == 1) &&
                        points.size() == 3 * ids.size(),
                    "empty group");
              for (size_t i = 0; i < points.size(); i += 3)
                check(std::abs(points[i + 2] - z) < 1.e-6 &&
                          points[i] < -24.9999 && points[i] > -55.0001 &&
                          points[i + 1] < -39.9999 &&
                          points[i + 1] > -80.0001 &&
                          (dim == 2 || std::abs(points[i] + 25) < 1.e-6) &&
                          (dim || std::abs(points[i + 1] + 40) < 1.e-6),
                      "node leaked to original");
              qInfo() << "E03F nodes" << dim << ids.size() << x << y << h;
            }
          }
          check(seen.size() == 3, "missing dimension " + hint());
        };
        mark("构建装配。核对三个物理组均属于副本，原件没有加入 MirrorRim");
        buildRim(48, false);
        mark("再次镜像副本，选 XY 平面、偏移 30 mm，取消保留原实例");
        button("instanceMirror");
        pick(-40, -60, 48);
        doneTool();
        combo("mirrorPlane")->setCurrentIndex(2);
        numeric("mirrorOffset", 30);
        button("mirrorCopy");
        wait(710);
        button("instanceOk");
        check(count() == 2 && !data(1)["mirror_x"].toBool(),
              "second reflection " + hint());
        buildRim(12, false);
        mark("原顶面翻至 Z=12。撤销后 Z=48，重做后回到 Z=12，集合标识不变");
        undo();
        buildRim(48, false);
        redo();
        buildRim(12, false);
        mark("保存重开，生成三维网格。逐节点检查面、边和顶点，复核稳定引用");
        reload("mirror-rim");
        buildRim(12, true);
        mcpCheck();
        qInfo("E03F PASS oblique reflected copy, local and assembly "
              "coordinates, in-place second mirror, undo, redo, reload, 3 mesh "
              "groups and MCP");
        qInfo("part_ui_e03_mirrored_set PASS");
        return;
      }
      if (batchB == 17) {
        mark("创建独立实例，保留源部件和第一个实例的位置");
        beginInstance();
        button("instanceIndependent");
        button("instanceApply");
        check(count() == 1 && data(0)["independent"].toBool(), "independent");
        mark("再创建一个独立实例，绕 Y 旋转 90°，平移至 X=65、Z=50");
        selectPart();
        group();
        numeric("rotate_y", 90);
        numeric("translate_x", 65);
        numeric("translate_z", 50);
        button("instanceOk");
        check(count() == 2 && data(1)["rotate_y"].toDouble() == 90,
              "second " + hint());
        auto first = key(item(0)), second = key(item(1));
        auto localSet = [&](QString name) {
          button("instanceSet");
          pick(20, 0, 48);
          doneTool();
          button("instanceLocal");
          if (name == "AfterCut") {
            auto scope = combo("instanceRegionScope");
            check(scope->currentIndex() == 0, "cut cells by default");
            scope->setCurrentIndex(1);
            wait(710);
          }
          auto list = qobject_cast<QListWidget *>(formChild("instanceRegions"));
          check(list && list->count() == 1, "source regions " + hint());
          click(list->viewport(), list->visualItemRect(list->item(0)).center());
          qobject_cast<QLineEdit *>(formChild("instanceSetName"))
              ->setText(name);
          wait(670);
          button("instanceOk");
        };
        mark("仅选首个实例的源区域建立 BeforeCut，第二个实例不加入集合");
        localSet("BeforeCut");
        auto regionCount = [&](QString name, int expected) {
          gmsh::vectorpair groups;
          gmsh::model::getPhysicalGroups(groups, 3);
          int n = 0;
          for (auto [dim, g] : groups) {
            std::string title;
            gmsh::model::getPhysicalName(dim, g, title);
            if (title != name.toStdString())
              continue;
            std::vector<int> tags;
            gmsh::model::getEntitiesForPhysicalGroup(dim, g, tags);
            for (int t : tags) {
              double x, y, z;
              gmsh::model::occ::getCenterOfMass(dim, t, x, y, z);
              check(std::abs(x - 20) < 1.e-6, "other instance leaked");
              if (name == "Upper") {
                check(z > 24 && (expected == 1
                                     ? std::abs(z - 36) < 1e-6
                                     : std::abs(std::abs(z - 36) - 6) < 1e-6),
                      "wrong child " + QString::number(z));
              }
              if (name == "TopSlice")
                check(std::abs(z - 42) < 1e-6, "wrong slice");
              ++n;
            }
          }
          check(n == expected, name + " expected " + QString::number(expected) +
                                   " got " + QString::number(n) + " " + hint());
        };
        auto chooseAll = [&] {
          button("instancePartition");
          auto list =
              qobject_cast<QListWidget *>(formChild("partitionInstance"));
          drag(QPoint(surface->width() - 2, surface->height() - 2),
               QPoint(2, 2));
          check(list->selectedItems().size() == 2, "box select both instances");
          combo("partitionSpace")->setCurrentIndex(1);
          wait(650);
        };
        auto splitAll = [&] {
          numeric("instancePlaneOffset", 24);
          click(surface, surface->rect().center(), Qt::MiddleButton);
          wait(650);
          check(feedback().contains("4 个体"), "preview " + feedback());
          wait(1200);
        };
        auto unchanged = [&] {
          for (int i = 0; i < 2; ++i)
            check(data(i)["instance_planes"].toList().isEmpty(),
                  "partial result");
        };
        mark("切分 → 体 → 装配全局，框选两个实例。Z=8 只穿过首件，整组拒绝");
        chooseAll();
        numeric("instancePlaneOffset", 8);
        button("instanceOk");
        check(feedback().contains("未贯穿"), "invalid " + feedback());
        unchanged();
        mark("改为 Z=24，中键预览四个体。取消后检查两个实例均未写入");
        splitAll();
        button("instanceCancel");
        unchanged();
        mark("提交同一切面，撤销一次，同时恢复两个实例");
        chooseAll();
        splitAll();
        button("instanceOk");
        undo();
        unchanged();
        button("instanceBuild");
        regionCount("BeforeCut", 1);
        mark("再次提交并构建，验证两侧切口都落在装配坐标 Z=24");
        chooseAll();
        splitAll();
        button("instanceOk");
        auto verifyBuild = [&] {
          check(key(item(0)) == first && key(item(1)) == second, "id");
          for (int i = 0; i < 2; ++i)
            check(data(i)["instance_planes"].toList().size() == 1,
                  "plane count");
          button("instanceBuild");
          gmsh::vectorpair solids;
          gmsh::model::getEntities(solids, 3);
          check(solids.size() == 4, "assembly build " + hint());
          int left = 0, right = 0;
          double total = 0;
          for (auto [dim, tag] : solids) {
            double a, b, c, x, y, z, vol;
            gmsh::model::getBoundingBox(dim, tag, a, b, c, x, y, z);
            gmsh::model::occ::getMass(dim, tag, vol);
            total += vol;
            check(std::min(std::abs(c - 24), std::abs(z - 24)) < .001,
                  "world plane");
            if (a < 50)
              ++left;
            else
              ++right;
          }
          check(left == 2 && right == 2 && std::abs(total - 115200) < .01 &&
                    find_root_item("Features")->childCount() == 1,
                "mass or source");
        };
        mark("切分后按原区域建立 AfterCut，构建后核对两个集各含首件的两个子体");
        localSet("AfterCut");
        verifyBuild();
        regionCount("BeforeCut", 2);
        regionCount("AfterCut", 2);
        mark("保存重开，按实例标识恢复各自的局部切面，重新构建并校验总体积");
        reload("world");
        verifyBuild();
        regionCount("BeforeCut", 2);
        regionCount("AfterCut", 2);
        qInfo("E03B PASS before and after partition, one original solid, two "
              "children, no other instance, reload");
        qInfo("R18B PASS world plane 2 instances 4 volumes Z=24 mass 115200 "
              "cancel atomic undo reload");
        auto currentCell = [&](QString name, int expected) {
          button("instanceSet");
          pick(20, 0, 48);
          doneTool();
          button("instanceLocal");
          auto list = qobject_cast<QListWidget *>(formChild("instanceCells"));
          check(list->count() == expected && list->selectedItems().empty(),
                "cut cell list");
          pick(20, 0, 46);
          check(list->selectedItems().size() == 1, "one cell picked " + hint());
          auto scope = combo("instanceRegionScope");
          scope->setCurrentIndex(1);
          wait(510);
          scope->setCurrentIndex(0);
          wait(510);
          check(list->selectedItems().empty(), "stale selection");
          pick(20, 0, 46);
          check(list->selectedItems().size() == 1,
                "one cell repicked " + hint());
          qobject_cast<QLineEdit *>(formChild("instanceSetName"))
              ->setText(name);
          wait(1080);
          click(surface, surface->rect().center(), Qt::MiddleButton);
          wait(910);
          button("instanceBuild");
        };
        mark("在首件上点选上半体，切换选区清空旧选择。重选并中键完成 Upper");
        currentCell("Upper", 2);
        regionCount("Upper", 1);
        auto cutAgain = [&] {
          button("instancePartition");
          auto list =
              qobject_cast<QListWidget *>(formChild("partitionInstance"));
          click(list->viewport(), list->visualItemRect(list->item(0)).center());
          check(list->selectedItems().size() == 1, "one instance");
          combo("partitionSpace")->setCurrentIndex(0);
          numeric("instancePlaneOffset", 36);
          button("previewInstanceCut");
          check(feedback().contains("3 个体"), "second preview " + feedback());
          wait(720);
          button("instanceOk");
          button("instanceBuild");
          regionCount("BeforeCut", 3);
          regionCount("AfterCut", 3);
          regionCount("Upper", 2);
        };
        mark("仅在首件 Z=36 处再次切分。Upper 继承两块，源区域包含三块");
        cutAgain();
        mark("撤销第二刀，检查上半体恢复为单体，再次提交同一切面");
        undo();
        button("instanceBuild");
        regionCount("Upper", 1);
        cutAgain();
        mark("点选最高的一块，单独建立 TopSlice，检查质心 Z=42 mm");
        currentCell("TopSlice", 3);
        regionCount("TopSlice", 1);
        mark("保存重开并构建，逐体核对首件的集合与第二件互不串用");
        reload("twice");
        button("instanceBuild");
        regionCount("BeforeCut", 3);
        regionCount("AfterCut", 3);
        regionCount("Upper", 2);
        regionCount("TopSlice", 1);
        check(data(0)["instance_planes"].toList().size() == 2 &&
                  data(1)["instance_planes"].toList().size() == 1,
              "reloaded cuts");
        qInfo("E03C PASS viewport cell, selection reset, two cuts, undo, "
              "reopen, source=3 upper=2 top=1");
        mark("核对 MCP 中两次选体的引用，并回读三维网格的实际节点范围");
        auto sets = find_root_item("Selections");
        int checked = 0;
        for (int i = 0; i < sets->childCount(); ++i) {
          auto row = sets->child(i);
          if (row->text(0) != "Upper" && row->text(0) != "TopSlice")
            continue;
          auto regions =
              rpcFields("Selections", key(row))["instance_regions"].toObject();
          auto selected = regions.value(first).toArray();
          check(regions.size() == 1 && selected.size() == 1 &&
                    selected.first().toString().contains(
                        row->text(0) == "Upper" ? "@cell:1:" : "@cell:2:"),
                "MCP cell reference");
          ++checked;
        }
        check(checked == 2, "MCP cell sets");
        gmsh::model::mesh::generate(3);
        gmsh::vectorpair groups;
        gmsh::model::getPhysicalGroups(groups, 3);
        int validated = 0;
        for (auto [dim, tag] : groups) {
          std::string name;
          gmsh::model::getPhysicalName(dim, tag, name);
          if (name != "BeforeCut" && name != "AfterCut" && name != "Upper" &&
              name != "TopSlice")
            continue;
          std::vector<std::size_t> ids;
          std::vector<double> xyz;
          gmsh::model::mesh::getNodesForPhysicalGroup(dim, tag, ids, xyz);
          check(!ids.empty() && xyz.size() == 3 * ids.size(), "empty mesh set");
          double low = 1e20, high = -1e20;
          for (size_t i = 0; i < xyz.size(); i += 3) {
            check(xyz[i] >= -1e-6 && xyz[i] <= 40 + 1e-6, "mesh instance leak");
            low = std::min(low, xyz[i + 2]);
            high = std::max(high, xyz[i + 2]);
          }
          double bottom = name == "TopSlice" ? 36. : name == "Upper" ? 24. : 0.;
          check(std::abs(low - bottom) < 1e-6 && std::abs(high - 48) < 1e-6,
                "mesh extent");
          ++validated;
          qInfo() << "E03C PASS mesh nodes" << QString::fromStdString(name)
                  << ids.size() << low << high;
        }
        check(validated == 4, "missing mesh groups");
        qInfo("E03C PASS MCP two instance cell keys and four 3D mesh sets");
        wait(840);
        mcpCheck();
        mcpWrite(id, 48, 1);
        mark("新建中间模型，引用已连续切分的两个实例，上移 11 mm");
        subassembly("Middle", active_model_name_, 11, 0);
        mark("顶层再引用中间模型，绕 Z 旋转 90°，上移 13 mm");
        subassembly("Top", "Middle", 13, 90);
        const auto outer = key(item(0));
        mark("创建顶层集，视口选中首件最上层，五个子体仅选其一");
        button("instanceSet");
        pick(0, 20, 72);
        doneTool();
        button("instanceLocal");
        auto nestedCells =
            qobject_cast<QListWidget *>(formChild("instanceCells"));
        check(nestedCells->count() == 5, "five cells");
        pick(0, 20, 72);
        check(nestedCells->selectedItems().size() == 1,
              "nested selection " + hint());
        const auto ref = nestedCells->selectedItems()
                             .first()
                             ->data(Qt::UserRole + 1)
                             .toString();
        check(ref.contains(first + "/") && ref.contains("@cell:2:"),
              "wrong ancestor " + ref);
        qobject_cast<QLineEdit *>(formChild("instanceSetName"))
            ->setText("NestedTip");
        wait(960);
        doneTool();
        auto verifyTip = [&] {
          button("instanceBuild");
          gmsh::vectorpair all;
          gmsh::model::getEntities(all, 3);
          check(all.size() == 5, "nested build " + hint());
          gmsh::model::getPhysicalGroups(all, 3);
          int found = 0;
          for (auto [dim, tag] : all) {
            std::string name;
            gmsh::model::getPhysicalName(dim, tag, name);
            if (name != "NestedTip")
              continue;
            std::vector<int> members;
            gmsh::model::getEntitiesForPhysicalGroup(dim, tag, members);
            check(members.size() == 1, "nested group size");
            double x, y, z, volume;
            gmsh::model::occ::getCenterOfMass(dim, members.front(), x, y, z);
            gmsh::model::occ::getMass(dim, members.front(), volume);
            check(
                std::abs(x) < 1e-6 && std::abs(y - 20) < 1e-6 &&
                    std::abs(z - 66) < 1e-6 && std::abs(volume - 14400) < 1e-5,
                "nested centroid " + QString("%1 %2 %3").arg(x).arg(y).arg(z));
            found++;
          }
          check(found == 1, "NestedTip physical group");
          auto rows = find_root_item("Selections");
          check(rows->childCount() == 1 &&
                    rpcFields("Selections",
                              key(rows->child(0)))["instance_regions"]
                            .toObject()
                            .value(outer)
                            .toArray() == QJsonArray{ref},
                "nested MCP identity");
        };
        verifyTip();
        mark("重开并构建，核对顶层单体质心 (0, 20, 66) mm 与 MCP 引用");
        reload("nested-cut");
        verifyTip();
        qInfo("E03D PASS three levels five solids, selected one with volume "
              "14400 centre 0 20 66, reopen MCP");
        mcpCheck();
        qInfo("part_ui_r18_assembly PASS");
        return;
      }
      if (batchB == 84) {
        mark("02 · 创建装配实例，切换到轴测视图");
        beginInstance();
        button("instanceOk");
        button("stageTool_iso");
        button("stageTool_rotate");
        auto camera = viewer_->assembly_renderer_->GetActiveCamera();
        auto marker = viewer_->axes_marker_->GetRenderer()->GetActiveCamera();
        auto direction = [](vtkCamera *cam) {
          auto d = cam->GetDirectionOfProjection();
          return QVector3D(d[0],d[1],d[2]);
        };
        auto up = [](vtkCamera *cam) {
          auto d = cam->GetViewUp();
          return QVector3D(d[0],d[1],d[2]).normalized();
        };
        auto synced = [&] {
          return (direction(camera)-direction(marker)).length()<.001 &&
                 (up(camera)-up(marker)).length()<.001;
        };
        const auto pose = data(0);
        const auto first = key(item(0));
        QPoint center = surface->rect().center();
        mark("02 · 左键拖动改变视角，核对左下角全局坐标轴");
        auto initial = direction(camera);
        drag(center - QPoint(65, 38), center + QPoint(60, 40));
        wait(1350);
        check((direction(camera)-initial).length()>.04 && synced() && data(0)==pose,
              "orbit axes sync");
        mark("02 · 按住 Alt 横向拖动，在屏幕平面内旋转");
        initial = direction(camera);
        auto vertical = up(camera);
        for (int i=0; i<=9; i++) {
          mouse(surface, center+QPoint(20*i-90, -65),
                !i ? QEvent::MouseButtonPress : i==9 ? QEvent::MouseButtonRelease : QEvent::MouseMove,
                !i || i==9 ? Qt::LeftButton : Qt::NoButton,
                i==9 ? Qt::NoButton : Qt::LeftButton, Qt::AltModifier);
          wait(135);
        }
        check((direction(camera)-initial).length()<.001 && (up(camera)-vertical).length()>.05 &&
              synced() && data(0)==pose, "roll axes sync");
        wait(2000);
        qInfo("C1230 PASS 02 orbit roll marker pose unchanged");
        mark("03 · 选择实例并开始平移，先拖动视口再捕捉顶点");
        button("stageTool_iso");
        button("instanceTranslate");
        pick(20,0,48);
        button("instanceDone");
        initial = direction(camera);
        drag(QPoint(65,95),QPoint(108,136));
        auto anchor = [&] {return viewer_->property("assemblyAnchor");};
        check((direction(camera)-initial).length()>.02 && !anchor().isValid(), "drag captured point");
        button("stageTool_iso");
        pick(40,15,48);
        check(anchor().isValid() && (anchor().toPointF()-assemblyPoint(40,15,48)).manhattanLength()<2,
              "vertex marker " + hint());
        wait(1500);
        mark("03 · 保留起点转动视角，确认高亮标记跟随同一顶点");
        auto old = anchor().toPointF();
        drag(QPoint(85,100),QPoint(185,153));
        check(anchor().isValid() && (anchor().toPointF()-old).manhattanLength()>4 &&
              (anchor().toPointF()-assemblyPoint(40,15,48)).manhattanLength()<2 &&
              synced() && data(0)==pose, "marker reprojection");
        wait(1500);
        mark("03 · 输入终点，确认沿全局 X 轴平移 20 毫米");
        input("60,15,48");
        check(data(0)==pose, "premature move");
        button("assemblyAccept");
        wait(1350);
        check(!anchor().isValid() && std::abs(data(0)["translate_x"].toDouble()-20)<.001,
              "move or marker cleanup " + hint());
        qInfo("C1230 PASS 03 drag before and after vertex pick, reprojection, X +20");
        auto confirmDelete = [&](QWidget *target, bool yes) {
          bool seen = false;
          QTimer timer;
          timer.setSingleShot(true);
          connect(&timer, &QTimer::timeout, this, [&] {
            if (auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
              seen = box->text().contains(item(0)->text(0));
              box->button(yes ? QMessageBox::Yes : QMessageBox::No)->click();
            }
          });
          timer.start(record ? 1250 : 130);
          if (!target) button("instanceDelete");
          else {
            QKeyEvent key(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
            QApplication::sendEvent(target,&key);
          }
          wait(800);
          check(seen && count()==(yes?0:1) && displayCount()==count() &&
                find_root_item("Parts")->childCount()==1, "delete confirmation " + hint());
        };
        mark("04 · 视口选中实例，点删除实例，取消后保留");
        button("stageTool_iso");
        pick(40,0,48);
        check(selected()==1,"select for delete");
        confirmDelete(nullptr,false);
        mark("04 · 在视口按 Delete 确认删除，撤销恢复");
        confirmDelete(surface,true);
        undo();
        check(count()==1 && first==key(item(0)), "restore identity");
        mark("04 · 在模型树选择实例，按 Delete 删除，再撤销和重做");
        QTreeWidgetItem *r = nullptr;
        for (QTreeWidgetItemIterator it(part_tree_); *it; ++it)
          if ((*it)->data(0, Qt::UserRole).toString()==first) r=*it;
        check(r,"missing tree instance");
        part_tree_->scrollToItem(r);
        wait(520);
        click(part_tree_->viewport(),part_tree_->visualItemRect(r).center());
        wait(850);
        confirmDelete(part_tree_,true);
        undo();
        redo();
        check(!count(), "redo deletion");
        undo();
        check(count()==1 && first==key(item(0)) &&
              rpcFields("Assembly",first)["translate_x"].toDouble()==20,
              "MCP restored pose");
        qInfo("C1230 PASS 04 toolbar cancel, viewport and tree Delete, undo/redo MCP identity");
        mcpCheck();
        qInfo("part_ui_1230_instances PASS");
        return;
      }
      if (batchB == 80) {
        mark("装配 · 创建实例，核对视图操作不会移动零件");
        beginInstance();
        button("instanceOk");
        check(count() == 1 && displayCount(), "no instance");
        const auto originalPose = data(0);
        auto camera = viewer_->assembly_renderer_->GetActiveCamera();
        auto direction = [&] {
          auto d = camera->GetDirectionOfProjection();
          return QVector3D(d[0], d[1], d[2]);
        };
        auto initial = direction();
        mark("05 · 选择旋转，左键拖动改变视角，实例保持原位");
        button("stageTool_rotate");
        auto center = surface->rect().center();
        drag(center - QPoint(60, 30), center + QPoint(75, 45));
        check((direction() - initial).length() > .05 && selected() == 0 &&
              data(0) == originalPose, "rotation intercepted");
        mark("05 · 切换拾取后框选，再切回旋转");
        button("stageTool_pick");
        drag(surface->rect().bottomRight() - QPoint(8,8), QPoint(8,8));
        check(selected() == 1, "explicit box selection");
        button("stageTool_rotate");
        check(!viewer_->assembly_picking_, "still picking");
        click(surface, QPoint(15,15));
        mark("06 · 平移实例，输入起点和终点，在下方确认位移");
        button("instanceTranslate");
        click(surface, center);
        button("instanceDone");
        input("0,0,0");
        input("0,0,0");
        check(hint().contains("相同") && data(0) == originalPose, "invalid point");
        input("20,0,0");
        check(data(0) == originalPose, "early write");
        QKeyEvent confirm(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(formChild("assemblyAccept"), &confirm);
        wait(810);
        check(data(0)["translate_x"].toDouble() == 20, "translation " + hint());
        mark("06 · 绕全局 Z 轴旋转九十度，核对方向与坐标");
        button("instanceRotate");
        click(surface, surface->rect().center());
        button("instanceDone");
        input("0,0,0");
        input("0,0,1");
        qobject_cast<QLineEdit *>(formChild("assemblyInput"))->setText("90");
        wait(560);
        button("assemblySubmit");
        button("assemblyAccept");
        check(std::abs(data(0)["rotate_z"].toDouble()-90)<1e-6 &&
              std::abs(data(0)["translate_y"].toDouble()-20)<1e-6, "rotation " + hint());
        const auto finalPose = data(0);
        mark("06 · 双击实例单独查看全局位置，取消后位置保持");
        openRow(key(item(0)));
        wait(1100);
        check(qobject_cast<QDoubleSpinBox *>(formChild("rotate_z"))->value()==90, "global pose");
        button("instanceCancel");
        mark("07 · 前视、右视、顶视和轴测依次切换，最后适配窗口");
        int axis = 0;
        for (QString id : {"front", "right", "top", "iso", "fit"}) {
          button("stageTool_" + id);
          wait(950);
          QVector3D expected(-1,-1,-1);
          if (axis < 3) {
            expected = QVector3D();
            expected[axis] = -1;
          }
          check((direction() - expected.normalized()).length()<.001 &&
                data(0) == finalPose, "preset " + id);
          ++axis;
        }
        mcpCheck();
        qInfo("part_ui_client_assembly PASS 05 06 07 rotation selection transform presets MCP");
        return;
      }
      if (batchB == 14) {
        mark("创建独立实例，设置实例网格尺寸并应用，窗口继续保留");
        beginInstance();
        button("instanceIndependent");
        numeric("instanceSeed", 4);
        button("instanceApply");
        check(count() == 1 && data(0)["independent"].toBool() &&
                  data(0)["mesh_size"].toDouble() == 4,
              "independent " + feedback());
        mark("原位放置核对重合提示，指定初始旋转和平移，再自动偏移");
        selectPart();
        check(feedback().contains("重合"), "overlap " + feedback());
        group();
        numeric("rotate_z", 90);
        numeric("translate_y", 5);
        numeric("instanceSeed", 8);
        button("instanceOffset");
        wait(850);
        button("instanceOk");
        check(count() == 2 &&
                  std::abs(data(1)["translate_x"].toDouble() - 58) < .001 &&
                  data(1)["rotate_z"].toDouble() == 90,
              "initial offset " + hint());
        auto second = data(1);
        auto first = key(item(0));
        mark("平移，选择实例后按中键，输入两点，回退修改终点再确认");
        button("instanceTranslate");
        pick(20, -15, 22);
        doneTool();
        input("0, 0, 0");
        input("0, 0, 15");
        check(data(0)["translate_z"].toDouble() == 0, "preview wrote");
        button("assemblyPrevious");
        input("0, 0, 10");
        button("assemblyAccept");
        check(data(0)["translate_z"].toDouble() == 10, "translation " + hint());
        mark("选取可见直边作为平移方向，反向输入距离，预览后取消");
        button("instanceTranslate");
        pick(20, -15, 25);
        doneTool();
        pick(20, -15, 58);
        button("assemblyFlip");
        input("8");
        check(formChild("assemblyAccept")->isVisible(),
              "edge preview " + hint());
        button("assemblyCancel");
        check(data(0)["translate_z"].toDouble() == 10 &&
                  data(0)["translate_x"].toDouble() == 0,
              "edge cancel");
        mark("旋转，输入轴上两点和角度，核对预览、确认与撤销");
        button("instanceRotate");
        pick(20, -15, 25);
        doneTool();
        input("0,0,0");
        input("0,0,1");
        input("90");
        button("assemblyAccept");
        check(std::abs(data(0)["rotate_z"].toDouble() - 90) < .001,
              "rotation " + hint());
        undo();
        check(data(0)["rotate_z"].toDouble() == 0, "undo rotation");
        mark("双击编辑，设置颜色与正缩放，锁定后检查拖动及模型层保护");
        openRow(first);
        wait();
        combo("instanceColor")->setCurrentIndex(1);
        numeric("scale_x", 1.15);
        button("instanceLock");
        check(!formChild("scale_x")->isEnabled() &&
                  !formChild("rotate_z")->isEnabled(),
              "locked fields");
        button("instanceOk");
        auto locked = data(0);
        check(locked["locked"].toBool(), "lock state");
        ModelEdit forbidden;
        forbidden.kind = "Assembly";
        forbidden.action = ModelEdit::Patch;
        forbidden.id = core::ObjectId(first);
        forbidden.params = {{"translate_x", 77}};
        auto blocked = apply_model_edits({forbidden}, ModelSession::Draft);
        check(!blocked.ok && blocked.code == "INSTANCE_LOCKED" &&
                  data(0) == locked,
              "lock bypass");
        button("instanceTranslate");
        pick(23, -15, 29);
        doneTool();
        check(hint().contains("锁定"), "locked picking " + hint());
        button("assemblyCancel");
        openRow(first);
        wait();
        button("instanceLock");
        button("instanceOk");
        mark("拖动 X 轴端点平移，拖动 Z 轴圆环旋转，分别撤销");
        auto handle = [&](bool ring) {
          auto center = assemblyPoint(23, 0, 34);
          auto dir =
              (ring ? assemblyPoint(23, 0, 54) : assemblyPoint(43, 0, 34)) -
              center;
          double len = std::hypot(dir.x(), dir.y());
          auto start = center + dir * ((ring ? 92. : 64.) / len);
          drag(start, start + (ring ? QPoint(55, 18) : dir * (-.6)));
        };
        handle(false);
        check(std::abs(data(0)["translate_x"].toDouble()) > 5,
              "drag move " + hint());
        undo();
        pick(20, -15, 30);
        handle(true);
        check(std::abs(data(0)["rotate_z"].toDouble()) > 5,
              "drag turn " + hint());
        undo();
        check(data(1) == second && key(item(0)) == first, "unselected changed");
        mark("点和法向定义斜镜面，拒绝零法向，再使用 X+Y=-100");
        button("instanceMirror");
        pick(20, -15, 29);
        doneTool();
        combo("mirrorPlane")->setCurrentIndex(3);
        numeric("mirrorNormal_x", 0);
        check(hint().contains("不能为零") && count() == 2,
              "zero mirror normal " + hint());
        numeric("mirrorPoint_x", -100);
        numeric("mirrorNormal_y", 1);
        numeric("mirrorNormal_x", 1);
        button("instanceOk");
        check(count() == 3 && data(2)["mirror_x"].toBool(),
              "inclined copy " + hint());
        button("instanceBuild");
        gmsh::vectorpair copies;
        gmsh::model::getEntities(copies, 3);
        bool matchedPlane = false;
        for (auto [dim, tag] : copies) {
          double x, y, z;
          gmsh::model::occ::getCenterOfMass(dim, tag, x, y, z);
          matchedPlane |= std::abs(x + 100) < .001 &&
                          std::abs(y + 123) < .001 && std::abs(z - 34) < .001;
        }
        check(matchedPlane, "inclined centroid " + hint());
        mark("核对镜像质心 (-100,-123,34)，撤销后恢复两个实例");
        undo();
        check(count() == 2, "inclined undo");
        qInfo("E03 PASS plane zero rejection reflected centroid undo");
        mark("镜像到 YZ 平面，保留原实例，取消预览后再确认");
        for (int i = 0; i < 2; ++i) {
          button("instanceMirror");
          pick(20, -15, 29);
          doneTool();
          numeric("mirrorOffset", -5);
          wait(760);
          check(displayCount() == 3 && count() == 2, "mirror preview");
          button(i ? "instanceOk" : "instanceCancel");
          check(count() == 2 + i, "mirror cancel or commit");
        }
        check(data(2)["mirror_x"].toBool() && data(2)["scale_x"].toDouble() > 0,
              "mirror parity");
        mark("撤销、重做镜像副本，核对原件及副本标识");
        const auto mirror = key(item(2));
        undo();
        check(count() == 2, "mirror undo");
        redo();
        check(count() == 3 && key(item(2)) == mirror &&
                  data(2)["mirror_source_id"] == first,
              "mirror redo");
        mark("构建装配，核对镜像实体位置、实例网格尺寸和原件标识");
        button("instanceBuild");
        wait(750);
        check(hint().contains("构建完成"), "build " + hint());
        gmsh::vectorpair volumes;
        gmsh::model::getEntities(volumes, 3);
        check(volumes.size() == 3, "volume count");
        bool mirrored = false;
        QSet<int> sizes;
        for (auto volume : volumes) {
          double x, y, z;
          gmsh::model::occ::getCenterOfMass(3, volume.second, x, y, z);
          mirrored |= std::abs(x + 33) < .001;
          gmsh::vectorpair vertices;
          gmsh::model::getBoundary({volume}, vertices, false, false, true);
          std::vector<double> values;
          gmsh::model::mesh::getSizes(vertices, values);
          for (double v : values)
            sizes.insert(qRound(v));
        }
        check(mirrored && sizes.contains(4) && sizes.contains(8),
              "backend mirror or seed");
        mark("保存重开，核对三个实例的位置、颜色、网格尺寸及镜像");
        reload("placement");
        check(count() == 3 && displayCount() == 3 && key(item(0)) == first &&
                  data(2)["mirror_x"].toBool() &&
                  data(0)["color"].toInt() == 1 &&
                  data(1)["mesh_size"].toDouble() == 8,
              "reopen");
        mcpCheck();
        mcpWrite(id, 48, 1);
        module_tabs_->setCurrentIndex(5);
        wait(750);
        mark("为原实例创建集合，源部件从 48 改为 64 mm，复核独立实例与镜像");
        button("instanceSet");
        pick(20, -15, 30);
        doneTool();
        qobject_cast<QLineEdit *>(formChild("instanceSetName"))
            ->setText("OriginalOnly");
        button("instanceOk");
        updatePart();
        check(std::abs(viewer_->property("assemblyMaxZ").toDouble() - 74) < .01,
              "independent update " + hint());
        reload("source-update");
        button("instanceBuild");
        gmsh::model::getEntities(volumes, 3);
        check(volumes.size() == 3 && data(1)["mesh_size"].toDouble() == 8 &&
                  key(item(2)) == mirror,
              "updated build " + hint());
        gmsh::vectorpair groups;
        gmsh::model::getPhysicalGroups(groups, 3);
        bool member = false;
        for (auto [dim, tag] : groups) {
          std::string label;
          gmsh::model::getPhysicalName(dim, tag, label);
          if (label != "OriginalOnly")
            continue;
          std::vector<int> refs;
          gmsh::model::getEntitiesForPhysicalGroup(dim, tag, refs);
          check(refs.size() == 1, "mirror inherited source set");
          double x, y, z;
          gmsh::model::occ::getCenterOfMass(dim, refs.front(), x, y, z);
          member = std::abs(x - 23) < .01 && std::abs(z - 42) < .01;
        }
        check(member &&
                  rpcFields("Assembly", mirror)["mirror_source_id"] == first,
              "source set and mirror MCP");
        qInfo("R20 PASS independent update mirror redo ID OriginalOnly group "
              "MCP");
        auto planar = [&](QString kind) {
          module_tabs_->setCurrentIndex(1);
          wait();
          QTimer::singleShot(record ? 700 : 120, this, [&] {
            auto dlg =
                qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dlg)
              return;
            dlg->findChild<QRadioButton *>("part" + kind)->click();
            dlg->findChild<QRadioButton *>("partPlanar")->click();
            wait(720);
            auto ok = dlg->findChild<QDialogButtonBox *>()->button(
                QDialogButtonBox::Ok);
            click(ok, ok->rect().center());
          });
          openRow(key(find_root_item("Parts")));
          wait(700);
          if (kind == "Shell") {
            tool("rect");
            coord(0, 0);
            coord(50, 25);
          } else {
            tool("line");
            coord(0, -25);
            coord(0, 25);
            doneTool();
            doneTool();
          }
          button("sketchDone");
          wait(850);
          module_tabs_->setCurrentIndex(5);
          wait(550);
          int base = count();
          button("instanceCreate");
          auto list = qobject_cast<QListWidget *>(formChild("instanceParts"));
          auto last = list->item(list->count() - 1);
          auto choose = [&] {
            click(list->viewport(), list->visualItemRect(last).center());
            wait(600);
          };
          choose();
          group();
          numeric("translate_x", 200. * base);
          button("instanceApply");
          check(count() == base + 1, "first " + kind + feedback());
          choose();
          check(feedback().contains("重合"), "coincident " + kind + feedback());
          button("instanceOffset");
          wait(800);
          button("instanceOk");
          check(count() == base + 2 &&
                    std::abs(data(base + 1)["translate_x"].toDouble() -
                             200. * base - (kind == "Shell" ? 55. : 5.)) < .01,
                "offset " + kind + hint());
        };
        mark("创建平面壳，先验证重合提示，再自动错开 55 mm");
        planar("Shell");
        mark("创建竖直线部件，沿零宽度方向自动留出 5 mm 间隙");
        planar("Wire");
        reload("non-solid");
        check(displayCount() == 7 && count() == 7,
              "non-solid reopen " + hint());
        button("instanceBuild");
        check(hint().contains("构建完成"), "mixed build " + hint());
        mcpCheck();
        qInfo("R20 PASS shell and vertical wire offset build reload");
        qInfo("part_ui_r08_placement PASS independent offset handles lock undo "
              "mirror physical mesh sizes reload MCP");
        return;
      }
      mark("在首个部件上建立 Z 基准轴，再创建第二个部件");
      auto datumMenu = findChild<QAction *>("createDatum");
      check(datumMenu, "datum menu");
      datumMenu->trigger();
      wait(480);
      combo("datumKind")->setCurrentIndex(1);
      combo("datumPrincipal")->setCurrentIndex(2);
      wait(850);
      button("datumCreate");
      start();
      tool("rect");
      coord(0, -8);
      coord(20, 8);
      dialog("extrudeDialog", 10, 32, [&] { button("sketchDone"); });
      mark("创建实例，按住 Shift 选择两个部件，指定初始平移并自动错位");
      beginInstance();
      auto list = qobject_cast<QListWidget *>(formChild("instanceParts"));
      check(list->count() == 2, "part count");
      list->setFocus();
      QKeyEvent extend(QEvent::KeyPress, Qt::Key_Down, Qt::ShiftModifier);
      QApplication::sendEvent(list, &extend);
      check(list->selectedItems().size() == 2, "shift range " + feedback());
      wait(640);
      group();
      numeric("translate_x", 40);
      button("instanceOffset");
      wait(680);
      button("instanceOk");
      check(count() == 2 && data(0)["translate_x"].toDouble() == 40 &&
                std::abs(data(1)["translate_x"].toDouble() - 82) < .001,
            "batch placement " + hint());
      mark("将小部件放入通孔，开启自动错位，核对实体无交叠时保留原位");
      button("instanceCreate");
      list = qobject_cast<QListWidget *>(formChild("instanceParts"));
      click(list->viewport(), list->visualItemRect(list->item(1)).center());
      wait(430);
      group();
      numeric("translate_x", 50);
      button("instanceOffset");
      check(feedback().contains("50 mm") && count() == 2,
            "hole placement " + feedback());
      button("instanceCancel");
      mark("用部件名、实例名及颜色筛选，检查树与视口选中同步");
      auto original = key(item(0));
      openRow(original);
      wait(520);
      combo("instanceColor")->setCurrentIndex(2);
      button("instanceOk");
      auto filter = qobject_cast<QLineEdit *>(formChild("assemblyFilter"));
      filter->setText(data(1)["part"].toString());
      wait(730);
      check(displayCount() == 1, "part filter");
      filter->setText(item(0)->text(0));
      wait(710);
      check(displayCount() == 1, "name filter");
      filter->clear();
      combo("assemblyColor")->setCurrentIndex(3);
      wait(680);
      check(displayCount() == 1, "color filter");
      pick(60, -15, 22);
      check(key(model_tree_->currentItem()) == original && selected() == 1,
            "pick tree");
      combo("assemblyColor")->setCurrentIndex(0);
      wait(480);
      auto box = [&] {
        drag(QPoint(3, 3), QPoint(surface->width() - 4, surface->height() - 4));
        check(selected() == 2 && part_tree_->selectedItems().size() == 2,
              "box select " + hint() + " tree " +
                  QString::number(part_tree_->selectedItems().size()));
        doneTool();
      };
      mark("框选双种子，沿直边及基准轴设置线性阵列，反向预览后取消");
      button("instanceLinear");
      box();
      button("patternPreview");
      check(displayCount() == 2, "preview off");
      button("pickLine1");
      pick(54, 15, 0);
      check(hint().contains("未遮挡"), "hidden edge " + hint());
      pick(60, -15, 48);
      auto line = combo("direction1");
      check(line->currentText() == "直边" &&
                std::abs(line->currentData().value<QVector3D>().x()) > .999,
            "selected edge");
      auto axis = combo("direction2");
      check(axis->count() > 3, "datum missing");
      axis->setCurrentIndex(3);
      numeric("spacing1", 100);
      numeric("spacing2", 65);
      spin("count2", 3);
      button("reverse2");
      button("patternPreview");
      check(displayCount() == 12 && count() == 2,
            "two seeds preview " + feedback());
      wait(900);
      button("instanceCancel");
      check(count() == 2 && displayCount() == 2, "cancel");
      mark("双种子 10 × 10 预览 200 个实例，再修改为 2 × 2 并提交");
      button("instanceLinear");
      box();
      numeric("spacing1", 100);
      numeric("spacing2", 75);
      spin("count1", 10);
      spin("count2", 10);
      wait(980);
      check(displayCount() == 200 && count() == 2, "200 preview");
      mark("双种子预览 1000 件，越界时清除草稿，再缩减到 2 × 2");
      QElapsedTimer elapsed;
      elapsed.start();
      auto n = qobject_cast<QSpinBox *>(formChild("count1"));
      n->setValue(50);
      qInfo() << "R20 1000 preview ms" << elapsed.elapsed();
      check(displayCount() == 1000 && count() == 2, "1000 preview");
      wait(1150);
      spin("count1", 51);
      check(displayCount() == 2 && count() == 2 && feedback().contains("1000"),
            "limit");
      wait(750);
      spin("count1", 2);
      spin("count2", 2);
      button("reverse2");
      button("instanceOk");
      check(count() == 8 && data(2)["translate_x"].toDouble() == 140 &&
                data(4)["translate_y"].toDouble() == -75,
            "matrix");
      mark("单独移动一个阵列成员，检查其余七项和所有对象标识");
      QList<QVariantMap> before;
      QSet<QString> identities;
      for (int i = 0; i < count(); i++) {
        before << data(i);
        identities << key(item(i));
      }
      check(identities.size() == 8, "unique ids");
      openRow(key(item(7)));
      wait();
      numeric("translate_z", 12);
      button("instanceOk");
      for (int i = 0; i < 7; ++i)
        check(data(i) == before[i], "matrix sibling");
      check(data(7)["translate_z"].toDouble() == 12, "member edit");
      undo();
      undo();
      check(count() == 2, "matrix undo " + hint());
      mark("连续重做阵列及单成员移动，逐个比对八个对象标识");
      redo();
      redo();
      check(count() == 8 && data(7)["translate_z"].toDouble() == 12,
            "linear redo");
      for (int i = 0; i < 8; i++)
        check(identities.contains(key(item(i))), "identity changed");
      undo();
      undo();
      mark("密集线性阵列，沿视线切换重叠候选，确认后取消");
      button("instanceLinear");
      box();
      numeric("spacing1", 4);
      spin("count1", 4);
      button("instanceOk");
      check(count() == 8 && !action_redo_->isEnabled(), "redo branch");
      button("instanceRadial");
      pick(60, -15, 22);
      check(hint().contains("候选"), "dense candidate " + hint());
      auto oldHint = hint();
      button("candidateNext");
      check(oldHint != hint(), "cycle");
      doneTool();
      check(selected() == 1, "confirm candidate");
      doneTool();
      button("instanceCancel");
      undo();
      check(count() == 2, "undo dense");
      qInfo("R20 PASS 1000 preview overflow member redo IDs dense candidate "
            "cancel");
      mark("圆周阵列，拾取可见直边作为旋转轴，检查轴上点后取消");
      button("instanceRadial");
      box();
      button("radialPreview");
      button("pickAxis");
      pick(80, -15, 24);
      check(combo("radialAxis")->currentText() == "直边" &&
                std::abs(
                    combo("radialAxis")->currentData().value<QVector3D>().z()) >
                    .999,
            "radial pick");
      check(std::abs(
                qobject_cast<QDoubleSpinBox *>(formChild("center_x"))->value() -
                80) < .01,
            "picked center");
      button("radialPreview");
      wait(650);
      button("instanceCancel");
      mark("双种子整圆四等分，改为 180° 反向三等位，检查端点和中间角度");
      button("instanceRadial");
      box();
      check(displayCount() == 8, "full circle");
      wait(850);
      spin("radialCount", 3);
      numeric("radialAngle", 180);
      button("radialReverse");
      wait(680);
      check(count() == 2 && displayCount() == 6, "radial preview");
      button("instanceOk");
      check(count() == 6 &&
                std::abs(data(2)["translate_y"].toDouble() + 40) < 1e-5 &&
                std::abs(data(4)["translate_x"].toDouble() + 40) < 1e-5,
            "partial");
      mark("编辑一个圆周成员，撤销再重做，核对种子和相邻成员");
      auto radial = key(item(5));
      const auto adjacent = data(4);
      openRow(radial);
      wait();
      numeric("translate_z", 5);
      button("instanceOk");
      undo();
      check(data(5)["translate_z"].toDouble() == 0, "radial undo");
      redo();
      check(data(4) == adjacent && key(item(5)) == radial &&
                data(5)["translate_z"].toDouble() == 5 &&
                rpcFields("Assembly", radial)["pattern_source_id"] ==
                    key(item(1)),
            "radial MCP edit");
      mark("保存重开，复核六个实例、反转角度与源部件引用");
      reload("patterns");
      check(count() == 6 && displayCount() == 6 && key(item(0)) == original &&
                std::abs(data(5)["translate_x"].toDouble() + 82) < 1e-5,
            "radial reload");
      mcpCheck();
      mark("同库新建模型，在装配中引用上个模型的六个实例");
      button("caeModels");
      button("createModel");
      qobject_cast<QLineEdit *>(formChild("modelName"))->setText("Upper");
      button("caeOK");
      wait(800);
      button("caeClose");
      module_tabs_->setCurrentIndex(5);
      wait();
      button("instanceCreate");
      button("fromModels");
      selectPart();
      wait(630);
      button("instanceOk");
      check(count() == 1 && data(0)["type"] == "ModelInstance" &&
                displayCount() == 1,
            "model instance " + hint());
      button("instanceBuild");
      wait(850);
      gmsh::vectorpair entities;
      gmsh::model::getEntities(entities, 3);
      check(entities.size() == 6 && hint().contains("构建完成"),
            "model geometry " + hint());
      reload("upper");
      check(count() == 1 && displayCount() == 1 &&
                data(0)["type"] == "ModelInstance",
            "model instance reload");
      mcpCheck();
      mark("将 Upper 子装配整体上移 11 mm，在第三层模型引用它");
      openRow(key(item(0)));
      wait();
      numeric("translate_z", 11);
      button("instanceOk");
      const auto baseName = data(0)["model"].toString();
      button("caeModels");
      button("createModel");
      qobject_cast<QLineEdit *>(formChild("modelName"))->setText("Top");
      button("caeOK");
      wait(750);
      button("caeClose");
      auto chooseModel = [&](QString name) {
        module_tabs_->setCurrentIndex(5);
        wait();
        button("instanceCreate");
        button("fromModels");
        auto list = qobject_cast<QListWidget *>(formChild("instanceParts"));
        auto matches = list->findItems(name, Qt::MatchExactly);
        check(matches.size() == 1, "referenced model " + name);
        click(list->viewport(), list->visualItemRect(matches.first()).center());
        wait(720);
      };
      chooseModel("Upper");
      group();
      numeric("translate_z", 13);
      numeric("rotate_z", 90);
      button("instanceOk");
      mark("创建顶层局部集，展开两层子装配，只选择第一个叶实例");
      button("instanceSet");
      pick(0, 60, 72);
      doneTool();
      button("instanceLocal");
      auto regionList =
          qobject_cast<QListWidget *>(formChild("instanceRegions"));
      check(regionList && regionList->count() == 6, "nested regions " + hint());
      click(regionList->viewport(),
            regionList->visualItemRect(regionList->item(0)).center());
      qobject_cast<QLineEdit *>(formChild("instanceSetName"))
          ->setText("NestedFirst");
      wait(1100);
      button("instanceOk");
      auto nested = [&](double depth) {
        check(displayCount() == 1 && count() == 1 &&
                  std::abs(viewer_->property("assemblyMaxZ").toDouble() -
                           (depth + 24)) < .01,
              "nested preview " + hint());
        button("instanceBuild");
        gmsh::model::getEntities(entities, 3);
        check(entities.size() == 6, "nested build " + hint());
        bool found = false;
        for (auto [dim, tag] : entities) {
          double x, y, z;
          gmsh::model::occ::getCenterOfMass(dim, tag, x, y, z);
          found |= std::abs(x) < .01 && std::abs(y - 60) < .01 &&
                   std::abs(z - (depth / 2 + 24)) < .01;
        }
        check(found, "nested center");
        gmsh::vectorpair local;
        gmsh::model::getPhysicalGroups(local, 3);
        bool single = false;
        for (auto [d, t] : local) {
          std::string name;
          gmsh::model::getPhysicalName(d, t, name);
          if (name != "NestedFirst")
            continue;
          std::vector<int> tags;
          gmsh::model::getEntitiesForPhysicalGroup(d, t, tags);
          single = tags.size() == 1;
        }
        check(single, "nested local selection " + hint());
      };
      mark("顶层绕 Z 旋转 90° 并上移 13 mm，重开后核对六体质心");
      reload("nested");
      nested(48);
      mark("回到源模型，阻止反向循环引用，确认原阵列保持六件");
      switchTo(baseName);
      chooseModel("Top");
      check(feedback().contains("循环") && count() == 6, "cycle " + feedback());
      button("instanceCancel");
      mark("源部件加长至 64 mm，回到顶层检查从属实例与两层定位");
      updatePart();
      check(key(item(5)) == radial && data(5)["translate_z"].toDouble() == 5,
            "member after regeneration");
      switchTo("Top");
      module_tabs_->setCurrentIndex(5);
      wait(750);
      nested(64);
      reload("regenerated");
      nested(64);
      check(rpcFields("Assembly", key(item(0)))["model"] == "Upper",
            "nested MCP");
      mcpCheck();
      qInfo("E03 PASS nested local single group source edit save reload");
      qInfo("R20 PASS radial member redo MCP three models cycle rejection "
            "source update 6 solids");
      qInfo("part_ui_r08_patterns PASS batch filters box datum edge linear "
            "radial independent edits model instance reload MCP");
      return;
    }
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
      if (batchB == 11) {
        mark("在截面中心画半径 10 mm 的圆，拉伸带孔试件");
        tool("circle");
        coord(0, 0);
        coord(10, 0);
      }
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
    auto surfacePoint = [&](double x, double y, double z) {
      auto r = viewer_->renderer_;
      r->SetWorldPoint(x, y, z, 1);
      r->WorldToDisplay();
      auto q = r->GetDisplayPoint();
      auto size = viewer_->render_window_->GetSize();
      auto point =
          QPoint(qRound(q[0] * surface->width() / size[0]),
                 qRound((size[1] - 1 - q[1]) * surface->height() / size[1]));
      return point;
    };
    auto pick = [&](double x, double y, double z) {
      auto point = surfacePoint(x, y, z);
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
    if (batchB == 10 || batchB == 11 || batchB == 12 || batchB == 32) {
      auto feature = [&](int i) {
        return find_root_item("Features")->child(i);
      };
      auto id = key(feature(0));
      auto choose = [&](int type, int row) {
        button("cellPartition");
        if (type != 2) {
          auto b = qobject_cast<QRadioButton *>(
              formChild("partitionType" + QString::number(type)));
          click(b, QPoint(8, b->height() / 2));
          wait();
          check(b->isChecked(), "partition type");
        }
        auto list = qobject_cast<QListWidget *>(formChild("partitionMethods"));
        check(list && list->item(row), "partition methods");
        click(list->viewport(), list->visualItemRect(list->item(row)).center());
        wait(650);
      };
      auto visible = [&](QString name) {
        return findChild<QPushButton *>(name)->isVisible();
      };
      auto commit = [&](int n, int cells) {
        check(visible("createPartition"), "preview " + hint());
        wait(620);
        button("createPartition");
        qInfo().noquote() << "R06 result" << hint() << groups() << volume();
        check(feature(n) && !feature(n + 1) && groups().size() == cells &&
                  std::abs(volume() -
                           (integrated ? 400000 : 360000 - 6000 * M_PI)) <
                      .01 &&
                  !module_work_window_->isVisible(),
              "partition " + hint());
        wait(850);
      };
      auto selectAll = [&] {
        auto a = QPoint(6, 6), b = surface->rect().bottomRight() - QPoint(6, 6);
        mouse(surface, a, QEvent::MouseButtonPress, Qt::LeftButton,
              Qt::LeftButton);
        for (int i = 1; i <= 8; ++i) {
          mouse(surface, a + (b - a) * i / 8, QEvent::MouseMove, Qt::NoButton,
                Qt::LeftButton);
          wait(70);
        }
        wait(430);
        mouse(surface, b, QEvent::MouseButtonRelease, Qt::LeftButton,
              Qt::NoButton);
        wait(580);
      };
      auto finishSelection = [&] {
        click(surface, surface->rect().center(), Qt::MiddleButton);
        wait(600);
      };
      auto reload = [&](QString name) {
        QString path = dir + "/" + name + ".gmp.yaml";
        check(save_project(path) && load_project(path), "partition save");
        model_tree_->setCurrentItem(part());
        part_tree_->expandAll();
        wait(1000);
      };
      auto featureCommand = [&](int index, QString action) {
        auto f = feature(index);
        model_tree_->setCurrentItem(f);
        wait();
        QMenu menu(this);
        feature_menu_(&menu, f);
        auto item = menu.findChild<QAction *>("feature_" + action);
        check(item && item->isEnabled(), "feature action " + action);
        menu.move(part_tree_->viewport()->mapToGlobal(QPoint(120, 70)));
        menu.show();
        menu.setActiveAction(item);
        wait(650);
        QTimer timer;
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, this, [&] {
          if (auto box = qobject_cast<QMessageBox *>(
                  QApplication::activeModalWidget()))
            box->button(QMessageBox::Yes)->click();
        });
        if (action == "suppress" || action == "delete")
          timer.start(record ? 900 : 180);
        click(&menu, menu.actionGeometry(item).center());
        wait(900);
        qInfo().noquote() << "R06" << action << hint()
                          << findChild<QLabel *>("rebuildNotice")->text();
      };
      if (integrated) {
        // Inspect the reloaded mesh, independently of the OCC volume and
        // of Gmsh's live entity table. Compare full triangles by node ID.
        auto verify = [&] {
          auto grid = viewer_->mesh_grid_;
          check(grid && grid->GetNumberOfCells() > 0 && groups().size() == 3,
                "mesh missing " + hint());
          auto ids = grid->GetCellData()->GetArray("phys_id");
          check(ids, "physical groups");
          std::map<int, double> volumes;
          using Triangle = std::array<vtkIdType, 3>;
          std::map<int, std::map<Triangle, std::set<int>>> seams;
          vtkNew<vtkIdList> nodes;
          for (vtkIdType cell = 0; cell < grid->GetNumberOfCells(); ++cell) {
            if (grid->GetCellType(cell) != VTK_TETRA)
              continue;
            grid->GetCellPoints(cell, nodes);
            double p[4][3];
            for (int j = 0; j < 4; ++j)
              grid->GetPoint(nodes->GetId(j), p[j]);
            int tag = int(ids->GetTuple1(cell));
            volumes[tag] +=
                std::abs(vtkTetra::ComputeVolume(p[0], p[1], p[2], p[3]));
            for (int y : {-40, 40}) {
              Triangle tri{};
              int count = 0;
              for (int j = 0; j < 4; ++j)
                if (std::abs(p[j][1] - y) < 1e-6 &&
                    std::abs(p[j][0]) <= 5.000001 && count < 3)
                  tri[count++] = nodes->GetId(j);
              if (count == 3) {
                std::sort(tri.begin(), tri.end());
                seams[y][tri].insert(tag);
              }
            }
          }
          std::vector<double> sorted;
          for (auto &entry : volumes)
            sorted.push_back(entry.second);
          std::sort(sorted.begin(), sorted.end());
          check(sorted.size() == 3 && std::abs(sorted[0] - 120000) < .01 &&
                    std::abs(sorted[1] - 120000) < .01 &&
                    std::abs(sorted[2] - 160000) < .01,
                "tetra volume");
          check(seams.size() == 2 && prop()["shared_interfaces"].toInt() == 2,
                "missing interfaces");
          for (auto &[y, tris] : seams) {
            std::set<vtkIdType> shared;
            double area = 0;
            for (auto &[tri, regions] : tris) {
              check(regions.size() == 2, "nonmatching triangles");
              shared.insert(tri.begin(), tri.end());
              double a[3], b[3], c[3];
              grid->GetPoint(tri[0], a);
              grid->GetPoint(tri[1], b);
              grid->GetPoint(tri[2], c);
              area += .5 * std::abs((b[0] - a[0]) * (c[2] - a[2]) -
                                    (c[0] - a[0]) * (b[2] - a[2]));
            }
            qInfo() << "R06 shared" << y << "triangles" << tris.size()
                    << "nodes" << shared.size() << "area" << area;
            check(std::abs(area - 2000) < .001 && shared.size() > 3,
                  "interface area");
          }
        };
        auto beamView = [&](int side) {
          auto cam = viewer_->renderer_->GetActiveCamera();
          cam->SetFocalPoint(0, 0, 100);
          cam->SetPosition(400, side * 180, 380);
          cam->SetViewUp(0, 1, 0);
          viewer_->renderer_->ResetCamera();
          viewer_->render_window_->Render();
          wait(720);
        };
        auto typeAt = [&](double y, int expected, bool overrideFamily = false) {
          button("mcType");
          pick(0, y, 100);
          finishSelection();
          auto order = qobject_cast<QComboBox *>(formChild("mcOrder"));
          auto family = qobject_cast<QComboBox *>(formChild("mcFamily"));
          check(order->currentIndex() == 1 &&
                    family->currentIndex() == expected,
                QString("wrong inherited type at y=%1").arg(y));
          qInfo().noquote() << "E04K PASS Y =" << y << order->currentText()
                            << family->currentText();
          wait(890);
          if (overrideFamily) {
            choice("mcFamily", 0);
            button("mcOK");
          } else
            button("mcCancel");
        };
        auto partMode = [&] {
          module_tabs_->setCurrentIndex(1);
          model_tree_->setCurrentItem(part());
          viewer_->set_part_presentation(true);
          wait();
        };
        if (batchB == 32) {
          mark("网格 → 单元类型，为整个工字梁指定二次和热传导");
          module_tabs_->setCurrentIndex(9);
          wait();
          button("mcType");
          choice("mcOrder", 1);
          choice("mcFamily", 2);
          button("mcOK");
          partMode();
        }
        mark("按最长方向推荐中面，检查预览后上一步退出，保持原实体");
        choose(2, 0);
        button("suggestPlane");
        check(visible("createPartition") && hint().contains("推荐"),
              "midplane preview");
        button("opBack");
        check(visible("suggestPlane") && !feature(1), "midplane undo");
        button("opCancel");
        mark("工具 → 切分 → 体 → 延伸面，单体直接进入选面");
        beamView(-1);
        choose(2, 2);
        check(!visible("opDone"), "single cell");
        mark("试选外表面，拒绝无效切分。上一步重选上翼缘内表面");
        auto oldMesh = prop()["mesh"];
        auto rev = model_session_.revision();
        pick(18, -50, 100);
        button("createPartition");
        check(!feature(1) && oldMesh == prop()["mesh"] &&
                  model_session_.revision() == rev &&
                  visible("createPartition"),
              "invalid partition committed");
        button("opBack");
        pick(18, 40, 100);
        mark("预览 Y = 40 mm，创建第一处切分，核对体积与共享面");
        commit(1, 2);
        auto first = groups();
        auto firstId = key(feature(1));
        check(prop()["shared_interfaces"].toInt() == 1, "upper interface");
        if (batchB == 32) {
          mark("检查剩余体域继承二次与热传导");
          module_tabs_->setCurrentIndex(9);
          wait();
          typeAt(-19.285714, 2);
          mark("核对上翼缘继承值，再单独改为三维应力");
          typeAt(45, 2, true);
          partMode();
        }
        mark("继续切分，拖框选中两个体域，Ctrl 减选、Shift 加选");
        beamView(1);
        choose(2, 2);
        selectAll();
        check(hint().contains("2 个体"), "box " + hint());
        auto modify = [&](Qt::KeyboardModifiers mods, int n) {
          auto pt = surfacePoint(20, 50, 100);
          for (auto t :
               {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            pointer = mapFromGlobal(surface->mapToGlobal(pt));
            QMouseEvent ev(t, pt, surface->mapToGlobal(pt), Qt::LeftButton,
                           t == QEvent::MouseButtonPress ? Qt::LeftButton
                                                         : Qt::NoButton,
                           mods);
            QApplication::sendEvent(surface, &ev);
          }
          wait(750);
          check(hint().contains(QString("%1 个体").arg(n)),
                "selection " + hint());
        };
        modify(Qt::ControlModifier, 1);
        modify(Qt::ShiftModifier, 2);
        mark("减去上翼缘，中键完成，选择下翼缘内面 Y = −40 mm");
        modify(Qt::ControlModifier, 1);
        finishSelection();
        pick(18, -40, 100);
        mark("创建第二处切分，核对上翼缘、腹板、下翼缘与共节点界面");
        commit(2, 3);
        verify();
        auto stable = groups();
        stable.sort();
        auto secondId = key(feature(2));
        check(stable.contains(first[0]) != stable.contains(first[1]),
              "unchanged group");
        if (batchB == 32) {
          auto inspect = [&] {
            module_tabs_->setCurrentIndex(9);
            wait();
            typeAt(45, 0);
            typeAt(0, 2);
            typeAt(-45, 2);
            partMode();
          };
          mark("上翼缘保留覆盖值，腹板和下翼缘沿用父区设置");
          inspect();
          mark("保存并重新打开工程，逐区复查阶次与分析族");
          reload("partitiontypes");
          inspect();
          mark("重新生成切分特征，按原体域身份复核三处设置");
          featureCommand(2, "regenerate");
          check(findChild<QLabel *>("rebuildNotice")->text().contains("成功"),
                "regeneration failed");
          inspect();
          mark("部件播种，尺寸设为 12，三域统一使用自由四面体");
          module_tabs_->setCurrentIndex(9);
          wait();
          button("mcPartSeed");
          qobject_cast<QDoubleSpinBox *>(formChild("mcSize"))->setValue(12.);
          button("mcApply");
          wait(700);
          button("mcOK");
          button("mcControls");
          button("mcAll");
          finishSelection();
          choice("mcShape", 2);
          button("mcOK");
          mark("确认划分，核对三个区域均为十节点四面体");
          const auto mesh = dir + "/beam.msh";
          gmsh_panel_->set_mesh_output_path(mesh);
          button("mcGenerate");
          button("mcYes");
          wait(1100);
          auto grid = viewer_->mesh_grid_;
          check(grid && viewer_->current_file() == mesh &&
                    !viewer_->mapper_->GetScalarVisibility(),
                "missing generated mesh");
          auto phys = grid->GetCellData()->GetArray("phys_id");
          check(phys, "physical groups");
          QMap<int, int> totals;
          for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
            auto cell = grid->GetCell(i);
            if (cell->GetCellDimension() != 3)
              continue;
            check(cell->GetCellType() == VTK_QUADRATIC_TETRA &&
                      cell->GetNumberOfPoints() == 10,
                  "linearized cells");
            ++totals[int(phys->GetTuple1(i))];
          }
          check(totals.size() == 3 && totals.firstKey() > 0,
                "lost partition groups");
          qInfo() << "E04K PASS TET10" << totals;
          mcpCheck();
          qInfo("E04K PASS two partitions, child override, save, reopen, "
                "regenerate");
          qInfo("part_ui_e04_partition_types PASS");
          return;
        }
        mark("切换网格模块，检查三域及两条分区边界");
        module_tabs_->setCurrentIndex(9);
        beamView(1);
        wait(1200);
        module_tabs_->setCurrentIndex(1);
        if (batchB == 12)
          mcpWrite(id, 200, 3);
        mark("给腹板指派钢截面，记录下翼缘切分后的区域引用");
        module_tabs_->setCurrentIndex(2);
        wait();
        auto field = [&](QString name, QString value) {
          qobject_cast<QLineEdit *>(formChild(name))->setText(value);
        };
        button("newMaterial");
        field("materialName", "Steel");
        field("elasticE", "210000000000");
        field("elasticNu", "0.3");
        wait(520);
        button("materialOk");
        button("newSection");
        field("sectionName", "WebSteel");
        button("sectionContinue");
        button("sectionOk");
        beamView(1);
        button("assignSection");
        pick(5, 0, 100);
        finishSelection();
        button("assignOk");
        auto ref = [&] {
          return params(find_root_item("Sections")->child(0))["block"]
              .toString();
        };
        auto web = ref();
        check(stable.contains(web) && !first.contains(web),
              "web region " + web);
        if (batchB == 12) {
          auto has = [&](QString code) {
            for (auto i : collect_workflow_issues())
              if (i.toMap()["code"] == code)
                return true;
            return false;
          };
          check(has("CELL_SECTION_MISSING"), "missing preflight");
          auto materials = [&] { return find_root_item("Materials"); };
          auto section = [&](int i) {
            return find_root_item("Sections")->child(i);
          };
          auto copper = [&] {
            button("newMaterial");
            field("materialName", "Copper");
            field("elasticE", "110000000000");
            field("elasticNu", "0.34");
            wait(600);
            button("materialOk");
          };
          mark("创建铜材料与实体截面，分别选中上、下翼缘");
          copper();
          button("newSection");
          field("sectionName", "FlangeCopper");
          button("sectionContinue");
          choice("sectionChoiceMaterial", 1);
          button("sectionOk");
          auto assign = [&](int y, int index) {
            button("assignSection");
            pick(y ? 30 : 5, y, 100);
            finishSelection();
            choice("assignChoice", index);
            button("assignOk");
            wait(620);
          };
          assign(45, 1);
          assign(-45, 1);
          check(!has("CELL_SECTION_MISSING") && !has("CELL_SECTION_OVERLAP"),
                "three regions " + hint());
          auto block = [&](int i) {
            return params(materials()->child(i))["block"].toString();
          };
          check(block(0) == web && block(1).split(' ').size() == 2 &&
                    !block(1).contains(web),
                "two materials");
          mark("腹板追加铜截面，核对黄色重叠与 MOOSE 预检拦截");
          assign(0, 1);
          check(has("CELL_SECTION_OVERLAP") && block(0).isEmpty() &&
                    block(1).contains(web),
                "overlap precedence");
          auto input = [&] { return build_materials_block(materials()); };
          check(!input().contains("Steel") && !input().contains("cae_") &&
                    input().contains(web),
                "global material leak");
          auto table = [&] {
            return qobject_cast<QTableWidget *>(formChild("assignmentTable"));
          };
          button("sectionManager");
          auto cell = [&](int r, int c) {
            auto t = table();
            auto target = t->item(r, c);
            check(target, "missing assignment");
            t->scrollToItem(target);
            click(t->viewport(), t->visualItemRect(target).center());
            wait(850);
          };
          check(table()->rowCount() == 4 &&
                    table()->item(3, 3)->text() == "重叠 · 生效",
                "manager precedence");
          cell(3, 1);
          auto reason =
              qobject_cast<QLabel *>(formChild("assignmentReason"))->text();
          check(reason.contains("FlangeCopper") &&
                    reason.contains("提交受阻") &&
                    table()->item(3, 3)->background().color() ==
                        QColor("#ffd653"),
                "winner " + reason);
          mark("单击勾号抑制末条指派，腹板恢复钢材，红叉恢复后再删除覆盖项");
          cell(3, 4);
          check(table()->item(3, 3)->text() == "已抑制" && block(0) == web &&
                    !has("CELL_SECTION_OVERLAP"),
                "suppress");
          cell(3, 4);
          check(block(0).isEmpty() && has("CELL_SECTION_OVERLAP"), "resume");
          cell(3, 1);
          button("unassign");
          button("managerClose");
          check(block(0) == web && !block(1).contains(web) &&
                    !has("CELL_SECTION_OVERLAP"),
                "delete");
          mark("删除铜材料，核对两个红色失效区域与管理器提示");
          remove_item(materials()->child(1), ModelSession::Draft);
          wait(950);
          QVariantMap issue;
          for (auto v : collect_workflow_issues())
            if (v.toMap()["code"] == "SECTION_MATERIAL_INVALID") {
              issue = v.toMap();
              break;
            }
          check(!issue.isEmpty(), "material preflight");
          QTimer::singleShot(record ? 1400 : 300, this, [&] {
            auto dlg = QApplication::activeModalWidget();
            if (!dlg)
              return;
            auto tree =
                dlg->findChild<QTreeWidget *>("workflowValidationIssues");
            if (!tree)
              return;
            tree->setCurrentItem(tree->topLevelItem(0));
            dlg->findChild<QPushButton *>("workflowValidationLocateButton")
                ->click();
          });
          show_workflow_validation_report({issue});
          wait(750);
          check(module_tabs_->currentIndex() == 2 && table()->currentRow() >= 1 &&
                    formChild("repairMaterial")->isEnabled(),
                "locate");
          check(table()->item(1, 3)->text() == "材料失效" &&
                    table()->item(2, 3)->text() == "材料失效",
                "broken reference");
          wait(850);
          mark("从诊断定位到指派，重新关联钢材，同时修复两处失效");
          button("repairMaterial");
          choice("sectionChoiceMaterial", 0);
          wait(1000);
          button("sectionOk");
          check(!has("SECTION_MATERIAL_INVALID") &&
                    block(0).split(' ').size() == 3,
                "rebind");
          mark("重建材料并在截面编辑器中恢复引用，保存后重新打开项目");
          copper();
          model_tree_->setCurrentItem(section(1));
          findChild<QAction *>("editSection")->trigger();
          wait(620);
          choice("sectionChoiceMaterial", 1);
          button("sectionOk");
          check(block(1).split(' ').size() == 2, "material recovery");
          reload("regions");
          module_tabs_->setCurrentIndex(2);
          beamView(1);
          button("sectionManager");
          check(table()->rowCount() == 3 && block(0) == web &&
                    input().contains("Copper") && input().contains("Steel") &&
                    !input().contains("cae_"),
                "round trip");
          for (int i = 0; i < 3; ++i)
            check(table()->item(i, 3)->text() == "已指派", "reloaded status");
          wait(1050);
          button("managerClose");
          QFile file(dir + "/materials.i");
          check(file.open(QIODevice::WriteOnly), "write input");
          file.write(input().toUtf8());
          file.close();
          mark("混凝土损伤塑性，核对四份曲线引用和 MOOSE 应力更新输入");
          button("newMaterial");
          field("materialName", "Concrete");
          choice("elasticType", 6);
          field("elasticE", "30000000000");
          field("elasticNu", "0.2");
          for (QString key :
               {"compression_hardening_file", "compression_damage_file",
                "tension_stiffening_file", "tension_damage_file"}) {
            QFile f(dir + "/" + key + ".csv");
            check(f.open(QIODevice::WriteOnly), "test fixture");
            f.write("0,0\n0.01,0.1\n");
            f.close();
            field(key, f.fileName());
          }
          wait(850);
          button("materialOk");
          button("newSection");
          field("sectionName", "ConcreteSolid");
          button("sectionContinue");
          choice("sectionChoiceMaterial", 2);
          button("sectionOk");
          assign(0, 2);
          check(input().contains("AbaqusCDPStressUpdate") &&
                    input().contains("compression_hardening_file.csv") &&
                    input().contains(web) && !input().contains("cae_"),
                "CDP " + input());
          button("sectionManager");
          cell(3, 1);
          button("unassign");
          button("managerClose");
          check(block(0) == web && !input().contains("AbaqusCDPStressUpdate"),
                "CDP unassign");
          mark("删除已指派截面，核对失效拦截，在管理器中重新指定腹板截面");
          remove_item(section(0), ModelSession::Draft);
          check(has("SECTION_REFERENCE_INVALID"),
                "deleted section not blocked");
          button("sectionManager");
          check(table()->item(0, 3)->text() == "截面失效", "section missing");
          cell(0, 1);
          button("managerEdit");
          choice("assignChoice", 0);
          button("assignOk");
          check(!has("SECTION_REFERENCE_INVALID") &&
                    !has("CELL_SECTION_MISSING") && block(1).contains(web) &&
                    block(0).isEmpty(),
                "assignment edit");
          auto originalGroups = groups();
          auto clearGroups = [&](QString path, bool ambiguous = false) {
            ModelEdit edit;
            edit.action = ModelEdit::Patch;
            edit.kind = "Parts";
            edit.id = model_tree_adapter_->id_for_item(part());
            edit.name = part()->text(0);
            edit.params = {{"mesh", path}, {"cell_groups", ""}};
            check(apply_model_edits({edit}, ModelSession::Draft).ok,
                  "legacy solid");
            model_tree_->setCurrentItem(part());
            module_tabs_->setCurrentIndex(2);
            wait(520);
            button("assignSection");
            wait(740);
            auto revision = model_session_.revision();
            button("migrateRegions");
            wait(680);
            if (ambiguous) {
              check(hint().contains("重叠组") && groups().isEmpty() &&
                        prop()["mesh"] == path &&
                        revision == model_session_.revision(),
                    "ambiguous recovery " + hint());
              qobject_cast<QDialog *>(formChild("migrateRegions")->window())
                  ->reject();
              wait(380);
              qInfo("R19B PASS ambiguous physical group rejected without "
                    "writing");
              return;
            }
            check(groups() == originalGroups, "recovered groups " + hint());
            for (auto g : originalGroups)
              check(mesh_snapshot_.has_group(g, 3), "missing " + g);
            button("opCancel");
          };
          mark("旧工程只有网格组名，重建三域对应关系，保留已有指派");
          clearGroups(prop()["mesh"].toString());
          mark("故意让两个物理组指向同一体，验证拒绝迁移且不写入工程");
          auto bare = dir + "/bare.msh", ambiguous = dir + "/ambiguous.msh";
          std::string previous;
          gmsh::model::getCurrent(previous);
          gmsh::model::add("bare");
          gmsh::merge(prop()["mesh"].toString().toStdString());
          gmsh::vectorpair volumes;
          gmsh::model::getEntities(volumes, 3);
          check(volumes.size() == 3, "solid fixture");
          gmsh::model::addPhysicalGroup(3, {volumes.front().second}, -1,
                                        "Duplicate");
          gmsh::write(ambiguous.toStdString());
          gmsh::model::removePhysicalName("Duplicate");
          for (auto g : originalGroups)
            gmsh::model::removePhysicalName(g.toStdString());
          gmsh::model::removePhysicalGroups();
          gmsh::write(bare.toStdString());
          gmsh::model::remove();
          gmsh::model::setCurrent(previous);
          clearGroups(ambiguous, true);
          mark("三域网格缺少全部物理组，按几何逐域核对，恢复源特征名称");
          clearGroups(bare);
          check(block(1).contains(web) && !has("CELL_SECTION_MISSING"),
                "restored assignments");
          qInfo("R19B PASS three regions existing names and ungrouped mesh "
                "recover");
          mark("上翼缘转壳，在同一个部件内切换体、面筛选");
          auto backup = dir + "/solid.gmp.yaml";
          check(save_project(backup), "solid snapshot");
          module_tabs_->setCurrentIndex(1);
          model_tree_->setCurrentItem(part());
          beamView(1);
          button("shellFromSolid");
          pick(30, 45, 100);
          finishSelection();
          auto faces =
              prop()["shell_groups"].toString().split(' ', Qt::SkipEmptyParts);
          check(groups().size() == 2 && faces.size() > 1, "mixed " + hint());
          module_tabs_->setCurrentIndex(2);
          wait(520);
          button("assignSection");
          choice("regionTopology", 1);
          button("chooseSets");
          auto faceSets = qobject_cast<QListWidget *>(formChild("regionSets"));
          check(faceSets->count() == faces.size() &&
                    faces.contains(faceSets->item(0)->text()),
                "face sets");
          click(faceSets->viewport(),
                faceSets->visualItemRect(faceSets->item(0)).center());
          wait(650);
          button("chooseSetOk");
          check(!qobject_cast<QComboBox *>(formChild("assignChoice"))->count(),
                "solid section offered on shell");
          wait(650);
          button("opCancel");
          mark("装配混合工字梁，筛选独立壳面，视口点选上翼缘建立 SkinOnly");
          beginInstance();
          button("instanceIndependent");
          button("instanceOk");
          check(instances()->childCount() == 1, "mixed instance");
          auto member = key(instances()->child(0));
          auto openMixed = [&](QString name) {
            button("instanceSet");
            click(surface, assemblyPoint(30, 45, 100));
            wait(550);
            doneTool();
            field("instanceSetName", name);
            button("instanceLocal");
            auto list =
                qobject_cast<QListWidget *>(formChild("instanceRegions"));
            check(list->count() == faces.size() + 2,
                  "mixed rows " + QString::number(list->count()));
            choice("instanceRegionFilter", 2);
            for (int i = 0; i < list->count(); ++i)
              check(list->item(i)->isHidden() == (i < 2), "face filter");
            click(surface, assemblyPoint(30, 45, 100));
            wait(880);
            check(list->selectedItems().size() == 1 &&
                      faces.contains(list->selectedItems()
                                         .first()
                                         ->data(Qt::UserRole + 1)
                                         .toString()),
                  "assembly face pick");
            return list;
          };
          auto skin = openMixed("SkinOnly")
                          ->selectedItems()
                          .first()
                          ->data(Qt::UserRole + 1)
                          .toString();
          doneTool();
          auto lastSet = [&]() {
            auto sets = find_root_item("Selections");
            return rpcFields("Selections",
                             key(sets->child(sets->childCount() - 1)));
          };
          auto face = lastSet();
          check(face["group_dim"].toInt() == 2 &&
                    face["instance_regions"].toObject()[member].toArray() ==
                        QJsonArray{skin},
                "MCP face-only");
          mark("同一集合保留壳面，改筛体，Shift 加选腹板，返回全部查看选中项");
          auto mixedList = openMixed("Hybrid");
          choice("instanceRegionFilter", 1);
          auto addAt = [&](Qt::KeyboardModifiers mods) {
            auto where = assemblyPoint(5, 0, 100);
            auto global = surface->mapToGlobal(where);
            pointer = mapFromGlobal(global);
            for (auto type :
                 {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
              QMouseEvent e(type, where, global, Qt::LeftButton,
                            type == QEvent::MouseButtonPress ? Qt::LeftButton
                                                             : Qt::NoButton,
                            mods);
              QApplication::sendEvent(surface, &e);
            }
            wait(760);
          };
          addAt(Qt::ShiftModifier);
          choice("instanceRegionFilter", 0);
          auto chosen = [&] {
            QSet<QString> ids;
            for (auto item : mixedList->selectedItems())
              ids << item->data(Qt::UserRole + 1).toString();
            return ids;
          };
          check(chosen() == QSet<QString>{skin, web},
                "mixed selection " + QStringList(chosen().values()).join(",") +
                    " expected " + web);
          mark("Ctrl 减选腹板再加回，中键完成，确认模型树中仅建立一个 Hybrid");
          choice("instanceRegionFilter", 1);
          addAt(Qt::ControlModifier);
          choice("instanceRegionFilter", 0);
          check(chosen() == QSet<QString>{skin}, "remove solid only");
          choice("instanceRegionFilter", 1);
          addAt(Qt::ShiftModifier);
          choice("instanceRegionFilter", 0);
          check(chosen() == QSet<QString>{skin, web}, "restore solid");
          doneTool();
          auto checkMixed = [&] {
            auto selected = lastSet();
            auto dims = selected["regions_by_dim"].toObject();
            check(selected["group_name"] == "Hybrid" && dims.size() == 2 &&
                      dims["2"].toObject()[member].toArray() ==
                          QJsonArray{skin} &&
                      dims["3"].toObject()[member].toArray() == QJsonArray{web},
                  "MCP mixed " +
                      QString::fromUtf8(QJsonDocument(selected).toJson(
                          QJsonDocument::Compact)));
            button("instanceBuild");
            gmsh::vectorpair groups;
            gmsh::model::getPhysicalGroups(groups);
            int faceTag = -1, other = -1, solid = -1;
            for (auto [dim, tag] : groups) {
              std::string name;
              gmsh::model::getPhysicalName(dim, tag, name);
              if (name != "SkinOnly" && name != "Hybrid_faces" &&
                  name != "Hybrid_cells")
                continue;
              std::vector<int> ids;
              gmsh::model::getEntitiesForPhysicalGroup(dim, tag, ids);
              check(ids.size() == 1, "one mixed member");
              if (name == "Hybrid_cells") {
                check(dim == 3, "mixed solid dim");
                solid = ids[0];
                double x, y, z;
                gmsh::model::occ::getCenterOfMass(dim, solid, x, y, z);
                check(std::abs(y) < 1.e-6, "not web");
              } else {
                check(dim == 2, "mixed shell dim");
                (name == "SkinOnly" ? faceTag : other) = ids[0];
                std::vector<int> parents, children;
                gmsh::model::getAdjacencies(2, ids[0], parents, children);
                check(parents.empty(), "solid wall leaked");
              }
            }
            check(faceTag > 0 && faceTag == other && solid > 0,
                  "physical groups " +
                      findChild<QLabel *>("assemblyHint")->text());
            qInfo() << "E03D PASS mixed assembly solid and free shell MCP"
                    << solid << faceTag;
          };
          checkMixed();
          mark("保存重开，核对独立壳面与腹板的装配物理组及 MCP 引用");
          reload("mixed-set");
          module_tabs_->setCurrentIndex(5);
          wait(760);
          checkMixed();
          gmsh::model::mesh::generate(3);
          gmsh::vectorpair mixedGroups;
          gmsh::model::getPhysicalGroups(mixedGroups);
          int verified = 0;
          for (auto [dim, tag] : mixedGroups) {
            std::string name;
            gmsh::model::getPhysicalName(dim, tag, name);
            if (name != "Hybrid_faces" && name != "Hybrid_cells")
              continue;
            std::vector<std::size_t> nodes;
            std::vector<double> coords;
            gmsh::model::mesh::getNodesForPhysicalGroup(dim, tag, nodes,
                                                        coords);
            check(!nodes.empty(), "empty mixed mesh");
            for (size_t i = 1; i < coords.size(); i += 3)
              check(dim == 2 ? coords[i] >= 39.99
                             : std::abs(coords[i]) <= 40.01,
                    "mixed nodes");
            ++verified;
            qInfo() << "E03D PASS mixed mesh" << QString::fromStdString(name)
                    << nodes.size();
          }
          check(verified == 2, "mesh regions");
          mcpCheck();
          mark("拒绝与 Hybrid_faces 重名的集合，取消后核对既有引用不变");
          openMixed("Hybrid_faces");
          button("instanceOk");
          check(
              findChild<QLabel *>("assemblyHint")->text().contains("重复") ||
                  findChild<QLabel *>("assemblyHint")->text().contains("重名"),
              "duplicate group " + findChild<QLabel *>("assemblyHint")->text());
          button("instanceCancel");
          check(lastSet()["group_name"] == "Hybrid",
                "collision changed existing");
          mark("新建 WebDetail，切换到几何范围，筛选体并点选工字梁腹板");
          button("instanceSet");
          click(surface, assemblyPoint(5, 0, 100));
          doneTool();
          field("instanceSetName", "WebDetail");
          button("instanceLocal");
          choice("instanceRegionScope", 2);
          auto topology =
              qobject_cast<QListWidget *>(formChild("instanceTopology"));
          check(topology && topology->count() > 10, "boundary rows");
          auto detailPick = [&](int filter, double x, double y, double z,
                                Qt::KeyboardModifiers mods, int expected) {
            choice("instanceRegionFilter", filter);
            auto where = assemblyPoint(x, y, z);
            auto global = surface->mapToGlobal(where);
            pointer = mapFromGlobal(global);
            for (auto type :
                 {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
              QMouseEvent e(type, where, global, Qt::LeftButton,
                            type == QEvent::MouseButtonPress ? Qt::LeftButton
                                                             : Qt::NoButton,
                            mods);
              QApplication::sendEvent(surface, &e);
            }
            wait(820);
            QSet<int> dims;
            for (int i = 0; i < topology->count(); ++i) {
              auto item = topology->item(i);
              if (item->isSelected())
                dims.insert(item->data(Qt::UserRole + 2).toInt());
            }
            check(dims.size() == expected &&
                      (mods.testFlag(Qt::ControlModifier) !=
                       dims.contains(4 - filter)),
                  QString("boundary filter %1, selected dimensions %2 · ")
                          .arg(filter)
                          .arg(dims.size()) +
                      findChild<QLabel *>("assemblyHint")->text());
          };
          detailPick(1, 5, 0, 100, Qt::NoModifier, 1);
          mark("Shift 加选腹板外表面，再切换到边，选取端面的竖边");
          detailPick(2, 5, 0, 100, Qt::ShiftModifier, 2);
          detailPick(3, 5, 0, 200, Qt::ShiftModifier, 3);
          mark("加选顶点，Ctrl 移除边再加回，切至全部确认四类成员");
          detailPick(4, 5, 40, 200, Qt::ShiftModifier, 4);
          detailPick(3, 5, 0, 200, Qt::ControlModifier, 3);
          detailPick(3, 5, 0, 200, Qt::ShiftModifier, 4);
          choice("instanceRegionFilter", 0);
          check(topology->selectedItems().size() == 4, "four members");
          wait(1150);
          doneTool();
          auto detail = lastSet();
          check(detail["group_name"] == "WebDetail" &&
                    detail["regions_by_dim"].toObject().size() == 4,
                "MCP topology set " +
                    findChild<QLabel *>("assemblyHint")->text());
          mark("构建后保存重开，核对一个几何集和四个按维度生成的物理组");
          auto checkTopology = [&] {
            check(lastSet() == detail, "reopen topology refs");
            button("instanceBuild");
            gmsh::vectorpair groups;
            gmsh::model::getPhysicalGroups(groups);
            QStringList suffix{"vertices", "edges", "faces", "cells"};
            QSet<int> seen;
            for (auto [dim, tag] : groups) {
              std::string name;
              gmsh::model::getPhysicalName(dim, tag, name);
              if (QString::fromStdString(name) != "WebDetail_" + suffix[dim])
                continue;
              std::vector<int> ids;
              gmsh::model::getEntitiesForPhysicalGroup(dim, tag, ids);
              check(ids.size() == 1,
                    "one boundary member " + QString::number(dim));
              double x, y, z;
              if (dim)
                gmsh::model::occ::getCenterOfMass(dim, ids.front(), x, y, z);
              else {
                std::vector<double> pt;
                gmsh::model::getValue(0, ids.front(), {}, pt);
                x = pt.at(0);
                y = pt.at(1);
                z = pt.at(2);
              }
              qInfo() << "E03E member" << dim << x << y << z;
              check(std::hypot(x - (dim == 3 ? 0 : 5), y - (dim == 0 ? 40 : 0),
                               z - (dim <= 1 ? 200 : 100)) < 1.e-6,
                    "wrong boundary member " + QString::number(dim));
              seen << dim;
            }
            check(seen.size() == 4,
                  "physical topology " +
                      findChild<QLabel *>("assemblyHint")->text());
          };
          checkTopology();
          reload("boundary-topology");
          module_tabs_->setCurrentIndex(5);
          wait(750);
          checkTopology();
          mark("生成三维网格，核对顶点集只含指定节点，边、面及体均有网格成员");
          gmsh::model::mesh::generate(3);
          gmsh::vectorpair detailGroups;
          gmsh::model::getPhysicalGroups(detailGroups);
          int checked = 0;
          for (auto [dim, tag] : detailGroups) {
            std::string name;
            gmsh::model::getPhysicalName(dim, tag, name);
            if (!QString::fromStdString(name).startsWith("WebDetail_"))
              continue;
            std::vector<size_t> nodes;
            std::vector<double> coords;
            gmsh::model::mesh::getNodesForPhysicalGroup(dim, tag, nodes,
                                                        coords);
            check(!nodes.empty() && (dim != 0 || nodes.size() == 1),
                  "boundary mesh nodes");
            for (size_t i = 0; i < coords.size(); i += 3)
              check((dim > 2 || std::abs(coords[i] - 5) < 1.e-6) &&
                        (dim > 1 || std::abs(coords[i + 2] - 200) < 1.e-6) &&
                        (dim > 0 || std::abs(coords[i + 1] - 40) < 1.e-6),
                    "boundary mesh coordinates");
            qInfo() << "E03E PASS physical nodes"
                    << QString::fromStdString(name) << nodes.size();
            ++checked;
          }
          check(checked == 4, "physical groups after meshing");
          mcpCheck();
          qInfo("E03E PASS cells faces edges vertices pick remove reload and "
                "MCP");
          mark("属性 → 截面指派，选择 Hybrid 的体区域，仅列腹板和实体截面");
          model_tree_->setCurrentItem(part());
          module_tabs_->setCurrentIndex(2);
          wait(750);
          auto projectSet = [&](int index, QString expected) {
            button("assignSection");
            choice("regionTopology", index);
            button("chooseSets");
            auto refs = qobject_cast<QListWidget *>(formChild("regionSets"));
            auto entries = refs->findItems("Hybrid", Qt::MatchStartsWith);
            check(refs->findItems("WebDetail", Qt::MatchStartsWith).size() ==
                      (index ? 0 : 1),
                  "boundary face offered as shell");
            check(entries.size() == 1 &&
                      entries.first()->data(Qt::UserRole).toStringList() ==
                          QStringList{expected} &&
                      (entries.first()->flags() & Qt::ItemIsEnabled),
                  "filtered section " + expected);
            check(refs->findItems("SkinOnly", Qt::MatchStartsWith).size() ==
                      index,
                  "skin in wrong dimension");
            refs->scrollToItem(entries.first());
            wait(350);
            click(refs->viewport(),
                  refs->visualItemRect(entries.first()).center());
            wait(850);
            button("chooseSetOk");
            auto sections =
                qobject_cast<QComboBox *>(formChild("assignChoice"));
            check(index ? sections->count() == 0 : sections->count() > 0,
                  "wrong sections");
            wait(890);
            button("opCancel");
          };
          projectSet(0, web);
          mark("切换到面区域，只取 Hybrid 的上翼缘壳面，隐藏实体截面");
          projectSet(1, skin);
          qInfo("E03D PASS duplicate physical name rollback and property scope "
                "filtering");
          mark("返回三体工字梁副本，再验证两个实例的腹板集合");
          check(load_project(backup), "restore solid");
          model_tree_->setCurrentItem(part());
          wait(650);
          qInfo("R19 PASS mixed solid and free face selection filter");
          mark("装配两个工字梁实例，自动偏移后框选，创建跨实例集");
          beginInstance();
          button("instanceIndependent");
          button("instanceApply");
          auto l = qobject_cast<QListWidget *>(formChild("instanceParts"));
          click(l->viewport(), l->visualItemRect(l->item(0)).center());
          wait(720);
          button("instanceOffset");
          wait(880);
          button("instanceOk");
          check(instances()->childCount() == 2, "two instances");
          button("instanceSet");
          QPoint from(surface->width() - 2, surface->height() - 2), to(2, 2);
          mouse(surface, from, QEvent::MouseButtonPress, Qt::LeftButton,
                Qt::LeftButton);
          mouse(surface, to, QEvent::MouseMove, Qt::NoButton, Qt::LeftButton);
          wait(600);
          mouse(surface, to, QEvent::MouseButtonRelease, Qt::LeftButton,
                Qt::NoButton);
          wait(680);
          doneTool();
          field("instanceSetName", "BothBeams");
          wait(670);
          button("instanceOk");
          auto verifySet = [&] {
            button("instanceBuild");
            gmsh::vectorpair pairs;
            gmsh::model::getPhysicalGroups(pairs, 3);
            int count = 0;
            for (auto [dim, tag] : pairs) {
              std::string name;
              gmsh::model::getPhysicalName(dim, tag, name);
              if (name == "BothBeams") {
                std::vector<int> tags;
                gmsh::model::getEntitiesForPhysicalGroup(dim, tag, tags);
                count = tags.size();
              }
            }
            check(count == 6, "assembly set " + QString::number(count) + " " +
                                  findChild<QLabel *>("assemblyHint")->text());
          };
          verifySet();
          mark("保存重开并重新构建装配，核对同名物理组仍包含六个体");
          reload("assembly-set");
          module_tabs_->setCurrentIndex(5);
          wait(720);
          verifySet();
          auto sets = find_root_item("Selections");
          auto both =
              rpcFields("Selections", key(sets->child(sets->childCount() - 1)));
          auto members = both["instance_ids"].toArray();
          check(both["group_name"] == "BothBeams" && members.size() == 2 &&
                    members.contains(key(instances()->child(0))) &&
                    members.contains(key(instances()->child(1))),
                "MCP assembly members");
          mark("建立局部集 TwinWeb，视口点选腹板，在列表补选另一根梁的腹板");
          button("instanceSet");
          mouse(surface, from, QEvent::MouseButtonPress, Qt::LeftButton,
                Qt::LeftButton);
          mouse(surface, to, QEvent::MouseMove, Qt::NoButton, Qt::LeftButton);
          wait(550);
          mouse(surface, to, QEvent::MouseButtonRelease, Qt::LeftButton,
                Qt::NoButton);
          wait(600);
          doneTool();
          field("instanceSetName", "TwinWeb");
          button("instanceLocal");
          auto partsList =
              qobject_cast<QListWidget *>(formChild("instanceRegions"));
          check(partsList->count() == 6, "instance candidates");
          auto webItems = partsList->findItems(web, Qt::MatchEndsWith);
          check(webItems.size() == 2, "two web candidates");
          click(surface, assemblyPoint(0, 0, 200));
          wait(580);
          check(partsList->selectedItems().size() == 1 &&
                    webItems.contains(partsList->selectedItems().first()),
                "web viewport");
          button("instanceOk");
          check(qobject_cast<QLabel *>(formChild("instanceFeedback"))
                    ->text()
                    .contains("每个实例"),
                "partial selection accepted");
          for (auto item : webItems)
            item->setSelected(true);
          wait(950);
          check(qobject_cast<QLabel *>(formChild("instanceFeedback"))
                    ->text()
                    .contains("已选 2 个区域"),
                "stale feedback");
          doneTool();
          auto verifyWeb = [&] {
            verifySet();
            gmsh::vectorpair pairs;
            gmsh::model::getPhysicalGroups(pairs, 3);
            int count = 0;
            for (auto [dim, tag] : pairs) {
              std::string name;
              gmsh::model::getPhysicalName(dim, tag, name);
              if (name != "TwinWeb")
                continue;
              std::vector<int> cells;
              gmsh::model::getEntitiesForPhysicalGroup(dim, tag, cells);
              count = cells.size();
              for (auto cell : cells) {
                double x, y, z;
                gmsh::model::occ::getCenterOfMass(dim, cell, x, y, z);
                check(std::abs(y) < 1e-5, "wrong flange");
              }
            }
            check(count == 2, "two web cells");
          };
          verifyWeb();
          mark("保存重开，重建装配并复核两个腹板的质心与 MCP 区域标识");
          reload("subset");
          module_tabs_->setCurrentIndex(5);
          wait(600);
          verifyWeb();
          sets = find_root_item("Selections");
          auto subset =
              rpcFields("Selections", key(sets->child(sets->childCount() -
                                                      1)))["instance_regions"]
                  .toObject();
          check(subset.size() == 2, "MCP subset");
          for (auto refs : subset)
            check(refs.toArray() == QJsonArray{web}, "MCP web");
          mark("从局部集回到源部件重选腹板，两个实例共用一条截面指派");
          model_tree_->setCurrentItem(part());
          module_tabs_->setCurrentIndex(2);
          wait(700);
          button("sectionManager");
          cell(0, 1);
          button("managerRegion");
          button("chooseSets");
          auto refs = qobject_cast<QListWidget *>(formChild("regionSets"));
          check(refs->count() == 4 && refs->item(3)->text().contains("TwinWeb"),
                "projected set");
          click(refs->viewport(), refs->visualItemRect(refs->item(3)).center());
          wait(720);
          button("chooseSetOk");
          button("assignOk");
          check(prop()["section_assignments"].toList().size() == 3 &&
                    !has("CELL_SECTION_OVERLAP"),
                "dedup");
          mark("删除一条翼缘指派，编辑另一条的区域，批量重选两个翼缘");
          button("sectionManager");
          cell(2, 1);
          button("unassign");
          button("managerClose");
          check(has("CELL_SECTION_MISSING"), "flange missing");
          button("sectionManager");
          cell(1, 1);
          button("managerRegion");
          button("chooseSets");
          refs = qobject_cast<QListWidget *>(formChild("regionSets"));
          for (int i = 2; i >= 0; --i)
            if (refs->item(i)->text() != web)
              refs->item(i)->setSelected(true);
          wait(820);
          button("chooseSetOk");
          button("assignOk");
          auto list = prop()["section_assignments"].toList();
          auto ordered = originalGroups;
          ordered.removeAll(web);
          check(list.size() == 3 && list[0].toMap()["region"] == web &&
                    list[1].toMap()["region"] == ordered[0] &&
                    list[2].toMap()["region"] == ordered[1] &&
                    !has("CELL_SECTION_MISSING") &&
                    !has("CELL_SECTION_OVERLAP"),
                "batch reselect order");
          qInfo("R19B PASS TwinWeb centroids reload MCP instance_regions batch "
                "reselect stable order");
          qInfo("R19 PASS MCP instance_ids");
          qInfo("R19 PASS overlap winner color, diagnose rebind, BothBeams 6 "
                "solids before and after reload");
          mcpCheck();
          qInfo("part_ui_r07_regions PASS 3 regions 2 materials overlap "
                "suppression recovery reload MOOSE MCP");
          return;
        }
        auto referenceStatus = [&](bool valid) {
          module_tabs_->setCurrentIndex(2);
          wait();
          button("sectionManager");
          auto table =
              qobject_cast<QTableWidget *>(formChild("assignmentTable"));
          bool found = false;
          for (int r = 0; r < table->rowCount(); ++r)
            if (table->item(r, 0)->text() == web) {
              found =
                  table->item(r, 3)->text() == (valid ? "已指派" : "区域过期");
              table->selectRow(r);
              table->scrollToItem(table->item(r, 0));
            }
          check(ref() == web && found &&
                    mesh_snapshot_.has_group(web, 3) == valid,
                "assignment status");
          wait(1100);
          button("managerClose");
          module_tabs_->setCurrentIndex(1);
          wait();
        };
        module_tabs_->setCurrentIndex(1);
        wait();
        mark("只抑制第二处切分，核对两域和管理器中的过期引用");
        featureCommand(2, "suppress");
        check(groups().size() == 2, "second suppress");
        referenceStatus(false);
        mark("恢复第二处切分，核对腹板原指派自动恢复");
        featureCommand(2, "resume");
        verify();
        referenceStatus(true);
        mark("抑制第一处切分，确认两处同时抑制，恢复单体");
        featureCommand(1, "suppress");
        check(groups().size() == 1 && params(feature(2))["suppressed"].toBool(),
              "cascade");
        mark("保存重开，恢复第二处切分，自动恢复父特征");
        reload("paused");
        featureCommand(2, "resume");
        verify();
        auto identity = [&] {
          auto current = groups();
          current.sort();
          check(current == stable && key(feature(1)) == firstId &&
                    key(feature(2)) == secondId,
                "partition identity");
        };
        identity();
        mark("另存并重开三域工字梁，逐个三角面核对两侧节点与体域标识");
        reload("beam");
        identity();
        verify();
        beamView(1);
        check(ref() == web, "reopened section");
        mark("建立过点 (15,45,100) 的斜基准面，拒绝零法向，修正为 (0,1,0.2)");
        auto create = findChild<QAction *>("createDatum");
        auto menu = findChild<QMenu *>("toolsMenu");
        menu->popup(mapToGlobal(QPoint(160, 40)));
        menu->setActiveAction(create);
        wait(580);
        click(menu, menu->actionGeometry(create).center());
        wait();
        choice("datumKind", 3);
        qobject_cast<QLineEdit *>(formChild("datumXYZ"))->setText("15,45,100");
        auto direction = qobject_cast<QLineEdit *>(formChild("datumNormal"));
        direction->setText("0,0,0");
        button("datumCreate");
        check(hint().contains("零") && direction->isVisible(), "zero normal");
        direction->setText("0,1,0.2");
        wait(570);
        button("datumCreate");
        mark("形状 → 切削 → 拉伸，选择新基准面和 X 参考轴，绘制半径 3 mm 的孔");
        button("cutExtrude");
        choice("supportPlane", 4);
        button("usePlane");
        choice("referenceAxis", 0);
        button("useAxis");
        check(active_sketch_doc_, "datum sketch " + hint());
        tool("circle");
        coord(0, 0);
        coord(3, 0);
        button("sketchDone");
        mark("选择双侧独立深度 12 和 9 mm，翻转方向后确认");
        choice("extrudeExtent", 2);
        qobject_cast<QDoubleSpinBox *>(formChild("cutDepth"))->setValue(12);
        qobject_cast<QDoubleSpinBox *>(formChild("secondDepth"))->setValue(9);
        button("cutFlip");
        wait(650);
        button("cutOk");
        beamView(1);
        mark("误选下翼缘后按上一步，确认空选不可提交，原工程版本不变");
        auto before = model_session_.revision();
        pick(30, -45, 100);
        check(hint().contains("1 个体"), "wrong target " + hint());
        button("opBack");
        finishSelection();
        check(model_session_.revision() == before && !feature(3) &&
                  hint().contains("至少"),
              "target rollback " + hint());
        mark("只选上翼缘，中键完成，核对斜孔体积、原三域和两处共享界面");
        pick(30, 45, 100);
        finishSelection();
        auto verifyHole = [&] {
          auto d = params(feature(3));
          qInfo().noquote() << "R18 beam" << volume() << hint() << groups();
          check(feature(3) && d["extent"].toInt() == 2 &&
                    d["distance"].toDouble() == 12 &&
                    d["reverse_depth"].toDouble() == 9 &&
                    !d["machining_targets"].toString().isEmpty() &&
                    d["machining_targets"] != web &&
                    std::abs(volume() -
                             (400000 - 90 * M_PI * std::sqrt(1.04))) < .02 &&
                    prop()["shared_interfaces"].toInt() == 2 && ref() == web,
                "oblique targeted cut " + hint());
          identity();
        };
        verifyHole();
        auto holeId = key(feature(3));
        mark("抑制斜孔还原三域工字梁，恢复后保存重开，核对特征和截面引用");
        featureCommand(3, "suppress");
        verify();
        featureCommand(3, "resume");
        verifyHole();
        reload("oblique");
        check(key(feature(3)) == holeId, "machining id");
        verifyHole();
        qInfo("R18 PASS datum normal rollback dual depth flip selected cell "
              "shared interfaces suppress resume reload");
        mcpCheck();
        mcpWrite(id, 200, 4);
        mark("进入装配模块，创建独立实例。选择切分，预览超出范围的基准面");
        beginInstance();
        button("instanceIndependent");
        button("instanceOk");
        auto inst = [&] { return find_root_item("Assembly")->child(0); };
        check(inst() && params(inst())["independent"].toBool(),
              "beam instance");
        auto original = prop()["brep"];
        button("instancePartition");
        auto offset =
            qobject_cast<QDoubleSpinBox *>(formChild("instancePlaneOffset"));
        offset->setValue(300);
        button("previewInstanceCut");
        auto feedback = qobject_cast<QLabel *>(formChild("instanceFeedback"));
        check(feedback->text().contains("未贯穿") &&
                  !params(inst()).contains("instance_planes"),
              "assembly invalid plane " + feedback->text());
        mark("将实例 XY 基准面偏移改为 100 mm，预览六域，取消并检查源部件");
        offset->setValue(100);
        button("previewInstanceCut");
        check(feedback->text().contains("6 个体"),
              "instance preview " + feedback->text());
        button("instanceCancel");
        check(!params(inst()).contains("instance_planes") &&
                  prop()["brep"] == original,
              "preview leak");
        mark("再次预览并提交，构建装配，检查六个实体和三域源部件互不影响");
        button("instancePartition");
        qobject_cast<QDoubleSpinBox *>(formChild("instancePlaneOffset"))
            ->setValue(100);
        button("previewInstanceCut");
        button("instanceOk");
        button("instanceBuild");
        gmsh::vectorpair volumes;
        gmsh::model::getEntities(volumes, 3);
        check(volumes.size() == 6 &&
                  params(inst())["instance_planes"].toList().size() == 1 &&
                  prop()["brep"] == original && groups().size() == 3,
              "assembly split " + findChild<QLabel *>("assemblyHint")->text());
        auto instanceId = key(inst());
        mark("保存重开并再构建，核对实例标识、六个体和原切分面");
        reload("assembly-cut");
        module_tabs_->setCurrentIndex(5);
        wait(500);
        button("instanceBuild");
        gmsh::model::getEntities(volumes, 3);
        check(volumes.size() == 6 && key(inst()) == instanceId &&
                  groups().size() == 3,
              "assembly replay");
        qInfo("R18 PASS independent assembly partition preview cancel six "
              "volumes rebuild reload");
        mcpCheck();
        qInfo("part_ui_r06_beam PASS three cells matching facets suppression "
              "reload MCP");
      } else {
        auto count = [&](TopAbs_ShapeEnum type) {
          TopoDS_Shape shape;
          BRep_Builder builder;
          check(BRepTools::Read(shape,
                                prop()["brep"].toString().toUtf8().constData(),
                                builder),
                "read BREP");
          TopTools_IndexedMapOfShape objects;
          TopExp::MapShapes(shape, type, objects);
          return objects.Extent();
        };
        auto checkTopology = [&] {
          auto mapper = vtkPolyDataMapper::SafeDownCast(
              viewer_->part_edges_->GetMapper());
          check(mapper && viewer_->part_edges_->GetVisibility(),
                "missing topology");
          mapper->Update();
          check(mapper->GetInput()->GetNumberOfLines() == count(TopAbs_EDGE) &&
                    mapper->GetInput()->GetNumberOfVerts() > 0,
                "invisible imprint");
        };
        auto datumMenu = findChild<QAction *>("createDatum");
        check(datumMenu, "datum action");
        auto createDatum = [&](int i) {
          auto menu = findChild<QMenu *>("toolsMenu");
          menu->popup(mapToGlobal(QPoint(160, 40)));
          menu->setActiveAction(datumMenu);
          wait(550);
          click(menu, menu->actionGeometry(datumMenu).center());
          wait();
          choice("datumKind", i);
          if (i == 0)
            qobject_cast<QLineEdit *>(formChild("datumXYZ"))
                ->setText("12, 0, 20");
          if (i == 1)
            choice("datumPrincipal", 2);
          if (i == 2)
            qobject_cast<QDoubleSpinBox *>(formChild("datumDistance"))
                ->setValue(30);
          wait(620);
          button("datumCreate");
          check(find_root_item("Datums")->childCount() == i + 1,
                "create datum " + hint());
        };
        int edges = count(TopAbs_EDGE), faces = count(TopAbs_FACE);
        mark("工具 → 切分 → 边，选择直边和中点，创建后核对边数");
        choose(0, 1);
        pick(20, 30, 60);
        pick(50, 30, 60);
        check(!visible("createPartition") && hint().contains("端点"),
              "invalid endpoint");
        pick(0, 30, 60);
        commit(1, 1);
        check(count(TopAbs_EDGE) == edges + 1, "edge split");
        mark("面 → 两点间最短路径，选择右侧面，中键完成");
        view();
        choose(1, 0);
        pick(50, 10, 30);
        finishSelection();
        mark("选择上下边中点，预览并切分右侧面，保持单体");
        pick(50, 0, 60);
        pick(50, 0, 0);
        commit(2, 1);
        check(count(TopAbs_FACE) == faces + 1, "face split");
        checkTopology();
        mark("重开后核对同一平面上的路径仍可见。沿底边参数 0.25 切分");
        reload("imprints");
        checkTopology();
        int oldEdges = count(TopAbs_EDGE);
        view();
        choose(0, 0);
        pick(20, 30, 0);
        finishSelection();
        qobject_cast<QDoubleSpinBox *>(formChild("edgeParameter"))
            ->setValue(.25);
        commit(3, 1);
        check(count(TopAbs_EDGE) == oldEdges + 1, "parameter");
        mark("删除参数分边，保留中点分边和右侧面路径");
        featureCommand(3, "delete");
        check(!feature(3) && count(TopAbs_EDGE) == oldEdges, "delete edge");
        mark("垂直于直边，拾取侧棱和中点，提交后复核二分并删除本次切分");
        view();
        choose(2, 0);
        button("normalToEdge");
        pick(50, 30, 15);
        pick(50, 30, 30);
        commit(3, 2);
        featureCommand(3, "delete");
        check(groups().size() == 1, "delete plane");
        mark("创建坐标基准点 (12, 0, 20) 和 Z 向基准轴");
        createDatum(0);
        createDatum(1);
        mark("点和法向，依次选取已建基准点和轴，创建 Z = 20 mm 切面");
        view();
        choose(2, 0);
        button("pointNormal");
        button("pickDatum");
        button("pickDatum");
        commit(3, 2);
        check(params(feature(3))["point"].toList().value(2).toDouble() == 20 &&
                  params(feature(3))["normal"].toList().value(2).toDouble() ==
                      1,
              "datum normal");
        mark("删除本次切分，保留基准几何，返回未分区实体");
        featureCommand(3, "delete");
        check(groups().size() == 1, "delete datum plane");
        mark("垂直于边，拾取圆孔上缘和弧中点，按局部切线作法向");
        view();
        choose(2, 0);
        button("normalToEdge");
        pick(0, 10, 60);
        pick(-10, 0, 60);
        commit(3, 2);
        check(
            std::abs(
                std::abs(
                    params(feature(3))["normal"].toList().value(1).toDouble()) -
                1) < 1e-6 &&
                params(feature(3))["partition_method"] == "NormalToEdge",
            "curve tangent");
        mark("框选两体，中键完成。用三个非共线点定义第二张切面");
        view();
        choose(2, 0);
        selectAll();
        finishSelection();
        button("threePoints");
        pick(0, 30, 60);
        pick(0, -30, 60);
        pick(0, 30, 0);
        commit(4, 4);
        mark("工具 → 基准，创建距 XY 主平面 30 mm 的基准面");
        createDatum(2);
        mark("使用基准面，框选四个体，中键完成后选取基准并创建八域");
        view();
        choose(2, 1);
        selectAll();
        finishSelection();
        button("pickDatum");
        commit(5, 8);
        mark("重开工程并重新生成，核对边、面、体切分顺序与八个区域");
        auto before = groups();
        before.sort();
        reload("methods");
        check(find_root_item("Datums")->childCount() == 3 &&
                  params(feature(4))["partition_method"] == "ThreePoints" &&
                  params(feature(5))["partition_method"] == "DatumPlane",
              "saved datums and methods");
        featureCommand(5, "regenerate");
        auto after = groups();
        after.sort();
        check(before == after && after.size() == 8 &&
                  findChild<QLabel *>("rebuildNotice")->text().contains("成功"),
              "method replay " + hint());
        mcpCheck();
        checkTopology();
        mcpWrite(id, 60, 6);
        qInfo("part_ui_r06_method PASS edge face curved normal three datum "
              "multi reload MCP");
      }
      return;
    }
    const bool shellSets = shellCone || batchB == 36 || batchB == 37 || batchB == 38 || recut;
    if (polarAxes || datumPick || solidAxes || batchB == 8 || batchB == 9 || batchB == 16 || batchB == 33 || batchB == 34 || batchB == 35 || shellSets) {
      auto refresh = [&] {
        parts = find_root_item("Parts");
        features = find_root_item("Features");
        sketches = find_root_item("Sketches");
      };
      auto feature = [&](int i) {
        return find_root_item("Features")->child(i);
      };
      auto attrs = [&](int i) {
        check(feature(i),
              "missing feature " + QString::number(i) + " · " + hint());
        return params(feature(i));
      };
      auto notice = [&] {
        return findChild<QLabel *>("rebuildNotice")->text();
      };
      auto checkBounds = [&](double lo, double hi) {
        TopoDS_Shape shape;
        BRep_Builder builder;
        check(BRepTools::Read(shape,
                              prop()["brep"].toString().toUtf8().constData(),
                              builder),
              "read BREP");
        Bnd_Box box;
        BRepBndLib::AddOptimal(shape, box, false, false);
        check(std::abs(box.CornerMin().Z() - lo) < .0001 &&
                  std::abs(box.CornerMax().Z() - hi) < .0001,
              "unexpected Z bounds");
      };
      auto checkShellDisplay = [&](double top) {
        check(viewer_->actor_->GetVisibility(), "part not visible");
        viewer_->mapper_->Update();
        auto visible = viewer_->mapper_->GetInput();
        check(visible != nullptr, "no displayed mesh");
        double z = 0;
        for (vtkIdType cell = 0; cell < visible->GetNumberOfCells(); ++cell) {
          if (visible->GetCellType(cell) != VTK_TRIANGLE)
            continue;
          double box[6];
          visible->GetCellBounds(cell, box);
          z = std::max(z, box[5]);
        }
        check(std::abs(z - top) < .001, "shell filtered out of viewport");
      };
      auto verify = [&](int i, double expected, int cells = 1) {
        refresh();
        auto actual = volume();
        qInfo().noquote() << "R05 volume" << i
                          << QString::number(actual, 'f', 6) << "expected"
                          << QString::number(expected, 'f', 6) << hint()
                          << notice();
        check(features->childCount() == i + 1 &&
                  std::abs(actual - expected) < .005 &&
                  attrs(i)["mesh"] == prop()["mesh"] &&
                  QFileInfo::exists(prop()["mesh"].toString()) &&
                  QFileInfo::exists(prop()["brep"].toString()) &&
                  groups().size() == cells,
              "incorrect geometry " + hint() + " " + notice());
        check(!active_sketch_doc_ && !module_work_window_->isVisible(),
              "unexpected work window");
        wait(920);
      };
      auto number = [&](QString name, double x) {
        auto spin = qobject_cast<QDoubleSpinBox *>(formChild(name));
        check(spin && spin->isEnabled(), "missing spin " + name);
        spin->setValue(x);
        pointer = mapFromGlobal(spin->mapToGlobal(spin->rect().center()));
        wait(650);
      };
      auto secondEdit = [&](int i, auto modify) {
        bool matched = false;
        QTimer timer;
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, this, [&] {
          auto dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
          if (!dlg)
            return;
          matched =
              dlg->objectName() == "secondaryFeatureDialog" && modify(dlg);
          if (!matched) {
            dlg->reject();
            return;
          }
          auto b = dlg->findChild<QDialogButtonBox *>()->button(
              QDialogButtonBox::Ok);
          wait(950);
          click(b, b->rect().center());
        });
        timer.start(record ? 950 : 240);
        part_tree_->expandAll();
        openRow(key(feature(i)));
        wait(650);
        check(matched, "feature editing: " + hint());
      };
      auto axis = [&](int k) {
        choice("referenceAxis", k);
        button("useAxis");
        check(active_sketch_doc_ && viewer_->is_2d_mode() &&
                  !module_work_window_->isVisible(),
              "axis " + hint());
      };
      auto datum = [&](QString cmd, double z) {
        button(cmd);
        choice("supportPlane", 1);
        number("datumOffset", z);
        button("usePlane");
        axis(1);
      };
      auto circle = [&](int x, int radius) {
        tool("circle");
        coord(x, 0);
        coord(x + radius, 0);
      };
      auto reverseView = [&] {
        auto cam = viewer_->renderer_->GetActiveCamera();
        cam->SetPosition(-200, 145, 165);
        cam->SetFocalPoint(0, 0, 30);
        cam->SetViewUp(0, 0, 1);
        viewer_->renderer_->ResetCamera();
        viewer_->render_window_->Render();
        wait(720);
      };
      auto reload = [&](QString name) {
        auto path = dir + "/" + name + ".gmp.yaml";
        auto last = key(feature(features->childCount() - 1));
        check(save_project(path) && load_project(path), "save/reopen");
        refresh();
        check(last == key(feature(features->childCount() - 1)),
              "reopen changed feature id");
        model_tree_->setCurrentItem(part());
        part_tree_->expandAll();
        wait(1100);
      };
      auto location = [&](QString text) {
        auto edit = qobject_cast<QLineEdit *>(formChild("originCoordinates"));
        edit->setFocus();
        edit->setText(text);
        wait(680);
        button("confirmOrigin");
      };
      auto baseId = key(feature(0));
      auto tools = [&](QString name) {
        auto menu = findChild<QMenu *>("toolsMenu");
        auto action = findChild<QAction *>(name);
        check(action && action->isEnabled() && action->isVisible(), name);
        menu->popup(mapToGlobal(QPoint(160, 40)));
        menu->setActiveAction(action);
        wait(760);
        click(menu, menu->actionGeometry(action).center());
        wait(700);
      };
      auto enterPoint = [&](QString text) {
        auto input = qobject_cast<QLineEdit *>(formChild("csysCoordinates"));
        input->setFocus();
        input->setText(text);
        wait(650);
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(input, &enter);
        wait(680);
      };
      auto shellCsys = [&](int kind, QString name = {}, QStringList coordinates = {}) {
        model_tree_->setCurrentItem(part());
        module_tabs_->setCurrentIndex(1);
        wait(700);
        if (name.isEmpty()) {
          name = QStringList{"Local", "Bore", "Ball"}.at(kind);
          mark("工具 → 基准，三点定义 " + name + "，极轴沿部件 Y");
          coordinates = {"0,0,60", "1,0,60", "0,0,59"};
        }
        tools("createDatum");
        choice("datumKind", 4);
        qobject_cast<QLineEdit *>(formChild("datumName"))->setText(name);
        choice("datumSystem", kind);
        button("datumCreate");
        for (const auto &point : coordinates)
          enterPoint(point);
        auto rows = find_root_item("Datums");
        for (int i = 0; i < rows->childCount(); ++i)
          if (rows->child(i)->text(0) == name)
            return key(rows->child(i));
        check(false, "missing datum " + name + hint());
        return QString();
      };
      auto assignDatum = [&](const QString &id, int kind) {
        auto box = qobject_cast<QComboBox *>(formChild("materialCsys"));
        const int index = box->findData(id);
        check(index > 0, "no datum entry " + hint());
        choice("materialCsys", index);
        check(!formChild("materialDefinition")->isEnabled(), "inconsistent mode");
        if (kind == 1) {
          mark("尝试切向的轴二，核对提示及模型版本");
          const auto revision = model_session_.revision();
          button("materialNormal2");
          button("directionOk");
          wait(1200);
          check(hint().contains("法向") && model_session_.revision() == revision,
                "tangent axis " + hint());
        }
        mark(kind == 0 ? "绕轴三正转三十度，核对壳面三轴"
             : kind == 1 ? "绕径向轴正转三十度，查看各点投影"
                         : "绕球面径向轴负转三十度，确认方向");
        button(kind == 0 ? "materialNormal3" : "materialNormal1");
        number("materialAngle", kind == 2 ? -30 : 30);
        wait(850);
        button("directionOk");
        wait(1700);
        button("directionConfirm");
      };
      auto verifyDatum = [&](QString label, QString id, int kind, int count,
                             int expectedHits = -1) {
        mark("保存重开，对照输入文件与 MCP 逐点方向");
        reload(label);
        auto state = native_model_rpc("cae_session_get", {});
        auto result = native_model_rpc("cae_part_faces",
            {{"session_id", state["session_id"]}, {"project_uuid", state["project_uuid"]},
             {"part_id", key(part())}});
        auto system = QStringList{"RECTANGULAR", "CYLINDRICAL", "SPHERICAL"}.at(kind);
        QJsonArray output;
        int hitCount = 0;
        for (auto item : result["faces"].toArray()) {
          const auto face = item.toObject();
          if (!face.contains("shell_group"))
            continue;
          check(face["material_datum_id"] == id && face["material_coordinate_system"] == system &&
                    !face.contains("material_frame_feature_id") &&
                    face.contains("material_axis") == (kind == 0) &&
                    face["material_samples"].toArray().size() == (label == "Center" ? 4 : 5),
                "shell datum " + QString::fromUtf8(QJsonDocument(face).toJson()).left(460));
          if (expectedHits >= 0) {
            check(face["material_pole_contacts"].isArray() && !face.contains("material_error"),
                  "missing contact result");
            hitCount += face["material_pole_contacts"].toArray().size();
          }
          output.append(face);
        }
        if (expectedHits >= 0)
          check(hitCount == expectedHits, "wrong contact count " + QString::number(hitCount));
        check(output.size() == count, "wrong face count");
        QFile json(dir + "/" + label + ".json"), inp(dir + "/" + label + ".inp");
        check(json.open(QIODevice::WriteOnly) && inp.open(QIODevice::WriteOnly), "save evidence");
        json.write(QJsonDocument(output).toJson());
        module_tabs_->setCurrentIndex(2);
        wait(800);
        button("previewInput");
        auto text = qobject_cast<QPlainTextEdit *>(formChild("propertyInput"))->toPlainText();
        inp.write(text.toUtf8());
        check(text.count("*ORIENTATION, NAME=Ori_") == count &&
                  (!kind || text.count("SYSTEM=" + system) == count), text);
        wait(1750);
        button("previewClose");
        if (expectedHits >= 0)
          qInfo("E07BK PASS %s %d faces, %d contacts, INP and MCP after reload",
                qPrintable(label), count, hitCount);
        else
          qInfo("E07BJ PASS %s %d faces, five triads per face, INP and MCP after reload",
                qPrintable(system), count);
      };
      auto testPole = [&](QString name, QStringList coordinates, int expected,
                          const std::function<void()> &select) {
        int kind = name == "Center" ? 2 : 1;
        auto id = shellCsys(kind, name, coordinates);
        model_tree_->setCurrentItem(part());
        module_tabs_->setCurrentIndex(2);
        wait(750);
        mark(trimPoles ? "整组选中四个壳片，指定偏心基准"
                       : "选锥壳，指定基准和局部法向轴");
        button("materialOrientation");
        view();
        viewer_->renderer_->GetActiveCamera()->Zoom(1.5);
        viewer_->render_window_->Render();
        wait(650);
        select();
        auto box = qobject_cast<QComboBox *>(formChild("materialCsys"));
        check(box->findData(id) > 0, "no pole datum");
        choice("materialCsys", box->findData(id));
        button(name == "Generator" ? "materialNormal1" : "materialNormal3");
        number("materialAngle", 30);
        wait(800);
        const auto version = model_session_.revision();
        button("directionOk");
        mark(!expected ? "观察切槽空隙，没有极轴警告"
             : expected == 4 ? "四处重合线段分别标记，避开三个槽口"
                             : "检查折叠标记，其余三轴保留");
        wait(2100);
        auto window = formChild("directionConfirm")->window();
        auto warning = window->findChild<QLabel *>("materialPoleWarning");
        const auto text = warning && warning->isVisible() ? warning->text() : QString();
        check(version == model_session_.revision() &&
                  (!expected ? text.isEmpty() : text.contains(expected == 4
                      ? "极轴奇点 0 处，重合 4 段" : "极轴奇点 1 处，重合 0 段")),
              "unexpected pole preview " + text + hint());
        button("directionConfirm");
        verifyDatum(name, id, kind, trimPoles ? 4 : 1, expected);
      };
      if (polarAxes || datumPick || solidAxes) {
        auto field = [&](QString name, QString value) {
          qobject_cast<QLineEdit *>(formChild(name))->setText(value);
        };

        if (datumPick) {
          view();
          auto count = [&] { return find_root_item("Datums")->childCount(); };
          auto begin = [&](QString name, int type) {
            tools("createDatum");
            choice("datumKind", 4);
            field("datumName", name);
            choice("datumSystem", type);
            button("datumCreate");
          };
          const auto initial = model_session_.revision();
          mark("工具 → 基准，选择三点直角坐标系");
          begin("Corner", 0);
          check(hint().contains("原点"), "missing origin prompt");
          mark("回到定义框，保留名称和坐标系类型");
          button("opBack");
          check(qobject_cast<QLineEdit *>(formChild("datumName"))->text() == "Corner" &&
                    qobject_cast<QComboBox *>(formChild("datumSystem"))->currentIndex() == 0,
                "lost datum definition on back");
          wait(1050);
          button("datumCreate");
          wait(1050);
          mark("选择上角点为原点，拒绝重合的轴点");
          pick(50, 30, 60);
          check(hint().contains("X 轴"), "expected X " + hint());
          pick(50, 30, 60);
          check(hint().contains("重合") && count() == 0, "duplicate point");
          wait(1450);
          mark("点选边中点，再退回重选 X 方向");
          pick(0, 30, 60);
          check(hint().contains("XY 平面"), "midpoint not selected " + hint());
          wait(1200);
          button("opBack");
          check(hint().contains("X 轴"), "lost origin on back");
          pick(50, -30, 60);
          mark("第三点共线，改选下角点确定平面");
          pick(50, 0, 60);
          check(hint().contains("共线") && count() == 0 &&
                    model_session_.revision() == initial, "bad third point");
          wait(1400);
          pick(50, 30, 0);
          check(count() == 1 && model_session_.revision() == initial + 1,
                "corner creation " + hint());
          wait(1450);
          qInfo("E07BH PASS back, midpoint, duplicate and collinear retry, one commit");
          mark("选择柱面坐标系，输入部件内的原点");
          begin("Bore", 1);
          enterPoint("0,0,30");
          check(hint().contains("R 轴"), "expected radial axis " + hint());
          mark("输入径向点，留空回车接受当前方向");
          enterPoint("30,40,30");
          check(hint().contains("R–θ"), "cylindrical plane");
          enterPoint("");
          check(count() == 2, "cylindrical Enter " + hint());
          wait(1200);
          mark("选择球面坐标系，拾取上边中点");
          begin("Pole", 2);
          pick(0, -30, 60);
          check(hint().contains("R 轴"), "spherical midpoint " + hint());
          mark("改用竖直径向，回车接受临时方向");
          enterPoint("0,-30,70");
          enterPoint("");
          check(count() == 3, "spherical Enter " + hint());
          wait(1200);
          mark("输入新原点，直接回车采用全局方向");
          begin("Offset", 0);
          enterPoint("-32,10,20");
          enterPoint("");
          check(count() == 4, "accept global " + hint());
          wait(1300);
          mark("检验重名保护，修正后继续");
          const auto before = model_session_.revision();
          begin("Corner", 1);
          check(hint().contains("未使用"), "missing duplicate name check");
          wait(1200);
          field("datumName", "Test");
          button("datumCreate");
          mark("拒绝缺项坐标，改选已建柱面系原点");
          enterPoint("1,2");
          check(hint().contains("三个坐标"), "missing coordinate validation");
          wait(1100);
          pick(0, 0, 30);
          check(hint().contains("R 轴"), "existing datum origin " + hint());
          wait(1100);
          mark("退回改从列表选原点，按 Esc 取消");
          button("opBack");
          choice("partitionDatum", 0);
          button("pickDatum");
          check(hint().contains("R 轴"), "origin list");
          wait(1150);
          auto input = formChild("csysCoordinates");
          QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
          QApplication::sendEvent(input, &escape);
          wait(1050);
          check(count() == 4 && before == model_session_.revision() &&
                    !input->isVisible(), "Esc changed model");
          qInfo("E07BH PASS both Enter defaults, vertical R, named and viewport origins, Esc");
          auto readDatums = [&] {
            QJsonObject result;
            for (int i = 0; i < count(); ++i) {
              auto row = find_root_item("Datums")->child(i);
              auto d = rpcFields("Datums", key(row));
              check(d["type"] == "Csys" && d["owner_id"] == key(part()),
                    "datum owner");
              d["object_id"] = key(row);
              result[row->text(0)] = d;
            }
            return result;
          };
          mark("保存重开，核对四个基准与部件关联");
          const auto saved = readDatums();
          reload("systems");
          view();
          const auto current = readDatums();
          check(current == saved && current.size() == 4, "datum reload");
          QFile output(dir + "/systems.json");
          check(output.open(QIODevice::WriteOnly), "write datum receipt");
          output.write(QJsonDocument(current).toJson());
          wait(1600);
          qInfo("E07BH PASS MCP read four stable datum IDs and three basis types after reload");
          mcpCheck();
          qInfo("part_ui_e07_datum_pick PASS");
          return;
        }
        if (polarAxes) {
          for (int i : {1, 2}) {
            mark(i == 1 ? "建立倾斜极轴的柱面坐标系 Bore"
                        : "建立球心位于实体中心的球面系 Ball");
            tools("createDatum");
            choice("datumKind", 4);
            field("datumName", i == 1 ? "Bore" : "Ball");
            choice("datumSystem", i);
            button("datumCreate");
            enterPoint("0,0,30");
            if (i == 1) {
              enterPoint("3,4,30");
              enterPoint("0,0,31");
            } else
              enterPoint("");
            check(find_root_item("Datums")->childCount() == i, "polar datum " + hint());
          }
        } else {
          mark("工具 → 基准，选择三点直角坐标系");
          tools("createDatum");
          choice("datumKind", 4);
          field("datumName", "Grain");
          button("datumCreate");
          enterPoint("5,10,15");
          enterPoint("8,14,15");
          wait(1050);
          mark("共线三点不能确定平面，修正第三点");
          enterPoint("11,18,15");
          check(hint().contains("共线") && !find_root_item("Datums")->childCount(),
                "collinear datum " + hint());
          wait(1350);
          enterPoint("5,10,17");
          wait(1000);
        }
        auto datumId = key(find_root_item("Datums")->child(0));
        check(!datumId.isEmpty(), "missing datum");
        mark("创建钢材和均质实体截面");
        auto property = [&] {
          model_tree_->setCurrentItem(part());
          module_tabs_->setCurrentIndex(2);
          wait(580);
        };
        property();
        button("newMaterial");
        field("materialName", "Steel");
        field("elasticE", "210000");
        field("elasticNu", "0.3");
        wait(900);
        button("materialOk");
        button("newSection");
        field("sectionName", "Block");
        button("sectionContinue");
        wait(820);
        button("sectionOk");
        mark("拾取实体，中键完成截面指派");
        auto selectBody = [&] {
          view();
          pick(0, 0, 60);
          check(hint().contains("已选 1"), "solid pick " + hint());
          doneTool();
        };
        button("assignSection");
        selectBody();
        button("assignOk");
        auto sectionId = key(find_root_item("Sections")->child(0));
        auto group = groups().first();
        auto readAxes = [&] {
          auto state = native_model_rpc("cae_session_get", {});
          auto result = native_model_rpc(
              "cae_part_faces", {{"session_id", state["session_id"]},
                                 {"project_uuid", state["project_uuid"]},
                                 {"part_id", key(part())}});
          check(result["ok"].toBool() && result["face_count"].toInt() == 6,
                "solid faces");
          return result["cell_orientations"].toObject()[group].toObject();
        };
        auto write = [&](QString name, QByteArray bytes) {
          QFile file(dir + "/" + name);
          check(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(),
                "write " + name);
        };
        if (polarAxes) {
          // Exercise the installed stdio executable, including argument and
          // response forwarding through an isolated read-only desktop bridge.
          McpBridgeServer bridge;
          const auto token = core::ObjectId::generate().toString();
          bridge.set_auth_token(token);
          bridge.set_handler([this](const QString &method, const QJsonObject &params) {
            return handle_mcp_bridge_rpc(method, params);
          });
          check(bridge.start(0), "polar bridge start");
          QProcess process;
          auto env = QProcessEnvironment::systemEnvironment();
          env.insert("GMP_MCP_BRIDGE_TOKEN", token);
          process.setProcessEnvironment(env);
          process.start(QCoreApplication::applicationDirPath() + "/gmp_mcp",
                        {"--gui-bridge", QString("http://127.0.0.1:%1").arg(bridge.port())});
          check(process.waitForStarted(), "polar MCP launch");
          auto cleanup = qScopeGuard([&] {
            process.closeWriteChannel();
            if (!process.waitForFinished(3000))
              process.kill();
          });
          int sequence = 0;
          auto rpc = [&](QString method, QJsonObject params) {
            QJsonObject request{{"jsonrpc", "2.0"}, {"id", ++sequence},
                                {"method", method}, {"params", params}};
            process.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + "\n");
            QElapsedTimer timer;
            timer.start();
            while (process.state() == QProcess::Running && !process.canReadLine() &&
                   timer.elapsed() < 16000)
              qApp->processEvents(QEventLoop::AllEvents, 10);
            const auto reply = QJsonDocument::fromJson(process.readLine()).object();
            check(reply["id"] == sequence && reply["result"].isObject(), "polar stdio");
            return reply["result"].toObject();
          };
          rpc("initialize", {{"protocolVersion", "2025-03-26"}});
          auto call = [&](QString name, QJsonObject args) {
            auto reply = rpc("tools/call", {{"name", name}, {"arguments", args}});
            auto text = reply["content"].toArray().at(0).toObject()["text"].toString();
            auto result = QJsonDocument::fromJson(text.toUtf8()).object();
            check(result.contains("ok") &&
                      (result["ok"].toBool() || result["code"] == "FACE_QUERY_FAILED"),
                  "polar stdio " + name + " " + text.left(220));
            return result;
          };
          auto probe = [&](QString target, QJsonArray points) {
            auto state = call("cae_session_get", {});
            check(!state["write_enabled"].toBool(), "expected read-only bridge");
            return call(
                "cae_part_faces", {{"session_id", state["session_id"]},
                                   {"project_uuid", state["project_uuid"]},
                                   {"part_id", key(part())}, {"limit", 1},
                                   {"material_probe", QJsonObject{
                                       {"cell_group", target}, {"points", points}}}});
          };
          for (int type : {1, 2}) {
            bool cylinder = type == 1;
            const QString kind = cylinder ? "CYLINDRICAL" : "SPHERICAL";
            const auto reference = key(find_root_item("Datums")->child(type - 1));
            for (int axis : {1, 2, 3}) {
              const auto label = kind.toLower() + QString::number(axis);
              const int degrees = axis == 1 ? 30 : axis == 2 ? -45 : 90;
              mark(QString("选择%1系，绕局部轴 %2 旋转 %3°")
                       .arg(cylinder ? "柱面" : "球面").arg(axis).arg(degrees));
              property();
              button("materialOrientation");
              selectBody();
              auto list = qobject_cast<QComboBox *>(formChild("materialCsys"));
              choice("materialCsys", list->findData(reference));
              button("solidAxis" + QString::number(axis));
              number("materialAngle", degrees);
              wait(820);
              mark("核对四处三轴和极轴标记，确认后重开");
              button("directionOk");
              auto text = qobject_cast<QLabel *>(formChild("materialProjection"))->text();
              check(text.contains(kind) && text.contains("4 个有效点") &&
                        text.contains("1 个极轴奇点"), "polar preview " + text);
              wait(2450);
              button("directionConfirm");
              reload(label);
              auto revision = model_session_.revision();
              QJsonArray points{QJsonArray{0, 0, 30},
                                cylinder ? QJsonArray{8, -6, 30} : QJsonArray{0, 0, 42},
                                QJsonArray{12, 16, 42}, QJsonArray{-12, -16, 18},
                                QJsonArray{15, -5, 55}, QJsonArray{51, 0, 30},
                                QJsonArray{50, 0, 30}};
              auto response = probe(group, points);
              auto axes = response["cell_orientations"].toObject()[group].toObject();
              auto custom = axes["probe_samples"].toArray();
              check(response["ok"].toBool() && response["next_offset"].toInt() == 1 &&
                        axes["coordinate_system"] == kind && axes["datum_id"] == reference &&
                        axes["effective_section_id"] == sectionId &&
                        axes["rotation_axis"].toInt() == axis &&
                        axes["angle"].toDouble() == degrees &&
                        !axes.contains("direction_1") &&
                        axes["material_samples"].toArray().size() == 5 &&
                        custom.size() == points.size(),
                    "polar MCP " + QString::fromUtf8(QJsonDocument(response).toJson()).left(400));
              for (int i = 0; i < custom.size(); ++i) {
                auto sample = custom[i].toObject();
                check(sample["point"] == points[i] &&
                          (i >= 2 && i < 5
                               ? sample["direction_3"].toArray().size() == 3
                               : !sample.contains("direction_1") &&
                                     sample["material_error"].toString().contains(
                                         i < 2 ? "极轴" : "内部")),
                      "polar sample " + QString::number(i));
              }
              write(label + ".json", QJsonDocument(axes).toJson());
              property();
              button("previewInput");
              auto input = qobject_cast<QPlainTextEdit *>(formChild("propertyInput"))->toPlainText();
              check(input.contains("*ORIENTATION, NAME=SolidOri_1, SYSTEM=" + kind) &&
                        input.contains("*SOLID SECTION, ELSET=" + group +
                                       ", MATERIAL=Steel, ORIENTATION=SolidOri_1"),
                    "polar input " + input);
              write(label + ".inp", input.toUtf8());
              wait(1700);
              button("previewClose");
              check(model_session_.revision() == revision, "probe changed model");
              qInfo("E07BI PASS %s local axis %d, reload, 5 sites, 7 probes and INP",
                    qPrintable(kind), axis);
            }
            mark(cylinder ? "查询柱面材料方向，核对参考点与奇点"
                          : "查询球面材料方向，核对参考点与奇点");
            const auto version = model_session_.revision();
            const auto prior = console_->toPlainText().size();
            tools("propertyQueryAction");
            auto queries = qobject_cast<QListWidget *>(formChild("propertyQueries"));
            click(queries->viewport(), queries->visualItemRect(queries->item(1)).center());
            wait(800);
            selectBody();
            auto text = console_->toPlainText().mid(prior);
            check(text.contains(kind) && text.contains("4 个有效点") &&
                      text.contains("1 个极轴奇点") && text.contains("参考点"),
                  "polar query " + text);
            write(kind.toLower() + ".txt", text.toUtf8());
            wait(2350);
            button("opCancel");
            QJsonArray overLimit;
            for (int i = 0; i < 32; ++i)
              overLimit.append(QJsonArray{1, 2, 3});
            check(probe(group, overLimit)["ok"].toBool(), "32 probes");
            overLimit.append(QJsonArray{1, 2, 3});
            check(!probe(group, overLimit)["ok"].toBool() &&
                      !probe("unknown", {QJsonArray{1, 2, 3}})["ok"].toBool() &&
                      !probe(group, {QJsonArray{1, 2}})["ok"].toBool() &&
                      !probe(group, {QJsonArray{1, "two", 3}})["ok"].toBool() &&
                      model_session_.revision() == version,
                  "invalid probe accepted or mutated model");
            qInfo("E07BI PASS read-only stdio query, 32 probes accepted, overflow, bad group, length and type rejected");
          }
          mcpCheck();
          qInfo("part_ui_e07_polar_axes PASS");
          return;
        }
        for (int a : {0, 1, 2, 3}) {
          mark(a ? QString("选择 Grain，绕局部轴 %1 附加旋转").arg(a)
                 : "选全局坐标系，绕轴 3 正转九十度");
          property();
          button("materialOrientation");
          selectBody();
          choice("materialCsys", a ? 1 : 0);
          if (a)
            button("solidAxis" + QString::number(a));
          const double degrees = !a ? 90 : a == 2 ? -30 : 30;
          number("materialAngle", degrees);
          wait(780);
          mark("预览三轴，确认并保存重开");
          button("directionOk");
          check(qobject_cast<QLabel *>(formChild("materialProjection"))
                    ->text().contains(a ? "SYSTEM · Grain" : "GLOBAL"),
                "solid preview " + hint());
          wait(2100);
          button("directionConfirm");
          const auto label = "axis" + QString::number(a);
          reload(label);
          auto axes = readAxes();
          auto spec = rpcFields("Parts", key(part()))["solid_orientations"]
                          .toObject()[group].toObject();
          check(axes["effective_section_id"] == sectionId &&
                    axes["rotation_axis"].toInt() == (a ? a : 3) &&
                    axes["angle"].toDouble() == degrees &&
                    axes["datum_id"].toString() == (a ? datumId : QString()) &&
                    axes["direction_3"].toArray().size() == 3 &&
                    spec["datum_id"] == axes["datum_id"] &&
                    spec["rotation_axis"] == axes["rotation_axis"],
                "solid MCP " + QString::fromUtf8(QJsonDocument(axes).toJson()));
          write(label + ".json", QJsonDocument(axes).toJson());
          property();
          button("previewInput");
          auto input = qobject_cast<QPlainTextEdit *>(formChild("propertyInput"))
                           ->toPlainText();
          check(input.count("*ORIENTATION, NAME=SolidOri_1") == 1 &&
                    input.contains("*SOLID SECTION, ELSET=" + group +
                                   ", MATERIAL=Steel, ORIENTATION=SolidOri_1"),
                "solid input " + input);
          write(label + ".inp", input.toUtf8());
          wait(1400);
          button("previewClose");
          qInfo("E07BG PASS solid CSYS case %d reload MCP and INP", a);
        }
        mark("取消全局方向预览，保留 Grain 指派");
        const auto before = readAxes();
        const auto version = model_session_.revision();
        button("materialOrientation");
        selectBody();
        button("directionOk");
        wait(1250);
        button("opCancel");
        check(readAxes() == before, "cancel changed orientation");
        mark("工具 → 查询 → 材料方向");
        const auto prior = console_->toPlainText().size();
        tools("propertyQueryAction");
        auto queries = qobject_cast<QListWidget *>(formChild("propertyQueries"));
        click(queries->viewport(), queries->visualItemRect(queries->item(1)).center());
        wait(1000);
        mark("点选实体，核对三轴和消息区方向");
        selectBody();
        auto text = console_->toPlainText().mid(prior);
        check(text.contains("SYSTEM · Grain · 轴 3 · 30°") &&
                  text.contains("方向 1 (0.5196, 0.6928, 0.5000)"),
              "solid query " + text);
        wait(2300);
        button("opCancel");
        check(model_session_.revision() == version && readAxes() == before,
              "query changed model");
        qInfo("E07BG PASS cancel and material query preserve revision and triad");
        mark("测试副本断开基准引用，检查报错并恢复");
        QFile source(dir + "/axis3.gmp.yaml");
        check(source.open(QIODevice::ReadOnly), "read source");
        auto bytes = source.readAll();
        auto ref = ("datum_id: " + datumId).toUtf8();
        check(bytes.count(ref) == 1, "datum reference");
        bytes.replace(ref, "datum_id: missing-datum");
        write("stale.gmp.yaml", bytes);
        check(load_project(dir + "/stale.gmp.yaml"), "open stale");
        refresh();
        auto stale = readAxes();
        check(stale["material_error"].toString().contains("失效") &&
                  !stale.contains("direction_1"), "missing datum diagnostic");
        write("stale.json", QJsonDocument(stale).toJson());
        check(load_project(source.fileName()), "restore source");
        refresh();
        property();
        check(readAxes() == before, "restore axes");
        wait(1200);
        qInfo("E07BG PASS stale datum diagnostic and restored triad");
        mcpCheck();
        qInfo("part_ui_e07_solid_axes PASS");
        return;
      }
      if (batchB == 16 || batchB == 33 || batchB == 34 || batchB == 35 || shellSets) {
        auto shapeAction = [&](QString name, double z) {
          auto action = findChild<QAction *>(name);
          auto menu =
              action ? qobject_cast<QMenu *>(action->parent()) : nullptr;
          check(menu && !findChild<QTabWidget *>("partFeatureTabs"),
                "Shape " + name);
          menu->popup(mapToGlobal(QPoint(140, 60)));
          menu->setActiveAction(action);
          wait(900);
          click(menu, menu->actionGeometry(action).center());
          wait(560);
          if (batchB == 33 || batchB == 34 || batchB == 35 || shellSets) {
            choice("sketchOrigin", 1);
            pick(0,0,z);
            location("0, 0, 60");
            pick(50,0,z);
            check(active_sketch_doc_ && viewer_->is_2d_mode(), "missing sketch " + hint());
            return;
          }
          choice("supportPlane", 1);
          number("datumOffset", z);
          button("usePlane");
          axis(1);
        };
        auto originalPart = prop();
        auto undo = [&] {
          check(action_undo_->isEnabled(), "undo " + hint());
          action_undo_->trigger();
          refresh();
          TopoDS_Shape shape;
          BRep_Builder builder;
          check(BRepTools::Read(shape,
                                prop()["brep"].toString().toUtf8().constData(),
                                builder),
                "original BREP");
          GProp_GProps g;
          BRepGProp::VolumeProperties(shape, g);
          check(std::abs(g.Mass() - 360000) < .005 &&
                    prop()["mesh"] == originalPart["mesh"] &&
                    features->childCount() == 1 &&
                    sketches->childCount() == 1 && key(feature(0)) == baseId,
                "original part undo");
          wait(580);
        };
        if (batchB == 34 || batchB == 35 || shellSets) {
          auto drawAxis = [&] {
            tool("axis");
            coord(0,-20);
            coord(0,20);
          };
          auto turn = [&](bool cut) {
            button("sketchDone");
            button("includeTranslation");
            number("revolvePitch",12);
            if (cut) {
              number("profileValue",45);
              button("flipPitch");
            }
          };
          mark("在顶面选择旋转壳，设定原点和右侧直边");
          shapeAction("shellRevolve",60);
          mark(shellCone ? "画斜线，生成四分之一锥壳并保留内部边界"
                         : "画开放线段，沿轴前进三毫米并保留内部边界");
          drawAxis();
          tool("line");
          coord(shellCone ? 15 : 18,-3);
          coord(shellCone ? 21 : 18,3);
          doneTool();
          doneTool();
          if (shellCone)
            button("sketchDone");
          else
            turn(false);
          button("keepInternal");
          button("cutOk");
          verify(1,360000.);
          const auto group = prop()["shell_groups"].toString();
          const auto cell = groups();
          auto retained = [&](double area) {
            check(!group.isEmpty() && prop()["shell_groups"]==group && groups()==cell &&
                  std::abs(prop()["shell_area"].toDouble()-area)<.005,
                  "lost mixed areas or groups " + hint());
          };
          if (shellCone) {
            retained(54 * M_PI * std::sqrt(2.));
            QStringList systems;
            if (shellDatum)
              for (int k = 0; k < 3; ++k)
                systems << shellCsys(k);
            mark("创建钢材和均质壳截面，厚度一毫米");
            model_tree_->setCurrentItem(part());
            module_tabs_->setCurrentIndex(2);
            wait(700);
            auto field = [&](QString name, QString value) {
              qobject_cast<QLineEdit *>(formChild(name))->setText(value);
            };
            button("newMaterial");
            field("materialName", "Steel");
            field("elasticE", "210000");
            field("elasticNu", "0.3");
            wait(780);
            button("materialOk");
            button("newSection");
            field("sectionName", "Skin");
            choice("sectionCategory", 1);
            button("sectionContinue");
            field("sectionSize", "1");
            button("sectionOk");
            mark("选择锥面，指派壳截面");
            auto chooseCone = [&] {
              button("chooseSets");
              auto list = qobject_cast<QListWidget *>(formChild("regionSets"));
              auto hits = list->findItems(group, Qt::MatchExactly);
              check(hits.size() == 1, "cone group " + group);
              click(list->viewport(),
                    list->visualItemRect(hits.first()).center());
              wait(700);
              button("chooseSetOk");
            };
            button("assignSection");
            choice("regionTopology", 1);
            chooseCone();
            qobject_cast<QComboBox *>(formChild("assignChoice"))
                ->setCurrentText("Skin");
            button("assignOk");
            view();
            if (conePoles) {
              mark("建立偏心柱面系，让极轴穿过采样网格之间");
              testPole("Pierce", {"11.7,.37,60", "12.7,.37,60", "11.7,1.37,60"}, 1, chooseCone);
              mark("在锥壳中心采样点建立球面系");
              testPole("Center", {"12.72792206135786,0,72.72792206135786",
                                  "13.72792206135786,0,72.72792206135786",
                                  "12.72792206135786,0,71.72792206135786"}, 1, chooseCone);
              mcpCheck();
              qInfo("part_ui_e07_cone_poles PASS");
              return;
            }
            for (int a : {1, 2, 3}) {
              if (shellDatum)
                mark(QString("选择锥壳，指派%1基准").arg(
                    QStringList{"直角", "柱面", "球面"}.at(a - 1)));
              else
                mark(QString("选择旋转壳草图坐标系，法向轴 %1").arg(a));
              model_tree_->setCurrentItem(part());
              module_tabs_->setCurrentIndex(2);
              wait(550);
              button("materialOrientation");
              view();
              viewer_->renderer_->GetActiveCamera()->Zoom(1.5);
              viewer_->render_window_->Render();
              chooseCone();
              if (shellDatum) {
                if (a > 1)
                  check(qobject_cast<QComboBox *>(formChild("materialCsys"))->currentData() ==
                            systems.at(a - 2), "lost saved datum");
                assignDatum(systems.at(a - 1), a - 1);
                verifyDatum("cone" + QString::number(a), systems.at(a - 1), a - 1, 1);
                continue;
              }
              choice("materialCsys", 1);
              button("materialNormal" + QString::number(a));
              number("materialAngle", a == 2 ? -30 : 30);
              mark(QString("查看曲面五处三轴，确认并重开第 %1 次指派").arg(a));
              button("directionOk");
              check(qobject_cast<QLabel *>(formChild("materialProjection"))
                        ->text()
                        .contains("曲面参考点"),
                    "no cone projection " + hint());
              wait(1700);
              button("directionConfirm");
              const auto label = "cone" + QString::number(a);
              reload(label);
              auto state = native_model_rpc("cae_session_get", {});
              auto result = native_model_rpc(
                  "cae_part_faces", {{"session_id", state["session_id"]},
                                     {"project_uuid", state["project_uuid"]},
                                     {"part_id", key(part())}});
              QJsonObject cone;
              for (auto item : result["faces"].toArray())
                if (item.toObject()["shell_group"] == group)
                  cone = item.toObject();
              check(cone["material_frame_feature_id"] == key(feature(1)) &&
                        cone["material_samples"].toArray().size() == 5 &&
                        cone["material_normal_axis"].toInt() == a &&
                        cone["material_angle"].toDouble() ==
                            (a == 2 ? -30. : 30.),
                    "cone MCP " +
                        QString::fromUtf8(QJsonDocument(result).toJson())
                            .left(300));
              QFile file(dir + "/" + label + ".json");
              check(file.open(QIODevice::WriteOnly), "write cone");
              file.write(QJsonDocument(cone).toJson());
              qInfo("E07BF PASS conical sketch basis normal %d, five sample "
                    "triads after reload",
                    a);
            }
            mark("在测试副本中断开坐标系引用，核对诊断后恢复");
            QFile original(dir + "/cone3.gmp.yaml"),
                broken(dir + "/stale.gmp.yaml");
            check(original.open(QIODevice::ReadOnly) &&
                      broken.open(QIODevice::WriteOnly),
                  "test copy");
            auto bytes = original.readAll();
            const auto link = (group + ": " + (shellDatum ? systems.last() : key(feature(1)))).toUtf8();
            check(bytes.count(link) == 1, "missing source binding");
            bytes.replace(link, (group + ": missing-feature").toUtf8());
            check(broken.write(bytes) == bytes.size(), "stale copy");
            broken.close();
            original.close();
            check(load_project(broken.fileName()), "read test copy");
            refresh();
            auto state = native_model_rpc("cae_session_get", {});
            auto allFaces = native_model_rpc(
                "cae_part_faces", {{"session_id", state["session_id"]},
                                   {"project_uuid", state["project_uuid"]},
                                   {"part_id", key(part())}});
            int errors = 0, solidFaces = 0;
            for (auto value : allFaces["faces"].toArray()) {
              auto face = value.toObject();
              if (face["shell_group"] == group) {
                check(face["material_error"].toString().contains("失效") &&
                          !face.contains("material_samples"),
                      "missing stale diagnostic");
                ++errors;
              } else if (!face["cell_groups"].toArray().isEmpty() &&
                         !face.contains("material_error"))
                ++solidFaces;
            }
            check(allFaces["ok"].toBool() && errors == 1 && solidFaces == 6,
                  "diagnostic affected solid faces " +
                      QString::number(solidFaces));
            check(load_project(original.fileName()), "restore cone");
            refresh();
            model_tree_->setCurrentItem(part());
            module_tabs_->setCurrentIndex(2);
            wait(1300);
            if (shellDatum) {
              qInfo("E07BJ PASS stale datum isolated from six solid faces and source restored");
              mcpCheck();
              qInfo("part_ui_e07_shell_datum PASS");
              return;
            }
            qInfo("E07BF PASS broken copy one material_error, six intact solid "
                  "faces, restored source");
            mcpCheck();
            qInfo("part_ui_e07_shell_cone PASS");
            return;
          }
          retained(54*M_PI);
          if (batchB == 35 || shellSets) {
            auto slot = [&](double from, double to) {
              view();
              shapeAction("cutExtrude",60);
              tool("rect");
              coord(-2, from);
              coord(20, to);
              button("sketchDone");
              number("cutDepth",24);
              button("cutFlip");
              wait(1400);
            };
            auto verifyMembers = [&](int count, double area) {
              retained(area);
              auto keys = prop()["shell_face_groups"].toString().split(' ', Qt::SkipEmptyParts);
              check(keys.size() == count && keys.count(group) == count,
                    "lost split group members " + hint());
              int matches = 0;
              for (const auto &entry : mesh_snapshot_.groups) {
                if (entry.name != group) continue;
                check(entry.dim == 2 && entry.entity_count == count && entry.element_count > count,
                      "partial shell mesh");
                ++matches;
              }
              check(matches == 1, "duplicate or missing shell group");
              qInfo("E07AX desktop faces %d area %.8f", count, prop()["shell_area"].toDouble());
            };
            mark("形状 → 切削 → 拉伸，选顶面并绘制第一条窄槽");
            slot(.5,1.);
            mark("深度二十四毫米，翻转朝外，确认后查看同一面组的两片壳");
            button("cutOk");
            verify(2,360000.);
            verifyMembers(2,49.5*M_PI);
            viewer_->orbit_camera(26,26,1.5);
            wait(2900);
            mark("重新选面并绘制第二条平行窄槽");
            slot(1.5,2.);
            mark("确认第二次切削，三片壳共用原组，体积不变");
            button("cutOk");
            verify(3,360000.);
            verifyMembers(3,45*M_PI);
            viewer_->orbit_camera(27,29,1.5);
            wait(2500);
            if (shellSets) {
              mark("切换装配，创建包含三片壳的独立实例");
              beginInstance();
              button("instanceIndependent");
              button("instanceOk");
              check(instances()->childCount()==1,"missing split instance");
              const auto member = key(instances()->child(0));
              wait(1800);
              mark("创建几何集，选择实例，命名为 ShellSlots");
              button("instanceSet");
              click(surface,assemblyPoint(30,10,60));
              wait(650);
              doneTool();
              qobject_cast<QLineEdit *>(formChild("instanceSetName"))->setText("ShellSlots");
              wait(1300);
              mark("切换到局部区域，筛选面，核对三片共用一行");
              button("instanceLocal");
              auto list=qobject_cast<QListWidget *>(formChild("instanceRegions"));
              check(list && list->count()==2 &&
                    list->item(1)->toolTip().contains("3 片壳面"),"missing shell group row");
              choice("instanceRegionFilter",2);
              check(list->item(0)->isHidden() && !list->item(1)->isHidden(), "filter failed");
              wait(1550);
              mark("在视口点选开槽后的壳面，整组高亮后中键完成");
              const double r=18./std::sqrt(2.);
              click(surface,assemblyPoint(r,3.,60.+r));
              wait(2500);
              check(list->selectedItems().size()==1 &&
                    list->selectedItems().first()->data(Qt::UserRole+1).toString()==group,
                    "wrong grouped shell selection");
              doneTool();
              const auto owner=key(find_root_item("Selections")->child(0));
              auto verifySet = [&] {
                auto fields=rpcFields("Selections",owner);
                check(fields["group_dim"]==2 && fields["instance_regions"].toObject()[member].toArray()==QJsonArray{group},
                      "MCP set did not retain single group");
                button("instanceBuild");
                gmsh::vectorpair physical;
                gmsh::model::getPhysicalGroups(physical,2);
                int found=0;
                double total=0.;
                for (auto [dim,tag] : physical) {
                  std::string name;
                  gmsh::model::getPhysicalName(dim,tag,name);
                  if (name!="ShellSlots") continue;
                  ++found;
                  std::vector<int> ids;
                  gmsh::model::getEntitiesForPhysicalGroup(dim,tag,ids);
                  check(ids.size()==3,"incomplete mixed set");
                  for (int id : ids) {
                    double a;
                    gmsh::model::occ::getMass(2,id,a);
                    std::vector<int> up,down;
                    gmsh::model::getAdjacencies(2,id,up,down);
                    check(up.empty() && a>0,"solid boundary included");
                    total+=a;
                  }
                }
                qInfo("E03N assembly groups %d area %.9f",found,total);
                check(found==1 && std::abs(total-45*M_PI)<.005,
                      "wrong assembly group " + findChild<QLabel *>("assemblyHint")->text());
                wait(2200);
              };
              mark("生成装配，验证集合只含三片独立壳面");
              verifySet();
              if (batchB == 37 || batchB == 38 || recut) {
                const bool sections = batchB == 38 || recut;
                QString thick, thin, upperRegion;
                QSet<QString> pieceNames;
                if (sections) {
                  mark("切到属性，创建钢材，输入弹性模量和泊松比");
                  model_tree_->setCurrentItem(part());
                  module_tabs_->setCurrentIndex(2);
                  wait(620);
                  auto field = [&](QString name, QString value) {
                    qobject_cast<QLineEdit *>(formChild(name))->setText(value);
                  };
                  button("newMaterial");
                  field("materialName", "Steel");
                  field("elasticE", "210000");
                  field("elasticNu", "0.3");
                  wait(980);
                  button("materialOk");
                  auto section = [&](QString name, QString size) {
                    button("newSection");
                    field("sectionName", name);
                    choice("sectionCategory", 1);
                    wait(650);
                    button("sectionContinue");
                    field("sectionSize", size);
                    wait(900);
                    button("sectionOk");
                    auto rows = find_root_item("Sections");
                    return key(rows->child(rows->childCount() - 1));
                  };
                  mark("创建均质壳截面，分别设置一毫米和三毫米");
                  thin = section("Thin", "1");
                  thick = section("Thick", "3");
                  auto startAssign = [&] {
                    model_tree_->setCurrentItem(part());
                    module_tabs_->setCurrentIndex(2);
                    wait(500);
                    button("assignSection");
                    choice("regionTopology", 1);
                  };
                  mark("指派截面，筛选面，选择已有集合 ShellSlots");
                  startAssign();
                  button("chooseSets");
                  auto list =
                      qobject_cast<QListWidget *>(formChild("regionSets"));
                  auto hits = list->findItems("ShellSlots", Qt::MatchContains);
                  check(hits.size() == 1 && list->count() == 5,
                        "three pieces, source group and set");
                  click(list->viewport(),
                        list->visualItemRect(hits.first()).center());
                  wait(1200);
                  button("chooseSetOk");
                  auto assign = [&](QString name) {
                    auto box =
                        qobject_cast<QComboBox *>(formChild("assignChoice"));
                    box->setCurrentText(name);
                    check(box->currentText() == name, "missing shell section");
                    wait(1000);
                    button("assignOk");
                    wait(520);
                  };
                  mark("先给三片壳统一指派薄截面");
                  assign("Thin");
                  auto read = [&] {
                    return rpcFields("Parts",
                                     key(part()))["section_assignments"]
                        .toArray();
                  };
                  auto initial = read();
                  check(initial.size() == 3, "missing sibling section records");
                  QSet<QString> signatures;
                  for (auto i : initial) {
                    auto a = i.toObject();
                    check(a["section_id"] == thin &&
                              a["shell_group"] == group &&
                              a["shell_ref"].toString().contains("@shell:"),
                          "wrong shell owner");
                    signatures.insert(a["shell_ref"].toString());
                    pieceNames.insert(a["region"].toString());
                  }
                  check(pieceNames.size() == 3 && signatures.size() == 3,
                        "duplicate fragments");
                  mark("视口从整个面组切回部分壳面，只选上片，中键完成");
                  startAssign();
                  view();
                  viewer_->renderer_->GetActiveCamera()->Zoom(1.4);
                  viewer_->render_window_->Render();
                  wait(650);
                  choice("shellPickScope", 1);
                  pick(r, 3.2, 60. + r);
                  check(hint().contains("已选 3 个"),
                        "whole shell pick " + hint());
                  choice("shellPickScope", 0);
                  pick(r, 3.2, 60. + r);
                  check(hint().contains("已选 1 个"),
                        "partial shell pick " + hint());
                  doneTool();
                  mark("选择厚截面，检查仅上片增加覆盖记录");
                  assign("Thick");
                  auto all = read();
                  auto last = all.last().toObject();
                  upperRegion = last["region"].toString();
                  check(all.size() == 4 && last["section_id"] == thick &&
                            pieceNames.contains(upperRegion) &&
                            signatures.contains(last["shell_ref"].toString()),
                        "upper strip selection " + hint());
                  auto physical = [&] {
                    QVariantList groups;
                    assembly_instance_specs(&groups);
                    for (const auto &g : groups)
                      if (g.toMap()["name"] == upperRegion)
                        return g.toMap()["section_id"].toString();
                    return QString();
                  };
                  mark("打开指派管理器，查看重叠与生效顺序");
                  button("sectionManager");
                  auto table = [&] {
                    return qobject_cast<QTableWidget *>(
                        formChild("assignmentTable"));
                  };
                  auto toggle = [&](int row = 3) {
                    auto t = table();
                    auto item = t->item(row, 4);
                    t->scrollToItem(item);
                    wait(780);
                    click(t->viewport(), t->visualItemRect(item).center());
                    wait(850);
                  };
                  check(table()->rowCount() == 5 &&
                            table()->item(3, 3)->text() == "重叠 · 生效" &&
                            physical() == thick,
                        "missing overlap");
                  wait(930);
                  if (missingMixed) {
                    record = qEnvironmentVariableIsSet("GMP_PART_RECORD");
                    if (record) {
                      vertical_split_->setSizes({height() - 205, 170});
                      main_split_->setSizes({246, width() - 246, 0});
                      recordTourWindow(this, recorder, clock, pointer, clip);
                    }
                    mark("抑制上片的厚截面，保留先前的薄截面");
                    wait(1050);
                    toggle();
                    check(physical() == thin, "covered region not restored");
                    button("managerClose");
                    model_tree_->setCurrentItem(part());
                    module_tabs_->setCurrentIndex(2);
                    wait(410);
                    view();
                    const auto cells = groups();
                    check(!cells.empty(), "no solids");
                    mark("查询整个部件，只有实体缺少截面");
                    auto report = queryMissing(cells.size(), "solids");
                    for (const auto &piece : pieceNames)
                      check(!report.contains(piece), "false positive after fallback");
                    button("missingOkCancel");
                    mark("抑制一片壳的基础指派，检查其余两片");
                    button("sectionManager");
                    toggle(0);
                    check(table()->item(0, 3)->text() == "已抑制", "base not suppressed");
                    button("managerClose");
                    model_tree_->setCurrentItem(part());
                    module_tabs_->setCurrentIndex(2);
                    wait(410);
                    auto face = initial.first().toObject();
                    auto missing = face["region"].toString();
                    mark("查询缺失区域，同时高亮实体和一片壳");
                    report = queryMissing(cells.size() + 1, "mixed");
                    for (const auto &piece : pieceNames)
                      check(report.contains(piece) == (piece == missing), "wrong piece " + report);
                    for (const auto &cell : cells)
                      check(report.contains(cell), "missing solid " + report);
                    mark("命名为 Repair，保存同一部件的体域和面域");
                    button("saveMissingSet");
                    field("missingSetName", "Repair");
                    wait(1250);
                    auto sets = [&] { return find_root_item("Selections"); };
                    auto old = sets()->childCount();
                    const auto ownerId = key(part());
                    button("missingOk");
                    check(sets()->childCount() == old + 1, "set not saved " + hint());
                    auto id = key(sets()->child(old));
                    auto saved = rpcFields("Selections", id);
                    auto byDim = saved["part_regions"].toObject();
                    check(saved["part_id"] == ownerId && saved["type"] == "PartSet" &&
                              byDim.size() == 2 && byDim["3"].toArray() == QJsonArray::fromStringList(cells) &&
                              byDim["2"].toArray() == QJsonArray{face["shell_ref"].toString()},
                          "bad mixed set " + QString::fromUtf8(QJsonDocument(saved).toJson()));
                    mark("保存重开，用 MCP 核对部件和壳片引用");
                    reload("repair");
                    check(key(part()) == ownerId && saved == rpcFields("Selections", id),
                          "reopened set changed");
                    module_tabs_->setCurrentIndex(2);
                    wait(650);
                    mark("指派截面，选择 Repair 中的面域");
                    startAssign();
                    chooseMissing("Repair · 部件集合 · 仅面", 1);
                    assign("Thick");
                    auto repaired = read();
                    check(repaired.size() == 5 && repaired.last().toObject()["region"] == missing &&
                              repaired.last().toObject()["section_id"] == thick, "wrong face assigned");
                    model_tree_->setCurrentItem(part());
                    module_tabs_->setCurrentIndex(2);
                    wait(410);
                    mark("复查缺失区域，壳片已修复");
                    auto rep = queryMissing(cells.size(), "remaining");
                    check(!rep.contains(missing), "face still missing");
                    button("missingOk");
                    mark("创建实体截面，指定钢材");
                    button("newSection");
                    field("sectionName", "Core");
                    choice("sectionCategory", 0);
                    wait(620);
                    button("sectionContinue");
                    wait(860);
                    button("sectionOk");
                    model_tree_->setCurrentItem(part());
                    module_tabs_->setCurrentIndex(2);
                    wait(410);
                    mark("切换到体域，用同一集合指派实体截面");
                    button("assignSection");
                    choice("regionTopology", 0);
                    chooseMissing("Repair · 部件集合 · 仅体", cells.size());
                    assign("Core");
                    mark("保存重开，核对全部截面和原始集合");
                    reload("repaired");
                    module_tabs_->setCurrentIndex(2);
                    wait(750);
                    auto finalRows = read();
                    check(finalRows.size() == 5 + cells.size() && saved == rpcFields("Selections", id),
                          "snapshot or assignment lost");
                    for (int n = 5; n < finalRows.size(); ++n) {
                      auto row = finalRows.at(n).toObject();
                      check(row["section"] == "Core" && row["region"] == cells.at(n-5),
                            "wrong solid");
                    }
                    queryMissing(0, "repaired");
                    qInfo("E07BM PASS fallback, suppression, mixed snapshot, MCP, repair by dimension, reload");
                    mark("载入独立网格示例，两个体域均未指派");
                    QFile mesh(dir + "/two-tetra.msh");
                    check(mesh.open(QIODevice::WriteOnly), "orphan fixture");
                    mesh.write("$MeshFormat\n2.2 0 8\n$EndMeshFormat\n"
                               "$PhysicalNames\n2\n3 1 \"Left\"\n3 2 \"Right\"\n$EndPhysicalNames\n"
                               "$Nodes\n8\n1 0 0 0\n2 1 0 0\n3 0 1 0\n4 0 0 1\n"
                               "5 2 0 0\n6 3 0 0\n7 2 1 0\n8 2 0 1\n$EndNodes\n"
                               "$Elements\n2\n1 4 2 1 1 1 2 3 4\n2 4 2 2 2 5 6 7 8\n$EndElements\n");
                    mesh.close();
                    auto orphanPart = add_child_item(find_root_item("Parts"), "TwoTets", "Parts",
                        {{"type", "OrphanMesh"}, {"region_dim", 3},
                         {"mesh", mesh.fileName()}, {"cell_groups", "Left Right"}});
                    check(orphanPart, "missing orphan fixture");
                    auto orphanId = key(orphanPart);
                    model_tree_->setCurrentItem(orphanPart);
                    module_tabs_->setCurrentIndex(2);
                    view();
                    wait(1300);
                    mark("查询两个独立体域，核对网格高亮");
                    auto renderer = viewer_->renderer_;
                    auto initialActors = renderer->GetActors()->GetNumberOfItems();
                    auto offset = vtkMapper::GetResolveCoincidentTopology();
                    auto msg = queryMissing(2, "orphan");
                    auto actors = renderer->GetActors();
                    check(msg.contains("Left, Right") && actors->GetNumberOfItems() == initialActors + 1,
                          "orphan highlight " + msg);
                    auto actor = actors->GetLastActor();
                    auto mapper = vtkDataSetMapper::SafeDownCast(actor->GetMapper());
                    check(mapper && mapper->GetInput() && mapper->GetInput()->GetNumberOfCells() == 2 &&
                              actor->GetVisibility() && !actor->GetPickable(), "wrong highlighted cells");
                    mark("保存网格集合，确认高亮已清除");
                    button("saveMissingSet");
                    field("missingSetName", "MeshRepair");
                    wait(1000);
                    button("missingOk");
                    wait(850);
                    check(renderer->GetActors()->GetNumberOfItems() == initialActors &&
                              vtkMapper::GetResolveCoincidentTopology() == offset, "stale mesh highlight");
                    auto meshSet = rpcFields("Selections", key(sets()->child(sets()->childCount()-1)));
                    check(meshSet["part_id"] == orphanId &&
                              meshSet["part_regions"].toObject()["3"].toArray() == QJsonArray{"Left", "Right"},
                          "mesh members");
                    qInfo("E07BM PASS two orphan cells, actor removed, mesh set and owner");
                    mcpCheck();
                    qInfo("part_ui_e07_missing_mixed PASS");
                    return;
                  }
                  mark("抑制厚截面，检查上片恢复薄截面");
                  toggle();
                  check(table()->item(3, 3)->text() == "已抑制" &&
                            physical() == thin,
                        "suppress did not reveal base");
                  mark("恢复厚截面，再次核对覆盖顺序");
                  toggle();
                  check(physical() == thick && read() == all,
                        "resume lost section");
                  button("managerClose");
                  mark("预览属性关键字，核对三个不同的面域和厚度");
                  button("previewInput");
                  auto text =
                      qobject_cast<QPlainTextEdit *>(formChild("propertyInput"))
                          ->toPlainText();
                  check(text.count("*SHELL SECTION") == 3,
                        "section count " + text);
                  for (const auto &piece : pieceNames)
                    check(text.contains("*SHELL SECTION, ELSET=" + piece +
                                        ", MATERIAL=Steel\n" +
                                        (piece == upperRegion ? "3" : "1")),
                          "wrong thickness " + text);
                  wait(2200);
                  button("previewClose");
                  mark("保存重开，回读四条指派、三个壳片和两个截面");
                  reload("sections");
                  check(read() == all && physical() == thick,
                        "lost source section links");
                  for (const auto &piece : pieceNames)
                    check(mesh_snapshot_.has_group(piece, 2),
                          "missing source mesh group " + piece);
                  qInfo("E07AY PASS source 3 aliases, 4 assignments, suppress, "
                        "resume, thickness 1/1/3, reopen, MCP");
                  if (recut) {
                    record = !shellSupport && !shellHistory && !shellMerge && qEnvironmentVariableIsSet("GMP_PART_RECORD");
                    if (record) {
                      vertical_split_->setSizes({height() - 110, 80});
                      main_split_->setSizes({246, width() - 246, 0});
                      recordTourWindow(this, recorder, clock, pointer, clip);
                    }
                    mark("重开双槽部件，确认上片的厚截面覆盖薄截面");
                    module_tabs_->setCurrentIndex(2);
                    wait(500);
                    button("sectionManager");
                    check(table()->item(3, 3)->text() == "重叠 · 生效",
                          "initial section winner");
                    wait(1700);
                    button("managerClose");
                    mark("仅选上片，把材料方向设为正 Y，附加旋转十五度");
                    auto orientUpper = [&](double angle) {
                      button("materialOrientation");
                      view();
                      viewer_->renderer_->GetActiveCamera()->Zoom(1.4);
                      viewer_->render_window_->Render();
                      wait(500);
                      pick(r, 3.2, 60. + r);
                      doneTool();
                      choice("materialDefinition", 1);
                      field("beamDirection", "0,1,0");
                      number("materialAngle", angle);
                      button("directionOk");
                      wait(1400);
                      button("directionConfirm");
                    };
                    orientUpper(15);
                    auto axes = [&](const QSet<QString> &regions) {
                      auto source = rpcFields("Parts", key(part()));
                      auto vectors = source["material_axes"].toObject();
                      auto angles = source["material_angles"].toObject();
                      check(vectors.size() == regions.size() &&
                                angles.size() == regions.size(),
                            "material orientation count");
                      for (const auto &name : regions)
                        check(vectors[name].toArray() == QJsonArray{0, 1, 0} &&
                                  angles[name].toVariant().toDouble() == 15.,
                              "wrong material direction on " + name);
                      qInfo("E07AZ material Y, axis 3 rotation 15, regions %d",
                            int(regions.size()));
                    };
                    axes({upperRegion});
                    mark("暂时抑制厚截面，再切分时保留抑制状态");
                    button("sectionManager");
                    wait(700);
                    toggle();
                    button("managerClose");
                    auto beforeCut = read();
                    auto block = [&](QString section) {
                      return rpcFields("Sections", section)["block"]
                          .toString()
                          .split(' ', Qt::SkipEmptyParts);
                    };
                    const auto priorThin = block(thin),
                               priorThick = block(thick);
                    check(beforeCut.last().toObject()["suppressed"].toBool() &&
                              priorThick.empty(),
                          "suppression did not remove section block");
                    auto migrated = [&](bool off) {
                      auto entries = read();
                      check(entries.size() == 6,
                            "expected six records, received " +
                                QString::number(entries.size()));
                      QSet<QString> current, children;
                      for (int i = 0; i < entries.size(); ++i) {
                        auto a = entries[i].toObject();
                        auto name = a["region"].toString();
                        check(name != upperRegion &&
                                  a["shell_group"] == group &&
                                  a["section_id"] == (i < 4 ? thin : thick) &&
                                  a["suppressed"].toBool() == (i >= 4 && off) &&
                                  a["shell_ref"].toString().contains("@shell:"),
                              "recut assignment order");
                        if (i < 4)
                          current.insert(name);
                        else
                          children.insert(name);
                      }
                      auto unchanged = pieceNames - QSet<QString>{upperRegion};
                      check(current.size() == 4 && children.size() == 2 &&
                                current - children == unchanged &&
                                !unchanged.intersects(children),
                            "unrelated sibling changed");
                      auto thinBlocks = block(thin), thickBlocks = block(thick);
                      check(QSet<QString>(thinBlocks.begin(),
                                          thinBlocks.end()) == current &&
                                QSet<QString>(thickBlocks.begin(),
                                              thickBlocks.end()) ==
                                    (off ? QSet<QString>{} : children),
                            "section block migration");
                      for (const auto &id : current)
                        check(mesh_snapshot_.has_group(id, 2),
                              "missing child mesh");
                      check(!mesh_snapshot_.has_group(upperRegion, 2),
                            "old region still in mesh");
                      axes(children);
                      qInfo("E07AZ assignments 6, four regions, two siblings "
                            "unchanged, two child records suppressed %d",
                            int(off));
                      return children;
                    };
                    mark("切回部件，选顶面与右侧定向边，绘制第三条槽");
                    module_tabs_->setCurrentIndex(1);
                    wait(600);
                    slot(2.25, 2.75);
                    mark("切削后检查四片壳面，原面组和实体体积不变");
                    button("cutOk");
                    verify(4, 360000.);
                    verifyMembers(4, 40.5 * M_PI);
                    auto fromGUI = migrated(true);
                    viewer_->orbit_camera(26, 26, 1.5);
                    wait(2500);
                    mark("撤销第三条槽，核对原网格、四条指派和两条截面清单");
                    check(action_undo_->isEnabled(), "recut undo unavailable");
                    action_undo_->trigger();
                    refresh();
                    verify(3, 360000.);
                    verifyMembers(3, 45 * M_PI);
                    check(read() == beforeCut && block(thin) == priorThin &&
                              block(thick) == priorThick &&
                              mesh_snapshot_.has_group(upperRegion, 2),
                          "recut undo lost sections");
                    axes({upperRegion});
                    qInfo("E07AZ undo restored 4 records and both section "
                          "blocks");
                    mark("回到指派管理器恢复厚截面，准备由 MCP 重做切削");
                    module_tabs_->setCurrentIndex(2);
                    wait(700);
                    button("sectionManager");
                    toggle();
                    check(read() == all &&
                              block(thick) == QStringList{upperRegion},
                          "source resume");
                    button("managerClose");
                    module_tabs_->setCurrentIndex(1);
                    wait(900);
                    auto scope = [&] {
                      auto get = native_model_rpc("cae_session_get", {});
                      return QJsonObject{{"session_id", get["session_id"]},
                                         {"project_uuid", get["project_uuid"]},
                                         {"part_id", key(part())}};
                    };
                    auto faces = [&] {
                      return native_model_rpc("cae_part_faces",
                                              scope())["faces"]
                          .toArray();
                    };
                    mark("查询顶面和上片编号，先验证未允许拆分时整笔拒绝");
                    int topFace = 0;
                    for (auto it : faces()) {
                      auto p = it.toObject();
                      if (p["normal"].toArray() == QJsonArray{0, 0, 1} &&
                          !p["cell_groups"].toArray().empty())
                        topFace = p["face_id"].toInt();
                    }
                    check(topFace > 0 && !allow_model_writes_->isChecked() &&
                              !action_mcp_bridge_->isChecked(),
                          "isolated recut");
                    allow_model_writes_->trigger();
                    auto revoke = qScopeGuard(
                        [&] { allow_model_writes_->setChecked(false); });
                    auto revision = model_session_.revision();
                    auto cut = scope();
                    cut["expected_revision"] = revision;
                    cut["face_id"] = topFace;
                    cut["operation"] = "cut";
                    cut["end_condition"] = "blind";
                    cut["flip"] = true;
                    cut["origin"] = QJsonArray{0, 0, 60};
                    cut["depth"] = 24;
                    cut["entities"] = QJsonArray{QJsonObject{
                        {"type", "rectangle"},
                        {"points", QJsonArray{QJsonArray{-2, 2.25},
                                              QJsonArray{20, 2.75}}}}};
                    auto run = [&](QString request) {
                      cut["request_id"] = request;
                      auto out = native_model_rpc("cae_part_machine", cut);
                      refresh();
                      return out;
                    };
                    auto fail = run("recut-no");
                    check(fail["code"] == "MACHINING_FAILED" &&
                              fail["error"].toString().contains("壳面") &&
                              read() == all &&
                              revision == model_session_.revision(),
                          "recut refusal " + fail["error"].toString());
                    wait(1500);
                    mark("允许拆分并预演，一片对应两片，工程版本保持不变");
                    cut["allow_shell_split"] = true;
                    cut["dry_run"] = true;
                    auto preview = run("recut-preview");
                    auto delta = preview["shell_region_map"].toObject();
                    auto mapped = delta[upperRegion].toArray().toVariantList();
                    QSet<QString> targets;
                    for (auto target : mapped)
                      targets.insert(target.toString());
                    check(preview["ok"].toBool() && delta.size() == 1 &&
                              targets == fromGUI &&
                              preview["shell_regions"].toArray().size() == 4 &&
                              read() == all &&
                              model_session_.revision() == revision &&
                              block(thick) == QStringList{upperRegion},
                          "recut preflight mismatch " +
                              preview["error"].toString());
                    wait(1800);
                    mark(
                        "提交同一条槽，检查两片继承厚截面，另外两片仍为薄截面");
                    cut.remove("dry_run");
                    auto applied = run("recut-ok");
                    check(applied["ok"].toBool() &&
                              applied["shell_region_map"] == delta &&
                              applied["shell_regions"] ==
                                  preview["shell_regions"] &&
                              model_session_.revision() == revision + 1,
                          "commit mismatch " + applied["error"].toString());
                    check(run("recut-ok")["replayed"].toBool() &&
                              model_session_.revision() == revision + 1,
                          "MCP recut retried");
                    allow_model_writes_->setChecked(false);
                    verify(4, 360000.);
                    check(migrated(false) == fromGUI,
                          "MCP lost region identity");
                    qInfo("E07AZ MCP refusal, dry run, commit, request replay, "
                          "GUI mapping equal");
                    mark("查看六条指派，核对两对重叠记录各自的生效项");
                    module_tabs_->setCurrentIndex(2);
                    wait(740);
                    button("sectionManager");
                    check(table()->rowCount() == 7 &&
                              table()->item(4, 3)->text() == "重叠 · 生效" &&
                              table()->item(5, 3)->text() == "重叠 · 生效",
                          "recut manager state");
                    wait(1000);
                    auto t = table();
                    t->scrollToItem(t->item(5, 3),
                                    QAbstractItemView::PositionAtBottom);
                    wait(650);
                    for (int i : {4, 5})
                      check(t->viewport()->rect().contains(
                                t->visualItemRect(t->item(i, 3)).center()),
                            "effective row outside viewport");
                    wait(2200);
                    button("managerClose");
                    mark("预览四个面域的关键字，检查两处一毫米和两处三毫米");
                    button("previewInput");
                    auto input = qobject_cast<QPlainTextEdit *>(
                                     formChild("propertyInput"))
                                     ->toPlainText();
                    check(input.count("*SHELL SECTION") == 4 &&
                              !input.contains(upperRegion) &&
                              input.count("*ORIENTATION, NAME=Ori_") == 2 &&
                              input.count("3, 15\n") == 2 &&
                              input.count("MATERIAL=Steel, ORIENTATION=Ori_") ==
                                  2 &&
                              input.count("\n3\n") == 2 &&
                              input.count("MATERIAL=Steel\n1") == 2,
                          "recut keywords " + input);
                    wait(2400);
                    button("previewClose");
                    mark("保存重开，逐面回读区域、面积和生效截面编号");
                    reload("recut");
                    check(migrated(false) == fromGUI,
                          "reopen changed children");
                    QList<double> areas;
                    for (auto it : faces()) {
                      auto a = it.toObject();
                      if (a["shell_group"] != group)
                        continue;
                      auto name = a["shell_region"].toString();
                      check(!name.isEmpty() &&
                                a["effective_section_id"] ==
                                    (fromGUI.contains(name) ? thick : thin),
                            "wrong effective MCP section");
                      if (fromGUI.contains(name))
                        areas << a["area"].toDouble();
                    }
                    std::sort(areas.begin(), areas.end());
                    check(areas.size() == 2 &&
                              std::abs(areas.first() - 2.25 * M_PI) < .005 &&
                              std::abs(areas.last() - 15.75 * M_PI) < .005,
                          "child area mismatch");
                    qInfo("E07AZ child areas %.9f and %.9f", areas.first(),
                          areas.last());
                    if (shellSupport) {
                      record = qEnvironmentVariableIsSet("GMP_PART_RECORD");
                      if (record) {
                        vertical_split_->setSizes({height() - 110, 80});
                        main_split_->setSizes({246, width() - 246, 0});
                        recordTourWindow(this, recorder, clock, pointer, clip);
                      }
                      auto queryCurved = [&](bool moved, bool directions) {
                        const auto version = model_session_.revision();
                        const auto saved = rpcFields("Parts", key(part()));
                        const auto prior = console_->toPlainText().size();
                        mark(directions
                                 ? "工具 → 查询 → 材料方向，查看四个壳片"
                                 : "工具 → 查询 → 截面指派，核对覆盖顺序");
                        auto menu = findChild<QMenu *>("toolsMenu");
                        auto action =
                            findChild<QAction *>("propertyQueryAction");
                        check(action && action->isVisible() &&
                                  action->isEnabled(),
                              "property query unavailable");
                        menu->popup(mapToGlobal(QPoint(185, 42)));
                        menu->setActiveAction(action);
                        wait(900);
                        click(menu, menu->actionGeometry(action).center());
                        wait(950);
                        auto list = qobject_cast<QListWidget *>(
                            formChild("propertyQueries"));
                        click(
                            list->viewport(),
                            list->visualItemRect(list->item(directions ? 1 : 0))
                                .center());
                        wait(750);
                        if (!directions)
                          choice("regionTopology", 1);
                        choice("shellPickScope", 1);
                        view();
                        viewer_->renderer_->GetActiveCamera()->Zoom(
                            moved ? 1.22 : 1.4);
                        viewer_->render_window_->Render();
                        wait(650);
                        pick(moved ? 50. + r : r, 3.2,
                             moved ? 55. - r : 60. + r);
                        check(hint().contains("已选 4"),
                              "whole shell query " + hint());
                        mark(directions
                                 ? "中键完成，检查局部三轴、参考点和消息区"
                                 : "中键完成，检查两条薄壳指派被厚壳覆盖");
                        doneTool();
                        auto text = console_->toPlainText().mid(prior);
                        check(
                            text.count("▶ ") == 4 &&
                                (directions
                                     ? pieceDatum || trimPoles
                                           ? text.count("CYLINDRICAL") == 4 &&
                                                 text.count("5 点") == 4
                                           : text.count("SYSTEM") == 2 &&
                                           text.count("VECTOR") == 1 &&
                                           text.count("未指派材料方向") == 1 &&
                                           text.count("5 点") == 3 &&
                                           text.contains("法向轴 1") &&
                                           text.contains("法向轴 3")
                                     : text.count("Thin → Thick") == 2 &&
                                           text.count("Thin") == 4),
                            "property query " + text);
                        QFile report(dir +
                                     (directions
                                          ? (moved ? "/side.txt" : "/top.txt")
                                          : "/sections-query.txt"));
                        check(report.open(QIODevice::WriteOnly),
                              "query capture");
                        report.write(text.toUtf8());
                        wait(2600);
                        if (axisLabels) {
                          auto camera = viewer_->renderer_->GetActiveCamera();
                          captureAxes("near");
                          mark("缩小四片壳，核对密集轴号和极轴标记");
                          camera->Zoom(.72);
                          viewer_->render_window_->Render();
                          wait(2000);
                          captureAxes("far");
                          mark("旋转视角，核对引线与数字避让");
                          camera->Azimuth(26);
                          camera->Elevation(12);
                          viewer_->render_window_->Render();
                          wait(2100);
                          captureAxes("tilted");
                          mark("放大检查局部三轴，查询数据保持不变");
                          camera->Zoom(1.5);
                          viewer_->render_window_->Render();
                          wait(2100);
                          captureAxes("zoomed");
                        }
                        button("opCancel");
                        check(version == model_session_.revision() &&
                                  rpcFields("Parts", key(part())) == saved,
                              "query changed model");
                        qInfo("E07BF PASS read-only %s query, four pieces, %s",
                              directions ? "material" : "section",
                              moved ? "side" : "top");
                      };
                      if (trimPoles) {
                        auto selectPieces = [&] {
                          choice("shellPickScope", 1);
                          wait(650);
                          pick(r, 3.2, 60. + r);
                          check(hint().contains("已选 4"), "trimmed shell " + hint());
                          doneTool();
                        };
                        if (!axisLabels) {
                          mark("极轴通过第二条槽，交点已被切除");
                          testPole("Slot", {"11.7,1.737,60", "12.7,1.737,60",
                                            "11.7,2.737,60"}, 0, selectPieces);
                          mark("沿负 Y 移动半毫米，极轴落在保留的薄壳上");
                          testPole("Web", {"11.7,1.237,60", "12.7,1.237,60",
                                           "11.7,2.237,60"}, 1, selectPieces);
                        }
                        mark("改用沿柱壳母线的坐标系");
                        testPole("Generator", {"10.8,0,74.4", "11.8,0,74.4",
                                               "10.8,0,73.4"}, 4, selectPieces);
                        vertical_split_->setSizes({height() - 210, 176});
                        queryCurved(false, true);
                        check(console_->toPlainText().count("重合 1 段") >= 4, "query pole summary");
                        if (axisLabels) {
                          QJsonArray output;
                          for (auto item : faces())
                            if (item.toObject().contains("shell_group"))
                              output.append(item);
                          QFile json(dir + "/after.json");
                          check(json.open(QIODevice::WriteOnly), "after zoom");
                          json.write(QJsonDocument(output).toJson());
                          qInfo("E07BL PASS four camera positions, four regions, independent read");
                        }
                        mcpCheck();
                        qInfo("%s", axisLabels ? "part_ui_e07_axis_labels PASS"
                                               : "part_ui_e07_trim_poles PASS");
                        return;
                      }
                      if (pieceDatum) {
                        auto id = shellCsys(1);
                        module_tabs_->setCurrentIndex(2);
                        wait(850);
                        mark("切换整组选择，拾取四个独立壳片");
                        button("materialOrientation");
                        choice("shellPickScope", 1);
                        view();
                        viewer_->renderer_->GetActiveCamera()->Zoom(1.4);
                        viewer_->render_window_->Render();
                        wait(650);
                        pick(r, 3.2, 60. + r);
                        check(hint().contains("已选 4"), "piece selection " + hint());
                        doneTool();
                        assignDatum(id, 1);
                        verifyDatum("pieces", id, 1, 4);
                        vertical_split_->setSizes({height() - 185, 150});
                        queryCurved(false, true);
                        mark("上片改用草图坐标系，核对其余三片仍绑定柱面系");
                        button("materialOrientation");
                        choice("shellPickScope", 0);
                        view();
                        viewer_->renderer_->GetActiveCamera()->Zoom(1.4);
                        viewer_->render_window_->Render();
                        wait(600);
                        pick(r, 3.2, 60. + r);
                        doneTool();
                        auto box = qobject_cast<QComboBox *>(formChild("materialCsys"));
                        check(box->currentData() == id, "reopen datum");
                        choice("materialCsys", 1);
                        check(formChild("materialDefinition")->isEnabled(), "mode still locked");
                        button("materialNormal3");
                        number("materialAngle", -30);
                        button("directionOk");
                        wait(1500);
                        button("directionConfirm");
                        reload("override");
                        int kept = 0, replaced = 0;
                        for (auto item : faces()) {
                          const auto face = item.toObject();
                          if (!face.contains("shell_group"))
                            continue;
                          check(!face.contains("material_error") &&
                                    face["material_samples"].toArray().size() == 5,
                                "bad piece after override");
                          if (face["material_datum_id"] == id)
                            ++kept;
                          else if (face["material_frame_feature_id"] == key(feature(1)) &&
                                   !face.contains("material_datum_id"))
                            ++replaced;
                        }
                        check(kept == 3 && replaced == 1, "override leaked");
                        qInfo("E07BJ PASS one sketch override, three intact datum links");
                        mcpCheck();
                        qInfo("part_ui_e07_piece_datum PASS");
                        return;
                      }
                      auto checkCurved = [&](bool moved) {
                        const auto data = rpcFields("Parts", key(part()));
                        auto links = data["material_frames"].toObject();
                        auto axes = data["material_normal_axes"].toObject();
                        check(axes.size() == 2 && links.size() == 2,
                              "missing sketch reference");
                        QJsonArray output;
                        int count = 0;
                        for (auto value : faces()) {
                          auto face = value.toObject();
                          if (face["shell_group"] != group)
                            continue;
                          output.append(face);
                          auto name = face["shell_region"].toString();
                          const auto area = face["area"].toDouble() / M_PI;
                          if (std::abs(area - 4.5) < .005) {
                            check(!face.contains("material_samples") &&
                                      !face.contains("material_axis"),
                                  "unassigned sampled");
                            continue;
                          }
                          int a = std::abs(area - 18) < .005      ? 1
                                  : std::abs(area - 15.75) < .005 ? 3
                                                                  : 0;
                          if (a) {
                            check(axes.take(name).toInt() == a &&
                                      links.take(name) == key(feature(1)) &&
                                      face["material_frame_feature_id"] ==
                                          key(feature(1)) &&
                                      face["material_normal_axis"].toInt() ==
                                          a &&
                                      face["material_angle"].toDouble() ==
                                          (a == 1 ? 30. : -30.),
                                  "wrong curved direction assignment");
                          }
                          const auto samples =
                              face["material_samples"].toArray();
                          check(samples.size() == 5 &&
                                    !face.contains("material_direction_1"),
                                "curved sites " +
                                    QString::fromUtf8(
                                        QJsonDocument(face).toJson()));
                          for (auto sample : samples) {
                            auto site = sample.toObject();
                            for (auto field :
                                 {"normal", "direction_1", "direction_2"}) {
                              auto vec = site[field].toArray();
                              double length = 0;
                              for (auto x : vec)
                                length += x.toDouble() * x.toDouble();
                              check(vec.size() == 3 &&
                                        std::abs(length - 1) < 1.e-7,
                                    "non-unit sample");
                            }
                            ++count;
                          }
                        }
                        check(axes.isEmpty() && links.isEmpty() &&
                                  count == 15 && output.size() == 4,
                              "incomplete sampling");
                        QFile file(dir + (moved ? "/side.json" : "/top.json"));
                        check(file.open(QIODevice::WriteOnly),
                              "save curved projections");
                        file.write(QJsonDocument(output).toJson());
                        qInfo("E07BF PASS %s four curved regions, fifteen "
                              "sample triads, two sketch frames",
                              moved ? "side" : "top");
                      };
                      auto checkFrames = [&](bool moved) {
                        if (shellCurved) {
                          checkCurved(moved);
                          return;
                        }
                        const auto data = rpcFields("Parts", key(part()));
                        auto axesByName = data["material_axes"].toObject();
                        auto angles = data["material_angles"].toObject();
                        auto links = data["material_frames"].toObject();
                        check(axesByName.size() == 3 && angles.size() == 3 &&
                                  links.size() == 1,
                              "frame count");
                        int count = 0;
                        for (auto value : faces()) {
                          const auto face = value.toObject();
                          if (face["shell_group"] != group)
                            continue;
                          ++count;
                          const auto area = face["area"].toDouble() / M_PI;
                          if (std::abs(area - 4.5) < .005) {
                            check(
                                !face.contains("material_axis") &&
                                    !face.contains("material_angle") &&
                                    !face.contains("material_frame_feature_id"),
                                "unassigned frame");
                            continue;
                          }
                          const bool linked = std::abs(area - 15.75) < .005;
                          const bool original = std::abs(area - 2.25) < .005;
                          const auto name = face["shell_region"].toString();
                          const auto axis = face["material_axis"].toArray();
                          const auto ref = linked ? key(feature(1)) : QString();
                          check(axis.size() == 3 &&
                                    axis == axesByName.take(name).toArray() &&
                                    std::abs(axis.at(0).toDouble() -
                                             (original || (linked && moved)
                                                  ? 0.
                                                  : .6)) < 1.e-8 &&
                                    std::abs(axis.at(1).toDouble() -
                                             (original ? 1. : .8)) < 1.e-8 &&
                                    std::abs(axis.at(2).toDouble() -
                                             (linked && moved ? -.6 : 0.)) <
                                        1.e-8 &&
                                    face["material_angle"].toDouble() == 15 &&
                                    angles.take(name).toDouble() == 15 &&
                                    face["material_frame_feature_id"]
                                            .toString() == ref &&
                                    links.take(name).toString() == ref,
                                "wrong direction " +
                                    QString::fromUtf8(
                                        QJsonDocument(face).toJson()));
                        }
                        check(count == 4 && axesByName.isEmpty() &&
                                  angles.isEmpty() && links.isEmpty(),
                              "unmapped axes");
                        qInfo("E07BD PASS MCP four regions, global (.6,.8,0), "
                              "local resolved %s, 15 degrees",
                              moved ? "(0,.8,-.6)" : "(.6,.8,0)");
                      };
                      if (shellCurved) {
                        module_tabs_->setCurrentIndex(2);
                        wait(700);
                        vertical_split_->setSizes({height() - 185, 150});
                        for (int a : {1, 3}) {
                          mark(a == 1 ? "选择下方薄壳，使用旋转壳草图坐标系"
                                      : "选择上方厚壳，改用旋转壳草图坐标系");
                          button("materialOrientation");
                          view();
                          viewer_->renderer_->GetActiveCamera()->Zoom(1.4);
                          viewer_->render_window_->Render();
                          wait(500);
                          pick(r, a == 1 ? 0. : 3.2, 60. + r);
                          doneTool();
                          choice("materialDefinition", 0);
                          choice("materialCsys", 1);
                          if (a == 1) {
                            mark("试选轴二，拒绝与柱面相切的旋转轴");
                            const auto version = model_session_.revision();
                            button("materialNormal2");
                            number("materialAngle", 30);
                            button("directionOk");
                            wait(1400);
                            check(hint().contains("法向") &&
                                      model_session_.revision() == version,
                                  "tangent axis " + hint());
                          }
                          mark(a == 1 ? "选择轴一，正转三十度，核对预览三轴"
                                      : "选择轴三，负转三十度，查看曲面参考点");
                          button("materialNormal" + QString::number(a));
                          number("materialAngle", a == 1 ? 30 : -30);
                          wait(800);
                          button("directionOk");
                          check(qobject_cast<QLabel *>(
                                    formChild("materialProjection"))
                                    ->text()
                                    .contains("曲面参考点"),
                                "missing site projection");
                          wait(1750);
                          button("directionConfirm");
                        }
                        checkCurved(false);
                        reload("top");
                        checkCurved(false);
                        module_tabs_->setCurrentIndex(2);
                        wait(700);
                        queryCurved(false, false);
                        queryCurved(false, true);
                      } else if (shellFrame) {
                        module_tabs_->setCurrentIndex(2);
                        wait(700);
                        for (bool linked : {false, true}) {
                          mark(linked ? "上方厚壳改用旋转壳的草图坐标系"
                                      : "下方薄壳使用部件全局坐标系");
                          button("materialOrientation");
                          view();
                          viewer_->renderer_->GetActiveCamera()->Zoom(1.4);
                          viewer_->render_window_->Render();
                          wait(500);
                          pick(r, linked ? 3.2 : 0., 60. + r);
                          doneTool();
                          choice("materialDefinition", 1);
                          choice("materialCsys", linked ? 1 : 0);
                          field("beamDirection", "3,4,0");
                          number("materialAngle", 15);
                          wait(1200);
                          mark("输入相同的三、四、零，附加十五度，预览局部轴");
                          button("directionOk");
                          wait(1800);
                          button("directionConfirm");
                        }
                        checkFrames(false);
                        reload("frame");
                        checkFrames(false);
                      }
                      for (bool side : {false, true}) {
                        if (shellFrame && !side)
                          continue;
                        auto describe = [&](QString label) {
                          mark(
                              (side ? QString("侧面 · ") : QString("顶面 · ")) +
                              label);
                        };
                        module_tabs_->setCurrentIndex(1);
                        model_tree_->setCurrentItem(part());
                        part_tree_->expandAll();
                        wait(700);
                        auto note = findChild<QLabel *>("rebuildNotice");
                        QStringList ids;
                        for (int i = 0; i < 5; ++i)
                          ids << key(feature(i));
                        const auto saved = rpcFields("Parts", key(part()));
                        const auto old = read();
                        const auto version = model_session_.revision();
                        auto staged = [&](int count) {
                          refresh();
                          check(note->property("failedReference") == "face" &&
                                    note->property("repairCount").toInt() ==
                                        count &&
                                    model_tree_->currentItem() ==
                                        feature(count) &&
                                    model_session_.revision() == version &&
                                    read() == old &&
                                    rpcFields("Parts", key(part())) == saved,
                                QString("staged %1: ").arg(count) + notice() +
                                    " " + hint());
                          qInfo("E07BC staged %d, part and revision unchanged",
                                count);
                        };
                        describe(side ? "基体升至一百一十毫米，改用右侧面"
                                      : "基体升至八十五毫米，定位失效父面");
                        dialog("extrudeDialog", side && !shellFrame ? 85 : 60, side ? 110 : 85,
                               [&] { openRow(ids[0]); });
                        staged(1);
                        wait(1700);
                        if (!side) {
                          describe(
                              "进入重选再取消，确认旧部件和六条指派仍然可用");
                          button("reselectSupport");
                          wait(1500);
                          button("opCancel");
                          wait(1200);
                          check(model_session_.revision() == version &&
                                    read() == old &&
                                    rpcFields("Parts", key(part())) == saved &&
                                    note->isVisible(),
                                "cancelled repair changed model");
                        }
                        for (int i = 1; i <= 4; ++i) {
                          describe(
                              i == 1
                                  ? QString("旋转壳重选支承面、原点及定向边")
                                  : QString(
                                        "第 %1 条槽重选同一平面、原点和定向边")
                                        .arg(i - 1));
                          button("reselectSupport");
                          view();
                          choice("sketchOrigin", 1);
                          if (side) {
                            pick(50, -16, 70);
                            location("50, 0, 55");
                            pick(50, 0, 0);
                          } else {
                            pick(-25, 0, 85);
                            location("0, 0, 85");
                            pick(50, 0, 85);
                          }
                          check(active_sketch_doc_ &&
                                    active_sketch_doc_->entity_count() ==
                                        (i == 1 ? 2 : 4),
                                "support lost profile " + hint());
                          wait(900);
                          describe(
                              i == 1
                                  ? QString("保留原轴、开放轮廓和螺距，继续修"
                                            "复第一槽")
                              : i == 4
                                  ? QString("确认第三槽，一次提交基体、旋转壳和"
                                            "三条槽")
                                  : QString("保留第 %1 "
                                            "条槽轮廓、深度及方向，继续下一处")
                                        .arg(i - 1));
                          button("sketchDone");
                          wait(1100);
                          button("cutOk");
                          wait(900);
                          if (i != 4)
                            staged(i + 1);
                        }
                        verify(4, side ? 660000. : 510000.);
                        check(model_session_.revision() == version + 1 &&
                                  notice().contains("成功"),
                              "support commit " + notice());
                        auto relocated = read();
                        auto checkMove = [&] {
                          check(read() == relocated && relocated.size() == 6 &&
                                    prop()["shell_groups"] == group &&
                                    std::abs(prop()["shell_area"].toDouble() -
                                             40.5 * M_PI) < .005,
                                "changed area or records");
                          for (int i = 0; i < 5; ++i) {
                            check(key(feature(i)) == ids[i],
                                  "changed feature ID");
                            if (i > 0) {
                              const auto origin = attrs(i)["origin"].toList();
                              const auto normal = attrs(i)["normal"].toList();
                              const auto x = attrs(i)["x_axis"].toList();
                              check(origin == (side ? QVariantList{50., 0., 55.}
                                                    : QVariantList{0., 0.,
                                                                   85.}) &&
                                        normal.value(side ? 0 : 2).toDouble() ==
                                            1. &&
                                        x.value(side ? 2 : 0).toDouble() ==
                                            (side ? -1. : 1.),
                                    "sketch frame");
                            }
                          }
                          QMap<QString, QString> changed;
                          QSet<QString> current, upper;
                          for (int i = 0; i < 6; ++i) {
                            auto a = old[i].toObject(),
                                 b = relocated[i].toObject();
                            auto first = a["region"].toString(),
                                 last = b["region"].toString();
                            check(first != last && !last.isEmpty() &&
                                      a["shell_ref"] != b["shell_ref"] &&
                                      !mesh_snapshot_.has_group(first, 2) &&
                                      mesh_snapshot_.has_group(last, 2) &&
                                      changed.value(first, last) == last,
                                  "stale face after relocation");
                            changed[first] = last;
                            a["region"] = last;
                            a["shell_ref"] = b["shell_ref"];
                            check(a == b, "changed assignment status");
                            current.insert(last);
                            if (i >= 4)
                              upper.insert(last);
                          }
                          check(changed.size() == 4 && current.size() == 4 &&
                                    upper.size() == 2,
                                "not a bijection");
                          if (shellFrame)
                            checkFrames(true);
                          else
                            axes(upper);
                          auto thinNames = block(thin),
                               thickNames = block(thick);
                          check(QSet<QString>(thinNames.begin(),
                                              thinNames.end()) == current &&
                                    QSet<QString>(thickNames.begin(),
                                                  thickNames.end()) == upper,
                                "section scope after relocation");
                          QList<double> measured;
                          for (auto v : faces()) {
                            auto a = v.toObject();
                            if (a["shell_group"] != group)
                              continue;
                            auto region = a["shell_region"].toString();
                            check(
                                current.remove(region) &&
                                    a["effective_section_id"] ==
                                        (upper.contains(region) ? thick : thin),
                                "MCP sees wrong section on moved face");
                            measured << a["area"].toDouble();
                          }
                          std::sort(measured.begin(), measured.end());
                          const QList<double> units{2.25, 4.5, 15.75, 18.};
                          check(current.empty() && measured.size() == 4,
                                "incomplete MCP faces");
                          for (int i = 0; i < 4; ++i)
                            check(std::abs(measured[i] - units[i] * M_PI) <
                                      .005,
                                  "face area after relocation");
                        };
                        checkMove();
                        qInfo("E07BC PASS four planes repaired, one revision, "
                              "six assignments, %d mm3",
                              side ? 660000 : 510000);
                        describe("查看截面指派，四片壳面仍有两条厚截面覆盖");
                        module_tabs_->setCurrentIndex(2);
                        wait(600);
                        button("sectionManager");
                        auto t = table();
                        check(t->rowCount() == 7 &&
                                  t->item(4, 3)->text() == "重叠 · 生效" &&
                                  t->item(5, 3)->text() == "重叠 · 生效",
                              "relocated manager");
                        t->scrollToItem(t->item(5, 3),
                                        QAbstractItemView::PositionAtBottom);
                        wait(2850);
                        button("managerClose");
                        describe(
                            "保存重开，逐片回读新编号、面积、截面和材料方向");
                        reload(side ? "side" : "support");
                        checkMove();
                        if (shellCurved) {
                          module_tabs_->setCurrentIndex(2);
                          wait(700);
                          queryCurved(true, true);
                          describe("复查草图基、法向轴编号和正负转角");
                          button("previewInput");
                          auto output = qobject_cast<QPlainTextEdit *>(
                              formChild("propertyInput"));
                          auto text = output->toPlainText();
                          check(text.count("*ORIENTATION, NAME=Ori_") == 3 &&
                                    text.count("0, 0, -1, 0, 1, 0\n") == 2 &&
                                    text.contains("1, 30\n") &&
                                    text.contains("3, -30\n") &&
                                    text.contains("3, 15\n"),
                                "curved keywords " + text);
                          QFile fragment(dir + "/curved.inp");
                          check(fragment.open(QIODevice::WriteOnly),
                                "write input");
                          fragment.write(text.toUtf8());
                          wait(2200);
                          button("previewClose");
                          qInfo("E07BF PASS two rotated bases and signed "
                                "keyword angles");
                        } else if (shellFrame) {
                          describe("预览关键字，核对三个方向和十五度附加角");
                          module_tabs_->setCurrentIndex(2);
                          wait(700);
                          button("previewInput");
                          auto output = qobject_cast<QPlainTextEdit *>(
                              formChild("propertyInput"));
                          auto input = output->toPlainText();
                          check(input.count("*ORIENTATION, NAME=Ori_") == 3 &&
                                    input.count("3, 15\n") == 3 &&
                                    input.contains("0.6, 0.8, 0,") &&
                                    input.contains("0, 0.8, -0.6,"),
                                "orientation input " + input);
                          wait(2600);
                          button("previewClose");
                          qInfo("E07BD PASS reload and three ORIENTATION "
                                "keywords");
                        } else
                          qInfo("E07BC PASS reload five IDs, four new regions, "
                                "40.5 pi, two thick +Y 15 degree axes");
                        wait(2100);
                      }
                    }
                    if (shellMerge) {
                      record = qEnvironmentVariableIsSet("GMP_PART_RECORD");
                      if (record) {
                        vertical_split_->setSizes({height() - 110, 80});
                        main_split_->setSizes({246, width() - 246, 0});
                        recordTourWindow(this, recorder, clock, pointer, clip);
                      }
                      auto command = [&](QString name) {
                        module_tabs_->setCurrentIndex(1);
                        wait(500);
                        auto slot = feature(4);
                        model_tree_->setCurrentItem(slot);
                        wait(380);
                        QMenu menu(this);
                        feature_menu_(&menu, slot);
                        auto action =
                            menu.findChild<QAction *>("feature_" + name);
                        check(action && action->isEnabled(),
                              "third slot menu " + name);
                        menu.move(part_tree_->viewport()->mapToGlobal(
                            QPoint(120, 70)));
                        menu.show();
                        menu.setActiveAction(action);
                        wait(1350);
                        QTimer accept;
                        accept.setSingleShot(true);
                        connect(&accept, &QTimer::timeout, this, [&] {
                          if (auto box = qobject_cast<QMessageBox *>(
                                  QApplication::activeModalWidget()))
                            box->button(QMessageBox::Yes)->click();
                        });
                        if (name == "suppress")
                          accept.start(record ? 900 : 180);
                        click(&menu, menu.actionGeometry(action).center());
                        refresh();
                        wait(1350);
                      };
                      const auto third = key(feature(4));
                      const auto splitRecords = read();
                      auto toggleOne = [&](bool suppress) {
                        module_tabs_->setCurrentIndex(2);
                        wait(600);
                        button("sectionManager");
                        check(table()->rowCount() == 7,
                              "expected six rows before merge");
                        toggle(5);
                        check(table()->item(5, 3)->text() ==
                                  (suppress ? "已抑制" : "重叠 · 生效"),
                              "suppression status");
                        wait(1800);
                        button("managerClose");
                      };
                      mark("仅抑制最末一条厚截面指派，让待合并的两片状态不同");
                      toggleOne(true);
                      auto before = read();
                      const auto original = rpcFields("Parts", key(part()));
                      auto rev = model_session_.revision();
                      mark("选择第三条槽并抑制，检查截面指派冲突提示");
                      command("suppress");
                      check(notice().contains("多个原壳片") &&
                                notice().contains("抑制状态") &&
                                rev == model_session_.revision() &&
                                !attrs(4)["suppressed"].toBool() &&
                                read() == before &&
                                rpcFields("Parts", key(part())) == original,
                            "unsafe section merge " + notice());
                      qInfo("E07BB PASS conflicting suppression rejected, "
                            "unchanged version and part");
                      wait(1800);
                      mark("撤销本次更改，恢复最后一条厚截面指派");
                      button("discardRebuild");
                      wait(700);
                      toggleOne(false);
                      check(read() == splitRecords,
                            "assignment resume before merge");
                      mark("仅把较宽厚壳片的附加角度从十五度调到三十度");
                      orientUpper(30);
                      const auto different = rpcFields("Parts", key(part()));
                      const auto angles = different["material_angles"].toObject();
                      QList<double> degrees;
                      for (const auto &id : fromGUI)
                        degrees << angles[id].toVariant().toDouble();
                      std::sort(degrees.begin(), degrees.end());
                      check(angles.size()==2 && degrees==QList<double>{15.,30.},
                            "single material change");
                      rev = model_session_.revision();
                      mark("截面相同但材料方向不同，再次抑制时保留原几何");
                      command("suppress");
                      check(notice().contains("角度不同") &&
                                rev == model_session_.revision() &&
                                !attrs(4)["suppressed"].toBool() &&
                                read() == splitRecords &&
                                rpcFields("Parts", key(part())) == different,
                            "unsafe angle merge " + notice());
                      qInfo("E07BB PASS conflicting 15 and 30 degree angles rejected with identical assignments");
                      wait(1600);
                      mark("撤销失败的合并，统一两片材料方向和附加角度");
                      button("discardRebuild");
                      module_tabs_->setCurrentIndex(2);
                      wait(650);
                      orientUpper(15);
                      axes(fromGUI);
                      mark("再次抑制第三条槽，两片厚壳合为一片");
                      command("suppress");
                      auto joined = [&] {
                        check(key(feature(4)) == third &&
                                  attrs(4)["suppressed"].toBool() &&
                                  read() == all &&
                                  block(thick) == QStringList{upperRegion} &&
                                  block(thin) == priorThin &&
                                  mesh_snapshot_.has_group(upperRegion, 2),
                              "merged assignments " + notice());
                        for (const auto &id : fromGUI)
                          check(!mesh_snapshot_.has_group(id, 2),
                                "old piece in merged mesh");
                        axes({upperRegion});
                        int count = 0, thickCount = 0;
                        for (auto item : faces()) {
                          const auto face = item.toObject();
                          if (face["shell_group"] != group)
                            continue;
                          ++count;
                          auto region = face["shell_region"].toString();
                          if (region == upperRegion) {
                            ++thickCount;
                            check(std::abs(face["area"].toDouble() -
                                           22.5 * M_PI) < .005,
                                  "merged upper area");
                          }
                          check(pieceNames.contains(region) &&
                                    face["effective_section_id"] ==
                                        (region == upperRegion ? thick : thin),
                                "wrong merged section");
                        }
                        check(count == 3 && thickCount == 1,
                              "expected three faces and one thick");
                      };
                      joined();
                      mark("查看四条截面记录，合并面只保留一条厚截面覆盖");
                      module_tabs_->setCurrentIndex(2);
                      wait(600);
                      button("sectionManager");
                      check(table()->rowCount() == 5 &&
                                table()->item(3, 3)->text() == "重叠 · 生效",
                            "merged manager");
                      wait(2750);
                      button("managerClose");
                      mark("保存并重开，确认第三槽仍被抑制，核对三片壳的方向和"
                           "厚度");
                      reload("joined");
                      joined();
                      qInfo("E07BB PASS merged three aliases, four ordered "
                            "records, one material axis, upper area 22.5 pi");
                      wait(2050);
                      mark("从特征菜单恢复第三槽，重建两个厚壳片");
                      command("resume");
                      auto restored = [&] {
                        check(key(feature(4)) == third &&
                                  !attrs(4)["suppressed"].toBool() &&
                                  read() == splitRecords &&
                                  migrated(false) == fromGUI,
                              "restore four pieces " + notice());
                      };
                      restored();
                      mark("重新核对六条记录，两个厚截面生效");
                      module_tabs_->setCurrentIndex(2);
                      wait(650);
                      button("sectionManager");
                      auto t = table();
                      check(t->rowCount() == 7 &&
                                t->item(4, 3)->text() == "重叠 · 生效" &&
                                t->item(5, 3)->text() == "重叠 · 生效",
                            "resumed manager");
                      t->scrollToItem(t->item(5, 3),
                                      QAbstractItemView::PositionAtBottom);
                      wait(2650);
                      button("managerClose");
                      mark("保存重开，确认原四个面域编号和两组材料方向恢复");
                      reload("resumed");
                      restored();
                      qInfo("E07BB PASS resume, four original aliases, six "
                            "ordered records, two Y axes at 15 degrees");
                      wait(2000);
                    }
                    if (shellHistory) {
                      record = qEnvironmentVariableIsSet("GMP_PART_RECORD");
                      if (record) {
                        vertical_split_->setSizes({height() - 110, 80});
                        main_split_->setSizes({246, width() - 246, 0});
                        recordTourWindow(this, recorder, clock, pointer, clip);
                      }
                      mark("从三槽部件开始，检查四片壳面的六条截面指派");
                      module_tabs_->setCurrentIndex(2);
                      wait(550);
                      button("sectionManager");
                      auto showRows = [&] {
                        auto t = table();
                        check(t->rowCount() == 7 &&
                                  t->item(4, 3)->text() == "重叠 · 生效" &&
                                  t->item(5, 3)->text() == "重叠 · 生效",
                              "history manager state");
                        t->scrollToItem(t->item(5, 3),
                                        QAbstractItemView::PositionAtBottom);
                        wait(2800);
                        button("managerClose");
                      };
                      showRows();
                      module_tabs_->setCurrentIndex(1);
                      wait(600);
                      auto slot = feature(3);
                      const auto slotId = key(slot);
                      const auto slotName = attrs(3)["sketch"].toString();
                      QString sketch;
                      for (int i = 0; i < sketches->childCount(); ++i)
                        if (sketches->child(i)->text(0) == slotName)
                          sketch = key(sketches->child(i));
                      check(!sketch.isEmpty() && features->childCount() == 5 &&
                                slotName.endsWith("Cut_2"),
                            "wrong cut " + slotName);
                      model_tree_->setCurrentItem(slot);
                      wait(650);
                      const auto before = read();
                      const auto original = rpcFields("Parts", key(part()));
                      const auto savedSketch = rpcFields("Sketches", sketch);
                      const auto rev = model_session_.revision();
                      allow_model_writes_->trigger();
                      auto moveSlot = [&](QString request, double low,
                                          double high, bool dry) {
                        QList<QJsonArray> corners{
                            {-2, low}, {20, low}, {20, high}, {-2, high}};
                        QJsonArray ops;
                        for (int id = 1; id <= 4; ++id)
                          ops.append(QJsonObject{{"op", "remove_constraint"},
                                                 {"constraint_id", id}});
                        for (int i = 0; i < 4; ++i) {
                          QJsonObject line{
                              {"type", "line"},
                              {"points",
                               QJsonArray{corners[i], corners[(i + 1) % 4]}}};
                          ops.append(QJsonObject{{"op", "replace"},
                                                 {"entity_id", i + 1},
                                                 {"geometry", line}});
                        }
                        for (int id = 1; id <= 4; ++id)
                          ops.append(QJsonObject{{"op", "constrain"},
                                                 {"type", "coincident"},
                                                 {"entity1", id},
                                                 {"role1", "end"},
                                                 {"entity2", id % 4 + 1},
                                                 {"role2", "start"}});
                        auto args = scope();
                        args.remove("part_id");
                        args["sketch_id"] = sketch;
                        args["operations"] = ops;
                        args["regenerate"] = true;
                        args["dry_run"] = dry;
                        args["expected_revision"] = rev;
                        args["request_id"] = request;
                        auto out = native_model_rpc("cae_sketch_edit", args);
                        refresh();
                        return out;
                      };
                      auto unchanged = [&] {
                        return rev == model_session_.revision() &&
                               read() == before &&
                               rpcFields("Parts", key(part())) == original &&
                               rpcFields("Sketches", sketch) == savedSketch;
                      };
                      mark(
                          "尝试把第二槽移过原薄片边界，出现两个来源时整笔撤回");
                      auto rejected = moveSlot("ambiguous", 1.1, 1.4, false);
                      qInfo().noquote()
                          << "E07BA rejected" << rejected["code"].toString()
                          << rejected["error"].toString();
                      check(!rejected["ok"].toBool() &&
                                rejected["error"].toString().contains(
                                    "多个原壳片") &&
                                unchanged(),
                            "ambiguous region not protected");
                      wait(3200);
                      mark("把第二槽沿正 Y 移动零点一毫米，预演后核对原工程");
                      auto test = moveSlot("staged", 1.6, 2.1, true);
                      auto regen = [](QJsonObject out) {
                        return out["regeneration"].toArray()[0].toObject();
                      };
                      auto predicted = regen(test);
                      auto changes = predicted["shell_region_map"].toObject();
                      check(test["ok"].toBool() && unchanged() &&
                                changes.size() == 2 &&
                                predicted["shell_regions"].toArray().size() ==
                                    4 &&
                                predicted["feature_ids"].toArray().size() == 5,
                            "history preview " + test["error"].toString() +
                                QString::number(changes.size()));
                      wait(3200);
                      mark("提交草图修改，重建五个特征，第三槽保持原位");
                      auto done = moveSlot("move", 1.6, 2.1, false);
                      check(done["ok"].toBool() && regen(done) == predicted &&
                                done["closed_loops"].toInt() == 1 &&
                                done["open_or_branch_points"].toInt() == 0 &&
                                done["sketch"].toObject()["constraints"].toArray().size() == 4 &&
                                key(feature(3)) == slotId &&
                                model_session_.revision() == rev + 1,
                            "history commit " + done["error"].toString());
                      check(moveSlot("move", 1.6, 2.1, false)["replayed"]
                                    .toBool() &&
                                model_session_.revision() == rev + 1,
                            "duplicated sketch move");
                      allow_model_writes_->setChecked(false);
                      auto after = read();
                      QSet<QString> winners, allRegions;
                      check(after.size() == 6, "lost assignment");
                      for (int i = 0; i < 6; ++i) {
                        auto a = before[i].toObject(), b = after[i].toObject();
                        auto id = a["region"].toString(),
                             next = b["region"].toString();
                        if (changes.contains(id)) {
                          check(changes[id].toArray() == QJsonArray{next} &&
                                    next != id &&
                                    !mesh_snapshot_.has_group(id, 2) &&
                                    a["shell_ref"] != b["shell_ref"],
                                "stale shell alias");
                          a["region"] = next;
                          a["shell_ref"] = b["shell_ref"];
                        }
                        check(a == b && mesh_snapshot_.has_group(next, 2),
                              "section history mismatch");
                        allRegions.insert(next);
                        if (i >= 4)
                          winners.insert(next);
                      }
                      check(winners.size() == 2 && allRegions.size() == 4 &&
                                (winners & fromGUI).size() == 1,
                            "thick sibling migration");
                      axes(winners);
                      qInfo(
                          "E07BA PASS 5 features, 2 new aliases, 2 unchanged, "
                          "6 records, +Y angle 15, dry run and request replay");
                      wait(2600);
                      mark("通过特征菜单重新生成，核对重复重建的区域标识");
                      auto f = feature(3);
                      model_tree_->setCurrentItem(f);
                      QMenu menu(this);
                      feature_menu_(&menu, f);
                      auto action =
                          menu.findChild<QAction *>("feature_regenerate");
                      check(action && action->isEnabled(), "regenerate menu");
                      menu.move(
                          part_tree_->viewport()->mapToGlobal(QPoint(120, 70)));
                      menu.show();
                      menu.setActiveAction(action);
                      wait(1700);
                      click(&menu, menu.actionGeometry(action).center());
                      refresh();
                      wait(1900);
                      check(read() == after &&
                                model_session_.revision() > rev + 1,
                            "desktop replay " + notice());
                      mark("打开指派管理器，确认薄截面被覆盖，厚截面仍生效");
                      module_tabs_->setCurrentIndex(2);
                      wait(650);
                      button("sectionManager");
                      showRows();
                      mark("保存重开，逐片检查面积、厚度和材料轴");
                      reload("history");
                      check(read() == after, "reopen history");
                      axes(winners);
                      QList<double> thinAreas, thickAreas;
                      for (auto item : faces()) {
                        auto a = item.toObject();
                        if (a["shell_group"] != group)
                          continue;
                        auto name = a["shell_region"].toString();
                        const bool active = winners.contains(name);
                        check(allRegions.contains(name) &&
                                  a["effective_section_id"] ==
                                      (active ? thick : thin),
                              "reopened face not assigned");
                        (active ? thickAreas : thinAreas)
                            << a["area"].toDouble();
                      }
                      for (auto list : {&thinAreas, &thickAreas})
                        std::sort(list->begin(), list->end());
                      check(
                          thinAreas.size() == 2 && thickAreas.size() == 2 &&
                              std::abs(thinAreas.first() - 5.4 * M_PI) < .005 &&
                              std::abs(thickAreas.first() - 1.35 * M_PI) <
                                  .005 &&
                              // The helical lower edge rises from -3 to 0. Its mean
                              // distance to the first slot is 2, not the 3.5 box span.
                              std::abs(thinAreas.last() - 18. * M_PI) < .005 &&
                              std::abs(thickAreas.last() - 15.75 * M_PI) < .005,
                          "wrong shifted slot");
                      qInfo("E07BA PASS thin %.9f %.9f thick %.9f %.9f",
                            thinAreas.first(), thinAreas.last(),
                            thickAreas.first(), thickAreas.last());
                      wait(2400);
                    }
                    mark("重建装配，确认四个分片物理组和原面组对应同一批面");
                    module_tabs_->setCurrentIndex(5);
                    wait(750);
                    button("instanceBuild");
                    check(findChild<QLabel *>("assemblyHint")
                              ->text()
                              .contains("构建完成"),
                          "recut assembly");
                    gmsh::model::mesh::generate(3);
                    gmsh::vectorpair physicalGroups;
                    gmsh::model::getPhysicalGroups(physicalGroups, 2);
                    QSet<int> parentFaces, parts;
                    for (auto [dim, tag] : physicalGroups) {
                      std::string label;
                      gmsh::model::getPhysicalName(dim, tag, label);
                      const auto name = QString::fromStdString(label);
                      bool whole = name == "ShellSlots";
                      if (!whole && !block(thin).contains(name))
                        continue;
                      std::vector<int> ids;
                      gmsh::model::getEntitiesForPhysicalGroup(dim, tag, ids);
                      check(ids.size() == (whole ? 4u : 1u),
                            "assembly subset count");
                      for (auto face : ids) {
                        (whole ? parentFaces : parts).insert(face);
                        std::vector<std::size_t> elements, nodes;
                        gmsh::model::mesh::getElementsByType(2, elements, nodes,
                                                             face);
                        check(!elements.empty() &&
                                  nodes.size() == elements.size() * 3,
                              "no assembly triangles");
                      }
                    }
                    check(parentFaces == parts && parts.size() == 4,
                          "incomplete assembly fragments");
                    wait(2000);
                    mcpCheck();
                    qInfo("E07AZ PASS section migration, suppression, undo, "
                          "MCP recut, reload and assembly");
                    if (shellCurved)
                      qInfo("part_ui_e07_shell_curved PASS");
                    else if (shellFrame)
                      qInfo("part_ui_e07_shell_frame PASS");
                    else if (shellSupport)
                      qInfo("part_ui_e07_shell_support PASS");
                    else if (shellMerge)
                      qInfo("part_ui_e07_shell_merge PASS");
                    else if (shellHistory)
                      qInfo("part_ui_e07_shell_history PASS");
                    else
                      qInfo("part_ui_e07_shell_recut PASS");
                    return;
                  }
                }
                const auto base = active_model_name_;
                const auto partId = key(part());
                auto position = [&](QString axis, double distance) {
                  auto box =
                      qobject_cast<QGroupBox *>(formChild("initialPlacement"));
                  box->setChecked(true);
                  number(axis, distance);
                  wait(800);
                  button("instanceOk");
                  wait(750);
                };
                mark("再次实例化同一部件，沿 X 平移一百二十毫米");
                beginInstance();
                button("instanceIndependent");
                position("translate_x", 120);
                check(instances()->childCount() == 2, "two source instances");
                const auto right = key(instances()->child(1));
                auto nest = [&](QString model, QString source, double lift) {
                  button("caeModels");
                  button("createModel");
                  qobject_cast<QLineEdit *>(formChild("modelName"))
                      ->setText(model);
                  button("caeOK");
                  wait(700);
                  button("caeClose");
                  module_tabs_->setCurrentIndex(5);
                  wait(400);
                  button("instanceCreate");
                  button("fromModels");
                  auto parts =
                      qobject_cast<QListWidget *>(formChild("instanceParts"));
                  auto matches = parts->findItems(source, Qt::MatchExactly);
                  check(matches.size() == 1, "missing model " + source);
                  click(parts->viewport(),
                        parts->visualItemRect(matches.first()).center());
                  wait(600);
                  position("translate_z", lift);
                  check(instances()->childCount() == 1,
                        "missing referenced model " + source);
                };
                mark("新建 Middle，引用双实例模型并上移十毫米");
                nest("Middle", base, 10.);
                const auto mid = key(instances()->child(0));
                auto combo = [&](QString name) {
                  return qobject_cast<QComboBox *>(formChild(name));
                };
                auto hint = [&] {
                  return findChild<QLabel *>("assemblyHint")->text();
                };
                auto openFaces = [&](QString name, double z) {
                  button("instanceSet");
                  click(surface, assemblyPoint(30, 10, z));
                  wait(580);
                  doneTool();
                  qobject_cast<QLineEdit *>(formChild("instanceSetName"))
                      ->setText(name);
                  button("instanceLocal");
                  auto sourceList =
                      qobject_cast<QListWidget *>(formChild("instanceRegions"));
                  check(sourceList->count() == 4,
                        "two source rows per instance");
                  choice("instanceRegionScope", 2);
                  choice("instanceRegionFilter", 2);
                  auto details = qobject_cast<QListWidget *>(
                      formChild("instanceTopology"));
                  check(combo("instanceRegionComponent")->count() == 3,
                        "two component paths");
                  int count = 0;
                  for (int i = 0; i < details->count(); ++i) {
                    auto row = details->item(i);
                    if (row->isHidden() || !row->text().contains("壳面"))
                      continue;
                    check(row->data(Qt::UserRole + 1)
                              .toString()
                              .contains("@shell:"),
                          "unnamed shell");
                    ++count;
                  }
                  check(count == 6, "missing shell fragments " +
                                        QString::number(count) + " " + hint());
                  return details;
                };
                auto pick = [&](int side, double z,
                                Qt::KeyboardModifiers mods) {
                  auto where =
                      assemblyPoint((side == 2 ? 120. : 0.) + r, 3., z + r);
                  auto global = surface->mapToGlobal(where);
                  pointer = mapFromGlobal(global);
                  for (auto type :
                       {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                    QMouseEvent e(type, where, global, Qt::LeftButton,
                                  type == QEvent::MouseButtonPress
                                      ? Qt::LeftButton
                                      : Qt::NoButton,
                                  mods);
                    QApplication::sendEvent(surface, &e);
                  }
                  wait(1150);
                };
                auto keys = [&](QListWidget *list) {
                  QStringList selected;
                  for (int i = 0; i < list->count(); ++i)
                    if (list->item(i)->isSelected())
                      selected
                          << list->item(i)->data(Qt::UserRole + 1).toString();
                  return selected;
                };
                mark("创建 TwinFaces，范围切到几何，筛选面并核对六片壳");
                auto details = openFaces("TwinFaces", 70);
                mark("限定左侧子实例，点选其中一片壳面");
                choice("instanceRegionComponent", 1);
                pick(1, 70, Qt::NoModifier);
                const auto leftKeys = keys(details);
                check(leftKeys.size() == 1 && leftKeys[0].contains("@shell:") &&
                          leftKeys[0].endsWith("@component:" + member + "/" +
                                               partId),
                      "wrong first fragment " + leftKeys.join(",") + " " +
                          hint());
                const auto signature =
                    leftKeys.first().section("@component:", 0, 0);
                qInfo().noquote() << "E03O left signature" << signature;
                check(std::abs(signature.section(':', 5, 5).toDouble() -
                               22.5 * M_PI) < .005,
                      "picked adjacent strip " + signature);
                const auto rightRef =
                    signature + "@component:" + right + "/" + partId;
                const QStringList pair{leftKeys.first(), rightRef};
                mark("切换右侧子实例，按 Shift 加选相同位置的壳面");
                choice("instanceRegionComponent", 2);
                pick(2, 70, Qt::ShiftModifier);
                check(keys(details) == pair,
                      "pick sibling " + keys(details).join(","));
                mark("按 Ctrl 减选右侧，重新加选，切回全部并切换局部坐标");
                pick(2, 70, Qt::ControlModifier);
                check(keys(details) == leftKeys, "removed wrong sibling");
                pick(2, 70, Qt::ShiftModifier);
                choice("instanceRegionComponent", 0);
                choice("instanceRegionCoordinates", 1);
                check(keys(details) == pair, "coordinate toggle changed set");
                doneTool();
                auto readSet = [&](const QString &id, const QString &instance,
                                   const QStringList &refs) {
                  auto fields = rpcFields("Selections", id);
                  check(fields["group_dim"] == 2 &&
                            fields["instance_regions"]
                                    .toObject()[instance]
                                    .toArray() ==
                                QJsonArray::fromStringList(refs) &&
                            !fields.contains("surface_sides"),
                        "MCP fragment set changed");
                };
                auto setId = [&] {
                  auto sets = find_root_item("Selections");
                  check(sets->childCount() == 1,
                        "one local set per level " + hint());
                  return key(sets->child(0));
                };
                readSet(setId(), mid, pair);
                mark("再建 Top 引用 Middle，上移十二毫米并核对两层继承");
                nest("Top", "Middle", 12.);
                const auto outer = key(instances()->child(0));
                const auto upper = signature + "@component:" + mid + "/" +
                                   right + "/" + partId;
                mark("在顶层只选右侧同一片，保存为 RightOnly");
                auto single = openFaces("RightOnly", 82);
                choice("instanceRegionComponent", 2);
                pick(2, 82, Qt::NoModifier);
                check(keys(single) == QStringList{upper},
                      "wrong nested fragment " + keys(single).join(","));
                doneTool();
                const auto local = setId();
                auto verify = [&](bool mesh) {
                  readSet(local, outer, {upper});
                  QVariantList specs;
                  assembly_instance_specs(&specs);
                  check(specs.size() == (sections ? 6 : 3),
                        "missing source, middle or top group");
                  if (sections) {
                    QSet<QString> inherited;
                    for (const auto &g : specs) {
                      auto fields = g.toMap();
                      auto region = fields["name"].toString();
                      if (!pieceNames.contains(region))
                        continue;
                      inherited.insert(region);
                      auto keys = fields["instance_regions"]
                                      .toMap()[outer]
                                      .toStringList();
                      check(keys.size() == 2 &&
                                fields["section_id"] ==
                                    (region == upperRegion ? thick : thin),
                            "missing nested section assignment");
                    }
                    check(inherited == pieceNames, "lost section groups");
                  }
                  button("instanceBuild");
                  wait(810);
                  check(hint().contains("构建完成"), "nested build " + hint());
                  if (mesh)
                    gmsh::model::mesh::generate(3);
                  gmsh::vectorpair physical;
                  gmsh::model::getPhysicalGroups(physical, 2);
                  QSet<int> all, twins, only;
                  QMap<int, double> areas;
                  QMap<int, int> triangles;
                  QSet<int> sectionFaces, thickFaces;
                  for (auto [dim, tag] : physical) {
                    std::string raw;
                    gmsh::model::getPhysicalName(dim, tag, raw);
                    const auto name = QString::fromStdString(raw);
                    if (sections && pieceNames.contains(name)) {
                      std::vector<int> members;
                      gmsh::model::getEntitiesForPhysicalGroup(dim, tag,
                                                               members);
                      check(members.size() == 2, "wrong number of copies");
                      int rightCount = 0;
                      for (auto face : members) {
                        check(!sectionFaces.contains(face),
                              "shared alias between strips");
                        sectionFaces.insert(face);
                        double x, y, z;
                        gmsh::model::occ::getCenterOfMass(2, face, x, y, z);
                        rightCount += x > 100;
                        if (name == upperRegion)
                          thickFaces.insert(face);
                        if (mesh) {
                          std::vector<std::size_t> elements, nodes;
                          gmsh::model::mesh::getElementsByType(2, elements,
                                                               nodes, face);
                          check(!elements.empty() &&
                                    nodes.size() == elements.size() * 3,
                                "no shell triangles");
                        }
                      }
                      check(rightCount == 1, "wrong section instance");
                    }
                    auto dest = name.endsWith(".ShellSlots")  ? &all
                                : name.endsWith(".TwinFaces") ? &twins
                                : name == "RightOnly"         ? &only
                                                              : nullptr;
                    if (!dest)
                      continue;
                    std::vector<int> ids;
                    gmsh::model::getEntitiesForPhysicalGroup(dim, tag, ids);
                    for (int id : ids) {
                      double a, x, y, z;
                      gmsh::model::occ::getCenterOfMass(2, id, x, y, z);
                      gmsh::model::occ::getMass(2, id, a);
                      check(z > 82 && z < 101 && (dest != &all || x < 20) &&
                                (dest != &only || x > 120),
                            "wrong positioned shell group " + name);
                      dest->insert(id);
                      areas[id] = a;
                      if (mesh) {
                        std::vector<std::size_t> nodes;
                        std::vector<double> xyz, uv;
                        gmsh::model::mesh::getNodes(nodes, xyz, uv, 2, id,
                                                    true);
                        check(nodes.size() >= 3, "missing shell nodes");
                        std::vector<std::size_t> elements, connectivity;
                        gmsh::model::mesh::getElementsByType(2, elements,
                                                             connectivity, id);
                        check(!elements.empty() &&
                                  connectivity.size() == 3 * elements.size(),
                              "missing triangles on fragment");
                        triangles[id] = int(elements.size());
                        for (size_t i = 0; i < nodes.size(); ++i)
                          check(std::abs(xyz[3 * i] - (x > 120 ? 120. : 0.)) <
                                        18.001 &&
                                    xyz[3 * i + 2] >= 81.999 &&
                                    xyz[3 * i + 2] <= 100.001,
                                "mesh crossed component");
                      }
                    }
                  }
                  check(all.size() == 3 && twins.size() == 2 &&
                            only.size() == 1 && twins.contains(*only.begin()) &&
                            !all.intersects(only) && (twins - all) == only,
                        "wrong component memberships");
                  if (sections) {
                    check(sectionFaces.size() == 6 && thickFaces == twins,
                          "section regions crossed instances");
                    qInfo("E07AY PASS nested sections on 6 faces, 2 thick and "
                          "4 thin, mesh %d",
                          int(mesh));
                  }
                  for (int id : twins)
                    check(std::abs(areas.value(id) - 22.5 * M_PI) < .005,
                          "wrong strip area " +
                              QString::number(areas.value(id)));
                  if (mesh) {
                    check(triangles.size() == 4,
                          "expected four distinct meshed shells");
                    qInfo() << "E03O triangles across four faces"
                            << triangles.values();
                  }
                  qInfo("E03O groups 3/2/1, upper strip %.9f, mesh %d",
                        areas.value(*only.begin()), int(mesh));
                  wait(1800);
                };
                mark("构建装配，比较左侧整组、双片集和右侧单片集");
                verify(false);
                mark("保存重开，生成三维网格，检查分片节点没有跨实例");
                check(save_project(dir + "/twins.gmp.yaml") &&
                          load_project(dir + "/twins.gmp.yaml"),
                      "reopen nested slots");
                module_tabs_->setCurrentIndex(5);
                wait(920);
                verify(true);
                mcpCheck();
                if (sections) {
                  qInfo("E07AY PASS source section subsets, mesh, nested "
                        "inheritance and MCP");
                  qInfo("part_ui_e07_shell_sections PASS");
                  return;
                }
                qInfo("E03O PASS nested shell geometry sets, component paths, "
                      "inherited group, mesh, reopen and MCP");
                qInfo("part_ui_e03_shell_fragments PASS");
                return;
              }
              mark("保存重开，再次生成装配并回读面组与实例编号");
              reload("shell-members");
              module_tabs_->setCurrentIndex(5);
              wait(700);
              verifySet();
              mcpCheck();
              qInfo("E03N PASS split shell assembly picking, physical group, reload and MCP");
              qInfo("part_ui_e03_shell_groups PASS");
              return;
            }
            mark("撤销第二条槽，恢复两片壳的面组和网格");
            check(action_undo_->isEnabled(),"slot undo unavailable");
            action_undo_->trigger();
            refresh();
            verify(2,360000.);
            verifyMembers(2,49.5*M_PI);
            mark("保存重开，核对同一组的两片壳面");
            reload("slots");
            verifyMembers(2,49.5*M_PI);
            view();
            wait(1900);
            mcpCheck();
            qInfo("E07AX PASS two slots, common physical group, mesh, undo, reopen, MCP");
            qInfo("part_ui_e07_shell_split PASS");
            return;
          }
          mark("保留已有壳面，在顶面另一侧创建旋转加料");
          view();
          shapeAction("solidRevolve",60);
          drawAxis();
          tool("rect");
          coord(8,-14);
          coord(12,-10);
          turn(false);
          mark("启用路径法向并正式提交九十度旋转");
          button("normalToPath");
          wait(2300);
          button("cutOk");
          check(features->childCount()==3 && attrs(2)["normal_to_path"].toBool() &&
                    volume()>360250. && volume()<360260., "tilted add " + hint());
          retained(54*M_PI);
          wait(1700);
          mark("从同一支承面反向平移，创建四十五度旋转切削");
          view();
          shapeAction("cutRevolve",60);
          drawAxis();
          tool("rect");
          coord(8,10);
          coord(12,14);
          turn(true);
          mark("启用法向切削，核对净体积和原壳面积");
          button("normalToPath");
          wait(2400);
          button("cutOk");
          const double expected = 360000.+4.*M_PI*std::hypot(10.,6./M_PI);
          verify(3,expected);
          retained(54*M_PI);
          mark("选择拉伸切削，在顶面画矩形，仅向外修剪壳面");
          view();
          shapeAction("cutExtrude",60);
          tool("rect");
          coord(-2,2);
          coord(20,7);
          button("sketchDone");
          number("cutDepth",24);
          button("cutFlip");
          wait(1300);
          mark("确认修剪，原体域体积不变，壳面积缩小");
          button("cutOk");
          verify(4,expected);
          retained(31.5*M_PI);
          viewer_->orbit_camera(23,21,1.14);
          wait(2300);
          mark("撤销壳面修剪，恢复完整面组后保存重开");
          check(action_undo_->isEnabled(),"missing mixed undo");
          action_undo_->trigger();
          refresh();
          verify(3,expected);
          retained(54*M_PI);
          reload("mixed");
          retained(54*M_PI);
          view();
          wait(1800);
          mcpCheck();
          qInfo("E07AW PASS desktop hybrid, normal add and cut, surface-only trim, groups, undo, reopen and MCP");
          qInfo("part_ui_e07_hybrid PASS");
          return;
        }
        if (batchB == 33) {
          mark("形状 → 实体 → 旋转，选顶面、原点和右侧直边");
          shapeAction("solidRevolve",60);
          mark("沿局部正 Y 绘制构造线，再画四毫米见方的截面");
          tool("axis");
          coord(0,-20);
          coord(0,20);
          tool("rect");
          coord(8,-2);
          coord(12,2);
          button("sketchDone");
          mark("超过一圈时，先启用平移，再设每圈十二毫米");
          number("profileValue",450);
          check(!formChild("cutOk")->isEnabled(),"missing pitch guard");
          button("includeTranslation");
          number("revolvePitch",12);
          number("profileValue",90);
          mark("翻转旋转方向，观察橙色箭头，再恢复向外加料");
          button("cutFlip");
          wait(1800);
          button("cutFlip");
          wait(1200);
          mark("打开路径法向，观察起始截面倾转，再恢复平行");
          button("normalToPath");
          wait(1800);
          button("normalToPath");
          wait(1300);
          mark("翻转螺距箭头，轴向后退三毫米，确认加料");
          button("flipPitch");
          wait(1600);
          button("cutOk");
          verify(1,360000.+80*M_PI);
          check(attrs(1)["angle_deg"]==-90 && attrs(1)["pitch"]==12 &&
                attrs(1)["flip_pitch"].toBool() && attrs(1)["axis_entity_id"].toInt()>0,
                "wrong boss parameters");
          mark("双击特征，把转角改为六十度，核对体积");
          secondEdit(1,[&](QDialog *box) {
            auto spin = box->findChild<QDoubleSpinBox *>("profileValue");
            auto dir = box->findChild<QToolButton *>("flipPitch");
            if (!spin || !dir || !dir->isChecked()) return false;
            spin->setValue(60.);
            wait(1200);
            return true;
          });
          verify(1,360000.+160*M_PI/3.);
          mark("保存重开，复核定向边、构造线和螺距");
          reload("revolution");
          check(attrs(1)["orientation_edge"].toList().size()==2 &&
                attrs(1)["pitch"]==12 && attrs(1)["angle_deg"]==-60, "history lost");
          view();
          wait(1700);
          mark("形状 → 壳 → 旋转，在顶面画开放线段");
          shapeAction("shellRevolve",60);
          tool("axis");
          coord(0,-20);
          coord(0,20);
          tool("line");
          coord(18,-3);
          coord(18,3);
          doneTool();
          doneTool();
          button("sketchDone");
          mark("勾选保留内部边界，检查独立壳面和原实体");
          button("includeTranslation");
          number("revolvePitch",12);
          button("keepInternal");
          wait(1300);
          button("cutOk");
          verify(2,360000.+160*M_PI/3.);
          check(std::abs(attrs(2)["shell_area"].toDouble()-54*M_PI)<.005 &&
                attrs(2)["keep_internal"].toBool() && !prop()["shell_groups"].toString().isEmpty(),
                "shell groups " + hint());
          viewer_->orbit_camera(32,21,1.12);
          wait(1800);
          mcpCheck();
          qInfo("E07AV PASS desktop selected face, right edge, axis, flip, pitch, edit, shell and MCP");
          qInfo("part_ui_e07_revolve PASS");
          return;
        }
        mark("形状 → 切削 → 扫掠，选择顶面基准并先绘制路径");
        shapeAction("cutSweep", 60);
        mark(
            "试用闭合圆，确认停留在路径草图。撤销后改画半径 15 的四分之一圆弧");
        circle(0, 8);
        button("sketchDone");
        check(active_sketch_doc_ && active_sketch_doc_->entity_count() == 1,
              "closed path accepted");
        action_undo_->trigger();
        wait(650);
        check(active_sketch_doc_->entity_count() == 0, "path undo");
        tool("arc");
        coord(0, 0);
        coord(15, 0);
        coord(0, 15);
        button("sketchDone");
        check(active_sketch_doc_ && !active_sketch_doc_->entity_count(),
              "path to profile");
        mark("沿起点法平面绘制半径 3 的截面，回编路径，核对两个草图各自保留");
        circle(0, 3);
        button("sketchDone");
        button("editSweepPath");
        check(active_sketch_doc_ && active_sketch_doc_->entity_count() == 1,
              "path lost");
        button("sketchDone");
        check(active_sketch_doc_ && active_sketch_doc_->entity_count() == 1,
              "profile lost");
        button("sketchDone");
        mark("保持截面与路径法线的夹角，完成弯孔。按弧长与截面积核算去料量");
        button("cutOk");
        verify(1, 360000 - 67.5 * M_PI * M_PI);
        check(!attrs(1)["sweep_path"].toString().isEmpty(), "path not stored");
        qInfo("R18B PASS arc sweep closed rejection edit volume");
        undo();
        mark("绘制连续三段路径，指定第四个顶点离开草图平面 6 mm");
        shapeAction("cutSweep", 60);
        tool("line");
        coord(0, 0);
        coord(12, 0);
        coord(22, 8);
        coord(32, 8);
        doneTool();
        doneTool();
        button("sketchDone");
        circle(0, 2);
        button("sketchDone");
        auto lifts = qobject_cast<QTableWidget *>(formChild("sweepHeights"));
        check(lifts && lifts->rowCount() == 2, "spatial path table");
        qobject_cast<QDoubleSpinBox *>(lifts->cellWidget(1, 0))->setValue(6);
        wait(1200);
        mark("确认空间折线扫掠，按三段真实长度核对切削体积，撤销返回基体");
        button("cutOk");
        verify(1, 360000 - 4 * M_PI * (12 + std::sqrt(164.) + std::sqrt(136.)));
        check(attrs(1)["sweep_heights"].toList().value(1).toDouble() == 6,
              "height");
        undo();
        qInfo("E02B PASS spatial 3 segment sweep volume undo");
        mark("切削 → 旋转，绕相对 Y 轴偏转 90° 的水平轴切去四分之一圆环");
        shapeAction("cutRevolve", 60);
        tool("rect");
        coord(17, 8);
        coord(21, 12);
        button("sketchDone");
        number("revolveAxisAngle", 90);
        button("cutOk");
        verify(1, 360000 - 80 * M_PI);
        qInfo("R18B PASS horizontal revolve");
        undo();
        mark("实体 → 壳加厚，画半径 10 的半圆弧，向上拉伸 6 mm");
        shapeAction("solidThicken", 60);
        tool("arc");
        coord(0, 0);
        coord(10, 0);
        coord(-10, 0);
        button("sketchDone");
        number("cutDepth", 6);
        number("profileValue", 0);
        button("cutOk");
        check(!feature(1) && hint().contains("非零"),
              "zero thickness " + hint());
        mark("零厚度被拒绝，改为 2 mm，创建曲面薄壁后检查体积并撤销");
        number("profileValue", 2);
        button("cutOk");
        verify(1, 360000 + 132 * M_PI);
        qInfo("R18B PASS curved thickening zero rollback volume");
        undo();
        mark("切削 → 拉伸，设置负 5° 拔模，制作深 6 mm 的锥形盲孔");
        datum("cutExtrude", 60);
        circle(0, 6);
        button("sketchDone");
        number("cutDepth", 6);
        choice("profileMode", 1);
        number("profileValue", -5);
        button("cutOk");
        double r = 6 - 6 * std::tan(5 * M_PI / 180);
        double bore = 360000 - 2 * M_PI * (36 + 6 * r + r * r);
        verify(1, bore);
        auto camera = viewer_->renderer_->GetActiveCamera();
        camera->SetPosition(0, -100, 220);
        camera->SetFocalPoint(0, 0, 30);
        camera->SetViewUp(0, 1, 0);
        viewer_->renderer_->ResetCamera();
        viewer_->render_window_->Render();
        wait(850);
        mark("工具 → 切分 → 体 → 延伸面，选择圆锥孔壁并核对分区");
        button("cellPartition");
        auto methods =
            qobject_cast<QListWidget *>(formChild("partitionMethods"));
        click(methods->viewport(),
              methods->visualItemRect(methods->item(2)).center());
        wait(600);
        pick(0, (6 + r) / 2, 57);
        check(findChild<QPushButton *>("createPartition")->isVisible(),
              "cone selection " + hint());
        button("createPartition");
        verify(2, bore, 2);
        check(attrs(2)["surface_kind"] == "Cone" &&
                  prop()["shared_interfaces"].toInt() > 0,
              "cone interface");
        mark("确认两域共享界面与体积守恒，连续撤销切分和盲孔");
        action_undo_->trigger();
        verify(1, bore);
        undo();
        qInfo("R18B PASS cone extension shared interface undo");
        mark("建立两个同轴圆形凸台，分别保留半径 6 与 5 的截面");
        for (int i = 0; i < 2; ++i) {
          datum("solidExtrude", 60 + 4 * i);
          circle(0, 6 - i);
          button("sketchDone");
          number("cutDepth", 4);
          button("cutOk");
          verify(i + 1, 360000 + 4 * M_PI * (36 + i * 25));
        }
        mark("从底面画两个圆并翻向，终止方式选到下一面，各自寻找最近有效面");
        datum("cutExtrude", 0);
        circle(0, 2);
        circle(20, 2);
        button("sketchDone");
        button("cutFlip");
        choice("cutLimit", 3);
        button("cutOk");
        verify(3, 360000 + M_PI * (244 - 4 * 128));
        auto ends = attrs(3)["contour_limits"].toList();
        QSet<int> depths;
        for (auto item : ends)
          depths.insert(qRound(item.toMap()["depth"].toDouble()));
        check(ends.size() == 2 && depths == QSet<int>{60, 68},
              "profile limits");
        mark("中心孔终止于 68 mm，偏心孔终止于 60 mm。撤销后恢复两级凸台");
        action_undo_->trigger();
        verify(2, 360000 + 244 * M_PI);
        qInfo("R18B PASS two contour next faces 60 68");
        mark("实体 → 放样，起始半径 4，终止半径 6，插入中间截面");
        shapeAction("solidLoft", 68);
        circle(0, 4);
        button("sketchDone");
        number("cutDepth", 8);
        choice("loftSection", 2);
        choice("loftSource", 2);
        button("insertAfter");
        mark("在列表前插另一截面后移除，保留半径 5 的等距中间截面");
        choice("loftSource", 1);
        button("insertBefore");
        button("removeSection");
        check(qobject_cast<QListWidget *>(formChild("loftSections"))->count() ==
                  1,
              "loft list");
        button("cutOk");
        auto expected = [](double h) {
          return 360000 + M_PI * (244 + h * 76 / 3);
        };
        verify(3, expected(8));
        check(attrs(3)["loft_middle"].toList().size() == 1, "loft data");
        mark("保存重开，双击放样特征，将高度由 8 改为 12 "
             "mm，核对三个截面和再生体积");
        reload("loft");
        secondEdit(3, [](QDialog *d) {
          auto mid = d->findChild<QListWidget *>("loftSections");
          auto h = d->findChild<QDoubleSpinBox *>("featureAmount");
          if (!mid || mid->count() != 1 || !h || h->value() != 8)
            return false;
          h->setValue(12);
          return true;
        });
        verify(3, expected(12));
        qInfo("R18B PASS 3 sections insert remove reload edit volume");
        mark("编辑放样终止截面，绕局部 X 轴倾斜 15°，核对非平行端面高度");
        secondEdit(3, [](QDialog *d) {
          auto angle = d->findChild<QDoubleSpinBox *>("loftTilt");
          if (!angle || !angle->isVisible())
            return false;
          angle->setValue(15);
          return true;
        });
        checkBounds(0, 80 + 6 * std::sin(M_PI / 12));
        mark("重开非平行截面放样，确认角度和实体边界未变");
        reload("tilted");
        check(attrs(3)["loft_tilt"].toDouble() == 15, "loft tilt reload");
        checkBounds(0, 80 + 6 * std::sin(M_PI / 12));
        qInfo("E02 PASS inclined loft 15 degrees bounds reload");
        mcpCheck();
        mcpWrite(baseId, 60, 4);
        qInfo("part_ui_r18_profiles PASS");
        return;
      }
      if (batchB == 8) {
        mark("形状 → 切削 → 拉伸，指定 YZ 右侧面，检查离面坐标被拒绝");
        button("cutExtrude");
        choice("sketchOrigin", 1);
        pick(50, 0, 30);
        location("49, 0, 30");
        check(hint().contains("不在"), "invalid origin " + hint());
        mark("指定原点 (50, 0, 30) 并记为会话默认，按右侧竖边定向");
        button("saveOrigin");
        location("50, 0, 30");
        button("opBack");
        button("opBack");
        choice("sketchOrigin", 2);
        pick(50, 0, 30);
        pick(50, 30, 30);
        check(active_sketch_doc_ && !module_work_window_->isVisible(),
              "enter YZ " + hint());
        mark("绘制两个圆，第二个在实体外，逐轮廓检查且不提交部分结果");
        circle(0, 6);
        circle(45, 4);
        button("sketchDone");
        auto old = prop()["mesh"];
        number("cutDepth", 12);
        button("cutOk");
        check(hint().contains("轮廓 2") && prop()["mesh"] == old && !feature(1),
              "partial cut " + hint());
        mark("上一步保留草图，删除越界轮廓，核对深度和翻向箭头");
        button("opBack");
        check(active_sketch_doc_ && active_sketch_doc_->entity_count() == 2,
              "lost sketch");
        tool("delete");
        pick(49, 0, 0);
        check(active_sketch_doc_->entity_count() == 1, "remove circle");
        button("sketchDone");
        check(qobject_cast<QDoubleSpinBox *>(formChild("cutDepth"))->value() ==
                  12,
              "lost depth");
        button("cutFlip");
        button("cutOk");
        check(hint().contains("未穿过") && !feature(1) && prop()["mesh"] == old,
              "invalid direction " + hint());
        mark("恢复向内，提交半径 6、深度 12 mm 的盲孔");
        button("cutFlip");
        button("cutOk");
        double section = M_PI * 36;
        verify(1, 360000 - section * 12);
        auto id = key(feature(1)), sid = key(sketches->child(1));
        check(attrs(1)["distance"].toDouble() == -12 &&
                  attrs(1)["normal"].toList().value(0).toDouble() == 1 &&
                  attrs(1)["origin"].toList().value(2).toDouble() == 30,
              "local frame");
        mark("双击原切削特征，将盲孔改深至 16 mm");
        secondEdit(1, [](QDialog *d) {
          auto value = d->findChild<QDoubleSpinBox *>("featureAmount");
          if (!value || value->value() != 12)
            return false;
          value->setValue(16);
          return true;
        });
        verify(1, 360000 - section * 16);
        mark("回编为到指定面，先确定再拾取，拒绝起始面并退回");
        secondEdit(1, [](QDialog *d) {
          auto end = d->findChild<QComboBox *>("featureEnd");
          if (!end)
            return false;
          end->setCurrentIndex(1);
          return true;
        });
        view();
        old = prop()["mesh"];
        pick(50, 0, 30);
        check(hint().contains("终止面") && prop()["mesh"] == old,
              "bad face " + hint());
        button("opBack");
        check(
            qobject_cast<QComboBox *>(formChild("cutLimit"))->currentIndex() ==
                1,
            "lost end");
        mark("转到背面，选 X = −50 的终止面，量取 100 mm 孔深");
        button("cutOk");
        reverseView();
        pick(-50, 0, 30);
        verify(1, 360000 - section * 100);
        check(std::abs(attrs(1)["distance"].toDouble() + 100) < .0001 &&
                  attrs(1)["end_condition"] == "UpToFace",
              "up to face depth");
        mark("缩短基体使父面失效，保留原几何、网格和版本");
        old = prop()["mesh"];
        auto rev = model_session_.revision();
        part_tree_->expandAll();
        dialog("extrudeDialog", 60, 20, [&] { openRow(baseId); });
        check(notice().contains("父面") && prop()["mesh"] == old &&
                  model_session_.revision() == rev,
              "failed rollback " + notice());
        wait(1000);
        mark("在新基体上重选草图平面及 Z 参考轴，确认原轮廓仍在");
        button("reselectSupport");
        view();
        pick(50, 0, 10);
        axis(2);
        check(active_sketch_doc_->entity_count() == 1, "repair profile");
        button("sketchDone");
        button("cutOk");
        reverseView();
        pick(-50, 0, 10);
        verify(1, 120000 - section * 100);
        check(key(feature(1)) == id && key(sketches->child(1)) == sid &&
                  attrs(0)["distance"].toDouble() == 20,
              "repair identity");
        mark("保存重开，复核支承面、切削参数及原对象标识");
        reload("drilled");
        check(key(feature(1)) == id && key(sketches->child(1)) == sid &&
                  attrs(1)["end_condition"] == "UpToFace",
              "reopen cut");
        mcpCheck();
        mcpWrite(baseId, 20, 2);
        module_tabs_->setCurrentIndex(1);
        refresh();
        model_tree_->setCurrentItem(part());
        wait(600);
        mark("在带孔件顶面另开深 6 mm 的盲孔，准备延伸圆柱面");
        datum("cutExtrude", 20);
        tool("circle");
        coord(22, 17);
        coord(27, 17);
        button("sketchDone");
        number("cutDepth", 6);
        button("cutOk");
        double drilled = 120000 - section * 100 - 150 * M_PI;
        verify(2, drilled);
        auto camera = viewer_->renderer_->GetActiveCamera();
        camera->SetPosition(0, -95, 260);
        camera->SetFocalPoint(0, 0, 10);
        camera->SetViewUp(0, 1, 0);
        viewer_->renderer_->ResetCamera();
        viewer_->render_window_->Render();
        wait(800);
        mark("工具 → 切分 → 体 → 延伸面，拾取盲孔圆柱壁，检查曲面预览");
        button("cellPartition");
        auto methods =
            qobject_cast<QListWidget *>(formChild("partitionMethods"));
        click(methods->viewport(),
              methods->visualItemRect(methods->item(2)).center());
        wait(600);
        pick(22, 22, 17);
        check(findChild<QPushButton *>("createPartition")->isVisible(),
              "cylinder selection " + hint());
        button("createPartition");
        verify(3, drilled, 2);
        check(attrs(3)["surface_kind"] == "Cylinder" &&
                  prop()["shared_interfaces"].toInt() >= 1,
              "cylinder interface");
        auto ids = groups();
        auto archive = dir + "/extended.gmp.yaml";
        check(save_project(archive), "save extended");
        mark("连续撤销圆柱切分和盲孔，核对几何、草图、特征与网格一起恢复");
        check(action_undo_->isEnabled(), "undo partition");
        action_undo_->trigger();
        verify(2, drilled);
        check(action_undo_->isEnabled(), "undo across features " + hint());
        action_undo_->trigger();
        verify(1, 120000 - section * 100);
        check(sketches->childCount() == 2 && !action_undo_->isEnabled(),
              "rollback sketch count");
        qInfo("R18 PASS feature undo partition and blind cut");
        const double baseline = 120000 - section * 100;
        const QStringList modes = {"拔模 5°",    "扭转，螺距 48 mm",
                                   "旋转 90°",   "直线扫掠，偏移 3 mm",
                                   "两截面放样", "薄壁，厚度 1 mm"};
        for (int m = 1; m <= 6; ++m) {
          mark("切削 → " + modes[m - 1] + "，核对体积后撤销，恢复带孔基体");
          if (m >= 3 && m <= 5) {
            auto id = QStringList{"cutRevolve", "cutSweep", "cutLoft"}[m - 3];
            auto action = findChild<QAction *>(id);
            auto menu =
                action ? qobject_cast<QMenu *>(action->parent()) : nullptr;
            check(menu && !findChild<QTabWidget *>("partFeatureTabs"),
                  "legacy part tabs or missing Shape menu");
            menu->popup(mapToGlobal(QPoint(120, 45)));
            menu->setActiveAction(action);
            wait(700);
            click(menu, menu->actionGeometry(action).center());
            wait();
            if (m == 4)
              choice("sweepPathMode", 1);
            choice("supportPlane", 1);
            number("datumOffset", 20);
            button("usePlane");
            axis(1);
          } else
            datum("cutExtrude", 20);
          if (m == 3 || m == 2 || m == 6) {
            tool("rect");
            coord(m == 3 ? 8 : -28, m == 3 ? 17 : 15);
            coord(m == 3 ? 12 : -18, 21);
          } else {
            tool("circle");
            coord(-23, 18);
            coord(-19, 18);
          }
          button("sketchDone");
          if (m != 3)
            number("cutDepth", 4);
          if (m >= 3 && m <= 5)
            check(qobject_cast<QComboBox *>(formChild("profileMode"))
                          ->currentIndex() == m,
                  "shape operation");
          else
            choice("profileMode", m);
          if (m == 2 || m == 5) {
            if (m == 2)
              number("profileValue", 48);
            else
              choice("loftSection", 2);
            number("profileX", -23);
            number("profileY", 18);
          }
          if (m == 4)
            number("profileX", 3);
          wait(680);
          button("cutOk");
          refresh();
          double endRadius = 4 + 4 * std::tan(5 * M_PI / 180);
          double removed =
              m == 1
                  ? 4 * M_PI * (16 + 4 * endRadius + endRadius * endRadius) / 3
              : m == 2 ? 240
              : m == 3 ? 80 * M_PI
              : m == 4 ? 64 * M_PI
              : m == 5 ? 4 * M_PI * (16 + 24 + 36) / 3
                       : 112;
          qInfo().noquote() << "R18 profile" << m << baseline - volume()
                            << "expected" << removed << hint();
          check(feature(2) && attrs(2)["profile_mode"].toInt() == m &&
                    std::abs(baseline - volume() - removed) < .04,
                "profile " + QString::number(m) + " " + hint());
          wait(750);
          action_undo_->trigger();
          verify(1, baseline);
        }
        qInfo("R18 PASS draft twist revolve sweep loft wall volume undo");
        mark("切削到指定曲面，沿视线按 Tab 越过顶面，选择横孔内壁");
        datum("cutExtrude", 20);
        circle(0, 3);
        button("sketchDone");
        choice("cutLimit", 1);
        button("cutOk");
        camera = viewer_->renderer_->GetActiveCamera();
        camera->SetPosition(0, 0, 260);
        camera->SetFocalPoint(0, 0, 10);
        camera->SetViewUp(0, 1, 0);
        viewer_->renderer_->ResetCamera();
        viewer_->render_window_->Render();
        wait(640);
        auto hit = surfacePoint(0, 2, 20);
        mouse(surface, hit, QEvent::MouseMove, Qt::NoButton, Qt::NoButton);
        wait(520);
        QKeyEvent cycle(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
        QApplication::sendEvent(surface, &cycle);
        check(hint().contains("候选"), "Tab selection " + hint());
        wait(850);
        click(surface, hit);
        wait(600);
        double removed = 0;
        for (int i = 0; i < 12000; ++i) {
          double y = (i + .5) / 2000. - 3.;
          removed += std::sqrt(9 - y * y) * (10 - std::sqrt(36 - y * y)) / 1000;
        }
        verify(2, baseline - removed);
        check(attrs(2)["target_kind"].toInt() == 1, "cylindrical termination");
        action_undo_->trigger();
        verify(1, baseline);
        qInfo("R18 PASS occluded Tab cylindrical limit volume");
        mark("重开已保存的盲孔与延伸面切分，复核体积和稳定分区标识");
        check(load_project(archive), "reload extended");
        refresh();
        verify(3, drilled, 2);
        check(groups() == ids, "partition ids");
        qInfo("R18 PASS blind cylinder extension two cells volume shared "
              "interface reload");
        mcpCheck();
        qInfo("part_ui_r05_cut PASS origin invalid profiles blind face "
              "reselect reload MCP");
      } else {
        mark("形状 → 实体 → 拉伸，拾取 XY 顶面，设上侧水平定向");
        button("solidExtrude");
        pick(0, 0, 60);
        choice("edgeOrientation", 2);
        pick(0, 30, 60);
        check(active_sketch_doc_ && viewer_->is_2d_mode(),
              "top face " + hint());
        mark("绘制 30 × 20 mm 矩形，向外拉伸 15 mm，保留内部边界");
        tool("rect");
        coord(-15, -10);
        coord(15, 10);
        button("sketchDone");
        number("cutDepth", 15);
        button("keepInternal");
        button("cutOk");
        verify(1, 369000, 2);
        check(attrs(1)["type"] == "SolidExtrude" &&
                  attrs(1)["normal"].toList().value(2).toDouble() == 1,
              "XY direction");
        mark("凸台回编为 12 mm，取消保留内部边界，检查单体合并");
        secondEdit(1, [](QDialog *d) {
          auto spin = d->findChild<QDoubleSpinBox *>("featureAmount");
          auto keep = d->findChild<QCheckBox *>("keepInternal");
          if (!keep || !keep->isChecked() || !spin || spin->value() != 15)
            return false;
          keep->click();
          spin->setValue(12);
          return true;
        });
        verify(1, 367200);
        mark("XY 偏移基准面 72 mm，使用 Y 参考轴，切到下一面");
        datum("cutExtrude", 72);
        circle(0, 3);
        button("sketchDone");
        choice("cutLimit", 3);
        button("cutOk");
        double holes = M_PI * 9;
        verify(2, 367200 - 72 * holes);
        check(std::abs(attrs(2)["distance"].toDouble() + 72) < .001,
              "next boundary");
        mark("到指定体：偏心圆孔确认后选目标实体，检查贯通深度");
        datum("cutExtrude", 72);
        circle(9, 2);
        button("sketchDone");
        choice("cutLimit", 4);
        button("cutOk");
        view();
        pick(50, 0, 30);
        holes += M_PI * 4;
        verify(3, 367200 - 72 * holes);
        check(attrs(3)["end_condition"] == "UpToBody", "body");
        mark("XY 基准面 30 mm，按每侧 10 mm 对称拉伸并求交");
        datum("solidExtrude", 30);
        tool("rect");
        coord(-20, -15);
        coord(20, 15);
        button("sketchDone");
        choice("extrudeBoolean", 1);
        choice("extrudeExtent", 1);
        button("cutOk");
        verify(4, (1200 - holes) * 20);
        checkBounds(20, 40);
        mark("回编求交为双侧独立深度，第一侧 8 mm，另一侧 12 mm");
        secondEdit(4, [](QDialog *d) {
          auto sides = d->findChild<QComboBox *>("extrudeExtent");
          if (!sides || sides->currentIndex() != 1)
            return false;
          sides->setCurrentIndex(2);
          d->findChild<QDoubleSpinBox *>("featureAmount")->setValue(8);
          d->findChild<QDoubleSpinBox *>("secondDepth")->setValue(12);
          return true;
        });
        verify(4, (1200 - holes) * 20);
        checkBounds(22, 42);
        check(attrs(4)["extent"].toInt() == 2 &&
                  attrs(4)["reverse_depth"].toDouble() == 12 &&
                  attrs(4)["distance"].toDouble() == -8,
              "dual");
        mark("壳 → 拉伸，绘制开放直线生成曲面，实体体积保持不变");
        datum("shellExtrude", 42);
        tool("line");
        coord(-10, 8);
        coord(10, 8);
        button("sketchDone");
        number("cutDepth", 12);
        button("cutOk");
        verify(5, (1200 - holes) * 20);
        checkBounds(22, 54);
        checkShellDisplay(54);
        check(std::abs(attrs(5)["shell_area"].toDouble() - 240) < .001,
              "surface area");
        mark("修改壳拉伸为 15 mm，复核曲面面积 300 mm² 和实体体积");
        secondEdit(5, [](QDialog *d) {
          auto spin = d->findChild<QDoubleSpinBox *>("featureAmount");
          if (!spin)
            return false;
          spin->setValue(15);
          return true;
        });
        verify(5, (1200 - holes) * 20);
        checkBounds(22, 57);
        checkShellDisplay(57);
        check(std::abs(attrs(5)["shell_area"].toDouble() - 300) < .001,
              "shell rebuild");
        mark("保存重开，复核合并、两孔、求交和壳的父子关系");
        reload("machined");
        checkShellDisplay(57);
        for (int i = 1; i <= 5; ++i)
          check(attrs(i)["parent_feature"] == feature(i - 1)->text(0),
                "broken history");
        mcpCheck();
        qInfo("part_ui_r05_solid PASS add next body common symmetric dual "
              "shell edit reload MCP");
      }
      return;
    }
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
      auto command = [&](int index, QString name, int answer = -1,
                         int expected = 2) {
        auto item = feature(index);
        model_tree_->setCurrentItem(item);
        wait(300);
        check(context_object_selector_->currentText() == part()->text(0),
              "feature lost owning part");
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
        const bool multiple = part_tree_->selectedItems().size() > 1;
        connect(&answerTimer, &QTimer::timeout, this, [&] {
          if (auto box = qobject_cast<QMessageBox *>(
                  QApplication::activeModalWidget())) {
            seen = true;
            impact = box->text().contains(feature(expected)->text(0));
            if (multiple && answer >= 0)
              impact &= box->text().contains("已选 2 项") &&
                        box->text().contains("关联实例");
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
        click(&menu, menu.actionGeometry(action).center());
        if (name == "parents" || name == "children") {
          const auto message = console_->toPlainText().section('\n', -1);
          check(
              !seen && message.contains(feature(expected)->text(0)) &&
                  part_tree_->selectedItems().size() ==
                      (name == "parents" ? 3 : 2) &&
                  (name != "parents" || message.contains(feature(1)->text(0))),
              "dependency highlight " + message);
          wait(1350);
        }
        if (answer >= 0)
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
      mark("重建中取消，核对临时结果丢弃、原网格与待生成参数保留");
      auto revision = model_session_.revision();
      auto originalHash = mesh_snapshot_.mesh_sha256;
      bool cancelled = false, busyDuringReplay = false;
      QTimer tick;
      connect(&tick, &QTimer::timeout, this, [&] {
        if (auto stop = findChild<QPushButton *>("cancelRegeneration");
            stop && stop->isVisible()) {
          tick.stop();
          cancelled = true;
          auto state = native_model_rpc("cae_session_get", {});
          busyDuringReplay = state["editor_busy"].toBool() &&
                             state["model_revision"].toInteger() == revision;
          if (record)
            wait(780);
          stop->click();
        }
      });
      tick.start(1);
      feature_action_(feature(0), "regenerate");
      tick.stop();
      check(cancelled && busyDuringReplay &&
                params(feature(0))["pending"].toBool() &&
                model_session_.revision() == revision &&
                prop()["mesh"] == stableMesh &&
                mesh_snapshot_.mesh_sha256 == originalHash &&
                findChild<QLabel *>("rebuildNotice")->text().contains("已取消"),
            "rebuild cancel");
      wait(800);
      qInfo("R16 PASS MCP editor_busy and unchanged revision during "
            "cancellation");
      mark("特征 → 重新生成，检查体积和原截面指派");
      command(0, "regenerate");
      check(!params(feature(0))["pending"].toBool() &&
                std::abs(volume() - original - 100000) < .01 &&
                material == build_materials_block(find_root_item("Materials")),
            "deferred regeneration " + hint());
      const auto chainPath = dir + "/chain250.gmp.yaml";
      check(save_project(chainPath), "save checkpoint");
      auto holeId = key(feature(1)), splitId = key(feature(2));
      mark("在测试副本中载入同父分支，孔与切分分别依赖基本拉伸");
      ModelEdit branch;
      branch.kind = "Features";
      branch.id = core::ObjectId(splitId);
      branch.action = ModelEdit::Patch;
      branch.params = {{"parent_feature", feature(0)->text(0)}};
      ModelEdit archive;
      archive.kind = "Jobs";
      archive.name = "Beam-250";
      archive.params = {{"status", "Completed"},
                        {"input_text", "beam250 snapshot"},
                        {"mesh_sha256", mesh_snapshot_.mesh_sha256}};
      check(apply_model_edits({branch, archive}, ModelSession::Draft).ok,
            "branch fixture");
      model_tree_adapter_->project_document();
      check(find_root_item("Jobs")->childCount() == 1, "missing job snapshot");
      auto archived = params(find_root_item("Jobs")->child(0));
      auto jobId = key(find_root_item("Jobs")->child(0));
      auto preserved = [&] {
        auto job = find_root_item("Jobs")->child(0);
        check(job && key(job) == jobId && params(job) == archived &&
                  key(feature(0)) == parent && key(feature(1)) == holeId &&
                  key(feature(2)) == splitId &&
                  key(instances()->child(0)) == id &&
                  key(instances()->child(1)) == other &&
                  material ==
                      build_materials_block(find_root_item("Materials")),
              "history or stable identity changed");
      };
      auto pair = [&] {
        model_tree_->setCurrentItem(feature(1));
        part_tree_->expandAll();
        wait(300);
        part_tree_->clearSelection();
        for (QTreeWidgetItemIterator i(part_tree_); *i; ++i) {
          auto ref = (*i)->data(0, Qt::UserRole).toString();
          if (ref == holeId || ref == splitId)
            (*i)->setSelected(true);
        }
        check(part_tree_->selectedItems().size() == 2, "feature multi-select");
        wait(550);
      };
      mark("同时选中孔与切分，预览删除影响和关联实例，再取消");
      pair();
      stableMesh = prop()["mesh"];
      command(1, "delete", 0);
      check(prop()["mesh"] == stableMesh, "multi delete cancelled");
      preserved();
      mark("批量抑制两个分支，仅恢复切分，检查孔仍被抑制");
      pair();
      command(1, "suppress", 1);
      check(params(feature(1))["suppressed"].toBool() &&
                params(feature(2))["suppressed"].toBool(),
            "multi suppress");
      command(2, "resume");
      check(params(feature(1))["suppressed"].toBool() &&
                !params(feature(2))["suppressed"].toBool() &&
                groups().size() == 2 && std::abs(volume() - 500000) < .01,
            "sibling restored incorrectly " +
                findChild<QLabel *>("rebuildNotice")->text());
      preserved();
      mark("恢复切削，在两条分支汇合后将其中一个体转为壳，保留另一实体");
      command(1, "resume");
      button("shellFromSolid");
      view();
      pick(5, 0, 30);
      doneTool();
      wait(750);
      auto hasBoth = [&] {
        return feature(3) &&
               params(feature(3))["parent_feature"] == feature(2)->text(0) &&
               params(feature(3))["additional_parents"].toStringList() ==
                   QStringList{feature(1)->text(0)} &&
               groups().size() == 1 && prop()["shell_area"].toDouble() > 0 &&
               prop()["volume"].toDouble() > 0;
      };
      check(hasBoth(), "two parents " + hint() + " " +
                           findChild<QLabel *>("rebuildNotice")->text());
      auto joinId = key(feature(3));
      auto retained = groups();
      mark("测试副本重命名切削，保存重开，显示转壳的父特征并检查树中高亮");
      ModelEdit rename;
      rename.id = core::ObjectId(holeId);
      rename.kind = "Features";
      rename.action = ModelEdit::Rename;
      rename.name = "Web-hole";
      check(apply_model_edits({rename}, ModelSession::Draft).ok,
            "rename support");
      model_tree_adapter_->project_document();
      auto merged = dir + "/joined.gmp.yaml";
      check(hasBoth() && save_project(merged) && load_project(merged) &&
                hasBoth() && feature(1)->text(0) == rename.name,
            "joined reload");
      module_tabs_->setCurrentIndex(1);
      command(3, "query");
      auto scroll = console_->verticalScrollBar();
      check(scroll->value() == scroll->maximum(), "query not visible");
      check(console_->toPlainText().section('\n', -1).contains("Web-hole"),
            "feature query");
      command(3, "parents");
      mark("抑制切削，检查转壳随之抑制，另一条切分分支仍有效");
      command(1, "suppress", 1, 3);
      check(params(feature(3))["suppressed"].toBool() &&
                !params(feature(2))["suppressed"].toBool() &&
                groups().size() == 2,
            "joined suppression " +
                findChild<QLabel *>("rebuildNotice")->text());
      mark("直接恢复转壳，自动恢复父项，检查保留的体域和历史作业");
      command(3, "resume");
      check(hasBoth() && groups() == retained && key(feature(3)) == joinId &&
                !params(feature(1))["suppressed"].toBool(),
            "joined resume " + findChild<QLabel *>("rebuildNotice")->text());
      preserved();
      qInfo("R16B PASS mixed shell dual parents rename save reopen tree "
            "cascade retained ID");
      mcpCheck();
      mark("删除转壳，核对两个体域恢复，抑制切分准备检查失效引用");
      command(3, "delete", 1, 3);
      check(!feature(3) && groups().size() == 2, "remove conversion");
      command(2, "suppress", 1);
      mark("测试原定向边锚点在 220 mm 的分支，缩短至 150 mm，仅定向边失效");
      ModelEdit edge;
      edge.kind = "Features";
      edge.id = core::ObjectId(holeId);
      edge.action = ModelEdit::Patch;
      auto edgeRef = params(feature(1))["orientation_edge"].toList();
      check(edgeRef.size() == 2, "reference edge missing");
      edgeRef[0] = QVariantList{5., 40., 220.};
      edge.params = {{"orientation_edge", edgeRef}};
      check(apply_model_edits({edge}, ModelSession::Draft).ok,
            "orientation fixture");
      stableMesh = prop()["mesh"];
      revision = model_session_.revision();
      dialog("extrudeDialog", 250, 150, [&] { openRow(parent); });
      auto edgeNote = findChild<QLabel *>("rebuildNotice");
      check(edgeNote->property("failedReference") == "edge" &&
                edgeNote->text().contains("定向边失效") &&
                prop()["mesh"] == stableMesh &&
                model_session_.revision() == revision,
            "edge marker " + edgeNote->text());
      wait(1300);
      mark("保留 150 mm 更改，自动抑制失败项，手工抑制的分支仍保持原状");
      button("keepRebuild");
      check(params(feature(0))["distance"].toDouble() == 150 &&
                params(feature(1))["regeneration_failed"].toBool() &&
                params(feature(2))["suppressed"].toBool() &&
                !params(feature(2))["regeneration_failed"].toBool(),
            "keep failure");
      preserved();
      mark("改回 250 mm，自动恢复孔，保留手工抑制的切分");
      dialog("extrudeDialog", 150, 250, [&] { openRow(parent); });
      check(!params(feature(1))["suppressed"].toBool() &&
                params(feature(2))["suppressed"].toBool(),
            "automatic resume");
      preserved();
      mark("延迟提交 150 mm 失败，撤销更改并清除未生成参数");
      defer = true;
      dialog("extrudeDialog", 250, 150, [&] { openRow(parent); });
      defer = false;
      command(0, "regenerate");
      button("discardRebuild");
      check(!params(feature(0))["pending"].toBool() &&
                params(feature(0))["distance"].toDouble() == 250,
            "undo delayed change");
      stableMesh = prop()["mesh"];
      revision = model_session_.revision();
      preserved();
      qInfo("R16 PASS undo keep changes automatic resume");
      mark("缩短至 60 mm，定位失效特征和原支承点，保持上次成功几何");
      dialog("extrudeDialog", 250, 60, [&] { openRow(parent); });
      auto note = findChild<QLabel *>("rebuildNotice");
      check(note->text().contains("父面引用失效") &&
                note->property("failedReference") == "face" &&
                model_tree_->currentItem() == feature(1),
            "failure location " + note->text());
      wait(1050);
      check(note->property("repairCount").toInt() == 1 &&
                note->text().contains("已暂存"),
            "staged branch");
      mark("预览短梁并取消重选，核对原文件、模型版本和作业快照");
      button("reselectSupport");
      wait(700);
      button("opCancel");
      check(model_session_.revision() == revision &&
                prop()["mesh"] == stableMesh && note->isVisible(),
            "cancel repair");
      preserved();
      mark("重新拾取腹板与竖边，保留原孔草图，确认重建 60 mm 短梁");
      button("reselectSupport");
      view();
      pick(5, 0, 30);
      pick(5, 40, 30);
      check(active_sketch_doc_ && active_sketch_doc_->entity_count() == 1,
            "recovered sketch " + hint());
      button("sketchDone");
      button("cutOk");
      check(params(feature(0))["distance"].toDouble() == 60 &&
                prop()["mesh"] != stableMesh &&
                std::abs(volume() - (original - 280000)) < .01 &&
                note->text().contains("成功"),
            "short beam " + note->text() + hint());
      preserved();
      wait(900);
      mark("另存重开，复核分支、旧作业快照及未改实例的标识");
      auto repaired = dir + "/repaired.gmp.yaml";
      check(save_project(repaired) && load_project(repaired),
            "repaired reload");
      preserved();
      check(params(feature(2))["parent_feature"] == feature(0)->text(0) &&
                params(feature(2))["suppressed"].toBool(),
            "branch persistence");
      wait(750);
      mcpCheck();
      qInfo("E02B PASS branch staged rebind rollback commit reload");
      qInfo("R16 PASS cancellation siblings multi-select edge face repair "
            "stable IDs job snapshot MCP");
      mark("重开 250 mm 链式模型，核对旧分支未写回原工程");
      check(load_project(chainPath) && !find_root_item("Jobs")->childCount() &&
                params(feature(2))["parent_feature"] == feature(1)->text(0),
            "restore chain");
      module_tabs_->setCurrentIndex(1);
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
    auto variables = [&] { return surface->window()->findChild<QWidget *>("viewerArrays") != nullptr; };
    check(!variables(), "Part must hide mesh arrays");
    module_tabs_->setCurrentIndex(9);
    wait(820);
    check(!variables(), "Mesh must start without scalar arrays");
    check(!findChild<QAction *>("meshDataArrays"), "old viewport toggle");
    module_tabs_->setCurrentIndex(11);
    wait(850);
    auto field = findChild<QComboBox *>("caePrimaryField");
    check(!variables() && field && field->isVisible() &&
              field->count() > 0,
          QString("Visualization primary field selector: legacy=%1 visible=%2 "
                  "entries=%3")
              .arg(variables())
              .arg(field && field->isVisible())
              .arg(field ? field->count() : -1));
    module_tabs_->setCurrentIndex(1);
    wait(1100);
    check(!variables() && viewer_->stage_data_visible(),
          "Part view restore failed");
  }
  qInfo("part_ui_a_%s PASS", beam ? "beam" : "sketch");
}
} // namespace gmp
