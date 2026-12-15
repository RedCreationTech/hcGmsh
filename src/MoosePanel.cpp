#include "gmp/MoosePanel.h"

#include "gmp/IconFactory.h"
#include "gmp/MooseInputGenerator.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QSet>
#include <QSpinBox>
#include <QString>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QStringList>
#include <QProcess>
#include <QStandardPaths>

#include "gmp/ComboPopupFix.h"

#include "gmp/L10n.h"

#include "gmp/ArtifactDialog.h"
#include "gmp/ApplicationProfile.h"
#include "gmp/MooseSnapshot.h"
#include "gmp/SnapshotService.h"
#include "gmp/OperationLog.h"
#include "gmp/RunSpec.h"
#include "gmp/SimClient.h"

#include <QDateTime>

#include <algorithm>

#ifdef GMP_ENABLE_GMSH_GUI
#include <gmsh.h>
#endif

namespace gmp {

namespace {

bool is_executable_file(const QString& path) {
  if (path.isEmpty()) {
    return false;
  }
  const QFileInfo info(path);
  return info.exists() && info.isFile() && info.isExecutable();
}

RunnerKind RunnerKindFromIndex(int idx) {
  switch (idx) {
    case 1:
      return RunnerKind::kWsl;
    case 2:
      return RunnerKind::kRemote;
    default:
      return RunnerKind::kLocal;
  }
}

QPair<QString, QString> project_artifact_paths(const QString& project_path) {
  const QFileInfo project_info(project_path.trimmed());
  if (project_path.trimmed().isEmpty() ||
      project_info.absolutePath().trimmed().isEmpty()) {
    return {};
  }

  QString project_name = project_info.fileName();
  if (project_name.endsWith(".gmp.yaml", Qt::CaseInsensitive)) {
    project_name.chop(QString(".gmp.yaml").size());
  } else {
    project_name = project_info.completeBaseName();
  }
  if (project_name.trimmed().isEmpty()) {
    project_name = "generated_input";
  }
  project_name.replace(QRegularExpression("[\\\\/:*?\"<>|]"), "_");

  const QString case_dir = project_info.absoluteDir().absoluteFilePath(
      ".work/case/" + project_name);
  return {case_dir, QDir(case_dir).absoluteFilePath(project_name + ".i")};
}

bool read_snapshot_manifest(const QString& snapshot_dir,
                            QJsonObject* manifest,
                            QString* error = nullptr) {
  const QString requested_dir = snapshot_dir.trimmed();
  if (requested_dir.isEmpty()) {
    if (error) {
      *error = QStringLiteral("No exported Job Snapshot is selected.");
    }
    return false;
  }
  const QString clean_dir = QDir::cleanPath(requested_dir);
  const QString manifest_path = QDir(clean_dir).filePath("manifest.json");
  QFile file(manifest_path);
  if (!file.open(QIODevice::ReadOnly)) {
    if (error) {
      *error = QString("The selected directory is not an exported Job "
                       "Snapshot (manifest.json is missing): %1")
                   .arg(manifest_path);
    }
    return false;
  }
  QJsonParseError parse_error;
  const QJsonDocument document =
      QJsonDocument::fromJson(file.readAll(), &parse_error);
  if (!document.isObject()) {
    if (error) {
      *error = QString("The snapshot manifest is not valid JSON: %1 (%2)")
                   .arg(manifest_path, parse_error.errorString());
    }
    return false;
  }
  const QJsonObject object = document.object();
  const QString input_file =
      object.value("input_snapshot").toObject().value("input_file").toString();
  if (object.value("contract").toString() != "CONTRACT-JOB" ||
      input_file.trimmed().isEmpty() ||
      !QFileInfo::exists(QDir(clean_dir).filePath(input_file))) {
    if (error) {
      *error = QString("The selected directory does not contain a complete "
                       "CONTRACT-JOB snapshot: %1")
                   .arg(clean_dir);
    }
    return false;
  }
  if (manifest) {
    *manifest = object;
  }
  return true;
}

QString normalized_existing_path(const QString& path) {
  const QFileInfo info(path);
  const QString canonical = info.canonicalFilePath();
  return canonical.isEmpty() ? QDir::cleanPath(info.absoluteFilePath())
                             : canonical;
}

bool snapshot_matches_project(const QJsonObject& manifest,
                              const QString& project_path) {
  const QString manifest_project =
      manifest.value("traceability").toObject().value("project_path").toString();
  if (project_path.trimmed().isEmpty() || manifest_project.trimmed().isEmpty()) {
    return true;
  }
  return normalized_existing_path(manifest_project) ==
         normalized_existing_path(project_path);
}

QString latest_project_snapshot(const QString& project_path) {
  if (project_path.trimmed().isEmpty()) {
    return {};
  }
  const QStringList snapshot_roots = {
      project_artifact_paths(project_path).first,
      QFileInfo(project_path).absolutePath()};
  for (const QString& root : snapshot_roots) {
    const QFileInfoList candidates = QDir(root).entryInfoList(
        {QStringLiteral("case-*")}, QDir::Dirs | QDir::NoDotAndDotDot,
        QDir::Time);
    for (const QFileInfo& candidate : candidates) {
      QJsonObject manifest;
      if (read_snapshot_manifest(candidate.absoluteFilePath(), &manifest) &&
          snapshot_matches_project(manifest, project_path)) {
        return candidate.absoluteFilePath();
      }
    }
  }
  return {};
}

}  // namespace

MoosePanel::MoosePanel(QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(8, 8, 8, 8);
  layout->setSpacing(8);

  auto* workspace_tabs = new QTabWidget();
  workspace_tabs->setObjectName("mooseWorkspaceTabs");

  auto* setup_page = new QWidget();
  auto* setup_layout = new QVBoxLayout(setup_page);
  setup_layout->setContentsMargins(8, 8, 8, 8);
  setup_layout->setSpacing(8);

  auto* execution_page = new QWidget();
  auto* execution_layout = new QVBoxLayout(execution_page);
  execution_layout->setContentsMargins(8, 8, 8, 8);
  execution_layout->setSpacing(8);

  auto* input_page = new QWidget();
  auto* input_layout = new QVBoxLayout(input_page);
  input_layout->setContentsMargins(8, 8, 8, 8);
  input_layout->setSpacing(8);

  // 弹窗精简：MOOSE 运行日志统一外移到主窗口 Console（append_log 实时
  // 镜像），面板不再内嵌日志页签；log_ 保留为隐藏存储供日志对话框使用。
  // 窗体高度统一处理：表单页签内容包一层滚动区（widgetResizable +
  // NoFrame），空间不足时页内滚动，不再压扁控件。Input 页主体是自带
  // 滚动的编辑器且吃拉伸吸收空间，不包（参照 GmshPanel 页签滚动模式）。
  auto add_scrolled_tab = [workspace_tabs](QWidget* content,
                                           const QString& title,
                                           const QString& object_name) {
    auto* scroll = new QScrollArea();
    scroll->setObjectName(object_name);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(content);
    workspace_tabs->addTab(scroll, title);
  };
  add_scrolled_tab(setup_page, "Case Setup", "mooseSetupPageScroll");
  add_scrolled_tab(execution_page, "Execution", "mooseExecutionPageScroll");
  workspace_tabs->addTab(input_page, "Input");

  auto* paths_box = new QGroupBox("Paths");
  auto* paths_form = new QFormLayout(paths_box);

  exec_path_ = new QComboBox();
  install_combo_popup_fix(exec_path_);
  exec_path_->setEditable(true);
  exec_path_->setInsertPolicy(QComboBox::NoInsert);
  exec_path_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  exec_path_->setToolTip("Path to moose executable");
  if (exec_path_->lineEdit()) {
    exec_path_->lineEdit()->setPlaceholderText(
        "Auto-detect MOOSE executable");
  }
  auto* pick_exec = new QPushButton("Browse...");
  pick_exec->setIcon(gmp::icons::get("open_geometry"));
  pick_exec->setObjectName("gmpIcon_browse");
  connect(pick_exec, &QPushButton::clicked, this, &MoosePanel::on_pick_exec);
  auto* exec_row = new QHBoxLayout();
  exec_row->addWidget(exec_path_);
  exec_row->addWidget(pick_exec);
  auto* exec_container = new QWidget();
  exec_container->setLayout(exec_row);
  paths_form->addRow("Executable", exec_container);

  input_path_ = new QLineEdit();
  input_path_->setPlaceholderText("Input file path (*.i)");
  auto* pick_input = new QPushButton("Browse...");
  pick_input->setIcon(gmp::icons::get("open_geometry"));
  pick_input->setObjectName("gmpIcon_browse_2");
  connect(pick_input, &QPushButton::clicked, this, &MoosePanel::on_pick_input);
  auto* input_row = new QHBoxLayout();
  input_row->addWidget(input_path_);
  input_row->addWidget(pick_input);
  auto* input_container = new QWidget();
  input_container->setLayout(input_row);
  paths_form->addRow("Input File", input_container);

  workdir_path_ = new QLineEdit();
  workdir_path_->setPlaceholderText("Working directory (optional)");
  auto* pick_workdir = new QPushButton("Browse...");
  pick_workdir->setIcon(gmp::icons::get("open_geometry"));
  pick_workdir->setObjectName("gmpIcon_browse_3");
  connect(pick_workdir, &QPushButton::clicked, this, &MoosePanel::on_pick_workdir);
  auto* workdir_row = new QHBoxLayout();
  workdir_row->addWidget(workdir_path_);
  workdir_row->addWidget(pick_workdir);
  auto* workdir_container = new QWidget();
  workdir_container->setLayout(workdir_row);
  paths_form->addRow("Work Dir", workdir_container);

  setup_layout->addWidget(paths_box);

  auto* mesh_box = new QGroupBox("Mesh");
  auto* mesh_form = new QFormLayout(mesh_box);
  mesh_path_ = new QComboBox();
  mesh_path_->setObjectName("jobMeshSelector");
  mesh_path_->setEditable(true);
  mesh_path_->setInsertPolicy(QComboBox::NoInsert);
  install_combo_popup_fix(mesh_path_);
  mesh_path_->lineEdit()->setPlaceholderText("Path to mesh file (.msh)");
  const auto mesh_path_changed = [this]() {
    const QString path = mesh_path_->currentText();
    if (!path.isEmpty()) {
      set_boundary_groups(read_boundary_groups_from_mesh(path));
    }
    emit this->mesh_path_changed(path);
  };
  connect(mesh_path_, QOverload<int>::of(&QComboBox::activated), this,
          [mesh_path_changed](int) { mesh_path_changed(); });
  connect(mesh_path_->lineEdit(), &QLineEdit::editingFinished, this,
          mesh_path_changed);
  auto* insert_mesh_btn = new QPushButton("Insert Mesh Block");
  insert_mesh_btn->setIcon(gmp::icons::get("insert_mesh_block"));
  insert_mesh_btn->setObjectName("gmpIcon_insert_mesh_block");
  connect(insert_mesh_btn, &QPushButton::clicked, this,
          &MoosePanel::on_insert_mesh_block);
  auto* mesh_row = new QHBoxLayout();
  mesh_row->addWidget(mesh_path_);
  mesh_row->addWidget(insert_mesh_btn);
  auto* mesh_container = new QWidget();
  mesh_container->setLayout(mesh_row);
  mesh_form->addRow("Mesh File", mesh_container);
  setup_layout->addWidget(mesh_box);

  auto* groups_box = new QGroupBox("Physical Groups");
  auto* groups_layout = new QVBoxLayout(groups_box);
  boundary_list_ = new QPlainTextEdit();
  boundary_list_->setReadOnly(true);
  boundary_list_->setMaximumHeight(120);
  boundary_list_->setPlaceholderText(
      "No boundary groups yet. Generate or sync a mesh first.");
  groups_layout->addWidget(boundary_list_);
  auto* bc_btn = new QPushButton("Insert BCs From Groups");
  bc_btn->setIcon(gmp::icons::get("insert_bcs_from_groups"));
  bc_btn->setObjectName("gmpIcon_insert_bcs_from_groups");
  connect(bc_btn, &QPushButton::clicked, this, &MoosePanel::on_insert_bcs_block);
  groups_layout->addWidget(bc_btn);
  setup_layout->addWidget(groups_box);
  setup_layout->addStretch(1);

  auto* run_box = new QGroupBox("Run");
  auto* run_form = new QFormLayout(run_box);

  use_mpi_ = new QCheckBox("Use mpiexec");
  use_mpi_->setChecked(false);
  run_form->addRow("", use_mpi_);

  mpi_ranks_ = new QSpinBox();
  mpi_ranks_->setRange(1, 4096);
  mpi_ranks_->setValue(4);
  run_form->addRow("MPI Ranks", mpi_ranks_);

  runner_kind_ = new QComboBox();
  install_combo_popup_fix(runner_kind_);
  runner_kind_->addItem("Local", static_cast<int>(RunnerKind::kLocal));
  runner_kind_->addItem("WSL", static_cast<int>(RunnerKind::kWsl));
  runner_kind_->addItem("Remote", static_cast<int>(RunnerKind::kRemote));
  run_form->addRow("Runner", runner_kind_);

  extra_args_ = new QLineEdit();
  extra_args_->setPlaceholderText("Extra args (e.g. --n-threads=4)");
  run_form->addRow("Extra Args", extra_args_);

  execution_layout->addWidget(run_box);

  // TASK-E2E-11: 作业提交入口（经 LIMS Facade, 不直连 C06, 不保存凭据）
  sim_client_ = new SimClient(this);
  auto* remote_box = new QGroupBox("Remote Job (via LIMS Facade)");
  auto* remote_form = new QFormLayout(remote_box);
  sim_server_ = new QLineEdit();
  sim_server_->setPlaceholderText(sim_client_->base_url());
  sim_server_->setToolTip("LIMS Facade base URL (GMP_LIMS_BASE_URL)");
  remote_form->addRow("Server", sim_server_);
  sim_project_ = new QLineEdit();
  sim_project_->setPlaceholderText("gmp-ise");
  remote_form->addRow("Project ID", sim_project_);
  auto* sim_btn_row = new QHBoxLayout();
  submit_remote_btn_ = new QPushButton("Submit Job");
  submit_remote_btn_->setIcon(gmp::icons::get("submit_job"));
  submit_remote_btn_->setObjectName("mooseSubmitRemoteJobButton");
  submit_remote_btn_->setToolTip(
      "Submit latest exported snapshot via LIMS Facade");
  auto* refresh_btn = new QPushButton("Refresh Status");
  refresh_btn->setIcon(gmp::icons::get("refresh"));
  refresh_btn->setObjectName("gmpIcon_refresh");
  auto* artifacts_btn = new QPushButton("Open Remote Artifact");
  artifacts_btn->setIcon(gmp::icons::get("remote_artifact"));
  artifacts_btn->setObjectName("gmpIcon_remote_artifact");
  connect(submit_remote_btn_, &QPushButton::clicked, this,
          &MoosePanel::on_submit_job);
  connect(refresh_btn, &QPushButton::clicked, this,
          &MoosePanel::on_refresh_job);
  connect(artifacts_btn, &QPushButton::clicked, this,
          &MoosePanel::on_open_artifacts);
  sim_btn_row->addWidget(submit_remote_btn_);
  sim_btn_row->addWidget(refresh_btn);
  sim_btn_row->addWidget(artifacts_btn);
  sim_btn_row->addStretch(1);
  auto* sim_btn_container = new QWidget();
  sim_btn_container->setLayout(sim_btn_row);
  remote_form->addRow("", sim_btn_container);
  sim_status_label_ = new QLabel("(no job submitted)");
  remote_form->addRow("Job", sim_status_label_);
  execution_layout->addWidget(remote_box);
  execution_layout->addStretch(1);

  connect(sim_client_, &SimClient::submit_finished, this,
          &MoosePanel::on_sim_submit_finished);
  connect(sim_client_, &SimClient::job_fetched, this,
          &MoosePanel::on_sim_job_fetched);
  connect(sim_client_, &SimClient::jobs_fetched, this,
          [this](bool ok, const QJsonArray& jobs, const QString& error) {
            if (!ok) {
              append_log("Remote job list refresh failed: " + error);
              gmp::log_operation("job", "Remote job list refresh FAILED: " +
                                            error);
              return;
            }
            append_log(QString("Remote job list refreshed: %1 job(s).")
                           .arg(jobs.size()));
            gmp::log_operation(
                "job", QString("Remote job list refreshed: %1 job(s).")
                           .arg(jobs.size()));
            for (const auto& value : jobs) {
              const QJsonObject job = value.toObject();
              const QString job_id = job.value("job_id").toString();
              if (job_id.isEmpty()) {
                continue;
              }
              QVariantMap info;
              info.insert("event", "status");
              info.insert("job_id", job_id);
              info.insert("state", job.value("state").toString());
              info.insert("case_name", job.value("case_name").toString());
              info.insert("created_at", job.value("created_at").toString());
              info.insert("started_at", job.value("started_at").toString());
              info.insert("finished_at",
                          job.value("finished_at").toString());
              if (job.value("percent").isDouble()) {
                info.insert("percent", job.value("percent").toDouble());
              }
              emit remote_job_event(info);
            }
          });
  // ---- 作业监控转发 ----
  connect(sim_client_, &SimClient::execution_status_fetched, this,
          [this](bool ok, const QJsonObject& body, const QString& error) {
            if (!ok) {
              append_log("Execution status refresh failed: " + error);
              return;
            }
            emit remote_execution_status(body.toVariantMap());
          });
  connect(sim_client_, &SimClient::job_files_fetched, this,
          [this](bool ok, const QJsonObject& body, const QString& error) {
            if (!ok) {
              append_log("Job files refresh failed: " + error);
              return;
            }
            emit remote_files(body.toVariantMap());
          });
  connect(sim_client_, &SimClient::job_log_fetched, this,
          [this](bool ok, const QString& text, const QString& error) {
            if (!ok) {
              append_log("Remote log fetch failed: " + error);
              return;
            }
            emit remote_log(log_job_id_, text);
          });
  connect(sim_client_, &SimClient::job_cancel_finished, this,
          [this](bool ok, const QJsonObject& body, const QString& error) {
            if (!ok) {
              append_log("Remote job cancel failed: " + error);
              gmp::log_operation("job", "Remote job cancel FAILED: " + error);
              return;
            }
            append_log("Remote job cancel accepted.");
            gmp::log_operation("job", "Remote job cancel accepted.");
            QVariantMap result = body.toVariantMap();
            result.insert("job_id", last_job_id_);
            emit remote_cancel_done(result);
            // 取消后同步一次列表与详情，尽快反映 canceled 状态。
            on_refresh_job();
          });
  connect(sim_client_, &SimClient::job_file_downloaded, this,
          [this](bool ok, const QString& dest_path, const QString& file_path,
                 const QString& error) {
            if (!ok) {
              append_log("Remote file download failed: " + error);
              gmp::log_operation("job", "Remote file download FAILED: " +
                                            error);
              return;
            }
            append_log("Remote file downloaded: " + dest_path);
            gmp::log_operation(
                "job", QString("Remote file downloaded: %1 -> %2")
                           .arg(file_path, dest_path));
            emit remote_file_downloaded(download_job_id_, file_path,
                                        dest_path);
          });

  auto* io_box = new QGroupBox("Input Editor");
  auto* io_layout = new QVBoxLayout(io_box);
  auto* template_row = new QHBoxLayout();
  template_kind_ = new QComboBox();
  install_combo_popup_fix(template_kind_);
  template_kind_->addItem("GeneratedMesh (Transient Diffusion)", "generated");
  template_kind_->addItem("FileMesh (Transient Diffusion)", "filemesh");
  template_kind_->addItem("GeneratedMesh (Nonlinear Heat)", "heat_generated");
  template_kind_->addItem("GeneratedMesh (Thermo-Mechanics)", "tm_generated");
  template_kind_->addItem("FileMesh (Thermo-Mechanics)", "tm_filemesh");
  // TASK-E2E-10 模板库（templates/moose/<key>/，见 template.json 来源记录）
  template_kind_->addItem("ASR 约束膨胀（小算例）", "tpl-asr-strip");
  template_kind_->addItem("ASR 约束膨胀（完整算例）", "tpl-asr-full");
  template_kind_->addItem("2D 坝静力预载 [prototype]", "tpl-dam-2d-static");
  template_kind_->addItem("2D 坝静力—动力两阶段 [prototype]",
                          "tpl-dam-2d-dyn");
  template_kind_->addItem("2D 坝 CDP 动力损伤（prototype）", "tpl-dam-2d-dyn-cdp");
  template_kind_->addItem("北京混凝土 CDP 参考等效损伤静力对标（prototype）",
                          "tpl-bj-concrete-cdp-static");
  auto* apply_template = new QPushButton("Apply Template");
  apply_template->setIcon(gmp::icons::get("apply_template"));
  apply_template->setObjectName("mooseApplyTemplateButton");
  connect(apply_template, &QPushButton::clicked, this,
          &MoosePanel::on_apply_template);
  template_row->addWidget(new QLabel("Template"));
  template_row->addWidget(template_kind_);
  template_row->addWidget(apply_template);
  template_status_label_ = new QLabel();
  template_row->addWidget(template_status_label_);
  template_row->addStretch(1);
  io_layout->addLayout(template_row);

  auto* mode_row = new QHBoxLayout();
  input_mode_selector_ = new QComboBox();
  input_mode_selector_->setObjectName("mooseInputModeSelector");
  install_combo_popup_fix(input_mode_selector_);
  input_mode_selector_->addItem("Structured (read-only)", "structured");
  input_mode_selector_->addItem("Expert (Custom Blocks)", "expert");
  input_mode_selector_->addItem("Manual (legacy)", "manual");
  input_mode_selector_->setToolTip(
      "Structured input is generated from the Model Tree. Expert mode only "
      "allows isolated Custom Blocks; Manual mode directly edits the input.");
  auto* preview_merge = new QPushButton("Validate & Preview Merge");
  preview_merge->setIcon(gmp::icons::get("preview_merge"));
  preview_merge->setObjectName("moosePreviewExpertMergeButton");
  connect(input_mode_selector_, QOverload<int>::of(&QComboBox::currentIndexChanged),
          this, &MoosePanel::on_input_mode_changed);
  connect(preview_merge, &QPushButton::clicked, this,
          &MoosePanel::on_preview_expert_merge);
  mode_row->addWidget(new QLabel("Input Mode"));
  mode_row->addWidget(input_mode_selector_);
  mode_row->addWidget(preview_merge);
  mode_row->addStretch(1);
  io_layout->addLayout(mode_row);

  auto* input_tabs = new QTabWidget();
  input_tabs->setObjectName("mooseInputDetailTabs");
  // 嵌套页签：比外层 workspace 页签弱一号，层级一眼可辨（样式见
  // AppStyle 的 gmpNestedTabs 规则）。
  input_tabs->setProperty("gmpNestedTabs", true);
  input_editor_ = new QPlainTextEdit();
  input_editor_->setObjectName("mooseGeneratedInputEditor");
  input_editor_->setPlaceholderText(
      "No generated input. Configure and sync the Model Tree, or apply a "
      "template.");
  input_tabs->addTab(input_editor_, "Generated Input");

  custom_blocks_editor_ = new QPlainTextEdit();
  custom_blocks_editor_->setObjectName("mooseCustomBlocksEditor");
  custom_blocks_editor_->setPlaceholderText(
      l10n::current_language() == l10n::Language::Chinese
          ? QString::fromUtf8(
                "仅限专家的 MOOSE 块，例如:\n"
                "[Checkpoint]\n  execute_on = 'timestep_end'\n[]")
          : QString(
                "Expert-only MOOSE blocks, for example:\n"
                "[Checkpoint]\n  execute_on = 'timestep_end'\n[]"));
  connect(custom_blocks_editor_, &QPlainTextEdit::textChanged, this, [this]() {
    custom_blocks_text_ = custom_blocks_editor_->toPlainText();
  });
  input_tabs->addTab(custom_blocks_editor_, "Custom Blocks");

  generation_report_editor_ = new QPlainTextEdit();
  generation_report_editor_->setObjectName("mooseGenerationReport");
  generation_report_editor_->setReadOnly(true);
  generation_report_editor_->setPlaceholderText(
      "Sync the Model Tree to view block provenance and mapping details.");
  input_tabs->addTab(generation_report_editor_, "Generation Report");

  io_layout->addWidget(input_tabs, 1);

  auto* io_actions = new QHBoxLayout();
  auto* write_btn = new QPushButton("Write Input");
  write_btn->setIcon(gmp::icons::get("write_input"));
  write_btn->setObjectName("gmpIcon_write_input");
  connect(write_btn, &QPushButton::clicked, this, &MoosePanel::on_write_input);
  io_actions->addWidget(write_btn);
  export_snapshot_btn_ = new QPushButton("Export Job Snapshot");
  export_snapshot_btn_->setIcon(gmp::icons::get("export_snapshot"));
  export_snapshot_btn_->setObjectName("mooseExportSnapshotButton");
  export_snapshot_btn_->setToolTip(
      "Export .i + referenced mesh/extra files + manifest.json "
      "(CONTRACT-JOB input_snapshot)");
  connect(export_snapshot_btn_, &QPushButton::clicked, this,
          &MoosePanel::on_export_snapshot);
  io_actions->addWidget(export_snapshot_btn_);
  io_actions->addStretch(1);
  io_layout->addLayout(io_actions);

  input_layout->addWidget(io_box, 1);

  log_ = new QPlainTextEdit(this);
  log_->setReadOnly(true);
  log_->hide();

  layout->addWidget(workspace_tabs, 1);

  auto* action_row = new QHBoxLayout();
  validate_workflow_btn_ = new QPushButton("Validate Workflow");
  validate_workflow_btn_->setIcon(gmp::icons::get("validate_workflow"));
  run_btn_ = new QPushButton("Run");
  run_btn_->setIcon(gmp::icons::get("run"));
  check_btn_ = new QPushButton("Check Input");
  check_btn_->setIcon(gmp::icons::get("check_input"));
  stop_btn_ = new QPushButton("Stop");
  stop_btn_->setIcon(gmp::icons::get("stop"));
  validate_workflow_btn_->setObjectName("mooseValidateWorkflowButton");
  validate_workflow_btn_->setToolTip(
      "Validate Model Tree completeness and cross-object references. This "
      "does not run the MOOSE executable.");
  run_btn_->setObjectName("mooseRunButton");
  check_btn_->setObjectName("mooseCheckButton");
  stop_btn_->setObjectName("mooseStopButton");
  stop_btn_->setEnabled(false);
  connect(run_btn_, &QPushButton::clicked, this, &MoosePanel::on_run);
  connect(check_btn_, &QPushButton::clicked, this, &MoosePanel::on_check_input);
  connect(stop_btn_, &QPushButton::clicked, this, &MoosePanel::on_stop);
  connect(validate_workflow_btn_, &QPushButton::clicked, this,
          &MoosePanel::workflow_validation_requested);
  action_row->addWidget(validate_workflow_btn_);
  action_row->addWidget(run_btn_);
  action_row->addWidget(check_btn_);
  action_row->addWidget(stop_btn_);
  action_row->addStretch(1);
  layout->addLayout(action_row);

  // Workspace dialogs are wide enough to keep labels and fields on one row.
  for (auto* f : findChildren<QFormLayout*>()) {
    f->setRowWrapPolicy(QFormLayout::DontWrapRows);
    f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  }

  append_log("MOOSE panel ready.");
  load_settings();
  if (structured_input_.isEmpty()) {
    structured_input_ = input_editor_->toPlainText();
  }
  refresh_input_mode_ui();
}

void MoosePanel::on_pick_exec() {
  const QString path = QFileDialog::getOpenFileName(this, "Select MOOSE executable",
                                                    exec_path_->currentText());
  if (!path.isEmpty()) {
    exec_path_->setCurrentText(path);
    update_exec_history(path);
  }
}

void MoosePanel::on_pick_input() {
  const QString path =
      QFileDialog::getSaveFileName(this, "Select input file", input_path_->text(),
                                   "MOOSE Input (*.i)");
  if (!path.isEmpty()) {
    input_path_->setText(path);
    workdir_path_->setText(QFileInfo(path).absolutePath());
    save_settings();
  }
}

void MoosePanel::on_pick_workdir() {
  const QString path =
      QFileDialog::getExistingDirectory(this, "Select working directory",
                                        workdir_path_->text());
  if (!path.isEmpty()) {
    workdir_path_->setText(path);
    save_settings();
  }
}

void MoosePanel::on_write_input() {
  const QString out_path = input_path_->text();
  if (out_path.isEmpty()) {
    append_log("Input path is empty.");
    return;
  }

  QDir().mkpath(QFileInfo(out_path).absolutePath());
  QFile file(out_path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    append_log("Failed to write input file.");
    return;
  }
  file.write(input_editor_->toPlainText().toUtf8());
  file.close();
  workdir_path_->setText(QFileInfo(out_path).absolutePath());
  append_log("Input file written: " + out_path);
  save_settings();
}

void MoosePanel::on_run() {
  run_task(false);
}

void MoosePanel::run_job() {
  on_run();
}

void MoosePanel::on_stop() {
  if (!runner_) {
    return;
  }
  runner_->stop();
}

void MoosePanel::stop_job() {
  on_stop();
}

QString MoosePanel::log_text() const {
  return log_ ? log_->toPlainText() : QString();
}

QString MoosePanel::log_tail(int max_lines) const {
  if (!log_) {
    return QString();
  }
  QStringList lines = log_->toPlainText().split('\n');
  if (max_lines > 0 && lines.size() > max_lines) {
    lines = lines.mid(lines.size() - max_lines);
  }
  return lines.join("\n");
}

void MoosePanel::on_check_input() {
  run_task(true);
}

void MoosePanel::check_input() {
  on_check_input();
}

void MoosePanel::set_external_busy(bool busy) {
  external_busy_ = busy;
  set_running(running_);
}

void MoosePanel::append_log(const QString& text) {
  if (log_) {
    log_->appendPlainText(text);
  }
  // 日志统一出口：实时镜像到主窗口 Console 与操作日志文件。
  gmp::log_operation("solver", text);
}

void MoosePanel::handle_output(const QString& text) {
  output_buffer_ += text;
  int idx = -1;
  while ((idx = output_buffer_.indexOf('\n')) != -1) {
    const QString line = output_buffer_.left(idx).trimmed();
    output_buffer_.remove(0, idx + 1);
    if (!line.isEmpty()) {
      append_log(line);
      const QRegularExpression re(R"m((['"]?)([A-Za-z0-9_./\\-]+\.e)\1)m");
      auto it = re.globalMatch(line);
      while (it.hasNext()) {
        const auto m = it.next();
        const QString token = m.captured(2);
        const QString resolved = resolve_exodus_path(token);
        if (!resolved.isEmpty()) {
          maybe_emit_exodus(resolved);
        }
      }
    }
  }
}

