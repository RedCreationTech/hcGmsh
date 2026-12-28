#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeElementReader.h"
#include "CaeNodePick.h"
#include "CaeViewports.h"
#include <cmath>
#include <vtkActor.h>
#include <vtkCell.h>
#include <vtkCellArray.h>
#include <vtkCellPicker.h>
#include <vtkCompositeDataGeometryFilter.h>
#include <vtkDataSetMapper.h>
#include <vtkFieldData.h>
#include <vtkMatrix4x4.h>
#include <vtkPointPicker.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkWarpVector.h>

namespace gmp {
namespace {
using Members = QSet<QString>;
// Use the actor's displayed coordinates, but never persist surface cell ids.
// One brick may have several visible faces, and two instances may share labels.
struct GroupSurface {
  vtkSmartPointer<vtkDataSet> surfaceGrid;
  vtkSmartPointer<vtkDataArray> nodeRows, cellRows;
  QJsonArray cells, labels, owners;
  QStringList blocks;
  QVector<qsizetype> ends;
  vtkNew<vtkActor> marks;
  vtkNew<vtkPolyDataMapper> mapper;
  QString node(vtkIdType i) const {
    if (i < 0 || i >= nodeRows->GetNumberOfTuples())
      return {};
    auto row = static_cast<qsizetype>(nodeRows->GetTuple1(i));
    auto b = std::upper_bound(ends.cbegin(), ends.cend(), row) - ends.cbegin();
    if (row < 0 || b >= ends.size())
      return {};
    auto id = labels.at(b).toArray().at(row - (b ? ends[b - 1] : 0)).toInt();
    return id > 0 ? "N:" + QString::number(id) + ":" + owners.at(b).toString()
                  : QString{};
  }
  QString element(vtkIdType i, bool instance = false) const {
    if (i < 0 || i >= cellRows->GetNumberOfTuples())
      return {};
    int b = int(cellRows->GetComponent(i, 0)) - 1;
    if (b < 0 || b >= blocks.size())
      return {};
    if (instance)
      return "I:" + blocks[b];
    auto id =
        cells.at(b).toArray().at(int(cellRows->GetComponent(i, 1))).toInt();
    return id > 0 ? "E:" + QString::number(id) + ":" + blocks[b] : QString{};
  }

