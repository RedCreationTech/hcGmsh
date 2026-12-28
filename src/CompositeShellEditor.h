#pragma once
#include "ShellPlies.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QRadioButton>
#include <QTabWidget>
#include <QTableWidget>

namespace gmp {
// The method is outside the Basic tab. Keep the two drafts while the
// editor is open, but commit only the fields active in the selected mode.
class ShellIntegrationMethod final : public QWidget {
public:
  QRadioButton *before = new QRadioButton("分析前");
  QComboBox *ideal = new QComboBox;
  ShellIntegrationMethod(const QVariantMap &original, bool composite) {
    auto layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto during = new QRadioButton("分析过程中");
    during->setObjectName("shellDuring");
    before->setObjectName("shellBefore");
    layout->addWidget(during);
    layout->addWidget(before);
    (shell_plies::before(original) ? before : during)->setChecked(true);
    ideal->setObjectName("shellIdealization");
    for (const auto &item : shell_plies::idealizations())
      if (composite || item.id != "SMEAR_ALL_LAYERS")
        ideal->addItem(item.label, item.id);
    ideal->setCurrentIndex(
        qMax(0, ideal->findData(original.value("idealization"))));
  }
  void apply(QVariantMap &values) const {
    if (before->isChecked()) {
      values["integration_method"] = "BEFORE_ANALYSIS";
      values["idealization"] = ideal->currentData();
    }
  }
};
class CompositeShellEditor final : public QTabWidget {
  QTableWidget *table = new QTableWidget(0, 5);
  QTableWidget *preview = new QTableWidget(0, 5);
  QLineEdit *layup = new QLineEdit;
  QCheckBox *sym = new QCheckBox("对称铺层");
  QRadioButton *gauss = new QRadioButton("高斯");
  QLabel *status = new QLabel;
  QStringList materials;
  bool changing = false;
  QString lastIssue;
  ShellIntegrationMethod *method;