void MoosePanel::flush_output() {
  if (output_buffer_.isEmpty()) {
    return;
  }
  handle_output("\n");
}

void MoosePanel::set_running(bool running) {
  running_ = running;
  if (run_btn_) {
    run_btn_->setEnabled(!running && !external_busy_);
  }
  if (check_btn_) {
    check_btn_->setEnabled(!running && !external_busy_);
  }
  if (stop_btn_) {
    stop_btn_->setEnabled(running);
  }
}

void MoosePanel::set_mesh_path(const QString& path) {
  if (!path.isEmpty() && mesh_path_->findText(path) < 0) {
    mesh_path_->addItem(path);
  }
  mesh_path_->setCurrentText(path);
  const QString current_input = input_editor_->toPlainText();
  // Changing/restoring a mesh path must retain generated mesh-level controls.
  // Model sync separately regenerates these from the selected Mesh object.
  const QRegularExpression patch_re(
      QStringLiteral("(?:^|\\n)\\[Mesh\\]\\s*\\n\\s*patch_update_strategy\\s*=\\s*(\\w+)"));
  const QString strategy = patch_re.match(current_input).captured(1);
  const QString updated = inject_mesh_block(current_input, path, strategy);
  if (!updated.isEmpty()) {
    input_editor_->setPlainText(updated);
    append_log("Mesh path injected into [Mesh] block.");
  }
  if (!path.isEmpty()) {
    set_boundary_groups(read_boundary_groups_from_mesh(path));
  }
  save_settings();
}

