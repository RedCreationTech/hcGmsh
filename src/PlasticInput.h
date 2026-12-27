#pragma once
#include "PlasticTable.h"
#include <QMap>

namespace gmp {
// Parse a single material's hardening cards. At most one logical data
// row is buffered across physical lines (eight fields per line).
class PlasticInput {
  QStringList pending;
  double rate = 0;

public:
  bool incomplete() const { return !pending.empty(); }
  QString begin(PlasticTable &t, bool cyclic, QMap<QString, QString> options) {
    auto take = [&](QString key, QString fallback) {
      return options.contains(key) ? options.take(key).simplified().toUpper()
                                   : fallback;
    };
    auto model = cyclic ? QString("CYCLIC") : take("HARDENING", "ISOTROPIC");
    model.remove(' ');
    if (model == "MULTILINEARKINEMATIC")
      model = "MULTILINEAR KINEMATIC";
    if (model == "JOHNSONCOOK")
      model = "JOHNSON COOK";
    if (!cyclic && model == "CYCLIC")
      return "循环硬化须通过组合硬化的子选项定义";
    if (!t.rows.empty() &&
        (t.model != model ||
         (model != "ISOTROPIC" &&
          !(cyclic && !t.parameters() && !options.contains("PARAMETERS")))))
      return "同一材料不能重复定义硬化模型";
    t.model = model;
    bool ok;
    if (t.combined()) {
      t.type = take("DATATYPE", "HALF CYCLE");
      t.recovery = options.contains("STATICRECOVERY");
      if (t.recovery && !options.take("STATICRECOVERY").isEmpty())
        return "STATIC RECOVERY 不接受附加值";
      if (t.type == "HALFCYCLE")
        t.type = "HALF CYCLE";
      t.backstresses = take("NUMBERBACKSTRESSES", "1").toInt(&ok);
      if (!ok)
        return "请检查背应力数";
    }
    if (cyclic)
      t.type = "TABULAR";
    if (cyclic && options.contains("PARAMETERS")) {
      if (!options.take("PARAMETERS").isEmpty())
        return "PARAMETERS 不接受附加值";
      t.type = "PARAMETERS";
    }
    int fields = take("DEPENDENCIES", "0").toInt(&ok);
    if (!ok || (!t.rows.empty() && fields != t.fields))
      return "各应变率须使用相同数量的场变量";
    t.fields = fields;
    bool explicitRate = options.contains("RATE");
    if (!parseMaterialNumber(take("RATE", "0"), rate) || rate < 0)
      return "无效的塑性应变率";
    if ((model == "ISOTROPIC" || (cyclic && !t.parameters())) &&
        take("EXTRAPOLATION", "CONSTANT") != "CONSTANT")
      return "仅支持常数外推";
    if (!options.empty())
      return "不支持的硬化参数 " + options.firstKey();
    if (!t.rows.empty()) {
      if (rate <= (t.rate ? t.rows.last()[2].toDouble() : 0))
        return "重复塑性定义或应变率未递增";
      if (!t.rate)
        for (auto &row : t.rows)
          row.insert(2, "0");
    }
    t.rate = explicitRate;
    return t.optionsError();
  }

  QString rateLine(RateTable &t, const QString &raw) {
    auto values = raw.split(',');
    if (values.size() == 9 && values.last().trimmed().isEmpty())
      values.removeLast();
    if (values.size() > 8)
      return "应变率每行最多八项";
    if (pending.empty() && values.size() == 8 && t.fields &&
        t.baseWidth() + 1 + t.fields > 8) {
      pending = values;
      return {};
    }
    values = pending + values;
    pending.clear();
    return t.line(values);
  }
  QString line(PlasticTable &t, QString raw) {
    auto values = raw.split(',');
    if (values.size() == 9 && values.last().trimmed().isEmpty())
      values.removeLast();
    if (values.size() > 8)
      return "每行最多八项，剩余参数请续行";
    const int temperature = t.baseWidth() + int(t.stabilized());
    const int required = temperature + (t.fields ? 1 + t.fields : 0);
    if (pending.size() + values.size() < required && values.size() == 8) {
      pending += values;
      return {};
    }
    values = pending + values;
    pending.clear();
    while (!values.empty() && values.last().trimmed().isEmpty())
      values.removeLast();
    if (t.johnson())
      return t.append(values);
    if (values.size() < t.baseWidth() ||
        (t.fields && values.size() != required))
      return "请核对塑性参数、温度占位和场变量列数";
    bool temp = !values.value(temperature).trimmed().isEmpty();
    bool range = t.stabilized() && !values.value(2).trimmed().isEmpty();
    if (!t.rows.empty() && (temp != t.temperature || range != t.range))
      return "硬化表的温度和应变范围列须一致";
    t.temperature = temp;
    t.range = range;
    if (t.fields && !temp)
      values.removeAt(temperature);
    if (t.stabilized() && !range && values.size() > 2)
      values.removeAt(2);
    if (t.rate)
      values.insert(2, formatMaterialNumber(rate));
    return t.append(values);
  }
};
} // namespace gmp
