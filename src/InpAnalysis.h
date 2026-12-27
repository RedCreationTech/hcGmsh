#pragma once

#include <QList>
#include <QRegularExpression>
#include <QSet>
#include <QVariantMap>
#include <cmath>

namespace gmp {
// Only procedures and constraints with an unambiguous translation are added
// to the live tree. Keep the original INP and report any omitted cards.
struct InpAnalysis {
  struct Step {
    QString name;
    QVariantMap params;
  };
  struct Restraint {
    QString set;
    int first, last, step;
  };
  struct Force {
    QString set;
    int step, axis;
    double value;
  };
  QList<Force> forces;
  QList<Step> steps;
  QList<Restraint> restraints;
  QString warning;
  static InpAnalysis read(const QByteArray &deck) {
    InpAnalysis result;
    int line = 0;
    auto unsupported = [&](QString why) {
      InpAnalysis omitted;
      omitted.warning = QString("第 %1 行 · 未恢复分析步、载荷与边界 · %2")
                            .arg(line)
                            .arg(why);
      return omitted;
    };
    bool active = false, direct = false;
    QString card;
    QSet<QString> names;
    int limit = 100;
    bool pending = false, instantaneous = false;
    auto number = [](QString s, double fallback) {
      bool ok;
      double d = s.trimmed().toUpper().replace('D', 'E').toDouble(&ok);
      if (s.trimmed().isEmpty() || (ok && d == 0))
        return fallback;
      return ok && std::isfinite(d) ? d : -1.;
    };
    auto configure = [&](QStringList fields) {
      if (fields.size() > 4)
        return false;
      auto period = number(fields.value(1), 1);
      auto dt = number(fields.value(0), period);
      auto low = number(fields.value(2), qMin(dt, period * 1e-5));
      auto high = number(fields.value(3), period);
      if (!(period > 0 && dt > 0 && dt <= period && low > 0 && low <= dt &&
            high >= dt))
        return false;
      auto &p = result.steps.last().params;
      p = {{"type", "Transient"},
           {"_cae_procedure", "静力，通用"},
           {"_cae_disabled", false},
           {"end_time", QString::number(period, 'g', 16)},
           {"dt", QString::number(dt, 'g', 16)},
           {"num_steps", QString::number(limit)}};
      if (!direct) {
        p["timestepper_type"] = "IterationAdaptiveDT";
        p["dtmin"] = QString::number(low, 'g', 16);
        p["dtmax"] = QString::number(high, 'g', 16);
      }
      return true;
    };
    for (const auto &raw : deck.split('\n')) {
      ++line;
      QString text = QString::fromUtf8(raw).trimmed();
      if (text.isEmpty() || text.startsWith("**"))
        continue;
      if (text.startsWith('*')) {
        if (pending) {
          configure({});
          pending = false;
        }
        auto options = text.split(',');
        card = options.takeFirst().toUpper().remove(' ');
        if (card == "*TRANSFORM")
          return unsupported("节点局部坐标系尚未映射，无法确认载荷与位移方向");
        if (card == "*STEP") {
          if (active)
            return unsupported("分析步嵌套");
          active = true;
          instantaneous = false;
          QString name = "Step-" + QString::number(result.steps.size() + 1);
          limit = 100;
          QSet<QString> keys;
          for (const auto &option : options) {
            auto key = option.section('=', 0, 0).trimmed().toUpper();
            auto value = option.section('=', 1).trimmed();
            if (keys.contains(key))
              return unsupported("重复步选项");
            keys << key;
            if (key == "NAME")
              name = value;
            else if (key == "INC")
              limit = value.toInt();
            else if (key == "AMPLITUDE" &&
                     (value.toUpper() == "STEP" || value.toUpper() == "RAMP"))
              instantaneous = value.toUpper() == "STEP";
            else if (key != "NLGEOM" || value.toUpper() != "NO")
              return unsupported("不支持步选项 " + key);
          }
          if (limit < 1 ||
              !QRegularExpression("^[A-Za-z_][A-Za-z_0-9.-]*$")
                   .match(name)
                   .hasMatch() ||
              names.contains(name.toUpper()) || name.toUpper() == "INITIAL")
            return unsupported("分析步名称或最大增量数无效");
          names << name.toUpper();
          result.steps.append(Step{name, {}});
        } else if (card == "*STATIC") {
          if (!active || !result.steps.last().params.empty())
            return unsupported("重复或步外的静力过程");
          direct = options.size() == 1 &&
                   options.first().trimmed().toUpper() == "DIRECT";
          if (!direct && !options.empty())
            return unsupported("不支持的静力过程选项");
          pending = true;
        } else if (card == "*ENDSTEP") {
          if (!active || result.steps.last().params.empty())
            return unsupported("仅支持常规静力步");
          active = false;
        } else if (card == "*CLOAD" &&
                   (!active || !instantaneous || !options.empty()))
          return unsupported(
              "集中力需指定 Step 的 AMPLITUDE=STEP，且不含附加选项");
        else if (card == "*BOUNDARY" && !options.empty())
          return unsupported("边界含幅值或其他选项");
        continue;
      }
      auto fields = text.split(',');
      while (!fields.empty() && fields.last().trimmed().isEmpty())
        fields.removeLast();
      if (card == "*STATIC") {
        if (!pending || !configure(fields))
          return unsupported("静力增量参数无效");
        pending = false;
      } else if (card == "*CLOAD") {
        bool ok;
        auto value =
            fields.value(2).trimmed().toUpper().replace('D', 'E').toDouble(&ok);
        auto axis = fields.value(1).toInt();
        if (fields.size() != 3 || axis < 1 || axis > 3 || !ok ||
            !std::isfinite(value) || value == 0)
          return unsupported("仅支持非零的三个平移力分量");
        result.forces.append(Force{fields[0].trimmed().toUpper(),
                                   int(result.steps.size() - 1), axis, value});
      } else if (card == "*BOUNDARY") {
        const auto set = fields.value(0).trimmed().toUpper();
        int first = fields.value(1).toInt(),
            last =
                fields.value(2).trimmed().isEmpty() ? first : fields[2].toInt();
        if (fields.size() > 4 || first < 1 || last < first || last > 3 ||
            number(fields.value(3), 0) != 0)
          return unsupported("仅支持节点集上自由度 1～3 的零位移");
        result.restraints.append(Restraint{
            set, first, last, active ? int(result.steps.size() - 1) : -1});
      }
    }
    if (active)
      return unsupported("缺少 End Step");
    return result;
  }
};
} // namespace gmp
