#include "HexJacobian.h"
#include <iostream>

namespace {
struct Hex {
  double p[8][3] = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0},
                    {0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}};
};
void check(bool ok, const char *what) {
  if (!ok)
    throw std::runtime_error(what);
}
void run() {
  using namespace gmp::mesh_ui;
  std::vector<Hex> cells(4);
  for (auto &x : cells[0].p[0])
    x = .1;
  // All eight corner determinants are positive. Across the interior,
  // det on the unit cube is (1-3z)(1-1.5z), negative at z = 0.5.
  for (int i = 4; i < 8; ++i) {
    cells[1].p[i][0] *= -2;
    cells[1].p[i][1] *= -.5;
    cells[2].p[i][2] = -1;
    cells[3].p[i][2] = 0;
  }
  check(std::abs(hexCornerMinimum(cells[0].p).value() - .0875) < 1e-14,
        "known minimum");
  for (int i = 1; i < 4; ++i)
    check(!hexCornerMinimum(cells[i].p), "unsafe shortcut");
  Hex offset = cells[0];
  for (auto &point : offset.p)
    point[0] += 1e12;
  check(!hexCornerMinimum(offset.p), "large translation");
  unsigned state = 1883;
  for (int i = 0; i < 4096; ++i) {
    Hex cell;
    for (auto &point : cell.p)
      for (double &x : point) {
        state = 1664525u * state + 1013904223u;
        x += (int(state >> 16) - 32768) * (i % 2 ? .6 : .03) / 32768.;
      }
    cells.push_back(cell);
  }
  gmsh::model::add("hex");
  const int entity = gmsh::model::addDiscreteEntity(3);
  std::vector<std::size_t> nodes, tags;
  std::vector<double> xyz;
  for (const auto &cell : cells) {
    tags.push_back(27 + 3 * tags.size());
    for (const auto &point : cell.p) {
      nodes.push_back(nodes.size() + 1);
      xyz.insert(xyz.end(), point, point + 3);
    }
  }
  gmsh::model::mesh::addNodes(3, entity, nodes, xyz);
  gmsh::model::mesh::addElementsByType(entity, 5, tags, nodes);
  auto read = [&](std::size_t tag, double (&p)[8][3]) {
    const auto &cell = cells.at((tag - 27) / 3);
    for (int i = 0; i < 8; ++i)
      std::copy_n(cell.p[i], 3, p[i]);
    return true;
  };
  std::vector<double> reference, actual;
  gmsh::model::mesh::getElementQualities(tags, reference, "minDetJac");
  check(reference.size() == tags.size() && reference[1] < 0 &&
            reference[2] < 0 && reference[3] == 0,
        "invalid reference");
  const auto count = hexMinDetJac(tags, read, actual);
  check(count > 1900 && count < cells.size() - 3, "exercise both paths");
  double error = 0;
  for (std::size_t i = 0; i < tags.size(); ++i) {
    check(std::isfinite(actual[i]) && std::isfinite(reference[i]) &&
              (actual[i] > 0) == (reference[i] > 0),
          "validity changed");
    error = std::max(error, std::abs(reference[i] - actual[i]));
  }
  std::cout << "E04AE HEX8 Gmsh reference " << tags.size() << " certified "
            << count << " adaptive " << tags.size() - count << " max_abs "
            << error << " interior " << actual[1] << std::endl;
  check(error < 1e-10, "minDetJac mismatch");
  check(hexMinDetJac({tags[0]}, read, actual) == 1 && actual.size() == 1,
        "all analytic");
  std::cout << "E04AE PASS hidden inversion, reversed, flat, translated, "
               "randomized HEX8"
            << std::endl;
}
} // namespace
int main() {
  gmsh::initialize();
  try {
    run();
  } catch (const std::exception &e) {
    std::cerr << e.what() << std::endl;
    gmsh::finalize();
    return 1;
  }
  gmsh::finalize();
}
