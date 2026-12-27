#pragma once
#include "CaeXYCurve.h"
#include <QtWidgets>

namespace gmp::xy {
inline QColor pickCurveColor(QWidget *parent, const QString &name) {
  return QColorDialog::getColor(
      name.isEmpty() ? QColor(Qt::blue) : QColor(name), parent, "选择颜色",
      QColorDialog::DontUseNativeDialog);
}
inline QIcon swatch(const QString &color) {
  QPixmap sample(34, 14);
  sample.fill(QColor(color));
  return QIcon(sample);
}

class CurveEditor final : public QDialog {
  Curves &curves;
  std::function<void()> redraw;
  QListWidget *list;
  QCheckBox *line, *symbol, *defaults;
  QComboBox *pattern, *width, *shape, *size;
  QPushButton *lineColor, *symbolColor;
  QLineEdit *frequency, *text;
  QLabel *error;
  bool loading = false;
  QStringList selection() const {
    QStringList names;
    for (auto item : list->selectedItems())
      names << item->text();
    return names;
  }
  template <class T> void apply(T Curve::*field, const T &value) {
    if (loading)
      return;
    for (const auto &key : selection())
      curves[key].*field = value;
    redraw();
  }
  QCheckBox *check(QString name, QString title, bool Curve::*field) {
    auto b = new QCheckBox(title);
    b->setObjectName("xyCurve" + name);
    b->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(b, &QCheckBox::clicked, this, [=](bool on) {
      apply(field, on);
      load();
    });
    return b;
  }
  QComboBox *choice(QString name, QStringList labels, int Curve::*field,
                    int base = 0) {
    auto b = new QComboBox;
    b->setObjectName("xyCurve" + name);
    b->addItems(labels);
    connect(b, &QComboBox::currentIndexChanged, this, [=](int i) {
      if (i >= 0)
        apply(field, i + base);
    });
    return b;
  }
  QPushButton *color(QString name, QString Curve::*field) {
    auto button = new QPushButton;
    button->setObjectName("xyCurve" + name);
    button->setAutoDefault(false);
    connect(button, &QPushButton::clicked, this, [=] {
      auto now = common(curves, selection(), field);
      auto selected = pickCurveColor(this, now.value_or(QString()));
      if (selected.isValid()) {
        for (auto key : selection()) {
          if (field == &Curve::lineColor)
            curves[key].autoLine = false;
          else
            curves[key].autoSymbol = false;
        }
        apply(field, selected.name());
        load();
      }
    });
    return button;
  }
  void load() {
    QScopedValueRollback<bool> lock(loading, true);
    auto keys = selection();
    auto flag = [&](QCheckBox *b, bool Curve::*field) {
      auto value = common(curves, keys, field);
      b->setTristate(!value);
      b->setCheckState(!value   ? Qt::PartiallyChecked
                       : *value ? Qt::Checked
                                : Qt::Unchecked);
      b->setEnabled(!keys.empty());
    };
    flag(line, &Curve::line);
    flag(symbol, &Curve::symbol);
    flag(defaults, &Curve::useDefault);
    auto colorState = [&](QPushButton *b, QString Curve::*field) {
      auto value = common(curves, keys, field);
      b->setText(value.value_or("保持原样"));
      b->setIcon(value ? swatch(*value) : QIcon());
    };
    colorState(lineColor, &Curve::lineColor);
    colorState(symbolColor, &Curve::symbolColor);
    pattern->setCurrentIndex(
        common(curves, keys, &Curve::pattern).value_or(-1));
    width->setCurrentIndex(common(curves, keys, &Curve::width).value_or(0) - 1);
    shape->setCurrentIndex(common(curves, keys, &Curve::shape).value_or(-1));
    size->setCurrentIndex(common(curves, keys, &Curve::size).value_or(0) - 1);
    auto interval = common(curves, keys, &Curve::frequency);
    frequency->setText(interval ? QString::number(*interval) : QString());
    text->setText(keys.size() == 1
                      ? curves.value(keys.first()).label(keys.first())
                      : QString());
    text->setEnabled(!keys.empty());
    for (QWidget *b : QList<QWidget *>{pattern, width, lineColor})
      b->setEnabled(!keys.empty() && line->checkState() == Qt::Checked);
    for (QWidget *b : QList<QWidget *>{shape, size, symbolColor, frequency})
      b->setEnabled(!keys.empty() && symbol->checkState() == Qt::Checked);
    error->clear();
  }

public:
  CurveEditor(QWidget *host, Curves &styles, const QStringList &names,
              QString focus, std::function<void()> update)
      : QDialog(host, Qt::Tool), curves(styles), redraw(std::move(update)) {
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName("xyCurveEditor");
    setWindowTitle("曲线选项");
    auto body = new QVBoxLayout(this);
    body->setContentsMargins(8, 8, 8, 8);
    body->addWidget(new QLabel("曲线"));
    list = new QListWidget;
    list->setObjectName("xyCurveList");
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list->addItems(names);
    list->setFixedHeight(76);
    body->addWidget(list);
    auto group = new QGroupBox("属性");
    auto form = new QFormLayout(group);
    form->setContentsMargins(8, 8, 8, 8);
    form->setVerticalSpacing(5);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    body->addWidget(group);
    form->addRow(line = check("Show", "显示线条", &Curve::line));
    form->addRow("颜色", lineColor = color("LineColor", &Curve::lineColor));
    form->addRow(
        "样式", pattern = choice("Style",
                                 {"实线", "虚线", "点线", "点划线", "双点划线"},
                                 &Curve::pattern));
    form->addRow("粗细", width = choice("Width", {"1", "2", "3", "4", "5"},
                                        &Curve::width, 1));
    form->addRow(symbol = check("Symbol", "显示符号", &Curve::symbol));
    form->addRow("颜色",
                 symbolColor = color("SymbolColor", &Curve::symbolColor));
    form->addRow("符号",
                 shape = choice("Shape",
                                {"○ 圆形", "□ 正方形", "△ 三角形", "◇ 菱形",
                                 "＋ 加号", "× 叉号", "● 实心圆", "■ 实心方形",
                                 "▲ 实心三角形", "◆ 实心菱形"},
                                &Curve::shape));
    QStringList sizes;
    for (int i = 1; i <= 20; ++i)
      sizes << QString::number(i);
    form->addRow("大小", size = choice("Size", sizes, &Curve::size, 1));
    frequency = new QLineEdit;
    frequency->setObjectName("xyCurveFrequency");
    form->addRow("频率", frequency);
    error = new QLabel;
    error->setObjectName("xyCurveError");
    error->setStyleSheet("color:#ae301a");
    form->addRow(error);
    connect(frequency, &QLineEdit::editingFinished, this, [this] {
      if (!frequency->isModified())
        return;
      bool ok;
      int n = frequency->text().trimmed().toInt(&ok);
      if (!ok || n < 1) {
        error->setText("频率必须是正整数");
        return;
      }
      error->clear();
      apply(&Curve::frequency, n);
      frequency->setModified(false);
    });
    text = new QLineEdit;
    text->setObjectName("xyCurveLegend");
    form->addRow("图例文本", text);
    form->addRow(defaults = check("Default", "使用默认值", &Curve::useDefault));
    connect(text, &QLineEdit::textEdited, this, [this](const QString &s) {
      for (const auto &key : selection()) {
        auto &curve = curves[key];
        curve.legend = s;
        curve.useDefault = false;
      }
      defaults->setTristate(false);
      defaults->setChecked(false);
      redraw();
    });
    auto close = new QPushButton("关闭");
    close->setObjectName("xyCurveDismiss");
    close->setAutoDefault(false);
    body->addWidget(close, 0, Qt::AlignRight);
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    connect(list, &QListWidget::itemSelectionChanged, this, &CurveEditor::load);
    list->setCurrentRow(qMax(0, int(names.indexOf(focus))));
    resize(286, sizeHint().height());
    move(host->mapToGlobal(QPoint(4, 76)));
  }
};

class AutoColors final : public QDialog {
  QListWidget *list;
  QStringList colors;
  QPushButton *up, *down, *remove;
  void refresh(int row) {
    QSignalBlocker lock(list);
    list->clear();
    for (const auto &value : colors)
      list->addItem(new QListWidgetItem(swatch(value), value));
    list->setCurrentRow(row);
    buttons();
  }
  void buttons() {
    int i = list->currentRow();
    up->setEnabled(i > 0);
    down->setEnabled(i >= 0 && i + 1 < colors.size());
    remove->setEnabled(i >= 0 && colors.size() > 1);
  }
  void pick(int offset) {
    int row = list->currentRow();
    if (row < 0)
      return;
    auto value = pickCurveColor(this, colors[row]);
    if (!value.isValid())
      return;
    if (offset == 0)
      colors[row] = value.name();
    else {
      if (offset > 0)
        ++row;
      colors.insert(row, value.name());
    }
    refresh(row);
  }

public:
  AutoColors(QWidget *host, QStringList &palette)
      : QDialog(host), colors(palette) {
    setWindowModality(Qt::WindowModal);
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle("编辑 XY 自动颜色");
    auto body = new QVBoxLayout(this);
    auto row = new QHBoxLayout;
    body->addLayout(row);
    list = new QListWidget;
    list->setObjectName("xyAutoColors");
    list->setIconSize(QSize(34, 14));
    row->addWidget(list);
    auto buttons = new QVBoxLayout;
    row->addLayout(buttons);
    auto add = [&](QString key, QString label, auto fn) {
      auto b = new QPushButton(label);
      b->setObjectName("xyAuto" + key);
      buttons->addWidget(b);
      connect(b, &QPushButton::clicked, this, fn);
      return b;
    };
    add("Before", "在前面插入", [this] { pick(-1); });
    add("After", "在后面插入", [this] { pick(1); });
    up = add("Up", "上移", [this] {
      int i = list->currentRow();
      colors.move(i, i - 1);
      refresh(i - 1);
    });
    down = add("Down", "下移", [this] {
      int i = list->currentRow();
      colors.move(i, i + 1);
      refresh(i + 1);
    });
    remove = add("Delete", "删除", [this] {
      int i = list->currentRow();
      colors.removeAt(i);
      refresh(qMin(i, int(colors.size() - 1)));
    });
    buttons->addStretch();
    auto actions =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto ok = actions->button(QDialogButtonBox::Ok),
         cancel = actions->button(QDialogButtonBox::Cancel);
    ok->setObjectName("xyAutoOk");
    cancel->setObjectName("xyAutoCancel");
    ok->setText("确定");
    cancel->setText("取消");
    body->addWidget(actions);
    connect(list, &QListWidget::currentRowChanged, this, &AutoColors::buttons);
    connect(list, &QListWidget::itemDoubleClicked, this, [this] { pick(0); });
    connect(actions, &QDialogButtonBox::accepted, this, [this, &palette] {
      palette = colors;
      accept();
    });
    connect(actions, &QDialogButtonBox::rejected, this, &QDialog::reject);
    refresh(0);
  }
};
} // namespace gmp::xy
