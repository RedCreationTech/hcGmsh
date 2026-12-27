#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeViewports.h"
#include "gmp/ResultViewport.h"
#include <vtkActor.h>
#include <vtkCompositeDataGeometryFilter.h>
#include <vtkDataSetMapper.h>
#include <vtkPolyData.h>
#include <vtkProperty.h>
#include <vtkScalarBarActor.h>

namespace gmp {
struct CaeViewports::ShapeLayer {
  vtkNew<vtkPolyData> original;
  vtkNew<vtkActor> actor;
  vtkNew<vtkDataSetMapper> mapper;
  ShapeLayer() {
    actor->SetMapper(mapper);
    actor->PickableOff();
    mapper->SetInputData(original);
  }
};
int CaeViewports::plotState(VtkViewer *v) const {
  int current = symbolSpecs.value(v).plots;
  return current                          ? current
         : v->deform_enable_->isChecked() ? ContourD
                                          : ContourU;
}
void CaeViewports::applyStyle(vtkProperty *prop,
                              const SuperimposeStyle &style) {
  prop->SetRepresentation(style.wire ? VTK_WIREFRAME : VTK_SURFACE);
  prop->SetEdgeVisibility(style.edges);
  auto face = style.wire ? style.edge : style.face;
  prop->SetColor(face.redF(), face.greenF(), face.blueF());
  prop->SetEdgeColor(style.edge.redF(), style.edge.greenF(),
                     style.edge.blueF());
  prop->SetOpacity(!style.wire && style.translucent ? style.opacity : 1.);
}
void CaeViewports::removeShape(VtkViewer *v) {
  if (auto saved = originalProperties.take(v))
    v->actor_->SetProperty(saved);
  if (auto layer = shapes.take(v))
    v->renderer_->RemoveActor(layer->actor);
  v->result_viewport_->hide_primary_colors(false);
}
vtkPolyData *CaeViewports::drawShapes(VtkViewer *v, vtkPolyData *surface) {
  const auto spec = symbolSpecs.value(v);
  if (spec.common) {
    if (!originalProperties.contains(v)) {
      originalProperties[v] = v->actor_->GetProperty();
      vtkNew<vtkProperty> custom;
      custom->DeepCopy(v->actor_->GetProperty());
      v->actor_->SetProperty(custom);
    }
    applyStyle(v->actor_->GetProperty(), *spec.common);
  }
  const int state = plotState(v);
  const bool warped = state & DeformedPlots;
  const bool field = v->array_combo_->currentData().isValid();
  const bool colors = state & (warped ? ContourD : ContourU);
  v->result_viewport_->hide_primary_colors(!colors);
  v->mapper_->SetScalarVisibility(colors && field);
  auto main = v->actor_->GetMapper();
  main->SetScalarVisibility(colors && field);
  v->scalar_bar_->SetVisibility((state & Contours) && field);
  auto source = v->geom_->GetOutput();
  if (!warped || !(state & UndeformedPlots) || !source ||
      surface->GetNumberOfPoints() != source->GetNumberOfPoints()) {
    if (auto layer = shapes.take(v))
      v->renderer_->RemoveActor(layer->actor);
    return nullptr;
  }
  auto &ptr = shapes[v];
  if (!ptr) {
    ptr = std::make_shared<ShapeLayer>();
    v->renderer_->AddActor(ptr->actor);
  }
  // Keep the displayed phase and field but use unwarped coordinates.
  const auto &style = spec.super;
  auto &layer = *ptr;
  layer.original->ShallowCopy(surface);
  if (!style.offset)
    layer.original->SetPoints(source->GetPoints());
  else {
    vtkNew<vtkPoints> pts;
    pts->SetDataTypeToDouble();
    pts->SetNumberOfPoints(source->GetNumberOfPoints());
    for (vtkIdType i = 0; i < source->GetNumberOfPoints(); ++i) {
      double p[3];
      source->GetPoint(i, p);
      for (int j = 0; j < 3; ++j)
        p[j] += style.delta[style.offset == 1 ? 0 : j];
      pts->SetPoint(i, p);
    }
    layer.original->SetPoints(pts);
  }
  applyStyle(layer.actor->GetProperty(), style);
  layer.mapper->SetClippingPlanes(main->GetClippingPlanes());
  layer.mapper->SetScalarVisibility(field && (state & ContourU));
  layer.mapper->SetScalarMode(main->GetScalarMode());
  if (main->GetArrayName())
    layer.mapper->SelectColorArray(main->GetArrayName());
  layer.mapper->SetArrayComponent(main->GetArrayComponent());
  layer.mapper->SetLookupTable(main->GetLookupTable());
  layer.mapper->SetScalarRange(main->GetScalarRange());
  return layer.original;
}
void CaeViewports::selectPlot(int request, bool replace) {
  auto active = w->viewer_;
  if (active->mode_ != VtkViewer::DataMode::Exodus || w->cae_xy_->plotting())
    return;
  auto spec = symbolSpecs.value(active);
  int state = plotState(active);
  if (!request) {
    spec.multiple = !spec.multiple;
    if (!spec.multiple)
      for (int mask : {Original, Warped, Contours, Symbols, Materials})
        if (state & mask) {
          state &= mask;
          break;
        }
  } else if (spec.multiple && !replace) {
    if ((state & request) == request) {
      if (state != request)
        state &= ~request;
    } else
      state |= request;
  } else
    state = request;
  auto apply = [&](VtkViewer *v) {
    if (v->mode_ != VtkViewer::DataMode::Exodus)
      return;
    auto next = symbolSpecs.value(v);
    if ((state & Materials) && !odbFiles.contains(v->current_file())) {
      w->statusBar()->showMessage(
          "材料方向图需要包含积分点局部方向的输出数据库。", 4500);
      return;
    }
    auto names = symbolNames(v);
    if (((state & DeformedPlots) && !v->deform_vector_->count()) ||
        ((state & Symbols) && names.empty())) {
      w->statusBar()->showMessage("该视口缺少所需的变形或符号变量。", 4000);
      return;
    }
    if ((state & Symbols) && !names.contains(next.name)) {
      auto current = v->deform_vector_->currentData().toString();
      next.name = names.contains(current) ? current : names.first();
      next.component = -1;
    }
    next.plots = state;
    next.multiple = spec.multiple;
    QScopedValueRollback<bool> lock(changingPlot, true);
    v->deform_enable_->setChecked(state & DeformedPlots);
    restoreSymbols(v, next);
    v->renderer_->ResetCameraClippingRange();
    v->render_window_->Render();
  };
  apply(active);
  if (sharePlotState)
    for (int id : peers.keys())
      if (linked(id) && peers[id].module == 11)
        apply(peers[id].viewer);
  syncFieldBar();
  refresh();
}
void CaeViewports::updatePlotActions() {
  if (!multiPlot || w->teardown_)
    return;
  auto v = w->viewer_;
  bool ready = v->mode_ == VtkViewer::DataMode::Exodus && v->geom_ &&
               w->cae_xy_ && !w->cae_xy_->plotting();
  bool symbols = ready && !symbolNames(v).empty();
  int state = ready ? plotState(v) : 0;
  multiPlot->setEnabled(ready);
  multiPlot->setChecked(ready && symbolSpecs.value(v).multiple);
  for (auto i = plotActions.begin(); i != plotActions.end(); ++i) {
    int mask = i.key();
    i.value()->setEnabled(
        ready && (symbols || !(mask & Symbols)) &&
        (!(mask & Materials) || odbFiles.contains(v->current_file())) &&
        (v->deform_vector_->count() || !(mask & DeformedPlots)));
    i.value()->setChecked((state & mask) == mask);
  }
}
void CaeViewports::shapeMenu(QMenu *menu) {
  auto bar = w->findChild<QToolBar *>("caeFieldBar");
  bar->addSeparator();
  auto add = [&](QMenu *owner, QString title, QString key, int mask,
                 QString label = {}) {
    auto a = owner->addAction(title);
    a->setCheckable(true);
    a->setObjectName(key);
    if (!mask)
      multiPlot = a;
    else
      plotActions.insert(mask, a);
    if (!label.isEmpty()) {
      auto btn = new QToolButton;
      btn->setDefaultAction(a);
      btn->setToolButtonStyle(Qt::ToolButtonTextOnly);
      a->setIconText(label);
      bar->addWidget(btn);
    }
    connect(a, &QAction::triggered, this, [this, mask] { selectPlot(mask); });
  };
  add(menu, "未变形形状", "plotOriginal", Original, "未变形");
  add(menu, "变形形状", "plotWarped", Warped, "变形");
  for (bool sym : {false, true}) {
    auto sub = menu->addMenu(sym ? "符号" : "云图");
    QString prefix = sym ? "symbol" : "contour";
    add(sub, "在未变形形状上", prefix + "Undeformed", sym ? SymbolU : ContourU);
    add(sub, "在变形形状上", prefix + "Deformed", sym ? SymbolD : ContourD);
    add(sub, "在两种形状上", prefix + "Both", sym ? Symbols : Contours);
  }
  auto material = menu->addMenu("材料方向");
  material->setObjectName("materialPlotMenu");
  add(material, "在未变形形状上", "materialUndeformed", MaterialU);
  add(material, "在变形形状上", "materialDeformed", MaterialD);
  add(material, "在两种形状上", "materialBoth", Materials);
  auto shortcut = new QToolButton;
  shortcut->setObjectName("materialPlotTool");
  shortcut->setText("材料方向");
  shortcut->setToolTip("在未变形形状、变形形状或两者上显示积分点材料方向");
  shortcut->setPopupMode(QToolButton::InstantPopup);
  shortcut->setMenu(material);
  bar->addWidget(shortcut);
  connect(material, &QMenu::aboutToShow, this,
          &CaeViewports::updatePlotActions);
  auto contours = new QAction("云图…", w);
  contours->setObjectName("contourOptionsAction");
  connect(contours, &QAction::triggered, this, &CaeViewports::contourOptions);
  auto options = new QAction("材料方向…", w);
  options->setObjectName("materialOptionsAction");
  connect(options, &QAction::triggered, this, &CaeViewports::materialOptions);
  menu->addSeparator();
  add(menu, "允许多个绘图状态", "plotMultiple", 0, "允许多个绘图状态");
  connect(menu, &QMenu::aboutToShow, this, &CaeViewports::updatePlotActions);
  auto action = new QAction("叠加…", w);
  action->setObjectName("superimposeOptions");
  connect(action, &QAction::triggered, this, [this] { shapeOptions(false); });
  auto common = new QAction("通用…", w);
  common->setObjectName("commonPlotOptions");
  connect(common, &QAction::triggered, this, [this] { shapeOptions(true); });
}
void CaeViewports::shapeOptions(bool common) {
  auto v = w->viewer_;
  if (superDialog && superDialog->isVisible()) {
    if (superDialog->property("common").toBool() == common) {
      superDialog->raise();
      return;
    }
    superDialog->reject();
  }
  if (v->mode_ != VtkViewer::DataMode::Exodus || w->cae_xy_->plotting()) {
    w->statusBar()->showMessage("请先打开场结果。", 4000);
    return;
  }
  auto d = new QDialog(w);
  superDialog = d;
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setProperty("common", common);
  d->setWindowTitle(common ? "通用绘图选项" : "叠加绘图选项");
  auto layout = new QVBoxLayout(d);
  auto tabs = new QTabWidget;
  tabs->setObjectName("superTabs");
  layout->addWidget(tabs);
  auto form = [](QTabWidget *tabs, QString label) {
    auto page = new QWidget;
    tabs->addTab(page, label);
    return new QFormLayout(page);
  };
  auto spec = symbolSpecs.value(v);
  auto style = spec.super;
  if (common) {
    if (spec.common)
      style = *spec.common;
    else {
      auto prop = v->actor_->GetProperty();
      style.translucent = prop->GetOpacity() < 1.;
      if (style.translucent)
        style.opacity = prop->GetOpacity();
      style.wire = prop->GetRepresentation() == VTK_WIREFRAME;
      style.edges = prop->GetEdgeVisibility();
      auto color = [](double *c) { return QColor::fromRgbF(c[0], c[1], c[2]); };
      style.face = color(prop->GetColor());
      style.edge = color(prop->GetEdgeColor());
    }
  }
  auto basic = form(tabs, "基本");
  auto render = new QComboBox;
  render->setObjectName("superRender");
  render->addItems({"着色", "线框"});
  render->setCurrentIndex(style.wire);
  basic->addRow("渲染样式", render);
  auto edges = new QCheckBox("显示单元边");
  edges->setObjectName("superEdges");
  edges->setChecked(style.edges);
  basic->addRow(edges);
  auto colors = form(tabs, "颜色与样式");
  auto color = [=](QString title, QColor initial) {
    auto button = new QPushButton;
    auto set = [=](QColor value) {
      button->setText(value.name().toUpper());
      button->setStyleSheet(
          QString("background:%1;color:%2")
              .arg(value.name(), value.lightness() > 128 ? "black" : "white"));
    };
    set(initial);
    connect(button, &QPushButton::clicked, d, [=] {
      auto picker = new QColorDialog(QColor(button->text()), d);
      picker->setWindowTitle(title);
      picker->setObjectName("superColorPicker");
      picker->setOption(QColorDialog::DontUseNativeDialog);
      picker->setAttribute(Qt::WA_DeleteOnClose);
      connect(picker, &QColorDialog::colorSelected, button, set);
      picker->open();
    });
    colors->addRow(title, button);
    return button;
  };
  auto face = color("面颜色", style.face), edge = color("边颜色", style.edge);
  face->setObjectName("superFace");
  edge->setObjectName("superEdge");
  auto other = new QTabWidget;
  other->setObjectName("superOther");
  tabs->addTab(other, "其他");
  auto alpha = form(other, "半透明");
  auto translucent = new QCheckBox("应用半透明");
  translucent->setChecked(style.translucent);
  translucent->setObjectName("superTranslucent");
  alpha->addRow(translucent);
  auto opacity = new QDoubleSpinBox;
  opacity->setObjectName("superOpacity");
  opacity->setRange(0, 1);
  opacity->setSingleStep(.05);
  opacity->setValue(style.opacity);
  auto slider = new QSlider(Qt::Horizontal);
  slider->setObjectName("opacitySlider");
  slider->setRange(0, 100);
  slider->setValue(qRound(style.opacity * 100));
  connect(slider, &QSlider::valueChanged, d,
          [opacity](int n) { opacity->setValue(.01 * n); });
  connect(opacity, &QDoubleSpinBox::valueChanged, d,
          [slider](double n) { slider->setValue(qRound(n * 100)); });
  auto line = new QHBoxLayout;
  line->addWidget(slider);
  line->addWidget(opacity);
  alpha->addRow("不透明度", line);
  auto offset = form(other, "偏移");
  other->setTabVisible(1, !common);
  auto mode = new QComboBox;
  mode->setObjectName("superOffset");
  mode->addItems({"无", "均匀", "非均匀"});
  mode->setCurrentIndex(style.offset);
  offset->addRow("偏移方式", mode);
  QList<QDoubleSpinBox *> delta;
  for (int j = 0; j < 3; ++j) {
    auto box = new QDoubleSpinBox;
    box->setDecimals(8);
    box->setRange(-1e12, 1e12);
    box->setSingleStep(.001);
    box->setObjectName("superDelta" + QString::number(j));
    box->setValue(style.delta[j]);
    delta << box;
    offset->addRow(QString("XYZ").mid(j, 1), box);
  }
  auto update = [=] {
    bool shaded = !render->currentIndex();
    face->setEnabled(shaded);
    edges->setEnabled(shaded);
    translucent->setEnabled(shaded);
    opacity->setEnabled(shaded && translucent->isChecked());
    slider->setEnabled(opacity->isEnabled());
    int index = mode->currentIndex();
    qobject_cast<QLabel *>(offset->labelForField(delta[0]))
        ->setText(index == 1 ? "偏移量" : "X");
    for (int j = 0; j < 3; ++j)
      offset->setRowVisible(delta[j], index == 2 || (j == 0 && index == 1));
  };
  connect(render, &QComboBox::currentIndexChanged, d, update);
  connect(translucent, &QCheckBox::toggled, d, update);
  connect(mode, &QComboBox::currentIndexChanged, d, update);
  update();
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply |
                           QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  auto apply = buttons->button(QDialogButtonBox::Apply);
  apply->setText("应用");
  apply->setObjectName("superApply");
  buttons->button(QDialogButtonBox::Ok)->setText("确定");
  buttons->button(QDialogButtonBox::Cancel)->setText("取消");
  buttons->button(QDialogButtonBox::Ok)->setObjectName("superOK");
  buttons->button(QDialogButtonBox::Cancel)->setObjectName("superCancel");
  auto commit = [=] {
    SuperimposeStyle next;
    next.wire = render->currentIndex();
    next.edges = edges->isChecked();
    next.face = QColor(face->text());
    next.edge = QColor(edge->text());
    next.translucent = translucent->isChecked();
    next.opacity = opacity->value();
    next.offset = mode->currentIndex();
    for (int j = 0; j < 3; ++j)
      next.delta[j] = delta[j]->value();
    auto set = [&](VtkViewer *target) {
      auto spec = symbolSpecs.value(target);
      if (common) {
        spec.common = next;
        spec.plots = plotState(target);
      } else
        spec.super = next;
      restoreSymbols(target, spec);
    };
    set(v);
    if (sharePlotOptions)
      for (int id : peers.keys())
        if (linked(id) && peers[id].module == 11)
          set(peers[id].viewer);
  };
  connect(apply, &QPushButton::clicked, d, commit);
  connect(buttons, &QDialogButtonBox::accepted, d, [=] {
    commit();
    d->accept();
  });
  connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::reject);
  connect(w->module_tabs_, &QTabBar::currentChanged, d, &QDialog::reject);
  d->resize(412, 305);
  d->show();
}
} // namespace gmp
#endif