  void insert(int i, QVariantMap p = {}) {
    changing = true;
    table->insertRow(i);
    auto m = new QComboBox;
    m->addItems(materials);
    if (p.contains("material"))
      m->setCurrentIndex(materials.indexOf(p["material"].toString()));
    table->setCellWidget(i, 0, m);
    auto set = [&](int col, QString key, QString fallback) {
      auto item = new QTableWidgetItem(p.value(key, fallback).toString());
      table->setItem(i, col, item);
    };
    set(1, "thickness", "1");
    set(2, "angle", "0");
    set(3, "integration_points", gauss->isChecked() ? "2" : "3");
    int id = 1;
    if (!p.contains("name"))
      while (
          !table->findItems("Ply-" + QString::number(id), Qt::MatchFixedString)
               .isEmpty())
        ++id;
    set(4, "name", "Ply-" + QString::number(id));
    connect(m, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
    changing = false;
    table->setCurrentCell(i, 1);
    if (p.isEmpty())
      refresh();
  }
  void refresh() {
    if (changing)
      return;
    const auto p = values();
    const auto plies = p["plies"].toList();
    double total = 0;
    auto why = shell_plies::validate(p, total);
    if (!lastIssue.isEmpty() && lastIssue != why) {
      auto error = window()->findChild<QLabel *>("sectionOkError");
      if (error && error->text() == lastIssue)
        error->clear();
    }
    lastIssue = why;
    setTabEnabled(1, why.isEmpty());
    const int count = int(plies.size()) * (sym->isChecked() ? 2 : 1);
    status->setText(
        why.isEmpty()
            ? QString("%1 层    总厚度 %2").arg(count).arg(total, 0, 'g', 12)
            : why);
    status->setStyleSheet(why.isEmpty() ? "color:#12664f" : "color:#ab381c");
    preview->setRowCount(0);
    if (!why.isEmpty() || currentWidget() != preview)
      return;
    double z = -total / 2;
    preview->setRowCount(count);
    for (int i = 0; i < count; ++i) {
      bool mirrored = i >= plies.size();
      auto ply = plies[mirrored ? count - 1 - i : i].toMap();
      const double top = z + ply["thickness"].toDouble();
      int row = count - 1 - i, col = 0;
      auto label = ply["name"].toString();
      if (label.isEmpty())
        label = QString::number(mirrored ? count - i : i + 1);
      for (auto text : QStringList{
               mirrored ? "Sym_" + label : label, ply["material"].toString(),
               ply["angle"].toString(), QString::number(z, 'g', 10),
               QString::number(top, 'g', 10)}) {
        auto item = new QTableWidgetItem(text);
        item->setBackground(mirrored ? QColor("#e4f1fb") : QColor("#ecf7f0"));
        preview->setItem(row, col++, item);
      }
      preview->setVerticalHeaderItem(
          row, new QTableWidgetItem(QString::number(i + 1)));
      z = top;
    }
  }

public:
  CompositeShellEditor(QStringList names, const QVariantMap &original,
                       const QString &title, ShellIntegrationMethod *mode)
      : materials(names), method(mode) {
    setObjectName("compositeShellTabs");
    auto page = new QWidget;
    auto f = new QFormLayout(page);
    layup->setObjectName("shellLayupName");
    layup->setText(original.value("layup", title).toString());
    f->addRow("铺层名称", layup);
    auto switches = new QHBoxLayout;
    auto controls = new QWidget;
    auto rule = new QHBoxLayout(controls);
    rule->setContentsMargins(0, 0, 0, 0);
    auto simpson = new QRadioButton("辛普森");
    simpson->setObjectName("plySimpson");
    gauss->setObjectName("plyGauss");
    rule->addWidget(simpson);
    rule->addWidget(gauss);
    sym->setObjectName("plySymmetric");
    switches->addWidget(controls);
    switches->addWidget(method->ideal);
    switches->addWidget(sym);
    auto modeLabel = new QLabel;
    f->addRow(modeLabel, switches);
    auto sync = [=](bool pre) {
      modeLabel->setText(pre ? "理想化" : "厚度积分");
      controls->setVisible(!pre);
      method->ideal->setVisible(pre);
      table->setColumnHidden(3, pre);
      setCurrentIndex(0);
      refresh();
    };
    f->addRow(new QLabel("从底面开始逐层输入。右键单击行可在前后插入或删除。"));
    table->setObjectName("plyTable");
    table->setHorizontalHeaderLabels(
        {"材料", "厚度", "方向角 (°)", "积分点", "层名"});
    preview->setObjectName("plyStack");
    preview->setHorizontalHeaderLabels(
        {"层名（顶→底）", "材料", "方向角 (°)", "底面位置", "顶面位置"});
    preview->setEditTriggers(QAbstractItemView::NoEditTriggers);
    for (auto t : {table, preview}) {
      t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
      t->verticalHeader()->setDefaultSectionSize(30);
      t->setMinimumSize(550, 155);
      t->setSelectionMode(QAbstractItemView::SingleSelection);
    }
    table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(table, &QWidget::customContextMenuRequested, this,
            [this](QPoint pos) {
              const int i = table->rowAt(pos.y());
              QMenu menu(this);
              menu.setObjectName("plyRowMenu");
              auto before = menu.addAction("在上方插入行");
              auto after = menu.addAction("在下方插入行");
              auto remove = menu.addAction("删除行");
              before->setEnabled(i >= 0);
              remove->setEnabled(i >= 0);
              auto chosen = menu.exec(table->viewport()->mapToGlobal(pos));
              if (chosen == before)
                insert(i);
              if (chosen == after)
                insert(i < 0 ? table->rowCount() : i + 1);
              if (chosen == remove) {
                table->removeRow(i);
                refresh();
              }
            });
    f->addRow(table);
    auto actions = new QHBoxLayout;
    auto add = new QPushButton("添加层");
    add->setObjectName("appendPly");
    add->setAutoDefault(false);
    connect(add, &QPushButton::clicked, this,
            [this] { insert(table->rowCount()); });
    actions->addWidget(add);
    actions->addStretch();
    actions->addWidget(status);
    f->addRow(actions);
    addTab(page, "基本");
    addTab(preview, "铺层堆叠");
    sym->setChecked(original.value("symmetric").toBool());
    (original.value("section_integration") == "GAUSS" ? gauss : simpson)
        ->setChecked(true);
    const auto plies = original.value("plies").toList();
    for (auto p : plies)
      insert(table->rowCount(), p.toMap());
    if (plies.isEmpty())
      insert(0);
    else
      refresh();
    connect(method->before, &QRadioButton::toggled, this, sync);
    sync(method->before->isChecked());
    connect(this, &QTabWidget::currentChanged, this, [this] { refresh(); });
    connect(table, &QTableWidget::cellChanged, this, [this] { refresh(); });
    connect(sym, &QCheckBox::toggled, this, [this] { refresh(); });
    connect(layup, &QLineEdit::textChanged, this, [this] { refresh(); });
    connect(gauss, &QRadioButton::toggled, this, [this](bool on) {
      changing = true;
      for (int i = 0; i < table->rowCount(); ++i) {
        auto item = table->item(i, 3);
        if (item->text() == (on ? "3" : "2"))
          item->setText(on ? "2" : "3");
      }
      changing = false;
      refresh();
    });
  }
  QVariantMap values() const {
    QVariantList list;
    for (int i = 0; i < table->rowCount(); ++i) {
      auto m = qobject_cast<QComboBox *>(table->cellWidget(i, 0));
      auto text = [&](int c) { return table->item(i, c)->text().trimmed(); };
      auto numeric = [&](int c) -> QVariant {
        bool ok = false;
        double v = text(c).toDouble(&ok);
        return ok ? QVariant(v) : QVariant(text(c));
      };
      bool ok = false;
      auto n = text(3).toInt(&ok);
      QVariantMap ply{{"material", m->currentText()},
                      {"thickness", numeric(1)},
                      {"angle", numeric(2)},
                      {"name", text(4)}};
      if (!method->before->isChecked())
        ply["integration_points"] = ok ? QVariant(n) : QVariant(text(3));
      list << ply;
    }
    QVariantMap result{{"type", "ShellSection"},
                       {"cae_section", true},
                       {"plies", list},
                       {"symmetric", sym->isChecked()},
                       {"layup", layup->text().trimmed()}};
    method->apply(result);
    if (!method->before->isChecked())
      result["section_integration"] = gauss->isChecked() ? "GAUSS" : "SIMPSON";
    return result;
  }
};
} // namespace gmp
