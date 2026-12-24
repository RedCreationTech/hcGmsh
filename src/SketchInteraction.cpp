#include "SketchGeometry.h"
#include "gmp/SketchSolver.h"
#include "gmp/VtkViewer.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QSpinBox>
#include <QTimer>
#include <QTreeWidget>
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

// Use the same finite intersections and parameter interval for preview and
// commit.
struct Trim {
  int id = -1;
  SketchEntity highlight;
  QList<SketchEntity> kept;
};
Trim trim_at(const SketchDocument &doc, SketchPoint2d p, double tol, int mode) {
  using namespace sketch_geometry;
  Trim t;
  auto e = doc.entity(doc.hit_test(p, tol));
  if (!e)
    return t;
  const bool line = e->type == SketchEntityType::Line;
  const bool circle = e->type == SketchEntityType::Circle;
  const auto l = segment(*e);
  const double length = line ? l.length() : e->radius * sweep(*e);
  if (length <= eps)
    return t;
  const double start = circle ? 0 : e->start_angle;
  auto param = [&](QPointF q) {
    if (line)
      return qBound(0.,
                    QPointF::dotProduct(q - l.p1(), l.p2() - l.p1()) /
                        (length * length),
                    1.);
    double a = positive(angle(*e, q) - start);
    if (!circle && a > sweep(*e))
      return tau - a < a - sweep(*e) ? 0. : 1.;
    return a / sweep(*e);
  };
  auto piece = [&](double a, double b) {
    auto r = *e;
    if (line) {
      r.p1 = world(l.pointAt(a));
      r.p2 = world(l.pointAt(b));
    } else {
      r.type = SketchEntityType::Arc;
      r.start_angle = positive(start + a * sweep(*e));
      r.end_angle = positive(start + b * sweep(*e));
    }
    return r;
  };
  QList<double> cuts;
  if (!circle)
    cuts << 0. << 1.;
  for (const auto &other : doc.entities()) {
    if (e->id == other.id)
      continue;
    for (auto q : intersections(*e, other))
      cuts << param(q);
  }
  std::sort(cuts.begin(), cuts.end());
  cuts.erase(
      std::unique(cuts.begin(), cuts.end(),
                  [&](double a, double b) { return (b - a) * length < eps; }),
      cuts.end());
  t.id = e->id;
  if (cuts.size() < 2 || (!circle && cuts.size() == 2)) {
    if (mode == 1)
      return {};
    t.highlight = *e;
    return t;
  }
  double f = param(xy(p));
  if (circle) {
    if (f < cuts.front())
      f += 1;
    cuts << cuts.front() + 1;
  }
  for (int i = 1; i < cuts.size(); ++i) {
    double a = cuts[i - 1], b = cuts[i];
    if (f < a || f > b || (b - a) * length < eps)
      continue;
    t.highlight = piece(a, b);
    if (mode == 1)
      t.kept << t.highlight;
    else if (circle)
      t.kept << piece(b, a + 1);
    else {
      if (a * length > eps)
        t.kept << piece(0, a);
      if ((1 - b) * length > eps)
        t.kept << piece(b, 1);
    }
    return t;
  }
  return {};
}

// For a corner the picks specify the two portions to keep. Intersect their
// supporting lines, including when an edge has to be extended.
QList<Trim> corner(const SketchDocument &doc, int first, SketchPoint2d pick,
                   SketchPoint2d second, double tol) {
  const auto a = doc.entity(first), b = doc.entity(doc.hit_test(second, tol));
  if (!a || !b || a == b || a->type != SketchEntityType::Line ||
      b->type != SketchEntityType::Line)
    return {};
  QPointF q;
  if (segment(*a).intersects(segment(*b), &q) == QLineF::NoIntersection)
    return {};
  QList<Trim> result;
  for (auto e : {a, b}) {
    auto l = segment(*e);
    double side =
        QPointF::dotProduct(xy(e == a ? pick : second) - q, l.p2() - l.p1());
    if (std::abs(side) < 1e-8)
      return {};
    auto keep = *e, delta = *e;
    if (side < 0) {
      keep.p2 = world(q);
      delta.p1 = world(q);
    } else {
      keep.p1 = world(q);
      delta.p2 = world(q);
    }
    if (segment(keep).length() < 1e-7)
      return {};
    if (segment(delta).length() > 1e-7)
      result << Trim{e->id, delta, {keep}};
  }
  return result;
}

