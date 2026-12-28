#pragma once

#include "MeshSurfaceSelection.h"
#include <QLabel>
#include <QPainter>
#include <QPointer>
#include <vtkCamera.h>
#include <vtkMatrix4x4.h>
#include <vtkPointData.h>
#include <vtkRenderer.h>
#include <vtkWeakPointer.h>

namespace gmp {
// Unlike a cell pick, cycling needs all ridges under the cursor, including
// occluded ones. Keep this preview separate from the committed selection.
class MeshFeaturePicker {
  struct Pick {
    int edge;
    vtkIdType cell;
    QList<vtkIdType> nodes;
    QStringList labels;
    QPolygonF line;
    QPointF closestPoint;
    double depth, distance2, parameter = 0;
  };
  struct Overlay : QWidget {
    QLabel *hint;
    QList<QPolygonF> lines;
    Overlay(QWidget *view, const QString &name)
        : QWidget(view), hint(new QLabel(this)) {
      setAttribute(Qt::WA_TransparentForMouseEvents);
      hint->setObjectName(name);
      hint->setStyleSheet("background:#123853;color:white;padding:4px;border:"
                          "1px solid #85d6ef;");
    }
    void paintEvent(QPaintEvent *) override {
      QPainter p(this);
      p.setRenderHint(QPainter::Antialiasing);
      for (const auto &line : lines) {
        p.setPen(QPen(QColor("#173452"), 6));
        p.drawPolyline(line);
        p.setPen(QPen(QColor("#ffbf24"), 3));
        p.drawPolyline(line);
        p.setBrush(Qt::white);
        p.drawEllipse(line.first(), 4, 4);
        if (line.size() > 2)
          p.drawEllipse(line.at(line.size() / 2), 4, 4);
        p.drawEllipse(line.last(), 4, 4);
      }
    }
  };
  QPointer<Overlay> overlay;
  QList<Pick> hits;
  int current = -1;
  bool branch = false;
  vtkWeakPointer<vtkCamera> camera;
  vtkMTimeType stamp = 0;
  QSize size;

public:
  ~MeshFeaturePicker() { delete overlay.data(); }
  bool cycling() const { return current >= 0; }
  bool valid() const {
    return cycling() && overlay && camera && camera->GetMTime() == stamp &&
           overlay->parentWidget()->size() == size;
  }
  void reset() {
    if (overlay)
      overlay->hide();
    current = -1;
    branch = false;
    hits.clear();
  }
  // Two parallel rims can have different node IDs and coordinates, but
  // still be indistinguishable at the current zoom. Never weld them.
  bool nonManifold() const { return branch; }
  bool tied(const MeshSurfaceSelection &graph,
            vtkUnstructuredGrid *mesh) const {
    if (!hits.isEmpty() &&
        graph.coincident(mesh, hits.first().edge, hits.first().parameter))
      return true;
    if (hits.size() < 2)
      return false;
    const auto &a = hits.first();
    for (int i = 1; i < hits.size(); ++i) {
      const auto &b = hits[i];
      if (b.depth - a.depth > 1.e-9)
        break;
      // Consecutive segments of the same ridge meet at a mesh node.
      if (a.nodes.contains(b.nodes[0]) || a.nodes.contains(b.nodes[1]))
        continue;
      if (QLineF(a.closestPoint, b.closestPoint).length() <= 1.5)
        return true;
    }
    return false;
  }
  int scan(const MeshSurfaceSelection &graph, vtkUnstructuredGrid *mesh,
           QWidget *view, vtkRenderer *renderer, QPointF pos, double degrees) {
    reset();
    if (graph.edges.isEmpty())
      return 0;
    size = view->size();
    if (size.isEmpty())
      return 0;
    camera = renderer->GetActiveCamera();
    auto matrix = camera->GetCompositeProjectionTransformMatrix(
        renderer->GetTiledAspectRatio(), 0, 1);
    stamp = camera->GetMTime();
    // Query the shared edge locator with the world bounds of an eight
    // logical pixel pick frustum. Then test the actual displayed polyline.
    constexpr double radius = 8;
    vtkNew<vtkMatrix4x4> inv;
    vtkMatrix4x4::Invert(matrix, inv);
    double bounds[6];
    for (int j = 0; j < 3; ++j) {
      bounds[2 * j] = std::numeric_limits<double>::max();
      bounds[2 * j + 1] = -bounds[2 * j];
    }
    for (double x : {pos.x() - radius, pos.x() + radius})
      for (double y : {pos.y() - radius, pos.y() + radius})
        for (double z : {0., 1.}) {
          double clip[] = {2 * x / size.width() - 1, 1 - 2 * y / size.height(),
                           z, 1},
                 world[4];
          inv->MultiplyPoint(clip, world);
          if (!world[3])
            return 0;
          for (int j = 0; j < 3; ++j) {
            double val = world[j] / world[3];
            bounds[2 * j] = std::min(bounds[2 * j], val);
            bounds[2 * j + 1] = std::max(bounds[2 * j + 1], val);
          }
        }
    vtkNew<vtkIdList> candidates;
    graph.edgeLocator(mesh)->FindCellsWithinBounds(bounds, candidates);
    for (vtkIdType i = 0; i < candidates->GetNumberOfIds(); ++i) {
      const int k = int(candidates->GetId(i));
      const auto &e = graph.edges[k];
      if (e.faces.size() <= 2 && e.fold <= degrees + graph.eps)
        continue;
      Pick hit{k,       graph.faces[e.faces.first()].cell,
               e.nodes, {},
               {},      {},
               0,       radius * radius};
      bool found = false;
      double previous = 0, previousW = 0;
      MeshSurfaceSelection::Arc arc(mesh, e.nodes);
      const int count = graph.segments(arc, e.nodes);
      hit.line.reserve(count + 1);
      for (int j = 0; j <= count; ++j) {
        const auto sample = arc.point(double(j) / count);
        double p[] = {sample.v[0], sample.v[1], sample.v[2], 1.}, clip[4];
        matrix->MultiplyPoint(p, clip);
        if (clip[3] <= 0) {
          found = false;
          break;
        }
        const QPointF b((1 + clip[0] / clip[3]) * size.width() * .5,
                        (1 - clip[1] / clip[3]) * size.height() * .5);
        const double depth = clip[2] / clip[3];
        if (j) {
          QPointF a = hit.line.last(), d = b - a;
          double dd = QPointF::dotProduct(d, d);
          if (dd > 1.e-8) {
            double t = std::clamp(QPointF::dotProduct(pos - a, d) / dd, 0., 1.);
            auto nearPoint = a + t * d, delta = pos - nearPoint;
            double dist = QPointF::dotProduct(delta, delta);
            double z = previous + t * (depth - previous);
            if (dist <= hit.distance2 && z >= 0 && z <= 1) {
              found = true;
              hit.closestPoint = nearPoint;
              hit.distance2 = dist;
              hit.depth = z;
              // Depth after division is affine on screen. Recover the
              // original edge parameter with perspective-correct weights.
              const double u =
                  t * previousW / ((1 - t) * clip[3] + t * previousW);
              hit.parameter = (j - 1 + u) / count;
            }
          }
        }
        previous = depth;
        previousW = clip[3];
        hit.line << b;
      }
      if (found && e.faces.size() > 2) {
        branch = true;
        continue;
      }
      if (found) {
        if (auto tags = mesh->GetPointData()->GetArray("node_tag")) {
          for (auto node : e.nodes)
            hit.labels << QString::number(qint64(tags->GetTuple1(node)));
          std::sort(hit.labels.begin(), hit.labels.end(),
                    [](const QString &a, const QString &b) {
                      return a.toLongLong() < b.toLongLong();
                    });
        }
        hits << hit;
      }
    }
    std::sort(hits.begin(), hits.end(), [](const Pick &a, const Pick &b) {
      if (a.depth != b.depth)
        return a.depth < b.depth;
      if (a.distance2 != b.distance2)
        return a.distance2 < b.distance2;
      if (a.cell != b.cell)
        return a.cell < b.cell;
      return a.nodes < b.nodes;
    });
    return int(hits.size());
  }
  template <typename Label>
  void preview(QWidget *view, const QString &name, Label label, int delta = 0,
               bool hover = false) {
    if (hits.empty())
      return;
    if (!overlay)
      overlay = new Overlay(view, name);
    overlay->setGeometry(view->rect());
    overlay->lines.clear();
    int n = int(hits.size());
    if (!hover)
      current = current < 0 ? 0 : (current + delta + n) % n;
    const auto &pick = hits[hover ? 0 : current];
    auto hint = overlay->hint;
    if (hover && n > 1) {
      for (const auto &h : hits)
        overlay->lines << h.line;
      hint->setText(QString("…  %1 个候选").arg(n));
    } else {
      overlay->lines << pick.line;
      auto detail = pick.labels.empty()
                        ? QString("%1 节点边").arg(pick.nodes.size())
                        : "节点 " + pick.labels.join(" ");
      hint->setText(QString("%1 / %2   %3 · %4")
                        .arg(hover ? 1 : current + 1)
                        .arg(n)
                        .arg(label(pick.cell, pick.nodes[0]))
                        .arg(detail));
    }
    hint->adjustSize();
    hint->move(std::clamp(int(pick.closestPoint.x()) + 15, 0,
                          std::max(0, size.width() - hint->width())),
               std::max(0, int(pick.closestPoint.y()) - hint->height() - 8));
    overlay->show();
    overlay->raise();
    overlay->update();
  }
  MeshSurfaceSelection::Selection resolve(const MeshSurfaceSelection &graph,
                                          vtkUnstructuredGrid *mesh,
                                          double angle, bool cells) const {
    if (hits.empty() || (cycling() && !valid()))
      return {};
    return graph.expand(mesh, hits[std::max(current, 0)].edge, true, angle,
                        cells);
  }
};
} // namespace gmp
