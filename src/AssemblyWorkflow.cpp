#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "gmp/MainWindow.h"
#include "gmp/ModelTreeAdapter.h"
#include "gmp/PropertyEditor.h"
#include "gmp/VtkViewer.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepBndLib.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Eigen/Geometry>
#include <QVTKOpenGLNativeWidget.h>
#include <QtWidgets>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <vtkActor.h>
#include <vtkAxesActor.h>
#include <vtkCamera.h>
#include <vtkCellPicker.h>
#include <vtkCleanPolyData.h>
#include <vtkFeatureEdges.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkNew.h>
#include <vtkPolyDataMapper.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkTransform.h>

namespace gmp {
namespace {
using Row = QTreeWidgetItem;
using Fields = QVariantMap;
using Actor = vtkSmartPointer<vtkActor>;
struct Instance {
  QString id, name;
  Fields fields;
};
struct Surface {
  vtkSmartPointer<vtkPolyDataMapper> faces, edges;
  QList<QPair<gp_Pnt, gp_Pnt>> lines;
};
Fields params(Row *r) {
  return r->data(0, PropertyEditor::kParamsRole).toMap();
}
QString uid(Row *r) {
  return r ? r->data(0, PropertyEditor::kObjectIdRole).toString() : QString();
}
void check(bool ok, QString error) {
  if (!ok)
    throw std::runtime_error(error.toStdString());
}
const QStringList axes{"x", "y", "z"};

// Tessellate the actual source once for all its instances. A preview must
// neither switch the current Gmsh model nor invalidate an analysis mesh.
Surface tessellate(const QString &file) {
  TopoDS_Shape shape;
  BRep_Builder builder;
  check(BRepTools::Read(shape, file.toUtf8().constData(), builder),
        "部件几何读取失败");
  Bnd_Box box;
  BRepBndLib::Add(shape, box);
  BRepMesh_IncrementalMesh mesh(
      shape, box.CornerMin().Distance(box.CornerMax()) * .0006, false, .22);
  vtkNew<vtkPoints> pts;
  vtkNew<vtkCellArray> cells;
  for (TopExp_Explorer it(shape, TopAbs_FACE); it.More(); it.Next()) {
    auto f = TopoDS::Face(it.Current());
    TopLoc_Location loc;
    auto poly = BRep_Tool::Triangulation(f, loc);
    if (poly.IsNull())
      continue;
    auto offset = pts->GetNumberOfPoints() - 1;
    for (int i = 1; i <= poly->NbNodes(); i++) {
      auto p = poly->Node(i).Transformed(loc.Transformation());
      pts->InsertNextPoint(p.X(), p.Y(), p.Z());
    }
    for (int i = 1; i <= poly->NbTriangles(); i++) {
      int a, b, c;
      poly->Triangle(i).Get(a, b, c);
      if (f.Orientation() == TopAbs_REVERSED)
        std::swap(b, c);
      vtkIdType ids[] = {offset + a, offset + b, offset + c};
      cells->InsertNextCell(3, ids);
    }
  }
  check(cells->GetNumberOfCells() > 0, "部件没有可显示的表面");
  vtkNew<vtkPolyData> data;
  data->SetPoints(pts);
  data->SetPolys(cells);
  vtkNew<vtkCleanPolyData> clean;
  clean->SetInputData(data);
  vtkNew<vtkFeatureEdges> edges;
  edges->SetInputConnection(clean->GetOutputPort());
  edges->ManifoldEdgesOff();
  edges->SetFeatureAngle(30);
  Surface s;
  for (TopExp_Explorer it(shape, TopAbs_EDGE); it.More(); it.Next()) {
    BRepAdaptor_Curve curve(TopoDS::Edge(it.Current()));
    if (curve.GetType() == GeomAbs_Line)
      s.lines.append({curve.Value(curve.FirstParameter()),
                      curve.Value(curve.LastParameter())});
  }
  s.faces = vtkSmartPointer<vtkPolyDataMapper>::New();
  s.edges = vtkSmartPointer<vtkPolyDataMapper>::New();
  s.faces->SetInputConnection(clean->GetOutputPort());
  s.faces->ScalarVisibilityOff();
  s.faces->Update();
  s.edges->SetInputConnection(edges->GetOutputPort());
  s.edges->ScalarVisibilityOff();
  s.edges->Update();
  return s;
}
vtkSmartPointer<vtkTransform> placement(const Fields &d) {
  auto t = vtkSmartPointer<vtkTransform>::New();
  t->PostMultiply();
  t->Scale(d.value("scale_x", 1).toDouble(), d.value("scale_y", 1).toDouble(),
           d.value("scale_z", 1).toDouble());
  t->RotateX(d["rotate_x"].toDouble());
  t->RotateY(d["rotate_y"].toDouble());
  t->RotateZ(d["rotate_z"].toDouble());
  t->Translate(d["translate_x"].toDouble(), d["translate_y"].toDouble(),
               d["translate_z"].toDouble());
  return t;
}
} // namespace
class AssemblyWorkflow final : public QObject {
  MainWindow *w;
  VtkViewer *v;
  vtkNew<vtkRenderer> scene;
  QHash<QString, Surface> cache;
  QHash<vtkActor *, QString> hits;
  QPointer<QDialog> form;
  QPointer<QComboBox> pickDirection;
  QPushButton *done, *cancel;
  vtkNew<vtkAxesActor> origin;
  QWidget *prompt;
  QLabel *hint;
  QPointer<QLabel> feedback;
  QMenu *menu;
  QList<QToolButton *> buttons;
  bool radial = false, active = false, choosing = false, busy = false;
  QString isolated;
  QSet<QString> selected;
  QList<Instance> draft;
  QString project;
  Row *root() const { return w->find_root_item("Assembly"); }
  Row *row(QString id) const {
    if (id.isEmpty() || !root())
      return nullptr;
    for (int i = 0; i < root()->childCount(); i++)
      if (uid(root()->child(i)) == id)
        return root()->child(i);
    return nullptr;
  }
  QList<Instance> instances() const {
    QList<Instance> result;
    if (!root())
      return result;
    for (int i = 0; i < root()->childCount(); i++) {
      auto item = root()->child(i);
      result << Instance{uid(item), item->text(0), params(item)};
    }
    return result;
  }
  Surface surface(const Fields &d) {
    auto parts = w->find_root_item("Parts");
    QString name = d["part"].toString();
    for (int i = 0; parts && i < parts->childCount(); i++) {
      auto source = parts->child(i);
      if (source->text(0) != name)
        continue;
      auto file = params(source)["brep"].toString();
      check(QFileInfo::exists(file),
            name + " · 找不到部件几何，请先重建源部件");
      if (!cache.contains(file))
        cache.insert(file, tessellate(file));
      return cache.value(file);
    }
    throw std::runtime_error(
        (name + " · 找不到源部件，请重新关联").toStdString());
  }
  void say(QString s, bool error = false) {
    done->setVisible(choosing);
    cancel->setVisible(choosing || pickDirection);
    hint->setText(s);
    hint->setToolTip(s);
    if (feedback) {
      feedback->setText(s);
      feedback->setStyleSheet(error ? "color:#bc4618" : "color:#216498");
    }
    if (error)
      w->statusBar()->showMessage(s, 6000);
  }
  template <class F> void safe(F fn) {
    try {
      fn();
    } catch (const std::exception &e) {
      say(QString::fromUtf8(e.what()), true);
    } catch (const Standard_Failure &) {
      say("部件几何无效，已保留原装配", true);
    }
  }
  void render(bool fit = true, bool showDraft = true) {
    if (!active)
      return;
    QList<Instance> list = instances();
    QSet<QString> changed;
    if (showDraft)
      for (auto d : draft) {
        changed.insert(d.name);
        if (!d.id.isEmpty()) {
          for (auto &m : list)
            if (m.id == d.id)
              m = d;
        } else
          list << d;
      }
    QList<QPair<Actor, Actor>> actors;
    QHash<vtkActor *, QString> next;
    double maxZ = -1e100;
    for (auto m : list) {
      if (!isolated.isEmpty() && m.id != isolated)
        continue;
      if (!m.fields.value("visible", true).toBool())
        continue;
      auto s = surface(m.fields);
      auto t = placement(m.fields);
      Actor a = Actor::New(), b = Actor::New();
      a->SetMapper(s.faces);
      b->SetMapper(s.edges);
      a->SetUserTransform(t);
      b->SetUserTransform(t);
      auto paint = a->GetProperty();
      paint->SetAmbient(.30);
      paint->SetColor(.22, .58, .90);
      b->PickableOff();
      b->GetProperty()->SetColor(.03, .12, .21);
      b->GetProperty()->SetLineWidth(1.5);
      if (changed.contains(m.name)) {
        paint->SetColor(.99, .47, .22);
        paint->SetOpacity(.36);
        b->GetProperty()->SetColor(.98, .19, .09);
        b->GetProperty()->SetLineWidth(2.6);
      } else if (selected.contains(m.id)) {
        paint->SetColor(.99, .64, .16);
        b->GetProperty()->SetColor(.79, .22, .02);
      }
      maxZ = qMax(maxZ, a->GetBounds()[5]);
      actors.append({a, b});
      next.insert(a, m.id);
    }
    scene->RemoveAllViewProps();
    hits = next;
    for (auto pair : actors) {
      scene->AddActor(pair.first);
      scene->AddActor(pair.second);
    }
    if (fit && !actors.empty()) {
      scene->ResetCamera();
      scene->GetActiveCamera()->Zoom(.94);
    }
    if (!actors.empty()) {
      double size = scene->GetActiveCamera()->GetParallelScale() * .22;
      origin->SetTotalLength(size, size, size);
      origin->PickableOff();
      origin->AxisLabelsOff();
      scene->AddActor(origin);
    }
    scene->ResetCameraClippingRange();
    v->setProperty("assemblyActorCount", int(actors.size()));
    v->setProperty("assemblyMaxZ", maxZ);
    v->render_window_->Render();
  }
  void closeForm() {
    if (form) {
      form->hide();
      form->deleteLater();
      form = nullptr;
    }
    draft.clear();
    pickDirection = nullptr;
    feedback = nullptr;
    choosing = false;
    selected.clear();
  }
  void idle() {
    closeForm();
    QString message = QString("装配 · %1 个实例 · 单击选择，双击编辑位置")
                          .arg(root() ? root()->childCount() : 0);
    for (int i = 0; root() && i < root()->childCount(); i++) {
      auto status =
          root()->child(i)->data(0, PropertyEditor::kStatusRole).toString();
      if (status.compare("Stale", Qt::CaseInsensitive) == 0) {
        message += " · 源几何已更新，求解前请构建装配并复核网格";
        break;
      }
    }
    say(isolated.isEmpty() ? message : "已隔离选中实例 · 再次点击隔离恢复全部");
    safe([&] { render(); });
  }
  void change(int tab) {
    bool on = tab == 5;
    menu->menuAction()->setVisible(on);
    for (auto b : buttons)
      b->setVisible(on);
    prompt->setVisible(on);
    if (on == active)
      return;
    active = on;
    isolated.clear();
    closeForm();
    if (!v->render_window_ || !v->renderer_)
      return;
    if (on) {
      project = w->model_session_.session_id();
      w->module_work_window_->hide();
      v->set_part_presentation(true);
      v->renderer_->DrawOff();
      v->renderer_->InteractiveOff();
      v->render_window_->AddRenderer(scene);
      idle();
    } else {
      v->render_window_->RemoveRenderer(scene);
      scene->RemoveAllViewProps();
      hits.clear();
      cache.clear();
      v->renderer_->DrawOn();
      v->renderer_->InteractiveOn();
      v->render_window_->Render();
    }
  }
  QVBoxLayout *window(QString title) {
    form = new QDialog(w, Qt::Tool);
    form->setWindowTitle(title);
    form->setMinimumWidth(274);
    auto l = new QVBoxLayout(form);
    l->addWidget(new QLabel("<b>" + title + "</b>"));
    connect(form, &QDialog::rejected, this, [this] { idle(); });
    return l;
  }
  template <class Fn>
  void finish(QVBoxLayout *l, Fn commit, bool apply = false) {
    feedback = new QLabel;
    feedback->setObjectName("instanceFeedback");
    feedback->setWordWrap(true);
    feedback->setMinimumHeight(36);
    l->addWidget(feedback);
    auto row = new QHBoxLayout;
    l->addLayout(row);
    auto action = [&](QString name, QString title, auto f) {
      auto b = new QPushButton(title);
      b->setObjectName(name);
      b->setAutoDefault(false);
      row->addWidget(b);
      connect(b, &QPushButton::clicked, this, [this, f] { safe(f); });
    };
    action("instanceOk", "确定", [=] { commit(false); });
    if (apply)
      action("instanceApply", "应用", [=] { commit(true); });
    action("instanceCancel", "取消", [this] { idle(); });
    form->adjustSize();
    form->move(w->mapToGlobal(QPoint(10, 106)));
    form->show();
    form->raise();
  }
  void storeDraft() {
    check(!draft.empty(), "请先选择对象");
    check(project == w->model_session_.session_id(),
          "工程已切换，请取消后重试");
    QList<ModelEdit> edits;
    QSet<QString> used;
    for (auto m : instances())
      used << m.name;
    for (auto m : draft) {
      surface(m.fields);
      ModelEdit e;
      e.kind = "Assembly";
      e.name = m.name;
      e.params = m.fields;
      if (!m.id.isEmpty()) {
        check(row(m.id) != nullptr, "实例已删除，请重新选择");
        e.action = ModelEdit::Patch;
        e.id = core::ObjectId(m.id);
      } else {
        check(!used.contains(m.name) && !m.name.isEmpty(), "实例名重复或为空");
        used << m.name;
      }
      edits << e;
    }
    QScopedValueRollback<bool> guard(busy, true);
    auto result = w->apply_model_edits(edits, ModelSession::Draft);
    check(result.ok, result.error);
    if (result.structural)
      w->model_tree_adapter_->project_document();
    auto target = draft.back();
    auto item = target.id.isEmpty() ? root()->child(root()->childCount() - 1)
                                    : row(target.id);
    w->model_tree_->setCurrentItem(item);
    w->refresh_module_pages();
    w->module_tabs_->setCurrentIndex(5);
    w->refresh_part_tree();
    if (auto r = w->part_tree_->currentItem()) {
      if (r->parent())
        r->parent()->setExpanded(true);
      w->part_tree_->scrollToItem(r);
    }
    draft.clear();
    selected.clear();
    render();
  }
  QString unique(QString base) const {
    QSet<QString> names;
    for (auto m : instances())
      names << m.name;
    for (auto m : draft)
      names << m.name;
    for (int i = 1;; i++) {
      auto n = base + "-" + QString::number(i);
      if (!names.contains(n))
        return n;
    }
  }
  std::array<double, 6> bounds(const Fields &d) {
    vtkNew<vtkActor> a;
    a->SetMapper(surface(d).faces);
    a->SetUserTransform(placement(d));
    std::array<double, 6> result;
    a->GetBounds(result.data());
    return result;
  }
  void create() {
    closeForm();
    isolated.clear();
    render();
    auto l = window("创建实例");
    auto name = new QLineEdit;
    name->setPlaceholderText("名称（自动）");
    l->addWidget(name);
    auto from = new QGroupBox("创建实例从");
    auto type = new QHBoxLayout(from);
    auto parts = new QRadioButton("部件");
    parts->setChecked(true);
    type->addWidget(parts);
    auto models = new QRadioButton("模型");
    models->setEnabled(false);
    type->addWidget(models);
    l->addWidget(from);
    auto list = new QListWidget;
    list->setObjectName("instanceParts");
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    auto r = w->find_root_item("Parts");
    for (int i = 0; r && i < r->childCount(); i++)
      list->addItem(r->child(i)->text(0));
    list->setFixedHeight(100);
    l->addWidget(list);
    auto box = new QGroupBox("实例类型");
    auto types = new QVBoxLayout(box);
    auto dependent = new QRadioButton("非独立（网格在部件上）");
    dependent->setChecked(true);
    types->addWidget(dependent);
    auto independent = new QRadioButton("独立（网格在实例上）");
    independent->setEnabled(false);
    independent->setToolTip("当前工程使用源部件网格");
    types->addWidget(independent);
    l->addWidget(box);
    auto offset = new QCheckBox("从其他实例自动偏移");
    offset->setObjectName("instanceOffset");
    l->addWidget(offset);
    auto preview = [=] {
      draft.clear();
      bool overlap = false;
      auto chosen = list->selectedItems();
      QSet<QString> names;
      for (auto m : instances())
        names << m.name;
      bool renamed = false;
      for (auto entry : chosen) {
        auto source = entry->text();
        auto d = w->default_params_for_kind("Assembly");
        d["part"] = source;
        d["order"] = root()->childCount() + draft.size() + 1;
        auto b = bounds(d);
        double dx = 0;
        QList<std::array<double, 6>> occupied;
        for (auto m : instances() + draft)
          if (m.fields.value("visible", true).toBool())
            occupied << bounds(m.fields);
        std::sort(occupied.begin(), occupied.end(),
                  [](auto a, auto b) { return a[0] < b[0]; });
        for (auto a : occupied) {
          if (b[0] + dx >= a[1] || b[1] + dx <= a[0] || b[2] >= a[3] ||
              b[3] <= a[2] || b[4] >= a[5] || b[5] <= a[4])
            continue;
          if (offset->isChecked())
            dx = a[1] - b[0] + .1 * (b[1] - b[0]);
          else
            overlap = true;
        }
        d["translate_x"] = dx;
        auto title = name->text().trimmed();
        if (!title.isEmpty() && !draft.empty())
          title += "-" + QString::number(draft.size());
        if (names.contains(title)) {
          renamed = true;
          title.clear();
        }
        if (title.isEmpty())
          title = unique(source);
        names << title;
        draft << Instance{{}, title, d};
      }
      render();
      say(chosen.isEmpty() ? "选择要创建实例的部件"
          : overlap ? "原位放置可能与已有实例重合"
                    : QString("预览 %1 个实例 · X 偏移 %2 mm")
                          .arg(draft.size())
                          .arg(draft.last().fields["translate_x"].toDouble()),
          overlap);
      if (renamed)
        say("名称重复，已自动生成新名称", true);
    };
    auto update = [=] { safe(preview); };
    connect(list, &QListWidget::itemSelectionChanged, form, update);
    connect(name, &QLineEdit::textEdited, form, update);
    connect(offset, &QCheckBox::toggled, form, update);
    finish(
        l,
        [=](bool remain) {
          if (!list->selectedItems().isEmpty()) {
            preview();
            storeDraft();
            list->clearSelection();
            name->clear();
          } else if (remain) {
            say("选择部件后再应用");
            return;
          }
          if (!remain)
            idle();
          else
            say("已创建 · 可继续选择部件");
        },
        true);
    update();
  }

