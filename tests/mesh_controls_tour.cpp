#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "../src/ViewportInternal.h"
#include "UiTourRecording.h"
#include "gmp/GmshPanel.h"
#include "gmp/MainWindow.h"
#include "gmp/MoosePanel.h"
#include "gmp/PropertyEditor.h"
#include "gmp/VtkViewer.h"
#include <QScopeGuard>
#include <QVTKOpenGLNativeWidget.h>
#include <QtWidgets>
#include <stdexcept>
#include <vtkActor.h>
#include <vtkActorCollection.h>
#include <vtkCamera.h>
#include <vtkDataSetMapper.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkRendererCollection.h>

namespace gmp {
void MainWindow::run_mesh_controls_contract(const QString &dir, MeshTour tour) {
  const bool warped = tour == MeshTour::WarpedMillion;
  const bool solid = warped || tour == MeshTour::SolidMillion;
  const bool million = solid || tour == MeshTour::Million;
  const bool reopen = tour == MeshTour::Reopen;
  const bool setsTour = tour == MeshTour::SeedSets;
  const bool splitRims = tour == MeshTour::SplitRims;
  const bool pinnedSweep = tour == MeshTour::PinnedSweep || splitRims;
  const bool bore = tour == MeshTour::BoreSweep || setsTour || pinnedSweep;
  const bool pinnedSeeds = tour == MeshTour::PinnedSeeds;
  const bool mixedSeeds = tour == MeshTour::MixedSeeds;
  const bool dual = tour == MeshTour::DoubleSweep || mixedSeeds;
  const bool biasSweep = tour == MeshTour::BiasSweep;
  const bool oppositeSweep = tour == MeshTour::OppositeSweep;
  const bool pathSweep = tour == MeshTour::PathSweep;
  const bool shapeSweep = tour == MeshTour::ShapeSweep;
  const bool mixedSweep = tour == MeshTour::MixedSweep;
  const bool mixedOrder = mixedSweep || tour == MeshTour::MixedTet;
  const bool mixed = tour == MeshTour::HexSweep;
  const bool swept = mixed || tour == MeshTour::WedgeSweep;
  const bool quadratic = swept || tour == MeshTour::Quadratic;
  const QString family = mixed ? "HEX27" : swept ? "WEDGE18" : "TET10";
  const bool deviation = tour == MeshTour::Deviation || quadratic;
  const bool hole = mixedOrder || tour == MeshTour::Free ||
                    tour == MeshTour::Quality || deviation;
  const bool extended = tour != MeshTour::Sweep && tour != MeshTour::Free;
  action_new_->trigger();
  QString stage = warped          ? "warped_hex"
                  : solid         ? "bulk_hex"
                  : million       ? "million"
                  : splitRims     ? "split_rims"
                  : pinnedSweep   ? "pinned_sweep"
                  : pinnedSeeds   ? "pinned_seeds"
                  : mixedSeeds    ? "mixed_seeds"
                  : setsTour      ? "seed_sets"
                  : bore          ? "bore_sweep"
                  : dual          ? "double_sweep"
                  : biasSweep     ? "bias_sweep"
                  : oppositeSweep ? "opposite_sweep"
                  : pathSweep     ? "path_sweep"
                  : shapeSweep    ? "shape_sweep"
                  : mixedOrder    ? (mixedSweep ? "mixed_sweep" : "mixed_tet")
                  : reopen        ? "reopen"
                  : swept         ? family.toLower()
                  : deviation     ? "deviation"
                  : extended      ? (hole ? "quality" : "seeds")
                                  : (hole ? "free" : "sweep"),
          clip = dir + "/" + stage, path = clip + ".msh";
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
    if (extended)
      qInfo().noquote() << (warped          ? "E04AE"
                            : solid         ? "E04AD"
                            : million       ? "E04AC"
                            : splitRims     ? "E04V"
                            : pinnedSweep   ? "E04U"
                            : pinnedSeeds   ? "E04T"
                            : mixedSeeds    ? "E04S"
                            : setsTour      ? "E04R"
                            : bore          ? "E04Q"
                            : dual          ? "E04P"
                            : biasSweep     ? "E04O"
                            : oppositeSweep ? "E04N"
                            : pathSweep     ? "E04M"
                            : shapeSweep    ? "E04L"
                            : mixedOrder    ? "E04J"
                            : reopen        ? "E04G"
                            : swept         ? "E04I"
                            : quadratic     ? "E04H"
                            : deviation     ? "E04F"
                                            : "R21")
                        << title;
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
    QElapsedTimer timing;
    if (million)
      timing.start();
    for (auto t : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
      QMouseEvent e(t, p, global, b,
                    t == QEvent::MouseButtonPress ? b : Qt::NoButton, mods);
      QApplication::sendEvent(x, &e);
    }
    if (million)
      qInfo() << (warped  ? "E04AE click ms"
                  : solid ? "E04AD click ms"
                          : "E04AC click ms")
              << x->objectName() << timing.elapsed();
    wait();
  };
  auto button = [&](QString id) {
    auto b = get(id);
    check(b->isEnabled(), "disabled " + id);
    click(b, qobject_cast<QCheckBox *>(b) ? QPoint(9, b->height() / 2)
                                          : b->rect().center());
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
  auto pick = [&](double x, double y, double z, bool add = false,
                  bool remove = false) {
    auto r = viewer_->renderer_;
    r->SetWorldPoint(x, y, z, 1);
    r->WorldToDisplay();
    auto p = r->GetDisplayPoint();
    auto size = viewer_->render_window_->GetSize();
    click(view,
          {qRound(p[0] * view->width() / size[0]),
           qRound((size[1] - 1 - p[1]) * view->height() / size[1])},
          Qt::LeftButton,
          remove ? Qt::ControlModifier
          : add  ? Qt::ShiftModifier
                 : Qt::NoModifier);
  };
  auto done = [&]() { click(view, view->rect().center(), Qt::MiddleButton); };
  auto both = [&]() {
    pick(15, 10, 5);
    pick(45, 10, 5, true);
    done();
  };
  QDir().mkpath(dir);
  auto mcp = [&] {
    mark("从独立 MCP 进程核对当前网格工程、对象和版本");
    QString error;
    check(!action_mcp_bridge_->isChecked() && !allow_model_writes_->isChecked(),
          "isolated tour");
    check(start_mcp_bridge(0, &error), "MCP bridge " + error);
    const auto cleanup = qScopeGuard([&] { stop_mcp_bridge(); });
    auto revision = model_session_.revision();
    button("caeExchange");
    QPointer<QWidget> test = get("mcpTest");
    button("mcpTest");
    QElapsedTimer time;
    time.start();
    while (test && !test->isEnabled() && time.elapsed() < 17000)
      wait(150);
    check(test && test->isVisible() && test->isEnabled(), "MCP timeout");
    auto report = test->window()->findChild<QLabel *>("caeMessage")->text();
    qInfo().noquote() << report;
    check(report.contains("MCP 只读自测通过") &&
              report.endsWith(QString("版本 %1").arg(revision)) &&
              !allow_model_writes_->isChecked() &&
              model_session_.revision() == revision,
          "MCP " + report);
    wait(1250);
    button("caeClose");
  };
  auto verify = [&](int scope) {
    button("meshVerify");
    combo("verifyScope", scope);
    pick(10, 8, 10);
    done();
    button("verifyHighlight");
    auto label = get("verifySummary");
    check(label->property("tested").toInt() > 0 &&
              label->property("errors").toInt() == 0,
          "verify");
    return label->property("tested").toInt();
  };
  auto saveAs = [&](const QString &target) {
    check(!QFileInfo::exists(target) &&
              QDir().mkpath(QFileInfo(target).absolutePath()),
          "new project destination");
    const bool nativeDisabled =
        QApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    const auto restore = qScopeGuard([=] {
      QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, nativeDisabled);
    });
    QTimer::singleShot(100, this, [=] {
      auto dialog =
          qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
      if (!dialog)
        return;
      dialog->setDirectory(QFileInfo(target).absolutePath());
      dialog->selectFile(QFileInfo(target).fileName());
      QTimer::singleShot(recording ? 1200 : 110, dialog, [dialog] {
        QMetaObject::invokeMethod(dialog, "accept");
      });
      QTimer::singleShot(5000, dialog, &QDialog::reject);
    });
    action_save_as_->trigger();
    wait();
    check(QFileInfo(target).isFile() &&
              QFileInfo(project_path_) == QFileInfo(target),
          "save as " + target);
  };
  if (million) {
    // Three long columns, including both outer boundaries. The offset
    // distinguishes file labels from zero-based VTK rows on every page.
    QFile file(path);
    check(file.open(QIODevice::WriteOnly), "write million mesh");
    QTextStream out(&file);
    const int side = solid ? 100 : 1000, layers = solid ? 100 : 1;
    const int stride = side + 1, plane = stride * stride;
    const int nodeCount = plane * (solid ? layers + 1 : 1);
    out << "$MeshFormat\n2.2 0 8\n$EndMeshFormat\n$PhysicalNames\n1\n"
        << (solid ? "3 1 \"Block\"" : "2 1 \"Plate\"")
        << "\n$EndPhysicalNames\n$Nodes\n"
        << nodeCount << "\n";
    for (int k = 0; k <= (solid ? layers : 0); ++k)
      for (int j = 0; j <= side; ++j)
        for (int i = 0; i <= side; ++i) {
          double x = i + 15 * ((i > 0) + (i >= side / 2) + (i >= side));
          const int node = 1 + plane * k + stride * j + i;
          double y = j, z = k;
          if (warped) {
            // Reproducible, independent nodal displacements. Preserve three
            // single-corner distortions for hand-checkable interior/last rows.
            auto inCell = [&](int u, int v, int w) {
              return i >= u && i <= u + 1 && j >= v && j <= v + 1 && k >= w &&
                     k <= w + 1;
            };
            if (inCell(25, 50, 50) || inCell(49, 50, 50) ||
                inCell(99, 99, 99)) {
              if (i == 25 && j == 50 && k == 50)
                x += .125;
              if ((i == 50 && j == 50 && k == 50) ||
                  (i == 100 && j == 100 && k == 100))
                x -= .125;
            } else {
              quint32 state = node;
              auto jitter = [&]() {
                state = state * 1664525u + 1013904223u;
                return (int(state >> 26) - 32) / 1000.;
              };
              x += jitter();
              y += jitter();
              z += jitter();
            }
          } else if (solid && i == 25 && j == 50 && k == 50)
            x += .125;
          out << node << " " << x << " " << y << " " << z << "\n";
        }
    out << "$EndNodes\n$Elements\n1000000\n";
    QStringList expected;
    for (int k = 0; k < layers; ++k)
      for (int j = 0; j < side; ++j)
        for (int i = 0; i < side; ++i) {
          const int n = 1 + plane * k + stride * j + i,
                    tag = 38 + (k * side + j) * side + i;
          out << tag << (solid ? " 5 2 1 1" : " 3 2 1 1");
          for (int layer = 0; layer <= (solid ? 1 : 0); ++layer) {
            const int a = n + plane * layer;
            out << " " << a << " " << a + 1 << " " << a + stride + 1 << " "
                << a + stride;
          }
          out << "\n";
          if (i == 0 || i == side / 2 - 1 || i == side - 1)
            expected << QString::number(tag);
        }
    const int flagged = solid ? 30000 : 3000;
    check(expected.size() == flagged, "expected slab labels");
    out << "$EndElements\n";
    out.flush();
    check(out.status() == QTextStream::Ok, "write mesh");
    file.close();
    upsert_mesh_item(path);
    moose_panel_->set_mesh_path(path);
    module_tabs_->setCurrentIndex(9);
    mesh_work_window_->hide();
    module_work_window_->hide();
    main_split_->setSizes({236, width() - 236, 0});
    vertical_split_->setSizes({height() - 156, 126});
    viewer_->set_mesh_file(path);
    check(viewer_->mesh_grid_ &&
              viewer_->mesh_grid_->GetNumberOfCells() == 1000000 &&
              viewer_->mesh_grid_->GetNumberOfPoints() == nodeCount &&
              viewer_->mesh_grid_->GetCellType(0) ==
                  (solid ? VTK_HEXAHEDRON : VTK_QUAD),
          "million grid");
    auto camera = viewer_->renderer_->GetActiveCamera();
    camera->ParallelProjectionOn();
    if (solid) {
      camera->SetPosition(200, -175, 300);
      camera->SetFocalPoint(72.5, 50, 50);
      camera->SetViewUp(0, 0, 1);
    } else {
      camera->SetPosition(522.5, 500, 2000);
      camera->SetFocalPoint(522.5, 500, 0);
      camera->SetViewUp(0, 1, 0);
    }
    viewer_->renderer_->ResetCamera();
    camera->Zoom(solid ? 1.04 : 1.3);
    viewer_->render_window_->Render();
    wait();
    if (recording) {
      // The tool window may drift outside the recorded client area when the
      // window manager moves the main window. Keep the row labels in frame.
      connect(&recorder, &QTimer::timeout, &recorder, [this] {
        auto dialog = findChild<QDialog *>("meshVerifyDialog");
        if (dialog && dialog->isVisible() &&
            !rect().contains(mapFromGlobal(dialog->mapToGlobal(QPoint()))))
          dialog->move(mapToGlobal(QPoint(10, 60)));
      });
      recordTourWindow(this, recorder, clock, pointer, clip);
    }
    mark(warped  ? "三向扰动节点，检查百万变形六面体"
         : solid ? "百万六面体网格，三层细长带贯穿整个实体"
                 : "百万四边形网格，三列单元的长宽比为十六");
    wait(1600);
    mark("网格验证，读取完整网格并计算质量");
    button("meshVerify");
    mark("点选整个部件，按中键进入验证对话框");
    if (solid)
      check(!viewer_->property("verifyReused").toBool(), "cold inspection");
    if (solid)
      pick(72.5, 50.5, 100);
    else
      pick(521.5, 500.5, 0);
    check(
        qobject_cast<QLabel *>(get("verifyPrompt"))->text().contains("1000000"),
        "full selection");
    done();
    auto summary = get("verifySummary");
    auto result = qobject_cast<QTableWidget *>(get("verifyResults"));
    auto tags = [&] {
      return viewer_->property("verifyHighlighted").toStringList();
    };
    auto stats = [&](int warnings) {
      check(summary->property("tested").toInt() == 1000000 &&
                summary->property("errors").toInt() == 0 &&
                summary->property("highlightedWarnings").toInt() == warnings &&
                summary->property("highlighted").toInt() == warnings &&
                (warped ? summary->property("worstAspect").toDouble() > 16 &&
                              summary->property("worstAspect").toDouble() < 18
                        : summary->property("worstAspect").toDouble() == 16),
            "statistics " + qobject_cast<QLabel *>(summary)->text());
    };
    mark(solid ? "长宽比大于十，高亮三万个细长单元"
               : "默认长宽比大于十，高亮三千个异常单元");
    button("verifyHighlight");
    stats(flagged);
    check(tags() == expected && (warped ? console_->toPlainText().contains(
                                              "平均 1.54274 · 最差 16.9137")
                                        : console_->toPlainText().contains(
                                              solid ? "平均 1.45 · 最差 16"
                                                    : "平均 1.045 · 最差 16")),
          "all aspect labels and mean");

    auto actors = viewer_->renderer_->GetActors();
    actors->InitTraversal();
    bool visibleWarning = false;
    while (auto actor = actors->GetNextActor()) {
      auto prop = actor->GetProperty();
      auto edge = prop->GetEdgeColor();
      auto fill = prop->GetColor();
      if (actor->GetVisibility() && prop->GetEdgeVisibility() &&
          fill[0] > .95 && fill[1] > .75 && fill[2] < .2 && edge[0] > .65 &&
          edge[1] > .5 && edge[2] < .2)
        visibleWarning = true;
    }
    check(visibleWarning, "dense warning contours lost their color");
    auto pages = qobject_cast<QSpinBox *>(get("verifyPage"));
    check(pages->maximum() == flagged / 200, "aspect pages");
    auto tab = qobject_cast<QTabWidget *>(get("verifyTabs"))->tabBar();
    mark("尺寸指标，启用最短边小于一点一");
    click(tab, tab->tabRect(1).center());
    button("enableShortest");
    auto limit = qobject_cast<QDoubleSpinBox *>(get("verifyShortest"));
    limit->setValue(1.1);
    wait();
    mark("联合检查，百万条结果共五千页");
    button("verifyHighlight");
    stats(1000000);
    check(pages->maximum() == 5000 && result->rowCount() == 200,
          "million pages");
    auto ids = tags();
    check(ids.size() == 1000000, "million labels");
    for (int i = 0; i < 1000000; ++i)
      if (ids.at(i).toInt() != 38 + i)
        check(false, "unexpected tag " + ids.at(i));
    ids = {};
    if (solid) {
      mark("翻到两千五百二十六页，查看实体内部");
      pages->setValue(2526);
      wait();
      mark("定位微小变形的内部单元，复核最短边");
      auto skewed = result->item(25, 0);
      result->scrollToItem(skewed, QAbstractItemView::PositionAtTop);
      wait();
      check(skewed->text() == "505063" &&
                result->item(25, 2)->text().contains("最短边 0.875"),
            "irregular brick");
      click(result->viewport(), result->visualItemRect(skewed).center());
      check(viewer_->property("verifyLocated").toInt() == 505063,
            "skewed location");
      if (warped)
        check(console_->toPlainText().contains("最小雅可比行列式 0.109375"),
              "warped Jacobian");
      mark("定位内部细长单元，检查两项超限原因");
      auto inside = result->item(49, 0);
      result->scrollToItem(inside, QAbstractItemView::PositionAtTop);
      wait();
      check(inside->text() == "505087" &&
                result->item(49, 2)->text().contains("最短边 1") &&
                result->item(49, 2)->text().contains("长宽比 16"),
            "interior cell omitted");
      click(result->viewport(), result->visualItemRect(inside).center());
      check(viewer_->property("verifyLocated").toInt() == 505087,
            "interior location");
      check(view->grab().save(dir + "/interior.png"), "save interior view");
      wait(1000);
    }
    mark("改动阈值但暂不高亮，末页保留上次检查结果");
    limit->setValue(.5);
    pages->setValue(5000);
    wait();
    check(result->rowCount() == 200 && result->item(0, 0)->text() == "999838" &&
              result->item(199, 0)->text() == "1000037" &&
              result->item(199, 2)->text().contains("最短边 1") &&
              result->item(199, 2)->text().contains("长宽比 16"),
          "last page");
    mark("滚到末行，按七位文件编号定位单元");
    auto item = result->item(199, 0);
    check(result->columnWidth(0) >=
              result->fontMetrics().horizontalAdvance(item->text()) + 8,
          "clipped label");
    result->scrollToItem(item, QAbstractItemView::PositionAtBottom);
    wait();
    click(result->viewport(), result->visualItemRect(item).center());
    check(viewer_->property("verifyLocated").toInt() == 1000037, "last cell");
    mark(solid ? "应用新阈值，把三万项保存为细长集"
               : "应用新条件，创建三千个单元的细长集");
    button("verifyCreateSet");
    qobject_cast<QLineEdit *>(get("verifySetName"))->setText("Slender");
    button("verifyHighlight");
    stats(flagged);
    check(tags() == expected && pages->value() == 1 &&
              pages->maximum() == flagged / 200 &&
              !result->item(0, 2)->text().contains("最短边"),
          "refresh");
    mark("关闭验证，检查视口恢复");
    button("verifyDismiss");
    check(tags().empty() && viewer_->actor_->GetVisibility(), "clear");
    mark(solid ? "重新打开细长集，核对全部三万个原始编号"
               : "回选细长集，核对全部三千个原始编号");
    button("verifySavedSets");
    if (solid)
      check(viewer_->property("verifyReused").toBool(), "unchanged grid reuse");
    check(tags() == expected && pages->maximum() == flagged / 200, "recall");
    pages->setValue(flagged / 200);
    wait();
    check(result->item(199, 0)->text() == "1000037" &&
              result->item(199, 2)->text() == "Slender",
          "set last");
    button("verifyDismiss");
    if (warped)
      qInfo() << "E04AE PASS warped HEX8 1000000 aspect 30000 mean 1.54274 "
                 "worst 16.9137 shortest 1000000 "
                 "pages 150 5000 150 Slender";
    else if (solid)
      qInfo() << "E04AD PASS HEX8 1000000, aspect 30000 mean 1.45 worst 16, "
                 "shortest 1000000, pages 150 5000 150, tag 1000037, Slender";
    else
      qInfo() << "E04AC PASS QUAD4 1000000, aspect 3000 mean 1.045 worst 16, "
                 "shortest 1000000, pages 15 5000 15, tag 1000037, Slender";
    mcp();
    qInfo() << (warped  ? "mesh_ui_e04_warped_hex PASS"
                : solid ? "mesh_ui_e04_bulk_hex PASS"
                        : "mesh_ui_e04_million PASS");
    return;
  }
  if (reopen) {
    const auto project = qEnvironmentVariable("GMP_E04_REOPEN");
    check(QFileInfo(project).isFile(), "missing saved fixture");
    module_tabs_->setCurrentIndex(9);
    mesh_work_window_->hide();
    module_work_window_->hide();
    main_split_->setSizes({236, width() - 236, 0});
    vertical_split_->setSizes({height() - 156, 126});
    wait();
    if (recording)
      recordTourWindow(this, recorder, clock, pointer, clip);
    auto openProject = [&](const QString &file) {
      action_open_->trigger();
      wait();
      auto dialog = qobject_cast<QFileDialog *>(get("databaseFileDialog"));
      dialog->setDirectory(QFileInfo(file).absolutePath());
      dialog->selectFile(QFileInfo(file).fileName());
      wait(1200);
      check(QMetaObject::invokeMethod(dialog, "accept"), "open selection");
      wait(900);
      check(QFileInfo(project_path_) == QFileInfo(file), "project path");
      module_tabs_->setCurrentIndex(9);
      wait();
      auto root = find_root_item("Mesh");
      check(root && root->childCount() == 1, "project mesh");
      auto params =
          root->child(0)->data(0, PropertyEditor::kParamsRole).toMap();
      check(QFileInfo(viewer_->current_file()) ==
                    QFileInfo(params["path"].toString()) &&
                viewer_->actor_,
            "restored mesh");
      return params;
    };
    mark("新进程从文件菜单打开已搬迁的带孔件工程");
    auto original = openProject(project);
    auto recalled = [&] {
      button("verifySavedSets");
      auto list = qobject_cast<QComboBox *>(get("verifySets"));
      check(list->currentText() == "BoreGap", "persisted selection");
      auto tags = viewer_->property("verifyHighlighted").toStringList();
      check(tags.size() > 0, "empty member list");
      wait(1000);
      button("verifyDismiss");
      return tags;
    };
    mark("网格模块直接回选 BoreGap，核对所有单元编号");
    const auto tags = recalled();
    auto inspect = [&](bool available) {
      button("meshVerify");
      combo("verifyScope", 0);
      pick(10, 8, 10);
      done();
      auto tabs = qobject_cast<QTabWidget *>(get("verifyTabs"))->tabBar();
      auto tab = [&](int i) { click(tabs, tabs->tabRect(i).center()); };
      if (available) {
        for (auto box : qobject_cast<QTabWidget *>(get("verifyTabs"))
                            ->currentWidget()
                            ->findChildren<QCheckBox *>())
          if (box->isVisible() && box->isChecked())
            button(box->objectName());
        tab(2);
        if (qobject_cast<QCheckBox *>(get("verifyWarnings"))->isChecked())
          button("verifyWarnings");
      }
      tab(1);
      auto rule = qobject_cast<QCheckBox *>(get("enableDeviation"));
      check(rule->isEnabled() == available, "geometry availability");
      if (!available) {
        check(!get("verifyDeviation")->isEnabled(), "disabled control");
        wait(850);
        button("verifyHighlight");
        check(get("verifySummary")->property("deviationCount").toInt() == 0 &&
                  get("verifySummary")->property("tested").toInt() > 0,
              "fallback metrics");
        button("verifyDismiss");
        return QJsonObject{};
      }
      if (!rule->isChecked())
        button("enableDeviation");
      qobject_cast<QDoubleSpinBox *>(get("verifyDeviation"))->setValue(.02);
      wait(500);
      button("verifyHighlight");
      auto summary = get("verifySummary");
      const auto measured =
          viewer_->property("verifyHighlighted").toStringList();
      check(measured == tags &&
                summary->property("highlightedWarnings").toInt() == tags.size(),
            "restored deviation tags");
      QJsonObject result{
          {"threshold", .02},
          {"elements", summary->property("tested").toInt()},
          {"measured", summary->property("deviationCount").toInt()},
          {"mean", summary->property("deviationMean").toDouble()},
          {"worst", summary->property("deviationWorst").toDouble()},
          {"tags", QJsonArray::fromStringList(measured)}};
      wait(850);
      button("verifyDismiss");
      return result;
    };
    mark("从保存的原几何重新计算偏差，核对 0.02 阈值");
    const auto baseline = inspect(true);
    mark("另存为独立副本，重新打开并回选单元集");
    const auto copy = dir + "/复核副本/PlateCopy.gmp.yaml";
    saveAs(copy);
    auto duplicate = openProject(copy);
    const auto parent = duplicate.value("parent_brep").toString();
    const auto local = QFileInfo(copy).canonicalPath() + "/";
    for (const auto &key : {"path", "parent_brep"}) {
      QFileInfo asset(duplicate.value(key).toString());
      check(asset.isFile() && !asset.isSymLink() &&
                asset.canonicalFilePath().startsWith(local) &&
                asset != QFileInfo(original.value(key).toString()),
            "independent copy " + QString(key));
    }
    check(recalled() == tags, "copy changed selection");
    mark("在临时副本中移走原几何，检查禁用与普通验证");
    QFile file(parent);
    const auto len = file.size();
    check(file.rename(parent + ".hold"), "hide geometry");
    inspect(false);
    check(file.rename(parent), "restore geometry");
    mark("改动几何文件，确认拒绝使用摘要不匹配的内容");
    check(file.open(QIODevice::Append) && file.write("changed") == 7,
          "modify geometry");
    file.close();
    inspect(false);
    check(file.resize(len), "restore content");
    mark("还原文件重新验证，比较编号、平均值和最大值");
    auto again = inspect(true);
    check(again == baseline, "copy drift");
    QFile report(dir + "/reopened.json");
    check(report.open(QIODevice::WriteOnly) &&
              report.write(QJsonDocument(again).toJson()) > 0,
          "reopen report");
    report.close();
    mcp();
    qInfo("E04G PASS independent process, %d labels, moved project, Save As, "
          "missing, changed and restored BREP",
          int(tags.size()));
    qInfo("mesh_ui_e04_reopen PASS");
    return;
  }
  if (tour == MeshTour::MixedTet) {
    QFile joined(dir + "/joined.geo");
    check(joined.open(QIODevice::WriteOnly), "shared face fixture");
    joined.write(R"(SetFactory("OpenCASCADE");
Box(1)={0,0,0,30,20,10}; Box(2)={30,0,0,30,20,10};
v()=BooleanFragments{Volume{1};Delete;}{Volume{2};Delete;};
)");
    joined.close();
    check(gmsh_panel_->import_geometry(joined.fileName(), false),
          "joined fixture");
    module_tabs_->setCurrentIndex(9);
    wait();
    button("mcType");
    pick(10, 10, 10);
    done();
    combo("mcOrder", 1);
    check(message().contains("共用边界") && !get("mcOK")->isEnabled(),
          "hanging nodes allowed");
    button("mcCancel");
    button("mcType");
    button("mcAll");
    done();
    combo("mcOrder", 1);
    check(get("mcOK")->isEnabled(), "common order blocked");
    button("mcCancel");
    qInfo("E04J PASS incompatible common boundary rejected, common order "
          "enabled");
    action_new_->trigger();
  }
  QFile geo(clip + ".geo");
  check(geo.open(QIODevice::WriteOnly | QIODevice::Truncate), "fixture");
  geo.write("SetFactory(\"OpenCASCADE\");\n");
  geo.write(
      splitRims     ? R"(Box(1)={0,0,0,30,24,10}; Box(2)={30,0,0,30,24,10};
For k In {0:3}
  Circle(101+k)={15,12,-1,5,k*Pi/2,(k+1)*Pi/2};
  Ellipse(201+k)={45,12,-1,7,4,k*Pi/2,(k+1)*Pi/2};
EndFor
Curve Loop(101)={101,102,103,104}; Plane Surface(101)={101};
Curve Loop(201)={201,202,203,204}; Plane Surface(201)={201};
a()=Extrude{0,0,12}{Surface{101};};
b()=Extrude{0,0,12}{Surface{201};};
l()=BooleanDifference{Volume{1};Delete;}{Volume{a(1)};Delete;};
r()=BooleanDifference{Volume{2};Delete;}{Volume{b(1)};Delete;};
v()=BooleanFragments{Volume{l()};Delete;}{Volume{r()};Delete;};
Recursive Delete { Curve{102:104,202:204}; }
Physical Volume("Left")={v(0)}; Physical Volume("Right")={v(1)};
)"
      : pinnedSeeds ? R"(Rectangle(1)={0,0,0,30,20};
Physical Surface("Pinned")={1};
)"
      : bore        ? R"(Box(1)={0,0,0,30,24,10}; Box(2)={30,0,0,30,24,10};
