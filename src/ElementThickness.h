#pragma once
#include <QLocale>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QVariantMap>
#include <cmath>
#include <stdexcept>

namespace gmp::element_thickness {
using Fields = QMap<QString, QVariantMap>;
inline bool validName(const QString &name) {
  static const QRegularExpression label("^[A-Za-z_][A-Za-z_0-9.-]{0,79}$");
  return label.match(name).hasMatch();
}
inline bool positive(double t) { return std::isfinite(t) && t > 0; }
inline QString option(const QVariantMap &data) {
  if (!data.contains("element_thickness"))
    return {};
  auto name = data.value("element_thickness").toMap().value("name").toString();
  return (data.value("type") == "MembraneSection" ? ", membrane thickness="
                                                  : ", shell thickness=") +
         name;
}
// Shared fields have one definition in the deck regardless of how many
// sections reference them. A blank override inherits the required default.
inline QString collectField(const QVariantMap &field, Fields &fields) {
  auto name = field.value("name").toString();
  if (!validName(name))
    return "离散场名称无效";
  if (!positive(field.value("default").toDouble()))
    return "单元分布需要有限正数作为默认厚度";
  auto overrides = field.value("overrides").toMap();
  if (!field.value("overrides").canConvert<QVariantMap>())
    return "单元分布缺少覆盖表";
  for (auto it = overrides.cbegin(); it != overrides.cend(); ++it) {
    int id = it.key().toInt();
    if (id <= 0 || QString::number(id) != it.key() ||
        !positive(it.value().toDouble()))
      return "单元编号或厚度无效 · " + it.key();
  }
  const auto key = name.toUpper();
  if (fields.contains(key) && fields.value(key) != field)
    return "同名离散场定义冲突 · " + name;
  fields.insert(key, field);
  return {};
}
inline QString collect(const QVariantMap &section, Fields &fields) {
  if (section.contains("element_thickness")) {
    if (section.contains("nodal_thickness") ||
        (section.value("type") != "ShellSection" &&
         section.value("type") != "MembraneSection"))
      return "单元厚度仅适用于壳与膜，不能同时指定节点厚度";
    auto error =
        collectField(section.value("element_thickness").toMap(), fields);
    if (!error.isEmpty())
      return error;
  }
  int i = 0;
  for (const auto &row : section.value("plies").toList()) {
    ++i;
    const auto ply = row.toMap();
    if (!ply.contains("element_thickness"))
      continue;
    const auto field = ply.value("element_thickness").toMap();
    auto prefix = QString("第 %1 层 · ").arg(i);
    if (section.value("symmetric").toBool())
      return prefix + "分布厚度不能与对称铺层同时使用";
    auto error = collectField(field, fields);
    if (!error.isEmpty())
      return prefix + error;
    if (field.value("default").toDouble() != ply.value("thickness").toDouble())
      return prefix + "层厚与分布默认值不一致";
  }
  return {};
}
inline QString key(const QVariantMap &item) {
  return item.value("element_thickness")
      .toMap()
      .value("name")
      .toString()
      .toUpper();
}
inline bool variablePlies(const QVariantList &rows) {
  for (const auto &row : rows)
    if (row.toMap().contains("element_thickness"))
      return true;
  return false;
}
inline double at(const QVariantMap &item, const QString &id) {
  const auto field = item.value("element_thickness").toMap();
  return field.value("overrides")
      .toMap()
      .value(id, field.value("default", item.value("thickness")))
      .toDouble();
}
// Only redistribute the layer weights after evaluating each field at the
// same element. A nodal total is supplied by the selected element/node pair.
inline QList<double> localPlies(const QVariantList &rows,
                                const QString &element, double height = 0) {
  QList<double> values;
  double sum = 0;
  for (auto row : rows) {
    const auto x = at(row.toMap(), element);
    if (!positive(x))
      return {};
    sum += x;
    values << x;
  }
  if (!positive(sum))
    return {};
  if (height > 0)
    for (auto &x : values) {
      x = x / sum * height;
      if (!positive(x))
        return {};
    }
  return values;
}
// Commit shared field updates together, including the nominal thickness
// cached on affected plies and sections.
inline QVariantMap updatedReferences(const QVariantMap &data,
                                     const Fields &changes) {
  QVariantMap delta;
  const auto name = key(data);
  if (changes.contains(name) &&
      changes.value(name) != data.value("element_thickness").toMap())
    delta["element_thickness"] = changes.value(name);
  auto rows = data.value("plies").toList();
  bool dirty = false;
  double total = 0;
  for (auto &row : rows) {
    auto ply = row.toMap();
    auto k = key(ply);
    if (changes.contains(k) &&
        changes.value(k) != ply.value("element_thickness").toMap()) {
      const auto field = changes.value(k);
      ply["element_thickness"] = field;
      ply["thickness"] = field.value("default");
      row = ply;
      dirty = true;
    }
    total += ply.value("thickness").toDouble();
  }
  if (dirty) {
    delta["plies"] = rows;
    delta["thickness"] = total;
  }
  return delta;
}
inline QStringList cards(const Fields &fields) {
  QStringList out;
  if (fields.isEmpty())
    return out;
  out << "*Distribution Table, name=GMP_ThicknessLength" << "LENGTH";
  auto number = [](double v) {
    return QString::number(v, 'g', QLocale::FloatingPointShortest);
  };
  for (const auto &f : fields) {
    out << "*Distribution, name=" + f.value("name").toString() +
               ", location=ELEMENT, table=GMP_ThicknessLength"
        << ", " + number(f.value("default").toDouble());
    QMap<int, double> ordered;
    const auto values = f.value("overrides").toMap();
    for (auto it = values.cbegin(); it != values.cend(); ++it)
      ordered.insert(it.key().toInt(), it.value().toDouble());
    for (auto it = ordered.cbegin(); it != ordered.cend(); ++it)
      out << QString::number(it.key()) + ", " + number(it.value());
  }
  return out;
}
struct Definition {
  QString name, table;
  double fallback = 0;
  QList<QPair<QString, double>> entries;
  QVariantMap resolve(const QMap<QString, QSet<int>> &sets,
                      const QMap<int, QList<int>> &elements) const {
    QVariantMap overrides;
    for (const auto &entry : entries) {
      bool ok = false;
      int id = entry.first.toInt(&ok);
      auto ids = ok ? QSet<int>{id} : sets.value("E:" + entry.first);
      if (ids.isEmpty())
        throw std::runtime_error(
            ("离散场 " + name + " 缺少单元集 " + entry.first).toStdString());
      for (auto label : ids) {
        if (!elements.contains(label))
          throw std::runtime_error(
              ("离散场 " + name + " 缺少单元 " + QString::number(label))
                  .toStdString());
        overrides[QString::number(label)] = entry.second;
      }
    }
    return {{"name", name}, {"default", fallback}, {"overrides", overrides}};
  }
};
} // namespace gmp::element_thickness
