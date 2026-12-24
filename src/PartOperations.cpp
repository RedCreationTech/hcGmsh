#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "gmp/GmshPanel.h"
#include "gmp/MainWindow.h"
#include "gmp/ModelTreeAdapter.h"
#include "gmp/OccBridge.h"
#include "gmp/PropertyEditor.h"
#include "gmp/SketchPanel.h"
#include "gmp/VtkViewer.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Builder.hxx>
#include <GProp_GProps.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <QScopeGuard>
#include <QVTKOpenGLNativeWidget.h>
#include <QtWidgets>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <gmsh.h>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkRenderer.h>

namespace gmp {
namespace {
using Row = QTreeWidgetItem;
QVariantMap dataOf(Row *r) {
  return r ? r->data(0, PropertyEditor::kParamsRole).toMap() : QVariantMap();
}
QString keyOf(Row *r) {
  return r ? r->data(0, PropertyEditor::kObjectIdRole).toString() : QString();
}
double mass(const TopoDS_Shape &s) {
  GProp_GProps g;
  BRepGProp::VolumeProperties(s, g);
  return g.Mass();
}
gp_Dir normal(const TopoDS_Face &face) {
  auto n = BRepAdaptor_Surface(face).Plane().Axis().Direction();
  if (face.Orientation() == TopAbs_REVERSED)
    n.Reverse();
  return n;
}
gp_Pnt center(const TopoDS_Shape &shape) {
  Bnd_Box box;
  BRepBndLib::Add(shape, box);
  return gp_Pnt((box.CornerMin().XYZ() + box.CornerMax().XYZ()) * .5);
}
void require(bool valid, QString msg) {
  if (!valid)
    throw std::runtime_error(msg.toStdString());
}
QList<Row *> rows(Row *root) {
  QList<Row *> out;
  for (int i = 0; root && i < root->childCount(); ++i)
    out << root->child(i);
  return out;
}
QStringList tokens(QString text) {
  return text.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
}
} // namespace

// This overlay owns transient picking state only. Geometry, meshes and
// assignments are committed through the same model session as the tree and
// property editor.
class PartOperations final : public QWidget {
  MainWindow *w;
  VtkViewer *v;
  enum Phase {
    Idle,
    Face,
    Edge,
    Sketch,
    Limit,
    Target,
    Cells,
    Method,
    Point,
    Axis,
    Three,
    EdgeFirst,
    OnEdge,
    Preview,
    Assign,
    Inspect
  };
  Phase phase = Idle;
  Phase previewSource = Method;
  QString owner, file;
  TopoDS_Shape shape;
  TopTools_IndexedMapOfShape solids;
  TopoDS_Face face;
  gp_Pnt origin, planePoint;
  gp_Dir n, u, up, planeNormal;
  gp_Ax3 frame;
  double span = 1;
  vtkSmartPointer<vtkCamera> saved;
  SketchDocument profile;
  bool flip = false;
  int limit = 0;
  double depth = 10;
  QList<gp_Pnt> points;
  TopoDS_Edge axis;
  QSet<int> selected;
  int hover = 0;
  QPointF cursor;
  QWidget *bar;
  QHBoxLayout *line;
  QLabel *hint;
  QPushButton *back, *done, *create, *pointNormal, *three, *onEdge, *sets;
  QComboBox *orientation;
  QPointer<QDialog> dialog;
  QList<QToolButton *> partTools, propTools;
  QMenu *shapeMenu, *assignMenu, *matMenu, *secMenu;
  QAction *partition;
  QStringList groups;
  Row *root(QString kind) const { return w->find_root_item(kind); }
  Row *part() const {
    for (auto r : rows(root("Parts")))
      if (keyOf(r) == owner)
        return r;
    return nullptr;
  }
  void say(QString s) {
    hint->setText(s);
    hint->setToolTip(s);
    w->statusBar()->showMessage(s, 5000);
  }
  template <class F> void safe(F run) {
    try {
      run();
    } catch (const Standard_Failure &e) {
      say("几何操作失败 · " + QString::fromUtf8(e.GetMessageString()));
    } catch (const std::exception &e) {
      say(QString::fromUtf8(e.what()));
    } catch (...) {
      say("操作失败，请检查几何和选择范围");
    }
  }
  void dismiss() {
    if (dialog) {
      dialog->hide();
      dialog->deleteLater();
      dialog = nullptr;
    }
  }
  void phaseTo(Phase p, QString message = {}) {
    phase = p;
    hover = 0;
    bar->setVisible(p != Idle && p != Sketch);
    back->setVisible(p == Edge || p == Target || p == Axis || p == OnEdge ||
                     p == Preview || p == Three || p == Limit || p == Point ||
                     p == EdgeFirst);
    done->setVisible(p == Assign || p == Cells);
    sets->setVisible(p == Assign);
    create->setVisible(p == Preview);
    for (auto b : {pointNormal, three, onEdge})
      b->setVisible(p == Method);
    orientation->setVisible(p == Edge);
    if (!message.isEmpty())
      say(message);
    raise();
    update();
  }
  void cancel() {
    dismiss();
    selected.clear();
    points.clear();
    face.Nullify();
    axis.Nullify();
    phaseTo(Idle);
  }
  bool load() {
    auto active = w->active_part_item();
    auto parts = rows(root("Parts"));
    if (!active) {
      for (auto r : parts)
        if (dataOf(r)["mesh"].toString() == v->current_file() &&
            !v->current_file().isEmpty()) {
          active = r;
          break;
        }
    }
    if (!active && parts.size() == 1)
      active = parts.front();
    if (!active)
      active = part();
    if (!active) {
      say("请在部件模块中选择要操作的实体部件");
      return false;
    }
    owner = keyOf(active);
    auto d = dataOf(active);
    QString path = d["brep"].toString();
    auto mesh = d["mesh"].toString();
    if (!QFileInfo::exists(mesh) && !w->project_path_.isEmpty()) {
      auto owned = QFileInfo(path).dir().filePath(QFileInfo(mesh).fileName());
      if (QFileInfo::exists(owned))
        mesh = owned;
    }
    if (path.isEmpty() || !QFileInfo::exists(path) ||
        !QFileInfo::exists(mesh)) {
      say("缺少部件几何或预览网格，请先重建部件");
      return false;
    }
    TopoDS_Shape s;
    BRep_Builder builder;
    if (!BRepTools::Read(s, path.toUtf8().constData(), builder))
      return false;
    shape = s;
    file = path;
    solids.Clear();
    TopExp::MapShapes(shape, TopAbs_SOLID, solids);
    if (!solids.Extent()) {
      say("所选部件没有实体");
      return false;
    }
    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    span = box.CornerMin().Distance(box.CornerMax());
    groups = tokens(d["cell_groups"].toString());
    if (v->current_file() != mesh)
      v->set_mesh_file(mesh);
    v->set_part_presentation(true);
    update();
    return true;
  }
  QPointF project(gp_Pnt p) const {
    auto r = v->renderer_;
    r->SetWorldPoint(p.X(), p.Y(), p.Z(), 1);
    r->WorldToDisplay();
    auto q = r->GetDisplayPoint();
    auto size = v->render_window_->GetSize();
    return {q[0] * width() / qMax(1, size[0]),
            (size[1] - 1 - q[1]) * height() / qMax(1, size[1])};
  }
  gp_Pnt unproject(QPointF p, int depth) const {
    auto r = v->renderer_;
    auto size = v->render_window_->GetSize();
    r->SetDisplayPoint(p.x() * size[0] / width(),
                       size[1] - 1 - p.y() * size[1] / height(), depth);
    r->DisplayToWorld();
    auto q = r->GetWorldPoint();
    return {q[0] / q[3], q[1] / q[3], q[2] / q[3]};
  }
  TopoDS_Face pickFace(QPointF p) const {
    auto a = unproject(p, 0);
    gp_Lin ray(a, gp_Vec(a, unproject(p, 1)));
    IntCurvesFace_ShapeIntersector pick;
    pick.Load(shape, 1e-7);
    pick.Perform(ray, 0, 1e10);
    if (!pick.IsDone() || !pick.NbPnt())
      return {};
    return pick.Face(1);
  }
  int cellAt(QPointF p) const {
    auto f = pickFace(p);
    if (f.IsNull())
      return 0;
    for (int i = 1; i <= solids.Extent(); ++i)
      for (TopExp_Explorer it(solids(i), TopAbs_FACE); it.More(); it.Next())
        if (it.Current().IsSame(f))
          return i;
    return 0;
  }
  TopoDS_Edge edgeAt(QPointF p) const {
    TopoDS_Edge best;
    double dist = 13;
    for (TopExp_Explorer it(
             phase == Edge ? static_cast<const TopoDS_Shape &>(face) : shape,
             TopAbs_EDGE);
         it.More(); it.Next()) {
      auto e = TopoDS::Edge(it.Current());
      BRepAdaptor_Curve c(e);
      if (c.GetType() != GeomAbs_Line)
        continue;
      auto a = project(c.Value(c.FirstParameter())),
           b = project(c.Value(c.LastParameter()));
      double t = qBound(0.,
                        QPointF::dotProduct(p - a, b - a) /
                            qMax(1e-12, QPointF::dotProduct(b - a, b - a)),
                        1.);
      double d = QLineF(p, a + (b - a) * t).length();
      if (d < dist) {
        dist = d;
        best = e;
      }
    }
    return best;
  }
  std::optional<gp_Pnt> pointAt(QPointF p) const {
    std::optional<gp_Pnt> best;
    double dist = 14;
    for (TopExp_Explorer it(
             phase == OnEdge ? static_cast<const TopoDS_Shape &>(axis) : shape,
             TopAbs_EDGE);
         it.More(); it.Next()) {
      BRepAdaptor_Curve c(TopoDS::Edge(it.Current()));
      for (double f : {0., .5, 1.}) {
        auto pt = c.Value(c.FirstParameter() * (1 - f) + c.LastParameter() * f);
        auto d = QLineF(project(pt), p).length();
        if (d < dist) {
          dist = d;
          best = pt;
        }
      }
    }
    return best;
  }
  gp_Pnt world(double x, double y) const {
    return origin.Translated(gp_Vec(u) * x + gp_Vec(up) * y);
  }
  QPainterPath outline(const TopoDS_Face &f, bool local = false) const {
    QPainterPath path;
    for (TopExp_Explorer it(f, TopAbs_WIRE); it.More(); it.Next()) {
      QPolygonF poly;
      for (BRepTools_WireExplorer edge(TopoDS::Wire(it.Current()), f);
           edge.More(); edge.Next()) {
        auto e = edge.Current();
        BRepAdaptor_Curve c(e);
        int steps = c.GetType() == GeomAbs_Line ? 1 : 48;
        for (int i = 0; i <= steps; i++) {
          double t = double(i) / steps;
          if (e.Orientation() == TopAbs_REVERSED)
            t = 1 - t;
          auto pt =
              c.Value(c.FirstParameter() * (1 - t) + c.LastParameter() * t);
          if (local) {
            gp_Vec d(origin, pt);
            pt = gp_Pnt(d.Dot(u), d.Dot(up), 0);
          }
          poly << project(pt);
        }
      }
      path.addPolygon(poly);
      path.closeSubpath();
    }
    return path;
  }
  QStringList assignments(QString name) const {
    QStringList result;
    for (auto r : rows(root("Sections")))
      if (tokens(dataOf(r)["block"].toString()).contains(name))
        result << r->text(0);
    return result;
  }
  void paintEvent(QPaintEvent *) override {
    if (shape.IsNull() || !v->renderer_ ||
        (w->module_tabs_->currentIndex() != 2 && phase == Idle))
      return;
    if (!part() || dataOf(part())["brep"].toString() != file)
      return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    try {
      if (phase == Sketch || phase == Edge) {
        p.setPen(QPen(QColor("#f4c754"), 2));
        p.setBrush(QColor(255, 200, 30, 24));
        if (!face.IsNull())
          p.drawPath(outline(face, phase == Sketch));
        return;
      }
      if (phase == Limit || phase == Target) {
        p.setPen(QPen(QColor("#ffe064"), 2.5));
        for (auto &e : profile.entities()) {
          if (e.type == SketchEntityType::Line)
            p.drawLine(project(world(e.p1.x, e.p1.y)),
                       project(world(e.p2.x, e.p2.y)));
          else {
            QPolygonF poly;
            double a = e.start_angle, b = e.end_angle;
            if (b <= a)
              b += 2 * M_PI;
            for (int i = 0; i <= 64; i++) {
              double t = a + (b - a) * i / 64;
              poly << project(world(e.center.x + e.radius * cos(t),
                                    e.center.y + e.radius * sin(t)));
            }
            p.drawPolyline(poly);
          }
        }
        QLineF arrow(
            project(origin),
            project(origin.Translated(gp_Vec(n) * span * (flip ? .33 : -.33))));
        p.setPen(QPen(QColor("#ff5346"), 4));
        p.drawLine(arrow);
        for (double sign : {-1., 1.})
          p.drawLine(QLineF::fromPolar(17, arrow.angle() + 180 + sign * 25)
                         .translated(arrow.p2()));
        return;
      }
      if (phase == Preview) {
        const auto mid = center(shape);
        const auto anchor = mid.Translated(
            gp_Vec(planeNormal) * gp_Vec(mid, planePoint).Dot(planeNormal));
        gp_Ax3 a(anchor, planeNormal);
        gp_Vec x = gp_Vec(a.XDirection()) * span * .52,
               y = gp_Vec(a.YDirection()) * span * .52;
        QPolygonF poly;
        for (auto d : {x + y, x - y, -x - y, -x + y})
          poly << project(anchor.Translated(d));
        p.setPen(QPen(QColor("#ffd65a"), 2));
        p.setBrush(QColor(255, 210, 60, 80));
        p.drawPolygon(poly);
      }
      if (phase == Point || phase == Three || phase == OnEdge ||
          phase == Axis || phase == EdgeFirst) {
        p.setPen(QPen(QColor("#fff59c"), 3));
        for (auto q : points)
          p.drawEllipse(project(q), 5, 5);
        if (phase == Axis || phase == EdgeFirst) {
          auto e = edgeAt(cursor);
          if (!e.IsNull()) {
            BRepAdaptor_Curve c(e);
            p.drawLine(project(c.Value(c.FirstParameter())),
                       project(c.Value(c.LastParameter())));
          }
        } else if (auto pt = pointAt(cursor))
          p.drawEllipse(project(*pt), 6, 6);
      }
      if (phase == Face) {
        auto f = pickFace(cursor);
        if (!f.IsNull()) {
          p.setPen(QPen(Qt::yellow, 2));
          p.drawPath(outline(f));
        }
      }
      if (phase == Preview || phase == Cells || phase == Method || phase == Assign ||
          phase == Inspect || w->module_tabs_->currentIndex() == 2) {
        TopTools_IndexedDataMapOfShapeListOfShape parents;
        TopExp::MapShapesAndAncestors(shape, TopAbs_FACE, TopAbs_SOLID,
                                      parents);
        auto cam = v->renderer_->GetActiveCamera()->GetPosition();
        for (int i = 1; i <= solids.Extent(); ++i) {
          auto names = assignments(groups.value(i - 1));
          QColor color = names.isEmpty()    ? QColor(118, 185, 233, 32)
                         : names.size() > 1 ? QColor(255, 207, 25, 175)
                                            : QColor(23, 194, 100, 160);
          for (auto section : names)
            if (!byName(
                    "Materials",
                    dataOf(byName("Sections", section))["material"].toString()))
              color = QColor(244, 65, 52, 190);
          if (selected.contains(i))
            color = QColor(248, 91, 46, 156);
          if (hover == i)
            color = QColor(255, 215, 49, 110);
          p.setPen(QPen(QColor("#274b5d"), 1.2));
          p.setBrush(color);
          for (TopExp_Explorer it(solids(i), TopAbs_FACE); it.More();
               it.Next()) {
            auto f = TopoDS::Face(it.Current());
            if (parents.FindFromKey(f).Extent() > 1 ||
                BRepAdaptor_Surface(f).GetType() != GeomAbs_Plane)
              continue;
            if (gp_Vec(center(f), gp_Pnt(cam[0], cam[1], cam[2]))
                    .Dot(normal(f)) > 0)
              p.drawPath(outline(f));
          }
        }
      }
    } catch (const Standard_Failure &) {
    }
  }

