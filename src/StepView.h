#pragma once
#include "gmp/ProjectStore.h"
#include <QJsonDocument>

namespace gmp::step_view {
// Only the UI needs the propagation history. Never pass UI keys to MOOSE.
inline QString key(const QVariantMap &p) {
  return p.value("_cae_request").toString();
}
inline QVariantMap changes(const QVariantMap &p) {
  return QJsonDocument::fromJson(p.value("_cae_updates").toString().toUtf8())
      .toVariant()
      .toMap();
}
inline void setChanges(QVariantMap &p, const QVariantMap &m) {
  p["_cae_updates"] = QString::fromUtf8(
      QJsonDocument::fromVariant(m).toJson(QJsonDocument::Compact));
}
inline QVariantMap at(QVariantMap p, const QStringList &steps, QString step,
                      QString *state = nullptr) {
  auto start = p.value("_cae_start", "Initial").toString();
  auto updates = changes(p);
  QString status = "未创建";
  bool on = false;
  for (auto id : steps) {
    if (id == start) {
      on = true;
      status = "已创建";
    } else if (status != "未创建") {
      auto delta = updates.value(id).toMap();
      if (delta.contains("_active"))
        on = delta.take("_active").toBool();
      for (const auto &k : delta.keys())
        if (delta[k].isNull())
          p.remove(k);
        else
          p[k] = delta[k];
      status = !on ? "已停用" : delta.empty() ? "已传递" : "已修改";
    }
    if (id == step)
      break;
  }
  if (state)
    *state = status;
  if (!on)
    return {};
  for (auto k : p.keys())
    if (k.startsWith("_cae_"))
      p.remove(k);
  return p;
}
inline QList<ProjectModelEntry> project(const QList<ProjectModelEntry> &entries,
                                        QStringList *issues = nullptr) {
  QStringList steps{"Initial"}, active;
  bool managed = false;
  for (const auto &e : entries)
    if (e.kind == "Steps") {
      steps << e.id;
      if (!e.params.value("_cae_disabled").toBool())
        active << e.id;
      managed |= e.params.contains("_cae_disabled");
    }
  if (issues && managed && active.size() != 1)
    *issues << "当前求解器只接受一个活动分析步，请恢复一个步骤或抑制其余步骤。";
  QList<ProjectModelEntry> result;
  int histories = 0, fields = 0;
  for (auto e : entries) {
    if (e.kind == "Steps") {
      if (e.params.take("_cae_disabled").toBool())
        continue;
    }
    if (e.params.contains("_cae_start")) {
      auto origin = e.params.value("_cae_start").toString();
      if (issues && !steps.contains(origin))
        *issues << e.name + " 的创建步已删除，请重新指定。";
      auto role = key(e.params);
      e.params = at(e.params, steps, active.value(0, "Initial"));
      if (e.params.isEmpty())
        continue;
      if (role == "history")
        ++histories;
      if (role == "field")
        ++fields;
    }
    result << e;
  }
  if (issues && (histories > 1 || fields > 1))
    *issues
        << "当前输出映射只支持一组活动场输出和一组历史输出，请停用多余请求。";
  return result;
}
} // namespace gmp::step_view
