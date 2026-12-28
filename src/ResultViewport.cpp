#include "gmp/ResultViewport.h"

#include "gmp/MooseSnapshot.h"
#include "gmp/PhysicalGroupManifest.h"
#include "gmp/L10n.h"
#include "gmp/VtkViewer.h"
#include "ViewportInternal.h"
#include "ViewportInternal.h"
#include "gmp/ViewportCamera.h"
#include "gmp/ViewportSelection.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSlider>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <QStringList>
#include <QtCore/Qt>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <unordered_map>
#include "gmp/ComboPopupFix.h"
#include "gmp/SketchSolver.h"
#include <QVTKOpenGLNativeWidget.h>
#include <vtkActor.h>
#include <vtkCellData.h>
#include <vtkCompositeDataGeometryFilter.h>
#include <vtkCompositeDataIterator.h>
#include <vtkCompositeDataSet.h>
#include <vtkDataArray.h>
#include <vtkDataSet.h>
#include <vtkDataObject.h>
#include <vtkDataSet.h>
#include <vtkDataSetSurfaceFilter.h>
#include <vtkDataSetMapper.h>
#include <vtkExodusIIReader.h>
#include <vtkFieldData.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkMultiBlockDataSetAlgorithm.h>
#include <vtkObjectFactory.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkCamera.h>
#include <vtkInformation.h>
#include <vtkLookupTable.h>
#include <vtkMeshQuality.h>
#include <vtkOutlineFilter.h>
#include <vtkAxesActor.h>
#include <vtkOrientationMarkerWidget.h>
#include <vtkTextProperty.h>
#include <vtkWarpVector.h>
#include <vtkPlane.h>
#include <vtkCutter.h>
#include <vtkShrinkFilter.h>
#include <vtkThreshold.h>
#include <vtkProperty.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkIntArray.h>
#include <vtkUnstructuredGrid.h>
#include <vtkPoints.h>
#include <vtkCellArray.h>
#include <vtkCellType.h>
#include <vtkVertexGlyphFilter.h>
#include <vtkSphereSource.h>
#include <vtkTubeFilter.h>
#include <vtkRenderer.h>
#include <vtkScalarBarActor.h>
#include <vtkWindowToImageFilter.h>
#include <vtkPNGWriter.h>
#include <vtkStreamingDemandDrivenPipeline.h>
#include <vtkCellPicker.h>
#include <vtkCallbackCommand.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkInteractorStyle.h>
#include <vtkInteractorStyleImage.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkCommand.h>
#include <gmsh.h>

