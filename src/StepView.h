#pragma once
#include "AnalyticAmplitude.h"
#include "ContactProperties.h"
#include "SmoothStepAmplitude.h"
#include "gmp/PhysicalGroupManifest.h"
#include "gmp/ProjectStore.h"
#include <QJsonDocument>
#include <QScopeGuard>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace gmp::step_view {
// Only the UI needs the propagation history. Never pass UI keys to MOOSE.
inline QString key(const QVariantMap &p) {
  return p.value("_cae_request").toString();
}
inline QVariantMap changes(const QVariantMap &p) {
  return QJsonDocument::fromJson(p.value("_cae_updates").toString().toUtf8())
      .toVariant()
      .toMap();
}
inline void setChanges(QVariantMap &p, const QVariantMap &m) {
  p["_cae_updates"] = QString::fromUtf8(
      QJsonDocument::fromVariant(m).toJson(QJsonDocument::Compact));
}
inline QVariantMap at(QVariantMap p, const QStringList &steps, QString step,
                      QString *state = nullptr) {
  auto start = p.value("_cae_start", "Initial").toString();
  auto updates = changes(p);
  QString status = "未创建";
  bool on = false;
  for (auto id : steps) {
    if (id == start) {
      on = true;
      status = "已创建";
    } else if (status != "未创建") {
      auto delta = updates.value(id).toMap();
      delta.remove("_cf_unload");
      if (delta.contains("_active"))
        on = delta.take("_active").toBool();
      if (delta.contains("_cf_mask")) {
        int mask = delta.take("_cf_mask").toInt();
        auto prior = p.value("components").toString().simplified().split(' ');
        auto next =
            delta.value("components").toString().simplified().split(' ');
        if (prior.size() == 3 && next.size() == 3 && mask > 0 && mask < 8) {
          for (int i = 0; i < 3; ++i)
            if (!(mask & (1 << i)))
              next[i] = prior[i];
          delta["components"] = next.join(" ");
        } else
          delta["components"] =
              QString(); // reject corrupt history at projection
      }
      for (const auto &k : delta.keys())
        if (delta[k].isNull())
          p.remove(k);
        else
          p[k] = delta[k];
      status = !on ? "已停用" : delta.empty() ? "已传递" : "已修改";
    }
    if (id == step)
      break;
  }
  if (state)
    *state = status;
  if (!on)
    return {};
  for (auto k : p.keys())
    if (k.startsWith("_cae_"))
      p.remove(k);
  return p;
}
inline bool pointLoadType(const QVariant &type) {
  return type == "Moment" || type == "Concentrated";
}
// F = M cross (A-B) / |A-B|^2 at A and -F at B for a perpendicular lever.
inline QList<QVariantMap>
pointSources(const QVariantMap &p, QString *error,
             const PhysicalGroupManifest *mesh = nullptr,
             bool resolvedCouple = false) {
  error->clear();
  QList<QVariantMap> result;
  QStringList axes = {"disp_x", "disp_y", "disp_z"};
  bool ok = false;
  double vector[3] = {};
  QStringList parts = p.value("components").toString().simplified().split(' ');
  if (!p.contains("components")) {
    // Existing scalar loads retain their original direction on edit.
    int axis = axes.indexOf(p.value("variable").toString());
    if (axis >= 0) {
      parts = {"0", "0", "0"};
      parts[axis] = p.value("value").toString();
    }
  }
  for (int k = 0; k < 3; k++) {
    vector[k] = parts.value(k).toDouble(&ok);
    if (parts.size() != 3 || !ok || !std::isfinite(vector[k])) {
      *error = "请填写三个有限的力或力矩分量";
      return {};
    }
  }
  if (!vector[0] && !vector[1] && !vector[2]) {
    *error = "至少一个分量须为非零值";
    return {};
  }
  if (p.contains("node_selection") || p.contains("node_set") ||
      p.contains("node_targets") || p.contains("node_mesh_sha256")) {
    const auto name = p.value("node_set").toString();
    const auto targets = p.value("node_targets").toMap();
    const bool picked = p.contains("node_selection");
    if (!mesh || mesh->mesh_sha256.isEmpty() ||
        p.value("node_mesh_sha256") != mesh->mesh_sha256 || targets.empty() ||
        p.value("type") != "Concentrated" || p.contains("node_a") ||
        p.contains("point") ||
        (picked
             ? p.value("node_selection") != "viewport" || p.contains("node_set")
             : name.isEmpty() || !mesh->has_group(name, 0) ||
                   targets.size() != mesh->group(name).element_count)) {
      *error = picked ? "视口节点或网格已失效，请重新选择节点"
                      : "节点集或网格已失效，请重新选择节点集 · " + name;
      return {};
    }
    for (auto it = targets.cbegin(); it != targets.cend(); ++it) {
      auto node = it.value().toMap();
      auto id = it.key().toLongLong();
      if (id <= 0 || QString::number(id) != it.key() ||
          !mesh->has_group(node.value("block").toString(), mesh->mesh_dim)) {
        *error = "节点编号或所在实体无效 · " + it.key();
        return {};
      }
      result += pointSources({{"type", "Concentrated"},
                              {"components", p.value("components")},
                              {"block", node.value("block")},
                              {"point", node.value("point")}},
                             error);
      if (!error->isEmpty())
        return {};
    }
    return result;
  }
  const bool moment = p.value("type") == "Moment";
  double x[2][3] = {};
  QStringList positions;
  for (int j = 0; j < (moment ? 2 : 1); ++j) {
    auto point =
        p.value(j ? "point_b" : "point").toString().simplified().split(' ');
    if (point.size() != 3) {
      *error = "节点不在所选实体中，请重新输入节点编号";
      return {};
    }
    for (int k = 0; k < 3; ++k) {
      x[j][k] = point[k].toDouble(&ok);
      if (!ok || !std::isfinite(x[j][k])) {
        *error = "节点坐标无效";
        return {};
      }
    }
    positions << point.join(" ");
  }
  auto add = [&](int node, int direction, double value) {
    result.append(QVariantMap{{"type", "ConstantPointSource"},
                              {"variable", axes[direction]},
                              {"point", positions[node]},
                              {"point_not_found_behavior", "ERROR"},
                              {"value", QString::number(value, 'g', 16)},
                              {"block", p.value("block")}});
  };
  if (!moment || resolvedCouple) {
    // A pre-resolved ramp already contains the signed force on A.
    // Its mask requests the same directions with opposite sign at B.
    for (int k = 0; k < 3; k++)
      if (vector[k] != 0) {
        add(0, k, vector[k]);
        if (moment)
          add(1, k, -vector[k]);
      }
    return result;
  }
  double r[3];
  for (int k = 0; k < 3; ++k)
    r[k] = x[0][k] - x[1][k];
  double length = std::hypot(r[0], r[1], r[2]);
  double norm = std::hypot(vector[0], vector[1], vector[2]);
  if (!(length > 0 && std::isfinite(length) && std::isfinite(norm))) {
    *error = "两个节点必须不同，力臂须垂直于力矩矢量";
    return {};
  }
  double dot = 0;
  for (int k = 0; k < 3; k++) {
    r[k] /= length;
    dot += r[k] * (vector[k] / norm);
  }
  if (std::abs(dot) > 1e-10) {
    *error = "两个节点必须不同，力臂须垂直于力矩矢量";
    return {};
  }
  for (int k = 0; k < 3; k++) {
    int a = (k + 1) % 3, b = (k + 2) % 3;
    double force = (vector[a] * r[b] - vector[b] * r[a]) / length;
    if (!std::isfinite(force)) {
      *error = "力偶数值溢出";
      return {};
    }
    if (force != 0) {
      add(0, k, force);
      add(1, k, -force);
    }
  }
  if (result.empty())
    *error = "等效力偶低于数值精度";
  return result;
}
inline QString curveTime(const QVariantMap &table) {
  QString time = "t";
  double origin = table.value("_cae_origin").toDouble();
  if (!std::isfinite(origin))
    return {};
  if (origin != 0)
    time = "(t-(" + AnalyticAmplitude::number(origin) + "))";
  if (table.contains("_cae_limit")) {
    double limit = table.value("_cae_limit").toDouble();
    if (!(limit > 0) || !std::isfinite(limit))
      return {};
    time = "min(" + time + "," + AnalyticAmplitude::number(limit) + ")";
  }
  return time;
}
inline bool scalableAmplitude(const QVariantMap &table) {
  return table.value("type") == "PiecewiseLinear" ||
         table.contains("_cae_definition");
}
inline bool curvedAmplitude(const QVariantMap &table) {
  return table.value("_cae_smooth_step").toBool() ||
         table.contains("_cae_definition");
}
inline bool scaleAmplitude(QVariantMap &table, double scale) {
  if (!std::isfinite(scale))
    return false;
  if (table.contains("_cae_definition")) {
    table["_cae_scale"] = scale;
    return true;
  }
  auto y =
      table.value("y").toString().simplified().split(' ', Qt::SkipEmptyParts);
  const auto x =
      table.value("x").toString().simplified().split(' ', Qt::SkipEmptyParts);
  if (table.value("type") != "PiecewiseLinear" || y.size() < 2 ||
      x.size() != y.size())
    return false;
  double last = -1;
  for (const auto &sample : x) {
    bool ok;
    const double t = sample.toDouble(&ok);
    if (!ok || !std::isfinite(t) || t < 0 || t <= last)
      return false;
    last = t;
  }
  for (auto &value : y) {
    bool ok;
    auto product = scale * value.toDouble(&ok);
    if (!ok || !std::isfinite(product))
      return false;
    value = QString::number(product, 'g', 16);
  }
  table["y"] = y.join(" ");
  return true;
}
inline void stripAmplitudeMetadata(QVariantMap &fields) {
  for (auto key : {"_cae_time", "_cae_interval", "_cae_smooth"})
    fields.remove(key);
}
inline QList<ProjectModelEntry>
projectSingle(const QList<ProjectModelEntry> &entries,
              QStringList *issues = nullptr,
              QMap<qsizetype, ProjectModelEntry> *sources = nullptr,
              const PhysicalGroupManifest *mesh = nullptr,
              const QStringList &verifiedTie = {}) {
  QStringList steps{"Initial"}, active;
  bool managed = false;
  QMap<QString, QVariantMap> functions, periods;
  for (const auto &e : entries) {
    if (e.kind == "Functions") {
      functions[e.name] = e.params;
      stripAmplitudeMetadata(functions[e.name]);
    }
    if (e.kind != "Steps")
      continue;
    steps << e.id;
    auto &period = periods[e.id];
    period = e.params;
    period.remove("_cae_force_ramp");
    // YAML restores numeric form fields as numbers. Compare and serialize
    // identical tolerances the same way before and after a round trip.
    if (e.params.contains("_cae_disabled")) {
      for (auto key : {"nl_rel_tol", "nl_abs_tol"}) {
        bool ok = false;
        auto tol = period.value(key).toDouble(&ok);
        if (ok && std::isfinite(tol))
          period[key] = tol;
      }
    }
    if (!e.params.value("_cae_disabled").toBool())
      active << e.id;
    managed |= e.params.contains("_cae_disabled");
  }
  // Opt-in total-time continuation. A single Transient preserves all material
  // history. Never collapse a change of procedure, controls or effective state.
  bool joined = managed && active.size() > 1 &&
                periods.value(active.first()).value("_cae_join").toBool();
  if (joined) {
    QVariantMap settings;
    double duration = 0;
    qint64 limit = 0;
    for (const auto &id : active) {
      auto config = periods.value(id);
      config.remove("_cae_join");
      config.remove("_cae_switch");
      double span = config.take("end_time").toDouble();
      int count = config.take("num_steps").toInt();
      if (settings.empty())
        settings = config;
      limit += count;
      duration += span;
      if (config.value("type") != "Transient" ||
          config.value("start_time").toDouble() != 0 || settings != config ||
          count < 1 || !(span > 0) || !std::isfinite(duration) ||
          limit > 2147483647) {
        if (issues)
          *issues << "连续求解仅支持从零起算、过程和增量控制一致的瞬态步";
        joined = false;
        break;
      }
    }
    if (joined)
      for (const auto &e : entries) {
        if (!e.params.contains("_cae_start"))
          continue;
        auto initial = at(e.params, steps, active.first());
        for (const auto &id : active)
          if (initial != at(e.params, steps, id)) {
            if (issues)
              *issues
                  << e.name +
                         " · "
                         "连续求解要求各步有效定义不变，请恢复传递或分步检查";
            joined = false;
            break;
          }
      }
    if (joined) {
      auto &p = periods[active.first()];
      p["end_time"] = QString::number(duration, 'g', 16);
      p["num_steps"] = QString::number(limit);
    }
  }
  if (issues && managed && active.size() != 1 && !joined)
    *issues << "当前求解器只接受一个活动分析步，请恢复一个步骤或抑制其余步骤。";
  auto step = active.value(0, "Initial");
  QList<ProjectModelEntry> result;
  QString interval, fieldFrequency;
  int cfSerial = 0;
  QMap<QString, QString> constrained;
  QSet<QString> variables;
  const auto properties = contact::index(entries);
  for (const auto &source : entries) {
    if (source.kind == "InteractionProperties")
      continue;
    // Associate validation diagnostics with their tree object, even for
    // unsupported objects that must be excluded from the solver projection.
    auto first = issues ? issues->size() : 0;
    auto collect = qScopeGuard([&] {
      if (sources && issues)
        for (auto i = first; i < issues->size(); ++i)
          sources->insert(i, source);
    });
    auto e = source;
    auto &p = e.params;
    if (e.kind == "Functions")
      stripAmplitudeMetadata(p);
    if ((e.kind == "Steps" || e.kind == "Constraints" ||
         e.kind == "Interactions") &&
        p.take("_cae_disabled").toBool())
      continue;
    if (e.kind == "Steps") {
      if (joined && e.id != step)
        continue;
      if (joined) {
        p = periods.value(e.id, p);
        p.remove("_cae_disabled");
      }
      p.remove("_cae_force_ramp");
      p.remove("_cae_join");
      p.remove("_cae_switch");
      p.remove("_cae_procedure");
    }
    if (p.contains("_cae_start")) {
      auto origin = p.value("_cae_start").toString();
      if (!steps.contains(origin)) {
        if (issues)
          *issues << e.name + " 的创建步已删除，请重新指定。";
        continue;
      }
      auto role = key(p);
      p = at(p, steps, step);
      if (p.isEmpty())
        continue;
      if (role == "history") {
        for (auto key :
             {"times_start", "times_end", "times_name", "times_interval"})
          p.remove(key);
      }
      if (role == "field") {
        const bool timed = p.value("times_enabled", true).toBool();
        const QString frequency = timed ? "interval" : "increment";
        if (issues && !fieldFrequency.isEmpty() && frequency != fieldFrequency)
          *issues << e.name + " · 同一 Exodus 文件不能混用每个增量与等时间间隔";
        fieldFrequency = frequency;
        if (!timed) {
          for (auto key :
               {"times_start", "times_end", "times_interval", "times_name"})
            p.remove(key);
        }
        auto period = periods.value(step);
        if (timed && !period.isEmpty()) {
          if (issues && period.value("type") == "Steady")
            *issues << e.name + " · 稳态过程不能使用等时间间隔输出";
          p["times_end"] = period.value("end_time", "1");
          p["times_start"] = period.value("start_time", "0");
        }
        auto dt = p.value("times_interval").toString();
        if (issues && timed && !interval.isEmpty() &&
            dt.toDouble() != interval.toDouble())
          *issues << e.name +
                         " · 同一个 Exodus 文件的场请求必须使用相同时间间隔";
        interval = dt;
        for (auto v : p.value("field_outputs")
                          .toString()
                          .simplified()
                          .split(' ', Qt::SkipEmptyParts)) {
          if (issues && variables.contains(v))
            *issues << e.name + " · 场变量重复 " + v;
          variables << v;
        }
      }
      if (e.kind == "BC" && p.contains("amplitude_scale")) {
        double scale = p.take("amplitude_scale").toDouble();
        auto source = p.value("function").toString();
        if (scale != 1) {
          auto fn = functions.value(source);
          auto name = "cae_scaled_" + e.name;
          if (functions.contains(name) || !scaleAmplitude(fn, scale)) {
            if (issues)
              *issues << e.name + " · 幅值缩放无效或派生函数名重复";
          } else {
            result << ProjectModelEntry{e.id + "/scaled", {}, name,
                                        "Functions",      {}, fn};
            p["function"] = name;
          }
        }
      }
      if (e.kind == "BC" && p.value("type") == "Encastre") {
        for (auto axis : {"x", "y", "z"}) {
          auto part = e;
          part.name += "_" + QString(axis);
          part.id += "/" + QString(axis);
          part.params["type"] = "DirichletBC";
          part.params["variable"] = "disp_" + QString(axis);
          result << part;
        }
        continue;
      }
    }
    if (e.kind == "Loads" && pointLoadType(p.value("type"))) {
      QString error;
      const auto ramps = p.value("force_profiles").toMap();
      auto parts = pointSources(p, &error, mesh, !ramps.empty());
      if (issues && !error.isEmpty())
        *issues << e.name + " · " + error;
      const auto amplitude = p.value("function").toString();
      QMap<QString, QString> scaled;
      int index = 0;
      for (auto source : parts) {
        if (!amplitude.isEmpty() || !ramps.isEmpty()) {
          // FunctionDiracSource expects the actual force, not a relative
          // amplitude. Share a scaled function across nodes of the same set.
          auto coefficient = source.take("value").toString();
          const auto axis = source.value("variable").toString();
          const auto key =
              ramps.isEmpty() ? coefficient : axis + "/" + coefficient;
          if (!scaled.contains(key)) {
            auto table = ramps.isEmpty() ? functions.value(amplitude)
                                         : ramps.value(axis).toMap();
            if (!scaleAmplitude(table, coefficient.toDouble())) {
              if (issues)
                *issues << e.name + " · 集中力或力矩幅值无效或缩放超出范围 · " +
                               amplitude;
              break;
            }
            QString name;
            do
              name = "gmp_cf_" + QString::number(++cfSerial);
            while (functions.contains(name));
            result << ProjectModelEntry{e.id + "/" + name, {}, name,
                                        "Functions",       {}, table};
            scaled[key] = name;
          }
          source["type"] = "FunctionDiracSource";
          source["function"] = scaled.value(key);
        }
        auto item = e;
        item.params = source;
        if (parts.size() > 1)
          item.name += (p.value("type") == "Moment" ? "_couple_" : "_cf_") +
                       QString::number(++index);
        result << item;
      }
      continue;
    }
    if (e.kind == "Constraints") {
      auto region = p.value("secondary").toString();
      if (!region.isEmpty()) {
        if (issues && constrained.contains(region))
          *issues << e.name + " · 区域 " + region + " 与约束 " +
                         constrained.value(region) + " 重复";
        constrained[region] = e.name;
      }
    }
    if (e.kind == "Interactions" && !contact::resolve(p, properties)) {
      if (issues)
        *issues << e.name + " · 接触属性不存在或参数无效，请重新指定。";
      continue;
    }
    if (e.kind == "Interactions" && p.value("sliding") == "small") {
      if (issues)
        *issues << e.name + " · "
                            "小滑移仅保存定义，当前求解映射不支持。请抑制或改为"
                            "有限滑移。";
      continue;
    }
    if (e.kind == "Constraints" && p.value("type") == "Tie" &&
        p.value("tie_method") == "node" && verifiedTie.isEmpty()) {
      if (issues)
        *issues << e.name + " · 节点到面绑定仅保存定义，请改选面到面或抑制后提交。";
      continue;
    }
    if (e.kind == "Constraints" && p.value("type") == "Tie" &&
        verifiedTie == QStringList{p.value("primary").toString(),
                                   p.value("secondary").toString()} &&
        QStringList{"default", "surface", "node"}.contains(
            p.value("tie_method", "default").toString())) {
      result << e;
      continue;
    }
    if (e.kind == "Constraints" ||
        (e.kind == "Interactions" && p.value("type") != "Contact")) {
      if (issues)
        *issues << e.name + " · " + p.value("type").toString() +
                       " 仅保存定义，当前求解映射不支持。请抑制或删除后提交。";
      continue;
    }
    result << e;
  }
  // Scale the editable points before compiling both source and derived curves.
  for (auto &entry : result) {
    if (entry.kind != "Functions" || !curvedAmplitude(entry.params))
      continue;
    auto time = curveTime(entry.params);
    auto formula =
        entry.params.contains("_cae_definition")
            ? AnalyticAmplitude::read(entry.params)
                  .expression(time,
                              entry.params.value("_cae_scale", 1.).toDouble())
            : smooth_step::expression(entry.params, time);
    if (formula.isEmpty() && issues)
      *issues << entry.name + " · 幅值的参数、时间或缩放无效";
    entry.params = {{"type", "ParsedFunction"}, {"expression", formula}};
  }
  return result;
}
// Turn a step-local table into total-time coordinates. At the end of its
// defining step Abaqus holds the final value until the condition is modified.
inline bool localTable(QVariantMap &table, double start, double end) {
  auto x =
      table.value("x").toString().simplified().split(' ', Qt::SkipEmptyParts);
  auto y =
      table.value("y").toString().simplified().split(' ', Qt::SkipEmptyParts);
  if (x.size() != y.size() || x.size() < 2)
    return false;
  QStringList times, values;
  double prev = -1, last = 0;
  for (int k = 0; k < x.size(); ++k) {
    bool validT, validV;
    double t = x[k].toDouble(&validT), value = y[k].toDouble(&validV);
    if (!validT || !validV || !std::isfinite(t) || !std::isfinite(value) ||
        t < 0 || t <= prev)
      return false;
    if (t <= end - start) {
      if (!times.isEmpty() && start + t <= times.last().toDouble())
        return false;
      times << QString::number(start + t, 'g', 17);
      values << y[k];
    } else if (prev < end - start) {
      if (times.empty() || times.first().toDouble() > start) {
        times.prepend(QString::number(start, 'g', 17));
        values.prepend(y.first());
      }
      double u = (end - start - prev) / (t - prev);
      if (table.value("_cae_smooth_step").toBool())
        u = smooth_step::weight(u);
      double v = prev < 0 ? value : last + (value - last) * u;
      if (!std::isfinite(v) || end <= times.last().toDouble())
        return false;
      times << QString::number(end, 'g', 17);
      values << QString::number(v, 'g', 17);
    }
    prev = t;
    last = value;
  }
  table["x"] = times.join(' ');
  table["y"] = values.join(' ');
  return true;
}

