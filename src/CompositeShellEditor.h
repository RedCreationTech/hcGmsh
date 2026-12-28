#pragma once
#include "ShellPlies.h"
#include <QButtonGroup>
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
  const bool rotation;
  QVariantMap draft;
  element_thickness::Fields fields;
  QComboBox *picker = new QComboBox;
  std::function<QList<int>(bool, QMap<int, QList<int>> *)> domain;
  QVariantMap selected() const {
    return fields.value(picker->currentData().toString());
  }
  void selectField(const QString &key) {
    QSignalBlocker blocker(picker);
    picker->clear();
    picker->addItem("新建离散场…", "");
    for (auto it = fields.cbegin(); it != fields.cend(); ++it)
      if (element_thickness::angular(it.value()) == rotation)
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
  ThicknessEditor(
      const QVariantMap &original,
      std::function<QList<int>(bool, QMap<int, QList<int>> *)> labels,
      const element_thickness::Fields &available, bool angle = false)
      : rotation(angle), draft(original.value("nodal_thickness").toMap()),
        fields(available), domain(labels) {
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
    mode->setCurrentIndex(
        !draft.empty() ? 2
        : original.contains(rotation ? "element_angle" : "element_thickness")
            ? 1
            : 0);
    selectField(original.value(rotation ? "element_angle" : "element_thickness")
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
      auto ids = domain(byElement, nullptr);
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
      const auto initial = rotation ? original.value("angle", 0).toString()
                           : uniform
                               ? uniform->text()
                               : original.value("thickness", 1).toString();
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
        f->addRow(rotation ? "默认旋转角 (°)" : "默认厚度", fallback);
      }
      f->addRow("位置", new QLabel(byElement ? "单元" : "节点"));
      f->addRow("数据类型",
                new QLabel(rotation                     ? "标量 · 旋转角（度）"
                           : original.contains("angle") ? "标量 · 铺层厚度"
                                                        : "标量 · 总厚度"));
      auto table = new QTableWidget(ids.size(), 2);
      table->setObjectName(rotation    ? "elementAngleData"
                           : byElement ? "elementThicknessData"
                                       : "nodalThicknessData");
      table->setHorizontalHeaderLabels({byElement ? "单元编号" : "节点编号",
                                        rotation    ? "旋转角 °（留空用默认值）"
                                        : byElement ? "厚度（留空用默认值）"
                                                    : "厚度"});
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
              if (!element_thickness::validScalar(fallback->text(), rotation)) {
                note->setText(rotation ? "默认旋转角必须为有限数"
                                       : "默认厚度必须为有限正数");
                fallback->setFocus();
                fallback->selectAll();
                return;
              }
            }
            for (int i = 0; i < table->rowCount(); ++i) {
              const auto key = table->item(i, 0)->text();
              if (byElement && table->item(i, 1)->text().trimmed().isEmpty())
                continue;
              const auto value = table->item(i, 1)->text();
              if (!element_thickness::validScalar(value, rotation)) {
                table->setCurrentCell(i, 1);
                table->setFocus();
                note->setText((byElement ? "单元 " : "节点 ") + key +
                              (rotation ? " 的旋转角必须为有限数"
                                        : " 的厚度必须为有限正数"));
                return;
              }
              next[key] = value.toDouble();
            }
            if (byElement) {
              auto label = name->text().trimmed();
              fields[label.toUpper()] = {
                  {"name", label},
                  {"default", fallback->text().toDouble()},
                  {"overrides", next}};
              if (rotation)
                fields[label.toUpper()]["quantity"] = "ANGLE";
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
  QVariantMap field(const QString &key) const { return fields.value(key); }
  QList<int> elementIds() const { return domain(true, nullptr); }
  QMap<int, QList<int>> connectivity() const {
    QMap<int, QList<int>> result;
    domain(false, &result);
    return result;
  }
  void editPly(const QVariantMap &ply, bool symmetric, bool angle,
               std::function<void(QString, QString)> commit) {
    auto dialog = new QDialog(this);
    dialog->setWindowTitle(angle ? "编辑旋转角" : "编辑厚度");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto form = new QFormLayout(dialog);
    auto selector = new ThicknessEditor(ply, domain, fields, angle);
    selector->mode->hide();
    selector->picker->setObjectName("plyFieldPicker");
    selector->edit->setObjectName("plyFieldEdit");
    auto choices = new QButtonGroup(dialog);
    auto uniform = new QRadioButton(angle ? "均匀" : "指定值");
    choices->addButton(uniform);
    QRadioButton *initialChoice = uniform;
    if (angle) {
      auto presets = new QHBoxLayout;
      form->addRow("预设角度", presets);
      bool valid = false;
      const double previous = ply.value("angle").toDouble(&valid);
      for (int degrees : {0, 45, 90, -45}) {
        auto preset = new QRadioButton(QString::number(degrees) + "°");
        preset->setProperty("degrees", degrees);
        preset->setObjectName("plyAngle" + QString::number(degrees));
        choices->addButton(preset);
        presets->addWidget(preset);
        if (valid && previous == degrees)
          initialChoice = preset;
      }
    }
    uniform->setObjectName("plySpecifyValue");
    auto varying = new QRadioButton(angle ? "离散场" : "分布");
    choices->addButton(varying);
    varying->setObjectName("plyDistribution");
    auto value =
        new QLineEdit(ply.value(angle ? "angle" : "thickness").toString());
    value->setObjectName(angle ? "plyUniformAngle" : "plyUniformThickness");
    if (angle)
      value->setPlaceholderText("旋转角（度）");
    form->addRow(uniform, value);
    form->addRow(varying, selector);
    auto note = new QLabel;
    note->setStyleSheet("color:#ad341a");
    form->addRow(note);
    const bool named = angle && ply.contains("orientation");
    varying->setEnabled(!symmetric && !named);
    if (named)
      note->setText("使用角度分布前请先改回铺层基准方向。");
    else if (symmetric)
      note->setText("使用分布前请先取消对称铺层。");
    auto sync = [=] {
      value->setEnabled(uniform->isChecked());
      selector->setEnabled(varying->isChecked());
    };
    // Keep the scalar field picker visible even when specifying a value.
    const bool initial = selector->element();
    selector->mode->setCurrentIndex(1);
    (initial ? varying : initialChoice)->setChecked(true);
    connect(choices, &QButtonGroup::buttonToggled, dialog, sync);
    sync();
    auto buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto ok = buttons->button(QDialogButtonBox::Ok);
    ok->setText("确定");
    ok->setObjectName(angle ? "plyAngleOk" : "plyThicknessOk");
    auto cancel = buttons->button(QDialogButtonBox::Cancel);
    cancel->setText("取消");
    cancel->setObjectName(angle ? "plyAngleCancel" : "plyThicknessCancel");
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
      if (varying->isChecked()) {
        auto pick = selector->selected();
        if (pick.empty()) {
          note->setText("请选择或创建标量离散场");
          return;
        }
        auto key = pick.value("name").toString().toUpper();
        fields[key] = pick;
        selectField(picker->currentData().toString());
        commit(key, pick.value("default").toString());
      } else {
        if (angle && !uniform->isChecked()) {
          commit({}, choices->checkedButton()->property("degrees").toString());
          dialog->accept();
          return;
        }
        if (!element_thickness::validScalar(value->text(), angle)) {
          note->setText(angle ? "旋转角必须为有限数" : "厚度必须为有限正数");
          value->setFocus();
          return;
        }
        commit({}, value->text().trimmed());
      }
      dialog->accept();
    });
    dialog->open();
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
    for (int id : domain(true, nullptr)) {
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
  QTableWidget *table = new QTableWidget(0, 6);
  QTableWidget *preview = new QTableWidget(0, 6);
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

  // Resolve only the selected element and ply, on demand. The mesh owner
  // supplies the geometric basis so the editor never retains VTK objects.
  std::function<QString(int, const QVariantMap &, double)> sample;
  QLabel *directions = new QLabel;
  void showDirections() {
    directions->clear();
    const auto element = location->currentData(Qt::UserRole + 1).toString();
    const int i = preview->currentRow();
    if (i < 0 || element.isEmpty() || !preview->item(i, 0))
      return;
    const auto ply = preview->item(i, 0)->data(Qt::UserRole).toMap();
    const auto frame = ply.value("orientation", base).toMap();
    if (frame.isEmpty())
      return;
    const auto relative = ply.contains("orientation")
                              ? 0.
                              : element_thickness::at(ply, element, true);
    directions->setText(
        preview->item(i, 0)->text() + " · " +
        shell_plies::systemLabel(frame.value("system").toString()) + " · " +
        sample(element.toInt(), frame, relative));
  }
  using PickFrame =
      std::function<void(QDialog *, QComboBox *, const shell_plies::Frames &)>;
  PickFrame pickFrame;
  shell_plies::Frames frames;
  QVariantMap base;
  QPushButton *basePicker = new QPushButton;
  QString frameLabel(const QVariantMap &frame) const {
    return frame.isEmpty() ? QString("铺层基准")
                           : QString("%1 · %2")
                                 .arg(frame.value("name").toString())
                                 .arg(frame.value("normal_axis").toInt());
  }
  void showBase() {
    basePicker->setToolTip(
        base.isEmpty()
            ? "默认壳面方向"
            : shell_plies::systemLabel(base.value("system").toString()) +
                  " · " + frameLabel(base));
    basePicker->setText(
        base.isEmpty()
            ? "默认方向…"
            : frameLabel(base) +
                  QString(" · %1°…").arg(base.value("rotation").toDouble()));
  }
  void setFrame(int i, const QVariantMap &frame) {
    QSignalBlocker guard(table);
    auto cell = table->item(i, 5);
    cell->setFlags(cell->flags() & ~Qt::ItemIsEditable);
    cell->setData(Qt::UserRole, frame);
    cell->setText(frameLabel(frame));
    cell->setToolTip((frame.isEmpty() ? QString{}
                                      : shell_plies::systemLabel(
                                            frame.value("system").toString()) +
                                            " · ") +
                     frameLabel(frame) + " · 右键编辑坐标系或方向");
  }
  QString unusedName() const {
    for (int n = 1;; ++n) {
      const auto name = "PlyCSYS-" + QString::number(n);
      if (!frames.contains(name.toUpper()) &&
          distribution->field(name.toUpper()).empty())
        return name;
    }
  }
  // Named orientations may be shared across sections. Changing the angle on
  // one row must not rotate any other reference to the imported definition.
  QVariantMap localFrame(QVariantMap frame) {
    const auto key = frame.value("name").toString().toUpper();
    if (frames.contains(key) && frames.value(key) != frame)
      frame["name"] = unusedName();
    frames.insert(frame.value("name").toString().toUpper(), frame);
    return frame;
  }
  void syncRotation(int row) {
    auto frame = table->item(row, 5)->data(Qt::UserRole).toMap();
    if (frame.isEmpty())
      return;
    auto text = table->item(row, 2)->text();
    if (!element_thickness::validScalar(text, true))
      return;
    frame["rotation"] = text.toDouble();
    setFrame(row, localFrame(frame));
  }
  void editFrame(int row, bool withAngle) {
    const bool overall = row < 0;
    const auto current =
        overall ? base : table->item(row, 5)->data(Qt::UserRole).toMap();
    auto dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(overall     ? "编辑铺层方向"
                           : withAngle ? "编辑方向"
                                       : "编辑坐标系");
    auto form = new QFormLayout(dialog);
    auto source = new QComboBox;
    source->setObjectName("plyCsysSource");
    source->addItem(overall ? "默认方向" : "铺层基准方向", "");
    for (auto it = frames.cbegin(); it != frames.cend(); ++it)
      source->addItem(it.value().value("name").toString(), it.key());
    source->addItem("新建直角坐标系…", "+");
    source->addItem("新建柱面坐标系…", "+CYLINDRICAL");
    source->addItem("新建球面坐标系…", "+SPHERICAL");
    source->setCurrentIndex(
        qMax(0, source->findData(current.value("name").toString().toUpper())));
    auto selection = new QHBoxLayout;
    selection->addWidget(source, 1);
    auto pick = new QPushButton("从视口选择…");
    pick->setAutoDefault(false);
    pick->setObjectName("pickPlyCsys");
    pick->setEnabled(!frames.isEmpty());
    pick->setToolTip(frames.isEmpty()
                         ? "请先定义坐标系"
                         : "在视口中选择坐标系，或从基准坐标系列表按名称选择");
    selection->addWidget(pick);
    form->addRow("坐标系", selection);
    connect(pick, &QPushButton::clicked, dialog,
            [=] { pickFrame(dialog, source, frames); });
    auto label = new QLineEdit;
    label->setObjectName("plyCsysName");
    form->addRow("名称", label);
    std::array<QLineEdit *, 3> points;
    QStringList prompts{"点 A（1 轴）", "点 B（1–2 平面）", "原点 C"};
    for (int i = 0; i < 3; ++i) {
      points[i] = new QLineEdit;
      points[i]->setObjectName("plyCsysPoint" + QString::number(i));
      points[i]->setPlaceholderText("X, Y, Z");
      form->addRow(prompts[i], points[i]);
    }
    auto axis = new QComboBox;
    axis->setObjectName("plyCsysAxis");
    axis->addItems({"轴 1", "轴 2", "轴 3"});
    form->addRow("法向轴", axis);
    auto angle = new QLineEdit;
    angle->setObjectName("plyCsysRotation");
    form->addRow("旋转角 (°)", angle);
    auto note = new QLabel;
    note->setObjectName("plyCsysError");
    for (auto input : {label, angle, points[0], points[1], points[2]})
      connect(input, &QLineEdit::textChanged, note, &QLabel::clear);
    connect(axis, &QComboBox::currentIndexChanged, note, &QLabel::clear);
    note->setStyleSheet("color:#ad341a");
    form->addRow(note);
    form->addRow(new QLabel("修改已有方向的轴或角度时将创建独立副本。"));
    auto selectedSystem = [=] {
      const auto key = source->currentData().toString();
      if (key.startsWith('+') && key.size() > 1)
        return key.mid(1);
      return frames.value(key).value("system", "RECTANGULAR").toString();
    };
    auto sync = [=] {
      note->clear();
      const auto key = source->currentData().toString();
      const auto frame = frames.value(key);
      const bool create = key.startsWith('+');
      const auto system = selectedSystem();
      const bool polar = shell_plies::polarSystem(system);
      const bool sphere = system == "SPHERICAL";
      form->setRowVisible(points[2], !polar);
      qobject_cast<QLabel *>(form->labelForField(points[0]))
          ->setText(polar ? (sphere ? "球心 A" : "轴上点 A") : prompts[0]);
      qobject_cast<QLabel *>(form->labelForField(points[1]))
          ->setText(polar ? "极轴点 B" : prompts[1]);
      axis->setItemText(0, polar ? "轴 1 · 径向" : "轴 1");
      axis->setItemText(1, polar ? "轴 2 · 环向" : "轴 2");
      axis->setItemText(2, polar ? (sphere ? "轴 3 · 子午向" : "轴 3 · 轴向")
                                 : "轴 3");
      label->setReadOnly(!create);
      label->setEnabled(!key.isEmpty());
      label->setText(create ? unusedName() : frame.value("name").toString());
      auto xyz =
          frame
              .value("points",
                     polar ? QVariantList{0., 0., 0., 0., 0., 1.}
                           : QVariantList{1., 0., 0., 0., 1., 0., 0., 0., 0.})
              .toList();
      for (int i = 0; i < (polar ? 2 : 3); ++i) {
        QStringList triple;
        for (int j = 0; j < 3; ++j)
          triple << QString::number(xyz.at(i * 3 + j).toDouble(), 'g',
                                    QLocale::FloatingPointShortest);
        points[i]->setText(key.isEmpty() ? "" : triple.join(", "));
        points[i]->setReadOnly(!create);
        points[i]->setEnabled(!key.isEmpty());
      }
      axis->setCurrentIndex(frame.value("normal_axis", polar ? 1 : 3).toInt() -
                            1);
      axis->setEnabled(!key.isEmpty());
      const auto previous =
          overall ? QString("0") : table->item(row, 2)->text();
      angle->setText((withAngle && !frame.isEmpty())
                         ? frame.value("rotation").toString()
                         : previous);
      angle->setEnabled(withAngle && (!overall || !key.isEmpty()));
    };
    connect(source, &QComboBox::currentIndexChanged, dialog, sync);
    sync();
    auto buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto ok = buttons->button(QDialogButtonBox::Ok);
    ok->setText("确定");
    ok->setObjectName("plyCsysOk");
    auto cancel = buttons->button(QDialogButtonBox::Cancel);
    cancel->setText("取消");
    cancel->setObjectName("plyCsysCancel");
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
      const auto key = source->currentData().toString();
      if (!overall &&
          !table->item(row, 2)->data(Qt::UserRole).toString().isEmpty()) {
        note->setText("请先将本层的旋转角改为均匀值。");
        return;
      }
      if (!element_thickness::validScalar(angle->text(), true)) {
        note->setText("请输入有限旋转角");
        angle->setFocus();
        return;
      }
      QVariantMap frame;
      if (!key.isEmpty()) {
        if (!overall && method->before->isChecked()) {
          note->setText("逐层命名方向需要选择分析过程中积分。");
          return;
        }
        const auto name = label->text().trimmed();
        if (key.startsWith('+') &&
            (frames.contains(name.toUpper()) ||
             !distribution->field(name.toUpper()).empty())) {
          note->setText("名称已存在");
          label->setFocus();
          return;
        }
        QVariantList xyz;
        const auto system = selectedSystem();
        for (int i = 0; i < (shell_plies::polarSystem(system) ? 2 : 3); ++i) {
          auto box = points[i];
          const auto parts = box->text().split(',');
          if (parts.size() != 3) {
            note->setText("请按 X, Y, Z 输入三个坐标");
            box->setFocus();
            return;
          }
          for (const auto &part : parts) {
            if (!element_thickness::validScalar(part, true)) {
              note->setText("坐标必须是有限数");
              box->setFocus();
              return;
            }
            xyz << part.toDouble();
          }
        }
        frame = {{"name", name},
                 {"system", system},
                 {"points", xyz},
                 {"normal_axis", axis->currentIndex() + 1},
                 {"rotation", angle->text().toDouble()}};
        auto why = shell_plies::frameError(frame);
        if (!why.isEmpty()) {
          note->setText(why);
          return;
        }
        frame = localFrame(frame);
      }
      if (overall) {
        base = frame;
        showBase();
      } else {
        setFrame(row, frame);
        setPlyCell(table->item(row, 2), {}, angle->text().trimmed());
      }
      refresh();
      dialog->accept();
    });
    dialog->open();
  }
  void setPlyCell(QTableWidgetItem *item, QString key, QString value) {
    const QSignalBlocker guard(table);
    item->setData(Qt::UserRole, key);
    item->setFlags(item->flags().setFlag(Qt::ItemIsEditable, key.isEmpty()));
    item->setText(key.isEmpty()
                      ? value
                      : distribution->field(key).value("name").toString() +
                            " (D)");
    item->setToolTip(key.isEmpty()
                         ? ""
                         : QString(item->column() == 2
                                       ? "默认旋转角 %1° · 右键编辑旋转角"
                                       : "默认厚度 %1 · 右键编辑厚度")
                               .arg(value));
  }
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
    if (p.contains("element_thickness"))
      setPlyCell(table->item(i, 1), element_thickness::key(p),
                 p.value("thickness").toString());
    set(2, "angle", "0");
    if (p.contains("element_angle"))
      setPlyCell(table->item(i, 2), element_thickness::key(p, true),
                 p.value("angle").toString());
    set(3, "integration_points", gauss->isChecked() ? "2" : "3");
    int id = 1;
    if (!p.contains("name"))
      while (
          !table->findItems("Ply-" + QString::number(id), Qt::MatchFixedString)
               .isEmpty())
        ++id;
    set(4, "name", "Ply-" + QString::number(id));
    table->setItem(i, 5, new QTableWidgetItem);
    setFrame(i, p.value("orientation").toMap());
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
    const bool variable = element_thickness::variablePlies(plies);
    for (int col : {1, 2}) {
      bool named =
          std::any_of(plies.cbegin(), plies.cend(), [col](const auto &row) {
            return row.toMap().contains(col == 2 ? "element_angle"
                                                 : "element_thickness");
          });
      table->horizontalHeader()->setSectionResizeMode(
          col, named ? QHeaderView::ResizeToContents : QHeaderView::Stretch);
    }
    sym->setEnabled(!variable);
    sym->setToolTip(variable ? "铺层厚度或旋转角使用离散场时不能自动对称" : "");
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
                        ? QString((distribution->distributed())
                                      ? "%1 层    基准总厚 %2 · 按局部厚度缩放"
                                      : "%1 层    总厚度 %2")
                              .arg(count)
                              .arg(total, 0, 'g', 12)
                        : why);
    status->setStyleSheet(why.isEmpty() ? "color:#12664f" : "color:#ab381c");
    const int selectedRow = preview->currentRow();
    QSignalBlocker previewGuard(preview);
    directions->clear();
    directions->hide();
    preview->setRowCount(0);
    if (!why.isEmpty() || currentIndex() != 1)
      return;
    const QString element = location->currentData(Qt::UserRole + 1).toString();
    double height =
        location->currentIndex() > 0 ? location->currentData().toDouble() : 0;
    const auto weights = element_thickness::localPlies(plies, element);
    double localTotal = 0;
    for (double x : weights)
      localTotal += x;
    if (sym->isChecked())
      localTotal *= 2;
    if (weights.isEmpty() || !element_thickness::positive(localTotal))
      return;
    if (!height)
      height = localTotal;
    double z = -height / 2;
    preview->setRowCount(count);
    for (int i = 0; i < count; ++i) {
      bool mirrored = i >= plies.size();
      auto ply = plies[mirrored ? count - 1 - i : i].toMap();
      const double top =
          z + (weights.at(mirrored ? count - 1 - i : i) / localTotal) * height;
      int row = count - 1 - i, col = 0;
      auto label = ply["name"].toString();
      if (label.isEmpty())
        label = QString::number(mirrored ? count - i : i + 1);
      if (ply.contains("element_thickness"))
        label +=
            " · " +
            ply.value("element_thickness").toMap().value("name").toString();
      for (auto text : QStringList{
               mirrored ? "Sym_" + label : label, ply["material"].toString(),
               QString::number(element_thickness::at(ply, element, true), 'g',
                               12),
               QString::number(z, 'g', 10), QString::number(top, 'g', 10),
               frameLabel(ply.value("orientation", base).toMap())}) {
        auto item = new QTableWidgetItem(text);
        item->setToolTip(text);
        item->setBackground(mirrored ? QColor("#e4f1fb") : QColor("#ecf7f0"));
        preview->setItem(row, col++, item);
      }
      preview->item(row, 0)->setData(Qt::UserRole, ply);
      preview->setVerticalHeaderItem(
          row, new QTableWidgetItem(QString::number(i + 1)));
      z = top;
    }
    if (!element.isEmpty() &&
        (!base.isEmpty() ||
         std::any_of(plies.cbegin(), plies.cend(), [](const auto &p) {
           return p.toMap().contains("orientation");
         }))) {
      directions->show();
      preview->setCurrentCell(
          selectedRow >= 0 && selectedRow < count ? selectedRow : count - 1, 0);
      showDirections();
    }
  }

