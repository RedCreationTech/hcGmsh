#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <cmath>

namespace gmp::history {
// The reader's monotonically increasing sample keys identify stored fields.
// Physical coordinates (including repeated frequencies) belong to each step.
struct FrameDomain {
  enum Kind { Time, Modal, Frequency, Arc };
  Kind kind = Time;
  bool base = false;
  QList<double> coordinates, secondary;
  bool spectral() const { return kind == Modal || kind == Frequency; }
  bool isBase(int local) const { return base && local == 0; }
  QString typeName() const {
    switch (kind) {
    case Modal:
      return "模态";
    case Frequency:
      return "频率";
    case Arc:
      return "弧长";
    case Time:
      return "时间";
    }
    return {};
  }
  bool read(const QJsonObject &obj, int size) {
    if (obj.contains("domain") && !obj.value("domain").isString())
      return false;
    auto domain = obj.value("domain").toString("time");
    if (obj.contains("base_state") && !obj.value("base_state").isBool())
      return false;
    base = obj.value("base_state").toBool();
    if (domain == "time") {
      if (obj.contains("frame_times")) {
        auto values = obj["frame_times"].toArray();
        double period = obj["period"].toDouble(-1);
        if (values.size() != size || !(obj["start_time"].toDouble(-1) >= 0) ||
            !(period >= 0))
          return false;
        for (auto t : values) {
          double x = t.toDouble(-1);
          if (!(x >= 0 && x <= period) ||
              (!coordinates.empty() && x <= coordinates.back()))
            return false;
          coordinates << x;
        }
      }
      return true;
    }
    if (domain == "modal")
      kind = Modal;
    else if (domain == "frequency")
      kind = Frequency;
    else if (domain == "arc" && !base)
      kind = Arc;
    else
      return false;
    auto x = obj.value(spectral() ? "frequencies" : "arc_lengths").toArray();
    auto y = obj.value(kind == Modal ? "modes" : "load_factors").toArray();
    if (x.size() != size || (kind != Frequency && y.size() != size))
      return false;
    for (int i = 0; i < size; ++i) {
      if (isBase(i)) {
        if (!x.at(i).isNull())
          return false;
        coordinates << 0.;
        secondary << 0.;
        continue;
      }
      double v = x.at(i).toDouble(-1);
      if (!std::isfinite(v) || v < 0)
        return false;
      if (kind == Arc && i && v <= coordinates.back())
        return false;
      coordinates << v;
      if (kind == Frequency)
        continue;
      if (!y.at(i).isDouble() || !std::isfinite(y.at(i).toDouble()))
        return false;
      double b = y.at(i).toDouble();
      if (kind == Modal &&
          (b <= 0 || std::floor(b) != b || (i && b <= secondary.back())))
        return false;
      secondary << b;
    }
    return true;
  }
};
} // namespace gmp::history
