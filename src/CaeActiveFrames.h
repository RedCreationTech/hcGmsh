#pragma once
#include "CaeFrameDomain.h"
#include "CaeHistory.h"
#include <QBitArray>
#include <limits>
#include <optional>

namespace gmp::history {
// A step's initial state and its predecessor's last state can refer to
// the same stored sample. Keep their selections independent until projection.
struct ActiveFrames {
  struct Step {
    FieldStep range;
    QString description;
    double originalPeriod, period, start;
    QBitArray enabled;
    FrameDomain domain;
    bool editable() const { return !domain.spectral() && originalPeriod > 0; }
    QString periodLabel() const {
      return domain.spectral() ? QString("-")
                               : QString::number(period, 'g', 15);
    }
    double coordinate(int i) const {
      double x = domain.coordinates.at(i - range.first);
      return domain.kind == FrameDomain::Arc && originalPeriod > 0
                 ? (x / originalPeriod) * period
                 : x;
    }
    int count() const { return enabled.count(true); }
    bool active(int frame) const {
      return range.has(frame) && enabled.testBit(frame - range.first);
    }
  };
  QList<Step> steps;
  std::vector<double> samples;
  bool annotated = false;
  QString error;
  bool hasNonTime() const {
    for (const auto &s : steps)
      if (s.domain.kind != FrameDomain::Time && s.count())
        return true;
    return false;
  }
  QString label(const Step &s, int raw) const {
    int i = raw - s.range.first;
    if (s.domain.isBase(i))
      return "基态";
    auto n = [](double v) { return QString::number(v, 'g', 10); };
    if (s.domain.kind == FrameDomain::Time)
      return "t = " + n(time(s, raw));
    auto x = n(s.coordinate(raw));
    if (s.domain.kind == FrameDomain::Arc)
      return QString("弧长 %1  LPF %2").arg(x, n(s.domain.secondary[i]));
    if (s.domain.kind == FrameDomain::Modal)
      return QString("模态 %1  %2 Hz").arg(n(s.domain.secondary[i]), x);
    return x + " Hz";
  }
  void excludeBases() {
    for (auto &s : steps)
      if (s.domain.base)
        s.enabled.clearBit(0);
  }

