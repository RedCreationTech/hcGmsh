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

// Columns are stored together so a step override cannot leave a scalar law
// active alongside the pressure curve. No unparsed text reaches ParsedFunction.
inline bool hasTable(const QVariantMap &p) {
  return p.contains("friction_pressures") ||
         p.contains("friction_coefficients");
}

inline QString frictionExpression(const QVariantMap &p, bool previousPressure = false) {
  if (p.value("model") != "coulomb")
    return {};
  constexpr auto number = [](double v) { return QString::number(v, 'g', 17); };
  bool ok = false;
  if (!hasTable(p)) {
    const double mu = p.value("friction_coefficient").toString().toDouble(&ok);
    return ok && std::isfinite(mu) && mu >= 0. ? number(mu) : QString();
  }
  if (p.contains("friction_coefficient") || p.value("formulation") != "mortar")
    return {};
  auto column = [&](const char *key) {
    return p.value(key).toString().simplified().split(' ', Qt::SkipEmptyParts);
  };
  const auto x = column("friction_pressures"),
             y = column("friction_coefficients");
  if (x.size() < 2 || x.size() != y.size())
    return {};
  QString expr;
  double previous = 0., lastMu = 0.;
  for (int i = 0; i < x.size(); ++i) {
    const double pressure = x[i].toDouble(&ok);
    if (!ok || !std::isfinite(pressure) || pressure < 0. ||
        (i && pressure <= previous))
      return {};
    const double mu = y[i].toDouble(&ok);
    if (!ok || !std::isfinite(mu) || mu < 0.)
      return {};
    // x is current LM pressure, z is the saved pressure in GmpStepFriction. Clamp each ramp outside its
    // interval, keeping the first/last coefficient beyond the data range.
    if (i == 0)
      expr = number(mu);
    else
      expr += QString("+(%1)*min(1,max(0,(%4-%2)/%3))")
                  .arg(number(mu - lastMu), number(previous),
                       number(pressure - previous), previousPressure ? "z" : "x");
    previous = pressure;
    lastMu = mu;
  }
  return expr;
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
  if (p.value("type") != "ContactProperty" ||
      (method != "kinematic" && method != "penalty" && method != "mortar") ||
      (law == "frictionless" ? method == "mortar" || hasTable(p)
                             : frictionExpression(p).isEmpty()))
    return false;
  pair.remove("contact_property_id");
  pair["model"] = law;
  pair["formulation"] = method;
  for (auto key : {"friction_coefficient", "friction_pressures",
                   "friction_coefficients"}) {
    if (law == "coulomb" && p.contains(key))
      pair[key] = p.value(key);
    else
      pair.remove(key);
  }
  if (method == "mortar")
    pair.remove("tangential_tolerance");
  if (method != "penalty") {
    pair.remove("penalty");
    pair.remove("normalize_penalty");
  }
  return true;
}
} // namespace gmp::contact