  // Keep Gmsh's previous active model when a preview, validation or transaction
  // fails.
  struct ModelScope {
    std::string previous, temporary;
    bool keep = false;
    ModelScope() {
      if (!gmsh::isInitialized())
        gmsh::initialize();
      gmsh::model::getCurrent(previous);
    }
    ~ModelScope() {
      if (keep)
        return;
      try {
        if (!temporary.empty()) {
          gmsh::model::setCurrent(temporary);
          gmsh::model::remove();
        }
        gmsh::model::setCurrent(previous);
      } catch (...) {
      }
    }
  };
  ModelEdit patch(Row *row, QVariantMap d) {
    ModelEdit edit;
    edit.action = ModelEdit::Patch;
    edit.id = w->model_tree_adapter_->id_for_item(row);
    edit.kind = row->data(0, PropertyEditor::kKindRole).toString();
    edit.name = row->text(0);
    edit.params = d;
    return edit;
  }
  // Keep the original feature and group IDs. The order of solids returned
  // by the splitter is not a persistent identity.
  struct Replay {
    Row *target = nullptr, *last = nullptr;
    QHash<Row *, QVariantMap> definitions;
    QMap<int, QString> names;
    QList<ModelEdit> edits;
    QStringList files;
    bool committed = false;
    ~Replay() {
      if (!committed)
        for (const auto &f : files)
          QFile::remove(f);
    }
  };
  Replay *replay = nullptr;
  QString retryId;
  int side(gp_Pnt p) {
    auto offset = gp_Vec(planePoint, p).Dot(planeNormal);
    require(std::abs(offset) > 1e-7, "体域位置不明确，无法恢复指派");
    return offset > 0 ? 1 : -1;
  }
  void commit(const TopoDS_Shape &result, bool cut, bool baseFeature = false) {
    auto r = part();
    require(r && dataOf(r)["brep"].toString() == file,
            "部件已改变，请取消并重新选择");
    if (!replay) {
      for (auto f : rows(root("Features"))) {
        auto d = dataOf(f);
        if (d["part"] == r->text(0))
          require(!d["suppressed"].toBool() && !d["pending"].toBool(),
                  "请先恢复抑制项并重新生成部件");
      }
    }
    require(!result.IsNull() && BRepCheck_Analyzer(result).IsValid(),
            "几何无效，请重新选择");
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(result, TopAbs_SOLID, map);
    const double before = mass(shape), after = mass(result);
    require(after > 1e-9, "操作会移除整个部件");
    if (cut)
      require(after < before - 1e-8, "切削未穿过实体，请检查轮廓与方向");
    else if (!baseFeature)
      require(map.Extent() > solids.Extent() &&
                  std::abs(after - before) < before * 1e-7,
              "切面未穿过目标体，或体积不守恒");
    QDir folder(w->project_path_.isEmpty()
                    ? QDir::tempPath() + "/gmp_features"
                    : QFileInfo(w->project_path_).absolutePath() + "/features");
    require(folder.mkpath("."), "无法建立特征目录");
    auto token = QUuid::createUuid().toString(QUuid::Id128);
    auto base = folder.filePath(token);
    auto brep = base + ".brep", mesh = base + ".msh";
    if (replay)
      replay->files << brep << mesh;
    require(BRepTools::Write(result, brep.toUtf8().constData()),
            "无法保存实体");
    ModelScope scope;
    scope.temporary = token.toStdString();
    gmsh::model::add(scope.temporary);
    gmsh::vectorpair tags;
    gmsh::model::occ::importShapes(brep.toStdString(), tags, true, "brep");
    gmsh::model::occ::synchronize();
    require(int(tags.size()) == map.Extent(), "实体数量与网格区域不符");
    QVariantList ids;
    QStringList names;
    PhysicalGroupManifest manifest;
    manifest.mesh_path = mesh;
    manifest.mesh_dim = 3;
    for (int i = 0; i < map.Extent(); i++) {
      auto [dim, tag] = tags.at(i);
      require(dim == 3, "区域不是实体");
      double x, y, z;
      gmsh::model::occ::getCenterOfMass(3, tag, x, y, z);
      GProp_GProps props;
      BRepGProp::VolumeProperties(map(i + 1), props);
      require(props.CentreOfMass().Distance(gp_Pnt(x, y, z)) < span * 1e-6,
              "体域顺序不明确，请重新切分");
      ids << tag;
      auto name = QString("cell_%1_%2").arg(token.left(8)).arg(i + 1);
      if (replay && (baseFeature || cut)) {
        auto existing =
            tokens(dataOf(replay->target)["cell_groups"].toString());
        if (existing.size() == 1 && map.Extent() == 1)
          name = existing.first();
      } else if (replay) {
        name = replay->names.value(side(props.CentreOfMass()));
        require(map.Extent() == 2 && !name.isEmpty() && !names.contains(name),
                "无法确认切分两侧的体域，请检查切面");
      }
      names << name;
      int group =
          gmsh::model::addPhysicalGroup(3, {tag}, -1, name.toStdString());
      PhysicalGroupEntry entry;
      entry.name = name;
      entry.dim = 3;
      entry.tags = {group};
      entry.entity_count = 1;
      manifest.groups << entry;
    }
    QString err;
    double savedCurvature = 0;
    gmsh::option::getNumber("Mesh.MeshSizeFromCurvature", savedCurvature);
    auto restoreCurvature = qScopeGuard([&] {
      gmsh::option::setNumber("Mesh.MeshSizeFromCurvature", savedCurvature);
    });
    // Keep curved boundaries equally resolved after partitioning a drilled
    // part.
    gmsh::option::setNumber("Mesh.MeshSizeFromCurvature",
                            qMax(28., savedCurvature));
    bool ok = mesh_current_model(mesh, &err);
    require(ok, err);
    std::vector<size_t> nodes;
    std::vector<double> coords, uv;
    gmsh::model::mesh::getNodes(nodes, coords, uv);
    manifest.node_count = nodes.size();
    for (int i = 0; i < ids.size(); i++) {
      std::vector<int> types;
      std::vector<std::vector<size_t>> elems, indices;
      gmsh::model::mesh::getElements(types, elems, indices, 3, ids[i].toInt());
      for (auto &el : elems)
        manifest.groups[i].element_count += el.size();
      require(manifest.groups[i].is_valid(), "体域网格为空，未提交特征");
      manifest.element_count += manifest.groups[i].element_count;
      if (!types.empty() && types.front() == 4)
        manifest.element_type = "TET4";
    }
    QFile f(mesh);
    require(f.open(QIODevice::ReadOnly), "无法读取预览网格");
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(&f);
    manifest.mesh_sha256 = hash.result().toHex();
    auto name = w->unique_child_name(
        root("Features"), cut ? "Cut extrude-1" : "Partition cell-1");
    QVariantMap geo{{"brep", brep},
                    {"mesh", mesh},
                    {"gmsh_volume_tags", ids},
                    {"gmsh_volume_tag", ids.first()},
                    {"cell_groups", names.join(" ")},
                    {"volume", after}};
    QList<ModelEdit> edits;
    if (replay) {
      name = replay->target->text(0);
      if (cut)
        geo["distance"] = flip ? depth : -depth;
      replay->edits << patch(replay->target, geo);
      if (replay->target != replay->last) {
        shape = result;
        solids.Clear();
        TopExp::MapShapes(shape, TopAbs_SOLID, solids);
        return;
      }
      edits = replay->edits;
    } else {
      auto params = geo;
      params["part"] = r->text(0);
      params["type"] = cut ? "CutExtrude" : "Partition";
      params["parent_feature"] = dataOf(r)["feature"];
      auto xyz = [](auto a) { return QVariantList{a.X(), a.Y(), a.Z()}; };
      if (cut) {
        ModelEdit sketch;
        sketch.kind = "Sketches";
        sketch.name =
            w->unique_child_name(root("Sketches"), r->text(0) + "-Cut");
        sketch.params = {{"type", "Sketch2D"},
                         {"data", profile.to_yaml_string()},
                         {"plane", "XY"}};
        edits << sketch;
        params["sketch"] = sketch.name;
        params["origin"] = xyz(origin);
        params["normal"] = xyz(n);
        params["x_axis"] = xyz(u);
        params["end_condition"] =
            QStringList{"Blind", "UpToFace", "ThroughAll"}.at(limit);
        params["distance"] = flip ? depth : -depth;
      } else {
        params["point"] = xyz(planePoint);
        params["normal"] = xyz(planeNormal);
      }
      ModelEdit feature;
      feature.kind = "Features";
      feature.name = name;
      feature.params = params;
      edits << feature;
    }
    geo["feature"] = name;
    geo.remove("distance");
    edits << patch(r, geo);
    auto change = w->apply_model_edits(edits, ModelSession::Draft);
    require(change.ok, change.error);
    scope.keep = true;
    if (replay)
      replay->committed = true;
    cancel();
    shape = result;
    file = brep;
    groups = names;
    solids.Clear();
    TopExp::MapShapes(shape, TopAbs_SOLID, solids);
    w->model_tree_adapter_->project_document();
    w->model_tree_->setCurrentItem(part());
    w->refresh_module_pages();
    w->gmsh_panel_->note_external_model_loaded("part: " + part()->text(0),
                                               brep);
    emit w->gmsh_panel_->volume_groups(names);
    emit w->gmsh_panel_->mesh_written(mesh);
    emit w->gmsh_panel_->mesh_manifest(manifest.to_variant_map());
    w->module_tabs_->setCurrentIndex(1);
    w->model_tree_->setCurrentItem(part());
    v->set_part_presentation(true);
    v->apply_stage_view(4);
    v->orbit_camera(-17, 9, 1.08);
    w->refresh_part_tree();
    if (auto current = w->part_tree_->currentItem())
      current->setExpanded(true);
    say(QString("%1 · %2 个体 · 体积 %3 mm³")
            .arg(name)
            .arg(map.Extent())
            .arg(after, 0, 'f', 2));
  }
  void performCut(TopoDS_Face target = {}) {
    auto direction = flip ? n : n.Reversed();
    if (limit == 2)
      depth = span * 1.1;
    if (limit == 1) {
      require(!target.IsNull() &&
                  BRepAdaptor_Surface(target).GetType() == GeomAbs_Plane &&
                  normal(target).IsParallel(n, 1e-7),
              "请选择与草图平行的平面终止面");
      depth = gp_Vec(origin, center(target)).Dot(direction);
      require(depth > 1e-7, "终止面不在切削方向上，请重选");
    }
    QTemporaryDir tmp;
    require(tmp.isValid(), "无法创建临时目录");
    ModelScope tool;
    auto out = extrude_sketch(profile, flip ? depth : -depth,
                              tmp.filePath("cut.brep"));
    tool.temporary = out.gmsh_model_name.toStdString();
    require(out.ok && !out.brep_path.isEmpty(), out.error);
    TopoDS_Shape prism;
    BRep_Builder builder;
    require(BRepTools::Read(prism, out.brep_path.toUtf8().constData(), builder),
            "无法读取切削工具");
    gp_Trsf tr;
    tr.SetDisplacement(gp_Ax3(), frame);
    prism = BRepBuilderAPI_Transform(prism, tr, true).Shape();
    int index = 0;
    for (TopExp_Explorer it(prism, TopAbs_SOLID); it.More(); it.Next()) {
      ++index;
      BRepAlgoAPI_Common overlap(shape, it.Current());
      require(overlap.IsDone() && mass(overlap.Shape()) > 1e-9,
              QString("轮廓 %1 未穿过实体，请翻向或重画").arg(index));
      if (limit == 1) {
        BRepAlgoAPI_Common end(target, it.Current());
        GProp_GProps a;
        if (end.IsDone())
          BRepGProp::SurfaceProperties(end.Shape(), a);
        require(std::abs(a.Mass() - mass(it.Current()) / depth) <
                    qMax(1e-7, a.Mass() * 1e-6),
                QString("终止面未完整覆盖轮廓 %1，请重选").arg(index));
      }
    }
    BRepAlgoAPI_Cut operation(shape, prism);
    require(operation.IsDone(), "切削失败，请检查方向和深度");
    gmsh::model::setCurrent(tool.temporary);
    gmsh::model::remove();
    tool.temporary.clear();
    gmsh::model::setCurrent(tool.previous);
    tool.keep = true;
    commit(operation.Shape(), true);
  }
  void split() {
    gp_Pln plane(planePoint, planeNormal);
    TopTools_ListOfShape objects, tools;
    tools.Append(BRepBuilderAPI_MakeFace(plane).Face());
    for (int i = 1; i <= solids.Extent(); ++i)
      if (selected.contains(i))
        objects.Append(solids(i));
    BRepAlgoAPI_Splitter op;
    op.SetArguments(objects);
    op.SetTools(tools);
    op.Build();
    require(op.IsDone(), "切分失败，请重选切面");
    auto result = op.Shape();
    if (selected.size() < solids.Extent()) {
      TopTools_ListOfShape all;
      all.Append(result);
      for (int i = 1; i <= solids.Extent(); ++i)
        if (!selected.contains(i))
          all.Append(solids(i));
      BRepAlgoAPI_Splitter join;
      join.SetArguments(all);
      join.Build();
      require(join.IsDone(), "无法保留共享界面");
      result = join.Shape();
    }
    commit(result, false);
  }

