#include "StageCommandIcon.h"
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "AssemblySources.h"
#include "CaeDisplaySets.h"
#include "InstanceBoundary.h"
#include "InstancePartition.h"
#include "gmp/MainWindow.h"
#include "gmp/ModelTreeAdapter.h"
#include "gmp/PropertyEditor.h"
#include "gmp/VtkViewer.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_GTransform.hxx>
#include <BRepGProp.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Eigen/Geometry>
#include <GCPnts_QuasiUniformDeflection.hxx>
#include <GProp_GProps.hxx>
#include <QScopeGuard>
#include <QVTKOpenGLNativeWidget.h>
#include <QtWidgets>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <algorithm>
#include <optional>
#include <vtkActor.h>
#include <vtkActorCollection.h>
#include <vtkAxesActor.h>
#include <vtkCamera.h>
#include <vtkCellPicker.h>
#include <vtkCleanPolyData.h>
#include <vtkFeatureEdges.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkMatrix4x4.h>
#include <vtkNew.h>
#include <vtkOrientationMarkerWidget.h>
#include <vtkPoints.h>
#include <vtkPolyDataMapper.h>
#include <vtkProp3DCollection.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkTransform.h>

namespace gmp {
namespace {
using Row = QTreeWidgetItem;
using Fields = QVariantMap;
using Actor = vtkSmartPointer<vtkActor>;
struct Instance {
  QString id, name;
  Fields fields;
};
struct Surface {
  QList<InstanceCell> cells;
  TopoDS_Shape shape;
  vtkSmartPointer<vtkPolyDataMapper> faces, edges;
  QList<QPair<gp_Pnt, gp_Pnt>> lines;
};
Fields params(Row *r) {
  return r->data(0, PropertyEditor::kParamsRole).toMap();
}
QString uid(Row *r) {
  return r ? r->data(0, PropertyEditor::kObjectIdRole).toString() : QString();
}
void check(bool ok, QString error) {
  if (!ok)
    throw std::runtime_error(error.toStdString());
}
const QStringList axes{"x", "y", "z"};

// Tessellate the actual source once for all its instances. A preview must
// neither switch the current Gmsh model nor invalidate an analysis mesh.
TopoDS_Shape readShape(const QString &file) {
  TopoDS_Shape shape;
  BRep_Builder builder;
  check(BRepTools::Read(shape, file.toUtf8().constData(), builder),
        "部件几何读取失败");
  return shape;
}
Surface tessellate(TopoDS_Shape shape) {
  Bnd_Box box;
  BRepBndLib::Add(shape, box);
  BRepMesh_IncrementalMesh mesh(
      shape, box.CornerMin().Distance(box.CornerMax()) * .0006, false, .22);
  vtkNew<vtkPoints> pts;
  vtkNew<vtkCellArray> cells;
  for (TopExp_Explorer it(shape, TopAbs_FACE); it.More(); it.Next()) {
    auto f = TopoDS::Face(it.Current());
    TopLoc_Location loc;
    auto poly = BRep_Tool::Triangulation(f, loc);
    if (poly.IsNull())
      continue;
    auto offset = pts->GetNumberOfPoints() - 1;
    for (int i = 1; i <= poly->NbNodes(); i++) {
      auto p = poly->Node(i).Transformed(loc.Transformation());
      pts->InsertNextPoint(p.X(), p.Y(), p.Z());
    }
    for (int i = 1; i <= poly->NbTriangles(); i++) {
      int a, b, c;
      poly->Triangle(i).Get(a, b, c);
      if (f.Orientation() == TopAbs_REVERSED)
        std::swap(b, c);
      vtkIdType ids[] = {offset + a, offset + b, offset + c};
      cells->InsertNextCell(3, ids);
    }
  }
  vtkNew<vtkCellArray> wires;
  // Free edges have no triangulated faces. Keep them in the pickable mapper.
  for (TopExp_Explorer it(shape, TopAbs_EDGE, TopAbs_FACE); it.More();
       it.Next()) {
    BRepAdaptor_Curve curve(TopoDS::Edge(it.Current()));
    GCPnts_QuasiUniformDeflection samples(
        curve, box.CornerMin().Distance(box.CornerMax()) * .0006);
    check(samples.IsDone() && samples.NbPoints() >= 2, "无法离散线部件");
    wires->InsertNextCell(samples.NbPoints());
    for (int j = 1; j <= samples.NbPoints(); ++j) {
      auto p = samples.Value(j);
      wires->InsertCellPoint(pts->InsertNextPoint(p.X(), p.Y(), p.Z()));
    }
  }
  check(cells->GetNumberOfCells() || wires->GetNumberOfCells(),
        "部件没有可显示的面或线");
  vtkNew<vtkPolyData> data;
  data->SetPoints(pts);
  data->SetPolys(cells);
  data->SetLines(wires);
  vtkNew<vtkCleanPolyData> clean;
  clean->SetInputData(data);
  vtkNew<vtkFeatureEdges> edges;
  edges->SetInputConnection(clean->GetOutputPort());
  edges->ManifoldEdgesOff();
  edges->SetFeatureAngle(30);
  Surface s;
  s.shape = shape;
  for (TopExp_Explorer it(shape, TopAbs_EDGE); it.More(); it.Next()) {
    BRepAdaptor_Curve curve(TopoDS::Edge(it.Current()));
    if (curve.GetType() == GeomAbs_Line)
      s.lines.append({curve.Value(curve.FirstParameter()),
                      curve.Value(curve.LastParameter())});
  }
  s.faces = vtkSmartPointer<vtkPolyDataMapper>::New();
  s.edges = vtkSmartPointer<vtkPolyDataMapper>::New();
  s.faces->SetInputConnection(clean->GetOutputPort());
  s.faces->ScalarVisibilityOff();
  s.faces->Update();
  s.edges->SetInputConnection(edges->GetOutputPort());
  s.edges->ScalarVisibilityOff();
  s.edges->Update();
  return s;
}
Actor boundaryActor(const TopoDS_Shape &shape, int dim) {
  auto actor = Actor::New();
  if (dim == 2)
    actor->SetMapper(tessellate(shape).faces);
  else {
    vtkNew<vtkPoints> pts;
    vtkNew<vtkCellArray> cells;
    vtkNew<vtkPolyData> data;
    if (dim == 0) {
      const auto p = BRep_Tool::Pnt(TopoDS::Vertex(shape));
      cells->InsertNextCell(1);
      cells->InsertCellPoint(pts->InsertNextPoint(p.X(), p.Y(), p.Z()));
      data->SetVerts(cells);
      actor->GetProperty()->SetPointSize(12);
      actor->GetProperty()->SetRenderPointsAsSpheres(true);
    } else {
      BRepAdaptor_Curve curve(TopoDS::Edge(shape));
      GCPnts_QuasiUniformDeflection samples(
          curve, instance_boundary::measure(shape, 1).mass * 0.0005);
      check(samples.IsDone() && samples.NbPoints() >= 2, "边离散失败");
      cells->InsertNextCell(samples.NbPoints());
      for (int j = 1; j <= samples.NbPoints(); ++j) {
        auto p = samples.Value(j);
        cells->InsertCellPoint(pts->InsertNextPoint(p.X(), p.Y(), p.Z()));
      }
      data->SetLines(cells);
      actor->GetProperty()->SetLineWidth(4);
    }
    data->SetPoints(pts);
    vtkNew<vtkPolyDataMapper> mapper;
    mapper->SetInputData(data);
    actor->SetMapper(mapper);
    actor->GetProperty()->LightingOff();
  }
  return actor;
}
vtkSmartPointer<vtkTransform> placement(const Fields &d) {
  auto t = vtkSmartPointer<vtkTransform>::New();
  t->PostMultiply();
  t->Scale(d.value("scale_x", 1).toDouble(), d.value("scale_y", 1).toDouble(),
           d.value("scale_z", 1).toDouble());
  if (d["mirror_x"].toBool())
    t->Scale(-1, 1, 1);
  t->RotateX(d["rotate_x"].toDouble());
  t->RotateY(d["rotate_y"].toDouble());
  t->RotateZ(d["rotate_z"].toDouble());
  t->Translate(d["translate_x"].toDouble(), d["translate_y"].toDouble(),
               d["translate_z"].toDouble());
  return t;
}
using Vec = Eigen::Vector3d;
using Mat = Eigen::Matrix3d;
const double rad = std::acos(-1.) / 180.;
Vec position(const Fields &d) {
  return Vec(d["translate_x"].toDouble(), d["translate_y"].toDouble(),
             d["translate_z"].toDouble());
}
Mat rotation(const Fields &d) {
  Mat r = Mat::Identity();
  for (int i = 2; i >= 0; --i)
    r = r * Eigen::AngleAxisd(d["rotate_" + axes[i]].toDouble() * rad,
                              Vec::Unit(i));
  return r;
}
// Store an improper rigid motion as a proper rotation and a reflection in
// local X. This also composes a world mirror with an already rotated instance.
void moveInstance(Fields &d, const Mat &turn, const Vec &pivot,
                  const Vec &delta = Vec::Zero()) {
  Vec p = turn * (position(d) - pivot) + pivot + delta;
  Mat r = turn * rotation(d);
  if (r.determinant() < 0) {
    r.col(0) *= -1;
    d["mirror_x"] = !d["mirror_x"].toBool();
  }
#if EIGEN_VERSION_AT_LEAST(5, 0, 0)
  Vec e = r.canonicalEulerAngles(2, 1, 0) / rad;
#else
  Vec e = r.eulerAngles(2, 1, 0) / rad;
#endif
  for (int j = 0; j < 3; j++) {
    d["translate_" + axes[j]] = p[j];
    if (!turn.isIdentity())
      d["rotate_" + axes[j]] = e[2 - j];
  }
}
TopoDS_Shape transformed(const TopoDS_Shape &s, const Fields &d) {
  return instance_boundary::place(s, d);
}
bool intersects(const TopoDS_Shape &a, const TopoDS_Shape &b) {
  BRepAlgoAPI_Common cut(a, b);
  check(cut.IsDone(), "无法计算重叠区域");
  GProp_GProps props;
  if (TopExp_Explorer(a, TopAbs_SOLID).More() &&
      TopExp_Explorer(b, TopAbs_SOLID).More())
    BRepGProp::VolumeProperties(cut.Shape(), props);
  else if (TopExp_Explorer(a, TopAbs_FACE).More() &&
           TopExp_Explorer(b, TopAbs_FACE).More())
    BRepGProp::SurfaceProperties(cut.Shape(), props);
  else
    BRepGProp::LinearProperties(cut.Shape(), props);
  return std::abs(props.Mass()) > 1e-10;
}
struct Handles : QWidget {
  std::array<QPointF, 6> grips;
  QPointF center;
  bool shown = false;
  std::optional<QRectF> box;
  std::optional<QPointF> ambiguity;
  void showAmbiguity(std::optional<QPointF> at = {}) {
    if (ambiguity == at)
      return;
    ambiguity = at;
    update();
  }
  std::optional<QPointF> anchor;
  std::optional<QLineF> arrow;
  explicit Handles(QWidget *parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setObjectName("assemblyHandles");
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (ambiguity) {
      p.save();
      p.setPen(QPen(Qt::white, 1.2));
      p.setBrush(Qt::black);
      for (int i : {0, 1, 2})
        p.drawEllipse(*ambiguity + QPointF(14 + i * 6, 9), 2.6, 2.6);
      p.restore();
    }
    if (box) {
      p.setPen(QPen(QColor("#ffdb55"), 1.5, Qt::DashLine));
      p.setBrush(QColor(255, 205, 0, 30));
      p.drawRect(*box);
    }
    if (arrow && arrow->length() > 1) {
      p.save();
      p.setPen(QPen(QColor("#ffdc30"), 3));
      p.drawLine(*arrow);
      p.translate(arrow->p2());
      p.rotate(-arrow->angle());
      p.drawLine(0, 0, -13, 6);
      p.drawLine(0, 0, -13, -6);
      p.restore();
    }
    if (anchor) {
      p.save();
      p.translate(*anchor);
      p.setBrush(Qt::NoBrush);
      for (int pass : {0, 1}) {
        p.setPen(QPen(pass ? QColor("#ffe453") : QColor("#162439"), pass ? 2 : 5));
        p.drawEllipse(QPointF(), 9, 9);
        p.drawLine(-14, 0, 14, 0);
        p.drawLine(0, -14, 0, 14);
      }
      p.fillRect(QRect(14, -30, 44, 21), QColor("#162439"));
      p.drawText(QRect(14, -30, 44, 21), Qt::AlignCenter, "起点");
      p.restore();
    }
    if (!shown)
      return;
    for (int i = 0; i < 3; ++i) {
      const QColor ink[] = {QColor("#f2453d"), QColor("#39e590"),
                            QColor("#3685ff")};
      p.setPen(QPen(ink[i], 3));
      p.drawLine(center, grips[i]);
      p.setBrush(ink[i]);
      p.drawEllipse(grips[i], 5, 5);
      p.setPen(QPen(ink[i], 2.5));
      p.setBrush(QColor("#172f47"));
      p.drawEllipse(grips[i + 3], 11, 11);
      p.setPen(Qt::white);
      p.drawText(QRectF(grips[i + 3] - QPointF(10, 10), QSizeF(20, 20)),
                 Qt::AlignCenter, axes[i].toUpper());
    }
  }
};
} // namespace
class AssemblyWorkflow final : public QObject {
  MainWindow *w;
  VtkViewer *v;
  vtkNew<vtkRenderer> scene;
  QHash<QString, Surface> cache;
  QHash<vtkActor *, QString> hits;
  QPointer<QListWidget> localList;
  QPointer<QWidget> sideBar;
  QPointer<QPushButton> flipSide;
  enum { FaceOwners = Qt::UserRole + 6, ReverseSide, MirrorSide, ShellMembers };
  bool pickingSide() const { return sideBar && !sideBar->isHidden(); }
  void flipSurface(QListWidgetItem *item) {
    if (!item || !item->isSelected() || item->data(FaceOwners) == 1)
      return;
    item->setData(ReverseSide, !item->data(ReverseSide).toBool());
    showLocalSelection();
  }
  QHash<vtkActor *, int> localRows;
  QPointer<QDialog> form;
  QPointer<QComboBox> pickDirection;
  QPushButton *done, *cancel;
  vtkNew<vtkAxesActor> origin;
  QWidget *prompt;
  QLabel *hint;
  QPointer<QLabel> feedback;
  QMenu *menu;
  QMenu *surfaceMenu = nullptr;
  QList<QToolButton *> buttons;
  bool active = false, choosing = false, busy = false;
  QString isolated;
  QSet<QString> hidden;
  QList<QSet<QString>> pastGroups, futureGroups;
  QStringList preselected, candidates;
  int candidate = 0;
  Qt::KeyboardModifiers pickMods;
  QWidget *cycleBar;
  QPointer<QToolButton> closestFace;
  QList<int> faceChoices, hoveredFaces;
  void selectFace(int row, Qt::KeyboardModifiers mods) {
    clearCandidates();
    auto item = localList->item(row);
    {
      QSignalBlocker guard(localList);
      if (!(mods & (Qt::ShiftModifier | Qt::ControlModifier)))
        localList->clearSelection();
      item->setSelected(!(mods & Qt::ControlModifier));
    }
    localList->scrollToItem(item);
    showLocalSelection();
  }
  void candidateMenu(QPoint pos) {
    QMenu options(w);
    for (auto b : cycleBar->findChildren<QPushButton *>())
      options.addAction(b->text(), b, &QPushButton::click);
    options.exec(pos);
  }
  void hoverInstances(const QStringList &ids) {
    if (preselected == ids)
      return;
    for (auto a = hits.cbegin(); a != hits.cend(); ++a) {
      bool hot = ids.contains(a.value());
      auto p = a.key()->GetProperty();
      p->SetEdgeVisibility(hot);
      p->SetEdgeColor(1., .92, .14);
      p->SetLineWidth(2.5);
      p->SetOpacity(candidates.isEmpty() || hot ? opacity : .12);
    }
    preselected = ids;
    if (group)
      group->setProperty("preselected", ids.value(0));
    v->render_window_->Render();
  }
  void clearCandidates() {
    candidates.clear();
    faceChoices.clear();
    hoveredFaces.clear();
    overlay->showAmbiguity();
    cycleBar->hide();
  }
  void cycle(int direction) {
    if (!faceChoices.isEmpty()) {
      candidate =
          (candidate + direction + faceChoices.size()) % faceChoices.size();
      showLocalSelection();
      return;
    }
    if (candidates.empty())
      return;
    candidate = (candidate + direction + candidates.size()) % candidates.size();
    auto id = candidates[candidate];
    hoverInstances({id});
    if (auto r = row(id))
      say(QString("候选 %1 / %2 · %3 · 中键确认")
              .arg(candidate + 1)
              .arg(candidates.size())
              .arg(r->text(0)));
  }
  void selectInstance(QString id, Qt::KeyboardModifiers mods) {
    if (!(mods & (Qt::ControlModifier | Qt::ShiftModifier)))
      selected.clear();
    if (!id.isEmpty()) {
      if (mods & Qt::ControlModifier)
        selected.remove(id);
      else
        selected.insert(id);
    }
    selectedMessage();
  }
  void confirmCandidate() {
    if (!faceChoices.isEmpty())
      return selectFace(faceChoices[candidate], pickMods);
    if (!candidates.empty())
      selectInstance(candidates[candidate], pickMods);
  }
  void rememberGroup(QSet<QString> next) {
    if (next != hidden) {
      pastGroups.append(hidden);
      if (pastGroups.size() > 20)
        pastGroups.removeFirst();
      futureGroups.clear();
      hidden = next;
    }
    selected.clear();
    safe([&] { selectedMessage(); });
  }
  void endPick() {
    press.reset();
    drag = -1;
    overlay->box.reset();
    overlay->update();
    clearCandidates();
    hoverInstances({});
  }
  void escapeGroup() {
    if (!candidates.empty()) {
      endPick();
      return selectedMessage();
    }
    if (!press && selected.empty())
      return group->reject();
    endPick();
    selected.clear();
    safe([&] { selectedMessage(); });
  }
  QPointer<QDialog> group;
  QPointer<QListWidget> items;
  double opacity = 1.;
  void resetGroup() {
    clearCandidates();
    pastGroups.clear();
    futureGroups.clear();
    preselected.clear();
    hidden.clear();
    isolated.clear();
    opacity = 1.;
    if (group) {
      group->hide();
      group->deleteLater();
      group = nullptr;
      items = nullptr;
    }
  }
  void syncGroup() {
    if (!items)
      return;
    if (auto b = group->findChild<QPushButton *>("instanceUndo"))
      b->setEnabled(!pastGroups.empty());
    if (auto b = group->findChild<QPushButton *>("instanceRedo"))
      b->setEnabled(!futureGroups.empty());
    QSignalBlocker block(items);
    for (int i = 0; i < items->count(); ++i) {
      auto item = items->item(i);
      auto id = item->data(Qt::UserRole).toString();
      if (auto r = row(id))
        item->setText(r->text(0) +
                      (hidden.contains(id) ? "   ·   已隐藏" : ""));
      item->setSelected(selected.contains(id));
    }
  }
  void displayGroup() {
    if (!active)
      return;
    if (form || choosing) {
      say("请先完成或取消当前实例操作");
      return;
    }
    if (group) {
      group->raise();
      return;
    }
    if (!isolated.isEmpty()) {
      for (auto m : instances())
        if (m.id != isolated)
          hidden.insert(m.id);
      isolated.clear();
    }
    group = new QDialog(w, Qt::Tool);
    group->setObjectName("instanceDisplayDialog");
    group->setWindowTitle("创建显示组 · 实例");
    auto escape = new QShortcut(QKeySequence(Qt::Key_Escape), group);
    connect(escape, &QShortcut::activated, group, [this] { escapeGroup(); });
    handles();
    auto layout = new QVBoxLayout(group);
    layout->addWidget(new QLabel("实例 · Shift 加选，Ctrl 减选"));
    items = new QListWidget;
    items->setObjectName("instanceItems");
    items->setSelectionMode(QAbstractItemView::ExtendedSelection);
    for (auto m : instances()) {
      auto it = new QListWidgetItem(m.name, items);
      it->setData(Qt::UserRole, m.id);
    }
    layout->addWidget(items);
    syncGroup();
    connect(items, &QListWidget::itemSelectionChanged, group, [this] {
      selected.clear();
      for (auto item : items->selectedItems())
        selected.insert(item->data(Qt::UserRole).toString());
      safe([&] { selectedMessage(); });
    });
    auto slider = new QSlider(Qt::Horizontal);
    slider->setRange(5, 100);
    slider->setValue(qRound(100 * opacity));
    layout->addWidget(new QLabel("不透明度"));
    layout->addWidget(slider);
    connect(slider, &QSlider::valueChanged, group, [this](int n) {
      opacity = n * .01;
      safe([&] { render(false); });
    });
    auto line = new QHBoxLayout;
    layout->addLayout(line);
    QStringList keys = {"Remove", "Replace", "Add", "All", "Undo", "Redo"},
                labels = {"移除", "替换 / 隔离", "添加",
                          "全部", "撤销",        "重做"};
    for (int i = 0; i < keys.size(); ++i) {
      auto b = new QPushButton(labels[i]);
      if (i == 3) {
        line = new QHBoxLayout;
        layout->addLayout(line);
      }
      b->setObjectName("instance" + keys[i]);
      line->addWidget(b);
      connect(b, &QPushButton::clicked, group, [this, i] {
        if (i >= 4) {
          auto &from = i == 4 ? pastGroups : futureGroups;
          if (from.empty())
            return;
          (i == 4 ? futureGroups : pastGroups).append(hidden);
          hidden = from.takeLast();
          selected.clear();
          safe([&] { selectedMessage(); });
          return;
        }
        if (i != 3 && selected.empty()) {
          say("请选择实例");
          return;
        }
        auto next = hidden;
        if (i == 0)
          next.unite(selected);
        if (i == 1) {
          next.clear();
          for (auto m : instances())
            if (!selected.contains(m.id))
              next.insert(m.id);
        }
        if (i == 2)
          next.subtract(selected);
        if (i == 3)
          next.clear();
        rememberGroup(next);
      });
    }
    syncGroup();
    displaySetControls(
        layout, w->display_groups_, "instances",
        [this] {
          QJsonArray ids;
          for (auto id : hits)
            ids.append(id);
          return QJsonObject{{"ids", ids}};
        },
        [this](QJsonObject record) {
          QSet<QString> next;
          for (auto m : instances())
            next.insert(m.id);
          auto ids = record.value("ids").toArray();
          for (auto id : ids)
            if (!next.remove(id.toString()))
              return false;
          if (ids.empty())
            return false;
          QSignalBlocker textGuard(filter), colorGuard(colors);
          filter->clear();
          colors->setCurrentIndex(0);
          rememberGroup(next);
          return true;
        },
        [this](QString s) { say(s); }, [this] { w->set_project_dirty(true); });
    auto done = new QPushButton("关闭");
    done->setObjectName("instanceDisplayClose");
    layout->addWidget(done);
    connect(done, &QPushButton::clicked, group, &QDialog::reject);
    connect(group, &QDialog::rejected, this, [this] {
      endPick();
      group->deleteLater();
      group = nullptr;
      items = nullptr;
      selected.clear();
      safe([&] { selectedMessage(); });
      say(QString("装配 · 可见 %1 个实例 · 显示组 → 全部可恢复")
              .arg(hits.size()));
      v->vtk_widget_->setFocus();
    });
    group->move(w->mapToGlobal(QPoint(20, 145)));
    group->show();
  }

