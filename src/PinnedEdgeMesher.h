#pragma once
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <gmsh.h>
#include <map>
#include <numeric>
#include <stdexcept>

namespace gmp::edge_worker {
// Integrate CAD speed over each panel. The integral of the local quadratic
// through the two endpoints and midpoint gives both Simpson's rule and an
// inverse for a requested partial length. Refine until the requested positions
// AND total arc length stabilize, not just the endpoints of a curved edge.
inline std::vector<double> parameters(int edge, const QJsonArray &distances,
                                      double begin, double end) {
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
  std::vector<double> previous;
  double lastLength = 0;
  for (int count = 16; count <= 65536; count *= 2) {
    double h = (end - begin) / count;
    std::vector<double> grid(2 * count + 1), derivative;
    for (int j = 0; j < 2 * count; j++)
      grid[j] = begin + h * (j * .5);
    grid.back() = end;
    gmsh::model::getDerivative(1, edge, grid, derivative);
    std::vector<double> speed;
    for (size_t j = 0; j < grid.size(); j++) {
      double v = std::hypot(derivative.at(3 * j), derivative.at(3 * j + 1),
                            derivative.at(3 * j + 2));
      if (!std::isfinite(v))
        throw std::runtime_error("Invalid curve derivative");
      speed.push_back(v);
    }
    std::vector<double> length{0};
    for (int j = 0; j < 2 * count; j += 2)
      length.push_back(length.back() +
                       h * (speed[j] + 4 * speed[j + 1] + speed[j + 2]) / 6);
    double total = length.back();
    if (!(total > 0 && std::isfinite(total)))
      throw std::runtime_error("Invalid curve length");
    std::vector<double> target;
    double error = std::abs(lastLength - total);
    for (double fraction : fractions) {
      double d = total * fraction;
      auto it = std::lower_bound(length.begin() + 1, length.end(), d);
      int k = int(it - length.begin()) - 1;
      double a = speed[2 * k], m = speed[2 * k + 1], b = speed[2 * k + 2];
      double low = 0, high = 1;
      for (int i = 0; i < 48; i++) {
        double t = (low + high) * .5;
        double arc = h * t *
                     (a + t * ((4 * m - 3 * a - b) / 2 +
                               t * (2. / 3) * (a - 2 * m + b)));
        if (arc < d - length[k])
          low = t;
        else
          high = t;
      }
      double u = grid[2 * k] + h * ((low + high) * .5);
      if (!previous.empty())
        error = std::max(error, std::abs(previous[target.size()] - u) *
                                    std::max({a, b, m}));
      if (!(u > begin && u < end && (target.empty() || u > target.back())))
        throw std::runtime_error("Non-monotone curve parameters");
      target.push_back(u);
    }
    if (error <= 1e-11 * total)
      return target;
    previous = std::move(target);
    lastLength = total;
  }
  throw std::runtime_error("Curve arc length did not converge");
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
    if (edges.empty() || (dim != 2 && dim != 3) || (order != 1 && order != 2))
      return 1;
    gmsh::initialize(0, nullptr, false);
    gmsh::open(spec["source"].toString().toStdString());
    for (auto i = options.begin(); i != options.end(); ++i)
      gmsh::option::setNumber(i.key().toStdString(), i.value().toDouble());
    gmsh::option::setNumber("Mesh.Renumber", 0);
    gmsh::option::setNumber("Mesh.ElementOrder", 1);
    gmsh::model::mesh::generate(1);
    std::map<size_t, std::vector<double>> expected;
    for (auto i = edges.begin(); i != edges.end(); ++i)
      relocate(i.key().toInt(), i.value().toArray(), expected);
    gmsh::option::setNumber("Mesh.MeshOnlyEmpty", 1);
    gmsh::model::mesh::generate(dim);
    if (order == 2)
      gmsh::model::mesh::setOrder(order);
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