  // Follow explicit parents. Reject a missing link, a cycle or an ambiguous
  // branch before producing any replacement geometry.
  QList<Row *> history(Row *r) {
    QList<Row *> remaining, ordered;
    for (auto f : rows(root("Features")))
      if (dataOf(f)["part"] == r->text(0))
        remaining << f;
    QString parent;
    while (!remaining.isEmpty()) {
      Row *next = nullptr;
      for (auto f : remaining) {
        auto d = dataOf(f);
        if (d["parent_feature"].toString() != parent)
          continue;
        require(!next && !d.contains("unresolved_parent_feature"),
                "父特征引用不唯一");
        next = f;
      }
      require(next, "特征链缺少父项或存在循环");
      ordered << next;
      remaining.removeOne(next);
      parent = next->text(0);
    }
    return ordered;
  }

  gp_XYZ coords(QVariant value) {
    auto xyz = value.toList();
    require(xyz.size() == 3, "特征坐标缺失");
    return gp_XYZ(xyz.at(0).toDouble(), xyz.at(1).toDouble(),
                  xyz.at(2).toDouble());
  }

  void replayCut(const QVariantMap &d) {
    origin = gp_Pnt(coords(d["origin"]));
    n = gp_Dir(coords(d["normal"]));
    u = gp_Dir(coords(d["x_axis"]));
    frame = gp_Ax3(origin, n, u);
    up = frame.YDirection();
    int supports = 0;
    for (TopExp_Explorer it(shape, TopAbs_FACE); it.More(); it.Next()) {
      auto f = TopoDS::Face(it.Current());
      BRepAdaptor_Surface surface(f);
      if (surface.GetType() != GeomAbs_Plane || !normal(f).IsEqual(n, 1e-7) ||
          surface.Plane().Distance(origin) > 1e-6)
        continue;
      BRepClass_FaceClassifier classifier(f, origin, 1e-6);
      if (classifier.State() == TopAbs_IN || classifier.State() == TopAbs_ON)
        ++supports;
    }
    require(supports == 1,
            "切削草图的父面引用失效，请恢复覆盖草图原点的拉伸长度");
    auto sketch = byName("Sketches", d["sketch"].toString());
    require(sketch, "切削草图已丢失");
    if (w->editing_feature_id_ == keyOf(replay->target) &&
        w->active_sketch_doc_) {
      profile = *w->active_sketch_doc_;
      replay->edits << patch(sketch, {{"data", profile.to_yaml_string()}});
    } else
      require(profile.from_yaml_string(dataOf(sketch)["data"].toString()),
              "无法读取切削草图");
    limit = QStringList{"Blind", "UpToFace", "ThroughAll"}.indexOf(
        d["end_condition"].toString());
    require(limit >= 0, "切削终止类型缺失");
    flip = d["distance"].toDouble() > 0;
    depth = std::abs(d["distance"].toDouble());
    TopoDS_Face target;
    if (limit == 1) {
      auto point = origin.Translated(gp_Vec(n) * d["distance"].toDouble());
      for (TopExp_Explorer it(shape, TopAbs_FACE); it.More(); it.Next()) {
        auto f = TopoDS::Face(it.Current());
        BRepAdaptor_Surface support(f);
        if (support.GetType() != GeomAbs_Plane ||
            !normal(f).IsParallel(n, 1e-7) ||
            support.Plane().Distance(point) > 1e-6)
          continue;
        require(target.IsNull(), "存在多个终止面，请重新定位");
        target = f;
      }
    }
    performCut(target);
  }

