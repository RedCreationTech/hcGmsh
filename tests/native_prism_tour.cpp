#include "UiTourRecording.h"
#include "gmp/FloatingPropertyForm.h"
#include "gmp/MainWindow.h"
#include "gmp/McpBridgeServer.h"
#include "gmp/ModelTreeAdapter.h"
#include "gmp/MoosePanel.h"
#include "gmp/PropertyEditor.h"
#include "gmp/SketchDocument.h"
#include "gmp/VtkViewer.h"
#include <QAbstractButton>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QMouseEvent>
#include <QMessageBox>
#include <QMenu>
#include <QDoubleSpinBox>
#ifdef GMP_ENABLE_VTK_VIEWER
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkScalarBarActor.h>
#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkMath.h>
#include <array>
#include <vtkCell.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkPropCollection.h>
#include <vtkActorCollection.h>
#include <vtkRendererCollection.h>
#endif
#include <QLabel>
#include <QStatusBar>
#include <QTabWidget>

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QTreeWidget>
#include <stdexcept>
#ifdef GMP_ENABLE_GMSH_GUI
#include <BRepAdaptor_Surface.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <TopoDS.hxx>
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <BRep_Builder.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Shape.hxx>
#include <cmath>
#endif

namespace gmp {

void MainWindow::run_native_prism_contract(NativeTour mode) {
  const bool splitShell = mode == NativeTour::ShellSplit;
  const bool hybrid = splitShell || mode == NativeTour::HybridRevolution;
  const bool faceTurn = hybrid || mode == NativeTour::FaceRevolution;
  const bool shell = mode == NativeTour::ShellRevolution;
  const bool nested = mode == NativeTour::NestedRevolution;
  const bool linkedViews = mode == NativeTour::LinkedViews;
  const bool oblique = linkedViews || mode == NativeTour::ObliquePreview;
  const bool directions = mode == NativeTour::RevolutionPreview;
  const bool lineage = mode == NativeTour::CellHistory;
  const bool branches = mode == NativeTour::SharedFailures;
  const bool desktop = branches || mode == NativeTour::SharedEditor;
  const bool sketch = mode != NativeTour::Prism;
  auto check = [](bool ok, const QString& error) {
    if (!ok) throw std::runtime_error(error.toStdString());
  };
  auto flush = [] {
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    qApp->processEvents();
  };
  action_new_->trigger();
  project_path_ =
      QDir(qEnvironmentVariable("GMP_SCREENSHOT_DIR"))
          .filePath(sketch ? "hello.gmp.yaml" : "M2 prism.gmp.yaml");
  check(save_project(project_path_), "Save empty project failed");
  McpBridgeServer bridge;
  bridge.set_handler([this](const QString& method, const QJsonObject& params) {
    return handle_mcp_bridge_rpc(method, params);
  });
  const QString token = core::ObjectId::generate().toString();
  bridge.set_auth_token(token);
  check(bridge.start(0), "Cannot start isolated bridge");
  QProcess server;
  auto env = QProcessEnvironment::systemEnvironment();
  env.insert("GMP_MCP_BRIDGE_TOKEN", token);
  if (sketch) {
    env.insert("GMP_GMSH_EXECUTABLE", project_path_ + ".missing");
    env.insert("PATH", QCoreApplication::applicationDirPath());
  }
  server.setProcessEnvironment(env);
  server.start(QCoreApplication::applicationDirPath() + "/gmp_mcp",
               {"--gui-bridge", QString("http://127.0.0.1:%1").arg(bridge.port())});
  check(server.waitForStarted(), "Could not start gmp_mcp");
  int sequence = 0;
  auto rpc = [&](QString method, QJsonObject params) {
    QJsonObject request{{"id", ++sequence}, {"jsonrpc", "2.0"}, {"method", method}, {"params", params}};
    server.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + "\n");
    QElapsedTimer time;
    time.start();
    const bool rebuild = faceTurn || shell || nested || oblique || directions || lineage || desktop || mode == NativeTour::ProfileForms || mode == NativeTour::Pitch;
    const int deadline = rebuild ? 125000 : 30000;
    while (!server.canReadLine() && time.elapsed() < deadline && server.state() == QProcess::Running)
      qApp->processEvents(QEventLoop::AllEvents, 10);
    auto response = QJsonDocument::fromJson(server.readLine()).object();
    check(response["id"] == sequence && response.contains("result"), "stdio RPC failed: " + method);
    return response["result"].toObject();
  };
  rpc("initialize", {{"protocolVersion", "2024-11-05"}});
  auto tools = rpc("tools/list", {})["tools"].toArray();
  check(tools.size() == 54, "Stale gmp_mcp binary");
  auto call = [&](QString name, QJsonObject args, QString expected = {}) {
    auto result = rpc("tools/call", {{"name", name}, {"arguments", args}});
    const auto raw = result["content"].toArray().first().toObject()["text"].toString();
    auto data = QJsonDocument::fromJson(raw.toUtf8()).object();
    check(expected.isEmpty() ? data["ok"].toBool() : data["code"] == expected, name + ": " + raw);
    return data;
  };
  allow_model_writes_->setChecked(true);
  const bool filming = qEnvironmentVariableIsSet("GMP_PART_RECORD");
  const QString clip = qEnvironmentVariable("GMP_SCREENSHOT_DIR") +
                       (splitShell ? "/slots" : hybrid ? "/hybrid" : faceTurn ? "/face" : shell ? "/shell" : nested ? "/nested" : linkedViews ? "/linked" : oblique ? "/oblique" : directions ? "/directions" : mode == NativeTour::Pitch ? "/pitch" : mode == NativeTour::Construction ? "/guides" : mode == NativeTour::SketchAxis ? "/axis" : lineage ? "/lineage" : branches ? "/branches" : desktop ? "/handoff" : mode == NativeTour::ProfileForms ? "/forms" : mode == NativeTour::MultiCell ? "/cells" : mode == NativeTour::Machining ? "/machine" : mode == NativeTour::SketchKeep ? "/keep" : mode == NativeTour::SketchRebuild ? "/rebuild" : mode == NativeTour::SketchEdit ? "/edit" : sketch ? "/sketch" : "/native");
  QTimer recorder;
  QPoint pointer(-30, -30);
  QElapsedTimer clock;
  if (filming) recordTourWindow(this, recorder, clock, pointer, clip);
  auto hold = [&](int ms = 2400) {
    if (!filming) return;
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
  };
  auto mark = [&](const QString& text) {
    if (!filming) return;
    QFile out(clip + "/steps.txt");
    check(out.open(QIODevice::Append), "step file");
    QTextStream(&out) << clock.elapsed() << " " << text << "\n";
    qInfo().noquote() << text;
  };
  if (!sketch)
    mark("01  cae_session_get    "
         "启动独立客户端，核对工程、版本、权限和十五项原生能力");
  auto state = call("cae_session_get", {});
  check(state["capabilities"].toArray().size() == 15 &&
            state["write_enabled"].toBool(),
        "Missing M2 tools");
  QJsonObject scope{{"project_uuid", state["project_uuid"]}, {"session_id", state["session_id"]}};
  auto write = [&](QString tool, QJsonObject extra, QString expected = {}) {
    for (const auto& key : scope.keys()) extra.insert(key, scope.value(key));
    extra.insert("expected_revision", call("cae_session_get", {})["model_revision"]);
    extra.insert("request_id", QString::number(sequence));
    return call(tool, extra, expected);
  };
  if (sketch) {
    auto step = [&](const QString &title) {
      mark(title);
      statusBar()->showMessage(title);
      flush();
      hold(3300);
    };
    const QString draw = "cae_sketch_draw", extrude = "cae_part_extrude";
    for (auto name : {draw, extrude}) {
      check(state["capabilities"].toArray().contains(name),
            "missing native capability " + name);
      bool found = false;
      for (auto tool : tools)
        if (tool.toObject()["name"] == name)
          found = true;
      check(found, "missing MCP tool " + name);
    }
    if (shell || nested || oblique || directions || mode == NativeTour::Pitch) {
      QFile file(shell ? ":/examples/mcp/shell.json" : nested ? ":/examples/mcp/nested.json" : oblique ? ":/examples/mcp/oblique.json" : ":/examples/mcp/pitch.json");
      check(file.open(QIODevice::ReadOnly), "missing pitch inputs");
      const auto data = QJsonDocument::fromJson(file.readAll()).object();
      const QString turn = "cae_part_revolve";
      auto read = [&](QString id) {
        auto args = scope;
        args["object_id"] = id;
        auto rows = call("cae_model_read", args)["objects"].toArray();
        check(rows.size() == 1 && rows.first().toObject()["object_id"] == id, "lost " + id);
        return rows.first().toObject()["params"].toObject();
      };
      auto verify = [&](QJsonObject receipt, double angle, double travel, bool normal, double radius) {
        const auto part = read(receipt["part_id"].toString());
        const auto feature = read(receipt["feature_id"].toString());
        check(feature["distance"] == angle && feature["pitch"] == 12 &&
                  feature["flip_pitch"].toBool() == (travel < 0) &&
                  feature["normal_to_path"].toBool() == normal &&
                  part["brep"] == feature["brep"], "lost revolution parameters");
#ifdef GMP_ENABLE_GMSH_GUI
        BRep_Builder builder;
        TopoDS_Shape body;
        check(BRepTools::Read(body, part["brep"].toString().toUtf8().constData(), builder),
              "missing helical BREP");
        const double pi = std::acos(-1.), theta = pi * angle / 180.;
        const double length = std::hypot(radius * theta, normal ? travel : 0.);
        GProp_GProps props;
        BRepGProp::VolumeProperties(body, props, 1.e-8);
        const double volume = 4 * pi * length;
        qInfo("%s BREP angle %g axial %g normal %d volume %.9f expected %.9f",
              directions ? "E07AQ" : "E07AP",
              angle, travel, int(normal), props.Mass(), volume);
        check(std::abs(props.Mass() - volume) < volume * 1.e-5, "helical volume mismatch");
        const gp_Pnt end(radius * std::cos(theta), travel, -radius * std::sin(theta));
        int startCaps = 0, endCaps = 0;
        for (TopExp_Explorer it(body, TopAbs_FACE); it.More(); it.Next()) {
          BRepAdaptor_Surface s(TopoDS::Face(it.Current()));
          if (s.GetType() != GeomAbs_Plane) continue;
          GProp_GProps cap;
          BRepGProp::SurfaceProperties(it.Current(), cap);
          const auto center = cap.CentreOfMass();
          if (center.Distance(gp_Pnt(radius, 0, 0)) < 1.e-5) ++startCaps;
          if (center.Distance(end) < 1.e-5) ++endCaps;
          const auto n = s.Plane().Axis().Direction();
          const double a = center.Distance(end) < 1.e-5 ? theta : 0.;
          gp_Dir tangent(-radius*theta*std::sin(a), normal ? travel : 0., -radius*theta*std::cos(a));
          check(std::abs(n.Dot(tangent)) > 1. - 1.e-7, "wrong end plane orientation");
        }
        check(startCaps == 1 && endCaps == 1, "wrong end positions");
        qInfo("%s PASS %.0f deg, travel %g, normal %d, radius %g, two caps, volume %.7f",
              directions ? "E07AQ" : "E07AP",
              angle, travel, int(normal), radius, props.Mass());
#endif
      };
      // The first VTK render can process events before QDialog::exec().
      // Wait for the modal form rather than assuming a fixed launch time.
      QTimer modalGate;
      auto onRevolutionDialog = [&](auto action) {
        modalGate.disconnect();
        const int parentLevel = QThread::currentThread()->loopLevel();
        connect(&modalGate, &QTimer::timeout, this, [&, action, parentLevel] {
          // macOS may process timers while showing the native window, before
          // exec() starts its nested event loop. A click then would be lost.
          if (QThread::currentThread()->loopLevel() <= parentLevel) return;
          auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
          if (!dialog || !dialog->isVisible()) return;
          modalGate.stop();
          action(dialog);
        });
        modalGate.start(110);
      };
      if (shell) {
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
        mark("在当前工程绘制开放槽形截面和竖直构造线");
        const auto profile = write(draw, data["profile"].toObject());
        const auto sid = profile["sketch_id"].toString();
        check(profile["closed_loops"] == 0 && profile["open_or_branch_points"] == 2, "open U section");
        viewer_->set_sketch_size(40);
        hold(3400);
        auto args = data["body"].toObject();
        args["sketch_id"] = sid;
        auto revision = [&] { return call("cae_session_get",{}).value("model_revision"); };
        const auto before = revision();
        auto invalid = args;
        invalid.remove("shape");
        write(turn, invalid, "REVOLUTION_FAILED");
        invalid["shape"] = "Plate";
        write(turn, invalid, "INVALID_FIELD");
        invalid = args;
        invalid["pitch"] = 3;
        write(turn, invalid, "REVOLUTION_FAILED");
        check(before == revision(), "bad shell altered project");
        mark("选择壳，旋转四百五十度，每圈前进十六毫米");
        const auto result = write(turn, args);
        check(result["shape"] == "Shell" && result["axial_travel"] == 20, "shell receipt");
        const auto fid = result["feature_id"].toString(), pid = result["part_id"].toString();
        const auto groups = read(pid)["region_groups"].toString();
        check(groups.simplified().split(' ').size()==3, "expected three surface groups");
        hold(3400);
        const double pi = std::acos(-1.);
        auto inspect = [&](bool flipped, double tip) {
          const auto part = read(pid), feature = read(fid);
          const double angle = flipped ? -450. : 450.;
          check(part["base_shape"] == "Shell" && part["region_dim"] == 2 &&
                part["gmsh_volume_tags"].toArray().isEmpty() && part["region_groups"] == groups &&
                part["brep"] == feature["brep"] && feature["distance"] == angle &&
                feature["normal_to_path"].toBool() == flipped && feature["flip_pitch"].toBool() == flipped,
                "shell parameters or groups lost");
          BRep_Builder builder;
          TopoDS_Shape body;
          check(BRepTools::Read(body, feature["brep"].toString().toUtf8().constData(), builder) &&
                !TopExp_Explorer(body,TopAbs_SOLID).More(), "expected uncapped BREP");
          int faces = 0;
          for (TopExp_Explorer it(body,TopAbs_FACE); it.More(); it.Next()) ++faces;
          check(faces == 3, "wrong face count");
          // Length centroid of three segments, including the extended lower lip.
          const double cx = ((13.-tip)*(13.+tip)/2. + 4.*13. + 4.*11.)/(21.-tip);
          const double cy = 2.*(tip-9.)/(21.-tip);
          const double beta = flipped ? std::atan2(16., 2*pi*cx) : 0.;
          for (int k=0; k<4; ++k) {
            const double x = !k ? tip : k==3 ? 9. : 13., y = k<2 ? -2. : 2.;
            const double z = (y-cy)*std::sin(beta);
            for (int end=0; end<=1; ++end) {
              const double a = angle*pi/180.*end;
              gp_Pnt expected(x*std::cos(a)+z*std::sin(a),
                              cy+(y-cy)*std::cos(beta)+(flipped ? -20. : 20.)*end,
                              -x*std::sin(a)+z*std::cos(a));
              bool found = false;
              for (TopExp_Explorer it(body,TopAbs_VERTEX); it.More(); it.Next())
                found |= BRep_Tool::Pnt(TopoDS::Vertex(it.Current())).Distance(expected)<1.e-5;
              check(found, "shell end point mismatch");
            }
          }
          qInfo("E07AU PASS angle %g travel %d tip %g, 8 vertices, 3 surface groups, no caps or solids",
                angle, flipped ? -20 : 20, tip);
        };
        mark("转动视图，检查三片壳面和两端开口");
        viewer_->orbit_camera(28,25,1.08);
        inspect(false,9.);
        hold(3500);
        auto edit = [&](bool accept) {
          bool valid = false;
          onRevolutionDialog([&](QDialog *box) {
            auto normal = box->findChild<QCheckBox *>("normalToPath");
            auto translate = box->findChild<QCheckBox *>("includeTranslation");
            auto flip = box->findChild<QToolButton *>("flipPitch");
            auto turnButton = box->findChild<QToolButton *>("featureFlip");
            auto buttons = box->findChild<QDialogButtonBox *>();
            if (!normal || !translate || !flip || !turnButton || !buttons) { box->reject(); return; }
            auto click = [&](QAbstractButton *button) {
              pointer = mapFromGlobal(button->mapToGlobal(button->rect().center()));
              hold(200);
              button->click();
            };
            if (accept) {
              mark("编辑旋转特征，开放截面只显示轮廓线");
              valid = translate->isChecked() && !normal->isChecked();
              hold(3400);
              mark("关闭平移，超过一圈时禁止确定");
              click(translate);
              valid &= !normal->isEnabled() && !buttons->button(QDialogButtonBox::Ok)->isEnabled();
              hold(3350);
              mark("恢复平移，勾选沿路径法向扫掠草图");
              click(translate);
              click(normal);
              valid &= normal->isChecked() && buttons->button(QDialogButtonBox::Ok)->isEnabled();
              hold(3300);
              mark("反转旋转方向，保持轴向前进二十毫米");
              click(turnButton);
              valid &= turnButton->isChecked() && !flip->isChecked();
              hold(3350);
              mark("反转螺距方向，核对倾转截面和两根箭头");
              click(flip);
              bool tilt = false;
              auto actors = viewer_->renderer_->GetActors();
              actors->InitTraversal();
              while (auto actor = actors->GetNextActor()) {
                auto mapper = vtkPolyDataMapper::SafeDownCast(actor->GetMapper());
                auto poly = mapper && actor->GetVisibility() ? mapper->GetInput() : nullptr;
                if (!poly || !poly->GetPoints()) continue;
                const QByteArray name(poly->GetPoints()->GetData()->GetName());
                valid &= name != "RevolveMaterial";
                if (name != "RevolveProfile") continue;
                const auto beta = std::atan2(16., 2*pi*35./3.);
                for (vtkIdType i=0; i<poly->GetNumberOfPoints(); ++i) {
                  auto p = poly->GetPoint(i);
                  valid &= std::abs(p[2]*std::cos(beta)-p[1]*std::sin(beta)) < 1.e-6;
                  tilt |= std::abs(p[2]) > .1;
                }
              }
              valid &= tilt && flip->isChecked();
            } else {
              mark("再次编辑，切换方向后取消");
              valid = normal->isChecked() && flip->isChecked() && turnButton->isChecked();
              click(flip);
            }
            hold(3450);
            click(buttons->button(accept && valid ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel));
          });
          auto row = model_tree_adapter_->item_for_id(core::ObjectId(fid));
          check(row, "missing shell feature");
          feature_action_(row,"edit");
          flush();
          check(valid, "incorrect shell preview");
        };
        edit(true);
        mark("确认反向旋转壳，核对起点和终点坐标");
        inspect(true,9.);
        viewer_->orbit_camera(-36,23,1.);
        hold(3500);
        auto snapshot = [&] {
          return QJsonObject{{"revision",revision()},{"feature",read(fid)},{"part",read(pid)},{"sketch",read(sid)},
                             {"files",QJsonArray::fromStringList(QDir(QFileInfo(project_path_).dir()
                                      .filePath("features")).entryList(QDir::Files))}};
        };
        auto resize = [&](double x, bool dry, QString expected={}) {
          QJsonObject line{{"type","line"},{"points",QJsonArray{QJsonArray{x,-2},QJsonArray{13,-2}}}};
          QJsonObject op{{"op","replace"},{"entity_id",2},{"geometry",line}};
          return write("cae_sketch_edit",{{"sketch_id",sid},{"operations",QJsonArray{op}},
                       {"regenerate",true},{"dry_run",dry}},expected);
        };
        mark("拒绝跨轴草图，预演后将下翼缘延长两毫米");
        auto previous = snapshot();
        resize(-1,false,"REGENERATION_FAILED");
        check(previous==snapshot(),"cross-axis profile published");
        const auto preview = resize(7,true)["regeneration"].toArray().first().toObject();
        check(previous==snapshot() && preview["shell_area"].toDouble()>0 &&
              preview["region_groups"].toArray().size()==3 && preview["cells"]==0,"shell dry run");
        resize(7,false);
        inspect(true,7.);
        hold(3500);
        previous = snapshot();
        edit(false);
        check(previous==snapshot(),"cancel changed shell");
        mark("重开工程，复核三个面组和反向螺距");
        check(save_project(project_path_) && load_project(project_path_), "reopen shell");
        auto session = call("cae_session_get",{});
        scope["session_id"] = session["session_id"];
        scope["project_uuid"] = session["project_uuid"];
        inspect(true,7.);
        viewer_->orbit_camera(43,28,1.04);
        hold(3800);
        server.closeWriteChannel();
        check(server.waitForFinished(),"stdio shutdown");
        qInfo("E07AU PASS MCP open shell, bad shape, axis crossing, overlap, dry run, rollback, resize, reopen");
        qInfo("native_shell_revolution_contract PASS");
#else
        check(false, "requires VTK and Gmsh");
#endif
        return;
      }
      if (nested) {
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
        const double pi = std::acos(-1.);
        mark("绘制梯形、同向矩形孔、孔中岛和偏心圆孔");
        const auto profile = write(draw, data["profile"].toObject());
        const auto sid = profile["sketch_id"].toString();
        check(profile["closed_loops"] == 4, "four nested loops");
        viewer_->set_sketch_size(64);
        hold(3300);
        mark("沿路径法向旋转半圈，生成两个带孔实体");
        auto args = data["body"].toObject();
        args["sketch_id"] = sid;
        const auto receipt = write(turn, args);
        const auto fid = receipt["feature_id"].toString();
        const auto part = receipt["part_id"].toString();
        check(receipt["axial_travel"] == 18, "wrong advance");
        hold(3300);
        auto area = [&](int i, double r) { return i ? 25.-pi*r*r : 96.; };
        auto radius = [&](int i, double r) {
          return i ? (25.*19.5 - pi*r*r*19.) / area(i,r) : 19.-(128./3.)/96.;
        };
        // Independent screw kinematics about global Y. The outer trapezoid
        // and the perforated island have different centroid radii.
        auto point = [&](double x, double y, double t, double advance, double slope) {
          const double a = t*pi;
          const double z = y*std::sin(slope);
          return gp_Pnt(x*std::cos(a)+z*std::sin(a), y*std::cos(slope)+advance*t,
                        -x*std::sin(a)+z*std::cos(a));
        };
        auto verify = [&](double pitch, double r) {
          auto f = read(fid);
          const auto file = f["brep"].toString();
          BRep_Builder builder;
          TopoDS_Shape body;
          check(f["distance"] == 180 && f["normal_to_path"].toBool() &&
                f["flip_pitch"].toBool() == (pitch < 0) && f["pitch"] == std::abs(pitch) &&
                read(part)["brep"] == file &&
                BRepTools::Read(body, file.toUtf8().constData(), builder), "nested feature data");
          int count[2]{};
          for (TopExp_Explorer it(body,TopAbs_SOLID); it.More(); it.Next()) {
            auto shape = it.Current();
            GProp_GProps volume;
            BRepGProp::VolumeProperties(shape, volume, 1.e-8);
            int i = volume.Mass() > 3000. ? 0 : 1;
            ++count[i];
            const double R = radius(i,r);
            const double beta = std::atan2(pitch, 2*pi*R);
            const double expected = area(i,r)*std::hypot(pi*R, pitch/2);
            qInfo("E07AT body %d pitch %g radius %g volume %.9g expected %.9g",
                  i,pitch,R,volume.Mass(),expected);
            check(std::abs(volume.Mass()-expected)<expected*2.e-5,"swept volume");
            int caps[2]{};
            for (TopExp_Explorer face(shape,TopAbs_FACE); face.More(); face.Next()) {
              BRepAdaptor_Surface surface(TopoDS::Face(face.Current()));
              if (surface.GetType()!=GeomAbs_Plane) continue;
              int wires = 0;
              for (TopExp_Explorer w(face.Current(),TopAbs_WIRE); w.More(); w.Next()) ++wires;
              GProp_GProps cap;
              BRepGProp::SurfaceProperties(face.Current(),cap,1.e-9);
              const int end = cap.CentreOfMass().X()<0.;
              ++caps[end];
              const gp_Dir normal(0.,std::sin(beta),end ? std::cos(beta) : -std::cos(beta));
              check(wires==2 && std::abs(cap.Mass()-area(i,r))<1.e-5 &&
                    cap.CentreOfMass().Distance(point(R,0,end,pitch/2,beta))<1.e-5 &&
                    std::abs(surface.Plane().Axis().Direction().Dot(normal))>1.-1.e-7,
                    "perforated cap area, wires or normal");
            }
            check(caps[0]==1 && caps[1]==1,"cap count");
            BRepClass3d_SolidClassifier classifier(shape);
            for (double t : {.25,.5,.75}) {
              auto probe = [&](double x, double y, TopAbs_State state) {
                classifier.Perform(point(x,y,t,pitch/2,beta),1.e-6);
                check(classifier.State()==state,QString("interior %1 at %2, %3").arg(i).arg(t).arg(x));
              };
              probe(i ? 21. : 12., 1., TopAbs_IN);
              probe(i ? 19. : 15., 0., TopAbs_OUT);
              probe(i ? 19. : 15., i ? 2. : 5., TopAbs_IN);
              probe(i ? 20.2 : 25., 0., i && r>1.2 ? TopAbs_OUT : TopAbs_IN);
            }
          }
          check(count[0]==1 && count[1]==1, "nested solid count");
          qInfo("E07AT PASS pitch %g bore %g, 2 volumes, 4 perforated caps and 24 interior probes",pitch,r);
        };
        mark("核对四个端面，抽查四十五、九十和一百三十五度截面");
        viewer_->orbit_camera(28,16,1.08);
        verify(36,1.);
        hold(3400);
        auto edit = [&](double bore, bool commit) {
          bool valid = false;
          onRevolutionDialog([&](QDialog *box) {
            auto normal = box->findChild<QCheckBox *>("normalToPath");
            auto flip = box->findChild<QToolButton *>("flipPitch");
            auto pitch = box->findChild<QDoubleSpinBox *>("revolvePitch");
            auto buttons = box->findChild<QDialogButtonBox *>();
            if (!normal || !flip || !pitch || !buttons) { box->reject(); return; }
            auto inspect = [&](double advance) {
              auto actors = viewer_->renderer_->GetActors();
              actors->InitTraversal();
              while (auto actor=actors->GetNextActor()) {
                auto mapper = vtkPolyDataMapper::SafeDownCast(actor->GetMapper());
                auto poly = mapper && actor->GetVisibility() ? mapper->GetInput() : nullptr;
                if (!poly || !poly->GetPoints() ||
                    QByteArray(poly->GetPoints()->GetData()->GetName()) != "RevolveMaterial") continue;
                double sum[2]{};
                for (vtkIdType k=0; k<poly->GetNumberOfCells(); ++k) {
                  auto cell = poly->GetCell(k);
                  if (cell->GetNumberOfPoints()!=3) return false;
                  gp_Pnt p[3];
                  for (int j=0; j<3; ++j) {
                    double v[3];
                    poly->GetPoint(cell->GetPointId(j),v);
                    p[j].SetCoord(v[0],v[1],v[2]);
                  }
                  const auto center = gp_Pnt((p[0].XYZ()+p[1].XYZ()+p[2].XYZ())/3.);
                  double x = center.X(), y = std::hypot(center.Y(),center.Z());
                  bool island = x>14 && x<24 && y<4;
                  if (island && (x<17 || x>22 || y>2.5 || std::hypot(x-19.,y)<bore-.002))
                    return false;
                  double beta = std::atan2(advance,2*pi*radius(island,bore));
                  for (auto v : p)
                    if (std::abs(v.Y()*std::sin(beta)-v.Z()*std::cos(beta))>1.e-6) return false;
                  sum[island] += .5*gp_Vec(p[0],p[1]).Crossed(gp_Vec(p[0],p[2])).Magnitude();
                }
                qInfo("E07AT preview pitch %g areas %.8g %.8g",advance,sum[0],sum[1]);
                return std::abs(sum[0]-area(0,bore))<1.e-6 && std::abs(sum[1]-area(1,bore))<.01;
              }
              return false;
            };
            auto click = [&](QAbstractButton *button) {
              pointer = mapFromGlobal(button->mapToGlobal(button->rect().center()));
              hold(230);
              button->click();
            };
            valid = inspect(commit ? 36. : -54.);
            if (commit) {
              mark("编辑旋转特征，黄色填充区显示材料，两个孔留空");
              hold(3550);
              mark("取消路径法向，两个截面回到草图平面");
              click(normal);
              valid &= inspect(0.);
              hold(3300);
              mark("恢复法向，螺距改为五十四毫米");
              click(normal);
              pitch->setValue(54.);
              valid &= inspect(54.);
              hold(3200);
              mark("反转平移方向，检查孔与所属截面一起倾转");
              click(flip);
              valid &= inspect(-54.);
            } else mark("复查扩孔后的材料预览，取消并保留原实体");
            hold(3450);
            click(buttons->button(commit && valid ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel));
          });
          auto row = model_tree_adapter_->item_for_id(core::ObjectId(fid));
          check(row, "missing feature");
          feature_action_(row,"edit");
          flush();
          check(valid, "incorrect nested preview");
        };
        edit(1., true);
        mark("确认反向平移二十七毫米，回读特征与实体");
        verify(-54,1.);
        hold(3350);
        auto resize = [&](QString key, bool dry, QString expected={}) {
          QJsonObject op{{"op","replace"},{"entity_id",14},{"geometry",data[key]}};
          return write("cae_sketch_edit",{{"sketch_id",sid},{"operations",QJsonArray{op}},
                         {"regenerate",true},{"dry_run",dry}},expected);
        };
        auto snapshot = [&] {
          return QJsonObject{{"revision",call("cae_session_get",{}).value("model_revision")},
                             {"feature",read(fid)},{"part",read(part)},{"sketch",read(sid)},
                             {"files",QJsonArray::fromStringList(QDir(QFileInfo(project_path_).dir()
                                      .filePath("features")).entryList(QDir::Files))}};
        };
        mark("尝试相切与相交两种扩孔，确认失败不改工程");
        auto original = snapshot();
        for (auto key : {"touch","cross"}) {
          resize(key,false,"REGENERATION_FAILED");
          check(original==snapshot(),"invalid bore persisted");
        }
        hold(3300);
        mark("预演后将偏心孔半径改到一点四毫米");
        check(resize("resize",true)["regeneration"].toArray().size()==1 &&
              original==snapshot(), "resize dry run");
        resize("resize",false);
        verify(-54,1.4);
        hold(3300);
        original = snapshot();
        edit(1.4,false);
        check(original==snapshot(), "cancel mutated feature");
        mark("保存再打开，复核两个材料域与两条贯通孔道");
        check(save_project(project_path_) && load_project(project_path_), "reopen nested");
        auto session = call("cae_session_get",{});
        scope["session_id"] = session["session_id"];
        scope["project_uuid"] = session["project_uuid"];
        verify(-54,1.4);
        viewer_->orbit_camera(-24,16,1.);
        hold(3600);
        server.closeWriteChannel();
        check(server.waitForFinished(), "stdio shutdown");
        qInfo("E07AT PASS MCP nested profile, 2 holes, island, rollback, resize, reopen");
        qInfo("native_nested_revolution_contract PASS");
#else
        check(false, "requires VTK and Gmsh");
#endif
        return;
      }
      if (oblique) {
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
        const double pi = std::acos(-1.), root = std::sqrt(2.);
        const gp_Pnt origin(2,1,0);
        const gp_Vec axis(1/root,1/root,0), radial(1/root,-1/root,0);
        const gp_Vec tangent = axis.Crossed(radial);
        const double radii[] = {6*root, 12*root}, sizes[] = {2., 2.5};
        mark("接口绘制四十五度斜轴和两个不同半径的圆");
        auto profile = write(draw, data["profile"].toObject());
        check(profile["closed_loops"] == 2, "two closed sections");
        viewer_->set_sketch_size(46);
        hold(3200);
        mark("绕斜轴旋转一百三十五度，生成两个法向截面");
        auto args = data["body"].toObject();
        args["sketch_id"] = profile["sketch_id"];
        const auto body = write(turn, args);
        const auto fid = body["feature_id"].toString();
        check(body["axial_travel"] == 11.25 && body["axis_entity_id"] == 1, "oblique receipt");
        if (linkedViews) {
          auto settle = [&] {
            QEventLoop loop;
            QTimer::singleShot(180, &loop, &QEventLoop::quit);
            loop.exec();
          };
          auto command = [&](QString id) {
            auto action = findChild<QAction *>(id);
            check(action && action->isEnabled(), "missing " + id);
            action->trigger();
            settle();
          };
          auto pane = [&](int number) -> VtkViewer * {
            if (capture_viewports_()["active_side"].toInt() == number - 1)
              return viewer_;
            for (auto p : findChildren<QWidget *>("caePeerPane"))
              if (p->property("viewportNumber").toInt() == number)
                return p->findChild<VtkViewer *>("caePeerViewer");
            throw std::runtime_error("missing viewport");
          };
          auto camera = [&](int i) { return pane(i)->renderer_->GetActiveCamera(); };
          auto indicators = [&] {
            QSet<int> ids;
            for (auto icon : findChildren<QLabel *>("viewportLinkIndicator"))
              if (icon->isVisible())
                ids.insert(icon->parentWidget()->property("viewportNumber").toInt());
            return ids;
          };
          using Snapshot = std::array<vtkSmartPointer<vtkCamera>, 3>;
          auto snapshot = [&] {
            Snapshot result;
            for (int i = 1; i <= 3; ++i) {
              result[i-1] = vtkSmartPointer<vtkCamera>::New();
              result[i-1]->DeepCopy(camera(i));
            }
            return result;
          };
          auto verifyViews = [&](const Snapshot &expected) {
            double error = 0;
            for (int i = 1; i <= 3; ++i) {
              auto a = camera(i);
              vtkCamera *b = expected[i-1];
              auto diff = [&](double x, double y) { error = qMax(error, qAbs(x-y)); };
              for (int j = 0; j < 3; ++j) {
                diff(a->GetPosition()[j], b->GetPosition()[j]);
                diff(a->GetViewUp()[j], b->GetViewUp()[j]);
                diff(a->GetFocalPoint()[j], b->GetFocalPoint()[j]);
              }
              diff(a->GetParallelScale(), b->GetParallelScale());
              diff(a->GetViewAngle(), b->GetViewAngle());
              diff(a->GetParallelProjection(), b->GetParallelProjection());
              check(error < 1.e-8, QString("view %1 drift %2").arg(i).arg(error));
            }
          };
          auto orbit = [&](double az, double el, double zoom, QSet<int> ids) {
            auto expected = snapshot();
            for (int i : ids) {
              auto c = expected[i-1];
              c->Azimuth(az);
              c->Elevation(el);
              c->Zoom(zoom);
              c->OrthogonalizeViewUp();
            }
            viewer_->orbit_camera(az, el, zoom);
            settle();
            verifyViews(expected);
          };
          auto toggleMember = [&] {
            command("linkManager");
            QDialog *manager = nullptr;
            for (auto window : findChildren<QDialog *>())
              if (window->isVisible() && window->findChild<QCheckBox *>("linkSecond"))
                manager = window;
            check(manager, "missing visible link manager");
            auto button = manager->findChild<QCheckBox *>("linkSecond");
            auto ok = manager->findChild<QPushButton *>("linkOK");
            check(button->isVisible() && ok && ok->isVisible(), "hidden link controls");
            button->click();
            hold(1400);
            ok->click();
            settle();
          };
          const auto revision = call("cae_session_get", {}).value("model_revision");
          const auto mesh = viewer_->current_file();
          check(QFileInfo(mesh).isFile(), "MCP mesh");
          hold(3200);
          mark("垂直平铺三个视口，分别设置观察方向与缩放");
          viewer_->renderer_->GetActiveCamera()->ParallelProjectionOn();
          viewer_->renderer_->ResetCamera();
          // Leave room for the horizontal pan when the full canvas is
          // split into three narrow tiles.
          viewer_->orbit_camera(0., 0., .52);
          command("viewportCreate");
          viewer_->orbit_camera(60, 8, 1.12);
          command("viewportCreate");
          viewer_->orbit_camera(55, -22, .86);
          settle();
          check(pane(3) == viewer_ && indicators().isEmpty() &&
                camera(1)->GetParallelScale() != camera(2)->GetParallelScale() &&
                camera(2)->GetParallelScale() != camera(3)->GetParallelScale(), "distinct views");
          hold(3200);
          const QSet<int> all{1,2,3}, pair{1,3};
          mark("开启联动，三个红色链环出现，原视角不变");
          auto initial = snapshot();
          command("linkViewports");
          check(indicators() == all, "link indicators");
          verifyViews(initial);
          hold(3200);
          mark("从第三视口旋转并放大，保留原来的角度差");
          orbit(24, 14, 1.1, all);
          hold(3200);
          mark("向屏幕左侧平移，对照三个视口的投影位置");
          // Measure the original focal point in display pixels, independent
          // of the camera frame conversion used by the application.
          auto original = snapshot();
          auto c = camera(3);
          double right[3];
          vtkMath::Cross(c->GetDirectionOfProjection(), c->GetViewUp(), right);
          double eye[3], focal[3];
          for (int j = 0; j < 3; ++j) {
            double d = right[j] * .16 * c->GetParallelScale();
            eye[j] = c->GetPosition()[j] + d;
            focal[j] = c->GetFocalPoint()[j] + d;
          }
          c->SetPosition(eye);
          c->SetFocalPoint(focal);
          viewer_->render_window_->Render();
          settle();
          for (int i = 1; i <= 3; ++i) {
            auto r = pane(i)->renderer_;
            auto p = original[i-1]->GetFocalPoint();
            r->SetWorldPoint(p[0], p[1], p[2], 1.);
            r->WorldToDisplay();
            auto size = r->GetSize();
            double dx = (r->GetDisplayPoint()[0] - size[0]*.5)/size[1];
            double dy = (r->GetDisplayPoint()[1] - size[1]*.5)/size[1];
            qInfo("E07AS PASS pane %d screen shift %g %g", i, dx, dy);
            check(qAbs(dx+.08) < 1.e-8 && qAbs(dy) < 1.e-8, "pan mismatch");
          }
          hold(3200);
          mark("管理器取消视口二，保留另外两个链环");
          auto prior = snapshot();
          toggleMember();
          verifyViews(prior);
          check(indicators() == pair, "excluded indicator");
          hold(2400);
          mark("旋转第三视口，第二视口保持静止");
          orbit(-34, -9, .91, pair);
          hold(3100);
          mark("切到独立的第二视口，只调整它的观察方向");
          prior = snapshot();
          command("selectViewport2");
          check(pane(2) == viewer_, "switch independent");
          verifyViews(prior);
          orbit(31, 16, 1.05, {2});
          hold(3100);
          mark("重新加入第二视口，保持各自的相机位置");
          prior = snapshot();
          toggleMember();
          check(indicators() == all, "rejoin indicator");
          verifyViews(prior);
          hold(2350);
          mark("切到第一视口，连续反向转动并缩放");
          prior = snapshot();
          command("selectViewport1");
          verifyViews(prior);
          check(pane(1) == viewer_, "switch linked");
          for (int n = 0; n < 6; ++n)
            orbit(n < 3 ? 10 : -8, 2, n < 3 ? .98 : 1.02, all);
          hold(2250);
          mark("关闭联动，单独转动第一视口并回读模型");
          command("linkViewports");
          orbit(-36, -18, 1., {1});
          check(indicators().isEmpty(), "unexpected indicators");
          for (int i = 1; i <= 3; ++i)
            check(pane(i)->current_file() == mesh, "mesh changed");
          check(call("cae_session_get", {})["model_revision"] == revision &&
                read(fid)["distance"] == 135, "view changed feature");
          hold(2200);
          // Perspective zoom changes the field of view, not parallel scale.
          // The optional twelfth camera coordinate must survive the swap.
          camera(1)->ParallelProjectionOff();
          viewer_->orbit_camera(0., 0., .68);
          prior = snapshot();
          command("selectViewport3");
          verifyViews(prior);
          command("selectViewport1");
          verifyViews(prior);
          hold(1350);
          server.closeWriteChannel();
          check(server.waitForFinished(), "stdio shutdown");
          qInfo("E07AS PASS MCP oblique profile, three orientations, pan, orbit, zoom, exclusion, switch, rejoin, model intact");
          qInfo("native_linked_views_contract PASS");
          return;
        }
        std::vector<gp_Pnt> samples[2];
        auto measure = [&](double angle, double pitch, bool compare) {
          auto feature = read(fid);
          auto path = feature["brep"].toString();
          BRep_Builder builder;
          TopoDS_Shape solid;
          check(feature["axis_entity_id"] == 1 && feature["distance"] == angle &&
                feature["pitch"] == pitch && feature["normal_to_path"].toBool() &&
                BRepTools::Read(solid, path.toUtf8().constData(), builder), "oblique feature data");
          double theta = angle*pi/180., advance = std::abs(angle)*pitch/360.;
          int caps[2][2]{};
          for (TopExp_Explorer face(solid,TopAbs_FACE); face.More(); face.Next()) {
            BRepAdaptor_Surface s(TopoDS::Face(face.Current()));
            if (s.GetType() != GeomAbs_Plane) continue;
            GProp_GProps props;
            BRepGProp::SurfaceProperties(face.Current(), props);
            for (int i : {0,1}) for (int end : {0,1}) {
              double a = end*theta;
              auto c = origin.Translated((radial*std::cos(a)+tangent*std::sin(a))*radii[i]+axis*(end*advance));
              if (c.Distance(props.CentreOfMass()) > 1.e-5) continue;
              ++caps[i][end];
              gp_Dir normal((tangent*std::cos(a)-radial*std::sin(a))*(radii[i]*theta)+axis*advance);
              check(std::abs(normal.Dot(s.Plane().Axis().Direction())) > 1.-1.e-7 &&
                    std::abs(props.Mass()-pi*sizes[i]*sizes[i]) < 1.e-5, "cap orientation or area");
              if (compare && !end) {
                check(samples[i].size() >= 96, "preview contour missing");
                for (const auto &point : samples[i])
                  check(s.Plane().Distance(point) < 1.e-5 &&
                        std::abs(c.Distance(point)-sizes[i]) < 1.e-5, "preview and cap disagree");
              }
            }
          }
          for (auto &pair : caps) check(pair[0]==1 && pair[1]==1, "expected two cap pairs");
          qInfo("E07AR PASS four caps, angle %g pitch %g axial %g, matched preview samples %d/%d",
                angle,pitch,advance,int(samples[0].size()),int(samples[1].size()));
        };
        measure(135,30,false);
        hold(3250);
        auto command = [&](QString name) {
          auto action = findChild<QAction *>(name);
          check(action && action->isEnabled(), "missing viewport action " + name);
          action->trigger();
          flush();
        };
        auto settle = [&] {
          QEventLoop loop;
          QTimer::singleShot(160,&loop,&QEventLoop::quit);
          loop.exec();
        };
        mark("创建并联动两个视口，转动当前视图");
        command("viewportCreate");
        auto peer = findChild<VtkViewer *>("caePeerViewer");
        check(peer && peer->isVisible() && peer->current_file()==viewer_->current_file(), "missing peer");
        auto pose = [&](VtkViewer *view) {
          auto camera = view->renderer_->GetActiveCamera();
          QList<double> values;
          for (auto p : {camera->GetPosition(),camera->GetViewUp(),camera->GetFocalPoint()})
            for (int i=0; i<3; ++i) values << p[i];
          return values << camera->GetParallelScale() << camera->GetParallelProjection();
        };
        auto link = findChild<QAction *>("linkViewports");
        check(link && !link->isChecked(), "viewport link state");
        command("linkViewports");
        auto rotate = [&] {
          const auto prior = pose(peer);
          viewer_->orbit_camera(23,11,1.);
          settle();
          check(pose(peer) != prior && pose(peer)==pose(viewer_), "linked orbit did not propagate");
        };
        rotate();
        hold(3100);
        auto visible = [](VtkViewer *v, const char *key) -> vtkPolyData* {
          auto actors = v->renderer_->GetActors();
          actors->InitTraversal();
          while (auto actor=actors->GetNextActor()) {
            auto mapper = vtkPolyDataMapper::SafeDownCast(actor->GetMapper());
            auto poly = mapper && actor->GetVisibility() ? mapper->GetInput() : nullptr;
            if (poly && poly->GetPoints() && QByteArray(poly->GetPoints()->GetData()->GetName())==key)
              return poly;
          }
          return nullptr;
        };
        auto edit = [&](bool commit) {
          auto current = pose(viewer_), other = pose(peer);
          const auto mesh = peer->current_file();
          const auto revision = call("cae_session_get",{}).value("model_revision");
          auto otherStable = [&] {
            return mesh==peer->current_file() && other==pose(peer) && !visible(peer,"RevolveProfile") &&
                   !visible(peer,"PitchDirection") && !visible(peer,"RevolveDirection");
          };
          bool valid = false;
          onRevolutionDialog([&](QDialog *box) {
            auto normal = box->findChild<QCheckBox *>("normalToPath");
            auto reverse = box->findChild<QToolButton *>("featureFlip");
            auto flip = box->findChild<QToolButton *>("flipPitch");
            auto pitch = box->findChild<QDoubleSpinBox *>("revolvePitch");
            auto buttons = box->findChild<QDialogButtonBox *>();
            if (!normal || !reverse || !flip || !pitch || !buttons) { box->reject(); return; }
            auto click = [&](QAbstractButton *button) {
              pointer = mapFromGlobal(button->mapToGlobal(button->rect().center()));
              hold(280);
              button->click();
            };
            auto preview = [&](int sign, double travel, bool tilted) {
              settle();
              auto poly = visible(viewer_, "RevolveProfile");
              auto rotation = visible(viewer_, "RevolveDirection");
              auto shift = visible(viewer_, "PitchDirection");
              if (!poly || !rotation || !shift || !otherStable() ||
                  bool(visible(viewer_,"SketchReference")) != tilted) return false;
              for (auto view : {viewer_, peer}) {
                auto surface = view->findChild<QWidget *>("sketchSurface");
                if (!surface) surface = view;
                const auto inset = surface->width()/10;
                QRect area(surface->mapToGlobal(QPoint()), surface->size());
                if (box->frameGeometry().intersects(area.adjusted(inset,0,-inset,0))) return false;
              }
              auto point = [](vtkPolyData *data, int k) {
                double p[3]; data->GetPoint(k,p);
                return gp_Pnt(p[0],p[1],p[2]);
              };
              auto a = gp_Vec(origin,point(rotation,0)), b = gp_Vec(origin,point(rotation,1));
              auto d = gp_Vec(point(shift,0),point(shift,1)).Normalized();
              if (a.Crossed(b).Dot(axis)*sign <= 0 || d.Dot(axis)*std::copysign(1.,travel) < .999999)
                return false;
              for (auto &row : samples) row.clear();
              if (poly->GetNumberOfLines()!=2) return false;
              for (int i : {0,1}) {
                auto c = origin.Translated(radial*radii[i]);
                auto n = (tangent*(sign*radii[i]) + axis*(tilted ? travel/(2*pi) : 0.)).Normalized();
                auto cell = poly->GetCell(i);
                for (int k=0; k<cell->GetNumberOfPoints(); ++k) {
                  auto p = point(poly,cell->GetPointId(k));
                  if (std::abs(gp_Vec(c,p).Dot(n)) > 1.e-6 ||
                      std::abs(c.Distance(p)-sizes[i]) > 1.e-6) return false;
                  samples[i].push_back(p);
                }
              }
              qInfo("E07AR preview turn %d pitch %g normal %d, peer unchanged",sign,travel,int(tilted));
              return true;
            };
            if (!commit) mark("编辑斜轴特征，另一视口保留原实体");
            valid = preview(1,30,true);
            if (!commit) {
              hold(3200);
              mark("关闭法向选项，两条轮廓同时回到草图平面");
              click(normal);
              valid &= preview(1,30,false);
              hold(3200);
              mark("改为每转四十八毫米，内外两圈分别倾转");
              click(normal);
            } else mark("在切换后的视口反转旋向，保存新螺距");
            pitch->setValue(48);
            valid &= preview(1,48,true);
            if (!commit) {
              hold(3200);
              mark("单独反转平移，截面向相反方向倾转");
              click(flip);
              valid &= preview(1,-48,true);
              hold(3100);
              mark("再反转旋转方向，检查倾角和两个箭头");
            }
            click(reverse);
            valid &= preview(-1,commit ? 48 : -48,true);
            hold(3200);
            buttons->button(commit && valid ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel)->click();
          });
          auto row = model_tree_adapter_->item_for_id(core::ObjectId(fid));
          check(row, "missing oblique feature");
          feature_action_(row,"edit");
          settle();
          check(valid && otherStable() && !visible(viewer_,"RevolveProfile") &&
                !visible(viewer_,"RevolveDirection"), "preview or peer changed");
          if (!commit) {
            check(current == pose(viewer_) && call("cae_session_get",{}).value("model_revision")==revision,
                  "cancel changed camera or model");
          }
        };
        edit(false);
        mark("取消回到原视角，检查联动可以继续使用");
        rotate();
        hold(3200);
        mark("关闭联动，切换当前视口并独立调整方向");
        command("linkViewports");
        auto pane = capture_viewports_()["active_side"].toInt();
        command("viewportNext");
        check(pane != capture_viewports_()["active_side"].toInt(), "active pane unchanged");
        auto stable = pose(peer);
        viewer_->orbit_camera(-44,12,1.);
        settle();
        check(stable == pose(peer) && stable != pose(viewer_), "independent orbit");
        hold(3200);
        edit(true);
        mark("对照两件，逐点核对预览轮廓和实体端面");
        measure(-135,48,true);
        hold(3650);
        server.closeWriteChannel();
        check(server.waitForFinished(), "stdio shutdown");
        qInfo("E07AR PASS MCP oblique profile, unobstructed linked and independent views, cancellation and cap match");
        qInfo("native_oblique_preview_contract PASS");
#else
        check(false, "requires VTK and Gmsh");
#endif
        return;
      }
      if (directions) {
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
        auto scene = viewer_->renderer_;
        auto overlay = viewer_->findChild<QWidget *>("sketchOverlay");
        auto camera = scene->GetActiveCamera();
        auto view = [&] {
          QList<double> result;
          for (auto v : {camera->GetPosition(), camera->GetViewUp(), camera->GetFocalPoint()})
            for (int i = 0; i < 3; ++i) result << v[i];
          return result << camera->GetParallelScale() << camera->GetParallelProjection();
        };
        // Measure the rendered paths themselves, independently of button state.
        auto arrows = [&](int rotation, int translation) {
          auto actors = scene->GetActors();
          actors->InitTraversal();
          int turns = 0, shifts = 0, profiles = 0, axes = 0;
          double pitchTip = 0, arcExtent = 0;
          auto alongAxis = [&](double point[3]) {
            const auto eye = camera->GetDirectionOfProjection();
            const double depth = eye[0]*point[0] + eye[1]*point[1] + eye[2]*point[2];
            return std::abs(point[1] - depth*eye[1]) / std::hypot(eye[0], eye[2]);
          };
          while (auto actor = actors->GetNextActor()) {
            if (!actor->GetVisibility()) continue;
            auto map = vtkPolyDataMapper::SafeDownCast(actor->GetMapper());
            auto poly = map ? map->GetInput() : nullptr;
            if (!poly || !poly->GetPoints()) continue;
            auto name = QByteArray(poly->GetPoints()->GetData()->GetName());
            if (name == "RevolveProfile") ++profiles;
            if (name == "RevolveAxis") ++axes;
            if (name != "PitchDirection" && name != "RevolveDirection") continue;
            double a[3], b[3];
            poly->GetPoint(0, a);
            poly->GetPoint(1, b);
            if (name == "PitchDirection") {
              if (std::abs(b[0]-a[0]) > 1.e-7 || (b[1]-a[1])*translation <= 0) return false;
              pitchTip = alongAxis(b);
              ++shifts;
            } else {
              auto path = poly->GetCell(0);
              for (vtkIdType k = 0; k < path->GetNumberOfPoints(); ++k) {
                double point[3];
                poly->GetPoint(path->GetPointId(k), point);
                arcExtent = std::max(arcExtent, alongAxis(point));
              }
              if ((a[2]*b[0] - a[0]*b[2])*rotation <= 0) return false;
              ++turns;
            }
          }
          // Radius 10, profile radius 2: at least 2 mm of projected clearance.
          return (!translation || pitchTip > arcExtent + 2.) &&
                 turns == int(rotation != 0) && shifts == int(translation != 0) &&
                 profiles == turns && axes == turns;
        };
        auto click = [&](QAbstractButton *b) {
          pointer = mapFromGlobal(b->mapToGlobal(b->rect().center()));
          hold(350);
          b->click();
          flush();
        };
        mark("绘制圆形截面，完成草图后进入部件视图");
        start_part_sketch("Spring", {{"modeling_space","3D"},{"part_type","Deformable"},
                          {"base_operation","Revolve"},{"base_shape","Solid"},{"approximate_size",48.}}, {});
        flush();
        auto tool = findChild<QAbstractButton *>("stageTool_sketch-circle");
        auto done = findChild<QAbstractButton *>("sketchDone");
        check(tool && done && overlay, "missing sketch tools");
        click(tool);
        for (auto point : {"10,0","12,0"}) {
          auto input = findChild<QLineEdit *>("sketchCoordinates");
          check(input && input->isVisible(), "missing coordinates");
          input->setText(point);
          hold(600);
          emit input->returnPressed();
          flush();
        }
        hold(1800);
        const auto sketchView = view();
        const auto yaml = active_sketch_doc_->to_yaml_string();
        const auto before = call("cae_session_get", {}).value("model_revision");
        const int props = scene->GetViewProps()->GetNumberOfItems();
        bool dialogOk = false;
        auto configure = [&](int attempt) {
          dialogOk = false;
          onRevolutionDialog([&, attempt](QDialog *box) {
            qInfo("E07AQ dialog %d opened", attempt);
            auto flip = box->findChild<QToolButton *>("featureFlip");
            auto shift = box->findChild<QToolButton *>("flipPitch");
            auto include = box->findChild<QCheckBox *>("includeTranslation");
            auto pitch = box->findChild<QDoubleSpinBox *>("revolvePitch");
            auto angle = box->findChild<QDoubleSpinBox *>("extrudeDepth");
            auto buttons = box->findChild<QDialogButtonBox *>();
            if (!flip || !shift || !include || !pitch || !angle || !buttons) {
              box->reject();
              return;
            }
            dialogOk = !overlay->isVisible() && !flip->icon().isNull() && !shift->icon().isNull();
            if (attempt == 2) {
              dialogOk &= arrows(1,-1) && pitch->value() == 12 && angle->value() == 450;
              hold(1600);
              click(flip);
              dialogOk &= arrows(-1,-1);
              hold(2200);
            } else {
              dialogOk &= arrows(1,0) && !shift->isEnabled() && !include->isChecked();
              if (!attempt) {
                mark("橙色弧箭头指示旋转方向，平移尚未启用");
                hold(3200);
                mark("点击旋转方向图标，观察弧箭头反向");
              }
              click(flip);
              dialogOk &= arrows(-1,0);
              if (!attempt) {
                hold(3000);
                mark("勾选包含平移，沿轴显示青色箭头");
              }
              click(include);
              angle->setValue(450);
              pitch->setValue(12);
              dialogOk &= shift->isEnabled() && arrows(-1,1);
              if (!attempt) {
                hold(3100);
                mark("反转螺距方向，旋转方向保持不变");
                click(shift);
                dialogOk &= arrows(-1,-1);
                hold(3000);
                mark("关闭平移，轴向箭头消失，超限转角不能提交");
                click(include);
                dialogOk &= arrows(-1,0) && !shift->isEnabled() &&
                            !buttons->button(QDialogButtonBox::Ok)->isEnabled();
                hold(3100);
              } else hold(3100);
            }
            qInfo("E07AQ dialog %d checks %d", attempt, int(dialogOk));
            auto done = buttons->button(attempt && dialogOk ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel);
            pointer = mapFromGlobal(done->mapToGlobal(done->rect().center()));
            hold(350);
            done->click();
          });
        };
        configure(0);
        done->click();
        flush();
        mark("取消返回草图，核对原视角、轮廓和工程版本");
        qInfo("E07AQ returned to draft: overlay %d, camera %d, actors %d, count %d",
              int(overlay->isVisible()), int(view()==sketchView), int(arrows(0,0)),
              int(props == scene->GetViewProps()->GetNumberOfItems()));
        check(dialogOk && active_sketch_doc_ && active_sketch_doc_->to_yaml_string() == yaml &&
              overlay->isVisible() && view() == sketchView && arrows(0,0) &&
              props == scene->GetViewProps()->GetNumberOfItems() &&
              call("cae_session_get", {})["model_revision"] == before, "preview cancel or arrows");
        hold(3200);
        mark("重新打开，反转四百五十度，沿正轴前进");
        configure(1);
        done->click();
        flush();
        check(dialogOk && !active_sketch_doc_ && arrows(0,0), "preview accepted");
        auto id = [&](QString kind) {
          auto root = find_root_item(kind);
          check(root && root->childCount() == 1, "missing part");
          return model_tree_adapter_->id_for_item(root->child(0)).toString();
        };
        mark("从实体回读两端位置，轴向前进十五毫米");
        verify({{"part_id",id("Parts")},{"feature_id",id("Features")}}, -450, 15, false, 10);
        hold(3100);
        mark("接口绘制同尺寸截面，创建反向平移的法向扫掠");
        auto args = data["normal"].toObject();
        args["sketch_id"] = write(draw, data["profile"].toObject())["sketch_id"];
        auto result = write(turn, args);
        check(result["axial_travel"] == -15 && arrows(0,0), "MCP leaked arrows");
        verify(result, 450, -15, true, 10);
        hold(3200);
        mark("在桌面接手接口生成的特征，只反转旋转方向");
        auto feature = model_tree_adapter_->item_for_id(core::ObjectId(result["feature_id"].toString()));
        check(feature, "lost MCP feature");
        configure(2);
        feature_action_(feature, "edit");
        flush();
        check(dialogOk && arrows(0,0), "edit arrows disagree with persisted parameters");
        mark("再次核对端面，平移仍为负十五毫米");
        verify(result, -450, -15, true, 10);
        hold(3400);
        server.closeWriteChannel();
        check(server.waitForFinished(), "stdio shutdown");
        qInfo("E07AQ PASS MCP handoff, independent arrows with projected clearance, cancel, camera and feature edit");
        qInfo("native_revolution_preview_contract PASS");
#else
        check(false, "requires VTK and Gmsh");
#endif
        return;
      }
      mark("接口绘制竖直构造线和半径两毫米的圆");
      auto profile = write(draw, data["profile"].toObject());
      const auto sid = profile["sketch_id"];
      check(profile["closed_loops"] == 1, "missing pitch loop");
      viewer_->set_sketch_size(42);
      hold(3400);
      auto args = data["parallel"].toObject();
      args["sketch_id"] = sid;
      mark("反转四百五十度，沿正轴前进十五毫米");
      auto parallel = write(turn, args);
      check(parallel["axial_travel"] == 15, "rotation changed axial direction");
      verify(parallel, -450, 15, false, 10);
      hold(3200);
      mark("反转平移并使端面垂直于路径，核对体积");
      args = data["normal"].toObject();
      args["sketch_id"] = sid;
      auto normal = write(turn, args);
      check(normal["axial_travel"] == -15, "wrong negative travel");
      verify(normal, 450, -15, true, 10);
      hold(3400);
      auto snapshot = [&] {
        return QJsonObject{{"revision", call("cae_session_get", {})["model_revision"]},
                           {"objects", call("cae_model_read", scope)["objects"]},
                           {"mesh", viewer_->current_file()}, {"dirty", project_dirty_},
                           {"files", QJsonArray::fromStringList(
                               QDir(QFileInfo(project_path_).dir().filePath("features")).entryList(QDir::Files))}};
      };
      mark("拒绝圈间重叠、非法螺距和无平移的超限转角");
      auto original = snapshot();
      args["name"] = "Invalid";
      args["pitch"] = 1.;
      write(turn, args, "REVOLUTION_FAILED");
      args.remove("normal_to_path");
      write(turn, args, "REVOLUTION_FAILED");
      for (auto bad : {0., -1.}) {
        args["pitch"] = bad;
        write(turn, args, "INVALID_FIELD");
      }
      args.remove("pitch");
      write(turn, args, "INVALID_FIELD");
      args.remove("flip_pitch");
      write(turn, args, "INVALID_FIELD");
      check(original == snapshot(), "invalid pitch changed project");
      hold(3100);
      mark("保存再打开，核对两件的方向和端面");
      check(save_project(project_path_) && load_project(project_path_), "reopen pitch");
      auto reopened = call("cae_session_get", {});
      scope["session_id"] = reopened["session_id"];
      scope["project_uuid"] = reopened["project_uuid"];
      allow_model_writes_->setChecked(true);
      verify(parallel, -450, 15, false, 10);
      verify(normal, 450, -15, true, 10);
      hold(3200);
      auto change = [&](QString which, bool preview, QString expected = {}) {
        QJsonObject op{{"op","replace"},{"entity_id",2},{"geometry",data[which]}};
        return write("cae_sketch_edit", {{"sketch_id",sid},{"operations",QJsonArray{op}},
                                         {"regenerate",true},{"dry_run",preview}}, expected);
      };
      mark("尝试把圆移过旋转轴，检查两件均已回滚");
      original = snapshot();
      change("cross",false,"REGENERATION_FAILED");
      check(original == snapshot(), "crossing axis changed project");
      hold(3100);
      mark("预演再移动圆心，两件一起重建并保留螺距");
      check(change("move",true)["regeneration"].toArray().size() == 2 &&
                original == snapshot(), "pitch preview mutated project");
      change("move",false);
      verify(parallel, -450, 15, false, 12);
      verify(normal, 450, -15, true, 12);
      hold(3400);
      mark("桌面新建基本旋转，绘制圆并完成草图");
      start_part_sketch("Spring", {{"modeling_space","3D"},{"part_type","Deformable"},
                        {"base_operation","Revolve"},{"base_shape","Solid"},{"approximate_size",60.}}, {});
      flush();
      auto button = [&](QString name) {
        auto b = findChild<QAbstractButton *>(name);
        check(b && b->isVisible(), "missing button " + name);
        pointer = mapFromGlobal(b->mapToGlobal(b->rect().center()));
        b->click();
        flush();
      };
      button("stageTool_sketch-circle");
      for (auto point : {"10,0","12,0"}) {
        auto input = findChild<QLineEdit *>("sketchCoordinates");
        check(input && input->isVisible(), "missing coordinates");
        input->setText(point);
        hold(700);
        emit input->returnPressed();
        flush();
      }
      hold(2000);
      bool dialogOk = false;
      auto configure = [&](bool editing) {
        dialogOk = false;
        onRevolutionDialog([&, editing](QDialog *dialog) {
          auto angle = dialog->findChild<QDoubleSpinBox *>("extrudeDepth");
          auto include = dialog->findChild<QCheckBox *>("includeTranslation");
          auto pitch = dialog->findChild<QDoubleSpinBox *>("revolvePitch");
          auto flip = dialog->findChild<QAbstractButton *>("featureFlip");
          auto reverse = dialog->findChild<QAbstractButton *>("flipPitch");
          auto normalToPath = dialog->findChild<QCheckBox *>("normalToPath");
          auto regen = dialog->findChild<QCheckBox *>("featureRegenerate");
          auto buttons = dialog->findChild<QDialogButtonBox *>();
          if (!angle || !include || !pitch || !flip || !reverse || !normalToPath || !buttons ||
              (editing && !regen)) { dialog->reject(); return; }
          auto ok = buttons->button(QDialogButtonBox::Ok);
          if (!editing) {
            angle->setValue(540);
            dialogOk = !ok->isEnabled() && !include->isChecked() && !pitch->isEnabled()
                       && !normalToPath->isEnabled() && !reverse->isEnabled();
            hold(1100);
            include->click();
            pitch->setValue(12);
            dialogOk &= ok->isEnabled() && pitch->isEnabled() && !normalToPath->isChecked();
          } else {
            dialogOk = include->isChecked() && pitch->value() == 12 && angle->value() == 540 &&
                       !flip->isChecked() && !reverse->isChecked() && !normalToPath->isChecked();
            flip->click();
            reverse->click();
            normalToPath->click();
            regen->setChecked(false);
          }
          pointer = mapFromGlobal(ok->mapToGlobal(ok->rect().center()));
          hold(3000);
          if (dialogOk) ok->click();
          else dialog->reject();
        });
      };
      mark("启用平移，每转十二毫米，转角五百四十度");
      configure(false);
      button("sketchDone");
      check(dialogOk && !active_sketch_doc_, "pitch dialog not accepted");
      mark("检查一圈半的实体，两端沿轴相距十八毫米");
      auto last = [&](const char *kind) {
        auto root = find_root_item(kind);
        check(root && root->childCount() == 3, "missing desktop pitched part");
        return model_tree_adapter_->id_for_item(root->child(2)).toString();
      };
      const auto fid = last("Features");
      QJsonObject spring{{"feature_id",fid},{"part_id",last("Parts")}};
      verify(spring, 540, 18, false, 10);
      hold(3300);
      mark("编辑特征，反转两个方向，改用法向截面并延后重建");
      auto featureRow = [&] { return model_tree_adapter_->item_for_id(core::ObjectId(fid)); };
      configure(true);
      feature_action_(featureRow(), "edit");
      flush();
      check(dialogOk && read(fid)["pending"].toBool(), "missing pending pitch");
      verify(spring, 540, 18, false, 10);
      hold(1000);
      mark("重新生成，核对负向位移、法向端面和新体积");
      feature_action_(featureRow(), "regenerate");
      flush();
      check(!read(fid)["pending"].toBool(), "still pending");
      verify(spring, -540, -18, true, 10);
      hold(3700);
      server.closeWriteChannel();
      check(server.waitForFinished(), "stdio shutdown");
      qInfo("E07AP PASS MCP pitched revolution, orientation, linked regeneration and rollback");
      qInfo("native_pitch_contract PASS");
      return;
    }
    if (mode == NativeTour::Construction) {
      QFile file(":/examples/mcp/guides.json");
      check(file.open(QIODevice::ReadOnly), "missing guide inputs");
      const auto data = QJsonDocument::fromJson(file.readAll()).object();
      const QString turn = "cae_part_revolve", edit = "cae_sketch_edit";
      auto read = [&](QString id) {
        auto args = scope;
        args["object_id"] = id;
        auto rows = call("cae_model_read", args)["objects"].toArray();
        check(rows.size() == 1 && rows.first().toObject()["object_id"] == id, "lost " + id);
        return rows.first().toObject();
      };
      auto button = [&](QString name) {
        auto b = findChild<QAbstractButton *>(name);
        check(b && b->isVisible(), "missing button " + name);
        pointer = mapFromGlobal(b->mapToGlobal(b->rect().center()));
        hold(480);
        b->click();
        flush();
      };
      auto guide = [&](QString name) {
        auto action = findChild<QAction *>("sketchGuide_" + name);
        auto menu = action ? qobject_cast<QMenu *>(action->parent()) : nullptr;
        check(menu && menu->parentWidget(), "missing guide menu " + name);
        auto tool = menu->parentWidget();
        menu->popup(tool->mapToGlobal(QPoint(tool->width(), 0)));
        menu->setActiveAction(action);
        flush();
        pointer = mapFromGlobal(menu->mapToGlobal(menu->actionGeometry(action).center()));
        hold(1050);
        menu->hide();
        action->trigger();
        flush();
      };
      auto enter = [&](QString text) {
        auto input = findChild<QLineEdit *>("sketchCoordinates");
        check(input && input->isVisible(), "missing coordinates");
        input->setText(text);
        hold(650);
        emit input->returnPressed();
        flush();
      };
      mark("新建旋转部件，检查穿过原点的竖直构造线");
      start_part_sketch("Oblique", {{"modeling_space","3D"},{"part_type","Deformable"},
                        {"base_operation","Revolve"},{"base_shape","Solid"},{"approximate_size",60.}}, {});
      flush();
      check(active_sketch_doc_ && active_sketch_doc_->resolve_axis() == 1 &&
                active_sketch_doc_->profile_count() == 0, "default Y axis");
      hold(3200);
      mark("展开构造线工具组，选择水平线并输入过点坐标");
      guide("horizontal");
      enter("0,-12");
      check(active_sketch_doc_->entity_count() == 2, "horizontal guide");
      hold(1900);
      mark("先输入负四十五度，再指定斜线通过的点");
      guide("angle");
      enter("invalid");
      check(active_sketch_doc_->entity_count() == 2, "invalid angle accepted");
      enter("-45");
      enter("0,-5");
      check(active_sketch_doc_->entity_count() == 3 && active_sketch_doc_->resolve_axis() < 0,
            "expected three guides");
      hold(2000);
      mark("画两个圆，完成后只允许点选构造线作为旋转轴");
      button("stageTool_sketch-circle");
      for (auto point : {"10,4", "12,4", "18,10", "21,10"}) enter(point);
      button("sketchDone");
      check(viewer_->sketch_tool() == SketchToolPickAxis && active_sketch_doc_->profile_count() == 2,
            "missing axis selection");
      auto pick = [&](double x, double y) {
#ifdef GMP_ENABLE_VTK_VIEWER
        auto surface = findChild<QWidget *>("sketchSurface");
        auto r = viewer_->renderer_;
        r->SetWorldPoint(x,y,0,1);
        r->WorldToDisplay();
        auto p = r->GetDisplayPoint();
        auto size = viewer_->render_window_->GetSize();
        QPoint local(qRound(p[0] * surface->width() / size[0]),
                     qRound((size[1]-1-p[1]) * surface->height() / size[1]));
        auto global = surface->mapToGlobal(local);
        pointer = mapFromGlobal(global);
        for (auto event : {QEvent::MouseMove, QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
          QMouseEvent mouse(event, local, global, event == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                            event == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
          QApplication::sendEvent(surface, &mouse);
          flush();
          if (event == QEvent::MouseMove) hold(950);
        }
#endif
      };
      pick(12,4);
      check(viewer_->sketch_tool() == SketchToolPickAxis, "accepted circle as axis");
      hold(1200);
      mark("取消选轴，保留草稿，再点完成并选择斜线");
      button("sketchCancel");
      check(active_sketch_doc_ && active_sketch_doc_->entity_count() == 5, "lost draft");
      button("sketchDone");
      bool dialogOk = false;
      QTimer gate;
      gate.setSingleShot(true);
      connect(&gate, &QTimer::timeout, this, [&] {
        auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!dialog) return;
        auto angle = dialog->findChild<QDoubleSpinBox *>("extrudeDepth");
        auto buttons = dialog->findChild<QDialogButtonBox *>();
        if (!angle || !buttons) { dialog->reject(); return; }
        angle->setValue(180);
        dialogOk = true;
        QTimer::singleShot(filming ? 1600 : 0, dialog, [buttons] {
          buttons->button(QDialogButtonBox::Ok)->click();
        });
      });
      gate.start(filming ? 1450 : 120);
      pick(-14,9);
      check(dialogOk && !active_sketch_doc_, "axis not picked or dialog did not open");
      hold(2300);
      auto key = [&](const char* kind) {
        auto root = find_root_item(kind);
        check(root && root->childCount() == 1, "wrong initial tree");
        return model_tree_adapter_->id_for_item(root->child(0)).toString();
      };
      const auto sid = key("Sketches");
      const QJsonObject tilted{{"part_id", key("Parts")}, {"feature_id", key("Features")}};
      auto snapshot = [&] {
        return QJsonObject{{"revision", call("cae_session_get", {})["model_revision"]},
                           {"objects", call("cae_model_read", scope)["objects"]},
                           {"mesh", viewer_->current_file()}, {"dirty", project_dirty_},
                           {"files", QJsonArray::fromStringList(
                               QDir(QFileInfo(project_path_).dir().filePath("features"))
                                 .entryList(QDir::Files))}};
      };
      mark("接口回读三条构造线，拒绝漏选和误选圆的请求");
      const auto entities = read(sid)["sketch"].toObject()["entities"].toArray();
      check(entities.size() == 5, "lost sketch geometry");
      for (int i = 0; i < 3; ++i)
        check(entities[i].toObject()["type"] == "construction_line" &&
                  entities[i].toObject()["entity_id"] == i+1, "guide identity");
      const auto before = snapshot();
      auto attempt = data["horizontal"].toObject();
      attempt["sketch_id"] = sid;
      write(turn, attempt, "REVOLUTION_FAILED");
      attempt["axis_entity_id"] = 4;
      write(turn, attempt, "REVOLUTION_FAILED");
      attempt["axis_entity_id"] = 1.5;
      write(turn, attempt, "INVALID_FIELD");
      check(before == snapshot(), "invalid pick changed project");
      hold(3300);
      QMap<QString, QStringList> groups;
      auto verify = [&](QJsonObject receipt, int axis, double low, double high) {
        const auto pid = receipt["part_id"].toString();
        auto feature = read(receipt["feature_id"].toString())["params"].toObject();
        auto body = read(pid)["params"].toObject();
        auto names = body["cell_groups"].toString().split(' ', Qt::SkipEmptyParts);
        check(feature["axis_entity_id"] == axis && feature["sketch"] == read(sid)["name"] &&
                  body["brep"] == feature["brep"] && names.size() == 2, "feature linkage");
        if (!groups.contains(pid)) groups[pid] = names;
        check(groups[pid] == names, "changed group names");
        auto args = scope;
        args["part_id"] = pid;
        auto volumes = call("cae_part_faces", args)["cell_volumes"].toObject();
        const double pi = std::acos(-1.);
        const double a = volumes[names[0]].toDouble(), b = volumes[names[1]].toDouble();
        check(volumes.size() == 2 && std::abs(a-4*pi*pi*low) < 1e-5 &&
                  std::abs(b-9*pi*pi*high) < 1e-5,
              QString("axis %1 wrong cell volumes %2 %3").arg(axis).arg(a).arg(b));
        qInfo("E07AO PASS axis %d cell volumes %.8f %.8f", axis, a, b);
      };
      verify(tilted,3,19/std::sqrt(2.),33/std::sqrt(2.));
      auto revolve = [&](QString name, int axis) {
        auto args = data[name].toObject();
        args["axis_entity_id"] = axis;
        args["sketch_id"] = sid;
        auto receipt = write(turn, args);
        check(receipt["axis_entity_id"] == axis, "wrong axis receipt");
        return receipt;
      };
      mark("在同一张草图选择水平轴，生成第二个部件");
      const auto horizontal = revolve("horizontal", 2);
      verify(horizontal,2,16,22);
      hold(3300);
      mark("再选默认竖轴，三个部件分别记录各自的旋转轴");
      const auto vertical = revolve("vertical", 1);
      verify(vertical,1,10,18);
      check(find_root_item("Sketches")->childCount() == 1, "copied shared sketch");
      hold(3300);
      auto change = [&](QString which, int axis, bool preview, QString expected = {}) {
        QJsonObject op{{"op","replace"},{"entity_id",axis},{"geometry",data[which]}};
        return write(edit, {{"sketch_id",sid},{"operations",QJsonArray{op}},
                            {"regenerate",true},{"dry_run",preview}}, expected);
      };
      mark("让水平轴穿过圆心，核对失败特征并回滚全部部件");
      check(save_project(project_path_), "save guides");
      const auto initial = snapshot();
      const auto cross = change("cross",2,false,"REGENERATION_FAILED");
      check(cross["failed_feature_id"] == horizontal["feature_id"],
            "wrong failed feature " + QString::fromUtf8(QJsonDocument(cross).toJson()));
      const auto afterFailure = snapshot();
      for (const auto& field : initial.keys())
        check(afterFailure[field] == initial[field], "axis failure changed " + field);
      hold(2700);
      mark("水平轴移动四毫米，预演再提交，另两件体积不变");
      check(change("move",2,true)["regeneration"].toArray().size() == 3 && snapshot() == initial,
            "preview changed project");
      change("move",2,false);
      verify(horizontal,2,12,18);
      verify(vertical,1,10,18);
      verify(tilted,3,19/std::sqrt(2.),33/std::sqrt(2.));
      hold(3100);
      mark("重开后将斜线改为负三十度，核对六个体域");
      check(save_project(project_path_) && load_project(project_path_), "reopen guides");
      auto reopened = call("cae_session_get", {});
      scope["session_id"] = reopened["session_id"];
      scope["project_uuid"] = reopened["project_uuid"];
      allow_model_writes_->setChecked(true);
      verify(horizontal,2,12,18);
      verify(vertical,1,10,18);
      verify(tilted,3,19/std::sqrt(2.),33/std::sqrt(2.));
      change("rotate",3,false);
      verify(tilted,3,5+9*std::sqrt(3.)/2,9+15*std::sqrt(3.)/2);
      verify(horizontal,2,12,18);
      verify(vertical,1,10,18);
      hold(3000);
      mark("用接口绘制相同的构造线和双圆，检查候选编号");
      auto sample = data["profile"].toObject();
      sample["dry_run"] = true;
      const auto original = snapshot();
      auto trial = write(draw, sample);
      check(original == snapshot() && trial["closed_loops"] == 2 &&
                trial["open_or_branch_points"] == 0 &&
                trial["construction_line_ids"].toArray() == QJsonArray{1,2,3} &&
                !trial.contains("axis_entity_id"), "guide preview");
      auto made = write(draw, data["profile"].toObject());
      check(made["construction_line_ids"] == trial["construction_line_ids"], "guide IDs");
      viewer_->set_sketch_size(64);
      hold(3600);
      server.closeWriteChannel();
      check(server.waitForFinished(), "stdio shutdown");
      qInfo("E07AO PASS MCP construction lines, desktop axis pick and cancel, three linked revolutions");
      qInfo("native_construction_contract PASS");
      return;
    }
    if (mode == NativeTour::SketchAxis) {
      QFile file(":/examples/mcp/axis.json");
      check(file.open(QIODevice::ReadOnly), "missing axis sample");
      const auto data = QJsonDocument::fromJson(file.readAll()).object();
      const QString edit = "cae_sketch_edit", turn = "cae_part_revolve";
      auto read = [&](QString id) {
        auto args = scope;
        args["object_id"] = id;
        auto rows = call("cae_model_read", args)["objects"].toArray();
        check(rows.size() == 1 && rows.first().toObject()["object_id"] == id, "missing " + id);
        return rows.first().toObject();
      };
      auto snapshot = [&] {
        return QJsonObject{{"revision", call("cae_session_get", {})["model_revision"]},
                           {"objects", call("cae_model_read", scope)["objects"]},
                           {"mesh", viewer_->current_file()}, {"dirty", project_dirty_},
                           {"files", QJsonArray::fromStringList(
                               QDir(QFileInfo(project_path_).dir().filePath("features"))
                                 .entryList(QDir::Files))}};
      };
      mark("用 MCP 在当前工程画两个圆，分别作为两个半环的截面");
      const auto profile = write(draw, data["profile"].toObject());
      const auto id = profile["sketch_id"].toString();
      check(profile["closed_loops"] == 2, "two profile loops");
      viewer_->set_sketch_size(58);
      flush();
      hold(3300);
      auto open = [&] {
        auto item = model_tree_adapter_->item_for_id(core::ObjectId(id));
        check(item, "missing sketch");
        emit model_tree_->itemDoubleClicked(item, 0);
        flush();
        check(bool(active_sketch_doc_), "no sketch editor");
        viewer_->set_sketch_size(58);
      };
      auto button = [&](QString key) {
        auto b = findChild<QAbstractButton *>(key);
        check(b && b->isVisible(), "missing button " + key);
        pointer = mapFromGlobal(b->mapToGlobal(b->rect().center()));
        hold(500);
        b->click();
        flush();
      };
      open();
      mark("点击旋转轴工具，输入起点和方向点，检查虚线箭头");
      button("stageTool_sketch-axis");
      auto input = findChild<QLineEdit *>("sketchCoordinates");
      check(input && input->isVisible(), "axis coordinate input");
      for (auto text : {"-14,-12", "16,28"}) {
        input->setText(text);
        hold(850);
        emit input->returnPressed();
        flush();
      }
      check(active_sketch_doc_->revolution_axis() && active_sketch_doc_->profile_count() == 2,
            "manual axis counted as an edge");
      flush();
      hold(3300);
      mark("撤销和重做构造线，手工编辑期间拒绝并发写入");
      action_undo_->trigger();
      flush();
      check(!active_sketch_doc_->revolution_axis(), "undo axis");
      hold(900);
      action_redo_->trigger();
      flush();
      check(active_sketch_doc_->revolution_axis(), "redo axis");
      write(draw, data["profile"].toObject(), "EDITOR_BUSY");
      flush();
      hold(3300);
      mark("取消手工草稿，通过 MCP 追加斜轴，拒绝重复指定");
      button("sketchCancel");
      check(!active_sketch_doc_, "cancel axis");
      auto append = [&](QJsonValue axis) {
        return QJsonObject{{"sketch_id", id}, {"entities", QJsonArray{axis}}};
      };
      const auto original = snapshot();
      auto preview = append(data["axis"]);
      preview["dry_run"] = true;
      auto draft = write(draw, preview);
      check(draft["entity_count"] == 3 && draft["closed_loops"] == 2 &&
                draft["open_or_branch_points"] == 0 && original == snapshot(), "axis preview");
      auto result = write(draw, append(data["axis"]));
      const auto axisId = result["axis_entity_id"].toInt();
      auto verifyAxis = [&](QString key) {
        auto rows = read(id)["sketch"].toObject()["entities"].toArray();
        const auto last = rows.last().toObject();
        check(rows.size() == 3 && axisId > 0 && last["entity_id"] == axisId &&
                  last["type"] == "axis" && last["points"] == data[key].toObject()["points"],
              "axis link lost " + key);
      };
      verifyAxis("axis");
      const auto before = snapshot();
      write(draw, append(data["horizontal"]), "INVALID_ENTITY");
      check(before == snapshot(), "duplicate axis accepted");
      viewer_->set_sketch_size(58);
      flush();
      hold(3300);
      auto rotate = [&](QString key) {
        auto args = data[key].toObject();
        args["sketch_id"] = id;
        return write(turn, args);
      };
      QMap<QString, QStringList> groups;
      auto verify = [&](QJsonObject part, double d0, double d1, int sign) {
        const auto partId = part["part_id"].toString();
        const auto body = read(partId)["params"].toObject();
        const auto feature = read(part["feature_id"].toString())["params"].toObject();
        const auto names = body["cell_groups"].toString().split(' ', Qt::SkipEmptyParts);
        check(feature["sketch"] == "Rings" && feature["distance"] == sign * 180 &&
                  feature["brep"] == body["brep"] && names.size() == 2, "broken links");
        if (!groups.contains(partId)) groups[partId] = names;
        check(names == groups[partId], "lost group IDs");
        auto args = scope;
        args["part_id"] = partId;
        auto volumes = call("cae_part_faces", args)["cell_volumes"].toObject();
        check(volumes.size() == 2, "missing cell volumes");
#ifdef GMP_ENABLE_GMSH_GUI
        BRep_Builder builder;
        TopoDS_Shape shape;
        check(BRepTools::Read(shape, body["brep"].toString().toUtf8().constData(), builder),
              "missing BREP");
        int index = 0;
        for (TopExp_Explorer it(shape, TopAbs_SOLID); it.More(); it.Next(), ++index) {
          const double r = index ? 3 : 2, d = index ? d1 : d0;
          const double pi = std::acos(-1.);
          const double volume = pi * pi * r * r * std::abs(d);
          const double z = -sign * 2 / pi * (d + r * r / (4 * d));
          GProp_GProps props;
          BRepGProp::VolumeProperties(it.Current(), props);
          qInfo("E07AN BREP %d distance %g volume %.8f Z %.8f", sign, d, props.Mass(),
                props.CentreOfMass().Z());
          check(std::abs(props.Mass() - volume) < 1.e-5 &&
                    std::abs(volumes[names.value(index)].toDouble() - volume) < 1.e-5 &&
                    std::abs(props.CentreOfMass().Z() - z) < 1.e-5, "wrong axis or direction");
        }
        check(index == 2, "missing half rings");
#endif
      };
      mark("沿斜轴正转一百八十度，核对半环体积和重心方向");
      const auto forward = rotate("forward");
      verify(forward, 10, 10, 1);
      flush();
      hold(3300);
      mark("同一草图反向旋转，两个新半环的重心落在另一侧");
      const auto reverse = rotate("reverse");
      verify(reverse, 10, 10, -1);
      flush();
      hold(3300);
      auto change = [&](QString key, bool dry = false, QString expected = {}) {
        QJsonObject op{{"op", "replace"}, {"entity_id", axisId}, {"geometry", data[key]}};
        return write(edit, {{"sketch_id", id}, {"regenerate", true},
                            {"operations", QJsonArray{op}}, {"dry_run", dry}}, expected);
      };
      check(save_project(project_path_), "save before axis edit");
      const auto saved = snapshot();
      mark("尝试把轴移到圆心，拒绝跨轴旋转并完整回滚");
      change("cross", false, "REGENERATION_FAILED");
      check(saved == snapshot(), "crossing the axis mutated the project");
      flush();
      hold(3300);
      mark("水平构造线通过预演，提交后两个部件同步重建");
      auto pending = change("horizontal", true);
      check(pending["regeneration"].toArray().size() == 2 && saved == snapshot(), "preview wrote");
      change("horizontal");
      verifyAxis("horizontal");
      verify(forward, -10, -18, 1);
      verify(reverse, -10, -18, -1);
      flush();
      hold(3300);
      mark("保存重开，从模型树检查水平轴和两个截面");
      check(save_project(project_path_) && load_project(project_path_), "reopen rings");
      auto reopened = call("cae_session_get", {});
      scope["session_id"] = reopened["session_id"];
      scope["project_uuid"] = reopened["project_uuid"];
      allow_model_writes_->setChecked(true);
      verifyAxis("horizontal");
      verify(forward, -10, -18, 1);
      verify(reverse, -10, -18, -1);
      open();
      check(active_sketch_doc_->revolution_axis(), "lost axis on reopen");
      flush();
      hold(3300);
      button("sketchCancel");
      mark("改用偏置竖轴，核对四个体域的名称和体积");
      change("vertical");
      verifyAxis("vertical");
      verify(forward, 10, 16, 1);
      verify(reverse, 10, 16, -1);
      flush();
      hold(3300);
      mark("恢复斜轴，检查两件的原始体积和正反旋转方向");
      change("axis");
      verifyAxis("axis");
      verify(forward, 10, 10, 1);
      verify(reverse, 10, 10, -1);
      flush();
      hold(3300);
      mark("回到可编辑草图，检查旋转轴和两条独立闭环");
      open();
      flush();
      hold(3300);
      button("sketchCancel");
      server.closeWriteChannel();
      check(server.waitForFinished(), "stdio shutdown");
      qInfo("E07AN PASS MCP axis, undo, redo, two half rings, signed centroid, rollback, reopen");
      qInfo("native_axis_contract PASS");
      return;
    }
    if (desktop || mode == NativeTour::ProfileForms) {
      const QString turn = "cae_part_revolve", sweep = "cae_part_sweep", edit = "cae_sketch_edit";
      check(state["capabilities"].toArray().contains(turn) &&
                state["capabilities"].toArray().contains(sweep), "missing base feature tools");
      QFile example(branches ? ":/examples/mcp/branches.json" : desktop ? ":/examples/mcp/handoff.json" : ":/examples/mcp/forms.json");
      check(example.open(QIODevice::ReadOnly), "missing profile input");
      const auto data = QJsonDocument::fromJson(example.readAll()).object();
      auto read = [&](QString id) {
        auto args = scope;
        args["object_id"] = id;
        const auto list = call("cae_model_read", args)["objects"].toArray();
        check(list.size() == 1 && list.first().toObject()["object_id"] == id, "missing " + id);
        return list.first().toObject();
      };
      auto params = [&](QString id) { return read(id)["params"].toObject(); };
      auto snapshot = [&] {
        return QJsonObject{{"revision", call("cae_session_get", {})["model_revision"]},
                           {"objects", call("cae_model_read", scope)["objects"]},
                           {"mesh", viewer_->current_file()}, {"dirty", project_dirty_},
                           {"files", QJsonArray::fromStringList(
                                QDir(QFileInfo(project_path_).dir().filePath("features"))
                                  .entryList(QDir::Files))}};
      };
      const auto path = write(draw, data["path"].toObject());
      const auto pathId = path["sketch_id"].toString();
      check(path["closed_loops"] == 0 && path["open_or_branch_points"] == 2, "one open route");
      step("在当前工程绘制五十毫米直线和相切的四分之一圆弧");
      const auto profile = write(draw, data["profile"].toObject());
      const auto profileId = profile["sketch_id"].toString();
      check(profile["closed_loops"] == 2, "two loops");
      if (desktop) write(edit, {{"sketch_id", profileId}, {"operations", data["dimensions"]}});
      step("画两个半径三毫米的圆，作为旋转和扫掠共用截面");
      auto rot = data["turn"].toObject();
      rot["sketch_id"] = profileId;
      auto pipe = data["sweep"].toObject();
      pipe["path_id"] = pathId;
      pipe["sketch_id"] = profileId;
      const auto original = snapshot();
      allow_model_writes_->setChecked(false);
      write(turn, rot, "READ_ONLY");
      write(sweep, pipe, "READ_ONLY");
      allow_model_writes_->setChecked(true);
      auto bad = rot;
      for (double angle : {0., 361.}) {
        bad["angle_deg"] = angle;
        write(turn, bad, "INVALID_FIELD");
      }
      bad = rot;
      bad["sketch_id"] = pathId;
      write(turn, bad, "REVOLUTION_FAILED");
      bad = pipe;
      bad["path_id"] = profileId;
      write(sweep, bad, "INVALID_FIELD");
      bad["path_id"] = "missing-route";
      write(sweep, bad, "OBJECT_NOT_FOUND");
      bad = pipe;
      bad["depth"] = 2;
      write(sweep, bad, "UNSUPPORTED_FIELD");
      check(original == snapshot(), "invalid feature changed project");
      step("检查只读保护，拒绝越界角度、开放截面和无效路径");
      auto create = [&](QString tool, QJsonObject args) {
        for (const auto& k : scope.keys()) args[k] = scope[k];
        args["request_id"] = tool + "-base";
        const auto rev = call("cae_session_get", {})["model_revision"].toInteger();
        args["expected_revision"] = rev;
        const auto receipt = call(tool, args);
        check(receipt["sketch_id"] == profileId &&
                  !receipt["part_id"].toString().isEmpty() &&
                  !receipt["feature_id"].toString().isEmpty() &&
                  call(tool, args)["replayed"].toBool() &&
                  call("cae_session_get", {})["model_revision"].toInteger() == rev+1,
              "duplicate base");
        args["request_id"] = tool + "-stale";
        call(tool, args, "REVISION_CONFLICT");
        return receipt;
      };
      const double pi = std::acos(-1.);
      auto close = [](double a, double b) { return std::abs(a-b) < b*1.e-6; };
      // Cross sections map local +Y to world -Y. For the quarter bend
      // the lower and upper circle travel along R30 minus/plus the center offset.
      const double offset = desktop ? 10. : 8.;
      auto volume = [pi, offset](bool turned, int index, int radius, int length) {
        const double distance = turned ? 14*pi : length + (30. + (index ? offset : -offset))*pi/2;
        return pi*radius*radius*distance;
      };
      QMap<QString, QStringList> owners;
      auto verify = [&](const QJsonObject& receipt, bool revolved, int low, int high, int length) {
        auto part = receipt["part_id"].toString(), feature = receipt["feature_id"].toString();
        auto base = params(feature), body = params(part);
        check(base["type"] == (revolved ? "Revolve" : "Sweep") &&
                  base["sketch"] == read(profileId)["name"] && base["brep"] == body["brep"] &&
                  body["feature"] == read(feature)["name"] && QFileInfo::exists(body["mesh"].toString()),
              "broken base linkage");
        if (revolved)
          check(base["distance"] == 180 && receipt["angle_deg"] == 180, "wrong revolution angle");
        else
          check(base["path_sketch"] == read(pathId)["name"] && receipt["path_id"] == pathId,
                "sweep must reference the original path");
        auto args = scope;
        args["part_id"] = part;
        const auto faces = call("cae_part_faces", args);
        auto volumes = faces["cell_volumes"].toObject();
        const auto names = body["cell_groups"].toString().split(' ', Qt::SkipEmptyParts);
        check(names.size() == 2 && names[0] != names[1] && volumes.size() == 2, "missing bodies");
        if (!owners.contains(part)) owners[part] = names;
        check(owners[part] == names, "changed body IDs");
#ifdef GMP_ENABLE_GMSH_GUI
        BRep_Builder builder;
        TopoDS_Shape solid;
        check(BRepTools::Read(solid, body["brep"].toString().toUtf8().constData(), builder),
              "missing BREP");
        int index = 0;
        for (TopExp_Explorer it(solid, TopAbs_SOLID); it.More(); it.Next()) {
          GProp_GProps props;
          BRepGProp::VolumeProperties(it.Current(), props);
          const double y = props.CentreOfMass().Y();
          const double expected = volume(revolved, index, index ? high : low, length);
          const double actual = volumes[names.value(index)].toDouble();
          check((!revolved || std::abs(y - (index ? offset : -offset)) < 1.e-5) &&
                    close(props.Mass(), expected) && close(actual, expected),
                QString("expected %1 actual %2 BREP %3 at y %4").arg(expected)
                    .arg(actual).arg(props.Mass()).arg(y));
          ++index;
        }
        check(index == 2, "BREP count");
        qInfo("%s PASS %s R%d R%d volumes %.6f %.6f", branches ? "E07AL" : desktop ? "E07AK" : "E07AJ", revolved ? "Revolve" : "Sweep",
              low, high, volumes[names[0]].toDouble(), volumes[names[1]].toDouble());
#endif
      };
      const auto rings = create(turn, rot);
      verify(rings, true, 3, 3, 0);
      step("绕草图纵轴旋转一百八十度，核对两个半环的实体体积");
      const auto rails = create(sweep, pipe);
      verify(rails, false, 3, 3, 50);
      check(find_root_item("Sketches")->childCount() == 2 &&
                find_root_item("Parts")->childCount() == 2, "unexpected profile copy");
      step("沿直线和圆弧扫掠同一截面，生成两个独立弯杆");
      if (desktop) {
        auto click = [&](QWidget *w, QPoint p, bool twice = false) {
          const auto global = w->mapToGlobal(p);
          pointer = mapFromGlobal(global);
          for (auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease,
                            QEvent::MouseButtonDblClick, QEvent::MouseButtonRelease}) {
            QMouseEvent event(type, p, global, Qt::LeftButton,
                              type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                              Qt::NoModifier);
            QApplication::sendEvent(w, &event);
            if (!twice && type == QEvent::MouseButtonRelease)
              break;
          }
        };
        auto button = [&](QString name) {
          auto b = findChild<QAbstractButton *>(name);
          check(b && b->isVisible(), "missing " + name);
          click(b, b->rect().center());
          flush();
        };
        auto radius = [&](int expected) {
#ifdef GMP_ENABLE_VTK_VIEWER
          check(viewer_->scalar_bar_ && !viewer_->scalar_bar_->GetVisibility() &&
                    viewer_->actor_ && !viewer_->actor_->GetVisibility(), "mesh visible in sketch");
#endif
          check(active_sketch_doc_ && active_sketch_doc_->constraint(4) &&
                    close(active_sketch_doc_->constraint(4)->value, expected) &&
                    close(active_sketch_doc_->entity(2)->radius, expected), "wrong draft radius");
        };
        auto openShared = [&](const QJsonObject &base, int value) {
          flush();
          part_tree_->expandAll();
          flush();
          const auto feature = base["feature_id"].toString();
          QTreeWidgetItemIterator row(part_tree_);
          while (*row && (!(*row)->parent() ||
                          (*row)->data(0, Qt::UserRole).toString() != profileId ||
                          (*row)->parent()->data(0, Qt::UserRole).toString() != feature))
            ++row;
          check(*row && part_tree_->isVisible(), "shared sketch missing from part tree");
          part_tree_->scrollToItem(*row, QAbstractItemView::PositionAtCenter);
          const auto rect = part_tree_->visualItemRect(*row).intersected(part_tree_->viewport()->rect());
          check(!rect.isEmpty(), "sketch off screen");
          pointer = mapFromGlobal(part_tree_->viewport()->mapToGlobal(rect.center()));
          hold(900);
          click(part_tree_->viewport(), rect.center(), true);
          flush();
          check(editing_feature_id_ == feature, "wrong edited occurrence");
          radius(value);
        };
        auto changeRadius = [&](int value) {
          auto tool = findChild<QAbstractButton *>("stageTool_sketch-dimension-edit");
          if (tool && !tool->isChecked())
            button(tool->objectName());
          auto overlay = findChild<QWidget *>("sketchOverlay");
          auto surface = findChild<QWidget *>("sketchSurface");
          check(tool && overlay && surface, "missing sketch tools");
          overlay->repaint();
          auto rect = overlay->property("sketchDimensionLabels").toMap().value("4").toRectF();
          check(rect.isValid(), "dimension label");
          bool applied = false;
          QTimer gate;
          gate.setSingleShot(true);
          connect(&gate, &QTimer::timeout, this, [&] {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog) return;
            auto field = dialog->findChild<QLineEdit *>("editDimensionValue");
            auto buttons = dialog->findChild<QDialogButtonBox *>();
            if (!field || !buttons || field->isReadOnly()) {
              dialog->reject();
              return;
            }
            field->setText(QString::number(value));
            QTimer::singleShot(filming ? 900 : 0, dialog, [&, dialog, buttons] {
              auto apply = buttons->button(QDialogButtonBox::Apply);
              click(apply, apply->rect().center());
              applied = dialog->result() == QDialog::Accepted;
              if (dialog->isVisible()) dialog->reject();
            });
          });
          gate.start(filming ? 550 : 80);
          click(surface, rect.center().toPoint());
          flush();
          check(applied, "dimension edit failed");
          radius(value);
          hold(1400);
          // Done ends the active Modify Dimension tool before it ends the sketch.
          button("sketchDone");
          radius(value);
        };
        const auto ringFeatureName = read(rings["feature_id"].toString())["name"].toString();
        auto finish = [&](bool confirm, bool fail,
                          QMessageBox::StandardButton resolution = QMessageBox::Cancel) {
          bool impact = false, error = false;
          QTimer poll;
          connect(&poll, &QTimer::timeout, this, [&] {
            auto msg = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            if (!msg || msg->property("handled").toBool()) return;
            msg->setProperty("handled", true);
            qInfo().noquote() << msg->objectName() << msg->text();
            auto action = QMessageBox::Cancel;
            if (msg->objectName() == "sharedSketchImpact") {
              impact = msg->text().contains("Rings") && msg->text().contains("Rails") &&
                       msg->defaultButton() == msg->button(QMessageBox::Cancel);
              if (confirm) action = QMessageBox::Ok;
            } else if (msg->objectName() == "sharedSketchFailure") {
              if (branches) {
                const auto details = msg->informativeText();
                error = impact && msg->button(QMessageBox::Discard) && msg->button(QMessageBox::Ok) &&
                        details.contains("Rings / ") && details.contains("Rails / ") &&
                        details.count("未穿过实体") == 2;
                qInfo().noquote() << details;
                if (error) action = resolution;
              } else {
                error = impact && !msg->button(QMessageBox::Ok) &&
                        msg->text().contains(ringFeatureName);
              }
            }
            QTimer::singleShot(filming ? 1700 : 0, msg, [&, msg, action] {
              if (auto b = msg->button(action))
                click(b, b->rect().center());
              else
                msg->reject();
            });
          });
          poll.start(40);
          button("sketchDone");
          poll.stop();
          const bool stay = !confirm || (fail && resolution == QMessageBox::Cancel);
          check(impact && error == fail && bool(active_sketch_doc_) == stay,
                "wrong impact, failure or editor state");
        };
        if (branches) {
          auto drill = [&](const QJsonObject &base, bool turned) {
            const auto id = base["part_id"].toString();
            auto args = scope;
            args["part_id"] = id;
            auto group = owners[id].at(1);
            auto request = data["cut"].toObject();
            request["part_id"] = id;
            request["target_groups"] = QJsonArray{group};
            for (auto value : call("cae_part_faces", args)["faces"].toArray()) {
              const auto f = value.toObject();
              if (f["type"] != "plane" || !f["cell_groups"].toArray().contains(group))
                continue;
              auto origin = f["origin"].toArray();
              if (turned ? origin[0].toDouble() < 0 : std::abs(origin[0].toDouble()) > 1.e-5)
                continue;
              request["face_id"] = f["face_id"];
            }
            check(request.contains("face_id"), "missing start cap");
            auto cut = write("cae_part_machine", request);
            const double removed = cut["volume_before"].toDouble() - cut["volume"].toDouble();
            check(close(removed, pi/4) && !cut["feature_id"].toString().isEmpty(),
                  QString("wrong blind cut volume %1").arg(removed));
            qInfo("E07AL PASS blind cut %.8f", removed);
            return cut["feature_id"].toString();
          };
          const auto ringCut = drill(rings, true);
          step("在上半环端面偏心两毫米，切一个深一毫米的盲孔");
          const auto railCut = drill(rails, false);
          step("在对应弯杆起点端面切同样的盲孔，核对体积");
          action_save_->trigger();
          flush();
          check(!project_dirty_ && QFileInfo::exists(project_path_), "save machined parts");
          const auto stable = snapshot();
          const QJsonArray ids{ringCut, railCut};
          QJsonObject shrink{{"sketch_id", profileId}, {"operations", data["shrink"]},
                             {"regenerate", true}, {"dry_run", true}};
          auto reject = [&](const QJsonObject &attempt) {
            auto result = write(edit, attempt, "REGENERATION_FAILED");
            const auto failures = result["failures"].toArray();
            check(result["required_suppression_ids"].toArray() == ids &&
                      result["failed_feature_id"] == ringCut && failures.size() == 2 &&
                      snapshot() == stable, "incomplete rollback " +
                      QString::fromUtf8(QJsonDocument(result).toJson()));
            for (int i = 0; i < 2; ++i) {
              auto f = failures[i].toObject();
              check(f["part_id"] == (i ? rails : rings)["part_id"] &&
                        f["feature_id"] == ids[i] && !f["error"].toString().isEmpty(),
                    "wrong branch failure");
            }
          };
          mark("预演缩小截面，回报两处失败，拒绝只确认一项");
          reject(shrink);
          shrink["dry_run"] = false;
          shrink["keep_changes_for"] = QJsonArray{ringCut};
          reject(shrink);
          qInfo("E07AL PASS two failure owners, incomplete confirmation rejected, files intact");
          hold();
          auto inspect = [&](bool suppressed) {
            flush();
            part_tree_->expandAll();
            flush();
            for (const auto &id : {ringCut, railCut}) {
              const auto d = params(id);
              check(d["suppressed"].toBool() == suppressed &&
                        d["regeneration_failed"].toBool() == suppressed &&
                        d["regeneration_error"].toString().isEmpty() != suppressed,
                    "incorrect failure status " + id);
              QTreeWidgetItemIterator row(part_tree_);
              while (*row && (*row)->data(0, Qt::UserRole).toString() != id) ++row;
              check(*row && (*row)->text(0).contains("重建失败") == suppressed,
                    "incorrect feature tree warning");
              part_tree_->scrollToItem(*row);
              const auto base = id == ringCut ? rings : rails;
              const auto part = base["part_id"].toString();
              const bool turned = id == ringCut;
              auto args = scope;
              args["part_id"] = part;
              const auto cells = call("cae_part_faces", args)["cell_volumes"].toObject();
              const auto names = owners[part];
              const auto end = suppressed ? base["feature_id"].toString() : id;
              check(params(part)["brep"] == params(end)["brep"] &&
                        !params(base["feature_id"].toString())["suppressed"].toBool() &&
                        cells.size() == 2 &&
                        close(cells[names[0]].toDouble(), volume(turned, 0, 3, 50)) &&
                        close(cells[names[1]].toDouble(), volume(turned, 1, suppressed ? 1 : 3, 50)
                                                        - (suppressed ? 0. : pi/4)),
                    "incorrect material or group on " + part);
            }
            qInfo("E07AL PASS four original cell IDs and volumes, failed cuts %d", suppressed ? 2 : 0);
          };
          mark("撤销更改，两个部件和原来的孔都保留");
          openShared(rings, 3);
          changeRadius(1);
          finish(true, true, QMessageBox::Discard);
          auto unchanged = snapshot();
          for (auto key : {"objects", "revision", "files", "dirty"})
            check(unchanged[key] == stable[key], QString("discard changed %1").arg(key));
          check(!project_dirty_, "discard marked project dirty");
          inspect(false);
          hold();
          mark("再次缩小，核对两条失败原因后保留更改");
          openShared(rails, 3);
          changeRadius(1);
          finish(true, true, QMessageBox::Ok);
          check(snapshot()["revision"].toInteger() == stable["revision"].toInteger()+1,
                "expected a single change");
          inspect(true);
          hold(3200);
          mark("保存重开，确认两项切削仍带有重建失败标记");
          action_save_->trigger();
          flush();
          check(!project_dirty_ && load_project(project_path_), "reopen failures");
          const auto reopened = call("cae_session_get", {});
          scope["session_id"] = reopened["session_id"];
          scope["project_uuid"] = reopened["project_uuid"];
          allow_model_writes_->setChecked(true);
          inspect(true);
          hold(3800);
          mark("恢复原半径，检查两处盲孔自动恢复和体积");
          const auto result = write(edit, {{"sketch_id", profileId}, {"regenerate", true},
                                           {"operations", data["restore"]}});
          const auto reports = result["regeneration"].toArray();
          check(reports.size() == 2, "missing resumed part");
          for (int i = 0; i < 2; ++i) {
            const auto report = reports[i].toObject();
            check(report["resumed_feature_ids"].toArray() == QJsonArray{ids[i]} &&
                      report["failures"].toArray().isEmpty() &&
                      report["suppressed_feature_ids"].toArray().isEmpty(),
                  "wrong resume receipt");
          }
          inspect(false);
          hold(4200);
          server.closeWriteChannel();
          check(server.waitForFinished(), "stdio shutdown");
          qInfo("E07AL PASS MCP two failures, rollback, discard, keep, reopen and automatic resume");
          qInfo("native_shared_failures_contract PASS");
          return;
        }
        const QJsonObject resume{{"sketch_id", profileId}, {"operations", data["resume"]},
                                 {"regenerate", true}};
        check(save_project(project_path_), "save shared bodies");
        mark("从半环特征双击共享草图，编辑期间阻止外部写入");
        openShared(rings, 3);
        write(edit, resume, "EDITOR_BUSY");
        hold();
        mark("将上圆半径改为十五毫米，让轮廓跨过旋转轴");
        changeRadius(15);
        const auto before = snapshot();
        mark("确认联动后旋转失败，返回草图并核对两部件未改写");
        finish(true, true);
        radius(15);
        check(before == snapshot(), "failed edit changed project");
        verify(rings, true, 3, 3, 0);
        verify(rails, false, 3, 3, 50);
        hold();
        mark("修正到四毫米，取消重新生成，保留草稿");
        changeRadius(4);
        finish(false, false);
        radius(4);
        check(before == snapshot(), "cancelled edit changed project");
        hold();
        mark("确认重新生成，检查两组实体和半环视口");
        finish(true, false);
        verify(rings, true, 3, 4, 0);
        verify(rails, false, 3, 4, 50);
        check(viewer_->current_file() == params(rings["part_id"].toString())["mesh"].toString(),
              "lost active rings");
        hold(3400);
        mark("保存重开，从弯杆进入同一草图，核对四毫米尺寸");
        check(save_project(project_path_) && load_project(project_path_), "reopen shared");
        const auto reopened = call("cae_session_get", {});
        scope["session_id"] = reopened["session_id"];
        scope["project_uuid"] = reopened["project_uuid"];
        openShared(rails, 4);
        hold(2500);
        button("sketchCancel");
        allow_model_writes_->setChecked(true);
        mark("交回人工智能，修改下圆尺寸并再次重建两部件");
        check(write(edit, resume)["regeneration"].toArray().size() == 2, "lost dependencies");
        verify(rings, true, 4, 4, 0);
        verify(rails, false, 4, 4, 50);
        hold(3800);
        server.closeWriteChannel();
        check(server.waitForFinished(), "stdio shutdown");
        qInfo("E07AK PASS MCP shared sketch, desktop rollback, cancel, commit and reopen");
        qInfo("native_shared_editor_contract PASS");
        return;
      }
      auto change = [&](QString id, QString key, bool dry) {
        return QJsonObject{{"sketch_id", id}, {"operations", data[key]},
                           {"regenerate", true}, {"dry_run", dry}};
      };
      auto inspect = [&](QJsonObject reply, int low, int high, int length, bool pathOnly) {
        const auto rows = reply["regeneration"].toArray();
        check(rows.size() == (pathOnly ? 1 : 2), "wrong dependent count");
        QSet<QString> seen;
        for (const auto& item : rows) {
          const auto row = item.toObject();
          const auto part = row["part_id"].toString();
          const bool ring = part == rings["part_id"].toString();
          const auto expected = ring ? rings : rails;
          const auto total = volume(ring, 0, low, length) + volume(ring, 1, high, length);
          check(!seen.contains(part) && (!pathOnly || !ring) && part == expected["part_id"] &&
                    row["feature_ids"].toArray() == QJsonArray{expected["feature_id"]} &&
                    row["cells"] == 2 && close(row["volume"].toDouble(), total) &&
                    row["cell_groups"].toArray() == QJsonArray::fromStringList(owners[part]),
                "wrong regenerated group or volume");
          seen.insert(part);
        }
      };
      check(save_project(project_path_), "save linked parts");
      const auto before = snapshot();
      auto cross = write(edit, change(profileId, "cross_axis", false), "REGENERATION_FAILED");
      check(cross["failed_feature_id"] == rings["feature_id"] && before == snapshot(),
            "crossing axis did not roll back");
      step("让截面越过旋转轴，拒绝重建并保留两个原部件");
      inspect(write(edit, change(profileId, "resize", true)), 3, 4, 50, false);
      check(before == snapshot(), "preview changed project");
      step("预演放大第二个圆，核对两个部件和四个体域");
      inspect(write(edit, change(profileId, "resize", false)), 3, 4, 50, false);
      verify(rings, true, 3, 4, 0);
      verify(rails, false, 3, 4, 50);
      step("第二个圆改为半径四毫米，两个部件同步重建");
      auto show = [&](QJsonObject receipt) {
        model_tree_->setCurrentItem(model_tree_adapter_->item_for_id(
            core::ObjectId(receipt["part_id"].toString())));
        module_tabs_->setCurrentIndex(1);
        part_tree_->expandAll();
        flush();
        const auto mesh = params(receipt["part_id"].toString())["mesh"].toString();
        check(QFileInfo(viewer_->current_file()) == QFileInfo(mesh), "wrong part in viewport");
      };
      show(rings);
      const auto unchanged = read(rings["part_id"].toString());
      step("切回旋转件，核对两根半环的粗细与体域名称");
      const auto beforeGap = snapshot();
      const auto gap = write(edit, change(pathId, "gap", false), "REGENERATION_FAILED");
      check(gap["failed_feature_id"] == rails["feature_id"] && beforeGap == snapshot(),
            "disconnected route changed the project");
      qInfo("E07AJ PASS disconnected path rollback");
      inspect(write(edit, change(pathId, "lengthen", false)), 3, 4, 65, true);
      verify(rails, false, 3, 4, 65);
      check(unchanged == read(rings["part_id"].toString()), "path edit changed revolution");
      show(rails);
      step("拒绝路径断开，再把直线段加长至六十五毫米");
      check(save_project(project_path_) && load_project(project_path_), "reopen forms");
      auto reopened = call("cae_session_get", {});
      scope["session_id"] = reopened["session_id"];
      scope["project_uuid"] = reopened["project_uuid"];
      verify(rings, true, 3, 4, 0);
      verify(rails, false, 3, 4, 65);
      show(rings);
      step("保存重开，按原编号读回两张草图和四个体域");
      allow_model_writes_->setChecked(true);
      inspect(write(edit, change(profileId, "lower", false)), 2, 4, 65, false);
      verify(rings, true, 2, 4, 0);
      verify(rails, false, 2, 4, 65);
      show(rails);
      step("将第一个圆缩到半径二毫米，复核两条特征链");
      allow_model_writes_->setChecked(false);
      server.closeWriteChannel();
      check(server.waitForFinished(), "MCP process exit");
      qInfo("E07AJ PASS MCP 54 tools, shared profile, two solids per part, axis guard, original path, preview, replay and reopen");
      qInfo("native_profile_forms_contract PASS");
      return;
    }
    if (lineage || mode == NativeTour::MultiCell) {
      QFile sample(lineage ? ":/examples/mcp/lineage.json" : ":/examples/mcp/cells.json");
      check(sample.open(QIODevice::ReadOnly), "missing multi-cell input");
      const auto data = QJsonDocument::fromJson(sample.readAll()).object();
      const auto base = write(draw, data[lineage ? "profile" : "base"].toObject());
      const auto sketchId = base["sketch_id"].toString();
      check(base["closed_loops"] == 3 && base["open_or_branch_points"] == 0, "three loops");
      step(lineage ? "画三个半径十毫米的独立圆，检查三个闭环" : "同一草图画左侧圆环和右侧圆盘，核对三个闭环");
      auto partArgs = data[lineage ? "stock" : "extrude"].toObject();
      partArgs["sketch_id"] = sketchId;
      const auto made = write(extrude, partArgs);
      const auto partId = made["part_id"].toString();
      const auto baseId = made["feature_id"].toString();
      const double pi = std::acos(-1.);
      auto near = [](double a, double b) { return std::abs(a-b) < 1.e-5; };
      auto params = [&](QString id) {
        auto args = scope;
        args["object_id"] = id;
        auto list = call("cae_model_read", args)["objects"].toArray();
        check(list.size() == 1 && list.first().toObject()["object_id"] == id, "missing " + id);
        return list.first().toObject()["params"].toObject();
      };
      auto snapshot = [&] {
        return QJsonObject{{"revision", call("cae_session_get", {})["model_revision"]},
                           {"objects", call("cae_model_read", scope)["objects"]},
                           {"mesh", viewer_->current_file()}, {"dirty", project_dirty_},
                           {"files", QJsonArray::fromStringList(
                               QDir(QFileInfo(project_path_).dir().filePath("features"))
                                  .entryList(QDir::Files))}};
      };
      if (lineage) {
        const QString machine = "cae_part_machine", edit = "cae_sketch_edit";
        auto faces = [&] {
          auto args = scope;
          args["part_id"] = partId;
          return call("cae_part_faces", args);
        };
        auto plane = [&](int x, int z) {
          for (const auto &v : faces()["faces"].toArray()) {
            const auto f = v.toObject();
            if (f["type"] != "plane" || !near(f["normal"].toArray()[2].toDouble(), 1))
              continue;
            auto at = f["origin"].toArray();
            if (near(at[2].toDouble(), z) && qRound(at[0].toDouble()) == x)
              return f;
          }
          throw std::runtime_error(QString("no end face at %1 %2").arg(x).arg(z).toStdString());
        };
        auto group = [&](int x) { return plane(x, 10)["cell_groups"].toArray().first().toString(); };
        const auto a = group(-30), b = group(0), c = group(30);
        auto verify = [&](int left, int middle, int right) {
          auto totals = faces()["cell_volumes"].toObject();
          check(totals.size() == 3 && near(totals[a].toDouble(), left*pi) &&
                    near(totals[b].toDouble(), middle*pi) && near(totals[c].toDouble(), right*pi),
                "incorrect volume " + QString::fromUtf8(QJsonDocument(totals).toJson()));
          qInfo("E07AM PASS three original cells %d pi, %d pi, %d pi", left, middle, right);
        };
        verify(1000, 1000, 1000);
        step("拉伸十毫米，给三个圆盘分别定位顶面和体域");
        auto drill = [&](QString key, int x, int z, QJsonArray targets, QJsonArray parents) {
          auto request = data[key].toObject();
          request["part_id"] = partId;
          request["face_id"] = plane(x,z)["face_id"];
          request["target_groups"] = targets;
          if (key == "pair") {
            const auto prior = snapshot();
            request["dry_run"] = true;
            const auto preview = write(machine, request);
            check(preview["parent_feature_ids"].toArray() == parents && snapshot() == prior,
                  "wrong preview parents or modified project");
            request["dry_run"] = false;
          }
          auto result = write(machine, request);
          const auto id = result["feature_id"].toString();
          check(result["parent_feature_ids"].toArray() == parents &&
                    params(id)["cell_scoped_cut"].toBool(), "incorrect parents " + key + " " +
                    QString::fromUtf8(QJsonDocument(result).toJson()));
          return id;
        };
        const auto left = drill("bore",-30,10,{a},{baseId});
        const auto pilot = drill("pilot",-24,7,{a},{left});
        verify(986,1000,1000);
        step("左盘钻偏心孔，再从孔底续钻小孔，建立父子关系");
        const auto center = drill("bore",0,10,{b},{baseId});
        const auto right = drill("bore",30,10,{c},{baseId});
        verify(986,988,988);
        step("中盘和右盘分别钻孔，核对它们直接依赖基础拉伸");
        const auto pair = drill("pair",0,10,{b,c},{right,center});
        verify(986,986,986);
        auto graph = [&] {
          auto name = [&](QString id) {
            auto item = model_tree_adapter_->item_for_id(core::ObjectId(id));
            check(item, "missing feature " + id);
            return item->text(0);
          };
          for (auto id : {left, center, right})
            check(params(id)["parent_feature"] == name(baseId) &&
                      params(id)["additional_parents"].toArray().isEmpty(), "unrelated cuts chained");
          check(params(pilot)["parent_feature"] == name(left) &&
                    params(pair)["parent_feature"] == name(right) &&
                    params(pair)["additional_parents"].toArray() == QJsonArray{name(center)},
                "missing dependent cut or second parent");
        };
        graph();
        step("中盘和右盘同时加工第二组孔，核对两个父特征");
        auto click = [&](QWidget *item, QPoint p) {
          auto global = item->mapToGlobal(p);
          pointer = mapFromGlobal(global);
          for (auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event(type,p,global,Qt::LeftButton,
                              type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
                              Qt::NoModifier);
            QApplication::sendEvent(item,&event);
          }
          flush();
        };
        auto button = [&](QString name) {
          auto w = findChild<QAbstractButton *>(name);
          check(w && w->isVisible() && w->isEnabled(), "missing " + name);
          click(w,w->rect().center());
        };
        mark("进入装配模块，从当前部件创建非独立实例");
        module_tabs_->setCurrentIndex(5);
        flush();
        button("instanceCreate");
        auto list = findChild<QListWidget *>("instanceParts");
        check(list && list->count() == 1, "missing instance source");
        click(list->viewport(),list->visualItemRect(list->item(0)).center());
        hold(1350);
        button("instanceOk");
        auto assembly = assembly_instance_specs();
        check(assembly.size() == 1, "missing instance");
        const auto instance = assembly.first().toMap()["instance_id"].toString();
        auto scene = [&](int xMin, int xMax) {
          module_tabs_->setCurrentIndex(5);
          flush();
          const auto specs = assembly_instance_specs();
          const auto spec = specs.value(0).toMap();
          check(specs.size() == 1 && !instance.isEmpty() && spec["instance_id"] == instance &&
                    spec["source_id"] == partId &&
                    spec["source_path"].toString() == params(partId)["brep"].toString() &&
                    viewer_->property("assemblyActorCount").toInt() == 1, "stale instance source");
#ifdef GMP_ENABLE_VTK_VIEWER
          bool found = false;
          auto renderers = viewer_->render_window_->GetRenderers();
          renderers->InitTraversal();
          while (auto r = renderers->GetNextItem()) {
            if (r == viewer_->renderer_ || !r->GetInteractive() || !r->GetDraw()) continue;
            auto actors = r->GetActors();
            actors->InitTraversal();
            while (auto actor = actors->GetNextActor()) {
              if (!actor->GetPickable() || !actor->GetVisibility()) continue;
              const auto box = actor->GetBounds();
              if (box && std::abs(box[0]-xMin)<.15 && std::abs(box[1]-xMax)<.15 &&
                  std::abs(box[5]-10)<.15)
                found = true;
            }
          }
          check(found, QString("stale rendered instance %1 %2").arg(xMin).arg(xMax));
          qInfo("E07AM PASS instance ID, BREP and rendered bounds %d %d", xMin, xMax);
#endif
          hold(2000);
          module_tabs_->setCurrentIndex(1);
          model_tree_->setCurrentItem(model_tree_adapter_->item_for_id(core::ObjectId(partId)));
          flush();
          part_tree_->expandAll();
          flush();
        };
        scene(-40,40);
        action_save_->trigger();
        flush();
        check(!project_dirty_, "save assembly");
        const QJsonArray leftBranch{left,pilot}, rightBranch{right,pair};
        const QJsonArray affected{left,pilot,right,pair};
        QJsonArray both = data["left"].toArray();
        both.append(data["right"].toArray().first());
        auto request = [&](QJsonArray ops, QJsonArray keep, bool preview) {
          QJsonObject r{{"sketch_id",sketchId},{"regenerate",true},{"operations",ops},{"dry_run",preview}};
          if (!keep.empty()) r["keep_changes_for"] = keep;
          return r;
        };
        auto failure = [&](QJsonArray ops, QJsonArray keep, QJsonArray expected, int count) {
          const auto before = snapshot();
          const auto error = write(edit,request(ops,keep,keep.isEmpty()),"REGENERATION_FAILED");
          const auto list = error["failures"].toArray();
          check(error["required_suppression_ids"].toArray() == expected &&
                    list.size() == count && list[0].toObject()["feature_id"] == left &&
                    (count == 1 || list[1].toObject()["feature_id"] == right) && before == snapshot(),
                "wrong impact " + QString::fromUtf8(QJsonDocument(error).toJson()));
          qInfo("E07AM PASS %d direct failures, %d affected, unchanged", count, int(expected.size()));
        };
        auto accept = [&](QJsonArray ops, QJsonArray keep, QJsonArray resumed, bool dry = false) {
          const auto before = snapshot();
          const auto reply = write(edit,request(ops,keep,dry));
          auto rows = reply["regeneration"].toArray();
          const auto report = rows.first().toObject();
          check(rows.size() == 1 && report["part_id"] == partId &&
                    report["suppressed_feature_ids"].toArray() == keep &&
                    report["resumed_feature_ids"].toArray() == resumed &&
                    report["feature_ids"].toArray().contains(center) &&
                    (dry ? snapshot() == before :
                     snapshot()["revision"].toInteger() == before["revision"].toInteger()+1),
                "incorrect regeneration " + QString::fromUtf8(QJsonDocument(reply).toJson()));
          if (dry) return;
          flush();
          part_tree_->expandAll();
          for (auto id : {left,pilot,center,right,pair}) {
            const auto fields = params(id);
            check(fields["suppressed"].toBool() == keep.contains(id) &&
                      fields["regeneration_failed"].toBool() == keep.contains(id) &&
                      fields["regeneration_error"].toString().isEmpty() != keep.contains(id),
                  "unexpected suppression " + id);
          }
          graph();
        };
        mark("只缩小左盘，预演确认仅影响左孔和孔底续钻");
        failure(data["left"].toArray(),{},leftBranch,1);
        accept(data["left"].toArray(),leftBranch,{},true);
        hold();
        mark("同时缩小两端，核对四项影响，拒绝沿用左侧清单");
        failure(both,leftBranch,affected,2);
        verify(986,986,986);
        hold();
        mark("确认四项后更新，检查中盘原孔和装配外形");
        accept(both,affected,{});
        verify(90,988,90);
        hold();
        scene(-33,33);
        mark("保存重开，检查父子关系和实例来源仍在");
        action_save_->trigger();
        flush();
        check(!project_dirty_ && load_project(project_path_), "reopen cell history");
        auto reopened = call("cae_session_get", {});
        scope["session_id"] = reopened["session_id"];
        scope["project_uuid"] = reopened["project_uuid"];
        allow_model_writes_->setChecked(true);
        graph();
        verify(90,988,90);
        scene(-33,33);
        hold(1500);
        mark("只修复左盘，恢复左侧两孔，右侧仍然抑制");
        accept({data["restore"].toArray().first()},rightBranch,leftBranch);
        verify(986,988,90);
        hold(1700);
        scene(-40,33);
        mark("修复右盘和双父切削，核对原体积和装配");
        accept({data["restore"].toArray().last()},{},rightBranch);
        verify(986,986,986);
        hold(1800);
        scene(-40,40);
        server.closeWriteChannel();
        check(server.waitForFinished(), "stdio shutdown");
        qInfo("E07AM PASS MCP independent cuts, pilot, joint cut, partial recovery and assembly");
        qInfo("native_cell_history_contract PASS");
        return;
      }
      QJsonObject currentVolumes;
      auto tops = [&] {
        auto args = scope;
        args["part_id"] = partId;
        const auto page = call("cae_part_faces", args);
        currentVolumes = page["cell_volumes"].toObject();
        QMap<int, QJsonObject> planes;
        for (const auto &item : page["faces"].toArray()) {
          const auto f = item.toObject();
          const auto at = f["origin"].toArray();
          if (f["type"] != "plane" || !near(f["normal"].toArray()[2].toDouble(), 1) ||
              !near(at[2].toDouble(), 10))
            continue;
          const int x = qRound(at[0].toDouble());
          check(f["cell_groups"].toArray().size() == 1 && !planes.contains(x),
                "duplicate or unowned top face");
          planes[x] = f;
        }
        check(planes.size() == 2 && planes.contains(-30) && planes.contains(30), "missing top face");
        return planes;
      };
      auto group = [](const QJsonObject &plane) {
        return plane["cell_groups"].toArray().first().toString();
      };
      auto planes = tops();
      const auto left = group(planes[-30]), right = group(planes[30]);
      check(!left.isEmpty() && !right.isEmpty() && left != right &&
                near(planes[-30]["area"].toDouble(), 384*pi) &&
                near(planes[30]["area"].toDouble(), 256*pi), "annular and solid cells");
      auto matches = [&](const QJsonArray &names) {
        return names.size() == 2 && names.contains(left) && names.contains(right);
      };
      auto verify = [&](double a, double b) {
        auto faces = tops();
        check(currentVolumes.size() == 2 && near(currentVolumes[left].toDouble(), a*pi) &&
                  near(currentVolumes[right].toDouble(), b*pi), "cell volume readback");
        check(group(faces[-30]) == left && group(faces[30]) == right, "top face owner changed");
        const auto part = params(partId);
        auto names = part["cell_groups"].toString().split(' ', Qt::SkipEmptyParts);
        check(matches(QJsonArray::fromStringList(names)) && QFileInfo::exists(part["mesh"].toString()),
              "missing groups or mesh");
#ifdef GMP_ENABLE_GMSH_GUI
        BRep_Builder builder;
        TopoDS_Shape solid;
        check(BRepTools::Read(solid, part["brep"].toString().toUtf8().constData(), builder),
              "unreadable multi-cell geometry");
        int count = 0;
        for (TopExp_Explorer it(solid, TopAbs_SOLID); it.More(); it.Next()) {
          GProp_GProps props;
          BRepGProp::VolumeProperties(it.Current(), props);
          const bool isLeft = props.CentreOfMass().X() < 0;
          check(names.value(count++) == (isLeft ? left : right) &&
                    near(props.Mass(), pi * (isLeft ? a : b)), "incorrect per-cell volume or group");
        }
        check(count == 2, "wrong BREP solid count");
        qInfo("E07AI PASS left %.6f right %.6f mm3, original group owners", a*pi, b*pi);
#endif
      };
      verify(3840, 2560);
      check(save_project(project_path_), "save stock");
      step("拉伸十毫米，按顶面定位两个独立体域，左侧保留中心孔");
      const QString machine = "cae_part_machine", edit = "cae_sketch_edit";
      auto request = [&](QString key, int x) {
        auto args = data[key].toObject();
        args["part_id"] = partId;
        args["face_id"] = tops()[x]["face_id"];
        return args;
      };
      auto cut = request("left", -30);
      auto prior = snapshot();
      write(machine, cut, "MACHINING_FAILED");
      cut["target_groups"] = QJsonArray{left, left};
      write(machine, cut, "MACHINING_FAILED");
      cut["target_groups"] = QJsonArray{right};
      write(machine, cut, "MACHINING_FAILED");
      check(prior == snapshot(), "bad target leaked changes");
      step("拒绝缺失、重复或未穿过的目标体，两个体域都不变");
      cut["target_groups"] = QJsonArray{left};
      auto first = write(machine, cut);
      check(matches(first["cell_groups"].toArray()) &&
                params(first["feature_id"].toString())["machining_targets"] == left, "lost single target");
      verify(3750, 2560);
      step("只在左环切一个贯穿孔，检查右侧圆盘体积不变");
      auto pair = request("both", 30);
      pair["target_groups"] = QJsonArray{right, left};
      pair["dry_run"] = true;
      prior = snapshot();
      auto preview = write(machine, pair);
      check(near(preview["volume"].toDouble(), 6223*pi) &&
                matches(preview["cell_groups"].toArray()) && prior == snapshot() &&
                near(preview["cell_volumes"].toObject()[left].toDouble(), 3738*pi) &&
                near(preview["cell_volumes"].toObject()[right].toDouble(), 2485*pi), "two-cell preview");
      step("反序选择右盘和左环，预演两个不同半径的盲孔");
      pair["dry_run"] = false;
      const auto second = write(machine, pair);
      const auto last = second["feature_id"].toString();
      const QJsonArray chain{baseId, first["feature_id"], last};
      auto history = [&] {
        check(params(last)["machining_targets"].toString() == right + " " + left &&
                  params(first["feature_id"].toString())["machining_targets"] == left &&
                  params(last)["brep"] == params(partId)["brep"], "lost targets on replay");
      };
      history();
      verify(3738, 2485);
      step("一次切出两个三毫米深的盲孔，逐体核对剩余体积");
      auto change = [&](QString key, QString sketch, bool dry) {
        return QJsonObject{{"sketch_id", sketch}, {"operations", data[key]},
                           {"dry_run", dry}, {"regenerate", true}};
      };
      prior = snapshot();
      auto rejected = [&](QString key, bool dry) {
        auto failed = write(edit, change(key, sketchId, dry), "REGENERATION_FAILED");
        const auto reason = key == "transfer" ? "内孔归属改变" : "基础体域数量改变";
        check(failed["failed_feature_id"] == baseId && prior == snapshot() &&
                  failed["error"].toString().contains(reason),
              "did not roll back " + key + " " + failed["error"].toString());
        qInfo().noquote() << "E07AI PASS" << key << failed["error"].toString();
      };
      rejected("transfer", true);
      step("将中心孔移到另一体域，预演识别到内孔归属改变并拒绝");
      rejected("detach", false);
      step("尝试把内孔变成第三个实体，确认整批撤销");
      auto accept = [&](QString key, QString sketch, bool dry, int volume) {
        const auto response = write(edit, change(key, sketch, dry));
        const auto results = response["regeneration"].toArray();
        check(results.size() == 1, "incomplete regeneration");
        const auto report = results.first().toObject();
        check(report["feature_ids"].toArray() == chain && report["cells"] == 2 &&
                  report["part_id"] == partId && matches(report["cell_groups"].toArray()) &&
                  near(report["cell_volumes"].toObject()[left].toDouble(), (volume-1615)*pi) &&
                  near(report["cell_volumes"].toObject()[right].toDouble(), 1615*pi) &&
                  near(report["volume"].toDouble(), volume*pi), "bad regeneration report");
      };
      accept("resize", sketchId, true, 6643);
      check(prior == snapshot(), "resize preview committed");
      step("预演放大左环、缩小右盘，检查两个体域和三项特征");
      accept("resize", sketchId, false, 6643);
      history();
      verify(5028, 1615);
      step("提交新半径，重建贯穿孔和双盲孔，体域名称保持不变");
      check(save_project(project_path_) && load_project(project_path_), "reopen pair");
      auto reopened = call("cae_session_get", {});
      scope["session_id"] = reopened["session_id"];
      scope["project_uuid"] = reopened["project_uuid"];
      history();
      verify(5028, 1615);
      model_tree_->setCurrentItem(model_tree_adapter_->item_for_id(core::ObjectId(partId)));
      module_tabs_->setCurrentIndex(1);
      part_tree_->expandAll();
      flush();
      step("保存重开，按原编号读回两次切削的目标体域");
      allow_model_writes_->setChecked(true);
      accept("bore", first["sketch_id"].toString(), false, 6573);
      history();
      verify(4958, 1615);
      step("扩大左环贯穿孔，再次确认双盲孔和右盘未被误改");
      allow_model_writes_->setChecked(false);
      server.closeWriteChannel();
      check(server.waitForFinished(), "MCP exit");
      qInfo("E07AI PASS MCP nested profiles, per-cell cuts, reverse order, dry run, ownership guards, linked regeneration and reopen");
      qInfo("native_multi_cell_contract PASS");
      return;
    }
    if (faceTurn || mode == NativeTour::Machining) {
      const QString faces = "cae_part_faces", machine = "cae_part_machine";
      for (const auto &name : {faces, machine})
        check(state["capabilities"].toArray().contains(name), "missing " + name);
      QFile sample(splitShell ? ":/examples/mcp/split.json" : hybrid ? ":/examples/mcp/hybrid.json" : faceTurn ? ":/examples/mcp/turn.json" : ":/examples/mcp/machine.json");
      check(sample.open(QIODevice::ReadOnly), "missing machining fixture");
      const auto data = QJsonDocument::fromJson(sample.readAll()).object();
      auto base = write(draw, data["base"].toObject());
      auto plate = data["extrude"].toObject();
      plate["sketch_id"] = base["sketch_id"];
      auto made = write(extrude, plate);
      const auto partId = made["part_id"].toString();
      auto read = [&](QString id) {
        auto args = scope;
        args["object_id"] = id;
        auto list = call("cae_model_read", args)["objects"].toArray();
        check(list.size() == 1 && list.first().toObject()["object_id"] == id,
              "missing " + id);
        return list.first().toObject();
      };
      auto params = [&](QString id) { return read(id)["params"].toObject(); };
      auto revision = [&] { return call("cae_session_get", {}).value("model_revision").toInteger(); };
      auto snapshot = [&] {
        return QJsonObject{{"revision", revision()}, {"objects", call("cae_model_read", scope)["objects"]},
                           {"mesh", viewer_->current_file()}, {"dirty", project_dirty_},
                           {"files", QJsonArray::fromStringList(
                               QDir(QFileInfo(project_path_).dir().filePath("features"))
                                   .entryList(QDir::Files))}};
      };
      const double pi = std::acos(-1.);
      auto near = [](double a, double b) { return std::abs(a - b) < 1.e-5; };
      auto verifyBody = [&](double volume) {
        const auto part = params(partId);
        check(QFileInfo::exists(part["mesh"].toString()), "missing mesh");
#ifdef GMP_ENABLE_GMSH_GUI
        BRep_Builder builder;
        TopoDS_Shape solid;
        GProp_GProps props;
        const auto path = part["brep"].toString();
        check(BRepTools::Read(solid, path.toUtf8().constData(), builder), "part BREP");
        BRepGProp::VolumeProperties(solid, props);
        check(near(props.Mass(), volume),
              QString("BREP volume %1 vs %2").arg(props.Mass()).arg(volume));
        qInfo("E07AH PASS BREP volume %.9f mm3", props.Mass());
#endif
      };
      verifyBody(40000);
      step("在当前工程创建八十乘五十毫米的安装板，厚十毫米");
      auto listFaces = [&](int limit = 50) {
        auto args = scope;
        args["part_id"] = partId;
        args["limit"] = limit;
        QJsonArray result;
        const auto version = revision();
        for (;;) {
          args["offset"] = result.size();
          const auto page = call(faces, args);
          check(page["model_revision"].toInteger() == version && page["part_id"] == partId,
                "unstable face query");
          for (auto f : page["faces"].toArray()) {
            check(f.toObject()["face_id"].toInt() == result.size() + 1, "face order");
            result.append(f);
          }
          if (!page.contains("next_offset")) {
            check(result.size() == page["face_count"].toInt(), "face count");
            break;
          }
          check(page["next_offset"].toInt() == result.size() && page["faces"].toArray().size() == limit,
                "face cursor");
        }
        return result;
      };
      auto plane = [&](QJsonArray list, int axis, double sign, double coordinate) {
        QJsonObject match;
        for (auto entry : list) {
          const auto f = entry.toObject();
          if (f["type"] == "plane" &&
              near(f["normal"].toArray()[axis].toDouble(), sign) &&
              near(f["origin"].toArray()[axis].toDouble(), coordinate) &&
              f["area"].toDouble() > match.value("area").toDouble())
            match = f;
        }
        check(!match.empty(), QString("no plane at %1").arg(coordinate));
        return match;
      };
      auto operation = [&](QString name, QJsonObject f) {
        auto args = data[name].toObject();
        args["part_id"] = partId;
        args["face_id"] = f["face_id"];
        return args;
      };
      check(save_project(project_path_), "save stock");
      allow_model_writes_->setChecked(false);
      const auto before = snapshot();
      auto list = listFaces(2);
      auto top = plane(list, 2, 1, 10);
      check(list.size() == 6 && near(top["area"].toDouble(), 4000.) &&
                top["straight_edges"].toArray().size() == 4 &&
                top["cell_groups"].toArray().size() == 1, "top face");
      auto hole = operation("hole", top);
      for (auto value : top["straight_edges"].toArray()) {
        const auto e = value.toObject();
        if (near(e["start"].toArray()[0].toDouble(), 40) &&
            near(e["end"].toArray()[0].toDouble(), 40))
          hole["edge_id"] = e["edge_id"];
      }
      check(hole.contains("edge_id"), "no right edge");
      if (faceTurn) {
        auto add = operation("add", top);
        add["edge_id"] = hole["edge_id"];
        write(machine,add,"READ_ONLY");
        allow_model_writes_->setChecked(true);
        auto invalid = add;
        invalid["pitch"] = -1;
        write(machine,invalid,"MACHINING_FAILED");
        invalid = add;
        invalid["depth"] = 5.;
        write(machine,invalid,"MACHINING_FAILED");
        invalid = add;
        invalid["axis_entity_id"] = 2;
        write(machine,invalid,"MACHINING_FAILED");
        check(snapshot()==before,"invalid revolutions published");
        mark("选取顶面和右边，校验旋转轴与参数冲突保护");
        viewer_->orbit_camera(24,25,1.);
        hold(3300);
        auto execute = [&](QJsonObject args, double expected, double advance, bool publish) {
          auto prior = snapshot();
          args["dry_run"] = true;
          const auto preview = write(machine,args);
          qInfo("E07AV preview %s volume %.9g expected %.9g travel %.9g",
                qPrintable(args["operation"].toString()),preview["volume"].toDouble(),expected,
                preview["axial_travel"].toDouble());
          check(snapshot()==prior && preview["axis_entity_id"]==1 &&
                preview["angle_deg"]==args["angle_deg"] && preview["axial_travel"]==advance &&
                std::abs(preview["volume"].toDouble()-expected)<.01, "wrong revolution preview");
          if (!publish) return preview;
          args.remove("dry_run");
          auto receipt = write(machine,args);
          auto fields = params(receipt["feature_id"].toString());
          check(fields["axis_entity_id"]==1 && fields["angle_deg"]==args["angle_deg"] &&
                fields["pitch"]==12 && receipt["volume"]==preview["volume"] &&
                !receipt["sketch_id"].toString().isEmpty(),"published different result");
          return receipt;
        };
        if (hybrid) {
          mark("先在顶面旋转开放线段，保留六毫米共享边");
          auto run = [&](QJsonObject op, double volume, double area) {
            auto prior = snapshot();
            op["dry_run"] = true;
            auto test = write(machine,op);
            qInfo("%s preview %s volume %.10f vs %.10f shell %.10f vs %.10f",
                  splitShell ? "E07AX" : "E07AW", qPrintable(op["operation"].toString()),test["volume"].toDouble(),volume,
                  test["shell_area"].toDouble(),area);
            check(snapshot()==prior && std::abs(test["volume"].toDouble()-volume)<.01 &&
                  std::abs(test["shell_area"].toDouble()-area)<.005,"hybrid preview mismatch");
            op.remove("dry_run");
            auto result = write(machine,op);
            check(result["shell_area"]==test["shell_area"] && result["volume"]==test["volume"] &&
                  result["shell_face_count"]==test["shell_face_count"] &&
                  result["cells"]==1 && result["shell_groups"].toArray().size()==1, "preview differs");
            return result;
          };
          const auto sheet = run(operation("shell",top),40000.,54*pi);
          const auto group = sheet["shell_groups"].toArray().first().toString();
          auto checkGroups = [&](const QJsonObject &result, int expectedFaces = 1) {
            check(result["shell_groups"]==sheet["shell_groups"] && result["cell_groups"]==sheet["cell_groups"],
                  "physical group lost");
            int matches=0;
            double totalArea=0.;
            QSet<QString> regions;
            for (const auto &item : listFaces(5)) {
              auto obj = item.toObject();
              if (obj["shell_group"]!=group) continue;
              check(obj["cell_groups"].toArray().empty() && obj["area"].toDouble()>0,
                    "wrong shell owner or area");
              auto region = obj["shell_region"].toString();
              check(!region.isEmpty() && !regions.contains(region) &&
                        !obj.contains("effective_section_id"),
                    "duplicate or assigned shell region");
              regions.insert(region);
              totalArea+=obj["area"].toDouble();
              ++matches;
            }
            const auto summary = call(faces,QJsonObject{{"session_id",scope["session_id"]},
                {"project_uuid",scope["project_uuid"]},{"part_id",partId},{"limit",1}});
            check(summary["shell_face_count"]==expectedFaces &&
                  summary["shell_groups"]==sheet["shell_groups"] &&
                  std::abs(summary["shell_area"].toDouble()-totalArea)<.01,"face summary");
            check(matches==expectedFaces && result["shell_face_count"]==expectedFaces &&
                  std::abs(totalArea-result["shell_area"].toDouble())<.01, "missing named shell");
            if (splitShell)
              qInfo("E07AX faces %d summed area %.9f",matches,totalArea);
          };
          checkGroups(sheet);
          viewer_->orbit_camera(35,24,1.);
          hold(3500);
          mark("重新查面与定向边，沿路径法向旋转加料九十度");
          top=plane(listFaces(),2,1,10);
          auto tilted=operation("add",top);
          for (auto e : top["straight_edges"].toArray()) {
            auto edge=e.toObject();
            if (near(edge["start"].toArray()[0].toDouble(),40) &&
                near(edge["end"].toArray()[0].toDouble(),40))
              tilted["edge_id"]=edge["edge_id"];
          }
          // Rectangular profile: the tilted starting plane clips a wedge
          // inside the plate. Integrate the lost angle at each radius;
          // the full helical volume would count that wedge twice.
          const double rise=12./(2*pi), speed=std::hypot(10.,rise);
          const double sn=rise/speed, cs=10./speed;
          double wedge=0;
          for (int i=0; i<1024; ++i) {
            const double r=8.+4.*(i+.5)/1024., a=2.*sn/r;
            wedge+=(r*cs+rise*sn)*(2.*std::atan(a)-std::log1p(a*a)*r/(2.*sn))*4./1024.;
          }
          const double bossVolume=40000.+16*speed*pi/2.-wedge;
          const double finalVolume=40000.+16*speed*pi/4.;
          const auto boss=run(tilted,bossVolume,54*pi);
          checkGroups(boss);
          check(params(boss["feature_id"].toString())["normal_to_path"].toBool(),"tilt lost");
          viewer_->orbit_camera(-26,35,1.2);
          hold(3400);
          mark("向内旋转切削四十五度，核对倾斜起始截面扣量");
          auto slot=run(operation("cut",plane(listFaces(),2,1,10)),finalVolume,54*pi);
          checkGroups(slot);
          viewer_->orbit_camera(22,28,1.2);
          hold(3450);
          mark("试切壳面中部，检查分成两片时整笔回退");
          auto trim=operation("trim",plane(listFaces(),2,1,10));
          auto split=trim;
          split["entities"]=QJsonArray{QJsonObject{{"type","rectangle"},{"points",data["split"]}}};
          auto previous=snapshot();
          auto failure=write(machine,split,"MACHINING_FAILED");
          qInfo().noquote()<<(splitShell ? "E07AX split" : "E07AW split")<<failure["error"].toString();
          check(previous==snapshot() && failure["error"].toString().contains("壳面"), "split not rejected");
          hold(3400);
          if (splitShell) {
            auto request = [&](QString points) {
              auto args = operation("trim",plane(listFaces(),2,1,10));
              args["entities"]=QJsonArray{QJsonObject{{"type","rectangle"},{"points",data[points]}}};
              args["allow_shell_split"]=true;
              return args;
            };
            mark("允许拆分，预演并提交第一条槽，两片沿用原组");
            auto first=request("split");
            first["allow_shell_split"]="true";
            write(machine,first,"MACHINING_FAILED");
            check(snapshot()==previous, "invalid split flag changed part");
            checkGroups(run(request("split"),finalVolume,49.5*pi),2);
            viewer_->orbit_camera(-35,18,1.3);
            hold(3300);
            mark("第二次切削，分页核对三片壳面和原体域");
            const auto second = run(request("second"), finalVolume, 45 * pi);
            const auto mapped = second["shell_region_map"].toObject();
            check(mapped.size() == 1 &&
                      mapped.begin().value().toArray().size() == 2 &&
                      second["shell_regions"].toArray().size() == 3,
                  "missing split mapping");
            checkGroups(second, 3);
            qInfo("E07AZ PASS stdio machine one parent to two children, three "
                  "unique face regions");
            hold(3400);
            // Shorten the second slot to a notch. Both old faces now
            // overlap one connected region. Extending it restores the split.
            auto resizeSlot = [&](double x, int count, double area) {
              const QList<QJsonArray> corners{
                  {-2, 1.5}, {x, 1.5}, {x, 2}, {-2, 2}};
              QJsonArray operations;
              for (int i = 0; i < 4; ++i) {
                QJsonObject line{
                    {"type", "line"},
                    {"points", QJsonArray{corners[i], corners[(i + 1) % 4]}}};
                operations.append(QJsonObject{{"op", "replace"},
                                              {"entity_id", i + 1},
                                              {"geometry", line}});
              }
              QJsonObject args{{"sketch_id", second["sketch_id"]},
                               {"operations", operations},
                               {"regenerate", true},
                               {"dry_run", true}};
              auto state = snapshot();
              auto preview = write("cae_sketch_edit", args)["regeneration"]
                                 .toArray()
                                 .first()
                                 .toObject();
              check(state == snapshot() &&
                        preview["shell_regions"].toArray().size() == count &&
                        std::abs(preview["shell_area"].toDouble() - area) <
                            .005,
                    "notch preview");
              args.remove("dry_run");
              auto result = write("cae_sketch_edit", args)["regeneration"]
                                .toArray()
                                .first()
                                .toObject();
              check(result == preview, "notch receipt mismatch");
              checkGroups(result, count);
              return result;
            };
            const auto joined =
                resizeSlot(15, 2, 45 * pi + 9 * std::acos(15. / 18.));
            const auto parents = joined["shell_region_map"].toObject();
            check(parents.size() == 2 &&
                      parents.begin().value().toArray().size() == 1 &&
                      parents.begin().value() ==
                          parents.value(parents.keys().last()),
                  "two to one map");
            const auto restored = resizeSlot(20, 3, 45 * pi);
            const auto changes = restored["shell_region_map"].toObject();
            check(
                changes.size() == 1 &&
                    changes.contains(
                        parents.begin().value().toArray().first().toString()) &&
                    changes.begin().value().toArray().size() == 2 &&
                    restored["shell_regions"] == second["shell_regions"],
                "one to two map");
            qInfo("E07BB PASS stdio notch 3->2->3 preview and commit, maps and "
                  "original face IDs");
            mark("尝试移除全部壳面，核对拒绝后文件和版本不变");
            auto beforeErase = snapshot();
            const auto rejected =
                write(machine, request("erase"), "MACHINING_FAILED");
            check(rejected["error"].toString().contains("壳面") &&
                      beforeErase == snapshot(),
                  "shell removal not protected");
            hold(3400);
            mark("延长源线段，预演并重建六个关联特征");
          } else {
            mark("只修剪壳面外缘，核对面积减半、实体不变");
            auto cropped=run(trim,finalVolume,27*pi);
            checkGroups(cropped);
            viewer_->orbit_camera(-35,18,1.3);
            hold(3400);
            mark("修改源线段，预演并重建五个关联特征");
          }
          const double finalArea = (splitShell ? 54. : 36.)*pi;
          QJsonObject replacement{{"op","replace"},{"entity_id",2},{"geometry",data["resize"]}};
          QJsonObject edit{{"sketch_id",sheet["sketch_id"]},{"regenerate",true},
                           {"operations",QJsonArray{replacement}},{"dry_run",true}};
          previous=snapshot();
          auto rebuild=write("cae_sketch_edit",edit)["regeneration"].toArray().first().toObject();
          check(snapshot()==previous && rebuild["feature_ids"].toArray().size()==(splitShell ? 6 : 5) &&
                std::abs(rebuild["shell_area"].toDouble()-finalArea)<.005,"hybrid replay preview");
          edit.remove("dry_run");
          const auto done=write("cae_sketch_edit",edit)["regeneration"].toArray().first().toObject();
          if (splitShell) {
            const auto ids = rebuild["shell_regions"].toArray();
            check(ids.size() == 3 && ids == done["shell_regions"].toArray() &&
                      done["shell_region_map"].isObject() &&
                      done["shell_region_map"] == rebuild["shell_region_map"],
                  "inconsistent shell replay receipt");
            qInfo("E07BA PASS stdio sketch regeneration preview and commit, three shell regions");
          }
          checkGroups(done,splitShell ? 3 : 1);
          check(std::abs(done["volume"].toDouble()-finalVolume)<.01 &&
                std::abs(done["shell_area"].toDouble()-finalArea)<.005,"wrong rebuilt shape");
          hold(3500);
          mark(splitShell ? "重开后核对三片壳与实体共用六毫米边" : "保存重开，复核面组、体域和五点五毫米共享边");
          check(save_project(project_path_) && load_project(project_path_),"reopen hybrid");
          auto current=call("cae_session_get",{});
          scope["session_id"]=current["session_id"];
          scope["project_uuid"]=current["project_uuid"];
          checkGroups(done,splitShell ? 3 : 1);
          check(params(partId)["shell_groups"]==group,"shell name lost");
#ifdef GMP_ENABLE_GMSH_GUI
          BRep_Builder builder;
          TopoDS_Shape body;
          check(BRepTools::Read(body,params(partId)["brep"].toString().toUtf8().constData(),builder),
                "missing hybrid BREP");
          double length=0.;
          for (TopExp_Explorer f(body,TopAbs_FACE,TopAbs_SOLID);f.More();f.Next())
            for (TopExp_Explorer e(f.Current(),TopAbs_EDGE);e.More();e.Next()) {
              bool common=false;
              for (TopExp_Explorer v(body,TopAbs_SOLID);v.More();v.Next())
                for (TopExp_Explorer it(v.Current(),TopAbs_EDGE);it.More();it.Next())
                  common |= it.Current().IsSame(e.Current());
              if (common) {
                GProp_GProps props;
                BRepGProp::LinearProperties(e.Current(),props);
                length+=props.Mass();
              }
            }
          qInfo("%s shared edge %.10f, wedge %.10f",splitShell ? "E07AX" : "E07AW",length,wedge);
          check(near(length,splitShell ? 6. : 5.5),"hybrid edge lost");
#endif
          viewer_->orbit_camera(34,26,1.2);
          hold(3500);
          server.closeWriteChannel();
          check(server.waitForFinished(),"stdio shutdown");
          if (splitShell) {
            qInfo("E07AX PASS two split cuts, rollback, linked sketch regeneration, group recovery");
            qInfo("native_shell_split_contract PASS");
            return;
          }
          qInfo("E07AW PASS MCP retained faces, tilted boss and cut, shell trim, split rollback and replay");
          qInfo("native_hybrid_revolution_contract PASS");
          return;
        }
        mark("预演反向螺距切削，核对去料量并保留原板");
        execute(operation("cut",top),40000.-40*pi,-1.5,false);
        auto retained = add;
        retained["keep_internal"] = true;
        check(execute(retained,40000.+80*pi,3.,false)["cells"]==2,"internal boundary lost");
        hold(3400);
        mark("旋转加料九十度，沿轴平移三毫米");
        auto boss = execute(add,40000.+80*pi,3.,true);
        viewer_->orbit_camera(28,38,1.35);
        hold(3350);
        mark("重新查面，提交四十五度切削并核对净体积");
        auto slot = execute(operation("cut",plane(listFaces(),2,1,10)),40000.+40*pi,-1.5,true);
        check(slot["parent_feature_ids"].toArray().contains(boss["feature_id"]),"missing boss");
        viewer_->orbit_camera(-15,21,1.12);
        hold(3600);
        mark("在同一部件追加旋转壳，保留与顶面的交线");
        auto skin = operation("shell",plane(listFaces(),2,1,10));
        skin["keep_internal"] = true;
        auto sheet = execute(skin,40000.+40*pi,3.,true);
        const auto area = sheet["shell_area"].toDouble();
        check(std::abs(area-54*pi)<.005 && sheet["shell_groups"].toArray().size()==1 &&
              sheet["parent_feature_ids"].toArray().contains(slot["feature_id"]), "shell area or parent");
        viewer_->orbit_camera(40,21,1.18);
        hold(3500);
        mark("保存重开，检查加工顺序、面组与原生草图");
        check(save_project(project_path_) && load_project(project_path_), "reopen");
        auto current = call("cae_session_get",{});
        scope["session_id"] = current["session_id"];
        scope["project_uuid"] = current["project_uuid"];
        auto f = params(sheet["feature_id"].toString());
        check(f["keep_internal"].toBool() && f["pitch"]==12 && f["angle_deg"]==-90 &&
              params(partId)["shell_groups"]==sheet["shell_groups"].toArray().first() &&
              read(sheet["sketch_id"].toString())["name"]==f["sketch"],"reopen shell data");
#ifdef GMP_ENABLE_GMSH_GUI
        BRep_Builder builder;
        TopoDS_Shape model;
        check(BRepTools::Read(model,params(partId)["brep"].toString().toUtf8().constData(),builder),
              "missing hybrid geometry");
        double commonLength = 0.;
        for (TopExp_Explorer s(model,TopAbs_FACE,TopAbs_SOLID);s.More();s.Next())
          for (TopExp_Explorer e(s.Current(),TopAbs_EDGE);e.More();e.Next()) {
            bool shared = false;
            for (TopExp_Explorer b(model,TopAbs_SOLID);b.More();b.Next())
              for (TopExp_Explorer edge(b.Current(),TopAbs_EDGE);edge.More();edge.Next())
                shared |= edge.Current().IsSame(e.Current());
            if (shared) {
              GProp_GProps props;
              BRepGProp::LinearProperties(e.Current(),props);
              commonLength += props.Mass();
            }
          }
        qInfo("E07AV shared edge length %.9g",commonLength);
        check(near(commonLength,6.),"lost retained boundary");
#endif
        viewer_->orbit_camera(26,35,1.25);
        hold(3700);
        server.closeWriteChannel();
        check(server.waitForFinished(),"stdio shutdown");
        qInfo("E07AV PASS MCP add, cut and retained interface previews, shell area %.9g, reopen",area);
        qInfo("native_face_revolution_contract PASS");
        return;
      }
      write(machine, hole, "READ_ONLY");
      allow_model_writes_->setChecked(true);
      step("只读分页检查六个面，选择顶面及右侧直边");
      const auto bad = [&](QString field, QJsonValue value, QString code) {
        auto args = hole;
        args[field] = value;
        write(machine, args, code);
      };
      bad("origin", QJsonArray{0,0,9}, "MACHINING_FAILED");
      bad("face_id", 999, "MACHINING_FAILED");
      bad("edge_id", 999, "MACHINING_FAILED");
      bad("target_groups", QJsonArray{"missing"}, "MACHINING_FAILED");
      bad("flip", true, "MACHINING_FAILED");
      bad("depth", 2, "MACHINING_FAILED");
      bad("entities", QJsonArray{QJsonObject{{"type","line"},
          {"points", QJsonArray{QJsonArray{0,0},QJsonArray{10,0}}}}}, "INVALID_SKETCH");
      check(snapshot() == before, "invalid machining modified stock");
      step("拒绝错误面、离面原点、反向空切及开放轮廓，原板保持不变");
      auto cutPreview = hole;
      cutPreview["dry_run"] = true;
      double expected = 40000 - 250 * pi;
      auto preview = write(machine, cutPreview);
      check(near(preview["volume"].toDouble(), expected) && !preview.contains("sketch_id") &&
                !preview.contains("feature_id") && near(preview["x_axis"].toArray()[0].toDouble(), 1) &&
                near(preview["y_axis"].toArray()[1].toDouble(), 1) && before == snapshot(),
            "through cut preview");
      step("预演半径五毫米的贯穿孔，核对方向和预计体积");
      QJsonArray history{made["feature_id"]};
      auto commit = [&](QJsonObject args, QString type, double volume) {
        auto prior = revision();
        for (const auto &key : scope.keys())
          args[key] = scope.value(key);
        args["request_id"] = QString("machine-%1").arg(prior);
        args["expected_revision"] = prior;
        const auto result = call(machine, args);
        const auto feature = result["feature_id"].toString();
        const auto sketch = result["sketch_id"].toString();
        auto fp = params(feature);
        check(!feature.isEmpty() && !sketch.isEmpty() && result["part_id"] == partId &&
                  near(result["volume"].toDouble(), volume) && result["cells"] == 1 &&
                  fp["type"] == type && fp["sketch"] == read(sketch)["name"] &&
                  fp["parent_feature"] == read(history.last().toString())["name"] &&
                  params(partId)["feature"] == read(feature)["name"], "feature linkage");
        history.append(feature);
        check(call(machine, args)["replayed"].toBool() && revision() == prior + 1,
              "duplicate machining");
        args["request_id"] = QString("stale-%1").arg(prior);
        call(machine, args, "REVISION_CONFLICT");
        verifyBody(volume);
        return sketch;
      };
      const auto holeId = commit(hole, "CutExtrude", expected);
      step("正式切削，检查新草图、切削特征和原部件编号");
      list = listFaces();
      auto slot = operation("slot", plane(list, 0, 1, 40));
      bool rejected = false;
      for (auto item : list)
        if (item.toObject()["type"] == "cylinder") {
          write(machine, operation("slot", item.toObject()), "MACHINING_FAILED");
          rejected = true;
          break;
        }
      check(rejected, "no cylindrical face");
      expected -= 192;
      auto slotId = commit(slot, "CutExtrude", expected);
      check(read(slotId)["sketch"].toObject()["entities"].toArray().size() == 4, "slot profile");
      step("改选右侧平面并指定原点，盲切四毫米深的矩形槽");
      auto source = write(draw, data["boss_profile"].toObject());
      auto boss = operation("boss", plane(listFaces(), 2, 1, 10));
      boss["profile_id"] = source["sketch_id"];
      step("绘制偏心圆，作为加料轮廓，保留独立源草图");
      expected += 144 * pi;
      auto bossId = commit(boss, "SolidExtrude", expected);
      check(bossId != source["sketch_id"].toString() &&
                read(bossId)["sketch"] == read(source["sketch_id"].toString())["sketch"],
            "profile copy");
      step("顶面加料四毫米，生成半径六毫米的圆形凸台");
      list = listFaces();
      auto cap = plane(list, 2, 1, 14);
      check(near(cap["origin"].toArray()[0].toDouble(), 20.), "boss center");
      auto bore = operation("bore", cap);
      bore["target_face_id"] = plane(list, 2, -1, 0)["face_id"];
      auto next = operation("bore", cap);
      next["end_condition"] = "next_face";
      next["dry_run"] = true;
      expected -= 56 * pi;
      check(near(write(machine, next)["volume"].toDouble(), expected), "next face");
      commit(bore, "CutExtrude", expected);
      step("预演到下一面，再指定底面，沿凸台轴线切出小孔");
      auto common = operation("intersect", plane(listFaces(), 2, 1, 14));
      common["dry_run"] = true;
      const auto saved = snapshot();
      auto clipped = write(machine, common);
      check(near(clipped["volume"].toDouble(), 72*46*10 - (250-144+56)*pi) &&
                snapshot() == saved, "intersection preview");
      step("预演矩形求交，检查体积和当前实体未改变");
      auto changed = write("cae_sketch_edit", {{"sketch_id", holeId},
          {"operations", data["resize"]}, {"regenerate", true}});
      auto receipts = changed["regeneration"].toArray();
      expected -= 110 * pi;
      check(receipts.size() == 1 && receipts.first().toObject()["feature_ids"].toArray() == history,
            "history after profile edit");
      verifyBody(expected);
      step("把首孔改为半径六毫米，连同槽、凸台和小孔一起重建");
      check(save_project(project_path_) && load_project(project_path_), "reopen");
      auto reopened = call("cae_session_get", {});
      scope["session_id"] = reopened["session_id"];
      scope["project_uuid"] = reopened["project_uuid"];
      verifyBody(expected);
      check(params(partId)["brep"] == params(history.last().toString())["brep"] &&
                near(read(holeId)["sketch"].toObject()["entities"].toArray().first().toObject()["radius"].toDouble(), 6),
            "lost feature on reopen");
      model_tree_->setCurrentItem(model_tree_adapter_->item_for_id(core::ObjectId(partId)));
      module_tabs_->setCurrentIndex(1);
      part_tree_->expandAll();
      flush();
      step("保存重开，读回五项特征的最终实体与首孔半径");
      allow_model_writes_->setChecked(false);
      server.closeWriteChannel();
      check(server.waitForFinished(), "MCP process exit");
      qInfo("E07AH PASS MCP 54 tools, read-only faces, edge frame, blind, through all, next face, up to face, profile copy, add, intersection preview, stale guard, replay, regenerate and reopen");
      qInfo("native_part_machine_contract PASS");
      return;
    }
    if (mode == NativeTour::SketchRebuild || mode == NativeTour::SketchKeep) {
      const QString edit = "cae_sketch_edit";
      QFile input(":/examples/mcp/shared.json");
      check(input.open(QIODevice::ReadOnly), "missing shared example");
      const auto data = QJsonDocument::fromJson(input.readAll()).object();
      const auto id = write(draw, data["draw"].toObject())["sketch_id"].toString();
      auto readObject = [&](QString key) {
        auto args = scope;
        args["object_id"] = key;
        auto objects = call("cae_model_read", args)["objects"].toArray();
        check(!key.isEmpty() && objects.size() == 1 &&
                  objects.first().toObject()["object_id"] == key, "MCP object " + key);
        return objects.first().toObject();
      };
      auto request = [&](QString key) {
        return QJsonObject{{"sketch_id", id}, {"operations", data[key]},
                           {"regenerate", true}};
      };
      write(edit, request("widen"), "SKETCH_NOT_LINKED");
      step("画一百乘五十毫米的矩形，核对四条边和草图编号");
      QStringList parts, features;
      for (auto input : data["parts"].toArray()) {
        auto args = input.toObject();
        args["sketch_id"] = id;
        auto result = write(extrude, args);
        parts << result["part_id"].toString();
        features << result["feature_id"].toString();
        check(readObject(features.last())["params"].toObject()["sketch"] == "Shared",
              "unlinked extrusion");
      }
      check(parts.size() == 2 && parts[0] != parts[1], "missing shared parts");
      step("共用一张草图，向上拉伸五毫米，向下拉伸三毫米");
      auto click = [&](QWidget *widget, QPoint p, Qt::MouseButton b = Qt::LeftButton) {
        const auto global = widget->mapToGlobal(p);
        pointer = mapFromGlobal(global);
        for (auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
          QMouseEvent e(type, p, global, b,
                        type == QEvent::MouseButtonPress ? b : Qt::NoButton,
                        Qt::NoModifier);
          QApplication::sendEvent(widget, &e);
        }
        flush();
      };
      auto button = [&](QString name) {
        for (auto btn : findChildren<QAbstractButton *>(name))
          if (btn->isVisible() && btn->isEnabled()) {
            click(btn, btn->rect().center());
            return;
          }
        check(false, "missing " + name);
      };
      button("cellPartition");
      auto list = findChild<QListWidget *>("partitionMethods");
      check(list && list->isVisible() && list->item(0), "partition dialog");
      hold(700);
      click(list->viewport(), list->visualItemRect(list->item(0)).center());
      button("suggestPlane");
      step("选择下板，按最长方向推荐中面，预览切分位置");
      button("createPartition");
      auto last = find_root_item("Features")->child(2);
      check(last, "missing partition");
      features << model_tree_adapter_->id_for_item(last).toString();
      auto params = [&](QString key) { return readObject(key)["params"].toObject(); };
      auto cells = params(parts.last())["cell_groups"].toString();
      check(params(features.last())["type"] == "Partition" &&
                cells.split(' ', Qt::SkipEmptyParts).size() == 2,
            "lower plate split");
      step("确认切分，记录两个体域名称和三个特征编号");
      auto revision = [&]() { return call("cae_session_get", {}).value("model_revision").toInteger(); };
      auto snapshot = [&]() {
        QJsonArray objects;
        for (const auto &key : QStringList{id} + parts + features)
          objects.append(readObject(key));
        return QJsonObject{{"revision", revision()}, {"objects", objects},
                           {"dirty", project_dirty_},
                           {"mesh", viewer_->current_file()},
                           {"files", QJsonArray::fromStringList(
                                QDir(QFileInfo(project_path_).dir().filePath("features"))
                                    .entryList(QDir::Files))}};
      };
      if (mode == NativeTour::SketchKeep) {
#ifdef GMP_ENABLE_VTK_VIEWER
        auto more = [&](int x, int index) {
          button("cellPartition");
          auto methods = findChild<QListWidget *>("partitionMethods");
          check(methods && methods->isVisible() && methods->item(0), "second partition");
          click(methods->viewport(), methods->visualItemRect(methods->item(0)).center());
          auto surface = viewer_->findChild<QWidget *>("sketchSurface");
          check(surface, "missing cell selection surface");
          auto renderer = viewer_->renderer_;
          renderer->SetWorldPoint(x, 0, -1.5, 1);
          renderer->WorldToDisplay();
          auto point = renderer->GetDisplayPoint();
          auto size = viewer_->render_window_->GetSize();
          const QPoint pos(qRound(point[0] * surface->width() / size[0]),
                           qRound((size[1] - 1 - point[1]) * surface->height() / size[1]));
          click(surface, pos);
          hold(390);
          click(surface, pos, Qt::MiddleButton);
          button("suggestPlane");
          hold(550);
          button("createPartition");
          auto child = find_root_item("Features")->child(index);
          check(child, "missing child " + QString::number(index));
          features << model_tree_adapter_->id_for_item(child).toString();
          check(params(features.last())["parent_feature"] == readObject(features[index-1])["name"],
                "missing parent");
        };
        more(-25, 3);
        more(25, 4);
        check(params(parts.last())["cell_groups"].toString().split(' ').size() == 4,
              "expected four cells");
        step("依次切分左右体域，下板得到四个体域和三级切分历史");
        auto rowFor = [&](const QString &key) {
          for (QTreeWidgetItemIterator it(part_tree_); *it; ++it)
            if ((*it)->data(0, Qt::UserRole).toString() == key)
              return *it;
          return static_cast<QTreeWidgetItem *>(nullptr);
        };
        auto showTree = [&] {
          model_tree_->setCurrentItem(model_tree_adapter_->item_for_id(core::ObjectId(parts.last())));
          module_tabs_->setCurrentIndex(1);
          part_tree_->expandAll();
          if (auto row = rowFor(features[3]))
            part_tree_->scrollToItem(row);
          flush();
        };
        showTree();
        auto manual = model_tree_adapter_->item_for_id(core::ObjectId(features.last()));
        check(manual && rowFor(features.last()), "missing manual feature");
        part_tree_->setCurrentItem(rowFor(features.last()));
        QTimer accept;
        accept.setSingleShot(true);
        connect(&accept, &QTimer::timeout, this, [&] {
          if (auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            box->button(QMessageBox::Yes)->click();
        });
        accept.start(filming ? 950 : 60);
        feature_action_(manual, "suppress");
        showTree();
        auto checkManual = [&] {
          auto d = params(features.last());
          check(d["suppressed"].toBool() && !d["regeneration_failed"].toBool(),
                "manual suppression lost");
        };
        checkManual();
        auto groups = [&] {
          auto values = params(parts.last())["cell_groups"].toString().split(' ', Qt::SkipEmptyParts);
          values.sort();
          return values;
        };
        auto original = groups();
        check(original.size() == 3 && save_project(project_path_), "manual suppression");
        step("手工抑制最后一道切分，下板保留三个体域");
        const auto before = snapshot();
        auto miss = request("miss");
        auto error = write(edit, miss, "REGENERATION_FAILED");
        const QJsonArray ids{features[2], features[3]};
        check(error["failed_feature_id"] == features[2] &&
                  error["required_suppression_ids"].toArray() == ids && snapshot() == before,
              "wrong failure impact " + QString::fromUtf8(QJsonDocument(error).toJson()));
        step("移出原切面，默认撤销，两项受影响的特征由回执列出");
        auto keep = miss;
        keep["keep_changes_for"] = QJsonArray{features[2]};
        auto incomplete = write(edit, keep, "REGENERATION_FAILED");
        check(incomplete["required_suppression_ids"].toArray() == ids, "missing dependent");
        keep["keep_changes_for"] = QJsonArray{features[2], features[2]};
        write(edit, keep, "INVALID_FIELD");
        keep["keep_changes_for"] = QJsonArray{features[2], features[3], features[4]};
        write(edit, keep, "SUPPRESSION_MISMATCH");
        keep["keep_changes_for"] = ids;
        keep["regenerate"] = false;
        write(edit, keep, "INVALID_FIELD");
        keep["regenerate"] = true;
        auto open = keep;
        open["operations"] = QJsonArray{data["miss"].toArray().first()};
        auto baseError = write(edit, open, "REGENERATION_FAILED");
        check(!baseError.contains("required_suppression_ids") && snapshot() == before,
              "base suppression or changed source");
        step("拒绝漏选、重复或多选，基本特征失败时仍整批撤销");
        auto receipt = [&](const QJsonObject &result, bool resumed) {
          const auto reports = result["regeneration"].toArray();
          check(reports.size() == 2, "missing reports");
          const auto upper = reports.first().toObject(), lower = reports.last().toObject();
          const auto expected = resumed ? QJsonArray{features[1], features[2], features[3]}
                                        : QJsonArray{features[1]};
          auto failures = lower["failures"].toArray();
          check(upper["part_id"] == parts.first() && lower["part_id"] == parts.last() &&
                    upper["suppressed_feature_ids"].toArray().empty() &&
                    lower["feature_ids"].toArray() == expected &&
                    lower["suppressed_feature_ids"].toArray() == (resumed ? QJsonArray{} : ids) &&
                    lower["resumed_feature_ids"].toArray() == (resumed ? ids : QJsonArray{}) &&
                    lower["cells"] == (resumed ? 3 : 1) &&
                    (resumed ? failures.empty() && lower["shared_interfaces"].toInt() >= 2
                             : failures.size() == 1 && failures.first().toObject()["feature_id"] == features[2]),
                "wrong active or suppressed history");
        };
        keep["dry_run"] = true;
        receipt(write(edit, keep), false);
        check(snapshot() == before, "keep preview leaked");
        step("预演保留更改，核对首道切分与子项，原模型仍为三个体域");
        const auto prior = revision();
        keep["dry_run"] = false;
        receipt(write(edit, keep), false);
        check(revision() == prior + 1, "multiple revisions");
        auto checkResult = [&](bool resumed) {
          showTree();
          checkManual();
          const auto paused = rowFor(features[4]);
          check(paused && !paused->icon(0).isNull() &&
                    paused->toolTip(0).contains("保持抑制"), "manual suppression icon");
          for (int i : {2, 3}) {
            const auto d = params(features[i]);
            const auto row = rowFor(features[i]);
            check(d["suppressed"].toBool() == !resumed &&
                      d["regeneration_failed"].toBool() == !resumed &&
                      row && !row->icon(0).isNull() &&
                      row->icon(0).pixmap(16, 16).toImage() != paused->icon(0).pixmap(16, 16).toImage() &&
                      row->text(0).contains("重建失败") == !resumed &&
                      row->toolTip(0).contains("自动尝试恢复") == !resumed &&
                      d["regeneration_error"].toString().isEmpty() == resumed &&
                      (resumed || row->toolTip(0).contains(d["regeneration_error"].toString())),
                  "tree or suppression reason " + QString::number(i));
          }
          check(resumed ? groups() == original : groups().size() == 1, "cell groups");
          for (int i = 0; i < 2; ++i) {
            auto part = params(parts[i]);
            auto active = params(features[i && resumed ? 3 : i]);
            check(part["brep"] == active["brep"] && QFileInfo::exists(part["mesh"].toString()),
                  "part tip or mesh");
#ifdef GMP_ENABLE_GMSH_GUI
            TopoDS_Shape body;
            BRep_Builder b;
            check(BRepTools::Read(body, part["brep"].toString().toUtf8().constData(), b), "body");
            GProp_GProps props;
            BRepGProp::VolumeProperties(body, props);
            check(std::abs(props.Mass() - (resumed ? 110 : 120) * 50 * (i ? 3 : 5)) < 1e-5 &&
                      std::abs(props.CentreOfMass().X() - (resumed ? 0. : 70.)) < 1e-5,
                  "kept or restored geometry");
#endif
          }
        };
        checkResult(false);
        qInfo("E07AG PASS keep: 2 automatic, 1 manual, centroid X=70, volumes 30000/18000");
        step("保留偏移后的两块板，自动抑制两项，手工抑制项保持不变");
        auto reopen = [&] {
          check(save_project(project_path_) && load_project(project_path_), "reopen keep");
          auto state = call("cae_session_get", {});
          scope["session_id"] = state["session_id"];
          scope["project_uuid"] = state["project_uuid"];
          allow_model_writes_->setChecked(true);
        };
        reopen();
        checkResult(false);
        step("保存重开，核对失败原因、抑制状态和两块实体的重心");
        const auto saved = snapshot();
        auto recover = request("recover");
        recover["keep_changes_for"] = ids;
        auto extra = write(edit, recover, "SUPPRESSION_MISMATCH");
        check(extra["required_suppression_ids"].toArray().empty() && snapshot() == saved,
              "old permission unexpectedly accepted");
        recover.remove("keep_changes_for");
        recover["dry_run"] = true;
        receipt(write(edit, recover), true);
        check(snapshot() == saved, "resume preview leaked");
        recover["dry_run"] = false;
        receipt(write(edit, recover), true);
        checkResult(true);
        reopen();
        checkResult(true);
        step("轮廓居中后自动恢复前两项，手工抑制项不变，三体域编号保留");
        allow_model_writes_->setChecked(false);
        server.closeWriteChannel();
        check(server.waitForFinished(), "MCP process exit");
        qInfo("E07AG PASS MCP impact, exact consent, rollback, preview, one version, persistent failure reason, stale consent rejection");
        qInfo("E07AG PASS resume: 3 original groups, 2 shared interfaces or more, centroid X=0, volumes 27500/16500, manual suppression intact, reopened");
        qInfo("native_sketch_keep_contract PASS");
        return;
#else
        check(false, "missing VTK");
#endif
      }
      check(save_project(project_path_), "save pre-edit state");
      const auto baseline = snapshot();
      auto args = request("widen");
      args.remove("regenerate");
      write(edit, args, "SKETCH_IN_USE");
      args["regenerate"] = "true";
      write(edit, args, "INVALID_FIELD");
      auto open = request("widen");
      open["operations"] = QJsonArray{data["widen"].toArray().first()};
      auto broken = write(edit, open, "REGENERATION_FAILED");
      check(broken["failed_feature_id"] == features.first() &&
                broken["error"].toString().contains("未闭合"), "open base");
      check(snapshot() == baseline, "default guard");
      qInfo("E07AF PASS explicit opt-in, open profile rejected, no orphan files");
      step("未明确允许重建时拒绝写入，保留当前草图和部件");
      auto validate = [&](QJsonObject reply, int width) {
        auto results = reply["regeneration"].toArray();
        check(results.size() == 2, "missing histories");
        for (int i = 0; i < 2; ++i) {
          auto row = results[i].toObject();
          QJsonArray chain{features[i]};
          if (i)
            chain.append(features.last());
          check(row["part_id"] == parts[i] && row["feature_ids"].toArray() == chain &&
                    row["cells"] == i + 1 && (!i || row["shared_interfaces"].toInt() > 0) &&
                    std::abs(row["volume"].toDouble() - width * 50 * (i ? 3 : 5)) < 1e-5,
                "unexpected replay " + QString::fromUtf8(QJsonDocument(row).toJson()));
        }
      };
      auto preview = request("widen");
      preview["dry_run"] = true;
      validate(write(edit, preview), 120);
      check(snapshot() == baseline, "preview changed source or left temporary files");
      step("预演宽度一百二十毫米，核对两条历史和体积，工程保持原状");
      bool cancelled = false;
      QTimer cancel;
      connect(&cancel, &QTimer::timeout, this, [&] {
        auto btn = findChild<QPushButton *>("cancelRegeneration");
        if (btn && btn->isVisible() && btn->isEnabled()) {
          cancel.stop();
          btn->click();
          cancelled = true;
        }
      });
      cancel.start(5);
      write(edit, request("widen"), "REGENERATION_CANCELLED");
      cancel.stop();
      check(cancelled && snapshot() == baseline, "cancelled replay leaked");
      step("取消重新生成，原草图、部件和预览网格均保持不变");
      auto send = request("widen");
      for (const auto &key : scope.keys())
        send[key] = scope.value(key);
      const auto prior = revision();
      send["request_id"] = "shared-width";
      send["expected_revision"] = prior;
      auto changed = call(edit, send);
      validate(changed, 120);
      check(project_dirty_ && revision() == prior + 1 &&
                call(edit, send)["replayed"].toBool() &&
                revision() == prior + 1, "not one revision");
      auto verify = [&](int width) {
        auto entities = readObject(id)["sketch"].toObject()["entities"].toArray();
        check(entities.size() == 4 &&
                  entities[0].toObject()["points"].toArray()[1].toArray()[0] == width / 2,
              "sketch width");
        for (int i = 0; i < 2; ++i) {
          auto part = params(parts[i]);
          const auto path = part["brep"].toString();
          check(QFileInfo::exists(part["mesh"].toString()) &&
                    params(features[i ? 2 : 0])["brep"] == path, "feature path");
#ifdef GMP_ENABLE_GMSH_GUI
          BRep_Builder builder;
          TopoDS_Shape solid;
          check(BRepTools::Read(solid, path.toUtf8().constData(), builder), "reread body");
          GProp_GProps props;
          BRepGProp::VolumeProperties(solid, props);
          check(std::abs(props.Mass() - width * 50 * (i ? 3 : 5)) < 1e-5, "body volume");
          qInfo("E07AF PASS width %d part %d BREP %.6f mm3", width, i, props.Mass());
#endif
        }
        auto current = params(parts.last())["cell_groups"].toString().split(' ');
        auto original = cells.split(' ');
        current.sort();
        original.sort();
        check(current == original && params(features.last())["shared_interfaces"].toInt() > 0,
              "unstable cells or disconnected mesh");
      };
      verify(120);
      step("一次提交更新上下两板，实体体积分别为三万和一万八千立方毫米");
      const auto stable = snapshot();
      send["request_id"] = "stale-width";
      call(edit, send, "REVISION_CONFLICT");
      auto failed = write(edit, request("miss"), "REGENERATION_FAILED");
      check(failed["failed_feature_id"] == features.last() &&
                snapshot() == stable, "failed partition did not roll back " + failed["error"].toString());
      qInfo().noquote() << "E07AF PASS rollback" << failed["failed_feature"] << failed["error"];
      step("将轮廓移出切面，定位下板切分失败，两个部件一并回滚");
      verify(120);
      step("读回原实体、体域编号和共节点界面，核对无临时文件残留");
      validate(write(edit, request("recover")), 110);
      verify(110);
      step("恢复居中并改宽为一百一十毫米，两条特征历史重建成功");
      check(save_project(project_path_) && load_project(project_path_), "reopen");
      auto reopened = call("cae_session_get", {});
      scope["session_id"] = reopened["session_id"];
      scope["project_uuid"] = reopened["project_uuid"];
      verify(110);
      model_tree_->setCurrentItem(model_tree_adapter_->item_for_id(core::ObjectId(parts.last())));
      module_tabs_->setCurrentIndex(1);
      flush();
      step("保存重开，核对原编号、两块实体和切分结果");
      allow_model_writes_->setChecked(false);
      server.closeWriteChannel();
      check(server.waitForFinished(), "MCP process exit");
      qInfo("E07AF PASS MCP linked sketch, two parts, three features, dry run, cancel, one revision, replay, stale request, rollback, recovery, shared interface, reopen");
      qInfo("native_sketch_rebuild_contract PASS");
      return;
    }
    if (mode == NativeTour::SketchEdit) {
      const QString edit = "cae_sketch_edit";
      check(state["capabilities"].toArray().contains(edit),
            "missing sketch edit");
      QFile input(":/examples/mcp/plate.json");
      check(input.open(QIODevice::ReadOnly), "missing plate example");
      auto plate = QJsonDocument::fromJson(input.readAll()).object();
      auto made = write(draw, plate["draw"].toObject());
      const auto id = made["sketch_id"].toString();
      check(!id.isEmpty() && made["closed_loops"] == 3, "plate creation");
      auto readProfile = [&] {
        auto args = scope;
        args["object_id"] = id;
        const auto objects = call("cae_model_read", args)["objects"].toArray();
        check(objects.size() == 1 &&
                  objects.first().toObject()["object_id"] == id,
              "wrong sketch");
        return objects.first().toObject()["sketch"].toObject();
      };
      auto request = [&](QJsonArray ops) {
        return QJsonObject{{"sketch_id", id}, {"operations", ops}};
      };
      auto revision = [&] {
        return call("cae_session_get", {}).value("model_revision");
      };
      auto stepEdit = [&](QString key) {
        return request(plate[key].toArray());
      };
      auto original = readProfile();
      const auto before = original["entities"].toArray();
      check(before.size() == 6 && before[4].toObject()["entity_id"] == 5 &&
                before[5].toObject()["entity_id"] == 6 &&
                before[5].toObject()["radius"] == 4,
            "structured read");
      step("独立 MCP 进程绘制双孔板，读取六个图元及编号");
      allow_model_writes_->setChecked(false);
      write(edit, stepEdit("align"), "READ_ONLY");
      check(readProfile() == original, "read-only sketch");
      allow_model_writes_->setChecked(true);
      auto invalid = plate["align"].toArray();
      invalid.append(QJsonObject{{"op", "constrain"},
                                 {"type", "radius"},
                                 {"entity1", 1},
                                 {"value", 2}});
      const auto firstRevision = revision();
      check(write(edit, request(invalid), "INVALID_SKETCH_EDIT")["field"] ==
                    "operations[1]" &&
                readProfile() == original && revision() == firstRevision,
            "partial geometry replacement");
      // Independent previews exercise the other declared constraint types
      // without adding transient features or changing the recorded plate.
      auto trial = [&](QJsonArray ops) {
        auto payload = request(ops);
        payload["dry_run"] = true;
        auto result = write(edit, payload);
        check(result["model_revision"] == firstRevision,
              "preview advanced revision");
        return result["sketch"].toObject();
      };
      auto pairRule = [](QString type, int a, int b) {
        return QJsonObject{{"op", "constrain"},
                           {"type", type},
                           {"entity1", a},
                           {"entity2", b}};
      };
      auto join = pairRule("coincident", 1, 2);
      join["role1"] = "end";
      join["role2"] = "start";
      auto angle = pairRule("angle", 1, 2);
      angle["value"] = 90;
      auto refs = trial({join, angle, pairRule("parallel", 2, 4),
                         pairRule("equal_length", 1, 3)});
      check(refs["constraints"].toArray().size() == 4, "line constraints");
      auto length = QJsonObject{{"op", "constrain"},
                                {"type", "distance"},
                                {"entity1", 1},
                                {"value", 92}};
      auto resized =
          trial({length, pairRule("perpendicular", 1, 2)})["entities"]
              .toArray();
      auto p = resized.first().toObject()["points"].toArray();
      check(std::abs(std::hypot(p[0].toArray()[0].toDouble() -
                                    p[1].toArray()[0].toDouble(),
                                p[0].toArray()[1].toDouble() -
                                    p[1].toArray()[1].toDouble()) -
                     92) < 1e-6,
            "line length");
      for (auto type :
           {"tangent_internal", "tangent_external", "tangent_line_circle"}) {
        const bool line = QString(type) == "tangent_line_circle";
        auto point =
            line ? QJsonArray{-20, -21}
                 : QJsonArray{QString(type) == "tangent_internal" ? -19 : -11,
                              0};
        auto circle =
            QJsonObject{{"type", "circle"}, {"center", point}, {"radius", 4}};
        auto replace = QJsonObject{
            {"op", "replace"}, {"entity_id", 6}, {"geometry", circle}};
        auto tangency = trial({replace, pairRule(type, line ? 1 : 5, 6)});
        check(tangency["constraints"].toArray().first().toObject()["type"] ==
                  type,
              "tangent");
      }
      check(readProfile() == original, "preview modified source");
      qInfo("E07AE PASS preview coincident, parallel, perpendicular, equal "
            "length, 92 mm, 90 deg, tangent internal/external/line");
      auto align = stepEdit("align");
      for (auto k : scope.keys())
        align[k] = scope[k];
      align["request_id"] = "align";
      align["expected_revision"] = firstRevision;
      const auto aligned = call(edit, align);
      check(call(edit, align)["replayed"].toBool(), "repeated alignment");
      align["request_id"] = "stale";
      call(edit, align, "REVISION_CONFLICT");
      auto moved = readProfile();
      const auto entities = moved["entities"].toArray();
      check(aligned["sketch"] == moved && entities.size() == 6 &&
                entities[5].toObject()["center"].toArray() ==
                    QJsonArray{20, 0} &&
                entities[5].toObject()["radius"] == 5,
            "hole not aligned");
      for (int i = 0; i < 6; ++i)
        check(before[i].toObject()["entity_id"] ==
                      entities[i].toObject()["entity_id"] &&
                  before[i].toObject()["shape_id"] ==
                      entities[i].toObject()["shape_id"],
              "identity changed");
      step("替换右孔，圆心移到正二十，半径改为五毫米");
      const auto constrained = write(edit, stepEdit("constrain"));
      auto checkRadii = [&](QJsonObject sketch, double radius) {
        const auto list = sketch["entities"].toArray(),
                   rules = sketch["constraints"].toArray();
        check(list.size() == 6 && rules.size() == 9,
              "missing sketch constraints");
        for (int i = 0; i < 2; ++i) {
          auto hole = list[4 + i].toObject();
          auto rule = rules[3 + i].toObject();
          check(hole["center"].toArray() == QJsonArray{i ? 20 : -20, 0} &&
                    std::abs(hole["radius"].toDouble() - radius) < 1e-6 &&
                    std::abs(rule["value"].toDouble() - radius) < 1e-6 &&
                    rule["constraint_id"] == 4 + i,
                "radius, center or id changed");
        }
        // Removing constraint 7 shifts the angle in the list, not its ID.
        QJsonObject angle;
        for (auto entry : rules)
          if (entry.toObject()["constraint_id"] == 9)
            angle = entry.toObject();
        check(rules[5].toObject()["value"] == 40 && angle["type"] == "angle" &&
                  std::abs(angle["value"].toDouble() - 90) < 1e-6,
              "reference distance or degrees");
      };
      auto locked = readProfile();
      checkRadii(locked, 5);
      check(constrained["sketch"] == locked, "constraint readback");
      step("固定两圆心，添加等半径、驱动尺寸与参考尺寸");
      const auto editRevision = revision();
      auto preview = stepEdit("resize");
      preview["dry_run"] = true;
      auto projected = write(edit, preview);
      checkRadii(projected["sketch"].toObject(), 8);
      check(projected["closed_loops"] == 3 && readProfile() == locked &&
                revision() == editRevision,
            "dry run mutated plate");
      step("预演左孔半径八毫米，核对两孔联动且工程未改变");
      auto changed = write(edit, stepEdit("resize"));
      auto updated = readProfile();
      checkRadii(updated, 8);
      check(changed["sketch"] == updated && changed["closed_loops"] == 3 &&
                changed["open_or_branch_points"] == 0 &&
                viewer_->sketch_document() &&
                viewer_->sketch_document()->entity(6) &&
                std::abs(viewer_->sketch_document()->entity(6)->radius - 8) <
                    1e-6,
            "edited preview");
      step("正式修改左孔，右孔跟随放大，孔距保持四十毫米");
      const auto goodRevision = revision();
      write(edit, stepEdit("align"), "INVALID_SKETCH_EDIT");
      write(edit,
            request({QJsonObject{
                {"op", "dimension"}, {"constraint_id", 5}, {"value", 9}}}),
            "INVALID_SKETCH_EDIT");
      write(
          edit,
          request({QJsonObject{{"op", "replace"},
                               {"entity_id", 4},
                               {"geometry", QJsonObject{{"type", "circle"}}}}}),
          "INVALID_SKETCH_EDIT");
      write(edit, stepEdit("conflict"), "SKETCH_SOLVE_FAILED");
      check(readProfile() == updated && revision() == goodRevision,
            "conflicting edit leaked");
      step("尝试矛盾尺寸，拒绝整批修改并保留两个八毫米孔");
      auto switchDriver = request({QJsonObject{{"op", "dimension"},
                                               {"constraint_id", 4},
                                               {"driving", false}},
                                   QJsonObject{{"op", "dimension"},
                                               {"constraint_id", 5},
                                               {"driving", true},
                                               {"value", 6}}});
      write(edit, switchDriver);
      checkRadii(readProfile(), 6);
      step("左右孔交换驱动与参考，改右孔后两孔缩小");
      auto restore = request(
          {QJsonObject{{"op", "remove_constraint"}, {"constraint_id", 7}},
           QJsonObject{
               {"op", "constrain"}, {"type", "horizontal"}, {"entity1", 1}},
           QJsonObject{
               {"op", "dimension"}, {"constraint_id", 5}, {"value", 8}}});
      write(edit, restore);
      auto finalSketch = readProfile();
      checkRadii(finalSketch, 8);
      auto finalRules = finalSketch["constraints"].toArray();
      check(finalRules.last().toObject()["constraint_id"] == 10 &&
                !finalRules[3].toObject()["driving"].toBool() &&
                finalRules[4].toObject()["driving"].toBool(),
            "reused constraint or lost mode");
      check(save_project(project_path_) && load_project(project_path_),
            "plate reopen");
      auto reopened = call("cae_session_get", {});
      scope["session_id"] = reopened["session_id"];
      scope["project_uuid"] = reopened["project_uuid"];
      check(readProfile() == finalSketch, "plate changed on reopen");
      auto item = model_tree_adapter_->item_for_id(core::ObjectId(id));
      check(item, "plate missing after reopen");
      emit model_tree_->itemDoubleClicked(item, 0);
      flush();
      check(active_sketch_doc_ &&
                active_sketch_doc_->constraints().size() == 9 &&
                active_sketch_doc_->constraint(4) &&
                std::abs(active_sketch_doc_->constraint(4)->value - 8) < 1e-6,
            "manual dimensions");
      allow_model_writes_->setChecked(true);
      write(edit, restore, "EDITOR_BUSY");
      step("恢复半径八毫米，保存重开并进入手工编辑器核对约束");
      auto tool =
          findChild<QAbstractButton *>("stageTool_sketch-dimension-edit");
      auto surface = findChild<QWidget *>("sketchSurface");
      auto overlay = findChild<QWidget *>("sketchOverlay");
      check(tool && tool->isVisible() && !tool->icon().isNull() && surface &&
                overlay,
            "missing modify dimension tool");
      auto click = [&](QWidget *w, QPoint p,
                       Qt::MouseButton b = Qt::LeftButton) {
        const auto global = w->mapToGlobal(p);
        pointer = mapFromGlobal(global);
        for (auto type :
             {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
          QMouseEvent event(type, p, global, b,
                            type == QEvent::MouseButtonPress ? b : Qt::NoButton,
                            Qt::NoModifier);
          QApplication::sendEvent(w, &event);
        }
        if (w->window() == this)
          flush();
      };
      click(tool, tool->rect().center());
      auto changeDimension = [&](int number, bool conflict) {
        overlay->repaint();
        auto label = overlay->property("sketchDimensionLabels")
                         .toMap()
                         .value(QString::number(number))
                         .toRectF();
        check(label.isValid(), "missing dimension badge");
        QTimer gate;
        gate.setSingleShot(true);
        bool passed = false;
        connect(&gate, &QTimer::timeout, this, [&] {
          auto dialog =
              qobject_cast<QDialog *>(QApplication::activeModalWidget());
          if (!dialog)
            return;
          auto field = dialog->findChild<QLineEdit *>("editDimensionValue");
          auto ref = dialog->findChild<QCheckBox *>("editDimensionReference");
          auto buttons = dialog->findChild<QDialogButtonBox *>();
          if (!field || !ref || !buttons || field->isReadOnly() != conflict ||
              ref->isChecked() != conflict ||
              std::abs(field->text().toDouble() - 8) > 1e-6) {
            dialog->reject();
            return;
          }
          // Let the dialog run its own event loop throughout the recording.
          QTimer::singleShot(filming ? 900 : 0, dialog, [&, dialog, ref, field, buttons] {
            if (conflict)
              click(ref, {9, ref->height() / 2});
            if (field->isReadOnly()) {
              dialog->reject();
              return;
            }
            field->setText("6");
            QTimer::singleShot(filming ? 650 : 0, dialog, [&, dialog, buttons] {
              auto apply = buttons->button(QDialogButtonBox::Apply);
              click(apply, apply->rect().center());
              if (!conflict) {
                passed = dialog->result() == QDialog::Accepted;
                if (dialog->isVisible())
                  dialog->reject();
                return;
              }
              auto reason = dialog->findChild<QLabel *>("editDimensionError");
              passed = dialog->isVisible() && reason &&
                       reason->text().contains("冲突");
              QTimer::singleShot(filming ? 1300 : 0, dialog, &QDialog::reject);
            });
          });
        });
        QTimer timeout;
        timeout.setSingleShot(true);
        connect(&timeout, &QTimer::timeout, this, [&] {
          if (auto dialog = findChild<QDialog *>("editDimensionDialog"))
            dialog->reject();
          passed = false;
        });
        timeout.start(12000);
        gate.start(filming ? 550 : 80);
        click(surface, label.center().toPoint());
        gate.stop();
        check(passed, "dimension dialog " + QString::number(number));
      };
      mark("修改尺寸，参考值只读，切换驱动后的冲突以品红提示");
      const auto prior = active_sketch_doc_->to_yaml_string();
      changeDimension(4, true);
      check(active_sketch_doc_->to_yaml_string() == prior,
            "dimension conflict changed document");
      mark("继续选择右孔驱动尺寸，应用六毫米并核对左孔联动");
      changeDimension(5, false);
      check(std::abs(active_sketch_doc_->entity(5)->radius - 6) < 1e-6 &&
                std::abs(active_sketch_doc_->constraint(4)->value - 6) < 1e-6,
            "manual equal radius update");
      hold(1600);
      click(surface, surface->rect().center(), Qt::MiddleButton);
      check(
          active_sketch_doc_ &&
              !findChild<QLabel *>("sketchHint")->text().contains("选择要修改"),
          "middle button ended sketch");
      mark("撤销手工修改，回到八毫米并退出草图");
      action_undo_->trigger();
      flush();
      check(active_sketch_doc_ && active_sketch_doc_->to_yaml_string() == prior,
            "manual undo");
      hold(2200);
      auto cancel = findChild<QAbstractButton *>("sketchCancel");
      check(cancel, "no cancel");
      cancel->click();
      flush();
      auto args = plate["extrude"].toObject();
      args["sketch_id"] = id;
      auto result = write(extrude, args);
      write(edit, restore, "SKETCH_IN_USE");
      check(readProfile() == finalSketch &&
                !result["part_id"].toString().isEmpty(),
            "linked sketch changed");
#ifdef GMP_ENABLE_GMSH_GUI
      auto requestPart = scope;
      requestPart["object_id"] = result["part_id"];
      auto parts = call("cae_model_read", requestPart)["objects"].toArray();
      check(parts.size() == 1, "missing plate body");
      const auto path =
          parts.first().toObject()["params"].toObject()["brep"].toString();
      TopoDS_Shape body;
      BRep_Builder builder;
      check(BRepTools::Read(body, path.toUtf8().constData(), builder),
            "plate BREP");
      GProp_GProps properties;
      BRepGProp::VolumeProperties(body, properties);
      check(std::abs(properties.Mass() - (5000 - 128 * std::acos(-1.)) * 5) <
                1e-5,
            "plate volume");
      qInfo("E07AE PASS BREP volume %.9f mm3", properties.Mass());
#endif
      step("拉伸五毫米，核对双孔实体体积与关联保护");
      allow_model_writes_->setChecked(false);
      server.closeWriteChannel();
      check(server.waitForFinished(), "MCP process exit");
      qInfo("E07AE PASS GUI modify reference, conflict, apply, equal radius, middle button, undo");
      qInfo("E07AE PASS MCP 54 tools, six stable entities, nine constraints, "
            "reference 40 mm / 90 deg, coupled radii 5->8->6->8, dry run, "
            "rollback, replay, save and reopen");
      qInfo("native_sketch_edit_contract PASS");
      return;
    }
    QFile sample(":/examples/mcp/dogbone.json");
    check(sample.open(QIODevice::ReadOnly), "missing dogbone example");
    auto profile = QJsonDocument::fromJson(sample.readAll()).object();
    auto shapes = profile["entities"].toArray();
    check(shapes.size() == 8, "dogbone example");
    auto read = [&](QString kind) {
      QJsonObject args = scope;
      args.insert("kind", kind);
      return call("cae_model_read", args)["objects"].toArray();
    };
    auto expect = [&](QString kind, QString id) {
      auto objects = read(kind);
      check(objects.size() == 1 && objects[0].toObject()["object_id"] == id,
            "wrong " + kind);
      return objects[0].toObject()["params"].toObject();
    };
    step("独立 MCP 进程连接空白工程，读取版本与绘图能力");
    allow_model_writes_->setChecked(false);
    write(draw, profile, "READ_ONLY");
    allow_model_writes_->setChecked(true);
    auto draft = profile;
    draft["dry_run"] = true;
    auto preview = write(draw, draft);
    check(preview["entity_count"] == 12 && preview["closed_loops"] == 1 &&
              preview["model_revision"] == state["model_revision"] &&
              read("Sketches").isEmpty(),
          "dry run mutated model");
    draft["entities"] = QJsonArray{
        QJsonObject{
            {"type", "rectangle"},
            {"points", QJsonArray{QJsonArray{-25, -10}, QJsonArray{25, 10}}}},
        QJsonObject{
            {"type", "circle"}, {"center", QJsonArray{0, 0}}, {"radius", 2}}};
    auto ring = write(draw, draft);
    check(ring["entity_count"] == 5 && ring["closed_loops"] == 2,
          "rectangle with hole");
    draft["entities"] = QJsonArray{QJsonObject{
        {"type", "spline"},
        {"points", QJsonArray{QJsonArray{0, 0}, QJsonArray{2, 3},
                              QJsonArray{4, 5}, QJsonArray{10, 5}}}}};
    check(write(draw, draft)["entity_count"] == 1, "spline");
    draft.remove("dry_run");
    auto malformed = shapes;
    malformed.append(QJsonObject{
        {"type", "line"},
        {"points", QJsonArray{QJsonArray{0, 0}, QJsonArray{0, 0}}}});
    draft["entities"] = malformed;
    write(draw, draft, "INVALID_ENTITY");
    check(read("Sketches").isEmpty(), "partial sketch after invalid segment");
    step("预演十二个图元和一个闭环，拒绝未授权写入与零长度线段");
    QJsonArray first;
    for (int j = 0; j < 4; ++j)
      first.append(shapes[j]);
    auto args = scope;
    args["name"] = profile["name"];
    args["entities"] = first;
    args["expected_revision"] = state["model_revision"];
    args["request_id"] = "dogbone-first";
    auto created = call(draw, args);
    const QString sketchId = created["sketch_id"].toString();
    check(!sketchId.isEmpty() && created["closed_loops"] == 0 &&
              created["entity_count"] == 6 &&
              call(draw, args)["replayed"].toBool(),
          "draw or replay");
    args["request_id"] = "stale";
    call(draw, args, "REVISION_CONFLICT");
    step("先画左夹持端、下侧圆弧和标距段，检查开口");
    QJsonObject solid{
        {"name", "Dogbone"}, {"sketch_id", sketchId}, {"depth", 5}};
    write(extrude, solid, "EXTRUSION_FAILED");
    check(read("Parts").isEmpty() && read("Features").isEmpty(),
          "open extrusion leaked");
    step("开放轮廓拒绝拉伸，保留原草图");
    QJsonArray second;
    for (int j = 4; j < 8; ++j)
      second.append(shapes[j]);
    QJsonObject more{{"sketch_id", sketchId}, {"entities", second}};
    auto done = write(draw, more);
    check(done["closed_loops"] == 1 && done["open_or_branch_points"] == 0 &&
              done["entity_count"] == 12 && done["sketch_id"] == sketchId,
          "append");
    SketchDocument doc;
    check(
        doc.from_yaml_string(expect("Sketches", sketchId)["data"].toString()) &&
            doc.entity_count() == 12 && doc.closed_loops().size() == 1,
        "stored sketch");
    check(viewer_->sketch_document() &&
              viewer_->sketch_document()->entity_count() == 12,
          "sketch preview missing");
    step("按同一草图编号续画，八条直线和四段圆弧组成闭环");
    auto result = write(extrude, solid);
    const auto partId = result["part_id"].toString(),
               featureId = result["feature_id"].toString();
    auto part = expect("Parts", partId),
         feature = expect("Features", featureId);
    check(!partId.isEmpty() && !featureId.isEmpty() &&
              part["sketch"] == profile["name"] &&
              feature["type"] == "Extrude" && feature["part"] == "Dogbone" &&
              feature["distance"].toVariant().toDouble() == 5 &&
              QFileInfo(part["brep"].toString()).size() > 0 &&
              QFileInfo(part["mesh"].toString()).size() > 0,
          "native extrusion");
#ifdef GMP_ENABLE_GMSH_GUI
    TopoDS_Shape body;
    BRep_Builder builder;
    check(BRepTools::Read(body, part["brep"].toString().toUtf8().constData(),
                          builder), "dogbone BREP");
    GProp_GProps properties;
    BRepGProp::VolumeProperties(body, properties);
    // Grip ends, parallel gauge and two 5 x 20 transitions minus four
    // quarter-circles. This also catches accidentally reversed arcs.
    const double expectedVolume = (40 * 20 + 50 * 10 + 10 * 20 - 25 * std::acos(-1.)) * 5;
    check(std::abs(properties.Mass() - expectedVolume) < 1e-5, "dogbone volume");
    qInfo("E07AD PASS BREP volume %.9f mm3", properties.Mass());
#endif
    step("沿正 Z 拉伸五毫米，显示原生实体部件");
    check(viewer_->sketch_document() == nullptr,
          "sketch overlay after extrusion");
    write(draw, more, "SKETCH_IN_USE");
    write(extrude, solid, "DUPLICATE_NAME");
    check(save_project(project_path_) && load_project(project_path_),
          "dogbone save/reopen");
    auto reopened = call("cae_session_get", {});
    scope["session_id"] = reopened["session_id"];
    scope["project_uuid"] = reopened["project_uuid"];
    check(expect("Sketches", sketchId)["data"].toString() ==
                  doc.to_yaml_string() &&
              expect("Features", featureId)["sketch"] == profile["name"] &&
              expect("Parts", partId)["feature"] == part["feature"],
          "reopen associations");
    step("保存重开，回读草图、特征和部件的稳定编号与关联");
    auto sketchItem =
        model_tree_adapter_->item_for_id(core::ObjectId(sketchId));
    check(sketchItem != nullptr, "sketch item");
    emit model_tree_->itemDoubleClicked(sketchItem, 0);
    flush();
    check(active_sketch_doc_ && active_sketch_doc_->entity_count() == 12,
          "manual sketch edit");
    allow_model_writes_->setChecked(true);
    write(draw, profile, "EDITOR_BUSY");
    step("进入手工草图编辑器，编辑期间拒绝并发写入");
    auto cancel = findChild<QAbstractButton *>("sketchCancel");
    check(cancel, "missing sketch cancel");
    cancel->click();
    flush();
    check(!active_sketch_doc_, "cancel sketch");
    allow_model_writes_->setChecked(false);
    server.closeWriteChannel();
    check(server.waitForFinished(), "MCP process exit");
    qInfo("E07AD PASS MCP 54 tools, native dogbone 12 edges, one loop, +5 mm, "
          "append, save, reopen, edit, permissions and rollback");
    qInfo("native_sketch_contract PASS");
    return;
  }
  auto input = [&](QString action, QString expected = {}) {
    return write("cae_input", {{"action", action}}, expected);
  };
  hold();
  mark("02  cae_model_read    读取已保存的空白工程，记录对象数和模型版本");
  auto empty = call("cae_model_read", scope);
  // Saving the blank project registers its input case even before geometry exists.
  check(empty["model_revision"] == state["model_revision"], "initial revision mismatch");
  for (auto entry : empty["objects"].toArray())
    check(entry.toObject()["kind"] == "Input Cases", "unexpected object before prism creation");
  hold();
  mark("03  cae_thermal_prism    创建自由热膨胀棱柱，重复创建应被拒绝");
  auto created = write("cae_thermal_prism", {});
  auto ids = created["aliases"].toObject();
  check(ids.size() == 21 && child_count("Materials") == 3 && child_count("Selections") == 5,
        "Native objects missing");
  write("cae_thermal_prism", {}, "PROJECT_NOT_EMPTY");
  input("validate", "INPUT_INVALID");
  hold();
  mark("04  cae_mesh_generate    划分三维网格，核对五个物理组和网格指纹");
  write("cae_mesh_generate", {});
  if (filming) {
    module_tabs_->setCurrentIndex(9);
    viewer_->set_mesh_file(mesh_snapshot_.mesh_path);
  }
  hold();
  const auto hash = mesh_snapshot_.mesh_sha256;
  check(mesh_snapshot_.groups.size() == 5 && mesh_snapshot_.mesh_dim == 3 && hash.size() == 64, "Missing mesh groups");
  for (const auto& group : mesh_snapshot_.groups)
    check(group.is_valid() && group.dim == (group.name == "concrete" ? 3 : 2), group.name);
  qInfo("M2 mesh %d nodes, %d elements, %s", mesh_snapshot_.node_count, mesh_snapshot_.element_count, qPrintable(hash));
  input("validate");
  mark("05  cae_input    验证、预览与生成，核对 313.15 K 以及重复生成的输入编号");
  const auto preview = input("preview")["input_text"].toString().trimmed();
  const auto r20 = input("generate");
  check(preview == r20["input_text"].toString().trimmed() && preview.contains("313.15"), "Preview mismatch");
  check(input("generate")["input_case"] == r20["input_case"] && child_count("Input Cases") == 1,
        "Duplicate or unstable input registration");
  hold();
  if (filming) {
    mark("22  capture_viewport_snapshot    请求当前视口并验证 PNG 内容");
    auto photo = rpc("tools/call", {{"name","capture_viewport_snapshot"},
        {"arguments",QJsonObject{{"target","viewport"}}}});
    bool png = false;
    for (auto value : photo["content"].toArray()) {
      auto item = value.toObject();
      if (item["mimeType"]=="image/png")
        png = !QImage::fromData(QByteArray::fromBase64(item["data"].toString().toLatin1()), "PNG").isNull();
    }
    check(png, "invalid MCP screenshot");
    hold();
    mark("31  record_gui_video    通过 MCP 开始录制测试窗口");
    call("record_gui_video", {{"action","start"},{"output_path",clip+"/bridge.mp4"},{"fps",10}});
    hold();
    mark("30  control_gui_viewport    让镜头逐步旋转，再按等轴视图复位");
    for (int i=0;i<6;++i) {
      call("control_gui_viewport", {{"azimuth",9.0},{"elevation",2.0}});
      hold(370);
    }
    call("control_gui_viewport", {{"view_preset",4}});
    hold(700);
    auto stop=call("record_gui_video", {{"action","stop"}});
    check(stop["frames"].toInt()>0 && stop["size_bytes"].toInteger()>0, "record GUI");
    qInfo() << "PASS MCP PNG control recording" << stop["frames"].toInt();
  }
  mark("输入保护    对调物理组，确认指纹检查阻止错误输入");
  QFile mesh(mesh_snapshot_.mesh_path);
  check(mesh.open(QIODevice::ReadOnly), "Missing bar.msh");
  const QByteArray original = mesh.readAll();
  mesh.close();
  auto write_mesh = [&](const QByteArray& bytes) {
    check(mesh.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
          mesh.write(bytes) == bytes.size(), "Mesh fixture write failed");
    mesh.close();
  };
  auto swapped = original;
  swapped.replace("\"left\"", "\"swap\"").replace("\"right\"", "\"left\"").replace("\"swap\"", "\"right\"");
  check(swapped != original && original.contains("2.2 0 8"), "Expected ASCII physical names");
  write_mesh(swapped);
  check(input("generate", "INPUT_INVALID")["error"].toString().contains("fingerprint"),
        "Swapped groups were not blocked");
  write_mesh(original);
  hold();
  mark("人工接手    在变量编辑器中试改温升，取消后读回原对象");
  auto edit = [&](const QString& path, QString control, QString value, bool accept) {
    auto* root = find_root_item(path.section('/',0,0));
    QTreeWidgetItem* item = nullptr;
    for (int i = 0; i < root->childCount(); ++i)
      if (root->child(i)->text(0) == path.section('/',1)) item = root->child(i);
    check(item != nullptr, "Missing " + path);
    model_tree_->setCurrentItem(item);
    model_tree_->itemDoubleClicked(item, 0);
    flush();
    auto* form = floating_property_form_;
    // Dedicated CAE editors replace the generic parameter tabs for these kinds.
    if (!form && control.isEmpty() && !accept) {
      const auto kind = path.section('/', 0, 0);
      const auto field = kind == "Materials" ? "materialOk" :
                         kind == "Sections" ? "sectionOk" : "caeMessage";
      QPointer<QDialog> editor;
      for (auto* dialog : findChildren<QDialog*>()) {
        if (dialog->isVisible() && dialog->findChild<QWidget*>(field)) {
          editor = dialog;
          break;
        }
      }
      qInfo() << "editor route" << path << editor << (model_tree_->currentItem()==item);
      check(editor, "Missing CAE editor for " + path);
      if (auto name = editor->findChild<QLineEdit*>("caeName"))
        check(name->text() == path.section('/',1), "Wrong editor target for " + path);
      else
        check(model_tree_->currentItem() == item, "Missing selected target " + path);
      qInfo().noquote() << "CAE editor" << path << editor->windowTitle();
      editor->reject();
      flush();
      check(!editor || !editor->isVisible(), "CAE editor did not close: " + path);
      return;
    }
    check(form && form->isVisible(), "No property form for " + path);
    auto* tabs = form->findChild<QTabWidget*>("propertyEditorTabs");
    check(tabs != nullptr, "Missing tabs " + path);
    tabs->setCurrentIndex(1);
    auto* quick = form->findChild<QWidget*>("propertyQuickParametersBox");
    check(quick && quick->isVisible(), "Missing quick parameters " + path);
    if (!control.isEmpty()) {
      auto* field = form->findChild<QLineEdit*>(control);
      check(field && field->isVisible(), "No visible " + control + " for " + path);
      if (control == "temperatureRiseK") check(field->text().toDouble() == 20, "Bad derived temperature");
      field->setText(value);
      if (control == "temperatureRiseK")
        check(form->findChild<QLineEdit*>("variableInitial")->text().toDouble() == 323.15, "Bad absolute temperature");
    }
    if (control == "temperatureRiseK") hold();
    if (accept) form->findChild<QPushButton*>("propertyFormOk")->click();
    else form->reject();
    flush();
    check(!floating_property_form_, "Form did not close: " + path);
  };
  const auto before = call("cae_model_read", scope);
  edit("Variables/T", "temperatureRiseK", "30", false);
  for (const auto& path : ids.keys()) {
    if (!path.startsWith("Assembly/") && !path.startsWith("Selections/") && path != "Variables/T")
      edit(path, {}, {}, false);
  }
  check(before["objects"] == call("cae_model_read", scope)["objects"], "Cancelled edit changed model");
  mark("人工确认    温升由 20 改为 30 K，检查初始温度变为 323.15 K");
  edit("Variables/T", "temperatureRiseK", "30", true);
  action_sync_->trigger();
  QString expected = preview;
  expected.replace("313.15", "323.15");
  check(moose_panel_->input_text().trimmed() == expected && mesh_snapshot_.mesh_sha256 == hash,
        "Manual R30 changed more than temperature");
  auto patch = [&](QString name, QString key, QString value) {
    QJsonObject op{{"op", "update"}, {"object_id", ids[name]}, {"set", QJsonObject{{key, value}}}};
    write("cae_model_apply", {{"operations", QJsonArray{op}}});
  };
  mark("06  cae_model_apply    以对象 ID 更新温度，核对人工与 MCP 输入一致");
  patch("Variables/T", "initial_condition", "313.15");
  hold();
  check(input("generate")["input_text"].toString().trimmed() == preview, "R20 not reproducible");
  patch("Variables/T", "initial_condition", "323.15");
  check(input("generate")["input_text"].toString().trimmed() == expected &&
        mesh_snapshot_.mesh_sha256 == hash, "MCP R30 differs from manual");
  patch("BC/left_x", "boundary", "right");
  input("generate", "INPUT_INVALID");
  patch("BC/left_x", "boundary", "left");
  mark("重划网格    更改长度使旧网格失效，重新生成并保存重开");
  edit("Parts/bar", "prismLength", "1.2", true);
  hold();
  input("generate", "INPUT_INVALID");
  action_mesh_->trigger();
  check(mesh_snapshot_.mesh_sha256 != hash, "Manual remesh failed");
  input("generate");
  check(child_count("Mesh") == 1 && child_count("Input Cases") == 1 && !child_count("Jobs"),
        "Repeated mesh or input created spurious objects");
  check(save_project(project_path_) && load_project(project_path_), "Cannot save and reopen native prism");
  check(preview_input().errors.isEmpty() && child_count("Materials") == 3 &&
        child_count("Input Cases") == 1, "Reopened prism failed validation: " + preview_input().errors.join(", "));
  const auto old_path = mesh_snapshot_.mesh_path;
  action_new_->trigger();
  project_path_ = QDir(qEnvironmentVariable("GMP_SCREENSHOT_DIR")).filePath("Manual prism.gmp.yaml");
  check(save_project(project_path_), "Cannot create second project");
  auto* create = findChild<QAction*>("thermalPrismAction");
  check(create && !allow_model_writes_->isChecked(), "Manual entry point or permission reset missing");
  create->trigger();
  check(child_count("Materials") == 3 && child_count("BC") == 3, "Manual creation incomplete");
  action_mesh_->trigger();
  action_sync_->trigger();
  auto manual = moose_panel_->input_text().trimmed();
  manual.replace(mesh_snapshot_.mesh_path, old_path);
  check(manual == preview, "Manual and MCP models did not produce equivalent R20 inputs");
  check(save_project(project_path_), "Cannot save manual project");
  check(!workflow_status_label_->text().contains("缺失") &&
        !workflow_status_label_->text().contains("missing"), "Misleading load/job status");
  mark("交接完成    新建手工工程核对同温升输入，无远端提交");
  hold(3000);
  server.closeWriteChannel();
  check(server.waitForFinished(), "stdio server did not exit");
  qInfo("M2 native prism contract passed: stdio MCP, Gmsh, manual forms, R20/R30, remesh, reopen.");
}
}  // namespace gmp
