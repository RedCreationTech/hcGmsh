#pragma once
#include "CaeXYWorkspace.h"
#include <QtWidgets>

namespace gmp::xy {
// Changes are applied immediately. Invalid drafts stay in the dialog and
// never modify the active viewport or the underlying XY data.
class AxisEditor final : public QDialog {
  ChartStyle &axes;
  const Axis *source;
  const QString *labels;
  std::function<void()> redraw;
  int index;
  bool filling = false;
  QComboBox *axis, *scale, *mode, *placement, *tickStyle, *axisStyle,
      *labelSide, *format;
  QLineEdit *min, *max, *reference, *increment, *title;
  QCheckBox *autoMin, *autoMax, *defaultTitle;
  QSpinBox *count, *minor, *length, *tickWidth, *axisWidth, *digits, *frequency;
  QLabel *error;
  QPushButton *axisColor, *tickColor, *titleColor;
  QFormLayout *form;
  QTabWidget *tabs;
  QComboBox *choice(QString key, QStringList options) {
    auto c = new QComboBox;
    c->setObjectName("xyAxis" + key);
    c->addItems(options);
    return c;
  }
  QSpinBox *spin(QString key, int low, int high) {
    auto b = new QSpinBox;
    b->setObjectName("xyAxis" + key);
    b->setRange(low, high);
    return b;
  }
  QLineEdit *field(QString key) {
    auto e = new QLineEdit;
    e->setObjectName("xyAxis" + key);
    return e;
  }
  void page(QString label) {
    auto p = new QWidget;
    form = new QFormLayout(p);
    form->setContentsMargins(8, 10, 8, 10);
    form->setHorizontalSpacing(6);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    tabs->addTab(p, label);
  }
  QCheckBox *limit(QString label, QLineEdit *edit) {
    auto row = new QHBoxLayout;
    auto automatic = new QCheckBox("自动计算");
    automatic->setObjectName(edit->objectName() + "Auto");
    row->addWidget(edit);
    row->addWidget(automatic);
    form->addRow(label, row);
    connect(edit, &QLineEdit::textEdited, this, [=] {
      QSignalBlocker block(automatic);
      automatic->setChecked(false);
    });
    return automatic;
  }
  QPushButton *colorButton(std::function<QColor &(AxisStyle &)> get) {
    auto b = new QPushButton;
    form->addRow("颜色", b);
    connect(b, &QPushButton::clicked, this, [=] {
      auto &value = get(axes.style[index]);
      auto color = QColorDialog::getColor(value, this, "选择颜色");
      if (color.isValid()) {
        value = color;
        swatch(b, value);
        redraw();
      }
    });
    return b;
  }
  void swatch(QPushButton *b, QColor color) {
    QPixmap block(46, 13);
    block.fill(color);
    b->setIcon(QIcon(block));
    b->setIconSize(block.size());
    b->setText(color.name());
  }
  void fontButton(QFont AxisStyle::*member) {
    auto b = new QPushButton("选择字体…");
    form->addRow("字体", b);
    connect(b, &QPushButton::clicked, this, [=] {
      bool ok;
      auto &value = axes.style[index].*member;
      auto font = QFontDialog::getFont(&ok, value, this, "选择字体");
      if (ok) {
        value = font;
        redraw();
      }
    });
  }
  void load() {
    QScopedValueRollback<bool> lock(filling, true);
    auto &s = axes.style[index];
    const auto &a = s.scale;
    scale->setCurrentIndex(a.kind);
    reference->setText(formatMaterialNumber(a.reference));
    autoMin->setChecked(a.autoMin);
    autoMax->setChecked(a.autoMax);
    min->setText(formatMaterialNumber(a.min));
    max->setText(formatMaterialNumber(a.max));
    mode->setCurrentIndex(a.mode);
    increment->setText(formatMaterialNumber(a.increment));
    count->setValue(a.count);
    minor->setValue(a.minor);
    placement->setCurrentIndex(s.placement);
    length->setValue(s.length);
    tickWidth->setValue(s.tick.width);
    tickStyle->setCurrentIndex(s.tick.style);
    defaultTitle->setChecked(s.defaultTitle);
    title->setText(s.defaultTitle ? labels[index] : s.title);
    axisWidth->setValue(s.axis.width);
    axisStyle->setCurrentIndex(s.axis.style);
    labelSide->setCurrentIndex(s.labelSide);
    frequency->setValue(s.frequency);
    format->setCurrentIndex(s.label.format);
    digits->setValue(s.label.digits);
    swatch(axisColor, s.axis.color);
    swatch(tickColor, s.tick.color);
    swatch(titleColor, s.titleColor);
    error->clear();
    controls(a);
  }
  void controls(const Scale &a) {
    reference->setEnabled(a.kind >= Scale::Db10);
    increment->setEnabled(a.mode == Scale::Increment);
    count->setEnabled(a.mode == Scale::Count);
    auto display = [&](QLineEdit *field, double v) {
      const double value = a.automatic(v);
      const auto full =
          std::isfinite(value) ? formatMaterialNumber(value) : QString();
      field->setToolTip(full);
      // Only shorten automatic previews. The plotted range uses source data.
      const auto width = field->fontMetrics().horizontalAdvance(full);
      field->setText(width > field->contentsRect().width() - 12 &&
                             !full.isEmpty()
                         ? QString::number(value, 'g', 7)
                         : full);
      field->setCursorPosition(0);
    };
    if (a.autoMin)
      display(min, source[index].low);
    else
      min->setToolTip(min->text());
    if (a.autoMax)
      display(max, source[index].high);
    else
      max->setToolTip(max->text());
    if (defaultTitle->isChecked())
      title->setText(labels[index]);
  }
  void showEvent(QShowEvent *event) override {
    QDialog::showEvent(event);
    controls(axes.style[index].scale);
  }
  void apply() {
    if (filling)
      return;
    QScopedValueRollback<bool> lock(filling, true);
    AxisStyle s = axes.style[index];
    auto &a = s.scale;
    a.kind = Scale::Kind(scale->currentIndex());
    a.mode = Scale::Mode(mode->currentIndex());
    a.autoMin = autoMin->isChecked();
    a.autoMax = autoMax->isChecked();
    a.count = count->value();
    a.minor = minor->value();
    if (a.kind >= Scale::Db10 &&
        !parseMaterialNumber(reference->text(), a.reference)) {
      reference->setEnabled(true);
      error->setText("请输入有效的分贝参考值");
      return;
    }
    controls(a);
    if ((!a.autoMin && !parseMaterialNumber(min->text(), a.min)) ||
        (!a.autoMax && !parseMaterialNumber(max->text(), a.max)) ||
        (a.mode == Scale::Increment &&
         !parseMaterialNumber(increment->text(), a.increment))) {
      error->setText("请输入有限数值");
      return;
    }
    Axis output;
    auto why = a.resolve(source[index], output);
    error->setText(why);
    if (!why.isEmpty())
      return;
    s.placement = placement->currentIndex();
    s.length = length->value();
    s.tick.width = tickWidth->value();
    s.tick.style = tickStyle->currentIndex();
    s.defaultTitle = defaultTitle->isChecked();
    s.title = title->text();
    s.axis.width = axisWidth->value();
    s.axis.style = axisStyle->currentIndex();
    s.labelSide = labelSide->currentIndex();
    s.frequency = frequency->value();
    s.label.format = NumberLabel::Format(format->currentIndex());
    s.label.digits = digits->value();
    axes.style[index] = s;
    redraw();
  }

public:
  AxisEditor(QWidget *parent, ChartStyle &a, const Axis *bounds,
             const QString *names, int selected, std::function<void()> update)
      : QDialog(parent, Qt::Tool), axes(a), source(bounds), labels(names),
        redraw(std::move(update)), index(selected) {
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName("xyAxisEditor");
    setWindowTitle("坐标轴选项");
    auto layout = new QVBoxLayout(this);
    axis = choice("Select", {"X 轴 · " + labels[0], "Y 轴 · " + labels[1]});
    axis->setCurrentIndex(index);
    layout->addWidget(axis);
    tabs = new QTabWidget;
    tabs->setObjectName("xyAxisTabs");
    layout->addWidget(tabs);
    page("比例");
    form->addRow("比例", scale = choice(
                             "Scale", {"线性", "对数 (10)", "10 dB", "20 dB"}));
    form->addRow("dB 参考值", reference = field("Reference"));
    autoMax = limit("最大值", max = field("Max"));
    autoMin = limit("最小值", min = field("Min"));
    form->addRow(new QLabel("刻度模式"));
    form->addRow("主刻度", mode = choice("Mode", {"自动", "按增量", "按数量"}));
    form->addRow("刻度增量", increment = field("Increment"));
    form->addRow("主刻度数", count = spin("Count", 2, 501));
    form->addRow("次刻度/间隔", minor = spin("Minor", 0, 20));
    page("刻度线");
    form->addRow("位置", placement = choice("Placement",
                                            {"无", "内侧", "外侧", "两侧"}));
    form->addRow("长度", length = spin("Length", 1, 15));
    QStringList styles{"实线", "虚线", "点线", "点划线", "双点划线"};
    form->addRow("样式", tickStyle = choice("TickStyle", styles));
    form->addRow("粗细", tickWidth = spin("TickWidth", 1, 5));
    tickColor =
        colorButton([](AxisStyle &s) -> QColor & { return s.tick.color; });
    page("标题");
    defaultTitle = new QCheckBox("使用默认值");
    defaultTitle->setObjectName("xyAxisDefaultTitle");
    defaultTitle->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    form->addRow(defaultTitle);
    form->addRow("标题", title = field("Title"));
    connect(title, &QLineEdit::textEdited, this, [this] {
      QSignalBlocker block(defaultTitle);
      defaultTitle->setChecked(false);
    });
    fontButton(&AxisStyle::titleFont);
    titleColor =
        colorButton([](AxisStyle &s) -> QColor & { return s.titleColor; });
    page("坐标轴");
    form->addRow("样式", axisStyle = choice("LineStyle", styles));
    form->addRow("粗细", axisWidth = spin("Width", 1, 5));
    axisColor =
        colorButton([](AxisStyle &s) -> QColor & { return s.axis.color; });
    form->addRow(new QLabel("数字标签"));
    form->addRow("位置",
                 labelSide = choice("LabelSide", {"无", "内侧", "外侧"}));
    form->addRow("频率", frequency = spin("Frequency", 0, 502));
    form->addRow("格式",
                 format = choice("Format", {"自动", "十进制", "工程", "科学"}));
    form->addRow("精度", digits = spin("Digits", 0, 15));
    fontButton(&AxisStyle::labelFont);
    error = new QLabel;
    error->setStyleSheet("color:#ae301a");
    error->setWordWrap(true);
    error->setObjectName("xyAxisError");
    layout->addWidget(error);
    auto close = new QPushButton("关闭");
    close->setObjectName("xyAxisDismiss");
    for (auto button : findChildren<QPushButton *>())
      button->setAutoDefault(false);
    close->setAutoDefault(false);
    layout->addWidget(close, 0, Qt::AlignRight);
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    for (auto e : tabs->findChildren<QLineEdit *>())
      if (e->objectName().startsWith("xyAxis"))
        connect(e, &QLineEdit::editingFinished, this, &AxisEditor::apply);
    for (auto e : tabs->findChildren<QSpinBox *>())
      connect(e, &QSpinBox::valueChanged, this, &AxisEditor::apply);
    for (auto e : tabs->findChildren<QComboBox *>())
      connect(e, &QComboBox::currentIndexChanged, this, &AxisEditor::apply);
    for (auto e : tabs->findChildren<QCheckBox *>())
      connect(e, &QCheckBox::toggled, this, &AxisEditor::apply);
    connect(axis, &QComboBox::currentIndexChanged, this, [this](int i) {
      index = i;
      load();
    });
    load();
    resize(286, sizeHint().height());
    move(parent->mapToGlobal(QPoint(4, 94)));
  }
};
} // namespace gmp::xy
