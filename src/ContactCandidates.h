#pragma once

#include "ContactHistory.h"
#include <QtWidgets>
#include <algorithm>
#include <functional>

namespace gmp {

// The dialog owns all drafts. Stable object IDs travel with the name cells,
// so filtering and sorting cannot redirect an edit to a different object.
class ContactCandidates final : public QObject {
public:
  enum Column { Name, Main, Secondary, Gap, Type, Property, Sliding, Method,
                Adjust, Suppressed, Start };
  enum Role { OriginalId = Qt::UserRole, OriginalName, OriginalParams, AbsorbedIds, Manual };
  static QStringList headers() {
    return {"名称", "主面", "从面", "间隙", "类型", "属性", "滑移",
            "离散化", "调整", "抑制", "创建步"};
  }

  ContactCandidates(QTableWidget *table, QComboBox *properties, QLineEdit *filter,
                    QCheckBox *existing, const QStringList &stepIds, const QStringList &stepNames)
      : QObject(table), grid(table), properties(properties), filter(filter),
        existing(existing), stepIds(stepIds), stepNames(stepNames) {
    grid->setSelectionMode(QAbstractItemView::ExtendedSelection);
    grid->setSelectionBehavior(QAbstractItemView::SelectItems);
    grid->setEditTriggers(QAbstractItemView::DoubleClicked |
                          QAbstractItemView::EditKeyPressed |
                          QAbstractItemView::AnyKeyPressed);
    grid->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    const int widths[] = {102, 110, 110, 74, 91, 111, 95, 107, 93, 93, 106};
    for (int i = 0; i < grid->columnCount(); ++i)
      grid->setColumnWidth(i, widths[i]);
    int stepWidth = 130;
    for (const auto &name : stepNames)
      stepWidth = qMax(stepWidth, grid->fontMetrics().horizontalAdvance(name) + 68);
    grid->setColumnWidth(Start, qMin(320, stepWidth));
    for (int i : {Main, Secondary, Suppressed, Start})
      grid->hideColumn(i);
    connect(grid->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            [this](const QItemSelection &selected, const QItemSelection &deselected) {
      auto paint = [this](const QItemSelection &selection, bool active) {
        for (const auto &index : selection.indexes()) {
          if (index.column() < Type || index.column() > Start ||
              !grid->cellWidget(index.row(), index.column()))
            continue;
          auto editor = combo(index.row(), index.column());
          editor->setProperty("selectedCell", active);
          editor->style()->unpolish(editor);
          editor->style()->polish(editor);
          editor->update();
        }
      };
      paint(deselected, false);
      paint(selected, true);
    });
    grid->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(filter, &QLineEdit::returnPressed, this, [this] { filterRows(); });
    connect(grid->horizontalHeader(), &QHeaderView::sectionClicked, this, [this](int col) {
      auto header = grid->horizontalHeader();
      auto order = header->isSortIndicatorShown() && header->sortIndicatorSection() == col
                   ? header->sortIndicatorOrder() : Qt::AscendingOrder;
      header->setSortIndicatorShown(true);
      header->setSortIndicator(col, order);
      grid->sortItems(col, order);
      filterRows();
    });
  }

  QString objectId(int i) const { return item(i, Name)->data(OriginalId).toString(); }
  QString originalName(int i) const { return item(i, Name)->data(OriginalName).toString(); }
  QVariantMap original(int i) const { return item(i, Name)->data(OriginalParams).toMap(); }
  bool included(int i) const {
    return objectId(i).isEmpty() ? item(i, Name)->checkState() == Qt::Checked
                                 : existing->isChecked();
  }