inline bool amplitudeAt(QVariantMap table, double t, double &value) {
  if (!(t > 0) || !std::isfinite(t))
    return false;
  if (table.contains("_cae_definition")) {
    value = AnalyticAmplitude::read(table).sample(t);
  } else {
    if (table.value("type") != "PiecewiseLinear" || !localTable(table, 0, t))
      return false;
    value = table.value("y").toString().section(' ', -1).toDouble();
  }
  return std::isfinite(value);
}
// Evaluate the last prescribed value at a change of displacement.
// Local curves hold their last value from the defining step. Total-time
// curves keep advancing during propagated steps. No extrapolated slope.
inline bool displacementEnd(const QVariantMap &p,
                            const QMap<QString, QVariantMap> &functions,
                            double localDuration, double totalTime,
                            double &out) {
  bool ok = false;
  if (p.value("type") == "DirichletBC") {
    out = p.value("value").toDouble(&ok);
    return ok && std::isfinite(out);
  }
  if (p.value("type") != "FunctionDirichletBC")
    return false;
  auto table = functions.value(p.value("function").toString());
  auto end = table.value("_cae_time") == "step" ? localDuration : totalTime;
  if (!amplitudeAt(table, end, out))
    return false;
  out *= p.value("amplitude_scale", 1).toDouble(&ok);
  return ok && std::isfinite(out);
}

