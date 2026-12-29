#include "ContactDetection.h"
#include <QDebug>

using namespace gmp::detection;
using mesh_distance::meshGap;

namespace {
struct Strip {
  vtkNew<vtkPoints> points;
  Strip() { points->SetDataTypeToDouble(); }
  vtkIdType edge(double x, double z, double y = 0.) {
    auto id = points->InsertNextPoint(x, y, z);
    points->InsertNextPoint(x, y + 1., z);
    return id;
  }
  void add(Search &s, QString name, vtkIdType a, vtkIdType b,
           bool top = false) {
    vtkNew<vtkUnstructuredGrid> grid;
    grid->SetPoints(points);
    grid->Allocate();
    vtkIdType ids[] = {a, b, b + 1, a + 1};
    if (top)
      std::swap(ids[1], ids[3]);
    grid->InsertNextCell(VTK_QUAD, 4, ids);
    s.add(name, grid);
  }
};
QList<Pair> finish(Search &scan, QString scope = {}, QSet<Key> taken = {}) {
  scan.start();
  while (!scan.advance()) {
  }
  if (scan.skipped)
    qFatal("Unexpected skipped search cells");
  return scan.results(scope, taken);
}
void testSearch() {
  auto ramp = [](double extend, double merge, QString scope = {},
                 QSet<Key> taken = {}) {
    Strip mesh;
    Search scan(.02, {extend, merge});
    double z = .01 + std::tan(vtkMath::RadiansFromDegrees(15.));
    auto b = mesh.edge(0, .01), c = mesh.edge(1, .01), d = mesh.edge(2, z),
         end = mesh.edge(3, z + std::tan(vtkMath::RadiansFromDegrees(30.)));
    mesh.add(scan, "X", mesh.edge(0, 0), mesh.edge(4, 0));
    mesh.add(scan, "B", b, c, true);
    mesh.add(scan, "C", c, d, true);
    mesh.add(scan, "D", d, end, true);
    return finish(scan, scope, taken);
  };
  auto require = [](bool value, const char *message) {
    if (!value)
      qFatal("Detection failed: %s", message);
  };
  auto whole = ramp(20, 20);
  require(whole.size() == 1 && whole[0].secondary == "B C D" &&
              std::abs(whole[0].gap - .01) < 1.e-10,
          "recursive extension and unique result");
  auto both = ramp(-1, 15);
  require(both.size() == 1 && both[0].secondary == "B C", "exact angle merge");
  require(ramp(-1, 14.99).size() == 2 && ramp(-1, -1).size() == 2,
          "angle and disabled controls");
  require(ramp(14, -1).size() == 2 && ramp(15, -1)[0].secondary == "B C D",
          "extension boundary");
  require(ramp(-1, 20, "C").first().secondary == "C", "restrict before merge");
  require(ramp(-1, 20, {}, {{"X", "B"}}).first().secondary == "C",
          "saved before merge");
  auto single = [](double left, double right, double dx, bool crossing,
                   bool offset) {
    Strip s;
    Search scan(.15, {-1, -1, crossing, offset});
    s.add(scan, "A", s.edge(0, 0), s.edge(1, 0));
    s.add(scan, "B", s.edge(dx, left), s.edge(dx + 1, right), true);
    return finish(scan);
  };
  auto crossed = single(-.1, .1, 0, true, false);
  require(crossed.size() == 1 && crossed[0].overclosed && crossed[0].gap == 0,
          "intersection");
  require(single(-.1, .1, 0, false, false).empty(), "ignore overclosed");
  auto touching = single(0., .1, 0, false, false);
  require(touching.size() == 1 && !touching[0].overclosed &&
              touching[0].gap == 0,
          "touch only");
  require(single(.01, .01, 1.1, true, false).empty(), "offset disabled");
  auto offset = single(.01, .01, 1.1, true, true);
  require(offset.size() == 1 &&
              std::abs(offset[0].gap - std::hypot(.1, .01)) < 1.e-10,
          "offset distance");
  require(single(.01, .01, 1.15, true, true).empty(),
          "offset outside tolerance");
  require(single(.01, 1.02, 0, true, false).empty(), "outside 45 degree cone");
  require(single(.01, 1.01, 0, true, false).size() == 1, "45 degree limit");
  {
    // A bowed six-node triangle approaches the plane only at a midside
    // node. A corner-only detector would miss this pair entirely.
    Strip s;
    Search scan(.02);
    s.add(scan, "Base", s.edge(0, 0), s.edge(1, 0));
    vtkNew<vtkUnstructuredGrid> curved;
    curved->SetPoints(s.points);
    curved->Allocate();
    vtkIdType ids[] = {s.points->InsertNextPoint(0, 0, .08),
                       s.points->InsertNextPoint(0, 1, .08),
                       s.points->InsertNextPoint(1, 0, .08),
                       s.points->InsertNextPoint(0, .5, .08),
                       s.points->InsertNextPoint(.5, .5, .01),
                       s.points->InsertNextPoint(.5, 0, .08)};
    curved->InsertNextCell(VTK_QUADRATIC_TRIANGLE, 6, ids);
    scan.add("Curved", curved);
    const auto result = finish(scan);
    require(result.size() == 1 && std::abs(result[0].gap - .01) < 1.e-10,
            "quadratic midside");
    qInfo("E05AW PASS quadratic facet with a nearest midside node");
  }
  for (int mode : {0, 1, 2}) {
    Strip s;
    Search scan(.02);
    s.add(scan, "X", s.edge(0, 0), s.edge(4, 0));
    if (mode == 1)
      s.add(scan, "X", s.edge(0, 0, 1), s.edge(4, 0, 1));
    auto seam = s.edge(1, .01);
    if (mode == 1)
      s.points->InsertNextPoint(1, 2, .01);
    s.add(scan, "B", s.edge(0, .01), seam, true);
    // Same coordinates with independent node identities, only a common
    // vertex, and an actual nonmanifold edge must all remain separate.
    s.add(scan, "C",
          mode == 0   ? s.edge(1, .01)
          : mode == 1 ? seam + 1
                      : seam,
          s.edge(2, .01, mode == 1 ? 1 : 0), true);
    if (mode == 2)
      s.add(scan, "Wall", seam, s.edge(1, 1.));
    require(finish(scan).size() == 2, "disconnected or ambiguous topology");
  }
  qInfo(
      "E05AW PASS extension, merge threshold, domain, saved rows, overclosure, "
      "touch, "
      "lateral offsets, closest distance, orientation and disconnected seams");
}
} // namespace

int main() {
  testSearch();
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
