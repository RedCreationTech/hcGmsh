#pragma once

#include <QList>
#include <QMap>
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
    double magnitude;
    QString amplitude;
  };
  struct Force {
    QString set;
    int step, axis;
    double value;
  };
  struct Table {
    QString name;
    QStringList times, values;
    bool total = false;
  };
  QMap<QString, Table> amplitudes;
  QList<Force> forces;
  QList<Step> steps;
  QList<Restraint> restraints;
  QString warning;
  struct ForcePlan {
    QMap<int, QMap<QString, QStringList>> vectors;
    QStringList summary;
    QString error;
  };

  // Repeated components of one set form a single editable vector. Distinct
  // sets keep independent records and superpose only at their common nodes.
  ForcePlan resolveForces(const QMap<QString, QSet<int>> &sets,
                          const QMap<int, int> &restrained) const {
    auto fail = [](QString message) { return ForcePlan{{}, {}, message}; };
    struct Sum {
      int step = -1;
      int count = 0;
      double value = 0;
    };
    QMap<QPair<int, int>, Sum> totals;
    QMap<int, QMap<QString, QMap<int, double>>> grouped;
    for (const auto &f : forces) {
      const auto members = sets.constFind("N:" + f.set);
      if (members == sets.cend() || members->isEmpty())
        return fail("集中力节点集不存在或为空 · " + f.set);
      if (f.axis < 1 || f.axis > 3 || f.step < 0 || f.step >= steps.size())
        return fail("集中力的步或方向无效 · " + f.set);
      auto &component = grouped[f.step][f.set][f.axis];
      component += f.value;
      if (!std::isfinite(component))
        return fail("集中力分量相加超出范围 · " + f.set);
    }
    ForcePlan plan;
    int overlaps = 0;
    for (auto step = grouped.cbegin(); step != grouped.cend(); ++step) {
      for (auto set = step->cbegin(); set != step->cend(); ++set) {
        QStringList vector{"0", "0", "0"};
        bool nonzero = false;
        const auto members = sets.constFind("N:" + set.key());
        for (auto axis = set->cbegin(); axis != set->cend(); ++axis) {
          const int direction = axis.key();
          for (int node : *members) {
            if (restrained.value(node) & (1 << direction))
              return fail("集中力与节点约束重复 · " + set.key());
            auto &sum = totals[{node, direction}];
            if (sum.step >= 0 && sum.step != step.key())
              return fail("暂不支持跨步重定义同一节点的集中力 · " + set.key());
            sum.step = step.key();
            if (!axis.value())
              continue;
            sum.value += axis.value();
            if (!std::isfinite(sum.value))
              return fail("共享节点合力超出范围 · " + set.key());
            if (++sum.count == 2)
              ++overlaps;
          }
          if (axis.value()) {
            vector[direction - 1] = QString::number(axis.value(), 'g', 16);
            nonzero = true;
          }
        }
        if (nonzero)
          plan.vectors[step.key()][set.key()] = vector;
        else
          plan.summary << QString("%1 · %2 分量完全抵消，未创建零载荷")
                              .arg(steps.at(step.key()).name, set.key());
      }
    }
    if (overlaps) {
      plan.summary
          << QString("同一步叠加 · %1 个共享节点自由度，保留各集合的独立载荷。")
                 .arg(overlaps);
      int displayed = 0;
      for (auto i = totals.cbegin(); i != totals.cend(); ++i) {
        if (i->count < 2)
          continue;
        if (displayed++ == 12) {
          plan.summary << QString("另有 %1 项未列出").arg(overlaps - 12);
          break;
        }
        plan.summary << QString("%1 · 节点 %2 · CF%3 = %4")
                            .arg(steps.at(i->step).name)
                            .arg(i.key().first)
                            .arg(i.key().second)
                            .arg(i->value, 0, 'g', 16);
      }
    }
    return plan;
  }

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
    QString card, tableKey, boundaryTable;
    auto scalar = [](QString text, double &value) {
      bool ok = false;
      value = text.trimmed().toUpper().replace('D', 'E').toDouble(&ok);
      return ok && std::isfinite(value);
    };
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
        else if (card == "*AMPLITUDE" || card == "*BOUNDARY") {
          bool table = card == "*AMPLITUDE";
          Table curve;
          boundaryTable.clear();
          QSet<QString> keys;
          for (const auto &option : options) {
            auto key = option.section('=', 0, 0).trimmed().toUpper();
            auto rawValue = option.section('=', 1).trimmed();
            auto value = rawValue.toUpper().remove(' ');
            if (keys.contains(key))
              return unsupported("重复选项 " + key);
            keys << key;
            if (table && key == "NAME")
              curve.name = rawValue;
            else if (table && key == "TIME" &&
                     (value == "STEPTIME" || value == "TOTALTIME"))
              curve.total = value == "TOTALTIME";
            else if (table && ((key == "VALUE" && value == "RELATIVE") ||
                               (key == "DEFINITION" && value == "TABULAR")))
              continue;
            else if (!table && key == "AMPLITUDE" && !rawValue.isEmpty())
              boundaryTable = rawValue.toUpper();
            else if (!table && key == "TYPE" && value == "DISPLACEMENT")
              continue;
            else
              return unsupported("未映射的选项 " + card + " " + option);
          }
          if (table) {
            tableKey = curve.name.toUpper();
            if (active ||
                !QRegularExpression("^[A-Za-z_][A-Za-z_0-9.-]*$")
                     .match(curve.name)
                     .hasMatch() ||
                result.amplitudes.contains(tableKey))
              return unsupported("幅值必须在步外定义，名称合法且唯一");
            result.amplitudes.insert(tableKey, curve);
          }
        }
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
      } else if (card == "*AMPLITUDE") {
        auto &curve = result.amplitudes[tableKey];
        if (fields.empty() || fields.size() % 2 || fields.size() > 8)
          return unsupported("表格幅值每行应为一至四对时间与数值");
        for (int i = 0; i < fields.size(); i += 2) {
          double t, y;
          if (!scalar(fields[i], t) || !scalar(fields[i + 1], y) || t < 0 ||
              (!curve.times.empty() && t <= curve.times.last().toDouble()))
            return unsupported("幅值需要严格递增的非负时间和有限数值");
          curve.times << QString::number(t, 'g', 17);
          curve.values << QString::number(y, 'g', 17);
        }
      } else if (card == "*BOUNDARY") {
        const auto set = fields.value(0).trimmed().toUpper();
        int first = fields.value(1).toInt(),
            last =
                fields.value(2).trimmed().isEmpty() ? first : fields[2].toInt();
        double magnitude = 0;
        if (fields.size() > 4 || first < 1 || last < first || last > 3 ||
            (fields.size() == 4 && !scalar(fields[3], magnitude)))
          return unsupported("仅支持节点集上自由度 1～3 的有限位移");
        if (!active && (magnitude != 0 || !boundaryTable.isEmpty()))
          return unsupported("初始步仅支持零位移");
        result.restraints.append(Restraint{
            set, first, last, active ? int(result.steps.size() - 1) : -1,
            magnitude, boundaryTable});
      }
    }
    if (active)
      return unsupported("缺少 End Step");
    for (const auto &curve : result.amplitudes)
      if (curve.times.size() < 2)
        return unsupported("幅值至少需要两个时间点 · " + curve.name);
    for (const auto &bc : result.restraints)
      if (!bc.amplitude.isEmpty() && !result.amplitudes.contains(bc.amplitude))
        return unsupported("找不到位移幅值 " + bc.amplitude);
    QString ramp;
    for (auto &bc : result.restraints) {
      if (bc.magnitude == 0 && bc.amplitude.isEmpty())
        continue;
      if (result.steps.size() != 1)
        return unsupported("给定位移幅值暂限单个常规静力步");
      if (bc.amplitude.isEmpty()) {
        // Abaqus/Standard ramps displacement even for *STEP, AMPLITUDE=STEP.
        if (ramp.isEmpty()) {
          ramp = "Ramp";
          for (int n = 1; result.amplitudes.contains(ramp.toUpper()); ++n)
            ramp = "Ramp_" + QString::number(n);
          auto period =
              result.steps.first().params.value("end_time").toString();
          result.amplitudes.insert(ramp.toUpper(),
                                   Table{ramp, {"0", period}, {"0", "1"}});
        }
        bc.amplitude = ramp;
      } else {
        bc.amplitude = result.amplitudes.value(bc.amplitude).name;
      }
    }
    return result;
  }
};
} // namespace gmp
