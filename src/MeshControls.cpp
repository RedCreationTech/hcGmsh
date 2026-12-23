#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "MeshControlGeometry.h"
#include "gmp/GmshMesher.h"
#include "gmp/GmshPanel.h"
#include "gmp/MainWindow.h"
#include "gmp/StageLeftToolbar.h"
#include "gmp/VtkViewer.h"
#include <QVTKOpenGLNativeWidget.h>
#include <QtWidgets>
#include <vtkActor.h>
#include <vtkCamera.h>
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
            double opacity = 1) {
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
  Settings saved, draft;
  QString identity;
  bool configured = false, preview = false;
  QMap<QString, Settings> assignments;
  vtkSmartPointer<vtkCamera> generating;
  enum Task { Idle, Global, Local, Controls, Type, Generate };
  Task task = Idle;
  enum Picking { None, Entities, PathChoice, PathEdge, Source, Target };
  Picking pick = None;
  QSet<int> selected, bad;
  QList<int> queue;
  int source = 0;
  vtkNew<vtkRenderer> scene;
  vtkNew<vtkCamera> previous;
  QWidget *bar;
  QLabel *hint, *info = nullptr;
  QPushButton *done, *accept, *flip, *fresh, *faces, *ok = nullptr,
                                                     *redefine = nullptr;
  QComboBox *filter, *method = nullptr, *shape = nullptr, *tech = nullptr,
                     *order = nullptr;
  QSpinBox *count = nullptr;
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
        panel->model_selector_->currentText().startsWith("assembly: ") ||
        (panel->prism_provider_ && !panel->prism_provider_().isEmpty()))
      throw std::runtime_error(
          "请选择已有几何部件。孤立网格可直接使用“验证”。");
    if (!panel->external_model_name_.isEmpty())
      gmsh::model::setCurrent(panel->external_model_name_.toStdString());
    Geometry next;
    next.read(owner());
    if (next.key != g.key) {
      close();
      identity = owner();
      configured = assignments.contains(next.key);
      saved = Settings{};
      double span = 0;
      for (const auto &e : next.edges)
        span = std::max(span, e.length);
      saved.size = qBound(1.e-6, span / 12., 1000.);
      for (int r : next.regions.keys())
        saved.methods[r] = next.reason(r).isEmpty() ? 0 : 2;
      if (configured)
        saved = assignments.value(next.key);
    }
    g = std::move(next);
  }
  void attributes(MeshJobSpec &spec) {
    if (!configured || owner() != identity)
      return;
    if (spec.configured_dim > 0 && spec.configured_dim != g.dim)
      throw std::runtime_error("当前网格控制的区域维度与生成命令不一致");
    if (!panel->external_model_name_.isEmpty())
      gmsh::model::setCurrent(panel->external_model_name_.toStdString());
    Geometry current;
    current.read(owner());
    if (current.key != g.key)
      throw std::runtime_error("部件已变化，请重新指定种子和网格控制");
    QSet<int> conflicts;
    QMap<int, int> counts;
    auto problem = g.resolve(saved, counts, conflicts);
    if (!problem.isEmpty())
      throw std::runtime_error(problem.toStdString());
    const bool mapped = saved.methods.first() != 2;
    spec.elem_order = saved.orders.value(g.regions.firstKey(), 1);
    spec.topology_mode = mapped ? 2 : 1;
    spec.configured_dim = g.dim;
    spec.mesh_size = saved.size;
    double estimate = 0;
    for (int r : g.regions.keys()) {
      if ((saved.methods.value(r) != 2) != mapped ||
          saved.orders.value(r, 1) != spec.elem_order)
        throw std::runtime_error(
            "当前生成器要求同一部件各区形状和阶次一致，请重新选择全部区域。");
      if (saved.methods[r] == 1) {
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
    for (int id : counts.keys())
      if (mapped || saved.seeds.contains(id)) {
        if (counts[id] > 100000)
          throw std::runtime_error("边分段数过大，请增大种子尺寸");
        spec.edge_divisions[id] = counts[id];
      }
    if (!mapped && saved.curvature) {
      spec.curvature_points =
          int(std::ceil(std::acos(-1.) / (2 * std::atan(2 * saved.deviation))));
      spec.min_size_factor = saved.minimum;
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
  void paint(bool dots = true) {
    if (!preview)
      return;
    scene->RemoveAllViewProps();
    Layer shell, boundary, highlight, error, local, global, direction, handles;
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
    }
    QMap<int, int> counts;
    QSet<int> failures;
    g.resolve(draft, counts, failures);
    int budget = 25000;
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
      for (int k = 0; k <= n && budget > 0;
           k += std::max(1, (n + 399) / 400), --budget)
        l.dot(e.at(double(k) / n));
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
        auto a = g.faceCenters[path.from], b = g.faceCenters[path.to];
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
    for (int e : g.edges.keys()) {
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
        if (polygon.containsPoint(p, Qt::OddEvenFill)) {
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
    if (pick == Entities) {
      QSet<int> ids;
      int kind = task == Local ? filter->currentIndex() : 2;
      if (kind == 0) {
        int e = closestEdge(p);
        if (e)
          ids << e;
      } else if (kind == 1) {
        int f = closest(p, true);
        for (int e : g.faces.value(f))
          ids << e;
      } else if (int r = closest(p, false)) {
        if (task == Local)
          ids = g.regionEdges(r);
        else
          ids << r;
      }
      if (ids.empty()) {
        tell("未选中，请靠近边线或区域中心");
        return;
      }
      if (mods & Qt::ControlModifier)
        selected.subtract(ids);
      else if (mods & Qt::ShiftModifier)
        selected.unite(ids);
      else
        selected = ids;
      tell(QString("已选 %1 个%2 · Shift 加选，Ctrl 移除，中键完成")
               .arg(selected.size())
               .arg(task == Local ? "边" : "区域"));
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
        auto path = g.pathFor(r, e);
        if (!path.edge) {
          tell("请选择当前高亮区域的扫掠边");
          return;
        }
        if (QLineF(p, screen(g.faceCenters[path.from])).length() <
            QLineF(p, screen(g.faceCenters[path.to])).length())
          path.flip();
        draft.paths[r] = path;
      }
      showPath();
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
  void prompt() {
    bool path = !queue.empty();
    filter->setVisible(task == Local);
    done->setVisible(!path);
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
    if (w->end_mesh_verification_)
      w->end_mesh_verification_();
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
    filter->setCurrentIndex(0);
    enableItem(filter, 2, g.dim == 3, "只有三维部件可选体");
    prompt();
    tell(task == Local ? "选择要播种的边 · Shift 加选，Ctrl 移除，中键完成"
                       : "选择区域 · Shift 加选，Ctrl 移除，中键完成");
    paint();
  }
  void complete() {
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
      saved = draft;
      assignments[g.key] = saved;
      configured = true;
      panel->mesh_size_->setValue(saved.size);
      panel->mesh_topology_mode_->setCurrentIndex(
          panel->mesh_topology_mode_->findData(saved.methods.first() == 2 ? 1
                                                                          : 2));
      panel->elem_order_->setCurrentIndex(panel->elem_order_->findData(
          saved.orders.value(g.regions.firstKey(), 1)));
      panel->set_mesh_generation_dim(g.dim);
      idle();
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
  void seedDialog() {
    bool local = task == Local;
    auto l = dialog(local ? "局部种子" : "全局种子");
    auto grid = new QFormLayout;
    auto first = local ? draft.seeds.value(*selected.begin()) : Seed{};
    size = spin("mcSize", first.size ? first.size : saved.size,
                local ? 1.e6 : 1000.);
    if (local) {
      auto tabs = new QTabWidget;
      l->addWidget(tabs);
      auto basic = new QWidget;
      basic->setLayout(grid);
      tabs->addTab(basic, "基本");
      auto constraints = new QLabel("固定单元数量\n\n局部种子覆盖全局种子。映射"
                                    "时对边同步分段。\n不支持松弛约束或偏置。");
      constraints->setWordWrap(true);
      tabs->addTab(constraints, "约束");
      method = combo("mcMethod", {"按尺寸", "按数量", "删除局部种子"});
      grid->addRow("方法", method);
      method->setCurrentIndex(first.count ? 1 : 0);
      count = new QSpinBox;
      count->setObjectName("mcCount");
      count->setRange(1, 100000);
      count->setValue(g.divisions(*selected.begin(), saved));
      grid->addRow("单元数量", count);
      grid->addRow("近似单元尺寸", size);
      auto bias = combo("mcBias", {"无"});
      bias->setEnabled(false);
      grid->addRow("偏置", bias);
      auto toggle = [this, grid] {
        grid->setRowVisible(count, method->currentIndex() == 1);
        grid->setRowVisible(size, method->currentIndex() == 0);
        refreshSeeds();
      };
      connect(method, &QComboBox::currentIndexChanged, form, toggle);
      connect(count, &QSpinBox::valueChanged, form, [this] { refreshSeeds(); });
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
    if (task == Local) {
      for (int e : selected) {
        if (method->currentIndex() == 2)
          draft.seeds.remove(e);
        else
          draft.seeds[e] = method->currentIndex() ? Seed{count->value(), 0}
                                                  : Seed{0, size->value()};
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
    if (error.isEmpty())
      for (int n : counts)
        if (n > 100000)
          error = "分段过密，请调大尺寸";
    if (!error.isEmpty())
      note(error, false);
    else if (task == Local && method->currentIndex() == 2)
      note("选中边将恢复为部件种子，按确定生效。");
    else if (task == Local)
      note(QString("%1 条边 · 首条边 %2 段\n品红为局部种子，白色为部件种子")
               .arg(selected.size())
               .arg(counts[*selected.begin()]));
    else
      note(
          QString("预览 %1 条边 · 局部种子优先\n自由网格的实际分段由生成器调整")
              .arg(counts.size()));
    paint();
  }
  void showPath() {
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
    redefine = button(l, "mcRedefine", "重新定义扫掠路径…", [this] {
      form->hide();
      queue = selected.values();
      std::sort(queue.begin(), queue.end());
      showPath();
    });
    int t = saved.methods[*selected.begin()];
    shape->setCurrentIndex(g.dim == 3 ? (t == 2 ? 2 : 0) : (t == 2 ? 5 : 4));
    tech->setCurrentIndex(t);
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
    bad.clear();
    for (int r : selected)
      if (!(reason = g.reason(r)).isEmpty()) {
        const auto edges = g.regionEdges(r);
        for (int e : edges)
          if (g.edges[e].points.size() > 2)
            bad << e;
        if (bad.empty())
          bad = edges;
        break;
      }
    bool valid = reason.isEmpty(), volume = g.dim == 3;
    for (int i = 0; i < 6; i++) {
      bool match = volume ? (i == 0 || i == 2) : (i == 4 || i == 5);
      bool mapped = i == 0 || i == 4;
      enableItem(shape, i, match && (!mapped || valid),
                 !match ? "区域维度不符或未验证的单元组合" : reason);
    }
    if (!valid) {
      QSignalBlocker lockShape(shape);
      shape->setCurrentIndex(volume ? 2 : 5);
    }
    bool free = shape->currentIndex() == 2 || shape->currentIndex() == 5;
    enableItem(tech, 0, valid && !free,
               valid ? "当前形状要求自由划分" : reason);
    enableItem(tech, 1, valid && volume && !free,
               valid ? "扫掠仅用于可映射六面体" : reason);
    enableItem(tech, 2, free, "请选择 Tet 或 Tri");
    enableItem(tech, 3, false, "当前生成器未接入自底向上划分");
    QSignalBlocker lock(tech);
    if (free)
      tech->setCurrentIndex(2);
    else if (tech->currentIndex() == 2)
      tech->setCurrentIndex(0);
    int t = tech->currentIndex();
    redefine->setVisible(t == 1);
    QStringList routes;
    for (int r : selected) {
      draft.methods[r] = t;
      if (t == 1) {
        auto &p = draft.paths[r];
        if (!p.edge)
          for (int e : g.regionEdges(r)) {
            p = g.pathFor(r, e);
            if (p.edge)
              break;
          }
        if (!p.edge || g.corners(r, p).empty()) {
          note("无法确定映射路径，请重选", false);
          return;
        }
        routes << QString("体 %1 · 面 %2 → %3").arg(r).arg(p.from).arg(p.to);
      }
    }
    QMap<int, int> counts;
    QString problem = g.resolve(draft, counts, bad);
    if (!problem.isEmpty())
      note(problem, false);
    else if (!valid)
      note(reason);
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
    order->setCurrentIndex(saved.orders.value(*selected.begin(), 1) - 1);
    auto family = combo("mcFamily", {"三维应力", "平面应力", "热传导"});
    family->setCurrentIndex(g.dim == 3 ? 0 : 1);
    enableItem(family, 0, g.dim == 3, "需要体区域");
    enableItem(family, 1, g.dim == 2, "需要面区域");
    grid->addRow("分析族（查询）", family);
    auto tabs = new QTabBar;
    tabs->setObjectName("mcShapes");
    l->addWidget(tabs);
    QStringList labels{"Hex", "Wedge", "Tet", "Quad", "Tri"};
    bool simplex = draft.methods[*selected.begin()] == 2;
    int idx = g.dim == 3 ? (simplex ? 2 : 0) : (simplex ? 4 : 3);
    for (int i = 0; i < labels.size(); ++i) {
      tabs->addTab(labels[i]);
      tabs->setTabEnabled(i, i == idx);
      if (i != idx)
        tabs->setTabToolTip(i, i == 1 ? "楔形未接入"
                               : (i < 3) != (g.dim == 3)
                                   ? "维度不符"
                                   : "请先修改网格控制中的形状");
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
    auto update = [this, idx, family, simplex] {
      int degree = order->currentIndex() + 1;
      for (int r : selected) {
        if ((draft.methods[r] == 2) != simplex) {
          note("所选区域形状不同，请按相同形状分别选择", false);
          return;
        }
        draft.orders[r] = degree;
      }
      const char *names[][2] = {{"HEX8", "HEX27"},
                                {"WEDGE6", "WEDGE18"},
                                {"TET4", "TET10"},
                                {"QUAD4", "QUAD9"},
                                {"TRI3", "TRI6"}};
      QString tip = family->currentIndex() == 2
                        ? "传热材料及求解输入需另行核对"
                        : "薄板需复核厚度划分，近不可压缩材料需复核体积锁定。";
      note(QString("%1 · 可生成 · MSH %2 · 求解未验证\n%3")
               .arg(names[idx][degree - 1], degree == 1 ? "可读" : "仅显示角点",
                    tip));
    };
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
      b->setToolButtonStyle(Qt::ToolButtonTextOnly);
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
    filter = combo("mcFilter", {"边", "面", "体"});
    line->addWidget(filter);
    hint = new QLabel;
    hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    line->addWidget(hint, 1);
    done = button(line, "mcDone", "完成", [this] { complete(); });
    accept = button(line, "mcAccept", "接受高亮", [this] { complete(); });
    flip = button(line, "mcFlip", "反向", [this] {
      draft.paths[queue.first()].flip();
      showPath();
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
    w->confirm_part_mesh_ = [this] {
      if (w->module_tabs_->currentIndex() != 9 || !panel->model_loaded_ ||
          panel->model_selector_->currentText().startsWith("assembly: ") ||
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
    connect(panel, &GmshPanel::mesh_written, this, [this] { close(); });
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
    connect(w->action_new_, &QAction::triggered, this, [this] {
      close();
      assignments.clear();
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
