#pragma once
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_GTransform.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <QStringList>
#include <QVariantMap>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <cmath>

namespace gmp::instance_boundary {
struct Measure {
  gp_Pnt center;
  double mass = 0;
};

inline Measure measure(const TopoDS_Shape &s, int dim) {
  if (!dim)
    return {BRep_Tool::Pnt(TopoDS::Vertex(s)), 0};
  GProp_GProps props;
  if (dim == 1)
    BRepGProp::LinearProperties(s, props);
  else
    BRepGProp::SurfaceProperties(s, props);
  return {props.CentreOfMass(), props.Mass()};
}

// Free faces already have region names. Visit the faces of solids only,
// but include edges and vertices shared by shells or adjacent solids once.
inline void map(const TopoDS_Shape &s, int dim,
                TopTools_IndexedMapOfShape &shapes) {
  if (dim == 2) {
    for (TopExp_Explorer it(s, TopAbs_SOLID); it.More(); it.Next())
      TopExp::MapShapes(it.Current(), TopAbs_FACE, shapes);
  } else
    TopExp::MapShapes(s, dim ? TopAbs_EDGE : TopAbs_VERTEX, shapes);
}

// Store the signature in the instance's own coordinates. Do not persist
// traversal indexes or Gmsh tags, which are session-specific.
inline QString key(const TopoDS_Shape &s, int dim) {
  auto m = measure(s, dim);
  Bnd_Box box;
  BRepBndLib::AddOptimal(s, box, false, false);
  auto a = box.CornerMin(), b = box.CornerMax();
  QStringList values{"@boundary", QString::number(dim)};
  for (double x : {m.center.X(), m.center.Y(), m.center.Z(), m.mass, a.X(),
                   a.Y(), a.Z(), b.X(), b.Y(), b.Z()})
    values << QString::number(std::abs(x) < 1.e-8 ? 0 : x, 'g', 11);
  return values.join(':');
}

// Same sequence as the Gmsh assembly placement. Apply to geometry (not
// just its centroid) since anisotropic scale changes a curved face's area.
inline TopoDS_Shape place(const TopoDS_Shape &s, const QVariantMap &d) {
  const double rad = std::acos(-1.) / 180.;
  const double x = d.value("rotate_x").toDouble() * rad,
               y = d.value("rotate_y").toDouble() * rad,
               z = d.value("rotate_z").toDouble() * rad;
  const double sx = std::sin(x), cx = std::cos(x), sy = std::sin(y),
               cy = std::cos(y), sz = std::sin(z), cz = std::cos(z);
  gp_Mat r(cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx, sz * cy,
           sz * sy * sx + cz * cx, sz * sy * cx - cz * sx, -sy, cy * sx,
           cy * cx);
  gp_Mat scale;
  scale.SetDiagonal(d.value("scale_x", 1.).toDouble() *
                        (d.value("mirror_x").toBool() ? -1. : 1.),
                    d.value("scale_y", 1.).toDouble(),
                    d.value("scale_z", 1.).toDouble());
  const gp_Mat linear = r * scale;
  const gp_XYZ offset(d.value("translate_x").toDouble(),
                      d.value("translate_y").toDouble(),
                      d.value("translate_z").toDouble());
  // A general affine transformation converts cylinders and circular trims
  // into splines even for the identity. Their numerical area and centroid
  // can then disagree with the analytic faces in the Gmsh assembly.
  if (std::abs(scale(1, 1)) == scale(2, 2) && scale(2, 2) == scale(3, 3)) {
    gp_Trsf similarity;
    similarity.SetValues(linear(1, 1), linear(1, 2), linear(1, 3), offset.X(),
                         linear(2, 1), linear(2, 2), linear(2, 3), offset.Y(),
                         linear(3, 1), linear(3, 2), linear(3, 3), offset.Z());
    return BRepBuilderAPI_Transform(s, similarity, true).Shape();
  }
  gp_GTrsf transform(linear, offset);
  return BRepBuilderAPI_GTransform(s, transform, true).Shape();
}

// Keep nested references in the source part frame. The path is the ordered
// chain of instance IDs plus the part ID, independent of labels and poses.
inline QString reference(const TopoDS_Shape &s, int dim, const QString &path) {
  auto ref = key(s, dim);
  return path.isEmpty() ? ref : ref + "@component:" + path;
}
// The side refers to the oriented source face, before assembly transforms.
// Do not silently reuse an exterior face after it becomes an interface or
// a shell. In particular, the first owner supplies the interface normal.
inline QString
sidedReference(const TopTools_IndexedDataMapOfShapeListOfShape &faces, int i,
               const QString &path) {
  const auto &face = faces.FindKey(i);
  const auto &owners = faces(i);
  if (owners.Extent() == 1)
    return reference(face, 2, path);
  QString suffix;
  if (owners.IsEmpty())
    suffix = "@shell:";
  else {
    GProp_GProps props;
    BRepGProp::VolumeProperties(owners.First(), props);
    const auto c = props.CentreOfMass();
    suffix = "@inner:";
    for (double v : {c.X(), c.Y(), c.Z(), props.Mass()})
      suffix += QString::number(std::abs(v) < 1.e-8 ? 0 : v, 'g', 11) + ":";
  }
  suffix += face.Orientation() == TopAbs_REVERSED ? "R" : "F";
  return key(face, 2) + suffix +
         (path.isEmpty() ? QString() : "@component:" + path);
}
inline QString component(const QString &ref) {
  return ref.section("@component:", 1);
}
inline TopoDS_Shape inModel(TopoDS_Shape shape, const QVariantMap &leaf) {
  shape = place(shape, leaf);
  for (const auto &pose : leaf.value("parent_poses").toList())
    shape = place(shape, pose.toMap());
  return shape;
}
} // namespace gmp::instance_boundary
