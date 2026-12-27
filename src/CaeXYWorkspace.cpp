#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeXYWorkspace.h"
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
  xy::Axis x, y;
  QRectF area;
  QPointF map(QPointF pt) const {
    return {area.left() + area.width() * x.fraction(pt.x()),
            area.bottom() - area.height() * y.fraction(pt.y())};
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.fillRect(rect(), QColor("#ffffff"));
    if (curves.isEmpty() || width() < 225 || height() < 150)
      return;
    const auto metrics = fontMetrics();
    const int legend = width() > 520 ? qMin(width() / 4, 210) : 0;
    area = QRectF(rect().adjusted(106, 44, -36 - legend, -62));
    auto ink = QColor("#21354b");
    const QString palette[] = {"#135cb2", "#c53a20", "#007b65",
                               "#793bb1", "#a8630a", "#0d869b"};
    auto ticks = [&](xy::Axis axis, bool horizontal) {
      int n = horizontal ? qBound(1, int(area.width() / 96), 8)
                         : qBound(1, int(area.height() / 48), 8);
      n = axis.divisions(n);
      for (int i = 0; i <= n; ++i) {
        double f = n ? double(i) / n : .5;
        auto value = QString::number(axis.tick(f), 'g', 5);
        double u = area.left() + area.width() * f,
               v = area.bottom() - area.height() * f;
        p.setPen(QColor("#dfe6ef"));
        if (horizontal)
          p.drawLine(QPointF(u, area.top()), QPointF(u, area.bottom()));
        else
          p.drawLine(QPointF(area.left(), v), QPointF(area.right(), v));
        p.setPen(ink);
        if (horizontal)
          p.drawText(QRectF(u - 48, area.bottom() + 6, 96, 20), Qt::AlignCenter,
                     value);
        else
          p.drawText(QRectF(3, v - 10, area.left() - 12, 20),
                     Qt::AlignRight | Qt::AlignVCenter, value);
      }
    };
    ticks(x, true);
    ticks(y, false);
    p.drawRect(area);
    QString xLabel = curves.first().xLabel, yLabel = curves.first().yLabel;
    for (const auto &s : curves) {
      if (xLabel != s.xLabel)
        xLabel = "X";
      if (yLabel != s.yLabel)
        yLabel = "Y";
    }
    auto font = p.font();
    font.setBold(true);
    p.setFont(font);
    p.drawText(QRectF(area.left(), area.bottom() + 32, area.width(), 20),
               Qt::AlignCenter, xLabel);
    p.save();
    p.translate(14, area.center().y());
    p.rotate(-90);
    p.drawText(QRectF(-area.height() / 2, -10, area.height(), 20),
               Qt::AlignCenter, yLabel);
    p.restore();
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < curves.size(); ++i) {
      auto color = QColor(palette[i % 6]);
      p.setPen(QPen(color, 2, i % 12 < 6 ? Qt::SolidLine : Qt::DashLine));
      QPolygonF path;
      const auto &pts = curves.at(i).points;
      path.reserve(pts.size());
      for (const auto &pt : pts)
        path << map(pt);
      p.drawPolyline(path);
      if (path.size() <= 180) {
        p.setBrush(Qt::white);
        for (auto pt : path)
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
        double d = QLineF(map(pt), e->position()).length();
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
  void display(int slot, const QStringList &keys,
               const QMap<QString, xy::Series> &source) {
    curves.clear();
    names = keys;
    for (const auto &name : names) {
      const auto &s = source.constFind(name).value();
      if (curves.empty()) {
        auto first = s.points.first();
        x = {first.x(), first.x()};
        y = {first.y(), first.y()};
      }
      curves << s;
      for (auto p : s.points) {
        x.include(p.x());
        y.include(p.y());
      }
    }
    caption->setText(QString("XYPlot-%1    ").arg(slot + 1) +
                     names.join("  /  "));
    caption->setToolTip(Qt::convertFromPlainText(names.join("\n")));
    setProperty("curves", names);
    update();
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
  auto update = [this, xy](int tab) {
    bool visual = tab == 11 || tab == 12;
    xy->menuAction()->setVisible(visual);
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
void CaeXYWorkspace::renderPlots() {
  auto render = [this](QWidget *view, QWidget *plot, int side,
                       const QStringList &names) {
    if (!plot || (names.empty() && plot->isHidden()))
      return;
    static_cast<XYChart *>(plot)->display(side, names, curves);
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
