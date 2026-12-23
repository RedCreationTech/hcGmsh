#pragma once

#include "gmp/ModelSession.h"

namespace gmp {

// A recipe of ordinary CAE model commands. No solver text or mesh files.
struct ThermalPrism {
  static QList<ModelEdit> recipe();
  static bool active(const QList<ProjectModelEntry>& entries);
  static QVariantMap geometry(const QList<ProjectModelEntry>& entries);
  static QString check(const QList<ProjectModelEntry>& entries);
};

}  // namespace gmp
