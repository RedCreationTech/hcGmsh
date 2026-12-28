#pragma once

#include "MeshFeaturePicker.h"
#include "gmp/IconFactory.h"
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QSet>
#include <QToolBar>
#include <QToolButton>
#include <QVariantMap>
#include <algorithm>
#include <memory>
#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkCellPicker.h>
#include <vtkDataSetMapper.h>
#include <vtkDataSetSurfaceFilter.h>
#include <vtkIdTypeArray.h>
#include <vtkMatrix4x4.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkUnstructuredGrid.h>

namespace gmp {
class CaeNodeTools : public QToolBar {
public:
  QComboBox *shape = new QComboBox(this), *rule = new QComboBox(this);
  QComboBox *location = new QComboBox(this);
  QToolButton *closest = new QToolButton(this);
  explicit CaeNodeTools(QWidget *parent) : QToolBar("选择", parent) {
    setObjectName("caeNodeSelectionTools");
    setMovable(false);
    setFloatable(false);
    addWidget(new QLabel("  选择节点  ", this));
    shape->setObjectName("loadDragShape");
    shape->setAccessibleName("拖选形状");
    shape->addItems({"矩形", "圆形", "多边形"});
    shape->setToolTip(
        "矩形拖对角，圆形拖半径。多边形拖首边，单击续点，中键闭合。");
    addWidget(shape);
    rule->setObjectName("loadDragRule");
    rule->setAccessibleName("拖选范围");
    rule->addItems({"仅内部", "内部及相交", "仅相交", "外部及相交", "仅外部"});
    rule->setCurrentIndex(1);
    rule->setToolTip("节点中心落在轮廓线上时计为相交");
    addWidget(rule);
    location->setObjectName("loadNodeLocation");
    location->setAccessibleName("节点位置");
    location->addItems({"仅外部", "仅内部", "内外全部"});
    location->setToolTip(
        "按实体的自由表面区分内外节点。背面的节点也属于外部。");
    addWidget(location);
    closest->setObjectName("loadNodeClosest");
    closest->setAccessibleName("最近优先");
    closest->setIcon(icons::toolbar("pick"));
    closest->setToolButtonStyle(Qt::ToolButtonIconOnly);
    closest->setToolTip("最近优先 · 关闭后可逐个确认节点或特征边。");
    closest->setCheckable(true);
    closest->setChecked(true);
    addWidget(closest);
  }
};
class CaeNodeOutline : public QWidget {
public:
  QPainterPath path;
  explicit CaeNodeOutline(QWidget *view) : QWidget(view) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setGeometry(view->rect());
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(QColor(26, 121, 218, 45));
    p.setPen(QPen(Qt::white, 3));
    p.drawPath(path);
    p.setPen(QPen(QColor("#0059ac"), 1.5, Qt::DashLine));
    p.drawPath(path);
  }
};
// A draft belongs to the load editor, never to the mesh's physical groups.
// All region overlays use the same point IDs as the underlying mesh.
class CaeLoadNodes {
  vtkSmartPointer<vtkUnstructuredGrid> mesh;
  vtkSmartPointer<vtkActor> marker = vtkSmartPointer<vtkActor>::New();
  QHash<qint64, vtkIdType> ids;
  QHash<vtkIdType, QString> blocks;
  vtkSmartPointer<vtkCellPicker> picker = vtkSmartPointer<vtkCellPicker>::New();
  QPointer<CaeNodeOutline> band;
  QPolygonF polygon;
  bool finishing = false;
  QPoint origin;
  Qt::KeyboardModifiers keys;
  QString digest;
  QList<int> physicalTags;
  // The physical group overlays can split a single solid at its material
  // interfaces. Extract the skin from all volume cells together, excluding
  // standalone boundary faces, point groups and orphan nodes.
  QSet<vtkIdType> exterior;
  bool classified = false;
  void classify() {
    if (classified)
      return;
    vtkNew<vtkUnstructuredGrid> solid;
    solid->SetPoints(mesh->GetPoints());
    solid->Allocate();
    for (vtkIdType i = 0; i < mesh->GetNumberOfCells(); ++i) {
      auto cell = mesh->GetCell(i);
      if (cell->GetCellDimension() == 3)
        solid->InsertNextCell(cell->GetCellType(), cell->GetPointIds());
    }
    if (solid->GetNumberOfCells()) {
      // Nonlinear skin extraction may compact the grid before generating
      // pass-through IDs. Carry the actual mesh indices through both stages.
      vtkNew<vtkIdTypeArray> indices;
      indices->SetName("source_point_id");
      indices->SetNumberOfValues(mesh->GetNumberOfPoints());
      for (vtkIdType i = 0; i < mesh->GetNumberOfPoints(); ++i)
        indices->SetValue(i, i);
      solid->GetPointData()->AddArray(indices);
      vtkNew<vtkDataSetSurfaceFilter> skin;
      skin->SetInputData(solid);
      skin->SetNonlinearSubdivisionLevel(1);
      skin->Update();
      auto original = vtkIdTypeArray::SafeDownCast(
          skin->GetOutput()->GetPointData()->GetArray(indices->GetName()));
      if (original)
        for (vtkIdType i = 0; i < original->GetNumberOfTuples(); ++i)
          exterior.insert(original->GetValue(i));
    } else {
      // Every selectable node of a surface or wire lies on its exterior.
      for (auto it = blocks.cbegin(); it != blocks.cend(); ++it)
        exterior.insert(it.key());
    }
    classified = true;
  }
  bool allowed(vtkIdType id, int mode) const {
    return mode == 2 || (mode == 0) == exterior.contains(id);
  }

