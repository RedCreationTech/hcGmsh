#pragma once
#include "gmp/ProjectStore.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace gmp::monitor {

// Persist the server acknowledgement independently of the project document.
// No automatic connection and no write to the user's unsaved model.
class JobJournal {
  QString project, scope, directory;
  static QString digest(const QString &key) {
    return QString::fromLatin1(QCryptographicHash::hash(
        key.toUtf8(), QCryptographicHash::Sha256).toHex());
  }
  QString file(const QVariantMap &p) const {
    return QDir(directory).filePath(digest(p.value("server").toString() + '\n' +
                                         p.value("job_id").toString()) + ".json");
  }
  static bool validId(const QString &id) {
    static const QRegularExpression pattern(R"(^[A-Za-z0-9_-]{1,120}$)");
    return pattern.match(id).hasMatch();
  }
  bool snapshot(const QVariantMap &p) const {
    const QFileInfo input(p.value("input").toString());
    const QFileInfo mesh(p.value("mesh").toString());
    const auto jobs = QFileInfo(project).absoluteDir().filePath(".work/jobs");
    return input.fileName() == "model.i" && input.isFile() && mesh.isFile() &&
           !input.isSymLink() && !mesh.isSymLink() &&
           input.absolutePath() == mesh.absolutePath() &&
           QFileInfo(input.absolutePath()).absolutePath() == jobs &&
           QFileInfo(input.absolutePath()).canonicalFilePath() == input.absolutePath();
  }

public:
  JobJournal(const QString &path, const QString &workspace, const QString &uuid) {
    if (path.isEmpty())
      return;
    project = QFileInfo(path).canonicalFilePath();
    const auto storage = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (project.isEmpty() || storage.isEmpty())
      return;
    scope = digest(project + '\n' + workspace + '\n' + uuid);
    directory = QDir(storage).filePath("job-receipts/" + scope);
  }

  bool remember(const QString &name, const QVariantMap &job) const {
    if (directory.isEmpty() || !validId(job.value("job_id").toString()) ||
        !QDir().mkpath(directory))
      return false;
    QVariantMap p;
    for (auto key : {"job_id", "server", "queue_name", "cloud", "type", "start_time",
                     "model", "step_times", "units", "description", "input", "mesh"})
      if (job.contains(key))
        p.insert(key, job.value(key));
    for (auto key : {"input", "mesh"})
      p[key] = QFileInfo(p[key].toString()).canonicalFilePath();
    if (!snapshot(p))
      return false;
    p["name"] = name;
    p["scope"] = scope;
    const auto bytes = QJsonDocument::fromVariant(p).toJson(QJsonDocument::Compact);
    QSaveFile out(file(p));
    return out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit();
  }

  QList<QVariantMap> pending() const {
    QList<QVariantMap> result;
    if (directory.isEmpty())
      return result;
    const QDir dir(directory);
    for (const auto &entry : dir.entryInfoList({"*.json"}, QDir::Files | QDir::NoSymLinks, QDir::Time)) {
      QFile source(entry.filePath());
      if (!source.open(QIODevice::ReadOnly))
        continue;
      auto p = QJsonDocument::fromJson(source.readAll()).object().toVariantMap();
      if (p.take("scope").toString() != scope || !validId(p["job_id"].toString()) ||
          entry.filePath() != file(p) || !snapshot(p))
        continue;
      p["queue"] = true;
      p["workdir"] = QFileInfo(p["input"].toString()).absolutePath();
      p["status"] = "Disconnected";
      p["reason"] = "已找回提交编号，请重新连接核实服务器状态";
      result.append(p);
    }
    return result;
  }

  // Only retire records included in the successfully written document.
  static void saved(const QString &path, const ProjectData &data) {
    const JobJournal journal(path, data.workspace_id,
                             data.native_workflow.value("project_uuid").toString());
    if (journal.directory.isEmpty())
      return;
    for (const auto &entry : data.model_entries)
      if (entry.kind == "Jobs" && entry.params.value("queue").toBool() &&
          validId(entry.params.value("job_id").toString()))
        QFile::remove(journal.file(entry.params));
    for (const auto &model : data.inactive_models)
      saved(path, model);
    QDir().rmdir(journal.directory);
  }
};
} // namespace gmp::monitor