void MoosePanel::set_mesh_paths(const QStringList& paths) {
  const QString current = mesh_path_->currentText();
  const QSignalBlocker blocker(mesh_path_);
  mesh_path_->clear();
  mesh_path_->addItems(paths);
  if (!current.isEmpty() && mesh_path_->findText(current) < 0) {
    mesh_path_->addItem(current);
  }
  mesh_path_->setCurrentText(current);
}

void MoosePanel::set_boundary_groups(const QStringList& names) {
  boundary_names_ = names;
  boundary_list_->setPlainText(boundary_names_.join("\n"));

  // Auto-update BCs only if current BCs look like the default template.
  const QString updated =
      inject_bcs_block(input_editor_->toPlainText(), boundary_names_, false);
  if (!updated.isEmpty()) {
    input_editor_->setPlainText(updated);
    append_log("BCs block updated from physical groups.");
  }
  save_settings();
}

QVariantMap MoosePanel::moose_settings() const {
  QVariantMap map;
  map.insert("exec_path", exec_path_ ? exec_path_->currentText() : "");
  map.insert("input_path", input_path_ ? input_path_->text() : "");
  map.insert("workdir", workdir_path_ ? workdir_path_->text() : "");
  map.insert("mesh_path", mesh_path_ ? mesh_path_->currentText() : "");
  map.insert("use_mpi", use_mpi_ && use_mpi_->isChecked());
  map.insert("mpi_ranks", mpi_ranks_ ? mpi_ranks_->value() : 1);
  map.insert("runner_kind",
             runner_kind_ ? runner_kind_->currentIndex() : 0);
  map.insert("template_key",
             template_kind_ ? template_kind_->currentData().toString() : "");
  map.insert("extra_args", extra_args_ ? extra_args_->text() : "");
  map.insert("input_text", input_editor_ ? input_editor_->toPlainText() : "");
  map.insert("input_mode", input_mode_);
  map.insert("structured_input", structured_input_);
  map.insert("custom_blocks", custom_blocks_text_);
  map.insert("generation_report", generation_report_text_);
  map.insert("last_snapshot_dir", last_snapshot_dir_);
  return map;
}

void MoosePanel::apply_moose_settings(const QVariantMap& settings) {
  if (exec_path_) {
    const QString exec_path =
        settings.value("exec_path", exec_path_->currentText()).toString();
    if (!exec_path.isEmpty()) {
      update_exec_history(exec_path);
    }
    exec_path_->setCurrentText(exec_path);
  }
  if (input_path_) {
    input_path_->setText(
        settings.value("input_path", input_path_->text()).toString());
  }
  if (workdir_path_) {
    workdir_path_->setText(
        settings.value("workdir", workdir_path_->text()).toString());
  }
  if (mesh_path_) {
    mesh_path_->setCurrentText(
        settings.value("mesh_path", mesh_path_->currentText()).toString());
  }
  if (use_mpi_) {
    use_mpi_->setChecked(
        settings.value("use_mpi", use_mpi_->isChecked()).toBool());
  }
  if (mpi_ranks_) {
    mpi_ranks_->setValue(
        settings.value("mpi_ranks", mpi_ranks_->value()).toInt());
  }
  if (runner_kind_) {
    runner_kind_->setCurrentIndex(
        settings.value("runner_kind", runner_kind_->currentIndex()).toInt());
  }
  const QString template_key = settings.value("template_key").toString();
  const QString input_text = settings.value("input_text").toString();
  if (!template_key.isEmpty()) {
    const bool apply_now = input_text.isEmpty();
    set_template_by_key(template_key, apply_now);
  }
  if (extra_args_) {
    extra_args_->setText(
        settings.value("extra_args", extra_args_->text()).toString());
  }
  if (input_editor_ && !input_text.isEmpty()) {
    input_editor_->setPlainText(input_text);
  }
  if (settings.contains("structured_input")) {
    structured_input_ = settings.value("structured_input").toString();
  } else if (!input_text.isEmpty()) {
    // 旧项目没有独立结构化区；首次加载以其 input_text 为基线。
    structured_input_ = input_text;
  }
  if (settings.contains("custom_blocks")) {
    custom_blocks_text_ = settings.value("custom_blocks").toString();
    if (custom_blocks_editor_) {
      const QSignalBlocker blocker(custom_blocks_editor_);
      custom_blocks_editor_->setPlainText(custom_blocks_text_);
    }
  }
  if (settings.contains("generation_report")) {
    generation_report_text_ = settings.value("generation_report").toString();
    if (generation_report_editor_) {
      generation_report_editor_->setPlainText(generation_report_text_);
    }
  }
  if (settings.contains("last_snapshot_dir")) {
    last_snapshot_dir_ = settings.value("last_snapshot_dir").toString();
  }
  if (settings.contains("input_mode")) {
    set_input_mode(settings.value("input_mode").toString());
  } else {
    refresh_input_mode_ui();
  }
  save_settings();
}

void MoosePanel::apply_model_blocks(const QString& functions,
                                    const QString& variables,
                                    const QString& materials,
                                    const QString& bcs,
                                    const QString& kernels,
                                    const QString& outputs,
                                    const QString& executioner) {
  QString input = input_editor_->toPlainText();
  // 同步也是旧项目的自愈入口：历史版本可能把旧式 [Mesh] 的外层 []
  // 遗留在直接路径块之后。只要当前已有网格路径，就在装配其他模型块前
  // 统一规范化 Mesh 块，无需用户重新选择或重新生成网格。
  const QString current_mesh_path =
      mesh_path_ ? mesh_path_->currentText().trimmed() : QString();
  if (!current_mesh_path.isEmpty()) {
    input = inject_mesh_block(input, current_mesh_path);
  }
  input = upsert_block(input, "Functions", functions);
  input = upsert_block(input, "Variables", variables);
  input = upsert_block(input, "Materials", materials);
  input = upsert_block(input, "BCs", bcs);
  input = upsert_block(input, "Kernels", kernels);
  input = upsert_block(input, "Outputs", outputs);
  input = upsert_block(input, "Executioner", executioner);
  if (input != input_editor_->toPlainText()) {
    input_editor_->setPlainText(input);
    append_log("Input updated from Model Tree.");
  }
  save_settings();
}

void MoosePanel::set_template_by_key(const QString& key, bool apply_now) {
  if (!template_kind_) {
    return;
  }
  int idx = -1;
  for (int i = 0; i < template_kind_->count(); ++i) {
    if (template_kind_->itemData(i).toString() == key) {
      idx = i;
      break;
    }
  }
  if (idx < 0) {
    append_log("Unknown template key: " + key);
    return;
  }
  template_kind_->setCurrentIndex(idx);
  if (apply_now) {
    on_apply_template();
  }
}

void MoosePanel::on_apply_template() {
  const QString key = template_kind_->currentData().toString();
  if (key.startsWith("tpl-")) {
    apply_library_template(key);
    save_settings();
    return;
  }
  current_template_ = MooseTemplateInfo();
  update_template_status_label();
  if (key == "filemesh") {
    const QString path =
        mesh_path_->currentText().isEmpty() ? "path/to/mesh.msh"
                                           : mesh_path_->currentText();
    input_editor_->setPlainText(template_file_mesh(path));
  } else if (key == "heat_generated") {
    input_editor_->setPlainText(template_heat_generated_mesh());
  } else if (key == "tm_filemesh") {
    const QString path =
        mesh_path_->currentText().isEmpty() ? "path/to/mesh.msh"
                                           : mesh_path_->currentText();
    input_editor_->setPlainText(template_tm_file_mesh(path));
  } else if (key == "tm_generated") {
    input_editor_->setPlainText(template_tm_generated_mesh());
  } else {
    input_editor_->setPlainText(template_generated_mesh());
  }

  if (key.startsWith("tm_")) {
    const QString combined =
        find_exec_in_parents("external/moose/modules/combined/combined-opt", 6);
    if (!combined.isEmpty()) {
      update_exec_history(combined);
      append_log("Thermo-mechanics template selected. Using: " + combined);
    } else {
      append_log("Thermo-mechanics template selected, but combined-opt was not found.");
    }
  }
  structured_input_ = input_editor_->toPlainText();
  if (input_mode_ == QStringLiteral("expert")) {
    QString merged;
    QString error;
    if (merge_expert_blocks(structured_input_, custom_blocks_text_, &merged,
                            &error)) {
      input_editor_->setPlainText(merged);
    } else {
      append_log("Expert Custom Blocks rejected: " + error);
    }
  }
  refresh_input_mode_ui();
  save_settings();
}