  void add(QString name, QString main, QString secondary, double distance,
           bool tie, const QString &id = {}, const QVariantMap &params = {},
           bool surfacePair = true) {
    QSignalBlocker guard(grid);
    int i = grid->rowCount();
    grid->insertRow(i);
    const bool saved = !id.isEmpty();
    for (int col = 0; col < grid->columnCount(); ++col) {
      auto cell = new QTableWidgetItem;
      if (col != Name)
        cell->setFlags(cell->flags() & ~Qt::ItemIsEditable);
      grid->setItem(i, col, cell);
    }
    auto title = item(i, Name);
    title->setText(name);
    if (saved) {
      title->setData(OriginalId, id);
      title->setData(OriginalName, name);
      title->setData(OriginalParams, params);
      title->setToolTip("已有对象 · " + name);
      title->setForeground(QColor("#145e92"));
    } else {
      title->setCheckState(Qt::Checked);
    }
    item(i, Main)->setText(main);
    item(i, Secondary)->setText(secondary);
    const auto step = params.value("_cae_start", "Initial").toString();
    if (distance >= 0.)
      item(i, Gap)->setData(Qt::DisplayRole, distance);
    else
      item(i, Gap)->setText("—");
    auto type = choices(i, Type, {"接触", "绑定"}, tie);
    if (saved && (!surfacePair || step != "Initial" ||
                  !QStringList{"", "{}"}.contains(params.value("_cae_updates").toString().trimmed()))) {
      type->setEnabled(false);
      type->setToolTip(surfacePair ? "跨步记录保留原类型" : "节点区域或未解析的面不能转换类型");
    }
    auto attr = new QComboBox;
    for (int j = 0; j < properties->count(); ++j)
      attr->addItem(properties->itemText(j), properties->itemData(j));
    int selected = properties->currentIndex();
    if (saved && !tie) {
      const auto ref = params.value("contact_property_id").toString();
      if (ref.isEmpty()) {
        attr->addItem("本接触对", QString());
        selected = attr->count() - 1;
      } else {
        selected = attr->findData(ref);
        if (selected < 0) {
          attr->addItem("属性失效", ref);
          selected = attr->count() - 1;
        }
      }
    }
    attr->setCurrentIndex(selected);
    bind(i, Property, attr);
    auto sliding = choices(i, Sliding, {"有限", "小滑移"}, params.value("sliding") == "small");
    sliding->setToolTip("小滑移仅保存定义，提交前需改为有限滑移");
    const auto method = params.value("tie_method").toString();
    auto discretization = choices(i, Method, {"默认", "节点到面", "面到面"},
                                  method == "node" ? 1 : method == "surface" ? 2 : 0);
    auto adjust = choices(i, Adjust, {"否", "是"}, params.value("adjust", true).toBool());
    choices(i, Suppressed, {"否", "是"}, params.value("_cae_disabled").toBool());
    auto start = choices(i, Start, stepNames, stepIds.indexOf(step));
    for (int j = 0; j < stepIds.size(); ++j)
      start->setItemData(j, stepIds[j]);
    start->setPlaceholderText("创建步失效");
    start->setToolTip(start->currentText());
    connect(start, &QComboBox::currentTextChanged, start, &QWidget::setToolTip);
    auto configure = [=](int index) {
      // Hide non-applicable controls inside their cell containers. The view
      // itself re-shows its index widgets whenever rows are sorted or filtered.
      for (auto control : {attr, sliding, start, discretization, adjust}) {
        const bool enabled = (control != discretization && control != adjust) != bool(index);
        control->setEnabled(enabled);
        control->setVisible(enabled);
        auto cell = item(title->row(), control->property("column").toInt());
        cell->setText(enabled ? control->currentText() : QString());
      }
    };
    connect(type, &QComboBox::currentIndexChanged, this, configure);
    configure(tie);
  }

  QComboBox *combo(int row, int col) const {
    auto widget = grid->cellWidget(row, col);
    return col == Type ? qobject_cast<QComboBox *>(widget) : widget->findChild<QComboBox *>();
  }

  bool converts(int i) const {
    return !objectId(i).isEmpty() &&
           (original(i).value("type") == "Tie") != bool(combo(i, Type)->currentIndex());
  }

