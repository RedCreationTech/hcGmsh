#pragma once
#include <QtWidgets>

namespace gmp {
// The library belongs to the active model. Only membership is serialized,
// never temporary picks, undo stacks or the solver's selection sets.
inline void displaySetControls(QVBoxLayout *layout, QJsonObject &library,
                               QString scope,
                               std::function<QJsonObject()> capture,
                               std::function<bool(QJsonObject)> apply,
                               std::function<void(QString)> notify,
                               std::function<void()> dirty) {
  auto name = new QComboBox;
  name->setObjectName("displayGroupName");
  name->setEditable(true);
  name->setInsertPolicy(QComboBox::NoInsert);
  name->lineEdit()->setMaxLength(80);
  name->lineEdit()->setPlaceholderText("输入新名称或选择已有显示组");
  name->addItems(library.value(scope).toObject().keys());
  name->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  auto form = new QFormLayout;
  form->addRow("显示组", name);
  layout->addLayout(form);
  auto line = new QHBoxLayout;
  layout->addLayout(line);
  auto action = [&](QString label, QString key, auto run) {
    auto b = new QPushButton(label);
    b->setAutoDefault(false);
    b->setObjectName(key);
    b->setEnabled(!scope.isEmpty());
    line->addWidget(b);
    QObject::connect(b, &QPushButton::clicked, name, [=, &library] {
      auto id = name->currentText().trimmed();
      if (id.isEmpty())
        return notify("请输入显示组名称");
      run(id, library.value(scope).toObject());
    });
  };
  action("另存为…", "groupSaveAs", [=, &library](QString id, QJsonObject sets) {
    if (sets.contains(id))
      return notify("显示组已存在，请输入新名称");
    auto record = capture();
    if (record["ids"].toArray().isEmpty())
      return notify("当前没有可见对象，请先显示对象");
    sets.insert(id, record);
    library.insert(scope, sets);
    name->addItem(id);
    name->setCurrentIndex(name->count() - 1);
    dirty();
    notify("已保存当前可见对象 · " + id);
  });
  action("应用", "groupApply", [=](QString id, QJsonObject sets) {
    if (!sets.contains(id))
      return notify("请先选择已有显示组");
    if (!apply(sets.value(id).toObject()))
      return notify("显示组对象已失效，请重新选择");
    notify("已应用 · " + id);
  });
  action("删除", "groupDelete", [=, &library](QString id, QJsonObject sets) {
    if (!sets.contains(id))
      return notify("请先选择已有显示组");
    sets.remove(id);
    if (sets.isEmpty())
      library.remove(scope);
    else
      library.insert(scope, sets);
    name->removeItem(name->findText(id));
    dirty();
    notify("已删除显示组 · " + id);
  });
}
} // namespace gmp
