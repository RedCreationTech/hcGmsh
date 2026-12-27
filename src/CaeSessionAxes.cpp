#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeComplexField.h"
#include "CaeViewports.h"
#include <vtkActor.h>
#include <vtkAxesActor.h>
#include <vtkDataSetMapper.h>
#include <vtkMath.h>
#include <vtkMatrix4x4.h>
#include <vtkPointPicker.h>
#include <vtkPolyData.h>

namespace gmp {
namespace {
using Point = std::array<double, 3>;
class AxisPrompt final : public QDialog {
public:
  using QDialog::QDialog;
  std::function<void(QPointF)> pick;
  bool eventFilter(QObject *object, QEvent *event) override {
    if (isVisible() && pick &&
        (event->type() == QEvent::MouseButtonPress ||
         event->type() == QEvent::MouseButtonRelease)) {
      auto mouse = static_cast<QMouseEvent *>(event);
      if (mouse->button() == Qt::LeftButton) {
        if (event->type() == QEvent::MouseButtonRelease)
          pick(mouse->position());
        return true;
      }
    }
    return QDialog::eventFilter(object, event);
  }
};
} // namespace

void CaeViewports::showCoordinateSystem(VtkViewer *v, const QString &name) {
  if (auto old = coordinateActors.take(v))
    v->renderer_->RemoveViewProp(old);
  const auto frames = w->cae_xy_->sessionFrames.value(v->current_file());
  if (frames.contains(name)) {
    const auto &frame = frames.value(name);
    vtkNew<vtkMatrix4x4> matrix;
    for (int i = 0; i < 3; ++i) {
      matrix->SetElement(i, 3, frame.origin[i]);
      for (int j = 0; j < 3; ++j)
        matrix->SetElement(i, j, frame.basis[j][i]);
    }
    vtkNew<vtkAxesActor> actor;
    actor->SetUserMatrix(matrix);
    const double length = .16 * v->geom_->GetOutput()->GetLength();
    actor->SetTotalLength(length, length, length);
    actor->PickableOff();
    actor->UseBoundsOff();
    v->renderer_->AddViewProp(actor);
    coordinateActors[v] = actor.GetPointer();
  }
  v->render_window_->Render();
}

void CaeViewports::createCoordinateSystem() {
  if (coordinateDialog) {
    coordinateDialog->raise();
    return;
  }
  auto v = w->viewer_;
  auto repo = w->cae_xy_;
  const auto source = v->current_file();
  auto db = odbFiles.value(source);
  if (!db || !v->geom_ || repo->plotting() || movieActive) {
    w->statusBar()->showMessage("请先打开输出数据库并显示静态模型。", 4500);
    return;
  }
  if (repo->resultDialog)
    repo->resultDialog->reject();
  const auto names = db->params.value("systems").toMap();
  auto used = [=](QString name) {
    return name == "全局直角坐标系" || names.contains(name) ||
           repo->sessionFrames.value(source).contains(name);
  };
  auto d = new AxisPrompt(w, Qt::Tool);
  coordinateDialog = d;
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setObjectName("sessionAxes");
  d->setWindowTitle("创建坐标系");
  auto layout = new QVBoxLayout(d);
  auto setup = new QWidget;
  layout->addWidget(setup);
  auto form = new QFormLayout(setup);
  auto name = new QLineEdit;
  name->setObjectName("sessionAxesName");
  int number = 1;
  do {
    name->setText(QString("CSYS-%1").arg(number++));
  } while (used(name->text()));
  form->addRow("名称", name);
  auto fixed = new QRadioButton("固定坐标系");
  fixed->setChecked(true);
  form->addRow("运动", fixed);
  auto kind = new QComboBox;
  kind->addItem("直角坐标系");
  form->addRow("类型", kind);
  auto prompt = new QWidget;
  layout->addWidget(prompt);
  auto row = new QHBoxLayout(prompt);
  row->setContentsMargins(0, 0, 0, 0);
  auto text = new QLabel;
  row->addWidget(text);
  auto xyz = new QLineEdit;
  xyz->setPlaceholderText("X, Y, Z");
  xyz->setObjectName("sessionAxesPoint");
  row->addWidget(xyz);
  prompt->hide();
  auto error = new QLabel;
  error->setObjectName("sessionAxesWarning");
  error->setStyleSheet("color:#ad381b");
  error->hide();
  layout->addWidget(error);
  auto warn = [=](QString message) {
    error->setText(message);
    error->show();
    d->adjustSize();
  };
  auto buttons = new QDialogButtonBox;
  auto next = buttons->addButton("继续…", QDialogButtonBox::ActionRole);
  next->setObjectName("sessionAxesNext");
  next->setDefault(true);
  auto back = buttons->addButton("上一步", QDialogButtonBox::ActionRole);
  back->setObjectName("sessionAxesBack");
  back->hide();
  auto cancel = buttons->addButton("取消", QDialogButtonBox::RejectRole);
  cancel->setObjectName("sessionAxesCancel");
  layout->addWidget(buttons);
  connect(cancel, &QPushButton::clicked, d, &QDialog::reject);
  connect(v, &VtkViewer::viewportSourceChanging, d, &QDialog::reject);
  connect(w->module_tabs_, &QTabBar::currentChanged, d, &QDialog::reject);
  auto points = std::make_shared<std::vector<Point>>();
  auto advance = [=] {
    static const QStringList labels{"原点", "X 轴上的点", "XY 平面上的点"};
    text->setText("选择节点或输入" + labels.at(points->size()));
    xyz->clear();
    xyz->setFocus();
    next->setText(points->size() == 2 ? "完成" : "下一步");
    error->hide();
  };
  auto submit = [=](Point p) {
    if (v->current_file() != source || movieActive) {
      d->reject();
      return;
    }
    if (points->empty()) {
      points->push_back(p);
      advance();
      return;
    }
    const auto origin = points->front();
    Point direction;
    for (int i = 0; i < 3; ++i)
      direction[i] = p[i] - origin[i];
    auto length = vtkMath::Normalize(direction.data());
    if (!std::isfinite(length) || length == 0.) {
      warn("所选点不能与原点重合");
      return;
    }
    if (points->size() == 1) {
      points->push_back(direction);
      advance();
      return;
    }
    tensor::Basis axes;
    axes[0] = points->back();
    vtkMath::Cross(axes[0].data(), direction.data(), axes[2].data());
    if (vtkMath::Normalize(axes[2].data()) < 1.e-10) {
      warn("三点不能共线，请重新指定 XY 平面上的点");
      return;
    }
    vtkMath::Cross(axes[2].data(), axes[0].data(), axes[1].data());
    const auto id = name->text().trimmed();
    repo->sessionFrames[source].insert(id, {origin, axes});
    showCoordinateSystem(v, id);
    w->statusBar()->showMessage(
        "已创建会话坐标系 " + id + "，可在结果选项中选择。", 4500);
    d->accept();
  };
  connect(next, &QPushButton::clicked, d, [=] {
    if (setup->isVisible()) {
      const auto id = name->text().trimmed();
      if (id.isEmpty() || used(id)) {
        warn("请填写不重复的坐标系名称");
        return;
      }
      setup->hide();
      prompt->show();
      back->show();
      d->setWindowTitle("创建坐标系 · " + id);
      d->pick = [=](QPointF pixel) {
        auto widget = v->vtk_widget_;
        auto size = v->render_window_->GetSize();
        const auto x = pixel.x() * size[0] / widget->width();
        const auto y =
            (widget->height() - pixel.y() - 1) * size[1] / widget->height();
        vtkNew<vtkPointPicker> picker;
        picker->PickFromListOn();
        picker->AddPickList(v->actor_);
        picker->SetTolerance(.012);
        if (!picker->Pick(x, y, 0, v->renderer_)) {
          warn("请在视口中选择节点");
          return;
        }
        auto i = picker->GetPointId();
        auto base = v->geom_->GetOutput();
        if (i < 0 || i >= base->GetNumberOfPoints()) {
          warn("所选节点不可用");
          return;
        }
        Point p;
        base->GetPoint(i, p.data());
        // Pick on the rendered shape but define the system at unit scale.
        if (v->deform_enable_->isChecked()) {
          auto vector = v->deform_vector_->currentData().toString().toUtf8();
          auto u = ComplexGeometry::worldVector(base, vector.constData());
          if (!u) {
            warn("缺少变形变量");
            return;
          }
          for (int j = 0; j < 3; ++j)
            p[j] += u->GetComponent(i, j);
        }
        submit(p);
      };
      v->vtk_widget_->installEventFilter(d);
      advance();
      d->resize(540, d->sizeHint().height());
      d->move(w->mapToGlobal(QPoint(16, w->height() - d->height() - 38)));
      return;
    }
    auto fields =
        xyz->text().split(QRegularExpression("[,，]"), Qt::KeepEmptyParts);
    Point p;
    for (int i = 0; i < 3; ++i) {
      bool ok = false;
      p[i] = fields.value(i).toDouble(&ok);
      if (fields.size() != 3 || !ok || !std::isfinite(p[i])) {
        warn("请按 X, Y, Z 输入三个有限坐标");
        return;
      }
    }
    submit(p);
  });
  connect(back, &QPushButton::clicked, d, [=] {
    if (points->empty()) {
      v->vtk_widget_->removeEventFilter(d);
      d->pick = {};
      prompt->hide();
      back->hide();
      error->hide();
      setup->show();
      next->setText("继续…");
      d->setWindowTitle("创建坐标系");
    } else {
      points->pop_back();
      advance();
    }
  });
  d->show();
}
} // namespace gmp
#endif
