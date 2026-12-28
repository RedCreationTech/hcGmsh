#pragma once
#include "ElementThickness.h"
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QVariantMap>
#include <cmath>

namespace gmp::shell_plies {
// A general shell is integrated before the analysis. Its ply field 2 is
// reserved, not a request for zero integration points.
inline bool before(const QVariantMap &data) {
  return data.value("integration_method") == "BEFORE_ANALYSIS";
}
struct Idealization {
  QString id, label, keyword;
};
inline const QList<Idealization> &idealizations() {
  static const QList<Idealization> choices{
      {"NO_IDEALIZATION", "无理想化", ""},
      {"SMEAR_ALL_LAYERS", "铺层均化", "SMEAR ALL LAYERS"},
      {"MEMBRANE", "仅膜", "MEMBRANE ONLY"},
      {"BENDING", "仅弯曲", "BENDING ONLY"}};
  return choices;
}
inline QString idealLabel(const QString &id) {
  for (const auto &choice : idealizations())
    if (choice.id == id)
      return choice.label;
  return {};
}
inline QString generalOption(const QVariantMap &data) {
  const auto id = data.value("idealization").toString();
  for (const auto &choice : idealizations())
    if (choice.id == id && !choice.keyword.isEmpty())
      return ", " + choice.keyword;
  return {};
}
inline QString nodalOption(const QVariantMap &data) {
  return data.contains("nodal_thickness") ? ", nodal thickness" : "";
}
// Abaqus assigns thickness once per node, even across section boundaries.
inline QString mergeNodal(const QVariantMap &data, QMap<int, double> &field) {
  if (!data.contains("nodal_thickness"))
    return {};
  const auto map = data.value("nodal_thickness").toMap();
  if (map.isEmpty() || (data.value("type") != "ShellSection" &&
                        data.value("type") != "MembraneSection"))
    return "节点厚度需要壳或膜截面的非空离散场";
  for (auto it = map.cbegin(); it != map.cend(); ++it) {
    const auto id = it.key().toInt();
    const double x = it.value().toDouble();
    if (id <= 0 || QString::number(id) != it.key() || !(x > 0) ||
        !std::isfinite(x))
      return "节点编号和厚度均须为正 · " + it.key();
    if (field.contains(id) && field.value(id) != x)
      return "共享节点的厚度不一致 · " + it.key();
    field[id] = x;
  }
  return {};
}
inline QStringList nodalCards(const QMap<int, double> &field) {
  QStringList result;
  if (!field.isEmpty())
    result << "*Nodal Thickness";
  for (auto it = field.cbegin(); it != field.cend(); ++it)
    result << QString::number(it.key()) + ", " +
                  QString::number(it.value(), 'g',
                                  QLocale::FloatingPointShortest);
  return result;
}
inline QString methodError(const QVariantMap &data) {
  if (!before(data))
    return {};
  if (data.value("type") != "ShellSection" ||
      data.contains("section_integration") ||
      data.contains("integration_points"))
    return "分析前积分只适用于壳截面，不能设置厚度积分点";
  const auto id = data.value("idealization").toString();
  if (idealLabel(id).isEmpty() ||
      (id == "SMEAR_ALL_LAYERS" && !data.contains("plies")))
    return "截面理想化选项无效";
  return {};
}
inline bool linearElastic(const QVariantMap &material) {
  auto behavior = material.value("cae_behavior").toMap();
  behavior.remove("density");
  return material.value("type") == "ComputeIsotropicElasticityTensor" &&
         behavior.isEmpty();
}
// Rows are in input order (negative normal to positive normal). A symmetric
// stack stores only the entered half. The reversed half includes its last ply.
inline bool validCount(int count, bool gauss, bool composite) {
  if (gauss)
    return count >= (composite ? 1 : 2) && count <= (composite ? 7 : 15);
  return count >= (composite ? 1 : 3) && count <= 99 && count % 2;
}
inline QStringList materials(const QVariantMap &data) {
  if (!data.contains("plies"))
    return {data.value("material").toString()};
  QStringList result;
  for (const auto &row : data.value("plies").toList()) {
    auto name = row.toMap().value("material").toString();
    if (!result.contains(name))
      result << name;
  }
  return result;
}
inline QString validate(const QVariantMap &data, double &total) {
  const auto plies = data.value("plies").toList();
  const auto rule = data.value("section_integration").toString();
  const bool gauss = rule == "GAUSS";
  auto method = methodError(data);
  if (!method.isEmpty())
    return method;
  if (!before(data) && !gauss && rule != "SIMPSON")
    return "厚度积分规则无效";
  if (plies.isEmpty())
    return "请至少输入一层";
  element_thickness::Fields fields;
  auto fieldError = element_thickness::collect(data, fields);
  if (!fieldError.isEmpty())
    return fieldError;
  const bool symmetric = data.value("symmetric").toBool();
  const auto layup = data.value("layup").toString();
  static const QRegularExpression label("^[\\p{L}_][\\p{L}\\p{N}_ .-]{0,79}$");
  if (!layup.isEmpty() && !label.match(layup).hasMatch())
    return "铺层名称无效";
  QSet<QString> names;
  total = 0;
  for (int i = 0; i < plies.size(); ++i) {
    auto p = plies.at(i).toMap();
    auto prefix = QString("第 %1 层 · ").arg(i + 1);
    const auto name = p.value("name").toString();
    if (p.value("material").toString().trimmed().isEmpty())
      return prefix + "请选择材料";
    bool ok = false;
    const double thickness = p.value("thickness").toDouble(&ok);
    if (!ok || !std::isfinite(thickness) || thickness <= 0)
      return prefix + "厚度必须是有限正数";
    total += thickness * (symmetric ? 2 : 1);
    if (!std::isfinite(total))
      return prefix + "总厚度超限";
    const auto angle = p.value("angle").toDouble(&ok);
    if (!ok || !std::isfinite(angle))
      return prefix + "请输入有限角度，或选择旋转角分布";
    if (before(data)) {
      if (p.contains("integration_points"))
        return prefix + "分析前积分不接受层积分点";
    } else {
      const auto count = p.value("integration_points").toString().toInt(&ok);
      if (!ok || !validCount(count, gauss, true))
        return prefix + (gauss ? "高斯积分点数须为 1 至 7"
                               : "辛普森积分点数须为 1 至 99 的奇数");
    }
    if (name.isEmpty() && layup.isEmpty())
      continue;
    if (!label.match(name).hasMatch())
      return prefix + "请填写有效的层名";
    const auto key = name.toUpper();
    if (names.contains(key) || (symmetric && names.contains("SYM_" + key)))
      return prefix + "层名与已有层或对称层重复";
    names << key;
    if (symmetric)
      names << "SYM_" + key;
  }
  return {};
}
inline QStringList keywords(const QVariantMap &data, const QString &group,
                            const QString &orientation = {}) {
  const auto number = [](const QVariant &x) {
    return QString::number(x.toDouble(), 'g', QLocale::FloatingPointShortest);
  };
  auto line = (before(data) ? "*Shell General Section, elset="
                            : "*Shell Section, elset=") +
              group + ", composite" + orientation + nodalOption(data) +
              element_thickness::option(data);
  if (before(data))
    line += generalOption(data);
  if (data.value("symmetric").toBool())
    line += ", symmetric";
  if (data.value("section_integration") == "GAUSS")
    line += ", section integration=GAUSS";
  if (!data.value("layup").toString().isEmpty())
    line += ", layup=" + data.value("layup").toString();
  QStringList result{line};
  for (const auto &row : data.value("plies").toList()) {
    auto p = row.toMap();
    const auto field = p.value("element_thickness").toMap();
    QStringList fields{
        field.empty() ? number(p["thickness"]) : field.value("name").toString(),
        before(data) ? QString() : p["integration_points"].toString(),
        p["material"].toString(),
        p.contains("element_angle")
            ? p.value("element_angle").toMap().value("name").toString()
            : number(p["angle"])};
    if (!p["name"].toString().isEmpty())
      fields << p["name"].toString();
    result << fields.join(", ");
  }
  return result;
}
} // namespace gmp::shell_plies
