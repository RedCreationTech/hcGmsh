#pragma once
#include <QLocale>
#include <QVariantMap>
#include <cmath>

namespace gmp {
// All rows use the editor column order. Keyword readers/writers handle
// the RATE header, omitted columns, continuation lines and units.
struct PlasticTable {
  QString model = "ISOTROPIC", type = "HALF CYCLE";
  bool rate = false, temperature = false, range = false;
  int fields = 0, backstresses = 1;
  QList<QStringList> rows;
  QStringList johnsonRate;
  bool johnson() const { return model == "JOHNSON COOK"; }
  bool combined() const { return model == "COMBINED"; }
  bool cyclic() const { return model == "CYCLIC"; }
  bool parameters() const { return type == "PARAMETERS"; }
  bool stabilized() const { return type == "STABILIZED"; }
  int baseWidth() const {
    if (johnson())
      return 6;
    return parameters() ? 1 + 2 * backstresses : 2;
  }
  int width() const {
    return baseWidth() + int(rate) + int(range) + int(temperature) + fields;
  }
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
  QString label() const {
    if (johnson())
      return johnsonRate.empty() ? "Johnson-Cook 硬化"
                                 : "Johnson-Cook 硬化 · 应变率相关";
    if (model == "KINEMATIC")
      return "线性随动硬化";
    if (model == "MULTILINEAR KINEMATIC")
      return "多线性随动硬化";
    if (cyclic())
      return parameters() ? "循环硬化 · 参数" : "循环硬化 · 表格";
    if (combined())
      return QString("组合硬化 · %1 · 背应力 %2")
          .arg(parameters()   ? "参数"
               : stabilized() ? "稳定循环"
                              : "半循环")
          .arg(backstresses);
    return "各向同性硬化";
  }
  QString optionsError() const {
    if (!QStringList{"ISOTROPIC", "KINEMATIC", "MULTILINEAR KINEMATIC",
                     "COMBINED", "CYCLIC", "JOHNSON COOK"}
             .contains(model))
      return "不支持的硬化模型 " + model;
    if (type != (cyclic() ? "TABULAR" : "HALF CYCLE") &&
        !(parameters() && (combined() || cyclic())) &&
        !(stabilized() && combined()))
      return "不支持的硬化数据类型";
    if (backstresses < 1 || backstresses > 10 ||
        (!combined() && backstresses != 1))
      return "组合硬化的背应力数须在 1 至 10 之间";
    if (johnson() && (temperature || fields))
      return "Johnson-Cook 不使用温度或场变量依赖列";
    if (!johnsonRate.empty()) {
      auto why = validateJohnsonRate(johnsonRate);
      if (!johnson() || !why.isEmpty())
        return "请检查 Johnson-Cook 应变率子选项";
    }
    if (rate && model != "ISOTROPIC")
      return "仅各向同性塑性表支持应变率";
    if (fields < 0 || fields > 5 || (model == "KINEMATIC" && fields))
      return "请检查场变量个数，线性随动硬化仅支持温度";
    if (range && !stabilized())
      return "仅稳定循环支持应变范围";
    return {};
  }
  // Each curve has constant independent variables. The rate is the
  // slowest varying key, followed by fields (last first), then temperature
  // and finally strain range. A parameter row represents an entire curve.
  double compare(const QStringList &a, const QStringList &b) const {
    auto delta = [&](int i) { return a[i].toDouble() - b[i].toDouble(); };
    double change = rate ? delta(2) : 0;
    for (int i = width() - 1; i >= baseWidth() + int(rate) && change == 0; --i)
      change = delta(i);
    return change;
  }
  static QString validateJohnsonRate(const QStringList &values,
                                     QStringList *out = nullptr) {
    double c, ref;
    if (values.size() != 2 || !number(values[0], c) || c < 0 ||
        !number(values[1], ref) || ref <= 0)
      return "请输入非负的 C 和正的参考应变率";
    if (out)
      *out = QStringList{format(c), format(ref)};
    return {};
  }
  QString append(QStringList values) {
    auto why = optionsError();
    if (!why.isEmpty())
      return why;
    if (johnson()) {
      if (!rows.empty())
        return "Johnson-Cook 只能指定一行参数";
      while (values.size() > 3 && values.last().trimmed().isEmpty())
        values.removeLast();
      if (values.size() == 3)
        values << "0";
      if (values.size() != 4 && values.size() != 6)
        return "请核对 A、B、n、m 以及熔化温度和转变温度";
      if (values[3].trimmed().isEmpty())
        values[3] = "0";
    } else if (values.size() != width())
      return "请补齐硬化数据和依赖列";
    for (auto &v : values) {
      double x;
      if (!number(v, x))
        return "请输入有限数值";
      v = format(x);
    }
    if (!stabilized() && values[0].toDouble() <= 0)
      return "屈服应力须为正";
    if (johnson()) {
      if (values[1].toDouble() < 0 || values[2].toDouble() < 0 ||
          values[3].toDouble() < 0)
        return "B、n 和 m 不能为负";
      if (values[3].toDouble() != 0 && values.size() != 6)
        return "m 非零时须填写熔化温度和转变温度";
      if (values.size() == 6 && values[4].toDouble() <= values[5].toDouble())
        return "熔化温度须高于转变温度";
      rows.append(values);
      return {};
    }
    if (rate && values[2].toDouble() < 0)
      return "应变率不能为负";
    if (range && values[2].toDouble() <= 0)
      return "应变范围须为正";
    if (parameters()) {
      if (cyclic()) {
        if (values[2].toDouble() <= 0 ||
            values[0].toDouble() + values[1].toDouble() <= 0)
          return "循环硬化参数 b 及饱和应力须为正";
      } else
        for (int i = 1; i < baseWidth(); i += 2)
          if (values[i].toDouble() <= 0 || values[i + 1].toDouble() < 0)
            return "背应力参数要求 C > 0，γ ≥ 0";
    }
    double change = rows.empty() ? 1 : compare(values, rows.last());
    if (change < 0)
      return "请按应变率、场变量、温度和应变范围递增排列各组";
    if (parameters()) {
      if (!change)
        return "同一组只能指定一行参数";
    } else if (change) {
      if (values[1].toDouble() != 0)
        return "每组塑性应变须从 0 开始";
    } else {
      const auto &prev = rows.last();
      if (values[1].toDouble() <= prev[1].toDouble())
        return "同组塑性应变须严格递增";
      if (model == "MULTILINEAR KINEMATIC" || model == "KINEMATIC") {
        auto slope = [](const QStringList &a, const QStringList &b) {
          return (b[0].toDouble() - a[0].toDouble()) /
                 (b[1].toDouble() - a[1].toDouble());
        };
        auto h = slope(prev, values);
        if (!std::isfinite(h) || h < 0)
          return "随动硬化模量须为有限非负数";
        if (prev[1].toDouble() > 0) {
          if (model == "KINEMATIC")
            return "线性随动硬化每个温度仅允许两行";
          if (h > slope(rows.at(rows.size() - 2), prev) * (1 + 1.e-12))
            return "多线性随动硬化模量不能随塑性应变增大";
        }
      }
    }
    rows.append(values);
    return {};
  }
  QString complete() const {
    if (rows.empty())
      return "请至少输入一行塑性数据";
    if (johnson() || parameters() || model == "ISOTROPIC" || cyclic())
      return {};
    int start = 0, expected = 0;
    for (int i = 1; i <= rows.size(); ++i) {
      if (i < rows.size() && !compare(rows[i], rows[i - 1]))
        continue;
      int n = i - start;
      if (n < 2 || (model == "KINEMATIC" && n != 2))
        return QString("第 %1 行起的曲线需要至少两个点，线性随动硬化须为两个点")
            .arg(start + 1);
      if (model == "MULTILINEAR KINEMATIC" && expected && n != expected)
        return "各组多线性随动硬化曲线的点数必须相同";
      expected = n;
      start = i;
    }
    return {};
  }
  QVariantMap behavior(double scale = 1) const {
    if (!optionsError().isEmpty() || !complete().isEmpty())
      return {};
    QStringList lines;
    for (auto row : rows) {
      // A, B, yield, C_k and Q-infinity are stresses. Gamma, b, plastic
      // strain and all independent variables keep their source values.
      for (int i = 0; i < baseWidth(); ++i) {
        if (johnson() ? i > 1 : (i && (!parameters() || !(i % 2))))
          continue;
        double value = row[i].toDouble() * scale;
        if (!std::isfinite(value) || (value == 0 && row[i].toDouble() != 0))
          return {};
        row[i] = format(value);
      }
      lines << row.join(", ");
    }
    QVariantMap result{{"kind", 2}, {"data", lines.join("\n")}};
    if (model != "ISOTROPIC")
      result["plastic_hardening"] = model;
    if (!johnsonRate.empty())
      result["plastic_johnson_rate"] = johnsonRate.join(", ");
    if (combined() || cyclic())
      result["plastic_data_type"] = type;
    if (combined())
      result["plastic_backstresses"] = backstresses;
    if (rate)
      result["plastic_rate"] = true;
    if (range)
      result["plastic_range"] = true;
    if (temperature)
      result["plastic_temperature"] = true;
    if (fields)
      result["plastic_fields"] = fields;
    return result;
  }
  static PlasticTable fromBehavior(const QVariantMap &data) {
    PlasticTable t;
    t.model = data.value("plastic_hardening", "ISOTROPIC").toString();
    t.type = data.value("plastic_data_type", "HALF CYCLE").toString();
    t.backstresses = data.value("plastic_backstresses", 1).toInt();
    if (data.contains("plastic_johnson_rate")) {
      t.johnsonRate = data.value("plastic_johnson_rate").toString().split(',');
      for (auto &v : t.johnsonRate)
        v = v.trimmed();
    }
    t.rate = data.value("plastic_rate").toBool();
    t.temperature = data.value("plastic_temperature").toBool();
    t.range = data.value("plastic_range").toBool();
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
    if (!optionsError().isEmpty())
      return {};
    PlasticTable checked = *this;
    checked.rows.clear();
    QStringList lines;
    QString last;
    for (auto row : rows) {
      if (!checked.append(row).isEmpty())
        return {};
      QString header = cyclic() ? "*CYCLIC HARDENING" : "*PLASTIC";
      if (cyclic()) {
        if (parameters())
          header += ", PARAMETERS";
      } else if (model != "ISOTROPIC")
        header += ", HARDENING=" + model;
      if (combined())
        header += ", DATA TYPE=" + type +
                  ", NUMBER BACKSTRESSES=" + QString::number(backstresses);
      if (rate)
        header += ", RATE=" + row.takeAt(2);
      if (fields)
        header += ", DEPENDENCIES=" + QString::number(fields);
      if (header != last)
        lines << (last = header);
      if (fields && !temperature)
        row.insert(baseWidth() + int(range), QString());
      if (stabilized() && !range && (temperature || fields))
        row.insert(2, QString());
      for (int i = 0; i < row.size(); i += 8)
        lines << row.mid(i, 8).join(", ");
    }
    if (!johnsonRate.empty())
      lines << "*RATE DEPENDENT, TYPE=JOHNSON COOK" << johnsonRate.join(", ");
    if (!checked.complete().isEmpty())
      return {};
    return lines;
  }
};
} // namespace gmp