  GroupSurface(vtkDataSet *grid, vtkFieldData *metadata,
               const CaeOdbReader &odb)
      : surfaceGrid(grid) {
    nodeRows = metadata->GetArray("__gmp_pick_node");
    cellRows = metadata->GetArray("__gmp_pick_cell");
    owners = odb.elements["node_owners"].toArray();
    labels = odb.elements["node_labels"].toArray();
    cells = odb.elements["labels"].toArray();
    blocks = odb.params["block_instances"].toStringList();
    for (auto part : labels)
      ends.append(ends.value(ends.size() - 1) + part.toArray().size());
    marks->SetMapper(mapper);
    marks->PickableOff();
    marks->UseBoundsOff();
    auto prop = marks->GetProperty();
    prop->SetColor(1, .18, .55);
    prop->SetLineWidth(4);
    prop->SetPointSize(15);
    prop->SetRenderPointsAsSpheres(true);
    prop->SetRenderLinesAsTubes(true);
  }
  void draw(const Members &selected) {
    bool points = false, edges = false;
    for (const auto &key : selected) {
      points |= key.startsWith("N:");
      edges |= key.startsWith("E:") || key.startsWith("I:");
    }
    vtkNew<vtkPolyData> mesh;
    vtkNew<vtkPoints> coords;
    vtkNew<vtkCellArray> vertices, items;
    if (points) {
      for (vtkIdType i = 0; i < surfaceGrid->GetNumberOfPoints(); ++i) {
        if (!selected.contains(node(i)))
          continue;
        double p[3];
        surfaceGrid->GetPoint(i, p);
        auto id = coords->InsertNextPoint(p);
        vertices->InsertNextCell(1, &id);
      }
      mesh->SetVerts(vertices);
    }
    if (edges) {
      for (vtkIdType i = 0; i < surfaceGrid->GetNumberOfCells(); ++i) {
        if (!selected.contains(element(i)) &&
            !selected.contains(element(i, true)))
          continue;
        auto c = surfaceGrid->GetCell(i);
        if (!c || c->GetNumberOfPoints() < 2)
          continue;
        items->InsertNextCell(c->GetNumberOfPoints() + 1);
        auto first = coords->GetNumberOfPoints();
        for (int j = 0; j < c->GetNumberOfPoints(); ++j) {
          double p[3];
          surfaceGrid->GetPoint(c->GetPointId(j), p);
          items->InsertCellPoint(coords->InsertNextPoint(p));
        }
        items->InsertCellPoint(first);
      }
      mesh->SetLines(items);
    }
    mesh->SetPoints(coords);
    mapper->SetInputData(mesh);
  }
};

class GroupPicker final : public QFrame, private GroupSurface {
  QWidget *view;
  vtkRenderer *renderer;
  vtkActor *model;
  QComboBox *kind;
  QLabel *status;
  QPushButton *ok;
  QRubberBand *box;
  QPoint start;
  bool dragging = false, accepted = false;
  vtkNew<vtkCellPicker> faces;
  vtkNew<vtkPointPicker> points;
  bool nodes() const { return kind->currentIndex() == 1; }
  QPointF project(const double *p) const {
    renderer->SetWorldPoint(p[0], p[1], p[2], 1.);
    renderer->WorldToDisplay();
    auto q = renderer->GetDisplayPoint();
    auto size = renderer->GetRenderWindow()->GetSize();
    return {q[0] * view->width() / size[0],
            view->height() - 1 - q[1] * view->height() / size[1]};
  }
  QString hit(QPoint at) {
    auto size = renderer->GetRenderWindow()->GetSize();
    double x = double(at.x()) * size[0] / view->width();
    double y = double(view->height() - 1 - at.y()) * size[1] / view->height();
    bool face = faces->Pick(x, y, 0, renderer);
    if (!nodes())
      return face ? element(faces->GetCellId(), kind->currentIndex() == 2)
                  : QString{};
    // Prefer the visible face, including at coincident projections. The
    // point picker also catches individual vertices and silhouette edges.
    auto id = face ? faces->GetPointId() : -1;
    if (id < 0 && points->Pick(x, y, 0, renderer))
      id = points->GetPointId();
    if (id < 0 || id >= surfaceGrid->GetNumberOfPoints())
      return {};
    double p[3];
    surfaceGrid->GetPoint(id, p);
    if (QLineF(project(p), at).length() > 10.)
      return {};
    return node(frontNode(renderer, surfaceGrid, id));
  }
  Members rectangle(QRect area) {
    Members result;
    // Window selection through the displayed surface. Collapse duplicate
    // faces of the same element and shared points of adjacent blocks.
    if (nodes()) {
      for (vtkIdType i = 0; i < surfaceGrid->GetNumberOfPoints(); ++i) {
        double p[3];
        surfaceGrid->GetPoint(i, p);
        if (area.contains(project(p).toPoint()))
          result.insert(node(i));
      }
    } else {
      for (vtkIdType i = 0; i < surfaceGrid->GetNumberOfCells(); ++i) {
        auto c = surfaceGrid->GetCell(i);
        if (!c || !c->GetNumberOfPoints())
          continue;
        double center[3] = {};
        for (int k = 0; k < c->GetNumberOfPoints(); ++k) {
          double p[3];
          surfaceGrid->GetPoint(c->GetPointId(k), p);
          for (int j = 0; j < 3; ++j)
            center[j] += p[j] / c->GetNumberOfPoints();
        }
        if (area.contains(project(center).toPoint()))
          result.insert(element(i, kind->currentIndex() == 2));
      }
    }
    result.remove(QString{});
    return result;
  }
  void highlight() {
    draw(selected);
    renderer->GetRenderWindow()->Render();
    status->setText(QString("已选 %1").arg(selected.size()));
    ok->setEnabled(!selected.empty());
  }
  bool eventFilter(QObject *o, QEvent *e) override {
    if (!isVisible())
      return false;
    if (e->type() == QEvent::KeyPress && !QApplication::activePopupWidget() &&
        (o == view || isAncestorOf(qobject_cast<QWidget *>(o)))) {
      auto key = static_cast<QKeyEvent *>(e)->key();
      if (key == Qt::Key_Escape) {
        close();
        return true;
      }
      if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        ok->click();
        return true;
      }
    }
    if (o != view)
      return false;
    if (e->type() == QEvent::MouseButtonPress &&
        (model->GetMapper()->GetInputDataObject(0, 0) !=
             surfaceGrid.GetPointer() ||
         surfaceGrid->GetNumberOfPoints() != nodeRows->GetNumberOfTuples() ||
         surfaceGrid->GetNumberOfCells() != cellRows->GetNumberOfTuples())) {
      close();
      return true;
    }
    if (e->type() == QEvent::MouseMove && dragging) {
      box->setGeometry(
          QRect(start, static_cast<QMouseEvent *>(e)->pos()).normalized());
      if (box->width() + box->height() > 8)
        box->show();
      return true;
    }
    if (e->type() != QEvent::MouseButtonPress &&
        e->type() != QEvent::MouseButtonRelease &&
        e->type() != QEvent::MouseButtonDblClick)
      return false;
    auto mouse = static_cast<QMouseEvent *>(e);
    if (mouse->button() == Qt::MiddleButton) {
      if (e->type() == QEvent::MouseButtonRelease)
        ok->click();
      return true;
    }
    if (mouse->button() != Qt::LeftButton)
      return false;
    if (e->type() != QEvent::MouseButtonRelease) {
      start = mouse->pos();
      dragging = true;
      return true;
    }
    if (!dragging)
      return true;
    dragging = false;
    box->hide();
    Members chosen;
    if ((mouse->pos() - start).manhattanLength() >=
        QApplication::startDragDistance())
      chosen = rectangle(QRect(start, mouse->pos()).normalized());
    else {
      auto key = hit(mouse->pos());
      if (!key.isEmpty())
        chosen.insert(key);
    }
    if (chosen.empty()) {
      status->setText("未命中");
      return true;
    }
    auto remove = Qt::KeyboardModifiers(Qt::ControlModifier);
#ifdef Q_OS_MACOS
    remove |= Qt::MetaModifier; // physical Control when Qt maps Command to Ctrl
#endif
    if (mouse->modifiers() & remove)
      selected.subtract(chosen);
    else if (mouse->modifiers() & Qt::ShiftModifier)
      selected.unite(chosen);
    else
      selected = chosen;
    highlight();
    return true;
  }
  void closeEvent(QCloseEvent *e) override {
    qApp->removeEventFilter(this);
    delete box;
    box = nullptr;
    renderer->RemoveActor(marks);
    renderer->GetRenderWindow()->Render();
    e->accept();
    if (auto callback = std::move(finish))
      callback(accepted, kind->currentIndex(), selected);
  }

public:
  Members selected;
  std::function<void(bool, int, Members)> finish;
  GroupPicker(QWidget *widget, vtkRenderer *scene, vtkActor *actor,
              vtkDataSet *grid, vtkFieldData *metadata, const CaeOdbReader &odb,
              int mode, QString title, Members initial)
      : GroupSurface(grid, metadata, odb), view(widget), renderer(scene),
        model(actor), selected(std::move(initial)) {
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName("groupPickPrompt");
    box = new QRubberBand(QRubberBand::Rectangle, view);
    auto line = new QHBoxLayout(this);
    line->setContentsMargins(1, 0, 1, 0);
    line->addWidget(new QLabel(title));
    kind = new QComboBox;
    kind->setObjectName("groupPickKind");
    kind->addItems({"单元", "节点", "部件实例"});
    kind->setCurrentIndex(std::max(mode, 0));
    kind->setEnabled(mode < 0);
    line->addWidget(kind);
    line->addWidget(new QLabel("点选或穿透框选 · Shift 添加 · Ctrl 移除"));
    status = new QLabel;
    status->setObjectName("groupPickCount");
    status->setMinimumWidth(64);
    line->addWidget(status);
    ok = new QPushButton("完成");
    ok->setObjectName("groupPickDone");
    auto cancel = new QPushButton("取消");
    cancel->setObjectName("groupPickCancel");
    line->addWidget(ok);
    line->addWidget(cancel);
    connect(cancel, &QPushButton::clicked, this, &QWidget::close);
    connect(ok, &QPushButton::clicked, this, [this] {
      accepted = true;
      close();
    });
    connect(kind, &QComboBox::currentIndexChanged, this, [this] {
      selected.clear();
      highlight();
    });
    renderer->AddActor(marks);
    faces->PickFromListOn();
    faces->AddPickList(model);
    faces->SetTolerance(.0005);
    points->PickFromListOn();
    points->AddPickList(model);
    points->SetTolerance(10. / std::hypot(view->width(), view->height()));
    highlight();
  }
};
} // namespace

