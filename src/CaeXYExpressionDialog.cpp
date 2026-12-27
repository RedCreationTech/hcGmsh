#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeXYOperation.h"
#include "CaeXYProcessing.h"
#include "CaeXYWorkspace.h"
#include "gmp/MainWindow.h"
#include <QtWidgets>

namespace gmp {
void CaeXYWorkspace::preview(
    const QMap<QString, xy::Series> &draft, const QStringList &order,
    const QMap<QString, history::ComplexSamples> &live) {
  QStringList names;
  int number = 0;
  for (const auto &key : order) {
    QString name;
    do {
      name = "Temp-" + QString::number(++number);
    } while (curves.contains(name));
    auto series = draft.value(key);
    series.temporary = true;
    curves.insert(name, series);
    if (live.contains(key))
      liveComplex.insert(name, live.value(key));
    names << name;
  }
  plot(names);
}

void CaeXYWorkspace::saveXY(QDialog *parent,
                            const QMap<QString, xy::Series> &draft,
                            const QStringList &order, bool history) {
  auto d = new QDialog(parent);
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setWindowTitle("XY 数据另存为");
  d->setMinimumWidth(365);
  auto form = new QFormLayout(d);
  auto name = new QLineEdit(nextName());
  name->setObjectName("xySaveName");
  auto operation = new QComboBox;
  operation->setObjectName("xySaveOperation");
  operation->addItem("保持原样");
  if (history) {
    auto variables = new QLabel(order.join("，"));
    variables->setTextFormat(Qt::PlainText);
    variables->setWordWrap(true);
    form->addRow("运算顺序", variables);
    operation->addItems(xy::saveOperators(order.size()));
    form->addRow("保存运算", operation);
  }
  auto enabled = [=] {
    name->setEnabled(order.size() == 1 || operation->currentIndex() != 0);
  };
  connect(operation, &QComboBox::currentIndexChanged, d, enabled);
  enabled();
  form->addRow("名称", name);
  auto plotNow = new QCheckBox("确定时绘制曲线");
  plotNow->setObjectName("xySavePlot");
  form->addRow(plotNow);
  auto msg = new QLabel;
  msg->setObjectName("xySaveError");
  msg->setWordWrap(true);
  msg->setTextFormat(Qt::PlainText);
  msg->setStyleSheet("color:#a02b1d");
  form->addRow(msg);
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  form->addRow(buttons);
  auto ok = buttons->button(QDialogButtonBox::Ok);
  ok->setObjectName("xySaveOK");
  ok->setText("确定");
  auto cancel = buttons->button(QDialogButtonBox::Cancel);
  cancel->setText("取消");
  cancel->setObjectName("xySaveCancel");
  connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::reject);
  connect(buttons, &QDialogButtonBox::accepted, d, [=] {
    QMap<QString, xy::Series> pending;
    auto keys = order;
    if (!name->isEnabled())
      pending = draft;
    else {
      auto key = name->text().trimmed();
      if (key.isEmpty()) {
        msg->setText("请输入名称");
        return;
      }
      auto data = draft.value(order.first());
      if (operation->currentIndex()) {
        QStringList args;
        for (auto arg : order)
          args << xy::quoteName(arg);
        auto text = operation->currentText();
        if (text.startsWith("linearize("))
          text.replace("(X,", "(" + args.first() + ",");
        else
          text += "(" + args.join(",") + ")";
        auto why = xy::evaluate(text, draft, data);
        if (!why.isEmpty()) {
          msg->setText(why);
          return;
        }
      }
      pending.insert(key, data);
      keys = QStringList{key};
    }
    for (const auto &key : keys) {
      if (curves.contains(key)) {
        msg->setText("名称已存在，请换一个名称或先重命名已有数据。");
        return;
      }
    }
    curves.insert(pending);
    sync(keys);
    if (plotNow->isChecked())
      plot(keys);
    if (auto info = parent->findChild<QLabel *>(
            history ? "historyMessage" : "xyExpressionMessage"))
      info->setText("已保存 " + keys.join("，"));
    d->accept();
  });
  d->open();
  name->selectAll();
}

void CaeXYWorkspace::updateOperands() {
  if (!operationDialog)
    return;
  auto list = operationDialog->findChild<QListWidget *>("xyOperands");
  list->clear();
  for (auto it = curves.cbegin(); it != curves.cend(); ++it) {
    if (it->temporary)
      continue;
    auto item = new QListWidgetItem(it.key(), list);
    item->setToolTip(it->xLabel + " / " + it->yLabel);
  }
}

