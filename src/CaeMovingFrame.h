#pragma once
#include "CaeTensorSymbols.h"
#include <cstdint>
#include <memory>

namespace gmp {
struct CaeOdbReader;
struct SessionFrame {
  using Point = std::array<double, 3>;
  enum class Rigid { Off, Primary, Both };
  enum Motion { Fixed, Three, Circle, Single };
  struct Pose {
    Point origin{};
    tensor::Basis basis = tensor::globalAxes;
  };
  tensor::System system = tensor::System::Cartesian;
  QString typeName() const {
    switch (system) {
    case tensor::System::Cylindrical:
      return "圆柱";
    case tensor::System::Spherical:
      return "球";
    default:
      return "直角";
    }
  }
  Motion motion = Fixed;
  Pose reference;
  tensor::RigidMotion correction(const Pose &current) const;
  // Immutable ODB rows survive extraction, reordering, and empty groups.
  // Labels alone are ambiguous across instances.
  struct Anchors;
  std::shared_ptr<Anchors> anchors;
  void bind(const CaeOdbReader &odb);
  std::array<std::int64_t, 3> nodes{};
  std::array<Point, 3> rest{};
  static std::optional<Pose> through(const std::array<Point, 3> &points,
                                     bool circle);
  std::optional<Pose>
  locate(int step, double scale,
         const tensor::RigidMotion *relative = nullptr) const;
};
} // namespace gmp
