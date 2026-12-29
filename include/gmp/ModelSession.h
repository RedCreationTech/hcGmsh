#pragma once

#include "gmp/ModelValidator.h"
#include "gmp/ProjectDocument.h"
#include "gmp/TransactionManager.h"
#include <functional>

namespace gmp {

struct ModelEdit {
  enum Action { Create, Patch, Replace, Rename, Remove, MoveStep, RestoreAssembly, ConvertPair };
  Action action = Create;
  core::ObjectId id;
  QString kind;
  QString name;
  QVariantMap params;
  core::ObjectId parent;
  int index = -1;
  QString status;
  QString alias;
  QString target_alias;
};

struct ModelChange {
  bool ok = false;
  QString code, error, field, object_id;
  QStringList changed, invalidated, references;
  QVariantMap aliases;
  bool structural = false;
  bool dry_run = false;
};

// ProjectDocument is owned by the adapter. ModelSession never keeps a second copy.
class ModelSession {
 public:
  ModelSession();
  // Optional in-memory recorder. Only successful, non-preview transactions emit.
  std::function<void(const QList<ModelEdit>&)> on_committed;
  void reset(const QVariantMap& metadata = {}, bool legacy = false);
  QVariantMap metadata() const;
  QString session_id() const { return session_; }
  QString project_uuid() const { return project_; }
  qint64 revision() const { return revision_; }
  QString mesh_token() const;
  QString guard(const QString& session, const QString& project, qint64 revision,
                bool editor_busy) const;
  void profile_changed() { ++revision_; }
  bool native() const { return native_; }

  // A draft is allowed to be incomplete (e.g. default object before its form
  // opens). A confirmed edit validates the final batch, including references.
  enum Mode { Draft, Confirm };
  ModelChange apply(core::ProjectDocument& document, core::TransactionManager& tx,
                    const QList<ModelEdit>& edits, const ModelValidator& validator,
                    Mode mode, bool dry_run = false, bool propagate = true);

 private:
  QString session_, project_;
  qint64 revision_ = 0;
  qint64 geometry_revision_ = 0;
  bool native_ = true;
};

}  // namespace gmp
