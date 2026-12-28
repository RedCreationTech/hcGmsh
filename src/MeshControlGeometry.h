#pragma once
#include <QtGui>
#include <algorithm>
#include <cmath>
#include <gmsh.h>
#include <limits>
#include <stdexcept>

namespace gmp::mesh_ui {
using Point = QVector3D;
struct Edge {
  QList<int> ends;
  QList<Point> points;
  double length = 0;
  QVector<double> arc;
  void parameterize() {
    arc = {0.};
    for (int i = 1; i < points.size(); ++i)
      arc << arc.last() + (points[i] - points[i - 1]).length();
    if (!(arc.last() > 0))
      throw std::runtime_error("无法计算边的弧长");
  }
  // The initial uniform polyline can cut across a short spline span.
  // Only refine preview panels whose parametric midpoint deviates from
  // the straight interpolation. Keep the original samples for identity.
  void refineSpline(int id, double first, double last) {
    QMap<double, Point> samples;
    QList<QPair<double, double>> pending;
    double previous = first;
    for (qsizetype j = 0; j < points.size(); ++j) {
      double u = first + (last - first) * j / (points.size() - 1);
      samples.insert(u, points[j]);
      if (j)
        pending.append({previous, u});
      previous = u;
    }
    const auto tolerance = length * 1.e-6;
    for (int level = 0; level < 24 && !pending.empty() && samples.size() < 4096;
         ++level) {
      std::vector<double> t, xyz;
      t.reserve(pending.size());
      for (auto [lo, hi] : pending)
        t.push_back(lo + .5 * (hi - lo));
      gmsh::model::getValue(1, id, t, xyz);
      if (xyz.size() != 3 * t.size())
        throw std::runtime_error("无法读取样条预览");
      QList<QPair<double, double>> next;
      for (qsizetype i = 0; i < pending.size(); ++i) {
        auto [lo, hi] = pending[i];
        auto u = t[i];
        if (u <= lo || u >= hi)
          continue;
        Point mid(xyz[3 * i], xyz[3 * i + 1], xyz[3 * i + 2]);
        const auto linear = (samples.value(lo) + samples.value(hi)) * .5f;
        if ((mid - linear).length() <= tolerance)
          continue;
        samples.insert(u, mid);
        next.append({lo, u});
        next.append({u, hi});
      }
      pending = std::move(next);
    }
    points = samples.values();
    parameterize();
  }
  Point at(double t) const {
    const double d = qBound(0., t, 1.) * arc.last();
    const int i =
        std::min<int>(std::upper_bound(arc.begin(), arc.end(), d) - arc.begin(),
                      arc.size() - 1);
    if (i <= 0 || arc[i] == arc[i - 1])
      return points[i];
    return points[i - 1] + (points[i] - points[i - 1]) *
                               ((d - arc[i - 1]) / (arc[i] - arc[i - 1]));
  }
};
struct Path {
  int edge = 0, from = 0, to = 0;
  void flip() { std::swap(from, to); }
};
struct Seed {
  int count = 0;
  double size = 0;
  int bias = 0; // uniform, single, symmetric
  double ratio = 1;
  bool reverse = false;
  int constraint = 0; // free, finer, fixed
  double maxGrowth = 1.5;
  double anchor = 0; // Fraction from the curve start. Zero means no pin.
  QList<double> additional;
  QList<double> distribution;
  // Retain each requested arc length exactly and distribute the remaining
  // intervals in order. Check the size jump on both sides of every anchor.
  bool fitMultiple(double first, const QList<double> &others) {
    if (others.empty())
      return fitAnchor(first) &&
             std::pow(ratio, 1. / (count - 1)) <= maxGrowth + 1e-9;
    QList<double> points{first};
    points += others;
    if (count <= points.size() || !(first > 0) || !(points.last() < 1))
      return false;
    points.append(1.);
    int k = 0;
    double previous = 0, step = 0;
    distribution = {0.};
    for (int i = 0; i < points.size(); ++i) {
      double end = points[i];
      if (!(end > previous))
        return false;
      int next = qBound(k + 1, qRound(count * end),
                        count - (int(points.size()) - i - 1));
      double spacing = (end - previous) / (next - k);
      if (step > 0 &&
          std::max(step / spacing, spacing / step) > maxGrowth + 1e-9)
        return false;
      for (int j = k + 1; j <= next; ++j)
        distribution << (previous + (j - k) * spacing);
      previous = end;
      k = next;
      step = spacing;
    }
    anchor = first;
    additional = others;
    bias = 0;
    ratio = 1;
    reverse = false;
    constraint = 2;
    return true;
  }
  // Place the nearest interior seed at the requested fraction using a
  // geometric progression. Bound the total ratio like the manual bias UI.
  bool fitAnchor(double t) {
    if (count < 2 || !(t > 0 && t < 1))
      return false;
    const int k = qBound(1, qRound(count * t), count - 1);
    auto at = [&](double exponent) {
      if (std::abs(exponent) < 1e-12)
        return double(k) / count;
      const double r = exponent / (count - 1);
      return std::expm1(k * r) / std::expm1(count * r);
    };
    double hi = std::log(1000.), lo = -hi;
    if (at(lo) < t || at(hi) > t)
      return false;
    for (int j = 0; j < 54; ++j) {
      double mid = (lo + hi) * .5;
      if (at(mid) > t)
        lo = mid;
      else
        hi = mid;
    }
    anchor = t;
    reverse = lo < 0;
    ratio = std::abs(lo) < 1.e-10 ? 1. : std::exp(std::abs(lo));
    bias = 1;
    constraint = 2;
    return true;
  }
  // Change the parameter origin without refitting. Rounding a half-index
  // from the other end could otherwise shift a prescribed node by one cell.
  void flipOrigin() {
    if (bias == 1)
      reverse = !reverse;
    if (!anchor)
      return;
    additional.prepend(anchor);
    std::reverse(additional.begin(), additional.end());
    for (auto &t : additional)
      t = 1. - t;
    anchor = additional.takeFirst();
    if (!distribution.empty()) {
      std::reverse(distribution.begin(), distribution.end());
      for (auto &t : distribution)
        t = 1. - t;
    }
  }
  bool sameSpacing(const Seed &other, int n) const {
    const double c = coefficient(n), d = other.coefficient(n);
    for (int k = 1; k < n; ++k)
      if (std::abs(fraction(k, n, c) - other.fraction(k, n, d)) > 1.e-9)
        return false;
    return true;
  }
  double coefficient(int n) const {
    if (!bias || n < 2 || ratio <= 1)
      return 1.;
    if (bias == 1)
      return std::pow(ratio, (reverse ? -1. : 1.) / (n - 1));
    if (n < 3)
      return 1;
    // Solve for the coefficient giving the requested ratio of actual
    // intervals. The Bump parameter itself describes continuous density.
    double lo = 0, hi = 30;
    for (int i = 0; i < 50; i++) {
      double a = (lo + hi) * .5, c = std::exp(reverse ? a : -a);
      double end = bump(1, n, c);
      int mid = (n - 1) / 2;
      double central = bump(mid + 1, n, c) - bump(mid, n, c);
      if ((reverse ? end / central : central / end) < ratio)
        lo = a;
      else
        hi = a;
    }
    return std::exp(reverse ? hi : -hi);
  }
  double fraction(int k, int n, double c) const {
    if (distribution.size() == n + 1)
      return distribution.at(k);
    if (k == 0 || k == n || !bias || ratio <= 1 || n < 2)
      return double(k) / n;

    if (bias == 1 && c == 1)
      return double(k) / n;
    if (bias == 1)
      return std::expm1(k * std::log(c)) / std::expm1(n * std::log(c));
    return bump(k, n, c);
  }
  // The ratio fixes both extreme sizes up to a common scale. Search even
  // and odd counts separately since a symmetric bias may straddle the centre.
  int countForSizes(double length) const {
    auto smallest = [&](int n) {
      double c = coefficient(n);
      if (bias == 1)
        c = std::max(c, 1. / c);
      int k = bias == 2 && reverse ? (n - 1) / 2 : 0;
      return length * (fraction(k + 1, n, c) - fraction(k, n, c));
    };
    int best = 0;
    double error = std::numeric_limits<double>::infinity();
    for (int start = bias + 1; start <= bias + 2; ++start) {
      int lo = 0, hi = (100002 - start) / 2;
      while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (smallest(start + 2 * mid) > size)
          lo = mid + 1;
        else
          hi = mid;
      }
      for (int i = std::max(0, lo - 1); i <= lo; ++i) {
        int n = start + 2 * i;
        double diff = std::abs(smallest(n) - size);
        if (diff < error) {
          best = n;
          error = diff;
        }
      }
    }
    return best;
  }
  static double bump(int k, int n, double c) {
    if (c == 1)
      return double(k) / n;
    // Gmsh's symmetric Bump law, parametrized by the end/centre density.
    const double x = 2. * k / n - 1;
    if (c < 1) {
      double a = std::sqrt(1 - c);
      return .5 * (1 + std::tanh(x * std::atanh(a)) / a);
    }
    double a = std::sqrt(c - 1);
    return .5 * (1 + std::tan(x * std::atan(a)) / a);
  }
};
struct Settings {
  double size = 0, deviation = .1, minimum = .1;
  bool curvature = false;
  QMap<int, Seed> seeds;
  QMap<int, int> methods; // 0 structured, 1 sweep, 2 free
  QMap<int, Path> paths;
  QMap<int, int> orders, shapes, families, layers;
  QJsonObject json() const {
    QJsonObject local, regions;
    for (int e : seeds.keys()) {
      const auto a = seeds[e];
      QJsonArray values{a.count, a.size,    a.bias,
                        a.ratio, a.reverse, a.constraint};
      if (a.anchor > 0) {
        values.append(a.anchor);
        values.append(a.maxGrowth);
        if (!a.additional.empty()) {
          QJsonArray more;
          for (double v : a.additional)
            more.append(v);
          values.append(more);
        }
      }
      local[QString::number(e)] = values;
    }
    for (int r : methods.keys()) {
      const auto p = paths.value(r);
      regions[QString::number(r)] = QJsonArray{methods[r],
                                               shapes.value(r, -1),
                                               orders.value(r, 1),
                                               families.value(r, -1),
                                               p.edge,
                                               p.from,
                                               p.to,
                                               layers.value(r, 1)};
    }
    return {{"size", size},       {"deviation", deviation},
            {"minimum", minimum}, {"curvature", curvature},
            {"edges", local},     {"regions", regions}};
  }
};
struct Geometry {
  int dim = 0;
  QMap<int, Point> vertices, centers, faceCenters;
  QMap<int, Edge> edges;
  QMap<int, QList<int>> faces, regions;
  QMap<int, QSet<int>> opposite;
  QString key;
  QMap<int, QString> surfaces;
  QMap<int, Point> wallTranslations;
  // A swept elliptical side can be an OCC Unknown after a cut. Accept
  // either a repeated seam or two distinct rails between open rim arcs.
  // Check both the boundary connectivity and the sampled wall interior.
  Point translatedWall(int f) const {
    if (faces[f].size() != 4)
      return {};
    QList<int> rails, rims;
    for (int e : faces[f]) {
      const auto &edge = edges[e];
      if (edge.ends.size() != 2)
        return {};
      (edge.points.size() == 2 ? rails : rims).append(e);
    }
    if (rails.size() != 2 || rims.size() != 2 || rims[0] == rims[1])
      return {};
    const auto &line = edges[rails[0]];
    const auto delta = line.points.last() - line.points.first();
    const auto &second = edges[rails[1]];
    const auto other = second.points.last() - second.points.first();
    if (std::min((delta - other).length(), (delta + other).length()) >
        1.e-5 * line.length)
      return {};
    for (int rim : rims) {
      const auto &ends = edges[rim].ends;
      if ((ends.first() == ends.last()) != (rails[0] == rails[1]) ||
          !((line.ends.contains(ends[0]) && second.ends.contains(ends[1])) ||
            (line.ends.contains(ends[1]) && second.ends.contains(ends[0]))))
        return {};
    }
    for (int e : rims)
      if (std::abs(edges[e].length * line.length - area[f]) > 1.e-4 * area[f])
        return {};
    std::vector<double> low, high, uv, xyz;
    gmsh::model::getParametrizationBounds(2, f, low, high);
    if (low.size() != 2 || high.size() != 2)
      return {};
    constexpr int intervals = 32;
    for (int i = 0; i <= intervals; ++i)
      for (int j = 0; j <= intervals; ++j) {
        uv.push_back(low[0] + (high[0] - low[0]) * i / intervals);
        uv.push_back(low[1] + (high[1] - low[1]) * j / intervals);
      }
    gmsh::model::getValue(2, f, uv, xyz);
    if (xyz.size() != uv.size() / 2 * 3)
      return {};
    const double tol = std::max(1.e-7, 1.e-5 * line.length);
    for (bool transpose : {false, true}) {
      auto at = [&](int i, int j) {
        if (transpose)
          std::swap(i, j);
        int k = 3 * (i * (intervals + 1) + j);
        return Point(xyz[k], xyz[k + 1], xyz[k + 2]);
      };
      auto shift = at(0, intervals) - at(0, 0);
      if (!(std::min((shift - delta).length(), (shift + delta).length()) <=
            tol))
        continue;
      bool valid = true;
      for (int i = 0; valid && i <= intervals; ++i)
        for (int j = 0; j <= intervals; ++j)
          if (!((at(i, j) - at(i, 0) - shift * (double(j) / intervals))
                    .length() <= tol)) {
            valid = false;
            break;
          }
      if (valid)
        return delta;
    }
    return {};
  }
  // Measure the change in direction at the shared CAD vertex, not the
  // angle between chords. Chords would break smooth chains of short arcs.
  QSet<int> byAngle(int start, bool face, double degrees) const {
    QSet<int> result{start};
    if (degrees <= 0)
      return result;
    QMap<int, QList<int>> incident;
    if (face) {
      for (auto i = faces.cbegin(); i != faces.cend(); ++i)
        for (int edge : i.value())
          incident[edge] << i.key();
    } else {
      for (auto i = edges.cbegin(); i != edges.cend(); ++i)
        for (int vertex : i.value().ends)
          incident[vertex] << i.key();
    }
    auto below = [degrees](const Point &a, const Point &b) {
      if (a.isNull() || b.isNull())
        return false;
      const double turn = std::atan2(Point::crossProduct(a, b).length(),
                                     Point::dotProduct(a, b));
      return turn < degrees * std::acos(-1.) / 180. - 1.e-7;
    };
    auto tangent = [this](int edge, int vertex) {
      const auto &pts = edges[edge].points;
      const auto v = vertices[vertex];
      const bool first =
          (v - pts.first()).lengthSquared() < (v - pts.last()).lengthSquared();
      if (pts.size() == 2)
        return (first ? pts.last() - pts.first() : pts.first() - pts.last())
            .normalized();
      std::vector<double> lo, hi, xyz;
      gmsh::model::getParametrizationBounds(1, edge, lo, hi);
      gmsh::model::getDerivative(1, edge, {first ? lo.at(0) : hi.at(0)}, xyz);
      auto t = Point(xyz.at(0), xyz.at(1), xyz.at(2)).normalized();
      return first ? t : -t;
    };
    auto normal = [](int f, const std::vector<double> &point) {
      std::vector<double> uv, n;
      gmsh::model::getParametrization(2, f, point, uv);
      gmsh::model::getNormal(f, uv, n);
      return Point(n.at(0), n.at(1), n.at(2)).normalized();
    };
    auto smooth = [&](int a, int b, int joint) {
      try {
        if (!face)
          return below(-tangent(a, joint), tangent(b, joint));
        std::vector<double> lo, hi;
        gmsh::model::getParametrizationBounds(1, joint, lo, hi);
        for (double t : {.25, .5, .75}) {
          std::vector<double> p;
          gmsh::model::getValue(1, joint,
                                {lo.at(0) + t * (hi.at(0) - lo.at(0))}, p);
          if (!below(normal(a, p), normal(b, p)))
            return false;
        }
        return true;
      } catch (const std::exception &) {
        // Singular CAD derivatives end the chain without dropping the pick.
        return false;
      }
    };
    QList<int> pending{start};
    while (!pending.empty()) {
      const int id = pending.takeLast();
      const auto joints = face ? faces.value(id) : edges.value(id).ends;
      for (int joint : joints)
        for (int other : incident[joint])
          if (!result.contains(other) && smooth(id, other, joint)) {
            result.insert(other);
            pending.append(other);
          }
    }
    return result;
  }
  QMap<int, double> area, volume;
  QMap<int, double> instanceSizes;
  bool restore(QJsonObject obj, Settings &target) const {
    Settings s;
    s.size = obj["size"].toDouble();
    s.deviation = obj["deviation"].toDouble();
    s.minimum = obj["minimum"].toDouble();
    s.curvature = obj["curvature"].toBool();
    if (s.size < 1e-6 || s.size > 1000 || s.deviation < .001 ||
        s.deviation > .5 || s.minimum < .01 || s.minimum > 1)
      return false;
    auto local = obj["edges"].toObject();
    for (auto k : local.keys()) {
      auto a = local[k].toArray();
      int id = k.toInt();
      if ((a.size() != 6 && a.size() != 8 && a.size() != 9) ||
          !edges.contains(id))
        return false;
      Seed v{a[0].toInt(),    a[1].toDouble(), a[2].toInt(),
             a[3].toDouble(), a[4].toBool(),   a[5].toInt()};
      if (v.count < 0 || v.count > 100000 || (!v.count && v.size < 1e-6) ||
          v.bias < 0 || v.bias > 2 || v.ratio < 1 || v.ratio > 1000 ||
          v.constraint < 0 || v.constraint > 2)
        return false;
      if (a.size() >= 8) {
        QList<double> more;
        if (a.size() == 9) {
          if (a[8].toArray().empty())
            return false;
          for (auto val : a[8].toArray())
            more << val.toDouble();
        }
        v.maxGrowth = a[7].toDouble();
        if (v.maxGrowth < 1 || v.maxGrowth > 1000 ||
            !v.fitMultiple(a[6].toDouble(), more))
          return false;
      }
      s.seeds[id] = v;
    }
    for (int r : regions.keys()) {
      auto a = obj["regions"].toObject().value(QString::number(r)).toArray();
      if (a.size() != 8)
        return false;
      s.layers[r] = a[7].toInt();
      if (s.layers[r] < 1 || s.layers[r] > 10000)
        return false;
      s.methods[r] = a[0].toInt();
      s.shapes[r] = a[1].toInt();
      s.orders[r] = a[2].toInt();
      s.families[r] = a[3].toInt();
      if (s.methods[r] < 0 || s.methods[r] > 3 || s.shapes[r] < -1 ||
          s.shapes[r] > 5 || s.orders[r] < 1 || s.orders[r] > 2)
        return false;
      int kind = s.shapes[r];
      if (kind < -1 || s.families[r] < -1 || s.families[r] > 2)
        return false;
      if (kind != -1 && ((dim == 3) != (kind <= 3)))
        return false;
      if (kind == 1 || kind == 3) {
        if (s.methods[r] != 1 && s.methods[r] != 3)
          return false;
      } else if (s.methods[r] == 3 ||
                 ((s.methods[r] == 0 || s.methods[r] == 1) &&
                  !reason(r).isEmpty()))
        return false;
      if (s.methods[r] == 1 || s.methods[r] == 3) {
        auto p = pathFor(r, a[4].toInt());
        if (p.from == a[6].toInt())
          p.flip();
        if (!p.edge || p.from != a[5].toInt() || p.to != a[6].toInt())
          return false;
        s.paths[r] = p;
      }
    }
    target = s;
    return true;
  }
  static QList<int> children(int d, int tag) {
    gmsh::vectorpair result;
    gmsh::model::getBoundary({{d, tag}}, result, false, false, false);
    QList<int> ids;
    for (auto p : result)
      ids << p.second;
    return ids;
  }
  static Point center(int d, int id) {
    double x, y, z;
    gmsh::model::occ::getCenterOfMass(d, id, x, y, z);
    return Point(x, y, z);
  }
  void read(QString identity) {
    dim = gmsh::model::getDimension();
    if (dim != 3 && dim != 2)
      throw std::runtime_error("请选择二维或三维几何部件");
    gmsh::vectorpair top;
    gmsh::model::getEntities(top, dim);
    QMap<int, QPair<double, double>> splineBounds;
    QByteArray bytes;
    QDataStream stream(&bytes, QIODevice::WriteOnly);
    stream << identity << dim;
    for (auto [d, r] : top) {
      centers[r] = center(d, r);
      if (d == 3)
        gmsh::model::occ::getMass(d, r, volume[r]);
      regions[r] = dim == 3 ? children(3, r) : QList<int>{r};

      for (int f : regions[r]) {
        if (faces.contains(f))
          continue;
        faceCenters[f] = center(2, f);
        std::string surface;
        gmsh::model::getType(2, f, surface);
        surfaces[f] = QString::fromStdString(surface);
        gmsh::model::occ::getMass(2, f, area[f]);
        faces[f] = children(2, f);

        for (int id : faces[f]) {
          if (edges.contains(id))
            continue;
          auto &e = edges[id];
          e.ends = children(1, id);
          gmsh::model::occ::getMass(1, id, e.length);
          if (!(e.length > 0))
            throw std::runtime_error("退化边，请先修复几何");
          std::vector<double> a, b, t, x;
          gmsh::model::getParametrizationBounds(1, id, a, b);
          if (a.empty() || b.empty())
            throw std::runtime_error("无法读取几何边");
          std::string type;
          gmsh::model::getType(1, id, type);
          if (type == "BSpline")
            splineBounds.insert(id, {a[0], b[0]});
          int steps = type == "Line" ? 1 : 256;
          for (int i = 0; i <= steps; i++)
            t.push_back(a[0] + (b[0] - a[0]) * i / steps);
          gmsh::model::getValue(1, id, t, x);
          if (x.size() != 3 * t.size())
            throw std::runtime_error("无法读取曲线");
          for (size_t i = 0; i < x.size(); i += 3)
            e.points << Point(x[i], x[i + 1], x[i + 2]);
          e.parameterize();
          for (int v : e.ends) {
            gmsh::model::getValue(0, v, {}, x);
            if (x.size() != 3)
              throw std::runtime_error("无法读取端点");
            vertices[v] = Point(x[0], x[1], x[2]);
          }
        }
        if (faces[f].size() == 4)
          for (int i : faces[f])
            for (int j : faces[f])
              if (i != j && edges[i].ends.size() == 2 &&
                  !edges[j].ends.contains(edges[i].ends[0]) &&
                  !edges[j].ends.contains(edges[i].ends[1]))
                opposite[i] << j;
      }
    }
    if (edges.empty())
      throw std::runtime_error("当前对象没有可播种的几何边");
    for (int f : faces.keys()) {
      if (surfaces[f] != "Unknown" && surfaces[f] != "Surface of Extrusion" &&
          surfaces[f] != "BSpline surface")
        continue;
      try {
        const auto shift = translatedWall(f);
        if (!shift.isNull())
          wallTranslations[f] = shift;
      } catch (const std::exception &) {
        // A non-evaluable wall must not prevent free meshing.
      }
    }
    // OCC/XAO restores can reorder boundary loops and introduce round-off.
    // Keep tags, orientation and curve shape, without hashing raw FP bits.
    auto sorted = [](QList<int> ids) {
      std::sort(ids.begin(), ids.end());
      return ids;
    };
    auto number = [&](double x) {
      stream << QString::number(std::abs(x) < 1e-7 ? 0. : x, 'g', 7);
    };
    auto point = [&](Point a) {
      number(a.x());
      number(a.y());
      number(a.z());
    };
    for (int r : regions.keys()) {
      stream << r << sorted(regions[r]);
      point(centers[r]);
    }
    for (int f : faces.keys()) {
      stream << f << sorted(faces[f]) << surfaces[f];
      point(faceCenters[f]);
      number(area[f]);
    }
    for (int id : edges.keys()) {
      const auto &edge = edges[id];
      stream << id << sorted(edge.ends);
      number(edge.length);
      for (auto p : edge.points)
        point(p);
    }
    key = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
    for (auto it = splineBounds.cbegin(); it != splineBounds.cend(); ++it)
      edges[it.key()].refineSpline(it.key(), it.value().first,
                                   it.value().second);
  }
  QSet<int> regionEdges(int r) const {
    QSet<int> ids;
    for (int f : regions[r])
      for (int e : faces[f])
        ids << e;
    return ids;
  }
  QList<int> faceLoop(int f) const {
    auto list = faces[f];
    if (list.size() != 4)
      return {};
    auto loop = edges[list.takeFirst()].ends;
    if (loop.size() != 2)
      return {};
    while (!list.empty()) {
      int id = 0;
      for (int e : list)
        if (edges[e].ends.size() == 2 && edges[e].ends.contains(loop.last())) {
          id = e;
          break;
        }
      if (!id)
        return {};
      auto ends = edges[id].ends;
      loop << (ends.first() == loop.last() ? ends.last() : ends.first());
      list.removeOne(id);
    }
    if (loop.takeLast() != loop.first() ||
        QSet<int>(loop.begin(), loop.end()).size() != 4)
      return {};
    return loop;
  }
  QString reason(int r) const {
    if (dim == 3 && regions[r].size() != 6)
      return QString("体 %1 有 %2 个面，映射需要 6 "
                     "个面。请在孔洞周围切分或改用自由四面体。")
          .arg(r)
          .arg(regions[r].size());
    for (int f : regions[r])
      if (faceLoop(f).isEmpty())
        return QString("面 %1 有 %2 条边，无法四边映射。请先切分该面。")
            .arg(f)
            .arg(faces[f].size());
    return {};
  }
  // A translated pair of planar profiles may include holes. Check every
  // side and rail before allowing the worker to reconstruct the extrusion.
  // The sign of each paired edge encodes the relative parametrization.
  Path extrusion(int r, int rail, QMap<int, int> *pairs = nullptr) const {
    const auto line = edges.value(rail);
    if (dim != 3 || line.points.size() != 2 || !regionEdges(r).contains(rail))
      return {};
    const Point shift = line.points.last() - line.points.first();
    const double tol = std::max(1e-7, double(shift.length()) * 1e-5);
    for (int f : regions[r]) {
      if (surfaces[f] != "Plane" || faces[f].contains(rail))
        continue;
      for (int h : regions[r]) {
        if (f == h || surfaces[h] != "Plane" ||
            faces[h].size() != faces[f].size() ||
            (faceCenters[h] - faceCenters[f] - shift).length() > tol ||
            std::abs(area[f] * shift.length() - volume[r]) > 1e-5 * volume[r])
          continue;
        bool valid = true;
        QMap<int, int> matched;
        auto boundary = faces[h];
        QSet<int> remaining(boundary.begin(), boundary.end());
        for (int e : faces[f]) {
          int match = 0;
          for (int b : remaining) {
            if (std::abs(edges[e].length - edges[b].length) > tol)
              continue;
            bool forward = true, backward = true;
            for (double t : {0., .25, .5, .75, 1.}) {
              auto p = edges[e].at(t) + shift;
              forward &= (p - edges[b].at(t)).length() < tol;
              backward &= (p - edges[b].at(1 - t)).length() < tol;
            }
            if (forward || backward) {
              match = b;
              if (pairs) {
                matched[e] = forward ? b : -b;
                matched[b] = forward ? e : -e;
              }
              break;
            }
          }
          if (!match) {
            valid = false;
            break;
          }
          remaining.remove(match);
        }
        if (!valid)
          continue;
        for (int side : regions[r]) {
          if (side == f || side == h)
            continue;
          if (surfaces[side] != "Plane" && surfaces[side] != "Cylinder") {
            const Point d = wallTranslations.value(side);
            if (!wallTranslations.contains(side) ||
                std::min((shift - d).length(), (shift + d).length()) > tol) {
              valid = false;
              break;
            }
          }
          int rails = 0;
          for (int e : faces[side]) {
            if (faces[f].contains(e) || faces[h].contains(e))
              continue;
            auto pts = edges[e].points;
            auto d = pts.last() - pts.first();
            if (pts.size() != 2 ||
                std::min((shift - d).length(), (shift + d).length()) > tol)
              valid = false;
            rails++;
          }
          if (!rails)
            valid = false;
        }
        if (valid) {
          if (pairs)
            *pairs = matched;
          return {rail, f, h};
        }
      }
    }
    return {};
  }
  Path autoPath(int r, bool layered) const {
    auto candidates = regionEdges(r).values();
    std::sort(candidates.begin(), candidates.end());
    for (int e : candidates) {
      const auto p = layered ? extrusion(r, e) : pathFor(r, e);
      if (p.edge)
        return p;
    }
    return {};
  }
  Path pathFor(int r, int id) const {
    if (!reason(r).isEmpty())
      return extrusion(r, id);
    if (dim != 3 || !regionEdges(r).contains(id) || edges[id].ends.size() != 2)
      return {};
    Path path{id};
    auto ends = edges[id].ends;
    if ((vertices[ends.first()] - edges[id].points.first()).length() >
        (vertices[ends.last()] - edges[id].points.first()).length())
      std::swap(ends.first(), ends.last());
    for (int f : regions[r]) {
      auto loop = faceLoop(f);
      if (loop.contains(ends.first()) && !loop.contains(ends.last()))
        path.from = f;
      if (loop.contains(ends.last()) && !loop.contains(ends.first()))
        path.to = f;
    }
    if (!path.from || !path.to)
      return {};
    return path;
  }
  Path between(int r, int a, int b) const {
    for (int e : regionEdges(r)) {
      auto p = pathFor(r, e);
      if (p.from == b)
        p.flip();
      if (p.from == a && p.to == b)
        return p;
    }
    return {};
  }
  // Gmsh Transfinite Volume takes the oriented source loop followed by
  // corresponding vertices of the opposite face.
  QList<int> corners(int r, Path path) const {
    auto src = faceLoop(path.from), dst = faceLoop(path.to);
    if (src.size() != 4 || dst.size() != 4)
      return {};
    auto u = vertices[src[1]] - vertices[src[0]],
         v = vertices[src[3]] - vertices[src[0]];
    if (Point::dotProduct(Point::crossProduct(u, v),
                          faceCenters[path.to] - faceCenters[path.from]) < 0)
      std::swap(src[1], src[3]);
    QList<int> result = src;
    for (int a : src)
      for (int e : regionEdges(r)) {
        auto ends = edges[e].ends;
        if (!ends.contains(a))
          continue;
        for (int b : ends)
          if (dst.contains(b))
            result << b;
      }
    return result.size() == 8 ? result : QList<int>{};
  }
  int divisions(int e, const Settings &s) const {
    auto local = s.seeds.value(e);
    if (local.count)
      return local.count;
    auto h = local.size > 0 ? local.size : instanceSizes.value(e, s.size);
    double n = std::ceil(edges[e].length / h);
    if (s.curvature && !local.size && edges[e].points.size() > 2) {
      double angle = 0;
      const auto pts = edges[e].points;
      for (int i = 2; i < pts.size(); i++) {
        auto a = (pts[i - 1] - pts[i - 2]).normalized(),
             b = (pts[i] - pts[i - 1]).normalized();
        angle += std::acos(qBound(-1., double(Point::dotProduct(a, b)), 1.));
      }
      n = std::max(n,
                   std::min(std::ceil(angle / (4 * std::atan(2 * s.deviation))),
                            std::ceil(edges[e].length / (s.size * s.minimum))));
    }
    return int(qBound(1., n, 1000001.));
  }
  // Resolve each connected set of opposing edges once, including edges on
  // a shared partition. A local prescription overrides approximate part seeds.
  QString resolve(const Settings &s, QMap<int, int> &counts,
                  QSet<int> &bad) const {
    QSet<int> mapped;
    for (int r : regions.keys())
      if (s.methods.value(r) != 2 && s.shapes.value(r) != 1 &&
          s.shapes.value(r) != 3)
        mapped.unite(regionEdges(r));
    QSet<int> visited;
    for (int edge : edges.keys()) {
      if (visited.contains(edge))
        continue;
      QSet<int> group{edge};
      QList<int> todo{edge};
      while (!todo.empty()) {
        int e = todo.takeLast();
        if (mapped.contains(e))
          for (int j : opposite[e])
            if (mapped.contains(j) && !group.contains(j)) {
              group << j;
              todo << j;
            }
      }
      visited.unite(group);
      int fixed = 0, source = 0, approx = 1, finer = 0, lowerEdge = 0;
      for (int e : group) {
        int n = divisions(e, s);
        approx = std::max(approx, n);
        if (!s.seeds.contains(e))
          continue;
        if (s.seeds[e].constraint == 0)
          continue;
        if (s.seeds[e].constraint == 1) {
          if (n > finer) {
            finer = n;
            lowerEdge = e;
          }
          continue;
        }
        if (fixed && fixed != n) {
          bad = {e, source};
          return QString("种子冲突 · 边 %1 为 %2 段，边 %3 为 %4 "
                         "段。映射对边需等分。")
              .arg(source)
              .arg(fixed)
              .arg(e)
              .arg(n);
        }
        fixed = n;
        source = e;
      }
      if (fixed && fixed < finer) {
        bad = {source, lowerEdge};
        return QString("种子冲突 · 边 %1 固定 %2 段，小于边 %3 部分约束下限 %4")
            .arg(source)
            .arg(fixed)
            .arg(lowerEdge)
            .arg(finer);
      }
      for (int e : group) {
        counts[e] = fixed ? fixed : approx;
        auto seed = s.seeds.value(e);
        if (s.seeds.contains(e) && counts[e] < 3 && edges[e].ends.size() == 2 &&
            edges[e].ends.first() == edges[e].ends.last()) {
          bad = {e};
          return QString("闭合边 %1 至少需要 3 段").arg(e);
        }
        if (seed.bias && counts[e] <= seed.bias) {
          bad = {e};
          return QString("偏置需要至少 %1 段").arg(seed.bias + 1);
        }
      }
    }
    return {};
  }
};
} // namespace gmp::mesh_ui
