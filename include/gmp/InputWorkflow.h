#pragma once

#include "gmp/MooseInputGenerator.h"

namespace gmp {

struct InputWorkflow {
  using Generator = MooseInputGenerator;
  struct Preview {
    Generator::Output generated;
    QString text;
    QStringList errors;
  };
  static QVariantMap registration(const QVariantMap& settings, const QVariantMap& previous,
                                  qint64 revision);
  static Preview preview(const Generator::Input& model, QString source, const QVariantList& issues);
  static QString assemble(const Generator::Input& model, const Generator::Output& generated,
                          QString input);
  static QString inject_mesh_block(const QString&, const QString&, const QString& strategy = {});
  static QString upsert_block(const QString&, const QString&, const QString&);
};

}  // namespace gmp