void MoosePanel::apply_library_template(const QString& key) {
  const QString root = moose_templates_root();
  if (root.isEmpty()) {
    append_log("Template library not found (set GMP_MOOSE_TEMPLATES).");
    return;
  }
  const MooseTemplateInfo info = load_moose_template(root, key);
  if (!info.valid) {
    append_log("Template not found or invalid: " + key + " under " + root);
    return;
  }
  QFile file(info.input_path);
  if (!file.open(QIODevice::ReadOnly)) {
    append_log("Failed to read template input: " + info.input_path);
    return;
  }
  input_editor_->setPlainText(QString::fromUtf8(file.readAll()));
  structured_input_ = input_editor_->toPlainText();
  if (input_mode_ == QStringLiteral("expert")) {
    QString merged;
    QString error;
    if (merge_expert_blocks(structured_input_, custom_blocks_text_, &merged,
                            &error)) {
      input_editor_->setPlainText(merged);
    } else {
      append_log("Expert Custom Blocks rejected: " + error);
    }
  }
  current_template_ = info;
  update_template_status_label();
  append_log("Template loaded: " + key + " [" + info.status + "]");
  if (!info.source_desc.isEmpty()) {
    append_log("  source: " + info.source_desc);
  }
  if (info.status == "prototype") {
    append_log(
        "  WARNING: prototype template - 不作为工程结论 (not for "
        "engineering conclusions).");
  }
}

void MoosePanel::update_template_status_label() {
  if (!template_status_label_) {
    return;
  }
  if (!current_template_.valid) {
    template_status_label_->clear();
    template_status_label_->setStyleSheet(QString());
    return;
  }
  template_status_label_->setText(
      QString("[%1] %2").arg(current_template_.status,
                             current_template_.display_name));
  if (current_template_.status == "prototype") {
    template_status_label_->setStyleSheet(
        "color: #b26a00; font-weight: bold;");
  } else {
    template_status_label_->setStyleSheet("color: #2e7d32;");
  }
}

void MoosePanel::set_application_profile(const QVariantMap& profile) {
  application_profile_map_ = profile;
}

void MoosePanel::set_unit_contract(const QVariantMap& unit_contract) {
  unit_contract_map_ = unit_contract;
}

void MoosePanel::set_physical_group_manifest(
    const PhysicalGroupManifest& manifest) {
  physical_group_manifest_ = manifest;
}

void MoosePanel::set_project_context(const QString& project_path) {
  project_path_ = project_path;
  QJsonObject manifest;
  if (!read_snapshot_manifest(last_snapshot_dir_, &manifest) ||
      !snapshot_matches_project(manifest, project_path_)) {
    last_snapshot_dir_ = latest_project_snapshot(project_path_);
    if (!last_snapshot_dir_.isEmpty()) {
      append_log("Recovered latest exported Job Snapshot: " +
                 last_snapshot_dir_);
    }
  }
}

void MoosePanel::rebase_project_artifact_paths(const QString& project_path) {
  const auto paths = project_artifact_paths(project_path);
  if (paths.first.isEmpty() || paths.second.isEmpty()) {
    return;
  }
  project_path_ = project_path;
  input_path_->setText(paths.second);
  workdir_path_->setText(paths.first);
}

void MoosePanel::reset_project_state() {
  project_path_.clear();
  application_profile_map_.clear();
  unit_contract_map_.clear();
  physical_group_manifest_ = PhysicalGroupManifest();
  extra_file_sources_.clear();

  if (input_path_) {
    input_path_->clear();
  }
  if (workdir_path_) {
    workdir_path_->clear();
  }
  if (mesh_path_) {
    const QSignalBlocker blocker(mesh_path_);
    mesh_path_->clear();
    mesh_path_->setCurrentText(QString());
  }
  boundary_names_.clear();
  if (boundary_list_) {
    boundary_list_->clear();
  }

  if (template_kind_) {
    const QSignalBlocker blocker(template_kind_);
    const int generated = template_kind_->findData(QStringLiteral("generated"));
    template_kind_->setCurrentIndex(generated >= 0 ? generated : 0);
  }
  current_template_ = MooseTemplateInfo();
  update_template_status_label();
  structured_input_.clear();
  custom_blocks_text_.clear();
  generation_report_text_.clear();
  if (input_editor_) {
    input_editor_->clear();
  }
  if (custom_blocks_editor_) {
    const QSignalBlocker blocker(custom_blocks_editor_);
    custom_blocks_editor_->clear();
  }
  if (generation_report_editor_) {
    generation_report_editor_->clear();
  }
  set_input_mode(QStringLiteral("structured"));

  last_exodus_.clear();
  last_snapshot_dir_.clear();
  last_job_id_.clear();
  log_job_id_.clear();
  download_job_id_.clear();
  if (sim_status_label_) {
    sim_status_label_->setText(l10n::tr("(no job submitted)"));
  }
  set_workflow_preflight(false, {});
}

void MoosePanel::set_input_mode(const QString& input_mode) {
  static const QSet<QString> allowed = {QStringLiteral("structured"),
                                        QStringLiteral("expert"),
                                        QStringLiteral("manual")};
  if (!allowed.contains(input_mode)) {
    append_log("Unknown snapshot input_mode ignored: " + input_mode);
    return;
  }
  input_mode_ = input_mode;
  if (input_mode_selector_) {
    const int index = input_mode_selector_->findData(input_mode_);
    if (index >= 0 && index != input_mode_selector_->currentIndex()) {
      const QSignalBlocker blocker(input_mode_selector_);
      input_mode_selector_->setCurrentIndex(index);
    }
  }
  refresh_input_mode_ui();
}

void MoosePanel::set_extra_file_sources(
    const QMap<QString, QString>& sources) {
  extra_file_sources_ = sources;
}

QString MoosePanel::input_text() const {
  return input_editor_ ? input_editor_->toPlainText() : QString();
}

QString MoosePanel::input_mode() const {
  return input_mode_;
}

QString MoosePanel::custom_blocks_text() const {
  return custom_blocks_text_;
}

QString MoosePanel::generation_report() const {
  return generation_report_text_;
}

void MoosePanel::set_workflow_preflight(bool ready,
                                        const QStringList& blockers) {
  workflow_ready_ = ready;
  workflow_blockers_ = blockers;
  const QString tooltip =
      ready
          ? QStringLiteral("Workflow preflight passed.")
          : QStringLiteral("Workflow preflight blocked:\n- %1")
                .arg(blockers.isEmpty()
                         ? QStringLiteral("Run Job > Validate Workflow for details.")
                         : blockers.join(QStringLiteral("\n- ")));
  if (export_snapshot_btn_) {
    export_snapshot_btn_->setEnabled(ready);
    export_snapshot_btn_->setToolTip(tooltip);
  }
  if (submit_remote_btn_) {
    submit_remote_btn_->setEnabled(ready);
    submit_remote_btn_->setToolTip(tooltip);
  }
}

void MoosePanel::begin_model_sync() {
  if (!input_editor_) {
    return;
  }
  if (structured_input_.isEmpty()) {
    structured_input_ = input_editor_->toPlainText();
  }
  // 专家扩展永远基于纯结构化输入重新装配，避免重复同步时把上一次附加区
  // 当成系统生成区再次参与 upsert。
  if (input_mode_ == QStringLiteral("structured") ||
      input_mode_ == QStringLiteral("expert")) {
    input_editor_->setPlainText(structured_input_);
  }
}

bool MoosePanel::finalize_model_sync(const QString& generation_report,
                                     QString* error) {
  if (!input_editor_) {
    if (error) {
      *error = QStringLiteral("Input editor is unavailable.");
    }
    return false;
  }
  structured_input_ = input_editor_->toPlainText().trimmed() + "\n";
  generation_report_text_ = generation_report;
  if (generation_report_editor_) {
    generation_report_editor_->setPlainText(generation_report_text_);
  }
  if (input_mode_ == QStringLiteral("expert")) {
    QString merged;
    QString merge_error;
    if (!merge_expert_blocks(structured_input_, custom_blocks_text_, &merged,
                             &merge_error)) {
      input_editor_->setPlainText(structured_input_);
      if (error) {
        *error = merge_error;
      }
      append_log("Expert Custom Blocks rejected: " + merge_error);
      return false;
    }
    input_editor_->setPlainText(merged);
  } else if (input_mode_ == QStringLiteral("structured")) {
    input_editor_->setPlainText(structured_input_);
  }
  refresh_input_mode_ui();
  save_settings();
  return true;
}

void MoosePanel::on_input_mode_changed(int index) {
  if (!input_mode_selector_ || index < 0) {
    return;
  }
  const QString mode = input_mode_selector_->itemData(index).toString();
  if (mode.isEmpty() || mode == input_mode_) {
    refresh_input_mode_ui();
    return;
  }
  input_mode_ = mode;
  if (input_mode_ == QStringLiteral("structured")) {
    if (!structured_input_.isEmpty()) {
      input_editor_->setPlainText(structured_input_);
    }
  } else if (input_mode_ == QStringLiteral("expert")) {
    QString merged;
    QString error;
    if (merge_expert_blocks(structured_input_, custom_blocks_text_, &merged,
                            &error)) {
      input_editor_->setPlainText(merged);
    } else {
      input_editor_->setPlainText(structured_input_);
      append_log("Expert Custom Blocks rejected: " + error);
    }
  }
  refresh_input_mode_ui();
  save_settings();
}

void MoosePanel::refresh_input_mode_ui() {
  if (input_editor_) {
    input_editor_->setReadOnly(input_mode_ != QStringLiteral("manual"));
    input_editor_->setToolTip(
        input_mode_ == QStringLiteral("manual")
            ? QStringLiteral("Legacy manual input editing mode.")
            : QStringLiteral(
                  "Generated from the Model Tree. Switch to Expert mode and "
                  "edit only the Custom Blocks tab to extend it."));
  }
  if (custom_blocks_editor_) {
    const bool expert = input_mode_ == QStringLiteral("expert");
    custom_blocks_editor_->setReadOnly(!expert);
    custom_blocks_editor_->setEnabled(expert);
  }
}

bool MoosePanel::merge_expert_blocks(const QString& structured,
                                     const QString& custom_blocks,
                                     QString* merged,
                                     QString* error) const {
  const QString custom = custom_blocks.trimmed();
  if (custom.isEmpty()) {
    if (merged) {
      *merged = structured.trimmed() + "\n";
    }
    return true;
  }

  auto parse_paths = [](const QString& text, bool validate_balance,
                        QString* parse_error) {
    QSet<QString> paths;
    QStringList context;
    int depth = 0;
    const QRegularExpression header_re(
        QStringLiteral(R"(^\s*\[([^\]]*)\]\s*(?:#.*)?$)"));
    const QStringList lines = text.split('\n');
    for (int line_no = 0; line_no < lines.size(); ++line_no) {
      const QString trimmed = lines.at(line_no).trimmed();
      if (trimmed.isEmpty() || trimmed.startsWith('#')) {
        continue;
      }
      const auto match = header_re.match(lines.at(line_no));
      if (!match.hasMatch()) {
        if (validate_balance && depth == 0) {
          if (parse_error) {
            *parse_error = QString("Line %1 is outside a MOOSE block: %2")
                               .arg(line_no + 1)
                               .arg(trimmed);
          }
          return QSet<QString>();
        }
        continue;
      }
      const QString token = match.captured(1).trimmed();
      if (token.isEmpty() || token == QStringLiteral("../")) {
        --depth;
        if (!context.isEmpty()) {
          context.removeLast();
        }
        if (validate_balance && depth < 0) {
          if (parse_error) {
            *parse_error = QString("Unexpected block close at line %1.")
                               .arg(line_no + 1);
          }
          return QSet<QString>();
        }
        continue;
      }
      ++depth;
      QString path;
      if (token.startsWith("./")) {
        const QString child = token.mid(2);
        path = context.isEmpty() ? child : context.last() + "/" + child;
      } else if (token.contains('/')) {
        path = token;
      } else {
        path = context.isEmpty() ? token : context.last() + "/" + token;
      }
      if (validate_balance && paths.contains(path)) {
        if (parse_error) {
          *parse_error = QString("Duplicate Custom Block header: [%1]")
                             .arg(path);
        }
        return QSet<QString>();
      }
      paths.insert(path);
      context.append(path);
    }
    if (validate_balance && depth != 0) {
      if (parse_error) {
        *parse_error = QString("Custom Blocks are not balanced (%1 unclosed).")
                           .arg(depth);
      }
      return QSet<QString>();
    }
    return paths;
  };

  QString parse_error;
  const QSet<QString> custom_paths = parse_paths(custom, true, &parse_error);
  if (!parse_error.isEmpty()) {
    if (error) {
      *error = parse_error;
    }
    return false;
  }
  if (custom_paths.isEmpty()) {
    if (error) {
      *error = QStringLiteral("Custom Blocks contain no top-level MOOSE block.");
    }
    return false;
  }
  const QSet<QString> managed_paths = parse_paths(structured, false, nullptr);
  QStringList conflicts;
  for (const auto& path : custom_paths) {
    if (managed_paths.contains(path)) {
      conflicts << path;
    }
  }
  conflicts.sort();
  if (!conflicts.isEmpty()) {
    if (error) {
      *error = QString("Custom Blocks conflict with Model Tree managed paths: %1")
                   .arg(conflicts.join(", "));
    }
    return false;
  }

  if (merged) {
    *merged = structured.trimmed() +
              QStringLiteral(
                  "\n\n# --- GMP EXPERT CUSTOM BLOCKS BEGIN ---\n") +
              custom +
              QStringLiteral(
                  "\n# --- GMP EXPERT CUSTOM BLOCKS END ---\n");
  }
  return true;
}

