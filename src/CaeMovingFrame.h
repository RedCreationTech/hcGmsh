#pragma once
#include "CaeTensorSymbols.h"
#include <cstdint>

namespace gmp {
struct SessionFrame {
  using Point = std::array<double, 3>;
  enum Motion { Fixed, Three, Circle, Single };
  struct Pose {
    Point origin{};
    tensor::Basis basis = tensor::globalAxes;
  };
  Motion motion = Fixed;
  Pose reference;
  // The read-only ODB cache uses one immutable mesh for all frames. Bind
  // surface indices and verify rest positions instead of matching by distance
  // (two instances may have coincident nodes and identical node labels).
  std::array<std::int64_t, 3> nodes{};
  std::array<Point, 3> rest{};
  static std::optional<Pose> through(const std::array<Point, 3> &points,
                                     bool circle);
  std::optional<Pose> locate(vtkPolyData *surface, double scale,
                             bool projected) const;
};
} // namespace gmp
