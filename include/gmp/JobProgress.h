#pragma once

#include <QVariantMap>
#include <QStringList>
#include <cmath>
#include <limits>
#include <optional>

namespace gmp {

inline std::optional<double> job_finite_number(const QVariantMap& values,
                                               const QString& key) {
  const QVariant value = values.value(key);
  if (!value.isValid() || value.isNull()) return std::nullopt;
  bool ok = false;
  const double number = value.toDouble(&ok);
  if (!ok || !std::isfinite(number)) return std::nullopt;
  return number;
}

inline std::optional<double> job_number(const QVariantMap& values,
                                        const QString& key) {
  const auto number = job_finite_number(values, key);
  return number && *number >= 0 ? number : std::nullopt;
}

inline std::optional<int> job_step(const QVariantMap& values,
                                   const QString& key) {
  const auto number = job_number(values, key);
  if (!number || *number > std::numeric_limits<int>::max() ||
      std::floor(*number) != *number) return std::nullopt;
  return static_cast<int>(*number);
}

inline QString job_parallel_display(const QVariantMap& resources) {
  const auto procs = job_step(resources, "process_count");
  const auto cores = job_number(resources, "logical_cores_used");
  if (!procs || *procs == 0) return {};
  QString result = QString("%1 MPI ranks").arg(*procs);
  if (cores) result += QString(" (%1 cores)").arg(*cores);
  return result;
}

struct JobProgressDisplay {
  std::optional<double> percent;
  std::optional<int> step;
  std::optional<double> time;
  QString text;
};

inline JobProgressDisplay job_progress_display(const QVariantMap& progress) {
  JobProgressDisplay result;
  result.percent = job_number(progress, "percent");
  if (result.percent && *result.percent > 100) result.percent.reset();
  result.step = job_step(progress, "step_current");
  const auto total = job_step(progress, "step_total");
  result.time = job_finite_number(progress, "time_current");
  const auto time_total = job_finite_number(progress, "time_total");
  QStringList parts;
  if (result.step || total) {
    QString step = QString("step %1").arg(result.step ? QString::number(*result.step) : "?");
    if (total) step += QString("/%1").arg(*total);
    parts << step;
  }
  if (result.percent)
    parts << QString("%1%").arg(*result.percent, 0, 'f', 1);
  else
    parts << QString("进度未知");
  if (result.time || time_total) {
    QString time = QString("t=%1").arg(result.time ? QString::number(*result.time) : "?");
    if (time_total) time += QString("/%1").arg(*time_total);
    parts << time;
  }
  result.text = parts.isEmpty() ? QString("-") : parts.join("  ·  ");
  return result;
}

}  // namespace gmp
