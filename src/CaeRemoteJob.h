#pragma once
#include "gmp/SimClient.h"
#include "CaeJobLogStream.h"
#include <QElapsedTimer>
#include <QTemporaryDir>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTimer>
#include <functional>

namespace gmp {
// One client per submission. Closing the monitor must not interrupt polling.
// A disconnected client can reattach by job id without submitting again.
class CaeRemoteJob final : public QObject {
  SimClient client;
  QDir folder;
  QString id, finalState;
  monitor::LogStream stream;
  // Independent of final downloads. Destruction closes the snapshot client
  // before removing its staging directory, including on detach.
  QTemporaryDir staging;
  SimClient snapshots;
  QElapsedTimer retrySnapshot, checkpointTime;
  void checkpointMonitor() {
    if (!checkpointTime.isValid() || checkpointTime.elapsed() >= 2000) {
      stream.saveMonitor(folder, id);
      checkpointTime.start();
    }
  }
  QString syncMessage;
  quint64 revision = 0;
  struct Artifact {
    QString path, key;
    qint64 size;
  };
  QList<Artifact> pending;
  QVariantMap files;
  using Report = std::function<void(QVariantMap, bool)>;
  Report report;
  int errors = 0;
  bool done = false, cancelling = false, fetchingLog = false;
  bool cached = false;

