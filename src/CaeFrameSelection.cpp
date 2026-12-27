#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeViewports.h"
#include "gmp/ResultViewport.h"

namespace gmp {
namespace {
using history::ActiveFrames;
constexpr int DatabaseItem = QTreeWidgetItem::UserType + 600;
constexpr int StepItem = DatabaseItem + 1;
constexpr int FrameItem = StepItem + 1;
QString database(VtkViewer *v) {
  return QFileInfo(v->current_file()).canonicalFilePath();
}
QString frameLabel(const ActiveFrames &data, const ActiveFrames::Step &s,
                   int raw) {
  return QString("帧 %1    %2")
      .arg(raw - s.range.first + s.range.offset)
      .arg(data.error.isEmpty() ? data.label(s, raw) : QString());
}
QIcon statusIcon(QColor color, bool partial = false, bool cross = false) {
  QPixmap pix(32, 32);
  pix.fill(partial ? QColor("#dedede") : QColor(Qt::transparent));
  QPainter p(&pix);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(QPen(color, 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  if (cross) {
    p.drawLine(6, 6, 26, 26);
    p.drawLine(6, 26, 26, 6);
  } else
    p.drawPolyline(QPolygon{{5, 17}, {13, 24}, {27, 7}});
  p.end();
  pix.setDevicePixelRatio(2);
  return QIcon(pix);
}
// Process every visible row crossed by the pointer exactly once per gesture.
class FrameList final : public QTreeWidget {
  QTreeWidgetItem *last = nullptr;
  QSet<QTreeWidgetItem *> visited;

public:
  std::function<void(QTreeWidgetItem *)> toggle;
  void invert(QTreeWidgetItem *row) {
    if (!visited.contains(row)) {
      visited.insert(row);
      toggle(row);
    }
    last = row;
  }
  void mousePressEvent(QMouseEvent *e) override {
    last = nullptr;
    visited.clear();
    auto item = itemAt(e->pos());
    if (item && e->button() == Qt::LeftButton && columnAt(e->pos().x()) != 3 &&
        e->pos().x() >= visualItemRect(item).left()) {
      setFocus();
      invert(item);
      return;
    }
    QTreeWidget::mousePressEvent(e);
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    if (!last || !(e->buttons() & Qt::LeftButton))
      return QTreeWidget::mouseMoveEvent(e);
    auto item = itemAt(e->pos());
    if (!item)
      return;
    bool down = visualItemRect(item).top() > visualItemRect(last).top();
    while (item != last) {
      auto next = down ? itemBelow(last) : itemAbove(last);
      if (!next)
        break;
      invert(next);
    }
  }
  void mouseReleaseEvent(QMouseEvent *e) override {
    if (!last)
      return QTreeWidget::mouseReleaseEvent(e);
    last = nullptr;
    visited.clear();
  }
};
} // namespace

ActiveFrames CaeViewports::selection() const {
  auto v = w->viewer_;
  auto it = filters.constFind(database(v));
  if (it != filters.cend() && it->samples == v->time_steps_)
    return it.value();
  auto job = lookup(w->active_model_name_, v->current_file());
  return {job.params.value("step_times").toByteArray(), v->time_steps_};
}

void CaeViewports::restoreFrames(VtkViewer *v) {
  auto it = filters.constFind(database(v));
  bool applied = it != filters.cend() && it->samples == v->time_steps_;
  ActiveFrames initial;
  if (!applied) {
    auto model = w->active_model_name_;
    for (const auto &peer : std::as_const(peers))
      if (peer.viewer == v)
        model = peer.model;
    auto job = lookup(model, v->current_file());
    initial = {job.params.value("step_times").toByteArray(), v->time_steps_};
  }
  const auto &data = applied ? it.value() : initial;
  ResultViewport::FrameAxis axis;
  bool indexed = false;
  for (const auto &s : data.steps)
    if (s.domain.kind == history::FrameDomain::Time &&
        !s.domain.coordinates.empty())
      indexed = true;
  if (data.annotated) {
    axis.describe = [steps = data.steps](int raw) {
      using Domain = history::FrameDomain;
      for (const auto &s : steps) {
        if (!s.active(raw))
          continue;
        int i = raw - s.range.first;
        auto &domain = s.domain;
        QJsonObject info{{"step", s.range.name},
                         {"local_frame", i + s.range.offset},
                         {"base_state", domain.isBase(i)}};
        switch (domain.kind) {
        case Domain::Modal:
        case Domain::Frequency:
          info["domain"] = domain.kind == Domain::Modal ? "modal" : "frequency";
          if (!domain.isBase(i)) {
            info["frequency_hz"] = s.coordinate(raw);
            if (domain.kind == Domain::Modal)
              info["mode"] = domain.secondary.at(i);
          }
          break;
        case Domain::Arc:
          info["domain"] = "arc";
          info["arc_length"] = s.coordinate(raw);
          info["load_factor"] = domain.secondary.at(i);
          break;
        case Domain::Time:
          info["domain"] = "time";
          if (!domain.coordinates.empty()) {
            double dt = s.originalPeriod > 0 ? domain.coordinates.at(i) /
                                                   s.originalPeriod * s.period
                                             : 0.;
            info["step_time"] = dt;
            info["total_time"] = s.start + dt;
          }
          break;
        }
        return info;
      }
      return QJsonObject{};
    };
  }
  if (data.hasNonTime() || !data.error.isEmpty()) {
    // Mixed step types cannot share a physical abscissa. In that case use
    // the original frame number, never the synthetic file time as seconds.
    axis.title = "Frame";
    const ActiveFrames::Step *only = nullptr;
    int count = 0;
    for (const auto &s : data.steps)
      if (s.count()) {
        only = &s;
        ++count;
      }
    bool single = count == 1 && data.error.isEmpty() &&
                  !(only->domain.base && only->enabled.testBit(0));
    if (single) {
      switch (only->domain.kind) {
      case history::FrameDomain::Modal:
        axis.title = "Mode";
        break;
      case history::FrameDomain::Frequency:
        axis.title = "Frequency (Hz)";
        break;
      case history::FrameDomain::Arc:
        axis.title = "Arc length";
        break;
      case history::FrameDomain::Time:
        break;
      }
    }
    axis.labels.resize(data.samples.size());
    axis.values.resize(data.samples.size());
    for (const auto &s : data.steps)
      for (int raw = s.range.first; raw <= s.range.last; ++raw) {
        axis.labels[raw] = data.error.isEmpty() ? data.label(s, raw)
                                                : QString("帧 %1").arg(raw);
        axis.values[raw] = raw;
        if (single && &s == only)
          axis.values[raw] = s.domain.kind == history::FrameDomain::Modal
                                 ? s.domain.secondary[raw - s.range.first]
                                 : s.coordinate(raw);
      }
  }
  v->result_viewport_->set_frame_axis(std::move(axis));
  if (!applied && !indexed) {
    if (!v->time_steps_.empty()) {
      auto current = v->current_time_step_index();
      if (current >= 0 && current < int(v->time_steps_.size()))
        v->time_label_->setText(
            v->result_viewport_->frame_label(current, v->time_steps_[current]));
    }
    return;
  }
  if (!data.project(v->active_frames_, v->active_times_))
    return;
  QScopedValueRollback<bool> guard(seeking, true);
  int current = v->current_time_step_index();
  int pos = v->frame_position(current);
  v->time_label_->setText(v->result_viewport_->frame_label(
      v->frame_at(pos), v->active_times_[pos]));
  if (v->frame_at(pos) != current)
    v->set_time_step_index(v->frame_at(pos));
  else if (v->result_history_enabled_) {
    v->update_plot_view();
    emit v->result_data_changed();
  }
  emit v->active_frames_changed();
}

bool CaeViewports::applyFrames(const ActiveFrames &data) {
  auto v = w->viewer_;
  QString key = database(v);
  std::vector<int> ids;
  std::vector<double> times;
  if (key.isEmpty() || data.samples != v->time_steps_ ||
      !data.project(ids, times))
    return false;
  filters.insert(key, data);
  restoreFrames(v);
  for (auto &p : peers)
    if (database(p.viewer) == key)
      restoreFrames(p.viewer);
  w->update_command_availability();
  // Update in place so a context-menu operation preserves expansion,
  // scrollbar position and the multi-selection for the reverse action.
  appendFrames(w->results_navigation_tree_);
  refresh();
  if (selectorDialog)
    selectorDialog->close();
  rebuildMovie();
  return true;
}

void CaeViewports::appendFrames(QTreeWidget *tree) {
  auto v = w->viewer_;
  if (v->mode_ != VtkViewer::DataMode::Exodus || v->time_steps_.empty())
    return;
  const auto data = selection();
  const QSignalBlocker guard(tree);
  auto root = tree->topLevelItem(tree->topLevelItemCount() - 1);
  if (!root || root->type() != DatabaseItem) {
    root = new QTreeWidgetItem(
        tree,
        QStringList{"分析步 · " + QFileInfo(v->current_file()).fileName()},
        DatabaseItem);
    root->setData(0, Qt::UserRole + 99, database(v));
    root->setExpanded(true);
  }
  const auto cross = statusIcon(QColor("#c62828"), false, true);
  for (int k = 0; k < data.steps.size(); ++k) {
    const auto &s = data.steps.at(k);
    auto step = root->child(k);
    if (!step)
      step = new QTreeWidgetItem(root, QStringList{s.range.name}, StepItem);
    step->setIcon(0, s.count() ? QIcon() : cross);
    for (int i = s.range.first; i <= s.range.last; ++i) {
      auto frame = step->child(i - s.range.first);
      if (!frame)
        frame = new QTreeWidgetItem(step, FrameItem);
      frame->setText(0, frameLabel(data, s, i));
      frame->setIcon(0, s.active(i) ? QIcon() : cross);
    }
  }
}

bool CaeViewports::frameMenu(QMenu *menu, QTreeWidgetItem *item) {
  if (item->type() != FrameItem && item->type() != StepItem)
    return false;
  bool frame = item->type() == FrameItem;
  auto root = frame ? item->parent()->parent() : item->parent();
  auto key = root->data(0, Qt::UserRole + 99).toString();
  QList<QPair<int, int>> rows;
  auto selected = item->isSelected() ? item->treeWidget()->selectedItems()
                                     : QList<QTreeWidgetItem *>{item};
  for (auto row : selected) {
    if (row->type() != item->type())
      continue;
    auto step = frame ? row->parent() : row;
    rows.append(
        {root->indexOfChild(step), frame ? step->indexOfChild(row) : -1});
  }
  for (bool on : {true, false}) {
    auto a = menu->addAction(on ? (frame ? "激活" : "全部激活")
                                : (frame ? "停用" : "全部停用"));
    a->setObjectName(on ? "activateResultFrames" : "deactivateResultFrames");
    connect(a, &QAction::triggered, this, [this, key, rows, on] {
      if (database(w->viewer_) != key)
        return;
      auto data = selection();
      for (auto [k, i] : rows) {
        if (k < 0 || k >= data.steps.size() ||
            i >= data.steps[k].enabled.size())
          return;
        if (i < 0)
          data.steps[k].enabled.fill(on);
        else
          data.steps[k].enabled.setBit(i, on);
      }
      if (!applyFrames(data))
        w->statusBar()->showMessage("请至少保留一个活动帧。", 4000);
      else if (activeDialog)
        activeDialog->close();
    });
  }
  return true;
}

void CaeViewports::editFrames() {
  auto v = w->viewer_;
  if (v->mode_ != VtkViewer::DataMode::Exodus || v->time_steps_.empty()) {
    w->statusBar()->showMessage("请先打开包含帧的场结果。", 4000);
    return;
  }
  if (activeDialog && activeDialog->isVisible()) {
    activeDialog->raise();
    return;
  }
  auto draft = std::make_shared<ActiveFrames>(selection());
  auto d = new QDialog(w, Qt::Tool);
  activeDialog = d;
  d->setObjectName("activeFrames");
  d->setWindowTitle("活动步 / 帧");
  d->setAttribute(Qt::WA_DeleteOnClose);
  connect(v, &VtkViewer::viewportSourceChanging, d, &QDialog::close);
  connect(v, &VtkViewer::time_steps_changed, d, &QDialog::close);
  connect(w, &MainWindow::modelAboutToChange, d, &QDialog::close);
  connect(w->module_tabs_, &QTabBar::currentChanged, d, &QDialog::close);
  auto layout = new QVBoxLayout(d);
  auto aids = new QGroupBox("选择辅助");
  layout->addWidget(aids);
  auto grid = new QGridLayout(aids);
  auto from = new QComboBox;
  from->setObjectName("activeFrom");
  from->addItems({"所有分析步", "当前选择"});
  auto by = new QComboBox;
  by->setObjectName("activeBy");
  by->addItem("帧号", ActiveFrames::FrameNumber);
  bool spectral = false, base = false, timed = false;
  for (const auto &s : std::as_const(draft->steps)) {
    timed |= s.domain.kind == history::FrameDomain::Time;
    spectral |= s.domain.spectral();
    base |= s.domain.base;
  }
  if (timed && draft->error.isEmpty())
    by->addItem("时间", ActiveFrames::TimeValue);
  if (spectral)
    by->addItem("频率", ActiveFrames::FrequencyValue);
  if (!draft->error.isEmpty())
    layout->addWidget(new QLabel(draft->error + "，仅显示原始帧号。"));
  grid->addWidget(new QLabel("选择范围"), 0, 0);
  grid->addWidget(from, 0, 1);
  grid->addWidget(new QLabel("选择依据"), 0, 2);
  grid->addWidget(by, 0, 3);
  grid->addWidget(new QLabel("全局范围"), 2, 0);
  QList<QLineEdit *> bounds;
  for (QString label : {"下限", "上限", "增量"}) {
    int col = bounds.size() + 1;
    auto e = new QLineEdit;
    e->setObjectName(QString("activeRange%1").arg(col));
    grid->addWidget(new QLabel(label), 1, col);
    grid->addWidget(e, 2, col);
    bounds << e;
  }
  auto defaults = [=](int) {
    double lo = std::numeric_limits<double>::infinity(), hi = -lo;
    for (const auto &s : std::as_const(draft->steps))
      for (int raw = s.range.first; raw <= s.range.last; ++raw) {
        auto x = draft->value(s, raw, by->currentData().toInt());
        if (x) {
          lo = std::min(lo, *x);
          hi = std::max(hi, *x);
        }
      }
    bounds[0]->setText(std::isfinite(lo) ? QString::number(lo, 'g', 15)
                                         : QString());
    bounds[1]->setText(std::isfinite(hi) ? QString::number(hi, 'g', 15)
                                         : QString());
    bounds[2]->setText("1");
  };
  defaults(0);
  connect(by, &QComboBox::currentIndexChanged, d, defaults);
  auto duplicates = new QCheckBox("取消选择重复的首帧");
  duplicates->setObjectName("activeDuplicates");
  grid->addWidget(duplicates, 3, 0, 1, 3);
  auto bases = new QCheckBox("取消选择基态帧", aids);
  bases->setObjectName("activeBases");
  grid->addWidget(bases, 4, 0, 1, 3);
  bases->setVisible(base);
  auto update = new QPushButton("更新选择");
  update->setObjectName("activeUpdate");
  grid->addWidget(update, 3, 3);
  auto tree = new FrameList;
  tree->setObjectName("activeList");
  tree->setHeaderLabels({"分析步名称", "描述", "时间", "周期"});
  tree->setSelectionMode(QAbstractItemView::NoSelection);
  tree->setExpandsOnDoubleClick(false);
  tree->header()->setStretchLastSection(false);
  tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
  tree->setColumnWidth(0, 175);
  tree->setColumnWidth(2, spectral || draft->hasNonTime() ? 164 : 78);
  tree->setColumnWidth(3, 90);
  layout->addWidget(tree);
  auto state = new QLabel;
  state->setObjectName("activeState");
  layout->addWidget(state);
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Apply | QDialogButtonBox::Close);
  layout->addWidget(buttons);
  auto apply = buttons->button(QDialogButtonBox::Apply);
  apply->setText("应用");
  apply->setObjectName("activeApply");
  buttons->button(QDialogButtonBox::Close)->setText("关闭");
  buttons->button(QDialogButtonBox::Close)->setObjectName("activeClose");
  connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::close);
  auto yes = statusIcon(QColor("#15833f"));
  auto some = statusIcon(QColor("#555555"), true);
  auto paint = [=] {
    for (int k = 0; k < draft->steps.size(); ++k) {
      const auto &s = draft->steps.at(k);
      auto step = tree->topLevelItem(k);
      step->setIcon(0, !s.count()                      ? QIcon()
                       : s.count() == s.enabled.size() ? yes
                                                       : some);
      step->setText(2, !draft->error.isEmpty() ? "-"
                       : s.domain.kind == history::FrameDomain::Time
                           ? QString::number(s.start, 'g', 10)
                           : s.domain.typeName());
      auto e = static_cast<QLineEdit *>(tree->itemWidget(step, 3));
      if (!e->hasFocus())
        e->setText(s.periodLabel());
      for (int i = 0; i < step->childCount(); ++i) {
        auto child = step->child(i);
        child->setIcon(0, s.enabled.testBit(i) ? yes : QIcon());
        int raw = i + s.range.first;
        child->setText(2, !draft->error.isEmpty() ? "-"
                          : s.domain.kind == history::FrameDomain::Time &&
                                  !s.domain.isBase(i)
                              ? QString::number(draft->time(s, raw), 'g', 10)
                              : draft->label(s, raw));
      }
    }
    std::vector<int> ids;
    std::vector<double> times;
    bool valid = draft->project(ids, times);
    state->setText(valid ? QString("已选 %1 / %2 帧")
                               .arg(ids.size())
                               .arg(draft->samples.size())
                         : "请至少选择一帧，并检查周期。");
    apply->setEnabled(valid);
  };
  for (int k = 0; k < draft->steps.size(); ++k) {
    const auto &s = draft->steps.at(k);
    auto step =
        new QTreeWidgetItem(tree, QStringList{s.range.name, s.description});
    for (int i = 0; i < s.enabled.size(); ++i)
      new QTreeWidgetItem(
          step, QStringList{QString("帧 %1").arg(i + s.range.offset)});
    auto e = new QLineEdit;
    e->setObjectName(QString("activePeriod%1").arg(k));
    e->setReadOnly(!s.editable());
    e->setFrame(false);
    e->setMinimumHeight(22);
    step->setSizeHint(0, QSize(0, 26));
    tree->setItemWidget(step, 3, e);
    connect(e, &QLineEdit::editingFinished, d, [=] {
      if (e->isReadOnly())
        return;
      bool ok = draft->period(k, e->text().toDouble());
      e->setText(QString::number(draft->steps.at(k).period, 'g', 15));
      paint();
      if (!ok)
        state->setText("周期必须是有效的正数，已恢复原值。");
    });
  }
  tree->toggle = [=](QTreeWidgetItem *row) {
    auto parent = row->parent();
    auto &s = draft->steps[tree->indexOfTopLevelItem(parent ? parent : row)];
    if (parent)
      s.enabled.toggleBit(parent->indexOfChild(row));
    else
      s.enabled.fill(s.count() != s.enabled.size());
    paint();
  };
  tree->setContextMenuPolicy(Qt::ActionsContextMenu);
  auto action = [=](QString text, QString name, auto handler) {
    auto a = new QAction(text, tree);
    tree->addAction(a);
    a->setObjectName(name);
    connect(a, &QAction::triggered, d, handler);
  };
  action("全部展开", "activeExpand", [=] { tree->expandAll(); });
  action("全部折叠", "activeCollapse", [=] { tree->collapseAll(); });
  for (bool on : {true, false})
    action(on ? "全部选择" : "取消全部选择", on ? "activeAll" : "activeNone",
           [=] {
             for (auto &s : draft->steps)
               s.enabled.fill(on);
             paint();
           });
  action("重置选择", "activeReset", [=] {
    auto saved = selection();
    for (int i = 0; i < saved.steps.size(); ++i)
      draft->steps[i].enabled = saved.steps[i].enabled;
    paint();
  });
  action("重置周期", "activeResetPeriods", [=] {
    auto saved = selection();
    for (int i = 0; i < saved.steps.size(); ++i) {
      draft->steps[i].period = saved.steps[i].period;
      draft->steps[i].start = saved.steps[i].start;
    }
    paint();
  });
  connect(update, &QPushButton::clicked, d, [=] {
    bool ok[3];
    double lo = bounds[0]->text().toDouble(&ok[0]),
           hi = bounds[1]->text().toDouble(&ok[1]),
           inc = bounds[2]->text().toDouble(&ok[2]);
    if (!ok[0] || !ok[1] || !ok[2] ||
        !draft->filter(from->currentIndex(), by->currentData().toInt(), lo, hi,
                       inc)) {
      state->setText("请检查上下限和正增量，帧号必须为非负整数。");
      return;
    }
    if (bases->isChecked())
      draft->excludeBases();
    if (duplicates->isChecked())
      draft->duplicates();
    paint();
  });
  connect(apply, &QPushButton::clicked, d, [=] {
    state->setText(applyFrames(*draft) ? "已应用到显示此结果库的所有视口。"
                                       : "应用失败，请检查结果和时间范围。");
  });
  for (auto b : d->findChildren<QPushButton *>())
    b->setAutoDefault(false);
  paint();
  d->resize(draft->hasNonTime() ? 648 : 540, 526);
  // Keep the active field and its legend visible while editing the selection.
  d->move(w->mapToGlobal(QPoint(10, 84)));
  d->show();
}
} // namespace gmp
#endif
