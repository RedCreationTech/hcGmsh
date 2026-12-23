#include "gmp/VtkViewer.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QTimer>
#include <cmath>
#ifdef GMP_ENABLE_VTK_VIEWER
#include <QVTKOpenGLNativeWidget.h>
#include <vtkCamera.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#endif

namespace gmp {
#ifdef GMP_ENABLE_VTK_VIEWER
namespace {
QPointF xy(SketchPoint2d p) { return {p.x, p.y}; }
SketchPoint2d world(QPointF p) { return {p.x(), p.y()}; }
QLineF segment(const SketchEntity &e) { return {xy(e.p1), xy(e.p2)}; }

// The preview and the click share the same trim interval. Crossing edges
// are references only. Rebuild the retained pieces with existing sketch
// commands.
struct Trim {
  int id = -1;
  QLineF removed;
  QList<QLineF> kept;
};
Trim trim_at(const SketchDocument &doc, SketchPoint2d p, double tol, int mode) {
  Trim t;
  auto *e = doc.entity(doc.hit_test(p, tol));
  if (!e || e->type != SketchEntityType::Line)
    return t;
  auto line = segment(*e);
  if (line.length() < 1e-8)
    return t;
  QList<double> cuts{0, 1};
  auto fraction = [&](QPointF q) {
    return QPointF::dotProduct(q - line.p1(), line.p2() - line.p1()) /
           QPointF::dotProduct(line.p2() - line.p1(), line.p2() - line.p1());
  };
  for (auto &other : doc.entities()) {
    if (other.id == e->id)
      continue;
    if (other.type == SketchEntityType::Line) {
      QPointF q;
      // An earlier trim can leave its endpoint a few ulps beyond the
      // crossing. Treat it as a cut point within the closed-loop tolerance.
      if (line.intersects(segment(other), &q) != QLineF::NoIntersection &&
          SketchDocument::distance_to_entity(other, world(q)) < 1e-7 &&
          SketchDocument::distance_to_entity(*e, world(q)) < 1e-7)
        cuts << qBound(0., fraction(q), 1.);
    } else {
      double a = fraction(xy(other.center));
      double d = QLineF(line.pointAt(a), xy(other.center)).length();
      if (d > other.radius)
        continue;
      double offset =
          std::sqrt(other.radius * other.radius - d * d) / line.length();
      for (double b : {a - offset, a + offset})
        if (b > 0 && b < 1 &&
            SketchDocument::distance_to_entity(other, world(line.pointAt(b))) <
                1e-7)
          cuts << b;
    }
  }
  std::sort(cuts.begin(), cuts.end());
  double f = qBound(0., fraction(xy(p)), 1.);
  for (int i = 1; i < cuts.size(); ++i) {
    double a = cuts[i - 1], b = cuts[i];
    if ((b - a) * line.length() < 1e-7 || f < a || f > b)
      continue;
    t.id = e->id;
    t.removed = QLineF(line.pointAt(a), line.pointAt(b));
    if (mode == 1)
      t.kept << t.removed;
    else {
      if (a * line.length() > 1e-7)
        t.kept << QLineF(line.p1(), t.removed.p1());
      if ((1 - b) * line.length() > 1e-7)
        t.kept << QLineF(t.removed.p2(), line.p2());
    }
    break;
  }
  return t;
}

int apply_trim(SketchDocument &doc, const Trim &t) {
  const auto before = *doc.entity(t.id);
  auto constraints = doc.constraints();
  QSet<int> lost;
  for (const auto &c : constraints)
    if (c.entity1 == t.id || c.entity2 == t.id)
      lost.insert(c.id);
  doc.remove_entity(t.id);
  for (auto line : t.kept) {
    SketchEntity e;
    e.p1 = world(line.p1());
    e.p2 = world(line.p2());
    int id = doc.add_entity(e);
    // Preserve constraints on surviving corners, never move one to a new
    // endpoint.
    for (auto c : constraints) {
      if (c.entity1 != t.id && c.entity2 != t.id)
        continue;
      if (c.type == SketchConstraintType::Coincident) {
        auto role = c.entity1 == t.id ? c.role1 : c.role2;
        if ((role == SketchPointRole::Start && e.p1 != before.p1) ||
            (role == SketchPointRole::End && e.p2 != before.p2))
          continue;
      } else if (c.type != SketchConstraintType::Horizontal &&
                 c.type != SketchConstraintType::Vertical)
        continue;
      if (c.entity1 == t.id)
        c.entity1 = id;
      if (c.entity2 == t.id)
        c.entity2 = id;
      doc.add_constraint(c);
      lost.remove(c.id);
    }
  }
  return lost.size();
}
} // namespace

// Transparent Qt layer over the actual VTK surface. The camera remains the
// only coordinate transform, including on a high-DPI monitor.
class SketchInteraction final : public QWidget {
  VtkViewer *v;
  QWidget *bar;
  QLabel *hint;
  QLineEdit *input;
  QComboBox *filter, *trimMode;
  QCheckBox *symbols;
  QPointF anchor, cursor;
  bool boxing = false, hover = false;
  int pending = -1;
  QList<int> openEdges;
  QDialog *constraints;
  QPointF toWorld(QPointF pt) const {
    SketchPoint2d p;
    auto size = v->render_window_->GetSize();
    v->sketch_display_to_world(
        qRound(pt.x() * size[0] / qMax(1, width())),
        size[1] - 1 - qRound(pt.y() * size[1] / qMax(1, height())), &p);
    return xy(p);
  }
  QPointF screen(SketchPoint2d p) const {
    auto size = v->render_window_->GetSize();
    auto r = v->renderer_;
    r->SetWorldPoint(p.x, p.y, 0, 1);
    r->WorldToDisplay();
    auto q = r->GetDisplayPoint();
    return {q[0] * width() / qMax(1, size[0]),
            (size[1] - 1 - q[1]) * height() / qMax(1, size[1])};
  }
  QPainterPath path(const SketchEntity &e) const {
    QPainterPath path;
    if (e.type == SketchEntityType::Line) {
      path.moveTo(screen(e.p1));
      path.lineTo(screen(e.p2));
    } else {
      auto c = screen(e.center);
      double r =
          QLineF(c, screen({e.center.x + e.radius, e.center.y})).length();
      QRectF box(c.x() - r, c.y() - r, 2 * r, 2 * r);
      if (e.type == SketchEntityType::Circle)
        path.addEllipse(box);
      else {
        double a = e.start_angle * 180 / M_PI, b = e.end_angle * 180 / M_PI;
        path.arcMoveTo(box, a);
        path.arcTo(box, a, b >= a ? b - a : b - a + 360);
      }
    }
    return path;
  }
  bool inBox(const SketchEntity &e) const {
    QRectF rect = QRectF(anchor, cursor).normalized();
    auto curve = path(e);
    const auto bounds = curve.boundingRect();
    bool inside = rect.contains(bounds.topLeft()) && rect.contains(bounds.bottomRight());
    bool crossing = false;
    if (!inside) {
      // Test the stroke, not the filled area inside a circle.
      for (const auto &poly : curve.toSubpathPolygons())
        for (int i = 1; i < poly.size(); ++i) {
          QPainterPath piece(poly[i - 1]);
          piece.lineTo(poly[i]);
          if (piece.intersects(rect))
            crossing = true;
        }
    }
    switch (filter->currentIndex()) {
    case 1:
      return inside;
    case 2:
      return crossing;
    case 3:
      return !inside;
    case 4:
      return !inside && !crossing;
    default:
      return inside || crossing;
    }
  }
  Trim trim() const {
    return trim_at(*v->sketch_doc_, world(toWorld(cursor)),
                   v->sketch_pick_tol(), trimMode->currentIndex());
  }
  void paintEvent(QPaintEvent *) override {
    if (!v->sketch_doc_ || v->is_sketch_preview() || !v->renderer_)
      return;
    QPainter p(this);
    auto o = screen({});
    double g = std::abs(screen({v->sketch_grid_, 0}).x() - o.x());
    if (g >= 7 && std::isfinite(g)) {
      p.setPen(QColor(156, 195, 226, 42));
      for (double x = std::fmod(o.x(), g); x < width(); x += g)
        p.drawLine(QPointF(x, 0), QPointF(x, height()));
      for (double y = std::fmod(o.y(), g); y < height(); y += g)
        p.drawLine(QPointF(0, y), QPointF(width(), y));
    }
    p.setPen(QPen(QColor(160, 207, 235, 128), 1, Qt::DashLine));
    p.drawLine(0, o.y(), width(), o.y());
    p.drawLine(o.x(), 0, o.x(), height());
    p.setRenderHint(QPainter::Antialiasing);
    if (boxing) {
      QRectF r = QRectF(anchor, cursor).normalized();
      p.fillRect(r, QColor(76, 164, 252, 48));
      p.drawRect(r);
      p.setPen(QPen(QColor("#ffe064"), 3));
      for (auto &e : v->sketch_doc_->entities())
        if (inBox(e))
          p.drawPath(path(e));
    }
    if (hover && v->sketch_tool_ == SketchToolTrim) {
      auto t = trim();
      p.setPen(QPen(
          trimMode->currentIndex() ? QColor("#64f5b2") : QColor("#ff705d"), 4));
      if (t.id >= 0)
        p.drawLine(screen(world(t.removed.p1())),
                   screen(world(t.removed.p2())));
    }
    if (hover && input->isVisible()) {
      auto pos = world(toWorld(cursor));
      auto q = v->sketch_snap(pos);
      if (q != pos) {
        p.setPen(QPen(QColor("#ffdf53"), 2));
        p.drawRect(QRectF(screen(q) - QPointF(4, 4), QSizeF(8, 8)));
      }
    }
    p.setPen(QPen(QColor("#ff704f"), 2));
    for (int id : openEdges) {
      auto e = v->sketch_doc_->entity(id);
      if (!e)
        continue;
      p.drawPath(path(*e));
      for (auto role : {SketchPointRole::Start, SketchPointRole::End}) {
        SketchPoint2d pt;
        if (!SketchDocument::point_at_role(*e, role, &pt))
          continue;
        bool joined = false;
        for (const auto &other : v->sketch_doc_->entities()) {
          if (other.id == id)
            continue;
          for (auto end : {SketchPointRole::Start, SketchPointRole::End}) {
            SketchPoint2d q;
            if (SketchDocument::point_at_role(other, end, &q) &&
                QLineF(xy(pt), xy(q)).length() <= 1e-6)
              joined = true;
          }
          if (joined)
            break;
        }
        if (!joined)
          p.drawEllipse(screen(pt), 6, 6);
      }
    }
    if (!symbols->isChecked())
      return;
    const QStringList labels = {"◎",  "H", "V", "∥", "⊥", "=",
                                "R=", "□", "D", "R", "∠"};
    for (auto &c : v->sketch_doc_->constraints()) {
      auto e = v->sketch_doc_->entity(c.entity1);
      if (!e)
        continue;
      SketchPoint2d pt;
      QPointF center = path(*e).pointAtPercent(.5);
      if (c.type == SketchConstraintType::Coincident &&
          SketchDocument::point_at_role(*e, c.role1, &pt))
        center = screen(pt);
      QRectF badge(center + QPointF(3, -18), QSizeF(18, 16));
      const bool hot = hover && badge.contains(cursor);
      if (hot) {
        p.setPen(QPen(QColor("#f7cf68"), 3));
        p.drawPath(path(*e));
        if (auto other = v->sketch_doc_->entity(c.entity2))
          p.drawPath(path(*other));
      }
      p.fillRect(badge, hot ? QColor("#ffdd75") : QColor("#99edcb"));
      p.setPen(QColor("#153347"));
      p.drawText(badge, Qt::AlignCenter, labels.value(int(c.type)));
    }
  }
  void prompt() {
    int tool = v->sketch_tool_;
    bool edit = v->sketch_doc_ && !v->is_sketch_preview();
    bar->setVisible(edit);
    setVisible(edit);
    if (!edit) {
      constraints->hide();
      return;
    }
    setGeometry(parentWidget()->rect());
    raise();
    input->setVisible(
        tool == SketchToolDrawLine || tool == SketchToolDrawRectangle ||
        tool == SketchToolDrawCircle || tool == SketchToolDrawArc);
    filter->setVisible(tool == SketchToolSelect);
    trimMode->setVisible(tool == SketchToolTrim);
    QStringList hints = {"选择图元 · Shift 加选 / Ctrl 减选",
                         v->sketch_stage_ ? "下一点 · 中键结束线链"
                                          : "选择起点 · 中键退出",
                         "指定圆心与半径点",
                         "指定圆心、起点、终点",
                         "选择要删除的图元",
                         "指定矩形的两个对角点",
                         "拖动图形",
                         "悬停直线预览，点击裁剪 · 中键退出"};
    hint->setText(hints.value(tool));
    update();
  }
  void finishTool() {
    if (pending >= 0) {
      if (!v->sketch_selection_.isEmpty()) {
        int type = pending;
        pending = -1;
        v->add_constraint_for_selection(type);
        return;
      }
      pending = -1;
    }
    if (v->sketch_stage_) {
      v->sketch_stage_ = 0;
      v->sketch_chain_last_ = -1;
      v->update_sketch_preview();
      prompt();
    } else
      v->set_sketch_tool(SketchToolSelect);
  }
  bool eventFilter(QObject *obj, QEvent *event) override {
    if (event->type() == QEvent::Resize)
      setGeometry(parentWidget()->rect());
    if (!v->sketch_doc_ || v->is_sketch_preview() ||
        v->sketch_navigation_mode_ >= 0)
      return false;
    if (event->type() == QEvent::Wheel) {
      QTimer::singleShot(0, this, [this] { update(); });
      return false;
    }
    if (event->type() == QEvent::Leave) {
      hover = false;
      update();
    }
    auto *m = dynamic_cast<QMouseEvent *>(event);
    if (!m)
      return false;
    cursor = m->position();
    hover = true;
    update();
    if (m->modifiers().testFlag(Qt::AltModifier) &&
        m->modifiers().testFlag(Qt::ControlModifier))
      return false;
    bool press = event->type() == QEvent::MouseButtonPress;
    if (m->button() == Qt::MiddleButton &&
        (v->sketch_tool_ != SketchToolSelect || pending >= 0)) {
      if (press)
        finishTool();
      return true;
    }
    if (v->sketch_tool_ == SketchToolTrim) {
      if (press && m->button() == Qt::LeftButton) {
        auto t = trim();
        if (t.id < 0) {
          hint->setText("请选直线段，圆弧可作为裁剪边界");
          return true;
        }
        int lost = apply_trim(*v->sketch_doc_, t);
        v->set_sketch_selection({});
        v->refresh_sketch();
        emit v->sketch_modified();
        QString feedback = QString("已裁剪 · 闭环 %1")
                               .arg(v->sketch_doc_->closed_loops().size());
        if (lost)
          feedback += QString(" · 移除 %1 个失效约束").arg(lost);
        emit v->sketch_prompt(feedback + " · 可撤销");
      }
      return m->button() == Qt::LeftButton;
    }
    if (v->sketch_tool_ != SketchToolSelect || m->button() != Qt::LeftButton) {
      if (press && m->button() == Qt::LeftButton)
        QTimer::singleShot(0, this, [this] { prompt(); });
      return false;
    }
    if (press) {
      anchor = cursor;
      boxing = true;
      return true;
    }
    if (!boxing || event->type() != QEvent::MouseButtonRelease)
      return false;
    boxing = false;
    bool minus = m->modifiers().testFlag(Qt::ControlModifier);
    bool add = m->modifiers().testFlag(Qt::ShiftModifier);
    auto ids = (minus || add) ? v->sketch_selection_ : QList<int>();
    int hit =
        v->sketch_doc_->hit_test(world(toWorld(cursor)), v->sketch_pick_tol());
    bool click = QLineF(anchor, cursor).length() < 4;
    for (auto &e : v->sketch_doc_->entities()) {
      if (click ? e.id != hit : !inBox(e))
        continue;
      ids.removeAll(e.id);
      if (!minus)
        ids << e.id;
    }
    v->set_sketch_selection(ids);
    if (pending >= 0 && !ids.empty() && !add && !minus) {
      bool single = pending == int(SketchConstraintType::Horizontal) ||
                    pending == int(SketchConstraintType::Vertical);
      if (single || ids.size() > 1)
        finishTool();
    }
    return true;
  }

public:
  SketchInteraction(VtkViewer *viewer, QWidget *row)
      : QWidget(viewer->vtk_widget_), v(viewer), bar(row) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    parentWidget()->setMouseTracking(true);
    parentWidget()->setObjectName("sketchSurface");
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(4, 2, 4, 2);
    auto button = [&](QString name, QString label) {
      auto b = new QPushButton(label, row);
      b->setObjectName(name);
      layout->addWidget(b);
      return b;
    };
    connect(button("sketchCancel", "取消"), &QPushButton::clicked, v,
            &VtkViewer::sketch_cancel_requested);
    connect(button("sketchEnd", "结束工具"), &QPushButton::clicked, this,
            [this] { finishTool(); });
    hint = new QLabel(row);
    hint->setMinimumWidth(90);
    hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(hint, 1);
    input = new QLineEdit(row);
    input->setObjectName("sketchCoordinates");
    input->setPlaceholderText("X, Y  (mm)");
    input->setMaximumWidth(136);
    layout->addWidget(input);
    connect(input, &QLineEdit::returnPressed, this, [this] {
      auto parts =
          input->text().trimmed().split(QRegularExpression("[,，\\s]+"));
      bool a, b;
      double x = parts.value(0).toDouble(&a), y = parts.value(1).toDouble(&b);
      if (parts.size() != 2 || !a || !b || !std::isfinite(x) ||
          !std::isfinite(y)) {
        hint->setText("请输入坐标，例如 20, 15");
        return;
      }
      QScopedValueRollback<bool> exact(v->sketch_exact_, true);
      v->sketch_cursor_ = {x, y};
      v->sketch_press({x, y}, false, false);
      input->clear();
      prompt();
    });
    filter = new QComboBox(row);
    filter->setObjectName("sketchFilter");
    filter->addItems(
        {"内部及相交", "仅内部", "仅相交", "外部及相交", "仅外部"});
    layout->addWidget(filter);
    trimMode = new QComboBox(row);
    trimMode->addItems({"删除段", "保留段"});
    layout->addWidget(trimMode);
    auto grid = new QCheckBox("网格捕捉", row);
    layout->addWidget(grid);
    connect(grid, &QCheckBox::toggled, this,
            [this](bool on) { v->sketch_grid_snap_ = on; });
    symbols = new QCheckBox("约束符号", row);
    symbols->setChecked(true);
    layout->addWidget(symbols);
    connect(symbols, &QCheckBox::toggled, this, [this] { update(); });
    constraints = new QDialog(v, Qt::Tool);
    constraints->setWindowTitle("添加约束");
    auto col = new QVBoxLayout(constraints);
    auto type = new QComboBox(constraints);
    type->addItems({"水平", "垂直", "等长", "平行", "垂直相交", "重合"});
    col->addWidget(type);
    auto actions = new QDialogButtonBox(
        QDialogButtonBox::Apply | QDialogButtonBox::Close, constraints);
    col->addWidget(actions);
    actions->button(QDialogButtonBox::Apply)->setObjectName("applyConstraint");
    connect(actions, &QDialogButtonBox::rejected, constraints,
            &QDialog::reject);
    connect(actions->button(QDialogButtonBox::Apply), &QPushButton::clicked,
            this, [this, type] {
              using C = SketchConstraintType;
              const C choices[] = {C::Horizontal,    C::Vertical,
                                   C::EqualLength,   C::Parallel,
                                   C::Perpendicular, C::Coincident};
              v->set_sketch_tool(SketchToolSelect);
              pending = int(choices[type->currentIndex()]);
              constraints->hide();
              v->set_sketch_selection({});
              hint->setText("选择需要约束的线 · Shift 加选后按中键完成");
            });
    connect(button("addConstraint", "添加约束…"), &QPushButton::clicked,
            constraints, &QDialog::show);
    connect(button("sketchDone", "完成"), &QPushButton::clicked, v,
            &VtkViewer::sketch_finish_requested);
    connect(v, &VtkViewer::sketch_tool_changed, this, [this] {
      pending = -1;
      boxing = false;
      hover = false;
      input->clear();
      prompt();
    });
    auto clearErrors = [this] {
      openEdges.clear();
      update();
    };
    connect(v, &VtkViewer::sketch_modified, this, clearErrors);
    connect(v, &VtkViewer::sketch_tool_changed, this, clearErrors);
    connect(v, &VtkViewer::sketch_selection_changed, this, clearErrors);
    connect(v, &VtkViewer::sketch_open_edges, this, [this](const QList<int> &ids) {
      v->set_sketch_selection(ids);
      openEdges = ids;
      update();
    });
    connect(v, &VtkViewer::sketch_prompt, this, [this](QString s) {
      hint->setText(s);
      hint->setToolTip(s);
    });
    parentWidget()->installEventFilter(this);
    prompt();
  }
};
#endif

QWidget *VtkViewer::create_sketch_prompt(QWidget *parent) {
  auto row = new QWidget(parent);
  row->hide();
#ifdef GMP_ENABLE_VTK_VIEWER
  if (vtk_widget_)
    new SketchInteraction(this, row);
#endif
  return row;
}

void VtkViewer::set_sketch_size(double size) {
#ifdef GMP_ENABLE_VTK_VIEWER
  if (renderer_ && size > 0) {
    sketch_grid_ = size / 20;
    renderer_->GetActiveCamera()->SetParallelScale(size * .62);
    render_window_->Render();
  }
#endif
}

void VtkViewer::restore_sketch_step() {
  if (!sketch_doc_)
    return;
  if (sketch_tool_ == SketchToolDrawLine && sketch_stage_) {
    auto edges = sketch_doc_->entities();
    if (auto last = sketch_doc_->entity(sketch_chain_last_))
      sketch_anchor1_ = last->p2;
    else if (!edges.empty() && edges.back().type == SketchEntityType::Line) {
      sketch_chain_last_ = edges.back().id;
      sketch_anchor1_ = edges.back().p2;
    } else
      sketch_stage_ = 0;
  }
  set_sketch_selection({});
  refresh_sketch();
}
} // namespace gmp