public:
  CompositeShellEditor(
      QStringList names, const QVariantMap &original, const QString &title,
      ShellIntegrationMethod *mode, ThicknessEditor *field,
      const shell_plies::Frames &library, PickFrame picker,
      std::function<QString(int, const QVariantMap &, double)> probe)
      : materials(names), method(mode), distribution(field),
        sample(std::move(probe)), pickFrame(std::move(picker)), frames(library),
        base(original.value("orientation").toMap()) {
    setObjectName("compositeShellTabs");
    auto page = new QWidget;
    auto f = new QFormLayout(page);
    layup->setObjectName("shellLayupName");
    layup->setText(original.value("layup", title).toString());
    auto identity = new QHBoxLayout;
    identity->addWidget(layup, 1);
    identity->addWidget(new QLabel("铺层方向"));
    basePicker->setObjectName("layupCsys");
    basePicker->setAutoDefault(false);
    showBase();
    identity->addWidget(basePicker);
    f->addRow("铺层名称", identity);
    connect(basePicker, &QPushButton::clicked, this,
            [this] { editFrame(-1, true); });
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
    f->addRow(new QLabel("从底面开始逐层输入。右键编辑厚度、坐标系或旋转角。"));
    table->setObjectName("plyTable");
    table->setHorizontalHeaderLabels(
        {"材料", "厚度", "旋转角 (°)", "积分点", "层名", "坐标系"});
    preview->setObjectName("plyStack");
    preview->setHorizontalHeaderLabels({"层名（顶→底）", "材料", "旋转角 (°)",
                                        "底面位置", "顶面位置", "坐标系"});
    preview->setEditTriggers(QAbstractItemView::NoEditTriggers);
    for (auto t : {table, preview}) {
      t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
      t->verticalHeader()->setDefaultSectionSize(30);
      t->horizontalHeader()->moveSection(5, 2);
      t->horizontalHeader()->setSectionResizeMode(
          5, QHeaderView::ResizeToContents);
      t->setMinimumSize(646, 155);
      t->setSelectionMode(QAbstractItemView::SingleSelection);
    }
    preview->horizontalHeader()->setSectionResizeMode(
        0, QHeaderView::ResizeToContents);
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
              QAction *edit = nullptr;
              const int column = table->columnAt(pos.x());
              const bool angle = column == 2;
              if (i >= 0 && (angle || column == 1)) {
                menu.addSeparator();
                edit = menu.addAction(angle ? "编辑旋转角…" : "编辑厚度…");
                edit->setObjectName(angle ? "editPlyAngle"
                                          : "editPlyThickness");
              }
              QAction *csys = nullptr, *direction = nullptr;
              if (i >= 0 && (column == 5 || angle)) {
                if (column == 5) {
                  menu.addSeparator();
                  csys = menu.addAction("编辑坐标系…");
                  csys->setObjectName("editPlyCsys");
                }
                direction = menu.addAction("编辑方向…");
                direction->setObjectName("editPlyOrientation");
              }
              auto chosen = menu.exec(table->viewport()->mapToGlobal(pos));
              if (chosen && (chosen == csys || chosen == direction))
                editFrame(i, chosen == direction);
              if (edit && chosen == edit) {
                auto ply = values().value("plies").toList().at(i).toMap();
                distribution->editPly(
                    ply, sym->isChecked(), angle,
                    [this, i, column](QString key, QString value) {
                      setPlyCell(table->item(i, column), key, value);
                      if (column == 2)
                        syncRotation(i);
                      if (!key.isEmpty())
                        for (int j = 0; j < table->rowCount(); ++j) {
                          auto cell = table->item(j, column);
                          if (cell->data(Qt::UserRole).toString() == key)
                            setPlyCell(cell, key, value);
                        }
                      refresh();
                    });
              }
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
    directions->setObjectName("plyMaterialAxes");
    directions->setTextFormat(Qt::PlainText);
    directions->setWordWrap(true);
    directions->setTextInteractionFlags(Qt::TextSelectableByMouse);
    directions->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    list->addWidget(directions);
    connect(preview, &QTableWidget::currentCellChanged, this,
            [this] { showDirections(); });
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
        const auto field = distribution->localThickness();
        const auto rows = values().value("plies").toList();
        const bool variable = element_thickness::variablePlies(rows);
        const bool byElement =
            variable || !base.isEmpty() ||
            std::any_of(rows.cbegin(), rows.cend(), [](const auto &p) {
              return p.toMap().contains("orientation");
            });
        const bool nodal =
            distribution->distributed() && !distribution->element();
        location->addItem(variable ? "基准铺层（场默认值）" : "基准铺层");
        auto show = [&](QString label, QString element, double t) {
          if (!t) {
            for (const auto &row : rows)
              t += element_thickness::at(row.toMap(), element);
            if (sym->isChecked())
              t *= 2;
          }
          location->addItem(label + QString(" · 总厚度 %1").arg(t, 0, 'g', 12),
                            t);
          location->setItemData(location->count() - 1, element,
                                Qt::UserRole + 1);
        };
        if (byElement && nodal) {
          auto cells = distribution->connectivity();
          for (auto it = cells.cbegin(); it != cells.cend(); ++it)
            for (int node : it.value())
              if (field.contains(QString::number(node)))
                show(QString("单元 %1 · 节点 %2").arg(it.key()).arg(node),
                     QString::number(it.key()),
                     field.value(QString::number(node)).toDouble());
        } else {
          QList<int> ids;
          if (byElement && !distribution->distributed())
            ids = distribution->elementIds();
          else
            for (auto it = field.cbegin(); it != field.cend(); ++it)
              ids << it.key().toInt();
          std::sort(ids.begin(), ids.end());
          for (int id : ids)
            show(QString(nodal ? "节点 %1" : "单元 %1").arg(id),
                 nodal ? QString() : QString::number(id),
                 field.value(QString::number(id)).toDouble());
        }
        location->setVisible(location->count() > 1);
      }
      refresh();
    });
    connect(location, &QComboBox::currentIndexChanged, this,
            [this] { refresh(); });
    connect(table, &QTableWidget::cellChanged, this, [this](int row, int col) {
      if (changing)
        return;
      if (col == 2)
        syncRotation(row);
      refresh();
    });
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
      const auto frame = table->item(i, 5)->data(Qt::UserRole).toMap();
      if (!frame.empty())
        ply["orientation"] = frame;
      for (int col : {1, 2}) {
        auto key = table->item(i, col)->data(Qt::UserRole).toString();
        if (key.isEmpty())
          continue;
        const auto field = distribution->field(key);
        ply[col == 2 ? "element_angle" : "element_thickness"] = field;
        ply[col == 2 ? "angle" : "thickness"] = field.value("default");
      }
      if (!method->before->isChecked())
        ply["integration_points"] = ok ? QVariant(n) : QVariant(text(3));
      list << ply;
    }
    QVariantMap result{{"type", "ShellSection"},
                       {"cae_section", true},
                       {"plies", list},
                       {"symmetric", sym->isChecked()},
                       {"layup", layup->text().trimmed()}};
    if (!base.isEmpty())
      result["orientation"] = base;
    method->apply(result);
    distribution->apply(result);
    if (!method->before->isChecked())
      result["section_integration"] = gauss->isChecked() ? "GAUSS" : "SIMPSON";
    return result;
  }
};
} // namespace gmp
