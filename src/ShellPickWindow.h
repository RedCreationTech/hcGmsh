#pragma once
#include <QPointF>
#include <QSize>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vtkCamera.h>
#include <vtkGenericCell.h>
#include <vtkIdList.h>
#include <vtkMatrix4x4.h>
#include <vtkNew.h>
#include <vtkPolyData.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkStaticCellLocator.h>

namespace gmp {
// A view-space aperture must also hit subpixel features between rays. Clip
// the actual displayed facets, not their projected bounding rectangles.
class ShellPickWindow {
  using Vertex = std::array<double, 4>;
  static constexpr double radius = 4;
  vtkNew<vtkMatrix4x4> matrix, inverse;
  double dx, dy, sx, sy;
  double limits[6];

  // In homogeneous coordinates x,y are logical offsets from the cursor
  // times w. Camera clipping precedes division for perspective views.
  static double side(const Vertex &v, int plane) {
    if (plane == 0)
      return v[2];
    if (plane == 1)
      return v[3] - v[2];
    return radius * v[3] + (plane % 2 ? -1 : 1) * v[(plane - 2) / 2];
  }
  void world(double x, double y, double z, double *out) const {
    double a[] = {(x - dx) / sx, (y - dy) / sy, z, 1.}, b[4];
    inverse->MultiplyPoint(a, b);
    for (int i = 0; i < 3; ++i)
      out[i] = b[i] / b[3];
  }

public:
  struct Hit {
    QPointF offset;
    double z = 1., distance2 = std::numeric_limits<double>::infinity();
    void consider(QPointF p, double depth) {
      double d = QPointF::dotProduct(p, p);
      if (d < distance2 || (d == distance2 && depth < z)) {
        distance2 = d;
        z = depth;
        offset = p;
      }
    }
    // Quantized keys avoid epsilon comparisons in std::sort. Label order
    // stabilizes the list only; it must not break an ambiguous pick.
    auto rank() const {
      return std::make_pair(std::llround(z * 1.e10),
                            std::llround(distance2 * 1.e8));
    }
  };
  ShellPickWindow(vtkRenderer *r, QSize view, QPointF pos) {
    matrix->DeepCopy(
        r->GetActiveCamera()->GetCompositeProjectionTransformMatrix(
            r->GetTiledAspectRatio(), 0., 1.));
    vtkMatrix4x4::Invert(matrix, inverse);
    auto pixels = r->GetRenderWindow()->GetSize();
    const double ux = double(view.width()) / pixels[0],
                 uy = double(view.height()) / pixels[1];
    sx = .5 * r->GetSize()[0] * ux;
    sy = -.5 * r->GetSize()[1] * uy;
    dx = r->GetOrigin()[0] * ux + sx - pos.x();
    dy = (pixels[1] - 1 - r->GetOrigin()[1]) * uy + sy - pos.y();
    for (int j = 0; j < 3; ++j) {
      limits[2 * j] = std::numeric_limits<double>::max();
      limits[2 * j + 1] = -limits[2 * j];
    }
    for (double x : {-radius, radius})
      for (double y : {-radius, radius})
        for (double z : {0., 1.}) {
          double q[3];
          world(x, y, z, q);
          for (int j = 0; j < 3; ++j) {
            limits[2 * j] = std::min(limits[2 * j], q[j]);
            limits[2 * j + 1] = std::max(limits[2 * j + 1], q[j]);
          }
        }
  }
  void collect(vtkStaticCellLocator *locator, vtkIdList *ids) {
    locator->FindCellsWithinBounds(limits, ids);
  }
  // A clipped triangle has at most 3+6 vertices. Split linear quads in
  // two so projected concavities do not introduce a fictitious interior.
  Hit test(vtkPolyData *mesh, vtkIdType cell) const {
    vtkIdType count;
    const vtkIdType *ids;
    mesh->GetCellPoints(cell, count, ids);
    Hit hit;
    if (count < 3 || count > 4)
      return hit;
    Vertex vertices[4];
    for (int i = 0; i < count; i++) {
      double p[] = {0., 0., 0., 1.};
      mesh->GetPoint(ids[i], p);
      auto &v = vertices[i];
      matrix->MultiplyPoint(p, v.data());
      v[0] = v[0] * sx + dx * v[3];
      v[1] = v[1] * sy + dy * v[3];
    }
    for (int i = 2; i < count; i++)
      triangle(vertices[0], vertices[i - 1], vertices[i], hit);
    return hit;
  }
  bool occluded(vtkStaticCellLocator *solid, const Hit &hit) const {
    if (!solid || hit.z <= 1.e-10)
      return false;
    double a[3], b[3], p[3], param[3], t;
    world(hit.offset.x(), hit.offset.y(), 0., a);
    world(hit.offset.x(), hit.offset.y(), hit.z - 1.e-10, b);
    vtkIdType id;
    int sub;
    vtkNew<vtkGenericCell> cell;
    return solid->IntersectWithLine(a, b, 0., t, p, param, sub, id, cell) != 0;
  }

private:
  static void triangle(Vertex a, Vertex b, Vertex c, Hit &hit) {
    Vertex first[10] = {a, b, c}, second[10];
    auto in = first, out = second;
    int n = 3;
    for (int plane = 0; plane < 6; ++plane) {
      int m = 0;
      for (int i = 0, j = n - 1; i < n; j = i++) {
        double u = side(in[j], plane), v = side(in[i], plane);
        if ((u < 0) != (v < 0)) {
          double t = u / (u - v);
          for (int k = 0; k < 4; k++)
            out[m][k] = in[j][k] + t * (in[i][k] - in[j][k]);
          ++m;
        }
        if (v >= 0)
          out[m++] = in[i];
      }
      if (!m)
        return;
      n = m;
      std::swap(in, out);
    }
    QPointF p[10];
    for (int i = 0; i < n; i++) {
      if (in[i][3] <= 0)
        return;
      p[i] = {in[i][0] / in[i][3], in[i][1] / in[i][3]};
      in[i][2] /= in[i][3];
    }
    // Nearest point on the clipped perimeter, or the cursor itself if
    // the projected triangle covers it. NDC depth is linear in screen space.
    for (int i = 0, j = n - 1; i < n; j = i++) {
      auto delta = p[i] - p[j];
      double len = QPointF::dotProduct(delta, delta);
      double t =
          len ? std::clamp(-QPointF::dotProduct(p[j], delta) / len, 0., 1.)
              : 0.;
      hit.consider(p[j] + t * delta, in[j][2] + t * (in[i][2] - in[j][2]));
    }
    auto cross = [](QPointF u, QPointF v) {
      return u.x() * v.y() - u.y() * v.x();
    };
    for (int i = 2; i < n; ++i) {
      double u = cross(p[i - 1], p[i]), v = cross(p[i], p[0]),
             w = cross(p[0], p[i - 1]);
      double area = u + v + w;
      if (std::abs(area) > 1.e-14 && u * area >= 0 && v * area >= 0 &&
          w * area >= 0)
        hit.consider({},
                     (u * in[0][2] + v * in[i - 1][2] + w * in[i][2]) / area);
    }
  }
};
} // namespace gmp
