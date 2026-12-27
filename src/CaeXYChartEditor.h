#pragma once
#include "CaeXYWorkspace.h"
#include <QtWidgets>

namespace gmp::xy {
class ChartEditor final : public QDialog {
  ChartStyle &chart;
  std::function<void()> redraw;
  QTabWidget *tabs;
  QFormLayout *form;
  QComboBox *positionMode, *alignment;
  QSlider *x, *y;

  void page(QString name) {
    auto body = new QWidget;
    form = new QFormLayout(body);
    form->setContentsMargins(8, 8, 8, 8);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    tabs->addTab(body, name);
  }
  QCheckBox *toggle(QString key, QString label, bool &value) {
    auto button = new QCheckBox(label);
    button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    button->setObjectName(key);
    button->setChecked(value);
    connect(button, &QCheckBox::toggled, this, [this, &value](bool v) {
      value = v;
      redraw();
    });
    return button;
  }
  QComboBox *choice(QString key, QStringList options, int initial) {
    auto b = new QComboBox;
    b->setObjectName(key);
    b->addItems(options);
    b->setCurrentIndex(initial);
    return b;
  }
  QPushButton *colorButton(QString key, QColor &value) {
    auto button = new QPushButton;
    button->setAutoDefault(false);
    button->setObjectName(key);
    button->setToolTip("选择颜色");
    auto swatch = [button, &value] {
      QPixmap pix(27, 13);
      pix.fill(value);
      button->setIcon(QIcon(pix));
      button->setIconSize(pix.size());
    };
    swatch();
    connect(button, &QPushButton::clicked, this, [this, &value, swatch] {
      auto color = QColorDialog::getColor(value, this, "选择颜色",
                                          QColorDialog::DontUseNativeDialog);
      if (color.isValid()) {
        value = color;
        swatch();
        redraw();
      }
    });
    return button;
  }
  void box(QString key, Box &b) {
    auto row = new QHBoxLayout;
    row->addWidget(toggle(key + "Border", "显示边框", b.border));
    row->addWidget(colorButton(key + "Outline", b.outline));
    row->addWidget(toggle(key + "Fill", "填充", b.fill));
    row->addWidget(colorButton(key + "Background", b.background));
    form->addRow(row);
  }
  QSlider *slider(QString key, QString label, int low, int value,
                  std::function<void(int)> set) {
    auto row = new QHBoxLayout;
    auto s = new QSlider(Qt::Horizontal);
    s->setObjectName(key);
    s->setRange(low, 100);
    s->setValue(value);
    auto number = new QSpinBox;
    number->setObjectName(key + "Value");
    number->setRange(low, 100);
    number->setSuffix("%");
    number->setValue(value);
    row->addWidget(s, 1);
    row->addWidget(number);
    connect(s, &QSlider::valueChanged, number, &QSpinBox::setValue);
    connect(number, &QSpinBox::valueChanged, s, &QSlider::setValue);
    connect(s, &QSlider::valueChanged, this, [this, set](int value) {
      set(value);
      redraw();
    });
    form->addRow(label, row);
    return s;
  }
  void enable(QSlider *s, bool on) {
    s->setEnabled(on);
    findChild<QSpinBox *>(s->objectName() + "Value")->setEnabled(on);
  }
  void position(Position &p) {
    positionMode = choice("xyPositionMode", {"自动对齐", "手动"}, p.manual);
    form->addRow("位置", positionMode);
    alignment =
        choice("xyAlignment",
               {"↖ 左上", "↑ 上方居中", "↗ 右上", "← 左侧居中", "· 居中",
                "→ 右侧居中", "↙ 左下", "↓ 下方居中", "↘ 右下"},
               p.alignment);
    form->addRow("对齐", alignment);
    x = slider("xyPositionX", "X", 0, qRound(p.x * 100),
               [&p](int v) { p.x = v / 100.; });
    y = slider("xyPositionY", "Y", 0, qRound(p.y * 100),
               [&p](int v) { p.y = v / 100.; });
    auto update = [this, &p] {
      p.manual = positionMode->currentIndex() == 1;
      p.alignment = alignment->currentIndex();
      alignment->setEnabled(!p.manual);
      enable(x, p.manual);
      enable(y, p.manual);
      redraw();
    };
    connect(positionMode, &QComboBox::currentIndexChanged, this, update);
    connect(alignment, &QComboBox::currentIndexChanged, this, update);
    update();
  }
  void line(QString key, QString text, GridLine &g) {
    auto row = new QHBoxLayout;
    auto on = toggle(key + "Show", text, g.shown);
    auto style =
        choice(key + "Style", {"实线", "虚线", "点线", "点划线", "双点划线"},
               g.line.style);
    auto width = new QSpinBox;
    width->setRange(1, 5);
    width->setValue(g.line.width);
    width->setObjectName(key + "Width");
    row->addWidget(on);
    row->addWidget(style, 1);
    row->addWidget(width);
    row->addWidget(colorButton(key + "Color", g.line.color));
    form->addRow(row);
    connect(style, &QComboBox::currentIndexChanged, this, [this, &g](int i) {
      g.line.style = i;
      redraw();
    });
    connect(width, &QSpinBox::valueChanged, this, [this, &g](int i) {
      g.line.width = i;
      redraw();
    });
  }
  void gridPages() {
    page("网格显示");
    for (int i = 0; i < 2; ++i) {
      QString axis = i ? "Y" : "X";
      form->addRow(new QLabel(axis + " 网格线"));
      line("xy" + axis + "Major", "主要", chart.major[i]);
      line("xy" + axis + "Minor", "次要", chart.minor[i]);
    }
    auto hint = new QLabel("次网格线跟随坐标轴设置的次刻度。");
    hint->setWordWrap(true);
    form->addRow(hint);
    form->addRow(new QLabel("网格区域"));
    box("xyGrid", chart.gridBox);
    form->addRow(new QLabel("图表背景"));
    box("xyChart", chart.chartBox);
    page("网格区域");
    auto &g = chart.grid;
    auto type =
        choice("xyGridSizeMode", {"适应图表", "正方形", "手动"}, g.mode);
    form->addRow("大小", type);
    auto size =
        slider("xyGridSize", "边长", 10, g.size, [&g](int v) { g.size = v; });
    auto width =
        slider("xyGridWidth", "X", 10, g.width, [&g](int v) { g.width = v; });
    auto height = slider("xyGridHeight", "Y", 10, g.height,
                         [&g](int v) { g.height = v; });
    auto update = [=, &g](int i) {
      g.mode = GridLayout::Mode(i);
      enable(size, i == GridLayout::Square);
      enable(width, i == GridLayout::Manual);
      enable(height, i == GridLayout::Manual);
      redraw();
    };
    connect(type, &QComboBox::currentIndexChanged, this, update);
    update(g.mode);
    position(g.position);
  }
  void textStyle(QString key, QString label, QFont &font, QColor &color) {
    auto row = new QHBoxLayout;
    auto select = new QPushButton("选择字体…");
    select->setAutoDefault(false);
    connect(select, &QPushButton::clicked, this, [this, &font] {
      bool ok;
      auto f = QFontDialog::getFont(&ok, font, this, "选择字体");
      if (ok) {
        font = f;
        redraw();
      }
    });
    row->addWidget(select);
    row->addWidget(colorButton(key + "Color", color));
    form->addRow(label, row);
  }
  void legendPages() {
    auto &l = chart.legend;
    page("区域");
    form->addRow(toggle("xyLegendVisible", "显示图例", l.visible));
    form->addRow(toggle("xyLegendInset", "内嵌", l.inset));
    position(l.position);
    form->addRow(new QLabel("边界框"));
    box("xyLegend", l.box);
    page("内容");
    form->addRow(toggle("xyLegendNumbers", "显示最小值和最大值", l.numbers));
    auto format = choice("xyLegendFormat", {"自动", "十进制", "工程", "科学"},
                         l.format.format);
    form->addRow("数字格式", format);
    auto precision = new QSpinBox;
    precision->setObjectName("xyLegendDigits");
    precision->setRange(0, 15);
    precision->setValue(l.format.digits);
    form->addRow("精度", precision);
    connect(format, &QComboBox::currentIndexChanged, this, [this, &l](int i) {
      l.format.format = NumberLabel::Format(i);
      redraw();
    });
    connect(precision, &QSpinBox::valueChanged, this, [this, &l](int i) {
      l.format.digits = i;
      redraw();
    });
    textStyle("xyLegendText", "文本", l.textFont, l.textColor);
    auto show = toggle("xyLegendShowTitle", "显示标题", l.showTitle);
    form->addRow(show);
    auto title = new QLineEdit(l.title);
    title->setObjectName("xyLegendTitle");
    form->addRow("标题", title);
    connect(title, &QLineEdit::textChanged, this,
            [this, &l, show](const QString &s) {
              l.title = s;
              show->setChecked(!s.isEmpty());
              redraw();
            });
    textStyle("xyLegendTitle", "标题", l.titleFont, l.titleColor);
  }

public:
  ChartEditor(QWidget *parent, ChartStyle &s, int slot, bool legend,
              std::function<void()> update)
      : QDialog(parent, Qt::Tool), chart(s), redraw(std::move(update)) {
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName("xyChartEditor");
    setWindowTitle(legend ? "图表图例选项" : "图表选项");
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(7, 8, 7, 8);
    layout->addWidget(new QLabel(QString("图表    XYPlot-%1").arg(slot + 1)));
    tabs = new QTabWidget;
    tabs->setObjectName("xyChartTabs");
    layout->addWidget(tabs);
    if (legend)
      legendPages();
    else
      gridPages();
    auto close = new QPushButton("关闭");
    close->setAutoDefault(false);
    close->setObjectName("xyChartDismiss");
    layout->addWidget(close, 0, Qt::AlignRight);
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    resize(286, sizeHint().height());
    move(parent->mapToGlobal(QPoint(4, 94)));
  }
};
} // namespace gmp::xy
