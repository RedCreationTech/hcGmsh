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
inline QString collect(const QVariantMap &section, Fields &fields) {
  if (!section.contains("element_thickness"))
    return {};
  if (section.contains("nodal_thickness") ||
      (section.value("type") != "ShellSection" &&
       section.value("type") != "MembraneSection"))
    return "单元厚度仅适用于壳与膜，不能同时指定节点厚度";
  auto field = section.value("element_thickness").toMap();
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
