#pragma once

#include "gmp/ProjectStore.h"
#include <QJsonDocument>
#include <QMap>
#include <cmath>

namespace gmp::contact {
using Properties = QMap<QString, ProjectModelEntry>;

inline Properties index(const QList<ProjectModelEntry> &entries) {
  Properties result;
  for (const auto &entry : entries)
    if (entry.kind == "InteractionProperties" && !entry.id.isEmpty())
      result.insert(entry.id, entry);
  return result;
}

// Suppression and step deactivation must not make a reference disposable.
inline bool references(const QVariantMap &pair, const QString &id) {
  if (id.isEmpty())
    return false;
  if (pair.value("contact_property_id").toString() == id)
    return true;
  const auto updates = QJsonDocument::fromJson(
      pair.value("_cae_updates").toString().toUtf8()).toVariant().toMap();
  for (const auto &change : updates)
    if (change.toMap().value("contact_property_id").toString() == id)
      return true;
  return false;
}

// Resolve on a copy *after* applying step overrides. Never send the UUID or
// dormant penalty settings to the solver, or cache the law on linked pairs.
inline bool resolve(QVariantMap &pair, const Properties &definitions) {
  const auto id = pair.value("contact_property_id").toString();
  if (id.isEmpty())
    return true;
  const auto p = definitions.value(id).params;
  const auto law = p.value("model").toString();
  const auto method = p.value("formulation").toString();
  bool ok = false;
  const double mu = p.value("friction_coefficient").toDouble(&ok);
  if (p.value("type") != "ContactProperty" ||
      (method != "kinematic" && method != "penalty") ||
      (law != "frictionless" &&
       (law != "coulomb" || !ok || !std::isfinite(mu) || mu < 0.)))
    return false;
  pair.remove("contact_property_id");
  pair["model"] = law;
  pair["formulation"] = method;
  if (law == "coulomb")
    pair["friction_coefficient"] = p.value("friction_coefficient");
  else
    pair.remove("friction_coefficient");
  if (method != "penalty") {
    pair.remove("penalty");
    pair.remove("normalize_penalty");
  }
  return true;
}
} // namespace gmp::contact
