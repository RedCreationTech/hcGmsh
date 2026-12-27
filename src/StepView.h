#pragma once
#include "gmp/ProjectStore.h"
#include <QJsonDocument>
#include <QScopeGuard>
#include <QSet>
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
      if (delta.contains("_active"))
        on = delta.take("_active").toBool();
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
// F = M cross (A-B) / |A-B|^2 at A and -F at B for a perpendicular lever.
inline QList<QVariantMap> pointSources(const QVariantMap &p, QString *error) {
  error->clear();
  QList<QVariantMap> result;
  QStringList axes = {"disp_x", "disp_y", "disp_z"};
  int axis = axes.indexOf(p.value("variable").toString());
  bool ok = false;
  double magnitude = p.value("value").toDouble(&ok);
  if (axis < 0 || !ok || !std::isfinite(magnitude) ||
      !p.value("function").toString().isEmpty()) {
    *error = "请使用恒定数值和 disp_x、disp_y 或 disp_z";
    return {};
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
                              {"value", QString::number(value, 'g', 16)},
                              {"block", p.value("block")}});
  };
  if (!moment) {
    add(0, axis, magnitude);
    return result;
  }
  double r[3];
  for (int k = 0; k < 3; ++k)
    r[k] = x[0][k] - x[1][k];
  double length = std::hypot(r[0], r[1], r[2]);
  if (!(length > 0 && std::isfinite(length)) ||
      std::abs(r[axis]) > 1e-10 * length) {
    *error = "两个节点必须不同，力臂须垂直于指定力矩轴";
    return {};
  }
  for (int k = 1; k <= 2; ++k) {
    double force = (k == 1 ? -1. : 1.) * (r[(axis + 3 - k) % 3] / length) *
                   (magnitude / length);
    if (!std::isfinite(force)) {
      *error = "力偶数值溢出";
      return {};
    }
    if (force != 0 || magnitude == 0) {
      add(0, (axis + k) % 3, force);
      add(1, (axis + k) % 3, -force);
    }
  }
  return result;
}
inline QList<ProjectModelEntry>
project(const QList<ProjectModelEntry> &entries, QStringList *issues = nullptr,
        QMap<qsizetype, ProjectModelEntry> *sources = nullptr) {
  QStringList steps{"Initial"}, active;
  bool managed = false;
  QMap<QString, QVariantMap> functions, periods;
  for (const auto &e : entries) {
    if (e.kind == "Functions")
      functions[e.name] = e.params;
    if (e.kind != "Steps")
      continue;
    steps << e.id;
    periods[e.id] = e.params;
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
  QMap<QString, QString> constrained;
  QSet<QString> variables;
  for (const auto &source : entries) {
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
      p.remove("_cae_join");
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
          if (fn.value("type") != "PiecewiseLinear" ||
              functions.contains(name)) {
            if (issues)
              *issues << e.name + " · 仅可缩放表格幅值，且派生函数名不能重复";
          } else {
            auto y = fn.value("y").toString().simplified().split(
                ' ', Qt::SkipEmptyParts);
            for (auto &v : y) {
              bool valid = false;
              double z = v.toDouble(&valid) * scale;
              if (issues && (!valid || !std::isfinite(z)))
                *issues << e.name + " · 缩放幅值无效或超出范围";
              v = QString::number(z, 'g', 16);
            }
            fn["y"] = y.join(" ");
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
    if (e.kind == "Loads" &&
        (p.value("type") == "Concentrated" || p.value("type") == "Moment")) {
      QString error;
      auto parts = pointSources(p, &error);
      if (issues && !error.isEmpty())
        *issues << e.name + " · " + error;
      int index = 0;
      for (auto source : parts) {
        auto item = e;
        item.params = source;
        if (parts.size() > 1)
          item.name += "_couple_" + QString::number(++index);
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
    if (e.kind == "Interactions" && p.value("sliding") == "small") {
      if (issues)
        *issues << e.name + " · "
                            "小滑移仅保存定义，当前求解映射不支持。请抑制或改为"
                            "有限滑移。";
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
  return result;
}
} // namespace gmp::step_view
