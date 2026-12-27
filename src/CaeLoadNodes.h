#pragma once

#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QSet>
#include <QToolBar>
#include <QVariantMap>
#include <algorithm>
#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkCellPicker.h>
#include <vtkDataSetMapper.h>
#include <vtkMatrix4x4.h>
#include <vtkPointData.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkUnstructuredGrid.h>

namespace gmp {
class CaeNodeTools : public QToolBar {
public:
  QComboBox *shape = new QComboBox(this), *rule = new QComboBox(this);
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

public:
  ~CaeLoadNodes() { cancelDrag(); }
  bool cancelDrag() {
    bool active = !band.isNull();
    delete band.data();
    polygon.clear();
    finishing = false;
    return active;
  }
  CaeLoadNodes(vtkUnstructuredGrid *grid,
               const QMap<vtkActor *, QString> &regions, const QString &filter,
               const QString &hash)
      : mesh(grid), digest(hash) {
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
    if (press && left && polygon.isEmpty()) {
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
    path.clear();
    if (!polygon.isEmpty()) {
      if (press && middle) {
        finishing = true;
        if (polygon.size() < 3) {
          message = "多边形至少需要三个顶点，请继续单击添加顶点";
          return true;
        }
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
    // Project once per gesture in logical pixels, independent of Retina scale.
    auto matrix =
        renderer->GetActiveCamera()->GetCompositeProjectionTransformMatrix(
            renderer->GetTiledAspectRatio(), 0, 1);
    QSet<qint64> hits;
    double nearest = 100., depth = 2.;
    for (auto it = ids.cbegin(); it != ids.cend(); ++it) {
      if (it.value() < 0)
        continue;
      double world[4], clip[4];
      mesh->GetPoint(it.value(), world);
      world[3] = 1;
      matrix->MultiplyPoint(world, clip);
      if (clip[3] <= 0 || clip[2] < 0 || clip[2] > clip[3])
        continue;
      QPointF pixel((1 + clip[0] / clip[3]) * view->width() / 2,
                    (1 - clip[1] / clip[3]) * view->height() / 2);
      if (drag) {
        if (!view->rect().contains(pixel.toPoint()))
          continue;
        bool crossing = edge.contains(pixel);
        bool match = crossing ? (rule == 1 || rule == 2 || rule == 3)
                     : area.contains(pixel) ? rule <= 1
                                            : rule >= 3;
        if (match)
          hits.insert(it.key());
      } else {
        auto diff = pixel - pos;
        double d = QPointF::dotProduct(diff, diff);
        auto z = clip[2] / clip[3];
        if (d < nearest || (d == nearest && z < depth)) {
          hits = {it.key()};
          nearest = d;
          depth = z;
        }
      }
    }
    // A click inside a coarse element can be farther than ten logical
    // pixels from its nearest vertex. Snap on that face as for a moment.
    if (!drag && hits.isEmpty()) {
      auto size = renderer->GetSize();
      if (picker->Pick(double(pos.x()) * size[0] / view->width(),
                       size[1] - 1 - double(pos.y()) * size[1] / view->height(),
                       0, renderer)) {
        auto id = picker->GetPointId();
        if (id >= 0 && blocks.contains(id)) {
          auto tag =
              qint64(mesh->GetPointData()->GetArray("node_tag")->GetTuple1(id));
          if (ids.value(tag, -1) == id)
            hits.insert(tag);
        }
      }
    }
    if (hits.isEmpty()) {
      if (!(keys & (Qt::ShiftModifier | Qt::ControlModifier))) {
        field->clear();
        message = "已清空选区，请点选或拖选节点";
      } else
        message = "未命中节点，保留原选区";
      return true;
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
      return true;
    }
    field->setText(text);
    if (!list.empty() && resolve(text).isEmpty())
      message = "共享节点需先指定所属实体，请在区域中选择";
    else
      message = QString("已选节点 %1 个 · Shift 追加，Ctrl 移除，中键完成")
                    .arg(list.size());
    return true;
  }
};
} // namespace gmp