QString MoosePanel::expert_diff_preview(const QString& custom_blocks) const {
  QString preview = QStringLiteral(
      "--- Model Tree generated input\n"
      "+++ Expert merged input\n"
      "@@ Custom Blocks appended after managed input @@\n");
  for (const auto& line : custom_blocks.trimmed().split('\n')) {
    preview += "+ " + line + "\n";
  }
  return preview;
}

void MoosePanel::on_preview_expert_merge() {
  if (input_mode_ != QStringLiteral("expert")) {
    QMessageBox::information(
        this, "Expert Merge",
        "Switch Input Mode to Expert before editing Custom Blocks.");
    return;
  }
  custom_blocks_text_ =
      custom_blocks_editor_ ? custom_blocks_editor_->toPlainText() : QString();
  QString merged;
  QString error;
  if (!merge_expert_blocks(structured_input_, custom_blocks_text_, &merged,
                           &error)) {
    QMessageBox::warning(this, "Expert Merge Rejected", error);
    return;
  }

  QDialog dialog(this);
  dialog.setWindowTitle("Expert Merge Preview");
  dialog.resize(900, 680);
  auto* layout = new QVBoxLayout(&dialog);
  auto* tabs = new QTabWidget(&dialog);
  auto* diff = new QPlainTextEdit(expert_diff_preview(custom_blocks_text_));
  diff->setReadOnly(true);
  auto* merged_view = new QPlainTextEdit(merged);
  merged_view->setReadOnly(true);
  tabs->addTab(diff, "Diff");
  tabs->addTab(merged_view, "Merged Input");
  layout->addWidget(tabs, 1);
  auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  layout->addWidget(buttons);
  dialog.exec();
}

bool MoosePanel::materialize_project_input(const QString& project_path) {
  const auto paths = project_artifact_paths(project_path);
  const QString case_dir = paths.first;
  const QString target = paths.second;
  if (case_dir.isEmpty() || target.isEmpty()) {
    return false;
  }
  if (!QDir().mkpath(case_dir)) {
    append_log("Failed to create project case directory: " + case_dir);
    return false;
  }
  QSaveFile output(target);
  if (!output.open(QIODevice::WriteOnly) ||
      output.write(input_editor_->toPlainText().toUtf8()) < 0 ||
      !output.commit()) {
    append_log("Failed to write generated project input: " + target);
    return false;
  }

  project_path_ = project_path;
  input_path_->setText(target);
  workdir_path_->setText(case_dir);

  // 本地 --check-input 与直接运行都以 case_dir 为工作目录；将材料 CSV
  // 等相对引用的已登记来源同步到此处，保证编辑器、落盘 .i 与运行环境一致。
  bool staged_all = true;
  for (auto it = extra_file_sources_.constBegin();
       it != extra_file_sources_.constEnd(); ++it) {
    const QString source_path = QFileInfo(it.value()).absoluteFilePath();
    const QString dest_path = QDir(case_dir).absoluteFilePath(it.key());
    if (source_path == dest_path) {
      continue;
    }
    QFile source(source_path);
    if (!source.open(QIODevice::ReadOnly)) {
      append_log("Failed to stage input attachment: " + source_path);
      staged_all = false;
      continue;
    }
    QSaveFile dest(dest_path);
    if (!dest.open(QIODevice::WriteOnly) ||
        dest.write(source.readAll()) < 0 || !dest.commit()) {
      append_log("Failed to stage input attachment: " + dest_path);
      staged_all = false;
    }
  }

  append_log("Generated project input written: " + target);
  save_settings();
  return staged_all;
}

ApplicationProfile MoosePanel::snapshot_profile() const {
  ApplicationProfile profile;
  profile.id = application_profile_map_.value("id").toString();
  profile.display_name =
      application_profile_map_.value("display_name").toString();
  profile.version = application_profile_map_.value("version").toString();
  profile.status = application_profile_map_.value("status").toString();
  profile.status_note =
      application_profile_map_.value("status_note").toString();
  profile.solver_program =
      application_profile_map_.value("solver_program").toString();
  profile.solver_id = application_profile_map_.value("solver_id").toString();
  profile.mapping_version =
      application_profile_map_.value("mapping_version").toString();
  if (profile.mapping_version.isEmpty()) {
    // 兼容原始 profile JSON 形态：mapping_registry: {path, version}。
    profile.mapping_version = application_profile_map_.value("mapping_registry")
                                  .toMap()
                                  .value("version")
                                  .toString();
  }
  profile.check_command =
      application_profile_map_.value("check_command").toString();
  profile.support_level =
      application_profile_map_.value("support_level").toString();
  QVariantMap units = application_profile_map_.value("unit_contract").toMap();
  if (units.isEmpty()) {
    // 档案未内嵌单位合同时回落到项目级 unit_contract（决策 7）。
    units = unit_contract_map_;
  }
  for (auto it = units.begin(); it != units.end(); ++it) {
    if (it.value().typeId() == QMetaType::QString) {
      profile.unit_contract.insert(it.key(), it.value().toString());
    }
  }
  profile.valid = !profile.id.trimmed().isEmpty();
  return profile;
}

void MoosePanel::on_export_snapshot() {
  // 拒绝原因既写日志也在交互模式弹窗（巡览模式不弹窗，避免阻塞自动化）。
  const bool tour_mode = qEnvironmentVariableIsSet("GMP_SCREENSHOT_DIR");
  const auto reject = [this, tour_mode](const QString& reason) {
    append_log("Snapshot export rejected: " + reason);
    if (!tour_mode) {
      QMessageBox::warning(this, "Export Job Snapshot", reason);
    }
  };
  if (!workflow_ready_) {
    reject(QStringLiteral("Workflow preflight failed:\n- %1")
               .arg(workflow_blockers_.isEmpty()
                        ? QStringLiteral(
                              "Run Job > Validate Workflow for details.")
                        : workflow_blockers_.join(QStringLiteral("\n- "))));
    return;
  }
  // TASK-V02-031：数据闸门/引用归一化/版本目录分配/cfg 组装/导出调用
  // 已下沉到 SnapshotService；此处只做 UI 呈现与面板状态写回。
  const ApplicationProfile profile = snapshot_profile();
  const QString preflight =
      SnapshotService::preflight_error(profile, physical_group_manifest_);
  if (!preflight.isEmpty()) {
    reject(preflight);
    return;
  }

  QString input_text = input_editor_->toPlainText();
  QMap<QString, QString> file_sources;
  QMap<QString, QString> file_roles;
  const QString normalize_error = SnapshotService::normalize_refs(
      mesh_path_ ? mesh_path_->currentText() : QString(),
      extra_file_sources_, &input_text, &file_sources, &file_roles);
  if (!normalize_error.isEmpty()) {
    reject(normalize_error);
    return;
  }

  const QString start_dir = workdir_path_ && !workdir_path_->text().isEmpty()
                                ? workdir_path_->text()
                                : QDir::currentPath();
  const QString dest_parent = QFileDialog::getExistingDirectory(
      this, "Select snapshot export directory", start_dir);
  if (dest_parent.isEmpty()) {
    return;
  }

  SnapshotExportRequest request;
  request.dest_parent = dest_parent;
  request.input_text = input_text;
  request.input_path_text = input_path_ ? input_path_->text() : QString();
  request.mesh_path_text =
      mesh_path_ ? mesh_path_->currentText() : QString();
  request.current_template = current_template_;
  request.input_mode = input_mode_;
  request.project_path = project_path_;
  request.profile = profile;
  request.unit_contract = unit_contract_map_;
  request.file_sources = file_sources;
  request.file_roles = file_roles;
  request.physical_groups = physical_group_manifest_;
  request.generator_version = QStringLiteral("gmp-ise 2026.09");

  const SnapshotExportOutcome outcome =
      SnapshotService::export_snapshot(request);
  if (!outcome.ok) {
    append_log("Snapshot export failed: " + outcome.error);
    return;
  }
  const SnapshotExportResult& result = outcome.result;
  last_snapshot_dir_ = result.dir;
  append_log("Job snapshot (contract v2) exported to: " + result.dir);
  append_log("  case_id: " + outcome.dir_name + " input_mode: " + input_mode_);
  append_log("  profile: " + profile.id + " mapping: " +
             profile.mapping_version);
  append_log("  input: " + result.input_file +
             " sha256=" + result.input_sha256);
  for (const auto& name : result.mesh_files) {
    append_log("  mesh: " + name);
  }
  for (const auto& name : result.extra_files) {
    append_log("  extra: " + name);
  }
  const QString recommended =
      result.manifest.value("recommended_command").toString();
  if (!recommended.isEmpty()) {
    append_log("  recommended_command: " + recommended);
  }
  append_log("  manifest: " + result.manifest_path);
  if (current_template_.valid && current_template_.status == "prototype") {
    append_log("  NOTE: prototype template - snapshot marked accordingly.");
  }
}

void MoosePanel::on_submit_job() {
  if (!workflow_ready_) {
    const QString reason =
        QStringLiteral("Workflow preflight failed:\n- %1")
            .arg(workflow_blockers_.isEmpty()
                     ? QStringLiteral(
                           "Run Job > Validate Workflow for details.")
                     : workflow_blockers_.join(QStringLiteral("\n- ")));
    append_log("Remote submit rejected: " + reason);
    if (!qEnvironmentVariableIsSet("GMP_SCREENSHOT_DIR")) {
      QMessageBox::warning(this, "Submit Job", reason);
    }
    return;
  }
  QString dir = last_snapshot_dir_;
  QJsonObject manifest;
  QString snapshot_error;
  if (!read_snapshot_manifest(dir, &manifest, &snapshot_error)) {
    dir = latest_project_snapshot(project_path_);
  }
  if (!read_snapshot_manifest(dir, &manifest, &snapshot_error)) {
    const QString start_dir =
        project_path_.isEmpty()
            ? (workdir_path_ && !workdir_path_->text().isEmpty()
                   ? workdir_path_->text()
                   : QDir::currentPath())
            : QFileInfo(project_path_).absolutePath();
    dir = QFileDialog::getExistingDirectory(
        this, "Select exported case-* directory containing manifest.json",
        start_dir);
    if (dir.isEmpty()) {
      return;
    }
  }
  if (!read_snapshot_manifest(dir, &manifest, &snapshot_error)) {
    append_log("Remote submit rejected: " + snapshot_error);
    if (!qEnvironmentVariableIsSet("GMP_SCREENSHOT_DIR")) {
      QMessageBox::warning(this, "Submit Job", snapshot_error);
    }
    return;
  }
  QString normalized_input = input_editor_->toPlainText();
  QMap<QString, QString> file_sources;
  QMap<QString, QString> file_roles;
  const QString normalize_error = SnapshotService::normalize_refs(
      mesh_path_ ? mesh_path_->currentText() : QString(), extra_file_sources_,
      &normalized_input, &file_sources, &file_roles);
  if (!normalize_error.isEmpty() ||
      !SnapshotService::input_matches_snapshot(manifest, normalized_input)) {
    const QString reason = normalize_error.isEmpty()
                               ? QStringLiteral(
                                     "The selected Job Snapshot is stale. "
                                     "Export a new Job Snapshot from the "
                                     "current input before submitting.")
                               : normalize_error;
    append_log("Remote submit rejected: " + reason);
    if (!qEnvironmentVariableIsSet("GMP_SCREENSHOT_DIR")) {
      QMessageBox::warning(this, "Submit Job", reason);
    }
    return;
  }
  last_snapshot_dir_ = QDir::cleanPath(dir);
  const QString server = sim_server_->text().trimmed().isEmpty()
                             ? sim_server_->placeholderText()
                             : sim_server_->text().trimmed();
  const QString project = sim_project_->text().trimmed().isEmpty()
                              ? sim_project_->placeholderText()
                              : sim_project_->text().trimmed();
  sim_client_->set_base_url(server);
  sim_status_label_->setText(l10n::tr("submitting..."));
  append_log("Submitting snapshot via LIMS Facade: " + server);
  append_log("  snapshot: " + dir + " project: " + project);
  sim_client_->submit_snapshot(dir, project);
  save_settings();
}

void MoosePanel::on_refresh_job() {
  const QString server = sim_server_->text().trimmed().isEmpty()
                             ? sim_server_->placeholderText()
                             : sim_server_->text().trimmed();
  sim_client_->set_base_url(server);
  if (!last_job_id_.isEmpty()) {
    sim_client_->fetch_job(last_job_id_);
  }
  // 同时拉取任务摘要列表：历史会话提交的作业也能登记进作业列表，
  // 而不是只跟踪本次会话的最后一个 job_id。
  const QString project = sim_project_->text().trimmed().isEmpty()
                              ? sim_project_->placeholderText()
                              : sim_project_->text().trimmed();
  append_log("Refreshing remote job list from " + server +
             " (project: " + project + ")");
  sim_client_->fetch_jobs(project, 50);
}

namespace {
QString current_server_text(QLineEdit* field) {
  if (!field) {
    return QString();
  }
  return field->text().trimmed().isEmpty() ? field->placeholderText()
                                           : field->text().trimmed();
}
}  // namespace

void MoosePanel::refresh_job_execution(const QString& job_id) {
  if (job_id.isEmpty()) {
    return;
  }
  sim_client_->set_base_url(current_server_text(sim_server_));
  sim_client_->fetch_execution_status(job_id);
}

