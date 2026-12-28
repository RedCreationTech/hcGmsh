#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "../src/CaeHistory.h"
#include "../src/CaeXYWorkspace.h"
#include "../src/PressureArea.h"
#include "../src/MixedOrderMesh.h"
#include "UiTourRecording.h"
#include "gmp/FloatingPropertyForm.h"
#include "gmp/GmshPanel.h"
#include "gmp/InputWorkflow.h"
#include "gmp/MainWindow.h"
#include "gmp/McpBridgeServer.h"
#include "gmp/McpServer.h"
#include "gmp/MoosePanel.h"
#include "gmp/MooseSnapshot.h"
#include "gmp/PropertyEditor.h"
#include "gmp/SketchDocument.h"
#include "gmp/SpecimenMeshBuilder.h"
#include "gmp/ThermalPrism.h"
#include "gmp/VtkViewer.h"
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QListWidget>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QScrollArea>
#include <QScrollBar>
#include <QVTKOpenGLNativeWidget.h>
#include <TopoDS_Compound.hxx>
#include <cmath>
#include <vtkActor.h>
#include <vtkActor2D.h>
#include <vtkActorCollection.h>
#include <vtkAxesActor.h>
#include <vtkBillboardTextActor3D.h>
#include <vtkCamera.h>
#include <vtkCell.h>
#include <vtkCellData.h>
#include <vtkCompositeDataGeometryFilter.h>
#include <vtkDataSetMapper.h>
#include <vtkDoubleArray.h>
#include <vtkExodusIIReader.h>
#include <vtkExodusIIWriter.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkGlyph3DMapper.h>
#include <vtkImageData.h>
#include <vtkImageMapper.h>
#include <vtkLookupTable.h>
#include <vtkMath.h>
#include <vtkMatrix4x4.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkPropCollection.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkRendererCollection.h>
#include <vtkScalarBarActor.h>
#include <vtkStringArray.h>
#include <vtkUnstructuredGrid.h>
#include <vtkWeakPointer.h>

#include <QScopeGuard>
#include <stdexcept>
namespace gmp {
void MainWindow::run_cae_contract(const QString &dir, int scenario) {
  action_new_->trigger();
  QString stage = QStringList{"steps",
                              "jobs",
                              "pattern",
                              "profiles",
                              "models",
                              "exchange",
                              "analysis",
                              "contact",
                              "dispatch",
                              "post",
                              "display",
                              "recovery",
                              "transfer",
                              "schedule",
                              "modelimport",
                              "forcehistory",
                              "displacementhistory",
                              "repeatsection",
                              "ramphistory",
                              "forceamplitude",
                              "forceramp",
                              "momentamplitude",
                              "multipleamplitudes",
                              "viewportnodes",
                              "selectionshapes",
                              "selectiondepth",
                              "tet10nodes",
                              "hex20nodes",
                              "equalinterval",
                              "smoothstep",
                              "analytic",
                              "plastic",
                              "cyclic",
                              "johnson",
                              "rate",
                              "keywords",
                              "buffers",
                              "fields",
                              "xy",
                              "dual",
                              "axes",
                              "chart",
                              "curves",
                              "pressure",
                              "cascade",
                              "multi",
                              "linked",
                              "animation",
                              "active",
                              "scale",
                              "tracker",
                              "combine",
                              "process",
                              "filter",
                              "numeric",
                              "harmonic",
                              "domains",
                              "odb",
                              "symbols",
                              "arrows",
                              "shapes",
                              "tensors",
                              "phasors",
                              "bases",
                              "vectors",
                              "motion",
                              "axes_manager",
                              "close_odb",
                              "curved",
                              "angular",
                              "rigid",
                              "pick_axes",
                              "nodal",
                              "deck",
                              "symbol_limits",
                              "groups",
                              "elements",
                              "nodes",
                              "values",
                              "boolean",
                              "picking",
                              "linked_groups",
                              "common_outputs",
                              "time_units",
                              "invariants",
                              "complex_groups",
                              "harmonic_groups",
                              "projected_groups",
                              "moving_groups",
                              "cell_vectors",
                              "material_axes",
                              "section_points",
                              "envelope",
                              "plies",
                              "element_probe",
                              "node_probe",
                              "shell_probe",
                              "recovery",
                              "feature_edges",
                              "curved_fan",
                              "partial_rims",
                              "mixed_rims",
                              "perspective",
                              "clipping",
                              "checkpoint",
                              "mpi_checkpoint",
                              "torn_checkpoint",
                              "mesh_checkpoint",
                              "load_balance",
                              "curved_pressure",
                              "mixed_balance",
                              "tied_balance",
                              "gap_balance",
                              "partial_balance",
                              "tie_sets"}[scenario],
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
    if (scenario >= 8) {
      QElapsedTimer elapsed;
      elapsed.start();
      while (elapsed.elapsed() < (recording ? ms : 100)) {
        qApp->processEvents(QEventLoop::AllEvents, 12);
        QThread::msleep(4);
      }
      return;
    }
    QEventLoop loop;
    QTimer::singleShot(recording ? ms : 110, &loop, &QEventLoop::quit);
    loop.exec();
  };
  auto mark = [&](QString title) {
    if (scenario >= 6)
      qInfo().noquote() << (scenario == 114   ? "E05W"
                            : scenario == 113 ? "E05V"
                            : scenario == 112 ? "E05U"
                            : scenario == 111 ? "E05T"
                            : scenario == 110 ? "E05S"
                            : scenario == 109 ? "E05R"
                            : scenario == 108 ? "E05Q"
                            : scenario == 107 ? "E06BE"
                            : scenario == 106 ? "E06BD"
                            : scenario == 105 ? "E06BC"
                            : scenario == 104 ? "E06BB"
                            : scenario == 103 ? "E04AB"
                            : scenario == 102 ? "E04AA"
                            : scenario == 101 ? "E04Z"
                            : scenario == 100 ? "E04Y"
                            : scenario == 99  ? "E04X"
                            : scenario == 98  ? "E04W"
                            : scenario == 97  ? "E06BA"
                            : scenario == 96  ? "E06AZ"
                            : scenario == 95  ? "E06AY"
                            : scenario == 94  ? "E06AX"
                            : scenario == 93  ? "E06AW"
                            : scenario == 92  ? "E06AV"
                            : scenario == 91  ? "E06AU"
                            : scenario == 90  ? "E06AT"
                            : scenario == 89  ? "E06AS"
                            : scenario == 88  ? "E06AR"
                            : scenario == 87  ? "E06AQ"
                            : scenario == 86  ? "E06AP"
                            : scenario == 85  ? "E06AO"
                            : scenario == 84  ? "E06AN"
                            : scenario == 83  ? "E07AB"
                            : scenario == 82  ? "E07AA"
                            : scenario == 81  ? "E06AM"
                            : scenario == 80  ? "E06AL"
                            : scenario == 79  ? "E06AK"
                            : scenario == 78  ? "E06AJ"
                            : scenario == 77  ? "E06AI"
                            : scenario == 76  ? "E06AH"
                            : scenario == 75  ? "E06AG"
                            : scenario == 74  ? "E06AF"
                            : scenario == 73  ? "E06AE"
                            : scenario == 72  ? "E06AD"
                            : scenario == 71  ? "E06AC"
                            : scenario == 70  ? "E06AB"
                            : scenario == 69  ? "E06AA"
                            : scenario == 68  ? "E06Z"
                            : scenario == 67  ? "E06Y"
                            : scenario == 66  ? "E06X"
                            : scenario == 65  ? "E06W"
                            : scenario == 64  ? "E06V"
                            : scenario == 63  ? "E06U"
                            : scenario == 62  ? "E06T"
                            : scenario == 61  ? "E06S"
                            : scenario == 60  ? "E06R"
                            : scenario == 59  ? "E06Q"
                            : scenario == 58  ? "E06P"
                            : scenario == 57  ? "E06O"
                            : scenario == 56  ? "E06N"
                            : scenario == 55  ? "E06M"
                            : scenario == 54  ? "E06L"
                            : scenario == 53  ? "E06K"
                            : scenario == 52  ? "E06J"
                            : scenario == 51  ? "E06I"
                            : scenario == 50  ? "E06H"
                            : scenario == 49  ? "E06G"
                            : scenario == 48  ? "E06F"
                            : scenario == 47  ? "E06E"
                            : scenario == 46  ? "E06D"
                            : scenario == 45  ? "E07Z"
                            : scenario == 44  ? "E07Y"
                            : scenario == 43  ? "E05P"
                            : scenario == 42  ? "E07X"
                            : scenario == 41  ? "E07W"
                            : scenario == 40  ? "E07V"
                            : scenario == 39  ? "E07U"
                            : scenario == 38  ? "E07T"
                            : scenario == 37  ? "E07S"
                            : scenario == 36  ? "E07R"
                            : scenario == 35  ? "E07Q"
                            : scenario == 34  ? "E07P"
                            : scenario == 33  ? "E07O"
                            : scenario == 32  ? "E07N"
                            : scenario == 31  ? "E07M"
                            : scenario == 30  ? "E07L"
                            : scenario == 29  ? "E07K"
                            : scenario == 28  ? "E07J"
                            : scenario >= 26  ? "E05O"
                            : scenario == 25  ? "E05N"
                            : scenario == 24  ? "E05M"
                            : scenario == 23  ? "E05L"
                            : scenario == 22  ? "E05K"
                            : scenario == 21  ? "E05J"
                            : scenario == 20  ? "E05I"
                            : scenario == 19  ? "E05H"
                            : scenario == 18  ? "E07I"
                            : scenario == 17  ? "E07H"
                            : scenario == 16  ? "E07G"
                            : scenario == 15  ? "E05F"
                            : scenario == 14  ? "E07D"
                            : scenario >= 12  ? "R13"
                            : scenario >= 10  ? "R12"
                            : scenario >= 8   ? "R11"
                                              : "R22")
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
  auto mesh = src + (scenario == 109 ? "curved-pressure.msh" : "bar.msh");
  const bool gapped = scenario == 112;
  const bool tieSets = scenario == 114;
  const bool partialTie = scenario == 113 || tieSets;
  const bool tied = scenario == 111 || gapped || partialTie;
  const bool mixed = scenario == 110 || tied;
  if (partialTie) {
    mesh = dir + "/bar.msh";
    check(QFile::copy(src + "partial-pressure.msh", mesh), "partial fixture");
    auto examine = [&](QString path) {
      PhysicalGroupManifest probe;
      check(SpecimenMeshBuilder::parse_msh2_manifest(path, &probe),
            "partial manifest");
      probe.mesh_path = path;
      return mixedOrderMesh(probe, {"Lower", "Upper"});
    };
    auto half = examine(mesh);
    check(half.error.isEmpty() &&
              half.tie_bound == QSet<quint64>{1, 2, 3, 4, 9, 10, 12, 14} &&
              half.tie_free == QSet<quint64>{21, 22, 25, 26, 28} &&
              std::abs(half.tie_nearest_free - .25) < 1e-12 &&
              !half.tie_selector.isEmpty(),
          "partial node sets " + half.error);
    QFile original(mesh);
    check(original.open(QIODevice::ReadOnly), "read half");
    auto bytes = original.readAll();
    auto variant = [&](QString name, QByteArray right, QByteArray left = "0") {
      auto data = bytes;
      for (int id : {34, 35, 38, 39}) {
        auto prefix = "\n" + QByteArray::number(id) + " ";
        data.replace(prefix + "0.5 ", prefix + right + " ");
      }
      for (int id : {33, 36, 37, 40}) {
        auto prefix = "\n" + QByteArray::number(id) + " ";
        data.replace(prefix + "0 ", prefix + left + " ");
      }
      QFile file(dir + "/" + name + ".msh");
      check(file.open(QIODevice::WriteOnly) && file.write(data) == data.size(),
            "write " + name);
      file.close();
      return examine(file.fileName());
    };
    check(variant("cut", "0.375").error.contains("轮廓"),
          "cut through secondary facet");
    check(variant("apart", "2", "1.5").error.contains("没有可绑定"),
          "reject disjoint faces");
    auto right = variant("offset", "1.5", "0.5");
    check(right.error.isEmpty() && right.tie_nodes == 8 &&
              right.tie_free == QSet<quint64>{1, 4, 9, 10, 14},
          "equal area shift covers only right facet");
    auto larger = variant("wide", "1.5");
    check(larger.error.isEmpty() && larger.tie_nodes == 13 &&
              larger.tie_free.isEmpty(),
          "larger primary");
    qInfo("E05V PASS covered 1,2,3,4,9,10,12,14 free 21,22,25,26,28; reject "
          "cut and disjoint; shifted covers right; wider primary covers all");
  } else if (gapped) {
    mesh = dir + "/bar.msh";
    check(QFile::copy(src + "gap-pressure.msh", mesh), "copy gap mesh");
    PhysicalGroupManifest probe;
    check(SpecimenMeshBuilder::parse_msh2_manifest(mesh, &probe),
          "gap manifest");
    probe.mesh_path = mesh;
    const auto layout = mixedOrderMesh(probe, {"Lower", "Upper"});
    check(layout.error.isEmpty() && layout.tie_adjust_error.isEmpty() &&
              layout.tie_nodes == 13 &&
              std::abs(layout.tie_gap - .04) < 1e-12 &&
              std::abs(layout.tie_default_tolerance - std::sqrt(2.) * .1) <
                  1e-12 &&
              !layout.tie_adjacent.contains("Roof") &&
              layout.tie_adjacent.contains("Upper"),
          "gap selection " + layout.error + layout.tie_adjust_error);
    check(!mixedOrderMesh(probe, {"Fixed", "Upper"}).error.isEmpty(),
          "through body");
    qInfo("E05U PASS 13 secondary nodes, .04 gap, default sqrt(2)/10, reject "
          "through-body tie");
  } else if (tied) {
    mesh = dir + "/bar.msh";
    check(QFile::copy(src + "tied-pressure.msh", mesh), "copy mortar mesh");
    PhysicalGroupManifest probe;
    check(SpecimenMeshBuilder::parse_msh2_manifest(mesh, &probe),
          "read mortar fixture");
    probe.mesh_path = mesh;
    check(!mixedOrderMesh(probe).error.isEmpty(),
          "cannot split unbound coincident bodies");
    check(!mixedOrderMesh(probe, {"Fixed", "Upper"}).error.isEmpty(),
          "equal area on offset plane");
    check(!mixedOrderMesh(probe, {"Lower", "Roof"}).error.isEmpty(),
          "unequal areas");
    QFile original(mesh), shifted(dir + "/shifted.msh");
    check(original.open(QIODevice::ReadOnly) &&
              shifted.open(QIODevice::WriteOnly),
          "shift fixture");
    auto content = original.readAll();
    // Translate by 0.375 so the main boundary crosses a secondary facet.
    for (int node = 33; node <= 40; ++node) {
      auto prefix = "\n" + QByteArray::number(node) + " ";
      auto x =
          (node == 34 || node == 35 || node == 38 || node == 39) ? "1" : "0";
      content.replace(prefix + x + " ", prefix + x + ".375 ");
    }
    check(shifted.write(content) == content.size(), "write shifted fixture");
    shifted.close();
    check(SpecimenMeshBuilder::parse_msh2_manifest(shifted.fileName(), &probe),
          "shifted manifest");
    probe.mesh_path = shifted.fileName();
    check(mixedOrderMesh(probe, {"Lower", "Upper"}).error.contains("轮廓"),
          "refuse partial overlap");
    qInfo("E05T PASS no tie, partial overlap, equal area offset plane and "
          "unequal areas blocked");
  } else if (mixed) {
    mesh = dir + "/bar.msh";
    check(QFile::copy(src + "mixed-pressure.msh", mesh), "copy mixed mesh");
    // Make the flat volume reuse node 2 on the curved volume. Silently
    // assigning two independent fields at this point would break continuity.
    auto badPath = dir + "/shared.msh";
    QFile source(mesh), bad(badPath);
    check(source.open(QIODevice::ReadOnly) && bad.open(QIODevice::WriteOnly),
          "shared fixture");
    auto bytes = source.readAll();
    bytes.replace("4 5 2 4 2 21 22", "4 5 2 4 2 2 22");
    check(bad.write(bytes) == bytes.size(), "shared node");
    bad.close();
    PhysicalGroupManifest probe;
    check(SpecimenMeshBuilder::parse_msh2_manifest(badPath, &probe), "shared manifest");
    probe.mesh_path = badPath;
    check(mixedOrderMesh(probe).error.contains("共享节点"), "reject mixed interface");
    qInfo("E05S PASS shared node refused");
  }
  setProperty("profileDirectory", dir);

  if (scenario == 7) {
    mesh = dir + "/pair.msh";
    QFile pair(mesh);
    check(pair.open(QIODevice::WriteOnly), "mesh");
    pair.write(R"($MeshFormat
2.2 0 8
$EndMeshFormat
$PhysicalNames
8
2 9 "Side"
1 7 "Rebar"
2 1 "Main"
2 2 "Outer"
2 3 "Secondary"
3 4 "Host"
3 5 "Cap"
1 8 "Outside"
$EndPhysicalNames
$Nodes
20
1 0 0 0
2 30 0 0
3 30 20 0
4 0 20 0
5 0 0 10
6 30 0 10
7 30 20 10
8 0 20 10
9 0 0 10.2
10 30 0 10.2
11 30 20 10.2
12 0 20 10.2
13 0 0 16
14 30 0 16
15 30 20 16
16 0 20 16
17 1 10 5
18 29 10 5
19 1 10 12
20 29 10 12
$EndNodes
$Elements
8
8 3 2 9 5 9 10 14 13
1 1 2 7 1 17 18
2 1 2 8 2 19 20
3 3 2 1 1 5 6 7 8
4 3 2 2 2 13 14 15 16
5 3 2 3 3 9 12 11 10
6 5 2 4 1 1 2 3 4 5 6 7 8
7 5 2 5 2 9 10 11 12 13 14 15 16
$EndElements
)");
    pair.close();
  }
  auto scope = [&] {
    auto state = native_model_rpc("cae_session_get", {});
    return QJsonObject{{"session_id", state["session_id"]},
                       {"project_uuid", state["project_uuid"]}};
  };
  if (scenario == 8 || scenario == 13 || scenario == 97 || scenario == 104 ||
      scenario == 105 || scenario == 106 || scenario == 107) {
    project_path_ = dir + (scenario == 13 ? "/R13.gmp.yaml" : "/R11.gmp.yaml");
    active_model_name_ = "Model-A";
    check(save_project(project_path_), "empty project");
    allow_model_writes_->setChecked(true);
    auto revoke = qScopeGuard([&] { allow_model_writes_->setChecked(false); });
    for (QString tool :
         {"cae_thermal_prism", "cae_mesh_generate", "cae_input"}) {
      auto req = scope();
      req["request_id"] = tool;
      req["expected_revision"] = model_session_.revision();
      if (tool == "cae_input")
        req["action"] = "generate";
      auto result = native_model_rpc(tool, req);
      check(result["ok"].toBool(), tool + " " + result["error"].toString());
    }
    viewer_->set_mesh_file(mesh_snapshot_.mesh_path);
    for (auto issue : collect_workflow_issues())
      if (issue.toMap()["severity"] == "error")
        qInfo() << "R11 blocker" << issue;
  } else if (scenario == 9) {
    check(load_project(
              qEnvironmentVariable("GMP_R11_PROJECT", dir + "/R11.gmp.yaml")),
          "R11 reopen");
    viewer_->set_mesh_file(mesh_snapshot_.mesh_path);
  } else if (scenario == 2 || scenario == 3 || scenario == 10 ||
             scenario == 12) {
    if (scenario == 12) {
      project_path_ = dir + "/Transfer.gmp.yaml";
      viewer_->set_mesh_file(mesh);
      upsert_mesh_item(mesh);
    }
    auto file = dir + "/Block.brep";
    check(BRepTools::Write(BRepPrimAPI_MakeBox(24, 10, 10).Shape(),
                           QFile::encodeName(file).constData()),
          "BREP");
    add_child_item(find_root_item("Parts"), "Block-A", "Parts",
                   {{"brep", file}, {"type", "Part"}});
    auto d = default_params_for_kind("Assembly");
    d["part"] = find_root_item("Parts")->child(0)->text(0);
    d["translate_x"] = 40;
    if (scenario == 10) {
      for (int i = 0; i < 3; i++) {
        d["translate_x"] = i * 32;
        add_child_item(find_root_item("Assembly"),
                       QString("Block-%1").arg(i + 1), "Assembly", d);
      }
      viewer_->set_mesh_file(mesh);
      upsert_mesh_item(mesh);
    }
    if (scenario == 2)
      add_child_item(find_root_item("Assembly"), "Block-1", "Assembly", d);
    model_tree_->setCurrentItem(find_root_item("Parts")->child(0));
  } else if (scenario != 98 && scenario != 99 && scenario != 100 &&
             scenario != 101 && scenario != 102 && scenario != 103) {
    viewer_->set_mesh_file(mesh);
    upsert_mesh_item(mesh);
    moose_panel_->set_mesh_path(mesh);
    mesh_snapshot_ = {};
    mesh_snapshot_.mesh_path = mesh;
    mesh_snapshot_.mesh_dim = 3;
    if (scenario == 43) {
      bool ok = false;
      mesh_snapshot_.mesh_sha256 = sha256_file_hex(mesh, &ok);
      check(ok, "mesh fingerprint");
    }
    if (mixed || scenario == 108 || scenario == 109) {
      check(SpecimenMeshBuilder::parse_msh2_manifest(mesh, &mesh_snapshot_),
            "read pressure mesh groups");
      mesh_snapshot_.mesh_path = mesh;
    } else if (scenario == 7) {
      auto add = [&](QString name, int dim, int tag) {
        PhysicalGroupEntry e;
        e.name = name;
        e.dim = dim;
        e.tags = {tag};
        e.entity_count = 1;
        mesh_snapshot_.groups << e;
      };
      add("Main", 2, 1);
      add("Outer", 2, 2);
      add("Secondary", 2, 3);
      add("Side", 2, 9);
      add("Host", 3, 4);
      add("Cap", 3, 5);
      add("Rebar", 1, 7);
      add("Outside", 1, 8);
    } else {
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
  }
  auto original = dir + "/Model-A.gmp.yaml", copy = dir + "/Model-B.gmp.yaml";
  if (scenario == 4) {
    check(add_child_item(find_root_item("Materials"), "Steel", "Materials",
                         {{"type", "ComputeIsotropicElasticityTensor"},
                          {"youngs_modulus", "210000000000"},
                          {"poissons_ratio", "0.3"}}),
          "steel");
    auto plate = dir + "/Plate.brep";
    check(BRepTools::Write(BRepPrimAPI_MakeBox(20, 10, 4).Shape(),
                           QFile::encodeName(plate).constData()),
          "same part");
    check(add_child_item(find_root_item("Parts"), "Plate", "Parts",
                         {{"type", "Part"}, {"brep", plate}}),
          "plate");
    check(add_child_item(find_root_item("Sections"), "Web", "Sections",
                         {{"type", "SolidSection"}, {"material", "Steel"}}),
          "section");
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
  module(mixed || scenario == 43 || scenario == 108 || scenario == 109 ? 6
         : scenario == 13 || scenario == 97 || scenario == 104 ||
                 scenario == 105 || scenario == 106 || scenario == 107
             ? 10
         : scenario >= 10                 ? 9
         : scenario >= 8                  ? 10
         : scenario == 6                  ? 6
         : scenario == 7                  ? 7
         : scenario == 0                  ? 6
         : scenario == 1                  ? 10
         : scenario == 2                  ? 5
         : scenario == 3 || scenario == 4 ? 2
         : scenario == 5                  ? 9
                                          : 1);
  if (scenario < 2 || scenario >= 6) {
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
  // Saving regenerates the input deck. A subsequent material write invalidates
  // exactly that deck even when the temporary material is deleted afterwards.
  auto expectInputInvalidation = [&](QJsonArray &before,
                                     const QJsonObject &response) {
    QJsonArray invalidated;
    for (int i = 0; i < before.size(); ++i) {
      auto obj = before[i].toObject();
      if (obj["kind"] == "Input Cases" && obj["status"] == "Generated") {
        invalidated.append(obj["object_id"]);
        obj["status"] = "Stale";
        before[i] = obj;
      }
    }
    check(invalidated.size() == 1 &&
              response["invalidated"].toArray() == invalidated,
          "derived input invalidation");
  };
  auto testMcpEdits = [&] {
    mark("隔离授权自测，预检、幂等回放、过期版本拒绝及撤权回读");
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
    auto after = native_model_rpc("cae_model_read", scope)["objects"].toArray();
    if (scenario == 11) {
      expectInputInvalidation(before, response);
      qInfo("R12 MCP PASS invalidated Input Cases only");
    }
    check(after == before && !before.empty(), "MCP reread");
    qInfo("MCP PASS dry_run replay stale_revision remove reread");
    wait(920);
  };
  auto fileText = [&](QString path) {
    QFile f(path);
    check(f.open(QIODevice::ReadOnly), "read " + path);
    return QString::fromUtf8(f.readAll());
  };
  if (scenario == 57 || scenario == 63 || scenario == 64 || scenario == 65 ||
      scenario == 66 || scenario == 67 || scenario == 68 || scenario == 69 ||
      scenario == 70 || scenario == 71 || scenario == 72 || scenario == 73 ||
      scenario == 75 || scenario == 76 || scenario == 77 || scenario == 78 ||
      scenario == 79 || scenario == 80 || scenario == 81 || scenario == 84 ||
      scenario == 85 || scenario == 86 || scenario == 87 || scenario == 88 ||
      scenario == 89 || scenario == 90 || scenario == 91 || scenario == 92 ||
      scenario == 93 || scenario == 94 || scenario == 95 || scenario == 96) {
    auto action = [&](QString name) {
      auto a = findChild<QAction *>(name);
      check(a && a->isEnabled(), "action " + name);
      a->trigger();
      wait();
    };
    QString root = QFileInfo(__FILE__).absolutePath();
    QString launcher = dir + "/launcher.py";
    check(QFile::copy(root + "/odb_fixture_launcher.py", launcher), "fixture");
#ifdef Q_OS_WIN
    launcher = dir + "/launcher.cmd";
    QFile cmd(launcher);
    check(cmd.open(QIODevice::WriteOnly), "cmd");
    cmd.write("@python \"%~dp0launcher.py\" %*\r\n");
    cmd.close();
#else
    check(QFile::setPermissions(launcher, QFileDevice::ReadOwner |
                                              QFileDevice::WriteOwner |
                                              QFileDevice::ExeOwner),
          "launcher mode");
#endif
    auto env = qgetenv("GMP_ABAQUS_COMMAND");
    auto restore = qScopeGuard([&] {
      if (env.isNull())
        qunsetenv("GMP_ABAQUS_COMMAND");
      else
        qputenv("GMP_ABAQUS_COMMAND", env);
    });
    qputenv("GMP_ABAQUS_COMMAND", QFile::encodeName(launcher));
    QString fixture =
        root + (scenario == 96   ? "/../docs/p0-e06az/fold.odb.mock.json"
                : scenario == 93 ? "/../docs/p0-e06aw/plies.odb.mock.json"
                : (scenario == 92 || scenario == 94)
                    ? "/../docs/p0-e06av/envelope.odb.mock.json"
                : scenario == 91 ? "/../docs/p0-e06au/shell.odb.mock.json"
                : scenario == 90 ? "/../docs/p0-e06at/orient.odb.mock.json"
                : scenario == 89 ? "/../docs/p0-e06as/vectors.odb.mock.json"
                : scenario == 88 ? "/../docs/p0-e06w/motion.odb.mock.json"
                : scenario == 87 ? "/../docs/p0-e06aq/projection.odb.mock.json"
                : (scenario == 85 || scenario == 86)
                    ? "/../docs/p0-e06ao/complex.odb.mock.json"
                : (scenario == 84 || scenario == 95)
                    ? "/../docs/p0-e06an/tensors.odb.mock.json"
                : (scenario == 77 || scenario == 78 || scenario == 79 ||
                   scenario == 80 || scenario == 81)
                    ? "/../docs/p0-e06ai/nodes.odb.mock.json"
                : scenario == 76 ? "/../docs/p0-e06ah/elements.odb.mock.json"
                : scenario == 73 ? "/../docs/p0-e06ae/deck.odb.mock.json"
                : scenario == 72 ? "/../docs/p0-e06ad/nodal.odb.mock.json"
                : scenario == 71 ? "/../docs/p0-e06ac/pick.odb.mock.json"
                : scenario == 70 ? "/../docs/p0-e06ab/rigid.odb.mock.json"
                : scenario == 69 ? "/../docs/p0-e06aa/angular.odb.mock.json"
                : scenario == 68 ? "/../docs/p0-e06z/curved.odb.mock.json"
                : scenario == 67 ? "/../docs/p0-e06y/close.odb.mock.json"
                : scenario == 66 ? "/../docs/p0-e06x/manager.odb.mock.json"
                : scenario == 65 ? "/../docs/p0-e06w/motion.odb.mock.json"
                : scenario == 64 ? "/../docs/p0-e06v/vectors.odb.mock.json"
                : scenario == 63 ? "/../docs/p0-e06u/axes.odb.mock.json"
                                 : "/../docs/p0-e06o/demo.odb.mock.json");
    QString path = dir + "/模拟双实例.odb";
    for (auto name :
         {path, dir + "/Broken.odb", dir + "/Cancel.odb", dir + "/MCP.odb"})
      check(QFile::copy(fixture, name), "sample");
    if (scenario == 87)
      check(QFile::copy(root + "/../docs/p0-e06aq/projection.inp",
                        dir + "/模拟双实例.inp"),
            "projection deck");
    if (scenario == 73) {
      const auto folder = root + "/../docs/p0-e06ae/";
      check(QDir(dir).mkpath("axes") && QDir(dir).mkpath("model") &&
                QFile::copy(folder + "deck.inp", dir + "/模拟双实例.inp"),
            "deck");
      for (QString part : {"model/Parts.inp", "model/Assembly.inp",
                           "axes/Top Axis,Local.inp", "axes/Angle.inp"})
        check(QFile::copy(folder + part, dir + "/" + part),
              "deck file " + part);
    }
    if (scenario == 72) {
      auto deck = root + "/../docs/p0-e06ad/nodal.inp";
      check(QFile::copy(deck, dir + "/模拟双实例.inp") &&
                QFile::copy(fixture, dir + "/Other.odb"),
            "nodal inputs");
      QFile bad(dir + "/MCP.inp");
      check(bad.open(QIODevice::WriteOnly), "duplicate input");
      auto data = fileText(deck).replace(
          "*End Assembly", "*Transform, nset=Tube\n1,0,0,0,1,0\n*End Assembly");
      QTextStream(&bad) << data;
    }
    for (QString file : {"domains.gmp.yaml", "domains.e"})
      check(QFile::copy(root + "/../docs/p0-e06n/" + file, dir + "/" + file),
            "copy " + file);
    check(load_project(dir + "/domains.gmp.yaml"), "initial project");
    auto args = scope();
    args["kind"] = "Jobs";
    auto readJobs = [&] {
      return native_model_rpc("cae_model_read", args)["objects"].toArray();
    };
    auto initial = readJobs();
    auto rev = model_session_.revision();
    auto open = [&](QString file) {
      action("openDatabaseAction");
      auto dlg = qobject_cast<QFileDialog *>(get("databaseFileDialog"));
      auto ro = qobject_cast<QCheckBox *>(get("odbReadOnly"));
      check(dlg && ro && ro->isChecked() && !ro->isEnabled(), "read-only");
      dlg->setDirectory(dir);
      dlg->selectNameFilter("输出数据库 (*.odb *.ODB)");
      wait(340);
      input("fileNameEdit", file);
      wait(820);
      check(QMetaObject::invokeMethod(dlg, "accept"), "open");
      wait(710);
    };
    mark("文件 → "
         "打开。选择模拟双实例数据库，勾选项锁定为只读。本例使用模拟接口");
    open(QFileInfo(path).fileName());
    auto cached = viewer_->current_file();
    check(QFile::exists(QFileInfo(cached).dir().filePath("closed")) &&
              QFile::copy(cached, dir + "/odb.e"),
          "read-only close");
    auto primary = qobject_cast<QComboBox *>(get("caePrimaryField"));
    auto checkMcpFrame = [&] {
      mark("MCP 回读当前帧与归档作业，再通过交换面板执行只读自测");
      auto info =
          handle_mcp_bridge_rpc("get_state", {})["frame_details"].toObject();
      check(info["step"] == "Load" && info["step_time"] == .5 &&
                readJobs() == initial && model_session_.revision() == rev,
            "MCP state");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
    };
    if (scenario == 75 || scenario == 76 || scenario == 77 || scenario == 78 ||
        scenario == 79 || scenario == 80 || scenario == 81 || scenario == 84 ||
        scenario == 85 || scenario == 86 || scenario == 87 || scenario == 88 ||
        scenario == 89 || scenario == 90 || scenario == 91 || scenario == 92 ||
        scenario == 93 || scenario == 94 || scenario == 95 || scenario == 96) {
      const auto xml = dir + "/groups.xml";
      auto chooseList = [&](QString id, QString name) {
        auto list = qobject_cast<QListWidget *>(get(id));
        auto values = list->findItems(name, Qt::MatchExactly);
        check(values.size() == 1 && !values.first()->isHidden(),
              id + " " + name);
        list->scrollToItem(values.first());
        click(list->viewport(), list->visualItemRect(values.first()).center());
      };
      auto pick = [&](QString name) { chooseList("resultGroupItems", name); };
      auto saved = [&](QString name) { chooseList("savedResultGroups", name); };
      auto name = [&](QString value) {
        input("resultGroupName", value);
        button("groupNameOK");
      };
      auto manager = [&] { action("actionManageResultGroups"); };
      auto closeManager = [&] { button("resultManagerClose"); };
      auto transfer = [&](bool save, QString file) {
        action(save ? "saveSessionObjects" : "loadSessionObjects");
        if (file.isEmpty()) {
          auto b = get("sessionModel");
          click(b, {9, b->height() / 2});
        } else
          input("sessionFilePath", file);
        auto tree = qobject_cast<QTreeWidget *>(get("sessionObjects"));
        auto item = tree->topLevelItem(0)->child(0);
        auto rect = tree->visualItemRect(item);
        click(tree->viewport(), {rect.x() + 10, rect.center().y()});
        check(item->checkState(0) == Qt::Checked, "display group category");
        wait(550);
        button("sessionOK");
      };
      auto drop = [&] {
        manager();
        auto list = qobject_cast<QListWidget *>(get("savedResultGroups"));
        list->selectAll();
        wait();
        button("resultGroupDelete");
        button("deleteGroupsYes");
        check(!list->count() &&
                  viewer_->geom_->GetOutput()->GetNumberOfPoints() ==
                      (scenario == 75 ? 16 : 40),
              "delete all groups and restore both instances");
        closeManager();
      };
      if (scenario == 77 || scenario == 78 || scenario == 79 ||
          scenario == 80 || scenario == 81 || scenario == 84 ||
          scenario == 85 || scenario == 86 || scenario == 87 ||
          scenario == 88 || scenario == 89 || scenario == 90 ||
          scenario == 91 || scenario == 92 || scenario == 93 ||
          scenario == 94 || scenario == 95 || scenario == 96) {
        QFile out(dir + (scenario == 77 ? "/nodes.csv" : "/values.csv"));
        check(out.open(QIODevice::WriteOnly), "node trace");
        QTextStream data(&out);
        data.setRealNumberPrecision(16);
        data << "stage,frame,kind,x,y,z,temp,u3\n";
        auto temperature = [&] {
          const int i = primary->findData("P:TEMP");
          check(i >= 0 && primary->findData("P:ImplicitNodeId") < 0,
                "temperature list");
          primary->showPopup();
          wait(370);
          primary->hidePopup();
          primary->setCurrentIndex(i);
          primary->activated(i);
          select("caeFrame", 1);
          button("caeBack");
        };
        auto record = [&](QString phase, int vertices, int linked = 0,
                          int faces = 0, VtkViewer *target = nullptr) {
          if (!target)
            target = viewer_;
          auto grid = target->geom_->GetOutput();
          auto temp = grid->GetPointData()->GetArray("TEMP");
          auto u = grid->GetPointData()->GetArray("U");
          auto press = grid->GetCellData()->GetArray("PRESS");
          const auto legend =
              QString::fromUtf8(target->scalar_bar_->GetTitle());
          if (!vertices && !linked) {
            check(!grid->GetNumberOfPoints() && !grid->GetNumberOfCells() &&
                      !target->scalar_bar_->GetVisibility(),
                  phase + " empty group");
            data << phase << ',' << target->current_time_step_index()
                 << ",empty,,,,,\n";
            data.flush();
            wait(680);
            return;
          }
          check(primary->currentData() == "P:TEMP" &&
                    target->array_combo_->currentData() == "P:TEMP" &&
                    target->scalar_bar_->GetVisibility() && legend == "TEMP" &&
                    temp && u,
                phase + " field " + legend);
          check(grid->GetNumberOfVerts() == vertices &&
                    grid->GetNumberOfPolys() == faces &&
                    grid->GetNumberOfPoints() == vertices + linked,
                phase + QString(" verts %1 faces %2 points %3")
                            .arg(grid->GetNumberOfVerts())
                            .arg(grid->GetNumberOfPolys())
                            .arg(grid->GetNumberOfPoints()));
          check(!vertices ||
                    target->actor_->GetProperty()->GetPointSize() >= 10,
                phase + " dots");
          QSet<vtkIdType> ids;
          for (vtkIdType j = 0; j < grid->GetNumberOfCells(); ++j) {
            auto cell = grid->GetCell(j);
            if (cell->GetNumberOfPoints() == 1) {
              ids.insert(cell->GetPointId(0));
              check(!press || std::isnan(press->GetComponent(j, 0)),
                    phase + " fabricated cell value");
            } else if (vertices) {
              check(press && press->GetComponent(j, 0) == 22.,
                    phase + " mixed pressure");
            }
          }
          for (vtkIdType j = 0; j < grid->GetNumberOfPoints(); ++j) {
            double p[3];
            grid->GetPoint(j, p);
            data << phase << ',' << target->current_time_step_index() << ','
                 << (ids.contains(j) ? "node" : "mesh") << ',' << p[0] << ','
                 << p[1] << ',' << p[2] << ',' << temp->GetComponent(j, 0)
                 << ',' << u->GetComponent(j, 2) << '\n';
          }
          data.flush();
          wait(680);
        };
        auto how = [&](QString text) { chooseList("resultGroupMethod", text); };
        auto kind = [&](QString text) { chooseList("resultGroupKind", text); };
        auto op = [&](int i) { button("resultGroupOp" + QString::number(i)); };
        auto shellAxes = [&](QString stage, int first, int second) {
          wait(630);
          int n = 0;
          auto actors = viewer_->renderer_->GetActors();
          actors->InitTraversal();
          while (auto actor = actors->GetNextActor()) {
            auto glyph = vtkGlyph3DMapper::SafeDownCast(actor->GetMapper());
            if (!glyph || !actor->GetVisibility())
              continue;
            auto grid =
                vtkDataSet::SafeDownCast(glyph->GetInputDataObject(0, 0));
            auto pd = grid->GetPointData();
            auto dirs = pd->GetArray("MaterialDirection");
            if (!dirs)
              continue;
            auto ids = pd->GetArray("MaterialPoint");
            for (vtkIdType k = 0; k < grid->GetNumberOfPoints(); ++k) {
              ++n;
              int part = int(ids->GetComponent(k, 0));
              int axis = int(pd->GetArray("MaterialAxis")->GetTuple1(k));
              const double angle =
                  qDegreesToRadians(10. * (part == 1 ? first : second) + 1.);
              if (axis == 1)
                check(std::abs(dirs->GetComponent(k, 0) - std::cos(angle)) <
                          1e-6,
                      stage + " direction");
            }
          }
          check(n == 6, stage + " triads " + QString::number(n));
          qInfo().noquote()
              << (scenario == 93 ? "E06AW axes" : "E06AU axes") << stage << n;
        };
        if (scenario == 96) {
          for (auto suffix : {"contributions", "sections", "envelope"}) {
            auto file = QString("fields.") + suffix;
            check(QFile::copy(QFileInfo(cached).dir().filePath(file),
                              dir + "/odb." + suffix),
                  file);
          }
          mark("Load 步 0.5，S11。西侧两片壳折角 40°，东侧共面，均共享 102 "
               "号节点");
          temperature();
          int stress = primary->findData("C:S11");
          check(stress >= 0, "S11");
          primary->setCurrentIndex(stress);
          primary->activated(stress);
          action("contourUndeformed");
          auto renderer = viewer_->renderer_;
          auto camera = renderer->GetActiveCamera();
          camera->SetPosition(-3.3, 5.5, 10);
          camera->SetFocalPoint(-3.3, .5, 0);
          camera->SetViewUp(0, 1, 0);
          camera->ParallelProjectionOn();
          auto size = viewer_->render_window_->GetSize();
          camera->SetParallelScale(12.3 * size[1] / size[0]);
          renderer->ResetCameraClippingRange();
          viewer_->render_window_->Render();
          auto mode = [&](int n) {
            action("resultSectionPoints");
            auto by = get("sectionByCategory");
            if (!qobject_cast<QAbstractButton *>(by)->isChecked())
              click(by, {8, by->height() / 2});
            auto choice = get("sectionMode" + QString::number(n));
            click(choice, {8, choice->height() / 2});
            button("sectionOK");
            wait(440);
          };
          mark("顶部和底部同时显示。工具 → 查询 → 探查值，选择节点");
          mode(2);
          action("probeValuesAction");
          button("queryProbeValues");
          select("probeKind", 1);
          auto t = qobject_cast<QTableWidget *>(get("probeTable"));
          auto text = [&](int i, int j) {
            check(t->item(i, j), "node cell");
            return t->item(i, j)->text();
          };
          auto expect = [&](int i, QString expected) {
            wait(450);
            check(
                text(i, 7) == expected,
                QString("node %1 %2 >%3< expected %4 %5")
                    .arg(text(i, 1), text(i, 2), text(i, 7), expected,
                         qobject_cast<QLabel *>(get("probeMessage"))->text()));
          };
          auto options = [&](bool avg, bool boundaries, int limit,
                             bool after = false, bool edges = true) {
            action("resultOptionsAction");
            auto bar =
                qobject_cast<QTabWidget *>(get("resultOptionsTabs"))->tabBar();
            click(bar, bar->tabRect(bar->count() - 1).center());
            auto toggle = [&](QString id, bool state) {
              auto b = qobject_cast<QAbstractButton *>(get(id));
              if (b->isChecked() != state)
                click(b, {9, b->height() / 2});
              check(b->isChecked() == state, id);
            };
            toggle("resultAverage", avg);
            if (avg) {
              toggle("resultRegions", boundaries);
              auto feature = get("resultFeatureEdges");
              check(feature->isEnabled() == boundaries,
                    "feature control follows regions");
              if (boundaries)
                toggle("resultFeatureEdges", edges);
              toggle(after ? "resultAfter" : "resultBefore", true);
              auto threshold = qobject_cast<QSpinBox *>(get("resultThreshold"));
              check(threshold->isEnabled() != after, "threshold");
              if (!after)
                threshold->setValue(limit);
            }
            wait(500);
            button("resultOptionsOK");
          };
          auto write = [&] {
            wait(1400);
            button("probeWrite");
            input("probeReportFile", dir + "/shell-nodes.rpt");
            button("probeReportOK");
            wait(410);
          };
          select("probeMethod", 1);
          auto enter = [&](QString instance, QString labels) {
            auto box = qobject_cast<QComboBox *>(get("probeInstance"));
            select("probeInstance", box->findText(instance));
            input("probeLabels", labels);
            QKeyEvent key(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent(get("probeLabels"), &key);
            wait(410);
          };

          mark("按实例各键入 102。双面取底部，西侧截面点 1，东侧截面点 2");
          enter("West-1", "102");
          enter("East-1", "102");
          expect(1, "11\n13");
          expect(2, "4");
          check(t->columnCount() == 9 &&
                    text(1, 8) == "1 / Skin-A\n1 / Skin-A" &&
                    text(2, 8) == "2 / Skin-A",
                "layer labels " + text(1, 8) + " / " + text(2, 8));
          check(text(1, 6) == "31\n41" && text(2, 6) == "31, 41", "sources");
          write();
          mark("关闭平均。东侧也逐行显示来自 31 和 41 的外推值 3 和 5");
          options(false, true, 100);
          expect(1, "11\n13");
          expect(2, "3\n5");
          write();
          mark("开启平均，保留截面边界，关闭特征边界。西侧合并为 12");
          options(true, true, 100, false, false);
          expect(1, "12");
          expect(2, "4");
          write();
          mark("重新计入特征边界。默认 20° 小于西侧折角，恢复两项贡献");
          options(true, true, 100);
          expect(1, "11\n13");
          mark("视图 → ODB 显示选项 → 常规。特征角调至 40° 并应用，西侧合并");
          action("odbDisplayOptions");
          auto slider = qobject_cast<QSlider *>(get("odbFeatureAngle"));
          check(slider->value() == 20, "default angle");
          slider->setValue(40);
          wait(430);
          button("odbAngleApply");
          expect(1, "12");
          mark("改到 10° 后取消，先前应用的 40° 仍有效");
          slider->setValue(10);
          wait(470);
          button("odbAngleCancel");
          expect(1, "12");
          write();
          mark("停用区域边界。阈值 0 不合并，阈值 100 再次合并");
          options(true, false, 0);
          expect(1, "11\n13");
          expect(2, "3\n5");
          options(true, false, 100);
          expect(1, "12");
          expect(2, "4");
          mark("只选顶部。西侧截面点 5 平均为 22，东侧截面点 8 平均为 8");
          mode(1);
          expect(1, "22");
          expect(2, "8");
          check(text(1, 8) == "5 / Skin-B" && text(2, 8) == "8 / Skin-B",
                "top layer");
          write();
          mark("全部直接分量。东侧的材料轴相差 90°，平均后为 −1、1、0");
          select("probeComponents", 1);
          expect(2, "-1, 1, 0");
          write();
          mark("全部主值。先统一材料方向并平均，再计算主值");
          select("probeComponents", 2);
          wait(570);
          check(std::abs(text(2, 7).section(',', 0, 0).toDouble() -
                         std::sqrt(5.)) < 1.e-8,
                "principal " + text(2, 7));
          write();
          select("probeComponents", 0);
          mark("选铺层 Web。仅西侧有这一层，东侧不得回填其他层或形心值");
          action("resultSectionPoints");
          auto ply = get("sectionByPly");
          click(ply, {8, ply->height() / 2});
          chooseList("sectionPlies", "Web");
          button("sectionOK");
          expect(1, "-8");
          expect(2, "—");
          check(text(1, 8) == "3 / Web" && text(2, 8).isEmpty(), "ply");
          write();
          mark("Release 末帧无节点外推输出，两侧均清空。返回 Load 后恢复 Web");
          viewer_->set_time_step_index(4);
          wait(700);
          expect(1, "—");
          expect(2, "—");
          write();
          viewer_->set_time_step_index(1);
          wait(640);
          expect(1, "-8");
          expect(2, "—");
          mark("按类别恢复底部，检查两个实例的底部值与源文件");
          mode(0);
          expect(1, "12");
          expect(2, "4");
          write();
          QTimer::singleShot(300, this, [] {
            if (auto q = qobject_cast<QMessageBox *>(
                    QApplication::activeModalWidget()))
              q->button(QMessageBox::Yes)->click();
          });
          button("probeCancel");
          wait(440);
          check(!findChild<QDialog *>("elementProbe") &&
                    fileText(fixture) == fileText(path),
                "exit");
          checkMcpFrame();
          qInfo("E06AZ PASS shell probe, fold, feature angle, layers, "
                "directions, missing data, report and MCP");
          qInfo("cae_ui_e06_shell_probe PASS");
          return;
        }
        if (scenario == 95) {
          check(QFile::copy(
                    QFileInfo(cached).dir().filePath("fields.contributions"),
                    dir + "/odb.contributions"),
                "contributions");
          mark("Load 步 0.5。工具 → 查询 → 探查值，选择节点和温度 TEMP");
          temperature();
          action("contourUndeformed");
          auto renderer = viewer_->renderer_;
          auto widget = viewer_->vtk_widget_;
          auto camera = renderer->GetActiveCamera();
          camera->SetPosition(.5, .5, 10);
          camera->SetFocalPoint(.5, .5, 0);
          camera->SetViewUp(0, 1, 0);
          camera->ParallelProjectionOn();
          auto size = viewer_->render_window_->GetSize();
          camera->SetParallelScale(8.6 * size[1] / size[0]);
          renderer->ResetCameraClippingRange();
          viewer_->render_window_->Render();
          action("probeValuesAction");
          button("queryProbeValues");
          select("probeKind", 1);
          auto t = qobject_cast<QTableWidget *>(get("probeTable"));
          auto text = [&](int i, int j) {
            check(t->item(i, j), "node cell");
            return t->item(i, j)->text();
          };
          auto expect = [&](int i, QString expected) {
            wait(450);
            check(
                text(i, 7) == expected,
                QString("node %1 %2 >%3< expected %4 %5")
                    .arg(text(i, 1), text(i, 2), text(i, 7), expected,
                         qobject_cast<QLabel *>(get("probeMessage"))->text()));
          };
          auto field = [&](QString name) {
            int index = primary->findData(name);
            check(index >= 0, "field " + name);
            primary->setCurrentIndex(index);
            primary->activated(index);
            wait(500);
          };
          auto options = [&](bool avg, bool boundaries, int limit,
                             bool after = false, bool displayed = false) {
            action("resultOptionsAction");
            auto bar =
                qobject_cast<QTabWidget *>(get("resultOptionsTabs"))->tabBar();
            click(bar, bar->tabRect(bar->count() - 1).center());
            auto toggle = [&](QString id, bool state) {
              auto b = qobject_cast<QAbstractButton *>(get(id));
              if (b->isChecked() != state)
                click(b, {9, b->height() / 2});
              check(b->isChecked() == state, id);
            };
            toggle("resultAverage", avg);
            if (avg) {
              toggle("resultRegions", boundaries);
              toggle("resultDisplayedOnly", displayed);
              toggle(after ? "resultAfter" : "resultBefore", true);
              auto threshold = qobject_cast<QSpinBox *>(get("resultThreshold"));
              check(threshold->isEnabled() != after, "threshold");
              if (!after)
                threshold->setValue(limit);
            }
            wait(500);
            button("resultOptionsOK");
          };
          auto write = [&] {
            button("probeWrite");
            input("probeReportFile", dir + "/nodes.rpt");
            button("probeReportOK");
            wait(410);
          };
          mark("悬停共享节点。前侧 119 的温度为 297，邻接单元为 31 和 41");
          renderer->SetWorldPoint(.5, 0., 1., 1.);
          renderer->WorldToDisplay();
          auto q = renderer->GetDisplayPoint();
          QPoint pt(qRound(q[0] * widget->width() / size[0]),
                    widget->height() - 1 -
                        qRound(q[1] * widget->height() / size[1]));
          pointer = mapFromGlobal(widget->mapToGlobal(pt));
          QMouseEvent move(QEvent::MouseMove, pt, widget->mapToGlobal(pt),
                           Qt::NoButton, Qt::NoButton, Qt::NoModifier);
          QApplication::sendEvent(widget, &move);
          expect(0, "297");
          check(t->rowCount() == 1 && text(0, 2) == "119" &&
                    text(0, 5) == "31, 41",
                "front");
          mark("左键保留。核对原始坐标和变形后坐标，Z 从 1 变为 1.0875");
          click(widget, pt);
          QTimer::singleShot(370, this, [] {
            if (auto q = qobject_cast<QMessageBox *>(
                    QApplication::activeModalWidget()))
              q->button(QMessageBox::No)->click();
          });
          select("probeKind", 0);
          check(qobject_cast<QComboBox *>(get("probeKind"))->currentIndex() ==
                        1 &&
                    t->rowCount() == 2,
                "retain probe rows");
          expect(1, "297");
          check(text(1, 3) == "0.5, 0, 1" && text(1, 4) == "0.5, 0, 1.0875",
                "coords " + text(1, 3) + " / " + text(1, 4));
          mark("键入 West-1 的 131 和孤立节点 901，再键入 East-1 的同号 119");
          select("probeMethod", 1);
          auto enter = [&](QString instance, QString labels) {
            auto box = qobject_cast<QComboBox *>(get("probeInstance"));
            select("probeInstance", box->findText(instance));
            input("probeLabels", labels);
            QKeyEvent key(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent(get("probeLabels"), &key);
            wait(410);
          };
          enter("West-1", "131, 999");
          check(t->rowCount() == 2, "invalid list");
          enter("West-1", "131, 901");
          enter("East-1", "119");
          expect(2, "301");
          expect(3, "311");
          expect(4, "304");
          check(text(3, 5).isEmpty() && text(4, 4) == "2.8, 0, 1.175",
                "orphan or east");
          write();
          mark("切换位移 U，显示全部分量。标注可见节点，核对两侧位移不同");
          field("P:U");
          select("probeComponents", 1);
          expect(1, "0, 0, 0.0875");
          expect(4, "0, 0, 0.175");
          auto all = get("probeAnnotateAll");
          click(all, {8, all->height() / 2});
          write();
          click(all, {8, all->height() / 2});
          mark("切换 PRESS，关闭节点平均。逐项核对两侧单元的外推值");
          field("C:PRESS");
          options(false, false, 0);
          expect(1, "10.25\n10.75");
          expect(2, "11.25\n11.75");
          expect(3, "—");
          expect(4, "20.25\n20.75");
          write();
          mark("保留截面边界。119 跨截面仍有两项，同截面的 131 合并为 11.5");
          options(true, true, 100);
          expect(1, "10.25\n10.75");
          expect(2, "11.5");
          write();
          mark("取消截面边界，阈值设为 0，查看未合并的贡献");
          options(true, false, 0);
          expect(2, "11.25\n11.75");
          mark("阈值改为 100，119 的两项合并为 10.5。孤立点保持空值");
          options(true, false, 100);
          expect(1, "10.5");
          expect(4, "20.5");
          expect(3, "—");
          write();
          mark("单元向量 V。先取模再平均得 8，先平均再取模得 2");
          field("C:V");
          expect(1, "8");
          options(true, false, 100, true);
          expect(1, "2");
          mark("应力 S11。先平均得到 7，切回平均前得到 11");
          field("C:S11");
          expect(1, "7");
          options(true, false, 100);
          expect(1, "11");
          mark("全部直接分量。考虑材料方向后，西侧为 7、7、3");
          select("probeComponents", 1);
          expect(1, "7, 7, 3");
          expect(4, "70, 70, 30");
          write();
          mark("全部主值。按最大、中间和最小排序，追加到同一报告");
          select("probeComponents", 2);
          expect(1, "8, 6, 3");
          expect(4, "80, 60, 30");
          write();
          mark("只显示西侧 41。仅对显示的单元求平均时，119 的贡献来自 41");
          field("C:PRESS");
          action("actionCreateDisplayGroup");
          kind("单元");
          auto owner = qobject_cast<QComboBox *>(get("resultGroupInstance"));
          select("resultGroupInstance", owner->findText("West-1"));
          input("resultGroupLabels", "41");
          op(0);
          button("resultGroupDismiss");
          expect(1, "10.5");
          options(true, false, 100, false, true);
          expect(1, "10.75");
          expect(4, "—");
          write();
          mark("全部显示，恢复跨单元平均。确认退出并核对源文件未改动");
          button("groupAll");
          expect(1, "10.5");
          QTimer::singleShot(300, this, [] {
            if (auto q = qobject_cast<QMessageBox *>(
                    QApplication::activeModalWidget()))
              q->button(QMessageBox::Yes)->click();
          });
          button("probeCancel");
          wait(440);
          check(!findChild<QDialog *>("elementProbe") &&
                    fileText(fixture) == fileText(path),
                "exit");
          checkMcpFrame();
          qInfo(
              "E06AY PASS node hover, coordinates, repeated labels, orphan, "
              "regions, thresholds, tensors, displayed elements, report, MCP");
          qInfo("cae_ui_e06_node_probe PASS");
          return;
        }
        if (scenario == 93) {
          auto stress = [&] {
            temperature();
            int i = primary->findData("C:S11");
            check(i >= 0, "S11");
            primary->setCurrentIndex(i);
            primary->activated(i);
            action("contourUndeformed");
          };
          auto look = [&](VtkViewer *v, double z) {
            auto c = v->renderer_->GetActiveCamera();
            c->SetPosition(2.15, .5, z);
            c->SetFocalPoint(2.15, .5, 0);
            c->SetViewUp(0, 1, 0);
            c->ParallelProjectionOn();
            auto size = v->render_window_->GetSize();
            c->SetParallelScale(std::max(1.65, 2.6 * size[1] / size[0]));
            v->renderer_->ResetCameraClippingRange();
            v->render_window_->Render();
            wait(400);
          };
          QFile trace(dir + "/plies.csv");
          check(trace.open(QIODevice::WriteOnly), "ply trace");
          QTextStream csv(&trace);
          csv << "stage,db,frame,west,east,legend\n";
          auto sample = [&](QString stage, double west, double east,
                            QString label, VtkViewer *target = nullptr) {
            auto view = target ? target : viewer_;
            view->render_window_->Render();
            wait(530);
            auto m = view->mapper_;
            auto a = m->GetInput()->GetCellData()->GetArray(m->GetArrayName());
            auto legend = QString::fromUtf8(view->scalar_bar_->GetTitle())
                              .replace("\n", "|");
            check(a && m->GetScalarVisibility() && a->GetNumberOfTuples() == 2,
                  stage + " data");
            auto db = view->current_file() == cached ? "A" : "B";
            csv << stage << ',' << db << ',' << view->current_time_step_index()
                << ',' << a->GetTuple1(0) << ',' << a->GetTuple1(1) << ','
                << legend << '\n';
            csv.flush();
            check(a->GetTuple1(0) == west &&
                      (a->GetTuple1(1) == east ||
                       (std::isnan(east) && std::isnan(a->GetTuple1(1)))) &&
                      legend.contains(label),
                  stage + " " + legend +
                      QString(" %1 %2")
                          .arg(a->GetTuple1(0))
                          .arg(a->GetTuple1(1)));
          };
          auto radio = [&](QString id) {
            auto b = get(id);
            click(b, {8, b->height() / 2});
          };
          auto location = [&](int i) {
            radio("plyLocation" + QString::number(i));
          };
          auto filter = [&](QString text, int before, int after) {
            auto list = qobject_cast<QListWidget *>(get("sectionPlies"));
            input("plyFilter", text);
            check(list->count() == before, "before enter");
            auto edit = get("plyFilter");
            for (auto type : {QEvent::KeyPress, QEvent::KeyRelease}) {
              QKeyEvent e(type, Qt::Key_Return, Qt::NoModifier);
              QApplication::sendEvent(edit, &e);
            }
            wait(650);
            check(list->isVisible() && list->count() == after, "after enter");
          };
          auto savePoints = [&](QString name) {
            check(QFile::copy(QFileInfo(viewer_->current_file())
                                  .dir()
                                  .filePath("fields.sections"),
                              dir + "/" + name + ".sections"),
                  "sidecar " + name);
          };
          mark("切到 Load 步 0.5 帧，绘制 S11 云图。进入结果 → 截面点 → 铺层");
          stress();
          look(viewer_, 8);
          savePoints("odb");
          sample("initial", 101, 112, "SNEG");
          action("resultSectionPoints");
          radio("sectionByPly");
          mark("输入不存在的名称并回车。列表为空时，应用和确定均不可用");
          filter("Missing*", 2, 0);
          check(!get("sectionApply")->isEnabled() &&
                    !get("sectionOK")->isEnabled(),
                "empty filter");
          mark("用通配符筛选 Skin-X，选择最底部。两个区域分别读取 1 和 2 号点");
          filter("Sk?n-*", 0, 1);
          chooseList("sectionPlies", "Skin-X");
          location(0);
          button("sectionApply");
          sample("lowest", 101, 112, "Skin-X|Bottom");
          mark("选择中间。左侧三个可用点取 3 号，右侧只有两个，取上面的 8 号");
          location(1);
          button("sectionApply");
          sample("middle", 103, 118, "Skin-X|Middle");
          mark("改为最顶部并应用。再选最底部后取消，保留刚应用的顶部");
          location(2);
          button("sectionApply");
          sample("highest", 105, 118, "Skin-X|Top");
          location(0);
          button("sectionCancel");
          sample("cancel", 105, 118, "Skin-X|Top");
          mark(
              "重新打开，选择最顶部和最底部。常规壳正面显示上层，翻面显示下层");
          action("resultSectionPoints");
          location(3);
          button("sectionOK");
          sample("front", 105, 118, "Skin-X|Top / Bottom");
          look(viewer_, -8);
          sample("back", 101, 112, "Skin-X|Top / Bottom");
          mark("切回中间并绘制材料方向。核对两处积分点的局部方向");
          action("resultSectionPoints");
          location(1);
          button("sectionOK");
          look(viewer_, 8);
          action("materialUndeformed");
          shellAxes("middle", 3, 8);
          action("contourUndeformed");
          mark("Release 首帧缺少顶点。右侧只剩 2 号，返回 Load 后恢复 8 号");
          viewer_->set_time_step_index(3);
          sample("sparse", 303, 312, "Skin-X|Middle");
          viewer_->set_time_step_index(1);
          sample("restore", 103, 118, "Skin-X|Middle");
          mark("新建第二视口，打开另一个模拟库。两库有同名铺层，截面类别和点号"
               "不同");
          auto second = root + "/../docs/p0-e06aw/linked.odb.mock.json";
          check(QFile::copy(second, dir + "/Linked.odb"), "second file");
          action("viewportCreate");
          open("Linked.odb");
          stress();
          savePoints("linked");
          check(QFile::copy(viewer_->current_file(), dir + "/linked.e"),
                "second cache");
          action("selectViewport1");
          auto peer = findChild<VtkViewer *>("caePeerViewer");
          check(peer && peer->isVisible() && viewer_->current_file() == cached,
                "linked viewer");
          for (auto v : {viewer_, peer})
            look(v, 8);
          sample("duplicate", 103, 118, "Skin-X|Middle");
          sample("peerInitial", 106, 121, "SNEG", peer);
          mark("联动视口管理器 → 全部取消。只启用截面点，保持场输出独立");
          auto links = [&](bool enabled) {
            action("linkManager");
            if (!qobject_cast<QCheckBox *>(get("linkEnabled"))->isChecked())
              radio("linkEnabled");
            button("linkNone");
            if (enabled)
              radio("linkSectionPoints");
            check(!qobject_cast<QCheckBox *>(get("linkField"))->isChecked(),
                  "field independent");
            button("linkOK");
          };
          links(true);
          mark("勾选仅显示共有铺层，列表只剩 Skin-X。两个视口分别解析中间点");
          action("resultSectionPoints");
          radio("plyCommon");
          check(qobject_cast<QListWidget *>(get("sectionPlies"))->count() == 1,
                "intersection");
          chooseList("sectionPlies", "Skin-X");
          button("sectionApply");
          sample("common", 103, 118, "Skin-X|Middle");
          sample("commonPeer", 109, 121, "Skin-X|Middle", peer);
          mark("取消共有筛选，改选左库独有的 Core-A。右库保留原选择");
          radio("plyCommon");
          chooseList("sectionPlies", "Core-A");
          button("sectionApply");
          sample("unique", 107, NAN, "Core-A|Middle");
          sample("skip", 109, 121, "Skin-X|Middle", peer);
          mark("按类别改选底部。右库没有相同类别，继续保留原值");
          radio("sectionByCategory");
          radio("sectionMode0");
          button("sectionApply");
          sample("category", 101, 112, "SNEG");
          sample("skipCategory", 109, 121, "Skin-X|Middle", peer);
          mark("重新按铺层联动最底部。右库用本库的 6 和 11 号点");
          radio("sectionByPly");
          chooseList("sectionPlies", "Skin-X");
          location(0);
          button("sectionOK");
          sample("lower", 101, 112, "Skin-X|Bottom");
          sample("lowerPeer", 106, 121, "Skin-X|Bottom", peer);
          mark("关闭截面点联动。左库改选最顶部，右库仍取最底部");
          links(false);
          action("resultSectionPoints");
          location(2);
          button("sectionOK");
          sample("local", 105, 118, "Skin-X|Top");
          sample("isolated", 106, 121, "Skin-X|Bottom", peer);
          mark("在两个视口间来回切换，分别核对图例、点值和只读源文件");
          action("selectViewport2");
          sample("swap", 106, 121, "Skin-X|Bottom");
          action("selectViewport1");
          sample("return", 105, 118, "Skin-X|Top");
          check(fileText(path) == fileText(fixture) &&
                    fileText(second) == fileText(dir + "/Linked.odb"),
                "read only");
          checkMcpFrame();
          qInfo("E06AW PASS named plies, location, filter, axes, frame, linked "
                "viewports and MCP");
          qInfo("cae_ui_e06_plies PASS");
          return;
        }
        if (scenario == 92 || scenario == 94) {
          mark("切到 Load 步 0.5 帧。使用两个同号 S4 单元，左侧三层、右侧两层");
          temperature();
          auto chooseField = [&](QString field) {
            int i = primary->findData("C:" + field);
            check(i >= 0, "component " + field);
            primary->setCurrentIndex(i);
            primary->activated(i);
            wait(450);
          };
          chooseField("S11");
          action("contourUndeformed");
          auto camera = viewer_->renderer_->GetActiveCamera();
          camera->SetPosition(2.15, .5, 8);
          camera->SetFocalPoint(2.15, .5, 0.);
          camera->SetViewUp(0., 1., 0.);
          camera->ParallelProjectionOn();
          camera->SetParallelScale(1.65);
          viewer_->renderer_->ResetCameraClippingRange();
          viewer_->render_window_->Render();
          auto folder = QFileInfo(cached).dir();
          auto meta = QJsonDocument::fromJson(
                          fileText(folder.filePath("report.json")).toUtf8())
                          .object()["elements"]
                          .toObject();
          auto section = meta["sections"].toObject()["Head"].toObject();
          for (auto owner : {"West-1", "East-1"})
            check(section[owner].toArray().at(0).toInt() == 31,
                  "section assignment");
          check(meta["section_points"]
                        .toObject()["categories"]
                        .toArray()
                        .size() == 2,
                "categories");
          for (auto suffix : {"sections", "envelope"}) {
            QString file = QString("fields.") + suffix;
            check(QFile::copy(folder.filePath(file), dir + "/odb." + suffix),
                  file);
          }
          if (scenario == 94) {
            auto renderer = viewer_->renderer_;
            auto widget = viewer_->vtk_widget_;
            camera->SetFocalPoint(.35, .5, 0.);
            camera->SetPosition(.35, .5, 8);
            auto size = viewer_->render_window_->GetSize();
            camera->SetParallelScale(8.6 * size[1] / size[0]);
            renderer->ResetCameraClippingRange();
            viewer_->render_window_->Render();
            auto project = [&](double x) {
              renderer->SetWorldPoint(x, .5, 0., 1.);
              renderer->WorldToDisplay();
              auto p = renderer->GetDisplayPoint();
              auto s = viewer_->render_window_->GetSize();
              QPoint pt(qRound(p[0] * widget->width() / s[0]),
                        widget->height() - 1 -
                            qRound(p[1] * widget->height() / s[1]));
              check(widget->rect().contains(pt), "probe projection");
              return pt;
            };
            auto move = [&](double x) {
              auto pt = project(x);
              auto global = widget->mapToGlobal(pt);
              pointer = mapFromGlobal(global);
              QMouseEvent ev(QEvent::MouseMove, pt, global, Qt::NoButton,
                             Qt::NoButton, Qt::NoModifier);
              QApplication::sendEvent(widget, &ev);
              wait(670);
            };
            auto mode = [&](int i) {
              action("resultSectionPoints");
              auto b = get("sectionMode" + QString::number(i));
              click(b, {8, b->height() / 2});
              button("sectionOK");
              wait(510);
            };
            mark("同时显示顶部和底部，正面是顶部云图。工具 → 查询 → 探查值");
            mode(2);
            action("probeValuesAction");
            button("queryProbeValues");
            auto t = qobject_cast<QTableWidget *>(get("probeTable"));
            auto text = [&](int row, int col) {
              check(t->item(row, col), "probe cell");
              return t->item(row, col)->text();
            };
            auto context = [&](QString command) {
              auto pt = t->visualItemRect(t->item(1, 1)).center();
              QContextMenuEvent e(QContextMenuEvent::Mouse, pt,
                                  t->viewport()->mapToGlobal(pt));
              QApplication::sendEvent(t->viewport(), &e);
              wait(430);
              auto menu =
                  qobject_cast<QMenu *>(QApplication::activePopupWidget());
              auto item = menu ? menu->findChild<QAction *>(command) : nullptr;
              check(item && item->isEnabled(), "menu " + command);
              item->trigger();
              menu->close();
              wait(480);
            };
            auto write = [&] {
              button("probeWrite");
              check(qobject_cast<QCheckBox *>(get("probeAppend"))->isChecked(),
                    "append default");
              input("probeReportFile", dir + "/probe.rpt");
              button("probeReportOK");
              wait(650);
            };
            auto expect = [&](int row, QString instance, int layer,
                              QString value) {
              wait(510);
              auto expected = QString::number(layer);
              check(
                  text(row, 1) == instance && text(row, 2) == "31" &&
                      text(row, 4) == expected && text(row, 7) == value,
                  QString("row %1 %2 %3 %4 %5")
                      .arg(row)
                      .arg(
                          text(row, 1), text(row, 4), text(row, 7),
                          qobject_cast<QLabel *>(get("probeMessage"))->text()));
            };
            mark("悬停左侧 31 "
                 "号单元。预览行按底部取四个积分点，不按正面颜色取值");
            move(1.);
            expect(0, "West-1", 1, "-10.4\n9.6\n-10.4\n9.6");
            check(t->rowCount() == 1 && text(0, 5) == "Skin-A" &&
                      text(0, 6) == "1\n2\n3\n4" &&
                      text(0, 3) == "101, 102, 103, 104",
                  "hover data");
            mark(
                "左键保留。移到右侧同号单元，只有动态行变化。点击表头切换预览");
            click(widget, project(1.));
            move(3.3);
            expect(1, "West-1", 1, "-10.4\n9.6\n-10.4\n9.6");
            expect(0, "East-1", 2, "-9\n-7\n-9\n-7");
            auto header = t->horizontalHeader();
            click(header->viewport(), {header->sectionViewportPosition(5) + 10,
                                       header->height() / 2});
            check(qobject_cast<QLabel *>(get("probeReadout"))
                      ->text()
                      .contains("Skin-A"),
                  "top row " +
                      qobject_cast<QLabel *>(get("probeReadout"))->text());
            mark("右键创建只含左侧单元的显示组 "
                 "WestProbe。再按实例键入右侧单元标签");
            context("probeCreateGroup");
            name("WestProbe");
            select("probeMethod", 1);
            auto box = qobject_cast<QComboBox *>(get("probeInstance"));
            select("probeInstance", box->findText("East-1"));
            auto enter = [&](QString value) {
              input("probeLabels", value);
              QKeyEvent key(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
              QApplication::sendEvent(get("probeLabels"), &key);
              wait(560);
            };
            enter("31, 999");
            check(t->rowCount() == 2 &&
                      qobject_cast<QLabel *>(get("probeMessage"))
                          ->text()
                          .contains("999"),
                  "invalid list atomic");
            enter("31");
            expect(2, "East-1", 2, "-9\n-7\n-9\n-7");
            mark("勾选标注全部，两个 31 号分别显示实例名和积分点值");
            auto countActors = [&] {
              auto actors = renderer->GetViewProps();
              actors->InitTraversal();
              int n = 0;
              while (auto actor = actors->GetNextProp())
                if (auto label = vtkBillboardTextActor3D::SafeDownCast(actor))
                  if (QString::fromUtf8(label->GetInput()).contains(" / 31"))
                    ++n;
              return n;
            };
            auto all = get("probeAnnotateAll");
            click(all, {8, all->height() / 2});
            check(countActors() == 2, "annotations");
            wait(750);
            mark(
                "隐藏连接关系列，写入文件。报告仍包含节点编号，每个积分点一条");
            context("probeColumn3");
            check(t->isColumnHidden(3), "column");
            write();
            auto first = fileText(dir + "/probe.rpt");
            check(first.contains("101, 102, 103, 104") &&
                      first.count("West-1\t31") == 4 &&
                      first.count("East-1\t31") == 4,
                  "report ip");
            mark("只选顶部，改为形心。左侧 4，右侧 3。查看全部直接分量和主值");
            mode(1);
            select("probePosition", 1);
            expect(1, "West-1", 5, "4");
            expect(2, "East-1", 8, "3");
            select("probeComponents", 1);
            expect(1, "West-1", 5, "4, -4, 0");
            write();
            select("probeComponents", 2);
            check(std::abs(text(1, 7).section(',', 0, 0).toDouble() -
                           std::sqrt(20.)) < 1e-8,
                  "principal " + text(1, 7));
            write();
            mark(
                "切换单元节点位置。按原始节点号逐项显示外推值，追加到同一报告");
            select("probeComponents", 0);
            select("probePosition", 2);
            check(text(1, 6) == "101\n102\n103\n104" &&
                      text(1, 7).split('\n').size() == 4,
                  "element nodal");
            write();
            mark("Release 末帧无单元节点输出，清除旧值。回到 Load 帧恢复");
            viewer_->set_time_step_index(4);
            wait(850);
            check(text(1, 7) == "—" && text(2, 7) == "—",
                  "missing frame " + text(1, 7));
            viewer_->set_time_step_index(1);
            wait(700);
            check(text(1, 6) == "101\n102\n103\n104", "restore frame");
            click(all, {8, all->height() / 2});
            check(countActors() == 0, "remove marks");
            mark("选择 WestProbe 显示组替换存储行。形心只剩 West-1 的 31 号");
            select("probeMethod", 2);
            auto groups = qobject_cast<QComboBox *>(get("probeGroups"));
            int idx = groups->findText("WestProbe");
            check(idx >= 0, "saved group");
            groups->setCurrentIndex(idx);
            groups->activated(idx);
            select("probePosition", 1);
            check(t->rowCount() == 2, "replace");
            expect(1, "West-1", 5, "4");
            mark("改用铺层 Web。形心值变为 −10，核对铺层名并追加报告");
            action("resultSectionPoints");
            auto ply = get("sectionByPly");
            click(ply, {8, ply->height() / 2});
            chooseList("sectionPlies", "Web");
            button("sectionOK");
            expect(1, "West-1", 3, "-10");
            check(text(1, 5) == "Web", "named ply");
            write();
            mark("取消探查时先保留表格，再清空。中键退出，确认标注已撤下");
            QTimer::singleShot(300, this, [&] {
              if (auto q = qobject_cast<QMessageBox *>(
                      QApplication::activeModalWidget()))
                q->button(QMessageBox::No)->click();
            });
            button("probeCancel");
            check(t->isVisible() && t->rowCount() == 2, "retain");
            context("probeClear");
            check(t->rowCount() == 1, "clear");
            auto pt = project(1.);
            for (auto type :
                 {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
              QMouseEvent e(type, pt, widget->mapToGlobal(pt), Qt::MiddleButton,
                            Qt::NoButton, Qt::NoModifier);
              QApplication::sendEvent(widget, &e);
            }
            wait(440);
            check(!findChild<QDialog *>("elementProbe") && countActors() == 0 &&
                      fileText(fixture) == fileText(path),
                  "exit clean");
            checkMcpFrame();
            qInfo("E06AX PASS cursor, instances, section point, components, "
                  "positions, report, display group, annotations, MCP");
            qInfo("cae_ui_e06_element_probe PASS");
            return;
          }
          QFile trace(dir + "/critical.csv");
          check(trace.open(QIODevice::WriteOnly), "critical trace");
          QTextStream csv(&trace);
          csv.setRealNumberPrecision(16);
          csv << "stage,frame,field,block,layer,location,value,min,max,label,"
                 "colour,legend\n";
          auto sample = [&](QString name, int left, int right, int labels = 0,
                            bool color = false) {
            wait(540);
            auto mapper = viewer_->mapper_;
            auto grid = mapper->GetInput();
            auto cd = grid->GetCellData();
            auto ids = cd->GetArray("__gmp_section_critical");
            auto field = primary->currentData().toString().mid(2);
            auto a = cd->GetArray(field.toUtf8().constData());
            auto bar = viewer_->scalar_bar_;
            auto legend = QString::fromUtf8(bar->GetTitle()).replace("\n", "|");
            check(a && a->GetNumberOfTuples() == 2 &&
                      mapper->GetScalarVisibility() && bar->GetVisibility(),
                  name + " data");
            check((left < 0) == !ids, name + " identifiers");
            check(color == bool(mapper->GetLookupTable()->GetIndexedLookup()) &&
                      (!color || legend == "Ply"),
                  name + " colour " + legend);
            if (color && bar->GetPosition()[0] > .5) {
              auto room = (1. - bar->GetPosition()[0] - bar->GetWidth()) *
                          viewer_->renderer_->GetSize()[0];
              check(room >= 55. * viewer_->devicePixelRatioF(),
                    name + " categorical legend clipped");
            }
            QStringList names = {"", ""};
            int count = 0;
            auto actors = viewer_->renderer_->GetViewProps();
            actors->InitTraversal();
            while (auto prop = actors->GetNextProp()) {
              auto text = vtkBillboardTextActor3D::SafeDownCast(prop);
              if (!text || !text->GetVisibility())
                continue;
              QString title = QString::fromUtf8(text->GetInput());
              if (title == "Web" || title.startsWith("Skin-")) {
                ++count;
                names[text->GetPosition()[0] > 2 ? 1 : 0] = title;
              }
            }
            check(count == labels,
                  name + " ply labels " + QString::number(count));
            for (int i = 0; i < 2; ++i) {
              int layer = ids ? int(ids->GetComponent(i, 0)) : -1;
              auto value = a->GetTuple1(i);
              QString colour;
              if (color) {
                auto lut = mapper->GetLookupTable();
                auto code = cd->GetArray(mapper->GetArrayName())->GetTuple1(i);
                auto index = lut->GetAnnotatedValueIndex(vtkVariant(code));
                check(index >= 0, "annotated ply");
                colour = QString::fromStdString(lut->GetAnnotation(index));
              }
              csv << name << ',' << viewer_->current_time_step_index() << ','
                  << field << ',' << i + 1 << ',' << layer << ','
                  << (ids ? int(ids->GetComponent(i, 1)) : -1) << ',' << value
                  << ',' << mapper->GetScalarRange()[0] << ','
                  << mapper->GetScalarRange()[1] << ',' << names[i] << ','
                  << colour << ',' << legend << '\n';
              csv.flush();
              check(layer == (i == 0 ? left : right) &&
                        ((layer == 0) == std::isnan(value)),
                    name +
                        QString(" layer %1 value %2 ").arg(layer).arg(value) +
                        legend);
            }
          };
          auto toggle = [&](QString key) {
            auto b = get(key);
            click(b, {8, b->height() / 2});
          };
          auto apply = [&](int criterion, int position) {
            select("sectionCriterion", criterion);
            select("sectionPosition", position);
            button("sectionApply");
          };
          mark("结果 → 截面点 → 类别 → 包络。核对判据和位置的默认选项");
          action("resultSectionPoints");
          toggle("sectionMode3");
          check(qobject_cast<QComboBox *>(get("sectionCriterion"))
                            ->currentIndex() == 0 &&
                    qobject_cast<QComboBox *>(get("sectionPosition"))
                            ->currentIndex() == 0,
                "defaults");
          wait(800);
          mark(
              "按积分点取绝对值最大。左侧选上层 11，右侧选下层 −9，保留原符号");
          apply(0, 0);
          sample("ipAbs", 3, 4);
          mark("位置改为形心。左侧临界层改为中间层，S11 为 −10");
          apply(0, 1);
          sample("centreAbs", 2, 4);
          mark("位置改为单元节点。逐节点比较外推结果，左侧下层绝对值最大");
          apply(0, 2);
          sample("nodeAbs", 1, 5);
          mark("改为最大值。先看单元节点，再核对形心的正向极值");
          apply(1, 2);
          sample("nodeMax", 1, 5);
          apply(1, 1);
          sample("centreMax", 3, 5);
          mark("最大值与最小值分别按积分点判定，两侧临界铺层随判据切换");
          apply(1, 0);
          sample("ipMax", 3, 5);
          apply(2, 0);
          sample("ipMin", 1, 4);
          mark("按形心、单元节点取最小值。改变选项后取消，保留最后一次应用");
          apply(2, 1);
          sample("centreMin", 2, 4);
          apply(2, 2);
          sample("nodeMin", 1, 4);
          select("sectionCriterion", 0);
          button("sectionCancel");
          sample("cancel", 1, 4);
          mark("切换到 S22。应力符号相反，逐单元按新分量重算临界位置");
          chooseField("S22");
          sample("component", 1, 5);
          chooseField("S11");
          mark("重开对话框，按形心取绝对值最大并确定。临界层为 Web 和 Skin-A");
          action("resultSectionPoints");
          check(qobject_cast<QComboBox *>(get("sectionCriterion"))
                        ->currentIndex() == 2,
                "reopen");
          select("sectionCriterion", 0);
          select("sectionPosition", 1);
          button("sectionOK");
          sample("reopen", 2, 4);
          mark("绘图 → 材料方向。各单元四个积分点都采用本单元临界层的方向");
          action("materialUndeformed");
          wait(680);
          auto actors = viewer_->renderer_->GetActors();
          actors->InitTraversal();
          QSet<int> points;
          while (auto actor = actors->GetNextActor()) {
            auto glyph = vtkGlyph3DMapper::SafeDownCast(actor->GetMapper());
            if (!glyph || !actor->GetVisibility())
              continue;
            auto grid =
                vtkDataSet::SafeDownCast(glyph->GetInputDataObject(0, 0));
            auto pd = grid->GetPointData();
            auto dirs = pd->GetArray("MaterialDirection");
            if (!dirs)
              continue;
            auto ids = pd->GetArray("MaterialPoint");
            for (vtkIdType k = 0; k < grid->GetNumberOfPoints(); ++k) {
              if (pd->GetArray("MaterialAxis")->GetTuple1(k) != 1)
                continue;
              int block = int(ids->GetComponent(k, 0)),
                  ip = int(ids->GetComponent(k, 2));
              check((block == 1 || block == 2) && ip >= 1 && ip <= 4,
                    "critical IP");
              double angle = qDegreesToRadians(block == 1 ? 31. : 21.);
              check(std::abs(dirs->GetComponent(k, 0) - std::cos(angle)) <
                            1e-6 &&
                        std::abs(dirs->GetComponent(k, 1) - std::sin(angle)) <
                            1e-6,
                    "critical material orientation");
              points.insert(10 * block + ip);
            }
          }
          check(points.size() == 8, "critical material points");
          action("contourUndeformed");
          mark("选项 → 云图 → 其他。显示符合判据的铺层标签，场值仍用于着色");
          action("contourOptionsAction");
          toggle("criticalPlyLabels");
          button("plyApply");
          sample("labels", 2, 4, 2);
          mark("按临界铺层着色，图例改为铺层名称。取消未应用的标签修改");
          toggle("criticalPlyColors");
          button("plyApply");
          sample("colour", 2, 4, 2, true);
          toggle("criticalPlyLabels");
          button("plyCancel");
          sample("plyCancel", 2, 4, 2, true);
          mark("前进到反向加载帧。按形心取最大值，查看两侧铺层名称与色标");
          viewer_->set_time_step_index(2);
          action("resultSectionPoints");
          apply(1, 1);
          sample("reverse", 2, 4, 2, true);
          mark("切至 Release 首帧，顶层缺失时只在仍有数据的铺层中选取");
          viewer_->set_time_step_index(3);
          sample("partial", 1, 4, 2, true);
          button("sectionOK");
          mark("恢复按场值着色。末帧缺少节点外推值时清除旧值及标签");
          action("contourOptionsAction");
          toggle("criticalPlyColors");
          button("plyOK");
          action("resultSectionPoints");
          apply(1, 2);
          button("sectionOK");
          viewer_->set_time_step_index(4);
          sample("missing", 0, 0);
          mark("返回 Load 步。恢复外推临界值和铺层标签，改选底部后退出包络");
          viewer_->set_time_step_index(1);
          sample("restore", 1, 5, 2);
          action("resultSectionPoints");
          toggle("sectionMode0");
          button("sectionOK");
          sample("bottom", -1, -1);
          check(fileText(path) == fileText(fixture), "read only");
          checkMcpFrame();
          qInfo("E06AV PASS signed envelope, three criteria and positions, "
                "component, ply colours and labels, frame recovery, "
                "assignments, MCP");
          qInfo("cae_ui_e06_envelope PASS");
          return;
        }
        if (scenario == 91) {
          mark("选择壳单元应力 S11，切至 Load 步 0.5。两类壳均从 SNEG 取值");
          temperature();
          auto primaryIndex = primary->findData("C:S11");
          check(primaryIndex >= 0, "S11");
          primary->setCurrentIndex(primaryIndex);
          primary->activated(primaryIndex);
          action("contourUndeformed");
          auto camera = viewer_->renderer_->GetActiveCamera();
          auto look = [&](double z) {
            camera->SetPosition(2.15, .5, z);
            camera->SetFocalPoint(2.15, .5, 0.);
            camera->SetViewUp(0., 1., 0.);
            camera->ParallelProjectionOn();
            camera->SetParallelScale(1.65);
            viewer_->renderer_->ResetCameraClippingRange();
            viewer_->render_window_->Render();
            wait(450);
          };
          look(8);
          for (auto suffix : {"sections", "orient"}) {
            QString file = QString("fields.") + suffix;
            check(QFile::copy(QFileInfo(cached).dir().filePath(file),
                              dir + "/odb." + suffix),
                  file);
          }
          QFile trace(dir + "/sections.csv");
          check(trace.open(QIODevice::WriteOnly), "section trace");
          QTextStream csv(&trace);
          csv.setRealNumberPrecision(15);
          csv << "stage,frame,side,west,east,min,max,legend\n";
          auto sample = [&](QString stage, double west, double east,
                            QString location) {
            wait(520);
            auto mapper = viewer_->mapper_;
            auto grid = mapper->GetInput();
            auto a = grid->GetCellData()->GetArray(mapper->GetArrayName());
            auto legend = QString::fromUtf8(viewer_->scalar_bar_->GetTitle());
            check(a && a->GetNumberOfTuples() == 2 &&
                      mapper->GetScalarVisibility(),
                  stage + " data " + mapper->GetArrayName());
            auto range = mapper->GetScalarRange();
            csv << stage << ',' << viewer_->current_time_step_index() << ','
                << (camera->GetPosition()[2] > 0 ? "front" : "back") << ','
                << a->GetTuple1(0) << ',' << a->GetTuple1(1) << ',' << range[0]
                << ',' << range[1] << ',' << QString(legend).replace("\n", "|")
                << '\n';
            csv.flush();
            auto same = [](double a, double b) {
              return a == b || (std::isnan(a) && std::isnan(b));
            };
            check(same(a->GetTuple1(0), west) && same(a->GetTuple1(1), east) &&
                      legend.contains(location),
                  stage + " " + legend +
                      QString(" %1 %2")
                          .arg(a->GetTuple1(0))
                          .arg(a->GetTuple1(1)));
          };
          sample("default", 101, 112, "SNEG");
          auto mode = [&](int n) {
            auto b = get("sectionMode" + QString::number(n));
            click(b, {8, b->height() / 2});
          };
          auto categories = [&] {
            return qobject_cast<QTableWidget *>(get("sectionCategories"));
          };
          auto choose = [&](int row, int col) {
            auto t = categories();
            click(t->viewport(), t->visualItemRect(t->item(row, col)).center());
          };
          mark("结果 → 截面点。按类别显示底部、顶部位置及当前可用截面点");
          action("resultSectionPoints");
          auto list = qobject_cast<QListWidget *>(get("sectionAvailable"));
          auto t = categories();
          check(t->rowCount() == 2 && list->count() == 3 &&
                    !t->item(0, 2)->flags().testFlag(Qt::ItemIsEnabled),
                "initial points");
          wait(900);
          mark("同时选择两个类别的底部。交集只有 SNEG 和 "
               "SPOS，芯层仅在第一类可选");
          t->setRangeSelected(QTableWidgetSelectionRange(0, 1, 1, 1), true);
          check(list->count() == 2 && list->item(1)->text() == "SPOS",
                "common points");
          wait(850);
          mark("单选第一类底部，改用芯层并应用。另一实例仍取底面");
          choose(0, 1);
          chooseList("sectionAvailable", "Ply-Core");
          button("sectionApply");
          sample("core", 103, 112, "Ply-Core");
          mark("改选顶部但不应用。取消关闭，保留上一次应用的芯层");
          mode(1);
          wait(630);
          button("sectionCancel");
          sample("cancel", 103, 112, "Ply-Core");
          mark("重新进入，选择顶部并确定。图例分别标明两个实例的截面点编号");
          action("resultSectionPoints");
          mode(1);
          button("sectionOK");
          sample("upper", 105, 118, "SPOS");
          mark("绘图 → 材料方向。在两个壳积分点上检查顶部局部坐标轴");
          action("materialUndeformed");
          shellAxes("upper", 5, 8);
          mark("选择顶部和底部。材料方向按底部绘制，第一类取芯层，第二类取 "
               "SNEG");
          action("resultSectionPoints");
          mode(2);
          button("sectionOK");
          shellAxes("both", 3, 2);
          mark("返回未变形云图，正面显示顶部。两面共享同一色标范围");
          action("contourUndeformed");
          look(8);
          sample("front", 105, 118, "Ply-Core");
          mark("翻转视角。常规壳背面显示芯层与底面，颜色和读数随面改变");
          look(-8);
          sample("back", 103, 112, "SPOS");
          mark("切至 Load 末帧并转回正面，检查两面的截面点与帧同步");
          viewer_->set_time_step_index(2);
          sample("nextBack", 203, 212, "SNEG");
          look(8);
          sample("nextFront", 205, 218, "SPOS");
          mark("Release 首帧没有顶部数据。正面清除旧值，背面仍可读取");
          viewer_->set_time_step_index(3);
          sample("absent", NAN, NAN, "SPOS");
          look(-8);
          sample("retained", 303, 312, "Ply-Core");
          mark("仅选顶部，图例提示无数据。返回 Load 后两类顶部都恢复");
          action("resultSectionPoints");
          mode(1);
          button("sectionOK");
          sample("empty", NAN, NAN, "No data");
          viewer_->set_time_step_index(1);
          sample("restored", 105, 118, "SPOS");
          mark("多选两类顶部位置，统一改用 SNEG。两类分别匹配各自的底面编号");
          action("resultSectionPoints");
          categories()->setRangeSelected(QTableWidgetSelectionRange(0, 2, 1, 2),
                                         true);
          chooseList("sectionAvailable", "SNEG");
          button("sectionOK");
          sample("common", 101, 112, "SNEG");
          check(fileText(path) == fileText(fixture), "read only");
          checkMcpFrame();
          qInfo("E06AU PASS categories, intersection, centroid values, camera, "
                "layers, missing frame, axes, MCP");
          qInfo("cae_ui_e06_section_points PASS");
          return;
        }
        if (scenario == 90) {
          mark("Load 步 0.5。加载两个实例，八个六面体单元共 36 "
               "个积分点。保留节点位移 U");
          temperature();
          viewer_->deform_scale_->setValue(1);
          auto menu = findChild<QMenu *>("materialPlotMenu");
          auto options = findChild<QAction *>("materialOptionsAction");
          check(menu && menu->actions().size() == 3 && options &&
                    findChild<QMenu *>("xyOptionsRoot")
                        ->actions()
                        .contains(options),
                "material menus");
          check(QFile::copy(QFileInfo(cached).dir().filePath("fields.orient"),
                            dir + "/odb.orient"),
                "IP directions");
          QFile trace(dir + "/triads.csv");
          check(trace.open(QIODevice::WriteOnly), "trace");
          QTextStream csv(&trace);
          csv.setRealNumberPrecision(16);
          csv << "stage,frame,block,row,ip,warped,axis,x,y,z,dx,dy,dz,r,g,b,"
                 "size\n";
          auto sample = [&](QString stage, int count, bool symbols = false) {
            wait(640);
            auto actors = viewer_->renderer_->GetActors();
            actors->InitTraversal();
            int n = 0, others = 0;
            while (auto actor = actors->GetNextActor()) {
              auto glyph = vtkGlyph3DMapper::SafeDownCast(actor->GetMapper());
              if (!glyph || !actor->GetVisibility())
                continue;
              auto grid =
                  vtkDataSet::SafeDownCast(glyph->GetInputDataObject(0, 0));
              auto pd = grid->GetPointData();
              auto dirs = pd->GetArray("MaterialDirection");
              if (!dirs) {
                if (pd->GetArray("SymbolDirection"))
                  ++others;
                continue;
              }
              check(!n && !actor->GetPickable(), stage + " duplicate layer");
              if (stage == "sparse") {
                auto camera = viewer_->renderer_->GetActiveCamera();
                double span = camera->GetParallelProjection()
                                  ? 2 * camera->GetParallelScale()
                                  : 2 * camera->GetDistance() *
                                        std::tan(qDegreesToRadians(
                                            .5 * camera->GetViewAngle()));
                check(std::abs(glyph->GetScaleFactor() / span - .08) < 1e-6,
                      "screen scale");
              }
              auto axes = pd->GetArray("MaterialAxis"),
                   ids = pd->GetArray("MaterialPoint");
              check(axes && ids && glyph->GetScalarVisibility(),
                    stage + " arrays");
              for (vtkIdType i = 0; i < grid->GetNumberOfPoints(); ++i) {
                ++n;
                csv << stage << ',' << viewer_->current_time_step_index();
                for (int j = 0; j < 4; ++j)
                  csv << ',' << ids->GetComponent(i, j);
                double a = axes->GetTuple1(i), rgb[3];
                glyph->GetLookupTable()->GetColor(a, rgb);
                csv << ',' << a;
                for (int j = 0; j < 3; ++j)
                  csv << ',' << grid->GetPoint(i)[j];
                for (int j = 0; j < 3; ++j)
                  csv << ',' << dirs->GetComponent(i, j);
                for (auto color : rgb)
                  csv << ',' << color;
                csv << ',' << glyph->GetScaleFactor() << '\n';
              }
            }
            csv.flush();
            check((count < 0 ? n > 0 && n < 216 : n == count) &&
                      others == int(symbols),
                  stage + QString(" axes %1 symbols %2").arg(n).arg(others));
          };
          auto toggle = [&](QString key) {
            auto b = get(key);
            click(b, {9, b->height() / 2});
          };
          auto slide = [&](QString key, int value) {
            qobject_cast<QSlider *>(get(key))->setValue(value);
            wait(310);
          };
          mark("选项 → 通用。降低不透明度，便于查看单元内部的积分点");
          action("commonPlotOptions");
          auto tabs = qobject_cast<QTabWidget *>(get("superTabs"))->tabBar();
          click(tabs, tabs->tabRect(2).center());
          if (!qobject_cast<QCheckBox *>(get("superTranslucent"))->isChecked())
            toggle("superTranslucent");
          slide("opacitySlider", 10);
          button("superOK");
          mark("绘图 → 材料方向 → 在未变形形状上。青、黄、红依次表示局部 "
               "1、2、3 轴");
          check(qobject_cast<QToolButton *>(get("materialPlotTool"))->menu() ==
                    menu,
                "material toolbar");
          menu->popup(viewer_->mapToGlobal(QPoint(40, 50)));
          wait(880);
          menu->hide();
          action("materialUndeformed");
          sample("original", 108);
          mark("选项 → 材料方向。关闭第 3 轴，选粗线和填充箭头，尺寸由 6 调至 "
               "8");
          action("materialOptionsAction");
          auto bar = qobject_cast<QSlider *>(get("materialSize"));
          check(bar->minimum() == 0 && bar->maximum() == 30 &&
                    bar->value() == 6,
                "size bounds");
          toggle("materialAxis3");
          select("materialWidth", 3);
          select("materialHead", 2);
          slide("materialSize", 8);
          mark("点击第 1 "
               "轴色块，选洋红色。应用后再试改尺寸，取消只放弃未应用的更改");
          button("materialAxis1Color");
          auto picker =
              qobject_cast<QColorDialog *>(get("materialAxis1Picker"));
          picker->setCurrentColor(Qt::magenta);
          wait(820);
          picker->accept();
          wait();
          button("materialApply");
          sample("apply", 72);
          slide("materialSize", 18);
          button("materialCancel");
          sample("cancel", 72);
          mark("在变形形状上绘制。一倍位移下，每个积分点按单元节点位移插值");
          action("materialDeformed");
          sample("deformed", 72);
          mark(
              "显示倍率调至两倍，再前进一帧。检查积分点位置和局部方向同时更新");
          viewer_->deform_scale_->setValue(2);
          sample("twice", 72);
          viewer_->set_time_step_index(2);
          sample("next", 72);
          mark("切至 Release "
               "首帧。东侧末单元缺少一个积分点，仅略过该单元，再返回完整帧");
          viewer_->set_time_step_index(3);
          sample("partial", 56);
          viewer_->set_time_step_index(1);
          sample("back", 72);
          mark("材料方向 → 在两种形状上。每个位置同时显示原形与变形后的方向");
          action("materialBoth");
          sample("both", 144);
          mark("恢复第 3 "
               "轴。切到屏幕尺寸，降低符号密度，三轴与两种形状成组保留");
          action("materialOptionsAction");
          toggle("materialAxis3");
          select("materialBasis", 1);
          slide("materialDensity", 40);
          button("materialOK");
          sample("sparse", -1);
          mark("恢复全部积分点，改用模型尺寸。通过显示组仅显示 "
               "West-1，检查同号单元");
          action("materialOptionsAction");
          select("materialBasis", 0);
          slide("materialDensity", 100);
          button("materialOK");
          action("actionCreateDisplayGroup");
          pick("West-1");
          op(0);
          button("resultGroupDismiss");
          sample("west", 108);
          mark("改选单元集 CENTRE。两侧各保留第 2、3 "
               "个单元，检查积分点编号和材料方向");
          action("actionCreateDisplayGroup");
          kind("单元");
          how("单元集");
          pick("CENTRE");
          op(0);
          button("resultGroupDismiss");
          sample("centre", 108);
          mark("恢复两个实例。首帧缺少方向时移除所有三轴，回到 0.5 帧自动恢复");
          button("groupAll");
          sample("all", 216);
          viewer_->set_time_step_index(0);
          sample("absent", 0);
          viewer_->set_time_step_index(1);
          sample("restored", 216);
          mark("允许多个绘图状态。叠加节点位移符号，再关闭材料方向，只保留位移"
               "箭头");
          action("plotMultiple");
          action("symbolDeformed");
          sample("combined", 216, true);
          action("materialBoth");
          sample("removed", 0, true);
          action("plotMultiple");
          action("contourUndeformed");
          sample("contour", 0);
          check(fileText(path) == fileText(fixture), "read only");
          checkMcpFrame();
          qInfo("E06AT PASS integration point triads, two shapes, styling, "
                "groups, frame recovery, overlay, MCP");
          qInfo("cae_ui_e06_material_axes PASS");
          return;
        }
        if (scenario == 81) {
          const auto second = root + "/../docs/p0-e06am/linked.odb.mock.json";
          check(QFile::copy(second, dir + "/Linked.odb"), "second sample");
          temperature();
          mark("视口一显示 West-1 和 East-1。新建视口二，改开另一份只读模拟库");
          action("viewportCreate");
          open("Linked.odb");
          temperature();
          check(viewer_->current_file() != cached &&
                    QFile::copy(viewer_->current_file(), dir + "/linked.e"),
                "second file");
          auto peer = [&] {
            auto arr = findChildren<VtkViewer *>("caePeerViewer");
            check(arr.size() == 1 && arr.first()->isVisible(), "linked peer");
            return arr.first();
          };
          auto toggle = [&](QString id, bool on) {
            auto box = qobject_cast<QCheckBox *>(get(id));
            check(box && box->isEnabled(), "toggle " + id);
            if (box->isChecked() != on)
              click(box, {9, box->height() / 2});
            check(box->isChecked() == on, "changed " + id);
          };
          auto visible = [&] {
            auto list = qobject_cast<QListWidget *>(get("resultGroupItems"));
            QStringList text;
            for (int k = 0; k < list->count(); ++k)
              if (!list->item(k)->isHidden())
                text << list->item(k)->text();
            return text;
          };
          auto highlight = [&](int edges, int nodes) {
            auto actors = viewer_->renderer_->GetActors();
            actors->InitTraversal();
            int count = 0;
            while (auto actor = actors->GetNextActor()) {
              auto color = actor->GetProperty()->GetColor();
              if (std::abs(color[1] - .18) > .001 ||
                  std::abs(color[2] - .55) > .001 || actor->GetPickable())
                continue;
              auto mesh = vtkPolyData::SafeDownCast(
                  actor->GetMapper()->GetInputDataObject(0, 0));
              check(mesh && mesh->GetNumberOfLines() == edges &&
                        mesh->GetNumberOfVerts() == nodes,
                    "preview geometry");
              ++count;
            }
            check(count == int(edges + nodes > 0),
                  "selection preview " + QString::number(count));
          };
          auto both = [&](QString stage, int pa, int fa, int pb, int fb) {
            check(viewer_->current_file() == cached &&
                      peer()->current_file() != cached,
                  stage + " files");
            record(stage + "A", fa ? 0 : pa, fa ? pa : 0, fa);
            record(stage + "B", fb ? 0 : pb, fb ? pb : 0, fb, peer());
            if (stage == "point" || stage == "back")
              for (auto target : {viewer_, peer()}) {
                auto grid = target->geom_->GetOutput();
                double xyz[3];
                grid->GetPoint(0, xyz);
                check(xyz[0] == 0 && xyz[1] == 1 &&
                          xyz[2] == (stage == "point" ? 1 : 0) &&
                          grid->GetPointData()->GetArray("TEMP")->GetTuple1(
                              0) == (stage == "point" ? 294 : 292),
                      stage + " coincident projection");
              }
          };
          mark("视口二含 West-1 和 North-1。返回视口一，管理器中只联动显示组");
          action("selectViewport1");
          action("linkManager");
          toggle("linkEnabled", true);
          button("linkNone");
          toggle("linkDisplayGroups", true);
          button("linkOK");
          // Leave the first pane's left margin clear for the modeless dialog.
          constexpr double leftFocus = 1.2;
          for (auto target : {viewer_, peer()}) {
            auto camera = target->renderer_->GetActiveCamera();
            const double center = target == viewer_ ? leftFocus : 2.15;
            camera->SetPosition(center, .5, 10);
            camera->SetFocalPoint(center, .5, 0);
            camera->SetViewUp(0, 1, 0);
            camera->ParallelProjectionOn();
            auto size = target->render_window_->GetSize();
            camera->SetParallelScale(4.5 * size[1] / size[0]);
            target->renderer_->ResetCameraClippingRange();
            target->render_window_->Render();
          }
          both("start", 40, 36, 40, 36);
          mark("创建显示组。预览 East-1 的边线，开启公共项后只剩 "
               "West-1，预览随之清除");
          action("actionCreateDisplayGroup");
          pick("East-1");
          toggle("resultGroupHighlight", true);
          highlight(18, 0);
          toggle("resultGroupCommon", true);
          check(visible() == QStringList{"West-1"} &&
                    !get("resultGroupSaveSelection")->isEnabled(),
                "common");
          highlight(0, 0);
          both("preview", 40, 36, 40, 36);
          mark(
              "公共单元集只含 CENTRE 和 West-1.ENDS。输入 *END?，再清空过滤器");
          kind("单元");
          how("单元集");
          check(visible() == QStringList{"CENTRE", "West-1.ENDS"},
                "common sets " + visible().join(","));
          input("resultGroupFilter", "*END?");
          check(visible() == QStringList{"West-1.ENDS"}, "filter");
          input("resultGroupFilter", "");
          mark("点 CENTRE 并替换。第一库每侧有 41 和 51，第二库仅有 41");
          pick("CENTRE");
          highlight(16, 0);
          op(0);
          both("centre", 24, 20, 16, 12);
          mark("添加 West-1.ENDS。两侧分别按本库集合合并，西侧变为四格和三格");
          pick("West-1.ENDS");
          op(1);
          both("append", 32, 28, 28, 22);
          mark("移除 CENTRE。两侧各剩西侧首尾两格");
          pick("CENTRE");
          op(2);
          both("subtract", 16, 12, 16, 12);
          mark(
              "与 CENTRE 异或，再与它相交。仅保留各库中间单元，随后选西侧实例");
          op(4);
          both("either", 32, 28, 28, 22);
          op(3);
          both("intersection", 24, 20, 16, 12);
          kind("部件实例");
          pick("West-1");
          op(0);
          both("west", 20, 18, 20, 18);
          mark("关闭公共项，选 "
               "East-1。第二库没有同名实例，保持原图，联动计数为零");
          toggle("resultGroupCommon", false);
          pick("East-1");
          op(0);
          check(qobject_cast<QLabel *>(get("resultGroupStatus"))
                    ->text()
                    .contains("联动 0 / 1"),
                "unmatched");
          both("missing", 20, 18, 20, 18);
          mark("反转各自当前内容。左侧变为 West-1，右侧变为 "
               "North-1。全部显示恢复八格");
          button("resultGroupDismiss");
          highlight(0, 0);
          button("groupInvert");
          both("invert", 20, 18, 20, 18);
          button("groupAll");
          both("all", 40, 36, 40, 36);
          mark("替换所选 → 单元。点西侧 41，两库均只显示同一编号的单元");
          auto hit = [&](double x, double y) {
            auto widget = viewer_->vtk_widget_;
            auto renderer = viewer_->renderer_;
            auto size = viewer_->render_window_->GetSize();
            renderer->SetWorldPoint(x, y, 1., 1.);
            renderer->WorldToDisplay();
            auto p = renderer->GetDisplayPoint();
            click(widget, {qRound(p[0] * widget->width() / size[0]),
                           widget->height() - 1 -
                               qRound(p[1] * widget->height() / size[1])});
            button("groupPickDone");
          };
          button("groupPickReplace");
          hit(.75, .5);
          both("pick", 8, 6, 8, 6);
          mark("创建显示组，全部与当前图异或。两库分别隐藏西侧 41，再全部显示");
          action("actionCreateDisplayGroup");
          kind("全部");
          op(4);
          button("resultGroupDismiss");
          both("xorAll", 40, 34, 40, 34);
          button("groupAll");
          mark("替换所选 → 节点。点西侧前上角，两库按实例与节点号 110 匹配");
          button("groupPickReplace");
          select("groupPickKind", 1);
          hit(0., 1.);
          both("point", 1, 0, 1, 0);
          button("groupAll");
          mark("从背面点同一投影，近侧变为 104，温度从 294 变为 "
               "292。再恢复正面");
          auto turn = [&](double z) {
            auto renderer = viewer_->renderer_;
            renderer->GetActiveCamera()->SetPosition(leftFocus, .5, z);
            renderer->ResetCameraClippingRange();
            viewer_->render_window_->Render();
            wait();
          };
          turn(-10);
          button("groupPickReplace");
          select("groupPickKind", 1);
          hit(0., 1.);
          both("back", 1, 0, 1, 0);
          turn(10);
          button("groupAll");
          mark("单元标签仅列公共实例。41 和 51 不能完整匹配第二库，右图不裁剪");
          action("actionCreateDisplayGroup");
          kind("单元");
          toggle("resultGroupCommon", true);
          auto owner = qobject_cast<QComboBox *>(get("resultGroupInstance"));
          check(owner->count() == 1 && owner->itemText(0) == "West-1",
                "common owner");
          select("resultGroupInstance", 0);
          input("resultGroupLabels", "41,51");
          op(0);
          both("partial", 12, 10, 40, 36);
          mark("标签改为 41，两库各一格。按单元类型 C3D8R "
               "替换，对比两库错开的网格");
          input("resultGroupLabels", "41");
          op(0);
          both("label", 8, 6, 8, 6);
          how("单元类型");
          pick("C3D8R");
          op(0);
          both("type", 32, 24, 32, 24);
          mark("全部显示。按公共节点集高亮西侧中间四点，关闭高亮后再替换");
          button("resultGroupDismiss");
          button("groupAll");
          action("actionCreateDisplayGroup");
          kind("节点");
          how("节点集");
          toggle("resultGroupCommon", true);
          check(!visible().contains("East-1.MID") &&
                    visible().contains("West-1.MID"),
                "common nodes");
          toggle("resultGroupHighlight", true);
          pick("West-1.MID");
          highlight(0, 4);
          toggle("resultGroupHighlight", false);
          highlight(0, 0);
          op(0);
          both("mid", 4, 0, 4, 0);
          mark("另存为 Mid。只在当前视口撤销和重做，另一视口保留四点");
          button("resultGroupSave");
          name("Mid");
          button("resultGroupDismiss");
          button("groupUndo");
          both("undo", 40, 36, 4, 0);
          button("groupRedo");
          both("redo", 4, 0, 4, 0);
          mark("取消显示组联动并应用。只修改左图，右图继续显示四点");
          action("linkManager");
          toggle("linkDisplayGroups", false);
          button("linkApply");
          button("linkCancel");
          button("groupAll");
          both("off", 40, 36, 4, 0);
          mark("重新启用联动，排除视口二。关闭公共项筛选，左侧单独替换为 "
               "West-1");
          action("linkManager");
          toggle("linkDisplayGroups", true);
          toggle("linkSecond", false);
          button("linkOK");
          action("actionCreateDisplayGroup");
          check(!get("resultGroupCommon")->isEnabled(), "excluded common");
          pick("West-1");
          op(0);
          button("resultGroupDismiss");
          both("excluded", 20, 18, 4, 0);
          mark("重新纳入视口二，绘制已保存的 Mid，两个视口均恢复西侧四点");
          action("linkManager");
          toggle("linkSecond", true);
          button("linkOK");
          button("groupAll");
          both("beforePlot", 40, 36, 40, 36);
          manager();
          saved("Mid");
          button("resultGroupPlot");
          closeManager();
          both("plot", 4, 0, 4, 0);
          mark("编辑 Mid 时只在左侧预览全部单元。取消编辑，双侧仍为原来的四点");
          manager();
          saved("Mid");
          button("resultGroupEdit");
          kind("单元");
          how("所有单元");
          op(0);
          both("draft", 40, 36, 4, 0);
          button("resultGroupDismiss");
          closeManager();
          both("cancel", 4, 0, 4, 0);
          mark("保存会话 XML。切换至第二库，核对两份数据库的原文件均未改写");
          transfer(true, xml);
          action("selectViewport2");
          record("switchedB", 4);
          check(fileText(fixture) == fileText(path) &&
                    fileText(second) == fileText(dir + "/Linked.odb"),
                "source unchanged");
          checkMcpFrame();
          qInfo("E06AM PASS independent linked sets, labels, preview, filters, "
                "exclusions, plot and MCP");
          qInfo("cae_ui_e06_linked_groups PASS");
          return;
        }
        if (scenario == 80) {
          auto widget = viewer_->vtk_widget_;
          auto renderer = viewer_->renderer_;
          auto project = [&](double x, double y) {
            auto size = viewer_->render_window_->GetSize();
            renderer->SetWorldPoint(x, y, 1., 1.);
            renderer->WorldToDisplay();
            auto p = renderer->GetDisplayPoint();
            QPoint pt(qRound(p[0] * widget->width() / size[0]),
                      widget->height() - 1 -
                          qRound(p[1] * widget->height() / size[1]));
            check(widget->rect().contains(pt), "projection");
            return pt;
          };
          auto send = [&](QEvent::Type type, QPoint pt, Qt::MouseButton b,
                          Qt::KeyboardModifiers mods) {
            auto global = widget->mapToGlobal(pt);
            pointer = mapFromGlobal(global);
            QMouseEvent e(type, pt, global, b,
                          type == QEvent::MouseButtonRelease ? Qt::NoButton : b,
                          mods);
            QApplication::sendEvent(widget, &e);
          };
          auto hit = [&](double x, double y,
                         Qt::KeyboardModifiers mods = Qt::NoModifier,
                         Qt::MouseButton b = Qt::LeftButton) {
            auto pt = project(x, y);
            send(QEvent::MouseButtonPress, pt, b, mods);
            send(QEvent::MouseButtonRelease, pt, b, mods);
            wait(730);
          };
          auto drag = [&](double left, double right) {
            auto a = project(left, 1.08), b = project(right, -.08);
            send(QEvent::MouseButtonPress, a, Qt::LeftButton, {});
            send(QEvent::MouseMove, b, Qt::LeftButton, {});
            wait(550);
            send(QEvent::MouseButtonRelease, b, Qt::LeftButton, {});
            wait(680);
          };
          auto count = [&](int n) {
            auto text = qobject_cast<QLabel *>(get("groupPickCount"))->text();
            check(text == QString("已选 %1").arg(n), "picked " + text);
          };
          auto done = [&] { button("groupPickDone"); };
          auto rows = [&](QStringList expected) {
            auto list = qobject_cast<QListWidget *>(get("groupPickRows"));
            QStringList actual;
            for (int i = 0; i < list->count(); ++i)
              actual << list->item(i)->data(Qt::UserRole).toString();
            expected.sort();
            check(expected == actual, "rows " + actual.join(","));
          };
          auto save = [&](QString key) {
            button("resultGroupSave");
            name(key);
          };
          auto plot = [&](QString key) {
            manager();
            saved(key);
            button("resultGroupPlot");
            closeManager();
          };
          mark("Load 步 0.5，沿 Z 轴看向模型。两侧各有四个单元，标签相同");
          temperature();
          auto camera = renderer->GetActiveCamera();
          camera->SetPosition(2.15, .5, 10);
          camera->SetFocalPoint(2.15, .5, 0);
          camera->SetViewUp(0, 1, 0);
          camera->ParallelProjectionOn();
          camera->SetParallelScale(1.43);
          renderer->ResetCameraClippingRange();
          viewer_->render_window_->Render();
          wait();
          for (int i = 0; i < primary->count(); ++i)
            check(!primary->itemText(i).contains("pick_"), "hidden ids");
          record("mesh", 0, 40, 36);
          mark(
              "显示组 → 替换所选。先点空白，再点西侧 41，按 Shift 添加东侧 41");
          button("groupPickReplace");
          hit(.1, 1.25);
          check(!get("groupPickDone")->isEnabled(), "miss");
          hit(.76, .4);
          count(1);
          hit(3.06, .4, Qt::ShiftModifier);
          count(2);
          mark("按 Ctrl 移除西侧 41。点完成，仅显示东侧 41");
          hit(.76, .4, Qt::ControlModifier);
          count(1);
          done();
          record("east", 0, 8, 6);
          mark("撤销恢复八格。替换所选 → 部件实例，点西侧并按鼠标中键完成");
          button("groupUndo");
          record("all", 0, 40, 36);
          button("groupPickReplace");
          select("groupPickKind", 2);
          hit(.26, .4);
          count(1);
          hit(.26, .4, Qt::NoModifier, Qt::MiddleButton);
          record("west", 0, 20, 18);
          mark("移除所选 → 单元，点西侧 41。取消后仍有四格，再选一次并完成");
          button("groupPickRemove");
          hit(.76, .4);
          count(1);
          button("groupPickCancel");
          record("cancel", 0, 20, 18);
          button("groupPickRemove");
          hit(.76, .4);
          done();
          record("gap", 0, 20, 16);
          mark("从裁剪后的表面点选西侧 51。该单元仍对应原始标签 51");
          action("actionCreateDisplayGroup");
          kind("单元");
          how("从视口拾取");
          hit(1.26, .4);
          count(1);
          done();
          rows({"E:51:West-1"});
          op(0);
          record("subset", 0, 8, 6);
          save("Subset");
          button("resultGroupDismiss");
          mark(
              "全部显示。创建显示组 → 单元 → 从视口拾取，穿透框选西侧中间两格");
          button("groupAll");
          action("actionCreateDisplayGroup");
          kind("单元");
          how("从视口拾取");
          drag(.56, 1.44);
          count(2);
          done();
          rows({"E:41:West-1", "E:51:West-1"});
          mark("添加选择，点东侧 31。再从列表中删除西侧 41");
          button("groupPickAdd");
          hit(2.56, .4);
          done();
          rows({"E:31:East-1", "E:41:West-1", "E:51:West-1"});
          chooseList("groupPickRows", "West-1 · 41");
          button("groupPickDelete");
          rows({"E:31:East-1", "E:51:West-1"});
          mark("编辑选择时点西侧 61，按 Esc 取消。原列表不变，再编辑并按 Shift "
               "添加 61");
          button("groupPickEdit");
          count(2);
          hit(1.76, .4);
          count(1);
          QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
          QApplication::sendEvent(widget, &esc);
          wait();
          rows({"E:31:East-1", "E:51:West-1"});
          button("groupPickEdit");
          hit(1.76, .4, Qt::ShiftModifier);
          count(3);
          done();
          rows({"E:31:East-1", "E:51:West-1", "E:61:West-1"});
          mark("选择另存为 Trio，原图仍是八格。替换后显示三格，再切换到末帧");
          button("resultGroupSaveSelection");
          name("Trio");
          record("saved", 0, 40, 36);
          op(0);
          record("trio", 0, 20, 16);
          button("resultGroupDismiss");
          viewer_->set_time_step_index(2);
          wait();
          record("later", 0, 20, 16);
          viewer_->set_time_step_index(1);
          wait();
          mark("切帧中止未完成的拾取。恢复全部显示，改从背面选东侧的节点 101");
          button("groupPickReplace");
          hit(1.26, .4);
          count(1);
          viewer_->set_time_step_index(2);
          wait();
          check(!findChild<QWidget *>("groupPickPrompt") ||
                    !findChild<QWidget *>("groupPickPrompt")->isVisible(),
                "stale picker");
          record("interrupted", 0, 20, 16);
          viewer_->set_time_step_index(1);
          wait();
          button("groupAll");
          camera->SetPosition(2.15, .5, -10);
          renderer->ResetCameraClippingRange();
          viewer_->render_window_->Render();
          wait();
          button("groupPickReplace");
          select("groupPickKind", 1);
          hit(2.32, .02);
          count(1);
          done();
          record("back", 1);
          button("groupAll");
          camera->SetPosition(2.15, .5, 10);
          renderer->ResetCameraClippingRange();
          viewer_->render_window_->Render();
          wait();
          mark("回到正面。节点 → 从视口拾取，依次选两个实例正面的同号节点 107");
          button("groupAll");
          action("actionCreateDisplayGroup");
          kind("节点");
          how("从视口拾取");
          hit(0, 0);
          hit(2.3, 0, Qt::ShiftModifier);
          count(2);
          done();
          rows({"N:107:East-1", "N:107:West-1"});
          op(0);
          record("tips", 2);
          save("Tips");
          button("resultGroupDismiss");
          mark("工具栏移除所选 → 节点。点东侧 107，保留西侧 107，撤销恢复两点");
          button("groupPickRemove");
          select("groupPickKind", 1);
          hit(2.3, 0);
          count(1);
          done();
          record("tip", 1);
          button("groupUndo");
          record("both", 2);
          mark("所有节点 → 替换。穿透框选西侧中间节点，包含独立节点 901");
          action("actionCreateDisplayGroup");
          kind("节点");
          how("所有节点");
          op(0);
          record("nodes", 42);
          how("从视口拾取");
          drag(.92, 1.08);
          count(5);
          done();
          rows({"N:125:West-1", "N:128:West-1", "N:131:West-1", "N:134:West-1",
                "N:901:West-1"});
          op(0);
          record("mid", 5);
          save("Mid");
          button("resultGroupDismiss");
          mark("保存 "
               "XML，删除后加载，重新绘制裁剪单元、三格、两端点和五个中间节点");
          plot("Mid");
          transfer(true, xml);
          drop();
          transfer(false, xml);
          plot("Subset");
          record("xmlSingle", 0, 8, 6);
          plot("Trio");
          record("xmlTrio", 0, 20, 16);
          plot("Tips");
          record("xmlTips", 2);
          plot("Mid");
          record("xmlMid", 5);
          check(fileText(path) == fileText(fixture) && initial.size() == 1,
                "source");
          checkMcpFrame();
          qInfo("E06AL PASS viewport pick, modifiers, window, instance, "
                "surface rows, edit, XML and MCP");
          qInfo("cae_ui_e06_picking PASS");
          return;
        }
        if (scenario == 78 || scenario == 79 || scenario == 84 ||
            scenario == 85 || scenario == 86 || scenario == 87 ||
            scenario == 88 || scenario == 89) {
          check(QFile::copy(
                    QFileInfo(cached).dir().filePath("fields.contributions"),
                    dir + "/contributions.bin"),
                "nodal contributions");
          auto variable = [&](QString field, QString component = {}) {
            button("groupFieldOutput");
            chooseList("groupVariables", field);
            if (!component.isEmpty())
              chooseList("groupComponents", component);
            wait(440);
            button("groupFieldOK");
          };
          auto bounds = [&](int mode, QString lo, QString hi,
                            int operation = 0) {
            select("groupBoundType", mode);
            if (!lo.isEmpty())
              input("groupMinimum", lo);
            if (!hi.isEmpty())
              input("groupMaximum", hi);
            op(operation);
          };
          auto options = [&](bool avg, bool boundary, int threshold) {
            action("resultOptionsAction");
            auto bar =
                qobject_cast<QTabWidget *>(get("resultOptionsTabs"))->tabBar();
            click(bar, bar->tabRect(bar->count() - 1).center());
            auto toggle = [&](QString key, bool value) {
              auto box = qobject_cast<QCheckBox *>(get(key));
              if (box->isChecked() != value)
                click(box, {9, box->height() / 2});
            };
            toggle("resultAverage", avg);
            if (avg) {
              toggle("resultRegions", boundary);
              qobject_cast<QSpinBox *>(get("resultThreshold"))
                  ->setValue(threshold);
            }
            wait(590);
            button("resultOptionsOK");
          };
          if (scenario == 84 || scenario == 85 || scenario == 86 ||
              scenario == 87 || scenario == 88 || scenario == 89) {
            auto chooseOrder = [&](bool post, bool boundary, int limit,
                                   bool commit = true) {
              action("resultOptionsAction");
              auto bar = qobject_cast<QTabWidget *>(get("resultOptionsTabs"))
                             ->tabBar();
              click(bar, bar->tabRect(bar->count() - 1).center());
              auto region = qobject_cast<QCheckBox *>(get("resultRegions"));
              if (region->isChecked() != boundary)
                click(region, {9, region->height() / 2});
              auto radio = get(post ? "resultAfter" : "resultBefore");
              click(radio, {9, radio->height() / 2});
              auto threshold = qobject_cast<QSpinBox *>(get("resultThreshold"));
              check(threshold->isEnabled() != post, "threshold state");
              if (!post)
                threshold->setValue(limit);
              else
                check(threshold->value() == limit, "remember threshold");
              wait(680);
              if (commit)
                button("resultOptionsApply");
              button("resultOptionsCancel");
            };
            auto stress = [&](QString label, double value) {
              variable("S · 单元节点", "S · " + label);
              bounds(0, QString::number(value - .0001, 'f', 5),
                     QString::number(value + .0001, 'f', 5));
            };
            auto openValues = [&](QString entity) {
              action("actionCreateDisplayGroup");
              kind(entity);
              how("结果值");
            };
            if (scenario == 85 || scenario == 86 || scenario == 87 ||
                scenario == 88 || scenario == 89) {
              auto numeric = [&](int mode, double angle = 0.,
                                 bool reject = false) {
                action("resultOptionsAction");
                auto radio = get("numericForm" + QString::number(mode));
                click(radio, {9, radio->height() / 2});
                if (mode == 4)
                  qobject_cast<QDoubleSpinBox *>(get("complexAngle"))
                      ->setValue(angle);
                wait(660);
                button("resultOptionsApply");
                if (reject) {
                  check(qobject_cast<QLabel *>(get("numericFormWarning"))
                            ->text()
                            .contains("相位角"),
                        "invalid phase");
                  wait(1000);
                }
                button("resultOptionsCancel");
              };
              if (scenario == 87 || scenario == 88 || scenario == 89) {
                auto axes = [&](QString type, QString system = {},
                                bool deformed = false, bool apply = true) {
                  action("resultOptionsAction");
                  auto tabs =
                      qobject_cast<QTabWidget *>(get("resultOptionsTabs"));
                  click(tabs->tabBar(), tabs->tabBar()->tabRect(1).center());
                  auto radio = get("transform" + type);
                  click(radio, {9, radio->height() / 2});
                  if (!system.isEmpty())
                    chooseList("transformSystems", system);
                  if (type == "User") {
                    auto box =
                        qobject_cast<QCheckBox *>(get("transformDeformation"));
                    if (box->isChecked() != deformed)
                      click(box, {9, box->height() / 2});
                  }
                  wait(750);
                  if (apply)
                    button("resultOptionsApply");
                  button("resultOptionsCancel");
                };
                auto filter = [&](QString field, QString comp, double x,
                                  QString save = {}) {
                  openValues("节点");
                  variable(field, comp);
                  bounds(0, QString::number(x - .000005, 'f', 7),
                         QString::number(x + .000005, 'f', 7));
                  if (!save.isEmpty()) {
                    button("resultGroupSave");
                    name(save);
                  }
                  button("resultGroupDismiss");
                };
                if (scenario == 89) {
                  mark("Load 步 0.5。两个实例共八个单元。主变量选择单元矢量 "
                       "V，变形变量保持 U");
                  auto activate = [&](QString key, int i) {
                    auto box = qobject_cast<QComboBox *>(get(key));
                    check(box && i >= 0 && i < box->count(),
                          key + " index " + QString::number(i));
                    box->showPopup();
                    wait(440);
                    box->hidePopup();
                    box->setCurrentIndex(i);
                    box->activated(i);
                    wait(580);
                  };
                  auto radio = [&](QString key) {
                    auto w = get(key);
                    click(w, {9, w->height() / 2});
                  };
                  activate("caePrimaryField", primary->findData("C:V"));
                  select("caeFrame", 1);
                  if (!viewer_->deform_enable_->isChecked())
                    button("caeDeform");
                  qobject_cast<QDoubleSpinBox *>(get("caeScale"))->setValue(1);
                  button("caeBack");
                  mark("工具栏切至变形变量。单元形心矢量 V 与 HFL "
                       "均不能用于移动节点");
                  select("fieldType", 1);
                  auto variables =
                      qobject_cast<QComboBox *>(get("fieldVector"));
                  check(variables->findData("vphase:C:V") < 0 &&
                            variables->findData("vector:C:HFL") < 0 &&
                            variables->findData("U") >= 0,
                        "deformation list");
                  mark("绘图 → 符号 → 变形形状。结果 → 场输出 → "
                       "符号变量，筛选单元形心");
                  action("symbolDeformed");
                  action("resultFieldOutput");
                  auto list = qobject_cast<QTreeWidget *>(get("symbolNames"));
                  auto lookup = [&](QString label) {
                    auto items = list->findItems(label, Qt::MatchExactly);
                    check(items.size() == 1, "symbol " + label);
                    return items.first();
                  };
                  radio("symbolFilter");
                  check(lookup("V")->isHidden() && !lookup("U")->isHidden(),
                        "nodal filter");
                  select("symbolLocation", 1);
                  auto item = lookup("V");
                  check(!item->isHidden() &&
                            item->text(1) == "* 单元形心矢量" &&
                            lookup("HFL")->text(1) == "单元形心矢量" &&
                            lookup("U")->isHidden(),
                        "centroid filter");
                  click(list->viewport(), list->visualItemRect(item).center());
                  check(qobject_cast<QRadioButton *>(get("symbolResultant"))
                            ->isChecked(),
                        "resultant");
                  mark("带星号的 V "
                       "为复数场。合量默认选中，应用后调低模型不透明度，查看内"
                       "部箭头");
                  button("fieldApply");
                  button("fieldCancel");
                  action("commonPlotOptions");
                  auto common =
                      qobject_cast<QTabWidget *>(get("superTabs"))->tabBar();
                  click(common, common->tabRect(2).center());
                  if (!qobject_cast<QCheckBox *>(get("superTranslucent"))
                           ->isChecked())
                    radio("superTranslucent");
                  qobject_cast<QSlider *>(get("opacitySlider"))->setValue(12);
                  wait();
                  button("superApply");
                  button("superCancel");
                  mark("选项 → "
                       "符号。改用等长填充箭头，以颜色区分数值，便于查看较小的"
                       "分量");
                  action("symbolOptionsAction");
                  select("arrowHead", 2);
                  select("arrowWidth", 3);
                  qobject_cast<QSlider *>(get("arrowSize"))->setValue(11);
                  if (!qobject_cast<QCheckBox *>(get("arrowConstant"))
                           ->isChecked())
                    radio("arrowConstant");
                  button("symbolOK");
                  QFile file(dir + "/symbols.csv"), faces(dir + "/faces.csv");
                  check(file.open(QIODevice::WriteOnly) &&
                            faces.open(QIODevice::WriteOnly),
                        "trace");
                  QTextStream trace(&file), contour(&faces);
                  trace.setRealNumberPrecision(16);
                  contour.setRealNumberPrecision(16);
                  trace << "stage,frame,x,y,z,dx,dy,dz,value,mask\n";
                  contour << "stage,name,x,a,b,c\n";
                  auto sample = [&](QString stage, int count,
                                    QString field = "V", bool movie = false) {
                    vtkGlyph3DMapper *glyph = nullptr;
                    auto actors = viewer_->renderer_->GetActors();
                    actors->InitTraversal();
                    while (auto actor = actors->GetNextActor())
                      if (auto g = vtkGlyph3DMapper::SafeDownCast(
                              actor->GetMapper());
                          g && actor->GetVisibility()) {
                        check(!glyph, "duplicate arrows");
                        glyph = g;
                      }
                    check(glyph && !glyph->GetSourceIndexing(),
                          stage + " missing glyph");
                    auto grid = vtkDataSet::SafeDownCast(
                        glyph->GetInputDataObject(0, 0));
                    check(grid && grid->GetNumberOfPoints() == count,
                          stage + " count " +
                              QString::number(grid ? grid->GetNumberOfPoints()
                                                   : -1));
                    auto pd = grid->GetPointData();
                    auto dir = pd->GetArray("SymbolDirection"),
                         val = pd->GetArray("SymbolValue"),
                         mask = pd->GetArray("SymbolMask");
                    check(dir && val && mask && !pd->GetArray("Compression"),
                          stage + " vector arrays");
                    auto lengths = pd->GetArray("SymbolLength");
                    check(lengths && lengths->GetRange()[0] == 1 &&
                              lengths->GetRange()[1] == 1,
                          stage + " constant lengths");
                    auto props = viewer_->renderer_->GetViewProps();
                    props->InitTraversal();
                    bool legend = false;
                    while (auto prop = props->GetNextProp()) {
                      auto bar = vtkScalarBarActor::SafeDownCast(prop);
                      if (bar && bar->GetVisibility() &&
                          bar != viewer_->scalar_bar_.GetPointer()) {
                        QString text = QString::fromUtf8(bar->GetTitle());
                        legend |= text.startsWith(field) &&
                                  text.contains("(Centroid)") &&
                                  !text.contains(":C:");
                      }
                    }
                    check(legend &&
                              viewer_->deform_vector_->currentData() == "U",
                          stage + " legend / U");
                    for (int i = 0; i < count; ++i) {
                      trace << stage << ','
                            << viewer_->current_time_step_index();
                      for (int j = 0; j < 3; ++j)
                        trace << ',' << grid->GetPoint(i)[j];
                      for (int j = 0; j < 3; ++j)
                        trace << ',' << dir->GetComponent(i, j);
                      trace << ',' << val->GetComponent(i, 0) << ','
                            << mask->GetComponent(i, 0) << '\n';
                    }
                    trace.flush();
                    if (!movie) {
                      auto surface = viewer_->geom_->GetOutput();
                      auto arr = surface->GetCellData()->GetArray(
                          field.toUtf8().constData());
                      check(arr && arr->GetNumberOfComponents() == 3,
                            stage + " contour");
                      for (vtkIdType i = 0; i < surface->GetNumberOfCells();
                           ++i) {
                        double b[6];
                        surface->GetCellBounds(i, b);
                        if (b[1] - b[0] < .1)
                          continue;
                        contour << stage << ',' << field << ','
                                << (b[0] + b[1]) * .5;
                        for (int j = 0; j < 3; ++j)
                          contour << ',' << arr->GetComponent(i, j);
                        contour << '\n';
                      }
                      contour.flush();
                    }
                    wait(840);
                  };
                  sample("resultant", 8);
                  mark("场输出中选定 "
                       "V1。取消不会改变已应用的分量。每个单元只保留一支箭头");
                  action("resultFieldOutput");
                  radio("symbolSelected");
                  chooseList("symbolComponents", "V1");
                  button("fieldApply");
                  chooseList("symbolComponents", "V2");
                  button("fieldCancel");
                  sample("global", 8);
                  select("fieldType", 2);
                  auto refinement =
                      qobject_cast<QComboBox *>(get("fieldRefinement"));
                  check(variables->currentText() == "* V · 单元形心" &&
                            refinement->currentText() == "V1",
                        "toolbar sync " + variables->currentText());
                  mark("结果选项 → 变换。选 "
                       "Plate-45，实部沿斜轴显示。切换幅值，再改为指定角度 30 "
                       "度");
                  axes("User", "* Plate-45");
                  sample("plate", 8);
                  numeric(0);
                  sample("magnitude", 8);
                  numeric(4, 30);
                  sample("angle", 8);
                  mark("改用球坐标 "
                       "Ball。先用原始形心确定径向，再勾选包括变形影响");
                  axes("User", "* Ball");
                  sample("ball", 8);
                  axes("User", "* Ball", true);
                  sample("moved", 8);
                  mark("显示倍率设为两倍。箭头起点随显示形状移动，分量仍按实际"
                       "变形计算");
                  viewer_->deform_scale_->setValue(2);
                  wait();
                  sample("twice", 8);
                  mark("动画 → 谐波。首帧显示实部，逐帧推进至 90 "
                       "度。完成后恢复指定角度");
                  action("animateHarmonic");
                  button("movieFirst");
                  sample("zero", 8, "V", true);
                  for (int i = 0; i < 3; ++i)
                    button("movieNext");
                  sample("ninety", 8, "V", true);
                  button("movieDone");
                  sample("restored", 8);
                  mark("工具栏切换到实数热流 HFL。选 "
                       "HFL2，检查圆柱坐标系中的切向箭头");
                  axes("User", "* Ring", true);
                  activate("fieldVector", variables->findData("vector:C:HFL"));
                  activate("fieldRefinement", 2);
                  sample("flux", 8, "HFL");
                  mark("切到下一帧，再回到 Load 步 "
                       "0.5。改为未变形形状，保留物理方向");
                  viewer_->set_time_step_index(2);
                  wait();
                  sample("next", 8, "HFL");
                  viewer_->set_time_step_index(1);
                  action("symbolUndeformed");
                  sample("original", 8, "HFL");
                  mark("允许多个绘图状态，叠加变形形状。两套箭头各八支，使用同"
                       "一组值");
                  action("plotMultiple");
                  action("symbolDeformed");
                  sample("both", 16, "HFL");
                  mark(
                      "显示组仅保留西侧实例，核对两套形心箭头。全部显示后恢复");
                  action("actionCreateDisplayGroup");
                  pick("West-1");
                  op(0);
                  button("resultGroupDismiss");
                  sample("west", 8, "HFL");
                  button("groupAll");
                  sample("all", 16, "HFL");
                  mark("恢复单一绘图状态，切回节点位移。确认位置标签和箭头样式"
                       "已切换");
                  action("plotMultiple");
                  action("symbolDeformed");
                  activate("fieldVector", variables->findData("U"));
                  check(variables->currentData() == "U" &&
                            refinement->currentText() == "RESULTANT",
                        "nodal return");
                  check(fileText(path) == fileText(fixture),
                        "unchanged database");
                  checkMcpFrame();
                  qInfo("E06AS PASS centroid vector symbols, real and complex, "
                        "projections, harmonic, scale, shape overlay, display "
                        "groups and MCP");
                  qInfo("cae_ui_e06_cell_vectors PASS");
                  return;
                }
                if (scenario == 88) {
                  mark("选择温度云图和首帧，打开一倍变形显示。两个实例节点编号"
                       "相同");
                  const int temp = primary->findData("P:TEMP");
                  check(temp >= 0, "temperature");
                  primary->showPopup();
                  wait(370);
                  primary->hidePopup();
                  primary->setCurrentIndex(temp);
                  primary->activated(temp);
                  wait();
                  select("caeFrame", 0);
                  if (!viewer_->deform_enable_->isChecked())
                    button("caeDeform");
                  qobject_cast<QDoubleSpinBox *>(get("caeScale"))->setValue(1);
                  button("caeBack");
                  auto renderer = viewer_->renderer_;
                  auto camera = renderer->GetActiveCamera();
                  camera->SetPosition(2.15, .5, 10);
                  camera->SetFocalPoint(2.15, .5, 0);
                  camera->SetViewUp(0, 1, 0);
                  camera->ParallelProjectionOn();
                  camera->SetParallelScale(1.65);
                  renderer->ResetCameraClippingRange();
                  viewer_->render_window_->Render();
                  wait(600);
                  auto create = [&](QString motion, bool cylindrical = false) {
                    action("createSessionAxes");
                    auto choose = [&](QString id) {
                      auto w = get(id);
                      click(w, {9, w->height() / 2});
                    };
                    choose(motion);
                    if (cylindrical)
                      choose("axesCylindrical");
                    button("sessionAxesNext");
                    auto point = [&](double x, double y) {
                      auto w = viewer_->vtk_widget_;
                      auto size = viewer_->render_window_->GetSize();
                      renderer->SetWorldPoint(x, y, 1, 1);
                      renderer->WorldToDisplay();
                      auto q = renderer->GetDisplayPoint();
                      click(w, {qRound(q[0] * w->width() / size[0]),
                                w->height() - 1 -
                                    qRound(q[1] * w->height() / size[1])});
                    };
                    if (motion == "axesSingle")
                      point(2.3, 0);
                    else {
                      point(0, 0);
                      point(2, 0);
                      point(0, 1);
                    }
                    wait(570);
                    check(!findChild<QDialog *>("sessionAxes") ||
                              !findChild<QDialog *>("sessionAxes")->isVisible(),
                          "create " + motion);
                  };
                  auto frame = [&](int i) {
                    viewer_->set_time_step_index(i);
                    wait(530);
                  };
                  QFile trace(dir + "/anchors.csv");
                  check(trace.open(QIODevice::WriteOnly), "anchors.csv");
                  QTextStream log(&trace);
                  log.setRealNumberPrecision(16);
                  log << "stage,frame,count,scale,origin_x,origin_y,origin_z,"
                         "axis_x,axis_y,axis_z,x,y,z,value\n";
                  auto sample = [&](QString stage, int n, double expected = 0.,
                                    bool angular = false) {
                    auto grid = viewer_->geom_->GetOutput();
                    auto values = grid->GetPointData()->GetArray(
                        angular ? "__gmp_at_U1" : "RF");
                    check(grid->GetNumberOfPoints() == n &&
                              grid->GetNumberOfVerts() == n && (!n || values) &&
                              bool(viewer_->scalar_bar_->GetVisibility()) ==
                                  bool(n),
                          stage + " points " +
                              QString::number(grid->GetNumberOfPoints()));
                    if (n)
                      check(primary->currentData() == "P:TEMP" &&
                                viewer_->array_combo_->currentData() ==
                                    "P:TEMP" &&
                                QString::fromUtf8(
                                    viewer_->scalar_bar_->GetTitle()) == "TEMP",
                            stage + " temperature legend");
                    auto props = renderer->GetViewProps();
                    props->InitTraversal();
                    vtkMatrix4x4 *matrix = nullptr;
                    while (auto prop = props->GetNextProp()) {
                      auto triad = vtkAxesActor::SafeDownCast(prop);
                      if (triad && triad->GetVisibility() &&
                          triad->GetUserMatrix())
                        matrix = triad->GetUserMatrix();
                    }
                    check(bool(matrix) == (stage != "singular" &&
                                           stage != "angularSingular"),
                          stage + " triad");
                    if (matrix)
                      check(matrix->GetElement(2, 3) > .99,
                            stage + " top face");
                    for (int i = 0; i < std::max(1, n); ++i) {
                      log << stage << ',' << viewer_->current_time_step_index()
                          << ',' << n << ',' << viewer_->deform_scale_->value();
                      for (int col : {3, 0})
                        for (int j = 0; j < 3; ++j)
                          log << ','
                              << (matrix ? matrix->GetElement(j, col) : 0.);
                      if (n) {
                        auto p = grid->GetPoint(i);
                        double value = values->GetComponent(i, 0);
                        check(std::abs(value - expected) < .000005,
                              stage + " value " + QString::number(value));
                        log << ',' << p[0] << ',' << p[1] << ',' << p[2] << ','
                            << value;
                      } else
                        log << ",,,,";
                      log << '\n';
                    }
                    log.flush();
                    wait(630);
                  };
                  const double a = std::acos(-1.) / 12, c = std::cos(a),
                               h = std::sin(a);
                  const double east = 2 * h - c;
                  mark("正俯视。工具 → 坐标系 → 创建。选西侧顶面原点、X 轴点和 "
                       "XY 面点");
                  create("axesThree");
                  mark("使用相同三点创建圆心随动坐标系，再创建随动圆柱坐标系");
                  create("axesCircle");
                  create("axesThree", true);
                  mark("显示组只保留东侧实例。在隔离后的模型上选取东侧节点 81 "
                       "创建单节点随动轴");
                  action("actionCreateDisplayGroup");
                  pick("East-1");
                  op(0);
                  button("resultGroupDismiss");
                  create("axesSingle");
                  mark("切至 Load 步 0.5。应用西侧三点轴。按 RF1 "
                       "筛选东侧八点，西侧参考点全部隐藏");
                  frame(1);
                  axes("User", "CSYS-1", true);
                  filter("RF · 节点", "RF1", east, "East");
                  sample("westAxis", 8, east);
                  mark("显示倍率调为二倍。坐标轴跟随放大后的形状，RF1 "
                       "仍按实际转角计算");
                  viewer_->deform_scale_->setValue(2);
                  wait();
                  sample("double", 8, east);
                  viewer_->deform_scale_->setValue(1);
                  mark("西侧从 15 度转到 30 "
                       "度，区间清空。返回上一帧，原八点应自行恢复");
                  frame(2);
                  sample("empty", 0);
                  frame(1);
                  sample("return", 8, east);
                  mark(
                      "切到 Release "
                      "步。反向转动后重新筛选，核对同编号节点没有串到另一实例");
                  frame(3);
                  sample("reverseEmpty", 0);
                  filter("RF · 节点", "RF1", -c - 2 * h);
                  sample("reverse", 8, -c - 2 * h);
                  mark("三点真正共线时坐标轴隐藏。退回上一帧，恢复西侧坐标轴及"
                       "东侧八点");
                  frame(4);
                  sample("singular", 0);
                  frame(3);
                  sample("recover", 8, -c - 2 * h);
                  mark("选择圆心轴。三个定义点均在隐藏实例中，原点仍位于三点的"
                       "外接圆心");
                  frame(1);
                  axes("User", "CSYS-2", true);
                  const double circle = (-2 * east - h - 2 * c) / std::sqrt(5.);
                  filter("RF · 节点", "RF1", circle);
                  sample("circle", 8, circle);
                  mark("改用东侧单节点轴，筛出西侧八点。转角来自隐藏的东侧节点 "
                       "81");
                  axes("User", "CSYS-4", true);
                  filter("RF · 节点", "RF1", 3 * c - 4 * h, "West");
                  sample("single", 8, 3 * c - 4 * h);
                  mark("切换分析步，东侧节点转向改变。重设区间后西侧八点按新方"
                       "向命中");
                  frame(3);
                  sample("singleEmpty", 0);
                  filter("RF · 节点", "RF1", 3 * c + 4 * h);
                  sample("singleReverse", 8, 3 * c + 4 * h);
                  mark("角度变换选择西侧随动圆柱轴。筛选东侧两点的方位角差，单"
                       "位为弧度");
                  frame(1);
                  axes("Angular", "CSYS-3");
                  double angle = -std::atan2(.02, 2.27);
                  filter("U · 节点", "U2", angle);
                  sample("angular", 2, angle, true);
                  mark("下一帧从两点变为空组。返回后按当前圆柱轴重新计算角度，"
                       "找回同一对节点");
                  frame(2);
                  sample("angularEmpty", 0);
                  frame(1);
                  sample("angularBack", 2, angle, true);
                  mark("圆柱轴三点共线时角度无法计算。清除上帧选区，恢复有效帧"
                       "后重新筛选");
                  frame(4);
                  sample("angularSingular", 0);
                  frame(1);
                  sample("angularRecovered", 2, angle, true);
                  mark("恢复三点轴，重绘已保存的 East "
                       "显示组，再导出两条结果值规则");
                  axes("User", "CSYS-1", true);
                  manager();
                  saved("East");
                  button("resultGroupPlot");
                  closeManager();
                  sample("saved", 8, east);
                  transfer(true, xml);
                  check(fileText(path) == fileText(fixture),
                        "source unchanged");
                  checkMcpFrame();
                  qInfo(
                      "E06AR PASS hidden anchors, three nodes, circle, single "
                      "UR, angular, empty groups, recovery, XML and MCP");
                  qInfo("cae_ui_e06_moving_groups PASS");
                  return;
                }
                mark("选择 Load 步 0.5 "
                     "帧。默认节点结果使用全局方向，单元结果沿用材料方向");
                temperature();
                QFile trace(dir + "/projected.csv");
                check(trace.open(QIODevice::WriteOnly), "trace");
                QTextStream log(&trace);
                log.setRealNumberPrecision(16);
                log << "stage,frame,x,y,z,temp,reading\n";
                auto sample = [&](QString stage, int count, QString field = {},
                                  int comp = 0, double expected = 0.) {
                  auto grid = viewer_->geom_->GetOutput();
                  check(grid->GetNumberOfPoints() == count &&
                            grid->GetNumberOfVerts() == count &&
                            viewer_->current_time_step_index() == 1 &&
                            bool(viewer_->scalar_bar_->GetVisibility()) ==
                                bool(count),
                        stage + " count " +
                            QString::number(grid->GetNumberOfPoints()));
                  if (!count)
                    log << stage << ",1,,,,,\n";
                  else {
                    auto data = grid->GetPointData();
                    auto temp = data->GetArray("TEMP");
                    auto values = data->GetArray(field.toUtf8().constData());
                    check(temp && (field.isEmpty() || values),
                          stage + " arrays " + field);
                    for (int j = 0; j < count; ++j) {
                      auto p = grid->GetPoint(j);
                      log << stage << ",1," << p[0] << ',' << p[1] << ','
                          << p[2] << ',' << temp->GetComponent(j, 0) << ',';
                      if (values) {
                        const double observed = values->GetComponent(j, comp);
                        check(std::abs(observed - expected) < .000005,
                              stage + " observed " + QString::number(observed));
                        log << observed;
                      }
                      log << '\n';
                    }
                  }
                  log.flush();
                  wait(760);
                };
                mark("按节点张量 NT11 等于 4 筛选。存储轴转过 90 "
                     "度，全局值为负 8，结果为空");
                filter("NT · 节点", "NT11", 4.);
                sample("globalEmpty", 0);
                mark("结果 → 选项 → 变换 → "
                     "节点。同名输入文件指定的四个节点进入区间");
                axes("Nodal");
                sample("nodal", 4, "NT11", 0, 4.);
                mark("按 RF1 等于 8 "
                     "保留西侧两点。取消切换不改选区，应用默认方向后清空");
                filter("RF · 节点", "RF1", 8., "Tips");
                sample("tips", 2, "RF", 0, 8.);
                axes("Default", {}, false, false);
                sample("cancel", 2, "RF", 0, 8.);
                axes("Default");
                sample("clear", 0);
                mark("用户指定 → Plate-45。RF1 实部为 7 倍根号 2，西侧 21 "
                     "点包含独立节点");
                axes("User", "* Plate-45");
                filter("RF · 节点", "RF1", 7 * std::sqrt(2.));
                sample("plate", 21, "RF", 0, 7 * std::sqrt(2.));
                mark("切换幅值，原区间清空。实部与虚部分别投影后求幅值，RF1 为 "
                     "10");
                numeric(0);
                sample("absEmpty", 0);
                filter("RF · 节点", "RF1", 10.);
                sample("abs", 21, "RF", 0, 10.);
                mark("工程剪切 E12 转到 45 度轴。首点 E11 幅值为 5，实部为 4");
                filter("E · 节点", "E11", 5.);
                sample("shear", 1, "E11", 0, 5.);
                numeric(2);
                sample("realEmpty", 0);
                filter("E · 节点", "E11", 4.);
                sample("real", 1, "E11", 0, 4.);
                mark("按单元节点 S11 等于 3.5 "
                     "筛出八点。切换到全局直角坐标系后重算");
                filter("S · 单元节点", "S11", 3.5);
                sample("sPlate", 8);
                axes("User", "全局直角坐标系");
                sample("sEmpty", 0);
                mark("跨区域平均后取 S11。两侧在全局轴上为 5 和 4，共享面为 "
                     "4.5");
                chooseOrder(true, false, 75);
                filter("S · 单元节点", "S11", 4.5, "Joint");
                sample("joint", 4);
                mark("改回 Plate-45，平均分量为 "
                     "6.25。切换平均顺序，核对同一共享面");
                axes("User", "* Plate-45");
                sample("jointEmpty", 0);
                filter("S · 单元节点", "S11", 6.25);
                sample("plateJoint", 4);
                chooseOrder(false, false, 75);
                sample("before", 4);
                mark("恢复区域边界，按单元矢量 V1 筛选。45 度下首单元投影为 3 "
                     "除以根号 2");
                chooseOrder(false, true, 75);
                filter("V · 单元节点", "V1", 3 / std::sqrt(2.));
                sample("vector", 8);
                mark("改用圆柱坐标 "
                     "Ring。按原始位置的径向位移筛选，再勾选包括变形影响");
                axes("User", "* Ring");
                filter("U · 节点", "U1", -.080498);
                sample("radial", 5, "U", 0, -.080498);
                axes("User", "* Ring", true);
                sample("radialEmpty", 0);
                filter("U · 节点", "U1", -.075046);
                sample("deformed", 5, "U", 0, -.075046);
                mark("球坐标 Ball 采用三维径向。按 U1 约为负 0.126566 "
                     "选中西侧首点");
                axes("User", "* Ball");
                filter("U · 节点", "U1", -.126566);
                sample("sphere", 1, "U", 0, -.126566);
                mark("变换类型改为角度。圆柱 U2 使用方位角之差，单位为弧度");
                axes("Angular", "* Ring");
                filter("U · 节点", "U2", .102444);
                sample("theta", 5, "__gmp_at_U1", 0, .102444);
                mark("角度变换中 COORD2 使用坐标本身的方位角，约为负 0.361204 "
                     "弧度");
                filter("COORD · 节点", "COORD2", -.361204);
                sample("coord", 5, "__gmp_at_COORD1", 0, -.361204);
                mark("球坐标角度变换。U3 改为仰角差，西侧首点约为负 0.018883 "
                     "弧度");
                axes("Angular", "* Ball");
                filter("U · 节点", "U3", -.018883);
                sample("phi", 1, "__gmp_at_U2", 0, -.018883);
                mark("保存 XML。重绘 Tips，恢复节点方向，确认仍是西侧两点");
                transfer(true, xml);
                manager();
                saved("Tips");
                button("resultGroupPlot");
                closeManager();
                axes("Nodal");
                sample("saved", 2, "RF", 0, 8.);
                check(fileText(path) == fileText(fixture), "source unchanged");
                checkMcpFrame();
                qInfo("E06AQ PASS nodal and datum transforms, phasors, shear, "
                      "averaging, angular components, XML and MCP");
                qInfo("cae_ui_e06_projected_groups PASS");
                return;
              }
              if (scenario == 86) {
                mark("两个视口打开同一份模拟数据。选择 Load 步 0.5 "
                     "帧，保留温度云图");
                temperature();
                action("viewportCreate");
                open("MCP.odb");
                temperature();
                auto peer = [&] {
                  auto panes = findChildren<VtkViewer *>("caePeerViewer");
                  check(panes.size() == 1 && panes.first()->isVisible(),
                        "two views");
                  return panes.first();
                };
                auto links = [&](bool on) {
                  action("linkManager");
                  auto enable = qobject_cast<QCheckBox *>(get("linkEnabled"));
                  if (!enable->isChecked())
                    click(enable, {9, enable->height() / 2});
                  button("linkNone");
                  if (on) {
                    auto anim = get("linkAnimation");
                    click(anim, {9, anim->height() / 2});
                  }
                  button("linkOK");
                };
                mark("仅联动动画。静态复数形式选虚部，两个视口使用不同显示组");
                links(true);
                numeric(3);
                mark("右图按实数温度 291 选首点。与 E12 约为负 6 的节点取异或");
                openValues("节点");
                variable("TEMP · 节点");
                bounds(0, "291", "291");
                variable("E · 节点", "E12");
                bounds(0, "-6.001", "-5.999", 4);
                button("resultGroupSave");
                name("Shear");
                button("resultGroupDismiss");
                check(viewer_->geom_->GetOutput()->GetNumberOfPoints() == 1,
                      "static shear");
                mark("回到左图。按应力 Mises 3.95 到 4.45 "
                     "筛选单元，虚部命中西侧首单元");
                action("selectViewport1");
                check(viewer_->current_file() == cached &&
                          peer()->current_file() != cached,
                      "sources");
                openValues("单元");
                variable("S · 单元节点", "S · Mises");
                bounds(0, "3.95", "4.45");
                button("resultGroupSave");
                name("Band");
                button("resultGroupDismiss");
                mark("绘制已保存的 Band，再把两条规则写入 "
                     "XML。播放中保持数据库帧不变");
                manager();
                saved("Band");
                button("resultGroupPlot");
                closeManager();
                transfer(true, xml);
                QFile trace(dir + "/angles.csv");
                check(trace.open(QIODevice::WriteOnly), "angle log");
                QTextStream log(&trace);
                log.setRealNumberPrecision(16);
                log << "stage,view,frame,angle,form,points,faces,verts,legend,"
                       "x,y,z,temp,staticE12,displayE12\n";
                bool magnitude = false;
                auto sample = [&](QString stage, int angle, bool hit, int nodes,
                                  bool linked = true) {
                  const bool playing = angle != 999;
                  if (playing)
                    check(qobject_cast<QLabel *>(get("movieCounter"))
                                  ->text()
                                  .contains(QString::number(angle) + "°") &&
                              !playback_timer_->isActive(),
                          stage + " counter");
                  for (int k : {0, 1}) {
                    auto v = k ? peer() : viewer_;
                    bool active = playing && (!k || linked);
                    int count = k ? nodes : hit ? 8 : 0;
                    auto mapper =
                        vtkDataSetMapper::SafeDownCast(v->actor_->GetMapper());
                    auto shown = mapper ? mapper->GetInput() : nullptr;
                    auto raw = v->geom_->GetOutput();
                    QString id = stage + (k ? " B" : " A");
                    check(v->current_time_step_index() == 1 && mapper &&
                              (mapper != v->mapper_) == active,
                          id + " frame or mapper");
                    check(shown && shown->GetNumberOfPoints() == count &&
                              raw->GetNumberOfPoints() == count &&
                              raw->GetNumberOfVerts() == (k ? count : 0) &&
                              raw->GetNumberOfPolys() == (!k && hit ? 6 : 0),
                          id + " points " +
                              QString::number(raw->GetNumberOfPoints()));
                    check(bool(v->scalar_bar_->GetVisibility()) == bool(count),
                          id + " legend");
                    if (count)
                      check(v->array_combo_->currentData() == "P:TEMP" &&
                                QString::fromUtf8(v->scalar_bar_->GetTitle()) ==
                                    "TEMP",
                            id + " primary");
                    auto shear = raw->GetPointData()->GetArray("E12");
                    auto values = shown->GetPointData()->GetArray("E12");
                    auto temp = shown->GetPointData()->GetArray("TEMP");
                    for (int i = 0; i < std::max(1, count); ++i) {
                      log << stage << ',' << (k ? "B" : "A") << ','
                          << v->current_time_step_index() << ','
                          << (active ? QString::number(angle)
                                     : QString("static"))
                          << ',' << (magnitude ? "abs" : "imag") << ',' << count
                          << ',' << raw->GetNumberOfPolys() << ','
                          << raw->GetNumberOfVerts() << ','
                          << v->scalar_bar_->GetVisibility();
                      if (count) {
                        check(shear && values && temp, id + " arrays");
                        auto p = raw->GetPoint(i);
                        log << ',' << p[0] << ',' << p[1] << ',' << p[2] << ','
                            << temp->GetComponent(i, 0) << ','
                            << shear->GetComponent(i, 0) << ','
                            << values->GetComponent(i, 0);
                      } else
                        log << ",,,,,,";
                      log << '\n';
                    }
                  }
                  log.flush();
                  wait(780);
                };
                sample("start", 999, true, 1);
                mark("动画 → 谐波。暂停到半周期首帧，左图 0 "
                     "度无匹配，右图仍是首点");
                action("animateHarmonic");
                button("movieFirst");
                sample("zero", 0, false, 1);
                mark("前进到 30 度和 60 "
                     "度。空组重新显示首单元，温度图例自动恢复");
                button("movieNext");
                sample("thirty", 30, true, 1);
                button("movieNext");
                sample("sixty", 60, true, 1);
                mark("90 度取负虚部。右图 42 点中排除温度为 291 的首点，剩 41 "
                     "点");
                button("movieNext");
                sample("ninety", 90, true, 41);
                mark("关闭动画联动。左图留在 90 "
                     "度，右图恢复静态首点。重新联动恢复 41 点");
                links(false);
                sample("split", 90, true, 1, false);
                links(true);
                sample("rejoin", 90, true, 41);
                mark("暂停时将静态形式改为幅值。动画仍按 90 "
                     "度投影，点击完成后才用幅值筛选");
                numeric(0);
                magnitude = true;
                sample("apply", 90, true, 41);
                button("movieDone");
                sample("static", 999, false, 1);
                mark("动画选项 → "
                     "比例因子与谐波。改用全周期五帧，从空显示组重新启动");
                action("animateOptions");
                auto tabs = qobject_cast<QTabWidget *>(get("movieTabs"));
                click(tabs->tabBar(), tabs->tabBar()->tabRect(2).center());
                auto full = get("scaleFull");
                click(full, {9, full->height() / 2});
                qobject_cast<QSpinBox *>(get("scaleFrames"))->setValue(5);
                wait(780);
                button("movieOK");
                action("animateHarmonic");
                button("movieFirst");
                sample("first", -180, false, 1);
                mark("从负 180 度到负 90 "
                     "度。左图恢复单元，右图正虚部仍仅有首点");
                button("movieNext");
                sample("minus", -90, true, 1);
                mark("继续到 0 度和正 90 "
                     "度。左右分别从空组和首点变为一个单元和 41 点");
                button("movieNext");
                sample("middle", 0, false, 1);
                button("movieNext");
                sample("plus", 90, true, 41);
                mark("末帧与首帧一致。帧选择器回到第 3 帧，重新看到 90 "
                     "度筛选结果");
                button("movieLast");
                sample("last", 180, false, 1);
                button("movieSelector");
                qobject_cast<QSlider *>(get("movieSlider"))->setValue(3);
                wait(820);
                button("movieSelectorClose");
                sample("seek", 90, true, 41);
                mark("完成后恢复静态幅值。改回虚部，左图重现首单元，两边仍为原"
                     "求解帧");
                button("movieDone");
                sample("done", 999, false, 1);
                numeric(3);
                magnitude = false;
                sample("restore", 999, true, 1);
                check(fileText(path) == fileText(fixture) &&
                          fileText(dir + "/MCP.odb") == fileText(fixture),
                      "source unchanged");
                checkMcpFrame();
                qInfo("E06AP PASS linked harmonic filters, empty groups, "
                      "signed shear, detach, session form, selector and MCP");
                qInfo("cae_ui_e06_harmonic_groups PASS");
                return;
              }
              auto target = [&](double x) {
                bounds(0, QString::number(x - .0001, 'f', 6),
                       QString::number(x + .0001, 'f', 6));
              };
              auto mises = [&](double x) {
                openValues("节点");
                stress("Mises", x);
                button("resultGroupDismiss");
              };
              mark("打开双实例模拟库，选择 Load 步 0.5 "
                   "的温度场。筛选使用另一场变量");
              temperature();
              record("mesh", 0, 40, 36);
              mark("单元 → 结果值 → 场输出。按应力 Mises 幅值 5 "
                   "筛选，当前实部为 3");
              openValues("单元");
              stress("Mises", 5.);
              record("real", 0);
              button("resultGroupSave");
              name("Wave");
              button("resultGroupDismiss");
              mark("结果 → 选项 → 复数形式 → 幅值。实部与虚部的 Mises 为 3 和 "
                   "4，幅值为 5");
              numeric(0);
              record("magnitude", 0, 8, 6);
              mark("相位角仅适用于标量或分量。尝试应用，确认提示并保留原组");
              numeric(1, 0, true);
              record("reject", 0, 8, 6);
              mark("改为虚部，原区间不再命中。节点按 Mises 4 "
                   "筛出西侧首单元八点");
              numeric(3);
              record("changed", 0);
              mises(4.);
              record("imag", 8);
              mark("指定角度负 90 度与虚部一致。改为 45 度，旧范围不再匹配");
              numeric(4, -90);
              record("minus90", 8);
              numeric(4, 45);
              record("other", 0);
              mark("先投影再计算 Mises，45 度值为根号 "
                   "18.5。切到下一帧清空，返回恢复");
              mises(std::sqrt(18.5));
              record("angled", 8);
              viewer_->set_time_step_index(2);
              wait();
              record("later", 0);
              viewer_->set_time_step_index(1);
              wait();
              record("again", 8);
              mark("包络最小值。沿完整周期查找最低 Mises，按约 2.357 筛选");
              numeric(5);
              mises(std::sqrt((25. - std::sqrt(193.)) / 2));
              record("low", 8);
              mark("切换最大值和最大绝对值。Mises 非负，两次命中相同的八个点");
              numeric(6);
              mises(std::sqrt((25. + std::sqrt(193.)) / 2));
              record("high", 8);
              numeric(7);
              record("absolute", 8);
              mark("二维单元矢量的包络峰值为 4。切换到幅值后合量为 5");
              openValues("节点");
              variable("V · 单元节点", "V · 合量");
              target(4.);
              record("vpeak", 8);
              button("resultGroupDismiss");
              numeric(0);
              record("vchange", 0);
              openValues("节点");
              variable("V · 单元节点", "V · 合量");
              target(5.);
              record("vabs", 8);
              mark("节点工程剪切为 8 加 6i，幅值为 10。计算 Mises "
                   "时剪切只折半一次");
              variable("E · 节点", "E · Mises");
              target(5 * std::sqrt(3.));
              record("shear", 1);
              variable("E · 节点", "E12");
              target(10.);
              record("raw", 1);
              button("resultGroupDismiss");
              mark("切换相位角，主变量仅列分量。按 E12 相位 36.87 度选回首点");
              numeric(1);
              record("phaseChange", 0);
              openValues("节点");
              button("groupFieldOutput");
              chooseList("groupVariables", "S · 单元节点");
              check(qobject_cast<QListWidget *>(get("groupComponents"))
                            ->count() == 6,
                    "phase tensors");
              chooseList("groupVariables", "V · 单元节点");
              check(qobject_cast<QListWidget *>(get("groupComponents"))
                            ->count() == 2,
                    "phase vectors");
              chooseList("groupVariables", "E · 节点");
              chooseList("groupComponents", "E12");
              wait(600);
              button("groupFieldOK");
              target(36.869898);
              record("phase", 1);
              button("resultGroupDismiss");
              mark(
                  "恢复幅值。关闭区域边界，先平均再算不变量，局部轴相差 90 度");
              numeric(0);
              chooseOrder(true, false, 75);
              mises(std::sqrt(47.75));
              record("joint", 4);
              mark("保留同一规则，改为平均前计算，共享面离开原区间。重新启用区"
                   "域边界");
              chooseOrder(false, false, 75);
              record("order", 0);
              chooseOrder(false, true, 75);
              mark("保存会话 XML，绘制已保存的 Wave，确认当前组已切回首单元");
              transfer(true, xml);
              manager();
              saved("Wave");
              button("resultGroupPlot");
              closeManager();
              record("saved", 0, 8, 6);
              drop();
              mark("删除活动组后恢复全部单元。重新加载 XML，绘制 Wave "
                   "核对首单元");
              transfer(false, xml);
              manager();
              saved("Wave");
              button("resultGroupPlot");
              closeManager();
              record("xml", 0, 8, 6);
              mark("改用实部，Wave 动态清空。恢复幅值后核对模型修订及 MCP "
                   "只读会话");
              numeric(2);
              record("xmlReal", 0);
              numeric(0);
              record("final", 0, 8, 6);
              check(fileText(path) == fileText(fixture) && initial.size() == 1,
                    "source unchanged");
              checkMcpFrame();
              qInfo("E06AO PASS eight complex forms, two-component vector, "
                    "engineering shear, phase guard, averaging, XML and MCP");
              qInfo("cae_ui_e06_complex_groups PASS");
              return;
            }
            mark("选 Load 步 0.5 的温度场。创建显示组，单元 → 结果值 → 场输出");
            temperature();
            record("mesh", 0, 40, 36);
            openValues("单元");
            mark("主变量选 S 的 Mises。范围约为 8，默认截面边界分开 6 和 "
                 "10，结果为空");
            stress("Mises", 8);
            record("boundary", 0);
            button("resultGroupSave");
            name("First");
            button("resultGroupDismiss");
            mark("结果 → 选项 → 计算。取消区域边界，平均前计算。共享面平均为 "
                 "8，选中两单元");
            chooseOrder(false, false, 75);
            record("before", 0, 12, 10);
            mark("平均阈值降为 1%，不再跨越该突变。设为 100% 后恢复");
            chooseOrder(false, false, 1);
            record("low", 0);
            chooseOrder(false, false, 100);
            record("high", 0, 12, 10);
            mark("选择平均后，阈值禁用。取消后两单元仍保留");
            chooseOrder(true, false, 100, false);
            record("cancel", 0, 12, 10);
            mark("平均前阈值置零。再选平均后并应用，方向统一后 Mises 不再是 8");
            chooseOrder(false, false, 0);
            record("zero", 0);
            chooseOrder(true, false, 0);
            record("post", 0);
            mark(
                "节点 → 结果值。Mises 取根号 19，得到共享面四点，另存为 Joint");
            openValues("节点");
            stress("Mises", std::sqrt(19.));
            record("joint", 4);
            button("resultGroupSave");
            name("Joint");
            button("resultGroupDismiss");
            mark("保留截面边界时四点消失，取消边界后恢复。切帧后按新张量重算");
            chooseOrder(true, true, 0);
            record("regions", 0);
            chooseOrder(true, false, 0);
            record("restore", 4);
            viewer_->set_time_step_index(2);
            wait();
            record("later", 0);
            viewer_->set_time_step_index(1);
            wait();
            record("again", 4);
            mark("Tresca 取 5，压力取负 17 除以 3。仍是同一组共享节点");
            openValues("节点");
            stress("Tresca", 5);
            record("tresca", 4);
            stress("压力", -17. / 3);
            record("pressure", 4);
            mark("第三不变量为负，筛选负 28 的实立方根");
            stress("第三不变量", std::cbrt(-28.));
            record("third", 4);
            mark("主值依次为 8、6、3。最大主值 8 同时命中西端面和共享面");
            stress("最大主值", 8);
            record("max", 8);
            stress("中间主值", 6);
            record("mid", 4);
            stress("最小主值", 3);
            record("min", 4);
            mark("提取平均方向下的 S11。局部坐标相差 90 度，平均方向为 45 "
                 "度，分量为 7");
            variable("S · 单元节点", "S11");
            bounds(0, "6.999", "7.001");
            record("local", 4);
            mark("改用单元矢量合量。相反方向的 6 和 10，先平均再取模等于 2");
            variable("V · 单元节点", "V · 合量");
            bounds(0, "1.999", "2.001");
            record("vector", 4);
            mark("节点工程应变 E 仅提供各帧共有的 Mises 和六个分量。剪切 8 "
                 "对应 Mises 约 6.928");
            button("groupFieldOutput");
            chooseList("groupVariables", "E · 节点");
            auto list = qobject_cast<QListWidget *>(get("groupComponents"));
            check(list->count() == 7 &&
                      list->findItems("E · Tresca", Qt::MatchExactly).isEmpty(),
                  "per-frame invariants");
            chooseList("groupComponents", "E · Mises");
            button("groupFieldOK");
            bounds(0, "6.928", "6.929");
            record("shear", 1);
            mark("选择原始 E12，按 8 "
                 "筛选同一个点。撤销场输出选择不替换当前变量");
            variable("E · 节点", "E12");
            bounds(0, "8", "8");
            record("raw", 1);
            button("groupFieldOutput");
            chooseList("groupVariables", "S · 单元节点");
            button("groupFieldCancel");
            check(qobject_cast<QLabel *>(get("groupValueName"))->text() ==
                      "E12",
                  "cancel variable");
            button("resultGroupDismiss");
            mark("保存到 XML。绘制 Joint 后删除，再重载，检查共享面四点恢复");
            transfer(true, xml);
            manager();
            saved("Joint");
            button("resultGroupPlot");
            closeManager();
            record("saved", 4);
            drop();
            transfer(false, xml);
            manager();
            saved("Joint");
            button("resultGroupPlot");
            closeManager();
            record("xml", 4);
            mark("切回平均前，原阈值仍为零。恢复 75%，绘制 "
                 "First，重新得到两个单元");
            chooseOrder(false, false, 75);
            record("jointBefore", 0);
            manager();
            saved("First");
            button("resultGroupPlot");
            closeManager();
            record("final", 0, 12, 10);
            check(fileText(path) == fileText(fixture) && initial.size() == 1,
                  "source unchanged");
            checkMcpFrame();
            qInfo(
                "E06AN PASS seven invariants, rotated local axes, engineering "
                "shear, vector magnitude, order, bounds, frames, XML and MCP");
            qInfo("cae_ui_e06_invariants PASS");
            return;
          }
          if (scenario == 79) {
            auto frame = [&](int i) {
              viewer_->set_time_step_index(i);
              wait();
            };
            auto save = [&](QString key) {
              button("resultGroupSave");
              name(key);
            };
            auto plot = [&](QString key) {
              manager();
              saved(key);
              button("resultGroupPlot");
              closeManager();
            };
            auto nodeRule = [&] {
              kind("节点");
              how("结果值");
            };
            auto nodeLabels = [&](QString text) {
              kind("节点");
              how("节点标签");
              select("resultGroupInstance", 0);
              input("resultGroupLabels", text);
            };
            mark("Load 步 0.5，按 TEMP "
                 "着色。显示组工具栏的撤销和重做从空记录开始");
            temperature();
            record("mesh", 0, 40, 36);
            check(!get("groupUndo")->isEnabled() &&
                      !get("groupRedo")->isEnabled(),
                  "initial history");
            mark("节点 → 结果值。用 310 到 312 替换，四点另存为 Band");
            action("actionCreateDisplayGroup");
            nodeRule();
            bounds(0, "310", "312");
            record("band", 4);
            save("Band");
            mark("节点标签选 West-1 的 101 到 901，与 Band 相交。保留西侧两点");
            nodeLabels("101:901");
            op(3);
            record("west", 2);
            mark("移除 TEMP 小于 311 的点，只剩节点 901。再与 901 "
                 "异或，得到空组");
            how("结果值");
            bounds(3, "", "311", 2);
            record("remove", 1);
            nodeLabels("901");
            op(4);
            record("zero", 0);
            save("Chain");
            button("resultGroupDismiss");
            mark("切到 Load 末帧。依次重算相交、移除和异或，空组变为节点 131 "
                 "和 901");
            frame(2);
            record("live", 2);
            mark("工具栏撤销两次。先只剩 131，再恢复 128 和 131。重做两次");
            button("groupUndo");
            record("undo", 1);
            button("groupUndo");
            record("undo2", 2);
            button("groupRedo");
            record("redo", 1);
            button("groupRedo");
            record("redo2", 2);
            mark("显示组 → Band → 添加。撤销再换帧，重做按当前帧恢复四点");
            action("actionCreateDisplayGroup");
            kind("显示组");
            pick("Band");
            op(1);
            record("union", 4);
            save("Union");
            button("resultGroupDismiss");
            button("groupUndo");
            frame(1);
            record("again", 0);
            button("groupRedo");
            record("replay", 4);
            mark("删除来源组 Band。绘制 Union，换帧后仍有四点，成员按条件改变");
            manager();
            saved("Band");
            button("resultGroupDelete");
            button("deleteGroupsYes");
            closeManager();
            plot("Union");
            frame(2);
            record("independent", 4);
            mark("撤销后点全部显示，清除旧的重做分支。反转全部为空，再撤销");
            button("groupUndo");
            button("groupAll");
            record("all", 0, 40, 36);
            check(!get("groupRedo")->isEnabled(), "branch");
            button("groupInvert");
            record("inverseAll", 0);
            button("groupUndo");
            record("restored", 0, 40, 36);
            mark("返回 0.5，选 TEMP 大于 328 的单元。反转后仅排除东侧末格");
            frame(1);
            action("actionCreateDisplayGroup");
            kind("单元");
            how("结果值");
            bounds(2, "328", "");
            record("last", 0, 8, 6);
            button("resultGroupDismiss");
            button("groupInvert");
            record("invert", 0, 36, 32);
            mark("切到末帧。反转后剩西侧前三格与东侧首格，撤销则显示其余四格");
            frame(2);
            record("cold", 0, 24, 20);
            button("groupUndo");
            record("hot", 0, 24, 20);
            mark("返回 0.5。按 PRESS 筛选 10.49 到 "
                 "10.51，默认截面边界使结果为空");
            frame(1);
            action("actionCreateDisplayGroup");
            kind("单元");
            how("结果值");
            variable("PRESS · 单元节点");
            bounds(0, "10.49", "10.51");
            record("raw", 0);
            mark("与 TEMP 为 296 到 300 的节点相交，保存为 Joint。仍为空组");
            nodeRule();
            variable("TEMP · 节点");
            bounds(0, "296", "300", 3);
            record("pending", 0);
            save("Joint");
            button("resultGroupDismiss");
            mark(
                "取消使用截面边界，阈值 75%。西侧前两格与温度带相交，得到五点");
            options(true, false, 75);
            record("joint", 5);
            mark("先全部显示再重绘 "
                 "Joint，改变平均选项。关闭为空，重新启用恢复五点");
            button("groupAll");
            plot("Joint");
            record("plot", 5);
            options(false, false, 75);
            record("off", 0);
            options(true, false, 75);
            record("on", 5);
            mark("保存 XML，删除所有显示组再加载。末帧绘制 Chain 和 Union");
            transfer(true, xml);
            drop();
            transfer(false, xml);
            frame(2);
            plot("Chain");
            record("xml", 2);
            plot("Union");
            record("xmlUnion", 4);
            mark("末帧绘制 Joint 为空，返回 0.5 恢复五点。撤销后应回到 Union "
                 "的四点");
            plot("Joint");
            record("xmlEmpty", 0);
            frame(1);
            record("xmlJoint", 5);
            button("groupUndo");
            record("previous", 4);
            button("groupRedo");
            record("final", 5);
            mark("反转 Joint。42 "
                 "个节点中排除五点，包含两个独立节点。再次反转恢复");
            button("groupInvert");
            record("nodeInverse", 37);
            button("groupInvert");
            record("twice", 5);
            mark(
                "新建视口。新视口继承五点，单独全部显示。原视口撤销后为 37 点");
            action("viewportCreate");
            record("copy", 5);
            check(!get("groupUndo")->isEnabled(), "new history");
            button("groupAll");
            record("rightAll", 0, 40, 36);
            action("selectViewport1");
            button("groupUndo");
            record("leftUndo", 37);
            mark("切回新视口并撤销，恢复五点。关闭新视口，原视口重做仍有效");
            action("selectViewport2");
            record("rightAgain", 0, 40, 36);
            button("groupUndo");
            record("rightUndo", 5);
            action("viewportDeleteCurrent");
            record("leftAgain", 37);
            button("groupRedo");
            record("leftRedo", 5);
            check(fileText(path) == fileText(fixture) && initial.size() == 1,
                  "source");
            checkMcpFrame();
            qInfo("E06AK PASS dynamic Boolean groups, history, inverse, source "
                  "deletion, averaging, XML and MCP");
            qInfo("cae_ui_e06_boolean PASS");
            return;
          }
          mark("Load 步 0.5。选 TEMP，先只显示西侧实例 West-1");
          temperature();
          record("mesh", 0, 40, 36);
          action("actionCreateDisplayGroup");
          pick("West-1");
          op(0);
          record("west", 0, 20, 18);
          mark("节点 → 结果值 → 范围内。310 到 312 "
               "包含端点，隐藏的东侧也有两点命中");
          kind("节点");
          how("结果值");
          bounds(0, "310", "312");
          record("inside", 4);
          mark("最小值改成 315，高于最大值。保留四点，修正后保存为 Band");
          bounds(0, "315", "312");
          record("invalid", 4);
          input("groupMinimum", "310");
          button("resultGroupSave");
          name("Band");
          button("resultGroupDismiss");
          mark("切至 Load 步 1.0，按相同范围重算为三点。返回 0.5");
          viewer_->set_time_step_index(2);
          wait();
          record("later", 3);
          viewer_->set_time_step_index(1);
          wait();
          record("back", 4);
          mark("节点 → 结果值 → 范围外。排除刚才四点，显示其余 38 点");
          action("actionCreateDisplayGroup");
          kind("节点");
          how("结果值");
          bounds(1, "310", "312");
          record("outside", 38);
          mark("大于 330 只剩东侧独立节点。小于 293 则为三个相连节点");
          bounds(2, "330", "");
          record("above", 1);
          bounds(3, "", "293");
          record("below", 3);
          mark("场输出改用 U3 分量筛选 0.25 到 0.275。四个点仍按 TEMP 着色");
          variable("U · 节点", "U3");
          bounds(0, "0.25", "0.275");
          record("component", 4);
          mark("改用位移合量。大于 0.5 有一点，大于 1 为空组");
          variable("U · 节点", "U · 合量");
          bounds(2, "0.5", "");
          record("magnitude", 1);
          bounds(2, "1", "");
          record("empty", 0);
          mark("单元 → 结果值。若任一节点温度为 291，保留该单元");
          kind("单元");
          how("结果值");
          variable("TEMP · 节点");
          bounds(0, "291", "291");
          record("incident", 0, 8, 6);
          mark("按 PRESS 筛选 10.49 到 "
               "10.51。共享面分属两个截面，默认不跨界平均，保存空组 Shared");
          variable("PRESS · 单元节点");
          bounds(0, "10.49", "10.51");
          record("boundary", 0);
          button("resultGroupSave");
          name("Shared");
          button("resultGroupDismiss");
          mark("结果 → 选项 → 计算。关闭区域边界，阈值 75%。共享面平均为 "
               "10.5，两侧单元均命中");
          options(true, false, 75);
          record("average", 0, 12, 10);
          mark("关闭平均，分别比较 10.25 和 10.75。两者都在范围外");
          options(false, false, 75);
          record("raw", 0);
          mark("重新启用平均。阈值 1% 时不合并，100% 时恢复两个单元");
          options(true, false, 1);
          record("low", 0);
          options(true, false, 100);
          record("high", 0, 12, 10);
          mark("切至下一帧，无命中。返回原帧，两单元和温度图例恢复");
          viewer_->set_time_step_index(2);
          wait();
          record("none", 0);
          viewer_->set_time_step_index(1);
          wait();
          record("again", 0, 12, 10);
          mark("同一 PRESS 条件用于节点，只显示共享面的四个点");
          action("actionCreateDisplayGroup");
          kind("节点");
          how("结果值");
          variable("PRESS · 单元节点");
          bounds(0, "10.49", "10.51");
          record("face", 4);
          button("resultGroupDismiss");
          mark("将 Band 和 Shared 保存到 "
               "XML。删除后重载，分别绘制四点与两个单元");
          transfer(true, xml);
          manager();
          saved("Shared");
          button("resultGroupPlot");
          closeManager();
          record("saved", 0, 12, 10);
          drop();
          transfer(false, xml);
          manager();
          saved("Band");
          button("resultGroupPlot");
          record("band", 4);
          saved("Shared");
          button("resultGroupPlot");
          closeManager();
          record("shared", 0, 12, 10);
          check(fileText(path) == fileText(fixture) && initial.size() == 1,
                "source");
          checkMcpFrame();
          qInfo("E06AJ PASS full-frame values, bounds, fields, averaging, "
                "empty groups, XML and MCP");
          qInfo("cae_ui_e06_values PASS");
          return;
        }
        auto byLabel = [&](int owner, QString text) {
          select("resultGroupInstance", owner);
          input("resultGroupLabels", text);
        };
        mark("选 Load 步 0.5 和 TEMP。两个实例各有 20 个相连节点和 1 "
             "个独立节点");
        temperature();
        record("mesh", 0, 40, 36);
        mark("工具 → 显示组 → 创建 → 节点。所有节点与原图相交，保留 40 "
             "个相连节点");
        action("actionCreateDisplayGroup");
        kind("节点");
        how("所有节点");
        op(3);
        record("linked", 40);
        mark("所有节点 → 替换。上方多出两个未连接单元的节点，共 42 个");
        op(0);
        record("all", 42);
        mark("节点标签选 West-1，输入 101:119:6,901。保存五个节点为 West");
        how("节点标签");
        byLabel(0, "101:119:6,901");
        op(0);
        record("west", 5);
        button("resultGroupSave");
        name("West");
        mark("增量为零、查无此号均保留原图。改选 East-1 同号节点，选择另存为 "
             "East");
        byLabel(0, "101:119:0");
        op(0);
        record("invalid", 5);
        byLabel(0, "777");
        op(0);
        record("missing", 5);
        byLabel(1, "101:119:6,901");
        button("resultGroupSaveSelection");
        name("East");
        record("selection", 5);
        mark("添加东侧五点。切到 Load 末帧，再移除西侧同号节点");
        op(1);
        record("union", 10);
        viewer_->set_time_step_index(2);
        wait();
        record("frame", 10);
        byLabel(0, "101:119:6,901");
        op(2);
        record("east", 5);
        mark("节点集用 *MID 过滤，选择 West-1.MID。替换为西侧中间截面四点");
        how("节点集");
        input("resultGroupFilter", "*MID");
        pick("West-1.MID");
        op(0);
        record("mid", 4);
        mark("改用装配节点集 TIPS。与所有节点异或，去掉两端的四个点");
        input("resultGroupFilter", "");
        pick("TIPS");
        op(0);
        record("tips", 4);
        how("所有节点");
        op(4);
        record("invert", 38);
        mark("单实例装配集 ANCHOR 仅含一个独立节点，检查温度读数");
        how("节点集");
        pick("ANCHOR");
        op(0);
        record("free", 1);
        mark("单元标签选 West-1 的 41。再与所有节点相交，得到它连接的八点");
        kind("单元");
        byLabel(0, "41");
        op(0);
        record("brick", 0, 8, 6);
        kind("节点");
        how("所有节点");
        op(3);
        record("corners", 8);
        mark(
            "再绘制 41 号单元，添加四个截面点和独立点。混合显示组另存为 Mixed");
        kind("单元");
        byLabel(0, "41");
        op(0);
        kind("节点");
        byLabel(0, "125:134:3,901");
        op(1);
        record("mixed", 5, 8, 6);
        button("resultGroupSave");
        name("Mixed");
        mark("移除 41 号单元。五个明确选择的节点都应继续显示");
        kind("单元");
        byLabel(0, "41");
        op(2);
        record("remaining", 5);
        button("resultGroupDismiss");
        mark("管理器绘制 West，编辑并改选所有节点。取消后恢复五点");
        manager();
        saved("West");
        button("resultGroupPlot");
        saved("West");
        button("resultGroupEdit");
        kind("节点");
        how("所有节点");
        op(0);
        record("preview", 42);
        button("resultGroupDismiss");
        record("cancel", 5);
        closeManager();
        mark("新建视口并绘制 East。切回原视口，核对 West 没有被替换");
        action("viewportCreate");
        record("inherit", 5);
        manager();
        saved("East");
        button("resultGroupPlot");
        closeManager();
        record("right", 5);
        action("selectViewport1");
        record("left", 5);
        action("selectViewport2");
        action("viewportDeleteCurrent");
        mark("文件 → 保存会话对象到 XML。删除全部组再加载，重绘 Mixed");
        transfer(true, xml);
        drop();
        transfer(false, xml);
        manager();
        saved("Mixed");
        button("resultGroupPlot");
        closeManager();
        record("xml", 5, 8, 6);
        mark("打开实例、单元和节点都倒序的模拟库。West 按原标签匹配到右侧");
        QFile reversed(dir + "/Reordered.odb");
        auto obj = QJsonDocument::fromJson(fileText(fixture).toUtf8()).object();
        obj["reorder"] = true;
        obj["instances"] = QJsonArray{"East-1", "West-1"};
        check(reversed.open(QIODevice::WriteOnly), "reorder");
        reversed.write(QJsonDocument(obj).toJson());
        reversed.close();
        open("Reordered.odb");
        temperature();
        manager();
        saved("West");
        button("resultGroupPlot");
        record("reorder", 5);
        saved("East");
        button("resultGroupPlot");
        closeManager();
        record("restore", 5);
        check(fileText(path) == fileText(fixture) && initial.size() == 1,
              "source");
        checkMcpFrame();
        qInfo("E06AI PASS labels, node sets, orphan nodes, implicit and "
              "explicit membership, frames, views, XML, reorder and MCP");
        qInfo("cae_ui_e06_nodes PASS");
        return;
      }
      if (scenario == 76) {
        QFile out(dir + "/elements.csv");
        check(out.open(QIODevice::WriteOnly), "element trace");
        QTextStream data(&out);
        data.setRealNumberPrecision(16);
        data << "stage,frame,kind,x,y,z,press,temp,u3\n";
        auto choosePressure = [&] {
          int i = primary->findData("C:PRESS");
          check(i >= 0, "missing PRESS");
          primary->showPopup();
          wait(550);
          primary->hidePopup();
          primary->setCurrentIndex(i);
          primary->activated(i);
          wait(550);
        };
        auto record = [&](QString phase, int vertices, int faces) {
          const auto legend =
              QString::fromUtf8(viewer_->scalar_bar_->GetTitle());
          check(primary->currentData() == "C:PRESS" &&
                    viewer_->array_combo_->currentData() == "C:PRESS" &&
                    viewer_->scalar_bar_->GetVisibility() && legend == "PRESS",
                phase + " field " + legend);
          auto grid = viewer_->geom_->GetOutput();
          auto pressure = grid->GetCellData()->GetArray("PRESS");
          auto temp = grid->GetPointData()->GetArray("TEMP");
          auto u = grid->GetPointData()->GetArray("U");
          auto frame = viewer_->current_time_step_index();
          check(pressure && temp && u &&
                    grid->GetNumberOfPoints() == vertices &&
                    grid->GetNumberOfCells() == faces,
                phase + QString(" points %1 faces %2")
                            .arg(grid->GetNumberOfPoints())
                            .arg(grid->GetNumberOfCells()));
          for (int j = 0; j < vertices; ++j) {
            double p[3];
            grid->GetPoint(j, p);
            data << phase << ',' << frame << ",node," << p[0] << ',' << p[1]
                 << ',' << p[2] << ",," << temp->GetComponent(j, 0) << ','
                 << u->GetComponent(j, 2) << '\n';
          }
          for (int j = 0; j < faces; ++j) {
            auto cell = grid->GetCell(j);
            check(cell->GetNumberOfPoints() == 4, "quad");
            double c[3] = {};
            for (int k = 0; k < 4; ++k) {
              double p[3];
              grid->GetPoint(cell->GetPointId(k), p);
              for (int axis = 0; axis < 3; ++axis)
                c[axis] += p[axis] / 4;
            }
            data << phase << ',' << frame << ",face," << c[0] << ',' << c[1]
                 << ',' << c[2] << ',' << pressure->GetComponent(j, 0)
                 << ",,\n";
          }
          data.flush();
          wait(660);
        };
        auto how = [&](QString method) {
          chooseList("resultGroupMethod", method);
        };
        auto kind = [&](QString category) {
          chooseList("resultGroupKind", category);
        };
        auto replace = [&] { button("resultGroupOp0"); };
        auto labels = [&](int instance, QString text) {
          select("resultGroupInstance", instance);
          input("resultGroupLabels", text);
        };
        mark("Load 步 0.5，选 PRESS。每侧四个相连单元，两侧使用相同的标签");
        choosePressure();
        select("caeFrame", 1);
        button("caeBack");
        record("all", 40, 36);
        mark(
            "工具 → 显示组 → 创建。单元 → 单元标签。选 West-1，键入 41 并替换");
        action("actionCreateDisplayGroup");
        kind("单元");
        labels(0, "41");
        replace();
        record("single", 8, 6);
        mark("增量为零时保留原图。改用 31:61:20，核对西侧 31 和 51");
        labels(0, "31:61:0");
        replace();
        record("invalid", 8, 6);
        labels(0, "31:61:20");
        replace();
        record("stride", 16, 12);
        button("resultGroupSave");
        name("Odd");
        mark("改选 East-1，键入 41,51。选择另存为 Core，视口仍为西侧");
        labels(1, "41,51");
        button("resultGroupSaveSelection");
        name("Core");
        record("saved", 16, 12);
        mark("添加东侧两相邻单元，内部公共面消失。切到 Load 末帧");
        button("resultGroupOp1");
        record("add", 28, 22);
        viewer_->set_time_step_index(2);
        wait();
        record("frame", 28, 22);
        mark(
            "部件实例选 West-1 并相交。再用全部做异或，检查两个层级的布尔运算");
        kind("部件实例");
        pick("West-1");
        button("resultGroupOp3");
        record("intersect", 16, 12);
        kind("全部");
        button("resultGroupOp4");
        record("invert", 36, 30);
        mark("单元 → 单元类型。筛选 C3D8R，同一块内的 C3D8 不应着色");
        kind("单元");
        how("单元类型");
        input("resultGroupFilter", "*8R");
        pick("C3D8R");
        replace();
        record("type", 32, 24);
        mark("材料指派 → Steel，核对 Head 和 Tail 两个截面的单元");
        how("材料指派");
        auto choices = qobject_cast<QListWidget *>(get("resultGroupItems"));
        check(choices->count() == 2 &&
                  choices->findItems("Obsolete", Qt::MatchExactly).empty(),
              "suppressed material");
        pick("Steel");
        replace();
        record("steel", 32, 24);
        mark("截面指派 → Head，核对两侧首格。已抑制的指派不应列出");
        how("截面指派");
        check(choices->count() == 3 &&
                  choices->findItems("Unused", Qt::MatchExactly).empty(),
              "suppressed section");
        pick("Head");
        replace();
        record("head", 16, 12);
        mark("单元集 → West-1.ENDS。替换为西侧首尾两个单元");
        how("单元集");
        pick("West-1.ENDS");
        replace();
        record("ends", 16, 12);
        mark("改用装配级 CENTRE 集。两侧仅保留中间两个单元，另存为 Middle");
        pick("CENTRE");
        replace();
        record("centre", 24, 20);
        button("resultGroupSave");
        name("Middle");
        mark("所有单元 → 替换。按标签范围 41:51 移除西侧中间两格");
        how("所有单元");
        replace();
        record("whole", 40, 36);
        how("单元标签");
        labels(0, "41:51");
        button("resultGroupOp2");
        record("remove", 36, 30);
        button("resultGroupDismiss");
        mark("管理器绘制 Core。新建视口绘制 Middle，切回检查单元选择互不干扰");
        manager();
        saved("Core");
        button("resultGroupPlot");
        closeManager();
        record("core", 12, 10);
        action("viewportCreate");
        record("inherit", 12, 10);
        manager();
        saved("Middle");
        button("resultGroupPlot");
        closeManager();
        record("both", 24, 20);
        action("selectViewport1");
        record("first", 12, 10);
        action("selectViewport2");
        action("viewportDeleteCurrent");
        mark("保存会话对象到 XML。删除后加载，再打开实例和单元均倒序的模拟库");
        transfer(true, xml);
        drop();
        transfer(false, xml);
        QFile reversed(dir + "/Reordered.odb");
        auto obj = QJsonDocument::fromJson(fileText(fixture).toUtf8()).object();
        obj["reorder"] = true;
        obj["instances"] = QJsonArray{"East-1", "West-1"};
        check(reversed.open(QIODevice::WriteOnly), "reorder");
        reversed.write(QJsonDocument(obj).toJson());
        reversed.close();
        open("Reordered.odb");
        choosePressure();
        select("caeFrame", 1);
        button("caeBack");
        mark("按保存名称绘制 Core。East-1 已移到左侧，41 和 51 仍应相连");
        manager();
        saved("Core");
        button("resultGroupPlot");
        record("reordered", 12, 10);
        mark("再绘制 Odd。倒序后的 West-1 只显示 31、51，最后绘制 Middle");
        saved("Odd");
        button("resultGroupPlot");
        record("odd", 16, 12);
        saved("Middle");
        button("resultGroupPlot");
        closeManager();
        record("restored", 24, 20);
        check(fileText(path) == fileText(fixture) && initial.size() == 1,
              "source");
        checkMcpFrame();
        qInfo("E06AH PASS element labels, types, sets, faces, Boolean "
              "operations, frames, viewports, reordered XML groups and MCP");
        qInfo("cae_ui_e06_elements PASS");
        return;
      }
      QFile trace(dir + "/groups.csv");
      check(trace.open(QIODevice::WriteOnly), "group trace");
      QTextStream csv(&trace);
      csv.setRealNumberPrecision(16);
      csv << "stage,frame,x,y,z,u3,temp\n";
      auto sample = [&](QString stage, int mask) {
        auto mesh = viewer_->geom_->GetOutput();
        auto u = mesh->GetPointData()->GetArray("U");
        auto t = mesh->GetPointData()->GetArray("TEMP");
        auto n = mesh->GetNumberOfPoints();
        check(n == (mask == 3 ? 16 : 8) && u && t &&
                  mesh->GetNumberOfCells() == n * 6 / 8,
              stage + " points " + QString::number(n));
        for (vtkIdType i = 0; i < n; ++i) {
          double p[3];
          mesh->GetPoint(i, p);
          check(mask & (p[0] < 2.2 ? 1 : 2), stage + " wrong instance");
          csv << stage << ',' << viewer_->current_time_step_index() << ','
              << p[0] << ',' << p[1] << ',' << p[2] << ','
              << u->GetComponent(i, 2) << ',' << t->GetComponent(i, 0) << '\n';
        }
        csv.flush();
        wait(660);
      };
      mark("选 Load 步 0.5 和 TEMP。工具 → 显示组 → 创建，按部件实例过滤 "
           "West-1");
      select("caePrimaryField", primary->findData("P:TEMP"));
      select("caeFrame", 1);
      button("caeBack");
      sample("all", 3);
      action("actionCreateDisplayGroup");
      input("resultGroupFilter", "W*");
      pick("West-1");
      mark("替换为 West-1。另存为保存当前视口，命名为 West");
      button("resultGroupOp0");
      sample("west", 1);
      button("resultGroupSave");
      name("West");
      mark("列表改选 East-1。选择另存为只保存所选实例，视口仍为西侧");
      input("resultGroupFilter", "");
      pick("East-1");
      button("resultGroupSaveSelection");
      name("East");
      sample("selection", 1);
      mark("添加东侧，再与东侧相交。切到 Load 步末帧，检查只显示东侧温度");
      button("resultGroupOp1");
      sample("union", 3);
      button("resultGroupOp3");
      sample("intersection", 2);
      viewer_->set_time_step_index(2);
      wait();
      sample("frame", 2);
      mark("项目选全部，异或反转到西侧。添加东侧后移除西侧，核对东侧");
      chooseList("resultGroupKind", "全部");
      button("resultGroupOp4");
      sample("invert", 1);
      chooseList("resultGroupKind", "部件实例");
      pick("East-1");
      button("resultGroupOp1");
      pick("West-1");
      button("resultGroupOp2");
      sample("remove", 2);
      button("resultGroupDismiss");
      mark("显示组管理器 → 绘制 West。添加 East，在下方实例列表移除 East");
      manager();
      saved("West");
      button("resultGroupPlot");
      sample("plot", 1);
      saved("East");
      button("resultGroupAdd");
      sample("add", 3);
      chooseList("plottedResultGroups", "East");
      button("resultGroupRemove");
      sample("detach", 1);
      mark("复制 West 并重命名为 Pair。编辑副本，添加东侧后确定");
      saved("West");
      button("resultGroupCopy");
      name("Copy");
      saved("Copy");
      button("resultGroupRename");
      name("Pair");
      saved("Pair");
      button("resultGroupEdit");
      pick("East-1");
      button("resultGroupOp1");
      button("resultGroupOK");
      saved("Pair");
      button("resultGroupPlot");
      sample("edit", 3);
      mark("再次编辑 Pair，移除 West-1 后取消。组定义和视口应恢复");
      saved("Pair");
      button("resultGroupEdit");
      pick("West-1");
      button("resultGroupOp2");
      sample("preview", 2);
      button("resultGroupDismiss");
      sample("cancel", 3);
      saved("West");
      button("resultGroupPlot");
      closeManager();
      mark("新建视口并单独绘制 East。来回切换，左侧保留 West，右侧保留 East");
      action("viewportCreate");
      sample("inherited", 1);
      manager();
      saved("East");
      button("resultGroupPlot");
      closeManager();
      action("selectViewport1");
      sample("left", 1);
      action("selectViewport2");
      sample("right", 2);
      action("viewportDeleteCurrent");
      sample("leftAgain", 1);
      mark("文件 → 保存会话对象。勾选对象下的显示组，保存本轮全部三组到 XML");
      transfer(true, xml);
      check(fileText(xml).contains("West-1") &&
                fileText(xml).contains("East-1"),
            "xml groups");
      mark("加载同名设置时提示冲突，取消。再试损坏的文件，当前定义不变");
      transfer(false, xml);
      check(
          qobject_cast<QLabel *>(get("sessionNotice"))->text().contains("同名"),
          "conflict");
      button("sessionCancel");
      QFile bad(dir + "/bad.xml");
      check(bad.open(QIODevice::WriteOnly), "invalid XML");
      bad.write(fileText(xml).toUtf8().left(140));
      bad.close();
      transfer(false, bad.fileName());
      check(
          qobject_cast<QLabel *>(get("sessionNotice"))->text().contains("有效"),
          "invalid XML rejected");
      button("sessionCancel");
      sample("error", 1);
      mark("删除会话显示组，再从 XML 加载，重新绘制 East");
      drop();
      transfer(false, xml);
      manager();
      saved("East");
      button("resultGroupPlot");
      closeManager();
      sample("xml", 2);
      mark("保存会话对象到模型数据库，再保存工程。清空会话组后重开工程");
      transfer(true, {});
      check(display_groups_.contains("visualization/v1") &&
                readJobs() == initial && model_session_.revision() == rev,
            "stage groups");
      auto project = project_path_;
      check(save_project(project), "save groups");
      drop();
      display_groups_.remove("visualization/v1");
      check(load_project(project) &&
                display_groups_.contains("visualization/v1"),
            "restore project");
      // Reopening a project starts a new model session.
      args = scope();
      args["kind"] = "Jobs";
      const auto reopened = readJobs();
      check(initial.size() == 1 && reopened.size() == 1 &&
                reopened.first()["id"] == initial.first()["id"] &&
                reopened.first()["params"] == initial.first()["params"] &&
                reopened.first()["params"]["job_id"] == "example_domains",
            "archived job after reload");
      initial = reopened;
      rev = model_session_.revision();
      wait();
      mark("从模型数据库加载会话组。打开实例顺序相反的模拟库，按名称重新绘制 "
           "West");
      transfer(false, {});
      auto reversed = dir + "/Reversed.odb";
      QFile reverse(reversed);
      auto raw = fileText(fixture);
      check(raw.contains("\"West-1\",\"East-1\"") &&
                reverse.open(QIODevice::WriteOnly),
            "reverse fixture");
      reverse.write(
          raw.replace("\"West-1\",\"East-1\"", "\"East-1\",\"West-1\"")
              .toUtf8());
      reverse.close();
      open("Reversed.odb");
      select("caeFrame", 1);
      button("caeBack");
      manager();
      saved("West");
      button("resultGroupPlot");
      sample("reversed", 2);
      saved("Pair");
      button("resultGroupPlot");
      sample("restored", 3);
      closeManager();
      check(fileText(path) == fileText(fixture), "read only ODB");
      checkMcpFrame();
      qInfo("E06AG PASS saved display groups, Boolean operations, views, XML, "
            "project, reversed instances and MCP");
      qInfo("cae_ui_e06_groups PASS");
      return;
    }
    if (scenario == 73) {
      const auto source = QFileInfo(path).fileName();
      const auto anglePath = dir + "/axes/Angle.inp";
      const auto original = fileText(anglePath);
      const auto stamp = QFileInfo(anglePath).lastModified();
      QFile trace(dir + "/fields.csv");
      check(trace.open(QIODevice::WriteOnly), "deck trace");
      QTextStream out(&trace);
      out.setRealNumberPrecision(16);
      out << "stage,snapshot,x,y,z,u1,u2,u3,rf1,rf2,rf3,nt11\n";
      QStringList ids;
      auto field = [&](QString stage) {
        auto f = viewer_->current_file();
        if (!ids.contains(f))
          ids << f;
        auto surface = viewer_->geom_->GetOutput();
        auto data = surface->GetPointData();
        auto u = data->GetArray("U"), rf = data->GetArray("RF"),
             nt = data->GetArray("NT11");
        check(viewer_->current_time_step_index() == 1 &&
                  surface->GetNumberOfPoints() == 16 && u && rf && nt &&
                  !data->GetArray("__gmp_Na"),
              stage + " fields");
        for (vtkIdType i = 0; i < 16; ++i) {
          double p[3];
          surface->GetPoint(i, p);
          out << stage << ',' << ids.indexOf(f) << ',' << p[0] << ',' << p[1]
              << ',' << p[2];
          for (auto a : {u, rf})
            for (int j = 0; j < 3; ++j)
              out << ',' << a->GetComponent(i, j);
          out << ',' << nt->GetComponent(i, 0) << '\n';
        }
        out.flush();
        wait(800);
      };
      auto prepare = [&] {
        // MCP can reopen directly in the existing viewport.
        bool panel = false;
        for (auto fields : findChildren<QComboBox *>("caePrimaryField")) {
          if (!fields->isVisible())
            continue;
          select("caePrimaryField", fields->findData("P:U"));
          select("caeFrame", 1);
          button("caeBack");
          panel = true;
          break;
        }
        if (!panel) {
          viewer_->set_time_step_index(1);
          wait();
        }
        action("symbolDeformed");
        auto choose = [&](QString id, int i) {
          auto box = qobject_cast<QComboBox *>(get(id));
          check(i >= 0 && i < box->count(), id);
          box->setCurrentIndex(i);
          box->activated(i);
          wait(320);
        };
        choose("fieldType", 2);
        choose("fieldVector",
               qobject_cast<QComboBox *>(get("fieldVector"))->findData("U"));
        choose("fieldRefinement", 1);
      };
      auto apply = [&](QString expect, bool kept = false) {
        action("resultOptionsAction");
        auto bar =
            qobject_cast<QTabWidget *>(get("resultOptionsTabs"))->tabBar();
        click(bar, bar->tabRect(1).center());
        auto b = qobject_cast<QRadioButton *>(get("transformNodal"));
        check(b->isChecked() == kept, "snapshot mode " + expect);
        if (!kept)
          click(b, {9, b->height() / 2});
        auto text = qobject_cast<QLabel *>(get("transformDescription"))->text();
        check(text.contains(expect), text + " expected " + expect);
        if (expect.contains("12"))
          check(b->toolTip().contains("axes/Top Axis,Local.inp") &&
                    b->toolTip().split('\n').size() == 5,
                "inputs");
        wait(980);
        button("resultOptionsOK");
      };
      auto mcpOpen = [&] {
        auto reply = handle_mcp_bridge_rpc("open_odb", {{"odb_file", path}});
        check(reply["ok"].toBool() && reply["read_only"].toBool() &&
                  reply["time_step_count"].toInt() == 6 &&
                  readJobs() == initial && model_session_.revision() == rev,
              "read-only MCP open");
        wait();
      };
      auto edit = [&](QString text) {
        QFile f(anglePath);
        check(f.open(QIODevice::WriteOnly | QIODevice::Truncate),
              "fixture open");
        auto bytes = text.toUtf8();
        check(f.write(bytes) == bytes.size() && f.flush(), "fixture write");
        check(f.setFileTime(stamp, QFileDevice::FileModificationTime),
              "preserve mtime");
        f.close();
      };
      const QString valid = "5 个输入文件读取 12 个节点";
      mark("选择 Load 步 0.5，显示全局 U1。配套 INP "
           "通过嵌套引用和共用文件定义方向");
      prepare();
      field("global");
      mark("结果 → 选项 → 变换 → 节点。核对五个输入文件和十二个局部节点，应用 "
           "90° 方向");
      apply(valid);
      field("split");
      mark("MCP 只读重开。所有输入都未变化，复用原结果和已应用的节点模式");
      mcpOpen();
      check(viewer_->current_file() == cached, "same inputs");
      prepare();
      apply(valid, true);
      field("same");
      mark("在临时副本将角度从 90° 改成 0°，保留文件大小和时间。文件 → "
           "打开同一个库");
      edit(QString(original).replace("90.0", "00.0"));
      check(QFileInfo(anglePath).size() == original.toUtf8().size() &&
                QFileInfo(anglePath).lastModified() == stamp,
            "same size and time");
      open(source);
      auto changed = viewer_->current_file();
      check(changed != cached && QFile::copy(changed, dir + "/edited.e"),
            "changed include");
      mark("新快照从默认开始。再次选节点，对比两个实例上边缘的 U1 和箭头方向");
      prepare();
      apply(valid);
      field("edited");
      mark("令子文件引用自身，用 MCP "
           "重新打开。提示循环引用，整套节点结果回到全局方向");
      edit("*Include, input=axes/Angle.inp\n");
      mcpOpen();
      prepare();
      apply("循环引用");
      field("cycle");
      mark("引用文件缺失时显示文件名，不沿用上一次的方向，原始场仍能读取");
      edit("*Include, input=axes/Absent.inp\n");
      mcpOpen();
      prepare();
      apply("Absent.inp");
      field("missing");
      mark("参数表达式使用未支持的函数时停止计算局部方向，保留全局结果");
      edit("*Parameter\nangle=unknown(0)\n");
      mcpOpen();
      prepare();
      apply("表达式");
      field("unsupported");
      mark("修复临时输入，MCP 再次打开。回到最初的 90° "
           "变换，核对原场和局部读数");
      edit(original);
      mcpOpen();
      check(viewer_->current_file() == cached, "restored snapshot");
      prepare();
      apply(valid, true);
      field("restored");
      check(fileText(path) == fileText(fixture) &&
                fileText(anglePath) == original,
            "source unchanged");
      checkMcpFrame();
      qInfo("E06AE PASS five files, parameters, same-size edit, loop, missing, "
            "unsupported, restored and MCP");
      qInfo("cae_ui_e06_deck PASS");
      return;
    }
    if (scenario == 67) {
      auto command = findChild<QAction *>("closeOdbAction");
      auto file = findChild<QMenu *>("fileMenu");
      check(command && file &&
                file->actions().indexOf(command) ==
                    file->actions().indexOf(action_open_) + 1,
            "File Close ODB");
      const auto name = QFileInfo(path).fileName();
      auto otherPath = dir + "/MCP.odb";
      auto directory = [](QString file) {
        return QFileInfo(file).absoluteDir().absolutePath();
      };
      QFile trace(dir + "/lifecycle.csv");
      check(trace.open(QIODevice::WriteOnly), "trace");
      QTextStream out(&trace);
      out << "stage,db,viewports,updated,readers,frames,frame_details,cacheA,"
             "cacheB\n";
      auto state = [&] { return handle_mcp_bridge_rpc("get_state", {}); };
      QString other;
      auto record = [&](QString tag, QTreeWidgetItem *row = nullptr) {
        auto info = state();
        int readers = viewer_->reader_ ? 1 : 0;
        for (auto view : findChildren<VtkViewer *>("caePeerViewer"))
          if (view->reader_)
            ++readers;
        out << tag << ',' << (row ? row->text(0) : QString()) << ','
            << (row ? row->text(2) : QString()) << ','
            << (row ? row->text(1) : QString()) << ',' << readers << ','
            << info["time_step_count"].toInt() << ','
            << int(!info["frame_details"].toObject().isEmpty()) << ','
            << int(QFile::exists(cached)) << ',' << int(QFile::exists(other))
            << '\n';
        out.flush();
        check(info["ok"].toBool() && readJobs() == initial &&
                  model_session_.revision() == rev,
              tag + " model");
      };
      auto choose = [&](QString stage, QString label, QString views, int count,
                        QString current) {
        action("closeOdbAction");
        auto tree = qobject_cast<QTreeWidget *>(get("openOutputDatabases"));
        check(tree && tree->topLevelItemCount() == count &&
                  tree->currentItem() &&
                  tree->currentItem()->text(0) == current,
              stage + " default");
        auto row = tree->findItems(label, Qt::MatchExactly).value(0);
        auto input = QFileInfo(dir + "/" + label);
        check(row && row->toolTip(0) == input.canonicalFilePath() &&
                  row->text(1) ==
                      input.lastModified().toString("yyyy-MM-dd HH:mm:ss") &&
                  row->text(2) == views,
              stage + " source " + (row ? row->text(2) : "missing"));
        click(tree->viewport(), tree->visualItemRect(row).center());
        check(tree->currentItem() == row, stage + " selection");
        record(stage, row);
        wait(750);
      };
      auto blank = [&](VtkViewer *v) {
        return v->current_file().isEmpty() && !v->reader_ && !v->geom_ &&
               v->time_step_count() == 0 && !v->actor_->GetVisibility() &&
               !v->scalar_bar_->GetVisibility() && !v->array_combo_->count() &&
               !v->property("caeOdbSource").toBool();
      };
      mark("在模拟双实例库创建临时坐标系 Beam。文件关闭时应清除会话轴");
      button("caeBack");
      action("createSessionAxes");
      input("sessionAxesName", "Beam");
      button("sessionAxesNext");
      for (QString p : {".3,.5,1.25", ".3,1.5,1.25", "-.7,.5,1.25"}) {
        input("sessionAxesPoint", p);
        button("sessionAxesNext");
      }
      action("manageSessionAxes");
      check(qobject_cast<QTreeWidget *>(get("axesList"))->topLevelItemCount() ==
                1,
            "Beam");
      button("axesClose");
      mark("视口 → 创建两次。三个视口引用同一份场数据，各有独立读取器");
      action("viewportCreate");
      action("viewportCreate");
      auto peers = findChildren<VtkViewer *>("caePeerViewer");
      check(peers.size() == 2 && peers[0]->current_file() == cached &&
                peers[1]->current_file() == cached,
            "clone");
      vtkWeakPointer<vtkExodusIIReader> a1 = peers[0]->reader_.GetPointer(),
                                        a2 = peers[1]->reader_.GetPointer(),
                                        a3 = viewer_->reader_.GetPointer();
      check(a1 && a2 && a3 && a1 != a2, "readers");
      record("three");
      mark("用 MCP 在视口 3 打开第二个模拟库 MCP.odb。前两个视口保留首库");
      auto opened =
          handle_mcp_bridge_rpc("open_odb", {{"odb_file", otherPath}});
      other = viewer_->current_file();
      check(opened["ok"].toBool() && opened["read_only"].toBool() &&
                other != cached && !a3,
            "open MCP");
      select("caeFrame", 1);
      auto before = state();
      vtkWeakPointer<vtkExodusIIReader> b = viewer_->reader_.GetPointer();
      check(before["frame_details"].toObject()["step_time"] == .5,
            "second frame");
      mark("文件 → 关闭 ODB。核对更新时间和引用视口，选择首库后取消");
      choose("cancel", name, "视口 1、视口 2", 2, "MCP.odb");
      button("closeOdbCancel");
      check(a1 && a2 && b && QFile::exists(cached) && state() == before,
            "cancel");
      record("kept");
      mark("再次选择首库并确定。视口 1 和 2 清空，视口 3 保持在 Load 步时间 "
           "0.5");
      choose("confirm", name, "视口 1、视口 2", 2, "MCP.odb");
      button("closeOdbOk");
      check(!a1 && !a2 && b, QString("reader references %1 %2 %3")
                                 .arg(a1 ? a1->GetReferenceCount() : 0)
                                 .arg(a2 ? a2->GetReferenceCount() : 0)
                                 .arg(b ? b->GetReferenceCount() : 0));
      for (auto peer : peers)
        check(blank(peer), QString("clear %1 reader=%2 geometry=%3 frames=%4 "
                                   "actor=%5 bar=%6 arrays=%7 flag=%8")
                               .arg(peer->current_file())
                               .arg(bool(peer->reader_))
                               .arg(bool(peer->geom_))
                               .arg(peer->time_step_count())
                               .arg(peer->actor_->GetVisibility())
                               .arg(peer->scalar_bar_->GetVisibility())
                               .arg(peer->array_combo_->count())
                               .arg(peer->property("caeOdbSource").toBool()));
      check(!QFileInfo::exists(directory(cached)) && QFile::exists(other) &&
                state() == before &&
                viewer_->reader_.GetPointer() == b.GetPointer(),
            "isolation");
      auto sources = qobject_cast<QComboBox *>(get("caeDatabase"));
      check(sources && sources->findText(name, Qt::MatchContains) < 0 &&
                sources->currentText().contains("MCP.odb"),
            "selector");
      record("peers_closed");
      button("caeBack");
      mark("激活空白视口 1，确认不带入另一个库的结果，再切回视口 3");
      action("selectViewport1");
      check(blank(viewer_) && state()["frame_details"].toObject().isEmpty() &&
                !primary->isEnabled(),
            "blank activation");
      record("empty_active");
      action("selectViewport3");
      check(viewer_->current_file() == other &&
                state()["frame_details"] == before["frame_details"],
            "restored B");
      b = viewer_->reader_.GetPointer();
      mark("关闭当前库 MCP.odb。检查视口、坐标系管理器和 MCP 帧信息一并清空");
      action("manageSessionAxes");
      QPointer<QWidget> manager = get("coordinateManager");
      choose("active", "MCP.odb", "视口 3", 1, "MCP.odb");
      button("closeOdbOk");
      auto empty = state();
      check(!b && blank(viewer_) && (!manager || !manager->isVisible()) &&
                !command->isEnabled() && !QFileInfo::exists(directory(other)) &&
                !primary->isEnabled() && empty["time_step_count"] == 0 &&
                empty["active_frame_count"] == 0 &&
                empty["frame_details"].toObject().isEmpty(),
            "closed current");
      record("all_closed");
      mark("重新打开首库，从原文件重新读取。会话轴已清除，库内 Plate-45 仍在");
      open(name);
      auto fresh = viewer_->current_file();
      check(fresh != cached && QFile::exists(fresh) && command->isEnabled(),
            "fresh");
      button("caeBack");
      action("manageSessionAxes");
      auto axes = qobject_cast<QTreeWidget *>(get("axesList"));
      check(axes->topLevelItemCount() == 0, "fresh axis list");
      auto db = get("axesDatabase");
      click(db, {9, db->height() / 2});
      check(axes->topLevelItemCount() == 1 &&
                axes->currentItem()->text(0) == "Plate-45",
            "persistent axis");
      button("axesClose");
      mark("切到 MCP.odb，再关闭无人引用的首库。空白引用列表示没有视口在用");
      open("MCP.odb");
      select("caeFrame", 1);
      auto last = state();
      choose("unreferenced", name, "", 2, "MCP.odb");
      button("closeOdbOk");
      check(!QFileInfo::exists(directory(fresh)) && state() == last &&
                fileText(path) == fileText(fixture) &&
                fileText(otherPath) == fileText(fixture),
            "detached");
      record("detached_closed");
      button("caeBack");
      mark("MCP 回读仍打开的数据库，核对作业和模型版本，运行交换面板只读自测");
      check(last["frame_details"].toObject()["step_time"] == .5, "still open");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("E06Y PASS close ODB, cancel, weak reader lifetime, 3 viewports, "
            "inactive and active sources, reload and MCP");
      qInfo("cae_ui_e06_close_odb PASS");
      return;
    }
    if (scenario == 63 || scenario == 64 || scenario == 65 || scenario == 66 ||
        scenario == 68 || scenario == 69 || scenario == 70 || scenario == 71 ||
        scenario == 72) {
      auto radio = [&](QString id) {
        auto b = get(id);
        click(b, {9, b->height() / 2});
      };
      auto combo = [&](QString id, int i) {
        auto box = qobject_cast<QComboBox *>(get(id));
        check(box && i >= 0 && i < box->count(), id + QString::number(i));
        box->showPopup();
        wait(360);
        box->hidePopup();
        box->setCurrentIndex(i);
        box->activated(i);
        wait();
      };
      auto transparency = [&] {
        mark("选项 → "
             "通用，调低不透明度。符号选项中加长箭头，观察实体内部的张量符号");
        action("commonPlotOptions");
        auto common = qobject_cast<QTabWidget *>(get("superTabs"))->tabBar();
        click(common, common->tabRect(2).center());
        if (!qobject_cast<QCheckBox *>(get("superTranslucent"))->isChecked())
          radio("superTranslucent");
        qobject_cast<QSlider *>(get("opacitySlider"))->setValue(14);
        wait();
        button("superApply");
        button("superCancel");
        action("symbolOptionsAction");
        qobject_cast<QSlider *>(get("arrowSize"))->setValue(16);
        wait();
        button("symbolOK");
      };
      auto tensorGlyphs = [&] {
        auto actors = viewer_->renderer_->GetActors();
        actors->InitTraversal();
        vtkDataSet *data = nullptr;
        while (auto actor = actors->GetNextActor())
          if (auto glyph = vtkGlyph3DMapper::SafeDownCast(actor->GetMapper());
              glyph && actor->GetVisibility() && glyph->GetSourceIndexing())
            data = vtkDataSet::SafeDownCast(glyph->GetInputDataObject(0, 0));
        return data;
      };
      auto tensorSample = [&](QTextStream &out, QString stage, int n) {
        auto data = tensorGlyphs();
        check(std::abs(viewer_->actor_->GetProperty()->GetOpacity() - .14) <
                  1e-6,
              stage + " opacity");
        check(data && data->GetNumberOfPoints() == n,
              stage + " count " +
                  QString::number(data ? data->GetNumberOfPoints() : -1));
        auto dirs = data->GetPointData()->GetArray("SymbolDirection"),
             vals = data->GetPointData()->GetArray("SymbolValue");
        auto surf = viewer_->geom_->GetOutput();
        check(dirs && vals && surf->GetNumberOfCells() == 12,
              stage + " cell count");
        for (int i = 0; i < n; ++i) {
          double x[3], v[3];
          data->GetPoint(i, x);
          dirs->GetTuple(i, v);
          out << stage << ',' << viewer_->current_time_step_index();
          for (double a : x)
            out << ',' << a;
          for (double a : v)
            out << ',' << a;
          out << ',' << vals->GetComponent(i, 0);
          for (auto name : {"E11", "E22", "E12", "S11", "S12"}) {
            auto arr = surf->GetCellData()->GetArray(name);
            check(arr, QString("component ") + name);
            int count = 0;
            double first = 0;
            for (vtkIdType j = 0; j < surf->GetNumberOfCells(); ++j) {
              double bounds[6];
              surf->GetCellBounds(j, bounds);
              if ((bounds[0] < 2.2) != (x[0] < 2.2))
                continue;
              double a = arr->GetComponent(j, 0);
              if (!count)
                first = a;
              check(a == first, "surface disagreement");
              ++count;
            }
            check(count == 6, "cell sides");
            out << ',' << first;
          }
          out << '\n';
        }
        out.flush();
        wait(950);
      };
      if (scenario == 64 || scenario == 65 || scenario == 66 ||
          scenario == 68 || scenario == 69 || scenario == 70 ||
          scenario == 71 || scenario == 72) {
        mark("主变量选择节点位移 U。切到首帧，设置四倍变形显示");
        combo("caePrimaryField", primary->findData("P:U"));
        select("caeFrame", 0);
        if (!viewer_->deform_enable_->isChecked())
          button("caeDeform");
        qobject_cast<QDoubleSpinBox *>(get("caeScale"))->setValue(4);
        wait();
        button("caeBack");
        mark(scenario == 65
                 ? "绘图 → 符号 → 变形形状。选择反力 RF1，位移变量仍为 U"
                 : "绘图 → 符号 → 变形形状。先看全局 U1 分量和箭头起点");
        action("symbolDeformed");
        combo("fieldType", 2);
        auto variables = qobject_cast<QComboBox *>(get("fieldVector"));
        combo("fieldVector", variables->findData(scenario == 65 ? "RF" : "U"));
        combo("fieldRefinement", 1);
        QFile file(dir + (scenario == 66   ? "/manager.csv"
                          : scenario == 65 ? "/motion.csv"
                                           : "/vectors.csv"));
        check(file.open(QIODevice::WriteOnly), "trace");
        QTextStream out(&file);
        out.setRealNumberPrecision(16);
        out << "stage,frame,x,y,z,wx,wy,wz,ux,uy,uz,fx,fy,fz,nx,ny,nz,value\n";
        auto mapper =
            vtkDataSetMapper::SafeDownCast(viewer_->actor_->GetMapper());
        check(mapper, "surface mapper");
        auto sample = [&](QString stage) {
          auto actors = viewer_->renderer_->GetActors();
          actors->InitTraversal();
          vtkDataSet *data = nullptr;
          while (auto actor = actors->GetNextActor())
            if (auto glyph = vtkGlyph3DMapper::SafeDownCast(actor->GetMapper());
                glyph && actor->GetVisibility() && !glyph->GetSourceIndexing())
              data = vtkDataSet::SafeDownCast(glyph->GetInputDataObject(0, 0));
          auto current =
              vtkDataSetMapper::SafeDownCast(viewer_->actor_->GetMapper());
          check(current, stage + " current mapper");
          current->Update();
          auto shape = current->GetInput();
          auto raw = viewer_->geom_->GetOutput();
          check(shape && data && raw && shape->GetNumberOfPoints() == 16 &&
                    data->GetNumberOfPoints() == 16 &&
                    raw->GetNumberOfPoints() == 16,
                stage + " sizes");
          auto fields = data->GetPointData();
          auto u = shape->GetPointData()->GetArray("U"),
               f = shape->GetPointData()->GetArray("RF"),
               dirs = fields->GetArray("SymbolDirection"),
               vals = fields->GetArray("SymbolValue");
          check(u && f && dirs && vals &&
                    viewer_->deform_vector_->currentData() == "U" &&
                    (scenario == 65 || scenario == 70 ||
                     viewer_->deform_scale_->value() == 4),
                stage + " vectors " +
                    viewer_->deform_vector_->currentData().toString() +
                    " scale " +
                    QString::number(viewer_->deform_scale_->value()));
          for (int i = 0; i < 16; ++i) {
            double x[3], p[3], anchor[3];
            raw->GetPoint(i, x);
            shape->GetPoint(i, p);
            data->GetPoint(i, anchor);
            out << stage << ',' << viewer_->current_time_step_index();
            for (double a : x)
              out << ',' << a;
            for (int j = 0; j < 3; ++j) {
              check(std::abs(p[j] - anchor[j]) < 1e-6, stage + " glyph origin");
              out << ',' << p[j];
            }
            for (auto arr : {u, f, dirs})
              for (int j = 0; j < 3; ++j)
                out << ',' << arr->GetComponent(i, j);
            out << ',' << vals->GetComponent(i, 0) << '\n';
          }
          out.flush();
          wait(800);
        };
        auto transform = [&](int row, QString title, bool effects = true) {
          action("resultOptionsAction");
          auto bar =
              qobject_cast<QTabWidget *>(get("resultOptionsTabs"))->tabBar();
          check(bar->count() == 3 && bar->tabText(0) == "复数形式" &&
                    bar->tabText(1) == "变换" && bar->tabText(2) == "计算",
                "vector transform tab");
          click(bar, bar->tabRect(1).center());
          if (row < 0)
            radio("transformDefault");
          else {
            radio("transformUser");
            auto list = qobject_cast<QListWidget *>(get("transformSystems"));
            check(list->count() > row && list->item(row)->text() == title,
                  "system " + title);
            click(list->viewport(),
                  list->visualItemRect(list->item(row)).center());
            auto use = qobject_cast<QCheckBox *>(get("transformDeformation"));
            if (scenario == 65 && row == 2 && effects &&
                viewer_->current_time_step_index() == 0)
              check(use->isChecked(), "include default");
            if (use->isChecked() != effects)
              radio("transformDeformation");
          }
          button("resultOptionsOK");
        };
        auto tree = results_navigation_tree_;
        auto find = [&](QString name) {
          auto items =
              tree->findItems(name, Qt::MatchExactly | Qt::MatchRecursive, 0);
          check(items.size() == 1, "unique tree axis " + name);
          auto item = items.first();
          tree->scrollToItem(item);
          wait(340);
          return item;
        };
        auto pick = [&](QString name) {
          auto item = find(name);
          click(tree->viewport(), tree->visualItemRect(item).center());
        };
        auto context = [&](QString key) {
          auto item = tree->currentItem();
          check(item, "tree selection");
          QMenu menu(this);
          build_results_navigation_menu(&menu, item);
          auto a = menu.findChild<QAction *>(key);
          check(a && a->isEnabled(), "menu " + key);
          if (item->text(0) == "Plate-45")
            check(!menu.findChild<QAction *>("axesDelete") &&
                      !menu.findChild<QAction *>("axesRename"),
                  "immutable datum");
          menu.popup(tree->viewport()->mapToGlobal(
              tree->visualItemRect(item).center()));
          menu.setActiveAction(a);
          wait(780);
          menu.close();
          a->trigger();
          wait();
        };
        if (scenario == 68 || scenario == 69 || scenario == 71 ||
            scenario == 72) {
          for (int i = 0; i < primary->count(); ++i)
            check(!primary->itemText(i).contains("__gmp_"), "hidden metadata");
          auto create = [&](QString name, QString type, QStringList points) {
            action("createSessionAxes");
            input("sessionAxesName", name);
            radio(type);
            button("sessionAxesNext");
            for (int i = 0; i < 3; i++) {
              auto label = qobject_cast<QLabel *>(get("sessionAxesPrompt"));
              check(label && label->text().contains(
                                 QStringList{"原点", "R 轴", "R–θ"}[i]),
                    "polar prompt");
              input("sessionAxesPoint", points[i]);
              button("sessionAxesNext");
            }
            auto props = viewer_->renderer_->GetViewProps();
            props->InitTraversal();
            bool found = false;
            while (auto prop = props->GetNextProp()) {
              auto a = vtkAxesActor::SafeDownCast(prop);
              if (a && a->GetUserMatrix() && a->GetVisibility() &&
                  QString::fromUtf8(a->GetXAxisLabelText()) == "R" &&
                  QString::fromUtf8(a->GetYAxisLabelText()) == "θ" &&
                  QString::fromUtf8(a->GetZAxisLabelText()) ==
                      (type == "axesSpherical" ? "φ" : "Z"))
                found = true;
            }
            check(found, "polar labels");
          };
          auto options = [&] {
            action("resultOptionsAction");
            auto bar =
                qobject_cast<QTabWidget *>(get("resultOptionsTabs"))->tabBar();
            click(bar, bar->tabRect(1).center());
            return qobject_cast<QListWidget *>(get("transformSystems"));
          };
          if (scenario == 72) {
            auto description = [&] {
              return qobject_cast<QLabel *>(get("transformDescription"))
                  ->text();
            };
            auto selectNodal = [&] {
              auto list = options();
              radio("transformNodal");
              check(!list->isEnabled() && !get("transformPick")->isEnabled() &&
                        !get("transformFilter")->isEnabled() &&
                        !get("transformDeformation")->isEnabled() &&
                        !get("rigidPrimary")->isEnabled(),
                    "nodal controls");
              check(description().contains("12 个节点"), description());
            };
            sample("global");
            mark("结果 → 选项 → 变换 → 节点。检查同名 INP 中的 12 "
                 "个节点，取消后 U1 仍是全局 X");
            selectNodal();
            button("resultOptionsCancel");
            sample("cancel");
            mark("再次选择节点并应用。局部 U1 "
                 "沿预定义方向，未定义的四个节点仍沿全局 X");
            selectNodal();
            button("resultOptionsApply");
            sample("local");
            button("resultOptionsCancel");
            mark("切换 U2 和 "
                 "U3。两个实例的节点号重复，分别检查直角、圆柱与球坐标分量");
            combo("fieldRefinement", 2);
            sample("second");
            combo("fieldRefinement", 3);
            sample("third");
            mark("切到第二帧。局部方向固定在初始位置，箭头起点仍按四倍全局位移"
                 "移动");
            viewer_->set_time_step_index(1);
            wait();
            combo("fieldRefinement", 1);
            sample("next");
            mark("重开选项，检查节点模式保留。切到用户指定并选 "
                 "Plate-45，取消后仍用原方向");
            auto list = options();
            check(qobject_cast<QRadioButton *>(get("transformNodal"))
                      ->isChecked(),
                  "saved nodal");
            radio("transformUser");
            click(list->viewport(),
                  list->visualItemRect(list->item(1)).center());
            button("resultOptionsCancel");
            sample("retained");
            mark("应用用户指定的 "
                 "Plate-45。比较统一旋转与节点局部变换，再切回节点");
            transform(1, "* Plate-45");
            sample("plate");
            selectNodal();
            button("resultOptionsOK");
            mark("切换到复反力 RF1。查看投影实部，再推进谐波动画到 90° "
                 "检查负虚部");
            combo("fieldVector", variables->findData("RF"));
            combo("fieldRefinement", 1);
            sample("rf");
            action("animateHarmonic");
            button("movieFirst");
            for (int i = 0; i < 3; ++i)
              button("movieNext");
            sample("harmonic");
            button("movieDone");
            mark("节点张量 NT "
                 "选择三个直接分量。比较各节点的成对箭头和所在方向的张量读数");
            action("symbolUndeformed");
            combo("fieldType", 2);
            combo("fieldVector", variables->findData("tensor:P:NT"));
            combo("fieldRefinement", 5);
            QFile nodeFile(dir + "/tensors.csv");
            check(nodeFile.open(QIODevice::WriteOnly), "nodal tensors");
            QTextStream tensors(&nodeFile);
            tensors.setRealNumberPrecision(16);
            tensors << "x,y,z,nx,ny,nz,value,NT11,NT22,NT33,NT12,NT13,NT23\n";
            auto data = tensorGlyphs();
            auto surface = viewer_->geom_->GetOutput();
            check(data && data->GetNumberOfPoints() == 96,
                  "nodal tensor arrows");
            auto dirs = data->GetPointData()->GetArray("SymbolDirection");
            auto vals = data->GetPointData()->GetArray("SymbolValue");
            check(dirs && vals, "nodal tensor arrays");
            for (int i = 0; i < 96; ++i) {
              double x[3], dir[3];
              data->GetPoint(i, x);
              dirs->GetTuple(i, dir);
              auto id = surface->FindPoint(x);
              check(id >= 0, "nodal tensor location");
              tensors << x[0] << ',' << x[1] << ',' << x[2] << ',' << dir[0]
                      << ',' << dir[1] << ',' << dir[2] << ','
                      << vals->GetComponent(i, 0);
              for (auto name :
                   {"NT11", "NT22", "NT33", "NT12", "NT13", "NT23"}) {
                auto component = surface->GetPointData()->GetArray(name);
                check(component, "nodal tensor component");
                tensors << ',' << component->GetComponent(id, 0);
              }
              tensors << '\n';
            }
            tensors.flush();
            wait();
            mark("显示单元形心工程应变 E "
                 "的直接分量。节点模式保留各单元原有的材料方向");
            combo("fieldVector", variables->findData("tensor:C:E"));
            combo("fieldRefinement", 5);
            transparency();
            QFile centers(dir + "/centers.csv");
            check(centers.open(QIODevice::WriteOnly), "nodal centers");
            QTextStream trace(&centers);
            trace.setRealNumberPrecision(16);
            trace << "stage,frame,x,y,z,nx,ny,nz,value,E11,E22,E12,S11,S12\n";
            tensorSample(trace, "nodal", 12);
            mark("恢复默认，单元形心的 E、S "
                 "和方向均应不变，节点位移恢复全局坐标");
            transform(-1, {});
            tensorSample(trace, "default", 12);
            action("symbolDeformed");
            combo("fieldType", 2);
            combo("fieldVector", variables->findData("U"));
            combo("fieldRefinement", 1);
            sample("reset");
            auto fallback = [&] {
              viewer_->set_time_step_index(1);
              wait();
              auto surface = viewer_->geom_->GetOutput();
              auto u = surface->GetPointData()->GetArray("U");
              check(u && u->GetNumberOfTuples() == 16, "global fallback nodes");
              for (int i = 0; i < 16; ++i) {
                auto scale = surface->GetPoint(i)[0] < 2.2 ? 2. : 4.;
                for (int j = 0; j < 3; ++j)
                  check(std::abs(u->GetComponent(i, j) -
                                 scale * std::array<double, 3>{.05, -.025,
                                                               .04}[j]) < 1e-6,
                        "fallback global U");
              }
            };
            mark("打开带重复节点变换的模拟库。方向整组停用，说明冲突，保留可用"
                 "的全局结果");
            open("MCP.odb");
            options();
            radio("transformNodal");
            check(description().contains("重复变换"), description());
            button("resultOptionsOK");
            fallback();
            mark("打开没有配套 INP "
                 "的库。节点选项说明全局回退，文件之间不继承前一库的方向");
            open("Other.odb");
            options();
            check(qobject_cast<QRadioButton *>(get("transformDefault"))
                      ->isChecked(),
                  "db isolation");
            radio("transformNodal");
            check(description().contains("未从同名"), description());
            button("resultOptionsOK");
            fallback();

            check(fileText(path) == fileText(fixture) &&
                      fileText(dir + "/模拟双实例.inp") ==
                          fileText(root + "/../docs/p0-e06ad/nodal.inp"),
                  "read only");
            checkMcpFrame();
            qInfo("E06AD PASS fixed R/C/S, repeated node labels, global "
                  "fallback, complex RF, element axes, duplicate rejection, "
                  "missing deck and MCP");
            qInfo("cae_ui_e06_nodal PASS");
            return;
          }
          if (scenario == 71) {
            auto widget = viewer_->vtk_widget_;
            auto project = [&](double x, double y, double z) {
              auto renderer = viewer_->renderer_;
              auto size = viewer_->render_window_->GetSize();
              renderer->SetWorldPoint(x, y, z, 1);
              renderer->WorldToDisplay();
              auto q = renderer->GetDisplayPoint();
              QPoint pt(qRound(q[0] * widget->width() / size[0]),
                        widget->height() - 1 -
                            qRound(q[1] * widget->height() / size[1]));
              check(widget->rect().contains(pt),
                    "axes on screen " + QString::number(pt.x()) + "," +
                        QString::number(pt.y()));
              return pt;
            };
            auto inspect = [&](int count, QStringList names) {
              auto props = viewer_->renderer_->GetViewProps();
              props->InitTraversal();
              int axes = 0, red = 0;
              QStringList titles;
              while (auto prop = props->GetNextProp()) {
                if (!prop->GetVisibility())
                  continue;
                if (auto a = vtkAxesActor::SafeDownCast(prop);
                    a && a->GetUserMatrix()) {
                  ++axes;
                  if (a->GetYAxisShaftProperty()->GetColor()[0] > .99)
                    ++red;
                }
                if (auto label = vtkBillboardTextActor3D::SafeDownCast(prop))
                  titles << QString::fromUtf8(label->GetInput());
              }
              titles.sort();
              names.sort();
              check(axes == count && red == names.size() && titles == names,
                    "axis count " + QString::number(axes) + " red " +
                        QString::number(red) + " titles " + titles.join(","));
            };
            auto hover = [&](QPoint pt) {
              auto global = widget->mapToGlobal(pt);
              pointer = mapFromGlobal(global);
              QMouseEvent e(QEvent::MouseMove, pt, global, Qt::NoButton,
                            Qt::NoButton, Qt::NoModifier);
              QApplication::sendEvent(widget, &e);
              wait(740);
            };
            auto filter = [&](QString text) {
              input("transformFilter", text);
              QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
              QApplication::sendEvent(get("transformFilter"), &enter);
              wait();
            };
            sample("raw");
            mark("结果 → 选项 → "
                 "变换。默认模式禁用拾取，用户指定模式提示先显示坐标系");
            auto list = options();
            check(!get("transformPick")->isEnabled(), "default mode");
            radio("transformUser");
            button("transformPick");
            check(qobject_cast<QLabel *>(get("transformWarning"))
                      ->text()
                      .contains("结果树"),
                  "empty viewport");
            button("resultOptionsCancel");
            mark("工具 → 坐标系 → 创建。建立会话圆柱系 Ring，检查轴线拾取");
            create("Ring", "axesCylindrical",
                   {"1.75,0.5,1", "2.75,0.5,1", "1.75,1.5,1"});
            list = options();
            radio("transformUser");
            button("transformPick");
            auto ring = project(1.99, .5, 1);
            hover(ring);
            inspect(1, {"Ring"});
            click(widget, ring);
            check(list->isVisible() && list->currentRow() == 4, "session hit");
            mark("选择只回填列表。取消结果选项，检查 U1 仍沿全局 X");
            button("resultOptionsCancel");
            sample("cancel");
            mark("在结果树用 Plate-45 替换会话轴，再添加 Sphere。Tube "
                 "保持隐藏");
            navigation_tabs_->setCurrentIndex(1);
            wait();
            pick("Plate-45");
            context("axesReplace");
            pick("Sphere");
            context("axesAdd");
            inspect(2, {});
            list = options();
            radio("transformAngular");
            mark("角度模式排除直角系与隐藏轴。点重叠原点，只选中球坐标系 "
                 "Sphere");
            button("transformPick");
            auto center = project(1, -.5, .25);
            hover(center);
            inspect(2, {"Sphere"});
            click(widget, center);
            check(list->isVisible() && list->currentRow() == 2, "angular hit");
            button("resultOptionsCancel");
            mark("添加圆柱系 "
                 "Tube。用户指定模式下，空白点击不提交，悬停预亮三个重叠轴");
            pick("Tube");
            context("axesAdd");
            list = options();
            radio("transformUser");
            auto tracking = widget->hasMouseTracking();
            auto cursor = widget->cursor().shape();
            button("transformPick");
            click(widget, {9, 9});
            check(!get("axisPickOK")->isEnabled(), "miss");
            hover(center);
            inspect(3, {"Plate-45", "Sphere", "Tube"});
            mark("单击进入消歧。上一个从 Plate-45 回绕到 "
                 "Tube，下一个回到首项");
            click(widget, center);
            inspect(3, {"Plate-45"});
            button("axisPickPrevious");
            inspect(3, {"Tube"});
            button("axisPickNext");
            inspect(3, {"Plate-45"});
            mark("按 Esc 退出拾取。恢复原列表、鼠标和显示集合");
            QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QApplication::sendEvent(widget, &escape);
            wait();
            check(list->isVisible() && list->currentRow() == 0 &&
                      widget->hasMouseTracking() == tracking &&
                      widget->cursor().shape() == cursor,
                  "restore picker");
            inspect(3, {});
            mark("输入 Pl* 并回车，点同一原点。仅 Plate-45 可选");
            filter("Pl*");
            button("transformPick");
            hover(center);
            inspect(3, {"Plate-45"});
            click(widget, center);
            check(list->isVisible() && list->currentRow() == 1,
                  "filtered pick");
            filter("");
            mark("切换角度模式，点同一原点。球系与圆柱系之间切换，选 Tube "
                 "并确定");
            radio("transformAngular");
            button("transformPick");
            click(widget, center);
            inspect(3, {"Sphere"});
            button("axisPickNext");
            inspect(3, {"Tube"});
            button("axisPickOK");
            check(list->isVisible() && list->currentRow() == 3,
                  "cycle confirm");
            auto applyButton = get("resultOptionsApply");
            check(rect().contains(mapFromGlobal(applyButton->mapToGlobal(
                      applyButton->rect().bottomRight()))),
                  "apply inside workspace");
            sample("pending");
            mark("应用角度变换。U1 "
                 "显示距圆柱轴的半径变化，变形图仍使用四倍位移");
            button("resultOptionsApply");
            sample("tube");
            button("resultOptionsCancel");
            inspect(1, {});
            mark("重新添加球系，右键打开消歧菜单，切换候选后用中键确认");
            pick("Sphere");
            context("axesAdd");
            list = options();
            button("transformPick");
            click(widget, center);
            auto send = [&](Qt::MouseButton key) {
              for (auto type :
                   {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                QMouseEvent e(type, center, widget->mapToGlobal(center), key,
                              type == QEvent::MouseButtonPress ? key
                                                               : Qt::NoButton,
                              Qt::NoModifier);
                QApplication::sendEvent(widget, &e);
              }
              wait();
            };
            send(Qt::RightButton);
            auto menu =
                qobject_cast<QMenu *>(QApplication::activePopupWidget());
            check(menu && menu->actions().size() == 4, "context cycle");
            auto next = menu->actions().at(1);
            menu->close();
            next->trigger();
            wait();
            inspect(2, {"Tube"});
            send(Qt::MiddleButton);
            check(list->isVisible() && list->currentRow() == 3,
                  "middle confirm");
            button("resultOptionsCancel");
            sample("retained");
            mark("消歧过程中打开第二个数据库。关闭旧提示和草稿，检查没有跨库"
                 "继承");
            options();
            button("transformPick");
            click(widget, center);
            inspect(2, {"Sphere"});
            open("MCP.odb");
            // This tour pumps events in a tight loop without returning to
            // QApplication::exec. Flush deferred destruction before checking
            // ownership.
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            check(viewer_->current_file() != cached, "change odb");
            check(!findChild<QWidget *>("axisPickPrompt"), "stale picker");
            check(!findChild<QWidget *>("resultOptions"), "stale options");
            check(fileText(path) == fileText(fixture), "preserved input");
            inspect(0, {});
            list = options();
            check(list->count() == 4 && !get("transformPick")->isEnabled(),
                  "new database");
            button("resultOptionsCancel");
            viewer_->set_time_step_index(1);
            wait();
            checkMcpFrame();
            qInfo("E06AC PASS visible axes, shaft, shared origin, filter, "
                  "cycle, Esc, OK, menu, middle, apply, database and MCP");
            qInfo("cae_ui_e06_pick_axes PASS");
            return;
          }
          if (scenario == 69) {
            auto choose = [&](QListWidget *list, int row, QString text) {
              auto item = list->item(row);
              check(item && !item->isHidden() && item->text() == text,
                    "available " + text);
              click(list->viewport(), list->visualItemRect(item).center());
            };
            sample("raw");
            mark("工具 → 坐标系 → 创建。建立圆柱系 "
                 "Seam，让一组节点跨越方位角的正负 π 分界");
            create("Seam", "axesCylindrical",
                   {"2.15,-0.01,0", "3.15,-0.01,0", "2.15,0.99,0"});
            mark("先按用户指定投影 U2，读取沿当前切线的位移长度");
            transform(4, "Seam");
            combo("fieldRefinement", 2);
            sample("tangent");
            mark("结果 → 选项 → 变换 → "
                 "角度。列表只保留圆柱和球坐标系，星号表示库内坐标系");
            auto list = options();
            radio("transformAngular");
            check(list->count() == 5 && list->item(0)->isHidden() &&
                      list->item(1)->isHidden() && !list->item(2)->isHidden() &&
                      !list->item(3)->isHidden() &&
                      !get("transformDeformation")->isEnabled(),
                  "curved only");
            choose(list, 4, "Seam");
            button("resultOptionsApply");
            sample("seam");
            mark("过滤 Plate* 并回车。直角系不可选，应用时保留先前的角度读数");
            input("transformFilter", "Plate*");
            QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent(get("transformFilter"), &enter);
            wait();
            check(list->currentRow() < 0, "empty angular list");
            button("resultOptionsApply");
            check(!qobject_cast<QLabel *>(get("transformWarning"))
                       ->text()
                       .isEmpty(),
                  "missing frame");
            button("resultOptionsCancel");
            sample("reject");
            mark("重新打开选项。试选球坐标系再取消，确认已应用的 Seam 保留");
            list = options();
            check(qobject_cast<QRadioButton *>(get("transformAngular"))
                          ->isChecked() &&
                      list->currentRow() == 4,
                  "remember");
            choose(list, 2, "* Sphere");
            button("resultOptionsCancel");
            sample("cancel");
            mark("切至主变量 U2 云图。图例标明弧度和 "
                 "AT，变形仍按四倍全局位移显示");
            combo("fieldType", 0);
            QFile contours(dir + "/contours.csv");
            check(contours.open(QIODevice::WriteOnly), "contours");
            QTextStream rows(&contours);
            rows.setRealNumberPrecision(16);
            rows << "stage,frame,x,y,z,value,low,high\n";
            auto contour = [&](QString tag, QString title) {
              auto plot =
                  vtkDataSetMapper::SafeDownCast(viewer_->actor_->GetMapper());
              check(plot && plot->GetArrayName() && plot->GetScalarVisibility(),
                    tag + " contour");
              plot->Update();
              auto data = plot->GetInput();
              auto arr = data->GetPointData()->GetArray(plot->GetArrayName());
              auto caption =
                  QString::fromUtf8(viewer_->scalar_bar_->GetTitle());
              check(caption == title && arr && arr->GetNumberOfTuples() == 16,
                    tag + " title " + caption);
              auto raw = viewer_->geom_->GetOutput();
              for (int i = 0; i < 16; ++i) {
                double p[3];
                raw->GetPoint(i, p);
                const auto index = plot->GetArrayComponent();
                double value = index < 0 ? vtkMath::Norm(arr->GetTuple(i))
                                         : arr->GetComponent(i, index);
                rows << tag << ',' << viewer_->current_time_step_index();
                for (double x : p)
                  rows << ',' << x;
                rows << ',' << value << ',' << plot->GetScalarRange()[0] << ','
                     << plot->GetScalarRange()[1] << '\n';
              }
              rows.flush();
              wait(900);
            };
            combo("fieldRefinement", 2);
            contour("seam", "U2 [rad]\n(AT: Seam)");
            mark("选择 Magnitude。总位移保持长度单位，角度分量不参与模长计算");
            combo("fieldRefinement", 0);
            contour("magnitude", "|U|");
            mark("选择库内圆柱系 Tube。依次查看半径差、方位角差和沿轴位移");
            list = options();
            choose(list, 3, "* Tube");
            button("resultOptionsOK");
            for (int i = 1; i <= 3; ++i) {
              combo("fieldRefinement", i);
              contour("tube" + QString::number(i),
                      "U" + QString::number(i) + (i == 2 ? " [rad]" : "") +
                          "\n(AT: Tube)");
            }
            mark("切换到库内球坐标系 Sphere，查看 U3 仰角变化，再切至第二帧");
            list = options();
            choose(list, 2, "* Sphere");
            button("resultOptionsOK");
            contour("sphere", "U3 [rad]\n(AT: Sphere)");
            viewer_->set_time_step_index(1);
            wait();
            contour("next", "U3 [rad]\n(AT: Sphere)");
            mark("主变量改为 COORD。读取当前球半径、方位角和仰角");
            combo("caePrimaryField", primary->findData("P:COORD"));
            for (int i = 1; i <= 3; ++i) {
              combo("fieldRefinement", i);
              contour("coord" + QString::number(i),
                      "COORD" + QString::number(i) + (i == 1 ? "" : " [rad]") +
                          "\n(AT: Sphere)");
            }
            mark("改选反力 "
                 "RF1。力保持全局分量，不混入角度。检查字段列表中没有内部数"
                 "组");
            combo("caePrimaryField", primary->findData("P:RF"));
            combo("fieldRefinement", 1);
            contour("reaction", "RF1");
            for (int i = 0; i < primary->count(); ++i)
              check(!primary->itemText(i).contains("__gmp_"), "internal");
            mark("切回 U3 符号图，观察第二帧球面仰角差和局部箭头方向");
            combo("fieldType", 2);
            combo("fieldRefinement", 3);
            sample("sphere");
            mark("恢复默认。检查 U3 箭头回到全局方向，原位移和反力不变");
            transform(-1, "");
            sample("reset");
            checkMcpFrame();
            qInfo("E06AA PASS angular U, COORD, branch cut, AT labels, "
                  "unchanged magnitude, RF, scale and MCP");
            qInfo("cae_ui_e06_angular PASS");
            return;
          }
          sample("default");
          mark("工具 → 坐标系 → 创建。固定圆柱坐标系 Ring，输入原点、R 轴点和 "
               "R–θ 面点");
          create("Ring", "axesCylindrical", {"0,0,0", "1,0,0", "0,1,0"});
          mark("结果 → 选项 → 变换。关闭变形影响，按原位置投影 "
               "U1。极轴处采用零角方向");
          transform(4, "Ring", false);
          sample("ringRest");
          mark("勾选变形影响。方向按真实位移更新，箭头起点仍在四倍变形图上");
          transform(4, "Ring");
          sample("ring");
          mark("切换到 U2，观察各节点沿本地圆周切线的分量");
          combo("fieldRefinement", 2);
          sample("hoop");
          mark("创建球坐标系 Ball，球心取两实例之间。第三轴标记为 φ");
          action("hideSessionAxes");
          create("Ball", "axesSpherical",
                 {"2.15,.5,.25", "3.15,.5,.25", "2.15,1.5,.25"});
          mark("坐标系管理器核对会话中的球和圆柱类型。切到当前 ODB "
               "查看已存类型");
          action("manageSessionAxes");
          auto list = qobject_cast<QTreeWidget *>(get("axesList"));
          auto types = [&](QStringList expected) {
            QStringList actual;
            for (int i = 0; i < list->topLevelItemCount(); ++i)
              actual << list->topLevelItem(i)->text(0) + "/" +
                            list->topLevelItem(i)->text(1);
            check(actual == expected, "types " + actual.join(","));
            wait(720);
          };
          types({"Ball/球", "Ring/圆柱"});
          radio("axesDatabase");
          types({"Plate-45/直角", "Sphere/球", "Tube/圆柱"});
          button("axesClose");
          mark("选择 Ball。查看球面第三分量 U3，再排除变形影响作比较");
          transform(4, "Ball");
          combo("fieldRefinement", 3);
          sample("ball");
          transform(4, "Ball", false);
          sample("ballRest");
          mark("选择跟随单个节点的球坐标系 "
               "Track。拾取原坐标 (0,0,1) 节点，球心按真实位移移动");
          action("hideSessionAxes");
          action("createSessionAxes");
          input("sessionAxesName", "Track");
          radio("axesSingle");
          radio("axesSpherical");
          button("sessionAxesNext");
          auto renderer = viewer_->renderer_;
          auto widget = viewer_->vtk_widget_;
          auto size = viewer_->render_window_->GetSize();
          renderer->SetWorldPoint(.2, -.1, 1.16, 1);
          renderer->WorldToDisplay();
          auto q = renderer->GetDisplayPoint();
          QPoint pixel(qRound(q[0] * widget->width() / size[0]),
                       widget->height() - 1 -
                           qRound(q[1] * widget->height() / size[1]));
          check(widget->rect().contains(pixel), "Track node on screen");
          click(widget, pixel);
          transform(6, "Track");
          sample("track");
          mark("选择库内圆柱系 Tube。极轴转向全局 X，U3 应等于全局 X 分量");
          transform(3, "* Tube");
          sample("tube");
          mark("切换至库内球坐标系 Sphere 和第二帧。查看复反力 RF 的径向实部");
          transform(2, "* Sphere");
          viewer_->set_time_step_index(1);
          wait();
          combo("fieldVector", variables->findData("RF"));
          combo("fieldRefinement", 1);
          sample("sphere");
          mark("谐波动画推进到 90°。核对局部反力负虚部与世界坐标箭头");
          action("animateHarmonic");
          button("movieFirst");
          for (int i = 0; i < 3; ++i)
            button("movieNext");
          sample("harmonic");
          button("movieDone");
          mark("切到未变形形状上的工程应变 "
               "E，显示三个直接分量。降低不透明度观察单元内部");
          action("symbolUndeformed");
          combo("fieldType", 2);
          combo("fieldVector", variables->findData("tensor:C:E"));
          combo("fieldRefinement", 5);
          transparency();
          QFile tensorFile(dir + "/centers.csv");
          check(tensorFile.open(QIODevice::WriteOnly), "centers");
          QTextStream trace(&tensorFile);
          trace.setRealNumberPrecision(16);
          trace << "stage,frame,x,y,z,nx,ny,nz,value,E11,E22,E12,S11,S12\n";
          tensorSample(trace, "sphere", 12);
          mark("切换至 Ring。按单元形心变换张量，检查同一实体六个面的 E 与 S "
               "分量一致");
          transform(5, "Ring");
          tensorSample(trace, "ring", 12);
          mark("切换至会话球坐标，排除变形后再恢复默认单元方向");
          transform(4, "Ball", false);
          tensorSample(trace, "ballRest", 12);
          transform(-1, {});
          tensorSample(trace, "default", 12);
          check(fileText(path) == fileText(fixture), "preserved input");
          checkMcpFrame();
          qInfo("E06Z PASS cylindrical and spherical results, pole, actual "
                "displacement, vector projection, harmonic RF, centroid "
                "tensors and MCP");
          qInfo("cae_ui_e06_curved PASS");
          return;
        }
        if (scenario == 66) {
          QFile file(dir + "/display.csv");
          check(file.open(QIODevice::WriteOnly), "display trace");
          QTextStream out(&file);
          out.setRealNumberPrecision(16);
          out << "stage,id,x,y,z,xx,xy,xz,yx,yy,yz,zx,zy,zz,red,title\n";
          auto inspect = [&](QString stage, QString expected,
                             QString highlight = QString()) {
            auto props = viewer_->renderer_->GetViewProps();
            props->InitTraversal();
            QString ids, marked;
            QMap<int, QString> titles;
            auto id = [](double x) { return qRound(x * 10); };
            QList<vtkAxesActor *> visible;
            while (auto prop = props->GetNextProp()) {
              if (!prop->GetVisibility())
                continue;
              if (auto axes = vtkAxesActor::SafeDownCast(prop);
                  axes && axes->GetUserMatrix())
                visible << axes;
              if (auto title = vtkBillboardTextActor3D::SafeDownCast(prop))
                titles[id(title->GetPosition()[0])] =
                    QString::fromUtf8(title->GetInput());
            }
            for (auto axes : visible) {
              auto m = axes->GetUserMatrix();
              auto key = id(m->GetElement(0, 3));
              QChar tag = key == 3    ? 'A'
                          : key == 15 ? 'B'
                          : key == 34 ? 'D'
                                      : '?';
              ids += tag;
              bool red = axes->GetYAxisShaftProperty()->GetColor()[0] == 1 &&
                         axes->GetZAxisTipProperty()->GetColor()[0] == 1;
              if (red)
                marked += tag;
              out << stage << ',' << tag;
              for (int col : {3, 0, 1, 2})
                for (int j = 0; j < 3; ++j)
                  out << ',' << m->GetElement(j, col);
              out << ',' << int(red) << ',' << titles.value(key) << '\n';
            }
            if (visible.isEmpty())
              out << stage << ",none,0,0,0,0,0,0,0,0,0,0,0,0,0,\n";
            out.flush();
            std::sort(ids.begin(), ids.end());
            std::sort(marked.begin(), marked.end());
            check(ids == expected && marked == highlight &&
                      titles.size() == highlight.size(),
                  stage + " seen=" + ids + " highlighted=" + marked);
            wait(850);
          };
          auto create = [&](QString name, QStringList points) {
            action("createSessionAxes");
            input("sessionAxesName", name);
            button("sessionAxesNext");
            for (auto p : points) {
              input("sessionAxesPoint", p);
              button("sessionAxesNext");
            }
          };
          auto rows = [&] {
            return qobject_cast<QTreeWidget *>(get("axesList"));
          };
          mark("工具 → 坐标系 → 管理器。当前会话为空，切到当前 ODB 检查只读轴");
          action("manageSessionAxes");
          check(rows()->topLevelItemCount() == 0, "empty session");
          radio("axesDatabase");
          check(rows()->topLevelItemCount() == 1 &&
                    rows()->topLevelItem(0)->text(0) == "Plate-45" &&
                    !get("managerDelete")->isEnabled() &&
                    !get("managerRename")->isEnabled() &&
                    !get("managerMove")->isEnabled(),
                "read only");
          button("axesClose");
          mark("创建两个不同方向的固定坐标系，分别命名为 Beam 和 Joint");
          create("Beam", {".3,.5,1.25", ".3,1.5,1.25", "-.7,.5,1.25"});
          create("Joint", {"1.5,.5,1.25", "1.5,.5,2.25", "2.5,.5,1.25"});
          mark("结果 → 选项 → 变换，选用 Beam。U1 为全局 Y 方向的分量");
          transform(2, "Beam");
          sample("applied");
          inspect("applied", "A");
          mark("管理器默认显示会话坐标系。尝试改为 ODB 内已有的名称，保留原名");
          action("manageSessionAxes");
          check(rows()->topLevelItemCount() == 2 &&
                    rows()->currentItem()->text(0) == "Beam",
                "manager entries");
          button("managerRename");
          input("axisNewName", "Plate-45");
          button("axisConfirm");
          check(qobject_cast<QLabel *>(get("axisEditError"))
                    ->text()
                    .contains("重复"),
                "collision");
          mark("改名为 Beam-Y。已应用的局部方向、节点位置和箭头保持不变");
          input("axisNewName", "Beam-Y");
          button("axisConfirm");
          check(rows()->currentItem()->text(0) == "Beam-Y", "renamed");
          sample("renamed");
          inspect("renamed", "A");
          button("axesClose");
          action("resultOptionsAction");
          auto bar =
              qobject_cast<QTabWidget *>(get("resultOptionsTabs"))->tabBar();
          click(bar, bar->tabRect(1).center());
          auto activeSystem =
              qobject_cast<QListWidget *>(get("transformSystems"));
          check(activeSystem->currentItem() &&
                    activeSystem->currentItem()->text() == "Beam-Y" &&
                    qobject_cast<QRadioButton *>(get("transformUser"))
                        ->isChecked(),
                "active axis renamed");
          button("resultOptionsCancel");
          mark("结果树分开列出 ODB 与会话轴。单击 "
               "Plate-45，原点处显示红色坐标轴和名称");
          navigation_tabs_->setCurrentIndex(1);
          wait();
          check(find("会话坐标系")->childCount() == 2 &&
                    find("ODB 坐标系")->childCount() == 1,
                "containers");
          pick("Plate-45");
          inspect("datum", "AD", "D");
          mark("右键添加数据库轴，再加入 Joint，三个坐标系同时显示");
          context("axesAdd");
          inspect("add", "AD");
          pick("Joint");
          context("axesAdd");
          inspect("all", "ABD");
          mark("多选两组会话轴取交集。图中只剩 Beam-Y 和 "
               "Joint，结果分量保持不变");
          pick("Beam-Y");
          find("Joint")->setSelected(true);
          wait();
          inspect("multi", "ABD", "AB");
          context("axesIntersect");
          inspect("intersect", "AB");
          sample("intersect");
          mark("右键异或去掉 Joint，再用数据库轴替换显示集合，最后移除它");
          pick("Joint");
          context("axesEither");
          inspect("either", "A");
          pick("Plate-45");
          context("axesReplace");
          inspect("replace", "D");
          pick("Plate-45");
          context("axesRemove");
          inspect("empty", "");
          sample("hidden");
          mark("从结果树重命名 Joint，再打开管理器。管理器不改变显示集合");
          pick("Joint");
          context("axesRename");
          input("axisNewName", "Pivot");
          button("axisConfirm");
          pick("Pivot");
          context("axesManage");
          check(rows()->currentItem()->text(0) == "Pivot", "manager focus");
          button("axesClose");
          tree->clearSelection();
          wait();
          inspect("cleared", "");
          mark("打开第二个模拟数据库，确认列表为空。新建同名的 "
               "Beam-Y，指定不同方向");
          open("MCP.odb");
          check(viewer_->current_file() != cached, "second source");
          button("caeBack");
          action("manageSessionAxes");
          check(rows()->topLevelItemCount() == 0, "isolated");
          button("axesClose");
          create("Beam-Y", {"1.5,.5,1.25", "1.5,.5,2.25", "2.5,.5,1.25"});
          inspect("other", "B");
          mark("重新打开首个库，核对原会话的两个名称和正在使用的 Beam-Y 方向");
          open(QFileInfo(path).fileName());
          check(viewer_->current_file() == cached, "first source");
          select("caeFrame", 0);
          button("caeBack");
          action("symbolDeformed");
          combo("fieldType", 2);
          auto variables = qobject_cast<QComboBox *>(get("fieldVector"));
          combo("fieldVector", variables->findData("U"));
          combo("fieldRefinement", 1);
          sample("returned");
          action("manageSessionAxes");
          check(rows()->topLevelItemCount() == 2 &&
                    rows()->topLevelItem(1)->text(0) == "Pivot",
                "retained");
          mark("试删正在使用的 Beam-Y。取消后保留已应用的方向");
          button("managerDelete");
          button("axisCancel");
          check(rows()->topLevelItemCount() == 2, "cancel delete");
          sample("cancel");
          mark("同时删除两个会话坐标系并确认。分量恢复默认方向，ODB 轴仍可选");
          rows()->selectAll();
          wait();
          check(!get("managerRename")->isEnabled() &&
                    get("managerDelete")->isEnabled(),
                "multiple");
          button("managerDelete");
          button("axisConfirm");
          check(rows()->topLevelItemCount() == 0 &&
                    !get("managerDelete")->isEnabled() &&
                    !get("managerRename")->isEnabled(),
                "deleted");
          sample("deleted");
          button("axesClose");
          transform(1, "* Plate-45");
          sample("plate");
          inspect("plate", "D");
          mark("再次切到第二个库，确认同名坐标系仍存在，两个源文件均未改写");
          open("MCP.odb");
          select("caeFrame", 1);
          button("caeBack");
          action("manageSessionAxes");
          check(rows()->topLevelItemCount() == 1 &&
                    rows()->currentItem()->text(0) == "Beam-Y",
                "other kept");
          button("axesClose");
          check(fileText(path) == fileText(fixture) &&
                    fileText(dir + "/MCP.odb") == fileText(fixture),
                "unchanged sources");
          checkMcpFrame();
          qInfo("E06X PASS axes manager, readonly, rename, highlight, boolean "
                "visibility, isolation, delete recovery and MCP");
          qInfo("cae_ui_e06_axes_manager PASS");
          return;
        }
        if (scenario == 65 || scenario == 70) {
          check(viewer_->deform_vector_->currentData() == "U",
                "default deformation " +
                    viewer_->deform_vector_->currentData().toString());
          QFile axesFile(dir + "/triads.csv");
          check(axesFile.open(QIODevice::WriteOnly), "triad trace");
          QTextStream poses(&axesFile);
          poses.setRealNumberPrecision(16);
          poses
              << "stage,frame,scale,visible,x,y,z,xx,xy,xz,yx,yy,yz,zx,zy,zz\n";
          auto capture = [&](QString key, bool visible = true) {
            sample(key);
            auto props = viewer_->renderer_->GetViewProps();
            props->InitTraversal();
            vtkAxesActor *axes = nullptr;
            while (auto prop = props->GetNextProp()) {
              auto a = vtkAxesActor::SafeDownCast(prop);
              if (a && a->GetUserMatrix())
                axes = a;
            }
            check(visible == bool(axes && axes->GetVisibility()),
                  key + " axes visibility");
            poses << key << ',' << viewer_->current_time_step_index() << ','
                  << viewer_->deform_scale_->value() << ',' << int(visible);
            for (int col : {3, 0, 1, 2})
              for (int j = 0; j < 3; ++j)
                poses << ','
                      << (visible ? axes->GetUserMatrix()->GetElement(j, col)
                                  : 0.);
            poses << '\n';
            poses.flush();
          };
          auto frame = [&](int i) {
            viewer_->set_time_step_index(i);
            wait(700);
          };
          auto scale = [&](double a) {
            viewer_->deform_scale_->setValue(a);
            wait(750);
          };
          auto start = [&](QString id) {
            action("createSessionAxes");
            radio(id);
            button("sessionAxesNext");
          };
          auto pick = [&](double x, double y) {
            auto renderer = viewer_->renderer_;
            auto widget = viewer_->vtk_widget_;
            auto size = viewer_->render_window_->GetSize();
            renderer->SetWorldPoint(x, y, 1, 1);
            renderer->WorldToDisplay();
            auto q = renderer->GetDisplayPoint();
            QPoint pixel(qRound(q[0] * widget->width() / size[0]),
                         widget->height() - 1 -
                             qRound(q[1] * widget->height() / size[1]));
            check(widget->rect().contains(pixel), "node on screen");
            click(widget, pixel);
          };
          if (scenario == 70) {
            auto options = [&] {
              action("resultOptionsAction");
              auto bar = qobject_cast<QTabWidget *>(get("resultOptionsTabs"))
                             ->tabBar();
              click(bar, bar->tabRect(1).center());
              return qobject_cast<QListWidget *>(get("transformSystems"));
            };
            auto choose = [&](QListWidget *list, int row) {
              click(list->viewport(),
                    list->visualItemRect(list->item(row)).center());
            };
            auto checked = [&](QString key) {
              return qobject_cast<QCheckBox *>(get(key))->isChecked();
            };
            auto relative = [&](QString key, bool visible = true) {
              bool rt = key != "off" && key != "reset" && key != "degenerate" &&
                        key != "original";
              auto title = QString::fromUtf8(viewer_->scalar_bar_->GetTitle());
              check(title.contains("(RT: ") == rt, key + " legend " + title);
              auto props = viewer_->renderer_->GetViewProps();
              props->InitTraversal();
              bool found = false;
              while (auto prop = props->GetNextProp()) {
                auto legend = vtkScalarBarActor::SafeDownCast(prop);
                if (!legend || !legend->GetVisibility() ||
                    legend == viewer_->scalar_bar_.GetPointer())
                  continue;
                auto caption = QString::fromUtf8(legend->GetTitle());
                found |= caption.startsWith("U") &&
                         caption.contains("(RT: ") == rt &&
                         legend->GetUnconstrainedFontSize();
              }
              check(found, key + " symbol legend");
              capture(key, visible);
            };
            mark(
                "工具 → 坐标系 → "
                "创建，选择跟随三个节点。点取 West-1 上表面三点，先选 (0,0,1)");
            start("axesThree");
            pick(0, 0);
            pick(2, 0);
            pick(0, 1);
            mark(
                "切到 Load 步 0.5， West-1 转动 15°。先看四倍显示下的原始位移");
            frame(1);
            relative("original");
            mark("结果 → 选项 → 变换 → 用户指定。固定轴不能消除运动，选择 "
                 "CSYS-1 后两项默认关闭");
            auto list = options();
            radio("transformUser");
            choose(list, 1);
            check(!get("rigidBoth")->isEnabled() &&
                      !get("rigidPrimary")->isEnabled(),
                  "fixed disabled");
            choose(list, 2);
            check(get("rigidBoth")->isEnabled() && !checked("rigidBoth") &&
                      !checked("rigidPrimary"),
                  "rigid default");
            button("resultOptionsApply");
            relative("off");
            mark(
                "勾选主变量并应用。 West-1 刚体位移归零，变形形状仍保留平移和旋"
                "转");
            radio("rigidPrimary");
            button("resultOptionsApply");
            relative("primary");
            mark("改选主变量和变形变量。 West-1 回到初始位置， East-1 "
                 "显示相对运动");
            radio("rigidBoth");
            check(!checked("rigidPrimary") && checked("rigidBoth"),
                  "exclusive");
            button("resultOptionsOK");
            relative("both");
            mark("重开对话框。试关刚体变换再取消，保留已应用的两项联动");
            options();
            check(checked("rigidBoth") && !checked("rigidPrimary"),
                  "remember both");
            radio("rigidBoth");
            button("resultOptionsCancel");
            relative("cancel");
            mark("将显示倍率从四倍改成一倍。箭头起点随形状移动，数值不变");
            scale(1);
            relative("unit");
            mark("比例因子动画从零推进到一半。相对位移、箭头和形状同步变化");
            action("animateScale");
            button("movieFirst");
            relative("zero");
            for (int i = 0; i < 3; ++i)
              button("movieNext");
            relative("half");
            button("movieDone");
            mark("主变量选择 U2 云图，图例显示 RT "
                 "和随动坐标系名。再切换到相对位移模长");
            combo("fieldType", 0);
            combo("fieldRefinement", 2);
            auto title = [&] {
              return QString::fromUtf8(viewer_->scalar_bar_->GetTitle());
            };
            check(title() == "U2\n(RT: CSYS-1)", "component " + title());
            auto contour = [&](QString key) {
              auto plot =
                  vtkDataSetMapper::SafeDownCast(viewer_->actor_->GetMapper());
              check(plot && plot->GetScalarVisibility() &&
                        plot->GetArrayName() && key == plot->GetArrayName(),
                    "contour " + key);
              plot->Update();
              auto data = plot->GetInput();
              auto a = data->GetPointData()->GetArray(plot->GetArrayName());
              check(a && a->GetNumberOfTuples() == 16, "contour count");
              for (int i = 0; i < 16; ++i) {
                double p[3], q[3], v[3];
                viewer_->geom_->GetOutput()->GetPoint(i, p);
                data->GetPoint(i, q);
                a->GetTuple(i, v);
                for (int k = 0; k < 3; ++k) {
                  const double expected = key == "U" ? q[k] - p[k] : q[k];
                  check(std::abs(v[k] - expected) < 1.e-5, "contour RT " + key);
                }
              }
              wait(880);
            };
            contour("U");
            combo("fieldRefinement", 0);
            check(title() == "|U|\n(RT: CSYS-1)", "norm " + title());
            contour("U");
            mark("选择 COORD1，核对复位后的坐标。改选 RF1，力只按方向分解");
            combo("caePrimaryField", primary->findData("P:COORD"));
            combo("fieldRefinement", 1);
            check(title() == "COORD1\n(RT: CSYS-1)", "coord " + title());
            contour("COORD");
            combo("caePrimaryField", primary->findData("P:RF"));
            combo("fieldRefinement", 1);
            check(title() == "RF1", "force " + title());
            combo("caePrimaryField", primary->findData("P:U"));
            combo("fieldType", 2);
            combo("fieldRefinement", 1);
            mark(
                "切到两实例共同平移的帧。消除平移后，两个实例的相对位移都为零");
            frame(2);
            relative("translation");
            mark("进入 Release 步。反向转动时保留 East-1 相对运动及 West-1 "
                 "局部伸长");
            frame(3);
            relative("strain");
            mark(
                "符号变量选单元工程应变 E。核对复位后的形心和三个直接分量方向");
            combo("fieldVector", variables->findData("tensor:C:E"));
            combo("fieldRefinement", 5);
            transparency();
            QFile tensorFile(dir + "/centers.csv");
            check(tensorFile.open(QIODevice::WriteOnly), "centers");
            QTextStream trace(&tensorFile);
            trace.setRealNumberPrecision(16);
            trace << "stage,frame,x,y,z,nx,ny,nz,value,E11,E22,E12,S11,S12\n";
            tensorSample(trace, "strain", 12);
            combo("fieldVector", variables->findData("U"));
            combo("fieldRefinement", 1);
            mark("三点退化共线。回退到全局场并清除 RT 标记，下一帧绕 X "
                 "轴旋转后自动恢复");
            frame(4);
            check(statusBar()->currentMessage().contains("默认方向"),
                  "fallback warning");
            relative("degenerate", false);
            frame(5);
            check(!statusBar()->currentMessage().contains("默认方向"),
                  "stale fallback");
            combo("fieldRefinement", 2);
            relative("recovered");
            mark("首帧创建跟随圆弧三个节点的 "
                 "CSYS-2。用偏心原点与倾斜基底复核相对运动");
            frame(0);
            start("axesCircle");
            pick(0, 0);
            pick(2, 0);
            pick(0, 1);
            list = options();
            choose(list, 3);
            button("resultOptionsOK");
            frame(1);
            relative("circle");
            mark("改为跟随 East-1 单个节点。转角 UR "
                 "决定轴向， East-1 复位， West-1 相对转动");
            frame(0);
            start("axesSingle");
            pick(2.3, 0);
            list = options();
            choose(list, 4);
            button("resultOptionsOK");
            frame(1);
            relative("single");
            mark("取消两项联动并确定。重新应用普通随动投影，保留实际变形");
            options();
            radio("rigidBoth");
            button("resultOptionsOK");
            relative("reset");
            mark("恢复默认。全局位移和箭头回到原方向，确认没有写入源数据库");
            transform(-1, "");
            check(fileText(path) == fileText(fixture), "unchanged source");
            capture("default", false);
            checkMcpFrame();
            qInfo("E06AB PASS rigid motion primary and deformed, rotation, "
                  "translation, residual strain, recovery, circle, UR and MCP");
            qInfo("cae_ui_e06_rigid PASS");
            return;
          }
          mark("工具 → 坐标系 → 创建。选择跟随三个节点，依次确定原点、X 轴和 "
               "XY 面");
          start("axesThree");
          pick(0, 0);
          pick(0, 0);
          check(qobject_cast<QLabel *>(get("sessionAxesWarning"))
                    ->text()
                    .contains("重合"),
                "duplicate rejected " +
                    qobject_cast<QLabel *>(get("sessionAxesWarning"))->text());
          mark(
              "重复节点被拦截。返回重选第二点，再选择左实例上表面的第三个节点");
          pick(2, 0);
          button("sessionAxesBack");
          pick(2, 0);
          pick(0, 1);
          mark("结果 → 选项 → 变换。指定 CSYS-1，默认包括变形影响");
          transform(2, "CSYS-1");
          capture("three0");
          mark(
              "下一帧左实例转动 15°。坐标轴按放大倍数绘制，RF1 按真实转角计算");
          frame(1);
          capture("three1");
          mark("改为一倍显示，坐标轴贴合真实变形，RF1 数值保持不变");
          scale(1);
          capture("unit");
          mark("关闭变形影响。几何仍在转动，反力改按初始坐标轴分解");
          transform(2, "CSYS-1", false);
          capture("reference");
          frame(2);
          capture("referenceNext");
          mark("重新包括变形影响，在 30° 和下一步的负转角下检查 RF1");
          transform(2, "CSYS-1");
          capture("three2");
          frame(3);
          capture("three3");
          mark("三点退化为共线，提示回退默认方向。下一帧自动恢复随动");
          frame(4);
          capture("degenerate", false);
          check(statusBar()->currentMessage().contains("默认方向"),
                "singular axis warning");
          frame(5);
          capture("recovered");
          check(!statusBar()->currentMessage().contains("默认方向"),
                "stale axis warning");
          mark(
              "回到首帧，选择跟随圆弧上的三个节点。依次点取左实例上表面三角点");
          frame(0);
          start("axesCircle");
          pick(0, 0);
          pick(2, 0);
          pick(0, 1);
          mark("应用 CSYS-2，原点在圆心，第一轴指向最先选择的节点");
          transform(3, "CSYS-2");
          capture("circle0");
          mark(
              "切帧并切换两倍显示。圆心跟随放大后的圆弧，计算仍用真实半径方向");
          frame(1);
          scale(2);
          capture("circle1");
          mark(
              "选择跟随单个节点，点取右实例同编号节点，读取其位移 U 和转角 UR");
          frame(0);
          start("axesSingle");
          pick(2.3, 0);
          transform(4, "CSYS-3");
          capture("single0");
          mark("两实例转向相反。右侧节点顺时针旋转，两个实例的反力均按右侧轴分"
               "解");
          frame(1);
          capture("single1");
          frame(2);
          capture("single2");
          mark("切到未变形形状，坐标轴回到原位。计算仍按真实转角，再恢复默认变"
               "换");
          action("symbolUndeformed");
          capture("flat");
          action("symbolDeformed");
          frame(1);
          transform(-1, {});
          capture("default", false);
          checkMcpFrame();
          qInfo("E06W PASS moving three-node, circumcenter, single node UR, "
                "deformation toggle, frame recovery and MCP");
          qInfo("cae_ui_e06_motion PASS");
          return;
        }
        sample("initial");
        mark("工具 → 坐标系 → 创建。固定直角坐标系，检查与数据库重名时的提示");
        action("createSessionAxes");
        input("sessionAxesName", "Plate-45");
        button("sessionAxesNext");
        auto warning = [&](QString text) {
          check(qobject_cast<QLabel *>(get("sessionAxesWarning"))
                    ->text()
                    .contains(text),
                "warning " + text);
        };
        warning("重复");
        input("sessionAxesName", "CSYS-1");
        button("sessionAxesNext");
        auto point = [&](QString text) {
          input("sessionAxesPoint", text);
          button("sessionAxesNext");
        };
        mark("键入原点。重复输入同一点，检查提示，退回上一步重新指定");
        point("1,2,3");
        point("1,2,3");
        warning("重合");
        button("sessionAxesBack");
        point("1,2,3");
        mark("沿全局 Y 指定 X 轴。第三点共线时重新输入，局部 Y 沿全局 Z");
        point("1,3,3");
        point("1,4,3");
        warning("共线");
        point("1,2,4");
        mark("结果 → 选项 → 变换。选会话轴 CSYS-1，U1 沿全局负 Y，模型不移位");
        transform(2, "CSYS-1");
        sample("typed");
        mark("切到合量。三分量变化，合量箭头的空间方向保持不变");
        combo("fieldRefinement", 0);
        sample("resultant");
        mark("改用带星号的数据库坐标系 Plate-45，查看 45° 方向的 U1");
        combo("fieldRefinement", 1);
        transform(1, "* Plate-45");
        sample("plate");
        mark(
            "创建第二组固定轴。点取变形节点，以真实位移定位原点，忽略四倍放大");
        action("createSessionAxes");
        button("sessionAxesNext");
        auto renderer = viewer_->renderer_;
        auto widget = viewer_->vtk_widget_;
        auto size = viewer_->render_window_->GetSize();
        QPoint pixel;
        std::array<double, 3> origin{};
        double nearest = 2.;
        for (int i = 0; i < 16; ++i) {
          double p[3], raw[3];
          mapper->GetInput()->GetPoint(i, p);
          viewer_->geom_->GetOutput()->GetPoint(i, raw);
          if (raw[0] > 2.1)
            continue;
          renderer->SetWorldPoint(p[0], p[1], p[2], 1);
          renderer->WorldToDisplay();
          auto q = renderer->GetDisplayPoint();
          if (q[2] >= nearest)
            continue;
          nearest = q[2];
          pixel = QPoint(qRound(q[0] * widget->width() / size[0]),
                         widget->height() - 1 -
                             qRound(q[1] * widget->height() / size[1]));
          origin = {raw[0] + .05, raw[1] - .025, raw[2] + .04};
        }
        check(widget->rect().contains(pixel), "visible node");
        click(widget, pixel);
        mark("输入 X 轴点和 XY 面点，建立倾斜坐标系。应用后检查局部 U2");
        auto relative = [&](int x, int y, int z) {
          point(QString("%1,%2,%3")
                    .arg(origin[0] + x)
                    .arg(origin[1] + y)
                    .arg(origin[2] + z));
        };
        relative(1, 1, 0);
        relative(0, 0, 1);
        transform(3, "CSYS-2");
        combo("fieldRefinement", 2);
        sample("picked");
        mark("隐藏坐标轴，取消第三次创建。已应用的坐标系和读数保留");
        action("hideSessionAxes");
        action("createSessionAxes");
        button("sessionAxesNext");
        point("0,0,0");
        button("sessionAxesCancel");
        sample("cancel");
        mark("选择复反力 RF1。箭头表示局部第一分量，几何仍按位移 U 变形");
        combo("fieldVector", variables->findData("RF"));
        combo("fieldRefinement", 1);
        sample("reaction");
        mark("动画 → 谐波。逐帧推进至 90°，核对旋转后的负虚部和空间箭头");
        action("animateHarmonic");
        button("movieFirst");
        for (int i = 0; i < 3; ++i)
          button("movieNext");
        sample("phase90");
        button("movieDone");
        mark("动画 → 比例因子。从零逐帧升至一半，核对位移与反力同步缩放");
        action("animateScale");
        button("movieFirst");
        sample("zero");
        for (int i = 0; i < 3; ++i)
          button("movieNext");
        sample("half");
        button("movieDone");
        mark("切到第 2 帧，固定轴保持不动。恢复默认方向，反力回到全局分量");
        viewer_->set_time_step_index(1);
        wait();
        sample("next");
        transform(-1, {});
        sample("default");
        checkMcpFrame();
        qInfo("E06V PASS mock odbAccess, fixed CSYS, vector components, "
              "deformed node picking, harmonic and MCP");
        qInfo("cae_ui_e06_vectors PASS");
        return;
      }
      mark("主变量选 E12。核对工程剪切读数，两个实例的单元编号同为 31");
      for (int i = 0; i < primary->count(); ++i)
        check(!primary->itemText(i).contains("__gmp_"),
              "metadata visible " + primary->itemText(i));
      combo("caePrimaryField", primary->findData("C:E12"));
      select("caeFrame", 0);
      if (viewer_->deform_enable_->isChecked())
        button("caeDeform");
      button("caeBack");
      mark("绘图 → 符号 → 未变形形状。选择形心 E，查看工程应变主轴");
      action("symbolUndeformed");
      combo("fieldType", 2);
      auto variables = qobject_cast<QComboBox *>(get("fieldVector"));
      auto variable = [&](QString name) {
        combo("fieldVector", variables->findData(name));
      };
      variable("tensor:C:E");
      transparency();
      QFile file(dir + "/bases.csv");
      check(file.open(QIODevice::WriteOnly), "trace");
      QTextStream out(&file);
      out.setRealNumberPrecision(16);
      out << "stage,frame,x,y,z,nx,ny,nz,value,E11,E22,E12,S11,S12\n";
      auto sample = [&](QString stage, int n = 12) {
        tensorSample(out, stage, n);
      };
      sample("principal");
      mark("选择全部直接分量。默认沿两实例各自的局部方向，左侧转 30°，右侧转 "
           "−45°");
      combo("fieldRefinement", 5);
      sample("local");
      auto options = [&] {
        action("resultOptionsAction");
        auto bar =
            qobject_cast<QTabWidget *>(get("resultOptionsTabs"))->tabBar();
        check(bar->count() == 2, "transform tab");
        click(bar, bar->tabRect(1).center());
      };
      mark("结果 → 选项 → 变换。用户指定 → 全局直角坐标系，应用后箭头沿全局轴");
      options();
      radio("transformUser");
      QPointer<QListWidget> systems =
          qobject_cast<QListWidget *>(get("transformSystems"));
      check(systems->count() == 2 && systems->item(1)->text() == "* Plate-45",
            "cartesian only");
      button("resultOptionsApply");
      sample("global");
      mark("输入不存在的坐标系名称并回车。应用被拦截，保留全局分量");
      auto filter = [&](QString value) {
        input("transformFilter", value);
        auto edit = qobject_cast<QLineEdit *>(get("transformFilter"));
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(edit, &enter);
        wait();
        check(systems && systems->isVisible(),
              "Return must not accept options");
      };
      filter("Missing*");
      button("resultOptionsApply");
      check(!qobject_cast<QLabel *>(get("transformWarning"))->text().isEmpty(),
            "missing selection");
      sample("reject");
      mark("按 Plate* 筛选并选择 Plate-45。应用后两实例使用同一组 45° 参考轴");
      filter("Plate*");
      check(systems->currentRow() == 1 && systems->item(0)->isHidden(),
            "filter");
      click(systems->viewport(),
            systems->visualItemRect(systems->item(1)).center());
      button("resultOptionsApply");
      sample("plate");
      mark("试选默认后取消，保留已应用的 Plate-45。切回主分量，物理主轴不变");
      radio("transformDefault");
      button("resultOptionsCancel");
      sample("cancel");
      combo("fieldRefinement", 0);
      sample("rotatedPrincipal");
      mark("改看复应力 S，实部剪切为应变剪切的一半，两个张量的主值和方向相同");
      variable("phasor:C:S");
      sample("stress");
      mark("复数形式切到虚部，再选 S11。先变换实部与虚部，再显示指定分量");
      action("resultOptionsAction");
      radio("numericForm3");
      button("resultOptionsOK");
      combo("fieldRefinement", 6);
      sample("imag", 4);
      mark("恢复默认坐标系。切到总帧 1，箭头分别跟随两个实例的新方向");
      options();
      radio("transformDefault");
      button("resultOptionsOK");
      sample("reset", 4);
      viewer_->set_time_step_index(1);
      wait();
      sample("next", 4);
      mark("打开含左手坐标系的模拟数据库。读取失败，保留原视口、场值和帧号");
      open("Broken.odb");
      check(statusBar()->currentMessage().contains("Left-handed") &&
                viewer_->current_file() == cached,
            "invalid axes");
      sample("broken", 4);
      mark("MCP 回读当前帧与归档作业，再通过交换面板执行只读自测");
      auto info =
          handle_mcp_bridge_rpc("get_state", {})["frame_details"].toObject();
      check(info["step"] == "Load" && info["step_time"] == .5 &&
                readJobs() == initial && model_session_.revision() == rev,
            "MCP state");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo(
          "E06U PASS mock odbAccess local orientations, engineering tensor, "
          "complex stress, Cartesian datum, filter, restore, failure and MCP");
      qInfo("cae_ui_e06_bases PASS");
      return;
    }
    int temp = primary->findData("P:TEMP");
    check(temp >= 0 && primary->findData("P:PARTIAL") < 0, "common only");
    primary->setCurrentIndex(temp);
    primary->activated(temp);
    wait();
    mark("选择节点温度 TEMP。两实例共用节点编号，逐帧核对温度、位移及单元压力");
    QFile csv(dir + "/odb.csv");
    check(csv.open(QIODevice::WriteOnly), "trace");
    QTextStream out(&csv);
    out.setRealNumberPrecision(17);
    out << "raw,time,temperature,uz,pmin,pmax\n";
    QList<double> amps = {0, 1, 2, 3, 1.5, .5}, times = {0, .5, 1, 1, 1.25, 2};
    for (int i = 0; i < 6; ++i) {
      select("caeFrame", i);
      auto data = viewer_->geom_->GetOutput();
      auto t = data->GetPointData()->GetArray("TEMP");
      auto u = data->GetPointData()->GetArray("U");
      auto p = data->GetCellData()->GetArray("PRESS");
      check(t && u && p && u->GetNumberOfComponents() == 3, "TEMP U PRESS");
      double maxT = t->GetRange()[1], maxZ = u->GetRange(2)[1],
             lo = p->GetRange()[0], hi = p->GetRange()[1];
      auto info =
          handle_mcp_bridge_rpc("get_state", {})["frame_details"].toObject();
      double time = info["total_time"].toDouble(-1);
      check(viewer_->current_time_step_index() == i && time == times[i] &&
                maxT == 290 + 16 * amps[i] &&
                std::abs(maxZ - .2 * amps[i]) < 1e-6 && lo == 10 * amps[i] &&
                hi == 20 * amps[i],
            "fields " + QString::number(i) +
                QString::fromUtf8(
                    QJsonDocument(info).toJson(QJsonDocument::Compact)));
      out << i << ',' << time << ',' << maxT << ',' << maxZ << ',' << lo << ','
          << hi << '\n';
    }
    out.flush();
    csv.close();
    if (!viewer_->deform_enable_->isChecked())
      button("caeDeform");
    qobject_cast<QDoubleSpinBox *>(get("caeScale"))->setValue(1);
    wait();
    button("caeBack");
    mark("结果 → 步 / 帧。加载末帧和卸载首帧总时间均为 1，最高温度分别为 322 "
         "和 338");
    action("resultStepFrameAction");
    auto pick = [&](QString id, int row) {
      auto tree = qobject_cast<QTreeWidget *>(get(id));
      check(row < tree->topLevelItemCount(), "row");
      click(tree->viewport(),
            tree->visualItemRect(tree->topLevelItem(row)).center());
      wait(670);
    };
    for (int i : {0, 1}) {
      pick("resultSteps", i);
      pick("resultFrames", i ? 0 : 2);
      check(viewer_->current_time_step_index() == 2 + i &&
                viewer_->geom_->GetOutput()
                        ->GetPointData()
                        ->GetArray("TEMP")
                        ->GetRange()[1] == 322 + 16 * i,
            "distinct");
    }
    button("resultFrameClose");
    mark("活动步 / 帧 → 取消选择重复的首帧。更新并应用后保留五帧");
    action("resultActiveFramesAction");
    auto dup = get("activeDuplicates");
    click(dup, {8, dup->height() / 2});
    button("activeUpdate");
    button("activeApply");
    button("activeClose");
    check(viewer_->playback_count() == 5 && viewer_->frame_at(3) == 4,
          "skip duplicate");
    mark("打开缺失节点温度的样例。读取失败时仍保留原视口和活动帧");
    open("Broken.odb");
    check(statusBar()->currentMessage().contains("Incomplete") &&
              viewer_->current_file() == cached &&
              viewer_->playback_count() == 5,
          "failed open");
    wait(920);
    mark("取消正在读取的数据库，保留已有结果。临时副本不写入作业列表");
    QTimer timer;
    QElapsedTimer elapsed;
    bool cancelled = false;
    connect(&timer, &QTimer::timeout, this, [&] {
      auto dlg = QApplication::activeModalWidget();
      if (!dlg || dlg->objectName() != "caeProgress")
        return;
      if (!elapsed.isValid())
        elapsed.start();
      if (elapsed.elapsed() < (recording ? 950 : 120))
        return;
      auto b = dlg->findChild<QPushButton *>("caeCancelTask");
      if (b) {
        timer.stop();
        cancelled = true;
        b->click();
      }
    });
    timer.start(25);
    open("Cancel.odb");
    timer.stop();
    check(cancelled && viewer_->current_file() == cached &&
              viewer_->playback_count() == 5,
          "cancel");
    mark("MCP 复用活动选择，定位到卸载步 0.25。再打开新数据库核对卸载首帧");
    {
      McpBridgeServer bridge;
      bridge.set_handler([&](const QString &m, const QJsonObject &p) {
        return handle_mcp_bridge_rpc(m, p);
      });
      McpServerConfig config;
      config.gui_bridge_token = QUuid::createUuid().toString();
      bridge.set_auth_token(config.gui_bridge_token);
      check(bridge.start(0), "bridge");
      config.gui_bridge_url = QString("http://127.0.0.1:%1").arg(bridge.port());
      McpServer client(config);
      for (bool fresh : {false, true}) {
        auto reply =
            client.call_tool("control_gui_viewport",
                             {{"odb_file", fresh ? dir + "/MCP.odb" : path},
                              {"array", "TEMP"},
                              {"time_step", 3}});
        auto view = reply["viewport"].toObject(),
             info = view["frame_details"].toObject();
        check(reply["ok"].toBool() &&
                  reply["odb"].toObject()["read_only"].toBool() &&
                  view["current_time_step"] == (fresh ? 3 : 4) &&
                  info["step"] == "Release" &&
                  info["step_time"] == (fresh ? 0. : .25) &&
                  info["total_time"] == (fresh ? 1. : 1.25),
              "MCP " + QString::fromUtf8(QJsonDocument(reply).toJson(
                           QJsonDocument::Compact)));
        wait(860);
        button("caeBack");
      }
    }
    qInfo("E06O PASS MCP mock odbAccess cached frame 4 and new file frame 3");
    mark("回读原工程与作业，进入交换执行 MCP 只读自测。此处未调用真实 Abaqus");
    check(initial.size() == 1 && readJobs() == initial &&
              model_session_.revision() == rev,
          "immutable");
    module(8);
    QString reason;
    check(start_mcp_bridge(0, &reason), "bridge " + reason);
    auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
    button("caeExchange");
    checkBridge();
    button("caeClose");
    qInfo("E06O PASS simulated two instances, six frames, distinct boundary, "
          "missing values and cancel");
    qInfo("cae_ui_e06_odb PASS");
    return;
  }
  if (scenario == 56) {
    auto action = [&](QString name) {
      auto a = findChild<QAction *>(name);
      check(a && a->isEnabled(), "action " + name);
      a->trigger();
      wait();
    };
    mark("作业管理器 → Response → 结果。打开本地混合分析步样例，选节点场 S");
    QString docs = QFileInfo(__FILE__).absolutePath() + "/../docs/p0-e06n/";
    for (QString file : {"domains.gmp.yaml", "domains.e"})
      check(QFile::copy(docs + file, dir + "/" + file), "copy " + file);
    check(load_project(dir + "/domains.gmp.yaml"), "domains project");
    auto args = scope();
    args["kind"] = "Jobs";
    auto readJobs = [&] {
      return native_model_rpc("cae_model_read", args)["objects"].toArray();
    };
    auto initial = readJobs();
    auto rev = model_session_.revision();
    check(initial.size() == 1 &&
              initial.at(0)["params"]["job_id"] == "example_domains",
          "job id");
    module(10);
    button("caeJobs");
    cell(0, 0);
    button("caeResults");
    auto primary = qobject_cast<QComboBox *>(get("caePrimaryField"));
    int s = primary->findData("P:S");
    check(s >= 0, "point field");
    primary->setCurrentIndex(s);
    primary->activated(s);
    wait(680);
    auto combo = qobject_cast<QComboBox *>(get("caeFrame"));
    check(combo->count() == 10 && combo->itemText(0).contains("基态") &&
              combo->itemText(2).contains("20 Hz") &&
              combo->itemText(9).contains("LPF"),
          "frame labels " + combo->itemText(9));
    combo->showPopup();
    wait(1400);
    combo->hidePopup();
    get("caeDialog")->close();
    wait();
    QFile f(dir + "/domains.csv");
    check(f.open(QIODevice::WriteOnly), "trace");
    QTextStream out(&f);
    out.setRealNumberPrecision(17);
    out << "state,raw,axis,x,S_max\n";
    auto capture = [&](QString state, QString axis, QList<int> ids) {
      viewer_->set_result_history_enabled(true);
      auto plot = viewer_->plot_snapshot();
      viewer_->set_result_history_enabled(false);
      check(plot["x_label"] == axis,
            "axis " + state + " " + plot["x_label"].toString());
      QVariantList pts;
      for (auto line : plot["series"].toList()) {
        auto item = line.toMap();
        if (item["name"].toString().endsWith(" max"))
          pts = item["points"].toList();
      }
      check(pts.size() == ids.size() && viewer_->playback_count() == ids.size(),
            "active count " + state + QString::number(pts.size()));
      for (int i = 0; i < ids.size(); ++i) {
        auto xy = pts.at(i).toList();
        int raw = viewer_->frame_at(i);
        check(xy.size() == 2 && raw == ids[i] &&
                  std::abs(xy.at(1).toDouble() - 3 * (raw + 1)) < 1e-7,
              "field " + state + " " + QString::number(raw));
        out << state << ',' << raw << ',' << axis << ',' << xy[0].toDouble()
            << ',' << xy[1].toDouble() << '\n';
      }
      out.flush();
    };
    auto details = [&](int raw) {
      auto result = handle_mcp_bridge_rpc("set_viewport", {{"time_step", raw}});
      return result["frame_details"].toObject();
    };
    auto base = details(0);
    check(base["base_state"].toBool() && !base.contains("frequency_hz"),
          "MCP base state");
    details(9);
    capture("mixed", "Frame", {0, 1, 2, 3, 4, 5, 6, 7, 8, 9});
    mark("结果 → 活动步 / 帧。模态和频率的周期不可编辑，Riks 总弧长为 0.8");
    action("resultActiveFramesAction");
    auto list = qobject_cast<QTreeWidget *>(get("activeList"));
    auto modes = list->topLevelItem(0), sweep = list->topLevelItem(1),
         arc = list->topLevelItem(2);
    check(list->topLevelItemCount() == 3 && modes->text(2) == "模态" &&
              sweep->text(2) == "频率" && arc->text(2) == "弧长",
          "domains");
    for (QString id : {"activePeriod0", "activePeriod1"}) {
      auto p = qobject_cast<QLineEdit *>(get(id));
      check(p->isReadOnly() && p->text() == "-", "locked period");
    }
    auto period = qobject_cast<QLineEdit *>(get("activePeriod2"));
    check(period->text() == "0.8" && !period->isReadOnly(), "arc period");
    modes->setExpanded(true);
    wait(1190);
    mark("勾选取消选择基态帧，更新选择并应用。基态退出，保留其余九帧");
    auto bases = get("activeBases");
    click(bases, {8, bases->height() / 2});
    button("activeUpdate");
    check(modes->child(0)->icon(0).isNull() && viewer_->playback_count() == 10,
          "draft base");
    button("activeApply");
    capture("without_base", "Frame", {1, 2, 3, 4, 5, 6, 7, 8, 9});
    auto by = qobject_cast<QComboBox *>(get("activeBy"));
    mark("按频率筛选 10 到 30 Hz，增量 10。模态与扫频都参与，弧长步退出");
    select("activeBy", by->findText("频率"));
    check(by->findText("时间") == -1, "no time samples");
    input("activeRange3", "10");
    button("activeUpdate");
    button("activeApply");
    capture("spectral", "Frame", {1, 2, 3, 4, 5, 6});
    mark("在当前选择中仅保留 20 Hz。模态 2 和 3 "
         "同频，两个模态与一个扫频帧都保留");
    select("activeFrom", 1);
    input("activeRange1", "20");
    input("activeRange2", "20");
    button("activeUpdate");
    button("activeApply");
    capture("same_hz", "Frame", {2, 3, 5});
    button("activeClose");
    mark("结果 → 步 / 帧。在两个 20 Hz 模态间切换，查看不同的云图，再选 Sweep");
    action("resultStepFrameAction");
    auto steps = qobject_cast<QTreeWidget *>(get("resultSteps"));
    auto frames = qobject_cast<QTreeWidget *>(get("resultFrames"));
    auto pick = [&](QTreeWidget *tree, int row) {
      check(row < tree->topLevelItemCount(), "row");
      click(tree->viewport(),
            tree->visualItemRect(tree->topLevelItem(row)).center());
      wait(480);
    };
    pick(steps, 0);
    check(frames->topLevelItemCount() == 2 &&
              frames->headerItem()->text(1) == "模态" &&
              frames->topLevelItem(1)->text(2) == "20",
          "mode columns");
    for (int i : {0, 1}) {
      pick(frames, i);
      check(viewer_->current_time_step_index() == i + 2 &&
                frames->currentItem()->text(1).toInt() == i + 2,
            "modal raw");
    }
    pick(steps, 1);
    check(frames->isColumnHidden(1) && viewer_->current_time_step_index() == 5,
          "sweep selection");
    button("resultFrameClose");
    mark("MCP 按活动顺序播放原始帧 2、3、5。请求已停用的帧 4 时顺延到 5");
    {
      McpBridgeServer bridge;
      QList<int> visited;
      bridge.set_handler([&](const QString &method, const QJsonObject &args) {
        auto reply = handle_mcp_bridge_rpc(method, args);
        if (method == "set_viewport" && args.contains("playback_position"))
          visited << reply["current_time_step"].toInt(-1);
        return reply;
      });
      McpServerConfig config;
      config.gui_bridge_token = QUuid::createUuid().toString();
      bridge.set_auth_token(config.gui_bridge_token);
      check(bridge.start(0), "MCP viewport bridge");
      config.gui_bridge_url = QString("http://127.0.0.1:%1").arg(bridge.port());
      McpServer client(config);
      auto play = client.call_tool("control_gui_viewport",
                                   {{"play_animation", true},
                                    {"step_delay_ms", recording ? 640 : 40},
                                    {"array", "S"}});
      check(play["ok"].toBool() && play["animated_steps"] == 3 &&
                visited == QList<int>({2, 3, 5}),
            "MCP sparse playback");
      for (int i : {2, 3}) {
        auto mode = client
                        .call_tool("control_gui_viewport",
                                   {{"time_step", i}})["viewport"]
                        .toObject()["frame_details"]
                        .toObject();
        check(mode["step"] == "Modes" && mode["domain"] == "modal" &&
                  mode["frequency_hz"] == 20 && mode["mode"] == i,
              "MCP mode coordinate");
      }
      auto seek = client.call_tool("control_gui_viewport", {{"time_step", 4}});
      auto info = seek["viewport"].toObject();
      check(seek["ok"].toBool() && info["current_time_step"] == 5 &&
                info["active_frame_count"] == 3 &&
                info["time_step_count"] == 10,
            "MCP inactive seek");
      auto picked = info["frame_details"].toObject();
      check(picked["domain"] == "frequency" && picked["frequency_hz"] == 20 &&
                !picked.contains("mode"),
            "MCP frequency");
      qInfo("E06N PASS MCP control_gui_viewport 2 3 5 and raw 4 -> 5, distinct "
            "modal and frequency details");
    }
    mark("动画选项 → 时间历程。非时间坐标使用按帧播放，时间同步不可选");
    action("animateOptions");
    auto tabs = qobject_cast<QTabWidget *>(get("movieTabs"));
    click(tabs->tabBar(), tabs->tabBar()->tabRect(1).center());
    check(!get("movieTimeBased")->isEnabled() &&
              qobject_cast<QRadioButton *>(get("movieFrameBased"))->isChecked(),
          "frame only");
    wait(930);
    button("movieCancel");
    mark("回到活动步 / 帧。逐步只选模态、扫频和弧长，检查场数据横坐标");
    action("resultActiveFramesAction");
    list = qobject_cast<QTreeWidget *>(get("activeList"));
    auto only = [&](int k) {
      list->findChild<QAction *>("activeNone")->trigger();
      wait(360);
      auto row = list->topLevelItem(k);
      auto pt = list->visualItemRect(row).center();
      pt.setX(83);
      click(list->viewport(), pt);
      row->setExpanded(true);
      wait(370);
    };
    only(0);
    auto first = list->topLevelItem(0);
    auto point = list->visualItemRect(first->child(0)).center();
    point.setX(90);
    click(list->viewport(), point);
    button("activeApply");
    capture("modal", "Mode", {1, 2, 3});
    first->setExpanded(false);
    only(1);
    button("activeApply");
    capture("sweep", "Frequency (Hz)", {4, 5, 6});
    list->topLevelItem(1)->setExpanded(false);
    only(2);
    button("activeApply");
    capture("arc", "Arc length", {7, 8, 9});
    mark("Riks 周期从 0.8 调到 1.6。中间帧弧长由 0.25 变成 "
         "0.5，载荷比例因子保持 0.7");
    period = qobject_cast<QLineEdit *>(get("activePeriod2"));
    input("activePeriod2", "1.6");
    period->editingFinished();
    wait(1150);
    button("activeApply");
    capture("scaled", "Arc length", {7, 8, 9});
    button("activeClose");
    action("resultStepFrameAction");
    frames = qobject_cast<QTreeWidget *>(get("resultFrames"));
    pick(frames, 1);
    check(frames->currentItem()->text(1) == "0.5" &&
              frames->currentItem()->text(2) == "0.7",
          "arc and LPF");
    auto scaled = details(8);
    check(scaled["domain"] == "arc" && scaled["arc_length"] == .5 &&
              scaled["load_factor"] == .7,
          "MCP scaled arc");
    qInfo("E06N PASS MCP base state, scaled arc 0.5, LPF 0.7");
    pick(frames, 2);
    check(frames->currentItem()->text(1) == "1.6" &&
              frames->currentItem()->text(2) == "0.45",
          "descending LPF");
    button("resultFrameClose");
    mark("回读归档作业，确认会话调整没有写入原始步数据。进入交换执行 MCP "
         "只读自测");
    check(readJobs() == initial && model_session_.revision() == rev,
          "immutable MCP job");
    module(8);
    QString reason;
    check(start_mcp_bridge(0, &reason), "bridge " + reason);
    auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
    button("caeExchange");
    checkBridge();
    button("caeClose");
    qInfo("E06N PASS modal, frequency, Riks, base state, 8 field sequences and "
          "MCP");
    qInfo("cae_ui_e06_domains PASS");
    return;
  }
  if ((scenario >= 58 && scenario <= 62) || scenario == 74) {
    auto action = [&](QString key) {
      auto a = findChild<QAction *>(key);
      check(a && a->isEnabled(), "action " + key);
      a->trigger();
      wait();
    };
    auto radio = [&](QString id) {
      auto b = get(id);
      click(b, {9, b->height() / 2});
    };
    const bool phasors = scenario == 62;
    bool tensorCase = scenario >= 61;
    mark(phasors      ? "作业管理器 → Response → "
                        "结果。读取复数应力与复数位移，节点和形心各有六对分量"
         : tensorCase ? "作业管理器 → Response → 结果。读取 27 "
                        "个六面体，节点和形心均含应力 S"
                      : "作业管理器 → Response → "
                        "结果。读取本地合成梁，两帧均含实部和虚部");
    QString base = phasors ? "phasors" : tensorCase ? "tensors" : "symbols";
    QString docs = QFileInfo(__FILE__).absolutePath() +
                   (phasors      ? "/../docs/p0-e06t/"
                    : tensorCase ? "/../docs/p0-e06s/"
                                 : "/../docs/p0-e06p/");
    for (QString file : {base + ".gmp.yaml", base + ".e"})
      check(QFile::copy(docs + file, dir + "/" + file), "copy " + file);
    check(load_project(dir + "/" + base + ".gmp.yaml"), base + " project");
    auto args = scope();
    args["kind"] = "Jobs";
    auto readJobs = [&] {
      return native_model_rpc("cae_model_read", args)["objects"].toArray();
    };
    auto initial = readJobs();
    auto rev = model_session_.revision();
    check(initial.size() == 1 &&
              initial.at(0)["params"]["job_id"] == "example_" + base,
          "job id");
    module(10);
    button("caeJobs");
    cell(0, 0);
    button("caeResults");
    auto primary = qobject_cast<QComboBox *>(get("caePrimaryField"));
    auto field = [&](QString key) {
      auto i = primary->findData(key);
      check(i >= 0 && primary->itemText(i).contains('*'),
            "paired field " + key);
      primary->setCurrentIndex(i);
      primary->activated(i);
      wait(620);
    };
    if (tensorCase) {
      mark("选择总帧 1，打开变形，位移系数为 1。保留单独的 disp 变形变量");
    } else {
      field("P:S");
      check(primary->findData("P:orphan.real") >= 0 &&
                primary->findData("P:S.real") < 0,
            "unpaired scalar");
      mark("固定总帧 1，打开变形，系数设为 1。星号表示复数变量，先看实部");
    }
    select("caeFrame", 1);
    if (!viewer_->deform_enable_->isChecked())
      button("caeDeform");
    qobject_cast<QDoubleSpinBox *>(get("caeScale"))->setValue(1);
    wait(750);
    check(viewer_->deform_vector_->currentData() == "disp",
          "deformation vector");
    get("caeDialog")->close();
    wait();
    auto view = [&](int id) {
      for (auto pane : get("viewportDesktop")->findChildren<QWidget *>())
        if (pane->property("viewportNumber").toInt() == id + 1 &&
            pane->isVisible())
          return pane->objectName() == "caeActivePane"
                     ? viewer_
                     : pane->findChild<VtkViewer *>("caePeerViewer");
      return static_cast<VtkViewer *>(nullptr);
    };
    auto glyph = [&](VtkViewer *v) {
      auto actors = v->renderer_->GetActors();
      actors->InitTraversal();
      vtkGlyph3DMapper *found = nullptr;
      while (auto actor = actors->GetNextActor())
        if (auto g = vtkGlyph3DMapper::SafeDownCast(actor->GetMapper());
            g && actor->GetVisibility()) {
          check(!found, "duplicate glyphs");
          found = g;
        }
      return found;
    };
    if (tensorCase) {
      QFile trace(dir + "/" + base + ".csv");
      check(trace.open(QIODevice::WriteOnly), "tensor trace");
      QTextStream out(&trace);
      out.setRealNumberPrecision(15);
      out << "stage,view,frame,x,y,z,nx,ny,nz,value,inward,length,scale\n";
      auto sample = [&](QString stage, int count, int id = 0) {
        auto v = view(id);
        check(v != nullptr, stage + " viewport");
        auto mapper = glyph(v);
        check(mapper && mapper->GetSourceIndexing(), stage + " tensor mapper");
        check(std::abs(v->actor_->GetProperty()->GetOpacity() - .14) < 1e-6,
              stage + " opacity");
        auto data = vtkDataSet::SafeDownCast(mapper->GetInputDataObject(0, 0));
        check(data && data->GetNumberOfPoints() == count,
              stage + " count " +
                  QString::number(data ? data->GetNumberOfPoints() : -1));
        auto pd = data->GetPointData();
        auto dirs = pd->GetArray("SymbolDirection"),
             values = pd->GetArray("SymbolValue"),
             heads = pd->GetArray("Compression"),
             lengths = pd->GetArray("SymbolLength");
        check(dirs && values && heads && lengths && mapper->GetSource(0) &&
                  mapper->GetSource(1),
              "tensor data");
        for (int k : {0, 1}) {
          auto source = mapper->GetSource(k);
          check(source->GetNumberOfPoints() >= 6 &&
                    source->GetPoint(1)[0] == 1 - k,
                "wire tips");
        }
        for (int i = 0; i < count; ++i) {
          double p[3], n[3];
          data->GetPoint(i, p);
          dirs->GetTuple(i, n);
          double val = values->GetComponent(i, 0);
          if (stage == "all")
            check(std::abs(mapper->GetScaleFactor() - .0125) < 1e-8,
                  "first tensor scale");
          check((val < 0) == bool(heads->GetComponent(i, 0)),
                stage + " stress sign");
          out << stage << ',' << id << ',' << v->current_time_step_index();
          for (double a : p)
            out << ',' << a;
          for (double a : n)
            out << ',' << a;
          out << ',' << val << ',' << heads->GetComponent(i, 0) << ','
              << lengths->GetComponent(i, 0) << ',' << mapper->GetScaleFactor()
              << '\n';
        }
        out.flush();
        wait(830);
      };
      auto activate = [&](QString key, int i) {
        auto box = qobject_cast<QComboBox *>(get(key));
        check(box && box->isEnabled() && i >= 0 && i < box->count(), key);
        box->showPopup();
        wait(520);
        box->hidePopup();
        box->setCurrentIndex(i);
        box->activated(i);
        wait(620);
      };
      auto choose = [&](int index) {
        auto list = qobject_cast<QListWidget *>(get("symbolComponents"));
        check(list && list->isEnabled() && list->count() > index,
              "tensor component");
        click(list->viewport(),
              list->visualItemRect(list->item(index)).center());
      };
      mark("绘图 → 符号 → 在变形形状上。结果 → 场输出 → "
           "符号变量，按存储位置筛选");
      action("symbolDeformed");
      action("resultFieldOutput");
      auto list = qobject_cast<QTreeWidget *>(get("symbolNames"));
      check(list->findItems("S", Qt::MatchExactly).size() == 2 &&
                list->topLevelItemCount() == 3,
            "same label, reject partial");
      radio("symbolFilter");
      select("symbolLocation", 1);
      auto pickLocation = [&](QString description) {
        int shown = 0;
        for (int i = 0; i < list->topLevelItemCount(); ++i) {
          auto item = list->topLevelItem(i);
          if (item->isHidden())
            continue;
          ++shown;
          if (item->text(0) == "S") {
            check(item->text(1).contains(description) &&
                      item->text(1).startsWith("*") == phasors,
                  "location and complex indicator");
            click(list->viewport(), list->visualItemRect(item).center());
          }
        }
        check(shown == (description == "节点" ? 2 : 1), "filter");
      };
      pickLocation("单元形心");
      check(qobject_cast<QRadioButton *>(get("tensorPrincipal"))->isChecked(),
            "default principal");
      mark(
          "形心 S → 全部主分量，应用。27 个单元各三对箭头，受拉向外、受压向内");
      button("fieldApply");
      button("fieldCancel");
      mark("选项 → 通用 → 其他 → 半透明，不透明度设为 "
           "0.14，查看内部单元的拉压箭头");
      action("commonPlotOptions");
      auto common = qobject_cast<QTabWidget *>(get("superTabs"))->tabBar();
      click(common, common->tabRect(2).center());
      if (!qobject_cast<QCheckBox *>(get("superTranslucent"))->isChecked())
        radio("superTranslucent");
      qobject_cast<QSlider *>(get("opacitySlider"))->setValue(14);
      wait();
      button("superApply");
      button("superCancel");
      if (scenario == 74) {
        QFile report(dir + "/limits.csv");
        check(report.open(QIODevice::WriteOnly), "limits trace");
        QTextStream csv(&report);
        csv.setRealNumberPrecision(16);
        csv << "stage,view,frame,x,y,z,value,shown,low,high,label,pixels\n";
        auto inspect = [&](QString key, int expected, bool labels, int id = 0) {
          auto v = view(id);
          check(v && glyph(v), key + " glyph");
          v->render_window_->Render();
          auto g = glyph(v);
          auto data = vtkPolyData::SafeDownCast(g->GetInput());
          auto pd = data->GetPointData();
          auto val = pd->GetArray("SymbolValue");
          auto mask = pd->GetArray("SymbolMask");
          auto text =
              vtkStringArray::SafeDownCast(pd->GetAbstractArray("SymbolLabel"));
          check(val && mask && bool(text) == labels, key + " arrays");
          double *range = g->GetLookupTable()->GetRange();
          auto props = v->renderer_->GetViewProps();
          props->InitTraversal();
          int pixels = 0;
          while (auto prop = props->GetNextProp()) {
            auto actor = vtkActor2D::SafeDownCast(prop);
            auto image = actor && actor->GetVisibility()
                             ? vtkImageMapper::SafeDownCast(actor->GetMapper())
                             : nullptr;
            if (!image)
              continue;
            auto input = image->GetInput();
            auto rgba = static_cast<unsigned char *>(input->GetScalarPointer());
            check(rgba && input->GetNumberOfScalarComponents() == 4,
                  "label layer");
            for (vtkIdType j = 0; j < input->GetNumberOfPoints(); ++j)
              if (rgba[4 * j + 3] && rgba[4 * j + 1] > 150)
                ++pixels;
          }
          int shown = 0;
          for (vtkIdType i = 0; i < data->GetNumberOfPoints(); ++i) {
            auto p = data->GetPoint(i);
            bool on = mask->GetComponent(i, 0);
            shown += on;
            QString str =
                text ? QString::fromStdString(text->GetValue(i)) : QString();
            check(!str.isEmpty() == (on && labels), key + " label mask");
            csv << key << ',' << id << ',' << v->current_time_step_index()
                << ',' << p[0] << ',' << p[1] << ',' << p[2] << ','
                << val->GetComponent(i, 0) << ',' << int(on) << ',' << range[0]
                << ',' << range[1] << ',' << str << ',' << pixels << '\n';
          }
          csv.flush();
          check(shown == expected && (pixels > 0) == (labels && shown > 0),
                key + " shown " + QString::number(shown) + " pixels " +
                    QString::number(pixels));
          wait(900);
        };
        auto tab = [&](QString id, int index) {
          auto b = qobject_cast<QTabWidget *>(get(id))->tabBar();
          click(b, b->tabRect(index).center());
        };
        auto on = [&](QString id) {
          return qobject_cast<QAbstractButton *>(get(id))->isChecked();
        };
        auto options = [&] { action("symbolOptionsAction"); };
        mark("符号变量选全部直接分量。检查默认图例和全部 162 支箭头");
        activate("fieldType", 2);
        activate("fieldRefinement", 5);
        inspect("direct", 162, false);
        mark("选项 → 符号 → 限值 → 张量。指定范围后应用，保留大于 2 且不超过 4 "
             "的值");
        options();
        check(qobject_cast<QTabWidget *>(get("symbolStyleTabs"))->count() == 2,
              "two styles");
        qobject_cast<QSlider *>(get("arrowSize"))->setValue(14);
        tab("symbolTabs", 1);
        check(on("tensorMaxAuto") && on("tensorMinAuto"), "defaults");
        radio("tensorMaxSpecify");
        input("tensorMax", "4");
        radio("tensorMinSpecify");
        input("tensorMin", "2");
        button("symbolApply");
        inspect("band", 54, false);
        mark("标签 → 张量，勾选显示数值。检查默认黄色、科学计数法和两位小数");
        tab("symbolTabs", 2);
        check(!on("tensorLabels") && !get("tensorFormat")->isEnabled() &&
                  get("tensorTextColor")->property("color").value<QColor>() ==
                      QColor(Qt::yellow) &&
                  qobject_cast<QSpinBox *>(get("tensorDigits"))->value() == 2,
              "default labels");
        radio("tensorLabels");
        button("symbolApply");
        inspect("scientific", 54, true);
        mark("改为定点小数，保留一位。通过设置字体修改字号，应用后核对每对箭头"
             "的数值");
        select("tensorFormat", 1);
        qobject_cast<QSpinBox *>(get("tensorDigits"))->setValue(1);
        button("tensorFont");
        auto picker = qobject_cast<QFontDialog *>(get("tensorFontPicker"));
        picker->setCurrentFont(QFont("Arial", 11, QFont::Bold));
        wait(880);
        picker->accept();
        wait();
        button("symbolApply");
        inspect("fixed", 54, true);
        mark("把下限误填为 "
             "5，确定时应停留在限值页。检查图例不变，取消未应用的修改");
        tab("symbolTabs", 1);
        input("tensorMin", "5");
        button("symbolOK");
        check(get("symbolWarning")->isVisible(), "invalid limits");
        inspect("invalid", 54, true);
        button("symbolCancel");
        inspect("cancel", 54, true);
        mark("切到总帧 0。应力减半，上下限保持不变，值为 2 的箭头被排除");
        viewer_->set_time_step_index(0);
        wait();
        inspect("half", 36, true);
        mark("返回总帧 1，改用上限 −8、自动下限，查看受压符号与负值标签");
        viewer_->set_time_step_index(1);
        wait();
        options();
        tab("symbolTabs", 1);
        radio("tensorMinAuto");
        input("tensorMax", "-8");
        button("symbolOK");
        inspect("compression", 54, true);
        mark("切换到 disp 合量。矢量仍用自动范围，不继承张量的限值和标签");
        auto box = qobject_cast<QComboBox *>(get("fieldVector"));
        activate("fieldVector", box->findData("disp"));
        inspect("disp", 40, false);
        mark("矢量限值设为 0.15 至 "
             "0.25，标签选工程计数法。用文字颜色对话框改为青色");
        options();
        tab("symbolTabs", 1);
        radio("vectorMaxSpecify");
        input("vectorMax", "0.25");
        radio("vectorMinSpecify");
        input("vectorMin", "0.15");
        tab("symbolTabs", 2);
        radio("vectorLabels");
        select("vectorFormat", 2);
        button("vectorTextColor");
        auto color = qobject_cast<QColorDialog *>(get("vectorTextColorPicker"));
        color->setCurrentColor(Qt::cyan);
        wait(780);
        color->accept();
        wait();
        button("symbolOK");
        inspect("engineering", 12, true);
        mark("新建视口，检查两个视口继承相同限值与工程标签。右侧关闭绘图选项联"
             "动");
        action("viewportCreate");
        inspect("copy", 12, true, 0);
        inspect("copy", 12, true, 1);
        action("linkManager");
        if (!on("linkEnabled"))
          radio("linkEnabled");
        button("linkAll");
        radio("linkPlotOptions");
        button("linkOK");
        mark("右侧恢复自动限值、关闭标签，左侧应保留原图。最后回读归档作业");
        options();
        tab("symbolTabs", 1);
        radio("vectorMinAuto");
        radio("vectorMaxAuto");
        tab("symbolTabs", 2);
        radio("vectorLabels");
        button("symbolOK");
        inspect("independent", 12, true, 0);
        inspect("independent", 40, false, 1);
      } else if (phasors) {
        sample("real", 162);
        auto form = [&](int mode, double angle = 0.) {
          action("resultOptionsAction");
          radio("numericForm" + QString::number(mode));
          if (mode == 4) {
            qobject_cast<QDoubleSpinBox *>(get("complexAngle"))
                ->setValue(angle);
            wait();
          }
          button("resultOptionsOK");
        };
        mark("结果 → 选项 → 复数形式 → 虚部。主轴旋转 45°，形心随虚部位移移动");
        form(3);
        sample("imag", 162);
        mark("指定角度 −90°，应力和位移与虚部逐点一致。再改为 "
             "45°，观察主轴随相位旋转");
        form(4, -90);
        sample("minus90", 162);
        form(4, 45);
        sample("angle45", 162);
        mark("切换幅值。先分别计算实部和虚部主值，再按同一排序求幅值。方向取实"
             "部主轴");
        form(0);
        sample("magnitude", 162);
        mark("节点 S → "
             "最大绝对主值。实部由最大主值主导，虚部由最小主值主导，分别选取后"
             "再求幅值");
        activate("fieldType", 2);
        auto box = qobject_cast<QComboBox *>(get("fieldVector"));
        check(box->currentData() == "phasor:C:S" &&
                  box->currentText().contains("*"),
              "complex toolbar");
        activate("fieldVector", box->findData("phasor:P:S"));
        activate("fieldRefinement", 4);
        sample("dominant", 128);
        activate("fieldVector", box->findData("phasor:C:S"));
        mark("切换相位角。主值不适用相位，图例提示保留实部。改选 "
             "S11，读取分量相位");
        form(1);
        sample("fallback", 162);
        activate("fieldRefinement", 6);
        sample("phase", 54);
        mark("查看 S11 "
             "分量包络最小值，再切回全部主分量。各主值在自己的极小角度取向");
        form(5);
        sample("directMin", 54);
        activate("fieldRefinement", 0);
        sample("minimum", 162);
        mark("查看最大值和最大绝对值包络。主值由整周瞬时张量计算，分量峰值不要"
             "求同相");
        form(6);
        sample("maximum", 162);
        form(7);
        sample("absmax", 162);
        mark("工具栏切换节点 S 和指定角度 30°，核对内部节点。再切回形心 S");
        form(4, 30);
        activate("fieldVector", box->findData("phasor:P:S"));
        sample("nodes", 384);
        activate("fieldVector", box->findData("phasor:C:S"));
        mark("改成虚部并试选实部，取消后仍为虚部。动画 → 谐波，首帧从 0° 开始");
        form(3);
        action("resultOptionsAction");
        radio("numericForm2");
        button("resultOptionsCancel");
        sample("cancel", 162);
        action("animateHarmonic");
        button("movieFirst");
        sample("step0", 162);
        mark("逐帧前进到 "
             "180°。固定箭头比例，观察第二主值换向、主轴旋转及形心位移");
        for (int i = 1; i <= 6; ++i) {
          button("movieNext");
          sample(QString("step%1").arg(30 * i), 162);
        }
        mark(
            "完成动画。静态结果恢复为虚部，切换总帧 0，复核半幅应力与半幅位移");
        button("movieDone");
        sample("restore", 162);
        viewer_->set_time_step_index(0);
        wait();
        sample("first", 162);
      } else {
        sample("all", 162);
        mark("选择最大主值。试选最小主值后取消，图中仍显示最大主值");
        action("resultFieldOutput");
        radio("tensorOnePrincipal");
        choose(0);
        button("fieldApply");
        choose(2);
        button("fieldCancel");
        sample("max", 54);
        mark("场输出工具栏 → 符号变量，依次查看中间、最小和最大绝对主值");
        activate("fieldType", 2);
        auto box = qobject_cast<QComboBox *>(get("fieldVector"));
        check(box->currentData() == "tensor:C:S", "toolbar centroid");
        activate("fieldRefinement", 2);
        sample("mid", 54);
        activate("fieldRefinement", 3);
        sample("min", 54);
        activate("fieldRefinement", 4);
        sample("abs", 54);
        mark(
            "改为全部直接分量，再在场输出对话框中只选 S22，核对全局第二轴方向");
        activate("fieldRefinement", 5);
        sample("direct", 162);
        button("fieldEdit");
        radio("tensorOneDirect");
        choose(1);
        button("fieldOK");
        sample("s22", 54);
        mark("同名 S 切换至节点，选全部主分量。64 个节点包含 8 个内部节点");
        button("fieldEdit");
        list = qobject_cast<QTreeWidget *>(get("symbolNames"));
        radio("symbolFilter");
        pickLocation("节点");
        radio("tensorPrincipal");
        button("fieldOK");
        sample("nodes", 384);
        mark("切回形心 S，切到总帧 0。幅值和位移减半，箭头按本帧峰值归一化");
        activate("fieldVector", box->findData("tensor:C:S"));
        viewer_->set_time_step_index(0);
        wait();
        sample("first", 162);
        mark("回到总帧 1，绘图 → 符号 → 在两种形状上，比较形心与变形后的位置");
        viewer_->set_time_step_index(1);
        wait();
        action("symbolBoth");
        sample("both", 324);
        mark("符号绘图选项 → 张量，尺寸调到 "
             "12。切回未变形形状，保留主方向和应力值");
        action("symbolOptionsAction");
        auto slider = qobject_cast<QSlider *>(get("arrowSize"));
        slider->setValue(12);
        wait();
        button("symbolOK");
        action("symbolUndeformed");
        sample("original", 162);
        mark("创建视口并开启联动，取消场输出联动。右图单独选 "
             "S11，左图保留全部主分量");
        action("viewportCreate");
        action("linkManager");
        if (!qobject_cast<QCheckBox *>(get("linkEnabled"))->isChecked())
          radio("linkEnabled");
        button("linkAll");
        radio("linkField");
        button("linkOK");
        activate("fieldRefinement", 6);
        sample("separate", 162);
        sample("separate", 54, 1);
        mark("恢复场输出联动，切至 S33。回到矢量 "
             "disp，检查原矢量样式和模型版本");
        action("linkManager");
        radio("linkField");
        button("linkOK");
        activate("fieldRefinement", 8);
        sample("linked", 54);
        sample("linked", 54, 1);
        activate("fieldVector", box->findData("disp"));
        for (int i : {0, 1})
          check(glyph(view(i)) && !glyph(view(i))->GetSourceIndexing(),
                "vector restore");
        action("symbolOptionsAction");
        check(qobject_cast<QSlider *>(get("arrowSize"))->value() == 6,
              "independent style");
        button("symbolCancel");
      }
      check(readJobs() == initial && model_session_.revision() == rev,
            "immutable");
      mark("交换 → MCP 只读自测，回读当前会话、工具清单和归档作业");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      if (scenario == 74) {
        qInfo("E06AF PASS symbol limits and labels, validation, frame, "
              "viewport inheritance and MCP");
        qInfo("cae_ui_e06_symbol_limits PASS");
        return;
      }
      if (phasors) {
        qInfo("E06T PASS complex stress, eight forms, nodal and centroid, "
              "harmonic rotation, restore, frame change and MCP");
        qInfo("cae_ui_e06_phasors PASS");
        return;
      }
      qInfo("E06S PASS tensor principal and direct components, paired tips, "
            "filter, internal nodes and cells, both shapes, linked viewports "
            "and MCP");
      qInfo("cae_ui_e06_tensors PASS");
      return;
    }
    if (scenario == 60) {
      QFile trace(dir + "/shapes.csv");
      check(trace.open(QIODevice::WriteOnly), "shape log");
      QTextStream out(&trace);
      out.setRealNumberPrecision(16);
      out << "stage,view,frame,layer,node,x,y,z,dx,dy,dz,opacity,colors,legend,"
             "arrows\n";
      auto plot = [&](QString key) {
        auto a = findChild<QAction *>(key);
        check(a && a->isEnabled(), "plot " + key);
        auto menu = qobject_cast<QMenu *>(a->parent());
        if (menu && recording) {
          menu->popup(mapToGlobal(QPoint(290, 105)));
          menu->setActiveAction(a);
          wait(480);
          menu->hide();
        }
        a->trigger();
        wait(770);
      };
      auto sample = [&](QString stage, int id, bool warp, int colors,
                        int arrows, double opacity = -1., double offset = 0.) {
        auto v = view(id);
        check(v && v->deform_enable_->isChecked() == warp, stage + " warp");
        auto base = v->geom_->GetOutput();
        auto actors = v->renderer_->GetActors();
        actors->InitTraversal();
        vtkActor *extra = nullptr;
        while (auto actor = actors->GetNextActor()) {
          auto mapper = vtkDataSetMapper::SafeDownCast(actor->GetMapper());
          if (actor != v->actor_ && actor->GetVisibility() && mapper &&
              mapper->GetInput() &&
              mapper->GetInput()->GetNumberOfPoints() == 36) {
            check(!extra, stage + " duplicate");
            extra = actor;
          }
        }
        check(bool(extra) == (opacity >= 0), stage + " overlay");
        auto g = glyph(v);
        auto data =
            g ? vtkDataSet::SafeDownCast(g->GetInputDataObject(0, 0)) : nullptr;
        check((data ? data->GetNumberOfPoints() : 0) == arrows,
              stage + " arrows");
        check(bool(v->scalar_bar_->GetVisibility()) == bool(colors),
              stage + " legend");
        for (int pass = 0; pass < (extra ? 2 : 1); ++pass) {
          auto actor = pass ? extra : v->actor_.GetPointer();
          auto m = vtkDataSetMapper::SafeDownCast(actor->GetMapper());
          check(m && bool(m->GetScalarVisibility()) ==
                         bool(colors & (1 << pass)),
                stage + " colors");
          m->Update();
          auto surface = m->GetInput();
          check(surface->GetNumberOfPoints() == 36, stage + " nodes");
          if (pass && stage == "wire") {
            auto prop = actor->GetProperty();
            auto rgb = prop->GetColor();
            check(prop->GetRepresentation() == VTK_WIREFRAME && rgb[0] == 1 &&
                      rgb[1] == 0 && rgb[2] == 0,
                  "wire color");
          }
          if (colors) {
            double peak = stage == "first" ? 1.5 : 3.;
            check(
                m->GetArrayName() && QByteArray(m->GetArrayName()) == "S" &&
                    std::abs(m->GetScalarRange()[1] - peak) < 1.e-6 &&
                    std::abs(
                        surface->GetPointData()->GetArray("S")->GetRange()[1] -
                        peak) < 1.e-6,
                stage + " contour range");
          }
          if (pass)
            check(std::abs(actor->GetProperty()->GetOpacity() - opacity) < 1e-8,
                  stage + " opacity");
          for (int i = 0; i < 36; ++i) {
            double p[3], q[3];
            base->GetPoint(i, p);
            surface->GetPoint(i, q);
            out << stage << ',' << id << ',' << v->current_time_step_index()
                << ',' << pass << ',' << i;
            for (double c : p)
              out << ',' << c;
            for (int j = 0; j < 3; ++j) {
              out << ',' << q[j] - p[j];
              double expected = pass ? offset
                                : warp && j == 1
                                    ? p[0] * (stage == "first" ? .0375 : .075)
                                    : 0.;
              if (pass && stage == "wire")
                expected = j == 0 ? .1 : j == 1 ? -.2 : .05;
              check(std::abs(q[j] - p[j] - expected) < 1e-6,
                    stage + " coordinates");
              if (data && (!pass || arrows == 72))
                check(std::abs(data->GetPoint(i + pass * 36)[j] - q[j]) < 1e-6,
                      stage + " glyph origin");
            }
            out << ',' << actor->GetProperty()->GetOpacity() << ','
                << m->GetScalarVisibility() << ','
                << v->scalar_bar_->GetVisibility() << ',' << arrows << '\n';
          }
        }
        out.flush();
        wait(470);
      };
      mark("绘图 → 未变形形状。关闭云图和箭头，核对梁端回到初始位置");
      plot("plotOriginal");
      sample("original", 0, false, 0, 0);
      mark("场输出 → 变形变量。同步绘图状态开启，梁端沿 Y 移动 0.6");
      auto role = qobject_cast<QComboBox *>(get("fieldType"));
      auto change = [&](int i) {
        role->setCurrentIndex(i);
        role->activated(i);
        wait(800);
      };
      change(1);
      sample("deformed", 0, true, 0, 0);
      mark("允许多个绘图状态，再选未变形形状。半透明原形与变形梁同时显示");
      plot("plotMultiple");
      plot("plotOriginal");
      sample("superimpose", 0, true, 0, 0, .3);
      mark("选项 → 叠加 → 其他。关闭半透明，均匀偏移 0.001，应用后取消试改");
      plot("superimposeOptions");
      auto page = [&](QString key, int i) {
        auto t = qobject_cast<QTabWidget *>(get(key))->tabBar();
        click(t, t->tabRect(i).center());
      };
      page("superTabs", 2);
      radio("superTranslucent");
      page("superOther", 1);
      select("superOffset", 1);
      auto box = qobject_cast<QDoubleSpinBox *>(get("superDelta0"));
      box->setValue(.001);
      wait();
      button("superApply");
      box->setValue(.2);
      wait();
      button("superCancel");
      sample("offset", 0, true, 0, 0, 1., .001);
      mark("关闭多个绘图状态，优先保留未变形形状。关闭同步，切回主变量仍保留原"
           "形");
      plot("plotMultiple");
      sample("priority", 0, false, 0, 0);
      button("fieldSync");
      change(0);
      sample("unsynced", 0, false, 0, 0);
      mark("恢复同步，选择主变量 S。绘图 → 云图 → 在两种形状上，比较同一帧");
      button("fieldSync");
      field("P:S");
      sample("primary", 0, true, 1, 0);
      plot("contourBoth");
      sample("contours", 0, true, 3, 0, 1., .001);
      mark(
          "切换至总帧 0。梁端位移降为 0.3，两层云图上限均为 1.5，再返回总帧 1");
      viewer_->set_time_step_index(0);
      wait(740);
      sample("first", 0, true, 3, 0, 1., .001);
      viewer_->set_time_step_index(1);
      wait(740);
      sample("return", 0, true, 3, 0, 1., .001);
      mark("绘图 → 符号 → 在两种形状上。两组箭头分别从原始节点和变形节点出发");
      plot("symbolBoth");
      sample("symbols", 0, true, 0, 72, 1., .001);
      mark("切回变形形状上的符号，允许多个绘图状态，叠加变形云图。关闭多选保留"
           "云图");
      plot("symbolDeformed");
      plot("plotMultiple");
      plot("contourDeformed");
      sample("mix", 0, true, 1, 36);
      plot("plotMultiple");
      sample("single", 0, true, 1, 0);
      mark("创建第二视口，取消绘图状态联动。右图显示未变形形状，左图保留云图");
      action("viewportCreate");
      action("linkManager");
      if (!qobject_cast<QCheckBox *>(get("linkEnabled"))->isChecked())
        radio("linkEnabled");
      button("linkAll");
      radio("linkPlotState");
      button("linkOK");
      plot("plotOriginal");
      sample("separate", 0, true, 1, 0);
      sample("separate", 1, false, 0, 0);
      mark("切回左图，恢复绘图状态联动。选择变形形状，两个视口均撤去图例");
      action("viewportPrevious");
      action("linkManager");
      radio("linkPlotState");
      button("linkOK");
      plot("plotWarped");
      sample("linked", 0, true, 0, 0);
      sample("linked", 1, true, 0, 0);
      mark("在两种形状上恢复云图。检查叠加偏移、当前帧、模型版本与作业记录");
      plot("contourBoth");
      sample("restored", 0, true, 3, 0, 1., .001);
      sample("restored", 1, true, 3, 0, 1., .001);
      mark("叠加选项改为红色线框，非均匀偏移设为 0.1、−0.2、0.05。核对两图");
      plot("plotWarped");
      plot("plotMultiple");
      plot("plotOriginal");
      plot("superimposeOptions");
      select("superRender", 1);
      page("superTabs", 1);
      button("superEdge");
      auto picker = qobject_cast<QColorDialog *>(get("superColorPicker"));
      picker->setCurrentColor(QColor(255, 0, 0));
      wait(690);
      picker->accept();
      wait();
      page("superTabs", 2);
      page("superOther", 1);
      select("superOffset", 2);
      int axis = 0;
      for (double value : {.1, -.2, .05}) {
        qobject_cast<QDoubleSpinBox *>(
            get("superDelta" + QString::number(axis++)))
            ->setValue(value);
        wait(380);
      }
      button("superOK");
      sample("wire", 0, true, 0, 0, 1.);
      sample("wire", 1, true, 0, 0, 1.);
      plot("plotMultiple");
      plot("contourDeformed");
      check(readJobs() == initial && model_session_.revision() == rev,
            "immutable");
      mark("交换 → MCP 只读自测。核对会话和归档作业");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("E06R PASS shape plots, multiple states, opacity and offset, both "
            "contours and symbols, state priority, two viewports and MCP");
      qInfo("cae_ui_e06_shapes PASS");
      return;
    }
    if (scenario == 59) {
      auto activate = [&](QString id, int i) {
        auto combo = qobject_cast<QComboBox *>(get(id));
        check(combo && combo->isEnabled() && i >= 0 && i < combo->count(),
              "activate " + id + " " + QString::number(i));
        combo->showPopup();
        wait(360);
        combo->hidePopup();
        combo->setCurrentIndex(i);
        combo->activated(i);
        wait(480);
      };
      auto vector = [&](QString name) {
        auto combo = qobject_cast<QComboBox *>(get("fieldVector"));
        activate("fieldVector", combo->findData(name));
      };
      auto slide = [&](QString id, int value) {
        auto s = qobject_cast<QSlider *>(get(id));
        check(s && s->isEnabled(), id);
        s->setValue(value);
        wait(490);
      };
      auto options = [&] {
        auto menu = findChild<QMenu *>("xyOptionsRoot");
        check(menu && menu->actions().contains(
                          findChild<QAction *>("symbolOptionsAction")),
              "symbol options");
        action("symbolOptionsAction");
      };
      QFile trace(dir + "/arrows.csv");
      check(trace.open(QIODevice::WriteOnly), "trace");
      QTextStream out(&trace);
      out.setRealNumberPrecision(17);
      out << "state,view,scale,span,peak,world,pixels,dx,dy,dz,count,colors,"
             "spectrum,dscale\n";
      auto sample = [&](QString state, int id = 0) {
        auto v = view(id);
        check(v && v->current_time_step_index() == 1, state + " frame");
        auto g = glyph(v);
        check(g != nullptr, state + " glyph");
        auto data = vtkDataSet::SafeDownCast(g->GetInputDataObject(0, 0));
        auto values = data->GetPointData();
        auto lengths = values->GetArray("SymbolLength");
        auto arrows = values->GetArray("SymbolDirection");
        auto mask = values->GetArray("SymbolMask");
        check(lengths && arrows && mask && lengths->GetNumberOfTuples() == 36,
              state + " arrays");
        int count = 0, last = 0;
        for (int i = 0; i < 36; ++i) {
          if (mask->GetComponent(i, 0))
            ++count;
          double point[3];
          data->GetPoint(i, point);
          if (point[0] > data->GetPoint(last)[0])
            last = i;
        }
        auto cam = v->renderer_->GetActiveCamera();
        double span =
            cam->GetParallelProjection()
                ? 2 * cam->GetParallelScale()
                : 2 * cam->GetDistance() *
                      std::tan(qDegreesToRadians(.5 * cam->GetViewAngle()));
        double peak = lengths->GetRange()[1],
               world = peak * g->GetScaleFactor();
        auto r = v->renderer_;
        auto center = cam->GetFocalPoint(), up = cam->GetViewUp();
        auto project = [&](double amount) {
          r->SetWorldPoint(center[0] + up[0] * amount,
                           center[1] + up[1] * amount,
                           center[2] + up[2] * amount, 1);
          r->WorldToDisplay();
          auto p = r->GetDisplayPoint();
          return QPointF(p[0], p[1]);
        };
        auto pixels =
            QLineF(project(0), project(world)).length() / r->GetSize()[1];
        out << state << ',' << id << ',' << g->GetScaleFactor() << ',' << span
            << ',' << peak << ',' << world << ',' << pixels;
        for (int j = 0; j < 3; ++j)
          out << ',' << arrows->GetComponent(last, j);
        out << ',' << count << ','
            << g->GetLookupTable()->GetNumberOfAvailableColors() << ','
            << g->GetScalarVisibility() << ',' << v->deform_scale_->value()
            << '\n';
        out.flush();
        check(count > 0 && world > 0, state + " visible");
        wait(440);
      };
      mark("场输出工具栏 → 主变量 Flux，选择第二分量。变形变量单独选 disp");
      field("P:Flux");
      activate("fieldRefinement", 2);
      check(viewer_->mapper_->GetArrayComponent() == 1 &&
                std::abs(viewer_->mapper_->GetScalarRange()[1] - .8) < 1.e-6,
            "Flux2 range");
      activate("fieldType", 1);
      vector("disp");
      mark("关闭同步绘图状态，选择符号变量 "
           "Flux。保留原云图，再开启同步显示箭头");
      button("fieldSync");
      activate("fieldType", 2);
      vector("Flux");
      check(!glyph(viewer_) && viewer_->deform_vector_->currentData() == "disp",
            "sync off");
      button("fieldSync");
      activate("fieldRefinement", 0);
      sample("default");
      mark("打开场输出对话框，核对符号变量。选项 → 符号，模型尺寸从默认 6 调到 "
           "12");
      button("fieldEdit");
      check(
          qobject_cast<QTabWidget *>(get("fieldOutputTabs"))->currentIndex() ==
              2,
          "symbol tab");
      button("fieldCancel");
      options();
      auto size = qobject_cast<QSlider *>(get("arrowSize"));
      check(size->minimum() == 0 && size->maximum() == 30 && size->value() == 6,
            "default size");
      slide("arrowSize", 12);
      select("arrowHead", 2);
      select("arrowWidth", 2);
      button("symbolApply");
      slide("arrowSize", 0);
      button("symbolCancel");
      sample("model");
      mark("将变形系数调到 "
           "3。箭头不随位移放大，再放大相机，核对箭头随模型一起放大");
      viewer_->deform_scale_->setValue(3.);
      wait(670);
      sample("warp");
      auto zoom = [&](double z) {
        viewer_->renderer_->GetActiveCamera()->Zoom(z);
        viewer_->render_window_->Render();
        wait(540);
      };
      zoom(1.3);
      sample("zoom");
      mark("切换到屏幕尺寸。相机缩小后，最大箭头仍占视口高度的 12%");
      options();
      select("arrowBasis", 1);
      button("symbolOK");
      sample("screen");
      zoom(1. / 1.3);
      sample("unzoom");
      mark("颜色类型选统一，改为青色。勾选等长箭头并将符号密度减半");
      options();
      select("arrowColorMode", 1);
      button("arrowColor");
      auto picker = qobject_cast<QColorDialog *>(get("arrowColorPicker"));
      check(picker != nullptr, "picker");
      picker->setCurrentColor(QColor(0, 255, 255));
      wait(780);
      picker->accept();
      wait();
      radio("arrowConstant");
      slide("arrowDensity", 50);
      button("symbolOK");
      sample("uniform");
      auto uniformGlyph = glyph(viewer_);
      auto actors = viewer_->renderer_->GetActors();
      actors->InitTraversal();
      bool cyan = false;
      while (auto a = actors->GetNextActor())
        if (a->GetMapper() == uniformGlyph) {
          auto color = a->GetProperty()->GetColor();
          cyan = color[0] == 0 && color[1] == 1 && color[2] == 1;
        }
      check(cyan, "cyan");
      mark("恢复按幅值显示，切回色谱并设为八个区间。选择 Flux2，创建第二视口");
      options();
      select("arrowColorMode", 0);
      slide("arrowIntervals", 8);
      slide("arrowDensity", 100);
      radio("arrowConstant");
      select("arrowBasis", 0);
      button("symbolOK");
      activate("fieldRefinement", 2);
      sample("component");
      action("viewportCreate");
      action("linkManager");
      if (!qobject_cast<QCheckBox *>(get("linkEnabled"))->isChecked())
        radio("linkEnabled");
      button("linkAll");
      radio("linkPlotOptions");
      button("linkOK");
      mark("联动管理器关闭绘图选项。右图改为尺寸 6，左图仍是 12");
      options();
      slide("arrowSize", 6);
      button("symbolOK");
      sample("separate", 0);
      sample("separate", 1);
      mark("恢复绘图选项联动，尺寸设为 "
           "9。两图同步切换为合量，确认模型和作业未变");
      action("linkManager");
      radio("linkPlotOptions");
      button("linkOK");
      options();
      slide("arrowSize", 9);
      button("symbolOK");
      activate("fieldRefinement", 0);
      sample("shared", 0);
      sample("shared", 1);
      activate("fieldType", 0);
      check(!glyph(view(0)) && !glyph(view(1)), "primary contours");
      for (int id : {0, 1})
        check(view(id)->array_combo_->currentData() == "P:Flux" &&
                  view(id)->mapper_->GetArrayComponent() == 1,
              "copied primary component");
      check(readJobs() == initial && model_session_.revision() == rev,
            "immutable");
      mark("交换 → MCP 只读自测，回读当前会话与归档作业");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("E06Q PASS primary Flux2, deformation, plot sync, 0..30 size, "
            "cyan, spectrum, density, screen zoom, two linked panels and MCP");
      qInfo("cae_ui_e06_arrows PASS");
      return;
    }
    auto choose = [&](QString name, int component) {
      action("resultFieldOutput");
      auto tabs = qobject_cast<QTabWidget *>(get("fieldOutputTabs"));
      if (tabs->currentIndex() != 2)
        click(tabs->tabBar(), tabs->tabBar()->tabRect(2).center());
      auto names = qobject_cast<QTreeWidget *>(get("symbolNames"));
      auto matches = names->findItems(name, Qt::MatchExactly);
      check(matches.size() == 1 && matches.first()->text(1).contains("*"),
            "complex " + name);
      click(names->viewport(), names->visualItemRect(matches.first()).center());
      if (component < 0)
        radio("symbolResultant");
      else {
        radio("symbolSelected");
        auto list = qobject_cast<QListWidget *>(get("symbolComponents"));
        click(list->viewport(),
              list->visualItemRect(list->item(component)).center());
      }
      wait(740);
    };
    mark("绘图 → 符号 → 在变形形状上。结果 → 场输出，切到符号变量，应用 Flux "
         "合量");
    action("symbolDeformed");
    choose("Flux", -1);
    button("fieldApply");
    button("fieldCancel");
    check(glyph(viewer_) && viewer_->deform_vector_->currentData() == "disp",
          "symbol independent");
    mark("创建视口，联动视口管理器中保留动画与场输出，关闭绘图状态和帧联动");
    action("viewportCreate");
    check(view(1) == viewer_ && view(0) && glyph(view(0)), "duplicate plot");
    action("linkManager");
    if (!qobject_cast<QCheckBox *>(get("linkEnabled"))->isChecked())
      radio("linkEnabled");
    button("linkAll");
    radio("linkPlotState");
    radio("linkFrame");
    button("linkOK");
    mark("右图切到未变形形状。两图保持同一符号变量，左图的箭头仍从变形后节点出"
         "发");
    action("symbolUndeformed");
    QFile trace(dir + "/symbols.csv");
    check(trace.open(QIODevice::WriteOnly), "trace");
    QTextStream out(&trace);
    out.setRealNumberPrecision(17);
    out << "state,view,raw,x,dx,dy,dz,vx,vy,vz,value\n";
    auto sample = [&](QString state, bool bothDeformed = false) {
      for (int id : {0, 1}) {
        auto v = view(id);
        auto g = glyph(v);
        check(g && v->current_time_step_index() == 1 &&
                  v->deform_enable_->isChecked() == (id == 0 || bothDeformed) &&
                  !v->scalar_bar_->GetVisibility(),
              state + " symbol state " + QString::number(id));
        auto data = vtkDataSet::SafeDownCast(g->GetInputDataObject(0, 0));
        auto raw = v->geom_->GetOutput();
        const bool staticZero = state == "independent" && id == 0;
        const double peak =
            state == "component" ? .6
            : (state.startsWith("phase") || state == "independent")
                ? std::sqrt(1.25)
                : std::sqrt(.8);
        check(data && data->GetNumberOfPoints() == 36 &&
                  v->deform_vector_->currentData() == "disp" &&
                  v->deform_scale_->value() == 1. &&
                  std::isfinite(g->GetScaleFactor()) &&
                  std::abs(g->GetScaleFactor() -
                           (staticZero ? 0. : .48 / peak)) < 1.e-6,
              state + " input " + QString::number(id));
        auto arrows = data->GetPointData()->GetArray("SymbolDirection");
        auto values = data->GetPointData()->GetArray("SymbolValue");
        check(arrows && values &&
                  raw->GetPointData()->GetArray("SymbolDirection") == nullptr,
              "private vectors");
        for (int i = 0; i < 36; ++i) {
          double x[3], y[3];
          raw->GetPoint(i, x);
          data->GetPoint(i, y);
          out << state << ',' << id << ',' << v->current_time_step_index()
              << ',' << x[0];
          for (int j = 0; j < 3; ++j)
            out << ',' << y[j] - x[j];
          for (int j = 0; j < 3; ++j)
            out << ',' << arrows->GetComponent(i, j);
          out << ',' << values->GetComponent(i, 0) << '\n';
        }
      }
      out.flush();
      wait(440);
    };
    sample("initial");
    mark("动画 → "
         "谐波。首帧暂停，逐帧前进。相位相同，左图同步变形，右图只改变矢量");
    action("animateHarmonic");
    for (int i = 0; i <= 6; ++i) {
      button(i ? "movieNext" : "movieFirst");
      sample(QString("phase%1").arg(i * 30));
    }
    mark("暂停在 90°。选定 Flux3 "
         "分量并应用，两图箭头仅沿第三轴，原位移变量不变");
    button("movieFirst");
    for (int i = 0; i < 3; ++i)
      button("movieNext");
    choose("Flux", 2);
    button("fieldOK");
    sample("component");
    mark("关闭动画和场输出联动。左图恢复静态，右图切回合量。取消试选，保留已应"
         "用值");
    action("linkManager");
    radio("linkAnimation");
    radio("linkField");
    button("linkOK");
    choose("Flux", -1);
    button("fieldApply");
    radio("symbolSelected");
    button("fieldCancel");
    sample("independent");
    mark(
        "完成动画并恢复全部联动。两图同时切回变形形状，符号变量改为 Flux 合量");
    button("movieDone");
    action("linkManager");
    button("linkAll");
    button("linkOK");
    action("symbolDeformed");
    choose("Flux", -1);
    button("fieldOK");
    sample("linked", true);
    mark("比例因子动画。首帧、中帧和末帧同步缩放位移与独立的 Flux 箭头");
    action("animateScale");
    button("movieFirst");
    sample("zero", true);
    for (int i = 0; i < 3; ++i)
      button("movieNext");
    sample("half", true);
    button("movieLast");
    sample("one", true);
    button("movieDone");
    mark("切换活动视口，再切回云图。确认两个视口都撤去箭头，恢复主变量与图例");
    action("viewportPrevious");
    check(view(0) == viewer_, "switched");
    sample("switched", true);
    action("contourDeformed");
    for (int i : {0, 1})
      check(!glyph(view(i)) && view(i)->scalar_bar_->GetVisibility() &&
                view(i)->mapper_->GetScalarVisibility(),
            "restore contours");
    mark("回读作业与模型版本，进入交换执行 MCP 只读自测");
    check(readJobs() == initial && model_session_.revision() == rev,
          "immutable MCP job");
    module(8);
    QString reason;
    check(start_mcp_bridge(0, &reason), "bridge " + reason);
    auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
    button("caeExchange");
    checkBridge();
    button("caeClose");
    qInfo("E06P PASS two plot states, independent Flux and disp, component, "
          "linked harmonic and scale, swap, restore and MCP");
    qInfo("cae_ui_e06_symbols PASS");
    return;
  }
  if (scenario == 55) {
    auto action = [&](QString key) {
      auto a = findChild<QAction *>(key);
      check(a && a->isEnabled(), "action " + key);
      a->trigger();
      wait();
    };
    auto radio = [&](QString id) {
      auto b = get(id);
      click(b, {9, b->height() / 2});
    };
    mark("作业管理器 → Response → 结果。读取本地合成梁，两帧均含实部和虚部");
    QString docs = QFileInfo(__FILE__).absolutePath() + "/../docs/p0-e06m/";
    for (QString file : {"harmonic.gmp.yaml", "harmonic.e"})
      check(QFile::copy(docs + file, dir + "/" + file), "copy " + file);
    check(load_project(dir + "/harmonic.gmp.yaml"), "harmonic project");
    auto args = scope();
    args["kind"] = "Jobs";
    auto readJobs = [&] {
      return native_model_rpc("cae_model_read", args)["objects"].toArray();
    };
    auto initial = readJobs();
    auto rev = model_session_.revision();
    check(initial.size() == 1 &&
              initial.at(0)["params"]["job_id"] == "example_harmonic",
          "job id");
    module(10);
    button("caeJobs");
    cell(0, 0);
    button("caeResults");
    auto primary = qobject_cast<QComboBox *>(get("caePrimaryField"));
    auto field = [&](QString key) {
      auto i = primary->findData(key);
      check(i >= 0 && primary->itemText(i).contains('*'),
            "paired field " + key);
      primary->setCurrentIndex(i);
      primary->activated(i);
      wait(620);
    };
    field("P:S");
    check(primary->findData("P:orphan.real") >= 0 &&
              primary->findData("P:S.real") < 0,
          "unpaired scalar");
    mark("固定总帧 1，打开变形，系数设为 1。星号表示复数变量，先看实部");
    select("caeFrame", 1);
    if (!viewer_->deform_enable_->isChecked())
      button("caeDeform");
    qobject_cast<QDoubleSpinBox *>(get("caeScale"))->setValue(1);
    wait(750);
    check(viewer_->deform_vector_->currentData() == "disp",
          "deformation vector");
    get("caeDialog")->close();
    wait();
    QFile f(dir + "/harmonic.csv");
    check(f.open(QIODevice::WriteOnly), "trace");
    QTextStream out(&f);
    out.setRealNumberPrecision(17);
    out << "state,angle,frame,x,S,dy,dz,T,P_min,P_max\n";
    auto capture = [&](QString state, double angle, bool movie) {
      auto display =
          vtkDataSetMapper::SafeDownCast(viewer_->actor_->GetMapper());
      check(display && (display != viewer_->mapper_.GetPointer()) == movie &&
                viewer_->current_time_step_index() == 1,
            "mapper and solver frame " + state);
      auto data = display->GetInput();
      auto raw = viewer_->geom_->GetOutput();
      auto s = data->GetPointData()->GetArray("S");
      auto t = data->GetPointData()->GetArray("T");
      auto p = data->GetCellData()->GetArray("P");
      auto disp = data->GetPointData()->GetArray("disp");
      check(s && t && p && disp && data->GetNumberOfPoints() == 36,
            "fields " + state);
      auto range = p->GetRange();
      for (int i = 0; i < data->GetNumberOfPoints(); ++i) {
        double x[3], y[3];
        raw->GetPoint(i, x);
        data->GetPoint(i, y);
        for (int j = 0; j < 3; ++j)
          check(std::abs(y[j] - x[j] - disp->GetComponent(i, j)) < 1e-6,
                "deformation " + state);
        out << state << ',' << angle << ','
            << viewer_->current_time_step_index() << ',' << x[0] << ','
            << s->GetComponent(i, 0) << ',' << y[1] - x[1] << ',' << y[2] - x[2]
            << ',' << t->GetComponent(i, 0) << ',' << range[0] << ','
            << range[1] << '\n';
      }
      check(t->GetRange()[0] == 293 && t->GetRange()[1] == 293,
            "real temperature");
      if (movie) {
        check(qobject_cast<QLabel *>(get("movieCounter"))
                  ->text()
                  .contains(QString::number(angle) + "°"),
              "phase angle");
        check(raw->GetPointData()->GetArray("S")->GetRange()[1] == 5.,
              "static magnitude");
      }
      wait(670);
    };
    capture("real", 0, false);
    mark("结果 → 选项 → 复数形式。选幅值，梁端标量从 3 变为 5");
    action("resultOptionsAction");
    radio("numericForm0");
    button("resultOptionsOK");
    capture("magnitude", 0, false);
    mark("动画 → 谐波。半周期从 0° 到 180°，求解帧不变。暂停并回到首帧");
    action("animateHarmonic");
    wait(770);
    button("movieFirst");
    capture("half", 0, true);
    mark("逐帧前进。90° 取负虚部，位移转向，梁端标量变为 −4");
    for (int i = 1; i <= 6; ++i) {
      button("movieNext");
      capture("half", i * 30, true);
      if (i == 3) {
        button("caeProbe");
        auto r = viewer_->renderer_;
        r->SetWorldPoint(6.5, .5, .5 - .8 * 6.5 / 8, 1);
        r->WorldToDisplay();
        auto pt = r->GetDisplayPoint();
        viewer_->handle_pick(qRound(pt[0]), qRound(pt[1]));
        auto id = viewer_->result_probe_id_;
        auto label = viewer_->probe_info_->text();
        check(statusBar()->currentMessage().contains("S="), "probe readout");
        check(id >= 0 && id < viewer_->geom_->GetOutput()->GetNumberOfPoints(),
              "picked node id");
        auto readout = qobject_cast<QLabel *>(get("movieTitle"))->text();
        check(readout.contains(statusBar()->currentMessage()),
              "paused probe in animation prompt");
        mark(QString("保持 90°。%1。拾取点的原始横坐标为 %2")
                 .arg(statusBar()->currentMessage())
                 .arg(viewer_->geom_->GetOutput()->GetPoint(id)[0]));
        wait(1900);
        check(
            label.contains(
                "S=" + QString::number(
                           -.5 * viewer_->geom_->GetOutput()->GetPoint(id)[0])),
            "90 deg probe " + label);
        qInfo() << "E06M PASS probe" << label;
        button("caeProbe");
        mark("继续到 180°，实部反号。动画结束后应恢复静态幅值");
      }
    }
    button("movieDone");
    capture("restored", 0, false);
    mark("将主变量改为单元场 P。动画选项 → 比例因子 / 谐波，选全周期和 5 帧");
    field("C:P");
    action("animateOptions");
    auto tabs = qobject_cast<QTabWidget *>(get("movieTabs"));
    click(tabs->tabBar(), tabs->tabBar()->tabRect(2).center());
    radio("scaleFull");
    qobject_cast<QSpinBox *>(get("scaleFrames"))->setValue(5);
    wait(840);
    button("movieOK");
    mark("播放单元场，逐帧核对 −180°、−90°、0°、90° 和 180°。两端重合");
    action("animateHarmonic");
    wait(710);
    for (int i = 0; i < 5; ++i) {
      button(i ? "movieNext" : "movieFirst");
      capture("full", i * 90 - 180, true);
    }
    mark("完成动画，单元场恢复幅值 13。回读作业与版本，打开交换做 MCP 自测");
    button("movieDone");
    capture("done", 0, false);
    check(readJobs() == initial && model_session_.revision() == rev,
          "immutable MCP job");
    module(8);
    QString reason;
    check(start_mcp_bridge(0, &reason), "bridge " + reason);
    auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
    button("caeExchange");
    checkBridge();
    button("caeClose");
    qInfo("E06M PASS harmonic field, warp, probe, half/full cycles, restore "
          "and MCP");
    qInfo("cae_ui_e06_harmonic PASS");
    return;
  }
  if (scenario == 54) {
    auto action = [&](QString id) {
      auto a = findChild<QAction *>(id);
      check(a && a->isEnabled(), "action " + id);
      a->trigger();
      wait();
    };
    auto radio = [&](QString id) {
      auto b = get(id);
      click(b, {9, b->height() / 2});
    };
    mark(
        "打开合成频率扫描工程。作业管理器 → Response → 结果，直接读取历史输出");
    QString docs = QFileInfo(__FILE__).absolutePath() + "/../docs/p0-e06l/";
    for (QString name : {"sweep.gmp.yaml", "sweep.csv"})
      check(QFile::copy(docs + name, dir + "/" + name), "copy " + name);
    check(load_project(dir + "/sweep.gmp.yaml"), "frequency sweep");
    auto args = scope();
    args["kind"] = "Jobs";
    auto readJobs = [&] {
      return native_model_rpc("cae_model_read", args)["objects"].toArray();
    };
    auto initial = readJobs();
    auto rev = model_session_.revision();
    check(initial.size() == 1 &&
              initial.at(0)["params"]["job_id"] == "example_frequency_sweep",
          "job id");
    auto &repo = cae_xy_->data();
    module(10);
    button("caeJobs");
    cell(0, 0);
    button("caeResults");
    auto list = qobject_cast<QListWidget *>(get("historyVariables"));
    check(list->count() == 3 && get("historyNumericForm") &&
              cae_xy_->numericForm().mode == history::NumericForm::Real,
          "three variables, default real");
    mark("实部与虚部按名称配对。选择 U1，绘制默认实部。频率单位 Hz，位移单位 "
         "mm");
    input("historyFilter", "U1");
    button("historyPlot");
    auto temp = cae_xy_->plotted().value(0);
    auto save = [&](QString key) {
      button("historySave");
      input("xySaveName", key);
      button("xySaveOK");
      check(repo.contains(key) && !repo.value(key).temporary, "save " + key);
    };
    save("Real");
    button("historyClose");
    check(repo.value(temp).temporary && !repo.value(temp).timed() &&
              repo.value(temp).xLabel == "频率 Hz",
          "frequency axis");
    auto initialPoints = repo.value("Real").points;
    QFile f(dir + "/numeric.csv");
    check(f.open(QIODevice::WriteOnly), "trace");
    QTextStream out(&f);
    out.setRealNumberPrecision(17);
    out << "name,frequency,value\n";
    auto capture = [&](QString key, double expected) {
      auto series = repo.value(temp);
      check(series.points.size() == 9 &&
                std::abs(series.points[1].y() - expected) < 1.e-9 &&
                series.points[1].x() == 20 &&
                repo.value("Real").points == initialPoints,
            "numeric " + key);
      check(series.yLabel.contains(key == "Phase" ? "°" : "mm"), "unit " + key);
      for (auto p : series.points)
        out << key << "," << p.x() << "," << p.y() << "\n";
      wait(1180);
    };
    capture("Real", 3);
    mark("结果 → 选项 → 复数形式。选择幅值并应用，20 Hz 处由 3 和 4 得到 5 mm");
    action("resultOptionsAction");
    auto change = [&](int mode, QString label, double expected) {
      radio("numericForm" + QString::number(mode));
      button("resultOptionsApply");
      capture(label, expected);
    };
    change(0, "Mag", 5);
    mark("选择相位角。20 Hz 为 53.13°，40 Hz 为 126.87°，纵轴改为度");
    change(1, "Phase", 53.13010235415598);
    mark("切到虚部。20 Hz 处为 4 mm，60 Hz 处为 −4 mm");
    change(3, "Imag", 4);
    auto imag = repo.value(temp).points;
    mark("选择指定角度的值，输入 −90° 并应用。与刚才的虚部逐点相同");
    radio("numericForm4");
    auto angle = qobject_cast<QDoubleSpinBox *>(get("complexAngle"));
    check(angle->isEnabled(), "enabled angle");
    angle->setValue(-90);
    wait(560);
    button("resultOptionsApply");
    capture("Minus90", 4);
    check(repo.value(temp).points == imag, "angle minus 90");
    mark("改为 45°。20 Hz 的投影为 −0.7071 mm，注意虚部前的负号");
    angle->setValue(45);
    wait(560);
    button("resultOptionsApply");
    capture("Angle45", -std::sqrt(.5));
    mark("最小值包络取负幅值，30 Hz 的最低点为 −7 mm");
    change(5, "Min", -5);
    check(!angle->isEnabled(), "disabled angle");
    mark("最大值包络取正幅值，30 Hz 的峰值为 7 mm");
    change(6, "Max", 5);
    mark("最大绝对值包络与标量幅值重合。选中实部后取消，保留上次应用的形式");
    change(7, "MaxAbs", 5);
    radio("numericForm2");
    button("resultOptionsCancel");
    check(cae_xy_->numericForm().mode == history::NumericForm::AbsMaximum,
          "cancel");
    mark("工具 → XY 数据 → 创建，继续读取同一作业。将当前包络另存为 Peak");
    action("xyCreateAction");
    button("xyContinue");
    input("historyFilter", "U1");
    save("Peak");
    check(repo.value("Peak").points == repo.value(temp).points, "snapshot");
    button("historyClose");
    mark("恢复实部并确定。临时曲线刷新，已保存的 Peak 仍为包络");
    action("resultOptionsAction");
    radio("numericForm2");
    button("resultOptionsOK");
    check(repo.value(temp).points == initialPoints &&
              repo.value("Peak").points[1].y() == 5,
          "frozen");
    wait(900);
    mark("再次打开历史输出，读取普通标量 Force。实数列保持 20 N");
    action("resultHistoryAction");
    input("historyFilter", "Force");
    save("Force");
    button("historyClose");
    check(repo.value("Force").points[1].y() == 20 &&
              repo.value("Force").yLabel == "Force N",
          "real scalar");
    mark("在 XY 数据管理器叠加 Real 和 Peak，比较同一频率处的实部与包络");
    action("xyManagerAction");
    auto saved = qobject_cast<QListWidget *>(get("xyList"));
    check(saved->count() == 3, "saved only");
    auto pick = [&](QString key, bool also) {
      auto row = saved->findItems(key, Qt::MatchExactly).value(0);
      check(row != nullptr, key);
      if (also)
        row->setSelected(true);
      else
        click(saved->viewport(), saved->visualItemRect(row).center());
      wait(400);
    };
    pick("Real", false);
    pick("Peak", true);
    button("xyPlot");
    button("xyClose");
    wait(1900);
    auto chart = get("xyChart");
    qInfo() << "E06L chart" << chart->property("plotArea")
            << chart->mapTo(this, QPoint()) << chart->property("curveColors");
    check(!repo.contains(temp) && cae_xy_->plotted().size() == 2,
          "temporary lifetime");
    mark("回读原始作业，确认模型版本未变。进入交换做 MCP 只读自测");
    check(readJobs() == initial && model_session_.revision() == rev,
          "MCP job immutable");
    module(8);
    QString reason;
    check(start_mcp_bridge(0, &reason), "bridge " + reason);
    auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
    button("caeExchange");
    checkBridge();
    button("caeClose");
    qInfo("E06L PASS frequency history, eight forms, nine traces, "
          "apply/cancel, session, real-only, frozen curves, MCP");
    qInfo("cae_ui_e06_numeric PASS");
    return;
  }
  if (scenario == 46 || scenario == 47 || scenario == 48 || scenario == 49 ||
      scenario == 50 || scenario == 51 || scenario == 52 || scenario == 53 ||
      scenario == 82 || scenario == 83) {
    mark(scenario >= 48 ? "打开归档，在作业管理器查看 Thermal / Run 的场结果"
                        : "打开两模型的归档副本，从作业管理器查看 Thermal / "
                          "Run。只读使用节点 "
                          "138 已完成的三个作业");
    QString docs = QFileInfo(__FILE__).absolutePath() + "/../docs/";
    QStringList batches{"p0-e05b", "p0-e07d"};
    if (scenario == 83)
      batches << "p0-e07ab";
    else
      batches << "p0-e05c" << "p0-e06d";
    for (QString batch : batches) {
      auto path = dir + "/" + batch + "/";
      check(QDir().mkpath(path), "fixture folder");
      for (QString name :
           batch == "p0-e06d" ? QStringList{"linked.gmp.yaml"}
           : batch == "p0-e07ab"
               ? QStringList{"clocks.gmp.yaml", "field.e", "history.csv"}
               : QStringList{"field.e", "history.csv"})
        check(QFile::copy(docs + batch + "/" + name, path + name),
              "archive copy");
    }
    check(load_project(dir + (scenario == 83 ? "/p0-e07ab/clocks.gmp.yaml"
                                             : "/p0-e06d/linked.gmp.yaml")),
          "linked archive");
    module(10);
    button("caeJobs");
    cell(0, 0);
    button("caeResults");
    auto verifyJobs = [&] {
      auto args = scope();
      args["kind"] = "Jobs";
      auto jobs = native_model_rpc("cae_model_read", args)["objects"].toArray();
      QMap<QString, QString> expected;
      if (active_model_name_ == "Thermal")
        expected.insert("Run", "job_20261227_091143_ng3w2k");
      else {
        expected.insert("Run", "job_20261227_091642_wn6urh");
        expected.insert("Push", "job_20261227_102200_nplhgo");
      }
      check(jobs.size() == expected.size(), "MCP job count");
      for (const QJsonValue job : jobs) {
        auto id = expected.take(job["name"].toString());
        check(!id.isEmpty() && job["params"]["job_id"] == id, "MCP job ID");
      }
    };
    verifyJobs();
    auto field = [&](QString text) {
      auto combo = qobject_cast<QComboBox *>(get("caePrimaryField"));
      int i = combo->findData("P:" + text);
      if (i < 0)
        i = combo->findText(text, Qt::MatchContains);
      check(i >= 0, "field " + text);
      combo->setCurrentIndex(i);
      combo->activated(i);
      wait(690);
    };
    field("disp");
    auto add = [&](QString name) {
      auto menu = qobject_cast<QComboBox *>(get("caePeerResult"));
      auto i = menu->findText("Mechanical / " + name);
      check(i > 0,
            "missing " + name + " count " + QString::number(menu->count()));
      menu->showPopup();
      wait(740);
      auto v = menu->view();
      click(v->viewport(), v->visualRect(menu->model()->index(i, 0)).center());
      wait(530);
    };
    if (scenario == 49) {
      mark("选择总帧 2，勾选变形，放大 500 倍。保持位移为主变量");
      select("caeFrame", 2);
      button("caeDeform");
      qobject_cast<QDoubleSpinBox *>(get("caeScale"))->setValue(500);
      wait(830);
      auto heading = qobject_cast<QLabel *>(get("caeViewportTitle"));
      check(heading && heading->property("frame") == 2 &&
                heading->text().contains("F2") &&
                heading->property("field").toString().startsWith("disp"),
            "single viewport title");
      mark("打开位移矢量。比例因子动画从首帧到末帧，箭头随变形同步缩放");
      button("caeArrows");
      auto scaleAction = findChild<QAction *>("animateScale");
      check(scaleAction && scaleAction->isEnabled(), "scale action");
      scaleAction->trigger();
      wait(520);
      for (int index : {0, 6}) {
        button(index ? "movieLast" : "movieFirst");
        auto actors = viewer_->renderer_->GetActors();
        actors->InitTraversal();
        bool found = false;
        while (auto actor = actors->GetNextActor()) {
          auto glyph = vtkGlyph3DMapper::SafeDownCast(actor->GetMapper());
          if (!actor->GetVisibility() || !glyph)
            continue;
          auto data = vtkDataSet::SafeDownCast(glyph->GetInputDataObject(0, 0));
          auto vector = data ? data->GetPointData()->GetArray(
                                   viewer_->deform_vector_->currentData()
                                       .toString()
                                       .toUtf8()
                                       .constData())
                             : nullptr;
          if (vector &&
              std::abs(vector->GetRange(0)[1] - (index ? .0004 : 0.)) <
                  1.e-10 &&
              viewer_->deform_scale_->value() == 500.) {
            double bounds[6];
            auto base = viewer_->geom_->GetOutput();
            base->GetBounds(bounds);
            auto span = std::max({bounds[1] - bounds[0], bounds[3] - bounds[2],
                                  bounds[5] - bounds[4]});
            auto amplitude = base->GetPointData()
                                 ->GetArray(vector->GetName())
                                 ->GetRange(-1)[1];
            check(std::abs(glyph->GetScaleFactor() * amplitude - .06 * span) <
                      1.e-7,
                  "independent default symbol size");
            found = true;
          }
        }
        check(found, "animated vector symbols " + QString::number(index));
        wait(390);
      }
      button("movieDone");
      button("caeArrows");
      qInfo("E06G PASS displacement glyph endpoints 0 and 0.0004 at 500x");
    }
    if (scenario < 48 || scenario == 82 || scenario == 83) {
      mark(scenario == 83
               ? "垂直平铺。加入 Mechanical 的 Run 和 Push，检查作业名与帧数"
               : "垂直平铺中依次选择 Mechanical / Run 和 Mechanical / "
                 "Push。区分两个同名 Run 和不同的帧数");
      add("Run");
      add("Push");
    }
    get("caeDialog")->close();
    wait();
    auto pane = [&](int id) {
      for (auto p : get("viewportDesktop")->findChildren<QWidget *>())
        if (p->property("viewportNumber").toInt() == id + 1 && p->isVisible())
          return p;
      check(false, "missing pane " + QString::number(id + 1));
      return static_cast<QWidget *>(nullptr);
    };
    auto view = [&](int id) {
      auto p = pane(id);
      return p->objectName() == "caeActivePane"
                 ? viewer_
                 : p->findChild<VtkViewer *>("caePeerViewer");
    };
    auto header = [&](int id) {
      return pane(id)->findChild<QLabel *>(
          view(id) == viewer_ ? "caeViewportTitle" : "caePeerTitle");
    };
    auto command = [&](QString name) {
      auto action = findChild<QAction *>(name);
      check(action && action->isEnabled(), "action " + name);
      for (auto tool : findChildren<QToolButton *>())
        if (tool->isVisible() && tool->defaultAction() == action) {
          click(tool, tool->rect().center());
          return;
        }
      action->trigger();
      wait();
    };
    auto toggle = [&](QString name) {
      auto widget = get(name);
      click(widget, {9, widget->height() / 2});
    };
    auto pickXY = [&](QString name, QString label, bool additional = false) {
      auto list = qobject_cast<QListWidget *>(get(name));
      auto rows = list->findItems(label, Qt::MatchExactly);
      check(rows.size() == 1, "missing " + label);
      auto item = rows.first();
      list->scrollToItem(item);
      wait(340);
      if (additional) {
        item->setSelected(true);
        wait();
      } else
        click(list->viewport(), list->visualItemRect(item).center());
    };

    if (scenario == 52 || scenario == 53) {
      auto rev = model_session_.revision();
      const auto &repo = cae_xy_->data();
      auto save = [&](QString key) {
        input("xySaveName", key);
        button("xySaveOK");
        check(repo.contains(key), "save " + key);
      };
      mark("新建视口，打开历史输出。筛选右端位移 ux_right，把原始七点另存为 U");
      command("viewportCreate");
      command("resultHistoryAction");
      input("historyFilter", "ux_right");
      button("historySave");
      save("U");
      auto original = repo.value("U").points;
      check(original.size() == 7 && original[2] == QPointF(2, .0004),
            "history peak");
      if (scenario == 52) {
        mark("再次另存，选择 linearize 的常数分量，保存为 Mean");
        button("historySave");
        auto ops = qobject_cast<QComboBox *>(get("xySaveOperation"));
        select("xySaveOperation", ops->findText("linearize(X, CONSTANT)"));
        save("Mean");
      }
      button("historyClose");
      mark(
          scenario == 53
              ? "工具 → XY 数据 → 创建 → 对 XY "
                "数据进行运算。使用原始时间轴构造测试信号"
              : "工具 → XY 数据 → 创建，选择对 XY 数据进行运算。点 fit，再把 U "
                "添加到表达式");
      command("xyCreateAction");
      toggle("xyOperateSource");
      button("xyContinue");
      auto expr = qobject_cast<QPlainTextEdit *>(get("xyExpression"));
      auto insert = [&](QString label, QString key = "U") {
        button("xyClearExpression");
        pickXY("xyOperators", label);
        pickXY("xyOperands", key);
        button("xyAddToExpression");
        wait(500);
      };
      auto store = [&](QString key, QString formula = QString()) {
        if (!formula.isEmpty())
          expr->setPlainText(formula);
        wait(900);
        button("xySaveExpression");
        save(key);
      };
      QMap<QString, int> counts;
      if (scenario == 53) {
        mark("把恒定的 1 积分得到时间，再均匀插值为每秒 32 点，保存为 T");
        store("T", R"(interpolate(integrate("U"*0+1), 1/32, LINEAR))");
        mark("生成 0.5 Hz 正弦基准 Clean。此处是合成信号，没有改变求解结果");
        store("Clean", R"(sin(3.141592653589793*"T"))");
        mark("叠加幅值 0.4 的 7.5 Hz 干扰。保存为 Mix，原曲线仍可单独调用");
        store("Mix", R"("Clean"+0.4*sin(15*3.141592653589793*"T"))");
        mark("选择 butterworthFilter，添加 Mix。先填 16 "
             "Hz，检查截止频率上限提示");
        insert("butterworthFilter(X,F)", "Mix");
        check(expr->toPlainText() == R"(butterworthFilter("Mix", ))",
              "filter insertion");
        expr->moveCursor(QTextCursor::End);
        expr->moveCursor(QTextCursor::Left);
        expr->insertPlainText("16");
        button("xyPlotExpression");
        check(qobject_cast<QLabel *>(get("xyExpressionMessage"))
                      ->text()
                      .contains("采样率") &&
                  !repo.contains("Temp-1"),
              "Nyquist error");
        wait(1300);
        mark("改为 2 Hz、四阶，采用反向镜像延拓。绘制表达式预览，再另存为 BW");
        expr->setPlainText(
            R"(butterworthFilter("Mix", 2, 4, REVERSE_MIRROR, REVERSE_MIRROR))");
        button("xyPlotExpression");
        check(repo.value("Temp-1").points.size() == 193, "preview");
        store("BW");
        mark("取消反向滤波，保存单程曲线 Lag，稍后对比相位滞后");
        store("Lag", R"(butterworthFilter("Mix", 2, 4, backwardPass=False))");
        mark("切比雪夫 I 型，输入截止频率 2 Hz 和通带纹波参数 0.2");
        insert("chebyshev1Filter(X,F,F)", "Mix");
        check(expr->toPlainText() == R"(chebyshev1Filter("Mix", , ))",
              "ripple insertion");
        store("TypeI", R"(chebyshev1Filter("Mix", 2, 0.2, filterOrder=4))");
        mark("切比雪夫 II 型，阻带纹波参数须小于 1，设置为 0.03");
        store("TypeII", R"(chebyshev2Filter("Mix", 2, 0.03, filterOrder=4))");
        mark("正弦巴特沃斯默认六阶。使用镜像延拓来处理两端");
        store(
            "Sine",
            R"(sineButterworthFilter("Mix", 2, startCondition=MIRROR, endCondition=MIRROR))");
        mark("SAE 60 类输入时间比例因子 0.02，得到同一截止频率 2 Hz");
        store("CFC", R"(sae60Filter("Mix", 0.02))");
        mark("点 decimateFilter，抽取倍数填 4。先低通再抽点，保留 49 个样本");
        insert("decimateFilter(X,I)", "Mix");
        expr->moveCursor(QTextCursor::End);
        expr->moveCursor(QTextCursor::Left);
        expr->insertPlainText("4");
        store("Thin");
        counts = {{"U", 7},      {"T", 193},   {"Clean", 193}, {"Mix", 193},
                  {"BW", 193},   {"Lag", 193}, {"TypeI", 193}, {"TypeII", 193},
                  {"Sine", 193}, {"CFC", 193}, {"Thin", 49}};
        check(std::abs(repo.value("Thin").points.at(20).y() - 1) < .01 &&
                  repo.value("Thin").points[20].x() == 2.5,
              "anti-alias");
      } else {
        insert("fit(X)");
        check(expr->toPlainText() == R"(fit("U"))", "fit cursor");
        store("Fit");
        mark("选择 linearize 的线性分量，插入 "
             "U。保留两个端点，与最小二乘拟合比较");
        insert("linearize(X, LINEAR)");
        check(expr->toPlainText() == R"(linearize("U", LINEAR))",
              "component cursor");
        store("Linear");
        mark("用样条拟合生成 25 个点。每隔 0.25 秒取一个值，原七点不变");
        store("Spline",
              R"(fit("U", typeOfFit=SPLINE_INTERPOLATION, numFitPoints=25))");
        mark("用线性插值改为每半秒采样一次，另存为 Grid");
        store("Grid",
              R"(interpolate("U", xIncrement=0.5, interpolation=LINEAR))");
        mark("截取 1.5 至 4.5 秒的数据。两端用线性插值补点，另存为 Clip");
        store("Clip", R"(truncate("U", 4.5, startX=1.5))");
        mark("尝试对 Clip 线性化。两端间隔只有半秒，提示先重采样");
        expr->setPlainText(R"(linearize("Clip", LINEAR))");
        button("xyPlotExpression");
        check(qobject_cast<QLabel *>(get("xyExpressionMessage"))
                      ->text()
                      .contains("等间距") &&
                  !repo.contains("Temp-1"),
              "uneven X");
        wait(1300);
        mark("在表达式内嵌套 interpolate。按最小间隔补齐后再做线性化");
        store("Fixed", R"(linearize(interpolate("Clip"), LINEAR))");
        mark("对原始位移做移动平均。每侧选一个点，保存为 Avg");
        store("Avg", R"(smooth("U", 1))");
        mark("用默认系数 0.75 做指数平滑，另存为 EMA。取消退出编辑");
        store("EMA", R"(smooth2("U"))");
        counts = {{"U", 7},       {"Mean", 2},  {"Fit", 2},  {"Linear", 2},
                  {"Spline", 25}, {"Grid", 13}, {"Clip", 5}, {"Fixed", 2},
                  {"Avg", 7},     {"EMA", 7}};
      }
      button("xyExpressionCancel");
      QFile trace(dir + (scenario == 53 ? "/filter.csv" : "/process.csv"));
      check(trace.open(QIODevice::WriteOnly), "trace");
      QTextStream out(&trace);
      out.setRealNumberPrecision(17);
      out << "name,time,value\n";
      for (auto key : counts.keys()) {
        auto series = repo.value(key);
        check(series.timeAxis && series.points.size() == counts.value(key),
              "points " + key);
        for (auto point : series.points)
          out << key << "," << point.x() << "," << point.y() << "\n";
      }
      auto plot = [&](QStringList names) {
        command("xyManagerAction");
        for (int i = 0; i < names.size(); ++i)
          pickXY("xyList", names[i], i != 0);
        button("xyPlot");
        button("xyClose");
        check(cae_xy_->plotted().size() == names.size(), "plot");
        wait(2100);
      };
      if (scenario == 53) {
        mark("叠加 Mix、双程 BW 与单程 Lag，比较峰值时间和曲线起点");
        plot({"Mix", "BW", "Lag"});
        mark("比较两种切比雪夫、正弦巴特沃斯与 SAE。放大观察两端的差异");
        plot({"TypeI", "TypeII", "Sine", "CFC"});
        mark("叠加 Mix 和 Thin。第 2.5 秒，原信号为 0.6，抗混叠后接近 1");
        plot({"Mix", "Thin"});
      } else {
        mark("叠加 "
             "U、Fit、Mean、Linear，比较原始位移、拟合直线、常数和线性分量");
        plot({"U", "Fit", "Mean", "Linear"});
        mark("叠加样条、线性插值和截段。注意峰值附近的弯曲与两个截断边界");
        plot({"Spline", "Grid", "Clip"});
        mark("叠加原始曲线、移动平均与指数平滑，比较第 2 秒的峰值");
        plot({"U", "Avg", "EMA"});
      }
      auto chart = get("xyChart");
      auto area = chart->property("plotArea").toRectF();
      auto offset = chart->mapTo(this, QPoint());
      qInfo() << (scenario == 53 ? "E06K chart" : "E06J chart") << area
              << offset << chart->property("curveColors");
      mark("切回左侧场图，检查归档作业和七帧结果。进入交换执行 MCP 自测");
      command("viewportNext");
      verifyJobs();
      check(handle_mcp_bridge_rpc("get_state", {})["time_step_count"] == 7 &&
                model_session_.revision() == rev &&
                repo.value("U").points == original,
            "archive untouched");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      if (scenario == 53) {
        qInfo("E06K PASS 11 curves, 1793 points, Nyquist recovery, preview, "
              "forward and reverse, anti-alias and MCP");
        qInfo("cae_ui_e06_filter PASS");
        return;
      }
      qInfo("E06J PASS 10 curves, 72 points, nested recovery, three overlays, "
            "original archive and MCP");
      qInfo("cae_ui_e06_process PASS");
      return;
    }
    if (scenario == 51) {
      const auto rev = model_session_.revision();
      const auto &repo = cae_xy_->data();
      auto tab = [&](QString name, int n) {
        auto t = qobject_cast<QTabWidget *>(get(name));
        click(t->tabBar(), t->tabBar()->tabRect(n).center());
      };
      auto history = [&](QString key) {
        command("resultHistoryAction");
        input("historyFilter", key);
        auto list = qobject_cast<QListWidget *>(get("historyVariables"));
        check(list->selectedItems().size() == 1 &&
                  list->selectedItems().first()->text() == key,
              "variable " + key);
      };
      auto save = [&](QString name, bool plot = false) {
        input("xySaveName", name);
        if (plot)
          toggle("xySavePlot");
        button("xySaveOK");
        check(repo.contains(name), "saved " + name);
      };
      mark("新建第二视口。结果 → 历史输出，另存右端位移 ux_right 为 U");
      command("viewportCreate");
      history("ux_right");
      button("historySave");
      save("U");
      button("historyClose");
      mark("选择平均应力 sxx_mean。帧增量设为 2，保留三个分析步，另存为 S");
      history("sxx_mean");
      tab("historyTabs", 1);
      qobject_cast<QSpinBox *>(get("historyStride"))->setValue(2);
      wait();
      button("historySave");
      save("S");
      auto u = repo.value("U"), s = repo.value("S");
      check(u.points.size() == 7 && s.points.size() == 4, "source history");
      mark("历史输出另存时选择 integrate，生成应力随时间的累计积分 Area");
      button("historySave");
      auto functions = qobject_cast<QComboBox *>(get("xySaveOperation"));
      check(functions->findText("integrate") > 0, "save operation list");
      functions->showPopup();
      wait(700);
      auto popup = functions->view();
      auto index =
          functions->model()->index(functions->findText("integrate"), 0);
      popup->scrollTo(index);
      wait();
      click(popup->viewport(), popup->visualRect(index).center());
      save("Area");
      check(repo.value("Area").points.size() == 4 &&
                std::abs(repo.value("Area").points[1].y() - s.points[1].y()) <
                    1.e-7,
            "trapezoid");
      button("historyClose");
      mark("在结果树双击 XYData，选择对 XY 数据进行运算，点继续");
      navigation_tabs_->setCurrentIndex(1);
      wait();
      auto found =
          results_navigation_tree_->findItems("XYData", Qt::MatchExactly);
      check(found.size() == 1, "XYData root");
      auto root = found.first();
      results_navigation_tree_->scrollToItem(root);
      wait();
      auto tree = results_navigation_tree_->viewport();
      auto center = results_navigation_tree_->visualItemRect(root).center();
      click(tree, center);
      QMouseEvent twice(QEvent::MouseButtonDblClick, center,
                        tree->mapToGlobal(center), Qt::LeftButton,
                        Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(tree, &twice);
      QMouseEvent release(QEvent::MouseButtonRelease, center,
                          tree->mapToGlobal(center), Qt::LeftButton,
                          Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent(tree, &release);
      wait();
      toggle("xyOperateSource");
      button("xyContinue");
      auto expression = qobject_cast<QPlainTextEdit *>(get("xyExpression"));
      auto operands = qobject_cast<QListWidget *>(get("xyOperands"));
      mark("点 combine(X,X)，先选 U 再加选 "
           "S。点添加到表达式，检查顺序为位移、应力");
      pickXY("xyOperators", "combine(X,X)");
      pickXY("xyOperands", "U");
      pickXY("xyOperands", "S", true);
      button("xyAddToExpression");
      check(expression->toPlainText() == R"(combine("U","S"))",
            "ordered " + expression->toPlainText());
      mark("绘制表达式得到临时曲线。按时间对齐 7 个点，原应力曲线仍为 4 点");
      button("xyPlotExpression");
      auto temp = cae_xy_->plotted().value(0);
      check(temp == "Temp-1" && repo.value(temp).temporary &&
                operands->count() == 3,
            "only saved objects");
      auto loop = repo.value(temp);
      check(!loop.timeAxis && loop.points.size() == 7 &&
                loop.sampleTimes.size() == 7 && loop.xLabel == u.yLabel &&
                loop.yLabel == s.yLabel,
            "parametric labels");
      for (int i = 0; i < 7; ++i) {
        auto a = s.points[i / 2].y(), b = s.points[(i + 1) / 2].y();
        check(loop.points[i].x() == u.points[i].y() &&
                  loop.sampleTimes[i] == i &&
                  std::abs(loop.points[i].y() - (a + b) / 2) < 1.e-7,
              "time union");
      }
      mark("试用已有名称 U，确认拒绝覆盖。改为 Loop，勾选确定时绘制曲线");
      button("xySaveExpression");
      input("xySaveName", "U");
      button("xySaveOK");
      check(!qobject_cast<QLabel *>(get("xySaveError"))->text().isEmpty() &&
                repo.value("U").points == u.points,
            "overwrite guard");
      save("Loop", true);
      check(!repo.contains(temp) && repo.value("Loop").points == loop.points &&
                operands->count() == 4,
            "save plot");
      mark("清空后试算除以零，保留原图。再输入嵌套运算，将应力缩放一半");
      button("xyClearExpression");
      check(expression->toPlainText().isEmpty(), "cleared");
      expression->setPlainText(R"("U"/0)");
      button("xyPlotExpression");
      check(qobject_cast<QLabel *>(get("xyExpressionMessage"))
                    ->text()
                    .contains("零") &&
                cae_xy_->plotted() == QStringList{"Loop"} && repo.size() == 4,
            "division rejection");
      wait(850);
      expression->setPlainText(R"(combine("U","S" * 0.5))");
      wait(950);
      button("xySaveExpression");
      save("Half");
      check(repo.value("Half").sampleTimes == loop.sampleTimes,
            "nested operation");
      button("xyExpressionCancel");
      auto chart = get("xyChart");
      mark("动画选项 → XY，取消高亮方式。选择粗细 3 的实线和大小 15 的实心圆");
      command("animateOptions");
      tab("movieTabs", 3);
      toggle("trackerHighlight");
      select("trackerLineSize", 2);
      select("trackerSymbolSize", 14);
      button("movieOK");
      mark("动画 → 时间历程。点首帧再前进。第 1 秒位移 0.0002 米，插值应力约 3 "
           "MPa");
      command("animateHistory");
      button("movieFirst");
      button("movieNext");
      QFile trace(dir + "/combine.csv");
      check(trace.open(QIODevice::WriteOnly), "trace");
      QTextStream out(&trace);
      out.setRealNumberPrecision(17);
      out << "t,ux,stress,half,field,x,y,w,h,curves,num_line_pixels\n";
      auto capture = [&](int t, bool pair = false) {
        auto position = chart->property("trackerTime");
        auto frame = view(0)->current_time_step_index();
        check(position.isValid() && position.toDouble() == t && frame == t,
              "tracker " + QString::number(t) + " got " + position.toString());
        auto image = chart->grab().toImage();
        auto a = chart->property("plotArea").toRectF();
        auto p = loop.points[t];
        auto dpr = image.devicePixelRatio();
        auto x = qRound((a.left() + p.x() / .0004 * a.width()) * dpr);
        auto count = [&](double y, int radius) {
          int n = 0;
          auto center =
              qRound((a.bottom() - (y + 3.e6) / 9.e6 * a.height()) * dpr);
          for (int i = -radius; i <= radius; ++i)
            for (int j = -radius; j <= radius; ++j)
              if (image.valid(x + i, center + j) &&
                  image.pixelColor(x + i, center + j).name() == "#ae1670")
                ++n;
          return n;
        };
        int vertical = 0;
        for (int i = 0; i < 60; ++i)
          vertical += count(-2.5e6 + i * 130000, 1);
        check((pair ? vertical < 110 : vertical > 120) &&
                  count(p.y(), 4) > 10 && (!pair || count(p.y() / 2, 4) > 10),
              QString("pixels %1 line %2 symbol %3")
                  .arg(t)
                  .arg(vertical)
                  .arg(count(p.y(), 4)));
        auto offset = chart->mapTo(this, QPoint());
        out << t << "," << p.x() << "," << p.y() << ","
            << repo.value("Half").points[t].y() << "," << frame << ","
            << offset.x() + a.x() << "," << offset.y() + a.y() << ","
            << a.width() << "," << a.height() << "," << (pair ? 2 : 1) << ","
            << vertical << "\n";
        wait(1500);
      };
      capture(1);
      mark("第 2 秒，位移到达峰值 0.0004 米，应力约 6 MPa");
      button("movieNext");
      capture(2);
      mark("第 3 秒曲线开始回折。位移降到 0.0001 米，插值应力约 1.5 MPa");
      button("movieNext");
      capture(3);
      mark("第 4 秒位移仍为 0.0001 米，标记沿同一横坐标下降到约 −3 MPa");
      button("movieNext");
      capture(4);
      mark("第 5 秒又回到 0.0002 米。插值应力约 −1.5 MPa，区别于第 1 秒");
      button("movieNext");
      capture(5);
      mark("到末帧，位移与上一帧相同。应力回到接近零");
      button("movieLast");
      capture(6);
      mark("完成动画。XY 数据管理器中多选 Loop 和 Half 后绘制");
      button("movieDone");
      command("xyManagerAction");
      pickXY("xyList", "Loop");
      pickXY("xyList", "Half", true);
      button("xyPlot");
      button("xyClose");
      check(cae_xy_->plotted().size() == 2, "multi plot");
      mark("两条组合曲线同时播放。第 1 秒显示两个符号，隐藏非时间横轴上的竖线");
      command("animateHistory");
      button("movieFirst");
      button("movieNext");
      capture(1, true);
      mark("帧选择器跳到第 5 秒。两个标记同步移到下方，左图定位到 F5");
      button("movieSelector");
      input("moviePosition", "5");
      qobject_cast<QLineEdit *>(get("moviePosition"))->editingFinished();
      button("movieSelectorClose");
      capture(5, true);
      button("movieDone");
      check(!chart->property("trackerTime").isValid() &&
                repo.value("U").points == u.points &&
                repo.value("S").points == s.points,
            "sources and tracker");
      mark("历史输出中先选位移，再加选应力。直接用 combine 另存全采样曲线 Raw");
      history("ux_right");
      input("historyFilter", "");
      auto vars = qobject_cast<QListWidget *>(get("historyVariables"));
      vars->findItems("sxx_mean", Qt::MatchExactly).first()->setSelected(true);
      wait();
      button("historySave");
      auto operations = qobject_cast<QComboBox *>(get("xySaveOperation"));
      check(!get("xySaveName")->isEnabled() &&
                operations->findText("combine") > 0,
            "multi save choices");
      select("xySaveOperation", operations->findText("combine"));
      save("Raw", true);
      button("historyClose");
      const auto raw = repo.value("Raw");
      check(raw.sampleTimes == loop.sampleTimes &&
                raw.points[1].x() == u.points[1].y() &&
                std::abs(raw.points[1].y()) < .001 &&
                std::abs(raw.points[5].y()) < .001,
            "original stress values");
      mark("第 1 秒全采样应力接近零。与隔帧插值结果对照，读数时注意采样间隔");
      wait(1700);
      mark("激活左图核对 F5 和作业编号，进入交换运行 MCP 只读自测");
      command("viewportNext");
      verifyJobs();
      auto state = handle_mcp_bridge_rpc("get_state", {});
      check(state["current_time_step"] == 5 && state["time_step_count"] == 7 &&
                model_session_.revision() == rev,
            "MCP original job and frame");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("E06I PASS history integral, ordered combine, nested arithmetic, "
            "duplicate/division rejection, 8 cyclic tracker captures, MCP F5");
      qInfo("cae_ui_e06_combine PASS");
      return;
    }
    if (scenario == 50) {
      const auto revision = model_session_.revision();
      auto tab = [&](QString key, int n) {
        auto tabs = qobject_cast<QTabWidget *>(get(key));
        click(tabs->tabBar(), tabs->tabBar()->tabRect(n).center());
      };
      auto history = [&] {
        input("historyFilter", "ux*");
        auto vars = qobject_cast<QListWidget *>(get("historyVariables"));
        check(vars->selectedItems().size() == 1 &&
                  vars->selectedItems()[0]->text() == "ux_right",
              "history variable");
      };
      mark("创建第二视口。工具 → XY 数据 → 创建，选择结果数据库历史输出");
      command("viewportCreate");
      command("xyCreateAction");
      button("xyContinue");
      mark("过滤 ux*，选中右端位移。另存为 All，保留 7 个原始样本");
      history();
      auto saveCurve = [&](QString name) {
        button("historySave");
        check(get("xySaveName")->isVisible(), "save as");
        input("xySaveName", name);
        wait(380);
        button("xySaveOK");
      };
      saveCurve("All");
      button("historyClose");
      check(cae_xy_->data().value("All").points.size() == 7, "saved samples");
      mark("结果 → 历史输出。帧增量改为 2，绘制临时曲线，再另存为 Even");
      command("resultHistoryAction");
      history();
      tab("historyTabs", 1);
      auto list = qobject_cast<QListWidget *>(get("historySteps"));
      check(list->count() == 3, "step inventory");
      qobject_cast<QSpinBox *>(get("historyStride"))->setValue(2);
      wait();
      button("historyPlot");
      check(cae_xy_->plotted().value(0) == "Temp-1", "temporary plot");
      saveCurve("Even");
      button("historyClose");
      auto sparse = cae_xy_->plotted().value(0);
      check(cae_xy_->data().value(sparse).points ==
                QList<QPointF>{{0, 0}, {2, .0004}, {4, .0001}, {6, .0002}},
            "stride with shared endpoints");
      mark("XY 数据管理器多选两条曲线并绘制。左侧保留位移场，右侧显示两种采样");
      command("xyManagerAction");
      auto objects = qobject_cast<QListWidget *>(get("xyList"));
      check(objects->count() == 2, "only saved curves");
      objects->selectAll();
      wait();
      button("xyPlot");
      button("xyClose");
      check(!cae_xy_->data().contains(sparse), "temporary cleanup");
      auto chart = get("xyChart");
      auto frame = view(0);
      check(cae_xy_->plotted().size() == 2 && frame != viewer_ &&
                !findChild<QAction *>("animateScale")->isEnabled(),
            "chart vs field");
      int hidden = viewer_->current_time_step_index();
      mark("在曲线视口启动时间历程。点首帧、下一帧，检查场与 XY 同步前进");
      command("animateHistory");
      button("movieFirst");
      button("movieNext");
      auto verify = [&](double t, int expected) {
        auto value = chart->property("trackerTime");
        check(value.isValid() && value.toDouble() == t &&
                  frame->current_time_step_index() == expected &&
                  viewer_->current_time_step_index() == hidden,
              "XY time " + QString::number(t) + " got " + value.toString() +
                  " field " +
                  QString::number(frame->current_time_step_index()));
      };
      verify(1, 1);
      mark("动画选项 → 时间历程，按时间同步。时间增量设为 0.25 秒");
      button("movieOptions");
      tab("movieTabs", 1);
      toggle("movieTimeBased");
      toggle("movieIncrementAuto");
      input("movieIncrement", "0.25");
      button("movieOK");
      verify(0, 0);
      auto seek = [&](double time) {
        button("movieSelector");
        input("moviePosition", QString::number(time));
        qobject_cast<QLineEdit *>(get("moviePosition"))->editingFinished();
        wait();
        button("movieSelectorClose");
      };
      mark("定位到 2.75 秒。竖线跟随时间，两个符号分别落在第 3 秒和第 2 "
           "秒的样本");
      seek(2.75);
      verify(2.75, 3);
      wait(1250);
      mark("动画选项 → XY。取消高亮，设置虚线、粗细 3、实心菱形和大小 15");
      button("movieOptions");
      tab("movieTabs", 3);
      check(!get("trackerLineStyle")->isEnabled(), "highlight default");
      toggle("trackerHighlight");
      select("trackerLineStyle", 1);
      select("trackerLineSize", 2);
      select("trackerSymbolStyle", 9);
      select("trackerSymbolSize", 14);
      button("movieApply");
      button("movieCancel");
      verify(2.75, 3);
      QFile trace(dir + "/tracker.csv");
      check(trace.open(QIODevice::WriteOnly), "trace");
      QTextStream out(&trace);
      out << "time,field,line,symbols,x,y,width,height\n";
      auto pixels = [&](bool line, bool symbols) {
        auto image = chart->grab().toImage();
        auto a = chart->property("plotArea").toRectF();
        auto ink = [&](double t, double u, int radius) {
          auto x =
              qRound((a.left() + t * a.width() / 6) * image.devicePixelRatio());
          auto y =
              qRound((a.bottom() - u * a.height()) * image.devicePixelRatio());
          int n = 0;
          for (int dx = -radius; dx <= radius; ++dx)
            for (int dy = -radius; dy <= radius; ++dy)
              if (image.valid(x + dx, y + dy) &&
                  image.pixelColor(x + dx, y + dy).name() == "#ae1670")
                ++n;
          return n;
        };
        int total = 0;
        for (int i = 1; i < 90; ++i)
          total += ink(chart->property("trackerTime").toDouble(), i * .01, 1);
        auto t = chart->property("trackerTime").toDouble();
        auto pt = chart->mapTo(this, QPoint(0, 0));
        out << t << "," << frame->current_time_step_index() << "," << int(line)
            << "," << int(symbols) << "," << a.x() + pt.x() << ","
            << a.y() + pt.y() << "," << a.width() << "," << a.height() << "\n";
        int one = ink(3, .25, 4), two = t <= 3 ? ink(2, 1, 4) : ink(4, .25, 4);
        if (t > 3)
          check(ink(2, 1, 4) == 0, "stale marker");
        if (t == 3)
          check(ink(4, .25, 4) == 0, "earlier tie");
        check((total > 10) == line && (one > 5) == symbols &&
                  (two > 5) == symbols && ink(2.5, .5, 2) == 0,
              QString("tracker pixels %1 %2 %3").arg(total).arg(one).arg(two));
        wait(1400);
      };
      pixels(true, true);
      mark("单独关闭竖线，只高亮两个真实采样点");
      auto change = [&](bool line, bool symbol) {
        button("movieOptions");
        tab("movieTabs", 3);
        if (line)
          toggle("trackerLine");
        if (symbol)
          toggle("trackerSymbol");
        button("movieOK");
      };
      change(true, false);
      pixels(false, true);
      mark("只显示时间线。检查两个采样点的高亮符号都已隐藏");
      change(true, true);
      pixels(true, false);
      mark("恢复符号并核对 3 秒的等距选择。隔帧曲线取较早的第 2 秒");
      change(false, true);
      button("movieNext");
      verify(3, 3);
      pixels(true, true);
      mark("前进至 3.25 秒。场图仍是 F3，Even 的标记移至第 4 秒");
      button("movieNext");
      verify(3.25, 3);
      pixels(true, true);
      mark("联动视口管理器排除视口 1。右图跳到末帧，左图保持第 3 帧");
      command("linkManager");
      if (!qobject_cast<QCheckBox *>(get("linkEnabled"))->isChecked())
        toggle("linkEnabled");
      toggle("linkFirst");
      button("linkOK");
      button("movieLast");
      verify(6, 3);
      mark("重新联动。按完成清除时间标记。激活左侧位移场，反向驱动右侧曲线");
      command("linkManager");
      toggle("linkFirst");
      button("linkOK");
      verify(6, 6);
      button("movieDone");
      check(!chart->property("trackerTime").isValid(), "done clears tracker");
      command("viewportNext");
      chart = get("xyPeerChart");
      frame = viewer_;
      command("animateHistory");
      button("movieFirst");
      seek(2.75);
      check(chart->property("trackerTime").toDouble() == 2.75 &&
                viewer_->current_time_step_index() == 3,
            "peer XY");
      pixels(true, true);
      auto rpc = handle_mcp_bridge_rpc("get_state", {});
      check(rpc["current_time_step"] == 3 && rpc["time_step_count"] == 7,
            "MCP field frame");
      mark(
          "完成后清除标记。历史输出多选变量，步 / 帧中只勾选 Hold，改用步时间");
      button("movieDone");
      check(!chart->property("trackerTime").isValid() &&
                model_session_.revision() == revision,
            "MCP revision and cleanup");
      command("resultHistoryAction");
      auto vars = qobject_cast<QListWidget *>(get("historyVariables"));
      vars->clearSelection();
      for (auto name : {"ux_right", "sxx_mean"})
        vars->findItems(name, Qt::MatchExactly).first()->setSelected(true);
      wait();
      tab("historyTabs", 1);
      auto steps = qobject_cast<QListWidget *>(get("historySteps"));
      for (int i = 0; i < 3; ++i)
        steps->item(i)->setCheckState(Qt::Unchecked);
      button("historyPlot");
      check(!qobject_cast<QLabel *>(get("historyMessage"))->text().isEmpty() &&
                !cae_xy_->plotting(),
            "reject empty steps");
      steps->item(1)->setCheckState(Qt::Checked);
      select("historyBasis", 1);
      mark("绘制 Hold 两个变量。总时间 2 至 4 秒映射到步时间 0 至 2 秒");
      button("historyPlot");
      button("historyClose");
      check(cae_xy_->plotted().size() == 2, "separate series");
      for (auto key : cae_xy_->plotted()) {
        auto data = cae_xy_->data().value(key);
        check(data.temporary && data.timeAxis && data.points.size() == 3 &&
                  data.points.first().x() == 0 && data.points.last().x() == 2,
              "step time");
        if (data.yLabel.startsWith("ux_right"))
          check(data.points.first().y() == .0004, "step base");
      }
      wait(1250);
      button("xyBack");
      check(cae_xy_->data().size() == 2 &&
                model_session_.revision() == revision &&
                viewer_->current_time_step_index() == 3,
            "restore field");
      qInfo("E06H PASS empty step selection rejected, Hold multi-variable "
            "local times 0..2 and temporary plots released");
      mark("核对原始帧 F3、作业编号和模型版本。交换 → MCP 只读自测");
      verifyJobs();
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("E06H PASS two-way XY and field clocks, sample pixels at t=2.75, "
            "separate line/symbol control, exclusion, cleanup and MCP F3");
      qInfo("cae_ui_e06_tracker PASS");
      return;
    }
    if (scenario == 49) {
      QFile trace(dir + "/scale.csv");
      check(trace.open(QIODevice::WriteOnly), "scale trace");
      QTextStream out(&trace);
      out << "state,viewport,frame,factor,base,ux_right,x_max,raw_ux,"
             "temperature\n";
      const auto revision = model_session_.revision();
      auto key = viewer_->deform_vector_->currentData().toString().toUtf8();
      check(key.startsWith("disp") && viewer_->deform_enable_->isChecked(),
            "deformation source");
      mark("结果 → 活动步 / 帧，只保留总帧 "
           "2。创建第二个视口，核对两幅图都锁定这帧");
      command("resultActiveFramesAction");
      input("activeRange1", "2");
      input("activeRange2", "2");
      button("activeUpdate");
      button("activeApply");
      button("activeClose");
      command("viewportCreate");
      check(view(1) == viewer_ && view(0)->current_time_step_index() == 2 &&
                viewer_->playback_count() == 1 &&
                !findChild<QAction *>("animateHistory")->isEnabled(),
            "single solver frame");
      mark("选项 → 动画 → 比例因子 / 谐波。默认半周期、7 帧。将帧率调到每秒 4 "
           "帧");
      auto root = findChild<QMenu *>("xyOptionsRoot");
      check(root && root->actions().contains(
                        findChild<QAction *>("animateOptions")),
            "options menu");
      command("animateOptions");
      auto tabs = qobject_cast<QTabWidget *>(get("movieTabs"));
      qobject_cast<QSlider *>(get("movieRate"))->setValue(4);
      wait();
      click(tabs->tabBar(), tabs->tabBar()->tabRect(2).center());
      check(qobject_cast<QRadioButton *>(get("scaleHalf"))->isChecked() &&
                qobject_cast<QSpinBox *>(get("scaleFrames"))->value() == 7,
            "defaults");
      wait(960);
      button("movieOK");
      auto capture = [&](QString state, double factor, bool solo = false,
                         bool done = false) {
        for (int id : {0, 1}) {
          auto v = view(id);
          bool frozen = done || (solo && !id);
          double f = frozen ? 1. : factor;
          auto display = vtkDataSetMapper::SafeDownCast(v->actor_->GetMapper());
          check(display && (display == v->mapper_.GetPointer()) == frozen &&
                    v->current_time_step_index() == 2,
                state + QString(" view %1 mapper and frame").arg(id));
          auto raw = v->geom_->GetOutput();
          auto data = display->GetInput();
          auto vector = data->GetPointData()->GetArray(key.constData());
          auto u = raw->GetPointData()->GetArray(key.constData());
          auto t = data->GetPointData()->GetArray("T");
          auto temp = raw->GetPointData()->GetArray("T");
          double base = v->deform_scale_->value();
          check(u && vector && t && temp && v->deform_enable_->isChecked() &&
                    base == 500. &&
                    data->GetNumberOfPoints() == raw->GetNumberOfPoints(),
                state +
                    QString(" fields or base scale %1: %2").arg(id).arg(base));
          double maxU = -1, maxX = -1, seen = 0;
          for (vtkIdType i = 0; i < raw->GetNumberOfPoints(); ++i) {
            double p[3], q[3];
            raw->GetPoint(i, p);
            data->GetPoint(i, q);
            if (u->GetComponent(i, 0) > maxU) {
              maxU = u->GetComponent(i, 0);
              seen = vector->GetComponent(i, 0);
            }
            maxX = std::max(maxX, q[0]);
            for (int c = 0; c < 3; ++c) {
              double dx = f * u->GetComponent(i, c);
              check(std::abs(vector->GetComponent(i, c) - dx) < 1.e-11 &&
                        std::abs(q[c] - (p[c] + base * dx)) < 2.e-7,
                    state + QString(" pane %1 node %2 component %3")
                                .arg(id)
                                .arg(i)
                                .arg(c));
            }
          }
          bool thermal = v->array_combo_->currentData().toString() == "P:T";
          check(std::abs(maxU - .0004) < 1.e-11 &&
                    std::abs(t->GetComponent(0, 0) -
                             (thermal ? f : 1.) * temp->GetComponent(0, 0)) <
                        1.e-7,
                "source value");
          out << state << "," << id + 1 << "," << v->current_time_step_index()
              << "," << QString::number(f, 'g', 15) << "," << base << ","
              << QString::number(seen, 'g', 15) << ","
              << QString::number(maxX, 'g', 15) << ","
              << QString::number(maxU, 'g', 15) << ","
              << QString::number(t->GetComponent(0, 0), 'g', 15) << "\n";
        }
        out.flush();
        wait(380);
      };
      mark("动画 → 比例因子。点首帧暂停，两图回到未变形位置，求解帧保持 F2");
      command("animateScale");
      check(playback_timer_->isActive() && playback_timer_->interval() == 250,
            "scale timer");
      button("movieFirst");
      capture("zero", 0.);
      mark("半周期逐帧前进。变形和位移云图从 0 增至 1，读数仍来自同一求解帧");
      for (int i = 1; i <= 6; ++i) {
        button("movieNext");
        capture("half" + QString::number(i), i / 6.);
      }
      mark("改成全周期、5 帧，应用后停在 "
           "−1。试改为半周期再取消，保留已应用设置");
      button("movieOptions");
      toggle("scaleFull");
      qobject_cast<QSpinBox *>(get("scaleFrames"))->setValue(5);
      wait();
      button("movieApply");
      capture("negative", -1.);
      toggle("scaleHalf");
      button("movieCancel");
      button("movieNext");
      capture("negativeHalf", -.5);
      mark("帧选择器定位到 2，比例为 0。再选 3，比例为 "
           "0.5，跳到末帧核对最大变形");
      button("movieSelector");
      auto position = qobject_cast<QLineEdit *>(get("moviePosition"));
      input("moviePosition", "2");
      position->editingFinished();
      capture("middle", 0.);
      qobject_cast<QSlider *>(get("movieSlider"))->setValue(3);
      capture("positiveHalf", .5);
      button("movieSelectorClose");
      button("movieLast");
      capture("positive", 1.);
      mark("联动视口管理器中排除视口 1。回到 −1，左图恢复静态，右图反向变形");
      command("linkManager");
      if (!qobject_cast<QCheckBox *>(get("linkEnabled"))->isChecked())
        toggle("linkEnabled");
      toggle("linkFirst");
      button("linkOK");
      button("movieFirst");
      capture("solo", -1., true);
      mark("暂停时切换到温度场。负比例只作用于显示，原始温度和求解结果不变");
      field("T");
      capture("temperature", -1., true);
      button("movieNext");
      capture("temperatureHalf", -.5, true);
      field("disp");
      mark("恢复两图联动并播放一次，自动停在末帧。按完成，核对原始图例与变形");
      command("linkManager");
      toggle("linkFirst");
      button("linkOK");
      button("movieOptions");
      tabs = qobject_cast<QTabWidget *>(get("movieTabs"));
      click(tabs->tabBar(), tabs->tabBar()->tabRect(0).center());
      toggle("movieOnce");
      button("movieOK");
      button("movieFirst");
      capture("rejoin", -1.);
      button("moviePlay");
      QElapsedTimer deadline;
      deadline.start();
      while (playback_timer_->isActive() && deadline.elapsed() < 9000)
        wait(100);
      check(!playback_timer_->isActive() &&
                get("movieCounter")->property("index").toInt() == 4,
            "play once");
      capture("once", 1.);
      button("movieFirst");
      button("movieDone");
      capture("restore", 1., false, true);
      check(viewer_->scalar_bar_->GetLookupTable() ==
                viewer_->mapper_->GetLookupTable(),
            "legend restore");
      mark("重新激活全部帧。比例保持 −1，在步 / 帧中切换到 Release 末帧 F6");
      command("resultActiveFramesAction");
      command("activeAll");
      button("activeApply");
      button("activeClose");
      command("animateScale");
      button("movieFirst");
      command("resultStepFrameAction");
      auto steps = qobject_cast<QTreeWidget *>(get("resultSteps"));
      click(steps->viewport(),
            steps->visualItemRect(steps->topLevelItem(2)).center());
      check(get("movieCounter")->property("index").toInt() == 0,
            "scale remains active");
      for (int id : {0, 1}) {
        auto v = view(id);
        auto display = vtkDataSetMapper::SafeDownCast(v->actor_->GetMapper());
        auto values =
            display
                ? display->GetInput()->GetPointData()->GetArray(key.constData())
                : nullptr;
        auto raw =
            v->mapper_->GetInput()->GetPointData()->GetArray(key.constData());
        check(
            v->current_time_step_index() == 6 && values && raw &&
                std::abs(values->GetRange(0)[0] + .0002) < 1.e-10 &&
                std::abs(raw->GetRange(0)[1] - .0002) < 1.e-10,
            QString("new field at negative scale %1 frame %2 scaled %3 raw %4")
                .arg(id)
                .arg(v->current_time_step_index())
                .arg(values ? values->GetRange(0)[0] : -5.)
                .arg(raw ? raw->GetRange(0)[1] : -5.));
        auto hi = v->scalar_bar_->GetLookupTable()->GetRange()[1];
        check(hi >= .0001999 && hi < .000201,
              "F6 updated legend " + QString::number(hi));
      }
      wait(750);
      button("resultFrameClose");
      mark("切回时间历程。首帧回到 F0，末帧回到 F6，视口恢复真实场值");
      command("animateHistory");
      button("movieFirst");
      check(viewer_->current_time_step_index() == 0 &&
                viewer_->actor_->GetMapper() == viewer_->mapper_.GetPointer(),
            "history restored");
      button("movieLast");
      check(viewer_->current_time_step_index() == 6, "history last");
      button("movieDone");
      qInfo("E06G PASS Release F6 source Ux=0.0002, displayed Ux=-0.0002 and "
            "time history restored");
      mark(
          "核对 Thermal / Run 作业编号、原始帧与模型版本。交换 → MCP 只读自测");
      verifyJobs();
      auto rpc = handle_mcp_bridge_rpc("get_state", {});
      check(rpc["current_time_step"] == 6 && rpc["active_frame_count"] == 7 &&
                rpc["time_step_count"] == 7 &&
                model_session_.revision() == revision,
            "MCP source frame");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("E06G PASS two views half/full, one active frame, coordinates, "
            "displacement and scalar, exclusions, restore and MCP");
      qInfo("cae_ui_e06_scale PASS");
      return;
    }
    if (scenario == 48) {
      QFile csv(dir + "/active.csv");
      check(csv.open(QIODevice::WriteOnly), "trace");
      QTextStream log(&csv);
      log << "state,frame,solver_time,display_time,ux_max\n";
      mark("视口 → 创建。用同一份 Thermal "
           "场结果检查两个视口，先提取全部七帧的位移");
      command("viewportCreate");
      check(view(1) == viewer_ &&
                view(0)->current_file() == viewer_->current_file(),
            "same database");
      const auto revision = model_session_.revision();
      auto historyX = [&](QString state, int size) {
        viewer_->set_result_history_enabled(true);
        auto series = viewer_->plot_snapshot()["series"].toList();
        viewer_->set_result_history_enabled(false);
        QVariantList points;
        for (auto line : series) {
          auto item = line.toMap();
          if (item["component"] == "C0" &&
              item["name"].toString().endsWith(" max"))
            points = item["points"].toList();
        }
        check(points.size() == size,
              state + " history size " + QString::number(points.size()));
        for (int j = 0; j < size; ++j) {
          int raw = viewer_->frame_at(j);
          auto p = points.at(j).toList();
          check(p.size() == 2 &&
                    p[0].toDouble() == viewer_->playback_times()[j],
                "XY time");
          log << state << "," << raw << "," << viewer_->time_steps_.at(raw)
              << "," << p[0].toDouble() << ","
              << QString::number(p[1].toDouble(), 'g', 15) << "\n";
        }
        log.flush();
      };
      historyX("all", 7);
      mark("结果 → 活动步 / 帧。展开 Load，拖过两行反选，再用重置选择恢复");
      command("resultActiveFramesAction");
      auto list = qobject_cast<QTreeWidget *>(get("activeList"));
      check(list && list->topLevelItemCount() == 3, "steps");
      auto load = list->topLevelItem(0);
      load->setExpanded(true);
      wait();
      for (auto t : {QEvent::MouseButtonPress, QEvent::MouseMove,
                     QEvent::MouseButtonRelease}) {
        auto pt = list->visualItemRect(
                          load->child(t == QEvent::MouseButtonPress ? 0 : 1))
                      .center();
        pt.setX(79);
        auto widget = list->viewport();
        pointer = mapFromGlobal(widget->mapToGlobal(pt));
        QMouseEvent event(
            t, pt, widget->mapToGlobal(pt),
            t == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
            t == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
            Qt::NoModifier);
        QApplication::sendEvent(widget, &event);
        wait(300);
      }
      check(load->child(0)->icon(0).isNull() &&
                load->child(1)->icon(0).isNull() &&
                !load->child(2)->icon(0).isNull(),
            "drag invert");
      auto shortcut = [&](QString name) {
        QMenu menu(this);
        menu.addActions(list->actions());
        auto action = list->findChild<QAction *>(name);
        check(action, "shortcut " + name);
        auto cursor = list->viewport()->mapToGlobal(QPoint(90, 48));
        pointer = mapFromGlobal(cursor);
        menu.popup(cursor);
        menu.setActiveAction(action);
        wait(580);
        menu.close();
        action->trigger();
        wait(480);
      };
      shortcut("activeReset");
      shortcut("activeNone");
      check(!get("activeApply")->isEnabled(), "empty selection disabled");
      shortcut("activeReset");
      mark("选择全部帧，范围 0 到 6，增量 "
           "2。取消重复首帧并更新选择，此时还未应用");
      input("activeRange3", "2");
      toggle("activeDuplicates");
      button("activeUpdate");
      auto hold = list->topLevelItem(1);
      load->setExpanded(false);
      hold->setExpanded(true);
      wait();
      check(hold->child(0)->icon(0).isNull() &&
                !hold->child(2)->icon(0).isNull() &&
                viewer_->playback_count() == 7,
            "draft only");
      mark("将 Hold 周期从 2 改为 4，Release 起点随之移到 "
           "6。应用后两个视口都只播放四帧");
      auto period = qobject_cast<QLineEdit *>(get("activePeriod1"));
      input("activePeriod1", "4");
      period->editingFinished();
      wait();
      check(list->topLevelItem(2)->text(2) == "6", "shift subsequent step");
      button("activeApply");
      for (int i : {0, 1}) {
        check(view(i)->playback_times() == std::vector<double>({0, 2, 6, 8}) &&
                  view(i)->time_steps_.at(4) == 4,
              "projected times " + QString::number(i));
      }
      check(playback_slider_->maximum() == 3, "playback range");
      mark("只在当前选择内按时间筛选 2 到 "
           "6，再重置选择和周期，关闭时舍弃未应用的更改");
      select("activeFrom", 1);
      select("activeBy", 1);
      input("activeRange1", "2");
      input("activeRange2", "6");
      button("activeUpdate");
      check(
          qobject_cast<QLabel *>(get("activeState"))->text().contains("2 / 7"),
          "time intersection");
      shortcut("activeReset");
      input("activePeriod1", "3");
      period->editingFinished();
      shortcut("activeResetPeriods");
      check(period->text() == "4" && !load->child(0)->icon(0).isNull(),
            "reset to applied");
      shortcut("activeAll");
      button("activeClose");
      historyX("filtered", 4);
      mark("MCP 播放四个活动帧。请求帧 3 时顺延到 4，请求帧 6 时直达末帧");
      {
        McpBridgeServer bridge;
        QList<int> visited;
        bridge.set_handler([&](const QString &method, const QJsonObject &args) {
          auto reply = handle_mcp_bridge_rpc(method, args);
          if (method == "set_viewport" && args.contains("playback_position"))
            visited << reply["current_time_step"].toInt(-1);
          return reply;
        });
        McpServerConfig config;
        config.gui_bridge_token = QUuid::createUuid().toString();
        bridge.set_auth_token(config.gui_bridge_token);
        check(bridge.start(0), "MCP viewport bridge");
        config.gui_bridge_url =
            QString("http://127.0.0.1:%1").arg(bridge.port());
        McpServer client(config);
        auto play = client.call_tool("control_gui_viewport",
                                     {{"play_animation", true},
                                      {"step_delay_ms", recording ? 500 : 40},
                                      {"array", "disp"}});
        check(play["ok"].toBool() && play["animated_steps"] == 4 &&
                  visited == QList<int>({0, 2, 4, 6}),
              "MCP active playback");
        for (int raw : {3, 6}) {
          auto result =
              client.call_tool("control_gui_viewport", {{"time_step", raw}});
          auto state = result["viewport"].toObject();
          check(result["ok"].toBool() && state["time_step_count"] == 7 &&
                    state["active_frame_count"] == 4 &&
                    state["current_time_step"] == (raw == 3 ? 4 : 6),
                "MCP raw seek");
          wait();
        }
        qInfo("E06F PASS MCP control_gui_viewport played 0 2 4 6, raw 3 -> 4 "
              "and 6 -> 6");
      }
      mark("步 / 帧中 Hold 只保留步内第 2 帧。总时间显示 "
           "6，原文件仍读取求解时间 4 的场值");
      command("resultStepFrameAction");
      auto steps = qobject_cast<QTreeWidget *>(get("resultSteps"));
      auto frames = qobject_cast<QTreeWidget *>(get("resultFrames"));
      click(steps->viewport(),
            steps->visualItemRect(steps->topLevelItem(1)).center());
      check(frames->topLevelItemCount() == 1 &&
                frames->currentItem()->text(0) == "2" &&
                frames->currentItem()->text(2) == "6" &&
                viewer_->current_time_step_index() == 4,
            "sparse local frame");
      wait(870);
      button("resultFrameClose");
      command("playbackPrevAction");
      check(viewer_->current_time_step_index() == 2, "previous active");
      playback_slider_->setValue(2);
      wait();
      check(viewer_->current_time_step_index() == 4, "scrub active");
      mark("动画 → 时间历程。逐帧走过 "
           "0、2、4、6，核对两幅云图、原始帧号与场输出时程");
      command("animateHistory");
      for (int raw : {0, 2, 4, 6}) {
        button(raw ? "movieNext" : "movieFirst");
        for (int i : {0, 1}) {
          auto v = view(i);
          auto grid = v->mapper_->GetInput();
          auto values = grid ? grid->GetPointData()->GetArray(
                                   v->array_combo_->currentData()
                                       .toString()
                                       .mid(2)
                                       .toUtf8()
                                       .constData())
                             : nullptr;
          check(values && v->current_time_step_index() == raw,
                "active animation " + QString::number(i));
          log << "pane" << i << "," << raw << "," << v->time_steps_.at(raw)
              << "," << v->playback_times().at(v->frame_position(raw)) << ","
              << QString::number(values->GetRange(0)[1], 'g', 15) << "\n";
        }
        wait(450);
      }
      log.flush();
      mark("按时间同步。范围延至 8 秒，选择 6 秒，两图都回到原始帧 4");
      button("movieOptions");
      auto tabs = qobject_cast<QTabWidget *>(get("movieTabs"));
      click(tabs->tabBar(), tabs->tabBar()->tabRect(1).center());
      toggle("movieTimeBased");
      button("movieOK");
      button("movieLast");
      button("movieSelector");
      auto position = qobject_cast<QLineEdit *>(get("moviePosition"));
      check(position->text() == "8", "auto time maximum");
      input("moviePosition", "6");
      position->editingFinished();
      wait(950);
      check(view(0)->current_time_step_index() == 4 &&
                view(1)->current_time_step_index() == 4,
            "timed active seek");
      button("movieSelectorClose");
      button("movieDone");
      mark("结果树用红叉标记停用帧。多选 Load "
           "的前两帧，先激活再停用，核对另一视口同步");
      navigation_tabs_->setCurrentIndex(1);
      auto tree = results_navigation_tree_;
      auto rows = [&] {
        auto roots = tree->findItems("分析步 · ", Qt::MatchStartsWith);
        check(roots.size() == 1 && roots.first()->childCount() == 3,
              "result tree");
        auto step = roots.first()->child(0);
        step->setExpanded(true);
        tree->scrollToItem(step->child(2));
        wait();
        return step;
      };
      auto change = [&](bool on, bool group) {
        auto step = rows();
        tree->clearSelection();
        auto row = group ? step : step->child(0);
        row->setSelected(true);
        if (!group)
          step->child(1)->setSelected(true);
        wait();
        QMenu menu(this);
        build_results_navigation_menu(&menu, row);
        auto a = menu.findChild<QAction *>(on ? "activateResultFrames"
                                              : "deactivateResultFrames");
        check(a, "tree action");
        menu.popup(
            tree->viewport()->mapToGlobal(tree->visualItemRect(row).center()));
        menu.setActiveAction(a);
        wait(790);
        menu.close();
        a->trigger();
        wait();
        auto roots = tree->findItems("分析步 · ", Qt::MatchStartsWith);
        check(roots.size() == 1 && roots.first()->child(0)->isExpanded() &&
                  tree->selectedItems().size() == (group ? 1 : 2),
              "keep selection and expansion");
      };
      check(!rows()->child(1)->icon(0).isNull(), "red X");
      change(true, false);
      check(view(0)->playback_count() == 5 &&
                rows()->child(1)->icon(0).isNull(),
            "activate selected");
      change(false, false);
      check(view(0)->playback_count() == 3 &&
                !rows()->child(0)->icon(0).isNull(),
            "deactivate selected");
      mark("整步停用和全部激活。回到活动步 / "
           "帧，只保留一个物理帧，播放自动禁用");
      change(false, true);
      check(viewer_->playback_count() == 2, "deactivate step");
      change(true, true);
      check(viewer_->playback_count() == 5, "activate step");
      command("resultActiveFramesAction");
      input("activeRange1", "2");
      input("activeRange2", "2");
      button("activeUpdate");
      button("activeApply");
      button("activeClose");
      check(!action_playback_play_->isEnabled() &&
                view(0)->current_time_step_index() == 2 &&
                viewer_->current_time_step_index() == 2,
            "freeze");
      mark("新视口沿用活动帧。核对作业和版本，进入交换执行 MCP 只读自测");
      command("viewportCreate");
      check(view(1)->playback_count() == 1 &&
                view(1)->current_time_step_index() == 2,
            "new pane restoration");
      verifyJobs();
      check(model_session_.revision() == revision, "model revision");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("E06F PASS selection aids, drag, duplicate boundaries, reset, time "
            "remap, history, animation, tree, session and MCP");
      qInfo("cae_ui_e06_active PASS");
      return;
    }
    if (scenario == 47) {
      QFile trace(dir + "/movie.csv");
      check(trace.open(QIODevice::WriteOnly), "movie trace");
      QTextStream out(&trace);
      out << "state,cursor,viewport,job_id,frame,time,ux_or_uz_max\n";
      auto counter = [&] {
        return get("movieCounter")->property("index").toInt();
      };
      auto verifyMovie = [&](QString state, int cursor, int first, int second,
                             int third) {
        check(counter() == cursor && !playback_timer_->isActive(),
              state + " paused");
        int expected[] = {first, second, third};
        for (int i = 0; i < 3; ++i) {
          auto v = view(i);
          auto h = header(i);
          int frame = v->current_time_step_index();
          auto field = v->array_combo_->currentData().toString().mid(2);
          auto grid = v->mapper_->GetInput();
          auto values =
              grid ? grid->GetPointData()->GetArray(field.toUtf8().constData())
                   : nullptr;
          check(frame == expected[i] && h->property("frame") == frame &&
                    values && field.startsWith("disp") &&
                    v->scalar_bar_->GetVisibility(),
                state + QString(" viewport %1 got %2 expected %3")
                            .arg(i + 1)
                            .arg(frame)
                            .arg(expected[i]));
          out << state << "," << cursor << "," << i + 1 << ","
              << h->property("jobId").toString() << "," << frame << ","
              << v->time_steps_.at(frame) << ","
              << QString::number(values->GetRange(i == 2 ? 2 : 0)[1], 'g', 15)
              << "\n";
        }
        out.flush();
        wait(690);
      };
      mark("动画 → 时间历程。默认三视口同时播放，点右侧首帧暂停并回到起点");
      bool appVisible = app_profile_selector_->isVisible();
      bool objectVisible = context_object_selector_->isVisible();
      command("animateHistory");
      check(get("caePrimaryField")->width() >= 80 &&
                get("caeJobs")->width() >= 45 &&
                !app_profile_selector_->isVisible() &&
                !context_object_selector_->isVisible(),
            "movie context width");
      check(playback_timer_->isActive() &&
                get("moviePlayer")->parentWidget()->objectName() == "moduleBar",
            "movie player");
      button("movieFirst");
      verifyMovie("first", 0, 0, 0, 0);
      mark("右侧逐帧前进，再跳到末帧并后退。5 帧的 Push 到达末帧后保持");
      button("movieNext");
      verifyMovie("next", 1, 1, 1, 1);
      button("movieLast");
      verifyMovie("last", 6, 6, 6, 4);
      button("moviePrevious");
      verifyMovie("previous", 5, 5, 5, 4);
      mark("帧选择器中输入总帧号 3，再拖动滑块至第 2 帧");
      button("movieSelector");
      auto seek = [&](QString value) {
        input("moviePosition", value);
        auto edit = get("moviePosition");
        check(QMetaObject::invokeMethod(edit, "editingFinished"), "seek");
        wait(360);
      };
      seek("3");
      verifyMovie("typed", 3, 3, 3, 3);
      qobject_cast<QSlider *>(get("movieSlider"))->setValue(2);
      verifyMovie("slider", 2, 2, 2, 2);
      button("movieSelectorClose");
      mark("视口 → 联动视口管理器。保留动画，排除视口 "
           "2。应用后取消未应用的修改");
      command("linkManager");
      toggle("linkEnabled");
      toggle("linkSecond");
      toggle("linkCamera");
      button("linkApply");
      toggle("linkAnimation");
      button("linkCancel");
      button("movieFirst");
      verifyMovie("exclude", 0, 0, 2, 0);
      mark("动画选项 → 播放器。帧率调至每秒 4 帧，选择播放一次，应用并确认");
      button("movieOptions");
      auto rate = qobject_cast<QSlider *>(get("movieRate"));
      check(rate->value() == 50 &&
                qobject_cast<QRadioButton *>(get("movieLoop"))->isChecked(),
            "defaults");
      rate->setValue(4);
      toggle("movieOnce");
      button("movieApply");
      button("movieOK");
      mark("播放到最后自动停止。仅视口 1 和 3 参加，视口 2 一直保留第 2 帧");
      int ticks = 0;
      bool inSync = true;
      auto signal = connect(playback_timer_, &QTimer::timeout, this, [&] {
        ++ticks;
        inSync &= view(0)->current_time_step_index() == ticks &&
                  view(1)->current_time_step_index() == 2 &&
                  view(2)->current_time_step_index() == qMin(ticks, 4);
      });
      auto disconnectTick = qScopeGuard([&] { disconnect(signal); });
      button("moviePlay");
      QElapsedTimer elapsed;
      elapsed.start();
      while (playback_timer_->isActive() && elapsed.elapsed() < 10000)
        wait(90);
      disconnect(signal);
      check(ticks == 6 && inSync && playback_timer_->interval() == 250,
            "timer sync " + QString::number(ticks));
      verifyMovie("once", 6, 6, 2, 4);
      mark("恢复视口 2。动画选项 → "
           "时间历程，按时间同步。试填零增量，确认提示且原画面保留");
      command("linkManager");
      toggle("linkSecond");
      button("linkOK");
      button("movieOptions");
      auto tabs = qobject_cast<QTabWidget *>(get("movieTabs"));
      click(tabs->tabBar(), tabs->tabBar()->tabRect(1).center());
      toggle("movieTimeBased");
      toggle("movieIncrementAuto");
      input("movieIncrement", "0");
      button("movieApply");
      check(!qobject_cast<QLabel *>(get("movieError"))->text().isEmpty(),
            "invalid step");
      verifyMovie("invalid", 6, 6, 6, 4);
      mark("指定最小时间 0.25、最大时间 1、增量 0.25 秒。起点两份 Run 为 "
           "0，Push 为第 1 帧");
      input("movieIncrement", "0.25");
      toggle("movieMinAuto");
      toggle("movieMaxAuto");
      input("movieMin", "0.25");
      input("movieMax", "1");
      button("movieOK");
      verifyMovie("time-start", 0, 0, 0, 1);
      mark("时间选择器定位到 0.75 秒。两份 Run 显示 1 秒，Push 显示 0.75 "
           "秒。下一帧都到 1 秒");
      button("movieSelector");
      seek("0.75");
      button("movieSelectorClose");
      verifyMovie("time-select", 2, 1, 1, 3);
      button("movieNext");
      verifyMovie("time-end", 3, 1, 1, 4);
      auto playCycle = [&](QString mode, QList<int> expected) {
        button("movieOptions");
        toggle(mode);
        button("movieOK");
        QList<int> actual;
        auto tick = connect(playback_timer_, &QTimer::timeout, this,
                            [&] { actual << counter(); });
        auto cleanup = qScopeGuard([&] { disconnect(tick); });
        button("moviePlay");
        QElapsedTimer deadline;
        deadline.start();
        while (actual.size() < expected.size() && deadline.elapsed() < 8000)
          wait(100);
        check(playback_timer_->isActive(), mode + " playing");
        button("moviePlay");
        check(!playback_timer_->isActive() &&
                  actual.mid(0, expected.size()) == expected,
              mode + " sequence");
        qInfo() << "E06E PASS" << mode << actual.mid(0, expected.size());
        button("movieLast");
      };
      mark("从末帧反向循环，经过第一帧后回到末帧。按钮在播放与暂停之间切换");
      playCycle("movieBackward", {2, 1, 0, 3, 2});
      mark("改为往复，抵达起点后向前播放，不重复端点");
      playCycle("movieSwing", {2, 1, 0, 1, 2, 3, 2});
      mark("关闭动画联动但保留帧选择联动。回到起点时仅当前图改变");
      command("linkManager");
      toggle("linkAnimation");
      button("linkOK");
      button("movieFirst");
      verifyMovie("solo", 0, 0, 1, 4);
      mark("完成动画，退出播放器。普通末帧导航仍联动三幅图，交换 → MCP "
           "只读自测");
      button("movieDone");
      check(app_profile_selector_->isVisible() == appVisible &&
                context_object_selector_->isVisible() == objectVisible &&
                !findChild<QWidget *>("moviePlayer")->isVisible() &&
                !playback_timer_->isActive(),
            "done");
      command("playbackLastAction");
      check(view(0)->current_time_step_index() == 6 &&
                view(1)->current_time_step_index() == 6 &&
                view(2)->current_time_step_index() == 4,
            "independent frame navigation");
      verifyJobs();
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("E06E PASS 6 timed advances, frame and time selectors, 13 "
            "checkpoints, exclusion, pause and MCP");
      qInfo("cae_ui_e06_animation PASS");
      return;
    }
    QFile record(dir + "/linked.csv");
    check(record.open(QIODevice::WriteOnly), "frame trace");
    QTextStream log(&record);
    log << "state,viewport,model,job,job_id,field,frame,time,min,max\n";
    auto verify = [&](QString state, int current, int a, int b, int c,
                      QString mask = "ddd") {
      const int index[] = {a, b, c};
      const QStringList ids{"job_20261227_091143_ng3w2k",
                            "job_20261227_091642_wn6urh",
                            "job_20261227_102200_nplhgo"};
      for (int id = 0; id < 3; ++id) {
        auto v = view(id);
        auto h = header(id);
        auto name = id ? "Mechanical" : "Thermal";
        auto job = id == 2 ? "Push" : "Run";
        auto field = v->array_combo_->currentData().toString().mid(2);
        auto frame = v->current_time_step_index();
        qInfo() << state << id + 1 << h->property("model") << h->property("job")
                << field << frame << v->current_file();
        check((v == viewer_) == (id == current) &&
                  h->property("model") == name && h->property("job") == job &&
                  h->text().contains(QString(name) + "/" + job) &&
                  h->toolTip().contains(ids[id]) &&
                  h->property("source") == v->current_file() &&
                  h->property("field") == field &&
                  h->property("frame").toInt() == frame && frame == index[id] &&
                  v->time_step_count() == (id == 2 ? 5 : 7) &&
                  (mask[id] == 't' ? field == "T" : field.startsWith("disp")),
              state + " viewport " + QString::number(id + 1));
        auto grid = v->mapper_->GetInput();
        auto array =
            grid ? grid->GetPointData()->GetArray(field.toUtf8().constData())
                 : nullptr;
        // The surface filter drops interior nodes and may repeat block
        // boundaries.
        check(v->reader_ &&
                  v->reader_->GetNumberOfNodes() == (id == 2 ? 8 : 351) &&
                  array &&
                  array->GetNumberOfTuples() == grid->GetNumberOfPoints() &&
                  array->GetNumberOfComponents() == (mask[id] == 't' ? 1 : 3),
              state + " grid " + QString::number(id + 1) + " " + field +
                  " points " +
                  QString::number(grid ? grid->GetNumberOfPoints() : 0));
        check(v->scalar_bar_ && v->scalar_bar_->GetVisibility() &&
                  v->scalar_bar_->GetTitle() &&
                  QString::fromUtf8(v->scalar_bar_->GetTitle()).contains(field),
              state + " legend " + QString::number(id + 1));
        auto range = array->GetRange(id == 2 ? 2 : 0);
        if (mask[id] == 't') {
          check(v->lut_->GetIndex(range[0]) == v->lut_->GetIndex(range[1]) &&
                    v->scalar_bar_->GetNumberOfLabels() == 1,
                state + " uniform temperature");
        } else if (frame > 0 && id == 2) {
          check(v->lut_->GetIndex(0) != v->lut_->GetIndex(range[1]) &&
                    v->scalar_bar_->GetNumberOfLabels() == 5,
                state + " small displacement gradient");
        }
        if (mask[id] == 't' && frame > 0)
          check(std::abs(range[1] - (id ? 293.15 : 313.15)) < 1.e-5,
                "thermal source");
        if (id == 0 && mask[id] == 'd' && frame == 1)
          check(std::abs(range[1] - .0002) < 1.e-10, "thermal ux");
        log << state << "," << id + 1 << "," << name << "," << job << ","
            << ids[id] << "," << field << "," << frame << ","
            << v->time_steps_.at(frame) << ","
            << QString::number(range[0], 'g', 15) << ","
            << QString::number(range[1], 'g', 15) << "\n";
      }
      log.flush();
      wait(760);
    };
    auto choose = [&](int i) {
      auto prev = scope();
      auto old = active_model_name_;
      auto label = header(i);
      click(label, label->rect().center());
      check(view(i) == viewer_, "activate");
      if (active_model_name_ != old)
        check(native_model_rpc("cae_model_read", prev)["code"] ==
                  "SESSION_MISMATCH",
              "stale MCP");
      button("stageTool_fit");
    };
    verify("initial", 0, 6, 6, 4);
    if (scenario == 83) {
      auto options = [&] {
        button("movieOptions");
        auto tabs = qobject_cast<QTabWidget *>(get("movieTabs"));
        click(tabs->tabBar(), tabs->tabBar()->tabRect(1).center());
        return qobject_cast<QLabel *>(get("movieTimeNote"))->text();
      };
      auto seek = [&](double at) {
        button("movieSelector");
        input("moviePosition", QString::number(at));
        qobject_cast<QLineEdit *>(get("moviePosition"))->editingFinished();
        wait(560);
        auto actual = qobject_cast<QLineEdit *>(get("moviePosition"))->text();
        check(actual.toDouble() == at, "selector " + actual);
        button("movieSelectorClose");
      };
      auto counter = [&](double at) {
        auto label = qobject_cast<QLabel *>(get("movieCounter"));
        check(label->text().endsWith(" s") &&
                  label->text().simplified().section(' ', 1, 1).toDouble() ==
                      at &&
                  !playback_timer_->isActive(),
              "paused " + label->text());
      };
      mark("动画 → 时间历程。按帧前进一步。两份 Run 到 F1，分别对应 1 秒和 "
           "1000 毫秒");
      command("animateHistory");
      button("movieFirst");
      button("movieNext");
      verify("by-frame", 0, 1, 1, 1);
      mark("动画选项 → 时间历程。Push "
           "归档缺少时间单位，按时间不可选，按帧仍可用");
      check(options().contains("单位缺失") &&
                !get("movieTimeBased")->isEnabled() &&
                get("movieFrameBased")->isEnabled(),
            "missing unit");
      wait(1100);
      button("movieCancel");
      mark("联动视口管理器开启联动，保留动画，排除视口三。Push 保持 F1");
      command("linkManager");
      toggle("linkEnabled");
      toggle("linkPane3");
      button("linkOK");
      mark("动画选项选择按时间。共同时间轴以秒为单位，自动增量为 1 秒");
      check(options().contains("（s）") && get("movieTimeBased")->isEnabled(),
            "seconds clock");
      toggle("movieTimeBased");
      button("movieApply");
      button("movieOK");
      button("movieNext");
      counter(1);
      verify("auto", 0, 1, 1, 1);
      mark(
          "使用帧选择器定位 6 秒。两份结果都到达末帧，毫秒库的原始时间为 6000");
      seek(6);
      counter(6);
      verify("end", 0, 6, 6, 1);
      mark("指定时间增量 0.25 秒，最小 1 秒，最大 5 秒。应用后检查首尾");
      options();
      for (auto key : QStringList{"movieIncrement", "movieMin", "movieMax"}) {
        toggle(key + "Auto");
        input(key, key == "movieIncrement" ? "0.25"
                   : key == "movieMin"     ? "1"
                                           : "5");
      }
      button("movieOK");
      button("movieFirst");
      counter(1);
      verify("minimum", 0, 1, 1, 1);
      button("movieLast");
      counter(5);
      verify("maximum", 0, 5, 5, 1);
      mark("定位 2.5 秒。场图选取较早的等距采样点，两库都显示 F2");
      seek(2.5);
      counter(2.5);
      verify("tie", 0, 2, 2, 1);
      mark("下一帧到 2.75 秒。两个场图同时切换到 F3，不生成插值场");
      button("movieNext");
      counter(2.75);
      verify("nearest", 0, 3, 3, 1);
      mark("排除毫秒库后跳到 5 秒。重新纳入，同步到 5000 毫秒");
      auto exclude = [&] {
        command("linkManager");
        toggle("linkSecond");
        button("linkOK");
      };
      exclude();
      button("movieLast");
      verify("frozen", 0, 5, 3, 1);
      exclude();
      counter(5);
      verify("rejoined", 0, 5, 5, 1);
      button("movieDone");
      auto historyCurve = [&](QString key) {
        command("resultHistoryAction");
        input("historyFilter", "ux_right");
        button("historySave");
        input("xySaveName", key);
        button("xySaveOK");
        button("historyClose");
        check(cae_xy_->data().contains(key), "save " + key);
      };
      mark("结果 → 历史输出。保存 Thermal 右端位移为 Seconds，保留秒制采样");
      historyCurve("Seconds");
      mark("激活第二视口。保存同名历史量为 Millis，保留七个毫秒制样本");
      choose(1);
      verifyJobs();
      auto revision = model_session_.revision();
      historyCurve("Millis");
      auto &data = cae_xy_->data();
      check(data.value("Seconds").timeUnit == "s" &&
                data.value("Millis").timeUnit == "ms" &&
                data.value("Millis").points.at(3).x() == 3000,
            "time metadata");
      auto plot = [&](bool both) {
        command("xyManagerAction");
        pickXY("xyList", "Millis");
        if (both)
          pickXY("xyList", "Seconds", true);
        button("xyPlot");
        button("xyClose");
        wait(700);
      };
      mark("绘制 Millis。窄视口点击返回模型视图。关闭已排除的 Push 视口后重绘");
      plot(false);
      button("xyBack");
      check(!cae_xy_->plotting(), "narrow return");
      auto closePush = pane(2)->findChild<QToolButton *>("peerDelete");
      check(closePush && closePush->isVisible(), "close push");
      click(closePush, closePush->rect().center());
      plot(false);
      auto chart = get("xyChart");
      command("animateHistory");
      button("movieFirst");
      options();
      auto tabs = qobject_cast<QTabWidget *>(get("movieTabs"));
      click(tabs->tabBar(), tabs->tabBar()->tabRect(3).center());
      toggle("trackerHighlight");
      button("movieOK");
      QFile recordXY(dir + "/tracker.csv");
      check(recordXY.open(QIODevice::WriteOnly), "tracker file");
      QTextStream xyLog(&recordXY);
      xyLog << "state,seconds,unit,cursor,field_frame,stored_ms,stored_s,x,y,"
               "width,height,highlight\n";
      auto tracking = [&](QString state, double at, bool mixed, int expected) {
        counter(at);
        auto raw = chart->property("trackerTime");
        auto image = chart->grab();
        auto area = chart->property("plotArea").toRectF();
        auto pt = chart->mapTo(this, QPoint(0, 0));
        auto color = QString("#ae1670");
        QString unit = mixed ? "s" : "ms";
        auto ms = data.value("Millis").points.at(expected);
        auto sec = data.value("Seconds").points.at(expected);
        check(raw.isValid() && raw.toDouble() == at * (mixed ? 1 : 1000) &&
                  chart->property("xTitle").toString().endsWith(" " + unit) &&
                  !image.isNull() && area.isValid() &&
                  view(0)->current_time_step_index() == expected &&
                  ms.x() == 1000 * expected && sec.x() == expected,
              state + " " + raw.toString() + " " +
                  chart->property("xTitle").toString());
        xyLog << state << "," << at << "," << unit << "," << raw.toDouble()
              << "," << view(0)->current_time_step_index() << "," << ms.x()
              << "," << sec.x() << "," << pt.x() + area.x() << ","
              << pt.y() + area.y() << "," << area.width() << ","
              << area.height() << "," << color << "\n";
        xyLog.flush();
        wait(930);
      };
      tracking("start", 1, false, 1);
      mark("定位 2.75 秒。右图时间线为 2750 毫秒，点标记在 3000 毫秒，左图为 "
           "F3");
      seek(2.75);
      tracking("millis", 2.75, false, 3);
      mark("前进至上限。5 秒对应 5000 毫秒。完成后清除标记");
      button("movieLast");
      tracking("last", 5, false, 5);
      button("movieDone");
      check(!chart->property("trackerTime").isValid(), "clear cursor");
      mark("多选 Millis 和 Seconds "
           "同图绘制。显示副本统一为秒，源曲线保留原单位");
      plot(true);
      check(cae_xy_->plotted().size() == 2 &&
                chart->property("xTitle").toString().endsWith(" s"),
            "combined axis " + chart->property("xTitle").toString());
      command("animateHistory");
      button("movieFirst");
      tracking("mixed", 1, true, 1);
      mark("定位 3.25 秒。两条曲线的符号取 3 秒样本，两个来源仍为 3 和 3000");
      seek(3.25);
      tracking("overlay", 3.25, true, 3);
      button("movieDone");
      mark("单独重绘 Millis，恢复毫秒横轴。激活第一视口，用场图反向驱动曲线");
      plot(false);
      choose(0);
      chart = pane(1)->findChild<QWidget *>("xyPeerChart");
      check(chart && chart->isVisible(), "peer chart");
      command("animateHistory");
      button("movieFirst");
      seek(4.25);
      tracking("peer", 4.25, false, 4);
      button("movieDone");
      check(!chart->property("trackerTime").isValid(), "peer cleanup");
      mark("切回第二视口并返回模型视图。MCP 核对作业编号和只读接口");
      choose(1);
      button("xyBack");
      verifyJobs();
      check(model_session_.revision() == revision, "model revision");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("E07AB PASS mixed time units, missing metadata, range, exclusion, "
            "nearest samples, XY clocks, source preservation and MCP");
      qInfo("cae_ui_e07_time_units PASS");
      return;
    }
    if (scenario == 82) {
      auto box = [&](QString key) {
        return qobject_cast<QCheckBox *>(get(key));
      };
      auto tab = [&](int i) {
        auto tabs = qobject_cast<QTabWidget *>(get("fieldOutputTabs"));
        click(tabs->tabBar(), tabs->tabBar()->tabRect(i).center());
      };
      auto names = [&](QString key) {
        QStringList result;
        if (key == "symbolNames") {
          auto list = qobject_cast<QTreeWidget *>(get(key));
          for (int i = 0; i < list->topLevelItemCount(); ++i) {
            auto item = list->topLevelItem(i);
            if (!item->isHidden())
              result << item->data(0, Qt::UserRole).toString();
          }
        } else {
          auto list = qobject_cast<QListWidget *>(get(key));
          for (int i = 0; i < list->count(); ++i) {
            auto item = list->item(i);
            if (!item->isHidden())
              result << (key == "historyVariables"
                             ? item->text()
                             : item->data(Qt::UserRole).toString());
          }
        }
        result.sort();
        return result;
      };
      auto primary = [&](QString name) {
        auto list = qobject_cast<QListWidget *>(get("fieldPrimary"));
        for (int i = 0; i < list->count(); ++i) {
          auto item = list->item(i);
          if (item->data(Qt::UserRole) == "P:" + name && !item->isHidden()) {
            list->scrollToItem(item);
            click(list->viewport(), list->visualItemRect(item).center());
            return;
          }
        }
        check(false, "primary " + name);
      };
      QFile trace(dir + "/common.csv");
      check(trace.open(QIODevice::WriteOnly), "trace");
      QTextStream out(&trace);
      out << "stage,list,items\n";
      auto inventory = [&](QString stage, QString key, QStringList expected) {
        auto items = names(key);
        if (key == "fieldPrimary")
          items.removeIf([](QString name) { return !name.startsWith("P:"); });
        expected.sort();
        out << stage << "," << key << "," << items.join("|") << "\n";
        out.flush();
        check(items == expected, stage + " " + key + " got " + items.join("|"));
      };
      auto links = [&](QString option, bool commit = true) {
        command("linkManager");
        toggle(option);
        button(commit ? "linkOK" : "linkCancel");
      };
      const QStringList disp{"P:disp_"}, heat{"P:T", "P:disp_"},
          full{"P:T", "P:disp_", "P:resid_"};
      mark("激活 Mechanical / "
           "Run。场输出列出本库温度、位移和残差，未联动时公共项不可用");
      choose(1);
      verifyJobs();
      const auto revision = model_session_.revision();
      command("resultFieldOutput");
      tab(0);
      check(!box("fieldCommon")->isEnabled(), "initial common");
      inventory("local", "fieldPrimary", full);
      button("fieldCancel");
      mark("视口 → 联动视口管理器。启用联动，仅打开场输出，三个视口均参与");
      command("linkManager");
      toggle("linkEnabled");
      button("linkNone");
      toggle("linkField");
      button("linkOK");
      button("fieldEdit");
      tab(0);
      primary("T");
      toggle("fieldCommon");
      inventory("three", "fieldPrimary", disp);
      check(qobject_cast<QListWidget *>(get("fieldPrimary"))
                    ->currentItem()
                    ->data(Qt::UserRole) == "P:disp_",
            "removed current");
      verify("filter", 1, 6, 6, 4);
      mark("变形变量和符号变量也只列公共位移。限定单元形心后无匹配，禁用应用和"
           "确定");
      tab(1);
      inventory("deformation", "fieldDeformed", {"disp_"});
      tab(2);
      inventory("symbol", "symbolNames", {"disp_"});
      toggle("symbolFilter");
      select("symbolLocation", 1);
      check(!get("fieldApply")->isEnabled() && !get("fieldOK")->isEnabled() &&
                get("fieldEmpty")->isVisible(),
            "no symbol");
      inventory("centroid", "symbolNames", {});
      select("symbolLocation", 0);
      check(get("fieldApply")->isEnabled(), "symbols recovered");
      mark("返回主变量，关闭筛选并应用 T。两个 Run 温度不同，Push 没有 "
           "T，仍显示位移");
      tab(0);
      toggle("fieldCommon");
      primary("T");
      button("fieldApply");
      verify("temperature", 1, 6, 6, 4, "ttd");
      mark("打开公共项，先试排除视口三再取消。只剩位移，取消场输出不改上次应用"
           "的 T");
      toggle("fieldCommon");
      links("linkPane3", false);
      inventory("cancelLinks", "fieldPrimary", disp);
      button("fieldCancel");
      verify("cancel", 1, 6, 6, 4, "ttd");
      mark("排除 Push 后公共项增加温度。再恢复三视口，温度消失，应用位移");
      command("resultFieldOutput");
      tab(0);
      toggle("fieldCommon");
      links("linkPane3");
      inventory("pair", "fieldPrimary", heat);
      links("linkPane3");
      inventory("again", "fieldPrimary", disp);
      primary("disp_");
      button("fieldOK");
      verify("displacement", 1, 6, 6, 4);
      mark(
          "关闭场输出联动，只把当前视口改为温度。再启用联动并重新应用同一变量");
      links("linkField");
      field("T");
      verify("single", 1, 6, 6, 4, "dtd");
      command("resultFieldOutput");
      tab(0);
      check(!box("fieldCommon")->isEnabled(), "no field link");
      links("linkField");
      check(box("fieldCommon")->isEnabled(), "field re-enabled");
      primary("T");
      button("fieldOK");
      verify("reapply", 1, 6, 6, 4, "ttd");
      mark("结果 → 历史输出。先选本库独有的反力，三作业没有公共历史变量");
      command("resultHistoryAction");
      const QString history = "historyVariables";
      const QStringList shared{"T_mean", "sxx_mean", "ux_right"};
      const auto all =
          shared +
          QStringList{"left_reaction_x", "left_reaction_y", "left_reaction_z"};
      inventory("localHistory", history, all);
      pickXY(history, "left_reaction_x");
      toggle("historyCommon");
      inventory("none", history, {});
      check(!get("historyPlot")->isEnabled() &&
                !get("historySave")->isEnabled() &&
                qobject_cast<QListWidget *>(get(history))
                    ->selectedItems()
                    .empty() &&
                qobject_cast<QLabel *>(get("historyMessage"))
                    ->text()
                    .contains("没有公共"),
            "empty history");
      mark("排除视口三，两个 Run 的交集为平均温度、平均应力和右端位移");
      links("linkPane3");
      inventory("pairHistory", history, shared);
      check(get("historyPlot")->isEnabled() && get("historySave")->isEnabled(),
            "history recovered");
      mark("叠加名称过滤器 "
           "*_mean，留下两项。输入反力模式得空列表，清空后恢复三项");
      button("historyFilterTip");
      wait(1200);
      button("historyTipClose");
      input("historyFilter", "*_mean");
      inventory("means", history, {"T_mean", "sxx_mean"});
      input("historyFilter", "left*");
      inventory("miss", history, {});
      check(!get("historyPlot")->isEnabled(), "empty name filter");
      input("historyFilter", "");
      inventory("cleared", history, shared);
      mark("保留视口联动，单独关闭场输出同步。历史变量仍按两库取交集");
      links("linkField");
      inventory("independent", history, shared);
      check(box("historyCommon")->isEnabled() &&
                box("historyCommon")->isChecked(),
            "independent history");
      mark("临时移走视口一的历史副本，再点另存为。提示来源不可用，未保存任何曲"
           "线");
      pickXY(history, "ux_right");
      auto thermal = dir + "/p0-e05b/history.csv";
      auto offline = thermal + ".offline";
      check(QFile::rename(thermal, offline), "isolate temporary history");
      auto restore = qScopeGuard([&] {
        if (QFile::exists(offline))
          QFile::rename(offline, thermal);
      });
      button("historySave");
      inventory("unavailable", history, {});
      check(!get("historySave")->isEnabled() && cae_xy_->data().isEmpty() &&
                qobject_cast<QLabel *>(get("historyMessage"))
                    ->text()
                    .contains("视口 1"),
            "peer unavailable");
      wait(740);
      mark("用临时表头模拟同名复数列。仅实数与复数类型相同的历史变量进入交集");
      {
        QFile altered(thermal);
        check(altered.open(QIODevice::WriteOnly | QIODevice::NewOnly),
              "temporary data");
        altered.write(
            "time,T_mean,sxx_mean,ux_right.real,ux_right.imag\n0,0,0,0,0\n");
      }
      toggle("historyCommon");
      toggle("historyCommon");
      inventory("complexMismatch", history, {"T_mean", "sxx_mean"});
      check(QFile::remove(thermal) && QFile::rename(offline, thermal) &&
                fileText(thermal) == fileText(docs + "p0-e05b/history.csv"),
            "restore temporary history");
      toggle("historyCommon");
      toggle("historyCommon");
      inventory("online", history, shared);
      mark("恢复历史副本，选择右端位移另存为 Right。按当前 Mechanical "
           "作业回读七个原始样本");
      pickXY(history, "ux_right");
      button("historySave");
      input("xySaveName", "Right");
      button("xySaveOK");
      check(cae_xy_->data().contains("Right"), "saved");
      mark("重新纳入 "
           "Push，公共列表再次为空。取消筛选可见本库六项，再关闭对话框");
      links("linkPane3");
      inventory("noneAgain", history, {});
      toggle("historyCommon");
      inventory("restored", history, all);
      button("historyClose");
      mark("工具 → XY 数据 → 创建 → 历史输出。排除 "
           "Push，按选择顺序多选位移和温度");
      links("linkPane3");
      command("xyCreateAction");
      button("xyContinue");
      toggle("historyCommon");
      inventory("tools", history, shared);
      pickXY(history, "ux_right");
      pickXY(history, "T_mean", true);
      mark("绘制两条临时曲线。检查曲线顺序、七个采样时刻及已经保存的 Right");
      button("historyPlot");
      const auto plots = cae_xy_->plotted();
      check(plots.size() == 2 && get("xyChart")->isVisible(), "two curves");
      QFile readings(dir + "/history.csv");
      check(readings.open(QIODevice::WriteOnly), "history trace");
      QTextStream stream(&readings);
      stream.setRealNumberPrecision(17);
      stream << "curve,variable,time,value\n";
      QStringList curves = {"Right", plots[0], plots[1]};
      for (int i = 0; i < curves.size(); ++i) {
        const auto s = cae_xy_->data().value(curves[i]);
        auto variable = i == 2 ? "T_mean" : "ux_right";
        check(s.points.size() == 7 && s.yLabel.startsWith(variable) &&
                  s.temporary == (i != 0),
              "series " + s.yLabel);
        for (auto p : s.points)
          stream << curves[i] << "," << variable << "," << p.x() << "," << p.y()
                 << "\n";
      }
      stream.flush();
      button("historyClose");
      wait(950);
      mark("MCP "
           "回读当前模型与两个归档作业。交换面板执行只读握手和对象一致性检查");
      verifyJobs();
      check(model_session_.revision() == revision, "model revision");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("E07AA PASS field and history intersections, exclusions, reapply, "
            "plot order, saved samples and MCP");
      qInfo("cae_ui_e07_common_outputs PASS");
      return;
    }

    mark("逐个激活 Push、另一个 Run 和 Thermal，适配窗口。跨模型后检查旧 MCP "
         "会话已失效");
    choose(2);
    verify("push", 2, 6, 6, 4);
    choose(1);
    verify("force", 1, 6, 6, 4);
    choose(0);
    verify("heat", 0, 6, 6, 4);
    mark("视口 → 联动视口管理器。启用联动，关闭视图同步。切到温度，仅两个含 T "
         "的数据库改变");
    command("linkManager");
    toggle("linkEnabled");
    toggle("linkCamera");
    button("linkOK");
    field("T");
    verify("temperature", 0, 6, 6, 4, "ttd");
    mark("选回位移。上一帧从各自末帧退一帧，再分别跳首帧和末帧，检查 7、7、5 "
         "帧");
    field("disp");
    command("playbackPrevAction");
    verify("prev", 0, 5, 5, 3);
    command("playbackFirstAction");
    verify("first", 0, 0, 0, 0);
    command("playbackLastAction");
    verify("last", 0, 6, 6, 4);
    mark("结果 → 步 / 帧。选 Hold 第 1 帧。Mechanical / Run 进入第 2 步，单步 "
         "Push 保留末帧");
    command("resultStepFrameAction");
    auto pick = [&](QString key, int i) {
      auto tree = qobject_cast<QTreeWidget *>(get(key));
      auto row = tree->topLevelItem(i);
      check(row, "tree " + key);
      click(tree->viewport(), tree->visualItemRect(row).center());
    };
    pick("resultSteps", 1);
    pick("resultFrames", 1);
    verify("hold", 0, 3, 3, 4);
    mark("选 Load 第 1 帧。三份结果帧号相同，前两份总时间为 1 秒，Push 为 0.25 "
         "秒");
    pick("resultSteps", 0);
    pick("resultFrames", 1);
    verify("select", 0, 1, 1, 1);
    button("resultFrameClose");
    mark("仅保留帧导航。步 / 帧只改变当前图，下一帧分别从每张图的当前位置前进");
    command("linkManager");
    toggle("linkSelection");
    button("linkOK");
    command("resultStepFrameAction");
    pick("resultSteps", 1);
    pick("resultFrames", 1);
    button("resultFrameClose");
    verify("individual", 0, 3, 1, 1);
    command("playbackNextAction");
    verify("next", 0, 4, 2, 2);
    mark("关闭联动，切到 Mechanical / Run 并选择温度。切回 "
         "Thermal，确认同一模型下的 Push 仍是位移");
    command("linkViewports");
    choose(1);
    field("T");
    choose(0);
    verify("independent", 0, 4, 2, 2, "dtd");
    mark("保存工程并重新打开，核对每个视口的作业编号、变量、帧和真实节点值。再"
         "激活 Push");
    const auto file = dir + "/comparison.gmp.yaml";
    check(save_project(file) && load_project(file), "save and reload");
    wait(1000);
    verify("reopen", 0, 4, 2, 2, "dtd");
    choose(2);
    verify("reactivate", 2, 4, 2, 2, "dtd");
    mark("交换 → MCP 只读自测，确认当前 Mechanical 模型包含 Run 和 Push "
         "两份归档作业");
    verifyJobs();
    module(8);
    QString reason;
    check(start_mcp_bridge(0, &reason), "bridge " + reason);
    auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
    button("caeExchange");
    checkBridge();
    button("caeClose");
    qInfo("E06D PASS three archived fields, model switches, local frame "
          "selection, independent navigation, reopen and MCP");
    qInfo("cae_ui_e06_linked PASS");
    return;
  }
  if (scenario == 17) {
    project_path_ = dir + "/Repeated.gmp.yaml";
    check(save_project(project_path_), "repeat project");
    mark("文件 → 导入 → 模型。三单元同属 All，先指派钢，再指派铜");
    findChild<QAction *>("importModel")->trigger();
    wait(490);
    auto dialog = qobject_cast<QFileDialog *>(get("modelFileDialog"));
    dialog->setDirectory(src);
    input("fileNameEdit", "e07-repeat.inp");
    check(QMetaObject::invokeMethod(dialog, "accept"), "repeat import");
    wait(1000);
    auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
    auto info = report->toPlainText();
    check(info.contains("Bar-All-2") && info.contains("截面重叠 · 3 个单元") &&
              info.indexOf("All → Steel") >= 0 &&
              info.indexOf("All → Steel") < info.indexOf("All → Copper"),
          info);
    select("inpModelE", 2);
    mark("查看源行号、两个截面名和重叠警告，选择 MPa 后导入");
    report->find("Bar-All-2");
    wait(1780);
    button("inpModelOk");
    wait(950);
    auto verify = [&](bool overlap) {
      check(child_count("Sections") == 2 && child_count("Materials") == 2,
            "repeat count");
      auto raw =
          QJsonDocument::fromJson(params("Mesh")["inp_sets"].toByteArray())
              .object();
      check(raw["E:BEAM.ALL"].toArray() == QJsonArray{1, 2, 3} &&
                raw["E:GMP_SHARED_1"] == raw["E:BEAM.ALL"],
            "set retention " + QString::fromUtf8(QJsonDocument(raw).toJson()));
      for (int i = 0; i < 2; ++i) {
        auto mat = find_root_item("Materials")->child(i)->text(0);
        auto block = params("Materials", i)["block"].toString();
        bool winner = mat == (overlap ? "Copper" : "Steel");
        check(winner ? block == "GMP_SHARED_1" : block.isEmpty(),
              "effective " + mat + " " + block);
      }
      int count = 0;
      for (auto issue : collect_workflow_issues())
        if (issue.toMap()["code"] == "CELL_SECTION_OVERLAP")
          ++count;
      check(count == int(overlap), "overlap preflight");
    };
    verify(true);
    module(2);
    mark("截面指派管理器按创建顺序显示两行，黄色区域由最后一条铜指派控制");
    button("sectionManager");
    auto pick = [&](int r, QString status, int col) {
      auto t = qobject_cast<QTableWidget *>(get("assignmentTable"));
      check(t && t->rowCount() == 2 &&
                t->item(r, 0)->text() == "GMP_SHARED_1" &&
                t->item(r, 1)->text() == (r ? "Bar-All-2" : "Bar-All") &&
                t->item(r, 2)->text() == (r ? "Copper" : "Steel") &&
                t->item(r, 3)->text() == status,
            "assignment " + status);
      auto item = t->item(r, col);
      t->scrollToItem(item);
      wait(280);
      click(t->viewport(), t->visualItemRect(item).center());
      wait(940);
    };
    pick(0, "重叠 · 被覆盖", 0);
    pick(1, "重叠 · 生效", 0);
    check(viewer_->is_mesh_entity_preview_visible(3, 1), "same set highlight");
    mark("抑制第二行，三单元切回钢。恢复后铜重新生效");
    pick(1, "重叠 · 生效", 4);
    verify(false);
    pick(0, "已指派", 0);
    pick(1, "已抑制", 4);
    verify(true);
    mark("再次抑制铜，保存重开。核对两条记录、原始集合、材料与预检");
    pick(1, "重叠 · 生效", 4);
    button("managerClose");
    check(save_project(project_path_) && load_project(project_path_),
          "reload same set");
    verify(false);
    module(2);
    button("sectionManager");
    pick(1, "已抑制", 0);
    pick(0, "已指派", 0);
    button("managerClose");
    qInfo("E07H PASS source labels, 3 overlapping elements, suppression, "
          "resume, preflight and reload");
    mark("独立 MCP 读取重开的模型，核对会话、截面对象和版本");
    QString reason;
    check(start_mcp_bridge(0, &reason), "bridge " + reason);
    auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
    module(8);
    button("caeExchange");
    checkBridge();
    button("caeClose");
    qInfo("cae_ui_e07_repeat_section PASS");
    return;
  }
  if (scenario == 16 || scenario == 18 || scenario == 19 || scenario == 20 ||
      scenario == 21 || scenario == 22 || scenario == 23 || scenario == 24 ||
      scenario == 25 || scenario == 26 || scenario == 27 || scenario == 28 ||
      scenario == 29 || scenario == 30 || scenario == 31 || scenario == 32 ||
      scenario == 33 || scenario == 34 || scenario == 35 || scenario == 36 ||
      scenario == 37 || scenario == 38 || scenario == 39 || scenario == 40 ||
      scenario == 41 || scenario == 42 || scenario == 44 || scenario == 45 ||
      scenario == 98 || scenario == 99 || scenario == 100 || scenario == 101 ||
      scenario == 102 || scenario == 103) {
    project_path_ = dir + "/Motion.gmp.yaml";
    check(save_project(project_path_), "displacement project");
    auto importDeck = [&](QString folder, QString file) {
      findChild<QAction *>("importModel")->trigger();
      wait(490);
      auto dialog = qobject_cast<QFileDialog *>(get("modelFileDialog"));
      dialog->setDirectory(folder);
      input("fileNameEdit", file);
      check(QMetaObject::invokeMethod(dialog, "accept"), "select displacement");
      wait(950);
    };
    const bool clipped = scenario == 103;
    const bool perspective = scenario == 102 || clipped;
    const bool mixed = scenario == 101;
    const bool partial = scenario == 100;
    const bool curved = scenario == 99 || partial || mixed || perspective;
    const bool features = scenario == 98 || curved;
    if ((scenario >= 23 && scenario <= 27) || features) {
      const bool hex20 = scenario == 27 || features;
      const bool quadratic = scenario == 26 || hex20;
      if (curved) {
        mark(clipped       ? "导入十二层二次六面体，前层弧边穿过相机平面"
             : perspective ? "导入四层二次六面体，两条弧边和两条斜边"
             : mixed       ? "导入一次与二次六面体，两个实例隔一条窄缝"
             : partial     ? "导入两个实例，左侧一条长边，右侧两条短边"
                           : "导入曲面主体和翼块，两个实例各四个二次六面体");
        importDeck(src, clipped       ? "e04-clipping.inp"
                        : perspective ? "e04-perspective.inp"
                        : mixed       ? "e04-mixed-rims.inp"
                        : partial     ? "e04-partial-rims.inp"
                                      : "e04-curved-fan.inp");
        select("inpModelE", 2);
        button("inpModelOk");
        wait(1120);
        auto grid = viewer_->mesh_grid_;
        check(grid && grid->GetNumberOfPoints() == (clipped       ? 240
                                                    : perspective ? 80
                                                    : mixed       ? 28
                                                    : partial     ? 64
                                                                  : 122),
              "curved import");
        QStringList required{"LEFT.BODY", "RIGHT.BODY"};
        if (clipped) {
          for (int i = 3; i <= 12; ++i)
            required << QString("LAYER%1.BODY").arg(i);
        } else if (perspective)
          required << "CROSSA.BODY" << "CROSSB.BODY";
        else if (!partial && !mixed)
          required << "LEFT.WING" << "RIGHT.WING";
        for (const auto &name : required)
          check(mesh_snapshot_.has_group(name, 3), "missing region " + name);
      } else if (quadratic) {
        mark(hex20
                 ? "导入 e05-c3d20.inp，八个二阶六面体，81 个节点。源模量选 MPa"
                 : "导入 e05-c3d10.inp，六个二阶四面体，27 个节点。源模量选 "
                   "MPa");
        importDeck(src, hex20 ? "e05-c3d20.inp" : "e05-c3d10.inp");
        select("inpModelE", 2);
        button("inpModelOk");
        wait(920);
        auto grid = viewer_->mesh_grid_;
        check(grid && grid->GetNumberOfPoints() == (hex20 ? 81 : 27),
              "quadratic import");
        int cells = 0;
        for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
          auto c = grid->GetCell(i);
          if (c->GetCellDimension() != 3)
            continue;
          ++cells;
          auto quality = grid->GetCellData()->GetArray("Quality");
          check(quality && std::isfinite(quality->GetTuple1(i)),
                "nonfinite quality");
          check(c->GetCellType() ==
                    (hex20 ? VTK_QUADRATIC_HEXAHEDRON : VTK_QUADRATIC_TETRA),
                "quadratic type");
          for (int j = 0; j < c->GetNumberOfEdges(); ++j) {
            auto edge = c->GetEdge(j);
            check(edge->GetNumberOfPoints() == 3, "quadratic edge");
            double a[3], b[3], m[3];
            edge->GetPoints()->GetPoint(0, a);
            edge->GetPoints()->GetPoint(1, b);
            edge->GetPoints()->GetPoint(2, m);
            for (int k = 0; k < 3; ++k)
              check(2 * m[k] == a[k] + b[k], "wrong midside order");
          }
        }
        check(cells == (hex20 ? 8 : 6), "quadratic cell count");
        mark("切换到顶视图并适配窗口。核对中间节点和表面节点的投影");
        button("stageTool_top");
        button("stageTool_fit");
        wait(870);
      } else if (scenario == 25) {
        mark("文件 → 导入模型，打开八单元立方体，源模量选 MPa。核对 27 个节点");
        importDeck(src, "e05-depth.inp");
        select("inpModelE", 2);
        button("inpModelOk");
        wait(920);
        check(viewer_->mesh_grid_ &&
                  viewer_->mesh_grid_->GetNumberOfPoints() == 27,
              "depth grid");
        mark("顶视图 → 适配窗口。顶面 23、中心 14 和底面 5 在屏幕中心重合");
        button("stageTool_top");
        button("stageTool_fit");
        wait(870);
      } else {
        mark("文件 → 导入模型，打开双四面体，源模量选 "
             "MPa。顶端节点没有预建集合");
        importDeck(src, "e05-moment.inp");
        select("inpModelE", 2);
        button("inpModelOk");
        wait(930);
        auto groups = mesh_snapshot_.group_names(0);
        check(groups == QStringList{"BASE"} && !child_count("Loads"),
              "node fixture " + groups.join(","));
        mark("分析步管理器 → 启用连续求解，四个静力步依次传递同一载荷");
        module(6);
        button("caeSteps");
        auto join = get("caeJoin");
        click(join, {9, join->height() / 2});
        button("caeClose");
      }
      auto setView = [&] {
        auto renderer = viewer_->renderer_;
        auto camera = renderer->GetActiveCamera();
        if (perspective) {
          camera->ParallelProjectionOff();
          camera->SetPosition(0, 0, 6);
          camera->SetFocalPoint(0, 0, 0);
          camera->SetViewUp(0, 1, 0);
          camera->SetViewAngle(36);
          renderer->ResetCameraClippingRange();
        } else
          camera->ParallelProjectionOn();
        viewer_->render_window_->Render();
      };
      auto topPoint = [&](double x, double y) {
        auto r = viewer_->renderer_;
        auto view = viewer_->vtk_widget_;
        r->SetWorldPoint(x, y, 2, 1);
        r->WorldToDisplay();
        auto pt = r->GetDisplayPoint();
        auto sz = r->GetSize();
        return QPoint(qRound(pt[0] * view->width() / sz[0]),
                      qRound((sz[1] - 1 - pt[1]) * view->height() / sz[1]));
      };
      auto limit = [&](QString key, double value) {
        auto spin = qobject_cast<QDoubleSpinBox *>(get(key));
        check(spin->minimum() == 0 && spin->maximum() == 90, "pick range");
        spin->setValue(value);
        wait(540);
      };
      auto clipRange = [&](double front, double rear) {
        viewer_->renderer_->GetActiveCamera()->SetClippingRange(front, rear);
        viewer_->render_window_->Render();
        wait(500);
      };
      auto stackPoint = [&] { return topPoint(.53125, -.5); };
      if (features) {
        mark(clipped       ? "切换透视视图，用裁剪面限定可选范围"
             : perspective ? "切换透视相机，观察两条投影重合的弧边"
             : mixed       ? "网格验证，顶视图检查前后两层特征边"
             : partial     ? "顶视图，检查两采样点之间的最大转角"
             : curved      ? "顶视图，检查中点相切的曲面接缝"
                           : "网格验证 → 单元面，按角度选择顶层四个单元");
        module(9);
        button("stageTool_top");
        button("stageTool_fit");
        if (curved) {
          setView();
        }
        button("meshVerify");
        auto tested = [&](const QStringList &expected) {
          auto text = qobject_cast<QLabel *>(get("verifyPrompt"))->text();
          auto highlighted =
              viewer_->property("verifyHighlighted").toStringList();
          highlighted.sort();
          check(
              text.contains(QString("已选择 %1 个单元").arg(expected.size())) &&
                  highlighted == expected,
              "selection " + text + " IDs " + highlighted.join(","));
          wait(680);
        };
        select("verifyScope", 4);
        select("verifyPickMethod", 1);
        if (clipped) {
          auto view = viewer_->vtk_widget_;
          auto hint = [&] {
            return qobject_cast<QLabel *>(get("verifyEdgeHint"))->text();
          };
          mark("仅显示深度三到五，点选中间可见的弧段");
          select("verifyScope", 5);
          select("verifyPickMethod", 1);
          limit("verifyPickAngle", 5);
          clipRange(3, 5);
          click(view, stackPoint());
          tested({"1"});
          mark("关闭最近优先，放宽裁剪范围，交点出现十二项");
          button("verifyClosest");
          clipRange(1, 32);
          click(view, stackPoint());
          check(hint().contains("1 / 12") && hint().contains("节点 6 7 14"),
                "front " + hint());
          mark("上一项绕回最深层，核对节点编号");
          button("verifyPrevious");
          check(hint().contains("12 / 12") &&
                    hint().contains("节点 226 227 234"),
                "last " + hint());
          mark("下一项回到首层，再反选末层确认单元十二");
          button("verifyNext");
          check(hint().contains("1 / 12"), "wrap " + hint());
          button("verifyPrevious");
          button("verifyAccept");
          tested({"12"});
          mark("只看深度七点五到十四点五，交点剩四项");
          clipRange(7.5, 14.5);
          click(view, stackPoint());
          check(hint().contains("1 / 4") && hint().contains("节点 26 27 34"),
                "short " + hint());
          mark("反向轮选，确认裁剪范围内最后一个单元");
          button("verifyPrevious");
          check(hint().contains("4 / 4") && hint().contains("节点 86 87 94"),
                "fourth " + hint());
          button("verifyAccept");
          tested({"5"});
          button("verifyCancel");
          qInfo() << "E04AB PASS clipping crossing eye, 12 and 4 candidates, "
                     "element IDs 1 12 5";
        } else if (perspective) {
          auto view = viewer_->vtk_widget_;
          auto arc = [&] { return topPoint(.90625, .5); };
          auto crossing = [&] { return topPoint(.90625, -.5); };
          auto hint = [&] {
            return qobject_cast<QLabel *>(get("verifyEdgeHint"))->text();
          };
          mark("按特征边，最近优先点弧线四分之三处");
          select("verifyScope", 5);
          select("verifyPickMethod", 1);
          limit("verifyPickAngle", 20);
          check(!viewer_->renderer_->GetActiveCamera()->GetParallelProjection(),
                "perspective expected");
          click(view, arc());
          tested({"1"});
          mark("关闭最近优先，同一条投影弧线命中两层");
          button("verifyClosest");
          click(view, arc());
          check(hint().contains("1 / 2") && hint().contains("节点 6 7 14"),
                "front " + hint());
          mark("切换后层弧边，选中单元二");
          button("verifyNext");
          check(hint().contains("2 / 2") && hint().contains("节点 26 27 34"),
                "rear " + hint());
          button("verifyAccept");
          tested({"2"});
          mark("转到下方交点，两条弧边和两条斜边共四项");
          click(view, crossing());
          check(hint().contains("1 / 4") && hint().contains("节点 6 7 14"),
                "crossing " + hint());
          mark("轮选至第一条斜边，核对第三层节点");
          button("verifyNext");
          button("verifyNext");
          check(hint().contains("3 / 4") && hint().contains("节点 46 47 54"),
                "diagonal " + hint());
          mark("确认最深的第二条斜边，只高亮单元四");
          button("verifyNext");
          check(hint().contains("4 / 4") && hint().contains("节点 66 67 74"),
                "last " + hint());
          button("verifyAccept");
          tested({"4"});
          mark("放大透视视图，再点弧边确认前层");
          viewer_->renderer_->GetActiveCamera()->Zoom(1.24);
          viewer_->render_window_->Render();
          click(view, arc());
          check(hint().contains("1 / 2"), "zoom " + hint());
          button("verifyAccept");
          tested({"1"});
          button("verifyCancel");
          qInfo() << "E04AA PASS perspective two curves, four crossings, "
                     "element IDs 1 2 4 and zoom";
        } else if (mixed) {
          auto view = viewer_->vtk_widget_;
          auto pos = [&] { return topPoint(.99, .5); };
          auto prompt = [&] {
            return qobject_cast<QLabel *>(get("verifyPrompt"))->text();
          };
          mark("按特征边点窄缝，最近优先下不猜测同深度的实例");
          select("verifyScope", 5);
          select("verifyPickMethod", 1);
          limit("verifyPickAngle", 20);
          click(view, pos());
          check(
              prompt().contains("最近优先") &&
                  viewer_->property("verifyHighlighted").toStringList().empty(),
              "ambiguous " + prompt());
          mark("关闭最近优先，悬停预览四条候选边");
          button("verifyClosest");
          auto send = [&](QEvent::Type type, Qt::MouseButton b) {
            auto pt = pos();
            QMouseEvent e(type, pt, view->mapToGlobal(pt), b,
                          type == QEvent::MouseButtonPress ? b : Qt::NoButton,
                          Qt::NoModifier);
            QApplication::sendEvent(view, &e);
            wait(400);
          };
          send(QEvent::MouseMove, Qt::NoButton);
          auto hint = [&] {
            return qobject_cast<QLabel *>(get("verifyEdgeHint"))->text();
          };
          check(hint().contains("4 个候选"), "hover " + hint());
          mark("点选后逐条预览，从左侧单元切换到右侧单元");
          click(view, pos());
          check(hint().contains("单元 1 ") && hint().contains("节点 6 7") &&
                    hint().contains("1 / 4"),
                "first " + hint());
          button("verifyNext");
          check(hint().contains("单元 2 ") &&
                    hint().contains("节点 13 16 24") &&
                    hint().contains("2 / 4"),
                "second " + hint());
          mark("上一个回到左侧，确定后只选中单元一");
          button("verifyPrevious");
          button("verifyAccept");
          tested({"1"});
          mark("再次打开候选，按退出键保留已选单元");
          click(view, pos());
          button("verifyNext");
          QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
          QApplication::sendEvent(view, &esc);
          check(prompt().contains("保留") &&
                    viewer_->property("verifyHighlighted").toStringList() ==
                        QStringList{"1"},
                "escape " + prompt());
          wait(930);
          mark("切换至第二条边，中键只确认当前候选");
          click(view, pos());
          button("verifyNext");
          send(QEvent::MouseButtonPress, Qt::MiddleButton);
          send(QEvent::MouseButtonRelease, Qt::MiddleButton);
          tested({"2"});
          mark("改成九十度，清除候选并保留原选择");
          click(view, pos());
          limit("verifyPickAngle", 90);
          check(!view->findChild<QLabel *>("verifyEdgeHint")->isVisible(),
                "stale hint");
          click(view, pos());
          check(prompt().contains("未命中") &&
                    viewer_->property("verifyHighlighted").toStringList() ==
                        QStringList{"2"},
                "angle reset " + prompt());
          wait(750);
          button("verifyCancel");
          qInfo() << "E04Z PASS near tie, hover 4, cycle 1 2, escape, middle "
                     "and threshold reset";
        } else if (partial) {
          mark("按角度二十六点四度，停在第一块顶面");
          limit("verifyPickAngle", 26.4);
          click(viewer_->vtk_widget_, topPoint(.45, .75));
          tested({"1"});
          mark("提高到二十六点六度，跨过峰值");
          limit("verifyPickAngle", 26.6);
          click(viewer_->vtk_widget_, topPoint(.45, .75));
          tested({"1", "2"});
          mark("改按特征边，二十六点四度命中接缝");
          select("verifyScope", 5);
          select("verifyPickMethod", 1);
          limit("verifyPickAngle", 26.4);
          click(viewer_->vtk_widget_, topPoint(.99, .88));
          tested({"1", "2"});
          auto unchanged = [&](QString warning) {
            auto text = qobject_cast<QLabel *>(get("verifyPrompt"))->text();
            auto ids = viewer_->property("verifyHighlighted").toStringList();
            ids.sort();
            check(text.contains(warning) && ids == QStringList{"1", "2"},
                  "selection changed " + text);
            wait(850);
          };
          mark("二十六点六度不命中，保留原选择");
          limit("verifyPickAngle", 26.6);
          click(viewer_->vtk_widget_, topPoint(.99, .88));
          unchanged("未命中");
          mark("从长边点击重合段，保留原选择");
          click(viewer_->vtk_widget_, topPoint(1.98, .72));
          unchanged("重合边");
          mark("从第二条短边点击，同样提示重合");
          click(viewer_->vtk_widget_, topPoint(2.02, 1.56));
          unchanged("重合边");
          mark("点长边未重合的部分，单独选中二号单元");
          click(viewer_->vtk_widget_, topPoint(1.98, .22));
          tested({"2"});
          button("verifyCancel");
          qInfo() << "E04Y PASS 26.4/26.6 faces and ridge, partial overlap "
                     "from both sides, exposed rim";
        } else if (curved) {
          mark("按角度十四度，中点相切仍在端部折起处停止");
          limit("verifyPickAngle", 14);
          click(viewer_->vtk_widget_, topPoint(.45, .75));
          tested({"1"});
          mark("角度加零点一度，扩展到左侧三个主体单元");
          limit("verifyPickAngle", 14.1);
          click(viewer_->vtk_widget_, topPoint(.45, .75));
          tested({"1", "2", "3"});
          mark("同一接缝改按特征边，十四度选中两侧单元");
          select("verifyScope", 5);
          select("verifyPickMethod", 1);
          limit("verifyPickAngle", 14);
          click(viewer_->vtk_widget_, topPoint(.99, 1));
          tested({"1", "2"});
          mark("十四点一度不命中，原选择保留");
          limit("verifyPickAngle", 14.1);
          click(viewer_->vtk_widget_, topPoint(.99, 1));
          auto prompt = [&] {
            return qobject_cast<QLabel *>(get("verifyPrompt"))->text();
          };
          check(prompt().contains("未命中") &&
                    viewer_->property("verifyHighlighted")
                            .toStringList()
                            .size() == 2,
                "fold exclusion " + prompt());
          wait(900);
          mark("点两实例的重合边，保留上次选择");
          click(viewer_->vtk_widget_, topPoint(2.98, .45));
          check(prompt().contains("重合边") &&
                    viewer_->property("verifyHighlighted")
                            .toStringList()
                            .size() == 2,
                "overlap " + prompt());
          wait(800);
          mark("点主体与翼块的四面共边，提示改选相邻面");
          click(viewer_->vtk_widget_, topPoint(1.5, 1.98));
          check(prompt().contains("两个以上") &&
                    viewer_->property("verifyHighlighted")
                            .toStringList()
                            .size() == 2,
                "nonmanifold " + prompt());
          wait(1200);
          button("verifyCancel");
          qInfo() << "E04X PASS at 14 and 14.1 deg, surface IDs 1 then 1 2 3, "
                     "feature 1 2, nonmanifold stop";
        } else {
          limit("verifyPickAngle", 20);
          click(viewer_->vtk_widget_, topPoint(.43, .25));
          tested({"5", "6", "7", "8"});
          mark("单元边 → 按特征边，排除内部接缝");
          select("verifyScope", 5);
          select("verifyPickMethod", 1);
          click(viewer_->vtk_widget_, topPoint(.5, .99));
          auto miss = [&] {
            check(qobject_cast<QLabel *>(get("verifyPrompt"))
                      ->text()
                      .contains("未命中"),
                  "not feature");
          };
          miss();
          mark("设为九十度，直角棱不满足大于条件");
          limit("verifyPickAngle", 90);
          click(viewer_->vtk_widget_, topPoint(.45, .04));
          miss();
          mark("改为二十度，沿直棱只检查两个单元");
          limit("verifyPickAngle", 20);
          click(viewer_->vtk_widget_, topPoint(.45, .04));
          tested({"5", "6"});
          auto v = viewer_->vtk_widget_;
          auto pt = v->rect().center();
          for (auto t :
               {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent e(t, pt, v->mapToGlobal(pt), Qt::MiddleButton,
                          t == QEvent::MouseButtonPress ? Qt::MiddleButton
                                                        : Qt::NoButton,
                          Qt::NoModifier);
            QApplication::sendEvent(v, &e);
          }
          wait(850);
          button("verifyHighlight");
          auto summary = get("verifySummary");
          check(summary->property("tested").toInt() == 2 &&
                    summary->property("errors").toInt() == 0,
                "feature audit");
          wait(920);
          button("verifyDismiss");
          qInfo() << "E04W PASS top four elements, seam and 90 excluded, two "
                     "ridge elements";
        }
      }
      const auto groups = mesh_snapshot_.group_names(0);
      module(8);
      button("caeLoads");
      auto createForce = [&] {
        button("caeNew");
        input("caeName", "TipPair");
        select("caeStep", 0);
        select("caeKind", 7);
        button("caeContinue");
      };
      mark("载荷管理器 → 创建集中力 TipPair，选 Push 步。空选时中键不能完成");
      createForce();
      auto view = viewer_->vtk_widget_;
      auto field = [&] {
        return qobject_cast<QLineEdit *>(get("caeFirstNode"))->text();
      };
      auto message = [&] {
        return qobject_cast<QLabel *>(get("caeMessage"))->text();
      };
      auto event = [&](QEvent::Type t, QPoint pos, Qt::MouseButton btn,
                       Qt::KeyboardModifiers mods) {
        auto global = view->mapToGlobal(pos);
        pointer = mapFromGlobal(global);
        QMouseEvent e(
            t, pos, global, t == QEvent::MouseMove ? Qt::NoButton : btn,
            t == QEvent::MouseButtonRelease ? Qt::NoButton : btn, mods);
        QApplication::sendEvent(view, &e);
      };
      auto pick = [&](QPoint pos, Qt::KeyboardModifiers mods = Qt::NoModifier,
                      Qt::MouseButton btn = Qt::LeftButton) {
        event(QEvent::MouseButtonPress, pos, btn, mods);
        event(QEvent::MouseButtonRelease, pos, btn, mods);
        wait(680);
      };
      auto done = [&] {
        pick(view->rect().center(), Qt::NoModifier, Qt::MiddleButton);
      };
      auto project = [&](double y) {
        auto r = viewer_->renderer_;
        r->SetWorldPoint(0, y, 1, 1);
        r->WorldToDisplay();
        auto p = r->GetDisplayPoint();
        auto size = r->GetSize();
        QPoint pt(qRound(p[0] * view->width() / size[0]),
                  qRound((size[1] - 1 - p[1]) * view->height() / size[1]));
        check(view->rect().contains(pt), "tip projection");
        return pt;
      };
      done();
      check(message().contains("节点") && field().isEmpty(),
            "empty selection " + message());
      if (scenario == 25 || quadratic) {
        auto center = view->rect().center();
        auto closest = qobject_cast<QAbstractButton *>(get("loadNodeClosest"));
        auto scope = qobject_cast<QComboBox *>(get("loadNodeLocation"));
        check(closest->isChecked() && scope->currentIndex() == 0,
              "location defaults");
        auto expect = [&](QString ids) {
          check(field() == ids,
                "expected " + ids + " got " + field() + " " + message());
        };
        if (curved) {
          auto region = qobject_cast<QComboBox *>(get("caeRegion"));
          auto choose = [&](QString name) {
            int index = region->findText(name);
            check(index >= 0, "region " + name);
            select("caeRegion", index);
          };
          check(region->currentText() == "全部实体",
                "region default " + region->currentText());
          setView();
          QString rim;
          if (clipped) {
            auto hint = [&] {
              return qobject_cast<QLabel *>(get("loadEdgeHint"))->text();
            };
            mark("集中力点选可见弧段，保留原边三个节点");
            select("loadPickMethod", 2);
            limit("loadPickAngle", 5);
            clipRange(3, 5);
            pick(stackPoint());
            expect("6 7 14");
            mark("点击近裁剪面外的弧线，原选集不变");
            pick(topPoint(1.25, 0));
            check(message().contains("未命中"), "near " + message());
            expect("6 7 14");
            mark("点击远裁剪面外的弧线，原选集不变");
            pick(topPoint(1. / 6, -2. / 3));
            check(message().contains("未命中"), "far " + message());
            expect("6 7 14");
            mark("放宽范围，关闭最近优先，反向切到第十二层");
            button("loadNodeClosest");
            clipRange(1, 32);
            pick(stackPoint());
            button("loadNodePrevious");
            check(hint().contains("LAYER12.BODY") && hint().contains("12 / 12"),
                  "last " + hint());
            button("loadNodeAccept");
            expect("226 227 234");
            mark("只看四层，中键确认最前面的右侧实例");
            clipRange(7.5, 14.5);
            pick(stackPoint());
            check(hint().contains("RIGHT.BODY") && hint().contains("1 / 4"),
                  "near " + hint());
            done();
            expect("26 27 34");
            mark("限定右侧实例，重新拾取真实节点");
            choose("RIGHT.BODY");
            expect("");
            clipRange(7.5, 8.5);
            pick(stackPoint());
            rim = "26 27 34";
          } else if (perspective) {
            auto arc = [&] { return topPoint(.90625, .5); };
            auto cross = [&] { return topPoint(.90625, -.5); };
            auto hint = [&] {
              return qobject_cast<QLabel *>(get("loadEdgeHint"))->text();
            };
            mark("集中力沿真实弧边取点，最近优先只取前层");
            select("loadPickMethod", 2);
            limit("loadPickAngle", 20);
            pick(arc());
            expect("6 7 14");
            mark("关闭最近优先，选择后层三个节点");
            button("loadNodeClosest");
            pick(arc());
            button("loadNodeNext");
            check(hint().contains("RIGHT.BODY") && hint().contains("2 / 2"),
                  "back " + hint());
            done();
            expect("26 27 34");
            mark("在四重交点反向切到最深处，确认第二条斜边");
            pick(cross());
            button("loadNodePrevious");
            check(hint().contains("CROSSB.BODY") && hint().contains("4 / 4"),
                  "four " + hint());
            button("loadNodeAccept");
            expect("66 67 74");
            mark("切回第三层斜边，中键确认三个节点");
            pick(cross());
            button("loadNodePrevious");
            button("loadNodePrevious");
            check(hint().contains("CROSSA.BODY") && hint().contains("3 / 4"),
                  "three " + hint());
            done();
            expect("46 47 54");
            mark("限定右侧实例，点击旧折线位置应未命中");
            choose("RIGHT.BODY");
            expect("");
            pick(topPoint(.6875, .5));
            expect("");
            check(message().contains("未命中"), "chord " + message());
            mark("点后层弧线，只保留两个端点和真实中点");
            pick(arc());
            rim = "26 27 34";
            expect(rim);
            select("loadPickMethod", 0);
            check(viewer_->actor_->GetVisibility(),
                  "mesh not restored after edge mode");
            select("loadPickMethod", 2);
            check(!viewer_->actor_->GetVisibility(),
                  "curved display not restored");
          } else if (mixed) {
            auto spot = [&] { return topPoint(.99, .5); };
            mark("集中力按特征边点窄缝，检查同深度提示");
            select("loadPickMethod", 2);
            limit("loadPickAngle", 20);
            pick(spot());
            expect("");
            check(message().contains("最近优先"), "load tie " + message());
            mark("关闭最近优先，选择左侧一次边的两个端点");
            button("loadNodeClosest");
            pick(spot());
            auto hint = [&] {
              return qobject_cast<QLabel *>(get("loadEdgeHint"))->text();
            };
            check(hint().contains("LEFT.BODY") && hint().contains("1 / 4"),
                  "left " + hint());
            button("loadNodeAccept");
            expect("6 7");
            mark("切换到右侧后取消，左侧两个节点不变");
            pick(spot());
            button("loadNodeNext");
            check(hint().contains("RIGHT.BODY") &&
                      hint().contains("节点 13 16 24"),
                  "right " + hint());
            button("loadNodeCancel");
            expect("6 7");
            mark("向前循环到背面，确认左侧底边");
            pick(spot());
            button("loadNodePrevious");
            check(hint().contains("4 / 4") && hint().contains("节点 2 3") &&
                      hint().contains("LEFT.BODY"),
                  "rear " + hint());
            done();
            expect("2 3");
            mark("切换到右侧二次边，确认包含中间节点");
            pick(spot());
            button("loadNodeNext");
            done();
            expect("13 16 24");
            mark("按住 Shift 追加左侧前缘，核对五个编号");
            pick(spot(), Qt::ShiftModifier);
            button("loadNodeAccept");
            expect("6 7 13 16 24");
            mark("按住 Ctrl 移除左侧，保留右侧三点");
            pick(spot(), Qt::ControlModifier);
            button("loadNodeAccept");
            rim = "13 16 24";
          } else if (partial) {
            mark("全部实体，点重合段内的左侧中点");
            select("loadPickMethod", 2);
            limit("loadPickAngle", 26.4);
            pick(topPoint(2, 1));
            expect("");
            check(message().contains("重合边"), "overlap node " + message());
            mark("点两节点之间的重合边段，仍需指定区域");
            pick(topPoint(1.99, .68));
            expect("");
            check(message().contains("重合边"), "overlap segment " + message());
            mark("指定左侧主体，长边选出三个节点");
            choose("LEFT.BODY");
            pick(topPoint(2, 1));
            expect("23 24 29");
            mark("切换右侧主体，清除左侧旧编号");
            choose("RIGHT.BODY");
            expect("");
            mark("点击右侧短边中点，扩展到两段五个节点");
            pick(topPoint(2, .875));
            rim = "37 40 48 56 62";
          } else {
            mark("全部实体，点击两实例的同坐标边中点");
            select("loadPickMethod", 2);
            limit("loadPickAngle", 14);
            pick(topPoint(3, 1));
            expect("");
            check(message().contains("同位置"), "coincident " + message());
            wait(920);
            mark("点重合边段，提示先指定区域");
            pick(topPoint(2.98, .45));
            expect("");
            check(message().contains("重合边"), "overlap " + message());
            wait(700);
            mark("关闭最近优先，候选提示标明实例与区域");
            button("loadNodeClosest");
            pick(topPoint(3, 1));
            auto candidate = [&] {
              return qobject_cast<QLabel *>(get("loadNodeHint"))->text();
            };
            auto first = candidate();
            button("loadNodeNext");
            auto second = candidate();
            check((first.contains("LEFT.BODY") &&
                   second.contains("RIGHT.BODY")) ||
                      (first.contains("RIGHT.BODY") &&
                       second.contains("LEFT.BODY")),
                  "depth tie " + first + " / " + second);
            button("loadNodeAccept");
            expect(second.contains("LEFT.BODY") ? "35 36 41" : "96 97 102");
            button("loadNodeClosest");
            mark("指定左侧主体，只选左实例的三点曲边");
            choose("LEFT.BODY");
            pick(topPoint(3, 1));
            expect("35 36 41");
            wait(800);
            mark("同一位置切到右侧主体，改为右实例三个编号");
            choose("RIGHT.BODY");
            expect("");
            pick(topPoint(3, 1));
            expect("96 97 102");
            wait(850);
            mark("选左主体，沿四面共边只取主体一侧");
            choose("LEFT.BODY");
            pick(topPoint(1.5, 2));
            expect("7 24 30 36 42");
            wait(800);
            mark("改选左翼块，同一共边在两个端点停止");
            choose("LEFT.WING");
            expect("");
            button("loadNodeClosest");
            pick(topPoint(1.5, 2));
            button("loadNodeNext");
            button("loadNodeAccept");
            expect("7 24 30");
            button("loadNodeClosest");
            mark("回到左主体，十四度只取平面八个节点");
            choose("LEFT.BODY");
            select("loadPickMethod", 1);
            pick(topPoint(.5, 0));
            expect("5 6 7 8 13 14 15 16");
            mark("提高到十四点一度，选中三块顶面十八个节点");
            limit("loadPickAngle", 14.1);
            pick(topPoint(.5, 0));
            expect("5 6 7 8 13 14 15 16 23 24 28 29 30 35 36 40 41 42");
            mark("按特征边选折线，保留七个受力节点");
            select("loadPickMethod", 2);
            pick(topPoint(1.5, 0));
            rim = "5 6 13 23 28 35 40";
          }
          expect(rim);
          done();
          mark(perspective ? "后层每点负八牛，合计负二十四牛"
               : mixed     ? "每点负八牛，右侧合计负二十四牛"
               : partial   ? "五个节点每点负八牛，合计负四十牛"
                           : "每点沿第三方向施加负八牛，合计负五十六牛");
          select("caeAmplitude", 0);
          input("caeValue", "-8");
          button("caeOK");
          button("caeClose");
          auto verify = [&] {
            auto loads = MooseInputGenerator::generate(generator_input());
            auto targets = params("Loads")["node_targets"].toMap();
            auto labels = rim.split(' ');
            const QString regionName =
                (perspective || mixed || partial) ? "RIGHT.BODY" : "LEFT.BODY";
            check(loads.errors.empty() && targets.size() == labels.size() &&
                      loads.loads.count("type = ConstantPointSource") ==
                          labels.size() &&
                      loads.loads.count("value = -8") == labels.size(),
                  "point sources " + loads.errors.join(",") + loads.loads);
            const QStringList positions =
                clipped
                    ? QStringList{"1.0625 -2 -2", "1.0625 2 -2", "1.0625 0 -2"}
                : perspective
                    ? QStringList{"0.375 -1.5 0", "0.375 1.5 0", "1.6875 0 0"}
                : mixed   ? QStringList{"1.00390625 0 1.5", "1.00390625 2 1.5",
                                        "1.00390625 1 1.5"}
                : partial ? QStringList{"2 0.5 2.445068359375",
                                        "2 1.25 2.445068359375", "2 0.875 2.5",
                                        "2 1.75 2.200927734375",
                                        "2 1.5 2.347412109375"}
                          : QStringList{"0 0 2",      "1 0 2",       "0.5 0 2",
                                        "2 0 2.25",   "1.5 0 2.125", "3 0 2.5",
                                        "2.5 0 2.375"};
            check(labels.size() == positions.size(), "rim count");
            int i = 0;
            for (const auto &pos : positions) {
              auto info = targets[labels.at(i++)].toMap();
              check(info["block"] == regionName && info["point"] == pos &&
                        loads.loads.contains("point = '" + pos + "'"),
                    "point " + pos + " got " + info["point"].toString());
            }
            return loads.loads;
          };
          auto before = verify();
          mark(perspective ? "保存重开，核对后层实例和三个节点"
               : mixed     ? "重开工程复核全部实体下的三点归属"
               : partial   ? "保存重开，核对右侧主体和五个节点"
                           : "保存重开，核对区域和七个节点编号");
          check(save_project(project_path_) && load_project(project_path_) &&
                    before == verify(),
                "curved reload");
          module(8);
          button("caeLoads");
          cell(0, 3);
          button("caeEdit");
          expect(rim);
          check(qobject_cast<QComboBox *>(get("caeRegion"))->currentText() ==
                    (mixed                      ? "全部实体"
                     : (partial || perspective) ? "RIGHT.BODY"
                                                : "LEFT.BODY"),
                "reload region");
          wait(980);
          button("caeCancel");
          button("caeClose");
          if (clipped)
            qInfo() << "E04AB PASS near and far excluded, 6 7 14 vs 226 227 "
                       "234, RIGHT.BODY 26 27 34 -24 N and reload";
          else if (perspective)
            qInfo()
                << "E04AA PASS nodes 6 7 14 vs 26 27 34, crossings 66 67 74 vs "
                   "46 47 54, old chord excluded, RIGHT.BODY -24 N and reload";
          else if (mixed)
            qInfo() << "E04Z PASS front 6 7, rear 2 3, RIGHT.BODY 13 16 24, "
                       "modifiers, -24 N and reload";
          else if (partial)
            qInfo() << "E04Y PASS blocked node and segment, 23 24 29 vs 37 40 "
                       "48 56 62, RIGHT.BODY -40 N and reload";
          else
            qInfo() << "E04X PASS coincident labels 35 36 41 vs 96 97 102, "
                       "branch, 8 "
                       "and 18 nodes, LEFT.BODY, 7 points -56 N and reload";
          mark("交换 → MCP 只读自测，核对重开的工程");
          QString reason;
          check(start_mcp_bridge(0, &reason), "bridge " + reason);
          auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
          button("caeExchange");
          checkBridge();
          button("caeClose");
          qInfo("%s", clipped       ? "cae_ui_e04_clipping PASS"
                      : perspective ? "cae_ui_e04_perspective PASS"
                      : mixed       ? "cae_ui_e04_mixed_rims PASS"
                      : partial     ? "cae_ui_e04_partial_rims PASS"
                                    : "cae_ui_e04_curved_fan PASS");
          return;
        }
        if (features) {
          mark("按角度点顶面中心，核对二十一个表面节点");
          select("loadPickMethod", 1);
          limit("loadPickAngle", 20);
          pick(topPoint(1, 1));
          expect(
              "19 20 21 22 23 24 25 26 27 30 63 64 65 69 70 71 74 75 76 79 80");
          mark("切到按特征边，点边中点，保留五个节点");
          select("loadPickMethod", 2);
          pick(topPoint(.5, 0));
          const QString rim = "19 20 21 63 69";
          expect(rim);
          mark("直接点对边的边段，再点原边，核对两组编号");
          pick(topPoint(.25, 1.99));
          expect("25 26 27 75 80");
          pick(topPoint(.25, .01));
          expect(rim);
          mark("点顶面中心和交叉顶点，原选区不变");
          pick(topPoint(1, 1));
          expect(rim);
          check(message().contains("特征边"), "feature miss");
          pick(topPoint(0, 0));
          expect(rim);
          wait(630);
          mark("改角度并按 Shift 加选对边，Ctrl 整条移除");
          limit("loadPickAngle", 35);
          pick(topPoint(1, 2), Qt::ShiftModifier);
          expect("19 20 21 25 26 27 63 69 75 80");
          pick(topPoint(1, 2), Qt::ControlModifier);
          expect(rim);
          mark("平行投影下关闭最近优先，确认重叠候选再扩选");
          // A perspective view separates the off-axis back edge in screen
          // space. Use an orthographic camera to force a real depth tie.
          auto camera = viewer_->renderer_->GetActiveCamera();
          const auto wasParallel = camera->GetParallelProjection();
          camera->ParallelProjectionOn();
          viewer_->render_window_->Render();
          wait(700);
          button("loadNodeClosest");
          pick(topPoint(.5, 2));
          button("loadNodeAccept");
          expect("25 26 27 75 80");
          button("loadNodeClosest");
          camera->SetParallelProjection(wasParallel);
          viewer_->render_window_->Render();
          pick(topPoint(.5, 0));
          expect(rim);
          mark("切回逐个，移除并补回一个边中点");
          select("loadPickMethod", 0);
          pick(topPoint(.5, 0), Qt::ControlModifier);
          expect("19 20 21 69");
          pick(topPoint(.5, 0), Qt::ShiftModifier);
          expect(rim);
          done();
          mark("五个节点分别施加负八牛，检查生成的五个点源");
          select("caeAmplitude", 0);
          input("caeValue", "-8");
          button("caeOK");
          button("caeClose");
          auto checkForces = [&] {
            auto loads = MooseInputGenerator::generate(generator_input());
            auto targets = params("Loads")["node_targets"].toMap();
            const auto tags = rim.split(' ');
            check(loads.errors.empty() && targets.size() == 5 &&
                      loads.loads.count("type = ConstantPointSource") == 5 &&
                      loads.loads.count("value = -8") == 5,
                  "point sources " + loads.errors.join(",") + loads.loads);
            int i = 0;
            for (auto x : {"0", "1", "2", "0.5", "1.5"}) {
              auto pos = QString(x) + " 0 2";
              check(targets[tags[i++]].toMap()["point"] == pos &&
                        loads.loads.contains("point = '" + pos + "'"),
                    "point " + pos);
            }
            return loads.loads;
          };
          auto before = checkForces();
          mark("保存后重开，编辑载荷核对节点编号");
          check(save_project(project_path_) && load_project(project_path_) &&
                    before == checkForces(),
                "reload feature nodes");
          module(8);
          button("caeLoads");
          cell(0, 3);
          button("caeEdit");
          expect(rim);
          wait(890);
          button("caeCancel");
          button("caeClose");
          qInfo() << "E04W PASS 21 face nodes, 5 ridge nodes" << rim
                  << "CF3 -8 each, reload";
          mark("交换 → MCP 只读自测，核对重开的工程");
          QString reason;
          check(start_mcp_bridge(0, &reason), "bridge " + reason);
          auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
          button("caeExchange");
          checkBridge();
          button("caeClose");
          qInfo("cae_ui_e04_feature_edges PASS");
          return;
        }
        auto drag = [&] {
          event(QEvent::MouseButtonPress, center - QPoint(18, 18),
                Qt::LeftButton, {});
          event(QEvent::MouseMove, center + QPoint(18, 18), Qt::LeftButton, {});
          wait(820);
          event(QEvent::MouseButtonRelease, center + QPoint(18, 18),
                Qt::LeftButton, {});
          wait(620);
        };
        auto hover = [&] {
          event(QEvent::MouseMove, center, Qt::NoButton, {});
          wait(650);
          return qobject_cast<QLabel *>(get("loadNodeHint"))->text();
        };
        if (quadratic) {
          auto fullBox = [&](int mode, int count) {
            select("loadNodeLocation", mode);
            auto corner = QPoint(10, 10),
                 end = view->rect().bottomRight() - corner;
            event(QEvent::MouseButtonPress, corner, Qt::LeftButton, {});
            event(QEvent::MouseMove, end, Qt::LeftButton, {});
            wait(730);
            event(QEvent::MouseButtonRelease, end, Qt::LeftButton, {});
            wait(860);
            auto grid = viewer_->mesh_grid_;
            auto tags = grid->GetPointData()->GetArray("node_tag");
            QSet<int> wanted, got;
            for (vtkIdType i = 0; i < grid->GetNumberOfPoints(); ++i) {
              double p[3];
              grid->GetPoint(i, p);
              bool outside = false;
              for (double n : p)
                outside |= n == 0 || n == 2;
              if (mode == 2 || outside == (mode == 0))
                wanted.insert(int(tags->GetTuple1(i)));
            }
            for (auto x : field().split(' ', Qt::SkipEmptyParts))
              got.insert(x.toInt());
            check(wanted.size() == count && got == wanted,
                  "classification " + QString::number(mode) + " " + field() +
                      " " + message());
            qInfo() << "E05O PASS all node IDs, filter" << mode << "count"
                    << got.size();
          };
          mark(hex20 ? "仅外部，框选整个网格。74 个外部节点包括表面边中点"
                     : "仅外部，框选整个网格。26 个外部节点包括表面边中点");
          fullBox(0, hex20 ? 74 : 26);
          mark(hex20 ? "仅内部，再框选。中心角点 14 和六个内部边中点共七个"
                     : "仅内部，再框选。仅保留体对角线中点 14");
          fullBox(1, hex20 ? 7 : 1);
          mark("内外全部，框选复核总数。缩小框选到投影中心，查看重合节点");
          fullBox(2, hex20 ? 81 : 27);
          drag();
          expect(hex20 ? "5 14 23 28 29" : "5 14 23");
          mark(hex20 ? "关闭最近优先，单击中心。由 23 切到上半段边中点 "
                       "29，中键选定"
                     : "关闭最近优先，单击中心。由 23 切到体对角线中点 "
                       "14，中键选定");
          button("loadNodeClosest");
          check(hover().contains(hex20 ? "5 个候选" : "3 个候选"),
                "quadratic candidates");
          pick(center);
          button("loadNodeNext");
          done();
          expect(hex20 ? "29" : "14");
          mark(
              hex20
                  ? "改回仅外部和最近优先。按 Shift 追加顶面边中点 30，再按中键"
                  : "改回仅外部和最近优先。按 Shift 追加顶面对角线中点 "
                    "23，再按中键");
          select("loadNodeLocation", 0);
          button("loadNodeClosest");
          if (hex20) {
            auto r = viewer_->renderer_;
            r->SetWorldPoint(.5, 1, 2, 1);
            r->WorldToDisplay();
            auto pt = r->GetDisplayPoint();
            auto sz = r->GetSize();
            pick(QPoint(qRound(pt[0] * view->width() / sz[0]),
                        qRound((sz[1] - 1 - pt[1]) * view->height() / sz[1])),
                 Qt::ShiftModifier);
          } else
            pick(center, Qt::ShiftModifier);
          expect(hex20 ? "29 30" : "14 23");
        } else {
          mark("默认仅外部，悬停预选，单击命中最近的节点 23");
          check(hover().contains("23"), "front preview");
          pick(center);
          expect("23");
          mark("转到前视图，同一屏幕位置应选到 15。回顶视图，框选穿过前后表面");
          button("stageTool_front");
          button("stageTool_fit");
          pick(center);
          expect("15");
          button("stageTool_top");
          button("stageTool_fit");
          drag();
          expect("5 23");
          mark("仅内部 → 框选得到中心节点 14。切到内外全部，框选得到三个节点");
          select("loadNodeLocation", 1);
          drag();
          expect("14");
          select("loadNodeLocation", 2);
          drag();
          expect("5 14 23");
          mark("关闭最近优先。悬停检查三个候选，单击进入逐个确认，原选区暂时保"
               "留");
          button("loadNodeClosest");
          check(hover().contains("3 个候选"), "ambiguous hover");
          pick(center);
          auto candidate = [&](int id) {
            auto hint = qobject_cast<QLabel *>(get("loadNodeHint"))->text();
            check(hint.contains("节点 " + QString::number(id) + " ") &&
                      get("loadNodeAccept")->isVisible(),
                  "candidate " + hint);
            wait(650);
          };
          candidate(23);
          button("caeContinue");
          check(message().contains("候选"),
                "unfinished choice must not advance");
          expect("5 14 23");
          mark("下一个 → 中心 14 → 底面 5。上一个返回 14，按 Esc 放弃候选");
          button("loadNodeNext");
          candidate(14);
          button("loadNodeNext");
          candidate(5);
          button("loadNodePrevious");
          candidate(14);
          QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
          QApplication::sendEvent(view, &esc);
          expect("5 14 23");
          mark("单击中心，右键菜单选下一个，按中键确认节点 14，仍处在选区页");
          pick(center);
          pick(center, Qt::NoModifier, Qt::RightButton);
          auto menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
          check(menu && menu->actions().size() == 4 &&
                    menu->actions().at(1)->text() == "下一个",
                "node choice menu");
          auto target = menu->actionGeometry(menu->actions().at(1)).center();
          click(menu, target);
          candidate(14);
          done();
          expect("14");
          mark("按 Shift 单击中心，确定追加顶面 23。再用 Ctrl 选中底面 "
               "5，取消候选");
          pick(center, Qt::ShiftModifier);
          candidate(23);
          button("loadNodeAccept");
          expect("14 23");
          pick(center, Qt::ControlModifier);
          button("loadNodePrevious");
          candidate(5);
          button("loadNodeCancel");
          expect("14 23");
          mark("按 Ctrl 逐个确认移除节点 23，再按 Shift 恢复。中键完成选区");
          pick(center, Qt::ControlModifier);
          button("loadNodeAccept");
          expect("14");
          pick(center, Qt::ShiftModifier);
          button("loadNodeAccept");
          expect("14 23");
        }
        done();
        mark("恒定 CF3 输入 −8 N，确认两个不同深度的点源各承受 −8 N");
        select("caeAmplitude", 0);
        input("caeValue", "-8");
        button("caeOK");
        button("caeClose");
        auto verifyDepth = [&] {
          auto def = params("Loads");
          auto targets = def["node_targets"].toMap();
          auto out = MooseInputGenerator::generate(generator_input());
          const auto expected =
              hex20
                  ? QMap<QString, QString>{{"29", "1 1 1.5"}, {"30", "0.5 1 2"}}
                  : QMap<QString, QString>{{"14", "1 1 1"}, {"23", "1 1 2"}};
          check(child_count("Loads") == 1 && def["components"] == "0 0 -8" &&
                    targets.keys() == expected.keys() && out.errors.empty() &&
                    out.loads.count("type = ConstantPointSource") == 2 &&
                    out.loads.count("value = -8") == 2,
                "depth inputs " + out.errors.join(",") + out.loads);
          for (auto it = expected.cbegin(); it != expected.cend(); ++it)
            check(targets[it.key()].toMap()["point"] == it.value() &&
                      out.loads.contains("point = '" + it.value() + "'"),
                  "wrong node position " + out.loads);
          return out.loads;
        };
        auto before = verifyDepth();
        mark("保存重开，载荷管理器核对两个节点。取消修改，交换 → MCP 只读自测");
        check(save_project(project_path_) && load_project(project_path_) &&
                  before == verifyDepth(),
              "reload");
        module(8);
        button("caeLoads");
        cell(0, 3);
        button("caeEdit");
        expect(hex20 ? "29 30" : "14 23");
        wait(920);
        button("caeCancel");
        button("caeClose");
        QString reason;
        check(start_mcp_bridge(0, &reason), "bridge " + reason);
        auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
        module(8);
        button("caeExchange");
        checkBridge();
        button("caeClose");
        if (quadratic) {
          qInfo() << "E05O PASS quadratic connectivity, two midside loads, "
                     "reload and MCP"
                  << (hex20 ? "C3D20" : "C3D10");
          qInfo("%s", hex20 ? "cae_ui_e05_hex20_nodes PASS"
                            : "cae_ui_e05_tet10_nodes PASS");
          return;
        }
        qInfo("E05N PASS viewpoint change, context menu, depth order, "
              "exterior/interior/all, hover, "
              "cycle, Escape, OK, middle, Shift, Ctrl, reloaded two sources "
              "and MCP");
        qInfo("cae_ui_e05_selection_depth PASS");
        return;
      }
      auto a = project(0), b = project(.5);
      if (scenario == 24) {
        auto drag = [&](QPoint start, QPoint end,
                        Qt::KeyboardModifiers mods = Qt::NoModifier) {
          event(QEvent::MouseButtonPress, start, Qt::LeftButton, mods);
          event(QEvent::MouseMove, end, Qt::LeftButton, mods);
          wait(900);
          event(QEvent::MouseButtonRelease, end, Qt::LeftButton, mods);
          wait(700);
        };
        auto shape = qobject_cast<QComboBox *>(get("loadDragShape"));
        auto rule = qobject_cast<QComboBox *>(get("loadDragRule"));
        check(shape->currentIndex() == 0 && rule->currentIndex() == 1,
              "toolbar defaults");
        mark("选择工具栏 → 圆形。以节点 4 为圆心拖出半径，再按 Shift 圈选节点 "
             "5");
        select("loadDragShape", 1);
        drag(a, a + QPoint(24, 0));
        check(field() == "4", "circle one " + field());
        drag(b, b + QPoint(25, 0), Qt::ShiftModifier);
        check(field() == "4 5", "circle pair " + field());
        mark("单击视口空白处清空选区。改用矩形，依次检查内部、边界及外部");
        pick(QPoint(view->width() - 35, view->height() - 35));
        check(field().isEmpty(), "blank clear " + field());
        select("loadDragShape", 0);
        auto corner = QPoint(a.x(), qMin(a.y(), b.y()) - 10);
        auto end =
            QPoint(b.x() + (b.x() > a.x() ? 15 : -15), qMax(a.y(), b.y()) + 10);
        auto box = [&](int i, QString expected) {
          select("loadDragRule", i);
          drag(corner, end);
          check(field() == expected,
                QString("region rule %1 expected %2 got %3")
                    .arg(i)
                    .arg(expected, field()));
        };
        box(0, "5");
        box(1, "4 5");
        mark("边界经过节点 4，节点 5 在框内。核对仅相交、外部及相交、仅外部");
        box(2, "4");
        box(3, "1 2 3 4");
        box(4, "1 2 3");
        mark("选择多边形，拖出第一条边。过早按中键应提示继续添加顶点");
        select("loadDragShape", 2);
        select("loadDragRule", 1);
        auto bounds = QRect(a, b).normalized().adjusted(-12, -12, 12, 12);
        drag(bounds.topLeft(), bounds.topRight());
        done();
        check(field() == "1 2 3" && message().contains("顶点"),
              "short polygon " + message());
        mark("按 Esc 放弃未闭合的多边形，恢复原选区。重新拖出第一条边");
        QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(view, &esc);
        check(field() == "1 2 3" && message().contains("放弃"),
              "escape polygon");
        drag(bounds.topLeft(), bounds.topRight());
        mark("单击其余两个顶点，按一次中键闭合多边形，保留节点 4 和 5");
        pick(bounds.bottomRight());
        pick(bounds.bottomLeft());
        done();
        check(field() == "4 5" && shape->isVisible(),
              "polygon pair " + field());
      } else {
        mark("点选节点 4，按住 Shift 追加节点 5。重复追加同一节点不重复计力");
        pick(a);
        check(field() == "4", "pick a " + field() + " " + message());
        pick(b, Qt::ShiftModifier);
        pick(b, Qt::ShiftModifier);
        check(field() == "4 5", "add " + field());
        mark("按住 Ctrl 移除节点 4。普通单击替换选区。取消后确认未创建载荷");
        pick(a, Qt::ControlModifier);
        check(field() == "5", "remove " + field());
        pick(a);
        check(field() == "4", "replace " + field());
        button("caeCancel");
        check(!child_count("Loads"), "cancel");
        mark("重新创建，拖框选中节点 4 和 5，检查两个高亮标记");
        createForce();
        check(field().isEmpty(), "leaked selection");
        auto rect =
            QRect(project(0), project(.5)).normalized().adjusted(-7, -7, 7, 7);
        event(QEvent::MouseButtonPress, rect.topLeft(), Qt::LeftButton, {});
        event(QEvent::MouseMove, rect.bottomRight(), Qt::LeftButton, {});
        wait(1100);
        event(QEvent::MouseButtonRelease, rect.bottomRight(), Qt::LeftButton,
              {});
        wait(1070);
        check(field() == "4 5", "box " + field());
      }
      auto highlights = [&] {
        auto actors = viewer_->renderer_->GetActors();
        actors->InitTraversal();
        vtkIdType count = 0;
        while (auto actor = actors->GetNextActor())
          if (actor->GetVisibility() && !actor->GetPickable() &&
              actor->GetProperty()->GetRenderPointsAsSpheres() &&
              actor->GetProperty()->GetPointSize() == 15)
            count += actor->GetMapper()->GetInput()->GetNumberOfCells();
        return count;
      };
      check(highlights() == 2, "highlight pair");
      mark("切换到集合，查看 BASE，再返回视口，保留临时选择。中键完成");
      button("caeLoadSets");
      select("caeLoadNodeSet", 0);
      if (scenario == 24)
        check(!findChild<QComboBox *>("loadDragRule")->isVisible(),
              "toolbar leaked into named mode");
      wait(720);
      button("caeLoadSets");
      check(field() == "4 5", "set return " + field());
      done();
      check(get("caeC1")->isVisible() && message().contains("2 个节点"),
            "pick done " + message());
      mark("每个节点施加 CF1 为 12、CF3 为 −3，幅值选恒定。返回上一步复核选区");
      select("caeAmplitude", 0);
      input("caeC1", "12");
      input("caeValue", "-3");
      button("caeBack");
      check(field() == "4 5", "back");
      done();
      button("caeOK");
      auto verify = [&] {
        auto p = params("Loads");
        auto targets = p["node_targets"].toMap();
        check(child_count("Loads") == 1 && p["node_selection"] == "viewport" &&
                  !p.contains("node_set") &&
                  p["node_mesh_sha256"] == mesh_snapshot_.mesh_sha256 &&
                  targets.keys() == QStringList{"4", "5"} &&
                  targets["4"].toMap()["point"] == "0 0 1" &&
                  targets["5"].toMap()["point"] == "0 0.5 1" &&
                  mesh_snapshot_.group_names(0) == groups,
              "viewport record " +
                  QString::fromUtf8(QJsonDocument::fromVariant(p).toJson()));
        auto out = MooseInputGenerator::generate(generator_input());
        check(out.errors.empty() &&
                  out.loads.count("type = ConstantPointSource") == 4 &&
                  out.loads.count("value = 12") == 2 &&
                  out.loads.count("value = -3") == 2,
              "sources " + out.errors.join(",") + out.loads);
        return out.loads;
      };
      auto before = verify();
      button("caeClose");
      mark("保存重开，载荷管理器中编辑 TipPair。核对四个点源，试改选区后取消");
      check(save_project(project_path_) && load_project(project_path_),
            "reload");
      check(verify() == before, "reopen sources");
      module(8);
      button("caeLoads");
      cell(0, 3);
      button("caeEdit");
      check(field() == "4 5", "edit selection");
      button("caeBack");
      pick(project(.5), Qt::ControlModifier);
      check(field() == "4" && highlights() == 1,
            "remove after reload " + field());
      done();
      button("caeCancel");
      check(verify() == before && highlights() == 0, "cancel sources");
      button("caeClose");
      mark("交换 → MCP 只读自测。核对临时节点、分量和网格指纹，命名集合仍只有 "
           "BASE");
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      module(8);
      button("caeExchange");
      checkBridge();
      button("caeClose");
      if (scenario == 24) {
        qInfo("E05M PASS circle addition, blank clear, five region rules, "
              "polygon vertices, Escape, middle completion, reload and MCP");
        qInfo("cae_ui_e05_selection_shapes PASS");
        return;
      }
      qInfo("E05L PASS viewport click, Shift/add, Ctrl/remove, drag, named "
            "switch, back, cancel, reload, four point sources and MCP");
      qInfo("cae_ui_e05_viewport_nodes PASS");
      return;
    }
    if (scenario == 22) {
      mark("文件 → "
           "导入模型，选择同一节点集、同一方向的双幅值试件。源弹性模量选 MPa");
      importDeck(src, "e05-add-curves.inp");
      auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
      auto info = report->toPlainText();
      check(info.contains("2 条不同幅值逐时相加") &&
                info.contains("Push 步末 · TIPS 每节点 CF1 = 75") &&
                info.contains("Hold 步末 · TIPS 每节点 CF1 = 50") &&
                info.contains("Continue 步末 · TIPS 每节点 CF1 = 25"),
            info);
      select("inpModelE", 2);
      mark("参考分量分别为 +100 和 −100 "
           "N。因两种时间基准不同，前三步末每节点合力为 75、50、25 N");
      check(report->find("Push 步末"), "force totals");
      wait(2200);
      button("inpModelOk");
      wait(970);
      check(child_count("Steps") == 4 && child_count("Functions") == 2 &&
                child_count("Loads") == 2,
            "superposition counts");
      auto generated = [&] {
        return MooseInputGenerator::generate(generator_input());
      };
      auto verify = [&](int peak) {
        const auto a = params("Loads", 0), b = params("Loads", 1);
        check(a["node_set"] == "TIPS" &&
                  a["node_targets"] == b["node_targets"] &&
                  a["node_targets"].toMap().size() == 2 &&
                  a["function"] == "Drift" && b["function"] == "Short" &&
                  a["components"] == "-100 0 0" &&
                  b["components"] == QString::number(peak) + " 0 0",
              "two loads");
        auto out = generated();
        check(out.errors.empty() &&
                  out.loads.count("type = FunctionDiracSource") == 8 &&
                  out.loads.count("variable = disp_x") == 8 &&
                  !out.loads.contains("ConstantPointSource") &&
                  out.functions.contains("y = '0 -100'") &&
                  out.functions.contains("y = '0 " + QString::number(peak) +
                                         "'") &&
                  out.functions.contains("y = '-75 0'") &&
                  out.functions.contains("y = '" + QString::number(peak) +
                                         " 0'") &&
                  out.executioner.count("type = TimePeriod") == 8 &&
                  out.executioner.count("start_time = 0\n  end_time = 3\n") ==
                      4 &&
                  out.executioner.count("start_time = 3\n  end_time = 4\n") ==
                      4,
              "two histories " + out.errors.join(",") + out.functions +
                  out.loads + out.executioner);
        return out;
      };
      auto initial = verify(100);
      mark("载荷管理器 → 两条独立载荷同时作用于 TIPS。核对创建、传递和 Off "
           "整批停用");
      module(8);
      button("caeLoads");
      auto focus = [&](int row, int c) {
        table()->scrollToItem(table()->item(row, c));
        wait(250);
        cell(row, c);
        wait(660);
        check(table()->currentRow() == row && table()->currentColumn() == c,
              "curve focus");
      };
      focus(0, 4);
      for (int i : {0, 1})
        check(text(i, 3) == "已创建" && text(i, 4) == "已传递" &&
                  text(i, 5) == "已传递" &&
                  table()->item(i, 6)->toolTip() == "已停用",
              "curve states");
      mark("打开第一行 Drift，试改 CF1 后取消，核对两条载荷和原函数均未变化");
      focus(0, 3);
      button("caeEdit");
      auto amp = [&] {
        return qobject_cast<QComboBox *>(get("caeAmplitude"))->currentText();
      };
      check(amp() == "Drift", "total curve");
      input("caeC1", "-35");
      wait(890);
      button("caeCancel");
      check(verify(100).functions == initial.functions, "cancel total");
      mark("第二行 Short 的 CF1 改为 120 N，Drift 保持 −100 "
           "N。新的每节点步末合力为 95、70、45 N");
      focus(1, 3);
      button("caeEdit");
      check(amp() == "Short", "step curve");
      input("caeC1", "120");
      wait(1030);
      button("caeOK");
      button("caeClose");
      auto edited = verify(120);
      mark("逐步输入预览 → Hold，Short 保持 120 N，Drift 从 −25 N 变到 −50 N");
      module(6);
      button("caeSteps");
      button("caePreviewSteps");
      select("caePreviewStep", 1);
      auto view = qobject_cast<QPlainTextEdit *>(get("caePreview0"));
      check(view->toPlainText().contains("y = '120 120'") &&
                view->find("y = '-25 -50'"),
            "hold " + view->toPlainText());
      wait(1470);
      mark("Continue 结束时总时间曲线为 −75 N。Off 中两条曲线各自卸载，合力由 "
           "45 N 降至零");
      select("caePreviewStep", 3);
      check(view->toPlainText().contains("y = '120 0'") &&
                view->find("y = '-75 0'"),
            "release " + view->toPlainText());
      wait(1400);
      auto combined = get("caePreviewCombined");
      click(combined, {9, combined->height() / 2});
      wait(780);
      check(view->find("y = '120 0'"), "combined");
      wait(1260);
      button("caePreviewBack");
      button("caeClose");
      mark("保存重开，核对两条定义、两个节点和八个点源时间窗。运行独立 MCP "
           "只读自测");
      check(save_project(project_path_) && load_project(project_path_),
            "multiple reload");
      auto after = verify(120);
      check(after.functions == edited.functions &&
                after.loads == edited.loads &&
                after.executioner == edited.executioner,
            "multiple reloaded");
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      module(8);
      button("caeExchange");
      checkBridge();
      button("caeClose");
      mark("试导入有歧义的后续单条修改，提示使用 "
           "OP=NEW，原会话和已编辑输入保持不变");
      auto session = model_session_.session_id();
      auto revision = model_session_.revision();
      auto invalid = fileText(src + "e05-add-curves.inp");
      invalid.replace("*Cload,op=NEW", "*Cload,op=MOD\nTips,1,30");
      auto bytes = invalid.toUtf8();
      QFile bad(dir + "/Ambiguous.inp");
      check(bad.open(QIODevice::NewOnly | QIODevice::WriteOnly) &&
                bad.write(bytes) == bytes.size(),
            "ambiguous fixture");
      bad.close();
      importDeck(dir, "Ambiguous.inp");
      check(statusBar()->currentMessage().contains("OP=NEW") &&
                model_session_.session_id() == session &&
                model_session_.revision() == revision &&
                verify(120).functions == after.functions,
            "ambiguous modification " + statusBar()->currentMessage());
      wait(1740);
      qInfo("E05K PASS two curves on same DOF, per-node totals, edit "
            "isolation, cancel, 8 source windows, unload, reload, MCP and "
            "rejected ambiguous modification");
      qInfo("cae_ui_e05_multiple_amplitudes PASS");
      return;
    }
    if (scenario == 21) {
      mark("文件 → 导入模型，选择双四面体试件。检查四个静力步、按步幅值 Short "
           "和总时间幅值 Drift");
      importDeck(src, "e05-moment.inp");
      auto info =
          qobject_cast<QPlainTextEdit *>(get("inpModelReport"))->toPlainText();
      check(info.contains("Drift · 总时间") &&
                info.contains("Short · 分析步时间"),
            info);
      select("inpModelE", 2);
      button("inpModelOk");
      wait(980);
      check(child_count("Steps") == 4 && child_count("Functions") == 2 &&
                !child_count("Loads"),
            "moment setup");
      auto toggle = [&](QString name) {
        auto w = get(name);
        click(w, {9, w->height() / 2});
      };
      mark("分析步管理器，启用连续求解和按步切换，使用相同增量控制");
      module(6);
      button("caeSteps");
      toggle("caeJoin");
      toggle("caeSwitchSteps");
      button("caeClose");
      mark("载荷模块 → 载荷管理器 → 创建。选 Push、力学、力矩，命名为 Twist");
      module(8);
      button("caeLoads");
      button("caeNew");
      input("caeName", "Twist");
      select("caeStep", 0);
      select("caeKind", 5);
      button("caeContinue");
      mark("选择实体区域，用节点 4 和 5 组成 0.5 m 的力臂，单击完成");
      select("caeRegion", 0);
      input("caeFirstNode", "4");
      input("caeSecondNode", "5");
      button("caeContinue");
      auto amplitude = [&] {
        return qobject_cast<QComboBox *>(get("caeAmplitude"));
      };
      auto setAmp = [&](QString name) {
        int index = amplitude()->findText(name);
        check(index >= 0, "missing amplitude " + name);
        select("caeAmplitude", index);
      };
      check(amplitude()->currentText() == "线性斜坡", "static ramp default");
      mark("填 CM1 为 2、CM3 为 4 N·m，选总时间曲线 Drift。试填平行分量 "
           "CM2，检查提示");
      input("caeC1", "2");
      input("caeC2", "1");
      input("caeValue", "4");
      setAmp("Drift");
      button("caeOK");
      check(
          qobject_cast<QLabel *>(get("caeMessage"))->text().contains("垂直") &&
              !child_count("Loads"),
          "invalid lever rejected");
      wait(1030);
      mark("清空 CM2 后确定，检查 Hold 传递。试换 Short 后取消，Drift 不变");
      input("caeC2", "");
      button("caeOK");
      check(child_count("Loads") == 1 &&
                params("Loads")["function"] == "Drift" &&
                params("Loads")["components"] == "2 0 4",
            "moment created");
      auto focus = [&](int c) {
        table()->scrollToItem(table()->item(0, c));
        wait(260);
        cell(0, c);
        wait(500);
        check(table()->currentColumn() == c, "moment focus");
      };
      auto generated = [&] {
        return MooseInputGenerator::generate(generator_input());
      };
      auto initial = generated();
      check(initial.errors.empty() &&
                initial.loads.count("type = FunctionDiracSource") == 4 &&
                initial.functions.contains("y = '0 8'") &&
                initial.functions.contains("y = '0 -8'") &&
                initial.functions.contains("y = '0 4'") &&
                initial.functions.contains("y = '0 -4'"),
            "moment " + initial.errors.join(",") + initial.loads +
                initial.functions);
      focus(4);
      check(text(0, 4) == "已传递", "moment carried");
      button("caeEdit");
      check(amplitude()->currentText() == "Drift", "moment inherited");
      setAmp("Short");
      button("caeCancel");
      check(generated().functions == initial.functions &&
                text(0, 4) == "已传递",
            "cancel changed moment");
      mark("编辑 Reverse。CM1 改为零，CM3 改为 −3 N·m，选线性斜坡，从 Drift "
           "的步末值接入");
      focus(5);
      button("caeEdit");
      input("caeC1", "0");
      input("caeValue", "-3");
      setAmp("线性斜坡");
      wait(990);
      button("caeOK");
      check(text(0, 5) == "已修改", "moment modified");
      mark("在 Off "
           "停用，两个节点的等效力同时卸载。检查激活后恢复传递，再次停用");
      focus(6);
      button("caeDisable");
      check(generated().loads.count("type = FunctionDiracSource") == 10,
            "release");
      button("caeActivate");
      check(text(0, 6) == "已传递" &&
                generated().loads.count("type = FunctionDiracSource") == 8,
            "moment reactivated");
      button("caeDisable");
      wait(1100);
      button("caeClose");
      auto after = generated();
      check(after.errors.empty() &&
                after.loads.count("type = FunctionDiracSource") == 10 &&
                after.executioner.count("type = TimePeriod") == 10 &&
                after.executioner.count("start_time = 0\n  end_time = 2\n") ==
                    4 &&
                after.executioner.count("start_time = 2\n  end_time = 3\n") ==
                    4 &&
                after.executioner.count("start_time = 3\n  end_time = 4\n") ==
                    2 &&
                after.functions.contains("y = '4 -6'") &&
                after.functions.contains("y = '-4 6'") &&
                after.functions.contains("y = '-2 0'") &&
                after.functions.contains("y = '2 0'") &&
                after.functions.contains("y = '-6 0'") &&
                after.functions.contains("y = '6 0'"),
            "moment histories " + after.errors.join(",") + after.functions +
                after.executioner);
      mark("逐步输入预览 → Hold。等效力成对变化，两个节点 X 分量的终值分别为 4 "
           "和 −4 N");
      module(6);
      button("caeSteps");
      button("caePreviewSteps");
      select("caePreviewStep", 1);
      auto view = qobject_cast<QPlainTextEdit *>(get("caePreview0"));
      check(view->toPlainText().contains("y = '-2 -4'") &&
                view->find("y = '2 4'"),
            "hold " + view->toPlainText());
      wait(1240);
      mark("Reverse 的 X 分量由 4 变为 −6 N，另一端与之相反。连续输入检查第 3 "
           "至第 4 秒回零");
      select("caePreviewStep", 2);
      check(view->toPlainText().contains("y = '-4 6'") &&
                view->find("y = '4 -6'"),
            "reverse " + view->toPlainText());
      wait(1300);
      toggle("caePreviewCombined");
      wait(690);
      check(view->find("y = '-6 0'"), "unload preview");
      wait(1280);
      button("caePreviewBack");
      button("caeClose");
      mark("保存重开，核对力矩、两端点源和十个时间窗。运行独立 MCP 只读自测");
      check(save_project(project_path_) && load_project(project_path_),
            "moment reload");
      auto reopened = generated();
      check(reopened.errors.empty() && reopened.functions == after.functions &&
                reopened.loads == after.loads &&
                reopened.executioner == after.executioner,
            "moment reload deck");
      qInfo("E05J PASS 4 steps, moment amplitude, invalid axis, cancel, signed "
            "force pairs, reversal, activation and removal, 10 time windows, "
            "preview and reload");
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      module(8);
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("cae_ui_e05_moment_amplitude PASS");
      return;
    }
    if (scenario == 20) {
      mark("文件 → 导入 → 模型。选择四步集中力斜坡试件，源弹性模量选 MPa");
      importDeck(src, "e05-force-ramp.inp");
      auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
      auto info = report->toPlainText();
      check(info.contains("JOINT CF1 = 120 × 线性斜坡") &&
                info.contains("CF3 = -40 × Drift") &&
                info.contains("原集中力在本步线性卸载至零"),
            info);
      select("inpModelE", 2);
      mark("核对 Push 默认线性加载、Reverse 两个方向修改和 Off 整批卸载");
      check(report->find("JOINT CF1"), "force report");
      wait(1350);
      button("inpModelOk");
      wait(910);
      check(child_count("Steps") == 4 && child_count("Functions") == 1 &&
                child_count("Loads") == 2,
            "force ramp counts");
      auto generated = [&] {
        return MooseInputGenerator::generate(generator_input());
      };
      auto verify = [&](QString peak) {
        auto out = generated();
        check(out.errors.empty() &&
                  out.loads.count("type = FunctionDiracSource") == 18 &&
                  !out.loads.contains("force_ramp") &&
                  !out.loads.contains("ConstantPointSource") &&
                  out.functions.contains("y = '0 " + peak + "'") &&
                  out.functions.contains("y = '" + peak + " -30'") &&
                  out.functions.contains("y = '-20 50'") &&
                  out.functions.contains("y = '-30 0'") &&
                  out.functions.contains("y = '50 0'") &&
                  out.executioner.count("type = TimePeriod") == 18 &&
                  out.executioner.count("start_time = 0\n  end_time = 2\n") ==
                      6 &&
                  out.executioner.count("start_time = 2\n  end_time = 3\n") ==
                      6 &&
                  out.executioner.count("start_time = 3\n  end_time = 4\n") ==
                      6,
              "force ramp input " + out.errors.join(",") + out.functions +
                  out.loads + out.executioner);
        return out;
      };
      auto original = verify("120");
      mark("载荷管理器 → 查看两个方向的保持、反向和停用状态。Off 步内逐渐卸载");
      module(8);
      button("caeLoads");
      auto focus = [&](int r, int c) {
        table()->scrollToItem(table()->item(r, c));
        wait(300);
        cell(r, c);
        wait(680);
        check(table()->currentRow() == r && table()->currentColumn() == c,
              "force focus");
      };
      focus(0, 4);
      for (int row : {0, 1})
        check(text(row, 4) == "已传递" && text(row, 5) == "已修改" &&
                  table()->item(row, 6)->toolTip() == "已停用",
              "force status");
      mark("编辑 Reverse 的 CF3。目标为 50 N，试选恒定后取消。确认仍从 Drift "
           "终值接入");
      focus(1, 5);
      button("caeEdit");
      auto rampSelected = [&] {
        return qobject_cast<QComboBox *>(get("caeAmplitude"))->currentText() ==
               "线性斜坡";
      };
      check(rampSelected() &&
                qobject_cast<QLineEdit *>(get("caeValue"))->text().toDouble() ==
                    50,
            "reverse CF3");
      select("caeAmplitude", 0);
      wait(850);
      button("caeCancel");
      check(verify("120").functions == original.functions, "cancel constant");
      mark("编辑 Push 的 CF1 为 160 N，保留线性斜坡，复核 Hold 终值和 Reverse "
           "起点");
      focus(0, 3);
      button("caeEdit");
      check(rampSelected(), "push linear");
      input("caeC1", "160");
      wait(960);
      button("caeOK");
      verify("160");
      mark("在 Off 激活 CF1，恢复传递。再停用，复查 −30 N 到零的卸载段");
      focus(0, 6);
      button("caeActivate");
      check(text(0, 6) == "已传递" &&
                !generated().functions.contains("y = '-30 0'"),
            "reactivate");
      wait(900);
      button("caeDisable");
      wait(930);
      button("caeClose");
      auto after = verify("160");
      mark("逐步预览 Reverse，CF1 从 160 N 变到 −30 N，CF3 从 −20 N 变到 50 N");
      module(6);
      button("caeSteps");
      button("caePreviewSteps");
      select("caePreviewStep", 2);
      auto view = qobject_cast<QPlainTextEdit *>(get("caePreview0"));
      check(view->toPlainText().contains("y = '160 -30'") &&
                view->find("y = '-20 50'"),
            "reverse " + view->toPlainText());
      wait(1360);
      mark("逐步预览 Off，两个方向在本步结束时归零。切到连续输入查第 3 至第 4 "
           "秒");
      select("caePreviewStep", 3);
      check(view->toPlainText().contains("y = '50 0'") &&
                view->find("y = '-30 0'"),
            "off " + view->toPlainText());
      wait(1300);
      auto combined = get("caePreviewCombined");
      click(combined, {9, combined->height() / 2});
      wait(800);
      check(view->find("x = '3 4'"), "combined unload");
      wait(1400);
      button("caePreviewBack");
      button("caeClose");
      mark("保存重开，复核三个节点的十八条点源时间窗。独立 MCP 读取当前会话");
      check(save_project(project_path_) && load_project(project_path_),
            "force reload");
      auto loaded = verify("160");
      check(loaded.functions == after.functions &&
                loaded.loads == after.loads &&
                loaded.executioner == after.executioner,
            "force reloaded");
      qInfo("E05I PASS 4 steps, 2 load histories, 18 windows, ramp edit and "
            "cancel, total handoff, activation and removal, single and "
            "combined previews, reload");
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      module(8);
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("cae_ui_e05_force_ramp PASS");
      return;
    }
    if (scenario == 19) {
      mark("文件 → 导入 → 模型，选四步集中力试件。载荷分两个方向，源弹性模量选 "
           "MPa");
      importDeck(src, "e05-amplitude.inp");
      auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
      auto info = report->toPlainText();
      check(info.contains("JOINT CF1 = 120 × Rise") &&
                info.contains("CF3 = -40 × Drift") &&
                info.contains("CF1 = 60 × Release") &&
                info.contains("Drift · 总时间"),
            info);
      select("inpModelE", 2);
      mark("核对 JOINT 的 CF1 按步加载，CF3 随总时间变化，末步切回恒定值");
      check(report->find("JOINT CF1"), "concentrated report");
      wait(1400);
      button("inpModelOk");
      wait(900);
      check(child_count("Steps") == 4 && child_count("Functions") == 3 &&
                child_count("Loads") == 2,
            "amplitude counts");
      auto verify = [&](int peak) {
        auto out = MooseInputGenerator::generate(generator_input());
        check(out.errors.isEmpty() &&
                  out.loads.count("type = FunctionDiracSource") == 9 &&
                  out.loads.count("type = ConstantPointSource") == 3 &&
                  out.loads.count("value = 10\n") == 3 &&
                  out.functions.contains("y = '0 " + QString::number(peak) +
                                         "'") &&
                  out.functions.contains("y = '" + QString::number(peak) + " " +
                                         QString::number(peak / 4) + " 0'") &&
                  out.functions.contains("x = '2 2.5 3'") &&
                  out.functions.contains("y = '0 -40'") &&
                  out.executioner.count("type = TimePeriod") == 12 &&
                  out.executioner.count("start_time = 0\n  end_time = 2\n") ==
                      3 &&
                  out.executioner.count("start_time = 0\n  end_time = 3\n") ==
                      3 &&
                  out.executioner.count("start_time = 2\n  end_time = 3\n") ==
                      3 &&
                  out.executioner.count("start_time = 3\n  end_time = 4\n") ==
                      3,
              "force amplitude projection " + out.errors.join(",") +
                  out.functions + out.loads + out.executioner);
        return out;
      };
      auto before = verify(60);
      mark("载荷管理器 → 查看 Hold 的传递状态。Unload 只修改 CF1，Reset 停用 "
           "CF1 并修改 CF3");
      module(8);
      button("caeLoads");
      auto focus = [&](int row, int col) {
        table()->scrollToItem(table()->item(row, col));
        wait(300);
        cell(row, col);
        wait(620);
        check(table()->currentRow() == row && table()->currentColumn() == col,
              "force focus");
      };
      focus(0, 4);
      check(text(0, 4) == "已传递" && text(0, 5) == "已修改" &&
                table()->item(0, 6)->toolTip() == "已停用" &&
                text(1, 5) == "已传递" && text(1, 6) == "已修改",
            "amplitude history");
      auto editor = [&](int row, int col, QString expected) {
        focus(row, col);
        button("caeEdit");
        wait(680);
        auto amp = qobject_cast<QComboBox *>(get("caeAmplitude"));
        check(amp->isVisible() && amp->currentText() == expected,
              "expected " + expected + " found " + amp->currentText());
        return amp;
      };
      mark("打开 Push 的 CF3，试换为 Rise 后取消，确认原总时间幅值未变");
      auto amp = editor(1, 3, "Drift");
      select("caeAmplitude", amp->findText("Rise"));
      wait(850);
      button("caeCancel");
      check(verify(60).functions == before.functions, "cancel changed force");
      mark("编辑 Push，将每个节点的 CF1 参考力改为 160 N。Rise "
           "在本步末只达到一半");
      editor(0, 3, "Rise");
      input("caeC1", "160");
      wait(740);
      button("caeOK");
      mark("编辑 Unload 的 CF1 为 80 N，选 Release，半秒后降到 20 N，步末为零");
      amp = editor(0, 5, "Release");
      input("caeC1", "80");
      select("caeAmplitude", 0);
      select("caeAmplitude", amp->findText("Release"));
      wait(850);
      button("caeOK");
      mark("Reset 的 CF3 已改为恒定 10 N，核对没有沿用上一分析步的幅值");
      editor(1, 6, "恒定");
      check(qobject_cast<QLineEdit *>(get("caeValue"))->text().toDouble() == 10,
            "reset magnitude");
      button("caeCancel");
      button("caeClose");
      auto after = verify(80);
      mark(
          "逐步输入预览 → Hold。每个节点 CF1 保持 80 N，CF3 从 −10 N 继续下降");
      module(6);
      button("caeSteps");
      button("caePreviewSteps");
      select("caePreviewStep", 1);
      auto view = qobject_cast<QPlainTextEdit *>(get("caePreview0"));
      check(view->toPlainText().contains("y = '-10 -20'") &&
                view->find("y = '80 80'"),
            "hold " + view->toPlainText());
      wait(1450);
      mark("切换连续求解输入，核对卸载曲线的总时间 2、2.5、3 "
           "秒以及三个节点的启停时间");
      auto combined = get("caePreviewCombined");
      click(combined, {9, combined->height() / 2});
      wait(730);
      check(view->find("y = '80 20 0'"), "unload");
      wait(1350);
      qobject_cast<QTabWidget *>(get("caePreviewTabs"))->setCurrentIndex(3);
      check(qobject_cast<QPlainTextEdit *>(get("caePreview3"))
                ->find("start_time = 3"),
            "constant time");
      wait(1380);
      button("caePreviewBack");
      button("caeClose");
      mark("保存并重开，核对三条幅值、十二个点源和时间窗。通过 MCP "
           "只读检查模型");
      check(save_project(project_path_) && load_project(project_path_),
            "force reload");
      auto loaded = verify(80);
      check(loaded.functions == after.functions &&
                loaded.loads == after.loads &&
                loaded.executioner == after.executioner,
            "reloaded force");
      qInfo(
          "E05H PASS 4 steps, 2 loads, 3 amplitudes, 9 function and 3 constant "
          "point sources, edit, cancel, hold, unload, reset and reload");
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      module(8);
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("cae_ui_e05_force_amplitude PASS");
      return;
    }
    if (scenario == 38 || scenario == 39 || scenario == 40 || scenario == 41 ||
        scenario == 42 || scenario == 44 || scenario == 45) {
      mark("文件 → 导入模型。选择 e07-xy.inp，源应力选 MPa。打开 Steel 的 6 "
           "点硬化表");
      importDeck(src, "e07-xy.inp");
      select("inpModelE", 2);
      wait(700);
      button("inpModelOk");
      wait(820);
      module(2);
      auto original = params("Materials");
      const auto revision = model_session_.revision();
      auto unchanged = [&] {
        check(params("Materials") == original &&
                  model_session_.revision() == revision,
              "session changed model");
        auto request = scope();
        request["kind"] = "Materials";
        auto objects =
            native_model_rpc("cae_model_read", request)["objects"].toArray();
        check(objects.size() == 1 &&
                  objects[0]
                          .toObject()["params"]
                          .toObject()["cae_behavior"]
                          .toObject() == QJsonObject::fromVariantMap(
                                             original["cae_behavior"].toMap()),
              "MCP source");
      };
      model_tree_->setCurrentItem(find_root_item("Materials")->child(0));
      wait(520);
      button("editElastic");
      auto table = qobject_cast<QTableWidget *>(get("plasticTable"));
      check(table->rowCount() == 6 && table->item(0, 0)->text() == "250000000",
            "imported points");
      auto capture = [&] {
        auto pos = table->visualItemRect(table->item(0, 1)).center();
        click(table->viewport(), pos);
        QContextMenuEvent e(QContextMenuEvent::Mouse, pos,
                            table->viewport()->mapToGlobal(pos));
        QApplication::sendEvent(table->viewport(), &e);
        wait(890);
        auto m = qobject_cast<QMenu *>(get("materialTableMenu"));
        auto action = m->findChild<QAction *>("materialCreateXY");
        check(action && action->isEnabled(), "XY context");
        click(m, m->actionGeometry(action).center());
      };
      mark("右键 → 创建 XY 数据。名称输入 Steel-A，先让 X 和 Y 都取第 2 "
           "列，核对提示");
      capture();
      auto x = qobject_cast<QSpinBox *>(get("xyX")),
           y = qobject_cast<QSpinBox *>(get("xyY"));
      check(x->maximum() == 2 && y->value() == 2 && cae_xy_->data().empty(),
            "only visible columns");
      input("xyName", "Steel-A");
      x->setValue(2);
      button("xyCreateOk");
      check(qobject_cast<QLabel *>(get("xyCreateError"))
                    ->text()
                    .contains("不同") &&
                cae_xy_->data().empty(),
            "identical columns");
      wait(730);
      mark("X 取第 2 列塑性应变，Y 取第 1 列屈服应力。确定后检查 6 组数据");
      y->setValue(1);
      wait(1040);
      check(qobject_cast<QLabel *>(get("xyCreateError"))->text().isEmpty(),
            "stale column warning");
      button("xyCreateOk");
      const auto &data = cae_xy_->data();
      const QList<QPointF> expected{{0, 250000000},   {.01, 290000000},
                                    {.02, 310000000}, {.04, 325000000},
                                    {.06, 335000000}, {.08, 340000000}};
      check(data.size() == 1 && data["Steel-A"].points == expected &&
                data["Steel-A"].xLabel == "塑性应变" &&
                data["Steel-A"].yLabel.contains("Pa"),
            "axis data");
      wait(850);
      mark("再次创建同名曲线，检查重名拦截。取消创建和材料窗口，已保存的 XY "
           "数据保留在会话中");
      capture();
      input("xyName", "Steel-A");
      button("xyCreateOk");
      check(qobject_cast<QLabel *>(get("xyCreateError"))
                    ->text()
                    .contains("已存在") &&
                data.size() == 1,
            "name guard");
      wait(710);
      button("xyCreateCancel");
      button("materialOkCancel");
      unchanged();
      mark("切换可视化。工具 → XY 数据 → 绘制 → "
           "Steel-A，查看应力与塑性应变曲线");
      module(11);
      auto menu = findChild<QMenu *>("xyMenu"),
           plots = findChild<QMenu *>("xyPlotMenu");
      check(menu && menu->menuAction()->isVisible() && plots &&
                plots->actions().size() == 1,
            "tools plot menu");
      auto open = [&](QMenu *m, QAction *a) {
        m->popup(mapToGlobal(QPoint(268, 96)));
        wait(820);
        click(m, m->actionGeometry(a).center());
      };
      auto tools = findChild<QMenu *>("toolsMenu");
      check(tools && tools->actions().contains(menu->menuAction()),
            "XY under Tools");
      tools->popup(mapToGlobal(QPoint(180, 32)));
      wait(720);
      menu->popup(tools->mapToGlobal(
          tools->actionGeometry(menu->menuAction()).topRight()));
      wait(730);
      plots->popup(menu->mapToGlobal(
          menu->actionGeometry(plots->menuAction()).topRight()));
      wait(800);
      click(plots, plots->actionGeometry(plots->actions().first()).center());
      menu->close();
      tools->close();
      auto chart = get("xyChart");
      auto shown = [&] { return chart->property("curves").toStringList(); };
      check(shown() == QStringList{"Steel-A"} && !viewer_->isVisible(),
            "single plot");
      wait(1600);
      if (scenario == 40) {
        auto numbers = [](QWidget *view, const char *key) {
          return view->property(key).toStringList();
        };
        auto error = [&] {
          return qobject_cast<QLabel *>(get("xyAxisError"))->text();
        };
        auto enter = [&](QString key, QString value) {
          auto e = qobject_cast<QLineEdit *>(get("xyAxis" + key));
          check(e && e->isEnabled(), "field " + key);
          e->setFocus();
          e->selectAll();
          QKeyEvent keypress(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier,
                             value);
          QApplication::sendEvent(e, &keypress);
          QKeyEvent enterKey(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
          QApplication::sendEvent(e, &enterKey);
          wait(570);
        };
        auto page = [&](int i) {
          auto tabs = qobject_cast<QTabWidget *>(get("xyAxisTabs"));
          click(tabs->tabBar(), tabs->tabBar()->tabRect(i).center());
          check(tabs->currentIndex() == i, "tab");
        };
        auto spin = [&](QString key, int value) {
          qobject_cast<QSpinBox *>(get("xyAxis" + key))->setValue(value);
          wait(460);
        };
        mark("选项 → XY 选项 → 坐标轴。X "
             "轴含零，尝试对数比例，检查提示后恢复线性");
        auto options = findChild<QMenu *>("xyOptionsRoot"),
             sub = findChild<QMenu *>("xyOptions");
        check(options && sub && options->menuAction()->isVisible(),
              "options menu");
        options->popup(mapToGlobal(QPoint(244, 42)));
        wait(650);
        sub->popup(options->mapToGlobal(
            options->actionGeometry(sub->menuAction()).topRight()));
        wait(740);
        click(
            sub,
            sub->actionGeometry(findChild<QAction *>("xyAxisAction")).center());
        options->close();
        auto editor = get("xyAxisEditor");
        check(editor->mapToGlobal(editor->rect().topRight()).x() <
                  chart->mapToGlobal(QPoint(0, 0)).x(),
              "axis editor obscures plotting area");
        auto initial = numbers(chart, "xNumbers");
        select("xyAxisScale", 1);
        check(error().contains("正数") && numbers(chart, "xNumbers") == initial,
              "nonpositive log");
        select("xyAxisScale", 0);
        mark("X 轴最大值先输入 0，核对范围错误，再改为 0.06。主刻度按 0.02 "
             "递增，间隔内设三个次刻度");
        enter("Max", "0");
        check(error().contains("大于") && numbers(chart, "xNumbers") == initial,
              "invalid maximum");
        enter("Max", "0.06");
        select("xyAxisMode", 1);
        enter("Increment", "0.02");
        spin("Minor", 3);
        const QStringList manual{"0", "0.02", "0.04", "0.06"};
        check(error().isEmpty() && numbers(chart, "xNumbers") == manual,
              "manual X");
        mark("刻度线选两侧，长度 7。切换标题页，输入 Plastic "
             "strain，关闭后核对横轴裁剪");
        page(1);
        select("xyAxisPlacement", 3);
        spin("Length", 7);
        page(2);
        enter("Title", "Plastic strain");
        button("xyAxisDismiss");
        check(chart->property("xTitle") == "Plastic strain" &&
                  data["Steel-A"].points == expected,
              "X title");
        wait(1180);
        mark("双击 Y 轴。选择 20 dB，先填无效参考值 0，再填 2.5 亿 "
             "Pa。核对首点为 0 dB");
        auto area = chart->property("plotArea").toRectF();
        QPoint pos(qRound(area.left()), qRound(area.center().y()));
        QMouseEvent twice(QEvent::MouseButtonDblClick, pos,
                          chart->mapToGlobal(pos), Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(chart, &twice);
        wait(880);
        check(qobject_cast<QComboBox *>(get("xyAxisSelect"))->currentIndex() ==
                  1,
              "double click Y");
        select("xyAxisScale", 3);
        enter("Reference", "0");
        check(error().contains("参考值"), "invalid dB reference");
        enter("Reference", "2.5e8");
        auto upper = qobject_cast<QLineEdit *>(get("xyAxisMax"));
        const double db = 20 * std::log10(340. / 250.);
        check(std::abs(upper->text().toDouble() - db) < 1.e-6 &&
                  std::abs(upper->toolTip().toDouble() - db) < 1.e-12 &&
                  upper->fontMetrics().horizontalAdvance(upper->text()) <=
                      upper->contentsRect().width() - 6,
              "readable dB upper limit");
        check(error().isEmpty() && numbers(chart, "yNumbers").first() == "0" &&
                  chart->property("yTitle").toString().contains("dB"),
              "dB reference");
        wait(970);
        mark("恢复线性。范围 2 亿到 4 亿 Pa，主刻度按数量设为 "
             "5，标签选十进制、零位小数");
        select("xyAxisScale", 0);
        enter("Min", "2e8");
        enter("Max", "4e8");
        select("xyAxisMode", 2);
        spin("Count", 5);
        page(3);
        select("xyAxisFormat", 1);
        spin("Digits", 0);
        button("xyAxisDismiss");
        const QStringList y{"200000000", "250000000", "300000000", "350000000",
                            "400000000"};
        check(numbers(chart, "yNumbers") == y, "decimal");
        wait(840);
        mark("视口 → 创建。右侧继承手动范围与标题。点坐标轴，恢复 X "
             "轴自动上限与默认标题，左侧保持原值");
        open(findChild<QMenu *>("viewportMenu"),
             findChild<QAction *>("viewportCreate"));
        auto peer = get("xyPeerChart");
        check(numbers(peer, "xNumbers") == manual &&
                  numbers(chart, "xNumbers") == manual &&
                  numbers(peer, "yNumbers") == y,
              "copy scale");
        button("xyAxisTool");
        button("xyAxisMaxAuto");
        page(2);
        auto resetTitle = qobject_cast<QCheckBox *>(get("xyAxisDefaultTitle"));
        click(resetTitle, QPoint(9, resetTitle->height() / 2));
        check(resetTitle->isChecked(), "restore default title");
        button("xyAxisDismiss");
        auto full = manual;
        full << "0.08";
        check(numbers(chart, "xNumbers") == full &&
                  numbers(peer, "xNumbers") == manual &&
                  chart->property("xTitle") == "塑性应变" &&
                  peer->property("xTitle") == "Plastic strain",
              "independent limits");
        wait(1230);
        mark("结果树 → Y 坐标轴 → Y1 → "
             "坐标轴选项。只将右侧改用工程计数格式，核对左右刻度");
        navigation_tabs_->setCurrentIndex(1);
        auto items = results_navigation_tree_->findItems(
            "Y1", Qt::MatchExactly | Qt::MatchRecursive);
        check(items.size() == 1, "axis in results tree");
        results_navigation_tree_->setCurrentItem(items.first());
        results_navigation_tree_->scrollToItem(items.first());
        wait(740);
        QMenu context;
        build_results_navigation_menu(&context, items.first());
        check(context.actions().size() == 1 &&
                  context.actions().first()->text().contains("坐标轴选项"),
              "axis menu");
        context.popup(results_navigation_tree_->viewport()->mapToGlobal(
            results_navigation_tree_->visualItemRect(items.first()).center()));
        wait(750);
        click(&context,
              context.actionGeometry(context.actions().first()).center());
        check(qobject_cast<QComboBox *>(get("xyAxisSelect"))->currentIndex() ==
                  1,
              "tree axis");
        page(3);
        select("xyAxisFormat", 2);
        spin("Digits", 1);
        button("xyAxisDismiss");
        check(numbers(peer, "yNumbers") == y &&
                  numbers(chart, "yNumbers").first() == "200.0e+6",
              "engineering");
        wait(1300);
        button("caePeerTitle");
        check(numbers(chart, "xNumbers") == manual &&
                  numbers(chart, "yNumbers") == y &&
                  numbers(peer, "xNumbers") == full &&
                  numbers(peer, "yNumbers").last() == "400.0e+6",
              "switch axes");
        QFile file(dir + "/xy-axes.csv");
        check(file.open(QIODevice::WriteOnly), "trace");
        QTextStream out(&file);
        out << "viewport,axis,title,labels\n";
        for (auto v : {chart, peer})
          for (auto key : {QByteArray("x"), QByteArray("y")})
            out << (v == chart ? 1 : 2) << "," << key << ","
                << v->property((key + "Title").constData()).toString() << ","
                << numbers(v, (key + "Numbers").constData()).join("|") << "\n";
        out.flush();
        file.close();
        mark("交换 → MCP 只读自测。核对源材料和六组曲线点仍完整，末点应变仍为 "
             "0.08");
        module(8);
        QString reason;
        check(start_mcp_bridge(0, &reason), "bridge " + reason);
        auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
        button("caeExchange");
        checkBridge();
        unchanged();
        check(data["Steel-A"].points == expected &&
                  params("Materials")["block"] == "LEFT.BODY RIGHT.BODY",
              "original source");
        button("caeClose");
        qInfo("E07V PASS axis options menu, double click, chart tool, results "
              "tree, invalid limits, ticks, titles, styles, independent "
              "viewports and MCP");
        qInfo("cae_ui_e07_axes PASS");
        return;
      }
      mark("工具 → XY 数据 → 管理器。复制 Steel-A，重命名副本为 Steel-B");
      open(menu, menu->findChild<QAction *>("xyManagerAction"));
      auto list = qobject_cast<QListWidget *>(get("xyList"));
      check(list->count() == 1 && list->selectedItems().size() == 1, "manager");
      button("xyCopy");
      input("xyNewName", "Draft");
      button("xyNameOk");
      button("xyRename");
      input("xyNewName", "Steel-B");
      button("xyNameOk");
      check(list->count() == 2 && data["Steel-B"].points == expected &&
                !data.contains("Draft"),
            "copy and rename");
      mark("编辑 Steel-B。将首点的 Y "
           "留空，检查行号。按原行序输入另一组应力，确定");
      button("xyEdit");
      auto grid = qobject_cast<QTableWidget *>(get("xyEditTable"));
      grid->item(0, 1)->setText("");
      button("xyEditOk");
      check(qobject_cast<QLabel *>(get("xyEditError"))
                    ->text()
                    .contains("第 1 行") &&
                data["Steel-B"].points == expected,
            "incomplete pair");
      wait(690);
      auto other = expected;
      for (int i = 0; i < 6; ++i) {
        other[i].ry() -= 30000000;
        grid->item(i, 1)->setText(QString::number(int(other.at(i).y())));
        wait(235);
      }
      check(qobject_cast<QLabel *>(get("xyEditError"))->text().isEmpty(),
            "stale row warning");
      button("xyEditOk");
      check(data["Steel-B"].points == other &&
                data["Steel-A"].points == expected,
            "independent edits");
      if (scenario == 39 || scenario == 44 || scenario == 45) {
        button("xyClose");
        mark("视口 → 创建 → 垂直平铺。新视口 2 继承 "
             "Steel-A，深色标题指示当前视口");
        auto views = findChild<QMenu *>("viewportMenu");
        auto command = [&](QString key) {
          auto action = views->findChild<QAction *>(key);
          check(action && action->isEnabled(), key);
          open(views, action);
        };
        command("viewportCreate");
        auto peer = get("xyPeerChart");
        auto canvas = qobject_cast<QSplitter *>(get("caeCanvas"));
        QFile log(dir + "/xy-views.csv");
        check(log.open(QIODevice::WriteOnly), "write view trace");
        QTextStream trace(&log);
        if (scenario == 45)
          trace << "step,id,current,curves,x,y,width,height,minimized\n";
        else if (scenario == 44)
          trace << "operation-viewport,x,y,width,height\n";
        else
          trace << "step,current,orientation,active,peer,peer_visible\n";
        auto state = [&](QString step, int side, QStringList here,
                         QStringList there, bool hidden = false) {
          auto otherTitle = findChild<QLabel *>("caePeerTitle");
          auto title = qobject_cast<QLabel *>(get("caeViewportTitle"));
          check(canvas && canvas->widget(side)->isAncestorOf(chart) &&
                    canvas->widget(1 - side)->isAncestorOf(peer) &&
                    shown() == here &&
                    peer->property("curves").toStringList() == there &&
                    chart->isVisible() == !here.empty() &&
                    viewer_->isVisible() == here.empty() &&
                    peer->isVisible() == (!hidden && !there.empty()) &&
                    otherTitle->isVisible() != hidden &&
                    title->text().startsWith(QString("视口 %1").arg(side + 1)),
                step);
          if (scenario != 44 && scenario != 45)
            trace << step << "," << side + 1 << ","
                  << (canvas->orientation() == Qt::Horizontal ? "columns"
                                                              : "rows")
                  << "," << here.join("+") << "," << there.join("+") << ","
                  << int(!hidden) << "\n";
          wait(950);
        };
        const QStringList a{"Steel-A"}, b{"Steel-B"}, ab{"Steel-A", "Steel-B"};
        state("create", 1, a, a);
        command("tileVertically");
        check(canvas->orientation() == Qt::Horizontal, "vertical tiling");
        mark("工具 → XY 数据 → 绘制 → Steel-B。核对右侧首点为 220 "
             "MPa，左侧仍为 250 MPa");
        open(plots, plots->actions().last());
        state("separate", 1, b, a);
        if (scenario == 45) {
          auto desktop = get("viewportDesktop");
          auto findPane = [&](int id) {
            for (auto panel : desktop->findChildren<QWidget *>())
              if (panel->property("viewportNumber").toInt() == id &&
                  panel->isVisible())
                return panel;
            check(false, "missing viewport " + QString::number(id));
            return static_cast<QWidget *>(nullptr);
          };
          auto observe = [&](QString step, int id, int current,
                             QStringList names, bool mini = false) {
            auto panel = findPane(id);
            auto hdr = panel->findChild<QLabel *>(
                id == current ? "caeViewportTitle" : "caePeerTitle");
            auto plot = panel->findChild<QWidget *>(
                id == current ? "xyChart" : "xyPeerChart");
            check(hdr && hdr->text().startsWith(QString("视口 %1").arg(id)) &&
                      plot &&
                      plot->property("curves").toStringList() == names &&
                      plot->isVisible() != mini,
                  step + " plot " + QString::number(id));
            if (step == "rows" || step == "columns" || step == "rename") {
              auto image = plot->grab().toImage();
              auto box = plot->property("plotArea").toRectF();
              check(box.width() > 40 && box.height() > 30 &&
                        plot->rect().contains(box.toAlignedRect()),
                    "plot bounds " + step);
              auto scale = image.devicePixelRatio();
              int ink = 0;
              for (int y = qCeil(box.top() * scale); y < box.bottom() * scale;
                   ++y)
                for (int x = qCeil(box.left() * scale); x < box.right() * scale;
                     ++x) {
                  auto color = image.pixelColor(x, y);
                  if (color.blue() > color.red() + 70)
                    ++ink;
                }
              check(ink > 35, "missing curve " + step + QString::number(id));
            }
            QRect rect(panel->mapTo(desktop, QPoint()), panel->size());
            trace << step << "," << id << "," << current << ","
                  << names.join("+") << "," << rect.x() << "," << rect.y()
                  << "," << rect.width() << "," << rect.height() << ","
                  << int(mini) << "\n";
            return rect;
          };
          auto hit = [&](QWidget *widget) {
            check(widget && widget->isVisible() &&
                      desktop->childAt(widget->mapTo(
                          desktop, widget->rect().center())) == widget,
                  "obscured control");
            click(widget, widget->rect().center());
          };
          mark("视口 → 创建。视口 3 继承当前 "
               "Steel-B，在管理器中全选，绘制两条曲线");
          command("viewportCreate");
          observe("copy", 3, 3, b);
          open(menu, menu->findChild<QAction *>("xyManagerAction"));
          list->selectAll();
          button("xyPlot");
          button("xyClose");
          command("tileVertically");
          auto r1 = observe("columns", 1, 3, a),
               r2 = observe("columns", 2, 3, b),
               r3 = observe("columns", 3, 3, ab);
          check(r1.right() < r2.left() && r2.right() < r3.left() &&
                    qAbs(r1.width() - r3.width()) <= 2,
                "three columns");
          wait(1400);
          mark("点击中间的视口 2。创建视口 4，改绘 "
               "Steel-A，水平平铺，核对四幅图的顺序");
          hit(findPane(2)->findChild<QLabel *>("caePeerTitle"));
          observe("middle", 2, 2, b);
          command("viewportCreate");
          observe("copy", 4, 4, b);
          open(plots, plots->actions().first());
          command("tileHorizontally");
          int prev = -1;
          for (int i = 1; i <= 4; ++i) {
            auto r = observe("rows", i, 4, i == 2 ? b : i == 3 ? ab : a);
            check(r.top() > prev &&
                      qAbs(r.height() * 4 - desktop->height()) < 24,
                  "row order");
            prev = r.bottom();
          }
          wait(1120);
          mark("将视口 2 最小化。选中视口 3，再执行级联。视口 1 和 4 "
               "按编号排在后方");
          hit(findPane(2)->findChild<QToolButton *>("peerMinimize"));
          command("selectViewport3");
          command("viewportCascade");
          auto first = observe("cascade", 1, 3, a),
               fourth = observe("cascade", 4, 3, a),
               top = observe("cascade", 3, 3, ab);
          auto icon = observe("cascade", 2, 3, b, true);
          check(first.topLeft() == QPoint() && fourth.y() > first.y() &&
                    top.y() > fourth.y() && top.size() == first.size() &&
                    fourth.size() == top.size() && icon.height() < 60 &&
                    findPane(3)->isAncestorOf(desktop->childAt(top.center())),
                "stacking");
          wait(1250);
          mark("从视口列表找回视口 2，点还原。把 Steel-B 改名为 "
               "Steel-C，三号叠图同步更新");
          command("selectViewport2");
          hit(get("viewportMinimize"));
          open(menu, menu->findChild<QAction *>("xyManagerAction"));
          check(list->selectedItems().size() == 1 &&
                    list->selectedItems().first()->text() == "Steel-B",
                "manager selection");
          button("xyRename");
          input("xyNewName", "Steel-C");
          button("xyNameOk");
          button("xyClose");
          command("tileVertically");
          const QStringList c{"Steel-C"}, ac{"Steel-A", "Steel-C"};
          observe("rename", 1, 2, a);
          observe("rename", 2, 2, c);
          observe("rename", 3, 2, ac);
          observe("rename", 4, 2, a);
          wait(1200);
          mark("删除视口 2，核对剩余编号 "
               "1、3、4。下一视口越过空号，检查循环切换与最大化还原");
          command("viewportDeleteCurrent");
          check(!views->findChild<QAction *>("selectViewport2"),
                "deleted entry");
          command("selectViewport1");
          command("viewportNext");
          observe("next", 3, 3, ac);
          hit(get("viewportTile"));
          check(get("caeActivePane")->size() == desktop->size() &&
                    !findChild<QLabel *>("caePeerTitle")->isVisible(),
                "maximize three");
          wait(800);
          hit(get("viewportTile"));
          command("viewportPrevious");
          command("viewportPrevious");
          observe("wrap", 4, 4, a);
          mark("从视口 4 删除曲线 Steel-A。视口 1 和 4 返回模型，视口 3 保留 "
               "Steel-C");
          open(menu, menu->findChild<QAction *>("xyManagerAction"));
          button("xyDelete");
          button("xyDeleteOk");
          button("xyClose");
          check(viewer_->isVisible() &&
                    findPane(1)
                        ->findChild<QWidget *>("caePeerViewer")
                        ->isVisible(),
                "empty plots");
          observe("prune", 3, 4, c);
          check(data.size() == 1 && data["Steel-C"].points == other,
                "source remaining");
          trace.flush();
          log.close();
          wait(1150);
          unchanged();
          mark("交换 → MCP "
               "只读自测，检查原始材料、指派与版本。曲线和窗口只影响显示");
          module(8);
          QString reason;
          check(start_mcp_bridge(0, &reason), "bridge " + reason);
          {
            auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
            button("caeExchange");
            checkBridge();
            button("caeClose");
          }
          unchanged();
          check(params("Materials")["block"] == "LEFT.BODY RIGHT.BODY",
                "assignment");
          mark("保存后重开，核对三个视口与当前编号。会话曲线不随工程保存");
          QString path = dir + "/windows.gmp.yaml";
          check(save_project(path) && load_project(path), "reopen");
          wait(1100);
          check(get("caeActivePane")->property("viewportNumber") == 4 &&
                    canvas->count() == 3 && findPane(1) && findPane(3) &&
                    !chart->isVisible() &&
                    !views->findChild<QAction *>("selectViewport2"),
                "reopened views");
          command("viewportNext");
          check(get("caeActivePane")->property("viewportNumber") == 1,
                "reopened cycle");
          mark("逐个切换到 3、4、1 并点击适配窗口，在窄视口内完整显示两块网格");
          for (int id : {3, 4, 1}) {
            command(QString("selectViewport%1").arg(id));
            button("stageTool_fit");
          }
          mark("联动视口管理器中排除视口 3。旋转视口 1，核对视口 4 跟随，视口 "
               "3 保持原方向");
          auto three = findPane(3)->findChild<VtkViewer *>("caePeerViewer");
          auto four = findPane(4)->findChild<VtkViewer *>("caePeerViewer");
          for (auto v : {viewer_, three, four})
            check(v && v->actor_ && v->renderer_->HasViewProp(v->actor_),
                  "missing actor");
          auto angle = [](VtkViewer *v) {
            auto a =
                v->renderer_->GetActiveCamera()->GetDirectionOfProjection();
            return QVector3D(a[0], a[1], a[2]);
          };
          auto before = angle(three), origin = angle(viewer_);
          command("linkManager");
          auto toggleBox = [&](QString name) {
            auto box = get(name);
            click(box, QPoint(8, box->height() / 2));
          };
          toggleBox("linkEnabled");
          toggleBox("linkPane3");
          button("linkOK");
          viewer_->orbit_camera(34, 8, 1.0);
          wait(1250);
          check((angle(viewer_) - origin).length() > .05 &&
                    (angle(three) - before).length() < 1.e-5 &&
                    (angle(four) - angle(viewer_)).length() < 1.e-5,
                "selective linking");
          for (auto v : {viewer_, three, four}) {
            auto renderer = v->renderer_;
            auto size = renderer->GetSize();
            auto bounds = v->actor_->GetBounds();
            for (int i = 0; i < 8; ++i) {
              renderer->SetWorldPoint(bounds[i & 1], bounds[2 + ((i >> 1) & 1)],
                                      bounds[4 + ((i >> 2) & 1)], 1.);
              renderer->WorldToDisplay();
              auto pt = renderer->GetDisplayPoint();
              check(pt[0] >= 0 && pt[0] < size[0] && pt[1] >= 0 &&
                        pt[1] < size[1],
                    "clipped mesh");
            }
          }
          qInfo("E07Z PASS all projected bounding boxes inside the three "
                "viewports");
          qInfo("E07Z PASS real VTK actors and selective linking 1 to 4 "
                "excluding 3");
          qInfo("E07Z PASS four charts, tiling, minimized exclusion, cascade, "
                "shared rename and prune, stable numbers, project reopen and "
                "MCP");
          qInfo("cae_ui_e07_multi PASS");
          return;
        }
        if (scenario == 44) {
          auto desktop = get("viewportDesktop"), front = get("caeActivePane"),
               back = get("caePeerPane");
          auto traceRect = [&](QString key, QWidget *pane) {
            QRect r(pane->mapTo(desktop, QPoint()), pane->size());
            trace << key << "," << r.x() << "," << r.y() << "," << r.width()
                  << "," << r.height() << "\n";
            return r;
          };
          auto exposed = [&](QWidget *pane, QPoint p) {
            auto child = desktop->childAt(p);
            return child && (pane == child || pane->isAncestorOf(child));
          };
          auto verify = [&](QString key, int current, bool mini, bool hidden) {
            auto f = traceRect(key + "-" + QString::number(current), front);
            auto bRect =
                traceRect(key + "-" + QString::number(3 - current), back);
            check(shown() == (current == 1 ? a : b) &&
                      peer->property("curves").toStringList() ==
                          (current == 1 ? b : a) &&
                      chart->isVisible() != mini &&
                      peer->isVisible() != hidden &&
                      qobject_cast<QLabel *>(get("caeViewportTitle"))
                          ->text()
                          .startsWith(QString("视口 %1").arg(current)) &&
                      exposed(front, f.center()),
                  key);
            wait(1080);
            return f;
          };
          auto hit = [&](QString name) {
            auto widget = get(name);
            check(desktop->childAt(widget->mapTo(
                      desktop, widget->rect().center())) == widget,
                  "obscured " + name);
            button(name);
          };
          mark("视口 → 级联。两图等大，当前视口 2 在右下方，视口 1 "
               "的标题栏露在左上方");
          command("viewportCascade");
          QRect lower = verify("cascade", 2, false, false),
                upper = back->geometry();
          check(upper.size() == lower.size() && lower.x() > upper.x() &&
                    lower.y() >= get("caePeerTitle")->height() &&
                    lower.intersects(upper) && exposed(back, {40, 10}),
                "cascade positions");
          mark("单击后方视口 1 的标题。前后顺序交换，Steel-A "
               "移到最前，位置保持");
          hit("caePeerTitle");
          check(verify("activate", 1, false, false) == upper &&
                    back->geometry() == lower,
                "swap positions");
          mark("点最小化。视口 1 缩到绘图区左下方。拖动短标题，再点还原");
          hit("viewportMinimize");
          auto mini = verify("min", 1, true, false);
          check(mini.left() == 0 && mini.bottom() == desktop->rect().bottom() &&
                    mini.height() < 60,
                "mini position");
          auto handle = get("caeViewportTitle");
          auto pos = handle->rect().center(), global = handle->mapToGlobal(pos);
          const QPoint delta(94, -67);
          for (auto kind : {QEvent::MouseButtonPress, QEvent::MouseMove,
                            QEvent::MouseButtonRelease}) {
            auto point =
                kind == QEvent::MouseButtonPress ? global : global + delta;
            QMouseEvent ev(kind, handle->mapFromGlobal(point), point,
                           kind == QEvent::MouseMove ? Qt::NoButton
                                                     : Qt::LeftButton,
                           kind == QEvent::MouseButtonRelease ? Qt::NoButton
                                                              : Qt::LeftButton,
                           Qt::NoModifier);
            QApplication::sendEvent(handle, &ev);
          }
          wait(810);
          check(front->geometry() == mini.translated(delta), "drag mini");
          hit("viewportMinimize");
          check(verify("restore", 1, false, false) == upper,
                "restore original");
          mark("再次最小化，短标题应回到拖动位置。级联和平铺均只重排视口 2");
          hit("viewportMinimize");
          command("viewportCascade");
          check(verify("exclude", 1, true, false) == mini.translated(delta),
                "mini retained");
          command("tileHorizontally");
          check(verify("tile", 1, true, false) == mini.translated(delta),
                "tile exclude");
          mark("从短标题最大化视口 1，随后还原。检查曲线、原窗口大小和位置");
          hit("viewportTile");
          check(verify("max", 1, false, true) == desktop->rect(), "maximize");
          hit("viewportTile");
          check(verify("unmax", 1, false, false) == upper, "unmaximize");
          mark("垂直平铺，从右侧非当前视口的标题栏最小化，再还原视口 2");
          command("tileVertically");
          state("columns", 0, a, b);
          hit("peerMinimize");
          check(!peer->isVisible() && chart->isVisible(), "inactive minimize");
          wait(1050);
          mark("视口列表选中被遮挡的视口 2。用快捷键切回视口 "
               "1，再执行下一视口并还原");
          command("selectViewport2");
          verify("fromList", 2, true, false);
          auto next = views->findChild<QAction *>("viewportNext");
          check(next && !next->shortcut().isEmpty() &&
                    views->findChild<QAction *>("selectViewport2")->isChecked(),
                "list check");
          auto key = next->shortcut()[0];
          for (auto kind : {QEvent::KeyPress, QEvent::KeyRelease}) {
            QKeyEvent ev(kind, key.key(), key.keyboardModifiers());
            QApplication::sendEvent(this, &ev);
          }
          wait(600);
          verify("shortcut", 1, false, true);
          command("viewportNext");
          hit("viewportMinimize");
          verify("peerRestore", 2, false, false);
          command("tileVertically");
          state("retile", 1, b, a);
          mark("两视口都缩成短标题。还原视口 "
               "1，删除另一视口。最后一张图仍可最小化和还原");
          hit("viewportMinimize");
          hit("peerMinimize");
          check(!chart->isVisible() && !peer->isVisible() &&
                    !front->geometry().intersects(back->geometry()),
                "both mini");
          wait(1000);
          hit("peerMinimize");
          verify("bothRestore", 1, false, true);
          command("viewportPrevious");
          verify("previous", 2, true, false);
          hit("viewportDelete");
          hit("viewportMinimize");
          check(!chart->isVisible() && !get("viewportDelete")->isEnabled(),
                "single minimized");
          hit("viewportMinimize");
          check(shown() == a && chart->isVisible() && !back->isVisible() &&
                    !get("viewportDelete")->isEnabled(),
                "last restored");
          wait(1000);
          trace.flush();
          log.close();
          unchanged();
          mark("交换 → MCP 只读自测。核对两条曲线共用的原材料、指派与模型版本");
          module(8);
          QString reason;
          check(start_mcp_bridge(0, &reason), "bridge " + reason);
          auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
          button("caeExchange");
          checkBridge();
          unchanged();
          check(params("Materials")["block"] == "LEFT.BODY RIGHT.BODY",
                "assignment");
          button("caeClose");
          qInfo("E07Y PASS cascade, stacking, minimized drag memory, arrange "
                "exclusion, restore, deletion and MCP");
          qInfo("cae_ui_e07_cascade PASS");
          return;
        }
        mark("点击左侧标题栏。管理器全选并绘制，左侧叠图，右侧保留 Steel-B");
        button("caePeerTitle");
        state("select", 0, a, b);
        open(menu, menu->findChild<QAction *>("xyManagerAction"));
        check(list->selectedItems().size() == 1 &&
                  list->selectedItems().first()->text() == "Steel-A",
              "selection follows current");
        list->selectAll();
        wait(700);
        button("xyPlot");
        button("xyClose");
        state("overlay", 0, ab, b);
        mark("视口 → 水平平铺。最大化上方视口，再点还原。两幅图及排列顺序保持");
        command("tileHorizontally");
        check(canvas->orientation() == Qt::Vertical, "horizontal tiling");
        state("rows", 0, ab, b);
        button("viewportTile");
        state("maximize", 0, ab, b, true);
        button("viewportTile");
        state("restore", 0, ab, b);
        check(canvas->orientation() == Qt::Vertical, "restore order");
        mark("切回垂直平铺，点击右侧曲线图。把共享数据 Steel-B 改名为 "
             "Steel-C，两侧同时更新");
        command("tileVertically");
        button("xyPeerChart");
        state("switch", 1, b, ab);
        open(menu, menu->findChild<QAction *>("xyManagerAction"));
        button("xyRename");
        input("xyNewName", "Steel-C");
        button("xyNameOk");
        button("xyClose");
        state("rename", 1, {"Steel-C"}, {"Steel-A", "Steel-C"});
        mark("右侧返回模型视图，左侧保留叠图。重新绘制 "
             "Steel-C，删除该数据后检查左侧仍有 Steel-A");
        button("xyBack");
        state("mixed", 1, {}, {"Steel-A", "Steel-C"});
        open(plots, plots->actions().last());
        open(menu, menu->findChild<QAction *>("xyManagerAction"));
        button("xyDelete");
        button("xyDeleteOk");
        button("xyClose");
        state("remove", 1, {}, a);
        button("caePeerTitle");
        state("reactivate", 0, a, {});
        mark("视口 → "
             "删除当前视口。恢复单视口模型，最后一个视口禁止删除，Steel-A "
             "留在管理器中");
        command("viewportDeleteCurrent");
        check(viewer_->isVisible() && !chart->isVisible() &&
                  !peer->isVisible() &&
                  !findChild<QLabel *>("caePeerTitle")->isVisible() &&
                  !views->findChild<QAction *>("viewportDeleteCurrent")
                       ->isEnabled(),
              "delete current");
        open(menu, menu->findChild<QAction *>("xyManagerAction"));
        check(list->count() == 1 && list->item(0)->text() == "Steel-A",
              "remaining XY data");
        wait(740);
        button("xyClose");
        check(data.size() == 1 && data["Steel-A"].points == expected,
              "remaining series");
        trace.flush();
        log.close();
        unchanged();
        mark("交换 → MCP 只读自测。核对 Steel "
             "原始六行应力与塑性应变、两实例指派和模型修订号");
        module(8);
        QString reason;
        check(start_mcp_bridge(0, &reason), "bridge " + reason);
        auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
        button("caeExchange");
        checkBridge();
        unchanged();
        check(params("Materials")["block"] == "LEFT.BODY RIGHT.BODY",
              "material assignment");
        button("caeClose");
        qInfo("E07U PASS independent XY panes, current selection, tiling, "
              "maximize, restore, shared rename, deletion, mixed view and MCP");
        qInfo("cae_ui_e07_dual PASS");
        return;
      }
      mark("多选两条曲线并绘制。两组应力相差 30 "
           "MPa，横坐标相同。关闭管理器保留叠图");
      list->selectAll();
      wait(880);
      button("xyPlot");
      check(shown().size() == 2 && shown().contains("Steel-A") &&
                shown().contains("Steel-B"),
            "overlay");
      button("xyClose");
      wait(1750);
      if (scenario == 42) {
        auto colors = [](QWidget *v) {
          return v->property("curveColors").toStringList();
        };
        auto rows = [](QWidget *v) {
          return v->property("legendRows").toStringList();
        };
        auto counts = [](QWidget *v) {
          return v->property("symbolCounts").toList();
        };
        auto listBox = [&] {
          return qobject_cast<QListWidget *>(get("xyCurveList"));
        };
        auto attr = [&](QString key) {
          return qobject_cast<QComboBox *>(get("xyCurve" + key))
              ->currentIndex();
        };
        auto item = [&](int row) {
          auto l = listBox();
          click(l->viewport(), l->visualItemRect(l->item(row)).center());
        };
        auto enter = [&](QString name, QString value) {
          auto field = qobject_cast<QLineEdit *>(get(name));
          field->setFocus();
          field->selectAll();
          QKeyEvent key(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier,
                        value);
          QApplication::sendEvent(field, &key);
          QKeyEvent ret(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
          QApplication::sendEvent(field, &ret);
          wait(540);
        };
        auto changeColor = [&](QString key, QString value) {
          bool changed = false;
          QTimer picker;
          connect(&picker, &QTimer::timeout, &picker, [&] {
            auto d =
                qobject_cast<QColorDialog *>(QApplication::activeModalWidget());
            if (!d)
              return;
            picker.stop();
            d->setCurrentColor(QColor(value));
            changed = true;
            QTimer::singleShot(recording ? 680 : 40, d, &QDialog::accept);
          });
          picker.start(170);
          button(key);
          check(changed, "select color");
        };
        auto context = [&](QString key, QString title) {
          auto matches = results_navigation_tree_->findItems(
              key, Qt::MatchExactly | Qt::MatchRecursive);
          check(matches.size() == 1, "tree " + key);
          auto current = matches.first();
          results_navigation_tree_->setCurrentItem(current);
          results_navigation_tree_->scrollToItem(current);
          wait(640);
          QMenu m;
          build_results_navigation_menu(&m, current);
          check(m.actions().size() == 1 &&
                    m.actions().first()->text().contains(title),
                "menu " + title);
          m.popup(results_navigation_tree_->viewport()->mapToGlobal(
              results_navigation_tree_->visualItemRect(current).center()));
          wait(750);
          click(&m, m.actionGeometry(m.actions().first()).center());
        };
        const QStringList originalColors{"#135cb2", "#c53a20"};
        check(colors(chart) == originalColors &&
                  counts(chart) == QVariantList({6, 6}),
              "defaults");
        mark("双击下方红色线段中部，检查曲线选项只选中 "
             "Steel-B。将线条改为绿色虚线");
        auto area = chart->property("plotArea").toRectF();
        QPoint pos = QPointF(area.left() + area.width() * .375,
                             area.bottom() - area.height() * 67.5 / 120.)
                         .toPoint();
        pointer = mapFromGlobal(chart->mapToGlobal(pos));
        QMouseEvent dbl(QEvent::MouseButtonDblClick, pos,
                        chart->mapToGlobal(pos), Qt::LeftButton, Qt::LeftButton,
                        Qt::NoModifier);
        QApplication::sendEvent(chart, &dbl);
        wait(830);
        auto editor = get("xyCurveEditor");
        check(editor->mapToGlobal(editor->rect().topRight()).x() <
                      chart->mapToGlobal(QPoint(0, 0)).x() &&
                  editor->mapToGlobal(editor->rect().bottomLeft()).y() <
                      mapToGlobal(QPoint(0, height())).y(),
              "editor fit");
        check(listBox()->count() == 2 && listBox()->currentRow() == 1 &&
                  listBox()->selectedItems().size() == 1 &&
                  listBox()->currentItem()->text() == "Steel-B",
              "nearest segment");
        select("xyCurveStyle", 1);
        changeColor("xyCurveLineColor", "#167456");
        mark("符号改为紫色实心方形，大小 11。频率填 0 验证拦截，再填 "
             "2，只显示第 1、3、5 点");
        changeColor("xyCurveSymbolColor", "#bc3483");
        select("xyCurveShape", 7);
        select("xyCurveSize", 10);
        enter("xyCurveFrequency", "0");
        check(qobject_cast<QLabel *>(get("xyCurveError"))
                      ->text()
                      .contains("正整数") &&
                  counts(chart) == QVariantList({6, 6}),
              "frequency zero");
        enter("xyCurveFrequency", "2");
        check(qobject_cast<QLabel *>(get("xyCurveError"))->text().isEmpty() &&
                  counts(chart) == QVariantList({6, 3}),
              "cadence");
        mark("图例文本输入 Shifted，数据名仍为 "
             "Steel-B。全选后检查混合属性，仅统一线宽为 3");
        enter("xyCurveLegend", "Shifted");
        check(rows(chart) == QStringList({"Steel-A", "Shifted"}) &&
                  shown().last() == "Steel-B",
              "legend only");
        listBox()->selectAll();
        wait(890);
        check(
            attr("Style") == -1 && attr("Shape") == -1 && attr("Width") == 1 &&
                qobject_cast<QLineEdit *>(get("xyCurveFrequency"))
                    ->text()
                    .isEmpty() &&
                qobject_cast<QLineEdit *>(get("xyCurveLegend"))
                    ->text()
                    .isEmpty() &&
                qobject_cast<QPushButton *>(get("xyCurveLineColor"))->text() ==
                    "保持原样",
            "mixed fields");
        select("xyCurveWidth", 2);
        item(0);
        check(attr("Width") == 2 && attr("Style") == 0 && attr("Shape") == 0,
              "A width only");
        item(1);
        check(attr("Width") == 2 && attr("Style") == 1 && attr("Shape") == 7,
              "B width only");
        mark("关闭 Steel-B 线条，仅保留符号。多选时显示混合状态，再恢复线条");
        button("xyCurveShow");
        check(!get("xyCurveStyle")->isEnabled() &&
                  get("xyCurveShape")->isEnabled(),
              "line disable");
        listBox()->selectAll();
        wait(800);
        check(qobject_cast<QCheckBox *>(get("xyCurveShow"))->checkState() ==
                  Qt::PartiallyChecked,
              "mixed checkbox");
        button("xyCurveShow");
        button("xyCurveDismiss");
        wait(940);
        const QStringList styled{"#135cb2", "#167456"};
        check(colors(chart) == styled && counts(chart) == QVariantList({6, 3}),
              "retain styles");
        mark("结果树 → XY Plots → 编辑 XY "
             "自动颜色。下移第一项后取消，再打开确认未改变");
        navigation_tabs_->setCurrentIndex(1);
        wait(650);
        context("XY Plots", "自动颜色");
        button("xyAutoDown");
        button("xyAutoCancel");
        context("XY Plots", "自动颜色");
        auto palette = qobject_cast<QListWidget *>(get("xyAutoColors"));
        check(palette->item(0)->text() == originalColors.first(),
              "cancel palette");
        mark("首项前插入橙色，删除再插入。确定后重绘，检查自动配色");
        changeColor("xyAutoBefore", "#c06512");
        button("xyAutoDelete");
        check(palette->count() == 6 &&
                  palette->item(0)->text() == originalColors.first(),
              "delete color");
        changeColor("xyAutoBefore", "#c06512");
        button("xyAutoOk");
        check(colors(chart) == styled, "palette deferred");
        open(menu, menu->findChild<QAction *>("xyManagerAction"));
        list->selectAll();
        button("xyPlot");
        button("xyClose");
        const QStringList revised{"#c06512", "#167456"};
        check(colors(chart) == revised && rows(chart).last() == "Shifted",
              "manual color preserved");
        mark("新建视口。右侧 Steel-B 恢复默认图例并关闭符号，检查左侧");
        open(findChild<QMenu *>("viewportMenu"),
             findChild<QAction *>("viewportCreate"));
        auto peer = get("xyPeerChart");
        context("Curve · Steel-B", "曲线选项");
        check(listBox()->currentRow() == 1, "tree selection");
        button("xyCurveDefault");
        button("xyCurveSymbol");
        check(!get("xyCurveShape")->isEnabled(), "symbol disable");
        button("xyCurveDismiss");
        check(rows(chart).last() == "Steel-B" &&
                  rows(peer).last() == "Shifted" &&
                  counts(chart) == QVariantList({6, 0}) &&
                  counts(peer) == QVariantList({6, 3}),
              "independent appearance");
        wait(1090);
        mark("把 Steel-B 改为 Steel-C。右侧图例更新，左侧保留 Shifted");
        open(menu, menu->findChild<QAction *>("xyManagerAction"));
        click(list->viewport(), list->visualItemRect(list->item(1)).center());
        button("xyRename");
        input("xyNewName", "Steel-C");
        button("xyNameOk");
        button("xyClose");
        button("caePeerTitle");
        check(rows(chart).last() == "Shifted" &&
                  rows(peer).last() == "Steel-C" && colors(chart) == revised &&
                  colors(peer) == revised &&
                  counts(chart) == QVariantList({6, 3}) &&
                  counts(peer) == QVariantList({6, 0}),
              "rename and swap");
        wait(1100);
        QFile report(dir + "/xy-curves.csv");
        check(report.open(QIODevice::WriteOnly), "curve trace");
        QTextStream out(&report);
        out << "viewport,series,legend,line_color,markers\n";
        for (auto v : {chart, peer})
          for (int i = 0; i < 2; ++i)
            out << (v == chart ? 1 : 2) << ","
                << v->property("curves").toStringList()[i] << "," << rows(v)[i]
                << "," << colors(v)[i] << "," << counts(v)[i].toInt() << "\n";
        out.flush();
        report.close();
        mark("曲线选项核对线宽 3。MCP 只读自测核对六行材料与指派");
        open(findChild<QMenu *>("xyOptions"),
             findChild<QAction *>("xyCurveAction"));
        listBox()->selectAll();
        wait(610);
        check(attr("Width") == 2 && attr("Style") == -1, "reopen curve menu");
        button("xyCurveDismiss");
        module(8);
        QString reason;
        check(start_mcp_bridge(0, &reason), "bridge " + reason);
        auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
        button("caeExchange");
        checkBridge();
        unchanged();
        check(data["Steel-A"].points == expected &&
                  data["Steel-C"].points == other &&
                  params("Materials")["block"] == "LEFT.BODY RIGHT.BODY",
              "curve source");
        button("caeClose");
        qInfo("E07X PASS segment hit, mixed selection, line and symbol styles, "
              "frequency, legend, auto colors, rename, viewport isolation and "
              "MCP");
        qInfo("cae_ui_e07_curves PASS");
        return;
      }
      if (scenario == 41) {
        auto region = [](QWidget *v, const char *key) {
          return v->property(key).toRectF();
        };
        auto plotArea = [&] { return region(chart, "plotArea"); };
        auto legendArea = [&] { return region(chart, "legendArea"); };
        auto rows = [](QWidget *v) {
          return v->property("legendRows").toStringList();
        };
        auto mouse = [&](QEvent::Type type, QPoint pos) {
          pointer = mapFromGlobal(chart->mapToGlobal(pos));
          QMouseEvent e(type, pos, chart->mapToGlobal(pos),
                        type == QEvent::MouseMove ? Qt::NoButton
                                                  : Qt::LeftButton,
                        type == QEvent::MouseButtonRelease ? Qt::NoButton
                                                           : Qt::LeftButton,
                        Qt::NoModifier);
          QApplication::sendEvent(chart, &e);
        };
        auto twice = [&](QPointF position) {
          mouse(QEvent::MouseButtonDblClick, position.toPoint());
          mouse(QEvent::MouseButtonRelease, position.toPoint());
          wait(740);
        };
        auto page = [&](int i) {
          auto tabs = qobject_cast<QTabWidget *>(get("xyChartTabs"));
          click(tabs->tabBar(), tabs->tabBar()->tabRect(i).center());
          check(tabs->currentIndex() == i, "tab");
        };
        auto spin = [&](QString name, int value) {
          qobject_cast<QSpinBox *>(get(name))->setValue(value);
          wait(490);
        };
        auto blue = [&](QString name) {
          bool set = false;
          QTimer picker;
          connect(&picker, &QTimer::timeout, &picker, [&] {
            auto d =
                qobject_cast<QColorDialog *>(QApplication::activeModalWidget());
            if (!d)
              return;
            picker.stop();
            d->setCurrentColor(QColor("#2871cd"));
            set = true;
            QTimer::singleShot(recording ? 770 : 50, d, &QDialog::accept);
          });
          picker.start(180);
          button(name);
          check(set, "grid color");
        };
        auto options = findChild<QMenu *>("xyOptions");
        check(rows(chart) == QStringList({"Steel-A", "Steel-B"}) &&
                  !legendArea().intersects(plotArea()),
              "separate legend");
        mark("坐标轴 → X "
             "轴。每个主刻度间隔设置一个次刻度。双击图中空白处打开图表选项");
        button("xyAxisTool");
        spin("xyAxisMinor", 1);
        button("xyAxisDismiss");
        twice(plotArea().topLeft() + QPointF(30, 28));
        auto editor = get("xyChartEditor");
        check(editor->windowTitle() == "图表选项" &&
                  editor->mapToGlobal(editor->rect().topRight()).x() <
                      chart->mapToGlobal(QPoint(0, 0)).x(),
              "grid dialog placement");
        mark("网格显示 → X 与 Y 主要网格线分别选蓝色。打开 X "
             "次要网格线，检查它与次刻度对齐");
        button("xyXMajorShow");
        check(chart->property("xMajor").toInt() == 0 &&
                  chart->property("yMajor").toInt() > 1,
              "hide X only");
        button("xyXMajorShow");
        blue("xyXMajorColor");
        blue("xyYMajorColor");
        button("xyXMinorShow");
        check(chart->property("xMinor").toInt() ==
                      chart->property("xMajor").toInt() - 1 &&
                  chart->property("yMinor").toInt() == 0,
              "minor X");
        mark("网格区域 → 正方形，调整为 75%，自动对齐到右下角");
        page(1);
        select("xyGridSizeMode", 1);
        auto size = qobject_cast<QSlider *>(get("xyGridSize"));
        for (int i : {90, 85, 80, 75}) {
          size->setValue(i);
          wait(240);
        }
        select("xyAlignment", 8);
        button("xyChartDismiss");
        auto square = [&](QWidget *v) {
          auto area = region(v, "plotArea"), box = region(v, "plotAvailable");
          return QLineF(area.bottomRight(), box.bottomRight()).length() < .01 &&
                 qAbs(area.width() - area.height()) < .01 &&
                 qAbs(area.width() - .75 * qMin(box.width(), box.height())) <
                     .01;
        };
        check(square(chart), "square bottom right");
        wait(1020);
        mark("双击图例 → 区域。选择内嵌，显示边框和填充。图例移动到网格内部");
        twice(legendArea().center());
        check(get("xyChartEditor")->windowTitle() == "图表图例选项",
              "legend hit");
        button("xyLegendInset");
        button("xyLegendBorder");
        button("xyLegendFill");
        check(plotArea().contains(legendArea()), "inset");
        mark("内容 → 显示最小值和最大值，标题输入 Steel "
             "(Pa)。对比两组应力及其对应的应变");
        page(1);
        button("xyLegendNumbers");
        input("xyLegendTitle", "Steel (Pa)");
        button("xyChartDismiss");
        const auto printed = rows(chart);
        check(printed.size() == 7 && printed.first() == "Steel (Pa)" &&
                  printed[1] == "Steel-A" && printed[4] == "Steel-B" &&
                  printed[2].contains("2.5e+08") &&
                  printed[3].contains("3.4e+08") &&
                  printed[3].endsWith("0.08") &&
                  printed[5].contains("2.2e+08") &&
                  printed[6].contains("3.1e+08") && printed[6].endsWith("0.08"),
              "legend extrema " + printed.join("/"));
        mark(
            "拖动内嵌图例到右下方。创建第二个视口，核对两侧独立保留位置和极值");
        auto from = legendArea().center(),
             to = plotArea().bottomRight() -
                  QPointF(legendArea().width() / 2 + 9,
                          legendArea().height() / 2 + 10);
        mouse(QEvent::MouseButtonPress, from.toPoint());
        for (int n = 1; n <= 12; ++n) {
          mouse(QEvent::MouseMove, (from + (to - from) * n / 12.).toPoint());
          wait(80);
        }
        mouse(QEvent::MouseButtonRelease, to.toPoint());
        wait(1150);
        check(QLineF(legendArea().center(), to).length() < 2 &&
                  plotArea().contains(legendArea()),
              "drag inset");
        open(findChild<QMenu *>("viewportMenu"),
             findChild<QAction *>("viewportCreate"));
        auto peer = get("xyPeerChart");
        check(square(chart) && square(peer) && rows(peer) == printed &&
                  rows(chart) == printed &&
                  region(peer, "plotArea").contains(region(peer, "legendArea")),
              "copy layout");
        mark("选项 → XY 选项 → "
             "图表。仅右侧改为适应图表，关闭主要和次要网格线，隐藏右侧图例");
        open(options, options->findChild<QAction *>("xyChartAction"));
        button("xyXMajorShow");
        button("xyYMajorShow");
        button("xyXMinorShow");
        page(1);
        select("xyGridSizeMode", 0);
        button("xyChartDismiss");
        button("xyLegendTool");
        button("xyLegendVisible");
        button("xyChartDismiss");
        check(legendArea().isEmpty() && rows(chart).empty() &&
                  plotArea() == region(chart, "plotAvailable") &&
                  chart->property("xMajor").toInt() == 0 &&
                  chart->property("yMajor").toInt() == 0 &&
                  chart->property("xMinor").toInt() == 0 && square(peer) &&
                  rows(peer) == printed,
              "isolate display");
        wait(1350);
        button("caePeerTitle");
        button("viewportTile");
        wait(1150);
        check(square(chart) && rows(chart) == printed &&
                  QLineF(legendArea().center(), to).length() < 2,
              "maximize after drag");
        button("viewportTile");
        check(square(chart) && rows(chart) == printed && rows(peer).empty() &&
                  chart->property("xMinor").toInt() > 0,
              "restore independent displays");
        QFile report(dir + "/xy-legend.txt");
        check(report.open(QIODevice::WriteOnly), "legend receipt");
        QTextStream out(&report);
        out << printed.join("\n") << "\n";
        out.flush();
        report.close();
        mark("交换 → MCP "
             "只读自测。核对原始六行材料数据以及两个实例的材料指派，绘图不更改"
             "模型版本");
        module(8);
        QString reason;
        check(start_mcp_bridge(0, &reason), "bridge " + reason);
        auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
        button("caeExchange");
        checkBridge();
        unchanged();
        check(data["Steel-A"].points == expected &&
                  data["Steel-B"].points == other &&
                  params("Materials")["block"] == "LEFT.BODY RIGHT.BODY",
              "material source");
        button("caeClose");
        qInfo("E07W PASS grid lines, square placement, inset drag, extrema, "
              "dual chart visibility, maximize, restore and MCP");
        qInfo("cae_ui_e07_chart PASS");
        return;
      }
      QFile f(dir + "/xy-pairs.csv");
      check(f.open(QIODevice::WriteOnly), "save points");
      QTextStream text(&f);
      text << "strain,Steel-A_Pa,Steel-B_Pa\n";
      for (int i = 0; i < 6; ++i)
        text << formatMaterialNumber(data["Steel-A"].points[i].x()) << ","
             << formatMaterialNumber(data["Steel-A"].points[i].y()) << ","
             << formatMaterialNumber(data["Steel-B"].points[i].y()) << "\n";
      text.flush();
      f.close();
      mark("结果树 → XYData。双击 Steel-B "
           "单独绘制。返回模型视图，保存并重开工程");
      navigation_tabs_->setCurrentIndex(1);
      wait(650);
      auto items = results_navigation_tree_->findItems(
          "Steel-B", Qt::MatchExactly | Qt::MatchRecursive);
      check(items.size() == 1 && items.first()->parent()->text(0) == "XYData",
            "tree item");
      results_navigation_tree_->setCurrentItem(items.first());
      results_navigation_tree_->scrollToItem(items.first());
      wait(650);
      auto treeView = results_navigation_tree_->viewport();
      auto pos =
          results_navigation_tree_->visualItemRect(items.first()).center();
      click(treeView, pos);
      QMouseEvent twice(QEvent::MouseButtonDblClick, pos,
                        treeView->mapToGlobal(pos), Qt::LeftButton,
                        Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(treeView, &twice);
      QMouseEvent release(QEvent::MouseButtonRelease, pos,
                          treeView->mapToGlobal(pos), Qt::LeftButton,
                          Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent(treeView, &release);
      wait(1200);
      check(shown() == QStringList{"Steel-B"}, "tree plot");
      button("xyBack");
      check(viewer_->isVisible() && !chart->isVisible(),
            "viewport restoration");
      unchanged();
      check(save_project(project_path_), "save");
      QFile project(project_path_);
      check(project.open(QIODevice::ReadOnly), "check project");
      auto bytes = project.readAll();
      project.close();
      check(!bytes.contains("Steel-A") && !bytes.contains("Steel-B") &&
                load_project(project_path_) && data.size() == 2,
            "session only");
      module(11);
      mark("同一会话重开后查看两条曲线。取消一次删除，再删除 Steel-B，保留 "
           "Steel-A");
      open(menu, menu->findChild<QAction *>("xyManagerAction"));
      check(list->count() == 2, "reopened manager");
      auto target = list->findItems("Steel-B", Qt::MatchExactly).first();
      click(list->viewport(), list->visualItemRect(target).center());
      button("xyPlot");
      check(shown() == QStringList{"Steel-B"}, "replot after reload");
      button("xyDelete");
      button("xyDeleteCancel");
      check(data.size() == 2 && chart->isVisible(), "cancel delete");
      button("xyDelete");
      button("xyDeleteOk");
      check(viewer_->isVisible() && !chart->isVisible() && data.size() == 1 &&
                plots->actions().size() == 1 &&
                plots->actions().first()->data() == "Steel-A",
            "delete");
      button("xyClose");
      mark("交换 → MCP 只读自测。核对原材料 6 组点及两个实例的指派，XY "
           "曲线未写入工程");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      check(params("Materials")["cae_behavior"] == original["cae_behavior"] &&
                params("Materials")["block"] == "LEFT.BODY RIGHT.BODY",
            "unchanged materials");
      button("caeClose");
      qInfo("E07T PASS six XY pairs, visible axes, duplicate guard, copy, "
            "rename, incomplete edit, overlay, results tree, model restore, "
            "session-only reload, deletion and MCP");
      qInfo("cae_ui_e07_xy PASS");
      return;
    }
    if (scenario == 37) {
      mark("文件 → 导入模型。选择 e07-fields.inp。核对塑性和幂律各 14 "
           "个场变量，源单位选 MPa");
      importDeck(src, "e07-fields.inp");
      auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
      check(report->toPlainText().count("场变量 14") == 2 &&
                report->find("场变量 14"),
            report->toPlainText());
      select("inpModelE", 2);
      wait(900);
      button("inpModelOk");
      wait(890);
      module(2);
      auto inspect = [&](bool changed) {
        auto mat = params("Materials");
        const auto law = mat["cae_behavior"].toMap(),
                   child = law["rate_dependent"].toMap();
        auto base = law["data"].toString().split('\n'),
             rate = child["data"].toString().split('\n');
        QString tail = ", 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14";
        if (changed)
          tail += ", 15";
        QString values =
            ", 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, ";
        check(mat["block"] == "LEFT.BODY RIGHT.BODY" &&
                  law["plastic_fields"].toInt() == (changed ? 15 : 14) &&
                  !law["plastic_temperature"].toBool() &&
                  base == QStringList{"250000000, 0" + tail,
                                      "280000000, 0.1" + tail} &&
                  child["fields"].toInt() == 14 &&
                  child["temperature"].toBool() &&
                  rate == QStringList{"40, 5, 20" + values + "24",
                                      "60, 4, 200" + values +
                                          (changed ? "25" : "24")},
              "field values " + base.join("|") + " / " + rate.join("|"));
        auto request = scope();
        request["kind"] = "Materials";
        auto objects =
            native_model_rpc("cae_model_read", request)["objects"].toArray();
        check(objects.size() == 1 &&
                  objects.first()
                          .toObject()["params"]
                          .toObject()["cae_behavior"]
                          .toObject() == QJsonObject::fromVariantMap(law),
              "MCP field values");
        auto in = MooseInputGenerator::generate(generator_input());
        check(in.errors.join(" ").contains("MOOSE 接口不支持") &&
                  !in.materials.contains("ComputeIsotropicElasticityTensor"),
              "solver guard");
      };
      inspect(false);
      auto edit = [&] {
        model_tree_->setCurrentItem(find_root_item("Materials")->child(0));
        wait(540);
        button("editElastic");
        return qobject_cast<QTableWidget *>(get("plasticTable"));
      };
      auto locate = [&](QTableWidget *t, int row, int visual) {
        int c = t->horizontalHeader()->logicalIndex(visual - 1);
        check(c >= 0 && !t->isColumnHidden(c),
              "visible column " + QString::number(visual));
        auto idx = t->model()->index(row, c);
        t->scrollTo(idx);
        wait(400);
        click(t->viewport(), t->visualRect(idx).center());
        return c;
      };
      auto context = [&](QTableWidget *t, QString action) {
        auto pos = t->visualRect(t->currentIndex()).center();
        QContextMenuEvent e(QContextMenuEvent::Mouse, pos,
                            t->viewport()->mapToGlobal(pos));
        QApplication::sendEvent(t->viewport(), &e);
        wait(820);
        auto m = qobject_cast<QMenu *>(get("materialTableMenu"));
        auto a = m->findChild<QAction *>(action);
        check(a && a->isEnabled(), action);
        click(m, m->actionGeometry(a).center());
      };
      mark("属性 → 编辑 Steel。定位第 14 个场变量。把场变量数暂减至 5，再输入 "
           "15，检查原值保留");
      auto grid = edit();
      auto fields = qobject_cast<QSpinBox *>(get("plasticFields"));
      auto last = locate(grid, 0, 16);
      check(grid->item(0, last)->text() == "14" && fields->value() == 14,
            "last imported field");
      fields->setValue(5);
      wait(730);
      check(grid->isColumnHidden(last), "hidden tail");
      fields->setFocus();
      fields->selectAll();
      for (int k : {1, 5}) {
        QKeyEvent key(QEvent::KeyPress, Qt::Key_0 + k, Qt::NoModifier,
                      QString::number(k));
        QApplication::sendEvent(fields, &key);
      }
      QKeyEvent commitFields(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier,
                             "\r");
      QApplication::sendEvent(fields, &commitFields);
      wait(720);
      check(fields->value() == 15 && !grid->isColumnHidden(last) &&
                grid->item(0, last)->text() == "14",
            "field drafts " + fields->text() + " / " +
                QString::number(fields->value()) + " / " +
                QString::number(last));
      mark("右键第 1 行第 16 列 → 从文件读取。起点默认取所点单元格，选择 "
           "e07-fields.txt");
      locate(grid, 0, 16);
      context(grid, "materialReadFile");
      auto col = qobject_cast<QSpinBox *>(get("asciiColumn"));
      check(col->value() == 16 &&
                qobject_cast<QSpinBox *>(get("asciiRow"))->value() == 1,
            "ASCII start");
      input("asciiPath", src + "e07-fields.txt");
      wait(830);
      mark("试从第 17 列读两列，检查越界拦截。改回第 16 列，向两行写入 14 和 "
           "15");
      col->stepUp();
      button("asciiOk");
      int added = grid->horizontalHeader()->logicalIndex(16);
      check(
          qobject_cast<QLabel *>(get("asciiError"))->text().contains("超出") &&
              !grid->item(0, added),
          "atomic read");
      wait(710);
      col->stepDown();
      button("asciiOk");
      locate(grid, 1, 17);
      check(grid->item(1, added) && grid->item(1, added)->text() == "15",
            "ASCII tail");
      wait(770);
      mark("子选项 → 应变率相关。幂律仍为 14 "
           "个场变量。用箭头增减一列，检查原列未覆盖");
      auto tool = qobject_cast<QToolButton *>(get("plasticOptions"));
      auto menu = tool->menu();
      auto action = menu->findChild<QAction *>("plasticRateDependent");
      menu->popup(tool->mapToGlobal(QPoint(0, tool->height())));
      wait(700);
      click(menu, menu->actionGeometry(action).center());
      auto rate = qobject_cast<QTableWidget *>(get("rateTable"));
      auto n = qobject_cast<QSpinBox *>(get("rateFields"));
      check(n->value() == 14, "rate fields");
      n->stepUp();
      wait(640);
      n->stepDown();
      int finalCol = locate(rate, 1, 17);
      check(rate->isColumnHidden(17) && rate->item(1, finalCol)->text() == "24",
            "rate draft");
      mark("将第 2 行最后一个场变量改成 "
           "25，按回车追加空行。右键删除新行，确认子选项");
      rate->editItem(rate->item(1, finalCol));
      wait(450);
      auto box = rate->findChild<QLineEdit *>();
      check(box && box->isVisible(), "rate editor");
      box->selectAll();
      box->insert("25");
      QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, "\r");
      QApplication::sendEvent(box, &enter);
      wait(850);
      check(rate->rowCount() == 3 && rate->currentRow() == 2 &&
                rate->currentColumn() == 0 &&
                rate->item(1, finalCol)->text() == "25",
            "advance last cell");
      context(rate, "materialDeleteRows");
      check(rate->rowCount() == 2, "delete appended row");
      button("rateOk");
      button("materialOk");
      inspect(true);
      mark("指派 → 属性关键字。每行最多 8 "
           "项。塑性温度占位留空，幂律保留温度，核对最后一行");
      button("previewInput");
      auto preview = qobject_cast<QPlainTextEdit *>(get("propertyInput"));
      auto cards = preview->toPlainText();
      check(cards.contains("*PLASTIC, DEPENDENCIES=15\n250000000, 0, , 1, 2, "
                           "3, 4, 5\n6, 7, 8, 9, 10, 11, 12, 13\n14, 15") &&
                cards.contains(
                    "*RATE DEPENDENT, TYPE=POWER LAW, DEPENDENCIES=14") &&
                cards.contains("60, 4, 200, 11, 12, 13, 14, 15\n16, 17, 18, "
                               "19, 20, 21, 22, 23\n25") &&
                cards.count("*SOLID SECTION") == 2,
            cards);
      QFile f(dir + "/fields-preview.inp");
      auto bytes = cards.trimmed().toUtf8() + "\n";
      check(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(),
            "fields preview");
      f.close();
      wait(1420);
      preview->find("POWER LAW");
      wait(1310);
      button("previewClose");
      mark("保存重开。核对场变量 6 和 15。试将列数改为 1 后取消，保留原表");
      check(save_project(project_path_) && load_project(project_path_),
            "reload");
      module(2);
      grid = edit();
      auto sixth = locate(grid, 0, 8);
      check(sixth != 9 && grid->item(0, sixth)->text() == "6" &&
                grid->isColumnHidden(9),
            "range isolation");
      locate(grid, 0, 17);
      check(grid->item(0, added)->text() == "15", "reopen");
      qobject_cast<QSpinBox *>(get("plasticFields"))->setValue(1);
      wait(840);
      button("materialOkCancel");
      inspect(true);
      mark("交换 → MCP 只读自测。核对两实例、塑性 15 个场变量和幂律 14 "
           "个场变量");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      inspect(true);
      button("caeClose");
      qInfo(
          "E07S PASS 14/15 fields, numeric input, ASCII offset and overflow, "
          "Enter and delete, preview, reopen, rollback, solver guard and MCP");
      qInfo("cae_ui_e07_fields PASS");
      return;
    }
    if (scenario == 36) {
      mark("文件 → 导入模型。打开 e07-buffers.inp。Steel 含 25 "
           "条速率曲线，源单位选 MPa");
      importDeck(src, "e07-buffers.inp");
      select("inpModelE", 2);
      wait(840);
      button("inpModelOk");
      wait(890);
      module(2);
      auto inspect = [&](int zero, int middle, int last,
                         bool conflict = false) {
        const auto mat = params("Materials");
        const auto law = mat["cae_behavior"].toMap();
        const auto rows = law["data"].toString().split('\n');
        check(mat["block"] == "LEFT.BODY RIGHT.BODY" && rows.size() == 50 &&
                  rows[0] == QString::number(zero * 1000000) + ", 0, 0" &&
                  rows[24] == QString::number(middle * 1000000) + ", 0, 12" &&
                  rows[48] == QString::number(last * 1000000) + ", 0, 24" &&
                  law.contains("keyword_conflicts") == conflict,
              "rates " + rows.value(0) + " | " + rows.value(24) + " | " +
                  rows.value(48));
        auto request = scope();
        request["kind"] = "Materials";
        auto objects =
            native_model_rpc("cae_model_read", request)["objects"].toArray();
        check(objects.size() == 1 &&
                  objects.first()
                          .toObject()["params"]
                          .toObject()["cae_behavior"]
                          .toObject() == QJsonObject::fromVariantMap(law),
              "MCP keyword merge");
        auto input = MooseInputGenerator::generate(generator_input());
        check(input.errors.join(" ").contains(conflict ? "*Conflicts"
                                                       : "MOOSE 接口不支持") &&
                  !input.materials.contains("ComputeIsotropicElasticityTensor"),
              "solver guard");
      };
      auto keywords = [&] {
        auto menu = findChild<QMenu *>("modelKeywords");
        check(menu != nullptr, "keyword menu");
        menu->popup(mapToGlobal(QPoint(120, 125)));
        wait(740);
        QAction *action = nullptr;
        for (auto a : menu->actions())
          if (a->text() == active_model_name_)
            action = a;
        check(action != nullptr, "active model");
        click(menu, menu->actionGeometry(action).center());
        wait(620);
        auto n = qobject_cast<QSpinBox *>(get("keywordBuffer"));
        check(n && n->maximum() == 3, "buffer count");
        return n;
      };
      auto current = [&] {
        auto grid = qobject_cast<QPlainTextEdit *>(get("keywordBlock"));
        check(grid != nullptr, "buffer content");
        return grid->toPlainText();
      };
      auto fill = [&](QString text) {
        auto e = qobject_cast<QPlainTextEdit *>(get("keywordBlock"));
        click(e->viewport(), {16, 12});
        e->selectAll();
        e->insertPlainText(text);
        e->moveCursor(QTextCursor::Start);
        wait(830);
      };
      auto property = [&](int row, QString value) {
        model_tree_->setCurrentItem(find_root_item("Materials")->child(0));
        wait(520);
        button("editElastic");
        auto grid = qobject_cast<QTableWidget *>(get("plasticTable"));
        check(grid->rowCount() == 50 &&
                  grid->item(0, 0)->text() == "250000000" &&
                  grid->item(48, 0)->text() == "274000000" &&
                  get("materialKeywordHint")->isVisible(),
              "model values");
        auto item = grid->item(row, 0);
        grid->scrollToItem(item);
        wait(790);
        click(grid->viewport(), grid->visualItemRect(item).center());
        item->setText(value);
        wait(820);
        button("materialOk");
      };
      inspect(250, 262, 274);
      mark("模型 → 编辑关键字。缓冲区 1 将零速率屈服应力由 250 改为 252 MPa");
      auto n = keywords();
      check(n->value() == 1 && !get("keywordFirst")->isEnabled(), "first page");
      const auto original = current();
      const auto start = QString(original).replace("250000000", "252000000");
      fill(start);
      mark("跳到末页。将速率 24 的屈服应力从 274 改成 276 "
           "MPa，再回到首页核对草稿");
      button("keywordLast");
      check(n->value() == 3 && current().contains("RATE=24") &&
                !get("keywordLast")->isEnabled(),
            "last page");
      const auto end = current().replace("274000000", "276000000");
      fill(end);
      button("keywordFirst");
      check(current() == start, "retained first");
      wait(640);
      mark(
          "输入缓冲区 2，试填负应力。切到末页点确定，应自动定位错误的第 13 块");
      n->setFocus();
      n->selectAll();
      QKeyEvent two(QEvent::KeyPress, Qt::Key_2, Qt::NoModifier, "2");
      QApplication::sendEvent(n, &two);
      wait(370);
      QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, "\r");
      QApplication::sendEvent(n, &enter);
      wait(680);
      check(current().contains("RATE=12") && n->value() == 2, "middle page");
      inspect(250, 262, 274);
      auto middle = current();
      fill(QString(middle).replace("262000000", "-1"));
      button("keywordLast");
      check(current() == end, "retained last");
      button("keywordOk");
      check(n->value() == 2 && qobject_cast<QLabel *>(get("caeMessage"))
                                   ->text()
                                   .contains("第 13 块"),
            "redirect to error");
      inspect(250, 262, 274);
      wait(800);
      mark("放弃第 13 块修改，保留首页和末页两条曲线。确定后检查 MCP 回读");
      button("keywordDiscard");
      check(current() == middle, "discard one");
      button("keywordOk");
      inspect(252, 262, 276);
      mark("属性 → 编辑 Steel。模型生成值与关键字修改分开显示。将速率 12 "
           "的应力改成 265 MPa，自动合并");
      property(24, "265000000");
      inspect(252, 265, 276);
      mark("再次编辑材料，将速率 24 的应力改成 278 MPa。与已保存的 276 MPa "
           "发生冲突");
      property(48, "278000000");
      wait(1070);
      button("keywordWarningOk");
      inspect(250, 265, 278, true);
      mark("保存并重开。编辑关键字自动定位末页。对照两个版本，未清除冲突标记时"
           "不可确认");
      check(save_project(project_path_) && load_project(project_path_),
            "reload conflict");
      inspect(250, 265, 278, true);
      module(2);
      n = keywords();
      check(n->value() == 3 && current().count("*Conflicts") == 2 &&
                current().contains("278000000") && current().contains(end),
            "marked conflict");
      wait(1350);
      button("keywordOk");
      check(qobject_cast<QLabel *>(get("caeMessage"))
                ->text()
                .contains("*Conflicts"),
            "unresolved");
      wait(720);
      mark("保留 276 MPa 版本并删除标记。首页仍为 252 "
           "MPa。确认后核对属性关键字");
      fill(end);
      button("keywordFirst");
      check(current() == start, "first carried");
      wait(720);
      button("keywordOk");
      inspect(252, 265, 276);
      button("previewInput");
      auto preview = qobject_cast<QPlainTextEdit *>(get("propertyInput"));
      auto cards = preview->toPlainText();
      check(cards.count("*PLASTIC") == 25 && cards.contains(start) &&
                cards.contains(end) && cards.contains("265000000, 0") &&
                !cards.contains("*Conflicts") && preview->find("276000000"),
            cards);
      QFile f(dir + "/buffer-preview.inp");
      auto bytes = cards.trimmed().toUtf8() + "\n";
      check(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(),
            "preview");
      f.close();
      wait(1240);
      button("previewClose");
      mark("再保存重开。放弃全部编辑可恢复模型值 250、265 和 278 "
           "MPa。取消操作，保留合并结果");
      check(save_project(project_path_) && load_project(project_path_),
            "resolved reload");
      module(2);
      n = keywords();
      button("keywordReset");
      check(current() == original, "reset first");
      n->setValue(2);
      wait(720);
      check(current().contains("265000000"), "reset middle");
      button("keywordLast");
      check(current().contains("278000000"), "reset last");
      wait(740);
      button("keywordCancel");
      inspect(252, 265, 276);
      mark("交换 → MCP 只读自测。检查 25 条曲线和两实例指派，确认无遗留冲突");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      inspect(252, 265, 276);
      button("caeClose");
      qInfo("E07R PASS 3 buffers, 25 rate curves, cross-buffer validation, "
            "property merge, conflict persistence, resolution, reset, solver "
            "guard and MCP");
      qInfo("cae_ui_e07_buffers PASS");
      return;
    }
    if (scenario == 35) {
      mark("文件 → 导入模型。打开 "
           "e07-recovery.inp，确认双背应力和静态回复。源单位选 MPa");
      importDeck(src, "e07-recovery.inp");
      auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
      check(report->find("背应力 2 · 静态回复"), report->toPlainText());
      select("inpModelE", 2);
      wait(920);
      button("inpModelOk");
      wait(890);
      module(2);
      auto inspect = [&](bool modified) {
        const auto mat = params("Materials");
        const auto law = mat["cae_behavior"].toMap();
        auto rate = law["rate_dependent"].toMap();
        check(law["plastic_static_recovery"].toBool() &&
                  law["plastic_backstresses"] == 2 &&
                  mat["block"] == "LEFT.BODY RIGHT.BODY" &&
                  law["data"] ==
                      QString("250000000, 15000000000, 120, 0.01, %1, 3, "
                              "2500000000, 2, 0.02, 60000000, 4, 300")
                          .arg(modified ? 95000000 : 90000000) &&
                  law.contains("keyword_base") == modified &&
                  (modified ? (rate["type"] == "CHABOCHE" &&
                               rate["data"] == "1, 120000000, 5, 300")
                            : rate.empty()),
              "recovery data " + law["data"].toString() + " / " +
                  rate["data"].toString());
        auto input = MooseInputGenerator::generate(generator_input());
        check(input.errors.join(" ").contains("MOOSE 接口不支持") &&
                  !input.materials.contains("ComputeIsotropicElasticityTensor"),
              "solver guard");
        auto request = scope();
        request["kind"] = "Materials";
        auto objects =
            native_model_rpc("cae_model_read", request)["objects"].toArray();
        check(objects.size() == 1 &&
                  objects.first()
                          .toObject()["params"]
                          .toObject()["cae_behavior"]
                          .toObject() == QJsonObject::fromVariantMap(law),
              "MCP keyword behavior");
      };
      auto keywords = [&] {
        auto menu = findChild<QMenu *>("modelKeywords");
        check(menu != nullptr, "model keyword submenu");
        menu->popup(mapToGlobal(QPoint(120, 125)));
        wait(750);
        QAction *action = nullptr;
        for (auto a : menu->actions())
          if (a->text() == active_model_name_)
            action = a;
        check(action != nullptr, "active model");
        click(menu, menu->actionGeometry(action).center());
        wait(540);
        return qobject_cast<QPlainTextEdit *>(get("keywordBlock"));
      };
      auto added = [&]() -> QPlainTextEdit * {
        for (auto e : findChildren<QPlainTextEdit *>("keywordBlock"))
          if (e->isVisible() && e->property("added").toBool())
            return e;
        return nullptr;
      };
      auto fill = [&](QPlainTextEdit *e, QString text) {
        check(e != nullptr, "missing keyword block");
        click(e->viewport(), {16, 12});
        e->selectAll();
        e->insertPlainText(text);
        e->moveCursor(QTextCursor::Start);
        wait(830);
      };
      inspect(false);
      mark("属性 → 编辑 "
           "Steel。检查关键字管理提示，取消后从模型菜单选择编辑关键字");
      model_tree_->setCurrentItem(find_root_item("Materials")->child(0));
      wait(480);
      button("editElastic");
      check(qobject_cast<QLabel *>(get("materialKeywordHint"))
                ->text()
                .contains("编辑关键字"),
            "keyword hint");
      wait(1080);
      button("materialOkCancel");
      mark("模型 → 编辑关键字 → 当前模型。将第一组 R̄ 改成 "
           "0，确认无效参数被拦截");
      auto base = keywords();
      const auto original = base->toPlainText();
      check(original.contains("STATIC RECOVERY") &&
                !get("keywordRemove")->isEnabled(),
            "generated block");
      fill(base, QString(original).replace("90000000", "0"));
      const auto unchanged = model_session_.revision();
      button("keywordOk");
      check(qobject_cast<QLabel *>(get("caeMessage"))
                ->text()
                .contains("静态回复参数"),
            "reject R");
      check(model_session_.revision() == unchanged &&
                qobject_cast<QLabel *>(get("caeMessage"))
                    ->text()
                    .contains("第 1 块第 2～3 行"),
            "block error location");
      inspect(false);
      wait(880);
      mark(
          "放弃编辑，核对原值。下方插入 Chaboche 应变率卡，蓝色新增块可以移除");
      button("keywordDiscard");
      check(base->toPlainText() == original &&
                !qobject_cast<QLabel *>(get("caeMessage"))
                     ->text()
                     .contains("静态回复参数"),
            "discard");
      button("keywordAdd");
      const QString ch = "*RATE DEPENDENT, TYPE=CHABOCHE\n1, 120000000, 5, 300";
      fill(added(), ch);
      button("keywordRemove");
      check(!added(), "remove");
      wait(650);
      mark("修改生成块并插入速率卡，取消整个窗口。通过 MCP 检查模型未变");
      const auto edited = QString(original).replace("90000000", "95000000");
      fill(base, edited);
      button("keywordAdd");
      fill(added(), ch);
      button("keywordCancel");
      inspect(false);
      mark("重新打开。将第一组 R̄ 改为 95 MPa，插入 K 为 120 MPa 的 Chaboche "
           "卡，确定");
      base = keywords();
      check(base->toPlainText() == original && !added(), "cancel");
      fill(base, edited);
      button("keywordAdd");
      fill(added(), ch);
      button("keywordOk");
      inspect(true);
      mark("属性 → 属性关键字。核对两组背应力的跨行顺序、温度和新增应变率卡");
      button("previewInput");
      auto preview = qobject_cast<QPlainTextEdit *>(get("propertyInput"));
      auto cards = preview->toPlainText();
      check(cards.contains(edited + "\n" + ch) &&
                cards.count("*SOLID SECTION") == 2 && preview->find("95000000"),
            cards);
      QFile f(dir + "/keyword-preview.inp");
      auto bytes = cards.trimmed().toUtf8() + "\n";
      check(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(),
            "preview");
      f.close();
      wait(1450);
      button("previewClose");
      mark("保存重开。检查修改块和新增块。放弃全部编辑，核对原始块，再取消以保"
           "留已保存的修改");
      check(save_project(project_path_) && load_project(project_path_),
            "reload");
      inspect(true);
      module(2);
      base = keywords();
      check(base->toPlainText() == edited && added() &&
                added()->toPlainText() == ch,
            "reload blocks");
      wait(810);
      button("keywordReset");
      check(
          qobject_cast<QPlainTextEdit *>(get("keywordBlock"))->toPlainText() ==
                  original &&
              !added(),
          "discard all");
      wait(810);
      button("keywordCancel");
      inspect(true);
      mark("交换 → MCP 只读自测。回读静态回复、Chaboche "
           "和两个实体截面的材料指派");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      inspect(true);
      button("caeClose");
      qInfo("E07Q PASS keyword editor, recovery, Chaboche, remove, discard, "
            "cancel, reload, solver guard and MCP");
      qInfo("cae_ui_e07_keywords PASS");
      return;
    }
    if (scenario == 33 || scenario == 34) {
      const bool jc = scenario == 33;
      if (!jc) {
        mark("文件 → 导入模型。选择 e07-rate.inp，核对 Steel "
             "的两行幂律参数，源单位选 MPa");
        importDeck(src, "e07-rate.inp");
      } else {
        mark("文件 → 导入模型。选择 "
             "e07-johnson-cook.inp，核对硬化和应变率，源单位选 MPa");
        importDeck(src, "e07-johnson-cook.inp");
      }
      auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
      check(report->find(jc ? "Johnson-Cook 硬化 · 应变率相关"
                            : "应变率相关 · 幂律 · 2 行") &&
                !report->toPlainText().contains("未导入 *RATE"),
            report->toPlainText());
      select("inpModelE", 2);
      wait(920);
      button("inpModelOk");
      wait(890);
      module(2);
      auto inspect = [&](QString b, QString rateLaw) {
        auto mat = params("Materials");
        const auto law = mat["cae_behavior"].toMap();
        if (!jc) {
          const auto child = law["rate_dependent"].toMap();
          check(mat["block"] == "LEFT.BODY RIGHT.BODY" &&
                    law["data"] == "250000000, 0\n280000000, 0.1" &&
                    child["type"] == b && child["temperature"].toBool() &&
                    child["fields"].toInt() == 1 && child["data"] == rateLaw &&
                    !law.contains("plastic_rate") &&
                    !law.contains("plastic_johnson_rate"),
                "Steel rate data");
        } else
          check(mat["block"] == "LEFT.BODY RIGHT.BODY" &&
                    law["plastic_hardening"] == "JOHNSON COOK" &&
                    law["data"] == "350000000, " + b + ", 0.3, 1.1, 1500, 20" &&
                    law["plastic_johnson_rate"] == rateLaw &&
                    !law.contains("cyclic_hardening"),
                "Steel Johnson-Cook");
        auto in = MooseInputGenerator::generate(generator_input());
        check(in.errors.join(" ").contains("MOOSE 接口不支持") &&
                  !in.materials.contains("ComputeIsotropicElasticityTensor"),
              "solver guard");
        auto request = scope();
        request["kind"] = "Materials";
        auto objects =
            native_model_rpc("cae_model_read", request)["objects"].toArray();
        check(objects.size() == 1 &&
                  objects.first()
                          .toObject()["params"]
                          .toObject()["cae_behavior"]
                          .toObject() == QJsonObject::fromVariantMap(law),
              "MCP hardening and rate");
      };
      auto edit = [&] {
        model_tree_->setCurrentItem(find_root_item("Materials")->child(0));
        wait(550);
        button("editElastic");
        if (!jc) {
          check(!get("plasticRate")->isEnabled(), "exclusive rate inputs");
          return qobject_cast<QTableWidget *>(get("plasticTable"));
        }
        auto t = qobject_cast<QTableWidget *>(get("plasticJohnsonTable"));
        check(t->columnCount() == 6 && t->item(0, 0)->text() == "350000000" &&
                  t->item(0, 5)->text() == "20" &&
                  qobject_cast<QComboBox *>(get("plasticHardening"))
                          ->currentData() == "JOHNSON COOK",
              "Johnson columns");
        return t;
      };
      auto entry = [&](QTableWidget *t, int col, QString value, int row = 0) {
        auto item = t->item(row, col);
        check(item != nullptr, "missing rate cell");
        click(t->viewport(), t->visualItemRect(item).center());
        item->setText(value);
        wait(620);
      };
      auto rateMenu = [&](bool remove = false) {
        auto tool = qobject_cast<QToolButton *>(get("plasticOptions"));
        auto menu = tool->menu();
        auto action = menu->findChild<QAction *>(
            remove ? "plasticRemoveRate" : "plasticRateDependent");
        menu->popup(tool->mapToGlobal(QPoint(0, tool->height())));
        wait(680);
        check(action && action->isVisible() && action->isEnabled() &&
                  !menu->findChild<QAction *>("plasticCyclic")->isVisible(),
              "rate action");
        click(menu, menu->actionGeometry(action).center());
        return remove ? nullptr
                      : qobject_cast<QTableWidget *>(
                            get(jc ? "johnsonRateTable" : "rateTable"));
      };
      if (!jc) {
        const QString power = "40, 5, 20, 1\n60, 4, 200, 1",
                      ratios = "1, 0, 20, 1\n1.25, 10, 20, 1";
        inspect("POWER LAW", power);
        mark("属性 → 编辑 Steel → 子选项 → "
             "应变率相关。检查两个温度下的幂律参数和场变量");
        edit();
        auto grid = rateMenu();
        auto method = qobject_cast<QComboBox *>(get("rateMethod"));
        check(method->count() == 3 && method->currentData() == "POWER LAW" &&
                  grid->rowCount() == 2 && grid->item(1, 0)->text() == "60" &&
                  grid->item(1, 2)->text() == "200" && !grid->isColumnHidden(3),
              "power sheet");
        wait(950);
        mark("试填 D 为 0，检查提示。改为 45，再切到 Johnson-Cook 查看 C "
             "和参考应变率");
        entry(grid, 0, "0");
        button("rateOk");
        check(
            qobject_cast<QLabel *>(get("rateError"))->text().contains("须为正"),
            "invalid D");
        wait(680);
        entry(grid, 0, "45");
        select("rateMethod", 2);
        auto jcGrid = qobject_cast<QTableWidget *>(get("johnsonRateTable"));
        check(jcGrid->item(0, 0)->text().isEmpty() && jcGrid->isColumnHidden(2),
              "rate method isolation");
        wait(760);
        mark("回到幂律，检查草稿仍为 45。取消子窗口，重新打开应恢复为 40");
        select("rateMethod", 0);
        check(grid->item(0, 0)->text() == "45", "power draft");
        wait(690);
        button("rateCancel");
        grid = rateMenu();
        check(grid->item(0, 0)->text() == "40", "child rollback");
        wait(650);
        mark("硬化 → 表格（屈服比）。启用温度和一个场变量，零速率行填入屈服比 "
             "1");
        select("rateMethod", 1);
        grid = qobject_cast<QTableWidget *>(get("rateTable"));
        auto flag = get("rateTemperature");
        click(flag, {9, flag->height() / 2});
        qobject_cast<QSpinBox *>(get("rateFields"))->setValue(1);
        check(!grid->isColumnHidden(2) && !grid->isColumnHidden(3) &&
                  grid->isColumnHidden(4),
              "ratio dependencies");
        entry(grid, 0, "1");
        entry(grid, 1, "0");
        entry(grid, 2, "20");
        entry(grid, 3, "1");
        mark("插入第二行。先重复零速率，检查同组速率须递增的提示");
        button("rateAdd");
        entry(grid, 0, "1", 1);
        entry(grid, 1, "0", 1);
        entry(grid, 2, "20", 1);
        entry(grid, 3, "1", 1);
        button("rateOk");
        check(qobject_cast<QLabel *>(get("rateError"))->text().contains("递增"),
              "rate ordering");
        wait(820);
        mark("第二行改为速率 10、屈服比 "
             "1.25。依次确认子选项和材料，核对属性关键字");
        entry(grid, 1, "10", 1);
        entry(grid, 0, "1.25", 1);
        button("rateOk");
        button("materialOk");
        inspect("YIELD RATIO", ratios);
        button("previewInput");
        auto preview = qobject_cast<QPlainTextEdit *>(get("propertyInput"));
        auto cards = preview->toPlainText();
        check(cards.contains(
                  "*RATE DEPENDENT, TYPE=YIELD RATIO, DEPENDENCIES=1\n" +
                  ratios) &&
                  cards.count("*SOLID SECTION") == 2 &&
                  !cards.contains("POWER LAW") && preview->find("YIELD RATIO"),
              cards);
        QFile f(dir + "/rate-preview.inp");
        auto bytes = cards.trimmed().toUtf8() + "\n";
        check(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(),
              "rate preview");
        f.close();
        wait(1350);
        button("previewClose");
        mark("保存重开，核对屈服比表。移除子选项后可用分速率曲线，取消材料编辑"
             "以保留原表");
        check(save_project(project_path_) && load_project(project_path_),
              "reload");
        module(2);
        edit();
        grid = rateMenu();
        check(grid->rowCount() == 2 && grid->item(1, 0)->text() == "1.25" &&
                  grid->item(1, 1)->text() == "10" &&
                  grid->item(1, 2)->text() == "20" &&
                  grid->item(1, 3)->text() == "1",
              "reopen rate");
        wait(810);
        button("rateCancel");
        rateMenu(true);
        check(get("plasticRate")->isEnabled(), "direct available");
        wait(720);
        button("materialOkCancel");
        inspect("YIELD RATIO", ratios);
        mark("交换 → MCP 只读自测。回读 Steel 的屈服比、应变率、温度和场变量");
        module(8);
        QString reason;
        check(start_mcp_bridge(0, &reason), "bridge " + reason);
        auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
        button("caeExchange");
        checkBridge();
        inspect("YIELD RATIO", ratios);
        button("caeClose");
        qInfo("E07P PASS power, yield ratios, temperature, field, draft "
              "isolation, validation, keywords, reload, solver guard and MCP");
        qInfo("cae_ui_e07_rate_dependence PASS");
        return;
      }
      inspect("500000000", "0.025, 1");
      mark("属性 → 编辑 Steel。核对 A、B 已换算为 "
           "Pa。切换组合硬化，返回后六列值保留");
      auto t = edit();
      select("plasticHardening", 3);
      check(!t->isVisible(), "hidden Johnson");
      wait(660);
      select("plasticHardening", 4);
      check(t->isVisible() && t->item(0, 1)->text() == "500000000",
            "preserve B");
      mark("将熔化温度改成 20，与转变温度相同。确认错误提示，再恢复 1500");
      entry(t, 4, "20");
      button("materialOk");
      check(qobject_cast<QLabel *>(get("materialOkError"))
                ->text()
                .contains("熔化温度"),
            "invalid temperature");
      wait(850);
      entry(t, 4, "1500");
      mark("子选项 → 应变率相关。试改 C 后取消，再次打开确认原值保留");
      auto sub = rateMenu();
      entry(sub, 0, "0.04");
      button("johnsonRateCancel");
      sub = rateMenu();
      check(sub->item(0, 0)->text() == "0.025", "restore rate");
      wait(750);
      button("johnsonRateOk");
      mark("移除应变率相关，确认子选项已清空。取消整个编辑，原应变率应恢复");
      rateMenu(true);
      sub = rateMenu();
      check(sub->item(0, 0)->text().isEmpty(), "clear rate");
      wait(700);
      button("johnsonRateCancel");
      button("materialOkCancel");
      inspect("500000000", "0.025, 1");
      mark("重新编辑。把 B 改为 520 MPa，参考应变率试填 0，检查输入拦截");
      t = edit();
      entry(t, 1, "520000000");
      sub = rateMenu();
      check(sub->item(0, 0)->text() == "0.025", "parent rollback");
      entry(sub, 1, "0");
      button("johnsonRateOk");
      check(qobject_cast<QLabel *>(get("johnsonRateError"))
                ->text()
                .contains("参考应变率"),
            "invalid reference");
      wait(900);
      mark("设置 C 为 0.03，参考应变率为 "
           "2。两层确认，预览材料关键字和两条实体截面");
      entry(sub, 1, "2");
      entry(sub, 0, "0.03");
      button("johnsonRateOk");
      button("materialOk");
      inspect("520000000", "0.03, 2");
      button("previewInput");
      auto preview = qobject_cast<QPlainTextEdit *>(get("propertyInput"));
      auto cards = preview->toPlainText();
      check(cards.contains("*PLASTIC, HARDENING=JOHNSON COOK\n350000000, "
                           "520000000, 0.3, 1.1, 1500, 20") &&
                cards.count("*SOLID SECTION") == 2 &&
                cards.contains("*RATE DEPENDENT, TYPE=JOHNSON COOK\n0.03, 2") &&
                preview->find("*RATE DEPENDENT"),
            cards);
      QFile f(dir + "/johnson-preview.inp");
      auto bytes = cards.trimmed().toUtf8() + "\n";
      check(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(),
            "preview");
      f.close();
      wait(1540);
      button("previewClose");
      mark("保存并重开。核对 B、C 和参考应变率，检查两实例指派与求解保护");
      check(save_project(project_path_) && load_project(project_path_),
            "reload");
      inspect("520000000", "0.03, 2");
      module(2);
      t = edit();
      sub = rateMenu();
      check(t->item(0, 1)->text() == "520000000" &&
                sub->item(0, 0)->text() == "0.03" &&
                sub->item(0, 1)->text() == "2",
            "reopen rate");
      wait(940);
      button("johnsonRateCancel");
      button("materialOkCancel");
      mark("交换 → MCP 只读自测。核对会话、对象与 Steel 参数");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      inspect("520000000", "0.03, 2");
      button("caeClose");
      qInfo("E07O PASS Johnson-Cook hardening, rate, nested rollback, units, "
            "keywords, reload, solver guard and MCP");
      qInfo("cae_ui_e07_johnson_cook PASS");
      return;
    }
    if (scenario == 32) {
      mark("文件 → 导入模型。打开 e07-cyclic.inp，检查 Steel "
           "的组合硬化和循环硬化");
      importDeck(src, "e07-cyclic.inp");
      auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
      check(report->find("组合硬化 · 参数 · 背应力 2") &&
                report->toPlainText().contains("循环硬化 · 参数 · 2 行") &&
                !report->toPlainText().contains("未导入 *CYCLIC"),
            report->toPlainText());
      select("inpModelE", 2);
      wait(830);
      button("inpModelOk");
      wait(860);
      module(2);
      auto inspect = [&](QString c, QString q) {
        auto mat = params("Materials");
        const auto b = mat["cae_behavior"].toMap();
        const auto law = b["cyclic_hardening"].toMap();
        check(b["plastic_hardening"] == "COMBINED" &&
                  b["plastic_data_type"] == "PARAMETERS" &&
                  b["plastic_backstresses"].toInt() == 2 &&
                  mat["block"] == "LEFT.BODY RIGHT.BODY" &&
                  b["data"].toString().startsWith("250000000, " + c +
                                                  ", 120, 2500000000, 0, 20") &&
                  law["data"].toString().startsWith("250000000, " + q +
                                                    ", 8, 20"),
              "Steel " + b["data"].toString() + " " + law["data"].toString());
        auto in = MooseInputGenerator::generate(generator_input());
        check(in.errors.join(" ").contains("MOOSE 接口不支持") &&
                  !in.materials.contains("ComputeIsotropicElasticityTensor"),
              "solver guard");
        auto request = scope();
        request["kind"] = "Materials";
        auto objects =
            native_model_rpc("cae_model_read", request)["objects"].toArray();
        check(objects.size() == 1 &&
                  objects.first()
                          .toObject()["params"]
                          .toObject()["cae_behavior"]
                          .toObject() == QJsonObject::fromVariantMap(b),
              "MCP behavior");
      };
      inspect("15000000000", "-25000000");
      auto visible = [&](QString name) {
        auto w = get(name);
        check(rect().contains(
                  QRect(mapFromGlobal(w->mapToGlobal(QPoint())), w->size())) &&
                  w->height() > 10,
              "outside " + name);
      };
      auto edit = [&] {
        model_tree_->setCurrentItem(find_root_item("Materials")->child(0));
        wait(550);
        button("editElastic");
        visible("materialOk");
        check(!qobject_cast<QCheckBox *>(get("materialAdvanced"))->isChecked(),
              "empty advanced fields");
        auto t = qobject_cast<QTableWidget *>(get("plasticTable"));
        check(t->rowCount() == 2 &&
                  t->horizontalHeader()->visualIndex(10) == 1 &&
                  t->horizontalHeader()->visualIndex(3) == 5 &&
                  t->item(0, 11)->text() == "120" &&
                  t->item(1, 12)->text() == "1800000000" &&
                  t->item(0, 13)->text() == "0",
              "table columns");
        return t;
      };
      auto entry = [&](QTableWidget *t, int col, QString value) {
        auto item = t->item(0, col);
        check(item != nullptr, "cell");
        t->scrollToItem(item);
        click(t->viewport(), t->visualItemRect(item).center());
        item->setText(value);
        wait(610);
      };
      auto suboption = [&] {
        auto tool = qobject_cast<QToolButton *>(get("plasticOptions"));
        auto menu = tool->menu();
        auto action = menu->findChild<QAction *>("plasticCyclic");
        check(action != nullptr, "cyclic action");
        menu->popup(tool->mapToGlobal(QPoint(0, tool->height())));
        wait(660);
        click(menu, menu->actionGeometry(action).center());
        visible("cyclicOk");
        return qobject_cast<QTableWidget *>(get("cyclicTable"));
      };
      mark("属性 → 编辑 Steel。核对两组 C 和 γ。将背应力数增至 "
           "3，空列应阻止保存");
      auto t = edit();
      auto n = qobject_cast<QSpinBox *>(get("plasticBackstresses"));
      check(n->minimum() == 1 && n->maximum() == 10 && n->value() == 2,
            "backstress count");
      n->setValue(3);
      wait(820);
      check(!t->isColumnHidden(15), "third pair");
      button("materialOk");
      check(!qobject_cast<QLabel *>(get("materialOkError"))->text().isEmpty(),
            "missing C3");
      n->setValue(2);
      wait(860);
      mark("组合 → 半循环 → "
           "稳定循环。启用应变范围，核对列和温度。取消后模型不变");
      select("plasticMode", 0);
      check(!t->isColumnHidden(1) && t->isColumnHidden(10), "half");
      select("plasticMode", 2);
      auto toggle = get("plasticRange");
      click(toggle, {9, toggle->height() / 2});
      check(!t->isColumnHidden(9) && t->horizontalHeader()->visualIndex(9) == 2,
            "range");
      wait(770);
      button("materialOkCancel");
      inspect("15000000000", "-25000000");
      mark("切换随动和多线性随动，核对温度和场变量选项，再回到组合参数");
      t = edit();
      select("plasticHardening", 1);
      check(t->isColumnHidden(2) && !t->isColumnHidden(3) &&
                t->isColumnHidden(4),
            "linear");
      select("plasticHardening", 2);
      qobject_cast<QSpinBox *>(get("plasticFields"))->setValue(1);
      wait(740);
      check(!t->isColumnHidden(4), "field");
      qobject_cast<QSpinBox *>(get("plasticFields"))->setValue(0);
      select("plasticHardening", 3);
      check(t->item(0, 10)->text() == "15000000000", "preserve C1");
      mark("子选项 → "
           "循环硬化。取消使用参数，查看等效塑性应变列，再取消本次编辑");
      auto sub = suboption();
      auto flag = get("cyclicParameters");
      click(flag, {9, flag->height() / 2});
      check(!sub->isColumnHidden(1) && sub->isColumnHidden(10), "tabular");
      wait(720);
      button("cyclicCancel");
      mark("重新打开子选项。温度 20 时把 Q∞ 改为 −30 "
           "MPa，确认后取消整个材料编辑");
      sub = suboption();
      check(sub->item(0, 10)->text() == "-25000000", "restored law");
      entry(sub, 10, "-30000000");
      button("cyclicOk");
      button("materialOkCancel");
      inspect("15000000000", "-25000000");
      mark("重新编辑 Steel。把首行 C1 改为 16000 MPa，γ1 保持 120");
      t = edit();
      entry(t, 10, "16000000000");
      mark("循环硬化 → 试填 b 为负值，确认拦截。恢复 8，修改 Q∞ 后两层均确认");
      sub = suboption();
      entry(sub, 11, "-1");
      button("cyclicOk");
      check(qobject_cast<QLabel *>(get("cyclicError"))->text().contains("饱和"),
            "invalid b");
      entry(sub, 11, "8");
      entry(sub, 10, "-30000000");
      button("cyclicOk");
      button("materialOk");
      inspect("16000000000", "-30000000");
      mark("指派 → 属性关键字。核对两张硬化卡、两个温度和两条实体截面指派");
      button("previewInput");
      auto preview = qobject_cast<QPlainTextEdit *>(get("propertyInput"));
      auto cards = preview->toPlainText();
      check(cards.contains("*PLASTIC, HARDENING=COMBINED, DATA "
                           "TYPE=PARAMETERS, NUMBER BACKSTRESSES=2") &&
                cards.contains("16000000000, 120, 2500000000, 0, 20") &&
                cards.count("*SOLID SECTION") == 2 &&
                cards.contains("*CYCLIC HARDENING, PARAMETERS") &&
                preview->find("-30000000, 8, 20"),
            cards);
      QFile f(dir + "/cyclic-preview.inp");
      check(f.open(QIODevice::WriteOnly) &&
                f.write(cards.toUtf8()) == cards.toUtf8().size(),
            "preview");
      f.close();
      wait(1240);
      button("previewClose");
      mark("保存并重开。检查两层表格、双实例材料指派和求解接口拦截");
      check(save_project(project_path_) && load_project(project_path_),
            "reload");
      inspect("16000000000", "-30000000");
      module(2);
      t = edit();
      sub = suboption();
      check(t->item(0, 10)->text() == "16000000000" &&
                sub->item(0, 10)->text() == "-30000000",
            "reload both");
      wait(860);
      button("cyclicCancel");
      button("materialOkCancel");
      mark("交换 → MCP 只读自测。核对会话和对象，回读 Steel 的两组硬化数据");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo(
          "E07N PASS two backstresses, nested cancellation, cyclic law, "
          "temperature, solver guard, section scope, keywords, reload and MCP");
      qInfo("cae_ui_e07_cyclic_hardening PASS");
      return;
    }
    if (scenario == 31) {
      mark("文件 → 导入模型。选择 "
           "e07-plastic.inp，检查钢材的应变率、温度和硬化表");
      importDeck(src, "e07-plastic.inp");
      auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
      check(report->find("各向同性硬化 · 8 行") &&
                report->toPlainText().contains("MOOSE 接口不支持"),
            report->toPlainText());
      wait(1150);
      mark("应力单位选 MPa，密度选 t/mm³。两项均确认后才可写入模型库");
      select("inpModelE", 2);
      check(!get("inpModelOk")->isEnabled(), "missing density unit");
      select("inpModelRho", 2);
      button("inpModelOk");
      wait(850);
      auto verify = [&](QString stress) {
        auto m = params("Materials");
        auto b = m["cae_behavior"].toMap();
        check(m["type"] == "AbaqusMaterial" &&
                  m["youngs_modulus"].toDouble() == 2.1e11 &&
                  std::abs(b["density"].toDouble() - 7850) < 1.e-6 &&
                  m["block"] == "LEFT.BODY RIGHT.BODY" &&
                  params("Sections")["material"] == "Steel" &&
                  b["plastic_rate"].toBool() &&
                  b["plastic_temperature"].toBool() &&
                  b["data"].toString().split('\n').size() == 8 &&
                  b["data"].toString().contains(stress + ", 0.02, 10, 200"),
              "plastic material " + b["data"].toString() + " block " +
                  m["block"].toString());
        auto out = MooseInputGenerator::generate(generator_input());
        check(out.errors.join(" ").contains("MOOSE 接口不支持") &&
                  !out.materials.contains("ComputeIsotropicElasticityTensor"),
              "elastic downgrade");
      };
      verify("305000000");
      module(2);
      auto visibleControl = [&](QString id) {
        auto item = get(id);
        auto area =
            QRect(mapFromGlobal(item->mapToGlobal(QPoint())), item->size());
        check(rect().contains(area) && area.height() > 10,
              QString("%1 outside window at %2+%3")
                  .arg(id)
                  .arg(area.y())
                  .arg(area.height()));
      };
      mark("新建材料 → 机械 → 塑性 → "
           "塑性。切换应变率、温度和场变量列，取消试建");
      button("newMaterial");
      auto bar = qobject_cast<QMenuBar *>(get("materialMenus"));
      auto action = bar->findChild<QAction *>("materialPlasticAction");
      check(action && action->isEnabled(), "mechanical menu");
      action->trigger();
      wait(550);
      auto grid = qobject_cast<QTableWidget *>(get("plasticTable"));
      check(grid->isColumnHidden(2) && grid->isColumnHidden(3), "plain");
      for (auto id : {"plasticRate", "plasticTemperature"}) {
        auto box = get(id);
        click(box, {9, box->height() / 2});
      }
      qobject_cast<QSpinBox *>(get("plasticFields"))->setValue(1);
      wait(830);
      check(!grid->isColumnHidden(2) && !grid->isColumnHidden(3) &&
                !grid->isColumnHidden(4),
            "columns");
      button("materialOkCancel");
      check(child_count("Materials") == 1, "cancel new");
      auto editSteel = [&] {
        model_tree_->setCurrentItem(find_root_item("Materials")->child(0));
        wait(530);
        button("editElastic");
        for (auto id : {"materialMenus", "plasticTable", "materialOk",
                        "materialOkCancel"})
          visibleControl(id);
        auto t = qobject_cast<QTableWidget *>(get("plasticTable"));
        check(t && t->rowCount() == 8 && t->item(0, 0)->text() == "250000000" &&
                  t->item(4, 2)->text() == "10" &&
                  t->item(7, 3)->text() == "200" && !t->isColumnHidden(3) &&
                  t->isColumnHidden(4),
              "table");
        return t;
      };
      mark("属性 → 编辑 Steel。硬化选各向同性，检查 250 MPa 转为 250000000 Pa");
      auto t = editSteel();
      wait(1300);
      auto entry = [&](int r, int c, QString value) {
        t->scrollToItem(t->item(r, c));
        t->setCurrentCell(r, c);
        t->item(r, c)->setText(value);
        wait(690);
      };
      mark("把第一组起始塑性应变改为 0.01，确定时定位错误行。取消后原表不变");
      entry(0, 1, "0.01");
      button("materialOk");
      check(t->isVisible() && qobject_cast<QLabel *>(get("materialOkError"))
                                  ->text()
                                  .contains("从 0"),
            "bad strain");
      visibleControl("materialOkError");
      wait(850);
      button("materialOkCancel");
      verify("305000000");
      mark("重开钢材表，暂时隐藏并恢复温度列。原来的温度值应保留");
      t = editSteel();
      auto temp = get("plasticTemperature");
      click(temp, {9, temp->height() / 2});
      check(t->isColumnHidden(3), "hide temperature");
      click(temp, {9, temp->height() / 2});
      check(!t->isColumnHidden(3) && t->item(4, 3)->text() == "20",
            "restore temperature");
      mark("应变率 10、温度 200 的末行，屈服应力从 305 MPa 调到 310 MPa");
      entry(7, 0, "310000000");
      mark("插入一行，留空时不能保存。删除空行后确认修改");
      button("plasticAdd");
      button("materialOk");
      check(t->isVisible() && t->rowCount() == 9, "empty row");
      button("plasticRemove");
      check(t->rowCount() == 8, "remove");
      button("materialOk");
      verify("310000000");
      mark("查看属性关键字。按应变率分为两张塑性卡，温度在数据行第三列");
      button("previewInput");
      auto preview = qobject_cast<QPlainTextEdit *>(get("propertyInput"));
      auto cards = preview->toPlainText();
      check(
          cards.count("*PLASTIC") == 2 && cards.contains("*PLASTIC, RATE=0") &&
              cards.contains("*PLASTIC, RATE=10") &&
              preview->find("310000000, 0.02, 200") &&
              cards.contains("*DENSITY") && cards.count("*SOLID SECTION") == 2,
          cards);
      QFile f(dir + "/plastic-preview.inp");
      check(f.open(QIODevice::WriteOnly) &&
                f.write(cards.toUtf8()) == cards.toUtf8().size(),
            "preview file");
      f.close();
      wait(1450);
      button("previewClose");
      mark("保存重开，检查两个实体区域仍使用 Steel。当前求解接口拦截塑性材料");
      check(save_project(project_path_) && load_project(project_path_),
            "reload");
      verify("310000000");
      module(2);
      t = editSteel();
      t->scrollToItem(t->item(7, 0));
      check(t->item(7, 0)->text() == "310000000", "reload data");
      wait(1040);
      button("materialOkCancel");
      mark("交换 → MCP 只读自测。核对材料、截面、模型对象和会话");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("E07M PASS Steel 8 rows, 2 rates, 2 temperatures, 2 blocks, "
            "cancel, edit, keywords, solver guard, reopen and MCP");
      qInfo("cae_ui_e07_plastic_material PASS");
      return;
    }
    if (scenario == 30) {
      mark("导入 e07-analytic.inp，源弹性模量选 "
           "MPa。核对周期、调制和指数衰减三条幅值");
      importDeck(src, "e07-analytic.inp");
      select("inpModelE", 2);
      auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
      check(
          report->toPlainText().contains("Wave · 分析步时间 · 周期 · 2 阶") &&
              report->toPlainText().contains("Fade · 分析步时间 · 指数衰减") &&
              report->find("Beat · 总时间 · 调制"),
          report->toPlainText());
      wait(960);
      button("inpModelOk");
      wait(920);
      check(child_count("Steps") == 4 && child_count("Functions") == 3 &&
                child_count("Loads") == 2,
            "tree");
      auto capture = [&](QString file, QString data) {
        QFile f(dir + "/" + file + ".i");
        auto bytes = data.toUtf8();
        check(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(),
              "capture " + file);
      };
      auto verify = [&]() {
        auto out = MooseInputGenerator::generate(generator_input());
        check(out.errors.empty() && !out.functions.contains("_cae_") &&
                  !out.functions.contains("PiecewiseLinear") &&
                  out.functions.contains("exp(") &&
                  out.functions.contains("cos(") &&
                  out.functions.contains("sin(") &&
                  out.functions.contains("min((t-(2)),1)") &&
                  out.loads.count("type = FunctionDiracSource") == 9 &&
                  out.loads.count("type = ConstantPointSource") == 3 &&
                  out.executioner.count("type = TimePeriod") == 12,
              "projection " + out.errors.join(",") + out.functions + out.loads);
        return out;
      };
      auto before = verify();
      capture("analytic-before", before.functions);
      module(8);
      auto action = [&](QString key) {
        auto menu = findChild<QMenu *>("toolsMenu");
        auto command = menu ? menu->findChild<QAction *>(key) : nullptr;
        check(command && command->isEnabled(), "tools " + key);
        command->trigger();
        wait();
      };
      auto openCurve = [&](QString name, QString title) {
        int i = 0;
        while (i < table()->rowCount() && text(i, 0) != name)
          ++i;
        check(i < table()->rowCount() && text(i, 1) == title,
              "missing " + name);
        cell(i, 0);
        button("caeEdit");
        check(qobject_cast<QComboBox *>(get("caeKind"))->currentText() ==
                      title &&
                  !get("caeKind")->isEnabled(),
              "editor");
        for (auto key : {"caeOK", "caeCancel"}) {
          auto action = get(key);
          check(rect().contains(
                    QRect(mapFromGlobal(action->mapToGlobal(QPoint())),
                          action->size())),
                "clipped action");
        }
        wait(760);
      };
      auto value = [&](QString key) {
        return qobject_cast<QLineEdit *>(get(key))->text().toDouble();
      };
      auto message = [&]() {
        return qobject_cast<QLabel *>(get("caeMessage"))->text();
      };
      mark("工具 → 幅值 → 管理器。编辑 Wave，检查两阶 A、B "
           "系数。新增一行，缺少系数应阻止保存");
      action("actionAmplitudeManager");
      openCurve("Wave", "周期");
      check(table()->rowCount() == 2 && text(1, 1) == "0.125" &&
                value("caeStartTime") == .5 &&
                value("caeInitialAmplitude") == .25,
            "wave");
      button("caeAddRow");
      table()->item(2, 0)->setText("1");
      button("caeOK");
      check(message().contains("系数"), "empty coefficient");
      button("caeRemoveRow");
      check(table()->rowCount() == 2, "remove");
      button("caeCancel");
      check(verify().functions == before.functions, "cancel");
      mark("重新打开 Wave，第一阶正弦系数 B 改为 0.5。保持步每节点 CF1 变为 90 "
           "N");
      openCurve("Wave", "周期");
      table()->item(0, 1)->setText("0.5");
      wait(710);
      button("caeOK");
      mark("编辑 Beat，确认总时间。试填零圆频率后恢复，幅值从 0.5 改为 1");
      openCurve("Beat", "调制");
      check(qobject_cast<QComboBox *>(get("caeSpan"))->currentIndex() == 1 &&
                value("caeMagnitude") == .5,
            "beat");
      input("caeOmega2", "0");
      button("caeOK");
      check(message().contains("圆频率"), "bad frequency");
      input("caeOmega2", "3.141592653589793");
      input("caeMagnitude", "1");
      button("caeOK");
      mark("编辑 Fade。起始时间 0.25 秒，试填零衰减时间，改为 1 秒并保存");
      openCurve("Fade", "指数衰减");
      check(value("caeStartTime") == .25 && value("caeDecayTime") == .5,
            "fade");
      input("caeDecayTime", "0");
      button("caeOK");
      check(message().contains("衰减时间"), "bad decay");
      input("caeDecayTime", "1");
      button("caeOK");
      button("caeClose");
      auto edited = verify();
      check(edited.functions != before.functions, "edits");
      mark("工具 → 幅值 → 创建。试填 1Check，按提示改为 Check，选择周期并继续");
      action("actionCreateAmplitude");
      input("caeName", "1Check");
      button("caeContinue");
      check(message().contains("名称") &&
                !qobject_cast<QLineEdit *>(get("caeName"))->isReadOnly(),
            "invalid name should remain editable");
      wait(730);
      input("caeName", "Check");
      auto types = qobject_cast<QComboBox *>(get("caeKind"));
      check(types->findText("周期") == 2 && types->findText("调制") == 3 &&
                types->findText("指数衰减") == 4,
            "choices");
      select("caeKind", 2);
      button("caeContinue");
      mark("切换到总时间，圆频率填 "
           "2。输入两阶余弦和正弦系数，保存后重新打开核对");
      select("caeSpan", 1);
      input("caeOmega", "2");
      table()->item(0, 0)->setText("1");
      button("caeAddRow");
      table()->item(1, 0)->setText("-0.25");
      table()->item(1, 1)->setText("0.5");
      wait(810);
      button("caeOK");
      openCurve("Check", "周期");
      check(table()->rowCount() == 2 && text(1, 0) == "-0.25" &&
                qobject_cast<QComboBox *>(get("caeSpan"))->currentIndex() == 1,
            "creation");
      button("caeCancel");
      button("caeClose");
      auto saved = verify();
      check(saved.loads == edited.loads && saved.functions.contains("[Check]"),
            "unassigned");
      mark("载荷管理器 → 编辑 Push 的 CF1。将 Wave 临时改为 "
           "Check，核对总时间周期载荷");
      button("caeLoads");
      auto assign = [&](QString prior, QString target) {
        table()->scrollToItem(table()->item(0, 3));
        wait(380);
        cell(0, 3);
        button("caeEdit");
        auto amp = qobject_cast<QComboBox *>(get("caeAmplitude"));
        check(amp->currentText() == prior && amp->findText(target) > 0,
              "assignment " + prior);
        select("caeAmplitude", amp->findText(target));
        wait(700);
        button("caeOK");
      };
      assign("Wave", "Check");
      auto swapped = verify();
      check(swapped.functions != saved.functions &&
                swapped.functions.contains("(120)*cos(2*"),
            "scaled user periodic curve " + swapped.functions);
      capture("analytic-swapped", swapped.functions);
      mark("将 Push 的 CF1 重新指派给 Wave，核对 Hold 仍传递，Unload 单独修改");
      assign("Check", "Wave");
      check(text(0, 4) == "已传递" && text(0, 5) == "已修改",
            "after reassignment");
      button("caeClose");
      auto restored = verify();
      check(restored.functions == saved.functions &&
                restored.loads == saved.loads &&
                restored.executioner == saved.executioner,
            "restored wave");
      capture("analytic-combined", saved.functions);
      mark("逐步预览 Hold。CF1 保持 90 N，CF3 按总时间继续调制");
      module(6);
      button("caeSteps");
      button("caePreviewSteps");
      select("caePreviewStep", 1);
      auto view = qobject_cast<QPlainTextEdit *>(get("caePreview0"));
      capture("analytic-hold", view->toPlainText());
      check(view->toPlainText().contains("(t-(-1))") &&
                view->find("y = '90 90'"),
            "hold " + view->toPlainText());
      wait(910);
      mark("切换连续输入。卸载步从总时间 2 秒起计时，2.25 秒起指数衰减");
      auto combined = get("caePreviewCombined");
      click(combined, {9, combined->height() / 2});
      wait(650);
      check(view->find("min((t-(2)),1)"), "unload");
      wait(1080);
      button("caePreviewBack");
      button("caeClose");
      mark("保存重开，核对时间窗、载荷、曲线和修改后的第一阶正弦系数");
      check(save_project(project_path_) && load_project(project_path_),
            "reload");
      auto loaded = verify();
      check(loaded.functions == saved.functions &&
                loaded.loads == saved.loads &&
                loaded.executioner == saved.executioner,
            "reloaded");
      module(8);
      button("caeFunctions");
      openCurve("Wave", "周期");
      check(text(0, 1) == "0.5", "reopened");
      button("caeCancel");
      button("caeClose");
      mark("交换 → MCP 只读自测。由独立进程核对会话、幅值与载荷对象");
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("E07L PASS periodic, modulated, decay, tools menu, validation, "
            "cancel, create, edit, propagation, reload and MCP");
      qInfo("cae_ui_e07_analytic_amplitude PASS");
      return;
    }
    if (scenario == 29) {
      mark("导入四步模型 e07-smooth.inp，弹性模量选 MPa。检查三条平滑阶跃幅值");
      importDeck(src, "e07-smooth.inp");
      select("inpModelE", 2);
      auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
      check(report->toPlainText().count("平滑阶跃") == 3 &&
                report->find("Drift · 总时间"),
            report->toPlainText());
      wait(1100);
      button("inpModelOk");
      wait(920);
      check(child_count("Steps") == 4 && child_count("Functions") == 3 &&
                child_count("Loads") == 2,
            "tree");
      auto capture = [&](QString file, QString data) {
        QFile f(dir + "/" + file + ".i");
        auto bytes = data.toUtf8();
        check(f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size(),
              "capture " + file);
      };
      auto verify = [&]() {
        auto out = MooseInputGenerator::generate(generator_input());
        check(out.errors.empty() && !out.functions.contains("_cae_") &&
                  !out.functions.contains("PiecewiseLinear") &&
                  out.functions.contains("^3*") &&
                  out.functions.contains("min((t-(2)),1)") &&
                  out.loads.count("type = FunctionDiracSource") == 9 &&
                  out.loads.count("type = ConstantPointSource") == 3 &&
                  out.executioner.count("type = TimePeriod") == 12,
              "projection " + out.errors.join(",") + out.functions + out.loads);
        return out;
      };
      auto before = verify();
      capture("smooth-before", before.functions);
      mark(
          "载荷 → 幅值管理器。编辑 Drift，核对总时间 0 到 4 秒，幅值从 0 到 1");
      module(8);
      button("caeFunctions");
      auto openCurve = [&](QString name) {
        int i = 0;
        while (i < table()->rowCount() && text(i, 0) != name)
          ++i;
        check(i < table()->rowCount() && text(i, 1) == "平滑阶跃",
              "missing " + name);
        cell(i, 0);
        button("caeEdit");
        check(qobject_cast<QComboBox *>(get("caeKind"))->currentText() ==
                      "平滑阶跃" &&
                  !get("caeKind")->isEnabled() &&
                  table()->item(1, 0)->flags().testFlag(Qt::ItemIsEditable),
              "editor");
        for (auto field :
             {"caeFixedInterval", "caeSmoothing", "caeSmoothValue"}) {
          auto hidden = get("caeKind")->window()->findChild<QWidget *>(field);
          check(hidden && !hidden->isVisible(), "extraneous field");
        }
        for (auto key : {"caeOK", "caeCancel"}) {
          auto action = get(key);
          check(rect().contains(
                    QRect(mapFromGlobal(action->mapToGlobal(QPoint())),
                          action->size())),
                "clipped action");
        }
        wait(850);
      };
      openCurve("Drift");
      check(qobject_cast<QComboBox *>(get("caeSpan"))->currentIndex() == 1 &&
                text(1, 0) == "4",
            "total");
      button("caeCancel");
      mark("编辑 Rise。将第二行时间改成 0，重复时间应阻止保存。取消后核对原值");
      openCurve("Rise");
      table()->item(1, 0)->setText("0");
      button("caeOK");
      check(qobject_cast<QLabel *>(get("caeMessage"))
                ->text()
                .contains("严格递增"),
            "duplicate");
      wait(810);
      button("caeCancel");
      check(verify().functions == before.functions, "cancel");
      mark("重新打开 Rise，末点从 4 秒改到 2 秒。分析步结束时达到一半幅值");
      openCurve("Rise");
      check(text(1, 0) == "4" &&
                qobject_cast<QComboBox *>(get("caeSpan"))->currentIndex() == 0,
            "step");
      table()->item(1, 0)->setText("2");
      wait(800);
      button("caeOK");
      auto edited = verify();
      check(edited.functions != before.functions, "edit");
      mark("创建幅值 Check，选择平滑阶跃，继续。添加第三个点，时间 2 秒，幅值 "
           "−1");
      button("caeNew");
      input("caeName", "Check");
      select("caeKind",
             qobject_cast<QComboBox *>(get("caeKind"))->findText("平滑阶跃"));
      button("caeContinue");
      button("caeAddRow");
      table()->item(2, 0)->setText("2");
      table()->item(2, 1)->setText("-1");
      wait(850);
      button("caeOK");
      openCurve("Check");
      check(table()->rowCount() == 3 && text(2, 1) == "-1", "new");
      button("caeCancel");
      button("caeClose");
      auto saved = verify();
      check(saved.loads == edited.loads && saved.functions.contains("[Check]"),
            "unassigned");
      capture("smooth-combined", saved.functions);
      mark("逐步预览 Hold。每节点 CF1 保持 60 N，CF3 沿总时间曲线从 −4.140625 "
           "到 −20 N");
      module(6);
      button("caeSteps");
      button("caePreviewSteps");
      select("caePreviewStep", 1);
      auto view = qobject_cast<QPlainTextEdit *>(get("caePreview0"));
      capture("smooth-hold", view->toPlainText());
      check(view->toPlainText().contains("(t-(-1))") &&
                view->find("y = '60 60'"),
            "hold " + view->toPlainText());
      wait(1100);
      mark("切到连续输入。核对卸载步从总时间 2 秒起重新计时，分两段平滑降至零");
      auto combined = get("caePreviewCombined");
      click(combined, {9, combined->height() / 2});
      wait(730);
      check(view->find("min((t-(2)),1)"), "release");
      wait(1260);
      button("caePreviewBack");
      button("caeClose");
      mark("保存重开，核对曲线、载荷、时间窗和 Rise 编辑器中的末点时间");
      check(save_project(project_path_) && load_project(project_path_),
            "reload");
      auto loaded = verify();
      check(loaded.functions == saved.functions &&
                loaded.loads == saved.loads &&
                loaded.executioner == saved.executioner,
            "reloaded");
      module(8);
      button("caeFunctions");
      openCurve("Rise");
      check(text(1, 0) == "2", "reopened");
      button("caeCancel");
      button("caeClose");
      mark("交换 → MCP 只读自测。由独立进程核对会话、幅值与载荷对象");
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("E07K PASS smooth step, total time, hold, invalid data, cancel, "
            "edit, create, reload, MCP");
      qInfo("cae_ui_e07_smooth_step PASS");
      return;
    }
    if (scenario == 28) {
      mark("文件 → 导入模型，选择 e07-interval.inp 和 MPa。核对三条等间隔幅值");
      importDeck(src, "e07-interval.inp");
      auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
      select("inpModelE", 2);
      auto info = report->toPlainText();
      check(
          info.contains("Drift · 总时间 · 5 个时间点 · 等间隔 1") &&
              info.contains(
                  "Rise · 分析步时间 · 3 个时间点 · 等间隔 0.5 · 起始 0.25") &&
              info.contains("平滑 0.05"),
          info);
      check(report->find("Rise · 分析步时间"), "report");
      wait(1300);
      button("inpModelOk");
      wait(920);
      check(child_count("Steps") == 4 && child_count("Functions") == 3 &&
                child_count("Loads") == 2,
            "tree counts");
      auto verify = [&](bool changed) {
        auto out = MooseInputGenerator::generate(generator_input());
        check(out.errors.empty() && !out.functions.contains("_cae_") &&
                  out.functions.contains(changed ? "y = '0 60 120'"
                                                 : "y = '0 0 60 90'") &&
                  out.functions.contains("y = '0 -10 -20 -30 -40'") &&
                  out.functions.contains("y = '60 15 0'") &&
                  out.loads.count("type = FunctionDiracSource") == 9 &&
                  out.loads.count("type = ConstantPointSource") == 3 &&
                  out.executioner.count("type = TimePeriod") == 12,
              "interval projection " + out.errors.join(",") + out.functions +
                  out.loads);
        return out;
      };
      auto before = verify(false);
      mark("载荷 → 幅值管理器。编辑 Drift，总时间每秒采样一次，核对五个点");
      module(8);
      button("caeFunctions");
      auto openCurve = [&](QString name) {
        int i = 0;
        while (i < table()->rowCount() && text(i, 0) != name)
          ++i;
        check(text(i, 1) == "等间隔", "missing spaced " + name);
        cell(i, 0);
        button("caeEdit");
        check(qobject_cast<QComboBox *>(get("caeKind"))->currentText() ==
                      "等间隔" &&
                  !get("caeKind")->isEnabled() &&
                  table()->item(0, 0)->flags().testFlag(Qt::ItemIsEditable) &&
                  !table()->item(1, 0)->flags().testFlag(Qt::ItemIsEditable),
              "editor");
        for (auto key : {"caeOK", "caeCancel"}) {
          auto action = get(key);
          check(rect().contains(
                    QRect(mapFromGlobal(action->mapToGlobal(QPoint())),
                          action->size())),
                "clipped amplitude action");
        }
        wait(820);
      };
      auto label = [&](QString field) {
        return qobject_cast<QLineEdit *>(get(field))->text();
      };
      auto message = [&] {
        return qobject_cast<QLabel *>(get("caeMessage"))->text();
      };
      openCurve("Drift");
      check(qobject_cast<QComboBox *>(get("caeSpan"))->currentIndex() == 1 &&
                table()->rowCount() == 5 && text(4, 0) == "4" &&
                text(3, 1) == "0.75",
            "total data");
      button("caeCancel");
      mark("编辑 Rise。首行时间为 0.25，间隔为 0.5，试填零间隔，应禁止保存");
      openCurve("Rise");
      check(label("caeSmoothValue").toDouble() == .05 &&
                label("caeFixedInterval").toDouble() == .5 &&
                text(0, 0) == "0.25" && text(2, 0) == "1.25",
            "rise definition");
      input("caeFixedInterval", "0");
      button("caeOK");
      check(message().contains("固定间隔"), "zero interval");
      mark("改成 "
           "0.25。检查时间自动更新。平滑系数超出上限应被拦截，取消全部修改");
      input("caeFixedInterval", "0.25");
      check(text(1, 0) == "0.5" && text(2, 0) == "0.75", "propagated times");
      input("caeSmoothValue", "0.7");
      button("caeOK");
      check(message().contains("平滑"), "smoothing range");
      wait(750);
      button("caeCancel");
      check(verify(false).functions == before.functions,
            "cancel changed curves");
      mark("重新编辑 Rise。首行改为 0，固定间隔改为 0.25。三个时间点随之更新");
      openCurve("Rise");
      check(text(0, 0) == "0.25" && label("caeFixedInterval").toDouble() == .5,
            "cancel persisted");
      table()->item(0, 0)->setText("0");
      wait(710);
      input("caeFixedInterval", "0.25");
      check(text(1, 0) == "0.25" && text(2, 0) == "0.5", "recompute");
      button("caeOK");
      auto after = verify(true);
      mark("创建等间隔幅值 Check，输入固定间隔 0.125，再添加一行，首行时间改为 "
           "0.5");
      button("caeNew");
      input("caeName", "Check");
      select("caeKind",
             qobject_cast<QComboBox *>(get("caeKind"))->findText("等间隔"));
      button("caeContinue");
      input("caeFixedInterval", "0.125");
      button("caeAddRow");
      table()->item(0, 0)->setText("0.5");
      table()->item(2, 1)->setText("-1");
      check(text(1, 0) == "0.625" && text(2, 0) == "0.75", "manual times");
      wait(870);
      button("caeOK");
      openCurve("Check");
      check(table()->rowCount() == 3 && text(2, 1) == "-1" &&
                text(2, 0) == "0.75",
            "created curve");
      button("caeCancel");
      button("caeClose");
      auto saved = verify(true);
      check(saved.functions.contains("x = '0.5 0.625 0.75'") &&
                saved.loads == after.loads,
            "Check source");
      mark("逐步输入预览 → Hold。CF1 保持每节点 120 N，CF3 按总时间从 −10 变为 "
           "−20 N");
      module(6);
      button("caeSteps");
      button("caePreviewSteps");
      select("caePreviewStep", 1);
      auto view = qobject_cast<QPlainTextEdit *>(get("caePreview0"));
      check(view->toPlainText().contains("y = '-10 -20'") &&
                view->find("y = '120 120'"),
            "hold " + view->toPlainText());
      wait(1260);
      mark("切到连续求解输入。核对卸载步的幅值按步重新计时，CF1 从 60 经 15 "
           "降到零");
      auto combined = get("caePreviewCombined");
      click(combined, {9, combined->height() / 2});
      wait(690);
      check(view->find("y = '60 15 0'") &&
                view->toPlainText().contains("x = '2 2.5 3'"),
            "unload");
      wait(1230);
      button("caePreviewBack");
      button("caeClose");
      mark("保存重开，核对曲线、载荷和启停时间窗，重查 Rise 的间隔与平滑系数");
      check(save_project(project_path_) && load_project(project_path_),
            "reload");
      auto loaded = verify(true);
      check(loaded.functions == saved.functions &&
                loaded.loads == saved.loads &&
                loaded.executioner == saved.executioner,
            "reloaded definition");
      module(8);
      button("caeFunctions");
      openCurve("Rise");
      check(label("caeFixedInterval").toDouble() == .25 &&
                label("caeSmoothValue").toDouble() == .05 &&
                text(2, 0) == "0.5",
            "reopened editor");
      button("caeCancel");
      button("caeClose");
      mark("交换 → MCP 只读自测。由独立进程核对会话、幅值与载荷对象");
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("E07J PASS four steps, step and total time, re-spacing, invalid "
            "interval and smooth, cancel, create, 12 point sources, reload and "
            "MCP");
      qInfo("cae_ui_e07_equal_interval PASS");
      return;
    }
    if (scenario == 18) {
      mark("文件 → 导入 → 模型，打开四步双实体算例，源弹性模量选 MPa");
      importDeck(src, "e07-ramp.inp");
      auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
      auto summary = report->toPlainText();
      check(summary.contains("线性斜坡 → 0.002") &&
                summary.contains("线性斜坡 → -0.001") &&
                summary.contains("Drift · 总时间") && summary.contains("回零"),
            summary);
      select("inpModelE", 2);
      mark("逐行核对 Push、Reverse、Reset 的斜坡目标和总时间曲线 Drift");
      check(report->find("Reverse · 节点集 TOP"), "ramp report");
      wait(1350);
      button("inpModelOk");
      wait(1050);
      check(child_count("Steps") == 4 && child_count("BC") == 9 &&
                child_count("Functions") == 1,
            "ramp tree counts");
      auto verify = [&](QString target) {
        auto out = MooseInputGenerator::generate(generator_input());
        check(out.errors.empty() &&
                  out.functions.contains("y = '0 " + target + "'") &&
                  out.functions.contains("y = '" + target + " -0.001'") &&
                  out.functions.contains("y = '-0.001 0'") &&
                  out.functions.contains("y = '-0.002 0'") &&
                  out.functions.contains("x = '3 4'") &&
                  out.bcs.count("type = FunctionDirichletBC") == 5 &&
                  out.bcs.count("type = DirichletBC") == 7 &&
                  !out.bcs.contains("displacement_ramp") &&
                  out.executioner.count("type = TimePeriod") == 5 &&
                  out.executioner.contains("start_time = 0\n  end_time = 2\n"),
              "ramp projection " + out.errors.join(",") + out.functions +
                  out.bcs + out.executioner);
        return out;
      };
      auto before = verify("0.002");
      mark("边界条件管理器 → TOP 的 U2。保持步传递，反向和回零步均显示已修改");
      module(8);
      button("caeBC");
      auto chooseCell = [&](int col) {
        table()->scrollToItem(table()->item(4, col));
        wait(300);
        cell(4, col);
        wait(700);
        check(table()->currentRow() == 4 && table()->currentColumn() == col,
              "ramp focus");
      };
      chooseCell(4);
      check(text(4, 2) == "已创建" && text(4, 3) == "已修改" &&
                text(4, 4) == "已传递" && text(4, 5) == "已修改" &&
                text(4, 6) == "已修改",
            "ramp states");
      auto editor = [&](double target) {
        button("caeEdit");
        wait(720);
        check(
            qobject_cast<QComboBox *>(get("caeAmplitude"))->currentText() ==
                    "线性斜坡" &&
                qobject_cast<QLineEdit *>(get("caeValue"))->text().toDouble() ==
                    target,
            "ramp editor");
      };
      mark("查看回零步。大小为零且仍有约束，取消临时修改后核对原输入");
      chooseCell(6);
      editor(0);
      input("caeValue", "0.007");
      button("caeCancel");
      check(verify("0.002").functions == before.functions, "ramp cancel");
      mark("把 Push 的目标从 0.002 改为 0.003，保持步终值与反向步起点一起更新");
      chooseCell(3);
      editor(.002);
      input("caeValue", "0.003");
      wait(740);
      button("caeOK");
      button("caeClose");
      auto after = verify("0.003");
      mark("逐步输入预览 → Reverse，核对 U2 从 0.003 降至负值，U3 "
           "从总时间曲线的实际值回零");
      module(6);
      button("caeSteps");
      button("caePreviewSteps");
      select("caePreviewStep", 2);
      auto view = qobject_cast<QPlainTextEdit *>(get("caePreview0"));
      check(view->toPlainText().contains("y = '-0.002 0'") &&
                view->find("y = '0.003 -0.001'"),
            "single preview " + view->toPlainText());
      wait(1340);
      mark("切换连续求解输入，核对第 3 至第 4 秒的回零曲线和分析步启停时间");
      auto box = get("caePreviewCombined");
      click(box, {9, box->height() / 2});
      wait(610);
      check(view->find("y = '-0.001 0'"), "reset preview");
      wait(1310);
      qobject_cast<QTabWidget *>(get("caePreviewTabs"))->setCurrentIndex(3);
      check(qobject_cast<QPlainTextEdit *>(get("caePreview3"))
                ->find("start_time = 3"),
            "reset gate");
      wait(1250);
      button("caePreviewBack");
      button("caeClose");
      mark("保存重开，复核全部曲线、边界和五个时间窗。通过独立 MCP "
           "进程读取会话");
      check(save_project(project_path_) && load_project(project_path_),
            "ramp reload");
      auto loaded = verify("0.003");
      check(loaded.functions == after.functions && loaded.bcs == after.bcs &&
                loaded.executioner == after.executioner,
            "ramp reloaded input");
      qInfo(
          "E07I PASS 4 steps, 9 DOFs, 5 time windows, ramp hold reverse reset, "
          "Drift handoff, cancel, edit, single and combined preview, reload");
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      module(8);
      button("caeExchange");
      checkBridge();
      button("caeClose");
      qInfo("cae_ui_e07_displacement_ramp PASS");
      return;
    }
    mark("文件 → 导入 → 模型，选择三步位移算例。加载、保持和卸载各 1 秒");
    importDeck(src, "e07-displacement.inp");
    auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
    auto info = report->toPlainText();
    check(info.contains("Push · 节点集 TOP") &&
              info.contains("Unload · 节点集 TOP") &&
              info.contains("Release · 分析步时间") &&
              info.contains("Drift · 总时间") && info.contains("连续求解"),
          info);
    select("inpModelE", 2);
    mark("核对 TOP 的 U2 加载与卸载幅值，U3 使用独立的总时间曲线 Drift");
    report->find("Unload · 节点集 TOP");
    wait(1680);
    button("inpModelOk");
    wait(950);
    check(child_count("Steps") == 3 && child_count("BC") == 9 &&
              child_count("Functions") == 3,
          "history count");
    auto generated = [&] {
      return MooseInputGenerator::generate(generator_input());
    };
    auto verify = [&] {
      auto out = generated();
      check(out.errors.empty() &&
                out.bcs.count("type = FunctionDirichletBC") == 3 &&
                out.bcs.count("type = DirichletBC") == 7 &&
                out.functions.contains("x = '0 0.5 1'") &&
                out.functions.contains("y = '0 0.0005 0.002'") &&
                out.functions.contains("x = '2 2.5 3'") &&
                out.functions.contains("y = '0.002 0.001 0'") &&
                out.functions.contains("y = '0 -0.0005 -0.001'") &&
                out.executioner.count("type = TimePeriod") == 2 &&
                out.executioner.contains("start_time = 0\n  end_time = 2\n") &&
                out.executioner.contains("start_time = 2\n  end_time = 3\n") &&
                !out.bcs.contains("amplitude_scale"),
            "history input " + out.errors.join(",") + out.functions + out.bcs +
                out.executioner);
    };
    verify();
    mark("边界条件管理器，九个自由度各一行。TOP 的 U2 在 Push 修改，Hold "
         "传递，Unload 再修改");
    module(8);
    button("caeBC");
    auto pick = [&](int r, int c) {
      table()->scrollToItem(table()->item(r, c));
      wait(270);
      cell(r, c);
      check(table()->currentColumn() == c && table()->currentRow() == r,
            "BC focus");
    };
    pick(4, 4);
    check(text(4, 2) == "已创建" && text(4, 3) == "已修改" &&
              text(4, 4) == "已传递" && text(4, 5) == "已修改" &&
              text(5, 5) == "已传递",
          "BC state");
    wait(1030);
    mark("查看 Hold 的继承值 0.002 与 LoadY，取消临时输入，连续输入应保持不变");
    button("caeEdit");
    auto amplitude = [&](QString name, double value) {
      check(qobject_cast<QComboBox *>(get("caeAmplitude"))->currentText() ==
                    name &&
                qobject_cast<QLineEdit *>(get("caeValue"))->text().toDouble() ==
                    value,
            "editor " + name);
    };
    amplitude("LoadY", 0.002);
    wait(920);
    input("caeValue", "0.008");
    button("caeCancel");
    verify();
    mark("Unload 的 U2 使用 Release。左移到 Hold 提前卸载，再右移还原");
    pick(4, 5);
    button("caeEdit");
    amplitude("Release", 0.002);
    wait(1040);
    button("caeCancel");
    button("caeMoveLeft");
    check(text(4, 4) == "已修改" && text(4, 5) == "已传递" &&
              generated().functions.contains("x = '1 1.5 2'"),
          "local time follows step");
    wait(1120);
    button("caeMoveRight");
    verify();
    mark(
        "将 Push 的 U3 改为 −0.002，核对总时间幅值仍为 Drift，U2 卸载不受影响");
    pick(5, 3);
    button("caeEdit");
    amplitude("Drift", -0.001);
    input("caeValue", "-0.002");
    wait(1040);
    button("caeOK");
    button("caeClose");
    auto edited = generated();
    check(edited.errors.empty() &&
              edited.functions.contains("y = '0 -0.001 -0.002'") &&
              edited.functions.contains("y = '0.002 0.001 0'"),
          "edited tables " + edited.functions);
    mark("连续输入预览，确认第 2 秒切换至卸载，第 3 秒结束");
    module(6);
    button("caeSteps");
    button("caePreviewSteps");
    auto c = get("caePreviewCombined");
    click(c, {9, c->height() / 2});
    qobject_cast<QTabWidget *>(get("caePreviewTabs"))->setCurrentIndex(3);
    auto view = qobject_cast<QPlainTextEdit *>(get("caePreview3"));
    check(view->find("start_time = 2"), "preview switch");
    wait(1850);
    button("caePreviewBack");
    button("caeClose");
    check(save_project(project_path_) && load_project(project_path_),
          "BC reload");
    auto after = generated();
    check(after.functions == edited.functions && after.bcs == edited.bcs &&
              after.executioner == edited.executioner,
          "history reload");
    qInfo("E07G PASS 9 DOFs, 2 periods, local shift and total time, edit, "
          "cancel and reload");
    mark("重开模型，独立 MCP 进程核对会话、分析步、边界条件及版本");
    QString reason;
    check(start_mcp_bridge(0, &reason), "bridge " + reason);
    auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
    module(8);
    button("caeExchange");
    checkBridge();
    button("caeClose");
    mark("卸载时换用包含同一节点的另一个集合。导入应报约束冲突并保留当前模型");
    auto currentSession = model_session_.session_id();
    auto currentRevision = model_session_.revision();
    auto invalid = fileText(src + "e07-displacement.inp");
    invalid.replace("*End Assembly",
                    "*Nset,nset=Alias,instance=Right\n40\n*End Assembly");
    invalid.replace("amplitude=Release\nTOP,2", "amplitude=Release\nAlias,2");
    QFile bad(dir + "/Alias.inp");
    auto bytes = invalid.toUtf8();
    check(bad.open(QIODevice::NewOnly | QIODevice::WriteOnly) &&
              bad.write(bytes) == bytes.size(),
          "alias fixture");
    bad.close();
    importDeck(dir, "Alias.inp");
    check(statusBar()->currentMessage().contains("重复约束节点自由度") &&
              model_session_.session_id() == currentSession &&
              model_session_.revision() == currentRevision &&
              generated().bcs == edited.bcs,
          "conflict " + statusBar()->currentMessage());
    wait(1480);
    qInfo("E07G PASS overlapping set rejected, session and input unchanged");
    qInfo("cae_ui_e07_displacement_history PASS");
    return;
  }
  if (scenario == 15) {
    project_path_ = dir + "/History.gmp.yaml";
    check(save_project(project_path_), "history project");
    mark("文件 → 导入 → 模型，选择五步集中力算例，核对修改、清空和重新施加");
    findChild<QAction *>("importModel")->trigger();
    wait(490);
    auto dialog = qobject_cast<QFileDialog *>(get("modelFileDialog"));
    dialog->setDirectory(src);
    input("fileNameEdit", "e05-history.inp");
    check(QMetaObject::invokeMethod(dialog, "accept"), "select history");
    wait(900);
    auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
    auto info = report->toPlainText();
    check(info.contains("Trim · OP=MOD JOINT → 60 0 -30") &&
              info.contains("Off · OP=NEW 清除全部集中力") &&
              info.contains("Return · OP=NEW 先清除"),
          info);
    select("inpModelE", 2);
    report->find("Trim · OP=MOD");
    wait(2100);
    button("inpModelOk");
    wait(900);
    check(active_model_name_ == "e05-history" && child_count("Steps") == 5 &&
              child_count("Loads") == 3,
          "history objects");
    auto generated = [&] {
      return MooseInputGenerator::generate(generator_input());
    };
    auto verify = [&](int z) {
      auto out = generated();
      check(
          out.errors.isEmpty() &&
              out.loads.count("type = ConstantPointSource") == 17 &&
              out.loads.count("value = " + QString::number(z) + "\n") == 6 &&
              out.loads.count("value = 120\n") == 3 &&
              out.loads.count("value = 60\n") == 3 &&
              out.loads.count("value = 45\n") == 3 &&
              out.loads.count("value = 10\n") == 2 &&
              out.executioner.count("type = TimePeriod") == 17 &&
              out.executioner.count("start_time = 0\n  end_time = 1\n") == 6 &&
              out.executioner.count("start_time = 1\n  end_time = 3\n") == 6 &&
              out.executioner.count("start_time = 4\n  end_time = 5\n") == 5 &&
              !out.loads.contains("_cf_mask"),
          "history windows " + out.errors.join(",") + out.executioner +
              out.loads);
      qInfo() << "E05F PASS 17 point sources, 6/6/0/5 periods, CF3" << z;
    };
    verify(-30);
    mark("载荷管理器，查看 JOINT 的创建、修改、传递和停用。PAIRLOAD 仅从 "
         "Return 开始");
    module(8);
    button("caeLoads");
    auto status = [&](int r, int c, QString want) {
      check(
          table()->item(r, c)->toolTip() == want &&
              (text(r, c) == want || (text(r, c).isEmpty() &&
                                      (want == "未创建" || want == "已停用"))),
          QString("load %1 step column %2 expected %3 got %4")
              .arg(r)
              .arg(c)
              .arg(want, text(r, c)));
    };
    auto choose = [&](int r, int c) {
      auto t = table();
      t->scrollToItem(t->item(r, c));
      wait(260);
      cell(r, c);
      check(table()->currentColumn() == c, "state column");
    };
    status(0, 3, "已创建");
    status(0, 4, "已修改");
    status(0, 5, "已传递");
    status(0, 6, "已停用");
    status(0, 7, "已停用");
    status(2, 6, "未创建");
    status(2, 7, "已创建");
    status(1, 6, "未创建");
    status(1, 7, "已创建");
    check(text(0, 7).isEmpty() && text(2, 6).isEmpty(), "blank history");
    for (auto id : {"caeEdit", "caeMoveLeft", "caeMoveRight", "caeActivate",
                    "caeDisable"})
      check(get(id)->mapToGlobal(QPoint()).x() >=
                table()->mapToGlobal(QPoint()).x() + table()->width(),
            "history sidebar");
    choose(0, 3);
    check(!get("caeMoveLeft")->isEnabled() &&
              !get("caeMoveRight")->isEnabled() &&
              !get("caeDisable")->isEnabled(),
          "creation cannot overwrite Trim or move to Initial");
    wait(930);
    mark("选中 Trim 的修改格，右移到 Hold。Push 的原值延长到第 2 秒");
    choose(0, 4);
    check(!get("caeMoveLeft")->isEnabled() && get("caeMoveRight")->isEnabled(),
          "move modified");
    button("caeMoveRight");
    status(0, 4, "已传递");
    status(0, 5, "已修改");
    check(table()->currentColumn() == 5 && !get("caeMoveRight")->isEnabled() &&
              generated().executioner.count(
                  "start_time = 0\n  end_time = 2\n") == 6,
          "moved duration");
    wait(1100);
    mark("停用格不能被覆盖。左移还原 Trim，核对 17 个点源的生效时间");
    button("caeMoveLeft");
    status(0, 4, "已修改");
    verify(-30);
    wait(920);
    mark("将 PAIRLOAD 从 Return 左移到 Off，两个点源提前一秒生效，再右移还原");
    choose(2, 7);
    button("caeMoveLeft");
    status(2, 6, "已创建");
    status(2, 7, "已传递");
    check(table()->currentColumn() == 6 &&
              generated().executioner.count(
                  "start_time = 3\n  end_time = 5\n") == 2,
          "moved creation");
    wait(1150);
    button("caeMoveRight");
    status(2, 7, "已创建");
    verify(-30);
    wait(800);
    mark("编辑 Push，把 CF3 由 −30 改成 −40。Trim 只重定义了 CF1");
    choose(0, 3);
    button("caeEdit");
    input("caeValue", "-40");
    wait(1050);
    button("caeOK");
    verify(-40);
    mark("在 Hold 查看继承值，CF1 为 60、CF3 为 −40。取消临时修改");
    choose(0, 5);
    button("caeEdit");
    check(qobject_cast<QLineEdit *>(get("caeC1"))->text() == "60" &&
              qobject_cast<QLineEdit *>(get("caeValue"))->text() == "-40",
          "inherited components");
    wait(1000);
    input("caeC1", "999");
    button("caeCancel");
    verify(-40);
    mark("停用 Hold，后续格留空。Off 不能直接激活或编辑");
    choose(0, 5);
    button("caeDisable");
    status(0, 5, "已停用");
    status(0, 6, "已停用");
    check(generated().executioner.count("start_time = 1\n  end_time = 2\n") ==
              6,
          "deactivated window");
    choose(0, 6);
    check(text(0, 6).isEmpty() && !get("caeActivate")->isEnabled() &&
              !get("caeEdit")->isEnabled(),
          "later blank inactive");
    wait(940);
    mark("返回首次停用的 Hold 激活，沿用前一步。再从 Off 停用，恢复原时间窗");
    choose(0, 5);
    button("caeActivate");
    status(0, 5, "已传递");
    status(0, 6, "已传递");
    status(0, 7, "已传递");
    wait(1100);
    choose(0, 6);
    button("caeDisable");
    verify(-40);
    mark("Off 的编辑按钮禁用。确认 Return 只施加新的 CF3");
    choose(0, 6);
    check(
        !get("caeEdit")->isEnabled() && get("caeActivate")->isEnabled() &&
            qobject_cast<QLabel *>(get("caeMessage"))->text().contains("停用"),
        "edit inactive");
    wait(980);
    choose(1, 7);
    button("caeEdit");
    check(qobject_cast<QLineEdit *>(get("caeC1"))->text() == "0" &&
              qobject_cast<QLineEdit *>(get("caeValue"))->text() == "45",
          "return reset");
    wait(960);
    button("caeCancel");
    button("caeClose");
    mark("逐步输入预览，Off 不得出现任何集中力。Return 仅有五个点源");
    module(6);
    button("caeSteps");
    for (auto key : {"caeJoin", "caeSwitchSteps"})
      check(qobject_cast<QCheckBox *>(get(key))->isChecked(),
            "history settings");
    button("caePreviewSteps");
    auto view = [&](int i) {
      return qobject_cast<QPlainTextEdit *>(
                 get("caePreview" + QString::number(i)))
          ->toPlainText();
    };
    select("caePreviewStep", 3);
    check(!view(0).contains("ConstantPointSource"), "off preview");
    wait(1000);
    select("caePreviewStep", 4);
    check(view(0).count("type = ConstantPointSource") == 5 &&
              !view(0).contains("value = -40"),
          "return preview");
    wait(1100);
    mark("切换连续求解输入，核对时间窗。保存重开后检查载荷与控制段");
    auto c = get("caePreviewCombined");
    click(c, {9, c->height() / 2});
    qobject_cast<QTabWidget *>(get("caePreviewTabs"))->setCurrentIndex(3);
    auto preview = qobject_cast<QPlainTextEdit *>(get("caePreview3"));
    preview->find("start_time = 4");
    check(view(3).count("type = TimePeriod") == 17, "combined preview");
    wait(1700);
    button("caePreviewBack");
    button("caeClose");
    auto before = generated();
    auto original = params("Loads")["_cae_updates"];
    check(save_project(project_path_) && load_project(project_path_),
          "history reopen");
    verify(-40);
    check(params("Loads")["_cae_updates"] == original &&
              generated().loads == before.loads &&
              generated().executioner == before.executioner,
          "history persistence");
    mark("停用已修改的 Trim 再激活，CF1 应继承 Push 的 120，原修改 60 已丢弃");
    module(8);
    button("caeLoads");
    choose(0, 4);
    button("caeDisable");
    status(0, 4, "已停用");
    wait(850);
    button("caeActivate");
    status(0, 4, "已传递");
    check(!generated().loads.contains("value = 60\n") &&
              generated().loads.count("value = 120\n") == 3,
          "discard delta");
    button("caeEdit");
    check(qobject_cast<QLineEdit *>(get("caeC1"))->text() == "120",
          "inherited CF1");
    wait(1250);
    button("caeCancel");
    button("caeClose");
    check(load_project(project_path_), "restore saved history");
    verify(-40);
    qInfo("E05G PASS sidebar, moves, blank history, activation, discarded "
          "override, reload");
    mark("独立 MCP 只读自测，核对重开后的会话、载荷记录和版本");
    QString reason;
    check(start_mcp_bridge(0, &reason), "bridge " + reason);
    auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
    module(8);
    button("caeExchange");
    checkBridge();
    button("caeClose");
    qInfo("E05F PASS manager states, edit propagation, disable, reset, "
          "preview, reload, MCP");
    qInfo("cae_ui_e05_force_history PASS");
    return;
  }
  if (scenario == 14) {
    project_path_ = dir + "/Orphan.gmp.yaml";
    check(save_project(project_path_), "original project");
    const auto old = scope();
    const auto originalName = active_model_name_;
    const auto sourceMesh = params("Mesh")["path"].toString();
    auto sha256 = [&](QString path) {
      QFile f(path);
      QCryptographicHash hash(QCryptographicHash::Sha256);
      check(f.open(QIODevice::ReadOnly) && hash.addData(&f), "hash " + path);
      return hash.result();
    };
    const auto originalMeshHash = sha256(mesh);
    auto open = [&] {
      auto action = findChild<QAction *>("importModel");
      check(action && action->isEnabled(), "File Import Model");
      action->trigger();
      wait(490);
      auto dialog = qobject_cast<QFileDialog *>(get("modelFileDialog"));
      dialog->setDirectory(src);
      input("fileNameEdit", "e07-instances.inp");
      check(QMetaObject::invokeMethod(dialog, "accept"), "choose input");
      wait(930);
      check(qobject_cast<QLineEdit *>(get("inpModelName"))->text() ==
                    "e07-instances" &&
                !get("inpModelOk")->isEnabled(),
            "basename and units");
      const auto summary =
          qobject_cast<QPlainTextEdit *>(get("inpModelReport"))->toPlainText();
      check(summary.contains("LEFT.BODY") && summary.contains("RIGHT.BODY") &&
                summary.contains("Step-1") &&
                summary.contains("JOINT · 3 个节点"),
            "preview " + summary);
    };
    mark("文件 → 导入 → 模型，核对截面、静力步和约束，取消导入");
    open();
    button("inpModelCancel");
    check(scope() == old && database_models().size() == 1,
          "cancel changed model");
    mark("再次导入，明确指定 MPa。尝试使用现有模型名，确认不会覆盖");
    open();
    select("inpModelE", 2);
    input("inpModelName", originalName);
    button("inpModelOk");
    check(
        scope() == old && database_models().size() == 1 &&
            qobject_cast<QLabel *>(get("caeMessage"))->text().contains("重名"),
        "duplicate");
    mark("采用文件名作为模型名，新建独立模型。两个 Body 分别对应左、右实体");
    const QString imported = "e07-instances";
    input("inpModelName", imported);
    button("inpModelOk");
    wait(800);
    auto context = qobject_cast<QComboBox *>(get("workContextModel"));
    check(active_model_name_ == imported &&
              context->currentText() == imported &&
              database_models().size() == 2 &&
              scope()["project_uuid"] != old["project_uuid"],
          "new model context");
    check(native_model_rpc("cae_model_read", old)["code"] == "SESSION_MISMATCH",
          "old MCP session");
    const auto pair = QString("LEFT.BODY RIGHT.BODY");
    auto objectState = [&](QString kind) {
      for (const auto &entry : collect_model_entries())
        if (entry.kind == kind)
          return entry.status;
      return QString();
    };
    auto verify = [&] {
      auto file = mesh_snapshot_.mesh_path;
      check(objectState("Mesh").compare("Ready", Qt::CaseInsensitive) == 0,
            "mesh state " + objectState("Mesh"));
      check(!file.isEmpty() && file != sourceMesh &&
                params("Mesh")["path"] == file &&
                params("Parts")["mesh"] == file &&
                mesh_snapshot_.group("LEFT.BODY").element_count == 1 &&
                mesh_snapshot_.group("RIGHT.BODY").tags == QList<int>{2},
            "physical manifest " + file);
      QFile f(file);
      check(f.open(QIODevice::ReadOnly), "mesh");
      const auto data = f.readAll();
      check(data.contains("1 4 2 1 1 1 2 3 4") &&
                data.contains("2 4 2 2 2 5 6 7 8") &&
                data.contains("3 1 \"LEFT.BODY\"") &&
                data.contains("3 2 \"RIGHT.BODY\""),
            "assigned connectivity");
      check(child_count("Materials") == 1 && child_count("Sections") == 1 &&
                child_count("BC") == 3 && child_count("Steps") == 1 &&
                params("Materials")["youngs_modulus"].toDouble() == 2.1e11 &&
                params("Sections")["material"] == "Steel" &&
                params("Sections")["block"] == pair &&
                params("Materials")["block"] == pair,
            "section and block");
      check(mesh_snapshot_.has_group("JOINT", 0) &&
                mesh_snapshot_.group("JOINT").element_count == 3 &&
                data.contains("0 3 \"JOINT\"") && data.contains("15 2 3 5 5") &&
                data.contains("15 2 3 6 6") && data.contains("15 2 3 7 7") &&
                data.count("15 2 3 ") == 3,
            "node set membership");
      auto in = generator_input();
      const auto result = MooseInputGenerator::generate(in);
      check(result.bcs.count("boundary = JOINT") == 3 &&
                result.bcs.count("type = DirichletBC") == 3 &&
                result.executioner.contains("IterationAdaptiveDT") &&
                !result.bcs.contains("_cae"),
            "analysis projection " + result.bcs + result.executioner);
      for (auto variable : {"disp_x", "disp_y", "disp_z"})
        check(result.bcs.count(QString("variable = ") + variable) == 1,
              "nodal direction");
      check(in.mesh_path == file &&
                result.materials.contains("block = 'LEFT.BODY RIGHT.BODY'") &&
                result.materials.contains("[Steel]"),
            "solver projection " + in.mesh_path + result.materials);
      qInfo().noquote()
          << "E07C PASS physical MSH, manifest, section and solver blocks"
          << params("Materials")["block"].toString();
    };
    verify();
    QSet<QString> blocked;
    for (const auto &item : collect_workflow_issues()) {
      auto issue = item.toMap();
      if (issue["severity"] == "error")
        blocked.insert(issue["root"].toString());
    }
    check(blocked == QSet<QString>{"Physics", "Outputs"},
          "preflight " + QStringList(blocked.values()).join(","));
    qInfo("E07D PASS physical points 5 6 7, three Dirichlet components; "
          "pending Physics Outputs");
    check(save_project(project_path_) &&
              objectState("Input Cases") == "Generated",
          "initial generated input " + objectState("Input Cases"));
    module(2);
    mark(
        "属性 → 截面指派管理器，定位 LEFT.BODY 和 RIGHT.BODY，核对 Steel 指派");
    button("sectionManager");
    auto locate = [&](int row, int col) {
      auto t = qobject_cast<QTableWidget *>(get("assignmentTable"));
      auto item = t->item(row, col);
      check(item && t->item(row, 2)->text() == "Steel", "assignment material");
      t->scrollToItem(item);
      wait(260);
      click(t->viewport(), t->visualItemRect(item).center());
    };
    locate(0, 0);
    wait(720);
    check(viewer_->is_mesh_entity_preview_visible(3, 1), "locate left");
    locate(1, 0);
    wait(720);
    check(viewer_->is_mesh_entity_preview_visible(3, 2), "locate right");
    mark("抑制右侧指派，求解材料只保留 LEFT.BODY。再次单击状态图标恢复双区域");
    locate(1, 4);
    wait(890);
    check(params("Materials")["block"] == "LEFT.BODY" &&
              params("Sections")["block"] == "LEFT.BODY" &&
              !MooseInputGenerator::generate(generator_input())
                   .materials.contains("RIGHT.BODY"),
          "suppress right");
    check(objectState("Input Cases") == "Stale" &&
              objectState("Mesh").compare("Ready", Qt::CaseInsensitive) == 0,
          "property invalidation input=" + objectState("Input Cases") +
              " mesh=" + objectState("Mesh"));
    qInfo("E07C PASS property-only change invalidates input and preserves "
          "orphan mesh");
    locate(1, 4);
    verify();
    mark("编辑区域，先点左体再点右体，中键完成后确认截面");
    locate(1, 0);
    button("managerRegion");
    auto viewport = viewer_->vtk_widget_;
    auto hit = [&](double x, double y, int tag) {
      auto renderer = viewer_->renderer_;
      renderer->SetWorldPoint(x, y, .25, 1);
      renderer->WorldToDisplay();
      auto p = renderer->GetDisplayPoint();
      auto size = renderer->GetSize();
      QPoint pt(qRound(p[0] * viewport->width() / size[0]),
                qRound((size[1] - 1 - p[1]) * viewport->height() / size[1]));
      check(viewport->rect().contains(pt), "projected cell");
      click(viewport, pt);
      check(viewer_->is_mesh_entity_preview_visible(3, tag),
            "pick orphan group " + QString::number(tag));
      wait(460);
      return pt;
    };
    hit(.25, .25, 1);
    auto pt = hit(-.25, 2.25, 2);
    for (auto event : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
      QMouseEvent e(event, pt, viewport->mapToGlobal(pt), Qt::MiddleButton,
                    event == QEvent::MouseButtonPress ? Qt::MiddleButton
                                                      : Qt::NoButton,
                    Qt::NoModifier);
      QApplication::sendEvent(viewport, &e);
    }
    wait(850);
    button("assignOk");
    verify();
    qInfo("E07C PASS non-empty highlighted geometry, both viewport picks and "
          "middle-click assignment");
    mark("分析步管理器 → 编辑 Step-1，核对静力通用和自动增量，修改初始增量为 "
         "0.25");
    module(6);
    button("caeSteps");
    cell(1, 0);
    button("caeEdit");
    check(qobject_cast<QComboBox *>(get("caeProcedure"))->currentText() ==
              "静力，通用",
          "static procedure");
    auto tabs = qobject_cast<QTabWidget *>(get("caeStepTabs"));
    tabs->setCurrentIndex(1);
    wait(870);
    check(qobject_cast<QLineEdit *>(get("caeMax"))->text() == "100" &&
              qobject_cast<QLineEdit *>(get("caeMin"))->text().toDouble() ==
                  1e-5,
          "increment defaults");
    input("caeDt", "0.25");
    button("caeOK");
    button("caeClose");
    mark("载荷模块 → 边界条件管理器，检查三个分量，定位 JOINT 的三个约束节点");
    module(8);
    button("caeBC");
    check(table()->rowCount() == 3 && text(0, 3) == "已创建",
          "created Step-1 " + text(0, 3));
    cell(0, 3);
    button("caeEdit");
    check(qobject_cast<QComboBox *>(get("caeRegion"))->currentText() ==
                  "JOINT" &&
              qobject_cast<QLineEdit *>(get("caeVariable"))->text() == "disp_x",
          "boundary editor");
    wait(1380);
    button("caeCancel");
    button("caeClose");
    mark("重开核对指派、增量和边界。仍需配置物理过程与输出");
    check(save_project(project_path_) && load_project(project_path_) &&
              active_model_name_ == imported,
          "reopen");
    wait(1080);
    verify();
    check(params("Steps")["dt"].toDouble() == .25 &&
              MooseInputGenerator::generate(generator_input())
                  .executioner.contains("dt = 0.25"),
          "edited dt reload");
    qInfo("E07D PASS static step edit, node group boundary lookup and reload");
    mark("从上下文栏切回原模型，再切回导入模型。确认网格与材料不串用");
    auto chooseModel = [&](QString target) {
      auto pick = qobject_cast<QComboBox *>(get("workContextModel"));
      auto i = pick->findText(target);
      check(i >= 0, "model choice");
      pick->showPopup();
      wait(530);
      auto list = pick->view();
      click(list->viewport(),
            list->visualRect(pick->model()->index(i, 0)).center());
      check(active_model_name_ == target, "switch " + target);
      wait(830);
    };
    chooseModel(originalName);
    const auto restoredMesh = params("Mesh")["path"].toString();
    // A portable save copies the original fixture into the project's work
    // directory.
    check(child_count("Materials") == 0 && child_count("Sections") == 0 &&
              child_count("BC") == 0 && child_count("Steps") == 0 &&
              restoredMesh == mesh_snapshot_.mesh_path &&
              sha256(restoredMesh) == originalMeshHash &&
              sha256(mesh) == originalMeshHash &&
              generator_input().mesh_path == restoredMesh,
          "original isolation " + restoredMesh + " snapshot " +
              mesh_snapshot_.mesh_path + " input " +
              generator_input().mesh_path);
    chooseModel(imported);
    verify();
    mark("再导入双支座算例，检查固定增量、两组约束和恒定集中力");
    findChild<QAction *>("importModel")->trigger();
    wait(490);
    auto dialog = qobject_cast<QFileDialog *>(get("modelFileDialog"));
    dialog->setDirectory(src);
    input("fileNameEdit", "e07-supported.inp");
    check(QMetaObject::invokeMethod(dialog, "accept"), "choose supported");
    wait(890);
    auto report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
    report->moveCursor(QTextCursor::End);
    check(report->toPlainText().contains("1 个节点集中力"),
          "forces " + report->toPlainText());
    select("inpModelE", 2);
    wait(1020);
    button("inpModelOk");
    wait(870);
    check(active_model_name_ == "e07-supported" && child_count("BC") == 6 &&
              child_count("Loads") == 1 &&
              params("Loads")["node_a"].toInt() == 8 &&
              params("Loads")["block"] == "RIGHT.BODY",
          "supported " + active_model_name_);
    check(save_project(project_path_) && load_project(project_path_),
          "reload supported");
    const auto generated = MooseInputGenerator::generate(generator_input());
    check(generated.loads.count("type = ConstantPointSource") == 1 &&
              generated.loads.contains("value = 10000") &&
              generated.executioner.contains("dt = 0.25") &&
              !params("Steps").contains("timestepper_type"),
          "fixed " + generated.loads + generated.executioner);
    check(QFile::copy(moose_panel_->moose_settings()["input_path"].toString(),
                      dir + "/imported.i") &&
              QFile::copy(mesh_snapshot_.mesh_path, dir + "/mesh.msh"),
          "export verification inputs");
    mark("载荷管理器 → 编辑集中力，检查右端节点 8 的 CF3 为 10000 N");
    module(8);
    button("caeLoads");
    cell(0, 3);
    button("caeEdit");
    check(qobject_cast<QLineEdit *>(get("caeFirstNode"))->text().toInt() == 8 &&
              qobject_cast<QLineEdit *>(get("caeValue"))->text().toDouble() ==
                  10000,
          "force editor");
    wait(1480);
    button("caeCancel");
    button("caeClose");
    qInfo("E07D PASS supported model, load and six constraints");
    mark("启动独立 stdio MCP，自测当前工程与对象，检查旧会话已失效，保持只读");
    QString reason;
    check(start_mcp_bridge(0, &reason), "bridge " + reason);
    auto guard = qScopeGuard([&] { stop_mcp_bridge(); });
    button("caeExchange");
    checkBridge();
    button("caeClose");
    qInfo("E07C PASS isolation, scope, suppress, resume, reopen and MCP");
    mark("打开 138 实算归档，物理过程与输出由复测脚本补齐");
    const QString archive =
        QFileInfo(__FILE__).absolutePath() + "/../docs/p0-e07d/";
    check(fileText(dir + "/mesh.msh").replace("\r\n", "\n") ==
              fileText(archive + "mesh.msh").replace("\r\n", "\n"),
          "solver mesh mismatch");
    auto normalized = fileText(dir + "/imported.i");
    normalized.replace(QRegularExpression("(?m)^  file = .*/mesh\\.msh$"),
                       "  file = mesh.msh");
    check(normalized.replace("\r\n", "\n") ==
              fileText(archive + "imported.i").replace("\r\n", "\n"),
          "solver input mismatch");
    check(
        add_child_item(
            find_root_item("Jobs"), "Push", "Jobs",
            {{"archived", true},
             {"status", "Completed"},
             {"job_id", "job_20261227_102200_nplhgo"},
             {"input", archive + "model.i"},
             {"mesh", archive + "mesh.msh"},
             {"exodus", archive + "field.e"},
             {"csv", archive + "history.csv"},
             {"units",
              QStringLiteral(
                  R"({"name":"SI","length":"m","pressure":"Pa","time":"s","force":"N","history_units":{"tip_z":"m","left_reaction":"N","right_reaction":"N"}})")}}),
        "archive");
    module(10);
    button("caeJobs");
    cell(0, 0);
    button("caeResults");
    check(viewer_->current_file() == archive + "field.e" &&
              qobject_cast<QComboBox *>(get("caeFrame"))->count() == 5,
          "archive frames");
    select("caeFrame", 0);
    auto field = qobject_cast<QComboBox *>(get("caePrimaryField"));
    auto index = field->findText("disp", Qt::MatchContains);
    check(index >= 0, "displacement");
    field->setCurrentIndex(index);
    field->activated(index);
    wait(910);
    auto series = [&](QString name, QString expected) {
      auto i = qobject_cast<QComboBox *>(get("caeCurve"))->findText(name);
      check(i >= 0, "column " + name);
      select("caeCurve", i);
      auto value = qobject_cast<QLabel *>(get("caeCurveValue"))->text();
      check(value.contains(expected), "history " + value);
      qInfo() << "E07D PASS history" << value;
      wait(1410);
    };
    mark("从初始帧切到末帧，右端节点位移约为 2.12245e-7 m");
    select("caeFrame", 4);
    check(viewer_->current_time_step_index() == 4 &&
              viewer_->current_scalar_array().contains("disp",
                                                       Qt::CaseInsensitive),
          "last frame");
    const auto maximum = viewer_->mapper_->GetScalarRange()[1];
    check(viewer_->mapper_->GetScalarRange()[0] == 0. &&
              std::abs(maximum - 2.12244897959e-7) < 1e-16 &&
              viewer_->lut_->GetRange()[1] == maximum,
          "displacement magnitude " + QString::number(maximum, 'g', 12));
    qInfo() << "E07D PASS displacement magnitude and legend" << maximum;
    series("tip_z", "2.122449e-07 m");
    mark("逐条检查支座反力，左侧为零，右侧为 −10000 N");
    series("left_reaction", "left_reaction = 0 N");
    series("right_reaction", "right_reaction = -10000 N");
    button("caeBack");
    button("caeClose");
    mark("文件 → 导入 → 模型，选定位移算例。核对默认斜坡与指定幅值两种边界");
    module(8);
    findChild<QAction *>("importModel")->trigger();
    wait(490);
    dialog = qobject_cast<QFileDialog *>(get("modelFileDialog"));
    dialog->setDirectory(src);
    input("fileNameEdit", "e07-motion.inp");
    check(QMetaObject::invokeMethod(dialog, "accept"),
          "choose prescribed motion");
    wait(900);
    report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
    report->moveCursor(QTextCursor::End);
    check(report->toPlainText().contains("× Ramp") &&
              report->toPlainText().contains("× Drive"),
          "motion report " + report->toPlainText());
    select("inpModelE", 2);
    wait(1450);
    button("inpModelOk");
    wait(900);
    check(active_model_name_ == "e07-motion" && child_count("BC") == 8 &&
              child_count("Functions") == 2,
          "motion tree " + active_model_name_);
    auto checkMotionStep = [&] {
      auto step = qobject_cast<QComboBox *>(get("caeCurrentStep"));
      check(step && step->currentText() == "Motion" && step->count() == 2 &&
                step->findText("Push") == -1,
            "stale toolbar " + (step ? step->currentText() : QString()));
    };
    checkMotionStep();
    mark("确认顶部分析步从 Push 切到 Motion，编辑 Drive，检查四个总时间数据点");
    module(8);
    button("caeFunctions");
    cell(0, 0);
    button("caeEdit");
    check(qobject_cast<QComboBox *>(get("caeSpan"))->currentText() ==
                  "总时间" &&
              table()->rowCount() == 4 && text(1, 1) == "0.5" &&
              text(3, 1) == "0",
          "table span and end");
    wait(1300);
    button("caeCancel");
    button("caeClose");
    mark("边界条件管理器 → 编辑 TOP 的 U3，核对负位移、幅值和作用区域");
    button("caeBC");
    cell(7, 3);
    button("caeEdit");
    check(qobject_cast<QComboBox *>(get("caeAmplitude"))->currentText() ==
                  "Drive" &&
              qobject_cast<QComboBox *>(get("caeRegion"))->currentText() ==
                  "TOP" &&
              qobject_cast<QLineEdit *>(get("caeVariable"))->text() ==
                  "disp_z" &&
              qobject_cast<QLineEdit *>(get("caeValue"))->text().toDouble() ==
                  -2.e-5,
          "U3 editor");
    wait(1500);
    mark("把位移大小改为 −0.00004，检查幅值引用保留，保存重开");
    input("caeValue", "-0.00004");
    button("caeOK");
    button("caeClose");
    check(save_project(project_path_) && load_project(project_path_),
          "reopen motion");
    checkMotionStep();
    auto motion = MooseInputGenerator::generate(generator_input());
    check(motion.bcs.count("type = FunctionDirichletBC") == 2 &&
              motion.bcs.count("boundary = TOP") == 2 &&
              motion.functions.contains("x = '0 0.25 0.75 1'") &&
              motion.functions.contains("y = '0 -2e-05 -4e-05 0'") &&
              motion.functions.contains("y = '0 1e-05'") &&
              !motion.functions.contains("_cae_") &&
              !motion.bcs.contains("amplitude_scale"),
          "motion input " + motion.functions + motion.bcs);
    qInfo("E07E PASS two scaled displacement functions, six fixed DOFs, edited "
          "U3 reload");
    mark("独立 MCP 读取新模型，核对两条幅值与八条边界条件");
    module(8);
    button("caeExchange");
    checkBridge();
    button("caeClose");
    qInfo("E07E PASS motion MCP");
    mark("导入 e05-node-set.inp，核对 JOINT 的两行分量合为一条节点集集中力");
    findChild<QAction *>("importModel")->trigger();
    wait(490);
    dialog = qobject_cast<QFileDialog *>(get("modelFileDialog"));
    dialog->setDirectory(src);
    input("fileNameEdit", "e05-node-set.inp");
    check(QMetaObject::invokeMethod(dialog, "accept"), "choose grouped forces");
    wait(900);
    report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
    report->moveCursor(QTextCursor::End);
    check(report->toPlainText().contains("1 个节点集中力"),
          "node set report " + report->toPlainText());
    select("inpModelE", 2);
    wait(1400);
    button("inpModelOk");
    wait(900);
    check(active_model_name_ == "e05-node-set" && child_count("Loads") == 1 &&
              params("Loads")["node_set"] == "JOINT" &&
              params("Loads")["node_targets"].toMap().size() == 3,
          "single JOINT entry");
    auto groupedLoads = MooseInputGenerator::generate(generator_input()).loads;
    check(groupedLoads.count("type = ConstantPointSource") == 6 &&
              groupedLoads.count("value = 120") == 3 &&
              groupedLoads.count("value = -30") == 3,
          "per node values " + groupedLoads);
    mark("载荷管理器 → 编辑 JOINT，检查三个节点各承受 CF1 为 120、CF3 为 −30");
    module(8);
    button("caeLoads");
    cell(0, 3);
    button("caeEdit");
    auto hiddenControl = [&](QString key) {
      auto field = get("caeLoadNodeSet")->window()->findChild<QWidget *>(key);
      return field && !field->isVisible();
    };
    auto loadSet = [&] {
      return qobject_cast<QComboBox *>(get("caeLoadNodeSet"));
    };
    check(loadSet()->isVisible() && loadSet()->currentText() == "JOINT" &&
              hiddenControl("caeFirstNode"),
          "set editor");
    wait(1400);
    input("caeValue", "-40");
    button("caeOK");
    check(params("Loads")["components"] == "120 0 -40",
          "edited JOINT " + qobject_cast<QLabel *>(get("caeMessage"))->text());
    mark("新建集中力 PairForce，选 Push 步，继续 → 集合，检查未选集合无法继续");
    button("caeNew");
    input("caeName", "PairForce");
    select("caeKind", 7);
    button("caeContinue");
    button("caeLoadSets");
    button("caeContinue");
    check(loadSet()->isEnabled() && loadSet()->currentIndex() == -1 &&
              hiddenControl("caeOK"),
          "missing set");
    wait(750);
    mark("选择 PAIRLOAD，核对两节点高亮，返回上一步再继续，在 CF2 中输入 10");
    select("caeLoadNodeSet", loadSet()->findText("PAIRLOAD"));
    wait(1250);
    button("caeContinue");
    button("caeBack");
    check(loadSet()->currentText() == "PAIRLOAD", "set back");
    button("caeContinue");
    input("caeC2", "10");
    wait(1200);
    button("caeOK");
    check(child_count("Loads") == 2 &&
              params("Loads", 1)["node_targets"].toMap().size() == 2,
          "pair creation " + qobject_cast<QLabel *>(get("caeMessage"))->text());
    wait(1200);
    button("caeClose");
    mark("保存重开，复核两个集合的八个非零载荷分量与节点集名称，取消修改");
    check(save_project(project_path_) && load_project(project_path_),
          "reopen set forces");
    groupedLoads = MooseInputGenerator::generate(generator_input()).loads;
    check(groupedLoads.count("type = ConstantPointSource") == 8 &&
              groupedLoads.count("value = -40") == 3 &&
              groupedLoads.count("value = 10") == 2,
          "group reload " + groupedLoads);
    module(8);
    button("caeLoads");
    cell(1, 3);
    button("caeEdit");
    check(loadSet()->currentText() == "PAIRLOAD" &&
              qobject_cast<QLineEdit *>(get("caeC2"))->text() == "10",
          "reopened PAIRLOAD");
    input("caeC2", "90");
    button("caeCancel");
    button("caeClose");
    check(MooseInputGenerator::generate(generator_input()).loads ==
              groupedLoads,
          "cancel set");
    qInfo("E05D PASS 3+2 nodes, 2 records, 8 sources, reload and cancel");
    mark("独立 MCP 连接当前模型，核对节点集载荷修改后只读自测通过");
    button("caeExchange");
    checkBridge();
    button("caeClose");
    qInfo("E05D PASS read-only MCP");
    mark("导入 e05-add.inp，检查 Push 步四个共享自由度的合力");
    findChild<QAction *>("importModel")->trigger();
    wait(490);
    dialog = qobject_cast<QFileDialog *>(get("modelFileDialog"));
    dialog->setDirectory(src);
    input("fileNameEdit", "e05-add.inp");
    check(QMetaObject::invokeMethod(dialog, "accept"), "choose shared forces");
    wait(950);
    report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
    auto details = report->toPlainText();
    check(details.contains("2 个节点集中力") &&
              details.contains("4 个共享节点自由度") &&
              details.count("CF1 = 130") == 2 && details.count("CF3 = 0") == 2,
          "force totals " + details);
    report->moveCursor(QTextCursor::End);
    select("inpModelE", 2);
    wait(2400);
    button("inpModelOk");
    wait(950);
    check(active_model_name_ == "e05-add" && child_count("Loads") == 2 &&
              params("Loads")["node_set"] == "JOINT" &&
              params("Loads")["components"] == "120 0 -30" &&
              params("Loads", 1)["node_set"] == "PAIRLOAD" &&
              params("Loads", 1)["components"] == "10 0 30",
          "editable vectors");
    auto verifySum = [&](double shared) {
      auto out = MooseInputGenerator::generate(generator_input());
      check(out.errors.empty() &&
                out.loads.count("type = ConstantPointSource") == 10,
            "shared sources " + out.errors.join(" "));
      QMap<QString, QMap<QString, double>> sum;
      for (auto block : out.loads.split("  []")) {
        if (!block.contains("type = ConstantPointSource"))
          continue;
        auto field = [&](QString key) {
          return block.section("    " + key + " = ", 1, 1)
              .section('\n', 0, 0)
              .trimmed()
              .remove('\'');
        };
        sum[field("point")][field("variable")] += field("value").toDouble();
      }
      int pairs = 0, single = 0;
      for (const auto &vector : sum) {
        check(vector.size() == 2 && vector.contains("disp_x") &&
                  vector.contains("disp_z"),
              "shared directions");
        if (vector.value("disp_z") == 0 && vector.value("disp_x") == shared)
          ++pairs;
        if (vector.value("disp_z") == -30 && vector.value("disp_x") == 120)
          ++single;
      }
      check(pairs == 2 && single == 1, "shared point sums " + out.loads);
      qInfo() << "E05E PASS shared nodes" << pairs << "CF1" << shared
              << "CF3 0, third node CF1 120 CF3 -30";
    };
    verifySum(130);
    mark("载荷管理器 → 编辑 Force-1，核对 JOINT 的两条 CF1 已相加为 120");
    module(8);
    button("caeLoads");
    cell(0, 3);
    button("caeEdit");
    check(loadSet()->currentText() == "JOINT" &&
              qobject_cast<QLineEdit *>(get("caeC1"))->text() == "120",
          "added component");
    wait(1500);
    button("caeCancel");
    mark(
        "编辑 Force-2，将 PAIRLOAD 的 CF1 改为 −120，两个共享节点的力完全抵消");
    cell(1, 3);
    button("caeEdit");
    check(loadSet()->currentText() == "PAIRLOAD", "independent shared set");
    input("caeC1", "-120");
    wait(1400);
    button("caeOK");
    button("caeClose");
    verifySum(0);
    mark("保存重开，核对两条独立载荷、第三个节点的力和 MCP 只读会话");
    check(save_project(project_path_) && load_project(project_path_),
          "shared force reload");
    verifySum(0);
    module(8);
    button("caeExchange");
    checkBridge();
    button("caeClose");
    qInfo("E05E PASS shared DOFs, editable loads, reload and read-only MCP");
    mark("导入 e07-overlap.inp，检查 BASE 和 CAP "
         "共享一个单元，保留两个原始集合");
    findChild<QAction *>("importModel")->trigger();
    wait(490);
    dialog = qobject_cast<QFileDialog *>(get("modelFileDialog"));
    dialog->setDirectory(src);
    input("fileNameEdit", "e07-overlap.inp");
    check(QMetaObject::invokeMethod(dialog, "accept"),
          "choose overlapping regions");
    wait(950);
    report = qobject_cast<QPlainTextEdit *>(get("inpModelReport"));
    check(report->toPlainText().contains("截面重叠 · 1 个单元"),
          "overlap warning " + report->toPlainText());
    select("inpModelE", 2);
    wait(1900);
    button("inpModelOk");
    wait(1000);
    check(active_model_name_ == "e07-overlap", "overlap model");
    auto checkOverlap = [&](bool conflict) {
      auto raw =
          QJsonDocument::fromJson(params("Mesh")["inp_sets"].toByteArray())
              .object();
      check(raw["E:BEAM.BASE"].toArray() == QJsonArray{1, 2} &&
                raw["E:BEAM.CAP"].toArray() == QJsonArray{2, 3} &&
                raw["E:GMP_SHARED_1"].toArray() == QJsonArray{2},
            "original mesh sets " +
                QString::fromUtf8(QJsonDocument(raw).toJson()));
      auto g = QString("GMP_SHARED_1");
      for (int i = 0; i < 2; ++i) {
        auto mat = find_root_item("Materials")->child(i)->text(0);
        auto blocks = params("Materials", i)["block"].toString().split(' ');
        check(blocks.contains(g) ==
                      (conflict ? mat == "Copper" : mat == "Steel") &&
                  blocks.contains(mat == "Steel" ? "GMP_REGION_1"
                                                 : "GMP_REGION_2"),
              "effective material " + mat + blocks.join(" "));
      }
      int issues = 0;
      for (auto item : collect_workflow_issues())
        if (item.toMap()["code"] == "CELL_SECTION_OVERLAP" &&
            item.toMap()["assignment_region"] == g)
          ++issues;
      check(issues == int(conflict),
            "overlap preflight " + QString::number(issues));
      qInfo() << "E07F PASS original sets 1+2 and 2+3, shared element 2, winner"
              << (conflict ? "Copper" : "Steel") << "preflight overlap"
              << issues;
    };
    checkOverlap(true);
    module(2);
    mark("截面指派管理器 → 选中黄色重叠区，先指派的钢被覆盖，后指派的铜生效");
    button("sectionManager");
    auto sharedRow = [&](QString material, QString status, int col) {
      auto t = qobject_cast<QTableWidget *>(get("assignmentTable"));
      for (int row = 0; row < t->rowCount(); ++row) {
        if (t->item(row, 0)->text() != "GMP_SHARED_1" ||
            t->item(row, 2)->text() != material)
          continue;
        check(t->item(row, 3)->text() == status,
              "status " + t->item(row, 3)->text());
        auto entry = t->item(row, col);
        t->scrollToItem(entry);
        wait(290);
        click(t->viewport(), t->visualItemRect(entry).center());
        wait(1050);
        return;
      }
      check(false, "missing shared row " + material);
    };
    sharedRow("Steel", "重叠 · 被覆盖", 0);
    sharedRow("Copper", "重叠 · 生效", 0);
    check(viewer_->is_mesh_entity_preview_visible(3, 3),
          "missing shared highlight");
    mark("抑制重叠区的铜指派，检查钢生效，其他两个区域保持不变");
    sharedRow("Copper", "重叠 · 生效", 4);
    checkOverlap(false);
    sharedRow("Steel", "已指派", 0);
    mark("恢复铜，验证重叠提示重新出现。再次抑制铜，只保留钢");
    sharedRow("Copper", "已抑制", 4);
    checkOverlap(true);
    sharedRow("Copper", "重叠 · 生效", 4);
    checkOverlap(false);
    button("managerClose");
    mark("保存重开，复核钢和铜的范围、抑制状态及 MCP 只读会话");
    check(save_project(project_path_) && load_project(project_path_),
          "reload overlap");
    checkOverlap(false);
    module(2);
    button("sectionManager");
    sharedRow("Copper", "已抑制", 0);
    button("managerClose");
    module(8);
    button("caeExchange");
    checkBridge();
    button("caeClose");
    qInfo("E07F PASS shared orphan assignment suppress resume, highlight, "
          "reload and read-only MCP");
    qInfo("cae_ui_e07_model_import PASS");
    return;
  }
  if (scenario == 12 || scenario == 13) {
    auto action = [&](QString key) {
      auto a = findChild<QAction *>(key);
      check(a && a->isEnabled() && a->isVisible(), "action " + key);
      a->trigger();
      wait();
    };
    auto message = [&] {
      return qobject_cast<QLabel *>(get("caeMessage"))->text();
    };
    auto until = [&](auto done, QString why) {
      QElapsedTimer deadline;
      deadline.start();
      while (!done() && deadline.elapsed() < 90000)
        wait(85);
      check(done(), why);
    };
    if (scenario == 12) {
      auto report = [&] {
        return qobject_cast<QLabel *>(get("lossReport"))->text();
      };
      for (int k : {2, 3, 4}) {
        auto ext = QStringList{"", "", "step", "igs", "inp"}[k];
        auto path = dir + "/Copy." + ext;
        mark("文件 → 导出部件 · " + ext.toUpper() +
             " 转换后回读并核对损失报告");
        action("exportPart");
        select("exchangeKind", k);
        input("exchangePath", path);
        button("exportFile");
        check(QFileInfo(path).size() > 0 && report().contains("回读"),
              "export " + message() + report());
        qInfo().noquote() << "R13 export" << ext << report();
        if (k == 4)
          check(report().contains("805") && report().contains("360"),
                "mesh losses");
        button("caeClose");
        mark("文件 → 导入部件 · " + ext.toUpper() + " 校验、命名和确认");
        action("importPart");
        auto dialog = qobject_cast<QFileDialog *>(get("partFileDialog"));
        dialog->setDirectory(dir);
        dialog->selectNameFilter(dialog->nameFilters().at(k - 1));
        dialog->selectFile(path);
        wait(750);
        check(QMetaObject::invokeMethod(dialog, "accept"), "open CAD");
        wait();
        check(qobject_cast<QComboBox *>(get("exchangeKind"))->currentIndex() ==
                  k,
              "filter");
        auto options = qobject_cast<QTabWidget *>(get("transferOptions"));
        if (k == 4) {
          auto bad = dir + "/unsupported.inp";
          QFile f(bad);
          check(f.open(QIODevice::WriteOnly), "bad INP");
          f.write("*Node\n1,0,0,0\n*Element, type=C3D20\n");
          f.close();
          input("exchangePath", bad);
          button("inspectFile");
          check(message().contains("C3D20") &&
                    !get("acceptImport")->isEnabled() &&
                    child_count("Mesh") == 1,
                "unsupported INP");
        }
        if (k == 2) {
          auto broken = dir + "/broken.step";
          QFile b(broken);
          check(b.open(QIODevice::WriteOnly), "invalid step");
          b.write("wrong-format");
          b.close();
          input("exchangePath", broken);
          button("inspectFile");
          check(!get("acceptImport")->isEnabled() &&
                    get("exchangePath")->isEnabled() &&
                    child_count("Parts") == 1,
                "failed import");
        }
        input("exchangePath", path);
        input("transferName", "Copy_" + ext);
        if (k != 4) {
          qobject_cast<QCheckBox *>(get("transferRepair"))->setChecked(true);
          options->setCurrentIndex(1);
          wait();
          options->setCurrentIndex(2);
          wait();
          if (k == 3) {
            qobject_cast<QCheckBox *>(get("transferMultiply"))
                ->setChecked(true);
            qobject_cast<QDoubleSpinBox *>(get("transferScale"))->setValue(0.5);
            wait();
          }
        }
        button("inspectFile");
        check(get("saveTransferReport")->isEnabled(), "import report");
        check(get("acceptImport")->isEnabled() && report().contains("回读"),
              "read " + message());
        qInfo().noquote() << "R13 import" << ext << report();
        if (k == 2)
          check(report().contains("1 体 · 6 面 · 24 × 10 × 10"),
                "STEP dimensions");
        if (k == 3)
          check(report().contains("12 × 5 × 5"), "IGES scale");
        button("acceptImport");
        check(message().contains("已导入"), "accept " + message());
        button("caeClose");
      }
      mark("重开工程，检查转换后的独立部件和网格文件");
      check(save_project(project_path_) && load_project(project_path_),
            "reopen");
      check(child_count("Parts") == 3 && child_count("Mesh") == 2, "counts");
      for (int i : {1, 2})
        check(QFileInfo(params("Parts", i)["brep"].toString()).size() > 0,
              "reopen brep");
      check(QFileInfo(params("Mesh", 1)["path"].toString()).size() > 0,
            "reopen msh");
      mark("导出含两个实体的 STEP，核对尺寸、复合层级与文件单位");
      TopoDS_Compound pair;
      BRep_Builder builder;
      builder.MakeCompound(pair);
      builder.Add(pair, BRepPrimAPI_MakeBox(5, 6, 7).Shape());
      builder.Add(pair, BRepPrimAPI_MakeBox(gp_Pnt(15, 0, 0), 5, 6, 7).Shape());
      auto multi = dir + "/Pair.brep";
      check(BRepTools::Write(pair, QFile::encodeName(multi).constData()),
            "pair brep");
      check(add_child_item(find_root_item("Parts"), "Pair", "Parts",
                           {{"type", "Part"}, {"brep", multi}}),
            "pair source");
      module(9);
      auto exportSource = [&](int kind, QString name, QString path,
                              bool original = false) {
        action("exportPart");
        select("exchangeKind", kind);
        auto list = qobject_cast<QComboBox *>(get("exchangeSource"));
        int idx = list->findText(name);
        check(idx >= 0, "export source " + name);
        select("exchangeSource", idx);
        if (original)
          button("exportOriginalInp");
        input("exchangePath", path);
        button("exportFile");
        check(QFileInfo(path).size() > 0, "export " + message());
      };
      auto step = dir + "/Pair.step";
      exportSource(2, "Pair", step);
      check(report().contains("2 体") && report().contains("20 × 6 × 7"),
            "STEP pair " + report());
      qInfo().noquote() << "R24 PASS STEP" << report();
      button("caeClose");
      mark("读取 STEP，选择每个实体创建独立部件，重名时整批不写入");
      auto importSource = [&](int kind, QString file) {
        action("importPart");
        auto dialog = qobject_cast<QFileDialog *>(get("partFileDialog"));
        dialog->setDirectory(QFileInfo(file).absolutePath());
        dialog->selectNameFilter(dialog->nameFilters().at(kind - 1));
        wait();
        input("fileNameEdit", QFileInfo(file).fileName());
        check(dialog->selectedFiles().size() == 1 &&
                  QFileInfo(dialog->selectedFiles().first()) == QFileInfo(file),
              "file selection " + file);
        check(QMetaObject::invokeMethod(dialog, "accept"), "import");
        wait();
      };
      importSource(2, step);
      select("transferBodies", 1);
      input("transferName", "Panel");
      button("inspectFile");
      check(get("acceptImport")->isEnabled() && report().contains("拆成 2") &&
                report().contains("STEP 文件单位"),
            "split " + message() + report());
      auto beforeParts = child_count("Parts");
      button("acceptImport");
      check(child_count("Parts") == beforeParts + 2 &&
                find_root_item("Parts")->child(beforeParts)->text(0) ==
                    "Panel-1",
            "split count " + message());
      button("caeClose");
      importSource(2, step);
      select("transferBodies", 1);
      input("transferName", "Panel");
      button("inspectFile");
      button("acceptImport");
      check(child_count("Parts") == beforeParts + 2 &&
                message().contains("不重复"),
            "atomic names");
      button("caeClose");
      mark("导入二次网格，核对三个集合与未传递定义，明确确认后写入");
      importSource(4, src + "r24-quadratic.inp");
      input("transferName", "SecondOrder");
      button("inspectFile");
      check(!get("acceptImport")->isEnabled() && report().contains("C3D20") &&
                report().contains("C3D10") && report().contains("*BOUNDARY") &&
                report().contains("3 个集合"),
            "sets " + message() + report());
      qInfo().noquote() << "R24 PASS INP losses" << report();
      button("transferMeshOnly");
      button("acceptImport");
      check(message().contains("已导入"), "accept " + message());
      button("caeClose");
      check(save_project(project_path_) && load_project(project_path_),
            "R24 reopen");
      auto meshData = params("Mesh", 2);
      auto data = fileText(meshData["path"].toString());
      check(data.contains("101 11 2 1 1 1 2 3 4 5 6 7 8 10 9") &&
                data.contains("202 17 2 1 1 11 12 13 14 15 16 17 18 19 22 27 "
                              "20 28 21 29 30 23 26 24 25"),
            "mid-edge order");
      mark("重开工程并回写 INP，检查二次单元中间节点次序和集合成员");
      auto round = dir + "/Round.inp";
      exportSource(4, "SecondOrder", round);
      auto inp = fileText(round);
      check(inp.contains("11, 12, 13, 14") &&
                inp.contains("*Elset, elset=BODY\n101, 202") &&
                inp.contains("*Nset, nset=BASE\n11, 12, 13, 14") &&
                inp.contains("25,\n26, 27, 28, 29, 30") &&
                !inp.contains("*Material"),
            "roundtrip");
      qInfo("R24 PASS C3D10 C3D20 order and 3 sets after reopen");
      wait(1200);
      button("caeClose");
      mark("导入两个共享局部编号的实体实例，检查平移后旋转与实例集合");
      auto pairInp = src + "e07-instances.inp";
      importSource(4, pairInp);
      input("transferName", "PairMesh");
      button("inspectFile");
      check(!get("acceptImport")->isEnabled() && report().contains("8 节点") &&
                report().contains("7 个集合") && report().contains("*ASSEMBLY"),
            "pair " + message() + report());
      button("transferMeshOnly");
      button("acceptImport");
      check(message().contains("已导入"), "pair import " + message());
      button("caeClose");
      check(save_project(project_path_) && load_project(project_path_),
            "pair reopen");
      mark("重开后导出展开网格，核对右侧节点坐标及作用域不同的同名集合");
      auto flat = dir + "/Flat.inp";
      exportSource(4, "PairMesh", flat);
      auto flatData = fileText(flat);
      check(flatData.contains("nset=RIGHT.TIP\n6") &&
                flatData.contains("nset=LEFT.TIP\n2") &&
                flatData.contains("nset=JOINT\n5, 6, 7"),
            "sets " + flatData);
      auto coord = flatData.split("\n")
                       .filter(QRegularExpression("^6,"))
                       .value(0)
                       .split(",");
      check(coord.size() == 4 && std::abs(coord[1].toDouble()) < 1.e-9 &&
                std::abs(coord[2].toDouble() - 3) < 1.e-9,
            "placement " + flatData);
      button("caeClose");
      mark("选择导出导入时的 INP 原件，核对材料、分析步和边界定义逐字节一致");
      auto exact = dir + "/Original.inp";
      exportSource(4, "PairMesh", exact, true);
      check(fileText(exact) == fileText(pairInp), "original INP");
      qInfo(
          "E07 PASS rotated translated instances, 7 sets, full original bytes");
      button("caeClose");
      module(2);
      mark("文件 → 宏管理器，录制手工材料和截面定义");
      action("macroManager");
      button("macroCreate");
      input("macroName", "ElasticPair");
      button("macroContinue");
      button("newMaterial");
      input("elasticE", "210000000000");
      input("elasticNu", "0.3");
      button("materialOk");
      button("newSection");
      button("sectionContinue");
      button("sectionOk");
      check(child_count("Materials") == 1 && child_count("Sections") == 1,
            "record material and section");
      mark("录制期间重新打开管理器，禁止覆盖、运行、删除或重新加载");
      action("macroManager");
      for (const auto &key :
           {"macroCreate", "macroDelete", "macroReload", "macroRun"})
        check(!get(key)->isEnabled(), "busy macro");
      button("macroFinish");
      check(message().contains("2 个"), "macro " + message());
      button("caeClose");
      mark("在同一工程回放，拒绝只读写入和重名冲突");
      action("macroManager");
      button("macroReload");
      button("macroRun");
      auto script = qobject_cast<QPlainTextEdit *>(get("caeScript"));
      auto original = script->toPlainText();
      auto ops = QJsonDocument::fromJson(original.toUtf8()).array();
      check(ops.size() == 2, "macro saved");
      button("checkScript");
      check(!get("runScript")->isEnabled() && message().contains("只读"),
            "read only");
      allow_model_writes_->trigger();
      auto before = model_session_.revision();
      button("checkScript");
      check(!get("runScript")->isEnabled() &&
                message().contains("DUPLICATE_NAME"),
            "conflict " + message());
      auto fix = original;
      auto mat = find_root_item("Materials")->child(0)->text(0),
           sec = find_root_item("Sections")->child(0)->text(0);
      fix.replace("\"" + mat + "\"", "\"Alloy\"");
      script->setPlainText(fix);
      button("checkScript");
      check(!get("runScript")->isEnabled() && child_count("Materials") == 1 &&
                model_session_.revision() == before,
            "partial rollback");
      mark("修正引用和名称，预检两项，整批回放后撤销");
      fix.replace("\"" + sec + "\"", "\"Core\"");
      script->setPlainText(fix);
      button("checkScript");
      check(get("runScript")->isEnabled() &&
                model_session_.revision() == before,
            "preflight " + message());
      button("runScript");
      check(child_count("Materials") == 2 &&
                params("Sections", 1)["material"] == "Alloy",
            "batch " + message());
      button("undoScript");
      check(child_count("Materials") == 1 && child_count("Sections") == 1,
            "undo " + message());
      button("checkScript");
      button("runScript");
      button("caeClose");
      mark("按对象 ID 更新、重命名，核对回放结果和引用传播");
      action("runCaeScript");
      auto id = find_root_item("Materials")
                    ->child(1)
                    ->data(0, PropertyEditor::kObjectIdRole)
                    .toString();
      QJsonArray edits{
          QJsonObject{{"op", "update"},
                      {"object_id", id},
                      {"set", QJsonObject{{"youngs_modulus", "70000000000"}}}},
          QJsonObject{
              {"op", "rename"}, {"object_id", id}, {"name", "Aluminium"}}};
      qobject_cast<QPlainTextEdit *>(get("caeScript"))
          ->setPlainText(QJsonDocument(edits).toJson());
      button("checkScript");
      check(get("runScript")->isEnabled(), "edit " + message());
      button("runScript");
      check(params("Materials", 1)["youngs_modulus"].toDouble() == 7.e10 &&
                params("Sections", 1)["material"] == "Aluminium",
            "propagation");
      button("caeClose");
      mark("录制创建、修改、重命名、删除和现有对象更新，保留操作顺序");
      module(2);
      action("macroManager");
      button("macroCreate");
      input("macroName", "A_Order");
      button("macroContinue");
      button("newMaterial");
      input("materialName", "Trial");
      input("elasticE", "41000000000");
      input("elasticNu", "0.22");
      button("materialOk");
      auto trial = find_root_item("Materials")->child(2);
      check(trial && trial->text(0) == "Trial", "trial material");
      auto trialId = trial->data(0, PropertyEditor::kObjectIdRole).toString();
      QJsonArray retouch{
          QJsonObject{{"op", "update"},
                      {"object_id", trialId},
                      {"set", QJsonObject{{"youngs_modulus", "53000000000"}}}},
          QJsonObject{
              {"op", "rename"}, {"object_id", trialId}, {"name", "TrialB"}},
          QJsonObject{{"op", "delete"}, {"object_id", trialId}},
          QJsonObject{{"op", "update"},
                      {"object_id", id},
                      {"set", QJsonObject{{"youngs_modulus", "71000000000"}}}}};
      action("runCaeScript");
      qobject_cast<QPlainTextEdit *>(get("caeScript"))
          ->setPlainText(QJsonDocument(retouch).toJson());
      button("checkScript");
      button("runScript");
      button("caeClose");
      action("macroStop");
      check(message().contains("5 个操作"), "ordered macro " + message());
      auto recorded = QJsonDocument::fromJson(
                          fileText(dir + "/macros/A_Order.json").toUtf8())
                          .array();
      QStringList order;
      for (auto value : recorded)
        order << value.toObject()["op"].toString();
      check(order.join(",") == "create,update,rename,delete,update" &&
                recorded.at(3).toObject()["target_alias"] == "new_0",
            "order");
      button("macroReload");
      auto list = qobject_cast<QListWidget *>(get("macroFiles"));
      list->setCurrentItem(
          list->findItems("A_Order.json", Qt::MatchExactly).first());
      button("macroRun");
      mark("故意让第二条命令重名，检查第一条创建和版本均已回滚");
      auto code = qobject_cast<QPlainTextEdit *>(get("caeScript"));
      auto broken = recorded;
      broken[1] = QJsonObject{
          {"op", "rename"}, {"target_alias", "new_0"}, {"name", "Aluminium"}};
      code->setPlainText(QJsonDocument(broken).toJson());
      auto reset = params("Materials", 1);
      reset["youngs_modulus"] = "70000000000";
      check(commit_object_edit(find_root_item("Materials")->child(1),
                               "Aluminium", reset),
            "reset modulus");
      auto version = model_session_.revision();
      button("checkScript");
      check(message().contains("DUPLICATE_NAME") &&
                !get("runScript")->isEnabled() &&
                child_count("Materials") == 2 &&
                model_session_.revision() == version,
            "alias rollback " + message());
      wait(900);
      mark("恢复操作顺序，按批内别名回放，检查临时材料未残留");
      code->setPlainText(QJsonDocument(recorded).toJson());
      button("checkScript");
      check(get("runScript")->isEnabled(), "alias check " + message());
      button("runScript");
      check(child_count("Materials") == 2 &&
                params("Materials", 1)["youngs_modulus"].toDouble() == 7.1e10 &&
                message().contains("成功"),
            "alias run " + message());
      qInfo(
          "R24 PASS create update rename delete update alias rollback replay");
      mark("撤销混合宏，核对原材料模量、对象数量和引用");
      button("undoScript");
      check(child_count("Materials") == 2 &&
                params("Materials", 1)["youngs_modulus"].toDouble() == 7e10 &&
                params("Sections", 1)["material"] == "Aluminium" &&
                !get("undoScript")->isEnabled(),
            "undo mixed");
      button("checkScript");
      button("runScript");
      check(params("Materials", 1)["youngs_modulus"].toDouble() == 7.1e10,
            "repeat mixed");
      button("caeClose");
      mark("创建同名宏被拒绝，多选禁用运行，取消删除不改文件");
      action("macroManager");
      button("macroCreate");
      input("macroName", "ElasticPair");
      button("macroContinue");
      check(message().contains("新名称"), "duplicate macro");
      button("macroCancel");
      auto files = qobject_cast<QListWidget *>(get("macroFiles"));
      check(files->count() == 2, "macro count");
      files->selectAll();
      check(!get("macroRun")->isEnabled(), "multi macro run");
      auto confirm = [&](QMessageBox::StandardButton answer) {
        QTimer::singleShot(recording ? 450 : 40, this, [answer] {
          if (auto dlg = qobject_cast<QMessageBox *>(
                  QApplication::activeModalWidget()))
            dlg->button(answer)->click();
        });
        button("macroDelete");
      };
      confirm(QMessageBox::Cancel);
      check(files->count() == 2, "cancel delete");
      mark("只删除测试副本，检查管理器重新加载后原宏仍在");
      for (const auto &name : {"ElasticPair", "A_Order"})
        check(QFile::copy(dir + "/macros/" + name + ".json",
                          dir + "/macros/copy_" + name + ".json"),
              "duplicate for deletion");
      button("macroReload");
      files->clearSelection();
      for (auto item : files->findItems("copy_", Qt::MatchStartsWith))
        item->setSelected(true);
      check(files->selectedItems().size() == 2, "copy selection");
      confirm(QMessageBox::Ok);
      check(files->count() == 2 &&
                files->findItems("copy_", Qt::MatchStartsWith).empty(),
            "delete copies");
      qInfo("R25 PASS busy duplicate multi-delete cancel mixed undo replay");
      allow_model_writes_->setChecked(false);
      button("caeClose");
      mark("重读双实例 INP，选择可编辑材料和截面，缺少模量单位时禁止写入");
      auto importElastic = [&](QString meshName, QString file, bool density) {
        importSource(4, file);
        input("transferName", meshName);
        button("inspectFile");
        check(report().contains("1 个材料") &&
                  report().contains("1 个实体截面"),
              "material preview " + report());
        auto view = qobject_cast<QScrollArea *>(get("importReportView"));
        auto bar = view->verticalScrollBar();
        bar->setValue(bar->maximum());
        wait(460);
        check(bar->value() == bar->maximum() &&
                  view->widget()->geometry().bottom() <=
                      view->viewport()->rect().bottom() + 1,
              "report last line");
        button("transferElastic");
        check(!get("acceptImport")->isEnabled(), "unknown INP units");
        select("transferModulus", 2);
        if (density) {
          check(!get("acceptImport")->isEnabled(), "unknown density units");
          select("transferDensity", 3);
        }
        check(get("acceptImport")->isEnabled(), "import units selected");
        for (auto key : {"acceptImport", "caeClose"}) {
          auto control = get(key);
          check(rect().contains(mapFromGlobal(
                    control->mapToGlobal(control->rect().bottomRight()))),
                QString("clipped import control ") + key);
        }
        wait(800);
        button("acceptImport");
      };
      int meshCount = child_count("Mesh");
      importElastic("PairElastic", pairInp, false);
      check(message().contains("已导入") && child_count("Materials") == 3 &&
                child_count("Sections") == 3 &&
                child_count("Mesh") == meshCount + 1 &&
                params("Sections", 2)["material"] == "Steel" &&
                params("Sections", 2)["block"].toString().isEmpty(),
            "material transaction " + message() + report());
      button("caeClose");
      mark("属性模块打开 Steel，确认 210000 MPa 已转为 "
           "Pa，修改泊松比并保存重开");
      module(2);
      auto steel = find_root_item("Materials")->child(2);
      check(steel->text(0) == "Steel", "imported steel");
      model_tree_->setCurrentItem(steel);
      wait(700);
      button("editElastic");
      check(
          qobject_cast<QLineEdit *>(get("elasticE"))->text().toDouble() ==
                  2.1e11 &&
              qobject_cast<QLineEdit *>(get("elasticNu"))->text().toDouble() ==
                  .3,
          "steel values");
      input("elasticNu", "0.29");
      button("materialOk");
      check(save_project(project_path_) && load_project(project_path_),
            "properties reload");
      check(params("Mesh", meshCount)["transfer_report"].toString().contains(
                "MPa") &&
                params("Materials", 2)["poissons_ratio"].toDouble() == .29 &&
                params("Sections", 2)["material"] == "Steel",
            "material persistence");
      mark("副本新增密度，补选 g/cm³ 后确认。材料重名时整批拒绝，模型不变");
      QFile duplicate(dir + "/Density.inp");
      auto deck =
          fileText(pairInp).replace("*Step", "*Density\n7.85\n*Step").toUtf8();
      check(duplicate.open(QIODevice::NewOnly | QIODevice::WriteOnly) &&
                duplicate.write(deck) == deck.size(),
            "density fixture");
      duplicate.close();
      auto beforeDuplicate = model_session_.revision();
      importElastic("PairDuplicate", duplicate.fileName(), true);
      qInfo() << "E07B PASS density unit guard and visible import buttons"
              << size();
      check(message().contains("重名") &&
                model_session_.revision() == beforeDuplicate &&
                child_count("Mesh") == meshCount + 1 &&
                child_count("Materials") == 3 && child_count("Sections") == 3,
            "duplicate material " + message());
      button("caeClose");
      qInfo("E07B PASS INP elastic MPa to Pa, unassigned section, editable, "
            "reload and collision rollback");
    } else {
      mark("创建作业并选择云端队列，拦截非 HTTPS 地址与过期时间");
      button("caeJobs");
      button("caeNew");
      input("caeName", "Heat-Queue");
      button("caeContinue");
      auto stopUrl = qEnvironmentVariable("GMP_R24_STOP");
      select("caeTarget", 2);
      if (!stopUrl.isEmpty()) {
        auto choices = qobject_cast<QComboBox *>(get("caeQueue"));
        check(choices->findText("Cloud-Test") > 0 &&
                  choices->findText("C06") == -1,
              "cloud queue isolation");
        select("caeQueue", choices->findText("Cloud-Test"));
      }
      if (qEnvironmentVariableIsSet("GMP_TEST_QUEUE_SWITCH")) {
        mark("同地址从云端切到 LIMS 队列，清除旧探测状态并定位新队列");
        auto queue = qobject_cast<QComboBox *>(get("caeQueue"));
        auto health = qobject_cast<QLabel *>(get("queueStatus"));
        input("caeServer", "https://example.invalid");
        select("caeTarget", 1);
        input("caeServer", "https://example.invalid");
        select("caeTarget", 2);
        check(queue->currentText() == "Cloud", "cloud name");
        health->setText("old");
        health->setToolTip("stale");
        select("caeTarget", 1);
        check(queue->currentText() == "Local" && health->text().isEmpty() &&
                  health->toolTip().isEmpty(),
              "same address stale status");
        qInfo("R25 PASS same address queue refresh");
        if (qEnvironmentVariableIsSet("GMP_E07_QUEUES")) {
          mark("两个独立测试队列，先查 Slow 再切到 "
               "Fast，迟到的响应不能覆盖当前求解器");
          select("caeQueue", queue->findText("Slow"));
          button("queueCheck");
          select("caeQueue", queue->findText("Fast"));
          button("queueCheck");
          until([&] { return get("queueCheck")->isEnabled(); },
                "health timeout");
          wait(2300);
          check(queue->currentText() == "Fast" &&
                    health->text().contains("在线") &&
                    health->toolTip().contains("默认求解器 · Fast-solver") &&
                    !health->toolTip().contains("Slow"),
                "stale reply " + health->toolTip());
          qInfo("E07 PASS independent queue late reply discarded");
        }
        select("caeTarget", 2);
      }
      input("caeServer", "http://example.invalid");
      button("caeOK");
      check(message().contains("HTTPS") && !child_count("Jobs"), "cloud guard");
      select("caeTarget", 0);
      select("caeWhen", 2);
      auto at = qobject_cast<QDateTimeEdit *>(get("caeAt"));
      at->setDateTime(QDateTime::currentDateTime().addSecs(-300));
      button("caeOK");
      check(message().contains("晚于") && !child_count("Jobs"),
            "schedule guard");
      mark("等待提交，核对快照并在启动前取消");
      select("caeWhen", 1);
      qobject_cast<QSpinBox *>(get("caeDelay"))->setValue(60);
      input("caeExec", dir + "/missing-solver");
      button("caeOK");
      button("caeSubmit");
      check(params("Jobs")["status"] == "Waiting" && !active_job_item_ &&
                QFileInfo(params("Jobs")["input"].toString()).size() > 0,
            "waiting " + message());
      auto tabs = qobject_cast<QTabWidget *>(get("caeMonitor"));
      auto log = tabs ? qobject_cast<QPlainTextEdit *>(tabs->widget(0)) : nullptr;
      check(log && log->toPlainText().contains("尚未启动"), "waiting log");
      QTimer::singleShot(recording ? 480 : 65, this, [] {
        if (auto b =
                qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
          b->button(QMessageBox::Yes)->click();
      });
      button("caeKill");
      check(params("Jobs")["status"] == "Terminated" && !active_job_item_,
            "stop before start");
      mark("短时延迟后启动失败，保留输入和失败记录");
      button("caeBack");
      button("caeEdit");
      qobject_cast<QSpinBox *>(get("caeDelay"))->setValue(2);
      button("caeOK");
      button("caeSubmit");
      check(params("Jobs")["status"] == "Waiting", "delay");
      until([&] { return params("Jobs")["status"] == "Failed"; },
            "delayed submission");
      qInfo() << "R13 PASS schedule waiting cancelled failed";
      wait(840);
      auto solver = qEnvironmentVariable("GMP_R13_SOLVER");
      auto checkResult = [&] {
        auto d = params("Jobs");
        QFile csv(d["csv"].toString());
        check(d["status"] == "Completed" && csv.open(QIODevice::ReadOnly) &&
                  QFileInfo(d["exodus"].toString()).size() > 0,
              "job failed " + d["reason"].toString());
        auto lines = QString::fromUtf8(csv.readAll()).trimmed().split('\n');
        auto col = lines.first().split(',').indexOf("ux_right");
        double tip = lines.last().split(',').value(col).toDouble();
        check(col >= 0 && qAbs(tip - .0002) < 1.e-10, "tip " + lines.last());
        qInfo() << "R13 solve" << d["type"] << d["job_id"] << d["solver_id"]
                << tip;
      };
      if (!solver.isEmpty()) {
        mark("修复运行程序，指定时间启动本地参考计算并核对结果");
        button("caeBack");
        button("caeEdit");
        input("caeExec", solver);
        input("caeArgs", "");
        select("caeWhen", 2);
        qobject_cast<QDateTimeEdit *>(get("caeAt"))
            ->setDateTime(QDateTime::currentDateTime().addSecs(5));
        button("caeOK");
        button("caeSubmit");
        check(params("Jobs")["status"] == "Waiting", "specific time");
        until(
            [&] {
              return QStringList{"Failed", "Completed"}.contains(
                  params("Jobs")["status"].toString());
            },
            "local recovery");
        checkResult();
        wait(880);
      }
      auto lims = qEnvironmentVariable("GMP_R13_LIMS");
      if (!lims.isEmpty()) {
        mark("改用 LIMS 队列立即提交，取得作业编号后断开监控");
        button("caeBack");
        button("caeEdit");
        select("caeTarget", 1);
        select("caeWhen", 0);
        auto queues = qobject_cast<QComboBox *>(get("caeQueue"));
        if (!stopUrl.isEmpty()) {
          mark("核对队列地址与服务健康状态，切换目标后清除旧检查结果");
          check(queues->findText("Cloud-Test") == -1 &&
                    queues->findData(stopUrl) > 0 && queues->findData(lims) > 0,
                "local queues");
          select("caeQueue", queues->findData(stopUrl));
          button("queueCheck");
          until([&] { return get("queueCheck")->isEnabled(); },
                "check timeout");
          auto health = qobject_cast<QLabel *>(get("queueStatus"));
          check(health->text().contains("在线"),
                "test service " + health->text());
          select("caeQueue", queues->findData(lims));
          check(health->text().isEmpty(), "stale health");
          button("queueCheck");
          until([&] { return get("queueCheck")->isEnabled(); }, "check C06");
          check(health->text().contains("在线") &&
                    health->toolTip().contains("hc_moose-opt"),
                "solver roster");
          qInfo() << "R24 PASS endpoints" << health->text();
          wait(850);
          mark("向 C06 上传作业快照，取得编号后断开监控");
        }
        if (queues->findData(lims) > 0)
          select("caeQueue", queues->findData(lims));
        else
          input("caeServer", lims);
        button("caeOK");
        auto b = qobject_cast<QPushButton *>(get("caeSubmit"));
        check(b->isEnabled(), "queue readiness");
        b->click();
        until(
            [&] {
              return !params("Jobs")["job_id"].toString().isEmpty() ||
                     params("Jobs")["status"] == "Failed";
            },
            "queue id");
        auto job = params("Jobs")["job_id"].toString();
        check(!job.isEmpty(), "remote submit " + message());
        qInfo() << "R13 remote id" << job << "queue"
                << params("Jobs")["queue_name"];
        until([&] { return get("caeDetach")->isEnabled(); }, "detach enabled");
        button("caeDetach");
        check(params("Jobs")["status"] == "Disconnected",
              "disconnected " + message());
        int count = child_count("Jobs");
        wait(950);
        mark("按原编号重新连接，下载场与历史结果，核对未重复提交");
        button("caeRetry");
        until(
            [&] {
              return QStringList{"Disconnected", "Failed", "Completed"}
                  .contains(params("Jobs")["status"].toString());
            },
            "remote recovery");
        check(params("Jobs")["job_id"] == job && child_count("Jobs") == count,
              "id and history");
        checkResult();
        wait(1200);
        if (!stopUrl.isEmpty()) {
          check(params("Jobs")["queue_name"] == "C06" &&
                    qobject_cast<QLabel *>(get("jobEndpoint"))
                        ->text()
                        .contains(lims),
                "queue source");
          auto csv = params("Jobs")["csv"].toString();
          mark("切到同一 LIMS 的隔离测试入口，另建作业并核对目标");
          button("caeBack");
          button("caeNew");
          input("caeName", "CancelTrial");
          button("caeContinue");
          select("caeTarget", 1);
          auto queue = qobject_cast<QComboBox *>(get("caeQueue"));
          select("caeQueue", queue->findData(stopUrl));
          button("caeOK");
          button("caeSubmit");
          until([&] { return get("caeKill")->isEnabled(); }, "cancel enable");
          int cancelRow = child_count("Jobs") - 1;
          check(find_root_item("Jobs")->child(cancelRow)->text(0) ==
                    "CancelTrial",
                "cancellation target");
          auto trial = params("Jobs", cancelRow);
          check(trial["queue_name"] == "Cancel-Test" &&
                    trial["server"] == stopUrl &&
                    !trial["job_id"].toString().isEmpty() &&
                    trial["job_id"] != job,
                "cancel id");
          mark("确认终止独立作业，等待服务器终态，保留第一份结果");
          QTimer::singleShot(recording ? 410 : 65, this, [] {
            if (auto dialog = qobject_cast<QMessageBox *>(
                    QApplication::activeModalWidget()))
              dialog->button(QMessageBox::Yes)->click();
          });
          button("caeKill");
          until(
              [&] {
                return QStringList{"Terminated", "Failed", "Completed",
                                   "Disconnected"}
                    .contains(params("Jobs", cancelRow)["status"].toString());
              },
              "termination");
          check(params("Jobs", cancelRow)["status"] == "Terminated" &&
                    !get("caeResults")->isEnabled() &&
                    params("Jobs")["job_id"] == job &&
                    QFileInfo(csv).size() > 0,
                "isolated cancellation " + message());
          qInfo() << "R24 PASS cancelled" << trial["job_id"] << "preserved"
                  << job;
          wait(1000);
        }
      }
      button("caeBack");
      button("caeClose");
      check(save_project(project_path_), "save scheduled job");
    }
    mark("启用本机桥接，独立 stdio 进程复核工具、模型、版本与只读权限");
    QString reason;
    check(!action_mcp_bridge_->isChecked() && start_mcp_bridge(0, &reason),
          "bridge " + reason);
    auto guard = qScopeGuard([&] { stop_mcp_bridge(); });
    button("caeExchange");
    checkBridge();
    button("caeClose");
    if (scenario == 12) {
      mark("独立 HTTP MCP 进程，令牌拒绝与握手、工具及工程身份");
      auto token = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
      auto port = mcp_bridge_port();
      QProcess client;
      auto env = QProcessEnvironment::systemEnvironment();
      auto bridgeToken = QUuid::createUuid().toString(QUuid::WithoutBraces);
      auto restoreToken = qScopeGuard([&] {
        mcp_bridge_->set_auth_token(
            qEnvironmentVariable("GMP_MCP_BRIDGE_TOKEN"));
      });
      mcp_bridge_->set_auth_token(QUuid::createUuid().toString());
      env.insert("GMP_MCP_BRIDGE_TOKEN", bridgeToken);
      env.insert("GMP_MCP_TOKEN", QString::fromLatin1(token));
      client.setProcessEnvironment(env);
      auto exe = QCoreApplication::applicationDirPath() + "/gmp_mcp";
#ifdef Q_OS_WIN
      exe += ".exe";
#endif
      client.start(exe, {"--http", "127.0.0.1:0", "--gui-bridge",
                         QString("http://127.0.0.1:%1").arg(port)});
      auto halt = qScopeGuard([&] {
        client.kill();
        client.waitForFinished(3000);
      });
      check(client.waitForStarted(4000), "HTTP server");
      QByteArray stderrData;
      until(
          [&] {
            stderrData += client.readAllStandardError();
            return stderrData.contains("/mcp");
          },
          "MCP endpoint");
      auto match = QRegularExpression("127[.]0[.]0[.]1:([0-9]+)/mcp")
                       .match(QString::fromUtf8(stderrData));
      check(match.hasMatch(), "url");
      QNetworkAccessManager network;
      network.setProxy(QNetworkProxy::NoProxy);
      int sequence = 0;
      auto rpc = [&](QString method, QJsonObject args,
                     bool authenticated = true) {
        QNetworkRequest request(
            QUrl("http://127.0.0.1:" + match.captured(1) + "/mcp"));
        request.setHeader(QNetworkRequest::ContentTypeHeader,
                          "application/json");
        request.setTransferTimeout(12000);
        if (authenticated)
          request.setRawHeader("Authorization", "Bearer " + token);
        auto r =
            network.post(request, QJsonDocument(QJsonObject{{"jsonrpc", "2.0"},
                                                            {"id", ++sequence},
                                                            {"method", method},
                                                            {"params", args}})
                                      .toJson(QJsonDocument::Compact));
        until([&] { return r->isFinished(); }, "HTTP " + method);
        int status =
            r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        auto reply = QJsonDocument::fromJson(r->readAll()).object();
        check(authenticated ? status == 200 && reply["id"] == sequence
                            : status == 401,
              "MCP HTTP " + QString::number(status));
        r->deleteLater();
        return reply["result"].toObject();
      };
      rpc("tools/list", {}, false);
      check(rpc("initialize",
                {{"protocolVersion", "2025-03-26"},
                 {"capabilities", QJsonObject{}},
                 {"clientInfo", QJsonObject{{"name", "gmp-tour"},
                                            {"version", "1"}}}})["capabilities"]
                .toObject()
                .contains("tools"),
            "http init");
      auto tools = rpc("tools/list", {})["tools"].toArray();
      check(tools.size() >= 6, "tools");
      auto call = [&](QString method, QJsonObject args) {
        auto res = rpc("tools/call", {{"name", method}, {"arguments", args}});
        auto content = res["content"].toArray();
        check(!content.empty(), "tool response");
        return QJsonDocument::fromJson(
                   content.first().toObject()["text"].toString().toUtf8())
            .object();
      };
      check(!call("cae_session_get", {})["ok"].toBool(), "bridge auth");
      mcp_bridge_->set_auth_token(bridgeToken);
      auto state = call("cae_session_get", {});
      auto original = call("cae_model_read", scope());
      check(original["objects"] ==
                    native_model_rpc("cae_model_read", scope())["objects"] &&
                state["session_id"] == scope()["session_id"],
            "http read");
      qInfo() << "R13 HTTP PASS 401 bridge_token initialize tools"
              << tools.size() << "identity";
      statusBar()->showMessage(
          QString("MCP HTTP · 已核对 %1 个工具、会话、对象及桥接令牌")
              .arg(tools.size()));
      wait(825);
      mark("HTTP 客户端写入预检、幂等与旧版本拒绝，删除测试材料并撤权");
      auto request = scope();
      request["request_id"] = "r13-http";
      request["expected_revision"] = state["model_revision"];
      request["operations"] = QJsonArray{QJsonObject{
          {"op", "create"},
          {"name", "HttpSteel"},
          {"kind", "Materials"},
          {"alias", "test"},
          {"set", QJsonObject{{"type", "ComputeIsotropicElasticityTensor"},
                              {"youngs_modulus", "70000000000"},
                              {"poissons_ratio", "0.25"}}}}};
      auto apply = [&] { return call("cae_model_apply", request); };
      check(apply()["code"] == "READ_ONLY", "http read-only");
      check(call("cae_model_read",
                 {{"session_id", "expired"},
                  {"project_uuid", state["project_uuid"]}})["code"] ==
                "SESSION_MISMATCH",
            "http session");
      allow_model_writes_->trigger();
      request["dry_run"] = true;
      auto ordered = request["operations"].toArray();
      ordered.append(
          QJsonObject{{"op", "update"},
                      {"target_alias", "test"},
                      {"set", QJsonObject{{"youngs_modulus", "82000000000"}}}});
      request["operations"] = ordered;
      request["request_id"] = "http-dry";
      auto dry = apply();
      check(dry["ok"].toBool() && child_count("Materials") == 3 &&
                params("Materials", 2)["poissons_ratio"].toDouble() == .29,
            "http dry " + dry["code"].toString());
      request["dry_run"] = false;
      request["request_id"] = "http-write";
      auto written = apply();
      wait(730);
      check(written["ok"].toBool() && apply()["replayed"].toBool() &&
                child_count("Materials") == 4,
            "http replay");
      check(params("Materials", 3)["youngs_modulus"].toDouble() == 8.2e10,
            "HTTP alias patch");
      qInfo("R24 PASS HTTP target_alias create update");
      request["request_id"] = "http-stale";
      check(apply()["code"] == "REVISION_CONFLICT", "http stale");
      request["request_id"] = "http-delete";
      request["expected_revision"] = written["model_revision"];
      request["operations"] = QJsonArray{
          QJsonObject{{"op", "delete"},
                      {"object_id", written["aliases"].toObject()["test"]}}};
      check(apply()["ok"].toBool(), "http delete");
      allow_model_writes_->setChecked(false);
      check(apply()["code"] == "READ_ONLY", "http revoke");
      auto expected = original["objects"].toArray();
      expectInputInvalidation(expected, written);
      check(call("cae_model_read", scope())["objects"].toArray() == expected,
            "http restore");
      qInfo("E07B HTTP PASS invalidated Input Cases only");
      qInfo("R13 HTTP PASS read_only dry_run create replay stale_revision "
            "delete revoke reread");
      mark("关闭桥接拒绝访问，同端口重连并复核会话");
      stop_mcp_bridge();
      check(call("cae_session_get", {})["code"] == "GUI_REQUIRED",
            "bridge closed");
      check(start_mcp_bridge(port, &reason) &&
                call("cae_session_get", {})["session_id"] ==
                    state["session_id"],
            "bridge restart");
      qInfo("R13 HTTP PASS bridge stop reconnect");
      statusBar()->showMessage("MCP HTTP 自测通过 · 权限已恢复只读");
      wait(1100);
    }

    qInfo("cae_ui_r13_%s PASS", qPrintable(stage));
    return;
  }
  if (scenario >= 10 && scenario != 43 && scenario != 97 && scenario != 104 &&
      scenario != 105 && scenario != 106 && scenario != 107 && !mixed &&
      scenario != 108 && scenario != 109) {
    auto message = [&] {
      return qobject_cast<QLabel *>(get("caeMessage"))->text();
    };
    auto count = [&](const char *key = "visibleCount") {
      return get("caeMessage")->property(key).toInt();
    };
    if (scenario == 10) {
      mark("逐模块切换，检查旧工作窗和菜单入口");
      for (int tab : {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 9}) {
        module_tabs_->setCurrentIndex(tab);
        wait(240);
        for (auto dock :
             {module_work_window_, mesh_work_window_, job_work_window_,
              results_work_window_, visualization_work_window_})
          check(!dock || (!dock->isVisible() &&
                          !dock->toggleViewAction()->isVisible()),
                "legacy dock " + QString::number(tab) +
                    (dock ? dock->objectName() : ""));
      }
      viewer_->set_mesh_file(mesh);
      auto revision = model_session_.revision();
      project_path_ = dir + "/R14.gmp.yaml";
      // Compare two opened projects so portable paths are resolved on both
      // sides.
      check(save_project(project_path_) && load_project(project_path_),
            "baseline project");
      module(9);
      revision = model_session_.revision();
      auto bar = findChild<QWidget *>("moduleBar");
      for (auto text :
           bar->findChildren<QLabel *>(QString(), Qt::FindDirectChildrenOnly))
        if (text->isVisible() && text != context_project_label_)
          check(
              !text->geometry().intersects(context_project_label_->geometry()),
              "overlapping context " + text->text());
      mark("操作前用独立 MCP 客户端只读核对模型和引用");
      auto before =
          native_model_rpc("cae_model_read", scope())["objects"].toArray();
      check(!before.empty(), "empty object snapshot");
      {
        QString error;
        check(!action_mcp_bridge_->isChecked() && start_mcp_bridge(0, &error),
              "MCP " + error);
        auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
        button("caeExchange");
        checkBridge();
        button("caeClose");
      }
      mark("网格显示组，按单元和节点选择，移除、添加和透明度");
      button("caeDisplayGroups");
      auto layer = [&](QString name) {
        auto box = qobject_cast<QComboBox *>(get("displayType"));
        check(box->findText(name) >= 0, "layer " + name);
        select("displayType", box->findText(name));
        check(count() > 0, "empty " + name);
      };
      auto pickRow = [&](int i) {
        auto l = qobject_cast<QListView *>(get("displayItems"));
        click(l->viewport(), l->visualRect(l->model()->index(i, 0)).center());
        check(count("selectedCount") == 1, "list pick");
      };
      layer("单元");
      pickRow(0);
      auto total = count();
      button("groupRemove");
      check(count() == total - 1, "remove");
      pickRow(0);
      button("groupAdd");
      check(count() == total, "add");
      qobject_cast<QSlider *>(get("groupOpacity"))->setValue(38);
      wait();
      layer("节点");
      pickRow(1);
      mark("按 F1 直达显示组指导，返回当前操作");
      QKeyEvent f1(QEvent::KeyPress, Qt::Key_F1, Qt::NoModifier);
      help_work_window_->move(mapToGlobal(QPoint(145, 95)));
      QApplication::sendEvent(get("displayType"), &f1);
      wait(1800);
      check(help_work_window_->isVisible() && help_browser_ &&
                (help_browser_->source().fragment() == "s10" ||
                 help_browser_->objectName() == "helpGuide") &&
                help_browser_->toPlainText().contains("显示组与分层选择"),
            "guide");
      help_work_window_->hide();
      wait();
      check(count("selectedCount") == 1, "selection after help");
      mark("切换部件、体、点、边和面，核对拓扑数量");
      auto source = qobject_cast<QComboBox *>(get("groupSource"));
      check(source->count() == 2, "source count");
      source->setCurrentIndex(1);
      emit source->activated(1);
      wait();
      for (auto name : QStringList{"部件", "体", "点", "边", "面"}) {
        layer(name);
        check(count() == (name == "点"   ? 8
                          : name == "边" ? 12
                          : name == "面" ? 6
                                         : 1),
              "box " + name + " " + message());
      }
      mark("视口悬停预选，Shift 加选，Ctrl 减选，中键完成");
      auto view = viewer_->vtk_widget_;
      viewer_->orbit_camera(-24, 18, 1.05);
      wait();
      auto mouse = [&](QPoint pt, Qt::KeyboardModifiers mods,
                       Qt::MouseButton key) {
        auto global = view->mapToGlobal(pt);
        pointer = mapFromGlobal(global);
        for (auto type : {QEvent::MouseMove, QEvent::MouseButtonPress,
                          QEvent::MouseButtonRelease}) {
          QMouseEvent event(
              type, pt, global, type == QEvent::MouseMove ? Qt::NoButton : key,
              type == QEvent::MouseButtonPress ? key : Qt::NoButton, mods);
          QApplication::sendEvent(view, &event);
          if (key == Qt::NoButton)
            break;
        }
      };
      QList<QPoint> points;
      QSet<QString> seen;
      for (int y = 2; y < 9 && points.size() < 2; ++y)
        for (int x = 3; x < 9 && points.size() < 2; ++x) {
          QPoint pt(view->width() * x / 10, view->height() * y / 10);
          mouse(pt, Qt::NoModifier, Qt::NoButton);
          auto tag = message().section("已选", 0, 0);
          if (tag.startsWith("预选 面") && !seen.contains(tag)) {
            seen.insert(tag);
            points << pt;
          }
        }
      check(points.size() == 2, "hover " + message());
      wait();
      mouse(points[0], Qt::NoModifier, Qt::LeftButton);
      wait();
      mouse(points[1], Qt::ShiftModifier, Qt::LeftButton);
      wait();
      check(count("selectedCount") == 2, "shift " + message());
      mouse(points[0], Qt::ControlModifier, Qt::LeftButton);
      wait();
      mouse(points[0], Qt::NoModifier, Qt::MiddleButton);
      wait();
      check(count("selectedCount") == 1 &&
                qobject_cast<QListView *>(get("displayItems"))
                        ->selectionModel()
                        ->selectedRows()
                        .size() == 1,
            "ctrl");
      mark("隔离面，撤销、重做、恢复全部并退出");
      button("groupReplace");
      check(count() == 1, "isolate");
      button("groupUndo");
      check(count() == 6, "undo");
      button("groupRedo");
      check(count() == 1, "redo");
      auto saveGroup = [&](QString name) {
        auto combo = qobject_cast<QComboBox *>(get("displayGroupName"));
        combo->setEditText(name);
        wait();
        button("groupSaveAs");
        check(combo->findText(name) >= 0, "save " + name);
      };
      mark("命名单面显示组，切换到边再应用，关闭后保留隔离");
      saveGroup("Face-A");
      button("groupSaveAs");
      check(message().contains("已存在"), "overwrote named set");
      layer("边");
      check(count() == 12, "edge filter");
      layer("面");
      check(count() == 1, "lost masks");
      layer("边");
      button("groupApply");
      check(count() == 1 &&
                qobject_cast<QComboBox *>(get("displayType"))->currentText() ==
                    "面",
            "apply saved layer");
      button("caeClose");
      auto menu = findChild<QAction *>("actionCreateDisplayGroup");
      check(menu && menu->isEnabled(), "display group menu");
      menu->trigger();
      wait();
      check(count() == 1, "dismiss lost display");
      button("groupAll");
      check(count() == 6, "all");
      button("caeClose");
      mark("装配三个实例，隔离两个，移除一个并恢复");
      module(5);
      button("caeDisplayGroups");
      auto list = qobject_cast<QListWidget *>(get("instanceItems"));
      auto actors = [&] {
        return viewer_->property("assemblyActorCount").toInt();
      };
      check(list->count() == 3 && actors() == 3, "instances");
      mark("预选实例，Shift 追加、Ctrl 减选，F1 返回后中键完成");
      points.clear();
      seen.clear();
      auto dialog = list->window();
      for (int y : {5, 4, 6, 3, 7, 2, 8})
        for (int x = 2; x < 19 && points.size() < 2; ++x) {
          QPoint pt(view->width() * x / 20, view->height() * y / 10);
          mouse(pt, Qt::NoModifier, Qt::NoButton);
          auto tag = dialog->property("preselected").toString();
          if (!tag.isEmpty() && !seen.contains(tag)) {
            points << pt;
            seen << tag;
          }
        }
      check(points.size() == 2, "assembly hover");
      wait();
      mouse(points.first(), Qt::NoModifier, Qt::LeftButton);
      wait();
      mouse(points.last(), Qt::ShiftModifier, Qt::LeftButton);
      wait();
      check(list->selectedItems().size() == 2, "append instances");
      mouse(points.first(), Qt::ControlModifier, Qt::LeftButton);
      wait();
      QApplication::sendEvent(list, &f1);
      wait(1100);
      check(help_work_window_->isVisible() &&
                help_browser_->toPlainText().contains("显示组与分层选择"),
            "instance guide");
      help_work_window_->hide();
      mouse(points.last(), Qt::NoModifier, Qt::MiddleButton);
      wait();
      check(list->selectedItems().size() == 1, "middle or help lost selection");
      mark("沿轴向查看重叠实例，上下切换候选，中键确认");
      auto scenes = viewer_->render_window_->GetRenderers();
      scenes->InitTraversal();
      vtkRenderer *assembly = nullptr;
      while (auto next = scenes->GetNextItem())
        if (next != viewer_->renderer_ && next->GetDraw() &&
            next->GetLayer() == 0)
          assembly = next;
      check(assembly, "missing assembly scene");
      auto camera = assembly->GetActiveCamera();
      vtkNew<vtkCamera> saved;
      saved->DeepCopy(camera);
      camera->SetPosition(200, 5, 5);
      camera->SetFocalPoint(44, 5, 5);
      camera->SetViewUp(0, 0, 1);
      camera->SetParallelScale(12);
      assembly->ResetCameraClippingRange();
      viewer_->render_window_->Render();
      wait();
      auto center = view->rect().center();
      mouse(center, Qt::NoModifier, Qt::LeftButton);
      wait();
      auto front = dialog->property("preselected").toString();
      check(
          qobject_cast<QLabel *>(get("assemblyHint"))->text().contains("1 / 3"),
          "three candidates");
      button("candidateNext");
      auto next = dialog->property("preselected").toString();
      check(!next.isEmpty() && next != front, "candidate unchanged");
      button("candidatePrevious");
      check(dialog->property("preselected").toString() == front,
            "candidate back");
      button("candidateNext");
      mouse(center, Qt::NoModifier, Qt::MiddleButton);
      wait();
      check(list->selectedItems().size() == 1 &&
                list->selectedItems().first()->data(Qt::UserRole).toString() ==
                    next,
            "wrong candidate");
      camera->DeepCopy(saved);
      viewer_->render_window_->Render();
      mark("从右向左框选三个实例，Esc 取消选择，列表隔离两个");
      for (auto t : {QEvent::MouseButtonPress, QEvent::MouseMove,
                     QEvent::MouseButtonRelease}) {
        auto p = t == QEvent::MouseButtonPress
                     ? view->rect().bottomRight() - QPoint(3, 3)
                     : QPoint(3, 3);
        pointer = mapFromGlobal(view->mapToGlobal(p));
        QMouseEvent e(t, p, view->mapToGlobal(p),
                      t == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                      t == QEvent::MouseButtonRelease ? Qt::NoButton
                                                      : Qt::LeftButton,
                      Qt::NoModifier);
        QApplication::sendEvent(view, &e);
        wait(420);
      }
      check(list->selectedItems().size() == 3, "assembly box");
      QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
      QApplication::sendEvent(view, &escape);
      wait();
      check(list->isVisible() && list->selectedItems().empty(),
            "escape selection");
      click(list->viewport(), list->visualItemRect(list->item(0)).center());
      list->item(1)->setSelected(true);
      wait();
      button("instanceReplace");
      check(actors() == 2, "instance replace");
      saveGroup("Block-Pair");
      mark("移除、撤销、重做，再恢复全部，核对实例数量");
      click(list->viewport(), list->visualItemRect(list->item(0)).center());
      button("instanceRemove");
      check(actors() == 1, "instance remove");
      button("instanceUndo");
      check(actors() == 2, "instance undo");
      button("instanceRedo");
      check(actors() == 1, "instance redo");
      button("instanceAll");
      check(actors() == 3, "instance all");
      button("groupApply");
      button("instanceDisplayClose");
      check(actors() == 2, "dismiss reset instance visibility");
      check(model_session_.revision() == revision &&
                native_model_rpc("cae_model_read", scope())["objects"]
                        .toArray() == before,
            "display changed model");
      mark("保存重开，应用实例组，确认显示两个且模型保留三个");
      // Saving regenerates the Input Cases timestamp and input digest. Compare
      // the entire RPC payload before save, then again from save through
      // reopen.
      check(save_project(project_path_), "display save");
      const auto savedObjects =
          native_model_rpc("cae_model_read", scope())["objects"].toArray();
      check(savedObjects.size() == before.size(), "object count changed");
      for (int i = 0; i < before.size(); ++i) {
        auto object = before[i].toObject();
        auto savedObject = savedObjects[i].toObject();
        if (object["kind"] == "Input Cases") {
          auto fields = object["params"].toObject();
          for (auto key : {"generated_at", "input_sha256"})
            fields.insert(key, savedObject["params"].toObject().value(key));
          object.insert("params", fields);
        }
        check(object == savedObject, "save changed object or reference");
      }
      check(load_project(project_path_), "display reload");
      module(5);
      button("caeDisplayGroups");
      button("groupApply");
      check(actors() == 2 && find_root_item("Assembly")->childCount() == 3,
            "lost saved instances");
      button("instanceAll");
      button("instanceDisplayClose");
      mark("重开单面显示组，删除名称，核对当前可见面不变");
      module(1);
      button("caeDisplayGroups");
      button("groupApply");
      check(count() == 1, "lost named face");
      button("groupDelete");
      check(count() == 1 &&
                qobject_cast<QComboBox *>(get("displayGroupName"))->count() ==
                    0,
            "deleting group modified view");
      button("groupAll");
      button("caeClose");
      mark("切换空白模型检查隔离，回原模型恢复显示组");
      auto original = active_model_name_;
      button("caeModels");
      button("createModel");
      input("modelName", "Draft");
      button("caeOK");
      check(active_model_name_ == "Draft" && display_groups_.isEmpty(),
            "model leak");
      button("caeClose");
      cae_switch_model_(original);
      module(5);
      button("caeDisplayGroups");
      button("groupApply");
      check(actors() == 2, "model lost groups");
      button("instanceAll");
      button("instanceDisplayClose");
      module(9);
      check(!viewer_->findChild<QWidget *>("viewerArrays"), "old UI");
      auto after = native_model_rpc("cae_model_read", scope())["objects"].toArray();
      check(after == savedObjects, "object references changed after reopen");
      qInfo() << "R14 readback PASS objects" << after.size() << "revision" << revision;
    } else {
      auto part = dir + "/Array.brep", field = dir + "/Height.e";
      {
        BRep_Builder builder;
        TopoDS_Compound shape;
        builder.MakeCompound(shape);
        for (int y = 0; y < 32; ++y)
          for (int x = 0; x < 32; ++x)
            builder.Add(
                shape,
                BRepPrimAPI_MakeBox(gp_Pnt(x, y, 0), .88, .88, .8).Shape());
        check(BRepTools::Write(shape, QFile::encodeName(part).constData()),
              "array BREP");
        vtkNew<vtkUnstructuredGrid> grid;
        vtkNew<vtkPoints> xyz;
        vtkNew<vtkDoubleArray> height;
        height->SetName("height");
        constexpr int width = 101, plane = width * width;
        for (int z = 0; z <= 8; z++)
          for (int y = 0; y < width; y++)
            for (int x = 0; x < width; x++) {
              auto i = xyz->InsertNextPoint(.32 * x, .32 * y, .1 * z);
              height->InsertNextValue(.1 * z);
              if (x && y && z) {
                vtkIdType ids[] = {i - plane - width - 1,
                                   i - plane - width,
                                   i - plane,
                                   i - plane - 1,
                                   i - width - 1,
                                   i - width,
                                   i,
                                   i - 1};
                grid->InsertNextCell(VTK_HEXAHEDRON, 8, ids);
              }
            }
        grid->SetPoints(xyz);
        grid->GetPointData()->AddArray(height);
        vtkNew<vtkExodusIIWriter> writer;
        writer->SetInputData(grid);
        writer->SetFileName(QFile::encodeName(field).constData());
        check(writer->Write() && QFileInfo(field).size() > 1024 * 1024,
              "large field");
      }
      auto measure = [&](QString name, auto work) {
        QElapsedTimer elapsed;
        QTimer heartbeat;
        qint64 last = 0, gap = 0;
        int ticks = 0;
        auto beat = [&] {
          auto now = elapsed.elapsed();
          gap = qMax(gap, now - last);
          last = now;
        };
        connect(&heartbeat, &QTimer::timeout, &heartbeat, [&] {
          beat();
          ++ticks;
        });
        elapsed.start();
        heartbeat.start(16);
        work();
        beat();
        heartbeat.stop();
        qInfo().noquote() << "R12 PERF" << name << last << "ms gap" << gap
                          << "ticks" << ticks;
      };
      auto cancelDuring = [&](QString name, auto work) {
        bool cancelled = false;
        QTimer cancel;
        cancel.setInterval(5);
        QElapsedTimer elapsed;
        elapsed.start();
        connect(&cancel, &QTimer::timeout, &cancel, [&] {
          auto d = QApplication::activeModalWidget();
          if (cancelled || !d || d->objectName() != "caeProgress")
            return;
          auto value = d->findChild<QProgressBar *>()->value();
          if (name == "rebuild" && value < 32)
            return;
          if (name == "BREP" && value < 10 && elapsed.elapsed() < 115)
            return;
          if (name == "open" && elapsed.elapsed() < 155)
            return;
          qInfo() << "R12 cancel" << name << value << elapsed.elapsed();
          cancelled = true;
          d->findChild<QPushButton *>("caeCancelTask")->click();
        });
        cancel.start();
        work();
        cancel.stop();
        check(cancelled, "missed cancel " + name);
      };
      mark("错误 BREP，核对文件、动作、原因和修复提示");
      button("caeExchange");
      select("exchangeKind", 1);
      QFile bad(dir + "/broken.brep");
      check(bad.open(QIODevice::WriteOnly), "broken");
      bad.write("bad geometry");
      bad.close();
      input("exchangePath", bad.fileName());
      button("inspectFile");
      check(message().contains("broken.brep") && message().contains("重试") &&
                get("exchangePath")->isEnabled() &&
                !get("acceptImport")->isEnabled(),
            "diagnostic " + message());
      wait(1100);
      mark("读取 1024 个实体时取消，原工程可继续编辑");
      auto revision = model_session_.revision();
      input("exchangePath", part);
      auto inspect = [&] {
        qobject_cast<QPushButton *>(get("inspectFile"))->click();
        qApp->processEvents();
      };
      cancelDuring("BREP", inspect);
      wait();
      check(message().contains("已取消") && !child_count("Parts") &&
                model_session_.revision() == revision,
            "cancel import " + message());
      mark("重新读取 6144 个面，预览通过后确认导入");
      measure("import", inspect);
      wait(1150);
      check(message().contains("6144"), "array face count " + message());
      button("acceptImport");
      check(child_count("Parts") == 1, "array import");
      select("exchangeKind", 1);
      mark("中断几何显示重建，核对原部件未被替换");
      revision = model_session_.revision();
      cancelDuring("rebuild", [&] { button("exchangeRebuild"); });
      check(message().contains("已取消") &&
                model_session_.revision() == revision,
            "rebuild aborted " + message());
      wait();
      mark("重新生成几何显示，核对 6144 个可选面");
      measure("rebuild", [&] {
        qobject_cast<QPushButton *>(get("groupRebuild"))->click();
      });
      check(count() == 6144 && model_session_.revision() == revision,
            "rebuild " + message());
      wait(1250);
      button("caeClose");
      module(9);
      mark("同一工程保存并重开，核对装配副本与结果引用");
      {
        QSignalBlocker treeGuard(model_tree_), listGuard(results_list_);
        upsert_result_item(field, "");
      }
      auto duplicate = capture_model();
      duplicate.model_name = "Assembly-Array";
      duplicate.workspace_id =
          QUuid::createUuid().toString(QUuid::WithoutBraces);
      auto settings = default_params_for_kind("Assembly");
      settings["part"] = find_root_item("Parts")->child(0)->text(0);
      for (int i = 0; i < 1600; ++i) {
        settings["translate_x"] = (i % 40) * 33;
        settings["translate_y"] = (i / 40) * 33;
        duplicate.model_entries.append({QString("array-%1").arg(i),
                                        {},
                                        QString("Block-%1").arg(i),
                                        "Assembly",
                                        "ready",
                                        settings});
      }
      inactive_models_.insert(duplicate.model_name, duplicate);
      project_path_ = dir + "/R12.gmp.yaml";
      measure("save", [&] { check(save_project(project_path_), "save"); });
      qInfo() << "R12 sizes" << QFileInfo(project_path_).size()
              << QFileInfo(part).size() << QFileInfo(field).size();
      check(QFileInfo(project_path_).size() >= 512 * 1024, "project size");
      set_project_dirty(false);
      wait();
      cancelDuring("open",
                   [&] { check(!load_project(project_path_), "cancel open"); });
      check(child_count("Parts") == 1 && child_count("Results") == 1,
            "cancel state");
      measure("open", [&] { check(load_project(project_path_), "load"); });
      check(child_count("Parts") == 1 && child_count("Results") == 1 &&
                inactive_models_.value("Assembly-Array").model_entries.size() ==
                    duplicate.model_entries.size(),
            "reload");
      wait();
      mark("后台读取 80000 个六面体的 Exodus 场数据");
      auto previous = viewer_->current_file();
      if (previous == field) {
        viewer_->set_mesh_file(mesh);
        previous = viewer_->current_file();
      }
      cancelDuring("field", [&] { viewer_->set_exodus_file(field); });
      check(viewer_->current_file() == previous, "result rollback");
      measure("field", [&] { viewer_->set_exodus_file(field); });
      check(viewer_->current_file() == field && viewer_->reader_ &&
                viewer_->reader_->GetOutput()->GetNumberOfCells() == 80000,
            "field data");
      wait(1550);
    }
    mark("启动独立 MCP 客户端，核对只读工具和工程会话");
    QString reason;
    check(!action_mcp_bridge_->isChecked() && start_mcp_bridge(0, &reason),
          "bridge " + reason);
    auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
    button("caeExchange");
    checkBridge();
    button("caeClose");
    if (scenario == 11)
      testMcpEdits();
    qInfo("cae_ui_r12_%s PASS", qPrintable(stage));
    return;
  }
  if (scenario >= 8 && scenario != 43 && scenario != 109) {
    auto read = [&](QString path) {
      QFile f(path);
      check(f.open(QIODevice::ReadOnly), "read " + path);
      return QString::fromUtf8(f.readAll());
    };
    auto until = [&](auto condition, QString why) {
      QElapsedTimer deadline;
      deadline.start();
      while (!condition() && deadline.elapsed() < 90000)
        wait(120);
      check(condition(), why);
    };
    auto bridge = [&] {
      mark("独立启动 MCP，核对工具、工程会话、作业及模型版本");
      QString reason;
      check(!action_mcp_bridge_->isChecked() && start_mcp_bridge(0, &reason),
            "bridge " + reason);
      auto guard = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      auto readJobs = scope();
      readJobs["kind"] = "Jobs";
      auto jobs =
          native_model_rpc("cae_model_read", readJobs)["objects"].toArray();
      check(!jobs.empty() &&
                jobs.first()
                        .toObject()["params"]
                        .toObject()["job_id"]
                        .toString() == params("Jobs")["job_id"].toString(),
            "MCP job");
      if (scenario == 107)
        check(history::additionalOutputs(
                  jobs.first().toObject()["params"].toObject().toVariantMap())
                      .size() == 3,
              "MCP histories");
      button("caeClose");
    };
    auto relay = qEnvironmentVariable("GMP_R23_RELAY");
    auto confirmAction = [&](QString key) {
      QTimer::singleShot(recording ? 470 : 55, this, [] {
        if (auto b =
                qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
          b->button(QMessageBox::Yes)->click();
      });
      button(key);
    };
    if (scenario == 108 || mixed) {
      const auto solver =
          qEnvironmentVariable(tieSets      ? "GMP_E05_TIE_SETS_SOLVER"
                               : partialTie ? "GMP_E05_PARTIAL_SOLVER"
                               : gapped     ? "GMP_E05_GAP_SOLVER"
                               : tied       ? "GMP_E05_TIE_SOLVER"
                               : mixed      ? "GMP_E05_MIXED_SOLVER"
                                            : "GMP_E05_SOLVER");
      check(QFileInfo(solver).isExecutable(), "missing test solver");
      set_active_app_profile("hc_moose-opt", false);
      const auto project = dir + "/Balance.gmp.yaml";
      auto add = [&](QString kind, QString name, QVariantMap p) {
        check(add_child_item(find_root_item(kind), name, kind, p), name);
      };
      // Reuse HC elasticity and output definitions, with a fully fixed left
      // end.
      for (auto edit : ThermalPrism::recipe()) {
        auto k = edit.kind;
        auto p = edit.params;
        if (k == "Steps") {
          p["type"] = "Transient";
          p["dt"] = "1";
          p["end_time"] = "2";
          p["num_steps"] = "10";
          p["_cae_disabled"] = false;
          if (mixed)
            add(k, "Push", p);
          else
            for (auto name : {"Push", "Tip", "Release"})
              add(k, name, p);
          continue;
        }
        if (k == "Materials") {
          p.remove("region_section");
          p["block"] = mixed ? "Curved Flat" : "concrete";
        } else if (k == "Variables")
          p["initial_condition"] = "293.15";
        else if (k == "Physics") {
          if (mixed)
            p["block"] = "Curved Flat";
          p["save_in_resid"] = true;
        } else if (k == "BC")
          p["boundary"] = mixed ? "Fixed" : "left";
        else if (k == "Outputs") {
          if (mixed && !p.value("output_csv").toBool())
            continue;
          if (p.value("output_csv").toBool()) {
            p["hist_boundary"] = mixed ? "Fixed" : "left";
            p["hist_reaction_force"] = true;
          }
        } else
          continue;
        add(k, edit.name, p);
      }
      add("Functions", "Ramp",
          {{"type", "PiecewiseLinear"},
           {"x", "0 2"},
           {"y", "0 1"},
           {"_cae_time", "step"}});
      push_context_to_moose_panel();
      refresh_module_pages();
      auto choose = [&](QString key, QString name) {
        int i = qobject_cast<QComboBox *>(get(key))->findText(name);
        check(i >= 0, key + " " + name);
        select(key, i);
      };
      module(6);
      if (mixed) {
        if (tied) {
          module(7);
          auto message = [&] {
            return qobject_cast<QLabel *>(get("caeMessage"))->text();
          };
          mark("相互作用模块，新建绑定约束 Bond");
          button("caeConstraints");
          button("caeNew");
          input("caeName", "Bond");
          select("caeKind", 0);
          button("caeContinue");
          mark("先选上部实体的底面作为主面");
          choose("caePrimary", "Upper");
          button("caeContinue");
          mark("再选下部实体的顶面作为从面");
          choose("caeSecondary", "Lower");
          button("caeContinue");
          check(message().contains("交换"), "wrong order " + message());
          wait(1300);
          mark("交换主从面，让较粗的一阶面作主面");
          button("caeSwap");
          check(partialTie ? message().contains("绑定 8，未绑定 5")
                : gapped   ? message().contains("0.141421") &&
                                 message().contains("0.04") &&
                                 message().contains("13 个")
                           : message().contains("重合面已匹配"),
                "match " + message());
          wait(1400);
          mark("节点到面只能保存定义，求解前需改选");
          select("caeTieMethod", 1);
          check(message().contains("仅保存"), "node mapping");
          wait(1300);
          mark(gapped ? "面到面，查看默认位置容差"
                      : "改选面到面，保留默认位置容差");
          select("caeTieMethod", 2);
          if (partialTie) {
            wait(1200);
            mark("容差扩大至边缘外节点，检查提示");
            select("caeToleranceMode", 1);
            input("caeTolerance", "0.25");
            check(message().contains("边缘外"), message());
            wait(1000);
            mark("恢复计算默认值，打开区域检查");
            select("caeToleranceMode", 0);
            auto tab =
                qobject_cast<QTabWidget *>(get("caeContactTabs"))->tabBar();
            click(tab, tab->tabRect(1).center());
            auto report = qobject_cast<QLabel *>(get("caeGap"));
            auto info = [report] { return report->text(); };
            mark("绿色显示八个绑定节点");
            button("caeTiedNodes");
            check(info().contains("1、2、3、4、9、10、12、14"),
                  "bound points " + info());
            wait(1400);
            mark("黄色显示五个未绑定节点");
            button("caeUntiedNodes");
            check(info().contains("21、22、25、26、28"),
                  "free points " + info());
            wait(1450);
            click(tab, tab->tabRect(0).center());
            check(info().isEmpty(), "clear tie group report");
          }
          if (gapped) {
            wait(1200);
            mark("指定容差 0.02，间隙超限");
            select("caeToleranceMode", 1);
            input("caeTolerance", "0.02");
            check(message().contains("超出位置容差"), message());
            wait(1300);
            button("caeOK");
            button("caeClose");
            bool blocked = false;
            for (const auto &issue : collect_workflow_issues()) {
              auto data = issue.toMap();
              blocked |= data["object"] == "Bond" &&
                         data["severity"] == "error" &&
                         data["message"].toString().contains("超出位置容差");
            }
            check(blocked, "workflow gap preflight");
            qInfo("E05U PASS Bond over tolerance blocked by workflow");
            mark("改为 0.04，恰好允许绑定");
            button("caeConstraints");
            button("caeEdit");
            input("caeTolerance", "0.04");
            check(message().contains("调整 13 个"), message());
            wait(1300);
            mark("取消初始调整，保留间隙");
            auto b = get("caeAdjust");
            click(b, {9, b->height() / 2});
            check(message().contains("保留间隙"), message());
          }
          wait(1250);
          button("caeOK");
          button("caeClose");
          check(params("Constraints")["tie_method"] == "surface",
                "tie method saved");
          mark("在二阶实体曲面上创建压力");
        } else
          mark("曲面二阶实体和平面一阶实体共用载荷");
        module(8);
        button("caeLoads");
        button("caeNew");
        input("caeName", "Press");
        select("caeKind", 3);
        button("caeContinue");
        mark(tied ? "选择顶部受压面 Roof" : "选择两个实体的上表面");
        choose("caeRegion", "Roof");
        button("caeContinue");
        mark("总力设为一百牛，按初始面积换算");
        select("caePressureDistribution", 1);
        input("caeValue", "100");
        choose("caeAmplitude", "Ramp");
        wait(1100);
        button("caeOK");
        button("caeClose");
        mark(tied ? "保存重开，检查绑定与载荷"
                  : "保存重开，核对分区位移和支座反力");
        check(save_project(project) && load_project(project), "reload");
        wait(800);
        viewer_->set_mesh_file(mesh_snapshot_.mesh_path);
        viewer_->apply_stage_view(4);
        if (tied) {
          module(7);
          button("caeConstraints");
          button("caeEdit");
          mark("复查主面与从面，取消临时交换");
          auto selected = [&](QString key) {
            return qobject_cast<QComboBox *>(get(key))->currentText();
          };
          check(selected("caePrimary") == "Lower" &&
                    selected("caeSecondary") == "Upper" &&
                    selected("caeTieMethod") == "面到面",
                "reloaded tie");
          button("caeSwap");
          button("caeCancel");
          button("caeClose");
          if (gapped) {
            check(!params("Constraints")["adjust"].toBool() &&
                      params("Constraints")["tolerance"].toDouble() == .04,
                  "keep after cancel");
            auto other = generator_input();
            other.mesh_path = "bar.msh";
            const auto kept = InputWorkflow::preview(other, {}, {});
            QFile output(dir + "/keep.i");
            const auto payload = kept.text.toUtf8();
            check(kept.errors.isEmpty() && !payload.contains("gmp_adjust") &&
                      payload.count("type = EqualValueConstraint") == 3 &&
                      output.open(QIODevice::WriteOnly) &&
                      output.write(payload) == payload.size(),
                  "keep input " + kept.errors.join(","));
            output.close();
            mark("重启初始调整，移动十三个从面节点");
            button("caeConstraints");
            button("caeEdit");
            auto b = get("caeAdjust");
            click(b, {9, b->height() / 2});
            wait(1300);
            button("caeOK");
            button("caeClose");
            check(save_project(project) && load_project(project),
                  "adjust reopen");
            viewer_->set_mesh_file(mesh_snapshot_.mesh_path);
            viewer_->apply_stage_view(4);
          }
        }
        auto deck = preview_input();
        if (partialTie)
          check(deck.text.count("secondary_boundary = gmp_covered") == 3 &&
                    deck.text.contains("sidesets = gmp_covered") &&
                    deck.text.contains("included_boundaries = Upper") &&
                    !deck.text.contains("gmp_adjust"),
                "partial deck " + deck.errors.join(","));
        if (gapped)
          check(deck.text.count("type = ParsedNodeTransformGenerator") == 1 &&
                    deck.text.contains("input = gmp_adjust"),
                "adjust input " + deck.errors.join(","));
        if (tied)
          check(deck.text.count("type = EqualValueConstraint") == 3 &&
                    deck.text.count("type = LowerDBlockFromSidesetGenerator") ==
                        2 &&
                    deck.text.contains("lu mumps"),
                "tie deck " + deck.errors.join(",") + deck.text);
        check(deck.errors.empty() &&
                  deck.text.contains("SECOND_ORDER_NONFULL") &&
                  deck.text.contains("disp_z_f") &&
                  deck.text.count("type = SumPostprocessor") == 3,
              "deck " + deck.errors.join(",") + deck.text);
      } else {
        mark("三步各两秒，开启连续求解和按步切换载荷");
        button("caeSteps");
        for (auto key : {"caeJoin", "caeSwitchSteps"}) {
          auto b = get(key);
          click(b, {9, b->height() / 2});
        }
        button("caeClose");
        module(8);
        auto fresh = [&](QString name, int kind, QString step) {
          button("caeLoads");
          button("caeNew");
          input("caeName", name);
          choose("caeStep", step);
          select("caeKind", kind);
          button("caeContinue");
          choose("caeRegion", kind == 3 ? "right" : "concrete");
          if (kind == 7)
            input("caeFirstNode", "7");
          button("caeContinue");
        };
        mark("在第一步创建全分量压力，选择右端面");
        fresh("Press", 3, "Push");
        mark("总力设为一百牛，选择步时间幅值 Ramp");
        select("caePressureDistribution", 1);
        input("caeValue", "100");
        choose("caeAmplitude", "Ramp");
        button("caeOK");
        mark("从第二步停用压力，核对第三步也已停用");
        cell(0, 4);
        button("caeDisable");
        cell(0, 5);
        // Only the first deactivated cell has a label. Its successors are
        // blank.
        check(text(0, 4) == "已停用" && text(0, 5).isEmpty() &&
                  !get("caeActivate")->isEnabled() &&
                  !get("caeEdit")->isEnabled(),
              "pressure off");
        cell(0, 4);
        check(get("caeActivate")->isEnabled(), "first deactivation");
        mark("恢复传递，检查压力跨三步连续生效");
        button("caeActivate");
        check(text(0, 4) == "已传递" && text(0, 5) == "已传递",
              "pressure resumed");
        wait(900);
        mark("再次停用，保留第一步的端面压力");
        button("caeDisable");
        button("caeClose");
        mark("在第二步选择节点七，创建集中力");
        fresh("Corner", 7, "Tip");
        mark("三个分量为一百二十、负二十和三十牛");
        input("caeC1", "120");
        input("caeC2", "-20");
        input("caeValue", "30");
        choose("caeAmplitude", "Ramp");
        button("caeOK");
        mark("从第三步开始卸去集中力");
        cell(1, 5);
        button("caeDisable");
        button("caeClose");
        mark("回到第二步，创建绕 Z 轴的力矩");
        fresh("Twist", 5, "Tip");
        mark("选节点七和五，施加零点五牛米的变幅力偶");
        input("caeFirstNode", "7");
        input("caeSecondNode", "5");
        input("caeValue", "0.5");
        choose("caeAmplitude", "Ramp");
        button("caeOK");
        mark("第三步卸去力矩，检查三种载荷的状态");
        cell(2, 5);
        button("caeDisable");
        wait(800);
        button("caeClose");
        mark("保存并重开，复查三步载荷和时间窗口");
        check(save_project(project) && load_project(project), "reload");
        wait(780);
        viewer_->set_mesh_file(mesh_snapshot_.mesh_path);
        viewer_->apply_stage_view(4);
        viewer_->orbit_camera(-12, 5, 1.55);
        module(8);
        button("caeLoads");
        check(text(0, 4) == "已停用" && text(1, 5) == "已停用" &&
                  text(2, 5) == "已停用",
              "load states");
        auto deck = preview_input();
        check(deck.errors.empty() &&
                  deck.text.count("type = TimePeriod") == 6 &&
                  deck.text.contains("factor = 40000") &&
                  deck.text.count("type = FunctionDiracSource") == 5,
              "input " + deck.errors.join(",") + deck.text);
        wait(850);
        button("caeClose");
      }
      for (auto issue : collect_workflow_issues())
        check(issue.toMap()["severity"] != "error",
              issue.toMap()["message"].toString());
      module(10);
      mark("创建完整分析作业，指定求解程序");
      button("caeJobs");
      button("caeNew");
      input("caeName", "Balance");
      button("caeContinue");
      if (mixed) {
        mark(tied ? "确认面到面绑定和直接求解设置"
                  : "仅补几何中点，位移仍按原阶次求解");
        check(get("caeMixedOrder")->isVisible(), "mixed order guidance");
        if (partialTie)
          check(qobject_cast<QLabel *>(get("caeMixedOrder"))
                    ->text()
                    .contains("绑定 8，未绑定 5"),
                "job coverage");
        if (gapped)
          check(qobject_cast<QLabel *>(get("caeMixedOrder"))
                    ->text()
                    .contains("调整 13 个"),
                "adjust summary");
        wait(1300);
      }
      input("caeExec", solver);
      button("caeOK");
      mark(mixed ? "提交混阶作业，监控两秒加载过程"
                 : "提交并监控六个增量的求解");
      button("caeSubmit");
      until([&] { return !active_job_item_; }, "analysis");
      auto job = params("Jobs");
      check(job["status"] == "Completed", "solver " + job["status"].toString() +
                                              " " +
                                              read(job["log"].toString()));
      for (auto key : QStringList{"csv", "exodus", "input", "log"}) {
        auto dest = QMap<QString, QString>{{"csv", "history.csv"},
                                           {"exodus", "field.e"},
                                           {"input", "model.i"},
                                           {"log", "solve.log"}}
                        .value(key);
        check(QFile::copy(job[key].toString(), dir + "/" + dest),
              "copy " + key + " " + job[key].toString());
      }
      if (mixed) {
        mark("查看初始帧和两个加载增量");
        button("caeBack");
        button("caeResults");
        wait(950);
        check(qobject_cast<QComboBox *>(get("caeFrame"))->count() == 3,
              "mixed frames");
        if (tied) {
          auto vectors = qobject_cast<QComboBox *>(get("caeVector"));
          check(vectors->currentData() == "disp" &&
                    vectors->findData("gmp_lm_") < 0,
                "mixed displacement vector " + vectors->currentText());
          for (int frame : {0, 1, 2}) {
            select("caeFrame", frame);
            wait(450);
            viewer_->geom_->Update();
            auto pd = viewer_->geom_->GetOutput()->GetPointData();
            auto u = pd->GetArray("disp");
            auto q = pd->GetArray("disp_z");
            auto f = pd->GetArray("disp_z_f");
            check(u && q && f && u->GetNumberOfComponents() == 3,
                  "merged field");
            double peakQ = 0, peakF = 0;
            for (vtkIdType i = 0; i < u->GetNumberOfTuples(); ++i) {
              double a = q->GetTuple1(i), b = f->GetTuple1(i);
              peakQ = std::max(peakQ, std::abs(a));
              peakF = std::max(peakF, std::abs(b));
              check(std::abs(u->GetComponent(i, 2) - a - b) < 1e-15,
                    "mixed Z displacement");
            }
            check(std::abs(peakQ - frame * (partialTie ? 1.48289341523e-8
                                                       : 3.059263e-9)) <
                          1e-14 &&
                      std::abs(peakF - frame * (partialTie ? 5.33561982107e-9
                                                           : 1.2649455e-9)) <
                          1e-14,
                  QString("mixed amplitude %1 %2 %3")
                      .arg(frame)
                      .arg(peakQ)
                      .arg(peakF));
          }
          qInfo("%s PASS displacement from both blocks at all three frames, "
                "multiplier excluded",
                tieSets      ? "E05W"
                : partialTie ? "E05V"
                : gapped     ? "E05U"
                             : "E05T");
        }
        auto plot = [&](QString title, QString name) {
          mark(title);
          choose("caeCurve", name);
          wait(1500);
          check(get("caeHistoryCurve")->property("samples").toInt() == 3,
                "mixed history " + name);
        };
        if (tied) {
          plot("下部支座反力约七十九牛", "Fixed_reaction_z");
          plot("检查横向合力接近零", "Fixed_reaction_x");
          plot("回到竖向反力，核对半载和满载", "Fixed_reaction_z");
        } else {
          plot("二阶曲面竖向反力约四十四牛", "support_z");
          plot("一阶平面竖向反力也约四十四牛", "support_z_f");
          plot("合计约八十八牛，取决于投影面积", "Fixed_reaction_z");
        }
        if (tieSets) {
          auto chooseList = [&](QString id, QString name) {
            auto list = qobject_cast<QListWidget *>(get(id));
            auto values = list->findItems(name, Qt::MatchExactly);
            check(values.size() == 1 && !values.first()->isHidden(),
                  id + " " + name);
            list->scrollToItem(values.first());
            click(list->viewport(),
                  list->visualItemRect(values.first()).center());
          };
          auto kind = [&](QString name) {
            chooseList("resultGroupKind", name);
          };
          auto pick = [&](QString name) {
            chooseList("resultGroupItems", name);
          };
          QFile trace(dir + "/sets.csv");
          check(trace.open(QIODevice::WriteOnly), "trace open");
          QTextStream csv(&trace);
          csv.setRealNumberPrecision(17);
          csv << "selection,frame,x,y,z,ux,uy,uz\n";
          auto sample = [&](QString name, int expected) {
            wait(650);
            viewer_->geom_->Update();
            auto grid = viewer_->geom_->GetOutput();
            auto disp = grid->GetPointData()->GetArray("disp");
            check(grid->GetNumberOfPoints() == expected &&
                      grid->GetNumberOfVerts() == expected &&
                      grid->GetNumberOfCells() == expected && disp &&
                      disp->GetNumberOfComponents() == 3,
                  name + QString(" points %1 verts %2 disp %3")
                             .arg(grid->GetNumberOfPoints())
                             .arg(grid->GetNumberOfVerts())
                             .arg(bool(disp)));
            for (int i = 0; i < expected; ++i) {
              double x[3];
              grid->GetPoint(i, x);
              check(std::abs(x[2]) < 1e-10 &&
                        (expected == 13 || (x[0] > .5) == (expected == 5)),
                    name + " coordinates");
              csv << name << ',' << viewer_->current_time_step_index();
              for (double v : x)
                csv << ',' << v;
              for (int j = 0; j < 3; ++j)
                csv << ',' << disp->GetComponent(i, j);
              csv << '\n';
            }
            csv.flush();
          };
          mark("工具，显示组，创建，选择节点");
          auto create = findChild<QAction *>("actionCreateDisplayGroup");
          check(create && create->isEnabled(), "create display group");
          create->trigger();
          wait();
          kind("节点");
          mark("内部集，打开视口高亮");
          chooseList("resultGroupMethod", "内部集");
          auto highlight = [&](int count) {
            auto actors = viewer_->renderer_->GetActors();
            actors->InitTraversal();
            int found = 0;
            while (auto actor = actors->GetNextActor()) {
              auto color = actor->GetProperty()->GetColor();
              if (std::abs(color[1] - .18) > .001 ||
                  std::abs(color[2] - .55) > .001 || actor->GetPickable())
                continue;
              auto mesh = vtkPolyData::SafeDownCast(
                  actor->GetMapper()->GetInputDataObject(0, 0));
              check(mesh && mesh->GetNumberOfVerts() == count &&
                        mesh->GetNumberOfCells() == count,
                    "internal preview geometry");
              ++found;
            }
            check(found == int(count > 0),
                  "internal preview count " + QString::number(found));
          };
          auto high = get("resultGroupHighlight");
          click(high, {9, high->height() / 2});
          pick("gmp_tied");
          wait(1200);
          highlight(8);
          mark("替换为八个绑定节点");
          button("resultGroupOp0");
          sample("bound", 8);
          mark("高亮外伸端，替换为五个未绑定节点");
          pick("gmp_untied");
          wait(1000);
          highlight(5);
          click(high, {9, high->height() / 2});
          wait(450);
          highlight(0);
          button("resultGroupOp0");
          sample("free", 5);
          mark("另存为显示组 FreeEnd");
          button("resultGroupSave");
          input("resultGroupName", "FreeEnd");
          button("groupNameOK");
          mark("添加绑定组，合并为十三个节点");
          pick("gmp_tied");
          button("resultGroupOp1");
          sample("both", 13);
          mark("切换到半载，重新调用 FreeEnd");
          viewer_->time_slider_->setValue(1);
          wait(800);
          kind("显示组");
          pick("FreeEnd");
          button("resultGroupOp0");
          sample("saved", 5);
          mark("恢复全部，核对完整结果");
          kind("全部");
          button("resultGroupOp0");
          wait(800);
          check(viewer_->geom_->GetOutput()->GetNumberOfPolys() > 0,
                "restore all");
          button("resultGroupDismiss");
          qInfo("E05W PASS highlight 8/5/clear, result node sets 8+5, union, "
                "half load saved set "
                "and restore");
        } else {
          button("caeBack");
          button("caeClose");
        }
        module(10);
        bridge();
        auto request = scope();
        request["kind"] = "Loads";
        auto loads =
            native_model_rpc("cae_model_read", request)["objects"].toArray();
        auto p = loads.first().toObject()["params"].toObject();
        check(loads.size() == 1 && p["boundary"] == "Roof" &&
                  p["function"] == "Ramp" &&
                  p["pressure_total_force"].toVariant().toDouble() == 100,
              "MCP original pressure");
        if (tied) {
          request["kind"] = "Constraints";
          auto objects =
              native_model_rpc("cae_model_read", request)["objects"].toArray();
          check(objects.size() == 1, "MCP constraint count");
          auto bond = objects.first().toObject()["params"].toObject();
          check(bond["primary"] == "Lower" && bond["secondary"] == "Upper" &&
                    bond["tie_method"] == "surface" && bond["adjust"].toBool(),
                "MCP tie data");
          if (partialTie) {
            check(!bond.contains("tolerance"), "MCP default tolerance");
            if (tieSets) {
              qInfo("E05W PASS original MCP faces Upper / Lower and load");
              qInfo("cae_ui_e05_tie_sets PASS");
              return;
            }
            qInfo("E05V PASS matched subset, GUI node lists, reload and MCP "
                  "original boundary");
            qInfo("cae_ui_e05_partial_balance PASS");
            return;
          }
          if (gapped) {
            check(bond["tolerance"].toVariant().toDouble() == .04,
                  "MCP gap tolerance");
            qInfo("E05U PASS explicit tolerance, adjust off/on, reload, "
                  "constraints, loads, job and MCP");
            qInfo("cae_ui_e05_gap_balance PASS");
            return;
          }
          qInfo("E05T PASS nonmatching interface, constraints, loads and job, "
                "MCP");
          qInfo("cae_ui_e05_tied_balance PASS");
          return;
        }
        qInfo("E05S PASS mixed pressure, 3 frames, support components, MCP");
        qInfo("cae_ui_e05_mixed_balance PASS");
        return;
      }
      mark("打开结果，核对初始帧与六个增量");
      button("caeBack");
      button("caeResults");
      wait(950);
      check(qobject_cast<QComboBox *>(get("caeFrame"))->count() == 7, "frames");
      mark("查看支座水平反力，压缩后转为拉伸再卸载");
      choose("caeCurve", "left_reaction_x");
      check(get("caeHistoryCurve")->property("samples").toInt() == 7,
            "support samples");
      wait(1650);
      mark("切换到横向反力，核对第二步幅值变化");
      choose("caeCurve", "left_reaction_y");
      wait(1200);
      check(get("caeHistoryCurve")->property("samples").toInt() == 7,
            "transverse samples");
      button("caeBack");
      button("caeClose");
      module(10);
      bridge();
      auto request = scope();
      request["kind"] = "Steps";
      QMap<QString, QString> ids;
      for (auto entry :
           native_model_rpc("cae_model_read", request)["objects"].toArray()) {
        auto obj = entry.toObject();
        ids.insert(obj["name"].toString(), obj["object_id"].toString());
      }
      check(ids.size() == 3, "MCP steps");
      request["kind"] = "Loads";
      auto loads =
          native_model_rpc("cae_model_read", request)["objects"].toArray();
      check(loads.size() == 3, "MCP load count");
      for (const auto &entry : loads) {
        auto p = entry.toObject()["params"].toObject();
        const bool press = p["type"] == "PressureAction";
        auto updates =
            QJsonDocument::fromJson(p["_cae_updates"].toString().toUtf8())
                .object();
        auto off = updates[ids.value(press ? "Tip" : "Release")].toObject();
        check(p["function"] == "Ramp" && off["_active"] == false &&
                  p["_cae_start"] == ids.value(press ? "Push" : "Tip") &&
                  (!press ||
                   p["pressure_total_force"].toVariant().toDouble() == 100),
              "MCP amplitude and step changes");
      }
      qInfo("E05Q PASS pressure, force and moment, seven frames, MCP step IDs");
      qInfo("cae_ui_e05_load_balance PASS");
      return;
    }
    if (scenario == 8 || scenario == 97 || scenario == 104 || scenario == 105 ||
        scenario == 106 || scenario == 107) {
      auto create = [&](QString name) {
        button("caeJobs");
        button("caeNew");
        input("caeName", name);
        button("caeContinue");
      };
      auto target = [&] {
        select("caeTarget", 1);
        input("caeServer", qEnvironmentVariable("GMP_R11_LIMS"));
        button("caeOK");
      };
      auto complete = [&](double tip) {
        QString last;
        until(
            [&] {
              auto state = params("Jobs")["status"].toString();
              if (state != last) {
                last = state;
                qInfo() << "R11 state" << state
                        << statusBar()->currentMessage();
              }
              return QStringList{"Completed", "Failed", "Disconnected",
                                 "Terminated"}
                  .contains(state);
            },
            "job timeout");
        auto d = params("Jobs");
        qInfo() << "R11" << d["job_id"] << d["status"] << d["reason"]
                << d["solver_id"] << d["input"];
        check(d["status"] == "Completed" && d["solver_id"] == "hc_moose-opt",
              "remote solve");
        for (auto key : {"mesh", "input", "log", "csv", "exodus"})
          check(QFileInfo(d[key].toString()).size() > 0,
                "missing " + QString(key));
        auto rows = read(d["csv"].toString()).trimmed().split('\n');
        auto idx = rows.first().split(',').indexOf("ux_right");
        check(idx > 0 && qAbs(rows.last().split(',').value(idx).toDouble() -
                              tip) < 1e-10,
              "displacement");
        qInfo() << "R11 CSV" << rows.last();
        wait(1000);
        return d;
      };
      if (scenario == 97 || scenario == 104 || scenario == 105 ||
          scenario == 106 || scenario == 107) {
        const bool meshFault = scenario == 107;
        const bool writing = scenario == 106 || meshFault;
        const bool mpi = scenario == 105 || writing;
        const bool native = scenario == 104 || mpi;
        const auto batch = meshFault ? "E06BE"
                           : writing ? "E06BD"
                           : mpi     ? "E06BC"
                                     : "E06BB";
        const auto solver =
            qEnvironmentVariable(meshFault ? "GMP_E06_MESH_SOLVER"
                                 : writing ? "GMP_E06_WRITE_SOLVER"
                                 : mpi     ? "GMP_E06_MPI_SOLVER"
                                 : native  ? "GMP_E06_SOLVER"
                                           : "GMP_R11_SOLVER");
        check(QFileInfo(solver).isExecutable(), "missing test solver");
        mark("创建热膨胀作业，在提交页检查默认作业类型");
        create("Heat-20");
        auto checked = [&](QString key) {
          return qobject_cast<QRadioButton *>(get(key))->isChecked();
        };
        check(checked("caeFullAnalysis") &&
                  !get("caeRecoverAnalysis")->isEnabled(),
              "new job recovery");
        input("caeExec", solver);
        QString args =
            native ? "Executioner/type=Transient Executioner/dt=0.25 "
                     "Executioner/end_time=2 Executioner/num_steps=8 "
                     "Outputs/checkpoint=true AuxKernels/heat/type=FunctionAux "
                     "AuxKernels/heat/variable=T "
                     "AuxKernels/heat/function=293.15+10*t"
                   : "";
        if (mpi)
          args += " Mesh/parallel_type=DISTRIBUTED -pc_factor_mat_solver_type "
                  "mumps";
        if (meshFault)
          args +=
              " Outputs/ux_only/type=CSV Outputs/ux_only/show=ux_right "
              "Outputs/temperature/type=CSV Outputs/temperature/show=T_mean "
              "Outputs/temperature/time_step_interval=2";
        input("caeArgs", args);
        if (mpi) {
          mark("打开并行化，单进程时处理器数量不可编辑");
          auto bar = qobject_cast<QTabWidget *>(get("caeJobTabs"))->tabBar();
          click(bar, bar->tabRect(1).center());
          auto multi = qobject_cast<QCheckBox *>(get("caeMultipleProcessors"));
          auto ranks = qobject_cast<QSpinBox *>(get("caeMpiRanks"));
          check(!multi->isChecked() && !ranks->isEnabled(), "serial default");
          wait(710);
          mark("勾选使用多个处理器，设为两个 MPI 进程");
          click(multi, QPoint(8, multi->height() / 2));
          check(ranks->isEnabled() && ranks->minimum() == 2, "mpi toggle");
          ranks->setValue(2);
          wait(1000);
        }
        mark(native ? "完整分析 · MOOSE 计算八个增量的热膨胀"
                    : "完整分析 · 参考求解器计算温升 20 K 的端部位移");
        button("caeOK");
        button("caeSubmit");
        until([&] { return !active_job_item_; }, "full analysis");
        auto normal = params("Jobs");
        check(normal["status"] == "Completed",
              "reference " + read(normal["log"].toString()));
        wait(550);
        auto distributed = [&](const QVariantMap &job) {
          auto log = read(job["log"].toString());
          check(job["use_mpi"].toBool() && job["mpi_ranks"].toInt() == 2 &&
                    log.contains(
                        QRegularExpression(R"(Num Processors:\s+2\b)")) &&
                    log.contains(
                        QRegularExpression(R"(Parallel Type:\s+distributed)")),
                "distributed MPI run " + log.left(550));
        };
        if (mpi)
          distributed(normal);
        mark(meshFault ? "写第五步压缩网格分片时中断零号进程"
             : writing ? "写入第五步状态头时中断零号进程"
             : mpi     ? "再提交同一作业，第五步开始时中断零号进程"
             : native  ? "编辑作业，调用 MOOSE 半程测试并在第四步停止"
                       : "编辑原作业，让参考程序写出检查点后中断");
        button("caeBack");
        button("caeEdit");
        check(!get("caeRecoverAnalysis")->isEnabled(), "completed recovery");
        input("caeArgs", meshFault ? args + " --gmp-stop-mesh"
                         : writing ? args + " --gmp-stop-writing"
                         : mpi     ? args + " --gmp-stop-step5"
                         : native  ? args + " --gmp-half"
                                   : "--interrupt");
        button("caeOK");
        button("caeSubmit");
        until([&] { return !active_job_item_; }, "interrupt");
        auto before = params("Jobs");
        check(before["status"] == "Failed" && get("caeRecover")->isEnabled(),
              "interrupt " + get("caeRecover")->toolTip() +
                  read(before["log"].toString()).right(280));
        const auto path = before["input"].toString();
        auto folder = QFileInfo(path).absoluteDir();
        QString cp =
            folder.filePath(mpi      ? "model_out_cp/0004-restart-1.rd/data"
                            : native ? "model_out_cp/0004-restart-0.rd/data"
                                     : "model_out_cp/0001.rd");
        if (native) {
          const auto stamp = before["checkpoint_stamp"].toString();
          check(stamp.startsWith("model_out_cp/0004/") &&
                    read(before["log"].toString()).contains("Time Step 4,") &&
                    (read(before["log"].toString()).contains("Time Step 5,") ==
                     mpi) &&
                    (!mpi || (read(before["log"].toString())
                                  .contains(meshFault ? "E06BE SIGKILL"
                                            : writing ? "E06BD SIGKILL"
                                                      : "E06BC SIGKILL") &&
                              !read(before["log"].toString())
                                   .contains("Time Step 6,"))) &&
                    read(normal["input"].toString()) == read(path) &&
                    normal["snapshot_hash"] == before["snapshot_hash"],
                "half transient");
          qInfo().noquote() << batch << "checkpoint" << stamp;
          check(QFile::copy(folder.filePath("model_history_csv.csv"),
                            dir + "/half.csv"),
                "half history");
        }
        if (mpi)
          distributed(before);
        if (writing) {
          mark(meshFault ? "核对第五步网格压缩流截断和第四步恢复提示"
                         : "核对第五步状态头写入中断，只能从第四步恢复");
          const auto head = folder.filePath(
              meshFault ? "model_out_cp/0005-mesh.cpa.gz/2/split-2-0.gz"
                        : "model_out_cp/0005-restart-0.rd/header");
          check(before["incomplete_checkpoint"] == "model_out_cp/0005" &&
                    QFileInfo(head).size() == 4096 &&
                    QFile::copy(head, dir + "/incomplete.header"),
                "write interruption");
          button("caeBack");
          button("caeEdit");
          auto message = qobject_cast<QLabel *>(get("caeMessage"))->text();
          check(checked("caeFullAnalysis") &&
                    message.contains("0005 写入不完整") &&
                    message.contains("0004"),
                message);
          if (meshFault)
            check(message.contains("网格压缩流截断") &&
                      message.contains("split-2-0.gz"),
                  message);
          qInfo().noquote() << batch << "truncated" << message;
          wait(1050);
          button("caeCancel");
        }
        mark("移走检查点并放入空文件，检查恢复选项禁用");
        if (!writing)
          button("caeBack");
        QFile empty(cp);
        check(QFile::rename(cp, folder.filePath("backup")) &&
                  empty.open(QIODevice::WriteOnly),
              "checkpoint fixture");
        empty.close();
        button("caeEdit");
        check(!get("caeRecoverAnalysis")->isEnabled(), "empty checkpoint");
        button("caeCancel");
        check(empty.remove() && QFile::rename(folder.filePath("backup"), cp),
              "restore checkpoint");
        if (mpi) {
          auto stateDir = QFileInfo(cp).absolutePath();
          auto reject = [&](QString reason) {
            button("caeEdit");
            auto msg = qobject_cast<QLabel *>(get("caeMessage"))->text();
            check(!get("caeRecoverAnalysis")->isEnabled() &&
                      msg.contains(reason) && msg.contains("0004-restart-1.rd"),
                  msg);
            qInfo().noquote() << batch << "rejected" << msg;
            wait(900);
            button("caeCancel");
          };
          if (writing) {
            mark("截去第四步数据末字节，拒绝继续向前回退");
            QFile payload(cp);
            check(payload.open(QIODevice::ReadWrite) &&
                      payload.seek(payload.size() - 1),
                  "open data");
            auto tail = payload.read(1);
            check(tail.size() == 1 && payload.resize(payload.size() - 1),
                  "truncate");
            payload.close();
            reject("状态数据截断");
            check(payload.open(QIODevice::Append) && payload.write(tail) == 1,
                  "restore payload");
            payload.close();
          }
          mark("暂移一号进程的状态目录，检查缺失提示");
          auto backup = folder.filePath("held");
          check(QDir().rename(stateDir, backup), "hold rank");
          reject("状态文件缺失");
          check(QDir().rename(backup, stateDir), "restore rank");
          mark("模拟状态头只记录一个进程，禁止错误恢复");
          QFile header(stateDir + "/header");
          auto replace = [&](char from, char to) {
            char old;
            check(header.open(QIODevice::ReadWrite) && header.seek(14) &&
                      header.getChar(&old) && old == from && header.seek(14) &&
                      header.putChar(to) && header.flush(),
                  "rank header");
            header.close();
          };
          replace(2, 1);
          reject("状态头进程数 1 与原提交 2 不符");
          replace(1, 2);
        }
        if (native) {
          const auto split = folder.filePath(
              mpi ? "model_out_cp/0004-mesh.cpa.gz/2/split-2-1.gz"
                  : "model_out_cp/0004-mesh.cpa.gz/1/split-1-0.gz");
          if (meshFault) {
            mark("仅改第四步网格的校验值，拒绝读取损坏分片");
            QFile file(split);
            const auto offset = file.size() - 8;
            auto flip = [&] {
              char b;
              check(file.open(QIODevice::ReadWrite) && file.seek(offset) &&
                        file.getChar(&b) && file.seek(offset) &&
                        file.putChar(b ^ 1) && file.flush(),
                    "flip CRC");
              file.close();
            };
            flip();
            button("caeEdit");
            auto problem = qobject_cast<QLabel *>(get("caeMessage"))->text();
            check(!get("caeRecoverAnalysis")->isEnabled() &&
                      problem.contains("网格压缩流校验失败") &&
                      problem.contains("split-2-1.gz"),
                  problem);
            qInfo().noquote() << batch << "CRC" << problem;
            wait(980);
            button("caeCancel");
            flip();
          }
          mark(writing ? "移走第四步网格分片，禁止恢复"
                       : "移走最新网格分片，不能静默退回第三步");
          check(QFile::rename(split, folder.filePath("backup")),
                "hold mesh split");
          button("caeEdit");
          auto message = qobject_cast<QLabel *>(get("caeMessage"))->text();
          check(!get("caeRecoverAnalysis")->isEnabled() &&
                    message.contains("网格分片") && message.contains("0004"),
                "split " + message);
          qInfo().noquote() << batch << "missing" << message;
          wait(900);
          button("caeCancel");
          check(QFile::rename(folder.filePath("backup"), split),
                "restore split");
        }
        mark("选恢复分析，核对原程序与检查点，取消后保持完整分析");
        button("caeEdit");
        button("caeRecoverAnalysis");
        check(
            checked("caeRecoverAnalysis") &&
                !qobject_cast<QTabWidget *>(get("caeJobTabs"))->isTabEnabled(1),
            "recover mode");
        if (native) {
          auto details =
              qobject_cast<QLabel *>(get("caeRecoveryDetails"))->text();
          check((!writing || details.contains("0005 写入不完整")) &&
                    details.contains("model_out_cp/0004") &&
                    details.contains(mpi ? "9 个文件" : "6 个文件") &&
                    details.contains(mpi ? "网格分片 2" : "网格分片 1"),
                "details " + details);
          wait(1170);
        }
        wait(620);
        button("caeCancel");
        check(params("Jobs") == before, "cancel recovery");
        mark("再次选恢复并确定，管理器禁止覆盖原输入");
        button("caeEdit");
        button("caeRecoverAnalysis");
        button("caeFullAnalysis");
        check(get("caeExec")->isEnabled(), "restore controls");
        button("caeRecoverAnalysis");
        button("caeOK");
        auto pending = params("Jobs");
        check(pending["recover_pending"].toBool() &&
                  !get("caeWrite")->isEnabled() && text(0, 1) == "恢复分析",
              "armed");
        if (native) {
          mark("等长改写状态数据，验证检查点摘要拦截");
          QFile data(cp);
          check(data.open(QIODevice::ReadWrite), "checkpoint open");
          auto byte = data.read(1);
          check(byte.size() == 1 && data.seek(0) && data.putChar(byte[0] ^ 1) &&
                    data.flush(),
                "mutate");
          button("caeSubmit");
          auto message = qobject_cast<QLabel *>(get("caeMessage"))->text();
          check(!active_job_item_ && params("Jobs") == pending &&
                    message.contains("检查点内容已变化"),
                "drift " + message);
          qInfo().noquote() << batch << "digest" << message;
          check(data.seek(0) && data.write(byte) == 1, "restore data");
          data.close();
          wait(1020);
        }
        mark("更改快照输入，提交应拒绝续算且保留原作业");
        QFile changed(path);
        auto size = changed.size();
        check(changed.open(QIODevice::Append) && changed.write("# drift") == 7,
              "drift");
        changed.close();
        button("caeSubmit");
        check(!active_job_item_ && params("Jobs") == pending &&
                  qobject_cast<QLabel *>(get("caeMessage"))
                      ->text()
                      .contains("无法续算"),
              "input drift");
        check(changed.resize(size), "restore input");
        wait(750);
        mark("还原输入，取消确认，检查仍可再次提交");
        bool warningShown = false;
        QTimer::singleShot(recording ? 1350 : 55, this, [&warningShown] {
          if (auto b = qobject_cast<QMessageBox *>(
                  QApplication::activeModalWidget())) {
            warningShown = b->text().contains("0005 写入不完整") &&
                           b->text().contains("0004");
            b->button(QMessageBox::No)->click();
          }
        });
        button("caeSubmit");
        check((!writing || warningShown) && !active_job_item_ &&
                  params("Jobs") == pending,
              "cancel confirmation");
        mark("确认从原目录续算，核对独立日志与位移");
        confirmAction("caeSubmit");
        until([&] { return !active_job_item_; }, "resume");
        auto after = params("Jobs");
        check(after["status"] == "Completed" &&
                  !after["recover_pending"].toBool() &&
                  after["input"] == path && after["recoveries"].toInt() == 1 &&
                  after["log"] != before["log"] &&
                  (native || (read(after["log"].toString())
                                  .contains("Recovered displacement") &&
                              read(normal["csv"].toString()) ==
                                  read(after["csv"].toString()))),
              "resume results " + read(after["log"].toString()).right(360));
        if (native) {
          if (mpi)
            distributed(after);
          if (writing) {
            mark("保留原始时程，核对重算时刻仅在结果中显示一次");
            const auto raw = folder.filePath("model_history_csv.csv");
            const auto lines = read(raw).trimmed().split('\n');
            check(lines.size() == 11 && lines[6] == lines[7] &&
                      lines[6].startsWith("1.25,") && after["csv"] != raw &&
                      read(normal["csv"].toString()) ==
                          read(after["csv"].toString()) &&
                      QFile::copy(raw, dir + "/raw.csv"),
                  "CSV replay boundary");
            qInfo().noquote() << batch << "replay" << lines[6];
            if (meshFault) {
              for (const auto &tag : QStringList{"ux_only", "temperature"}) {
                const auto file = "model_" + tag + ".csv";
                const auto path = folder.filePath(file);
                const auto recovered = after["history_path_" + file].toString();
                const auto full = normal["history_path_" + file].toString();
                check(!recovered.isEmpty() &&
                          (recovered == path) == (tag == "temperature") &&
                          read(recovered) == read(full) &&
                          QFile::copy(path, dir + "/raw-" + tag + ".csv") &&
                          QFile::copy(full, dir + "/normal-" + tag + ".csv") &&
                          QFile::copy(recovered,
                                      dir + "/resumed-" + tag + ".csv"),
                      tag);
              }
            }
            wait(800);
          }
          mark("核对从第五步继续到第八步，一共九帧");
          const auto log = read(after["log"].toString());
          check(log.contains("Time Step 5,") && log.contains("Time Step 8,") &&
                    !log.contains("Time Step 1,") &&
                    log.contains("model_out_cp/0004"),
                "step range " + log.left(450));
          for (auto result : {normal, after}) {
            auto lines = read(result["csv"].toString()).trimmed().split('\n');
            const auto ux = lines.first().split(',').indexOf("ux_right");
            check(lines.size() == 10 && ux > 0, "missing frames");
            for (int i = 0; i <= 8; ++i) {
              auto fields = lines[i + 1].split(',');
              check(fields.size() == 4 && fields[0].toDouble() == i * .25 &&
                        std::abs(fields[ux].toDouble() - i * 2.5e-5) < 1e-11,
                    "bad time or displacement");
            }
            qInfo().noquote() << batch << "final" << lines.last();
          }
          wait(1000);
        }
        for (auto key : {"exodus", "csv"}) {
          QString ext = QString(key) == "csv" ? ".csv" : ".e";
          check(QFile::copy(normal[key].toString(), dir + "/normal" + ext) &&
                    QFile::copy(after[key].toString(), dir + "/resumed" + ext),
                "evidence");
        }
        if (meshFault)
          qInfo("E06BE PASS interrupted gzip, bad CRC, previous step, three "
                "histories");
        else if (writing)
          qInfo("E06BD PASS interrupted header, payload, prior step "
                "confirmation, output replay");
        else if (mpi)
          qInfo(
              "E06BC PASS MPI fault, rank, header, split, recovery, steps 5-8");
        else if (native)
          qInfo("E06BB PASS MOOSE full, half, missing split, corrupt state, "
                "drift, confirmation, steps 5-8, displacement");
        else
          qInfo("E06BA PASS full analysis, empty checkpoint, cancel, input "
                "drift, confirmation, recovery, identical CSV");
        wait(1050);
        button("caeBack");
        check(get("caeWrite")->isEnabled(), "consumed");
        if (meshFault) {
          mark("打开恢复结果，切换位移和隔步温度请求");
          button("caeResults");
          check(viewer_->current_file() == after["exodus"].toString(),
                "active result");
          auto request = qobject_cast<QComboBox *>(get("caeHistoryRequest"));
          check(request->count() == 3 &&
                    request->currentText() == "model_history_csv.csv",
                "default output");
          for (const auto &tag : QStringList{"ux_only", "temperature"}) {
            int idx = request->findText("model_" + tag + ".csv");
            check(idx >= 0, "history output request");
            select("caeHistoryRequest", idx);
            check(get("caeHistoryCurve")->property("samples").toInt() ==
                      (tag == "temperature" ? 5 : 9),
                  "independent history samples");
            wait(700);
          }
          mark("结果菜单打开历史输出，核对五个变量条目");
          auto action = findChild<QAction *>("resultHistoryAction");
          check(action && action->isEnabled(), "history command");
          action->trigger();
          wait(810);
          auto list = qobject_cast<QListWidget *>(get("historyVariables"));
          check(list->count() == 5, "five variables from three requests");
          mark("按来源选取两条同名位移和一条隔步温度");
          QStringList labels{"ux_right · model_history_csv.csv",
                             "ux_right · model_ux_only.csv",
                             "T_mean · model_temperature.csv"};
          for (const auto &label : labels) {
            const auto found = list->findItems(label, Qt::MatchExactly);
            check(found.size() == 1, label);
            list->scrollToItem(found.first());
            if (label == labels.first())
              click(list->viewport(),
                    list->visualItemRect(found.first()).center());
            else
              found.first()->setSelected(true);
            wait(560);
          }
          mark("绘制三条曲线，分别核对九点、九点和五点");
          button("historyPlot");
          const auto plots = cae_xy_->plotted();
          check(plots.size() == 3 && get("xyChart")->isVisible(),
                "three curves");
          for (int i = 0; i < 3; ++i) {
            const auto curve = cae_xy_->data().value(plots[i]);
            check(curve.yLabel.startsWith(labels[i]) &&
                      curve.points.size() == (i == 2 ? 5 : 9),
                  curve.yLabel);
            for (int j = 0; j < curve.points.size(); ++j) {
              const double t = j * (i == 2 ? .5 : .25);
              const double y = i == 2 ? (j ? 293.15 + 10 * t : 0) : t * 1.e-4;
              check(curve.points[j].x() == t &&
                        std::abs(curve.points[j].y() - y) < 1.e-10,
                    "samples");
            }
            qInfo().noquote()
                << "E06BE curve" << curve.yLabel << curve.points.size();
          }
          wait(1550);
          button("historyClose");
          module(10);
        } else
          button("caeClose");
        bridge();
        if (meshFault)
          qInfo("cae_ui_e06_mesh_checkpoint PASS");
        else if (writing)
          qInfo("cae_ui_e06_torn_checkpoint PASS");
        else if (mpi)
          qInfo("cae_ui_e06_mpi_checkpoint PASS");
        else if (native)
          qInfo("cae_ui_e06_checkpoint PASS");
        else
          qInfo("cae_ui_e06_recovery PASS");
        return;
      }
      mark("创建 Heat-20，继续进入作业编辑器，检查本地启动失败");
      create("Heat-20");
      input("caeDescription", "自由热膨胀 · 20 K");
      input("caeExec", dir + "/missing-solver");
      button("caeOK");
      check(text(0, 2) == "Created" && !job_work_window_->isVisible(),
            "job create");
      button("caeSubmit");
      until([&] { return params("Jobs")["status"] == "Failed"; },
            "local failure");
      check(!get("caeResults")->isEnabled(), "failed results");
      wait(810);
      button("caeBack");
      auto solver = qEnvironmentVariable("GMP_R11_SOLVER");
      if (!solver.isEmpty()) {
        mark("编辑运行程序，监控本地进程，确认终止并保留日志");
        button("caeEdit");
        input("caeExec", solver);
        input("caeArgs", "");
        button("caeOK");
        button("caeSubmit");
        check(active_job_item_ && get("caeKill")->isEnabled(), "job running");
        QTimer::singleShot(recording ? 620 : 55, this, [] {
          if (auto b = qobject_cast<QMessageBox *>(
                  QApplication::activeModalWidget()))
            b->button(QMessageBox::Yes)->click();
        });
        button("caeKill");
        until([&] { return !active_job_item_; }, "stop");
        check(params("Jobs")["status"] == "Terminated", "terminate");
        wait(690);
        mark("重新提交本地参考算例，检查四面体解与端部解析位移");
        button("caeRetry");
        until([&] { return !active_job_item_; }, "local retry");
        auto local = params("Jobs");
        check(local["status"] == "Completed" &&
                  QFileInfo(local["exodus"].toString()).size() > 0,
              "local solve " + read(local["log"].toString()));
        auto tip = read(local["csv"].toString())
                       .trimmed()
                       .split('\n')
                       .last()
                       .split(',')
                       .value(1)
                       .toDouble();
        check(std::abs(tip - .0002) < 1.e-10, "reference tip");
        qInfo() << "R11 local tip" << tip;
        if (!relay.isEmpty()) {
          mark("本地算例写出位移检查点后中断，核实失败状态与恢复入口");
          button("caeBack");
          button("caeEdit");
          input("caeArgs", "--interrupt");
          button("caeOK");
          button("caeSubmit");
          until([&] { return !active_job_item_; }, "checkpoint");
          auto before = params("Jobs");
          check(before["status"] == "Failed" && get("caeRecover")->isEnabled(),
                "checkpoint missing");
          auto path = before["input"].toString();
          QFile changed(path);
          check(changed.open(QIODevice::Append), "test snapshot");
          auto size = changed.size();
          changed.write("# drift");
          changed.close();
          button("caeRecover");
          check(!active_job_item_ && params("Jobs")["status"] == "Failed",
                "changed input accepted");
          check(changed.resize(size), "restore snapshot");
          mark("恢复分析沿用原目录与检查点，核对位移和独立恢复日志");
          confirmAction("caeRecover");
          until([&] { return !active_job_item_; }, "recover timeout");
          auto after = params("Jobs");
          check(after["status"] == "Completed" && after["input"] == path &&
                    after["recoveries"].toInt() == 1 &&
                    read(after["log"].toString())
                        .contains("Recovered displacement") &&
                    after["log"] != before["log"] &&
                    read(after["csv"].toString()) ==
                        read(local["csv"].toString()),
                "recover results");
          qInfo("R23 PASS snapshot drift rejected, checkpoint resumed, "
                "identical CSV");
        }
        wait(900);
        button("caeBack");
      }
      mark("改用 LIMS 队列，重新提交 20 K 作业，关闭并重开监控");
      button("caeEdit");
      target();
      button("caeMonitorJob");
      button("caeRetry");
      button("caeBack");
      button("caeMonitorJob");
      auto first = complete(.0002);
      check(table()->rowCount() >= 2, "missing residuals");
      check(params("Jobs", 1)["status"] == "Failed" &&
                QFileInfo(params("Jobs", 1)["log"].toString()).isFile(),
            "failed archive");
      mark("核对求解日志、输入文件和独立网格、场与历史输出");
      auto tabs = qobject_cast<QTabWidget *>(get("caeMonitor"));
      for (int i : {3, 4})
        click(tabs->tabBar(), tabs->tabBar()->tabRect(i).center());
      button("caeBack");
      button("caeClose");
      check(save_project(project_path_), "save A");
      mark("复制模型，隔离原作业，将第二模型的温升改为 40 K");
      button("caeModels");
      button("copyModel");
      input("modelName", "Model-B");
      button("caeOK");
      button("caeClose");
      check(active_model_name_ == "Model-B" && !child_count("Jobs"),
            "copy jobs");
      auto t = find_root_item("Variables");
      check(t && t->childCount() > 0, "T");
      auto temp = t->child(0);
      for (int j = 0; j < t->childCount(); j++)
        if (t->child(j)->text(0) == "T")
          temp = t->child(j);
      auto request = scope();
      request["expected_revision"] = model_session_.revision();
      request["request_id"] = "r11-load";
      request["operations"] = QJsonArray{
          QJsonObject{{"op", "update"},
                      {"object_id",
                       temp->data(0, PropertyEditor::kObjectIdRole).toString()},
                      {"set", QJsonObject{{"initial_condition", "333.15"}}}}};
      auto apply = [&](auto req) {
        return native_model_rpc("cae_model_apply", req);
      };
      check(apply(request)["code"] == "READ_ONLY", "permission");
      allow_model_writes_->setChecked(true);
      auto revoke =
          qScopeGuard([&] { allow_model_writes_->setChecked(false); });
      auto dry = request;
      dry["dry_run"] = true;
      dry["request_id"] = "dry";
      check(apply(dry)["ok"].toBool() &&
                model_session_.revision() ==
                    request["expected_revision"].toInteger(),
            "dry run");
      auto response = apply(request);
      check(response["ok"].toBool() && apply(request)["replayed"].toBool(),
            "apply " + QString::fromUtf8(QJsonDocument(response).toJson()));
      request["request_id"] = "stale";
      check(apply(request)["code"] == "REVISION_CONFLICT", "conflict");
      allow_model_writes_->setChecked(false);
      qInfo(
          "R11 MCP PASS read_only dry_run apply replay stale_revision revoke");
      model_tree_->setCurrentItem(temp);
      model_tree_->itemDoubleClicked(temp, 0);
      wait();
      check(floating_property_form_, "temperature");
      floating_property_form_->findChild<QTabWidget *>("propertyEditorTabs")
          ->setCurrentIndex(1);
      wait(1200);
      check(qobject_cast<QLineEdit *>(get("temperatureRiseK"))
                    ->text()
                    .toDouble() == 40,
            "rise");
      floating_property_form_->reject();
      module(10);
      mark("写入 Heat-40 输入，提交第二次远端分析，核对位移加倍");
      create("Heat-40");
      target();
      button("caeWrite");
      wait(900);
      button("caeBack");
      button("caeSubmit");
      auto second = complete(.0004);
      for (auto key : {"mesh", "input", "log", "csv", "exodus", "job_id"})
        check(first[key] != second[key], "collision " + QString(key));
      check(read(first["input"].toString()).contains("313.15") &&
                read(second["input"].toString()).contains("333.15"),
            "input collision");
      button("caeBack");
      button("caeClose");
      if (!relay.isEmpty()) {
        mark("提交独立作业 Stop，按编号确认终止，等待服务端回执");
        module(10);
        create("Stop");
        select("caeTarget", 1);
        input("caeServer", relay);
        button("caeOK");
        button("caeSubmit");
        until([&] { return get("caeKill")->isEnabled(); }, "cancel enable");
        auto id = params("Jobs", 1)["job_id"].toString();
        check(!id.isEmpty() && id != second["job_id"], "stop id");
        confirmAction("caeKill");
        mark("中断测试作业的查询连接，三次失败后保存原编号并退出");
        until([&] { return params("Jobs", 1)["status"] == "Disconnected"; },
              "disconnect");
        check(!get("caeKill")->isEnabled() && params("Jobs", 1)["job_id"] == id,
              "stop offline");
        qInfo() << "R23 disconnected" << id;
        button("caeBack");
        button("caeClose");
      }
      check(save_project(project_path_), "save B");
      bridge();
    } else {
      if (!relay.isEmpty()) {
        mark("新进程重开工程，禁止重复提交，按原编号重新连接");
        auto stop = params("Jobs", 1);
        check(stop["status"] == "Disconnected", "lost offline state");
        module(10);
        button("caeJobs");
        cell(1, 0);
        check(!get("caeSubmit")->isEnabled(), "resubmit allowed");
        button("caeMonitorJob");
        button("caeRetry");
        until(
            [&] {
              return QStringList{"Terminated", "Failed", "Completed",
                                 "Disconnected"}
                  .contains(params("Jobs", 1)["status"].toString());
            },
            "termination timeout");
        check(params("Jobs", 1)["status"] == "Terminated",
              "server did not confirm termination");
        check(params("Jobs", 1)["job_id"] == stop["job_id"] &&
                  !get("caeResults")->isEnabled(),
              "wrong termination");
        qInfo() << "R23 PASS confirmed termination" << stop["job_id"];
        auto readJobs = scope();
        readJobs["kind"] = "Jobs";
        auto jobs =
            native_model_rpc("cae_model_read", readJobs)["objects"].toArray();
        bool confirmed = false;
        for (auto obj : jobs) {
          auto p = obj.toObject()["params"].toObject();
          if (p["job_id"].toString() == stop["job_id"].toString() &&
              p["status"] == "Terminated")
            confirmed = true;
        }
        check(confirmed, "MCP termination");
        qInfo("R23 PASS MCP read terminal state by job id");
        wait(900);
        button("caeBack");
        button("caeClose");
      }
      mark("重开工程，从作业管理器打开 Heat-40，核对场结果来源");
      auto d = params("Jobs");
      check(active_model_name_ == "Model-B" && d["status"] == "Completed",
            "B reopen");
      if (!relay.isEmpty()) {
        for (int k : {1, 2}) {
          QString name = QString("Fixture-%1").arg(k),
                  path = dir + "/" + name + ".csv";
          QFile file(path);
          check(file.open(QIODevice::WriteOnly), "fixture open");
          QTextStream out(&file);
          out << "time,CPRESS,ALLSE\n";
          auto units =
              QJsonDocument::fromJson(params("Jobs")["units"].toByteArray())
                  .object();
          if (k == 2)
            units["pressure"] = "kPa";
          out.setRealNumberPrecision(12);
          for (int i = 0; i <= 100000; ++i)
            out << i << "," << k * 10. * i / (k == 2 ? 1000. : 1.) << ","
                << k * i << "\n";
          out.flush();
          file.close();
          check(add_child_item(
                    find_root_item("Jobs"), name, "Jobs",
                    {{"archived", true},
                     {"status", "Completed"},
                     {"units", QString::fromUtf8(QJsonDocument(units).toJson(
                                   QJsonDocument::Compact))},
                     {"csv", path}}),
                "fixture job");
        }
      }
      if (!relay.isEmpty()) {
        // Actual E05B and E05C solver histories. Express B's timestamps in
        // milliseconds to exercise mixed time bases without resubmitting.
        for (int k : {0, 1}) {
          QString folder = k ? "p0-e05c" : "p0-e05b";
          QString path = QFileInfo(__FILE__).absolutePath() + "/../docs/" +
                         folder + "/history.csv";
          auto units =
              QJsonDocument::fromJson(d["units"].toByteArray()).object();
          if (k) {
            units["time"] = "ms";
            QFile file(path);
            check(file.open(QIODevice::ReadOnly), "E05C csv");
            path = dir + "/Point-ms.csv";
            QFile converted(path);
            check(converted.open(QIODevice::WriteOnly), "ms output");
            converted.write(file.readLine());
            while (!file.atEnd()) {
              auto row = file.readLine();
              int comma = row.indexOf(',');
              check(comma > 0, "history row");
              converted.write(
                  QByteArray::number(row.left(comma).toInt() * 1000) +
                  row.mid(comma));
            }
          }
          QList<QPair<QString, QVariantMap>> steps;
          for (auto name : QStringList{"Load", "Hold", "Release"})
            steps.append({name,
                          {{"_cae_disabled", false},
                           {"_cae_join", true},
                           {"type", "Transient"},
                           {"end_time", k ? 2000 : 2}}});
          check(add_child_item(
                    find_root_item("Jobs"), k ? "Point-ms" : "Beam-s", "Jobs",
                    {{"archived", true},
                     {"status", "Completed"},
                     {"units", QString::fromUtf8(QJsonDocument(units).toJson(
                                   QJsonDocument::Compact))},
                     {"step_times", history::stepTimes(steps)},
                     {"csv", path}}),
                "step history");
        }
      }
      module(10);
      for (auto key : {"log", "input", "exodus", "mesh", "csv"})
        check(QFileInfo(d[key].toString()).isFile(), "reopen " + QString(key));
      button("caeJobs");
      cell(0, 0);
      button("caeResults");
      check(viewer_->current_file() == d["exodus"].toString() &&
                !results_work_window_->isVisible() &&
                !visualization_work_window_->isVisible() &&
                !viewer_->findChild<QWidget *>("viewerArrays"),
            "result UI");
      auto large = qEnvironmentVariable("GMP_E06_FIELD");
      if (!large.isEmpty()) {
        mark("取消读取大场文件，原场结果的文件、帧和变量保持不变");
        auto before = viewer_->current_file();
        auto index = viewer_->current_time_step_index();
        auto variable = viewer_->array_combo_->currentData();
        bool hit = false;
        QTimer cancel;
        connect(&cancel, &QTimer::timeout, &cancel, [&]() {
          auto dialog = QApplication::activeModalWidget();
          if (!hit && dialog && dialog->objectName() == "caeProgress") {
            hit = true;
            dialog->findChild<QPushButton *>("caeCancelTask")->click();
          }
        });
        cancel.start(5);
        viewer_->set_exodus_file(large);
        cancel.stop();
        check(hit && before == viewer_->current_file() &&
                  index == viewer_->current_time_step_index() &&
                  variable == viewer_->array_combo_->currentData(),
              "cancel large field");
        qInfo() << "E06 PASS large field cancel" << QFileInfo(large).size();
      }
      auto combo = [&](QString key) {
        return qobject_cast<QComboBox *>(get(key));
      };
      auto series = [&](double expected) {
        int idx = combo("caeCurve")->findText("ux_right");
        check(idx >= 0, "ux_right");
        select("caeCurve", idx);
        auto value = qobject_cast<QLabel *>(get("caeCurveValue"))->text();
        check(value.contains(QString::number(expected) + " m"),
              "history " + value);
        qInfo() << "R11 curve" << value;
        wait(840);
      };
      mark("切换初始帧、末帧和位移等值线，查看末帧变形及右端位移时程");
      auto fields = combo("caePrimaryField");
      int idx = -1;
      for (int i = 0; i < fields->count(); ++i) {
        qInfo() << "R11 field" << fields->itemText(i);
        if (fields->itemText(i).contains("disp", Qt::CaseInsensitive))
          idx = i;
      }
      check(idx >= 0 && combo("caeFrame")->count() == 2, "frames");
      fields->setCurrentIndex(idx);
      fields->activated(idx);
      select("caeFrame", 0);
      check(viewer_->current_time_step_index() == 0, "first");
      select("caeFrame", 1);
      check(viewer_->current_time_step_index() == 1 &&
                viewer_->current_scalar_array().contains("disp",
                                                         Qt::CaseInsensitive),
            "last");
      auto scale = qobject_cast<QDoubleSpinBox *>(get("caeScale"));
      scale->setValue(150);
      button("caeDeform");
      check(viewer_->deform_enable_->isChecked() &&
                viewer_->deform_scale_->value() == 150,
            "deformation");
      series(.0004);
      mark("叠加位移矢量箭头，关闭后恢复未变形轮廓");
      button("caeArrows");
      check(qobject_cast<QCheckBox *>(get("caeArrows"))->isChecked(),
            "vectors");
      wait(870);
      button("caeArrows");
      button("caeDeform");
      if (!relay.isEmpty()) {
        mark("在 Heat-40 场上叠加低质量单元，调节缩放雅可比阈值");
        auto limit = qobject_cast<QDoubleSpinBox *>(get("caeQualityLimit"));
        limit->setValue(.7);
        button("caeResultQuality");
        auto count = get("caeQualityCount");
        int n = count->property("count").toInt();
        check(n > 0, "quality missing");
        wait(850);
        limit->setValue(-1);
        check(count->property("count").toInt() == 0, "quality threshold");
        qInfo() << "R23 PASS quality" << n;
        button("caeResultQuality");
      }
      mark("在视口拾取节点、选取路径两点并绘制沿程 XY 曲线");
      auto tabs = qobject_cast<QTabWidget *>(get("caeXY"));
      click(tabs->tabBar(), tabs->tabBar()->tabRect(1).center());
      auto pick = [&](double x) {
        auto r = viewer_->renderer_;
        r->SetWorldPoint(x, 0.025, 0.025, 1);
        r->WorldToDisplay();
        auto pt = r->GetDisplayPoint();
        auto widget = viewer_->vtk_widget_;
        double scale = widget->devicePixelRatioF();
        click(widget, QPoint(qRound(pt[0] / scale),
                             widget->height() - 1 - qRound(pt[1] / scale)));
      };
      pick(.48);
      check(viewer_->result_probe_id_ >= 0, "point probe");
      select("caeProbeMode", 2);
      pick(.45);
      pick(.70);
      button("caePlot");
      check(get("caePathPlot")->property("samples").toInt() == 2, "path");
      wait(980);
      button("caeProbeClear");
      check(viewer_->result_path_point_ids_.empty(), "clear");
      mark("切换至 Model-A 的 Heat-20，检查数据库、场文件和时程同步");
      auto db = combo("caeDatabase");
      int a = db->findText("Model-A / Heat-20");
      check(a >= 0, "A index");
      select("caeDatabase", a);
      check(active_model_name_ == "Model-A" &&
                viewer_->current_file() ==
                    params("Jobs")["exodus"].toString() &&
                viewer_->current_file() != d["exodus"].toString(),
            "A file");
      series(.0002);
      if (!relay.isEmpty()) {
        mark("同模型平铺远端与本地结果，追溯两份输入并核对末帧");
        auto peer = combo("caePeerResult");
        check(peer->count() >= 2, "same model sources");
        select("caePeerResult", 1);
        auto title = get("caePeerTitle");
        check(title->property("model") == "Model-A" &&
                  title->property("frame").toInt() == 8 &&
                  title->property("source") == params("Jobs", 3)["exodus"] &&
                  title->toolTip().contains(
                      params("Jobs", 3)["input"].toString()) &&
                  get("caeViewportTitle")
                      ->toolTip()
                      .contains(params("Jobs")["input"].toString()),
              "same model provenance");
        qInfo() << "R23 PASS same-model" << title->property("job")
                << title->property("field") << title->property("unit");
        wait(1150);
        button("viewportTile");
        mark("切到本地参考解，检查应变能历史与焦耳单位");
        auto db = combo("caeDatabase");
        int local = db->findText("Model-A / " +
                                 find_root_item("Jobs")->child(3)->text(0));
        check(local >= 0, "local DB");
        select("caeDatabase", local);
        int energy = combo("caeCurve")->findText("strain_energy");
        check(energy >= 0, "energy field");
        select("caeCurve", energy);
        check(
            qobject_cast<QLabel *>(get("caeCurveValue"))->text().contains(" J"),
            "energy unit");
        wait(860);
        select("caeDatabase",
               combo("caeDatabase")->findText("Model-A / Heat-20"));
      }
      mark("跨模型比较，拒绝错误单位，再以米核对共同时间点与差值");
      button("caeCompare");
      int field = combo("caseField")->findText("ux_right");
      check(field >= 0, "comparison field");
      select("caseField", field);
      input("caseUnit", "mm");
      button("compareNow");
      check(!table()->rowCount(), "incorrect units");
      input("caseUnit", "m");
      button("compareNow");
      check(table()->rowCount() == 2 &&
                std::abs(text(1, 3).toDouble() - .0002) < 1e-10,
            "delta");
      wait(1350);
      if (!relay.isEmpty()) {
        auto choose = [&](QString key, QString text) {
          auto idx = combo(key)->findText(text, Qt::MatchStartsWith);
          check(idx >= 0, "choice " + key + " " + text);
          select(key, idx);
        };
        mark("米换算到毫米，比较两次实算位移 0.200 与 0.400 mm");
        choose("caseOutput", "mm");
        button("compareNow");
        check(text(1, 1).toDouble() == .2 && text(1, 2).toDouble() == .4 &&
                  text(1, 3).toDouble() == .2,
              "mm");
        wait(650);
        mark("温度从 K 转为摄氏度，检查温差仍为 20 度");
        choose("caseField", "T_mean");
        choose("caseOutput", "°C");
        button("compareNow");
        check(text(1, 1).toDouble() == 40 && text(1, 2).toDouble() == 60 &&
                  text(1, 3).toDouble() == 20,
              "temperature");
        auto msg = [&] {
          return qobject_cast<QLabel *>(get("caeMessage"))->text();
        };
        mark("打开 138 杆件与集中力时程，B 的毫秒换算为秒，核对七个共同时间点");
        choose("caseA", "Model-B / Beam-s");
        choose("caseB", "Model-B / Point-ms");
        choose("caseField", "ux_right");
        choose("caseOutput", "mm");
        button("compareNow");
        check(table()->rowCount() == 7 && text(2, 1).toDouble() == .4 &&
                  text(6, 0) == "6",
              "E06B total " + msg());
        wait(900);
        mark("选择分析步时间，未选步骤先拒绝，再将 A 的保持段与 B "
             "的加载段按步起点对齐");
        choose("caseClock", "分析步时间");
        for (auto key : {"caseStepA", "caseStepB", "compareNow", "caeClose"}) {
          auto control = get(key);
          check(control->isVisible() &&
                    rect().contains(mapFromGlobal(
                        control->mapToGlobal(control->rect().bottomRight()))) &&
                    rect().contains(mapFromGlobal(
                        control->mapToGlobal(control->rect().topLeft()))),
                QString("clipped comparison control ") + key);
        }
        qInfo() << "E06B PASS visible controls" << size();
        button("compareNow");
        check(!table()->rowCount() && msg().contains("分别选择"),
              "missing steps");
        choose("caseStepA", "Hold");
        choose("caseStepB", "Load");
        button("compareNow");
        check(table()->rowCount() == 3 && text(0, 0) == "0" &&
                  text(0, 1).toDouble() == .4 && text(2, 1).toDouble() == .1 &&
                  std::abs(text(2, 2).toDouble() - .00159777920546) < 1e-10,
              "step comparison " + msg());
        wait(960);
        mark("切回总时间，只保留两个区间重合的端点 2 s，再单独检查卸载段");
        choose("caseClock", "总时间");
        check(!table()->rowCount(), "stale rows");
        button("compareNow");
        check(table()->rowCount() == 1 && text(0, 0) == "2", "intersection");
        wait(750);
        choose("caseStepA", "Release");
        choose("caseStepB", "Release");
        button("compareNow");
        check(table()->rowCount() == 3 && text(2, 0) == "6" &&
                  std::abs(text(2, 3).toDouble() + .2) < 1e-9,
              "release");
        qInfo("E06B PASS real E05B/E05C s-ms, total=7 local=3 overlap=1 "
              "release=3");
        wait(850);
        mark("合成时程 100001 点，A 为 Pa，B 为 kPa，统一到 MPa 后翻至末页");
        choose("caseA", "Model-B / Fixture-1");
        choose("caseB", "Model-B / Fixture-2");
        choose("caseField", "CPRESS");
        input("caseUnitB", "Pa");
        button("compareNow");
        check(table()->rowCount() == 0, "B source unit");
        input("caseUnitB", "kPa");
        choose("caseOutput", "MPa");
        button("compareNow");
        auto page = qobject_cast<QSpinBox *>(get("casePage"));
        check(table()->rowCount() == 500 && page->maximum() == 201, "paging");
        page->setValue(201);
        wait(1000);
        check(table()->rowCount() == 1 && text(0, 0) == "100000" &&
                  text(0, 3) == "1",
              "last page");
        qInfo("E06 PASS Pa and kPa to MPa");
        mark("合成能量换算到 kJ，检查尾行重复时间被拒绝");
        choose("caseField", "ALLSE");
        choose("caseOutput", "kJ");
        button("compareNow");
        page->setValue(201);
        wait(850);
        check(text(0, 3) == "100", "energy kJ");
        QFile file(dir + "/Fixture-2.csv");
        check(file.open(QIODevice::Append), "tail");
        file.write("100000,0,0\n");
        file.close();
        button("compareNow");
        check(!table()->rowCount(), "duplicate tail");
        qInfo("R23 PASS m-mm K-C pressure energy 100001 rows 201 pages "
              "duplicate rejected");
      }
      button("caeClose");
      if (!relay.isEmpty()) {
        mark("还原同模型双视口，选中本地参考解并删除该视口，保留 Heat-20");
        button("viewportTile");
        check(get("caePeerTitle")->property("source") ==
                  params("Jobs", 3)["exodus"],
              "restore reference");
        button("caePeerTitle");
        findChild<QAction *>("viewportDeleteCurrent")->trigger();
        wait();
        check(!findChild<QLabel *>("caePeerTitle")->isVisible() &&
                  viewer_->current_file() ==
                      params("Jobs")["exodus"].toString(),
              "close reference only");
      }
      mark("垂直平铺 Heat-20 与 Heat-40，交替激活并检查结果文件和旧会话");
      auto heat20 = viewer_->current_file();
      button("viewportTile");
      auto peer = get("caePeerTitle");
      check(peer->property("model") == "Model-B" &&
                peer->property("source") == d["exodus"] &&
                peer->property("job") == "Heat-40",
            "paired result B");
      if (!relay.isEmpty()) {
        mark("核对两个视口的温度变量、开尔文单位与相同末帧");
        auto temp = viewer_->array_combo_->findData("P:T");
        check(temp >= 0, "temperature field");
        auto other = findChild<VtkViewer *>("caePeerViewer");
        auto linked = findChild<QAction *>("linkViewports");
        check(other && linked && !linked->isChecked(), "linked result setup");
        auto variables = viewer_->array_combo_;
        int alternate = -1;
        for (int k = 0; k < variables->count(); ++k) {
          auto key = variables->itemData(k).toString();
          if (k != temp && key.contains(':') &&
              other->array_combo_->findData(key) >= 0) {
            alternate = k;
            break;
          }
        }
        check(alternate >= 0 && other->time_step_count() == 2,
              "second field and frames");
        mark("联动视口，选择共同变量并回到首帧，两份结果仍各自独立");
        linked->trigger();
        variables->setCurrentIndex(temp);
        variables->setCurrentIndex(alternate);
        viewer_->set_time_step_index(1);
        viewer_->set_time_step_index(0);
        wait(1050);
        check(other->array_combo_->currentData() == variables->currentData() &&
                  other->current_time_step_index() == 0 &&
                  other->current_file() != viewer_->current_file(),
              "linked primary field and first frame");
        mark("关闭联动，另一窗口保留首帧，再联动切回末帧与温度");
        linked->trigger();
        viewer_->set_time_step_index(1);
        variables->setCurrentIndex(temp);
        wait(820);
        check(other->current_time_step_index() == 0 &&
                  other->array_combo_->currentData() !=
                      variables->currentData(),
              "independent field frame");
        linked->trigger();
        viewer_->set_time_step_index(0);
        viewer_->set_time_step_index(1);
        variables->setCurrentIndex(alternate);
        viewer_->array_combo_->setCurrentIndex(temp);
        wait(850);
        check(other->current_time_step_index() == 1 &&
                  other->array_combo_->currentData() == "P:T",
              "linked final frame");
        linked->trigger();
        qInfo("R26 PASS linked independent field frame T and separate sources");
        wait(750);
      }
      for (auto name : {"Model-B", "Model-A"}) {
        auto previous = scope();
        click(peer, peer->rect().center());
        auto current = get("caeViewportTitle");
        check(
            active_model_name_ == name && current->property("model") == name &&
                viewer_->current_file() == (active_model_name_ == "Model-B"
                                                ? d["exodus"].toString()
                                                : heat20) &&
                viewer_->current_file() !=
                    peer->property("source").toString() &&
                current->property("job") ==
                    (active_model_name_ == "Model-B" ? "Heat-40" : "Heat-20") &&
                native_model_rpc("cae_model_read", previous)["code"] ==
                    "SESSION_MISMATCH",
            "viewport result source");
        if (!relay.isEmpty()) {
          auto fields = combo("caePrimaryField");
          int temperature = fields->findData("P:T");
          check(temperature >= 0, "temperature source");
          fields->setCurrentIndex(temperature);
          fields->activated(temperature);
          wait(920);
          for (auto title : {current, peer}) {
            qInfo() << "R23 frame" << title->property("job")
                    << title->property("frame") << title->property("field")
                    << title->property("unit");
            check(title->property("frame").toInt() == 1 &&
                      title->property("field") == "T" &&
                      title->property("unit") == "K",
                  "paired field/frame");
          }
        }
      }
      if (!relay.isEmpty())
        qInfo("R23 PASS paired Heat-20 Heat-40 both T K F1");
      button("viewportTile");
      qInfo("R15 PASS paired Exodus Heat-20 Heat-40");
      if (!relay.isEmpty()) {
        mark("打开节点 138 三步热膨胀归档，选择位移场，核对总计七帧");
        auto base = QFileInfo(__FILE__).absolutePath() + "/../docs/p0-e05b/";
        auto source = base + "field.e";
        QList<QPair<QString, QVariantMap>> frozenSteps;
        for (auto step : QStringList{"Load", "Hold", "Release"})
          frozenSteps.append({step,
                              {{"_cae_disabled", false},
                               {"_cae_join", true},
                               {"type", "Transient"},
                               {"end_time", 2}}});
        check(add_child_item(find_root_item("Jobs"), "Thermal-3", "Jobs",
                             {{"archived", true},
                              {"status", "Completed"},
                              {"job_id", "job_20261227_091143_ng3w2k"},
                              {"exodus", source},
                              {"csv", base + "history.csv"},
                              {"units", d["units"]},
                              {"step_times", history::stepTimes(frozenSteps)}}),
              "three step field");
        module(10);
        button("caeJobs");
        cell(0, 0);
        button("caeResults");
        auto db3 = combo("caeDatabase");
        int at = db3->findText("Model-A / Thermal-3");
        check(at >= 0, "archived thermal field");
        select("caeDatabase", at);
        wait(850);
        auto fields = combo("caePrimaryField");
        int u = fields->findText("disp", Qt::MatchContains);
        check(u >= 0 && viewer_->time_step_count() == 7, "displacement 7");
        fields->setCurrentIndex(u);
        fields->activated(u);
        wait(660);
        mark("结果 → 步 / 帧，选 Hold，只列本步的三个已保存帧");
        auto cmd = findChild<QAction *>("resultStepFrameAction");
        check(cmd && cmd->isEnabled() && cmd->isVisible(), "Result menu");
        cmd->trigger();
        wait();
        auto pickRow = [&](QString name, int i) {
          auto tree = qobject_cast<QTreeWidget *>(get(name));
          check(tree && tree->topLevelItemCount() == 3,
                "three choices " + name);
          click(tree->viewport(),
                tree->visualItemRect(tree->topLevelItem(i)).center());
        };
        auto verifyFrame = [&](QString step, int local, int global, double ux) {
          auto status =
              qobject_cast<QLabel *>(get("resultFrameStatus"))->text();
          check(status.contains(step) &&
                    status.contains("帧 " + QString::number(local)) &&
                    viewer_->current_time_step_index() == global &&
                    combo("caeFrame")->currentIndex() == global,
                "step / frame " + status + " global " +
                    QString::number(viewer_->current_time_step_index()));
          auto grid = viewer_->mapper_->GetInput();
          auto key = viewer_->array_combo_->currentData().toString().mid(2);
          auto array =
              grid ? grid->GetPointData()->GetArray(key.toUtf8().constData())
                   : nullptr;
          check(array && std::abs(array->GetRange(0)[1] - ux) < 1.e-10,
                "field " + key + " expected " + QString::number(ux) +
                    " actual " +
                    QString::number(array ? array->GetRange(0)[1] : -1));
          qInfo() << "E06C PASS" << status << "max ux (m)"
                  << array->GetRange(0)[1];
          wait(860);
        };
        pickRow("resultSteps", 1);
        mark("选保持步第 0 帧，步时间为 0，总时间为 2，最大轴向位移 0.4 mm");
        pickRow("resultFrames", 0);
        verifyFrame("Hold", 0, 2, .0004);
        mark("切至加载步，同一份场数据现在对应第 2 帧，再点第 1 帧");
        pickRow("resultSteps", 0);
        verifyFrame("Load", 2, 2, .0004);
        pickRow("resultFrames", 1);
        verifyFrame("Load", 1, 1, .0002);
        mark("切回保持步第 1 帧，最大轴向位移降到 0.1 mm");
        pickRow("resultSteps", 1);
        pickRow("resultFrames", 1);
        verifyFrame("Hold", 1, 3, .0001);
        mark("从总帧下拉框跳至第 5 帧，核对步列表与当前场同步到释放步");
        select("caeFrame", 5);
        verifyFrame("Release", 1, 5, .0002);
        button("resultFrameClose");
        cmd->trigger();
        wait();
        verifyFrame("Release", 1, 5, .0002);
        button("resultFrameClose");
        button("caeBack");
        button("caeClose");
      }
      bridge();
    }
    qInfo("cae_ui_r11_%s PASS", qPrintable(stage));
    return;
  }
  if (scenario == 6 || scenario == 7 || scenario == 43 || scenario == 109) {
    auto msg = [&] {
      return qobject_cast<QLabel *>(get("caeMessage"))->text();
    };
    auto tabs = [&](QString key, int i) {
      qobject_cast<QTabWidget *>(get(key))->setCurrentIndex(i);
      wait();
    };
    auto toggle = [&](QString key) {
      auto c = qobject_cast<QCheckBox *>(get(key));
      check(c && c->isEnabled(), "checkbox " + key);
      click(c, {9, c->height() / 2});
    };
    auto gen = [&] { return MooseInputGenerator::generate(generator_input()); };
    auto next = [&] { button("caeContinue"); };
    auto number = [&](QString key) {
      return qobject_cast<QComboBox *>(get(key))->currentText();
    };
    auto choose = [&](QString key, QString name) {
      auto i = qobject_cast<QComboBox *>(get(key))->findText(name);
      check(i >= 0, "missing " + name);
      select(key, i);
    };
    auto fresh = [&](QString k, QString n) {
      button("cae" + k);
      button("caeNew");
      input("caeName", n);
    };
    auto close = [&] { button("caeClose"); };
    auto ok = [&] { button("caeOK"); };
    auto reopen = [&] {
      auto file = dir + "/" + stage + ".gmp.yaml";
      check(save_project(file) && load_project(file), "save and reopen");
      wait(780);
      viewer_->set_mesh_file(mesh_snapshot_.mesh_path);
      viewer_->apply_stage_view(4);
      viewer_->orbit_camera(-12, 5, 1.55);
      wait();
    };
    check(!module_work_window_->isVisible() &&
              !viewer_->mapper_->GetScalarVisibility(),
          "legacy entry");
    if (scenario == 109) {
      const double base = .5 * (std::hypot(1., 1.4) + std::asinh(1.4) / 1.4);
      const double roof = 1 + 2.5 * base;
      QMap<QString, QString> issues;
      auto areas = pressure::exteriorAreas(
          mesh_snapshot_, {"MixedRoof", "CurvedBase", "Interface", "WrongEdge"},
          &issues);
      check(areas.size() == 2 &&
                std::abs(areas.value("MixedRoof") - roof) < 1.e-10 &&
                std::abs(areas.value("CurvedBase") - base) < 1.e-10 &&
                issues.value("Interface").contains("多个相邻") &&
                issues.value("WrongEdge").contains("边中点"),
            "mixed pressure " +
                QString::number(areas.value("MixedRoof"), 'g', 15) + " " +
                issues.values().join(","));
      auto info = [&] {
        return qobject_cast<QLabel *>(get("caePressureInfo"));
      };
      auto verify = [&](QString region, double force, double area) {
        auto request = scope();
        request["kind"] = "Loads";
        auto loads =
            native_model_rpc("cae_model_read", request)["objects"].toArray();
        check(loads.size() == 1, "pressure count");
        auto p = loads.first().toObject()["params"].toObject();
        auto preview = preview_input();
        auto bcs = preview.generated.bcs;
        auto factor =
            QRegularExpression("factor = ([^\\s]+)").match(bcs).captured(1);
        check(preview.errors.empty() && bcs.contains("boundary = " + region) &&
                  p["boundary"] == region &&
                  p["pressure_mesh_sha256"] == mesh_snapshot_.mesh_sha256 &&
                  p["pressure_total_force"].toVariant().toDouble() == force &&
                  std::abs(p["factor"].toVariant().toDouble() * area - force) <
                      1.e-8 &&
                  std::abs(factor.toDouble() * area - force) < 1.e-8,
              "pressure " + preview.errors.join(",") + bcs);
        qInfo().noquote() << "E05R PASS MCP and input" << region << "total"
                          << force << "factor" << factor;
        QFile file(dir + "/" + region + ".i");
        check(file.open(QIODevice::WriteOnly | QIODevice::Truncate),
              "pressure export");
        file.write(bcs.toUtf8());
      };
      mark("载入混阶试件，创建静力通用步");
      fresh("Steps", "Load");
      next();
      ok();
      close();
      module(8);
      mark("创建全分量压力，选混合外表面 MixedRoof");
      fresh("Loads", "Press");
      select("caeKind", 3);
      next();
      choose("caeRegion", "MixedRoof");
      next();
      mark("切换为总力，输入一百，检查四个面的总面积");
      select("caePressureDistribution", 1);
      input("caeValue", "100");
      wait(1350);
      check(info()->text().contains("4.166636715") &&
                info()->text().contains("24.00017252"),
            "roof " + info()->text());
      ok();
      close();
      verify("MixedRoof", 100, roof);
      mark("打开载荷管理器，编辑已创建的压力");
      button("caeLoads");
      cell(0, 3);
      button("caeEdit");
      auto changeFace = [&](QString name) {
        button("caeBack");
        choose("caeRegion", name);
        next();
        wait(820);
        check(number("caePressureDistribution") == "总力", "lost distribution");
      };
      auto rev = model_session_.revision();
      mark("改选一阶与二阶实体的交界面，检查提示");
      changeFace("Interface");
      check(info()->text().contains("多个相邻"), "interface " + info()->text());
      mark("尝试确认，核对原有载荷保持不变");
      ok();
      wait(1150);
      check(msg().contains("多个相邻") && rev == model_session_.revision(),
            "shared interface " + msg());
      verify("MixedRoof", 100, roof);
      mark("改选中间节点错配的三角面，拒绝保存");
      changeFace("WrongEdge");
      ok();
      wait(950);
      check(msg().contains("边中点") && rev == model_session_.revision(),
            "midpoint " + msg());
      verify("MixedRoof", 100, roof);
      mark("返回并改选曲面底板，保留总力后重新换算");
      changeFace("CurvedBase");
      check(info()->text().contains("1.266654686") &&
                info()->text().contains("78.94811514"),
            "base " + info()->text());
      mark("将总力改为负一百，确认压力方向反转");
      input("caeValue", "-100");
      wait(1050);
      ok();
      close();
      verify("CurvedBase", -100, base);
      mark("保存并重开工程，检查选面和带符号总力");
      reopen();
      module(8);
      button("caeLoads");
      cell(0, 3);
      button("caeEdit");
      check(info()->text().contains("-78.94811514"), "saved " + info()->text());
      verify("CurvedBase", -100, base);
      wait(770);
      button("caeCancel");
      close();
      mark("逐步预览，检查压力系数与受力区域");
      module(6);
      button("caeSteps");
      button("caePreviewSteps");
      auto text =
          qobject_cast<QPlainTextEdit *>(get("caePreview0"))->toPlainText();
      check(text.contains("factor = -78.948115") &&
                text.contains("boundary = CurvedBase"),
            "step preview " + text);
      wait(1500);
      button("caePreviewBack");
      close();
      mark("启动独立进程，执行 MCP 只读自测");
      module(8);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      close();
      qInfo("cae_ui_e05_curved_pressure PASS");
      return;
    }
    if (scenario == 43) {
      {
        auto probe = mesh_snapshot_;
        probe.mesh_path = src + "../../../docs/p0-e03m/mixed.msh";
        bool hashed = false;
        probe.mesh_sha256 = sha256_file_hex(probe.mesh_path, &hashed);
        check(hashed, "mixed fixture");
        const QString mixed = "Model-1-1.Mixed", skin = "Model-1-1_surface";
        for (auto name : {mixed, skin}) {
          PhysicalGroupEntry group;
          group.dim = 2;
          group.name = name;
          probe.groups << group;
        }
        auto areas = pressure::exteriorAreas(probe, {mixed, skin});
        check(!areas.contains(mixed) &&
                  std::abs(areas.value(skin) - 7560.) < 1.e-6,
              "internal group guard " + QString::number(areas.value(skin)));
        qInfo("E05P PASS E03M layered solid skin area 7560, mixed "
              "shell/interior rejected");
      }
      mark("以三维杆件网格创建静力分析步 Loading");
      fresh("Steps", "Loading");
      next();
      ok();
      close();
      module(8);
      mark("创建力学载荷 Press，选择全分量压力，指定右端面 right");
      fresh("Loads", "Press");
      select("caeKind", 3);
      next();
      choose("caeRegion", "right");
      next();
      auto report = [&] {
        return qobject_cast<QLabel *>(get("caePressureInfo"))->text();
      };
      check(number("caePressureDistribution") == "均布", "uniform default");
      mark("从均布切换为总力。输入 10，核对初始面积和压力");
      select("caePressureDistribution", 1);
      input("caeValue", "10");
      wait(830);
      check(report().contains("0.0025") && report().contains("4000"),
            "right area " + report());
      ok();
      close();
      auto verify = [&](QString region, QString total, double expected) {
        auto request = scope();
        request["kind"] = "Loads";
        auto obj =
            native_model_rpc("cae_model_read", request)["objects"].toArray();
        check(obj.size() == 1, "MCP pressure count");
        auto fields = obj.first().toObject()["params"].toObject();
        auto preview = preview_input();
        check(preview.errors.empty(), "preview " + preview.errors.join(","));
        check(fields["boundary"] == region &&
                  fields["pressure_total_force"].toVariant().toString() ==
                      total &&
                  (total.isEmpty() ? !fields.contains("pressure_mesh_sha256")
                                   : fields["pressure_mesh_sha256"] ==
                                         mesh_snapshot_.mesh_sha256) &&
                  std::abs(fields["factor"].toVariant().toDouble() - expected) <
                      1.e-7,
              "MCP pressure fields " +
                  QString::fromUtf8(
                      QJsonDocument(fields).toJson(QJsonDocument::Compact)));
        auto bc = preview.generated.bcs;
        auto value =
            QRegularExpression("factor = ([^\\s]+)").match(bc).captured(1);
        check(bc.contains("boundary = " + region) &&
                  bc.contains("[Pressure]") && !bc.contains("pressure_total") &&
                  !bc.contains("sha256") && !value.isEmpty() &&
                  std::abs(value.toDouble() - expected) < 1.e-7,
              "factor " + bc);
        qInfo().noquote() << "E05P PASS MCP and input" << region << "total"
                          << total << "factor" << value;
      };
      verify("right", "10", 4000);
      auto editPressure = [&] {
        button("caeLoads");
        cell(0, 3);
        button("caeEdit");
        wait(680);
      };
      mark("编辑 Press，保留总力 10，重新选择面积更大的 ysym 面");
      editPressure();
      check(number("caePressureDistribution") == "总力",
            "restored distribution");
      button("caeBack");
      choose("caeRegion", "ysym");
      next();
      wait(740);
      check(report().contains("0.05") && report().contains("200"),
            "ysym " + report());
      ok();
      close();
      verify("ysym", "10", 200);
      mark("拒绝非数值总力，改为负总力 −15，压力应为 −300");
      editPressure();
      input("caeValue", "abc");
      ok();
      check(msg().contains("有限"), "invalid " + msg());
      input("caeValue", "-15");
      wait(820);
      ok();
      close();
      verify("ysym", "-15", -300);
      mark("保存重开。核对总力、面积、物理组和 MCP 回读");
      reopen();
      module(8);
      verify("ysym", "-15", -300);
      editPressure();
      check(number("caePressureDistribution") == "总力" &&
                report().contains("-300"),
            "reopen " + report());
      mark("临时切回均布，输入 75 并取消，确认原总力未被修改");
      select("caePressureDistribution", 0);
      input("caeValue", "75");
      button("caeCancel");
      close();
      verify("ysym", "-15", -300);
      mark("逐步输入预览，核对压力区域 ysym 和系数 −300");
      module(6);
      button("caeSteps");
      button("caePreviewSteps");
      auto displayed =
          qobject_cast<QPlainTextEdit *>(get("caePreview0"))->toPlainText();
      check(displayed.contains("factor = -300") &&
                displayed.contains("boundary = ysym"),
            "step pressure " + displayed);
      wait(1700);
      button("caePreviewBack");
      close();
      module(8);
      auto result = preview_input();
      QFile block(dir + "/pressure.i");
      check(block.open(QIODevice::WriteOnly), "export");
      block.write(result.generated.bcs.toUtf8());
      block.close();
      mark("切换到均布，压力设为 75，核对输入不再保留总力绑定");
      editPressure();
      select("caePressureDistribution", 0);
      input("caeValue", "75");
      ok();
      close();
      verify("ysym", "", 75);
      mark("恢复总力 −15，打开交换工具并启动独立 MCP 只读自测");
      editPressure();
      select("caePressureDistribution", 1);
      input("caeValue", "-15");
      ok();
      close();
      verify("ysym", "-15", -300);
      QString reason;
      check(start_mcp_bridge(0, &reason), "bridge " + reason);
      auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
      button("caeExchange");
      checkBridge();
      close();
      qInfo("cae_ui_e05_pressure PASS");
      return;
    }
    if (scenario == 6) {
      mark("分析步管理器，从 Initial 创建通用静力步");
      wait();
      fresh("Steps", "Loading");
      select("caeCategory", 1);
      next();
      check(msg().contains("尚无"), "perturbation guard");
      select("caeCategory", 0);
      next();
      mark("自动增量，定位最小增量冲突，修改后检查迭代参数");
      input("caePeriod", "2");
      tabs("caeStepTabs", 1);
      select("caeIncrement", 0);
      input("caeDt", "0.1");
      input("caeMin", "0.2");
      ok();
      check(msg().contains("最小增量"), "increments");
      input("caeMin", "0.001");
      input("caeMaxDt", "0.5");
      tabs("caeStepTabs", 2);
      input("caeIterations", "32");
      ok();
      auto initial = gen();
      check(text(1, 0) == "Loading" &&
                initial.executioner.contains("nl_max_its = 32") &&
                initial.executioner.contains("dtmin = 0.001") &&
                !initial.executioner.contains("_cae"),
            "executioner " + initial.executioner);
      close();
      module(8);
      mark("创建表格幅值，检查重复时间，输入三组线性插值数据");
      fresh("Functions", "Ramp");
      next();
      check(get("caeSpan")->isEnabled() && number("caeSpan") == "分析步时间",
            "step time selector");
      select("caeSpan", 1);
      check(number("caeSpan") == "总时间", "total time selector");
      select("caeSpan", 0);
      button("caeAddRow");
      table()->item(2, 0)->setText("1");
      table()->item(2, 1)->setText("0.5");
      ok();
      check(msg().contains("递增"), "time order");
      table()->item(2, 0)->setText("2");
      wait(840);
      ok();
      close();
      mark("创建体力，选择实体区域，大小设为 12 并绑定 Ramp");
      fresh("Loads", "Weight");
      next();
      auto viewport = viewer_->vtk_widget_;
      auto center = viewport->rect().center();
      click(viewport, center);
      check(msg().contains("已选 concrete"), "viewport hit " + msg());
      for (auto event :
           {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
        QMouseEvent middle(
            event, center, viewport->mapToGlobal(center), Qt::MiddleButton,
            event == QEvent::MouseButtonPress ? Qt::MiddleButton : Qt::NoButton,
            Qt::NoModifier);
        QApplication::sendEvent(viewport, &middle);
      }
      wait();
      input("caeVariable", "disp_z");
      input("caeValue", "12");
      choose("caeAmplitude", "Ramp");
      ok();
      check(text(0, 3) == "已创建", "load");
      close();
      mark("Initial 创建左端固支，确认三个实体位移分量传递");
      fresh("BC", "Fixed");
      select("caeStep", 0);
      select("caeKind", 1);
      next();
      choose("caeRegion", "left");
      next();
      ok();
      check(text(0, 3) == "已传递", "fixed propagation");
      close();
      mark("右端位移指定相对幅值，检查原曲线与缩放曲线");
      fresh("BC", "Pull");
      select("caeStep", 1);
      next();
      choose("caeRegion", "right");
      next();
      input("caeVariable", "disp_x");
      input("caeValue", "2");
      choose("caeAmplitude", "Ramp");
      ok();
      close();
      mark("创建全分量面压力，重新选择边界并复查载荷表");
      fresh("Loads", "Press");
      select("caeKind", 3);
      next();
      choose("caeRegion", "ysym");
      next();
      input("caeValue", "3.5");
      ok();
      close();
      auto load = gen();
      check(load.loads.contains("function = Ramp") &&
                load.loads.contains("value = 12") &&
                load.bcs.contains("factor = 3.5") &&
                load.bcs.contains("[Fixed_x]") &&
                load.bcs.contains("[Fixed_z]") &&
                load.bcs.contains("function = cae_scaled_Pull") &&
                load.functions.contains("y = '0 2 1'") &&
                load.functions.contains("y = '0 1 0.5'"),
            "load mapping " + load.bcs + load.functions);
      module(6);
      mark("场输出选择体区域，按每 0.25 时间单位请求材料变量");
      fresh("field", "Damage");
      next();
      select("caeDomain", 1);
      input("caeValue", "0.25");
      input("caeVariable", "DamageC");
      ok();
      close();
      mark("第二个场请求检查间隔冲突，统一间隔后复核两个变量");
      fresh("field", "Tension");
      next();
      select("caeDomain", 1);
      input("caeValue", "0.5");
      input("caeVariable", "DamageT");
      ok();
      check(gen().errors.join("").contains("相同时间间隔"), "cadence guard");
      button("caeEdit");
      input("caeValue", "0.25");
      ok();
      close();
      check(gen().aux_kernels.contains("DamageT") &&
                gen().aux_kernels.contains("DamageC"),
            "field requests");
      mark("独立创建右端反力和左端平均位移历史请求，核对两个区域");
      fresh("history", "Force");
      next();
      choose("caeRegion", "right");
      ok();
      button("caeNew");
      input("caeName", "Motion");
      next();
      select("caeKind", 1);
      choose("caeRegion", "left");
      input("caeVariable", "disp_x");
      ok();
      close();
      auto out = gen();
      check(out.errors.isEmpty() && out.times.contains("0.25") &&
                out.aux_kernels.contains("block = 'concrete'") &&
                out.postprocessors.contains("right_reaction_x") &&
                out.postprocessors.contains("left_disp_avg"),
            "requests " + out.errors.join(",") + out.postprocessors +
                out.aux_kernels);
      qInfo() << "R10 INPUT" << out.executioner << out.bcs << out.loads
              << out.functions << out.times << out.aux_kernels
              << out.postprocessors;
      mark("场输出改为每个增量，检查不同请求混用频率的冲突");
      button("caefield");
      cell(0, 3);
      button("caeEdit");
      select("caeFrequency", 1);
      ok();
      check(gen().errors.join("").contains("混用"), "mixed cadence");
      cell(1, 3);
      button("caeEdit");
      select("caeFrequency", 1);
      ok();
      auto every = gen();
      check(every.errors.empty() && every.times.isEmpty() &&
                !every.outputs.contains("sync_only") &&
                every.outputs.contains("timestep_end") &&
                every.aux_kernels.contains("DamageC"),
            "per increment " + every.outputs + every.errors.join(""));
      qInfo() << "R22 PASS every increment" << every.outputs;
      for (int i : {0, 1}) {
        cell(i, 3);
        button("caeEdit");
        select("caeFrequency", 0);
        input("caeValue", "0.25");
        ok();
      }
      close();
      mark("复制为 Holding，检查多活动步提交限制");
      button("caeSteps");
      button("caeCopy");
      input("caeName", "Holding");
      ok();
      check(text(2, 0) == "Holding" &&
                gen().errors.join("").contains("一个活动"),
            "multiple steps");
      mark("启用连续求解，两个周期各 2，核对单一执行器结束时间 "
           "4，再回到逐步模式");
      toggle("caeJoin");
      check(gen().errors.empty() &&
                gen().executioner.contains("end_time = 4") &&
                !gen().executioner.contains("_cae"),
            "continuation " + gen().errors.join(",") + gen().executioner);
      qInfo() << "E05 PASS continuous" << gen().executioner;
      toggle("caeJoin");
      close();
      module(8);
      mark("只在 Holding 把体力改为 24，取消幅值，核对原始步不变");
      button("caeLoads");
      cell(0, 4);
      button("caeEdit");
      input("caeValue", "24");
      select("caeAmplitude", 0);
      ok();
      check(text(0, 4) == "已修改" && params("Loads")["value"] == "12",
            "override");
      close();
      module(6);
      button("caeSteps");
      cell(2, 0);
      button("caeUp");
      check(msg().contains("早于"), "order conflict");
      mark("逐步输入预览，Loading 保留 12 和 Ramp，Holding 单独改为 24");
      auto rev = model_session_.revision();
      button("caePreviewSteps");
      auto readPage = [&](int index) {
        return qobject_cast<QPlainTextEdit *>(
                   get("caePreview" + QString::number(index)))
            ->toPlainText();
      };
      select("caePreviewStep", 0);
      auto loading = readPage(0);
      check(loading.contains("value = 12") &&
                loading.contains("function = Ramp"),
            "preview Loading " + loading);
      wait(950);
      select("caePreviewStep", 1);
      auto holding = readPage(0);
      check(holding.contains("value = 24") &&
                !holding.contains("function = Ramp"),
            "preview Holding " + holding);
      qInfo() << "R22 PASS Loading" << loading;
      qInfo() << "R22 PASS Holding" << holding;
      mark("切到输出请求，核对材料变量、反力和平均位移，再返回管理器");
      tabs("caePreviewTabs", 1);
      check(readPage(1).contains("DamageC") &&
                readPage(1).contains("DamageT") &&
                readPage(1).contains("right_reaction_x") &&
                readPage(1).contains("left_disp_avg"),
            "preview outputs " + readPage(1));
      wait(1060);
      button("caePreviewBack");
      check(rev == model_session_.revision() &&
                gen().errors.join("").contains("一个活动"),
            "preview changed model");
      mark("两步体力不同时拦截直接合并，保留各步独立设置");
      toggle("caeJoin");
      check(gen().errors.join("").contains("有效定义"), "changed load guard");
      mark("按管理器切换载荷，核对 Loading 使用幅值、Holding 使用 "
           "24，保留同一执行器");
      toggle("caeSwitchSteps");
      auto staged = gen();
      check(staged.errors.empty() &&
                staged.executioner.count("type = TimePeriod") == 2 &&
                staged.executioner.contains("end_time = 4") &&
                staged.loads.contains("value = 24") &&
                staged.loads.contains("value = 12") &&
                !staged.functions.contains("_cae"),
            "switching " + staged.errors.join(",") + staged.executioner +
                staged.loads + staged.functions);
      button("caePreviewSteps");
      toggle("caePreviewCombined");
      check(!get("caePreviewStep")->isEnabled() &&
                readPage(0).contains("function = gmp_curve_") &&
                readPage(0).contains("value = 24"),
            "combined preview " + readPage(0));
      mark("在分析过程页核对时间 2 切换、步边界同步和总时长 4");
      tabs("caePreviewTabs", 3);
      check(readPage(3).contains("start_time = 2") &&
                readPage(3).count("set_sync_times = true") == 2,
            "control preview");
      qInfo() << "E05B PASS changed load" << staged.executioner << staged.loads;
      wait(950);
      button("caePreviewBack");
      mark("保存并重开，检查连续求解输入完全一致，回到单步检查");
      close();
      reopen();
      module(6);
      button("caeSteps");
      check(gen().executioner == staged.executioner &&
                gen().loads == staged.loads &&
                gen().functions == staged.functions,
            "step reload " + gen().errors.join(","));
      qInfo("E05B PASS time span and step reload");
      toggle("caeSwitchSteps");
      toggle("caeJoin");
      cell(1, 0);
      button("caeSuppress");
      check(gen().loads.contains("value = 24") &&
                !gen().loads.contains("function = Ramp"),
            "active projection");
      close();
      module(8);
      mark("停用并恢复当前步体力，再恢复传递，检查生成输入");
      button("caeLoads");
      cell(0, 4);
      button("caeDisable");
      check(text(0, 4) == "已停用" && !gen().loads.contains("Weight"),
            "deactivate");
      button("caeActivate");
      check(text(0, 4) == "已传递" && gen().loads.contains("value = 12") &&
                gen().loads.contains("function = Ramp"),
            "activation drops modification");
      button("caeEdit");
      input("caeValue", "24");
      select("caeAmplitude", 0);
      ok();
      check(gen().loads.contains("24"), "resume");
      button("caeReset");
      check(text(0, 4) == "已传递" && gen().loads.contains("value = 12"),
            "reset");
      close();
      mark("按稳定标识上移与下移，取消删除，再确认迁移到 Holding");
      module(6);
      button("caeSteps");
      cell(2, 0);
      button("caeUp");
      check(text(1, 0) == "Holding", "move up");
      button("caeDown");
      check(text(2, 0) == "Holding", "move down");
      cell(1, 0);
      button("caeDelete");
      button("caeCancel");
      check(child_count("Steps") == 2, "cancel delete");
      button("caeDelete");
      check(number("caeRebind") == "Holding", "target");
      ok();
      check(child_count("Steps") == 1 && gen().errors.empty() &&
                gen().loads.contains("12"),
            "rebind");
      close();
      mark("保存并重开，复核步标识、幅值、输出区域与状态格");
      reopen();
      module(8);
      button("caeLoads");
      check(text(0, 3) == "已创建" &&
                gen().functions.contains("cae_scaled_Pull") &&
                gen().postprocessors.contains("left_disp_avg") &&
                gen().errors.empty(),
            "reopen analysis " + gen().errors.join(","));
      close();
      mark("选择实体施加 Z 向重力，拦截错误分量，再设加速度为 −9.81");
      fresh("Loads", "GravityZ");
      select("caeKind", 4);
      next();
      choose("caeRegion", "concrete");
      next();
      input("caeVariable", "T");
      ok();
      check(msg().contains("重力分量"), "gravity guard");
      input("caeVariable", "disp_z");
      input("caeValue", "-9.81");
      ok();
      check(gen().loads.contains("type = Gravity") &&
                gen().loads.contains("value = -9.81"),
            "gravity input " + gen().loads);
      qInfo() << "R22 PASS gravity" << gen().loads;
      close();
      mark("在混凝土实体上施加集中力，拒绝不存在的节点，选择节点 5，Z 向 −12");
      fresh("Loads", "Tip");
      select("caeKind", 7);
      next();
      choose("caeRegion", "concrete");
      click(viewport, viewport->rect().center());
      auto fieldText = [&](QString key) {
        return qobject_cast<QLineEdit *>(get(key))->text();
      };
      check(fieldText("caeFirstNode").toInt() > 0 && msg().contains("已选节点"),
            "point pick " + msg());
      mark("中键完成节点选择，空白分量按零处理，检查节点不存在时能否改正");
      for (auto event :
           {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
        auto pt = viewport->rect().center();
        QMouseEvent middle(
            event, pt, viewport->mapToGlobal(pt), Qt::MiddleButton,
            event == QEvent::MouseButtonPress ? Qt::MiddleButton : Qt::NoButton,
            Qt::NoModifier);
        QApplication::sendEvent(viewport, &middle);
      }
      wait();
      check(get("caeC1")->isVisible() && get("caeC2")->isVisible() &&
                !get("caeC1")
                     ->parentWidget()
                     ->findChild<QLineEdit *>("caeVariable")
                     ->isVisible(),
            "CF fields");
      select("caeAmplitude", 0);
      input("caeFirstNode", "9000");
      input("caeValue", "-12");
      ok();
      check(msg().contains("节点"), "missing node " + msg());
      input("caeFirstNode", "5");
      ok();
      check(gen().loads.contains("[DiracKernels]") &&
                gen().loads.contains("value = -12"),
            "Tip " + msg() + gen().loads);
      close();
      mark("绕 Z 轴施加力矩，拒绝平行力臂，改为节点 5 和 1，核对正负 20 "
           "的等效力偶");
      fresh("Loads", "Twist");
      select("caeKind", 5);
      next();
      choose("caeRegion", "concrete");
      next();
      input("caeFirstNode", "5");
      input("caeSecondNode", "6");
      select("caeAmplitude", 0);
      input("caeValue", "20");
      ok();
      check(msg().contains("垂直"), "parallel lever " + msg());
      input("caeSecondNode", "1");
      ok();
      close();
      reopen();
      auto force = gen().loads;
      check(force.count("type = ConstantPointSource") == 3 &&
                force.contains("value = 20") && force.contains("value = -20") &&
                force.count("variable = disp_y") >= 2 &&
                !force.contains("node_a"),
            "moment " + force);
      qInfo() << "E05 PASS Tip and Twist after reload" << force;
      module(8);
      mark("选取节点 7，同时填写 CF1、CF2、CF3，拒绝无效分量，改为 "
           "120、−20、30");
      fresh("Loads", "Corner");
      select("caeKind", 7);
      next();
      choose("caeRegion", "concrete");
      input("caeFirstNode", "7");
      next();
      select("caeAmplitude", 0);
      input("caeC1", "120");
      input("caeC2", "oops");
      input("caeValue", "30");
      ok();
      check(msg().contains("有限数值"), "bad component " + msg());
      input("caeC2", "-20");
      ok();
      close();
      mark("重开工程，核对三分量集中力与原有力偶，复查节点和分量");
      reopen();
      module(8);
      auto combinedForce = gen().loads;
      check(combinedForce.count("type = ConstantPointSource") == 6 &&
                combinedForce.contains("value = 120") &&
                combinedForce.contains("value = 30") &&
                combinedForce.count("point_not_found_behavior = ERROR") == 6,
            "vector sources " + combinedForce);
      button("caeLoads");
      button("caeEdit");
      check(fieldText("caeC1") == "120" && fieldText("caeC2") == "-20" &&
                fieldText("caeValue") == "30" &&
                fieldText("caeFirstNode") == "7",
            "component reload " + msg());
      wait(860);
      button("caeCancel");
      close();
      qInfo() << "E05C PASS node selection CF1 CF2 CF3 and CM3"
              << combinedForce;
      module(6);
      mark("建立瞬态热传导步，核对时间周期与执行器，不自动补建物理场");
      fresh("Steps", "Heating");
      select("caeProcedure", 4);
      next();
      input("caePeriod", "3");
      ok();
      button("caePreviewSteps");
      choose("caePreviewStep", "Heating");
      tabs("caePreviewTabs", 3);
      check(readPage(3).contains("type = Transient") &&
                readPage(3).contains("end_time = 3"),
            "heat step " + readPage(3));
      qInfo() << "R22 PASS thermal" << readPage(3);
      wait(820);
      button("caePreviewBack");
      button("caeSuppress");
      check(gen().errors.empty(),
            "suppressed Heating " + gen().errors.join(""));
      close();
    } else {
      mark("相互作用管理器，检查通用接触限制并创建面面接触");
      wait();
      auto opacity = viewer_->actor_->GetProperty()->GetOpacity();
      fresh("Interactions", "Pair");
      select("caeKind", 1);
      next();
      check(msg().contains("不支持"), "general contact");
      button("caeBack");
      select("caeKind", 0);
      next();
      mark("选择主面和从面，拒绝同面后重新指定");
      check(viewer_->actor_->GetProperty()->GetOpacity() < opacity,
            "interior visibility");
      choose("caePrimary", "Main");
      next();
      choose("caeSecondary", "Main");
      next();
      check(msg().contains("不同"), "same face");
      choose("caeSecondary", "Outer");
      next();
      tabs("caeContactTabs", 1);
      mark("搜索间隙，从 0.1 放宽至 0.25，定位相距 0.2 的从面");
      input("caeSearchDistance", "0.1");
      button("caeDetect");
      check(qobject_cast<QLabel *>(get("caeGap"))->text().contains("没有找到"),
            "gap lower");
      input("caeSearchDistance", "0.25");
      button("caeDetect");
      check(number("caeSecondary") == "Secondary",
            "detection " + qobject_cast<QLabel *>(get("caeGap"))->text());
      mark("交换主从面后复原，校验摩擦系数、罚刚度及切向容差");
      button("caeSwap");
      check(number("caePrimary") == "Secondary", "swap");
      button("caeSwap");
      tabs("caeContactTabs", 0);
      select("caeLaw", 1);
      select("caeFormulation", 1);
      input("caeFriction", "-0.1");
      ok();
      check(msg().contains("摩擦"), "negative friction");
      input("caeFriction", "0.28");
      input("caePenalty", "0");
      ok();
      check(msg().contains("罚刚度"), "penalty");
      input("caePenalty", "1e8");
      input("caeTolerance", "0.002");
      select("caeSliding", 1);
      ok();
      check(msg().contains("小滑移"), "sliding");
      select("caeSliding", 0);
      ok();
      auto out = gen();
      qInfo() << "R10 CONTACT" << out.interactions;
      check(out.interactions.contains("primary = Main") &&
                out.interactions.contains("secondary = Secondary") &&
                out.interactions.contains("penalty = 1e8") &&
                out.interactions.contains("friction_coefficient = 0.28") &&
                out.interactions.contains("tangential_tolerance = 0.002"),
            "contact " + out.interactions);
      mark("编辑接触，取消交换，再切换无摩擦并回读输入");
      button("caeEdit");
      button("caePickMain");
      wait();
      button("caePickSecond");
      wait();
      button("caeSwap");
      button("caeCancel");
      check(gen().interactions == out.interactions, "cancel");
      check(viewer_->actor_->GetProperty()->GetOpacity() == opacity,
            "restore opacity");
      button("caeEdit");
      select("caeLaw", 0);
      ok();
      check(!gen().interactions.contains("friction_coefficient") &&
                gen().interactions.contains("frictionless"),
            "frictionless");
      close();
      mark("小滑移仅保存定义，检查输入阻断，改回有限滑移");
      button("caeInteractions");
      button("caeEdit");
      select("caeSliding", 1);
      toggle("caeDefinition");
      ok();
      check(gen().errors.join("").contains("小滑移") &&
                gen().interactions.isEmpty(),
            "silent sliding fallback " + gen().interactions);
      button("caeEdit");
      check(number("caeSliding").contains("小滑移"), "small edit");
      select("caeSliding", 0);
      ok();
      check(gen().errors.empty() && gen().interactions.contains("Secondary"),
            "finite restore");
      close();
      mark("通用接触包含所有外表面，排除 Main 与 Outer，抑制后复核输入");
      fresh("Interactions", "Exterior");
      select("caeKind", 1);
      next();
      toggle("caeExclude");
      choose("caePrimary", "Main");
      choose("caeSecondary", "Outer");
      ok();
      check(gen().errors.join("").contains("Exterior") &&
                params("Interactions", 1)["exclude"].toBool(),
            "general guard " + gen().errors.join(""));
      button("caeEdit");
      check(number("caeSecondary") == "Outer", "excluded face");
      select("caeContactDomain", 1);
      button("caeCancel");
      check(params("Interactions", 1)["domain"] == "exterior", "cancel domain");
      button("caeSuppress");
      check(gen().errors.empty(), "suppress general");
      close();
      qInfo("R22 PASS small and general contact blocked, exclusion rollback");
      mark("约束管理器中检查未映射类型，创建绑定并指定位置容差");
      fresh("Constraints", "Bond");
      select("caeKind", 2);
      next();
      check(msg().contains("不支持"), "unsupported constraint");
      select("caeKind", 0);
      next();
      choose("caePrimary", "Main");
      next();
      choose("caeSecondary", "Secondary");
      next();
      select("caeToleranceMode", 1);
      input("caeTolerance", "0.21");
      ok();
      check(params("Constraints")["tolerance"] == "0.21" &&
                gen().errors.join("").contains("Bond"),
            "tie guard");
      auto notices = model_validator().validate(collect_model_entries());
      check(QJsonDocument::fromVariant(notices).toJson().contains("Bond"),
            "submission guard");
      bool linked = false;
      for (const auto &issue : notices) {
        auto m = issue.toMap();
        if (m["root"] == "Constraints" && m["object"] == "Bond" &&
            !m["object_id"].toString().isEmpty())
          linked = true;
      }
      check(linked, "missing constraint id");
      mark("同一从面再次绑定，提示原约束 Bond，取消后保留原件");
      button("caeNew");
      input("caeName", "Repeat");
      next();
      choose("caePrimary", "Outer");
      next();
      choose("caeSecondary", "Secondary");
      next();
      ok();
      check(msg().contains("重复") && msg().contains("Bond") &&
                child_count("Constraints") == 1,
            "duplicate guard " + msg());
      qInfo().noquote() << "R22 PASS duplicate" << msg();
      wait(920);
      button("caeCancel");
      mark("改选侧面 Side，识别与 Secondary 共用的两个从节点，取消并保留 Bond");
      button("caeNew");
      input("caeName", "Partial");
      next();
      choose("caePrimary", "Main");
      next();
      choose("caeSecondary", "Side");
      next();
      ok();
      check(msg().contains("共享 2") && msg().contains("Bond") &&
                child_count("Constraints") == 1,
            "partial overlap " + msg());
      qInfo() << "E05 PASS shared secondary" << msg();
      button("caeCancel");
      mark("抑制绑定解除阻断，先选内嵌线，再指定实体宿主");
      button("caeSuppress");
      check(gen().errors.empty(), "suppress");
      button("caeNew");
      input("caeName", "SteelBar");
      select("caeKind", 1);
      next();
      choose("caeSecondary", "Outside");
      next();
      choose("caePrimary", "Host");
      next();
      mark("定位两个宿主外节点，拦截超差内嵌区域");
      tabs("caeContactTabs", 1);
      button("caeDetect");
      check(qobject_cast<QLabel *>(get("caeGap"))->text().contains("宿主外"),
            "outside " + qobject_cast<QLabel *>(get("caeGap"))->text());
      ok();
      check(msg().contains("节点 19") && msg().contains("节点 20") &&
                msg().contains("宿主外") && child_count("Constraints") == 1,
            "outside save " + msg());
      qInfo().noquote() << "R22 PASS outside" << msg().simplified();
      mark("指定绝对容差和比例，使用较小容差，检查权重舍入范围");
      tabs("caeContactTabs", 0);
      select("caeToleranceMode", 1);
      input("caeTolerance", "0.2");
      input("caeFraction", "0.03");
      input("caeRoundoff", "1");
      ok();
      check(msg().contains("权重"), "roundoff");
      input("caeRoundoff", "1e-6");
      ok();
      check(msg().contains("容差 0.2"), "absolute bound " + msg());
      mark("重选宿主内的钢筋 Rebar，检查通过后保存");
      choose("caeSecondary", "Rebar");
      button("caeDetect");
      check(
          qobject_cast<QLabel *>(get("caeGap"))->text().contains("宿主容差内"),
          "inside");
      check(msg() == qobject_cast<QLabel *>(get("caeGap"))->text() &&
                !msg().contains("宿主外"),
            "stale host warning " + msg());
      wait(840);
      ok();
      check(gen().errors.join("").contains("SteelBar"), "embedded guard");
      close();
      mark("重开模型，核对约束引用与阻断，抑制后复查接触输入");
      reopen();
      module(7);
      button("caeConstraints");
      check(text(1, 2) == "Host" && text(1, 3) == "Rebar" &&
                gen().errors.join("").contains("SteelBar"),
            "reopen constraints " + gen().errors.join(""));
      check(params("Constraints", 1)["fraction"] == "0.03" &&
                params("Constraints", 1)["tolerance"] == "0.2" &&
                params("Interactions", 1)["exclude"].toBool(),
            "contact reopen");
      qInfo("R22 PASS embedded Rebar Host tolerance 0.2 fraction 0.03, general "
            "exclusion reopened");
      button("caeSuppress");
      check(gen().errors.empty() && gen().interactions.contains("Secondary"),
            "reopen projection");
      close();
    }
    mark("启动独立 MCP 进程，核对工具、会话、对象和版本");
    QString reason;
    check(!action_mcp_bridge_->isChecked() && start_mcp_bridge(0, &reason),
          "bridge " + reason);
    const auto stop = qScopeGuard([&] { stop_mcp_bridge(); });
    button("caeExchange");
    checkBridge();
    close();
    if (scenario == 6) {
      testMcpEdits();
    }
    qInfo("cae_ui_r10_%s PASS", qPrintable(stage));
    return;
  }
  if (scenario == 0) {
    mark("创建分析步，核对周期与增量");
    button("caeSteps");
    button("caeNew");
    input("caeName", "Loading");
    button("caeContinue");
    button("caeOK");
    check(text(1, 0) == "Loading", "step");
    button("caeClose");
    mark("选择体区域并指定载荷大小");
    module(8);
    button("caeLoads");
    button("caeNew");
    button("caeContinue");
    button("caeContinue");
    input("caeValue", "12");
    button("caeOK");
    check(text(0, 3) == "已创建", "load");
    button("caeClose");
    button("caeBC");
    button("caeNew");
    select("caeStep", 0);
    button("caeContinue");
    button("caeContinue");
    button("caeOK");
    check(text(0, 3) == "已传递", "BC propagation");
    button("caeClose");
    mark("指定场输出频率和反力历史区域");
    module(6);
    button("caefield");
    button("caeNew");
    button("caeContinue");
    input("caeValue", "0.25");
    button("caeOK");
    button("caeClose");
    button("caehistory");
    button("caeNew");
    button("caeContinue");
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
    button("caeActivate");
    check(text(0, 4) == "已传递", "activation");
    button("caeEdit");
    input("caeValue", "24");
    button("caeOK");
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
    button("caeContinue");
    button("caeContinue");
    select("caeSecondary", 0);
    button("caeContinue");
    check(qobject_cast<QLabel *>(get("caeMessage"))->text().contains("不同"),
          "duplicate");
    select("caeSecondary", 1);
    button("caeContinue");
    button("caeSwap");
    button("caeOK");
    check(params("Interactions")["primary"] == "right", "swap");
    button("caeEdit");
    button("caeSwap");
    wait();
    select("caeLaw", 0);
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
    button("caeContinue");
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
    auto plate = dir + "/Plate.brep";
    check(BRepTools::Write(BRepPrimAPI_MakeBox(20, 10, 4).Shape(),
                           QFile::encodeName(plate).constData()),
          "same part");
    check(add_child_item(find_root_item("Parts"), "Plate", "Parts",
                         {{"type", "Part"}, {"brep", plate}}),
          "plate");
    check(add_child_item(find_root_item("Sections"), "Web", "Sections",
                         {{"type", "SolidSection"}, {"material", "Steel"}}),
          "section");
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
      button("caeMonitorJob");
      auto t = qobject_cast<QTabWidget *>(get("caeMonitor"));
      for (int j : {1, 2})
        click(t->tabBar(), t->tabBar()->tabRect(j).center());
      button("caeResults");
      wait(1200);
      check(viewer_->current_file() == params("Jobs", i)["exodus"].toString(),
            "result source");
      check(!viewer_->findChild<QWidget *>("viewerArrays") &&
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
                qobject_cast<QLabel *>(get("caeViewportTitle"))
                    ->text()
                    .endsWith(name),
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
    mark("垂直平铺同名 Plate，标题栏切换模型，核对树、网格和会话");
    module(9);
    button("viewportTile");
    auto activeTitle = get("caeViewportTitle"), peerTitle = get("caePeerTitle");
    auto checkPane = [&](VtkViewer *view) {
      check(view && view->actor_ && view->renderer_->HasViewProp(view->actor_),
            "pane renderer missing mesh actor");
      auto center = view->actor_->GetCenter();
      auto renderer = view->renderer_;
      renderer->SetWorldPoint(center[0], center[1], center[2], 1);
      renderer->WorldToDisplay();
      auto point = renderer->GetDisplayPoint();
      auto size = renderer->GetSize();
      check(point[0] > 0 && point[0] < size[0] && point[1] > 0 && point[1] < size[1],
            "mesh center outside viewport");
    };
    auto checkPair = [&] {
      checkPane(viewer_);
      checkPane(findChild<VtkViewer *>("caePeerViewer"));
    };
    checkPair();
    mark("打开联动视口管理器，取消后保持两个视角独立");
    auto triggerView = [&](QString key) {
      auto action = findChild<QAction *>(key);
      check(action && action->isEnabled(), "view action " + key);
      action->trigger();
      wait(360);
    };
    auto peerView = findChild<VtkViewer *>("caePeerViewer");
    auto cameraOf = [](VtkViewer *view) {
      return view->renderer_->GetActiveCamera();
    };
    auto angle = [&](VtkViewer *view) {
      auto c = cameraOf(view);
      return QVector3D(c->GetDirectionOfProjection()[0],
                       c->GetDirectionOfProjection()[1],
                       c->GetDirectionOfProjection()[2]);
    };
    auto toggleOption = [&](QString key) {
      auto b = qobject_cast<QAbstractButton *>(get(key));
      check(b && b->isEnabled(), "missing toggle " + key);
      bool old = b->isChecked();
      click(b, QPoint(9, b->height() / 2));
      check(old != b->isChecked(), "toggle " + key);
    };
    auto originalPose = angle(peerView);
    auto link = findChild<QAction *>("linkViewports");
    auto bar = findChild<QToolBar *>("caeViewsBar");
    check(link && !link->isChecked() && bar, "default view actions");
    auto menu = findChild<QMenu *>("toolbarVisibilityMenu");
    check(menu && menu->actions().contains(bar->toggleViewAction()),
          "views toolbar entry");
    if (!bar->isVisible())
      bar->toggleViewAction()->trigger();
    wait();
    check(bar->isVisible(), "visible views toolbar");
    triggerView("linkManager");
    toggleOption("linkEnabled");
    button("linkCancel");
    viewer_->orbit_camera(18, 5);
    wait();
    check(!link->isChecked() &&
              (originalPose - angle(peerView)).length() < 1e-5,
          "cancel link");
    // Linking preserves initial offsets. For this equal-pose comparison,
    // explicitly align the two views after the independent orbit above.
    check((angle(viewer_) - angle(peerView)).length() > 1e-3, "independent orbit");
    for (auto target : {activeTitle, peerTitle}) {
      triggerView("customView6");
      click(target, target->rect().center());
    }
    // Auto-fit can choose different scales for the two viewport widths.
    cameraOf(peerView)->SetParallelScale(cameraOf(viewer_)->GetParallelScale());
    check((angle(viewer_) - angle(peerView)).length() < 1e-5, "equal start views");
    mark("全选联动选项，旋转并缩放，核对两份模型的相机");
    triggerView("linkManager");
    toggleOption("linkEnabled");
    button("linkNone");
    check(!qobject_cast<QCheckBox *>(get("linkCamera"))->isChecked(),
          "link none");
    button("linkAll");
    button("linkOK");
    viewer_->orbit_camera(12, 6, 1.12);
    wait(460);
    qInfo("R26 camera link=%d angle delta=%g parallel scale=%g/%g",
          int(link->isChecked()), (angle(viewer_) - angle(peerView)).length(),
          cameraOf(viewer_)->GetParallelScale(), cameraOf(peerView)->GetParallelScale());
    check(link->isChecked() &&
              (angle(viewer_) - angle(peerView)).length() < 1e-5 &&
              qAbs(cameraOf(peerView)->GetParallelScale() -
                   cameraOf(viewer_)->GetParallelScale()) < 1e-6,
          "camera linked");
    mark("保存视图到用户 1，指定第二视口，保留当前缩放和位置");
    triggerView("saveView");
    click(peerTitle, peerTitle->rect().center());
    auto list = qobject_cast<QListWidget *>(get("viewNames"));
    check(list->count() == 11 && list->currentRow() == 7, "views list");
    toggleOption("saveCurrent");
    button("saveViewOK");
    auto savedPose = angle(peerView);
    mark("从视图工具栏应用顶视图，再用用户 1 恢复两窗视角");
    auto applyView = [&](int index, QLabel *target) {
      triggerView("customView" + QString::number(index));
      click(target, target->rect().center());
    };
    applyView(2, qobject_cast<QLabel *>(activeTitle));
    check((angle(peerView) - QVector3D(0, -1, 0)).length() < 1e-5, "top");
    applyView(7, qobject_cast<QLabel *>(peerTitle));
    check((savedPose - angle(viewer_)).length() < 1e-5, "user view");
    mark("用户 2 仅保存朝向，放大后按当前对象重新适配");
    triggerView("saveView");
    click(activeTitle, activeTitle->rect().center());
    qobject_cast<QListWidget *>(get("viewNames"))->setCurrentRow(8);
    button("saveViewOK");
    viewer_->orbit_camera(15, 0, 1.6);
    wait();
    applyView(8, qobject_cast<QLabel *>(activeTitle));
    check((savedPose - angle(viewer_)).length() < 1e-5, "auto fit orientation");
    checkPair();
    mark("排除视口 2，独立应用等轴视图，Esc 放弃下一次视口选择");
    triggerView("linkManager");
    toggleOption("linkSecond");
    button("linkOK");
    applyView(6, qobject_cast<QLabel *>(activeTitle));
    check((savedPose - angle(peerView)).length() < 1e-5, "independent");
    triggerView("customView0");
    QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(this, &esc);
    check(!get("caePeerTitle")->isHidden() &&
              findChild<QSplitter *>("caeCanvas")->cursor().shape() !=
                  Qt::CrossCursor,
          "cancel view pick");
    triggerView("linkManager");
    toggleOption("linkSecond");
    button("linkOK");
    triggerView("linkViewports");
    bar->hide();
    viewer_->apply_stage_view(0);
    peerView->apply_stage_view(0);
    wait();
    checkPair();
    qInfo("R26 PASS manager cancel link camera save restore exclude escape");
    auto activateOther = [&] {
      auto old = scope();
      click(peerTitle, peerTitle->rect().center());
      checkPair();
      check(native_model_rpc("cae_model_read", old)["code"] ==
                "SESSION_MISMATCH",
            "old session after pane");
      check(combo->currentText() == active_model_name_ &&
                activeTitle->property("model").toString() ==
                    active_model_name_ &&
                part_tree_->topLevelItem(0)->childCount() == 2 &&
                find_root_item("Parts")->child(0)->text(0) == "Plate",
            "pane context");
    };
    check(peerTitle->property("model") == "Model-A" &&
              peerTitle->property("source") == firstMesh &&
              activeTitle->property("source") == secondMesh,
          "pair sources " + peerTitle->property("source").toString() + " / " +
              firstMesh + " | " + activeTitle->property("source").toString() +
              " / " + secondMesh);
    activateOther();
    check(active_model_name_ == "Model-A" &&
              viewer_->current_file() == firstMesh,
          "pane A");
    activateOther();
    check(active_model_name_ == "Model-B" &&
              viewer_->current_file() == secondMesh,
          "pane B");
    mark("模型属性校验物理常数，录入副本说明，MCP 回读");
    button("caeModels");
    button("modelAttributes");
    qobject_cast<QPlainTextEdit *>(get("modelDescription"))
        ->setPlainText("Plate · 低模量工况");
    input("gas_constant", "-1");
    button("caeOK");
    check(model_attributes_.isEmpty() && get("caeMessage"), "invalid constant");
    input("gas_constant", "8.314");
    button("caeOK");
    button("caeClose");
    check(native_model_rpc("cae_session_get", {})["model_attributes"]
                  .toObject()["gas_constant"]
                  .toDouble() == 8.314,
          "attribute MCP");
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
    mark("在两个视口间切换，核对同名材料分别为 210 与 70 GPa");
    activateOther();
    check(params("Materials")["youngs_modulus"].toDouble() == 2.1e11 &&
              model_attributes_.isEmpty(),
          "pane source material");
    activateOther();
    check(params("Materials")["youngs_modulus"].toDouble() == 7e10 &&
              model_attributes_["description"] == "Plate · 低模量工况",
          "pane edited material");
    mark("水平平铺再切回垂直，保存双视口布局并重开");
    findChild<QAction *>("tileHorizontally")->trigger();
    wait();
    check(findChild<QSplitter *>("caeCanvas")->orientation() == Qt::Vertical,
          "tile horizontal");
    findChild<QAction *>("tileVertically")->trigger();
    wait();
    check(save_project(original) && load_project(original), "reopen split");
    wait();
    check(get("caePeerTitle")->property("model") == "Model-A" &&
              activeTitle->property("model") == "Model-B" &&
              model_attributes_["description"] == "Plate · 低模量工况" &&
              module_tabs_->currentIndex() == 2,
          "restore pair");
    choose("Model-A");
    check(peerTitle->property("model") == "Model-B" &&
              activeTitle->property("model") == "Model-A",
          "switch via context");
    choose("Model-B");
    button("viewportTile");
    check(!peerTitle->isVisible(), "maximize");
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
                !viewer_->findChild<QWidget *>("viewerArrays"),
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
    auto displacement = qobject_cast<QComboBox *>(get("caseField"))->findText("ux_right");
    check(displacement >= 0, "missing common displacement field");
    select("caseField", displacement);
    input("caseUnit", "m");
    input("caseUnitB", "m");
    button("compareNow");
    wait(1500);
    check(table()->rowCount() == 2 &&
              std::abs(text(1, 3).toDouble() + .0002) < 1e-10,
          "comparison");
    button("caeClose");
    mark("从副本选择 Web 截面，提示材料依赖并拦截同名覆盖");
    button("caeModels");
    button("copyObjects");
    auto srcModel = qobject_cast<QComboBox *>(get("copyFrom"));
    select("copyFrom", srcModel->findText("Model-B"));
    auto copyTree = qobject_cast<QTreeWidget *>(get("copyTree"));
    auto section =
        copyTree->findItems("Web", Qt::MatchRecursive | Qt::MatchExactly);
    check(section.size() == 1, "copy source");
    section[0]->parent()->setExpanded(true);
    section[0]->setCheckState(0, Qt::Checked);
    wait();
    check(
        !get("copyObjectsOK")->isEnabled() &&
            qobject_cast<QLabel *>(get("caeMessage"))->text().contains("Steel"),
        "conflict");
    mark("添加前缀，一次复制截面和材料，核对引用与独立 ID");
    input("copyPrefix", "B_");
    button("copyObjectsOK");
    check(find_root_item("Sections")->childCount() == 2 &&
              params("Sections", 1)["material"] == "B_Steel" &&
              params("Materials", 1)["youngs_modulus"].toDouble() == 7e10 &&
              params("Materials")["youngs_modulus"].toDouble() == 2.1e11,
          "dependency copy");
    check(find_root_item("Materials")
                  ->child(0)
                  ->data(0, PropertyEditor::kObjectIdRole) !=
              find_root_item("Materials")
                  ->child(1)
                  ->data(0, PropertyEditor::kObjectIdRole),
          "copy ID");
    mark("双视口另存为独立工程，重开后核对目标和来源");
    button("viewportTile");
    auto another = dir + "/View-Copy.gmp.yaml";
    check(save_project(another) && load_project(another), "save as pair");
    wait();
    check(get("caePeerTitle")->property("model") == "Model-B" &&
              params("Sections", 1)["material"] == "B_Steel",
          "save as context");
    button("viewportTile");
    mcp();
    mark("反向复制 Plate 到非当前模型，检查几何文件独立");
    button("caeModels");
    button("copyObjects");
    copyTree = qobject_cast<QTreeWidget *>(get("copyTree"));
    auto partCopy =
        copyTree->findItems("Plate", Qt::MatchRecursive | Qt::MatchExactly);
    check(partCopy.size() == 1, "copy part source");
    partCopy[0]->parent()->setExpanded(true);
    partCopy[0]->setCheckState(0, Qt::Checked);
    input("copyPrefix", "Trial_");
    button("copyObjectsOK");
    QString copiedFile;
    for (const auto &e : inactive_models_.constFind("Model-B")->model_entries)
      if (e.kind == "Parts" && e.name == "Trial_Plate")
        copiedFile = e.params.value("brep").toString();
    check(QFileInfo(copiedFile).isFile() &&
              copiedFile != params("Parts")["brep"].toString() &&
              find_root_item("Parts")->childCount() == 1,
          "detached part");
    check(load_project(original), "return to original database");
    choose("Model-A");
    check(find_root_item("Materials")->childCount() == 1,
          "save as changed source");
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
    mark("列出两个 Beam 候选，定位第二项后取消，不允许自动关联");
    auto repair = [&] {
      button("caeModels");
      button("repairReferences");
      auto target = qobject_cast<QComboBox *>(get("referenceTarget"));
      check(target->count() == 2 && target->currentIndex() == -1 &&
                !get("referenceBind")->isEnabled(),
            "automatic rebind");
      select("referenceTarget", 1);
      button("referenceLocate");
      check(model_tree_->currentItem() == find_root_item("Parts")->child(1),
            "locate candidate");
    };
    repair();
    button("caeCancel");
    verifyOwners();
    mark("人工重绑并重开，核对特征 ID 和唯一引用保持不变");
    repair();
    auto owner = find_root_item("Parts")->child(1)->text(0);
    button("referenceBind");
    check(save_project(saved) && load_project(saved) &&
              params("Features")["part"] == owner &&
              !params("Features").contains("unresolved_part") &&
              params("Features", 1)["part"] == "Plate" &&
              find_root_item("Features")
                      ->child(0)
                      ->data(0, PropertyEditor::kObjectIdRole) == stable,
          "rebind persisted");
    refresh_part_tree();
    part_tree_->expandAll();
    wait(1100);
    qInfo("R15 PASS tile attributes copy dependency save-as manual-rebind");
    qInfo("cae_p2a_models PASS models=2 E=210/70 jobs=2/0 delta=-0.0002 "
          "modules=9 MCP=3 stale=reject legacy=ok");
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
