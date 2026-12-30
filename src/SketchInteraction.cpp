#include "SketchAutoConstraints.h"
#include "SketchGeometry.h"
#include "SketchJunctions.h"
#include "SketchAxis.h"
#include "SketchTangency.h"
#include "SketchDimensions.h"
#include "gmp/SketchSolver.h"
#include "gmp/SketchViewport.h"
#include "gmp/VtkViewer.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRegion>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QSpinBox>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>
#include <cmath>
#include <optional>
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

// Use the two rays leaving the intersection. Choose the counterclockwise
// sweep containing the label, independent of selection and drawing order.
struct AngleSector {
  SketchConstraint constraint;
  QPointF center;
  double start;
};
std::optional<AngleSector> sector(const SketchDocument &doc, QList<int> ids,
                                  QPointF label) {
  if (ids.size() != 2)
    return {};
  if (ids[0] > ids[1])
    std::swap(ids[0], ids[1]);
  const auto *a = doc.entity(ids[0]), *b = doc.entity(ids[1]);
  if (!a || !b || a->type != SketchEntityType::Line ||
      b->type != SketchEntityType::Line)
    return {};
  QPointF joint;
  if (segment(*a).intersects(segment(*b), &joint) == QLineF::NoIntersection ||
      QLineF(joint, label).length() < sketch_geometry::eps)
    return {};
  auto ray = [&](const SketchEntity &line, SketchPointRole &role) {
    const auto p = xy(line.p1) - joint, q = xy(line.p2) - joint;
    const auto d = QPointF::dotProduct(p, p) - QPointF::dotProduct(q, q);
    bool reverse = d > 0 || (d == 0 && (p.x() > 0 || (p.x() == 0 && p.y() > 0)));
    role = reverse ? SketchPointRole::End : SketchPointRole::Start;
    auto dir = reverse ? p : q;
    return std::atan2(dir.y(), dir.x());
  };
  AngleSector result{};
  auto &c = result.constraint;
  c.type = SketchConstraintType::Angle;
  c.entity1 = a->id;
  c.entity2 = b->id;
  result.center = joint;
  result.start = ray(*a, c.role1);
  double end = ray(*b, c.role2);
  c.value = sketch_geometry::positive(end - result.start);
  auto delta = label - joint;
  if (sketch_geometry::positive(std::atan2(delta.y(), delta.x()) - result.start) > c.value) {
    std::swap(c.entity1, c.entity2);
    std::swap(c.role1, c.role2);
    result.start = end;
    c.value = sketch_geometry::tau - c.value;
  }
  return result;
}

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
  if (!e || e->is_construction())
    return t;
  const bool smooth = e->type == SketchEntityType::Spline;
  const bool line = e->type == SketchEntityType::Line;
  const bool circle = e->type == SketchEntityType::Circle;
  const auto l = segment(*e);
  const double length = smooth ? spline::spans(*e)
                        : line ? l.length()
                               : e->radius * sweep(*e);
  if (length <= eps)
    return t;
  const double start = circle ? 0 : e->start_angle;
  auto param = [&](QPointF q) {
    if (smooth)
      return spline::closest(*e, q) / length;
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
    if (smooth)
      return spline::slice(*e, a * length, b * length);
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
    if (other.is_construction() || e->id == other.id)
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

// The picks indicate which sides survive. Curves may have two intersections.
// Use the one nearest the picked portions; a spline may only be shortened.
QList<Trim> corner(const SketchDocument &doc, int first, SketchPoint2d pick,
                   SketchPoint2d second, double tol, bool extend) {
  using namespace sketch_geometry;
  using E = SketchEntityType;
  auto a = doc.entity(first), b = doc.entity(doc.hit_test(second, tol));
  if (!a || !b || a == b || a->is_construction() || b->is_construction() || a->type == E::Circle ||
      (!extend && b->type == E::Circle))
    return {};
  auto support = [](SketchEntity e) {
    if (e.type == E::Arc)
      e.type = E::Circle;
    return e;
  };
  auto x = support(*a), y = support(*b);
  QList<QPointF> candidates;
  if (x.type == E::Line && y.type == E::Line) {
    QPointF q;
    if (segment(x).intersects(segment(y), &q) != QLineF::NoIntersection)
      candidates << q;
  } else {
    // Extend linear supports only as far as the other curve's bounds.
    auto stretch = [](SketchEntity &line, const SketchEntity &curve) {
      if (line.type != E::Line)
        return;
      auto l = segment(line);
      if (l.length() < eps)
        return;
      double reach =
          QLineF(l.p1(), xy(curve.center)).length() + curve.radius + 1;
      for (auto p : curve.poles)
        reach = qMax(reach, QLineF(l.p1(), xy(p)).length() + 1);
      auto d = (l.p2() - l.p1()) * (reach / l.length());
      line.p1 = world(l.p1() - d);
      line.p2 = world(l.p1() + d);
    };
    stretch(x, y);
    stretch(y, x);
    candidates = intersections(x, y);
  }
  auto cost = [&](QPointF q) {
    return QLineF(q, xy(pick)).length() + QLineF(q, xy(second)).length();
  };
  if (candidates.isEmpty())
    return {};
  auto q = *std::min_element(candidates.begin(), candidates.end(),
                             [&](auto l, auto r) { return cost(l) < cost(r); });
  QList<Trim> result;
  for (auto e : {a, b}) {
    auto clicked = xy(e == a ? pick : second);
    if (e->type == E::Circle)
      continue;
    auto parameter = [&](QPointF p) {
      if (e->type == E::Spline)
        return spline::closest(*e, p) / spline::spans(*e);
      if (e->type == E::Line) {
        auto d = xy(e->p2) - xy(e->p1);
        return QPointF::dotProduct(p - xy(e->p1), d) /
               qMax(1e-20, QPointF::dotProduct(d, d));
      }
      double v = positive(angle(*e, p) - e->start_angle);
      if (v > (tau + sweep(*e)) / 2)
        v -= tau;
      return v / sweep(*e);
    };
    auto piece = [&](double l, double r) {
      if (e->type == E::Spline)
        return spline::slice(*e, l * spline::spans(*e), r * spline::spans(*e));
      auto part = *e;
      if (e->type == E::Line) {
        part.p1 = world(segment(*e).pointAt(l));
        part.p2 = world(segment(*e).pointAt(r));
      } else {
        part.start_angle = positive(e->start_angle + l * sweep(*e));
        part.end_angle = positive(e->start_angle + r * sweep(*e));
      }
      return part;
    };
    double t = parameter(q), side = parameter(clicked);
    if (extend && e == b) {
      if (t > eps && t < 1 - eps)
        result << Trim{e->id, *e, {piece(0, t), piece(t, 1)}};
      continue;
    }
    if (std::abs(side - t) < eps)
      return {};
    bool left = side < t;
    if ((left && t <= eps) || (!left && t >= 1 - eps))
      return {};
    double end = left ? 1 : 0;
    if (std::abs(t - end) < eps)
      continue;
    auto keep = left ? piece(0, t) : piece(t, 1);
    result << Trim{e->id, piece(qMin(t, end), qMax(t, end)), {keep}};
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
      } else if (c.type == C::Distance) {
        if (c.entity2 >= 0) {
          if ((c.entity1 == t.id && !same(c.role1)) ||
              (c.entity2 == t.id && !same(c.role2)))
            continue;
        } else {
          if (before.type != SketchEntityType::Line)
            continue;
          c.value = segment(*doc.entity(id)).length();
        }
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
  bool nearestTangent = false;
  bool singleConstraint() const {
    using C = SketchConstraintType;
    return pending == int(C::Horizontal) || pending == int(C::Vertical) ||
           pending == int(C::Fixed);
  }
  // Per-command world positions. Never serialize the clicks or reuse them
  // for a box selection, a different tool, or a reopened sketch.
  QMap<int, QPointF> tangentPicks;
  QList<int> openEdges, conflicts;
  QList<SketchJunction> junctions;
  QSet<int> fixed;
  bool publishingSolvedSketch = false;
  void diagnose() {
    fixed.clear();
    if (!v->sketch_doc_ || v->sketch_doc_->constraints().empty())
      return;
    auto trial = *v->sketch_doc_;
    SketchSolver solver;
    if (solver.solve(trial))
      fixed = solver.fully_constrained();
    else
      conflicts = solver.conflicting_entities().values();
    update();
  }
  QLineEdit *saveName;
  int cornerId = -1;
  SketchPoint2d cornerPoint;
  bool direction() const { return filter->currentIndex() == 5; }
  bool insideOnly() const {
    return direction() ? cursor.x() >= anchor.x() : filter->currentIndex() == 1;
  }
  auto_constraints::Options automaticOptions;
  bool selectingAuto = false;
  void endAuto(bool apply) {
    const auto ids = v->sketch_selection();
    if (apply && ids.size() < 2) {
      hint->setText("请至少选择两个图元，再按完成");
      return;
    }
    selectingAuto = false;
    prompt();
    if (!apply) {
      v->set_sketch_selection({});
      return;
    }
    auto &doc = *v->sketch_doc_;
    auto additions = auto_constraints::infer(
        doc, QSet<int>(ids.begin(), ids.end()), automaticOptions);
    if (additions.empty()) {
      hint->setText("没有符合容差的新约束");
      return;
    }
    auto draft = doc;
    for (const auto &item : additions)
      draft.add_constraint(item);
    SketchSolver solver;
    QString error;
    if (!solver.solve(draft, &error)) {
      emit v->sketch_conflict(solver.conflicting_entities().values(),
                              "未添加约束 · " + error);
      return;
    }
    doc = std::move(draft);
    v->set_sketch_selection({});
    v->refresh_sketch();
    // The solved draft is now the live document. Reuse its diagnostics
    // for this notification only; undo/redo and later edits solve normally.
    fixed = solver.fully_constrained();
    {
      QScopedValueRollback<bool> publishing(publishingSolvedSketch, true);
      emit v->sketch_modified();
    }
    hint->setText(QString("已添加 %1 条约束").arg(additions.size()));
  }
  void options() {
    auto &d = *v->sketch_doc_;
    QDialog dialog(v);
    dialog.setObjectName("sketchOptionsDialog");
    dialog.setWindowTitle("草图选项");
    QVBoxLayout layout(&dialog);
    auto tabs = new QTabWidget;
    tabs->setObjectName("sketchOptionTabs");
    layout.addWidget(tabs);
    auto box = new QWidget;
    tabs->addTab(box, "网格");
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
    auto general = new QWidget;
    tabs->addTab(general, "常规");
    form = new QFormLayout(general);
    auto pre = check("preselectGeometry", "预选几何", v->sketch_preselect_);
    auto tol =
        spin("snapPixels", "捕捉容差（像素）", v->sketch_snap_pixels_, 1, 30);
    form->addRow(new QLabel("几何优先于网格。按住 Alt / Option 暂停捕捉。"));
    auto constraintsPage = new QWidget;
    tabs->addTab(constraintsPage, "约束");
    form = new QFormLayout(constraintsPage);
    auto show =
        check("showSketchConstraints", "显示约束", symbols->isChecked());
    auto create = check("addConstraintsOnCreate", "创建图元时添加约束",
                        v->sketch_viewport_->addConstraintsOnCreate);
    form->addRow(new QLabel("保留端点重合与预选相切关系。关闭后仍可捕捉。"));
    auto group = new QGroupBox("自动约束");
    form->addRow(group);
    auto types = new QGridLayout(group);
    auto tolerance = [&](int row, QString label, QString key, int digits,
                         double max, double value) {
      auto field = new QDoubleSpinBox;
      field->setObjectName(key);
      field->setDecimals(digits);
      field->setRange(0, max);
      field->setValue(value);
      field->setSingleStep(value > 0 ? value : std::pow(10., -digits));
      types->addWidget(new QLabel(label), row, 0);
      types->addWidget(field, row, 1, 1, 2);
      return field;
    };
    auto linear = tolerance(0, "线性容差", "autoLinear", 9, 1.e6,
                            automaticOptions.linear);
    auto angular = tolerance(1, "角度容差 (°)", "autoAngular", 6, 44.999999,
                             automaticOptions.angular);
    auto enabled = [&](int index, QString label, QString key, bool state) {
      auto toggle = new QCheckBox(label);
      toggle->setObjectName(key);
      toggle->setChecked(state);
      types->addWidget(toggle, 2 + index / 3, index % 3);
      return toggle;
    };
    auto parallel =
        enabled(0, "平行", "autoParallel", automaticOptions.parallel);
    auto perpendicular =
        enabled(1, "垂直", "autoPerpendicular", automaticOptions.perpendicular);
    auto coincident =
        enabled(2, "重合", "autoCoincident", automaticOptions.coincident);
    auto tangent = enabled(3, "相切", "autoTangent", automaticOptions.tangent);
    auto concentric =
        enabled(4, "同心", "autoConcentric", automaticOptions.concentric);
    auto equalRadius =
        enabled(5, "等半径", "autoEqualRadius", automaticOptions.equalRadius);
    auto buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText("确定");
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    layout.addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (!dialog.exec())
      return;
    automaticOptions = {angular->value(),        linear->value(),
                        parallel->isChecked(),   perpendicular->isChecked(),
                        coincident->isChecked(), tangent->isChecked(),
                        concentric->isChecked(), equalRadius->isChecked()};
    symbols->setChecked(show->isChecked());
    v->sketch_viewport_->addConstraintsOnCreate = create->isChecked();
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
  QPainterPath path(const SketchEntity &e, bool forSelection = false) const {
    QPainterPath path;
    if (e.type == SketchEntityType::Spline) {
      path.moveTo(screen(e.poles.front()));
      for (size_t i = 1; i + 2 < e.poles.size(); i += 3)
        path.cubicTo(screen(e.poles[i]), screen(e.poles[i + 1]),
                     screen(e.poles[i + 2]));
    } else if (e.type == SketchEntityType::Line) {
      auto segment = [&](SketchPoint2d a, SketchPoint2d b) {
        path.moveTo(screen(a));
        path.lineTo(screen(b));
      };
      if (e.is_construction()) {
        // Project the viewport centre onto the infinite line. A half
        // diagonal either way covers its visible interval at any zoom.
        auto a = screen(e.p1), u = screen(e.p2) - a;
        double length = std::hypot(u.x(), u.y());
        if (length < 1.e-9) return path;
        u /= length;
        auto mid = a + u * QPointF::dotProduct(QPointF(rect().center()) - a, u);
        auto span = std::hypot(width(), height()) * .5 + 2;
        path.moveTo(mid - span*u);
        path.lineTo(mid + span*u);
        if (!forSelection && e.revolution_axis) {
          auto tip = screen(e.p2);
          auto side = QPointF(-u.y(), u.x()) * 4;
          path.moveTo(tip - 10*u + side);
          path.lineTo(tip);
          path.lineTo(tip - 10*u - side);
        }
      } else
        segment(e.p1, e.p2);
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
    auto curve = path(e, true);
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
    if (trimMode->currentIndex() >= 2)
      return corner(*v->sketch_doc_, cornerId, cornerPoint, q,
                    v->sketch_pick_tol(), trimMode->currentIndex() == 3);
    auto t = trim_at(*v->sketch_doc_, q, v->sketch_pick_tol(),
                     trimMode->currentIndex());
    return t.id < 0 ? QList<Trim>{} : QList<Trim>{t};
  }
  int axisUnderCursor() const {
    const auto point = world(toWorld(cursor));
    int selected = -1;
    double best = v->sketch_pick_tol();
    for (const auto& line : v->sketch_doc_->entities()) {
      if (!line.is_construction()) continue;
      const double distance = SketchDocument::distance_to_entity(line, point);
      if (distance < best - 1e-8) {
        selected = line.id;
        best = distance;
      } else if (std::abs(distance - best) < 1e-8) {
        selected = -1;
      }
    }
    return selected;
  }
  void paintEvent(QPaintEvent *) override {
    dimensionLabels.clear();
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
      if (e.is_construction()) {
        p.setPen(QPen(v->sketch_selection_.contains(e.id) ? QColor("#ffad38")
                                                          : QColor("#fff273"), 1.8, Qt::DashLine));
        p.drawPath(curve);
        continue;
      }
      p.setPen(QPen(QColor(24, 45, 72, 155), 3.2));
      p.drawPath(curve);
      p.setPen(QPen(v->sketch_selection_.contains(e.id) ? QColor("#ffad38")
                                                        : QColor("#fff273"),
                    1.8));
      p.drawPath(curve);
    }
    if (hover && v->sketch_tool_ == SketchToolPickAxis) {
      if (auto axis = v->sketch_doc_->entity(axisUnderCursor())) {
        p.setPen(QPen(QColor("#ff9933"), 3));
        p.drawPath(path(*axis));
      }
    }
    if (hover && v->sketch_guide_ready_) {
      const auto through = v->sketch_snap(world(toWorld(cursor)));
      p.setPen(QPen(QColor("#71efff"), 2, Qt::DashLine));
      p.drawPath(path(construction_line(through, v->sketch_guide_degrees_,
                                        v->sketch_auto_grid_ * 20)));
    }
    if (hover && v->sketch_tool_ == SketchToolAxis && v->sketch_stage_) {
      SketchEntity line;
      line.construction = true;
      line.p1 = v->sketch_anchor1_;
      line.p2 = v->sketch_snap(world(toWorld(cursor)));
      p.setPen(QPen(QColor("#71efff"), 2, Qt::DashLine));
      p.drawPath(path(line));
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
    if (v->sketch_tool_ == SketchToolSpline) {
      auto draft = samples;
      if (hover)
        draft.push_back(v->sketch_snap(world(toWorld(cursor))));
      p.setPen(QPen(QColor("#ffe064"), 2));
      if (draft.size() > 1)
        p.drawPath(path(spline::interpolate(draft)));
      for (auto pt : samples)
        p.drawEllipse(screen(pt), 4, 4);
    }
    p.setPen(QPen(QColor("#54e788"), 2.5));
    for (int id : fixed)
      if (!v->sketch_selection_.contains(id))
        if (auto e = v->sketch_doc_->entity(id))
          p.drawPath(path(*e));
    if (pending >= 0 && nearestTangent) {
      p.setPen(QPen(QColor("#ffdf53"), 2));
      for (auto pos : tangentPicks)
        p.drawEllipse(screen(world(pos)), 5, 5);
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
    }
    for (const auto &issue : junctions) {
      auto pos = screen(issue.point);
      auto color = issue.degree == 1 ? QColor("#ff7359") : QColor("#ffca31");
      p.setPen(QPen(color, 3));
      p.drawEllipse(pos, 7, 7);
      p.drawText(pos + QPointF(8, -8),
                 issue.degree == 1 ? QString("开口")
                                   : QString("分支 ×%1").arg(issue.degree));
    }
    if (sizing && !amount->isVisible() && hover) {
      auto angle = sector(*v->sketch_doc_, v->sketch_selection(), toWorld(cursor));
      if (angle) {
        auto center = screen(world(angle->center));
        auto radius = QLineF(center, cursor).length();
        auto degrees = 360 / sketch_geometry::tau;
        p.setPen(QPen(QColor("#ffdf61"), 2));
        p.drawArc(QRectF(center - QPointF(radius, radius), QSizeF(2 * radius, 2 * radius)),
                  qRound(angle->start * degrees * 16),
                  qRound(angle->constraint.value * degrees * 16));
        p.drawText(cursor + QPointF(9, -9),
                   QString::number(angle->constraint.value * degrees, 'g', 6) + "°");
      }
    }
    if (sizing && previewOK) {
      p.setPen(QPen(QColor("#6bf7f4"), 2.5, Qt::DashLine));
      for (auto &e : preview.entities())
        p.drawPath(path(e));
      p.drawText(screen(dimension.label),
                 amount->text() + (dimension.type == SketchConstraintType::Angle
                                       ? "°"
                                       : " mm"));
    }
    if (!symbols->isChecked() && !modifying)
      return;
    const QStringList labels = {"◎", "H",    "V",    "∥",    "⊥",
                                "=", "R=",   "□",    "D",    "R",
                                "∠", "外切", "内切", "相切", "相切"};
    QRegion occupied;
    for (auto &c : v->sketch_doc_->constraints()) {
      auto e = v->sketch_doc_->entity(c.entity1);
      if (!e)
        continue;
      SketchPoint2d pt;
      QPointF center = path(*e).pointAtPercent(.5);
      if ((c.type == SketchConstraintType::Coincident ||
           c.type == SketchConstraintType::Fixed ||
           c.type == SketchConstraintType::TangentSpline) &&
          SketchDocument::point_at_role(*e, c.role1, &pt))
        center = screen(pt);
      if (c.type == SketchConstraintType::TangentSpline && c.spline_t1 >= 0)
        center = screen(spline::coord(spline::at(*e, c.spline_t1)));
      if (c.type == SketchConstraintType::TangentLineCircle) {
        if (const auto *circle = v->sketch_doc_->entity(c.entity2)) {
          const QPointF start = screen(e->p1), delta = screen(e->p2) - start;
          const double d2 = QPointF::dotProduct(delta, delta);
          if (d2 > 0)
            center =
                start + delta * (QPointF::dotProduct(
                                     screen(circle->center) - start, delta) /
                                 d2);
        }
      }
      if (c.type == SketchConstraintType::TangentExternal ||
          c.type == SketchConstraintType::TangentInternal) {
        const auto *other = v->sketch_doc_->entity(c.entity2);
        SketchPoint2d contact;
        if (other &&
            tangency::contact(*e, *other,
                              c.type == SketchConstraintType::TangentInternal,
                              &contact))
          center = screen(contact);
      }
      auto label = labels.value(int(c.type));
      if (sketch_dimensions::isDimension(c.type)) {
        const double value = c.driving ? c.value :
            sketch_dimensions::measure(*v->sketch_doc_, c).value_or(c.value);
        label += c.type == SketchConstraintType::Angle
            ? QString::number(value * 360 / sketch_geometry::tau, 'g', 4) + "°"
            : QString::number(value, 'g', 5);
        if (!c.driving)
          label = "(" + label + ")";
      }
      if (c.placed) {
        p.setPen(QPen(QColor("#b6ecff"), 1));
        p.drawLine(center, screen(c.label));
        center = screen(c.label);
      }
      // A single spline can carry constraints on several distinct points.
      // Displace only overlapping labels, irrespective of entity order.
      QRectF badge(
          center + QPointF(3, -18),
          QSizeF(qMax(18, p.fontMetrics().horizontalAdvance(label) + 6), 16));
      if (!rect().contains(center.toPoint()))
        continue;
      if (badge.right() > width())
        badge.moveRight(center.x() - 3);
      const double y = badge.top();
      for (int i = 0; i <= height() / 9; ++i) {
        badge.moveTop(y + (i % 2 ? 1 : -1) * ((i + 1) / 2) * 18);
        if (badge.top() >= 0 && badge.bottom() <= height() &&
            !occupied.intersects(badge.toAlignedRect()))
          break;
      }
      occupied += badge.toAlignedRect();
      if (!badge.adjusted(-5, -5, 5, 5).contains(center)) {
        p.setPen(QPen(QColor("#b6ecff"), 1));
        p.drawLine(center, QPointF(badge.left(), badge.center().y()));
      }
      const bool dimensionLabel = sketch_dimensions::isDimension(c.type);
      if (dimensionLabel)
        dimensionLabels.insert(c.id, badge);
      const bool hot =
          selectedDimension == c.id ||
          (hover && badge.contains(cursor) && (!modifying || dimensionLabel));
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
    if (modifying && qEnvironmentVariableIsSet("GMP_SCREENSHOT_DIR")) {
      QVariantMap bounds;
      for (auto it = dimensionLabels.cbegin(); it != dimensionLabels.cend();
           ++it)
        bounds.insert(QString::number(it.key()), it.value());
      setProperty("sketchDimensionLabels", bounds);
    }
  }
  bool modifying = false;
  int selectedDimension = -1;
  QMap<int, QRectF> dimensionLabels;
  void stopModifying() {
    if (!modifying)
      return;
    modifying = false;
    conflicts.clear();
    selectedDimension = -1;
    prompt();
  }
  void modifyDimension(int id) {
    auto doc = v->sketch_doc_;
    const auto *original = doc ? doc->constraint(id) : nullptr;
    if (!original || !sketch_dimensions::isDimension(original->type))
      return;
    const auto before = *original;
    const auto measured = sketch_dimensions::measure(*doc, before);
    if (!measured)
      return;
    selectedDimension = id;
    conflicts.clear();
    update();
    const bool angle = before.type == SketchConstraintType::Angle;
    const double factor = angle ? 360 / sketch_geometry::tau : 1.;
    QDialog dialog(v);
    dialog.setWindowTitle("编辑尺寸");
    dialog.setObjectName("editDimensionDialog");
    auto form = new QFormLayout(&dialog);
    auto field = new QLineEdit(&dialog);
    field->setObjectName("editDimensionValue");
    form->addRow(angle                                         ? "角度 (°)"
                 : before.type == SketchConstraintType::Radius ? "半径 (mm)"
                                                               : "距离 (mm)",
                 field);
    auto reference = new QCheckBox("参考", &dialog);
    reference->setObjectName("editDimensionReference");
    reference->setChecked(!before.driving);
    form->addRow(reference);
    auto message = new QLabel(&dialog);
    message->setWordWrap(true);
    message->setObjectName("editDimensionError");
    message->setMinimumWidth(238);
    message->setStyleSheet("color:#a31561");
    form->addRow(message);
    auto refresh = [&] {
      const bool readOnly = reference->isChecked();
      field->setReadOnly(readOnly);
      field->setText(QString::number(
          (readOnly || !before.driving ? *measured : before.value) * factor,
          'g', 14));
      if (!readOnly) {
        field->selectAll();
        field->setFocus();
      }
      conflicts.clear();
      message->clear();
      update();
    };
    connect(reference, &QCheckBox::toggled, &dialog, refresh);
    auto buttons = new QDialogButtonBox(
        QDialogButtonBox::Apply | QDialogButtonBox::Cancel, &dialog);
    auto apply = buttons->button(QDialogButtonBox::Apply);
    apply->setText("应用");
    apply->setDefault(true);
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(apply, &QPushButton::clicked, &dialog, [&] {
      if (doc != v->sketch_doc_ || !doc->constraint(id)) {
        dialog.reject();
        return;
      }
      bool ok = false;
      const double value = field->text().toDouble(&ok);
      if (!reference->isChecked() &&
          (!ok || !(value > 0 && value <= 1e8) || (angle && value >= 360))) {
        message->setText(angle ? "角度应大于 0 且小于 360 度"
                               : "请输入有效的正尺寸");
        return;
      }
      auto draft = *doc;
      auto c = draft.constraint(id);
      c->driving = !reference->isChecked();
      c->value = c->driving ? value / factor : *measured;
      SketchSolver solver;
      QString error;
      if (!solver.solve(draft, &error)) {
        conflicts = solver.conflicting_entities().values();
        if (conflicts.empty())
          conflicts.append(before.entity1);
        message->setText("尺寸冲突 · " + error);
        update();
        return;
      }
      *doc = std::move(draft);
      v->refresh_sketch();
      emit v->sketch_modified();
      dialog.accept();
    });
    refresh();
    dialog.exec();
    selectedDimension = -1;
    conflicts.clear();
    update();
  }
  bool sizing = false, previewOK = false;
  QLineEdit *amount;
  QPushButton *alternate;
  QPushButton *previous;
  SketchConstraint dimension;
  SketchDocument preview;
  void cancelDimension() {
    if (sizing)
      conflicts.clear();
    sizing = previewOK = false;
    amount->hide();
    alternate->hide();
    preview.clear();
    update();
  }
  void previewDimension() {
    if (!sizing || !amount->isVisible() || !v->sketch_doc_)
      return;
    using C = SketchConstraintType;
    bool angle = dimension.type == C::Angle;
    bool ok = false;
    double value = amount->text().toDouble(&ok);
    previewOK = false;
    update();
    if (!ok || !std::isfinite(value) || value <= 0 || value > 1e8 ||
        (angle && value >= 360)) {
      hint->setText(angle ? "请输入 0 到 360 之间的角度" : "请输入正数");
      return;
    }
    dimension.value = angle ? value * sketch_geometry::tau / 360 : value;
    preview = *v->sketch_doc_;
    if (dimension.id) {
      auto c = preview.constraint(dimension.id);
      if (!c)
        return;
      *c = dimension;
    } else
      preview.add_constraint(dimension);
    SketchSolver solver;
    QString error;
    if (!solver.solve(preview, &error)) {
      conflicts = solver.conflicting_entities().values();
      if (conflicts.empty())
        conflicts = v->sketch_selection();
      hint->setText("尺寸冲突 · " + error);
      return;
    }
    conflicts.clear();
    previewOK = true;
    hint->setText(QString("%1 · 自由度 %2 · 回车或中键确认，Esc 取消")
                      .arg(angle                         ? "夹角 (°)"
                           : dimension.type == C::Radius ? "半径"
                                                         : "长度")
                      .arg(solver.last_dof()));
  }
  void commitDimension() {
    if (!previewOK || !sizing)
      return;
    *v->sketch_doc_ = preview;
    cancelDimension();
    v->refresh_sketch();
    emit v->sketch_modified();
    prompt();
  }
  void pickDimension() {
    if (amount->isVisible())
      return;
    using C = SketchConstraintType;
    using E = SketchEntityType;
    auto doc = v->sketch_doc_;
    auto ids = v->sketch_selection();
    auto point = world(toWorld(cursor));
    auto target = doc->hit_test(point, v->sketch_pick_tol());
    if (target > 0 && !ids.contains(target)) {
      if (doc->entity(target)->type == E::Spline) {
        hint->setText("请选择直线、圆或圆弧");
        return;
      }
      if (ids.size() != 1 || doc->entity(ids.first())->type != E::Line ||
          doc->entity(target)->type != E::Line)
        ids.clear();
      ids << target;
      v->set_sketch_selection(ids);
      hint->setText(ids.size() == 2 ? "移动鼠标选内角或外角，单击放置"
                                    : "单击放置尺寸，或选择第二条直线");
      return;
    }
    if (ids.empty() || ids.size() > 2)
      return;
    auto e = doc->entity(ids[0]);
    if (!e || e->type == E::Spline)
      return;
    dimension = {};
    dimension.entity1 = e->id;
    dimension.type = e->type == E::Line ? C::Distance : C::Radius;
    double value =
        dimension.type == C::Distance ? segment(*e).length() : e->radius;
    if (ids.size() == 2) {
      auto b = doc->entity(ids[1]);
      if (!b || e->type != E::Line || b->type != E::Line) {
        hint->setText("角度尺寸需要两条直线");
        return;
      }
      auto angle = sector(*doc, ids, xy(point));
      if (!angle) {
        hint->setText("请选择不平行的直线，并在交点以外放置角度");
        return;
      }
      dimension = angle->constraint;
      value = dimension.value * 360 / sketch_geometry::tau;
    }
    for (auto c : doc->constraints()) {
      if (c.type != dimension.type)
        continue;
      if ((c.entity1 == dimension.entity1 && c.entity2 == dimension.entity2) ||
          (c.type == C::Angle && c.entity1 == dimension.entity2 &&
           c.entity2 == dimension.entity1)) {
        if (!c.driving) {
          hint->setText("参考尺寸只读 · 请用修改尺寸切换为驱动尺寸");
          return;
        }
        if (c.type == C::Angle)
          dimension.id = c.id;
        else {
          dimension = c;
          value = c.value;
        }
        break;
      }
    }
    dimension.placed = true;
    dimension.label = point;
    alternate->setVisible(dimension.type == C::Angle);
    amount->show();
    amount->setText(QString::number(value, 'g', 10));
    amount->selectAll();
    amount->setFocus();
    previewDimension();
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
    const bool angleInput = tool == SketchToolAngledGuide && !v->sketch_guide_ready_;
    input->setPlaceholderText(angleInput ? "角度 (°)" : "X, Y  (mm)");
    input->setVisible(tool == SketchToolDrawLine || tool == SketchToolAxis ||
                      tool == SketchToolHorizontalGuide || tool == SketchToolVerticalGuide ||
                      tool == SketchToolAngledGuide ||
                      tool == SketchToolDrawRectangle ||
                      tool == SketchToolDrawCircle ||
                      tool == SketchToolDrawArc || tool == SketchToolThreePointArc || tool == SketchToolSpline);
    filter->setVisible(tool == SketchToolSelect);
    trimMode->setVisible(tool == SketchToolTrim);
    previous->setVisible(tool == SketchToolSpline);
    previous->setEnabled(!samples.empty());
    QStringList hints = {"选择图元 · Shift 加选 / Ctrl 减选",
                         v->sketch_stage_ ? "下一点 · 中键结束线链"
                                          : "选择起点 · 中键退出",
                         "指定圆心与半径点",
                         "指定圆心、起点、终点",
                         "选择要删除的图元",
                         "指定矩形的两个对角点",
                         "拖动图形",
                         "自动裁剪",
                         "选择样条通过点 · 中键完成，再按中键退出",
                         v->sketch_stage_ ? "指定旋转轴方向点" : "指定旋转轴起点",
                         "选择水平构造线上的点 · 中键结束",
                         "选择竖直构造线上的点 · 中键结束",
                         angleInput ? QString("输入角度 · 逆时针为正")
                                    : QString("选择 %1° 构造线上的点 · 中键结束").arg(v->sketch_guide_degrees_),
                         "请选择一条构造线作为旋转轴",
                         v->sketch_stage_ == 0 ? "三点圆弧 · 指定起点"
                         : v->sketch_stage_ == 1 ? "三点圆弧 · 指定不同的终点"
                         : "指定弧上第三点 · 不可重合或共线"};
    if (tool == SketchToolTrim)
      hints[tool] = trimMode->currentIndex() >= 2
                        ? (trimMode->currentIndex() == 3
                               ? "选择第一条边的保留侧，再选择边界"
                               : "依次选择两条曲线的保留侧")
                        : "悬停预览，单击裁剪 · 中键退出";
    if (modifying) {
      hint->setText("选择要修改的尺寸标注 · 中键或取消结束");
      update();
      return;
    }
    if (tool == SketchToolSelect && direction())
      hints[tool] = "向右全包，向左相交 · Shift 加选 / Ctrl 减选";
    hint->setText(selectingAuto ? "选择自动约束的图元，按完成或中键"
                                : hints.value(tool));
    update();
  }
  std::vector<SketchPoint2d> samples;
  void drawPoint(SketchPoint2d p, bool shift = false) {
    if (v->sketch_tool_ != SketchToolSpline) {
      v->sketch_press(p, shift, v->sketch_bypass_);
      return;
    }
    auto q = v->sketch_snap(p);
    if (samples.empty() || QLineF(xy(samples.back()), xy(q)).length() > 1e-7)
      samples.push_back(q);
    previous->setEnabled(!samples.empty());
    update();
  }
  void finishTool() {
    if (modifying) {
      stopModifying();
      return;
    }
    if (selectingAuto) {
      endAuto(true);
      return;
    }
    if (sizing) {
      cancelDimension();
      prompt();
      return;
    }
    if (v->sketch_tool_ == SketchToolSpline && !samples.empty()) {
      if (samples.size() > 1) {
        v->sketch_doc_->add_entity(spline::interpolate(samples));
        v->refresh_sketch();
        emit v->sketch_modified();
      }
      samples.clear();
      prompt();
      return;
    }
    if (cornerId >= 0) {
      cornerId = -1;
      prompt();
      return;
    }
    if (pending >= 0) {
      if (!v->sketch_selection_.isEmpty()) {
        int type = pending;
        if (nearestTangent && v->sketch_selection_.size() == 2) {
          const auto a = v->sketch_doc_->entity(v->sketch_selection_.first()),
                     b = v->sketch_doc_->entity(v->sketch_selection_.last());
          if (a && b &&
              (a->type == SketchEntityType::Spline ||
               b->type == SketchEntityType::Spline))
            type = int(SketchConstraintType::TangentSpline);
          else if (a && b &&
                   ((a->type == SketchEntityType::Line &&
                     tangency::circular(b->type)) ||
                    (b->type == SketchEntityType::Line &&
                     tangency::circular(a->type))))
            type = int(SketchConstraintType::TangentLineCircle);
          else if (a && b && tangency::circular(a->type) &&
                   tangency::circular(b->type) &&
                   tangency::nearestInternal(*a, *b))
            type = int(SketchConstraintType::TangentInternal);
        }
        using C = SketchConstraintType;
        const bool repeat = singleConstraint() || pending == int(C::Parallel) ||
                            pending == int(C::Perpendicular) || pending == int(C::EqualLength) ||
                            pending == int(C::EqualRadius);
        if (!repeat) pending = -1;
        v->sketch_viewport_->add_constraint_for_selection(type, tangentPicks);
        if (repeat && v->sketch_selection_.empty())
          hint->setText(hint->text() + " · 继续选择，Esc 退出");
        tangentPicks.clear();
        update();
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
        if (e.type != SketchEntityType::Line &&
            e.type != SketchEntityType::Spline)
          continue;
        for (auto role : spline::anchors(e)) {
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
      if (edge->type == SketchEntityType::Spline) {
        int i = end == SketchPointRole::Start ? 0
                : end == SketchPointRole::End ? spline::spans(*edge)
                                              : spline::index(end);
        spline::moveKnot(*edge, i, world(q));
      } else
        (end == SketchPointRole::Start ? edge->p1 : edge->p2) = world(q);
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
        for (const auto &c : trial.constraints())
          if (c.type == SketchConstraintType::TangentSpline)
            *doc.constraint(c.id) = c;
        hint->setText("拖动点 · 释放确认，Esc 取消");
      } else
        hint->setText(locked ? "固定点无法移动" : "无法移动点 · " + error);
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
    if (obj == amount) {
      if (event->type() == QEvent::KeyPress &&
          static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
        cancelDimension();
        prompt();
        return true;
      }
      return false;
    }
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
      if (modifying && k->key() == Qt::Key_Escape) {
        stopModifying();
        return true;
      }
      if (pending >= 0 && k->key() == Qt::Key_Escape) {
        pending = -1;
        boxing = false;
        tangentPicks.clear();
        v->set_sketch_selection({});
        prompt();
        update();
        return true;
      }
      if (selectingAuto && k->key() == Qt::Key_Escape) {
        endAuto(false);
        return true;
      }
      if (sizing &&
          (k->key() == Qt::Key_Escape || k->key() == Qt::Key_Return)) {
        if (k->key() == Qt::Key_Escape) {
          cancelDimension();
          prompt();
        } else
          commitDimension();
        return true;
      }
      if (k->key() == Qt::Key_Escape && !samples.empty()) {
        samples.clear();
        prompt();
        return true;
      }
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
    if (modifying) {
      hover = true;
      update();
      if (event->type() == QEvent::MouseButtonPress) {
        if (m->button() == Qt::MiddleButton)
          stopModifying();
        else if (m->button() == Qt::LeftButton) {
          for (auto it = dimensionLabels.cbegin(); it != dimensionLabels.cend();
               ++it)
            if (it.value().contains(cursor)) {
              const int id = it.key();
              modifyDimension(id);
              break;
            }
        }
      }
      return true;
    }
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
    if (v->sketch_tool_ == SketchToolPickAxis) {
      if (press && m->button() == Qt::MiddleButton)
        finishTool();
      else if (event->type() == QEvent::MouseButtonRelease && m->button() == Qt::LeftButton) {
        const int id = axisUnderCursor();
        if (id <= 0) {
          hint->setText("请在远离交点的位置单击一条构造线");
        } else {
          v->set_sketch_tool(SketchToolSelect);
          v->set_sketch_selection({id});
          emit v->sketch_axis_picked(id);
        }
      }
      return true;
    }
    if (sizing) {
      if (press && m->button() == Qt::MiddleButton) {
        if (amount->isVisible())
          commitDimension();
        else {
          cancelDimension();
          prompt();
        }
      } else if (press && m->button() == Qt::LeftButton)
        pickDimension();
      return true;
    }
    if (press && m->button() == Qt::LeftButton && input->isVisible()) {
      // Use the same logical-to-display conversion as the preselection cursor.
      auto q = world(toWorld(cursor));
      v->sketch_cursor_ = q;
      drawPoint(q, m->modifiers().testFlag(Qt::ShiftModifier));
      parentWidget()->setFocus();
      prompt();
      return true;
    }
    if (m->button() == Qt::MiddleButton &&
        (v->sketch_tool_ != SketchToolSelect || pending >= 0 ||
         selectingAuto)) {
      if (press)
        finishTool();
      return true;
    }
    if (v->sketch_tool_ == SketchToolTrim) {
      if (press && m->button() == Qt::LeftButton) {
        if (trimMode->currentIndex() >= 2 && cornerId < 0) {
          cornerPoint = world(toWorld(cursor));
          auto e = v->sketch_doc_->entity(
              v->sketch_doc_->hit_test(cornerPoint, v->sketch_pick_tol()));
          if (e && !e->is_construction() && e->type != SketchEntityType::Circle) {
            cornerId = e->id;
            hint->setText(trimMode->currentIndex() == 3
                              ? "选择裁剪或延伸的边界"
                              : "选择第二条边的保留侧");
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
        SketchSolver solver;
        QString problem;
        if (!draft.constraints().empty() && !solver.solve(draft, &problem)) {
          emit v->sketch_prompt("裁剪与现有约束冲突 · " + problem);
          return true;
        }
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
    const auto pos = toWorld(cursor);
    int hit = v->sketch_doc_->hit_test(world(pos), v->sketch_pick_tol());
    bool click = QLineF(anchor, cursor).length() < 4;
    bool picking = pending >= 0 && nearestTangent;
    const bool pair = pending >= 0 && !singleConstraint();
    bool next = pair && click && hit >= 0 && v->sketch_selection_.size() == 1;
    auto ids = (minus || add || next) ? v->sketch_selection_ : QList<int>();
    if (picking && ids.empty())
      tangentPicks.clear();
    for (auto &e : v->sketch_doc_->entities()) {
      if (click ? e.id != hit : !inBox(e))
        continue;
      ids.removeAll(e.id);
      if (picking) {
        tangentPicks.remove(e.id);
        if (click && !minus)
          tangentPicks.insert(e.id, pos);
      }
      if (!minus)
        ids << e.id;
    }
    v->set_sketch_selection(ids);
    if (picking) {
      if (ids.size() == 1)
        hint->setText(
            "选择第二个图元 · 等距时点选靠近所需切点的一侧 · Esc 取消");
      else if (ids.size() == 2 && (add || minus))
        hint->setText("已选两个图元 · 中键完成 · Esc 取消");
      else if (ids.empty())
        hint->setText("选择第一个图元 · Esc 取消");
      update();
    }
    if (pending >= 0 && !ids.empty() && !add && !minus) {
      if (singleConstraint() || ids.size() > 1)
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
    setObjectName("sketchOverlay");
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(4, 2, 4, 2);
    auto button = [&](QString name, QString label) {
      auto b = new QPushButton(label, row);
      b->setObjectName(name);
      layout->addWidget(b);
      return b;
    };
    auto editDimension = new QAction("修改尺寸", v);
    editDimension->setObjectName("editSketchDimension");
    connect(editDimension, &QAction::triggered, this, [this] {
      if (!v->sketch_doc_ || v->is_sketch_preview())
        return;
      constraints->hide();
      modifying = true;
      prompt();
    });
    auto automatic = new QAction("自动约束", v);
    automatic->setObjectName("autoConstrainSketch");
    connect(automatic, &QAction::triggered, this, [this] {
      if (!v->sketch_doc_ || v->is_sketch_preview())
        return;
      constraints->hide();
      selectingAuto = true;
      prompt();
    });
    connect(button("sketchCancel", "取消"), &QPushButton::clicked, this,
            [this] {
              if (v->sketch_tool_ == SketchToolPickAxis)
                finishTool();
              else if (modifying)
                stopModifying();
              else if (selectingAuto)
                endAuto(false);
              else
                emit v->sketch_cancel_requested();
            });
    connect(button("sketchEnd", "结束工具"), &QPushButton::clicked, this,
            [this] { finishTool(); });
    previous = button("splinePrevious", "上一步");
    connect(previous, &QPushButton::clicked, this, [this] {
      if (!samples.empty())
        samples.pop_back();
      prompt();
    });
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
      if (v->sketch_tool_ == SketchToolAngledGuide && !v->sketch_guide_ready_) {
        bool ok = false;
        const double angle = input->text().trimmed().toDouble(&ok);
        if (!ok || !std::isfinite(angle)) {
          hint->setText("请输入有效角度");
          input->selectAll();
          return;
        }
        v->sketch_guide_degrees_ = angle;
        v->sketch_guide_ready_ = true;
        input->clear();
        prompt();
        return;
      }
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
      drawPoint({x, y});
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
    trimMode->addItems({"自动裁剪", "保留段", "角部", "裁剪 / 延伸"});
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
    type->addItems({"水平", "垂直", "等长", "平行", "垂直相交", "重合", "固定",
                    "等半径", "相切 · 最近位置", "相切 · 圆或圆弧内切",
                    "相切 · 圆或圆弧外切"});
    col->addWidget(type);
    auto summary = new QLabel;
    summary->setObjectName("constraintState");
    auto locate = new QComboBox;
    locate->setObjectName("constraintLocate");
    col->addWidget(locate);
    connect(locate, &QComboBox::activated, this, [this, locate](int index) {
      if (index < 1 || !v->sketch_doc_)
        return;
      auto ids = conflicts;
      v->set_sketch_selection({locate->itemData(index).toInt()});
      conflicts = ids;
      update();
    });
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
    auto populate = [this, list, remove, summary, locate] {
      auto doc = v->sketch_doc_;
      if (!doc || v->is_sketch_preview())
        return;
      list->clear();
      locate->clear();
      locate->addItem("定位图元…");
      for (auto &e : doc->entities()) {
        auto status = conflicts.contains(e.id)             ? "冲突"
                      : fixed.contains(e.id)               ? "完全约束"
                      : e.type == SketchEntityType::Spline ? "样条通过点"
                                                           : "欠约束";
        locate->addItem(QString("图元 %1 · %2").arg(e.id).arg(status), e.id);
      }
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
                                 "角度",
                                 "圆或圆弧外切",
                                 "圆或圆弧内切",
                                 "直线与圆或圆弧相切",
                                 "样条相切"};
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
      if (!conflicts.empty())
        summary->setText(
            QString("冲突 · %1 个图元 · 原几何保留").arg(conflicts.size()));
      else if (!solver.solve(trial, &error))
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
              const C choices[] = {
                  C::Horizontal,      C::Vertical,       C::EqualLength,
                  C::Parallel,        C::Perpendicular,  C::Coincident,
                  C::Fixed,           C::EqualRadius,    C::TangentExternal,
                  C::TangentInternal, C::TangentExternal};
              auto selected = v->sketch_selection_;
              v->set_sketch_tool(SketchToolSelect);
              nearestTangent = type->currentIndex() == 8;
              tangentPicks.clear();
              pending = int(choices[type->currentIndex()]);
              constraints->hide();
              v->set_sketch_selection(selected);
              parentWidget()->setFocus();
              if (selected.size() >= 2 || (!selected.empty() && singleConstraint())) {
                finishTool();
                return;
              }
              hint->setText(
                  nearestTangent ? "依次点选或框选两个图元，至少一条曲线 · "
                                   "等距时点选所需分支"
                  : type->currentIndex() >= 8
                      ? "选择两个圆或圆弧 · Shift 加选后按中键完成"
                  : singleConstraint()
                      ? "连续点选或框选 · Shift 加选后中键应用 · Esc 退出"
                      : "依次选择图元 · Shift 加选后按中键完成");
            });
    connect(button("addConstraint", "添加约束…"), &QPushButton::clicked, this,
            [this, populate] {
              stopModifying();
              pending = -1;
              populate();
              constraints->show();
              constraints->raise();
            });
    amount = new QLineEdit(row);
    amount->setObjectName("sketchDimensionValue");
    amount->setMaximumWidth(105);
    amount->installEventFilter(this);
    layout->addWidget(amount);
    alternate = button("sketchAlternate", "切换方向");
    alternate->setToolTip("切换内角与外角，保持两条直线的位置");
    amount->hide();
    alternate->hide();
    connect(alternate, &QPushButton::clicked, this, [this] {
      bool ok;
      double degrees = amount->text().toDouble(&ok);
      if (!ok || !(degrees > 0 && degrees < 360))
        return;
      std::swap(dimension.entity1, dimension.entity2);
      std::swap(dimension.role1, dimension.role2);
      amount->setText(QString::number(360 - degrees, 'g', 10));
      amount->selectAll();
      amount->setFocus();
    });
    connect(amount, &QLineEdit::textChanged, this,
            [this] { previewDimension(); });
    connect(amount, &QLineEdit::returnPressed, this,
            [this] { commitDimension(); });
    connect(
        button("sketchDimension", "尺寸"), &QPushButton::clicked, this, [this] {
          auto prior = v->sketch_selection();
          v->set_sketch_tool(SketchToolSelect);
          constraints->hide();
          sizing = true;
          v->set_sketch_selection(prior);
          filter->hide();
          hint->setText("选择直线或圆弧，再单击放置尺寸 · 两条直线标注夹角");
        });
    connect(button("sketchDone", "完成"), &QPushButton::clicked, this, [this] {
      if (modifying)
        stopModifying();
      else if (selectingAuto)
        endAuto(true);
      else if (sizing && amount->isVisible())
        commitDimension();
      else if (pending >= 0 || sizing || !samples.empty())
        finishTool();
      else
        emit v->sketch_finish_requested();
    });
    connect(v, &VtkViewer::sketch_tool_changed, this, [this] {
      modifying = false;
      selectingAuto = false;
      cancelDimension();
      samples.clear();
      pending = -1;
      tangentPicks.clear();
      nearestTangent = false;
      cornerId = -1;
      vertex = -1;
      saveName->hide();
      boxing = false;
      hover = false;
      input->clear();
      prompt();
      if (v->sketch_tool_ == SketchToolAngledGuide) input->setFocus();
    });
    auto clearErrors = [this] {
      conflicts.clear();
      openEdges.clear();
      junctions.clear();
      update();
    };
    connect(v, &VtkViewer::sketch_modified, this, [this] {
      if (sizing) {
        cancelDimension();
        prompt();
      }
    });
    connect(v, &VtkViewer::sketch_modified, this, clearErrors);
    connect(v, &VtkViewer::sketch_modified, this, [this] {
      if (!publishingSolvedSketch)
        diagnose();
    });
    connect(v, &VtkViewer::sketch_tool_changed, this, [this] { diagnose(); });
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
              junctions = sketch_junctions(*v->sketch_doc_);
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
  emit sketch_tool_changed(sketch_tool_);
}
} // namespace gmp
