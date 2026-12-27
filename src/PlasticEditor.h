#pragma once
#include "PlasticTable.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QToolButton>

namespace gmp {
class PlasticEditor final : public QWidget {
  bool cyclic;
  QFormLayout *layout = new QFormLayout(this);
  QHBoxLayout *modelRow = new QHBoxLayout, *controls = new QHBoxLayout;
  QHBoxLayout *details = new QHBoxLayout;
  QComboBox *hardening = new QComboBox, *mode = new QComboBox;
  QSpinBox *count = new QSpinBox, *fields = new QSpinBox;
  QCheckBox *rate = new QCheckBox("使用应变率相关数据"),
            *temp = new QCheckBox("使用温度相关数据"),
            *range = new QCheckBox("使用应变范围相关数据"),
            *useParameters = new QCheckBox("使用参数");
  QToolButton *options = new QToolButton;
  QVariantMap law;
  QStringList johnsonRate;
  QTableWidget *constants = new QTableWidget(1, 6);
  QTableWidget *table = new QTableWidget(0, 30);
  // Stable logical columns preserve cell values while dependencies and
  // backstresses are toggled. Only these visible columns are committed.
  QList<int> active;
  PlasticTable config() const {
    PlasticTable t;
    t.model = cyclic ? "CYCLIC" : hardening->currentData().toString();
    if (t.johnson()) {
      t.johnsonRate = johnsonRate;
      return t;
    }
    if (t.combined()) {
      t.type = mode->currentData().toString();
      t.backstresses = count->value();
      t.range = t.stabilized() && range->isChecked();
    } else if (cyclic)
      t.type = useParameters->isChecked() ? "PARAMETERS" : "TABULAR";
    t.rate = t.model == "ISOTROPIC" && rate->isChecked();
    t.temperature = temp->isChecked();
    t.fields = t.model == "KINEMATIC" ? 0 : fields->value();
    return t;
  }

  void columns() {
    const auto t = config();
    layout->setRowVisible(modelRow, !cyclic);
    layout->setRowVisible(details, t.combined());
    layout->setRowVisible(useParameters, cyclic);
    layout->setRowVisible(fields, !t.johnson() && t.model != "KINEMATIC");
    options->setVisible(t.combined() || t.johnson());
    options->setText(t.johnson() && !johnsonRate.empty()
                         ? "子选项 · 应变率相关 ✓"
                     : t.combined() && !law.empty() ? "子选项 · 循环硬化 ✓"
                                                    : "子选项 ▾");
    layout->setRowVisible(constants, t.johnson());
    layout->setRowVisible(table, !t.johnson());
    layout->setRowVisible(controls, !t.johnson());
    temp->setVisible(!t.johnson());
    range->setVisible(t.stabilized());
    rate->setVisible(t.model == "ISOTROPIC");
    active = {0};
    QStringList labels;
    labels << (cyclic           ? "等效应力 (Pa)"
               : t.parameters() ? "初始屈服应力 (Pa)"
                                : "屈服应力 (Pa)");
    if (t.parameters()) {
      for (int i = 0; i < t.backstresses; ++i) {
        active << 10 + 2 * i << 11 + 2 * i;
        labels << (cyclic ? "Q∞ (Pa)" : QString("C%1 (Pa)").arg(i + 1))
               << (cyclic ? "b" : QString("γ%1").arg(i + 1));
      }
    } else {
      active << 1;
      labels << (cyclic ? "等效塑性应变" : "塑性应变");
    }
    if (t.rate) {
      active << 2;
      labels << "应变率";
    }
    if (t.range) {
      active << 9;
      labels << "应变范围";
    }
    if (t.temperature) {
      active << 3;
      labels << "温度";
    }
    for (int i = 0; i < t.fields; ++i) {
      active << 4 + i;
      labels << QString("场变量 %1").arg(i + 1);
    }
    auto header = table->horizontalHeader();
    for (int c = 0; c < table->columnCount(); ++c)
      table->setColumnHidden(c, !active.contains(c));
    for (int j = 0; j < active.size(); ++j) {
      int c = active[j];
      table->setHorizontalHeaderItem(c, new QTableWidgetItem(labels[j]));
      header->moveSection(header->visualIndex(c), j);
    }
    table->setColumnWidth(0, t.parameters() && !cyclic ? 144 : 112);
    if (table->currentColumn() >= 0 &&
        table->isColumnHidden(table->currentColumn()))
      table->setCurrentCell(table->currentRow(), 0);
    updateGeometry();
  }