void CaeXYWorkspace::operate() {
  if (operationDialog) {
    operationDialog->raise();
    return;
  }
  auto d = new QDialog(host, Qt::Tool);
  operationDialog = d;
  d->setWindowTitle("对 XY 数据进行运算");
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->resize(546, 400);
  auto layout = new QVBoxLayout(d);
  auto input = new QPlainTextEdit;
  input->setObjectName("xyExpression");
  input->setMaximumHeight(74);
  layout->addWidget(input);
  auto area = new QGridLayout;
  layout->addLayout(area, 1);
  auto left = new QListWidget;
  left->setObjectName("xyOperands");
  left->setSelectionMode(QAbstractItemView::ExtendedSelection);
  auto right = new QListWidget;
  right->setObjectName("xyOperators");
  right->addItems(xy::operators());
  const QMap<QString, QString> tips{
      {"fit", "默认线性最小二乘，2 点。样条示例  fit(X, "
              "typeOfFit=SPLINE_INTERPOLATION, numFitPoints=100)"},
      {"interpolate", "默认以最小间距做二次插值。可选 LINEAR 或 "
                      "CUBIC_SPLINE。示例  interpolate(X, xIncrement=0.5, "
                      "interpolation=CUBIC_SPLINE, startslope=0, endslope=0)"},
      {"linearize", "要求 X 等间距，输出首尾两个点"},
      {"smooth", "移动平均，默认每侧 2 点"},
      {"smooth2", "指数移动平均，系数 0 至 1，默认 0.75"},
      {"truncate",
       "示例  truncate(X, 5, startX=1, truncOrder=2, truncTol=0.005)。阶数 1 "
       "保留原始点，2 线性补点，3 样条补点"}};
  for (int i = 0; i < right->count(); ++i) {
    auto item = right->item(i);
    auto key = item->text().section('(', 0, 0);
    if (!xy::filterArguments().contains(key)) {
      item->setToolTip(tips.value(key));
      continue;
    }
    auto args = xy::filterArguments().value(key);
    int count = key.startsWith("chebyshev") ? 2 : 1;
    QString hint = key == "decimateFilter"
                       ? "先低通再抽点。抽取倍数至少 2，截止因子默认 3。"
                   : args.first() == "timeScaleFactor"
                       ? "输入时间比例因子，例如毫秒使用 0.001。"
                       : "输入截止频率，须低于采样率的一半。";
    item->setToolTip(hint + "\n必填  " + args.mid(0, count).join(", ") +
                     "\n可选  " + args.mid(count).join(", "));
  }
  area->addWidget(new QLabel("XY 数据"), 0, 0);
  area->addWidget(new QLabel("运算符"), 0, 1);
  area->addWidget(left, 1, 0);
  area->addWidget(right, 1, 1);
  auto add = new QPushButton("添加到表达式");
  add->setObjectName("xyAddToExpression");
  area->addWidget(add, 2, 0);
  auto clear = new QPushButton("清空表达式");
  clear->setObjectName("xyClearExpression");
  area->addWidget(clear, 2, 1);
  auto msg = new QLabel;
  msg->setObjectName("xyExpressionMessage");
  msg->setTextFormat(Qt::PlainText);
  msg->setWordWrap(true);
  layout->addWidget(msg);
  auto actions = new QHBoxLayout;
  layout->addLayout(actions);
  auto button = [&](QString title, QString key) {
    auto b = new QPushButton(title);
    b->setObjectName(key);
    b->setAutoDefault(false);
    actions->addWidget(b);
    return b;
  };
  auto plotExpression = button("绘制表达式", "xyPlotExpression");
  auto save = button("另存为…", "xySaveExpression");
  auto cancel = button("取消", "xyExpressionCancel");
  connect(cancel, &QPushButton::clicked, d, &QDialog::reject);
  connect(clear, &QPushButton::clicked, input, &QPlainTextEdit::clear);
  connect(input, &QPlainTextEdit::textChanged, msg, &QLabel::clear);
  connect(right, &QListWidget::itemClicked, d, [=](QListWidgetItem *item) {
    auto text = item->text();
    auto c = input->textCursor();
    if (text.contains('(')) {
      auto selected = c.selectedText();
      QString suffix =
          text.startsWith("linearize(") ? text.mid(text.indexOf(',')) : ")";
      if (text.contains("Filter("))
        suffix = text.startsWith("chebyshev") ? ", , )" : ", )";
      c.insertText(text.section('(', 0, 0) + "(" + selected + suffix);
      c.movePosition(QTextCursor::Left, QTextCursor::MoveAnchor, suffix.size());
    } else
      c.insertText(text);
    input->setTextCursor(c);
    input->setFocus();
  });
  // Track click order independently of the alphabetical display order.
  auto order = std::make_shared<QStringList>();
  connect(left, &QListWidget::itemSelectionChanged, d, [=] {
    QStringList selected;
    for (auto item : left->selectedItems())
      selected << item->text();
    order->removeIf([&](QString name) { return !selected.contains(name); });
    for (auto key : selected)
      if (!order->contains(key))
        *order << key;
    add->setEnabled(!order->empty());
  });
  add->setEnabled(false);
  connect(add, &QPushButton::clicked, d, [=] {
    QStringList keys;
    for (const auto &name : std::as_const(*order))
      keys << xy::quoteName(name);
    input->insertPlainText(keys.join(","));
    input->setFocus();
  });
  connect(left, &QListWidget::itemDoubleClicked, d, [=](QListWidgetItem *item) {
    input->insertPlainText(xy::quoteName(item->text()));
    input->setFocus();
  });
  auto evaluate = [=](bool previewOnly) {
    xy::Series series;
    auto error = xy::evaluate(input->toPlainText(), curves, series);
    if (!error.isEmpty()) {
      msg->setText(error);
      return;
    }
    QMap<QString, xy::Series> result{{"XY", series}};
    if (previewOnly) {
      preview(result, {"XY"});
      msg->setText(QString("已绘制 %1 个点").arg(series.points.size()));
    } else
      saveXY(d, result, {"XY"}, false);
  };
  connect(plotExpression, &QPushButton::clicked, d, [=] { evaluate(true); });
  connect(save, &QPushButton::clicked, d, [=] { evaluate(false); });
  connect(host->module_tabs_, &QTabBar::currentChanged, d, [=](int tab) {
    if (tab != 11 && tab != 12)
      d->reject();
  });
  updateOperands();
  d->show();
}
} // namespace gmp
#endif