  Handles *overlay;
  enum Mode { None, Linear, Radial, InstanceSet, DeleteInstances, Translate, Rotate, Mirror };
  Mode mode = None;
  QLineEdit *entry, *filter;
  QComboBox *colors;
  QPushButton *previous, *accept, *reverse;
  QList<Vec> points;
  std::optional<QPointF> press;
  int drag = -1;
  bool byEdge = false;
  Vec pivot = Vec::Zero();
  qint64 baseline = 0;
  bool navigating = false;
  bool movedView = false;
  std::optional<QPointF> rolling;
  QPushButton *submitPoint = nullptr;
  struct Change {
    QList<ModelEdit> backward, forward;
  };
  QList<Change> history, future;
  qint64 historyVersion = -1;
  bool matches(const Instance &m) const {
    auto text = filter->text().trimmed();
    return (text.isEmpty() || m.name.contains(text, Qt::CaseInsensitive) ||
            m.fields["part"].toString().contains(text, Qt::CaseInsensitive) ||
            m.fields["model"].toString().contains(text, Qt::CaseInsensitive)) &&
           (colors->currentIndex() == 0 ||
            m.fields.value("color", 0).toInt() == colors->currentIndex() - 1);
  }
  const QList<QColor> palette{QColor("#3894e6"), QColor("#e35e53"),
                              QColor("#46b870"), QColor("#af79cd")};

