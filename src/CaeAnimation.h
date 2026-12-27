#pragma once
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <vector>

namespace gmp::animation {
enum class Mode { Once, Loop, Backward, Swing };

struct Options {
  Mode mode = Mode::Loop;
  int fps = 50;
  bool fullCycle = false;
  int scaleFrames = 7;
  bool byTime = false;
  std::optional<double> minimum, maximum, increment;
};

// A single cursor drives the whole set, including result files with different
// sampling intervals. Never synthesize a field between two solver outputs.
struct Sequence {
  int last = 0, index = 0, direction = 1;
  double firstTime = 0, endTime = 0, step = 1;

  bool prepareScale(const Options &o) {
    if (o.scaleFrames < 2)
      return false;
    last = o.scaleFrames - 1;
    index = o.mode == Mode::Backward ? last : 0;
    direction = 1;
    return true;
  }
  double factor(bool fullCycle) const {
    double t = double(index) / last;
    return fullCycle ? 2. * t - 1. : t;
  }
  double angle(bool fullCycle) const { return 180. * factor(fullCycle); }
  struct Track {
    const std::vector<double> *samples;
    double scale;
    Track(const std::vector<double> *data, double factor = 1.)
        : samples(data), scale(factor) {}
  };
  bool prepare(const Options &o, const std::vector<Track> &tracks) {
    if (tracks.empty())
      return false;
    int count = 0;
    double lo = std::numeric_limits<double>::infinity(), hi = -lo, spacing = lo;
    for (auto [track, scale] : tracks) {
      if (!track || track->empty())
        return false;
      count = std::max(count, int(track->size()));
      if (!o.byTime)
        continue;
      for (size_t i = 0; i < track->size(); ++i) {
        double t = (*track)[i] * scale;
        if (!std::isfinite(t))
          return false;
        if (i) {
          double gap = t - (*track)[i - 1] * scale;
          if (!(gap > 0))
            return false;
          spacing = std::min(spacing, gap);
        }
      }
      lo = std::min(lo, track->front() * scale);
      hi = std::max(hi, track->back() * scale);
    }
    if (count < 2)
      return false;
    last = count - 1;
    if (o.byTime) {
      firstTime = o.minimum.value_or(lo);
      endTime = o.maximum.value_or(hi);
      step = o.increment.value_or(spacing);
      if (!(step > 0 && std::isfinite(step) && firstTime >= lo &&
            endTime <= hi && firstTime < endTime &&
            firstTime + step > firstTime))
        return false;
      double intervals = (endTime - firstTime) / step;
      if (!std::isfinite(intervals) ||
          intervals > std::numeric_limits<int>::max() - 1)
        return false;
      last = std::max(
          1,
          int(std::ceil(intervals - 8 * std::numeric_limits<double>::epsilon() *
                                        intervals)));
    }
    index = o.mode == Mode::Backward ? last : 0;
    direction = 1;
    return true;
  }
  double time(int i) const {
    return i == last ? endTime : firstTime + i * step;
  }
  int atTime(double t) const {
    if (t <= firstTime)
      return 0;
    if (t >= endTime)
      return last;
    int i = std::min(last - 1, int((t - firstTime) / step));
    return t - time(i) <= time(i + 1) - t ? i : i + 1;
  }
  int frame(const std::vector<double> &times, bool byTime,
            double scale = 1.) const {
    if (!byTime)
      return std::min(index, int(times.size()) - 1);
    double t = time(index) / scale;
    auto it = std::lower_bound(times.begin(), times.end(), t);
    if (it == times.begin())
      return 0;
    if (it == times.end() || t - it[-1] <= *it - t)
      --it;
    return int(it - times.begin());
  }
  bool advance(Mode mode) {
    switch (mode) {
    case Mode::Once:
      index = std::min(index + 1, last);
      return index < last;
    case Mode::Loop:
      index = index == last ? 0 : index + 1;
      break;
    case Mode::Backward:
      index = index == 0 ? last : index - 1;
      break;
    case Mode::Swing:
      if (index == last)
        direction = -1;
      if (index == 0)
        direction = 1;
      index += direction;
      break;
    }
    return true;
  }
};
} // namespace gmp::animation