  struct Hit {
    qint64 tag;
    QPointF pixel;
    double depth;
  };
  // Reuse the projected positions for hover, clicks and drag selection.
  // Avoid a full mesh traversal on each mouse move.
  QHash<QPair<int, int>, QList<Hit>> buckets;
  vtkMTimeType cameraStamp = 0;
  QSize screen;
  static constexpr int bin = 24;
  void project(QWidget *view, vtkRenderer *renderer) {
    auto camera = renderer->GetActiveCamera();
    if (screen == view->size() && cameraStamp == camera->GetMTime())
      return;
    buckets.clear();
    screen = view->size();
    auto matrix = camera->GetCompositeProjectionTransformMatrix(
        renderer->GetTiledAspectRatio(), 0, 1);
    for (auto it = ids.cbegin(); it != ids.cend(); ++it) {
      if (it.value() < 0)
        continue;
      double world[4], clip[4];
      mesh->GetPoint(it.value(), world);
      world[3] = 1;
      matrix->MultiplyPoint(world, clip);
      if (clip[3] <= 0 || clip[2] < 0 || clip[2] > clip[3])
        continue;
      QPointF pixel((1 + clip[0] / clip[3]) * screen.width() / 2,
                    (1 - clip[1] / clip[3]) * screen.height() / 2);
      if (view->rect().contains(pixel.toPoint()))
        buckets[{int(pixel.x()) / bin, int(pixel.y()) / bin}].append(
            {it.key(), pixel, clip[2] / clip[3]});
    }
    cameraStamp = camera->GetMTime();
  }
  QList<Hit> nearCursor(QPoint pos, int mode) const {
    QList<Hit> hits;
    for (int x = pos.x() / bin - 1; x <= pos.x() / bin + 1; ++x)
      for (int y = pos.y() / bin - 1; y <= pos.y() / bin + 1; ++y) {
        auto b = buckets.constFind({x, y});
        if (b == buckets.cend())
          continue;
        for (const auto &hit : *b) {
          auto d = hit.pixel - pos;
          if (qAbs(d.x()) <= 8 && qAbs(d.y()) <= 8 &&
              allowed(ids.value(hit.tag), mode))
            hits.append(hit);
        }
      }
    std::sort(hits.begin(), hits.end(), [&](const Hit &a, const Hit &b) {
      if (a.depth != b.depth)
        return a.depth < b.depth;
      auto da = (a.pixel - pos).manhattanLength(),
           db = (b.pixel - pos).manhattanLength();
      return da == db ? a.tag < b.tag : da < db;
    });
    return hits;
  }
  QList<Hit> candidates;
  MeshFeaturePicker edgePicker;
  void previewEdge(QWidget *view, int delta, bool hover = false) {
    edgePicker.preview(
        view, "loadEdgeHint",
        [this](vtkIdType, vtkIdType node) {
          auto block = blocks.value(node);
          return block.isEmpty() ? QString("共享边") : block;
        },
        delta, hover);
  }
  int current = 0;
  QPointer<CaeNodeOutline> circles;
  QPointer<QLabel> hint;
  QPointer<QWidget> prompt;
  QPointer<QComboBox> method;
  QPointer<QDoubleSpinBox> angle;
  std::unique_ptr<MeshSurfaceSelection> surface;
  double direction[3]{};
  int location = 0;
  void preview(QWidget *view, const QList<Hit> &hits, bool all) {
    if (hits.isEmpty()) {
      hideHint();
      return;
    }
    if (!circles) {
      circles = new CaeNodeOutline(view);
      hint = new QLabel(view);
      hint->setObjectName("loadNodeHint");
      hint->setAttribute(Qt::WA_TransparentForMouseEvents);
      hint->setStyleSheet("background:#123853;color:white;padding:4px;border:"
                          "1px solid #85d6ef;");
    }
    circles->setGeometry(view->rect());
    circles->path.clear();
    circles->path.setFillRule(Qt::WindingFill);
    const auto &hit = hits.at(current);
    if (all) {
      for (const auto &item : hits)
        circles->path.addEllipse(item.pixel, 9, 9);
    } else
      circles->path.addEllipse(hit.pixel, 9, 9);
    double xyz[3];
    mesh->GetPoint(ids.value(hit.tag), xyz);
    auto text = QString("节点 %1  (%2, %3, %4)")
                    .arg(hit.tag)
                    .arg(xyz[0])
                    .arg(xyz[1])
                    .arg(xyz[2]);
    if (cycling() && method && method->currentIndex() > 0) {
      auto region = blocks.value(ids.value(hit.tag));
      text += region.isEmpty() ? " · 共享节点" : " · " + region;
    }
    if (all)
      text = QString("…  %1 个候选").arg(hits.size());
    else if (cycling())
      text = QString("%1 / %2   ").arg(current + 1).arg(hits.size()) + text;
    hint->setText(text);
    hint->adjustSize();
    hint->move(qBound(0, int(hit.pixel.x()) + 14,
                      qMax(0, view->width() - hint->width())),
               qMax(0, int(hit.pixel.y()) - hint->height() - 9));
    circles->show();
    circles->update();
    hint->show();
    hint->raise();
  }
  void hideHint() {
    if (hint)
      hint->hide();
    if (circles)
      circles->hide();
  }

public:
  ~CaeLoadNodes() {
    cancelDrag();
    clearChoice();
    delete hint.data();
    delete circles.data();
  }
  bool cycling() const { return !candidates.empty() || edgePicker.cycling(); }
  void leave() {
    if (!cycling()) {
      edgePicker.reset();
      hideHint();
    }
  }
  void clearChoice() {
    edgePicker.reset();
    candidates.clear();
    current = 0;
    hideHint();
    if (prompt)
      prompt->hide();
  }
  void cycle(QWidget *view, int delta) {
    if (!cycling())
      return;
    if (edgePicker.cycling()) {
      previewEdge(view, delta);
      return;
    }
    current = (current + delta + candidates.size()) % candidates.size();
    preview(view, candidates, false);
  }
  void accept(QLineEdit *field, QString &message) {
    if (!cycling())
      return;
    if (edgePicker.cycling()) {
      if (!edgePicker.valid()) {
        clearChoice();
        message = "视角已变化，请重新选择特征边";
        return;
      }
      auto hits = edgePicker.resolve(*surface, mesh, angle->value(), false);
      clearChoice();
      applyExpansion(hits, field, message);
      return;
    }
    auto tag = candidates.at(current).tag;
    clearChoice();
    applyNode(tag, field, message, true);
  }
  void setPrompt(QWidget *row, QComboBox *mode, QDoubleSpinBox *limit) {
    prompt = row;
    method = mode;
    angle = limit;
  }

