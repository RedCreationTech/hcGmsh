#pragma once
#include "CaeNumericForm.h"
#include "CaeResultValue.h"
#include <limits>

namespace gmp::resultValue {
// index -1 is the vector norm. The phase of an invariant is undefined.
inline double complexInvariant(const Tensor &re, const Tensor &im, int index,
                               history::NumericForm form) {
  using Form = history::NumericForm;
  auto reduce = [index](const Tensor &t) {
    return index == -1 ? std::hypot(t[0], t[1], t[2]) : invariant(t, index);
  };
  auto project = [&](double angle) {
    Tensor t{};
    const Form at{Form::AtAngle, angle};
    for (int k = 0; k < (index < 0 ? 3 : 6); ++k)
      t[k] = at.value({re[k], im[k]});
    return reduce(t);
  };
  switch (form.mode) {
  case Form::Real:
    return reduce(re);
  case Form::Imaginary:
    return reduce(im);
  case Form::Phase:
    return std::numeric_limits<double>::quiet_NaN();
  case Form::Magnitude:
    return std::hypot(reduce(re), reduce(im));
  case Form::AtAngle:
    return project(form.angle);
  default:
    break;
  }
  // Vector norm and Mises squared are quadratic forms. Their extrema
  // are the singular values of the two columns in the corresponding
  // metric. Orthogonalize once instead of sweeping angles at every node.
  if (index == -1 || index == 0) {
    auto metric = [index](const Tensor &v) -> Tensor {
      if (index == -1)
        return {v[0], v[1], v[2]};
      const double a = std::sqrt(.5), b = std::sqrt(3.);
      return {a * (v[0] - v[1]), a * (v[1] - v[2]), a * (v[2] - v[0]),
              b * v[3],          b * v[4],          b * v[5]};
    };
    auto x = metric(re), y = metric(im);
    double scale = 0;
    for (int k = 0; k < 6; ++k)
      scale = std::max({scale, std::abs(x[k]), std::abs(y[k])});
    if (!scale)
      return 0;
    double xx = 0, yy = 0, xy = 0;
    for (int k = 0; k < 6; ++k) {
      x[k] /= scale;
      y[k] /= scale;
      xx += x[k] * x[k];
      yy += y[k] * y[k];
      xy += x[k] * y[k];
    }
    double angle = .5 * std::atan2(2 * xy, xx - yy);
    double c = std::cos(angle), s = std::sin(angle), norm = 0;
    for (int k = 0; k < 6; ++k)
      norm = std::hypot(norm, form.mode == Form::Minimum ? s * x[k] - c * y[k]
                                                         : c * x[k] + s * y[k]);
    return norm * scale;
  }
  // A principal value may change rank during a cycle. Search the whole
  // period, then refine each local extremum, including across zero degrees.
  auto score = [&](double a) {
    const double v = project(a);
    return form.mode == Form::Minimum   ? -v
           : form.mode == Form::Maximum ? v
                                        : std::abs(v);
  };
  constexpr int n = 72;
  constexpr double step = 360. / n;
  std::array<double, n> sweep;
  for (int i = 0; i < n; ++i)
    sweep[i] = score(i * step);
  double best = *std::max_element(sweep.begin(), sweep.end());
  for (int i = 0; i < n; ++i) {
    const double v = sweep[i], left = sweep[(i + n - 1) % n],
                 right = sweep[(i + 1) % n];
    if (v < left || v < right || (v == left && v == right))
      continue;
    double a = (i - 1) * step, b = (i + 1) * step;
    for (int j = 0; j < 64; ++j) {
      double x = a + (b - a) / 3., y = b - (b - a) / 3.;
      double p = score(x), q = score(y);
      best = std::max({best, p, q});
      if (p < q)
        a = x;
      else
        b = y;
    }
  }
  return form.mode == Form::Minimum ? -best : best;
}
} // namespace gmp::resultValue
