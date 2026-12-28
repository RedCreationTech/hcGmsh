#pragma once

#include "gmp/PropertyEditor.h"
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QTreeWidget>

namespace gmp::mesh_ui {
// Seeds and sweep paths depend on the exact geometry. Element types follow
// the feature's cell lineage, independently of Gmsh's current entity numbers.
class MeshTypeHistory {
  struct Feature {
    QString id, parent;
    QStringList groups, keys;
  };
  QMap<QString, Feature> features;
  QString part, tip;
  QMap<int, QString> cells;

  static QString id(QTreeWidgetItem *item) {
    return item->data(0, PropertyEditor::kObjectIdRole).toString();
  }
  static QVariantMap params(QTreeWidgetItem *item) {
    return item->data(0, PropertyEditor::kParamsRole).toMap();
  }
  static QStringList names(const QVariantMap &fields, const char *key) {
    return fields.value(key).toString().split(' ', Qt::SkipEmptyParts);
  }

public:
  MeshTypeHistory(QTreeWidgetItem *parts, QTreeWidgetItem *history,
                  const QString &label, const QString &source,
                  const QList<int> &volumes) {
    if (!parts || !history || volumes.isEmpty() ||
        !label.startsWith("part: ") || source.isEmpty())
      return;
    const auto name = label.mid(6);
    for (int i = 0; i < parts->childCount(); ++i) {
      auto item = parts->child(i);
      if (item->text(0) != name)
        continue;
      const auto fields = params(item);
      if (QFileInfo(source) != QFileInfo(fields.value("brep").toString()))
        return;
      const auto tags = fields.value("gmsh_volume_tags").toList();
      const auto groups = names(fields, "cell_groups");
      if (tags.size() != groups.size() || tags.size() != volumes.size())
        return;
      for (int j = 0; j < tags.size(); ++j)
        cells.insert(tags[j].toInt(), groups[j]);
      if (cells.keys() != volumes)
        return;
      tip = fields.value("feature").toString();
      part = id(item);
      break;
    }
    if (part.isEmpty())
      return;
    for (int i = 0; i < history->childCount(); ++i) {
      auto item = history->child(i);
      const auto fields = params(item);
      if (fields.value("part") != name || fields.value("suppressed").toBool())
        continue;
      Feature f{id(item), {}, names(fields, "cell_groups"), {}};
      if (fields.value("type") == "Partition") {
        f.parent = fields.value("parent_feature").toString();
        f.keys = names(fields, "partition_keys");
      }
      features.insert(item->text(0), f);
    }
    if (!features.contains(tip) || features.value(tip).id.isEmpty())
      part.clear();
  }

  QString owner() const { return part; }
  QString featureId() const { return features.value(tip).id; }

  // Save only explicitly confirmed regions. A child without an override
  // continues to resolve its parent's type after suppression and regeneration.
  void assign(QJsonObject &map, const QSet<int> &selected,
              const QMap<int, int> &orders,
              const QMap<int, int> &families) const {
    if (part.isEmpty())
      return;
    const auto &feature = features[tip];
    auto records = map.value("elementTypes").toObject();
    auto byFeature = records.value(part).toObject();
    auto values = byFeature.value(feature.id).toObject();
    for (int tag : selected) {
      const QString group = cells.value(tag);
      if (feature.groups.contains(group))
        values[group] = QJsonArray{orders.value(tag), families.value(tag)};
    }
    byFeature[feature.id] = values;
    records[part] = byFeature;
    map["elementTypes"] = records;
  }

  bool restore(const QJsonObject &map, QMap<int, int> &orders,
               QMap<int, int> &families) const {
    if (part.isEmpty())
      return false;
    const auto records =
        map.value("elementTypes").toObject().value(part).toObject();
    if (records.isEmpty())
      return false;
    bool found = false;
    for (auto it = cells.cbegin(); it != cells.cend(); ++it) {
      QString group = it.value(), current = tip;
      QSet<QString> visited;
      while (features.contains(current) && !visited.contains(current)) {
        visited.insert(current);
        const auto &feature = features[current];
        int index = feature.groups.indexOf(group);
        if (index < 0 || feature.groups.count(group) != 1)
          break;
        const auto record = records.value(feature.id).toObject().value(group);
        if (!record.isUndefined()) {
          const auto values = record.toArray();
          if (values.size() != 2)
            break;
          const int order = values.at(0).toInt(),
                    family = values.at(1).toInt(-1);
          if ((order == 1 || order == 2) && (family == 0 || family == 2)) {
            orders[it.key()] = order;
            families[it.key()] = family;
            found = true;
          }
          break;
        }
        if (feature.keys.size() != feature.groups.size() ||
            !features.contains(feature.parent))
          break;
        // PartOperations::partitionKeys uses "root" for a single solid.
        // Unsplit neighbours keep their group, split children add a suffix.
        const auto &parent = features[feature.parent];
        const auto key = feature.keys[index];
        group = key;
        if (!parent.groups.contains(group)) {
          const auto side = key.section(':', -1);
          if (side == "+" || side == "-" || side == "inside" ||
              side == "outside")
            group = key.section(':', 0, -2);
        }
        if (group == "root" && parent.groups.size() == 1)
          group = parent.groups.first();
        current = feature.parent;
      }
    }
    return found;
  }
};
} // namespace gmp::mesh_ui
