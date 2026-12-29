#pragma once
#include "CaeNumericForm.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointF>
#include <QStringList>
#include <QVariantMap>
#include <algorithm>
#include <cmath>
#include <vector>

namespace gmp::history {
// Preserve the original output request name even for recovered CSV copies.
inline QMap<QString, QString> additionalOutputs(const QVariantMap &params) {
  QMap<QString, QString> outputs;
  const QString prefix = "history_path_";
  for (auto it = params.cbegin(); it != params.cend(); ++it)
    if (it.key().startsWith(prefix))
      outputs.insert(it.key().mid(prefix.size()), it.value().toString());
  return outputs;
}
inline double timeScale(QString unit) {
  if (unit == "s")
    return 1.;
  if (unit == "ms")
    return .001;
  if (unit == "min")
    return 60.;
  if (unit == "h")
    return 3600.;
  return 0.;
}

// Store the step boundaries with the submitted inputs. Later model edits
// must not change the time origin of archived results.
inline QString stepTimes(const QList<QPair<QString, QVariantMap>> &steps) {
  QJsonArray intervals;
  double begin = 0;
  bool continuous = false;
  for (const auto &item : steps) {
    const auto &p = item.second;
    if (p.value("_cae_disabled").toBool())
      continue;
    if (intervals.empty())
      continuous = p.value("_cae_join").toBool();
    else if (!continuous)
      return {};
    if (!p.contains("_cae_disabled") || p.value("type") != "Transient" ||
        p.value("start_time").toDouble() != 0)
      return {};
    double end = begin + p.value("end_time").toDouble();
    if (!(end > begin && std::isfinite(end)))
      return {};
    intervals.append(
        QJsonObject{{"name", item.first}, {"begin", begin}, {"end", end}});
    begin = end;
  }
  return QString::fromUtf8(
      QJsonDocument(intervals).toJson(QJsonDocument::Compact));
}

// Only index saved frames. A continuous step boundary is simultaneously
// the previous final state and the next step's base state.
struct FieldStep {
  QString name;
  double begin;
  int first, last, offset;
  int ordinal = 0;
  bool has(int i) const { return i >= first && i <= last; }
};
inline QList<FieldStep> fieldSteps(const QByteArray &snapshot,
                                   const std::vector<double> &times) {
  QList<FieldStep> steps;
  if (times.empty())
    return steps;
  for (size_t i = 0; i < times.size(); ++i)
    if (!std::isfinite(times[i]) || (i && !(times[i] > times[i - 1])))
      return {};
  auto intervals = QJsonDocument::fromJson(snapshot).array();
  double previous = 0;
  auto nearTime = [](double a, double b) {
    return std::abs(a - b) <= 1.e-10 * std::max(std::abs(a), std::abs(b));
  };
  int ordinal = 0;
  for (auto entry : intervals) {
    int step = ordinal++;
    auto obj = entry.toObject();
    auto name = obj["name"].toString().trimmed();
    double lo = obj["begin"].toDouble(-1), hi = obj["end"].toDouble(-1);
    if (name.isEmpty() || lo != previous || !(hi > lo) || nearTime(lo, hi))
      return {};
    previous = hi;
    auto from = std::lower_bound(times.begin(), times.end(), lo);
    if (from != times.begin() && nearTime(*(from - 1), lo))
      --from;
    auto to = std::upper_bound(times.begin(), times.end(), hi);
    if (to != times.end() && nearTime(*to, hi))
      ++to;
    if (from >= to)
      continue;
    const bool initial =
        obj.contains("frame_times")
            ? obj["frame_times"].toArray().at(0).toDouble(-1) == 0
            : nearTime(*from, lo);
    steps.push_back({name, lo, int(from - times.begin()),
                     int(to - times.begin() - 1), initial ? 0 : 1, step});
  }
  if (steps.empty() || steps.first().first != 0 ||
      steps.last().last != int(times.size() - 1))
    return {};
  return steps;
}

// A database can omit all samples for a step, or omit its base frame.
struct FieldAddress {
  int ordinal, local;
};
inline int linkedFrame(const QList<FieldStep> &steps, FieldAddress address) {
  auto [ordinal, local] = address;
  for (const auto &step : steps) {
    if (step.ordinal == ordinal && local >= step.offset &&
        local - step.offset <= step.last - step.first)
      return step.first + (local - step.offset);
  }
  return -1;
}

struct TimeWindow {
  double start = 0, end = 0, scale = 1;
  bool local = false;
  bool contains(double t) const { return end == 0 || (t >= start && t <= end); }
  double time(double t) const { return (t - (local ? start : 0)) * scale; }
};

inline QString unit(const QJsonObject &contract, QString field) {
  // Custom postprocessor names have no implied physical dimension.
  const auto declared =
      contract["history_units"].toObject().value(field).toString();
  if (!declared.isEmpty())
    return declared;
  field = field.toLower();
  if (field == "strain_energy" || field == "allse" || field == "allie" ||
      field == "allke" || field == "etotal") {
    if (!contract["energy"].toString().isEmpty())
      return contract["energy"].toString();
    if (contract["force"] == "N") {
      if (contract["length"] == "m")
        return "J";
      if (contract["length"] == "mm")
        return "mJ";
    }
  }
  if (field == "ux_right")
    return contract["length"].toString();
  if (field == "t_mean")
    return contract["temperature"].toString();
  if (field == "sxx_mean" || field == "cpress" || field == "contact_pressure")
    return contract["pressure"].toString();
  return {};
}

struct Unit {
  QString name;
  double scale, offset = 0;
};
inline QList<Unit> compatible(QString name) {
  static const QList<QList<Unit>> groups{
      {{"m", 1}, {"mm", 1e-3}, {"µm", 1e-6}},
      {{"Pa", 1}, {"kPa", 1e3}, {"MPa", 1e6}, {"GPa", 1e9}},
      {{"K", 1}, {"°C", 1, 273.15}},
      {{"J", 1}, {"kJ", 1e3}, {"mJ", 1e-3}}};
  for (const auto &group : groups)
    for (const auto &u : group)
      if (u.name == name)
        return group;
  return {};
}

// Monotonically ordered numeric solver CSV. Consume to EOF so a bad tail
// cannot silently validate a partial plot or comparison.
struct Reader {
  QFile file;
  int column, imaginary = -1;
  NumericForm form;
  QPointF point, pair;
  bool frequency = false;
  bool valid = false, started = false;
  QString error;
  Reader(QString path, QString field, QString axis = "time",
         bool paired = false, NumericForm numeric = {})
      : file(path), form(numeric), frequency(axis == "frequency") {
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
      error = "无法读取 CSV";
      return;
    }
    auto fields = QString::fromUtf8(file.readLine()).trimmed().split(',');
    auto real = paired ? field + ".real" : field;
    column = fields.indexOf(real);
    if (paired)
      imaginary = fields.indexOf(field + ".imag");
    if (column < 1 || fields.first() != axis || fields.count(real) != 1 ||
        (paired && (imaginary < 1 || fields.count(field + ".imag") != 1 ||
                    fields.contains(field)))) {
      error = "请检查历史输出首列与变量配对，列名必须唯一";
      return;
    }
    next();
  }
  void next() {
    valid = false;
    while (!file.atEnd()) {
      auto line = file.readLine().trimmed();
      if (line.isEmpty())
        continue;
      auto cells = line.split(',');
      bool a, b;
      double x = cells.first().toDouble(&a),
             y = cells.value(column).toDouble(&b);
      if (imaginary >= 0) {
        bool ok;
        double im = cells.value(imaginary).toDouble(&ok);
        if (!ok || !b || !std::isfinite(im) || !std::isfinite(y)) {
          error = "复数实部、虚部必须同时为有限数值";
          return;
        }
        pair = {y, im};
        y = form.value(pair);
      }
      if (!a || !b || !std::isfinite(x) || !std::isfinite(y) ||
          (started && x <= point.x())) {
        error =
            frequency ? "数据无效或频率未严格递增" : "数据无效或时间未严格递增";
        return;
      }
      point = {x, y};
      valid = started = true;
      return;
    }
    if (file.error() != QFileDevice::NoError)
      error = "读取 CSV 失败";
  }
  // Keep frame readouts separately from the decimated polyline. Merge the
  // two ordered axes once, without interpolating across a missing increment.
  QMap<int, QPointF> frameSamples;
  QList<QPointF> plot(const std::vector<double> &frameTimes = {}) {
    frameSamples.clear();
    size_t frame = 0;
    const bool align = !frequency && !frameTimes.empty() &&
                       std::adjacent_find(frameTimes.begin(), frameTimes.end(),
                                          [](double a, double b) {
                                            return !(a < b);
                                          }) == frameTimes.end();
    QList<QPointF> points;
    // Keep extrema in file order per byte range, and preserve both endpoints.
    const auto width = qMax<qint64>(1, file.size() / 1024);
    qint64 bucket = -1;
    QPointF lo, hi;
    auto push = [&](QPointF p) {
      if (points.empty() || points.last().x() < p.x())
        points << p;
    };
    auto flush = [&] {
      if (lo.x() < hi.x()) {
        push(lo);
        push(hi);
      } else {
        push(hi);
        push(lo);
      }
    };
    while (valid) {
      if (align) {
        while (frame < frameTimes.size() && frameTimes[frame] < point.x() &&
               !qFuzzyCompare(frameTimes[frame], point.x()))
          ++frame;
        if (frame < frameTimes.size() &&
            qFuzzyCompare(frameTimes[frame], point.x())) {
          // Avoid selecting between indistinguishable neighbouring frames.
          if ((frame == 0 ||
               !qFuzzyCompare(frameTimes[frame - 1], point.x())) &&
              (frame + 1 == frameTimes.size() ||
               !qFuzzyCompare(frameTimes[frame + 1], point.x())))
            frameSamples.insert(int(frame), point);
          ++frame;
        }
      }
      auto group = file.pos() / width;
      if (bucket != group) {
        if (bucket < 0)
          push(point);
        else
          flush();
        lo = hi = point;
        bucket = group;
      }
      if (point.y() < lo.y())
        lo = point;
      if (point.y() > hi.y())
        hi = point;
      next();
    }
    if (!error.isEmpty() || bucket < 0) {
      frameSamples.clear();
      return {};
    }
    flush();
    push(point);
    return points;
  }
};
} // namespace gmp::history
