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
  using Materials = QMap<QString, QVariantMap>;
  using Texts = QMap<QString, QStringList>;
  Materials source;
  struct Block {
    QString name, text, original;
  };
  // Additions stay in their current buffer until the editor reopens.
  static constexpr int pageSize = 12;
  QList<QList<Block>> pages;
  int page = -1;
  QSpinBox *number = new QSpinBox;
  QPushButton *first = new QPushButton("|<<"), *last = new QPushButton(">>|");
  void storePage() {
    if (page < 0)
      return;
    auto &rows = pages[page];
    rows.clear();
    for (int i = 0; i < stack->count(); ++i) {
      auto e = qobject_cast<QPlainTextEdit *>(stack->itemAt(i)->widget());
      if (e)
        rows.append(Block{e->property("material").toString(), e->toPlainText(),
                          e->property("original").toString()});
    }
  }
  void switchPage(int index, int focus = 0) {
    if (index != page) {
      storePage();
      page = index;
      render();
    }
    int pos = 0;
    for (int i = 0; i < stack->count(); ++i) {
      auto e = qobject_cast<QPlainTextEdit *>(stack->itemAt(i)->widget());
      if (e && pos++ == focus) {
        select(e);
        e->setFocus();
        QTimer::singleShot(0, e, [this, e] { scroll->ensureWidgetVisible(e); });
        break;
      }
    }
  }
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
      auto color = PlasticKeywords::conflict(e->toPlainText()) ? "#a23018"
                   : original.isEmpty()                        ? "#164cdf"
                   : e->toPlainText() == original              ? "#202020"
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
  void render() {
    hint();
    select(nullptr);
    while (stack->count()) {
      auto item = stack->takeAt(0);
      delete item->widget();
      delete item;
    }
    QSignalBlocker guard(number);
    number->setRange(1, pages.size());
    number->setSuffix(" / " + QString::number(pages.size()));
    number->setValue(page + 1);
    first->setEnabled(page > 0);
    last->setEnabled(page + 1 < pages.size());
    QString name;
    bool warning = false;
    for (const auto &block : pages.at(page)) {
      if (block.name != name) {
        name = block.name;
        auto title = new QLabel("*MATERIAL, NAME=" + name);
        title->setTextFormat(Qt::PlainText);
        title->setStyleSheet("background:#edf1f6;padding:4px;color:#354862");
        stack->addWidget(title);
      }
      insert(stack->count(), name, block.text, block.original);
      warning |= PlasticKeywords::conflict(block.text);
    }
    stack->addStretch();
    if (warning)
      message->setText("存在 "
                       "*Conflicts。请保留需要的版本并删除标记，或放弃编辑以恢"
                       "复模型生成值。");
    scroll->verticalScrollBar()->setValue(0);
  }
  void populate(bool discard, const Texts &overrides = {}) {
    pages.clear();
    page = -1;
    int focusPage = -1, focusRow = 0;
    for (auto it = source.cbegin(); it != source.cend(); ++it) {
      auto base = PlasticKeywords::base(it.value());
      const auto draft =
          discard
              ? base
              : overrides.value(it.key(), PlasticKeywords::display(it.value()));
      auto originals = PlasticKeywords::byKey(base);
      // Match by rate first so inserting a curve does not shift other
      // originals.
      QSet<PlasticKeywords::Key> keys;
      for (const auto &text : draft)
        keys.insert(PlasticKeywords::key(text));
      for (const auto &text : draft) {
        const auto k = PlasticKeywords::key(text);
        auto original = originals.take(k);
        if (original.isEmpty()) {
          for (auto j = originals.cbegin(); j != originals.cend(); ++j)
            if (j.key().first == k.first && !keys.contains(j.key())) {
              original = j.value();
              originals.erase(j);
              break;
            }
        }
        if (pages.empty() || pages.last().size() >= pageSize)
          pages.append(QList<Block>{});
        if (focusPage < 0 && PlasticKeywords::conflict(text)) {
          focusPage = pages.size() - 1;
          focusRow = pages.last().size();
        }
        pages.last().append(Block{it.key(), text, original});
      }
    }
    if (pages.empty())
      pages.append(QList<Block>{});
    switchPage(qMax(0, focusPage), focusRow);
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
    first->setAutoDefault(false);
    last->setAutoDefault(false);
    first->setObjectName("keywordFirst");
    first->setToolTip("首个缓冲区");
    last->setObjectName("keywordLast");
    last->setToolTip("末个缓冲区");
    number->setObjectName("keywordBuffer");
    number->setKeyboardTracking(false);
    number->setPrefix("缓冲区 ");
    number->setMinimumWidth(134);
    buttons->addWidget(first);
    buttons->addWidget(number);
    buttons->addWidget(last);
    connect(first, &QPushButton::clicked, this, [this] { switchPage(0); });
    connect(last, &QPushButton::clicked, this,
            [this] { switchPage(pages.size() - 1); });
    connect(number, &QSpinBox::valueChanged, this,
            [this](int i) { switchPage(i - 1); });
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
      select(pos > 0 ? qobject_cast<QPlainTextEdit *>(
                           stack->itemAt(pos - 1)->widget())
                     : nullptr);
      if (!active && stack->count() > 1)
        select(qobject_cast<QPlainTextEdit *>(stack->itemAt(1)->widget()));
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
  QString changes(const Materials &live, Materials &out) {
    storePage();
    Texts texts;
    QMap<QString, QList<QPair<int, int>>> positions;
    for (int i = 0; i < pages.size(); ++i) {
      for (int j = 0; j < pages[i].size(); ++j) {
        const auto &entry = pages[i][j];
        auto block = entry.text.trimmed();
        if (PlasticKeywords::conflict(block)) {
          switchPage(i, j);
          return entry.name + " · 请先解决 *Conflicts，删除所有冲突标记";
        }
        if (!entry.original.isEmpty() &&
            PlasticKeywords::card(block) !=
                PlasticKeywords::card(entry.original)) {
          switchPage(i, j);
          return entry.name + " · 不能更换生成块的关键字类型";
        }
        positions[entry.name].append(qMakePair(i, j));
        texts[entry.name] << block;
      }
    }
    Texts rebased;
    bool conflict = false;
    for (auto it = source.cbegin(); it != source.cend(); ++it) {
      const auto name = it.key();
      const auto initial = PlasticKeywords::display(it.value());
      auto draft = texts.value(name);
      if (draft == initial)
        continue;
      if (!live.contains(name))
        return name + " · 材料已变更，请重新打开";
      const auto current = live.value(name);
      const auto other = PlasticKeywords::display(current);
      QVariantMap result;
      auto why = PlasticKeywords::parse(draft, it.value(), result);
      if (!why.isEmpty()) {
        auto match = QRegularExpression("^第 (\\d+) 块").match(why);
        int index = match.hasMatch() ? match.captured(1).toInt() - 1 : 0;
        auto pos = positions.value(name).value(index);
        switchPage(pos.first, pos.second);
        return name + " · " + why;
      }
      if (current != it.value()) {
        if (other != initial) {
          if (PlasticKeywords::hasConflicts(current) ||
              PlasticKeywords::hasConflicts(it.value()))
            return name + " · 冲突版本已改变，请重新打开";
          draft = PlasticKeywords::merge(
              initial, PlasticKeywords::blocks(result), other);
        }
        if (std::any_of(draft.cbegin(), draft.cend(),
                        PlasticKeywords::conflict))
          conflict = true;
        else {
          why = PlasticKeywords::parse(draft, current, result);
          if (!why.isEmpty())
            return name + " · " + why;
        }
      }
      rebased.insert(name, draft);
      if (result != current)
        out.insert(name, result);
    }
    if (conflict) {
      out.clear();
      source = live;
      populate(false, rebased);
      return "模型与草稿均有修改。请解决 *Conflicts，删除标记后再确定。";
    }
    return {};
  }
};
} // namespace gmp
