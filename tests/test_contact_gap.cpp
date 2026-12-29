#include "ContactMeshGap.h"
#include <QDebug>

using namespace gmp::detection;
using mesh_distance::meshGap;

int main() {
  vtkNew<vtkUnstructuredGrid> a, b;
  auto face = [](vtkUnstructuredGrid *grid, Point x, Point y, Point z) {
    if (!grid->GetPoints()) {
      vtkNew<vtkPoints> points;
      points->SetDataTypeToDouble();
      grid->SetPoints(points);
      grid->Allocate();
    }
    auto points = grid->GetPoints();
    vtkIdType ids[] = {points->InsertNextPoint(x.data()),
                       points->InsertNextPoint(y.data()),
                       points->InsertNextPoint(z.data())};
    grid->InsertNextCell(VTK_TRIANGLE, 3, ids);
  };
  std::atomic_bool stop{false};
  auto check = [&](double expected) {
    for (auto actual : {meshGap(a, b, stop), meshGap(b, a, stop)})
      if (!std::isfinite(actual) || std::abs(actual - expected) > 1.e-12)
        qFatal("Expected %.12g, found %.12g", expected, actual);
  };
  // The two closest points lie strictly inside perpendicular edges.
  face(a, {-1, 0, 0}, {1, 0, 0}, {0, -1, -1});
  face(b, {0, -1, .125}, {0, 1, .125}, {1, 0, 1.125});
  check(.125);
  for (int i = 2; i < 60; ++i) {
    double x = i * 3.;
    face(a, {x, 0, 0}, {x + 1, 0, 0}, {x, 1, 0});
  }
  check(.125);
  face(b, {54.1, .1, 1.e-5}, {54.2, .1, .1}, {54.1, .2, .3});
  check(1.e-5);
  face(b, {54.1, .1, -1}, {54.1, .1, 1}, {54.2, .1, 1});
  check(0.);
  bool rejected = false;
  face(a, {0, 0, 0}, {0, 0, 0}, {1, 0, 0});
  try {
    meshGap(a, b, stop);
  } catch (const QString &reason) {
    rejected = !reason.isEmpty();
  }
  if (!rejected)
    qFatal("degenerate cell accepted");
  stop = true;
  try {
    meshGap(b, a, stop);
    qFatal("cancellation ignored");
  } catch (const QString &reason) {
    if (!reason.isEmpty())
      qFatal("cancel reported as error");
  }
  qInfo("E05AU PASS edge interiors, spatial pruning, vertex to face, "
        "intersection, symmetry, degenerate input and cancellation");
}
