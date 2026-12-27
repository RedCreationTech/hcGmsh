#pragma once
#include "AnalyticAmplitude.h"
#include "SmoothStepAmplitude.h"

#include <QList>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QVariantMap>
#include <algorithm>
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
    bool ramp = false;
  };
  struct Force {
    QString set;
    int step, axis;
    double value;
    QString amplitude;
    bool ramp = false;
  };
  struct Table {
    QString name;
    QStringList times, values;
    bool total = false;
    double interval = 0, begin = 0, smooth = -1;
    bool smoothStep = false;
    AnalyticAmplitude analytic;
    bool valid() const {
      return analytic.kind.isEmpty()
                 ? times.size() >= 2 && times.size() == values.size()
                 : analytic.error().isEmpty();
    }
    // Always compute from the first sample, avoiding cumulative drift.
    static QString timeAt(double first, double delta, qsizetype i) {
      const double t = std::fma(double(i), delta, first);
      if (!(first >= 0 && delta > 0 && std::isfinite(t)) ||
          (i > 0 && t <= std::fma(double(i - 1), delta, first)))
        return {};
      return QString::number(t, 'g', 17);
    }
    QVariantMap parameters() const {
      if (!analytic.kind.isEmpty())
        return analytic.parameters(total);
      QVariantMap fields{{"type", "PiecewiseLinear"},
                         {"x", times.join(' ')},
                         {"y", values.join(' ')},
                         {"_cae_time", total ? "total" : "step"}};
      if (smoothStep)
        fields["_cae_smooth_step"] = true;
      if (interval > 0)
        fields["_cae_interval"] = interval;
      if (smooth >= 0)
        fields["_cae_smooth"] = smooth;
      return fields;
    }
    // Tables have already passed the strict ordering and length checks
    // in read(). Use the end values beyond their tabulated time range.
    double sample(double t) const {
      if (!analytic.kind.isEmpty())
        return analytic.sample(t);
      auto upper = std::lower_bound(
          times.cbegin(), times.cend(), t,
          [](const QString &a, double b) { return a.toDouble() < b; });
      if (upper == times.cbegin())
        return values.first().toDouble();
      if (upper == times.cend())
        return values.last().toDouble();
      int i = int(upper - times.cbegin());
      double left = times[i - 1].toDouble();
      double fraction = (t - left) / (times[i].toDouble() - left);
      if (smoothStep)
        fraction = smooth_step::weight(fraction);
      return (1 - fraction) * values[i - 1].toDouble() +
             fraction * values[i].toDouble();
    }
  };
  QMap<QString, Table> amplitudes;
  QList<Force> forces;
  QSet<int> resetForces;
  QList<Step> steps;
  QList<Restraint> restraints;
  bool switchedBoundaries() const {
    if (steps.size() < 2)
      return false;
    for (const auto &bc : restraints)
      if (bc.ramp || !bc.amplitude.isEmpty())
        return true;
    return false;
  }
  QString warning;
  // Each uninterrupted load has one tree object. Later events use stable step
  // IDs at import time. A missing event means propagate the previous state.
  struct ForcePlan {
    QMap<int, QMap<QString, QStringList>> vectors;
    QMap<QPair<int, QString>, QMap<int, QVariantMap>> changes;
    QStringList summary;
    QString error;
    // CAE assigns a single amplitude per load. Keep separate rows for
    // directions that may use different amplitude histories on the same set.
    struct Component {
      int step;
      QString set;
      QVariantMap params;
      QMap<int, QVariantMap> changes;
    };
    QList<Component> timed;
  };

  ForcePlan resolveForces(const QMap<QString, QSet<int>> &sets,
                          const QMap<int, int> &restrained) const {
    auto fail = [](QString message) { return ForcePlan{{}, {}, {}, message}; };
    struct Sum {
      int count = 0;
      double value = 0;
      bool ramp = false;
      // Opposite coefficients on different curves need not cancel.
      // Keep one coefficient per amplitude and group only like terms.
      QMap<QString, double> terms;
      bool varying = false;
    };
    QSet<QString> timedSets;
    using Directions = QMap<int, Sum>;
    using Loads = QMap<QString, Directions>;
    QMap<int, Loads> grouped;
    for (int step : resetForces)
      grouped.insert(step, {});
    for (const auto &f : forces) {
      const auto members = sets.constFind("N:" + f.set);
      if (members == sets.cend() || members->isEmpty())
        return fail("集中力节点集不存在或为空 · " + f.set);
      if (f.axis < 1 || f.axis > 3 || f.step < 0 || f.step >= steps.size())
        return fail("集中力的步或方向无效 · " + f.set);
      if (steps.at(f.step).params.isEmpty())
        return fail("跨步载荷缺少分析步参数 · " + f.set);
      auto &axis = grouped[f.step][f.set][f.axis];
      if (f.ramp || !f.amplitude.isEmpty()) {
        timedSets.insert(f.set);
        axis.varying = true;
      }
      axis.ramp |= f.ramp;
      auto &coefficient = axis.terms[f.amplitude];
      coefficient += f.value;
      ++axis.count;
      if (!std::isfinite(coefficient))
        return fail("集中力分量相加超出范围 · " + f.set);
      if (f.amplitude.isEmpty())
        axis.value = coefficient;
      if (coefficient == 0)
        axis.terms.remove(f.amplitude);
    }
    QList<double> ends;
    for (const auto &step : steps)
      ends << (ends.isEmpty() ? 0. : ends.last()) +
                  step.params.value("end_time").toDouble();
    ForcePlan plan;
    Loads active;
    QMap<QString, int> created;
    QMap<QPair<QString, int>, QList<int>> components;
    int overlapCount = 0;
    QStringList samples;
    for (auto step = grouped.cbegin(); step != grouped.cend(); ++step) {
      int index = step.key();
      const auto &name = steps.at(index).name;
      bool reset = resetForces.contains(index);
      const bool rampStep =
          steps.at(index).params.value("_cae_force_ramp").toBool();
      QVariantMap off{{"_active", false}};
      if (rampStep)
        off["_cf_unload"] = true;
      if (reset) {
        if (rampStep && !active.empty())
          plan.summary << name + " · 原集中力在本步线性卸载至零";
        plan.summary << name + (step->isEmpty()
                                    ? " · OP=NEW 清除全部集中力"
                                    : " · OP=NEW 先清除，再按本步重新施加");
        for (const auto &rows : components)
          for (int row : rows)
            plan.timed[row].changes[index] = off;
        components.clear();
        for (auto prior = created.cbegin(); prior != created.cend(); ++prior)
          plan.changes[{prior.value(), prior.key()}][index] = off;
        active.clear();
        created.clear();
      }
      for (auto set = step->cbegin(); set != step->cend(); ++set) {
        const auto &target = set.key();

        auto &state = active[target];
        int mask = 0;
        for (auto axis = set->cbegin(); axis != set->cend(); ++axis) {
          const int direction = axis.key();
          if (state.value(direction).count > 1)
            return fail(
                QString("跨步修改重复集中力请用 OP=NEW 重新指定 · %1 CF%2")
                    .arg(target)
                    .arg(direction));
          if (timedSets.contains(target)) {
            const auto key = qMakePair(target, direction);
            const auto previous = components.take(key);
            if (axis->terms.empty() && !previous.empty()) {
              if (axis->ramp)
                plan.summary << QString("%1 · %2 CF%3 线性卸载至零")
                                    .arg(name, target)
                                    .arg(direction);
              for (int row : previous)
                plan.timed[row].changes[index] =
                    axis->ramp ? off : QVariantMap{{"_active", false}};
            }
            if (axis->terms.size() > 1) {
              plan.summary
                  << QString("%1 · %2 CF%3 · %4 条不同幅值逐时相加，分行保留")
                         .arg(name, target)
                         .arg(direction)
                         .arg(axis->terms.size());
              // Sample each curve on its own clock before summing.
              // This short report describes the source deck before edits.
              const double span =
                  steps[index].params.value("end_time").toDouble();
              for (int k = index; k < steps.size() && k - index < 12; ++k) {
                if (k > index && resetForces.contains(k))
                  break;
                double sum = 0;
                for (auto term = axis->terms.cbegin();
                     term != axis->terms.cend(); ++term) {
                  double factor = 1;
                  if (!term.key().isEmpty()) {
                    auto curve = amplitudes.constFind(term.key().toUpper());
                    if (curve == amplitudes.cend() || !curve->valid())
                      return fail("集中力幅值无效 · " + term.key());
                    factor = curve->sample(curve->total ? ends[k] : span);
                  }
                  sum += term.value() * factor;
                }
                if (!std::isfinite(sum))
                  return fail("集中力步末叠加超出范围 · " + target);
                plan.summary << QString("%1 步末 · %2 每节点 CF%3 = %4")
                                    .arg(steps[k].name, target)
                                    .arg(direction)
                                    .arg(sum, 0, 'g', 16);
              }
            }
            for (auto term = axis->terms.cbegin(); term != axis->terms.cend();
                 ++term) {
              const auto &curve = term.key();
              const bool ramp = curve.isEmpty() && axis->ramp;
              const auto amount = QString::number(term.value(), 'g', 16);
              QStringList values{"0", "0", "0"};
              values[direction - 1] = amount;
              QVariantMap fields{{"components", values.join(" ")}};
              if (ramp)
                fields["force_ramp"] = true;
              if (!curve.isEmpty())
                fields["function"] = curve;
              // Only a single prior definition can be modified. An
              // unlabelled ramp sorts first and carries the prior value.
              auto &rows = components[key];
              if (!previous.empty() && rows.empty()) {
                if (!ramp)
                  fields["force_ramp"] = QVariant();
                if (curve.isEmpty())
                  fields["function"] = QVariant();
                rows << previous.first();
                plan.timed[rows.first()].changes[index] = fields;
              } else {
                rows << plan.timed.size();
                plan.timed.append(
                    ForcePlan::Component{index, target, fields, {}});
              }
              plan.summary << QString("%1 · %2 CF%3 = %4 × %5")
                                  .arg(name, target)
                                  .arg(direction)
                                  .arg(amount, ramp              ? "线性斜坡"
                                               : curve.isEmpty() ? "恒定"
                                                                 : curve);
            }
          }
          mask |= 1 << (direction - 1);
          if (axis->terms.empty())
            state.remove(direction);
          else
            state[direction] = axis.value();
        }
        if (state.isEmpty()) {
          active.remove(target);
          if (created.contains(target))
            plan.changes[{created.take(target), target}][index] = {
                {"_active", false}};
          if (!timedSets.contains(target))
            plan.summary << name + " · " + target +
                                " 分量为零或抵消，本步不施加";
          continue;
        }
        if (timedSets.contains(target))
          continue;
        QStringList vector;
        for (int dir = 1; dir <= 3; ++dir)
          vector << QString::number(state.value(dir).value, 'g', 16);
        if (!created.contains(target)) {
          plan.vectors[index][target] = vector;
          created.insert(target, index);
        } else {
          // An explicit NEW or a restart after deactivation must not inherit
          // components from a previous loading window.
          auto &patch = plan.changes[{created.value(target), target}][index];
          patch = {{"_active", true}, {"components", vector.join(" ")}};
          if (mask != 7)
            patch["_cf_mask"] = mask;
          plan.summary << name + " · OP=MOD " + target + " → " +
                              vector.join(" ");
        }
      }
      // Distinct sets remain separate, including at shared nodes. Recompute
      // the resultant from all live components, not just this step's cards.
      QMap<QPair<int, int>, Sum> totals;
      for (auto set = active.cbegin(); set != active.cend(); ++set) {
        for (int node : *sets.constFind("N:" + set.key()))
          for (auto axis = set->cbegin(); axis != set->cend(); ++axis) {
            if (restrained.value(node) & (1 << axis.key()))
              return fail("集中力与节点约束重复 · " + set.key());
            auto &sum = totals[{node, axis.key()}];
            sum.varying |= axis->varying;
            sum.value += axis->value;
            if (!std::isfinite(sum.value))
              return fail("共享节点合力超出范围 · " + set.key());
            ++sum.count;
          }
      }
      for (auto i = totals.cbegin(); i != totals.cend(); ++i) {
        if (i->count < 2)
          continue;
        if (++overlapCount <= 12)
          samples << QString("%1 · 节点 %2 · CF%3 = %4")
                         .arg(name)
                         .arg(i.key().first)
                         .arg(i.key().second)
                         .arg(!i->varying ? QString::number(i->value, 'g', 16)
                                          : QString("按各自幅值逐时叠加"));
      }
    }
    if (overlapCount) {
      plan.summary
          << QString("逐步叠加 · %1 个共享节点自由度，保留各集合的独立载荷。")
                 .arg(overlapCount);
      plan.summary << samples;
      if (overlapCount > 12)
        plan.summary << QString("另有 %1 项未列出").arg(overlapCount - 12);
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
    QString card, tableKey, boundaryTable, forceOp, forceTable;
    auto scalar = [](QString text, double &value) {
      bool ok = false;
      value = text.trimmed().toUpper().replace('D', 'E').toDouble(&ok);
      return ok && std::isfinite(value);
    };
    QSet<QString> names;
    int limit = 100, amplitudeWidth = 0, priorWidth = 0;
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
      if (!instantaneous)
        p["_cae_force_ramp"] = true;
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
          forceOp.clear();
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
        } else if (card == "*CLOAD") {
          if (!active)
            return unsupported("集中力必须定义在分析步内");
          forceTable.clear();
          QString mode = "OP=MOD";
          QSet<QString> keys;
          for (const auto &option : options) {
            auto key = option.section('=', 0, 0).trimmed().toUpper();
            auto value = option.section('=', 1).trimmed().toUpper();
            if (keys.contains(key))
              return unsupported("重复集中力选项 " + key);
            keys << key;
            if (key == "OP" && (value == "NEW" || value == "MOD"))
              mode = "OP=" + value;
            else if (key == "AMPLITUDE" && !value.isEmpty())
              forceTable = value;
            else
              return unsupported("未映射的集中力选项 " + option);
          }
          if (!forceOp.isEmpty() && forceOp != mode)
            return unsupported("同一步的所有集中力必须使用相同 OP");
          forceOp = mode;
          if (mode == "OP=NEW")
            result.resetForces.insert(result.steps.size() - 1);
        } else if (card == "*AMPLITUDE" || card == "*BOUNDARY") {
          bool table = card == "*AMPLITUDE";
          Table curve;
          bool spaced = false;
          boundaryTable.clear();
          QSet<QString> keys;
          for (const auto &option : options) {
            auto key = option.section('=', 0, 0).trimmed().toUpper();
            if (table)
              key.remove(' ');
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
            else if (table && key == "DEFINITION" && value == "EQUALLYSPACED")
              spaced = true;
            else if (table && key == "DEFINITION" && value == "SMOOTHSTEP")
              curve.smoothStep = true;
            else if (table && key == "DEFINITION" &&
                     !AnalyticAmplitude::title(value).isEmpty())
              curve.analytic.kind = value;
            else if (table && key == "FIXEDINTERVAL") {
              if (!scalar(rawValue, curve.interval) || curve.interval <= 0)
                return unsupported("固定间隔必须为有限正数");
            } else if (table && key == "BEGIN") {
              if (!scalar(rawValue, curve.begin) || curve.begin < 0)
                return unsupported("幅值起始时间必须为非负有限数");
            } else if (table && key == "SMOOTH") {
              if (!scalar(rawValue, curve.smooth) || curve.smooth < 0 ||
                  curve.smooth > .5)
                return unsupported("平滑系数须在 0 到 0.5 之间");
            } else if (table && ((key == "VALUE" && value == "RELATIVE") ||
                                 (key == "DEFINITION" && value == "TABULAR")))
              continue;
            else if (!table && key == "AMPLITUDE" && !rawValue.isEmpty())
              boundaryTable = rawValue.toUpper();
            else if (!table && key == "OP" && value == "MOD" && active)
              continue;
            else if (!table && key == "TYPE" && value == "DISPLACEMENT")
              continue;
            else
              return unsupported("未映射的选项 " + card + " " + option);
          }
          if (table) {
            if (!curve.analytic.kind.isEmpty() && keys.contains("SMOOTH"))
              return unsupported("周期、调制和指数衰减不使用平滑系数");
            if (curve.smoothStep && keys.contains("SMOOTH"))
              return unsupported("平滑阶跃幅值不使用平滑系数");
            if (spaced && !keys.contains("FIXEDINTERVAL"))
              return unsupported("等间隔幅值缺少 FIXED INTERVAL");
            if (!spaced &&
                (keys.contains("BEGIN") || keys.contains("FIXEDINTERVAL")))
              return unsupported("BEGIN 和 FIXED INTERVAL 仅用于等间隔幅值");
            amplitudeWidth = priorWidth = 0;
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
            !std::isfinite(value))
          return unsupported("仅支持有限的三个平移力分量");
        result.forces.append(Force{
            fields[0].trimmed().toUpper(), int(result.steps.size() - 1), axis,
            value, forceTable, !instantaneous && forceTable.isEmpty()});
      } else if (card == "*AMPLITUDE") {
        auto &curve = result.amplitudes[tableKey];
        if (!curve.analytic.kind.isEmpty()) {
          auto &a = curve.analytic;
          if (a.values.empty()) {
            if (fields.size() != (a.kind == "MODULATED" ? 5 : 4))
              return unsupported("幅值参数个数不正确 · " + curve.name);
          } else if (a.kind != "PERIODIC" || fields.empty() ||
                     fields.size() > 8 || fields.size() % 2 ||
                     (priorWidth && priorWidth != 8)) {
            return unsupported(
                "调制和衰减限一行，周期系数每行四对，仅末行可少于四对");
          } else
            priorWidth = fields.size();
          for (const auto &field : fields) {
            double v;
            if (!scalar(field, v))
              return unsupported("幅值参数须为有限数值");
            a.values << v;
          }
          continue;
        }
        if (curve.interval > 0) {
          // One sample per line, or eight except on the final line.
          if (!amplitudeWidth)
            amplitudeWidth = fields.size() == 1 ? 1 : 8;
          if (fields.empty() || fields.size() > amplitudeWidth ||
              (priorWidth && priorWidth != amplitudeWidth))
            return unsupported(
                "等间隔幅值须每行一个数，或每行八个数且仅末行可少于八个");
          priorWidth = fields.size();
          for (const auto &field : fields) {
            double y;
            auto time =
                Table::timeAt(curve.begin, curve.interval, curve.times.size());
            if (time.isEmpty() || !scalar(field, y))
              return unsupported("幅值须有限，推算的时间必须有限且严格递增");
            curve.times << time;
            curve.values << QString::number(y, 'g', 17);
          }
          continue;
        }
        if (fields.empty() || fields.size() % 2 || fields.size() > 8)
          return unsupported("表格幅值每行应为一至四对时间与数值");
        if (curve.smoothStep) {
          if (!amplitudeWidth)
            amplitudeWidth = fields.size() == 2 ? 2 : 8;
          if (fields.size() > amplitudeWidth ||
              (priorWidth && priorWidth != amplitudeWidth))
            return unsupported(
                "平滑阶跃须每行一对，或每行四对且仅末行可少于四对");
          priorWidth = fields.size();
        }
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
      if (!curve.valid())
        return unsupported((curve.analytic.kind.isEmpty()
                                ? QString("幅值至少需要两个时间点")
                                : curve.analytic.error()) +
                           " · " + curve.name);
    for (const auto &bc : result.restraints)
      if (!bc.amplitude.isEmpty() && !result.amplitudes.contains(bc.amplitude))
        return unsupported("找不到位移幅值 " + bc.amplitude);
    for (auto &force : result.forces) {
      if (force.amplitude.isEmpty())
        continue;
      if (!result.amplitudes.contains(force.amplitude))
        return unsupported("找不到集中力幅值 " + force.amplitude);
      force.amplitude = result.amplitudes.value(force.amplitude).name;
    }
    QString ramp;
    for (auto &bc : result.restraints) {
      // Keep a target value, including return-to-zero, in the editable
      // history. The preceding end value is only known at projection time.
      if (result.steps.size() > 1 && bc.step >= 0 && bc.amplitude.isEmpty()) {
        bc.ramp = true;
        continue;
      }
      if (bc.magnitude == 0 && bc.amplitude.isEmpty())
        continue;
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
