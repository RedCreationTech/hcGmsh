#pragma once

#include <QtWidgets>
#include <cmath>

namespace gmp {

// A dialog edits a draft. Its owner commits the property or the interaction.
struct TangentialBehavior {
  bool coulomb;
  QString coefficient;
  bool defined = false;

  bool valid() const {
    bool ok = false;
    const double mu = coefficient.toDouble(&ok);
    return !coulomb || (ok && std::isfinite(mu) && mu >= 0.);
  }

  QString label() const {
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
    formulation->setCurrentIndex(draft.coulomb ? (penalty || general ? 1 : 2)
                                               : 0);
    form->addRow("摩擦公式", formulation);
    auto data = new QTabWidget;
    auto page = new QWidget;
    auto column = new QVBoxLayout(page);
    column->addWidget(new QLabel("方向性    各向同性"));
    auto table = new QTableWidget(1, 1);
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
    auto hint = new QLabel;
    hint->setWordWrap(true);
    column->addWidget(hint);
    data->addTab(page, "摩擦系数");
    form->addRow(data);
    layout->addWidget(group);
    auto message = new QLabel;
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
      message->setText(
          !group->isHidden()
              ? (general ? "通用接触仅保存定义。"
                         : "HC 求解时，摩擦与法向接触共用约束实施方法。")
              : "从“力学”菜单选择“切向行为”。");
      hint->setText(behavior().valid() ? QString("极限切应力 = %1 × 接触压力")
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
      value->clear();
      refresh();
      mechanical->setFocus();
    });
    connect(formulation, &QComboBox::currentIndexChanged, this, refresh);
    connect(value, &QLineEdit::textChanged, this, refresh);
    connect(controls, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(controls, &QDialogButtonBox::accepted, this, [=] {
      if (!behavior().valid()) {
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
    return {formulation->currentIndex() != 0, value->text().trimmed(),
            options->count() > 0};
  }
  bool penaltySelected() const { return formulation->currentIndex() == 1; }

private:
  QListWidget *options;
  QComboBox *formulation;
  QLineEdit *value;
};
} // namespace gmp
