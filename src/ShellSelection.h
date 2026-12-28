#pragma once
#include "ShellPickWindow.h"
#include <QMap>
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
  vtkSmartPointer<vtkStaticCellLocator> locator, solid;
  vtkMTimeType cameraStamp = 0;
  QSize viewport;
  void setOccluder(vtkPolyData *surface) {
    solid = vtkSmartPointer<vtkStaticCellLocator>::New();
    solid->SetDataSet(surface);
  }
  QList<int> preview, candidates;
  int index = 0;
  QPolygonF polygon;
  Qt::KeyboardModifiers modifiers{};

  void setSurface(vtkPolyData *surface) {
    locator = vtkSmartPointer<vtkStaticCellLocator>::New();
    locator->SetDataSet(surface);
    solid = nullptr;
    preview.clear();
    candidates.clear();
    polygon.clear();
  }
  QList<int> hits(vtkRenderer *renderer, QSize size, QPointF point,
                  bool closest) const {
    QList<int> result;
    if (!locator || size.isEmpty() || !renderer->GetSize()[0] ||
        !renderer->GetSize()[1])
      return result;
    auto mesh = vtkPolyData::SafeDownCast(locator->GetDataSet());
    auto labels = mesh->GetCellData()->GetArray("shellLabel");
    ShellPickWindow window(renderer, size, point);
    vtkNew<vtkIdList> cells;
    window.collect(locator, cells);
    QMap<int, ShellPickWindow::Hit> best;
    for (vtkIdType i = 0; i < cells->GetNumberOfIds(); i++) {
      auto cell = cells->GetId(i);
      auto hit = window.test(mesh, cell);
      if (!std::isfinite(hit.distance2))
        continue;
      int id = int(labels->GetTuple1(cell));
      auto it = best.constFind(id);
      if (it != best.cend() &&
          (it->distance2 < hit.distance2 ||
           (it->distance2 == hit.distance2 && it->z <= hit.z)))
        continue;
      if (closest && window.occluded(solid, hit))
        continue;
      best[id] = hit;
    }
    result = best.keys();
    // The keys start in label order. Preserve it within each group of
    // coincident hits, without silently choosing a label for the user.
    std::stable_sort(result.begin(), result.end(), [&](int a, int b) {
      return best.constFind(a)->rank() < best.constFind(b)->rank();
    });
    if (closest && !result.empty()) {
      const auto front = best.constFind(result.first())->rank();
      while (best.constFind(result.last())->rank() != front)
        result.removeLast();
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
