#include "StageCommandIcon.h"
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "MeshSeedSet.h"
#include "MeshTypeHistory.h"
#include "gmp/GmshMesher.h"
#include "gmp/GmshPanel.h"
#include "gmp/MainWindow.h"
#include "gmp/ModelTreeAdapter.h"
#include "gmp/StageLeftToolbar.h"
#include "gmp/VtkViewer.h"
#include <QVTKOpenGLNativeWidget.h>
#include <QtWidgets>
#include <algorithm>
#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkContourTriangulator.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>

namespace gmp {
using namespace mesh_ui;
namespace {
// Batch primitives per style, not one VTK actor per seed or edge.
struct Layer {
  vtkNew<vtkPoints> pts;
  vtkNew<vtkCellArray> lines, polys, dots;
  void add(const QList<Point> &points, vtkCellArray *cells) {
    if (points.empty())
      return;
    cells->InsertNextCell(int(points.size()));
    for (auto p : points)
      cells->InsertCellPoint(pts->InsertNextPoint(p.x(), p.y(), p.z()));
  }
  void dot(Point p) { add({p}, dots); }
  void show(vtkRenderer *scene, QColor c, double width = 2, double size = 7,
            double opacity = 1, QColor outline = {}) {
    if (!pts->GetNumberOfPoints())
      return;
    vtkNew<vtkPolyData> data;
    data->SetPoints(pts);
    data->SetLines(lines);
    data->SetVerts(dots);
    data->SetPolys(polys);
    vtkNew<vtkPolyDataMapper> mapper;
    mapper->SetInputData(data);
    vtkNew<vtkActor> a;
    a->SetMapper(mapper);
    auto prop = a->GetProperty();
    prop->SetColor(c.redF(), c.greenF(), c.blueF());
    if (outline.isValid()) {
      prop->EdgeVisibilityOn();
      prop->SetEdgeColor(outline.redF(), outline.greenF(), outline.blueF());
    }
    prop->SetLineWidth(width);
    prop->SetPointSize(size);
    prop->SetOpacity(opacity);
    prop->LightingOff();
    prop->SetRenderPointsAsSpheres(true);
    scene->AddActor(a);
  }
};
void enableItem(QComboBox *box, int index, bool enabled, QString why) {
  auto item = static_cast<QStandardItemModel *>(box->model())->item(index);
  item->setEnabled(enabled);
  item->setToolTip(enabled ? QString() : why);
}
} // namespace

class MeshControls final : public QObject {
  MainWindow *w;
  VtkViewer *v;
  GmshPanel *panel;
  Geometry g;
  QMap<int, QList<QList<Point>>> trimmed;
  // The four-corner shortcut cannot describe a plate with a bore. Triangulate
  // its planar contours once and use the same triangles for drawing and hits.
  void buildTrimmedFaces() {
    trimmed.clear();
    for (int f : g.faces.keys()) {
      if (g.surfaces[f] != "Plane" || !g.faceLoop(f).isEmpty())
        continue;
      vtkNew<vtkPolyData> contours;
      vtkNew<vtkPoints> points;
      vtkNew<vtkCellArray> lines;
      QMap<int, vtkIdType> vertices;
      for (int id : g.faces[f]) {
        const auto &edge = g.edges[id];
        vtkIdType last = -1;
        for (int i = 0; i < edge.points.size(); ++i) {
          const auto pt = edge.points[i];
          int vertex = 0;
          if ((i == 0 || i + 1 == edge.points.size()) && !edge.ends.empty())
            vertex = *std::min_element(
                edge.ends.cbegin(), edge.ends.cend(), [&](int a, int b) {
                  return (pt - g.vertices[a]).lengthSquared() <
                         (pt - g.vertices[b]).lengthSquared();
                });
          vtkIdType next = vertices.value(vertex, -1);
          if (next < 0) {
            next = points->InsertNextPoint(pt.x(), pt.y(), pt.z());
            if (vertex)
              vertices[vertex] = next;
          }
          if (last >= 0 && last != next) {
            vtkIdType pair[] = {last, next};
            lines->InsertNextCell(2, pair);
          }
          last = next;
        }
      }
      contours->SetPoints(points);
      contours->SetLines(lines);
      vtkNew<vtkContourTriangulator> fill;
      fill->SetInputData(contours);
      fill->Update();
      if (fill->GetTriangulationError())
        continue;
      auto triangles = fill->GetOutput()->GetPolys();
      vtkIdType n;
      const vtkIdType *ids;
      triangles->InitTraversal();
      while (triangles->GetNextCell(n, ids)) {
        QList<Point> polygon;
        for (int k = 0; k < n; ++k) {
          auto xyz = points->GetPoint(ids[k]);
          polygon << Point(xyz[0], xyz[1], xyz[2]);
        }
        trimmed[f].append(polygon);
      }
    }
  }
  Settings saved, draft;
  QString identity;
  bool configured = false, preview = false;
  static constexpr int AsIs =
      3; // Local seeding method, bias and constraint selectors.
  QComboBox *bias = nullptr, *constraint = nullptr;
  QDoubleSpinBox *ratio = nullptr, *fine = nullptr, *coarse = nullptr;
  QCheckBox *singlePick = nullptr;
  QComboBox *pickMethod = nullptr;
  QDoubleSpinBox *pickAngle = nullptr;
  QSet<int> flipped, beforeFlip;
  QCheckBox *reverse = nullptr;
  QMap<int, bool> fromEnd;
  SeedSelection members;
  QCheckBox *createSet = nullptr;
  QLineEdit *setName = nullptr;
  QPushButton *sets = nullptr;
  QJsonObject assignments() const {
    return QJsonDocument::fromJson(
               panel->property("meshControlsJson").toString().toUtf8())
        .object();
  }
  MeshTypeHistory typeHistory(const Geometry &geometry) const {
    return {w->find_root_item("Parts"), w->find_root_item("Features"),
            panel->model_selector_->currentText(),
            panel->model_selector_->currentData(Qt::UserRole + 1).toString(),
            geometry.dim == 3 ? geometry.regions.keys() : QList<int>{}};
  }
  void persist() {
    auto map = assignments();
    const auto history = typeHistory(g);
    auto values = saved.json();
    if (!history.owner().isEmpty()) {
      values["part"] = history.owner();
      values["feature"] = history.featureId();
    }
    map[g.key] = values;
    if (task == Type)
      history.assign(map, selected, saved.orders, saved.families);
    panel->setProperty(
        "meshControlsJson",
        QString::fromUtf8(QJsonDocument(map).toJson(QJsonDocument::Compact)));
    w->set_project_dirty(true);
  }
  QString modelLabel() const {
    return QFileInfo(panel->model_selector_->currentText()).fileName();
  }
  static bool layered(int shape) { return shape == 1 || shape == 3; }
  int shapeFor(int region, const Settings &s) const {
    int value = s.shapes.value(region, -1);
    if (value >= 0)
      return value;
    return g.dim == 3 ? (s.methods.value(region) == 2 ? 2 : 0)
                      : (s.methods.value(region) == 2 ? 5 : 4);
  }
  void instanceSeeds(Geometry &geo) {
    if (!modelLabel().startsWith("assembly: "))
      return;
    gmsh::vectorpair groups;
    gmsh::model::getPhysicalGroups(groups, geo.dim);
    for (auto group : groups) {
      std::string name;
      gmsh::model::getPhysicalName(group.first, group.second, name);
      for (auto item : panel->assembly_instances_) {
        auto d = item.toMap();
        if (!d["independent"].toBool() ||
            d["name"].toString() != QString::fromStdString(name))
          continue;
        double h = d["mesh_size"].toDouble();
        if (!(h > 0))
          continue;
        std::vector<int> regions;
        gmsh::model::getEntitiesForPhysicalGroup(group.first, group.second,
                                                 regions);
        for (int r : regions)
          for (int e : geo.regionEdges(r))
            geo.instanceSizes[e] = qMin(h, geo.instanceSizes.value(e, h));
      }
    }
  }
  vtkSmartPointer<vtkCamera> generating;
  QString lastFile, lastGeometry, previousOutput;
  MeshJobSpec::LocalSize refinement;
  bool generatedFree = false;
  enum Task { Idle, Global, Local, Controls, Type, Generate };
  Task task = Idle;
  enum Picking {
    None,
    Entities,
    FlipBias,
    PathChoice,
    PathEdge,
    Source,
    Target
  };
  Picking pick = None;
  QSet<int> selected, bad;
  QList<int> queue;
  int source = 0;
  QCheckBox *pin = nullptr;
  enum PinPolicy { PreservePins, SetPins, ClearPins };
  QComboBox *pinPolicy = nullptr;
  QLineEdit *morePins = nullptr;
  QDoubleSpinBox *fraction = nullptr, *growth = nullptr;
  QPushButton *propagate = nullptr, *allRegions = nullptr, *retry = nullptr;
  int failedRegion = 0;
  vtkNew<vtkRenderer> scene;
  vtkNew<vtkCamera> previous;
  QWidget *bar;
  QLabel *hint, *info = nullptr;
  QPushButton *done, *accept, *flip, *fresh, *faces, *ok = nullptr,
                                                     *redefine = nullptr;
  QComboBox *filter, *method = nullptr, *shape = nullptr, *tech = nullptr,
                     *order = nullptr;
  QSpinBox *count = nullptr, *layers = nullptr;
  QDoubleSpinBox *size = nullptr, *deviation = nullptr, *minimum = nullptr;
  QCheckBox *curvature = nullptr;
  QDialog *form = nullptr;
  QMenu *seed;
  QList<QToolButton *> tools;
  void tell(QString s) {
    hint->setText(s);
    w->statusBar()->showMessage(s, 6500);
  }
  void note(QString s, bool valid = true) {
    info->setText(s);
    info->setStyleSheet(valid ? "color:#154d78" : "color:#a52b1b");
    ok->setEnabled(valid);
  }
  QString owner() const {
    return w->model_session_.session_id() + "\n" +
           panel->model_selector_->currentText() + "\n" +
           panel->model_selector_->currentData(Qt::UserRole + 1).toString();
  }
  void load() {
    if (!panel->model_loaded_ || !gmsh::isInitialized() ||
        (panel->prism_provider_ && !panel->prism_provider_().isEmpty()))
      throw std::runtime_error(
          "请选择已有几何部件。孤立网格可直接使用“验证”。");
    if (!panel->external_model_name_.isEmpty())
      gmsh::model::setCurrent(panel->external_model_name_.toStdString());
    Geometry next;
    next.read(modelLabel());
    instanceSeeds(next);
    if (next.key != g.key || identity != owner()) {
      close();
      identity = owner();
      configured = !next.instanceSizes.isEmpty();
      saved = Settings{};
      double span = 0;
      for (const auto &e : next.edges)
        span = std::max(span, e.length);
      saved.size = qBound(1.e-6, span / 12., 1000.);
      for (int r : next.regions.keys())
        saved.methods[r] = next.reason(r).isEmpty() ? 0 : 2;
      const auto map = assignments();
      const auto history = typeHistory(next);
      const auto exact = map.value(next.key).toObject();
      if ((!exact.contains("part") ||
           (exact.value("part").toString() == history.owner() &&
            exact.value("feature").toString() == history.featureId())) &&
          next.restore(exact, saved))
        configured = true;
      if (history.restore(map, saved.orders, saved.families))
        configured = true;
    }
    const bool changed = next.key != g.key;
    g = std::move(next);
    if (changed)
      buildTrimmedFaces();
  }
  QString orderConflict(const Settings &settings) const {
    // Elevating only one side of a common edge would leave hanging nodes.
    QMap<int, int> edgeOwner, faceOwner;
    for (int r : g.regions.keys()) {
      const int degree = settings.orders.value(r, 1);
      auto conflict = [&](QMap<int, int> &owners, int id) -> QString {
        const int other = owners.value(id, r);
        if (settings.orders.value(other, 1) != degree)
          return QString("区域 %1 与 %2 "
                         "共用边界。请同时选择相邻区域，指定相同阶次，避免悬空"
                         "节点。")
              .arg(other)
              .arg(r);
        owners[id] = r;
        return {};
      };
      for (int f : g.regions[r])
        if (auto problem = conflict(faceOwner, f); !problem.isEmpty())
          return problem;
      for (int e : g.regionEdges(r))
        if (auto problem = conflict(edgeOwner, e); !problem.isEmpty())
          return problem;
    }
    return {};
  }
  // Signed edge tags are oriented to a common physical direction. Resolve
  // only the working copy: cancelling or changing paths retains the user's
  // original per-edge picks, not their transient translated counterparts.
  QString commonSeeds(const QList<int> &ids, const Settings &settings,
                      const QMap<int, int> &counts, QMap<int, Seed> &resolved,
                      QSet<int> &failures) const {
    int fixed = 0, lower = 0, freeCount = 0, biased = 0;
    Seed seed;
    int pinned = 0;
    Seed pinSeed;
    auto conflict = [&](int a, int b, QString reason) {
      failures = {a, b};
      return QString("扫掠种子冲突 · 边 %1 与 %2 "
                     "的%3不一致。请调整或删除一侧种子。")
          .arg(a)
          .arg(b)
          .arg(reason);
    };
    for (int tag : ids) {
      int e = std::abs(tag);
      if (!settings.seeds.contains(e) && !g.instanceSizes.contains(e))
        continue;
      auto current = settings.seeds.value(e);
      const int n = counts.value(e);
      if (current.constraint == 2) {
        if (fixed && counts[fixed] != n)
          return conflict(fixed, e, "固定段数");
        fixed = e;
      } else if (current.constraint == 1 && n > counts.value(lower))
        lower = e;
      freeCount = std::max(freeCount, n);
      if (tag < 0)
        current.flipOrigin();
      if (current.anchor) {
        if (pinned && !pinSeed.sameSpacing(current, n))
          return conflict(pinned, e, "指定节点分布");
        pinned = e;
        pinSeed = current;
        continue;
      }
      if (!current.bias || current.ratio <= 1.)
        continue;
      if (biased &&
          (seed.bias != current.bias || seed.reverse != current.reverse ||
           std::abs(seed.ratio - current.ratio) > 1.e-9))
        return conflict(biased, e, "偏置方向或比例");
      biased = e;
      seed = current;
    }
    if (!freeCount)
      return {};
    if (fixed && lower && counts[fixed] < counts[lower])
      return conflict(fixed, lower, "固定段数与部分约束下限");
    if (pinned) {
      if (biased && !pinSeed.sameSpacing(seed, pinSeed.count))
        return conflict(pinned, biased, "指定节点与偏置");
      seed = pinSeed;
    }
    seed.count = fixed ? counts[fixed] : freeCount;
    seed.constraint = fixed ? 2 : lower ? 1 : 0;
    if (seed.count <= seed.bias || seed.count > 100000)
      return "扫掠分段数无效，请检查种子和偏置";
    for (int tag : ids) {
      auto value = seed;
      if (tag < 0)
        value.flipOrigin();
      resolved[std::abs(tag)] = value;
    }
    return {};
  }
  // Group regions by actual CAD connectivity. Spatial proximity and the
  // order of the user's picks do not imply a common sweep direction.
  QString sweepPlan(const Settings &settings, const QMap<int, int> &counts,
                    QMap<int, MeshJobSpec::Sweep> &plans, QSet<int> &failures,
                    QMap<int, Seed> *effective = nullptr) const {
    QMap<int, QList<int>> owners, rails;
    QMap<int, Seed> resolved;
    for (int r : g.regions.keys()) {
      const int regionShape = shapeFor(r, settings);
      if (!layered(regionShape))
        continue;
      const auto path = settings.paths.value(r);
      QMap<int, int> pairs;
      auto route = g.extrusion(r, path.edge, &pairs);
      if (route.from == path.to)
        route.flip();
      if (!route.edge || route.from != path.from || route.to != path.to)
        return "扫掠方向不匹配，请重新指定两平行面";
      auto delta = g.faceCenters[path.to] - g.faceCenters[path.from];
      plans[r] = {path.from, delta.x(), delta.y(),
                  delta.z(), {},        regionShape == 1};
      for (int edge : g.faces[path.from]) {
        if (const auto issue = commonSeeds({edge, pairs[edge]}, settings,
                                           counts, resolved, failures);
            !issue.isEmpty())
          return issue;
      }
      for (int e : g.regionEdges(r)) {
        owners[e] << r;
        if (!pairs.contains(e))
          rails[r] << e;
      }
    }
    QSet<int> visited;
    for (int root : plans.keys()) {
      if (visited.contains(root))
        continue;
      QList<int> pending{root}, regions, signedRails;
      const auto &base = plans[root];
      const Point axis(base.dx, base.dy, base.dz);
      visited.insert(root);
      while (!pending.empty()) {
        const int r = pending.takeLast();
        plans[r].component = root;
        regions.append(r);
        for (int edge : rails[r]) {
          const auto &points = g.edges[edge].points;
          signedRails.append(
              Point::dotProduct(axis, points.last() - points.first()) < 0
                  ? -edge
                  : edge);
        }
        for (int e : g.regionEdges(r)) {
          for (int next : owners.take(e)) {
            if (visited.contains(next))
              continue;
            auto &other = plans[next];
            const Point delta(other.dx, other.dy, other.dz);
            const bool opposed = Point::dotProduct(axis, delta) < 0;
            if ((opposed ? axis + delta : axis - delta).length() >
                1.e-6 * axis.length()) {
              failures.insert(e);
              return QString("体 %1 和 %2 共用边 "
                             "%3。请使用平行路径，并使两侧层数和分层位置一致。")
                  .arg(r)
                  .arg(next)
                  .arg(e);
            }
            if (opposed) {
              // Use the common geometric source for the conforming mesh.
              // The worker restores each cell's requested stacking direction.
              const auto path = settings.paths.value(next);
              other.source = path.to;
              other.reverseStack = true;
            }
            visited.insert(next);
            pending.append(next);
          }
        }
      }
      const auto issue =
          commonSeeds(signedRails, settings, counts, resolved, failures);
      if (!issue.isEmpty())
        return issue;
      for (int r : regions) {
        const int edge = settings.paths.value(r).edge;
        const bool manual = settings.methods[r] == 3;
        auto seed = resolved.value(edge);
        const int n = manual       ? settings.layers.value(r)
                      : seed.count ? seed.count
                                   : counts[edge];
        if (n < 1 || n > 100000)
          return "扫掠层数无效";
        if ((seed.count && seed.count != n) ||
            (r != root && base.heights.size() != n)) {
          failures = {edge, settings.paths.value(root).edge};
          return QString(
                     "共用边的分层数量不一致。请检查体 %1 的层数和路径种子。")
              .arg(r);
        }
        // All signed rails in this connected component were reconciled by
        // commonSeeds. Reuse one physical stack even for opposite paths.
        if (r != root) {
          plans[r].heights = base.heights;
          continue;
        }
        const auto &pts = g.edges[edge].points;
        if (Point::dotProduct(axis, pts.last() - pts.first()) < 0)
          seed.flipOrigin();
        const double c = seed.coefficient(n);
        auto &heights = plans[r].heights;
        for (int k = 1; k <= n; ++k)
          heights.append(seed.fraction(k, n, c));
      }
    }
    if (effective)
      *effective = resolved;
    return {};
  }
  void attributes(MeshJobSpec &spec) {
    generatedFree = false;
    if (!configured || owner() != identity) {
      if (refinement.radius > 0)
        throw std::runtime_error("几何已更改，请重新生成网格");
      return;
    }
    if (spec.configured_dim > 0 && spec.configured_dim != g.dim)
      throw std::runtime_error("当前网格控制的区域维度与生成命令不一致");
    if (!panel->external_model_name_.isEmpty())
      gmsh::model::setCurrent(panel->external_model_name_.toStdString());
    Geometry current;
    current.read(modelLabel());
    if (current.key != g.key)
      throw std::runtime_error("部件已变化，请重新指定种子和网格控制");
    QSet<int> conflicts;
    QMap<int, int> counts;
    auto problem = g.resolve(saved, counts, conflicts);
    if (!problem.isEmpty())
      throw std::runtime_error(problem.toStdString());
    const int firstShape = shapeFor(g.regions.firstKey(), saved);
    const bool sweep = layered(firstShape);
    const bool mapped = !sweep && saved.methods.first() != 2;
    spec.elem_order = saved.orders.value(g.regions.firstKey(), 1);
    if (auto problem = orderConflict(saved); !problem.isEmpty())
      throw std::runtime_error(problem.toStdString());
    QMap<int, int> orders;
    for (int r : g.regions.keys())
      orders[r] = saved.orders.value(r, 1);
    if (orders.values().contains(1) && orders.values().contains(2)) {
      spec.region_orders = orders;
      spec.elem_order = 2;
    }
    spec.topology_mode = mapped ? 2 : 1;
    spec.configured_dim = g.dim;
    spec.mesh_size = saved.size;
    QMap<int, Seed> effective;
    QSet<int> profiles;
    if (sweep) {
      const auto error =
          sweepPlan(saved, counts, spec.layers, conflicts, &effective);
      if (!error.isEmpty())
        throw std::runtime_error(error.toStdString());
    }
    double estimate = 0;
    for (int r : g.regions.keys()) {
      const int regionShape = shapeFor(r, saved);
      if (regionShape != firstShape && !(sweep && layered(regionShape)))
        throw std::runtime_error("该形状组合无法一起划分。请统一形状，或使用六"
                                 "面体主导和楔形平移扫掠。");
      if (sweep) {
        const auto &plan = spec.layers[r];
        for (int e : g.faces[plan.source])
          profiles.insert(e);
        estimate += g.area[plan.source] * plan.heights.size() * 2 /
                    (saved.size * saved.size);
      } else if (saved.methods[r] == 1) {
        auto loop = g.corners(r, saved.paths[r]);
        if (loop.isEmpty())
          throw std::runtime_error("扫掠路径无效，请重新指定源面与目标面");
        spec.sweep_corners[r] = loop;
      }
      if (mapped) {
        auto corner = g.faceLoop(g.regions[r].first()).first();
        double cells = 1;
        for (int e : g.regionEdges(r))
          if (g.edges[e].ends.contains(corner))
            cells *= counts[e];
        estimate += cells;
      }
    }
    if (estimate > spec.max_estimated_elements)
      throw std::runtime_error("局部种子过密，超过生成上限");
    for (int id : counts.keys()) {
      if (sweep && !profiles.contains(id))
        continue;
      if (mapped || effective.contains(id) || saved.seeds.contains(id) ||
          g.instanceSizes.contains(id)) {
        const auto seed = effective.value(id, saved.seeds.value(id));
        if (effective.contains(id))
          counts[id] = seed.count;
        if (counts[id] > 100000)
          throw std::runtime_error("边分段数过大，请增大种子尺寸");
        spec.edge_divisions[id] = counts[id];
        if (seed.anchor) {
          if (sweep || g.edges[id].points.size() > 2 ||
              !seed.additional.empty()) {
            auto &values = spec.edge_fractions[id];
            const double c = seed.coefficient(counts[id]);
            for (int k = 1; k < counts[id]; ++k)
              values << seed.fraction(k, counts[id], c);
          } else {
            auto p = g.edges[id].at(seed.anchor);
            spec.required_nodes[id] = {
                p.x(), p.y(), p.z(),
                std::max(1.e-6, g.edges[id].length * 1.e-5)};
          }
        }
        // The native spacing law is approximate on nonuniform curve
        // parametrizations. Send the displayed arc fractions as well.
        if (sweep && !seed.anchor && seed.bias &&
            g.edges[id].points.size() > 2) {
          const int n = counts[id];
          const auto c = seed.coefficient(n);
          auto &fractions = spec.edge_fractions[id];
          for (int k = 1; k < n; ++k)
            fractions << seed.fraction(k, n, c);
        }
        if (seed.bias)
          spec.spacing[id] = {seed.bias == 2 ? "Bump" : "Progression",
                              seed.coefficient(counts[id])};
      }
    }
    generatedFree = !mapped && !sweep;
    if (!mapped && saved.curvature) {
      spec.curvature_points =
          int(std::ceil(std::acos(-1.) / (2 * std::atan(2 * saved.deviation))));
      spec.min_size_factor = saved.minimum;
    }
    if (refinement.radius > 0) {
      if (!generatedFree || lastGeometry != g.key)
        throw std::runtime_error("重划需要原自由网格及几何");
      spec.refinement = refinement;
      spec.min_size_factor =
          qMin(spec.min_size_factor, refinement.size / spec.mesh_size);
      spec.smoothing = 10;
      spec.optimize = true;
    }
  }
  void showScene() {
    if (preview)
      return;
    previous->DeepCopy(v->renderer_->GetActiveCamera());
    scene->SetActiveCamera(v->renderer_->GetActiveCamera());
    v->renderer_->DrawOff();
    v->renderer_->InteractiveOff();
    v->render_window_->AddRenderer(scene);
    preview = true;
    auto cam = scene->GetActiveCamera();
    cam->ParallelProjectionOn();
    cam->SetFocalPoint(0, 0, 0);
    cam->SetPosition(.48, -1, 1.65);
    cam->SetViewUp(0, 0, 1);
    paint(false);
    scene->ResetCamera();
    cam->Zoom(1.16);
    scene->ResetCameraClippingRange();
    v->render_window_->Render();
  }
  // Orient the actual rail from its incident source vertex. A face centre
  // can project beyond either end of an oblique or off-centre edge.
  QList<Point> orientedRail(const Path &path) const {
    auto rail = g.edges[path.edge].points;
    const auto ends = g.edges[path.edge].ends;
    if (ends.size() != 2 || rail.size() < 2)
      return rail;
    for (int edge : g.faces[path.from]) {
      for (int vtx : g.edges[edge].ends) {
        if (!ends.contains(vtx))
          continue;
        const Point a = g.vertices[vtx];
        if ((rail.last() - a).length() < (rail.first() - a).length())
          std::reverse(rail.begin(), rail.end());
        return rail;
      }
    }
    return rail;
  }
  void paint(bool dots = true) {
    if (!preview)
      return;
    scene->RemoveAllViewProps();
    Layer shell, boundary, highlight, error, local, global, direction, handles,
        pinArrows;
    QSet<int> chosen;
    for (int r : selected)
      if (task != Local)
        chosen.unite(g.regionEdges(r));
      else
        chosen << r;
    if (!queue.empty())
      chosen = g.regionEdges(queue.first());
    for (int f : g.faces.keys()) {
      QList<Point> pts;
      for (int id : g.faceLoop(f))
        pts << g.vertices[id];
      shell.add(pts, shell.polys);
      for (const auto &triangle : trimmed.value(f))
        shell.add(triangle, shell.polys);
    }
    QMap<int, int> counts;
    QSet<int> failures;
    g.resolve(draft, counts, failures);
    QMap<int, Seed> effective;
    if (dots && (task == Local || task == Controls || task == Global)) {
      QMap<int, MeshJobSpec::Sweep> plans;
      sweepPlan(draft, counts, plans, failures, &effective);
    }
    int budget = 25000;
    const auto camera = scene->GetActiveCamera();
    const auto normal = camera->GetDirectionOfProjection(),
               vertical = camera->GetViewUp();
    const Point view(normal[0], normal[1], normal[2]),
        up(vertical[0], vertical[1], vertical[2]);
    const auto across = Point::crossProduct(view, up).normalized();
    const auto height = Point::crossProduct(across, view).normalized();
    double radius =
        8 * camera->GetParallelScale() / qMax(1, v->vtk_widget_->height());
    for (auto i = g.edges.cbegin(); i != g.edges.cend(); ++i) {
      int id = i.key();
      const auto &e = i.value();
      Layer &lines = bad.contains(id)      ? error
                     : chosen.contains(id) ? highlight
                                           : boundary;
      lines.add(e.points, lines.lines);
      if (!dots || (!configured && task != Global && task != Local))
        continue;
      int n = counts.value(id, g.divisions(id, draft));
      auto &l = draft.seeds.contains(id) ? local : global;
      const auto edgeSeed = effective.value(id, draft.seeds.value(id));
      if (effective.contains(id))
        n = edgeSeed.count;
      if (edgeSeed.anchor) {
        handles.dot(e.at(edgeSeed.anchor));
        for (double t : edgeSeed.additional)
          handles.dot(e.at(t));
        handles.dot(e.points.first());
      }
      if (task == Local && chosen.contains(id) && edgeSeed.anchor) {
        // Keep the direction visible on a closed rim. Use the largest free
        // interval and project the tangent so the triangle faces the camera.
        double previous = edgeSeed.anchor, span = previous, mid = span / 2;
        auto consider = [&](double end) {
          if (end - previous > span) {
            span = end - previous;
            mid = previous + span / 2;
          }
          previous = end;
        };
        for (double t : edgeSeed.additional)
          consider(t);
        consider(1.);
        const double dt = std::min(.01, span * .1);
        const auto tangent = e.at(mid + dt) - e.at(mid - dt);
        const auto side = Point::crossProduct(tangent, view).normalized();
        if (!side.isNull()) {
          const auto along = Point::crossProduct(view, side).normalized();
          const auto len = std::min(5. * radius, e.length * span * .45);
          const auto center = e.at(mid) - view * len;
          const auto tip = center + along * (len * .55);
          const auto base = center - along * (len * .45);
          const auto wing = side * (len * .42);
          pinArrows.add({tip, base + wing, base - wing}, pinArrows.polys);
        }
      } else if (task == Local && chosen.contains(id) && edgeSeed.bias) {
        auto arrow = [&](double a, double b) {
          // Follow the rim in arc length. A chord can cross the void
          // and point in a very different direction at the arrowhead.
          QList<Point> shaft;
          const int divisions = e.points.size() > 2 ? 40 : 1;
          for (int k = 0; k <= divisions; ++k)
            shaft << e.at(a + (b - a) * k / divisions);
          const auto tail = shaft.first(), tip = shaft.last();
          auto tangent = (tip - shaft[divisions - 1]).normalized();
          auto side = Point::crossProduct(tangent, view).normalized();
          auto len = std::min(radius * 2., double((tip - tail).length()) * .4);
          auto base = tip - tangent * len;
          auto wing = side * (len * .55);
          shaft << base + wing << tip << base - wing;
          direction.add(shaft, direction.lines);
        };
        if (edgeSeed.bias == 2) {
          if (edgeSeed.reverse) {
            arrow(.22, .47);
            arrow(.78, .53);
          } else {
            arrow(.47, .22);
            arrow(.53, .78);
          }
        } else if (edgeSeed.reverse)
          arrow(.33, .67);
        else
          arrow(.67, .33);
      }
      const double coefficient = edgeSeed.coefficient(n);
      for (int k = 0; k <= n && budget > 0;
           k += std::max(1, (n + 399) / 400), --budget) {
        const auto p = e.at(edgeSeed.fraction(k, n, coefficient));
        if (!draft.seeds.contains(id)) {
          l.dot(p);
          continue;
        }
        int sides = edgeSeed.constraint == 0   ? 12
                    : edgeSeed.constraint == 1 ? 3
                                               : 4;
        QList<Point> ring;
        for (int j = 0; j <= sides; ++j) {
          double theta =
              (2. * j / sides + (sides == 4 ? .25 : 0.)) * std::acos(-1.);
          ring << p + radius *
                          (height * std::cos(theta) + across * std::sin(theta));
        }
        l.add(ring, l.lines);
      }
    }
    if (pick == Entities && task != Local)
      for (auto p : g.centers)
        handles.dot(p);
    if (!queue.empty()) {
      int r = queue.first();
      auto path = draft.paths.value(r);
      if (pick == Source || pick == Target)
        for (int f : g.regions[r])
          handles.dot(g.faceCenters[f]);
      if (source)
        error.dot(g.faceCenters[source]);
      if (path.edge) {
        const auto rail = orientedRail(path);
        const auto a = rail[rail.size() > 2 ? (rail.size() - 1) * 3 / 4 : 0];
        const auto b = rail.last();
        Point vec = b - a;
        auto side = Point::crossProduct(vec, Point(0, 0, 1)).normalized();
        if (side.isNull())
          side = Point(1, 0, 0);
        auto u = b - vec * .16f, offset = side * vec.length() * .05f;
        direction.add({a, b, u + offset, b, u - offset}, direction.lines);
        direction.add(g.edges[path.edge].points, direction.lines);
      }
    }
    shell.show(scene, "#92cee9", 1, 1, .36);
    boundary.show(scene, "#122f52", 2.4);
    highlight.show(scene, "#dd008f", 3.2);
    global.show(scene, Qt::white, 1, 6);
    local.show(scene, "#ff00b7", 1, 10);
    handles.show(scene, "#ffcd43", 2, 13);
    pinArrows.show(scene, "#ffdc47", 2.6, 1, 1, "#172f4d");
    error.show(scene, "#e52e21", 4, 14);
    direction.show(scene, "#e52021", 4, 12);
    scene->ResetCameraClippingRange();
    v->render_window_->Render();
  }
  void close() {
    cancel();
    if (!preview)
      return;
    scene->RemoveAllViewProps();
    v->render_window_->RemoveRenderer(scene);
    v->renderer_->GetActiveCamera()->DeepCopy(previous);
    v->renderer_->DrawOn();
    v->renderer_->InteractiveOn();
    preview = false;
    v->render_window_->Render();
  }
  void cancel() {
    task = Idle;
    pick = None;
    queue.clear();
    flipped.clear();
    beforeFlip.clear();
    fromEnd.clear();
    members = {};
    selected.clear();
    bad.clear();
    source = 0;
    draft = saved;
    if (form) {
      form->hide();
      form->deleteLater();
      form = nullptr;
    }
    bar->hide();
  }
  void idle() {
    cancel();
    paint(configured);
    w->statusBar()->showMessage("网格 · 已返回部件", 2800);
  }
  QPointF screen(Point pt) {
    scene->SetWorldPoint(pt.x(), pt.y(), pt.z(), 1);
    scene->WorldToDisplay();
    auto p = scene->GetDisplayPoint();
    auto size = v->render_window_->GetSize();
    return {p[0] * v->vtk_widget_->width() / size[0],
            (size[1] - 1 - p[1]) * v->vtk_widget_->height() / size[1]};
  }
  int closestEdge(QPointF p) {
    int id = 0;
    double dist = 12;
    const auto available =
        queue.empty() ? QSet<int>{} : g.regionEdges(queue.first());
    for (int e : g.edges.keys()) {
      if (!queue.empty() && !available.contains(e))
        continue;
      auto pts = g.edges[e].points;
      for (int i = 1; i < pts.size(); ++i) {
        auto a = screen(pts[i - 1]), b = screen(pts[i]), d = b - a;
        double t = qBound(0.,
                          QPointF::dotProduct(p - a, d) /
                              qMax(.001, QPointF::dotProduct(d, d)),
                          1.);
        double x = QLineF(p, a + d * t).length();
        if (x < dist) {
          id = e;
          dist = x;
        }
      }
    }
    return id;
  }
  int closest(QPointF p, bool face) {
    int id = 0;
    double dist = 28;
    auto centers = face ? g.faceCenters : g.centers;
    for (auto i = centers.cbegin(); i != centers.cend(); ++i) {
      if (face && !queue.empty() && !g.regions[queue.first()].contains(i.key()))
        continue;
      double d = QLineF(screen(i.value()), p).length();
      if (d < dist) {
        dist = d;
        id = i.key();
      }
    }
    if (id)
      return id;
    double near = 1e30;
    for (int r : g.regions.keys())
      for (int f : g.regions[r]) {
        if (!queue.empty() && r != queue.first())
          continue;
        QPolygonF polygon;
        for (int vtx : g.faceLoop(f))
          polygon << screen(g.vertices[vtx]);
        bool hit = polygon.containsPoint(p, Qt::OddEvenFill);
        for (const auto &triangle : trimmed.value(f)) {
          polygon.clear();
          for (auto pt : triangle)
            polygon << screen(pt);
          if (polygon.containsPoint(p, Qt::OddEvenFill)) {
            hit = true;
            break;
          }
        }
        if (hit) {
          auto c = g.faceCenters[f];
          scene->SetWorldPoint(c.x(), c.y(), c.z(), 1);
          scene->WorldToDisplay();
          if (scene->GetDisplayPoint()[2] < near) {
            id = face ? f : r;
            near = scene->GetDisplayPoint()[2];
          }
        }
      }
    return id;
  }

