#pragma once
#include <QtGui>
#include <cmath>
#include <gmsh.h>
#include <stdexcept>

namespace gmp::mesh_ui {
using Point = QVector3D;
struct Edge {
  QList<int> ends;
  QList<Point> points;
  double length = 0;
  Point at(double t) const {
    double d = t * (points.size() - 1);
    int i = std::min(int(d), int(points.size()) - 2);
    return points[i] * (1 - (d - i)) + points[i + 1] * (d - i);
  }
};
struct Path {
  int edge = 0, from = 0, to = 0;
  void flip() { std::swap(from, to); }
};
struct Seed {
  int count = 0;
  double size = 0;
};
struct Settings {
  double size = 0, deviation = .1, minimum = .1;
  bool curvature = false;
  QMap<int, Seed> seeds;
  QMap<int, int> methods; // 0 structured, 1 sweep, 2 free
  QMap<int, Path> paths;
  QMap<int, int> orders;
};
struct Geometry {
  int dim = 0;
  QMap<int, Point> vertices, centers, faceCenters;
  QMap<int, Edge> edges;
  QMap<int, QList<int>> faces, regions;
  QMap<int, QSet<int>> opposite;
  QString key;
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
    QByteArray bytes;
    QDataStream stream(&bytes, QIODevice::WriteOnly);
    stream << identity << dim;
    for (auto [d, r] : top) {
      centers[r] = center(d, r);
      regions[r] = dim == 3 ? children(3, r) : QList<int>{r};
      stream << r << centers[r] << regions[r];
      for (int f : regions[r]) {
        if (faces.contains(f))
          continue;
        faceCenters[f] = center(2, f);
        faces[f] = children(2, f);
        stream << f << faces[f];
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
          int steps = type == "Line" ? 1 : 64;
          for (int i = 0; i <= steps; i++)
            t.push_back(a[0] + (b[0] - a[0]) * i / steps);
          gmsh::model::getValue(1, id, t, x);
          if (x.size() != 3 * t.size())
            throw std::runtime_error("无法读取曲线");
          for (size_t i = 0; i < x.size(); i += 3)
            e.points << Point(x[i], x[i + 1], x[i + 2]);
          for (int v : e.ends) {
            gmsh::model::getValue(0, v, {}, x);
            if (x.size() != 3)
              throw std::runtime_error("无法读取端点");
            vertices[v] = Point(x[0], x[1], x[2]);
          }
          stream << id << e.ends << e.length << e.points;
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
    key = QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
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
  Path pathFor(int r, int id) const {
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
    auto h = local.size > 0 ? local.size : s.size;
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
      if (s.methods.value(r) != 2)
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
      int fixed = 0, source = 0, approx = 1;
      for (int e : group) {
        int n = divisions(e, s);
        approx = std::max(approx, n);
        if (!s.seeds.contains(e))
          continue;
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
      for (int e : group)
        counts[e] = fixed ? fixed : approx;
    }
    return {};
  }
};
} // namespace gmp::mesh_ui
