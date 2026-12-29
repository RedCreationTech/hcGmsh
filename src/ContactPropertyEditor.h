#pragma once

#include "ContactProperties.h"
#include <QtWidgets>
#include <cmath>

namespace gmp {

// A dialog edits a draft. Its owner commits the property or the interaction.
struct TangentialBehavior {
  bool coulomb;
  QString coefficient;
  bool defined = false;
  bool mortar = false;
  QStringList pressures, coefficients;

  void write(QVariantMap &p) const {
    if (mortar && !pressures.empty()) {
      p["friction_pressures"] = pressures.join(' ');
      p["friction_coefficients"] = coefficients.join(' ');
      p.remove("friction_coefficient");
    } else if (coulomb)
      p["friction_coefficient"] = coefficient;
  }

  bool valid() const {
    if (mortar && !pressures.empty()) {
      QVariantMap p{{"model", "coulomb"}, {"formulation", "mortar"}};
      write(p);
      for (const auto &entry : pressures + coefficients) {
        bool ok = false;
        entry.toDouble(&ok);
        if (!ok)
          return false;
      }
      return !contact::frictionExpression(p).isEmpty();
    }
    bool ok = false;
    const double mu = coefficient.toDouble(&ok);
    return !coulomb || (ok && std::isfinite(mu) && mu >= 0.);
  }