  void choose(QPointF p, Qt::KeyboardModifiers mods) {
    if (pick == FlipBias) {
      const int id = closestEdge(p);
      if (!selected.contains(id) || draft.seeds.value(id).anchor ||
          !draft.seeds.value(id).bias) {
        tell("请点击当前选中的偏置边");
        return;
      }
      if (!flipped.remove(id))
        flipped.insert(id);
      refreshSeeds();
      tell(QString("边 %1 已反向 · 可继续选择，中键完成").arg(id));
      return;
    }
    if (pick == Entities) {
      SeedSelection hit;
      auto &ids = hit.edges;
      QMap<int, bool> ends;
      int kind = task == Local ? filter->currentIndex() : 2;
      if (kind == 0) {
        int e = closestEdge(p);
        if (e) {
          if (!singlePick->isChecked() && pickMethod->currentIndex() == 1)
            ids = g.byAngle(e, false, pickAngle->value());
          else
            ids << e;
          const auto &pts = g.edges[e].points;
          ends[e] = QLineF(p, screen(pts.last())).length() <
                    QLineF(p, screen(pts.first())).length();
        }
      } else if (kind == 1) {
        int f = closest(p, true);
        if (f)
          hit.faces = pickMethod->currentIndex() == 1
                          ? g.byAngle(f, true, pickAngle->value())
                          : QSet<int>{f};
      } else if (kind == 3) {
        int vertex = 0;
        double best = 12.;
        for (auto i = g.vertices.cbegin(); i != g.vertices.cend(); ++i) {
          auto d = QLineF(p, screen(i.value())).length();
          if (d < best) {
            best = d;
            vertex = i.key();
          }
        }
        if (vertex)
          for (int id : g.edges.keys())
            if (g.edges[id].ends.contains(vertex)) {
              ids << id;
              ends[id] =
                  (g.edges[id].points.last() - g.vertices[vertex]).length() <
                  (g.edges[id].points.first() - g.vertices[vertex]).length();
            }
      } else if (int r = closest(p, false)) {
        if (task == Local)
          hit.cells << r;
        else
          ids << r;
      }
      if (hit.expanded(g).isEmpty()) {
        tell("未选中，请靠近边线或区域中心");
        return;
      }
      if (task == Local) {
        members.update(g, hit, mods);
        selected = members.expanded(g);
        if (!(mods & Qt::ShiftModifier) && !(mods & Qt::ControlModifier))
          fromEnd.clear();
        if (!(mods & Qt::ControlModifier))
          fromEnd.insert(ends);
        for (int e : fromEnd.keys())
          if (!selected.contains(e))
            fromEnd.remove(e);
      } else if (mods & Qt::ControlModifier)
        selected.subtract(ids);
      else if (mods & Qt::ShiftModifier)
        selected.unite(ids);
      else
        selected = ids;
      if (task == Local && kind == 1)
        tell(QString("已选 %1 个面，共 %2 条边 · 中键完成")
                 .arg(members.faces.size())
                 .arg(selected.size()));
      else
        tell(QString("已选 %1 %2 · Shift 加选，Ctrl 移除，中键完成")
                 .arg(selected.size())
                 .arg(task == Local ? "条边" : "个区域"));
    } else if (!queue.empty()) {
      int r = queue.first();
      if (pick == Source || pick == Target) {
        int id = closest(p, true);
        if (!id) {
          tell("请选择高亮体上的面");
          return;
        }
        if (pick == Source) {
          source = id;
          pick = Target;
          tell("选择对应的目标面");
          paint();
          return;
        }
        auto path = g.between(r, source, id);
        if (!path.edge) {
          tell("两面必须相对且由扫掠边相连，请重选目标面");
          return;
        }
        draft.paths[r] = path;
        source = 0;
      } else {
        int e = closestEdge(p);
        auto path =
            layered(shapeFor(r, draft)) ? g.extrusion(r, e) : g.pathFor(r, e);
        if (!path.edge) {
          tell("请选择当前高亮区域的扫掠边");
          return;
        }
        const auto rail = orientedRail(path);
        if (QLineF(p, screen(rail.first())).length() <
            QLineF(p, screen(rail.last())).length())
          path.flip();
        draft.paths[r] = path;
      }
      showPath(true);
    }
    paint();
  }
  bool eventFilter(QObject *o, QEvent *event) override {
    if (o != v->vtk_widget_ || task == Idle || (form && form->isVisible()))
      return false;
    if (event->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
      back();
      return true;
    }
    if (event->type() != QEvent::MouseButtonPress &&
        event->type() != QEvent::MouseButtonRelease)
      return false;
    auto mouse = static_cast<QMouseEvent *>(event);
    if (mouse->button() != Qt::LeftButton &&
        mouse->button() != Qt::MiddleButton)
      return false;
    if (event->type() == QEvent::MouseButtonRelease) {
      if (mouse->button() == Qt::MiddleButton)
        complete();
      else if (pick != None)
        choose(mouse->position(), mouse->modifiers());
    }
    return true;
  }
  void updatePickMethod() {
    const bool enabled = task == Local && pick == Entities &&
                         filter->currentIndex() < 2 && !singlePick->isChecked();
    pickMethod->setVisible(enabled);
    pickAngle->setVisible(enabled && pickMethod->currentIndex() == 1);
  }
  void prompt() {
    updatePickMethod();
    bool path = !queue.empty();
    filter->setVisible(task == Local && pick == Entities);
    singlePick->setVisible(task == Local && pick == Entities);
    sets->setVisible(task == Local && pick == Entities);
    done->setVisible(!path);
    propagate->setVisible(path && queue.size() > 1 &&
                          !layered(shapeFor(queue.first(), draft)));
    allRegions->setVisible(pick == Entities &&
                           (task == Controls || task == Type));
    done->setText(task == Generate ? "是" : "完成");
    done->setObjectName(task == Generate ? "mcYes" : "mcDone");
    for (auto b : {accept, flip, fresh, faces})
      b->setVisible(path);
    bar->show();
  }
  void start(Task requested) {
    if (w->active_ui_context_.mesh_running ||
        w->active_ui_context_.job_running || w->active_sketch_doc_) {
      tell("请先结束当前操作");
      return;
    }
    if (w->end_element_directions_)
      w->end_element_directions_();
    if (w->end_mesh_verification_)
      w->end_mesh_verification_();
    if (w->end_display_group_)
      w->end_display_group_();
    cancel();
    try {
      load();
    } catch (const std::exception &ex) {
      close();
      tell(QString::fromUtf8(ex.what()));
      return;
    }
    w->mesh_work_window_->hide();
    task = requested;
    draft = saved;
    showScene();
    paint(configured);
    if (task == Generate) {
      if (!configured) {
        idle();
        tell("请先指定部件种子");
        return;
      }
      prompt();
      tell(QString("确定为部件生成网格吗？  %1  ·  %2")
               .arg(panel->model_selector_->currentText().section('/', -1),
                    QFileInfo(panel->output_path_->text()).fileName()));
      return;
    }
    if (task == Global) {
      seedDialog();
      return;
    }
    if (task != Local && g.regions.size() == 1) {
      selected << g.regions.firstKey();
      complete();
      return;
    }
    pick = Entities;
    singlePick->setChecked(false);
    pickMethod->setCurrentIndex(0);
    filter->setCurrentIndex(0);
    enableItem(filter, 2, g.dim == 3, "只有三维部件可选体");
    prompt();
    tell(task == Local ? "选择要播种的边 · Shift 加选，Ctrl 移除，中键完成"
                       : "选择区域 · Shift 加选，Ctrl 移除，中键完成");
    paint();
  }
  void complete() {
    if (pick == FlipBias) {
      // Keep the checkbox in sync when the entire selection was flipped.
      if (flipped == selected) {
        flipped.clear();
        const QSignalBlocker block(reverse);
        reverse->setChecked(!reverse->isChecked());
      }
      pick = None;
      bar->hide();
      refreshSeeds();
      showForm();
      return;
    }
    if (task == Generate) {
      panel->set_mesh_generation_dim(g.dim);
      idle();
      panel->generate_mesh();
      return;
    }
    if (!queue.empty()) {
      if (pick != PathChoice)
        return;
      queue.removeFirst();
      if (!queue.empty())
        showPath();
      else {
        bar->hide();
        pick = None;
        refreshControls();
        showForm();
      }
      return;
    }
    if (selected.empty()) {
      tell("尚未选择，请先选择对象");
      return;
    }
    pick = None;
    bar->hide();
    paint();
    if (task == Local)
      seedDialog();
    else if (task == Controls)
      controlDialog();
    else if (task == Type)
      typeDialog();
  }
  void back() {
    if (pick == FlipBias) {
      flipped = beforeFlip;
      complete();
      return;
    }
    if (!queue.empty()) {
      draft.paths = saved.paths;
      queue.clear();
      source = 0;
      pick = None;
      bar->hide();
      refreshControls();
      showForm();
    } else
      idle();
  }
  QPushButton *button(QLayout *layout, QString id, QString title,
                      std::function<void()> fn) {
    auto b = new QPushButton(title);
    b->setObjectName(id);
    layout->addWidget(b);
    connect(b, &QPushButton::clicked, this, [fn] { fn(); });
    return b;
  }
  QComboBox *combo(QString id, QStringList items) {
    auto c = new QComboBox;
    c->setObjectName(id);
    c->addItems(items);
    return c;
  }
  QDoubleSpinBox *spin(QString name, double value, double max = 1.e6) {
    auto c = new QDoubleSpinBox;
    c->setObjectName(name);
    c->setDecimals(6);
    c->setRange(.000001, max);
    c->setValue(value);
    return c;
  }
  QVBoxLayout *dialog(QString title) {
    form = new QDialog(w, Qt::Tool);
    form->setWindowTitle(title);
    form->setFixedWidth(326);
    auto l = new QVBoxLayout(form);
    auto heading = new QLabel("<b>" + title + "</b>");
    l->addWidget(heading);
    connect(form, &QDialog::rejected, this, [this] { idle(); });
    return l;
  }
  void footer(QVBoxLayout *l, bool apply = false) {
    info = new QLabel;
    info->setObjectName("mcInfo");
    info->setWordWrap(true);
    info->setMinimumHeight(53);
    l->addWidget(info);
    auto line = new QHBoxLayout;
    l->addLayout(line);
    ok = button(line, "mcOK", "确定", [this] {
      if (task == Local || task == Global)
        refreshSeeds();
      if (!ok->isEnabled())
        return;
      const bool create = task == Local && createSet->isChecked();
      if (create && !createGeometrySet())
        return;
      saved = draft;
      persist();
      configured = true;
      panel->mesh_size_->setValue(saved.size);
      panel->mesh_topology_mode_->setCurrentIndex(
          panel->mesh_topology_mode_->findData(
              saved.methods.first() == 2 ||
                      layered(shapeFor(g.regions.firstKey(), saved))
                  ? 1
                  : 2));
      panel->elem_order_->setCurrentIndex(panel->elem_order_->findData(
          saved.orders.value(g.regions.firstKey(), 1)));
      panel->set_mesh_generation_dim(g.dim);
      idle();
      if (create) {
        // Projecting a structural edit restores the tree selection. Let that
        // happen only after committing the seeds, and keep the mesh context.
        const QSignalBlocker block(w->model_tree_);
        w->model_tree_adapter_->project_document();
        w->refresh_module_pages();
        w->refresh_part_tree();
      }
    });
    ok->setDefault(true);
    if (apply)
      button(line, "mcApply", "应用", [this] { refreshSeeds(); });
    button(line, "mcCancel", "取消", [this] { idle(); });
  }
  void showForm() {
    form->adjustSize();
    form->move(w->mapToGlobal(QPoint(12, 105)));
    form->show();
    form->raise();
  }
  QSet<QString> reservedSetNames() const {
    QSet<QString> names;
    auto root = w->find_root_item("Selections");
    for (int i = 0; root && i < root->childCount(); ++i)
      names << root->child(i)->text(0).toCaseFolded();
    return names;
  }
  QString setError() const {
    const auto name = setName->text().trimmed();
    if (!QRegularExpression("^[A-Za-z_][A-Za-z_0-9-]*$").match(name).hasMatch())
      return "集名须以字母或下划线开头，只能含字母、数字、下划线和连字符";
    if (reservedSetNames().contains(name.toCaseFolded()))
      return "已存在同名集，请更换名称";
    if (identity != owner() || members.expanded(g) != selected)
      return "选择已发生变化，请重新选择";
    return {};
  }
  bool createGeometrySet() {
    const auto history = typeHistory(g);
    ModelEdit change;
    change.kind = "Selections";
    change.name = setName->text().trimmed();
    change.params =
        members.data(g, history.owner(), history.featureId(), fromEnd);
    const auto result = w->apply_model_edits({change}, ModelSession::Draft);
    if (!result.ok) {
      note(result.error, false);
      return false;
    }
    return true;
  }
  void setPicker(const QString &preselect = {}) {
    if (task != Local || pick != Entities || form)
      return;
    const auto prior = selected;
    auto l = dialog("区域选择");
    auto list = new QListWidget;
    list->setObjectName("mcSeedSets");
    list->setMaximumHeight(230);
    l->addWidget(list);
    auto status = new QLabel("请选择用于播种的集");
    status->setObjectName("mcSetStatus");
    status->setWordWrap(true);
    l->addWidget(status);
    auto row = new QHBoxLayout;
    l->addLayout(row);
    auto dismiss = [this] {
      form->hide();
      form->deleteLater();
      form = nullptr;
    };
    auto use = button(row, "mcUseSet", "继续", [this, list, dismiss] {
      auto item = list->currentItem();
      if (!item)
        return;
      const auto data = item->data(Qt::UserRole).toMap();
      const auto history = typeHistory(g);
      if (identity != owner() || !members.restore(data, g, history.owner(),
                                                  history.featureId(), fromEnd))
        return;
      selected = members.expanded(g);
      dismiss();
      complete();
    });
    use->setEnabled(false);
    button(row, "mcViewport", "在视口中选择", [this, dismiss, prior] {
      dismiss();
      selected = prior;
      prompt();
      paint();
    });
    button(row, "mcSetCancel", "取消", [this] { idle(); });
    connect(list, &QListWidget::currentItemChanged, form,
            [this, status, use](QListWidgetItem *item) {
              const auto history = typeHistory(g);
              SeedSelection choice;
              QMap<int, bool> ends;
              const bool valid =
                  item &&
                  choice.restore(item->data(Qt::UserRole).toMap(), g,
                                 history.owner(), history.featureId(), ends);
              selected = choice.expanded(g);
              const bool permitted =
                  !singlePick->isChecked() ||
                  (choice.faces.isEmpty() && choice.cells.isEmpty());
              use->setEnabled(valid && permitted);
              status->setText(
                  !valid ? "部件、特征或几何已变化，请重选"
                  : !permitted
                      ? "单向偏置拾取仅支持边集"
                      : QString("边 %1 · 面 %2 · 体 %3\n共 %4 条播种边")
                            .arg(choice.edges.size())
                            .arg(choice.faces.size())
                            .arg(choice.cells.size())
                            .arg(selected.size()));
              paint();
            });
    connect(list, &QListWidget::itemDoubleClicked, use, &QPushButton::click);
    auto root = w->find_root_item("Selections");
    int target = -1;
    for (int i = 0; root && i < root->childCount(); ++i) {
      auto child = root->child(i);
      const auto data = child->data(0, PropertyEditor::kParamsRole).toMap();
      if (data.value("type") != "MeshSeedSet")
        continue;
      auto item = new QListWidgetItem(child->text(0), list);
      item->setData(Qt::UserRole, data);
      if (child->data(0, PropertyEditor::kObjectIdRole).toString() == preselect)
        target = list->row(item);
    }
    if (!list->count())
      status->setText("尚无播种集。请在视口选择后，勾选“创建集”。");
    if (target >= 0)
      list->setCurrentRow(target);
    bar->hide();
    showForm();
  }
  void seedDialog() {
    bool local = task == Local;
    auto l = dialog(local ? "局部种子" : "全局种子");
    auto grid = new QFormLayout;
    const int firstId =
        local ? *std::min_element(selected.cbegin(), selected.cend()) : 0;
    auto first = saved.seeds.value(firstId);
    if (local && !saved.seeds.contains(firstId))
      first.constraint = 1;
    size = spin("mcSize", first.size ? first.size : saved.size,
                local ? 1.e6 : 1000.);
    if (local) {
      auto tabs = new QTabWidget;
      l->addWidget(tabs);
      auto basic = new QWidget;
      basic->setLayout(grid);
      tabs->addTab(basic, "基本");
      tabs->setObjectName("mcSeedTabs");
      auto constraints = new QWidget;
      auto c = new QVBoxLayout(constraints);
      tabs->addTab(constraints, "约束");
      constraint =
          combo("mcConstraint",
                {"自由 · 允许增减", "部分约束 · 仅可增加", "固定 · 保持数量"});
      constraint->setCurrentIndex(first.constraint);
      c->addWidget(constraint);
      auto explain = new QLabel(
          "○ 自由，允许增减分段数\n△ 部分约束，只允许加密\n□ "
          "固定，保持分段数\n\n映射区域的对边统一分段，红色标出冲突。");
      explain->setWordWrap(true);
      c->addWidget(explain);
      c->addStretch();
      method = combo("mcMethod", {"按尺寸", "按数量", "删除局部种子"});
      const bool vertex =
          filter->currentIndex() == 3 || singlePick->isChecked();
      bool mixedSizing = false, mixedBias = false, mixedConstraint = false;
      bool hasUniform = false, hasBias = false;
      int pinned = 0;
      for (int id : selected) {
        auto other = saved.seeds.value(id);
        const bool localSeed = saved.seeds.contains(id);
        if (!localSeed)
          other.constraint = 1;
        if (other.anchor)
          ++pinned;
        else {
          hasUniform |= !other.bias;
          hasBias |= other.bias != 0;
        }
        mixedSizing |= localSeed != saved.seeds.contains(firstId) ||
                       other.size != first.size ||
                       (!other.size && other.count != first.count) ||
                       (selected.size() > 1 && other.anchor);
        mixedBias |=
            other.bias != first.bias || other.ratio != first.ratio ||
            other.reverse != first.reverse ||
            (first.bias == 1 && fromEnd.value(id) != fromEnd.value(firstId));
        mixedConstraint |= other.constraint != first.constraint;
      }
      if (mixedSizing || mixedBias || mixedConstraint) {
        method->addItem("保持原设置");
        constraint->addItem("保持原设置");
        if (mixedConstraint || mixedSizing)
          constraint->setCurrentIndex(AsIs);
      }
      grid->addRow("方法", method);
      method->setCurrentIndex(method->count() > AsIs       ? AsIs
                              : first.count && !first.size ? 1
                                                           : 0);
      count = new QSpinBox;
      count->setObjectName("mcCount");
      count->setRange(1, 100000);
      count->setValue(g.divisions(firstId, saved));
      grid->addRow("单元数量", count);
      grid->addRow("近似单元尺寸", size);
      bias = combo("mcBias", {"无", "单向", "双向"});
      if (method->count() > AsIs)
        bias->addItem("保持原设置");
      bias->setCurrentIndex(vertex                 ? 1
                            : bias->count() > AsIs ? AsIs
                                                   : first.bias);
      grid->addRow("偏置", bias);
      ratio = spin("mcRatio",
                   !first.anchor && first.ratio > 1 ? first.ratio : 4, 1000);
      const double low =
          first.size && first.bias ? first.size : saved.size / ratio->value();
      fine = spin("mcFine", low);
      coarse = spin("mcCoarse", low * ratio->value());
      grid->addRow("最小单元尺寸", fine);
      grid->addRow("最大单元尺寸", coarse);
      ratio->setMinimum(1);
      grid->addRow("偏置比", ratio);
      reverse = new QCheckBox("反向");
      reverse->setObjectName("mcReverse");
      reverse->setChecked(
          !vertex && bias->currentIndex() != AsIs &&
          (first.reverse ^ (first.bias == 1 && fromEnd.value(firstId))));
      auto selectFlip = button(grid, "mcSelectReverse", "选择反向边…", [this] {
        beforeFlip = flipped;
        form->hide();
        pick = FlipBias;
        prompt();
        tell("点击要反向的边 · 再点撤销，中键完成");
      });
      grid->addRow(reverse);
      pin = new QCheckBox("按边弧长指定节点");
      pin->setObjectName("mcPin");
      const bool batch = selected.size() > 1;
      pin->setChecked(!batch && first.anchor > 0);
      grid->addRow(pin);
      pinPolicy = combo("mcPinPolicy", {"保持原设置", "统一指定位置"});
      if (pinned)
        pinPolicy->addItem("移除指定节点");
      grid->addRow("指定节点", pinPolicy);
      const auto tip =
          "从每条边的黄色起点沿黄箭头方向量取弧长。指定节点会固定段数。"
          "平移扫掠时轮廓位置复制到各层，路径位置决定连通区域层高。";
      pin->setToolTip(tip);
      pinPolicy->setToolTip(tip);
      fraction =
          spin("mcFraction", first.anchor ? first.anchor * 100 : 50, 99.999999);
      fraction->setSuffix(" %");
      grid->addRow("距起点", fraction);
      morePins = new QLineEdit;
      morePins->setObjectName("mcMorePins");
      QStringList extra;
      for (double t : first.additional)
        extra << QString::number(t * 100, 'g', 12);
      morePins->setText(extra.join(", "));
      morePins->setPlaceholderText("按升序输入，例如 60, 80");
      grid->addRow("其余位置 (%)", morePins);
      growth = spin("mcGrowth", first.maxGrowth, 1000);
      growth->setMinimum(1);
      grid->addRow("相邻尺寸比上限", growth);
      auto toggle = [this, grid, selectFlip, hasUniform, hasBias, pinned,
                     batch] {
        bool enabled = method->currentIndex() != 2;
        const bool byCount = method->currentIndex() == 1;
        const bool fixed =
            enabled && (batch ? pinPolicy->currentIndex() == SetPins
                              : byCount && pin->isChecked());
        const bool preserve =
            batch && pinned && pinPolicy->currentIndex() == PreservePins;
        grid->setRowVisible(pin, !batch && byCount);
        grid->setRowVisible(pinPolicy, batch && enabled);
        const bool uniform =
            hasUniform || (batch && pinPolicy->currentIndex() == ClearPins);
        grid->setRowVisible(fraction, fixed);
        grid->setRowVisible(morePins, fixed);
        grid->setRowVisible(growth, fixed);
        enabled &= !fixed && !(preserve && pinned == selected.size());
        grid->setRowVisible(bias, enabled);
        const bool keepBias = bias->currentIndex() == AsIs;
        const bool biased =
            enabled && (keepBias ? hasBias : bias->currentIndex() != 0);
        const bool bySize = method->currentIndex() == 0;
        grid->setRowVisible(reverse, biased);
        grid->setRowVisible(selectFlip, biased);
        // Keeping the sizing also retains existing ratios and min/max pairs.
        grid->setRowVisible(ratio, biased && !keepBias &&
                                       (byCount || (!bySize && uniform)));
        qobject_cast<QLabel *>(grid->labelForField(ratio))
            ->setText(!byCount && hasBias && uniform ? "新增偏置比" : "偏置比");
        grid->setRowVisible(fine, biased && bySize);
        grid->setRowVisible(coarse, biased && bySize);
        reverse->setText(keepBias                    ? "反转各边原有偏置"
                         : bias->currentIndex() == 2 ? "中心加密"
                                                     : "反向");
        constraint->setEnabled(enabled);
        grid->setRowVisible(count, byCount);
        grid->setRowVisible(
            size, bySize && (!biased || (keepBias && uniform) || preserve));
        refreshSeeds();
      };
      connect(pinPolicy, &QComboBox::currentIndexChanged, form, [this, toggle] {
        flipped.clear();
        toggle();
      });
      connect(pin, &QCheckBox::toggled, form, toggle);
      connect(morePins, &QLineEdit::textChanged, form, toggle);
      connect(fraction, &QDoubleSpinBox::valueChanged, form, toggle);
      connect(growth, &QDoubleSpinBox::valueChanged, form, toggle);
      connect(method, &QComboBox::currentIndexChanged, form, toggle);
      connect(fine, &QDoubleSpinBox::valueChanged, form, toggle);
      connect(coarse, &QDoubleSpinBox::valueChanged, form, toggle);
      connect(bias, &QComboBox::currentIndexChanged, form, [this, toggle] {
        flipped.clear();
        const QSignalBlocker blocker(reverse);
        reverse->setChecked(false);
        toggle();
      });
      connect(constraint, &QComboBox::currentIndexChanged, form, toggle);
      connect(ratio, &QDoubleSpinBox::valueChanged, form, toggle);
      connect(reverse, &QCheckBox::toggled, form, toggle);
      connect(count, &QSpinBox::valueChanged, form, [this] { refreshSeeds(); });
      auto row = new QHBoxLayout;
      l->addLayout(row);
      createSet = new QCheckBox("创建集");
      createSet->setObjectName("mcCreateSet");
      row->addWidget(createSet);
      setName = new QLineEdit;
      setName->setObjectName("mcSetName");
      setName->setAccessibleName("集名称");
      const auto taken = reservedSetNames();
      int next = 1;
      while (taken.contains("set-" + QString::number(next)))
        ++next;
      setName->setText("Set-" + QString::number(next));
      setName->setEnabled(false);
      row->addWidget(setName);
      connect(createSet, &QCheckBox::toggled, setName, &QLineEdit::setEnabled);
      connect(createSet, &QCheckBox::toggled, form, [this] { refreshSeeds(); });
      connect(setName, &QLineEdit::textChanged, form,
              [this] { refreshSeeds(); });
      footer(l, true);
      toggle();
    } else {
      l->addLayout(grid);
      grid->addRow("近似全局尺寸", size);
      curvature = new QCheckBox("曲率控制");
      curvature->setObjectName("mcCurvature");
      grid->addRow(curvature);
      deviation = spin("mcDeviation", draft.deviation, .5);
      deviation->setMinimum(.001);
      minimum = spin("mcMinimum", draft.minimum, 1.);
      minimum->setMinimum(.01);
      grid->addRow("最大偏差因子", deviation);
      grid->addRow("最小尺寸比例", minimum);
      curvature->setChecked(saved.curvature);
      for (auto x : {deviation, minimum}) {
        x->setEnabled(saved.curvature);
        connect(curvature, &QCheckBox::toggled, x, &QWidget::setEnabled);
        connect(x, &QDoubleSpinBox::valueChanged, form,
                [this] { refreshSeeds(); });
      }
      connect(curvature, &QCheckBox::toggled, form, [this] { refreshSeeds(); });
      footer(l, true);
      refreshSeeds();
    }
    connect(size, &QDoubleSpinBox::valueChanged, form,
            [this] { refreshSeeds(); });
    showForm();
  }
  void refreshSeeds() {
    int pinnedEdges = 0;
    if (task == Local) {
      const bool batch = selected.size() > 1;
      const bool assign =
          method->currentIndex() != 2 &&
          (batch ? pinPolicy->currentIndex() == SetPins
                 : method->currentIndex() == 1 && pin->isChecked());
      QList<double> extra;
      if (assign && !morePins->text().trimmed().isEmpty()) {
        double previous = fraction->value();
        for (const auto &s :
             morePins->text().split(QRegularExpression("[,，]"))) {
          const double next = s.trimmed().toDouble();
          if (!(next > previous && next < 100)) {
            draft.seeds = saved.seeds;
            bad = selected;
            paint();
            note("指定位置须按升序填写，不可重复，且须小于 100%。", false);
            return;
          }
          extra << next / 100.;
          previous = next;
        }
      }
      const bool keepSizing = method->currentIndex() == AsIs;
      const bool keepBias = bias->currentIndex() == AsIs;
      const bool keepConstraint = constraint->currentIndex() == AsIs;
      QMap<int, QString> pinErrors;
      // Each preview starts at the last commit, including inherited seeds.
      draft.seeds = saved.seeds;
      for (int e : selected) {
        if (method->currentIndex() == 2)
          draft.seeds.remove(e);
        else {
          const bool inherited = !saved.seeds.contains(e);
          Seed original = saved.seeds.value(e);
          // A pin's fitted spacing is derived, not a user-selected bias.
          // Re-fit it before applying ordinary edge controls to the other
          // edges.
          const bool preserve = batch && original.anchor &&
                                pinPolicy->currentIndex() == PreservePins;
          if (assign || preserve) {
            ++pinnedEdges;
            if (preserve && keepSizing)
              continue;
            Seed value;
            value.maxGrowth = assign ? growth->value() : original.maxGrowth;
            if (keepSizing)
              value.count = g.divisions(e, saved);
            else if (method->currentIndex() == 1)
              value.count = count->value();
            else
              value.count = int(
                  qMin(100001., std::ceil(g.edges[e].length / size->value())));
            const auto &positions = assign ? extra : original.additional;
            if (value.count > 100000 ||
                !value.fitMultiple(assign ? fraction->value() / 100.
                                          : original.anchor,
                                   positions)) {
              if (value.count > 100000)
                pinErrors[e] =
                    QString("边 %1 的指定节点分段过密，请调大尺寸").arg(e);
              else if (value.count < positions.size() + 2)
                pinErrors[e] =
                    QString("边 %1 有 %2 个指定节点，至少需要 %3 段。")
                        .arg(e)
                        .arg(positions.size() + 1)
                        .arg(positions.size() + 2);
              else
                pinErrors[e] = QString("边 %1 "
                                       "无法满足节点位置和过渡限制，请增加段数"
                                       "或放宽相邻尺寸比")
                                   .arg(e);
              continue;
            }
            draft.seeds[e] = value;
            continue;
          }
          if (batch && original.anchor &&
              pinPolicy->currentIndex() == ClearPins) {
            original = Seed{original.count, 0};
            original.constraint = 2;
            draft.seeds[e] = original;
          }
          const bool flip = reverse->isChecked() ^ flipped.contains(e);
          const int mode = keepBias ? original.bias : bias->currentIndex();
          const int limit = keepConstraint
                                ? (inherited ? 1 : original.constraint)
                                : constraint->currentIndex();
          if (keepSizing && keepBias && (!mode || !flip) &&
              (keepConstraint || (!inherited && limit == original.constraint)))
            continue;
          if (keepSizing && keepBias && !inherited) {
            auto &value = draft.seeds[e];
            value.constraint = limit;
            if (value.bias && flip)
              value.reverse = !value.reverse;
            continue;
          }
          Seed a;
          if (keepSizing) {
            a.size = inherited ? g.instanceSizes.value(e, saved.size)
                               : original.size;
            a.count = a.size ? 0 : original.count;
          } else if (method->currentIndex() == 1)
            a.count = count->value();
          else
            a.size = size->value();
          a.bias = mode;
          a.ratio = !mode ? 1.
                    : (keepBias || (keepSizing && original.bias))
                        ? original.ratio
                        : ratio->value();
          a.constraint = limit;
          a.reverse =
              mode && (flip ^ (keepBias ? original.reverse
                                        : mode == 1 && fromEnd.value(e)));
          if (a.bias) {
            if (!method->currentIndex()) {
              a.size = fine->value();
              a.ratio = coarse->value() / a.size;
            }
            if (a.ratio <= 1 || a.ratio > 1000) {
              draft.seeds = saved.seeds;
              bad = selected;
              note(method->currentIndex()
                       ? "偏置比必须大于 1"
                       : "最大尺寸须大于最小尺寸，偏置比不能超过 1000",
                   false);
              paint();
              return;
            }
            if (a.size)
              a.count = a.countForSizes(g.edges[e].length);
          }
          draft.seeds[e] = a;
        }
      }
      if (!pinErrors.isEmpty()) {
        // Show all conflicting edges, including when different limits fail.
        draft.seeds = saved.seeds;
        bad = QSet<int>(pinErrors.keyBegin(), pinErrors.keyEnd());
        QStringList messages = pinErrors.values().mid(0, 2);
        if (pinErrors.size() > 2)
          messages << QString("另有 %1 条冲突边已用红色标记。")
                          .arg(pinErrors.size() - 2);
        note(messages.join("\n"), false);
        paint();
        return;
      }
    } else {
      draft.size = size->value();
      draft.curvature = curvature->isChecked();
      draft.deviation = deviation->value();
      draft.minimum = minimum->value();
    }
    QMap<int, int> counts;
    bad.clear();
    QString error = g.resolve(draft, counts, bad);
    if (error.isEmpty()) {
      QMap<int, MeshJobSpec::Sweep> plans;
      error = sweepPlan(draft, counts, plans, bad);
    }
    if (error.isEmpty())
      for (int n : counts)
        if (n > 100000)
          error = "分段过密，请调大尺寸";
    if (error.isEmpty() && task == Local && createSet->isChecked())
      error = setError();
    if (!error.isEmpty())
      note(error, false);
    else if (pinnedEdges && selected.size() > 1) {
      int low = 100000, high = 0;
      for (int e : selected) {
        if (!draft.seeds.value(e).anchor)
          continue;
        low = qMin(low, counts.value(e));
        high = qMax(high, counts.value(e));
      }
      note(QString("%1 条边按指定位置固定 %2 段。%3")
               .arg(pinnedEdges)
               .arg(low == high ? QString::number(low)
                                : QString("%1～%2").arg(low).arg(high))
               .arg(pinnedEdges == selected.size()
                        ? "黄箭头指向弧长增加方向。"
                        : "偏置和约束只作用于其余边。"));
    } else if (task == Local && selected.size() > 1 &&
               method->currentIndex() != 2 &&
               pinPolicy->currentIndex() == ClearPins)
      note("将移除所选边的指定节点，确定后生效。");
    else if (pinnedEdges) {
      const auto a = draft.seeds.value(*selected.begin());
      auto p = g.edges[*selected.begin()].at(a.anchor);
      if (!a.additional.empty())
        note(QString("固定 %1 段 · %2 个指定节点\n沿黄箭头方向量取弧长。")
                 .arg(a.count)
                 .arg(a.additional.size() + 1));
      else
        note(QString("固定 %1 段 · 相邻尺寸比 %2\n节点 (%3, %4, %5)")
                 .arg(a.count)
                 .arg(std::pow(a.ratio, 1. / (a.count - 1)), 0, 'g', 5)
                 .arg(p.x())
                 .arg(p.y())
                 .arg(p.z()));
    } else if (task == Local && method->currentIndex() != 2 &&
               (method->currentIndex() == AsIs ||
                bias->currentIndex() == AsIs ||
                constraint->currentIndex() == AsIs))
      note(QString("%1 条边 · %2 · 偏置%3\n约束%4")
               .arg(selected.size())
               .arg(method->currentText(), bias->currentText(),
                    constraint->currentText()));
    else if (task == Local && method->currentIndex() == 2)
      note("选中边将恢复为部件种子，按确定生效。");
    else if (task == Local && bias->currentIndex()) {
      int id = *selected.begin();
      auto a = draft.seeds.value(id);
      note(QString("%1 条边 · 首条边 %2 段 · 偏置比 "
                   "%3\n红箭头指向加密处，品红为局部种子")
               .arg(selected.size())
               .arg(counts[id])
               .arg(a.ratio, 0, 'g', 6));
    } else if (task == Local)
      note(QString("%1 条边 · 首条边 %2 段\n品红为局部种子，白色为部件种子")
               .arg(selected.size())
               .arg(counts[*selected.begin()]));
    else
      note(
          QString("预览 %1 条边 · 局部种子优先\n自由网格的实际分段由生成器调整")
              .arg(counts.size()));
    paint();
  }
  void propagatePath() {
    if (pick != PathChoice || queue.empty())
      return;
    auto paths = draft.paths;
    QSet<int> pending(queue.begin() + 1, queue.end());
    // Earlier accepted regions and the current one are independent sources.
    // Only publish when all their shared rails agree on the direction.
    QList<int> ready;
    for (int r : selected)
      if (!pending.contains(r))
        ready.append(r);
    std::sort(ready.begin(), ready.end());
    QHash<int, int> starts;
    while (!ready.empty()) {
      int r = ready.takeFirst();
      auto path = paths.value(r);
      for (int edge : g.regionEdges(r)) {
        auto ends = g.edges[edge].ends;
        if (ends.size() != 2)
          continue;
        const auto from = g.faceLoop(path.from), to = g.faceLoop(path.to);
        if (!from.contains(ends.first()))
          std::swap(ends.first(), ends.last());
        if (!from.contains(ends.first()) || !to.contains(ends.last()))
          continue;
        if (starts.contains(edge) && starts.value(edge) != ends.first()) {
          bad = {edge};
          paint();
          tell(QString("共享边 %1 方向冲突，请反向或重新指定两面").arg(edge));
          return;
        }
        starts[edge] = ends.first();
        for (int next : pending.values()) {
          auto p = g.pathFor(next, edge);
          if (!p.edge)
            continue;
          if (!g.faceLoop(p.from).contains(ends.first()))
            p.flip();
          if (!g.faceLoop(p.from).contains(ends.first()) ||
              !g.faceLoop(p.to).contains(ends.last()) ||
              g.corners(next, p).isEmpty())
            continue;
          paths[next] = p;
          pending.remove(next);
          ready << next;
        }
      }
    }
    if (!pending.empty()) {
      int failed = *pending.begin();
      bad = g.regionEdges(failed);
      paint();
      tell(QString("体 %1 没有共用的扫掠边，已标红。请逐区指定路径")
               .arg(failed));
      return;
    }
    bad.clear();
    draft.paths = paths;
    queue = {queue.first()};
    complete();
  }
  void showPath(bool changed = false) {
    bad.clear();
    int r = queue.first();
    auto &p = draft.paths[r];
    if (!p.edge)
      for (int e : g.regionEdges(r).values()) {
        p = g.pathFor(r, e);
        if (p.edge)
          break;
      }
    source = 0;
    pick = PathChoice;
    accept->setText(changed ? "是" : "接受高亮");
    prompt();
    tell(QString("体 %1 · 边 %2 · 面 %3 → %4")
             .arg(r)
             .arg(p.edge)
             .arg(p.from)
             .arg(p.to));
    paint();
  }
  void controlDialog() {
    auto l = dialog("网格控制");
    auto grid = new QFormLayout;
    l->addLayout(grid);
    shape = combo("mcShape", {"Hex  六面体", "Hex-dominated", "Tet  四面体",
                              "Wedge  楔形", "Quad  四边形", "Tri  三角形"});
    tech = combo("mcTechnique", {"结构化", "扫掠", "自由", "自底向上"});
    grid->addRow("单元形状", shape);
    grid->addRow("技术", tech);
    layers = new QSpinBox;
    layers->setObjectName("mcLayers");
    layers->setRange(1, 10000);
    layers->setValue(saved.layers.value(*selected.begin(), 4));
    layers->setPrefix("自底向上 · 拉伸层数  ");
    l->addWidget(layers);
    connect(layers, &QSpinBox::valueChanged, form,
            [this] { refreshControls(); });
    redefine = button(l, "mcRedefine", "重新定义扫掠路径…", [this] {
      form->hide();
      queue = selected.values();
      std::sort(queue.begin(), queue.end());
      showPath();
    });
    retry = button(l, "mcRetry", "回选失败区域…", [this] {
      const int region = failedRegion;
      cancel();
      task = Controls;
      selected = {region};
      pick = Entities;
      prompt();
      paint();
      tell(QString("已回选区域 %1 · 可重新选择，中键返回网格控制").arg(region));
    });
    int t = saved.methods[*selected.begin()];
    const int firstShape = shapeFor(*selected.begin(), saved);
    const bool mixed =
        std::any_of(selected.cbegin(), selected.cend(),
                    [&](int r) { return shapeFor(r, saved) != firstShape; });
    shape->setPlaceholderText("多个形状");
    shape->setCurrentIndex(mixed ? -1 : firstShape);
    const bool mixedTechnique =
        !mixed && std::any_of(selected.cbegin(), selected.cend(), [&](int r) {
          return saved.methods.value(r) != t ||
                 (t == 3 && saved.layers.value(r) != layers->value());
        });
    tech->setPlaceholderText("技术或层数不同");
    tech->setCurrentIndex(mixedTechnique ? -1 : t);
    connect(shape, &QComboBox::currentIndexChanged, form,
            [this] { refreshControls(); });
    connect(tech, &QComboBox::currentIndexChanged, form,
            [this] { refreshControls(); });
    footer(l);
    refreshControls();
    showForm();
  }
  void refreshControls() {
    QString reason;
    failedRegion = 0;
    bad.clear();
    for (int r : selected)
      if (!(reason = g.reason(r)).isEmpty()) {
        failedRegion = r;
        const auto edges = g.regionEdges(r);
        for (int e : edges)
          if (g.edges[e].points.size() > 2)
            bad << e;
        if (bad.empty())
          bad = edges;
        break;
      }
    const bool valid = reason.isEmpty(), volume = g.dim == 3;
    bool canLayer = volume;
    for (int r : selected)
      if (!g.autoPath(r, true).edge)
        canLayer = false;
    enableItem(shape, 0, valid && volume, reason);
    enableItem(shape, 1, canLayer, "需要可沿直线平移的等截面体");
    enableItem(shape, 2, volume, "需要体区域");
    enableItem(shape, 3, canLayer, "需要可沿直线平移的等截面体");
    enableItem(shape, 4, !volume && valid, reason);
    enableItem(shape, 5, !volume, "需要面区域");
    int index = shape->currentIndex();
    tech->setEnabled(index >= 0);
    if (index < 0) {
      retry->hide();
      layers->hide();
      redefine->hide();
      note("各区形状不同。请选择统一形状，或取消以保留各区设置。", false);
      return;
    }
    const bool layer = layered(index);
    retry->setVisible(!valid && !layer);
    const bool free = index == 2 || index == 5;
    enableItem(tech, 0, valid && !free && !layer,
               "仅适用于可映射的 Hex 或 Quad");
    enableItem(tech, 1, volume && !free && (valid || layer),
               "请选择可扫掠的体和形状");
    enableItem(tech, 2, free, "请选择 Tet 或 Tri");
    enableItem(tech, 3, layer,
               "选择六面体主导或楔形，在等截面体上从源面逐层拉伸");
    QSignalBlocker lock(tech);
    if (tech->currentIndex() < 0 && !free && volume) {
      layers->hide();
      redefine->hide();
      note("所选区域的技术或层数不同。请选择统一技术，或取消以保留各区设置。",
           false);
      return;
    }
    if (free)
      tech->setCurrentIndex(2);
    else if (layer) {
      if (tech->currentIndex() != 3)
        tech->setCurrentIndex(1);
    } else if (tech->currentIndex() > 1 || !volume)
      tech->setCurrentIndex(0);
    int t = tech->currentIndex();
    layers->setVisible(t == 3);
    redefine->setVisible(t == 1 || t == 3);
    redefine->setText(t == 3 ? "指定拉伸源面与目标面…" : "重新定义扫掠路径…");
    QStringList routes;
    if (layer)
      bad.clear();
    for (int r : selected) {
      draft.shapes[r] = index;
      draft.methods[r] = t;
      if (t != 1 && t != 3)
        continue;
      if (t == 3)
        draft.layers[r] = layers->value();
      auto &p = draft.paths[r];
      if (!p.edge ||
          (layer ? !g.extrusion(r, p.edge).edge : g.corners(r, p).isEmpty()))
        p = g.autoPath(r, layer);
      if (!p.edge ||
          (layer ? !g.extrusion(r, p.edge).edge : g.corners(r, p).isEmpty())) {
        failedRegion = r;
        retry->show();
        bad = g.regionEdges(r);
        note(QString("区域 %1 无法确定扫掠路径，请重新选择端面与路径边").arg(r),
             false);
        paint();
        return;
      }
      routes << QString("体 %1 · 面 %2 → %3 · 边 %4")
                    .arg(r)
                    .arg(p.from)
                    .arg(p.to)
                    .arg(p.edge);
    }
    QMap<int, int> counts;
    QString problem = g.resolve(draft, counts, bad);
    if (problem.isEmpty() && layer) {
      QMap<int, MeshJobSpec::Sweep> plans;
      problem = sweepPlan(draft, counts, plans, bad);
      if (problem.isEmpty() &&
          std::any_of(plans.cbegin(), plans.cend(),
                      [](const auto &plan) { return plan.reverseStack; }))
        routes << "反向路径分层一致，保留各区方向并共享节点";
    }
    if (!problem.isEmpty())
      note(problem, false);
    else if (!valid && !layer)
      note(reason +
           (canLayer ? " 可选择 Hex-dominated 或 Wedge 进行平移扫掠。" : ""));
    else
      note(routes.empty()
               ? QString("已选择 %1 个区域 · %2\n确定后通过“网格 → 部件”生成")
                     .arg(selected.size())
                     .arg(tech->currentText())
               : routes.join("\n"));
    paint();
  }

