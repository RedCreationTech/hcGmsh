#pragma once
#include <QLocale>
#include <QVariantMap>
#include <cmath>

namespace gmp {
// Store columns in the material editor's order. A *PLASTIC card moves the
// rate to its header and reserves the temperature slot even without a value.
struct PlasticTable {
  bool rate = false, temperature = false;
  int fields = 0;
  QList<QStringList> rows;

  int width() const { return 2 + int(rate) + int(temperature) + fields; }
  static bool number(QString text, double &out) {
    bool ok;
    out = text.trimmed().toUpper().replace('D', 'E').toDouble(&ok);
    return ok && std::isfinite(out);
  }
  static QString format(double v) {
    if (std::abs(v) < 9.e15 && std::floor(v) == v)
      return QString::number(qlonglong(v));
    return QString::number(v, 'g', QLocale::FloatingPointShortest);
  }
  // Curves are grouped first by rate, then by field variables (last
  // varying slowest) and temperature. Strain starts at zero in each group.
  QString append(QStringList values) {
    if (fields < 0 || fields > 5 || values.size() != width())
      return "请补齐屈服应力、塑性应变及所选依赖列";
    for (auto &v : values) {
      double x;
      if (!number(v, x))
        return "请输入有限数值";
      v = format(x);
    }
    if (values[0].toDouble() <= 0)
      return "屈服应力须为正";
    if (rate && values[2].toDouble() < 0)
      return "应变率不能为负";
    bool fresh = rows.empty();
    if (!fresh) {
      const auto &last = rows.last();
      auto delta = [&](int i) {
        return values[i].toDouble() - last[i].toDouble();
      };
      double change = rate ? delta(2) : 0;
      for (int i = width() - 1; i >= 2 + int(rate) && change == 0; --i)
        change = delta(i);
      if (change < 0)
        return "请按应变率、场变量和温度递增排列各组";
      fresh = change > 0;
      if (!fresh && delta(1) <= 0)
        return "同组塑性应变须严格递增";
    }
    if (fresh && values[1].toDouble() != 0)
      return "每组塑性应变须从 0 开始";
    rows.append(values);
    return {};
  }
  QVariantMap behavior(double scale = 1) const {
    QStringList lines;
    for (auto row : rows) {
      double stress = row[0].toDouble() * scale;
      if (!std::isfinite(stress) || stress <= 0)
        return {};
      row[0] = format(stress);
      lines << row.join(", ");
    }
    QVariantMap result{{"kind", 2}, {"data", lines.join("\n")}};
    if (rate)
      result["plastic_rate"] = true;
    if (temperature)
      result["plastic_temperature"] = true;
    if (fields)
      result["plastic_fields"] = fields;
    return result;
  }
  static PlasticTable fromBehavior(const QVariantMap &data) {
    PlasticTable t;
    t.rate = data.value("plastic_rate").toBool();
    t.temperature = data.value("plastic_temperature").toBool();
    t.fields = data.value("plastic_fields").toInt();
    for (auto row :
         data.value("data").toString().split('\n', Qt::SkipEmptyParts)) {
      auto values = row.split(',');
      for (auto &v : values)
        v = v.trimmed();
      t.rows << values;
    }
    return t;
  }
  QStringList keywords() const {
    QStringList lines;
    QString last;
    for (auto row : rows) {
      if (row.size() != width())
        return {};
      QString header = "*PLASTIC";
      if (rate)
        header += ", RATE=" + row.takeAt(2);
      if (fields)
        header += ", DEPENDENCIES=" + QString::number(fields);
      if (header != last)
        lines << (last = header);
      if (fields && !temperature)
        row.insert(2, QString());
      lines << row.join(", ");
    }
    return lines;
  }
};
} // namespace gmp
