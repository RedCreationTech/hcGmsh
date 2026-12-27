#pragma once
#include "PlasticKeywords.h"
#include <QtWidgets>
namespace gmp {
class PlasticKeywordEditor final : public QWidget {
  QLabel *message;
  void hint() {
    message->setText(
        "材料塑性 · 应力单位 "
        "Pa　　青色为修改的块，蓝色为插入的块。每块仅含一张关键字卡。");
  }
  QScrollArea *scroll = new QScrollArea;
  QVBoxLayout *stack;
  QPushButton *add = new QPushButton("下方插入"),
              *remove = new QPushButton("移除"),
              *restore = new QPushButton("放弃编辑"),
              *reset = new QPushButton("放弃全部编辑");
  QMap<QString, QVariantMap> source;
  QPlainTextEdit *active = nullptr;
  void select(QPlainTextEdit *e) {
    active = e;
    add->setEnabled(e);
    bool added = e && e->property("added").toBool();
    remove->setEnabled(added);
    restore->setEnabled(e && !added &&
                        e->toPlainText() != e->property("original").toString());
  }
  bool eventFilter(QObject *obj, QEvent *event) override {
    if (event->type() == QEvent::FocusIn)
      select(qobject_cast<QPlainTextEdit *>(obj));
    return QWidget::eventFilter(obj, event);
  }
  QPlainTextEdit *insert(int pos, QString name, QString text,
                         QString original) {
    auto e = new QPlainTextEdit(text);
    e->setObjectName("keywordBlock");
    e->setProperty("material", name);
    e->setProperty("original", original);
    e->setProperty("added", original.isEmpty());
    e->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    e->setLineWrapMode(QPlainTextEdit::NoWrap);
    e->installEventFilter(this);
    stack->insertWidget(pos, e);
    auto update = [=] {
      hint();
      auto color = original.isEmpty()             ? "#164cdf"
                   : e->toPlainText() == original ? "#202020"
                                                  : "#007e93";
      e->setStyleSheet(
          QString("QPlainTextEdit {background:white;color:%1;border:1px solid "
                  "#b9c7d6;} QPlainTextEdit:focus{border:2px solid #4289bf;}")
              .arg(color));
      e->setFixedHeight(
          qBound(3, e->blockCount(), 9) * e->fontMetrics().lineSpacing() + 31);
      if (e == active)
        select(e);
    };
    connect(e, &QPlainTextEdit::textChanged, this, update);
    update();
    return e;
  }
  void populate(bool discard) {
    hint();
    select(nullptr);
    while (stack->count()) {
      auto item = stack->takeAt(0);
      delete item->widget();
      delete item;
    }
    QPlainTextEdit *first = nullptr;
    for (auto it = source.cbegin(); it != source.cend(); ++it) {
      auto title = new QLabel("*MATERIAL, NAME=" + it.key());
      title->setTextFormat(Qt::PlainText);
      title->setStyleSheet("background:#edf1f6;padding:4px;color:#354862");
      stack->addWidget(title);
      auto base = PlasticKeywords::base(it.value());
      auto draft = discard ? base : PlasticKeywords::blocks(it.value());
      for (auto text : draft) {
        QString original;
        for (int j = 0; j < base.size(); ++j)
          if (PlasticKeywords::card(base[j]) == PlasticKeywords::card(text)) {
            original = base.takeAt(j);
            break;
          }
        auto e = insert(stack->count(), it.key(), text, original);
        if (!first)
          first = e;
      }
    }
    stack->addStretch();
    select(first);
    if (first)
      first->setFocus();
    scroll->verticalScrollBar()->setValue(0);
  }

public:
  PlasticKeywordEditor(QMap<QString, QVariantMap> data, QLabel *status)
      : message(status), source(std::move(data)) {
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto body = new QWidget;
    stack = new QVBoxLayout(body);
    stack->setContentsMargins(4, 4, 4, 4);
    stack->setSpacing(3);
    scroll->setWidgetResizable(true);
    scroll->setWidget(body);
    scroll->setFixedHeight(306);
    layout->addWidget(scroll);
    auto buttons = new QHBoxLayout;
    layout->addLayout(buttons);
    add->setObjectName("keywordAdd");
    remove->setObjectName("keywordRemove");
    restore->setObjectName("keywordDiscard");
    reset->setObjectName("keywordReset");
    for (auto b : {add, remove, restore, reset}) {
      buttons->addWidget(b);
      b->setAutoDefault(false);
    }
    buttons->addStretch();
    connect(add, &QPushButton::clicked, this, [this] {
      auto e = insert(stack->indexOf(active) + 1,
                      active->property("material").toString(), {}, {});
      select(e);
      e->setFocus();
      QTimer::singleShot(0, e, [this, e] { scroll->ensureWidgetVisible(e); });
    });
    connect(remove, &QPushButton::clicked, this, [this] {
      hint();
      auto old = active;
      int pos = stack->indexOf(old);
      stack->removeWidget(old);
      old->hide();
      old->deleteLater();
      select(qobject_cast<QPlainTextEdit *>(stack->itemAt(pos - 1)->widget()));
      if (active)
        active->setFocus();
    });
    connect(restore, &QPushButton::clicked, this, [this] {
      active->setPlainText(active->property("original").toString());
      active->setFocus();
    });
    connect(reset, &QPushButton::clicked, this, [this] { populate(true); });
    populate(false);
  }
  QString changes(QMap<QString, QVariantMap> &out) const {
    QMap<QString, QStringList> texts;
    for (int i = 0; i < stack->count(); ++i) {
      auto e = qobject_cast<QPlainTextEdit *>(stack->itemAt(i)->widget());
      if (!e)
        continue;
      auto name = e->property("material").toString();
      auto block = e->toPlainText().trimmed();
      if (!e->property("added").toBool() &&
          PlasticKeywords::card(block) !=
              PlasticKeywords::card(e->property("original").toString()))
        return name + " · 不能更换生成块的关键字类型";
      texts[name] << block;
    }
    for (auto it = source.cbegin(); it != source.cend(); ++it) {
      if (texts.value(it.key()) == PlasticKeywords::blocks(it.value()))
        continue;
      QVariantMap result;
      auto why =
          PlasticKeywords::parse(texts.value(it.key()), it.value(), result);
      if (!why.isEmpty())
        return it.key() + " · " + why;
      if (result != it.value())
        out.insert(it.key(), result);
    }
    return {};
  }
};
} // namespace gmp
