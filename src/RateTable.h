#pragma once
#include <QLocale>
#include <QVariantMap>
#include <cmath>

namespace gmp {
// Local bound on the number of dynamic columns shared by import and editors.
inline constexpr int maxMaterialFields = 256;
inline bool parseMaterialNumber(QString text, double &out) {
  bool ok;
  out = text.trimmed().toUpper().replace('D', 'E').toDouble(&ok);
  return ok && std::isfinite(out);
}
inline QString formatMaterialNumber(double v) {
  if (std::abs(v) < 9.e15 && std::floor(v) == v)
    return QString::number(qlonglong(v));
  return QString::number(v, 'g', QLocale::FloatingPointShortest);
}

// Only Chaboche K inherits the stress unit of the parent *PLASTIC card.
struct RateTable {
  QString type;
  bool temperature = false;
  int fields = 0;
  QList<QStringList> rows;
  bool empty() const { return type.isEmpty(); }
  bool johnson() const { return type == "JOHNSON COOK"; }
  bool chaboche() const { return type == "CHABOCHE"; }
  int baseWidth() const { return chaboche() ? 3 : 2; }
  bool ratios() const { return type == "YIELD RATIO"; }
  QString label() const {
    if (chaboche())
      return "Chaboche";
    return johnson() ? "Johnson-Cook" : ratios() ? "屈服比" : "幂律";
  }
  static QStringList methods(const QString &model) {
    if (model == "ISOTROPIC")
      return {"POWER LAW", "YIELD RATIO", "JOHNSON COOK"};
    if (model == "COMBINED")
      return {"POWER LAW", "YIELD RATIO"};
    if (model == "JOHNSON COOK")
      return {"JOHNSON COOK"};
    return {};
  }
  QString optionsError(const QString &model, bool direct) const {
    if (empty())
      return {};
    if (chaboche() ? (model != "ISOTROPIC" && model != "COMBINED")
                   : !methods(model).contains(type))
      return "该硬化模型不支持此应变率子选项";
    if (direct)
      return "不能同时使用分速率曲线和应变率子选项";
    if (fields < 0 || fields > maxMaterialFields)
      return QString("应变率场变量个数须在 0 到 %1 之间")
          .arg(maxMaterialFields);
    if (johnson() && (temperature || fields))
      return "应变率的温度或场变量设置无效";
    return {};
  }
  QString append(QStringList row) {
    if (row.size() != baseWidth() + int(temperature) + fields)
      return "请核对速率参数和依赖列数";
    for (auto &cell : row) {
      double x;
      if (!parseMaterialNumber(cell, x))
        return "请填写有限数值";
      cell = formatMaterialNumber(x);
    }
    const double first = row[0].toDouble(), second = row[1].toDouble();
    if (johnson()) {
      if (!rows.empty() || first < 0 || second <= 0)
        return "请填写一行非负的 C 和正的参考应变率";
    } else {
      if (ratios()) {
        if (first <= 0 || second < 0 || (second == 0 && first != 1))
          return "屈服比须为正，应变率不能为负，零速率对应的屈服比须为 1";
      } else if (chaboche()) {
        if (first <= 0 || second <= 0 || row[2].toDouble() <= 0)
          return "Chaboche 参考速率、K 和 n 须为正";
      } else if (first <= 0 || second <= 0)
        return "幂律参数 D 和 n 须为正";
      if (!rows.empty()) {
        const auto &prev = rows.last();
        // Last field varies slowest, then temperature, then strain rate.
        int i = row.size() - 1;
        while (i >= baseWidth() && row[i] == prev[i])
          --i;
        if (i >= baseWidth() && row[i].toDouble() < prev[i].toDouble())
          return "请按场变量、温度递增排列各组";
        if (i < baseWidth() && !ratios())
          return "同一温度和场变量组合只能有一行速率参数";
        if (i < baseWidth() && second <= prev[1].toDouble())
          return "同组等效塑性应变率须严格递增";
      }
    }
    rows.append(row);
    return {};
  }
  QString begin(const QString &model, bool direct,
                QMap<QString, QString> options) {
    if (!empty())
      return "应变率相关子选项重复";
    type = options.contains("TYPE") ? options.take("TYPE").toUpper().remove(' ')
                                    : "POWERLAW";
    if (type == "POWERLAW")
      type = "POWER LAW";
    else if (type == "YIELDRATIO")
      type = "YIELD RATIO";
    else if (type == "JOHNSONCOOK")
      type = "JOHNSON COOK";
    else if (!chaboche())
      return "未支持的应变率类型 " + type;
    if (options.contains("DEPENDENCIES")) {
      bool ok = false;
      fields = options.take("DEPENDENCIES").toInt(&ok);
      if (!ok)
        return "应变率场变量个数无效";
    }
    if (!options.empty())
      return "未支持的应变率选项 " + options.firstKey();
    return optionsError(model, direct);
  }
  QString line(QStringList row) {
    while (!row.empty() && row.last().trimmed().isEmpty())
      row.removeLast();
    if (chaboche() && !row.empty() && row[0].trimmed().isEmpty())
      row[0] = "1";
    if (fields && row.size() != baseWidth() + 1 + fields)
      return "请核对应变率的温度占位与场变量列";
    bool temp = !row.value(baseWidth()).trimmed().isEmpty();
    if ((!rows.empty() && temp != temperature) || (johnson() && temp))
      return "请核对应变率温度列";
    temperature = temp;
    if (fields && !temp)
      row.removeAt(baseWidth());
    return append(row);
  }
  bool save(QVariantMap &data, double scale) const {
    if (empty())
      return true;
    QStringList lines;
    for (auto row : rows) {
      if (chaboche()) {
        double k = row.value(1).toDouble() * scale;
        if (!std::isfinite(k) || k <= 0)
          return false;
        row[1] = formatMaterialNumber(k);
      }
      lines << row.join(", ");
    }
    // Keep the original Johnson-Cook project and MCP representation.
    if (johnson())
      data["plastic_johnson_rate"] = lines.join("\n");
    else
      data["rate_dependent"] = QVariantMap{{"type", type},
                                           {"temperature", temperature},
                                           {"fields", fields},
                                           {"data", lines.join("\n")}};
    return true;
  }
  static RateTable load(const QVariantMap &data) {
    RateTable t;
    const auto map = data.value("rate_dependent").toMap();
    auto text = map.value("data").toString();
    if (data.contains("plastic_johnson_rate")) {
      t.type = data.contains("rate_dependent") ? "INVALID" : "JOHNSON COOK";
      text = data.value("plastic_johnson_rate").toString();
    } else if (data.contains("rate_dependent")) {
      t.type = map.value("type").toString();
      if (t.type.isEmpty())
        t.type = "INVALID";
      t.temperature = map.value("temperature").toBool();
      t.fields = map.value("fields").toInt();
    } else
      return t;
    for (const auto &line : text.split('\n')) {
      auto row = line.split(',');
      for (auto &v : row)
        v = v.trimmed();
      t.rows << row;
    }
    return t;
  }
  QStringList keywords() const {
    if (empty() || rows.empty())
      return {};
    QString header = "*RATE DEPENDENT, TYPE=" + type;
    if (fields)
      header += ", DEPENDENCIES=" + QString::number(fields);
    QStringList lines{header};
    RateTable checked{type, temperature, fields, {}};
    for (auto row : rows) {
      if (!checked.append(row).isEmpty())
        return {};
      if (fields && !temperature)
        row.insert(baseWidth(), QString());
      for (int i = 0; i < row.size(); i += 8)
        lines << row.mid(i, 8).join(", ");
    }
    return lines;
  }
};
} // namespace gmp
