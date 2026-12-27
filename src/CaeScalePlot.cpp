#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeComplexField.h"
#include "CaeElementReader.h"
#include "CaeViewports.h"
#include "gmp/ResultViewport.h"
#include <vtkActor.h>
#include <vtkCellData.h>
#include <vtkCompositeDataGeometryFilter.h>
#include <vtkDataSetMapper.h>
#include <vtkDoubleArray.h>
#include <vtkLookupTable.h>
#include <vtkOutlineFilter.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkScalarBarActor.h>
#include <vtkWarpVector.h>

namespace gmp {
// The reader and normal mapper keep the solver frame. Only the actor,
// legend and glyphs use the temporary presentation pipeline.
struct CaeViewports::ScalePlot {
  vtkNew<vtkPolyData> frame;
  vtkNew<vtkDoubleArray> primary, vector, world;
  vtkNew<vtkWarpVector> deform;
  vtkNew<vtkDataSetMapper> mapper;
  vtkNew<vtkLookupTable> colors;

  static void multiply(vtkFieldData *fields, const QByteArray &name,
                       vtkDoubleArray *dest, double factor) {
    auto a = fields->GetArray(name.constData());
    if (!a)
      return;
    dest->SetName(name.constData());
    int count = a->GetNumberOfComponents();
    dest->SetNumberOfComponents(count);
    dest->SetNumberOfTuples(a->GetNumberOfTuples());
    auto values = dest->GetPointer(0);
    for (vtkIdType i = 0; i < a->GetNumberOfTuples(); ++i) {
      a->GetTuple(i, values);
      for (int j = 0; j < count; ++j)
        values[j] *= factor;
      values += count;
    }
    dest->Modified();
    fields->AddArray(dest);
  }
};

void CaeViewports::drawScale(VtkViewer *v) {
  if (!v->geom_ || !v->actor_ || !v->mapper_ || !v->lut_)
    return;
  auto &ptr = scaled[v];
  if (!ptr)
    ptr = std::make_shared<ScalePlot>();
  auto &plot = *ptr;
  // Select before copying the frame. The previous angle may have hidden
  // every node, so projecting only the existing surface would lose results.
  if (harmonic && complexGroup(v)) {
    QScopedValueRollback<bool> guard(seeking, true);
    QScopedValueRollback<bool> isolate(busy, true);
    refreshValueGroup(v);
  }
  auto factor = sequence.factor(movieOptions.fullCycle);
  auto key = v->array_combo_->currentData().toString();
  auto name = key.mid(2).toUtf8();
  auto vector = v->deform_vector_->currentData().toString().toUtf8();
  bool point = key.startsWith("P:");
  auto source = v->geom_->GetOutput();
  plot.frame->ShallowCopy(source);
  auto points = plot.frame->GetPointData();
  vtkDataSetAttributes *fields = points;
  if (!point)
    fields = plot.frame->GetCellData();
  auto field = fields->GetArray(name.constData());
  int component = field && field->GetNumberOfComponents() > 1
                      ? v->result_viewport_->primary_component()
                      : 0;
  auto geometry = ComplexGeometry::SafeDownCast(v->geom_);
  bool angular = geometry && geometry->angularReady();
  if (angular && point && component >= 0) {
    auto at = ComplexGeometry::angularKey(key.mid(2), component);
    if (auto scalar = points->GetArray(at.constData())) {
      name = at;
      field = scalar;
      component = 0;
    }
  }
  bool magnitude = component < 0;
  double bound = 0;
  if (harmonic) {
    bound = geometry->harmonicFrame(plot.frame, key,
                                    sequence.angle(movieOptions.fullCycle));
  } else {
    if (field)
      ScalePlot::multiply(fields, name, plot.primary, factor);
    if (!vector.isEmpty() && (!point || name != vector))
      ScalePlot::multiply(points, vector, plot.vector, factor);
    const auto spec = symbolSpecs.value(v);
    auto at = ComplexGeometry::angularKey(spec.name, spec.component);
    if (angular && spec.visible() && points->HasArray(at.constData())) {
      if (name != at) {
        vtkNew<vtkDoubleArray> extra;
        ScalePlot::multiply(points, at, extra, factor);
      }
    } else if (spec.visible() && spec.name.toUtf8() != vector &&
               (!point || name != spec.name.toUtf8())) {
      vtkNew<vtkDoubleArray> extra;
      ScalePlot::multiply(points, spec.name.toUtf8(), extra, factor);
    }
  }
  auto warp = geometry && geometry->relativeShape() && vector == "U"
                  ? QByteArray(ComplexGeometry::relativeU)
                  : vector;
  const auto association =
      ComplexGeometry::warpAssociation(plot.frame, warp.constData());
  if (!harmonic && association == vtkDataObject::FIELD_ASSOCIATION_NONE)
    ScalePlot::multiply(plot.frame->GetFieldData(), warp, plot.world, factor);
  auto u = points->GetArray(vector.constData());
  if (v->deform_enable_->isChecked() && u && u->GetNumberOfComponents() == 3) {
    plot.deform->SetInputData(plot.frame);
    plot.deform->SetInputArrayToProcess(0, 0, 0, association, warp.constData());
    plot.deform->SetScaleFactor(v->deform_scale_->value());
    plot.deform->SetOutputPointsPrecision(vtkAlgorithm::DOUBLE_PRECISION);
    plot.mapper->SetInputConnection(plot.deform->GetOutputPort());
  } else
    plot.mapper->SetInputData(plot.frame);
  plot.mapper->SetClippingPlanes(v->mapper_->GetClippingPlanes());
  plot.mapper->SetScalarMode(v->mapper_->GetScalarMode());
  plot.mapper->SelectColorArray(name.constData());
  plot.mapper->SetArrayComponent(component);
  plot.mapper->SetScalarVisibility(field && v->mapper_->GetScalarVisibility());
  plot.colors->DeepCopy(v->lut_);
  double lo = v->mapper_->GetScalarRange()[0],
         hi = v->mapper_->GetScalarRange()[1];
  if (v->auto_range_->isChecked()) {
    if (harmonic) {
      if (bound > 0) {
        hi = bound;
        lo = magnitude ? 0. : -hi;
      }
    } else if (movieOptions.fullCycle && !magnitude) {
      hi = std::max(std::abs(lo), std::abs(hi));
      lo = -hi;
    } else {
      lo = std::min(0., lo);
      hi = std::max(0., hi);
    }
    if (hi > lo && plot.colors->GetNumberOfTableValues() < 2) {
      plot.colors->SetNumberOfTableValues(256);
      plot.colors->ForceBuild();
    }
  }
  plot.colors->SetRange(lo, hi);
  plot.mapper->SetScalarRange(lo, hi);
  plot.mapper->SetLookupTable(plot.colors);
  v->actor_->SetMapper(plot.mapper);
  v->scalar_bar_->SetLookupTable(plot.colors);
  v->scalar_bar_->SetNumberOfLabels(hi > lo ? 5 : 1);
  plot.mapper->Update();
  refreshCoordinateSystem(v, harmonic ? 1. : factor);
  drawSymbols(v);
  if (v->outline_filter_)
    v->outline_filter_->SetInputData(plot.mapper->GetInput());
  v->renderer_->ResetCameraClippingRange();
  v->render_window_->Render();
}

void CaeViewports::restoreScale(VtkViewer *v) {
  if (!scaled.remove(v))
    return;
  v->actor_->SetMapper(v->mapper_);
  if (harmonic && complexGroup(v)) {
    QScopedValueRollback<bool> guard(seeking, true);
    QScopedValueRollback<bool> isolate(busy, true);
    refreshValueGroup(v);
  }
  v->scalar_bar_->SetLookupTable(v->lut_);
  v->scalar_bar_->SetNumberOfLabels(v->lut_->GetNumberOfTableValues() == 1 ? 1
                                                                           : 5);
  v->mapper_->Update();
  refreshCoordinateSystem(v);
  drawSymbols(v);
  v->update_scene_extras();
  v->renderer_->ResetCameraClippingRange();
  v->render_window_->Render();
}

void CaeViewports::resetScale() {
  scaling = false;
  w->playback_timer_->setProperty("scaleAnimation", false);
  for (auto v : scaled.keys())
    restoreScale(v);
  harmonic = false;
}

bool CaeViewports::hasComplex(VtkViewer *v) const {
  auto geometry = ComplexGeometry::SafeDownCast(v->geom_);
  return v->mode_ == VtkViewer::DataMode::Exodus && geometry &&
         (geometry->available() || complexGroup(v));
}

void CaeViewports::watchScale(VtkViewer *v) {
  // Bind once on first load, after the session workspace has been created.
  connect(v, &VtkViewer::resultGeometryReady, this,
          [this, v, binding = QMetaObject::Connection{}]() mutable {
            auto repo = w->cae_xy_;
            auto geometry = ComplexGeometry::SafeDownCast(v->geom_);
            if (!geometry || !repo)
              return;
            v->setProperty("caeOdbSource",
                           odbFiles.contains(v->current_file()));
            if (auto db = odbFiles.value(v->current_file())) {
              auto data = db->elements["section_points"].toObject();
              auto reader = CaeElementReader::SafeDownCast(v->reader_);
              if (reader && !data.isEmpty()) {
                reader->sections = std::make_unique<CaeSectionState>();
                reader->sections->init(
                    data, db->directory.filePath("fields.sections"),
                    v->renderer_, v->mapper_);
                reader->Modified();
              }
            }
            geometry->form = repo->numericForm();
            auto configure = [this, v, repo](ComplexGeometry *geometry) {
              const auto source = v->current_file();
              const auto selection = repo->displayFrames.value(source);
              auto frame =
                  repo->sessionFrames.value(source).value(selection.name);
              if (auto odb = odbFiles.value(source);
                  odb && odb->datums.contains(selection.name))
                frame = odb->datums.value(selection.name);
              geometry->rigidName = selection.rigid == SessionFrame::Rigid::Off
                                        ? QString()
                                        : selection.name;
              geometry->adjustShape =
                  selection.rigid == SessionFrame::Rigid::Both;
              geometry->nodal = selection.nodal;
              geometry->displayAxes = selection.target;
              geometry->includeDeformation = selection.includeDeformation;
              geometry->angularName =
                  selection.angular ? selection.name : QString();
              geometry->movingFrame.reset();
              if (frame.motion != SessionFrame::Fixed ||
                  frame.system != tensor::System::Cartesian)
                geometry->movingFrame = frame;
            };
            configure(geometry);
            if (binding)
              return;
            binding = connect(
                repo, &CaeXYWorkspace::numericFormChanged, v,
                [this, v, repo, configure]() {
                  auto geometry = ComplexGeometry::SafeDownCast(v->geom_);
                  if (!geometry || v->mode_ != VtkViewer::DataMode::Exodus)
                    return;
                  const auto selection =
                      repo->displayFrames.value(v->current_file());
                  auto &systemName = displays[v].applied;
                  const bool changed =
                      geometry->movingFrame.has_value() ||
                      geometry->nodal != selection.nodal ||
                      geometry->displayAxes != selection.target ||
                      systemName != selection.name;
                  if (!hasComplex(v) && !changed)
                    return;
                  if (systemName != selection.name) {
                    showCoordinateSystem(v, selection.name);
                    systemName = selection.name;
                  }
                  configure(geometry);
                  geometry->form = repo->numericForm();
                  geometry->Modified();
                  v->update_pipeline();
                  if (scaled.contains(v))
                    drawScale(v);
                  else {
                    drawSymbols(v);
                    v->render_window_->Render();
                  }
                  if (v == w->viewer_ &&
                      geometry->form.mode == history::NumericForm::Phase &&
                      !harmonic)
                    w->statusBar()->showMessage("相位角适用于标量和张量直接分量"
                                                "。主方向和变形保持实部。",
                                                4000);
                });
          });
  connect(v->time_slider_, &QSlider::valueChanged, this,
          [this, v] { refreshValueGroup(v); });
  connect(v, &QObject::destroyed, this, [this, v] {
    groupHistory.remove(v);
    groupPlots.remove(v);
    displays.remove(v);
    scaled.remove(v);
    symbolSpecs.remove(v);
    layers.remove(v);
    materialLayers.remove(v);
    shapes.remove(v);
    originalProperties.remove(v);
  });
  connect(v, &VtkViewer::viewportSourceChanging, this, [this, v] {
    if (v == w->viewer_)
      cancelGroupPick();
    if (v == w->viewer_ && groupEditor)
      groupEditor->reject();
    if (v == w->viewer_ && groupManager)
      groupManager->reject();
    groupHistory.remove(v);
    if (v == w->viewer_)
      syncGroupHistory();
    v->setProperty("resultGroupEmptyField", {});
    v->setProperty("resultGroupEmptyComponent", {});
    auto source = CaeElementReader::SafeDownCast(v->reader_);
    if (groupPlots.remove(v) && v->actor_ && source &&
        !source->nodeRows().empty()) {
      v->actor_->GetProperty()->SetPointSize(1);
      v->actor_->GetProperty()->SetRenderPointsAsSpheres(false);
    }
    clearAxes(v);
    displays.remove(v);
    if (scaled.contains(v))
      endMovie();
    if (v == w->viewer_ && fieldDialog)
      fieldDialog->reject();
    if (v == w->viewer_ && symbolDialog)
      symbolDialog->reject();
    if (v == w->viewer_ && superDialog)
      superDialog->reject();
    if (v == w->viewer_ && materialDialog)
      materialDialog->reject();
    removeMaterial(v);
    removeShape(v);
    removeSymbols(v);
    // Symbols are selected per field, their formatting belongs to the viewport.
    if (symbolSpecs.contains(v)) {
      auto &spec = symbolSpecs[v];
      SymbolSpec fresh;
      fresh.style = spec.style;
      fresh.tensorStyle = spec.tensorStyle;
      fresh.material = spec.material;
      spec = fresh;
    }
    if (v->property("caeOdbSource").toBool())
      v->result_viewport_->release_odb_pipeline();
  });
  connect(v, &VtkViewer::result_data_changed, this, [this, v] {
    if (!scaled.contains(v))
      refreshCoordinateSystem(v);
  });
  auto refreshScale = [this, v] {
    if (changingPlot)
      return;
    if (scaled.contains(v)) {
      if (scaling && movieActive && !seeking)
        drawScale(v);
      return;
    }
    if (!displays.value(v).axes.isEmpty())
      refreshCoordinateSystem(v);
    if (symbolSpecs.value(v).plots)
      drawSymbols(v);
    if (!displays.value(v).axes.isEmpty() || symbolSpecs.value(v).plots)
      v->render_window_->Render();
  };
  connect(v->array_combo_, &QComboBox::currentIndexChanged, this, refreshScale);
  connect(v->deform_enable_, &QCheckBox::toggled, this,
          [this, v, refreshScale](bool on) {
            if (changingPlot || busy) {
              refreshCoordinateSystem(v);
              return;
            }
            auto spec = symbolSpecs.value(v);
            if (spec.plots) {
              int flat = (spec.plots & UndeformedPlots) |
                         ((spec.plots & DeformedPlots) >> 1);
              spec.plots = on ? flat << 1 : flat;
              symbolSpecs[v] = spec;
            }
            refreshScale();
            if (v == w->viewer_)
              updatePlotActions();
          });
  connect(v->deform_scale_, &QDoubleSpinBox::valueChanged, this, refreshScale);
  connect(v->deform_vector_, &QComboBox::currentIndexChanged, this,
          refreshScale);
  connect(v->time_slider_, &QSlider::valueChanged, this, refreshScale);
}
} // namespace gmp
#endif