  QSet<QString> selected;
  QList<Instance> draft;
  QListWidget *partitionTargets = nullptr;
  QString project;
  Row *root() const { return w->find_root_item("Assembly"); }
  Row *row(QString id) const {
    if (id.isEmpty() || !root())
      return nullptr;
    for (int i = 0; i < root()->childCount(); i++)
      if (uid(root()->child(i)) == id)
        return root()->child(i);
    return nullptr;
  }
  QList<Instance> instances() const {
    QList<Instance> result;
    if (!root())
      return result;
    for (int i = 0; i < root()->childCount(); i++) {
      auto item = root()->child(i);
      result << Instance{uid(item), item->text(0), params(item)};
    }
    return result;
  }
  Surface surface(const Fields &d, bool sourceRegions = false) {
    if (d["type"] == "ModelInstance") {
      auto key = (sourceRegions ? "source:" : "model:") +
                 d["model_workspace"].toString() + "/" + d["model"].toString();
      if (!cache.contains(key)) {
        auto components = assemblyComponents(w->inactive_models_, d);
        check(!components.isEmpty(),
              "源模型或部件缺失、装配为空或模型循环引用");
        BRep_Builder builder;
        TopoDS_Compound compound;
        builder.MakeCompound(compound);
        for (auto source : components) {
          auto child = source.toMap();
          auto shape = instance_boundary::inModel(
              partitionInstance(readShape(child["source_path"].toString()),
                                sourceRegions
                                    ? QVariantList{}
                                    : child["instance_planes"].toList()),
              child);
          builder.Add(compound, shape);
        }
        cache.insert(key, tessellate(compound));
      }
      return cache.value(key);
    }
    auto parts = w->find_root_item("Parts");
    QString name = d["part"].toString();
    for (int i = 0; parts && i < parts->childCount(); i++) {
      auto source = parts->child(i);
      if (source->text(0) != name)
        continue;
      auto file = params(source)["brep"].toString();
      check(QFileInfo::exists(file),
            name + " · 找不到部件几何，请先重建源部件");
      auto planes =
          sourceRegions ? QVariantList{} : d["instance_planes"].toList();
      auto key = file;
      if (!planes.isEmpty())
        key += QString::fromUtf8(
            QJsonDocument::fromVariant(planes).toJson(QJsonDocument::Compact));
      if (!cache.contains(key)) {
        QList<InstanceCell> cells;
        auto s = tessellate(partitionInstance(
            readShape(file), planes, planes.empty() ? nullptr : &cells));
        s.cells = cells;
        cache.insert(key, s);
      }
      return cache.value(key);
    }
    throw std::runtime_error(
        (name + " · 找不到源部件，请重新关联").toStdString());
  }
  void say(QString s, bool error = false) {
    syncUndo();
    const bool positioning = !choosing && (mode == Translate || mode == Rotate);
    filter->setVisible(!positioning);
    colors->setVisible(!positioning);
    submitPoint->setVisible(positioning && draft.empty());
    done->setVisible(choosing);
    previous->setVisible(!choosing && mode >= Translate);
    entry->setVisible(!choosing && (mode == Translate || mode == Rotate) &&
                      draft.empty());
    accept->setVisible(!choosing && mode >= Translate && !draft.empty());
    reverse->setVisible(!choosing && mode <= Rotate && byEdge);
    cancel->setVisible(choosing || pickDirection || mode >= Translate ||
                       pickingSide());
    hint->setText(s);
    hint->setToolTip(s);
    if (feedback) {
      feedback->setText(s);
      feedback->setStyleSheet(error ? "color:#bc4618" : "color:#216498");
    }
    if (error)
      w->statusBar()->showMessage(s, 6000);
  }
  template <class F> void safe(F fn) {
    try {
      fn();
    } catch (const std::exception &e) {
      say(QString::fromUtf8(e.what()), true);
    } catch (const Standard_Failure &) {
      say("部件几何无效，已保留原装配", true);
    }
  }
  void showLocalSelection() {
    for (auto it = localRows.cbegin(); it != localRows.cend(); ++it) {
      auto item = localList->item(it.value());
      bool chosen = item->isSelected();
      it.key()->SetPickable(!item->isHidden());
      const bool boundary = item->data(Qt::UserRole + 3).isValid();
      it.key()->SetVisibility(!boundary || !item->isHidden() || chosen);
      auto paint = it.key()->GetProperty();
      const bool preview = !faceChoices.isEmpty()
                               ? faceChoices[candidate] == it.value()
                               : hoveredFaces.contains(it.value());
      if (closestFace)
        paint->SetEdgeVisibility(preview);
      if (preview) {
        paint->SetEdgeColor(1., .85, .1);
        paint->SetLineWidth(2.);
        paint->LightingOff();
        paint->SetColor(1., .9, .2);
        paint->SetOpacity(1.);
        continue;
      }
      if (pickingSide()) {
        const bool sided = chosen && item->data(FaceOwners) != 1;
        it.key()->SetVisibility(true);
        it.key()->SetPickable(sided);
        if (sided) {
          // VTK classifies the triangles after applying the actor transform.
          bool reverse = item->data(ReverseSide).toBool() !=
                         item->data(MirrorSide).toBool();
          vtkNew<vtkProperty> back;
          auto tint = [](vtkProperty *p, bool purple) {
            p->LightingOff();
            p->SetOpacity(1.);
            if (purple)
              p->SetColor(.63, .26, .83);
            else
              p->SetColor(.68, .34, .14);
          };
          tint(paint, reverse);
          tint(back, !reverse);
          it.key()->SetBackfaceProperty(back);
        } else {
          if (chosen) {
            // Keep fixed exterior faces distinct from the brown side at grazing
            // angles.
            paint->LightingOff();
            paint->SetColor(1., .62, .06);
            paint->SetOpacity(.78);
          } else {
            paint->SetColor(.46, .64, .75);
            paint->SetOpacity(.09);
          }
        }
        continue;
      }
      it.key()->SetBackfaceProperty(nullptr);
      paint->LightingOn();
      if (chosen)
        paint->SetColor(1., .58, .08);
      else
        paint->SetColor(.29, .57, .82);
      paint->SetOpacity(!faceChoices.isEmpty() ? .10
                        : chosen               ? 1.
                        : item->isHidden()     ? .08
                        : boundary             ? .62
                                               : .28);
    }
    v->render_window_->Render();
    w->statusBar()->clearMessage();
    if (!faceChoices.isEmpty()) {
      say(QString("候选 %1 / %2 · %3 · 中键确认")
              .arg(candidate + 1)
              .arg(faceChoices.size())
              .arg(localList->item(faceChoices[candidate])->text()));
      return;
    }
    if (!hoveredFaces.isEmpty()) {
      say(hoveredFaces.size() == 1
              ? "预选 · " + localList->item(hoveredFaces.first())->text()
              : QString("预选 … %1 个候选面 · 单击逐个确认")
                    .arg(hoveredFaces.size()));
      return;
    }
    int selectedCount = 0, exterior = 0, shells = 0;
    for (int i = 0; i < localList->count(); ++i) {
      auto row = localList->item(i);
      if (!row->isSelected())
        continue;
      ++selectedCount;
      if (row->data(FaceOwners) == 1)
        ++exterior;
      else if (row->data(FaceOwners) == 0)
        ++shells;
    }
    if (pickingSide()) {
      QString message = flipSide->isChecked() ? "点选要翻转的面，再选择颜色"
                                              : "选择表面的一侧";
      if (shells && selectedCount > shells + exterior && !flipSide->isChecked())
        message =
            QString("壳面 %1，内部面 %2 · 请选择同一种颜色，内部面仅选一侧")
                .arg(shells)
                .arg(selectedCount - shells - exterior);
      if (exterior) {
        if (!flipSide->isChecked() && shells + exterior == selectedCount)
          message = "选择壳面的一侧";
        message += QString(" · %1 个橙色实体外表面方向固定").arg(exterior);
      }
      say(message);
      return;
    }
    say((localList->property("exteriorFaces").toBool()
             ? QString("请选择几何面 · 已选 %1 个面 · Shift 加选，Ctrl "
                       "减选 · 中键完成")
             : QString("已选 %1 个区域 · Shift 加选，Ctrl 减选 · 中键完成"))
            .arg(selectedCount));
  }
  void render(bool fit = true, bool showDraft = true) {
    if (!active)
      return;
    QList<Instance> list = instances();
    QSet<QString> changed;
    if (showDraft)
      for (auto d : draft) {
        changed.insert(d.name);
        if (!d.id.isEmpty()) {
          for (auto &m : list)
            if (m.id == d.id)
              m = d;
        } else
          list << d;
      }
    QList<QPair<Actor, Actor>> actors;
    QHash<vtkActor *, QString> next;
    QHash<vtkActor *, int> rowsForActors;
    double maxZ = -1e100;
    for (auto m : list) {
      if (hidden.contains(m.id) || (!isolated.isEmpty() && m.id != isolated))
        continue;
      if ((!matches(m) && !changed.contains(m.name)) ||
          !m.fields.value("visible", true).toBool())
        continue;
      auto s = surface(m.fields,
                       localList && !localList->property("cutCells").toBool() &&
                           selected.contains(m.id));
      auto t = placement(m.fields);
      if (localList && selected.contains(m.id)) {
        // Use the same source topology order as AssemblyGeometryService.
        TopTools_IndexedMapOfShape solids, faces;
        TopExp::MapShapes(s.shape, TopAbs_SOLID, solids);
        for (TopExp_Explorer it(s.shape, TopAbs_FACE, TopAbs_SOLID); it.More();
             it.Next())
          faces.Add(it.Current());
        int solid = 0, face = 0;
        for (int row = 0; row < localList->count(); ++row) {
          auto item = localList->item(row);
          if (item->data(Qt::UserRole).toString() != m.id)
            continue;
          int dim = item->data(Qt::UserRole + 2).toInt();
          if (auto geom = item->data(Qt::UserRole + 3); geom.isValid()) {
            auto actor = boundaryActor(geom.value<TopoDS_Shape>(), dim);
            actor->SetUserTransform(t);
            actors.append({actor, {}});
            next.insert(actor, m.id);
            rowsForActors.insert(actor, row);
            continue;
          }
          bool volume = dim == 3;
          const auto &map = volume ? solids : faces;
          int index = volume ? ++solid : ++face;
          check(index <= map.Extent(), "源区域已改变");
          TopoDS_Shape region = map(index);
          const int members = item->data(ShellMembers).toInt();
          if (!volume && members > 1) {
            // A slot can leave several free faces in the same source set.
            // Render them as one actor so every fragment picks the same row.
            check(face + members - 1 <= faces.Extent(), "壳面组成员数量已改变");
            BRep_Builder builder;
            TopoDS_Compound group;
            builder.MakeCompound(group);
            builder.Add(group, region);
            for (int i = 1; i < members; ++i)
              builder.Add(group, faces(++face));
            region = group;
          }
          auto sub = tessellate(region);
          Actor a = Actor::New(), b = Actor::New();
          a->SetMapper(sub.faces);
          b->SetMapper(sub.edges);
          a->SetUserTransform(t);
          b->SetUserTransform(t);
          a->GetProperty()->SetAmbient(.30);
          b->PickableOff();
          b->GetProperty()->SetColor(.03, .12, .21);
          actors.append({a, b});
          next.insert(a, m.id);
          rowsForActors.insert(a, row);
          maxZ = qMax(maxZ, a->GetBounds()[5]);
        }
        if (!localList->property("exteriorFaces").toBool())
          check(solid == solids.Extent() && face == faces.Extent(),
                "区域数量不符，请重新生成部件");
        continue;
      }
      Actor a = Actor::New(), b = Actor::New();
      a->SetMapper(s.faces);
      b->SetMapper(s.edges);
      a->SetUserTransform(t);
      b->SetUserTransform(t);
      auto paint = a->GetProperty();
      paint->SetAmbient(.30);
      paint->SetLineWidth(3.);
      paint->SetOpacity(opacity);
      auto color =
          palette.value(m.fields.value("color", 0).toInt(), palette.first());
      paint->SetColor(color.redF(), color.greenF(), color.blueF());
      b->PickableOff();
      b->GetProperty()->SetColor(.03, .12, .21);
      b->GetProperty()->SetLineWidth(1.5);
      if (changed.contains(m.name)) {
        paint->SetColor(.99, .47, .22);
        paint->SetOpacity(.36);
        b->GetProperty()->SetColor(.98, .19, .09);
        b->GetProperty()->SetLineWidth(2.6);
      } else if (selected.contains(m.id)) {
        paint->SetColor(.99, .64, .16);
        b->GetProperty()->SetColor(.79, .22, .02);
      }
      maxZ = qMax(maxZ, a->GetBounds()[5]);
      actors.append({a, b});
      next.insert(a, m.id);
    }
    scene->RemoveAllViewProps();
    hits = next;
    localRows = rowsForActors;
    clearCandidates();
    preselected.clear();
    if (group)
      group->setProperty("preselected", QString());
    for (auto pair : actors) {
      scene->AddActor(pair.first);
      if (pair.second)
        scene->AddActor(pair.second);
    }
    if (fit && !actors.empty()) {
      scene->ResetCamera();
      scene->GetActiveCamera()->Zoom(.94);
    }
    if (!actors.empty()) {
      double size = scene->GetActiveCamera()->GetParallelScale() * .22;
      origin->SetTotalLength(size, size, size);
      origin->PickableOff();
      origin->UseBoundsOff();
      origin->AxisLabelsOff();
      scene->AddActor(origin);
    }
    scene->ResetCameraClippingRange();
    v->setProperty("assemblyActorCount", int(actors.size()));
    v->setProperty("assemblyMaxZ", maxZ);
    if (localList)
      showLocalSelection();
    else
      v->render_window_->Render();
    handles();
  }
  void closeForm() {
    if (closestFace) {
      clearCandidates();
      closestFace = nullptr;
    }
    if (sideBar) {
      sideBar->hide();
      sideBar->deleteLater();
      sideBar = nullptr;
      flipSide = nullptr;
    }
    localList = nullptr;
    localRows.clear();
    partitionTargets = nullptr;
    if (form) {
      form->hide();
      form->deleteLater();
      form = nullptr;
    }
    mode = None;
    rolling.reset();
    navigating = false;
    drag = -1;
    points.clear();
    byEdge = false;
    press.reset();
    overlay->box.reset();
    entry->clear();
    baseline = w->model_session_.revision();
    draft.clear();
    pickDirection = nullptr;
    feedback = nullptr;
    choosing = false;
    selected.clear();
  }
  void idle() {
    closeForm();
    QString message = QString("装配 · %1 个实例 · 拖动旋转视角，Alt + 横拖平面内旋转，拾取框选")
                          .arg(root() ? root()->childCount() : 0);
    for (int i = 0; root() && i < root()->childCount(); i++) {
      auto status =
          root()->child(i)->data(0, PropertyEditor::kStatusRole).toString();
      if (status.compare("Stale", Qt::CaseInsensitive) == 0) {
        message += " · 源几何已更新，求解前请构建装配并复核网格";
        break;
      }
    }
    say(isolated.isEmpty() ? message : "已隔离选中实例 · 再次点击隔离恢复全部");
    safe([&] { render(); });
  }
  // The orientation widget observes the renderer it was enabled on.
  // Rebind it when switching between the regular and assembly cameras.
  void bindAxes(vtkRenderer *renderer) {
    auto marker = v->axes_marker_;
    if (!marker)
      return;
    const bool enabled = marker->GetEnabled();
    if (enabled)
      marker->SetEnabled(0);
    marker->SetCurrentRenderer(renderer);
    if (enabled) {
      marker->SetEnabled(1);
      marker->InteractiveOff();
    }
  }
  void change(int tab) {
    bool on = tab == 5;
    menu->menuAction()->setVisible(on);
    if (surfaceMenu)
      surfaceMenu->menuAction()->setVisible(on);
    for (auto b : buttons)
      b->setVisible(on);
    prompt->setVisible(on);
    if (on == active)
      return;
    active = on;
    resetGroup();
    overlay->setVisible(on);
    overlay->setGeometry(v->vtk_widget_->rect());
    closeForm();
    syncUndo();
    if (!v->render_window_ || !v->renderer_)
      return;
    if (on) {
      project = w->model_session_.session_id();
      w->module_work_window_->hide();
      v->set_part_presentation(true);
      v->renderer_->DrawOff();
      v->renderer_->InteractiveOff();
      v->render_window_->AddRenderer(scene);
      v->assembly_renderer_ = scene;
      bindAxes(scene);
      emit v->stage_picking_changed(false);
      idle();
    } else {
      v->set_stage_picking(false);
      v->assembly_renderer_ = nullptr;
      bindAxes(v->renderer_);
      v->render_window_->RemoveRenderer(scene);
      scene->RemoveAllViewProps();
      hits.clear();
      cache.clear();
      v->renderer_->DrawOn();
      v->renderer_->InteractiveOn();
      v->render_window_->Render();
    }
  }
  QVBoxLayout *window(QString title) {
    form = new QDialog(w, Qt::Tool);
    form->setWindowTitle(title);
    form->setMinimumWidth(274);
    auto l = new QVBoxLayout(form);
    l->addWidget(new QLabel("<b>" + title + "</b>"));
    connect(form, &QDialog::rejected, this, [this] { idle(); });
    return l;
  }
  template <class Fn>
  void finish(QVBoxLayout *l, Fn commit, bool apply = false) {
    feedback = new QLabel;
    feedback->setObjectName("instanceFeedback");
    feedback->setWordWrap(true);
    feedback->setMinimumHeight(36);
    l->addWidget(feedback);
    auto row = new QHBoxLayout;
    l->addLayout(row);
    auto action = [&](QString name, QString title, auto f) {
      auto b = new QPushButton(title);
      b->setObjectName(name);
      b->setAutoDefault(false);
      row->addWidget(b);
      connect(b, &QPushButton::clicked, this, [this, f] { safe(f); });
    };
    action("instanceOk", "确定", [=] { commit(false); });
    if (apply)
      action("instanceApply", "应用", [=] { commit(true); });
    action("instanceCancel", "取消", [this] { idle(); });
    form->adjustSize();
    form->move(w->mapToGlobal(QPoint(10, 106)));
    form->show();
    form->raise();
  }
  void storeDraft() {
    check(!draft.empty(), "请先选择对象");
    check(baseline == w->model_session_.revision(),
          "装配已改变，请取消后重新选择");
    QList<ModelEdit> undo;
    check(project == w->model_session_.session_id(),
          "工程已切换，请取消后重试");
    QList<ModelEdit> edits;
    QSet<QString> used;
    for (auto m : instances())
      used << m.name;
    for (auto m : draft) {
      surface(m.fields);
      ModelEdit e;
      e.kind = "Assembly";
      e.name = m.name;
      e.params = m.fields;
      if (!m.id.isEmpty()) {
        check(row(m.id) != nullptr, "实例已删除，请重新选择");
        e.action = ModelEdit::Patch;
        e.id = core::ObjectId(m.id);
        auto inverse = e;
        inverse.action = ModelEdit::Replace;
        inverse.params = params(row(m.id));
        undo << inverse;
      } else {
        check(!used.contains(m.name) && !m.name.isEmpty(), "实例名重复或为空");
        used << m.name;
      }
      edits << e;
    }
    QScopedValueRollback<bool> guard(busy, true);
    auto result = w->apply_model_edits(edits, ModelSession::Draft);
    check(result.ok, result.error);
    if (result.structural)
      w->model_tree_adapter_->project_document();
    for (int i = 0; i < edits.size(); ++i)
      if (edits[i].action == ModelEdit::Create) {
        ModelEdit inverse;
        inverse.action = ModelEdit::Remove;
        inverse.id = core::ObjectId(
            uid(root()->child(root()->childCount() - edits.size() + i)));
        undo.prepend(inverse);
        edits[i].action = ModelEdit::RestoreAssembly;
        edits[i].id = inverse.id;
      }
    remember(Change{undo, edits}, baseline);
    baseline = historyVersion;
    syncUndo();
    auto target = draft.back();
    auto item = target.id.isEmpty() ? root()->child(root()->childCount() - 1)
                                    : row(target.id);
    w->model_tree_->setCurrentItem(item);
    w->refresh_module_pages();
    w->module_tabs_->setCurrentIndex(5);
    w->refresh_part_tree();
    if (auto r = w->part_tree_->currentItem()) {
      if (r->parent())
        r->parent()->setExpanded(true);
      w->part_tree_->scrollToItem(r);
    }
    draft.clear();
    selected.clear();
    render();
  }
  void remember(const Change &change, qint64 prior) {
    if (historyVersion != prior)
      history.clear();
    future.clear();
    history.append(change);
    if (history.size() > 32)
      history.removeFirst();
    historyVersion = w->model_session_.revision();
  }
  void syncUndo() {
    if (w->active_sketch_doc_)
      return;
    if (project != w->model_session_.session_id() ||
        historyVersion != w->model_session_.revision()) {
      history.clear();
      future.clear();
    }
    if (w->action_undo_)
      w->action_undo_->setEnabled(active && !history.isEmpty() && !form &&
                                  !choosing && mode == None);
    if (w->action_redo_)
      w->action_redo_->setEnabled(active && !future.isEmpty() && !form &&
                                  !choosing && mode == None);
  }
  void replay(bool redo) {
    auto &from = redo ? future : history;
    auto &to = redo ? history : future;
    if (!active || w->active_sketch_doc_ || from.empty())
      return;
    check(!form && !choosing && mode == None &&
              historyVersion == w->model_session_.revision() &&
              project == w->model_session_.session_id(),
          "装配已改变，请取消当前操作");
    QScopedValueRollback<bool> guard(busy, true);
    auto change = from.last();
    auto r = w->apply_model_edits(redo ? change.forward : change.backward,
                                  ModelSession::Draft);
    check(r.ok, r.error);
    from.removeLast();
    to.append(change);
    historyVersion = w->model_session_.revision();
    if (r.structural) {
      // The property editor holds a raw tree item until explicitly detached.
      w->property_editor_->set_item(nullptr);
      w->model_tree_adapter_->project_document(
          w->model_tree_adapter_->id_for_item(root()));
    }
    w->refresh_module_pages();
    w->refresh_part_tree();
    isolated.clear();
    idle();
  }
  // Reserve one suffix per copy, without rescanning the draft per member.
  auto patternNames(QString suffix) const {
    QSet<QString> used;
    for (const auto &m : instances())
      used.insert(m.name);
    return [used, suffix,
            next = QHash<QString, int>()](const QString &source) mutable {
      auto &index = next[source];
      QString name;
      do {
        name = source + suffix + QString::number(++index);
      } while (used.contains(name));
      used.insert(name);
      return name;
    };
  }
  QString unique(QString base) const {
    QSet<QString> names;
    for (auto m : instances())
      names << m.name;
    for (auto m : draft)
      names << m.name;
    for (int i = 1;; i++) {
      auto n = base + "-" + QString::number(i);
      if (!names.contains(n))
        return n;
    }
  }
  std::array<double, 6> bounds(const Fields &d) {
    vtkNew<vtkActor> a;
    a->SetMapper(surface(d).faces);
    a->SetUserTransform(placement(d));
    std::array<double, 6> result;
    a->GetBounds(result.data());
    return result;
  }
  void create() {
    closeForm();
    isolated.clear();
    render();
    auto l = window("创建实例");
    auto name = new QLineEdit;
    name->setObjectName("instanceName");
    name->setPlaceholderText("名称（自动）");
    l->addWidget(name);
    auto from = new QGroupBox("创建实例从");
    auto type = new QHBoxLayout(from);
    auto parts = new QRadioButton("部件");
    parts->setChecked(true);
    type->addWidget(parts);
    auto models = new QRadioButton("模型");
    models->setObjectName("fromModels");
    type->addWidget(models);
    l->addWidget(from);
    auto list = new QListWidget;
    list->setObjectName("instanceParts");
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    auto r = w->find_root_item("Parts");
    for (int i = 0; r && i < r->childCount(); i++)
      list->addItem(r->child(i)->text(0));
    list->setFixedHeight(100);
    l->addWidget(list);
    auto box = new QGroupBox("实例类型");
    auto types = new QVBoxLayout(box);
    auto dependent = new QRadioButton("非独立（网格在部件上）");
    dependent->setChecked(true);
    types->addWidget(dependent);
    auto independent = new QRadioButton("独立（网格在实例上）");
    independent->setObjectName("instanceIndependent");
    dependent->setObjectName("instanceDependent");
    types->addWidget(independent);
    l->addWidget(box);
    auto seed = number("instanceSeed", 5);
    seed->setPrefix("实例网格尺寸  ");
    seed->setMinimum(.00001);
    l->addWidget(seed);
    seed->hide();
    connect(independent, &QRadioButton::toggled, seed, &QWidget::setVisible);
    connect(models, &QRadioButton::toggled, form, [=](bool on) {
      list->clear();
      box->setVisible(!on);
      dependent->setChecked(true);
      if (on)
        list->addItems(w->inactive_models_.keys());
      else {
        auto parts = w->find_root_item("Parts");
        for (int i = 0; parts && i < parts->childCount(); ++i)
          list->addItem(parts->child(i)->text(0));
      }
      form->adjustSize();
    });
    auto offset = new QCheckBox("从其他实例自动偏移");
    offset->setObjectName("instanceOffset");
    l->addWidget(offset);
    auto initial = new QGroupBox("初始位置");
    initial->setCheckable(true);
    initial->setChecked(false);
    initial->setObjectName("initialPlacement");
    auto grid = new QGridLayout(initial);
    l->addWidget(initial);
    QList<QDoubleSpinBox *> inputs;
    for (int i = 0; i < 2; ++i) {
      grid->addWidget(new QLabel(i ? "旋转 (°)" : "平移 (mm)"), i, 0);
      for (int j = 0; j < 3; ++j) {
        auto b = number((i ? "rotate_" : "translate_") + axes[j], 0);
        b->setPrefix(axes[j].toUpper() + " ");
        b->setButtonSymbols(QAbstractSpinBox::NoButtons);
        b->setMaximumWidth(98);
        inputs << b;
        grid->addWidget(b, i, j + 1);
      }
    }
    auto preview = [=] {
      draft.clear();
      bool overlap = false;
      auto chosen = list->selectedItems();
      std::sort(chosen.begin(), chosen.end(),
                [list](auto a, auto b) { return list->row(a) < list->row(b); });
      QSet<QString> names;
      for (auto m : instances())
        names << m.name;
      bool renamed = false;
      for (auto entry : chosen) {
        auto source = entry->text();
        auto d = w->default_params_for_kind("Assembly");
        if (models->isChecked()) {
          d.remove("part");
          d["type"] = "ModelInstance";
          d["model"] = source;
          d["model_workspace"] = w->inactive_models_.value(source).workspace_id;
        } else {
          auto partsRoot = w->find_root_item("Parts");
          auto item = partsRoot ? partsRoot->child(list->row(entry)) : nullptr;
          check(item && item->text(0) == source, "部件列表已变化，请重新选择");
          const auto fields =
              item->data(0, PropertyEditor::kParamsRole).toMap();
          check(fields["part_type"] != "DiscreteRigid" ||
                    fields["base_shape"] != "Solid" ||
                    (fields["solid_to_shell"].toBool() &&
                     fields["region_dim"].toInt() == 2 &&
                     fields["gmsh_volume_tags"].toList().isEmpty()),
                "离散刚体实体不能创建实例，请先将实体面转换为壳。");
          d["part"] = source;
          for (const auto &m : instances())
            if (m.fields["part"] == source)
              check(independent->isChecked() ==
                        m.fields["independent"].toBool(),
                    "同一部件不能混用独立和非独立实例，请先复制部件");
          d["independent"] = independent->isChecked();
          if (independent->isChecked())
            d["mesh_size"] = seed->value();
        }
        if (initial->isChecked())
          for (auto b : inputs)
            d[b->objectName()] = b->value();
        d["order"] = root()->childCount() + draft.size() + 1;
        auto occupied = instances() + draft;
        // Repeat after each shift because a later collision can move the
        // candidate into a previously tested instance.
        for (int pass = 0; pass <= occupied.size(); ++pass) {
          auto b = bounds(d);
          bool shifted = false;
          for (const auto &m : occupied) {
            if (!m.fields.value("visible", true).toBool())
              continue;
            auto a = bounds(m.fields);
            if (b[0] > a[1] || b[1] < a[0] || b[2] > a[3] || b[3] < a[2] ||
                b[4] > a[5] || b[5] < a[4])
              continue;
            auto first = surface(d).shape, second = surface(m.fields).shape;
            if (!intersects(transformed(first, d),
                            transformed(second, m.fields)))
              continue;
            if (!offset->isChecked()) {
              overlap = true;
              break;
            }
            const auto width = b[1] - b[0];
            const auto span =
                width > 1.e-7 ? width : std::max(b[3] - b[2], b[5] - b[4]);
            d["translate_x"] =
                d["translate_x"].toDouble() + a[1] - b[0] + .1 * span;
            shifted = true;
            break;
          }
          if (!shifted)
            break;
        }
        auto title = name->text().trimmed();
        if (!title.isEmpty() && !draft.empty())
          title += "-" + QString::number(draft.size());
        if (names.contains(title)) {
          renamed = true;
          title.clear();
        }
        if (title.isEmpty())
          title = unique(source);
        names << title;
        draft << Instance{{}, title, d};
      }
      render();
      say(chosen.isEmpty() ? "选择要创建实例的部件"
          : overlap ? "原位放置可能与已有实例重合"
                    : QString("预览 %1 个实例 · X 偏移 %2 mm")
                          .arg(draft.size())
                          .arg(draft.last().fields["translate_x"].toDouble()),
          overlap);
      if (renamed)
        say("名称重复，已自动生成新名称", true);
    };
    auto update = [=] {
      safe([&] {
        try {
          preview();
        } catch (...) {
          draft.clear();
          render(false);
          throw;
        }
      });
    };
    for (auto b : inputs)
      connect(b, &QDoubleSpinBox::valueChanged, form, update);
    connect(seed, &QDoubleSpinBox::valueChanged, form, update);
    connect(initial, &QGroupBox::toggled, form, update);
    connect(independent, &QRadioButton::toggled, form, update);
    connect(list, &QListWidget::itemSelectionChanged, form, update);
    connect(name, &QLineEdit::textEdited, form, update);
    connect(offset, &QCheckBox::toggled, form, update);
    finish(
        l,
        [=](bool remain) {
          if (!list->selectedItems().isEmpty()) {
            preview();
            storeDraft();
            list->clearSelection();
            name->clear();
          } else if (remain) {
            say("选择部件后再应用");
            return;
          }
          if (!remain)
            idle();
          else
            say("已创建 · 可继续选择部件");
        },
        true);
    update();
  }

