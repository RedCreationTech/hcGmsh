#pragma once

#include "gmp/MooseMappingRegistry.h"
#include "gmp/ProjectStore.h"

namespace gmp {

// A snapshot of the effective choices, shared by buffered forms and preflight.
struct FieldContext {
  QStringList materials;
  QStringList parts;
  QStringList variables;
  QStringList boundaries;
  QStringList volumes;
  bool hc = false;
  QStringList material_types;
  QStringList physics_actions;
  QStringList validate(const QString& kind, const QVariantMap& params) const;
};

struct ModelValidator {
  QString profile;
  PhysicalGroupManifest mesh;
  MooseMappingRegistry mapping{};
  QString mesh_path;
  QString displacements;
  bool supports_bcs = false;
  bool supports_contact = false;
  QMap<QString, QString> material_sources;
  QStringList material_types;
  QStringList physics_actions;
  bool native = true;
  QStringList verified_tie;
  QString tie_position_error;

  FieldContext field_context(const QList<ProjectModelEntry>& entries) const;
  QVariantList validate(const QList<ProjectModelEntry>& entries) const;
};

QString field_issue_code(const QString& reason);
QList<ProjectModelEntry> model_entries(const core::ProjectDocument& document);

}  // namespace gmp
