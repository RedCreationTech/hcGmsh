#pragma once

#include <QApplication>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPointer>
#include <QRubberBand>
#include <QSet>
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
// A draft belongs to the load editor, never to the mesh's physical groups.
// All region overlays use the same point IDs as the underlying mesh.
class CaeLoadNodes {
  vtkSmartPointer<vtkUnstructuredGrid> mesh;
  vtkSmartPointer<vtkActor> marker = vtkSmartPointer<vtkActor>::New();
  QHash<qint64, vtkIdType> ids;
  QHash<vtkIdType, QString> blocks;
  vtkSmartPointer<vtkCellPicker> picker = vtkSmartPointer<vtkCellPicker>::New();
  QPointer<QRubberBand> band;
  QPoint origin;
  Qt::KeyboardModifiers keys;
  QString digest;

public:
  ~CaeLoadNodes() { delete band.data(); }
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
              QLineEdit *field, QString &message) {
    auto pos = event->position().toPoint();
    if (event->type() == QEvent::MouseButtonPress &&
        event->button() == Qt::LeftButton) {
      origin = pos;
      keys = event->modifiers();
      delete band.data();
      band = new QRubberBand(QRubberBand::Rectangle, view);
      band->setAttribute(Qt::WA_TransparentForMouseEvents);
      return true;
    }
    if (!band)
      return false;
    const auto rect = QRect(origin, pos).normalized();
    const bool drag =
        (pos - origin).manhattanLength() >= QApplication::startDragDistance();
    if (event->type() == QEvent::MouseMove) {
      band->setGeometry(rect);
      band->setVisible(drag);
      return true;
    }
    if (event->type() != QEvent::MouseButtonRelease ||
        event->button() != Qt::LeftButton)
      return false;
    delete band.data();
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
        if (rect.contains(pixel.toPoint()))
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
      message = "未命中节点，请重新点选或拖框";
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
