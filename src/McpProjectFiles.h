#pragma once

#include "gmp/ProjectSchema.h"
#include "gmp/ProjectStore.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QUuid>

namespace gmp::mcp_project {

inline ProjectData blank() {
  ProjectData data;
  data.schema_version = project_schema::kCurrentVersion;
  data.model_roots = project_schema::model_root_nodes();
  data.native_workflow = {{"version", 1}, {"model_revision", 0},
                          {"project_uuid", QUuid::createUuid().toString(QUuid::WithoutBraces)}};
  return data;
}

// Shared by standalone stdio creation and the desktop bridge. Never replace
// another project or adopt a leftover workspace from an unrelated model.
inline QJsonObject publish(const QString& requested, const ProjectData& data) {
  auto fail = [](const QString& code, const QString& text) {
    return QJsonObject{{"ok", false}, {"code", code}, {"error", text}, {"field", "project_path"}};
  };
  const auto path = QDir::cleanPath(QDir::fromNativeSeparators(requested));
  const QFileInfo file(path);
  auto name = file.fileName();
  name.chop(9);
  if (!file.isAbsolute() || !path.endsWith(".gmp.yaml", Qt::CaseInsensitive) ||
      name.trimmed().isEmpty() || name == "." || name == ".." || requested.contains(QChar::Null) ||
      name.contains(':'))
    return fail("INVALID_ARGUMENT", "请提供完整的绝对文件路径，扩展名为 .gmp.yaml");
  if (file.exists() || file.isSymLink())
    return fail("PROJECT_EXISTS", "目标文件已存在，请使用新文件名");
  const QFileInfo workspace(project_case_work_dir(path));
  if (workspace.exists() || workspace.isSymLink())
    return fail("WORKSPACE_EXISTS", "目标工程工作目录已存在，请使用新文件名");
  if (!QDir().mkpath(file.absolutePath()))
    return fail("PROJECT_SAVE_FAILED", "无法创建目标目录");
  QString error;
  if (!ProjectStore().save_file(path, data, &error, nullptr, true))
    return fail("PROJECT_SAVE_FAILED", error);
  return {{"ok", true}, {"project_path", path}, {"model_name", data.model_name},
          {"project_uuid", data.native_workflow.value("project_uuid").toString()},
          {"model_revision", data.native_workflow.value("model_revision").toLongLong()},
          {"object_count", data.model_entries.size()}};
}
}  // namespace gmp::mcp_project