void MoosePanel::refresh_job_files(const QString& job_id) {
  if (job_id.isEmpty()) {
    return;
  }
  sim_client_->set_base_url(current_server_text(sim_server_));
  sim_client_->fetch_job_files(job_id);
}

void MoosePanel::request_job_log(const QString& job_id) {
  if (job_id.isEmpty()) {
    return;
  }
  sim_client_->set_base_url(current_server_text(sim_server_));
  log_job_id_ = job_id;
  append_log("Fetching remote job log: " + job_id);
  sim_client_->fetch_job_log(job_id, 400);
}

void MoosePanel::request_cancel_job(const QString& job_id) {
  if (job_id.isEmpty()) {
    return;
  }
  sim_client_->set_base_url(current_server_text(sim_server_));
  append_log("Requesting remote job cancel: " + job_id);
  gmp::log_operation("job", "Remote job cancel requested: " + job_id);
  sim_client_->cancel_job(job_id);
}

void MoosePanel::download_remote_file(const QString& job_id,
                                      const QString& file_path,
                                      const QString& dest_path) {
  if (job_id.isEmpty() || file_path.isEmpty() || dest_path.isEmpty()) {
    return;
  }
  sim_client_->set_base_url(current_server_text(sim_server_));
  download_job_id_ = job_id;
  append_log(QString("Downloading %1 from %2").arg(file_path, job_id));
  sim_client_->download_job_file(job_id, file_path, dest_path);
}

void MoosePanel::on_sim_submit_finished(bool ok, const QJsonObject& body,
                                        const QString& error) {
  if (!ok) {
    sim_status_label_->setText(l10n::tr("submit failed"));
    append_log("Job submit failed: " + error);
    return;
  }
  last_job_id_ = body.value("job_id").toString();
  const QString state = body.value("state").toString();
  sim_status_label_->setText(last_job_id_ + " : " + state);
  append_log("Job submitted: " + last_job_id_ + " state=" + state);
  gmp::log_operation("job", QString("Remote job submitted: %1 state=%2")
                                .arg(last_job_id_, state));
  // 登记到 Jobs 树/作业列表由主窗口统一处理。
  QVariantMap info;
  info.insert("event", "submitted");
  info.insert("job_id", last_job_id_);
  info.insert("state", state);
  info.insert("server", sim_server_ ? (sim_server_->text().trimmed().isEmpty()
                                           ? sim_server_->placeholderText()
                                           : sim_server_->text().trimmed())
                                    : QString());
  info.insert("project", sim_project_ ? (sim_project_->text().trimmed().isEmpty()
                                             ? sim_project_->placeholderText()
                                             : sim_project_->text().trimmed())
                                      : QString());
  info.insert("snapshot", last_snapshot_dir_);
  info.insert("submit_time",
              QDateTime::currentDateTime().toString(Qt::ISODate));
  emit remote_job_event(info);
}

void MoosePanel::on_sim_job_fetched(bool ok, const QJsonObject& body,
                                    const QString& error) {
  if (!ok) {
    append_log("Job status refresh failed: " + error);
    return;
  }
  const QString state = body.value("state").toString();
  QString text = last_job_id_ + " : " + state;
  QString progress_text;
  const QJsonObject progress = body.value("progress").toObject();
  if (!progress.isEmpty()) {
    QStringList parts;
    if (progress.value("percent").isDouble()) {
      parts << QString("percent=%1")
                   .arg(progress.value("percent").toDouble(), 0, 'f', 1);
    }
    const int step_cur = progress.value("step_current").toInt(-1);
    if (step_cur >= 0) {
      QString step = QString("step=%1").arg(step_cur);
      if (progress.value("step_total").isDouble()) {
        step += QString("/%1").arg(progress.value("step_total").toInt());
      }
      parts << step;
    }
    if (progress.value("time_current").isDouble()) {
      QString time =
          QString("time=%1").arg(progress.value("time_current").toDouble());
      if (progress.value("time_total").isDouble()) {
        time += QString("/%1").arg(progress.value("time_total").toDouble());
      }
      parts << time;
    }
    if (!parts.isEmpty()) {
      progress_text = parts.join(", ");
      text += "  (" + progress_text + ")";
    }
  }
  sim_status_label_->setText(text);
  append_log("Job status: " + text);
  gmp::log_operation("job", "Remote job status: " + text);
  QVariantMap info;
  info.insert("event", "status");
  info.insert("job_id", last_job_id_);
  info.insert("state", state);
  info.insert("progress", progress_text);
  emit remote_job_event(info);
  if (state == "failed") {
    const QJsonObject failure = body.value("failure").toObject();
    append_log("  failure: " + failure.value("code").toString() + " - " +
               failure.value("message").toString());
  }
}

void MoosePanel::on_open_artifacts() {
  const QString server = sim_server_->text().trimmed().isEmpty()
                             ? sim_server_->placeholderText()
                             : sim_server_->text().trimmed();
  ArtifactDialog dialog(server, this);
  connect(&dialog, &ArtifactDialog::exodus_artifact_ready, this,
          [this](const QString& path) {
            append_log("Remote artifact ready: " + path);
            maybe_emit_exodus(path);
          });
  dialog.exec();
}

void MoosePanel::on_insert_mesh_block() {
  const QString path =
      mesh_path_->currentText().isEmpty() ? "path/to/mesh.msh"
                                         : mesh_path_->currentText();
  const QString updated = inject_mesh_block(input_editor_->toPlainText(), path);
  if (!updated.isEmpty()) {
    input_editor_->setPlainText(updated);
    append_log("Mesh block inserted/updated.");
  }
  save_settings();
}

void MoosePanel::on_insert_bcs_block() {
  if (boundary_names_.isEmpty()) {
    append_log("No boundary groups available.");
    return;
  }
  const QString updated =
      inject_bcs_block(input_editor_->toPlainText(), boundary_names_, true);
  if (!updated.isEmpty()) {
    input_editor_->setPlainText(updated);
    append_log("BCs block inserted/updated.");
  }
}

void MoosePanel::run_task(bool check_only) {
  if (external_busy_) {
    append_log("Job commands are unavailable while mesh generation is running.");
    return;
  }
  if (runner_) {
    append_log("A run is already active.");
    return;
  }

  if (exec_path_->currentText().isEmpty()) {
    append_log("Executable is empty.");
    return;
  }

  const QString input_path = input_path_->text();
  if (input_path.isEmpty()) {
    append_log("Input file path is empty.");
    return;
  }

  if (!QFileInfo::exists(input_path)) {
    on_write_input();
  }

  RunSpec spec;
  const QString exec_path = exec_path_->currentText();
  const QStringList extra = QProcess::splitCommand(extra_args_->text());
  if (use_mpi_->isChecked()) {
    spec.program = "mpiexec";
    spec.args << "-n" << QString::number(mpi_ranks_->value())
              << exec_path << "-i" << input_path;
  } else {
    spec.program = exec_path;
    spec.args << "-i" << input_path;
  }
  spec.args.append(extra);
  if (check_only) {
    spec.args << "--check-input";
  }
  spec.working_dir = workdir_path_->text();

  const RunnerKind kind = RunnerKindFromIndex(runner_kind_->currentIndex());
  runner_ = CreateRunner(kind);
  if (!runner_) {
    append_log("Failed to create runner.");
    return;
  }

  QVariantMap start_info;
  start_info.insert("exec", exec_path);
  start_info.insert("input", input_path);
  start_info.insert("workdir", spec.working_dir);
  start_info.insert("mesh", mesh_path_ ? mesh_path_->currentText() : QString());
  start_info.insert("use_mpi", use_mpi_->isChecked());
  start_info.insert("mpi_ranks", mpi_ranks_->value());
  start_info.insert("check_only", check_only);
  start_info.insert("launcher", spec.program);
  start_info.insert("args", spec.args.join(" "));
  // 在启动进程前立即进入运行态，封住 Runner::started 到达前的重复点击窗口。
  set_running(true);
  emit job_started(start_info);

  connect(runner_.get(), &Runner::std_out, this, &MoosePanel::handle_output);
  connect(runner_.get(), &Runner::std_err, this, &MoosePanel::handle_output);
  connect(runner_.get(), &Runner::started, this, [this, check_only]() {
    append_log(check_only ? "Input check started." : "Run started.");
    set_running(true);
  });
  connect(runner_.get(), &Runner::finished, this,
          [this](int code, QProcess::ExitStatus status) {
            flush_output();
            append_log(QString("Run finished. exit=%1 status=%2")
                           .arg(code)
                           .arg(status == QProcess::NormalExit ? "Normal" : "Crash"));
            runner_.reset();
            set_running(false);

            const QString workdir = workdir_path_->text().isEmpty()
                                        ? QDir::currentPath()
                                        : workdir_path_->text();
            const QString input_dir = QFileInfo(input_path_->text()).absolutePath();
            QStringList dirs;
            if (!workdir.isEmpty()) {
              dirs << workdir;
            }
            if (!input_dir.isEmpty() && input_dir != workdir) {
              dirs << input_dir;
            }
            const QStringList history = collect_exodus_files(dirs);
            const QString exodus = pick_latest_exodus(history);
            if (!history.isEmpty()) {
              emit exodus_history(history);
            }
            if (!exodus.isEmpty()) {
              maybe_emit_exodus(exodus);
            }

            QVariantMap finish_info;
            finish_info.insert("exit_code", code);
            finish_info.insert("status",
                               status == QProcess::NormalExit ? "Normal"
                                                              : "Crash");
            finish_info.insert("exodus", exodus);
            finish_info.insert("history", history);
            emit job_finished(finish_info);
          });

  append_log("Launching: " + spec.program + " " + spec.args.join(" "));
  runner_->start(spec);
  update_exec_history(exec_path);
  save_settings();
}

QString MoosePanel::upsert_block(const QString& input,
                                 const QString& block_name,
                                 const QString& block_text) const {
  const QString trimmed = block_text.trimmed();
  QString out = input;
  // 顶层 MOOSE 块及其闭合行都必须一起替换。旧实现只匹配到根级
  // `[]` 之前，导致每次同步都会遗留一个孤立的 `[]`。
  const QRegularExpression open_re(
      QString(R"((?m)^\[%1\][ \t]*\r?$)")
          .arg(QRegularExpression::escape(block_name)));
  const QRegularExpression close_re(R"((?m)^\[\][ \t]*\r?$)");
  const auto open = open_re.match(out);
  const auto close = open.hasMatch()
                         ? close_re.match(out, open.capturedEnd())
                         : QRegularExpressionMatch();
  if (open.hasMatch() && close.hasMatch()) {
    int replace_end = close.capturedEnd();
    if (replace_end < out.size() && out.at(replace_end) == '\n') {
      ++replace_end;
    }
    // 顺手清理由旧替换逻辑已经产生、且紧邻当前根闭合行的孤立 `[]`。
    while (replace_end < out.size()) {
      const auto extra = close_re.match(
          out, replace_end, QRegularExpression::NormalMatch,
          QRegularExpression::AnchorAtOffsetMatchOption);
      if (!extra.hasMatch()) {
        break;
      }
      replace_end = extra.capturedEnd();
      if (replace_end < out.size() && out.at(replace_end) == '\n') {
        ++replace_end;
      }
    }
    out.replace(open.capturedStart(), replace_end - open.capturedStart(),
                trimmed.isEmpty() ? QString() : trimmed + "\n");
  } else {
    // 模型树中没有该类对象时，空块意味着删除既有受管块；若输入中本来
    // 就没有该块，则无需改动。
    if (trimmed.isEmpty()) {
      return input;
    }
    out = out.trimmed();
    if (!out.isEmpty()) {
      out += "\n\n";
    }
    out += trimmed;
    out += "\n";
  }
  // 删除块可能把其前后空行拼成三行以上，统一保持块间一个空行。
  out.replace(QRegularExpression("\\n{3,}"), "\n\n");
  if (!out.trimmed().isEmpty()) {
    out = out.trimmed() + "\n";
  }
  return out;
}

QString MoosePanel::resolve_exodus_path(const QString& token) const {
  QFileInfo fi(token);
  if (fi.isAbsolute() && fi.exists()) {
    return fi.absoluteFilePath();
  }
  const QString workdir = workdir_path_->text().isEmpty()
                              ? QDir::currentPath()
                              : workdir_path_->text();
  QFileInfo rel(QDir(workdir), token);
  if (rel.exists()) {
    return rel.absoluteFilePath();
  }
  return QString();
}

void MoosePanel::maybe_emit_exodus(const QString& path) {
  if (path.isEmpty()) {
    return;
  }
  if (path == last_exodus_) {
    return;
  }
  last_exodus_ = path;
  emit exodus_ready(path);
}

