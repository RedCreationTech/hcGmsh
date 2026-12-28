#pragma once
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QVariantMap>
#include <cmath>

namespace gmp::shell_plies {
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
  if (!gauss && rule != "SIMPSON")
    return "厚度积分规则无效";
  if (plies.isEmpty())
    return "请至少输入一层";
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
      return prefix + "请输入有限角度，暂不支持方向名或分布";
    const auto count = p.value("integration_points").toString().toInt(&ok);
    if (!ok || !validCount(count, gauss, true))
      return prefix + (gauss ? "高斯积分点数须为 1 至 7"
                             : "辛普森积分点数须为 1 至 99 的奇数");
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
  auto line = "*Shell Section, elset=" + group + ", composite" + orientation;
  if (data.value("symmetric").toBool())
    line += ", symmetric";
  if (data.value("section_integration") == "GAUSS")
    line += ", section integration=GAUSS";
  if (!data.value("layup").toString().isEmpty())
    line += ", layup=" + data.value("layup").toString();
  QStringList result{line};
  for (const auto &row : data.value("plies").toList()) {
    auto p = row.toMap();
    QStringList fields{number(p["thickness"]),
                       p["integration_points"].toString(),
                       p["material"].toString(), number(p["angle"])};
    if (!p["name"].toString().isEmpty())
      fields << p["name"].toString();
    result << fields.join(", ");
  }
  return result;
}
} // namespace gmp::shell_plies