  void typeDialog() {
    auto l = dialog("单元类型");
    auto grid = new QFormLayout;
    l->addLayout(grid);
    auto lib = combo("mcLibrary",
                     {"Gmsh / MOOSE", "Abaqus/Standard", "Abaqus/Explicit"});
    for (int i : {1, 2})
      enableItem(lib, i, false, "未接入该求解器");
    grid->addRow("单元库", lib);
    order = combo("mcOrder", {"线性", "二次"});
    grid->addRow("几何阶次", order);
    const int initialOrder = saved.orders.value(*selected.begin(), 1);
    const bool mixed =
        std::any_of(selected.cbegin(), selected.cend(), [&](int r) {
          return saved.orders.value(r, 1) != initialOrder;
        });
    order->setPlaceholderText("多个阶次");
    order->setCurrentIndex(mixed ? -1 : initialOrder - 1);
    auto family = combo("mcFamily", {"三维应力", "平面应力", "热传导"});
    auto familyOf = [&](int r) {
      const int value = saved.families.value(r, -1);
      return value < 0 ? (g.dim == 3 ? 0 : 1) : value;
    };
    const int currentFamily = familyOf(*selected.begin());
    const bool mixedFamily =
        std::any_of(selected.cbegin(), selected.cend(),
                    [&](int r) { return familyOf(r) != currentFamily; });
    family->setPlaceholderText("多个分析族");
    family->setCurrentIndex(mixedFamily ? -1 : currentFamily);
    enableItem(family, 0, g.dim == 3, "需要体区域");
    enableItem(family, 1, g.dim == 2, "需要面区域");
    family->setObjectName("mcFamily");
    grid->addRow("分析族", family);
    auto tabs = new QTabBar;
    tabs->setObjectName("mcShapes");
    l->addWidget(tabs);
    QStringList labels{"Hex", "Wedge", "Tet", "Quad", "Tri"};
    QSet<int> activeTabs;
    for (int r : selected) {
      const int element = shapeFor(r, draft);
      activeTabs.insert(QList<int>{0, 0, 2, 1, 3, 4}.at(element));
      if (element == 1)
        activeTabs.insert(1);
    }
    const int idx = *std::min_element(activeTabs.cbegin(), activeTabs.cend());
    for (int i = 0; i < labels.size(); ++i) {
      tabs->addTab(labels[i]);
      tabs->setTabEnabled(i, activeTabs.contains(i));
      if (!tabs->isTabEnabled(i))
        tabs->setTabToolTip(i, "请先在网格控制中更改单元形状");
    }
    tabs->setCurrentIndex(idx);
    auto options = new QGroupBox("单元控制");
    auto fields = new QGridLayout(options);
    int i = 0;
    for (auto s : {"完全积分", "减缩积分", "非协调模式", "杂交"}) {
      auto c = new QCheckBox(s);
      c->setEnabled(false);
      c->setToolTip("当前网格格式不包含 Abaqus 单元公式，求解未验证");
      fields->addWidget(c, i / 2, i % 2);
      ++i;
    }
    l->addWidget(options);
    footer(l);
    auto update = [this, tabs, family] {
      int idx = tabs->currentIndex();
      int degree = order->currentIndex() + 1;
      if (degree == 0 || family->currentIndex() < 0) {
        note("各区设置不同。请选择统一的几何阶次和分析族，或取消以保留原设置。",
             false);
        return;
      }
      for (int r : selected) {
        draft.orders[r] = degree;
        draft.families[r] = family->currentIndex();
      }
      if (auto problem = orderConflict(draft); !problem.isEmpty()) {
        note(problem, false);
        return;
      }
      const char *names[][2] = {{"HEX8", "HEX27"},
                                {"WEDGE6", "WEDGE18"},
                                {"TET4", "TET10"},
                                {"QUAD4", "QUAD9"},
                                {"TRI3", "TRI6"}};
      QString tip = family->currentIndex() == 2
                        ? "传热材料及求解输入需另行核对"
                        : "薄板需复核厚度划分，近不可压缩材料需复核体积锁定。";
      if (idx == 0)
        tip = degree == 1 ? "与 C3D8 / C3D8R 同为 8 "
                            "节点。网格不决定积分公式。薄板需复核厚度层数。"
                          : "27 节点含面心及体心，不能作为 C3D20 或 C3D20R。";
      note(QString("%1 · 可生成 · MSH %2 · 求解未验证\n%3")
               .arg(names[idx][degree - 1],
                    degree == 1 ? "可读" : "保留二次节点", tip));
    };
    connect(tabs, &QTabBar::currentChanged, form, update);
    connect(order, &QComboBox::currentIndexChanged, form, update);
    connect(family, &QComboBox::currentIndexChanged, form, update);
    update();
    showForm();
  }

public:
  MeshControls(MainWindow *window, QVBoxLayout *center, QVBoxLayout *toolbar)
      : QObject(window), w(window), v(w->viewer_), panel(w->gmsh_panel_) {
    scene->SetBackground(.79, .86, .93);
    scene->SetBackground2(.15, .27, .44);
    scene->GradientBackgroundOn();
    auto mesh = w->findChild<QMenu *>("meshMenu");
    seed = new QMenu("种子", w);
    w->menuBar()->insertMenu(mesh->menuAction(), seed);
    auto add = [&](Task t, QString name, QString label, QString id) {
      auto a = new QAction(name, this);
      if (t == Local || t == Global)
        seed->addAction(a);
      else
        mesh->insertAction(w->action_mesh_, a);
      a->setIconText(label);
      a->setObjectName(id + "Action");
      connect(a, &QAction::triggered, this, [this, t] { start(t); });
      auto b = new QToolButton;
      b->setDefaultAction(a);
      b->setObjectName(id);
      b->setAutoRaise(true);
      stageCommandIcon(b, (t == Local || t == Global ? "种子 → " : "网格 → ") + a->text());
      b->setFixedSize(36, 30);
      toolbar->insertWidget(tools.size(), b, 0, Qt::AlignHCenter);
      tools << b;
    };
    add(Global, "部件…", "全局", "mcPartSeed");
    add(Local, "边…", "局部", "mcEdgeSeed");
    add(Controls, "控制…", "控制", "mcControls");
    add(Type, "单元类型…", "单元", "mcType");
    add(Generate, "部件…", "划分", "mcGenerate");
    bar = new QWidget;
    center->addWidget(bar);
    auto line = new QHBoxLayout(bar);
    button(line, "mcAbort", "取消", [this] { back(); });
    filter = combo("mcFilter", {"边", "面", "体", "顶点及相连边"});
    line->addWidget(filter);
    singlePick = new QCheckBox("单向偏置拾取");
    singlePick->setObjectName("mcSinglePick");
    pickMethod = combo("mcPickMethod", {"逐个", "按角度"});
    pickMethod->setAccessibleName("选择方法");
    pickAngle = new QDoubleSpinBox;
    pickAngle->setObjectName("mcPickAngle");
    pickAngle->setAccessibleName("扩选角度");
    pickAngle->setRange(0., 90.);
    pickAngle->setDecimals(1);
    pickAngle->setValue(20.);
    pickAngle->setSuffix("°");
    pickAngle->setToolTip("沿相邻边或面扩选，转角达到设定值时停止。");
    line->addWidget(pickMethod);
    line->addWidget(pickAngle);
    line->addWidget(singlePick);
    connect(filter, &QComboBox::currentIndexChanged, this,
            [this] { updatePickMethod(); });
    connect(pickMethod, &QComboBox::currentIndexChanged, this,
            [this] { updatePickMethod(); });
    connect(singlePick, &QCheckBox::toggled, this, [this](bool checked) {
      if (checked)
        filter->setCurrentIndex(0);
      filter->setEnabled(!checked);
      updatePickMethod();
      if (task == Local && pick == Entities) {
        fromEnd.clear();
        members = {};
        selected.clear();
        tell(checked ? "靠近加密端选择边，中键完成"
                     : "选择边、面或体，中键完成");
        paint();
      }
    });
    hint = new QLabel;
    hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    line->addWidget(hint, 1);
    sets = button(line, "mcSets", "集…", [this] { setPicker(); });
    allRegions = button(line, "mcAll", "全选", [this] {
      selected.clear();
      for (int r : g.regions.keys())
        selected.insert(r);
      tell(QString("已选择 %1 个区域 · 中键完成").arg(selected.size()));
      paint();
    });
    propagate = button(line, "mcPropagate", "沿共享边传递",
                       [this] { propagatePath(); });
    done = button(line, "mcDone", "完成", [this] { complete(); });
    accept = button(line, "mcAccept", "接受高亮", [this] { complete(); });
    flip = button(line, "mcFlip", "反向", [this] {
      draft.paths[queue.first()].flip();
      showPath(true);
    });
    fresh = button(line, "mcNewEdge", "另选边", [this] {
      pick = PathEdge;
      tell("选择新的路径边，点击靠近终点的一端");
    });
    faces = button(line, "mcFaces", "指定两面", [this] {
      pick = Source;
      source = 0;
      tell("选择源面");
      paint();
    });
    bar->hide();
    v->vtk_widget_->installEventFilter(this);
    panel->apply_mesh_controls_ = [this](MeshJobSpec &spec) {
      attributes(spec);
    };
    w->end_mesh_controls_ = [this] { close(); };
    w->open_mesh_seed_set_ = [this](QString id) {
      w->module_tabs_->setCurrentIndex(9);
      start(Local);
      setPicker(id);
    };
    w->confirm_part_mesh_ = [this] {
      if (w->module_tabs_->currentIndex() != 9 || !panel->model_loaded_ ||
          (panel->prism_provider_ && !panel->prism_provider_().isEmpty()))
        return false;
      start(Generate);
      return true;
    };
    auto change = [this](int tab) {
      seed->menuAction()->setVisible(tab == 9);
      for (auto b : tools) {
        b->setVisible(tab == 9);
        b->defaultAction()->setVisible(tab == 9);
      }
      if (tab != 9) {
        close();
        return;
      }
      w->mesh_work_window_->hide();
      if (panel->model_loaded_ && v->current_file().isEmpty() &&
          !w->active_ui_context_.mesh_running) {
        try {
          load();
          draft = saved;
          showScene();
          paint(configured);
        } catch (const std::exception &) {
          close();
        }
      }
    };
    connect(w->module_tabs_, &QTabBar::currentChanged, this, change);
    // Keep the part visible during generation. Restore the chosen viewpoint
    // after the mesh reader resets its camera to the front view.
    connect(panel, &GmshPanel::mesh_generation_started, this, [this] {
      if (preview) {
        generating = vtkSmartPointer<vtkCamera>::New();
        generating->DeepCopy(scene->GetActiveCamera());
        idle();
      }
    });
    connect(panel, &GmshPanel::mesh_generation_finished, this,
            [this](bool success) {
              if (generating && success &&
                  w->module_tabs_->currentIndex() == 9) {
                v->renderer_->GetActiveCamera()->DeepCopy(generating);
                v->renderer_->ResetCameraClippingRange();
                v->render_window_->Render();
              }
              generating = nullptr;
            });
    connect(panel, &GmshPanel::mesh_written, this, [this](QString path) {
      close();
      lastGeometry = g.key;
      lastFile = generatedFree ? path : QString();
    });
    w->refine_mesh_ = [this](const QString &file, const QVector3D &center,
                             bool commit) {
      if (!configured || identity != owner() || lastFile != file ||
          g.key != lastGeometry || !generatedFree ||
          saved.methods.first() != 2 || w->active_ui_context_.mesh_running ||
          w->active_ui_context_.job_running || refinement.radius > 0)
        return false;
      if (!commit)
        return true;
      previousOutput = panel->output_path_->text();
      QFileInfo original(file);
      auto out = original.dir().filePath(
          original.completeBaseName() + "-refined-" +
          QUuid::createUuid().toString(QUuid::Id128).left(8) + ".msh");
      panel->set_mesh_output_path(out);
      refinement = {center.x(), center.y(), center.z(), saved.size * 2.,
                    saved.size * .5};
      panel->generate_mesh();
      return true;
    };
    connect(panel, &GmshPanel::mesh_generation_finished, this,
            [this](bool success) {
              if (refinement.radius > 0 && !success)
                panel->set_mesh_output_path(previousOutput);
              refinement = {};
            });
    connect(
        panel->model_selector_, &QComboBox::currentIndexChanged, this,
        [this](int index) {
          close();
          if (index < 0)
            return;
          QTimer::singleShot(0, this, [this, index] {
            if (w->module_tabs_->currentIndex() != 9 || !panel->model_loaded_ ||
                index != panel->model_selector_->currentIndex() ||
                w->active_ui_context_.mesh_running || task != Idle || preview)
              return;
            try {
              load();
              draft = saved;
              showScene();
              paint(configured);
            } catch (const std::exception &) {
              close();
            }
          });
        });
    connect(w->model_tree_, &QTreeWidget::currentItemChanged, this,
            [this] { close(); });
    connect(w, &MainWindow::modelAboutToChange, this, [this] {
      close();
      g = {};
      identity.clear();
      configured = false;
      lastFile.clear();
    });
    connect(w->action_new_, &QAction::triggered, this, [this] {
      close();
      panel->setProperty("meshControlsJson", QVariant());
      lastFile.clear();
      g = {};
      configured = false;
    });
    connect(w->action_preview_mesh_, &QAction::triggered, this,
            [this] { close(); });
    connect(w->stage_left_toolbar_, &StageLeftToolbar::mesh_workspace_requested,
            this, [this] { close(); });
    change(w->module_tabs_->currentIndex());
  }
};
void MainWindow::setup_mesh_controls(QVBoxLayout *center, QVBoxLayout *tools) {
  new MeshControls(this, center, tools);
}
} // namespace gmp
#endif