void CaeViewports::previewGroup(VtkViewer *v, const Members &items) {
  bool redraw = bool(groupPreview);
  if (groupPreview) {
    v->renderer_->RemoveActor(groupPreview);
    groupPreview = nullptr;
  }
  if (!items.isEmpty()) {
    auto odb = odbFiles.value(v->current_file());
    auto grid = v->mapper_ ? v->mapper_->GetInput() : nullptr;
    auto output = v->geom_ ? v->geom_->GetOutput() : nullptr;
    auto fields = output ? output->GetFieldData() : nullptr;
    auto nodes = fields ? fields->GetArray("__gmp_pick_node") : nullptr;
    auto cells = fields ? fields->GetArray("__gmp_pick_cell") : nullptr;
    if (!odb && v->reader_ &&
        (items.contains("T:gmp_tied") || items.contains("T:gmp_untied") ||
         items.contains("T:gmp_shared"))) {
      // Preview may include nodes outside the current display group. Read
      // only the selected vertex sets, without disturbing the live reader.
      vtkNew<CaeElementReader> preview;
      preview->SetFileName(v->reader_->GetFileName());
      preview->ApplyDisplacementsOff();
      preview->UpdateInformation();
      for (int i = 0; i < preview->GetNumberOfElementBlockArrays(); ++i)
        preview->SetObjectStatus(vtkExodusIIReader::ELEM_BLOCK, i, 0);
      for (int i = 0; i < preview->GetNumberOfNodeSetArrays(); ++i)
        preview->SetObjectStatus(
            vtkExodusIIReader::NODE_SET, i,
            items.contains("T:" +
                           QString::fromUtf8(preview->GetNodeSetArrayName(i))));
      const bool warp = v->deform_enable_ && v->deform_enable_->isChecked() &&
                        v->deform_vector_;
      if (warp) {
        preview->SetTimeStep(v->current_time_step_index());
        preview->SetAllArrayStatus(vtkExodusIIReader::NODAL, 1);
      }
      vtkNew<vtkCompositeDataGeometryFilter> geometry;
      geometry->SetInputConnection(preview->GetOutputPort());
      geometry->Update();
      auto subset = geometry->GetOutput();
      vtkNew<vtkWarpVector> deformed;
      if (warp) {
        auto key = v->deform_vector_->currentData().toString().toUtf8();
        auto array = subset->GetPointData()->GetArray(key.constData());
        if (array && array->GetNumberOfComponents() == 3) {
          deformed->SetInputData(subset);
          deformed->SetScaleFactor(v->deform_scale_->value());
          deformed->SetInputArrayToProcess(
              0, 0, 0, vtkDataObject::FIELD_ASSOCIATION_POINTS,
              key.constData());
          deformed->Update();
          subset = vtkPolyData::SafeDownCast(deformed->GetOutput());
        }
      }
      if (subset && subset->GetNumberOfPoints() > 0) {
        vtkNew<vtkPolyDataMapper> mapper;
        mapper->SetInputData(subset);
        mapper->ScalarVisibilityOff();
        groupPreview = vtkSmartPointer<vtkActor>::New();
        groupPreview->SetMapper(mapper);
        groupPreview->PickableOff();
        groupPreview->GetProperty()->SetPointSize(15);
        groupPreview->GetProperty()->SetColor(1., .18, .55);
        groupPreview->SetUserMatrix(v->actor_->GetMatrix());
        v->renderer_->AddActor(groupPreview);
        redraw = true;
      }
    }
    if (odb && grid && nodes && cells && cells->GetNumberOfComponents() == 2 &&
        grid->GetNumberOfPoints() == nodes->GetNumberOfTuples() &&
        grid->GetNumberOfCells() == cells->GetNumberOfTuples()) {
      GroupSurface surface(grid, fields, *odb);
      surface.draw(items);
      groupPreview = surface.marks.GetPointer();
      v->renderer_->AddActor(groupPreview);
      redraw = true;
    }
  }
  if (redraw)
    v->render_window_->Render();
}