  void finish(QString state, QString reason = {}) {
    if (done)
      return;
    done = true;
    if (state == "Disconnected") {
      files["state"] = QString();
      // On a second outage before any reply, keep the original saved file.
      if (!cached && !files.contains("log") && !stream.visible().isEmpty()) {
        const auto path = stream.saveMonitor(folder, id);
        if (path.isEmpty())
          reason += " · 无法保存监控记录";
        else
          files["log"] = path;
      }
    } else if (!files.contains("log")) {
      // Never promote a cached monitoring window to a final solver log.
      files["log"] = QString();
    }
    files["status"] = state;
    files["reason"] = reason;
    report(files, true);
    deleteLater();
  }
  void poll() {
    if (!done)
      client.fetch_job(id);
  }
  void nextFile() {
    if (pending.isEmpty()) {
      finish(finalState, files["reason"].toString());
      return;
    }
    const auto &file = pending.first();
    client.download_job_file(id, file.path,
                             folder.filePath(QFileInfo(file.path).fileName()), file.size);
  }

public:
  void detach() {
    if (!id.isEmpty() && !done && finalState.isEmpty()) {
      client.disconnect(this);
      finish("Disconnected",
             "监控已断开 · 服务器作业未终止，可按原编号重新连接");
    }
  }
  void cancel() {
    if (!canCancel())
      return;
    cancelling = true;
    report({{"reason", "终止请求发送中…"}}, false);
    client.cancel_job(id);
  }
  bool canCancel() const {
    return !done && !cancelling && !id.isEmpty() && finalState.isEmpty();
  }
  QString liveLog() const { return stream.visible(); }
  QString progressLog() const { return stream.records(); }
  QString logStatus() const { return syncMessage; }
  bool usingCache() const { return cached; }
  quint64 logRevision() const { return revision; }
  CaeRemoteJob(QObject *parent, const QVariantMap &p, Report onChange)
      : QObject(parent),
        folder(QFileInfo(p.value("input").toString()).absoluteDir()),
        id(p.value("job_id").toString()), report(std::move(onChange)) {
    cached = stream.loadMonitor(monitor::LogStream::monitorPath(folder, id), id) ||
             stream.loadMonitor(p.value("log").toString(), id);
    client.set_base_url(p.value("server").toString());
    snapshots.set_base_url(p.value("server").toString());
    connect(&snapshots, &SimClient::job_file_downloaded, this,
            [this](bool ok, QString dest, QString, QString) {
              fetchingLog = false;
              if (done || !finalState.isEmpty())
                return;
              if (ok && stream.restore(dest)) {
                cached = false;
                syncMessage = "历史已补齐";
                retrySnapshot.invalidate();
                checkpointMonitor();
              } else {
                syncMessage = "进度待补齐";
                retrySnapshot.start();
              }
              QFile::remove(dest);
              ++revision;
            });
    connect(&client, &SimClient::submit_finished, this,
            [this](bool ok, QJsonObject body, QString error) {
              id = body["job_id"].toString();
              if (!ok || id.isEmpty()) {
                finish("Failed", error.isEmpty()
                                     ? "服务器未返回作业编号，请核对队列"
                                     : error);
                return;
              }
              report({{"job_id", id}, {"status", "Submitted"}}, false);
              QTimer::singleShot(750, this, [this] { poll(); });
            });
    connect(&client, &SimClient::job_cancel_finished, this,
            [this](bool ok, QJsonObject, QString error) {
              if (done || !finalState.isEmpty())
                return;
              cancelling = ok;
              report({{"reason",
                       ok ? QString("终止请求已发送，等待服务器确认") : error}},
                     false);
            });
    connect(&client, &SimClient::job_log_fetched, this,
            [this](bool ok, QString log, QString) {
              fetchingLog = false;
              if (done || !finalState.isEmpty())
                return;
              if (!ok) {
                syncMessage = "日志更新失败";
                return;
              }
              // Never splice a new connection into a stale window. If the
              // tail is full, require a new snapshot before resuming.
              monitor::LogStream fresh;
              if (!(cached && log.trimmed().isEmpty()) &&
                  (cached ? fresh : stream).accept(std::move(log))) {
                if (cached) {
                  stream = std::move(fresh);
                  cached = false;
                  syncMessage = "历史已补齐";
                  ++revision;
                } else if (syncMessage != "历史已补齐")
                  syncMessage.clear();
                checkpointMonitor();
                return;
              }
              if (retrySnapshot.isValid() && retrySnapshot.elapsed() < 5000)
                return;
              if (!staging.isValid()) {
                syncMessage = "进度待补齐";
                return;
              }
              syncMessage = "正在补齐历史";
              fetchingLog = true;
              snapshots.download_job_file(id, "logs/solve.log", staging.filePath("live.log"));
            });
    connect(&client, &SimClient::job_fetched, this,
            [this](bool ok, QJsonObject body, QString error) {
              if (!ok || body["job_id"].toString() != id) {
                auto why = error.isEmpty() ? QString("作业编号不匹配") : error;
                if (++errors >= 3) {
                  finish(
                      "Disconnected",
                      QString(
                          "监控中断 · 请按原编号重新连接，核实服务器状态 · %1")
                          .arg(why));
                  return;
                }
                report({{"reason", QString("查询失败 %1/3 · 正在重试 · %2")
                                       .arg(errors)
                                       .arg(why)}},
                       false);
              } else {
                if (errors)
                  report({{"reason", cancelling ? "正在等待终止确认" : ""}},
                         false);
                errors = 0;
                auto state = body["state"].toString();
                if (state == "succeeded" || state == "failed" ||
                    state == "cancelled" || state == "canceled") {
                  finalState = state == "succeeded" ? "Completed"
                               : state == "failed"  ? "Failed"
                                                    : "Terminated";
                  auto failure = body["failure"].toObject();
                  if (!failure.isEmpty())
                    files["reason"] = (failure["code"].toString() + "  " +
                                       failure["message"].toString())
                                          .trimmed()
                                          .left(240);
                  files["solver_id"] =
                      body["solver_identity"].toObject()["id"].toString();
                  report({{"status", "Downloading"}, {"state", state}}, false);
                  client.fetch_job_files(id);
                  return;
                }
                report(
                    {{"status", state == "running" ? "Running" : "Submitted"},
                     {"state", state}},
                    false);
                // A slow request must not arrive after a newer one and
                // roll progress backwards. Poll job status independently.
                if (!fetchingLog) {
                  fetchingLog = true;
                  client.fetch_job_log(id, monitor::LogStream::limit);
                }
              }
              QTimer::singleShot(750, this, [this] { poll(); });
            });
    connect(&client, &SimClient::job_files_fetched, this,
            [this](bool ok, QJsonObject body, QString error) {
              if (!ok || body["job_id"].toString() != id) {
                finish("Disconnected",
                       error.isEmpty() ? "文件清单不匹配" : error);
                return;
              }
              QMap<QString, Artifact> selected;
              for (auto item : body["files"].toArray()) {
                auto entry = item.toObject();
                auto path = entry["path"].toString(),
                     base = QFileInfo(path).fileName();
                QString key;
                if (path == "logs/solve.log" || path == "logs/agent.log")
                  key = "log";
                else if (finalState == "Completed" && path == "input/" + base &&
                         base.contains(QRegularExpression(
                             "^model_[a-zA-Z0-9_.-]+[.](csv|e|exo)$")) &&
                         !base.contains('\\') && !base.contains(':'))
                  key = base.endsWith(".csv") ? "csv" : "exodus";
                if (key.isEmpty())
                  continue;
                if (!selected.contains(key) || base == "solve.log" ||
                    base == "model_field_exodus.e" ||
                    base == "model_history_csv.csv" || base == "model_out.e" ||
                    base == "model_out.csv")
                  selected[key] = {path, key, entry["size"].toInteger(-1)};
              }
              pending = selected.values();
              nextFile();
            });
    connect(&client, &SimClient::job_file_downloaded, this,
            [this](bool ok, QString dest, QString path, QString error) {
              auto file = pending.takeFirst();
              if (!ok || path != file.path ||
                  QFileInfo(dest).size() != file.size) {
                finish("Disconnected",
                       error.isEmpty() ? "文件大小不匹配，请重新获取" : error);
                return;
              }
              files[file.key] = dest;
              nextFile();
            });
  }
  void start() {
    if (id.isEmpty())
      client.submit_snapshot(folder.path(), "gmp-cae");
    else
      poll();
  }
};
} // namespace gmp