  QString label() const {
    if (mortar && !pressures.empty())
      return QString("压力相关 · %1 行").arg(pressures.size());
    return coulomb ? "库仑摩擦 · μ = " + coefficient : "无摩擦";
  }
};

class ContactPropertyEditor final : public QDialog {
public:
  ContactPropertyEditor(QWidget *owner, const QString &pair,
                        const TangentialBehavior &draft, bool general,
                        bool penalty)
      : QDialog(owner, Qt::Tool) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowModality(Qt::WindowModal);
    setWindowTitle("编辑接触属性");
    setObjectName("caeContactPropertyEditor");
    setMinimumWidth(380);
    auto layout = new QVBoxLayout(this);
    auto title = new QLabel;
    title->setTextFormat(Qt::PlainText);
    title->setText("编辑接触属性 · " + pair);
    title->setWordWrap(true);
    layout->addWidget(title);
    layout->addWidget(new QLabel("接触属性选项"));
    auto row = new QHBoxLayout;
    options = new QListWidget;
    options->setObjectName("caePropertyOptions");
    options->setFixedHeight(2 * options->fontMetrics().height() + 12);
    row->addWidget(options);
    auto remove = new QPushButton("删除");
    remove->setObjectName("caeRemoveOption");
    remove->setAutoDefault(false);
    row->addWidget(remove);
    layout->addLayout(row);
    auto mechanical = new QPushButton("力学 ▾");
    mechanical->setObjectName("caeMechanical");
    mechanical->setAutoDefault(false);
    auto menu = new QMenu(mechanical);
    menu->setObjectName("caeMechanicalMenu");
    auto tangential = menu->addAction("切向行为");
    connect(mechanical, &QPushButton::clicked, menu, [=] {
      menu->popup(mechanical->mapToGlobal(QPoint(0, mechanical->height())));
    });
    layout->addWidget(mechanical, 0, Qt::AlignLeft);
    auto group = new QGroupBox("切向行为");
    auto form = new QFormLayout(group);
    formulation = new QComboBox;
    formulation->setObjectName("caeLaw");
    formulation->addItem("无摩擦");
    formulation->addItem(general ? "库仑摩擦" : "罚函数");
    if (!general)
      formulation->addItem("运动学（HC）");
    if (!general)
      formulation->addItem("拉格朗日乘子");
    formulation->setCurrentIndex(!draft.coulomb             ? 0
                                 : draft.mortar && !general ? 3
                                 : penalty || general       ? 1
                                                            : 2);
    form->addRow("摩擦公式", formulation);
    auto data = new QTabWidget;
    auto page = new QWidget;
    auto column = new QVBoxLayout(page);
    column->addWidget(new QLabel("方向性    各向同性"));
    pressure = new QCheckBox("使用接触压力相关数据");
    pressure->setObjectName("caePressureDependent");
    pressure->setChecked(!draft.pressures.empty());
    column->addWidget(pressure);
    table = new QTableWidget(1, 1);
    table->setObjectName("caeFrictionTable");
    table->setHorizontalHeaderLabels({"摩擦系数"});
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->setVisible(false);
    value = new QLineEdit(draft.coefficient);
    value->setObjectName("caeFriction");
    value->setAccessibleName("摩擦系数");
    table->setCellWidget(0, 0, value);
    table->setRowHeight(0, value->sizeHint().height() + 4);
    table->setFixedHeight(table->rowHeight(0) +
                          table->horizontalHeader()->sizeHint().height() +
                          2 * table->frameWidth() + 2);
    column->addWidget(table);
    const int singleHeight = table->height();
    auto actions = new QWidget;
    auto buttons = new QHBoxLayout(actions);
    buttons->setContentsMargins(0, 0, 0, 0);
    auto insert = new QPushButton("添加行");
    insert->setObjectName("caeAddFrictionRow");
    auto erase = new QPushButton("删除行");
    erase->setObjectName("caeRemoveFrictionRow");
    for (auto b : {insert, erase}) {
      b->setAutoDefault(false);
      buttons->addWidget(b);
    }
    column->addWidget(actions);
    table->setColumnCount(2);
    table->setHorizontalHeaderLabels({"摩擦系数", "接触压力"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    auto message = new QLabel;
    const QString lmHint = "HC 求解使用当前接触压力计算摩擦系数。";
    auto clearTableError = [=] {
      if (formulation->currentIndex() == 3 && pressure->isChecked())
        message->setText(lmHint);
    };
    auto populate = [=](int row, QString mu, QString p) {
      if (row >= table->rowCount())
        table->insertRow(row);
      for (int c = 0; c < 2; ++c) {
        if (!row && !c)
          continue;
        auto cell = new QLineEdit(c ? p : mu);
        cell->setAccessibleName(QString("第 %1 行%2")
                                    .arg(row + 1)
                                    .arg(c ? "接触压力" : "摩擦系数"));
        table->setCellWidget(row, c, cell);
        connect(cell, &QLineEdit::textChanged, this, clearTableError);
      }
      table->setRowHeight(row, value->sizeHint().height() + 4);
    };
    for (int i = 0; i < qMax(2, int(draft.pressures.size())); ++i)
      populate(i, draft.coefficients.value(i), draft.pressures.value(i));
    connect(insert, &QPushButton::clicked, this, [=] {
      const int row = table->rowCount();
      populate(row, {}, {});
      table->setCurrentCell(row, 0);
      table->cellWidget(row, 0)->setFocus();
    });
    connect(erase, &QPushButton::clicked, this, [=] {
      int row = table->currentRow();
      if (row < 0)
        row = table->rowCount() - 1;
      if (!row) {
        for (int c = 0; c < 2; ++c)
          cell(0, c)->setText(cell(1, c)->text());
        row = 1;
      }
      table->removeRow(row);
      clearTableError();
      if (table->rowCount() < 2)
        populate(1, {}, {});
    });
    auto hint = new QLabel;
    hint->setWordWrap(true);
    column->addWidget(hint);
    data->addTab(page, "摩擦系数");
    form->addRow(data);
    layout->addWidget(group);
    message->setObjectName("caePropertyMessage");
    message->setWordWrap(true);
    layout->addWidget(message);
    auto controls = new QDialogButtonBox;
    auto acceptButton =
        controls->addButton("确定", QDialogButtonBox::AcceptRole);
    acceptButton->setObjectName("caePropertyOK");
    controls->addButton("取消", QDialogButtonBox::RejectRole)
        ->setObjectName("caePropertyCancel");
    layout->addWidget(controls);
    auto refresh = [=] {
      const bool friction = formulation->currentIndex() != 0;
      data->setVisible(friction);
      const bool lm = formulation->currentIndex() == 3;
      const bool tabular = lm && pressure->isChecked();
      if (!lm && pressure->isChecked()) {
        QSignalBlocker guard(pressure);
        pressure->setChecked(false);
      }
      pressure->setVisible(!general);
      pressure->setEnabled(lm);
      pressure->setToolTip("HC 求解支持拉格朗日乘子法的压力相关摩擦");
      table->setColumnHidden(1, !tabular);
      for (int r = 1; r < table->rowCount(); ++r)
        table->setRowHidden(r, !tabular);
      table->setFixedHeight(tabular ? singleHeight + 3 * table->rowHeight(0)
                                    : singleHeight);
      table->verticalHeader()->setVisible(tabular);
      actions->setVisible(tabular);
      message->setText(
          !group->isHidden()
              ? (general ? "通用接触仅保存定义。"
                         : "HC 求解时，摩擦与法向接触共用约束实施方法。")
              : "从“力学”菜单选择“切向行为”。");
      clearTableError();
      hint->setText(
          tabular
              ? QString("按接触压力递增输入，区间内线性插值，区间外取端点值。")
          : behavior().valid() ? QString("极限切应力 = %1 × 接触压力")
                                     .arg(value->text().trimmed())
                               : QString("请输入有限的非负摩擦系数。"));
      adjustSize();
    };
    auto addOption = [=] {
      if (!options->count())
        options->addItem("切向行为");
      options->setCurrentRow(0);
      remove->setEnabled(true);
      group->show();
      refresh();
      formulation->setFocus();
    };
    group->hide();
    remove->setEnabled(false);
    if (draft.coulomb || draft.defined)
      addOption();
    connect(tangential, &QAction::triggered, this, addOption);
    connect(remove, &QPushButton::clicked, this, [=] {
      options->clear();
      remove->setEnabled(false);
      group->hide();
      formulation->setCurrentIndex(0);
      pressure->setChecked(false);
      for (int i = 0; i < table->rowCount(); ++i)
        for (int j = 0; j < 2; ++j)
          cell(i, j)->clear();
      refresh();
      mechanical->setFocus();
    });
    connect(pressure, &QCheckBox::toggled, this, refresh);
    connect(formulation, &QComboBox::currentIndexChanged, this, refresh);
    connect(value, &QLineEdit::textChanged, this, refresh);
    connect(controls, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(controls, &QDialogButtonBox::accepted, this, [=] {
      if (!behavior().valid()) {
        if (behavior().mortar && pressure->isChecked()) {
          message->setText("至少填写两行，摩擦系数和接触压力须为有限非负数，压"
                           "力须严格递增。");
          return;
        }
        message->setText("摩擦系数必须是有限的非负数");
        value->setFocus();
        value->selectAll();
        return;
      }
      accept();
    });
    refresh();
  }

  TangentialBehavior behavior() const {
    TangentialBehavior result{formulation->currentIndex() != 0,
                              value->text().trimmed(),
                              options->count() > 0,
                              formulation->currentIndex() == 3,
                              {},
                              {}};
    if (result.mortar && pressure->isChecked()) {
      for (int r = 0; r < table->rowCount(); ++r) {
        result.coefficients << cell(r, 0)->text().trimmed();
        result.pressures << cell(r, 1)->text().trimmed();
      }
    }
    return result;
  }
  bool penaltySelected() const { return formulation->currentIndex() == 1; }

private:
  QLineEdit *cell(int row, int column) const {
    return qobject_cast<QLineEdit *>(table->cellWidget(row, column));
  }
  QCheckBox *pressure;
  QTableWidget *table;
  QListWidget *options;
  QComboBox *formulation;
  QLineEdit *value;
};
} // namespace gmp