  void regenerate(Row *focus, const QString &action, QVariantMap changed,
                  const SketchDocument *source, Replay &plan) {
    auto r = byName("Parts", dataOf(focus)["part"].toString());
    require(r, "找不到源部件");
    auto chain = history(r);
    int index = chain.indexOf(focus);
    require(index >= 0, "特征不属于当前部件");
    auto base = chain.first();
    require(dataOf(base)["type"] == "Extrude" &&
                dataOf(r).value("base_shape", "Solid") == "Solid",
            "此特征链需要三维实体拉伸基体");
    w->model_tree_->setCurrentItem(r);
    require(load() && part() == r, "无法读取上一次保存的部件");
    if (action == "delete") {
      require(index > 0, "请从部件菜单删除包含基本特征的整个部件");
      while (chain.size() > index) {
        auto remove = patch(chain.takeLast(), {});
        remove.action = ModelEdit::Remove;
        plan.edits << remove;
      }
    }
    QList<Row *> active;
    for (int i = 0; i < chain.size(); ++i) {
      auto f = chain[i];
      auto d = dataOf(f);
      bool disabled = d["suppressed"].toBool();
      if (action == "suppress" && i >= index)
        disabled = true;
      if ((action == "resume" && i <= index) || action == "all")
        disabled = false;
      require(i || !disabled, "不能抑制基本特征");
      if (disabled != d["suppressed"].toBool())
        plan.edits << patch(f, {{"suppressed", disabled}});
      if (disabled)
        continue;
      require(i == active.size(), "请先恢复父特征");
      active << f;
      QVariantMap values;
      if (d["pending"].toBool()) {
        values = d["pending_values"].toMap();
        if (d.contains("pending_distance"))
          values["distance"] = d["pending_distance"];
        values["pending"] = false;
        values["pending_values"] = QVariantMap{};
      }
      if (focus == f)
        values.insert(changed);
      if (!values.isEmpty())
        plan.edits << patch(f, values);
      d.insert(values);
      plan.definitions.insert(f, d);
    }
    plan.last = active.last();
    plan.target = base;
    auto sketch = byName("Sketches", dataOf(base)["sketch"].toString());
    require(sketch, "找不到基础草图");
    SketchDocument original;
    if (!source) {
      require(original.from_yaml_string(dataOf(sketch)["data"].toString()),
              "无法读取基础草图");
      source = &original;
    } else if (w->editing_feature_id_ == keyOf(base)) {
      plan.edits << patch(sketch, {{"data", source->to_yaml_string()}});
    }
    const double distance = plan.definitions[base]["distance"].toDouble();
    QTemporaryDir temporary;
    require(temporary.isValid(), "无法创建重建目录");
    auto brep = temporary.filePath("base.brep");
    {
      ModelScope scope;
      auto out = extrude_sketch(*source, distance, brep);
      scope.temporary = out.gmsh_model_name.toStdString();
      require(out.ok, out.error);
      BRep_Builder builder;
      require(BRepTools::Read(shape, brep.toUtf8().constData(), builder),
              "无法读取拉伸结果");
      Bnd_Box box;
      BRepBndLib::Add(shape, box);
      span = box.CornerMin().Distance(box.CornerMax());
    }
    commit(shape, false, true);
    for (int i = 1; i < active.size(); ++i) {
      plan.target = active[i];
      auto d = plan.definitions[plan.target];
      if (d["type"] == "CutExtrude") {
        replayCut(d);
      } else {
        require(d["type"] == "Partition" && solids.Extent() == 1,
                "多体切分需要重新确认所选体");
        planePoint = gp_Pnt(coords(d["point"]));
        planeNormal = gp_Dir(coords(d["normal"]));
        auto old = dataOf(plan.target);
        auto names = tokens(old["cell_groups"].toString());
        require(names.size() == 2, "原体域标识缺失");
        TopoDS_Shape previous;
        BRep_Builder builder;
        require(BRepTools::Read(previous,
                                old["brep"].toString().toUtf8().constData(),
                                builder),
                "找不到原切分几何，无法确认指派");
        TopTools_IndexedMapOfShape oldSolids;
        TopExp::MapShapes(previous, TopAbs_SOLID, oldSolids);
        require(oldSolids.Extent() == 2, "旧体域数量有变化");
        plan.names.clear();
        for (int j = 1; j <= 2; ++j) {
          GProp_GProps props;
          BRepGProp::VolumeProperties(oldSolids(j), props);
          auto delta =
              gp_Vec(gp_Pnt(coords(old["point"])), props.CentreOfMass())
                  .Dot(gp_Dir(coords(old["normal"])));
          require(std::abs(delta) > 1e-7, "旧体域位置不明确");
          plan.names[delta > 0 ? 1 : -1] = names[j - 1];
        }
        require(plan.names.size() == 2, "旧体域不在切面两侧");
        selected = {1};
        split();
      }
    }
  }
  QLabel *rebuildLabel;
  QPushButton *retry;
  bool rebuild(Row *focus, QString action, QVariantMap changes = {},
               const SketchDocument *source = nullptr) {
    cancel();
    retryId = keyOf(focus);
    if (!w->active_sketch_doc_)
      w->module_tabs_->setCurrentIndex(1);
    Replay plan;
    QScopedValueRollback<Replay *> guard(replay, &plan);
    safe([&] { regenerate(focus, action, changes, source, plan); });
    if (!plan.committed) {
      auto error = hint->text();
      auto object = plan.target ? plan.target->text(0) : focus->text(0);
      selected.clear();
      safe([this] { load(); });
      rebuildLabel->setText(QString("%1 重建失败 · %2。已保留上次几何与网格。")
                                .arg(object, error));
      rebuildLabel->setStyleSheet("color:#b74619");
    } else {
      rebuildLabel->setText(
          "重建成功 · 已更新几何与网格，请复核截面和分析输入");
      rebuildLabel->setStyleSheet("color:#146746");
    }
    retry->setVisible(!plan.committed);
    rebuildLabel->parentWidget()->show();
    return plan.committed;
  }

  void editSecondary(Row *f) {
    auto d = dataOf(f);
    if (d["pending"].toBool())
      d.insert(d["pending_values"].toMap());
    const bool cut = d["type"] == "CutExtrude";
    require(cut || d["type"] == "Partition", "此特征没有可编辑的建模参数");
    QDialog editor(w);
    editor.setWindowTitle("编辑特征");
    editor.setObjectName("secondaryFeatureDialog");
    QFormLayout layout(&editor);
    layout.addRow("名称", new QLabel(f->text(0)));
    layout.addRow("父特征", new QLabel(d["parent_feature"].toString()));
    layout.addRow("运算", new QLabel(cut ? "切削 · 拉伸" : "切分 · 平面"));
    auto xyz = [](gp_XYZ p) {
      return QString("(%1, %2, %3)").arg(p.X()).arg(p.Y()).arg(p.Z());
    };
    auto normal = gp_Dir(coords(d["normal"]));
    auto initial = coords(d[cut ? "origin" : "point"]);
    layout.addRow(cut ? "草图原点" : "平面通过点", new QLabel(xyz(initial)));
    layout.addRow("法向", new QLabel(xyz(normal.XYZ())));
    auto amount = new QDoubleSpinBox(&editor);
    amount->setObjectName("featureAmount");
    amount->setDecimals(6);
    amount->setRange(cut ? 1e-6 : -1e8, 1e8);
    auto flipBox = new QCheckBox("反向", &editor);
    auto end = new QComboBox(&editor);
    QStringList keys{"Blind", "UpToFace", "ThroughAll"};
    if (cut) {
      layout.addRow("草图", new QLabel(d["sketch"].toString()));
      end->setObjectName("featureEnd");
      end->addItems({"指定深度", "到面", "贯穿所有"});
      int choice = keys.indexOf(d["end_condition"].toString());
      require(choice >= 0, "找不到原终止条件");
      end->setCurrentIndex(choice);
      if (choice != 1)
        qobject_cast<QStandardItemModel *>(end->model())
            ->item(1)
            ->setEnabled(false);
      layout.addRow("终止类型", end);
      amount->setValue(std::abs(d["distance"].toDouble()));
      amount->setEnabled(!choice);
      connect(end, &QComboBox::currentIndexChanged, amount,
              [amount](int i) { amount->setEnabled(!i); });
      flipBox->setChecked(d["distance"].toDouble() > 0);
      layout.addRow("深度", amount);
      layout.addRow(flipBox);
    } else {
      flipBox->hide();
      end->hide();
      layout.addRow("沿法向偏移", amount);
    }
    auto regenerate = new QCheckBox("确定时重新生成");
    regenerate->setObjectName("featureRegenerate");
    regenerate->setChecked(true);
    layout.addRow(regenerate);
    auto buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText("确定");
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    layout.addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &editor, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &editor, &QDialog::reject);
    if (!editor.exec())
      return;
    QVariantMap changed;
    if (cut) {
      changed["end_condition"] = keys.at(end->currentIndex());
      changed["distance"] = amount->value() * (flipBox->isChecked() ? 1 : -1);
    } else {
      auto p = initial + normal.XYZ() * amount->value();
      changed["point"] = QVariantList{p.X(), p.Y(), p.Z()};
    }
    if (regenerate->isChecked())
      rebuild(f, "edit", changed);
    else {
      auto result = w->apply_model_edits(
          {patch(f, {{"pending", true}, {"pending_values", changed}})},
          ModelSession::Draft);
      require(result.ok, result.error);
    }
  }

