#include "gmp/ProjectStore.h"

#include <QDateTime>
#include <QDir>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QSet>
#include <QUuid>

#include <sstream>
#include <utility>

#include "gmp/OperationLog.h"
#include "gmp/ProjectDocument.h"
#include "gmp/ProjectSchema.h"

namespace gmp {

QString project_case_work_dir(const QString& project_path) {
  if (project_path.trimmed().isEmpty()) {
    return {};
  }
  const QFileInfo project_info(project_path);
  QString project_name = project_info.fileName();
  if (project_name.endsWith(".gmp.yaml", Qt::CaseInsensitive)) {
    project_name.chop(QString(".gmp.yaml").size());
  } else {
    project_name = project_info.completeBaseName();
  }
  project_name.replace(QRegularExpression("[\\\\/:*?\"<>|]"), "_");
  if (project_name.isEmpty()) {
    return {};
  }
  return QDir(project_info.absolutePath())
      .absoluteFilePath(".work/case/" + project_name);
}

QString default_mesh_output_path(const QString& project_path,
                                 const QString& mesh_name) {
  const QString file_name =
      (mesh_name.trimmed().isEmpty() ? QStringLiteral("mesh")
                                     : mesh_name.trimmed()) +
      QStringLiteral(".msh");
  const QString project_dir = project_case_work_dir(project_path);
  return project_dir.isEmpty()
             ? QDir::current().absoluteFilePath("out/" + file_name)
             : QDir(project_dir).absoluteFilePath(file_name);
}

bool is_legacy_default_mesh_path(const QString& path) {
  if (path.trimmed().isEmpty()) {
    return false;
  }
  const QString clean_path = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
  const QString legacy_dir =
      QDir::cleanPath(QDir::current().absoluteFilePath("out"));
  return clean_path.startsWith(legacy_dir + "/");
}

QString enclosing_case_work_dir(const QString& path) {
  if (path.trimmed().isEmpty()) {
    return {};
  }
  const QString clean = QDir::fromNativeSeparators(
      QDir::cleanPath(QFileInfo(path).absoluteFilePath()));
  const QStringList parts = clean.split('/', Qt::SkipEmptyParts);
  for (int i = 0; i + 2 < parts.size(); ++i) {
    if (parts.at(i) == ".work" && parts.at(i + 1) == "case") {
      QString dir = parts.mid(0, i + 3).join('/');
      if (clean.startsWith('/')) {
        dir.prepend('/');
      }
      return dir;
    }
  }
  return {};
}

namespace {

bool same_file_path(const QString& lhs, const QString& rhs) {
  if (lhs.trimmed().isEmpty() || rhs.trimmed().isEmpty()) {
    return false;
  }
  return QDir::cleanPath(QFileInfo(lhs).absoluteFilePath()) ==
         QDir::cleanPath(QFileInfo(rhs).absoluteFilePath());
}

// 标量设置段的类型 coercion：force_string 中的键保持字符串，其余按
// bool/int/double/string 推断（与既有加载行为逐字一致）。
QVariantMap parse_settings_node(const YAML::Node& node,
                                const QSet<QString>& force_string) {
  QVariantMap map;
  if (!node || !node.IsMap()) {
    return map;
  }
  for (const auto& it : node) {
    const QString key = QString::fromStdString(it.first.as<std::string>());
    const YAML::Node value = it.second;
    if (!value.IsScalar()) {
      continue;
    }
    const QString raw = QString::fromStdString(value.as<std::string>());
    if (force_string.contains(key)) {
      map.insert(key, raw);
      continue;
    }
    const QString lower = raw.toLower();
    if (lower == "true" || lower == "false") {
      map.insert(key, lower == "true");
      continue;
    }
    bool ok_int = false;
    const int int_val = raw.toInt(&ok_int);
    if (ok_int && !raw.contains('.') &&
        !raw.contains('e', Qt::CaseInsensitive)) {
      map.insert(key, int_val);
      continue;
    }
    bool ok_double = false;
    const double dbl_val = raw.toDouble(&ok_double);
    if (ok_double) {
      map.insert(key, dbl_val);
      continue;
    }
    map.insert(key, raw);
  }
  return map;
}

void write_settings_node(YAML::Node* node, const QVariantMap& settings) {
  for (auto it = settings.begin(); it != settings.end(); ++it) {
    const QVariant& val = it.value();
    switch (val.typeId()) {
      case QMetaType::Bool:
        (*node)[it.key().toStdString()] = val.toBool();
        break;
      case QMetaType::Int:
        (*node)[it.key().toStdString()] = val.toInt();
        break;
      case QMetaType::Double:
        (*node)[it.key().toStdString()] = val.toDouble();
        break;
      default:
        (*node)[it.key().toStdString()] = val.toString().toStdString();
        break;
    }
  }
}

// 与 MainWindow::unique_child_name 相同规则的数据级去重：base、base_2…
QString unique_entry_name(QSet<QString>* used, const QString& preferred) {
  QString base = preferred.trimmed();
  if (base.isEmpty()) {
    base = "item";
  }
  if (!used->contains(base)) {
    used->insert(base);
    return base;
  }
  for (int suffix = 2;; ++suffix) {
    const QString candidate = QString("%1_%2").arg(base).arg(suffix);
    if (!used->contains(candidate)) {
      used->insert(candidate);
      return candidate;
    }
  }
}

// ---- 项目可移植文件引用（2026-12-18）：保存时归置、加载时解析 ----
// 不变式：运行时（树/面板/快照）一律绝对路径；.gmp.yaml 落盘一律项目
// 相对路径（外部文件先复制进 <项目>/.work/case/<项目名>/）。项目目录可
// 整体搬迁，加载端按项目目录把相对引用解析回绝对路径。
// 注意：只处理已存在的文件——缺失的外部引用保持原样，仍由加载端判失效。

bool path_under_dir(const QString& path, const QString& dir) {
  const QString cpath = QDir::cleanPath(path);
  const QString cdir = QDir::cleanPath(dir);
  return cpath.startsWith(cdir + "/", Qt::CaseInsensitive);
}

// 同内容判定（大小 + SHA-256）：同一外部文件被多个引用（Mesh 条目/
// gmsh output_path/moose mesh_path）各自收编时，后续引用应复用首个副本
// 而不是再复制出 _2/_3。
bool files_content_equal(const QString& lhs, const QString& rhs) {
  QFile a(lhs);
  QFile b(rhs);
  if (!a.open(QIODevice::ReadOnly) || !b.open(QIODevice::ReadOnly)) {
    return false;
  }
  if (a.size() != b.size()) {
    return false;
  }
  QCryptographicHash ha(QCryptographicHash::Sha256);
  QCryptographicHash hb(QCryptographicHash::Sha256);
  while (!a.atEnd()) {
    ha.addData(a.read(1 << 20));
  }
  while (!b.atEnd()) {
    hb.addData(b.read(1 << 20));
  }
  return ha.result() == hb.result();
}

// 保存期归置：source（绝对或项目相对）归置到 project_path 目录内，返回
// 应写入 YAML 的项目相对路径；无需归置（空/外部缺失/不可用）返回空串。
QString collect_project_file(const QString& project_path,
                             const QString& source,
                             const QString& fallback_name,
                             bool own_case = false) {
  if (source.trimmed().isEmpty() || project_path.trimmed().isEmpty()) {
    return {};
  }
  const QString project_dir = QFileInfo(project_path).absolutePath();
  const QString abs_source =
      QDir::cleanPath(QDir(project_dir).absoluteFilePath(source));
  if (path_under_dir(abs_source, project_dir) &&
      (!own_case || path_under_dir(abs_source, project_case_work_dir(project_path)))) {
    const QString rel = QDir(project_dir).relativeFilePath(abs_source);
    return rel == source ? QString() : rel;
  }
  const QFileInfo source_info(abs_source);
  if (!source_info.exists()) {
    // 外部缺失文件保持原样（加载端判失效），与既有缺失语义一致。
    return {};
  }
  const QString case_dir = project_case_work_dir(project_path);
  if (case_dir.isEmpty() || !QDir().mkpath(case_dir)) {
    gmp::log_operation("project",
                       "portable collect failed to mkdir: " + case_dir);
    return {};
  }
  QString base = source_info.fileName();
  if (base.isEmpty()) {
    base = fallback_name.trimmed().isEmpty() ? QStringLiteral("file")
                                             : fallback_name;
  }
  QString target = QDir(case_dir).absoluteFilePath(base);
  for (int suffix = 2; QFileInfo::exists(target); ++suffix) {
    // 同名目标已是同一来源（同路径或同内容，即本次保存中已被更早的
    // 引用收编）→ 直接复用，不再 uniquify/复制。
    if (same_file_path(target, abs_source) ||
        files_content_equal(target, abs_source)) {
      break;
    }
    const QString dot = source_info.suffix().isEmpty()
                            ? QString()
                            : "." + source_info.suffix();
    target = QDir(case_dir).absoluteFilePath(
        QStringLiteral("%1_%2%3")
            .arg(source_info.completeBaseName())
            .arg(suffix)
            .arg(dot));
  }
  if (!QFileInfo::exists(target)) {
    if (!QFile::copy(abs_source, target)) {
      gmp::log_operation("project",
                         "portable collect failed to copy: " + abs_source);
      return {};
    }
    gmp::log_operation(
        "project", QStringLiteral("Project file collected into workspace: %1")
                       .arg(target));
  }
  return QDir(project_dir).relativeFilePath(target);
}

// 加载期解析：已存在的相对文件或 .work/ 工作区引用 → 项目目录下的绝对
// 路径；绝对路径/空/非工作区的缺失相对字符串原样保留。
QString resolve_project_file(const QString& project_dir,
                             const QString& stored) {
  if (stored.trimmed().isEmpty() || QFileInfo(stored).isAbsolute()) {
    return {};
  }
  const QString normalized = QDir::fromNativeSeparators(stored);
  const QString abs =
      QDir::cleanPath(QDir(project_dir).absoluteFilePath(stored));
  if (normalized == ".work" || normalized.startsWith(".work/") ||
      QFileInfo::exists(abs)) {
    return abs;
  }
  return {};
}

// 占位符两遍批量替换（定义在 absolutize 之后，此处为 relativize 前置声明）。
void apply_text_rewrites(QVariantMap* settings,
                         const QList<QPair<QString, QString>>& rewrites);

const QStringList kPortableFileKeys = {QStringLiteral("path"),
                                       QStringLiteral("brep"), QStringLiteral("mesh"),
                                       QStringLiteral("csv"), QStringLiteral("exodus")};

QStringList portable_keys(const ProjectModelEntry& entry) {
  if (entry.kind == "Mesh") return kPortableFileKeys + QStringList{"parent_brep"};
  if (entry.kind != "Jobs") return kPortableFileKeys;
  auto keys = kPortableFileKeys + QStringList{"log", "input"};
  for (auto it = entry.params.cbegin(); it != entry.params.cend(); ++it)
    if (it.key().startsWith("history_path_"))
      keys << it.key();
  return keys;
}

// 模型条目中带文件语义的 params 键（跨 kind 通用：Mesh/Results/Input
// Cases 的 path、Parts 的 brep 等）。
void relativize_project_references(const QString& project_path,
                                   ProjectData* payload) {
  if (!payload || project_path.trimmed().isEmpty()) {
    return;
  }
  QList<QPair<QString, QString>> rewrites;  // (旧引用, 项目相对)
  for (ProjectModelEntry& entry : payload->model_entries) {
    for (const QString& key : portable_keys(entry)) {
      const QString value = entry.params.value(key).toString();
      if (value.trimmed().isEmpty()) {
        continue;
      }
      const QString rel = collect_project_file(
          project_path, value, entry.name, key == "parent_brep");
      if (!rel.isEmpty() && rel != value) {
        rewrites.append(qMakePair(value, rel));
        entry.params.insert(key, rel);
      }
    }
  }
  for (auto& entry : payload->model_entries) {
    if (entry.kind == "Jobs" && entry.params.contains("units"))
      entry.params.remove("workdir"); // Derived from the portable input path.
  }
  auto rewrite_field = [&](QVariantMap* map, const QString& key,
                           const QString& fallback) {
    const QString value = map->value(key).toString();
    if (value.trimmed().isEmpty()) {
      return;
    }
    const QString rel = collect_project_file(project_path, value, fallback);
    if (!rel.isEmpty() && rel != value) {
      rewrites.append(qMakePair(value, rel));
      map->insert(key, rel);
    }
  };
  {
    const QString value = payload->mesh_snapshot.mesh_path;
    const QString rel = collect_project_file(project_path, value, "mesh.msh");
    if (!rel.isEmpty() && rel != value) {
      rewrites.append(qMakePair(value, rel));
      payload->mesh_snapshot.mesh_path = rel;
    }
  }
  // Keep a geometry source beside its project relocatable, without extracting
  // external .geo scripts from their include/import directories.
  const auto geometry = payload->gmsh_settings.value("geometry_path").toString();
  if (QFileInfo(geometry).isAbsolute()) {
    const auto relative = QFileInfo(project_path).dir().relativeFilePath(geometry);
    if (QDir::isRelativePath(relative) && !relative.startsWith("../")) {
      payload->gmsh_settings["geometry_path"] = relative;
      if (payload->gmsh_settings.value("model_source") == geometry)
        payload->gmsh_settings["model_source"] = relative;
    }
  }
  rewrite_field(&payload->gmsh_settings, QStringLiteral("output_path"),
                QStringLiteral("mesh.msh"));
  rewrite_field(&payload->viewer_settings, QStringLiteral("current_file"),
                QStringLiteral("mesh.msh"));
  for (const QString& key :
       {QStringLiteral("mesh_path"), QStringLiteral("input_path"),
        QStringLiteral("workdir")}) {
    rewrite_field(&payload->moose_settings, key, QStringLiteral("case"));
  }
  // .i 输入文本/报告内嵌的文件绝对引用同步替换为落盘用的相对路径，
  // 保证跨机打开后在重新生成输入前，预览与导出不携带本机绝对路径。
  apply_text_rewrites(&payload->moose_settings, rewrites);
}

// relativize_project_references 的加载端逆变换：项目相对引用解析回
// 绝对路径，运行时不出现相对路径。
void absolutize_project_references(const QString& project_path,
                                   ProjectData* data) {
  if (!data || project_path.trimmed().isEmpty()) {
    return;
  }
  const QString project_dir = QFileInfo(project_path).absolutePath();
  QList<QPair<QString, QString>> rewrites;  // (存储的相对, 绝对)
  // 同一路径常被多个字段（Mesh 条目/快照/output_path/mesh_path/
  // current_file…）重复引用；text.replace 会替换插入结果内的子串，
  // 重复对会把 ".work/..." 在已展开绝对路径尾部反复再展开（实测 5 字段
  // 嵌套 5 层）。故去重且仅应用一次。
  auto append_rewrite = [&rewrites](const QString& stored, const QString& abs) {
    if (abs.isEmpty() || abs == stored) {
      return;
    }
    for (const auto& rw : rewrites) {
      if (rw.first == stored && rw.second == abs) {
        return;
      }
    }
    rewrites.append(qMakePair(stored, abs));
  };
  for (ProjectModelEntry& entry : data->model_entries) {
    for (const QString& key : portable_keys(entry)) {
      const QString stored = entry.params.value(key).toString();
      const QString abs = resolve_project_file(project_dir, stored);
      append_rewrite(stored, abs);
      if (!abs.isEmpty() && abs != stored) {
        entry.params.insert(key, abs);
      }
    }
  }
  for (auto& entry : data->model_entries) {
    if (entry.kind == "Jobs" && entry.params.contains("units") && entry.params.contains("input"))
      entry.params.insert("workdir", QFileInfo(entry.params.value("input").toString()).absolutePath());
  }
  auto resolve_field = [&](QVariantMap* map, const QString& key) {
    const QString stored = map->value(key).toString();
    const QString abs = resolve_project_file(project_dir, stored);
    append_rewrite(stored, abs);
    if (!abs.isEmpty() && abs != stored) {
      map->insert(key, abs);
    }
  };
  {
    const QString stored = data->mesh_snapshot.mesh_path;
    const QString abs = resolve_project_file(project_dir, stored);
    append_rewrite(stored, abs);
    if (!abs.isEmpty() && abs != stored) {
      data->mesh_snapshot.mesh_path = abs;
    }
  }
  const auto geometry = data->gmsh_settings.value("geometry_path").toString();
  const auto absolute = resolve_project_file(project_dir, geometry);
  if (!absolute.isEmpty()) {
    data->gmsh_settings["geometry_path"] = absolute;
    if (data->gmsh_settings.value("model_source") == geometry)
      data->gmsh_settings["model_source"] = absolute;
  }
  resolve_field(&data->gmsh_settings, QStringLiteral("output_path"));
  resolve_field(&data->viewer_settings, QStringLiteral("current_file"));
  for (const QString& key :
       {QStringLiteral("mesh_path"), QStringLiteral("input_path"),
        QStringLiteral("workdir")}) {
    resolve_field(&data->moose_settings, key);
  }
  apply_text_rewrites(&data->moose_settings, rewrites);
}

// 文本内嵌引用的批量替换实现：占位符两遍替换。逐对直接 replace 会链式
// 再展开（短路径是长路径展开结果的子串，如 workdir rel ⊂ mesh abs 后缀，
// 实测嵌套 2 层），先全部换为占位符再统一换回目标值可彻底断开链。
void apply_text_rewrites(QVariantMap* settings,
                         const QList<QPair<QString, QString>>& rewrites) {
  for (const QString& key :
       {QStringLiteral("input_text"), QStringLiteral("structured_input"),
        QStringLiteral("generation_report")}) {
    QString text = settings->value(key).toString();
    if (text.isEmpty() || rewrites.isEmpty()) {
      continue;
    }
    for (int i = 0; i < rewrites.size(); ++i) {
      text.replace(rewrites[i].first,
                   QStringLiteral("\\x00%1\\x00").arg(i));
    }
    for (int i = 0; i < rewrites.size(); ++i) {
      text.replace(QStringLiteral("\\x00%1\\x00").arg(i),
                   rewrites[i].second);
    }
    settings->insert(key, text);
  }
}

const QSet<QString> kMooseForceString = {"exec_path",   "input_path",
                                         "workdir",     "mesh_path",
                                         "template_key", "extra_args",
                                         "input_text",  "input_mode",
                                         "structured_input", "custom_blocks",
                                         "generation_report", "last_snapshot_dir"};
const QSet<QString> kViewerForceString = {"current_file", "array_key", "preset",
                                          "output_selected"};

}  // namespace

bool ProjectStore::make_document(const ProjectData& data, core::ProjectDocument* document,
                      QString* error) {
  QVariantList objects;
  for (const QString& kind : data.model_roots) {
    const core::ObjectId id = core::ObjectId::root(kind);
    objects.append(QVariantMap{{"id", id.toString()},
                               {"name", kind},
                               {"kind", kind},
                               {"status", "ready"},
                               {"parent", QString()},
                               {"params", QVariantMap()}});
  }
  for (const ProjectModelEntry& entry : data.model_entries) {
    objects.append(
        QVariantMap{{"id", entry.id},
                    {"name", entry.name},
                    {"kind", entry.kind},
                    {"status", entry.status},
                    {"parent", entry.parent_id.isEmpty()
                                   ? core::ObjectId::root(entry.kind).toString()
                                   : entry.parent_id},
                    {"params", entry.params}});
  }
  core::ProjectDocument loaded;
  if (!loaded.from_variant_list(objects, error)) {
    return false;
  }
  *document = std::move(loaded);
  return true;
}

void ProjectStore::capture_document(const core::ProjectDocument& document,
                      ProjectData* data) {
  data->model_roots.clear();
  data->model_entries.clear();
  for (const core::ObjectId& id : document.roots()) {
    if (const core::ProjectObject* root = document.object(id)) {
      data->model_roots.append(root->name());
    }
  }
  for (const QVariant& value : document.to_variant_list()) {
    const QVariantMap object = value.toMap();
    const QString parent_id = object.value("parent").toString();
    if (parent_id.isEmpty()) {
      continue;
    }
    ProjectModelEntry entry;
    entry.id = object.value("id").toString();
    entry.name = object.value("name").toString();
    entry.kind = object.value("kind").toString();
    entry.status = object.value("status").toString();
    entry.params = object.value("params").toMap();
    if (parent_id != core::ObjectId::root(entry.kind).toString()) {
      entry.parent_id = parent_id;
    }
    data->model_entries.append(entry);
  }
}

bool ProjectStore::load_file(const QString& path, ProjectData* out,
                             QString* error,
                             core::ProjectDocument* document,
                             const std::function<bool(int)>& progress) const {
  if (!out) {
    return false;
  }
  auto fail = [error](const QString& message) {
    if (error) {
      *error = message;
    }
    return false;
  };
  try {
    QFile input(path);
    if (!input.open(QIODevice::ReadOnly)) {
      return fail(QString("Failed to load: cannot open %1").arg(path));
    }
    // Feed yaml-cpp in chunks. An interrupted prefix may be valid YAML, so
    // always check cancellation before validating or publishing the document.
    struct Input : std::streambuf {
      QFile& file;
      const std::function<bool(int)>& report;
      char buffer[16384];
      bool stopped = false;
      Input(QFile& f, const std::function<bool(int)>& callback)
          : file(f), report(callback) {}
      int_type underflow() override {
        if (report && !report(int(80 * file.pos() / qMax<qint64>(1, file.size())))) {
          stopped = true;
          return traits_type::eof();
        }
        auto count = file.read(buffer, sizeof(buffer));
        if (count <= 0) return traits_type::eof();
        setg(buffer, buffer, buffer + count);
        return traits_type::to_int_type(*gptr());
      }
    } bytes(input, progress);
    std::istream stream(&bytes);
    const YAML::Node root = YAML::Load(stream);
    if (bytes.stopped || (progress && !progress(80))) return fail("Cancelled");
    if (input.error() != QFileDevice::NoError) {
      return fail(QString("Failed to load: cannot read %1").arg(path));
    }

    auto readModel = [&](const YAML::Node& root, ProjectData& data,
                         core::ProjectDocument& loaded_document) {
      int loaded_schema_version = project_schema::kCurrentVersion;
      if (root["schema_version"] && root["schema_version"].IsScalar()) {
        loaded_schema_version = root["schema_version"].as<int>();
      } else if (root["version"] && root["version"].IsScalar()) {
        const int old_version = root["version"].as<int>();
        if (old_version > 2) {
          return fail("Unsupported project version.");
        }
        loaded_schema_version = project_schema::kCurrentVersion;
      }
      if (loaded_schema_version < 1 ||
          loaded_schema_version > project_schema::kCurrentVersion) {
        return fail(QString("Unsupported schema version: %1")
                        .arg(loaded_schema_version));
      }

      data.model_name =
          QString::fromStdString(root["model_name"].as<std::string>(""));
      if (data.model_name.isEmpty()) {
        auto file = QFileInfo(path).fileName();
        data.model_name = file.endsWith(".gmp.yaml", Qt::CaseInsensitive)
                              ? file.chopped(9)
                              : QFileInfo(file).completeBaseName();
        if (data.model_name.isEmpty()) data.model_name = "Model-1";
      }
      data.workspace_id =
          QString::fromStdString(root["workspace_id"].as<std::string>(""));
      if (!data.workspace_id.isEmpty() &&
          QUuid(data.workspace_id).toString(QUuid::WithoutBraces) !=
              data.workspace_id)
        return fail("Invalid model workspace");
      data.current_object_id =
          QString::fromStdString(root["current_object"].as<std::string>(""));
      if (const auto memory = root["module_objects"]) {
        if (!memory.IsMap()) return fail("Invalid module selection");
        for (const auto& entry : memory) {
          const int index = entry.first.as<int>();
          data.module_memory.insert(
              index, QString::fromStdString(entry.second.as<std::string>()));
        }
      }
      data.schema_version = loaded_schema_version;
      if (root["model_attributes"])
        data.model_attributes = project_schema::yaml_map_to_variant_map(root["model_attributes"]);
      if (root["viewport_layout"])
        data.viewport_layout = project_schema::yaml_map_to_variant_map(root["viewport_layout"]);
      if (root["native_workflow"]) {
        data.native_workflow =
            project_schema::yaml_map_to_variant_map(root["native_workflow"]);
        if (data.native_workflow.value("version").toInt() != 1)
          return fail("Unsupported native workflow version");
      }
      data.application_profile =
          project_schema::yaml_map_to_variant_map(root["application_profile"]);
      data.unit_contract =
          project_schema::yaml_map_to_variant_map(root["unit_contract"]);
      data.mesh_snapshot =
          project_schema::mesh_snapshot_from_yaml(root["mesh_snapshot"]);

      const YAML::Node model = root["model"];
      if (!model || !model.IsMap()) {
        return fail("Invalid project file (missing model).");
      }
      QMap<QString, QSet<QString>> used_names;
      QSet<QString> used_ids;
      QMap<QString, QMap<QString, QStringList>> originalNames;
      for (const auto& it : model) {
        const QString kind = QString::fromStdString(it.first.as<std::string>());
        data.model_roots << kind;
        const YAML::Node list = it.second;
        if (!list.IsSequence()) {
          continue;
        }
        for (const auto& node : list) {
          if (progress && !progress(85)) return fail("Cancelled");
          const QString name =
              QString::fromStdString(node["name"].as<std::string>(""));
          if (name.isEmpty()) {
            continue;
          }
          ProjectModelEntry entry;
          entry.id = QString::fromStdString(node["id"].as<std::string>(""));
          if (entry.id.isEmpty()) {
            do {
              entry.id = core::ObjectId::generate().toString();
            } while (used_ids.contains(entry.id));
          } else if (used_ids.contains(entry.id)) {
            return fail("Duplicate project object id: " + entry.id);
          }
          used_ids.insert(entry.id);
          entry.kind = kind;
          entry.parent_id =
              QString::fromStdString(node["parent"].as<std::string>(""));
          entry.params =
              project_schema::yaml_map_to_variant_map(node["params"]);
          entry.name = unique_entry_name(&used_names[kind], name);
          entry.status = QString::fromStdString(node["status"].as<std::string>(
              entry.params.value("status").toString().toStdString()));
          originalNames[kind][name].append(entry.name);
          data.model_entries.append(entry);
        }
      }

      // Resolve references against the original names BEFORE deduplication.
      // A duplicate must not silently attach to the first part after
      // save/reopen.
      for (auto& entry : data.model_entries) {
        auto resolve = [&](const QString& field, const QString& kind) {
          const auto name = entry.params.value(field).toString();
          if (name.isEmpty()) return;
          const auto matches = originalNames.value(kind).value(name);
          if (matches.size() == 1) {
            entry.params[field] = matches.first();
          } else if (matches.size() > 1 ||
                     used_names.value(kind).contains(name)) {
            entry.params["unresolved_" + field] = name;
            QStringList ids;
            for (const auto& candidate : std::as_const(data.model_entries))
              if (candidate.kind == kind && matches.contains(candidate.name))
                ids.append(candidate.id);
            if (!ids.isEmpty())
              entry.params["candidates_" + field] = ids.join(',');
            entry.params.remove(field);
          }
        };
        if (entry.kind == "Features" || entry.kind == "Assembly")
          resolve("part", "Parts");
        if (entry.kind == "Parts" || entry.kind == "Features")
          resolve("sketch", "Sketches");
        if (entry.kind == "Parts") resolve("feature", "Features");
        if (entry.kind == "Features") {
          resolve("parent_feature", "Features");
          auto parents = entry.params.value("additional_parents").toStringList();
          for (auto& parent : parents) {
            const auto matches = originalNames.value("Features").value(parent);
            if (matches.size() == 1)
              parent = matches.first();
            else
              entry.params["unresolved_additional_parents"] = parent;
          }
          if (!parents.isEmpty()) entry.params["additional_parents"] = parents;
        }
      }
      data.gmsh_settings = parse_settings_node(root["gmsh"], {});
      data.moose_settings =
          parse_settings_node(root["moose"], kMooseForceString);
      const YAML::Node moose_node = root["moose"];
      if (moose_node && moose_node.IsMap() && moose_node["input_snapshots"] &&
          moose_node["input_snapshots"].IsSequence()) {
        for (const auto& s : moose_node["input_snapshots"]) {
          data.input_snapshots.append(
              QString::fromStdString(s.as<std::string>("")));
        }
      }
      data.viewer_settings =
          parse_settings_node(root["viewer"], kViewerForceString);

      // 项目可移植引用：落盘的相对路径在加载时解析回项目目录绝对路径，
      // 运行时不出现相对路径（保存端 relativize_project_references 的逆变换）。
      absolutize_project_references(path, &data);

      if (!make_document(data, &loaded_document, error)) {
        return false;
      }
      return true;
    };
    ProjectData data;
    core::ProjectDocument loaded;
    if (!readModel(root, data, loaded)) return false;
    const auto others = root["other_models"];
    if (others) {
      if (!others.IsSequence()) return fail("Invalid model database");
      QSet<QString> workspaces{data.workspace_id};
      for (const auto& node : others) {
        ProjectData other;
        core::ProjectDocument validated;
        if (!node["model_name"] || node["other_models"])
          return fail("Invalid model entry");
        if (!readModel(node, other, validated)) return false;
        if (other.model_name == data.model_name ||
            data.inactive_models.contains(other.model_name) ||
            workspaces.contains(other.workspace_id))
          return fail("Duplicate model name or workspace: " + other.model_name);
        workspaces.insert(other.workspace_id);
        data.inactive_models.insert(other.model_name, other);
      }
    }
    *out = std::move(data);
    if (document) *document = std::move(loaded);
    return true;
  } catch (const std::exception& e) {
    return fail(QString("Failed to load: %1").arg(e.what()));
  }
}

bool ProjectStore::save_file(const QString& path, const ProjectData& data,
                             QString* error,
                             const core::ProjectDocument* document, bool new_only) const {
  auto fail = [error](const QString& message) {
    if (error) {
      *error = message;
    }
    return false;
  };
  try {
    ProjectData payload = data;
    if (document) {
      capture_document(*document, &payload);
    }
    auto writeModel = [&](ProjectData payload) {
      // 项目可便携化：外部引用文件复制进项目工作目录，全部文件引用以
      // 项目相对路径落盘（加载端 absolutize 逆变换）。既有 migrate 迁移
      // 发生在 MainWindow 保存入口，此处覆盖其未涉及的外部用户路径。
      const auto target = workspace_path(path, payload.workspace_id);
      migrate_mesh_paths(target, &payload);
      relativize_project_references(target, &payload);
      YAML::Node root;
      root["model_name"] = payload.model_name.toStdString();
      if (!payload.model_attributes.isEmpty())
        root["model_attributes"] = project_schema::variant_map_to_yaml(payload.model_attributes);
      if (!payload.viewport_layout.isEmpty())
        root["viewport_layout"] = project_schema::variant_map_to_yaml(payload.viewport_layout);
      if (!payload.workspace_id.isEmpty())
        root["workspace_id"] = payload.workspace_id.toStdString();
      if (!payload.current_object_id.isEmpty())
        root["current_object"] = payload.current_object_id.toStdString();
      for (auto it = payload.module_memory.cbegin();
           it != payload.module_memory.cend(); ++it)
        root["module_objects"][std::to_string(it.key())] =
            it.value().toStdString();
      root["schema_version"] = payload.schema_version;
      if (!payload.native_workflow.isEmpty())
        root["native_workflow"] =
            project_schema::variant_map_to_yaml(payload.native_workflow);
      root["version"] = 2;  // 保留旧字段以兼容只读 version 的工具
      root["saved_at"] =
          QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toStdString();
      root["application_profile"] =
          project_schema::variant_map_to_yaml(payload.application_profile);
      root["unit_contract"] =
          project_schema::variant_map_to_yaml(payload.unit_contract);
      root["mesh_snapshot"] =
          project_schema::mesh_snapshot_to_yaml(payload.mesh_snapshot);

      // 按 model_roots 顺序输出全部根节点（含空根），根内保持条目顺序。
      QMap<QString, YAML::Node> entries_by_kind;
      for (const auto& entry : payload.model_entries) {
        YAML::Node node;
        if (!entry.id.isEmpty()) {
          node["id"] = entry.id.toStdString();
        }
        if (!entry.parent_id.isEmpty()) {
          node["parent"] = entry.parent_id.toStdString();
        }
        node["name"] = entry.name.toStdString();
        node["kind"] = entry.kind.toStdString();
        node["status"] = entry.status.toStdString();
        node["params"] = project_schema::variant_map_to_yaml(entry.params);
        if (!entries_by_kind.contains(entry.kind)) {
          entries_by_kind.insert(entry.kind,
                                 YAML::Node(YAML::NodeType::Sequence));
        }
        entries_by_kind[entry.kind].push_back(node);
      }
      YAML::Node model(YAML::NodeType::Map);
      for (const QString& root_name : payload.model_roots) {
        model[root_name.toStdString()] =
            entries_by_kind.contains(root_name)
                ? entries_by_kind[root_name]
                : YAML::Node(YAML::NodeType::Sequence);
      }
      root["model"] = model;

      if (!payload.gmsh_settings.isEmpty()) {
        YAML::Node gmsh_node(YAML::NodeType::Map);
        write_settings_node(&gmsh_node, payload.gmsh_settings);
        root["gmsh"] = gmsh_node;
      }
      if (!payload.moose_settings.isEmpty() ||
          !payload.input_snapshots.isEmpty()) {
        YAML::Node moose_node(YAML::NodeType::Map);
        write_settings_node(&moose_node, payload.moose_settings);
        if (!payload.input_snapshots.isEmpty()) {
          YAML::Node snaps(YAML::NodeType::Sequence);
          for (const QString& s : payload.input_snapshots) {
            snaps.push_back(s.toStdString());
          }
          moose_node["input_snapshots"] = snaps;
        }
        root["moose"] = moose_node;
      }
      if (!payload.viewer_settings.isEmpty()) {
        YAML::Node viewer_node(YAML::NodeType::Map);
        write_settings_node(&viewer_node, payload.viewer_settings);
        root["viewer"] = viewer_node;
      }

      return root;
    };
    YAML::Node root = writeModel(payload);
    for (const auto& other : data.inactive_models)
      root["other_models"].push_back(writeModel(other));

    std::ostringstream stream;
    stream << root;
    const std::string text = stream.str();
    const QByteArray bytes(text.data(), static_cast<qsizetype>(text.size()));
    if (new_only) {
      // Publish only a complete file. QFile::rename refuses an existing target.
      QTemporaryFile staged(QFileInfo(path).dir().filePath(".gmp-save-XXXXXX"));
      if (!staged.open() || staged.write(bytes) != bytes.size() || !staged.flush())
        return fail(staged.errorString());
      staged.close();
      if (!staged.rename(path)) return fail(staged.errorString());
      staged.setAutoRemove(false);
      return true;
    }
    QSaveFile output(path);
    if (!output.open(QIODevice::WriteOnly)) {
      return fail(QString("Failed to save: cannot open %1").arg(path));
    }
    if (output.write(bytes) != static_cast<qint64>(bytes.size()) ||
        !output.commit()) {
      return fail(QString("Failed to save: cannot write %1").arg(path));
    }
    return true;
  } catch (const std::exception& e) {
    return fail(QString("Failed to save: %1").arg(e.what()));
  }
}

QString ProjectStore::workspace_path(const QString& project, const QString& workspace) {
  if (workspace.isEmpty() || project.isEmpty()) return project;
  const auto info = QFileInfo(project);
  return info.dir().filePath(info.completeBaseName() + "-" + workspace + ".gmp.yaml");
}

bool ProjectStore::copy_definition(ProjectData* model, const QString& path, QString* error) {
  model->workspace_id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  if (!model->native_workflow.isEmpty() || model->model_entries.isEmpty())
    model->native_workflow = {{"version", 1}, {"project_uuid", model->workspace_id},
                              {"model_revision", 0}};
  model->inactive_models.clear();
  model->model_entries.removeIf([](const ProjectModelEntry& e) {
    return e.kind == "Jobs" || e.kind == "Results" || e.kind == "Input Cases";
  });
  model->input_snapshots.clear();
  model->viewer_settings.clear();
  model->viewport_layout.clear();
  model->current_object_id.clear();
  model->module_memory.clear();
  for (auto k : {"workdir", "input_path", "input_text", "last_job_id", "exodus_path",
                 "job_id", "generation_report", "structured_input"})
    model->moose_settings.remove(k);
  // Duplicate mutable assets once even if several objects reference one file.
  const auto dir = project_case_work_dir(workspace_path(path, model->workspace_id));
  QHash<QString, QString> copied;
  auto duplicate = [&](QString& source) {
    if (source.isEmpty()) return true;
    if (!copied.contains(source)) {
      auto base = QFileInfo(source).fileName();
      auto target = QDir(dir).filePath(base);
      for (int n = 2; QFileInfo::exists(target); ++n)
        target = QDir(dir).filePath(QString::number(n) + "-" + base);
      if (!QDir().mkpath(dir) || !QFile::copy(source, target)) {
        if (error) *error = "无法复制模型文件 " + source;
        for (const auto& file : copied) QFile::remove(file);
        return false;
      }
      copied.insert(source, target);
    }
    source = copied.value(source);
    return true;
  };
  for (auto& entry : model->model_entries) {
    for (const auto& key : {"brep", "mesh", "path", "parent_brep"}) {
      if ((QString(key) == "path" || QString(key) == "parent_brep") &&
          entry.kind != "Mesh") continue;
      auto source = entry.params.value(key).toString();
      if (QString(key) == "parent_brep" && !QFileInfo(source).isFile()) {
        entry.params.remove("parent_brep");
        entry.params.remove("parent_brep_sha256");
        continue;
      }
      if (!QFileInfo(source).isFile() && QString(key) == "mesh") continue;
      if (!duplicate(source)) return false;
      if (!source.isEmpty()) entry.params[key] = source;
    }
  }
  if (!duplicate(model->mesh_snapshot.mesh_path)) return false;
  model->gmsh_settings["output_path"] = model->mesh_snapshot.mesh_path;
  model->moose_settings["mesh_path"] = model->mesh_snapshot.mesh_path;
  if (!model->mesh_snapshot.mesh_path.isEmpty())
    model->viewer_settings["current_file"] = model->mesh_snapshot.mesh_path;
  return true;
}

QString ProjectStore::migrate_mesh_path(const QString& project_path,
                                        const QString& source,
                                        const QString& fallback_name) const {
  if (source.trimmed().isEmpty()) {
    return {};
  }
  const QString own_case_dir = QDir::fromNativeSeparators(
      QDir::cleanPath(project_case_work_dir(project_path)));
  const QString source_case_dir = enclosing_case_work_dir(source);
  const bool foreign_case_dir = !own_case_dir.isEmpty() &&
                                !source_case_dir.isEmpty() &&
                                source_case_dir != own_case_dir;
  if (!is_legacy_default_mesh_path(source) && !foreign_case_dir) {
    return {};
  }
  const QString target =
      QDir(project_case_work_dir(project_path))
          .filePath(QFileInfo(source).fileName().isEmpty()
                        ? fallback_name + ".msh"
                        : QFileInfo(source).fileName());
  bool target_ready = QDir().mkpath(QFileInfo(target).absolutePath());
  if (target_ready && QFileInfo::exists(source) &&
      !QFileInfo::exists(target)) {
    target_ready = QFile::copy(source, target);
  }
  if (target_ready && !QFileInfo::exists(source) &&
      !QFileInfo::exists(target)) {
    gmp::log_operation(
        "project",
        QString("Mesh source is missing; redirected into project "
                "workspace without copying: %1 -> %2")
            .arg(source, target));
  }
  if (!target_ready) {
    return {};
  }
  gmp::log_operation(
      "project",
      QString("Mesh output migrated into project workspace: %1").arg(target));
  return target;
}

QList<QPair<QString, QString>> ProjectStore::migrate_mesh_paths(
    const QString& project_path, ProjectData* data) const {
  QList<QPair<QString, QString>> migrations;
  if (!data) {
    return migrations;
  }
  QStringList project_mesh_paths;
  QString migrated_active_mesh;
  const QString gmsh_output =
      data->gmsh_settings.value("output_path").toString();
  for (auto& entry : data->model_entries) {
    if (entry.kind != "Mesh") {
      continue;
    }
    const QString source = entry.params.value("path").toString();
    QString effective = source;
    const QString target =
        migrate_mesh_path(project_path, source, entry.name);
    if (!target.isEmpty()) {
      effective = target;
      migrations.append(qMakePair(source, target));
      entry.params.insert("path", target);
      if (same_file_path(data->mesh_snapshot.mesh_path, source)) {
        data->mesh_snapshot.mesh_path = target;
      }
      if (same_file_path(gmsh_output, source)) {
        migrated_active_mesh = target;
      }
    }
    if (!effective.trimmed().isEmpty()) {
      project_mesh_paths.append(effective);
    }
  }
  if (!migrated_active_mesh.isEmpty()) {
    data->gmsh_settings.insert("output_path", migrated_active_mesh);
  }
  if (!project_mesh_paths.isEmpty() && !data->moose_settings.isEmpty()) {
    const QString current_mesh =
        data->moose_settings.value("mesh_path").toString();
    // 活动网格跟随自己的迁移目标；未参与迁移且不属于项目网格时（含已被
    // 远程 snapshot 目录污染的情况）才回落到第一个项目网格。
    QString migrated_current_mesh;
    for (const auto& migration : migrations) {
      if (same_file_path(current_mesh, migration.first)) {
        migrated_current_mesh = migration.second;
        break;
      }
    }
    bool current_is_project_mesh = false;
    for (const QString& candidate : project_mesh_paths) {
      current_is_project_mesh =
          current_is_project_mesh || same_file_path(current_mesh, candidate);
    }
    if (!migrated_current_mesh.isEmpty()) {
      data->moose_settings.insert("mesh_path", migrated_current_mesh);
    } else if (!current_is_project_mesh) {
      data->moose_settings.insert("mesh_path", project_mesh_paths.front());
    }
    // 结构化基线与生成报告里的旧路径同步替换，避免切换输入模式或查看
    // 报告时再次显示迁移前路径。
    if (!migrations.isEmpty()) {
      for (const QString& key : {QStringLiteral("input_text"),
                                 QStringLiteral("structured_input"),
                                 QStringLiteral("generation_report")}) {
        QString text = data->moose_settings.value(key).toString();
        for (const auto& migration : migrations) {
          text.replace(migration.first, migration.second);
        }
        data->moose_settings.insert(key, text);
      }
    }
  }
  return migrations;
}

}  // namespace gmp