QString MoosePanel::template_generated_mesh() const {
  return R"([Mesh]
  type = GeneratedMesh
  dim = 2
  nx = 20
  ny = 20
[]

[Variables]
  [./u]
    family = LAGRANGE
    order = FIRST
  [../]
  [./v]
    family = LAGRANGE
    order = FIRST
  [../]
[]

[Functions]
  [./ic_u]
    type = ParsedFunction
    expression = 'sin(3.14159*x)*sin(3.14159*y)'
  [../]
  [./ic_v]
    type = ParsedFunction
    expression = '0.2*cos(3.14159*x)*cos(3.14159*y)'
  [../]
  [./source_u]
    type = ParsedFunction
    expression = 'exp(-t)*sin(3.14159*x)*sin(3.14159*y)'
  [../]
  [./source_v]
    type = ParsedFunction
    expression = '0.1*exp(-0.5*t)*cos(3.14159*x)'
  [../]
  [./bc_left]
    type = ParsedFunction
    expression = '1.0+0.1*sin(6.28318*t)'
  [../]
  [./bc_right]
    type = ParsedFunction
    expression = '0.0'
  [../]
[]

[ICs]
  [./u_ic]
    type = FunctionIC
    variable = u
    function = ic_u
  [../]
  [./v_ic]
    type = FunctionIC
    variable = v
    function = ic_v
  [../]
[]

[Kernels]
  [./u_dt]
    type = TimeDerivative
    variable = u
  [../]
  [./u_diff]
    type = MatDiffusion
    variable = u
    diffusivity = diff_u
  [../]
  [./u_src]
    type = BodyForce
    variable = u
    function = source_u
  [../]
  [./v_dt]
    type = TimeDerivative
    variable = v
  [../]
  [./v_diff]
    type = MatDiffusion
    variable = v
    diffusivity = diff_v
  [../]
  [./v_src]
    type = BodyForce
    variable = v
    function = source_v
  [../]
[]

[Materials]
  [./diffusion]
    type = GenericConstantMaterial
    prop_names = 'diff_u diff_v'
    prop_values = '1.0 0.25'
  [../]
[]

[BCs]
  [./u_left]
    type = FunctionDirichletBC
    variable = u
    boundary = left
    function = bc_left
  [../]
  [./u_right]
    type = FunctionDirichletBC
    variable = u
    boundary = right
    function = bc_right
  [../]
  [./v_left]
    type = DirichletBC
    variable = v
    boundary = left
    value = 0
  [../]
  [./v_right]
    type = DirichletBC
    variable = v
    boundary = right
    value = 0
  [../]
[]

[Postprocessors]
  [./u_avg]
    type = ElementAverageValue
    variable = u
  [../]
  [./v_avg]
    type = ElementAverageValue
    variable = v
  [../]
[]

[Executioner]
  type = Transient
  solve_type = NEWTON
  scheme = 'bdf2'
  dt = 0.01
  end_time = 0.2
[]

[Outputs]
  exodus = true
  csv = true
[]
)";
}

QString MoosePanel::template_heat_generated_mesh() const {
  return R"([Mesh]
  type = GeneratedMesh
  dim = 2
  nx = 30
  ny = 30
  xmin = 0
  xmax = 1
  ymin = 0
  ymax = 1
[]

[Variables]
  [./T]
    initial_condition = 300
  [../]
[]

[Kernels]
  [./T_dt]
    type = TimeDerivative
    variable = T
  [../]
  [./T_cond]
    type = HeatConduction
    variable = T
  [../]
[]

[Materials]
  [./k_T]
    type = ParsedMaterial
    property_name = thermal_conductivity
    coupled_variables = T
    expression = '1 + 0.01*T'
  [../]
[]

[BCs]
  [./temp_left]
    type = DirichletBC
    variable = T
    boundary = left
    value = 500
  [../]
  [./temp_right]
    type = DirichletBC
    variable = T
    boundary = right
    value = 300
  [../]
[]

[Executioner]
  type = Transient
  solve_type = NEWTON
  scheme = 'bdf2'
  dt = 0.02
  end_time = 0.5
[]

[Outputs]
  exodus = true
  csv = true
[]
)";
}

QString MoosePanel::template_file_mesh(const QString& mesh_path) const {
  return QString(R"([Mesh]
  type = FileMesh
  file = %1
[]

[Variables]
  [./u]
    family = LAGRANGE
    order = FIRST
  [../]
  [./v]
    family = LAGRANGE
    order = FIRST
  [../]
[]

[Functions]
  [./ic_u]
    type = ParsedFunction
    expression = 'sin(3.14159*x)*sin(3.14159*y)'
  [../]
  [./ic_v]
    type = ParsedFunction
    expression = '0.2*cos(3.14159*x)*cos(3.14159*y)'
  [../]
  [./source_u]
    type = ParsedFunction
    expression = 'exp(-t)*sin(3.14159*x)*sin(3.14159*y)'
  [../]
  [./source_v]
    type = ParsedFunction
    expression = '0.1*exp(-0.5*t)*cos(3.14159*x)'
  [../]
  [./bc_left]
    type = ParsedFunction
    expression = '1.0+0.1*sin(6.28318*t)'
  [../]
  [./bc_right]
    type = ParsedFunction
    expression = '0.0'
  [../]
[]

[ICs]
  [./u_ic]
    type = FunctionIC
    variable = u
    function = ic_u
  [../]
  [./v_ic]
    type = FunctionIC
    variable = v
    function = ic_v
  [../]
[]

[Kernels]
  [./u_dt]
    type = TimeDerivative
    variable = u
  [../]
  [./u_diff]
    type = MatDiffusion
    variable = u
    diffusivity = diff_u
  [../]
  [./u_src]
    type = BodyForce
    variable = u
    function = source_u
  [../]
  [./v_dt]
    type = TimeDerivative
    variable = v
  [../]
  [./v_diff]
    type = MatDiffusion
    variable = v
    diffusivity = diff_v
  [../]
  [./v_src]
    type = BodyForce
    variable = v
    function = source_v
  [../]
[]

[Materials]
  [./diffusion]
    type = GenericConstantMaterial
    prop_names = 'diff_u diff_v'
    prop_values = '1.0 0.25'
  [../]
[]

[BCs]
  [./u_left]
    type = FunctionDirichletBC
    variable = u
    boundary = left
    function = bc_left
  [../]
  [./u_right]
    type = FunctionDirichletBC
    variable = u
    boundary = right
    function = bc_right
  [../]
  [./v_left]
    type = DirichletBC
    variable = v
    boundary = left
    value = 0
  [../]
  [./v_right]
    type = DirichletBC
    variable = v
    boundary = right
    value = 0
  [../]
[]

[Postprocessors]
  [./u_avg]
    type = ElementAverageValue
    variable = u
  [../]
  [./v_avg]
    type = ElementAverageValue
    variable = v
  [../]
[]

[Executioner]
  type = Transient
  solve_type = NEWTON
  scheme = 'bdf2'
  dt = 0.01
  end_time = 0.2
[]

[Outputs]
  exodus = true
  csv = true
[]
)").arg(mesh_path);
}

QString MoosePanel::template_tm_generated_mesh() const {
  return R"([Mesh]
  type = GeneratedMesh
  dim = 2
  nx = 30
  ny = 30
  xmin = 0
  xmax = 1
  ymin = 0
  ymax = 1
[]

[Variables]
  [./T]
    initial_condition = 300
  [../]
  [./disp_x]
  [../]
  [./disp_y]
  [../]
[]

[AuxVariables]
  [./sigma_xx]
    order = CONSTANT
    family = MONOMIAL
  [../]
  [./sigma_yy]
    order = CONSTANT
    family = MONOMIAL
  [../]
  [./sigma_xy]
    order = CONSTANT
    family = MONOMIAL
  [../]
[]

[Kernels]
  active = 'TensorMechanics htcond Q_function'
  [./htcond]
    type = HeatConduction
    variable = T
  [../]
  [./TensorMechanics]
    displacements = 'disp_x disp_y'
  [../]
  [./Q_function]
    type = BodyForce
    variable = T
    value = 1
    function = 50.0*exp(-t)*sin(3.14159*x)*sin(3.14159*y)
  [../]
[]

[AuxKernels]
  [./sigma_xx]
    type = RankTwoAux
    variable = sigma_xx
    rank_two_tensor = stress
    index_i = 0
    index_j = 0
  [../]
  [./sigma_yy]
    type = RankTwoAux
    variable = sigma_yy
    rank_two_tensor = stress
    index_i = 1
    index_j = 1
  [../]
  [./sigma_xy]
    type = RankTwoAux
    variable = sigma_xy
    rank_two_tensor = stress
    index_i = 0
    index_j = 1
  [../]
[]

[BCs]
  [./temp_left]
    type = DirichletBC
    variable = T
    boundary = left
    value = 400
  [../]
  [./temp_right]
    type = DirichletBC
    variable = T
    boundary = right
    value = 300
  [../]
  [./fix_x]
    type = DirichletBC
    variable = disp_x
    boundary = left
    value = 0
  [../]
  [./fix_y]
    type = DirichletBC
    variable = disp_y
    boundary = bottom
    value = 0
  [../]
[]

[Materials]
  [./thcond]
    type = GenericConstantMaterial
    prop_names = 'thermal_conductivity'
    prop_values = '1.0'
  [../]
  [./elastic]
    type = ComputeElasticityTensor
    fill_method = symmetric_isotropic
    C_ijkl = '2.1e5 0.8e5'
  [../]
  [./strain]
    type = ComputeSmallStrain
    displacements = 'disp_x disp_y'
    eigenstrain_names = eigenstrain
  [../]
  [./stress]
    type = ComputeLinearElasticStress
  [../]
  [./thermal_strain]
    type = ComputeThermalExpansionEigenstrain
    thermal_expansion_coeff = 1e-5
    temperature = T
    stress_free_temperature = 300
    eigenstrain_name = eigenstrain
  [../]
[]

[Executioner]
  type = Transient
  scheme = bdf2
  dt = 0.05
  end_time = 0.5
  solve_type = PJFNK
  nl_max_its = 10
  l_max_its = 30
  nl_abs_tol = 1e-8
  l_tol = 1e-4
[]

[Outputs]
  exodus = true
  csv = true
[]
)";
}

QString MoosePanel::template_tm_file_mesh(const QString& mesh_path) const {
  return QString(R"([Mesh]
  type = FileMesh
  file = %1
[]

[Variables]
  [./T]
    initial_condition = 300
  [../]
  [./disp_x]
  [../]
  [./disp_y]
  [../]
[]

[AuxVariables]
  [./sigma_xx]
    order = CONSTANT
    family = MONOMIAL
  [../]
  [./sigma_yy]
    order = CONSTANT
    family = MONOMIAL
  [../]
  [./sigma_xy]
    order = CONSTANT
    family = MONOMIAL
  [../]
[]

[Kernels]
  active = 'TensorMechanics htcond Q_function'
  [./htcond]
    type = HeatConduction
    variable = T
  [../]
  [./TensorMechanics]
    displacements = 'disp_x disp_y'
  [../]
  [./Q_function]
    type = BodyForce
    variable = T
    value = 1
    function = 50.0*exp(-t)*sin(3.14159*x)*sin(3.14159*y)
  [../]
[]

[AuxKernels]
  [./sigma_xx]
    type = RankTwoAux
    variable = sigma_xx
    rank_two_tensor = stress
    index_i = 0
    index_j = 0
  [../]
  [./sigma_yy]
    type = RankTwoAux
    variable = sigma_yy
    rank_two_tensor = stress
    index_i = 1
    index_j = 1
  [../]
  [./sigma_xy]
    type = RankTwoAux
    variable = sigma_xy
    rank_two_tensor = stress
    index_i = 0
    index_j = 1
  [../]
[]

[BCs]
  [./temp_left]
    type = DirichletBC
    variable = T
    boundary = left
    value = 400
  [../]
  [./temp_right]
    type = DirichletBC
    variable = T
    boundary = right
    value = 300
  [../]
  [./fix_x]
    type = DirichletBC
    variable = disp_x
    boundary = left
    value = 0
  [../]
  [./fix_y]
    type = DirichletBC
    variable = disp_y
    boundary = bottom
    value = 0
  [../]
[]

[Materials]
  [./thcond]
    type = GenericConstantMaterial
    prop_names = 'thermal_conductivity'
    prop_values = '1.0'
  [../]
  [./elastic]
    type = ComputeElasticityTensor
    fill_method = symmetric_isotropic
    C_ijkl = '2.1e5 0.8e5'
  [../]
  [./strain]
    type = ComputeSmallStrain
    displacements = 'disp_x disp_y'
    eigenstrain_names = eigenstrain
  [../]
  [./stress]
    type = ComputeLinearElasticStress
  [../]
  [./thermal_strain]
    type = ComputeThermalExpansionEigenstrain
    thermal_expansion_coeff = 1e-5
    temperature = T
    stress_free_temperature = 300
    eigenstrain_name = eigenstrain
  [../]
[]

[Executioner]
  type = Transient
  scheme = bdf2
  dt = 0.05
  end_time = 0.5
  solve_type = PJFNK
  nl_max_its = 10
  l_max_its = 30
  nl_abs_tol = 1e-8
  l_tol = 1e-4
[]

[Outputs]
  exodus = true
  csv = true
[]
)").arg(mesh_path);
}

