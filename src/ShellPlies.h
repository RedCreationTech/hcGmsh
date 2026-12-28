#pragma once
#include "ElementThickness.h"
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QVariantMap>
#include <array>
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
// A section orientation and a ply override are distinct references. Abaqus
// uses a,b,c (origin last), not two basis vectors, for rectangular systems.
using Frames = QMap<QString, QVariantMap>;
inline QString frameName(const QVariantMap &v) {
  return v.value("orientation").toMap().value("name").toString();
}
inline bool polarSystem(const QString &system) {
  return system == "CYLINDRICAL" || system == "SPHERICAL";
}
inline QString systemLabel(const QString &system) {
  if (system == "CYLINDRICAL")
    return "柱面";
  if (system == "SPHERICAL")
    return "球面";
  return "直角";
}
inline QString frameError(const QVariantMap &frame) {
  if (!element_thickness::validName(frame.value("name").toString()))
    return "请填写有效的坐标系名称";
  const auto system = frame.value("system").toString();
  const bool polar = polarSystem(system);
  if (!polar && system != "RECTANGULAR")
    return "不支持的坐标系类型";
  bool ok = false;
  auto axis = frame.value("normal_axis").toString().toInt(&ok);
  if (!ok || axis < 1 || axis > 3)
    return "请选择法向轴 1、2 或 3";
  if (!element_thickness::validScalar(frame.value("rotation"), true))
    return "旋转角必须为有限数";
  const auto values = frame.value("points").toList();
  if (values.size() != (polar ? 6 : 9))
    return polar ? "请指定极轴上的 A、B 两点" : "请指定 A、B 和原点 C";
  std::array<double, 9> points{};
  for (int i = 0; i < values.size(); ++i) {
    points[i] = values.at(i).toDouble(&ok);
    if (!ok || !std::isfinite(points[i]))
      return "坐标必须为有限数";
  }
  if (polar) {
    double length = std::hypot(points[3] - points[0], points[4] - points[1],
                               points[5] - points[2]);
    if (!std::isfinite(length) || length <= 0)
      return "极轴两点不能重合，坐标差必须有限";
    return {};
  }
  for (int i : {0, 3}) {
    for (int j = 0; j < 3; ++j)
      points[i + j] -= points[6 + j];
    const auto length = std::hypot(points[i], points[i + 1], points[i + 2]);
    if (!std::isfinite(length) || length <= 0)
      return "A、B 不能与原点 C 重合";
    for (int j = 0; j < 3; ++j)
      points[i + j] /= length;
  }
  const auto &v = points;
  if (std::hypot(v[1] * v[5] - v[2] * v[4], v[2] * v[3] - v[0] * v[5],
                 v[0] * v[4] - v[1] * v[3]) < 1e-12)
    return "A、B 和原点 C 不能共线";
  return {};
}
inline QString collectFrames(const QVariantMap &data, Frames &frames) {
  if (!data.contains("plies"))
    return {};
  auto add = [&](const QVariantMap &row) -> QString {
    if (!row.contains("orientation"))
      return {};
    const auto frame = row.value("orientation").toMap();
    auto issue = frameError(frame);
    if (!issue.isEmpty())
      return issue;
    auto key = frameName(row).toUpper();
    if (frames.contains(key) && frames.value(key) != frame)
      return "同名坐标系定义冲突 · " + key;
    frames[key] = frame;
    return {};
  };
  auto issue = add(data);
  if (!issue.isEmpty())
    return issue;
  int i = 0;
  for (auto row : data.value("plies").toList()) {
    ++i;
    auto ply = row.toMap();
    if (!ply.contains("orientation"))
      continue;
    const auto prefix = QString("第 %1 层 · ").arg(i);
    if (before(data))
      return prefix + "分析前积分请使用铺层基准方向和相对角度";
    if (ply.contains("element_angle"))
      return prefix + "命名方向与角度分布不能同时使用";
    issue = add(ply);
    if (!issue.isEmpty())
      return prefix + issue;
    if (ply.value("angle").toDouble() !=
        ply.value("orientation").toMap().value("rotation").toDouble())
      return prefix + "旋转角与命名方向不一致";
  }
  return {};
}
inline QStringList frameCards(const Frames &frames,
                              const element_thickness::Fields &scalars) {
  QStringList result;
  auto number = [](const QVariant &v) {
    return QString::number(v.toDouble(), 'g', QLocale::FloatingPointShortest);
  };
  for (auto it = frames.cbegin(); it != frames.cend(); ++it) {
    if (scalars.contains(it.key()))
      throw std::runtime_error(("方向和分布重名 · " + it.key()).toStdString());
    const auto &frame = it.value();
    QStringList xyz;
    for (const auto &x : frame.value("points").toList())
      xyz << number(x);
    result << "*Orientation, name=" + frame.value("name").toString() +
                  ", system=" + frame.value("system").toString()
           << xyz.join(", ")
           << frame.value("normal_axis").toString() + ", " +
                  number(frame.value("rotation"));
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
  Frames directions;
  auto directionIssue = collectFrames(data, directions);
  if (!directionIssue.isEmpty())
    return directionIssue;
  for (auto it = directions.cbegin(); it != directions.cend(); ++it)
    if (fields.contains(it.key()))
      return "方向和分布重名 · " + it.key();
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
  QString base = orientation;
  if (data.contains("orientation")) {
    if (!base.isEmpty())
      throw std::runtime_error("铺层方向与区域材料方向冲突");
    base = ", orientation=" + frameName(data);
  }
  auto line = (before(data) ? "*Shell General Section, elset="
                            : "*Shell Section, elset=") +
              group + ", composite" + base + nodalOption(data) +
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
        p.contains("orientation") ? frameName(p)
        : p.contains("element_angle")
            ? p.value("element_angle").toMap().value("name").toString()
            : number(p["angle"])};
    if (!p["name"].toString().isEmpty())
      fields << p["name"].toString();
    result << fields.join(", ");
  }
  return result;
}
} // namespace gmp::shell_plies
