#pragma once
#include "ShellPlies.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTableWidget>
#include <algorithm>
#include <functional>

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
// The field belongs to the section draft. Accepting the field dialog
// must not modify the document until the outer section is committed.
class ThicknessEditor final : public QWidget {
  QVariantMap draft;
  element_thickness::Fields fields;
  QComboBox *picker = new QComboBox;
  std::function<QList<int>(bool)> domain;
  QVariantMap selected() const {
    return fields.value(picker->currentData().toString());
  }
  void selectField(const QString &key) {
    QSignalBlocker blocker(picker);
    picker->clear();
    picker->addItem("新建离散场…", "");
    for (auto it = fields.cbegin(); it != fields.cend(); ++it)
      picker->addItem(it.value().value("name").toString() + " (D)", it.key());
    picker->setCurrentIndex(qMax(0, picker->findData(key)));
    updateLabel();
  }
  QPushButton *edit = new QPushButton;
  void updateLabel() {
    picker->setVisible(element());
    edit->setVisible(distributed());
    if (element()) {
      edit->setText(picker->currentIndex() > 0 ? "编辑…" : "创建…");
      return;
    }
    edit->setText(
        draft.empty()
            ? "创建离散场…"
            : QString("编辑离散场 (D) · %1 个节点…").arg(draft.size()));
  }

public:
  QComboBox *mode = new QComboBox;
  ThicknessEditor(const QVariantMap &original,
                  std::function<QList<int>(bool)> labels,
                  const element_thickness::Fields &available)
      : draft(original.value("nodal_thickness").toMap()), fields(available),
        domain(labels) {
    auto line = new QHBoxLayout(this);
    line->setContentsMargins(0, 0, 0, 0);
    line->addWidget(mode);
    picker->setObjectName("elementFieldPicker");
    line->addWidget(picker);
    line->addWidget(edit);
    mode->addItems({"均匀", "单元分布", "节点分布"});
    mode->setObjectName("thicknessDistribution");
    edit->setObjectName("editThicknessField");
    edit->setAutoDefault(false);
    mode->setCurrentIndex(!draft.empty()                           ? 2
                          : original.contains("element_thickness") ? 1
                                                                   : 0);
    selectField(original.value("element_thickness")
                    .toMap()
                    .value("name")
                    .toString()
                    .toUpper());
    connect(picker, &QComboBox::currentIndexChanged, this,
            [this] { updateLabel(); });
    connect(mode, &QComboBox::currentIndexChanged, this, [this] {
      updateLabel();
      window()->adjustSize();
    });
    connect(edit, &QPushButton::clicked, this, [this, original] {
      const bool byElement = element();
      const auto current = selected();
      const auto overrides =
          byElement ? current.value("overrides").toMap() : draft;
      auto ids = domain(byElement);
      if (byElement || ids.empty()) {
        QSet<int> merged(ids.cbegin(), ids.cend());
        for (auto it = overrides.cbegin(); it != overrides.cend(); ++it)
          merged.insert(it.key().toInt());
        ids = merged.values();
      }
      std::sort(ids.begin(), ids.end());
      auto dialog = new QDialog(this);
      dialog->setAttribute(Qt::WA_DeleteOnClose);
      dialog->setWindowTitle("编辑离散场");
      auto f = new QFormLayout(dialog);
      auto uniform = window()->findChild<QLineEdit *>("sectionSize");
      const auto initial =
          uniform ? uniform->text() : original.value("thickness", 1).toString();
      QLineEdit *name = nullptr, *fallback = nullptr;
      if (byElement) {
        int serial = 1;
        while (fields.contains("FIELD-" + QString::number(serial)))
          ++serial;
        name = new QLineEdit(
            current.value("name", "Field-" + QString::number(serial))
                .toString());
        name->setObjectName("elementFieldName");
        name->setReadOnly(!current.empty());
        f->addRow("名称", name);
        fallback = new QLineEdit(current.value("default", initial).toString());
        fallback->setObjectName("elementDefault");
        f->addRow("默认厚度", fallback);
      }
      f->addRow("位置", new QLabel(byElement ? "单元" : "节点"));
      f->addRow("数据类型", new QLabel("标量 · 总厚度"));
      auto table = new QTableWidget(ids.size(), 2);
      table->setObjectName(byElement ? "elementThicknessData"
                                     : "nodalThicknessData");
      table->setHorizontalHeaderLabels(
          {byElement ? "单元编号" : "节点编号",
           byElement ? "厚度（留空用默认值）" : "厚度"});
      table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
      table->verticalHeader()->hide();
      table->setMinimumSize(335, 245);
      for (int i = 0; i < ids.size(); ++i) {
        auto key = QString::number(ids[i]);
        auto label = new QTableWidgetItem(key);
        label->setFlags(label->flags() & ~Qt::ItemIsEditable);
        table->setItem(i, 0, label);
        auto value = overrides.value(key, byElement ? QString{} : initial);
        table->setItem(i, 1, new QTableWidgetItem(value.toString()));
      }
      f->addRow(table);
      if (byElement && !current.empty())
        f->addRow(new QLabel("确认截面后，引用此场的所有截面将同步更新。"));
      auto note = new QLabel;
      note->setStyleSheet("color:#ad341a");
      note->setObjectName("nodalThicknessError");
      f->addRow(note);
      auto buttons =
          new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
      auto ok = buttons->button(QDialogButtonBox::Ok);
      ok->setObjectName("thicknessFieldOk");
      ok->setText("确定");
      buttons->button(QDialogButtonBox::Cancel)->setText("取消");
      if (ids.empty() && !byElement) {
        note->setText("请先将截面指派到已导入的壳或膜网格。");
        ok->setEnabled(false);
      }
      f->addRow(buttons);
      connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
      connect(
          buttons, &QDialogButtonBox::accepted, dialog,
          [this, dialog, table, note, byElement, name, fallback, current] {
            QVariantMap next;
            if (byElement) {
              const auto label = name->text().trimmed();
              if (!element_thickness::validName(label) ||
                  (current.empty() && fields.contains(label.toUpper()))) {
                note->setText("场名称无效或重复");
                name->setFocus();
                return;
              }
              if (!element_thickness::positive(fallback->text().toDouble())) {
                note->setText("默认厚度必须为有限正数");
                fallback->setFocus();
                fallback->selectAll();
                return;
              }
            }
            for (int i = 0; i < table->rowCount(); ++i) {
              const auto key = table->item(i, 0)->text();
              if (byElement && table->item(i, 1)->text().trimmed().isEmpty())
                continue;
              double value = table->item(i, 1)->text().toDouble();
              if (!(value > 0) || !std::isfinite(value)) {
                table->setCurrentCell(i, 1);
                table->setFocus();
                note->setText((byElement ? "单元 " : "节点 ") + key +
                              " 的厚度必须为有限正数");
                return;
              }
              next[key] = value;
            }
            if (byElement) {
              auto label = name->text().trimmed();
              fields[label.toUpper()] = {
                  {"name", label},
                  {"default", fallback->text().toDouble()},
                  {"overrides", next}};
              selectField(label.toUpper());
            } else {
              draft = next;
              updateLabel();
            }
            dialog->accept();
          });
      dialog->open();
    });
  }
  bool distributed() const { return mode->currentIndex() != 0; }
  bool element() const { return mode->currentIndex() == 1; }
  QVariantMap localThickness() const {
    if (!distributed())
      return {};
    if (!element())
      return draft;
    const auto field = selected();
    if (field.empty())
      return {};
    auto values = field.value("overrides").toMap();
    QVariantMap result;
    for (int id : domain(true)) {
      const auto key = QString::number(id);
      result[key] = values.value(key, field.value("default"));
    }
    return result;
  }
  void apply(QVariantMap &values) const {
    if (element())
      values["element_thickness"] = selected();
    else if (distributed())
      values["nodal_thickness"] = draft;
  }
};
class CompositeShellEditor final : public QTabWidget {
  QTableWidget *table = new QTableWidget(0, 5);
  QTableWidget *preview = new QTableWidget(0, 5);
  QComboBox *location = new QComboBox;
  QLineEdit *layup = new QLineEdit;
  QCheckBox *sym = new QCheckBox("对称铺层");
  QRadioButton *gauss = new QRadioButton("高斯");
  QLabel *status = new QLabel;
  QStringList materials;
  bool changing = false;
  QString lastIssue;
  ShellIntegrationMethod *method;
  ThicknessEditor *distribution;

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
    status->setText(why.isEmpty()
                        ? QString(distribution->distributed()
                                      ? "%1 层    基准总厚 %2 · 按局部厚度缩放"
                                      : "%1 层    总厚度 %2")
                              .arg(count)
                              .arg(total, 0, 'g', 12)
                        : why);
    status->setStyleSheet(why.isEmpty() ? "color:#12664f" : "color:#ab381c");
    preview->setRowCount(0);
    if (!why.isEmpty() || currentIndex() != 1)
      return;
    const double height = location->currentIndex() > 0
                              ? location->currentData().toDouble()
                              : total;
    double z = -height / 2;
    preview->setRowCount(count);
    for (int i = 0; i < count; ++i) {
      bool mirrored = i >= plies.size();
      auto ply = plies[mirrored ? count - 1 - i : i].toMap();
      const double top = z + (ply["thickness"].toDouble() / total) * height;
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
                       const QString &title, ShellIntegrationMethod *mode,
                       ThicknessEditor *field)
      : materials(names), method(mode), distribution(field) {
    setObjectName("compositeShellTabs");
    auto page = new QWidget;
    auto f = new QFormLayout(page);
    layup->setObjectName("shellLayupName");
    layup->setText(original.value("layup", title).toString());
    f->addRow("铺层名称", layup);
    f->addRow("壳厚度", distribution);
    connect(distribution->mode, &QComboBox::currentIndexChanged, this,
            [this] { refresh(); });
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
    auto stack = new QWidget;
    auto list = new QVBoxLayout(stack);
    location->setObjectName("stackThicknessNode");
    list->addWidget(location);
    list->addWidget(preview);
    addTab(stack, "铺层堆叠");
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
    connect(this, &QTabWidget::currentChanged, this, [this](int index) {
      if (index == 1) {
        const QSignalBlocker guard(location);
        location->clear();
        auto field = distribution->localThickness();
        location->setVisible(!field.empty());
        location->addItem("基准铺层");
        QList<int> ids;
        for (auto it = field.cbegin(); it != field.cend(); ++it)
          ids << it.key().toInt();
        std::sort(ids.begin(), ids.end());
        for (int id : ids) {
          const auto t = field.value(QString::number(id)).toDouble();
          location->addItem(QString(distribution->element()
                                        ? "单元 %1 · 总厚度 %2"
                                        : "节点 %1 · 总厚度 %2")
                                .arg(id)
                                .arg(t, 0, 'g', 12),
                            t);
        }
      }
      refresh();
    });
    connect(location, &QComboBox::currentIndexChanged, this,
            [this] { refresh(); });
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
    distribution->apply(result);
    if (!method->before->isChecked())
      result["section_integration"] = gauss->isChecked() ? "GAUSS" : "SIMPSON";
    return result;
  }
};
} // namespace gmp
