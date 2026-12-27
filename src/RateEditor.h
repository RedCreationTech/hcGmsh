#pragma once
#include "MaterialDataTable.h"
#include "RateTable.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>

namespace gmp {
class RateEditor final : public QDialog {
  class Sheet final : public QWidget {
    QTableWidget *grid;
    QCheckBox *temp = new QCheckBox("使用温度相关数据");
    QSpinBox *fields = new MaterialFieldCount;
    QString method;
    void columns() {
      grid->setColumnHidden(2, !temp->isChecked());
      if (3 + fields->value() > grid->columnCount()) {
        int first = grid->columnCount();
        grid->setColumnCount(3 + fields->value());
        for (int c = first; c < grid->columnCount(); ++c)
          grid->setHorizontalHeaderItem(
              c, new QTableWidgetItem(QString("场变量 %1").arg(c - 2)));
      }
      for (int i = 0; i < grid->columnCount() - 3; ++i)
        grid->setColumnHidden(3 + i, i >= fields->value());
    }

  public:
    explicit Sheet(const RateTable &law, CaeXYWorkspace *xy)
        : method(law.type) {
      auto form = new QFormLayout(this);
      form->setContentsMargins(0, 0, 0, 0);
      temp->setObjectName("rateTemperature");
      fields->setObjectName("rateFields");
      temp->setChecked(law.temperature);
      fields->setValue(law.fields);
      form->addRow(temp);
      form->addRow("场变量个数", fields);
      form->setRowVisible(temp, !law.johnson());
      form->setRowVisible(fields, !law.johnson());
      grid = law.johnson() ? new QTableWidget : new MaterialDataTable(8, xy);
      grid->setObjectName(law.johnson() ? "johnsonRateTable" : "rateTable");
      grid->setColumnCount(8);
      grid->setRowCount(law.rows.empty() ? 1 : law.rows.size());
      grid->setMinimumWidth(540);
      grid->setFixedHeight(law.johnson() ? 85 : 165);
      grid->horizontalHeader()->setStretchLastSection(true);
      grid->verticalHeader()->setDefaultSectionSize(25);
      grid->setColumnWidth(0, 108);
      grid->setColumnWidth(1, law.ratios() ? 168 : 120);
      QStringList labels =
          law.johnson()  ? QStringList{"C", "参考应变率 (1/时间)"}
          : law.ratios() ? QStringList{"屈服应力比", "等效塑性应变率 (1/时间)"}
                         : QStringList{"D (1/时间)", "n"};
      labels << "温度";
      for (int i = 1; i <= 5; ++i)
        labels << QString("场变量 %1").arg(i);
      grid->setHorizontalHeaderLabels(labels);
      form->addRow(grid);
      columns();
      for (int i = 0; i < grid->rowCount(); ++i) {
        auto row = law.rows.value(i);
        if (!law.temperature)
          row.insert(qMin(2, int(row.size())), QString());
        for (int c = 0; c < grid->columnCount(); ++c)
          grid->setItem(i, c, new QTableWidgetItem(row.value(c)));
      }
      if (law.johnson())
        return;
      connect(temp, &QCheckBox::toggled, this, &Sheet::columns);
      connect(fields, &QSpinBox::valueChanged, this, &Sheet::columns);
      auto add = new QPushButton("插入行"), remove = new QPushButton("删除行");
      add->setObjectName("rateAdd");
      remove->setObjectName("rateRemove");
      auto controls = new QHBoxLayout;
      controls->addWidget(add);
      controls->addWidget(remove);
      controls->addStretch();
      form->addRow(controls);
      connect(add, &QPushButton::clicked, this, [this] {
        int i =
            grid->currentRow() < 0 ? grid->rowCount() : grid->currentRow() + 1;
        grid->insertRow(i);
        for (int j = 0; j < grid->columnCount(); ++j)
          grid->setItem(i, j, new QTableWidgetItem);
        grid->setCurrentCell(i, 0);
        grid->setFocus();
      });
      connect(remove, &QPushButton::clicked, this,
              [this] { grid->removeRow(grid->currentRow()); });
    }
    QString read(RateTable &out) const {
      out = RateTable{method, temp->isChecked(), fields->value(), {}};
      if (!grid->rowCount())
        return "请至少输入一行应变率数据";
      for (int i = 0; i < grid->rowCount(); ++i) {
        QStringList row;
        for (int j = 0; j < grid->columnCount(); ++j)
          if (!grid->isColumnHidden(j))
            row << (grid->item(i, j) ? grid->item(i, j)->text() : QString());
        auto why = out.append(row);
        if (!why.isEmpty()) {
          grid->selectRow(i);
          return QString("第 %1 行 · %2").arg(i + 1).arg(why);
        }
      }
      return {};
    }
  };

public:
  RateTable resultLaw;
  RateEditor(QWidget *parent, const QString &model, const RateTable &current,
             CaeXYWorkspace *xy)
      : QDialog(parent) {
    setWindowTitle("子选项编辑器 · 应变率相关");
    setWindowModality(Qt::WindowModal);
    setAttribute(Qt::WA_DeleteOnClose);
    auto form = new QFormLayout(this);
    auto type = new QComboBox;
    type->setObjectName("rateMethod");
    form->addRow("硬化", type);
    auto stack = new QStackedWidget;
    form->addRow(stack);
    for (const auto &m : RateTable::methods(model)) {
      RateTable draft;
      draft.type = m;
      if (m == current.type)
        draft = current;
      type->addItem(draft.ratios() ? "表格（屈服比）" : draft.label(), m);
      stack->addWidget(new Sheet(draft, xy));
    }
    auto error = new QLabel;
    error->setStyleSheet("color:#ad341a");
    form->addRow(error);
    auto buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto ok = buttons->button(QDialogButtonBox::Ok),
         cancel = buttons->button(QDialogButtonBox::Cancel);
    ok->setText("确定");
    cancel->setText("取消");
    form->addRow(buttons);
    auto refresh = [=](int index) {
      stack->setCurrentIndex(index);
      error->clear();
      auto prefix = QString(
          type->currentData() == "JOHNSON COOK" ? "johnsonRate" : "rate");
      error->setObjectName(prefix + "Error");
      ok->setObjectName(prefix + "Ok");
      cancel->setObjectName(prefix + "Cancel");
    };
    type->setCurrentIndex(qMax(0, type->findData(current.type)));
    refresh(type->currentIndex());
    connect(type, &QComboBox::currentIndexChanged, this, refresh);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, [=] {
      auto why = static_cast<Sheet *>(stack->currentWidget())->read(resultLaw);
      if (!why.isEmpty()) {
        error->setText(why);
        return;
      }
      accept();
    });
  }
};
} // namespace gmp