int apply_trim(SketchDocument &doc, const Trim &t) {
  auto before = *doc.entity(t.id);
  auto old = doc.constraints();
  doc.remove_entity(t.id);
  QList<int> ids;
  for (auto e : t.kept)
    ids << doc.add_entity(e);
  int lost = 0;
  using C = SketchConstraintType;
  for (auto c : old) {
    if (c.entity1 != t.id && c.entity2 != t.id)
      continue;
    bool migrated = false;
    for (int id : ids) {
      auto same = [&](SketchPointRole role) {
        SketchPoint2d p, q;
        return SketchDocument::point_at_role(before, role, &p) &&
               SketchDocument::point_at_role(*doc.entity(id), role, &q) &&
               QLineF(xy(p), xy(q)).length() < 1e-7;
      };
      if (c.type == C::Coincident || c.type == C::Fixed) {
        if ((c.entity1 == t.id && !same(c.role1)) ||
            (c.entity2 == t.id && !same(c.role2)))
          continue;
      } else if (c.type != C::Horizontal && c.type != C::Vertical &&
                 c.type != C::Radius && c.type != C::EqualRadius &&
                 c.type != C::Parallel && c.type != C::Perpendicular &&
                 c.type != C::Angle)
        continue;
      auto replacement = c;
      if (c.entity1 == t.id)
        replacement.entity1 = id;
      if (c.entity2 == t.id)
        replacement.entity2 = id;
      doc.add_constraint(replacement);
      migrated = true;
    }
    if (!migrated)
      ++lost;
  }
  return lost;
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
  QList<int> openEdges, conflicts;
  QLineEdit *saveName;
  int cornerId = -1;
  SketchPoint2d cornerPoint;
  bool direction() const { return filter->currentIndex() == 5; }
  bool insideOnly() const {
    return direction() ? cursor.x() >= anchor.x() : filter->currentIndex() == 1;
  }
  void options() {
    auto &d = *v->sketch_doc_;
    QDialog dialog(v);
    dialog.setObjectName("sketchOptionsDialog");
    dialog.setWindowTitle("草图选项");
    QVBoxLayout layout(&dialog);
    auto box = new QGroupBox("网格");
    layout.addWidget(box);
    auto form = new QFormLayout(box);
    auto check = [&](QString id, QString title, bool value) {
      auto c = new QCheckBox(title);
      c->setObjectName(id);
      c->setChecked(value);
      form->addRow(c);
      return c;
    };
    auto visible = check("gridVisible", "显示网格", d.grid_visible);
    auto automatic = new QCheckBox("自动");
    automatic->setObjectName("gridAuto");
    automatic->setChecked(!d.grid_spacing);
    auto spacing = new QDoubleSpinBox;
    spacing->setObjectName("gridSpacing");
    spacing->setDecimals(6);
    spacing->setRange(1e-6, 1e6);
    spacing->setValue(v->sketch_grid_);
    spacing->setDisabled(automatic->isChecked());
    auto row = new QHBoxLayout;
    row->addWidget(spacing);
    row->addWidget(automatic);
    form->addRow("主网格间距", row);
    connect(automatic, &QCheckBox::toggled, spacing, [this, spacing](bool on) {
      spacing->setDisabled(on);
      if (on)
        spacing->setValue(v->sketch_auto_grid_);
    });
    auto spin = [&](QString id, QString title, int value, int lo, int hi) {
      auto field = new QSpinBox;
      field->setObjectName(id);
      field->setRange(lo, hi);
      field->setValue(value);
      form->addRow(title, field);
      return field;
    };
    auto divisions = spin("gridMinor", "次网格等分", d.minor_intervals, 1, 20);
    auto snap = check("gridSnap", "捕捉到网格", v->sketch_grid_snap_);
    auto pre = check("preselectGeometry", "预选几何", v->sketch_preselect_);
    auto tol =
        spin("snapPixels", "捕捉容差（像素）", v->sketch_snap_pixels_, 1, 30);
    layout.addWidget(
        new QLabel("几何优先于网格。按住 Alt / Option 暂停捕捉。"));
    auto buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText("确定");
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    layout.addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (!dialog.exec())
      return;
    v->sketch_preselect_ = pre->isChecked();
    v->sketch_snap_pixels_ = tol->value();
    v->sketch_grid_snap_ = snap->isChecked();
    double fixed = automatic->isChecked() ? 0 : spacing->value();
    if (d.grid_spacing != fixed || d.grid_visible != visible->isChecked() ||
        d.minor_intervals != divisions->value()) {
      d.grid_spacing = fixed;
      d.grid_visible = visible->isChecked();
      d.minor_intervals = divisions->value();
      v->sketch_grid_ = fixed ? fixed : v->sketch_auto_grid_;
      emit v->sketch_modified();
    }
    update();
  }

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
        double a = e.start_angle * 180 / (sketch_geometry::tau / 2),
               b = e.end_angle * 180 / (sketch_geometry::tau / 2);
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
    bool inside =
        rect.contains(bounds.topLeft()) && rect.contains(bounds.bottomRight());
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
    if (direction())
      return inside || (!insideOnly() && crossing);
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
  QList<Trim> trims() const {
    auto q = world(toWorld(cursor));
    if (trimMode->currentIndex() == 2)
      return corner(*v->sketch_doc_, cornerId, cornerPoint, q,
                    v->sketch_pick_tol());
    auto t = trim_at(*v->sketch_doc_, q, v->sketch_pick_tol(),
                     trimMode->currentIndex());
    return t.id < 0 ? QList<Trim>{} : QList<Trim>{t};
  }
  void paintEvent(QPaintEvent *) override {
    if (!v->sketch_doc_ || v->is_sketch_preview() || !v->renderer_)
      return;
    QPainter p(this);
    auto o = screen({});
    double g = std::abs(screen({v->sketch_grid_, 0}).x() - o.x());
    if (v->sketch_doc_->grid_visible && g >= 7 && std::isfinite(g)) {
      auto lines = [&](double step, QColor color) {
        p.setPen(color);
        for (double x = std::fmod(o.x(), step); x < width(); x += step)
          p.drawLine(QPointF(x, 0), QPointF(x, height()));
        for (double y = std::fmod(o.y(), step); y < height(); y += step)
          p.drawLine(QPointF(0, y), QPointF(width(), y));
      };
      auto minor = g / v->sketch_doc_->minor_intervals;
      if (minor >= 7 && minor < g)
        lines(minor, QColor(170, 202, 225, 40));
      lines(g, QColor(168, 207, 238, 95));
    }
    p.setPen(QPen(QColor(160, 207, 235, 128), 1, Qt::DashLine));
    p.drawLine(0, o.y(), width(), o.y());
    p.drawLine(o.x(), 0, o.x(), height());
    p.setRenderHint(QPainter::Antialiasing);
    // A one-pixel VTK stroke can disappear behind the overlaid grid on
    // high-DPI displays. Render the exact path above it in logical pixels.
    for (const auto &e : v->sketch_doc_->entities()) {
      auto curve = path(e);
      p.setPen(QPen(QColor(24, 45, 72, 155), 3.2));
      p.drawPath(curve);
      p.setPen(QPen(v->sketch_selection_.contains(e.id) ? QColor("#ffad38")
                                                        : QColor("#fff273"),
                    1.8));
      p.drawPath(curve);
    }
    if (boxing) {
      QRectF r = QRectF(anchor, cursor).normalized();
      auto tint = insideOnly() ? QColor("#60b8ff") : QColor("#65ecc7");
      p.setPen(QPen(tint, 1.5, insideOnly() ? Qt::SolidLine : Qt::DashLine));
      tint.setAlpha(45);
      p.fillRect(r, tint);
      p.drawRect(r);
      p.setPen(QPen(QColor("#ffe064"), 3));
      for (auto &e : v->sketch_doc_->entities())
        if (inBox(e))
          p.drawPath(path(e));
    }
    if (hover && v->sketch_tool_ == SketchToolTrim) {
      if (auto first = v->sketch_doc_->entity(cornerId)) {
        p.setPen(QPen(QColor("#ffe064"), 3));
        p.drawPath(path(*first));
      }
      p.setPen(QPen(trimMode->currentIndex() == 1 ? QColor("#64f5b2")
                                                  : QColor("#ff705d"),
                    4));
      for (const auto &t : trims())
        p.drawPath(path(t.highlight));
    }
    if (hover && input->isVisible()) {
      auto q = v->sketch_snap(world(toWorld(cursor)));
      if (!v->sketch_snap_label_.isEmpty()) {
        auto at = screen(q);
        p.setPen(QPen(QColor("#ffdf53"), 2));
        p.drawRect(QRectF(at - QPointF(4, 4), QSizeF(8, 8)));
        auto label =
            v->sketch_snap_label_ +
            QString("  %1, %2").arg(q.x, 0, 'g', 6).arg(q.y, 0, 'g', 6);
        auto tag = p.fontMetrics().boundingRect(label).adjusted(-6, -4, 6, 4);
        tag.moveTopLeft((at + QPointF(12, 12)).toPoint());
        if (tag.right() > width())
          tag.moveRight(width() - 2);
        if (tag.bottom() > height())
          tag.moveBottom(at.y() - 10);
        p.fillRect(tag, QColor("#172c41"));
        p.drawText(tag, Qt::AlignCenter, label);
      }
    }
    p.setPen(QPen(QColor("#ff4fdb"), 4));
    for (int id : conflicts)
      if (auto e = v->sketch_doc_->entity(id))
        p.drawPath(path(*e));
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
    QHash<int, int> offsets;
    for (auto &c : v->sketch_doc_->constraints()) {
      auto e = v->sketch_doc_->entity(c.entity1);
      if (!e)
        continue;
      SketchPoint2d pt;
      QPointF center = path(*e).pointAtPercent(.5);
      if (c.type == SketchConstraintType::Coincident &&
          SketchDocument::point_at_role(*e, c.role1, &pt))
        center = screen(pt);
      auto label = labels.value(int(c.type));
      if (c.type == SketchConstraintType::Distance ||
          c.type == SketchConstraintType::Radius)
        label += QString::number(c.value, 'g', 5);
      if (c.type == SketchConstraintType::Angle)
        label += QString::number(c.value * 180 / (sketch_geometry::tau / 2),
                                 'g', 4) +
                 "°";
      int dy = c.type == SketchConstraintType::Coincident
                   ? 0
                   : offsets[e->id]++ * 18;
      QRectF badge(
          center + QPointF(3, -18 - dy),
          QSizeF(qMax(18, p.fontMetrics().horizontalAdvance(label) + 6), 16));
      const bool hot = hover && badge.contains(cursor);
      if (hot) {
        p.setPen(QPen(QColor("#f7cf68"), 3));
        p.drawPath(path(*e));
        if (auto other = v->sketch_doc_->entity(c.entity2))
          p.drawPath(path(*other));
      }
      p.fillRect(badge, (conflicts.contains(c.entity1) ||
                         conflicts.contains(c.entity2))
                            ? QColor("#ff75df")
                        : hot ? QColor("#ffdd75")
                              : QColor("#99edcb"));
      p.setPen(QColor("#153347"));
      p.drawText(badge, Qt::AlignCenter, label);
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
                         "自动裁剪"};
    if (tool == SketchToolTrim)
      hints[tool] = trimMode->currentIndex() == 2
                        ? "依次选择要保留的两条直线侧"
                        : "悬停预览，单击裁剪 · 中键退出";
    if (tool == SketchToolSelect && direction())
      hints[tool] = "向右全包，向左相交 · Shift 加选 / Ctrl 减选";
    hint->setText(hints.value(tool));
    update();
  }
  void finishTool() {
    if (cornerId >= 0) {
      cornerId = -1;
      prompt();
      return;
    }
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
      v->sketch_chain_first_ = -1;
      v->update_sketch_preview();
      prompt();
    } else
      v->set_sketch_tool(SketchToolSelect);
  }
  // Solve from the press snapshot on every move to avoid accumulating drift.
  SketchDocument original;
  int vertex = -1;
  SketchPointRole end = SketchPointRole::None;
  bool accepted = false;
  bool dragVertex(QMouseEvent *m) {
    if (v->sketch_tool_ != SketchToolMove)
      return false;
    auto &doc = *v->sketch_doc_;
    auto q = toWorld(cursor);
    if (m->type() == QEvent::MouseButtonPress &&
        m->button() == Qt::LeftButton && !m->modifiers()) {
      double distance = v->sketch_pick_tol();
      for (auto &e : doc.entities()) {
        if (e.type != SketchEntityType::Line)
          continue;
        for (auto role : {SketchPointRole::Start, SketchPointRole::End}) {
          SketchPoint2d p;
          SketchDocument::point_at_role(e, role, &p);
          auto d = QLineF(q, xy(p)).length();
          if (d < distance) {
            vertex = e.id;
            end = role;
            distance = d;
          }
        }
      }
      if (vertex >= 0) {
        original = doc;
        accepted = false;
        v->set_sketch_selection({vertex});
        return true;
      }
    }
    if (vertex < 0)
      return false;
    if (m->type() == QEvent::MouseMove) {
      auto trial = original;
      auto edge = trial.entity(vertex);
      auto &target = end == SketchPointRole::Start ? edge->p1 : edge->p2;
      bool locked = false;
      for (auto c : trial.constraints())
        if (c.entity1 == vertex && c.role1 == end &&
            c.type == SketchConstraintType::Fixed)
          locked = true;
      if (v->sketch_grid_snap_ && !v->sketch_bypass_) {
        double g = v->sketch_snap_grid();
        auto node =
            QPointF(std::round(q.x() / g) * g, std::round(q.y() / g) * g);
        if (QLineF(q, node).length() <=
            v->sketch_pick_tol() * v->sketch_snap_pixels_ / 10.)
          q = node;
      }
      target = world(q);
      SketchConstraint pin;
      pin.type = SketchConstraintType::Fixed;
      pin.entity1 = vertex;
      pin.role1 = end;
      trial.add_constraint(pin);
      SketchSolver solver;
      QString error;
      accepted = !locked && solver.solve(trial, &error);
      for (auto e : trial.entities())
        if (e.type == SketchEntityType::Line && segment(e).length() < 1e-7)
          accepted = false;
      doc = original;
      if (accepted) {
        for (auto e : trial.entities())
          *doc.entity(e.id) = e;
        hint->setText("拖动端点 · 释放确认，Esc 取消");
      } else
        hint->setText("无法移动端点 · " + error);
      v->refresh_sketch();
    } else if (m->type() == QEvent::MouseButtonRelease &&
               m->button() == Qt::LeftButton) {
      vertex = -1;
      if (accepted && doc.to_yaml_string() != original.to_yaml_string())
        emit v->sketch_modified();
      original.clear();
      prompt();
    }
    return true;
  }
  bool eventFilter(QObject *obj, QEvent *event) override {
    if (obj == saveName) {
      if (event->type() == QEvent::KeyPress &&
          static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
        saveName->hide();
        prompt();
        return true;
      }
      return false;
    }
    if (event->type() == QEvent::Resize)
      setGeometry(parentWidget()->rect());
    if (!v->sketch_doc_ || v->is_sketch_preview() ||
        v->sketch_navigation_mode_ >= 0)
      return false;
    if (event->type() == QEvent::KeyPress) {
      auto k = static_cast<QKeyEvent *>(event);
      if (vertex >= 0 && k->key() == Qt::Key_Escape) {
        *v->sketch_doc_ = original;
        vertex = -1;
        v->refresh_sketch();
        prompt();
        return true;
      }
      if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter ||
          k->key() == Qt::Key_Escape) {
        finishTool();
        return true;
      }
      if (k->key() == Qt::Key_Delete || k->key() == Qt::Key_Backspace) {
        v->sketch_delete_selected();
        return true;
      }
    }
    if (event->type() == QEvent::Wheel) {
      QTimer::singleShot(0, this, [this] { update(); });
      return false;
    }
    if (event->type() == QEvent::Leave) {
      v->sketch_bypass_ = false;
      hover = false;
      update();
    }
    auto *m = dynamic_cast<QMouseEvent *>(event);
    if (!m)
      return false;
    cursor = m->position();
    v->sketch_bypass_ = m->modifiers().testFlag(Qt::AltModifier);
    if (dragVertex(m))
      return true;
    if (event->type() == QEvent::MouseButtonDblClick &&
        m->button() == Qt::LeftButton &&
        v->sketch_tool_ == SketchToolDrawLine) {
      if (v->sketch_stage_)
        finishTool();
      return true;
    }
    hover = true;
    update();
    if (m->modifiers().testFlag(Qt::AltModifier) &&
        m->modifiers().testFlag(Qt::ControlModifier))
      return false;
    bool press = event->type() == QEvent::MouseButtonPress;
    if (press && m->button() == Qt::LeftButton && input->isVisible()) {
      // Use the same logical-to-display conversion as the preselection cursor.
      auto q = world(toWorld(cursor));
      v->sketch_cursor_ = q;
      v->sketch_press(q, m->modifiers().testFlag(Qt::ShiftModifier),
                      v->sketch_bypass_);
      parentWidget()->setFocus();
      prompt();
      return true;
    }
    if (m->button() == Qt::MiddleButton &&
        (v->sketch_tool_ != SketchToolSelect || pending >= 0)) {
      if (press)
        finishTool();
      return true;
    }
    if (v->sketch_tool_ == SketchToolTrim) {
      if (press && m->button() == Qt::LeftButton) {
        if (trimMode->currentIndex() == 2 && cornerId < 0) {
          cornerPoint = world(toWorld(cursor));
          auto e = v->sketch_doc_->entity(
              v->sketch_doc_->hit_test(cornerPoint, v->sketch_pick_tol()));
          if (e && e->type == SketchEntityType::Line) {
            cornerId = e->id;
            hint->setText("选择第二条直线的保留侧");
          }
          return true;
        }
        auto edits = trims();
        if (edits.isEmpty()) {
          hint->setText("无可用裁剪段，请检查交点和保留侧");
          return true;
        }
        int lost = 0;
        auto draft = *v->sketch_doc_;
        for (const auto &t : edits)
          lost += apply_trim(draft, t);
        cornerId = -1;
        *v->sketch_doc_ = std::move(draft);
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
    hint->setObjectName("sketchHint");
    hint->setMinimumWidth(90);
    hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(hint, 1);
    saveName = new QLineEdit(row);
    saveName->setObjectName("sketchSaveName");
    saveName->setMaximumWidth(170);
    saveName->hide();
    layout->addWidget(saveName);
    connect(saveName, &QLineEdit::returnPressed, this, [this] {
      auto name = saveName->text().trimmed();
      if (name.isEmpty())
        return;
      saveName->hide();
      prompt();
      emit v->sketch_save_as_requested(name);
    });
    saveName->installEventFilter(this);
    input = new QLineEdit(row);
    input->setObjectName("sketchCoordinates");
    input->setPlaceholderText("X, Y  (mm)");
    input->setMaximumWidth(136);
    layout->addWidget(input);
    connect(input, &QLineEdit::returnPressed, this, [this] {
      if (input->text().trimmed().isEmpty() &&
          v->sketch_tool_ == SketchToolDrawLine) {
        finishTool();
        return;
      }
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
        {"内部及相交", "仅内部", "仅相交", "外部及相交", "仅外部", "方向框选"});
    layout->addWidget(filter);
    trimMode = new QComboBox(row);
    trimMode->setObjectName("trimMode");
    trimMode->addItems({"删除段", "保留段", "角部"});
    layout->addWidget(trimMode);
    connect(trimMode, &QComboBox::currentIndexChanged, this, [this] {
      cornerId = -1;
      prompt();
    });
    connect(filter, &QComboBox::currentIndexChanged, this,
            [this] { prompt(); });
    connect(button("sketchOptions", "草图选项…"), &QPushButton::clicked, this,
            [this] { options(); });
    symbols = new QCheckBox("约束符号", row);
    symbols->setObjectName("sketchSymbols");
    symbols->setChecked(true);
    layout->addWidget(symbols);
    connect(symbols, &QCheckBox::toggled, this, [this] { update(); });
    constraints = new QDialog(v, Qt::Tool);
    constraints->setWindowTitle("添加约束");
    auto col = new QVBoxLayout(constraints);
    auto type = new QComboBox(constraints);
    type->setObjectName("constraintType");
    type->addItems({"水平", "垂直", "等长", "平行", "垂直相交", "重合"});
    col->addWidget(type);
    auto summary = new QLabel;
    auto list = new QTreeWidget;
    list->setObjectName("sketchConstraintTree");
    list->setHeaderLabels({"约束", "图元"});
    list->setRootIsDecorated(false);
    list->setColumnWidth(0, 172);
    list->setMinimumWidth(300);
    list->setMaximumHeight(170);
    col->addWidget(summary);
    col->addWidget(list);
    auto remove = new QPushButton("删除选中约束");
    remove->setObjectName("removeConstraint");
    col->addWidget(remove);
    auto populate = [this, list, remove, summary] {
      auto doc = v->sketch_doc_;
      if (!doc || v->is_sketch_preview())
        return;
      list->clear();
      remove->setEnabled(false);
      const QStringList types = {"重合 (Coincident)",
                                 "水平",
                                 "垂直",
                                 "平行",
                                 "垂直相交",
                                 "等长",
                                 "等半径",
                                 "固定",
                                 "距离",
                                 "半径",
                                 "角度"};
      for (auto c : doc->constraints()) {
        auto ids = QString::number(c.entity1);
        if (c.entity2 >= 0)
          ids += ", " + QString::number(c.entity2);
        auto row = new QTreeWidgetItem(
            list,
            {QString::number(c.id) + "   " + types.value(int(c.type)), ids});
        row->setData(0, Qt::UserRole, c.id);
        if (conflicts.contains(c.entity1) || conflicts.contains(c.entity2))
          row->setForeground(0, QColor("#b02083"));
      }
      SketchSolver solver;
      auto trial = *doc;
      QString error;
      if (!solver.solve(trial, &error))
        summary->setText(error);
      else
        summary->setText(
            trial.empty() ? "尚未绘制图元"
            : solver.last_dof() == 0
                ? "完全约束"
                : QString("欠约束 · 剩余自由度 %1").arg(solver.last_dof()));
    };
    connect(list, &QTreeWidget::currentItemChanged, this,
            [this, remove](QTreeWidgetItem *row) {
              if (!row || !v->sketch_doc_)
                return;
              auto c = v->sketch_doc_->constraint(
                  row->data(0, Qt::UserRole).toInt());
              if (!c)
                return;
              v->set_sketch_selection({c->entity1, c->entity2});
              remove->setEnabled(true);
            });
    connect(remove, &QPushButton::clicked, this, [this, list] {
      auto row = list->currentItem();
      if (row && v->sketch_doc_ &&
          v->sketch_doc_->remove_constraint(
              row->data(0, Qt::UserRole).toInt())) {
        v->refresh_sketch();
        emit v->sketch_modified();
      }
    });
    connect(v, &VtkViewer::sketch_modified, this, [this, populate] {
      if (constraints->isVisible())
        populate();
    });
    auto actions = new QDialogButtonBox(
        QDialogButtonBox::Apply | QDialogButtonBox::Close, constraints);
    col->addWidget(actions);
    actions->button(QDialogButtonBox::Apply)->setObjectName("applyConstraint");
    actions->button(QDialogButtonBox::Apply)->setText("应用");
    actions->button(QDialogButtonBox::Close)->setText("关闭");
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
    connect(button("addConstraint", "添加约束…"), &QPushButton::clicked, this,
            [this, populate] {
              populate();
              constraints->show();
              constraints->raise();
            });
    connect(
        button("sketchDimension", "尺寸…"), &QPushButton::clicked, this,
        [this] {
          using C = SketchConstraintType;
          auto ids = v->sketch_selection();
          if (ids.isEmpty() || ids.size() > 2) {
            hint->setText("请选择一条直线、圆、圆弧或两条夹角线");
            return;
          }
          auto e = v->sketch_doc_->entity(ids[0]);
          if (!e)
            return;
          C kind = e->type == SketchEntityType::Line ? C::Distance : C::Radius;
          double value = kind == C::Distance ? segment(*e).length() : e->radius;
          if (ids.size() == 2) {
            auto b = v->sketch_doc_->entity(ids[1]);
            if (!b || kind != C::Distance ||
                b->type != SketchEntityType::Line) {
              hint->setText("角度尺寸需要两条直线");
              return;
            }
            kind = C::Angle;
            value = sketch_geometry::positive(
                        std::atan2(segment(*b).dy(), segment(*b).dx()) -
                        std::atan2(segment(*e).dy(), segment(*e).dx())) *
                    180 / (sketch_geometry::tau / 2);
          }
          bool ok = false;
          double x = QInputDialog::getDouble(
              v, "编辑尺寸",
              kind == C::Angle      ? "夹角 (°)"
              : kind == C::Distance ? "长度"
                                    : "半径",
              value, 1e-6, kind == C::Angle ? 360. : 1e8, 6, &ok);
          if (ok)
            v->add_dimension_for_selection(
                int(kind),
                kind == C::Angle ? x * (sketch_geometry::tau / 2) / 180 : x);
        });
    connect(button("sketchDone", "完成"), &QPushButton::clicked, v,
            &VtkViewer::sketch_finish_requested);
    connect(v, &VtkViewer::sketch_tool_changed, this, [this] {
      pending = -1;
      cornerId = -1;
      vertex = -1;
      saveName->hide();
      boxing = false;
      hover = false;
      input->clear();
      prompt();
    });
    auto clearErrors = [this] {
      conflicts.clear();
      openEdges.clear();
      update();
    };
    connect(v, &VtkViewer::sketch_modified, this, clearErrors);
    connect(v, &VtkViewer::sketch_modified, this, [this] { cornerId = -1; });
    connect(v, &VtkViewer::sketch_tool_changed, this, clearErrors);
    connect(v, &VtkViewer::sketch_selection_changed, this, clearErrors);
    connect(v, &VtkViewer::sketch_conflict, this,
            [this](const QList<int> &ids, QString text) {
              conflicts = ids;
              emit v->sketch_prompt(text);
              update();
            });
    connect(v, &VtkViewer::sketch_open_edges, this,
            [this](const QList<int> &ids) {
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
    sketch_auto_grid_ = size / 20;
    sketch_grid_ = sketch_doc_ && sketch_doc_->grid_spacing > 0
                       ? sketch_doc_->grid_spacing
                       : sketch_auto_grid_;
    renderer_->GetActiveCamera()->SetParallelScale(size * .62);
    render_window_->Render();
  }
#endif
}

double VtkViewer::sketch_snap_grid() const {
#ifdef GMP_ENABLE_VTK_VIEWER
  if (sketch_doc_ && renderer_ && vtk_widget_) {
    double minor = sketch_grid_ / sketch_doc_->minor_intervals;
    if (minor * vtk_widget_->height() >=
        14 * renderer_->GetActiveCamera()->GetParallelScale())
      return minor;
  }
#endif
  return sketch_grid_;
}

void VtkViewer::restore_sketch_step() {
  if (!sketch_doc_)
    return;
  sketch_grid_ = sketch_doc_->grid_spacing > 0 ? sketch_doc_->grid_spacing
                                               : sketch_auto_grid_;
  if (sketch_tool_ == SketchToolDrawLine && sketch_stage_) {
    // Recover the end of this chain only. Removing its first segment
    // leaves the original start point active, even with older geometry.
    sketch_anchor1_ = sketch_chain_start_;
    for (const auto &edge : sketch_doc_->entities()) {
      if (sketch_chain_first_ < 0 || edge.id < sketch_chain_first_)
        continue;
      if (edge.type != SketchEntityType::Line || edge.p1 != sketch_anchor1_)
        break;
      sketch_anchor1_ = edge.p2;
    }
    sketch_cursor_ = sketch_anchor1_;
  }
  set_sketch_selection({});
  refresh_sketch();
}
} // namespace gmp
