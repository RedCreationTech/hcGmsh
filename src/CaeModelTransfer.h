#pragma once
#include "gmp/ModelSession.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QUuid>

namespace gmp {
// Plan by kind and name, commit as one ModelSession transaction. Never use a
// same-named definition in another model without checking its contents.
struct CaeModelTransfer {
  using Entry = ProjectModelEntry;
  static QString key(QString kind, QString name) { return kind + "/" + name; }
  static QString key(const Entry &e) { return key(e.kind, e.name); }
  static const QMap<QString, QString> &links() {
    static const QMap<QString, QString> refs{
        {"material", "Materials"},    {"part", "Parts"},
        {"feature", "Features"},      {"sketch", "Sketches"},
        {"path_sketch", "Sketches"},  {"parent_feature", "Features"},
        {"temperature", "Variables"}, {"region_section", "Sections"}};
    return refs;
  }
  QList<ModelEdit> edits;
  QStringList dependencies, conflicts;
  QString error;
  QMap<QString, QString> files;
  bool plan(const ProjectData &from, const ProjectData &to,
            const QSet<QString> &explicitKeys, QString prefix) {
    if (explicitKeys.empty())
      return false;
    QHash<QString, Entry> source, destination;
    for (const auto &e : from.model_entries)
      source.insert(key(e), e);
    for (const auto &e : to.model_entries)
      destination.insert(key(e), e);
    QSet<QString> wanted = explicitKeys;
    QStringList queue = explicitKeys.values();
    for (int i = 0; i < queue.size(); ++i) {
      auto entry = source.value(queue[i]);
      if (entry.name.isEmpty() || !entry.parent_id.isEmpty()) {
        error = "来源对象缺失或为嵌套对象，无法独立复制 · " + queue[i];
        return false;
      }
      auto add = [&](QString ref) {
        if (!wanted.contains(ref)) {
          wanted.insert(ref);
          queue.append(ref);
          dependencies.append(ref);
        }
      };
      if (entry.kind == "Features")
        for (const auto &parent : entry.params.value("additional_parents").toStringList())
          add(key("Features", parent));
      if (entry.kind == "Parts")
        for (const auto &child : from.model_entries)
          if (child.kind == "Features" &&
              child.params.value("part") == entry.name)
            add(key(child));
      for (auto it = entry.params.cbegin(); it != entry.params.cend(); ++it) {
        QString value = it.value().toString();
        if (value.isEmpty())
          continue;
        if (it.key().startsWith("unresolved_") ||
            (it.key().endsWith("_id") && !QUuid(value).isNull())) {
          error =
              "请先修复引用或使用整模型复制 · " + queue[i] + " / " + it.key();
          return false;
        }
        if (!links().contains(it.key()))
          continue;
        QString ref = key(links().value(it.key()), value);
        if ((it.key() == "temperature" || it.key() == "region_section") &&
            !source.contains(ref))
          continue;
        add(ref);
      }
    }
    for (const auto &entry : from.model_entries) {
      auto k = key(entry);
      if (!wanted.contains(k))
        continue;
      ModelEdit edit;
      edit.kind = entry.kind;
      edit.name = prefix + entry.name;
      edit.params = entry.params;
      edit.status = entry.status;
      for (auto it = links().cbegin(); it != links().cend(); ++it) {
        QString value = edit.params.value(it.key()).toString();
        if (wanted.contains(key(it.value(), value)))
          edit.params[it.key()] = prefix + value;
      }
      if (entry.kind == "Features") {
        auto parents = edit.params.value("additional_parents").toStringList();
        for (auto &parent : parents)
          parent.prepend(prefix);
        if (!parents.isEmpty())
          edit.params["additional_parents"] = parents;
      }
      auto target = key(entry.kind, edit.name);
      if (destination.contains(target)) {
        if (!explicitKeys.contains(k) &&
            destination.value(target).params == edit.params)
          continue;
        conflicts.append(target);
      }
      edits.append(edit);
    }
    if (!conflicts.empty()) {
      error = "目标重名 · " + conflicts.join("、") +
              "。请填写前缀，原对象不会被覆盖。";
      return false;
    }
    return !edits.empty();
  }
  bool stage(const QString &dir) {
    for (auto &edit : edits) {
      for (auto field : {"brep", "mesh"}) {
        auto file = edit.params.value(field).toString();
        if (file.isEmpty() ||
            (QString(field) == "mesh" && !QFileInfo(file).isFile() &&
             QFileInfo(file).suffix().isEmpty()))
          continue;
        if (!files.contains(file)) {
          auto target = dir + "/" +
                        QUuid::createUuid().toString(QUuid::WithoutBraces) +
                        "-" + QFileInfo(file).fileName();
          if (!QDir().mkpath(dir) || !QFile::copy(file, target)) {
            error = "源文件不可用或目标不可写 · " + QFileInfo(file).fileName();
            return false;
          }
          files.insert(file, target);
        }
        edit.params[field] = files.value(file);
      }
    }
    return true;
  }
  void discard() const {
    for (auto f : files)
      QFile::remove(f);
  }
};
} // namespace gmp