  ActiveFrames() = default;
  ActiveFrames(const QByteArray &snapshot, const std::vector<double> &times)
      : samples(times) {
    if (times.empty())
      return;
    auto ranges = fieldSteps(snapshot, times);
    annotated = !ranges.empty();
    if (!annotated)
      ranges.append({"全部帧", times.front(), 0, int(times.size()) - 1, 0});
    auto source = QJsonDocument::fromJson(snapshot).array();
    for (const auto &entry : source) {
      auto o = entry.toObject();
      if (!annotated && (o.contains("domain") || o.contains("base_state")))
        error = "步范围与场文件不匹配";
    }
    for (auto r : ranges) {
      auto obj = source.at(r.ordinal).toObject();
      double duration = annotated ? obj.value("end").toDouble() - r.begin
                                  : times.back() - times.front();
      FrameDomain domain;
      int n = r.last - r.first + 1;
      if (!domain.read(obj, n) ||
          (!steps.empty() && steps.back().range.last == r.first &&
           (domain.kind != FrameDomain::Time ||
            steps.back().domain.kind != FrameDomain::Time)))
        error = "非时间步的帧范围或坐标无效";
      if (!error.isEmpty()) {
        steps.clear();
        annotated = false;
        steps.append({{"原始帧", 0, 0, int(times.size()) - 1, 0},
                      {},
                      0,
                      0,
                      0,
                      QBitArray(int(times.size()), true),
                      {}});
        break;
      }
      if (domain.kind == FrameDomain::Time && !domain.coordinates.isEmpty()) {
        duration = obj["period"].toDouble();
        r.begin = obj["start_time"].toDouble();
      }
      if (domain.kind == FrameDomain::Arc)
        duration = domain.coordinates.back();
      steps.append({r, obj.value("description").toString(), duration, duration,
                    r.begin, QBitArray(n, true), domain});
    }
  }
  double time(const Step &s, int raw) const {
    if (s.domain.kind != FrameDomain::Time)
      return samples[raw];
    if (!s.domain.coordinates.isEmpty()) {
      double local = s.domain.coordinates.at(raw - s.range.first);
      return s.start +
             (s.originalPeriod > 0 ? local / s.originalPeriod * s.period : 0.);
    }
    if (s.period == s.originalPeriod && s.start == s.range.begin)
      return samples[raw];
    if (s.period <= 0)
      return s.start;
    return s.start +
           (samples[raw] - s.range.begin) * s.period / s.originalPeriod;
  }
  bool period(int k, double value) {
    if (k < 0 || k >= steps.size() || !(value > 0) || !std::isfinite(value) ||
        !steps[k].editable())
      return false;
    auto draft = steps;
    draft[k].period = value;
    double shift = 0;
    for (auto &s : draft) {
      if (s.domain.kind != FrameDomain::Time)
        continue;
      s.start = s.range.begin + shift;
      if (!std::isfinite(s.start + s.period) || !(s.start + s.period > s.start))
        return false;
      shift += s.period - s.originalPeriod;
    }
    steps = draft;
    return true;
  }
  void resetPeriods() {
    for (auto &s : steps) {
      s.period = s.originalPeriod;
      s.start = s.range.begin;
    }
  }
  void duplicates() {
    for (int i = 1; i < steps.size(); ++i)
      if (!steps[i].range.offset &&
          (steps[i].range.first == steps[i - 1].range.last ||
           (steps[i].domain.kind == FrameDomain::Time &&
            steps[i - 1].domain.kind == FrameDomain::Time &&
            !steps[i].domain.coordinates.empty() &&
            time(steps[i], steps[i].range.first) ==
                time(steps[i - 1], steps[i - 1].range.last))))
        steps[i].enabled.clearBit(0);
  }
  enum Criterion { FrameNumber, TimeValue, FrequencyValue };
  std::optional<double> value(const Step &s, int raw, int by) const {
    if (by == FrameNumber)
      return double(raw);
    if (s.domain.isBase(raw - s.range.first))
      return {};
    if (by == FrequencyValue && s.domain.spectral())
      return s.coordinate(raw);
    if (by == TimeValue && s.domain.kind == FrameDomain::Time)
      return time(s, raw);
    return {};
  }
  bool filter(bool selectedOnly, int criterion, double lo, double hi,
              double increment) {
    if (!std::isfinite(lo) || !std::isfinite(hi) || !std::isfinite(increment) ||
        hi < lo || !(increment > 0))
      return false;
    if (criterion == FrameNumber &&
        (lo < 0 || std::floor(lo) != lo || std::floor(hi) != hi ||
         std::floor(increment) != increment))
      return false;
    for (auto &s : steps)
      for (int i = s.range.first; i <= s.range.last; ++i) {
        int local = i - s.range.first;
        if (selectedOnly && !s.enabled.testBit(local))
          continue;
        auto candidate = value(s, i, criterion);
        if (!candidate) {
          s.enabled.clearBit(local);
          continue;
        }
        double v = *candidate;
        double multiple = (v - lo) / increment;
        double tol = criterion != FrameNumber ? increment * 1e-9 : 0.;
        bool match = v >= lo - tol && v <= hi + tol &&
                     std::isfinite(multiple) &&
                     std::abs(multiple - std::round(multiple)) <= 1e-9;
        s.enabled.setBit(local, match);
      }
    return true;
  }
  bool project(std::vector<int> &ids, std::vector<double> &times) const {
    ids.clear();
    times.clear();
    bool storedKeys = hasNonTime() || !error.isEmpty();
    for (const auto &s : steps)
      for (int i = s.range.first; i <= s.range.last; ++i) {
        if (!s.active(i) || (!ids.empty() && ids.back() == i))
          continue;
        auto t = storedKeys ? samples[i] : time(s, i);
        bool boundary = !s.domain.coordinates.empty() && i == s.range.first;
        if (!std::isfinite(t) ||
            (!times.empty() &&
             (t < times.back() || (!boundary && t == times.back()))))
          return false;
        ids.push_back(i);
        times.push_back(t);
      }
    return !ids.empty();
  }
};
} // namespace gmp::history