  void featureAction(Row *f, QString action) {
    if (!f || w->active_sketch_doc_ || w->active_ui_context_.mesh_running ||
        w->active_job_item_)
      return;
    auto r = byName("Parts", dataOf(f)["part"].toString());
    require(r, "特征尚未关联到部件");
    auto chain = history(r);
    int i = chain.indexOf(f);
    require(i >= 0, "未找到此特征");
    auto d = dataOf(f);
    if (action == "rename")
      return w->rename_item(f);
    if (d["suppressed"].toBool() &&
        (action == "edit" || action == "sketch" || action == "path")) {
      say("请先恢复被抑制的特征");
      return;
    }
    if (action == "sketch" || action == "path" ||
        (action == "edit" && !i &&
         (d["type"] == "Planar" || d["type"] == "Sweep"))) {
      auto sketch =
          byName("Sketches",
                 d[action == "path" ? "path_sketch" : "sketch"].toString());
      require(sketch, "草图引用失效");
      auto settings = dataOf(r);
      settings["editing_path"] = action == "path";
      w->start_part_sketch(r->text(0), settings,
                           dataOf(sketch)["data"].toString(), keyOf(f));
      return;
    }
    if (action == "edit") {
      if (!i)
        w->edit_extrusion(f);
      else
        editSecondary(f);
      return;
    }
    if (action == "parents" || action == "children") {
      const bool parents = action == "parents";
      QStringList names;
      for (int j = 0; j < chain.size(); ++j)
        if (parents ? j < i : j > i)
          names << chain[j]->text(0);
      QMessageBox info(QMessageBox::Information,parents ? "显示父特征" : "显示子特征",
                       f->text(0) + "\n" + names.join(" → "), QMessageBox::Ok,w);
      info.button(QMessageBox::Ok)->setText("确定");
      info.exec();
      return;
    }
    if (action == "delete" || action == "suppress") {
      require(i > 0, "不能抑制或单独删除基本特征");
      const bool remove = action == "delete";
      QStringList affected;
      for (auto child : chain.mid(i))
        affected << child->text(0);
      QString text = affected.join(" → ") + "\n" +
                     (remove ? "以上特征将被永久删除，无法恢复。"
                             : "以上特征将同时被抑制。");
      text += "\n将重新生成部件，请复核实例、截面和网格。";
      QMessageBox confirm(QMessageBox::Question, remove ? "删除特征" : "抑制特征", text,
                          QMessageBox::Yes | QMessageBox::No,w);
      confirm.button(QMessageBox::Yes)->setText(remove ? "删除" : "抑制");
      confirm.button(QMessageBox::No)->setText("取消");
      confirm.setDefaultButton(QMessageBox::No);
      if (confirm.exec()!=QMessageBox::Yes)
        return;
    }
    rebuild(f, action);
  }

