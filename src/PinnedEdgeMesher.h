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
// Sample in parameter space, then invert the accumulated chord length.
// Evaluate the final points on the CAD curve itself, not on preview polylines.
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
  std::string type;
  gmsh::model::getType(1, edge, type);
  int samples = type == "Line" ? 1 : 8192;
  std::vector<double> grid(samples + 1), length(samples + 1, 0);
  for (int k = 0; k <= samples; ++k)
    grid[k] = lo.at(0) + (hi.at(0) - lo.at(0)) * k / samples;
  gmsh::model::getValue(1, edge, grid, xyz);
  for (int k = 1; k <= samples; ++k) {
    int i = 3 * k;
    length[k] = length[k - 1] + std::hypot(xyz.at(i) - xyz[i - 3],
                                           xyz.at(i + 1) - xyz[i - 2],
                                           xyz.at(i + 2) - xyz[i - 1]);
  }
  std::vector<double> target;
  for (auto v : distances) {
    double d = v.toDouble() * length.back();
    auto i = std::lower_bound(length.begin(), length.end(), d) - length.begin();
    if (i <= 0 || i > samples || length[i] <= length[i - 1] ||
        d >= length.back())
      throw std::runtime_error("Invalid curve fraction");
    double t = grid[i - 1] + (grid[i] - grid[i - 1]) * (d - length[i - 1]) /
                                 (length[i] - length[i - 1]);
    if (!target.empty() && t <= target.back())
      throw std::runtime_error("Non-monotone curve parameters");
    target.push_back(t);
  }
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