// Compile a concentrated load to one actual-force table per direction.
// A changing vector need not remain parallel to its preceding value.
// The unit vector only selects point sources; the tables carry the signs.
inline bool forceRamp(QVariantMap &target, const QVariantMap &prior,
                      const QMap<QString, QVariantMap> &functions,
                      double previousDuration, double elapsed, double start,
                      double end, bool carried) {
  if (!(end > start && start >= 0 && std::isfinite(end)))
    return false;
  bool unloading = target.empty();
  if (unloading && prior.empty())
    return true;
  if (unloading)
    target = prior;
  if (!pointLoadType(target.value("type")))
    return false;
  double scale = 1;
  if (!carried && prior.contains("function")) {
    auto table = functions.value(prior.value("function").toString());
    double t = table.value("_cae_time") == "step" ? previousDuration : elapsed;
    if (!amplitudeAt(table, t, scale))
      return false;
  }
  const auto zero = QStringLiteral("0 0 0");
  auto before =
      prior.value("components", zero).toString().simplified().split(' ');
  auto after = (unloading ? zero : target.value("components").toString())
                   .simplified()
                   .split(' ');
  if (before.size() != 3 || after.size() != 3)
    return false;
  QVariantMap profiles;
  QStringList axes{"disp_x", "disp_y", "disp_z"}, mask;
  if (target.value("type") == "Moment") {
    // The linear map from moment to equivalent force uses the same
    // lever at both ends of the interval. Resolve before interpolating:
    // a ramp may change direction or remove a component altogether.
    auto resolve = [&](const QVariantMap &definition, QStringList &values) {
      if (definition.value("type") != "Moment")
        return false;
      for (auto field : {"point", "point_b", "block", "node_a", "node_b"})
        if (definition.value(field).toString() !=
            target.value(field).toString())
          return false;
      QString error;
      const auto pair = pointSources(definition, &error);
      if (!error.isEmpty() || pair.empty())
        return false;
      values = zero.split(' ');
      for (int i = 0; i < pair.size(); i += 2) {
        const auto &a = pair.at(i);
        values[axes.indexOf(a.value("variable").toString())] =
            a.value("value").toString();
      }
      return true;
    };
    if ((!prior.empty() && !carried && !resolve(prior, before)) ||
        (!unloading && !resolve(target, after)))
      return false;
  }
  for (int i = 0; i < 3; ++i) {
    bool validA, validB;
    double a = before[i].toDouble(&validA) * scale,
           b = after[i].toDouble(&validB);
    if (carried)
      a = b;
    if (!validA || !validB || !std::isfinite(a) || !std::isfinite(b))
      return false;
    mask << ((a || b) ? "1" : "0");
    if (a || b)
      profiles[axes[i]] =
          QVariantMap{{"type", "PiecewiseLinear"},
                      {"x", QString::number(start, 'g', 17) + " " +
                                QString::number(end, 'g', 17)},
                      {"y", QString::number(a, 'g', 16) + " " +
                                QString::number(b, 'g', 16)}};
  }
  if (profiles.empty()) {
    target.clear();
    return unloading;
  }
  target.remove("function");
  target.remove("force_ramp");
  target["force_profiles"] = profiles;
  target["components"] = mask.join(" ");
  return true;
}