  static QStringList values(QTableWidget *grid) {
    QStringList row;
    for (int c = 0; c < grid->columnCount(); ++c)
      row << grid->item(0, c)->text();
    return row;
  }
  static void setValues(QTableWidget *grid, const QStringList &labels,
                        const QStringList &data) {
    grid->setHorizontalHeaderLabels(labels);
    grid->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    grid->setFixedHeight(85);
    for (int c = 0; c < labels.size(); ++c)
      grid->setItem(0, c, new QTableWidgetItem(data.value(c)));
  }
  void editRate() {
    auto dialog = new QDialog(this);
    dialog->setWindowTitle("子选项编辑器 · 应变率相关");
    dialog->setWindowModality(Qt::WindowModal);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto form = new QFormLayout(dialog);
    auto type = new QComboBox;
    type->addItem("Johnson-Cook");
    form->addRow("类型", type);
    auto grid = new QTableWidget(1, 2);
    grid->setObjectName("johnsonRateTable");
    grid->setMinimumWidth(410);
    setValues(grid, {"C", "参考应变率 (1/时间)"}, johnsonRate);
    form->addRow(grid);
    auto error = new QLabel;
    error->setObjectName("johnsonRateError");
    error->setStyleSheet("color:#ad341a");
    form->addRow(error);
    auto buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setObjectName("johnsonRateOk");
    buttons->button(QDialogButtonBox::Cancel)
        ->setObjectName("johnsonRateCancel");
    buttons->button(QDialogButtonBox::Ok)->setText("确定");
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
      auto why = PlasticTable::validateJohnsonRate(values(grid), &johnsonRate);
      if (!why.isEmpty()) {
        error->setText(why);
        return;
      }
      columns();
      dialog->accept();
    });
    dialog->open();
  }

  void editLaw() {
    auto dialog = new QDialog(this);
    dialog->setWindowTitle("子选项编辑器 · 循环硬化");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::WindowModal);
    auto box = new QVBoxLayout(dialog);
    auto editor = new PlasticEditor(law, true);
    box->addWidget(editor);
    auto error = new QLabel;
    error->setObjectName("cyclicError");
    error->setStyleSheet("color:#ad341a");
    box->addWidget(error);
    auto buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setObjectName("cyclicOk");
    buttons->button(QDialogButtonBox::Cancel)->setObjectName("cyclicCancel");
    buttons->button(QDialogButtonBox::Ok)->setText("确定");
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    box->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
      QVariantMap draft;
      auto why = editor->read(draft);
      if (!why.isEmpty()) {
        error->setText(why);
        return;
      }
      law = draft;
      columns();
      dialog->accept();
    });
    dialog->open();
  }