void CaeViewports::beginGroupPick(int kind, Members initial,
                                  std::function<void(int, Members)> done,
                                  std::function<void()> cancel, QString title) {
  cancelGroupPick();
  endMovie();
  auto v = w->viewer_;
  auto odb = odbFiles.value(v->current_file());
  auto output = v->geom_ ? v->geom_->GetOutput() : nullptr;
  auto grid = v->mapper_ ? v->mapper_->GetInput() : nullptr;
  auto fields = output ? output->GetFieldData() : nullptr;
  auto nodes = fields ? fields->GetArray("__gmp_pick_node") : nullptr;
  auto cells = fields ? fields->GetArray("__gmp_pick_cell") : nullptr;
  if (!odb || w->cae_xy_->plotting() || !grid || !nodes || !cells ||
      !grid->GetNumberOfPoints() ||
      grid->GetNumberOfPoints() != nodes->GetNumberOfTuples() ||
      grid->GetNumberOfCells() != cells->GetNumberOfTuples() ||
      cells->GetNumberOfComponents() != 2) {
    if (cancel)
      cancel();
    w->statusBar()->showMessage("请先显示可拾取的数据库场结果。", 4000);
    return;
  }
  auto picker = new GroupPicker(v->vtk_widget_, v->renderer_, v->actor_, grid,
                                fields, *odb, kind, title, std::move(initial));
  groupPicker = picker;
  picker->finish = [=](bool accepted, int k, Members selected) {
    groupPicker = nullptr;
    w->statusBar()->removeWidget(picker);
    if (accepted)
      done(k, selected);
    else if (cancel)
      cancel();
  };
  connect(v->time_slider_, &QSlider::valueChanged, picker, &QWidget::close);
  w->statusBar()->addPermanentWidget(picker);
  picker->show();
  v->vtk_widget_->setFocus();
  qApp->installEventFilter(picker);
}
} // namespace gmp
#endif