QString MoosePanel::inject_mesh_block(const QString& input,
                                      const QString& mesh_path,
                                      const QString& patch_update_strategy) const {
  const QString block = patch_update_strategy.isEmpty() ? QStringList({
      "[Mesh/file]",
      "  type = FileMeshGenerator",
      QString("  file = %1").arg(mesh_path),
      "[]",
  }).join('\n') : QString("[Mesh]\n  patch_update_strategy = %1\n  [file]\n"
                         "    type = FileMeshGenerator\n    file = %2\n  []\n[]")
                     .arg(patch_update_strategy,
                          MooseInputGenerator::quote_moose_value_if_needed(mesh_path));

  // 旧式顶层 [Mesh] 块（含 FileMesh/GeneratedMesh 及其子块）整体升级替换，
  // 不并存两个网格定义。
  QStringList lines = input.split('\n');
  int start = -1;
  int end = -1;
  for (int i = 0; i < lines.size(); ++i) {
    if (lines[i].trimmed() == "[Mesh]") {
      start = i;
      for (int j = i + 1; j < lines.size(); ++j) {
        // 只接受列 0 的结束符。旧式 [Mesh] 可能包含缩进子块，若用
        // trimmed() 判断会误把内层 "  []" 当成整个 [Mesh] 的结尾，
        // 替换后遗留第二个顶层 []。
        if (lines[j].trimmed() == "[]" &&
            !lines[j].startsWith(' ') && !lines[j].startsWith('\t')) {
          end = j;
          break;
        }
      }
      break;
    }
  }

  if (start >= 0 && end >= start) {
    lines.erase(lines.begin() + start, lines.begin() + end + 1);
    lines.insert(start, block);
    return lines.join('\n');
  }

  // 已有 [Mesh/...] 子块（无顶层包装）时按 upsert 语义整体替换。
  // 同时兼容并清理由旧缺陷生成、紧跟在 Mesh 子块后的孤立第二个 []。
  start = -1;
  end = -1;
  for (int i = 0; i < lines.size(); ++i) {
    if (!lines[i].startsWith(' ') && !lines[i].startsWith('\t') &&
        lines[i].trimmed().startsWith("[Mesh/")) {
      start = i;
      for (int j = i + 1; j < lines.size(); ++j) {
        if (lines[j].trimmed() == "[]" &&
            !lines[j].startsWith(' ') && !lines[j].startsWith('\t')) {
          end = j;
          break;
        }
      }
      break;
    }
  }
  if (start >= 0 && end >= start) {
    if (end + 1 < lines.size() && lines[end + 1].trimmed() == "[]" &&
        !lines[end + 1].startsWith(' ') &&
        !lines[end + 1].startsWith('\t')) {
      ++end;
    }
    lines.erase(lines.begin() + start, lines.begin() + end + 1);
    lines.insert(start, block);
    return lines.join('\n');
  }

  // Prepend if not found.
  return block + "\n\n" + input;
}

QString MoosePanel::inject_bcs_block(const QString& input,
                                     const QStringList& names,
                                     bool force) const {
  if (names.isEmpty()) {
    return QString();
  }

  const QStringList sanitized = sanitize_names(names);
  QStringList bcs_lines;
  bcs_lines << "[BCs]";
  for (int i = 0; i < names.size(); ++i) {
    const QString name = names.at(i);
    const QString safe = sanitized.at(i);
    bcs_lines << QString("  [./%1]").arg(safe);
    bcs_lines << "    type = DirichletBC";
    bcs_lines << "    variable = u";
    bcs_lines << QString("    boundary = %1").arg(name);
    bcs_lines << "    value = 0";
    bcs_lines << "  [../]";
  }
  bcs_lines << "[]";
  const QString block = bcs_lines.join('\n');

  QStringList lines = input.split('\n');
  int start = -1;
  int end = -1;
  for (int i = 0; i < lines.size(); ++i) {
    if (lines[i].trimmed() == "[BCs]") {
      start = i;
      for (int j = i + 1; j < lines.size(); ++j) {
        if (lines[j].trimmed() == "[]") {
          end = j;
          break;
        }
      }
      break;
    }
  }

  if (start >= 0 && end >= start) {
    if (!force) {
      const QString existing =
          lines.mid(start, end - start + 1).join("\n");
      if (!existing.contains("boundary = left") &&
          !existing.contains("boundary = right") &&
          !existing.contains("boundary = boundary")) {
        return QString();
      }
    }
    lines.erase(lines.begin() + start, lines.begin() + end + 1);
    lines.insert(start, block);
    return lines.join('\n');
  }

  return input + "\n\n" + block;
}

QStringList MoosePanel::sanitize_names(const QStringList& names) const {
  QStringList out;
  for (const auto& n : names) {
    QString s = n;
    for (int i = 0; i < s.size(); ++i) {
      const QChar c = s.at(i);
      if (!c.isLetterOrNumber() && c != '_') {
        s[i] = '_';
      }
    }
    if (s.isEmpty()) {
      s = "bc";
    }
    out << s;
  }
  return out;
}

void MoosePanel::load_settings() {
  QSettings settings("gmp-ise", "gmp_ise");
  const QStringList history =
      settings.value("moose/exec_history").toStringList();
  const QString last = settings.value("moose/exec_last").toString();
  exec_path_->clear();
  exec_path_->addItems(history);
  if (!last.isEmpty()) {
    exec_path_->setCurrentText(last);
  } else if (!history.isEmpty()) {
    exec_path_->setCurrentText(history.front());
  }
  use_mpi_->setChecked(
      settings.value("moose/use_mpi", use_mpi_->isChecked()).toBool());
  mpi_ranks_->setValue(
      settings.value("moose/mpi_ranks", mpi_ranks_->value()).toInt());
  runner_kind_->setCurrentIndex(
      settings.value("moose/runner_kind", runner_kind_->currentIndex()).toInt());
  extra_args_->setText(
      settings.value("moose/extra_args", extra_args_->text()).toString());
  const QString env_sim_server =
      QString::fromLocal8Bit(qgetenv("GMP_LIMS_BASE_URL")).trimmed();
  sim_server_->setText(
      env_sim_server.isEmpty()
          ? settings.value("moose/sim_server", sim_server_->text()).toString()
          : env_sim_server);
  sim_project_->setText(
      settings.value("moose/sim_project", sim_project_->text()).toString());
  // 输入/工作目录、网格、模板与专家扩展都属于项目合同，
  // 不得通过全局 QSettings 泄漏到新建或下一个项目。删除历史键
  // 同时完成旧版本迁移。
  settings.remove("moose/input_path");
  settings.remove("moose/workdir");
  settings.remove("moose/mesh_path");
  settings.remove("moose/template_kind");
  settings.remove("moose/custom_blocks");
  settings.remove("moose/input_mode");
  settings.remove("moose/last_snapshot_dir");
  custom_blocks_text_.clear();
  if (custom_blocks_editor_) {
    const QSignalBlocker blocker(custom_blocks_editor_);
    custom_blocks_editor_->setPlainText(custom_blocks_text_);
  }
  set_input_mode(QStringLiteral("structured"));

  if (exec_path_->currentText().trimmed().isEmpty()) {
    const QString detected = auto_detect_exec();
    if (!detected.isEmpty()) {
      update_exec_history(detected);
    }
  }
}

void MoosePanel::save_settings() const {
  QSettings settings("gmp-ise", "gmp_ise");
  settings.setValue("moose/exec_last", exec_path_->currentText());
  settings.setValue("moose/use_mpi", use_mpi_->isChecked());
  settings.setValue("moose/mpi_ranks", mpi_ranks_->value());
  settings.setValue("moose/runner_kind", runner_kind_->currentIndex());
  settings.setValue("moose/extra_args", extra_args_->text());
  settings.setValue("moose/sim_server", sim_server_->text());
  settings.setValue("moose/sim_project", sim_project_->text());
  // 项目专属字段只通过 moose_settings() 写入项目 YAML。
  settings.remove("moose/input_path");
  settings.remove("moose/workdir");
  settings.remove("moose/mesh_path");
  settings.remove("moose/template_kind");
  settings.remove("moose/input_mode");
  settings.remove("moose/custom_blocks");
  settings.remove("moose/last_snapshot_dir");
  QStringList history;
  for (int i = 0; i < exec_path_->count(); ++i) {
    history << exec_path_->itemText(i);
  }
  settings.setValue("moose/exec_history", history);
}

void MoosePanel::update_exec_history(const QString& path) {
  if (path.isEmpty()) {
    return;
  }
  const int existing = exec_path_->findText(path);
  if (existing >= 0) {
    exec_path_->removeItem(existing);
  }
  exec_path_->insertItem(0, path);
  exec_path_->setCurrentText(path);
  save_settings();
}

QString MoosePanel::auto_detect_exec() const {
  const QByteArray env = qgetenv("GMP_MOOSE_EXEC");
  if (!env.isEmpty()) {
    const QString path = QString::fromLocal8Bit(env);
    if (is_executable_file(path)) {
      return QDir(path).absolutePath();
    }
  }

  QString found = QStandardPaths::findExecutable("moose_test-opt");
  if (is_executable_file(found)) {
    return found;
  }
  found = QStandardPaths::findExecutable("moose_test-dbg");
  if (is_executable_file(found)) {
    return found;
  }

  found = find_exec_in_parents("external/moose/test/moose_test-opt", 6);
  if (is_executable_file(found)) {
    return found;
  }
  found = find_exec_in_parents("external/moose/test/moose_test-dbg", 6);
  if (is_executable_file(found)) {
    return found;
  }

  return QString();
}

QString MoosePanel::find_exec_in_parents(const QString& relative,
                                         int max_levels) const {
  QDir dir(QDir::currentPath());
  for (int i = 0; i <= max_levels; ++i) {
    const QString candidate = dir.filePath(relative);
    if (is_executable_file(candidate)) {
      return candidate;
    }
    if (!dir.cdUp()) {
      break;
    }
  }
  return QString();
}

QStringList MoosePanel::read_boundary_groups_from_mesh(const QString& mesh_path) const {
  QStringList names;
  const QString suffix = QFileInfo(mesh_path).suffix().toLower();
  if (suffix == "msh") {
    return parse_msh_physical_groups(mesh_path);
  }
  // Exodus metadata is extracted by ResultViewport during import. Opening an
  // Exodus file through Gmsh can throw while its global project lock is held,
  // leaving every later geometry/mesh operation stuck in the busy state.
  if (suffix == "e" || suffix == "exo" || suffix == "exodus") {
    return names;
  }
#ifndef GMP_ENABLE_GMSH_GUI
  return parse_msh_physical_groups(mesh_path);
#else
  try {
    if (!gmsh::isInitialized()) {
      gmsh::initialize();
    }
    gmsh::clear();
    gmsh::open(mesh_path.toStdString());
    std::vector<std::pair<int, int>> phys_groups;
    gmsh::model::getPhysicalGroups(phys_groups);
    int max_dim = 0;
    {
      std::vector<std::pair<int, int>> ents;
      gmsh::model::getEntities(ents);
      for (const auto& e : ents) {
        if (e.first > max_dim) {
          max_dim = e.first;
        }
      }
    }
    const int boundary_dim = std::max(0, max_dim - 1);
    for (const auto& p : phys_groups) {
      if (p.first != boundary_dim) {
        continue;
      }
      std::string name;
      gmsh::model::getPhysicalName(p.first, p.second, name);
      if (name.empty()) {
        name = "boundary_" + std::to_string(p.second);
      }
      names << QString::fromStdString(name);
    }
  } catch (const std::exception& ex) {
    Q_UNUSED(ex);
    return parse_msh_physical_groups(mesh_path);
  }
  return names;
#endif
}

QStringList MoosePanel::parse_msh_physical_groups(const QString& mesh_path) const {
  QStringList names;
  QFile file(mesh_path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return names;
  }

  QMap<int, QStringList> names_by_dim;
  int max_dim = 0;
  bool in_section = false;
  while (!file.atEnd()) {
    const QByteArray raw = file.readLine();
    const QString line = QString::fromUtf8(raw).trimmed();
    if (line == "$PhysicalNames") {
      in_section = true;
      // Next line is count; ignore.
      file.readLine();
      continue;
    }
    if (in_section) {
      if (line == "$EndPhysicalNames") {
        break;
      }
      // Format: <dim> <tag> "<name>"
      const QRegularExpression re(
          R"m(^\s*(\d+)\s+(\d+)\s+"(.*)"\s*$)m");
      const QRegularExpressionMatch m = re.match(line);
      if (m.hasMatch()) {
        const int dim = m.captured(1).toInt();
        const QString name = m.captured(3);
        if (dim > max_dim) {
          max_dim = dim;
        }
        if (!name.isEmpty()) {
          names_by_dim[dim] << name;
        }
      }
    }
  }

  const int boundary_dim = std::max(0, max_dim - 1);
  names = names_by_dim.value(boundary_dim);
  return names;
}

QString MoosePanel::find_latest_exodus(const QString& dir_path) const {
  QDir dir(dir_path);
  if (!dir.exists()) {
    return QString();
  }
  const QFileInfoList files =
      dir.entryInfoList(QStringList() << "*.e", QDir::Files, QDir::Time);
  if (files.isEmpty()) {
    return QString();
  }
  return files.first().absoluteFilePath();
}

QStringList MoosePanel::list_exodus_files(const QString& dir_path) const {
  QStringList list;
  QDir dir(dir_path);
  if (!dir.exists()) {
    return list;
  }
  const QFileInfoList files =
      dir.entryInfoList(QStringList() << "*.e" << "*.e-s*",
                        QDir::Files, QDir::Time);
  for (const auto& f : files) {
    list << f.absoluteFilePath();
  }
  return list;
}

QString MoosePanel::pick_latest_exodus(const QStringList& files) const {
  QFileInfo newest;
  for (const auto& path : files) {
    const QFileInfo fi(path);
    if (!fi.exists()) {
      continue;
    }
    if (!newest.exists() || fi.lastModified() > newest.lastModified()) {
      newest = fi;
    }
  }
  return newest.exists() ? newest.absoluteFilePath() : QString();
}

QStringList MoosePanel::collect_exodus_files(const QStringList& dirs) const {
  QSet<QString> seen;
  QStringList files;
  for (const auto& dir : dirs) {
    const QStringList in_dir = list_exodus_files(dir);
    for (const auto& path : in_dir) {
      if (seen.contains(path)) {
        continue;
      }
      seen.insert(path);
      files << path;
    }
  }
  std::sort(files.begin(), files.end(),
            [](const QString& a, const QString& b) {
              return QFileInfo(a).lastModified() > QFileInfo(b).lastModified();
            });
  return files;
}

}  // namespace gmp