#include "CaeComplexField.h"
#include "CaeElementReader.h"
#include "CaeProgress.h"
namespace gmp {
vtkStandardNewMacro(CaeElementReader);

void ResultViewport::release_odb_pipeline() {
#ifdef GMP_ENABLE_VTK_VIEWER
  // A hidden actor can still own the entire reader via a mapper or warp filter.
  if (host_->mapper_) host_->mapper_->RemoveAllInputConnections(0);
  if (host_->outline_filter_) host_->outline_filter_->RemoveAllInputConnections(0);
  if (host_->warp_filter_) host_->warp_filter_->RemoveAllInputConnections(0);
  if (host_->geom_) host_->geom_->RemoveAllInputConnections(0);
  if (host_->block_pad_) host_->block_pad_->RemoveAllInputConnections(0);
  host_->warp_filter_ = nullptr;
  host_->geom_ = nullptr;
  host_->block_pad_ = nullptr;
  host_->reader_ = nullptr;
  host_->setProperty("caeOdbSource", false);
  primary_component_ = -1;
  component_field_.clear();
  hide_colors_ = false;
  set_frame_axis({});
#endif
}

void ResultViewport::set_exodus_file(const QString& path) {
#ifdef GMP_ENABLE_VTK_VIEWER
  vtkSmartPointer<vtkExodusIIReader> reader;
  if (!path.isEmpty()) {
    reader = vtkSmartPointer<CaeElementReader>::New();
    auto prepare = [&] {
      reader->ApplyDisplacementsOff();
      reader->SetFileName(path.toUtf8().constData());
      reader->UpdateInformation();
      if (reader->GetNumberOfNodeSetArrays() == 1 &&
          QByteArray(reader->GetNodeSetArrayName(0)) == "GMP-ODB-Nodes")
        reader->GenerateImplicitNodeIdArrayOn();
      reader->SetAllArrayStatus(vtkExodusIIReader::NODAL, 1);
      reader->SetAllArrayStatus(vtkExodusIIReader::ELEM_BLOCK, 1);
      reader->SetAllArrayStatus(vtkExodusIIReader::GLOBAL, 1);
      const int n_points = reader->GetNumberOfPointResultArrays();
      for (int i = 0; i < n_points; ++i) {
        reader->SetPointResultArrayStatus(reader->GetPointResultArrayName(i),
                                          1);
      }
      const int n_elems = reader->GetNumberOfElementResultArrays();
      for (int i = 0; i < n_elems; ++i) {
        reader->SetElementResultArrayStatus(
            reader->GetElementResultArrayName(i), 1);
      }
    };
    if (QFileInfo(path).size() >= 1024 * 1024) {
      CaeProgress task;
      if (!task.run(host_, "读取场结果", QFileInfo(path).fileName(), [&] {
            vtkNew<vtkCallbackCommand> observer;
            observer->SetClientData(&task);
            observer->SetCallback([](vtkObject *source, unsigned long,
                                     void *arg, void *) {
              auto progress = static_cast<CaeProgress *>(arg);
              auto alg = vtkAlgorithm::SafeDownCast(source);
              if (progress->stop)
                alg->AbortExecuteOn();
              progress->percent = qBound(1, int(100 * alg->GetProgress()), 99);
            });
            auto tag = reader->AddObserver(vtkCommand::ProgressEvent, observer);
            prepare();
            if (!task.stop)
              reader->Update();
            reader->RemoveObserver(tag);
            if (reader->GetErrorCode() || !reader->GetOutput() ||
                !reader->GetOutput()->GetNumberOfPoints())
              task.error = "无可读取的场数据，请核对 Exodus 文件";
          })) {
        emit host_->stage_command_feedback(
            task.stop ? "已取消读取，保留上一视图" : task.error);
        return;
      }
    } else
      prepare();
  }
#endif
  // Keep the previous pipeline intact until the new reader succeeds.
  emit host_->viewportSourceChanging();
#ifdef GMP_ENABLE_VTK_VIEWER
  host_->reader_ = reader;
#endif
  primary_component_ = -1;
  component_field_.clear();
  frame_axis_ = {};
  host_->current_file_ = path;
  history_cache_.clear();
  host_->result_probe_id_ = -1;
  host_->result_path_point_ids_.clear();
  if (!host_->file_label_) {
    return;
  }
  host_->file_label_->setText(path.isEmpty() ? "No file loaded" : path);
#ifdef GMP_ENABLE_VTK_VIEWER
  if (path.isEmpty()) {
    return;
  }

  if (!host_->geom_) {
    host_->geom_ = vtkSmartPointer<ComplexGeometry>::New();
  }
  if (!host_->block_pad_) {
    host_->block_pad_ = vtkSmartPointer<vtkPadPartialBlockArrays>::New();
  }
  if (!host_->mapper_) {
    host_->mapper_ = vtkSmartPointer<vtkDataSetMapper>::New();
  }
  if (!host_->actor_) {
    host_->actor_ = vtkSmartPointer<vtkActor>::New();
  }
  if (!host_->lut_) {
    host_->lut_ = vtkSmartPointer<vtkLookupTable>::New();
    host_->lut_->SetNumberOfTableValues(256);
    host_->lut_->Build();
  }
  if (!host_->scalar_bar_) {
    host_->scalar_bar_ = vtkSmartPointer<vtkScalarBarActor>::New();
    style_scalar_bar(host_->scalar_bar_);
    position_scalar_bar(host_->scalar_bar_, host_->scalar_bar_pos_);
  }
  emit host_->resultGeometryReady();
  host_->mapper_->SetLookupTable(host_->lut_);
  host_->block_pad_->SetInputConnection(host_->reader_->GetOutputPort());
  host_->geom_->SetInputConnection(host_->block_pad_->GetOutputPort());
  host_->mapper_->SetInputConnection(host_->geom_->GetOutputPort());
  host_->actor_->SetMapper(host_->mapper_);
  if (host_->renderer_ && !host_->actor_added_) {
    host_->renderer_->AddActor(host_->actor_);
    host_->scalar_bar_->SetLookupTable(host_->mapper_->GetLookupTable());
    host_->renderer_->AddViewProp(host_->scalar_bar_);
    host_->actor_added_ = true;
  }
  host_->pipeline_ready_ = true;

  host_->first_render_ = true;
  host_->mode_ = VtkViewer::DataMode::Exodus;
  if (host_->actor_) {
    host_->actor_->SetVisibility(1);
  }
  host_->update_time_steps_from_reader(false);
  host_->update_mesh_controls();
  host_->setup_watcher(path);
  host_->update_pipeline();
#else
  Q_UNUSED(path);
#endif
}


void ResultViewport::set_exodus_history(const QStringList& paths) {
  host_->output_combo_->clear();
  for (const auto& p : paths) {
    host_->output_combo_->addItem(QFileInfo(p).fileName(), p);
  }
  if (!paths.isEmpty()) {
    host_->output_combo_->setCurrentIndex(0);
  }
}


QStringList ResultViewport::read_exodus_side_set_names(const QString& path) const {
  QStringList names;
  const PhysicalGroupManifest manifest = read_exodus_mesh_manifest(path);
  const int boundary_dim = manifest.mesh_dim - 1;
  for (const auto& group : manifest.groups) {
    if (group.dim == boundary_dim) {
      names << group.name;
    }
  }
  names.removeDuplicates();
  return names;
}


PhysicalGroupManifest ResultViewport::read_exodus_mesh_manifest(
    const QString& path) const {
  PhysicalGroupManifest manifest;
  if (path.isEmpty() || !QFileInfo::exists(path)) {
    return manifest;
  }
  manifest.mesh_path = QFileInfo(path).absoluteFilePath();
  bool hash_ok = false;
  manifest.mesh_sha256 = sha256_file_hex(manifest.mesh_path, &hash_ok);
  if (!hash_ok) {
    manifest.mesh_sha256.clear();
  }
#ifdef GMP_ENABLE_VTK_VIEWER
  auto reader = vtkSmartPointer<vtkExodusIIReader>::New();
  reader->SetFileName(manifest.mesh_path.toUtf8().constData());
  reader->UpdateInformation();
  manifest.mesh_dim = reader->GetDimensionality();
  manifest.node_count = reader->GetNumberOfNodesInFile();
  manifest.element_count = reader->GetNumberOfElementsInFile();

  QSet<QString> seen;
  auto append_objects = [&](int object_type, int dim) {
    const int count = reader->GetNumberOfObjects(object_type);
    for (int i = 0; i < count; ++i) {
      const char* raw_name = reader->GetObjectName(object_type, i);
      const QString name = raw_name ? QString::fromUtf8(raw_name).trimmed()
                                    : QString();
      if (name.isEmpty() || seen.contains(name)) {
        continue;
      }
      PhysicalGroupEntry entry;
      entry.name = name;
      entry.dim = dim;
      entry.tags = {reader->GetObjectId(object_type, i)};
      entry.entity_count = 1;
      entry.element_count =
          reader->GetNumberOfEntriesInObject(object_type, i);
      manifest.groups.append(entry);
      seen.insert(name);
    }
  };
  append_objects(vtkExodusIIReader::ELEM_BLOCK, manifest.mesh_dim);
  append_objects(vtkExodusIIReader::SIDE_SET, manifest.mesh_dim - 1);
  append_objects(vtkExodusIIReader::NODE_SET, manifest.mesh_dim - 1);

  reader->SetAllArrayStatus(vtkExodusIIReader::ELEM_BLOCK, 1);
  reader->Update();
  auto* out = vtkMultiBlockDataSet::SafeDownCast(reader->GetOutput());
  if (out && out->GetNumberOfBlocks() > 0) {
    auto* blocks = vtkMultiBlockDataSet::SafeDownCast(out->GetBlock(0));
    if (blocks) {
      for (int i = 0; i < blocks->GetNumberOfBlocks(); ++i) {
        auto* data = vtkDataSet::SafeDownCast(blocks->GetBlock(i));
        if (!data || data->GetNumberOfCells() == 0) {
          continue;
        }
        const int cell_type = data->GetCellType(0);
        manifest.element_type =
            cell_type == VTK_HEXAHEDRON
                ? QStringLiteral("HEX8")
                : QString("VTK_%1").arg(cell_type);
        break;
      }
    }
  }
#else
  Q_UNUSED(path);
#endif
  return manifest;
}


QString ResultViewport::plot_snapshot_text() const {
  return host_->cached_plot_text_;
}


QString ResultViewport::plot_stats_snapshot() const {
  return host_->cached_plot_stats_;
}


QString ResultViewport::table_snapshot_text() const {
  return host_->cached_table_text_;
}


QString ResultViewport::table_stats_snapshot() const {
  return host_->cached_table_stats_;
}

QVariantMap ResultViewport::plot_snapshot() const {
  return host_->cached_plot_data_;
}

QVariantMap ResultViewport::table_snapshot() const {
  return host_->cached_table_data_;
}


void ResultViewport::on_reload() {
  if (!host_->current_file_.isEmpty()) {
    host_->load_file(host_->current_file_);
  }
}


int ResultViewport::current_time_step_index() const {
  return host_->time_slider_ ? host_->time_slider_->value() : 0;
}


void ResultViewport::set_time_step_index(int index) {
  if (!host_->time_slider_ || host_->time_steps_.empty()) {
    return;
  }
  const int clamped = qBound(0, index, static_cast<int>(host_->time_steps_.size()) - 1);
  // 经滑块赋值，让 on_time_changed 统一刷新管线/曲线/表格。
  host_->time_slider_->setValue(
      host_->frame_at(host_->frame_position(clamped)));
}


void ResultViewport::on_time_changed(int index) {
#ifdef GMP_ENABLE_VTK_VIEWER
  if (host_->mode_ != VtkViewer::DataMode::Exodus) {
    return;
  }
  if (host_->current_file_.isEmpty()) {
    return;
  }
  if (host_->time_steps_.empty()) {
    return;
  }
  if (index < 0 || index >= static_cast<int>(host_->time_steps_.size())) {
    return;
  }
  const int pos = host_->frame_position(index);
  if (index != host_->frame_at(pos)) {
    set_time_step_index(index);
    return;
  }
  host_->time_label_->setText(
      frame_label(index, host_->playback_times()[pos]));
  if (host_->array_combo_->count() == 0) {
    host_->update_pipeline();
  } else {
    host_->refresh_time_only();
  }
  host_->update_vector_tab();
  host_->update_plot_view();
  host_->update_table_view();
#else
  Q_UNUSED(index);
#endif
}


void ResultViewport::select_component(int component) {
  component_field_ = host_->array_combo_->currentData().toString();
  primary_component_ = std::max(-1, component);
  on_array_changed(host_->array_combo_->currentIndex());
}

void ResultViewport::on_array_changed(int index) {
#ifdef GMP_ENABLE_VTK_VIEWER
  if (!host_->mapper_) {
    return;
  }
  if (index < 0) {
    return;
  }
  const QString key = host_->array_combo_->currentData().toString();
  if (key.isEmpty()) {
    return;
  }
  const bool is_point = key.startsWith("P:");
  const QString name = key.mid(2);
  auto reader = host_->mode_ == VtkViewer::DataMode::Exodus
                    ? CaeElementReader::SafeDownCast(host_->reader_) : nullptr;
  auto sections = reader ? reader->sections.get() : nullptr;
  if (sections && sections->selectPrimary(is_point ? QByteArray() : name.toUtf8(),
                                        component_field_ == key ? primary_component_ : -1)) {
    // Re-evaluate using the selected component before binding the mapper.
    reader->Modified();
    host_->refresh_time_only();
    return;
  }

  vtkDataSet* data = nullptr;
  if (host_->mode_ == VtkViewer::DataMode::Exodus && host_->mapper_) {
    data = vtkDataSet::SafeDownCast(host_->mapper_->GetInput());
    if (!data && host_->geom_) {
      host_->geom_->Update();
      data = host_->geom_->GetOutput();
    }
  } else if (host_->mode_ == VtkViewer::DataMode::Mesh && host_->mapper_) {
    data = vtkDataSet::SafeDownCast(host_->mapper_->GetInput());
    if (!data && host_->mesh_geom_) {
      host_->mesh_geom_->Update();
      data = host_->mesh_geom_->GetOutput();
    }
  }
  if (!data) {
    return;
  }

  vtkDataArray* array = nullptr;
  if (is_point) {
    host_->mapper_->SetScalarModeToUsePointFieldData();
    array = data->GetPointData()->GetArray(name.toUtf8().constData());
  } else {
    host_->mapper_->SetScalarModeToUseCellFieldData();
    array = data->GetCellData()->GetArray(name.toUtf8().constData());
  }

  // Reusing a viewport after clear_stage_data() also reuses its hidden legend.
  if (host_->mode_ == VtkViewer::DataMode::Exodus && host_->scalar_bar_) {
    host_->scalar_bar_->SetVisibility(array != nullptr && !hide_colors_);
  }
  if (array) {
    if (component_field_ != key || primary_component_ >= array->GetNumberOfComponents())
      primary_component_ = -1;
    const bool vector = array->GetNumberOfComponents() > 1;
    const bool magnitude = vector && primary_component_ < 0;
    int component = vector ? primary_component_ : 0;
    auto colorName = name.toUtf8();
    QString suffix;
    if (is_point && vector && host_->mode_ == VtkViewer::DataMode::Exodus) {
      auto g = ComplexGeometry::SafeDownCast(host_->geom_);
      auto key = ComplexGeometry::angularKey(name, component);
      if (g) suffix = g->rigidLabel(name);
      if (!magnitude && g && g->angularReady() && data->GetPointData()->HasArray(key.constData())) {
        suffix = g->angularLabel(component);
        colorName = key;
        array = data->GetPointData()->GetArray(key.constData());
        component = 0;
      }
    }
    array->GetFiniteRange(field_range_, component);
    if (sections)
      suffix += sections->configure(is_point ? QByteArray() : colorName, component, field_range_);
    if (!std::isfinite(field_range_[0]) || !std::isfinite(field_range_[1]) ||
        field_range_[0] > field_range_[1]) {
      field_range_[0] = 0.;
      field_range_[1] = 1.;
    }
    host_->mapper_->SelectColorArray(colorName.constData());
    host_->mapper_->SetArrayComponent(component);
    if (host_->lut_) {
      if (magnitude) host_->lut_->SetVectorModeToMagnitude();
      else {
        host_->lut_->SetVectorModeToComponent();
        host_->lut_->SetVectorComponent(component);
      }
    }
    // Late array updates must preserve the Part/Property geometry view.
    host_->mapper_->SetScalarVisibility(
        !hide_colors_ && (!host_->part_presentation_ || host_->mode_ != VtkViewer::DataMode::Mesh));
    // 先应用范围（mapper + LUT），再建表渲染；
    // 反过来的话 apply_lookup_table 内部的 Render 会用旧范围画一帧。
    host_->on_apply_range();
    host_->apply_lookup_table();
    if (host_->scalar_bar_) {
      const auto title = magnitude ? QString("|%1|").arg(name) + suffix
                                   : vector ? name + QString::number(primary_component_ + 1) + suffix : name + suffix;
      host_->scalar_bar_->SetTitle(title.toUtf8().constData());
      host_->scalar_bar_->SetLookupTable(host_->mapper_->GetLookupTable());
    }
  } else {
    host_->mapper_->ScalarVisibilityOff();
  }
  if (sections && host_->scalar_bar_) {
    position_scalar_bar(host_->scalar_bar_, host_->scalar_bar_pos_);
    sections->decorate(host_->scalar_bar_);
  }
  if (host_->render_window_) {
    host_->render_window_->Render();
  }
  host_->update_vector_tab();
  host_->update_plot_view();
  host_->update_table_view();
#else
  Q_UNUSED(index);
#endif
}


void ResultViewport::populate_arrays() {
#ifdef GMP_ENABLE_VTK_VIEWER
  vtkDataSet* data = nullptr;
  if (host_->mode_ == VtkViewer::DataMode::Exodus && host_->mapper_) {
    data = vtkDataSet::SafeDownCast(host_->mapper_->GetInput());
    if (!data && host_->geom_) {
      host_->geom_->Update();
      data = host_->geom_->GetOutput();
    }
  } else if (host_->mode_ == VtkViewer::DataMode::Mesh && host_->mapper_) {
    data = vtkDataSet::SafeDownCast(host_->mapper_->GetInput());
    if (!data && host_->mesh_geom_) {
      host_->mesh_geom_->Update();
      data = host_->mesh_geom_->GetOutput();
    }
  }
  if (!data) {
    return;
  }

  const QString current = host_->array_combo_->currentData().toString();
  host_->array_combo_->blockSignals(true);
  host_->array_combo_->clear();

  auto geometry = host_->mode_ == VtkViewer::DataMode::Exodus
                      ? ComplexGeometry::SafeDownCast(host_->geom_)
                      : nullptr;
  auto label = [&](QString prefix, const char *name) {
    QString field = QString::fromUtf8(name);
    return geometry && geometry->contains(prefix + field) ? "* " + field
                                                          : field;
  };
  auto* pd = data->GetPointData();
  if (pd) {
    for (int i = 0; i < pd->GetNumberOfArrays(); ++i) {
      const char* name = pd->GetArrayName(i);
      if (name && QByteArray(name) == "gmp_q_owner") continue;
      if (name && !(geometry && geometry->angularReady() && QByteArray(name).startsWith("__gmp_at_"))) {
        host_->array_combo_->addItem(
            QString("Point: %1").arg(label("P:", name)),
            QString("P:%1").arg(name));
      }
    }
  }

  auto* cd = data->GetCellData();
  if (cd) {
    for (int i = 0; i < cd->GetNumberOfArrays(); ++i) {
      const char* name = cd->GetArrayName(i);
      if (name && !QByteArray(name).startsWith("__gmp_section_")) {
        host_->array_combo_->addItem(QString("Cell: %1").arg(label("C:", name)),
                                     QString("C:%1").arg(name));
      }
    }
  }

  host_->array_combo_->blockSignals(false);

  int idx = host_->array_combo_->findData(current);
  if (idx < 0 && host_->mode_ == VtkViewer::DataMode::Mesh) {
    const QString preferred =
        (host_->show_quality_ && host_->show_quality_->isChecked()) ? "C:Quality" : "C:phys_id";
    idx = host_->array_combo_->findData(preferred);
  }
  if (idx < 0 && host_->array_combo_->count() > 0) {
    idx = 0;
    for (int i = 0; i < host_->array_combo_->count(); ++i) {
      const QString label = host_->array_combo_->itemText(i);
      if (!label.contains("ObjectId", Qt::CaseInsensitive)) {
        idx = i;
        break;
      }
    }
  }
  if (idx >= 0) {
    host_->array_combo_->setCurrentIndex(idx);
    host_->on_array_changed(idx);
  } else {
    host_->mapper_->ScalarVisibilityOff();
  }
#endif
}


void ResultViewport::update_vector_tab() {
#ifdef GMP_ENABLE_VTK_VIEWER
  if (!host_->vector_array_combo_ || !host_->vector_info_) {
    return;
  }
  const bool vector_mode =
      (host_->mode_ == VtkViewer::DataMode::Exodus || host_->mode_ == VtkViewer::DataMode::Mesh);
  host_->vector_array_combo_->setEnabled(vector_mode);
  host_->vector_apply_to_deform_->setEnabled(vector_mode);
  host_->vector_auto_sync_deform_->setEnabled(vector_mode);

  vtkDataSet* data = nullptr;
  if (host_->mode_ == VtkViewer::DataMode::Exodus && host_->mapper_) {
    data = vtkDataSet::SafeDownCast(host_->mapper_->GetInput());
    if (!data && host_->geom_) {
      host_->geom_->Update();
      data = host_->geom_->GetOutput();
    }
  } else if (host_->mode_ == VtkViewer::DataMode::Mesh && host_->mapper_) {
    data = vtkDataSet::SafeDownCast(host_->mapper_->GetInput());
    if (!data && host_->mesh_geom_) {
      host_->mesh_geom_->Update();
      data = host_->mesh_geom_->GetOutput();
    }
  }
  if (!data) {
    host_->vector_array_combo_->clear();
    host_->vector_info_->setText("No vector data loaded");
    return;
  }

  const QString prev = host_->vector_array_combo_->currentData().toString();
  int best_index = -1;
  int selected_index = -1;
  host_->vector_array_combo_->blockSignals(true);
  host_->vector_array_combo_->clear();
  if (auto* pd = data->GetPointData()) {
    for (int i = 0; i < pd->GetNumberOfArrays(); ++i) {
      vtkDataArray* arr = pd->GetArray(i);
      if (!arr) {
        continue;
      }
      const char* name_c = arr->GetName();
      if (!name_c || arr->GetNumberOfComponents() < 2) {
        continue;
      }
      const QString name = QString::fromUtf8(name_c);
      const int idx = host_->vector_array_combo_->count();
      host_->vector_array_combo_->addItem(QString("Point: %1").arg(name), QString("P:%1").arg(name));
      if (best_index < 0) {
        const QString lower_name = name.toLower();
        if (lower_name.contains("disp") || lower_name.contains("displacement")) {
          best_index = idx;
        }
      }
      if (selected_index < 0 && name == prev.mid(2)) {
        selected_index = idx;
      }
    }
  }
  if (auto* cd = data->GetCellData()) {
    for (int i = 0; i < cd->GetNumberOfArrays(); ++i) {
      vtkDataArray* arr = cd->GetArray(i);
      if (!arr) {
        continue;
      }
      const char* name_c = arr->GetName();
      if (!name_c || arr->GetNumberOfComponents() < 2) {
        continue;
      }
      const QString name = QString::fromUtf8(name_c);
      const int idx = host_->vector_array_combo_->count();
      host_->vector_array_combo_->addItem(QString("Cell: %1").arg(name), QString("C:%1").arg(name));
      if (selected_index < 0 && name == prev.mid(2)) {
        selected_index = idx;
      }
      if (best_index < 0) {
        const QString lower_name = name.toLower();
        if (lower_name.contains("disp") || lower_name.contains("displacement")) {
          best_index = idx;
        }
      }
    }
  }

  int target_index = -1;
  if (!prev.isEmpty()) {
    target_index = host_->vector_array_combo_->findData(prev);
    if (selected_index >= 0) {
      target_index = selected_index;
    }
  }
  if (target_index < 0 && best_index >= 0) {
    target_index = best_index;
  }
  if (target_index < 0 && host_->vector_array_combo_->count() > 0) {
    target_index = 0;
  }
  if (target_index >= 0) {
    host_->vector_array_combo_->setCurrentIndex(target_index);
  }
  host_->vector_array_combo_->blockSignals(false);

  if (host_->vector_array_combo_->count() == 0) {
    host_->vector_array_combo_->setEnabled(false);
    host_->vector_apply_to_deform_->setEnabled(false);
    host_->vector_auto_sync_deform_->setEnabled(false);
    host_->vector_info_->setText("No vector arrays (>=2 components)");
    return;
  }

  const QString key = host_->vector_array_combo_->currentData().toString();
  const QString name = key.mid(2);
  vtkDataArray* target = nullptr;
  if (key.startsWith("P:")) {
    target = data->GetPointData()
                 ? data->GetPointData()->GetArray(name.toUtf8().constData())
                 : nullptr;
  } else if (key.startsWith("C:")) {
    target = data->GetCellData()
                 ? data->GetCellData()->GetArray(name.toUtf8().constData())
                 : nullptr;
  }
  if (!target) {
    host_->vector_info_->setText("No selectable vector array");
    return;
  }
  const VectorStats stats = AnalyzeVectorArray(target);
  if (!stats.has_data) {
    host_->vector_info_->setText("Array must have 2+ components");
    return;
  }
  const QString sample = ArrayValueSample(target, 0);
  host_->vector_info_->setText(
      QString("%1 | %2 | sample[0]=%3")
          .arg(FormatVectorStatsText(stats))
          .arg(key)
          .arg(sample));

  // Visualization selects the ODB displacement independently of the vector
  // inspector. Rebuilding that list must not replace U with e.g. RF.
  const bool odb = host_->mode_ == VtkViewer::DataMode::Exodus &&
                   host_->property("caeOdbSource").toBool();
  if (!odb && host_->deform_vector_ && host_->vector_auto_sync_deform_ &&
      host_->vector_auto_sync_deform_->isChecked()) {
    host_->deform_vector_->blockSignals(true);
    const int deform_index = host_->deform_vector_->findText(name);
    if (deform_index >= 0) {
      host_->deform_vector_->setCurrentIndex(deform_index);
    }
    host_->deform_vector_->blockSignals(false);
  }
  if (host_->deform_enable_) {
    host_->update_deformation_pipeline();
    host_->update_scene_extras();
    if (host_->render_window_) {
      host_->render_window_->Render();
    }
  }
#else
  Q_UNUSED(host_);
#endif
}


void ResultViewport::update_plot_view() {
#ifndef GMP_ENABLE_VTK_VIEWER
  host_->cached_plot_text_ = QString::fromUtf8("vtk disabled");
  host_->cached_plot_stats_ = l10n::tr("vtk disabled");
  host_->cached_plot_data_.clear();
  return;
#endif
  vtkDataSet* data = nullptr;
  if (host_->mode_ == VtkViewer::DataMode::Exodus && host_->mapper_) {
    data = vtkDataSet::SafeDownCast(host_->mapper_->GetInput());
    if (!data && host_->geom_) {
      host_->geom_->Update();
      data = host_->geom_->GetOutput();
    }
  } else if (host_->mode_ == VtkViewer::DataMode::Mesh && host_->mapper_) {
    data = vtkDataSet::SafeDownCast(host_->mapper_->GetInput());
    if (!data && host_->mesh_geom_) {
      host_->mesh_geom_->Update();
      data = host_->mesh_geom_->GetOutput();
    }
  }
  if (!data) {
    host_->cached_plot_text_ = QString::fromUtf8("No data");
    host_->cached_plot_stats_ = l10n::tr("No data");
    host_->cached_plot_data_.clear();
    return;
  }

  QString key;
  if (host_->array_combo_ && host_->array_combo_->count() > 0) {
    key = host_->array_combo_->currentData().toString();
  }
  if (key.isEmpty() && host_->vector_array_combo_ && host_->vector_array_combo_->count() > 0) {
    key = host_->vector_array_combo_->currentData().toString();
  }
  if (key.isEmpty()) {
    host_->cached_plot_text_ = QString::fromUtf8("No array selected");
    host_->cached_plot_stats_ = l10n::tr("No array selected");
    host_->cached_plot_data_.clear();
    return;
  }

  vtkDataArray* array = nullptr;
  if (key.startsWith("P:")) {
    const QString name = key.mid(2);
    array = data->GetPointData()
                ? data->GetPointData()->GetArray(name.toUtf8().constData())
                : nullptr;
  } else if (key.startsWith("C:")) {
    const QString name = key.mid(2);
    array = data->GetCellData()
                ? data->GetCellData()->GetArray(name.toUtf8().constData())
                : nullptr;
  }
  if (!array) {
    host_->cached_plot_text_ = QString::fromUtf8("Selected array not found");
    host_->cached_plot_stats_ = l10n::tr("Invalid array");
    host_->cached_plot_data_.clear();
    return;
  }

  const int comps = array->GetNumberOfComponents();
  const vtkIdType tuples = array->GetNumberOfTuples();
  const vtkIdType limit = std::min<vtkIdType>(
      tuples, static_cast<vtkIdType>(500));
  QStringList lines;
  lines << QString("Array: %1").arg(key);
  lines << QString("Components: %1").arg(comps);
  lines << QString("Tuples: %1").arg(tuples);

  double min_v = std::numeric_limits<double>::infinity();
  double max_v = -std::numeric_limits<double>::infinity();
  double mean_acc = 0.0;
  double rms_acc = 0.0;
  for (vtkIdType i = 0; i < tuples; ++i) {
    const double v = (comps > 1) ? ComputeMagnitude(array, i)
                                 : array->GetComponent(i, 0);
    min_v = std::min(min_v, v);
    max_v = std::max(max_v, v);
    mean_acc += v;
    rms_acc += v * v;
  }
  if (tuples > 0) {
    const double mean = mean_acc / static_cast<double>(tuples);
    const double rms = std::sqrt(rms_acc / static_cast<double>(tuples));
    if (comps > 1) {
      lines << QString("Magnitude stats: min=%1 max=%2 mean=%3 rms=%4")
                   .arg(min_v, 0, 'g', 6)
                   .arg(max_v, 0, 'g', 6)
                   .arg(mean, 0, 'g', 6)
                   .arg(rms, 0, 'g', 6);
    } else {
      lines << QString("Scalar stats: min=%1 max=%2 mean=%3 rms=%4")
                   .arg(min_v, 0, 'g', 6)
                   .arg(max_v, 0, 'g', 6)
                   .arg(mean, 0, 'g', 6)
                   .arg(rms, 0, 'g', 6);
    }
  }
  lines << "";
  lines << QString("Preview (first %1 rows)").arg(limit);
  for (vtkIdType i = 0; i < limit; ++i) {
    if (comps <= 1) {
      lines << QString("%1: %2").arg(i).arg(array->GetComponent(i, 0), 0, 'g', 6);
    } else {
      lines << QString("%1: %2").arg(i).arg(ArrayValueSample(array, i));
    }
  }
  if (tuples > limit) {
    lines << QString("... %1 rows omitted ...").arg(tuples - limit);
  }
  host_->cached_plot_text_ = lines.join('\n');
  host_->cached_plot_stats_ =
      QString("%1=%2 %3=%4")
          .arg(l10n::tr("Mode"),
               host_->mode_ == VtkViewer::DataMode::Mesh ? "mesh" : "exodus",
               l10n::tr("Tuples"))
          .arg(tuples);

  QStringList component_labels;
  if (comps > 1) {
    component_labels << "Magnitude";
    for (int component = 0; component < comps; ++component)
      component_labels << QString("C%1").arg(component);
  } else {
    component_labels << "Value";
  }
  const QString field = key.mid(2);
  if (!host_->result_history_enabled_) {
    host_->cached_plot_data_ = {
        {"source", host_->current_file_},
        {"field", field},
        {"association", key.startsWith("P:") ? "Point" : "Cell"},
        {"x_label", "Time"},
        {"y_label", comps > 1 ? field + " magnitude" : field},
        {"components", component_labels},
        {"series", QVariantList()},
        {"mode", "history deferred until Plot is opened"}};
    return;
  }
  const bool spatial_path = key.startsWith("P:") &&
                            host_->result_path_point_ids_.size() >= 2;
  if (spatial_path) {
    QVariantList series;
    for (const QString& component : component_labels) {
      const int component_index =
          component.startsWith("C") ? component.mid(1).toInt() : -1;
      QVariantList points;
      double distance = 0.0;
      double previous[3] = {0.0, 0.0, 0.0};
      bool have_previous = false;
      for (qlonglong raw_id : host_->result_path_point_ids_) {
        const vtkIdType id = static_cast<vtkIdType>(raw_id);
        if (id < 0 || id >= data->GetNumberOfPoints() ||
            id >= array->GetNumberOfTuples())
          continue;
        double position[3];
        data->GetPoint(id, position);
        if (have_previous) {
          const double dx = position[0] - previous[0];
          const double dy = position[1] - previous[1];
          const double dz = position[2] - previous[2];
          distance += std::sqrt(dx * dx + dy * dy + dz * dz);
        }
        std::copy(position, position + 3, previous);
        have_previous = true;
        const double value =
            component_index >= 0
                ? array->GetComponent(id, component_index)
                : (comps > 1 ? ComputeMagnitude(array, id)
                             : array->GetComponent(id, 0));
        points << QVariant(QVariantList{distance, value});
      }
      if (points.size() >= 2) {
        series << QVariant(QVariantMap{
            {"name", QString("%1 path %2").arg(key.mid(2), component)},
            {"component", component},
            {"y_label", key.mid(2)},
            {"points", points}});
      }
    }
    host_->cached_plot_data_ = {
        {"source", host_->current_file_},
        {"field", key.mid(2)},
        {"association", "Point path"},
        {"x_label", "Path distance"},
        {"y_label", comps > 1 ? key.mid(2) + " magnitude" : key.mid(2)},
        {"components", component_labels},
        {"series", series},
        {"mode", "spatial path (picked points)"}};
    return;
  }
  const bool selected_entity =
      host_->result_probe_id_ >= 0 &&
      ((key.startsWith("P:") && host_->result_probe_point_) ||
       (key.startsWith("C:") && !host_->result_probe_point_));
  QString cache_key =
      QString("%1|%2|%3|%4")
          .arg(host_->current_file_, key)
          .arg(selected_entity ? host_->result_probe_id_ : -1)
          .arg(selected_entity && host_->result_probe_point_ ? 1 : 0);
  if (auto geometry = ComplexGeometry::SafeDownCast(host_->geom_);
      geometry && geometry->contains(key))
    cache_key += "|" + geometry->form.label();
  const auto cached = history_cache_.constFind(cache_key);
  if (cached != history_cache_.cend()) {
    host_->cached_plot_data_ = cached.value();
    return;
  }
  QHash<QString, QVariantList> selected_points;
  QHash<QString, QVariantList> minimum_points;
  QHash<QString, QVariantList> mean_points;
  QHash<QString, QVariantList> maximum_points;
  auto append_sample = [this, selected_entity, component_labels,
                        &selected_points, &minimum_points, &mean_points,
                        &maximum_points](vtkDataArray* values, double x) {
    if (!values || values->GetNumberOfTuples() == 0) return;
    const int components = values->GetNumberOfComponents();
    const vtkIdType count = values->GetNumberOfTuples();
    for (const QString& label : component_labels) {
      const int component = label.startsWith("C") ? label.mid(1).toInt() : -1;
      auto value_at = [values, components, component](vtkIdType row) {
        return component >= 0
                   ? values->GetComponent(row, component)
                   : (components > 1 ? ComputeMagnitude(values, row)
                                     : values->GetComponent(row, 0));
      };
      double minimum = std::numeric_limits<double>::infinity();
      double maximum = -std::numeric_limits<double>::infinity();
      double sum = 0.0;
      for (vtkIdType row = 0; row < count; ++row) {
        const double value = value_at(row);
        minimum = std::min(minimum, value);
        maximum = std::max(maximum, value);
        sum += value;
      }
      if (selected_entity && host_->result_probe_id_ < count) {
        const vtkIdType row = static_cast<vtkIdType>(host_->result_probe_id_);
        selected_points[label]
            << QVariant(QVariantList{x, value_at(row)});
      }
      minimum_points[label] << QVariant(QVariantList{x, minimum});
      mean_points[label]
          << QVariant(QVariantList{x, sum / static_cast<double>(count)});
      maximum_points[label] << QVariant(QVariantList{x, maximum});
    }
  };
  if (host_->mode_ == VtkViewer::DataMode::Exodus && host_->reader_ &&
      host_->geom_ && !host_->time_steps_.empty()) {
    const int restore_index = current_time_step_index();
    vtkInformation* info = host_->geom_->GetOutputInformation(0);
    const int total = host_->playback_count();
    emit host_->result_history_progress(field, 0, total);
    for (int index = 0; index < total; ++index) {
      const double time = host_->time_steps_.at(host_->frame_at(index));
      info->Set(vtkStreamingDemandDrivenPipeline::UPDATE_TIME_STEP(), time);
      host_->geom_->Update();
      vtkDataSet* sample = vtkDataSet::SafeDownCast(host_->geom_->GetOutput());
      vtkDataArray* values = nullptr;
      if (sample && key.startsWith("P:")) {
        values = sample->GetPointData()->GetArray(key.mid(2).toUtf8().constData());
      } else if (sample && key.startsWith("C:")) {
        values = sample->GetCellData()->GetArray(key.mid(2).toUtf8().constData());
      }
      append_sample(values, frame_axis_.values.value(
          host_->frame_at(index), host_->playback_times().at(index)));
      if ((index + 1) == total || (index + 1) % qMax(1, total / 20) == 0)
        emit host_->result_history_progress(field, index + 1, total);
    }
    info->Set(vtkStreamingDemandDrivenPipeline::UPDATE_TIME_STEP(),
              host_->time_steps_.at(qBound(
                  0, restore_index,
                  static_cast<int>(host_->time_steps_.size()) - 1)));
    host_->geom_->Update();
  } else {
    append_sample(array, 0.0);
  }
  QVariantList series;
  for (const QString& component : component_labels) {
    const QString y_label = component == "Value"
                                ? field
                                : field + " " + component.toLower();
    if (selected_entity && !selected_points.value(component).isEmpty()) {
      series << QVariant(QVariantMap{
          {"name", QString("%1 %2 %3%4")
                       .arg(field, key.startsWith("P:") ? "point" : "cell")
                       .arg(host_->result_probe_id_)
                       .arg(component == "Value"
                                ? QString()
                                : " " + component)},
          {"component", component},
          {"y_label", y_label},
          {"points", selected_points.value(component)}});
    } else {
      series << QVariant(QVariantMap{{"name", y_label + " min"},
                                      {"component", component},
                                      {"y_label", y_label},
                                      {"points", minimum_points.value(component)}})
             << QVariant(QVariantMap{{"name", y_label + " mean"},
                                      {"component", component},
                                      {"y_label", y_label},
                                      {"points", mean_points.value(component)}})
             << QVariant(QVariantMap{{"name", y_label + " max"},
                                      {"component", component},
                                      {"y_label", y_label},
                                      {"points", maximum_points.value(component)}});
    }
  }
  host_->cached_plot_data_ = {
      {"source", host_->current_file_},
      {"field", field},
      {"association", key.startsWith("P:") ? "Point" : "Cell"},
      {"x_label", host_->mode_ != VtkViewer::DataMode::Exodus
                      ? QString("Sample")
                      : time_based() ? QString("Time") : frame_axis_.title},
      {"y_label", comps > 1 ? field + " magnitude" : field},
      {"components", component_labels},
      {"series", series},
      {"mode", selected_entity ? "selected-entity history"
                                  : "field min/mean/max envelope"}};
  history_cache_.insert(cache_key, host_->cached_plot_data_);
}


void ResultViewport::update_table_view() {
#ifndef GMP_ENABLE_VTK_VIEWER
  host_->cached_table_text_ = QString::fromUtf8("vtk disabled");
  host_->cached_table_stats_ = l10n::tr("vtk disabled");
  host_->cached_table_data_.clear();
  emit host_->result_data_changed();
  return;
#endif
  vtkDataSet* data = nullptr;
  if (host_->mode_ == VtkViewer::DataMode::Exodus && host_->mapper_) {
    data = vtkDataSet::SafeDownCast(host_->mapper_->GetInput());
    if (!data && host_->geom_) {
      host_->geom_->Update();
      data = host_->geom_->GetOutput();
    }
  } else if (host_->mode_ == VtkViewer::DataMode::Mesh && host_->mapper_) {
    data = vtkDataSet::SafeDownCast(host_->mapper_->GetInput());
    if (!data && host_->mesh_geom_) {
      host_->mesh_geom_->Update();
      data = host_->mesh_geom_->GetOutput();
    }
  }
  if (!data) {
    host_->cached_table_text_ = QString::fromUtf8("No data");
    host_->cached_table_stats_ = l10n::tr("No data");
    host_->cached_table_data_.clear();
    emit host_->result_data_changed();
    return;
  }

  QString key;
  if (host_->array_combo_ && host_->array_combo_->count() > 0) {
    key = host_->array_combo_->currentData().toString();
  }
  if (key.isEmpty() && host_->vector_array_combo_ && host_->vector_array_combo_->count() > 0) {
    key = host_->vector_array_combo_->currentData().toString();
  }
  if (key.isEmpty()) {
    host_->cached_table_text_ = QString::fromUtf8("No array selected");
    host_->cached_table_stats_ = l10n::tr("No array selected");
    host_->cached_table_data_.clear();
    emit host_->result_data_changed();
    return;
  }

  vtkDataArray* array = nullptr;
  if (key.startsWith("P:")) {
    const QString name = key.mid(2);
    array = data->GetPointData()
                ? data->GetPointData()->GetArray(name.toUtf8().constData())
                : nullptr;
  } else if (key.startsWith("C:")) {
    const QString name = key.mid(2);
    array = data->GetCellData()
                ? data->GetCellData()->GetArray(name.toUtf8().constData())
                : nullptr;
  }
  if (!array) {
    host_->cached_table_text_ = QString::fromUtf8("Invalid array");
    host_->cached_table_stats_ = l10n::tr("Invalid array");
    host_->cached_table_data_.clear();
    emit host_->result_data_changed();
    return;
  }

  const int comps = array->GetNumberOfComponents();
  const vtkIdType tuples = array->GetNumberOfTuples();
  const int show_rows = qBound(1, host_->table_rows_, 5000);
  const vtkIdType rows = std::min<vtkIdType>(tuples, show_rows);

  QStringList headers;
  headers << "Index";
  for (int i = 0; i < comps; ++i) {
    headers << QString("C%1").arg(i);
  }
  if (comps > 1) {
    headers << "Magnitude";
  }
  QStringList text_rows;
  text_rows << QString("Array: %1").arg(key);
  text_rows << QString("Tuples: %1").arg(tuples);
  text_rows << QString("Showing rows: %1").arg(rows);
  text_rows << "";
  text_rows << headers.join('\t');
  for (vtkIdType i = 0; i < rows; ++i) {
    QStringList row_text;
    row_text << QString::number(i);
    for (int c = 0; c < comps; ++c) {
      row_text << QString::number(array->GetComponent(i, c), 'g', 6);
    }
    if (comps > 1) {
      row_text << QString::number(ComputeMagnitude(array, i), 'g', 6);
    }
    text_rows << row_text.join('\t');
  }
  if (tuples > rows) {
    text_rows << QString("... omitted %1 rows ...").arg(tuples - rows);
  }
  host_->cached_table_text_ = text_rows.join('\n');
  QVariantList raw_rows;
  raw_rows.reserve(static_cast<qsizetype>(tuples));
  for (vtkIdType i = 0; i < tuples; ++i) {
    QVariantList row;
    row << static_cast<qlonglong>(i);
    for (int c = 0; c < comps; ++c) {
      row << array->GetComponent(i, c);
    }
    if (comps > 1) {
      row << ComputeMagnitude(array, i);
    }
    raw_rows << QVariant(row);
  }
  host_->cached_table_data_ = {
      {"source", host_->current_file_},
      {"field", key.mid(2)},
      {"association", key.startsWith("P:") ? "Point" : "Cell"},
      {"time", host_->time_steps_.empty()
                   ? QVariant(0.0)
                   : QVariant(host_->time_steps_.at(
                         qBound(0, current_time_step_index(),
                                static_cast<int>(host_->time_steps_.size()) - 1)))},
      {"columns", headers},
      {"rows", raw_rows},
      {"total_rows", static_cast<qlonglong>(tuples)}};
  if (comps > 1) {
    VectorStats stats = AnalyzeVectorArray(array);
    if (stats.has_data) {
      host_->cached_table_stats_ =
          QString("%1=%2, %3=%4, %5=%6, %7")
              .arg(l10n::tr("Mode"),
                   host_->mode_ == VtkViewer::DataMode::Mesh ? "mesh" : "exodus",
                   l10n::tr("Tuples"))
              .arg(tuples)
              .arg(l10n::tr("Shown"))
              .arg(rows)
              .arg(FormatVectorStatsText(stats));
    } else {
      host_->cached_table_stats_ =
          QString("%1=%2, %3=%4, %5=%6")
              .arg(l10n::tr("Tuples"))
              .arg(tuples)
              .arg(l10n::tr("Shown"))
              .arg(rows)
              .arg(l10n::tr("Components"))
              .arg(comps);
    }
  } else {
    double range[2] = {0.0, 0.0};
    array->GetRange(range);
    vtkIdType nonzero = 0;
    for (vtkIdType row = 0; row < tuples; ++row) {
      const double value = array->GetComponent(row, 0);
      if (std::isfinite(value) && value != 0.0) ++nonzero;
    }
    host_->cached_table_stats_ =
        QString("%1=%2, %3=[%4, %5], %6=%7%8")
            .arg(l10n::tr("Tuples"))
            .arg(tuples)
            .arg(l10n::tr("Range"))
            .arg(range[0], 0, 'g', 8)
            .arg(range[1], 0, 'g', 8)
            .arg(l10n::tr("Nonzero"))
            .arg(nonzero)
            .arg(nonzero == 0 && !host_->time_steps_.empty()
                     ? QString(" — ") +
                           l10n::tr("all values are zero at this time step")
                     : QString());
  }
  emit host_->result_data_changed();
}


void ResultViewport::update_vector_list() {
#ifdef GMP_ENABLE_VTK_VIEWER
  if (!host_->deform_vector_) {
    return;
  }
  if (host_->mode_ != VtkViewer::DataMode::Exodus) {
    host_->deform_vector_->blockSignals(true);
    host_->deform_vector_->clear();
    host_->deform_vector_->blockSignals(false);
    host_->deform_vector_->setEnabled(false);
    return;
  }

  vtkDataSet* data = nullptr;
  if (host_->mapper_) {
    data = vtkDataSet::SafeDownCast(host_->mapper_->GetInput());
  }
  if (!data && host_->geom_) {
    host_->geom_->Update();
    data = host_->geom_->GetOutput();
  }
  if (!data) {
    return;
  }

  auto* pd = data->GetPointData();
  if (!pd) {
    return;
  }

  const QString current = host_->deform_vector_->currentData().toString();
  int best_index = -1;
  host_->deform_vector_->blockSignals(true);
  host_->deform_vector_->clear();
  for (int i = 0; i < pd->GetNumberOfArrays(); ++i) {
    vtkDataArray* arr = pd->GetArray(i);
    if (!arr) {
      continue;
    }
    const char* name = arr->GetName();
    if (!name) {
      continue;
    }
    if (arr->GetNumberOfComponents() < 2) {
      continue;
    }
    const QString label = QString::fromUtf8(name);
    // A surface multiplier is a traction, never a geometric displacement.
    if (label == "gmp_lm_" || label == "gmp_lm")
      continue;
    const int idx = host_->deform_vector_->count();
    host_->deform_vector_->addItem(label, label);
    const QString lower = label.toLower();
    if (best_index < 0 &&
        (lower.contains("disp") || lower.contains("displacement"))) {
      best_index = idx;
    }
  }
  int select_idx = -1;
  if (!current.isEmpty()) {
    select_idx = host_->deform_vector_->findData(current);
  }
  if (select_idx < 0 && host_->property("caeOdbSource").toBool()) {
    select_idx = host_->deform_vector_->findData("U");
  }
  if (select_idx < 0) {
    select_idx = best_index;
  }
  if (select_idx < 0 && host_->deform_vector_->count() > 0) {
    select_idx = 0;
  }
  if (select_idx >= 0) {
    host_->deform_vector_->setCurrentIndex(select_idx);
  }
  host_->deform_vector_->blockSignals(false);
  host_->deform_vector_->setEnabled(host_->deform_vector_->count() > 0);
  host_->update_deformation_pipeline();
#endif
}


void ResultViewport::update_deformation_pipeline() {
#ifdef GMP_ENABLE_VTK_VIEWER
  if (host_->mode_ != VtkViewer::DataMode::Exodus || !host_->mapper_ || !host_->geom_) {
    return;
  }
  const bool enabled = host_->deform_enable_ && host_->deform_enable_->isChecked();
  const QString vector_name =
      host_->deform_vector_ ? host_->deform_vector_->currentData().toString() : "";
  if (!enabled || vector_name.isEmpty()) {
    host_->mapper_->SetInputConnection(host_->geom_->GetOutputPort());
    return;
  }
  if (!host_->warp_filter_) {
    host_->warp_filter_ = vtkSmartPointer<vtkWarpVector>::New();
  }
  host_->warp_filter_->SetInputConnection(host_->geom_->GetOutputPort());
  host_->warp_filter_->SetScaleFactor(
      host_->deform_scale_ ? host_->deform_scale_->value() : 1.0);
  auto name = vector_name.toUtf8();
  if (auto g = ComplexGeometry::SafeDownCast(host_->geom_); g && g->relativeShape() && name == "U")
    name = ComplexGeometry::relativeU;
  const auto association = ComplexGeometry::warpAssociation(
      host_->geom_->GetOutput(), name.constData());
  host_->warp_filter_->SetInputArrayToProcess(0, 0, 0, association, name.constData());
  host_->mapper_->SetInputConnection(host_->warp_filter_->GetOutputPort());
#endif
}


void ResultViewport::on_open_file() {
  const QString path =
      QFileDialog::getOpenFileName(host_, "Open Result or Mesh", host_->current_file_,
                                   "Exodus (*.e);;Gmsh Mesh (*.msh)");
  if (!path.isEmpty()) {
    host_->load_file(path);
  }
}


void ResultViewport::on_apply_range() {
#ifdef GMP_ENABLE_VTK_VIEWER
  if (!host_->mapper_) {
    return;
  }
  const bool auto_range = host_->auto_range_->isChecked();
  host_->range_min_->setEnabled(!auto_range);
  host_->range_max_->setEnabled(!auto_range);
  // Keep the full data precision for automatic contours. Spin boxes round
  // their values and would collapse small displacements into a zero range.
  if (auto_range) {
    const QSignalBlocker min_blocker(host_->range_min_);
    const QSignalBlocker max_blocker(host_->range_max_);
    host_->range_min_->setDecimals(15);
    host_->range_max_->setDecimals(15);
    host_->range_min_->setValue(field_range_[0]);
    host_->range_max_->setValue(field_range_[1]);
  }
  const double lo = auto_range ? field_range_[0] : host_->range_min_->value();
  const double hi = auto_range ? field_range_[1] : host_->range_max_->value();
  host_->mapper_->SetScalarRange(lo, hi);
  if (host_->lut_) {
    host_->lut_->SetRange(lo, hi);
    // An almost constant field can span just a few representable doubles.
    // Keep the measured range, but don't map solver roundoff to a full rainbow.
    const double scale = std::max(std::abs(lo), std::abs(hi));
    const bool uniform =
        auto_range && host_->mode_ == VtkViewer::DataMode::Exodus &&
        hi - lo <= 8 * std::numeric_limits<double>::epsilon() * scale;
    const int colors = uniform ? 1 : 256;
    if (host_->lut_->GetNumberOfTableValues() != colors) {
      host_->lut_->SetNumberOfTableValues(colors);
      host_->lut_->ForceBuild();
      if (host_->scalar_bar_)
        host_->scalar_bar_->SetNumberOfLabels(uniform ? 1 : 5);
    }
  }
  if (host_->render_window_) {
    host_->render_window_->Render();
  }
#endif
}


void ResultViewport::on_auto_refresh_toggled(bool enabled) {
  host_->set_refresh_enabled(enabled);
}


void ResultViewport::on_auto_refresh_tick() {
  host_->refresh_from_disk();
}


void ResultViewport::set_refresh_enabled(bool enabled) {
  if (enabled) {
    host_->refresh_timer_->start(host_->refresh_ms_->value());
  } else {
    host_->refresh_timer_->stop();
  }
}


void ResultViewport::setup_watcher(const QString& file_path) {
  if (!host_->watcher_) {
    host_->watcher_ = new QFileSystemWatcher(host_);
    QObject::connect(host_->watcher_, &QFileSystemWatcher::fileChanged, host_,
            [this](const QString&) { host_->schedule_reload(); });
    QObject::connect(host_->watcher_, &QFileSystemWatcher::directoryChanged, host_,
            [this](const QString&) { host_->schedule_reload(); });
  }
  const QStringList watched_files = host_->watcher_->files();
  if (!watched_files.isEmpty()) {
    host_->watcher_->removePaths(watched_files);
  }
  const QStringList watched_directories = host_->watcher_->directories();
  if (!watched_directories.isEmpty()) {
    host_->watcher_->removePaths(watched_directories);
  }

  if (file_path.isEmpty()) {
    return;
  }
  QFileInfo fi(file_path);
  const QString dir = fi.absolutePath();
  if (!dir.isEmpty()) {
    host_->watcher_->addPath(dir);
  }
  if (fi.exists()) {
    host_->watcher_->addPath(fi.absoluteFilePath());
    host_->last_file_size_ = fi.size();
    host_->last_file_mtime_ = fi.lastModified();
  }
}


void ResultViewport::schedule_reload() {
  host_->pending_reload_ = true;
  if (host_->debounce_timer_) {
    host_->debounce_timer_->start(300);
  }
}


void ResultViewport::refresh_from_disk() {
#ifdef GMP_ENABLE_VTK_VIEWER
  if (host_->current_file_.isEmpty()) {
    return;
  }
  QFileInfo fi(host_->current_file_);
  if (!fi.exists()) {
    return;
  }
  const bool changed =
      (host_->last_file_size_ != fi.size()) || (host_->last_file_mtime_ != fi.lastModified());
  if (changed) {
    history_cache_.clear();
    host_->last_file_size_ = fi.size();
    host_->last_file_mtime_ = fi.lastModified();
    if (host_->mode_ == VtkViewer::DataMode::Exodus) {
      host_->update_time_steps_from_reader(true);
    }
    if (host_->array_combo_->count() == 0) {
      host_->populate_arrays();
    }
    if (host_->mode_ == VtkViewer::DataMode::Mesh) {
      host_->set_mesh_file(host_->current_file_);
      return;
    }
  }
  if (host_->mode_ == VtkViewer::DataMode::Exodus) {
    host_->refresh_time_only();
  } else {
    host_->update_pipeline();
  }
#endif
}


void ResultViewport::refresh_time_only() {
#ifdef GMP_ENABLE_VTK_VIEWER
  if (host_->mode_ != VtkViewer::DataMode::Exodus) {
    return;
  }
  if (!host_->reader_ || !host_->geom_ || !host_->render_window_) {
    return;
  }
  if (host_->current_file_.isEmpty() || !host_->pipeline_ready_) {
    return;
  }
  if (!host_->time_steps_.empty()) {
    vtkInformation* info = host_->geom_->GetOutputInformation(0);
    if (info) {
      const int idx = host_->time_slider_->value();
      const double t = host_->time_steps_[idx];
      info->Set(vtkStreamingDemandDrivenPipeline::UPDATE_TIME_STEP(), t);
    }
  }
  // 在最终消费者上请求时间步，让 VTK 将 UPDATE_TIME_STEP 正确向上游传播。
  // 直接写 reader 的 output information 会在下游 Update 时被当前请求覆盖，
  // 导致不同时间步反复读取同一帧。
  host_->geom_->Update();
  // A scale animation renders a separate actor input. Keep the static
  // deformation mapper current for probes and the unscaled legend as well.
  if (host_->deform_enable_->isChecked() && host_->warp_filter_ &&
      !host_->time_steps_.empty()) {
    const double t = host_->time_steps_[host_->time_slider_->value()];
    // A moving basis can become singular and recover on the next frame.
    // Rebind the world vector before a warp reads the new frame.
    if (auto g = ComplexGeometry::SafeDownCast(host_->geom_); g && g->movingFrame)
      update_deformation_pipeline();
    host_->warp_filter_->UpdateTimeStep(t);
  }
  // 时间步变化后场数据已更新，必须重算当前数组范围并刷新映射，
  // 否则色标仍停留在旧时间步（加载时 t=0 全为 0，云图恒为均匀色）。
  if (host_->array_combo_ && host_->array_combo_->count() > 0) {
    host_->on_array_changed(host_->array_combo_->currentIndex());
  }
  host_->render_window_->Render();
#endif
}


void ResultViewport::update_time_steps_from_reader(bool keep_index) {
#ifdef GMP_ENABLE_VTK_VIEWER
  if (!host_->reader_ || host_->mode_ != VtkViewer::DataMode::Exodus) {
    return;
  }
  const int prev_index = host_->time_slider_->value();
  // 暂存当前时间步：文件被重写过程中 UpdateInformation 可能瞬时读不到
  // TIME_STEPS，若此时清空滑块状态，setRange(0,0) 会把当前值钳到 0 且
  // 无法恢复（后续 keep_index 只能保住已经被钳掉的 0）。
  std::vector<double> prev_steps;
  prev_steps.swap(host_->time_steps_);
  host_->reader_->UpdateInformation();

  host_->time_steps_.clear();
  vtkInformation* info = host_->reader_->GetOutputInformation(0);
  if (info && info->Has(vtkStreamingDemandDrivenPipeline::TIME_STEPS())) {
    const int len = info->Length(vtkStreamingDemandDrivenPipeline::TIME_STEPS());
    const double* steps =
        info->Get(vtkStreamingDemandDrivenPipeline::TIME_STEPS());
    for (int i = 0; i < len; ++i) {
      host_->time_steps_.push_back(steps[i]);
    }
  }

  if (host_->time_steps_.empty()) {
    if (!prev_steps.empty()) {
      // 瞬时读取失败：恢复原时间步状态，等下一次 watcher/refresh 事件再试。
      host_->time_steps_.swap(prev_steps);
      return;
    }
    host_->time_slider_->blockSignals(true);
    host_->time_slider_->setRange(0, 0);
    host_->time_slider_->setValue(0);
    host_->time_slider_->blockSignals(false);
    host_->active_frames_.clear();
    host_->active_times_.clear();
    host_->time_slider_->setEnabled(false);
    host_->time_label_->setText("t=0");
    return;
  }

  if (!keep_index || prev_steps != host_->time_steps_) {
    host_->active_frames_.clear();
    host_->active_times_.clear();
  }
  host_->time_slider_->setEnabled(true);
  const int idx = keep_index && prev_index < static_cast<int>(host_->time_steps_.size())
                      ? prev_index
                      : 0;
  // setRange 可能在钳位时触发 valueChanged，必须一并屏蔽，
  // 否则会伪发一次 on_time_changed 把时间步打回 0。
  host_->time_slider_->blockSignals(true);
  host_->time_slider_->setRange(0, static_cast<int>(host_->time_steps_.size()) - 1);
  host_->time_slider_->setValue(idx);
  host_->time_slider_->blockSignals(false);
  host_->time_label_->setText(QString("t=%1").arg(host_->time_steps_[idx]));
#endif
  emit host_->time_steps_changed();
}

void ResultViewport::load_file(const QString& path) {
  if (path.endsWith(".msh", Qt::CaseInsensitive)) {
    host_->set_mesh_file(path);
  } else {
    host_->set_exodus_file(path);
  }
}


}  // namespace gmp
