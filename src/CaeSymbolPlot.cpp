#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeComplexField.h"
#include "CaeViewports.h"
#include "gmp/ResultViewport.h"
#include <cmath>
#include <vtkActor.h>
#include <vtkArrowSource.h>
#include <vtkBitArray.h>
#include <vtkCellArray.h>
#include <vtkCommand.h>
#include <vtkDataSetMapper.h>
#include <vtkDoubleArray.h>
#include <vtkGlyph3DMapper.h>
#include <vtkLookupTable.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkProperty.h>
#include <vtkScalarBarActor.h>

namespace gmp {
// The actor belongs to the viewport, independently of the lifetime of the
// field-output editor. Never replace a solver array with a display component.
struct CaeViewports::SymbolLayer {
  vtkNew<vtkGlyph3DMapper> glyph;
  vtkNew<vtkActor> actor;
  vtkNew<vtkPolyData> data;
  vtkNew<vtkDoubleArray> arrows, values;
  vtkNew<vtkLookupTable> colors;
  vtkNew<vtkScalarBarActor> legend;
  vtkNew<vtkArrowSource> solid;
  vtkNew<vtkPolyData> wire;
  vtkNew<vtkDoubleArray> lengths;
  vtkNew<vtkBitArray> mask;
  vtkWeakPointer<vtkRenderer> renderer;
  unsigned long observer = 0;
  double fraction = 0.;
  void screenScale() {
    auto camera = renderer->GetActiveCamera();
    double span = 2 * camera->GetParallelScale();
    if (!camera->GetParallelProjection())
      span = 2 * camera->GetDistance() *
             std::tan(qDegreesToRadians(camera->GetViewAngle() * .5));
    glyph->SetScaleFactor(span * fraction);
  }
  void basis(vtkRenderer *r, const SymbolStyle &style, double model,
             double peak) {
    if (observer && !style.screen) {
      renderer->RemoveObserver(observer);
      observer = 0;
    }
    fraction = peak > 0 ? .01 * style.size / peak : 0.;
    if (style.screen) {
      if (!observer) {
        renderer = r;
        observer = renderer->AddObserver(vtkCommand::StartEvent, this,
                                         &SymbolLayer::screenScale);
      }
      screenScale();
    } else
      glyph->SetScaleFactor(model * fraction);
  }
  ~SymbolLayer() {
    if (observer && renderer)
      renderer->RemoveObserver(observer);
  }
  int lastHead = -1, lastThickness = -1;
  void appearance(const SymbolStyle &style) {
    if (lastHead != style.head || lastThickness != style.thickness) {
      lastHead = style.head;
      lastThickness = style.thickness;
      if (style.head == 2) {
        solid->SetShaftRadius(.015 + .009 * style.thickness);
        glyph->SetSourceConnection(solid->GetOutputPort());
      } else {
        vtkNew<vtkPoints> nodes;
        vtkNew<vtkCellArray> lines;
        nodes->InsertNextPoint(0, 0, 0);
        nodes->InsertNextPoint(1, 0, 0);
        lines->InsertNextCell(2);
        lines->InsertCellPoint(0);
        lines->InsertCellPoint(1);
        if (style.head == 1)
          for (int d : {-1, 1})
            for (int axis : {0, 1}) {
              auto end = nodes->InsertNextPoint(.73, axis ? 0 : .095 * d,
                                                axis ? .095 * d : 0);
              lines->InsertNextCell(2);
              lines->InsertCellPoint(1);
              lines->InsertCellPoint(end);
            }
        wire->SetPoints(nodes);
        wire->SetLines(lines);
        glyph->SetSourceData(wire);
        actor->GetProperty()->SetLineWidth(1. + style.thickness);
      }
    }
    glyph->SetScalarVisibility(!style.uniform);
    legend->SetVisibility(!style.uniform);
    actor->SetVisibility(style.size > 0);
    auto c = style.color;
    actor->GetProperty()->SetColor(c.redF(), c.greenF(), c.blueF());
    colors->SetNumberOfTableValues(style.intervals);
    colors->SetHueRange(style.spectrum == 1 ? 0. : .667,
                        style.spectrum == 1 ? .667 : 0.);
    double saturation = style.spectrum == 2 ? 0 : 1;
    colors->SetSaturationRange(saturation, saturation);
    colors->SetValueRange(style.spectrum == 2 ? .15 : 1., 1.);
    colors->Build();
  }
  SymbolLayer() {
    mask->SetName("SymbolMask");
    glyph->SetMaskArray(mask->GetName());
    glyph->MaskingOn();
    lengths->SetName("SymbolLength");
    glyph->SetScaleModeToScaleByMagnitude();
    glyph->SetOrientationArray("SymbolDirection");
    glyph->SetScaleArray(lengths->GetName());
    glyph->SetScalarModeToUsePointFieldData();
    glyph->SelectColorArray("SymbolValue");
    glyph->SetColorModeToMapScalars();
    glyph->SetLookupTable(colors);
    glyph->UseLookupTableScalarRangeOn();
    glyph->SetInputData(data);
    arrows->SetName("SymbolDirection");
    arrows->SetNumberOfComponents(3);
    values->SetName("SymbolValue");
    colors->SetHueRange(.667, 0);
    colors->Build();
    actor->SetMapper(glyph);
    actor->PickableOff();
    legend->SetLookupTable(colors);
    legend->SetNumberOfLabels(5);
    legend->SetLabelFormat("%.3g");
    legend->SetPosition(.81, .16);
    legend->SetWidth(.17);
    legend->SetHeight(.66);
    legend->PickableOff();
  }
};
QStringList CaeViewports::symbolNames(VtkViewer *v) const {
  QStringList names;
  if (v->mode_ != VtkViewer::DataMode::Exodus || !v->geom_)
    return names;
  auto data = v->geom_->GetOutput()->GetPointData();
  for (int i = 0; i < data->GetNumberOfArrays(); ++i) {
    auto a = data->GetArray(i);
    if (a && a->GetName() && a->GetNumberOfComponents() == 3)
      names << QString::fromUtf8(a->GetName());
  }
  return names;
}
void CaeViewports::removeSymbols(VtkViewer *v) {
  if (auto layer = layers.take(v)) {
    v->result_viewport_->set_symbol_plot(false);
    v->renderer_->RemoveActor(layer->actor);
    v->renderer_->RemoveViewProp(layer->legend);
    bool show = v->array_combo_->currentData().isValid();
    v->mapper_->SetScalarVisibility(show);
    v->actor_->GetMapper()->SetScalarVisibility(show);
    v->scalar_bar_->SetVisibility(show);
  }
  if (v == w->viewer_ && arrowToggle) {
    QSignalBlocker lock(arrowToggle);
    arrowToggle->setChecked(false);
  }
}
void CaeViewports::drawSymbols(VtkViewer *v) {
  const auto spec = symbolSpecs.value(v);
  if (!spec.visible) {
    if (layers.contains(v))
      removeSymbols(v);
    return;
  }
  auto mapper = vtkDataSetMapper::SafeDownCast(v->actor_->GetMapper());
  if (!mapper)
    return;
  mapper->Update();
  auto surface = vtkPolyData::SafeDownCast(mapper->GetInput());
  auto field =
      surface
          ? surface->GetPointData()->GetArray(spec.name.toUtf8().constData())
          : nullptr;
  if (!field || field->GetNumberOfComponents() != 3 ||
      field->GetNumberOfTuples() != surface->GetNumberOfPoints()) {
    removeSymbols(v);
    return;
  }
  auto &ptr = layers[v];
  if (!ptr) {
    ptr = std::make_shared<SymbolLayer>();
    v->result_viewport_->set_symbol_plot(true);
    v->renderer_->AddActor(ptr->actor);
    v->renderer_->AddViewProp(ptr->legend);
  }
  auto &layer = *ptr;
  layer.data->ShallowCopy(surface);
  vtkIdType n = field->GetNumberOfTuples();
  layer.arrows->SetNumberOfTuples(n);
  layer.values->SetNumberOfTuples(n);
  layer.mask->SetNumberOfTuples(n);
  layer.lengths->SetNumberOfTuples(n);
  const auto &style = spec.style;
  auto base = v->geom_->GetOutput();
  auto reference =
      base->GetPointData()->GetArray(spec.name.toUtf8().constData());
  double peak = 0;
  if (reference) {
    double range[2];
    reference->GetFiniteRange(range, spec.component);
    peak = std::max(std::abs(range[0]), std::abs(range[1]));
  }
  if (harmonic && scaled.contains(v)) {
    auto geom = ComplexGeometry::SafeDownCast(v->geom_);
    if (geom)
      peak = geom->amplitude("P:" + spec.name, spec.component, peak);
  }
  for (vtkIdType i = 0; i < n; ++i) {
    double a[3];
    field->GetTuple(i, a);
    double value = std::hypot(a[0], a[1], a[2]);
    if (spec.component >= 0) {
      value = a[spec.component];
      for (int c = 0; c < 3; ++c)
        if (c != spec.component)
          a[c] = 0.;
    }
    layer.arrows->SetTuple(i, a);
    layer.values->SetValue(i, value);
    layer.lengths->SetValue(i, style.constant ? 1. : std::abs(value));
    // Sample by stable surface index to avoid flicker during an animation.
    quint32 sample = quint32(i + 1) * 2654435761u;
    layer.mask->SetValue(i, std::isfinite(value) && value != 0. &&
                                (sample >> 16) * 100u <
                                    quint32(style.density) * 65536u);
  }
  layer.mask->Modified();
  layer.lengths->Modified();
  layer.data->GetPointData()->AddArray(layer.mask);
  layer.data->GetPointData()->AddArray(layer.lengths);
  layer.arrows->Modified();
  layer.values->Modified();
  layer.data->GetPointData()->AddArray(layer.arrows);
  layer.data->GetPointData()->AddArray(layer.values);
  double range[2];
  layer.values->GetFiniteRange(range);
  if (!(range[1] > range[0])) {
    range[0] = std::min(0., range[0]);
    range[1] = std::max(0., range[1]);
    if (!(range[1] > range[0])) {
      range[0] = 0;
      range[1] = 1;
    }
  }
  layer.colors->SetRange(range);
  layer.appearance(style);
  double b[6];
  base->GetBounds(b);
  const auto model = std::max({b[1] - b[0], b[3] - b[2], b[5] - b[4]});
  layer.basis(v->renderer_, style, model, style.constant ? 1. : peak);
  layer.glyph->SetClippingPlanes(mapper->GetClippingPlanes());
  auto title =
      spec.name +
      (spec.component < 0 ? " RESULTANT" : QString::number(spec.component + 1));
  layer.legend->SetTitle(title.toUtf8().constData());
  mapper->ScalarVisibilityOff();
  v->scalar_bar_->VisibilityOff();
  if (v == w->viewer_ && arrowToggle) {
    QSignalBlocker lock(arrowToggle);
    arrowToggle->setChecked(true);
  }
}
void CaeViewports::restoreSymbols(VtkViewer *v, SymbolSpec spec) {
  if (!spec.name.isEmpty() && !symbolNames(v).contains(spec.name))
    spec = {};
  symbolSpecs[v] = spec;
  if (!spec.visible && !layers.contains(v))
    return;
  if (scaled.contains(v))
    drawScale(v);
  else {
    drawSymbols(v);
    v->render_window_->Render();
  }
}
void CaeViewports::setSymbolPlot(bool visible, std::optional<bool> deformed) {
  auto apply = [&](VtkViewer *v) {
    auto spec = symbolSpecs.value(v);
    if (visible) {
      auto names = symbolNames(v);
      if (names.empty())
        return;
      if (!names.contains(spec.name)) {
        auto current = v->deform_vector_->currentData().toString();
        spec.name = names.contains(current) ? current : names.first();
      }
    }
    spec.visible = visible;
    if (deformed)
      v->deform_enable_->setChecked(*deformed);
    restoreSymbols(v, spec);
  };
  apply(w->viewer_);
  if (sharePlotState)
    for (int id : peers.keys())
      if (linked(id) && peers[id].module == 11)
        apply(peers[id].viewer);
  syncFieldBar();
  refresh();
}
void CaeViewports::bindSymbols(QCheckBox *box) {
  arrowToggle = box;
  box->setChecked(symbolSpecs.value(w->viewer_).visible);
  box->setEnabled(!symbolNames(w->viewer_).isEmpty());
  connect(box, &QCheckBox::toggled, this, [this, box](bool on) {
    if (arrowToggle == box)
      setSymbolPlot(on);
  });
}
void CaeViewports::symbolMenu() {
  auto options = new QAction("符号…", w);
  options->setObjectName("symbolOptionsAction");
  connect(options, &QAction::triggered, this, &CaeViewports::symbolOptions);
  auto menu = w->menuBar()->addMenu("绘图");
  menu->setObjectName("fieldPlotMenu");
  for (bool symbols : {false, true}) {
    auto sub = menu->addMenu(symbols ? "符号" : "云图");
    for (bool deformed : {true, false}) {
      auto item = sub->addAction(deformed ? "在变形形状上" : "在未变形形状上");
      item->setObjectName(QString(symbols ? "symbol" : "contour") +
                          (deformed ? "Deformed" : "Undeformed"));
      connect(item, &QAction::triggered, this, [this, symbols, deformed] {
        if (w->viewer_->mode_ == VtkViewer::DataMode::Exodus)
          setSymbolPlot(symbols, deformed);
      });
    }
    connect(menu, &QMenu::aboutToShow, this, [this, symbols, sub] {
      sub->setEnabled(!w->cae_xy_->plotting() &&
                      w->viewer_->mode_ == VtkViewer::DataMode::Exodus &&
                      (!symbols || !symbolNames(w->viewer_).empty()));
    });
  }
  auto show = [menu](int tab) { menu->menuAction()->setVisible(tab == 11); };
  connect(w->module_tabs_, &QTabBar::currentChanged, this, show);
  show(w->module_tabs_->currentIndex());
}
void CaeViewports::fieldOutput() {
  auto v = w->viewer_;
  if (fieldDialog && fieldDialog->isVisible()) {
    fieldDialog->raise();
    fieldDialog->activateWindow();
    return;
  }
  if (v->mode_ != VtkViewer::DataMode::Exodus || w->cae_xy_->plotting()) {
    w->statusBar()->showMessage("请先打开场结果。", 4000);
    return;
  }
  auto dialog = new QDialog(w);
  fieldDialog = dialog;
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle("场输出");
  dialog->setObjectName("fieldOutputDialog");
  auto layout = new QVBoxLayout(dialog);
  auto tabs = new QTabWidget;
  tabs->setObjectName("fieldOutputTabs");
  layout->addWidget(tabs);
  auto add = [&](QString title, QString id, QComboBox *source) {
    auto list = new QListWidget;
    list->setObjectName(id);
    for (int i = 0; i < source->count(); ++i) {
      auto item = new QListWidgetItem(source->itemText(i), list);
      item->setData(Qt::UserRole, source->itemData(i));
    }
    list->setCurrentRow(source->currentIndex());
    tabs->addTab(list, title);
    return list;
  };
  auto primary = add("主变量", "fieldPrimary", v->array_combo_);
  auto deformation = add("变形变量", "fieldDeformed", v->deform_vector_);
  auto symbols = new QWidget;
  tabs->addTab(symbols, "符号变量");
  auto grid = new QGridLayout(symbols);
  auto list = new QTreeWidget;
  list->setObjectName("symbolNames");
  list->setHeaderLabels({"名称", "描述"});
  list->setRootIsDecorated(false);
  auto geometry = ComplexGeometry::SafeDownCast(v->geom_);
  auto selected = symbolSpecs.value(v);
  auto current = selected.name.isEmpty()
                     ? v->deform_vector_->currentData().toString()
                     : selected.name;
  for (auto name : symbolNames(v)) {
    bool complex = geometry && geometry->contains("P:" + name);
    auto row = new QTreeWidgetItem(
        list, QStringList{name, complex ? "* 节点矢量" : "节点矢量"});
    if (current == name)
      list->setCurrentItem(row);
  }
  if (!list->currentItem() && list->topLevelItemCount())
    list->setCurrentItem(list->topLevelItem(0));
  grid->addWidget(list, 0, 0, 1, 2);
  grid->addWidget(new QLabel("矢量量"), 1, 0);
  grid->addWidget(new QLabel("分量"), 1, 1);
  auto resultant = new QRadioButton("合量");
  auto component = new QRadioButton("选定分量");
  resultant->setObjectName("symbolResultant");
  component->setObjectName("symbolSelected");
  grid->addWidget(resultant, 2, 0);
  grid->addWidget(component, 3, 0);
  auto components = new QListWidget;
  components->setObjectName("symbolComponents");
  components->setMaximumHeight(86);
  grid->addWidget(components, 2, 1, 2, 1);
  auto refresh = [=] {
    components->clear();
    auto row = list->currentItem();
    if (!row)
      return;
    for (int i = 1; i <= 3; ++i)
      components->addItem(row->text(0) + QString::number(i));
    int c = selected.name == row->text(0) ? selected.component : -1;
    components->setCurrentRow(std::max(c, 0));
    (c < 0 ? resultant : component)->setChecked(true);
    components->setEnabled(c >= 0);
  };
  connect(component, &QRadioButton::toggled, components, &QWidget::setEnabled);
  connect(list, &QTreeWidget::currentItemChanged, dialog, refresh);
  refresh();
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply |
                           QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  auto apply = buttons->button(QDialogButtonBox::Apply);
  auto ok = buttons->button(QDialogButtonBox::Ok);
  auto cancel = buttons->button(QDialogButtonBox::Cancel);
  apply->setObjectName("fieldApply");
  apply->setText("应用");
  ok->setObjectName("fieldOK");
  ok->setText("确定");
  cancel->setObjectName("fieldCancel");
  cancel->setText("取消");
  auto enabled = [=] {
    bool valid = tabs->currentIndex() == 0 ? primary->currentItem() != nullptr
                 : tabs->currentIndex() == 1
                     ? deformation->currentItem() != nullptr
                     : list->currentItem() != nullptr;
    apply->setEnabled(valid);
    ok->setEnabled(valid);
  };
  connect(tabs, &QTabWidget::currentChanged, dialog, enabled);
  if (selected.visible)
    tabs->setCurrentIndex(2);
  enabled();
  auto commit = [=] {
    if (tabs->currentIndex() != 2) {
      auto source =
          tabs->currentIndex() == 0 ? v->array_combo_ : v->deform_vector_;
      auto chosen = tabs->currentIndex() == 0 ? primary : deformation;
      auto key = chosen->currentItem()->data(Qt::UserRole);
      int i = source->findData(key);
      if (i >= 0)
        source->setCurrentIndex(i);
      if (tabs->currentIndex() == 1)
        chooseDeformation(key.toString());
      return;
    }
    chooseSymbol(list->currentItem()->text(0),
                 component->isChecked() ? components->currentRow() : -1);
  };
  connect(apply, &QPushButton::clicked, dialog, commit);
  connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
    commit();
    dialog->accept();
  });
  connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
  dialog->resize(435, 390);
  dialog->show();
}
} // namespace gmp
#endif