struct StepRange {
  double start, end;
};
// Generated only from resolved numeric Coulomb laws. Never take a function
// expression or a clock name from project fields.
struct FrictionSchedule {
  QMap<double, QString> laws;
  QMap<double, double> rampEnds;
};
using FrictionSchedules = QMap<QString, FrictionSchedule>;

inline bool compileFriction(ProjectModelEntry &pair, const QStringList &all,
                            const QStringList &live, const QList<double> &time,
                            const contact::Properties &properties,
                            const QSet<QString> &rampSteps,
                            FrictionSchedules &schedules, QStringList *issues) {
  const auto &source = pair.params;
  if (pair.id.isEmpty() || source.value("_cae_disabled").toBool() ||
      source.value("type") != "Contact" || !source.contains("_cae_start") ||
      changes(source).isEmpty() || !all.contains(source.value("_cae_start").toString()))
    return false;
  const auto updates = changes(source);
  for (auto it = updates.cbegin(); it != updates.cend(); ++it)
    if (!all.contains(it.key()) || all.indexOf(it.key()) <= all.indexOf(source.value("_cae_start").toString()))
      return false;
  QVariantMap geometry, first;
  FrictionSchedule schedule;
  bool previousTable = false;
  for (qsizetype i = 0; i < live.size(); ++i) {
    auto current = at(source, all, live[i]);
    if (current.value("type") != "Contact" || !contact::resolve(current, properties) ||
        current.value("formulation") != "mortar" || current.value("sliding") == "small" ||
        !std::isfinite(time[i + 1]) || time[i + 1] <= time[i])
      return false;
    const auto mu = contact::frictionExpression(current);
    if (mu.isEmpty())
      return false;
    if (!i)
      first = current;
    const bool usesTable = contact::hasTable(current);
    for (auto field : {"friction_coefficient", "friction_coefficients", "friction_pressures"})
      current.remove(field);
    if (!i)
      geometry = current;
    else if (current != geometry)
      return false;
    if (!i || schedule.laws.last() != mu) {
      if (i && rampSteps.contains(live[i])) {
        // Pressure in the function is the current iterate. The preceding
        // step's nodal values cannot be reconstructed from that pressure.
        if (previousTable) {
          if (issues)
            *issues << pair.name + " · 摩擦斜坡需要上一步末各点的摩擦系数。"
                                   "前一步使用压力表，请改用瞬时变化。";
          return false;
        }
        schedule.rampEnds.insert(time[i], time[i + 1]);
      }
      schedule.laws.insert(time[i], mu);
    }
    previousTable = usesTable;
  }
  // The same multiplier variables remain live across all periods. An
  // inactive period or a different interface must never take this path.
  if (schedule.laws.size() > 1)
    schedules.insert(pair.id, schedule);
  first["_cae_start"] = live.first();
  pair.params = first;
  return true;
}