  void featureMenu(QMenu *menu, Row *f) {
    const auto d = dataOf(f);
    auto r = byName("Parts", d["part"].toString());
    auto id = keyOf(f);
    const auto session = w->model_session_.session_id();
    bool base = d["parent_feature"].toString().isEmpty();
    bool children = false;
    for (auto child : rows(root("Features")))
      if (dataOf(child)["parent_feature"] == f->text(0))
        children = true;
    bool suppressed = d["suppressed"].toBool();
    auto add = [&](QString text, QString action, bool enabled = true) {
      auto a = menu->addAction(text, this, [this, session, id, action] {
        if (session == w->model_session_.session_id())
          w->feature_action_(
              w->model_tree_adapter_->item_for_id(core::ObjectId(id)), action);
      });
      a->setObjectName("feature_" + action);
      a->setEnabled(r && enabled);
    };
    add("编辑…", "edit", !suppressed);
    add("编辑草图…", "sketch",
        !suppressed && !d["sketch"].toString().isEmpty());
    if (!d["path_sketch"].toString().isEmpty())
      add("编辑路径…", "path", !suppressed);
    add("重命名…", "rename");
    menu->addSeparator();
    add("显示父特征", "parents", !base);
    add("显示子特征", "children", children);
    menu->addSeparator();
    bool solid = r && dataOf(r).value("base_shape", "Solid") == "Solid" &&
                 dataOf(r).value("base_operation", "Extrude") == "Extrude";
    add("抑制…", "suppress", solid && !base && !suppressed);
    add("恢复", "resume", solid && suppressed);
    add("恢复全部", "all", solid);
    add("重新生成", "regenerate", solid);
    add("删除…", "delete", solid && !base);
  }
  QFormLayout *form(QString title) {
    dismiss();
    dialog = new QDialog(w, Qt::Tool);
    dialog->setWindowTitle(title);
    dialog->setWindowModality(Qt::NonModal);
    connect(dialog, &QDialog::rejected, this, [this] { cancel(); });
    auto layout = new QFormLayout(dialog);
    auto head = new QLabel("<b>" + title + "</b>");
    layout->addRow(head);
    return layout;
  }
  void showForm() {
    dialog->setMinimumWidth(295);
    dialog->adjustSize();
    dialog->move(w->mapToGlobal(QPoint(20, 126)));
    dialog->show();
    dialog->raise();
  }
  template <class F>
  void accept(QFormLayout *layout, QString id, F callback,
              QString label = "确定") {
    auto box =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto ok = box->button(QDialogButtonBox::Ok);
    ok->setObjectName(id);
    ok->setText(label);
    box->button(QDialogButtonBox::Cancel)->setText("取消");
    layout->addRow(box);
    auto error = new QLabel;
    error->setWordWrap(true);
    error->setStyleSheet("color:#ad341a;");
    layout->addRow(error);
    connect(box, &QDialogButtonBox::rejected, this, [this] { cancel(); });
    connect(box, &QDialogButtonBox::accepted, this, [this, callback, error] {
      safe(callback);
      if (dialog && dialog == error->window() && error->isVisible())
        error->setText(hint->text());
    });
    showForm();
  }
  void enterSketch(TopoDS_Edge edge) {
    BRepAdaptor_Curve curve(edge);
    n = normal(face);
    origin = center(face);
    up = curve.Line().Direction();
    u = up.Crossed(n);
    double side = gp_Vec(origin, center(edge)).Dot(u);
    if (side < 0) {
      up.Reverse();
      u.Reverse();
    }
    int o = orientation->currentIndex();
    if (o == 1) {
      up.Reverse();
      u.Reverse();
    }
    if (o >= 2) {
      auto right = u;
      u = up.Reversed();
      up = right;
      if (o == 3) {
        u.Reverse();
        up.Reverse();
      }
    }
    frame = gp_Ax3(origin, n, u);
    saved = vtkSmartPointer<vtkCamera>::New();
    saved->DeepCopy(v->renderer_->GetActiveCamera());
    phaseTo(Sketch);
    w->module_tabs_->setCurrentIndex(0);
    w->module_work_window_->hide();
    w->draft_part_name_ = part()->text(0);
    w->active_sketch_doc_ = new SketchDocument;
    w->active_sketch_item_ = nullptr;
    w->active_sketch_yaml_ = w->active_sketch_doc_->to_yaml_string();
    w->sketch_undo_stack_.clear();
    w->sketch_redo_stack_.clear();
    w->sketch_panel_->set_editing(true, w->draft_part_name_);
    v->set_sketch_document(w->active_sketch_doc_);
    v->set_sketch_size(span * .82);
    w->sync_active_ui_context();
    w->update_command_availability();
    raise();
    update();
    emit v->sketch_prompt("切削草图 · 在黄色面轮廓内绘制闭合截面");
  }
  bool leaveSketch(bool finish) {
    if (phase != Sketch)
      return false;
    if (finish) {
      profile = *w->active_sketch_doc_;
      int count = 0;
      for (auto &loop : profile.closed_loops())
        count += loop.size();
      if (!count || count != profile.entity_count()) {
        emit v->sketch_prompt("切削需要闭合轮廓，请修复开放边");
        return true;
      }
    }
    v->set_sketch_document(nullptr);
    delete w->active_sketch_doc_;
    w->active_sketch_doc_ = nullptr;
    w->draft_part_name_.clear();
    w->sketch_panel_->set_editing(false);
    w->sketch_undo_stack_.clear();
    w->sketch_redo_stack_.clear();
    w->active_sketch_yaml_.clear();
    w->action_undo_->setEnabled(false);
    w->action_redo_->setEnabled(false);
    w->module_tabs_->setCurrentIndex(1);
    w->model_tree_->setCurrentItem(part());
    w->sync_active_ui_context();
    w->update_command_availability();
    v->set_part_presentation(true);
    v->renderer_->GetActiveCamera()->DeepCopy(saved);
    v->render_window_->Render();
    if (finish)
      editCut();
    else
      cancel();
    return true;
  }
  void editCut() {
    phaseTo(Limit, "核对切削方向与终止条件");
    auto l = form("编辑切削");
    auto options = new QComboBox;
    options->setObjectName("cutLimit");
    options->addItems(
        {"给定深度 (Blind)", "到指定面 (Up to Face)", "贯穿 (Through All)"});
    options->setCurrentIndex(limit);
    l->addRow("终止条件", options);
    auto value = new QDoubleSpinBox;
    value->setDecimals(5);
    value->setRange(.00001, 1e9);
    value->setValue(depth);
    value->setSuffix(" mm");
    l->addRow("深度", value);
    l->setRowVisible(value, limit == 0);
    connect(options, &QComboBox::currentIndexChanged, this,
            [this, value, l](int i) {
              limit = i;
              l->setRowVisible(value, i == 0);
              dialog->adjustSize();
            });
    auto reverse = new QPushButton("⇄  翻转方向");
    reverse->setObjectName("cutFlip");
    reverse->setCheckable(true);
    reverse->setChecked(flip);
    connect(reverse, &QPushButton::toggled, this, [this](bool on) {
      flip = on;
      update();
    });
    l->addRow("方向", reverse);
    accept(l, "cutOk", [this, value] {
      depth = value->value();
      if (limit == 1) {
        dismiss();
        phaseTo(Target, "选择切削的终止面");
        return;
      }
      performCut();
    });
  }
  void partitionDialog() {
    auto l = form("创建切分");
    auto type = new QHBoxLayout;
    for (auto s : {"边", "面", "体"}) {
      auto b = new QRadioButton(s);
      bool cell = b->text() == "体";
      b->setEnabled(cell);
      b->setChecked(cell);
      type->addWidget(b);
    }
    l->addRow("类型", type);
    auto list = new QListWidget;
    list->setMaximumHeight(112);
    list->addItems({"定义切割平面", "使用基准面", "拉伸或扫掠边", "延伸面"});
    for (int i = 1; i < list->count(); ++i)
      list->item(i)->setFlags(Qt::NoItemFlags);
    list->setCurrentRow(0);
    l->addRow("方法", list);
    list->setObjectName("partitionMethods");
    auto choose = [this, list](QListWidgetItem *item) {
      if (!dialog || list->window() != dialog || item != list->item(0))
        return;
      dismiss();
      if (solids.Extent() > 1)
        phaseTo(Cells, "选择待切分的体 · Shift 加选 / Ctrl 减选 · 中键完成");
      else {
        selected = {1};
        phaseTo(Method, "选择切割平面的定义方式");
      }
      v->vtk_widget_->setFocus();
    };
    connect(list, &QListWidget::itemClicked, dialog, choose);
    connect(list, &QListWidget::itemActivated, dialog, choose);
    auto cancelBox = new QDialogButtonBox(QDialogButtonBox::Cancel);
    cancelBox->button(QDialogButtonBox::Cancel)->setText("取消");
    connect(cancelBox, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    l->addRow(cancelBox);
    showForm();
    list->setFocus();
  }
  void preview() {
    previewSource = phase;
    phaseTo(
        Preview,
        QString("已选择 %1 个体 · 检查切面后创建切分").arg(selected.size()));
  }
  void backStep() {
    switch (phase) {
    case Preview:
      if (previewSource == Three)
        phaseTo(Three, "重选第三个点");
      else if (previewSource == OnEdge)
        phaseTo(OnEdge, "重选该边上的顶点或中点");
      else
        phaseTo(Axis, "重选直边作为切面法向");
      break;
    case Target:
      editCut();
      break;
    case Limit:
      dismiss();
      phaseTo(Edge, "重新选择定向边");
      break;
    case Edge:
      face.Nullify();
      phaseTo(Face, "选择切削草图所在的平面");
      break;
    case Axis:
      points.clear();
      phaseTo(Point, "选择切面上的点");
      break;
    case OnEdge:
      axis.Nullify();
      phaseTo(EdgeFirst, "选择直边");
      break;
    case Three:
      if (!points.empty()) {
        points.removeLast();
        say("重选点");
        update();
        break;
      }
      [[fallthrough]];
    default:
      points.clear();
      axis.Nullify();
      phaseTo(Method, "选择切割平面的定义方式");
    }
  }
  void pick(QPointF pos, Qt::KeyboardModifiers mods) {
    switch (phase) {
    case Face: {
      auto f = pickFace(pos);
      require(!f.IsNull() && BRepAdaptor_Surface(f).GetType() == GeomAbs_Plane,
              "请选择实体上的平面");
      face = f;
      phaseTo(Edge, "选择定向直边 · 默认竖直在右");
      break;
    }
    case Edge: {
      auto edge = edgeAt(pos);
      require(!edge.IsNull(), "请在所选面上选择一条直边");
      enterSketch(edge);
      break;
    }
    case Target:
      performCut(pickFace(pos));
      break;
    case Cells:
    case Assign: {
      int id = cellAt(pos);
      require(id > 0, "请在部件上选择体域");
      if (mods.testFlag(Qt::ControlModifier))
        selected.remove(id);
      else {
        if (!mods.testFlag(Qt::ShiftModifier))
          selected.clear();
        selected.insert(id);
      }
      say(QString("已选 %1 个体 · %2 · 中键完成")
              .arg(selected.size())
              .arg(groups.value(id - 1)));
      update();
      break;
    }
    case Point:
    case Three:
    case OnEdge: {
      auto p = pointAt(pos);
      require(p.has_value(), "请选择顶点或边中点");
      if (phase == Point) {
        points = {*p};
        planePoint = *p;
        phaseTo(Axis, "选择一条直边作为切面法向");
      } else if (phase == OnEdge) {
        planePoint = *p;
        preview();
      } else {
        for (auto &other : points)
          require(other.Distance(*p) > 1e-7, "请选不同的点");
        if (points.size() == 2) {
          gp_Vec d =
              gp_Vec(points[0], points[1]).Crossed(gp_Vec(points[0], *p));
          require(d.Magnitude() > 1e-7, "三点不能共线，请重选第三点");
          planeNormal = d;
          planePoint = points[0];
          preview();
        } else {
          points << *p;
          say(QString("选择第 %1 个点").arg(points.size() + 1));
        }
      }
      break;
    }
    case Axis:
    case EdgeFirst: {
      axis = edgeAt(pos);
      require(!axis.IsNull(), "请选择直边");
      planeNormal = BRepAdaptor_Curve(axis).Line().Direction();
      if (phase == EdgeFirst)
        phaseTo(OnEdge, "选择该边上的顶点或中点");
      else
        preview();
      break;
    }
    default:
      break;
    }
  }
  bool eventFilter(QObject *, QEvent *e) override {
    if (e->type() == QEvent::Resize)
      setGeometry(parentWidget()->rect());
    if (e->type() == QEvent::Wheel || e->type() == QEvent::MouseMove)
      if (phase != Idle || w->module_tabs_->currentIndex() == 2)
        update();
    if (phase == Sketch || phase == Idle || phase == Inspect || phase == Limit)
      return false;
    if (e->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
      cancel();
      return true;
    }
    auto m = dynamic_cast<QMouseEvent *>(e);
    if (!m)
      return false;
    if (m->modifiers().testFlag(Qt::AltModifier) &&
        m->modifiers().testFlag(Qt::ControlModifier))
      return false;
    cursor = m->position();
    if (e->type() == QEvent::MouseMove) {
      if (phase == Assign || phase == Cells)
        safe([&] { hover = cellAt(cursor); });
      update();
      return false;
    }
    if (m->button() != Qt::LeftButton && m->button() != Qt::MiddleButton)
      return false;
    if (e->type() == QEvent::MouseButtonPress)
      safe([&] {
        if (m->button() == Qt::MiddleButton)
          completeSelection();
        else
          pick(cursor, m->modifiers());
      });
    return true;
  }

  QLineEdit *field(QFormLayout *l, QString label, QString id, QString value) {
    auto edit = new QLineEdit(value);
    edit->setObjectName(id);
    l->addRow(label, edit);
    return edit;
  }
  void validate(QString kind, QString name) {
    require(
        QRegularExpression("^[A-Za-z_][A-Za-z0-9_-]*$").match(name).hasMatch(),
        "名称请使用字母、数字、下划线或短横线");
    require(!w->child_name_exists(root(kind), name), "名称已存在，请重新输入");
  }
  void saveEdits(QList<ModelEdit> edits) {
    auto result = w->apply_model_edits(edits, ModelSession::Draft);
    require(result.ok, result.error);
    if (result.structural)
      w->model_tree_adapter_->project_document();
    w->refresh_module_pages();
    w->refresh_part_tree();
    cancel();
    w->module_tabs_->setCurrentIndex(2);
    w->module_work_window_->hide();
    update();
  }
  Row *byName(QString kind, QString name) {
    for (auto r : rows(root(kind)))
      if (r->text(0) == name)
        return r;
    return nullptr;
  }
  void materialDialog(QString existing = {}) {
    auto source = byName("Materials", existing);
    const auto original = source ? dataOf(source) : QVariantMap{};
    auto identity = keyOf(source);
    if (!existing.isEmpty())
      require(source &&
                  (original["type"] == "ComputeIsotropicElasticityTensor" ||
                   original["type"] == "ComputeElasticityTensor"),
              "请选择弹性材料");
    auto l = form("编辑材料");
    auto name = field(l, "名称", "materialName",
                      w->unique_child_name(root("Materials"), "Material-1"));
    auto type = new QComboBox;
    type->setObjectName("elasticType");
    type->addItem("机械 → 弹性 → 各向同性");
    type->addItem("机械 → 弹性 → 正交各向异性");
    l->addRow("材料行为", type);
    auto E = field(l, "杨氏模量 (Pa)", "elasticE", "");
    auto nu = field(l, "泊松比", "elasticNu", "");
    auto stiffness = new QTableWidget(3, 3);
    stiffness->setObjectName("elasticStiffness");
    stiffness->setFixedHeight(122);
    stiffness->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    stiffness->verticalHeader()->hide();
    stiffness->horizontalHeader()->hide();
    QStringList keys{"1111", "1122", "1133", "2222", "2233",
                     "3333", "2323", "3131", "1212"};
    for (int i = 0; i < 9; i++) {
      auto e = new QLineEdit;
      e->setPlaceholderText("C" + keys[i]);
      e->setObjectName("C" + keys[i]);
      stiffness->setCellWidget(i / 3, i % 3, e);
    }
    auto legend =
        new QLabel("刚度 (Pa) · 全局 1、2、3 方向\nC1111    C1122    "
                   "C1133\nC2222    C2233    C3333\nC2323    C3131    C1212");
    l->addRow(legend);
    l->addRow(stiffness);
    auto toggle = [=](int idx) {
      l->setRowVisible(E, idx == 0);
      l->setRowVisible(nu, idx == 0);
      l->setRowVisible(legend, idx == 1);
      l->setRowVisible(stiffness, idx == 1);
      dialog->adjustSize();
    };
    connect(type, &QComboBox::currentIndexChanged, dialog, toggle);
    toggle(0);
    if (source) {
      name->setText(existing);
      name->setReadOnly(true);
      type->setCurrentIndex(original["type"] == "ComputeElasticityTensor" ? 1
                                                                          : 0);
      type->setEnabled(false);
      E->setText(original["youngs_modulus"].toString());
      nu->setText(original["poissons_ratio"].toString());
      auto values = original["C_ijkl"].toString().simplified().split(' ');
      for (int i = 0; i < 9; ++i)
        qobject_cast<QLineEdit *>(stiffness->cellWidget(i / 3, i % 3))
            ->setText(values.value(i));
    }
    accept(l, "materialOk", [=] {
      ModelEdit edit;
      edit.kind = "Materials";
      edit.name = name->text().trimmed();
      if (existing.isEmpty())
        validate(edit.kind, edit.name);
      auto commit = [&] {
        if (existing.isEmpty()) {
          saveEdits({edit});
          return;
        }
        auto r = byName("Materials", existing);
        require(r && keyOf(r) == identity && original == dataOf(r),
                "材料已变更，请重新打开");
        saveEdits({patch(r, edit.params)});
      };
      if (type->currentIndex() == 1) {
        QStringList values;
        double c[9];
        for (int i = 0; i < 9; i++) {
          auto s =
              qobject_cast<QLineEdit *>(stiffness->cellWidget(i / 3, i % 3))
                  ->text()
                  .trimmed();
          bool valid = false;
          c[i] = s.toDouble(&valid);
          require(valid && std::isfinite(c[i]), "检查 C" + keys[i]);
          values << s;
        }
        double minor = c[0] * c[3] - c[1] * c[1];
        double det = minor * c[5] + 2 * c[1] * c[2] * c[4] -
                     c[0] * c[4] * c[4] - c[3] * c[2] * c[2];
        require(c[0] > 0 && minor > 0 && std::isfinite(det) && det > 0 &&
                    c[6] > 0 && c[7] > 0 && c[8] > 0,
                "刚度矩阵须正定，剪切刚度须为正");
        edit.params = {{"type", "ComputeElasticityTensor"},
                       {"fill_method", "symmetric9"},
                       {"C_ijkl", values.join(" ")}};
        commit();
        return;
      }
      bool a, b;
      double e = E->text().toDouble(&a), p = nu->text().toDouble(&b);
      require(a && b && std::isfinite(e) && e > 0 && p > -1 && p < .5,
              "要求 E > 0 且 −1 < ν < 0.5");
      edit.params = {{"type", "ComputeIsotropicElasticityTensor"},
                     {"youngs_modulus", (e < 9e18 && std::floor(e) == e)
                                            ? QVariant::fromValue<qlonglong>(
                                                  static_cast<qlonglong>(e))
                                            : QVariant(e)},
                     {"poissons_ratio", p}};
      commit();
    });
  }
  void sectionDialog() {
    auto l = form("创建截面");
    auto name = field(l, "名称", "sectionName",
                      w->unique_child_name(root("Sections"), "Section-1"));
    auto type = new QComboBox;
    type->setObjectName("sectionCategory");
    type->addItems({"实体", "壳", "梁", "桁架", "膜"});
    l->addRow("类别", type);
    auto method = new QComboBox;
    l->addRow("类型", method);
    auto support = new QLabel;
    support->setWordWrap(true);
    l->addRow(support);
    auto change = [=](int i) {
      method->clear();
      method->addItem(
          QStringList{"均质", "均质壳", "梁轮廓", "桁架面积", "均质膜"}[i]);
      support->setText(
          i == 0 ? "体域 · 均质实体"
                 : QString("%1 · 当前分析接口尚无对应的截面映射，不能指派")
                       .arg(i == 2 || i == 3 ? "线域" : "面域"));
      dialog->findChild<QPushButton *>("sectionContinue")->setEnabled(i == 0);
    };
    accept(
        l, "sectionContinue",
        [=] {
          auto title = name->text().trimmed();
          validate("Sections", title);
          auto form2 = form("编辑截面");
          form2->addRow("名称", new QLabel(title));
          form2->addRow("类型", new QLabel("均质实体"));
          auto materials = new QComboBox;
          materials->setObjectName("sectionChoiceMaterial");
          for (auto row : rows(root("Materials")))
            materials->addItem(row->text(0));
          form2->addRow("材料", materials);
          accept(form2, "sectionOk", [=] {
            validate("Sections", title);
            require(byName("Materials", materials->currentText()),
                    "请先创建材料");
            ModelEdit edit;
            edit.kind = "Sections";
            edit.name = title;
            edit.params = {{"type", "SolidSection"},
                           {"material", materials->currentText()},
                           {"block", ""}};
            saveEdits({edit});
          });
        },
        "继续…");
    connect(type, &QComboBox::currentIndexChanged, dialog, change);
    change(0);
    dialog->adjustSize();
  }
  void assignTo(QString title) {
    auto r = byName("Sections", title);
    require(r && dataOf(r)["type"] == "SolidSection", "请选择均质实体截面");
    auto mat = byName("Materials", dataOf(r)["material"].toString());
    require(mat, "材料引用已失效，请修复截面");
    require(part() && dataOf(part())["brep"].toString() == file,
            "部件已改变，请重选区域");
    QStringList block = tokens(dataOf(r)["block"].toString());
    auto matBlock = tokens(dataOf(mat)["block"].toString());
    for (auto id : selected) {
      auto g = groups.value(id - 1);
      require(!g.isEmpty() && w->mesh_snapshot_.has_group(g, 3),
              "体域引用已过期，请重选");
      if (!block.contains(g))
        block << g;
      if (!matBlock.contains(g))
        matBlock << g;
    }
    for (auto g : block)
      require(w->mesh_snapshot_.has_group(g, 3),
              "截面已有过期引用，请在管理器中重新指定");
    QList<ModelEdit> changes{patch(r, {{"block", block.join(" ")}})};
    if (dataOf(mat)["type"] == "ComputeIsotropicElasticityTensor" ||
        dataOf(mat)["type"] == "ComputeElasticityTensor")
      changes << patch(mat, {{"block", matBlock.join(" ")}});
    saveEdits(changes);
    say("已指派 " + title + " · " + block.join(", "));
  }
  void completeSelection() {
    if (phase != Cells && phase != Assign)
      return;
    require(!selected.isEmpty(), "请至少选择一个体");
    if (phase == Cells) {
      phaseTo(Method, "选择切割平面的定义方式");
      return;
    }
    phaseTo(Inspect, "核对体域和截面");
    auto l = form("编辑截面指派");
    QStringList names;
    for (int i : selected)
      names << groups.value(i - 1);
    l->addRow("区域", new QLabel(names.join(", ")));
    auto c = new QComboBox;
    c->setObjectName("assignChoice");
    for (auto r : rows(root("Sections")))
      if (dataOf(r)["type"] == "SolidSection" &&
          byName("Materials", dataOf(r)["material"].toString()))
        c->addItem(r->text(0), dataOf(r)["material"]);
    l->addRow("截面", c);
    auto material = new QLabel(c->currentData().toString());
    l->addRow("材料", material);
    connect(c, &QComboBox::currentIndexChanged, this,
            [=] { material->setText(c->currentData().toString()); });
    accept(l, "assignOk", [=] { assignTo(c->currentText()); });
  }
  void chooseSet() {
    auto l = form("选择区域");
    auto list = new QListWidget;
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list->addItems(groups);
    l->addRow("物理体组", list);
    accept(l, "chooseSetOk", [=] {
      selected.clear();
      for (auto r : list->selectedItems())
        selected << list->row(r) + 1;
      require(!selected.empty(), "请选择体组");
      completeSelection();
    });
  }
  void manager() {
    phaseTo(Inspect, "选择表格中的行定位区域");
    auto l = form("截面指派管理器");
    auto table = new QTableWidget(0, 4);
    table->setObjectName("assignmentTable");
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setFocusPolicy(Qt::ClickFocus);
    table->setHorizontalHeaderLabels({"体域", "截面", "材料", "状态"});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    auto add = [&](QString group, QString section, QString mat,
                   QString status) {
      int i = table->rowCount();
      table->insertRow(i);
      int col = 0;
      for (auto s : {group, section, mat, status})
        table->setItem(i, col++, new QTableWidgetItem(s));
    };
    for (auto g : groups) {
      auto assigned = assignments(g);
      if (assigned.isEmpty())
        add(g, "", "", "未指派");
      for (auto s : assigned) {
        auto m = dataOf(byName("Sections", s))["material"].toString();
        add(g, s, m,
            !byName("Materials", m) ? "材料失效"
            : assigned.size() > 1   ? "重叠 · 需处理"
                                    : "已指派");
        if (assigned.size() > 1)
          table->item(table->rowCount() - 1, 3)
              ->setBackground(QColor("#ffd653"));
      }
    }
    for (auto r : rows(root("Sections")))
      for (auto g : tokens(dataOf(r)["block"].toString()))
        if (!w->mesh_snapshot_.has_group(g, 3))
          add(g, r->text(0), dataOf(r)["material"].toString(), "区域过期");
    table->horizontalHeader()->setSectionResizeMode(
        QHeaderView::ResizeToContents);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setMinimumWidth(510);
    table->setMaximumHeight(148);
    l->addRow(table);
    auto remove = new QPushButton("删除所选指派");
    remove->setObjectName("unassign");
    remove->setEnabled(false);
    l->addRow(remove);
    connect(table, &QTableWidget::currentCellChanged, this,
            [this, table, remove](int row, int, int, int) {
              if (row < 0)
                return;
              selected.clear();
              int id = groups.indexOf(table->item(row, 0)->text());
              if (id >= 0)
                selected.insert(id + 1);
              remove->setEnabled(!table->item(row, 1)->text().isEmpty());
              update();
            });
    connect(remove, &QPushButton::clicked, this, [=] {
      safe([&] {
        int row = table->currentRow();
        if (row < 0)
          return;
        auto g = table->item(row, 0)->text();
        auto s = byName("Sections", table->item(row, 1)->text());
        require(s, "截面已改变，请重新打开管理器");
        auto d = dataOf(s);
        auto blocks = tokens(d["block"].toString());
        blocks.removeAll(g);
        auto material = d["material"].toString();
        auto m = byName("Materials", material);
        QList<ModelEdit> edits{patch(s, {{"block", blocks.join(" ")}})};
        bool shared = false;
        for (auto r : rows(root("Sections")))
          if (r != s && dataOf(r)["material"] == material &&
              tokens(dataOf(r)["block"].toString()).contains(g))
            shared = true;
        if (!shared && m &&
            (dataOf(m)["type"] == "ComputeIsotropicElasticityTensor" ||
             dataOf(m)["type"] == "ComputeElasticityTensor")) {
          auto existing = tokens(dataOf(m)["block"].toString());
          existing.removeAll(g);
          edits << patch(m, {{"block", existing.join(" ")}});
        }
        saveEdits(edits);
        manager();
      });
    });
    auto close = new QPushButton("关闭");
    close->setObjectName("managerClose");
    l->addRow(close);
    connect(close, &QPushButton::clicked, this, [this] { cancel(); });
    showForm();
  }
  void start(QString id) {
    if (w->active_sketch_doc_)
      return;
    cancel();
    w->module_work_window_->hide();
    if (id == "editElastic") {
      auto r = w->model_tree_->currentItem();
      require(r && r->parent() == root("Materials"), "请先在模型树选择材料");
      materialDialog(r->text(0));
      return;
    }
    if (id == "newMaterial") {
      materialDialog();
      return;
    }
    if (id == "newSection") {
      sectionDialog();
      return;
    }
    if (!load())
      return;
    if (id == "cutExtrude") {
      limit = 0;
      flip = false;
      depth = 10;
      orientation->setCurrentIndex(0);
      phaseTo(Face, "选择切削草图所在的平面 · 自动计算原点");
    } else if (id == "cellPartition")
      partitionDialog();
    else if (id == "sectionManager")
      manager();
    else {
      require(groups.size() == solids.Extent(),
              "该部件没有可用的实体物理组，请先创建体组");
      phaseTo(Assign, "选择体域 · Shift 加选 / Ctrl 减选 · 中键完成");
    }
  }

public:
  PartOperations(MainWindow *main, QVBoxLayout *centerLayout,
                 QVBoxLayout *tools)
      : QWidget(main->viewer_->vtk_widget_), w(main), v(main->viewer_) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setGeometry(parentWidget()->rect());
    parentWidget()->installEventFilter(this);
    bar = new QWidget;
    centerLayout->addWidget(bar);
    line = new QHBoxLayout(bar);
    line->setContentsMargins(5, 3, 5, 3);
    auto button = [this](QString id, QString label, auto callback) {
      auto b = new QPushButton(label, bar);
      b->setObjectName(id);
      line->addWidget(b);
      connect(b, &QPushButton::clicked, this,
              [this, callback] { safe(callback); });
      return b;
    };
    button("opCancel", "取消", [this] { cancel(); });
    back = button("opBack", "上一步", [this] { backStep(); });
    hint = new QLabel;
    hint->setObjectName("operationHint");
    hint->setMinimumWidth(100);
    hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    line->addWidget(hint, 1);
    orientation = new QComboBox;
    orientation->addItems(
        {"右侧 · 竖直", "左侧 · 竖直", "顶部 · 水平", "底部 · 水平"});
    line->addWidget(orientation);
    pointNormal = button("pointNormal", "点和法向",
                         [this] { phaseTo(Point, "选择切面上的顶点或中点"); });
    three = button("threePoints", "三点",
                   [this] { phaseTo(Three, "选择第一个点"); });
    onEdge = button("normalToEdge", "垂直于边",
                    [this] { phaseTo(EdgeFirst, "选择一条直边"); });
    create = button("createPartition", "创建切分", [this] { split(); });
    sets = button("chooseSets", "集…", [this] { chooseSet(); });
    done = button("opDone", "完成", [this] { completeSelection(); });
    shapeMenu = w->menuBar()->addMenu("形状");
    matMenu = w->menuBar()->addMenu("材料");
    secMenu = w->menuBar()->addMenu("截面");
    assignMenu = w->menuBar()->addMenu("指派");
    auto command = [&](QMenu *menu, QString text, QString id, bool property,
                       QString icon) {
      auto a = menu->addAction(text);
      a->setIconText(icon);
      connect(a, &QAction::triggered, this,
              [this, id] { safe([&] { start(id); }); });
      auto b = new QToolButton;
      b->setDefaultAction(a);
      b->setAutoRaise(true);
      b->setFixedSize(36, 33);
      b->setObjectName(id);
      b->setToolTip(menu->title() + " → " + text);
      b->setText(icon);
      b->setToolButtonStyle(Qt::ToolButtonTextOnly);
      tools->insertWidget(tools->count() - 1, b, 0, Qt::AlignHCenter);
      (property ? propTools : partTools) << b;
      return a;
    };
    command(shapeMenu->addMenu("切削"), "拉伸…", "cutExtrude", false, "切削");
    partition = command(w->findChild<QMenu *>("toolsMenu"), "切分…",
                        "cellPartition", false, "切分");
    command(matMenu, "创建…", "newMaterial", true, "材料");
    command(matMenu, "编辑选中弹性材料…", "editElastic", true, "编辑");
    command(secMenu, "创建…", "newSection", true, "截面");
    command(assignMenu, "截面…", "assignSection", true, "指派");
    command(assignMenu, "截面指派管理器…", "sectionManager", true, "管理");
    auto notice = new QWidget;
    centerLayout->addWidget(notice);
    auto message = new QHBoxLayout(notice);
    auto label = new QLabel;
    label->setObjectName("rebuildNotice");
    label->setWordWrap(true);
    message->addWidget(label, 1);
    auto repair = new QPushButton("重新编辑拉伸");
    repair->setObjectName("repairFeature");
    message->addWidget(repair);
    rebuildLabel = label;
    retry = repair;
    repair->setText("重新编辑特征");
    connect(repair, &QPushButton::clicked, this, [this] {
      if (auto f = w->model_tree_adapter_->item_for_id(core::ObjectId(retryId)))
        w->feature_action_(f, "edit");
    });
    notice->hide();
    w->regenerate_part_ = [this](Row *f, const SketchDocument &doc,
                                 double distance) {
      if (dataOf(f)["type"] == "CutExtrude")
        return rebuild(f, "edit");
      return rebuild(f, "edit", {{"distance", distance}}, &doc);
    };
    w->feature_action_ = [this](Row *f, QString action) {
      safe([&] { featureAction(f, action); });
    };
    w->feature_menu_ = [this](QMenu *menu, Row *f) { featureMenu(menu, f); };
    auto features = w->menuBar()->addMenu("特征");
    features->setObjectName("partFeatureMenu");
    connect(features, &QMenu::aboutToShow, this, [this, features] {
      features->clear();
      auto f = w->model_tree_->currentItem();
      if (!f || f->parent() != root("Features")) {
        auto r = w->active_part_item();
        f = byName("Features", dataOf(r)["feature"].toString());
      }
      if (f)
        featureMenu(features, f);
      else
        features->addAction("请先在模型树中选择特征")->setEnabled(false);
    });
    connect(w, &MainWindow::modelAboutToChange, notice, &QWidget::hide);
    auto context = [this, notice, features](int tab) {
      features->menuAction()->setVisible(tab == 1);
      if (tab != 1)
        notice->hide();
      if (phase != Sketch)
        cancel();
      for (auto b : partTools)
        b->setVisible(tab == 1);
      for (auto b : propTools)
        b->setVisible(tab == 2);
      partition->setVisible(tab == 1);
      shapeMenu->menuAction()->setVisible(tab == 1);
      for (auto m : {matMenu, secMenu, assignMenu})
        m->menuAction()->setVisible(tab == 2);
      if (tab == 2)
        safe([&] { load(); });
      update();
    };
    connect(w->module_tabs_, &QTabBar::currentChanged, this, context);
    connect(w->model_tree_, &QTreeWidget::currentItemChanged, this,
            [this](Row *item) {
              if (phase == Sketch)
                return;
              if (item && item->parent() == root("Parts") &&
                  owner != keyOf(item)) {
                cancel();
                owner = keyOf(item);
                shape.Nullify();
                if (w->module_tabs_->currentIndex() == 2)
                  safe([this] { load(); });
              }
              update();
            });
    connect(w, &MainWindow::modelAboutToChange, this, [this] {
      cancel();
      shape.Nullify();
      owner.clear();
    });
    w->face_sketch_exit_ = [this](bool finish) { return leaveSketch(finish); };
    connect(w->part_tree_, &QTreeWidget::itemClicked, this,
            [this](Row *item, int) {
              auto group = item->data(0, Qt::UserRole + 2).toString();
              if (group.isEmpty() || phase == Sketch)
                return;
              auto key = item->data(0, Qt::UserRole + 3).toString();
              for (auto r : rows(root("Parts")))
                if (keyOf(r) == key) {
                  cancel();
                  w->model_tree_->setCurrentItem(r);
                  if (!load())
                    return;
                  int index = groups.indexOf(group);
                  if (index < 0)
                    return;
                  selected = {index + 1};
                  auto names = assignments(group);
                  phaseTo(Inspect, group + " · " +
                                       (names.isEmpty() ? QString("未指派")
                                                        : names.join(", ")));
                  return;
                }
            });
    context(w->module_tabs_->currentIndex());
  }
};
void MainWindow::setup_part_operations(QVBoxLayout *center,
                                       QVBoxLayout *tools) {
  if (viewer_->vtk_widget_)
    new PartOperations(this, center, tools);
}
} // namespace gmp
#endif
