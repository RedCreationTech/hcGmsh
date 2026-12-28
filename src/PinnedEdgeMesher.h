#pragma once
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <gmsh.h>
#include <limits>
#include <map>
#include <numeric>
#include <set>
#include <stdexcept>

namespace gmp::edge_worker {
// Integral of the quadratic through endpoint and midpoint speeds. At
// t=1 this is Simpson's rule. Use the same integral for partial lengths.
struct ArcPanel {
  double lo, hi, a, m, b;
  double arc(double t) const {
    return (hi - lo) * t *
           (a + t * ((4 * m - 3 * a - b) / 2 + t * (2. / 3) * (a - 2 * m + b)));
  }
  double length() const { return (hi - lo) * (a + 4 * m + b) / 6; }
};

inline std::vector<double> parameters(int edge, const QJsonArray &distances,
                                      double begin, double end,
                                      int initial = 16) {
  if (!(std::isfinite(begin) && std::isfinite(end) && end > begin))
    throw std::runtime_error("Invalid curve bounds");
  std::vector<double> fractions;
  for (auto value : distances) {
    double f = value.toDouble();
    if (!(f > 0 && f < 1 && (fractions.empty() || f > fractions.back())))
      throw std::runtime_error("Invalid curve fraction");
    fractions.push_back(f);
  }
  std::string type;
  gmsh::model::getType(1, edge, type);
  if (type == "Line") {
    for (auto &f : fractions)
      f = begin + (end - begin) * f;
    return fractions;
  }
  // Batch calls across each level of the subdivision. A repeated knot
  // can cause a jump in speed. Uniform refinement wastes samples on the
  // smooth spans without resolving the panel containing that jump.
  auto speeds = [edge](const std::vector<double> &grid) {
    std::vector<double> derivative, values;
    gmsh::model::getDerivative(1, edge, grid, derivative);
    values.reserve(grid.size());
    for (size_t j = 0; j < grid.size(); ++j) {
      double v = std::hypot(derivative.at(3 * j), derivative.at(3 * j + 1),
                            derivative.at(3 * j + 2));
      if (!std::isfinite(v))
        throw std::runtime_error("Invalid curve derivative");
      values.push_back(v);
    }
    return values;
  };
  double span = end - begin;
  std::vector<double> grid;
  for (int i = 0; i < 2 * initial; i++)
    grid.push_back(begin + span * (i / (2. * initial)));
  grid.push_back(end);
  auto v = speeds(grid);
  std::vector<ArcPanel> pending, panels;
  double scale = 0;
  for (int i = 0; i < 2 * initial; i += 2) {
    pending.push_back({grid[i], grid[i + 2], v[i], v[i + 1], v[i + 2]});
    scale += pending.back().length();
  }
  if (!(scale > 0 && std::isfinite(scale)))
    throw std::runtime_error("Invalid curve length");
  for (int level = 0; !pending.empty(); ++level) {
    if (level >= 52 || panels.size() + pending.size() > 65536)
      throw std::runtime_error("Curve arc length did not converge");
    grid.clear();
    for (const auto &p : pending) {
      double h = p.hi - p.lo;
      grid.push_back(p.lo + .25 * h);
      grid.push_back(p.lo + .75 * h);
    }
    v = speeds(grid);
    // An entire fast span between two knots can fall between every
    // derivative sample. Its displacement still appears in the chord.
    grid.clear();
    for (const auto &p : pending) {
      grid.push_back(p.lo);
      grid.push_back(p.hi);
    }
    std::vector<double> points;
    gmsh::model::getValue(1, edge, grid, points);
    if (points.size() != 6 * pending.size())
      throw std::runtime_error("Missing curve coordinates");
    std::vector<ArcPanel> next;
    for (size_t j = 0; j < pending.size(); ++j) {
      const auto &p = pending[j];
      double h = p.hi - p.lo, mid = p.lo + .5 * h;
      ArcPanel left{p.lo, mid, p.a, v[2 * j], p.m},
          right{mid, p.hi, p.m, v[2 * j + 1], p.b};
      // A correct total alone does not guarantee correct seed positions.
      // Bound the error in the partial integral independently, and stop
      // refining isolated jumps once the whole panel is negligible.
      double error = std::abs(left.length() + right.length() - p.length());
      double tiny = scale * 1.e-13;
      const auto *x = &points.at(6 * j);
      double chord = std::hypot(x[3] - x[0], x[4] - x[1], x[5] - x[2]);
      if (!std::isfinite(chord))
        throw std::runtime_error("Invalid curve coordinates");
      double coordScale =
          std::max({std::abs(x[0]), std::abs(x[1]), std::abs(x[2]), scale});
      double roundoff =
          32 * std::numeric_limits<double>::epsilon() * coordScale;
      if (p.length() + tiny + roundoff >= chord &&
          ((error <= 1.e-12 * scale * (h / span) &&
            std::abs(left.length() - p.arc(.5)) <= tiny) ||
           h * std::max({p.a, p.m, p.b, left.m, right.m}) <= tiny)) {
        panels.push_back(p);
      } else {
        if (!(mid > p.lo && mid < p.hi))
          throw std::runtime_error("Insufficient curve parameter resolution");
        next.push_back(left);
        next.push_back(right);
      }
    }
    pending = std::move(next);
  }
  std::sort(panels.begin(), panels.end(),
            [](const ArcPanel &a, const ArcPanel &b) { return a.lo < b.lo; });
  std::vector<double> length{0};
  for (const auto &p : panels)
    length.push_back(length.back() + p.length());
  if (!(length.back() > 0 && std::isfinite(length.back())))
    throw std::runtime_error("Invalid curve length");
  // An entire hairpin can fit between the derivative samples and
  // return to the original chord. OCC integrates over the spline knots,
  // so use its length as an independent check before moving any nodes.
  if (type == "BSpline") {
    double reference = 0;
    gmsh::model::occ::getMass(1, edge, reference);
    if (!(reference > 0 && std::isfinite(reference)))
      throw std::runtime_error("Invalid spline reference length");
    if (std::abs(reference - length.back()) > reference * 1e-5) {
      if (initial >= 4096)
        throw std::runtime_error("Spline arc length could not be verified");
      return parameters(edge, distances, begin, end, initial * 4);
    }
  }
  std::vector<double> target;
  for (double fraction : fractions) {
    double d = length.back() * fraction;
    auto it = std::lower_bound(length.begin() + 1, length.end(), d);
    size_t k = it - length.begin() - 1;
    const auto &p = panels[k];
    double low = 0, high = 1;
    for (int i = 0; i < 48; i++) {
      double t = (low + high) * .5;
      if (p.arc(t) < d - length[k])
        low = t;
      else
        high = t;
    }
    double u = p.lo + (p.hi - p.lo) * ((low + high) * .5);
    if (!(u > begin && u < end && (target.empty() || u > target.back())))
      throw std::runtime_error("Non-monotone curve parameters");
    target.push_back(u);
  }
  return target;
}

inline void relocate(int edge, const QJsonArray &distances,
                     std::map<size_t, std::vector<double>> &expected) {
  std::vector<size_t> nodes;
  std::vector<double> xyz, params, lo, hi;
  gmsh::model::mesh::getNodes(nodes, xyz, params, 1, edge, false, true);
  if (nodes.size() != size_t(distances.size()) || nodes.size() != params.size())
    throw std::runtime_error("Unexpected first-order curve node count");
  std::vector<size_t> order(nodes.size());
  std::iota(order.begin(), order.end(), 0);
  std::sort(order.begin(), order.end(),
            [&](size_t a, size_t b) { return params[a] < params[b]; });
  gmsh::model::getParametrizationBounds(1, edge, lo, hi);
  const auto target = parameters(edge, distances, lo.at(0), hi.at(0));
  gmsh::model::getValue(1, edge, target, xyz);
  for (size_t j = 0; j < target.size(); ++j) {
    auto id = nodes[order[j]];
    auto &point = expected[id];
    point = {xyz.at(3 * j), xyz.at(3 * j + 1), xyz.at(3 * j + 2)};
    gmsh::model::mesh::setNode(id, point, {target[j]});
  }
}

// The 1D pass has already copied the source nodes. Match the copies on
// adjacent swept walls before moving either rim. OCC can retain a coincident
// original wall alongside its generated counterpart. Both must agree.
inline void relocateSweep(int edge, const QJsonArray &fractions,
                          const QJsonArray &shift,
                          std::map<size_t, std::vector<double>> &expected) {
  if (shift.size() != 3)
    throw std::runtime_error("Invalid sweep translation");
  std::vector<int> up, down;
  gmsh::model::getAdjacencies(1, edge, up, down);
  std::set<int> other;
  for (int f : up) {
    gmsh::vectorpair boundary;
    gmsh::model::getBoundary({{2, f}}, boundary, false, false);
    for (auto [dim, id] : boundary)
      if (id != edge)
        other.insert(id);
  }
  auto samples = [](int e) {
    std::vector<size_t> ids;
    std::vector<double> xyz, params;
    gmsh::model::mesh::getNodes(ids, xyz, params, 1, e, false, true);
    std::map<double, size_t> order;
    for (size_t i = 0; i < params.size(); ++i)
      order.emplace(params[i], i);
    std::vector<double> result;
    for (auto [t, i] : order)
      for (int j = 0; j < 3; ++j)
        result.push_back(xyz.at(3 * i + j));
    return result;
  };
  const auto src = samples(edge);
  if (src.empty() || src.size() != 3 * size_t(fractions.size()))
    throw std::runtime_error("Missing source seeds");
  int copies = 0;
  for (int candidate : other) {
    auto dst = samples(candidate);
    if (dst.size() != src.size())
      continue;
    bool same = true, reverse = true;
    for (size_t i = 0; i < src.size(); ++i) {
      const auto q = src[i] + shift[i % 3].toDouble();
      same &= std::abs(q - dst[i]) < 1.e-6;
      const auto mirrored = dst.size() - 3 * (i / 3 + 1) + i % 3;
      reverse &= std::abs(q - dst[mirrored]) < 1.e-6;
    }
    if (!same && !reverse)
      continue;
    QJsonArray values;
    if (same)
      values = fractions;
    else
      for (int j = fractions.size() - 1; j >= 0; --j)
        values.append(1. - fractions[j].toDouble());
    relocate(candidate, values, expected);
    ++copies;
  }
  if (!copies)
    throw std::runtime_error("Cannot match translated profile nodes");
  relocate(edge, fractions, expected);
}

// Elevate disconnected CAD regions in one operation so regions of equal
// order retain common midside nodes. Verify what Gmsh actually produced.
inline void elevateRegions(int dim, const QJsonArray &orders) {
  std::vector<double> tags;
  gmsh::parser::getNumber("gmpOrderRegions", tags);
  gmsh::vectorpair regions, all, quadratic;
  gmsh::model::getEntities(regions, dim);
  gmsh::model::getEntities(all);
  if (tags.size() != size_t(orders.size()) || tags.size() != regions.size())
    throw std::runtime_error("Missing mesh order assignment");
  std::map<int, int> requested;
  for (size_t i = 0; i < tags.size(); ++i) {
    const int tag = int(tags[i]), order = orders.at(i).toInt();
    if ((order != 1 && order != 2) || !requested.emplace(tag, order).second)
      throw std::runtime_error("Invalid mesh order assignment");
    if (order == 2)
      quadratic.emplace_back(dim, tag);
  }
  for (auto [d, tag] : regions)
    if (!requested.count(tag))
      throw std::runtime_error("Unknown region in mesh order assignment");
  gmsh::model::setVisibility(all, 0);
  gmsh::model::setVisibility(quadratic, 1, true);
  gmsh::option::setNumber("Mesh.MeshOnlyVisible", 1);
  gmsh::model::mesh::setOrder(2);
  gmsh::option::setNumber("Mesh.MeshOnlyVisible", 0);
  gmsh::model::setVisibility(all, 1);
  for (auto [d, tag] : regions) {
    std::vector<int> types;
    gmsh::model::mesh::getElementTypes(types, d, tag);
    if (types.empty())
      throw std::runtime_error("Empty mesh region");
    for (int type : types) {
      int dimension, degree, count, corners;
      std::string name;
      std::vector<double> coords;
      gmsh::model::mesh::getElementProperties(type, name, dimension, degree,
                                              count, coords, corners);
      if (degree != requested.at(tag))
        throw std::runtime_error("Unexpected element order in mesh region");
    }
  }
}

// Swap the two end polygons AND reflect each ring. Their combined transform
// preserves the signed Jacobian and all lateral node identities. Do this on
// first-order cells so Gmsh can create shared midside and face nodes normally.
inline void reverseStacks(const QJsonArray &indices) {
  std::vector<double> tags;
  gmsh::parser::getNumber("gmpSweepRegions", tags);
  std::set<int> seen;
  for (auto value : indices) {
    const int index = value.toInt(-1);
    if (index < 0 || size_t(index) >= tags.size())
      throw std::runtime_error("Invalid reversed sweep region");
    const int tag = int(tags[index]);
    std::vector<int> types;
    std::vector<std::vector<size_t>> elements, nodes;
    gmsh::model::mesh::getElements(types, elements, nodes, 3, tag);
    if (!seen.insert(tag).second || types.empty())
      throw std::runtime_error("Expected a unique nonempty sweep region");
    for (size_t i = 0; i < types.size(); ++i) {
      const size_t ring = types[i] == 5 ? 4 : types[i] == 6 ? 3 : 0;
      if (!ring || nodes[i].size() != 2 * ring * elements[i].size())
        throw std::runtime_error("Expected a linear swept brick or wedge");
      for (size_t p = 0; p < nodes[i].size(); p += 2 * ring) {
        for (size_t k = 0; k < ring; ++k)
          std::swap(nodes[i][p + k], nodes[i][p + ring + (ring - k) % ring]);
      }
    }
    gmsh::model::mesh::removeElements(3, tag);
    for (size_t i = 0; i < types.size(); ++i)
      gmsh::model::mesh::addElementsByType(tag, types[i], elements[i],
                                           nodes[i]);
  }
}

inline void checkSweepShapes(const QJsonArray &shapes) {
  std::vector<double> tags;
  gmsh::parser::getNumber("gmpSweepRegions", tags);
  gmsh::vectorpair regions;
  gmsh::model::getEntities(regions, 3);
  if (tags.size() != size_t(shapes.size()) || tags.size() != regions.size())
    throw std::runtime_error("Missing sweep region");
  std::set<int> seen;
  for (size_t i = 0; i < tags.size(); ++i) {
    const int tag = int(tags[i]);
    if (!seen.insert(tag).second || !shapes.at(i).isBool())
      throw std::runtime_error("Invalid sweep assignment");
    std::vector<int> types;
    std::vector<std::vector<size_t>> elements, nodes;
    gmsh::model::mesh::getElements(types, elements, nodes, 3, tag);
    size_t bricks = 0, wedges = 0;
    for (size_t j = 0; j < types.size(); ++j) {
      if (types[j] == 5 || types[j] == 12)
        bricks += elements[j].size();
      else if (types[j] == 6 || types[j] == 13)
        wedges += elements[j].size();
      else
        throw std::runtime_error("Unexpected swept element type");
    }
    if (shapes.at(i).toBool() ? bricks <= wedges : (bricks || !wedges))
      throw std::runtime_error("Sweep shape mismatch in volume " +
                               std::to_string(tag));
  }
}

// Run in the same disposable process boundary as the regular Gmsh CLI.
// Keep all GUI state and the destination mesh outside this process.
inline int run(const QString &filename) {
  try {
    QFile file(filename);
    if (!file.open(QIODevice::ReadOnly))
      return 1;
    auto spec = QJsonDocument::fromJson(file.readAll()).object();
    auto options = spec["options"].toObject(), edges = spec["edges"].toObject();
    const int dim = spec["dim"].toInt(), order = spec["order"].toInt();
    const auto orders = spec["regionOrders"].toArray();
    const auto shapes = spec["sweepShapes"].toArray();
    if ((edges.empty() && orders.empty() && shapes.empty()) ||
        (dim != 2 && dim != 3) || (order != 1 && order != 2))
      return 1;
    gmsh::initialize(0, nullptr, false);
    gmsh::open(spec["source"].toString().toStdString());
    for (auto i = options.begin(); i != options.end(); ++i)
      gmsh::option::setNumber(i.key().toStdString(), i.value().toDouble());
    gmsh::option::setNumber("Mesh.Renumber", 0);
    gmsh::option::setNumber("Mesh.ElementOrder", 1);
    gmsh::model::mesh::generate(1);
    std::map<size_t, std::vector<double>> expected;
    const auto translations = spec["translations"].toObject();
    for (auto i = edges.begin(); i != edges.end(); ++i) {
      if (translations.contains(i.key()))
        relocateSweep(i.key().toInt(), i.value().toArray(),
                      translations[i.key()].toArray(), expected);
      else
        relocate(i.key().toInt(), i.value().toArray(), expected);
    }
    gmsh::option::setNumber("Mesh.MeshOnlyEmpty", 1);
    gmsh::model::mesh::generate(dim);
    const auto reverse = spec["reversedStacks"].toArray();
    if (!reverse.isEmpty())
      reverseStacks(reverse);
    if (!orders.empty())
      elevateRegions(dim, orders);
    else if (order == 2)
      gmsh::model::mesh::setOrder(order);
    if (!shapes.empty())
      checkSweepShapes(shapes);
    for (const auto &[tag, p] : expected) {
      std::vector<double> q, t;
      int d, id;
      gmsh::model::mesh::getNode(tag, q, t, d, id);
      if (d != 1 ||
          std::hypot(p[0] - q.at(0), p[1] - q.at(1), p[2] - q.at(2)) > 1.e-7)
        throw std::runtime_error("Lost pinned edge node");
    }
    std::vector<int> types;
    std::vector<std::vector<size_t>> ids, connectivity;
    gmsh::model::mesh::getElements(types, ids, connectivity, dim);
    if (types.empty())
      throw std::runtime_error("Missing elements");
    for (auto &group : ids) {
      std::vector<double> jac;
      gmsh::model::mesh::getElementQualities(group, jac, "minDetJac");
      if (jac.size() != group.size() ||
          std::any_of(jac.begin(), jac.end(),
                      [](double v) { return !(v > 0 && std::isfinite(v)); }))
        throw std::runtime_error("Pinned mesh has inverted elements");
    }
    gmsh::write(spec["output"].toString().toStdString());
    gmsh::finalize();
    return 0;
  } catch (const std::exception &e) {
    qWarning("Pinned edge generation failed: %s", e.what());
  } catch (...) {
    qWarning("Pinned edge generation failed");
  }
  return 1;
}
} // namespace gmp::edge_worker