  QDoubleSpinBox *number(QString key, double value) {
    auto b = new QDoubleSpinBox;
    b->setObjectName(key);
    b->setRange(-1e8, 1e8);
    b->setDecimals(5);
    b->setKeyboardTracking(false);
    b->setValue(value);
    return b;
  }
  void edit(Row *r) {
    closeForm();
    isolated.clear();
    Instance m{uid(r), r->text(0), params(r)};
    auto l = window("编辑实例 · " + m.name);
    auto lock = new QCheckBox("锁定位置");
    lock->setObjectName("instanceLock");
    lock->setChecked(m.fields.value("locked").toBool());
    l->addWidget(lock);
    auto grid = new QGridLayout;
    l->addLayout(grid);
    grid->addWidget(new QLabel("平移 (mm)"), 0, 1);
    grid->addWidget(new QLabel("旋转 (°)"), 0, 2);
    QList<QDoubleSpinBox *> inputs;
    for (int i = 0; i < 3; i++) {
      grid->addWidget(new QLabel(axes[i].toUpper()), i + 1, 0);
      for (int j = 0; j < 2; j++) {
        auto key = (j ? "rotate_" : "translate_") + axes[i];
        auto b = number(key, m.fields.value(key).toDouble());
        inputs << b;
        grid->addWidget(b, i + 1, j + 1);
        b->setEnabled(!lock->isChecked());
        connect(lock, &QCheckBox::toggled, b, &QWidget::setDisabled);
      }
    }
    auto update = [=] {
      auto item = m;
      for (auto b : inputs)
        if (b->value() != m.fields.value(b->objectName()).toDouble())
          item.fields[b->objectName()] = b->value();
      item.fields["locked"] = lock->isChecked();
      draft = {item};
      render(false);
      say(lock->isChecked() ? "位置已锁定"
                            : "绕全局原点依次旋转 X、Y、Z，再平移");
    };
    for (auto b : inputs)
      connect(b, &QDoubleSpinBox::valueChanged, form, [=] { safe(update); });
    connect(lock, &QCheckBox::toggled, form, [=] { safe(update); });
    finish(l, [=](bool) {
      update();
      storeDraft();
      idle();
      selected = {m.id};
      render(false);
    });
    update();
  }
  void radialDialog(QList<Instance> seeds) {
    auto l = window("圆周阵列");
    auto f = new QFormLayout;
    l->addLayout(f);
    auto axis = new QComboBox;
    axis->addItems({"X", "Y", "Z"});
    axis->setCurrentIndex(2);
    f->addRow("旋转轴", axis);
    QList<QDoubleSpinBox *> origin;
    for (auto a : axes) {
      auto s = number("center_" + a, 0);
      origin << s;
      f->addRow("轴上点 " + a.toUpper(), s);
    }
    auto count = new QSpinBox;
    count->setObjectName("radialCount");
    count->setRange(2, 100);
    count->setValue(4);
    f->addRow("数量（含原实例）", count);
    auto angle = number("radialAngle", 360);
    angle->setRange(-360, 360);
    angle->setSuffix("°");
    f->addRow("总角度", angle);
    auto flip = new QCheckBox("反转方向");
    flip->setObjectName("radialReverse");
    auto preview = new QCheckBox("预览");
    preview->setChecked(true);
    f->addRow(flip, preview);
    auto update = [=] {
      draft.clear();
      double total = angle->value() * (flip->isChecked() ? -1 : 1);
      int n = count->value();
      if (total == 0 || n * seeds.size() > 300) {
        render();
        say("总角度不能为零，实例总量不能超过 300", true);
        return;
      }
      double step = total / (std::abs(total) == 360 ? n : n - 1);
      Eigen::Vector3d center(origin[0]->value(), origin[1]->value(),
                             origin[2]->value());
      const double deg = std::acos(-1.) / 180.;
      for (int i = 1; i < n; i++) {
        Eigen::AngleAxisd turn(i * step * deg,
                               Eigen::Vector3d::Unit(axis->currentIndex()));
        for (auto seed : seeds) {
          auto d = seed.fields;
          Eigen::Vector3d pos;
          Eigen::Matrix3d rot = turn.toRotationMatrix();
          for (int j = 2; j >= 0; j--) {
            pos[j] = d["translate_" + axes[j]].toDouble();
            rot =
                rot * Eigen::AngleAxisd(deg * d["rotate_" + axes[j]].toDouble(),
                                        Eigen::Vector3d::Unit(j));
          }
          pos = (center + turn * (pos - center)).eval();
          Eigen::Vector3d angles = rot.eulerAngles(2, 1, 0) / deg;
          for (int j = 0; j < 3; j++) {
            d["translate_" + axes[j]] = pos[j];
            d["rotate_" + axes[j]] = angles[2 - j];
          }
          d["order"] = root()->childCount() + draft.size() + 1;
          draft << Instance{{}, unique(seed.name + "-rad"), d};
        }
      }
      render(true, preview->isChecked());
      say(QString("间隔 %1° · 新增 %2 个实例").arg(step).arg(draft.size()));
    };
    auto refresh = [=] { safe(update); };
    for (auto s : origin)
      connect(s, &QDoubleSpinBox::valueChanged, form, refresh);
    connect(angle, &QDoubleSpinBox::valueChanged, form, refresh);
    connect(axis, &QComboBox::currentIndexChanged, form, refresh);
    connect(count, &QSpinBox::valueChanged, form, refresh);
    for (auto c : {flip, preview})
      connect(c, &QCheckBox::toggled, form, refresh);
    finish(l, [=](bool) {
      update();
      if (!draft.empty()) {
        storeDraft();
        idle();
      }
    });
    update();
  }
  void patternDialog() {
    check(!selected.empty(), "请先在视口中选择实例");
    choosing = false;
    QList<Instance> seeds;
    for (auto m : instances())
      if (selected.contains(m.id))
        seeds << m;
    check(!seeds.empty(), "实例已删除，请重新选择");
    if (radial)
      return radialDialog(seeds);
    auto l = window("线性阵列");
    struct Direction {
      QSpinBox *count;
      QDoubleSpinBox *spacing;
      QComboBox *axis;
      QToolButton *flip;
    };
    QList<Direction> controls;
    auto ext = bounds(seeds.front().fields);
    for (int i = 0; i < 2; i++) {
      auto n = QString::number(i + 1);
      auto box = new QGroupBox("方向 " + n);
      l->addWidget(box);
      auto f = new QFormLayout(box);
      auto dir = new QHBoxLayout;
      auto axis = new QComboBox;
      axis->setObjectName("direction" + n);
      axis->addItems({"X", "Y", "Z"});
      axis->setCurrentIndex(i);
      dir->addWidget(axis);
      auto pick = new QToolButton;
      pick->setText("选边");
      pick->setObjectName("pickLine" + n);
      dir->addWidget(pick);
      connect(pick, &QToolButton::clicked, form, [=] {
        pickDirection = axis;
        form->hide();
        say("点选实例上的直边确定方向，Esc 返回");
      });
      auto flip = new QToolButton;
      flip->setObjectName("reverse" + n);
      flip->setText("反向");
      flip->setCheckable(true);
      dir->addWidget(flip);
      f->addRow("轴", dir);
      auto count = new QSpinBox;
      count->setKeyboardTracking(false);
      count->setRange(1, 1000);
      count->setValue(i == 0 ? 2 : 1);
      count->setObjectName("count" + n);
      f->addRow("数量", count);
      auto spacing = number("spacing" + n, 1.2 * (ext[2 * i + 1] - ext[2 * i]));
      spacing->setMinimum(.00001);
      f->addRow("间距", spacing);
      controls << Direction{count, spacing, axis, flip};
    }
    auto preview = new QCheckBox("预览");
    preview->setObjectName("patternPreview");
    preview->setChecked(true);
    l->addWidget(preview);
    auto update = [=] {
      draft.clear();
      int nx = controls[0].count->value(), ny = controls[1].count->value();
      auto vector = [](QComboBox *axis) {
        QVector3D d;
        int idx = axis->currentIndex();
        if (idx == 3)
          return axis->currentData().value<QVector3D>();
        d[idx] = 1;
        return d;
      };
      if (nx * ny <= 1 || nx * ny * seeds.size() > 1000 ||
          (nx > 1 && ny > 1 &&
           QVector3D::crossProduct(vector(controls[0].axis),
                                   vector(controls[1].axis))
                   .length() < 1e-6)) {
        render();
        say("请选择不同的方向，总数应在 2 至 1000 之间", true);
        return;
      }
      for (int y = 0; y < ny; y++)
        for (int x = 0; x < nx; x++)
          if (x || y)
            for (auto seed : seeds) {
              auto d = seed.fields;
              for (int i = 0; i < 2; i++) {
                auto c = controls.at(i);
                auto dir = vector(c.axis);
                auto length = (i ? y : x) * c.spacing->value() *
                              (c.flip->isChecked() ? -1 : 1);
                for (int a = 0; a < 3; a++) {
                  auto k = "translate_" + axes.at(a);
                  d[k] = d.value(k).toDouble() + length * dir[a];
                }
              }
              d["order"] = root()->childCount() + draft.size() + 1;
              draft << Instance{{}, unique(seed.name + "-lin"), d};
            }
      render(true, preview->isChecked());
      say(QString("共 %1 个实例（含 %2 个原实例）")
              .arg(nx * ny * seeds.size())
              .arg(seeds.size()));
    };
    auto refresh = [=] { safe(update); };
    for (auto c : controls) {
      connect(c.count, &QSpinBox::valueChanged, form, refresh);
      connect(c.spacing, &QDoubleSpinBox::valueChanged, form, refresh);
      connect(c.axis, &QComboBox::currentIndexChanged, form, refresh);
      connect(c.flip, &QToolButton::toggled, form, refresh);
    }
    connect(preview, &QCheckBox::toggled, form, refresh);
    finish(l, [=](bool) {
      update();
      if (!draft.empty()) {
        storeDraft();
        idle();
      }
    });
    update();
  }
  // Only use analytic straight edges. Tessellation diagonals and arcs
  // must not be offered as directions.
  void pickLine(QPointF cursor) {
    auto size = v->render_window_->GetSize();
    auto project = [&](QVector3D p) {
      scene->SetWorldPoint(p.x(), p.y(), p.z(), 1);
      scene->WorldToDisplay();
      auto q = scene->GetDisplayPoint();
      return QPointF(q[0] * v->vtk_widget_->width() / size[0],
                     (size[1] - 1 - q[1]) * v->vtk_widget_->height() / size[1]);
    };
    double best = 9;
    QVector3D direction;
    for (auto m : instances()) {
      if (!m.fields.value("visible", true).toBool())
        continue;
      auto tr = placement(m.fields);
      auto world = [&](gp_Pnt p) {
        auto q = tr->TransformPoint(p.X(), p.Y(), p.Z());
        return QVector3D(q[0], q[1], q[2]);
      };
      auto source = surface(m.fields);
      for (auto line : source.lines) {
        auto a = world(line.first), b = world(line.second);
        auto p = project(a), delta = project(b) - p;
        double len = QPointF::dotProduct(delta, delta);
        if (len < 1)
          continue;
        double t = qBound(0., QPointF::dotProduct(cursor - p, delta) / len, 1.);
        double dist = QLineF(cursor, p + t * delta).length();
        if (dist < best) {
          best = dist;
          direction = (b - a).normalized();
        }
      }
    }
    check(!direction.isNull(), "请选择可见的直边，Esc 返回");
    auto box = pickDirection.data();
    pickDirection = nullptr;
    if (box->count() > 3)
      box->removeItem(3);
    box->addItem("直边", direction);
    box->setCurrentIndex(3);
    form->show();
    form->raise();
  }
  bool eventFilter(QObject *obj, QEvent *event) override {
    if (active && obj == v->vtk_widget_ && pickDirection) {
      if (event->type() == QEvent::KeyPress &&
          static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
        pickDirection = nullptr;
        form->show();
        say("保留原方向");
        return true;
      }
      if (event->type() == QEvent::MouseButtonPress &&
          static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
        safe([&] { pickLine(static_cast<QMouseEvent *>(event)->position()); });
        return true;
      }
      return false;
    }
    if (!active || form || obj != v->vtk_widget_)
      return false;
    if (choosing && event->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
      idle();
      return true;
    }
    if (event->type() != QEvent::MouseButtonPress &&
        event->type() != QEvent::MouseButtonDblClick)
      return false;
    auto e = static_cast<QMouseEvent *>(event);
    if (choosing && e->button() == Qt::MiddleButton) {
      safe([&] { patternDialog(); });
      return true;
    }
    if (e->button() != Qt::LeftButton)
      return false;
    auto size = v->render_window_->GetSize();
    auto p = e->position();
    vtkNew<vtkCellPicker> picker;
    picker->SetTolerance(.001);
    picker->Pick(p.x() * size[0] / v->vtk_widget_->width(),
                 size[1] - 1 - p.y() * size[1] / v->vtk_widget_->height(), 0,
                 scene);
    auto id = hits.value(picker->GetActor());
    if (id.isEmpty())
      return false;
    safe([&] {
      if (choosing) {
        if (e->modifiers() & Qt::ControlModifier)
          selected.remove(id);
        else if (e->modifiers() & Qt::ShiftModifier)
          selected.insert(id);
        else
          selected = {id};
        say(QString("已选 %1 个实例 · Shift 加选，Ctrl 移除，中键完成")
                .arg(selected.size()));
        render(false);
      } else {
        auto item = row(id);
        if (!item)
          return;
        w->model_tree_->setCurrentItem(item);
        selected = {id};
        render(false);
        if (event->type() == QEvent::MouseButtonDblClick)
          edit(item);
      }
    });
    return true;
  }

public:
  AssemblyWorkflow(MainWindow *parent, QVBoxLayout *center, QVBoxLayout *tools)
      : QObject(parent), w(parent), v(w->viewer_) {
    scene->GradientBackgroundOn();
    scene->SetBackground(.85, .92, .98);
    scene->SetBackground2(.18, .33, .53);
    auto cam = scene->GetActiveCamera();
    cam->ParallelProjectionOn();
    cam->SetPosition(1, -1, .8);
    cam->SetViewUp(0, 0, 1);
    v->vtk_widget_->installEventFilter(this);
    prompt = new QWidget;
    auto line = new QHBoxLayout(prompt);
    hint = new QLabel;
    line->addWidget(hint, 1);
    done = new QPushButton("完成");
    done->setObjectName("instanceDone");
    line->addWidget(done);
    cancel = new QPushButton("取消");
    line->addWidget(cancel);
    connect(done, &QPushButton::clicked, this, [this] {
      if (choosing)
        safe([&] { patternDialog(); });
    });
    connect(cancel, &QPushButton::clicked, this, [this] { idle(); });
    center->addWidget(prompt);
    menu = w->menuBar()->addMenu("实例");
    auto tool = [&](QString id, QString title, QString label, auto fn) {
      auto a = menu->addAction(title);
      a->setIconText(label);
      auto b = new QToolButton;
      b->setObjectName(id);
      b->setAutoRaise(true);
      b->setFixedSize(36, 33);
      b->setToolTip(title);
      b->setDefaultAction(a);
      b->setToolButtonStyle(Qt::ToolButtonTextOnly);
      buttons << b;
      tools->insertWidget(tools->count() - 1, b, 0, Qt::AlignHCenter);
      connect(a, &QAction::triggered, this, [this, fn] { safe(fn); });
    };
    tool("instanceCreate", "创建实例…", "创建", [this] { create(); });
    auto pattern = [this](bool circular) {
      auto previous = selected;
      closeForm();
      selected = previous;
      radial = circular;
      isolated.clear();
      choosing = true;
      render();
      say("请选择要阵列的实例 · 中键完成选择");
    };
    tool("instanceLinear", "线性阵列…", "阵列", [=] { pattern(false); });
    tool("instanceRadial", "圆周阵列…", "圆周", [=] { pattern(true); });
    tool("instanceIsolate", "隔离或恢复实例", "隔离", [this] {
      if (isolated.isEmpty()) {
        auto id = uid(w->model_tree_->currentItem());
        check(row(id), "请先选择实例");
        isolated = id;
      } else
        isolated.clear();
      idle();
    });
    w->instance_command_ = [this](Row *r) {
      safe([&] {
        w->module_tabs_->setCurrentIndex(5);
        if (r)
          edit(r);
        else
          create();
      });
    };
    connect(w->module_tabs_, &QTabBar::currentChanged, this,
            [this](int i) { change(i); });
    connect(w->model_tree_, &QTreeWidget::currentItemChanged, this,
            [this](Row *r) {
              if (active && !busy && !form && !choosing && r &&
                  r->parent() == root()) {
                selected = {uid(r)};
                safe([&] { render(false); });
              }
            });
    auto refresh = [this] {
      if (!active || busy)
        return;
      QTimer::singleShot(0, this, [this] {
        if (!active || busy)
          return;
        if (project != w->model_session_.session_id()) {
          scene->RemoveAllViewProps();
          hits.clear();
          project = w->model_session_.session_id();
          isolated.clear();
          cache.clear();
          idle();
        } else if (!form && !choosing) {
          if (!row(isolated))
            isolated.clear();
          safe([&] { render(); });
        }
      });
    };
    connect(w->model_tree_->model(), &QAbstractItemModel::rowsRemoved, this,
            refresh);
    connect(w->model_tree_->model(), &QAbstractItemModel::rowsInserted, this,
            refresh);
    change(w->module_tabs_->currentIndex());
  }
};
void MainWindow::setup_assembly_workflow(QVBoxLayout *center,
                                         QVBoxLayout *tools) {
  if (viewer_->vtk_widget_)
    new AssemblyWorkflow(this, center, tools);
}
} // namespace gmp
#endif
