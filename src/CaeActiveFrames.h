#pragma once
#include "CaeHistory.h"
#include <QBitArray>
#include <limits>

namespace gmp::history {
// A step's initial state and its predecessor's last state can refer to
// the same stored sample. Keep their selections independent until projection.
struct ActiveFrames {
  struct Step {
    FieldStep range;
    QString description;
    double originalPeriod, period, start;
    QBitArray enabled;
    int count() const { return enabled.count(true); }
    bool active(int frame) const {
      return range.has(frame) && enabled.testBit(frame - range.first);
    }
  };
  QList<Step> steps;
  std::vector<double> samples;
  bool annotated = false;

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
    for (auto r : ranges) {
      auto obj = source.at(r.ordinal).toObject();
      double duration = annotated ? obj.value("end").toDouble() - r.begin
                                  : times.back() - times.front();
      steps.append({r, obj.value("description").toString(), duration, duration,
                    r.begin, QBitArray(r.last - r.first + 1, true)});
    }
  }
  double time(const Step &s, int raw) const {
    if (s.period == s.originalPeriod && s.start == s.range.begin)
      return samples[raw];
    if (s.period <= 0)
      return s.start;
    return s.start +
           (samples[raw] - s.range.begin) * s.period / s.originalPeriod;
  }
  bool period(int k, double value) {
    if (k < 0 || k >= steps.size() || !(value > 0) || !std::isfinite(value) ||
        steps[k].originalPeriod <= 0)
      return false;
    auto draft = steps;
    draft[k].period = value;
    double shift = 0;
    for (auto &s : draft) {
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
      if (steps[i].range.first == steps[i - 1].range.last &&
          !steps[i].range.offset)
        steps[i].enabled.clearBit(0);
  }
  bool filter(bool selectedOnly, bool byTime, double lo, double hi,
              double increment) {
    if (!std::isfinite(lo) || !std::isfinite(hi) || !std::isfinite(increment) ||
        hi < lo || !(increment > 0))
      return false;
    if (!byTime && (lo < 0 || std::floor(lo) != lo || std::floor(hi) != hi ||
                    std::floor(increment) != increment))
      return false;
    for (auto &s : steps)
      for (int i = s.range.first; i <= s.range.last; ++i) {
        int local = i - s.range.first;
        if (selectedOnly && !s.enabled.testBit(local))
          continue;
        double v = byTime ? time(s, i) : double(i);
        double multiple = (v - lo) / increment;
        double tol = byTime ? increment * 1e-9 : 0.;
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
    for (const auto &s : steps)
      for (int i = s.range.first; i <= s.range.last; ++i) {
        if (!s.active(i) || (!ids.empty() && ids.back() == i))
          continue;
        auto t = time(s, i);
        if (!std::isfinite(t) || (!times.empty() && !(t > times.back())))
          return false;
        ids.push_back(i);
        times.push_back(t);
      }
    return !ids.empty();
  }
};
} // namespace gmp::history