inline QList<ProjectModelEntry>
project(const QList<ProjectModelEntry> &entries, QStringList *issues = nullptr,
        QMap<qsizetype, ProjectModelEntry> *sources = nullptr,
        QString *controls = nullptr,
        const PhysicalGroupManifest *mesh = nullptr,
        const QStringList &verifiedTie = {}, FrictionSchedules *friction = nullptr) {
  if (friction)
    friction->clear();
  if (controls)
    controls->clear();
  QStringList all{"Initial"}, live;
  QMap<QString, QVariantMap> functions;
  QSet<QString> used;
  QList<double> time{0.};
  QSet<QString> rampSteps;
  bool switchObjects = false;
  QList<QPair<QString, double>> priorSteps;
  for (const auto &e : entries) {
    used.insert(e.name);
    if (e.kind == "Functions")
      functions[e.name] = e.params;
    if (e.kind != "Steps")
      continue;
    all << e.id;
    if (e.params.value("_cae_preview_prior").toBool())
      priorSteps.append({e.id, e.params.value("end_time").toDouble()});
    if (e.params.value("_cae_disabled").toBool())
      continue;
    if (live.empty())
      switchObjects = e.params.value("_cae_join").toBool() &&
                      e.params.value("_cae_switch").toBool();
    live << e.id;
    if (e.params.value("_cae_force_ramp").toBool())
      rampSteps.insert(e.id);
    time << time.last() + e.params.value("end_time").toDouble();
  }
  QList<ProjectModelEntry> expanded;
  QMap<QString, StepRange> windows;
  int serial = 0;
  auto unique = [&](QString prefix) {
    QString name;
    do {
      name = prefix + QString::number(++serial);
    } while (used.contains(name));
    used.insert(name);
    return name;
  };
  // Compile default displacement ramps to step-local tables on a copy.
  // This also handles an identical target explicitly re-applied after a hold.
  // Recompute on every projection so an edit to an earlier step propagates.
  auto prepared = entries;
  const auto originalCount = entries.size();
  for (int n = 0; n < originalCount; ++n) {
    const auto &e = entries[n];
    if (e.kind != "BC" || !e.params.contains("_cae_start"))
      continue;
    if (!e.params.contains("displacement_ramp") &&
        !e.params.value("_cae_updates")
             .toString()
             .contains("displacement_ramp"))
      continue;
    auto updates = changes(e.params);
    auto origin = e.params.value("_cae_start").toString();
    QVariantMap last;
    double duration = 0, elapsed = 0;
    // A per-step preview retains the preceding prescribed values but
    // produces the selected step's table on its own local time axis.
    for (const auto &prior : priorSteps) {
      auto p = at(e.params, all, prior.first);
      if (p != last || updates.contains(prior.first))
        duration = prior.second;
      last = p;
      elapsed += prior.second;
    }
    for (int i = 0; i < live.size(); ++i) {
      const auto &id = live[i];
      auto p = at(e.params, all, id);
      if (i && p == last && !updates.contains(id))
        continue;
      auto span = time[i + 1] - time[i];
      if (p.value("displacement_ramp").toBool()) {
        bool ok = false;
        double target = p.value("value").toDouble(&ok), start = 0;
        const bool carried = !i && origin != id && !updates.contains(id);
        if (carried)
          start = target;
        if (!ok || !std::isfinite(target) || !std::isfinite(span) ||
            span <= 0 ||
            (!carried && (i || !priorSteps.empty()) &&
             !displacementEnd(last, functions, duration, elapsed + time[i],
                              start))) {
          if (issues)
            *issues << e.name + " · "
                                "无法确定线性斜坡起点或终点，请先定义前一步位移"
                                "或指定表格幅值";
          break;
        }
        auto name = unique("gmp_ramp_");
        QVariantMap table{{"type", "PiecewiseLinear"},
                          {"_cae_time", "step"},
                          {"x", "0 " + QString::number(span, 'g', 17)},
                          {"y", QString::number(start, 'g', 16) + " " +
                                    QString::number(target, 'g', 16)}};
        functions[name] = table;
        if (!switchObjects || live.size() < 2)
          prepared << ProjectModelEntry{e.id + "/" + name, {}, name,
                                        "Functions",       {}, table};
        // Replace just the effective definition and retain the original
        // logical row, names and any later explicit edits.
        QVariantMap patch = p;
        patch["type"] = "FunctionDirichletBC";
        patch["function"] = name;
        for (auto field : {"value", "amplitude_scale", "displacement_ramp"})
          patch[field] = QVariant();
        if (id == origin) {
          auto &base = prepared[n].params;
          for (auto it = patch.cbegin(); it != patch.cend(); ++it) {
            if (it->isNull())
              base.remove(it.key());
            else
              base[it.key()] = *it;
          }
        } else {
          patch["_active"] = true;
          updates[id] = patch;
          setChanges(prepared[n].params, updates);
        }
      }
      last = p;
      duration = span;
    }
  }
  // Use the effective *active* time grid. An OP=NEW removal is shown as
  // inactive in the manager but contributes a decay during the removal step.
  auto compileForce = [&](const ProjectModelEntry &e, const QVariantMap &edits,
                          int i, QVariantMap &p) {
    auto id = live[i];
    bool unload = edits.value(id).toMap().value("_cf_unload").toBool();
    if (e.kind != "Loads" || (!unload && !p.value("force_ramp").toBool()))
      return false;
    auto origin = e.params.value("_cae_start").toString();
    bool carried = !i && origin != id && !edits.contains(id);
    QVariantMap prior;
    double duration = 0, elapsed = 0;
    elapsed = time[i];
    for (const auto &item : priorSteps)
      elapsed += item.second;
    if (i || !priorSteps.empty()) {
      const auto previous = i ? live[i - 1] : priorSteps.last().first;
      prior = at(e.params, all, previous);
      if (prior.contains("function")) {
        for (int j = i - 1; j >= 0; --j) {
          duration = time[j + 1] - time[j];
          if (live[j] == origin || edits.contains(live[j]))
            break;
        }
        for (auto it = priorSteps.crbegin(); it != priorSteps.crend(); ++it) {
          duration = it->second;
          if (it->first == origin || edits.contains(it->first))
            break;
        }
      }
    }
    if (!forceRamp(p, prior, functions, duration, elapsed, time[i], time[i + 1],
                   carried)) {
      if (issues)
        *issues
            << e.name +
                   (p.value("type") == "Moment"
                        ? " · "
                          "力矩斜坡需要固定且垂直的两节点力臂、有效的幅值与时间"
                        : " · 集中力斜坡的前值、目标或时间无效");
      p.clear();
    }
    return true;
  };
  // Rebase total-time point loads and hold propagated step-time amplitudes
  // in the per-step input preview. Never modify a shared source table.
  if (live.size() == 1 && !priorSteps.empty()) {
    const auto id = live.first();
    double elapsed = 0;
    for (const auto &prior : priorSteps)
      elapsed += prior.second;
    for (int n = 0; n < originalCount; ++n) {
      const auto &e = entries[n];
      if ((e.kind != "Loads" && e.kind != "BC") ||
          !e.params.contains("_cae_start"))
        continue;
      auto p = at(e.params, all, id);
      if (!p.contains("function"))
        continue;
      auto table = functions.value(p.value("function").toString());
      bool curved = curvedAmplitude(table);
      if (e.kind == "BC" ? (!curved || p.value("type") != "FunctionDirichletBC")
                         : !pointLoadType(p.value("type")))
        continue;
      bool local = table.value("_cae_time") == "step";
      const auto edits = changes(e.params);
      if (local && (e.params.value("_cae_start") == id || edits.contains(id)))
        continue;
      double end = elapsed;
      if (local) {
        end = 0;
        for (const auto &prior : priorSteps)
          if (e.params.value("_cae_start") == prior.first ||
              edits.contains(prior.first))
            end = prior.second;
      }
      double last;
      if (!amplitudeAt(table, end, last) || !(time.last() > 0) ||
          !std::isfinite(time.last())) {
        if (issues)
          *issues << e.name + " · 无法确定前一步幅值";
        continue;
      }
      if (curved && !local) {
        table["_cae_origin"] = -elapsed;
      } else {
        QStringList x{"0"}, y{QString::number(last, 'g', 17)};
        if (!local) {
          auto tx = table.value("x").toString().simplified().split(' ');
          auto ty = table.value("y").toString().simplified().split(' ');
          for (int k = 0; k < tx.size(); ++k)
            if (tx[k].toDouble() > elapsed) {
              x << QString::number(tx[k].toDouble() - elapsed, 'g', 17);
              y << ty[k];
            }
        }
        if (x.size() == 1) {
          x << QString::number(time.last(), 'g', 17);
          y << y.first();
        }
        table = {{"type", "PiecewiseLinear"},
                 {"x", x.join(" ")},
                 {"y", y.join(" ")}};
        if (!localTable(table, 0, time.last())) {
          if (issues)
            *issues << e.name + " · 选中步的集中力或力矩幅值时间无效";
          continue;
        }
      }
      auto name = unique("gmp_preview_");
      prepared << ProjectModelEntry{e.id + "/" + name, {}, name,
                                    "Functions",       {}, table};
      p["function"] = name;
      p["_cae_start"] = id;
      prepared[n].params = p;
    }
  }
  if (live.size() == 1) {
    for (int n = originalCount - 1; n >= 0; --n) {
      const auto &e = entries[n];
      if (e.kind != "Loads" || !e.params.contains("_cae_start"))
        continue;
      auto p = at(e.params, all, live.first());
      if (!compileForce(e, changes(e.params), 0, p))
        continue;
      if (p.empty()) {
        prepared.removeAt(n);
        continue;
      }
      p["_cae_start"] = live.first();
      prepared[n].params = p;
    }
  }
  if (!switchObjects || live.size() < 2) {
    if (issues && live.size() > 1)
      for (const auto &e : entries)
        if (e.kind == "Loads" &&
            (e.params.value("force_ramp").toBool() ||
             e.params.value("_cae_updates").toString().contains("_cf_unload")))
          *issues << e.name +
                         " · 多步集中力或力矩斜坡需要开启连续求解与按步切换";
    return projectSingle(prepared, issues, sources, mesh, verifiedTie);
  }
  const auto definitions = contact::index(entries);
  FrictionSchedules schedules;
  for (auto e : prepared) {
    if (e.kind == "Interactions")
      compileFriction(e, all, live, time, definitions, rampSteps, schedules, issues);
    if ((e.kind != "Loads" && e.kind != "BC") ||
        !e.params.contains("_cae_start") ||
        !all.contains(e.params.value("_cae_start").toString())) {
      expanded << e;
      continue;
    }
    auto updates = changes(e.params);
    for (int i = 0; i < live.size();) {
      auto p = at(e.params, all, live[i]);
      auto original = p;
      bool ramp = compileForce(e, updates, i, p);
      if (p.empty()) {
        ++i;
        continue;
      }
      auto fn = p.value("function").toString();
      auto table = functions.value(fn);
      bool local = table.value("_cae_time").toString() == "step";
      int j = i + 1;
      // One object per uninterrupted period. An explicit edit replays a
      // step-time curve, even when all values are numerically identical.
      while (!original.empty() && j < live.size() &&
             at(e.params, all, live[j]) == original &&
             !((local || ramp) && updates.contains(live[j])))
        ++j;
      auto part = e;
      bool gated = i != 0 || j != live.size();
      // PressureAction connects its enable flag to every component BC.
      // Keep the action name as the single TimePeriod target for the surface.
      if (!fn.isEmpty() && table.empty()) {
        if (issues)
          *issues << e.name + " · 找不到幅值 " + fn;
        break;
      }
      if (local) {
        if (curvedAmplitude(table)) {
          table["_cae_origin"] = time[i];
          table["_cae_limit"] = time[i + 1] - time[i];
        } else if (!localTable(table, time[i], time[i + 1])) {
          if (issues)
            *issues << e.name + " · 分析步幅值无效或时间精度不足";
          break;
        }
        stripAmplitudeMetadata(table);
        auto name = unique("gmp_curve_");
        expanded << ProjectModelEntry{e.id + "/" + name, {}, name,
                                      "Functions",       {}, table};
        p["function"] = name;
      }
      if (gated) {
        part.name = unique("gmp_load_");
        part.id = e.id + "/" + part.name;
        windows.insert(part.id, {time[i], time[j]});
      }
      p["_cae_start"] = live.first();
      part.params = p;
      expanded << part;
      i = j;
    }
  }
  auto result = projectSingle(expanded, issues, sources, mesh, verifiedTie);
  if (friction)
    *friction = schedules;
  if (controls && (!issues || issues->empty())) {
    int index = 0;
    QMap<QString, int> names;
    for (const auto &item : result)
      ++names[item.name];
    for (const auto &item : result) {
      auto it = windows.constFind(item.id);
      if (it == windows.cend() && item.kind == "BC")
        it = windows.constFind(item.id.section('/', 0, -2));
      if (it == windows.cend())
        continue;
      if (names.value(item.name) > 1) {
        if (issues)
          *issues << "跨步派生对象重名 " + item.name;
        continue;
      }

      // Initial and end-of-increment execution sets the objects for the
      // NEXT increment. MOOSE inserts the exact transition into its time grid.
      *controls +=
          QString(
              "[Controls/gmp_period_%1]\n  type = TimePeriod\n"
              "  enable_objects = '*::%2'\n  start_time = %3\n  end_time = %4\n"
              "  execute_on = 'INITIAL TIMESTEP_END'\n  reverse_on_false = "
              "true\n"
              "  set_sync_times = true\n[]\n")
              .arg(++index)
              .arg(item.name, QString::number(it->start, 'g', 17),
                   QString::number(it->end, 'g', 17));
    }
  }
  return result;
}
} // namespace gmp::step_view