  contact::History history(int i, bool merging) const {
    return {original(i), stepIds, stepNames, combo(i, Start)->currentData().toString(), merging};
  }

  bool changedSides(int i) const {
    if (objectId(i).isEmpty() || converts(i))
      return false;
    const auto p = original(i);
    return p.value("primary") != item(i, Main)->text() ||
           p.value("secondary") != item(i, Secondary)->text();
  }

  QVariantMap draft(int i) const {
    // A type switch starts from the target defaults. Carry the two surfaces
    // and suppression across, without leaking penalty data into a tie.
    const bool saved = !objectId(i).isEmpty() && !converts(i);
    auto p = saved ? original(i) : QVariantMap{};
    p["primary"] = item(i, Main)->text();
    p["secondary"] = item(i, Secondary)->text();
    bool disabled = combo(i, Suppressed)->currentIndex();
    if (disabled != p.value("_cae_disabled").toBool())
      p["_cae_disabled"] = disabled;
    if (combo(i, Type)->currentIndex()) {
      p["type"] = "Tie";
      const QStringList methods{"default", "node", "surface"};
      auto method = methods.at(combo(i, Method)->currentIndex());
      if (!saved || method != p.value("tie_method", "default"))
        p["tie_method"] = method;
      bool adjust = combo(i, Adjust)->currentIndex();
      if (!saved || adjust != p.value("adjust", true).toBool())
        p["adjust"] = adjust;
      return p;
    }
    p["type"] = "Contact";
    const auto start = combo(i, Start)->currentData().toString();
    if (!saved || start != p.value("_cae_start", "Initial"))
      p["_cae_start"] = start;
    if (changedSides(i) && p.contains("_cae_updates")) {
      const auto h = history(i, true);
      if (h.error.isEmpty())
        p["_cae_updates"] = QString::fromUtf8(
            QJsonDocument::fromVariant(h.updates).toJson(QJsonDocument::Compact));
    }
    if (combo(i, Sliding)->currentIndex())
      p["sliding"] = "small";
    else if (p.value("sliding") == "small")
      p.remove("sliding");
    const auto attr = combo(i, Property);
    const auto ref = attr->currentData().toString();
    if (saved && attr->currentIndex() != 0 && ref == p.value("contact_property_id").toString())
      return p;
    for (auto key : {"contact_property_id", "model", "formulation", "friction_coefficient",
                     "friction_coefficients", "friction_pressures"})
      p.remove(key);
    if (ref.isEmpty()) {
      p["formulation"] = "kinematic";
      p["model"] = "frictionless";
      p.remove("penalty");
      p.remove("normalize_penalty");
    } else {
      p["contact_property_id"] = ref;
    }
    return p;
  }

  bool changed(int i) const {
    return included(i) && (!absorbed(i).isEmpty() || objectId(i).isEmpty() || originalName(i) != item(i, Name)->text().trimmed()
                           || original(i) != draft(i));
  }

  QStringList absorbed(int i) const {
    return item(i, Name)->data(AbsorbedIds).toStringList();
  }

  QList<int> selectedRows() const {
    QSet<int> seen;
    for (auto cell : grid->selectedItems())
      if (!grid->isRowHidden(cell->row()) && !grid->isColumnHidden(cell->column()))
        seen.insert(cell->row());
    auto rows = seen.values();
    std::sort(rows.begin(), rows.end());
    return rows;
  }

  bool canRemove() const {
    const auto rows = selectedRows();
    return !rows.isEmpty() && std::all_of(rows.begin(), rows.end(),
                                          [this](int i) { return objectId(i).isEmpty(); });
  }

  void removeSelected() {
    if (!canRemove())
      return;
    auto rows = selectedRows();
    {
      QSignalBlocker guard(grid);
      while (!rows.isEmpty())
        grid->removeRow(rows.takeLast());
    }
    filterRows();
  }

