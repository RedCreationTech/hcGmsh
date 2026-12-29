#pragma once

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <cmath>

namespace gmp::monitor {

struct Attempt {
  QString step = "—", increment = "—", attempt = "—", iteration = "—";
  QString total = "—", local = "—", dt = "—", residual = "—";
  QString global, name;
  bool failed = false;
  QStringList cells() const {
    return {step, increment, failed ? attempt + "U" : attempt, iteration,
            total, local, dt, residual};
  }
};

// MOOSE numbers increments across the entire run. The log of a resumed
// process can start halfway through a step. Learn its starting increment
// from earlier logs, but never include their rows in the current attempt.
class Progress {
  struct Interval {
    QString name;
    double begin, end;
    qint64 base = -1;
  };
  QList<Interval> steps;
  bool single;
  static bool near(double x, double y) {
    return std::abs(x - y) <= 1.e-10 * std::max(std::abs(x), std::abs(y));
  }

public:
  explicit Progress(const QByteArray &snapshot) : single(snapshot.isEmpty()) {
    const auto intervals = QJsonDocument::fromJson(snapshot).array();
    double begin = 0;
    for (const auto &item : intervals) {
      const auto obj = item.toObject();
      const auto name = obj.value("name").toString().trimmed();
      const auto end = obj.value("end").toDouble(-1);
      if (name.isEmpty() || obj.value("begin").toDouble(-1) != begin ||
          !std::isfinite(end) || !(end > begin) || near(end, begin)) {
        steps.clear();
        return;
      }
      steps.append({name, begin, end, steps.isEmpty() ? 0 : -1});
      begin = end;
    }
  }

  QList<Attempt> parse(const QString &log) {
    static const QRegularExpression stamp(
        R"(Time Step\s+(\d+).*?\btime\s*=\s*([\d.eE+-]+)(?:\s*,\s*dt\s*=\s*([\d.eE+-]+))?)",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression norm(R"(^\s*(\d+) Nonlinear \|R\| = ([\d.eE+-]+))");
    QList<Attempt> rows;
    int attempt = 0;
    qsizetype next = -1;
    for (const auto &line : log.split('\n')) {
      const auto match = stamp.match(line);
      if (match.hasMatch()) {
        Attempt row;
        row.global = match.captured(1);
        row.total = match.captured(2);
        if (!match.captured(3).isEmpty())
          row.dt = match.captured(3);
        if (!rows.isEmpty() && !row.global.isEmpty() && rows.last().global == row.global) {
          rows.last().failed = true;
          ++attempt;
        } else {
          attempt = 1;
        }
        row.attempt = QString::number(attempt);
        next = -1;
        bool numberOk, timeOk;
        const auto number = row.global.toLongLong(&numberOk);
        const auto time = row.total.toDouble(&timeOk);
        if (numberOk && timeOk && time >= 0 && std::isfinite(time)) {
          if (single) {
            row.step = "1";
            row.increment = row.global;
            row.local = row.total;
          } else {
            // An increment ending at a boundary belongs to the finishing step.
            const auto it = std::lower_bound(steps.cbegin(), steps.cend(), time,
                [](const Interval &step, double t) { return step.end < t && !near(step.end, t); });
            if (it != steps.cend()) {
              row.step = QString::number(it - steps.cbegin() + 1);
              row.name = it->name;
              const bool final = near(it->end, time);
              row.local = QString::number((final ? it->end : time) - it->begin, 'g', 12);
              if (it->base >= 0 && number >= it->base)
                row.increment = QString::number(number - it->base);
              if (final && it + 1 != steps.cend())
                next = it - steps.cbegin() + 1;
            }
          }
        }
        rows.append(row);
        continue;
      }
      const auto residual = norm.match(line);
      if (residual.hasMatch()) {
        // Steady analyses can emit residuals without any time stamps.
        if (rows.isEmpty() || rows.last().global.isEmpty())
          rows.append(Attempt{});
        rows.last().iteration = residual.captured(1);
        rows.last().residual = residual.captured(2);
      }
      if (rows.isEmpty())
        continue;
      if (line.contains("DIVERGED") || line.contains("Solve Did NOT Converge", Qt::CaseInsensitive))
        rows.last().failed = true;
      if (next >= 0 && !rows.last().failed && line.contains("Solve Converged!")) {
        steps[next].base = rows.last().global.toLongLong();
        next = -1;
      }
    }
    return rows;
  }
};
} // namespace gmp::monitor
