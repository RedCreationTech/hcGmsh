#pragma once
#include "PlasticTable.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>

namespace gmp {
class PlasticEditor final : public QWidget {
  QCheckBox *rate = new QCheckBox("使用应变率相关数据");
  QCheckBox *temp = new QCheckBox("使用温度相关数据");
  QSpinBox *fields = new QSpinBox;
  QTableWidget *table = new QTableWidget(0, 9);

  void columns() {
    // Hide instead of deleting columns, so toggling an option back on
    // before accepting the dialog preserves the current edits.
    table->setColumnHidden(2, !rate->isChecked());
    table->setColumnHidden(3, !temp->isChecked());
    for (int i = 4; i < table->columnCount(); ++i)
      table->setColumnHidden(i, i >= 4 + fields->value());
  }

public:
  explicit PlasticEditor(const QVariantMap &behavior) {
    auto original = PlasticTable::fromBehavior(behavior);
    auto l = new QFormLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->setVerticalSpacing(3);
    auto hardening = new QComboBox;
    hardening->setObjectName("plasticHardening");
    hardening->addItem("各向同性");
    l->addRow("硬化", hardening);
    rate->setObjectName("plasticRate");
    temp->setObjectName("plasticTemperature");
    rate->setChecked(original.rate);
    temp->setChecked(original.temperature);
    l->addRow(rate, temp);
    fields->setObjectName("plasticFields");
    fields->setRange(0, 5);
    fields->setValue(original.fields);
    l->addRow("场变量个数", fields);
    connect(rate, &QCheckBox::toggled, this, &PlasticEditor::columns);
    connect(temp, &QCheckBox::toggled, this, &PlasticEditor::columns);
    connect(fields, &QSpinBox::valueChanged, this, &PlasticEditor::columns);
    table->setObjectName("plasticTable");
    table->setHorizontalHeaderLabels({"屈服应力 (Pa)", "塑性应变", "应变率",
                                      "温度", "场变量 1", "场变量 2",
                                      "场变量 3", "场变量 4", "场变量 5"});
    table->setMinimumWidth(450);
    table->setFixedHeight(148);
    table->horizontalHeader()->setMinimumSectionSize(95);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->setDefaultSectionSize(24);
    table->setRowCount(original.rows.empty() ? 1 : original.rows.size());
    columns();
    for (int i = 0; i < original.rows.size(); ++i) {
      int j = 0;
      for (int c = 0; c < table->columnCount(); ++c)
        if (!table->isColumnHidden(c))
          table->setItem(i, c,
                         new QTableWidgetItem(original.rows[i].value(j++)));
    }
    l->addRow(table);
    auto add = new QPushButton("插入行");
    auto remove = new QPushButton("删除行");
    add->setObjectName("plasticAdd");
    remove->setObjectName("plasticRemove");
    auto controls = new QHBoxLayout;
    controls->addWidget(add);
    controls->addWidget(remove);
    controls->addStretch();
    l->addRow(controls);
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
    PlasticTable t;
    t.rate = rate->isChecked();
    t.temperature = temp->isChecked();
    t.fields = fields->value();
    if (!table->rowCount())
      return "请至少输入一行塑性数据";
    for (int i = 0; i < table->rowCount(); ++i) {
      QStringList row;
      for (int c = 0; c < table->columnCount(); ++c)
        if (!table->isColumnHidden(c)) {
          auto cell = table->item(i, c);
          row << (cell ? cell->text() : QString());
        }
      auto why = t.append(row);
      if (!why.isEmpty()) {
        table->selectRow(i);
        return QString("第 %1 行 · %2").arg(i + 1).arg(why);
      }
    }
    out = t.behavior();
    return {};
  }
};
} // namespace gmp