  QDoubleSpinBox *number(QString key, double value) {
    auto b = new QDoubleSpinBox;
    b->setObjectName(key);
    b->setRange(-1e8, 1e8);
    b->setDecimals(5);
    b->setKeyboardTracking(false);
    b->setValue(value);
    return b;
  }
  void edit(Row *r) {
    closeForm();
    isolated.clear();
    Instance m{uid(r), r->text(0), params(r)};
    auto l = window("编辑实例 · " + m.name);
    for (const auto &field :
         {QString("pattern_source_id"), QString("mirror_source_id")}) {
      const auto id = m.fields.value(field).toString();
      if (id.isEmpty())
        continue;
      auto source = row(id);
      auto label =
          new QLabel((field == "pattern_source_id" ? QString("阵列种子　")
                                                   : QString("镜像原件　")) +
                     (source ? source->text(0) : QString("已删除")));
      label->setTextFormat(Qt::PlainText);
      label->setObjectName(field);
      l->addWidget(label);
    }
    auto lock = new QCheckBox("锁定位置");
    lock->setObjectName("instanceLock");
    lock->setChecked(m.fields.value("locked").toBool());
    l->addWidget(lock);
    auto grid = new QGridLayout;
    l->addLayout(grid);
    grid->addWidget(new QLabel("平移 (mm)"), 0, 1);
    grid->addWidget(new QLabel("旋转 (°)"), 0, 2);
    grid->addWidget(new QLabel("缩放"), 0, 3);
    QList<QDoubleSpinBox *> inputs;
    for (int i = 0; i < 3; i++) {
      grid->addWidget(new QLabel(axes[i].toUpper()), i + 1, 0);
      for (int j = 0; j < 3; j++) {
        auto key = (j == 2 ? "scale_" : j ? "rotate_" : "translate_") + axes[i];
        auto b = number(key, m.fields.value(key, j == 2 ? 1 : 0).toDouble());
        if (j == 2)
          b->setMinimum(.00001);
        b->setProperty("initialValue", b->value());
        inputs << b;
        grid->addWidget(b, i + 1, j + 1);
        b->setEnabled(!lock->isChecked());
        connect(lock, &QCheckBox::toggled, b, &QWidget::setDisabled);
      }
    }
    auto color = new QComboBox;
    color->setObjectName("instanceColor");
    color->addItems({"蓝色", "红色", "绿色", "紫色"});
    color->setCurrentIndex(m.fields["color"].toInt());
    l->addWidget(color);
    auto seed =
        number("instanceSeed", m.fields.value("mesh_size", 5).toDouble());
    seed->setMinimum(.00001);
    seed->setPrefix("实例网格尺寸  ");
    l->addWidget(seed);
    seed->setVisible(m.fields["independent"].toBool());
    auto update = [=] {
      auto item = m;
      item.fields["color"] = color->currentIndex();
      if (item.fields["independent"].toBool())
        item.fields["mesh_size"] = seed->value();
      for (auto b : inputs)
        if (b->value() != b->property("initialValue").toDouble())
          item.fields[b->objectName()] = b->value();
      item.fields["locked"] = lock->isChecked();
      draft = {item};
      render(false);
      say(lock->isChecked() ? "位置已锁定"
                            : "绕全局原点依次旋转 X、Y、Z，再平移");
    };
    for (auto b : inputs)
      connect(b, &QDoubleSpinBox::valueChanged, form, [=] { safe(update); });
    connect(lock, &QCheckBox::toggled, form, [=] { safe(update); });
    connect(color, &QComboBox::currentIndexChanged, form,
            [=] { safe(update); });
    connect(seed, &QDoubleSpinBox::valueChanged, form, [=] { safe(update); });
    finish(l, [=](bool) {
      update();
      storeDraft();
      idle();
      selected = {m.id};
      render(false);
    });
    update();
  }
  QPointF projectPoint(Vec p) const {
    auto size = v->render_window_->GetSize();
    scene->SetWorldPoint(p.x(), p.y(), p.z(), 1);
    scene->WorldToDisplay();
    auto q = scene->GetDisplayPoint();
    return {q[0] * v->vtk_widget_->width() / size[0],
            (size[1] - 1 - q[1]) * v->vtk_widget_->height() / size[1]};
  }
  Vec world(const Fields &d, gp_Pnt p) {
    auto tr = placement(d);
    auto q = tr->TransformPoint(p.X(), p.Y(), p.Z());
    return {q[0], q[1], q[2]};
  }
  QList<Instance> selection(bool moving = false) {
    QList<Instance> list;
    for (auto m : instances())
      if (selected.contains(m.id) && matches(m) &&
          m.fields.value("visible", true).toBool()) {
        if (moving)
          check(!m.fields["locked"].toBool(), m.name + " 已锁定位置，请先解锁");
        list << m;
      }
    check(!list.empty(), "请选择可见实例");
    return list;
  }
  void handles() {
    overlay->shown = false;
    overlay->anchor.reset();
    if (!choosing && (mode == Translate || mode == Rotate) && !points.isEmpty())
      overlay->anchor = projectPoint(points.first());
    v->setProperty("assemblyAnchor", overlay->anchor ? QVariant(*overlay->anchor) : QVariant());
    overlay->arrow.reset();
    if (!choosing && mode >= Translate && points.size() == 2)
      overlay->arrow = QLineF(projectPoint(points[0]), projectPoint(points[1]));
    if (!group && !form && !choosing && mode == None && selected.size() == 1 &&
        drag < 0) {
      auto r = row(*selected.begin());
      if (r && !params(r)["locked"].toBool() &&
          hits.values().contains(uid(r))) {
        auto b = bounds(params(r));
        pivot = Vec((b[0] + b[1]) / 2, (b[2] + b[3]) / 2, (b[4] + b[5]) / 2);
        auto c = overlay->center = projectPoint(pivot);
        overlay->shown = true;
        for (int i = 0; i < 3; i++) {
          auto d = projectPoint(pivot + Vec::Unit(i)) - c;
          auto len = std::hypot(d.x(), d.y());
          if (len < 1e-6)
            d = QPointF(0, -1);
          else
            d /= len;
          overlay->grips[i] = c + 64 * d;
          overlay->grips[i + 3] = c + 92 * d;
        }
      }
    }
    overlay->update();
    overlay->raise();
    v->setProperty("assemblySelected", int(selected.size()));
  }
  void selectBox(QRectF rect, Qt::KeyboardModifiers mods, bool inside) {
    if (!(mods & (Qt::ControlModifier | Qt::ShiftModifier)))
      selected.clear();
    for (auto it = hits.cbegin(); it != hits.cend(); ++it) {
      auto b = it.key()->GetBounds();
      QPolygonF projected;
      for (int k = 0; k < 8; k++)
        projected << projectPoint(
            Vec(b[k & 1], b[2 + ((k >> 1) & 1)], b[4 + ((k >> 2) & 1)]));
      auto box = projected.boundingRect();
      if (inside ? rect.contains(box) : rect.intersects(box)) {
        if (mods & Qt::ControlModifier)
          selected.remove(it.value());
        else
          selected.insert(it.value());
      }
    }
    selectedMessage();
  }
  void selectedMessage() {
    if (partitionTargets) {
      auto ids = selected;
      QSignalBlocker guard(partitionTargets);
      selected.clear();
      for (int i = 0; i < partitionTargets->count(); ++i) {
        auto entry = partitionTargets->item(i);
        auto id = entry->data(Qt::UserRole).toString();
        entry->setSelected(ids.contains(id));
        if (ids.contains(id))
          selected.insert(id);
      }
      draft.clear();
      feedback->setText(
          selected.isEmpty()
              ? "请选择独立实例"
              : QString("已选 %1 个实例 · 中键预览").arg(selected.size()));
      render(false);
      return;
    }
    syncGroup();
    if (!selected.empty()) {
      QScopedValueRollback<bool> guard(busy, true);
      w->model_tree_->setCurrentItem(row(*selected.begin()));
    }
    {
      QSignalBlocker guard(w->part_tree_);
      w->part_tree_->clearSelection();
      for (QTreeWidgetItemIterator it(w->part_tree_); *it; ++it) {
        if (selected.contains((*it)->data(0, Qt::UserRole).toString()))
          (*it)->setSelected(true);
      }
    }
    say(QString("已选 %1 个实例 · Shift 加选，Ctrl 减选").arg(selected.size()) +
        ((choosing || group) ? " · 中键完成" : " · 实心端点平移，圆环旋转"));
    render(false);
  }
  void previewDrag(QPointF cursor) {
    auto list = selection(true);
    int i = drag % 3;
    Vec axis = Vec::Unit(i);
    auto d = projectPoint(pivot + axis) - projectPoint(pivot);
    auto a = *press - overlay->center, b = cursor - overlay->center;
    double angle =
        std::atan2(a.y() * b.x() - a.x() * b.y(), QPointF::dotProduct(a, b));
    double len = QPointF::dotProduct(d, d);
    check(drag >= 3 || len > 1e-12, "请先转动视图");
    double amount =
        drag < 3 ? QPointF::dotProduct(cursor - *press, d) / len : angle / rad;
    for (auto &m : list) {
      if (drag < 3)
        moveInstance(m.fields, Mat::Identity(), pivot, axis * amount);
      else
        moveInstance(m.fields,
                     Eigen::AngleAxisd(angle, axis).toRotationMatrix(), pivot);
    }
    draft = list;
    render(false);
    say(QString("%1 %2 %3 %4 · 松开确认，Esc 取消")
            .arg(axes[i].toUpper(), drag < 3 ? "平移" : "旋转",
                 QString::number(amount, 'f', 3), drag < 3 ? "mm" : "°"));
  }
  void begin(Mode command) {
    auto prior = selected;
    closeForm();
    selected = prior;
    isolated.clear();
    mode = command;
    choosing = true;
    render(false);
    say("选择实例 · 单击或框选，Shift 加选，Ctrl 减选 · 中键完成");
  }
  void stepPrompt() {
    bool amount = points.size() == 2;
    entry->clear();
    entry->setPlaceholderText(
        amount ? (mode == Rotate ? "角度 (°)" : "距离 (mm)") : "X, Y, Z");
    say(amount ? (mode == Rotate ? "输入旋转角度" : "输入平移距离")
        : points.empty()
            ? (mode == Rotate ? "选旋转轴、直边或输入轴起点"
                              : "选直边或输入平移起点")
            : (mode == Rotate ? "选择或输入轴终点" : "选择或输入平移终点"));
    if (points.size() == 1) {
      auto a = points.first();
      say(QString("起点 (%1, %2, %3) · %4 · 拖动旋转视角")
              .arg(a.x(), 0, 'g', 7).arg(a.y(), 0, 'g', 7).arg(a.z(), 0, 'g', 7)
              .arg(hint->text()));
    }
    handles();
    entry->setFocus();
  }
  void previewMove(double value = 0) {
    auto list = selection(true);
    Vec dir = points[1] - points[0];
    check(dir.norm() > 1e-8, "起点与终点不能相同");
    Mat turn = Mat::Identity();
    Vec delta = Vec::Zero();
    if (mode == Rotate)
      turn =
          Eigen::AngleAxisd(value * rad, dir.normalized()).toRotationMatrix();
    else
      delta = byEdge ? Vec(dir.normalized() * value) : dir;
    for (auto &m : list)
      moveInstance(m.fields, turn, points.first(), delta);
    draft = list;
    render(false);
    say("检查临时位置 · 回车或确定应用，上一步修改");
    accept->setFocus();
  }
  void addPoint(Vec pt) {
    if (!points.empty())
      check((points[0] - pt).norm() > 1e-8, "起点与终点不能相同");
    points << pt;
    if (mode == Translate && points.size() == 2)
      previewMove();
    else
      stepPrompt();
  }
  void input() {
    auto text = entry->text().trimmed();
    if (points.size() == 2) {
      bool ok;
      double x = text.toDouble(&ok);
      check(ok && std::isfinite(x) && x != 0 && std::abs(x) <= 1e8,
            "请输入非零距离或角度");
      previewMove(x);
      return;
    }
    auto parts =
        text.split(QRegularExpression("[,，\\s]+"), Qt::SkipEmptyParts);
    check(parts.size() == 3, "请按 X, Y, Z 输入三个坐标");
    Vec result;
    for (int i = 0; i < 3; ++i) {
      bool ok;
      result[i] = parts[i].toDouble(&ok);
      check(ok && std::isfinite(result[i]) && std::abs(result[i]) <= 1e8,
            "坐标无效");
    }
    addPoint(result);
  }
  void back() {
    if (!draft.empty()) {
      draft.clear();
      if (mode == Translate && !byEdge)
        points.removeLast();
    } else if (byEdge || points.isEmpty()) {
      byEdge = false;
      points.clear();
      choosing = true;
      say("重新选择实例 · 中键完成");
      render(false);
      return;
    } else
      points.removeLast();
    render(false);
    stepPrompt();
  }
  void mirrorDialog() {
    auto seeds = selection(true);
    auto l = window("镜像实例");
    auto f = new QFormLayout;
    l->addLayout(f);
    auto plane = new QComboBox;
    plane->setObjectName("mirrorPlane");
    plane->addItems({"YZ", "XZ", "XY", "点和法向"});
    auto offset = number("mirrorOffset", 0);
    auto copy = new QCheckBox("保留原实例");
    copy->setObjectName("mirrorCopy");
    copy->setChecked(true);
    f->addRow("镜像平面", plane);
    f->addRow("沿法向偏移", offset);
    QList<QDoubleSpinBox *> origin, normal;
    for (int i = 0; i < 3; ++i) {
      origin << number("mirrorPoint_" + axes[i], 0);
      normal << number("mirrorNormal_" + axes[i], i == 0 ? 1 : 0);
      f->addRow("通过点 " + axes[i].toUpper(), origin.last());
      f->addRow("法向 " + axes[i].toUpper(), normal.last());
    }
    f->addRow(copy);
    auto update = [=] {
      draft.clear();
      bool custom = plane->currentIndex() == 3;
      f->setRowVisible(offset, !custom);
      for (int i = 0; i < 3; ++i) {
        f->setRowVisible(origin[i], custom);
        f->setRowVisible(normal[i], custom);
      }
      form->adjustSize();
      Vec n, p;
      if (custom) {
        for (int i = 0; i < 3; ++i) {
          n[i] = normal[i]->value();
          p[i] = origin[i]->value();
        }
        if (n.norm() < 1e-9) {
          render(false);
          check(false, "镜像平面法向不能为零");
        }
        n.normalize();
      } else {
        n = Vec::Unit(plane->currentIndex());
        p = offset->value() * n;
      }
      for (auto m : seeds) {
        moveInstance(m.fields, Mat::Identity() - 2 * n * n.transpose(), p);
        if (copy->isChecked()) {
          m.fields["mirror_source_id"] = m.id;
          m.id.clear();
          m.name = unique(m.name + "-mir");
          m.fields["order"] = root()->childCount() + draft.size() + 1;
        }
        draft << m;
      }
      render();
      say(copy->isChecked() ? "预览镜像副本" : "预览原位镜像");
    };
    auto refresh = [=] { safe(update); };
    for (auto spin : origin + normal)
      connect(spin, &QDoubleSpinBox::valueChanged, form, refresh);
    connect(plane, &QComboBox::currentIndexChanged, form, refresh);
    connect(offset, &QDoubleSpinBox::valueChanged, form, refresh);
    connect(copy, &QCheckBox::toggled, form, refresh);
    finish(l, [=](bool) {
      update();
      storeDraft();
      idle();
    });
    update();
  }
  QSet<QString> checkRegionName(const QString &title,
                                const QString &exceptId = {}) {
    check(
        QRegularExpression("^[A-Za-z_][A-Za-z_0-9-]*$").match(title).hasMatch(),
        "名称应以字母或下划线开头，只能含字母、数字、下划线和连字符");
    QSet<QString> reserved;
    for (const auto &m : instances())
      reserved << m.name << m.name + "_surface" << m.name + "_shells";
    auto sets = w->find_root_item("Selections");
    for (int i = 0; i < sets->childCount(); ++i) {
      auto row = sets->child(i);
      if (!exceptId.isEmpty() && uid(row) == exceptId)
        continue;
      auto existing = params(row);
      reserved << row->text(0);
      existing["name"] = row->text(0);
      for (const auto &value : assemblyGroupSpecs(existing))
        reserved << value.toMap()["name"].toString();
    }
    check(!reserved.contains(title), "名称与实例或已有物理组重复");
    return reserved;
  }
  void saveRegion(const ModelEdit &e) {
    const auto title = e.name;
    const auto reserved = checkRegionName(
        title, e.action == ModelEdit::Patch ? e.id.toString() : QString());
    auto proposed = e.params;
    proposed["name"] = title;
    for (const auto &value : assemblyGroupSpecs(proposed)) {
      auto key = value.toMap()["name"].toString();
      check(!reserved.contains(key), "物理组重名 · " + key);
    }
    auto result = w->apply_model_edits({e}, ModelSession::Draft);
    check(result.ok, result.error);
    w->model_tree_adapter_->project_document();
    w->refresh_module_pages();
    w->refresh_part_tree();
    idle();
  }
  void selectSurface(const QString &name, const QString &editId,
                     const QVariantMap &old) {
    closeForm();
    auto l = window("选择表面 · " + name);
    auto rollback = qScopeGuard([this] { idle(); });
    auto owner = new QComboBox;
    owner->setObjectName("surfaceOwner");
    owner->addItem("全部可见实例");
    l->addWidget(owner);
    auto tools = new QToolBar("选择");
    tools->setObjectName("surfaceSelectionToolbar");
    l->addWidget(tools);
    auto filterFace = new QToolButton;
    tools->addWidget(filterFace);
    filterFace->setObjectName("surfaceFilter");
    filterFace->setPopupMode(QToolButton::InstantPopup);
    filterFace->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    auto positions = new QMenu(filterFace);
    filterFace->setMenu(positions);
    auto choices = new QActionGroup(filterFace);
    enum Position { All, SolidExterior, Interior, Shell, Exterior };
    auto option = [&](Position mode, QString title) {
      QPixmap image(36, 36);
      image.setDevicePixelRatio(2);
      image.fill(Qt::transparent);
      QPainter pen(&image);
      pen.setRenderHint(QPainter::Antialiasing);
      const QColor ink("#1e699e"), accent("#cd580c"), muted("#99a6b2");
      pen.setPen(QPen(mode == Interior ? muted : ink, 1.6));
      if (mode == Shell)
        pen.drawPolyline(QPolygonF{{2, 13}, {6, 5}, {12, 13}, {16, 5}});
      else
        pen.drawRoundedRect(QRectF(2, 2, 14, 14), 2, 2);
      if (mode != Shell) {
        pen.setPen(QPen(mode == Interior || mode == All ? accent : muted, 2,
                        Qt::DashLine));
        pen.drawLine(3, 9, 15, 9);
      }
      pen.end();
      auto a = positions->addAction(QIcon(image), title);
      a->setData(int(mode));
      a->setCheckable(true);
      choices->addAction(a);
      if (mode == Exterior) {
        a->setChecked(true);
        filterFace->setDefaultAction(a);
      }
    };
    option(Exterior, "仅外部");
    option(Interior, "仅内部");
    option(All, "内外全部");
    positions->addSeparator();
    option(Shell, "仅壳面");
    option(SolidExterior, "仅实体外表面");
    tools->addSeparator();
    closestFace = new QToolButton;
    closestFace->setObjectName("surfaceClosest");
    closestFace->setText("最近优先");
    closestFace->setToolTip("仅选离屏幕最近的面。关闭后可逐个选择重叠面");
    closestFace->setCheckable(true);
    closestFace->setChecked(true);
    tools->addWidget(closestFace);
    auto faces = new QListWidget;
    faces->setObjectName("surfaceFaces");
    faces->setSelectionMode(QAbstractItemView::ExtendedSelection);
    faces->setMinimumSize(360, 152);
    faces->setProperty("cutCells", true);
    faces->setProperty("topology", true);
    faces->setProperty("exteriorFaces", true);
    l->addWidget(faces);
    auto existing = old.value("instance_regions").toMap();
    const auto previous = old.value("region_parts").toMap();
    QVariantMap sources;
    QHash<QString, QSet<QString>> ambiguous;
    for (const auto &m : instances()) {
      if (!matches(m) || !m.fields.value("visible", true).toBool() ||
          hidden.contains(m.id) || (!isolated.isEmpty() && isolated != m.id))
        continue;
      const bool nested = m.fields["type"] == "ModelInstance";
      QString source = assemblyModelSource(m.fields);
      if (!nested) {
        auto parts = w->find_root_item("Parts");
        for (int i = 0; parts && i < parts->childCount(); ++i)
          if (parts->child(i)->text(0) == m.fields["part"])
            source = uid(parts->child(i));
      }
      check(!source.isEmpty(), "源部件已失效");
      sources[m.id] = source;
      QSet<QString> seen;
      auto leaves = nested ? assemblyComponents(w->inactive_models_, m.fields)
                           : QVariantList{m.fields};
      for (const auto &entry : leaves) {
        auto leaf = entry.toMap();
        const auto shape =
            nested
                ? partitionInstance(readShape(leaf["source_path"].toString()),
                                    leaf["instance_planes"].toList())
                : surface(m.fields).shape;
        TopTools_IndexedDataMapOfShapeListOfShape owners;
        TopExp::MapShapesAndAncestors(shape, TopAbs_FACE, TopAbs_SOLID, owners);
        QString label = m.name;
        if (nested)
          label += " / " + leaf["name"].toString();
        int index = owner->count();
        for (int i = 1; i <= owners.Extent(); ++i) {
          const int count = owners(i).Extent();
          if (count > 2)
            continue;
          if (owner->count() == index)
            owner->addItem(label);
          selected.insert(m.id);
          const auto &part = owners.FindKey(i);
          const auto key = instance_boundary::sidedReference(
              owners, i,
              nested ? leaf["component_path"].toString() : QString());
          if (seen.contains(key))
            ambiguous[m.id].insert(key);
          seen.insert(key);
          const auto placed =
              nested ? instance_boundary::inModel(part, leaf) : part;
          const auto c = instance_boundary::measure(
                             instance_boundary::place(placed, m.fields), 2)
                             .center;
          auto number = [](double n) {
            return QString::number(std::abs(n) < 1.e-8 ? 0 : n, 'g', 10);
          };
          auto text =
              QString("面 %1 (%2, %3, %4) · %5")
                  .arg(i)
                  .arg(number(c.X()), number(c.Y()), number(c.Z()), label);
          if (count != 1)
            text.prepend(count == 0 ? "壳" : "内部");
          auto row = new QListWidgetItem(text, faces);
          row->setToolTip(text);
          row->setData(FaceOwners, count);
          row->setData(MirrorSide, m.fields["mirror_x"].toBool());
          row->setData(ReverseSide, previous.value(m.id) == source &&
                                        old.value("surface_sides")
                                                .toMap()
                                                .value(m.id)
                                                .toMap()
                                                .value(key) == "Back");
          row->setData(Qt::UserRole, m.id);
          row->setData(Qt::UserRole + 1, key);
          row->setData(Qt::UserRole + 2, 2);
          row->setData(Qt::UserRole + 3, QVariant::fromValue(placed));
          row->setData(Qt::UserRole + 5, index);
          if (previous.value(m.id) == source &&
              existing.value(m.id).toStringList().contains(key))
            row->setSelected(true);
        }
      }
    }
    check(faces->count() > 0, "未找到可见的几何面");
    localList = faces;
    render(false);
    auto refresh = [this, faces, owner, filterFace] {
      if (localList != faces)
        return;
      clearCandidates();
      const int mode = filterFace->defaultAction()->data().toInt();
      for (int i = 0; i < faces->count(); ++i) {
        auto row = faces->item(i);
        const int count = row->data(FaceOwners).toInt();
        row->setHidden(
            (owner->currentIndex() > 0 &&
             row->data(Qt::UserRole + 5) != owner->currentIndex()) ||
            (mode == Exterior
                 ? count > 1
                 : mode != All && mode != (count ? count : int(Shell))));
      }
      showLocalSelection();
    };
    connect(choices, &QActionGroup::triggered, form, [=](QAction *action) {
      filterFace->setDefaultAction(action);
      refresh();
    });
    connect(closestFace, &QToolButton::toggled, form, refresh);
    connect(owner, &QComboBox::currentIndexChanged, form, refresh);
    connect(faces, &QListWidget::itemSelectionChanged, form, [this, faces] {
      if (localList == faces) {
        clearCandidates();
        showLocalSelection();
      }
    });
    sideBar = new QWidget(prompt);
    auto bar = new QHBoxLayout(sideBar);
    bar->setContentsMargins(0, 0, 0, 0);
    prompt->layout()->addWidget(sideBar);
    sideBar->hide();
    auto sideButton = [&](QString id, QString title, QString color = {}) {
      auto b = new QPushButton(title);
      b->setObjectName("surface" + id);
      if (!color.isEmpty())
        b->setStyleSheet("background:" + color +
                         ";color:white;padding:5px 10px;border-radius:3px");
      bar->addWidget(b);
      return b;
    };
    flipSide = sideButton("Flip", "翻转一个面");
    flipSide->setCheckable(true);
    auto brown = sideButton("Brown", "棕色", "#a45124");
    auto purple = sideButton("Purple", "紫色", "#8834b8");
    auto both = sideButton("Both", "两侧");
    both->setToolTip("仅壳面采用两侧，实体外表面方向保持不变");
    auto back = sideButton("Back", "上一步");
    connect(back, &QPushButton::clicked, form, [this] {
      sideBar->hide();
      flipSide->setChecked(false);
      form->show();
      form->raise();
      showLocalSelection();
    });
    connect(flipSide, &QPushButton::clicked, form,
            [this] { showLocalSelection(); });
    auto commit = [=](QString choice) {
      if (!faceChoices.isEmpty())
        return confirmCandidate();
      clearCandidates();
      check(project == w->model_session_.session_id() &&
                baseline == w->model_session_.revision(),
            "模型已改变，请重新选择");
      QVariantMap refs, parts, sides;
      int sided = 0, shells = 0;
      for (int i = 0; i < faces->count(); ++i) {
        auto row = faces->item(i);
        if (!row->isSelected())
          continue;
        auto id = row->data(Qt::UserRole).toString();
        auto names = refs.value(id).toStringList();
        auto key = row->data(Qt::UserRole + 1).toString();
        check(!ambiguous.value(id).contains(key),
              "同一实例中有多个面匹配该边界，请先在源模型中区分它们");
        names << key;
        refs[id] = names;
        parts[id] = sources.value(id);
        const int count = row->data(FaceOwners).toInt();
        if (count != 1) {
          ++sided;
          if (!count)
            ++shells;
          const bool reverse =
              row->data(ReverseSide).toBool() != (choice == "Purple");
          auto values = sides.value(id).toMap();
          values[key] = choice == "Both" ? "Both" : reverse ? "Back" : "Front";
          sides[id] = values;
        }
      }
      check(!refs.empty(), "请至少选择一个几何面");
      if (sided && choice.isEmpty()) {
        form->hide();
        flipSide->setVisible(sided > 1);
        both->setVisible(sided == shells);
        sideBar->show();
        showLocalSelection();
        return;
      }
      check(choice != "Both" || sided == shells, "内部面必须选择一侧");
      ModelEdit e;
      e.kind = "Selections";
      e.name = name;
      if (!editId.isEmpty()) {
        e.action = ModelEdit::Patch;
        e.id = core::ObjectId(editId);
      }
      e.params = {{"type", "InstanceSurface"},
                  {"surface_kind", "Geometry"},
                  {"surface_side", sided ? "Oriented" : "Exterior"},
                  {"surface_sides", sides},
                  {"instance_ids", refs.keys()},
                  {"instance_regions", refs},
                  {"region_parts", parts},
                  {"group_dim", 2},
                  {"group_name", name}};
      saveRegion(e);
      say(name + (sided ? " · 已保存选侧，当前求解映射不支持有向接触和压力"
                        : " · 已保存几何表面，请构建装配并更新网格"));
    };
    auto selectSide = [=](QPushButton *b, QString side) {
      connect(b, &QPushButton::clicked, form,
              [=] { safe([&] { commit(side); }); });
    };
    selectSide(brown, "Brown");
    selectSide(purple, "Purple");
    selectSide(both, "Both");
    finish(l, [=](bool) { commit({}); });
    form->findChild<QPushButton *>("instanceOk")->setText("完成");
    int expected = 0;
    for (const auto &values : existing)
      expected += values.toStringList().size();
    const auto restored = faces->selectedItems();
    const bool includesInterior =
        std::any_of(restored.cbegin(), restored.cend(),
                    [](auto row) { return row->data(FaceOwners) == 2; });
    if (includesInterior) {
      for (auto a : choices->actions())
        if (a->data() == int(All))
          a->trigger();
    } else
      refresh();
    if (expected != restored.size()) {
      faces->clearSelection();
      say("原表面含隐藏或失效的面，请重新选择全部成员或取消", true);
    }
    rollback.dismiss();
  }
  void createSurface() {
    idle();
    auto l = window("创建表面");
    auto f = new QFormLayout;
    l->addLayout(f);
    auto name = new QLineEdit(
        w->unique_child_name(w->find_root_item("Selections"), "Surf-1"));
    name->setObjectName("surfaceName");
    f->addRow("名称", name);
    auto geometry = new QRadioButton("几何");
    geometry->setChecked(true);
    f->addRow("类型", geometry);
    finish(l, [=](bool) {
      auto title = name->text().trimmed();
      checkRegionName(title);
      selectSurface(title, {}, {});
    });
    form->findChild<QPushButton *>("instanceOk")->setText("继续…");
    name->selectAll();
    name->setFocus();
    say("输入表面名称，继续选择几何面");
  }
  void deleteInstances(const QSet<QString> &ids) {
    check(!form && !group && (mode == None || mode == DeleteInstances) &&
              !press && !rolling && !busy, "请先结束当前操作");
    Change change;
    QStringList names;
    for (const auto &m : instances()) {
      if (!ids.contains(m.id))
        continue;
      auto item = row(m.id);
      names << m.name;
      ModelEdit remove;
      remove.action = ModelEdit::Remove;
      remove.id = core::ObjectId(m.id);
      change.forward << remove;
      ModelEdit restore;
      restore.action = ModelEdit::RestoreAssembly;
      restore.kind = "Assembly";
      restore.id = remove.id;
      restore.index = root()->indexOfChild(item);
      restore.name = m.name;
      restore.params = m.fields;
      restore.status = item->data(0, PropertyEditor::kStatusRole).toString();
      change.backward << restore;
    }
    check(!names.isEmpty() && names.size() == ids.size(), "请选择待删除的实例");
    auto selections = w->find_root_item("Selections");
    for (int i = 0; selections && i < selections->childCount(); ++i) {
      auto item = selections->child(i);
      for (const auto &id : params(item)["instance_ids"].toStringList())
        check(!ids.contains(id), item->text(0) + " 正在引用实例，请先调整集合或表面");
    }
    const auto revision = w->model_session_.revision();
    QMessageBox box(QMessageBox::Question, "删除实例",
                    QString("从装配中删除 %1 个实例？\n%2\n保留源部件。")
                        .arg(names.size()).arg(names.join("、")),
                    QMessageBox::Yes | QMessageBox::No, w);
    box.setTextFormat(Qt::PlainText);
    box.button(QMessageBox::Yes)->setText("删除");
    box.button(QMessageBox::No)->setText("取消");
    box.setDefaultButton(QMessageBox::No);
    if (box.exec() != QMessageBox::Yes)
      return;
    check(active && project == w->model_session_.session_id() &&
              revision == w->model_session_.revision(), "装配已改变，请重新选择");
    QScopedValueRollback<bool> guard(busy, true);
    auto result = w->apply_model_edits(change.forward, ModelSession::Draft);
    check(result.ok, result.error);
    remember(change, revision);
    w->property_editor_->set_item(nullptr);
    w->model_tree_adapter_->project_document(w->model_tree_adapter_->id_for_item(root()));
    w->refresh_module_pages();
    w->refresh_part_tree();
    isolated.clear();
    idle();
    say(QString("已删除 %1 个实例 · 可撤销").arg(names.size()));
  }
  void complete() {
    if (mode == DeleteInstances)
      return deleteInstances(selected);
    if (mode == InstanceSet) {
      auto chosen = selection();
      QStringList members, labels;
      int dim = 0;
      for (const auto &m : chosen) {
        auto s = surface(m.fields);
        int current = TopExp_Explorer(s.shape, TopAbs_SOLID).More() ? 3 : 2;
        check(current == 3 || TopExp_Explorer(s.shape, TopAbs_FACE).More(),
              "请选择体或面实例");
        dim = qMax(dim, current);
        members << m.id;
        labels << m.name;
      }
      auto target = w->find_root_item("Selections");
      check(target, "未找到选择集");
      choosing = false;
      mode = None;
      auto l = window("创建集");
      auto name = new QLineEdit(w->unique_child_name(target, "Set-1"));
      name->setObjectName("instanceSetName");
      auto fields = new QFormLayout;
      fields->addRow("名称", name);
      fields->addRow("实例", new QLabel(labels.join("、")));
      l->addLayout(fields);
      auto local = new QCheckBox("选择局部区域");
      local->setObjectName("instanceLocal");
      auto regions = new QListWidget;
      regions->setObjectName("instanceRegions");
      regions->setSelectionMode(QAbstractItemView::ExtendedSelection);
      regions->setMinimumSize(385, 150);
      auto cells = new QListWidget;
      cells->setObjectName("instanceCells");
      cells->setProperty("cutCells", true);
      cells->setSelectionMode(QAbstractItemView::ExtendedSelection);
      cells->setMinimumSize(385, 150);
      QVariantMap partIds;
      QSet<int> dimensions;
      auto component = new QComboBox;
      component->setObjectName("instanceRegionComponent");
      component->setAccessibleName("按实例路径筛选");
      component->setToolTip(
          "筛选可点选的子实例。已选成员保留，切回全部实例可复查。");
      component->addItem("全部实例");
      component->hide();
      QMap<QString, QVariantList> sources;
      bool hasNested = false;
      bool cellMode = false;
      auto appendRegion = [&](QListWidget *list, const QString &instance,
                              const QString &label, const QString &key,
                              int dimension) {
        auto item = new QListWidgetItem(label, list);
        item->setData(Qt::UserRole, instance);
        item->setData(Qt::UserRole + 1, key);
        item->setData(Qt::UserRole + 2, dimension);
        item->setData(Qt::UserRole + 5, component->count() - 1);
        dimensions.insert(dimension);
      };
      auto parts = w->find_root_item("Parts");
      for (const auto &m : chosen) {
        bool nested = m.fields["type"] == "ModelInstance";
        QVariantList leaves;
        QString source;
        if (nested) {
          leaves = assemblyComponents(w->inactive_models_, m.fields);
          hasNested = true;
          source = assemblyModelSource(m.fields);
        } else {
          for (int i = 0; parts && i < parts->childCount(); ++i) {
            auto p = parts->child(i);
            if (p->text(0) != m.fields["part"])
              continue;
            auto leaf = m.fields;
            assemblySourceRegions(leaf, params(p));
            source = uid(p);
            leaves << leaf;
            break;
          }
        }
        sources.insert(m.id, leaves);
        bool valid = !leaves.empty() && !source.isEmpty();
        for (const auto &entry : leaves) {
          const auto leaf = entry.toMap();
          int top = leaf["source_dim"].toInt();
          if (top != 3 && top != 2)
            continue;
          QString path =
              nested ? leaf["component_path"].toString() + "/" : QString();
          QString label = m.name;
          if (nested)
            label += " / " + leaf["name"].toString();
          component->addItem(label, m.id + "/" + path);
          const auto prefix = label + " / ";
          const auto names =
              leaf["source_regions"].toString().split(' ', Qt::SkipEmptyParts);
          if (names.empty()) {
            valid = false;
            continue;
          }
          QList<InstanceCell> split;
          if (top == 3 && !leaf["instance_planes"].toList().empty()) {
            if (nested)
              partitionInstance(readShape(leaf["source_path"].toString()),
                                leaf["instance_planes"].toList(), &split);
            else
              split = surface(m.fields).cells;
            cellMode = true;
          }
          for (const auto &name : names) {
            appendRegion(regions, m.id, prefix + name, path + name, top);
            if (split.empty())
              appendRegion(cells, m.id, prefix + name, path + name, top);
          }
          for (int i = 0; i < split.size(); ++i) {
            const auto &cell = split.at(i);
            check(cell.origin >= 0 && cell.origin < names.size(),
                  "切分前区域数量已改变");
            const auto base = names.at(cell.origin);
            auto c = cell.centre;
            const auto label = prefix + base +
                               QString(" / 体 %1 (%2, %3, %4)")
                                   .arg(i + 1)
                                   .arg(c.X())
                                   .arg(c.Y())
                                   .arg(c.Z());
            appendRegion(cells, m.id, label,
                         path + base + cell.ancestors.last(), 3);
            cells->item(cells->count() - 1)
                ->setToolTip("源部件坐标系下的体质心，单位 mm");
          }
          const auto shells = leaf["source_shells"].toString().split(' ', Qt::SkipEmptyParts);
          const auto owners = leaf["source_shell_faces"].toString().split(' ', Qt::SkipEmptyParts);
          int cursor = 0;
          for (const auto &face : shells) {
            int first = cursor;
            while (cursor < owners.size() && owners[cursor] == face)
              ++cursor;
            check(owners.empty() || cursor > first, "源壳面组顺序不一致，请检查部件");
            for (auto list : {regions, cells}) {
              appendRegion(list, m.id, prefix + face, path + face, 2);
              if (cursor - first > 1) {
                auto item = list->item(list->count() - 1);
                item->setData(ShellMembers, cursor - first);
                item->setToolTip(QString("原面组包含 %1 片壳面，选择任一片可选中整组").arg(cursor - first));
              }
            }
          }
          check(cursor == owners.size(), "源壳面组缺少区域，请检查部件");
        }
        if (valid)
          partIds[m.id] = source;
      }
      auto filter = new QComboBox;
      filter->setObjectName("instanceRegionFilter");
      filter->addItem("全部", -1);
      filter->addItem("体", 3);
      filter->addItem("面", 2);
      l->addWidget(local);
      l->addWidget(component);
      l->addWidget(filter);
      filter->hide();
      const bool mixed = dimensions.size() > 1;
      auto updateFilter = [=] {
        if (!localList)
          return;
        int dim = filter->currentData().toInt();
        localList->setProperty("pickDimension", dim);
        for (int i = 0; i < localList->count(); ++i) {
          auto row = localList->item(i);
          row->setHidden(
              (dim >= 0 && row->data(Qt::UserRole + 2).toInt() != dim) ||
              (component->currentIndex() > 0 &&
               row->data(Qt::UserRole + 5).toInt() !=
                   component->currentIndex()));
        }
        showLocalSelection();
      };
      connect(filter, &QComboBox::currentIndexChanged, form, updateFilter);
      connect(component, &QComboBox::currentIndexChanged, form, updateFilter);
      auto scope = new QComboBox;
      scope->setObjectName("instanceRegionScope");
      scope->addItems({mixed ? "切分后区域" : "体", "源区域（含全部子体）"});
      scope->addItem("几何 · 体、面、边、顶点");
      if (!cellMode) {
        if (auto view = qobject_cast<QListView *>(scope->view()))
          view->setRowHidden(0, true);
        scope->setItemText(1, "源区域");
      }
      scope->setCurrentIndex(cellMode ? 0 : 1);
      auto coordinates = new QComboBox;
      coordinates->setObjectName("instanceRegionCoordinates");
      coordinates->setAccessibleName("显示面、边和顶点的坐标系");
      coordinates->addItems({"装配坐标 · mm", "实例局部坐标 · mm"});
      coordinates->setToolTip(
          "面与边显示质心，顶点显示位置。切换坐标系不改变选区。");
      coordinates->hide();
      auto topology = new QListWidget;
      topology->setObjectName("instanceTopology");
      topology->setProperty("cutCells", true);
      topology->setProperty("topology", true);
      topology->setSelectionMode(QAbstractItemView::ExtendedSelection);
      topology->setMinimumSize(385, 150);
      // Coordinates are display-only. The source key and pick geometry stay
      // fixed.
      auto showCoordinates = [=] {
        QSignalBlocker blocker(topology);
        for (int i = 0; i < topology->count(); ++i) {
          auto item = topology->item(i);
          auto pair = item->data(Qt::UserRole + 4).toStringList();
          if (pair.size() == 2)
            item->setText(pair.at(coordinates->currentIndex()));
        }
      };
      connect(coordinates, &QComboBox::currentIndexChanged, form,
              showCoordinates);
      auto buildTopology = [=] {
        if (topology->count())
          return;
        auto rollback = qScopeGuard([&] { topology->clear(); });
        // Boundary tessellation is deferred until this scope is requested.
        // Keep the BREP traversal order used by render(). A source row
        // can own several free faces. Only the geometry scope exposes
        // those faces separately, with a reference per component.
        QMap<int, QMap<QString, QList<QListWidgetItem *>>> fragments;
        for (int i = 0; i < cells->count(); ++i) {
          const auto row = cells->item(i);
          const int count = row->data(ShellMembers).toInt();
          if (count < 2) {
            topology->addItem(row->clone());
            continue;
          }
          const auto owner = row->data(Qt::UserRole + 5).toInt();
          const auto name =
              row->data(Qt::UserRole + 1).toString().section('/', -1);
          for (int j = 0; j < count; ++j) {
            auto item = row->clone();
            item->setData(ShellMembers, 1);
            topology->addItem(item);
            fragments[owner][name].append(item);
          }
        }
        for (const auto &m : chosen) {
          const bool nested = m.fields["type"] == "ModelInstance";
          for (const auto &entry : sources.value(m.id)) {
            const auto leaf = entry.toMap();
            const auto path =
                nested ? leaf["component_path"].toString() : QString();
            const auto owner = component->findData(
                m.id + "/" + (nested ? path + "/" : QString()));
            check(owner > 0, "找不到子实例，请重新选择");
            const auto source =
                nested ? partitionInstance(
                             readShape(leaf["source_path"].toString()),
                             leaf["instance_planes"].toList())
                       : surface(m.fields).shape;
            auto transform = placement(m.fields);
            auto scale = m.fields.value("scale_x", 1).toDouble();
            bool uniform = scale == m.fields.value("scale_y", 1).toDouble() &&
                           scale == m.fields.value("scale_z", 1).toDouble();
            auto describe = [&](QListWidgetItem *item,
                                const TopoDS_Shape &shape, int d, int i,
                                const QString &kind) {
              auto localPoint = instance_boundary::measure(shape, d).center;
              auto positioned =
                  nested ? instance_boundary::inModel(shape, leaf) : shape;
              auto pt = nested
                            ? instance_boundary::measure(positioned, d).center
                            : localPoint;
              // Rigid placements (including mirrors) preserve centroids.
              // For nonuniform scale measure the transformed shape itself.
              double xyz[3] = {pt.X(), pt.Y(), pt.Z()}, placed[3];
              transform->TransformPoint(xyz, placed);
              auto world = gp_Pnt(placed[0], placed[1], placed[2]);
              if (!uniform && d > 0)
                world = instance_boundary::measure(
                            instance_boundary::place(positioned, m.fields), d)
                            .center;
              auto label = [&](const gp_Pnt &point) {
                auto number = [](double x) {
                  return QString::number(std::abs(x) < 1.e-8 ? 0 : x, 'g', 10);
                };
                return QString("%1 / %2 %3 (%4, %5, %6)")
                    .arg(component->itemText(owner), kind)
                    .arg(i)
                    .arg(number(point.X()), number(point.Y()),
                         number(point.Z()));
              };
              const QStringList text{label(world), label(localPoint)};
              item->setText(text.at(coordinates->currentIndex()));
              item->setData(Qt::UserRole + 4, text);
              item->setToolTip("装配坐标 · mm   " + text[0] +
                               "\n实例局部坐标 · mm   " + text[1]);
              return positioned;
            };
            if (fragments.contains(owner)) {
              auto rows = fragments.take(owner);
              const auto groups = leaf["source_shell_faces"].toString().split(
                  ' ', Qt::SkipEmptyParts);
              TopTools_IndexedDataMapOfShapeListOfShape faces;
              TopExp::MapShapesAndAncestors(source, TopAbs_FACE, TopAbs_SOLID,
                                            faces);
              TopTools_IndexedMapOfShape free;
              for (TopExp_Explorer it(source, TopAbs_FACE, TopAbs_SOLID);
                   it.More(); it.Next())
                free.Add(it.Current());
              check(free.Extent() == groups.size(),
                    "源壳面数量已改变，请重新选择");
              QSet<QString> seen;
              for (int i = 1; i <= free.Extent(); ++i) {
                const auto &name = groups[i - 1];
                if (!rows.contains(name))
                  continue;
                const int index = faces.FindIndex(free(i));
                check(index > 0 && faces(index).IsEmpty() &&
                          !rows[name].isEmpty(),
                      "无法匹配切分后的独立壳面");
                const auto key =
                    instance_boundary::sidedReference(faces, index, path);
                check(!seen.contains(key),
                      "壳面引用重合，请使用源区域选择整组");
                seen.insert(key);
                auto item = rows[name].takeFirst();
                item->setData(Qt::UserRole + 1, key);
                describe(item, free(i), 2, i, "壳面");
              }
              for (const auto &unmatched : rows)
                check(unmatched.isEmpty(), "源壳面组缺少成员，请重新选择");
            }
            for (int d : {2, 1, 0}) {
              TopTools_IndexedMapOfShape shapes;
              instance_boundary::map(source, d, shapes);
              for (int i = 1; i <= shapes.Extent(); ++i) {
                const auto &shape = shapes(i);
                if (d == 1 && BRep_Tool::Degenerated(TopoDS::Edge(shape)))
                  continue;
                auto item = new QListWidgetItem(topology);
                auto positioned = describe(item, shape, d, i,
                                           d == 2   ? "实体面"
                                           : d == 1 ? "边"
                                                    : "顶点");
                item->setData(Qt::UserRole, m.id);
                item->setData(Qt::UserRole + 1,
                              instance_boundary::reference(shape, d, path));
                item->setData(Qt::UserRole + 2, d);
                item->setData(Qt::UserRole + 3,
                              QVariant::fromValue(positioned));
                item->setData(Qt::UserRole + 5, owner);
              }
            }
          }
        }
        check(fragments.isEmpty(), "未找到壳面所属的子实例");
        rollback.dismiss();
      };
      l->addWidget(scope);
      l->addWidget(coordinates);
      l->addWidget(regions);
      l->addWidget(cells);
      l->addWidget(topology);
      topology->hide();
      scope->hide();
      cells->hide();
      regions->hide();
      local->setEnabled(partIds.size() == chosen.size());
      local->setToolTip(local->isEnabled() ? "在视口中选择当前体或源区域"
                                           : "局部集需要带命名区域的部件实例");
      auto updateScope = [=] {
        bool on = local->isChecked(), byCell = scope->currentIndex() == 0;
        localList = nullptr;
        cells->clearSelection();
        regions->clearSelection();
        topology->clearSelection();
        const bool detail = scope->currentIndex() == 2;
        {
          QSignalBlocker blocker(filter);
          filter->setCurrentIndex(0);
          while (filter->count() > 3)
            filter->removeItem(3);
          if (detail) {
            filter->addItem("边", 1);
            filter->addItem("顶点", 0);
          }
        }
        component->setVisible(on && hasNested);
        filter->setVisible(on && (mixed || detail));
        scope->setVisible(on);
        regions->setVisible(on && !byCell && !detail);
        cells->setVisible(on && byCell);
        topology->setVisible(on && detail);
        coordinates->setVisible(on && detail);
        form->adjustSize();
        safe([&] {
          auto rollback = qScopeGuard([this] { localList = nullptr; });
          if (on && detail)
            buildTopology();
          if (on)
            localList = detail ? topology : byCell ? cells : regions;
          render(false);
          if (on)
            updateFilter();
          else
            say("已选择整个实例");
          rollback.dismiss();
        });
      };
      connect(local, &QCheckBox::toggled, form, updateScope);
      connect(scope, &QComboBox::currentIndexChanged, form, updateScope);
      for (auto list : {regions, cells, topology})
        connect(list, &QListWidget::itemSelectionChanged, form, [this, list] {
          if (localList == list)
            showLocalSelection();
        });
      finish(l, [=](bool) {
        auto title = name->text().trimmed();
        check(QRegularExpression("^[A-Za-z_][A-Za-z_0-9-]*$")
                  .match(title)
                  .hasMatch(),
              "请输入有效集合名");
        check(project == w->model_session_.session_id() &&
                  baseline == w->model_session_.revision(),
              "模型已改变，请重新选择");
        check(!w->child_name_exists(w->find_root_item("Selections"), title),
              "集合名重复");
        ModelEdit e;
        e.kind = "Selections";
        e.name = title;
        e.params = {{"type", "InstanceSet"},
                    {"instance_ids", members},
                    {"group_dim", dim},
                    {"group_name", title}};
        if (local->isChecked() || mixed) {
          auto list = local->isChecked() ? localList.data() : regions;
          check(list && partIds.size() == members.size(),
                "局部集需要带命名区域的部件实例");
          QVariantMap byDim;
          QSet<QString> picked;
          for (int i = 0; i < list->count(); ++i) {
            auto item = list->item(i);
            if (local->isChecked() && !item->isSelected())
              continue;
            auto id = item->data(Qt::UserRole).toString();
            auto k = item->data(Qt::UserRole + 2).toString();
            auto subset = byDim.value(k).toMap();
            auto selected = subset.value(id).toStringList();
            selected << item->data(Qt::UserRole + 1).toString();
            subset[id] = selected;
            byDim[k] = subset;
            picked << id;
          }
          check(picked.size() == members.size(),
                "请为每个实例至少选择一个区域");
          if (byDim.size() == 1) {
            e.params["group_dim"] = byDim.firstKey().toInt();
            e.params["instance_regions"] = byDim.first();
          } else {
            e.params["group_dim"] = -1;
            e.params["regions_by_dim"] = byDim;
          }
          e.params["region_parts"] = partIds;
        }
        saveRegion(e);
        say(title + " · 已建立跨实例集合，请构建装配");
      });
      return;
    }
    selection(mode >= Translate);
    if (mode == Radial || mode == Linear) {
      patternDialog();
      return;
    }
    choosing = false;
    if (mode == Mirror) {
      mode = None;
      mirrorDialog();
      return;
    }
    stepPrompt();
    render(false);
  }
  void axisOptions(QComboBox *box) {
    auto datums = w->find_root_item("Datums");
    for (auto m : instances()) {
      if (!matches(m) || !m.fields.value("visible", true).toBool())
        continue;
      for (int j = 0; datums && j < datums->childCount(); ++j) {
        auto r = datums->child(j);
        auto d = params(r);
        if (d["type"] != "Axis" || d["part"] != m.fields["part"])
          continue;
        auto direction = d["direction"].toList(), point = d["point"].toList();
        if (direction.size() != 3 || point.size() != 3)
          continue;
        auto x = placement(m.fields);
        auto p = x->TransformPoint(point[0].toDouble(), point[1].toDouble(),
                                   point[2].toDouble());
        QVector3D o(p[0], p[1], p[2]);
        auto q =
            x->TransformVector(direction[0].toDouble(), direction[1].toDouble(),
                               direction[2].toDouble());
        box->addItem(m.name + " / " + r->text(0),
                     QVector3D(q[0], q[1], q[2]).normalized());
        box->setItemData(box->count() - 1, o, Qt::UserRole + 1);
      }
    }
  }
  QVector3D axisVector(QComboBox *axis) const {
    QVector3D v;
    if (axis->currentIndex() >= 3)
      return axis->currentData().value<QVector3D>();
    v[axis->currentIndex()] = 1;
    return v;
  }
  void partitionDialog() {
    auto prior = selected;
    if (prior.isEmpty())
      prior.insert(uid(w->model_tree_->currentItem()));
    idle();
    auto l = window("创建切分 · 体 · 基准面");
    auto f = new QFormLayout;
    l->addLayout(f);
    auto list = new QListWidget;
    partitionTargets = list;
    list->setObjectName("partitionInstance");
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list->setMaximumHeight(100);
    for (const auto &item : instances()) {
      if (!item.fields["independent"].toBool() ||
          item.fields["type"] == "ModelInstance")
        continue;
      auto entry = new QListWidgetItem(item.name, list);
      entry->setData(Qt::UserRole, item.id);
      entry->setSelected(prior.contains(item.id));
    }
    if (list->count() == 1)
      list->item(0)->setSelected(true);
    f->addRow("独立实例", list);
    auto space = new QComboBox;
    space->setObjectName("partitionSpace");
    space->addItems({"实例局部", "装配全局"});
    space->setCurrentIndex(list->selectedItems().size() > 1);
    f->addRow("坐标系", space);
    auto plane = new QComboBox;
    plane->setObjectName("instancePlane");
    plane->addItems({"XY", "YZ", "XZ"});
    f->addRow("基准面", plane);
    auto offset = new QDoubleSpinBox;
    offset->setObjectName("instancePlaneOffset");
    offset->setRange(-1e8, 1e8);
    offset->setDecimals(6);
    offset->setSuffix(" mm");
    f->addRow("法向偏移", offset);
    auto preview = new QPushButton("预览切分");
    preview->setObjectName("previewInstanceCut");
    l->addWidget(preview);
    auto prepare = [=] {
      auto chosen = list->selectedItems();
      check(!chosen.isEmpty(), "请先选择独立实例。从属实例请在部件模块切分");
      QList<Instance> pending;
      int count = 0;
      for (auto entry : chosen) {
        auto id = entry->data(Qt::UserRole).toString();
        auto obj = row(id);
        check(obj, "实例已删除，请重新选择");
        auto d = params(obj);
        check(d["independent"].toBool() && !d["locked"].toBool(),
              "实例已锁定或非独立实例");
        int axis = plane->currentIndex();
        QVariantMap spec{{"axis", axis}, {"offset", offset->value()}};
        if (space->currentIndex() == 1) {
          // x_world = A x_local + t. Pull the plane back with A^T,
          // including mirror and nonuniform scale, before splitting the BREP.
          auto transform = placement(d);
          auto matrix = transform->GetMatrix();
          int rowIndex = (axis + 2) % 3;
          Vec n(matrix->GetElement(rowIndex, 0),
                matrix->GetElement(rowIndex, 1),
                matrix->GetElement(rowIndex, 2));
          double length = n.norm();
          check(length > 1e-12, "实例变换无效");
          n /= length;
          spec["normal"] = QVariantList{n.x(), n.y(), n.z()};
          spec["offset"] =
              (offset->value() - matrix->GetElement(rowIndex, 3)) / length;
          spec["assembly_offset"] = offset->value();
        }
        auto planes = d["instance_planes"].toList();
        planes << spec;
        d["instance_planes"] = planes;
        try {
          auto result = surface(d);
          TopTools_IndexedMapOfShape cells;
          TopExp::MapShapes(result.shape, TopAbs_SOLID, cells);
          count += cells.Extent();
        } catch (const std::exception &e) {
          throw std::runtime_error(
              (entry->text() + " · " + QString::fromUtf8(e.what()))
                  .toStdString());
        }
        pending << Instance{id, obj->text(0), d};
      }
      draft = pending;
      render(false);
      feedback->setText(QString("%1 个实例 · 切分后 %2 个体 · 源部件不变")
                            .arg(pending.size())
                            .arg(count));
    };
    connect(preview, &QPushButton::clicked, form, [=] { safe(prepare); });
    auto clear = [this] {
      draft.clear();
      feedback->clear();
      safe([this] { render(false); });
    };
    connect(offset, &QDoubleSpinBox::valueChanged, form, clear);
    connect(plane, &QComboBox::currentIndexChanged, form, clear);
    connect(space, &QComboBox::currentIndexChanged, form, clear);
    auto syncTargets = [this, list, clear] {
      selected.clear();
      for (auto entry : list->selectedItems())
        selected.insert(entry->data(Qt::UserRole).toString());
      clear();
    };
    connect(list, &QListWidget::itemSelectionChanged, form, syncTargets);
    finish(l, [=](bool) {
      prepare();
      storeDraft();
      idle();
    });
    syncTargets();
    say("选择独立实例 · 拖框或 Shift 加选，Ctrl 减选 · 中键预览");
    if (!list->count())
      feedback->setText("请先创建独立实例。从属实例请在部件模块切分");
  }
  void radialDialog(QList<Instance> seeds) {
    auto l = window("圆周阵列");
    auto f = new QFormLayout;
    l->addLayout(f);
    auto axis = new QComboBox;
    axis->addItems({"X", "Y", "Z"});
    axis->setCurrentIndex(2);
    axis->setObjectName("radialAxis");
    axisOptions(axis);
    auto choose = new QHBoxLayout;
    choose->addWidget(axis);
    auto pick = new QPushButton("选择直边");
    pick->setObjectName("pickAxis");
    choose->addWidget(pick);
    connect(pick, &QPushButton::clicked, form, [=] {
      pickDirection = axis;
      form->hide();
      render(false, false);
      v->vtk_widget_->setFocus();
      say("选择旋转轴上的可见直边，Esc 返回");
    });
    f->addRow("旋转轴", choose);
    QList<QDoubleSpinBox *> origin;
    for (auto a : axes) {
      auto s = number("center_" + a, 0);
      origin << s;
      f->addRow("轴上点 " + a.toUpper(), s);
    }
    auto count = new QSpinBox;
    count->setObjectName("radialCount");
    count->setRange(2, 1000);
    count->setValue(4);
    f->addRow("数量（含原实例）", count);
    auto angle = number("radialAngle", 360);
    angle->setRange(-360, 360);
    angle->setSuffix("°");
    f->addRow("总角度", angle);
    auto flip = new QCheckBox("反转方向");
    flip->setObjectName("radialReverse");
    auto preview = new QCheckBox("预览");
    preview->setChecked(true);
    preview->setObjectName("radialPreview");
    f->addRow(flip, preview);
    auto update = [=] {
      draft.clear();
      double total = angle->value() * (flip->isChecked() ? -1 : 1);
      int n = count->value();
      if (total == 0 || n * seeds.size() > 1000) {
        render();
        say("总角度不能为零，实例总量不能超过 1000", true);
        return;
      }
      double step = total / (std::abs(total) == 360 ? n : n - 1);
      Eigen::Vector3d center(origin[0]->value(), origin[1]->value(),
                             origin[2]->value());
      auto direction = axisVector(axis);
      Vec nAxis(direction.x(), direction.y(), direction.z());
      auto nextName = patternNames("-rad-");
      for (int i = 1; i < n; ++i) {
        auto turn = Eigen::AngleAxisd(i * step * rad, nAxis.normalized())
                        .toRotationMatrix();
        for (auto seed : seeds) {
          auto d = seed.fields;
          moveInstance(d, turn, center);
          d["order"] = root()->childCount() + draft.size() + 1;
          d["pattern_source_id"] = seed.id;
          d["pattern_index"] = QVariantList{i};
          draft << Instance{{}, nextName(seed.name), d};
        }
      }
      render(true, preview->isChecked());
      say(QString("间隔 %1° · 新增 %2 个实例").arg(step).arg(draft.size()));
    };
    auto refresh = [=] { safe(update); };
    for (auto s : origin)
      connect(s, &QDoubleSpinBox::valueChanged, form, refresh);
    connect(angle, &QDoubleSpinBox::valueChanged, form, refresh);
    connect(axis, &QComboBox::currentIndexChanged, form, [=](int i) {
      auto pt = axis->currentData(Qt::UserRole + 1).value<QVector3D>();
      for (int j = 0; j < 3; j++) {
        QSignalBlocker guard(origin[j]);
        origin[j]->setValue(pt[j]);
        origin[j]->setEnabled(i < 3);
      }
      refresh();
    });
    connect(count, &QSpinBox::valueChanged, form, refresh);
    for (auto c : {flip, preview})
      connect(c, &QCheckBox::toggled, form, refresh);
    finish(l, [=](bool) {
      update();
      if (!draft.empty()) {
        storeDraft();
        idle();
      }
    });
    update();
  }
  void patternDialog() {
    check(!selected.empty(), "请先在视口中选择实例");
    choosing = false;
    auto seeds = selection();
    check(!seeds.empty(), "实例已删除，请重新选择");
    if (mode == Radial)
      return radialDialog(seeds);
    auto l = window("线性阵列");
    struct Direction {
      QSpinBox *count;
      QDoubleSpinBox *spacing;
      QComboBox *axis;
      QToolButton *flip;
    };
    QList<Direction> controls;
    auto ext = bounds(seeds.front().fields);
    for (int i = 0; i < 2; i++) {
      auto n = QString::number(i + 1);
      auto box = new QGroupBox("方向 " + n);
      l->addWidget(box);
      auto f = new QFormLayout(box);
      auto dir = new QHBoxLayout;
      auto axis = new QComboBox;
      axis->setObjectName("direction" + n);
      axis->addItems({"X", "Y", "Z"});
      axis->setCurrentIndex(i);
      axisOptions(axis);
      dir->addWidget(axis);
      auto pick = new QToolButton;
      pick->setText("选边");
      pick->setObjectName("pickLine" + n);
      dir->addWidget(pick);
      connect(pick, &QToolButton::clicked, form, [=] {
        pickDirection = axis;
        form->hide();
        render(false, false);
        v->vtk_widget_->setFocus();
        say("点选实例上的直边确定方向，Esc 返回");
      });
      auto flip = new QToolButton;
      flip->setObjectName("reverse" + n);
      flip->setText("反向");
      flip->setCheckable(true);
      dir->addWidget(flip);
      f->addRow("轴", dir);
      auto count = new QSpinBox;
      count->setKeyboardTracking(false);
      count->setRange(1, 1000);
      count->setValue(i == 0 ? 2 : 1);
      count->setObjectName("count" + n);
      f->addRow("数量", count);
      auto spacing = number("spacing" + n, 1.2 * (ext[2 * i + 1] - ext[2 * i]));
      spacing->setMinimum(.00001);
      f->addRow("间距", spacing);
      controls << Direction{count, spacing, axis, flip};
    }
    auto preview = new QCheckBox("预览");
    preview->setObjectName("patternPreview");
    preview->setChecked(true);
    l->addWidget(preview);
    auto update = [=] {
      draft.clear();
      int nx = controls[0].count->value(), ny = controls[1].count->value();
      if (nx * ny <= 1 || nx * ny * seeds.size() > 1000 ||
          (nx > 1 && ny > 1 &&
           QVector3D::crossProduct(axisVector(controls[0].axis),
                                   axisVector(controls[1].axis))
                   .length() < 1e-6)) {
        render();
        say("请选择不同的方向，总数应在 2 至 1000 之间", true);
        return;
      }
      auto nextName = patternNames("-lin-");
      for (int y = 0; y < ny; y++)
        for (int x = 0; x < nx; x++)
          if (x || y)
            for (auto seed : seeds) {
              auto d = seed.fields;
              for (int i = 0; i < 2; i++) {
                auto c = controls.at(i);
                auto dir = axisVector(c.axis);
                auto length = (i ? y : x) * c.spacing->value() *
                              (c.flip->isChecked() ? -1 : 1);
                for (int a = 0; a < 3; a++) {
                  auto k = "translate_" + axes.at(a);
                  d[k] = d.value(k).toDouble() + length * dir[a];
                }
              }
              d["order"] = root()->childCount() + draft.size() + 1;
              d["pattern_source_id"] = seed.id;
              d["pattern_index"] = QVariantList{x, y};
              draft << Instance{{}, nextName(seed.name), d};
            }
      render(true, preview->isChecked());
      say(QString("共 %1 个实例（含 %2 个原实例）")
              .arg(nx * ny * seeds.size())
              .arg(seeds.size()));
    };
    auto refresh = [=] { safe(update); };
    for (auto c : controls) {
      connect(c.count, &QSpinBox::valueChanged, form, refresh);
      connect(c.spacing, &QDoubleSpinBox::valueChanged, form, refresh);
      connect(c.axis, &QComboBox::currentIndexChanged, form, refresh);
      connect(c.flip, &QToolButton::toggled, form, refresh);
    }
    connect(preview, &QCheckBox::toggled, form, refresh);
    finish(l, [=](bool) {
      update();
      if (!draft.empty()) {
        storeDraft();
        idle();
      }
    });
    update();
  }
  QString hit(QPointF p, Vec *location = nullptr, QStringList *all = nullptr,
              int *localRow = nullptr, QList<int> *through = nullptr) {
    auto size = v->render_window_->GetSize();
    vtkNew<vtkCellPicker> picker;
    // The generous edge/vertex aperture can snap a face hit across a
    // narrow slot. When filtering to faces, intersect the actual triangles.
    const bool detail =
        localRow && localList && localList->property("topology").toBool();
    const bool facesOnly =
        detail && localList->property("pickDimension").toInt() == 2;
    picker->SetTolerance(facesOnly ? 1.e-6 : detail ? .004 : .001);
    picker->Pick(p.x() * size[0] / v->vtk_widget_->width(),
                 size[1] - 1 - p.y() * size[1] / v->vtk_widget_->height(), 0,
                 scene);
    if (through) {
      // VTK reports intersections in prop order, not in depth order.
      auto props = picker->GetProp3Ds();
      auto points = picker->GetPickedPositions();
      QList<QPair<double, int>> ordered;
      props->InitTraversal();
      vtkIdType i = 0;
      while (auto prop = props->GetNextProp3D()) {
        auto point = points->GetPoint(i++);
        auto actor = vtkActor::SafeDownCast(prop);
        if (!localRows.contains(actor))
          continue;
        scene->SetWorldPoint(point[0], point[1], point[2], 1.);
        scene->WorldToDisplay();
        ordered.append({scene->GetDisplayPoint()[2], localRows.value(actor)});
      }
      std::sort(ordered.begin(), ordered.end());
      for (const auto &entry : ordered)
        through->append(entry.second);
    }
    if (location) {
      auto q = picker->GetPickPosition();
      *location = {q[0], q[1], q[2]};
    }
    if (localRow)
      *localRow = localRows.value(picker->GetActor(), -1);
    // A transformed VTK_VERTEX has zero extent. A ray through the painted
    // dot can miss the cell after rounding to Qt logical pixels.
    if (localRow && *localRow < 0 && !picker->GetActor() && localList &&
        localList->property("topology").toBool()) {
      double best = 6., depth = 1.;
      for (auto it = localRows.cbegin(); it != localRows.cend(); ++it) {
        auto actor = it.key();
        if (!actor->GetPickable() || !actor->GetVisibility() ||
            localList->item(it.value())->data(Qt::UserRole + 2).toInt() != 0)
          continue;
        auto center = actor->GetCenter();
        auto pixel = projectPoint({center[0], center[1], center[2]});
        double z = scene->GetDisplayPoint()[2];
        double distance = std::hypot(pixel.x() - p.x(), pixel.y() - p.y());
        if (z >= 0 && z <= 1 && distance <= 6. &&
            (distance < best - .01 || (distance <= best + .01 && z < depth))) {
          best = distance;
          depth = z;
          *localRow = it.value();
        }
      }
      if (*localRow >= 0)
        return localList->item(*localRow)->data(Qt::UserRole).toString();
    }
    auto front = hits.value(picker->GetActor());
    if (all && !front.isEmpty()) {
      all->append(front);
      auto actors = picker->GetActors();
      actors->InitTraversal();
      while (auto actor = actors->GetNextActor()) {
        auto id = hits.value(actor);
        if (!id.isEmpty() && id != front)
          all->append(id);
      }
    }
    return front;
  }
  void pickLine(QPointF cursor) {
    Vec a, b, vertex;
    double best = 9, nearest = 10;
    auto cam = scene->GetActiveCamera();
    auto normal = cam->GetDirectionOfProjection();
    Vec view(normal[0], normal[1], normal[2]);
    auto visible = [&](Vec p) {
      Vec front;
      auto id = hit(projectPoint(p), &front);
      return id.isEmpty() ||
             (p - front).dot(view) < cam->GetParallelScale() * .003;
    };
    const QSet<QString> visibleIds(hits.cbegin(), hits.cend());
    for (auto m : instances()) {
      if (!visibleIds.contains(m.id))
        continue;
      auto source = surface(m.fields);
      if (!pickDirection)
        for (TopExp_Explorer it(source.shape, TopAbs_VERTEX); it.More();
             it.Next()) {
          auto p =
              world(m.fields, BRep_Tool::Pnt(TopoDS::Vertex(it.Current())));
          double dist = QLineF(cursor, projectPoint(p)).length();
          if (dist < nearest && visible(p)) {
            nearest = dist;
            vertex = p;
          }
        }
      if (points.size())
        continue;
      for (auto line : source.lines) {
        auto u = world(m.fields, line.first), v = world(m.fields, line.second);
        auto p = projectPoint(u), d = projectPoint(v) - p;
        double len = QPointF::dotProduct(d, d);
        if (len < 1)
          continue;
        double t = qBound(0., QPointF::dotProduct(cursor - p, d) / len, 1.);
        double dist = QLineF(cursor, p + t * d).length();
        if (dist < best && visible(u + t * (v - u))) {
          a = u;
          b = v;
          best = dist;
        }
      }
    }
    if (nearest < 10) {
      addPoint(vertex);
      return;
    }
    check(best < 9, "请选择未遮挡的直边或顶点");
    if (!pickDirection) {
      points = {a, b};
      byEdge = true;
      stepPrompt();
      return;
    }
    auto box = pickDirection.data();
    pickDirection = nullptr;
    Vec d = (b - a).normalized();
    auto index = box->findText("直边");
    if (index < 0) {
      index = box->count();
      box->addItem("直边");
    }
    box->setItemData(index, QVector3D(d.x(), d.y(), d.z()));
    box->setItemData(index, QVector3D(a.x(), a.y(), a.z()), Qt::UserRole + 1);
    if (box->currentIndex() == index)
      box->currentIndexChanged(index);
    else
      box->setCurrentIndex(index);
    form->show();
    form->raise();
  }
  void cancelStep() {
    if (!pickDirection) {
      idle();
      return;
    }
    pickDirection = nullptr;
    form->show();
    form->raise();
    render(false);
    say("保留原方向");
  }
  bool eventFilter(QObject *obj, QEvent *event) override {
    if (active && !form && !group && mode == None &&
        (obj == v->vtk_widget_ || obj == w->part_tree_ || obj == w->model_tree_) &&
        (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress)) {
      auto key = static_cast<QKeyEvent *>(event);
      if (key->key() == Qt::Key_Delete && key->modifiers() == Qt::NoModifier) {
        QSet<QString> ids;
        if (auto tree = qobject_cast<QTreeWidget *>(obj)) {
          for (auto item : tree->selectedItems()) {
            auto id = tree == w->model_tree_ ? uid(item) : item->data(0, Qt::UserRole).toString();
            if (!row(id))
              return false;
            ids.insert(id);
          }
        } else
          ids = selected;
        if (ids.isEmpty())
          return false;
        event->accept();
        if (event->type() == QEvent::KeyPress && !key->isAutoRepeat())
          safe([&] { deleteInstances(ids); });
        return true;
      }
    }
    // Return is also the main window's Edit Properties shortcut. Reserve
    // both Enter keys locally before Qt dispatches that global action.
    if (active && (obj == entry || obj == accept) &&
        (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress)) {
      auto key = static_cast<QKeyEvent *>(event);
      if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
        event->accept();
        if (event->type() == QEvent::ShortcutOverride) return true;
        if (key->isAutoRepeat()) return true;
        if (obj == accept) {
          accept->click();
          return true;
        }
      }
    }
    if (!active || obj != v->vtk_widget_)
      return false;
    if (event->type() == QEvent::Wheel || event->type() == QEvent::Resize) {
      overlay->setGeometry(v->vtk_widget_->rect());
      QTimer::singleShot(0, this, [this] {
        if (active)
          handles();
      });
      return false;
    }
    if (event->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
      if (!faceChoices.isEmpty()) {
        clearCandidates();
        showLocalSelection();
      } else if (!candidates.empty()) {
        clearCandidates();
        safe([&] {
          render(false);
          say("已取消候选 · 继续选择实例");
        });
      } else
        safe([&] { group ? escapeGroup() : cancelStep(); });
      return true;
    }
    if (!hoveredFaces.isEmpty() && event->type() == QEvent::Leave) {
      overlay->showAmbiguity();
      hoveredFaces.clear();
      showLocalSelection();
    }
    if (group && candidates.empty() && event->type() == QEvent::Leave) {
      hoverInstances({});
      say("选择实例 · Shift 加选，Ctrl 减选，中键完成");
    }
    auto e = dynamic_cast<QMouseEvent *>(event);
    if (!e)
      return false;
    if (e->type() == QEvent::MouseButtonPress && e->button() == Qt::LeftButton)
      v->vtk_widget_->setFocus(Qt::MouseFocusReason);
    if (rolling || (e->type() == QEvent::MouseButtonPress &&
                    e->button() == Qt::LeftButton && !press &&
                    e->modifiers() == Qt::AltModifier)) {
      if (rolling && e->type() == QEvent::MouseMove) {
        scene->GetActiveCamera()->Roll((e->position().x() - rolling->x()) * 180. /
                                       qMax(1, v->vtk_widget_->width()));
        v->render_window_->Render();
        handles();
      }
      rolling = e->position();
      if (e->type() == QEvent::MouseButtonRelease && e->button() == Qt::LeftButton)
        rolling.reset();
      return true;
    }
    if (pickingSide() && !(e->modifiers() & Qt::AltModifier)) {
      if (e->type() == QEvent::MouseButtonPress &&
          e->button() == Qt::LeftButton && flipSide->isChecked()) {
        int row = -1;
        hit(e->position(), nullptr, nullptr, &row);
        if (row >= 0)
          flipSurface(localList->item(row));
      }
      return e->button() == Qt::LeftButton || e->button() == Qt::MiddleButton;
    }
    if (closestFace && !pickingSide() && !(e->modifiers() & Qt::AltModifier)) {
      if (!faceChoices.isEmpty()) {
        if (e->type() == QEvent::MouseButtonPress) {
          if (e->button() == Qt::RightButton)
            candidateMenu(e->globalPosition().toPoint());
          else if (e->button() == Qt::MiddleButton)
            confirmCandidate();
        }
        return true;
      }
      const bool hover = e->type() == QEvent::MouseMove && !e->buttons();
      if (hover || (e->type() == QEvent::MouseButtonPress &&
                    e->button() == Qt::LeftButton)) {
        int row = -1;
        QList<int> rows;
        hit(e->position(), nullptr, nullptr, &row,
            closestFace->isChecked() ? nullptr : &rows);
        if (rows.empty() && row >= 0)
          rows.append(row);
        if (hover && rows.size() > 1)
          overlay->showAmbiguity(e->position());
        else
          overlay->showAmbiguity();
        if (hover) {
          if (rows != hoveredFaces) {
            hoveredFaces = rows;
            showLocalSelection();
          }
        } else if (rows.size() > 1) {
          hoveredFaces.clear();
          faceChoices = rows;
          pickMods = e->modifiers();
          candidate = 0;
          cycleBar->show();
          showLocalSelection();
        } else if (!rows.empty())
          selectFace(rows.first(), e->modifiers());
        return true;
      }
    }
    if (localList && !(e->modifiers() & Qt::AltModifier)) {
      if (e->type() == QEvent::MouseButtonPress &&
          e->button() == Qt::MiddleButton) {
        form->findChild<QPushButton *>("instanceOk")->click();
        return true;
      }
      if (e->button() == Qt::LeftButton) {
        if (e->type() == QEvent::MouseButtonPress) {
          int row = -1;
          hit(e->position(), nullptr, nullptr, &row);
          if (row >= 0) {
            auto item = localList->item(row);
            if (!(e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier)))
              localList->clearSelection();
            item->setSelected(!(e->modifiers() & Qt::ControlModifier));
            localList->scrollToItem(item);
          }
        }
        return true;
      }
    }
    if (pickDirection || (!choosing && mode >= Translate)) {
      // Pass the complete drag to VTK. Only a short click selects a point.
      if (e->type() == QEvent::MouseButtonPress && e->button() == Qt::LeftButton) {
        press = e->position();
        movedView = false;
      }
      if (press) {
        movedView |= QLineF(*press, e->position()).length() > 4;
        if (e->type() == QEvent::MouseButtonRelease && e->button() == Qt::LeftButton) {
          press.reset();
          if (!movedView && (pickDirection || draft.empty()))
            safe([&] { pickLine(e->position()); });
        }
        QTimer::singleShot(0, this, [this] { if (active) handles(); });
        return false;
      }
      if (e->type() == QEvent::MouseButtonPress &&
          e->button() == Qt::MiddleButton && !pickDirection && !draft.empty())
        accept->click();
      return true;
    }
    if (partitionTargets && e->button() == Qt::MiddleButton &&
        e->type() == QEvent::MouseButtonPress) {
      form->findChild<QPushButton *>("previewInstanceCut")->click();
      return true;
    }
    if ((form && !partitionTargets) || e->modifiers().testFlag(Qt::AltModifier))
      return false;
    if (!candidates.empty() && e->type() == QEvent::MouseButtonPress &&
        e->button() == Qt::MiddleButton) {
      safe([&] { confirmCandidate(); });
      return true;
    }
    if (choosing && e->type() == QEvent::MouseButtonPress &&
        e->button() == Qt::MiddleButton) {
      safe([&] { complete(); });
      return true;
    }
    if (group && e->type() == QEvent::MouseButtonPress &&
        e->button() == Qt::MiddleButton) {
      endPick();
      items->setFocus();
      say("已完成选择 · 请选择移除、替换或添加");
      return true;
    }
    if (!candidates.empty()) {
      if (e->type() == QEvent::MouseButtonPress &&
          e->button() == Qt::RightButton) {
        candidateMenu(e->globalPosition().toPoint());
      }
      return true;
    }
    if (e->type() == QEvent::MouseMove && !press && group) {
      QStringList ids;
      auto r = row(hit(e->position(), nullptr, &ids));
      hoverInstances(ids);
      if (ids.size() > 1) {
        hint->setText(
            QString("预选 … %1 个候选实例 · 单击逐个确认").arg(ids.size()));
        return true;
      }
      hint->setText(r ? "预选 · 实例 " + r->text(0)
                      : "选择实例 · Shift 加选，Ctrl 减选");
    }
    // In idle mode the VTK trackball owns the entire drag. Keep a short
    // click for instance selection and reserve grips and explicit picks.
    if (navigating && press) {
      if (e->type() == QEvent::MouseButtonRelease && e->button() == Qt::LeftButton) {
        const bool click = QLineF(*press, e->position()).length() <= 4;
        navigating = false;
        press.reset();
        if (click)
          safe([&] { selectInstance(hit(e->position()), e->modifiers()); });
      }
      QTimer::singleShot(0, this, [this] { if (active) handles(); });
      return false;
    }
    if (e->type() == QEvent::MouseMove && press) {
      safe([&] {
        if (drag >= 0)
          previewDrag(e->position());
        else {
          overlay->box = QRectF(*press, e->position()).normalized();
          overlay->update();
        }
      });
      return true;
    }
    if (e->button() != Qt::LeftButton)
      return false;
    if (e->type() == QEvent::MouseButtonDblClick && !choosing &&
        !partitionTargets) {
      if (group)
        return true;
      auto r = row(hit(e->position()));
      if (r)
        safe([&] { edit(r); });
      return true;
    }
    if (e->type() == QEvent::MouseButtonPress) {
      press = e->position();
      drag = -1;
      if (!partitionTargets)
        baseline = w->model_session_.revision();
      if (overlay->shown)
        for (int i = 0; i < 6; i++)
          if (QLineF(*press, overlay->grips[i]).length() < 12)
            drag = i;
      navigating = drag < 0 && !choosing && !group && !partitionTargets &&
                   !v->assembly_picking_ && !(e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier));
      return !navigating;
    }
    if (e->type() != QEvent::MouseButtonRelease || !press)
      return false;
    auto start = *press;
    auto end = e->position();
    safe([&] {
      auto moved = QLineF(start, end).length() > 4;
      if (drag >= 0) {
        if (moved) {
          previewDrag(end);
          auto keep = selected;
          storeDraft();
          selected = keep;
        } else
          draft.clear();
      } else if (moved)
        selectBox(QRectF(start, end).normalized(), e->modifiers(),
                  start.x() <= end.x());
      else {
        QStringList matches;
        auto id = hit(end, nullptr, (group || choosing) ? &matches : nullptr);
        if (matches.size() > 1) {
          candidates = matches;
          pickMods = e->modifiers();
          candidate = 0;
          cycleBar->show();
          cycle(0);
        } else
          selectInstance(id, e->modifiers());
      }
    });
    press.reset();
    overlay->box.reset();
    drag = -1;
    draft.clear();
    if (candidates.empty())
      safe([&] { render(false); });
    return true;
  }

