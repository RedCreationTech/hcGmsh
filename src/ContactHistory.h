#pragma once

#include "ContactFaces.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>

namespace gmp::contact {

// The contact editor saves a full patch, including unchanged face names.
// When a pair is merged those names must follow the new union, otherwise a
// later property edit silently narrows the contact back to its old faces.
struct History {
  QString start;
  QVariantMap updates;
  QString error;

  History(const QVariantMap &source, const QStringList &steps, const QStringList &labels,
          const QString &origin, bool useUnion)
      : start(origin) {
    const auto first = steps.indexOf(start);
    if (first < 0) {
      error = "找不到创建步，请重新指定";
      return;
    }
    const auto raw = source.value("_cae_updates").toString().trimmed();
    if (raw.isEmpty())
      return;
    const auto doc = QJsonDocument::fromJson(raw.toUtf8());
    if (!doc.isObject()) {
      error = "分析步修改记录无效";
      return;
    }
    const auto object = doc.object();
    for (auto it = object.begin(); it != object.end(); ++it) {
      const auto pos = steps.indexOf(it.key());
      if (pos < 0 || !it.value().isObject()) {
        error = "后续修改引用了无效的分析步或定义";
        return;
      }
      if (pos <= first) {
        error = "创建步必须早于已有修改或停用步 " + labels.value(pos);
        return;
      }
      auto delta = it.value().toObject().toVariantMap();
      if (useUnion) {
        if (delta.value("type", "Contact") != "Contact" ||
            (delta.contains("_active") && delta.value("_active").typeId() != QMetaType::Bool)) {
          error = labels.value(pos) + " 的接触类型或启停状态无效";
          return;
        }
        for (auto key : {"primary", "secondary"}) {
          if (!delta.contains(key))
            continue;
          if (faces(delta.take(key).toString()) != faces(source.value(key).toString())) {
            error = labels.value(pos) + " 已更换接触面，请先在相互作用管理器中恢复传递";
            return;
          }
        }
      }
      updates[it.key()] = delta;
    }
  }

  QString conflict(const History &other, const QStringList &steps, const QStringList &labels) const {
    if (start != other.start)
      return "创建步不同，请在创建步列选择同一步";
    for (int i = 0; i < steps.size(); ++i) {
      const auto &key = steps[i];
      if (updates.value(key) != other.updates.value(key))
        return labels.value(i) + " 的启停或修改不同，请先在相互作用管理器中统一";
    }
    return {};
  }
};
} // namespace gmp::contact