public:
  explicit PlasticEditor(const QVariantMap &data, bool suboption = false)
      : cyclic(suboption), law(data.value("cyclic_hardening").toMap()) {
    const auto t = PlasticTable::fromBehavior(data);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setVerticalSpacing(3);
    auto prefix = QString(cyclic ? "cyclic" : "plastic");
    hardening->setObjectName(prefix + "Hardening");
    hardening->addItem("各向同性", "ISOTROPIC");
    hardening->addItem("随动", "KINEMATIC");
    hardening->addItem("多线性随动", "MULTILINEAR KINEMATIC");
    hardening->addItem("组合", "COMBINED");
    hardening->addItem("Johnson-Cook", "JOHNSON COOK");
    hardening->setCurrentIndex(hardening->findData(t.model));
    modelRow->addWidget(hardening);
    modelRow->addWidget(options);
    layout->addRow("硬化", modelRow);
    mode->setObjectName(prefix + "Mode");
    mode->addItem("半循环", "HALF CYCLE");
    mode->addItem("参数", "PARAMETERS");
    mode->addItem("稳定循环", "STABILIZED");
    mode->setCurrentIndex(mode->findData(t.type));
    count->setObjectName(prefix + "Backstresses");
    count->setRange(1, 10);
    count->setValue(t.backstresses);
    details->addWidget(mode);
    details->addWidget(new QLabel("背应力数"));
    details->addWidget(count);
    options->setObjectName(prefix + "Options");
    options->setPopupMode(QToolButton::InstantPopup);
    auto menu = new QMenu(options);
    options->setMenu(menu);
    auto edit = menu->addAction("循环硬化…");
    edit->setObjectName(prefix + "Cyclic");
    connect(edit, &QAction::triggered, this, &PlasticEditor::editLaw);
    auto removeLaw = menu->addAction("移除循环硬化");
    auto editRateAction = menu->addAction("应变率相关…");
    editRateAction->setObjectName(prefix + "RateDependent");
    connect(editRateAction, &QAction::triggered, this,
            &PlasticEditor::editRate);
    auto removeRate = menu->addAction("移除应变率相关");
    removeRate->setObjectName(prefix + "RemoveRate");
    connect(removeRate, &QAction::triggered, this, [this] {
      johnsonRate.clear();
      columns();
    });
    connect(menu, &QMenu::aboutToShow, this, [=] {
      auto state = config();
      edit->setVisible(state.combined());
      removeLaw->setVisible(state.combined());
      removeLaw->setEnabled(!law.empty());
      editRateAction->setVisible(state.johnson());
      removeRate->setVisible(state.johnson());
      removeRate->setEnabled(!johnsonRate.empty());
    });
    connect(removeLaw, &QAction::triggered, this, [this] {
      law.clear();
      columns();
    });

    layout->addRow("数据类型", details);
    rate->setObjectName(prefix + "Rate");
    temp->setObjectName(prefix + "Temperature");
    range->setObjectName(prefix + "Range");
    useParameters->setObjectName(prefix + "Parameters");
    rate->setChecked(t.rate);
    range->setChecked(t.range);
    temp->setChecked(t.temperature);
    useParameters->setChecked(t.parameters());
    auto switches = new QHBoxLayout;
    switches->addWidget(rate);
    switches->addWidget(range);
    switches->addWidget(temp);
    switches->addStretch();
    layout->addRow(switches);
    fields->setObjectName(prefix + "Fields");
    fields->setRange(0, 5);
    fields->setValue(t.fields);
    layout->addRow("场变量个数", fields);
    layout->addRow(useParameters);
    for (auto box : {rate, temp, range, useParameters})
      connect(box, &QCheckBox::toggled, this, &PlasticEditor::columns);
    for (auto spin : {count, fields})
      connect(spin, &QSpinBox::valueChanged, this, &PlasticEditor::columns);
    for (auto combo : {hardening, mode})
      connect(combo, &QComboBox::currentIndexChanged, this,
              &PlasticEditor::columns);
    table->setObjectName(prefix + "Table");
    table->setMinimumWidth(cyclic ? 485 : 690);
    table->setFixedHeight(145);
    table->horizontalHeader()->setMinimumSectionSize(80);
    table->horizontalHeader()->setDefaultSectionSize(100);
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->setDefaultSectionSize(24);
    table->setRowCount(t.johnson() || t.rows.empty() ? 1 : t.rows.size());
    layout->addRow(table);
    constants->setObjectName(prefix + "JohnsonTable");
    constants->setMinimumWidth(690);
    setValues(constants, {"A (Pa)", "B (Pa)", "n", "m", "熔化温度", "转变温度"},
              t.johnson() ? t.rows.value(0) : QStringList{});
    johnsonRate = t.johnsonRate;
    layout->addRow(constants);
    layout->addRow(controls);
    columns();
    for (int i = 0; !t.johnson() && i < t.rows.size(); ++i)
      for (int j = 0; j < active.size(); ++j)
        table->setItem(i, active[j], new QTableWidgetItem(t.rows[i].value(j)));
    auto add = new QPushButton("插入行"), remove = new QPushButton("删除行");
    add->setObjectName(prefix + "Add");
    remove->setObjectName(prefix + "Remove");

    controls->addWidget(add);
    controls->addWidget(remove);
    controls->addStretch();
    columns();
    connect(add, &QPushButton::clicked, this, [this] {
      int i =
          table->currentRow() < 0 ? table->rowCount() : table->currentRow() + 1;
      table->insertRow(i);
      table->setCurrentCell(i, 0);
      table->setFocus();
    });
    connect(remove, &QPushButton::clicked, this,
            [this] { table->removeRow(table->currentRow()); });
  }
  QString read(QVariantMap &out) const {
    auto t = config();
    if (t.johnson()) {
      auto why = t.append(values(constants));
      if (why.isEmpty())
        out = t.behavior();
      return why;
    }
    for (int i = 0; i < table->rowCount(); ++i) {
      QStringList row;
      for (int c : active) {
        auto cell = table->item(i, c);
        row << (cell ? cell->text() : QString());
      }
      auto why = t.append(row);
      if (!why.isEmpty()) {
        table->selectRow(i);
        return QString("第 %1 行 · %2").arg(i + 1).arg(why);
      }
    }
    auto why = t.complete();
    if (!why.isEmpty())
      return why;
    out = t.behavior();
    if (t.combined() && !law.empty())
      out["cyclic_hardening"] = law;
    return {};
  }
};
} // namespace gmp