Cylinder(3)={15,12,-1,0,0,12,5};
Disk(40)={45,12,-1,7,4};
b()=Extrude{0,0,12}{Surface{40};};
l()=BooleanDifference{Volume{1};Delete;}{Volume{3};Delete;};
r()=BooleanDifference{Volume{2};Delete;}{Volume{b(1)};Delete;};
v()=BooleanFragments{Volume{l()};Delete;}{Volume{r()};Delete;};
Physical Volume("Left")={v(0)}; Physical Volume("Right")={v(1)};
)"
      : mixedOrder
          ? R"(Box(1)={0,0,0,44,24,10}; Cylinder(2)={22,12,-1,0,0,12,5};
v()=BooleanDifference{Volume{1};Delete;}{Volume{2};Delete;};
w()=Translate{54,0,0}{Duplicata{Volume{v()};}};
Physical Volume("Left")={v()}; Physical Volume("Right")={w()};
)"
      : hole ? "Box(1)={0,0,0,44,24,10}; Cylinder(2)={22,12,-1,0,0,12,5};\n"
               "v()=BooleanDifference{Volume{1};Delete;}{Volume{2};Delete;};"
               "\nPhysical Volume(\"Plate\")={v()};\n"
             : "Box(1)={0,0,0,30,20,10}; Box(2)={30,0,0,30,20,10};\n"
               "v()=BooleanFragments{Volume{1};Delete;}{Volume{2};Delete;};\n"
               "Physical Volume(\"Left\")={v(0)}; Physical "
               "Volume(\"Right\")={v(1)};\n");
  if (pathSweep)
    geo.write("Box(3)={72,0,0,30,20,10}; Physical Volume(\"Separate\")={3};\n");
  geo.close();
  if (setsTour || mixedSeeds || pinnedSeeds || pinnedSweep)
    gmsh_panel_->apply_gmsh_settings({{"auto_mesh_on_import", false}});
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
            !viewer_->findChild<QWidget *>("viewerArrays"),
        "legacy entry");
  if (recording)
    recordTourWindow(this, recorder, clock, pointer, clip);
  mark("种子 → 部件，预览白色全局种子");
  wait();
  button("mcPartSeed");
  qobject_cast<QDoubleSpinBox *>(get("mcSize"))
      ->setValue((hole || bore) ? 3. : 5.);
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
  auto snapshot = [&] {
    const auto data =
        QJsonDocument::fromJson(
            gmsh_panel_->property("meshControlsJson").toByteArray())
            .object();
    check(data.size() == 1, "seed configuration");
    return data.begin().value().toObject()["edges"].toObject();
  };
  if (pinnedSeeds) {
    auto selectEdges = [&](bool side = false) {
      button("mcEdgeSeed");
      pick(15, 0, 0);
      pick(15, 20, 0, true);
      if (side)
        pick(30, 10, 0, true);
      done();
      check(qobject_cast<QComboBox *>(get("mcPinPolicy"))->currentIndex() == 0,
            "pin policy must preserve");
    };
    auto divide = [&](int n) {
      combo("mcMethod", 1);
      qobject_cast<QSpinBox *>(get("mcCount"))->setValue(n);
      wait();
    };
    auto positions = [&](double first, QString more, double limit) {
      qobject_cast<QDoubleSpinBox *>(get("mcFraction"))->setValue(first);
      qobject_cast<QLineEdit *>(get("mcMorePins"))->setText(more);
      qobject_cast<QDoubleSpinBox *>(get("mcGrowth"))->setValue(limit);
      wait();
    };
    mark("加选上下两边，按数量分六段");
    selectEdges();
    divide(6);
    mark("统一指定位置，先检查重复点");
    combo("mcPinPolicy", 1);
    positions(25, "25", 2);
    check(!get("mcOK")->isEnabled() && message().contains("重复"),
          "duplicate accepted");
    wait(950);
    mark("改为四分之一与四分之三，确定");
    positions(25, "75", 2);
    button("mcApply");
    check(message().contains("2 条边") && get("mcOK")->isEnabled(),
          "common positions " + message());
    button("mcOK");
    const auto bothPinned = snapshot();
    check(bothPinned.size() == 2, "common pin count");
    for (auto edge : bothPinned)
      check(edge.toArray() ==
                QJsonArray{6, 0, 0, 1, false, 2, .25, 2, QJsonArray{.75}},
            "common pin settings");
    mark("预览移除指定节点，取消后仍保留");
    selectEdges();
    combo("mcPinPolicy", 2);
    button("mcApply");
    check(message().contains("移除") && snapshot() == bothPinned,
          "premature pin removal");
    button("mcCancel");
    check(snapshot() == bothPinned, "cancel lost positions");
    mark("确认移除位置，原六段固定不变");
    selectEdges();
    combo("mcPinPolicy", 2);
    button("mcOK");
    for (auto edge : snapshot())
      check(edge.toArray() == QJsonArray{6, 0, 0, 1, false, 2},
            "clear changed count");
    mark("下边指定百分之三十七和七十");
    button("mcEdgeSeed");
    pick(15, 0, 0);
    done();
    button("mcPin");
    positions(37, "70", 1.5);
    button("mcOK");
    mark("上边只指定百分之四十二");
    button("mcEdgeSeed");
    pick(15, 20, 0);
    done();
    button("mcPin");
    positions(42, {}, 1.3);
    button("mcOK");
    const auto initial = snapshot();
    QString bottom, top;
    for (auto key : initial.keys()) {
      auto edge = initial[key].toArray();
      if (edge.size() == 9)
        bottom = key;
      if (edge.size() == 8)
        top = key;
    }
    check(!bottom.isEmpty() && !top.isEmpty(), "two distinct pins");
    mark("混选三边，保留两种指定位置");
    selectEdges(true);
    check(message().contains("2 条边") && message().contains("其余"),
          "scope " + message());
    mark("试设两段，整批拦截且不改原值");
    divide(2);
    button("mcApply");
    check(!get("mcOK")->isEnabled() && message().contains("至少需要 3 段") &&
              message().contains("过渡") && snapshot() == initial,
          "infeasible edit " + message());
    wait(1050);
    mark("四段超过间距上限，检查过渡提示");
    divide(4);
    check(!get("mcOK")->isEnabled() && message().contains("过渡") &&
              snapshot() == initial,
          "growth limit " + message());
    wait(1750);
    mark("增到八段，普通边改为双向偏置");
    divide(8);
    combo("mcBias", 2);
    qobject_cast<QDoubleSpinBox *>(get("mcRatio"))->setValue(2);
    button("mcApply");
    check(get("mcOK")->isEnabled() && snapshot() == initial,
          "mixed preview " + message());
    mark("仅普通边改为自由，指定边仍固定");
    auto tab = qobject_cast<QTabWidget *>(get("mcSeedTabs"))->tabBar();
    click(tab, tab->tabRect(1).center());
    combo("mcConstraint", 0);
    button("mcOK");
    const auto finalEdges = snapshot();
    auto other = finalEdges.keys();
    other.removeAll(bottom);
    other.removeAll(top);
    auto upper = finalEdges[top].toArray();
    check(other.size() == 1 &&
              finalEdges[other.first()].toArray() ==
                  QJsonArray{8, 0, 2, 2, false, 0} &&
              finalEdges[bottom].toArray() ==
                  QJsonArray{8, 0, 0, 1, false, 2, .37, 1.5, QJsonArray{.7}} &&
              upper.size() == 8 && upper[0] == 8 && upper[5] == 2 &&
              upper[6] == .42 && upper[7] == 1.3,
          "mixed settings " +
              QString::fromUtf8(QJsonDocument(finalEdges).toJson()));
    mark("按尺寸预览，切回原设置并确定");
    selectEdges(true);
    combo("mcMethod", 0);
    qobject_cast<QDoubleSpinBox *>(get("mcSize"))->setValue(5);
    button("mcApply");
    check(get("mcOK")->isEnabled() && message().contains("固定 6 段") &&
              snapshot() == finalEdges,
          "mixed size preview " + message());
    combo("mcMethod", 3);
    button("mcOK");
    check(snapshot() == finalEdges, "size round trip");
    mark("保存再打开，逐边核对位置和约束");
    const auto project = dir + "/PinnedSeeds.gmp.yaml";
    saveAs(project);
    action_new_->trigger();
    check(load_project(project) && snapshot() == finalEdges,
          "pinned seed reload");
    module_tabs_->setCurrentIndex(9);
    gmsh_panel_->set_mesh_output_path(path);
    wait(1500);
    mark("生成四边形网格，回读三个指定点");
    button("mcGenerate");
    button("mcYes");
    wait(1200);
    check(viewer_->current_file() == path && viewer_->mesh_grid_ &&
              viewer_->mesh_grid_->GetNumberOfCells() == 64,
          "pinned mesh generation");
    {
      ScopedGmshFileModel mesh(path);
      std::vector<size_t> ids;
      std::vector<double> xyz, uv;
      gmsh::model::mesh::getNodes(ids, xyz, uv);
      auto node = [&](double x, double y) {
        for (size_t i = 0; i < xyz.size(); i += 3)
          if (std::abs(xyz[i] - x) < 1e-5 && std::abs(xyz[i + 1] - y) < 1e-5)
            return true;
        return false;
      };
      check(ids.size() == 81 && node(11.1, 0) && node(21, 0) && node(17.4, 20),
            "pin coordinates");
    }
    mark("验证六十四个单元及质量");
    check(verify(0) == 64, "pinned mesh verification");
    button("verifyDismiss");
    qInfo("E04T PASS independent pins, atomic edits, reload, 64 QUAD4, 81 "
          "nodes, three prescribed positions");
    mcp();
    qInfo("mesh_ui_e04_pinned_seeds PASS");
    return;
  }
  if (pathSweep) {
    auto acceptPath = [&](bool changed) {
      auto b = qobject_cast<QPushButton *>(get("mcAccept"));
      check(b && b->text() == (changed ? "是" : "接受高亮"), "path prompt");
      button("mcAccept");
    };
    mark("全选三个体域，指定六面体主导和扫掠");
    button("mcControls");
    button("mcAll");
    done();
    combo("mcShape", 1);
    mark("接受左区路径，中区另选与左区垂直的长边并反向");
    button("mcRedefine");
    acceptPath(false);
    button("mcNewEdge");
    pick(54, 0, 10);
    button("mcFlip");
    acceptPath(true);
    mark("接受第三处高亮，检查相邻体共边冲突提示");
    acceptPath(false);
    check(message().contains("共用边") && !get("mcOK")->isEnabled(),
          "joined sweep mismatch");
    wait(1250);
    mark("重新逐区指定，中区改选与左区同向的厚度边");
    button("mcRedefine");
    acceptPath(false);
    button("mcNewEdge");
    pick(60, 0, 8);
    acceptPath(true);
    mark("独立体另选顶部长边，点击靠近右端的位置");
    button("mcNewEdge");
    pick(97, 0, 10);
    const auto forward = statusBar()->currentMessage();
    check(forward.contains("→"), "edge pick");
    wait(920);
    mark("反向并确认，检查独立体沿负 X 方向扫掠");
    button("mcFlip");
    const auto reverse = statusBar()->currentMessage();
    check(forward != reverse && reverse.contains("→"), "flip path");
    acceptPath(true);
    check(get("mcOK")->isEnabled(), "independent path blocked " + message());
    button("mcOK");
    mark("中间体改用楔形，保留与左区的两层共享网格");
    button("mcControls");
    pick(45, 10, 10);
    done();
    combo("mcShape", 3);
    button("mcOK");
    mark("独立体选楔形，切换自底向上，设置五层");
    button("mcControls");
    pick(87, 10, 10);
    done();
    combo("mcShape", 3);
    combo("mcTechnique", 3);
    qobject_cast<QSpinBox *>(get("mcLayers"))->setValue(5);
    wait(920);
    mark("重新选边，点击左端附近，确认方向与翻转结果一致");
    button("mcRedefine");
    button("mcNewEdge");
    pick(77, 0, 10);
    check(statusBar()->currentMessage() == reverse, "picked wrong end");
    acceptPath(true);
    button("mcOK");
    mark("混选两个楔形区域，检查技术差异并取消");
    button("mcControls");
    pick(45, 10, 10);
    pick(87, 10, 10, true);
    done();
    check(qobject_cast<QComboBox *>(get("mcTechnique"))->currentIndex() == -1 &&
              message().contains("技术或层数不同") && !get("mcOK")->isEnabled(),
          "different techniques overwritten");
    combo("mcTechnique", 1);
    check(get("mcOK")->isEnabled(), "common technique blocked");
    button("mcCancel");
    mark("两相邻体选二次，独立体保持线性");
    button("mcType");
    pick(15, 10, 10);
    pick(45, 10, 10, true);
    done();
    combo("mcOrder", 1);
    button("mcOK");
    mark("生成网格，核对两组路径、层数和三处物理组");
    button("mcGenerate");
    button("mcYes");
    check(viewer_->current_file() == path && viewer_->mesh_grid_ &&
              !viewer_->mapper_->GetScalarVisibility(),
          "path generation");
    auto grid = viewer_->mesh_grid_;
    auto groups = grid->GetCellData()->GetArray("phys_id");
    check(groups, "missing physical groups");
    QMap<int, int> totals;
    QSet<int> starts[3];
    for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
      auto cell = grid->GetCell(i);
      if (cell->GetCellDimension() != 3)
        continue;
      int id = int(groups->GetTuple1(i));
      int type = cell->GetCellType();
      check(id >= 1 && id <= 3, "unknown group");
      const bool independent = id == 3;
      const bool brick = type == VTK_TRIQUADRATIC_HEXAHEDRON;
      check(independent ? type == VTK_WEDGE
                        : ((id == 1 && brick) ||
                           type == VTK_BIQUADRATIC_QUADRATIC_WEDGE),
            "unexpected shape");
      double a[3], b[3];
      cell->GetPoints()->GetPoint(0, a);
      cell->GetPoints()->GetPoint(brick ? 4 : 3, b);
      int axis = independent ? 0 : 2;
      check(std::abs(std::abs(b[axis] - a[axis]) - (independent ? 6. : 5.)) <
                .00001,
            "layer height");
      starts[id - 1].insert(qRound(qMin(a[axis], b[axis])));
      ++totals[id];
    }
    check(starts[0] == QSet<int>{0, 5} && starts[1] == starts[0] &&
              starts[2] == QSet<int>{72, 78, 84, 90, 96},
          "layer coverage");
    qInfo() << "E04M PASS Z 2+2 X 5" << totals;
    mark("网格验证，先检查整个部件，再单独选择右侧体域");
    check(verify(0) == totals[1] + totals[2] + totals[3], "whole verification");
    button("verifyReselect");
    combo("verifyScope", 1);
    pick(87, 10, 10);
    done();
    button("verifyHighlight");
    check(get("verifySummary")->property("tested").toInt() == totals[3] &&
              !get("verifySummary")->property("errors").toInt(),
          "independent verification");
    wait(990);
    button("verifyDismiss");
    mcp();
    qInfo("mesh_ui_e04_path_sweep PASS");
    return;
  }
  if (bore) {
    mark(splitRims ? "全选两区，指定六面体主导扫掠"
                   : "全选圆孔和椭圆孔两区，指定楔形扫掠");
    button("mcControls");
    button("mcAll");
    done();
    combo("mcShape", splitRims ? 1 : 3);
    check(get("mcOK")->isEnabled(), "bore route " + message());
    mark("左区向上，右区反向，确认共享分层");
    button("mcRedefine");
    button("mcAccept");
    button("mcFlip");
    button("mcAccept");
    check(message().contains("反向路径") && get("mcOK")->isEnabled(),
          "opposed " + message());
    button("mcOK");
    if (pinnedSweep) {
      auto angle = [&](double limit) {
        combo("mcPickMethod", 1);
        auto box = qobject_cast<QDoubleSpinBox *>(get("mcPickAngle"));
        check(box->minimum() == 0 && box->maximum() == 90, "angle range");
        box->setValue(limit);
        wait(400);
      };
      auto circle = [&] { pick(18.535534, 8.464466, 10); };
      auto ellipse = [&](bool add) { pick(49.949747, 9.171573, 10, add); };
      auto picked = [&](const QString &expected) {
        const auto current = statusBar()->currentMessage();
        check(current.contains(expected),
              "selection " + expected + " got " + current);
      };
      auto bothRims = [&] {
        button("mcEdgeSeed");
        if (splitRims) {
          angle(5);
          circle();
          picked("4 条边");
          ellipse(true);
          picked("8 条边");
        } else {
          pick(15, 7, 10);
          pick(45, 8, 10, true);
        }
        done();
      };
      auto number = [&](int n) {
        combo("mcMethod", 1);
        qobject_cast<QSpinBox *>(get("mcCount"))->setValue(n);
        wait();
      };
      auto locations = [&](double first, QString rest) {
        qobject_cast<QDoubleSpinBox *>(get("mcFraction"))->setValue(first);
        qobject_cast<QLineEdit *>(get("mcMorePins"))->setText(rest);
        qobject_cast<QDoubleSpinBox *>(get("mcGrowth"))->setValue(2);
        wait();
      };
      if (splitRims) {
        mark("逐个与零度扩选，均只选一段");
        button("mcEdgeSeed");
        circle();
        picked("1 条边");
        angle(0);
        circle();
        picked("1 条边");
        mark("九十度止于直角，选中整圈圆弧");
        angle(90);
        circle();
        picked("4 条边");
        wait(930);
        mark("Shift 加选，Ctrl 移除整圈椭圆弧");
        ellipse(true);
        picked("8 条边");
        wait(700);
        pick(49.949747, 9.171573, 10, false, true);
        picked("4 条边");
        wait(800);
        mark("切到面，沿四片椭圆孔壁扩选");
        combo("mcFilter", 1);
        angle(5);
        pick(49.0674, 9.22517, 5);
        picked("4 个面，共 12 条边");
        wait(1000);
        mark("体不提供按角度，取消预选");
        combo("mcFilter", 2);
        check(!findChild<QWidget *>("mcPickMethod")->isVisible() &&
                  !findChild<QWidget *>("mcPickAngle")->isVisible(),
              "angle on cell");
        button("mcAbort");
        mark("五度扩选两圈，共八段孔缘");
        bothRims();
        number(4);
        mark("每段按弧长指定两处位置");
        combo("mcPinPolicy", 1);
        locations(22, "68");
        button("mcApply");
        check(message().contains("8 条边") && get("mcOK")->isEnabled(),
              "split pins " + message());
        button("mcOK");
        mark("只重选椭圆孔，每条改为五段");
        button("mcEdgeSeed");
        angle(5);
        ellipse(false);
        picked("4 条边");
        done();
        number(5);
        button("mcOK");
      } else {
        mark("选两个上孔缘，按数量各分十六段");
        bothRims();
        number(16);
        mark("统一指定弧长百分之十七和六十二");
        combo("mcPinPolicy", 1);
        locations(17, "62");
        button("mcApply");
        check(get("mcOK")->isEnabled() && message().contains("2 条边"),
              "pin circles " + message());
        button("mcOK");
        mark("椭圆改为二十段，两处位置不变");
        button("mcEdgeSeed");
        pick(45, 8, 10);
        done();
        check(qobject_cast<QCheckBox *>(get("mcPin"))->isChecked() &&
                  qobject_cast<QDoubleSpinBox *>(get("mcFraction"))->value() ==
                      17 &&
                  qobject_cast<QLineEdit *>(get("mcMorePins"))->text() == "62",
              "ellipse anchors");
        number(20);
        button("mcOK");
      }
      const auto savedRims = snapshot();
      if (splitRims) {
        check(savedRims.size() == 8, "split assignments");
        int fours = 0, fives = 0;
        for (const auto value : savedRims) {
          const auto a = value.toArray();
          check(a.size() == 9 && a[5] == 2 && a[6] == .22 &&
                    a[8].toArray() == QJsonArray{.68},
                "split arc pins");
          fours += a[0] == 4;
          fives += a[0] == 5;
        }
        check(fours == 4 && fives == 4, "split divisions");
      } else {
        check(savedRims.size() == 2, "rim count");
        QSet<int> divs;
        for (const auto &key : savedRims.keys()) {
          const auto a = savedRims[key].toArray();
          // Check the CAD origin and direction used by the independent MSH
          // reader.
          std::vector<double> lo, hi, xyz;
          gmsh::model::getParametrizationBounds(1, key.toInt(), lo, hi);
          gmsh::model::getValue(
              1, key.toInt(),
              {lo.at(0), lo.at(0) + (hi.at(0) - lo.at(0)) * .25}, xyz);
          bool circle = a[0] == 16;
          check(xyz.size() == 6 &&
                    std::abs(xyz[0] - (circle ? 20. : 52.)) < 1.e-5 &&
                    std::abs(xyz[1] - 12) < 1.e-5 &&
                    std::abs(xyz[2] - 10) < 1.e-5 &&
                    std::abs(xyz[4] - (circle ? 17. : 8.)) < 1.e-3,
                "CAD rim origin and direction");
          check(a.size() == 9 && a[5] == 2 && a[6] == .17 &&
                    a[8].toArray() == QJsonArray{.62},
                "rim positions");
          divs << a[0].toInt();
        }
        check(divs == QSet<int>{16, 20}, "rim divisions");
      }
      mark("混选两种分段，试改位置再取消");
      bothRims();
      check(qobject_cast<QComboBox *>(get("mcMethod"))->currentIndex() == 3,
            "mixed rims");
      combo("mcPinPolicy", 1);
      locations(23, "65");
      button("mcApply");
      check(get("mcOK")->isEnabled() && snapshot() == savedRims,
            "preview rims");
      button("mcCancel");
      check(snapshot() == savedRims, "cancel rims");
      mark("选择右侧厚度边，改为五层");
      button("mcEdgeSeed");
      pick(60, 0, 8);
      done();
      number(5);
      mark("固定层位百分之十八和六十八");
      button("mcPin");
      locations(18, "68");
      button("mcApply");
      check(get("mcOK")->isEnabled(), "rail positions " + message());
      button("mcOK");
      const auto expected = snapshot();
      check(expected.size() == (splitRims ? 9 : 3), "sweep assignments");
      mark("左侧同为五层，指定不同位置");
      button("mcEdgeSeed");
      pick(0, 0, 2);
      done();
      number(5);
      button("mcPin");
      locations(21, "71");
      check(!get("mcOK")->isEnabled() && message().contains("指定节点分布"),
            "inconsistent heights " + message());
      wait(950);
      mark("撤销冲突，测试偏置与层位冲突");
      button("mcPin");
      combo("mcBias", 2);
      check(!get("mcOK")->isEnabled() && message().contains("指定节点与偏置"),
            "bias conflict " + message());
      wait(1100);
      button("mcCancel");
      check(snapshot() == expected, "conflict rollback");
      mark("自底向上试设四层，检查层数冲突");
      button("mcControls");
      button("mcAll");
      done();
      combo("mcTechnique", 3);
      qobject_cast<QSpinBox *>(get("mcLayers"))->setValue(4);
      check(!get("mcOK")->isEnabled() && message().contains("分层数量"),
            "layer mismatch " + message());
      wait(850);
      mark("改为五层，再返回反向扫掠");
      qobject_cast<QSpinBox *>(get("mcLayers"))->setValue(5);
      wait(1350);
      check(get("mcOK")->isEnabled(), "matched layer count " + message());
      combo("mcTechnique", 1);
      check(get("mcOK")->isEnabled() && message().contains("反向路径"),
            "restored layer plan " + message());
      button("mcOK");
      mark(splitRims ? "重开工程，核对九条原始边"
                     : "保存再打开，核对原始三条边");
      const auto project =
          dir + (splitRims ? "/SplitRims.gmp.yaml" : "/PinnedSweep.gmp.yaml");
      saveAs(project);
      action_new_->trigger();
      check(load_project(project) && snapshot() == expected, "reload pins");
      module_tabs_->setCurrentIndex(9);
      gmsh_panel_->set_mesh_output_path(path);
      wait(1600);
      mark(splitRims ? "全选两区，切换二次单元" : "两区统一选用二次楔形单元");
      button("mcType");
      button("mcAll");
      done();
      combo("mcOrder", 1);
      button("mcOK");
      mark("生成五层网格，检查各层孔壁");
      button("mcGenerate");
      button("mcYes");
      auto grid = viewer_->mesh_grid_;
      check(viewer_->current_file() == path && grid &&
                !viewer_->mapper_->GetScalarVisibility(),
            "pin sweep generation");
      auto groups = grid->GetCellData()->GetArray("phys_id");
      check(groups, "sweep physical groups");
      int totals[2] = {}, bricks[2] = {};
      QMap<int, QSet<vtkIdType>> rims[2];
      QSet<vtkIdType> shared[2];
      for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
        auto cell = grid->GetCell(i);
        if (cell->GetCellDimension() != 3)
          continue;
        int side = int(groups->GetTuple1(i)) - 1;
        const bool brick = cell->GetCellType() == VTK_TRIQUADRATIC_HEXAHEDRON;
        check((side == 0 || side == 1) &&
                  (cell->GetCellType() == VTK_BIQUADRATIC_QUADRATIC_WEDGE ||
                   (splitRims && brick)),
              "unexpected cell type");
        ++totals[side];
        bricks[side] += brick;
        for (int j = 0; j < (brick ? 27 : 18); ++j) {
          double p[3];
          cell->GetPoints()->GetPoint(j, p);
          if (std::abs(p[0] - 30) < 1e-6)
            shared[side] << cell->GetPointId(j);
          if (j >= (brick ? 8 : 6))
            continue;
          double radius =
              std::hypot((p[0] - (side ? 45. : 15.)) / (side ? 7. : 5.),
                         (p[1] - 12) / (side ? 4. : 5.));
          check(radius >= .999999, "wall intrusion");
          if (radius <= 1.000001)
            rims[side][qRound(p[2] * 10)] << cell->GetPointId(j);
        }
      }
      if (splitRims) {
        qInfo() << "E04V bricks" << bricks[0] << bricks[1];
        check(bricks[0] * 2 > totals[0] && bricks[1] * 2 > totals[1],
              "hex dominance");
      }
      qInfo() << (splitRims ? "E04V heights" : "E04U heights") << rims[0].keys()
              << rims[1].keys();
      check(rims[0].keys() == QList<int>{0, 18, 43, 68, 84, 100} &&
                rims[0].keys() == rims[1].keys(),
            "shared layer levels");
      for (int level : rims[0].keys())
        check(rims[0][level].size() == 16 && rims[1][level].size() == 20,
              "translated rim counts");
      check(shared[0] == shared[1] && !shared[0].empty(), "shared interface");
      mark("网格验证，检查整件和左区");
      check(verify(0) == totals[0] + totals[1], "both sides");
      button("verifyDismiss");
      check(verify(1) == totals[0], "left count");
      button("verifyDismiss");
      qInfo() << (splitRims ? "E04V PASS eight arcs, five layers, hex "
                              "dominated left right shared"
                            : "E04U PASS two pinned bores, five layers, "
                              "WEDGE18 left right shared")
              << totals[0] << totals[1] << shared[0].size();
      mcp();
      qInfo("mesh_ui_e04_%s PASS", qPrintable(stage));
      return;
    }
    mark("拾取圆孔上缘，试填两段，检查闭合边提示");
    button("mcEdgeSeed");
    pick(15, 7, 10);
    done();
    combo("mcMethod", 1);
    auto n = qobject_cast<QSpinBox *>(get("mcCount"));
    n->setValue(2);
    check(!get("mcOK")->isEnabled() && message().contains("闭合边"),
          "closed rim");
    wait(950);
    mark(setsTour ? "双向偏置十二段，创建圆孔边集 RoundRim"
                  : "十六段，双向偏置二点五");
    n->setValue(setsTour ? 12 : 16);
    if (setsTour) {
      button("mcCreateSet");
      qobject_cast<QLineEdit *>(get("mcSetName"))->setText("RoundRim");
    }
    combo("mcBias", 2);
    qobject_cast<QDoubleSpinBox *>(get("mcRatio"))->setValue(2.5);
    button("mcApply");
    wait(950);
    button("mcOK");
    if (setsTour) {
      auto assignments =
          QJsonDocument::fromJson(
              gmsh_panel_->property("meshControlsJson").toByteArray())
              .object();
      check(assignments.size() == 1, "missing seed configuration");
      const auto config = assignments.begin().value().toObject();
      const auto edges = config["edges"].toObject();
      check(edges.size() == 1 && edges.begin().value().toArray().first() == 12,
            "seed transaction " +
                QString::fromUtf8(
                    QJsonDocument(config).toJson(QJsonDocument::Compact)));
    }
    mark("选择椭圆孔上缘，双向二十段，偏置比二");
    button("mcEdgeSeed");
    pick(45, 8, 10);
    done();
    combo("mcMethod", 1);
    qobject_cast<QSpinBox *>(get("mcCount"))->setValue(20);
    combo("mcBias", 2);
    qobject_cast<QDoubleSpinBox *>(get("mcRatio"))->setValue(2);
    button("mcApply");
    mark("反向椭圆边，沿弧长向中点加密");
    button("mcSelectReverse");
    pick(45, 8, 10);
    done();
    check(qobject_cast<QCheckBox *>(get("mcReverse"))->isChecked(),
          "reverse ellipse");
    button("mcOK");
    mark("加选两条孔边，保持各自的数量和加密方向");
    button("mcEdgeSeed");
    pick(15, 7, 10);
    pick(45, 8, 10, true);
    done();
    check(qobject_cast<QComboBox *>(get("mcMethod"))->currentText() ==
              "保持原设置",
          "mixed bias");
    if (setsTour) {
      button("mcCreateSet");
      auto name = qobject_cast<QLineEdit *>(get("mcSetName"));
      name->setText("OpeningRims");
      button("mcApply");
      check(child_count("Selections") == 1, "preview published set");
      mark("取消预览，检查没有留下第二个集");
      button("mcCancel");
      check(child_count("Selections") == 1, "cancel published set");
      button("mcEdgeSeed");
      pick(15, 7, 10);
      pick(45, 8, 10, true);
      done();
      mark("同名和空白名称禁止提交，改为 OpeningRims");
      button("mcCreateSet");
      name = qobject_cast<QLineEdit *>(get("mcSetName"));
      name->clear();
      check(!get("mcOK")->isEnabled(), "empty name");
      name->setText("roundrim");
      check(!get("mcOK")->isEnabled() && message().contains("同名"),
            "duplicate");
      wait(1120);
      name->setText("OpeningRims");
      wait(910);
      button("mcOK");
      check(child_count("Selections") == 2, "rim pair creation");
      mark("加选左区顶面、右侧体和圆孔边，保留原始选择");
      button("mcEdgeSeed");
      combo("mcFilter", 1);
      pick(6, 10, 10);
      combo("mcFilter", 2);
      pick(36, 10, 10, true);
      combo("mcFilter", 0);
      pick(15, 7, 10, true);
      done();
      check(qobject_cast<QComboBox *>(get("mcMethod"))->currentText() ==
                "保持原设置",
            "mixed selection lost seeds");
      mark("创建 Mixed 集，共用边只计算一次");
      button("mcCreateSet");
      qobject_cast<QLineEdit *>(get("mcSetName"))->setText("Mixed");
      wait(1260);
      button("mcOK");
      auto audit = [&]() {
        auto root = find_root_item("Selections");
        check(root && root->childCount() == 3, "three geometry sets");
        QStringList ids;
        for (int i = 0; i < root->childCount(); ++i) {
          auto item = root->child(i);
          ids << item->data(0, PropertyEditor::kObjectIdRole).toString();
          const auto p = item->data(0, PropertyEditor::kParamsRole).toMap();
          auto length = [&](QString k) {
            return p.value(k).toStringList().size();
          };
          check(p.value("type") == "MeshSeedSet" && !ids.last().isEmpty() &&
                    length("edges") == (i == 1 ? 2 : 1) &&
                    length("faces") == int(i == 2) &&
                    length("cells") == int(i == 2) &&
                    length("resolved_edges") == (i == 2 ? 19 : i + 1),
                "set members " + item->text(0) + " " +
                    QJsonDocument(QJsonObject::fromVariantMap(p))
                        .toJson(QJsonDocument::Compact));
        }
        return ids;
      };
      auto showSet = [&](QString name) {
        button("mcSets");
        auto list = qobject_cast<QListWidget *>(get("mcSeedSets"));
        auto rows = list->findItems(name, Qt::MatchExactly);
        check(rows.size() == 1, "set picker " + name);
        click(list->viewport(), list->visualItemRect(rows.first()).center());
        return qobject_cast<QLabel *>(get("mcSetStatus"))->text();
      };
      auto ids = audit();
      mark("单向拾取只允许边集，切回视口");
      button("mcEdgeSeed");
      button("mcSinglePick");
      check(showSet("Mixed").contains("仅支持边集") &&
                !get("mcUseSet")->isEnabled(),
            "single-bias mixed set");
      button("mcViewport");
      button("mcAbort");
      mark("移到中文目录重开，复查三个集的对象标识");
      const auto project = dir + "/SeedSets.gmp.yaml";
      saveAs(project);
      action_new_->trigger();
      const QString relocated = dir + "/异地重开/";
      const QString source = relocated + QFileInfo(geo).fileName();
      check(QDir().mkpath(relocated) &&
                QFile::copy(project, relocated + "SeedSets.gmp.yaml") &&
                QFile::copy(geo.fileName(), source),
            "relocate project");
      check(load_project(relocated + "SeedSets.gmp.yaml") && audit() == ids,
            "set identity after reopen");
      const auto fields = gmsh_panel_->gmsh_settings();
      check(
          QFileInfo(fields["geometry_path"].toString()) == QFileInfo(source) &&
              QFileInfo(fields["model_source"].toString()) == QFileInfo(source),
          "old geometry path after move " + fields["geometry_path"].toString());
      module_tabs_->setCurrentIndex(9);
      gmsh_panel_->set_mesh_output_path(path);
      wait();
      mark("选择 Mixed 集，核对面、体和十九条播种边");
      button("mcEdgeSeed");
      auto summary = showSet("Mixed");
      check(summary.contains("边 1 · 面 1 · 体 1") && summary.contains("19 条"),
            "mixed summary " + summary);
      wait(1100);
      button("mcUseSet");
      check(qobject_cast<QComboBox *>(get("mcMethod"))->currentText() ==
                "保持原设置",
            "mixed recalled method");
      button("mcCancel");
      mark("双击选择集进入区域选择，沿用两种偏置");
      model_tree_->itemDoubleClicked(find_root_item("Selections")->child(1), 0);
      wait();
      auto chosen =
          qobject_cast<QListWidget *>(get("mcSeedSets"))->currentItem();
      check(chosen && chosen->text() == "OpeningRims", "tree set shortcut");
      button("mcUseSet");
      check(qobject_cast<QComboBox *>(get("mcMethod"))->currentText() ==
                "保持原设置",
            "reopened pair");
      wait(950);
      button("mcOK");
      mark("通过 RoundRim 集重新播种，十二段改为十六段");
      button("mcEdgeSeed");
      check(showSet("RoundRim").contains("1 条"), "single rim missing");
      button("mcUseSet");
      n = qobject_cast<QSpinBox *>(get("mcCount"));
      check(n->value() == 12 &&
                qobject_cast<QComboBox *>(get("mcBias"))->currentIndex() == 2 &&
                qobject_cast<QDoubleSpinBox *>(get("mcRatio"))->value() == 2.5,
            "reopened rim count and bias");
      n->setValue(16);
      button("mcApply");
      wait(920);
      button("mcOK");
      check(audit() == ids, "reseeding changed sets");
    } else {
      button("mcApply");
      wait(950);
      button("mcOK");
    }
    mark("两个区域一起升为二次楔形单元");
    button("mcType");
    button("mcAll");
    done();
    combo("mcOrder", 1);
    button("mcOK");
    mark("生成四层网格，检查圆孔和椭圆孔保持贯通");
    button("mcGenerate");
    button("mcYes");
    auto grid = viewer_->mesh_grid_;
    check(viewer_->current_file() == path && grid &&
              !viewer_->mapper_->GetScalarVisibility(),
          "bore generation");
    auto groups = grid->GetCellData()->GetArray("phys_id");
    check(groups, "missing bore groups");
    int totals[2] = {};
    QSet<vtkIdType> shared[2];
    QMap<int, QSet<vtkIdType>> rims[2];
    for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
      auto cell = grid->GetCell(i);
      if (cell->GetCellDimension() != 3)
        continue;
      int side = int(groups->GetTuple1(i)) - 1;
      check((side == 0 || side == 1) &&
                cell->GetCellType() == VTK_BIQUADRATIC_QUADRATIC_WEDGE,
            "bore type");
      ++totals[side];
      for (int j = 0; j < 18; ++j) {
        double p[3];
        cell->GetPoints()->GetPoint(j, p);
        if (std::abs(p[0] - 30) < 1e-6)
          shared[side].insert(cell->GetPointId(j));
        if (j >= 6)
          continue;
        const double radius =
            std::hypot((p[0] - (side ? 45. : 15.)) / (side ? 7. : 5.),
                       (p[1] - 12) / (side ? 4. : 5.));
        check(radius >= .999999, "corner inside bore");
        if (radius <= 1.000001)
          rims[side][qRound(p[2] * 10)].insert(cell->GetPointId(j));
      }
    }
    for (int k = 0; k <= 100; k += 25)
      check(rims[0][k].size() == 16 && rims[1][k].size() == 20,
            "missing bore layer " + QString::number(k));
    check(!shared[0].empty() && shared[0] == shared[1], "bore interface");
    mark("先验证整个部件，再核对左侧圆孔区域");
    check(verify(0) == totals[0] + totals[1], "whole verification");
    button("verifyDismiss");
    check(verify(1) == totals[0], "bore verification");
    button("verifyDismiss");
    if (setsTour) {
      mark("更改同名几何的孔径，禁止错用旧集");
      const auto other = dir + "/changed/" + QFileInfo(geo).fileName();
      check(QDir().mkpath(QFileInfo(other).absolutePath()) &&
                geo.open(QFile::ReadOnly),
            "prepare changed geometry");
      QFile changed(other);
      auto data = geo.readAll().replace("0,0,12,5}", "0,0,12,4}");
      check(changed.open(QFile::WriteOnly) &&
                changed.write(data) == data.size(),
            "write changed geometry");
      changed.close();
      geo.close();
      check(gmsh_panel_->import_geometry(other, false), "changed part");
      wait();
      button("mcEdgeSeed");
      button("mcSets");
      auto list = qobject_cast<QListWidget *>(get("mcSeedSets"));
      check(list->count() == 3, "missing stale sets");
      click(list->viewport(), list->visualItemRect(list->item(0)).center());
      check(!get("mcUseSet")->isEnabled() &&
                qobject_cast<QLabel *>(get("mcSetStatus"))
                    ->text()
                    .contains("变化"),
            "used group on changed geometry");
      wait(1150);
      button("mcSetCancel");
      mcp();
      qInfo() << "E04R PASS 3 sets, 19 unique edges, reopen and reseed, stale "
                 "rejected, WEDGE18"
              << totals[0] << totals[1] << shared[0].size();
      qInfo("mesh_ui_e04_seed_sets PASS");
      return;
    }
    mcp();
    qInfo()
        << "E04Q PASS circle 16 ellipse 20 layers 4 WEDGE18 left right shared"
        << totals[0] << totals[1] << shared[0].size();
    qInfo("mesh_ui_e04_bore_sweep PASS");
    return;
  }
  if (biasSweep || dual) {
    mark("两区选择楔形扫掠，左区向上，右区反向");
    button("mcControls");
    button("mcAll");
    done();
    combo("mcShape", 3);
    button("mcRedefine");
    button("mcAccept");
    button("mcFlip");
    button("mcAccept");
    check(get("mcOK")->isEnabled() && message().contains("反向路径"),
          "opposed controls");
    button("mcOK");
    if (mixedSeeds) {
      auto selectPair = [&] {
        button("mcEdgeSeed");
        pick(54, 0, 10);
        pick(60, 0, 8, true);
        done();
        for (auto name : {"mcMethod", "mcBias"})
          check(qobject_cast<QComboBox *>(get(name))->currentText() ==
                    "保持原设置",
                "independent sizing and bias");
      };
      auto tab = [&](int i) {
        auto bar = qobject_cast<QTabWidget *>(get("mcSeedTabs"))->tabBar();
        click(bar, bar->tabRect(i).center());
      };
      auto constraintIndex = [&] {
        auto box = qobject_cast<QComboBox *>(get("mcConstraint"));
        check(box->isEnabled(), "locked constraints");
        return box->currentIndex();
      };
      mark("上边按数量分八段，单向偏置");
      button("mcEdgeSeed");
      pick(54, 0, 10);
      done();
      combo("mcMethod", 1);
      qobject_cast<QSpinBox *>(get("mcCount"))->setValue(8);
      combo("mcBias", 1);
      qobject_cast<QDoubleSpinBox *>(get("mcRatio"))->setValue(4);
      mark("新种子默认部分约束，改为自由");
      tab(1);
      check(constraintIndex() == 1, "new seed default");
      combo("mcConstraint", 0);
      button("mcOK");
      const auto top = snapshot();
      check(top.size() == 1, "top edge");
      const auto upper = top.keys().first();
      mark("厚度边按尺寸播种，双向中心加密");
      button("mcEdgeSeed");
      pick(60, 0, 8);
      done();
      combo("mcBias", 2);
      qobject_cast<QDoubleSpinBox *>(get("mcFine"))->setValue(.86);
      qobject_cast<QDoubleSpinBox *>(get("mcCoarse"))->setValue(3.44);
      button("mcReverse");
      mark("固定厚度边的五段，保留四比一");
      tab(1);
      combo("mcConstraint", 2);
      button("mcOK");
      const auto initial = snapshot();
      auto keys = initial.keys();
      keys.removeAll(upper);
      check(keys.size() == 1, "two seeds");
      const auto rail = keys.first();
      auto a = initial[upper].toArray();
      auto b = initial[rail].toArray();
      check(a.size() == 6 && a[0] == 8 && a[1] == 0 && a[2] == 1 && a[3] == 4 &&
                a[5] == 0 && b == QJsonArray{5, .86, 2, 4, true, 2},
            "original seed fields " +
                QString::fromUtf8(QJsonDocument(initial).toJson()));
      mark("加选两边，方法和偏置分别保留");
      selectPair();
      mark("仅预览七段，再切回原有尺寸");
      combo("mcMethod", 1);
      qobject_cast<QSpinBox *>(get("mcCount"))->setValue(7);
      button("mcApply");
      check(get("mcOK")->isEnabled(), "count preview");
      combo("mcMethod", 3);
      wait(800);
      mark("约束保持原设置，预览修改后取消");
      tab(1);
      check(constraintIndex() == 3, "mixed constraint");
      combo("mcConstraint", 1);
      button("mcApply");
      check(snapshot() == initial, "preview changed document");
      button("mcCancel");
      check(snapshot() == initial, "cancel changed document");
      mark("统一七段，保留各边偏置和约束");
      selectPair();
      combo("mcMethod", 1);
      qobject_cast<QSpinBox *>(get("mcCount"))->setValue(7);
      button("mcOK");
      auto byNumber = a;
      byNumber[0] = 7;
      check(snapshot() == QJsonObject{{upper, byNumber},
                                      {rail, QJsonArray{7, 0, 2, 4, true, 2}}},
            "count changed bias or constraint");
      mark("上边改回八段，保留自由和单向");
      button("mcEdgeSeed");
      pick(54, 0, 10);
      done();
      qobject_cast<QSpinBox *>(get("mcCount"))->setValue(8);
      button("mcOK");
      mark("厚度边恢复按尺寸和中心加密");
      button("mcEdgeSeed");
      pick(60, 0, 8);
      done();
      combo("mcMethod", 0);
      qobject_cast<QDoubleSpinBox *>(get("mcFine"))->setValue(.86);
      qobject_cast<QDoubleSpinBox *>(get("mcCoarse"))->setValue(3.44);
      button("mcOK");
      check(snapshot() == initial, "restoring size lost bias");
      mark("重选两边，只把约束改为部分约束");
      selectPair();
      tab(1);
      check(constraintIndex() == 3, "mixed after cancel");
      combo("mcConstraint", 1);
      button("mcOK");
      a[5] = 1;
      b[5] = 1;
      check(snapshot() == QJsonObject{{upper, a}, {rail, b}},
            "constraint changed sizing or direction");
      mark("保留各自尺寸，统一改为双向偏置");
      selectPair();
      combo("mcBias", 2);
      mark("只反向厚度边，检查两种加密位置");
      button("mcSelectReverse");
      pick(60, 0, 2);
      done();
      button("mcOK");
      a[2] = 2;
      a[4] = false;
      const QJsonObject expected{{upper, a}, {rail, b}};
      check(snapshot() == expected, "bias changed size or constraint");
      mark("保存再打开，核对两边全部参数");
      const auto project = dir + "/MixedSeeds.gmp.yaml";
      saveAs(project);
      action_new_->trigger();
      check(load_project(project) && snapshot() == expected,
            "mixed seeds reload");
      module_tabs_->setCurrentIndex(9);
      gmsh_panel_->set_mesh_output_path(path);
      wait(2000);
    } else if (dual) {
      mark("启用单向偏置拾取，检查只允许选边并取消");
      button("mcEdgeSeed");
      button("mcSinglePick");
      check(!get("mcFilter")->isEnabled(), "single bias filter");
      pick(54, 0, 10);
      done();
      check(qobject_cast<QComboBox *>(get("mcBias"))->currentIndex() == 1,
            "single bias");
      button("mcCancel");
      mark("选择右区上边，双向偏置八段，检查偏置比不能为一");
      button("mcEdgeSeed");
      pick(54, 0, 10);
      done();
      combo("mcMethod", 1);
      qobject_cast<QSpinBox *>(get("mcCount"))->setValue(8);
      combo("mcBias", 2);
      auto ratioBox = qobject_cast<QDoubleSpinBox *>(get("mcRatio"));
      ratioBox->setValue(1);
      check(!get("mcOK")->isEnabled() && message().contains("大于"),
            "unit bias accepted");
      wait(1100);
      mark("改为四比一，预览两端加密");
      ratioBox->setValue(4);
      button("mcApply");
      check(get("mcOK")->isEnabled(), "double preview");
      wait(1100);
      mark("在视口反向，再取消此次反向");
      button("mcSelectReverse");
      pick(54, 0, 10);
      button("mcAbort");
      button("mcOK");
      mark("在另一端重选，确认两端加密与八段保留");
      button("mcEdgeSeed");
      pick(36, 0, 10);
      done();
      check(!qobject_cast<QCheckBox *>(get("mcReverse"))->isChecked() &&
                qobject_cast<QSpinBox *>(get("mcCount"))->value() == 8 &&
                qobject_cast<QComboBox *>(get("mcBias"))->currentIndex() == 2,
            "lost double bias");
      button("mcOK");
      mark("选厚度边按尺寸播种，检查最大与最小尺寸倒置");
      button("mcEdgeSeed");
      pick(60, 0, 8);
      done();
      combo("mcBias", 2);
      auto fineBox = qobject_cast<QDoubleSpinBox *>(get("mcFine"));
      auto coarseBox = qobject_cast<QDoubleSpinBox *>(get("mcCoarse"));
      fineBox->setValue(.86);
      coarseBox->setValue(.8);
      check(!get("mcOK")->isEnabled() && message().contains("最大尺寸"),
            "inverted bounds");
      wait(1000);
      mark("最小尺寸零点八六，最大三点四四，应用预览");
      coarseBox->setValue(3.44);
      button("mcApply");
      wait(1000);
      mark("选择反向边，点击厚度边，改为中心加密并确认");
      button("mcSelectReverse");
      pick(60, 0, 2);
      done();
      check(message().contains("5 段") && get("mcOK")->isEnabled(),
            "size count " + message());
      button("mcOK");
      mark("重选厚度边，检查中心加密和尺寸上下限");
      button("mcEdgeSeed");
      pick(60, 0, 2);
      done();
      check(qobject_cast<QCheckBox *>(get("mcReverse"))->isChecked() &&
                qobject_cast<QDoubleSpinBox *>(get("mcFine"))->value() == .86 &&
                qobject_cast<QDoubleSpinBox *>(get("mcCoarse"))->value() ==
                    3.44,
            "lost size");
      button("mcOK");
    } else {
      auto fixSeed = [&](int x, int z, int number, bool biased) {
        button("mcEdgeSeed");
        pick(x, 0, z);
        done();
        combo("mcMethod", 1);
        qobject_cast<QSpinBox *>(get("mcCount"))->setValue(number);
        if (biased) {
          combo("mcBias", 1);
          qobject_cast<QDoubleSpinBox *>(get("mcRatio"))->setValue(4);
        }
        auto tabs = qobject_cast<QTabWidget *>(get("mcSeedTabs"));
        auto bar = tabs->tabBar();
        click(bar, bar->tabRect(1).center());
        combo("mcConstraint", 2);
        click(bar, bar->tabRect(0).center());
        button("mcApply");
      };
      mark("点击右区上边靠右处，固定八段，单向偏置四比一");
      fixSeed(54, 10, 8, true);
      check(get("mcOK")->isEnabled(),
            "reverse source seed rejected " + message());
      button("mcOK");
      mark("对应下边试设六段，检查冲突并取消");
      fixSeed(54, 0, 6, false);
      check(message().contains("固定段数") && !get("mcOK")->isEnabled(),
            "profile conflict " + message());
      wait(960);
      button("mcCancel");
      mark("右侧厚度边靠近顶端点击，固定四层并向上加密");
      fixSeed(60, 8, 4, true);
      check(get("mcOK")->isEnabled(), "non-path rail rejected " + message());
      button("mcOK");
      mark("左侧厚度边靠近底端点击，检查偏置方向冲突");
      fixSeed(0, 2, 4, true);
      check(message().contains("偏置方向") && !get("mcOK")->isEnabled(),
            "bias conflict " + message());
      wait(850);
      mark("反向偏置，确认两侧层位对齐");
      auto reverse = get("mcReverse");
      click(reverse, {9, reverse->height() / 2});
      check(get("mcOK")->isEnabled(), "bias repair " + message());
      button("mcOK");
      mark("从另一端重新打开上边，确认数量和加密方向未变");
      button("mcEdgeSeed");
      pick(36, 0, 10);
      done();
      check(qobject_cast<QSpinBox *>(get("mcCount"))->value() == 8 &&
                qobject_cast<QCheckBox *>(get("mcReverse"))->isChecked() &&
                qobject_cast<QDoubleSpinBox *>(get("mcRatio"))->value() == 4,
            "lost seed on reselect");
      button("mcOK");
    }
    mark("单元类型中全选两区，统一改为二次");
    button("mcType");
    button("mcAll");
    done();
    combo("mcOrder", 1);
    button("mcOK");
    mark("生成网格，检查反向扫掠的轮廓偏置与层高");
    button("mcGenerate");
    button("mcYes");
    check(viewer_->current_file() == path && viewer_->mesh_grid_ &&
              !viewer_->mapper_->GetScalarVisibility(),
          "bias generation");
    auto grid = viewer_->mesh_grid_;
    auto groups = grid->GetCellData()->GetArray("phys_id");
    check(groups, "physical ids");
    int totals[2] = {};
    QSet<int> layers[2], profile[2];
    QSet<vtkIdType> shared[2];
    for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
      auto cell = grid->GetCell(i);
      if (cell->GetCellDimension() != 3)
        continue;
      int side = int(groups->GetTuple1(i)) - 1;
      check((side == 0 || side == 1) &&
                cell->GetCellType() == VTK_BIQUADRATIC_QUADRATIC_WEDGE,
            "wedge order");
      ++totals[side];
      for (int j = 0; j < 18; ++j) {
        double p[3];
        cell->GetPoints()->GetPoint(j, p);
        if (std::abs(p[0] - 30) < 1.e-6)
          shared[side].insert(cell->GetPointId(j));
        if (j >= 6)
          continue;
        layers[side].insert(qRound(p[2] * 10000));
        if (side && std::abs(p[1]) < 1.e-6 && (p[2] < 1.e-6 || p[2] > 9.999999))
          profile[p[2] > 5].insert(qRound(p[0] * 10000));
      }
    }
    qInfo() << (mixedSeeds ? "E04S"
                : dual     ? "E04P"
                           : "E04O")
            << "positions" << profile[0] << profile[1] << layers[0]
            << layers[1];
    check(shared[0] == shared[1] && !shared[0].empty(),
          "interface disconnected");
    check(profile[0] == profile[1] && layers[0] == layers[1],
          "profiles or layers disagree");
    auto biasCheck = [&](QSet<int> set, int segments) {
      auto v = set.values();
      std::sort(v.begin(), v.end());
      if (dual) {
        check(v.size() == segments + 1, "double bias count");
        for (int i = 0; i < segments; ++i)
          check(std::abs(v[i] + v[segments - i] - v[0] - v.last()) <= 1,
                "double symmetry");
        double start = v[1] - v[0],
               mid = v[(segments - 1) / 2 + 1] - v[(segments - 1) / 2];
        check(std::abs((segments == 8 ? mid / start : start / mid) - 4) < .003,
              "double bias direction/ratio");
        return;
      }
      check(v.size() == segments + 1 &&
                std::abs(double(v[1] - v[0]) / (v.last() - v[v.size() - 2]) -
                         4) < .002,
            "bias ratio or direction");
    };
    biasCheck(profile[0], 8);
    biasCheck(layers[0], dual ? 5 : 4);
    if (dual)
      qInfo() << (mixedSeeds ? "E04S" : "E04P")
              << "PASS 8+5 divisions, ratio 4, WEDGE18 left right shared"
              << totals[0] << totals[1] << shared[0].size();
    else
      qInfo() << "E04O PASS 8+4 divisions, ratio 4, WEDGE18 left right shared"
              << totals[0] << totals[1] << shared[0].size();
    mark("网格验证，核对整件及左侧单区的单元数量");
    check(verify(0) == totals[0] + totals[1], "whole verification");
    button("verifyDismiss");
    check(verify(1) == totals[0], "regional verification");
    button("verifyDismiss");
    mcp();
    qInfo("mesh_ui_e04_%s PASS", qPrintable(stage));
    return;
  }
  if (oppositeSweep) {
    mark("全选相邻两区，选择六面体主导扫掠");
    button("mcControls");
    button("mcAll");
    done();
    combo("mcShape", 1);
    mark("重定义路径，接受左区高亮，右区反向后确认");
    button("mcRedefine");
    button("mcAccept");
    button("mcFlip");
    check(qobject_cast<QPushButton *>(get("mcAccept"))->text() == "是",
          "confirm flip");
    button("mcAccept");
    check(get("mcOK")->isEnabled() && message().contains("反向路径分层一致"),
          "opposite paths blocked " + message());
    wait(1100);
    button("mcOK");
    mark("右区试设四层，检查共边层位冲突");
    button("mcControls");
    pick(45, 10, 10);
    done();
    combo("mcTechnique", 3);
    auto layers = qobject_cast<QSpinBox *>(get("mcLayers"));
    check(layers->value() == 4 && !get("mcOK")->isEnabled() &&
              message().contains("共用边"),
          "unequal layers accepted");
    wait(1000);
    mark("改回两层，确认冲突解除后取消预览");
    layers->setValue(2);
    wait(1330);
    check(get("mcOK")->isEnabled() && message().contains("分层一致"),
          "matching layers rejected");
    button("mcCancel");
    auto buildStack = [&](bool quadratic) {
      QString target = quadratic ? path : dir + "/opposite_linear.msh";
      gmsh_panel_->set_mesh_output_path(target);
      button("mcGenerate");
      button("mcYes");
      check(viewer_->current_file() == target && viewer_->mesh_grid_ &&
                !viewer_->mapper_->GetScalarVisibility(),
            "reversed sweep generation");
      auto grid = viewer_->mesh_grid_;
      auto groups = grid->GetCellData()->GetArray("phys_id");
      check(groups, "no region ids");
      int counts[2][2] = {};
      QSet<vtkIdType> shared[2];
      for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
        auto cell = grid->GetCell(i);
        if (cell->GetCellDimension() != 3)
          continue;
        int side = int(groups->GetTuple1(i)) - 1;
        check(side == 0 || side == 1, "region id");
        auto type = cell->GetCellType();
        bool brick =
            type == (quadratic ? VTK_TRIQUADRATIC_HEXAHEDRON : VTK_HEXAHEDRON);
        check(brick || type == (quadratic ? VTK_BIQUADRATIC_QUADRATIC_WEDGE
                                          : VTK_WEDGE),
              "sweep element order");
        ++counts[side][brick];
        int k = brick ? 4 : 3;
        for (int j = 0; j < k; ++j) {
          double a[3], b[3];
          cell->GetPoints()->GetPoint(j, a);
          cell->GetPoints()->GetPoint(j + k, b);
          check(std::hypot(b[0] - a[0], b[1] - a[1],
                           b[2] - a[2] - (side ? -5. : 5.)) < 1.e-5,
                "element direction lost");
        }
        for (int j = 0; j < cell->GetNumberOfPoints(); ++j)
          if (std::abs(cell->GetPoints()->GetPoint(j)[0] - 30) < 1.e-6)
            shared[side].insert(cell->GetPointId(j));
      }
      check(shared[0] == shared[1] && shared[0].size() >= (quadratic ? 9 : 4),
            "interface split");
      check(counts[1][1] > counts[1][0] && counts[1][0] > 0 &&
                counts[0][0] > 0 &&
                (quadratic ? counts[0][1] == 0 : counts[0][1] > counts[0][0]),
            "region types");
      qInfo() << "E04N PASS order" << (quadratic ? 2 : 1) << "left hex wedge"
              << counts[0][1] << counts[0][0] << "right hex wedge"
              << counts[1][1] << counts[1][0] << "shared" << shared[0].size();
      return counts[0][0] + counts[0][1] + counts[1][0] + counts[1][1];
    };
    mark("生成线性网格，两区保留相反堆叠方向");
    const int linear = buildStack(false);
    mark("验证线性网格，核对六面体和楔形数量");
    check(verify(0) == linear, "linear verification");
    button("verifyDismiss");
    mark("仅左区改为楔形，保留右区反向路径");
    button("mcControls");
    pick(15, 10, 10);
    done();
    combo("mcShape", 3);
    check(message().contains("分层一致"), "opposite direction lost");
    button("mcOK");
    mark("全选两个区域，统一切换为二次单元");
    button("mcType");
    button("mcAll");
    done();
    combo("mcOrder", 1);
    button("mcOK");
    mark("重新生成，复核二次单元的方向和共面连接");
    const int quadratic = buildStack(true);
    mark("验证整件网格，再单独核对左区楔形");
    check(verify(0) == quadratic, "quadratic verification");
    button("verifyDismiss");
    check(verify(1) > 0 &&
              get("verifySummary")->property("tested").toInt() < quadratic,
          "regional verification");
    button("verifyDismiss");
    mcp();
    qInfo("mesh_ui_e04_opposite_sweep PASS");
    return;
  }
  if (shapeSweep) {
    auto control = [&](int x, int index) {
      button("mcControls");
      pick(x, 10, 10);
      done();
      combo("mcShape", index);
      check(qobject_cast<QComboBox *>(get("mcTechnique"))->currentIndex() == 1,
            "sweep unavailable");
      button("mcOK");
    };
    mark("网格控制 → 左区选择六面体主导，使用扫掠");
    control(15, 1);
    mark("右区选择楔形扫掠，保留左区设置");
    control(45, 3);
    mark("两区混选，预览统一形状后取消");
    button("mcControls");
    button("mcAll");
    done();
    check(qobject_cast<QComboBox *>(get("mcShape"))->currentIndex() == -1 &&
              !get("mcOK")->isEnabled(),
          "mixed shape overwrite");
    combo("mcShape", 3);
    check(get("mcOK")->isEnabled(), "common shape unavailable");
    button("mcCancel");
    mark("单选右区试改二次，共用边界阻止单侧升阶");
    button("mcType");
    pick(45, 10, 10);
    done();
    check(message().contains("WEDGE6"), "lost wedge setting");
    combo("mcOrder", 1);
    check(message().contains("共用边界") && !get("mcOK")->isEnabled(),
          "hanging nodes");
    button("mcCancel");
    mark("Shift 加选两区，中键结束，统一选择二次");
    button("mcType");
    pick(45, 10, 10);
    pick(15, 10, 10, true);
    done();
    combo("mcOrder", 1);
    auto tabs = qobject_cast<QTabBar *>(get("mcShapes"));
    check(tabs && tabs->isTabEnabled(0) && tabs->isTabEnabled(1) &&
              !tabs->isTabEnabled(2) && message().contains("HEX27"),
          "shape tabs");
    mark("切换楔形页签，核对两种单元类型并确认");
    click(tabs, tabs->tabRect(1).center());
    check(message().contains("WEDGE18"), "wedge type");
    click(tabs, tabs->tabRect(0).center());
    button("mcOK");
    mark("生成部件网格，检查左区六面体主导与右区纯楔形");
    button("mcGenerate");
    button("mcYes");
    check(viewer_->current_file() == path && viewer_->mesh_grid_ &&
              !viewer_->mapper_->GetScalarVisibility(),
          "shape sweep generation");
    auto grid = viewer_->mesh_grid_;
    auto groups = grid->GetCellData()->GetArray("phys_id");
    check(groups, "missing physical groups");
    int bricks = 0, residual = 0, wedges = 0;
    QSet<vtkIdType> shared[2];
    for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
      auto cell = grid->GetCell(i);
      if (cell->GetCellDimension() != 3)
        continue;
      const int side = int(groups->GetTuple1(i)) - 1;
      check(side == 0 || side == 1, "wrong physical group");
      if (cell->GetCellType() == VTK_TRIQUADRATIC_HEXAHEDRON) {
        check(!side, "hex in wedge region");
        ++bricks;
      } else {
        check(cell->GetCellType() == VTK_BIQUADRATIC_QUADRATIC_WEDGE,
              "non-quadratic wedge");
        ++(side ? wedges : residual);
      }
      for (int j = 0; j < cell->GetNumberOfPoints(); ++j) {
        const double x = cell->GetPoints()->GetPoint(j)[0];
        check(side ? x >= 29.99999 : x <= 30.00001, "wrong side");
        if (std::abs(x - 30) < .00001)
          shared[side].insert(cell->GetPointId(j));
      }
    }
    check(bricks > residual && wedges > 0 && shared[0].size() >= 9 &&
              shared[0] == shared[1],
          "shared interface");
    qInfo() << "E04L PASS left hex/wedge, right wedge, shared" << bricks
            << residual << wedges << shared[0].size();
    mark("网格验证 → 检查整个部件，核对全部单元");
    check(verify(0) == bricks + residual + wedges, "both regions");
    button("verifyDismiss");
    mark("按区域只检查左侧，再复查右侧");
    check(verify(1) == bricks + residual, "left totals");
    button("verifyReselect");
    combo("verifyScope", 1);
    pick(45, 8, 10);
    done();
    button("verifyHighlight");
    check(get("verifySummary")->property("tested").toInt() == wedges &&
              !get("verifySummary")->property("errors").toInt(),
          "right totals");
    button("verifyDismiss");
    mcp();
    qInfo("mesh_ui_e04_shape_sweep PASS");
    return;
  }
  if (mixedOrder) {
    mark(mixedSweep ? "全选两个独立区域，选择楔形扫掠"
                    : "全选两个独立区域，选择自由四面体");
    button("mcControls");
    button("mcAll");
    done();
    combo("mcShape", mixedSweep ? 3 : 2);
    button("mcOK");
    const int high = mixedSweep ? 10 : 64, low = 74 - high;
    mark(mixedSweep ? "单元类型 → 左区指定二次楔形"
                    : "单元类型 → 右区指定二次四面体");
    button("mcType");
    pick(high, 8, 10);
    done();
    combo("mcOrder", 1);
    check(message().contains(mixedSweep ? "WEDGE18" : "TET10"),
          "quadratic region");
    mark("分析族选热传导，确认单区设置");
    combo("mcFamily", 2);
    button("mcOK");
    mark("另一区仍为线性，取消后保留原阶次");
    button("mcType");
    pick(low, 8, 10);
    done();
    check(message().contains(mixedSweep ? "WEDGE6" : "TET4"), "linear region");
    button("mcCancel");
    mark("Shift 加选两区，预览统一阶次，再恢复各区设置");
    button("mcType");
    pick(low, 8, 10);
    pick(high, 8, 10, true);
    done();
    auto degree = qobject_cast<QComboBox *>(get("mcOrder"));
    check(degree->currentIndex() == -1 && degree->count() == 2 &&
              qobject_cast<QComboBox *>(get("mcFamily"))->currentIndex() ==
                  -1 &&
              !get("mcOK")->isEnabled(),
          "mixed settings overwritten");
    combo("mcOrder", 0);
    check(!get("mcOK")->isEnabled(), "missing family accepted");
    combo("mcFamily", 0);
    check(get("mcOK")->isEnabled(), "unified type rejected");
    button("mcCancel");
    mark("生成部件网格，核对线性和二次单元");
    button("mcGenerate");
    button("mcYes");
    check(viewer_->current_file() == path && viewer_->mesh_grid_ &&
              !viewer_->mapper_->GetScalarVisibility(),
          "mixed generation");
    QSet<int> labels[2];
    auto grid = viewer_->mesh_grid_;
    auto ids = grid->GetCellData()->GetArray("elem_tag");
    check(ids, "element labels");
    for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
      auto cell = grid->GetCell(i);
      if (cell->GetCellDimension() != 3)
        continue;
      bool right = cell->GetPoints()->GetPoint(0)[0] > 50;
      int q = right != mixedSweep;
      check(cell->GetCellType() ==
                (mixedSweep ? (q ? VTK_BIQUADRATIC_QUADRATIC_WEDGE : VTK_WEDGE)
                            : (q ? VTK_QUADRATIC_TETRA : VTK_TETRA)),
            "wrong regional order");
      labels[q].insert(int(ids->GetTuple1(i)));
    }
    check(!labels[0].empty() && !labels[1].empty() &&
              !labels[0].intersects(labels[1]),
          "missing region");
    mark("网格验证 → 选择整个部件，只检查几何偏差因子");
    check(verify(0) == labels[0].size() + labels[1].size(),
          "mixed part selection");
    auto tabs = qobject_cast<QTabWidget *>(get("verifyTabs"));
    auto tab = [&](int i) {
      auto bar = tabs->tabBar();
      click(bar, bar->tabRect(i).center());
    };
    for (auto box : tabs->currentWidget()->findChildren<QCheckBox *>())
      if (box->isVisible() && box->isChecked())
        button(box->objectName());
    tab(2);
    button("verifyWarnings");
    tab(1);
    button("enableDeviation");
    auto limit = qobject_cast<QDoubleSpinBox *>(get("verifyDeviation"));
    auto summary = get("verifySummary");
    check(qobject_cast<QLabel *>(summary)->text().contains(
              QString("线性 %1 · 二次 %2")
                  .arg(labels[0].size())
                  .arg(labels[1].size())),
          "missing order counts");
    QJsonObject results;
    auto measure = [&](QString name, double value, int zone) {
      limit->setValue(value);
      button("verifyHighlight");
      QStringList hits = viewer_->property("verifyHighlighted").toStringList();
      int n = summary->property("deviationCount").toInt();
      int total = summary->property("tested").toInt();
      int counts[2] = {};
      for (const auto &hit : hits) {
        int q = labels[1].contains(hit.toInt());
        check(labels[q].contains(hit.toInt()) && (zone < 0 || zone == q),
              "foreign label");
        ++counts[q];
      }
      qInfo() << "E04J measure" << name << n << total << counts[0] << counts[1]
              << qobject_cast<QLabel *>(summary)->text();
      check(n > 0 && n <= total &&
                total == (zone < 0 ? labels[0].size() + labels[1].size()
                                   : labels[zone].size()) &&
                summary->property("highlightedWarnings").toInt() == hits.size(),
            "regional statistics");
      check((counts[0] > 0) == (zone != 1 && value < .2) &&
                (counts[1] > 0) == (zone != 0 && value < .02),
            "wrong order highlighted");
      results[name] = QJsonObject{
          {"elements", total},
          {"measured", n},
          {"threshold", value},
          {"tags", QJsonArray::fromStringList(hits)},
          {"mean", summary->property("deviationMean").toDouble()},
          {"worst", summary->property("deviationWorst").toDouble()}};
      wait(900);
      return hits;
    };
    mark("默认值 0.2，检查两个区域均无超限");
    measure("default", .2, -1);
    mark("阈值 0.02，仅线性区域孔壁超限");
    measure("linearOnly", .02, -1);
    mark("收紧到 0.000020，保存两区孔壁单元集");
    button("verifyCreateSet");
    qobject_cast<QLineEdit *>(get("verifySetName"))->setText("MixedBore");
    auto hits = measure("both", .00002, -1);
    for (int q : {1, 0}) {
      mark(q ? "重新选择二次区域，单独核对曲边偏差"
             : "重新选择线性区域，单独核对直边偏差");
      button("verifyReselect");
      combo("verifyScope", 1);
      pick(q ? high : low, 8, 10);
      done();
      measure(q ? "quadratic" : "linear", .00002, q);
    }
    mark("关闭验证，从已保存集合回选两区孔壁");
    button("verifyDismiss");
    button("verifySavedSets");
    check(viewer_->property("verifyHighlighted").toStringList() == hits,
          "mixed set recall");
    wait(980);
    button("verifyDismiss");
    check(!viewer_->mapper_->GetScalarVisibility() &&
              !viewer_->findChild<QWidget *>("viewerArrays"),
          "legacy view");
    QFile proof(clip + ".json");
    check(proof.open(QIODevice::WriteOnly) &&
              proof.write(QJsonDocument(results).toJson()) > 0,
          "mixed proof");
    proof.close();
    mcp();
    qInfo("E04J PASS %s linear=%d quadratic=%d mixed labels=%d",
          qPrintable(stage), int(labels[0].size()), int(labels[1].size()),
          int(hits.size()));
    qInfo("mesh_ui_e04_%s PASS", qPrintable(stage));
    return;
  }
  if (!hole) {
    mark("选择左段长边，中键完成，按数量播种");
    button("mcEdgeSeed");
    pick(15, 0, 10);
    done();
    combo("mcMethod", 1);
    qobject_cast<QSpinBox *>(get("mcCount"))->setValue(8);
    auto seedTabs = qobject_cast<QTabWidget *>(get("mcSeedTabs"));
    seedTabs->setCurrentIndex(1);
    check(qobject_cast<QComboBox *>(get("mcConstraint"))->currentIndex() == 1,
          "partially constrained by default");
    combo("mcConstraint", 0);
    check(qobject_cast<QComboBox *>(get("mcConstraint"))->currentIndex() == 0,
          "free constraint selectable");
    combo("mcConstraint", 2);
    seedTabs->setCurrentIndex(0);
    if (extended) {
      mark("单向偏置 4 比 1，反转后核对实际八段节点");
      combo("mcBias", 1);
      qobject_cast<QDoubleSpinBox *>(get("mcRatio"))->setValue(4);
      auto reverse = get("mcReverse");
      click(reverse, {9, reverse->height() / 2});
    }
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
    seedTabs = qobject_cast<QTabWidget *>(get("mcSeedTabs"));
    seedTabs->setCurrentIndex(1);
    combo("mcConstraint", 2);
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
    if (extended) {
      mark(swept ? "回选失败区域，保留高亮，中键返回控制"
                 : "回选失败区域，保留高亮，中键返回控制，改选自由四面体");
      button("mcRetry");
      wait(750);
      done();
      check(message().contains("切分"), "retry region");
    }
    if (swept) {
      mark(mixed ? "选择六面体主导，检查自动切换到扫掠"
                 : "选择楔形，检查扫掠技术和孔轴方向");
      combo("mcShape", mixed ? 1 : 3);
      check(qobject_cast<QComboBox *>(get("mcTechnique"))->currentIndex() == 1,
            "sweep not selected");
      mark("重新定义扫掠路径，翻转方向并接受");
      button("mcRedefine");
      button("mcFlip");
      button("mcAccept");
    } else
      combo("mcShape", 2);
    wait();
    button("mcOK");
  }
  mark(swept       ? "网格 → 单元类型，选择二次 " + family
       : quadratic ? "网格 → 单元类型，选择二次四面体 TET10"
                   : "网格 → 单元类型，复核形状、阶次与分析限制");
  button("mcType");
  if (!hole)
    both();
  check(message().contains(mixed   ? "HEX8"
                           : swept ? "WEDGE6"
                           : hole  ? "TET4"
                                   : "HEX8"),
        "wrong element type");
  combo("mcOrder", 1);
  check(message().contains(hole ? family : "HEX27"), "order filter");
  wait(900);
  if (!quadratic)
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
            !viewer_->findChild<QWidget *>("viewerArrays"),
        "old data view after generation");
  {
    // Opening and cancelling Verify must never restore the legacy scalar view.
    mark("进入验证，再退出，检查网格视图和当前方向");
    button("meshVerify");
    button("meshVerify");
    check(viewer_->actor_->GetVisibility() &&
              viewer_->actor_->GetProperty()->GetEdgeVisibility() &&
              !viewer_->mapper_->GetScalarVisibility() &&
              !viewer_->findChild<QWidget *>("viewerArrays") &&
              std::abs(cam->GetDirectionOfProjection()[0] - direction[0]) <
                  1.e-5,
          "verification changed mesh presentation");
  }
  int count = 0;
  QJsonObject connectivity;
  QMap<int, int> typeCounts;
  {
    ScopedGmshFileModel file(path);
    gmsh::vectorpair groups;
    gmsh::model::getPhysicalGroups(groups, 3);
    check(groups.size() == (hole ? 1u : 2u), "physical groups");
    QMap<QString, QSet<size_t>> nodes;

    for (auto [dim, id] : groups) {
      std::string name;
      gmsh::model::getPhysicalName(dim, id, name);
      std::vector<int> entities;
      gmsh::model::getEntitiesForPhysicalGroup(dim, id, entities);
      check(entities.size() == 1, "group membership");
      std::vector<int> types;
      std::vector<std::vector<size_t>> elems, ids;
      gmsh::model::mesh::getElements(types, elems, ids, dim, entities.front());
      if (mixed)
        check(types.size() == 2 &&
                  std::find(types.begin(), types.end(), 12) != types.end() &&
                  std::find(types.begin(), types.end(), 13) != types.end(),
              "expected HEX27 and WEDGE18");
      else
        check(types.size() == 1 && types.front() == (swept       ? 13
                                                     : quadratic ? 11
                                                     : hole      ? 4
                                                                 : 5),
              "unexpected element shape");
      auto key = QString::fromStdString(name);
      for (size_t k = 0; k < types.size(); ++k) {
        nodes[key].unite(QSet<size_t>(ids[k].begin(), ids[k].end()));
        count += int(elems[k].size());
        typeCounts[types[k]] += int(elems[k].size());
        if (!hole)
          check(elems[k].size() == (key == "Left" ? 64u : 48u),
                "incorrect edge divisions");
        std::vector<double> jac;
        gmsh::model::mesh::getElementQualities(elems[k], jac, "minDetJac");
        check(!jac.empty() && *std::min_element(jac.begin(), jac.end()) > 0,
              "invalid Jacobian");
      }
    }
    int common = (nodes["Left"] & nodes["Right"]).size();
    if (hole)
      check(nodes.contains("Plate") && count > 0, "plate missing");
    else {
      check(common == 15 && count == 112, "shared interface");
      if (extended) {
        QList<double> x;
        for (auto id : nodes["Left"]) {
          std::vector<double> xyz, uv;
          int d, tag;
          gmsh::model::mesh::getNode(id, xyz, uv, d, tag);
          if (std::abs(xyz[1]) < 1e-5 && std::abs(xyz[2] - 10) < 1e-5)
            x << xyz[0];
        }
        std::sort(x.begin(), x.end());
        qInfo() << "R09 biased" << x;
        check(x.size() == 9, "node count");
        double ratio = (x[1] - x[0]) / (x[8] - x[7]);
        check(std::abs(qMax(ratio, 1 / ratio) - 4) < .01, "actual bias");
      }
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
    if (swept) {
      auto grid = viewer_->mesh_grid_;
      check(grid && grid->GetNumberOfCells() >= count, "missing swept mesh");
      auto tags = grid->GetPointData()->GetArray("node_tag");
      auto labels = grid->GetCellData()->GetArray("elem_tag");
      check(tags && labels, "missing mesh labels");
      for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
        auto cell = grid->GetCell(i);
        if (cell->GetCellDimension() != 3)
          continue;
        check(cell->GetCellType() == VTK_BIQUADRATIC_QUADRATIC_WEDGE ||
                  (mixed && cell->GetCellType() == VTK_TRIQUADRATIC_HEXAHEDRON),
              "incomplete viewport cell");
        QJsonArray points;
        for (int j = 0; j < cell->GetNumberOfPoints(); ++j)
          points.append(int(tags->GetTuple1(cell->GetPointId(j))));
        connectivity[QString::number(int(labels->GetTuple1(i)))] = points;
      }
      check(connectivity.size() == count, "viewport labels");
      qInfo() << "E04I PASS complete viewport elements" << typeCounts;
    }
    QString summary =
        swept
            ? (mixed ? QString("%1 个 HEX27 与 %2 个 WEDGE18")
                           .arg(typeCounts[12])
                           .arg(typeCounts[13])
                     : QString("%1 个 WEDGE18，检查中间节点与面心").arg(count))
        : hole ? QString("带孔件 · %1 个 %2 · 无反转单元")
                     .arg(count)
                     .arg(quadratic ? "TET10" : "TET4")
               : "左段 64 + 右段 48 个 HEX8 · 界面共用 15 个节点";
    console_->appendPlainText(summary);
    mark(summary);
    wait(2100);
    if (!extended)
      qInfo("mesh_ui_p1b_%s PASS cells=%d shared=%d minDetJac>0",
            qPrintable(stage), count, common);
  }
  if (!extended)
    return;
  auto generate = [&](QString file) {
    gmsh_panel_->set_mesh_output_path(file);
    button("mcGenerate");
    button("mcYes");
    wait(800);
    check(viewer_->current_file() == file && QFileInfo(file).size() > 0,
          "missing mesh " + file);
    check(!mesh_work_window_->isVisible() &&
              !viewer_->mapper_->GetScalarVisibility(),
          "legacy mesh display");
  };
  auto read = [&](QString file, int dim, QSet<int> allowed) {
    ScopedGmshFileModel result(file);
    std::vector<int> types;
    std::vector<std::vector<size_t>> elems, ids;
    gmsh::model::mesh::getElements(types, elems, ids, dim);
    int n = 0;
    for (int i = 0; i < int(types.size()); i++) {
      check(allowed.contains(types[i]),
            "unexpected type " + QString::number(types[i]));
      std::vector<double> jac;
      gmsh::model::mesh::getElementQualities(elems[i], jac, "minDetJac");
      check(!jac.empty() && *std::min_element(jac.begin(), jac.end()) > 0,
            "invalid mesh");
      n += elems[i].size();
      qInfo() << "R09 readback" << QFileInfo(file).fileName() << types[i]
              << elems[i].size() << *std::min_element(jac.begin(), jac.end());
    }
    check(n > 0, "empty mesh");
    return n;
  };
  if (deviation) {
    mark("选择带孔部件，关闭其他形状与分析警告");
    check(verify(0) == count, "native verification");
    auto tabs = qobject_cast<QTabWidget *>(get("verifyTabs"));
    auto tab = [&](int i) {
      auto bar = tabs->tabBar();
      click(bar, bar->tabRect(i).center());
    };
    for (auto box : tabs->currentWidget()->findChildren<QCheckBox *>())
      if (box->isVisible() && box->isChecked())
        button(box->objectName());
    tab(2);
    button("verifyWarnings");
    tab(1);
    mark("尺寸指标 → 几何偏差因子，检查默认阈值 0.2");
    auto limit = qobject_cast<QDoubleSpinBox *>(get("verifyDeviation"));
    auto summary = get("verifySummary");
    check(!limit->isEnabled() && limit->value() == .2, "initial deviation");
    button("enableDeviation");
    button("verifyHighlight");
    auto n = summary->property("deviationCount").toInt();
    double worst = summary->property("deviationWorst").toDouble();
    qInfo() << (swept       ? "E04I measurements"
                : quadratic ? "E04H measurements"
                            : "E04F measurements")
            << n << worst << qobject_cast<QLabel *>(summary)->text();
    check(n > 0 && n < count && worst > (quadratic ? .00002 : .02) &&
              worst < (quadratic ? .001 : .2) &&
              summary->property("highlighted").toInt() == 0,
          "native deviation");
    wait(750);
    if (quadratic) {
      mark("沿用一次网格的 0.02 阈值，检查二次曲边无超限");
      limit->setValue(.02);
      button("verifyHighlight");
      check(summary->property("deviationCount").toInt() == n &&
                summary->property("highlighted").toInt() == 0 &&
                summary->property("deviationWorst").toDouble() == worst,
            "changed threshold altered measurements");
      wait(950);
    }
    mark(quadratic ? "阈值调至 0.000020，按二次曲边偏差创建孔壁单元集"
                   : "阈值调至 0.02，按几何偏差高亮并创建孔壁单元集");
    limit->setValue(quadratic ? .00002 : .02);
    button("verifyCreateSet");
    qobject_cast<QLineEdit *>(get("verifySetName"))->setText("BoreGap");
    button("verifyHighlight");
    auto hits = [&] {
      return viewer_->property("verifyHighlighted").toStringList();
    };
    const auto tagged = hits();
    auto table = qobject_cast<QTableWidget *>(get("verifyResults"));
    check(summary->property("highlightedWarnings").toInt() == tagged.size() &&
              summary->property("highlighted").toInt() == tagged.size(),
          "size warnings must match highlighted cells");
    check(!tagged.isEmpty() && tagged.size() < n && table->rowCount() > 0 &&
              table->item(0, 2)->text().contains("几何偏差因子"),
          "gap tags");
    if (quadratic) {
      auto actors = viewer_->renderer_->GetActors();
      actors->InitTraversal();
      int overlays = 0;
      while (auto actor = actors->GetNextActor()) {
        if (!actor->GetVisibility() || !actor->GetMapper())
          continue;
        auto grid = actor->GetMapper()->GetInput();
        if (!grid || grid->GetNumberOfCells() != tagged.size())
          continue;
        for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i)
          check(swept ? (grid->GetCellType(i) ==
                             VTK_BIQUADRATIC_QUADRATIC_WEDGE ||
                         (mixed &&
                          grid->GetCellType(i) == VTK_TRIQUADRATIC_HEXAHEDRON))
                      : grid->GetCellType(i) == VTK_QUADRATIC_TETRA,
                "linearized highlight");
        ++overlays;
      }
      check(overlays == 1, "missing quadratic warning overlay");
      qInfo("%s PASS warning overlay contains %d quadratic cells",
            swept ? "E04I" : "E04H", int(tagged.size()));
    }
    QJsonObject report{{"elements", count},
                       {"measured", n},
                       {"threshold", limit->value()},
                       {"mean", summary->property("deviationMean").toDouble()},
                       {"worst", worst},
                       {"tags", QJsonArray::fromStringList(tagged)}};
    if (swept)
      report["viewport"] = connectivity;
    QFile proof(clip + ".json");
    check(proof.open(QIODevice::WriteOnly) &&
              proof.write(QJsonDocument(report).toJson()) > 0,
          "gap report");
    proof.close();
    wait(920);
    mark("从超限列表定位单元，核对原始编号与偏差");
    click(table->viewport(), table->visualItemRect(table->item(0, 0)).center());
    check(viewer_->property("verifyLocated").toInt() == tagged.front().toInt(),
          "gap location");
    wait(980);
    mark("恢复默认值并重新高亮，再回选保存的孔壁集");
    button("verifyDefaults");
    check(!limit->isEnabled() && limit->value() == .2, "defaults");
    button("verifyHighlight");
    check(summary->property("deviationCount").toInt() == 0, "stale statistics");
    auto list = qobject_cast<QComboBox *>(get("verifySets"));
    auto index = list->findText("BoreGap");
    check(index >= 0, "missing saved set");
    list->setCurrentIndex(index);
    emit list->activated(index);
    wait(1050);
    check(hits() == tagged, "deviation set recall");
    button("verifyDismiss");
    if (tour == MeshTour::Deviation &&
        !qEnvironmentVariableIsSet("GMP_E04_SAVE")) {
      for (bool reusable : {false, true}) {
        button("verifySavedSets");
        check(viewer_->property("verifyReused").toBool() == reusable &&
                  hits() == tagged,
              "geometry measurement cache isolation");
        button("verifyDismiss");
      }
      // Simulate a same-size replacement before the file watcher fires.
      auto recall = qobject_cast<QToolButton *>(get("verifySavedSets"));
      QFile f(path);
      check(f.open(QIODevice::ReadWrite), "test mesh open");
      auto offset = f.read(64).indexOf(' ');
      check(offset > 0 && f.seek(offset) && f.write("\t") == 1 && f.flush(),
            "same-size replacement");
      recall->click();
      bool refused = !recall->isVisible() &&
                     !findChild<QDialog *>("meshVerifyDialog")->isVisible() &&
                     hits().isEmpty() &&
                     statusBar()->currentMessage().contains("没有匹配");
      check(f.seek(offset) && f.write(" ") == 1, "restore mesh");
      f.close();
      check(refused, "reject stale set");
      qInfo("E04AD PASS bypass for CAD measurements, reuse when unchanged, "
            "reject same-size edit");
    }
    if (swept) {
      check(viewer_->actor_->GetVisibility() &&
                !viewer_->mapper_->GetScalarVisibility(),
            "mesh display after verify");
      mcp();
      qInfo("E04I PASS native %s total=%d measured=%d highlighted=%d defaults "
            "recall",
            qPrintable(family), count, n, int(tagged.size()));
      qInfo("mesh_ui_e04_%s PASS", qPrintable(stage));
      return;
    }
    if (!quadratic && qEnvironmentVariableIsSet("GMP_E04_SAVE")) {
      mark("另存带孔件工程，将原几何与验证集一起保存");
      saveAs(dir + "/交付/Plate.gmp.yaml");
      qInfo("E04G PASS saved mesh, CAD and verification set");
    }
    mark("原文件发生变化，重新验证时禁用旧几何关联");
    QFile modified(path);
    const auto originalSize = modified.size();
    check(modified.open(QIODevice::Append) && modified.write("\n") == 1,
          "test mesh drift");
    modified.close();
    // Verification exits when the file watcher replaces the viewport source.
    // Start the next selection only after that replacement.
    QElapsedTimer reload;
    reload.start();
    while (viewer_->last_file_size_ != originalSize + 1 &&
           reload.elapsed() < 6000)
      wait(120);
    check(viewer_->last_file_size_ == originalSize + 1, "mesh reload");
    check(verify(0) == count, "changed verification");
    tab(1);
    check(!get("enableDeviation")->isEnabled() && !limit->isEnabled(),
          "stale geometry");
    wait(890);
    button("verifyDismiss");
    check(modified.resize(originalSize), "restore original mesh");
    mark("打开独立网格副本，检查几何偏差因子禁用");
    auto orphan = dir + "/orphan.msh";
    check(QFile::copy(path, orphan), "orphan fixture");
    viewer_->set_mesh_file(orphan);
    wait(780);
    check(verify(0) == count, "orphan verification");
    tab(1);
    check(!get("enableDeviation")->isEnabled() && !limit->isEnabled(),
          "orphan metric");
    wait(1080);
    button("verifyDismiss");
    mcp();
    qInfo("%s PASS native %s total=%d measured=%d highlighted=%d defaults "
          "recall changed-file orphan",
          quadratic ? "E04H" : "E04F", quadratic ? "TET10" : "TET4", count, n,
          int(tagged.size()));
    qInfo("mesh_ui_e04_%s PASS", quadratic ? "quadratic" : "deviation");
    return;
  }
  if (hole) {
    mark("分别拾取单元面和边，检查相连单元");
    for (int scope : {4, 5}) {
      int n = verify(scope);
      check(n < count, "scope");
      button("verifyDismiss");
    }
    mark("旋转带孔件，菜单进入验证，取消并用 Esc 再次退出");
    auto tree = model_tree_->currentItem();
    viewer_->orbit_camera(-7, 4, 1.);
    wait();
    auto clean = [&] {
      check(!viewer_->findChild<QWidget *>("viewerArrays") &&
                !mesh_work_window_->isVisible() &&
                !module_work_window_->isVisible() &&
                findChildren<QToolButton *>("meshVerify").size() == 1 &&
                viewer_->property("verifyHighlighted").toStringList().isEmpty() &&
                viewer_->property("verifyLocated").toInt() == -1 &&
                !findChild<QLabel *>("verifyPrompt")->isVisible() &&
                findChild<QLabel *>("verifyPrompt")->text().isEmpty(),
            "legacy UI or stale verify state");
    };
    auto action = findChild<QAction *>("actionMeshVerify");
    check(action && action == findChild<QToolButton *>("meshVerify")->defaultAction(),
          "different mesh verify commands");
    action->trigger();
    wait();
    combo("verifyScope", 2);
    button("verifyCancel");
    clean();
    button("meshVerify");
    check(qobject_cast<QComboBox *>(get("verifyScope"))->currentIndex() == 0,
          "stale verify scope");
    QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(viewer_->vtk_widget_, &esc);
    wait();
    clean();
    mark("验证带孔部件，调低长宽比阈值，高亮并点击结果定位");
    auto cam = viewer_->renderer_->GetActiveCamera();
    double pos[3];
    cam->GetPosition(pos);
    check(verify(0) == count, "full scan");
    qobject_cast<QDoubleSpinBox *>(get("verifyAspect"))->setValue(1.01);
    button("verifyHighlight");
    auto table = qobject_cast<QTableWidget *>(get("verifyResults"));
    check(table->rowCount() > 0, "empty quality table");
    click(table->viewport(), table->visualItemRect(table->item(0, 0)).center());
    check(viewer_->property("verifyLocated").toInt() > 0, "failed to locate");
    mark("关闭定位结果，检查原视角、模型树、着色、焦点及提示区");
    button("verifyDismiss");
    clean();
    check(model_tree_->currentItem() == tree &&
              viewer_->actor_->GetVisibility() &&
              viewer_->actor_->GetProperty()->GetEdgeVisibility() &&
              !viewer_->mapper_->GetScalarVisibility() &&
              !viewer_->scalar_bar_->GetVisibility() &&
              focusWidget() == viewer_->vtk_widget_,
          "mesh exit presentation, tree or focus " +
              QString(focusWidget() ? focusWidget()->metaObject()->className() : "none"));
    for (int i = 0; i < 3; ++i)
      check(std::abs(cam->GetPosition()[i] - pos[i]) < .001, "exit camera");
    wait();
    check(verify(0) == count, "verify again");
    check(qobject_cast<QDoubleSpinBox *>(get("verifyAspect"))->value() == 1.01,
          "lost criteria");
    click(table->viewport(), table->visualItemRect(table->item(0, 0)).center());
    mark("创建高长宽比单元集，分页查看并启用按单元中心迁移");
    qobject_cast<QDoubleSpinBox *>(get("verifyAspect"))->setValue(1.8);
    button("verifyCreateSet");
    qobject_cast<QLineEdit *>(get("verifySetName"))->setText("PlateAspect");
    button("verifyHighlight");
    int originalSet =
        viewer_->property("verifyHighlighted").toStringList().size();
    check(originalSet > 200 && originalSet < count && table->rowCount() == 200,
          "paged quality rows " + QString::number(originalSet));
    auto page = qobject_cast<QSpinBox *>(get("verifyPage"));
    page->setValue(2);
    wait();
    auto tag = table->item(0, 0)->text().toInt();
    click(table->viewport(), table->visualItemRect(table->item(0, 0)).center());
    check(viewer_->property("verifyLocated").toInt() == tag, "page location");
    qobject_cast<QDoubleSpinBox *>(get("verifyAspect"))->setValue(1.01);
    button("verifyHighlight");
    page->setValue(2);
    click(table->viewport(), table->visualItemRect(table->item(0, 0)).center());
    button("verifyTransfer");
    mark("确认局部加密和平滑优化，保留原件，自动复查新网格");
    auto fileHash = [](QString path) {
      QFile f(path);
      if (!f.open(QIODevice::ReadOnly))
        return QByteArray();
      return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256);
    };
    auto old = fileHash(path);
    button("verifyRefine");
    wait(760);
    button("verifyRefine");
    wait(850);
    auto refined = viewer_->current_file();
    check(refined != path && !old.isEmpty() && fileHash(path) == old &&
              fileHash(refined) != old,
          "repair write");
    int changed = read(refined, 3, {4});
    check(changed > count &&
              get("verifySummary")->property("tested").toInt() == changed,
          "no recheck");
    check(qobject_cast<QDoubleSpinBox *>(get("verifyAspect"))->value() == 1.01,
          "threshold lost");
    mark("重划后回选 PlateAspect，核对迁移成员并复查质量");
    auto sets = qobject_cast<QComboBox *>(get("verifySets"));
    check(sets->currentText() == "PlateAspect", "lost verification set");
    sets->activated(0);
    wait(920);
    auto migrated = viewer_->property("verifyHighlighted").toStringList();
    check(!migrated.empty() && migrated.size() < changed, "empty migration");
    qInfo() << "R21 PASS migrated" << migrated.size() << "of" << changed
            << "original" << originalSet << "of" << count << "page tag" << tag;
    button("verifyDefaults");
    button("verifyHighlight");
    button("verifyDismiss");
    check(!viewer_->mapper_->GetScalarVisibility() &&
              std::abs(cam->GetPosition()[0] - pos[0]) < .001,
          "repair camera");
    for (int type : {1, 3}) {
      mark(type == 1 ? "选择六面体主导，沿孔轴扫掠，翻向后确认"
                     : "选择楔形扫掠，验证三角源面与棱柱单元");
      button("mcControls");
      combo("mcShape", type);
      check(qobject_cast<QComboBox *>(get("mcTechnique"))->currentIndex() == 1,
            "technique");
      if (type == 3) {
        mark("切到自底向上，从所选源面向目标面拉伸五层");
        combo("mcTechnique", 3);
        qobject_cast<QSpinBox *>(get("mcLayers"))->setValue(5);
        wait();
      }
      button("mcRedefine");
      button("mcFlip");
      button("mcAccept");
      button("mcOK");
      button("mcType");
      check(message().contains(type == 1 ? "HEX8" : "WEDGE6"), "layer family");
      button("mcOK");
      QString out = dir + (type == 1 ? "/hex.msh" : "/wedge.msh");
      generate(out);
      int cells = read(out, 3, type == 1 ? QSet<int>{5, 6} : QSet<int>{6});
      check(verify(0) == cells, "sweep audit");
      if (type == 1) {
        const auto shapes =
            qobject_cast<QLabel *>(get("verifySummary"))->text();
        check(shapes.contains("Hex") && shapes.contains("Wedge"),
              "mixed audit " + shapes);
      }
      if (type == 3) {
        ScopedGmshFileModel model(out);
        gmsh::vectorpair physical;
        gmsh::model::getPhysicalGroups(physical, 3);
        check(physical.size() == 1, "sweep volume group");
        std::string name;
        gmsh::model::getPhysicalName(3, physical.front().second, name);
        check(name == "Plate", "lost sweep group name");
        std::vector<size_t> ids;
        std::vector<double> xyz, uv;
        gmsh::model::mesh::getNodes(ids, xyz, uv);
        QSet<int> levels;
        for (size_t i = 2; i < xyz.size(); i += 3)
          levels << qRound(xyz[i] * 1000);
        check(levels == QSet<int>{0, 2000, 4000, 6000, 8000, 10000}, "layers");
      }
      button("verifyDismiss");
      if (type == 3) {
        mark("五层楔形切换二次阶次，回读 WEDGE18，再恢复线性");
        button("mcType");
        combo("mcOrder", 1);
        check(message().contains("WEDGE18"), "WEDGE18 label");
        button("mcOK");
        generate(dir + "/wedge18.msh");
        read(dir + "/wedge18.msh", 3, {13});
        button("mcType");
        combo("mcOrder", 0);
        button("mcOK");
      }
    }
    mark("切回自由四面体，选取上孔口圆边，按数量固定为十六段");
    button("mcControls");
    combo("mcShape", 2);
    button("mcOK");
    button("mcEdgeSeed");
    pick(22, 7, 10);
    done();
    combo("mcMethod", 1);
    qobject_cast<QSpinBox *>(get("mcCount"))->setValue(16);
    qobject_cast<QTabWidget *>(get("mcSeedTabs"))->setCurrentIndex(1);
    combo("mcConstraint", 2);
    wait(850);
    button("mcOK");
    const auto circle = dir + "/circle.msh";
    generate(circle);
    read(circle, 3, {4});
    {
      ScopedGmshFileModel model(circle);
      std::vector<size_t> ids;
      std::vector<double> xyz, uv, angles;
      gmsh::model::mesh::getNodes(ids, xyz, uv);
      for (size_t i = 0; i < xyz.size(); i += 3) {
        double x = xyz[i] - 22, y = xyz[i + 1] - 12;
        if (std::abs(x * x + y * y - 25) < 1e-5 &&
            std::abs(xyz[i + 2] - 10) < 1e-5)
          angles.push_back(std::atan2(y, x));
      }
      qInfo() << "R09 circular segments" << angles.size();
      check(angles.size() == 16, "circle edge divisions");
      std::sort(angles.begin(), angles.end());
      for (size_t i = 1; i < angles.size(); i++)
        check(std::abs(angles[i] - angles[i - 1] - std::acos(-1.) / 8) < 1e-5,
              "circle spacing");
    }
    mark("切换二次四面体，回读 TET10 并检查最小雅可比");
    button("mcType");
    combo("mcOrder", 1);
    check(message().contains("TET10"), "TET10 label");
    button("mcOK");
    generate(dir + "/tet10.msh");
    read(dir + "/tet10.msh", 3, {11});
    mark("验证中切换属性，回到网格，保存并重开工程");
    button("meshVerify");
    module_tabs_->setCurrentIndex(2);
    wait();
    clean();
    module_tabs_->setCurrentIndex(9);
    wait();
    clean();
    project_path_ = dir + "/Plate.gmp.yaml";
    check(save_project(project_path_) && load_project(project_path_), "reopen plate");
    module_tabs_->setCurrentIndex(9);
    wait();
    clean();
    check(viewer_->actor_ && viewer_->actor_->GetVisibility() &&
              !viewer_->mapper_->GetScalarVisibility(), "reopen shading");
    mcp();
  } else {
    mark("按物理组验证左段，确认仅检查 64 个六面体");
    check(verify(3) == 64, "physical scope");
    mark("验证正交性和翘曲角，调节阈值后恢复默认");
    for (QString name : {"Orthogonal", "Warpage"}) {
      auto on = get("enable" + name);
      click(on, {9, on->height() / 2});
      check(get("verify" + name)->isEnabled(), "metric");
    }
    qobject_cast<QDoubleSpinBox *>(get("verifyOrthogonal"))->setValue(.99);
    button("verifyHighlight");
    check(get("verifySummary")->property("highlighted").toInt() > 0,
          "orthogonality");
    button("verifyDefaults");
    button("verifyDismiss");
    mark("设置部分约束和双向偏置，检查固定种子下限冲突，切换自由约束");
    button("mcEdgeSeed");
    pick(15, 20, 10);
    done();
    combo("mcMethod", 1);
    qobject_cast<QSpinBox *>(get("mcCount"))->setValue(10);
    combo("mcBias", 2);
    qobject_cast<QDoubleSpinBox *>(get("mcRatio"))->setValue(3);
    auto tabs = qobject_cast<QTabWidget *>(get("mcSeedTabs"));
    tabs->setCurrentIndex(1);
    combo("mcConstraint", 1);
    check(!get("mcOK")->isEnabled() && message().contains("冲突"),
          "finer conflict");
    combo("mcConstraint", 0);
    check(get("mcOK")->isEnabled(), "free");
    button("mcCancel");
    mark("按顶点选取相连边，检查加密方向，取消不改动种子");
    button("mcEdgeSeed");
    combo("mcFilter", 3);
    pick(0, 0, 10);
    done();
    combo("mcMethod", 0);
    check(message().contains("3 条边"), "vertex " + message());
    button("mcCancel");
    mark("双向偏置，两端加密，核对对称性和最大最小间距比");
    button("mcEdgeSeed");
    pick(15, 20, 10);
    done();
    combo("mcMethod", 1);
    qobject_cast<QSpinBox *>(get("mcCount"))->setValue(8);
    combo("mcBias", 2);
    qobject_cast<QDoubleSpinBox *>(get("mcRatio"))->setValue(3);
    button("mcOK");
    generate(dir + "/double.msh");
    {
      ScopedGmshFileModel dual(dir + "/double.msh");
      std::vector<size_t> ids;
      std::vector<double> xyz, uv;
      gmsh::model::mesh::getNodes(ids, xyz, uv);
      QList<double> x;
      for (size_t i = 0; i < xyz.size(); i += 3)
        if (xyz[i] < 30.001 && std::abs(xyz[i + 1] - 20) < 1e-6 &&
            std::abs(xyz[i + 2] - 10) < 1e-6)
          x << xyz[i];
      std::sort(x.begin(), x.end());
      qInfo() << "R09 symmetric" << x;
      check(x.size() == 9 &&
                std::abs((x[4] - x[3]) / (x[1] - x[0]) - 3) < .01 &&
                std::abs(x[1] + x[7] - 30) < .001,
            "bias ratio");
    }
    mark("二次单元，核对 HEX27 与 20 节点单元差异，回读两段网格");
    button("mcType");
    both();
    combo("mcOrder", 1);
    check(message().contains("C3D20"), "formulation limit");
    button("mcOK");
    generate(dir + "/quadratic.msh");
    check(read(dir + "/quadratic.msh", 3, {12}) == 112, "quadratic");
    mark("二维面先划分四边形，再切换自由三角形，回读两种单元");
    QFile sheet(dir + "/sheet.geo");
    check(sheet.open(QIODevice::WriteOnly), "sheet fixture");
    sheet.write("SetFactory(\"OpenCASCADE\");\nRectangle(1)={0,0,0,30,20};"
                "\nPhysical Surface(\"Sheet\")={1};\n");
    sheet.close();
    check(gmsh_panel_->import_geometry(sheet.fileName(), false),
          "sheet import");
    wait();
    button("mcPartSeed");
    qobject_cast<QDoubleSpinBox *>(get("mcSize"))->setValue(5);
    button("mcOK");
    generate(dir + "/quad.msh");
    check(read(dir + "/quad.msh", 2, {3}) == 24, "quad count");
    mark("标定 24 个正方形，长宽比为 1，最小和最大角均为 90°");
    check(verify(0) == 24, "square quality");
    auto metric = get("verifySummary");
    for (auto key : {"worstAspect", "smallQuad", "largeQuad"}) {
      auto val = metric->property(key).toDouble();
      check(std::abs(val - (QString(key) == "worstAspect" ? 1. : 90.)) < .0001,
            "calibration " + QString(key) + " " + QString::number(val));
      qInfo() << "R21 PASS calibration" << key << val;
    }
    button("verifyDismiss");
    mark("底边按数量播种，指定 37% 节点，先收紧过渡上限检查冲突");
    button("mcEdgeSeed");
    pick(15, 0, 0);
    done();
    combo("mcMethod", 1);
    qobject_cast<QSpinBox *>(get("mcCount"))->setValue(6);
    button("mcPin");
    qobject_cast<QDoubleSpinBox *>(get("mcFraction"))->setValue(37);
    auto growth = qobject_cast<QDoubleSpinBox *>(get("mcGrowth"));
    growth->setValue(1.001);
    wait(720);
    check(!get("mcOK")->isEnabled() && message().contains("过渡"),
          "growth limit " + message());
    mark("放宽相邻尺寸比为 1.25，复核黄色定位点与实际网格坐标");
    growth->setValue(1.25);
    wait(950);
    check(get("mcOK")->isEnabled() && message().contains("节点"),
          "pin " + message());
    button("mcOK");
    generate(dir + "/pin.msh");
    check(read(dir + "/pin.msh", 2, {3}) == 24, "pin count");
    {
      ScopedGmshFileModel result(dir + "/pin.msh");
      std::vector<size_t> ids;
      std::vector<double> xyz, uv;
      gmsh::model::mesh::getNodes(ids, xyz, uv);
      std::vector<double> xs;
      for (size_t i = 0; i < xyz.size(); i += 3)
        if (std::abs(xyz[i + 1]) < 1.e-6)
          xs.push_back(xyz[i]);
      std::sort(xs.begin(), xs.end());
      check(xs.size() == 7 && (std::abs(xs[2] - 11.1) < .0001 ||
                               std::abs(xs[4] - 18.9) < .0001),
            "pin position");
      for (size_t i = 2; i < xs.size(); ++i) {
        auto q = (xs[i] - xs[i - 1]) / (xs[i - 1] - xs[i - 2]);
        check(q >= .79999 && q <= 1.25001, "seed transition");
      }
      qInfo() << "R21 PASS pin positions" << xs;
    }
    button("mcEdgeSeed");
    pick(15, 0, 0);
    done();
    check(qobject_cast<QCheckBox *>(get("mcPin"))->isChecked() &&
              qobject_cast<QDoubleSpinBox *>(get("mcGrowth"))->value() ==
                  1.25 &&
              qobject_cast<QDoubleSpinBox *>(get("mcFraction"))->value() == 37,
          "pin recovery");
    mark("同边追加 37% 重复点，拒绝后改为 70%，核对两个指定节点");
    auto extra = qobject_cast<QLineEdit *>(get("mcMorePins"));
    extra->setText("37");
    check(!get("mcOK")->isEnabled(), "duplicate anchor");
    qobject_cast<QDoubleSpinBox *>(get("mcGrowth"))->setValue(1.5);
    extra->setText("70");
    wait(860);
    check(get("mcOK")->isEnabled(), "two anchors " + message());
    button("mcOK");
    generate(dir + "/two.msh");
    {
      ScopedGmshFileModel mesh(dir + "/two.msh");
      std::vector<size_t> ids;
      std::vector<double> xyz, uv;
      gmsh::model::mesh::getNodes(ids, xyz, uv);
      std::vector<double> xs;
      for (size_t i = 0; i < xyz.size(); i += 3)
        if (std::abs(xyz[i + 1]) < 1e-6)
          xs.push_back(xyz[i]);
      std::sort(xs.begin(), xs.end());
      check(
          xs.size() == 7 &&
              ((std::abs(xs[2] - 11.1) < 1e-5 && std::abs(xs[4] - 21) < 1e-5) ||
               (std::abs(xs[2] - 9) < 1e-5 && std::abs(xs[4] - 18.9) < 1e-5)),
          "two anchors position");
      qInfo() << "E04 PASS two anchors" << xs;
    }
    button("mcEdgeSeed");
    pick(15, 0, 0);
    done();
    check(qobject_cast<QLineEdit *>(get("mcMorePins"))->text() == "70",
          "recover additional pins");
    button("mcCancel");
    mark("切换二次四边形，核对 QUAD9 节点类型和分段");
    button("mcType");
    combo("mcOrder", 1);
    button("mcOK");
    generate(dir + "/quad9.msh");
    read(dir + "/quad9.msh", 2, {10});
    button("mcType");
    combo("mcOrder", 0);
    button("mcOK");
    button("mcControls");
    combo("mcShape", 5);
    button("mcOK");
    generate(dir + "/tri.msh");
    read(dir + "/tri.msh", 2, {2});
    mark("自由三角形切换二次阶次，回读 TRI6");
    button("mcType");
    combo("mcOrder", 1);
    button("mcOK");
    generate(dir + "/tri6.msh");
    read(dir + "/tri6.msh", 2, {9});
    mark("导入四分之一圆盘，选择半径 20 mm 的圆弧，按弧长指定 30% 和 70%");
    QFile sector(dir + "/sector.geo");
    check(sector.open(QIODevice::WriteOnly), "sector");
    sector.write("SetFactory(\"OpenCASCADE\");\nPoint(1)={0,0,0};Point(2)={20,"
                 "0,0};Point(3)={0,20,0};Line(1)={1,2};Circle(2)={2,1,3};Line("
                 "3)={3,1};Curve Loop(1)={1,2,3};Plane Surface(1)={1};Physical "
                 "Surface(\"Arc\")={1};\n");
    sector.close();
    check(gmsh_panel_->import_geometry(sector.fileName(), false),
          "sector import");
    wait();
    button("mcPartSeed");
    qobject_cast<QDoubleSpinBox *>(get("mcSize"))->setValue(3);
    button("mcOK");
    button("mcEdgeSeed");
    pick(14.142136, 14.142136, 0);
    done();
    combo("mcMethod", 1);
    qobject_cast<QSpinBox *>(get("mcCount"))->setValue(8);
    button("mcPin");
    qobject_cast<QDoubleSpinBox *>(get("mcFraction"))->setValue(30);
    qobject_cast<QDoubleSpinBox *>(get("mcGrowth"))->setValue(2);
    qobject_cast<QLineEdit *>(get("mcMorePins"))->setText("70");
    wait(900);
    check(get("mcOK")->isEnabled(), "arc pins " + message());
    button("mcOK");
    mark("生成圆盘网格，读回边界节点的半径和极角 27°、63°");
    generate(dir + "/sector.msh");
    {
      ScopedGmshFileModel mesh(dir + "/sector.msh");
      std::vector<size_t> ids;
      std::vector<double> xyz, uv;
      gmsh::model::mesh::getNodes(ids, xyz, uv);
      for (double deg : {27., 63.}) {
        bool found = false;
        for (size_t i = 0; i < xyz.size(); i += 3)
          found |=
              std::abs(std::hypot(xyz[i], xyz[i + 1]) - 20) < 1e-6 &&
              std::abs(std::atan2(xyz[i + 1], xyz[i]) * 180 / std::acos(-1.) -
                       deg) < 1e-6;
        check(found, "arc coordinate");
      }
      qInfo("E04 PASS R20 arc 27 and 63 degrees");
    }
    mark("选择椭圆弧，长短半轴 20 和 2 mm，在高曲率端附近追加定位点");
    auto path =
        QFileInfo(__FILE__).absolutePath() + "/fixtures/cae/e04-ellipse.geo";
    check(gmsh_panel_->import_geometry(path, false), "ellipse import");
    wait();
    button("mcPartSeed");
    qobject_cast<QDoubleSpinBox *>(get("mcSize"))->setValue(.75);
    button("mcOK");
    button("mcEdgeSeed");
    pick(14.142136, 1.414214, 0);
    done();
    combo("mcMethod", 1);
    qobject_cast<QSpinBox *>(get("mcCount"))->setValue(20);
    button("mcPin");
    qobject_cast<QDoubleSpinBox *>(get("mcFraction"))->setValue(3);
    qobject_cast<QDoubleSpinBox *>(get("mcGrowth"))->setValue(3);
    qobject_cast<QLineEdit *>(get("mcMorePins"))->setText("30,43,70");
    wait(900);
    check(get("mcOK")->isEnabled(), "ellipse pins " + message());
    button("mcOK");
    mark("回读 3%、30%、43%、70% 四个弧长位置，与独立积分结果逐点对比");
    generate(dir + "/ellipse.msh");
    {
      ScopedGmshFileModel mesh(dir + "/ellipse.msh");
      std::vector<size_t> ids;
      std::vector<double> xyz, uv;
      gmsh::model::mesh::getNodes(ids, xyz, uv);
      // Independently integrate sqrt(400 sin²(t) + 4 cos²(t)) and solve
      // s(t)/s(pi/2) = 0.03, 0.30, 0.43, 0.70 with Brent's method.
      const double exact[][2] = {{19.582780456517213, .40638294245511214},
                                 {14.206183560248087, 1.407779629958244},
                                 {11.574151177653079, 1.6310702759747413},
                                 {6.094961678804892, 1.9048659851388492}};
      double maximum = 0;
      for (auto &xy : exact) {
        double error = 1e6;
        for (size_t i = 0; i < xyz.size(); i += 3)
          error = std::min(error, std::hypot(xy[0] - xyz[i], xy[1] - xyz[i + 1],
                                             xyz[i + 2]));
        maximum = std::max(maximum, error);
      }
      check(maximum < 1e-9, "ellipse error " + QString::number(maximum));
      qInfo() << "E04B PASS ellipse anchor max distance (mm)" << maximum;
    }
    mark("导入带折点的单条 B 样条，选择下方折边，按数量播种 10 段");
    const auto kink =
        QFileInfo(__FILE__).absolutePath() + "/fixtures/cae/e04-kink.brep";
    check(gmsh_panel_->import_geometry(kink, false), "kink import");
    wait();
    button("mcPartSeed");
    qobject_cast<QDoubleSpinBox *>(get("mcSize"))->setValue(2.5);
    button("mcOK");
    button("mcEdgeSeed");
    pick(5, 0, 0);
    done();
    combo("mcMethod", 1);
    qobject_cast<QSpinBox *>(get("mcCount"))->setValue(10);
    mark("指定弧长 40% 和 70%，第一个定位点在折角，第二个在斜段");
    button("mcPin");
    qobject_cast<QDoubleSpinBox *>(get("mcFraction"))->setValue(40);
    qobject_cast<QDoubleSpinBox *>(get("mcGrowth"))->setValue(2);
    qobject_cast<QLineEdit *>(get("mcMorePins"))->setText("70");
    wait(900);
    check(get("mcOK")->isEnabled(), "kink pins " + message());
    button("mcOK");
    mark("生成网格，回读折边内部 9 个节点，折角应在 (10, 0) mm");
    generate(dir + "/kink.msh");
    {
      ScopedGmshFileModel mesh(dir + "/kink.msh");
      std::vector<size_t> ids;
      std::vector<double> xyz, uv;
      gmsh::model::mesh::getNodes(ids, xyz, uv);
      // Two straight spans of length 10 and 15. The double knot is at
      // parameter 0.37 but corresponds to 40% of the total arc length.
      double maximum = 0;
      for (int j = 1; j < 10; ++j) {
        double x = j <= 4 ? 2.5 * j : 10 + 2 * (j - 4);
        double y = j <= 4 ? 0 : 1.5 * (j - 4);
        double error = 1e6;
        for (size_t i = 0; i < xyz.size(); i += 3)
          error = std::min(error,
                           std::hypot(x - xyz[i], y - xyz[i + 1], xyz[i + 2]));
        maximum = std::max(maximum, error);
      }
      check(maximum < 1e-9, "kink error " + QString::number(maximum));
      qInfo() << "E04C PASS single C0 B-spline 9 nodes, max distance (mm)"
              << maximum;
    }
    mark("导入双折点边，设置全局尺寸 1 mm，选择下方整条样条，中键完成");
    const auto narrow = QFileInfo(__FILE__).absolutePath() +
                        "/fixtures/cae/e04-short-span.brep";
    check(gmsh_panel_->import_geometry(narrow, false), "short span import");
    wait();
    button("mcPartSeed");
    qobject_cast<QDoubleSpinBox *>(get("mcSize"))->setValue(1);
    button("mcOK");
    button("mcEdgeSeed");
    pick(5, 0, 0);
    done();
    mark("按数量 25 段，在弧长 36% 和 56% 指定两处折角，检查预览");
    combo("mcMethod", 1);
    qobject_cast<QSpinBox *>(get("mcCount"))->setValue(25);
    button("mcPin");
    qobject_cast<QDoubleSpinBox *>(get("mcFraction"))->setValue(36);
    qobject_cast<QDoubleSpinBox *>(get("mcGrowth"))->setValue(2);
    qobject_cast<QLineEdit *>(get("mcMorePins"))->setText("56");
    wait(1050);
    check(get("mcOK")->isEnabled(), "short span pins " + message());
    auto markerDistance = [&](double x, double y) {
      double closest = 1e6;
      auto renderers = viewer_->render_window_->GetRenderers();
      renderers->InitTraversal();
      while (auto r = renderers->GetNextItem()) {
        if (!r->GetDraw())
          continue;
        auto actors = r->GetActors();
        actors->InitTraversal();
        while (auto actor = actors->GetNextActor()) {
          if (!actor->GetVisibility() ||
              actor->GetProperty()->GetPointSize() != 13)
            continue;
          auto markers = actor->GetMapper()->GetInput();
          for (vtkIdType i = 0; i < markers->GetNumberOfPoints(); ++i) {
            double p[3];
            markers->GetPoint(i, p);
            closest = std::min(closest, std::hypot(p[0] - x, p[1] - y, p[2]));
          }
        }
      }
      return closest;
    };
    {
      double first = markerDistance(9, 0), second = markerDistance(12, 4);
      check(std::max(first, second) < 1e-4,
            QString("preview corner errors %1 %2").arg(first).arg(second));
      qInfo() << "E04D PASS preview corner distances (mm)" << first << second;
    }
    button("mcOK");
    mark("回读 24 个内部节点，核对 5 mm 斜段的两个折点和中间 4 个节点");
    generate(dir + "/short-span.msh");
    auto lowerNodes = [&](const QString &path, double width) {
      ScopedGmshFileModel mesh(path);
      std::vector<size_t> ids;
      std::vector<double> xyz, uv;
      // MSH 2.2 exports the surface physical group only. Recover the
      // exterior from edges used once instead of assuming CAD curve IDs.
      std::vector<int> types;
      gmsh::model::mesh::getElementTypes(types, 2);
      QMap<QPair<size_t, size_t>, int> uses;
      for (int type : types) {
        gmsh::model::mesh::getElementEdgeNodes(type, ids, -1, true);
        for (size_t k = 0; k < ids.size(); k += 2) {
          auto a = ids.at(k), b = ids.at(k + 1);
          ++uses[qMakePair(std::min(a, b), std::max(a, b))];
        }
      }
      QSet<size_t> boundary;
      for (auto it = uses.cbegin(); it != uses.cend(); ++it)
        if (it.value() == 1)
          boundary << it.key().first << it.key().second;
      for (auto node : boundary) {
        int dim, tag;
        std::vector<double> pt;
        gmsh::model::mesh::getNode(node, pt, uv, dim, tag);
        if (pt[0] > 1.e-7 && pt[0] < width - 1.e-7 && pt[1] < 19 - 1.e-7)
          xyz.insert(xyz.end(), pt.begin(), pt.end());
      }
      return xyz;
    };
    {
      auto xyz = lowerNodes(dir + "/short-span.msh", 23);
      check(xyz.size() == 72,
            "short span size " + QString::number(xyz.size() / 3));
      // Lengths 9, 5 and 11 mm. The middle span occupies just 0.001
      // of the parameter interval and misses all initial speed samples.
      double maximum = 0;
      for (int j = 1; j < 25; ++j) {
        double x = j <= 9 ? j : j <= 14 ? 9 + .6 * (j - 9) : j - 2;
        double y = j <= 9 ? 0 : j <= 14 ? .8 * (j - 9) : 4;
        double error = 1e6;
        for (size_t i = 0; i < xyz.size(); i += 3)
          error = std::min(error,
                           std::hypot(x - xyz[i], y - xyz[i + 1], xyz[i + 2]));
        maximum = std::max(maximum, error);
      }
      check(maximum < 1e-9, "short span error " + QString::number(maximum));
      qInfo() << "E04D PASS double knot span 24 nodes, max distance (mm)"
              << maximum;
      wait(1250);
    }
    mark("导入回折样条，按 1 mm 全局播种。点取底边，中键完成");
    const auto fold =
        QFileInfo(__FILE__).absolutePath() + "/fixtures/cae/e04-fold.brep";
    check(gmsh_panel_->import_geometry(fold, false), "fold import");
    wait();
    button("mcPartSeed");
    qobject_cast<QDoubleSpinBox *>(get("mcSize"))->setValue(1);
    button("mcOK");
    button("mcEdgeSeed");
    pick(5, 0, 0);
    done();
    mark("底边分 125 段，指定四个折角，检查相距 0.2 mm 的两侧预览");
    combo("mcMethod", 1);
    qobject_cast<QSpinBox *>(get("mcCount"))->setValue(125);
    button("mcPin");
    qobject_cast<QDoubleSpinBox *>(get("mcFraction"))->setValue(38.4);
    qobject_cast<QDoubleSpinBox *>(get("mcGrowth"))->setValue(2);
    qobject_cast<QLineEdit *>(get("mcMorePins"))->setText("54.4,55.2,71.2");
    wait(1500);
    check(get("mcOK")->isEnabled(), "fold pins " + message());
    double markerError = 0;
    for (auto x : {9.6, 9.8})
      for (auto y : {0., -4.})
        markerError = std::max(markerError, markerDistance(x, y));
    check(markerError < 1.e-4, "fold preview " + QString::number(markerError));
    qInfo() << "E04E PASS four corner markers, maximum distance (mm)"
            << markerError;
    button("mcOK");
    mark("网格控制 → 自由三角形，生成并回读网格，核对 124 个内部节点");
    // A transfinite quadrilateral map folds over this nonconvex face.
    button("mcControls");
    combo("mcShape", 5);
    check(qobject_cast<QComboBox *>(get("mcTechnique"))->currentIndex() == 2,
          "free technique for narrow return");
    wait(800);
    button("mcOK");
    generate(dir + "/fold.msh");
    {
      auto xyz = lowerNodes(dir + "/fold.msh", 17);
      check(xyz.size() == 372, "fold nodes " + QString::number(xyz.size() / 3));
      double maximum = 0;
      for (int j = 1; j < 125; ++j) {
        double d = j / 5.;
        double x = j <= 48 ? d : j <= 68 ? 9.6 : j <= 89 ? 9.8 : d - 8;
        double y = j <= 48 ? 0 : j <= 68 ? 9.6 - d : j <= 89 ? d - 17.8 : 0;
        double error = 1e6;
        for (size_t k = 0; k < xyz.size(); k += 3)
          error = std::min(error,
                           std::hypot(x - xyz[k], y - xyz[k + 1], xyz[k + 2]));
        maximum = std::max(maximum, error);
      }
      check(maximum < 1e-9, "fold distance " + QString::number(maximum));
      qInfo() << "E04E PASS narrow return 124 internal nodes, max distance (mm)"
              << maximum;
      wait(1400);
    }
    mark("导入四分区方孔弯管，非平面路径，外宽从 20 变为 30 mm");
    const auto duct =
        QFileInfo(__FILE__).absolutePath() + "/fixtures/cae/r21_bent_duct.geo";
    check(gmsh_panel_->import_geometry(duct, false), "duct geometry");
    wait();
    button("mcPartSeed");
    qobject_cast<QDoubleSpinBox *>(get("mcSize"))->setValue(1.2);
    button("mcOK");
    button("mcControls");
    button("mcAll");
    done();
    combo("mcTechnique", 1);
    button("mcRedefine");
    mark("指定入口和出口，沿共用曲边向其余分区传递扫掠方向");
    button("mcFaces");
    pick(0, -7.42857, 0);
    pick(12, -7.14286, 36);
    wait(800);
    button("mcAccept");
    mark("第二区反向指定两面，检查汇合处的共享边冲突");
    button("mcFaces");
    pick(23.142857, 4, 36);
    pick(7.42857, 0, 0);
    button("mcPropagate");
    check(statusBar()->currentMessage().contains("方向冲突"),
          "opposing sources");
    wait(900);
    mark("反向修正，沿共享边传递，复核四个分区的源面与目标面");
    button("mcFlip");
    button("mcPropagate");
    check(message().count("→") == 4 && message().contains("面 21 → 41") &&
              message().contains("面 22 → 42"),
          "propagation " + message());
    wait(800);
    button("mcOK");
    mark("生成变截面六面体，回读四个接合面的共用节点与雅可比");
    auto bent = dir + "/duct.msh";
    generate(bent);
    int cells = read(bent, 3, {5});
    {
      ScopedGmshFileModel model(bent);
      gmsh::vectorpair blocks;
      gmsh::model::getEntities(blocks, 3);
      check(blocks.size() == 4, "four regions");
      QList<QSet<size_t>> nodes;
      for (auto [dim, id] : blocks) {
        std::vector<int> types;
        std::vector<std::vector<size_t>> tags, conn;
        gmsh::model::mesh::getElements(types, tags, conn, dim, id);
        check(types.size() == 1 && types.front() == 5, "block type");
        nodes.append(QSet<size_t>(conn.front().begin(), conn.front().end()));
      }
      int joins = 0;
      for (int i = 0; i < 4; i++)
        for (int j = 0; j < i; j++) {
          auto shared = (nodes[i] & nodes[j]).size();
          if (shared > 0) {
            ++joins;
            check(shared == 432, "partial joint");
          }
          qInfo() << "R21 joint" << i << j << shared;
        }
      check(joins == 4, "four shared interfaces");
    }
    mark("验证整件弯管，检查长宽比与分页定位，退出保持视角");
    check(verify(0) == cells && cells > 10000, "duct quality");
    qobject_cast<QDoubleSpinBox *>(get("verifyAspect"))->setValue(1.01);
    button("verifyHighlight");
    auto pages = qobject_cast<QSpinBox *>(get("verifyPage"));
    pages->setValue(pages->maximum());
    wait(820);
    auto results = qobject_cast<QTableWidget *>(get("verifyResults"));
    check(pages->maximum() > 50 && results->rowCount() > 0 &&
              results->rowCount() <= 200,
          "last page");
    click(results->viewport(),
          results->visualItemRect(results->item(0, 0)).center());
    check(viewer_->property("verifyLocated").toInt() ==
              results->item(0, 0)->text().toInt(),
          "last page location");
    qInfo() << "R21 PASS duct HEX8" << cells << "pages" << pages->maximum();
    button("verifyDefaults");
    button("verifyDismiss");
    mark("工字梁三物理域，翼缘沿腹板两侧分成映射块，统一播种");
    QFile beam(dir + "/beam.geo");
    check(beam.open(QIODevice::WriteOnly), "beam fixture");
    beam.write(R"(SetFactory("OpenCASCADE");
Box(1)={0,0,0,12,4,24}; Box(2)={12,0,0,4,4,24}; Box(3)={16,0,0,12,4,24};
Box(4)={12,4,0,4,20,24};
Box(5)={0,24,0,12,4,24}; Box(6)={12,24,0,4,4,24}; Box(7)={16,24,0,12,4,24};
Coherence;
Physical Volume("Bottom")={1,2,3};
Physical Volume("Web")={4};
Physical Volume("Top")={5,6,7};
)");
    beam.close();
    check(gmsh_panel_->import_geometry(beam.fileName(), false), "beam");
    wait();
    button("mcPartSeed");
    qobject_cast<QDoubleSpinBox *>(get("mcSize"))->setValue(2);
    button("mcOK");
    mark("生成结构化六面体，回读腹板与两侧翼缘的共享节点");
    auto file = dir + "/beam.msh";
    generate(file);
    check(read(file, 3, {5}) == 912, "I-beam element count");
    {
      ScopedGmshFileModel beamModel(file);
      QMap<QString, QSet<size_t>> sets;
      gmsh::vectorpair groups;
      gmsh::model::getPhysicalGroups(groups, 3);
      for (auto group : groups) {
        std::string name;
        gmsh::model::getPhysicalName(3, group.second, name);
        std::vector<size_t> ids;
        std::vector<double> coords;
        gmsh::model::mesh::getNodesForPhysicalGroup(3, group.second, ids,
                                                    coords);
        sets[QString::fromStdString(name)] =
            QSet<size_t>(ids.begin(), ids.end());
      }
      for (QString title : {"Bottom", "Top"}) {
        auto shared = sets["Web"] & sets[title];
        qInfo() << "R09 shared" << title << shared.size();
        check(shared.size() == 39, "beam shared nodes");
      }
    }
    mark("同一立方体的两个独立实例，分别使用 2 和 4 mm 尺寸");
    auto cube = dir + "/cube.brep";
    gmsh::model::add("Cube");
    gmsh::model::occ::addBox(0, 0, 0, 12, 12, 12);
    gmsh::model::occ::synchronize();
    gmsh::write(cube.toStdString());
    check(add_child_item(find_root_item("Parts"), "Cube", "Parts",
                         {{"type", "Part"}, {"brep", cube}}),
          "part fixture");
    for (int n = 0; n < 2; n++) {
      auto settings = default_params_for_kind("Assembly");
      settings["part"] = "Cube";
      settings["mesh_size"] = n ? 4 : 2;
      settings["independent"] = true;
      settings["translate_x"] = 20 * n;
      settings["order"] = n + 1;
      check(add_child_item(find_root_item("Assembly"), n ? "Coarse" : "Fine",
                           "Assembly", settings),
            "instance fixture");
    }
    refresh_module_pages();
    module_tabs_->setCurrentIndex(5);
    wait(810);
    button("instanceBuild");
    wait(610);
    module_tabs_->setCurrentIndex(9);
    wait(750);
    button("mcPartSeed");
    qobject_cast<QDoubleSpinBox *>(get("mcSize"))->setValue(3);
    button("mcOK");
    mark("生成装配网格，分别核对细网格 216 个和粗网格 27 个 HEX8");
    auto assembly = dir + "/assembly.msh";
    generate(assembly);
    check(read(assembly, 3, {5}) == 243, "independent mesh size");
    {
      ScopedGmshFileModel model(assembly);
      gmsh::vectorpair volumes;
      gmsh::model::getPhysicalGroups(volumes, 3);
      check(volumes.size() == 2, "assembly groups");
      for (auto group : volumes) {
        std::string name;
        gmsh::model::getPhysicalName(3, group.second, name);
        std::vector<size_t> ids;
        std::vector<double> coords;
        gmsh::model::mesh::getNodesForPhysicalGroup(3, group.second, ids,
                                                    coords);
        check((name == "Fine" && ids.size() == 343) ||
                  (name == "Coarse" && ids.size() == 64),
              "assembly node count");
      }
    }
    mark("保存并重新打开工程，复核装配种子与实例尺寸");
    auto project = dir + "/mesh.gmp.yaml";
    check(save_project(project) && load_project(project), "reopen");
    wait(900);
    module_tabs_->setCurrentIndex(9);
    wait(650);
    button("mcPartSeed");
    check(qobject_cast<QDoubleSpinBox *>(get("mcSize"))->value() == 3,
          "global mesh setting not restored");
    button("mcCancel");
    generate(dir + "/reopen.msh");
    check(read(dir + "/reopen.msh", 3, {5}) == 243, "reopen instance size");
    mcp();
    mark("隔离会话自测只读保护、授权预检、幂等和撤权后网格回读");
    auto state = native_model_rpc("cae_session_get", {});
    QJsonObject scope{{"session_id", state["session_id"]},
                      {"project_uuid", state["project_uuid"]}};
    auto before =
        native_model_rpc("cae_model_read", scope)["objects"].toArray();
    auto revision = state["model_revision"].toInteger();
    auto apply = [&](QString id, qint64 rev, QJsonObject edit,
                     bool dry = false) {
      auto args = scope;
      args["request_id"] = id;
      args["expected_revision"] = rev;
      args["operations"] = QJsonArray{edit};
      args["dry_run"] = dry;
      return native_model_rpc("cae_model_apply", args);
    };
    QJsonObject create{
        {"op", "create"},
        {"kind", "Materials"},
        {"name", "Tour_Check"},
        {"alias", "test"},
        {"set", QJsonObject{{"type", "ComputeIsotropicElasticityTensor"},
                            {"youngs_modulus", "30000000000"},
                            {"poissons_ratio", "0.2"}}}};
    check(apply("off", revision, create)["code"] == "READ_ONLY",
          "MCP permission");
    allow_model_writes_->trigger();
    auto revoke = qScopeGuard([&] { allow_model_writes_->setChecked(false); });
    check(apply("dry", revision, create, true)["ok"].toBool() &&
              !child_count("Materials"),
          "dry");
    auto response = apply("once", revision, create);
    auto mid = response["aliases"].toObject()["test"].toString();
    check(!mid.isEmpty() &&
              apply("once", revision, create)["replayed"].toBool() &&
              child_count("Materials") == 1 &&
              apply("late", revision, create)["code"] == "REVISION_CONFLICT",
          "MCP replay");
    wait(850);
    check(apply("remove", revision + 1,
                {{"op", "delete"}, {"object_id", mid}})["ok"]
              .toBool(),
          "MCP delete");
    allow_model_writes_->setChecked(false);
    check(native_model_rpc("cae_model_read", scope)["objects"].toArray() ==
                  before &&
              !before.empty(),
          "MCP reread");
    qInfo("MCP PASS dry_run replay stale_revision remove reread");
    wait(920);
  }
  qInfo("mesh_ui_r09_%s PASS", qPrintable(stage));
}
} // namespace gmp
#endif
