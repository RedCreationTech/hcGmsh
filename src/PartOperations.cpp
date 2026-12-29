#include "StageCommandIcon.h"
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeGeometry.h"
#include "CompositeShellEditor.h"
#include "FeaturePreviewMesh.h"
#include "InstanceBoundary.h"
#include "MachiningProfile.h"
#include "OrphanShell.h"
#include "PlasticEditor.h"
#include "PlasticKeywords.h"
#include "RevolutionButton.h"
#include "RevolutionSection.h"
#include "SectionProfile.h"
#include "ShellSelection.h"
#include "SketchAxis.h"
#include "SketchJunctions.h"
#include "SketchSections.h"
#include "SketchSpline.h"
#include "gmp/GmshPanel.h"
#include "gmp/MainWindow.h"
#include "gmp/ModelTreeAdapter.h"
#include "gmp/MoosePanel.h"
#include "gmp/OccBridge.h"
#include "gmp/PropertyEditor.h"
#include "gmp/VtkViewer.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GCPnts_AbscissaPoint.hxx>
#include <GProp_GProps.hxx>
#include <NCollection_List.hxx>
#include <GeomAPI_ProjectPointOnCurve.hxx>
#include <IntCurvesFace_ShapeIntersector.hxx>
#include <QScopeGuard>
#include <QVTKOpenGLNativeWidget.h>
#include <QtWidgets>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <exception>
#include <gmsh.h>
#include <gp_Lin.hxx>
#include <gp_Pln.hxx>
#include <unordered_set>
#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkCellArray.h>
#include <vtkCellData.h>
#include <vtkCellPicker.h>
#include <vtkDataSetMapper.h>
#include <vtkDataSetSurfaceFilter.h>
#include <vtkExtractCells.h>
#include <vtkFeatureEdges.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkIntArray.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkUnstructuredGrid.h>
#include <vtkVariant.h>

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
// Only a failed geometric dependency can be suppressed. An I/O, meshing,
// session, cancellation or transaction error must always abort the batch.
struct FeatureFailure : std::runtime_error {
  using std::runtime_error::runtime_error;
};
void requireFeature(bool valid, const QString &msg) {
  if (!valid)
    throw FeatureFailure(msg.toStdString());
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
// A shell group can cover several cut faces, in BREP traversal order.
// Earlier projects stored exactly one face per group.
QStringList shellOwners(const QVariantMap &data) {
  const auto owners = tokens(data.value("shell_face_groups").toString());
  const auto groups = tokens(data.value("shell_groups").toString());
  if (owners.empty())
    return groups;
  auto unique = owners;
  unique.removeDuplicates();
  require(unique == groups, "壳面与面组引用不一致，请复核部件");
  return owners;
}

// A slot can leave multiple disconnected faces in one source set. A
// section belongs to the chosen face, even when its siblings share a set.
// Derive its ELSET from the *persisted* BREP, never transient OCC tag order.
struct ShellRegions {
  QStringList names;
  QMap<QString, QStringList> byGroup;
  QMap<QString, QString> reference;
  QMap<QString, QString> byReference;
  QMap<QString, QString> parent;

  void index(const TopoDS_Shape &shape, const QStringList &owners) {
    QHash<QString, int> count;
    for (const auto &g : owners)
      ++count[g];
    names = owners;
    if (count.size() == owners.size())
      return;
    TopTools_IndexedDataMapOfShapeListOfShape faces;
    TopExp::MapShapesAndAncestors(shape, TopAbs_FACE, TopAbs_SOLID, faces);
    TopTools_IndexedMapOfShape free;
    for (TopExp_Explorer it(shape, TopAbs_FACE, TopAbs_SOLID); it.More();
         it.Next())
      free.Add(it.Current());
    require(free.Extent() == owners.size(), "壳面数量变化，请复核源面组");
    for (int i = 0; i < owners.size(); ++i) {
      const auto &g = owners[i];
      if (count.value(g) < 2)
        continue;
      int index = faces.FindIndex(free(i + 1));
      require(index > 0 && faces(index).IsEmpty(), "无法识别独立壳面");
      auto ref = instance_boundary::sidedReference(faces, index, {});
      auto suffix =
          QCryptographicHash::hash(ref.toUtf8(), QCryptographicHash::Sha256)
              .toHex()
              .left(12);
      auto name = g + "_p" + QString::fromLatin1(suffix);
      require(!byReference.contains(ref) && !reference.contains(name) &&
                  !count.contains(name),
              "壳片重合，不能唯一指派截面");
      names[i] = name;
      byGroup[g] << name;
      parent[name] = g;
      reference[name] = ref;
      byReference[ref] = name;
    }
  }

  void bind(QVariantMap &row, const QString &name) const {
    if (reference.contains(name)) {
      row["shell_ref"] = reference.value(name);
      row["shell_group"] = parent.value(name);
    }
  }
};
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
    Origin,
    Edge,
    Sketch,
    Limit,
    Target,
    Cells,
    Method,
    Point,
    Axis,
    Three,
    CsysPoint,
    PlyFrame,
    EdgeFirst,
    OnEdge,
    ExtendFace,
    DatumCut,
    PathFaces,
    PathPoints,
    EdgeSelect,
    EdgePoint,
    Parameter,
    ImprintPreview,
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
  bool keepInternal = false;
  int limit = 0;
  double depth = 10;
  QString operation = "CutExtrude", datum, editingId;
  QStringList editingParentShells;
  std::optional<gp_Pnt> sessionOrigin;
  gp_Pnt supportPoint, targetCenter;
  QVariantList referenceEdge;
  int extent = 0, targetIndex = 0, targetKind = 0;
  double reverseDepth = 10, shellArea = 0;
  int toolMode = machining::Straight;
  double toolValue = 5, toolX = 0, toolY = 0;
  QString loftSection, sweepPath;
  QVariantList sweepHeights;
  QVariantList loftMiddle, contourLimits;
  double axisAngle = 0, loftTilt = 0;
  int machiningAxis = 0;
  RevolutionPitch pitch;
  std::vector<RevolutionContour> rotationContours;

  gp_Ax1 localAxis() const {
    if (!machiningAxis)
      return gp_Ax1(gp_Pnt(toolX, toolY, 0),
                    gp_Dir(-std::sin(axisAngle * machining::radians),
                           std::cos(axisAngle * machining::radians), 0));
    const auto line = profile.entity(machiningAxis);
    require(line && profile.resolve_axis(machiningAxis) > 0, "旋转构造线已失效");
    return gp_Ax1(gp_Pnt(line->p1.x, line->p1.y, 0),
                  gp_Dir(line->p2.x-line->p1.x, line->p2.y-line->p1.y, 0));
  }
  double rotationAngle() const { return -sign() * toolValue; }

  bool fixedProfile = false;
  QComboBox *pathMode, *topology, *shellScope;
  bool drawingPath = false;
  TopoDS_Wire previewSpine;
  bool openSection() const { return shell() || toolMode == machining::Thicken; }
  static QStringList modes() {
    return {"常截面", "拔模", "扭转",     "旋转",  "直线扫掠",
            "放样",   "薄壁", "路径扫掠", "壳加厚"};
  }
  QComboBox *originMode, *planeMode, *referenceAxis;
  QCheckBox *saveOrigin;
  QLineEdit *originInput;
  QDoubleSpinBox *planeOffset;
  QPushButton *usePlane, *confirmOrigin, *useAxis;
  QString restoreMesh;
  QList<gp_Pnt> points;
  QString csysName, csysType;
  QLineEdit *csysInput = nullptr;
  TopoDS_Edge axis;
  QSet<int> selected;
  int hover = 0;
  QPointF cursor;
  QWidget *bar;
  QHBoxLayout *line;
  QLabel *hint;
  QPushButton *back, *done, *create, *pointNormal, *three, *onEdge, *recommend,
      *sets;
  QComboBox *orientation;
  QPointer<QDialog> dialog;
  QPushButton *plyFrameList = nullptr;
  // Keep the three segments separate. A foreshortened axis can coincide
  // with the origin and must not punch a hole in its pick target.
  struct FrameTarget {
    QList<QLineF> shafts;
    QRect label;
    bool contains(QPointF point) const {
      if (label.contains(point.toPoint()))
        return true;
      for (auto axis : shafts) {
        const auto delta = axis.p2() - axis.p1();
        double len2 = QPointF::dotProduct(delta, delta);
        double t =
            len2 > 0
                ? qBound(0.,
                         QPointF::dotProduct(point - axis.p1(), delta) / len2,
                         1.)
                : 0.;
        if (QLineF(axis.pointAt(t), point).length() <= 7.)
          return true;
      }
      return false;
    }
  };
  struct FramePick {
    QPointer<QDialog> editor;
    QPointer<QComboBox> source;
    shell_plies::Frames frames;
    QMap<QString, FrameTarget> targets;
    QString hovered;
  } framePick;
  QList<QToolButton *> partTools, propTools;
  QMenu *shapeMenu, *assignMenu, *matMenu, *secMenu;
  QAction *partition, *datumAction;
  QComboBox *datumList;
  QPushButton *pickDatum;
  QDoubleSpinBox *fraction;
  std::optional<QPointF> dragStart;
  QList<TopoDS_Face> pathFaces;
  QList<TopoDS_Edge> splitEdges;
  QList<gp_Pnt> marks;
  static bool hasPoint(Phase p) {
    return p == CsysPoint || p == Point || p == Three || p == EdgePoint || p == OnEdge ||
           p == PathPoints;
  }
  bool boxPhase() const {
    return phase == Assign || phase == Cells || phase == PathFaces ||
           (phase == EdgeSelect && partitionMethod == "EdgeParameter");
  }
  QStringList groups;
  ShellRegions pieces;
  int regionDim = 3, replaceIndex = -1;
  bool orienting = false;
  enum class ElementDisplay { Off, Shell, Axial, Beam };
  ElementDisplay elementDisplay = ElementDisplay::Off;
  bool directionSetMode = false;
  void selectInViewport() {
    directionSetMode = false;
    dismiss();
    sets->setText("集…");
    selected.clear();
    say("在视口中选择要反向的区域 · 中键反向 · 空选时中键结束");
    if (meshShell())
      shellPrompt(ShellStep::Pick);
    update();
  }
  void rejectForm() {
    if (elementDisplay != ElementDisplay::Off && phase == Assign && dialog)
      selectInViewport();
    else
      cancel();
  }
  vtkSmartPointer<vtkUnstructuredGrid> directionGrid;
  QList<vtkSmartPointer<vtkActor>> directionActors;
  QList<QPair<vtkSmartPointer<vtkActor>, int>> hiddenActors;
  QVector<int> shellFaceIndex;
  qint64 directionRevision = -1;
  enum class PropertyQuery { Inactive, Sections, Materials, Beams };
  PropertyQuery propertyQuery = PropertyQuery::Inactive;
  QVariantList editingRecords;
  TopTools_IndexedMapOfShape regions;
  // An orphan mesh has numbered volume entities but no CAD shape.
  bool orphan = false;
  int regionCount() const {
    if (orphan)
      return groups.size();
    return regionDim == 3 ? solids.Extent() : regions.Extent();
  }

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
    pickLayer = 0;
    hover = 0;
    plyFrameList->setVisible(p == PlyFrame);
    bar->setVisible(p != Idle && p != Sketch);
    back->setVisible(p == CsysPoint || p == Origin || p == Edge || p == Target || p == Axis ||
                     p == OnEdge || p == Preview || p == Three || p == Limit ||
                     p == Point || p == EdgeFirst);
    if ((p == Cells && (shellSelection || pickingBodies)) || p == ExtendFace ||
        p == DatumCut || p == PathPoints || p == EdgePoint || p == Parameter ||
        p == ImprintPreview || (p == Method && solids.Extent() > 1))
      back->show();
    dragStart.reset();
    done->setVisible(p == Assign || boxPhase());
    fraction->setVisible(p == Parameter);
    datumList->clear();
    if (p == DatumCut || p == Axis || hasPoint(p)) {
      QString type = p == DatumCut ? "Plane" : p == Axis ? "Axis" : "Point";
      for (auto row : rows(root("Datums"))) {
        auto data = dataOf(row);
        if (data["owner_id"] != owner)
          continue;
        if (p == CsysPoint && data["type"] == "Csys")
          datumList->addItem(row->text(0) + " · 原点", data);
        else if (data["type"] == type)
          datumList->addItem(row->text(0), data);
      }
      if (p == Axis)
        for (auto name : {"X", "Y", "Z"})
          datumList->addItem(QString(name) + " 轴");
      if (p == DatumCut)
        for (auto name : {"XY", "YZ", "XZ"})
          datumList->addItem(QString(name) + " 基准面");
    }
    datumList->setVisible(datumList->count());
    pickDatum->setVisible(datumList->count());
    sets->setVisible(p == Assign);
    sets->setText(elementDisplay != ElementDisplay::Off && directionSetMode
                      ? "在视口中选择" : "集…");
    topology->setVisible(p == Assign && mixed() && elementDisplay == ElementDisplay::Off);
    bool fragments = p == Assign && regionDim == 2 && !pieces.byGroup.isEmpty();
    shellScope->setVisible(fragments);
    if (fragments)
      shellScope->setCurrentIndex(0);
    if (topology->isVisible()) {
      QSignalBlocker block(topology);
      topology->setCurrentIndex(regionDim == 2 ? 1 : 0);
    }
    create->setVisible(p == Preview || p == ImprintPreview || p == Parameter);
    for (auto b : {pointNormal, three, onEdge, recommend})
      b->setVisible(p == Method);
    orientation->setVisible(p == Edge);
    referenceAxis->setVisible(p == Edge);
    useAxis->setVisible(p == Edge);
    pathMode->setVisible(p == Face && (toolMode == machining::Guided ||
                                       toolMode == machining::Sweep));
    originMode->setVisible(p == Face);
    csysInput->setVisible(p == CsysPoint);
    originInput->setVisible(p == Origin);
    saveOrigin->setVisible(p == Origin);
    confirmOrigin->setVisible(p == Origin);
    planeMode->setVisible(p == Face);
    planeOffset->setVisible(p == Face && planeMode->currentIndex() > 0 &&
                            planeMode->currentIndex() < 4);
    usePlane->setVisible(p == Face && planeMode->currentIndex() > 0);
    if (p == Face || p == Target || p == ExtendFace || p == Cells)
      parentWidget()->setFocus(Qt::OtherFocusReason);
    shellPrompt(ShellStep::Pick);
    if (!message.isEmpty())
      say(message);
    raise();
    update();
  }
  bool showingRelations = false;
  QList<TopoDS_Edge> relatedEdges;
  void clearRelations() {
    if (!showingRelations)
      return;
    showingRelations = false;
    relatedEdges.clear();
    update();
  }
  bool shellSelection = false;
  bool pickingBodies = false;
  QStringList bodyTargets;
  int pickLayer = 0;
  QPointF layerPoint;
  QList<QSet<int>> selectionHistory;
  QList<TopoDS_Shape> missingShapes;
  vtkSmartPointer<vtkActor> missingActor;
  QList<vtkSmartPointer<vtkActor>> detachedSources;
  int priorOffsetMode = 0;
  void cancel() {
    framePick = {};
    if (elementDisplay != ElementDisplay::Off) {
      const bool reload = meshShell() && v->mesh_grid_ == directionGrid &&
                          v->current_file() != file &&
                          dataOf(part())["mesh"] == file;
      referenceLabel = 0;
      if (shellMesh.curved || !shellMesh.solidCells.empty())
        vtkMapper::SetResolveCoincidentTopology(priorOffsetMode);
      shellMesh = {};
      shellSelectionState = {};
      if (shellToolbar)
        shellToolbar->hide();
      directionSetMode = false;
      elementDisplay = ElementDisplay::Off;
      clearDirectionActors();
      directionGrid = nullptr;
      shellFaceIndex.clear();
      for (const auto &[actor, visible] : std::as_const(hiddenActors))
        actor->SetVisibility(visible);
      hiddenActors.clear();
      for (const auto &actor : std::as_const(detachedSources)) {
        if ((actor == v->actor_ || actor == v->part_edges_ ||
             actor == v->nodes_actor_ || actor == v->outline_actor_) &&
            !v->renderer_->HasViewProp(actor))
          v->renderer_->AddActor(actor);
      }
      detachedSources.clear();
      if (reload) {
        vtkNew<vtkCamera> camera;
        camera->DeepCopy(v->renderer_->GetActiveCamera());
        v->set_mesh_file(file);
        v->renderer_->GetActiveCamera()->DeepCopy(camera);
      }
      v->render_window_->Render();
    }
    missingShapes.clear();
    if (missingActor) {
      v->renderer_->RemoveActor(missingActor);
      missingActor = nullptr;
      vtkMapper::SetResolveCoincidentTopology(priorOffsetMode);
      v->render_window_->Render();
    }
    if (orphan && v->selection_.has_preview())
      v->preview_mesh_entity(-1, -1);
    clearRelations();
    shellSelection = false;
    pickingBodies = false;
    selectionHistory.clear();
    replaceIndex = -1;
    editingRecords.clear();
    orienting = false;
    propertyQuery = PropertyQuery::Inactive;
    previewAxes.clear();
    previewShellFrames.clear();
    csysName.clear();
    csysType.clear();
    dismiss();
    editingId.clear();
    editingParentShells.clear();
    if (replacingFailed && failed && rebuildLabel)
      displayRebuild(true);
    replacingFailed = false;
    if (!restoreMesh.isEmpty()) {
      auto mesh = restoreMesh;
      restoreMesh.clear();
      if (QFileInfo::exists(mesh)) {
        v->set_mesh_file(mesh);
        v->set_part_presentation(true);
      }
    }
    selected.clear();
    points.clear();
    face.Nullify();
    axis.Nullify();
    dragStart.reset();
    pathFaces.clear();
    splitEdges.clear();
    marks.clear();
    phaseTo(Idle);
  }
  bool load(bool allowNonSolid = false, Row *explicitPart = nullptr,
            bool meshProperty = false, bool present = true) {
    siteCache.clear();
    poleCache.clear();
    solidSiteCache.clear();
    orphan = false;
    auto active = explicitPart ? explicitPart : w->active_part_item();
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
    pieces = {};
    owner = keyOf(active);
    auto d = dataOf(active);
    QString path = d["brep"].toString();
    auto mesh = d["mesh"].toString();
    if (!mesh.isEmpty() && !QFileInfo(mesh).isFile() && !w->project_path_.isEmpty()) {
      auto owned = QFileInfo(path).dir().filePath(QFileInfo(mesh).fileName());
      if (QFileInfo(owned).isFile())
        mesh = owned;
    }
    if (d["type"] == "OrphanMesh") {
      shape.Nullify();
      solids.Clear();
      regions.Clear();
      if (!meshProperty || !QFileInfo(mesh).isFile()) {
        say(meshProperty ? "找不到独立网格" : "独立网格没有可编辑的几何特征");
        return false;
      }
      if (v->current_file() != mesh)
        v->set_mesh_file(mesh);
      if (!v->mesh_grid_ || v->current_file() != mesh)
        return false;
      groups = tokens(d["cell_groups"].toString());
      file = mesh;
      regionDim = 3;
      orphan = true;
      return true;
    }
    if (!QFileInfo(path).isFile() || !QFileInfo(mesh).isFile()) {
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
    regions.Clear();
    regionDim =
        solids.Extent()
            ? 3
            : d.value("region_dim",
                      TopExp_Explorer(shape, TopAbs_FACE).More() ? 2 : 1)
                  .toInt();
    if (regionDim != 3)
      TopExp::MapShapes(shape, regionDim == 2 ? TopAbs_FACE : TopAbs_EDGE,
                        regions);
    if (!regionCount() || (!allowNonSolid && regionDim != 3 &&
                           w->module_tabs_->currentIndex() != 2)) {
      say("所选部件没有可用实体");
      return false;
    }
    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    span = box.CornerMin().Distance(box.CornerMax());
    groups =
        tokens(d[regionDim == 3 ? "cell_groups" : "region_groups"].toString());
    if (regionDim == 3 && !d.value("shell_groups").toString().isEmpty()) {
      try {
        pieces.index(shape, shellOwners(d));
      } catch (const std::exception &e) {
        pieces = {};
        say(QString::fromUtf8(e.what()));
        return false;
      }
    }
    if (!present)
      return true;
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
  TopoDS_Face pickFace(QPointF p, gp_Pnt *hit = nullptr) const {
    auto a = unproject(p, 0);
    gp_Lin ray(a, gp_Vec(a, unproject(p, 1)));
    IntCurvesFace_ShapeIntersector pick;
    pick.Load(shape, 1e-7);
    pick.Perform(ray, 0, 1e10);
    if (!pick.IsDone() || !pick.NbPnt())
      return {};
    const int layer = QLineF(p, layerPoint).length() < 5 ? pickLayer : 0;
    const int k = 1 + layer % pick.NbPnt();
    if (hit)
      *hit = pick.Pnt(k);
    return pick.Face(k);
  }
  int cellAt(QPointF p) const {
    if (orphan) {
      vtkNew<vtkCellPicker> picker;
      picker->PickFromListOn();
      picker->AddPickList(v->actor_);
      auto size = v->render_window_->GetSize();
      if (!picker->Pick(p.x() * size[0] / width(),
                        size[1] - 1 - p.y() * size[1] / height(), 0,
                        v->renderer_))
        return 0;
      auto mesh = picker->GetDataSet();
      auto ids = mesh ? mesh->GetCellData()->GetArray("phys_id") : nullptr;
      auto i = picker->GetCellId();
      int tag = ids && i >= 0 && i < ids->GetNumberOfTuples()
                    ? int(ids->GetTuple1(i))
                    : 0;
      return tag > 0 && tag <= groups.size() ? tag : 0;
    }
    if (regionDim == 1)
      return regions.FindIndex(edgeAt(p));
    if (regionDim == 2)
      return regions.FindIndex(pickFace(p));
    auto f = pickFace(p);
    if (f.IsNull())
      return 0;
    for (int i = 1; i <= solids.Extent(); ++i)
      for (TopExp_Explorer it(solids(i), TopAbs_FACE); it.More(); it.Next())
        if (it.Current().IsSame(f))
          return i;
    return 0;
  }
  QPolygonF projectedEdge(const TopoDS_Edge &e) const {
    QPolygonF poly;
    BRepAdaptor_Curve c(e);
    int steps = c.GetType() == GeomAbs_Line ? 1 : 64;
    for (int i = 0; i <= steps; ++i)
      poly << project(
          c.Value(c.FirstParameter() +
                  (c.LastParameter() - c.FirstParameter()) * i / steps));
    return poly;
  }
  TopoDS_Edge edgeAt(QPointF p) const {
    TopoDS_Edge best;
    double dist = 13;
    for (TopExp_Explorer it(shape, TopAbs_EDGE); it.More(); it.Next()) {
      auto e = TopoDS::Edge(it.Current());
      if (phase != Assign && phase != EdgeFirst && phase != EdgeSelect &&
          BRepAdaptor_Curve(e).GetType() != GeomAbs_Line)
        continue;
      auto line = projectedEdge(e);
      for (int i = 1; i < line.size(); ++i) {
        auto a = line[i - 1], b = line[i];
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
    }
    return best;
  }
  std::optional<gp_Pnt> pointAt(QPointF p) const {
    std::optional<gp_Pnt> best;
    double dist = 14;
    for (TopExp_Explorer it((phase == OnEdge || phase == EdgePoint)
                                ? static_cast<const TopoDS_Shape &>(axis)
                                : shape,
                            TopAbs_EDGE);
         it.More(); it.Next()) {
      if (BRep_Tool::Degenerated(TopoDS::Edge(it.Current())))
        continue;
      BRepAdaptor_Curve c(TopoDS::Edge(it.Current()));
      if (c.GetType() == GeomAbs_Circle && phase != OnEdge &&
          phase != EdgePoint && phase != Origin) {
        auto pt = c.Circle().Location();
        auto d = QLineF(project(pt), p).length();
        if (d < dist) {
          dist = d;
          best = pt;
        }
      }
      for (double f : {0., .5, 1.}) {
        auto pt = curvePoint(TopoDS::Edge(it.Current()), f);
        auto d = QLineF(project(pt), p).length();
        if (d < dist) {
          dist = d;
          best = pt;
        }
      }
    }
    if (phase == CsysPoint) {
      for (auto row : rows(root("Datums"))) {
        const auto data = dataOf(row);
        if (data["owner_id"] != owner || data["type"] != "Csys" ||
            data["point"].toList().size() != 3)
          continue;
        gp_Pnt candidate(coords(data["point"]));
        const auto d = QLineF(project(candidate), p).length();
        if (d < dist) {
          best = candidate;
          dist = d;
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
  // Display the defining reference basis. R/θ/φ here label the datum at
  // creation, not a material orientation evaluated at an integration point.
  struct CsysLabel {
    QPoint anchor;
    QString text;
    QColor color;
    FrameTarget *target = nullptr;
  };
  void drawCsys(QPainter &p, const gp_Ax3 &basis, const QString &type,
                const QString &name, bool temporary, QRegion &used,
                QList<CsysLabel> &labels, FrameTarget *target = nullptr,
                bool hoverTarget = false) const {
    p.save();
    const auto center = project(basis.Location());
    const auto color =
        (temporary || hoverTarget) ? QColor("#ffe26d") : QColor("#e4f4ff");
    // Size in screen space even when the project has just been reopened
    // and no geometry operation has populated the part span yet.
    double extent = 0;
    for (const auto &dir : {basis.XDirection(), basis.YDirection(), basis.Direction()})
      extent = std::max(extent, QLineF(center, project(basis.Location().Translated(
                                                  gp_Vec(dir)))).length());
    if (!(extent > 1.e-12) || !rect().adjusted(-80, -80, 80, 80).contains(center.toPoint())) {
      p.restore();
      return;
    }
    const double shaft = 62. / extent;
    p.setPen(QPen(color, 2));
    p.setBrush(QColor("#1d334b"));
    p.drawEllipse(center, 4, 4);
    labels.append(
        {center.toPoint(), name + (temporary ? " · 预览" : ""), color, target});
    auto arrow = [&](const gp_Dir &direction, QString text, QColor ink) {
      const auto tip = project(basis.Location().Translated(gp_Vec(direction) * shaft));
      const QLineF axis(center, tip);
      if (target)
        target->shafts << axis;
      used += QRect(center.toPoint(), tip.toPoint()).normalized().adjusted(-5, -5, 5, 5);
      used += QRect(tip.toPoint() - QPoint(2, 16), QSize(20, 20));
      p.setPen(QPen(QColor("#14283b"), 4));
      p.drawLine(axis);
      p.setPen(QPen(hoverTarget ? color : ink, hoverTarget ? 3 : 2));
      p.drawLine(axis);
      if (axis.length() < 4)
        p.drawEllipse(tip, 3, 3);
      else {
        QLineF head(tip, center);
        head.setLength(std::min(7., .35 * axis.length()));
        for (double side : {-25., 25.}) {
          head.setAngle(axis.angle() + 180 + side);
          p.drawLine(head);
        }
      }
      p.setPen(QColor("#14283b"));
      p.drawText(tip + QPointF(5, -1), text);
      p.setPen(ink);
      p.drawText(tip + QPointF(4, -2), text);
    };
    bool rect = type == "RECTANGULAR";
    arrow(basis.XDirection(), rect ? "X" : "R", QColor("#ff836c"));
    arrow(basis.YDirection(), rect ? "Y" : "θ", QColor("#a0ff76"));
    arrow(basis.Direction(), type == "SPHERICAL" ? "φ" : "Z", QColor("#72e4ff"));
    p.restore();
  }
  void drawSystems(QPainter &p, const QString &partId) const {
    QRegion used;
    QList<CsysLabel> labels;
    for (auto row : rows(root("Datums"))) {
      const auto data = dataOf(row);
      if (data["type"] != "Csys" || data["owner_id"] != partId)
        continue;
      try {
        gp_Ax3 basis(gp_Pnt(coords(data["point"])), gp_Dir(coords(data["direction"])),
                     gp_Dir(coords(data["x_axis"])));
        drawCsys(p, basis, data.value("coordinate_system", "RECTANGULAR").toString(),
                 row->text(0), false, used, labels);
      } catch (const Standard_Failure &) {
        // Skip damaged datums without losing subsequent valid systems.
      } catch (const std::exception &) {
      }
    }
    if (phase == CsysPoint)
      drawCsys(p, referenceCsys(), csysType, csysName, true, used, labels);

    drawCsysLabels(p, used, labels);
  }
  void drawCsysLabels(QPainter &p, QRegion &used, const QList<CsysLabel> &labels) const {
    // Place names after all shafts so a nearby system cannot obscure text.
    p.save();
    for (auto it = labels.crbegin(); it != labels.crend(); ++it) {
      auto box = p.fontMetrics().boundingRect(it->text).adjusted(-5, -3, 5, 3);
      bool placed = false;
      for (int gap = 9; !placed && gap < 160; gap += 17) {
        for (auto offset : {QPoint(gap, gap), QPoint(-gap - box.width(), gap),
                            QPoint(gap, -gap - box.height()),
                            QPoint(-gap - box.width(), -gap - box.height())}) {
          box.moveTopLeft(it->anchor + offset);
          if (rect().contains(box) && !used.intersects(box)) {
            placed = true;
            break;
          }
        }
      }
      if (!placed)
        continue;
      if (it->target)
        it->target->label = box;
      used += box.adjusted(-3, -3, 3, 3);
      p.setPen(QPen(it->color, 1, Qt::DotLine));
      p.drawLine(it->anchor, box.center());
      p.fillRect(box, QColor(22, 42, 65, 240));
      p.drawText(box, Qt::AlignCenter, it->text);
    }
    p.restore();
  }
  struct AxisLabel {
    QLineF shaft;
    QString text;
    QColor color;
  };
  struct AxisSite {
    bool primary;
    QList<AxisLabel> labels;
  };
  struct OrientationOverlay {
    QList<AxisSite> sites;
    QRegion samples;
    QRegion used;
    QList<QLineF> marks;
    QList<CsysLabel> labels;
  };
  // Place numeric labels only after all regions are painted. A later
  // shell face must not obscure the text of an earlier neighbour.
  void drawOrientationLabels(QPainter &p, OrientationOverlay &overlay) const {
    if (overlay.marks.isEmpty() && overlay.sites.isEmpty())
      return;
    p.save();
    for (const auto &line : overlay.marks) {
      const auto at = line.center();
      for (const auto &pen : {QPen(QColor("#fff4d9"), 4), QPen(QColor("#a7230d"), 2)}) {
        p.setPen(pen);
        p.drawLine(line);
        p.drawLine(at - QPointF(4, 4), at + QPointF(4, 4));
        p.drawLine(at - QPointF(4, -4), at + QPointF(4, -4));
      }
    }
    p.restore();
    const auto shafts = overlay.used;
    drawCsysLabels(p, overlay.used, overlay.labels);
    QRegion textBounds = overlay.used - shafts;
    p.save();
    const QRect viewport = rect().adjusted(2, 2, -2, -2);
    const auto metrics = p.fontMetrics();
    QList<QPair<QRect, AxisLabel>> placedLabels;
    // Reserve a complete set of axis numbers for a site or none of them.
    // The first site of each region gets priority over extra samples.
    auto position = [&](const AxisLabel &axis, bool primary) {
      const auto tip = axis.shaft.p2();
      if (!viewport.contains(tip.toPoint()))
        return QRect();
      const int w = metrics.horizontalAdvance(axis.text) + 8;
      const int h = metrics.height() + 4;
      QRect box(0, 0, w, h);
      const double angle = axis.shaft.angle();
      for (int radius = 5; radius <= (primary ? 100 : 42); radius += 8) {
        for (double offset : {0., 30., -30., 60., -60., 90., -90., 120., -120., 150., -150., 180.}) {
          const auto unit = QLineF::fromPolar(1, angle + offset).p2();
          box.moveCenter((tip + unit * (radius + .5 *
              (std::abs(unit.x()) * w + std::abs(unit.y()) * h))).toPoint());
          if (viewport.contains(box) && !overlay.used.intersects(box))
            return box;
        }
      }
      return QRect();
    };
    for (bool primary : {true, false}) {
      for (const auto &site : std::as_const(overlay.sites)) {
        if (site.primary != primary)
          continue;
        const auto begin = placedLabels.size();
        const auto saved = overlay.used;
        for (const auto &axis : site.labels) {
          auto box = position(axis, primary);
          if (box.isEmpty()) {
            placedLabels.resize(begin);
            overlay.used = saved;
            break;
          }
          overlay.used += box.adjusted(-2, -2, 2, 2);
          placedLabels.append({box, axis});
        }
      }
    }
    for (const auto &entry : std::as_const(placedLabels))
      textBounds += entry.first;
    // Clip leaders out of other labels and draw text last.
    p.setClipRegion(QRegion(viewport) - textBounds, Qt::IntersectClip);
    for (const auto &[box, axis] : std::as_const(placedLabels)) {
      const QLineF leader(axis.shaft.p2(), box.center());
      if (leader.length() > std::max(box.width(), box.height())) {
        p.setPen(QPen(axis.color, 1));
        p.drawLine(leader);
      }
    }
    p.restore();
    p.save();
    for (const auto &[box, axis] : std::as_const(placedLabels)) {
      p.fillRect(box, QColor("#112236"));
      p.setPen(axis.color);
      p.drawText(box, Qt::AlignCenter, axis.text);
    }
    p.restore();
  }
  void paintEvent(QPaintEvent *) override {
    if (phase == PlyFrame) {
      drawPlyFrames();
      return;
    }
    const bool markFailure =
        phase == Idle && failed && w->module_tabs_->currentIndex() == 1 &&
        failed->owner == owner &&
        failed->session == w->model_session_.session_id() &&
        failed->revision == w->model_session_.revision() &&
        rebuildLabel->isVisible();
    if (phase == Idle && !markFailure && !showingRelations &&
        root("Datums") && root("Datums")->childCount() &&
        w->module_tabs_->currentIndex() == 1 && v->renderer_ &&
        !v->current_file().isEmpty()) {
      for (auto r : rows(root("Parts"))) {
        if (dataOf(r)["mesh"].toString() == v->current_file()) {
          QPainter p(this);
          p.setRenderHint(QPainter::Antialiasing);
          drawSystems(p, keyOf(r));
          break;
        }
      }
      return;
    }
    if ((!meshShell() && shape.IsNull()) || !v->renderer_ ||
        (w->module_tabs_->currentIndex() != 2 && phase == Idle &&
         !markFailure && !showingRelations))
      return;
    if (!part() || dataOf(part())[meshShell() ? "mesh" : "brep"].toString() != file)
      return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    try {
      if (elementDisplay != ElementDisplay::Off) {
        paintElementDirections(p);
        return;
      }
      if (!missingShapes.isEmpty()) {
        p.setBrush(QColor(255, 68, 36, 75));
        for (const auto &region : missingShapes) {
          p.setPen(QPen(QColor("#ed391c"), region.ShapeType() == TopAbs_EDGE ? 6 : 3));
          if (region.ShapeType() == TopAbs_EDGE)
            p.drawPolyline(projectedEdge(TopoDS::Edge(region)));
          else
            for (TopExp_Explorer face(region, TopAbs_FACE); face.More(); face.Next())
              p.drawPath(outline(TopoDS::Face(face.Current())));
        }
        return;
      }
      if (showingRelations) {
        p.setPen(QPen(QColor("#ffab32"), 2));
        for (const auto &edge : relatedEdges)
          p.drawPolyline(projectedEdge(edge));
        return;
      }
      if (markFailure) {
        const auto at = project(failed->point);
        p.setPen(QPen(QColor("#ff6347"), 3));
        p.drawEllipse(at, 9, 9);
        p.drawLine(at - QPointF(15, 0), at + QPointF(15, 0));
        p.drawLine(at - QPointF(0, 15), at + QPointF(0, 15));
        if (!failed->edge.IsNull())
          p.drawPolyline(projectedEdge(failed->edge));
        const QString text = failed->edgeFailure ? "原定向边" : "原支承位置";
        QRectF tag(at + QPointF(14, -34), QSizeF(100, 25));
        tag.moveLeft(qBound(0., tag.left(), qMax(0., width() - tag.width())));
        tag.moveTop(qBound(0., tag.top(), qMax(0., height() - tag.height())));
        p.fillRect(tag, QColor("#a23620"));
        p.setPen(Qt::white);
        p.drawText(tag, Qt::AlignCenter, text);
        return;
      }
      if (phase == Sketch || phase == Edge || phase == Origin) {
        p.setPen(QPen(QColor("#f4c754"), 2));
        p.setBrush(QColor(255, 200, 30, 24));
        if (!face.IsNull())
          p.drawPath(outline(face, phase == Sketch));
        if (phase == Origin) {
          if (auto pt = pointAt(cursor))
            p.drawEllipse(project(*pt), 6, 6);
        } else if (phase == Edge) {
          p.setBrush(QColor("#ff8833"));
          p.drawEllipse(project(origin), 5, 5);
          auto edge = edgeAt(cursor);
          if (!edge.IsNull()) {
            BRepAdaptor_Curve c(edge);
            p.setPen(QPen(QColor("#fa6648"), 4));
            p.drawLine(project(c.Value(c.FirstParameter())),
                       project(c.Value(c.LastParameter())));
          }
        } else {
          auto at = project(gp_Pnt());
          p.setPen(QPen(QColor("#e93527"), 2));
          p.drawLine(at, at + QPointF(40, 0));
          p.drawText(at + QPointF(44, 4), "U");
          p.setPen(QPen(QColor("#98ff99"), 2));
          p.drawLine(at, at - QPointF(0, 40));
          p.drawText(at + QPointF(-4, -44), "V");
          p.setPen(QColor("#fff6ac"));
          p.drawText(14, 24,
                     QString("原点 (%1, %2, %3)   法向 (%4, %5, %6)")
                         .arg(origin.X())
                         .arg(origin.Y())
                         .arg(origin.Z())
                         .arg(n.X())
                         .arg(n.Y())
                         .arg(n.Z()));
        }
        return;
      }
      if (phase == Limit || phase == Target) {
        p.setPen(QPen(QColor("#ffe064"), 2.5));
        auto screenPoint = [&](gp_Pnt local) {
          return project(world(local.X(), local.Y()).Translated(gp_Vec(n)*local.Z()));
        };
        const bool rotating = toolMode == machining::Revolve;
        for (auto &e : profile.profile_entities()) {
          gp_Trsf tilt;
          if (rotating && pitch.normal)
            for (const auto &contour : rotationContours)
              if (std::find(contour.entities.begin(), contour.entities.end(), e.id) != contour.entities.end())
                tilt = contour.section.tilt((rotationAngle() > 0 ? 1 : -1) * pitch.advance);
          auto projected = [&](double x, double y) {
            return screenPoint(gp_Pnt(x,y,0).Transformed(tilt));
          };
          if (e.type == SketchEntityType::Line)
            p.drawLine(projected(e.p1.x, e.p1.y),
                       projected(e.p2.x, e.p2.y));
          else if (e.type == SketchEntityType::Spline) {
            QPolygonF poly;
            for (int i = 0; i <= 24 * spline::spans(e); ++i) {
              auto pt = spline::at(e, i / 24.);
              poly << projected(pt.x(), pt.y());
            }
            p.drawPolyline(poly);
          } else {
            QPolygonF poly;
            double a = e.start_angle, b = e.end_angle;
            if (b <= a)
              b += 2 * M_PI;
            for (int i = 0; i <= 64; i++) {
              double t = a + (b - a) * i / 64;
              poly << projected(e.center.x + e.radius * cos(t),
                                    e.center.y + e.radius * sin(t));
            }
            p.drawPolyline(poly);
          }
        }
        auto arrow = [&](double sense, QColor color) {
          QLineF line(project(origin), project(origin.Translated(
                                           gp_Vec(n) * span * .31 * sense)));
          p.setPen(QPen(color, 4));
          if (line.length() < 5) {
            p.drawEllipse(line.p1(), 7, 7);
            p.drawText(line.p1() + QPointF(12, 0), sense > 0 ? "+N" : "−N");
            return;
          }
          p.drawLine(line);
          for (double delta : {-25., 25.})
            p.drawLine(QLineF::fromPolar(16, line.angle() + 180 + delta)
                           .translated(line.p2()));
        };
        if (rotating && !rotationContours.empty()) {
          const auto &section = rotationContours.front().section;
          const auto direction = gp_Vec(localAxis().Direction());
          const auto foot = section.center.Translated(-section.radial);
          const auto reach = direction * span * .42;
          p.setPen(QPen(QColor("#6effea"), 2, Qt::DashDotLine));
          p.drawLine(screenPoint(foot.Translated(-reach)), screenPoint(foot.Translated(reach)));
          auto directed = [&](QPolygonF path, QColor color) {
            p.setPen(QPen(color, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(path);
            for (int i = path.size()-2; i >= 0; --i) {
              QLineF line(path.last(), path[i]);
              if (line.length() < 7) continue;
              for (double delta : {-25., 25.})
                p.drawLine(QLineF::fromPolar(13, line.angle()+delta).translated(line.p1()));
              break;
            }
          };
          QPolygonF arc;
          gp_Ax1 rotation(foot, gp_Dir(direction));
          for (int i = 0; i <= 32; ++i)
            arc << screenPoint(section.center.Rotated(rotation, (rotationAngle()>0 ? 1 : -1)*1.7*i/32.));
          directed(arc, QColor("#ffab28"));
          if (pitch.advance)
            directed(QPolygonF() << screenPoint(foot)
                                 << screenPoint(foot.Translated(pitch.advance>0 ? reach : -reach)),
                     QColor("#40f6ff"));
        }
        if (toolMode == machining::Guided && !previewSpine.IsNull()) {
          p.setPen(QPen(QColor("#6effea"), 3, Qt::DashLine));
          for (TopExp_Explorer it(previewSpine, TopAbs_EDGE); it.More();
               it.Next())
            p.drawPolyline(projectedEdge(TopoDS::Edge(it.Current())));
        }
        if (!rotating) arrow(sign(), flip ? QColor("#41e6ff") : QColor("#ff5945"));
        if (extent)
          arrow(-sign(), QColor("#98f48d"));
        if (phase == Target) {
          auto f = pickFace(cursor);
          p.setPen(QPen(QColor("#64ffc6"), 2));
          p.setBrush(QColor(55, 240, 185, 65));
          if (!f.IsNull())
            p.drawPath(outline(f));
        }
        return;
      }
      if (phase == Preview && curvedPartition()) {
        p.setPen(QPen(QColor("#ffd65a"), 2));
        auto kind = partitionSpec["surface_kind"].toString();
        gp_Ax3 a(planePoint, planeNormal);
        double r = partitionSpec["surface_radius"].toDouble();
        double t = gp_Vec(planePoint, center(shape)).Dot(planeNormal);
        for (int k = -4; k <= 4; k++) {
          double h = t + k * span * .14, rad = r;
          if (kind == "Sphere") {
            h = k * r * .24;
            rad = std::sqrt(r * r - h * h);
          }
          if (kind == "Cone") {
            if (h < 0)
              continue;
            rad = h * r;
          }
          QPolygonF ring;
          for (int j = 0; j <= 64; ++j) {
            double angle = j * 6.283185307179586 / 64;
            ring << project(planePoint.Translated(
                gp_Vec(planeNormal) * h +
                gp_Vec(a.XDirection()) * (rad * std::cos(angle)) +
                gp_Vec(a.YDirection()) * (rad * std::sin(angle))));
          }
          p.drawPolyline(ring);
        }
      } else if (phase == Preview) {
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
      if (phase == CsysPoint)
        drawSystems(p, owner);
      if (hasPoint(phase) || phase == Axis || phase == EdgeFirst ||
          phase == EdgeSelect || phase == Parameter || phase == PathFaces ||
          phase == ImprintPreview) {
        p.setPen(QPen(QColor("#ffff6c"), 3));
        p.setBrush(Qt::NoBrush);
        for (const auto &f : pathFaces)
          p.drawPath(outline(f));
        for (const auto &e : splitEdges) {
          auto poly = projectedEdge(e);
          p.drawPolyline(poly);
          QLineF tip(poly.last(), poly[poly.size() - 2]);
          if (tip.length() > 0) {
            tip.setLength(10);
            auto angle = QLineF(poly[poly.size() - 2], poly.last()).angle();
            for (int s : {-1, 1}) {
              tip.setAngle(angle + 180 + s * 26);
              p.drawLine(tip);
            }
          }
        }
        if (phase == OnEdge || phase == EdgePoint)
          p.drawPolyline(projectedEdge(axis));
        if (phase == PathFaces) {
          auto f = pickFace(cursor);
          if (!f.IsNull())
            p.drawPath(outline(f));
        }
        if (phase == Axis || phase == EdgeFirst || phase == EdgeSelect) {
          auto e = edgeAt(cursor);
          if (!e.IsNull())
            p.drawPolyline(projectedEdge(e));
        } else if (hasPoint(phase)) {
          if (auto pt = pointAt(cursor))
            p.drawEllipse(project(*pt), 6, 6);
        }
        p.setPen(QPen(QColor("#f04724"), 3));
        for (auto pt : points)
          p.drawEllipse(project(pt), 5, 5);
        if (phase == Parameter)
          for (auto e : splitEdges)
            p.drawEllipse(project(curvePoint(e, fraction->value())), 6, 6);
        if (phase == ImprintPreview) {
          for (auto pt : marks)
            p.drawEllipse(project(pt), 5, 5);
          if (marks.size() == 2)
            p.drawLine(project(marks[0]), project(marks[1]));
        }
      }
      if (phase == Face || phase == ExtendFace) {
        auto f = pickFace(cursor);
        if (!f.IsNull()) {
          p.setPen(QPen(Qt::yellow, 2));
          p.drawPath(outline(f));
        }
      }
      if (dragStart) {
        p.setPen(QPen(QColor("#fff59c"), 1.5, Qt::DashLine));
        p.setBrush(QColor(245, 221, 75, 45));
        p.drawRect(QRectF(*dragStart, cursor).normalized());
      }
      if (phase == Preview || phase == Cells || phase == Method ||
          phase == Assign || phase == Inspect ||
          w->module_tabs_->currentIndex() == 2) {
        TopTools_IndexedDataMapOfShapeListOfShape parents;
        TopExp::MapShapesAndAncestors(shape, TopAbs_FACE, TopAbs_SOLID,
                                      parents);
        auto cam = v->renderer_->GetActiveCamera()->GetPosition();
        OrientationOverlay overlay;
        for (int i = 1; i <= regionCount(); ++i) {
          auto names = assignments(groups.value(i - 1));
          QColor color = names.isEmpty()    ? QColor(118, 185, 233, 85)
                         : names.size() > 1 ? QColor(255, 207, 25, 175)
                                            : QColor(23, 194, 100, 160);
          for (auto section : names)
            if (!hasMaterials(byName("Sections", section)))
              color = QColor(244, 65, 52, 190);
          // Locating a row must not replace the assignment status colour.
          const bool located = phase == Inspect && selected.contains(i);
          if (!located && selected.contains(i))
            color = QColor(248, 91, 46, 156);
          if (!located && hover == i)
            color = QColor(255, 215, 49, 110);
          p.setPen(located ? QPen(QColor("#17386c"), 3)
                           : QPen(QColor("#274b5d"), 1.2));
          p.setBrush(color);
          if (regionDim == 1) {
            p.setPen(QPen(color, located ? 10 : 6));
            p.drawPolyline(projectedEdge(TopoDS::Edge(regions(i))));
            drawAxes(p, i, &overlay);
            continue;
          }
          if (regionDim == 2) {
            p.drawPath(outline(TopoDS::Face(regions(i))));
            drawAxes(p, i, &overlay);
            continue;
          }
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
        drawOrientationLabels(p, overlay);
        // Paint after all visible faces so a later cell cannot cover a triad.
        if (regionDim == 3 &&
            (!previewAxes.empty() || dataOf(part()).contains("solid_orientations")))
          for (int i = 1; i <= regionCount(); ++i)
            drawAxes(p, i);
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
  class ReplayProgress final : public QDialog {
    QLabel *label;
    QProgressBar *bar;
    QPushButton *stop;
    bool stopped = false;

  public:
    explicit ReplayProgress(QWidget *parent) : QDialog(parent) {
      setObjectName("featureProgress");
      setWindowTitle("重新生成部件");
      setWindowModality(Qt::ApplicationModal);
      setMinimumWidth(340);
      auto l = new QVBoxLayout(this);
      l->addWidget(label = new QLabel("准备重新生成…"));
      l->addWidget(bar = new QProgressBar);
      stop = new QPushButton("取消");
      stop->setObjectName("cancelRegeneration");
      l->addWidget(stop, 0, Qt::AlignRight);
      connect(stop, &QPushButton::clicked, this, &ReplayProgress::reject);
    }
    void reject() override {
      stopped = true;
      label->setText("正在取消，等待当前计算结束…");
      stop->setEnabled(false);
    }
    bool wasCanceled() const { return stopped; }
    void setRange(int a, int b) { bar->setRange(a, b); }
    int maximum() const { return bar->maximum(); }
    void setLabelText(QString s) { label->setText(s); }
    void setValue(int i) { bar->setValue(i); }
  };
  struct Replay {
    Row *target = nullptr, *last = nullptr, *profileOwner = nullptr;
    const SketchDocument *edited = nullptr;
    Row *linkedSketch = nullptr;
    const SketchDocument *linkedDraft = nullptr;
    QJsonArray parts, featureIds, suppressed, resumed, failures, branchFailures;
    QSet<QString> allowed, required;
    QStringList suppressionOrder;
    QHash<Row *, QString> failureReasons;
    bool recoverable = false, mismatched = false;
    int featureCount = 0;
    QStringList invalidated;
    bool stageOnly = false, preview = false, validated = false;
    QString parentPreview;
    // Keep the whole uncommitted branch across successive reference repairs.
    QHash<QString, QVariantMap> repairs;
    QHash<QString, QString> repairedSketches;
    QHash<Row *, QVariantMap> definitions;
    QStringList parentGroups, parentShellGroups;
    // Local sketch frames of the same attached-shell feature before/after
    // explicit support repair, scoped to this part and replay attempt.
    QMap<QString, gp_Trsf> shellDisplacements;
    QList<ModelEdit> edits;
    QStringList files;
    QSet<Row *> affected;
    ReplayProgress *progress = nullptr;
    QString session;
    qint64 revision = 0;
    enum Reference { None, Support, Direction } broken = None;
    bool cancelled = false;
    bool committed = false;
    ~Replay() {
      if (!committed)
        for (const auto &f : files)
          QFile::remove(f);
    }
  };
  Replay *replay = nullptr;
  // The GUI owns the transaction and tree. Only the isolated kernel call
  // runs off-thread; wait for its return before destroying staged files.
  void checkReplay() {
    if (!replay)
      return;
    replay->cancelled = replay->progress->wasCanceled();
    require(!replay->cancelled, "已取消重新生成");
    require(replay->session == w->model_session_.session_id() &&
                replay->revision == w->model_session_.revision(),
            "模型已改变，已停止重建");
  }
  void checkpoint(int i, Row *item) {
    auto p = replay->progress;
    p->setLabelText(QString("正在重新生成 %1 / %2 · %3")
                        .arg(i + 1)
                        .arg(p->maximum())
                        .arg(item->text(0)));
    p->setValue(i);
    checkReplay();
  }
  template <class Work> void kernel(Work work) {
    if (!replay) {
      work();
      return;
    }
    checkReplay();
    std::exception_ptr error;
    std::unique_ptr<QThread> worker(QThread::create([&] {
      try {
        work();
      } catch (...) {
        error = std::current_exception();
      }
    }));
    // A modal tool or timer may run a nested event loop while the worker
    // finishes. Check the thread itself so completion cannot be lost.
    worker->start();
    do {
      QCoreApplication::processEvents(QEventLoop::AllEvents, 8);
    } while (!worker->wait(8));
    checkReplay();
    if (error)
      std::rethrow_exception(error);
  }
  QString retryId;
  QVariantMap partitionSpec;
  QString partitionMethod;
  bool lowerDimension() const {
    return partitionMethod.startsWith("Edge") ||
           partitionMethod == "ShortestPath";
  }
  QStringList parentGroups() const {
    return replay ? replay->parentGroups : groups;
  }
  static int countShapes(const TopoDS_Shape &s, TopAbs_ShapeEnum type) {
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(s, type, map);
    return map.Extent();
  }
  // Name a child by its parent region and side, not OCC's traversal order.
  // An imprint can change a neighbour's boundary without dividing its volume.
  QStringList partitionKeys(const TopTools_IndexedMapOfShape &result) {
    auto parents = parentGroups();
    require(solids.Extent() == 1 || parents.size() == solids.Extent(),
            "原体域标识缺失");
    QStringList keys;
    for (int i = 1; i <= result.Extent(); ++i) {
      const auto &body = result(i);
      GProp_GProps props;
      BRepGProp::VolumeProperties(body, props);
      int parent = 0;
      if (solids.Extent() == 1)
        parent = 1;
      else
        for (int j = 1; j <= solids.Extent(); ++j) {
          if (body.IsSame(solids(j))) {
            parent = j;
            break;
          }
          BRepAlgoAPI_Common common(body, solids(j));
          require(common.IsDone(), "无法核对体域来源");
          if (std::abs(mass(common.Shape()) - props.Mass()) <
              props.Mass() * 1e-7) {
            require(!parent, "体域来源不唯一");
            parent = j;
          }
        }
      require(parent, "体域失去父项");
      QString key =
          solids.Extent() == 1 ? QString("root") : parents[parent - 1];
      if (std::abs(mass(solids(parent)) - props.Mass()) > props.Mass() * 1e-7) {
        require(selected.contains(parent) && !lowerDimension(),
                "非目标体被切开");
        if (curvedPartition()) {
          // A ring and its core may have identical centres of mass.
          BRepAlgoAPI_Common core(body, extendedSurface());
          require(core.IsDone(), "无法确认曲面内外域");
          key +=
              mass(core.Shape()) > props.Mass() * .5 ? ":inside" : ":outside";
        } else
          key += side(props.CentreOfMass()) > 0 ? ":+" : ":-";
      }
      require(!keys.contains(key), "同一侧产生多个不连通体，请分次切分");
      keys << key;
    }
    return keys;
  }
  QStringList oldPartitionKeys(const QVariantMap &d) {
    auto keys = tokens(d["partition_keys"].toString());
    if (!keys.isEmpty())
      return keys;
    // Earlier projects stored just one binary split and its BREP.
    TopoDS_Shape previous;
    BRep_Builder builder;
    require(BRepTools::Read(previous, d["brep"].toString().toUtf8().constData(),
                            builder),
            "找不到原切分几何");
    TopTools_IndexedMapOfShape bodies;
    TopExp::MapShapes(previous, TopAbs_SOLID, bodies);
    require(bodies.Extent() == 2, "旧切分缺少体域来源，请重新选择");
    for (int j = 1; j <= 2; ++j) {
      GProp_GProps props;
      BRepGProp::VolumeProperties(bodies(j), props);
      auto delta = gp_Vec(gp_Pnt(coords(d["point"])), props.CentreOfMass())
                       .Dot(gp_Dir(coords(d["normal"])));
      require(std::abs(delta) > 1e-7, "旧体域位置不明确");
      keys << (delta > 0 ? "root:+" : "root:-");
    }
    return keys;
  }
  // Count actual interface nodes in both volume connectivities. Coincident
  // coordinates with different node tags are not a conforming mesh.
  static int
  sharedInterfaces(const QMap<int, std::unordered_set<size_t>> &connectivity) {
    gmsh::vectorpair faces;
    gmsh::model::getEntities(faces, 2);
    int count = 0;
    for (const auto &face : faces) {
      std::vector<int> parents, boundary;
      gmsh::model::getAdjacencies(2, face.second, parents, boundary);
      if (parents.size() < 2)
        continue;
      require(parents.size() == 2, "非流形共享面");
      std::vector<size_t> nodes;
      std::vector<double> coord, param;
      gmsh::model::mesh::getNodes(nodes, coord, param, 2, face.second, true,
                                  false);
      require(nodes.size() >= 3, "共享面缺少网格");
      for (int tag : parents) {
        auto found = connectivity.constFind(tag);
        require(found != connectivity.cend(), "共享面体域缺失");
        for (auto node : nodes)
          require(found.value().count(node), "相邻体域未共用界面节点");
      }
      ++count;
    }
    return count;
  }
  int side(gp_Pnt p) {
    auto offset = gp_Vec(planePoint, p).Dot(planeNormal);
    require(std::abs(offset) > 1e-7, "体域位置不明确，无法恢复指派");
    return offset > 0 ? 1 : -1;
  }
  void checkSolidInstances(Row *r) const {
    if (dataOf(r)["part_type"] != "DiscreteRigid")
      return;
    for (auto instance : rows(root("Assembly")))
      require(dataOf(instance)["part"] != r->text(0),
              "离散刚体仍被实例 " + instance->text(0) +
                  " 引用，请先移除该实例");
  }
  // Retain unselected cells and their boundaries. Each remaining free face
  // occurs once, including an interface between two removed cells.
  void fromSolid(const QStringList &targets) {
    const auto parents = parentGroups();
    require(!targets.isEmpty() && !targets.contains(QString()) &&
                parents.size() == solids.Extent() &&
                QSet<QString>(parents.begin(), parents.end()).size() ==
                    parents.size(),
            "无法确认原体域，请检查父特征");
    for (const auto &target : targets)
      require(parents.contains(target), "转壳目标体失效：" + target);
    BRep_Builder builder;
    TopoDS_Compound result;
    builder.MakeCompound(result);
    TopTools_IndexedMapOfShape retained, faces;
    for (int i = 1; i <= solids.Extent(); ++i) {
      if (targets.contains(parents[i - 1]))
        continue;
      builder.Add(result, solids(i));
      TopExp::MapShapes(solids(i), TopAbs_FACE, retained);
    }
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    shellArea = 0;
    for (int i = 1; i <= faces.Extent(); ++i) {
      if (retained.Contains(faces(i)))
        continue;
      builder.Add(result, faces(i));
      shellArea += area(faces(i));
    }
    require(shellArea > 1e-8, "所选体没有可转换的独立面");
    commit(result, false, false, targets);
  }
  // Only consecutive feature creations in the same versioned session can be
  // undone. Never replay a saved part over edits from the tree or an MCP
  // client.
  struct Creation {
    QString partId, featureId, sketchId;
    QVariantMap prior;
    QList<ModelEdit> restoreSections;
    PhysicalGroupManifest manifest;
  };
  QList<Creation> creations;
  QString undoSession;
  qint64 undoVersion = -1;
  bool canUndo() const {
    return !creations.empty() &&
           undoSession == w->model_session_.session_id() &&
           undoVersion == w->model_session_.revision();
  }
  void undoCreation() {
    if (w->active_sketch_doc_ || w->module_tabs_->currentIndex() != 1 ||
        phase != Idle)
      return;
    if (!canUndo()) {
      creations.clear();
      w->action_undo_->setEnabled(false);
      say("模型版本已改变，无法撤销原加工");
      return;
    }
    const auto entry = creations.last();
    auto row = [&](QString id) {
      return w->model_tree_adapter_->item_for_id(core::ObjectId(id));
    };
    auto target = row(entry.partId);
    auto feature = row(entry.featureId);
    require(target && feature && dataOf(target)["feature"] == feature->text(0),
            "请先核对部件当前特征");
    auto mesh = entry.prior.value("mesh").toString();
    auto brep = entry.prior.value("brep").toString();
    require(QFileInfo(mesh).isFile() && QFileInfo(brep).isFile(),
            "原几何或网格文件已失效");
    auto restore = patch(target, entry.prior);
    restore.action = ModelEdit::Replace;
    QList<ModelEdit> edits{restore};
    edits.append(entry.restoreSections);
    for (auto id : {entry.featureId, entry.sketchId}) {
      if (id.isEmpty())
        continue;
      auto obj = row(id);
      require(obj, "特征对象已失效");
      auto remove = patch(obj, {});
      remove.action = ModelEdit::Remove;
      edits << remove;
    }
    ModelScope scope;
    scope.temporary = QUuid::createUuid().toString(QUuid::Id128).toStdString();
    gmsh::model::add(scope.temporary);
    gmsh::merge(mesh.toStdString());
    auto change = w->apply_model_edits(edits, ModelSession::Draft);
    require(change.ok, change.error);
    scope.keep = true;
    creations.removeLast();
    owner = entry.partId;
    w->model_tree_adapter_->project_document();
    w->model_tree_->setCurrentItem(part());
    w->refresh_module_pages();
    w->gmsh_panel_->note_external_model_loaded("part: " + part()->text(0),
                                               brep);
    emit w->gmsh_panel_->volume_groups(
        tokens(entry.prior["cell_groups"].toString()));
    emit w->gmsh_panel_->mesh_written(mesh);
    emit w->gmsh_panel_->mesh_manifest(entry.manifest.to_variant_map());
    w->module_tabs_->setCurrentIndex(1);
    w->model_tree_->setCurrentItem(part());
    w->refresh_part_tree();
    v->set_part_presentation(true);
    undoVersion = w->model_session_.revision();
    w->action_undo_->setEnabled(canUndo());
    say("已撤销特征并恢复之前的体域和网格");
  }
  static QJsonObject cellVolumes(const TopTools_IndexedMapOfShape &bodies,
                                 const QStringList &names) {
    QJsonObject result;
    if (bodies.Extent() != names.size())
      return result;
    for (int i = 1; i <= bodies.Extent(); ++i) {
      if (names[i - 1].isEmpty() || result.contains(names[i - 1]))
        return {};
      result.insert(names[i - 1], mass(bodies(i)));
    }
    return result;
  }
  // A blind cut on a separate solid consumes the most recent geometry
  // of that solid, not every other solid shown in the same preview.
  // If the support is outside the targets, or the history has an
  // unclassified operation, keep the combined-history dependency.
  QStringList cutParents(const QList<Row *> &chain, int interfaces) {
    if (chain.empty() || operation != "CutExtrude" || limit != 0 ||
        toolMode != machining::Straight || !datum.isEmpty() || face.IsNull() ||
        interfaces || solids.Extent() < 2 || groups.size() != solids.Extent() ||
        bodyTargets.empty())
      return {};
    QString support;
    for (int i = 1; i <= solids.Extent(); ++i) {
      TopTools_IndexedMapOfShape faces;
      TopExp::MapShapes(solids(i), TopAbs_FACE, faces);
      if (!faces.Contains(face))
        continue;
      if (!support.isEmpty())
        return {};
      support = groups.at(i - 1);
    }
    if (!bodyTargets.contains(support))
      return {};
    const auto base = chain.first();
    if (!QStringList{"Extrude", "Revolve", "Sweep"}.contains(dataOf(base)["type"].toString()))
      return {};
    QMap<QString, Row *> writers;
    for (const auto &group : groups)
      writers[group] = base;
    for (auto f : chain) {
      const auto fields = dataOf(f);
      if (f == base || fields["suppressed"].toBool())
        continue;
      const auto targets = tokens(fields["machining_targets"].toString());
      if (fields["type"] != "CutExtrude" || !fields["cell_scoped_cut"].toBool() ||
          targets.empty())
        return {};
      for (const auto &group : targets) {
        if (!writers.contains(group))
          return {};
        writers[group] = f;
      }
    }
    QSet<Row *> parents;
    for (const auto &group : bodyTargets) {
      if (!writers.contains(group))
        return {};
      parents.insert(writers[group]);
    }
    // Drop ancestors already covered by another parent. Put the latest
    // parent first so its BREP includes all preceding cuts for editing.
    QStringList result;
    for (auto it = chain.crbegin(); it != chain.crend(); ++it) {
      if (!parents.contains(*it))
        continue;
      result << (*it)->text(0);
      parents.subtract(relatives(chain, {*it}, true));
    }
    return result;
  }

  // Rebuilding from the base creates an independent BREP. Modified() can
  // trace a new cut within that BREP, but not from the saved tip to the
  // rebuilt tip. Track every positive-area overlap inside a source group.
  using ShellSources = QList<QList<int>>;
  ShellSources rebuiltShellSources(const ShellRegions &target,
                                   const TopoDS_Shape &result) {
    TopoDS_Shape saved;
    BRep_Builder builder;
    require(BRepTools::Read(saved, file.toUtf8().constData(), builder),
            "无法读取原壳面，请检查部件文件");
    auto old = freeFaces(saved);
    const auto next = freeFaces(result);
    require(old.size() == pieces.names.size() && next.size() == target.names.size(),
            "重建前后壳面与区域不符");
    // Only the shell's generating feature defines its frame. A later slot
    // can change its own sketch origin without carrying the entire sheet.
    for (int i = 0; i < old.size(); ++i) {
      const auto id = pieces.names[i];
      const auto move = replay->shellDisplacements.constFind(pieces.parent.value(id, id));
      if (move == replay->shellDisplacements.cend())
        continue;
      BRepBuilderAPI_Transform relocate(old[i], move.value(), true);
      require(relocate.IsDone(), "无法将旧壳片变换到重选的草图平面");
      old[i] = relocate.Shape();
    }
    ShellSources sources;
    for (int j = 0; j < next.size(); ++j) {
      checkReplay();
      const auto name = target.names[j];
      const auto group = target.parent.value(name, name);
      QList<int> parents;
      for (int i = 0; i < old.size(); ++i) {
        const auto prior = pieces.names[i];
        if (pieces.parent.value(prior, prior) != group)
          continue;
        // Unsplit groups have persistent feature IDs. For disconnected
        // siblings, boundary contact alone must never transfer properties.
        if (pieces.byGroup.contains(group)) {
          BRepAlgoAPI_Common common;
          common.SetNonDestructive(true);
          NCollection_List<TopoDS_Shape> arguments, tools;
          arguments.Append(old[i]);
          tools.Append(next[j]);
          common.SetArguments(arguments);
          common.SetTools(tools);
          common.Build();
          require(common.IsDone() && !common.HasErrors(),
                  "无法核对重建前后的壳面，请复核截面");
          if (area(common.Shape()) <= 1.e-8)
            continue;
        }
        parents << i;
      }
      require(!parents.empty(), "重建后壳片缺少明确来源，请复核截面和材料方向");
      sources << parents;
    }
    return sources;
  }

  // Direct cuts use OCCT's Modified history through trim and reattachment.
  // Neither face order nor closest centroid identifies a split sibling.
  QJsonObject transferShellProperties(const ShellRegions &target,
                                      const ShellSources &sources,
                                      QVariantMap &geo, QList<ModelEdit> &edits,
                                      QList<ModelEdit> &undo) {
    require(sources.size() == target.names.size(), "加工后的壳片来源不完整");
    QMap<QString, QStringList> children;
    QMap<QString, QString> representative;
    const auto old = records();
    QMap<QString, QVariantList> history;
    auto unbound = [](QVariantMap row) {
      row.remove("region");
      row.remove("shell_group");
      row.remove("shell_ref");
      return row;
    };
    // Compare the complete ordered history including suppressed overrides.
    // Two pieces with the same effective thickness may still differ on resume.
    for (const auto &v : old) {
      const auto row = v.toMap();
      history[row.value("region").toString()] << unbound(row);
    }
    for (int i = 0; i < sources.size(); ++i) {
      const auto &child = target.names[i];
      require(!sources[i].isEmpty(), "找不到壳片的源面");
      for (int index : sources[i]) {
        const auto source = pieces.names.value(index);
        require(!source.isEmpty(), "找不到壳片的源面");
        require(pieces.parent.value(source, source) ==
                    target.parent.value(child, child),
                "壳片跨组，无法继承截面");
        if (representative.contains(child)) {
          const auto prior = representative.value(child);
          require(history.value(prior) == history.value(source),
                  "多个原壳片的截面指派或抑制状态不同，请先统一后再合并");
          for (const auto &field : {"material_axes", "material_angles", "material_frames", "material_datums", "material_normal_axes", "shell_normal_reversed"})
            require(orientationValue(field, prior) == orientationValue(field, source),
                    "多个原壳片的材料方向或角度不同，请先统一后再合并");
        } else {
          representative[child] = source;
        }
        children[source] << child;
      }
    }
    require(children.size() == pieces.names.size(), "加工移除了原有壳片");
    QJsonObject mapping;
    for (auto it = children.cbegin(); it != children.cend(); ++it) {
      if (it.value() != QStringList{it.key()})
        mapping[it.key()] = QJsonArray::fromStringList(it.value());
    }
    if (mapping.isEmpty())
      return mapping;

    const auto data = dataOf(part());
    QVariantList next;
    for (const auto &v : old) {
      const auto original = v.toMap();
      const auto key = original.value("region").toString();
      if (!children.contains(key)) {
        next << v;
        continue;
      }
      require(!original.contains("shell_ref") ||
                  original.value("shell_ref") == pieces.reference.value(key),
              "原壳片指派与当前几何不符，请先复核截面");
      for (const auto &child : children.value(key)) {
        // A merged face gets exactly one copy of its common history.
        if (representative.value(child) != key)
          continue;
        auto row = unbound(original);
        row["region"] = child;
        target.bind(row, child);
        next << row;
      }
    }
    if (next != old ||
        (!old.empty() && data.value("section_assignments").toList() != old))
      geo["section_assignments"] = next;

    // Each section's block list must follow its own original order, even
    // when a later assignment overrides it. Leave unrelated parts intact.
    for (auto section : rows(root("Sections"))) {
      const auto before = dataOf(section).value("block");
      // Several parts regenerated from one sketch can share a section.
      // Compose with earlier staged updates to the same block list.
      auto staged = std::find_if(edits.begin(), edits.end(), [&](const ModelEdit &e) {
        return e.kind == "Sections" && e.id == w->model_tree_adapter_->id_for_item(section) &&
               e.params.contains("block");
      });
      const auto names = tokens((staged == edits.end() ? before : staged->params.value("block")).toString());
      QStringList updated;
      for (const auto &key : names) {
        for (const auto &source : pieces.byGroup.value(key, QStringList{key}))
          updated << children.value(source, QStringList{source});
      }
      if (names == updated)
        continue;
      updated.removeDuplicates();
      if (names != updated) {
        if (staged != edits.end())
          staged->params["block"] = updated.join(" ");
        else
          edits << patch(section, {{"block", updated.join(" ")}});
        undo << patch(section, {{"block", before}});
      }
    }
    for (const auto &field : {"material_axes", "material_angles", "material_frames", "material_datums", "material_normal_axes", "shell_normal_reversed"}) {
      const auto prior = data.value(field).toMap();
      if (prior.isEmpty())
        continue;
      auto updated = prior;
      for (const auto &key : mapping.keys())
        updated.remove(key);
      for (const auto &key : mapping.keys())
        if (prior.contains(key))
          for (const auto &child : children.value(key))
            updated[child] = prior.value(key);
      if (updated != prior)
        geo[field] = updated;
    }
    return mapping;
  }

  void commit(const TopoDS_Shape &result, bool cut, bool baseFeature = false,
              const QStringList &shellTargets = {},
              const QStringList &baseGroups = {}, bool hollowHelix = false,
              const QStringList &retainedSheets = {},
              const QList<int> &sheetSources = {}) {
    const bool hybrid = !retainedSheets.isEmpty();
    const bool converting = !shellTargets.isEmpty();
    auto r = part();
    require(r && dataOf(r)["brep"].toString() == file,
            "部件已改变，请取消并重新选择");
    if (!replay) {
      for (auto f : rows(root("Features"))) {
        auto d = dataOf(f);
        if (d["part"] == r->text(0))
          require(!d["pending"].toBool(), "请先重新生成待更新的特征");
      }
    }
    require(!result.IsNull() && BRepCheck_Analyzer(result).IsValid(),
            "几何无效，请重新选择");
    TopTools_IndexedMapOfShape map;
    TopExp::MapShapes(result, TopAbs_SOLID, map);
    double before = 0, after = 0;
    for (int i = 1; i <= solids.Extent(); ++i)
      before += mass(solids(i));
    for (int i = 1; i <= map.Extent(); ++i)
      after += mass(map(i));
    const bool baseShell = baseFeature && dataOf(r)["base_shape"] == "Shell";
    if (baseShell) {
      shellArea = area(result);
      require(map.IsEmpty() && shellArea > 1.e-8, "旋转壳未生成有效曲面");
    }
    require(baseShell || converting || after > 1e-9, "操作会移除整个部件");
    const bool partitioning = !cut && !baseFeature && !converting;
    const bool surfaceOnly = baseShell || (converting && map.IsEmpty());
    if ((!replay || replay->last == replay->target) && !surfaceOnly)
      checkSolidInstances(r);
    QStringList keys, oldKeys, oldGroups;
    if (cut && solids.Extent() > 1) {
      const auto parents = parentGroups();
      for (int k = 1; k <= map.Extent(); ++k) {
        QString source;
        for (int i = 1; i <= solids.Extent(); ++i) {
          BRepAlgoAPI_Common common(map(k), solids(i));
          require(common.IsDone(), "无法识别加工后的体域");
          if (mass(common.Shape()) <= 1e-8)
            continue;
          require(source.isEmpty(), "加工后体域重叠");
          source = parents.at(i - 1);
          if (!bodyTargets.contains(source))
            require(std::abs(mass(map(k)) - mass(solids(i))) < 1e-6,
                    "未选体积发生变化");
        }
        require(!source.isEmpty() && !keys.contains(source),
                "无法保留原体域引用");
        keys << source;
      }
    }
    if (partitioning) {
      keys = partitionKeys(map);
      if (replay) {
        auto previous = dataOf(replay->target);
        oldKeys = oldPartitionKeys(previous);
        oldGroups = tokens(previous["cell_groups"].toString());
        requireFeature(keys.size() == oldKeys.size() &&
                    oldKeys.size() == oldGroups.size(),
                "切分拓扑改变，请复核原体域");
      }
    }
    if (cut) {
      if (shell())
        require(std::abs(before - after) < 1e-6, "壳拉伸不能更改实体体积");
      else if (operation == "SolidExtrude")
        requireFeature(after > before + 1e-8, "未增加实体体积，请检查轮廓与方向");
      else
        requireFeature(after < before - 1e-8 ||
                       (hybrid && std::abs(after-before) < 1.e-6 &&
                        shellArea < area(compound(freeFaces(shape))) - 1.e-8),
                       "未移除材料，请检查轮廓与方向");
    } else if (partitioning)
      requireFeature((lowerDimension() ? map.Extent() == solids.Extent()
                                : map.Extent() > solids.Extent()) &&
                  std::abs(after - before) < before * 1e-7,
              "切面未穿过目标体，或体积不守恒");
    QDir folder(w->project_path_.isEmpty()
                    ? QDir::tempPath() + "/gmp_features"
                    : QFileInfo(w->project_path_).absolutePath() + "/features");
    require(folder.mkpath("."), "无法建立特征目录");
    auto token = QUuid::createUuid().toString(QUuid::Id128);
    auto base = folder.filePath(token);
    auto brep = base + ".brep", mesh = base + ".msh";
    bool persisted = false;
    auto clean = qScopeGuard([&] {
      if (!replay && !persisted) {
        QFile::remove(brep);
        QFile::remove(mesh);
      }
    });
    if (replay)
      replay->files << brep << mesh;
    require(BRepTools::Write(result, brep.toUtf8().constData()),
            "无法保存实体");
    ModelScope scope;
    scope.temporary = token.toStdString();
    gmsh::model::add(scope.temporary);
    gmsh::vectorpair tags;
    const bool attachedShell = hybrid || (cut && shell() && toolMode == machining::Revolve);
    const bool hasShell = hybrid || baseShell || converting || (cut && shell());
    std::vector<int> skin;
    gmsh::model::occ::importShapes(brep.toStdString(), tags, !hasShell, "brep");
    gmsh::model::occ::synchronize();
    if (hasShell) {
      gmsh::vectorpair surfaces;
      gmsh::model::getEntities(surfaces, 2);

      for (auto [dim, tag] : surfaces) {
        std::vector<int> parents, children;
        gmsh::model::getAdjacencies(dim, tag, parents, children);
        if (parents.empty())
          skin.push_back(tag);
      }
      require(!skin.empty(), "未能生成独立壳面");
      if (!converting && !baseShell && !attachedShell)
        gmsh::model::addPhysicalGroup(2, skin, -1, "Shell");
      tags.clear();
      gmsh::model::getEntities(tags, 3);
    }
    require(int(tags.size()) == map.Extent(), "实体数量与网格区域不符");
    QVariantList ids;
    QStringList names;
    PhysicalGroupManifest manifest;
    manifest.mesh_path = mesh;
    manifest.mesh_dim = surfaceOnly ? 2 : 3;
    auto retainedGroups = converting ? parentGroups() : QStringList{};
    for (const auto &target : shellTargets)
      retainedGroups.removeAll(target);
    require(!converting || retainedGroups.size() == map.Extent(),
            "保留体域与原实体不匹配");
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
      if (hybrid) {
        require(map.Extent() == 1 && parentGroups().size() == 1, "混合部件加工后无法保留原体域");
        name = parentGroups().first();
      } else if (converting)
        name = retainedGroups.at(i);
      else if (baseFeature && !baseGroups.empty())
        name = baseGroups.at(i);
      else if (cut && solids.Extent() > 1)
        name = keys.at(i);
      else if (replay && (baseFeature || cut)) {
        auto existing =
            tokens(dataOf(replay->target)["cell_groups"].toString());
        if (replay->linkedSketch)
          require(existing.size() == 1 && map.Extent() == 1,
                  "不能唯一匹配重建前后的实体区域，请在桌面核对体域");
        if (existing.size() == 1 && map.Extent() == 1)
          name = existing.first();
      } else if (partitioning) {
        auto key = keys[i];
        if (replay) {
          int index = oldKeys.indexOf(key);
          requireFeature(index >= 0, "无法确认原体域，请检查切面");
          name = oldGroups[index];
        } else if (parentGroups().contains(key))
          name = key;
        else if (key == "root" && parentGroups().size() == 1)
          name = parentGroups().first();
        require(!names.contains(name), "重复体域标识");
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
    ShellRegions split;
    QStringList shellGroups, faceOwners;
    QMap<QString, std::vector<int>> skinTags;
    if (converting || baseShell || attachedShell) {
      const auto previous =
          replay ? tokens(dataOf(replay->target)[baseShell ? "region_groups" : "shell_groups"].toString())
                 : QStringList{};
      require(!replay || hybrid || previous.size() == int(skin.size()),
              "壳面数量改变，请复核原面域");
      if (hybrid) {
        require(int(skin.size()) == retainedSheets.size(), "加工前后壳面引用不一致");
        if (replay) {
          // A notch may become a through slot or vice versa. Region counts
          // can change, but the source groups themselves must survive.
          auto prior = shellOwners(dataOf(replay->target));
          auto current = retainedSheets;
          prior.removeDuplicates();
          current.removeDuplicates();
          require(prior == current, "加工前后壳面组引用不一致");
        }
      }
      TopTools_IndexedMapOfShape freeFaces;
      for (TopExp_Explorer it(result, TopAbs_FACE, TopAbs_SOLID); it.More();
           it.Next())
        freeFaces.Add(it.Current());
      require(freeFaces.Extent() == int(skin.size()), "壳面与网格区域数量不符");
      for (int i = 0; i < freeFaces.Extent(); ++i) {
        double x, y, z;
        gmsh::model::occ::getCenterOfMass(2, skin[i], x, y, z);
        GProp_GProps props;
        BRepGProp::SurfaceProperties(freeFaces(i + 1), props);
        require(props.CentreOfMass().Distance(gp_Pnt(x, y, z)) < span * 1e-6,
                "壳面顺序不明确，请检查所选体");
        const auto owner = hybrid ? retainedSheets.at(i) : replay ? previous.at(i)
                           : QString("face_%1_%2").arg(token.left(8)).arg(i + 1);
        faceOwners << owner;
        if (!skinTags.contains(owner))
          shellGroups << owner;
        skinTags[owner].push_back(skin[i]);
      }
      QStringList physical = shellGroups;
      if (faceOwners.size() > shellGroups.size()) {
        TopoDS_Shape saved;
        BRep_Builder builder;
        require(BRepTools::Read(saved, brep.toUtf8().constData(), builder),
                "无法回读壳面几何");
        split.index(saved, faceOwners);
        for (int i = 0; i < split.names.size(); ++i) {
          const auto &piece = split.names[i];
          if (piece != faceOwners[i]) {
            physical << piece;
            skinTags[piece].push_back(skin.at(i));
          }
        }
      } else {
        split.names = faceOwners;
      }
      for (const auto &owner : physical) {
        const auto &members = skinTags[owner];
        PhysicalGroupEntry entry;
        entry.name = owner;
        entry.dim = 2;
        entry.tags = {gmsh::model::addPhysicalGroup(2, members, -1, owner.toStdString())};
        entry.entity_count = int(members.size());
        manifest.groups << entry;
      }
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
                            qMax(baseShell || hybrid || (cut && toolMode == machining::Revolve) ? 64. : 28., savedCurvature));
    bool ok = false;
    kernel([&] { ok = mesh_feature_preview(mesh, &err, hollowHelix); });
    require(ok, err);
    std::vector<size_t> nodes;
    std::vector<double> nodeCoords, uv;
    gmsh::model::mesh::getNodes(nodes, nodeCoords, uv);
    manifest.node_count = nodes.size();
    QMap<int, std::unordered_set<size_t>> connectivity;
    for (int i = 0; i < manifest.groups.size(); i++) {
      std::vector<int> types;
      std::vector<std::vector<size_t>> elems, indices;
      const bool faceGroup = i >= ids.size();
      if (faceGroup) {
        auto &entry = manifest.groups[i];
        for (int tag : skinTags[entry.name]) {
          gmsh::model::mesh::getElements(types, elems, indices, 2, tag);
          const auto beforeCount = entry.element_count;
          for (const auto &block : elems)
            entry.element_count += block.size();
          require(entry.element_count > beforeCount, "壳面网格为空，未提交特征");
          if (surfaceOnly && !types.empty() && types.front() == 2)
            manifest.element_type = "TRI3";
        }
        require(entry.is_valid(), "壳面组无效，未提交特征");
        // A per-face subset does not add elements to the source group.
        if (!split.reference.contains(entry.name))
          manifest.element_count += entry.element_count;
        continue;
      }
      gmsh::model::mesh::getElements(types, elems, indices, 3, ids[i].toInt());
      if ((partitioning || cut) && map.Extent() > 1) {
        auto &used = connectivity[ids[i].toInt()];
        for (const auto &block : indices)
          used.insert(block.begin(), block.end());
      }
      for (auto &el : elems)
        manifest.groups[i].element_count += el.size();
      require(manifest.groups[i].is_valid(), "体域网格为空，未提交特征");
      manifest.element_count += manifest.groups[i].element_count;
      if (!types.empty() && types.front() == 4)
        manifest.element_type = "TET4";
    }
    int interfaces =
        connectivity.isEmpty() ? 0 : sharedInterfaces(connectivity);
    if (partitioning && !lowerDimension())
      require(interfaces >= map.Extent() - solids.Extent(),
              "切分后缺少共享面，请调整切面");
    QFile f(mesh);
    require(f.open(QIODevice::ReadOnly), "无法读取预览网格");
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(&f);
    manifest.mesh_sha256 = hash.result().toHex();
    auto specialized = QStringList{"",     "", "",      "revolve", "sweep",
                                   "loft", "", "sweep", "thicken"}
                           .value(toolMode);
    auto name = w->unique_child_name(
        root("Features"),
        cut && !specialized.isEmpty()
            ? (operation == "CutExtrude"     ? "Cut "
               : shell() ? "Shell "
               : operation == "SolidExtrude" ? "Solid "
                                             : "Intersect ") +
                  specialized + "-1"
        : converting ? "Shell from solid-1"
        : !cut    ? (partitionMethod.startsWith("Edge")  ? "Partition edge-1"
                     : partitionMethod == "ShortestPath" ? "Partition face-1"
                                                         : "Partition cell-1")
        : shell() ? "Shell extrude-1"
        : operation == "SolidExtrude"     ? "Solid extrude-1"
        : operation == "IntersectExtrude" ? "Intersect extrude-1"
                                          : "Cut extrude-1");
    QVariantMap geo{
        {"brep", brep},
        {"mesh", mesh},
        {"gmsh_volume_tags", ids},
        {"gmsh_volume_tag", ids.value(0, 0)},
        {"region_dim", surfaceOnly ? 2 : 3},
        {"region_groups", surfaceOnly ? shellGroups.join(" ") : QString()},
        {"shell_groups", shellGroups.join(" ")},
        {"shell_face_groups", faceOwners.size() > shellGroups.size() ? faceOwners.join(" ") : QString()},
        {"solid_to_shell", converting},
        {"cell_groups", names.join(" ")},
        {"volume", after},
        {"shell_area", hasShell ? shellArea : 0.},
        {"shared_interfaces", interfaces}};
    QList<ModelEdit> edits;
    if (replay) {
      if (replay->linkedSketch) {
        replay->featureIds.append(keyOf(replay->target));
        ++replay->featureCount;
      }
      name = replay->target->text(0);
      if (cut && shell() && attachedShell && !hybrid) {
        const auto saved = dataOf(replay->target);
        const gp_Ax3 prior(gp_Pnt(coords(saved["origin"])),
                           gp_Dir(coords(saved["normal"])),
                           gp_Dir(coords(saved["x_axis"])));
        if (!prior.Location().IsEqual(origin, 1.e-9) ||
            !prior.Direction().IsEqual(n, 1.e-10) ||
            !prior.XDirection().IsEqual(u, 1.e-10)) {
          gp_Trsf move;
          move.SetDisplacement(prior, gp_Ax3(origin, n, u));
          for (const auto &group : shellGroups)
            replay->shellDisplacements.insert(group, move);
        }
      }
      if (cut)
        replay->edits << patch(replay->target, extrusionParams());
      if (partitioning)
        geo["partition_keys"] = keys.join(" ");
      replay->edits << patch(replay->target, geo);
      geo.remove("partition_keys");
      if (replay->target != replay->last) {
        replay->parentPreview = mesh;
        replay->parentGroups = names;
        replay->parentShellGroups = faceOwners;
        shape = result;
        solids.Clear();
        TopExp::MapShapes(shape, TopAbs_SOLID, solids);
        return;
      }
      checkpoint(replay->progress->maximum() - 1, replay->target);
      edits = replay->edits;
    } else {
      auto params = geo;
      params["part"] = r->text(0);
      params["type"] = converting ? QString("ShellFromSolid")
                       : cut      ? operation
                                  : QString("Partition");
      const auto chain = history(r);
      auto parents = cut ? cutParents(chain, interfaces) : QStringList{};
      if (!parents.empty()) {
        params["cell_scoped_cut"] = true;
      } else {
        // Partitions, linked faces and legacy histories may span all live
        // branches. Preserve the current tip as their primary support.
        for (auto node : chain) {
          const auto fields = dataOf(node);
          if (fields["suppressed"].toBool())
            continue;
          for (const auto &name : parentNames(fields))
            parents.removeAll(name);
          parents << node->text(0);
        }
        const auto primary = dataOf(r)["feature"].toString();
        parents.removeAll(primary);
        parents.prepend(primary);
      }
      if (machiningRequest) {
        for (const auto &name : parents) {
          auto f = byName("Features", name);
          require(f, "加工父特征已失效");
          machiningRequest->parents.append(keyOf(f));
        }
      }
      params["parent_feature"] = parents.takeFirst();
      if (!parents.isEmpty())
        params["additional_parents"] = parents;
      auto xyz = [](auto a) { return QVariantList{a.X(), a.Y(), a.Z()}; };
      if (cut) {
        ModelEdit sketch;
        sketch.kind = "Sketches";
        sketch.name = w->unique_child_name(
            root("Sketches"),
            r->text(0) + (operation == "CutExtrude" ? "-Cut" : "-Sketch"));
        sketch.params = {{"type", "Sketch2D"},
                         {"data", profile.to_yaml_string()},
                         {"plane", "XY"}};
        edits << sketch;
        params["sketch"] = sketch.name;
        params.insert(extrusionParams());
      } else if (converting) {
        params["shell_targets"] = shellTargets.join(" ");
      } else {
        params.insert(partitionSpec);
        params["partition_method"] = partitionMethod;
        params["partition_keys"] = keys.join(" ");
        if (solids.Extent() > 1 && !lowerDimension()) {
          QStringList targets;
          for (int i = 1; i <= solids.Extent(); ++i)
            if (selected.contains(i))
              targets << groups.value(i - 1);
          params["partition_targets"] = targets.join(" ");
        }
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
    QJsonObject regionMap;
    QList<ModelEdit> undoSections;
    if (hybrid && !replay) {
      ShellSources direct;
      for (int source : sheetSources)
        direct << QList<int>{source};
      regionMap = transferShellProperties(split, direct, geo, edits, undoSections);
    }
    if (replay && !pieces.names.isEmpty() && pieces.names != split.names &&
        (!pieces.byGroup.isEmpty() || !split.byGroup.isEmpty())) {
      bool assigned = false;
      for (const auto &v : records())
        assigned |= pieces.names.contains(v.toMap().value("region").toString());
      for (const auto &field : {"material_axes", "material_angles", "material_frames", "material_datums", "material_normal_axes", "shell_normal_reversed"})
        for (const auto &region : pieces.names)
          assigned |= orientationValue(field, region).isValid();
      if (assigned || (!split.names.isEmpty() && pieces.names.size() != split.names.size())) {
        require(!split.names.isEmpty(), "重建会移除已指派壳片，请先复核截面和材料方向");
        regionMap = transferShellProperties(split, rebuiltShellSources(split, result),
                                            geo, edits, undoSections);
      }
    }
    // The saved axis is always in part coordinates. Only a reference
    // explicitly attached to the generating sketch follows its displacement.
    // Do this after remapping, even for a rotation preserving region names.
    if (replay && !replay->shellDisplacements.isEmpty()) {
      const auto original = dataOf(r);
      const auto frames = geo.value("material_frames", original["material_frames"]).toMap();
      auto axes = geo.value("material_axes", original["material_axes"]).toMap();
      bool changed = false;
      for (auto it = frames.cbegin(); it != frames.cend(); ++it) {
        if (it.value().toString().isEmpty())
          continue; // Explicit override of a legacy parent binding.
        const auto group = split.parent.value(it.key(), it.key());
        const auto move = replay->shellDisplacements.constFind(group);
        if (move == replay->shellDisplacements.cend())
          continue;
        auto source = shellFrameSource(group, r);
        require(source && keyOf(source) == it.value().toString() && axes.contains(it.key()),
                "材料方向的草图坐标系失效，请重新指派");
        gp_Vec direction(coords(axes.value(it.key())));
        direction.Transform(move.value());
        axes[it.key()] = xyz(direction.Normalized());
        changed = true;
      }
      if (changed)
        geo["material_axes"] = axes;
    }
    edits << patch(r, geo);
    if (replay && replay->linkedSketch) {
      if (!replay->stageOnly && replay->required != replay->allowed) {
        // Only the final staged part knows the complete set. Reject an
        // incomplete confirmation before publishing any of the edits.
        if (!replay->allowed.contains(replay->required)) {
          replay->recoverable = true;
          require(false, replay->branchFailures.first().toObject()["error"].toString());
        }
        replay->mismatched = true;
        require(false, "实际需要抑制的特征与请求不一致，请重新预演");
      }
      replay->parts.append(QJsonObject{
          {"part_id", keyOf(r)}, {"name", r->text(0)},
          {"suppressed_feature_ids", replay->suppressed},
          {"resumed_feature_ids", replay->resumed},
          {"failures", replay->failures},
          {"feature_ids", replay->featureIds}, {"volume", after},
          {"cell_groups", QJsonArray::fromStringList(names)},
          {"cell_volumes", cellVolumes(map, names)},
          {"cells", map.Extent()}, {"shared_interfaces", interfaces}});
      if (baseShell || !shellGroups.isEmpty()) {
        auto receipt = replay->parts.last().toObject();
        receipt[baseShell ? "region_groups" : "shell_groups"] = QJsonArray::fromStringList(shellGroups);
        receipt["shell_area"] = shellArea;
        if (!baseShell) {
          receipt["shell_face_count"] = int(faceOwners.size());
          receipt["shell_regions"] = QJsonArray::fromStringList(split.names);
          receipt["shell_region_map"] = regionMap;
        }
        replay->parts.replace(replay->parts.size()-1, receipt);
      }
      if (replay->stageOnly) {
        replay->edits = edits;
        return;
      }
    }
    const bool preview = (replay && replay->preview) ||
                         (machiningRequest && machiningRequest->preview);
    Creation entry;
    if (!replay) {
      if (!preview && !canUndo())
        creations.clear();
      entry.partId = owner;
      entry.prior = dataOf(r);
      entry.restoreSections = undoSections;
      entry.manifest = w->mesh_snapshot_;
      for (auto &edit : edits)
        if (edit.action == ModelEdit::Create)
          edit.alias = edit.kind;
    }
    auto change = w->apply_model_edits(edits, ModelSession::Draft, preview);
    require(change.ok, change.error);
    if (replay)
      replay->invalidated = change.invalidated;
    if (machiningRequest) {
      auto &receipt = machiningRequest->result;
      receipt = {{"ok", true}, {"dry_run", preview}, {"part_id", owner},
                 {"parent_feature_ids", machiningRequest->parents},
                 {"face_id", machiningRequest->faceId}, {"origin", jsonXYZ(origin)},
                 {"normal", jsonXYZ(n)}, {"x_axis", jsonXYZ(u)}, {"y_axis", jsonXYZ(up)},
                 {"distance", sign() * depth}, {"volume_before", before}, {"volume", after},
                 {"cells", map.Extent()}, {"shared_interfaces", interfaces},
                 {"cell_groups", QJsonArray::fromStringList(names)},
                 {"cell_volumes", cellVolumes(map, names)},
                 {"invalidated", QJsonArray::fromStringList(change.invalidated)}};
      if (toolMode == machining::Revolve) {
        receipt.remove("distance");
        receipt["angle_deg"] = rotationAngle();
        receipt["axis_entity_id"] = machiningAxis;
        receipt["axial_travel"] = pitch.advance * toolValue / 360.;
      }
      if (hasShell) {
        receipt["shell_area"] = shellArea;
        receipt["shell_groups"] = QJsonArray::fromStringList(shellGroups);
        receipt["shell_face_count"] = int(faceOwners.size());
        receipt["shell_region_map"] = regionMap;
        receipt["shell_regions"] = QJsonArray::fromStringList(split.names);
      }
      if (!preview) {
        receipt["feature_id"] = change.aliases["Features"].toString();
        receipt["sketch_id"] = change.aliases["Sketches"].toString();
      }
    }
    if (preview) {
      if (replay)
        replay->validated = true;
      return;
    }
    persisted = true;
    restoreMesh.clear();
    scope.keep = true;
    if (replay)
      replay->committed = true;
    cancel();
    shape = result;
    file = brep;
    pieces = split;
    groups = surfaceOnly ? shellGroups : names;
    regionDim = manifest.mesh_dim;
    regions.Clear();
    if (surfaceOnly)
      TopExp::MapShapes(shape, TopAbs_FACE, regions);
    solids.Clear();
    TopExp::MapShapes(shape, TopAbs_SOLID, solids);
    w->model_tree_adapter_->project_document();
    w->model_tree_->setCurrentItem(part());
    w->refresh_module_pages();
    // Projecting the tree can reactivate the part's previous model. Register
    // the just-validated OCC shape, not the old model paired with a new BREP.
    gmsh::model::setCurrent(scope.temporary);
    w->gmsh_panel_->note_external_model_loaded("part: " + part()->text(0),
                                               brep);
    emit w->gmsh_panel_->volume_groups(groups);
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
    if (!replay) {
      entry.featureId = change.aliases["Features"].toString();
      entry.sketchId = change.aliases["Sketches"].toString();
      creations << entry;
      undoSession = w->model_session_.session_id();
      undoVersion = w->model_session_.revision();
      w->action_undo_->setEnabled(true);
    } else {
      creations.clear();
      w->action_undo_->setEnabled(false);
    }
    say(QString("%1 · %2 个体 · 体积 %3 mm³")
            .arg(name)
            .arg(map.Extent())
            .arg(after, 0, 'f', 2) +
        (interfaces ? QString(" · %1 个共节点界面").arg(interfaces)
                    : QString()) +
        (hasShell ? QString(" · 壳面积 %1 mm²").arg(shellArea, 0, 'f', 2)
                  : QString()));
  }
  static bool machiningType(QString type) {
    return type == "CutExtrude" || type == "SolidExtrude" ||
           type == "ShellExtrude" || type == "IntersectExtrude";
  }
  static QString operationName(const QString &type) {
    if (type == "SolidExtrude")
      return "实体 · 合并";
    if (type == "ShellExtrude")
      return "壳 · 拉伸";
    if (type == "IntersectExtrude")
      return "实体 · 求交";
    return "切削 · 拉伸";
  }
  static QStringList endKeys() {
    return {"Blind", "UpToFace", "ThroughAll", "NextFace", "UpToBody"};
  }
  static QStringList endLabels() {
    return {"给定深度 (Blind)", "到指定面 (Up to Face)", "贯穿 (Through All)",
            "到下一面", "到指定体"};
  }
  bool shell() const { return operation == "ShellExtrude"; }
  bool subtract() const {
    return operation == "CutExtrude" || operation == "IntersectExtrude";
  }
  double sign() const { return flip == subtract() ? 1. : -1.; }
  template <class T> static QVariantList xyz(T a) {
    return {a.X(), a.Y(), a.Z()};
  }
  static double area(const TopoDS_Shape &s) {
    GProp_GProps props;
    BRepGProp::SurfaceProperties(s, props);
    return props.Mass();
  }
  static TopoDS_Shape compound(const QList<TopoDS_Shape> &pieces) {
    require(!pieces.empty(), "没有可生成的轮廓");
    if (pieces.size() == 1)
      return pieces.first();
    TopoDS_Compound result;
    BRep_Builder builder;
    builder.MakeCompound(result);
    for (const auto &piece : pieces)
      builder.Add(result, piece);
    return result;
  }
  // Free faces in a hybrid BREP have their own physical groups. A Boolean
  // on the volume alone can drop those faces and their shared edges.
  static QList<TopoDS_Shape> freeFaces(const TopoDS_Shape &body) {
    TopTools_IndexedMapOfShape unique;
    QList<TopoDS_Shape> faces;
    for (TopExp_Explorer it(body, TopAbs_FACE, TopAbs_SOLID); it.More(); it.Next())
      if (!unique.Contains(it.Current())) {
        unique.Add(it.Current());
        faces << it.Current();
      }
    return faces;
  }
  static bool sharesEdge(const TopoDS_Shape &face, const TopoDS_Shape &body) {
    TopTools_IndexedMapOfShape edges;
    TopExp::MapShapes(body, TopAbs_EDGE, edges);
    for (TopExp_Explorer it(face,TopAbs_EDGE); it.More(); it.Next())
      if (edges.Contains(it.Current()))
        return true;
    return false;
  }
  // Trace every retained face back to exactly one source. OCCT may return
  // several images after a slot cut. Preserve the parent physical group on
  // each image, even when the Boolean builder reorders the result.
  template <class Algorithm>
  static void mapShellFaces(Algorithm &op, QList<TopoDS_Shape> &faces,
                            QStringList &owners, QList<int> &sources, bool allowSplit) {
    const auto output = freeFaces(op.Shape());
    QList<TopoDS_Shape> mapped;
    QStringList names;
    QList<int> ancestors;
    TopTools_IndexedMapOfShape indices, used;
    for (const auto &face : output)
      indices.Add(face);
    for (int i = 0; i < faces.size(); ++i) {
      const auto &images = op.Modified(faces[i]);
      require(!op.IsDeleted(faces[i]), "加工会移除壳面，请先复核面组");
      require(allowSplit || images.Extent() <= 1,
              "加工会分割壳面，请复核面组后允许拆分");
      auto append = [&](const TopoDS_Shape &image) {
        const int index = indices.FindIndex(image);
        require(index && !used.Contains(image), "无法唯一确认加工后的壳面");
        used.Add(image);
        mapped << indices(index);
        names << owners[i];
        ancestors << sources[i];
      };
      if (images.IsEmpty())
        append(faces[i]);
      else
        for (const auto &image : images)
          append(image);
    }
    require(mapped.size() == output.size(), "加工后存在未映射的壳面");
    faces.swap(mapped);
    owners.swap(names);
    sources.swap(ancestors);
  }
  TopoDS_Shape retainShells(const TopoDS_Shape &result,
                            const TopoDS_Shape &tool, QList<TopoDS_Shape> faces,
                            QStringList &owners, QList<int> &sources) {
    const auto &stock = solids(1);
    QList<bool> attached;
    for (const auto &face : faces) {
      sources << int(attached.size());
      attached << sharesEdge(face, stock);
    }
    if (operation == "CutExtrude") {
      BRepAlgoAPI_Cut trim(compound(faces), tool);
      require(trim.IsDone(), "无法修剪独立壳面");
      mapShellFaces(trim, faces, owners, sources,
                    !machiningRequest || machiningRequest->allowShellSplit);
    } else {
      BRepAlgoAPI_Common overlap(compound(faces), tool);
      require(overlap.IsDone() && area(overlap.Shape()) < 1.e-8,
              "加料会覆盖现有壳面，请调整轮廓");
    }
    TopoDS_Shape volume = result;
    if (attached.contains(true)) {
      NCollection_List<TopoDS_Shape> objects;
      objects.Append(result);
      objects.Append(compound(faces));
      BRepAlgoAPI_Splitter join;
      join.SetNonDestructive(true);
      join.SetArguments(objects);
      join.Build();
      require(join.IsDone() && countShapes(join.Shape(), TopAbs_SOLID) == 1,
              "无法恢复壳与实体间的内部边界");
      mapShellFaces(join, faces, owners, sources, false);
      volume = TopExp_Explorer(join.Shape(), TopAbs_SOLID).Current();
      for (int i = 0; i < faces.size(); ++i)
        require(!attached[sources[i]] || sharesEdge(faces[i], volume), "加工会断开壳与实体的共享边");
    }
    shellArea = 0.;
    for (const auto &face : faces) {
      GProp_GProps props;
      BRepGProp::SurfaceProperties(face, props, 1.e-8);
      shellArea += props.Mass();
    }
    faces.prepend(volume);
    return compound(faces);
  }

  // Split a finite prism with the actual trimmed face. An incomplete or
  // tangent intersection cannot separate the whole section. Keep only
  // the side containing the start cap, never extend an infinite plane.
  TopoDS_Shape clipped(const TopoDS_Shape &prism, const TopoDS_Shape &cap,
                       const TopoDS_Face &end) const {
    NCollection_List<TopoDS_Shape> args, tools;
    args.Append(prism);
    tools.Append(end);
    BRepAlgoAPI_Splitter split;
    split.SetArguments(args);
    split.SetTools(tools);
    split.Build();
    if (!split.IsDone())
      return {};
    TopTools_IndexedMapOfShape pieces;
    TopExp::MapShapes(split.Shape(), shell() ? TopAbs_FACE : TopAbs_SOLID,
                      pieces);
    // A cylindrical limit can cross the tool twice. Only the fragment
    // containing the original cap reaches the first intersection.
    if (pieces.Extent() < 2)
      return {};
    for (int i = 1; i <= pieces.Extent(); ++i) {
      TopTools_IndexedMapOfShape boundary;
      TopExp::MapShapes(pieces(i), shell() ? TopAbs_EDGE : TopAbs_FACE,
                        boundary);
      if (boundary.Contains(cap))
        return pieces(i);
    }
    return {};
  }
  TopoDS_Wire sweepWire(const SketchDocument &doc) const {
    auto planar = machining::spine(sketch_sections(doc, true));
    if (sweepHeights.isEmpty())
      return planar;
    // The first segment fixes the section frame. Heights start at vertex 3.
    std::vector<TopoDS_Shape> lifted;
    gp_Pnt previous;
    for (BRepTools_WireExplorer it(planar); it.More(); it.Next()) {
      auto edge = it.Current();
      BRepAdaptor_Curve curve(edge);
      require(curve.GetType() == GeomAbs_Line, "空间折线需要连续直线段");
      bool reversed = edge.Orientation() == TopAbs_REVERSED;
      auto a = curve.Value(reversed ? curve.LastParameter()
                                    : curve.FirstParameter());
      auto b = curve.Value(reversed ? curve.FirstParameter()
                                    : curve.LastParameter());
      if (lifted.empty())
        previous = a;
      else {
        int k = int(lifted.size()) - 1;
        require(k < sweepHeights.size(), "路径顶点已改变，请重新设置高度");
        double z = sweepHeights[k].toDouble();
        require(std::isfinite(z), "路径高度无效");
        b.SetZ(z);
      }
      lifted.push_back(BRepBuilderAPI_MakeEdge(previous, b).Edge());
      previous = b;
    }
    require(int(lifted.size()) == sweepHeights.size() + 1,
            "路径与高度数量不符");
    return machining::spine(lifted);
  }
  QVariantMap extrusionParams() const {
    QVariantMap parameters{
        {"type", operation},
        {"origin", xyz(origin)},
        {"normal", xyz(n)},
        {"x_axis", xyz(u)},
        {"support_point", xyz(supportPoint)},
        {"orientation_edge", referenceEdge},
        {"datum_plane", datum},
        {"keep_internal", keepInternal && (operation == "SolidExtrude" || shell())},
        {"edge_orientation", orientation->currentIndex()},
        {"end_condition", endKeys().at(limit)},
        {"extent", extent},
        {"reverse_depth", reverseDepth},
        {"distance", sign() * depth},
        {"machining_targets", bodyTargets.join(" ")},
        {"profile_mode", toolMode},
        {"profile_value", toolValue},
        {"profile_x", toolX},
        {"profile_y", toolY},
        {"loft_section", loftSection},
        {"loft_middle", loftMiddle},
        {"sweep_path", sweepPath},
        {"sweep_heights", sweepHeights},
        {"fixed_profile", fixedProfile},
        {"axis_angle", axisAngle},
        {"loft_tilt", loftTilt},
        {"contour_limits", contourLimits},
        {"target_index", targetIndex},
        {"target_center", xyz(targetCenter)},
        {"target_kind", targetKind},
        {"shell_area", shellArea}};
    if (toolMode == machining::Revolve) {
      parameters.insert("axis_entity_id", machiningAxis);
      parameters.insert("pitch", std::abs(pitch.advance));
      parameters.insert("flip_pitch", pitch.advance < 0.);
      parameters.insert("normal_to_path", pitch.normal);
      parameters.insert("angle_deg", rotationAngle());
    }
    return parameters;
  }
  void readExtrusion(const QVariantMap &d) {
    operation = d["type"].toString();
    keepInternal = d["keep_internal"].toBool();
    referenceEdge = d["orientation_edge"].toList();
    origin = gp_Pnt(coords(d["origin"]));
    supportPoint = d.contains("support_point")
                       ? gp_Pnt(coords(d["support_point"]))
                       : origin;
    n = gp_Dir(coords(d["normal"]));
    u = gp_Dir(coords(d["x_axis"]));
    frame = gp_Ax3(origin, n, u);
    up = frame.YDirection();
    datum = d["datum_plane"].toString();
    orientation->setCurrentIndex(d.value("edge_orientation", 0).toInt());
    limit = endKeys().indexOf(d["end_condition"].toString());
    extent = d["extent"].toInt();
    reverseDepth = d.value("reverse_depth", 10.).toDouble();
    require(limit >= 0 && extent >= 0 && extent <= 2, "缺少拉伸终止参数");
    flip = (d["distance"].toDouble() > 0) == subtract();
    depth = std::abs(d["distance"].toDouble());
    bodyTargets = tokens(d["machining_targets"].toString());
    toolMode = d["profile_mode"].toInt();
    machiningAxis = d["axis_entity_id"].toInt();
    pitch = RevolutionPitch::from(d);
    require(toolMode >= 0 && toolMode < modes().size(), "未知加工方式");
    toolValue = d.value("profile_value", 5.).toDouble();
    toolX = d["profile_x"].toDouble();
    toolY = d["profile_y"].toDouble();
    loftSection = d["loft_section"].toString();
    loftMiddle = d["loft_middle"].toList();
    contourLimits = d["contour_limits"].toList();
    sweepPath = d["sweep_path"].toString();
    sweepHeights = d["sweep_heights"].toList();
    fixedProfile = d["fixed_profile"].toBool();
    axisAngle = d["axis_angle"].toDouble();
    loftTilt = d["loft_tilt"].toDouble();
    targetIndex = d["target_index"].toInt();
    targetKind = d["target_kind"].toInt();
    if (d.contains("target_center"))
      targetCenter = gp_Pnt(coords(d["target_center"]));
  }
  void performExtrusion(TopoDS_Face target = {}) {
    auto parents = parentGroups();
    const bool multi = solids.Extent() > 1;
    require(!multi ||
                (!bodyTargets.empty() && parents.size() == solids.Extent()),
            "请重新选择加工目标体");
    QSet<int> active;
    for (auto &name : bodyTargets) {
      int i = parents.indexOf(name) + 1;
      require(i > 0 && i <= solids.Extent(), "目标体引用失效，请重选");
      active.insert(i);
    }
    if (!multi)
      active.insert(1);
    QList<TopoDS_Shape> picked;
    for (int i : active)
      picked << solids(i);
    auto stock = compound(picked);
    const auto sheets = freeFaces(shape);
    // During a plane repair the displayed parent may be several cuts
    // earlier than the saved tip, with a different set of shell faces.
    auto sheetNames = replay ? replay->parentShellGroups
                    : !editingId.isEmpty() ? editingParentShells
                                           : shellOwners(dataOf(part()));
    require(sheets.size() == sheetNames.size(), "独立壳面缺少对应面组，请复核部件");
    require(sheets.empty() || (!multi && !shell() && !keepInternal &&
            operation != "IntersectExtrude"), "混合部件请选择单体切削或合并加料");
    const auto &solidBase = sheets.empty() ? shape : stock;
    auto direction = gp_Vec(n) * sign();
    const double reach = span * 1.2 + origin.Distance(center(shape));
    const double forward = limit == 0 ? depth : reach;
    const double behind = limit == 0 ? (extent == 1   ? depth
                                        : extent == 2 ? reverseDepth
                                                      : 0)
                                     : 0;
    require(forward > 1e-7 && behind >= 0, "拉伸深度无效");
    TopTools_IndexedMapOfShape faces;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    if (limit == 1 || limit == 4)
      require(!target.IsNull(), "请重新选择终止面或目标体");
    if (limit == 4) {
      require(faces.Contains(target), "目标体无效");
      if (multi) {
        TopTools_IndexedMapOfShape candidates;
        for (int i = 1; i <= solids.Extent(); ++i) {
          TopTools_IndexedMapOfShape boundary;
          TopExp::MapShapes(solids(i), TopAbs_FACE, boundary);
          if (boundary.Contains(target)) {
            require(candidates.IsEmpty(), "请选择目标体的外表面");
            candidates = boundary;
          }
        }
        require(!candidates.IsEmpty(), "目标体无效");
        faces = candidates;
      }
      target.Nullify();
    }
    targetIndex = 0;
    contourLimits.clear();
    gp_Trsf local;
    local.SetDisplacement(
        gp_Ax3(), gp_Ax3(origin.Translated(direction * (-behind)), n, u));
    QList<TopoDS_Shape> pieces;
    int index = 0;
    double computedDepth = 0;
    const bool rotating = toolMode == machining::Revolve;
    auto sections = rotating ? revolution_profiles(profile, shell())
                             : sketch_sections(profile, openSection());
    if (rotating) {
      require(!sections.empty() && toolValue >= 1.e-6 &&
                  toolValue <= (pitch.advance ? 36000. : 360.),
              "请输入有效转角，超过一圈时必须包含平移");
      require(!machiningAxis || profile.resolve_axis(machiningAxis) > 0, "旋转轴失效，请重选");
    }
    std::vector<TopoDS_Shape> loftSections;
    TopoDS_Wire path;
    if (toolMode == machining::Guided) {
      SketchDocument doc;
      require(doc.from_yaml_string(sweepPath), "请绘制扫掠路径");
      path = sweepWire(doc);
      GProp_GProps props;
      BRepGProp::LinearProperties(path, props);
      depth = props.Mass();
    }
    if (toolMode == machining::Thicken)
      require(sections.size() == 1, "请选择一条连续曲线加厚");
    if (toolMode != machining::Straight)
      require((!shell() || rotating) && !limit && !extent, "变截面加工请选择单向指定深度");
    if (toolMode == machining::Loft) {
      auto append = [&](const QString &yaml) {
        SketchDocument doc;
        require(doc.from_yaml_string(yaml), "请选择有效的放样截面");
        auto other = sketch_sections(doc, false);
        require(sections.size() == 1 && other.size() == 1,
                "每个放样截面须为单一封闭外轮廓");
        loftSections.push_back(
            BRepBuilderAPI_Transform(other.front(), local, true).Shape());
      };
      for (const auto &item : loftMiddle)
        append(item.toMap()["data"].toString());
      append(loftSection);
    }
    for (const auto &section : sections) {
      ++index;
      auto base = BRepBuilderAPI_Transform(section, local, true).Shape();
      TopoDS_Shape piece, first;
      if (rotating) {
        auto turn = revolve_section(section, rotationAngle(), localAxis(), pitch);
        require(!turn.IsNull() && countShapes(turn, TopAbs_FACE) > 0 &&
                    (shell() ? countShapes(turn, TopAbs_SOLID) == 0 : mass(turn) > 1.e-8),
                "旋转截面跨轴或几何无效");
        piece = BRepBuilderAPI_Transform(turn, local, true).Shape();
      } else if (toolMode == machining::Straight) {
        BRepPrimAPI_MakePrism build(base, direction * (forward + behind));
        require(build.IsDone(), "无法生成拉伸工具");
        piece = build.Shape();
        first = build.FirstShape();
      } else {
        piece = toolMode == machining::Guided
                    ? machining::sweep(base, path, frame, sign(), fixedProfile)
                    : machining::tool(toolMode, base, frame, sign() * depth,
                                      toolValue, toolX, toolY, loftSections,
                                      loftTilt);
        require(!piece.IsNull() && BRepCheck_Analyzer(piece).IsValid() &&
                    countShapes(piece, TopAbs_SOLID) > 0 && mass(piece) > 1e-8,
                "加工工具无效，请检查截面和参数");
      }
      if (limit == 1 || limit == 3 || limit == 4) {
        int best = 0;
        double length = reach;
        TopoDS_Shape kept;
        for (int k = 1; k <= faces.Extent(); ++k) {
          auto candidate = TopoDS::Face(faces(k));
          if (!target.IsNull() && !candidate.IsSame(target))
            continue;
          auto end = clipped(piece, first, candidate);
          if (end.IsNull())
            continue;
          auto ratio =
              shell() ? area(end) / area(piece) : mass(end) / mass(piece);
          if (ratio > 1e-9 && ratio * reach < length) {
            length = ratio * reach;
            kept = end;
            best = k;
          }
        }
        require(
            best,
            QString("终止面未完整覆盖轮廓 %1 或方向无效，请重选").arg(index));
        // Next Face resolves each profile independently. Explicit face/body
        // modes retain their common reference for subsequent regeneration.
        auto kind =
            int(BRepAdaptor_Surface(TopoDS::Face(faces(best))).GetType());
        auto location = center(faces(best));
        if (limit == 3)
          contourLimits << QVariantMap{{"index", index},
                                       {"depth", length},
                                       {"kind", kind},
                                       {"center", xyz(location)}};
        else
          require(!targetIndex || targetIndex == best,
                  "指定目标不能完整终止所有轮廓");
        if (index == 1) {
          targetIndex = best;
          targetCenter = location;
          targetKind = kind;
        }
        computedDepth = qMax(computedDepth, length);
        piece = kept;
      }
      if (subtract()) {
        BRepAlgoAPI_Common overlap(stock, piece);
        bool hit = overlap.IsDone() && mass(overlap.Shape()) > 1.e-9;
        if (!hit && !sheets.empty()) {
          BRepAlgoAPI_Common patch(compound(sheets), piece);
          hit = patch.IsDone() && area(patch.Shape()) > 1.e-8;
        }
        requireFeature(hit, QString("轮廓 %1 未穿过实体或壳面，请翻向或重画").arg(index));
      }
      pieces << piece;
    }
    if (limit)
      depth = limit == 2 ? reach : computedDepth;
    auto prism = compound(pieces);
    TopoDS_Shape result;
    shellArea = 0;
    if (multi && !shell()) {
      require(!keepInternal || operation != "SolidExtrude",
              "多体加料请关闭保留内部边界");
      // Work on each selected cell, then imprint touching neighbours without
      // removing material from them. Check lineage before accepting the result.
      NCollection_List<TopoDS_Shape> args;
      for (int i = 1; i <= solids.Extent(); ++i) {
        auto body = solids(i);
        if (active.contains(i)) {
          if (operation == "SolidExtrude") {
            require(active.size() == 1, "加料时请选择一个目标体");
            BRepAlgoAPI_Fuse add(body, prism);
            require(add.IsDone(), "加料失败");
            body = add.Shape();
          } else if (operation == "IntersectExtrude") {
            BRepAlgoAPI_Common common(body, prism);
            require(common.IsDone(), "求交失败");
            body = common.Shape();
          } else {
            BRepAlgoAPI_Cut cut(body, prism);
            require(cut.IsDone(), "切削失败");
            body = cut.Shape();
          }
          require(countShapes(body, TopAbs_SOLID) == 1 &&
                      std::abs(mass(body) - mass(solids(i))) > 1e-8,
                  "目标体未被加工或被完全移除，请重选体域");
        }
        args.Append(body);
      }
      BRepAlgoAPI_Splitter imprint;
      imprint.SetArguments(args);
      imprint.Build();
      require(imprint.IsDone() &&
                  countShapes(imprint.Shape(), TopAbs_SOLID) == solids.Extent(),
              "目标发生交叠或分裂，请调整轮廓");
      result = imprint.Shape();
    } else if (shell()) {
      shellArea = area(prism);
      require(shellArea > 1e-8, "曲面面积为零");
      if (rotating && keepInternal) {
        NCollection_List<TopoDS_Shape> parts;
        parts.Append(shape);
        parts.Append(prism);
        BRepAlgoAPI_Splitter imprint;
        imprint.SetArguments(parts);
        imprint.Build();
        require(imprint.IsDone() && countShapes(imprint.Shape(), TopAbs_SOLID) == solids.Extent(),
                "壳面会切开实体，请调整截面");
        result = imprint.Shape();
      } else {
        result = compound({shape, prism});
      }
    } else if (operation == "SolidExtrude") {
      BRepAlgoAPI_Fuse fuse(solidBase, prism);
      require(fuse.IsDone(), "实体无法合并");
      fuse.SimplifyResult();
      result = fuse.Shape();
      TopTools_IndexedMapOfShape bodies;
      TopExp::MapShapes(result, TopAbs_SOLID, bodies);
      require(bodies.Extent() == 1, "加料轮廓未全部连接至目标实体");
      if (keepInternal) {
        NCollection_List<TopoDS_Shape> parts;
        parts.Append(shape);
        parts.Append(prism);
        BRepAlgoAPI_Splitter split;
        split.SetArguments(parts);
        split.Build();
        require(split.IsDone(), "无法保留内部边界");
        result = split.Shape();
      }
    } else if (operation == "IntersectExtrude") {
      BRepAlgoAPI_Common common(shape, prism);
      require(common.IsDone(), "求交失败");
      common.SimplifyResult();
      result = common.Shape();
    } else {
      BRepAlgoAPI_Cut cut(solidBase, prism);
      require(cut.IsDone(), "切削失败，请检查方向和深度");
      cut.SimplifyResult();
      result = cut.Shape();
    }
    QList<int> sheetSources;
    if (!sheets.empty())
      result = retainShells(result, prism, sheets, sheetNames, sheetSources);
    if (!editingId.isEmpty() && !replay) {
      auto feature =
          w->model_tree_adapter_->item_for_id(core::ObjectId(editingId));
      require(feature, "加工特征已失效");
      auto changes = extrusionParams();
      auto editedProfile = profile;
      rebuild(feature, "edit", changes, &editedProfile);
      return;
    }
    commit(result, true, false, {}, {}, false, sheetNames, sheetSources);
  }
  static gp_Pnt curvePoint(const TopoDS_Edge &edge, double fraction) {
    BRepAdaptor_Curve c(edge);
    if (fraction <= 0)
      return c.Value(c.FirstParameter());
    if (fraction >= 1)
      return c.Value(c.LastParameter());
    GCPnts_AbscissaPoint at(c, GCPnts_AbscissaPoint::Length(c) * fraction,
                            c.FirstParameter());
    if (!at.IsDone())
      return c.Value(c.FirstParameter() * (1. - fraction) +
                     c.LastParameter() * fraction);
    return c.Value(at.Parameter());
  }
  static std::optional<double> onCurve(const TopoDS_Edge &edge, gp_Pnt p) {
    double lo, hi;
    auto curve = BRep_Tool::Curve(edge, lo, hi);
    if (curve.IsNull())
      return {};
    GeomAPI_ProjectPointOnCurve projected(p, curve, lo, hi);
    if (projected.NbPoints() && projected.LowerDistance() < 1e-6)
      return projected.LowerDistanceParameter();
    BRepAdaptor_Curve c(edge);
    for (auto t : {lo, hi})
      if (c.Value(t).Distance(p) < 1e-6)
        return t;
    return {};
  }
  void imprint() {
    const bool path = partitionMethod == "ShortestPath";
    NCollection_List<TopoDS_Shape> objects, tools;
    for (int i = 1; i <= solids.Extent(); ++i)
      objects.Append(solids(i));
    if (path) {
      auto end = gp_Pnt(coords(partitionSpec["path_end"]));
      require(planePoint.Distance(end) > 1e-6, "起止点不能相同");
      tools.Append(BRepBuilderAPI_MakeEdge(planePoint, end).Edge());
    } else {
      for (auto value : partitionSpec["split_points"].toList())
        tools.Append(BRepBuilderAPI_MakeVertex(gp_Pnt(coords(value))).Vertex());
    }
    require(!tools.IsEmpty(), "切分位置无效");
    BRepAlgoAPI_Splitter op;
    op.SetArguments(objects);
    op.SetTools(tools);
    op.Build();
    require(op.IsDone(), "边面切分失败");
    auto result = op.Shape();
    auto kind = path ? TopAbs_FACE : TopAbs_EDGE;
    require(countShapes(result, kind) - countShapes(shape, kind) ==
                (path ? partitionSpec["face_count"].toInt() : tools.Extent()),
            path ? "路径未完整切开目标面，请选择边界上的两点"
                 : "切分点必须位于边的内部");
    commit(result, false);
  }
  bool curvedPartition() const {
    return partitionMethod == "ExtendFace" &&
           partitionSpec.contains("surface_radius");
  }
  TopoDS_Shape extendedSurface() const {
    double r = partitionSpec["surface_radius"].toDouble();
    QString kind = partitionSpec["surface_kind"].toString();
    double reach = span * 2 + center(shape).Distance(planePoint);
    if (kind == "Sphere")
      return BRepPrimAPI_MakeSphere(planePoint, r).Shape();
    if (kind == "Cone")
      return BRepPrimAPI_MakeCone(gp_Ax2(planePoint, planeNormal), 0.,
                                  r * reach, reach)
          .Shape();
    return BRepPrimAPI_MakeCylinder(
               gp_Ax2(planePoint.Translated(gp_Vec(planeNormal) * (-reach)),
                      planeNormal),
               r, 2 * reach)
        .Shape();
  }
  void split() {
    if (lowerDimension())
      return imprint();
    require(!selected.isEmpty(), "请至少选择一个区域");
    gp_Pln plane(planePoint, planeNormal);
    NCollection_List<TopoDS_Shape> objects, tools;
    TopoDS_Shape splitter;
    if (curvedPartition())
      splitter = extendedSurface();
    else
      splitter = BRepBuilderAPI_MakeFace(plane).Face();
    tools.Append(splitter);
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
      NCollection_List<TopoDS_Shape> all;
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

  static QStringList parentNames(const QVariantMap &fields) {
    auto names = fields.value("additional_parents").toStringList();
    auto primary = fields.value("parent_feature").toString();
    if (!primary.isEmpty())
      names.prepend(primary);
    return names;
  }
  static bool parentsReady(const QVariantMap &fields,
                           const QSet<QString> &enabled) {
    for (const auto &name : parentNames(fields))
      if (!enabled.contains(name))
        return false;
    return true;
  }
  // Stable topological order: two children of one parent may coexist. The
  // replay order of independent operations follows their creation order.
  QList<Row *> history(Row *r) {
    QList<Row *> remaining, ordered;
    QSet<QString> names, emitted;
    for (auto f : rows(root("Features"))) {
      auto d = dataOf(f);
      if (d["part"] != r->text(0))
        continue;
      require(!names.contains(f->text(0)) &&
                  !d.contains("unresolved_parent_feature") &&
                  !d.contains("unresolved_additional_parents"),
              "父特征引用不唯一，请先修复引用");
      names.insert(f->text(0));
      remaining << f;
    }
    while (!remaining.empty()) {
      auto it = std::find_if(remaining.begin(), remaining.end(), [&](Row *f) {
        return parentsReady(dataOf(f), emitted);
      });
      require(it != remaining.end(), "特征缺少父项或存在循环，请检查父特征");
      auto f = *it;
      require(ordered.empty() ||
                  !dataOf(f)["parent_feature"].toString().isEmpty(),
              "部件存在多个基本特征");
      ordered << f;
      emitted.insert(f->text(0));
      remaining.erase(it);
    }
    return ordered;
  }

  QSet<Row *> relatives(const QList<Row *> &chain, QSet<Row *> chosen,
                        bool parents = false) {
    QHash<QString, Row *> index;
    for (auto f : chain)
      index.insert(f->text(0), f);
    for (int i = 0; i < chain.size(); ++i) {
      auto f = chain[parents ? chain.size() - 1 - i : i];
      for (const auto &name : parentNames(dataOf(f))) {
        auto parent = index.value(name);
        if (parents && chosen.contains(f))
          chosen.insert(parent);
        if (!parents && chosen.contains(parent))
          chosen.insert(f);
      }
    }
    return chosen;
  }
  QSet<Row *> featureSelection(Row *focus, const QList<Row *> &chain) {
    QSet<Row *> picked;
    for (auto item : w->part_tree_->selectedItems()) {
      auto f = w->model_tree_adapter_->item_for_id(
          core::ObjectId(item->data(0, Qt::UserRole).toString()));
      if (f && f->parent() == root("Features"))
        picked.insert(f);
    }
    if (!picked.contains(focus))
      return {focus};
    for (auto f : picked)
      require(chain.contains(f), "批量操作仅支持同一部件内的特征");
    return picked;
  }

  static gp_XYZ coords(QVariant value) {
    auto xyz = value.toList();
    require(xyz.size() == 3, "特征坐标缺失");
    return gp_XYZ(xyz.at(0).toDouble(), xyz.at(1).toDouble(),
                  xyz.at(2).toDouble());
  }

  TopoDS_Edge findReferenceEdge() const {
    if (referenceEdge.size() != 2)
      return {};
    const auto point = referenceEdge[0].toList(),
               direction = referenceEdge[1].toList();
    if (point.size() != 3 || direction.size() != 3)
      return {};
    gp_Pnt at(point[0].toDouble(), point[1].toDouble(), point[2].toDouble());
    gp_Vec along(direction[0].toDouble(), direction[1].toDouble(),
                 direction[2].toDouble());
    if (!(along.Magnitude() > 1e-9))
      return {};
    for (TopExp_Explorer it(shape, TopAbs_EDGE); it.More(); it.Next()) {
      auto edge = TopoDS::Edge(it.Current());
      if (BRep_Tool::Degenerated(edge))
        continue;
      BRepAdaptor_Curve curve(edge);
      if (curve.GetType() == GeomAbs_Line &&
          curve.Line().Direction().IsParallel(gp_Dir(along), 1e-7) &&
          onCurve(edge, at))
        return edge;
    }
    return {};
  }
  void replayExtrusion(const QVariantMap &d) {
    readExtrusion(d);
    if (datum.isEmpty() && findSupport().IsNull()) {
      replay->broken = Replay::Support;
      requireFeature(false, "草图的父面引用失效，请重新选择草图平面和方向");
    }
    if (!referenceEdge.empty() && findReferenceEdge().IsNull()) {
      replay->broken = Replay::Direction;
      requireFeature(false, "定向边失效，请重选支承面及定向边或参考轴");
    }
    auto sketch = byName("Sketches", d["sketch"].toString());
    require(sketch, "加工草图已丢失");
    if (replay->linkedSketch == sketch)
      profile = *replay->linkedDraft;
    else if (replay->profileOwner == replay->target && replay->edited) {
      profile = *replay->edited;
      replay->edits << patch(sketch, {{"data", profile.to_yaml_string()}});
    } else if (replay->repairedSketches.contains(keyOf(replay->target))) {
      auto yaml = replay->repairedSketches.value(keyOf(replay->target));
      require(profile.from_yaml_string(yaml), "无法恢复上次重选的轮廓");
      replay->edits << patch(sketch, {{"data", yaml}});
    } else
      require(profile.from_yaml_string(dataOf(sketch)["data"].toString()),
              "无法读取加工草图");
    TopoDS_Face target;
    if (limit == 1 || limit == 4) {
      TopTools_IndexedMapOfShape faces;
      TopExp::MapShapes(shape, TopAbs_FACE, faces);
      for (int i = 1; i <= faces.Extent(); ++i) {
        auto candidate = TopoDS::Face(faces(i));
        BRepAdaptor_Surface s(candidate);
        if (limit == 4 && solids.Extent() == 1) {
          target = candidate;
          break;
        }
        if (targetIndex > 0) {
          if (int(s.GetType()) != targetKind ||
              center(candidate).Distance(targetCenter) > 1e-5)
            continue;
        } else {
          auto point = origin.Translated(gp_Vec(n) * d["distance"].toDouble());
          if (s.GetType() != GeomAbs_Plane ||
              !normal(candidate).IsParallel(n, 1e-7) ||
              s.Plane().Distance(point) > 1e-6)
            continue;
        }
        require(target.IsNull(), "存在多个终止面，请重新定位");
        target = candidate;
      }
    }
    performExtrusion(target);
  }
  // Use one local frame for the desktop and MCP. The reported face origin
  // need not be inside trimmed material (for example, a face with a hole).
  static gp_Dir defaultUp(const gp_Dir &axis) {
    return std::abs(axis.Y()) < .99 ? gp::DY() : gp::DZ();
  }
  static gp_Pnt planeOrigin(const TopoDS_Face &surface) {
    const auto plane = BRepAdaptor_Surface(surface).Plane();
    auto p = center(surface);
    const auto axis = plane.Axis().Direction();
    return p.Translated(gp_Vec(axis) * gp_Vec(p, plane.Location()).Dot(axis));
  }
  static gp_Pnt interiorPoint(const TopoDS_Face &surface) {
    const auto p = planeOrigin(surface);
    if (BRepClass_FaceClassifier(surface, p, 1e-7).State() == TopAbs_IN)
      return p;
    // Try interior UV samples before falling back to a boundary point.
    double a, b, c, d;
    BRepTools::UVBounds(surface, a, b, c, d);
    BRepAdaptor_Surface s(surface);
    for (int count : {4, 12})
      for (int i = 0; i < count; ++i)
        for (int j = 0; j < count; ++j) {
          auto q = s.Value(a + (b - a) * (i + .5) / count,
                           c + (d - c) * (j + .5) / count);
          if (BRepClass_FaceClassifier(surface, q, 1e-7).State() == TopAbs_IN)
            return q;
        }
    TopExp_Explorer edge(surface, TopAbs_EDGE);
    require(edge.More(), "草图面没有可定位的边界");
    return curvePoint(TopoDS::Edge(edge.Current()), .5);
  }
  template <class T> static QJsonArray jsonXYZ(const T &v) {
    return {v.X(), v.Y(), v.Z()};
  }
  static QJsonObject faceInfo(int id, const TopoDS_Face &f) {
    const auto type = BRepAdaptor_Surface(f).GetType();
    const auto label = type == GeomAbs_Plane ? "plane"
                     : type == GeomAbs_Cylinder ? "cylinder"
                     : type == GeomAbs_Cone ? "cone"
                     : type == GeomAbs_Sphere ? "sphere" : "other";
    QJsonObject info{{"face_id", id}, {"type", label}, {"area", area(f)}};
    if (type != GeomAbs_Plane)
      return info;
    auto axis = normal(f);
    auto x = defaultUp(axis).Crossed(axis);
    info["origin"] = jsonXYZ(planeOrigin(f));
    info["normal"] = jsonXYZ(axis);
    info["x_axis"] = jsonXYZ(x);
    info["y_axis"] = jsonXYZ(axis.Crossed(x));
    TopTools_IndexedMapOfShape edges;
    TopExp::MapShapes(f, TopAbs_EDGE, edges);
    QJsonArray lines;
    for (int k = 1; k <= edges.Extent(); ++k) {
      auto e = TopoDS::Edge(edges(k));
      if (BRep_Tool::Degenerated(e) || BRepAdaptor_Curve(e).GetType() != GeomAbs_Line)
        continue;
      lines.append(QJsonObject{{"edge_id", k}, {"start", jsonXYZ(curvePoint(e, 0))},
                               {"end", jsonXYZ(curvePoint(e, 1))}});
    }
    info["straight_edges"] = lines;
    return info;
  }

  QJsonObject listFaces(Row *r, const QJsonObject &args) const {
    const int offset = args.contains("offset") ? args["offset"].toInt(-1) : 0;
    const int page = args.contains("limit") ? args["limit"].toInt(-1) : 50;
    require(offset >= 0 && page >= 1 && page <= 100, "面列表范围无效");
    const auto data = dataOf(r);
    const auto path = data["brep"].toString();
    BRep_Builder builder;
    TopoDS_Shape body;
    require(QFileInfo(path).isFile() &&
                BRepTools::Read(body, path.toUtf8().constData(), builder),
            "无法读取部件几何");
    TopTools_IndexedMapOfShape faces, bodies;
    TopExp::MapShapes(body, TopAbs_FACE, faces);
    TopExp::MapShapes(body, TopAbs_SOLID, bodies);
    const bool shellOnly = bodies.IsEmpty() && data["region_dim"].toInt() == 2;
    require((!bodies.IsEmpty() || shellOnly) && !faces.IsEmpty() && offset <= faces.Extent(),
            "部件无可查询面或分页越界");
    const auto names = tokens(data["cell_groups"].toString());
    const auto sheets = freeFaces(body);
    const auto sheetNames = shellOnly ? tokens(data["region_groups"].toString())
                                      : shellOwners(data);
    if (shellOnly)
      require(sheetNames.size() == sheets.size(), "请先在属性模块恢复壳面域");
    ShellRegions shellIndex;
    shellIndex.index(body, sheetNames);
    QMap<QString, QString> effective;
    for (const auto &entry : data.value("section_assignments").toList()) {
      const auto a = entry.toMap();
      if (a.value("suppressed").toBool())
        continue;
      const auto name = a.value("region").toString();
      for (const auto &region :
           shellIndex.byGroup.value(name, QStringList{name}))
        effective[region] = a.value("section_id").toString();
    }
    const int last = offset + std::min(page, faces.Extent() - offset);
    QMap<int, QJsonArray> owners;
    for (int i = 1; i <= bodies.Extent() && i <= names.size(); ++i) {
      TopTools_IndexedMapOfShape boundary;
      TopExp::MapShapes(bodies(i), TopAbs_FACE, boundary);
      for (int k = 1; k <= boundary.Extent(); ++k) {
        const int index = faces.FindIndex(boundary(k));
        if (index > offset && index <= last)
          owners[index].append(names[i - 1]);
      }
    }
    QJsonArray entries;
    for (int i = offset + 1; i <= last; ++i) {
      auto item = faceInfo(i, TopoDS::Face(faces(i)));
      item["cell_groups"] = owners.value(i);
      if (owners.value(i).isEmpty() && sheetNames.size() == sheets.size())
        for (int j = 0; j < sheets.size(); ++j)
          if (faces(i).IsSame(sheets[j])) {
            const auto &region = shellIndex.names[j];
            item["shell_group"] = sheetNames[j];
            item["shell_region"] = region;
            if (effective.contains(region))
              item["effective_section_id"] = effective[region];
            auto property = [&](const QString &field) {
              const auto map = data.value(field).toMap();
              return map.value(region, map.value(sheetNames[j]));
            };
            const bool flipped = property("shell_normal_reversed").toBool();
            item["shell_normal_reversed"] = flipped;
            if (item["type"] == "plane") {
              auto n = normal(TopoDS::Face(faces(i)));
              if (flipped)
                n.Reverse();
              item["shell_normal"] = jsonXYZ(n);
            }
            const auto axis = property("material_axes").toList();
            if (axis.size() == 3) {
              item["material_axis"] = QJsonArray::fromVariantList(axis);
              item["material_angle"] = property("material_angles").toDouble();
              const auto frame = property("material_frames").toString();
              const auto datum = property("material_datums").toString();
              if (!datum.isEmpty()) {
                item["material_datum_id"] = datum;
                item.remove("material_axis");
              } else if (!frame.isEmpty())
                item["material_frame_feature_id"] = frame;
              const auto number = property("material_normal_axes").toInt();
              if (number)
                item["material_normal_axis"] = number;
              // A stale assignment must not hide other faces from a client.
              try {
                if (flipped || number || !datum.isEmpty() || item["type"] != "plane") {
                  const double angle = item["material_angle"].toDouble();
                  auto field = datumFrame(r, datum, number ? number : 3, angle);
                  const auto points = shellSites(TopoDS::Face(faces(i)), field.varying(), flipped);
                  require(!points.isEmpty(), "壳面无有效内部采样点");
                  if (!datum.isEmpty()) {
                    require(number != 0, "基准坐标系缺少法向轴");
                    item["material_coordinate_system"] = field.system;
                    if (!field.varying())
                      item["material_axis"] = jsonXYZ(field.basis.reference());
                  } else {
                    field.basis = number ? assignedFrame(r, sheetNames[j], frame, number)
                                         : vectorFrame(points.first().normal,
                                                       gp_Vec(coords(axis)), true);
                  }
                  if (number)
                    checkNormal(field, referenceSite(points, field));
                  if (field.varying()) {
                    QJsonArray contacts;
                    for (const auto &hit : shellPoles(TopoDS::Face(faces(i)), field)) {
                      QJsonObject contact{{"type", hit.segment() ? "segment" : "point"},
                                          {"point", jsonXYZ(hit.start)},
                                          {"material_error", "极轴处周向不唯一"}};
                      if (hit.segment())
                        contact["end"] = jsonXYZ(hit.end);
                      contacts.append(contact);
                    }
                    item["material_pole_contacts"] = contacts;
                  }
                  auto samples = sampleDirections(points, field);
                  if (item["type"] == "plane" && !field.varying()) {
                    const auto site = samples.first().toObject();
                    item["material_direction_1"] = site["direction_1"];
                    item["material_direction_2"] = site["direction_2"];
                  } else
                    item["material_samples"] = samples;
                }
              } catch (const Standard_Failure &) {
                item["material_error"] =
                    "无法计算壳面方向，请复核区域和参考坐标系";
              } catch (const std::exception &error) {
                item["material_error"] = QString::fromUtf8(error.what());
              }
            }
            break;
          }
      entries.append(item);
    }
    QJsonObject result{{"ok", true}, {"part_id", keyOf(r)}, {"name", r->text(0)},
                       {"face_count", faces.Extent()}, {"faces", entries},
                       {"cell_volumes", cellVolumes(bodies, names)},
                       {"cell_groups", QJsonArray::fromStringList(names)}};
    QJsonObject orientations;
    const auto saved = data["solid_orientations"].toMap();
    const auto probe = args["material_probe"].toObject();
    const auto probeGroup = probe["cell_group"].toString();
    QList<gp_Pnt> requested;
    if (args.contains("material_probe")) {
      const auto points = probe["points"].toArray();
      require(probe.size() == 2 && !probeGroup.isEmpty() && !points.isEmpty() &&
                  points.size() <= 32, "请指定一个体域和 1 至 32 个材料查询点");
      require(names.count(probeGroup) == 1 && saved.contains(probeGroup),
              "找不到已指派材料方向的查询体域");
      for (auto entry : points) {
        auto xyz = entry.toArray();
        require(xyz.size() == 3, "每个材料查询点需要三个部件坐标");
        for (auto v : xyz)
          require(v.isDouble() && std::abs(v.toDouble()) <= 1.e9,
                  "材料查询点坐标无效");
        requested.append(gp_Pnt(xyz[0].toDouble(), xyz[1].toDouble(), xyz[2].toDouble()));
      }
    }
    for (int index = 0; index < names.size(); ++index) {
      const auto &group = names[index];
      if (!saved.contains(group))
        continue;
      auto spec = saved.value(group).toMap();
      QJsonObject item = QJsonObject::fromVariantMap(spec);
      if (!effective.value(group).isEmpty())
        item["effective_section_id"] = effective.value(group);
      try {
        const auto frame = solidFrame(r, spec);
        item["coordinate_system"] = frame.system;
        require(names.size() == bodies.Extent(), "实体体域映射已失效");
        const auto &body = bodies(index + 1);
        if (!frame.varying()) {
          for (int a = 1; a <= 3; ++a)
            item["direction_" + QString::number(a)] =
                jsonXYZ(frame.basis.turned(a, frame.angle));
        } else {
          QJsonArray samples;
          for (const auto &pt : solidSites(body))
            samples.append(solidSample(frame, pt));
          item["material_samples"] = samples;
          if (samples.isEmpty())
            item["material_error"] = "缺少内部自动采样点，请指定材料查询点";
        }
        if (!requested.empty() && probeGroup == group) {
          BRepClass3d_SolidClassifier classifier(body);
          QJsonArray samples;
          for (const auto &pt : requested) {
            classifier.Perform(pt, 1.e-7);
            if (classifier.State() == TopAbs_IN)
              samples.append(solidSample(frame, pt));
            else
              samples.append(QJsonObject{{"point", jsonXYZ(pt)},
                  {"material_error", "查询点不在当前体域内部"}});
          }
          item["probe_samples"] = samples;
        }
      } catch (const Standard_Failure &) {
        item["material_error"] = "无法计算体域内的方向，请检查几何与基准系";
      } catch (const std::exception &error) {
        item["material_error"] = QString::fromUtf8(error.what());
      }
      orientations[group] = item;
    }
    if (!orientations.isEmpty())
      result["cell_orientations"] = orientations;
    if (!sheetNames.empty() && sheetNames.size() == sheets.size()) {
      result["shell_groups"] = QJsonArray::fromStringList(
          shellOnly ? sheetNames : tokens(data["shell_groups"].toString()));
      result["shell_face_count"] = int(sheets.size());
      result["shell_area"] = shellOnly ? area(body) : data["shell_area"].toDouble();
    }
    if (last < faces.Extent())
      result["next_offset"] = last;
    return result;
  }

  struct MachineRequest {
    QJsonArray parents;
    int faceId = 0;
    bool preview = false;
    bool allowShellSplit = false;
    QJsonObject result;
  };
  MachineRequest *machiningRequest = nullptr;

  void machineFace(Row *r, const QJsonObject &args, const SketchDocument &doc) {
    require(load(true, r, false, false) && part() == r && solids.Extent() > 0,
            "请选择有几何和预览网格的三维实体部件");
    require(!dataOf(r)["feature"].toString().isEmpty() && !history(r).empty(),
            "部件缺少可编辑的特征历史");
    TopTools_IndexedMapOfShape faces;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    const int id = args["face_id"].toInt(-1);
    require(id > 0 && id <= faces.Extent(), "请选择当前部件上的草图面");
    face = TopoDS::Face(faces(id));
    require(BRepAdaptor_Surface(face).GetType() == GeomAbs_Plane,
            "草图面必须是平面");
    n = normal(face);
    datum.clear();
    supportPoint = interiorPoint(face);
    origin = planeOrigin(face);
    if (args.contains("origin")) {
      auto p = args["origin"].toArray();
      require(p.size() == 3, "原点需要三个坐标");
      for (auto coordinate : p)
        require(coordinate.isDouble() && std::abs(coordinate.toDouble()) <= 1.e9,
                "原点坐标无效");
      origin = gp_Pnt(p[0].toDouble(), p[1].toDouble(), p[2].toDouble());
      require(BRepAdaptor_Surface(face).Plane().Distance(origin) <= 1.e-6,
              "草图原点不在所选平面上");
    }
    auto side = args.contains("orientation") ? args["orientation"].toString() : "right";
    auto index = QStringList{"right", "left", "top", "bottom"}.indexOf(side);
    require(index >= 0 && (!args.contains("orientation") || args.contains("edge_id")),
            "请选择定向直边及其位置");
    orientation->setCurrentIndex(index);
    if (args.contains("edge_id")) {
      TopTools_IndexedMapOfShape edges;
      TopExp::MapShapes(face, TopAbs_EDGE, edges);
      const int edgeId = args["edge_id"].toInt(-1);
      require(edgeId > 0 && edgeId <= edges.Extent(), "定向边不属于草图面");
      auto e = TopoDS::Edge(edges(edgeId));
      require(!BRep_Tool::Degenerated(e) && BRepAdaptor_Curve(e).GetType() == GeomAbs_Line,
              "请选择定向直边");
      setFrame(BRepAdaptor_Curve(e).Line().Direction(), curvePoint(e, .5));
    } else
      setFrame(defaultUp(n), {});
    const auto op = args["operation"].toString();
    if (args.contains("allow_shell_split")) {
      require(op == "cut" && args["allow_shell_split"].isBool(),
              "仅切削可指定布尔值 allow_shell_split");
      machiningRequest->allowShellSplit = args["allow_shell_split"].toBool();
    }
    const bool rotating = args["end_condition"] == "revolve";
    require(op == "cut" || op == "add" || op == "intersect" || (rotating && op == "shell"),
            "加工方式无效");
    operation = op == "cut" ? "CutExtrude" : op == "add" ? "SolidExtrude"
                : op == "shell" ? "ShellExtrude" : "IntersectExtrude";
    toolMode = rotating ? machining::Revolve : machining::Straight;
    toolValue = 5.;
    machiningAxis = 0;
    keepInternal = false;
    pitch = {};
    if (rotating) {
      require(!args.contains("flip") && !args.contains("depth") && !args.contains("target_face_id"),
              "旋转请用有符号 angle_deg 指定转向，不传拉伸参数");
      const auto requested = args.contains("axis_entity_id") ? args["axis_entity_id"].toInt(-1) : 0;
      require(!args.contains("axis_entity_id") || requested > 0, "构造线编号须为正整数");
      machiningAxis = doc.resolve_axis(requested);
      require(machiningAxis > 0, "请在截面中绘制构造线，多条时指定 axis_entity_id");
      if (args.contains("keep_internal")) {
        require((shell() || op == "add") && args["keep_internal"].isBool(),
                "仅旋转加料和旋转壳可保留内部边界");
        keepInternal = args["keep_internal"].toBool();
      }
      for (const auto &key : {"flip_pitch", "normal_to_path"})
        require(!args.contains(key) || (args.contains("pitch") && args[key].isBool()),
                "平移方向和路径法向需要螺距");
      if (args.contains("pitch")) {
        const auto value = args["pitch"].toDouble();
        require(value >= 1.e-6 && value <= 1.e9, "螺距应为正值");
        pitch = RevolutionPitch::from(args.toVariantMap());
      }
      const auto angle = args["angle_deg"].toDouble();
      toolValue = std::abs(angle);
      flip = (angle < 0.) == subtract();
      limit = 0;
      depth = 1.; // Legacy signed distance stores the direction for all profile modes.
    } else {
      for (const auto &key : {"angle_deg", "axis_entity_id", "pitch", "flip_pitch", "normal_to_path", "keep_internal"})
        require(!args.contains(key), "非旋转加工不接受旋转参数");
      require(!args.contains("flip") || args["flip"].isBool(), "flip 须为布尔值");
      flip = args["flip"].toBool();
      limit = QStringList{"blind", "up_to_face", "through_all", "next_face"}
                  .indexOf(args["end_condition"].toString());
      require(limit >= 0 && !(limit == 2 && op == "add"), "终止方式无效，加料不支持贯穿");
      require((limit == 0) == args.contains("depth") &&
                  (limit == 1) == args.contains("target_face_id"),
              "给定深度仅传 depth，到指定面仅传 target_face_id");
      depth = args["depth"].toDouble();
      require(limit != 0 || (depth >= 1.e-6 && depth <= 1.e9), "给定深度必须为正数");
    }
    TopoDS_Face target;
    if (limit == 1) {
      auto targetId = args["target_face_id"].toInt(-1);
      require(targetId > 0 && targetId <= faces.Extent() && targetId != id,
              "请另选有效的终止面");
      target = TopoDS::Face(faces(targetId));
    }
    bodyTargets.clear();
    if (args.contains("target_groups")) {
      auto entries = args["target_groups"].toArray();
      require(!entries.empty(), "请指定目标体域");
      for (auto value : entries) {
        const auto key = value.toString();
        require(groups.contains(key) && !bodyTargets.contains(key), "体域无效或重复");
        bodyTargets << key;
      }
    }
    toolX = toolY = axisAngle = loftTilt = 0;
    extent = targetIndex = targetKind = 0;
    targetCenter = gp_Pnt();
    reverseDepth = 10;
    fixedProfile = false;
    loftSection.clear();
    loftMiddle.clear();
    sweepPath.clear();
    sweepHeights.clear();
    profile = doc;
    performExtrusion(target);
  }

  QJsonObject partGeometry(Row *r, const QJsonObject &args, const SketchDocument *doc) {
    if (replay || machiningRequest || (doc && (phase != Idle || failed ||
        failureDialog->isVisible() || showingRelations || dialog || !editingId.isEmpty())))
      return {{"ok", false}, {"code", "EDITOR_BUSY"}, {"error", "请先结束部件操作"}};
    MachineRequest request;
    if (!doc) {
      safe([&] { request.result = listFaces(r, args); });
    } else {
      request.preview = args["dry_run"].toBool();
      request.faceId = args["face_id"].toInt();
      QScopedValueRollback<MachineRequest *> guard(machiningRequest, &request);
      auto previous = part();
      const auto previousSide = orientation->currentIndex();
      safe([&] { machineFace(r, args, *doc); });
      orientation->setCurrentIndex(previousSide);
      if (!request.preview && request.result["ok"].toBool())
        return request.result;
      if (!request.result["ok"].toBool())
        request.result = {{"ok", false}, {"code", "MACHINING_FAILED"}, {"error", hint->text()}};
      if (previous)
        safe([&] { load(true, previous, false, false); });
      else {
        owner.clear();
        shape.Nullify();
        solids.Clear();
        regions.Clear();
      }
    }
    if (request.result.empty())
      return {{"ok", false}, {"code", "FACE_QUERY_FAILED"}, {"error", hint->text()}};
    return request.result;
  }

  void regenerate(Row *focus, const QString &action, QVariantMap changed,
                  const SketchDocument *source, Replay &plan) {
    plan.shellDisplacements.clear();
    auto r = byName("Parts", dataOf(focus)["part"].toString());
    require(r, "找不到源部件");
    auto chain = history(r);
    int index = chain.indexOf(focus);
    require(index >= 0, "特征不属于当前部件");
    auto base = chain.first();
    if (source && index > 0) {
      plan.profileOwner = focus;
      plan.edited = source;
      source = nullptr;
    }
    const auto operation = dataOf(base)["type"].toString();
    const bool baseShell = operation == "Revolve" && dataOf(r)["base_shape"] == "Shell" &&
                           chain.size() == 1;
    require(baseShell || (QStringList{"Extrude", "Revolve", "Sweep"}.contains(operation) &&
                          dataOf(r).value("base_shape", "Solid") == "Solid"),
            "重新生成需要三维实体基体或独立旋转壳");
    if (!plan.linkedSketch)
      w->model_tree_->setCurrentItem(r);
    require(load(true, r, false, !plan.linkedSketch) && part() == r,
            "无法读取上一次保存的部件");
    if (action == "delete") {
      require(!plan.affected.contains(base),
              "请从部件菜单删除包含基本特征的整个部件");
      for (int j = chain.size() - 1; j >= 0; --j) {
        if (!plan.affected.contains(chain[j]))
          continue;
        auto remove = patch(chain.takeAt(j), {});
        remove.action = ModelEdit::Remove;
        plan.edits << remove;
      }
    }
    QList<Row *> active;
    QSet<QString> enabled;
    for (int i = 0; i < chain.size(); ++i) {
      auto f = chain[i];
      auto d = dataOf(f);
      bool disabled = d["suppressed"].toBool();
      const bool autoSuppressed = d["regeneration_failed"].toBool();
      if ((action == "edit" || action == "regenerate") && autoSuppressed &&
          (!i || parentsReady(d, enabled)))
        disabled = false;
      const bool keep = (action == "keep" || plan.linkedSketch) &&
                        plan.affected.contains(f);
      if (keep || (action == "suppress" && plan.affected.contains(f)))
        disabled = true;
      if ((action == "resume" && plan.affected.contains(f)) || action == "all")
        disabled = false;
      require(i || !disabled, "不能抑制基本特征");
      // Explicitly suppressed siblings remain suppressed after a repair.
      const bool failedNow = keep && !d["suppressed"].toBool();
      if (plan.linkedSketch) {
        if (keep && (failedNow || autoSuppressed))
          plan.suppressed.append(keyOf(f));
        if (autoSuppressed && !disabled)
          plan.resumed.append(keyOf(f));
      }
      const bool retryLater =
          disabled && (failedNow || autoSuppressed) &&
          !(action == "suppress" && plan.affected.contains(f));
      if (disabled != d["suppressed"].toBool() || autoSuppressed != retryLater ||
          plan.failureReasons.contains(f)) {
        QVariantMap status{{"suppressed", disabled}, {"regeneration_failed", retryLater}};
        if (plan.failureReasons.contains(f) || (!retryLater && d.contains("regeneration_error")))
          status["regeneration_error"] = plan.failureReasons.value(f);
        plan.edits << patch(f, status);
      }
      if (disabled)
        continue;
      require(!i || parentsReady(d, enabled), "请先恢复父特征");
      enabled.insert(f->text(0));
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
      if (f != focus && plan.repairs.contains(keyOf(f)))
        values.insert(plan.repairs.value(keyOf(f)));
      if (!values.isEmpty())
        plan.edits << patch(f, values);
      d.insert(values);
      plan.definitions.insert(f, d);
    }
    plan.last = active.last();
    // Attribute an invalid assembly to the requested change, before
    // replaying the base or producing any temporary geometry.
    if (!baseShell && plan.definitions[plan.last]["type"] != "ShellFromSolid") {
      plan.target = focus;
      checkSolidInstances(r);
    }
    plan.target = base;
    auto sketch = byName("Sketches", dataOf(base)["sketch"].toString());
    require(sketch, "找不到基础草图");
    SketchDocument original, path, savedPath;
    const bool pathEdit = operation == "Sweep" &&
                          w->editing_feature_id_ == keyOf(base) &&
                          w->draft_definition_["editing_path"].toBool();
    if (operation == "Sweep") {
      auto route = byName("Sketches", dataOf(base)["path_sketch"].toString());
      require(route && savedPath.from_yaml_string(dataOf(route)["data"].toString()),
              "找不到原扫掠路径");
      if (route == plan.linkedSketch)
        path = *plan.linkedDraft;
      else if (pathEdit) {
        require(w->active_sketch_doc_ &&
                    path.from_yaml_string(w->active_sketch_doc_->to_yaml_string()),
                "找不到扫掠路径");
        plan.edits << patch(route, {{"data", path.to_yaml_string()}});
      } else
        path = savedPath;
      const auto ends = sketch_junctions(path);
      require(ends.size() == 2 && ends[0].degree == 1 && ends[1].degree == 1 &&
                  path.closed_loops().empty(), "扫掠路径须为一条连续开放曲线");
    }
    if (sketch == plan.linkedSketch)
      source = plan.linkedDraft;
    if (sketch == plan.linkedSketch && !baseShell) {
      QSet<int> closed;
      for (const auto &loop : source->closed_loops())
        for (int edge : loop)
          closed.insert(edge);
      require(!closed.empty() && closed.size() == source->profile_count() &&
                  sketch_junctions(*source).empty(),
              "实体轮廓未闭合或含分支，请检查端点");
    }
    if (!source) {
      require(original.from_yaml_string(dataOf(sketch)["data"].toString()),
              "无法读取基础草图");
      source = &original;
    } else if (!plan.linkedSketch && !pathEdit && w->editing_feature_id_ == keyOf(base)) {
      plan.edits << patch(sketch, {{"data", source->to_yaml_string()}});
    }
    if (baseShell && source != &original) {
      // Physical names are positional. Equal face counts alone do not
      // protect assignments after splitting or joining two profile chains.
      require(original.from_yaml_string(dataOf(sketch)["data"].toString()) &&
                  shell_chains(original) == shell_chains(*source),
              "旋转壳轮廓连接关系已改变，请复核面组");
    }
    const double distance = plan.definitions[base]["distance"].toDouble();
    const int axisId = plan.definitions[base]["axis_entity_id"].toInt();
    QTemporaryDir temporary;
    require(temporary.isValid(), "无法创建重建目录");
    auto brep = temporary.filePath("base.brep");
    {
      ModelScope scope;
      plan.progress->setRange(0, active.size() + 1);
      checkpoint(0, base);
      FeatureResult out;
      kernel([&] {
        if (baseShell)
          out = section_sketch(*source, "Shell", operation, distance, brep, axisId,
                               RevolutionPitch::from(plan.definitions[base]));
        else if (operation == "Revolve")
          out = revolve_sketch(*source, distance, brep, axisId,
                               RevolutionPitch::from(plan.definitions[base]));
        else if (operation == "Sweep")
          out = sweep_section(*source, path, true, brep);
        else
          out = extrude_sketch(*source, distance, brep);
        scope.temporary = out.gmsh_model_name.toStdString();
      });
      require(out.ok, out.error);
      BRep_Builder builder;
      require(BRepTools::Read(shape, brep.toUtf8().constData(), builder),
              "无法读取基础特征实体");
      Bnd_Box box;
      BRepBndLib::Add(shape, box);
      span = box.CornerMin().Distance(box.CornerMax());
    }
    QStringList baseGroups;
    const auto prior = dataOf(base);
    const auto oldGroups = tokens(prior["cell_groups"].toString());
    // Use the base feature's BREP, not the last machined shape. Its
    // original groups drive downstream target selection on every replay.
    if (oldGroups.size() > 1 || countShapes(shape, TopAbs_SOLID) > 1) {
      SketchDocument saved;
      require(saved.from_yaml_string(dataOf(sketch)["data"].toString()),
              "无法读取原始多体草图");
      const auto oldKeys = profile_cell_keys(saved, operation, prior["distance"].toDouble(),
                                             prior["brep"].toString(), &savedPath,
                                             prior["axis_entity_id"].toInt(), RevolutionPitch::from(prior));
      const auto newKeys = profile_cell_keys(*source, operation, distance, brep, &path, axisId,
                                             RevolutionPitch::from(plan.definitions[base]));
      require(!oldKeys.empty() && oldGroups.size() == oldKeys.size() &&
                  oldKeys.size() == newKeys.size(),
              "基础体域数量改变或几何不匹配，请检查各闭环");
      for (const auto &key : newKeys) {
        const auto i = oldKeys.indexOf(key);
        require(i >= 0 && !oldGroups[i].isEmpty() && !baseGroups.contains(oldGroups[i]),
                "轮廓或内孔归属改变，无法确认原体域");
        baseGroups.append(oldGroups[i]);
      }
    }
    const bool hollowHelix = !baseShell && operation == "Revolve" &&
        plan.definitions[base].value("pitch").toDouble() > 0. &&
        int(source->closed_loops().size()) > countShapes(shape, TopAbs_SOLID);
    commit(shape, false, true, {}, baseGroups, hollowHelix);
    for (int i = 1; i < active.size(); ++i) {
      plan.target = active[i];
      checkpoint(i, plan.target);
      auto d = plan.definitions[plan.target];
      if (d["type"] == "ShellFromSolid") {
        fromSolid(tokens(d["shell_targets"].toString()));
      } else if (machiningType(d["type"].toString())) {
        replayExtrusion(d);
      } else {
        require(d["type"] == "Partition", "不支持的后继特征");
        partitionMethod = d.value("partition_method", "Plane").toString();
        partitionSpec = d;
        planePoint = gp_Pnt(coords(d["point"]));
        planeNormal = gp_Dir(coords(d["normal"]));
        selected.clear();
        auto targets = tokens(d["partition_targets"].toString());
        if (!lowerDimension()) {
          if (targets.isEmpty()) {
            require(solids.Extent() == 1, "多体切分缺少所选体");
            selected.insert(1);
          } else
            for (const auto &name : targets) {
              int index = plan.parentGroups.indexOf(name);
              requireFeature(index >= 0, "切分目标体失效，请重新选择");
              selected.insert(index + 1);
            }
        }
        split();
      }
    }
  }
  // Retry just this part with the failed branch disabled. Earlier parts
  // remain staged. The final commit checks the exact suppression set across
  // all parts, so permission for a previous failure cannot hide a new one.
  void replayLinkedHistory(const QList<Row *> &chain, Replay &plan) {
    const auto editCount = plan.edits.size();
    const auto fileCount = plan.files.size();
    const auto featureCount = plan.featureCount;
    plan.affected.clear();
    plan.failures = {};
    for (;;) {
      plan.featureCount = featureCount;
      plan.parentGroups.clear();
      plan.parentShellGroups.clear();
      plan.featureIds = {};
      plan.suppressed = {};
      plan.resumed = {};
      plan.broken = Replay::None;
      plan.target = chain.first();
      try {
        regenerate(chain.first(), "edit", {}, nullptr, plan);
        return;
      } catch (const FeatureFailure &error) {
        checkReplay();
        if (plan.target == chain.first() || !chain.contains(plan.target) ||
            plan.affected.contains(plan.target))
          throw;
        const auto branch = relatives(chain, {plan.target});
        const auto owner = dataOf(plan.target)["part"].toString();
        auto part = byName("Parts", owner);
        require(part, "失败特征缺少关联部件");
        const QJsonObject failure{{"feature_id", keyOf(plan.target)},
                                  {"name", plan.target->text(0)},
                                  {"part_id", keyOf(part)}, {"part", owner},
                                  {"error", QString::fromUtf8(error.what())}};
        plan.failures.append(failure);
        plan.branchFailures.append(failure);
        for (auto f : chain) {
          if (!branch.contains(f) || plan.affected.contains(f))
            continue;
          const auto fields = dataOf(f);
          if (fields["suppressed"].toBool() &&
              !fields["regeneration_failed"].toBool())
            continue;
          plan.failureReasons[f] = f == plan.target
              ? QString::fromUtf8(error.what())
              : QString("依赖的特征 %1 重建失败").arg(plan.target->text(0));
          plan.required.insert(keyOf(f));
          plan.suppressionOrder << keyOf(f);
        }
        // Suppress in the temporary history only. Continue to check
        // independent branches even when no permission was provided.
        plan.affected.unite(branch);
        while (plan.files.size() > fileCount) {
          const auto path = plan.files.last();
          require(!QFileInfo::exists(path) || QFile::remove(path),
                  "无法清理临时文件，已停止重建");
          plan.files.removeLast();
        }
        plan.edits.resize(editCount);
        // If the last active step failed, this chain cannot reveal any
        // further failures. Avoid remeshing it solely to reject the batch.
        if (plan.target == plan.last && !plan.allowed.contains(plan.required)) {
          if (plan.stageOnly)
            return;
          plan.recoverable = true;
          throw;
        }
      }
    }
  }

  // A shared sketch is one edit. Stage every dependent history and publish
  // only once, with the final part's kernel model still current. The same
  // path validates a preview, including the model transaction and mesh.
  QJsonObject regenerateLinked(Row *sketch, const SketchDocument &draft,
                               bool preview, const QStringList &keepChanges) {
    if (phase != Idle || replay || failed || failureDialog->isVisible() ||
        showingRelations || dialog)
      return {{"ok", false}, {"code", "EDITOR_BUSY"},
              {"error", "请先完成部件操作或处理上一次重建失败"}};
    Replay plan;
    plan.session = w->model_session_.session_id();
    plan.revision = w->model_session_.revision();
    plan.linkedSketch = sketch;
    plan.linkedDraft = &draft;
    plan.allowed = QSet<QString>(keepChanges.cbegin(), keepChanges.cend());
    plan.preview = preview;
    plan.edits << patch(sketch, {{"data", draft.to_yaml_string()}});
    ReplayProgress progress(w);
    plan.progress = &progress;
    QScopedValueRollback<Replay *> guard(replay, &plan);
    const auto previous = part();
    auto restore = qScopeGuard([&] {
      if (plan.committed)
        return;
      selected.clear();
      bool restored = false;
      if (previous && plan.session == w->model_session_.session_id() &&
          plan.revision == w->model_session_.revision())
        safe([&] { restored = load(true, previous, false, false); });
      if (!restored) {
        owner.clear();
        shape.Nullify();
        solids.Clear();
        regions.Clear();
      }
    });
    safe([&] {
      const auto name = sketch->text(0);
      auto uses = [&](Row *item) {
        const auto d = dataOf(item);
        return d["sketch"] == name || d["path_sketch"] == name;
      };
      QList<Row *> parts;
      for (auto f : rows(root("Features"))) {
        if (!uses(f))
          continue;
        plan.target = f;
        auto r = byName("Parts", dataOf(f)["part"].toString());
        require(r, "引用草图的特征缺少对应部件");
        if (!parts.contains(r))
          parts << r;
        require(!dataOf(f)["suppressed"].toBool() ||
                    dataOf(f)["regeneration_failed"].toBool(),
                "请先恢复手工抑制且直接引用该草图的特征");
      }
      for (auto r : rows(root("Parts")))
        require(!uses(r) || parts.contains(r), "部件引用草图但没有对应的特征");
      require(!parts.empty(), "没有可重建的关联部件");
      // The last replayed part owns the final mesh and viewport. Keep the
      // desktop editor on the occurrence from which the user opened it.
      if (w->active_sketch_doc_ && !w->editing_feature_id_.isEmpty()) {
        auto selected = byName("Parts", w->draft_part_name_);
        if (selected && parts.removeOne(selected))
          parts.append(selected);
      }
      progress.show();
      for (auto r : parts) {
        auto chain = history(r);
        require(!chain.empty(), "部件没有特征历史");
        for (auto f : chain) {
          plan.target = f;
          auto data = dataOf(f);
          require(!data["pending"].toBool(), "请先在桌面处理待更新的特征");
          if (uses(f)) {
            const bool base = f == chain.first() &&
                              (data["sketch"] == name ||
                               (data["type"] == "Sweep" && data["path_sketch"] == name));
            require(base || (machiningType(data["type"].toString()) &&
                             data["sketch"] == name),
                    "该关联特征不支持草图重建");
          }
        }
        plan.stageOnly = r != parts.last();
        replayLinkedHistory(chain, plan);
      }
    });
    if (plan.committed || plan.validated) {
      const auto summary = QString("%1 %2 个关联部件，%3 个特征")
                               .arg(preview ? "已预演重建" : "已重新生成")
                               .arg(plan.parts.size()).arg(plan.featureCount);
      say(plan.required.isEmpty()
              ? summary
              : summary + QString(" · 保留更改，抑制 %1 项").arg(plan.required.size()));
      return {{"ok", true}, {"regeneration", plan.parts},
              {"invalidated", QJsonArray::fromStringList(plan.invalidated)}};
    }
    QJsonObject error{{"ok", false},
                      {"code", plan.cancelled ? "REGENERATION_CANCELLED"
                                              : "REGENERATION_FAILED"},
                      {"error", hint->text()}};
    if (plan.mismatched) {
      error["code"] = "SUPPRESSION_MISMATCH";
      error["field"] = "keep_changes_for";
    }
    if (plan.recoverable || plan.mismatched) {
      error["required_suppression_ids"] =
          QJsonArray::fromStringList(plan.suppressionOrder);
      error["failures"] = plan.branchFailures;
    }
    if (plan.recoverable) {
      const auto first = plan.branchFailures.first().toObject();
      error["error"] = first["error"];
      error["failed_feature_id"] = first["feature_id"];
      error["failed_feature"] = first["name"];
      say(QString("已撤销更改 · %1 项失败，涉及 %2 项特征")
              .arg(plan.branchFailures.size()).arg(plan.required.size()));
    } else if (!plan.mismatched && plan.session == w->model_session_.session_id() &&
        plan.revision == w->model_session_.revision() && plan.target) {
      error["failed_feature_id"] = keyOf(plan.target);
      error["failed_feature"] = plan.target->text(0);
      say(QString("已撤销更改 · %1 · %2").arg(plan.target->text(0), hint->text()));
    }
    return error;
  }

  QLabel *rebuildLabel;
  QPushButton *keepChanges;
  QDialog *failureDialog;
  QWidget *summaryBar;
  QString failedSession, failedStep;
  qint64 failedRevision = 0;
  QVariantMap failedChanges;
  void handleFailure(bool keep) {
    require(failedSession == w->model_session_.session_id() &&
                failedRevision == w->model_session_.revision(),
            "模型已改变，请重新编辑");
    auto base = w->model_tree_adapter_->item_for_id(core::ObjectId(retryId));
    auto target =
        w->model_tree_adapter_->item_for_id(core::ObjectId(failedStep));
    require(base && target, "特征已失效");
    auto part = byName("Parts", dataOf(base)["part"].toString());
    require(part, "找不到所属部件");
    auto chain = history(part);
    if (keep) {
      require(chain.contains(target) && target != chain.first(),
              "无法抑制基本特征");
      rebuild(base, "keep", failedChanges, nullptr, relatives(chain, {target}));
      return;
    }
    QList<ModelEdit> rollback;
    for (auto entry : chain) {
      auto fields = dataOf(entry);
      if (!fields["pending"].toBool())
        continue;
      fields.remove("pending");
      fields.remove("pending_values");
      fields.remove("pending_distance");
      auto reset = patch(entry, fields);
      reset.action = ModelEdit::Replace;
      reset.name = entry->text(0);
      rollback << reset;
    }
    if (!rollback.empty()) {
      auto res = w->apply_model_edits(rollback, ModelSession::Draft);
      require(res.ok, res.error);
    }
    failureDialog->hide();
    failed.reset();
    rebuildLabel->setProperty("failedReference", QVariant());
    update();
    say("已撤销更改，保留上次成功生成的部件");
  }
  void displayRebuild(bool error) {
    summaryBar->hide();
    failureDialog->hide();
    if (error) {
      static_cast<QVBoxLayout *>(failureDialog->layout())
          ->insertWidget(0, rebuildLabel);
      rebuildLabel->show();
      failureDialog->adjustSize();
      failureDialog->move(w->mapToGlobal(QPoint(12, 110)));
      failureDialog->show();
      failureDialog->raise();
    } else {
      summaryBar->layout()->addWidget(rebuildLabel);
      rebuildLabel->show();
      summaryBar->show();
    }
  }
  bool rebuild(Row *focus, QString action, QVariantMap changes = {},
               const SketchDocument *source = nullptr,
               QSet<Row *> affected = {}) {
    require(!replay, "请等待当前重建结束");
    bool repair = replacingFailed && failed && keyOf(focus) == failed->feature;
    cancel();
    failureDialog->hide();
    summaryBar->hide();
    retryId = keyOf(focus);
    if (!w->active_sketch_doc_)
      w->module_tabs_->setCurrentIndex(1);
    Replay plan;
    plan.affected = affected;
    plan.session = w->model_session_.session_id();
    plan.revision = w->model_session_.revision();
    ReplayProgress progress(w);
    progress.show();
    plan.progress = &progress;
    if (repair) {
      plan.repairs = failed->repairs;
      plan.repairedSketches = failed->sketches;
      plan.repairs.remove(keyOf(focus));
    }
    failed.reset();
    rebuildLabel->setProperty("failedReference", QVariant());
    relocate->hide();
    QScopedValueRollback<Replay *> guard(replay, &plan);
    safe([&] { regenerate(focus, action, changes, source, plan); });
    progress.hide();
    if (plan.session != w->model_session_.session_id() ||
        (!plan.committed && plan.revision != w->model_session_.revision()))
      return false;
    if (plan.cancelled) {
      selected.clear();
      safe([this] { load(true); });
      rebuildLabel->setText("已取消重新生成 · 原几何、网格和特征定义保持不变");
      rebuildLabel->setStyleSheet("");
      displayRebuild(false);
      return false;
    }
    if (!plan.committed) {
      failedStep = keyOf(plan.target ? plan.target : focus);
      failedSession = plan.session;
      failedRevision = plan.revision;
      failedChanges = changes;
      keepChanges->setEnabled(
          plan.target &&
          !dataOf(plan.target)["parent_feature"].toString().isEmpty() &&
          !w->active_sketch_doc_ &&
          (action == "regenerate" ||
           (action == "edit" && changes.contains("distance") &&
            dataOf(focus)["parent_feature"].toString().isEmpty())));
      if (plan.target && plan.broken != Replay::None &&
          machiningType(dataOf(plan.target)["type"].toString()) &&
          !w->active_sketch_doc_ && !plan.parentPreview.isEmpty() &&
          plan.definitions.contains(plan.target) &&
          (changes.contains("distance") || action == "regenerate")) {
        auto recovery = std::make_unique<FailedEdit>();
        recovery->feature = keyOf(plan.target);
        recovery->repairs = plan.repairs;
        recovery->sketches = plan.repairedSketches;
        if (action == "edit" && plan.target != focus) {
          recovery->repairs.insert(keyOf(focus), changes);
          if (source && plan.profileOwner == focus)
            recovery->sketches.insert(keyOf(focus), source->to_yaml_string());
        }
        recovery->session = plan.session;
        recovery->owner = owner;
        recovery->point = supportPoint;
        recovery->edgeFailure = plan.broken == Replay::Direction;
        recovery->revision = w->model_session_.revision();

        recovery->parent = shape;
        recovery->parentGroups = plan.parentGroups;
        recovery->parentShellGroups = plan.parentShellGroups;
        if (recovery->files.isValid() &&
            QFile::copy(plan.parentPreview, recovery->preview())) {
          failed = std::move(recovery);
          relocate->show();
        }
      }
      auto error = hint->text();
      auto object = plan.target ? plan.target->text(0) : focus->text(0);
      selected.clear();
      safe([this] { load(true); });
      if (plan.target)
        w->model_tree_->setCurrentItem(plan.target);
      if (failed && failed->edgeFailure && referenceEdge.size() == 2) {
        safe([this] {
          failed->point = gp_Pnt(coords(referenceEdge[0]));
          failed->edge = findReferenceEdge();
        });
      }
      rebuildLabel->setProperty("repairCount",
                                failed ? int(failed->repairs.size()) : 0);
      if (failed && !failed->repairs.empty())
        error += QString(" · 已暂存 %1 项上游编辑，重选成功后一起提交")
                     .arg(failed->repairs.size());
      rebuildLabel->setProperty("failedReference",
                                failed ? (failed->edgeFailure ? "edge" : "face")
                                       : "feature");
      rebuildLabel->setText(QString("%1 重建失败 · %2。已保留上次几何与网格，请检查父特征、支承面和尺寸后重试。")
                                .arg(object, error));
      rebuildLabel->setStyleSheet("color:#b74619");
    } else {
      rebuildLabel->setText(
          action == "keep"
              ? "已保留更改 · "
                "失败特征及相关子项已抑制，修正后重新生成将自动恢复"
              : "重建成功 · 已更新几何与网格，请复核截面和分析输入");
      rebuildLabel->setStyleSheet("color:#146746");
    }
    displayRebuild(!plan.committed);
    raise();
    update();
    return plan.committed;
  }

  struct FailedEdit {
    QString feature, session, owner;
    QStringList parentGroups, parentShellGroups;
    QHash<QString, QVariantMap> repairs;
    QHash<QString, QString> sketches;
    gp_Pnt point;
    TopoDS_Edge edge;
    bool edgeFailure = false;
    qint64 revision = 0;
    TopoDS_Shape parent;
    QTemporaryDir files;
    QString preview() const { return files.filePath("support.msh"); }
  };
  std::unique_ptr<FailedEdit> failed;
  QPushButton *relocate;
  bool replacingFailed = false;
  void prepareFeature(Row *f, bool repairing = false) {
    auto d = dataOf(f);
    if (d["pending"].toBool())
      d.insert(d["pending_values"].toMap());
    auto ownerPart = byName("Parts", d["part"].toString());
    auto parent = byName("Features", d["parent_feature"].toString());
    auto sketch = byName("Sketches", d["sketch"].toString());
    require(ownerPart && parent && sketch &&
                dataOf(parent)["part"] == ownerPart->text(0),
            "加工特征的父项或草图无效");
    cancel();
    w->module_tabs_->setCurrentIndex(1);
    w->model_tree_->setCurrentItem(ownerPart);
    require(load(true) && part() == ownerPart, "无法载入所属部件");
    readExtrusion(d);
    require(profile.from_yaml_string(dataOf(sketch)["data"].toString()),
            "无法恢复加工轮廓");
    auto old = dataOf(parent);
    auto preview = old["mesh"].toString();
    if (repairing) {
      require(failed && failed->session == w->model_session_.session_id() &&
                  failed->revision == w->model_session_.revision() &&
                  failed->feature == keyOf(f),
              "模型已变化，请重新编辑特征");
      shape = failed->parent;
      preview = failed->preview();
    } else {
      BRep_Builder builder;
      auto path = old["brep"].toString();
      require(QFileInfo::exists(path) &&
                  BRepTools::Read(shape, path.toUtf8().constData(), builder),
              "父特征几何不可用");
    }
    require(QFileInfo::exists(preview), "父特征网格不可用");
    Bnd_Box bounds;
    BRepBndLib::Add(shape, bounds);
    span = bounds.CornerMin().Distance(bounds.CornerMax());
    solids.Clear();
    TopExp::MapShapes(shape, TopAbs_SOLID, solids);
    groups = repairing ? failed->parentGroups : tokens(old["cell_groups"].toString());
    editingParentShells = repairing ? failed->parentShellGroups : shellOwners(old);
    restoreMesh = v->current_file();
    editingId = keyOf(f);
    replacingFailed = repairing;
    v->set_mesh_file(preview);
    v->set_part_presentation(true);
    v->apply_stage_view(4);
    v->orbit_camera(-17, 9, 1.08);
    originMode->setCurrentIndex(0);
    planeMode->setCurrentIndex(0);
    {
      QSignalBlocker guard(pathMode);
      pathMode->setCurrentIndex(toolMode == machining::Sweep);
    }
    rebuildLabel->parentWidget()->hide();
  }
  void reselect(Row *f, bool repairing = false) {
    prepareFeature(f, repairing);
    startPlane();
    say("重选草图平面 · 原轮廓、深度及终止类型已保留");
  }
  void reopenSketch(Row *f, bool path = false) {
    prepareFeature(f);
    if (!datum.isEmpty()) {
      face =
          BRepBuilderAPI_MakeFace(gp_Pln(origin, n), -span, span, -span, span)
              .Face();
    } else {
      face = findSupport();
      if (face.IsNull()) {
        startPlane();
        say("父面失效，请重新选择平面");
        return;
      }
    }
    enterSketch(path);
  }
  TopoDS_Face findSupport() const {
    TopoDS_Face match;
    for (TopExp_Explorer it(shape, TopAbs_FACE); it.More(); it.Next()) {
      auto candidate = TopoDS::Face(it.Current());
      BRepAdaptor_Surface surface(candidate);
      if (surface.GetType() != GeomAbs_Plane ||
          !normal(candidate).IsEqual(n, 1e-7) ||
          surface.Plane().Distance(origin) > 1e-6)
        continue;
      BRepClass_FaceClassifier classifier(candidate, supportPoint, 1e-6);
      if (classifier.State() == TopAbs_IN || classifier.State() == TopAbs_ON) {
        if (!match.IsNull())
          return {};
        match = candidate;
      }
    }
    return match;
  }
  void editSecondary(Row *f) {
    auto d = dataOf(f);
    if (d["pending"].toBool())
      d.insert(d["pending_values"].toMap());
    const bool cut = machiningType(d["type"].toString());
    require(cut || d["type"] == "Partition", "此特征没有可编辑的建模参数");
    QDialog editor(w);
    editor.setWindowTitle("编辑特征");
    editor.setObjectName("secondaryFeatureDialog");
    QFormLayout layout(&editor);
    layout.addRow("名称", new QLabel(f->text(0)));
    layout.addRow("父特征", new QLabel(parentNames(d).join("、")));
    layout.addRow("运算", new QLabel(!cut ? "切分 · 平面" :
        d["profile_mode"].toInt() == machining::Revolve ? f->text(0) : operationName(d["type"].toString())));
    auto xyz = [](gp_XYZ p) {
      return QString("(%1, %2, %3)").arg(p.X()).arg(p.Y()).arg(p.Z());
    };
    auto normal = gp_Dir(coords(d["normal"]));
    auto initial = coords(d[cut ? "origin" : "point"]);
    layout.addRow(cut ? "草图原点" : "平面通过点", new QLabel(xyz(initial)));
    layout.addRow("法向", new QLabel(xyz(normal.XYZ())));
    QDoubleSpinBox *amount = nullptr;
    if (cut) {
      prepareFeature(f);
      phaseTo(Limit, "编辑加工特征");
      layout.addRow("草图", new QLabel(d["sketch"].toString()));
      extrusionControls(&layout, true);
    } else {
      require(!d.contains("surface_radius"),
              "延伸曲面由原面定义，请编辑父特征或重新选择切分面");
      amount = new QDoubleSpinBox(&editor);
      amount->setObjectName("featureAmount");
      amount->setDecimals(6);
      amount->setRange(-1e8, 1e8);
      layout.addRow("沿法向偏移", amount);
    }
    auto regenerate = new QCheckBox("确定时重新生成");
    regenerate->setObjectName("featureRegenerate");
    regenerate->setChecked(true);
    layout.addRow(regenerate);
    if (cut && toolMode != machining::Revolve) {
      auto end = editor.findChild<QComboBox *>("featureEnd");
      auto sync = [regenerate](int i) {
        const bool picking = i == 1 || i == 4;
        if (picking)
          regenerate->setChecked(true);
        regenerate->setEnabled(!picking);
      };
      connect(end, &QComboBox::currentIndexChanged, regenerate, sync);
      sync(limit);
    }
    auto buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText("确定");
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    layout.addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &editor, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &editor, &QDialog::reject);
    if (!editor.exec()) {
      if (cut)
        cancel();
      return;
    }
    QVariantMap changed;
    if (cut) {
      if (limit == 1 || limit == 4) {
        phaseTo(Target, limit == 1 ? "重选终止面" : "重选目标体");
        return;
      }
      changed = extrusionParams();
      cancel();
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

  void featureMessage(const QString &message) {
    w->console_->appendPlainText(message);
    auto scroll = w->console_->verticalScrollBar();
    scroll->setValue(scroll->maximum());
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
    if (action == "query") {
      QStringList children;
      for (auto child : chain)
        if (parentNames(dataOf(child)).contains(f->text(0)))
          children << child->text(0);
      QStringList info{f->text(0), d["type"].toString(),
                       d["suppressed"].toBool() ? "已抑制"
                       : d["pending"].toBool()  ? "待重新生成"
                                                : "活动",
                       "父特征 · " + parentNames(d).join("、"),
                       "子特征 · " + children.join("、")};
      const QMap<QString, QString> parameters{
          {"distance", d["type"] == "Revolve" ? "角度" : "距离"},
          {"depth", "深度"},
          {"partition_method", "切分方法"},
          {"shell_targets", "转壳目标体"},
          {"volume", "体积 (mm³)"},
          {"shell_area", "壳面积 (mm²)"}};
      for (auto it = parameters.cbegin(); it != parameters.cend(); ++it)
        if (d.contains(it.key()))
          info << it.value() + " = " + d[it.key()].toString();
      featureMessage(info.join("  /  "));
      say("已在消息区显示特征信息 · " + f->text(0));
      return;
    }
    if (action == "rename")
      return w->rename_item(f);
    if (d["suppressed"].toBool() &&
        (action == "edit" || action == "sketch" || action == "path")) {
      say("请先恢复被抑制的特征");
      return;
    }
    if (action == "edit" && d["type"] == "ShellFromSolid") {
      say("此壳由所选体生成，可抑制或删除后重新选取");
      return;
    }
    if (action == "edit" && d["type"] == "Partition" &&
        (d["partition_method"].toString().startsWith("Edge") ||
         d["partition_method"] == "ShortestPath")) {
      say("此切分由所选几何定义，可抑制或删除后重新选取");
      return;
    }
    if (machiningType(d["type"].toString())) {
      if (action == "plane")
        return reselect(f);
      if (action == "sketch" ||
          (action == "path" && !d["sweep_path"].toString().isEmpty()))
        return reopenSketch(f, action == "path");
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
    auto picked = featureSelection(f, chain);
    const bool upstream = action == "resume" || action == "parents";
    auto affected = relatives(chain, picked, upstream);
    QStringList impact;
    for (auto item : chain) {
      if (!affected.contains(item))
        continue;
      const auto parent = parentNames(dataOf(item)).join("、");
      impact << item->text(0) +
                    (parent.isEmpty() ? QString() : "   ←   " + parent);
    }
    if (action == "parents" || action == "children") {
      QSet<QString> ids;
      for (auto node : affected)
        if (!picked.contains(node))
          ids.insert(keyOf(node));
      auto tree = w->part_tree_;
      cancel();
      const bool visible = load(true) && part() == r;
      QSignalBlocker block(tree);
      tree->clearSelection();
      for (QTreeWidgetItemIterator it(tree); *it; ++it) {
        auto row = *it;
        if (!ids.contains(row->data(0, Qt::UserRole).toString()))
          continue;
        for (auto parent = row->parent(); parent; parent = parent->parent())
          parent->setExpanded(true);
        row->setSelected(true);
        tree->scrollToItem(row);
      }
      showingRelations = true;
      if (visible) {
        for (auto node : chain) {
          if (!ids.contains(keyOf(node)))
            continue;
          const auto fields = dataOf(node);
          auto path = fields["brep"].toString();
          if (fields["suppressed"].toBool() || !QFileInfo(path).isFile())
            continue;
          TopoDS_Shape snapshot;
          BRep_Builder builder;
          if (BRepTools::Read(snapshot, path.toUtf8().constData(), builder)) {
            TopTools_IndexedMapOfShape edges;
            TopExp::MapShapes(snapshot, TopAbs_EDGE, edges);
            for (int j = 1; j <= edges.Extent(); ++j)
              if (!BRep_Tool::Degenerated(TopoDS::Edge(edges(j))))
                relatedEdges << TopoDS::Edge(edges(j));
          }
        }
      }
      featureMessage((upstream ? "父特征 · " : "子特征 · ") +
                     impact.join("  /  "));
      say(QString("已选 %1 个%2特征")
              .arg(ids.size())
              .arg(upstream ? "父" : "子"));
      raise();
      update();
      return;
    }
    if (action == "delete" || action == "suppress") {
      require(!affected.contains(chain.first()),
              "基本特征不能单独删除或抑制，请在部件节点检查整个部件的删除影响");
      const bool remove = action == "delete";
      QString text = QString("已选 %1 项，影响 %2 项\n")
                         .arg(picked.size())
                         .arg(affected.size()) +
                     impact.join("\n") +
                     (remove ? "\n以上特征将被永久删除，无法恢复。"
                             : "\n以上特征将同时被抑制。");
      QStringList instances;
      for (auto row : rows(root("Assembly")))
        if (dataOf(row)["part"] == r->text(0))
          instances << row->text(0);
      if (!instances.empty())
        text += "\n关联实例：" + instances.join("、");
      text += "\n将重新生成部件，请复核截面和网格。";
      QMessageBox confirm(QMessageBox::Question,
                          remove ? "删除特征" : "抑制特征", text,
                          QMessageBox::Yes | QMessageBox::No, w);
      confirm.button(QMessageBox::Yes)->setText(remove ? "删除" : "抑制");
      confirm.button(QMessageBox::No)->setText("取消");
      confirm.setDefaultButton(QMessageBox::No);
      if (confirm.exec() != QMessageBox::Yes)
        return;
    }
    rebuild(f, action, {}, nullptr, affected);
  }

  void featureMenu(QMenu *menu, Row *f) {
    const auto d = dataOf(f);
    auto r = byName("Parts", d["part"].toString());
    auto id = keyOf(f);
    const auto session = w->model_session_.session_id();
    bool base = d["parent_feature"].toString().isEmpty();
    bool children = false;
    for (auto child : rows(root("Features")))
      if (parentNames(dataOf(child)).contains(f->text(0)))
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
    add("编辑…", "edit",
        !suppressed && d["type"] != "ShellFromSolid" &&
            !d["partition_method"].toString().startsWith("Edge") &&
            d["partition_method"] != "ShortestPath");
    add("编辑草图…", "sketch",
        !suppressed && !d["sketch"].toString().isEmpty());
    if (machiningType(d["type"].toString()))
      add("编辑草图平面…", "plane", !suppressed);
    if (!d["path_sketch"].toString().isEmpty() ||
        (d["profile_mode"].toInt() == machining::Guided &&
         !d["sweep_path"].toString().isEmpty()))
      add("编辑路径…", "path", !suppressed);
    add("重命名…", "rename");
    menu->addSeparator();
    add("显示父特征", "parents", !base);
    add("显示子特征", "children", children);
    add("查询", "query");
    menu->addSeparator();
    bool solid = r && dataOf(r).value("base_shape", "Solid") == "Solid" &&
                 QStringList{"Extrude", "Revolve", "Sweep"}.contains(
                     dataOf(r).value("base_operation", "Extrude").toString());

    add("抑制…", "suppress", solid && !base && !suppressed);
    add("恢复", "resume", solid && suppressed);
    add("恢复全部", "all", solid);
    add("重新生成", "regenerate", solid);
    add("删除…", "delete", solid && !base);
    if (base) {
      for (const auto &key : {"suppress", "delete"})
        menu->findChild<QAction *>("feature_" + QString(key))
            ->setStatusTip("基本特征不能单独删除或抑制，请操作所属部件");
    }
  }
  QFormLayout *form(QString title) {
    dismiss();
    dialog = new QDialog(w, Qt::Tool);
    dialog->setWindowTitle(title);
    dialog->setWindowModality(Qt::NonModal);
    connect(dialog, &QDialog::rejected, this, [this] { rejectForm(); });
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
    box->button(QDialogButtonBox::Cancel)->setObjectName(id + "Cancel");
    layout->addRow(box);
    auto error = new QLabel;
    error->setObjectName(id + "Error");
    error->setWordWrap(true);
    error->setStyleSheet("color:#ad341a;");
    layout->addRow(error);
    connect(box, &QDialogButtonBox::rejected, this, [this] { rejectForm(); });
    connect(box, &QDialogButtonBox::accepted, this, [this, callback, error] {
      safe(callback);
      if (dialog && dialog == error->window() && error->isVisible())
        error->setText(hint->text());
    });
    showForm();
  }
  void startPlane() {
    face.Nullify();
    datum.clear();
    while (planeMode->count() > 4)
      planeMode->removeItem(4);
    for (auto r : rows(root("Datums"))) {
      auto d = dataOf(r);
      if (d["owner_id"] == owner && d["type"] == "Plane")
        planeMode->addItem(r->text(0), d);
    }
    phaseTo(Face, "选择草图平面或基准面 · Tab 切换遮挡候选");
  }
  void requestEdge() {
    phaseTo(Edge, "选择定向直边 · 默认竖直在右，或使用参考轴");
  }
  void choosePlane() {
    n = normal(face);
    origin = planeOrigin(face);
    if (originMode->currentIndex() == 1) {
      originInput->clear();
      phaseTo(Origin, "点选顶点或中点，或输入草图原点 X, Y, Z");
      originInput->setFocus();
    } else if (originMode->currentIndex() == 2) {
      if (!sessionOrigin ||
          BRepAdaptor_Surface(face).Plane().Distance(*sessionOrigin) > 1e-6) {
        startPlane();
        say("会话默认原点不在此平面上，请改用指定原点");
        return;
      }
      origin = *sessionOrigin;
      requestEdge();
    } else
      requestEdge();
  }
  void setOrigin(gp_Pnt point) {
    require(BRepAdaptor_Surface(face).Plane().Distance(point) <= 1e-6,
            "原点不在草图平面上，请重新输入");
    origin = point;
    if (saveOrigin->isChecked())
      sessionOrigin = origin;
    requestEdge();
  }
  void typedOrigin() {
    auto pieces = originInput->text().trimmed().split(
        QRegularExpression("[,，\\s]+"), Qt::SkipEmptyParts);
    require(pieces.size() == 3, "请输入三个坐标，例如 0, 0, 60");
    double x[3];
    for (int i = 0; i < 3; ++i) {
      bool ok = false;
      x[i] = pieces[i].toDouble(&ok);
      require(ok && std::isfinite(x[i]), "原点坐标无效");
    }
    setOrigin({x[0], x[1], x[2]});
  }
  void datumPlane() {
    int i = planeMode->currentIndex();
    require(i > 0, "请选择基准平面");
    datum = planeMode->currentText();
    auto dir = i == 1 ? gp::DZ() : i == 2 ? gp::DX() : gp::DY();
    if (i >= 4) {
      auto d = planeMode->currentData().toMap();
      dir = gp_Dir(coords(d["direction"]));
      supportPoint = gp_Pnt(coords(d["point"]));
    } else
      supportPoint = gp_Pnt(dir.XYZ() * planeOffset->value());
    face = BRepBuilderAPI_MakeFace(gp_Pln(supportPoint, dir), -span, span,
                                   -span, span)
               .Face();
    choosePlane();
  }
  void setFrame(gp_Dir along, std::optional<gp_Pnt> edgeCenter) {
    auto vec = gp_Vec(along) - gp_Vec(n) * along.Dot(n);
    require(vec.Magnitude() > 1e-7, "定向边或参考轴不能垂直于草图平面");
    up = gp_Dir(vec);
    u = up.Crossed(n);
    if (edgeCenter && gp_Vec(center(face), *edgeCenter).Dot(u) < 0) {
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
    referenceEdge.clear();
    if (edgeCenter)
      referenceEdge = {xyz(*edgeCenter), xyz(along)};
    frame = gp_Ax3(origin, n, u);
  }
  void orient(gp_Dir along, std::optional<gp_Pnt> edgeCenter = {}) {
    setFrame(along, edgeCenter);
    enterSketch(toolMode == machining::Guided && sweepPath.isEmpty());
  }
  void enterSketch(bool path = false) {
    drawingPath = path;
    saved = vtkSmartPointer<vtkCamera>::New();
    saved->DeepCopy(v->renderer_->GetActiveCamera());
    phaseTo(Sketch);
    w->module_tabs_->setCurrentIndex(0);
    w->module_work_window_->hide();
    w->draft_part_name_ = part()->text(0);
    w->active_sketch_doc_ =
        new SketchDocument(path ? SketchDocument() : profile);
    if (path && !sweepPath.isEmpty())
      w->active_sketch_doc_->from_yaml_string(sweepPath);
    w->active_sketch_item_ = nullptr;
    w->active_sketch_yaml_ = w->active_sketch_doc_->to_yaml_string();
    w->sketch_undo_stack_.clear();
    w->sketch_redo_stack_.clear();
    v->set_sketch_document(w->active_sketch_doc_);
    v->set_sketch_size(span * .82);
    w->sync_active_ui_context();
    w->update_command_availability();
    raise();
    update();
    emit v->sketch_prompt(
        path ? "扫掠 · 先绘制连续开放路径，起点切向对应加工方向"
        : toolMode == machining::Revolve
            ? (shell() ? "旋转壳 · 在构造线一侧绘制截面，完成后选轴"
                       : "旋转 · 在构造线一侧绘制闭合截面，完成后选轴")
        : toolMode == machining::Guided
            ? "扫掠 · 在路径起点法平面绘制闭合截面，原点为路径起点"
            : operationName(operation) + (openSection()
                                              ? " · 绘制开口或闭合曲线"
                                              : " · 绘制闭合截面"));
  }
  bool leaveSketch(bool finish) {
    if (phase != Sketch)
      return false;
    if (finish && drawingPath) {
      try {
        machining::spine(sketch_sections(*w->active_sketch_doc_, true));
      } catch (const Standard_Failure &) {
        emit v->sketch_prompt("扫掠路径无效，请检查曲线连接");
        return true;
      } catch (const std::exception &e) {
        emit v->sketch_prompt(QString::fromUtf8(e.what()));
        return true;
      }
      if (sweepPath != w->active_sketch_doc_->to_yaml_string())
        sweepHeights.clear();
      sweepPath = w->active_sketch_doc_->to_yaml_string();
    } else if (finish) {
      profile = *w->active_sketch_doc_;
      if (toolMode == machining::Revolve) {
        const auto picked = w->draft_definition_["picked_axis"].toInt();
        machiningAxis = profile.resolve_axis(picked ? picked : machiningAxis);
        if (machiningAxis < 0) {
          machiningAxis = 0;
          v->set_sketch_tool(SketchToolPickAxis);
          emit v->sketch_prompt("请选择一条构造线作为旋转轴");
          return true;
        }
      }
      int count = 0;
      for (auto &loop : profile.closed_loops())
        count += loop.size();
      const auto issues = sketch_junctions(profile);
      if (!openSection() && !issues.empty()) {
        QList<int> ids;
        for (const auto &issue : issues)
          ids += issue.edges;
        emit v->sketch_open_edges(ids);
        emit v->sketch_prompt("实体加工需要闭合轮廓，请检查开口与分支");
        return true;
      }
      if (profile.profile_count() == 0 ||
          (!openSection() && (!count || count != profile.profile_count()))) {
        emit v->sketch_prompt(openSection()
                                  ? "请绘制壳截面"
                                  : "实体加工需要闭合轮廓，请修复开放边");
        return true;
      }
    }
    v->set_sketch_document(nullptr);
    delete w->active_sketch_doc_;
    w->active_sketch_doc_ = nullptr;
    w->draft_part_name_.clear();
    w->draft_definition_.clear();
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
    if (finish && drawingPath)
      enterSketch();
    else if (finish)
      editExtrusion();
    else
      cancel();
    return true;
  }
  void revolutionControls(QFormLayout *layout) {
    auto ownerWidget = layout->parentWidget();
    auto spin = [&](QString label, QString name, double initial, double lo, double hi, QString suffix) {
      auto b = new QDoubleSpinBox;
      b->setObjectName(name);
      b->setDecimals(6);
      b->setRange(lo, hi);
      b->setSuffix(suffix);
      b->setValue(initial);
      layout->addRow(label, b);
      return b;
    };
    auto angle = spin("角度", "profileValue", toolValue, .000001, 36000., " °");
    auto reverse = directionButton(ownerWidget, "cutFlip", "反转旋转方向");
    reverse->setChecked(flip);
    layout->addRow("旋转方向", reverse);
    if (machiningAxis) {
      layout->addRow("旋转轴", new QLabel(QString("构造线 %1").arg(machiningAxis)));
    } else {
      // A numeric local axis is retained for profiles saved without a construction line.
      auto x = spin("轴通过点 X", "profileX", toolX, -1.e8, 1.e8, " mm");
      auto y = spin("轴通过点 Y", "profileY", toolY, -1.e8, 1.e8, " mm");
      auto a = spin("轴相对 Y 轴", "revolveAxisAngle", axisAngle, -180., 180., " °");
      auto move = [=] {
        toolX = x->value();
        toolY = y->value();
        axisAngle = a->value();
        refreshRotation();
      };
      for (auto field : {x,y,a})
        connect(field, &QDoubleSpinBox::valueChanged, ownerWidget, move);
    }
    auto translate = new QCheckBox("包含平移");
    translate->setObjectName("includeTranslation");
    translate->setChecked(pitch.advance != 0.);
    layout->addRow(translate);
    auto advance = spin("螺距（每转）", "revolvePitch", pitch.advance ? std::abs(pitch.advance) : 10.,
                        1.e-6, 1.e9, " mm");
    auto direction = directionButton(ownerWidget, "flipPitch", "反转平移方向");
    direction->setChecked(pitch.advance < 0.);
    layout->addRow("螺距方向", direction);
    auto normal = new QCheckBox("将草图调整至路径法向");
    normal->setObjectName("normalToPath");
    normal->setChecked(pitch.normal);
    layout->addRow(normal);
    if (!subtract()) {
      auto keep = new QCheckBox("保留内部边界");
      keep->setObjectName("keepInternal");
      keep->setChecked(keepInternal);
      layout->addRow(keep);
      connect(keep, &QCheckBox::toggled, this, [this](bool on) { keepInternal = on; });
    }
    auto travel = new QLabel;
    travel->setObjectName("axialTravel");
    layout->addRow(travel);
    auto sync = [=] {
      const bool on = translate->isChecked();
      toolValue = angle->value();
      flip = reverse->isChecked();
      pitch = {on ? advance->value() * (direction->isChecked() ? -1 : 1) : 0.,
               on && normal->isChecked()};
      advance->setEnabled(on);
      direction->setEnabled(on);
      normal->setEnabled(on);
      const bool valid = on || toolValue <= 360.;
      travel->setText(!valid ? "转角超过 360° 时请启用平移"
                      : on ? QString("轴向总平移 %1 mm").arg(pitch.advance * toolValue / 360.) : QString());
      travel->setVisible(on || !valid);
      if (auto buttons = ownerWidget->findChild<QDialogButtonBox *>())
        buttons->button(QDialogButtonBox::Ok)->setEnabled(valid);
      update();
    };
    for (auto field : {advance, angle})
      connect(field, &QDoubleSpinBox::valueChanged, ownerWidget, sync);
    for (QAbstractButton *button : QList<QAbstractButton *>{reverse, translate, direction, normal})
      connect(button, &QAbstractButton::toggled, ownerWidget, sync);
    sync();
    refreshRotation();
  }

  void refreshRotation() {
    auto doc = profile;
    int id = machiningAxis;
    if (!id)
      id = doc.add_entity(construction_line({toolX,toolY}, 90.+axisAngle, span));
    rotationContours = revolution_contours(doc, id, shell());
    update();
  }

  // Creation and later parameter edits share the same end and extent rules.
  void extrusionControls(QFormLayout *layout, bool editing) {
    if (toolMode == machining::Revolve) {
      revolutionControls(layout);
      return;
    }
    auto options = new QComboBox;
    options->setObjectName(editing ? "featureEnd" : "cutLimit");
    options->addItems(endLabels());
    options->setCurrentIndex(limit);
    auto model = qobject_cast<QStandardItemModel *>(options->model());
    if (!subtract())
      model->item(2)->setEnabled(false);
    layout->addRow("终止条件", options);
    auto sides = new QComboBox;
    sides->setObjectName("extrudeExtent");
    sides->addItems({"单向", "对称 · 两侧等深", "双侧 · 独立深度"});
    sides->setCurrentIndex(extent);
    layout->addRow("范围", sides);
    auto field = [&](QString title, QString name, double initial) {
      auto value = new QDoubleSpinBox;
      value->setDecimals(6);
      value->setRange(.000001, 1e9);
      value->setValue(initial);
      value->setSuffix(" mm");
      value->setObjectName(name);
      layout->addRow(title, value);
      return value;
    };
    auto value = field("深度", editing ? "featureAmount" : "cutDepth", depth);
    auto second = field("另一侧深度", "secondDepth", reverseDepth);
    auto reverse = new QPushButton("⇄  翻转方向");
    reverse->setObjectName("cutFlip");
    reverse->setCheckable(true);
    reverse->setChecked(flip);
    layout->addRow("方向", reverse);
    if (operation == "SolidExtrude" || operation == "IntersectExtrude") {
      auto keep = new QCheckBox("保留内部边界");
      keep->setObjectName("keepInternal");
      keep->setChecked(keepInternal);
      layout->addRow(keep);
      keep->setVisible(operation == "SolidExtrude");
      connect(keep, &QCheckBox::toggled, keep,
              [this](bool on) { keepInternal = on; });
      if (auto mode =
              layout->parentWidget()->findChild<QComboBox *>("extrudeBoolean"))
        connect(mode, &QComboBox::currentIndexChanged, keep,
                [keep](int i) { keep->setVisible(i == 0); });
    }
    auto mode = new QComboBox;
    mode->setObjectName("profileMode");
    mode->addItems(modes());
    mode->setCurrentIndex(toolMode);
    if (auto list = qobject_cast<QListView *>(mode->view())) list->setRowHidden(machining::Revolve, true);
    layout->addRow("截面方式", mode);
    layout->setRowVisible(mode, !shell() && toolMode < machining::Guided);
    qobject_cast<QStandardItemModel *>(mode->model())->item(machining::Revolve)->setEnabled(false);
    for (int i = machining::Guided; i < mode->count(); ++i)
      qobject_cast<QStandardItemModel *>(mode->model())
          ->item(i)
          ->setEnabled(false);
    if (toolMode == machining::Guided) {
      auto fixed = new QCheckBox("保持截面方向不变");
      fixed->setObjectName("fixedProfile");
      fixed->setChecked(fixedProfile);
      layout->addRow(fixed);
      connect(fixed, &QCheckBox::toggled, fixed,
              [this](bool b) { fixedProfile = b; });
      if (!editing) {
        auto redraw = new QPushButton("编辑路径…");
        redraw->setObjectName("editSweepPath");
        layout->addRow(redraw);
        connect(redraw, &QPushButton::clicked, redraw, [this] {
          dismiss();
          enterSketch(true);
        });
      }
    }
    auto parameter = field("拔模角", "profileValue", 0);
    auto x = field("X", "profileX", 0), y = field("Y", "profileY", 0);
    for (auto spin : {parameter, x, y})
      spin->setRange(-1e8, 1e8);
    parameter->setValue(toolValue);
    x->setValue(toolX);
    y->setValue(toolY);
    auto tilt = field("终止截面绕局部 X 轴", "loftTilt", 0);
    tilt->setRange(-89.99, 89.99);
    tilt->setSuffix(" °");
    tilt->setValue(loftTilt);
    connect(tilt, &QDoubleSpinBox::valueChanged, tilt, [this](double a) {
      loftTilt = a;
      update();
    });
    auto end = new QComboBox;
    end->setObjectName("loftSection");
    end->addItem("请选择已有草图");
    if (!loftSection.isEmpty())
      end->addItem("已保存的终止截面", loftSection);
    for (auto row : rows(root("Sketches")))
      end->addItem(row->text(0), dataOf(row)["data"]);
    if (!loftSection.isEmpty())
      end->setCurrentIndex(1);
    auto middle = new QWidget;
    auto rowsLayout = new QVBoxLayout(middle);
    rowsLayout->setContentsMargins(0, 0, 0, 0);
    auto list = new QListWidget;
    list->setObjectName("loftSections");
    list->setMaximumHeight(76);
    auto refreshSections = [this, list](int current) {
      list->clear();
      for (auto item : loftMiddle)
        list->addItem(item.toMap()["name"].toString());
      list->setCurrentRow(current);
    };
    refreshSections(loftMiddle.size() - 1);
    auto source = new QComboBox;
    source->setObjectName("loftSource");
    for (auto row : rows(root("Sketches")))
      source->addItem(row->text(0), dataOf(row)["data"]);
    auto buttons = new QHBoxLayout;
    for (int i = 0; i < 3; i++) {
      auto b = new QPushButton(QStringList{"前插", "后插", "移除"}[i]);
      b->setObjectName(
          QStringList{"insertBefore", "insertAfter", "removeSection"}[i]);
      buttons->addWidget(b);
      connect(b, &QPushButton::clicked, b, [=] {
        int at = list->currentRow();
        if (i == 2) {
          if (at < 0)
            return;
          loftMiddle.removeAt(at);
          at = std::min(at, int(loftMiddle.size()) - 1);
        } else {
          if (source->currentIndex() < 0)
            return;
          at = at < 0 ? loftMiddle.size() : at + i;
          loftMiddle.insert(at, QVariantMap{{"name", source->currentText()},
                                            {"data", source->currentData()}});
        }
        refreshSections(at);
      });
    }
    rowsLayout->addWidget(source);
    rowsLayout->addLayout(buttons);
    rowsLayout->addWidget(list);
    layout->addRow("中间截面（等距）", middle);
    layout->addRow("终止截面", end);
    connect(end, &QComboBox::currentIndexChanged, end,
            [this, end] { loftSection = end->currentData().toString(); });
    connect(x, &QDoubleSpinBox::valueChanged, x, [this](double a) {
      toolX = a;
      update();
    });
    connect(y, &QDoubleSpinBox::valueChanged, y, [this](double a) {
      toolY = a;
      update();
    });
    connect(parameter, &QDoubleSpinBox::valueChanged, parameter,
            [this](double a) { toolValue = a; });
    TopoDS_Wire guide;
    if (toolMode == machining::Guided) {
      SketchDocument doc;
      require(doc.from_yaml_string(sweepPath), "扫掠路径已失效");
      auto planar = machining::spine(sketch_sections(doc, true));
      int edges = 0;
      bool linear = true;
      for (BRepTools_WireExplorer it(planar); it.More(); it.Next()) {
        ++edges;
        linear &= BRepAdaptor_Curve(it.Current()).GetType() == GeomAbs_Line;
      }
      if (linear && edges >= 2) {
        auto heights = new QTableWidget(edges - 1, 1);
        heights->setObjectName("sweepHeights");
        heights->setMaximumHeight(120);
        heights->setHorizontalHeaderLabels({"离开路径草图平面的高度 (mm)"});
        heights->horizontalHeader()->setStretchLastSection(true);
        for (int row = 0; row < edges - 1; ++row) {
          heights->setVerticalHeaderItem(
              row, new QTableWidgetItem(QString("顶点 %1").arg(row + 3)));
          auto h = new QDoubleSpinBox;
          h->setDecimals(5);
          h->setRange(-1e8, 1e8);
          h->setValue(sweepHeights.value(row).toDouble());
          heights->setCellWidget(row, 0, h);
          connect(h, &QDoubleSpinBox::valueChanged, h,
                  [this, doc, row, edges](double z) {
                    while (sweepHeights.size() < edges - 1)
                      sweepHeights.append(0.);
                    sweepHeights[row] = z;
                    safe([&] {
                      previewSpine =
                          machining::worldSpine(sweepWire(doc), frame, sign());
                    });
                    update();
                  });
        }
        layout->addRow("空间路径", heights);
      }
      guide = sweepWire(doc);
    }
    auto updateFields = [=] {
      using namespace machining;
      const int m = mode->currentIndex();
      if (m != toolMode) {
        toolMode = m;
        parameter->setValue(m == Twist ? 100
                            : m == Wall  ? 1
                                         : 5);
        x->setValue(0);
        y->setValue(0);
      }
      if (m != Straight) {
        QSignalBlocker block(options), block2(sides);
        options->setCurrentIndex(0);
        sides->setCurrentIndex(0);
      }
      layout->setRowVisible(options, m == Straight);
      layout->setRowVisible(parameter, m == Twist || m == Draft ||
                                           m == Wall ||
                                           m == Thicken);
      layout->setRowVisible(middle, m == Loft);
      layout->setRowVisible(tilt, m == Loft);
      parameter->setSuffix(m == Draft ? " °" : " mm");
      qobject_cast<QLabel *>(layout->labelForField(parameter))
          ->setText(m == Twist     ? "螺距"
                    : m == Thicken ? "加厚量（带符号）"
                    : m == Wall    ? "壁厚"
                                   : "拔模角");
      layout->setRowVisible(x, m == Twist || m == Sweep ||
                                   m == Loft);
      layout->setRowVisible(y, m == Twist || m == Sweep || m == Loft);
      layout->setRowVisible(end, m == Loft);
      qobject_cast<QLabel *>(layout->labelForField(x))
          ->setText(m == Twist     ? "中心 X"
                                   : "末端偏移 X");
      qobject_cast<QLabel *>(layout->labelForField(y))
          ->setText(m == Twist     ? "中心 Y"
                                   : "末端偏移 Y");
      limit = options->currentIndex();
      extent = limit ? 0 : sides->currentIndex();
      depth = value->value();
      reverseDepth = second->value();
      flip = reverse->isChecked();
      if (!guide.IsNull())
        safe([&] {
          SketchDocument doc;
          require(doc.from_yaml_string(sweepPath), "扫掠路径已失效");
          previewSpine = worldSpine(sweepWire(doc), frame, sign());
        });
      layout->setRowVisible(sides, !limit && m == Straight);
      layout->setRowVisible(value, !limit && m != Guided);
      value->setEnabled(!limit);
      layout->setRowVisible(second, extent == 2);
      reverse->setEnabled(extent != 1);
      if (auto label = qobject_cast<QLabel *>(layout->labelForField(value)))
        label->setText(extent == 1   ? "每侧深度"
                       : extent == 2 ? "第一侧深度"
                                     : "深度");
      layout->parentWidget()->adjustSize();
      update();
    };
    connect(mode, &QComboBox::currentIndexChanged, mode, updateFields);
    connect(options, &QComboBox::currentIndexChanged, options, updateFields);
    connect(sides, &QComboBox::currentIndexChanged, options, updateFields);
    connect(reverse, &QPushButton::toggled, options, updateFields);
    connect(value, &QDoubleSpinBox::valueChanged, options, updateFields);
    connect(second, &QDoubleSpinBox::valueChanged, options, updateFields);
    updateFields();
  }
  void editExtrusion() {
    phaseTo(Limit, toolMode == machining::Revolve
                       ? "核对旋转方向与螺距 · 上一步返回草图"
                       : "核对轮廓、方向与终止条件 · 上一步返回草图");
    auto l = form((operation == "CutExtrude" ? QString("编辑切削")
                   : shell()                 ? QString("编辑壳")
                                             : QString("编辑实体")) +
                  " · " +
                  (toolMode >= machining::Revolve && toolMode != machining::Wall
                       ? modes().at(toolMode)
                       : "拉伸"));
    l->addRow("部件", new QLabel(part()->text(0)));
    if (toolMode != machining::Revolve && (operation == "SolidExtrude" || operation == "IntersectExtrude")) {
      auto boolean = new QComboBox;
      boolean->setObjectName("extrudeBoolean");
      boolean->addItems({"合并", "求交"});
      boolean->setCurrentIndex(operation == "IntersectExtrude");
      l->addRow("运算", boolean);
      connect(boolean, &QComboBox::currentIndexChanged, boolean, [this](int i) {
        operation = i ? "IntersectExtrude" : "SolidExtrude";
        update();
      });
    }
    extrusionControls(l, false);
    accept(l, "cutOk", [this] {
      if (solids.Extent() > 1 && !shell()) {
        require(groups.size() == solids.Extent(), "体域清单已失效");
        dismiss();
        selected.clear();
        selectionHistory.clear();
        pickingBodies = true;
        phaseTo(Cells, "选择要加工的体 · Tab 切换遮挡 · Shift 加选 / Ctrl 减选 "
                       "· 中键完成");
        return;
      }
      finishMachining();
    });
  }
  void finishMachining() {
    if (limit == 1 || limit == 4) {
      dismiss();
      phaseTo(Target, limit == 1 ? "选择完全覆盖轮廓的终止面"
                                 : "选择目标体，沿拉伸方向到首个完整边界");
      return;
    }
    performExtrusion();
  }
  static gp_Pnt readPoint(QLineEdit *input) {
    gp_Pnt result;
    auto parts = input->text().split(QRegularExpression("[,，\\s]+"),
                                     Qt::SkipEmptyParts);
    require(parts.size() == 3, "请填写三个坐标");
    for (int k = 0; k < 3; ++k) {
      bool ok;
      double val = parts[k].toDouble(&ok);
      require(ok && std::isfinite(val) && std::abs(val) <= 1.e9, "无效坐标");
      result.SetCoord(k + 1, val);
    }
    return result;
  }
  gp_Ax3 referenceCsys() const {
    auto origin = points.isEmpty() ? gp_Pnt() : points.first();
    if (points.size() < 2)
      return gp_Ax3(origin, gp::DZ(), gp::DX());
    const gp_Dir x(gp_Vec(origin, points[1]));
    // Keep Z pointing up for in-plane axes, with a stable vertical fallback.
    auto y = gp_Vec(gp::DZ()).Crossed(gp_Vec(x));
    if (y.Magnitude() < 1.e-9)
      y = gp_Vec(gp::DY());
    return gp_Ax3(origin, gp_Dir(gp_Vec(x).Crossed(y)), x);
  }
  void promptCsys() {
    const bool rect = csysType == "RECTANGULAR";
    const auto next = points.isEmpty() ? "原点" : points.size() == 1
        ? (rect ? "X 轴正向点" : "R 轴正向点")
        : (rect ? "XY 平面点" : "R–θ 平面点");
    phaseTo(CsysPoint, QString("选择或输入%1%2").arg(next).arg(
        points.isEmpty() ? "" : " · 留空回车接受当前方向"));
    csysInput->clear();
    csysInput->setPlaceholderText("X, Y, Z");
    csysInput->setFocus(Qt::OtherFocusReason);
  }
  void commitDatum(const ModelEdit &edit, QString suffix) {
    auto change = w->apply_model_edits({edit}, ModelSession::Draft);
    require(change.ok, change.error);
    cancel();
    w->model_tree_adapter_->project_document();
    w->model_tree_->setCurrentItem(part());
    say("已创建 " + edit.name + suffix);
    update();
  }
  void createCsys(const gp_Ax3 &basis) {
    require(part() && dataOf(part())["brep"] == file,
            "部件已改变，请重新创建基准坐标系");
    require(!csysName.isEmpty() && !byName("Datums", csysName),
            "请返回并填写未使用的基准名称");
    ModelEdit edit;
    edit.kind = "Datums";
    edit.name = csysName;
    edit.params = {{"type", "Csys"}, {"part", part()->text(0)},
                   {"owner_id", owner}, {"coordinate_system", csysType},
                   {"point", xyz(basis.Location())},
                   {"x_axis", xyz(basis.XDirection())},
                   {"direction", xyz(basis.Direction())}};
    commitDatum(edit, " · 可用于实体材料方向");
  }
  void datumDialog(bool resumeCsys = false) {
    auto l = form("创建基准");
    auto kind = new QComboBox;
    kind->setObjectName("datumKind");
    kind->addItems(
        {"点 · 输入坐标", "轴 · 主轴", "平面 · 主平面偏移", "平面 · 点和法向",
         "坐标系 · 三点"});
    l->addRow("类型", kind);
    auto name = field(l, "名称", "datumName",
                      w->unique_child_name(root("Datums"), "Datum Csys-1"));
    auto point = field(l, "坐标 X, Y, Z", "datumXYZ", "0, 0, 0");
    auto system = new QComboBox;
    system->setObjectName("datumSystem");
    system->addItem("直角", "RECTANGULAR");
    system->addItem("柱面", "CYLINDRICAL");
    system->addItem("球面", "SPHERICAL");
    l->addRow("坐标系", system);
    auto independent = new QLabel("按部件坐标创建独立基准");
    l->addRow(independent);
    auto normalInput = field(l, "法向 X, Y, Z", "datumNormal", "0, 0, 1");
    auto principal = new QComboBox;
    principal->setObjectName("datumPrincipal");
    auto offset = new QDoubleSpinBox;
    offset->setObjectName("datumDistance");
    offset->setDecimals(6);
    offset->setRange(-1e8, 1e8);
    offset->setSuffix(" mm");
    l->addRow("方向", principal);
    l->addRow("偏移", offset);
    auto refresh = [=](int i) {
      principal->clear();
      if (i == 1)
        principal->addItems({"X", "Y", "Z"});
      else
        principal->addItems({"XY", "YZ", "XZ"});
      l->setRowVisible(name, i == 4);
      l->setRowVisible(point, !i || i == 3);
      l->setRowVisible(system, i == 4);
      l->setRowVisible(independent, i == 4);
      if (auto ok = kind->window()->findChild<QPushButton *>("datumCreate"))
        ok->setText(i == 4 ? "继续…" : "创建");
      l->setRowVisible(normalInput, i == 3);
      l->setRowVisible(principal, i == 1 || i == 2);
      l->setRowVisible(offset, i == 2);
      l->parentWidget()->adjustSize();
    };
    connect(kind, &QComboBox::currentIndexChanged, kind, refresh);
    refresh(0);
    accept(
        l, "datumCreate",
        [=] {
          int i = kind->currentIndex(), j = principal->currentIndex();
          if (i == 4) {
            csysName = name->text().trimmed();
            require(!csysName.isEmpty() && !byName("Datums", csysName),
                    "请填写未使用的基准名称");
            csysType = system->currentData().toString();
            dismiss();
            points.clear();
            promptCsys();
            return;
          }
          QString type = QStringList{"Point", "Axis", "Plane", "Plane"}.at(i);
          gp_Pnt location;
          gp_Dir direction = gp::DZ();
          if (!i || i == 3) {
            location = readPoint(point);
            if (i == 3) {
              auto values = normalInput->text().split(
                  QRegularExpression("[,，\\s]+"), Qt::SkipEmptyParts);
              require(values.size() == 3, "请填写三个法向分量");
              gp_Vec normal;
              for (int k = 0; k < 3; ++k) {
                bool ok;
                double value = values[k].toDouble(&ok);
                require(ok && std::isfinite(value), "法向分量无效");
                normal.SetCoord(k + 1, value);
              }
              require(normal.Magnitude() > 1e-9, "法向不能为零");
              direction = gp_Dir(normal);
            }
          } else if (i == 1)
            direction = j == 0 ? gp::DX() : j == 1 ? gp::DY() : gp::DZ();
          else {
            direction = j == 0 ? gp::DZ() : j == 1 ? gp::DX() : gp::DY();
            location = gp_Pnt(direction.XYZ() * offset->value());
          }
          ModelEdit edit;
          edit.kind = "Datums";
          edit.name =
              w->unique_child_name(root("Datums"), "Datum " + type + "-1");
          edit.params = {{"type", type},
                         {"part", part()->text(0)},
                         {"owner_id", owner},
                         {"point", xyz(location)},
                         {"direction", xyz(direction)}};
          commitDatum(edit, " · 在切分提示区选取");
        },
        "创建");
    if (resumeCsys) {
      kind->setCurrentIndex(4);
      name->setText(csysName);
      system->setCurrentIndex(system->findData(csysType));
    }
  }
  void useDatum() {
    auto data = datumList->currentData().toMap();
    if (hasPoint(phase)) {
      require(!data.isEmpty(), "请选择基准点");
      usePoint(gp_Pnt(coords(data["point"])));
      return;
    }
    if (!data.isEmpty()) {
      planeNormal = gp_Dir(coords(data["direction"]));
      if (phase == DatumCut)
        planePoint = gp_Pnt(coords(data["point"]));
    } else {
      auto name = datumList->currentText().section(' ', 0, 0);
      planeNormal = name == "X" || name == "YZ"   ? gp::DX()
                    : name == "Y" || name == "XZ" ? gp::DY()
                                                  : gp::DZ();
      if (phase == DatumCut)
        planePoint = gp_Pnt();
    }
    preview();
  }
  void beginPartition() {
    if (partitionMethod == "ExtendFace")
      phaseTo(ExtendFace, "选择要延伸的平面、圆柱面、圆锥面或球面");
    else if (partitionMethod == "DatumPlane")
      phaseTo(DatumCut, "选择与待切分体相交的基准面");
    else
      phaseTo(Method, "选择切割平面的定义方式");
  }
  void partitionDialog() {
    selected.clear();
    partitionSpec.clear();
    points.clear();
    marks.clear();
    splitEdges.clear();
    pathFaces.clear();
    axis.Nullify();
    planeNormal = gp::DZ();
    phaseTo(Idle);
    auto l = form("创建切分");
    auto type = new QHBoxLayout;
    auto list = new QListWidget;
    list->setMaximumHeight(112);
    list->setObjectName("partitionMethods");
    auto change = [list](int i) {
      list->clear();
      auto add = [list](QString label, QString key) {
        auto item = new QListWidgetItem(label, list);
        item->setData(Qt::UserRole, key);
      };
      if (i == 0) {
        add("输入参数", "EdgeParameter");
        add("选择中点或基准点", "EdgePoint");
      }
      if (i == 1)
        add("两点间最短路径", "ShortestPath");
      if (i == 2) {
        add("定义切割平面", "Plane");
        add("使用基准面", "DatumPlane");
        add("延伸面", "ExtendFace");
      }
      list->setCurrentRow(0);
    };
    for (int i = 0; i < 3; ++i) {
      auto b = new QRadioButton(QStringList{"边", "面", "体"}.at(i));
      b->setObjectName("partitionType" + QString::number(i));
      b->setChecked(i == 2);
      connect(b, &QRadioButton::clicked, b, [=] { change(i); });
      type->addWidget(b);
    }
    l->addRow("类型", type);
    l->addRow("方法", list);
    change(2);
    auto choose = [this, list](QListWidgetItem *item) {
      if (!dialog || list->window() != dialog || !item)
        return;
      partitionMethod = item->data(Qt::UserRole).toString();
      dismiss();
      if (partitionMethod == "ShortestPath")
        phaseTo(PathFaces, "选择待切分的平面 · 中键完成");
      else if (partitionMethod.startsWith("Edge"))
        phaseTo(EdgeSelect, partitionMethod == "EdgePoint"
                                ? "选择一条待切分的边"
                                : "选择待切分的边 · 中键完成");
      else if (solids.Extent() > 1)
        phaseTo(Cells, "框选或点选体 · Shift 加选 / Ctrl 减选 · 中键完成");
      else {
        selected = {1};
        beginPartition();
      }
      v->vtk_widget_->setFocus();
    };
    connect(list, &QListWidget::itemClicked, dialog, choose);
    connect(list, &QListWidget::itemActivated, dialog, choose);
    auto close = new QDialogButtonBox(QDialogButtonBox::Cancel);
    close->button(QDialogButtonBox::Cancel)->setText("取消");
    connect(close, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    l->addRow(close);
    showForm();
    list->setFocus();
  }
  template <class Shape>
  static void selectGeometry(QList<Shape> &out, const Shape &item,
                             Qt::KeyboardModifiers mods) {
    if (!(mods & (Qt::ControlModifier | Qt::ShiftModifier)))
      out.clear();
    for (int i = 0; i < out.size(); ++i)
      if (item.IsSame(out[i])) {
        if (mods.testFlag(Qt::ControlModifier))
          out.removeAt(i);
        return;
      }
    if (!mods.testFlag(Qt::ControlModifier))
      out << item;
  }
  void selectionCount() {
    if (phase == Assign)
      say(QString("已选 %1 个区域 · 中键完成").arg(selected.size()));
    if (phase == Cells)
      say(QString("已选 %1 个体 · 中键完成").arg(selected.size()));
    if (phase == PathFaces)
      say(QString("已选 %1 个面 · 中键完成").arg(pathFaces.size()));
    if (phase == EdgeSelect)
      say(QString("已选 %1 条边 · 中键完成").arg(splitEdges.size()));
    update();
  }
  void boxSelect(QPointF start, Qt::KeyboardModifiers mods) {
    auto box = QRectF(start, cursor).normalized();
    auto kind = phase == Assign      ? (regionDim == 3   ? TopAbs_SOLID
                                        : regionDim == 2 ? TopAbs_FACE
                                                         : TopAbs_EDGE)
                : phase == Cells     ? TopAbs_SOLID
                : phase == PathFaces ? TopAbs_FACE
                                     : TopAbs_EDGE;
    if (meshShell() && phase == Assign) {
      if (shellStep != ShellStep::Pick)
        return;
      auto &s = shellSelectionState;
      if (directionSetMode)
        return;
      if (dragShape->currentIndex() == 2) {
        parentWidget()->setFocus(Qt::OtherFocusReason);
        s.polygon << start << cursor;
        say("单击续点 · 中键闭合多边形 · Esc 放弃");
      } else {
        selectShellArea(s.outline(dragShape->currentIndex(), start, cursor),
                        s.modifiers);
      }
      return;
    }
    if (orphan && phase == Assign) {
      auto grid = v->mesh_grid_.GetPointer();
      auto tags = grid ? grid->GetCellData()->GetArray("phys_id") : nullptr;
      require(tags, "网格缺少物理组");
      QMap<int, QRectF> bounds;
      vtkNew<vtkIdList> points;
      for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
        int id = int(tags->GetTuple1(i));
        if (id < 1 || id > groups.size())
          continue;
        grid->GetCellPoints(i, points);
        for (vtkIdType j = 0; j < points->GetNumberOfIds(); ++j) {
          auto xyz = grid->GetPoint(points->GetId(j));
          bounds[id] |=
              QRectF(project(gp_Pnt(xyz[0], xyz[1], xyz[2])), QSizeF(1, 1));
        }
      }
      if (!(mods & (Qt::ControlModifier | Qt::ShiftModifier)))
        selected.clear();
      for (auto it = bounds.cbegin(); it != bounds.cend(); ++it)
        if (cursor.x() >= start.x() ? box.contains(*it) : box.intersects(*it)) {
          if (mods.testFlag(Qt::ControlModifier))
            selected.remove(it.key());
          else
            selected.insert(it.key());
        }
      v->preview_mesh_entity(3, selected.isEmpty() ? -1 : *selected.begin());
      selectionCount();
      return;
    }
    TopTools_IndexedMapOfShape objects;
    if (phase == Assign && regionDim == 2 && mixed()) {
      for (int i = 1; i <= regions.Extent(); ++i)
        objects.Add(regions(i));
    } else
      TopExp::MapShapes(shape, kind, objects);
    if (!(mods & (Qt::ControlModifier | Qt::ShiftModifier))) {
      selected.clear();
      pathFaces.clear();
      splitEdges.clear();
    }
    mods |= Qt::ShiftModifier;
    for (int i = 1; i <= objects.Extent(); ++i) {
      auto object = objects(i);
      QPainterPath projected;
      if (kind == TopAbs_EDGE)
        projected.addPolygon(projectedEdge(TopoDS::Edge(object)));
      else if (kind == TopAbs_FACE) {
        if (BRepAdaptor_Surface(TopoDS::Face(object)).GetType() !=
            GeomAbs_Plane)
          continue;
        projected = outline(TopoDS::Face(object));
      } else {
        projected.setFillRule(Qt::WindingFill);
        for (TopExp_Explorer it(object, TopAbs_FACE); it.More(); it.Next())
          projected.addPath(outline(TopoDS::Face(it.Current())));
      }
      if (!(cursor.x() >= start.x() ? box.contains(projected.boundingRect())
                                    : projected.intersects(box)))
        continue;
      if (phase == Assign || kind == TopAbs_SOLID) {
        pickMember(i, !mods.testFlag(Qt::ControlModifier));
      } else if (kind == TopAbs_FACE)
        selectGeometry(pathFaces, TopoDS::Face(object), mods);
      else
        selectGeometry(splitEdges, TopoDS::Edge(object), mods);
    }
    selectionCount();
  }
  void usePoint(gp_Pnt pt) {
    if (phase == CsysPoint) {
      if (!points.empty()) {
        const gp_Vec delta(points.first(), pt);
        require(delta.Magnitude() > 1e-9, "定义点不能与原点重合，请重选");
        if (points.size() == 2) {
          const gp_Vec x(points.first(), points.last());
          auto z = x.Normalized().Crossed(delta.Normalized());
          require(z.Magnitude() > 1e-9, "坐标系三点不能共线，请重选第三点");
          createCsys(gp_Ax3(points.first(), gp_Dir(z), gp_Dir(x)));
          return;
        }
      }
      points << pt;
      promptCsys();
    } else if (phase == Point) {
      points = {pt};
      planePoint = pt;
      phaseTo(Axis, "选择一条直边或基准轴作为切面法向");
    } else if (phase == OnEdge || phase == EdgePoint) {
      auto t = onCurve(axis, pt);
      require(t.has_value(), "请选择该边上的点");
      planePoint = pt;
      if (phase == EdgePoint) {
        require(pt.Distance(curvePoint(axis, 0)) > 1e-7 &&
                    pt.Distance(curvePoint(axis, 1)) > 1e-7,
                "不能在端点分边，请选择内部点");
        marks = {pt};
        partitionSpec["split_points"] = QVariantList{QVariant(xyz(pt))};
        phaseTo(ImprintPreview, "检查分割点后创建切分");
        return;
      }
      gp_Vec tangent;
      gp_Pnt position;
      BRepAdaptor_Curve(axis).D1(*t, position, tangent);
      require(tangent.Magnitude() > 1e-9, "该点切向不唯一");
      planeNormal = gp_Dir(tangent);
      preview();
    } else if (phase == PathPoints) {
      if (points.empty()) {
        points << pt;
        say("选择路径终点");
        update();
        return;
      }
      auto start = points.first();
      require(start.Distance(pt) > 1e-6, "请选不同的点");
      auto edge = BRepBuilderAPI_MakeEdge(start, pt).Edge();
      double covered = 0;
      for (const auto &f : pathFaces) {
        BRepAlgoAPI_Common overlap(f, edge);
        require(overlap.IsDone(), "无法计算最短路径");
        GProp_GProps props;
        BRepGProp::LinearProperties(overlap.Shape(), props);
        require(props.Mass() > 1e-7, "路径未穿过所选面");
        covered += props.Mass();
      }
      require(std::abs(covered - start.Distance(pt)) < 1e-6,
              "两点间的路径必须完全位于所选平面上");
      planePoint = start;
      marks = {start, pt};
      partitionSpec["path_end"] = xyz(pt);
      partitionSpec["face_count"] = pathFaces.size();
      phaseTo(ImprintPreview, "检查最短路径后创建切分");
    } else if (phase == Three) {
      for (auto &other : points)
        require(other.Distance(pt) > 1e-7, "请选不同的点");
      if (points.size() == 2) {
        auto d = gp_Vec(points[0], points[1]).Crossed(gp_Vec(points[0], pt));
        require(d.Magnitude() > 1e-7, "三点不能共线，请重选第三点");
        planeNormal = gp_Dir(d);
        planePoint = points.first();
        preview();
      } else {
        points << pt;
        say(QString("选择第 %1 个点").arg(points.size() + 1));
        update();
      }
    }
  }
  void preview() {
    previewSource = phase;
    phaseTo(
        Preview,
        QString("已选择 %1 个体 · 检查切面后创建切分").arg(selected.size()));
  }
  void backStep() {
    if (phase == CsysPoint) {
      if (points.isEmpty()) {
        phaseTo(Idle);
        datumDialog(true);
      } else {
        points.removeLast();
        promptCsys();
      }
      return;
    }
    if (phase == Cells && pickingBodies) {
      if (!selectionHistory.isEmpty()) {
        selected = selectionHistory.takeLast();
        selectionCount();
      } else {
        pickingBodies = false;
        editExtrusion();
      }
      return;
    }
    if (phase == Cells && shellSelection) {
      selected = selectionHistory.isEmpty() ? QSet<int>{}
                                            : selectionHistory.takeLast();
      selectionCount();
      return;
    }
    switch (phase) {
    case Preview:
      if (previewSource == Method)
        beginPartition();
      else if (previewSource == DatumCut || previewSource == ExtendFace)
        beginPartition();
      else if (previewSource == Three)
        phaseTo(Three, "重选第三个点");
      else if (previewSource == OnEdge)
        phaseTo(OnEdge, "重选该边上的顶点或中点");
      else
        phaseTo(Axis, "重选直边作为切面法向");
      break;
    case Method:
    case DatumCut:
    case ExtendFace:
      if (solids.Extent() > 1)
        phaseTo(Cells, "重新选择待切分的体");
      else
        partitionDialog();
      break;
    case EdgePoint:
    case Parameter:
      splitEdges.clear();
      axis.Nullify();
      phaseTo(EdgeSelect, "重新选择边");
      break;
    case PathPoints:
      if (points.isEmpty())
        phaseTo(PathFaces, "重新选择待切分的面");
      else {
        points.clear();
        say("选择路径起点");
        update();
      }
      break;
    case ImprintPreview:
      marks.clear();
      if (partitionMethod == "ShortestPath")
        phaseTo(PathPoints, "重新选择路径终点");
      else
        phaseTo(EdgePoint, "重新选择边中点或基准点");
      break;
    case Target:
      editExtrusion();
      break;
    case Limit:
      dismiss();
      enterSketch();
      break;
    case Edge:
      if (originMode->currentIndex() == 1)
        choosePlane();
      else
        startPlane();
      break;
    case Origin:
      startPlane();
      break;
    case Axis:
      points.clear();
      phaseTo(Point, "选择切面上的点");
      break;
    case OnEdge:
      axis.Nullify();
      phaseTo(EdgeFirst, "选择一条直边或曲边");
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
      auto f = pickFace(pos, &supportPoint);
      require(!f.IsNull() && BRepAdaptor_Surface(f).GetType() == GeomAbs_Plane,
              "请选择平面，曲面请使用基准平面");
      face = f;
      datum.clear();
      choosePlane();
      break;
    }
    case Origin: {
      auto point = pointAt(pos);
      require(point.has_value(), "请选择顶点或中点，或输入三个坐标");
      setOrigin(*point);
      break;
    }
    case Edge: {
      auto edge = edgeAt(pos);
      require(!edge.IsNull(), "请选择定向直边或使用参考轴");
      orient(BRepAdaptor_Curve(edge).Line().Direction(), center(edge));
      break;
    }
    case Target:
      performExtrusion(pickFace(pos));
      break;
    case Cells:
    case Assign: {
      if (meshShell()) {
        if (shellStep == ShellStep::Method ||
            (directionSetMode && shellStep == ShellStep::Pick))
          return;
        auto hits = shellHits(pos);
        if (hits.size() < 2)
          acceptShell(hits.value(0), mods);
        else {
          auto &s = shellSelectionState;
          s.candidates = hits;
          s.modifiers = mods;
          s.index = 0;
          s.cameraStamp = v->renderer_->GetActiveCamera()->GetMTime();
          s.viewport = size();
          shellPrompt(shellStep);
        }
        return;
      }
      int id = cellAt(pos);
      require(id > 0, "请在部件上选择区域");
      if (!(mods & (Qt::ControlModifier | Qt::ShiftModifier)))
        selected.clear();
      pickMember(id, !mods.testFlag(Qt::ControlModifier));
      if (orphan)
        v->preview_mesh_entity(3, selected.contains(id) ? id : -1);
      say(QString("已选 %1 个" + regionLabel() + " · %2 · 中键完成")
              .arg(selected.size())
              .arg(groups.value(id - 1)));
      update();
      break;
    }
    case PathFaces: {
      auto f = pickFace(pos);
      require(!f.IsNull() && BRepAdaptor_Surface(f).GetType() == GeomAbs_Plane,
              "请选择平面面片");
      selectGeometry(pathFaces, f, mods);
      selectionCount();
      break;
    }
    case ExtendFace: {
      auto f = pickFace(pos);
      require(!f.IsNull(), "请选择要延伸的面");
      BRepAdaptor_Surface surface(f);
      partitionSpec.clear();
      if (surface.GetType() == GeomAbs_Plane) {
        planePoint = center(f);
        planeNormal = normal(f);
      } else if (surface.GetType() == GeomAbs_Cylinder) {
        auto cylinder = surface.Cylinder();
        planeNormal = cylinder.Axis().Direction();
        planePoint = cylinder.Location();
        partitionSpec["surface_kind"] = "Cylinder";
        partitionSpec["surface_radius"] = cylinder.Radius();
      } else if (surface.GetType() == GeomAbs_Cone) {
        auto cone = surface.Cone();
        planeNormal = cone.Axis().Direction();
        if (cone.SemiAngle() < 0)
          planeNormal.Reverse();
        planePoint = cone.Apex();
        partitionSpec["surface_kind"] = "Cone";
        partitionSpec["surface_radius"] = std::abs(std::tan(cone.SemiAngle()));
      } else if (surface.GetType() == GeomAbs_Sphere) {
        auto sphere = surface.Sphere();
        planePoint = sphere.Location();
        planeNormal = gp::DZ();
        partitionSpec["surface_kind"] = "Sphere";
        partitionSpec["surface_radius"] = sphere.Radius();
      } else
        require(false, "请选择平面、圆柱、圆锥或球面");
      preview();
      break;
    }
    case EdgeSelect: {
      auto e = edgeAt(pos);
      require(!e.IsNull(), "请选择边");
      if (partitionMethod == "EdgePoint") {
        axis = e;
        phaseTo(EdgePoint, "选择边中点或该边上的基准点");
      } else {
        selectGeometry(splitEdges, e, mods);
        selectionCount();
      }
      break;
    }
    case CsysPoint:
    case PathPoints:
    case EdgePoint:
    case Point:
    case Three:
    case OnEdge: {
      auto pt = pointAt(pos);
      require(pt.has_value(), "请选择顶点、中点、圆心或基准点");
      usePoint(*pt);
      break;
    }
    case Axis:
    case EdgeFirst: {
      axis = edgeAt(pos);
      require(!axis.IsNull(), "请选择有效的边");
      if (phase == EdgeFirst)
        phaseTo(OnEdge, "选择该边上的点");
      else {
        planeNormal = BRepAdaptor_Curve(axis).Line().Direction();
        preview();
      }
      break;
    }
    default:
      break;
    }
  }
  bool eventFilter(QObject *source, QEvent *e) override {
    if (source == csysInput) {
      if (phase == CsysPoint && e->type() == QEvent::KeyPress &&
          static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
        cancel();
        return true;
      }
      return false;
    }
    if (e->type() == QEvent::Resize)
      setGeometry(parentWidget()->rect());
    if (phase == PlyFrame)
      return pickFrameEvent(e);
    if (e->type() == QEvent::Leave && meshShell()) {
      shellSelectionState.preview.clear();
      hover = 0;
      update();
    }
    if (e->type() == QEvent::Wheel || e->type() == QEvent::MouseMove)
      if (phase != Idle || failed || w->module_tabs_->currentIndex() == 2 ||
          (w->module_tabs_->currentIndex() == 1 && root("Datums") &&
           root("Datums")->childCount()))
        update();
    if (elementDisplay != ElementDisplay::Off && e->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
      if (abortShellChoice())
        return true;
      cancel();
      return true;
    }
    if (phase == Sketch || phase == Idle || phase == Inspect || phase == Limit)
      return false;
    if (e->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
      cancel();
      return true;
    }
    if (phase == CsysPoint && e->type() == QEvent::KeyPress) {
      const auto key = static_cast<QKeyEvent *>(e)->key();
      if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        csysInput->setFocus();
        QApplication::sendEvent(csysInput, e);
        return true;
      }
    }
    if (e->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(e)->key() == Qt::Key_Tab &&
        (phase == Face || phase == Cells || phase == ExtendFace ||
         phase == Target)) {
      layerPoint = cursor;
      ++pickLayer;
      safe([&] {
        hover = cellAt(cursor);
        say("切换遮挡候选 · Tab 下一项，单击选取");
      });
      update();
      return true;
    }
    auto m = dynamic_cast<QMouseEvent *>(e);
    if (!m)
      return false;
    if (m->modifiers().testFlag(Qt::AltModifier) &&
        m->modifiers().testFlag(Qt::ControlModifier))
      return false;
    cursor = m->position();
    if (meshShell() && shellMouse(m))
      return true;
    if (QLineF(cursor, layerPoint).length() >= 5)
      pickLayer = 0;
    if (e->type() == QEvent::MouseMove) {
      if (dragStart) {
        update();
        return true;
      }
      if (phase == Assign || phase == Cells)
        safe([&] { hover = cellAt(cursor); });
      update();
      return false;
    }
    if (m->button() != Qt::LeftButton && m->button() != Qt::MiddleButton)
      return false;
    if (m->button() == Qt::LeftButton && boxPhase()) {
      if (e->type() == QEvent::MouseButtonPress)
        dragStart = cursor;
      else if (e->type() == QEvent::MouseButtonRelease && dragStart) {
        auto first = *dragStart;
        dragStart.reset();
        safe([&] {
          auto prior = selected;
          if (QLineF(first, cursor).length() < 5)
            pick(cursor, m->modifiers());
          else
            boxSelect(first, m->modifiers());
          if ((shellSelection || pickingBodies) && prior != selected)
            selectionHistory << prior;
        });
        update();
      }
      return true;
    }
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
                   original["type"] == "ComputeElasticityTensor" ||
                   original["type"] == "AbaqusCDP" ||
                   original["type"] == "AbaqusMaterial"),
              "请选择属性模块材料");
    auto l = form("编辑材料");
    l->setVerticalSpacing(3);
    auto name = field(l, "名称", "materialName",
                      w->unique_child_name(root("Materials"), "Material-1"));
    auto type = new QComboBox;
    type->setObjectName("elasticType");
    type->addItem("机械 → 弹性 → 各向同性");
    type->addItem("机械 → 弹性 → 正交各向异性");
    type->addItems({"机械 → 塑性 → 塑性", "机械 → 弹性 → 超弹性 (Neo Hooke)",
                    "机械 → 弹性 → 超泡沫 (N=1)", "机械 → 弹性 → 一般各向异性",
                    "机械 → 塑性 → 混凝土损伤塑性"});
    auto menus = new QMenuBar(dialog);
    menus->setNativeMenuBar(false);
    menus->setObjectName("materialMenus");
    menus->setMinimumHeight(28);
    auto general = menus->addMenu("常规");
    auto mechanical = menus->addMenu("机械");
    auto thermal = menus->addMenu("热");
    auto elastic = mechanical->addMenu("弹性");
    auto plastic = mechanical->addMenu("塑性");
    for (int i : {0, 1, 5, 3, 4, 2, 6}) {
      auto action = (i == 2 || i == 6 ? plastic : elastic)
                        ->addAction(type->itemText(i).section(" → ", -1));
      if (i == 2)
        action->setObjectName("materialPlasticAction");
      action->setEnabled(
          !source ||
          (i == 2 && (original["cae_behavior"].toMap()["kind"].toInt() == 2 ||
                      (original["type"] == "ComputeIsotropicElasticityTensor" &&
                       original["cae_managed"].toBool()))));
      connect(action, &QAction::triggered, type,
              [=] { type->setCurrentIndex(i); });
    }
    l->addRow(menus);
    menus->show();
    l->addRow("材料行为", type);
    const auto props = original["cae_behavior"].toMap();
    QVariantMap generated;
    auto reason = PlasticKeywords::generated(props, generated);
    require(reason.isEmpty(), reason);
    const bool keywordManaged = PlasticKeywords::managed(generated);
    const bool withEdits = props.contains("keyword_base");
    auto plasticEditor = new PlasticEditor(
        w->cae_xy_, !keywordManaged && props["kind"].toInt() == 2
                        ? generated
                        : QVariantMap{});
    l->addRow(plasticEditor);
    auto keywordHint = new QLabel(
        "塑性参数由关键字管理。请从模型 → 编辑关键字 → 当前模型修改。");
    if (PlasticKeywords::hasConflicts(props))
      keywordHint->setText("存在 *Conflicts，请从模型 → 编辑关键字解决冲突。");
    else if (withEdits && !keywordManaged)
      keywordHint->setText(
          "此处显示模型生成值。修改后将与关键字编辑器中的内容合并。");
    keywordHint->setObjectName("materialKeywordHint");
    l->addRow(keywordHint);
    auto legendData = new QLabel;
    l->addRow(legendData);
    auto data = new QPlainTextEdit(
        props["kind"].toInt() == 2 ? QString() : props["data"].toString());
    data->setObjectName("materialData");
    data->setFixedHeight(88);
    l->addRow(data);
    auto cdp = new QWidget;
    auto cdpForm = new QFormLayout(cdp);
    cdpForm->setContentsMargins(0, 0, 0, 0);
    QStringList cdpKeys{"dilation_angle",
                        "eccentricity",
                        "biaxial_to_uniaxial_compression_ratio",
                        "tensile_meridian_ratio",
                        "viscosity",
                        "compression_hardening_file",
                        "compression_damage_file",
                        "tension_stiffening_file",
                        "tension_damage_file",
                        "tension_recovery",
                        "compression_recovery",
                        "maximum_substeps",
                        "maximum_strain_increment"};
    QStringList cdpNames{"膨胀角 (°)",       "偏心率",       "fb₀/fc₀",
                         "Kc",           "黏性参数 (s)",     "压缩硬化文件",
                         "压缩损伤文件", "拉伸刚化文件", "拉伸损伤文件",
                         "拉伸恢复",     "压缩恢复",     "最大子步数",
                         "最大应变增量"};
    QStringList defaults{"36", "0.1", "1.16", "0.667", "0.0005", "",      "",
                         "",   "",    "0",    "1",     "256",    "2.5e-5"};
    QList<QLineEdit *> inputs;
    for (int i = 0; i < cdpKeys.size(); ++i) {
      auto e = field(cdpForm, cdpNames[i], cdpKeys[i],
                     original.value(cdpKeys[i], defaults[i]).toString());
      if (i >= 5 && i <= 8) {
        auto choose =
            e->addAction(w->style()->standardIcon(QStyle::SP_DialogOpenButton),
                         QLineEdit::TrailingPosition);
        connect(choose, &QAction::triggered, e, [e] {
          auto path = QFileDialog::getOpenFileName(e, "选择材料数据");
          if (!path.isEmpty())
            e->setText(path);
        });
      }
      inputs << e;
    }
    l->addRow(cdp);

    auto E = field(l, "杨氏模量 (Pa)", "elasticE", "");
    auto nu = field(l, "泊松比 (–)", "elasticNu", "");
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
    auto advanced = new QCheckBox("高级参数");
    advanced->setObjectName("materialAdvanced");
    l->addRow(advanced);
    auto density =
        field(l, "常规 → 密度", "materialDensity", props["density"].toString());
    auto alpha = field(l, "机械 → 热膨胀系数", "materialExpansion",
                       props["expansion"].toString());
    auto conductivity = field(l, "热 → 热导率", "materialConductivity",
                              props["conductivity"].toString());
    auto heat = field(l, "热 → 比热", "materialHeat", props["heat"].toString());
    auto units = w->findChild<QComboBox *>("materialUnits");
    using namespace material_units;
    const QList<QLineEdit *> extra{density, alpha, conductivity, heat};
    const QList<Quantity> quantities{Density, Expansion, Conductivity, Heat};
    const QStringList titles{"密度", "热膨胀系数", "热导率", "比热"};
    auto summary = new QListWidget;
    summary->setObjectName("materialBehaviors");
    summary->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    summary->setMinimumWidth(310);
    summary->addItem(type->currentText());
    for (int i = 0; i < extra.size(); ++i) {
      auto item = new QListWidgetItem(titles[i], summary);
      item->setHidden(extra[i]->text().isEmpty());
    }
    summary->setCurrentRow(0);
    l->insertRow(3, "已添加属性", summary);
    auto showPage = [=](int page) {
      summary->item(page)->setHidden(false);
      summary->setCurrentRow(page);
      summary->scrollToItem(summary->item(page));
      if (page) {
        extra[page-1]->setFocus();
        extra[page-1]->selectAll();
      }
    };
    auto behaviorAction = [=](QMenu *menu, QString label, int page) {
      auto action = menu->addAction(label);
      action->setObjectName(extra[page-1]->objectName() + "Action");
      connect(action, &QAction::triggered, dialog, [=] { showPage(page); });
      connect(type, &QComboBox::currentIndexChanged, action,
              [=](int k) { action->setEnabled(k != 6); });
    };
    behaviorAction(general, "密度", 1);
    behaviorAction(mechanical, "热膨胀", 2);
    behaviorAction(thermal, "热导率", 3);
    behaviorAction(thermal, "比热", 4);
    for (auto menu : {elastic, plastic})
      connect(menu, &QMenu::triggered, dialog, [=] { showPage(0); });
    auto describe = [=] {
      const bool mm = units->currentIndex() == 1;
      auto primary = type->currentText().section(" → ", -1);
      if (!E->text().isEmpty() && (type->currentIndex()==0 || type->currentIndex()==2 || type->currentIndex()==6))
        primary += " · E = " + E->text() + " " + unit(Pressure, mm) + " · ν = " + nu->text();
      summary->item(0)->setText(primary);
      for (int i=0; i<extra.size(); ++i) {
        auto value = extra[i]->text().trimmed();
        summary->item(i+1)->setText(titles[i] + " · " +
            (value.isEmpty() ? "待输入" : value + " " + unit(quantities[i], mm)));
      }
    };
    for (auto field : {E, nu, density, alpha, conductivity, heat})
      connect(field, &QLineEdit::textChanged, dialog, describe);
    auto changeUnits = [=](int scale) {
      const bool mm = scale == 1;
      const bool changed = E->property("displayMM").toBool() != mm;
      auto update = [=](QLineEdit *field, Quantity q, QString title) {
        if (changed) field->setText(convert(field->text(), q, mm));
        if (auto label = qobject_cast<QLabel *>(l->labelForField(field)))
          label->setText(title + " (" + unit(q, mm) + ")");
      };
      update(E, Pressure, "杨氏模量");
      for (int i=0; i<extra.size(); ++i) update(extra[i], quantities[i], titles[i]);
      for (int i=0; i<9; ++i)
        update(qobject_cast<QLineEdit *>(stiffness->cellWidget(i/3, i%3)), Pressure, {});
      legend->setText("刚度 (" + unit(Pressure, mm) + ") · 全局 1、2、3 方向\n"
                      "C1111    C1122    C1133\nC2222    C2233    C3333\nC2323    C3131    C1212");
      plasticEditor->setMetric(mm);
      if (changed && !data->toPlainText().trimmed().isEmpty()) {
        auto values = tokens(QString(data->toPlainText()).replace(',', ' '));
        for (int i=0; i<values.size(); ++i) {
          if (type->currentIndex()==4 && i>0) continue;
          values[i] = convert(values[i], type->currentIndex()==3 && i==1 ? Compliance : Pressure, mm);
        }
        data->setPlainText(values.join(", "));
      }
      E->setProperty("displayMM", mm);
      describe();
    };
    auto fitMaterial = [this] {
      dialog->adjustSize();
      if (!dialog->isVisible())
        return;
      auto room =
          QRect(w->mapToGlobal(QPoint()), w->size()).adjusted(6, 6, -6, -6);
      if (auto screen = dialog->screen())
        room = room.intersected(screen->availableGeometry());
      const auto frame = dialog->frameGeometry();
      int top =
          std::max(room.top(),
                   std::min(frame.top(), room.bottom() - frame.height() + 1));
      dialog->move(frame.left(), top);
    };
    connect(plasticEditor->findChild<QComboBox *>("plasticHardening"),
            &QComboBox::currentIndexChanged, dialog, fitMaterial);
    auto toggle = [=](int idx) {
      const bool main = summary->currentRow() == 0;
      const bool elastic = main && (idx == 0 || idx == 2 || idx == 6);
      const bool mm = units->currentIndex() == 1;
      l->setRowVisible(type, main);
      l->setRowVisible(E, elastic);
      l->setRowVisible(nu, elastic);
      l->setRowVisible(cdp, main && idx == 6);
      l->setRowVisible(advanced, main && idx == 6);
      for (int i = 9; i < inputs.size(); ++i)
        cdpForm->setRowVisible(inputs[i], advanced->isChecked());
      for (int i = 0; i < extra.size(); ++i) {
        bool current = idx != 6 && summary->currentRow() == i+1;
        l->setRowVisible(extra[i], current);
        summary->item(i+1)->setHidden(idx==6 || (!current && extra[i]->text().trimmed().isEmpty()));
      }
      int visibleRows = 0;
      for (int i = 0; i < summary->count(); ++i)
        if (!summary->item(i)->isHidden()) ++visibleRows;
      summary->setFixedHeight(visibleRows * summary->sizeHintForRow(0) +
                              2 * summary->frameWidth() + 6);
      l->setRowVisible(plasticEditor, main && idx == 2 && !keywordManaged);
      l->setRowVisible(keywordHint, main && idx == 2 && (keywordManaged || withEdits));
      l->setRowVisible(data, main && idx >= 3 && idx <= 5);
      auto stress = unit(Pressure, mm);
      legendData->setText(
          QStringList{"", "", "", "C10 (" + stress + "), D1 (" + unit(Compliance,mm) + ")",
                      "μ₁ (" + stress + "), α₁ (–), ν₁ (–)",
                      "D1111 至 D3333 … D2323 (" + stress + ") · 按 Abaqus 顺序输入 21 项"}
              .value(idx));
      l->setRowVisible(legendData, main && idx >= 3 && idx <= 5);
      l->setRowVisible(legend, main && idx == 1);
      l->setRowVisible(stiffness, main && idx == 1);
      describe();
      fitMaterial();
    };
    connect(type, &QComboBox::currentIndexChanged, dialog, toggle);
    connect(summary, &QListWidget::currentRowChanged, dialog, [=] { toggle(type->currentIndex()); });
    connect(advanced, &QCheckBox::toggled, dialog, [=] { toggle(type->currentIndex()); });
    connect(units, &QComboBox::currentIndexChanged, dialog, [=](int i) {
      changeUnits(i);
      toggle(type->currentIndex());
    });
    toggle(0);
    if (source) {
      name->setText(existing);
      name->setReadOnly(true);
      type->setCurrentIndex(original["type"] == "AbaqusCDP" ? 6
                            : original["type"] == "ComputeElasticityTensor"
                                ? 1
                                : props["kind"].toInt());
      type->setEnabled(false);
      E->setText(original["youngs_modulus"].toString());
      nu->setText(original["poissons_ratio"].toString());
      auto values = original["C_ijkl"].toString().simplified().split(' ');
      for (int i = 0; i < 9; ++i)
        qobject_cast<QLineEdit *>(stiffness->cellWidget(i / 3, i % 3))
            ->setText(values.value(i));
    }
    changeUnits(units->currentIndex());
    toggle(type->currentIndex());
    accept(l, "materialOk", [=] {
      const bool mm = units->currentIndex() == 1;
      ModelEdit edit;
      edit.kind = "Materials";
      edit.name = name->text().trimmed();
      if (existing.isEmpty())
        validate(edit.kind, edit.name);
      int k = type->currentIndex();
      QVariantMap behavior;
      if (k == 2 && keywordManaged) {
        behavior = props;
        for (auto key : {"density", "expansion", "conductivity", "heat"})
          behavior.remove(key);
      } else if (k == 2) {
        auto why = plasticEditor->read(behavior);
        require(why.isEmpty(), why);
        why = PlasticKeywords::mergeProperty(props, behavior);
        require(why.isEmpty(),
                "关键字无法合并，请先在模型菜单中核对修改。" + why);
      } else if (k >= 3 && k <= 5) {
        behavior["kind"] = k;
        auto rows =
            data->toPlainText().trimmed().split('\n', Qt::SkipEmptyParts);
        require(!rows.isEmpty(), "请输入材料参数");
        QStringList normalized;
        rows = {rows.join(" ")};
        for (auto row : rows) {
          auto items = tokens(row.replace(',', ' '));
          require(items.size() == (k == 5   ? 21
                                   : k == 4 ? 3
                                            : 2),
                  "参数个数不正确");
          for (int i=0; i<items.size(); ++i)
            if (k!=4 || i==0)
              items[i] = si(items[i], k==3 && i==1 ? Compliance : Pressure, mm);
          QList<double> x;
          for (auto value : items) {
            bool ok;
            double n = value.toDouble(&ok);
            require(ok && std::isfinite(n), "请输入有限数值");
            x << n;
          }
          if (k == 3)
            require(x[0] > 0 && x[1] >= 0, "要求 C10 > 0 且 D1 ≥ 0");
          else if (k == 4)
            require(x[0] > 0 && x[1] != 0 && x[2] > -1 && x[2] < .5,
                    "请检查 μ、α 和泊松比");
          else {
            // Abaqus gives the upper triangle by columns.
            double L[6][6] = {};
            int n = 0;
            for (int i = 0; i < 6; ++i)
              for (int j = 0; j <= i; ++j) {
                double d = x[n++];
                for (int t = 0; t < j; ++t)
                  d -= L[i][t] * L[j][t];
                if (i == j)
                  require(d > 0 && std::isfinite(d), "刚度矩阵须正定");
                L[i][j] = i == j ? std::sqrt(d) : d / L[j][j];
              }
            normalized << items.mid(0, 8).join(", ")
                       << items.mid(8, 8).join(", ")
                       << items.mid(16).join(", ");
            continue;
          }
          normalized << items.join(", ");
        }
        behavior["data"] = normalized.join("\n");
      }
      if (k != 6) {
        for (auto e : {density, alpha, conductivity, heat}) {
          if (e->text().trimmed().isEmpty())
            continue;
          bool ok;
          double n = si(e->text(), quantities[extra.indexOf(e)], mm).toDouble(&ok);
          if (!ok || !std::isfinite(n) || (e != alpha && n <= 0)) showPage(extra.indexOf(e)+1);
          require(ok && std::isfinite(n) && (e == alpha || n > 0),
                  "请检查密度与热参数");
          behavior[e == density ? "density"
                   : e == alpha ? "expansion"
                   : e == heat  ? "heat"
                                : "conductivity"] = n;
        }
      }
      auto commit = [&] {
        if (!behavior.isEmpty() || original.contains("cae_behavior"))
          edit.params["cae_behavior"] = behavior;
        if (existing.isEmpty())
          edit.params["cae_managed"] = true;

        if (existing.isEmpty()) {
          saveEdits({edit});
          return;
        }
        auto r = byName("Materials", existing);
        require(r && keyOf(r) == identity && original == dataOf(r),
                "材料已变更，请重新打开");
        saveEdits({patch(r, edit.params)});
        if (PlasticKeywords::hasConflicts(behavior) &&
            !PlasticKeywords::hasConflicts(props)) {
          auto warning = new QMessageBox(
              QMessageBox::Warning, "关键字冲突",
              "模型和关键字编辑器修改了同一关键字。两个版本均已保留。请从模型 "
              "→ 编辑关键字中删除不需要的版本和 *Conflicts 标记。",
              QMessageBox::Ok, w);
          warning->setAttribute(Qt::WA_DeleteOnClose);
          warning->button(QMessageBox::Ok)->setObjectName("keywordWarningOk");
          warning->button(QMessageBox::Ok)->setText("确定");
          warning->open();
        }
      };
      if (k >= 3 && k <= 5) {
        edit.params["type"] = "AbaqusMaterial";
        commit();
        return;
      }
      if (type->currentIndex() == 1) {
        QStringList values;
        double c[9];
        for (int i = 0; i < 9; i++) {
          auto s =
              qobject_cast<QLineEdit *>(stiffness->cellWidget(i / 3, i % 3))
                  ->text()
                  .trimmed();
          bool valid = false;
          s = si(s, Pressure, mm);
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
      double e = si(E->text(), Pressure, mm).toDouble(&a), p = nu->text().toDouble(&b);
      if (!a || !b || !std::isfinite(e) || e <= 0 || p <= -1 || p >= .5) showPage(0);
      require(a && b && std::isfinite(e) && e > 0 && p > -1 && p < .5,
              "要求 E > 0 且 −1 < ν < 0.5");
      edit.params = {{"type", "ComputeIsotropicElasticityTensor"},
                     {"youngs_modulus", (e < 9e18 && std::floor(e) == e)
                                            ? QVariant::fromValue<qlonglong>(
                                                  static_cast<qlonglong>(e))
                                            : QVariant(e)},
                     {"poissons_ratio", p}};
      if (k == 6) {
        edit.params["type"] = "AbaqusCDP";
        for (int i = 0; i < inputs.size(); ++i) {
          auto value = inputs[i]->text().trimmed();
          if (i >= 5 && i <= 8)
            require(QFileInfo(value).isFile(), "请选择" + cdpNames[i]);
          else {
            bool ok;
            double n = value.toDouble(&ok);
            require(ok && std::isfinite(n) && n >= 0 && (i != 0 || n < 90) &&
                        (i != 1 || n > 0) && (i != 2 || n > 1) &&
                        (i != 3 || (n > .5 && n <= 1)) &&
                        ((i != 9 && i != 10) || n <= 1) &&
                        (i != 11 || value.toInt() > 0) && (i != 12 || n > 0),
                    "检查" + cdpNames[i]);
          }
          edit.params[cdpKeys[i]] = value;
        }
      } else if (k == 2)
        edit.params["type"] = "AbaqusMaterial";
      commit();
    });
    fitMaterial();
  }
  const QStringList categories{"实体", "壳", "梁", "桁架", "膜"};
  const QStringList sectionTypes{"SolidSection", "ShellSection", "BeamSection",
                                 "TrussSection", "MembraneSection"};
  int dimension(int index) const {
    return index == 0                 ? 3
           : index == 1 || index == 4 ? 2
           : index == 2 || index == 3 ? 1
                                      : 0;
  }
  QString regionLabel() const {
    return regionDim == 3 ? "体" : regionDim == 2 ? "面" : "边";
  }
  int category(Row *r) const {
    return sectionTypes.indexOf(dataOf(r)["type"].toString());
  }
  bool hasMaterials(Row *r) {
    const auto names = shell_plies::materials(dataOf(r));
    if (names.empty())
      return false;
    for (auto name : names)
      if (!byName("Materials", name))
        return false;
    return true;
  }
  QString materialLabel(Row *r) {
    return shell_plies::materials(dataOf(r)).join(" / ");
  }
  void sectionEditor(QString title, int index, QString id = {},
                     bool composite = false) {
    auto section = byName("Sections", title);
    auto original = dataOf(section);
    // Reimport may leave Property active, without a part selection event.
    // Restore the mesh context only when the imported owner is unambiguous.
    if ((index == 1 || index == 4) &&
        !original.value("block").toString().isEmpty()) {
      const auto parts = rows(root("Parts"));
      if (parts.size() == 1 && dataOf(parts.front())["type"] == "OrphanMesh" &&
          (!orphan || !shellMeshRow() || v->current_file() != file))
        load(false, parts.front(), true);
    }
    auto l = form("编辑截面");
    l->addRow("名称", new QLabel(title));
    l->addRow("类别", new QLabel(categories[index]));
    const bool layered = composite || original.contains("plies");
    auto labels = [this, original](bool byElement,
                                   QMap<int, QList<int>> *cells) -> QList<int> {
      if (!orphan || !shellMeshRow() || !v->mesh_grid_)
        return {};
      const auto sets = QJsonDocument::fromJson(
                            dataOf(shellMeshRow())["inp_sets"].toByteArray())
                            .object();
      QSet<int> elements, nodes;
      for (const auto &g :
           original.value("block").toString().split(' ', Qt::SkipEmptyParts))
        for (auto id : sets["E:" + g.toUpper()].toArray())
          elements.insert(id.toInt());
      if (byElement)
        return elements.values();
      auto grid = v->mesh_grid_.GetPointer();
      auto tags = grid->GetCellData()->GetArray("elem_tag");
      auto labels = grid->GetPointData()->GetArray("node_tag");
      if (!tags || !labels || elements.empty())
        return {};
      vtkNew<vtkIdList> ids;
      for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i)
        if (elements.contains(int(tags->GetTuple1(i)))) {
          grid->GetCellPoints(i, ids);
          for (vtkIdType j = 0; j < ids->GetNumberOfIds(); ++j) {
            int node = int(labels->GetTuple1(ids->GetId(j)));
            nodes.insert(node);
            if (cells)
              (*cells)[int(tags->GetTuple1(i))] << node;
          }
        }
      return nodes.values();
    };
    auto availableFields = [this]() {
      element_thickness::Fields fields;
      for (auto row : rows(root("Sections"))) {
        auto issue = element_thickness::collect(dataOf(row), fields);
        require(issue.isEmpty(), issue);
      }
      return fields;
    };
    auto library = availableFields();
    auto distribution = (index == 1 || index == 4)
                            ? new ThicknessEditor(original, labels, library)
                            : nullptr;
    auto checkDistribution = [=](const QVariantMap &values) {
      if (values.contains("element_thickness") ||
          element_thickness::variablePlies(values.value("plies").toList())) {
        require(library == availableFields(), "离散场已改变，请重新打开截面");
        element_thickness::Fields chosen;
        auto why = element_thickness::collect(values, chosen);
        require(why.isEmpty(), why);
        if (!section)
          for (auto it = chosen.cbegin(); it != chosen.cend(); ++it)
            if (library.contains(it.key()))
              require(library.value(it.key()) == it.value(),
                      "请在已有截面中编辑共享场");
      }
      if (!values.contains("nodal_thickness"))
        return;
      QMap<int, double> merged;
      auto issue = shell_plies::mergeNodal(values, merged);
      require(issue.isEmpty(), issue);
      for (auto row : rows(root("Sections")))
        if (row != section && !dataOf(row)["block"].toString().isEmpty()) {
          issue = shell_plies::mergeNodal(dataOf(row), merged);
          require(issue.isEmpty(), issue);
        }
    };
    auto method =
        index == 1 ? new ShellIntegrationMethod(original, layered) : nullptr;
    if (method)
      l->addRow("截面积分", method);
    auto checkLinear = [=](Row *mat) {
      if (method && method->before->isChecked())
        require(shell_plies::linearElastic(dataOf(mat)),
                "分析前积分要求线弹性材料 · " + mat->text(0));
    };
    if (index == 1 && layered) {
      QStringList names;
      for (auto row : rows(root("Materials")))
        names << row->text(0);
      shell_plies::Frames frames;
      for (auto row : rows(root("Sections"))) {
        auto why = shell_plies::collectFrames(dataOf(row), frames);
        require(why.isEmpty(), why);
      }
      addPartFrames(frames, library);
      auto stack = new CompositeShellEditor(
          names, original, title, method, distribution, frames,
          [this](QDialog *editor, QComboBox *source,
                 const shell_plies::Frames &choices) {
            framePick = {editor, source, choices};
            editor->hide();
            dialog->hide();
            phaseTo(PlyFrame, "选择基准坐标系 · 单击轴或名称 · Esc 返回");
            w->activateWindow();
            parentWidget()->setFocus();
          },
          [this](int id, const QVariantMap &frame, double angle) {
            return plyAxesAt(id, frame, angle);
          });
      l->addRow(stack);
      accept(l, "sectionOk", [=] {
        auto values = stack->values();
        checkDistribution(values);
        shell_plies::Frames currentFrames;
        auto scalarFields = availableFields();
        element_thickness::Fields selected;
        auto fieldIssue = element_thickness::collect(values, selected);
        require(fieldIssue.isEmpty(), fieldIssue);
        scalarFields.insert(selected);
        for (auto row : rows(root("Sections"))) {
          if (row == section)
            continue;
          auto error = shell_plies::collectFrames(dataOf(row), currentFrames);
          require(error.isEmpty(), error);
        }
        auto issue = shell_plies::collectFrames(values, currentFrames);
        require(issue.isEmpty(), issue);
        for (auto it = currentFrames.cbegin(); it != currentFrames.cend(); ++it)
          require(!scalarFields.contains(it.key()),
                  "坐标系与离散场重名 · " + it.key());
        double total = 0;
        const auto why = shell_plies::validate(values, total);
        require(why.isEmpty(), why);
        for (const auto &name : shell_plies::materials(values)) {
          auto mat = byName("Materials", name);
          require(mat, "铺层材料失效 · " + name);
          checkLinear(mat);
        }
        values["thickness"] = total;
        if (id.isEmpty()) {
          validate("Sections", title);
          ModelEdit edit;
          edit.kind = "Sections";
          edit.name = title;
          edit.params = values;
          edit.params["block"] = "";
          saveEdits({edit});
        } else {
          auto r = byName("Sections", title);
          require(r && keyOf(r) == id && dataOf(r) == original,
                  "截面已改变，请重新打开");
          saveAssignments(records(), r, values);
        }
      });
      return;
    }
    auto materials = new QComboBox;
    materials->setObjectName("sectionChoiceMaterial");
    for (auto row : rows(root("Materials"))) {
      auto m = dataOf(row);
      if (index == 2 && (m["type"] != "ComputeIsotropicElasticityTensor" ||
                         !m["cae_behavior"].toMap().isEmpty()))
        continue;
      materials->addItem(row->text(0));
    }
    if (section)
      materials->setCurrentIndex(
          materials->findText(original["material"].toString()));
    l->addRow("材料", materials);
    QLineEdit *size = nullptr;
    QComboBox *profile = nullptr;
    QString parameter = index == 3 ? "area" : "thickness";
    if (index == 2) {
      profile = new QComboBox;
      profile->setObjectName("sectionProfile");
      QSettings lib(cae_profile::libraryPath(w), QSettings::IniFormat);
      if (section)
        profile->addItem(original["profile"].toString() + " (项目)",
                         original["dimensions"]);
      for (auto k : lib.childKeys())
        profile->addItem(k, lib.value(k));
      l->addRow("轮廓", profile);
    } else if (index)
      size = field(l, index == 3 ? "横截面积" : "厚度", "sectionSize",
                   original.value(parameter, 1).toString());
    if (distribution) {
      l->insertRow(l->rowCount() - 1, index == 1 ? "壳厚度" : "膜厚度",
                   distribution);
      auto showSize = [=] {
        l->setRowVisible(size, !distribution->distributed());
      };
      connect(distribution->mode, &QComboBox::currentIndexChanged, distribution,
              showSize);
      showSize();
    }
    QLineEdit *points = nullptr;
    QComboBox *integration = nullptr;
    if (index == 1) {
      l->addRow("理想化", method->ideal);
      integration = new QComboBox;
      integration->setObjectName("shellIntegration");
      integration->addItems({"辛普森", "高斯"});
      integration->setCurrentIndex(
          original.value("section_integration") == "GAUSS" ? 1 : 0);
      l->addRow("厚度积分", integration);
      points = field(l, "厚度积分点", "sectionPoints",
                     original.value("integration_points", 5).toString());
      auto sync = [=](bool pre) {
        l->setRowVisible(method->ideal, pre);
        l->setRowVisible(integration, !pre);
        l->setRowVisible(points, !pre);
        if (auto warning =
                method->window()->findChild<QLabel *>("sectionOkError"))
          warning->clear();
      };
      connect(method->before, &QRadioButton::toggled, method, sync);
      sync(method->before->isChecked());
      connect(integration, &QComboBox::currentIndexChanged, points,
              [=](int i) { points->setText(i ? "3" : "5"); });
    }
    accept(l, "sectionOk", [=] {
      auto mat = byName("Materials", materials->currentText());
      require(mat, "请选择有效材料");
      QVariantMap values{{"type", sectionTypes[index]},
                         {"material", mat->text(0)},
                         {"cae_section", true}};
      if (size) {
        double n = distribution && distribution->distributed()
                       ? original.value(parameter, 1).toDouble()
                       : size->text().toDouble();
        require(n > 0 && std::isfinite(n), "厚度或面积必须为正数");
        values[parameter] = n;
      }
      if (distribution) {
        distribution->apply(values);
        checkDistribution(values);
      }
      if (method) {
        checkLinear(mat);
        method->apply(values);
      }
      if (points && !method->before->isChecked()) {
        int n = points->text().toInt();
        bool gauss = integration->currentIndex() == 1;
        require(shell_plies::validCount(n, gauss, false),
                gauss ? "高斯积分点数须为 2 至 15"
                      : "辛普森积分点数须为 3 至 99 的奇数");
        values["section_integration"] = gauss ? "GAUSS" : "SIMPSON";
        values["integration_points"] = n;
      }
      if (profile) {
        auto dims = profile->currentData().toStringList();
        require(dims.size() == 5, "请先创建梁轮廓");
        values["profile"] = !id.isEmpty() && profile->currentIndex() == 0
                                ? original["profile"]
                                : profile->currentText();
        values["dimensions"] = dims;
      }
      if (id.isEmpty()) {
        validate("Sections", title);
        ModelEdit edit;
        edit.kind = "Sections";
        edit.name = title;
        edit.params = values;
        edit.params["block"] = "";
        saveEdits({edit});
      } else {
        auto r = byName("Sections", title);
        require(r && keyOf(r) == id && dataOf(r) == original,
                "截面已改变，请重新打开");
        saveAssignments(records(), r, values);
      }
    });
  }
  void sectionDialog() {
    auto l = form("创建截面");
    auto name = field(l, "名称", "sectionName",
                      w->unique_child_name(root("Sections"), "Section-1"));
    auto type = new QComboBox;
    type->setObjectName("sectionCategory");
    type->addItems(categories);
    l->addRow("类别", type);
    auto method = new QComboBox;
    method->setObjectName("sectionMethod");
    l->addRow("类型", method);
    auto support = new QLabel;
    l->addRow(support);
    const bool hasProfile =
        !QSettings(cae_profile::libraryPath(w), QSettings::IniFormat)
             .childKeys()
             .isEmpty();
    auto change = [=](int i) {
      method->clear();
      method->addItem(QStringList{"均质", "均质壳", "梁", "桁架", "均质膜"}[i]);
      if (i == 1)
        method->addItem("复合");
      bool enabled = i != 2 || hasProfile;
      support->setText(!enabled            ? "请先创建梁轮廓"
                       : dimension(i) == 3 ? "适用于体域"
                       : dimension(i) == 2 ? "适用于面域"
                                           : "适用于边域");
      dialog->findChild<QPushButton *>("sectionContinue")->setEnabled(enabled);
    };
    accept(
        l, "sectionContinue",
        [=] {
          auto title = name->text().trimmed();
          validate("Sections", title);
          sectionEditor(title, type->currentIndex(), {},
                        method->currentIndex() == 1);
        },
        "继续…");
    connect(type, &QComboBox::currentIndexChanged, dialog, change);
    type->setCurrentIndex(regionDim == 3   ? 0
                          : regionDim == 2 ? 1
                          : hasProfile     ? 2
                                           : 3);
    change(type->currentIndex());
    dialog->adjustSize();
  }

  // Preserve creation order separately from the section library. A suppressed
  // record remains in place, even if its section or its region disappears.
  QVariantList records(Row *ownerPart = nullptr) const {
    auto data = dataOf(ownerPart ? ownerPart : part());
    if (data.contains("section_assignments"))
      return expandedRecords(data["section_assignments"].toList(), ownerPart);
    auto names = tokens(data["cell_groups"].toString()) +
                 tokens(data["region_groups"].toString()) +
                 tokens(data["shell_groups"].toString());
    QVariantList result;
    for (auto s : rows(root("Sections")))
      for (auto g : tokens(dataOf(s)["block"].toString()))
        if (names.contains(g))
          result << record(g, s);
    return expandedRecords(result, ownerPart);
  }
  // Old whole-set assignments cover every cut face. Expand on read so
  // editing or suppressing one sibling never modifies its neighbors.
  QVariantList expandedRecords(const QVariantList &source, Row *p) const {
    if (pieces.byGroup.isEmpty() || (p && p != part()))
      return source;
    QVariantList result;
    for (const auto &v : source) {
      auto a = v.toMap();
      auto group = a["region"].toString();
      if (!pieces.byGroup.contains(group)) {
        result << v;
        continue;
      }
      for (const auto &name : pieces.byGroup.value(group)) {
        a["region"] = name;
        pieces.bind(a, name);
        result << a;
      }
    }
    return result;
  }
  QVariantMap record(QString group, Row *s) const {
    return {{"region", group},
            {"section_id", keyOf(s)},
            {"section", s->text(0)},
            {"suppressed", false}};
  }
  Row *resolve(const QVariantMap &a) const {
    for (auto r : rows(root("Sections")))
      if (keyOf(r) == a["section_id"])
        return r;
    return nullptr;
  }
  QList<int> active(const QVariantList &list, QString group) const {
    QList<int> ids;
    for (int i = 0; i < list.size(); i++) {
      auto a = list[i].toMap();
      if (a["region"] == group && !a["suppressed"].toBool())
        ids << i;
    }
    return ids;
  }
  QStringList assignments(QString group) const {
    QStringList names;
    auto list = records();
    for (int i : active(list, group)) {
      auto r = resolve(list[i].toMap());
      names << (r ? r->text(0) : QString());
    }
    return names;
  }
  void saveAssignments(const QVariantList &next, Row *edited = nullptr,
                       QVariantMap changes = {}) {
    QList<ModelEdit> edits;
    if (!edited) {
      require(part() && dataOf(part())[orphan ? "mesh" : "brep"] == file,
              "部件已改变");
      edits << patch(part(), {{"section_assignments", next}});
    }
    // Project all live assignments to Sections (preflight), only the last
    // active assignment for each volume to Materials (solver input).
    QHash<Row *, QStringList> sectionBlocks, matBlocks;
    QSet<QString> touched;
    QSet<Row *> managed;
    for (auto p : rows(root("Parts"))) {
      if (!edited && p != part())
        continue;
      auto old = records(p), list = edited ? old : next;
      for (const auto &v : old + list) {
        auto a = v.toMap();
        touched.insert(a["region"].toString());
        if (a.contains("shell_group"))
          touched.insert(a["shell_group"].toString());
        auto r = resolve(a);
        if (auto m = byName("Materials", dataOf(r)["material"].toString()))
          managed.insert(m);
      }
      for (int i = 0; i < list.size(); i++) {
        auto a = list[i].toMap();
        auto r = resolve(a);
        if (!r || a["suppressed"].toBool())
          continue;
        auto g = a["region"].toString();
        sectionBlocks[r] << g;
        auto m =
            byName("Materials",
                   (r == edited ? changes : dataOf(r))["material"].toString());
        if (!m)
          continue;
        managed.insert(m);
        if (category(r) == 0 && active(list, g).last() == i)
          matBlocks[m] << g;
      }
    }
    element_thickness::Fields fieldChanges;
    if (edited) {
      auto why = element_thickness::collect(changes, fieldChanges);
      require(why.isEmpty(), why);
    }
    for (auto kind : {"Sections", "Materials"})
      for (auto row : rows(root(kind))) {
        const bool section = row->parent() == root("Sections");
        auto d = dataOf(row);
        auto blocks = tokens(d["block"].toString());
        auto updated = blocks;
        for (auto g : touched)
          updated.removeAll(g);
        updated += section ? sectionBlocks.value(row) : matBlocks.value(row);
        updated.removeDuplicates();
        auto delta = row == edited ? changes : QVariantMap{};
        if (section && row != edited && !fieldChanges.empty())
          delta = element_thickness::updatedReferences(d, fieldChanges);
        if (!section && !managed.contains(row) && !d["cae_managed"].toBool())
          continue;
        if (!section && managed.contains(row) && !d["cae_managed"].toBool())
          delta["cae_managed"] = true;
        if (updated != blocks)
          delta["block"] = updated.join(" ");
        if (!delta.isEmpty()) {
          auto edit = patch(row, delta);
          if (row == edited && changes.contains("type") &&
              (shell_plies::before(d) != shell_plies::before(changes) ||
               (d.contains("orientation") &&
                !changes.contains("orientation")) ||
               (d.contains("element_thickness") &&
                !changes.contains("element_thickness")) ||
               (d.contains("nodal_thickness") &&
                !changes.contains("nodal_thickness")))) {
            // A patch cannot erase hidden point counts or an old idealization.
            for (auto field :
                 {"integration_method", "idealization", "integration_points",
                  "section_integration", "nodal_thickness", "element_thickness",
                  "orientation"})
              d.remove(field);
            d.insert(delta);
            edit.action = ModelEdit::Replace;
            edit.params = d;
          }
          edits << edit;
        }
      }
    saveEdits(edits);
  }
  void assignTo(QString title) {
    auto r = byName("Sections", title);
    require(r && dimension(category(r)) == regionDim,
            "请选择与所选区域维度一致的截面");
    require(hasMaterials(r), "材料引用已失效，请修复截面");
    auto list = records();
    require(replaceIndex < 0 || list == editingRecords,
            "指派记录已改变，请重新选择");
    auto ordered = selected.values();
    std::sort(ordered.begin(), ordered.end());
    int insertAt = replaceIndex;
    bool off = false;
    if (insertAt >= 0)
      off = list.takeAt(insertAt).toMap()["suppressed"].toBool();
    QSet<QString> assigned;
    for (int id : ordered) {
      auto g = groups.value(id - 1);
      if (assigned.contains(g))
        continue;
      assigned.insert(g);
      require(!g.isEmpty(), "区域引用已过期，请重选");
      auto a = record(g, r);
      pieces.bind(a, g);
      if (replaceIndex >= 0) {
        a["suppressed"] = off;
        list.insert(insertAt++, a);
      } else
        list << a;
    }
    saveAssignments(list);
    say("已指派 " + title);
  }
  QVariantMap previewAxes;
  struct SurfaceSite {
    gp_Pnt point;
    gp_Vec normal;
  };
  // A split face only occupies part of its UV bounds. Keep preview and
  // inspection on the retained face, even when a slot removed its UV center.
  static QList<SurfaceSite> shellSites(TopoDS_Face face, bool multiple = false,
                                      bool flipped = false) {
    if (flipped)
      face.Reverse();
    BRepAdaptor_Surface s(face);
    if (!multiple && s.GetType() == GeomAbs_Plane) {
      auto point = center(face);
      if (BRepClass_FaceClassifier(face, point, 1.e-7).State() != TopAbs_IN)
        point = interiorPoint(face);
      return {{point, gp_Vec(normal(face))}};
    }
    QList<SurfaceSite> result;
    auto append = [&](double fu, double fv) {
      const double u =
          s.FirstUParameter() + (s.LastUParameter() - s.FirstUParameter()) * fu;
      const double v =
          s.FirstVParameter() + (s.LastVParameter() - s.FirstVParameter()) * fv;
      if (BRepClass_FaceClassifier(face, gp_Pnt2d(u, v), 1e-7).State() !=
          TopAbs_IN)
        return false;
      gp_Pnt pt;
      gp_Vec du, dv;
      s.D1(u, v, pt, du, dv);
      auto n = du.Crossed(dv);
      if (n.Magnitude() < 1.e-12)
        return false;
      for (const auto &old : result)
        if (old.point.Distance(pt) < 1.e-8)
          return false;
      if (face.Orientation() == TopAbs_REVERSED)
        n.Reverse();
      result.append({pt, n.Normalized()});
      return true;
    };
    // Center first. Search the same isoparametric line before moving
    // across a narrow or disconnected trimmed portion of the surface.
    for (double f : {.5, .08, .92, .29, .71}) {
      if (append(f, f))
        continue;
      for (int step = 1; step <= 32; ++step) {
        double t = .5 + (step % 2 ? 1. : -1.) * ((step + 1) / 2) / 33.;
        if (append(f, t) || append(t, f))
          break;
      }
    }
    if (result.isEmpty())
      for (int a = 1; a < 17 && result.isEmpty(); ++a)
        for (int b = 1; b < 17; ++b)
          if (append(a / 17., b / 17.))
            break;
    return result;
  }
  mutable QMap<int, QList<SurfaceSite>> siteCache;
  const QList<SurfaceSite> &sites(int i, bool multiple = false) const {
    const int key = multiple ? -i : i;
    if (!siteCache.contains(key))
      siteCache.insert(key, shellSites(TopoDS::Face(regions(i)), multiple,
          orientationValue("shell_normal_reversed", groups.at(i - 1)).toBool()));
    const auto &points = siteCache.constFind(key).value();
    require(!points.isEmpty(), "找不到可用的壳面内部采样点，请复核几何");
    return points;
  }
  bool curvedSurface(int i) const {
    return regionDim == 2 &&
           BRepAdaptor_Surface(TopoDS::Face(regions(i))).GetType() !=
               GeomAbs_Plane;
  }
  gp_Vec tangent(int i, gp_Pnt &pt, double fraction = .5,
                 double across = .5) const {
    if (regionDim == 2) {
      auto face = TopoDS::Face(regions(i));
      if (orientationValue("shell_normal_reversed", groups.at(i - 1)).toBool())
        face.Reverse();
      BRepAdaptor_Surface s(face);
      if (s.GetType() == GeomAbs_Plane) {
        pt = center(face);
        return gp_Vec(normal(face));
      }
      const double u = s.FirstUParameter() +
                       (s.LastUParameter() - s.FirstUParameter()) * fraction;
      const double v = s.FirstVParameter() +
                       (s.LastVParameter() - s.FirstVParameter()) * across;
      gp_Vec du, dv;
      s.D1(u, v, pt, du, dv);
      auto n = du.Crossed(dv);
      require(n.Magnitude() > 1e-12, "壳面法向不确定，请先切分奇异区域");
      if (face.Orientation() == TopAbs_REVERSED)
        n.Reverse();
      return n.Normalized();
    }
    auto e = TopoDS::Edge(regions(i));
    BRepAdaptor_Curve c(e);
    gp_Vec t;
    c.D1(c.FirstParameter() +
             (c.LastParameter() - c.FirstParameter()) * fraction,
         pt, t);
    if ((e.Orientation() == TopAbs_REVERSED) !=
        orientationValue("beam_tangent_reversed", groups.at(i - 1)).toBool())
      t.Reverse();
    return t.Normalized();
  }
  // *ORIENTATION writes the original basis. Rotate around the selected
  // axis first, then project its cyclic successor onto each shell element.
  struct MaterialFrame {
    gp_Vec first, second;
    int normalAxis = 3;
    gp_Vec direction(int axis) const {
      return axis == 1 ? first : axis == 2 ? second : first.Crossed(second);
    }
    gp_Vec turned(int axis, double degrees) const {
      return direction(axis).Rotated(
          gp_Ax1(gp_Pnt(), gp_Dir(direction(normalAxis))),
          degrees * std::acos(-1.) / 180.);
    }
    gp_Vec reference() const { return direction(normalAxis % 3 + 1); }
    gp_Vec rotated(double degrees) const {
      const double angle = degrees * std::acos(-1.) / 180.;
      return reference() * std::cos(angle) +
             direction((normalAxis + 1) % 3 + 1) * std::sin(angle);
    }
    gp_Vec projected(const gp_Vec &normal, double degrees) const {
      auto ref = rotated(degrees);
      auto axis = ref - normal * ref.Dot(normal);
      require(axis.Magnitude() > 1e-7, "旋转后的参考方向平行于面法向");
      return axis.Normalized();
    }
  };
  // A datum defines a field shared by solid axes and shell projections.
  struct SpatialFrame {
    MaterialFrame basis;
    double angle;
    QString name;
    QString system = "RECTANGULAR";
    gp_Pnt origin;
    bool varying() const { return system != "RECTANGULAR"; }

    // Abaqus defines both polar systems by two points on the polar axis.
    // A spherical radius includes the axial component. A cylindrical one
    // lies in the normal plane. Neither has a unique azimuth at the pole.
    std::optional<MaterialFrame> at(const gp_Pnt &point) const {
      if (!varying())
        return basis;
      const auto z = basis.direction(3);
      const gp_Vec offset(origin, point);
      auto circumferential = z.Crossed(offset);
      if (circumferential.Magnitude() <= 1.e-9)
        return std::nullopt;
      circumferential.Normalize();
      const auto radial = system == "SPHERICAL"
                              ? offset.Normalized()
                              : circumferential.Crossed(z);
      return MaterialFrame{radial, circumferential, basis.normalAxis};
    }

    QString description(const QList<gp_Pnt> &sites) const {
      QString text = QString("%1 · 轴 %2 · %3°").arg(name).arg(basis.normalAxis).arg(angle);
      auto local = basis;
      if (varying()) {
        int count = 0;
        gp_Pnt first;
        for (const auto &pt : sites) {
          auto sample = at(pt);
          if (sample && ++count == 1) {
            first = pt;
            local = *sample;
          }
        }
        text += QString(" · %1 · %2 个有效点").arg(system).arg(count);
        if (sites.size() > count)
          text += QString(" · %1 个极轴奇点").arg(sites.size() - count);
        if (!count)
          return text + " · 无可用方向";
        text += QString("\n参考点 (%1, %2, %3)").arg(first.X()).arg(first.Y()).arg(first.Z());
      }
      const auto d = local.turned(1, angle);
      return text + QString(" · 方向 1 (%1, %2, %3)")
                        .arg(d.X(), 0, 'f', 4).arg(d.Y(), 0, 'f', 4).arg(d.Z(), 0, 'f', 4);
    }
  };

  static gp_Ax3 plyBasis(const QVariantMap &frame) {
    auto coords = frame.value("points").toList();
    auto at = [&](int i) {
      return gp_Pnt(coords.at(i).toDouble(), coords.at(i + 1).toDouble(),
                    coords.at(i + 2).toDouble());
    };
    const auto a = at(0), b = at(3);
    const auto system = frame.value("system").toString();
    gp_Vec x, y;
    if (shell_plies::polarSystem(system)) {
      const auto z = gp_Vec(a, b).Normalized();
      x = (std::abs(z.X()) < .9 ? gp_Vec(1, 0, 0) : gp_Vec(0, 1, 0))
              .Crossed(z)
              .Normalized();
      y = z.Crossed(x);
    } else {
      const auto c = at(6);
      x = gp_Vec(c, a).Normalized();
      y = x.Crossed(gp_Vec(c, b)).Normalized().Crossed(x);
    }
    return gp_Ax3(a, gp_Dir(x.Crossed(y)), gp_Dir(x));
  }

  // INP stores coordinate values, not a live reference to a CAE datum.
  // Only offer datums from the displayed part, avoiding name collisions.
  void addPartFrames(shell_plies::Frames &choices,
                     const element_thickness::Fields &fields) const {
    auto body = w->active_part_item();
    if (!body && rows(root("Parts")).size() == 1)
      body = rows(root("Parts")).front();
    if (!body || dataOf(body)["mesh"].toString() != v->current_file())
      return;
    for (auto row : rows(root("Datums"))) {
      const auto data = dataOf(row);
      if (data["type"] != "Csys" || data["owner_id"] != keyOf(body))
        continue;
      try {
        const auto f = datumFrame(body, keyOf(row), 3, 0);
        auto name = row->text(0);
        for (int i = 1; !element_thickness::validName(name) ||
                        choices.contains(name.toUpper()) ||
                        fields.contains(name.toUpper());
             ++i)
          name = "Datum-" + QString::number(i);
        QVariantList values;
        auto point = [&](const gp_Pnt &pt) {
          values << pt.X() << pt.Y() << pt.Z();
        };
        if (f.varying()) {
          point(f.origin);
          point(f.origin.Translated(f.basis.direction(3)));
        } else {
          point(f.origin.Translated(f.basis.first));
          point(f.origin.Translated(f.basis.second));
          point(f.origin);
        }
        QVariantMap frame{{"name", name},
                          {"system", f.system},
                          {"points", values},
                          {"normal_axis", 3},
                          {"rotation", 0.}};
        if (shell_plies::frameError(frame).isEmpty())
          choices.insert(name.toUpper(), frame);
      } catch (const Standard_Failure &) {
        continue;
      } catch (const std::exception &) {
        continue;
      }
    }
  }

  void drawPlyFrames() {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    framePick.targets.clear();
    if (!v->renderer_)
      return;
    QRegion used;
    QList<CsysLabel> labels;
    for (auto it = framePick.frames.cbegin(); it != framePick.frames.cend();
         ++it) {
      const auto &frame = it.value();
      try {
        drawCsys(p, plyBasis(frame), frame.value("system").toString(),
                 frame.value("name").toString(), false, used, labels,
                 &framePick.targets[it.key()], framePick.hovered == it.key());
      } catch (const Standard_Failure &) {
        // One degenerate frame must not obstruct the other candidates.
      }
    }
    drawCsysLabels(p, used, labels);
  }
  void finishPlyPick(const QString &key) {
    auto editor = framePick.editor;
    auto source = framePick.source;
    if (source && !key.isEmpty()) {
      int index = source->findData(key);
      if (index >= 0)
        source->setCurrentIndex(index);
    }
    framePick = {};
    phaseTo(Idle);
    if (dialog && editor) {
      dialog->show();
      editor->open();
      editor->raise();
      editor->activateWindow();
      if (source)
        source->setFocus();
    }
  }
  void listPlyFrames(const QStringList &matches = {}) {
    auto picker = new QDialog(dialog);
    picker->setWindowTitle("基准坐标系列表");
    picker->setAttribute(Qt::WA_DeleteOnClose);
    auto layout = new QVBoxLayout(picker);
    auto items = new QListWidget;
    items->setObjectName("plyFrameNames");
    layout->addWidget(items);
    for (auto it = framePick.frames.cbegin(); it != framePick.frames.cend();
         ++it) {
      if (!matches.isEmpty() && !matches.contains(it.key()))
        continue;
      auto item = new QListWidgetItem(
          it.value().value("name").toString() + " · " +
              shell_plies::systemLabel(it.value().value("system").toString()),
          items);
      item->setData(Qt::UserRole, it.key());
      if (framePick.hovered == it.key())
        items->setCurrentItem(item);
    }
    auto buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto ok = buttons->button(QDialogButtonBox::Ok);
    ok->setText("确定");
    ok->setObjectName("plyFrameListOk");
    ok->setEnabled(items->currentItem());
    buttons->button(QDialogButtonBox::Cancel)
        ->setObjectName("plyFrameListCancel");
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    layout->addWidget(buttons);
    connect(items, &QListWidget::currentRowChanged, ok,
            [ok](int i) { ok->setEnabled(i >= 0); });
    connect(items, &QListWidget::itemDoubleClicked, picker, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::accepted, picker, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, picker, &QDialog::reject);
    connect(picker, &QDialog::accepted, this, [this, items] {
      if (phase == PlyFrame && items->currentItem())
        finishPlyPick(items->currentItem()->data(Qt::UserRole).toString());
    });
    connect(picker, &QDialog::rejected, this,
            [this] { parentWidget()->setFocus(); });
    picker->open();
  }
  bool pickFrameEvent(QEvent *e) {
    if (e->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
      finishPlyPick({});
      return true;
    }
    if (e->type() == QEvent::Wheel)
      update();
    if (e->type() == QEvent::Leave) {
      framePick.hovered.clear();
      update();
    }
    auto m = dynamic_cast<QMouseEvent *>(e);
    if (!m || (m->modifiers() & Qt::ControlModifier))
      return false;
    const bool move = e->type() == QEvent::MouseMove;
    if (!move && m->button() != Qt::LeftButton)
      return false;
    if (e->type() == QEvent::MouseButtonPress)
      return true;
    if (!move && e->type() != QEvent::MouseButtonRelease)
      return false;
    QStringList hits;
    for (auto it = framePick.targets.cbegin(); it != framePick.targets.cend();
         ++it)
      if (it.value().contains(m->position()))
        hits << it.key();
    framePick.hovered = hits.size() == 1 ? hits.front() : QString();
    update();
    if (!move && hits.size() == 1)
      finishPlyPick(hits.front());
    else if (!move && hits.size() > 1)
      listPlyFrames(hits);
    else if (!move)
      say("未选中坐标系 · 单击轴或名称，或从列表选择");
    else if (hits.empty()) {
      if (hint->text().startsWith("基准坐标系 ·") ||
          hint->text().startsWith("坐标系重合"))
        say("选择基准坐标系 · 单击轴或名称 · Esc 返回");
    } else
      say(hits.size() == 1
              ? "基准坐标系 · " + framePick.frames.value(hits.front())
                                      .value("name")
                                      .toString()
              : "坐标系重合 · 单击从列表选择");
    return !move || m->buttons() == Qt::NoButton;
  }
  // A preview samples one parametric center, not an integration point.
  // The current connectivity already includes any normal reversal.
  QString plyAxesAt(int id, const QVariantMap &frame, double relative) const {
    try {
      auto grid = v->mesh_grid_.GetPointer();
      auto row = shellMeshRow();
      require(orphan && grid && row &&
                  dataOf(row)["inp_mesh_hash"] == w->mesh_snapshot_.mesh_sha256,
              "网格已变更，请重新打开截面");
      auto tags = grid->GetCellData()->GetArray("elem_tag");
      require(tags && tags->GetNumberOfComponents() == 1, "找不到单元编号");
      const auto index = tags->LookupValue(vtkVariant(id));
      require(index >= 0 && index < grid->GetNumberOfCells() &&
                  tags->GetTuple1(index) == id,
              "单元编号失效");
      vtkNew<vtkGenericCell> cell;
      grid->GetCell(index, cell);
      double uv[3] = {}, weights[9] = {};
      cell->GetParametricCenter(uv);
      auto normal = OrphanShell::surfaceNormal(grid, cell, uv);
      cell->InterpolateFunctions(uv, weights);
      gp_Pnt point;
      double xyz[3];
      grid->GetPoint(cell->GetPointId(0), xyz);
      const gp_Pnt anchor(xyz[0], xyz[1], xyz[2]);
      point = anchor;
      for (int j = 1; j < cell->GetNumberOfPoints(); ++j) {
        grid->GetPoint(cell->GetPointId(j), xyz);
        point.Translate(gp_Vec(anchor, gp_Pnt(xyz[0], xyz[1], xyz[2])) *
                        weights[j]);
      }
      const auto basis = plyBasis(frame);
      const auto a = basis.Location();
      const gp_Vec x(basis.XDirection()), y(basis.YDirection());
      const auto system = frame.value("system").toString();
      const int axis = frame.value("normal_axis").toInt();
      const SpatialFrame field{{x, y, axis},
                               frame.value("rotation").toDouble(),
                               frame.value("name").toString(),
                               system,
                               a};
      const auto local = field.at(point);
      require(local.has_value(), "单元中心在极轴上，环向不唯一");
      require(std::abs(normal.Dot(local->direction(axis))) > 1.e-7,
              "法向轴与单元中心法向垂直，请检查所选轴");
      auto first = local->projected(normal, std::remainder(field.angle, 360.));
      // An angle on a layer without an explicit override is relative to the
      // projected section frame, and turns around the signed shell normal.
      first.Rotate(gp_Ax1(point, gp_Dir(normal)),
                   std::remainder(relative, 360.) * std::acos(-1.) / 180.);
      const auto second = normal.Crossed(first);
      auto vector = [](const gp_Vec &v) {
        QStringList components;
        for (double q : {v.X(), v.Y(), v.Z()})
          components << QString::number(std::abs(q) < .00005 ? 0. : q, 'f', 4);
        return "(" + components.join(", ") + ")";
      };
      return QString("单元 %1 中心 (%2, %3, %4)\n方向 1 %5    方向 2 %6")
          .arg(id)
          .arg(point.X(), 0, 'g', 8)
          .arg(point.Y(), 0, 'g', 8)
          .arg(point.Z(), 0, 'g', 8)
          .arg(vector(first), vector(second));
    } catch (const Standard_Failure &) {
      return "坐标系或壳面退化，无法确定材料方向";
    } catch (const std::exception &e) {
      return QString::fromUtf8(e.what());
    }
  }
  static QList<gp_Pnt> solidSites(const TopoDS_Shape &solid) {
    Bnd_Box bounds;
    BRepBndLib::AddOptimal(solid, bounds, false, false);
    const auto lo = bounds.CornerMin(), hi = bounds.CornerMax();
    BRepClass3d_SolidClassifier inside(solid);
    QList<gp_Pnt> sites;
    auto probe = [&](double x, double y, double z) {
      gp_Pnt p(lo.X() + (hi.X() - lo.X()) * x,
               lo.Y() + (hi.Y() - lo.Y()) * y,
               lo.Z() + (hi.Z() - lo.Z()) * z);
      inside.Perform(p, 1.e-7);
      if (inside.State() == TopAbs_IN)
        sites << p;
    };
    // Classify each candidate against the actual solid. In particular a
    // hollow part's box center may lie in a bore.
    probe(.5, .5, .5);
    probe(.22, .22, .28);
    probe(.78, .22, .72);
    probe(.22, .78, .72);
    probe(.78, .78, .28);
    for (int i = 1; i <= 96 && sites.size() < 5; ++i)
      probe(std::fmod(i * .618033989, 1.), std::fmod(i * .414213562, 1.),
            std::fmod(i * .732050808, 1.));
    // For narrow webs or thin walls, step just inside a trimmed face.
    const double size = lo.Distance(hi);
    for (TopExp_Explorer it(solid, TopAbs_FACE); it.More() && sites.size() < 5; it.Next()) {
      try {
        for (const auto &site : shellSites(TopoDS::Face(it.Current()))) {
          for (double scale : {.01, .0001, .000001}) {
            auto pt = site.point.Translated(site.normal * (-size * scale));
            inside.Perform(pt, 1.e-7);
            if (inside.State() == TopAbs_IN) {
              sites << pt;
              break;
            }
          }
          if (sites.size() == 5)
            break;
        }
      } catch (const Standard_Failure &) {
        continue;
      } catch (const std::exception &) {
        continue;
      }
    }
    return sites;
  }
  mutable QMap<int, QList<gp_Pnt>> solidSiteCache;
  QList<gp_Pnt> solidPoints(int i) const {
    if (!solidSiteCache.contains(i))
      solidSiteCache.insert(i, solidSites(solids(i)));
    return solidSiteCache.value(i);
  }

  static QJsonObject solidSample(const SpatialFrame &frame, const gp_Pnt &point) {
    QJsonObject sample{{"point", jsonXYZ(point)}};
    auto basis = frame.at(point);
    if (!basis)
      sample["material_error"] = "位于极轴或球心，周向不唯一";
    else
      for (int a = 1; a <= 3; ++a)
        sample["direction_" + QString::number(a)] = jsonXYZ(basis->turned(a, frame.angle));
    return sample;
  }

  SpatialFrame solidFrame(Row *body, const QVariantMap &spec) const {
    bool ok = false;
    const int axis = spec.value("rotation_axis").toInt();
    const double angle = spec.value("angle").toDouble(&ok);
    require(axis >= 1 && axis <= 3 && ok && std::isfinite(angle) &&
                spec.contains("datum_id"), "实体材料方向参数无效");
    return datumFrame(body, spec.value("datum_id").toString(), axis, angle);
  }

  SpatialFrame datumFrame(Row *body, const QString &id, int axis, double angle) const {
    require(axis >= 1 && axis <= 3 && std::isfinite(angle), "材料方向参数无效");
    if (id.isEmpty())
      return {{gp_Vec(1, 0, 0), gp_Vec(0, 1, 0), axis}, angle, "GLOBAL"};
    for (auto r : rows(root("Datums"))) {
      if (keyOf(r) != id)
        continue;
      const auto data = dataOf(r);
      if (data["type"] != "Csys" || data["owner_id"] != keyOf(body))
        break;
      auto system = data.value("coordinate_system", "RECTANGULAR").toString();
      require(system == "RECTANGULAR" || system == "CYLINDRICAL" || system == "SPHERICAL",
              "未知材料坐标系类型");
      gp_Vec x(coords(data["x_axis"])), z(coords(data["direction"]));
      auto y = z.Crossed(x);
      require(x.Magnitude() > 1e-9 && y.Magnitude() > 1e-9,
              "材料坐标系无效");
      auto position = gp_Pnt(coords(data["point"]));
      require(std::isfinite(position.X()) && std::isfinite(position.Y()) &&
                  std::isfinite(position.Z()), "基准原点坐标无效");
      return {{x.Normalized(), y.Normalized(), axis}, angle,
              "SYSTEM · " + r->text(0), system, position};
    }
    throw std::runtime_error("材料坐标系引用已失效");
  }

  QMap<QString, SpatialFrame> previewShellFrames;

  // Check the actual trimmed face, independently of the display samples.
  // An axis may pierce the interior between two UV samples, or coincide
  // with a generator over several disjoint portions of a cut shell.
  struct PoleContact {
    gp_Pnt start, end;
    bool segment() const { return start.Distance(end) > 1.e-7; }
  };
  static QList<PoleContact> shellPoles(const TopoDS_Face &face,
                                       const SpatialFrame &field) {
    QList<PoleContact> hits;
    if (!field.varying())
      return hits;
    const gp_Vec axis = field.basis.direction(3);
    Bnd_Box bounds;
    BRepBndLib::AddOptimal(face, bounds, false, false);
    const auto lo = bounds.CornerMin(), hi = bounds.CornerMax();
    const auto center = gp_Pnt((lo.XYZ() + hi.XYZ()) * .5);
    const gp_Lin line(field.origin, gp_Dir(axis));
    const double radius = lo.Distance(hi) * .5 + 1.e-5;
    if (line.Distance(center) > radius)
      return hits;
    const double t = gp_Vec(field.origin, center).Dot(axis);
    const auto along = [&](double x) { return field.origin.Translated(axis * x); };
    const auto edge = BRepBuilderAPI_MakeEdge(along(t - radius), along(t + radius)).Edge();
    BRepAlgoAPI_Common overlap;
    overlap.SetNonDestructive(true);
    NCollection_List<TopoDS_Shape> arguments, tools;
    arguments.Append(edge);
    tools.Append(face);
    overlap.SetArguments(arguments);
    overlap.SetTools(tools);
    // Swept B-splines can deviate from the nominal generator within
    // the trim tolerance. Limit the allowance to this overlap operation.
    double tolerance = BRep_Tool::Tolerance(face);
    for (TopExp_Explorer it(face, TopAbs_EDGE); it.More(); it.Next())
      tolerance = std::max(tolerance, BRep_Tool::Tolerance(TopoDS::Edge(it.Current())));
    overlap.SetFuzzyValue(std::min(tolerance, 5.e-6));
    overlap.Build();
    require(overlap.IsDone() && !overlap.HasErrors(), "无法检查极轴与壳面的重合区间");
    for (TopExp_Explorer it(overlap.Shape(), TopAbs_EDGE); it.More(); it.Next()) {
      BRepAdaptor_Curve curve(TopoDS::Edge(it.Current()));
      hits.append({curve.Value(curve.FirstParameter()), curve.Value(curve.LastParameter())});
    }
    IntCurvesFace_ShapeIntersector cut;
    cut.Load(face, 1.e-7);
    cut.Perform(line, t - radius, t + radius);
    require(cut.IsDone(), "无法检查极轴与壳面的交点");
    for (int j = 1; j <= cut.NbPnt(); ++j) {
      if (cut.State(j) != TopAbs_IN && cut.State(j) != TopAbs_ON)
        continue;
      auto point = cut.Pnt(j);
      bool covered = false;
      for (const auto &hit : hits)
        if (point.Distance(hit.start) + point.Distance(hit.end)
            <= hit.start.Distance(hit.end) + 2.e-7) {
          covered = true;
          break;
        }
      if (!covered)
        hits.append({point, point});
    }
    return hits;
  }
  struct CachedPoles {
    gp_Pnt origin;
    gp_Vec axis;
    QList<PoleContact> hits;
  };
  mutable QMap<int, CachedPoles> poleCache;
  const QList<PoleContact> &poles(int i, const SpatialFrame &field) const {
    const auto axis = field.basis.direction(3);
    auto old = poleCache.constFind(i);
    if (old == poleCache.cend() || old->origin.Distance(field.origin) > 1.e-9 ||
        (old->axis - axis).Magnitude() > 1.e-12) {
      poleCache.insert(i, {field.origin, axis, shellPoles(TopoDS::Face(regions(i)), field)});
    }
    return poleCache.constFind(i)->hits;
  }
  static QString poleSummary(const QList<PoleContact> &hits) {
    int points = 0, segments = 0;
    for (const auto &hit : hits)
      hit.segment() ? ++segments : ++points;
    return QString("极轴奇点 %1 处，重合 %2 段").arg(points).arg(segments);
  }
  static SurfaceSite referenceSite(const QList<SurfaceSite> &points,
                                   const SpatialFrame &field) {
    for (const auto &site : points)
      if (field.at(site.point))
        return site;
    throw std::runtime_error("采样点均在极轴上，无法确定参考方向");
  }
  static void checkNormal(const SpatialFrame &field, const SurfaceSite &site) {
    const auto local = field.at(site.point).value();
    require(std::abs(site.normal.Dot(local.direction(local.normalAxis))) > 1.e-7,
            "所选法向轴与参考点法向垂直，请改选法向方向");
  }
  static QJsonArray sampleDirections(const QList<SurfaceSite> &points,
                                     const SpatialFrame &field) {
    QJsonArray samples;
    for (const auto &site : points) {
      const auto local = field.at(site.point);
      if (!local)
        continue; // Report poles separately, never fabricate a unit axis.
      auto first = local->projected(site.normal, field.angle);
      QJsonObject sample{{"point", jsonXYZ(site.point)},
                         {"normal", jsonXYZ(site.normal)},
                         {"direction_1", jsonXYZ(first)},
                         {"direction_2", jsonXYZ(site.normal.Crossed(first))}};
      if (field.varying())
        sample["reference_axis"] = jsonXYZ(local->reference());
      samples.append(sample);
    }
    return samples;
  }
  static gp_Trsf sketchBasis(Row *source) {
    const auto d = dataOf(source);
    gp_Trsf t;
    t.SetDisplacement(gp_Ax3(), gp_Ax3(gp_Pnt(), gp_Dir(coords(d["normal"])),
                                       gp_Dir(coords(d["x_axis"]))));
    return t;
  }
  static MaterialFrame coordinateFrame(const gp_Trsf &basis, int axis) {
    require(axis >= 1 && axis <= 3, "法向轴编号无效");
    return {gp_Vec(1, 0, 0).Transformed(basis),
            gp_Vec(0, 1, 0).Transformed(basis), axis};
  }
  MaterialFrame assignedFrame(Row *ownerPart, const QString &group,
                              const QString &id, int axis) const {
    if (id.isEmpty())
      return coordinateFrame(gp_Trsf(), axis);
    auto source = shellFrameSource(group, ownerPart);
    require(source && keyOf(source) == id,
            "材料方向的草图坐标系失效，请重新指派");
    return coordinateFrame(sketchBasis(source), axis);
  }
  SpatialFrame savedMaterialFrame(int i, const QString &region,
                                  const QVariant &axis) const {
    const int number = orientationValue("material_normal_axes", region).toInt();
    const auto angle = orientationValue("material_angles", region).toDouble();
    const auto id = orientationValue("material_datums", region).toString();
    if (!number && id.isEmpty())
      return {materialFrame(i, gp_Vec(coords(axis))), angle, "VECTOR"};
    auto frame = datumFrame(part(), id, number, angle);
    if (id.isEmpty())
      frame.basis = assignedFrame(
          part(), pieces.parent.value(region, region),
          orientationValue("material_frames", region).toString(), number);
    checkNormal(frame, referenceSite(sites(i, frame.varying()), frame));
    return frame;
  }
  void checkShellField(int i, const SpatialFrame &field) const {
    if (!field.varying())
      return checkAxes(i, field.basis.rotated(field.angle));
    const auto face = TopoDS::Face(regions(i));
    BRepAdaptor_Surface surface(face);
    for (int a = 0; a <= 16; ++a) {
      const double u = surface.FirstUParameter() +
                       (surface.LastUParameter() - surface.FirstUParameter()) * a / 16.;
      for (int b = 0; b <= 16; ++b) {
        const double v = surface.FirstVParameter() +
                         (surface.LastVParameter() - surface.FirstVParameter()) * b / 16.;
        if (BRepClass_FaceClassifier(face, gp_Pnt2d(u, v), 1.e-7).State() == TopAbs_OUT)
          continue;
        gp_Pnt point;
        gp_Vec du, dv;
        surface.D1(u, v, point, du, dv);
        auto n = du.Crossed(dv);
        require(n.Magnitude() > 1.e-12, "壳面法向不确定，请先切分奇异区域");
        if (auto frame = field.at(point))
          frame->projected(n.Normalized(), field.angle);
      }
    }
    sampleDirections(sites(i, true), field);
  }
  MaterialFrame materialFrame(int i, gp_Vec n) const {
    return vectorFrame(sites(i).first().normal, n, curvedSurface(i));
  }
  static MaterialFrame vectorFrame(gp_Vec t, gp_Vec n, bool curved) {
    auto second = t.Crossed(n);
    require(second.Magnitude() > 1e-7, "参考方向不能平行于面法向");
    second.Normalize();
    return {curved ? n.Normalized() : second.Crossed(t), second};
  }
  // Refine local minima of the projection length. Uniform samples alone
  // miss an edge tangent parallel to the input between two sample points.
  void checkAxes(int i, const gp_Vec &ref) const {
    const bool face = regionDim == 2;
    const int steps = face ? (curvedSurface(i) ? 16 : 1) : 64;
    gp_Pnt pt;
    auto projection = [&](double u, double v) {
      auto t = tangent(i, pt, u, v);
      auto n = ref - t * t.Dot(ref);
      if (face && n.Magnitude() <= 1.e-7 && curvedSurface(i) &&
          BRepClass_FaceClassifier(TopoDS::Face(regions(i)), pt, 1.e-7).State() == TopAbs_OUT)
        return n;
      require(n.Magnitude() > 1e-7, face ? "参考方向不能平行于面法向"
                                         : "参考方向不能平行于边的局部切向");
      return n;
    };
    for (int j = 0; j <= (face ? steps : 0); ++j) {
      const double v = double(j) / steps;
      gp_Vec prior;
      double prev2 = 0, prev = 0;
      for (int k = 0; k <= steps; ++k) {
        const double u = double(k) / steps;
        const auto axis = projection(u, v);
        double len = axis.SquareMagnitude();
        if (k >= 2 && prev < prev2 && prev <= len) {
          double a = double(k - 2) / steps, b = u;
          for (int l = 0; l < 36; ++l) {
            double x = (2 * a + b) / 3, y = (a + 2 * b) / 3;
            if (projection(x, v).SquareMagnitude() <
                projection(y, v).SquareMagnitude())
              b = y;
            else
              a = x;
          }
          projection((a + b) * .5, v);
        }
        if (!face && k)
          require(prior.Dot(axis) > 0, "梁局部轴沿切向突变，请调整方向或分段");
        prior = axis;
        prev2 = prev;
        prev = len;
      }
    }
  }
  QVariant orientationValue(const QString &field, const QString &group) const {
    const auto values = dataOf(part())[field].toMap();
    // Earlier projects stored one orientation on the parent face group.
    return values.value(group, values.value(pieces.parent.value(group)));
  }
  Row *shellFrameSource(const QString &group, Row *ownerPart) const {
    Row *source = nullptr;
    for (auto f : rows(root("Features"))) {
      const auto d = dataOf(f);
      if (d["part"] != ownerPart->text(0) || d["type"] != "ShellExtrude" ||
          !tokens(d["shell_groups"].toString()).contains(group))
        continue;
      if (source || d["normal"].toList().size() != 3 || d["x_axis"].toList().size() != 3)
        return nullptr;
      source = f;
    }
    return source;
  }
  // Mesh-only parts have no BREP. Highlight the entire collection at once,
  // without replacing the user's mesh selection or changing the active field.
  void highlightMeshRegions(const QSet<int> &tags) {
    auto grid = v->mesh_grid_;
    auto phys = grid->GetCellData()->GetArray("phys_id");
    require(phys && phys->GetNumberOfTuples() == grid->GetNumberOfCells(),
            "无法定位网格体域，请检查物理组");
    auto dim = grid->GetCellData()->GetArray("phys_dim");
    vtkNew<vtkIdList> ids;
    QSet<int> found;
    for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
      const int tag = int(phys->GetTuple1(i));
      if (tags.contains(tag) && (!dim || dim->GetTuple1(i) == 3)) {
        ids->InsertNextId(i);
        found.insert(tag);
      }
    }
    require(found == tags, "网格体域与物理组不一致，请检查源网格");
    vtkNew<vtkExtractCells> cells;
    cells->SetInputData(grid);
    cells->SetCellList(ids);
    vtkNew<vtkDataSetMapper> mapper;
    mapper->SetInputConnection(cells->GetOutputPort());
    mapper->ScalarVisibilityOff();
    priorOffsetMode = vtkMapper::GetResolveCoincidentTopology();
    mapper->SetResolveCoincidentTopologyToPolygonOffset();
    mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-1, -2);
    missingActor = vtkSmartPointer<vtkActor>::New();
    missingActor->SetMapper(mapper);
    missingActor->PickableOff();
    missingActor->GetProperty()->SetColor(.95, .18, .08);
    missingActor->GetProperty()->LightingOff();
    v->renderer_->AddActor(missingActor);
    v->render_window_->Render();
  }
  void queryMissingSections() {
    // Suppression reveals the previous assignment. A dangling last assignment
    // or an incompatible section cannot supply a section for this region.
    QHash<QString, Row *> sections;
    for (auto section : rows(root("Sections")))
      sections.insert(keyOf(section), section);
    QHash<QString, QString> effective;
    for (const auto &value : records()) {
      const auto a = value.toMap();
      if (!a["suppressed"].toBool())
        effective.insert(a["region"].toString(), a["section_id"].toString());
    }
    const auto all = propertyGroups();
    QList<TopoDS_Shape> shapes;
    if (!orphan) {
      if (regionDim == 3) {
        for (int i = 1; i <= solids.Extent(); ++i)
          shapes << solids(i);
        if (mixed())
          for (TopExp_Explorer it(shape, TopAbs_FACE, TopAbs_SOLID); it.More(); it.Next())
            shapes << it.Current();
      } else {
        for (int i = 1; i <= regions.Extent(); ++i)
          shapes << regions(i);
      }
    }
    require(!all.empty() && (orphan || shapes.size() == all.size()),
            "区域与几何不一致，请先恢复区域");
    QSet<int> tags;
    QStringList names;
    QMap<int, QStringList> refs;
    for (int i = 0; i < all.size(); ++i) {
      const auto &g = all[i];
      auto section = sections.value(effective.value(g));
      const int dim = groupDim(g);
      if (section && dimension(category(section)) == dim)
        continue;
      if (orphan)
        tags.insert(i + 1);
      else
        missingShapes << shapes[i];
      names << g;
      refs[dim] << pieces.reference.value(g, g);
    }
    const auto title = part()->text(0) + " · 缺失截面的区域";
    if (names.isEmpty()) {
      featureMessage(title + " · 所有区域均已指派截面");
      phaseTo(Inspect, "所有区域均已指派截面 · 按 Esc 退出查询");
      return;
    }
    if (orphan)
      highlightMeshRegions(tags);
    const auto count = QString("共 %1 个区域需要指派截面").arg(names.size());
    featureMessage(title + " · " + count + "\n" + names.join(", "));
    phaseTo(Inspect, count + " · 红色高亮");
    auto layout = form("缺失截面的区域");
    layout->addRow(new QLabel(count));
    auto save = new QCheckBox("将区域保存到集合");
    save->setObjectName("saveMissingSet");
    layout->addRow(save);
    auto name = field(layout, "名称", "missingSetName",
                      w->unique_child_name(root("Selections"), "Set-1"));
    name->setEnabled(false);
    connect(save, &QCheckBox::toggled, name, &QWidget::setEnabled);
    const auto revision = w->model_session_.revision();
    const auto source = owner;
    accept(layout, "missingOk", [=] {
      if (!save->isChecked()) {
        cancel();
        return;
      }
      require(part() && owner == source && revision == w->model_session_.revision(),
              "模型已改变，请重新查询");
      ModelEdit edit;
      edit.name = name->text().trimmed();
      edit.kind = "Selections";
      validate(edit.kind, edit.name);
      QVariantMap members;
      for (auto i = refs.cbegin(); i != refs.cend(); ++i)
        members.insert(QString::number(i.key()), i.value());
      edit.params = {{"type", "PartSet"}, {"part_id", source}, {"part_regions", members}};
      saveEdits({edit});
      featureMessage("已创建部件集合 " + edit.name + " · " + count);
    });
  }
  enum class ShellStep { Pick, Method, Reference };
  ShellStep shellStep = ShellStep::Pick;
  OrphanShell shellMesh;
  int referenceLabel = 0;
  QComboBox *pickMethod;
  QDoubleSpinBox *angleLimit;
  QPushButton *flipAll, *selectNormal, *confirmNormal;
  bool meshShell() const {
    return orphan && elementDisplay == ElementDisplay::Shell;
  }

  ShellSelection shellSelectionState;
  QToolBar *shellToolbar = nullptr;
  QComboBox *dragShape = nullptr, *dragRule = nullptr;
  QToolButton *closestShell = nullptr;
  QPushButton *previousHit, *nextHit, *acceptHit;
  void prepareShellTools() {
    if (!shellToolbar) {
      shellToolbar = new QToolBar("选择", w);
      shellToolbar->setObjectName("shellSelectionTools");
      shellToolbar->setMovable(false);
      shellToolbar->setFloatable(false);
      shellToolbar->addWidget(new QLabel("  选择单元  "));
      dragShape = new QComboBox;
      dragShape->setObjectName("shellDragShape");
      dragShape->setAccessibleName("拖选形状");
      dragShape->addItems({"矩形", "圆形", "多边形"});
      dragShape->setToolTip(
          "矩形拖对角，圆形拖半径，多边形拖首边后单击续点，中键闭合");
      shellToolbar->addWidget(dragShape);
      dragRule = new QComboBox;
      dragRule->setObjectName("shellDragRule");
      dragRule->setAccessibleName("拖选范围");
      dragRule->addItems(
          {"仅内部", "内部及相交", "仅相交", "外部及相交", "仅外部"});
      dragRule->setCurrentIndex(1);
      dragRule->setToolTip("按投影轮廓穿透选择所有层的壳与膜单元");
      shellToolbar->addWidget(dragRule);
      closestShell = new QToolButton;
      closestShell->setObjectName("shellClosest");
      closestShell->setAccessibleName("最近优先");
      closestShell->setToolTip(
          "最近优先 · 等深重合时逐个确认，关闭后可选择被遮挡的壳与膜");
      closestShell->setIcon(icons::toolbar("pick"));
      closestShell->setCheckable(true);
      closestShell->setChecked(true);
      shellToolbar->addWidget(closestShell);
      auto reset = [this] {
        if (!abortShellChoice()) {
          hover = 0;
          shellSelectionState.preview.clear();
          dragStart.reset();
          update();
        }
      };
      connect(closestShell, &QToolButton::toggled, this, reset);
      for (auto c : {dragRule, dragShape})
        connect(c, &QComboBox::currentIndexChanged, this, reset);
      w->addToolBar(Qt::TopToolBarArea, shellToolbar);
    }
    shellToolbar->show();
  }
  QList<int> shellHits(QPointF point) const {
    return shellSelectionState.hits(v->renderer_, size(), point,
                                    closestShell->isChecked());
  }
  bool validShellChoice() {
    auto &s = shellSelectionState;
    if (s.candidates.isEmpty())
      return false;
    if (s.cameraStamp == v->renderer_->GetActiveCamera()->GetMTime() &&
        s.viewport == size())
      return true;
    abortShellChoice();
    w->statusBar()->showMessage("视角已变化，请重新选择单元", 5000);
    return false;
  }
  void cycleShell(int delta) {
    auto &s = shellSelectionState;
    if (!validShellChoice())
      return;
    const int n = int(s.candidates.size());
    parentWidget()->setFocus(Qt::OtherFocusReason);
    s.index = (s.index + delta + n) % n;
    say(QString("候选 %1 / %2 · 单元 %3 · 中键确认")
            .arg(s.index + 1)
            .arg(n)
            .arg(s.candidates[s.index]));
    update();
  }
  bool abortShellChoice() {
    auto &s = shellSelectionState;
    if (!meshShell() ||
        (s.candidates.isEmpty() && s.polygon.isEmpty() && !dragStart))
      return false;
    s.candidates.clear();
    s.polygon.clear();
    dragStart.reset();
    shellPrompt(shellStep);
    return true;
  }
  void acceptShell(int id, Qt::KeyboardModifiers mods) {
    shellSelectionState.candidates.clear();
    if (shellStep == ShellStep::Reference) {
      if (id)
        referenceLabel = id;
    } else if (shellStep == ShellStep::Pick) {
      if (!id) {
        if (!(mods & (Qt::ShiftModifier | Qt::ControlModifier)))
          selected.clear();
      } else if (mods.testFlag(Qt::ControlModifier))
        selected.remove(id);
      else if (mods.testFlag(Qt::ShiftModifier))
        selected.insert(id);
      else if (pickMethod->currentIndex())
        selected = shellMesh.connected(id, angleLimit->value());
      else
        selected = {id};
    }
    shellPrompt(shellStep);
  }
  void confirmShellCandidate() {
    auto &s = shellSelectionState;
    if (validShellChoice())
      acceptShell(s.candidates[s.index], s.modifiers);
  }
  void selectShellArea(const QPainterPath &area, Qt::KeyboardModifiers keys) {
    if (area.simplified().isEmpty()) {
      say("拖选区域没有面积，请重新选择");
      return;
    }
    if (!(keys & (Qt::ShiftModifier | Qt::ControlModifier)))
      selected.clear();
    for (auto it = shellMesh.faces.cbegin(); it != shellMesh.faces.cend();
         ++it) {
      if (!ShellSelection::matches(area, shellOutline(it.key()),
                                   dragRule->currentIndex()))
        continue;
      if (keys.testFlag(Qt::ControlModifier))
        selected.remove(it.key());
      else
        selected.insert(it.key());
    }
    shellPrompt(ShellStep::Pick);
  }
  bool shellMouse(QMouseEvent *m) {
    auto &s = shellSelectionState;
    bool press = m->type() == QEvent::MouseButtonPress;
    if (!s.candidates.empty()) {
      if (press && m->button() == Qt::MiddleButton)
        confirmShellCandidate();
      else if (press && m->button() == Qt::RightButton) {
        auto menu = new QMenu(parentWidget());
        menu->setObjectName("shellCandidateMenu");
        menu->setAttribute(Qt::WA_DeleteOnClose);
        for (auto b : {previousHit, nextHit, acceptHit})
          menu->addAction(b->text(), b, &QPushButton::click);
        menu->popup(m->globalPosition().toPoint());
      }
      return true;
    }
    if (!s.polygon.isEmpty()) {
      if (press && m->button() == Qt::LeftButton && cursor != s.polygon.last())
        s.polygon << cursor;
      if (press && m->button() == Qt::MiddleButton) {
        safe([this] { completeSelection(); });
      }
      update();
      return true;
    }
    if (shellStep == ShellStep::Method ||
        (shellStep == ShellStep::Pick && directionSetMode))
      return false;
    if (press && m->button() == Qt::LeftButton) {
      parentWidget()->setFocus(Qt::OtherFocusReason);
      s.preview.clear();
      hover = 0;
      s.modifiers = m->modifiers();
    }
    if (m->type() == QEvent::MouseMove && !dragStart) {
      s.preview = shellHits(cursor);
      hover = 0;
      update();
      return true;
    }
    return false;
  }
  void shellPrompt(ShellStep step) {
    shellStep = step;
    const bool active = meshShell() && phase == Assign;
    const bool cycling = active && !shellSelectionState.candidates.isEmpty();
    const bool picking = active && !cycling && step == ShellStep::Pick;
    for (auto b : {previousHit, nextHit, acceptHit})
      b->setVisible(cycling);
    shellSelectionState.preview.clear();
    if (active)
      hover = 0;
    if (shellToolbar) {
      closestShell->setEnabled(
          active && !cycling &&
          (step == ShellStep::Reference || (picking && !directionSetMode)));
      dragRule->setEnabled(picking && !directionSetMode);
      dragShape->setEnabled(picking && !directionSetMode);
    }
    pickMethod->setVisible(picking && !directionSetMode);
    angleLimit->setVisible(picking && !directionSetMode &&
                           pickMethod->currentIndex());
    flipAll->setVisible(active && step == ShellStep::Method);
    selectNormal->setVisible(active && step == ShellStep::Method);
    confirmNormal->setVisible(active && !cycling &&
                              step == ShellStep::Reference);
    confirmNormal->setEnabled(referenceLabel > 0);
    if (!active)
      return;
    sets->setVisible(picking);
    done->setVisible(picking);
    if (cycling) {
      cycleShell(0);
      return;
    }
    if (picking) {
      QStringList ids;
      if (selected.size() <= 4) {
        auto values = selected.values();
        std::sort(values.begin(), values.end());
        for (auto id : values)
          ids << QString::number(id);
      }
      say(QString("选择要反向的%1 · 已选 %2%3 · 中键完成")
              .arg(shellMesh.surfaceLabel)
              .arg(selected.size())
              .arg(ids.isEmpty() ? QString() : " · 编号 " + ids.join("、")));
    } else if (step == ShellStep::Method)
      say(QString("已选 %1 个%2 · 选择反向方式")
              .arg(selected.size())
              .arg(shellMesh.surfaceLabel));
    else
      say(referenceLabel
              ? QString("参考单元 %1 · 确定后对齐").arg(referenceLabel)
              : QString("请选择参考单元，再单击确定"));
    update();
  }
  Row *shellMeshRow() const {
    return w->find_child_by_param(root("Mesh"), "path", file);
  }
  void showOrphanSides() {
    // Subdivision preserves the parent label for picking. Draw only real
    // element edges, never the internal edges of the display triangles.
    auto source = directionGrid->GetPoints();
    vtkNew<vtkCellArray> polys;
    vtkNew<vtkPoints> samples;
    samples->SetDataTypeToDouble();
    vtkNew<vtkGenericCell> basis;
    vtkNew<vtkIntArray> labels;
    labels->SetName("shellLabel");
    vtkNew<vtkPoints> points;
    points->SetDataTypeToDouble();
    vtkNew<vtkCellArray> lines;
    for (auto it = shellMesh.faces.cbegin(); it != shellMesh.faces.cend();
         ++it) {
      if (!shellMesh.curved) {
        labels->InsertNextValue(it.key());
        polys->InsertNextCell(it->nodes.size(), it->nodes.constData());
        continue;
      }
      it->tessellate(source, basis, samples,
                     [&](vtkIdType a, vtkIdType b, vtkIdType c) {
                       const vtkIdType ids[] = {a, b, c};
                       polys->InsertNextCell(3, ids);
                       labels->InsertNextValue(it.key());
                     });
      {
        std::array<vtkIdType, 33> ids;
        int count = 0;
        it->outline(source, [&](const gp_Pnt &p) {
          ids[count++] = points->InsertNextPoint(p.X(), p.Y(), p.Z());
        });
        ids[count++] = ids[0];
        lines->InsertNextCell(count, ids.data());
      }
    }
    vtkNew<vtkPolyData> surface;
    surface->SetPoints(shellMesh.curved ? samples.GetPointer() : source);
    surface->SetPolys(polys);
    surface->GetCellData()->AddArray(labels);
    shellSelectionState.setSurface(surface);
    vtkNew<vtkPolyDataMapper> mapper;
    mapper->SetInputData(surface);
    mapper->ScalarVisibilityOff();
    if (!shellMesh.solidCells.empty())
      mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-1., -2.);
    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->GetProperty()->LightingOff();
    actor->GetProperty()->SetColor(.68, .34, .14);
    actor->GetProperty()->SetEdgeVisibility(!shellMesh.curved);
    actor->GetProperty()->SetEdgeColor(.12, .12, .13);
    vtkNew<vtkProperty> backSide;
    backSide->DeepCopy(actor->GetProperty());
    backSide->SetColor(.63, .26, .83);
    actor->SetBackfaceProperty(backSide);
    clearDirectionActors();
    v->renderer_->AddActor(actor);
    directionActors << actor;
    if (shellMesh.curved) {
      vtkNew<vtkPolyData> boundary;
      boundary->SetPoints(points);
      boundary->SetLines(lines);
      vtkNew<vtkPolyDataMapper> edgeMapper;
      edgeMapper->SetInputData(boundary);
      edgeMapper->SetRelativeCoincidentTopologyLineOffsetParameters(-1., -1.);
      auto edges = vtkSmartPointer<vtkActor>::New();
      edges->SetMapper(edgeMapper);
      edges->GetProperty()->SetColor(.12, .12, .13);
      edges->PickableOff();
      v->renderer_->AddActor(edges);
      directionActors << edges;
    }
    if (!shellMesh.solidCells.empty()) {
      vtkNew<vtkIdList> ids;
      for (auto index : std::as_const(shellMesh.solidCells))
        ids->InsertNextId(index);
      vtkNew<vtkExtractCells> solids;
      solids->SetInputData(directionGrid);
      solids->SetCellList(ids);
      // Keep only the exterior and its creases. Showing all edges of
      // VTK's quadratic subdivision draws false diagonals across the solid.
      vtkNew<vtkDataSetSurfaceFilter> skin;
      skin->SetInputConnection(solids->GetOutputPort());
      skin->Update();
      shellSelectionState.setOccluder(skin->GetOutput());
      vtkNew<vtkFeatureEdges> creases;
      creases->SetInputConnection(skin->GetOutputPort());
      creases->ManifoldEdgesOff();
      creases->SetFeatureAngle(35);
      vtkNew<vtkPolyDataMapper> contours;
      contours->SetInputConnection(creases->GetOutputPort());
      contours->ScalarVisibilityOff();
      auto border = vtkSmartPointer<vtkActor>::New();
      border->SetMapper(contours);
      border->GetProperty()->SetColor(.20, .26, .30);
      border->PickableOff();
      v->renderer_->AddActor(border);
      directionActors << border;
      vtkNew<vtkPolyDataMapper> context;
      context->SetInputConnection(skin->GetOutputPort());
      context->ScalarVisibilityOff();
      auto volume = vtkSmartPointer<vtkActor>::New();
      volume->SetMapper(context);
      volume->GetProperty()->LightingOff();
      volume->GetProperty()->SetColor(.60, .68, .74);
      v->renderer_->AddActor(volume);
      directionActors << volume;
    }
    v->render_window_->Render();
  }
  void applyOrphanNormals(bool align) {
    auto row = shellMeshRow();
    require(meshShell() && part() && row && file == dataOf(part())["mesh"] &&
                directionRevision == w->model_session_.revision() &&
                v->mesh_grid_ == directionGrid &&
                dataOf(row)["inp_mesh_hash"] == shellMesh.digest &&
                w->mesh_snapshot_.mesh_sha256 == shellMesh.digest &&
                !w->active_ui_context_.mesh_running &&
                !w->active_ui_context_.job_running,
            "网格或模型已改变，请退出后重新选择");
    require(!align || shellMesh.faces.contains(referenceLabel),
            "请先选择参考单元");
    auto flip = selected;
    if (align) {
      const auto normal = shellMesh.faces.value(referenceLabel).normal;
      for (int id : selected) {
        double dot = shellMesh.faces.value(id).normal.Dot(normal);
        require(std::abs(dot) > 1e-12,
                "存在与参考法向垂直的单元，请另选参考或分批处理");
        if (dot > 0)
          flip.remove(id);
      }
    }
    if (!flip.isEmpty()) {
      const auto bytes = shellMesh.flipped(file, flip);
      const auto digest = OrphanShell::hash(bytes);
      const auto path =
          QFileInfo(file).dir().filePath("shell-" + digest + ".msh");
      const bool exists = QFileInfo::exists(path);
      if (!exists) {
        QFile output(path);
        require(output.open(QIODevice::NewOnly | QIODevice::WriteOnly),
                "无法保存壳网格");
        if (output.write(bytes) != bytes.size() || !output.flush()) {
          output.remove();
          throw std::runtime_error("壳网格保存失败");
        }
      }
      auto rollback = qScopeGuard([&] {
        if (!exists)
          QFile::remove(path);
      });
      QFile verify(path);
      require(verify.open(QIODevice::ReadOnly) && verify.readAll() == bytes,
              "壳网格回读不一致");
      verify.close();
      auto state = dataOf(part())["shell_normal_reversed"].toMap();
      for (int id : flip) {
        auto name = QString::number(id);
        if (state.value(name).toBool())
          state.remove(name);
        else
          state[name] = true;
      }
      auto change = w->apply_model_edits(
          {patch(part(), {{"mesh", path}, {"shell_normal_reversed", state}}),
           patch(row, {{"path", path}, {"inp_mesh_hash", digest}})},
          ModelSession::Draft);
      require(change.ok, change.error);
      rollback.dismiss();
      directionRevision = w->model_session_.revision();
      file = path;
      shellMesh.digest = digest;
      w->mesh_snapshot_.mesh_path = path;
      w->mesh_snapshot_.mesh_sha256 = digest;
      w->gmsh_panel_->set_mesh_output_path(path);
      w->gmsh_panel_->set_physical_group_manifest(
          w->mesh_snapshot_.to_variant_map());
      w->moose_panel_->set_mesh_path(path);
      w->push_context_to_moose_panel();
      for (int id : flip) {
        auto &face = shellMesh.faces[id];
        shell_connectivity::reverseWinding(face.nodes.begin(),
                                           face.nodes.size());
        face.normal.Reverse();
      }
      showOrphanSides();
    }
    featureMessage(QString("%1法向 · 选中 %2 · 反向 %3")
                       .arg(shellMesh.surfaceLabel)
                       .arg(selected.size())
                       .arg(flip.size()));
    selected.clear();
    referenceLabel = hover = 0;
    shellPrompt(ShellStep::Pick);
    if (directionSetMode)
      chooseSet();
  }
  QPolygonF shellOutline(int id) const {
    QPolygonF points;
    shellMesh.faces.value(id).outline(
        directionGrid->GetPoints(),
        [&](const gp_Pnt &point) { points << project(point); });
    return points;
  }
  void hideDirectionSource() {
    for (auto actor :
         {v->actor_, v->part_edges_, v->nodes_actor_, v->outline_actor_}) {
      if (actor) {
        hiddenActors.append({actor, actor->GetVisibility()});
        // A mesh refresh can turn the source actors back on during a
        // direction edit. Keep them out of the renderer until we exit.
        if (meshShell() && v->renderer_->HasViewProp(actor)) {
          detachedSources.append(actor);
          v->renderer_->RemoveActor(actor);
        }
        actor->VisibilityOff();
      }
    }
  }
  void clearDirectionActors() {
    for (const auto &actor : std::as_const(directionActors))
      v->renderer_->RemoveActor(actor);
    directionActors.clear();
  }
  // Use the CAD display tessellation, including interior trims. Reverse only
  // the selected shell triangles, never the CAD face used for machining.
  void shadeElementSides() {
    vtkNew<vtkCellArray> shells, solidsOnly;
    auto tags = directionGrid->GetCellData()->GetArray("entity_tag");
    const auto flipped = dataOf(part())["shell_normal_reversed"].toMap();
    vtkNew<vtkIdList> nodes;
    for (vtkIdType k = 0; k < directionGrid->GetNumberOfCells(); ++k) {
      if (directionGrid->GetCellType(k) != VTK_TRIANGLE)
        continue;
      const int i = shellFaceIndex.value(int(tags->GetTuple1(k)));
      directionGrid->GetCellPoints(k, nodes);
      vtkIdType ids[] = {nodes->GetId(0), nodes->GetId(1), nodes->GetId(2)};
      if (i) {
        const auto &name = groups.at(i - 1);
        if (flipped.value(name, flipped.value(pieces.parent.value(name))).toBool())
          std::swap(ids[1], ids[2]);
        shells->InsertNextCell(3, ids);
      } else {
        solidsOnly->InsertNextCell(3, ids);
      }
    }
    clearDirectionActors();
    auto add = [&](vtkCellArray *cells, bool shell) {
      if (!cells->GetNumberOfCells())
        return;
      vtkNew<vtkPolyData> surface;
      surface->SetPoints(directionGrid->GetPoints());
      surface->SetPolys(cells);
      vtkNew<vtkPolyDataMapper> mapper;
      mapper->SetInputData(surface);
      auto actor = vtkSmartPointer<vtkActor>::New();
      actor->SetMapper(mapper);
      actor->PickableOff();
      if (shell) {
        actor->GetProperty()->LightingOff();
        actor->GetProperty()->SetColor(.68, .34, .14);
        vtkNew<vtkProperty> back;
        back->LightingOff();
        back->SetColor(.63, .26, .83);
        actor->SetBackfaceProperty(back);
      } else
        actor->GetProperty()->SetColor(.72, .8, .88);
      v->renderer_->AddActor(actor);
      directionActors << actor;
    };
    add(solidsOnly, false);
    add(shells, true);
    v->render_window_->Render();
  }
  void paintElementDirections(QPainter &p) {
    if (meshShell()) {
      p.setPen(QPen(QColor("#ffaf18"), 3));
      for (int id : selected)
        p.drawPolygon(shellOutline(id));
      p.setPen(QPen(QColor("#00ffff"), 3));
      if (referenceLabel)
        p.drawPolygon(shellOutline(referenceLabel));
      if (hover && !selected.contains(hover))
        p.drawPolygon(shellOutline(hover));
      auto &s = shellSelectionState;
      for (int id : std::as_const(s.preview))
        p.drawPolygon(shellOutline(id));
      if (s.preview.size() > 1) {
        p.setPen(QPen(Qt::black, 5, Qt::SolidLine, Qt::RoundCap));
        for (int i = 0; i < 3; ++i)
          p.drawPoint(cursor + QPointF(12 + 6 * i, 6));
      }
      if (!s.candidates.isEmpty()) {
        p.setBrush(QColor(0, 230, 255, 55));
        p.drawPolygon(shellOutline(s.candidates[s.index]));
        p.setPen(Qt::white);
        p.drawText(QPoint(12, height() - 16),
                   QString("单元 %1").arg(s.candidates[s.index]));
      }
      if ((dragStart || !s.polygon.isEmpty()) && shellStep == ShellStep::Pick &&
          dragShape) {
        p.setPen(QPen(QColor("#0059ac"), 2, Qt::DashLine));
        p.setBrush(QColor(26, 121, 218, 45));
        p.drawPath(s.outline(dragShape->currentIndex(),
                             dragStart.value_or(cursor), cursor));
      }
      return;
    }
    for (int i = 1; i <= regions.Extent(); ++i) {
      const bool chosen = selected.contains(i);
      const QColor line = chosen ? QColor("#ffaf18") : QColor("#ffff96");
      if (elementDisplay == ElementDisplay::Shell) {
        if (chosen || hover == i) {
          p.setPen(QPen(line, 3));
          p.drawPath(outline(TopoDS::Face(regions(i))));
        }
        continue;
      }
      const auto edge = TopoDS::Edge(regions(i));
      if (chosen || hover == i) {
        p.setPen(QPen(line, 5));
        p.drawPolyline(projectedEdge(edge));
      }
      const bool axial = elementDisplay == ElementDisplay::Axial;
      const bool reverse = axial &&
          orientationValue("shell_normal_reversed", groups.at(i - 1)).toBool();
      gp_Pnt pt;
      auto t = tangent(i, pt);
      if (axial) {
        t = gp_Vec(-t.Y(), t.X(), 0);
        if (reverse)
          t.Reverse();
      }
      const auto a = project(pt);
      QLineF shaft(a, project(pt.Translated(t * (.08 * span))));
      p.setPen(QPen(QColor("#00ffff"), 2.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      if (shaft.length() < 1.) {
        p.drawEllipse(a, 5, 5);
        auto view = v->renderer_->GetActiveCamera()->GetDirectionOfProjection();
        if (t.Dot(gp_Vec(view[0], view[1], view[2])) < 0)
          p.drawPoint(a);
        else {
          p.drawLine(a - QPointF(3, 3), a + QPointF(3, 3));
          p.drawLine(a - QPointF(3, -3), a + QPointF(3, -3));
        }
        continue;
      }
      shaft.setLength(std::clamp(shaft.length(), 17., 44.));
      if (!axial)
        shaft.translate(a - shaft.center());
      p.drawLine(shaft);
      for (double d : {150., 210.})
        p.drawLine(shaft.p2(), shaft.p2() + QLineF::fromPolar(9., shaft.angle() + d).p2());
    }
    if (dragStart) {
      p.setPen(QPen(QColor("#fff59c"), 1.5, Qt::DashLine));
      p.drawRect(QRectF(*dragStart, cursor).normalized());
    }
  }
  void beginElementDirections(bool normals, bool edit) {
    if (orphan) {
      require(normals && shellMeshRow() &&
                  !dataOf(shellMeshRow())["inp_shell_types"].toString().isEmpty(),
              "请选择含壳或膜单元的独立网格");
      OrphanShell model;
      model.load(v->mesh_grid_, dataOf(shellMeshRow()));
      shellMesh = std::move(model);
      if (shellMesh.curved || !shellMesh.solidCells.empty()) {
        priorOffsetMode = vtkMapper::GetResolveCoincidentTopology();
        vtkMapper::SetResolveCoincidentTopologyToPolygonOffset();
      }
      directionGrid = v->mesh_grid_;
      directionRevision = w->model_session_.revision();
      elementDisplay = ElementDisplay::Shell;
      hideDirectionSource();
      showOrphanSides();
      if (edit)
        prepareShellTools();
      phaseTo(edit ? Assign : Inspect,
              edit ? "选择要反向的" + shellMesh.surfaceLabel + " · 中键完成"
                   : shellMesh.surfaceLabel +
                         "法向 · 棕色为正面，紫色为背面 · Esc 退出");
      parentWidget()->setFocus(Qt::OtherFocusReason);
      return;
    }
    if (mixed())
      selectDimension(2);
    const bool axial = regionDim == 1 && dataOf(part())["modeling_space"] == "Axisymmetric";
    require(normals ? (regionDim == 2 || axial) : (regionDim == 1 && !axial),
            normals ? "请选择壳部件或轴对称线部件" : "请选择梁或桁架线部件");
    require(!groups.isEmpty() && regions.Extent() == groups.size(), "请先恢复区域");
    if (v->current_file() != dataOf(part())["mesh"].toString()) {
      const auto dim = regionDim;
      if (!load(true, part()))
        return;
      selectDimension(dim);
    }
    const auto rev = w->model_session_.revision();
    if (regionDim == 2) {
      CaeGeometry display;
      CaeProgress progress;
      const auto path = file;
      const auto id = owner;
      if (!progress.run(w, "壳单元法向", part()->text(0),
                        [&] { display.read(path, progress, true); })) {
        say(progress.stop ? QString("已取消") : progress.error);
        return;
      }
      require(part() && owner == id && file == path && rev == w->model_session_.revision(),
              "模型已改变，请重新查询");
      TopTools_IndexedMapOfShape faces;
      TopExp::MapShapes(shape, TopAbs_FACE, faces);
      require(display.faces == faces.Extent(), "面编号已变化，请重新载入");
      shellFaceIndex.fill(0, display.faces + 1);
      for (int i = 1; i <= regions.Extent(); ++i) {
        const auto at = faces.FindIndex(regions(i));
        require(at > 0, "无法定位壳面");
        shellFaceIndex[at] = i;
      }
      directionGrid = display.grid;
      elementDisplay = ElementDisplay::Shell;
      hideDirectionSource();
      shadeElementSides();
    } else
      elementDisplay = axial ? ElementDisplay::Axial : ElementDisplay::Beam;
    directionRevision = rev;
    phaseTo(edit ? Assign : Inspect,
            edit ? "选择要反向的区域 · 中键反向 · 无选择时中键结束"
                 : (regionDim == 2 ? "壳单元法向 · 棕色为正面，紫色为背面 · Esc 退出"
                                   : axial ? "青色箭头表示轴对称壳法向 · Esc 退出"
                                           : "青色箭头表示梁单元切向 · Esc 退出"));
    parentWidget()->setFocus(Qt::OtherFocusReason);
  }
  void reverseElements() {
    require(part() && dataOf(part())["brep"] == file &&
                directionRevision == w->model_session_.revision(),
            "模型已改变，请退出后重新选择");
    const bool beam = elementDisplay == ElementDisplay::Beam;
    const QString field = beam ? "beam_tangent_reversed" : "shell_normal_reversed";
    auto state = dataOf(part())[field].toMap();
    QStringList flipped;
    for (int i = 1; i <= groups.size(); ++i) {
      if (!selected.contains(i))
        continue;
      const auto &name = groups.at(i - 1);
      const bool parent = state.value(pieces.parent.value(name)).toBool();
      if (state.value(name, parent).toBool() == parent)
        state[name] = !parent;
      else
        state.remove(name);
      flipped << name;
    }
    require(!flipped.isEmpty(), "请选择有效区域");
    auto result = w->apply_model_edits({patch(part(), {{field, state}})}, ModelSession::Draft);
    require(result.ok, result.error);
    directionRevision = w->model_session_.revision();
    selected.clear();
    siteCache.clear();
    dismiss();
    if (elementDisplay == ElementDisplay::Shell)
      shadeElementSides();
    featureMessage((beam ? QString("反转单元切向 · ") : QString("反转单元法向 · ")) +
                   flipped.join(", "));
    phaseTo(Assign, "继续选择要反向的区域 · 无选择时中键或“完成”结束");
    if (directionSetMode)
      chooseSet();
  }
  void propertyQueryDialog() {
    auto layout = form("查询");
    auto list = new QListWidget;
    auto general = new QListWidget;
    general->setObjectName("generalDirections");
    general->addItems({"壳单元法向", "梁单元切向"});
    general->setFixedHeight(general->sizeHintForRow(0) * general->count() +
                            2 * general->frameWidth());
    layout->addRow("常规查询", general);
    auto show = [this, general](QListWidgetItem *row) {
      if (general->isVisible())
        safe([&] { start(general->row(row) ? "queryTangents" : "queryNormals"); });
    };
    connect(general, &QListWidget::itemClicked, this, show);
    connect(general, &QListWidget::itemActivated, this, show);
    list->setObjectName("propertyQueries");
    list->addItems({"截面指派", "材料方向", "梁方向", "缺失截面的区域"});
    list->setFixedHeight(list->sizeHintForRow(0) * list->count() + 2 * list->frameWidth());
    layout->addRow("属性模块查询", list);
    layout->setRowVisible(list, w->module_tabs_->currentIndex() == 2);
    auto close = new QPushButton("关闭");
    close->setObjectName("propertyQueryClose");
    layout->addRow(close);
    connect(close, &QPushButton::clicked, this, [this] { cancel(); });
    auto run = [this, list](QListWidgetItem *item) {
      if (!list->isVisible())
        return;
      const auto command = QStringList{"querySections", "queryMaterials", "queryBeams", "queryMissing"}
                               .at(list->row(item));
      safe([&] { start(command); });
    };
    connect(list, &QListWidget::itemClicked, this, run);
    connect(list, &QListWidget::itemActivated, this, run);
    showForm();
  }

  QString beamReport(int i, Row *section, const QString &group) const {
    if (!section)
      return "截面引用已失效";
    if (category(section) == 3)
      return section->text(0) + " · 桁架，仅有杆轴";
    if (category(section) != 2)
      return "未指派梁截面";
    const auto axis = orientationValue("beam_axes", group);
    if (axis.toList().size() != 3)
      return section->text(0) + " · 未指派梁方向";
    auto label = [](const gp_Vec &v) {
      return QString("(%1, %2, %3)").arg(v.X(), 0, 'f', 4)
          .arg(v.Y(), 0, 'f', 4).arg(v.Z(), 0, 'f', 4);
    };
    try {
      gp_Pnt point;
      const auto t = tangent(i, point);
      const auto n1 = localAxis(t, dataOf(section), axis);
      return section->text(0) + " · 近似 n₁ " + label(gp_Vec(coords(axis))) +
             " · 参数中点 n₁ " + label(n1) + " · n₂ " + label(t.Crossed(n1));
    } catch (const Standard_Failure &) {
      return section->text(0) + " · 无法计算切向，请检查边";
    } catch (const std::exception &e) {
      return section->text(0) + " · " + QString::fromUtf8(e.what());
    }
  }
  void queryReport() {
    const bool directions = propertyQuery == PropertyQuery::Materials;
    const bool beams = propertyQuery == PropertyQuery::Beams;
    const QString title = beams ? "梁方向" : directions ? "材料方向" : "截面指派";
    const auto list = records();
    QStringList lines;
    for (int i = 1; i <= groups.size(); ++i) {
      const auto &group = groups[i - 1];
      const auto sections = assignments(group);
      QString value =
          sections.empty() ? QString("未指派截面") : sections.join(" → ");
      if (beams && !sections.empty()) {
        const auto ids = active(list, group);
        value = beamReport(i, resolve(list.at(ids.last()).toMap()), group);
      } else if (directions && !sections.empty() && regionDim == 3) {
        const auto saved = dataOf(part())["solid_orientations"].toMap();
        try {
          if (saved.contains(group)) {
            const auto frame = solidFrame(part(), saved.value(group).toMap());
            value = frame.description(frame.varying() ? solidPoints(i) : QList<gp_Pnt>{});
          } else
            value = "未指派材料方向";
        } catch (const std::exception &error) {
          value = QString::fromUtf8(error.what());
        }
      } else if (directions && !sections.empty()) {
        const auto axis = orientationValue("material_axes", group);
        if (!axis.isValid()) {
          value = "未指派材料方向";
        } else {
          const auto linked =
              orientationValue("material_frames", group).toString();
          int a = orientationValue("material_normal_axes", group).toInt();
          value = !a ? "VECTOR" : linked.isEmpty() ? "GLOBAL" : "SYSTEM";
          const auto datum = orientationValue("material_datums", group).toString();
          if (!datum.isEmpty()) {
            try {
              auto field = datumFrame(part(), datum, a, 0);
              value = field.name + " · " + field.system;
            } catch (const std::exception &error) {
              value = QString::fromUtf8(error.what());
            }
          } else if (!linked.isEmpty()) {
            auto source =
                shellFrameSource(pieces.parent.value(group, group), part());
            value += source && keyOf(source) == linked ? " · " + source->text(0)
                                                       : " · 引用已失效";
          }
          if (a)
            value += QString(" · 法向轴 %1").arg(a);
          value += QString(" · %1°").arg(
              orientationValue("material_angles", group).toDouble());
          if (selected.contains(i)) {
            try {
              const auto frame = savedMaterialFrame(i, group, axis);
              if (frame.varying() && !poles(i, frame).isEmpty())
                value += " · " + poleSummary(poles(i, frame));
              auto samples = sampleDirections(sites(i, frame.varying()), frame);
              auto first = samples.at(0).toObject()["direction_1"].toArray();
              value += QString(" · %1 点 · 参考点方向 1 (%2, %3, %4)")
                           .arg(samples.size())
                           .arg(first[0].toDouble(), 0, 'f', 4)
                           .arg(first[1].toDouble(), 0, 'f', 4)
                           .arg(first[2].toDouble(), 0, 'f', 4);
            } catch (const std::exception &error) {
              value = QString::fromUtf8(error.what());
            }
          }
        }
      }
      lines << (selected.contains(i) ? "▶ " : "  ") + group + " · " + value;
    }
    featureMessage(QString("%1 · %2 · 已选 %3 个区域\n")
                       .arg(title, part()->text(0))
                       .arg(selected.size()) +
                   lines.join("\n"));
    dismiss();
    phaseTo(Inspect, title + " · 查看消息区，按 Esc 退出查询");
  }

  static void checkDatumUnchanged(const SpatialFrame &frame, const SpatialFrame &current) {
    require(frame.system == current.system && frame.origin.Distance(current.origin) < 1e-9,
            "坐标系已改变，请重新核对");
    for (int i = 1; i <= 3; ++i)
      require((frame.basis.direction(i) - current.basis.direction(i)).Magnitude() < 1e-9,
              "坐标系已改变，请重新核对");
  }
  void addPartDatums(QComboBox *csys) {
    for (auto row : rows(root("Datums"))) {
      auto d = dataOf(row);
      if (d["type"] == "Csys" && d["owner_id"] == owner) {
        const auto system = d.value("coordinate_system", "RECTANGULAR").toString();
        const auto suffix = system == "CYLINDRICAL" ? " · 柱面"
                            : system == "SPHERICAL" ? " · 球面" : "";
        csys->addItem(row->text(0) + suffix, keyOf(row));
      }
    }
  }
  void solidDirectionDialog() {
    const auto list = records();
    const auto file = dataOf(part())["brep"];
    QStringList targets;
    for (int i : selected) {
      auto g = groups.at(i - 1);
      const auto ids = active(list, g);
      require(!ids.empty() && category(resolve(list[ids.last()].toMap())) == 0,
              "请先指派实体截面");
      targets << g;
    }
    phaseTo(Inspect, "选择坐标系与附加旋转，核对实体材料三轴");
    auto l = form("指派材料方向");
    auto csys = new QComboBox;
    csys->setObjectName("materialCsys");
    csys->addItem("全局（部件）", QString());
    addPartDatums(csys);
    l->addRow("参考坐标系", csys);
    auto buttons = new QHBoxLayout;
    QList<QRadioButton *> axes;
    for (int a = 1; a <= 3; ++a) {
      auto radio = new QRadioButton(QString("轴 %1").arg(a));
      radio->setObjectName("solidAxis" + QString::number(a));
      buttons->addWidget(radio);
      axes << radio;
    }
    axes.last()->setChecked(true);
    l->addRow("附加旋转轴", buttons);
    auto rotation = new QDoubleSpinBox;
    rotation->setObjectName("materialAngle");
    rotation->setRange(-360., 360.);
    rotation->setDecimals(6);
    rotation->setSuffix("°");
    l->addRow("角度", rotation);
    accept(l, "directionOk", [=] {
      const int axis = axes[0]->isChecked() ? 1 : axes[1]->isChecked() ? 2 : 3;
      const QVariantMap spec{{"datum_id", csys->currentData().toString()},
                             {"rotation_axis", axis},
                             {"angle", rotation->value()}};
      auto frame = solidFrame(part(), spec);
      QStringList summary;
      if (frame.varying()) {
        for (const auto &g : targets) {
          const auto samples = solidPoints(groups.indexOf(g) + 1);
          require(std::any_of(samples.cbegin(), samples.cend(),
                              [&](const gp_Pnt &pt) { return frame.at(pt).has_value(); }),
                  g + " 未找到可定向的内部采样点，请检查极轴或细小区域");
          summary << g + " · " + frame.description(samples);
        }
      } else
        summary << frame.description({});
      for (auto g : targets)
        previewAxes[g] = spec;
      update();
      auto confirm = form("确认材料方向");
      auto label = new QLabel(summary.first());
      label->setTextFormat(Qt::PlainText);
      if (summary.size() > 1) {
        auto regions = new QComboBox;
        regions->addItems(targets);
        confirm->addRow("区域", regions);
        connect(regions, &QComboBox::currentIndexChanged, label,
                [=](int index) { label->setText(summary.value(index)); });
      }
      label->setObjectName("materialProjection");
      label->setWordWrap(true);
      label->setMinimumWidth(285);
      confirm->addRow(label);
      accept(confirm, "directionConfirm", [=] {
        require(part() && records() == list && dataOf(part())["brep"] == file,
                "部件或截面已改变");
        const auto current = solidFrame(part(), spec);
        checkDatumUnchanged(frame, current);
        auto saved = dataOf(part())["solid_orientations"].toMap();
        for (auto g : targets)
          saved[g] = spec;
        saveEdits({patch(part(), {{"solid_orientations", saved}})});
      }, "确定");
    }, "继续…");
  }

  void directionDialog() {
    auto list = records();
    for (int i : selected) {
      auto ids = active(list, groups[i - 1]);
      auto k = ids.isEmpty() ? -1 : category(resolve(list[ids.last()].toMap()));
      require(regionDim == 2 ? (k == 1 || k == 4) : k == 2,
              regionDim == 2 ? "请先指派壳或膜截面"
                             : "请先指派梁截面。桁架方向沿杆轴，无需截面方向");
    }
    bool plane = regionDim == 2;
    phaseTo(Inspect, plane ? "选择参考坐标系及法向，核对面内材料轴"
                           : "输入近似 n₁ 方向并确认局部轴");
    auto l = form(plane ? "指派材料方向" : "指派梁截面方向");
    QComboBox *csys = nullptr;
    QString sourceId;
    gp_Trsf toPart;
    if (plane) {
      csys = new QComboBox;
      csys->setObjectName("materialCsys");
      csys->addItem("全局（部件）");
      QSet<QString> owners;
      for (int i : selected) {
        const auto g = groups[i - 1];
        owners.insert(pieces.parent.value(g, g));
      }
      if (auto source = owners.size() == 1 ? shellFrameSource(*owners.begin(), part()) : nullptr) {
        sourceId = keyOf(source);
        toPart = sketchBasis(source);
        csys->addItem(source->text(0) + " · 草图坐标系", sourceId);
      }
      addPartDatums(csys);
      l->addRow("参考坐标系", csys);
    }
    QComboBox *definition = nullptr;
    QList<QRadioButton *> normalButtons;
    QHBoxLayout *normalRow = nullptr;
    if (plane) {
      definition = new QComboBox;
      definition->setObjectName("materialDefinition");
      definition->addItems({"坐标系轴", "指定参考向量"});
      l->addRow("定义方式", definition);
      normalRow = new QHBoxLayout;
      for (int a = 1; a <= 3; ++a) {
        auto radio = new QRadioButton(QString("轴 %1").arg(a));
        radio->setObjectName("materialNormal" + QString::number(a));
        radio->setToolTip(QString("绕轴 %1 旋转，再投影轴 %2 得到材料 1 方向")
                              .arg(a)
                              .arg(a % 3 + 1));
        normalRow->addWidget(radio);
        normalButtons << radio;
      }
      normalButtons.last()->setChecked(true);
      l->addRow("法向方向", normalRow);
    }
    auto input = field(l, plane ? "参考向量" : "近似 n₁ 方向", "beamDirection",
                       plane ? "1, 0, 0" : "0, 0, -1");
    QDoubleSpinBox *angle = nullptr;
    if (plane) {
      angle = new QDoubleSpinBox;
      angle->setObjectName("materialAngle");
      angle->setRange(-360, 360);
      angle->setDecimals(3);
      angle->setSuffix("°");
      if (selected.size() == 1) {
        auto g = groups[*selected.begin() - 1];
        angle->setValue(orientationValue("material_angles", g).toDouble());
        auto saved = orientationValue("material_axes", g).toList();
        if (saved.size() == 3) {
          const int number =
              orientationValue("material_normal_axes", g).toInt();
          if (number >= 1 && number <= 3)
            normalButtons[number - 1]->setChecked(true);
          else
            definition->setCurrentIndex(1);
          const auto linked = orientationValue("material_frames", g).toString();
          const auto datum = orientationValue("material_datums", g).toString();
          if (!datum.isEmpty()) {
            if (csys->findData(datum) < 0)
              csys->addItem("引用已失效，请重新选择", datum);
            csys->setCurrentIndex(csys->findData(datum));
          } else if (!linked.isEmpty() && linked == sourceId) {
            csys->setCurrentIndex(1);
            saved = xyz(gp_Vec(coords(saved)).Transformed(toPart.Inverted()));
          }
          input->setText(QString("%1, %2, %3")
                             .arg(saved[0].toString(), saved[1].toString(),
                                  saved[2].toString()));
        }
      }
      l->addRow("附加旋转", angle);
      auto showMode = [=](int mode) {
        l->setRowVisible(input, mode == 1);
        l->setRowVisible(normalRow, mode == 0);
      };
      connect(definition, &QComboBox::currentIndexChanged, definition,
              showMode);
      auto syncMode = [=] {
        const auto id = csys->currentData().toString();
        const bool datum = !id.isEmpty() && id != sourceId;
        if (datum)
          definition->setCurrentIndex(0);
        definition->setEnabled(!datum);
      };
      connect(csys, &QComboBox::currentIndexChanged, csys, syncMode);
      syncMode();
      showMode(definition->currentIndex());
    }
    accept(
        l, "directionOk",
        [=] {
          int number = 0;
          if (plane && definition->currentIndex() == 0)
            for (int k = 0; k < normalButtons.size(); ++k)
              if (normalButtons[k]->isChecked())
                number = k + 1;
          require(!plane || definition->currentIndex() != 0 || number,
                  "请选择法向轴");
          const auto id = csys ? csys->currentData().toString() : QString();
          const auto frameId = id == sourceId ? id : QString();
          const auto datumId = id != sourceId ? id : QString();
          std::optional<SpatialFrame> spatial;
          if (!datumId.isEmpty())
            spatial = datumFrame(part(), datumId, number, angle->value());
          const auto basis = frameId.isEmpty() ? gp_Trsf() : toPart;
          gp_Vec n;
          if (number) {
            n = spatial ? spatial->basis.reference()
                        : coordinateFrame(basis, number).reference();
          } else {
            auto values = tokens(input->text().replace(',', ' '));
            require(values.size() == 3, "请输入三个分量");
            QVariantList components;
            for (const auto &value : values) {
              bool ok;
              double d = value.toDouble(&ok);
              require(ok && std::isfinite(d), "方向分量无效");
              components << d;
            }
            n = gp_Vec(coords(components));
            require(n.Magnitude() > 1e-9, "方向不能为零");
            n.Normalize();
            n.Transform(basis);
          }
          QVariantMap axes, angles, preview;
          QMap<QString, SpatialFrame> fields;
          QList<PoleContact> contacts;
          QString sample;
          for (int i : selected) {
            auto ref = n;
            if (plane) {
              angles[groups[i - 1]] = angle->value();
              const auto &points = sites(i, spatial && spatial->varying());
              const auto site = spatial ? referenceSite(points, *spatial) : points.first();
              auto frame = spatial ? spatial->at(site.point).value()
                           : number ? coordinateFrame(basis, number) : materialFrame(i, n);
              const auto normal = site.normal;
              const auto field = spatial.value_or(SpatialFrame{frame, angle->value(), {}});
              if (number)
                checkNormal(field, site);
              checkShellField(i, field);
              if (field.varying())
                contacts.append(poles(i, field));
              fields.insert(groups[i - 1], field);
              ref = frame.rotated(angle->value());
              if (number && selected.size() == 1) {
                const auto axis = frame.projected(normal, angle->value());
                auto label = [](const gp_Vec &v) {
                  return QString("(%1, %2, %3)")
                      .arg(v.X(), 0, 'f', 4)
                      .arg(v.Y(), 0, 'f', 4)
                      .arg(v.Z(), 0, 'f', 4);
                };
                sample = QString(curvedSurface(i) ? "曲面参考点 · 部件坐标" : "面内参考点 · 部件坐标") + "\n1  " + label(axis) + "\n2  " +
                         label(normal.Crossed(axis));
              }
            }
            if (!plane)
              checkAxes(i, ref);
            axes[groups[i - 1]] = xyz(n);
            preview[groups[i - 1]] = xyz(ref);
          }
          previewAxes = preview;
          previewShellFrames = fields;
          update();
          auto confirm = form(plane ? "确认材料方向" : "确认梁截面方向");
          confirm->addRow(new QLabel("请核对局部 1、2 轴方向"));
          if (!contacts.isEmpty()) {
            auto warning = new QLabel(poleSummary(contacts) + "\n标记处方向无法确定，请复核基准或网格。");
            warning->setObjectName("materialPoleWarning");
            warning->setWordWrap(true);
            warning->setMinimumWidth(248);
            confirm->addRow(warning);
          }
          if (!sample.isEmpty()) {
            auto label = new QLabel(sample);
            label->setObjectName("materialProjection");
            confirm->addRow(label);
          }
          accept(
              confirm, "directionConfirm",
              [=] {
                require(part() && records() == list &&
                            dataOf(part())["brep"] == file,
                        "部件或截面已改变");
                if (spatial)
                  checkDatumUnchanged(*spatial, datumFrame(part(), datumId, number, spatial->angle));
                QString field = plane ? "material_axes" : "beam_axes";
                auto saved = dataOf(part())[field].toMap();
                saved.insert(axes);
                QVariantMap updates{{field, saved}};
                if (plane) {
                  auto turns = dataOf(part())["material_angles"].toMap();
                  turns.insert(angles);
                  updates["material_angles"] = turns;
                  auto normals = dataOf(part())["material_normal_axes"].toMap();
                  if (number || !normals.isEmpty()) {
                    for (auto it = axes.cbegin(); it != axes.cend(); ++it) {
                      if (number)
                        normals[it.key()] = number;
                      else if (pieces.parent.value(it.key()) != it.key() &&
                               normals.contains(pieces.parent.value(it.key())))
                        normals[it.key()] = 0;
                      else
                        normals.remove(it.key());
                    }
                    updates["material_normal_axes"] = normals;
                  }
                  auto bind = [&](const QString &key, const QString &link) {
                    auto links = dataOf(part())[key].toMap();
                    if (links.isEmpty() && link.isEmpty())
                      return;
                    for (auto it = axes.cbegin(); it != axes.cend(); ++it) {
                      const auto parent = pieces.parent.value(it.key());
                      if (link.isEmpty() && (parent == it.key() || !links.contains(parent)))
                        links.remove(it.key());
                      else
                        links[it.key()] = link;
                    }
                    updates[key] = links;
                  };
                  bind("material_frames", frameId);
                  bind("material_datums", datumId);
                }
                saveEdits({patch(part(), updates)});
              },
              "确定");
        },
        "继续…");
  }
  gp_Vec localAxis(const gp_Vec &t, const QVariantMap &section,
                   const QVariant &value) const {
    auto n = gp_Vec(coords(value));
    auto axis = n - t * n.Dot(t);
    require(axis.Magnitude() > 1e-7, "局部方向与当前几何不兼容，请重新指派");
    auto angle = section["dimensions"].toStringList().value(4).toDouble();
    return axis.Normalized().Rotated(gp_Ax1(gp_Pnt(), gp_Dir(t)),
                                     angle * std::acos(-1.) / 180.);
  }
  void drawAxes(QPainter &p, int i, OrientationOverlay *overlay = nullptr) {
    if (propertyQuery != PropertyQuery::Inactive &&
        (propertyQuery == PropertyQuery::Sections || !selected.contains(i)))
      return;
    auto g = groups.value(i - 1);
    auto list = records();
    auto ids = active(list, g);
    if (ids.empty())
      return;
    auto r = resolve(list[ids.last()].toMap());
    const int k = category(r);
    if (k < 0 || dimension(k) != regionDim)
      return;
    auto value = previewAxes.value(
        g, regionDim == 3 ? dataOf(part())["solid_orientations"].toMap().value(g)
                          : orientationValue(regionDim == 2 ? "material_axes" : "beam_axes", g));
    if (regionDim == 3 ? !value.isValid() : k != 3 && value.toList().size() != 3)
      return;
    try {
      std::optional<SpatialFrame> shell;
      if (regionDim == 2) {
        if (previewShellFrames.contains(g))
          shell = previewShellFrames.value(g);
        else if (!previewAxes.contains(g))
          shell = savedMaterialFrame(i, g, value);
      }
      bool curved = (regionDim == 2 && curvedSurface(i)) ||
                    (regionDim == 1 &&
                     BRepAdaptor_Curve(TopoDS::Edge(regions(i))).GetType() !=
                         GeomAbs_Line);
      QList<SurfaceSite> locations;
      std::optional<SpatialFrame> solid;
      if (regionDim == 3) {
        solid = solidFrame(part(), value.toMap());
        if (solid->varying()) {
          curved = true;
          for (const auto &pt : solidPoints(i))
            locations.append({pt, gp_Vec()});
        } else
          locations.append({center(solids(i)), gp_Vec()});
      } else if (regionDim == 2) {
        curved |= shell && shell->varying();
        locations = sites(i, shell && shell->varying());
      } else {
        const auto fractions =
            curved ? QList<double>{.08, .29, .50, .71, .92} : QList<double>{.5};
        for (double f : fractions) {
          gp_Pnt point;
          auto direction = tangent(i, point, f);
          locations.append({point, direction});
        }
      }
      if (overlay && shell && shell->varying()) {
        for (const auto &hit : poles(i, *shell)) {
          const QLineF line(project(hit.start), project(hit.end));
          overlay->marks.append(line);
          const auto anchor = line.center().toPoint();
          overlay->used += QRect(anchor - QPoint(9, 9), QSize(19, 19));
          overlay->labels.append({anchor, hit.segment() ? "极轴重合" : "极轴",
                                  QColor("#ffdb9e")});
        }
      }
      bool primary = true;
      for (const auto &location : locations) {
        const auto &pt = location.point;
        const auto &t = location.normal;
        bool firstArrow = true;
        auto draw = [&](gp_Vec dir, QString text, QColor color) {
          auto a = project(pt),
               b = project(pt.Translated(dir * (span * (curved ? .09 : .15))));
          p.setPen(QPen(color, 2));
          p.drawLine(a, b);
          QLineF shaft(a, b);
          if (shaft.length() < 3)
            p.drawEllipse(a, 4, 4);
          else {
            QLineF tip(b, a);
            tip.setLength(std::min(6., shaft.length() * .35));
            for (double offset : {-25., 25.}) {
              tip.setAngle(shaft.angle() + 180. + offset);
              p.drawLine(tip);
            }
          }
          if (overlay) {
            if (firstArrow) {
              overlay->sites.append(AxisSite{primary, {}});
              firstArrow = false;
            }
            overlay->sites.last().labels.append({shaft, text, color});
            overlay->used += QRect(a.toPoint(), b.toPoint()).normalized().adjusted(-3, -3, 3, 3);
          } else {
            p.drawText(b + QPointF(4, -2), text);
          }
        };
        if (regionDim == 3) {
          auto local = solid->at(pt);
          if (!local) {
            auto at = project(pt);
            p.setPen(QPen(QColor("#be3408"), 2));
            p.drawLine(at - QPointF(5, 5), at + QPointF(5, 5));
            p.drawLine(at - QPointF(5, -5), at + QPointF(5, -5));
            p.drawText(at + QPointF(8, -6), "极轴");
            continue;
          }
          draw(local->turned(1, solid->angle), "1", QColor("#ff6347"));
          draw(local->turned(2, solid->angle), "2", QColor("#7cfc64"));
          draw(local->turned(3, solid->angle), "3", QColor("#46c6ff"));
          continue;
        }
        if (k == 3) {
          draw(t, "t", QColor("#ffc357"));
          primary = false;
          continue;
        }
        if (regionDim == 2) {
          auto local = shell ? shell->at(pt) : std::optional<MaterialFrame>{};
          if (shell && !local)
            continue;
          auto first = local ? local->projected(t, shell->angle)
                             : vectorFrame(t, gp_Vec(coords(value)), false).first;
          if (overlay) {
            // Keep the first sample on every face. Avoid adding extra
            // samples on top of another face in a dense projection.
            const auto at = project(pt).toPoint();
            if (!primary && overlay->samples.contains(at))
              continue;
            overlay->samples += QRect(at - QPoint(44, 44), QSize(89, 89));
          }
          draw(first, "1", QColor("#ff6347"));
          draw(t.Crossed(first), "2", QColor("#7cfc64"));
          draw(t, "3", QColor("#46c6ff"));
          primary = false;
          continue;
        }
        auto axis = localAxis(t, dataOf(r), value);
        draw(axis, "n1", QColor("#ff6347"));
        draw(t.Crossed(axis), "n2", QColor("#7cfc64"));
        primary = false;
      }
    } catch (const Standard_Failure &) {
      // Degenerate edges cannot supply a tangent for the preview.
    } catch (const std::exception
                 &) { /* Invalid directions are reported by the editor. */
    }
  }
  QString materialKeywords(QString name, QVariantMap m) {
    auto props = m["cae_behavior"].toMap();
    int k = props["kind"].toInt();
    QStringList lines{"*MATERIAL, NAME=" + name};
    if (m["type"] == "ComputeElasticityTensor") {
      auto c = tokens(m["C_ijkl"].toString());
      require(c.size() == 9 && m["fill_method"] == "symmetric9",
              "请使用正交各向异性刚度");
      lines << "*ELASTIC, TYPE=ORTHOTROPIC"
            << QStringList{c[0], c[1], c[3], c[2], c[4], c[5], c[8], c[7]}.join(
                   ", ")
            << c[6];
    } else if (k == 0 || k == 2) {
      require(m["type"] == "ComputeIsotropicElasticityTensor" || k == 2,
              "该材料请在 MOOSE 输入中检查");
      lines << "*ELASTIC"
            << m["youngs_modulus"].toString() + ", " +
                   m["poissons_ratio"].toString();
    }
    if (k == 2) {
      auto cards = PlasticKeywords::display(props);
      require(!cards.empty(), "请检查塑性数据与子选项");
      lines << cards;
    } else if (k >= 3 && k <= 5)
      lines << QStringList{"*HYPERELASTIC, NEO HOOKE", "*HYPERFOAM, N=1",
                           "*ELASTIC, TYPE=ANISOTROPIC"}[k - 3]
            << props["data"].toString();
    for (auto key : QStringList{"density", "expansion", "conductivity", "heat"})
      if (props.contains(key))
        lines << (key == "heat" ? "*SPECIFIC HEAT" : "*" + key.toUpper())
              << props[key].toString();
    return lines.join("\n");
  }
  QString keywords() {
    auto list = records();
    const auto all = propertyGroups();
    for (auto entry : list) {
      auto a = entry.toMap();
      require(a["suppressed"].toBool() || all.contains(a["region"].toString()),
              "存在过期指派，请先在管理器中修复");
    }
    QStringList definitions, sections, seen;
    QMap<int, double> nodal;
    element_thickness::Fields elementFields;
    shell_plies::Frames plyFrames;
    QSet<QString> generatedFrames;
    int index = 0;
    for (const auto &g : all) {
      selectDimension(groupDim(g));
      int i = mixed() && regionDim == 2 ? index - solids.Extent() : index;
      ++index;
      auto ids = active(list, g);
      if (ids.isEmpty()) {
        sections << "** 未指派 " + g;
        continue;
      }
      auto r = resolve(list[ids.last()].toMap());
      require(r && dimension(category(r)) == regionDim,
              "截面引用失效，请检查管理器");
      auto d = dataOf(r);
      auto name = d["material"].toString();
      auto mat = byName("Materials", name);
      require(hasMaterials(r), "材料失效，请先修复");
      auto m = dataOf(mat);
      if (ids.size() > 1)
        sections << "** 重叠 · 仅显示生效项";
      sections << "** " + r->text(0);
      if (category(r) == 2) {
        auto dims = d["dimensions"].toStringList();
        require(dims.size() == 5 &&
                    m["type"] == "ComputeIsotropicElasticityTensor" &&
                    m["cae_behavior"].toMap().isEmpty(),
                "一般梁截面需要有效轮廓与各向同性弹性材料");
        auto value = dataOf(part())["beam_axes"].toMap().value(g);
        require(value.toList().size() == 3, "请先指派梁截面方向");
        gp_Pnt pt;
        auto t = tangent(i + 1, pt);
        auto n = localAxis(t, d, value);
        if (BRepAdaptor_Curve(TopoDS::Edge(regions(i + 1))).GetType() !=
            GeomAbs_Line) {
          require(std::abs(dims[4].toDouble()) < 1e-8,
                  "曲梁含附加转角，请按局部方向分段导出");
          n = gp_Vec(coords(value)).Normalized();
          checkAxes(i + 1, n);
        }
        auto p = cae_profile::calculate(dims[0].toInt(), dims[1].toDouble(),
                                        dims[2].toDouble(), dims[3].toDouble());
        auto numbers = [](std::initializer_list<double> seq) {
          QStringList s;
          for (auto x : seq)
            s << QString::number(x, 'g', 14);
          return s.join(", ");
        };
        double E = m["youngs_modulus"].toDouble(),
               G = E / (2 * (1 + m["poissons_ratio"].toDouble()));
        require(p.J > 0 && std::isfinite(p.J), "轮廓扭转常数无效");
        if (cae_profile::thick(dims[0].toInt(), dims[1].toDouble(),
                               dims[2].toDouble(), dims[3].toDouble()))
          sections << "** J 厚壁截面有限元";
        else if (dims[0].toInt() >= 3)
          sections << "** J 采用薄壁近似";
        sections << "*BEAM GENERAL SECTION, SECTION=GENERAL, ELSET=" + g
                 << numbers({p.A, p.ix, p.ixy, p.iy, p.J})
                 << numbers({n.X(), n.Y(), n.Z()}) << numbers({E, G});
        continue;
      }
      for (const auto &layerMaterial : shell_plies::materials(d))
        if (!seen.contains(layerMaterial)) {
          definitions << materialKeywords(
              layerMaterial, dataOf(byName("Materials", layerMaterial)));
          seen << layerMaterial;
        }
      QString kind = category(r) == 1   ? "SHELL"
                     : category(r) == 4 ? "MEMBRANE"
                                        : "SOLID";
      QString orientation;
      auto axis = orientationValue("material_axes", g);
      auto writeOrientation = [&](const MaterialFrame &frame, double angle,
                                  const QString &ref, const SpatialFrame *polar = nullptr) {
        auto u = frame.first, v = frame.second;
        QString system;
        if (polar) {
          system = ", SYSTEM=" + polar->system;
          u = gp_Vec(polar->origin.XYZ());
          v = u + frame.direction(3);
        }
        QStringList components;
        for (auto x : {u.X(), u.Y(), u.Z(), v.X(), v.Y(), v.Z()})
          components << QString::number(x, 'g', 14);
        generatedFrames.insert(ref.toUpper());
        sections << "*ORIENTATION, NAME=" + ref + system << components.join(", ")
                 << (QString::number(frame.normalAxis) + ", " +
                     (angle == 0 ? QString("0.")
                                 : QString::number(angle, 'g', 12)));
        orientation = ", ORIENTATION=" + ref;
      };
      if (regionDim == 2 && axis.isValid()) {
        auto frame = savedMaterialFrame(i + 1, g, axis);
        checkShellField(i + 1, frame);
        writeOrientation(frame.basis, frame.angle, "Ori_" + QString::number(i + 1),
                         frame.varying() ? &frame : nullptr);
      } else if (regionDim == 3) {
        const auto saved = dataOf(part())["solid_orientations"].toMap();
        if (saved.contains(g)) {
          auto frame = solidFrame(part(), saved.value(g).toMap());
          writeOrientation(frame.basis, frame.angle, "SolidOri_" + QString::number(index),
                           frame.varying() ? &frame : nullptr);
        }
      }
      auto fieldIssue = element_thickness::collect(d, elementFields);
      require(fieldIssue.isEmpty(), fieldIssue);
      auto issue = shell_plies::mergeNodal(d, nodal);
      require(issue.isEmpty(), issue);
      if (d.contains("plies")) {
        auto frameIssue = shell_plies::collectFrames(d, plyFrames);
        require(frameIssue.isEmpty(), frameIssue);
        sections << shell_plies::keywords(d, g, orientation);
      } else {
        orientation +=
            shell_plies::nodalOption(d) + element_thickness::option(d);
        QString line = d[category(r) == 3 ? "area" : "thickness"].toString();
        if (category(r) == 1) {
          if (shell_plies::before(d)) {
            kind = "SHELL GENERAL";
            orientation += shell_plies::generalOption(d);
          }
          if (d["section_integration"] == "GAUSS")
            orientation += ", SECTION INTEGRATION=GAUSS";
          if (d.contains("integration_points"))
            line += ", " + d["integration_points"].toString();
        }
        sections << "*" + kind + " SECTION, ELSET=" + g + ", MATERIAL=" + name +
                        orientation;
        if (category(r) != 4 || (!d.contains("element_thickness") &&
                                 !d.contains("nodal_thickness")))
          sections << line;
      }
    }
    require(!sections.empty(), "当前部件没有物理区域");
    for (const auto &ref : generatedFrames)
      require(!plyFrames.contains(ref) && !elementFields.contains(ref),
              "自动材料方向名称冲突 · " + ref);
    return (definitions + shell_plies::frameCards(plyFrames, elementFields) +
            element_thickness::cards(elementFields) + sections +
            shell_plies::nodalCards(nodal))
               .join("\n") +
           "\n";
  }
  void previewInput() {
    auto text = keywords();
    auto l = form("属性关键字");
    l->addRow(
        new QLabel("当前部件 · 仅供匹配同名 ELSET 的 Abaqus 输入片段使用"));
    auto output = new QPlainTextEdit(text);
    output->setReadOnly(true);
    output->setObjectName("propertyInput");
    output->setMinimumSize(570, 275);
    l->addRow(output);
    auto save = new QPushButton("另存为…");
    l->addRow(save);
    connect(save, &QPushButton::clicked, dialog, [=] {
      safe([&] {
        auto path = QFileDialog::getSaveFileName(dialog, "保存属性片段",
                                                 "properties.inp");
        if (path.isEmpty())
          return;
        QSaveFile file(path);
        auto bytes = text.toUtf8();
        require(file.open(QIODevice::WriteOnly) &&
                    file.write(bytes) == bytes.size() && file.commit(),
                "写入失败");
      });
    });
    accept(l, "previewClose", [this] { cancel(); }, "关闭");
  }
  void completeSelection() {
    if (meshShell() && !shellSelectionState.polygon.empty()) {
      auto &s = shellSelectionState;
      QPainterPath path;
      path.addPolygon(s.polygon);
      path.closeSubpath();
      require(s.polygon.size() >= 3 && !path.simplified().isEmpty(),
              "多边形至少需要三个不共线的顶点 · Esc 放弃");
      s.polygon.clear();
      selectShellArea(path, s.modifiers);
      return;
    }
    if (phase == PathFaces) {
      require(!pathFaces.empty(), "请选择待切分的平面");
      phaseTo(PathPoints, "选择路径起点");
      return;
    }
    if (phase == EdgeSelect && partitionMethod == "EdgeParameter") {
      require(!splitEdges.empty(), "请选择待切分的边");
      phaseTo(Parameter, "输入 0 与 1 之间的边参数后创建切分");
      return;
    }
    if (phase != Cells && phase != Assign)
      return;
    if (phase == Assign && elementDisplay != ElementDisplay::Off) {
      if (meshShell() && shellStep != ShellStep::Pick)
        return;
      if (directionSetMode && selected.isEmpty()) {
        selectInViewport();
        return;
      }
      if (selected.isEmpty())
        cancel();
      else if (meshShell()) {
        dismiss();
        shellPrompt(ShellStep::Method);
      } else
        reverseElements();
      return;
    }
    require(!selected.isEmpty(), "请至少选择一个区域");
    if (phase == Cells && shellSelection) {
      QStringList targets;
      for (int i = 1; i <= solids.Extent(); ++i)
        if (selected.contains(i))
          targets << groups.value(i - 1);
      fromSolid(targets);
      return;
    }
    if (phase == Cells && pickingBodies) {
      bodyTargets.clear();
      for (int i = 1; i <= solids.Extent(); ++i)
        if (selected.contains(i))
          bodyTargets << groups.at(i - 1);
      finishMachining();
      return;
    }
    if (phase == Cells) {
      beginPartition();
      return;
    }
    if (propertyQuery != PropertyQuery::Inactive) {
      queryReport();
      return;
    }
    if (orienting) {
      if (regionDim == 3)
        solidDirectionDialog();
      else
        directionDialog();
      return;
    }
    phaseTo(Inspect, "核对区域和截面");
    auto l = form("编辑截面指派");
    QStringList names;
    for (int i = 1; i <= groups.size(); ++i)
      if (selected.contains(i))
        names << groups.value(i - 1);
    names.removeDuplicates();
    l->addRow("区域", new QLabel(names.join(", ")));
    auto c = new QComboBox;
    c->setObjectName("assignChoice");
    for (auto r : rows(root("Sections")))
      if (dimension(category(r)) == regionDim && hasMaterials(r))
        c->addItem(r->text(0), materialLabel(r));
    if (replaceIndex >= 0)
      c->setCurrentText(
          editingRecords.value(replaceIndex).toMap()["section"].toString());
    if (!c->count())
      l->addRow(
          new QLabel("没有匹配的截面，请先创建" + regionLabel() + "域截面"));
    l->addRow("截面", c);
    auto material = new QLabel(c->currentData().toString());
    l->addRow("材料", material);
    connect(c, &QComboBox::currentIndexChanged, this,
            [=] { material->setText(c->currentData().toString()); });
    accept(l, "assignOk", [=] { assignTo(c->currentText()); });
  }
  void chooseSet() {
    abortShellChoice();
    if (elementDisplay != ElementDisplay::Off) {
      directionSetMode = true;
      sets->setText("在视口中选择");
    }
    auto l = form("选择区域");
    auto list = new QListWidget;
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    if (meshShell()) {
      shellPrompt(ShellStep::Pick);
      list->setObjectName("regionSets");
      list->addItems(shellMesh.sets.keys());
      l->addRow("单元集", list);
      accept(
          l, "chooseSetOk",
          [this, list] {
            selected.clear();
            for (auto item : list->selectedItems())
              selected.unite(shellMesh.sets.value(item->text()));
            require(!selected.isEmpty(), "请选择单元集");
            completeSelection();
          },
          "继续…");
      return;
    }
    auto unique = groups;
    unique.removeDuplicates();
    list->addItems(unique);
    if (regionDim == 2) {
      for (auto it = pieces.byGroup.cbegin(); it != pieces.byGroup.cend();
           ++it) {
        auto item = new QListWidgetItem(it.key() + " · 整组（" +
                                            QString::number(it.value().size()) +
                                            " 片）",
                                        list);
        item->setData(Qt::UserRole, it.value());
        item->setToolTip(it.value().join(", "));
      }
    }
    // Assembly selections may refer to several copies of this part.
    // A section always belongs to the source part, so collapse duplicate
    // regions.
    for (auto row : rows(root("Selections"))) {
      auto d = dataOf(row);
      if (d["type"] == "PartSet" && d["part_id"] == owner) {
        auto members = d["part_regions"].toMap();
        auto refs = members.value(QString::number(regionDim)).toStringList();
        if (refs.isEmpty())
          continue;
        bool stale = false;
        for (auto &ref : refs) {
          ref = pieces.byReference.value(ref, ref);
          stale |= !groups.contains(ref);
        }
        auto label = row->text(0) + " · 部件集合";
        if (members.size() > 1)
          label += " · 仅" + regionLabel();
        auto item = new QListWidgetItem(label, list);
        item->setData(Qt::UserRole, refs);
        item->setToolTip(refs.join(", "));
        if (stale) {
          item->setFlags(Qt::NoItemFlags);
          item->setText(label + " · 已失效");
        }
        continue;
      }
      if (d["type"] != "InstanceSet")
        continue;
      auto parts = d["region_parts"].toMap();
      // One geometry set can contain free faces and solids. A section
      // assignment must see only the subset compatible with its topology.
      const auto dims = d["regions_by_dim"].toMap();
      auto subsets = dims.value(QString::number(regionDim)).toMap();
      if (dims.empty() && d["group_dim"].toInt() == regionDim)
        subsets = d["instance_regions"].toMap();
      if (subsets.empty())
        continue;
      QStringList refs;
      bool stale = false;
      for (const auto &id : d["instance_ids"].toStringList()) {
        if (parts.value(id) != owner || !subsets.contains(id))
          continue;
        auto member = w->model_tree_adapter_->item_for_id(core::ObjectId(id));
        if (!member || dataOf(member)["part"] != part()->text(0) ||
            !dataOf(member)["instance_planes"].toList().isEmpty())
          stale = true;
        // A boundary face of a solid is not a free shell region.
        for (const auto &key : subsets.value(id).toStringList()) {
          if (regionDim == 2 && pieces.byReference.contains(key))
            refs << pieces.byReference.value(key);
          else if (regionDim == 2 && pieces.byGroup.contains(key))
            refs << pieces.byGroup.value(key);
          else if (key.startsWith("@boundary:") && key.contains("@shell:")) {
            refs << key;
            stale = true;
          } else if (!key.startsWith("@boundary:"))
            refs << key;
        }
      }
      refs.removeDuplicates();
      if (refs.isEmpty())
        continue;
      auto label = row->text(0);
      if (!dims.empty())
        label += regionDim == 3 ? " · 仅体" : " · 仅面";
      auto item =
          new QListWidgetItem(label + " · 源部件区域（所有实例）", list);
      item->setData(Qt::UserRole, refs);
      item->setToolTip(refs.join(", "));
      for (const auto &g : refs)
        if (!groups.contains(g))
          stale = true;
      if (stale) {
        item->setFlags(Qt::NoItemFlags);
        item->setText(item->text() + " · 已失效");
      }
    }
    list->setObjectName("regionSets");
    l->addRow(regionLabel() + "域", list);
    accept(l, "chooseSetOk", [=] {
      selected.clear();
      for (auto r : list->selectedItems()) {
        const auto names = list->row(r) < unique.size() ? QStringList{r->text()}
                                                       : r->data(Qt::UserRole).toStringList();
        for (const auto &g : names) {
          auto index = groups.indexOf(g);
          require(index >= 0, "集内区域已失效");
          selectMember(index + 1, true);
        }
      }
      require(!selected.empty(), "请选择区域");
      completeSelection();
    }, elementDisplay == ElementDisplay::Off ? "确定" : "继续…");
  }
  bool mixed() const {
    return solids.Extent() &&
           !dataOf(part())["shell_groups"].toString().isEmpty();
  }
  QStringList propertyGroups() const {
    if (!mixed())
      return groups;
    auto d = dataOf(part());
    return tokens(d["cell_groups"].toString()) + pieces.names;
  }
  int groupDim(const QString &name) const {
    if (orphan && w->mesh_snapshot_.has_group(name))
      return w->mesh_snapshot_.group(name).dim;
    if (!mixed())
      return regionDim;
    return pieces.names.contains(name) || pieces.byGroup.contains(name) ? 2 : 3;
  }
  void pickMember(int id, bool add) {
    if (phase == Assign && regionDim == 2 && shellScope->currentIndex() == 1) {
      const auto parent = pieces.parent.value(groups.value(id - 1));
      if (!parent.isEmpty()) {
        for (int i = 0; i < groups.size(); ++i)
          if (pieces.parent.value(groups[i]) == parent)
            selectMember(i + 1, add);
        return;
      }
    }
    selectMember(id, add);
  }
  void selectMember(int id, bool add) {
    if (add)
      selected.insert(id);
    else
      selected.remove(id);
  }
  void selectDimension(int dim) {
    if (!mixed() || regionDim == dim)
      return;
    siteCache.clear();
    poleCache.clear();
    regions.Clear();
    if (dim == 2)
      for (TopExp_Explorer it(shape, TopAbs_FACE, TopAbs_SOLID); it.More();
           it.Next())
        regions.Add(it.Current());
    groups = dim == 2 ? pieces.names
                      : tokens(dataOf(part())["cell_groups"].toString());
    regionDim = dim;
    selected.clear();
    selectionHistory.clear();
    hover = 0;
    update();
  }
  void beginAssign() {
    require(groups.size() == regionCount() && !groups.isEmpty(),
            "区域与几何不一致，请重新生成部件");
    phaseTo(Assign,
            "选择" + regionLabel() + " · Shift 加选 / Ctrl 减选 · 中键完成");
  }
  void manager(QString focus = {}, QString focusSection = {}) {
    phaseTo(Inspect, "选择行定位区域 · 单击左侧图标抑制或恢复指派");
    auto l = form("截面指派管理器");
    auto table = new QTableWidget(0, 6);
    table->setObjectName("assignmentTable");
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setHorizontalHeaderLabels(
        {"区域", "截面", "材料", "状态", "", "类型"});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->horizontalHeader()->moveSection(4, 0);
    table->horizontalHeader()->moveSection(2, 1);
    table->horizontalHeader()->moveSection(5, 2);
    table->horizontalHeader()->moveSection(4, 3);
    auto list = records();
    const auto all = propertyGroups();
    for (int i = 0; i < list.size() + all.size(); ++i) {
      bool empty = i >= list.size();
      auto a = list.value(i).toMap();
      QString g = empty ? all[i - list.size()] : a["region"].toString();
      auto ids = active(list, g);
      if (empty && !ids.isEmpty())
        continue;
      auto r = resolve(a);
      auto mat = materialLabel(r);
      bool off = a["suppressed"].toBool();
      bool bad = !empty && (!all.contains(g) || !r || !hasMaterials(r) ||
                            dimension(category(r)) != groupDim(g));
      QString status = empty              ? "未指派"
                       : off              ? "已抑制"
                       : !all.contains(g) ? "区域过期"
                       : !r               ? "截面失效"
                       : !hasMaterials(r) ? "材料失效"
                       : bad              ? "维度不符"
                       : ids.size() == 1  ? "已指派"
                       : ids.last() == i  ? "重叠 · 生效"
                                          : "重叠 · 被覆盖";
      int row = table->rowCount();
      table->insertRow(row);
      int col = 0;
      for (auto s :
           QStringList{g, r ? r->text(0) : a["section"].toString(), mat, status,
                       empty ? ""
                       : off ? "✕"
                             : "✓",
                       categories.value(category(r))})
        table->setItem(row, col++, new QTableWidgetItem(s));
      table->item(row, 4)->setForeground(QColor(off ? "#bd3434" : "#12824c"));
      if (!empty)
        table->item(row, 4)->setToolTip(off ? "恢复" : "抑制");
      table->item(row, 3)->setBackground(QColor(empty            ? "#d6e8fa"
                                                : off            ? "#dedede"
                                                : bad            ? "#ffa595"
                                                : ids.size() > 1 ? "#ffd653"
                                                                 : "#9ee4b1"));
    }
    table->horizontalHeader()->setSectionResizeMode(
        QHeaderView::ResizeToContents);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setMinimumWidth(orphan ? 528 : 615);
    table->setMaximumHeight(215);
    l->addRow(table);
    l->addRow(new QLabel(
        "绿色 已指派    蓝色 未指派    红色 引用失效\n黄色 "
        "重叠时最后一条有效指派生效。MOOSE 提交前须消除主截面重叠。"));
    auto actions = new QHBoxLayout;
    l->addRow(actions);
    auto action = [&](QString title, QString id) {
      auto b = new QPushButton(title);
      b->setObjectName(id);
      actions->addWidget(b);
      return b;
    };
    auto details = new QLabel("选择指派，查看最终生效截面与提交检查");
    details->setObjectName("assignmentReason");
    details->setWordWrap(true);
    l->addRow(details);
    auto repair = action("重新关联材料…", "repairMaterial");
    repair->setEnabled(false);
    auto create = action("创建…", "managerCreate");
    auto change = action("编辑…", "managerEdit");
    auto move = action("编辑区域…", "managerRegion");
    auto remove = action("删除", "unassign");
    auto close = action("关闭", "managerClose");
    for (auto b : {change, move, remove})
      b->setEnabled(false);
    connect(table, &QTableWidget::currentCellChanged, dialog,
            [=](int row, int, int, int) {
              if (row < 0)
                return;
              selected.clear();
              selectDimension(groupDim(table->item(row, 0)->text()));
              int id = groups.indexOf(table->item(row, 0)->text());
              if (id >= 0)
                selectMember(id + 1, true);
              if (orphan)
                v->preview_mesh_entity(3, id < 0 ? -1 : id + 1);
              remove->setEnabled(row < list.size());
              move->setEnabled(remove->isEnabled());
              change->setEnabled(remove->isEnabled() && id >= 0);
              auto g = table->item(row, 0)->text();
              auto ids = active(list, g);
              auto section = resolve(list.value(row).toMap());
              auto mat = materialLabel(section);
              bool broken = section && !hasMaterials(section);
              repair->setEnabled(broken);
              auto winner =
                  ids.isEmpty() ? nullptr : resolve(list[ids.last()].toMap());
              QString reason;
              if (id < 0)
                reason = "区域已过期，请编辑区域或删除指派";
              else if (broken)
                reason = "材料 " + mat +
                         " 已失效，提交受阻。重新关联将更新该截面的所有区域";
              else if (!winner)
                reason = ids.isEmpty() ? "未指派，请创建截面指派"
                                       : "截面已失效，请编辑指派";
              else {
                reason = "最后生效项 #" + QString::number(ids.last() + 1) +
                         " · " + winner->text(0) + " / " +
                         materialLabel(winner);
                if (dimension(category(winner)) != 3)
                  reason += " · 当前 MOOSE 接口不支持面或线截面";
                else if (ids.size() > 1)
                  reason += " · 主截面重叠，MOOSE 提交受阻";
              }
              details->setText(reason);
              update();
            });
    connect(repair, &QPushButton::clicked, dialog, [=] {
      safe([&] {
        auto r = resolve(list.value(table->currentRow()).toMap());
        require(list == records() && r && category(r) >= 0,
                "截面已改变，请重新定位");
        sectionEditor(r->text(0), category(r), keyOf(r));
      });
    });
    if (!focus.isEmpty()) {
      for (int i = table->rowCount() - 1; i >= 0; --i) {
        if (table->item(i, 0)->text() != focus)
          continue;
        auto a = list.value(i).toMap();
        if (a["suppressed"].toBool() ||
            (!focusSection.isEmpty() &&
             a["section_id"].toString() != focusSection))
          continue;
        table->setCurrentCell(i, 1);
        table->scrollToItem(table->item(i, 1));
        break;
      }
    }
    auto modify = [=](bool erase) {
      safe([&] {
        int row = table->currentRow();
        require(list == records() && row >= 0 && row < list.size(),
                "请重新选择指派");
        auto changed = list;
        if (erase)
          changed.removeAt(row);
        else {
          auto a = changed[row].toMap();
          a["suppressed"] = !a["suppressed"].toBool();
          changed[row] = a;
        }
        saveAssignments(changed);
        manager();
      });
    };
    connect(table, &QTableWidget::cellClicked, dialog, [=](int row, int col) {
      if (col == 4 && row < list.size())
        modify(false);
    });
    connect(remove, &QPushButton::clicked, dialog, [=] { modify(true); });
    connect(create, &QPushButton::clicked, dialog, [this] {
      safe([&] {
        cancel();
        beginAssign();
      });
    });
    auto edit = [=](bool repick) {
      safe([&] {
        replaceIndex = table->currentRow();
        editingRecords = list;
        require(list == records() && replaceIndex >= 0 &&
                    replaceIndex < list.size(),
                "请重新选择指派");
        dismiss();
        beginAssign();
        if (repick) {
          selected.clear();
          update();
        } else
          completeSelection();
      });
    };
    connect(change, &QPushButton::clicked, dialog, [=] { edit(false); });
    connect(move, &QPushButton::clicked, dialog, [=] { edit(true); });
    connect(table, &QTableWidget::cellDoubleClicked, dialog, [=](int, int col) {
      if (col != 4 && change->isEnabled())
        edit(false);
    });
    connect(close, &QPushButton::clicked, dialog, [this] { cancel(); });
    showForm();
  }
  // Never infer a mapping from the iteration order of several mesh entities.
  void migrateRegions() {
    require(!mixed(), "混合维度旧网格请先核对源特征");
    const auto src = v->current_file();
    const auto revision = w->model_session_.revision();
    const auto original = dataOf(part());
    auto l = form("恢复部件区域");
    l->addRow(new QLabel(
        QString(
            "核对 %1 "
            "个%"
            "2域，恢复原组名或创建缺少的物理组。\n网格另存，遇到歧义停止恢复。")
            .arg(regionCount())
            .arg(regionLabel())));
    l->addRow("部件", new QLabel(part()->text(0)));
    accept(
        l, "migrateRegions",
        [=] {
          require(part() && revision == w->model_session_.revision() &&
                      original == dataOf(part()) && src == v->current_file(),
                  "部件已改变，请重新选择");
          ModelScope scope;
          const auto token = QUuid::createUuid().toString(QUuid::Id128);
          scope.temporary = token.toStdString();
          gmsh::model::add(scope.temporary);
          gmsh::merge(src.toStdString());
          gmsh::vectorpair entities, physical;
          gmsh::model::getPhysicalGroups(physical);
          gmsh::model::getEntities(entities, regionDim);
          require(int(entities.size()) == regionCount() &&
                      gmsh::model::getDimension() == regionDim,
                  "网格与部件区域数量或维度不一致，未修改原工程");
          PhysicalGroupManifest manifest;
          manifest.mesh_dim = regionDim;
          std::vector<size_t> nodes;
          std::vector<double> xyz, uv;
          gmsh::model::mesh::getNodes(nodes, xyz, uv);
          manifest.node_count = nodes.size();
          QMap<int, QString> existing;
          QMap<int, int> originalTags;
          for (auto [dim, group] : physical) {
            if (dim != regionDim)
              continue;
            std::vector<int> members;
            gmsh::model::getEntitiesForPhysicalGroup(dim, group, members);
            require(members.size() == 1 && !existing.contains(members[0]),
                    "旧库有重叠组或多域组，无法唯一恢复");
            std::string label;
            gmsh::model::getPhysicalName(dim, group, label);
            existing[members[0]] = QString::fromStdString(label);
            originalTags[members[0]] = group;
          }
          const QString field =
              regionDim == 3 ? "cell_groups" : "region_groups";
          QStringList prior;
          for (auto r : rows(root("Features"))) {
            auto d = dataOf(r);
            if (d["part"] == part()->text(0) && d["brep"] == file) {
              auto names = tokens(d[field].toString());
              if (names.isEmpty())
                continue;
              require(names.size() == regionCount() &&
                          (prior.isEmpty() || prior == names),
                      "源特征区域记录不一致");
              prior = names;
            }
          }
          QStringList restored;
          // Imported discrete tags can be renumbered. Match in BREP order,
          // using actual node extents (including lower-dimensional boundaries).
          QMap<int, Bnd_Box> boxes;
          for (auto [dim, tag] : entities) {
            gmsh::model::mesh::getNodes(nodes, xyz, uv, dim, tag, true, false);
            require(!nodes.empty(), "旧网格有空区域");
            for (size_t j = 0; j < xyz.size(); j += 3)
              boxes[tag].Add(gp_Pnt(xyz[j], xyz[j + 1], xyz[j + 2]));
          }
          QSet<int> matched;
          for (int i = 1; i <= regionCount(); ++i) {
            Bnd_Box box;
            BRepBndLib::AddOptimal(regionDim == 3 ? solids(i) : regions(i), box,
                                   false, false);
            QList<int> matches;
            for (auto it = boxes.cbegin(); it != boxes.cend(); ++it) {
              const auto tol = std::max(1.e-6, span * 1.e-6);
              if (box.CornerMin().Distance(it->CornerMin()) <= tol &&
                  box.CornerMax().Distance(it->CornerMax()) <= tol)
                matches << it.key();
            }
            require(
                matches.size() == 1,
                QString("区域 %1 有 %2 个几何匹配，无法唯一恢复，请检查源网格")
                    .arg(i)
                    .arg(matches.size()));
            const int tag = matches.first();
            require(!matched.contains(tag),
                    "多个区域映射到同一个实体，恢复已取消");
            matched.insert(tag);
            auto name = existing.value(tag);
            if (name.isEmpty()) {
              name = prior.value(i - 1);
              if (name.isEmpty())
                name = (regionDim == 3   ? "cell_"
                        : regionDim == 2 ? "face_"
                                         : "edge_") +
                       token.left(12) + "_" + QString::number(i);
              if (originalTags.contains(tag))
                gmsh::model::setPhysicalName(regionDim, originalTags[tag],
                                             name.toStdString());
              else
                gmsh::model::addPhysicalGroup(regionDim, {tag}, -1,
                                              name.toStdString());
            }
            require(!restored.contains(name) &&
                        !name.contains(QRegularExpression("[,\\s]")),
                    "区域名称重复或包含分隔符");
            restored << name;
          }
          for (auto item : records())
            require(restored.contains(item.toMap()["region"].toString()),
                    "已有截面指派无法对应原区域，未修改工程");
          gmsh::model::getPhysicalGroups(physical);
          for (auto [dim, id] : physical) {
            std::vector<int> members;
            gmsh::model::getEntitiesForPhysicalGroup(dim, id, members);
            std::string label;
            gmsh::model::getPhysicalName(dim, id, label);
            PhysicalGroupEntry entry;
            entry.name = QString::fromStdString(label);
            entry.dim = dim;
            entry.tags = {id};
            entry.entity_count = members.size();
            for (auto tag : members) {
              std::vector<int> types;
              std::vector<std::vector<size_t>> elems, indices;
              gmsh::model::mesh::getElements(types, elems, indices, dim, tag);
              for (const auto &block : elems)
                entry.element_count += block.size();
            }
            require(entry.is_valid(), "物理组未命名或区域为空，请检查源网格");
            if (dim == regionDim)
              manifest.element_count += entry.element_count;
            manifest.groups << entry;
          }
          QDir folder(w->project_path_.isEmpty()
                          ? QDir::tempPath() + "/gmp_features"
                          : QFileInfo(w->project_path_).absolutePath() +
                                "/features");
          require(folder.mkpath("."), "无法建立特征目录");
          const auto mesh = folder.filePath(token + ".msh");
          auto clean = qScopeGuard([&] {
            if (!scope.keep)
              QFile::remove(mesh);
          });
          double saveAll = 0;
          gmsh::option::getNumber("Mesh.SaveAll", saveAll);
          auto restore = qScopeGuard(
              [&] { gmsh::option::setNumber("Mesh.SaveAll", saveAll); });
          gmsh::option::setNumber("Mesh.SaveAll", 1);
          gmsh::write(mesh.toStdString());
          QFile f(mesh);
          QCryptographicHash hash(QCryptographicHash::Sha256);
          require(f.open(QIODevice::ReadOnly) && f.size() > 0 &&
                      hash.addData(&f),
                  "无法写入新网格");
          // The live mesh tree uses absolute paths. ProjectStore relativizes
          // these on save.
          manifest.mesh_path = mesh;
          manifest.mesh_sha256 = hash.result().toHex();
          require(manifest.element_count > 0 && manifest.node_count > 0,
                  "区域或单元为空，已取消迁移");
          QVariantMap delta{{"mesh", mesh},
                            {"region_dim", regionDim},
                            {field, restored.join(" ")}};
          QList<ModelEdit> edits{patch(part(), delta)};
          for (auto r : rows(root("Features"))) {
            auto d = dataOf(r);
            if (d["part"] == part()->text(0) && d["brep"] == file)
              edits << patch(r, delta);
          }
          saveEdits(edits);
          scope.keep = true;
          w->model_tree_->setCurrentItem(part());
          emit w->gmsh_panel_->mesh_written(mesh);
          emit w->gmsh_panel_->mesh_manifest(manifest.to_variant_map());
          w->module_tabs_->setCurrentIndex(2);
          if (load())
            beginAssign();
        },
        "恢复区域");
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
    if (id == "editSection") {
      auto r = w->model_tree_->currentItem();
      require(r && r->parent() == root("Sections") && category(r) >= 0,
              "请选择截面");
      sectionEditor(r->text(0), category(r), keyOf(r));
      return;
    }
    if (id == "newSection") {
      if (w->active_part_item())
        regionDim =
            dataOf(w->active_part_item()).value("region_dim", 3).toInt();
      sectionDialog();
      return;
    }
    if (id == "queryTangents" || id == "queryNormals" ||
        id == "elementNormal" || id == "elementTangent") {
      require(!w->active_ui_context_.mesh_running && !w->active_ui_context_.job_running,
              "请先结束网格或作业操作");
      if (w->module_tabs_->currentIndex() == 9) {
        if (w->end_mesh_controls_) w->end_mesh_controls_();
        if (w->end_mesh_verification_) w->end_mesh_verification_();
      }
      if (w->end_display_group_) w->end_display_group_();
      if (load(true, nullptr, true, false))
        beginElementDirections(id == "queryNormals" || id == "elementNormal",
                               id.startsWith("element"));
      return;
    }
    if (!load(false, nullptr,
              id == "sectionManager" || id == "assignSection" || id == "queryMissing" ||
                  id == "previewInput"))
      return;
    if (orphan && (dataOf(part())["region_dim"].toInt() == 2 ||
                   (shellMeshRow() &&
                    !dataOf(shellMeshRow())["inp_shell_types"].toString().isEmpty()))) {
      say("独立壳网格可编辑单元法向，尚不支持按实体分区指派截面");
      return;
    }
    if (id == "assignSection" && groups.isEmpty()) {
      migrateRegions();
      return;
    }
    if (id == "previewInput") {
      previewInput();
      return;
    }
    if (id == "queryMissing") {
      queryMissingSections();
      return;
    }
    if (id == "querySections") {
      propertyQuery = PropertyQuery::Sections;
      beginAssign();
      return;
    }
    if (id == "materialOrientation" || id == "queryMaterials") {
      if (mixed())
        selectDimension(2);
      require(regionDim == 2 || regionDim == 3, "请选择实体、壳或膜部件");
      if (id == "queryMaterials")
        propertyQuery = PropertyQuery::Materials;
      orienting = true;
      beginAssign();
      return;
    }
    if (id == "beamOrientation" || id == "queryBeams") {
      require(regionDim == 1, "请选择线部件");
      if (id == "queryBeams")
        propertyQuery = PropertyQuery::Beams;
      orienting = true;
      beginAssign();
      return;
    }
    if (id == "createDatum") {
      datumDialog();
      return;
    }
    const bool extruding =
        id.startsWith("cut") || id.startsWith("solid") || id == "shellExtrude" || id == "shellRevolve";
    if (id == "shellFromSolid") {
      require(solids.Extent() &&
                  dataOf(part()).value("base_shape", "Solid") == "Solid",
              "请选择三维实体部件");
      shellSelection = true;
      phaseTo(Cells, "选择要转换为壳的体 · Shift 加选 / Ctrl 减选 · 中键完成");
      return;
    }
    if ((extruding || id == "cellPartition") && dataOf(part()).value("shell_area", 0).toDouble() > 0)
      require(extruding && !id.startsWith("shell") && solids.Extent() == 1 &&
                  !dataOf(part())["shell_groups"].toString().isEmpty(),
              "混合部件请选择单体切削或合并加料，并核对壳面组");
    if (extruding) {
      bodyTargets.clear();
      toolMode = id.endsWith("Revolve")   ? machining::Revolve
                 : id.endsWith("Sweep")   ? machining::Guided
                 : id.endsWith("Thicken") ? machining::Thicken
                 : id.endsWith("Loft")    ? machining::Loft
                                          : machining::Straight;
      machiningAxis = 0;
      pitch = {};
      toolX = toolY = 0;
      toolValue = toolMode == machining::Revolve ? 90 : 5;
      loftSection.clear();
      loftMiddle.clear();
      contourLimits.clear();
      fixedProfile = false;
      sweepPath.clear();
      sweepHeights.clear();
      axisAngle = loftTilt = 0;
      if (toolMode == machining::Thicken)
        toolValue = 1;
      {
        QSignalBlocker guard(pathMode);
        pathMode->setCurrentIndex(0);
      }
      operation = id.startsWith("solid") ? "SolidExtrude"
                  : id.startsWith("shell") ? "ShellExtrude"
                                         : "CutExtrude";
      profile = SketchDocument();
      limit = 0;
      extent = 0;
      flip = false;
      keepInternal = false;
      depth = reverseDepth = 10;
      targetIndex = 0;
      shellArea = 0;
      orientation->setCurrentIndex(0);
      originMode->setCurrentIndex(0);
      planeMode->setCurrentIndex(0);
      startPlane();
    } else if (id == "cellPartition")
      partitionDialog();
    else if (id == "sectionManager")
      manager();
    else
      beginAssign();
  }

public:
  PartOperations(MainWindow *main, QVBoxLayout *centerLayout,
                 QVBoxLayout *tools)
      : QWidget(main->viewer_->vtk_widget_), w(main), v(main->viewer_) {
    setObjectName("partOperationOverlay");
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
    plyFrameList =
        button("plyFrameList", "基准坐标系列表…", [this] { listPlyFrames(); });
    button("opCancel", "取消", [this] {
      if (phase == PlyFrame)
        return finishPlyPick({});
      if (!abortShellChoice())
        cancel();
    });
    back = button("opBack", "上一步", [this] { backStep(); });
    hint = new QLabel;
    hint->setObjectName("operationHint");
    hint->setMinimumWidth(100);
    hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    line->addWidget(hint, 1);
    orientation = new QComboBox;
    orientation->addItems(
        {"右侧 · 竖直", "左侧 · 竖直", "顶部 · 水平", "底部 · 水平"});
    orientation->setObjectName("edgeOrientation");
    line->addWidget(orientation);
    auto combo = [this](QString id, QStringList entries) {
      auto box = new QComboBox(bar);
      box->setObjectName(id);
      box->addItems(entries);
      line->addWidget(box);
      return box;
    };
    topology = combo("regionTopology", {"体", "面"});
    shellScope = combo("shellPickScope", {"部分壳面", "整个面组"});
    shellScope->setToolTip("在视口拾取单片壳面或同一源面组的所有壳片");
    connect(topology, &QComboBox::currentIndexChanged, this, [this](int i) {
      safe([&] {
        if (phase != Assign || !mixed())
          return;
        dismiss();
        selectDimension(i ? 2 : 3);
        beginAssign();
      });
    });
    pathMode = combo("sweepPathMode", {"绘制路径", "直线路径"});
    connect(pathMode, &QComboBox::currentIndexChanged, this, [this](int index) {
      toolMode = index ? machining::Sweep : machining::Guided;
    });
    originMode =
        combo("sketchOrigin", {"草图原点 · 自动计算", "草图原点 · 指定",
                               "草图原点 · 会话默认"});
    planeMode = combo("supportPlane", {"拾取平面", "XY", "YZ", "XZ"});
    planeOffset = new QDoubleSpinBox(bar);
    planeOffset->setObjectName("datumOffset");
    planeOffset->setRange(-1e8, 1e8);
    planeOffset->setDecimals(6);
    planeOffset->setPrefix("偏移 ");
    line->addWidget(planeOffset);
    usePlane = button("usePlane", "使用基准面", [this] { datumPlane(); });
    connect(planeMode, &QComboBox::currentIndexChanged, this, [this](int i) {
      planeOffset->setVisible(phase == Face && i && i < 4);
      usePlane->setVisible(phase == Face && i);
    });
    csysInput = new QLineEdit(bar);
    csysInput->setObjectName("csysCoordinates");
    csysInput->setMaximumWidth(190);
    csysInput->installEventFilter(this);
    line->addWidget(csysInput);
    connect(csysInput, &QLineEdit::returnPressed, this, [this] {
      safe([this] {
        if (phase != CsysPoint)
          return;
        if (!csysInput->text().trimmed().isEmpty())
          usePoint(readPoint(csysInput));
        else {
          require(!points.empty(), "请点选或输入坐标系原点");
          createCsys(referenceCsys());
        }
      });
    });
    originInput = new QLineEdit(bar);
    originInput->setObjectName("originCoordinates");
    originInput->setPlaceholderText("X, Y, Z");
    originInput->setMaximumWidth(175);
    line->addWidget(originInput);
    connect(originInput, &QLineEdit::returnPressed, this,
            [this] { safe([this] { typedOrigin(); }); });
    saveOrigin = new QCheckBox("设为会话默认", bar);
    saveOrigin->setObjectName("saveOrigin");
    line->addWidget(saveOrigin);
    confirmOrigin = button("confirmOrigin", "确定", [this] { typedOrigin(); });
    referenceAxis = combo("referenceAxis", {"X 轴", "Y 轴", "Z 轴"});
    useAxis = button("useAxis", "使用参考轴", [this] {
      int i = referenceAxis->currentIndex();
      orient(i == 0 ? gp::DX() : i == 1 ? gp::DY() : gp::DZ());
    });
    datumList = combo("partitionDatum", {});
    pickDatum = button("pickDatum", "选取基准", [this] { useDatum(); });
    fraction = new QDoubleSpinBox(bar);
    fraction->setObjectName("edgeParameter");
    fraction->setDecimals(6);
    fraction->setRange(.000001, .999999);
    fraction->setSingleStep(.05);
    fraction->setValue(.5);
    fraction->setPrefix("边参数 ");
    line->addWidget(fraction);
    connect(fraction, &QDoubleSpinBox::valueChanged, this,
            [this] { update(); });
    pointNormal = button("pointNormal", "点和法向", [this] {
      partitionMethod = "PointNormal";
      phaseTo(Point, "选择顶点、中点、圆心或基准点");
    });
    three = button("threePoints", "三点", [this] {
      partitionMethod = "ThreePoints";
      phaseTo(Three, "选择第一个点");
    });
    onEdge = button("normalToEdge", "垂直于边", [this] {
      partitionMethod = "NormalToEdge";
      phaseTo(EdgeFirst, "选择一条直边或曲边");
    });
    recommend = button("suggestPlane", "推荐中面", [this] {
      Bnd_Box box;
      for (int i : selected)
        BRepBndLib::AddOptimal(solids(i), box, false, false);
      require(!box.IsVoid(), "请先选择待切分的体");
      auto size = box.CornerMax().XYZ() - box.CornerMin().XYZ();
      planePoint = gp_Pnt((box.CornerMin().XYZ() + box.CornerMax().XYZ()) * .5);
      planeNormal = size.Z() >= std::max(size.X(), size.Y()) ? gp::DZ()
                    : size.Y() >= size.X()                   ? gp::DY()
                                                             : gp::DX();
      partitionMethod = "Midplane";
      preview();
      say("按所选区域最长方向推荐中面 · 确认后创建切分");
    });
    create = button("createPartition", "创建切分", [this] {
      if (phase == Parameter) {
        QVariantList values;
        for (auto e : splitEdges)
          values << QVariant(xyz(curvePoint(e, fraction->value())));
        partitionSpec["split_points"] = values;
        partitionSpec["parameter"] = fraction->value();
        planePoint = gp_Pnt(coords(values.first()));
      }
      split();
    });
    previousHit = button("shellPrevious", "上一个", [this] { cycleShell(-1); });
    nextHit = button("shellNext", "下一个", [this] { cycleShell(1); });
    acceptHit =
        button("shellAccept", "确定", [this] { confirmShellCandidate(); });
    pickMethod = new QComboBox;
    pickMethod->setObjectName("shellPickMethod");
    pickMethod->addItems({"逐个选择", "按角度"});
    line->addWidget(pickMethod);
    angleLimit = new QDoubleSpinBox;
    angleLimit->setObjectName("shellAngleLimit");
    angleLimit->setRange(0., 90.);
    angleLimit->setValue(20.);
    angleLimit->setSuffix("°");
    line->addWidget(angleLimit);
    connect(pickMethod, &QComboBox::currentIndexChanged, this,
            [this] { shellPrompt(shellStep); });
    flipAll = button("shellFlipAll", "全部反转",
                     [this] { applyOrphanNormals(false); });
    selectNormal = button("shellSelectNormal", "选择法向",
                          [this] { shellPrompt(ShellStep::Reference); });
    confirmNormal = button("shellConfirmNormal", "确定",
                           [this] { applyOrphanNormals(true); });
    sets = button("chooseSets", "集…", [this] {
      if (directionSetMode)
        selectInViewport();
      else
        chooseSet();
    });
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
      stageCommandIcon(b, menu->title() + " → " + text);
      tools->insertWidget(tools->count() - 1, b, 0, Qt::AlignHCenter);
      (property ? propTools : partTools) << b;
      return a;
    };
    auto solidMenu = shapeMenu->addMenu("实体");
    auto cutMenu = shapeMenu->addMenu("切削");
    command(solidMenu, "拉伸…", "solidExtrude", false, "加料")
        ->setObjectName("solidExtrude");
    auto variants = [this](QMenu *menu, QString prefix) {
      for (const auto &entry : QList<QPair<QString, QString>>{
               {"旋转…", "Revolve"}, {"扫掠…", "Sweep"}, {"放样…", "Loft"}}) {
        auto action = menu->addAction(entry.first);
        auto id = prefix + entry.second;
        action->setObjectName(id);
        connect(action, &QAction::triggered, this,
                [this, id] { safe([&] { start(id); }); });
      }
    };
    variants(solidMenu, "solid");
    for (auto menu : {solidMenu, cutMenu}) {
      auto action = menu->addAction("壳加厚…");
      QString id = menu == solidMenu ? "solidThicken" : "cutThicken";
      action->setObjectName(id);
      connect(action, &QAction::triggered, this,
              [this, id] { safe([&] { start(id); }); });
    }
    auto shells = shapeMenu->addMenu("壳");
    command(shells, "拉伸…", "shellExtrude", false, "壳");
    auto shellRevolve = shells->addAction("旋转…");
    shellRevolve->setObjectName("shellRevolve");
    connect(shellRevolve, &QAction::triggered, this, [this] { safe([&] { start("shellRevolve"); }); });
    command(shells, "从实体", "shellFromSolid", false, "转壳");
    command(cutMenu, "拉伸…", "cutExtrude", false, "切削")
        ->setObjectName("cutExtrude");
    variants(cutMenu, "cut");
    auto toolsMenu = w->findChild<QMenu *>("toolsMenu");
    auto mesh = w->findChild<QMenu *>("meshMenu");
    auto orientationMenu = mesh->addMenu("方向");
    orientationMenu->setObjectName("meshOrientation");
    for (bool normal : {true, false}) {
      auto action = orientationMenu->addAction(normal ? "法向" : "切向");
      action->setObjectName(normal ? "meshElementNormal" : "meshElementTangent");
      action->setIcon(icons::toolbar(normal ? "stage_elementNormal" : "stage_elementTangent"));
      connect(action, &QAction::triggered, this, [this, normal] {
        safe([&] { start(normal ? "elementNormal" : "elementTangent"); });
      });
    }
    w->end_element_directions_ = [this] {
      if (elementDisplay != ElementDisplay::Off)
        cancel();
    };
    connect(v, &VtkViewer::viewportSourceChanging, this, w->end_element_directions_);
    auto query = toolsMenu->addAction("查询…");
    query->setObjectName("propertyQueryAction");
    connect(query, &QAction::triggered, this, [this] {
      const int tab = w->module_tabs_->currentIndex();
      if ((tab != 2 && tab != 9) || w->active_sketch_doc_)
        return;
      cancel();
      propertyQueryDialog();
    });
    datumAction = toolsMenu->addAction("基准…");
    datumAction->setObjectName("createDatum");
    connect(datumAction, &QAction::triggered, this,
            [this] { safe([&] { start("createDatum"); }); });
    partition = command(toolsMenu, "切分…", "cellPartition", false, "切分");
    command(matMenu, "创建…", "newMaterial", true, "材料");
    command(matMenu, "编辑选中材料…", "editElastic", true, "编辑");
    command(secMenu, "创建…", "newSection", true, "截面");
    auto editSection = secMenu->addAction("编辑选中截面…");
    editSection->setObjectName("editSection");
    connect(editSection, &QAction::triggered, this,
            [this] { safe([&] { start("editSection"); }); });
    command(assignMenu, "截面…", "assignSection", true, "指派");
    command(secMenu, "指派管理器…", "sectionManager", true, "管理");
    command(assignMenu, "材料方向…", "materialOrientation", true, "局部");
    command(assignMenu, "梁截面方向…", "beamOrientation", true, "方向");
    command(assignMenu, "单元法向", "elementNormal", true, "法向");
    command(assignMenu, "单元切向", "elementTangent", true, "切向");
    command(assignMenu, "属性关键字…", "previewInput", true, "输入");
    auto notice = new QWidget;
    summaryBar = notice;
    centerLayout->addWidget(notice);
    new QHBoxLayout(notice);
    failureDialog = new QDialog(w, Qt::Tool);
    failureDialog->setObjectName("regenerationFailure");
    failureDialog->setWindowTitle("重新生成失败");
    failureDialog->setFixedWidth(402);
    auto layout = new QVBoxLayout(failureDialog);
    connect(failureDialog, &QDialog::rejected, this, [this] { update(); });
    auto options = new QHBoxLayout;
    auto undo = new QPushButton("撤销更改");
    undo->setObjectName("discardRebuild");
    undo->setDefault(true);
    keepChanges = new QPushButton("保留更改");
    keepChanges->setObjectName("keepRebuild");
    keepChanges->setToolTip(
        "抑制失败特征及其子项并继续重新生成，修复后自动恢复");
    options->addWidget(undo);
    options->addWidget(keepChanges);
    layout->addLayout(options);
    connect(undo, &QPushButton::clicked, this,
            [this] { safe([this] { handleFailure(false); }); });
    connect(keepChanges, &QPushButton::clicked, this,
            [this] { safe([this] { handleFailure(true); }); });
    auto message = new QHBoxLayout;
    layout->addLayout(message);
    auto label = new QLabel;
    label->setObjectName("rebuildNotice");
    label->setWordWrap(true);
    notice->layout()->addWidget(label);
    auto repair = new QPushButton("重新编辑特征");
    repair->setObjectName("repairFeature");
    relocate = new QPushButton("重选支承面和定向边…");
    relocate->setObjectName("reselectSupport");
    message->addWidget(relocate);
    relocate->hide();
    connect(relocate, &QPushButton::clicked, this, [this] {
      safe([this] {
        require(failed && failed->session == w->model_session_.session_id() &&
                    failed->revision == w->model_session_.revision(),
                "模型已改变，请重新编辑特征");
        auto feature = w->model_tree_adapter_->item_for_id(
            core::ObjectId(failed->feature));
        require(feature, "加工特征已失效");
        reselect(feature, true);
      });
    });
    message->addWidget(repair);
    rebuildLabel = label;
    connect(repair, &QPushButton::clicked, this, [this] {
      if (auto f = w->model_tree_adapter_->item_for_id(core::ObjectId(retryId)))
        w->feature_action_(f, "edit");
    });
    notice->hide();
    w->part_geometry_ = [this](Row *part, const QJsonObject &args, const SketchDocument *doc) {
      return partGeometry(part, args, doc);
    };
    w->regenerate_sketch_ = [this](Row *sketch, const SketchDocument &doc, bool preview,
                                   const QStringList &keepChanges) {
      return regenerateLinked(sketch, doc, preview, keepChanges);
    };
    w->regenerate_part_ = [this](Row *f, const SketchDocument &doc,
                                 QVariantMap changes) {
      if (machiningType(dataOf(f)["type"].toString())) changes.clear();
      return rebuild(f, "edit", changes, &doc);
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
    connect(w, &MainWindow::modelAboutToChange, failureDialog, &QWidget::hide);
    w->locate_assignment_issue_ = [this](const QVariantMap &issue) {
      safe([&] {
        require(!w->active_sketch_doc_, "请先结束草图");
        cancel();
        auto target = w->model_tree_adapter_->item_for_id(
            core::ObjectId(issue.value("object_id").toString()));
        require(target && target->parent() == root("Parts"),
                "部件已改变，请重新检查");
        w->model_tree_->setCurrentItem(target);
        // Tree selection activates Part. Return to Property before locating.
        w->module_tabs_->setCurrentIndex(2);
        if (load(false, target))
          manager(issue.value("assignment_region").toString(),
                  issue.value("assignment_section").toString());
      });
    };
    w->can_undo_feature_ = [this] {
      return phase == Idle && !dialog && canUndo();
    };
    connect(w->action_undo_, &QAction::triggered, this,
            [this] { safe([&] { undoCreation(); }); });
    auto context = [this, notice, features, query, orientationMenu](int tab) {
      query->setVisible(tab == 2 || tab == 9);
      orientationMenu->menuAction()->setVisible(tab == 9);
      features->menuAction()->setVisible(tab == 1);
      if (phase != Sketch)
        cancel();
      if (tab != 1) {
        notice->hide();
        failureDialog->hide();
      }
      for (auto b : partTools)
        b->setVisible(tab == 1);
      for (auto b : propTools)
        b->setVisible(tab == 2);
      partition->setVisible(tab == 1);
      datumAction->setVisible(tab == 1);
      shapeMenu->menuAction()->setVisible(tab == 1);
      for (auto m : {matMenu, secMenu, assignMenu})
        m->menuAction()->setVisible(tab == 2);
      if (tab == 2)
        safe([&] { load(false, nullptr, true); });
      update();
    };
    connect(w->module_tabs_, &QTabBar::currentChanged, this, context);
    connect(w->part_tree_, &QTreeWidget::itemSelectionChanged, this,
            [this] { clearRelations(); });
    connect(w->model_tree_, &QTreeWidget::currentItemChanged, this,
            [this](Row *item) {
              if (showingRelations) {
                clearRelations();
                auto tree = w->part_tree_;
                QSignalBlocker block(tree);
                tree->clearSelection();
                if (auto row = tree->currentItem())
                  row->setSelected(true);
              }
              if (phase == Sketch)
                return;
              if (item && item->parent() == root("Parts") &&
                  owner != keyOf(item)) {
                cancel();
                owner = keyOf(item);
                shape.Nullify();
                if (w->module_tabs_->currentIndex() == 2)
                  safe([this] { load(false, nullptr, true); });
              }
              update();
            });
    connect(w, &MainWindow::modelAboutToChange, this, [this] {
      failed.reset();
      restoreMesh.clear();
      cancel();
      shape.Nullify();
      orphan = false;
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
                  w->module_tabs_->setCurrentIndex(2);
                  if (!load(false, r))
                    return;
                  selectDimension(groupDim(group));
                  selected.clear();
                  QStringList names;
                  for (const auto &name :
                       pieces.byGroup.value(group, QStringList{group})) {
                    int index = groups.indexOf(name);
                    if (index < 0)
                      return;
                    selectMember(index + 1, true);
                    names << assignments(name);
                  }
                  names.removeDuplicates();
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
