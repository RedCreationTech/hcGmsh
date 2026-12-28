#pragma once
#include <QPainterPath>
#include <QPolygonF>
#include <QSet>
#include <vtkCellData.h>
#include <vtkGenericCell.h>
#include <vtkIdList.h>
#include <vtkPoints.h>
#include <vtkPolyData.h>
#include <vtkStaticCellLocator.h>

namespace gmp {
// Query the surface actually drawn, including the curved elements' display
// triangles. The context volume and its edges are not selectable shells.
struct ShellSelection {
  vtkSmartPointer<vtkStaticCellLocator> locator;
  QList<int> preview, candidates;
  int index = 0;
  QPolygonF polygon;
  Qt::KeyboardModifiers modifiers{};

  void setSurface(vtkPolyData *surface) {
    locator = vtkSmartPointer<vtkStaticCellLocator>::New();
    locator->SetDataSet(surface);
    preview.clear();
    candidates.clear();
    polygon.clear();
  }
  QList<int> hits(const double *nearPoint, const double *farPoint) const {
    QList<int> result;
    if (!locator)
      return result;
    vtkNew<vtkGenericCell> cell;
    vtkNew<vtkIdList> ids;
    vtkNew<vtkPoints> points;
    // Passing a cell requests actual intersections in depth order, not
    // just bounding boxes. Adjacent display triangles share a parent ID.
    locator->IntersectWithLine(nearPoint, farPoint, 0., points, ids, cell);
    auto labels = locator->GetDataSet()->GetCellData()->GetArray("shellLabel");
    QSet<int> seen;
    for (vtkIdType i = 0; i < ids->GetNumberOfIds(); ++i) {
      const int id = int(labels->GetTuple1(ids->GetId(i)));
      if (!seen.contains(id)) {
        seen.insert(id);
        result.append(id);
      }
    }
    return result;
  }
  QPainterPath outline(int shape, QPointF a, QPointF b) const {
    QPainterPath path;
    if (shape == 2) {
      if (polygon.isEmpty()) {
        path.moveTo(a);
        path.lineTo(b);
      } else {
        path.addPolygon(polygon);
        path.lineTo(b);
        path.closeSubpath();
      }
    } else if (shape == 1) {
      const auto radius = QLineF(a, b).length();
      path.addEllipse(a, radius, radius);
    } else {
      path.addRect(QRectF(a, b).normalized());
    }
    return path;
  }
  // A small region entirely within a face also crosses its projection.
  static bool matches(const QPainterPath &area, const QPolygonF &boundary,
                      int rule) {
    QPainterPath face;
    face.addPolygon(boundary);
    face.closeSubpath();
    if (area.contains(face))
      return rule <= 1;
    if (area.intersects(face))
      return rule >= 1 && rule <= 3;
    return rule >= 3;
  }
};
} // namespace gmp
