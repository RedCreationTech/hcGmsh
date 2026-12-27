#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeComplexField.h"
#include "CaeViewports.h"
#include "gmp/ResultViewport.h"
#include <vtkCellData.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>

namespace gmp {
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
    if (i >= 0)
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
      if (kind == 1 && tensor::isTensor(name))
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
      refinement->addItem(field + QString::number(i + 1), i);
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
    auto select = [&](VtkViewer *target) {
      if (target->array_combo_->currentData() != key)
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
  auto page = new QWidget;
  const auto current = symbolSpecs.value(v);
  const bool tensorPlot = tensor::isTensor(current.name);
  fields->addTab(page, tensorPlot ? "张量" : "矢量");
  auto form = new QFormLayout(page);
  auto style = tensorPlot ? current.tensorStyle : current.style;
  auto combo = [&](QString title, QString id, QStringList names, int selected) {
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
  auto sample = new QPushButton;
  sample->setObjectName("arrowColor");
  form->addRow("颜色", sample);
  auto setColor = [sample](QColor c) {
    sample->setProperty("color", c);
    sample->setText(c.name().toUpper());
    sample->setStyleSheet(
        QString("background:%1;color:%2")
            .arg(c.name(), c.lightness() > 128 ? "black" : "white"));
  };
  setColor(style.color);
  connect(sample, &QPushButton::clicked, dialog, [=] {
    auto picker =
        new QColorDialog(sample->property("color").value<QColor>(), dialog);
    picker->setOption(QColorDialog::DontUseNativeDialog);
    picker->setAttribute(Qt::WA_DeleteOnClose);
    picker->setObjectName("arrowColorPicker");
    connect(picker, &QColorDialog::colorSelected, sample, setColor);
    picker->open();
  });
  auto spectrum = combo("色谱名称", "arrowSpectrum",
                        {"Rainbow", "反向 Rainbow", "灰度"}, style.spectrum);
  auto intervals = slider("区间数", "arrowIntervals", 2, 24, style.intervals);
  auto colorMode = [=](int index) {
    sample->setEnabled(index == 1);
    spectrum->setEnabled(index == 0);
    intervals->setEnabled(index == 0);
    dialog->findChild<QSpinBox *>("arrowIntervalsValue")
        ->setEnabled(index == 0);
  };
  connect(color, &QComboBox::currentIndexChanged, dialog, colorMode);
  colorMode(color->currentIndex());
  auto size = slider("尺寸", "arrowSize", 0, 30, style.size);
  auto basis =
      combo("基准", "arrowBasis", {"模型尺寸", "屏幕尺寸"}, style.screen);
  auto width =
      combo("粗细", "arrowWidth", {"极细", "细", "中", "粗"}, style.thickness);
  auto head = combo("箭头", "arrowHead", {"无", "线框", "填充"}, style.head);
  auto density = slider("符号密度 (%)", "arrowDensity", 1, 100, style.density);
  auto constant = new QCheckBox("等长箭头");
  constant->setObjectName("arrowConstant");
  constant->setChecked(style.constant);
  form->addRow(constant);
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
    SymbolStyle next;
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
    auto update = [&](VtkViewer *target) {
      auto spec = symbolSpecs.value(target);
      (tensorPlot ? spec.tensorStyle : spec.style) = next;
      restoreSymbols(target, spec);
    };
    update(v);
    if (sharePlotOptions)
      for (int id : peers.keys())
        if (linked(id) && peers[id].module == 11)
          update(peers[id].viewer);
  };
  connect(apply, &QPushButton::clicked, dialog, commit);
  connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
    commit();
    dialog->accept();
  });
  connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
  connect(w->module_tabs_, &QTabBar::currentChanged, dialog, &QDialog::reject);
  dialog->resize(412, 440);
  dialog->show();
}
} // namespace gmp
#endif
