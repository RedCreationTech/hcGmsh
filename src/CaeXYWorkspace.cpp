#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeXYWorkspace.h"
#include "CaeXYAxisEditor.h"
#include "MaterialDataTable.h"
#include "gmp/MainWindow.h"
#include "gmp/VtkViewer.h"
#include <QtWidgets>
namespace gmp {
namespace {
// An XY plot is a viewport display, not a new model/result source. Keep the
// VTK viewer alive so its camera, frame and active field remain unchanged.
class XYChart final : public QWidget {
  QStringList names;
  QList<xy::Series> curves;
  xy::Axes axes;
  xy::Axis ranges[2];
  QRectF area;
  QPointF map(QPointF pt) const {
    auto f = [&](int i, double value) {
      auto v = axes.style[i].scale.transform(value);
      return std::clamp(ranges[i].fraction(v), -10000., 10000.);
    };
    return {area.left() + area.width() * f(0, pt.x()),
            area.bottom() - area.height() * f(1, pt.y())};
  }
  void mouseDoubleClickEvent(QMouseEvent *e) override {
    if (!edit || e->button() != Qt::LeftButton)
      return;
    auto pt = e->position();
    if (pt.y() >= area.bottom() - 5 && pt.x() >= area.left())
      edit(0);
    else if (pt.x() <= area.left() + 5 && pt.y() >= area.top())
      edit(1);
  }
  void drawAxis(QPainter &p, int i) {
    const auto &s = axes.style[i];
    const auto &range = ranges[i];
    const bool horizontal = i == 0;
    int target = horizontal ? qBound(1, int(area.width() / 96), 8)
                            : qBound(1, int(area.height() / 48), 8);
    auto ticks = s.scale.ticks(range, target);
    auto point = [&](double f, double offset) {
      return horizontal ? QPointF(area.left() + area.width() * f,
                                  area.bottom() + offset)
                        : QPointF(area.left() - offset,
                                  area.bottom() - area.height() * f);
    };
    p.save();
    p.setPen(QColor("#dfe6ef"));
    for (auto f : ticks)
      p.drawLine(point(f, 0),
                 point(f, horizontal ? -area.height() : -area.width()));
    p.setPen(s.axis.pen());
    p.drawLine(point(0, 0), point(1, 0));
    auto tick = [&](double f, double length) {
      if (!s.placement)
        return;
      p.setPen(s.tick.pen());
      p.drawLine(point(f, s.placement == 2 ? 0 : -length),
                 point(f, s.placement == 1 ? 0 : length));
    };
    p.setFont(s.labelFont);
    const double gap = s.length + 3;
    QStringList numbers;
    for (int k = 0; k < ticks.size(); ++k) {
      double f = ticks[k];
      tick(f, s.length);
      if (k + 1 < ticks.size())
        for (int j = 1; j <= s.scale.minor; ++j)
          tick(f + (ticks[k + 1] - f) * j / (s.scale.minor + 1.),
               s.length * .55);
      if (!s.labelSide || !s.frequency || k % s.frequency)
        continue;
      auto value = s.label.text(s.scale.value(range.tick(f)));
      numbers << value;
      p.setPen(s.axis.color);
      const bool inside = s.labelSide == 1;
      auto pos = point(f, inside ? -gap : gap);
      auto height = QFontMetricsF(p.font()).height() + 3;
      if (horizontal) {
        double width =
            std::max(46., QFontMetricsF(p.font()).horizontalAdvance(value) + 6);
        auto left = qBound(0., pos.x() - width / 2,
                           std::max(0., double(this->width()) - width));
        p.drawText(QRectF(left, pos.y() - (inside ? height : 0), width, height),
                   Qt::AlignCenter, value);
      } else {
        auto width = inside ? area.width() : pos.x() - 23;
        p.drawText(QRectF(pos.x() - (inside ? 0 : width), pos.y() - height / 2,
                          width, height),
                   (inside ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter,
                   value);
      }
    }
    setProperty(horizontal ? "xNumbers" : "yNumbers", numbers);
    p.setFont(s.titleFont);
    p.setPen(s.titleColor);
    auto label = s.defaultTitle ? labels[i] : s.title;
    if (s.scale.kind >= xy::Scale::Db10)
      label += " (dB)";
    setProperty(horizontal ? "xTitle" : "yTitle", label);
    if (horizontal)
      p.drawText(
          QRectF(area.left(),
                 area.bottom() + gap + QFontMetricsF(s.labelFont).height() + 5,
                 area.width(), QFontMetricsF(p.font()).height() + 4),
          Qt::AlignCenter, label);
    else {
      p.translate(4 + QFontMetricsF(p.font()).height() / 2, area.center().y());
      p.rotate(-90);
      p.drawText(QRectF(-area.height() / 2, -19, area.height(), 38),
                 Qt::AlignCenter, label);
    }
    p.restore();
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.fillRect(rect(), QColor("#ffffff"));
    if (curves.isEmpty() || width() < 225 || height() < 150)
      return;
    const auto metrics = fontMetrics();
    const int legend = width() > 520 ? qMin(width() / 4, 210) : 0;
    const auto &ys = axes.style[1], &xs = axes.style[0];
    int left = 106;
    if (ys.labelSide == 2) {
      QFontMetrics labels(ys.labelFont);
      for (auto f : ys.scale.ticks(ranges[1], 8)) {
        auto value = ys.label.text(ys.scale.value(ranges[1].tick(f)));
        left = qMax(left, labels.horizontalAdvance(value) + ys.length +
                              QFontMetrics(ys.titleFont).height() + 16);
      }
    }
    int bottom = qMax(62, xs.length + QFontMetrics(xs.titleFont).height() +
                              QFontMetrics(xs.labelFont).height() + 16);
    area = QRectF(rect().adjusted(qMin(width() / 2, left), 44, -36 - legend,
                                  -qMin(height() / 2, bottom)));
    setProperty("plotArea", area);
    auto ink = QColor("#21354b");
    const QString palette[] = {"#135cb2", "#c53a20", "#007b65",
                               "#793bb1", "#a8630a", "#0d869b"};
    drawAxis(p, 0);
    drawAxis(p, 1);
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < curves.size(); ++i) {
      auto color = QColor(palette[i % 6]);
      p.setPen(QPen(color, 2, i % 12 < 6 ? Qt::SolidLine : Qt::DashLine));
      QPolygonF path;
      const auto &pts = curves.at(i).points;
      path.reserve(pts.size());
      for (const auto &pt : pts)
        path << map(pt);
      p.save();
      p.setClipRect(area.adjusted(-.5, -.5, .5, .5));
      p.drawPolyline(path);
      p.restore();
      if (path.size() <= 180) {
        p.setBrush(Qt::white);
        for (auto pt : path)
          if (area.adjusted(-.1, -.1, .1, .1).contains(pt))
            p.drawEllipse(pt, 3.5, 3.5);
      }
      if (legend) {
        auto u = area.right() + 16, v = area.top() + 14 + i * 26;
        p.drawLine(QPointF(u, v), QPointF(u + 20, v));
        p.setPen(ink);
        p.drawText(QRectF(u + 27, v - 12, legend - 21, 24),
                   Qt::AlignLeft | Qt::AlignVCenter,
                   metrics.elidedText(names[i], Qt::ElideRight, legend - 29));
      }
    }
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    double best = 10;
    QString label;
    for (int i = 0; i < curves.size(); ++i)
      for (const auto &pt : curves.at(i).points) {
        auto pos = map(pt);
        if (!area.adjusted(-.1, -.1, .1, .1).contains(pos))
          continue;
        double d = QLineF(pos, e->position()).length();
        if (d >= best)
          continue;
        best = d;
        label = QString("%1\nX = %2\nY = %3")
                    .arg(names[i], formatMaterialNumber(pt.x()),
                         formatMaterialNumber(pt.y()));
      }
    if (label.isEmpty())
      QToolTip::hideText();
    else
      QToolTip::showText(e->globalPosition().toPoint(),
                         Qt::convertFromPlainText(label), this);
  }

public:
  xy::Axis bounds[2];
  QString labels[2];
  std::function<void(int)> edit;
  void configure(xy::Axes &a) {
    for (int i = 0; i < 2; ++i) {
      auto &scale = a.style[i].scale;
      if (!scale.resolve(bounds[i], ranges[i]).isEmpty()) {
        // A different data series can invalidate log scale or a single
        // manual limit. Revert only the affected axis to automatic scaling.
        scale = {};
        scale.resolve(bounds[i], ranges[i]);
      }
    }
    axes = a;
    update();
  }
  QLabel *caption;
  QPushButton *back;
  XYChart() {
    setObjectName("xyChart");
    setMouseTracking(true);
    auto top = new QHBoxLayout(this);
    top->setAlignment(Qt::AlignTop);
    caption = new QLabel;
    caption->setTextFormat(Qt::PlainText);
    caption->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    caption->setStyleSheet("font-weight:bold;color:#21354b");
    top->addWidget(caption, 1);
    back = new QPushButton("返回模型视图");
    back->setObjectName("xyBack");
    top->addWidget(back);
  }
  void display(xy::Axes &settings, int slot, const QStringList &keys,
               const QMap<QString, xy::Series> &source) {
    curves.clear();
    names = keys;
    for (const auto &name : names) {
      const auto &s = source.constFind(name).value();
      if (curves.empty()) {
        auto first = s.points.first();
        bounds[0] = {first.x(), first.x()};
        bounds[1] = {first.y(), first.y()};
        labels[0] = s.xLabel;
        labels[1] = s.yLabel;
      }
      if (labels[0] != s.xLabel)
        labels[0] = "X";
      if (labels[1] != s.yLabel)
        labels[1] = "Y";
      curves << s;
      for (auto p : s.points) {
        bounds[0].include(p.x());
        bounds[1].include(p.y());
      }
    }
    caption->setText(QString("XYPlot-%1    ").arg(slot + 1) +
                     names.join("  /  "));
    caption->setToolTip(Qt::convertFromPlainText(names.join("\n")));
    setProperty("curves", names);
    if (!names.empty())
      configure(settings);
  }
};
QDialog *popup(QWidget *parent, QString title) {
  auto d = new QDialog(parent);
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setWindowTitle(title);
  d->setWindowModality(Qt::WindowModal);
  auto l = new QFormLayout(d);
  l->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  d->setMinimumWidth(345);
  return d;
}
template <class Fn> void finish(QDialog *d, QString prefix, Fn accept) {
  auto l = static_cast<QFormLayout *>(d->layout());
  auto hint = new QLabel;
  hint->setObjectName(prefix + "Error");
  hint->setStyleSheet("color:#ad341a");
  hint->setTextFormat(Qt::PlainText);
  l->addRow(hint);
  for (auto spin : d->findChildren<QSpinBox *>())
    QObject::connect(spin, &QSpinBox::valueChanged, hint, &QLabel::clear);
  for (auto field : d->findChildren<QLineEdit *>())
    QObject::connect(field, &QLineEdit::textChanged, hint, &QLabel::clear);
  for (auto table : d->findChildren<QTableWidget *>())
    QObject::connect(table, &QTableWidget::cellChanged, hint, &QLabel::clear);
  auto b =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  auto ok = b->button(QDialogButtonBox::Ok),
       cancel = b->button(QDialogButtonBox::Cancel);
  ok->setText("确定");
  cancel->setText("取消");
  ok->setObjectName(prefix + "Ok");
  cancel->setObjectName(prefix + "Cancel");
  l->addRow(b);
  QObject::connect(b, &QDialogButtonBox::accepted, d, [=] {
    auto why = accept();
    if (!why.isEmpty())
      hint->setText(why);
    else
      d->accept();
  });
  QObject::connect(b, &QDialogButtonBox::rejected, d, &QDialog::reject);
  d->open();
}
QString checkName(QString key, const QMap<QString, xy::Series> &data) {
  if (key.isEmpty())
    return "请输入名称";
  if (data.contains(key))
    return "名称已存在，请换一个名称";
  return {};
}
QString value(QTableWidget *t, int r, int c) {
  auto i = t->item(r, c);
  return i ? i->text() : QString();
}
} // namespace

CaeXYWorkspace::CaeXYWorkspace(MainWindow *w, QWidget *model)
    : QObject(w), host(w), modelView(model) {
  auto view = new XYChart;
  chart = view;
  chart->hide();
  auto layout = static_cast<QVBoxLayout *>(model->parentWidget()->layout());
  layout->addWidget(chart, 1);
  connect(view->back, &QPushButton::clicked, this,
          &CaeXYWorkspace::restoreView);
  auto tools = w->findChild<QMenu *>("toolsMenu");
  auto xy = tools->addMenu("XY 数据");
  xy->setObjectName("xyMenu");
  auto manageAction = xy->addAction("管理器…");
  manageAction->setObjectName("xyManagerAction");
  connect(manageAction, &QAction::triggered, this, [this] { manage(); });
  plotMenu = xy->addMenu("绘制");
  plotMenu->setObjectName("xyPlotMenu");
  plotMenu->setEnabled(false);
  auto options = w->menuBar()->addMenu("选项");
  options->setObjectName("xyOptionsRoot");
  auto xyOptions = options->addMenu("XY 选项");
  xyOptions->setObjectName("xyOptions");
  axisAction = xyOptions->addAction("坐标轴…");
  axisAction->setObjectName("xyAxisAction");
  axisAction->setEnabled(false);
  connect(axisAction, &QAction::triggered, this, [this] { editAxis(0); });
  view->edit = [this](int i) { editAxis(i); };
  auto axisButton = new QToolButton;
  axisButton->setDefaultAction(axisAction);
  axisButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
  axisButton->setObjectName("xyAxisTool");
  static_cast<QHBoxLayout *>(view->layout())->insertWidget(1, axisButton);
  auto update = [this, xy, options](int tab) {
    bool visual = tab == 11 || tab == 12;
    xy->menuAction()->setVisible(visual);
    options->menuAction()->setVisible(visual);
    if (!visual) {
      restoreView();
      if (manager)
        manager->hide();
    }
  };
  connect(host->module_tabs_, &QTabBar::currentChanged, this, update);
  update(host->module_tabs_->currentIndex());
  connect(host, &MainWindow::modelAboutToChange, this,
          &CaeXYWorkspace::restoreView);
  connect(host->viewer_, &VtkViewer::viewportSourceChanging, this,
          &CaeXYWorkspace::restoreView);
}
void CaeXYWorkspace::attachPeer(QWidget *model) {
  peerView = model;
  auto view = new XYChart;
  peerChart = view;
  view->setObjectName("xyPeerChart");
  view->back->setObjectName("xyPeerBack");
  view->back->hide();
  view->caption->setAttribute(Qt::WA_TransparentForMouseEvents);
  view->hide();
  static_cast<QVBoxLayout *>(model->parentWidget()->layout())
      ->addWidget(view, 1);
}
void CaeXYWorkspace::editAxis(int index) {
  if (!plotting() || index < 0 || index > 1)
    return;
  if (axisEditor)
    axisEditor->close();
  auto view = static_cast<XYChart *>(chart);
  auto &settings = axes[slot];
  axisEditor =
      new xy::AxisEditor(host, settings, view->bounds, view->labels, index,
                         [view, &settings] { view->configure(settings); });
  axisEditor->show();
  axisEditor->raise();
}
void CaeXYWorkspace::renderPlots() {
  if (axisEditor)
    axisEditor->close();
  if (axisAction->isEnabled() != plotting()) {
    axisAction->setEnabled(plotting());
    QTimer::singleShot(0, this, [this] {
      if (!host->teardown_)
        host->refresh_results_navigation();
    });
  }
  auto render = [this](QWidget *view, QWidget *plot, int side,
                       const QStringList &names) {
    if (!plot || (names.empty() && plot->isHidden()))
      return;
    static_cast<XYChart *>(plot)->display(axes[side], side, names, curves);
    view->setVisible(names.empty());
    plot->setVisible(!names.empty());
  };
  render(modelView, chart, slot, plots.current);
  render(peerView, peerChart, 1 - slot, plots.peer);
  if (host->refresh_viewport_titles_)
    host->refresh_viewport_titles_();
}
void CaeXYWorkspace::restoreView() {
  if (exchanging || plots.current.empty())
    return;
  plots.current.clear();
  renderPlots();
}
QString CaeXYWorkspace::nextName() const {
  int n = 1;
  while (curves.contains("XYData-" + QString::number(n)))
    ++n;
  return "XYData-" + QString::number(n);
}
void CaeXYWorkspace::fromTable(QTableWidget *grid) {
  QList<int> cols;
  for (int i = 0; i < grid->columnCount(); ++i) {
    int c = grid->horizontalHeader()->logicalIndex(i);
    if (!grid->isColumnHidden(c))
      cols << c;
  }
  if (cols.size() < 2)
    return;
  auto d = popup(grid, "从表格创建 XY 数据");
  auto form = static_cast<QFormLayout *>(d->layout());
  auto name = new QLineEdit(nextName());
  name->setObjectName("xyName");
  form->addRow("名称", name);
  auto spin = [&](QString id, QString label, int index) {
    auto s = new QSpinBox;
    s->setObjectName(id);
    s->setRange(1, cols.size());
    s->setValue(index);
    auto row = new QHBoxLayout;
    auto text = new QLabel;
    text->setMinimumWidth(150);
    row->addWidget(s);
    row->addWidget(text, 1);
    auto change = [=](int i) {
      text->setText(grid->horizontalHeaderItem(cols[i - 1])->text());
    };
    connect(s, &QSpinBox::valueChanged, text, change);
    change(index);
    form->addRow(label, row);
    return s;
  };
  auto x = spin("xyX", "X 值列号", 1), y = spin("xyY", "Y 值列号", 2);
  form->addRow(
      new QLabel("按表格从左至右的可见列编号。数据仅保留在本次会话。"));
  finish(d, "xyCreate", [=]() -> QString {
    auto key = name->text().trimmed();
    auto why = checkName(key, curves);
    if (!why.isEmpty())
      return why;
    int a = cols[x->value() - 1], b = cols[y->value() - 1];
    xy::Series s{grid->horizontalHeaderItem(a)->text(),
                 grid->horizontalHeaderItem(b)->text(),
                 {}};
    why = s.read(grid->rowCount(), a, b,
                 [=](int r, int c) { return value(grid, r, c); });
    if (!why.isEmpty())
      return why;
    curves.insert(key, s);
    sync({key});
    host->statusBar()->showMessage(
        QString("已创建 %1 · %2 点。可视化 → 工具 → XY 数据 → 绘制")
            .arg(key)
            .arg(s.points.size()),
        5500);
    return {};
  });
}
void CaeXYWorkspace::plot(QStringList names) {
  if (names.empty())
    return;
  for (const auto &n : names)
    if (!curves.contains(n))
      return;
  if (host->module_tabs_->currentIndex() != 12)
    host->module_tabs_->setCurrentIndex(11);
  if (host->module_tabs_->currentIndex() != 11 &&
      host->module_tabs_->currentIndex() != 12)
    return;
  plots.current = std::move(names);
  renderPlots();
}
QStringList CaeXYWorkspace::selected() const {
  QStringList result;
  if (manager)
    for (auto item : list->selectedItems())
      result << item->text();
  return result;
}
void CaeXYWorkspace::sync(QStringList select) {
  host->refresh_results_navigation();
  plotMenu->clear();
  plotMenu->setEnabled(!curves.empty());
  if (manager)
    list->clear();
  for (auto it = curves.cbegin(); it != curves.cend(); ++it) {
    auto name = it.key();
    auto action = plotMenu->addAction(QString(name).replace("&", "&&"));
    action->setData(name);
    connect(action, &QAction::triggered, this, [this, name] { plot({name}); });
    if (manager) {
      auto item = new QListWidgetItem(name, list);
      item->setToolTip(QString("%1 · %2 / %3 · %4 点")
                           .arg(name, it->yLabel, it->xLabel)
                           .arg(it->points.size()));
      item->setSelected(select.contains(name));
    }
  }
  plots.prune(curves);
  renderPlots();
}
void CaeXYWorkspace::manage(QString focus) {
  if (host->module_tabs_->currentIndex() != 12)
    host->module_tabs_->setCurrentIndex(11);
  if (host->module_tabs_->currentIndex() != 11 &&
      host->module_tabs_->currentIndex() != 12)
    return;
  if (!manager) {
    auto d = new QDialog(host, Qt::Tool);
    manager = d;
    d->setObjectName("xyManager");
    d->setWindowTitle("XY 数据管理器");
    auto body = new QVBoxLayout(d);
    body->addWidget(new QLabel("XY 数据管理器   ·   当前会话"));
    auto area = new QHBoxLayout;
    body->addLayout(area);
    list = new QListWidget;
    list->setObjectName("xyList");
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list->setMinimumWidth(176);
    area->addWidget(list);
    auto buttons = new QVBoxLayout;
    area->addLayout(buttons);
    auto button = [&](QString text, QString id, auto fn) {
      auto b = new QPushButton(text);
      b->setObjectName(id);
      b->setAutoDefault(false);
      buttons->addWidget(b);
      connect(b, &QPushButton::clicked, d, fn);
      return b;
    };
    auto show = button("绘制", "xyPlot", [this] { plot(selected()); });
    auto modify =
        button("编辑…", "xyEdit", [this] { edit(selected().value(0)); });
    auto copy = button("复制…", "xyCopy",
                       [this] { duplicate(selected().value(0), false); });
    auto rename = button("重命名…", "xyRename",
                         [this] { duplicate(selected().value(0), true); });
    auto del = button("删除…", "xyDelete", [this] { remove(selected()); });
    buttons->addStretch();
    button("关闭", "xyClose", [d] { d->hide(); });
    auto detail = new QLabel;
    detail->setTextFormat(Qt::PlainText);
    detail->setWordWrap(true);
    body->addWidget(detail);
    auto update = [=] {
      auto keys = selected();
      for (auto b : {modify, copy, rename})
        b->setEnabled(keys.size() == 1);
      for (auto b : {show, del})
        b->setEnabled(!keys.empty());
      if (keys.size() == 1)
        detail->setText(list->selectedItems().first()->toolTip());
      else
        detail->setText(curves.isEmpty()
                            ? "请先在材料表中右键创建 XY 数据"
                            : QString("已选择 %1 条曲线").arg(keys.size()));
    };
    connect(list, &QListWidget::itemSelectionChanged, d, update);
    connect(list, &QListWidget::itemDoubleClicked, d,
            [this](QListWidgetItem *i) { plot({i->text()}); });
    sync(focus.isEmpty() ? plots.current : QStringList{focus});
    update();
    d->resize(316, 300);
    d->move(host->mapToGlobal(QPoint(16, 127)));
  } else if (!focus.isEmpty() || !plots.current.empty()) {
    const auto selection = focus.isEmpty() ? plots.current : QStringList{focus};
    for (int i = 0; i < list->count(); ++i)
      list->item(i)->setSelected(selection.contains(list->item(i)->text()));
  }
  manager->show();
  manager->raise();
}
void CaeXYWorkspace::edit(QString name) {
  if (!curves.contains(name))
    return;
  auto d = popup(manager, "编辑 XY 数据 · " + name);
  auto form = static_cast<QFormLayout *>(d->layout());
  auto table = new MaterialDataTable(2, nullptr);
  table->setObjectName("xyEditTable");
  auto s = curves.value(name);
  table->setHorizontalHeaderLabels({"X · " + s.xLabel, "Y · " + s.yLabel});
  table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  table->setRowCount(s.points.size());
  for (int i = 0; i < s.points.size(); ++i) {
    table->setItem(i, 0,
                   new QTableWidgetItem(formatMaterialNumber(s.points[i].x())));
    table->setItem(i, 1,
                   new QTableWidgetItem(formatMaterialNumber(s.points[i].y())));
  }
  form->addRow(table);
  finish(d, "xyEdit", [=]() -> QString {
    auto data = s;
    auto why = data.read(table->rowCount(), 0, 1,
                         [=](int r, int c) { return value(table, r, c); });
    if (!why.isEmpty())
      return why;
    curves.insert(name, data);
    sync({name});
    return {};
  });
}
void CaeXYWorkspace::duplicate(QString name, bool rename) {
  if (!curves.contains(name))
    return;
  auto d = popup(manager, rename ? "重命名 XY 数据" : "复制 XY 数据");
  auto form = static_cast<QFormLayout *>(d->layout());
  auto text = new QLineEdit(rename ? name : nextName());
  text->setObjectName("xyNewName");
  text->selectAll();
  form->addRow("新名称", text);
  finish(d, "xyName", [=]() -> QString {
    auto key = text->text().trimmed();
    if (rename && key == name)
      return {};
    auto why = checkName(key, curves);
    if (!why.isEmpty())
      return why;
    curves.insert(key, curves.value(name));
    if (rename) {
      curves.remove(name);
      plots.rename(name, key);
    }
    sync({key});
    return {};
  });
}
void CaeXYWorkspace::remove(QStringList names) {
  if (names.empty())
    return;
  auto d = popup(manager, "删除 XY 数据");
  auto note = new QLabel("从当前会话中删除以下数据？\n" + names.join("\n"));
  note->setTextFormat(Qt::PlainText);
  static_cast<QFormLayout *>(d->layout())->addRow(note);
  finish(d, "xyDelete", [=]() -> QString {
    for (auto name : names)
      curves.remove(name);
    sync({});
    return {};
  });
}
} // namespace gmp
#endif
