#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeComplexField.h"
#include "CaeViewports.h"
#include "gmp/ResultViewport.h"
#include <cmath>
#include <vtkCellData.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>

namespace gmp {
// The same label on nodes and cells, or on a scalar and a vector, is not
// the same output. Match by the reader key and actual array width.
int CaeViewports::fieldWidth(VtkViewer *v, const QString &key) const {
  auto mesh = v->geom_ ? v->geom_->GetOutput() : nullptr;
  if (!mesh || key.size() <= 2)
    return 0;
  vtkDataSetAttributes *data = mesh->GetPointData();
  if (key.startsWith("C:"))
    data = mesh->GetCellData();
  auto a = data->GetArray(key.mid(2).toUtf8().constData());
  return a ? a->GetNumberOfComponents() : 0;
}
void CaeViewports::syncPrimary() {
  if (!shareField || busy || w->module_tabs_->currentIndex() != 11 ||
      peers.empty())
    return;
  auto v = w->viewer_;
  const auto key = v->array_combo_->currentData().toString();
  const int width = fieldWidth(v, key);
  if (!width)
    return;
  for (int id : outputPeers(false)) {
    auto other = peers[id].viewer;
    auto i = other->array_combo_->findData(key);
    if (i >= 0 && fieldWidth(other, key) == width)
      other->array_combo_->setCurrentIndex(i);
  }
}
void CaeViewports::chooseSymbol(const QString &name, int component) {
  auto choose = [&](VtkViewer *target) {
    if (!symbolNames(target).contains(name))
      return;
    auto spec = symbolSpecs.value(target);
    spec.name = name;
    spec.component = component;
    restoreSymbols(target, spec);
  };
  choose(w->viewer_);
  if (shareField)
    for (int id : peers.keys())
      if (linked(id) && peers[id].module == 11)
        choose(peers[id].viewer);
  syncFieldBar();
  refresh();
}
void CaeViewports::chooseDeformation(const QString &key) {
  auto choose = [&](VtkViewer *v) {
    auto combo = v->deform_vector_;
    auto i = combo->findData(key);
    if (i >= 0 && (v == w->viewer_ || fieldWidth(v, "P:" + key) ==
                                          fieldWidth(w->viewer_, "P:" + key)))
      combo->setCurrentIndex(i);
  };
  choose(w->viewer_);
  if (shareField)
    for (int id : peers.keys())
      if (linked(id) && peers[id].module == 11)
        choose(peers[id].viewer);
  syncFieldBar();
}
void CaeViewports::syncFieldBar() {
  if (!fieldType || w->teardown_)
    return;
  auto v = w->viewer_;
  updatePlotActions();
  const int kind = fieldType->currentIndex();
  const bool data = v->mode_ == VtkViewer::DataMode::Exodus && v->geom_ &&
                    (!w->cae_xy_ || !w->cae_xy_->plotting());
  QSignalBlocker a(primaryBox), b(variableBox), c(refinement);
  primaryBox->setCurrentIndex(v->array_combo_->currentIndex());
  primaryBox->setEnabled(data);
  variableBox->clear();
  refinement->clear();
  fieldType->setEnabled(data);
  if (!data)
    return;
  auto geom = ComplexGeometry::SafeDownCast(v->geom_);
  QString field = v->deform_vector_->currentData().toString();
  int component = -1, count = 0;
  if (kind == 0) {
    auto key = v->array_combo_->currentData().toString();
    field = key.mid(2);
    auto surface = v->geom_->GetOutput();
    vtkDataSetAttributes *values = surface->GetPointData();
    if (key.startsWith("C:"))
      values = surface->GetCellData();
    auto arr = values->GetArray(field.toUtf8().constData());
    if (arr && arr->GetNumberOfComponents() > 1) {
      count = arr->GetNumberOfComponents();
      component = v->result_viewport_->primary_component();
    }
  } else {
    if (kind == 2) {
      const auto spec = symbolSpecs.value(v);
      if (!spec.name.isEmpty())
        field = spec.name;
      component = spec.component;
    }
    for (auto name : symbolNames(v)) {
      if (kind == 1 && (tensor::isTensor(name) || tensor::isCellVector(name)))
        continue;
      variableBox->addItem((geom && geom->contains("P:" + name) ? "* " : "") +
                               tensor::label(name),
                           name);
    }
    variableBox->setCurrentIndex(std::max(0, variableBox->findData(field)));
    field = variableBox->currentData().toString();
    if (kind == 2 && !field.isEmpty())
      count = 3;
  }
  if (kind == 2 && tensor::isTensor(field)) {
    refinement->addItems(tensor::refinements(field));
    refinement->setCurrentIndex(component + 1);
  } else if (count) {
    refinement->addItem(kind == 0 ? "Magnitude" : "RESULTANT", -1);
    for (int i = 0; i < count; ++i)
      refinement->addItem(tensor::name(field) + QString::number(i + 1), i);
    refinement->setCurrentIndex(component + 1);
  }
  refinement->setEnabled(count > 0);
  variableBox->setEnabled(variableBox->count() > 0);
}
void CaeViewports::setupFieldBar() {
  auto bar = new QToolBar("场输出", w);
  bar->setObjectName("caeFieldBar");
  w->addToolBar(bar);
  if (auto menu = w->findChild<QMenu *>("toolbarVisibilityMenu"))
    menu->addAction(bar->toggleViewAction());
  auto tool = [&](QString text, QString id, QString tip) {
    auto button = new QToolButton;
    button->setText(text);
    button->setToolTip(tip);
    button->setObjectName(id);
    bar->addWidget(button);
    return button;
  };
  auto edit = tool("场输出…", "fieldEdit", "打开场输出对话框");
  connect(edit, &QToolButton::clicked, this, &CaeViewports::fieldOutput);
  auto box = [](QString id, int width) {
    auto combo = new QComboBox;
    combo->setObjectName(id);
    combo->setFixedWidth(width);
    combo->setMaxVisibleItems(20);
    return combo;
  };
  fieldType = box("fieldType", 106);
  fieldType->addItems({"主变量", "变形变量", "符号变量"});
  bar->addWidget(fieldType);
  auto stack = new QStackedWidget;
  primaryBox = box("caePrimaryField", 185);
  auto v = w->viewer_;
  primaryBox->setModel(v->array_combo_->model());
  stack->addWidget(primaryBox);
  variableBox = box("fieldVector", 185);
  stack->addWidget(variableBox);
  stack->setFixedWidth(185);
  bar->addWidget(stack);
  refinement = box("fieldRefinement", 131);
  bar->addWidget(refinement);
  syncPlot = tool("同步绘图状态", "fieldSync",
                  "随场输出选择自动切换云图、变形图和符号图");
  syncPlot->setCheckable(true);
  syncPlot->setChecked(true);
  auto apply = [this, v] {
    if (v->mode_ != VtkViewer::DataMode::Exodus || !w->cae_xy_ ||
        w->cae_xy_->plotting())
      return;
    auto role = fieldType->currentIndex();
    if (role != 0 && variableBox->currentIndex() < 0)
      return;
    if (role == 1)
      chooseDeformation(variableBox->currentData().toString());
    if (role == 2)
      chooseSymbol(variableBox->currentData().toString(),
                   refinement->currentIndex() - 1);
    if (syncPlot->isChecked()) {
      const auto state = plotState(v);
      if (role == 2 && !(state & Symbols))
        selectPlot(v->deform_vector_->count() ? SymbolD : SymbolU);
      if (role == 1 && !(state & DeformedPlots))
        selectPlot(Warped);
      if (role == 0 && !(state & Contours))
        selectPlot(ContourD);
    }
    refresh();
  };
  connect(fieldType, &QComboBox::currentIndexChanged, this,
          [this, stack](int index) {
            stack->setCurrentIndex(index == 0 ? 0 : 1);
            syncFieldBar();
          });
  connect(fieldType, &QComboBox::activated, this, apply);
  connect(primaryBox, &QComboBox::activated, this, [=](int index) {
    if (v->array_combo_->currentIndex() == index)
      syncPrimary();
    else
      v->array_combo_->setCurrentIndex(index);
    syncFieldBar();
    apply();
  });
  connect(variableBox, &QComboBox::activated, this, [=] {
    if (fieldType->currentIndex() == 2)
      refinement->setCurrentIndex(0);
    apply();
  });
  connect(refinement, &QComboBox::activated, this, [=] {
    if (fieldType->currentIndex() != 0) {
      apply();
      return;
    }
    auto key = v->array_combo_->currentData();
    int component = refinement->currentData().toInt();
    syncPrimary();
    const int width = fieldWidth(v, key.toString());
    auto select = [&](VtkViewer *target) {
      if (target->array_combo_->currentData() != key ||
          fieldWidth(target, key.toString()) != width)
        return;
      target->result_viewport_->select_component(component);
      if (scaled.contains(target))
        drawScale(target);
      else if (symbolSpecs.value(target).plots) {
        drawSymbols(target);
        target->render_window_->Render();
      }
    };
    select(v);
    if (shareField)
      for (int id : peers.keys())
        if (linked(id) && peers[id].module == 11)
          select(peers[id].viewer);
    apply();
  });
  auto update = [this] { syncFieldBar(); };
  connect(v->array_combo_, &QComboBox::currentIndexChanged, this, update);
  connect(v->deform_vector_, &QComboBox::currentIndexChanged, this, update);
  connect(v, &VtkViewer::time_steps_changed, this, update,
          Qt::QueuedConnection);
  connect(v, &VtkViewer::resultGeometryReady, this, update,
          Qt::QueuedConnection);
  auto show = [this, bar](int tab) {
    bar->setVisible(tab == 11 || tab == 12);
    if (bar->isVisible()) {
      // Saved layouts may dock a newly added bar after the playback tools.
      if (!bar->isFloating() && !w->toolBarBreak(bar) &&
          w->toolBarArea(bar) == Qt::TopToolBarArea)
        w->insertToolBarBreak(bar);
      syncFieldBar();
    }
  };
  connect(w->module_tabs_, &QTabBar::currentChanged, this, show);
  show(w->module_tabs_->currentIndex());
}
void CaeViewports::symbolOptions() {
  if (symbolDialog && symbolDialog->isVisible()) {
    symbolDialog->raise();
    symbolDialog->activateWindow();
    return;
  }
  auto v = w->viewer_;
  if (!w->cae_xy_ || w->cae_xy_->plotting() ||
      v->mode_ != VtkViewer::DataMode::Exodus) {
    w->statusBar()->showMessage("请先打开场结果。", 4000);
    return;
  }
  auto dialog = new QDialog(w);
  symbolDialog = dialog;
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setObjectName("symbolOptionsDialog");
  dialog->setWindowTitle("符号绘图选项");
  auto outer = new QVBoxLayout(dialog);
  auto tabs = new QTabWidget;
  outer->addWidget(tabs);
  auto fields = new QTabWidget;
  tabs->addTab(fields, "颜色与样式");
  tabs->setObjectName("symbolTabs");
  auto limits = new QTabWidget;
  auto labels = new QTabWidget;
  fields->setObjectName("symbolStyleTabs");
  limits->setObjectName("symbolLimitTabs");
  labels->setObjectName("symbolLabelTabs");
  tabs->addTab(limits, "限值");
  tabs->addTab(labels, "标签");
  auto error = new QLabel;
  error->setObjectName("symbolWarning");
  error->setWordWrap(true);
  error->hide();
  outer->addWidget(error);
  auto swatch = [dialog](QString id, QColor initial) {
    auto sample = new QPushButton;
    sample->setObjectName(id);
    auto paint = [sample](QColor c) {
      sample->setProperty("color", c);
      sample->setText(c.name().toUpper());
      sample->setStyleSheet(
          QString("background:%1;color:%2")
              .arg(c.name(), qGray(c.rgb()) > 128 ? "black" : "white"));
    };
    paint(initial);
    QObject::connect(
        sample, &QPushButton::clicked, dialog, [sample, dialog, id, paint] {
          auto picker = new QColorDialog(
              sample->property("color").value<QColor>(), dialog);
          picker->setOption(QColorDialog::DontUseNativeDialog);
          picker->setAttribute(Qt::WA_DeleteOnClose);
          picker->setObjectName(id + "Picker");
          QObject::connect(picker, &QColorDialog::colorSelected, sample, paint);
          picker->open();
        });
    return sample;
  };
  const auto current = symbolSpecs.value(v);
  const bool tensorPlot = tensor::isTensor(current.name);
  auto editor = [&](bool isTensor, const SymbolStyle &style) {
    auto title = isTensor ? QStringLiteral("张量") : QStringLiteral("矢量");
    auto prefix =
        isTensor ? QStringLiteral("tensor") : QStringLiteral("vector");
    auto page = new QWidget;
    fields->addTab(page, title);
    auto form = new QFormLayout(page);
    auto combo = [&](QString title, QString id, QStringList names,
                     int selected) {
      auto box = new QComboBox;
      box->setObjectName(id);
      box->addItems(names);
      box->setCurrentIndex(selected);
      form->addRow(title, box);
      return box;
    };
    auto slider = [&](QString title, QString id, int lo, int hi, int initial) {
      auto line = new QHBoxLayout;
      auto bar = new QSlider(Qt::Horizontal);
      bar->setRange(lo, hi);
      bar->setObjectName(id);
      bar->setValue(initial);
      auto value = new QSpinBox;
      value->setRange(lo, hi);
      value->setValue(initial);
      value->setObjectName(id + "Value");
      connect(bar, &QSlider::valueChanged, value, &QSpinBox::setValue);
      connect(value, &QSpinBox::valueChanged, bar, &QSlider::setValue);
      line->addWidget(bar);
      line->addWidget(value);
      form->addRow(title, line);
      return bar;
    };
    auto color =
        combo("颜色类型", "arrowColorMode", {"色谱", "统一"}, style.uniform);
    auto sample = swatch("arrowColor", style.color);
    form->addRow("颜色", sample);
    auto spectrum = combo("色谱名称", "arrowSpectrum",
                          {"Rainbow", "反向 Rainbow", "灰度"}, style.spectrum);
    auto intervals = slider("区间数", "arrowIntervals", 2, 24, style.intervals);
    auto colorMode = [=](int index) {
      sample->setEnabled(index == 1);
      spectrum->setEnabled(index == 0);
      intervals->setEnabled(index == 0);
      page->findChild<QSpinBox *>("arrowIntervalsValue")
          ->setEnabled(index == 0);
    };
    connect(color, &QComboBox::currentIndexChanged, dialog, colorMode);
    colorMode(color->currentIndex());
    auto size = slider("尺寸", "arrowSize", 0, 30, style.size);
    auto basis =
        combo("基准", "arrowBasis", {"模型尺寸", "屏幕尺寸"}, style.screen);
    auto width = combo("粗细", "arrowWidth", {"极细", "细", "中", "粗"},
                       style.thickness);
    auto head = combo("箭头", "arrowHead", {"无", "线框", "填充"}, style.head);
    auto density =
        slider("符号密度 (%)", "arrowDensity", 1, 100, style.density);
    auto constant = new QCheckBox("等长箭头");
    constant->setObjectName("arrowConstant");
    constant->setChecked(style.constant);
    form->addRow(constant);
    auto bounds = new QWidget;
    limits->addTab(bounds, title);
    auto column = new QVBoxLayout(bounds);
    auto bound = [&](QString label, QString key,
                     std::optional<double> initial) {
      auto group = new QGroupBox(label);
      column->addWidget(group);
      auto grid = new QGridLayout(group);
      auto automatic = new QRadioButton("自动计算");
      auto manual = new QRadioButton("指定");
      auto value = new QLineEdit;
      automatic->setObjectName(prefix + key + "Auto");
      manual->setObjectName(prefix + key + "Specify");
      value->setObjectName(prefix + key);
      grid->addWidget(automatic, 0, 0, 1, 2);
      grid->addWidget(manual, 1, 0);
      grid->addWidget(value, 1, 1);
      connect(manual, &QRadioButton::toggled, value, &QLineEdit::setEnabled);
      if (initial)
        value->setText(QString::number(*initial, 'g', 17));
      value->setEnabled(initial.has_value());
      (initial ? manual : automatic)->setChecked(true);
      return value;
    };
    auto high = bound("最大值", "Max", style.maximum);
    auto low = bound("最小值", "Min", style.minimum);
    column->addStretch();

    auto text = new QWidget;
    labels->addTab(text, title);
    auto layout = new QVBoxLayout(text);
    auto draw = new QCheckBox("在" + title + "符号旁显示数值");
    draw->setObjectName(prefix + "Labels");
    draw->setChecked(style.labels);
    layout->addWidget(draw);
    auto details = new QWidget;
    layout->addWidget(details);
    layout->addStretch();
    auto options = new QFormLayout(details);
    auto ink = swatch(prefix + "TextColor", style.textColor);
    options->addRow("文字颜色", ink);
    auto font = new QPushButton("设置字体…");
    font->setObjectName(prefix + "Font");
    auto preview = new QLabel;
    auto updateFont = [=](const QFont &f) {
      font->setProperty("chosenFont", f);
      preview->setText(f.family() + "  " + QString::number(f.pointSizeF()) +
                       " pt");
    };
    updateFont(style.font);
    options->addRow(preview, font);
    connect(font, &QPushButton::clicked, dialog, [=] {
      auto picker =
          new QFontDialog(font->property("chosenFont").value<QFont>(), dialog);
      picker->setOption(QFontDialog::DontUseNativeDialog);
      picker->setAttribute(Qt::WA_DeleteOnClose);
      picker->setObjectName(prefix + "FontPicker");
      connect(picker, &QFontDialog::fontSelected, font, updateFont);
      picker->open();
    });
    auto format = new QComboBox;
    format->setObjectName(prefix + "Format");
    format->addItem("科学计数法", int(xy::NumberLabel::Scientific));
    format->addItem("定点小数", int(xy::NumberLabel::Decimal));
    format->addItem("工程计数法", int(xy::NumberLabel::Engineering));
    format->setCurrentIndex(format->findData(int(style.number.format)));
    options->addRow("数字格式", format);
    auto digits = new QSpinBox;
    digits->setRange(0, 12);
    digits->setObjectName(prefix + "Digits");
    digits->setValue(style.number.digits);
    options->addRow("小数位数", digits);
    details->setEnabled(style.labels);
    connect(draw, &QCheckBox::toggled, details, &QWidget::setEnabled);

    return [=](SymbolStyle &next) {
      auto fail = [=](QLineEdit *field, QString message) {
        tabs->setCurrentWidget(limits);
        limits->setCurrentWidget(bounds);
        error->setText(title + " · " + message);
        error->show();
        field->setFocus();
        field->selectAll();
        return false;
      };
      for (auto edit : {high, low}) {
        if (!edit->isEnabled())
          continue;
        bool ok;
        double n = edit->text().toDouble(&ok);
        if (!ok || !std::isfinite(n))
          return fail(edit, "请输入有限数值");
        (edit == high ? next.maximum : next.minimum) = n;
      }
      if (next.maximum && next.minimum && *next.maximum <= *next.minimum)
        return fail(low, "最小值必须小于最大值");
      next.labels = draw->isChecked();
      next.textColor = ink->property("color").value<QColor>();
      next.font = font->property("chosenFont").value<QFont>();
      next.number = {xy::NumberLabel::Format(format->currentData().toInt()),
                     digits->value()};
      next.size = size->value();
      next.screen = basis->currentIndex() == 1;
      next.color = sample->property("color").value<QColor>();
      next.uniform = color->currentIndex() == 1;
      next.spectrum = spectrum->currentIndex();
      next.intervals = intervals->value();
      next.thickness = width->currentIndex();
      next.head = head->currentIndex();
      next.density = density->value();
      next.constant = constant->isChecked();
      return true;
    };
  };
  auto vectorSettings = editor(false, current.style);
  auto tensorSettings = editor(true, current.tensorStyle);
  for (auto group : {fields, limits, labels})
    group->setCurrentIndex(tensorPlot ? 1 : 0);
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply |
                           QDialogButtonBox::Cancel);
  outer->addWidget(buttons);
  auto apply = buttons->button(QDialogButtonBox::Apply);
  apply->setText("应用");
  apply->setObjectName("symbolApply");
  auto ok = buttons->button(QDialogButtonBox::Ok);
  ok->setText("确定");
  ok->setObjectName("symbolOK");
  auto cancel = buttons->button(QDialogButtonBox::Cancel);
  cancel->setText("取消");
  cancel->setObjectName("symbolCancel");
  auto commit = [=] {
    SymbolStyle vector, tensor;
    if (!vectorSettings(vector) || !tensorSettings(tensor))
      return false;
    error->hide();
    auto update = [&](VtkViewer *target) {
      auto spec = symbolSpecs.value(target);
      spec.style = vector;
      spec.tensorStyle = tensor;
      restoreSymbols(target, spec);
    };
    update(v);
    if (sharePlotOptions)
      for (int id : peers.keys())
        if (linked(id) && peers[id].module == 11)
          update(peers[id].viewer);
    return true;
  };
  connect(apply, &QPushButton::clicked, dialog, commit);
  connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
    if (commit())
      dialog->accept();
  });
  connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
  connect(w->module_tabs_, &QTabBar::currentChanged, dialog, &QDialog::reject);
  dialog->resize(395, std::max(440, dialog->sizeHint().height()));
  dialog->move(w->mapToGlobal(
      QPoint(10, std::clamp(w->height() - dialog->height() - 42, 10, 112))));
  dialog->show();
}
} // namespace gmp
#endif