  // Keep the topmost visible row, including its exact editor values and
  // identity. Removing saved objects is deferred until the final transaction.
  QString mergeRows(const QStringList &boundaries) {
    auto rows = selectedRows();
    if (rows.size() < 2)
      return "请至少选择两行";
    const int first = rows.first();
    QStringList main, secondary, ids;
    const auto initial = history(first, true);
    for (int i : rows) {
      const auto h = history(i, true);
      if (!h.error.isEmpty())
        return item(i, Name)->text() + " · " + h.error;
      auto conflict = initial.conflict(h, stepIds, stepNames);
      if (!conflict.isEmpty())
        return conflict;
      if (objectId(i).isEmpty() != objectId(first).isEmpty())
        return "请分别合并新候选和已有记录";
      if (!included(i))
        return "请先勾选要合并的候选";
      for (int col : {Main, Secondary}) {
        const auto name = item(i, col)->text();
        if (!contact::validSide(name, boundaries))
          return "无法确定合并面的成员，请检查网格边界名称";
        (col == Main ? main : secondary).append(contact::members(name));
      }
      if (i != first && !objectId(i).isEmpty())
        ids << objectId(i);
      ids << absorbed(i);
    }
    main.removeDuplicates();
    secondary.removeDuplicates();
    for (const auto &face : main)
      if (secondary.contains(face))
        return "同一表面不能同时作为主面和从面，请先交换主从面";
    if (!contact::validSide(main.join(' '), boundaries) ||
        !contact::validSide(secondary.join(' '), boundaries))
      return "合并面与已有边界同名，请检查边界名称";
    {
      QSignalBlocker guard(grid);
      item(first, Main)->setText(main.join(' '));
      item(first, Secondary)->setText(secondary.join(' '));
      item(first, Name)->setData(AbsorbedIds, ids);
      for (int i : rows)
        if (item(i, Name)->data(Manual).toBool())
          item(first, Name)->setData(Manual, true);
      item(first, Name)->setToolTip("主面 · " + main.join("、") +
                                    "\n从面 · " + secondary.join("、"));
      item(first, Gap)->setText("—");
      item(first, Gap)->setData(Qt::ForegroundRole, QVariant());
      item(first, Gap)->setToolTip("合并后请重新计算间隙");
      while (rows.size() > 1)
        grid->removeRow(rows.takeLast());
      grid->setCurrentCell(first, grid->horizontalHeader()->logicalIndexAt(0),
                           QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
    filterRows();
    return {};
  }

  void filterRows() {
    const auto pattern = filter->text().trimmed();
    QRegularExpression match(QRegularExpression::wildcardToRegularExpression(
        "*" + pattern + "*", QRegularExpression::UnanchoredWildcardConversion),
        QRegularExpression::CaseInsensitiveOption);
    int first = -1;
    for (int i = 0; i < grid->rowCount(); ++i) {
      bool hide = (!existing->isChecked() && !objectId(i).isEmpty()) ||
                  (!pattern.isEmpty() && !match.match(item(i, Name)->text()).hasMatch());
      if (hide && !grid->isRowHidden(i))
        grid->selectionModel()->select(grid->model()->index(i, 0),
            QItemSelectionModel::Deselect | QItemSelectionModel::Rows);
      grid->setRowHidden(i, hide);
      if (!hide && first < 0)
        first = i;
    }
    if (grid->currentRow() < 0 || grid->isRowHidden(grid->currentRow())) {
      const auto selected = grid->selectedItems();
      if (selected.empty())
        grid->setCurrentCell(first, Name);
      else
        grid->setCurrentItem(selected.first(), QItemSelectionModel::NoUpdate);
    }
  }

  QList<QComboBox *> selectedEditors() const {
    QList<QComboBox *> result;
    int column = -1;
    for (auto cell : grid->selectedItems()) {
      int i = cell->row(), col = cell->column();
      if (grid->isRowHidden(i) || grid->isColumnHidden(col))
        continue;
      if (col < Type || col > Start || (column >= 0 && col != column))
        return {};
      auto editor = combo(i, col);
      if (!editor->isEnabled())
        return {};
      column = col;
      result << editor;
    }
    return result;
  }

  void editCells(const std::function<void()> &refresh) {
    const auto editors = selectedEditors();
    if (editors.isEmpty())
      return;
    const auto first = editors.first();
    const int col = first->property("column").toInt();
    auto dialog = new QDialog(grid, Qt::Tool);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::WindowModal);
    dialog->setWindowTitle("编辑单元格");
    auto form = new QFormLayout(dialog);
    form->addRow(new QLabel(QString("对选中的 %1 个单元格设置相同的值").arg(editors.size())));
    auto values = new QComboBox;
    values->setObjectName("caeCellValue");
    // Choices may differ between rows. Match shared properties by ID, and
    // never interpret an unresolved or local definition as frictionless.
    for (int index = 0; index < first->count(); ++index) {
      const auto name = first->itemText(index);
      const auto ref = first->itemData(index);
      if (col == Property && index >= properties->count())
        continue;
      if (std::all_of(editors.begin(), editors.end(), [=](QComboBox *editor) {
            return editor->itemText(index) == name && editor->itemData(index) == ref;
          }))
        values->addItem(name, index);
    }
    int current = values->findData(first->currentIndex());
    if (std::any_of(editors.begin(), editors.end(), [=](QComboBox *editor) {
          return editor->currentIndex() != first->currentIndex();
        }))
      current = -1;
    values->setPlaceholderText("请选择");
    values->setCurrentIndex(current);
    form->addRow(headers()[col], values);
    auto buttons = new QDialogButtonBox;
    auto ok = buttons->addButton("确定", QDialogButtonBox::AcceptRole);
    ok->setObjectName("caeCellsOK");
    ok->setEnabled(current >= 0);
    buttons->addButton("取消", QDialogButtonBox::RejectRole)->setObjectName("caeCellsCancel");
    form->addRow(buttons);
    connect(values, &QComboBox::currentIndexChanged, ok, [ok](int v) { ok->setEnabled(v >= 0); });
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
      if (values->currentIndex() < 0)
        return;
      {
        // Type changes update several columns. Recompute dirty rows once.
        QSignalBlocker guard(grid);
        for (auto editor : editors)
          editor->setCurrentIndex(values->currentData().toInt());
      }
      refresh();
      dialog->accept();
    });
    dialog->show();
  }

