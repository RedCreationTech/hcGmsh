#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeViewports.h"

namespace gmp {
void CaeViewports::closeOdbDialog(std::function<void(QString)> detach) {
  auto dialog = new QDialog(w);
  dialog->setObjectName("closeOdbDialog");
  dialog->setWindowTitle(tr("关闭输出数据库"));
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  auto layout = new QVBoxLayout(dialog);
  auto list = new QTreeWidget;
  list->setObjectName("openOutputDatabases");
  list->setRootIsDecorated(false);
  list->setSelectionMode(QAbstractItemView::SingleSelection);
  list->setHeaderLabels({tr("输出数据库"), tr("上次更新"), tr("引用视口")});
  list->setColumnWidth(0, 250);
  list->setColumnWidth(1, 175);
  layout->addWidget(list);
  auto path = new QLabel;
  path->setTextFormat(Qt::PlainText);
  path->setWordWrap(true);
  path->setTextInteractionFlags(Qt::TextSelectableByMouse);
  layout->addWidget(path);
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  auto ok = buttons->button(QDialogButtonBox::Ok);
  ok->setText(tr("确定"));
  ok->setObjectName("closeOdbOk");
  ok->setEnabled(false);
  auto cancel = buttons->button(QDialogButtonBox::Cancel);
  cancel->setText(tr("取消"));
  cancel->setObjectName("closeOdbCancel");
  auto references = [this](QString file) {
    QStringList names;
    for (int id : positions.keys()) {
      auto view = id == slot ? w->viewer_ : peers.value(id).viewer;
      if (view && view->current_file() == file)
        names << QString("视口 %1").arg(id + 1);
    }
    return names.join("、");
  };
  connect(list, &QTreeWidget::itemSelectionChanged, dialog, [=] {
    auto row = list->selectedItems().value(0);
    ok->setEnabled(row);
    path->setText(row ? row->toolTip(0) : QString());
  });
  for (auto it = odbFiles.cbegin(); it != odbFiles.cend(); ++it) {
    const auto &p = it.value()->params;
    auto row = new QTreeWidgetItem(
        list,
        QStringList{
            p.value("display_name").toString(),
            p.value("modified").toDateTime().toString("yyyy-MM-dd HH:mm:ss"),
            references(it.key())});
    row->setToolTip(0, p.value("odb").toString());
    row->setData(0, Qt::UserRole, it.key());
    if (it.key() == w->viewer_->current_file())
      list->setCurrentItem(row);
  }
  list->sortItems(0, Qt::AscendingOrder);
  if (!list->currentItem() && list->topLevelItemCount())
    list->setCurrentItem(list->topLevelItem(0));
  connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
  connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
    auto row = list->selectedItems().value(0);
    if (!row)
      return;
    const QString file = row->data(0, Qt::UserRole).toString();
    if (!odbFiles.contains(file) || references(file) != row->text(2) || busy) {
      dialog->reject();
      w->statusBar()->showMessage("视口已变更，请重新选择要关闭的输出数据库",
                                  4500);
      return;
    }
    const auto name = row->text(0);
    const auto canonical = QFileInfo(file).canonicalFilePath();
    const bool current = w->viewer_->current_file() == file;
    if (!row->text(2).isEmpty())
      endMovie();
    detach(file);
    {
      QScopedValueRollback<bool> guard(busy, true);
      // A session XY plot is independent of the field behind it.
      QScopedValueRollback<bool> preservePlots(w->cae_xy_->exchanging, true);
      for (const auto &p : std::as_const(peers))
        if (p.viewer->current_file() == file)
          p.viewer->clear_stage_data();
      if (current) {
        w->viewer_->clear_stage_data();
        emit w->viewer_->time_steps_changed();
      }
    }
    filters.remove(canonical);
    w->cae_xy_->sessionFrames.remove(file);
    w->cae_xy_->displayFrames.remove(file);
    for (auto &model : w->inactive_models_)
      if (model.viewer_settings.value("current_file") == file)
        model.viewer_settings.remove("current_file");
    // Drop the last owner of the conversion directory only after all VTK
    // readers, including those on minimized views, have released the file.
    odbFiles.remove(file);
    refresh();
    dialog->accept();
    w->statusBar()->showMessage("已关闭输出数据库 · " + name, 4000);
  });
  dialog->resize(660, 285);
  dialog->open();
}
} // namespace gmp
#endif