  bool cancelDrag() {
    bool active = !band.isNull();
    delete band.data();
    polygon.clear();
    finishing = false;
    return active;
  }
  CaeLoadNodes(vtkUnstructuredGrid *grid,
               const QMap<vtkActor *, QString> &regions, const QString &filter,
               const QString &hash, const QList<int> &tagsForRegion)
      : mesh(grid), digest(hash), physicalTags(tagsForRegion) {
    auto tags = grid->GetPointData()->GetArray("node_tag");
    if (!tags)
      return;
    picker->PickFromListOn();
    for (auto it = regions.cbegin(); it != regions.cend(); ++it) {
      if (!filter.isEmpty() && it.value() != filter)
        continue;
      picker->AddPickList(it.key());
      auto cells = it.key()->GetMapper()->GetInput();
      for (vtkIdType i = 0; i < cells->GetNumberOfCells(); ++i) {
        auto points = cells->GetCell(i)->GetPointIds();
        for (vtkIdType j = 0; j < points->GetNumberOfIds(); ++j) {
          auto id = points->GetId(j);
          auto prior = blocks.find(id);
          if (prior == blocks.end()) {
            blocks.insert(id, it.value());
            auto tag = qint64(tags->GetTuple1(id));
            if (tag > 0)
              ids.insert(tag, ids.contains(tag) ? -1 : id);
          } else if (prior.value() != it.value()) {
            // A user must explicitly choose the block at a shared node.
            prior.value().clear();
          }
        }
      }
    }
  }
  vtkActor *actor() const { return marker; }
  void drawEdges(vtkActor *actor) {
    if (!surface)
      surface = std::make_unique<MeshSurfaceSelection>(mesh, physicalTags);
    surface->drawEdges(mesh, actor);
  }
  bool matches(vtkUnstructuredGrid *grid, const QString &hash) const {
    return mesh == grid && !hash.isEmpty() && digest == hash;
  }
  QVariantMap resolve(const QString &text, bool highlight = false) const {
    QVariantMap result;
    vtkNew<vtkUnstructuredGrid> points;
    points->SetPoints(mesh->GetPoints());
    points->Allocate();
    for (auto &key : text.simplified().split(' ', Qt::SkipEmptyParts)) {
      auto tag = key.toLongLong();
      auto id = ids.value(tag, -1);
      if (id < 0 || QString::number(tag) != key || blocks.value(id).isEmpty() ||
          result.contains(key)) {
        result.clear();
        break;
      }
      double x[3];
      mesh->GetPoint(id, x);
      auto location = QString("%1 %2 %3")
                          .arg(x[0], 0, 'g', 17)
                          .arg(x[1], 0, 'g', 17)
                          .arg(x[2], 0, 'g', 17);
      result.insert(
          key, QVariantMap{{"block", blocks.value(id)}, {"point", location}});
      if (highlight)
        points->InsertNextCell(VTK_VERTEX, 1, &id);
    }
    if (highlight) {
      vtkNew<vtkDataSetMapper> mapper;
      mapper->SetInputData(points);
      mapper->ScalarVisibilityOff();
      marker->SetMapper(mapper);
      marker->PickableOff();
      marker->GetProperty()->SetPointSize(15);
      marker->GetProperty()->SetRenderPointsAsSpheres(true);
      marker->GetProperty()->SetColor(1., .08, .12);
      marker->GetProperty()->SetAmbient(1.);
      marker->SetVisibility(!result.isEmpty());
    }
    return result;
  }
  // Return true when this gesture belongs to the selection tool.
  bool handle(QWidget *view, vtkRenderer *renderer, QMouseEvent *event,
              QLineEdit *field, QString &message, const CaeNodeTools &tools) {
    auto pos = event->position().toPoint();
    auto type = event->type();
    bool press = type == QEvent::MouseButtonPress;
    bool release = type == QEvent::MouseButtonRelease;
    bool left = event->button() == Qt::LeftButton;
    bool middle = event->button() == Qt::MiddleButton;
    if (release && middle && finishing) {
      finishing = false;
      return true;
    }
    if (cycling() && (screen != view->size() ||
                      cameraStamp != renderer->GetActiveCamera()->GetMTime())) {
      clearChoice();
      message = "视角已变化，请重新选择节点";
      return true;
    }
    if (cycling()) {
      if (press && middle) {
        accept(field, message);
        finishing = true;
      } else if (press && event->button() == Qt::RightButton && prompt) {
        auto menu = new QMenu(prompt);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        for (auto b : prompt->findChildren<QPushButton *>())
          menu->addAction(b->text(), b, &QPushButton::click);
        menu->popup(event->globalPosition().toPoint());
      }
      return true;
    }
    int mode = tools.location->currentIndex();
    if (!band && type == QEvent::MouseMove &&
        event->buttons() == Qt::NoButton) {
      if (mode != 2)
        classify();
      project(view, renderer);
      const auto nearby = nearCursor(pos, mode);
      edgePicker.reset();
      if (nearby.empty() && mode != 1 && method &&
          method->currentIndex() == 2 && !tools.closest->isChecked() &&
          surface) {
        hideHint();
        edgePicker.scan(*surface, mesh, view, renderer, pos, angle->value());
        previewEdge(view, 0, true);
        return false;
      }
      preview(view, nearby, nearby.size() > 1 && !tools.closest->isChecked());
      return false;
    }
    if (press && left && polygon.isEmpty()) {
      hideHint();
      edgePicker.reset();
      cancelDrag();
      origin = pos;
      keys = event->modifiers();
      band = new CaeNodeOutline(view);
      return true;
    }
    if (!band)
      return false;
    const bool drag =
        !polygon.isEmpty() ||
        (pos - origin).manhattanLength() >= QApplication::startDragDistance();
    auto &path = band->path;
    if (polygon.size() < 3 && !polygon.empty() && press && middle) {
      finishing = true;
      message = "多边形至少需要三个顶点，请继续单击添加顶点";
      return true;
    }
    path.clear();
    if (!polygon.isEmpty()) {
      if (press && middle) {
        finishing = true;
      } else if (press && left) {
        if (pos != polygon.last())
          polygon << pos;
      } else if (type != QEvent::MouseMove && !(release && left))
        return false;
      path.addPolygon(polygon);
      if (type == QEvent::MouseMove)
        path.lineTo(pos);
      path.closeSubpath();
      if (!(press && middle)) {
        band->update();
        message = type == QEvent::MouseMove
                      ? QString()
                      : QString("已选 %1 个顶点 · 单击续点，中键闭合，Esc 放弃")
                            .arg(polygon.size());
        return true;
      }
      if (path.simplified().isEmpty()) {
        message = "多边形没有面积，请继续添加顶点或按 Esc 放弃";
        return true;
      }
    } else {
      if (tools.shape->currentIndex() == 1) {
        double radius = QLineF(origin, pos).length();
        path.addEllipse(origin, radius, radius);
      } else if (tools.shape->currentIndex() == 2) {
        path.moveTo(origin);
        path.lineTo(pos);
      } else
        path.addRect(QRectF(origin, pos).normalized());
      if (type == QEvent::MouseMove) {
        band->setVisible(drag);
        band->update();
        return true;
      }
      if (!release || !left)
        return false;
      if (drag && tools.shape->currentIndex() == 2) {
        polygon << origin << pos;
        band->show();
        band->update();
        message = "单击添加其余顶点，中键闭合多边形，Esc 放弃";
        return true;
      }
    }
    const auto area = path;
    QPainterPathStroker stroke;
    // A node has zero geometric extent. Include the painted contour in
    // crossing tests so rounding to logical pixels does not lose the edge.
    stroke.setWidth(3.);
    const auto edge = stroke.createStroke(area);
    const int rule = tools.rule->currentIndex();
    delete band.data();
    polygon.clear();
    if (mode != 2)
      classify();
    project(view, renderer);
    QSet<qint64> hits;
    location = mode;
    renderer->GetActiveCamera()->GetDirectionOfProjection(direction);
    if (drag) {
      for (auto it = buckets.cbegin(); it != buckets.cend(); ++it)
        for (const auto &hit : *it) {
          if (!allowed(ids.value(hit.tag), mode))
            continue;
          bool crossing = edge.contains(hit.pixel);
          bool match = crossing ? (rule == 1 || rule == 2 || rule == 3)
                       : area.contains(hit.pixel) ? rule <= 1
                                                  : rule >= 3;
          if (match)
            hits.insert(hit.tag);
        }
    } else {
      auto nearby = nearCursor(pos, mode);
      if (nearby.size() > 1 && !tools.closest->isChecked() && prompt) {
        candidates = nearby;
        prompt->show();
        prompt->window()->adjustSize();
        cycle(view, 0);
        message =
            "候选节点重叠。上一个或下一个切换，确定或中键选定，Esc 放弃。";
        return true;
      }
      if (nearby.size() > 1 && method && method->currentIndex() > 0) {
        // Projected ties at exactly the same depth can represent two
        // different instances. A tag sort must not choose the load target.
        const auto &first = nearby.first();
        for (const auto &candidate : nearby) {
          if (candidate.tag == first.tag)
            continue;
          if (std::abs(first.depth - candidate.depth) < 1.e-10 &&
              (candidate.pixel - first.pixel).manhattanLength() < 1.e-5) {
            message = "同位置有多个节点，请指定区域或关闭最近优先后确认候选";
            return true;
          }
        }
      }
      if (!nearby.empty())
        hits.insert(nearby.first().tag);
    }
    if (!drag && (hits.isEmpty() || tools.closest->isChecked()) && method &&
        method->currentIndex() == 2 && mode != 1) {
      if (!surface)
        surface = std::make_unique<MeshSurfaceSelection>(mesh, physicalTags);
      const auto count =
          edgePicker.scan(*surface, mesh, view, renderer, pos, angle->value());
      if (!tools.closest->isChecked() && !count) {
        message = "未命中特征边，请靠近边段或调整角度";
        return true;
      }
      if (!tools.closest->isChecked() && count) {
        if (count == 1) {
          applyExpansion(
              edgePicker.resolve(*surface, mesh, angle->value(), false), field,
              message);
          edgePicker.reset();
        } else {
          prompt->show();
          prompt->window()->adjustSize();
          previewEdge(view, 0);
          message = "切换候选边，确定或中键选定，Esc 放弃。";
        }
        return true;
      }
      if (edgePicker.tied()) {
        message = "此处有重合边或等深近邻，请指定区域或关闭最近优先后确认候选";
        return true;
      }
    }
    // A click inside a coarse element can be farther than eight logical
    // pixels from its nearest vertex. Snap on that face as for a moment.
    if (!drag && hits.isEmpty()) {
      auto size = renderer->GetSize();
      if (picker->Pick(double(pos.x()) * size[0] / view->width(),
                       size[1] - 1 - double(pos.y()) * size[1] / view->height(),
                       0, renderer)) {
        if (method && method->currentIndex() == 2 && picker->GetDataSet() &&
            picker->GetCellId() >= 0) {
          if (!surface)
            surface =
                std::make_unique<MeshSurfaceSelection>(mesh, physicalTags);
          auto camera = renderer->GetActiveCamera();
          const auto hit = picker->GetPickPosition();
          const double height =
              camera->GetParallelProjection()
                  ? 2 * camera->GetParallelScale()
                  : 2 *
                        std::sqrt(vtkMath::Distance2BetweenPoints(
                            hit, camera->GetPosition())) *
                        std::tan(vtkMath::RadiansFromDegrees(
                            camera->GetViewAngle() * .5));
          const auto result = surface->fromSegment(
              mesh, picker->GetDataSet()->GetCell(picker->GetCellId()), hit,
              8 * height / view->height(), angle->value());
          applyExpansion(result, field, message);
          return true;
        }
        auto id = picker->GetPointId();
        if (id >= 0 && blocks.contains(id) && allowed(id, mode)) {
          auto tag =
              qint64(mesh->GetPointData()->GetArray("node_tag")->GetTuple1(id));
          if (ids.value(tag, -1) == id)
            hits.insert(tag);
        }
      }
    }
    if (!drag && !hits.empty())
      applyNode(*hits.cbegin(), field, message);
    else
      applyHits(hits, field, message);
    return true;
  }

private:
  void applyNode(qint64 tag, QLineEdit *field, QString &message,
                 bool confirmed = false) {
    const int m = method ? method->currentIndex() : 0;
    if (!m) {
      applyHits({tag}, field, message);
      return;
    }
    if (!surface)
      surface = std::make_unique<MeshSurfaceSelection>(mesh, physicalTags);
    const auto result = surface->fromNode(mesh, ids.value(tag, -1), m == 2,
                                          angle->value(), direction, confirmed);
    applyExpansion(result, field, message);
  }
  void applyExpansion(const MeshSurfaceSelection::Selection &result,
                      QLineEdit *field, QString &message) {
    if (result.overlapping) {
      message = "此处有重合边，请先指定区域或逐个确认节点";
      return;
    }
    if (result.nonManifold) {
      message = "此边连接两个以上的面，请先指定区域";
      return;
    }
    auto labels = mesh->GetPointData()->GetArray("node_tag");
    QSet<qint64> hits;
    for (auto id : result.nodes) {
      auto label = qint64(labels->GetTuple1(id));
      if (ids.value(label, -1) == id && allowed(id, location)) {
        if (blocks.value(id).isEmpty()) {
          message = "扩选包含共享节点，请先指定区域";
          return;
        }
        hits.insert(label);
      }
    }
    if (hits.empty()) {
      message = method->currentIndex() == 2
                    ? "未命中唯一特征边，请点选边段或调整角度"
                    : "请点选外表面节点";
      return;
    }
    applyHits(hits, field, message);
  }
  void applyHits(const QSet<qint64> &hits, QLineEdit *field, QString &message) {
    if (hits.isEmpty()) {
      if (!(keys & (Qt::ShiftModifier | Qt::ControlModifier))) {
        field->clear();
        message = "已清空选区，请点选或拖选节点";
      } else
        message = "未命中节点，保留原选区";
      return;
    }
    QSet<qint64> selected;
    if (keys & (Qt::ControlModifier | Qt::ShiftModifier))
      for (const auto &value :
           field->text().simplified().split(' ', Qt::SkipEmptyParts))
        selected.insert(value.toLongLong());
    if (keys & Qt::ControlModifier)
      selected.subtract(hits);
    else
      selected.unite(hits);
    auto list = selected.values();
    std::sort(list.begin(), list.end());
    QStringList labels;
    for (auto tag : list)
      labels << QString::number(tag);
    auto text = labels.join(' ');
    if (text.size() > field->maxLength()) {
      message = "选区超过编号栏容量，请缩小范围或改用已有集合";
      return;
    }
    field->setText(text);
    if (!list.empty() && resolve(text).isEmpty())
      message = "共享节点需先指定所属实体，请在区域中选择";
    else
      message = QString("已选节点 %1 个 · Shift 追加，Ctrl 移除，中键完成")
                    .arg(list.size());
    return;
  }
};
} // namespace gmp