  void columns() {
    auto dlg = new QDialog(grid, Qt::Tool);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowModality(Qt::WindowModal);
    dlg->setWindowTitle("编辑可见列");
    auto layout = new QVBoxLayout(dlg);
    QList<QCheckBox *> boxes;
    for (int i = 0; i < grid->columnCount(); ++i) {
      auto check = new QCheckBox(grid->horizontalHeaderItem(i)->text());
      check->setObjectName("caePairColumn" + QString::number(i));
      check->setChecked(!grid->isColumnHidden(i));
      layout->addWidget(check);
      boxes << check;
    }
    auto buttons = new QDialogButtonBox;
    auto apply = buttons->addButton("应用", QDialogButtonBox::ApplyRole);
    apply->setObjectName("caeColumnsApply");
    buttons->addButton("确定", QDialogButtonBox::AcceptRole)->setObjectName("caeColumnsOK");
    buttons->addButton("取消", QDialogButtonBox::RejectRole)->setObjectName("caeColumnsCancel");
    layout->addWidget(buttons);
    auto update = [this, boxes] {
      if (std::none_of(boxes.begin(), boxes.end(), [](auto b) { return b->isChecked(); }))
        return false;
      for (int i = 0; i < boxes.size(); ++i)
        grid->setColumnHidden(i, !boxes[i]->isChecked());
      return true;
    };
    connect(apply, &QPushButton::clicked, dlg, update);
    connect(buttons, &QDialogButtonBox::accepted, dlg, [=] {
      if (update())
        dlg->accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::reject);
    dlg->show();
  }

private:
  // Index widgets are persistent editors in Qt. The view may ignore a
  // forwarded press on them, so select their model indexes explicitly.
  QPersistentModelIndex anchor;
  bool eventFilter(QObject *watched, QEvent *event) override {
    auto control = qobject_cast<QComboBox *>(watched);
    if (!control)
      return false;
    auto viewport = grid->viewport();
    if (event->type() == QEvent::ContextMenu) {
      auto e = static_cast<QContextMenuEvent *>(event);
      emit grid->customContextMenuRequested(control->mapTo(viewport, e->pos()));
      return true;
    }
    if (event->type() != QEvent::MouseButtonPress &&
        event->type() != QEvent::MouseButtonRelease && event->type() != QEvent::MouseMove)
      return false;
    auto mouse = static_cast<QMouseEvent *>(event);
    const bool press = event->type() == QEvent::MouseButtonPress;
    if (press) {
      QStyleOptionComboBox opt;
      opt.initFrom(control);
      auto arrow = control->style()->subControlRect(QStyle::CC_ComboBox, &opt,
                                                    QStyle::SC_ComboBoxArrow, control);
      control->setProperty("selecting", mouse->button() != Qt::LeftButton ||
                           mouse->modifiers() || !arrow.contains(mouse->pos()));
    }
    if (!control->property("selecting").toBool())
      return false;
    if (event->type() == QEvent::MouseButtonRelease) {
      control->setProperty("selecting", false);
      return true;
    }
    if (!(mouse->buttons() & Qt::LeftButton))
      return true;
    const auto target = grid->indexAt(control->mapTo(viewport, mouse->pos()));
    if (!target.isValid())
      return true;
    auto selection = grid->selectionModel();
    grid->setFocus(Qt::MouseFocusReason);
    selection->setCurrentIndex(target, QItemSelectionModel::NoUpdate);
    if (press && (!(mouse->modifiers() & Qt::ShiftModifier) || !anchor.isValid()))
      anchor = target;
    if (press && (mouse->modifiers() & Qt::ControlModifier)) {
      selection->select(target, QItemSelectionModel::Toggle);
    } else {
      const auto start = anchor.isValid() ? QModelIndex(anchor) : target;
      QItemSelection range;
      for (int r = qMin(start.row(), target.row()); r <= qMax(start.row(), target.row()); ++r) {
        if (grid->isRowHidden(r))
          continue;
        int left = qMin(start.column(), target.column());
        int right = qMax(start.column(), target.column());
        range.select(grid->model()->index(r, left), grid->model()->index(r, right));
      }
      selection->select(range, QItemSelectionModel::ClearAndSelect);
    }
    return true;
  }
  QTableWidgetItem *item(int row, int col) const { return grid->item(row, col); }
  void bind(int i, int col, QComboBox *control) {
    auto cell = item(i, col);
    cell->setText(control->currentText());
    connect(control, &QComboBox::currentTextChanged, this,
            [control, cell](const QString &s) {
              if (control->isEnabled())
                cell->setText(s);
            });
    control->setMinimumWidth(0);
    control->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    control->setProperty("column", col);
    control->installEventFilter(this);
    control->setStyleSheet("QComboBox[selectedCell=true] { background: #c7e2ff; color: #123858; border: 1px solid #387bb7; }");
    if (col == Type) {
      grid->setCellWidget(i, col, control);
      return;
    }
    auto holder = new QWidget;
    auto layout = new QHBoxLayout(holder);
    layout->setContentsMargins(1, 0, 1, 0);
    layout->addWidget(control);
    grid->setCellWidget(i, col, holder);
  }
  QComboBox *choices(int i, int col, QStringList options, int index) {
    auto control = new QComboBox;
    control->addItems(options);
    control->setCurrentIndex(index);
    bind(i, col, control);
    return control;
  }
  QTableWidget *grid;
  QComboBox *properties;
  QLineEdit *filter;
  QCheckBox *existing;
  QStringList stepIds, stepNames;
};
} // namespace gmp