public:
  AssemblyWorkflow(MainWindow *parent, QVBoxLayout *center, QVBoxLayout *tools)
      : QObject(parent), w(parent), v(w->viewer_) {
    scene->GradientBackgroundOn();
    scene->SetBackground(.85, .92, .98);
    scene->SetBackground2(.18, .33, .53);
    auto cam = scene->GetActiveCamera();
    cam->ParallelProjectionOn();
    cam->SetPosition(1, -1, .8);
    cam->SetViewUp(0, 0, 1);
    overlay = new Handles(v->vtk_widget_);
    overlay->hide();
    v->vtk_widget_->installEventFilter(this);
    w->part_tree_->installEventFilter(this);
    w->model_tree_->installEventFilter(this);
    prompt = new QWidget;
    auto line = new QHBoxLayout(prompt);
    filter = new QLineEdit;
    filter->setPlaceholderText("部件或实例名");
    filter->setObjectName("assemblyFilter");
    filter->setMaximumWidth(143);
    line->addWidget(filter);
    colors = new QComboBox;
    colors->setObjectName("assemblyColor");
    colors->addItems({"全部颜色", "蓝色", "红色", "绿色", "紫色"});
    line->addWidget(colors);
    auto filterChanged = [this] {
      safe([&] {
        if (form || mode != None)
          closeForm();
        isolated.clear();
        selected.clear();
        syncGroup();
        render();
        say(QString("显示 %1 个实例").arg(hits.size()));
      });
    };
    connect(filter, &QLineEdit::textChanged, this, filterChanged);
    connect(colors, &QComboBox::currentIndexChanged, this, filterChanged);
    hint = new QLabel;
    hint->setObjectName("assemblyHint");
    hint->setWordWrap(true);
    line->addWidget(hint, 1);
    cycleBar = new QWidget;
    auto cycleLayout = new QHBoxLayout(cycleBar);
    cycleLayout->setContentsMargins(0, 0, 0, 0);
    auto addChoice = [&](QString title, QString id, auto action) {
      auto b = new QPushButton(title);
      b->setObjectName(id);
      cycleLayout->addWidget(b);
      connect(b, &QPushButton::clicked, this, [this, action] { safe(action); });
    };
    addChoice("上一个", "candidatePrevious", [this] { cycle(-1); });
    addChoice("下一个", "candidateNext", [this] { cycle(1); });
    addChoice("确定", "candidateAccept", [this] { confirmCandidate(); });
    cycleBar->hide();
    line->addWidget(cycleBar);
    entry = new QLineEdit;
    entry->setMaximumWidth(164);
    entry->setObjectName("assemblyInput");
    line->addWidget(entry);
    connect(entry, &QLineEdit::returnPressed, this,
            [this] { safe([&] { input(); }); });
    auto esc = new QShortcut(QKeySequence(Qt::Key_Escape), prompt);
    connect(esc, &QShortcut::activated, this,
            [this] { safe([&] { cancelStep(); }); });
    auto command = [&](QString text, QString id, auto fn) {
      auto b = new QPushButton(text);
      b->setObjectName(id);
      line->addWidget(b);
      connect(b, &QPushButton::clicked, this, [this, fn] { safe(fn); });
      return b;
    };
    submitPoint = command("输入", "assemblySubmit", [this] { input(); });
    connect(v, &VtkViewer::assembly_camera_changed, this, [this] { handles(); });
    previous = command("上一步", "assemblyPrevious", [this] { back(); });
    accept = command("确定", "assemblyAccept", [this] {
      storeDraft();
      idle();
    });
    entry->installEventFilter(this);
    accept->installEventFilter(this);
    reverse = command("反向", "assemblyFlip", [this] {
      if (byEdge && points.size() == 2) {
        if (mode == Translate)
          points[1] = 2 * points[0] - points[1];
        else
          points.swapItemsAt(0, 1);
        if (!draft.empty())
          input();
        else
          stepPrompt();
      }
    });
    done = new QPushButton("完成");
    done->setObjectName("instanceDone");
    line->addWidget(done);
    cancel = new QPushButton("取消");
    cancel->setObjectName("assemblyCancel");
    line->addWidget(cancel);
    connect(done, &QPushButton::clicked, this, [this] {
      if (choosing)
        safe([&] { complete(); });
    });
    connect(cancel, &QPushButton::clicked, this,
            [this] { safe([&] { cancelStep(); }); });
    center->addWidget(prompt);
    menu = w->menuBar()->addMenu("实例");
    auto tool = [&](QString id, QString title, QString label, auto fn) {
      auto a = menu->addAction(title);
      a->setIconText(label);
      auto b = new QToolButton;
      b->setObjectName(id);
      b->setAutoRaise(true);
      b->setFixedSize(36, 33);
      b->setToolTip(title);
      b->setDefaultAction(a);
      stageCommandIcon(b, "实例 → " + title);
      buttons << b;
      tools->insertWidget(tools->count() - 1, b, 0, Qt::AlignHCenter);
      connect(a, &QAction::triggered, this, [this, fn] {
        if (group)
          group->reject();
        safe(fn);
      });
    };
    if (auto tools = w->findChild<QMenu *>("toolsMenu")) {
      surfaceMenu = tools->addMenu("表面");
      surfaceMenu->setObjectName("assemblySurfaceMenu");
      auto createAction = surfaceMenu->addAction("创建…");
      createAction->setObjectName("createAssemblySurface");
      connect(createAction, &QAction::triggered, this, [this] {
        if (group)
          group->reject();
        safe([this] { createSurface(); });
      });
    }
    tool("instanceCreate", "创建实例…", "创建", [this] { create(); });
    tool("instanceDelete", "删除实例…", "删除", [this] {
      if (!selected.isEmpty())
        deleteInstances(selected);
      else {
        begin(DeleteInstances);
        say("选择要删除的实例 · 中键完成，Esc 取消");
      }
    });
    tool("instanceTranslate", "平移…", "平移", [this] { begin(Translate); });
    tool("instanceRotate", "旋转…", "旋转", [this] { begin(Rotate); });
    tool("instanceMirror", "镜像…", "镜像", [this] { begin(Mirror); });
    tool("instanceLinear", "线性阵列…", "阵列", [this] { begin(Linear); });
    tool("instanceRadial", "圆周阵列…", "圆周", [this] { begin(Radial); });
    tool("instanceSet", "创建集…", "集", [this] { begin(InstanceSet); });
    tool("instancePartition", "切分…", "切分", [this] { partitionDialog(); });
    tool("instanceBuild", "构建装配", "构建", [this] {
      idle();
      check(w->build_assembly_model(false), "装配构建失败，请检查源部件");
      say("装配构建完成 · 已更新实例物理组");
    });
    connect(w->action_undo_, &QAction::triggered, this,
            [this] { safe([&] { replay(false); }); });
    connect(w->action_redo_, &QAction::triggered, this,
            [this] { safe([&] { replay(true); }); });
    connect(w, &MainWindow::modelAboutToChange, this, [this] {
      resetGroup();
      history.clear();
      future.clear();
      cache.clear();
      closeForm();
      QSignalBlocker textGuard(filter), colorGuard(colors);
      filter->clear();
      colors->setCurrentIndex(0);
      isolated.clear();
    });
    connect(w->findChild<QToolButton *>("caeDisplayGroups"),
            &QToolButton::clicked, this, [this] { displayGroup(); });
    tool("instanceIsolate", "隔离或恢复实例", "隔离", [this] {
      if (isolated.isEmpty()) {
        auto id = uid(w->model_tree_->currentItem());
        check(row(id), "请先选择实例");
        isolated = id;
      } else
        isolated.clear();
      idle();
    });
    w->instance_command_ = [this](Row *r) {
      safe([&] {
        w->module_tabs_->setCurrentIndex(5);
        if (r && (mode == Translate || mode == Rotate)) {
          if (choosing && row(uid(r))) {
            selected = {uid(r)};
            complete();
          }
          return;
        }
        if (r && params(r)["type"] == "InstanceSurface")
          selectSurface(r->text(0), uid(r), params(r));
        else if (r)
          edit(r);
        else
          create();
      });
    };
    connect(w->part_tree_, &QTreeWidget::itemClicked, this,
            [this](Row *r, int) {
              if (!active || form)
                return;
              if (!choosing) {
                const auto name = r->data(0, Qt::UserRole + 6).toString();
                if (mode == None && !name.isEmpty())
                  say("装配物理组 · " + name);
                return;
              }
              auto id = r->data(0, Qt::UserRole).toString();
              if (!row(id) || !hits.values().contains(id))
                return;
              auto mods = QApplication::keyboardModifiers();
              if (mods & Qt::ControlModifier)
                selected.remove(id);
              else if (mods & Qt::ShiftModifier)
                selected.insert(id);
              else
                selected = {id};
              safe([&] { selectedMessage(); });
            });
    connect(w->module_tabs_, &QTabBar::currentChanged, this,
            [this](int i) { change(i); });
    connect(w->model_tree_, &QTreeWidget::currentItemChanged, this,
            [this](Row *r) {
              if (active && !busy && !form && !choosing && r &&
                  r->parent() == root()) {
                selected = {uid(r)};
                syncGroup();
                safe([&] { render(false); });
              }
            });
    auto refresh = [this] {
      if (!active || busy)
        return;
      QTimer::singleShot(0, this, [this] {
        if (!active || busy)
          return;
        if (project != w->model_session_.session_id()) {
          scene->RemoveAllViewProps();
          hits.clear();
          project = w->model_session_.session_id();
          resetGroup();
          cache.clear();
          idle();
        } else if (!form && !choosing) {
          if (!row(isolated))
            isolated.clear();
          safe([&] { render(); });
        }
      });
    };
    connect(w->model_tree_->model(), &QAbstractItemModel::rowsRemoved, this,
            refresh);
    connect(w->model_tree_->model(), &QAbstractItemModel::rowsInserted, this,
            refresh);
    change(w->module_tabs_->currentIndex());
  }
};
void MainWindow::setup_assembly_workflow(QVBoxLayout *center,
                                         QVBoxLayout *tools) {
  if (viewer_->vtk_widget_)
    new AssemblyWorkflow(this, center, tools);
}
} // namespace gmp
#endif
