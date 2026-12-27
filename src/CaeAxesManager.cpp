#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeViewports.h"

namespace gmp {
namespace {
constexpr int AxesBranch = QTreeWidgetItem::UserType + 651;
constexpr int AxesItem = AxesBranch + 1;
constexpr int SourceRole = Qt::UserRole + 601, LocalRole = SourceRole + 1;
QString motionName(SessionFrame::Motion motion) {
  switch (motion) {
  case SessionFrame::Fixed:
    return "固定";
  case SessionFrame::Three:
    return "跟随三个节点";
  case SessionFrame::Circle:
    return "跟随圆弧上的三个节点";
  case SessionFrame::Single:
    return "跟随单个节点";
  }
  return {};
}
QStringList selectionNames(QTreeWidget *tree) {
  QStringList names;
  for (auto row : tree->selectedItems())
    names << row->text(0);
  return names;
}
} // namespace

void CaeViewports::appendAxes(QTreeWidget *tree) {
  auto v = w->viewer_;
  if (!w->cae_xy_ || !v)
    return;
  const auto source = v->current_file();
  const auto db = odbFiles.value(source);
  if (!db || v->mode_ != VtkViewer::DataMode::Exodus)
    return;
  if (!displays[v].highlight.isEmpty()) {
    displays[v].highlight.clear();
    renderAxes(v);
  }
  auto root = new QTreeWidgetItem(
      tree, QStringList{db->params["display_name"].toString(), "只读"},
      AxesBranch);
  root->setToolTip(0, db->params["odb"].toString());
  root->setData(0, SourceRole, source);
  for (bool local : {false, true}) {
    const auto entries =
        local ? w->cae_xy_->sessionFrames.value(source) : db->datums;
    auto folder =
        new QTreeWidgetItem(root,
                            QStringList{local ? "会话坐标系" : "ODB 坐标系",
                                        QString::number(entries.size())},
                            AxesBranch);
    folder->setData(0, SourceRole, source);
    folder->setData(0, LocalRole, local);
    for (auto it = entries.cbegin(); it != entries.cend(); ++it) {
      auto row = new QTreeWidgetItem(
          folder, QStringList{it.key(), motionName(it->motion)}, AxesItem);
      row->setData(0, SourceRole, source);
      row->setData(0, LocalRole, local);
      row->setToolTip(0, it.key() + " · " + it->typeName() + "坐标系 · " +
                             motionName(it->motion));
    }
    folder->setExpanded(true);
  }
  root->setExpanded(true);
}
void CaeViewports::highlightAxes() {
  auto v = w->viewer_;
  if (w->teardown_ || !v || !odbFiles.contains(v->current_file()))
    return;
  QSet<QString> next;
  if (w->navigation_tabs_->currentIndex() == 1)
    for (auto row : w->results_navigation_tree_->selectedItems())
      if (row->type() == AxesItem &&
          row->data(0, SourceRole) == v->current_file())
        next.insert(row->text(0));
  if (displays[v].highlight == next)
    return;
  displays[v].highlight = next;
  renderAxes(v);
}
bool CaeViewports::axesMenu(QMenu *menu, QTreeWidgetItem *item) {
  if (item->type() != AxesBranch && item->type() != AxesItem)
    return false;
  const QString source = item->data(0, SourceRole).toString();
  const auto local = item->data(0, LocalRole).toBool();
  const QString name = item->type() == AxesItem ? item->text(0) : QString();
  auto add = [=](QString text, QString id, std::function<void()> fn) {
    auto a = menu->addAction(text);
    a->setObjectName(id);
    connect(a, &QAction::triggered, this, [=] {
      if (w->viewer_->current_file() == source && odbFiles.contains(source))
        fn();
    });
  };
  if (!name.isEmpty()) {
    QSet<QString> selected{name};
    bool editable = local;
    for (auto row : item->treeWidget()->selectedItems())
      if (row->type() == AxesItem && row->data(0, SourceRole) == source) {
        selected.insert(row->text(0));
        editable &= row->data(0, LocalRole).toBool();
      }
    auto op = [=](QString text, QString id, auto change) {
      add(text, id, [=] {
        auto v = w->viewer_;
        QSignalBlocker guard(w->results_navigation_tree_);
        w->results_navigation_tree_->clearSelection();
        auto &state = displays[v];
        state.highlight.clear();
        change(state.shown, selected);
        renderAxes(v);
      });
    };
    op("替换", "axesReplace", [](auto &a, const auto &b) { a = b; });
    op("添加", "axesAdd", [](auto &a, const auto &b) { a.unite(b); });
    op("移除", "axesRemove", [](auto &a, const auto &b) { a.subtract(b); });
    op("交集", "axesIntersect", [](auto &a, const auto &b) { a.intersect(b); });
    op("异或", "axesEither",
       [](auto &a, const auto &b) { a = (a - b) | (b - a); });
    menu->addSeparator();
    if (editable) {
      if (selected.size() == 1)
        add("重命名…", "axesRename", [=] { editAxes({name}, true); });
      add("删除…", "axesDelete", [=] { editAxes(selected.values(), false); });
    }
  } else if (local)
    add("创建…", "axesCreate", [this] { createCoordinateSystem(); });
  add("坐标系管理器…", "axesManage", [=] { manageAxes(!local, name); });
  return true;
}
void CaeViewports::populateManager(QString focus) {
  if (!axesManager)
    return;
  const auto source = w->viewer_->current_file();
  const auto db = odbFiles.value(source);
  if (!db || axesManager->property("source") != source)
    return;
  auto tree = axesManager->findChild<QTreeWidget *>("axesList");
  bool local = axesManager->findChild<QRadioButton *>("axesLocal")->isChecked();
  tree->clear();
  const auto entries =
      local ? w->cae_xy_->sessionFrames.value(source) : db->datums;
  for (auto it = entries.cbegin(); it != entries.cend(); ++it) {
    auto row = new QTreeWidgetItem(
        tree, QStringList{it.key(), it->typeName(), motionName(it->motion)});
    if (it.key() == focus)
      tree->setCurrentItem(row);
  }
  if (!tree->currentItem() && tree->topLevelItemCount())
    tree->setCurrentItem(tree->topLevelItem(0));
}
void CaeViewports::manageAxes(bool database, QString focus) {
  auto v = w->viewer_;
  const auto source = v->current_file();
  auto db = odbFiles.value(source);
  if (!db || movieActive || w->cae_xy_->plotting()) {
    w->statusBar()->showMessage("请先打开输出数据库并显示静态模型。", 4500);
    return;
  }
  if (axesManager && axesManager->property("source") == source) {
    axesManager
        ->findChild<QRadioButton *>(database ? "axesDatabase" : "axesLocal")
        ->setChecked(true);
    populateManager(focus);
    axesManager->raise();
    return;
  }
  auto d = new QDialog(w, Qt::Tool);
  axesManager = d;
  d->setProperty("source", source);
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setObjectName("coordinateManager");
  d->setWindowTitle("坐标系管理器");
  auto layout = new QVBoxLayout(d);
  auto heading =
      new QLabel("输出数据库    " + db->params["display_name"].toString());
  heading->setTextFormat(Qt::PlainText);
  heading->setWordWrap(true);
  layout->addWidget(heading);
  auto options = new QHBoxLayout;
  layout->addLayout(options);
  auto local = new QRadioButton("当前会话");
  auto stored = new QRadioButton("当前 ODB");
  local->setObjectName("axesLocal");
  stored->setObjectName("axesDatabase");
  options->addWidget(local);
  options->addWidget(stored);
  options->addStretch();
  (database ? stored : local)->setChecked(true);
  auto body = new QHBoxLayout;
  layout->addLayout(body);
  auto tree = new QTreeWidget;
  tree->setObjectName("axesList");
  tree->setHeaderLabels({"名称", "类型", "运动"});
  tree->setRootIsDecorated(false);
  tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
  tree->setColumnWidth(0, 145);
  tree->setColumnWidth(1, 65);
  body->addWidget(tree, 1);
  auto commands = new QVBoxLayout;
  body->addLayout(commands);
  auto command = [=](QString label, QString id) {
    auto button = new QPushButton(label);
    button->setObjectName(id);
    button->setAutoDefault(false);
    commands->addWidget(button);
    return button;
  };
  auto rename = command("重命名…", "managerRename");
  auto remove = command("删除…", "managerDelete");
  auto save = command("移至 ODB", "managerMove");
  save->setEnabled(false);
  save->setToolTip("当前输出数据库以只读方式打开");
  commands->addStretch();
  auto footer = new QHBoxLayout;
  layout->addLayout(footer);
  footer->addWidget(
      new QLabel("ODB 只读，当前会话的坐标系仅在本次打开期间有效。"));
  auto done = new QPushButton("关闭");
  done->setObjectName("axesClose");
  footer->addWidget(done);
  auto update = [=] {
    int n = tree->selectedItems().size();
    rename->setEnabled(local->isChecked() && n == 1);
    remove->setEnabled(local->isChecked() && n > 0);
  };
  connect(local, &QRadioButton::toggled, d, [=] {
    populateManager();
    update();
  });
  connect(tree, &QTreeWidget::itemSelectionChanged, d, update);
  connect(rename, &QPushButton::clicked, d,
          [=] { editAxes(selectionNames(tree), true); });
  connect(remove, &QPushButton::clicked, d,
          [=] { editAxes(selectionNames(tree), false); });
  connect(done, &QPushButton::clicked, d, &QDialog::accept);
  connect(v, &VtkViewer::viewportSourceChanging, d, &QDialog::reject);
  connect(w->module_tabs_, &QTabBar::currentChanged, d, &QDialog::reject);
  populateManager(focus);
  update();
  d->resize(510, 350);
  d->move(w->mapToGlobal(QPoint(10, 118)));
  d->show();
}

void CaeViewports::editAxes(QStringList names, bool rename) {
  if (axesEdit) {
    axesEdit->raise();
    return;
  }
  if (names.isEmpty() || (rename && names.size() != 1))
    return;
  auto v = w->viewer_;
  const auto source = v->current_file();
  auto db = odbFiles.value(source);
  auto repo = w->cae_xy_;
  if (!db || movieActive)
    return;
  auto d = new QDialog(w, Qt::Tool);
  axesEdit = d;
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setObjectName("axisEdit");
  d->setWindowModality(Qt::WindowModal);
  d->setWindowTitle(rename ? "重命名坐标系" : "删除坐标系");
  auto layout = new QVBoxLayout(d);
  QString message =
      rename ? "新名称" : "确认删除下列会话坐标系？\n" + names.join("\n");
  if (!rename && names.contains(repo->displayFrames.value(source).name))
    message += "\n当前结果的坐标变换将恢复为默认方向。";
  auto label = new QLabel(message);
  label->setTextFormat(Qt::PlainText);
  label->setWordWrap(true);
  layout->addWidget(label);
  auto edit = new QLineEdit(names.first());
  edit->setObjectName("axisNewName");
  layout->addWidget(edit);
  edit->setVisible(rename);
  auto warning = new QLabel;
  warning->setStyleSheet("color:#ad381b");
  warning->setObjectName("axisEditError");
  layout->addWidget(warning);
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  auto ok = buttons->button(QDialogButtonBox::Ok);
  ok->setObjectName("axisConfirm");
  ok->setText(rename ? "确定" : "删除");
  auto cancel = buttons->button(QDialogButtonBox::Cancel);
  cancel->setObjectName("axisCancel");
  cancel->setText("取消");
  (rename ? ok : cancel)->setDefault(true);
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::reject);
  connect(v, &VtkViewer::viewportSourceChanging, d, &QDialog::reject);
  connect(w->module_tabs_, &QTabBar::currentChanged, d, &QDialog::reject);
  connect(buttons, &QDialogButtonBox::accepted, d, [=] {
    if (v != w->viewer_ || v->current_file() != source || movieActive) {
      d->reject();
      return;
    }
    auto &frames = repo->sessionFrames[source];
    for (const auto &name : names)
      if (!frames.contains(name)) {
        d->reject();
        return;
      }
    const QString replacement = rename ? edit->text().trimmed() : QString();
    if (rename) {
      if (replacement == names.first()) {
        d->accept();
        return;
      }
      if (replacement.isEmpty() || replacement == "全局直角坐标系" ||
          db->datums.contains(replacement) || frames.contains(replacement)) {
        warning->setText("请填写不重复的坐标系名称");
        return;
      }
    }
    if (repo->resultDialog)
      repo->resultDialog->reject();
    if (coordinateDialog)
      coordinateDialog->reject();
    const bool active = names.contains(repo->displayFrames.value(source).name);
    for (const auto &name : names) {
      auto frame = frames.take(name);
      if (rename)
        frames.insert(replacement, frame);
    }
    if (active) {
      if (rename)
        repo->displayFrames[source].name = replacement;
      else
        repo->displayFrames.remove(source);
    }
    // All viewports sharing the same database keep their independent display
    // sets.
    for (auto view : displays.keys()) {
      if (view->current_file() != source)
        continue;
      auto &display = displays[view];
      if (active)
        display.applied = replacement;
      display.highlight.clear();
      for (const auto &name : names)
        if (display.shown.remove(name) && rename)
          display.shown.insert(replacement);
      renderAxes(view);
    }
    if (active && !rename)
      emit repo->numericFormChanged();
    w->refresh_results_navigation();
    populateManager(replacement);
    d->accept();
  });
  d->setMinimumWidth(320);
  d->show();
  if (rename) {
    edit->selectAll();
    edit->setFocus();
  } else
    cancel->setFocus();
}
} // namespace gmp
#endif
