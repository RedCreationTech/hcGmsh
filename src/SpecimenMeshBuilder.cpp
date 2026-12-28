#include "gmp/SpecimenMeshBuilder.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextStream>

#include <algorithm>
#include <cmath>

#include "gmp/MooseSnapshot.h"

namespace gmp {

namespace {

constexpr double kPi = 3.14159265358979323846;

double param_double(const QVariantMap& map, const QString& key,
                    double fallback) {
  if (!map.contains(key)) {
    return fallback;
  }
  bool ok = false;
  const double v = map.value(key).toDouble(&ok);
  return (ok && std::isfinite(v)) ? v : fallback;
}

bool param_bool(const QVariantMap& map, const QString& key, bool fallback) {
  if (!map.contains(key)) {
    return fallback;
  }
  const QVariant v = map.value(key);
  if (v.metaType().id() == QMetaType::Bool) {
    return v.toBool();
  }
  const QString s = v.toString().trimmed().toLower();
  if (s == "true" || s == "1" || s == "yes") {
    return true;
  }
  if (s == "false" || s == "0" || s == "no") {
    return false;
  }
  return fallback;
}

QString param_string(const QVariantMap& map, const QString& key,
                     const QString& fallback) {
  const QString v = map.value(key).toString().trimmed();
  return v.isEmpty() ? fallback : v;
}

QString num(double v) { return QString::number(v, 'g', 12); }

int msh2_elem_dim(int type) {
  switch (type) {
    case 15:
      return 0;  // point
    case 1:
    case 8:
      return 1;  // line
    case 2:
    case 3:
    case 9:
    case 10:
    case 16:
      return 2;  // tri/quad
    case 4:
    case 5:
    case 6:
    case 7:
    case 11:
    case 12:
    case 13:
    case 14:
    case 17:
    case 18:
    case 19:
      return 3;  // tet/hex/prism/pyramid
    default:
      return -1;
  }
}

QString msh2_elem_type_name(int type) {
  switch (type) {
    case 1:
      return QStringLiteral("EDGE2");
    case 2:
      return QStringLiteral("TRI3");
    case 3:
      return QStringLiteral("QUAD4");
    case 4:
      return QStringLiteral("TET4");
    case 5:
      return QStringLiteral("HEX8");
    case 6:
      return QStringLiteral("PRISM6");
    case 8:
      return QStringLiteral("EDGE3");
    case 9:
      return QStringLiteral("TRI6");
    case 10:
      return QStringLiteral("QUAD9");
    case 11:
      return QStringLiteral("TET10");
    case 12:
      return QStringLiteral("HEX27");
    case 15:
      return QStringLiteral("POINT");
    case 16:
      return QStringLiteral("QUAD8");
    case 17:
      return QStringLiteral("HEX20");
    default:
      return QStringLiteral("ELEM_%1").arg(type);
  }
}

QString generate_dogbone_geo(const QVariantMap& geom, int dim,
                             double mesh_size, double refined_size,
                             bool is_tmf, SpecimenMeshOutcome* meta,
                             QString* error) {
  const QString shape =
      param_string(geom, "geometry_mode", is_tmf ? "flat" : "flat").toLower();
  const bool round_bar = (shape == "round" && dim == 3);
  const double Lg = param_double(geom, "gauge_length", 0.050);
  const double Wg = round_bar ? param_double(geom, "gauge_diameter", 0.010)
                              : param_double(geom, "gauge_width", 0.0125);
  const double Wt = round_bar
                        ? param_double(geom, "grip_diameter", Wg * 1.6)
                        : param_double(geom, "grip_width", 0.020);
  const double T = round_bar ? Wg : param_double(geom, "thickness", 0.004);
  const double L_grip = param_double(geom, "grip_length", 0.030);
  const double R_req = param_double(geom, "fillet_radius", 0.012);

  if (Lg <= 0.0 || Wg <= 0.0 || Wt <= Wg || T <= 0.0 || L_grip <= 0.0) {
    if (error) {
      *error = QStringLiteral(
          "Invalid dogbone geometry: require gauge_length>0, grip_width>gauge_width>0, thickness>0, grip_length>0.");
    }
    return QString();
  }

  const double hg = 0.5 * Wg;
  const double ht = 0.5 * Wt;
  const double dx = ht - hg;
  const double R = std::max(R_req, dx * 1.15);
  const double dy_arc = std::sqrt(std::max(1e-12, R * R - (R - dx) * (R - dx)));
  const double y0 = 0.0;
  const double y1 = L_grip;
  const double y2 = y1 + dy_arc;
  const double y3 = y2 + Lg;
  const double y4 = y3 + dy_arc;
  const double y5 = y4 + L_grip;

  const double lc = mesh_size > 0.0 ? mesh_size : std::max(Wg * 0.35, 0.0025);
  const double lc_gauge =
      refined_size > 0.0 ? refined_size : std::max(lc * 0.55, 0.0012);
  const double eps = std::min(1e-4, lc * 0.05);

  if (meta) {
    meta->mesh_dim = dim;
    meta->loading_axis = (dim == 3) ? QStringLiteral("z") : QStringLiteral("y");
    meta->gauge_length = Lg;
    meta->total_length = y5;
    meta->specimen_width = Wg;
    meta->specimen_thickness = T;
    meta->cross_section_area = round_bar ? (0.25 * kPi * Wg * Wg) : (Wg * T);
    if (dim == 3) {
      // 3D 试样轴向旋转到 Z-up（匹配 VTK 视口 Z-up 习惯）。
      meta->ext_point_bottom = {0.0, 0.0, y2};
      meta->ext_point_top = {0.0, 0.0, y3};
      meta->dic_line_start = {0.0, 0.0, y1};
      meta->dic_line_end = {0.0, 0.0, y4};
    } else {
      meta->ext_point_bottom = {0.0, y2, 0.0};
      meta->ext_point_top = {0.0, y3, 0.0};
      meta->dic_line_start = {0.0, y1, 0.0};
      meta->dic_line_end = {0.0, y4, 0.0};
    }
    meta->resolved_geometry = {
        {"geometry_mode", round_bar ? "round" : "flat"},
        {"gauge_length", Lg},
        {"gauge_width", Wg},
        {"grip_width", Wt},
        {"thickness", T},
        {"grip_length", L_grip},
        {"fillet_radius", R},
        {"total_length", y5},
        {"mesh_size", lc},
        {"refined_mesh_size", lc_gauge},
    };
    if (round_bar) {
      meta->resolved_geometry.insert("gauge_diameter", Wg);
      meta->resolved_geometry.insert("grip_diameter", Wt);
    }
  }

  QString geo;
  QTextStream out(&geo);
  out << "SetFactory(\"OpenCASCADE\");\n";
  out << "General.Terminal = 1;\n";
  out << "Mesh.MshFileVersion = 2.2;\n";
  out << "lc = " << num(lc) << ";\n";
  out << "lc_g = " << num(lc_gauge) << ";\n";

  if (round_bar) {
    // 右半截面 (x >= 0, z = axial) 绕 Z 轴分两半旋转 360° 构造 3D 圆棒试样。
    out << "Point(1) = {0, 0, " << num(y0) << ", lc};\n";
    out << "Point(2) = {" << num(ht) << ", 0, " << num(y0) << ", lc};\n";
    out << "Point(3) = {" << num(ht) << ", 0, " << num(y1) << ", lc};\n";
    out << "Point(4) = {" << num(hg) << ", 0, " << num(y2) << ", lc_g};\n";
    out << "Point(5) = {" << num(hg) << ", 0, " << num(y3) << ", lc_g};\n";
    out << "Point(6) = {" << num(ht) << ", 0, " << num(y4) << ", lc};\n";
    out << "Point(7) = {" << num(ht) << ", 0, " << num(y5) << ", lc};\n";
    out << "Point(8) = {0, 0, " << num(y5) << ", lc};\n";
    out << "Point(9) = {" << num(hg + R) << ", 0, " << num(y2) << ", lc};\n";
    out << "Point(10) = {" << num(hg + R) << ", 0, " << num(y3) << ", lc};\n";

    out << "Line(1) = {1, 2};\n";
    out << "Line(2) = {2, 3};\n";
    out << "Circle(3) = {3, 9, 4};\n";
    out << "Line(4) = {4, 5};\n";
    out << "Circle(5) = {5, 10, 6};\n";
    out << "Line(6) = {6, 7};\n";
    out << "Line(7) = {7, 8};\n";
    out << "Line(8) = {8, 1};\n";
    out << "Curve Loop(1) = {1, 2, 3, 4, 5, 6, 7, 8};\n";
    out << "Plane Surface(1) = {1};\n";
    out << "v1[] = Extrude {{0, 0, 1}, {0, 0, 0}, Pi} { Surface{1}; };\n";
    out << "v2[] = Extrude {{0, 0, 1}, {0, 0, 0}, -Pi} { Surface{1}; };\n";
    out << "BooleanUnion{ Volume{v1[1]}; Delete; }{ Volume{v2[1]}; Delete; }\n";
    out << "Coherence;\n";

    out << "Field[1] = Box;\n";
    out << "Field[1].VIn = lc_g;\n";
    out << "Field[1].VOut = lc;\n";
    out << "Field[1].XMin = " << num(-ht - eps) << ";\n";
    out << "Field[1].XMax = " << num(ht + eps) << ";\n";
    out << "Field[1].YMin = " << num(-ht - eps) << ";\n";
    out << "Field[1].YMax = " << num(ht + eps) << ";\n";
    out << "Field[1].ZMin = " << num(y2 - 0.3 * dy_arc) << ";\n";
    out << "Field[1].ZMax = " << num(y3 + 0.3 * dy_arc) << ";\n";
    out << "Field[1].Thickness = " << num(dy_arc) << ";\n";
    out << "Background Field = 1;\n";

    out << "vols[] = Volume{:};\n";
    out << "Physical Volume(\"specimen\") = {vols[]};\n";
    out << "s_bot[] = Surface In BoundingBox {" << num(-ht - eps) << ", "
        << num(-ht - eps) << ", " << num(y0 - eps) << ", " << num(ht + eps)
        << ", " << num(ht + eps) << ", " << num(y0 + eps) << "};\n";
    out << "s_top[] = Surface In BoundingBox {" << num(-ht - eps) << ", "
        << num(-ht - eps) << ", " << num(y5 - eps) << ", " << num(ht + eps)
        << ", " << num(ht + eps) << ", " << num(y5 + eps) << "};\n";
    out << "Physical Surface(\"grip_bottom\") = {s_bot[]};\n";
    out << "Physical Surface(\"grip_top\") = {s_top[]};\n";
    if (is_tmf) {
      out << "s_furn[] = Surface In BoundingBox {" << num(-hg - eps) << ", "
          << num(-hg - eps) << ", " << num(y2 - eps) << ", " << num(hg + eps)
          << ", " << num(hg + eps) << ", " << num(y3 + eps) << "};\n";
      out << "Physical Surface(\"furnace_surface\") = {s_furn[]};\n";
    }
    return geo;
  }

  // 板状狗骨试样（2D 在 XY 平面；3D 在 XZ 平面构造后沿 Y 拉伸 [-T/2, T/2]，保持 Z-up）。
  if (dim == 3) {
    const double hy = 0.5 * T;
    out << "Point(1) = {" << num(-ht) << ", " << num(-hy) << ", " << num(y0) << ", lc};\n";
    out << "Point(2) = {" << num(ht) << ", " << num(-hy) << ", " << num(y0) << ", lc};\n";
    out << "Point(3) = {" << num(ht) << ", " << num(-hy) << ", " << num(y1) << ", lc};\n";
    out << "Point(4) = {" << num(hg) << ", " << num(-hy) << ", " << num(y2) << ", lc_g};\n";
    out << "Point(5) = {" << num(hg) << ", " << num(-hy) << ", " << num(y3) << ", lc_g};\n";
    out << "Point(6) = {" << num(ht) << ", " << num(-hy) << ", " << num(y4) << ", lc};\n";
    out << "Point(7) = {" << num(ht) << ", " << num(-hy) << ", " << num(y5) << ", lc};\n";
    out << "Point(8) = {" << num(-ht) << ", " << num(-hy) << ", " << num(y5) << ", lc};\n";
    out << "Point(9) = {" << num(-ht) << ", " << num(-hy) << ", " << num(y4) << ", lc};\n";
    out << "Point(10) = {" << num(-hg) << ", " << num(-hy) << ", " << num(y3) << ", lc_g};\n";
    out << "Point(11) = {" << num(-hg) << ", " << num(-hy) << ", " << num(y2) << ", lc_g};\n";
    out << "Point(12) = {" << num(-ht) << ", " << num(-hy) << ", " << num(y1) << ", lc};\n";
    // 四个切线圆弧圆心
    out << "Point(13) = {" << num(hg + R) << ", " << num(-hy) << ", " << num(y2) << ", lc};\n";
    out << "Point(14) = {" << num(hg + R) << ", " << num(-hy) << ", " << num(y3) << ", lc};\n";
    out << "Point(15) = {" << num(-hg - R) << ", " << num(-hy) << ", " << num(y3) << ", lc};\n";
    out << "Point(16) = {" << num(-hg - R) << ", " << num(-hy) << ", " << num(y2) << ", lc};\n";

    out << "Line(1) = {1, 2};\n";
    out << "Line(2) = {2, 3};\n";
    out << "Circle(3) = {3, 13, 4};\n";
    out << "Line(4) = {4, 5};\n";
    out << "Circle(5) = {5, 14, 6};\n";
    out << "Line(6) = {6, 7};\n";
    out << "Line(7) = {7, 8};\n";
    out << "Line(8) = {8, 9};\n";
    out << "Circle(9) = {9, 15, 10};\n";
    out << "Line(10) = {10, 11};\n";
    out << "Circle(11) = {11, 16, 12};\n";
    out << "Line(12) = {12, 1};\n";
    out << "Curve Loop(1) = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};\n";
    out << "Plane Surface(1) = {1};\n";
    out << "ext[] = Extrude {0, " << num(T) << ", 0} { Surface{1}; };\n";

    out << "Field[1] = Box;\n";
    out << "Field[1].VIn = lc_g;\n";
    out << "Field[1].VOut = lc;\n";
    out << "Field[1].XMin = " << num(-ht - eps) << ";\n";
    out << "Field[1].XMax = " << num(ht + eps) << ";\n";
    out << "Field[1].YMin = " << num(-hy - eps) << ";\n";
    out << "Field[1].YMax = " << num(hy + eps) << ";\n";
    out << "Field[1].ZMin = " << num(y2 - 0.3 * dy_arc) << ";\n";
    out << "Field[1].ZMax = " << num(y3 + 0.3 * dy_arc) << ";\n";
    out << "Field[1].Thickness = " << num(dy_arc) << ";\n";
    out << "Background Field = 1;\n";

    out << "vols[] = Volume{:};\n";
    out << "Physical Volume(\"specimen\") = {vols[]};\n";
    out << "s_bot[] = Surface In BoundingBox {" << num(-ht - eps) << ", "
        << num(-hy - eps) << ", " << num(y0 - eps) << ", " << num(ht + eps)
        << ", " << num(hy + eps) << ", " << num(y0 + eps) << "};\n";
    out << "s_top[] = Surface In BoundingBox {" << num(-ht - eps) << ", "
        << num(-hy - eps) << ", " << num(y5 - eps) << ", " << num(ht + eps)
        << ", " << num(hy + eps) << ", " << num(y5 + eps) << "};\n";
    out << "Physical Surface(\"grip_bottom\") = {s_bot[]};\n";
    out << "Physical Surface(\"grip_top\") = {s_top[]};\n";
    if (is_tmf) {
      out << "s_furn_l[] = Surface In BoundingBox {" << num(-hg - eps) << ", "
          << num(-hy - eps) << ", " << num(y2 - eps) << ", " << num(-hg + eps)
          << ", " << num(hy + eps) << ", " << num(y3 + eps) << "};\n";
      out << "s_furn_r[] = Surface In BoundingBox {" << num(hg - eps) << ", "
          << num(-hy - eps) << ", " << num(y2 - eps) << ", " << num(hg + eps)
          << ", " << num(hy + eps) << ", " << num(y3 + eps) << "};\n";
      out << "Physical Surface(\"furnace_surface\") = {s_furn_l[], s_furn_r[]};\n";
    }
  } else {
    // 2D 平面应力/平面应变狗骨试样（XY 平面，Y 为拉伸轴）。
    out << "Point(1) = {" << num(-ht) << ", " << num(y0) << ", 0, lc};\n";
    out << "Point(2) = {" << num(ht) << ", " << num(y0) << ", 0, lc};\n";
    out << "Point(3) = {" << num(ht) << ", " << num(y1) << ", 0, lc};\n";
    out << "Point(4) = {" << num(hg) << ", " << num(y2) << ", 0, lc_g};\n";
    out << "Point(5) = {" << num(hg) << ", " << num(y3) << ", 0, lc_g};\n";
    out << "Point(6) = {" << num(ht) << ", " << num(y4) << ", 0, lc};\n";
    out << "Point(7) = {" << num(ht) << ", " << num(y5) << ", 0, lc};\n";
    out << "Point(8) = {" << num(-ht) << ", " << num(y5) << ", 0, lc};\n";
    out << "Point(9) = {" << num(-ht) << ", " << num(y4) << ", 0, lc};\n";
    out << "Point(10) = {" << num(-hg) << ", " << num(y3) << ", 0, lc_g};\n";
    out << "Point(11) = {" << num(-hg) << ", " << num(y2) << ", 0, lc_g};\n";
    out << "Point(12) = {" << num(-ht) << ", " << num(y1) << ", 0, lc};\n";
    out << "Point(13) = {" << num(hg + R) << ", " << num(y2) << ", 0, lc};\n";
    out << "Point(14) = {" << num(hg + R) << ", " << num(y3) << ", 0, lc};\n";
    out << "Point(15) = {" << num(-hg - R) << ", " << num(y3) << ", 0, lc};\n";
    out << "Point(16) = {" << num(-hg - R) << ", " << num(y2) << ", 0, lc};\n";

    out << "Line(1) = {1, 2};\n";
    out << "Line(2) = {2, 3};\n";
    out << "Circle(3) = {3, 13, 4};\n";
    out << "Line(4) = {4, 5};\n";
    out << "Circle(5) = {5, 14, 6};\n";
    out << "Line(6) = {6, 7};\n";
    out << "Line(7) = {7, 8};\n";
    out << "Line(8) = {8, 9};\n";
    out << "Circle(9) = {9, 15, 10};\n";
    out << "Line(10) = {10, 11};\n";
    out << "Circle(11) = {11, 16, 12};\n";
    out << "Line(12) = {12, 1};\n";
    out << "Curve Loop(1) = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};\n";
    out << "Plane Surface(1) = {1};\n";
    out << "Physical Surface(\"specimen\") = {1};\n";
    out << "Physical Curve(\"grip_bottom\") = {1};\n";
    out << "Physical Curve(\"grip_top\") = {7};\n";
    if (is_tmf) {
      out << "Physical Curve(\"furnace_surface\") = {4, 10};\n";
    }
  }
  return geo;
}

QString generate_ct_fracture_geo(const QVariantMap& geom, int dim,
                                 double mesh_size, double refined_size,
                                 SpecimenMeshOutcome* meta, QString* error) {
  const double W = param_double(geom, "width_W", 0.050);
  const double B = param_double(geom, "thickness_B", 0.025);
  const double a = param_double(geom, "crack_length_a", 0.5 * W);
  const double d_pin = param_double(geom, "pin_diameter", 0.25 * W);
  const double notch_h = param_double(geom, "notch_height", 0.06 * W);

  if (W <= 0.0 || B <= 0.0 || a <= 0.15 * W || a >= 0.85 * W ||
      d_pin <= 0.0 || d_pin >= 0.45 * W) {
    if (error) {
      *error = QStringLiteral(
          "Invalid CT specimen geometry: require W>0, B>0, 0.15*W < a < 0.85*W, 0 < pin_diameter < 0.45*W.");
    }
    return QString();
  }

  const double x_left = -0.25 * W;
  const double x_right = W;
  const double y_half = 0.60 * W;
  const double y_pin = 0.275 * W;
  const double r_pin = 0.5 * d_pin;
  const double lc = mesh_size > 0.0 ? mesh_size : W * 0.08;
  const double lc_tip = refined_size > 0.0 ? refined_size : W * 0.018;
  const double eps = std::min(1e-4, lc_tip * 0.25);

  if (meta) {
    meta->mesh_dim = dim;
    meta->loading_axis = QStringLiteral("y");  // CT 销孔始终沿 Y 向张开加载
    meta->specimen_width = W;
    meta->specimen_thickness = B;
    meta->crack_length = a;
    meta->gauge_length = 2.0 * y_pin;
    meta->total_length = 2.0 * y_half;
    meta->cross_section_area = (W - a) * B;  // 韧带面积
    meta->crack_tip = {a, 0.0, dim == 3 ? 0.5 * B : 0.0};
    // ASTM E399 裂口张开位移（CMOD）夹式引伸计测点：落在实心裂口上下缘而非空心销孔圆心
    meta->ext_point_bottom = {-0.18 * W, -0.10 * W, dim == 3 ? 0.5 * B : 0.0};
    meta->ext_point_top = {-0.18 * W, 0.10 * W, dim == 3 ? 0.5 * B : 0.0};
    // 裂尖前方实心韧带采样线（严格避开边界数值容差）
    meta->dic_line_start = {a + 0.02 * W, 0.0, dim == 3 ? 0.5 * B : 0.0};
    meta->dic_line_end = {W - 0.02 * W, 0.0, dim == 3 ? 0.5 * B : 0.0};
    meta->resolved_geometry = {
        {"width_W", W},
        {"thickness_B", B},
        {"crack_length_a", a},
        {"a_over_W", a / W},
        {"pin_diameter", d_pin},
        {"notch_height", notch_h},
        {"mesh_size", lc},
        {"refined_mesh_size", lc_tip},
    };
  }

  QString geo;
  QTextStream out(&geo);
  out << "SetFactory(\"OpenCASCADE\");\n";
  out << "General.Terminal = 1;\n";
  out << "Mesh.MshFileVersion = 2.2;\n";
  out << "lc = " << num(lc) << ";\n";
  out << "lc_tip = " << num(lc_tip) << ";\n";

  // 2D 外轮廓 + 缺口多边形（左缘开口收尖到裂纹尖端 (a, 0)）
  out << "Rectangle(1) = {" << num(x_left) << ", " << num(-y_half) << ", 0, "
      << num(x_right - x_left) << ", " << num(2.0 * y_half) << "};\n";
  out << "Disk(2) = {0, " << num(y_pin) << ", 0, " << num(r_pin) << "};\n";
  out << "Disk(3) = {0, " << num(-y_pin) << ", 0, " << num(r_pin) << "};\n";
  out << "Point(100) = {" << num(x_left - eps) << ", " << num(0.5 * notch_h) << ", 0};\n";
  out << "Point(101) = {" << num(a) << ", 0, 0};\n";
  out << "Point(102) = {" << num(x_left - eps) << ", " << num(-0.5 * notch_h) << ", 0};\n";
  out << "Line(100) = {100, 101};\n";
  out << "Line(101) = {101, 102};\n";
  out << "Line(102) = {102, 100};\n";
  out << "Curve Loop(100) = {100, 101, 102};\n";
  out << "Plane Surface(4) = {100};\n";
  out << "res[] = BooleanDifference{ Surface{1}; Delete; }{ Surface{2, 3, 4}; Delete; };\n";

  if (dim == 3) {
    out << "ext[] = Extrude {0, 0, " << num(B) << "} { Surface{res[]}; };\n";
    out << "c_tip[] = Curve In BoundingBox {" << num(a - eps) << ", "
        << num(-eps) << ", " << num(-eps) << ", " << num(a + eps) << ", "
        << num(eps) << ", " << num(B + eps) << "};\n";
    out << "Field[1] = Distance;\n";
    out << "Field[1].CurvesList = {c_tip[]};\n";
    out << "Field[1].Sampling = 30;\n";
    out << "Field[2] = Threshold;\n";
    out << "Field[2].InField = 1;\n";
    out << "Field[2].SizeMin = lc_tip;\n";
    out << "Field[2].SizeMax = lc;\n";
    out << "Field[2].DistMin = " << num(0.04 * W) << ";\n";
    out << "Field[2].DistMax = " << num(0.28 * W) << ";\n";
    out << "Background Field = 2;\n";

    out << "Physical Volume(\"specimen\") = {Volume{:}};\n";
    out << "s_ptop[] = Surface In BoundingBox {" << num(-r_pin - eps) << ", "
        << num(y_pin - r_pin - eps) << ", " << num(-eps) << ", "
        << num(r_pin + eps) << ", " << num(y_pin + r_pin + eps) << ", "
        << num(B + eps) << "};\n";
    out << "s_pbot[] = Surface In BoundingBox {" << num(-r_pin - eps) << ", "
        << num(-y_pin - r_pin - eps) << ", " << num(-eps) << ", "
        << num(r_pin + eps) << ", " << num(-y_pin + r_pin + eps) << ", "
        << num(B + eps) << "};\n";
    out << "s_back[] = Surface In BoundingBox {" << num(x_right - eps) << ", "
        << num(-y_half - eps) << ", " << num(-eps) << ", "
        << num(x_right + eps) << ", " << num(y_half + eps) << ", "
        << num(B + eps) << "};\n";
    out << "Physical Surface(\"pin_top\") = {s_ptop[]};\n";
    out << "Physical Surface(\"pin_bottom\") = {s_pbot[]};\n";
    out << "Physical Surface(\"back_face\") = {s_back[]};\n";
    out << "Physical Curve(\"crack_front\") = {c_tip[]};\n";
  } else {
    out << "p_tip[] = Point In BoundingBox {" << num(a - eps) << ", "
        << num(-eps) << ", -1e-4, " << num(a + eps) << ", " << num(eps)
        << ", 1e-4};\n";
    out << "Field[1] = Distance;\n";
    out << "Field[1].PointsList = {p_tip[]};\n";
    out << "Field[2] = Threshold;\n";
    out << "Field[2].InField = 1;\n";
    out << "Field[2].SizeMin = lc_tip;\n";
    out << "Field[2].SizeMax = lc;\n";
    out << "Field[2].DistMin = " << num(0.04 * W) << ";\n";
    out << "Field[2].DistMax = " << num(0.28 * W) << ";\n";
    out << "Background Field = 2;\n";

    out << "Physical Surface(\"specimen\") = {res[]};\n";
    out << "c_ptop[] = Curve In BoundingBox {" << num(-r_pin - eps) << ", "
        << num(y_pin - r_pin - eps) << ", -1e-4, " << num(r_pin + eps) << ", "
        << num(y_pin + r_pin + eps) << ", 1e-4};\n";
    out << "c_pbot[] = Curve In BoundingBox {" << num(-r_pin - eps) << ", "
        << num(-y_pin - r_pin - eps) << ", -1e-4, " << num(r_pin + eps) << ", "
        << num(-y_pin + r_pin + eps) << ", 1e-4};\n";
    out << "c_back[] = Curve In BoundingBox {" << num(x_right - eps) << ", "
        << num(-y_half - eps) << ", -1e-4, " << num(x_right + eps) << ", "
        << num(y_half + eps) << ", 1e-4};\n";
    out << "Physical Curve(\"pin_top\") = {c_ptop[]};\n";
    out << "Physical Curve(\"pin_bottom\") = {c_pbot[]};\n";
    out << "Physical Curve(\"back_face\") = {c_back[]};\n";
    out << "Physical Point(\"crack_front\") = {p_tip[]};\n";
  }
  return geo;
}

QString generate_compression_cylinder_geo(const QVariantMap& geom, int dim,
                                          double mesh_size,
                                          double refined_size,
                                          SpecimenMeshOutcome* meta,
                                          QString* error) {
  const double D = param_double(geom, "diameter", 0.020);
  const double H = param_double(geom, "height", 0.030);
  const bool with_platens = param_bool(geom, "include_platens", true);
  const double D_platen = param_double(geom, "platen_diameter", D * 1.5);
  const double H_platen = param_double(geom, "platen_height", 0.006);

  if (D <= 0.0 || H <= 0.0 || (with_platens && (D_platen <= D || H_platen <= 0.0))) {
    if (error) {
      *error = QStringLiteral(
          "Invalid compression cylinder geometry: require diameter>0, height>0, platen_diameter>diameter.");
    }
    return QString();
  }

  const double R = 0.5 * D;
  const double Rp = 0.5 * D_platen;
  const double lc = mesh_size > 0.0 ? mesh_size : std::max(D * 0.16, 0.0025);
  const double lc_spec =
      refined_size > 0.0 ? refined_size : std::max(lc * 0.75, 0.0018);
  const double eps = std::min(1e-4, lc_spec * 0.1);

  if (meta) {
    meta->mesh_dim = dim;
    meta->loading_axis = (dim == 3) ? QStringLiteral("z") : QStringLiteral("y");
    meta->gauge_length = H;
    meta->total_length = with_platens ? (H + 2.0 * H_platen) : H;
    meta->specimen_width = D;
    meta->specimen_thickness = D;
    meta->cross_section_area = 0.25 * kPi * D * D;
    if (dim == 3) {
      meta->ext_point_bottom = {0.0, 0.0, 0.05 * H};
      meta->ext_point_top = {0.0, 0.0, 0.95 * H};
      meta->dic_line_start = {R, 0.0, 0.0};
      meta->dic_line_end = {R, 0.0, H};
    } else {
      meta->ext_point_bottom = {0.0, 0.05 * H, 0.0};
      meta->ext_point_top = {0.0, 0.95 * H, 0.0};
      meta->dic_line_start = {R, 0.0, 0.0};
      meta->dic_line_end = {R, H, 0.0};
    }
    meta->resolved_geometry = {
        {"diameter", D},
        {"height", H},
        {"include_platens", with_platens},
        {"platen_diameter", D_platen},
        {"platen_height", H_platen},
        {"mesh_size", lc},
        {"refined_mesh_size", lc_spec},
    };
  }

  QString geo;
  QTextStream out(&geo);
  out << "SetFactory(\"OpenCASCADE\");\n";
  out << "General.Terminal = 1;\n";
  out << "Mesh.MshFileVersion = 2.2;\n";
  out << "Mesh.CharacteristicLengthMin = " << num(lc_spec * 0.6) << ";\n";
  out << "Mesh.CharacteristicLengthMax = " << num(lc) << ";\n";

  if (dim == 3) {
    // 重要：试样与上下压盘保持独立体（不做 Coherence 合并），
    // 使接触面为非共节点双面，供 MOOSE [Contact] mortar + coulomb 摩擦计算。
    out << "Cylinder(1) = {0, 0, 0, 0, 0, " << num(H) << ", " << num(R) << "};\n";
    out << "Physical Volume(\"specimen\") = {1};\n";
    if (with_platens) {
      out << "Cylinder(2) = {0, 0, " << num(-H_platen) << ", 0, 0, "
          << num(H_platen) << ", " << num(Rp) << "};\n";
      out << "Cylinder(3) = {0, 0, " << num(H) << ", 0, 0, "
          << num(H_platen) << ", " << num(Rp) << "};\n";
      out << "Physical Volume(\"platen_bottom\") = {2};\n";
      out << "Physical Volume(\"platen_top\") = {3};\n";

      // 按体边界精确区分重合坐标面（避免把压盘接触面和试样端面混在一起）
      out << "b1[] = Boundary{ Volume{1}; };\n";
      out << "b2[] = Boundary{ Volume{2}; };\n";
      out << "b3[] = Boundary{ Volume{3}; };\n";
      out << "s_z0[] = Surface In BoundingBox {" << num(-Rp - eps) << ", "
          << num(-Rp - eps) << ", " << num(-eps) << ", " << num(Rp + eps)
          << ", " << num(Rp + eps) << ", " << num(eps) << "};\n";
      out << "s_zH[] = Surface In BoundingBox {" << num(-Rp - eps) << ", "
          << num(-Rp - eps) << ", " << num(H - eps) << ", " << num(Rp + eps)
          << ", " << num(Rp + eps) << ", " << num(H + eps) << "};\n";
      out << "s_base[] = Surface In BoundingBox {" << num(-Rp - eps) << ", "
          << num(-Rp - eps) << ", " << num(-H_platen - eps) << ", "
          << num(Rp + eps) << ", " << num(Rp + eps) << ", "
          << num(-H_platen + eps) << "};\n";
      out << "s_top[] = Surface In BoundingBox {" << num(-Rp - eps) << ", "
          << num(-Rp - eps) << ", " << num(H + H_platen - eps) << ", "
          << num(Rp + eps) << ", " << num(Rp + eps) << ", "
          << num(H + H_platen + eps) << "};\n";

      // 用集合交集分离试样端面与压盘接触面
      out << "spec_bot[] = {}; plat_bot_c[] = {};\n";
      out << "For i In {0:#s_z0[]-1}\n";
      out << "  For j In {0:#b1[]-1}\n";
      out << "    If (s_z0[i] == Abs(b1[j])) spec_bot[] += {s_z0[i]}; EndIf\n";
      out << "  EndFor\n";
      out << "  For j In {0:#b2[]-1}\n";
      out << "    If (s_z0[i] == Abs(b2[j])) plat_bot_c[] += {s_z0[i]}; EndIf\n";
      out << "  EndFor\n";
      out << "EndFor\n";

      out << "spec_top[] = {}; plat_top_c[] = {};\n";
      out << "For i In {0:#s_zH[]-1}\n";
      out << "  For j In {0:#b1[]-1}\n";
      out << "    If (s_zH[i] == Abs(b1[j])) spec_top[] += {s_zH[i]}; EndIf\n";
      out << "  EndFor\n";
      out << "  For j In {0:#b3[]-1}\n";
      out << "    If (s_zH[i] == Abs(b3[j])) plat_top_c[] += {s_zH[i]}; EndIf\n";
      out << "  EndFor\n";
      out << "EndFor\n";

      out << "Physical Surface(\"specimen_bottom\") = {spec_bot[]};\n";
      out << "Physical Surface(\"specimen_top\") = {spec_top[]};\n";
      out << "Physical Surface(\"platen_bottom_contact\") = {plat_bot_c[]};\n";
      out << "Physical Surface(\"platen_top_contact\") = {plat_top_c[]};\n";
      out << "Physical Surface(\"base_fixed\") = {s_base[]};\n";
      out << "Physical Surface(\"top_loading\") = {s_top[]};\n";
    } else {
      out << "s_bot[] = Surface In BoundingBox {" << num(-R - eps) << ", "
          << num(-R - eps) << ", " << num(-eps) << ", " << num(R + eps) << ", "
          << num(R + eps) << ", " << num(eps) << "};\n";
      out << "s_top[] = Surface In BoundingBox {" << num(-R - eps) << ", "
          << num(-R - eps) << ", " << num(H - eps) << ", " << num(R + eps)
          << ", " << num(R + eps) << ", " << num(H + eps) << "};\n";
      out << "Physical Surface(\"grip_bottom\") = {s_bot[]};\n";
      out << "Physical Surface(\"grip_top\") = {s_top[]};\n";
    }
  } else {
    // 2D 轴对称截面（x in [0, R], y in [0, H]）
    out << "Rectangle(1) = {0, 0, 0, " << num(R) << ", " << num(H) << "};\n";
    out << "Physical Surface(\"specimen\") = {1};\n";
    if (with_platens) {
      out << "Rectangle(2) = {0, " << num(-H_platen) << ", 0, " << num(Rp)
          << ", " << num(H_platen) << "};\n";
      out << "Rectangle(3) = {0, " << num(H) << ", 0, " << num(Rp) << ", "
          << num(H_platen) << "};\n";
      out << "Physical Surface(\"platen_bottom\") = {2};\n";
      out << "Physical Surface(\"platen_top\") = {3};\n";
      out << "b1[] = Boundary{ Surface{1}; };\n";
      out << "b2[] = Boundary{ Surface{2}; };\n";
      out << "b3[] = Boundary{ Surface{3}; };\n";
      out << "c_y0[] = Curve In BoundingBox {-1e-4, " << num(-eps) << ", -1e-4, "
          << num(Rp + eps) << ", " << num(eps) << ", 1e-4};\n";
      out << "c_yH[] = Curve In BoundingBox {-1e-4, " << num(H - eps)
          << ", -1e-4, " << num(Rp + eps) << ", " << num(H + eps) << ", 1e-4};\n";
      out << "c_base[] = Curve In BoundingBox {-1e-4, " << num(-H_platen - eps)
          << ", -1e-4, " << num(Rp + eps) << ", " << num(-H_platen + eps)
          << ", 1e-4};\n";
      out << "c_top[] = Curve In BoundingBox {-1e-4, " << num(H + H_platen - eps)
          << ", -1e-4, " << num(Rp + eps) << ", " << num(H + H_platen + eps)
          << ", 1e-4};\n";
      out << "c_axis[] = Curve In BoundingBox {" << num(-eps) << ", "
          << num(-H_platen - eps) << ", -1e-4, " << num(eps) << ", "
          << num(H + H_platen + eps) << ", 1e-4};\n";
      out << "spec_bot[] = {}; plat_bot_c[] = {};\n";
      out << "For i In {0:#c_y0[]-1}\n";
      out << "  For j In {0:#b1[]-1}\n";
      out << "    If (c_y0[i] == Abs(b1[j])) spec_bot[] += {c_y0[i]}; EndIf\n";
      out << "  EndFor\n";
      out << "  For j In {0:#b2[]-1}\n";
      out << "    If (c_y0[i] == Abs(b2[j])) plat_bot_c[] += {c_y0[i]}; EndIf\n";
      out << "  EndFor\n";
      out << "EndFor\n";
      out << "spec_top[] = {}; plat_top_c[] = {};\n";
      out << "For i In {0:#c_yH[]-1}\n";
      out << "  For j In {0:#b1[]-1}\n";
      out << "    If (c_yH[i] == Abs(b1[j])) spec_top[] += {c_yH[i]}; EndIf\n";
      out << "  EndFor\n";
      out << "  For j In {0:#b3[]-1}\n";
      out << "    If (c_yH[i] == Abs(b3[j])) plat_top_c[] += {c_yH[i]}; EndIf\n";
      out << "  EndFor\n";
      out << "EndFor\n";
      out << "Physical Curve(\"specimen_bottom\") = {spec_bot[]};\n";
      out << "Physical Curve(\"specimen_top\") = {spec_top[]};\n";
      out << "Physical Curve(\"platen_bottom_contact\") = {plat_bot_c[]};\n";
      out << "Physical Curve(\"platen_top_contact\") = {plat_top_c[]};\n";
      out << "Physical Curve(\"base_fixed\") = {c_base[]};\n";
      out << "Physical Curve(\"top_loading\") = {c_top[]};\n";
      out << "Physical Curve(\"symmetry_axis\") = {c_axis[]};\n";
    } else {
      out << "c_bot[] = Curve In BoundingBox {-1e-4, " << num(-eps)
          << ", -1e-4, " << num(R + eps) << ", " << num(eps) << ", 1e-4};\n";
      out << "c_top[] = Curve In BoundingBox {-1e-4, " << num(H - eps)
          << ", -1e-4, " << num(R + eps) << ", " << num(H + eps) << ", 1e-4};\n";
      out << "Physical Curve(\"grip_bottom\") = {c_bot[]};\n";
      out << "Physical Curve(\"grip_top\") = {c_top[]};\n";
    }
  }
  return geo;
}

QString generate_mt20_notched_geo(const QVariantMap& geom, int dim,
                                  double mesh_size, double refined_size,
                                  SpecimenMeshOutcome* meta, QString* error) {
  const QString variant =
      param_string(geom, "variant", "double_notch_hole").toLower();
  const double L = param_double(geom, "length", 0.120);
  const double W = param_double(geom, "width", 0.040);
  const double T = param_double(geom, "thickness", 0.003);
  const double D_hole = param_double(geom, "hole_diameter", 0.010);
  const double R_notch = param_double(geom, "notch_radius", 0.006);
  const double notch_offset = param_double(geom, "notch_offset", 0.014);

  const bool has_hole = (variant != "double_notch");
  const bool has_notches = (variant != "open_hole");

  if (L <= 0.0 || W <= 0.0 || T <= 0.0 ||
      (has_hole && (D_hole <= 0.0 || D_hole >= 0.6 * W)) ||
      (has_notches && (R_notch <= 0.0 || 2.0 * R_notch >= 0.7 * W))) {
    if (error) {
      *error = QStringLiteral(
          "Invalid MT2.0 notched plate geometry: check length/width/thickness/hole_diameter/notch_radius.");
    }
    return QString();
  }

  const double hw = 0.5 * W;
  const double hy = 0.5 * T;
  const double lc = mesh_size > 0.0 ? mesh_size : W * 0.12;
  const double lc_roi = refined_size > 0.0 ? refined_size : W * 0.045;
  const double eps = std::min(1e-4, lc_roi * 0.15);
  const double net_width =
      W - (has_hole ? D_hole : 0.0) - (has_notches ? R_notch : 0.0);

  if (meta) {
    meta->mesh_dim = dim;
    meta->loading_axis = (dim == 3) ? QStringLiteral("z") : QStringLiteral("y");
    meta->gauge_length = 0.5 * L;
    meta->total_length = L;
    meta->specimen_width = W;
    meta->specimen_thickness = T;
    meta->cross_section_area = std::max(0.2 * W, net_width) * T;
    // 虚拟 DIC 纵向采样线穿过圆孔与缺口之间的实心韧带区，完整捕捉多轴应力集中梯度
    const double x_lig = 0.5 * ((has_hole ? 0.5 * D_hole : 0.0) +
                                (hw - (has_notches ? R_notch : 0.0)));
    if (dim == 3) {
      meta->ext_point_bottom = {0.0, 0.0, 0.25 * L};
      meta->ext_point_top = {0.0, 0.0, 0.75 * L};
      meta->dic_line_start = {x_lig, 0.0, 0.20 * L};
      meta->dic_line_end = {x_lig, 0.0, 0.80 * L};
    } else {
      meta->ext_point_bottom = {0.0, 0.25 * L, 0.0};
      meta->ext_point_top = {0.0, 0.75 * L, 0.0};
      meta->dic_line_start = {x_lig, 0.20 * L, 0.0};
      meta->dic_line_end = {x_lig, 0.80 * L, 0.0};
    }
    meta->resolved_geometry = {
        {"variant", variant},
        {"length", L},
        {"width", W},
        {"thickness", T},
        {"hole_diameter", D_hole},
        {"notch_radius", R_notch},
        {"notch_offset", notch_offset},
        {"mesh_size", lc},
        {"refined_mesh_size", lc_roi},
    };
  }

  QString geo;
  QTextStream out(&geo);
  out << "SetFactory(\"OpenCASCADE\");\n";
  out << "General.Terminal = 1;\n";
  out << "Mesh.MshFileVersion = 2.2;\n";
  out << "lc = " << num(lc) << ";\n";
  out << "lc_roi = " << num(lc_roi) << ";\n";

  if (dim == 3) {
    out << "Box(1) = {" << num(-hw) << ", " << num(-hy) << ", 0, " << num(W)
        << ", " << num(T) << ", " << num(L) << "};\n";
    QStringList cuts;
    if (has_hole) {
      out << "Cylinder(2) = {0, " << num(-hy - 0.002) << ", " << num(0.5 * L)
          << ", 0, " << num(T + 0.004) << ", 0, " << num(0.5 * D_hole) << "};\n";
      cuts << "2";
    }
    if (has_notches) {
      out << "Cylinder(3) = {" << num(-hw) << ", " << num(-hy - 0.002) << ", "
          << num(0.5 * L - notch_offset) << ", 0, " << num(T + 0.004) << ", 0, "
          << num(R_notch) << "};\n";
      out << "Cylinder(4) = {" << num(hw) << ", " << num(-hy - 0.002) << ", "
          << num(0.5 * L + notch_offset) << ", 0, " << num(T + 0.004) << ", 0, "
          << num(R_notch) << "};\n";
      cuts << "3" << "4";
    }
    if (!cuts.isEmpty()) {
      out << "res[] = BooleanDifference{ Volume{1}; Delete; }{ Volume{"
          << cuts.join(", ") << "}; Delete; };\n";
    } else {
      out << "res[] = {1};\n";
    }

    out << "Field[1] = Box;\n";
    out << "Field[1].VIn = lc_roi;\n";
    out << "Field[1].VOut = lc;\n";
    out << "Field[1].XMin = " << num(-hw - eps) << ";\n";
    out << "Field[1].XMax = " << num(hw + eps) << ";\n";
    out << "Field[1].YMin = " << num(-hy - eps) << ";\n";
    out << "Field[1].YMax = " << num(hy + eps) << ";\n";
    out << "Field[1].ZMin = " << num(0.5 * L - W * 0.75) << ";\n";
    out << "Field[1].ZMax = " << num(0.5 * L + W * 0.75) << ";\n";
    out << "Field[1].Thickness = " << num(W * 0.35) << ";\n";
    out << "Background Field = 1;\n";

    out << "Physical Volume(\"specimen\") = {res[]};\n";
    out << "s_bot[] = Surface In BoundingBox {" << num(-hw - eps) << ", "
        << num(-hy - eps) << ", " << num(-eps) << ", " << num(hw + eps) << ", "
        << num(hy + eps) << ", " << num(eps) << "};\n";
    out << "s_top[] = Surface In BoundingBox {" << num(-hw - eps) << ", "
        << num(-hy - eps) << ", " << num(L - eps) << ", " << num(hw + eps)
        << ", " << num(hy + eps) << ", " << num(L + eps) << "};\n";
    out << "s_dic[] = Surface In BoundingBox {" << num(-hw - eps) << ", "
        << num(hy - eps) << ", " << num(-eps) << ", " << num(hw + eps) << ", "
        << num(hy + eps) << ", " << num(L + eps) << "};\n";
    out << "Physical Surface(\"grip_bottom\") = {s_bot[]};\n";
    out << "Physical Surface(\"grip_top\") = {s_top[]};\n";
    out << "Physical Surface(\"dic_roi_surface\") = {s_dic[]};\n";
  } else {
    out << "Rectangle(1) = {" << num(-hw) << ", 0, 0, " << num(W) << ", "
        << num(L) << "};\n";
    QStringList cuts;
    if (has_hole) {
      out << "Disk(2) = {0, " << num(0.5 * L) << ", 0, " << num(0.5 * D_hole)
          << "};\n";
      cuts << "2";
    }
    if (has_notches) {
      out << "Disk(3) = {" << num(-hw) << ", " << num(0.5 * L - notch_offset)
          << ", 0, " << num(R_notch) << "};\n";
      out << "Disk(4) = {" << num(hw) << ", " << num(0.5 * L + notch_offset)
          << ", 0, " << num(R_notch) << "};\n";
      cuts << "3" << "4";
    }
    if (!cuts.isEmpty()) {
      out << "res[] = BooleanDifference{ Surface{1}; Delete; }{ Surface{"
          << cuts.join(", ") << "}; Delete; };\n";
    } else {
      out << "res[] = {1};\n";
    }

    out << "Field[1] = Box;\n";
    out << "Field[1].VIn = lc_roi;\n";
    out << "Field[1].VOut = lc;\n";
    out << "Field[1].XMin = " << num(-hw - eps) << ";\n";
    out << "Field[1].XMax = " << num(hw + eps) << ";\n";
    out << "Field[1].YMin = " << num(0.5 * L - W * 0.75) << ";\n";
    out << "Field[1].YMax = " << num(0.5 * L + W * 0.75) << ";\n";
    out << "Field[1].ZMin = -1; Field[1].ZMax = 1;\n";
    out << "Field[1].Thickness = " << num(W * 0.35) << ";\n";
    out << "Background Field = 1;\n";

    out << "Physical Surface(\"specimen\") = {res[]};\n";
    out << "c_bot[] = Curve In BoundingBox {" << num(-hw - eps) << ", "
        << num(-eps) << ", -1e-4, " << num(hw + eps) << ", " << num(eps)
        << ", 1e-4};\n";
    out << "c_top[] = Curve In BoundingBox {" << num(-hw - eps) << ", "
        << num(L - eps) << ", -1e-4, " << num(hw + eps) << ", "
        << num(L + eps) << ", 1e-4};\n";
    out << "Physical Curve(\"grip_bottom\") = {c_bot[]};\n";
    out << "Physical Curve(\"grip_top\") = {c_top[]};\n";
  }
  return geo;
}

// =============================================================================
// 6. 单边缺口三点弯曲试样 SENB（ASTM E1820 / GB/T 21143）
// =============================================================================
QString generate_senb_bending_geo(const QVariantMap& geom, int dim,
                                  double mesh_size, double refined_size,
                                  SpecimenMeshOutcome* meta, QString* error) {
  const double W = param_double(geom, "width_W", 0.020);
  const double B = param_double(geom, "thickness_B", 0.010);
  const double S = param_double(geom, "span_S", 4.0 * W);
  const double L = param_double(geom, "length_L", 4.4 * W);
  const double a = param_double(geom, "crack_length_a", 0.5 * W);
  const double notch_w = param_double(geom, "notch_width", 0.08 * W);
  const double pad_w = 0.16 * W;

  if (W <= 0.0 || B <= 0.0 || S <= 2.0 * W || L <= S || a <= 0.15 * W ||
      a >= 0.85 * W) {
    if (error) {
      *error = QStringLiteral(
          "Invalid SENB geometry: require W>0, B>0, L>S>2*W, 0.15*W < a < 0.85*W.");
    }
    return QString();
  }

  const double x_half = 0.5 * L;
  const double s_half = 0.5 * S;
  const double lc = mesh_size > 0.0 ? mesh_size : W * 0.12;
  const double lc_tip = refined_size > 0.0 ? refined_size : W * 0.03;
  const double eps = std::min(1e-4, lc_tip * 0.25);

  if (meta) {
    meta->mesh_dim = dim;
    meta->loading_axis = QStringLiteral("y");
    meta->specimen_width = W;
    meta->specimen_thickness = B;
    meta->crack_length = a;
    meta->gauge_length = S;
    meta->total_length = L;
    meta->cross_section_area = (W - a) * B;
    meta->crack_tip = {0.0, a, dim == 3 ? 0.5 * B : 0.0};
    meta->ext_point_bottom = {-0.12 * W, 0.06 * W, dim == 3 ? 0.5 * B : 0.0};
    meta->ext_point_top = {0.12 * W, 0.06 * W, dim == 3 ? 0.5 * B : 0.0};
    meta->dic_line_start = {0.0, a + 0.03 * W, dim == 3 ? 0.5 * B : 0.0};
    meta->dic_line_end = {0.0, W - 0.03 * W, dim == 3 ? 0.5 * B : 0.0};
    meta->resolved_geometry = {
        {"width_W", W},
        {"thickness_B", B},
        {"span_S", S},
        {"length_L", L},
        {"crack_length_a", a},
        {"a_over_W", a / W},
        {"mesh_size", lc},
        {"refined_mesh_size", lc_tip},
    };
  }

  QString geo;
  QTextStream out(&geo);
  out << "SetFactory(\"OpenCASCADE\");\n";
  out << "General.Terminal = 1;\n";
  out << "Mesh.MshFileVersion = 2.2;\n";
  out << "lc = " << num(lc) << ";\n";
  out << "lc_tip = " << num(lc_tip) << ";\n";

  out << "Point(1) = {" << num(-x_half) << ", 0, 0, lc};\n";
  out << "Point(2) = {" << num(-s_half - 0.5 * pad_w) << ", 0, 0, lc};\n";
  out << "Point(3) = {" << num(-s_half + 0.5 * pad_w) << ", 0, 0, lc};\n";
  out << "Point(4) = {" << num(-0.5 * notch_w) << ", 0, 0, lc};\n";
  out << "Point(5) = {0, " << num(a) << ", 0, lc_tip};\n";
  out << "Point(6) = {" << num(0.5 * notch_w) << ", 0, 0, lc};\n";
  out << "Point(7) = {" << num(s_half - 0.5 * pad_w) << ", 0, 0, lc};\n";
  out << "Point(8) = {" << num(s_half + 0.5 * pad_w) << ", 0, 0, lc};\n";
  out << "Point(9) = {" << num(x_half) << ", 0, 0, lc};\n";
  out << "Point(10) = {" << num(x_half) << ", " << num(W) << ", 0, lc};\n";
  out << "Point(11) = {" << num(0.5 * pad_w) << ", " << num(W) << ", 0, lc};\n";
  out << "Point(12) = {" << num(-0.5 * pad_w) << ", " << num(W) << ", 0, lc};\n";
  out << "Point(13) = {" << num(-x_half) << ", " << num(W) << ", 0, lc};\n";

  for (int i = 1; i <= 12; ++i) {
    out << "Line(" << i << ") = {" << i << ", " << (i + 1) << "};\n";
  }
  out << "Line(13) = {13, 1};\n";
  out << "Curve Loop(1) = {1,2,3,4,5,6,7,8,9,10,11,12,13};\n";
  out << "Plane Surface(1) = {1};\n";

  if (dim == 3) {
    out << "ext[] = Extrude {0, 0, " << num(B) << "} { Surface{1}; };\n";
    out << "c_tip[] = Curve In BoundingBox {" << num(-eps) << ", " << num(a - eps)
        << ", " << num(-eps) << ", " << num(eps) << ", " << num(a + eps) << ", "
        << num(B + eps) << "};\n";
    out << "Field[1] = Distance;\n";
    out << "Field[1].CurvesList = {c_tip[]};\n";
    out << "Field[1].Sampling = 20;\n";
    out << "Field[2] = Threshold;\n";
    out << "Field[2].InField = 1;\n";
    out << "Field[2].SizeMin = lc_tip;\n";
    out << "Field[2].SizeMax = lc;\n";
    out << "Field[2].DistMin = " << num(0.10 * W) << ";\n";
    out << "Field[2].DistMax = " << num(0.45 * W) << ";\n";
    out << "Background Field = 2;\n";

    out << "s_l[] = Surface In BoundingBox {" << num(-s_half - 0.5 * pad_w - eps)
        << ", " << num(-eps) << ", " << num(-eps) << ", "
        << num(-s_half + 0.5 * pad_w + eps) << ", " << num(eps) << ", "
        << num(B + eps) << "};\n";
    out << "s_r[] = Surface In BoundingBox {" << num(s_half - 0.5 * pad_w - eps)
        << ", " << num(-eps) << ", " << num(-eps) << ", "
        << num(s_half + 0.5 * pad_w + eps) << ", " << num(eps) << ", "
        << num(B + eps) << "};\n";
    out << "s_top[] = Surface In BoundingBox {" << num(-0.5 * pad_w - eps)
        << ", " << num(W - eps) << ", " << num(-eps) << ", "
        << num(0.5 * pad_w + eps) << ", " << num(W + eps) << ", "
        << num(B + eps) << "};\n";
    out << "Physical Volume(\"specimen\") = {ext[1]};\n";
    out << "Physical Surface(\"support_left\") = {s_l[]};\n";
    out << "Physical Surface(\"support_right\") = {s_r[]};\n";
    out << "Physical Surface(\"load_nose\") = {s_top[]};\n";
    out << "Physical Curve(\"crack_front\") = {c_tip[]};\n";
  } else {
    out << "Field[1] = Distance;\n";
    out << "Field[1].PointsList = {5};\n";
    out << "Field[2] = Threshold;\n";
    out << "Field[2].InField = 1;\n";
    out << "Field[2].SizeMin = lc_tip;\n";
    out << "Field[2].SizeMax = lc;\n";
    out << "Field[2].DistMin = " << num(0.10 * W) << ";\n";
    out << "Field[2].DistMax = " << num(0.45 * W) << ";\n";
    out << "Background Field = 2;\n";

    out << "Physical Surface(\"specimen\") = {1};\n";
    out << "Physical Curve(\"support_left\") = {2};\n";
    out << "Physical Curve(\"support_right\") = {7};\n";
    out << "Physical Curve(\"load_nose\") = {11};\n";
    out << "Physical Point(\"crack_front\") = {5};\n";
  }
  return geo;
}

QString generate_cruciform_biaxial_geo(const QVariantMap& geom, int dim,
                                       double mesh_size, double refined_size,
                                       SpecimenMeshOutcome* meta,
                                       QString* error) {
  const double W = param_double(geom, "arm_width", 0.030);
  const double L = param_double(geom, "total_span", 0.140);
  const double T = param_double(geom, "thickness", 0.003);
  const double R_req = param_double(geom, "fillet_radius", 0.012);
  const double beta = param_double(geom, "biaxial_ratio", 1.0);

  const double a = 0.5 * W;
  const double c = 0.5 * L;
  if (W <= 0.0 || L <= 2.2 * W || T <= 0.0 || R_req <= 0.0) {
    if (error) {
      *error = QStringLiteral(
          "Invalid cruciform biaxial geometry: require total_span > 2.2*arm_width, thickness>0, fillet_radius>0.");
    }
    return QString();
  }
  const double R = std::min(R_req, std::max(0.002, c - a - 0.010));
  const double b = a + R;

  const double lc =
      mesh_size > 0.0 ? mesh_size : (dim == 3 ? std::max(W * 0.34, 0.009) : std::max(W * 0.22, 0.004));
  const double lc_center =
      refined_size > 0.0 ? refined_size : (dim == 3 ? std::max(lc * 0.48, 0.0042) : std::max(lc * 0.45, 0.0018));
  const double eps = std::min(1e-4, lc_center * 0.15);
  const double gauge_len = 0.8 * W;

  if (meta) {
    meta->mesh_dim = dim;
    meta->loading_axis = QStringLiteral("x");
    meta->specimen_width = W;
    meta->specimen_thickness = T;
    meta->gauge_length = gauge_len;
    meta->total_length = L;
    meta->cross_section_area = W * T;
    const double z_mid = (dim == 3) ? (0.5 * T) : 0.0;
    meta->ext_point_bottom = {-0.5 * gauge_len, 0.0, z_mid};
    meta->ext_point_top = {0.5 * gauge_len, 0.0, z_mid};
    meta->dic_line_start = {-0.85 * b, 0.0, z_mid};
    meta->dic_line_end = {0.85 * b, 0.0, z_mid};
    meta->resolved_geometry = {
        {"arm_width", W},
        {"total_span", L},
        {"thickness", T},
        {"fillet_radius", R},
        {"biaxial_ratio", beta},
        {"center_gauge_size", gauge_len},
        {"mesh_size", lc},
        {"refined_mesh_size", lc_center},
    };
  }

  QString geo;
  QTextStream out(&geo);
  out << "SetFactory(\"OpenCASCADE\");\n";
  out << "General.Terminal = 1;\n";
  out << "Mesh.MshFileVersion = 2.2;\n";
  out << "lc = " << num(lc) << ";\n";
  out << "lc_c = " << num(lc_center) << ";\n";

  // 16 outer boundary points + 4 fillet circle centers (CCW, 4-fold symmetric)
  out << "Point(1)  = {" << num(c) << ", " << num(-a) << ", 0, lc};\n";
  out << "Point(2)  = {" << num(c) << ", " << num(a) << ", 0, lc};\n";
  out << "Point(3)  = {" << num(b) << ", " << num(a) << ", 0, lc_c};\n";
  out << "Point(4)  = {" << num(a) << ", " << num(b) << ", 0, lc_c};\n";
  out << "Point(5)  = {" << num(a) << ", " << num(c) << ", 0, lc};\n";
  out << "Point(6)  = {" << num(-a) << ", " << num(c) << ", 0, lc};\n";
  out << "Point(7)  = {" << num(-a) << ", " << num(b) << ", 0, lc_c};\n";
  out << "Point(8)  = {" << num(-b) << ", " << num(a) << ", 0, lc_c};\n";
  out << "Point(9)  = {" << num(-c) << ", " << num(a) << ", 0, lc};\n";
  out << "Point(10) = {" << num(-c) << ", " << num(-a) << ", 0, lc};\n";
  out << "Point(11) = {" << num(-b) << ", " << num(-a) << ", 0, lc_c};\n";
  out << "Point(12) = {" << num(-a) << ", " << num(-b) << ", 0, lc_c};\n";
  out << "Point(13) = {" << num(-a) << ", " << num(-c) << ", 0, lc};\n";
  out << "Point(14) = {" << num(a) << ", " << num(-c) << ", 0, lc};\n";
  out << "Point(15) = {" << num(a) << ", " << num(-b) << ", 0, lc_c};\n";
  out << "Point(16) = {" << num(b) << ", " << num(-a) << ", 0, lc_c};\n";

  out << "Point(17) = {" << num(b) << ", " << num(b) << ", 0, lc};\n";
  out << "Point(18) = {" << num(-b) << ", " << num(b) << ", 0, lc};\n";
  out << "Point(19) = {" << num(-b) << ", " << num(-b) << ", 0, lc};\n";
  out << "Point(20) = {" << num(b) << ", " << num(-b) << ", 0, lc};\n";

  out << "Line(1) = {1, 2};\n";
  out << "Line(2) = {2, 3};\n";
  out << "Circle(3) = {3, 17, 4};\n";
  out << "Line(4) = {4, 5};\n";
  out << "Line(5) = {5, 6};\n";
  out << "Line(6) = {6, 7};\n";
  out << "Circle(7) = {7, 18, 8};\n";
  out << "Line(8) = {8, 9};\n";
  out << "Line(9) = {9, 10};\n";
  out << "Line(10) = {10, 11};\n";
  out << "Circle(11) = {11, 19, 12};\n";
  out << "Line(12) = {12, 13};\n";
  out << "Line(13) = {13, 14};\n";
  out << "Line(14) = {14, 15};\n";
  out << "Circle(15) = {15, 20, 16};\n";
  out << "Line(16) = {16, 1};\n";

  out << "Curve Loop(1) = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};\n";
  out << "Plane Surface(1) = {1};\n";

  // Central biaxial gauge + corner fillet refinement box
  out << "Field[1] = Box;\n";
  out << "Field[1].VIn = lc_c;\n";
  out << "Field[1].VOut = lc;\n";
  out << "Field[1].XMin = " << num(-b - 0.1 * R) << ";\n";
  out << "Field[1].XMax = " << num(b + 0.1 * R) << ";\n";
  out << "Field[1].YMin = " << num(-b - 0.1 * R) << ";\n";
  out << "Field[1].YMax = " << num(b + 0.1 * R) << ";\n";
  out << "Field[1].ZMin = " << num(-eps) << ";\n";
  out << "Field[1].ZMax = " << num(T + eps) << ";\n";
  out << "Field[1].Thickness = " << num(R) << ";\n";
  out << "Background Field = 1;\n";

  if (dim == 3) {
    out << "ext[] = Extrude {0, 0, " << num(T) << "} { Surface{1}; };\n";
    out << "Physical Volume(\"specimen\") = {ext[1]};\n";
    out << "s_xp[] = Surface In BoundingBox {" << num(c - eps) << ", "
        << num(-a - eps) << ", " << num(-eps) << ", " << num(c + eps) << ", "
        << num(a + eps) << ", " << num(T + eps) << "};\n";
    out << "s_xn[] = Surface In BoundingBox {" << num(-c - eps) << ", "
        << num(-a - eps) << ", " << num(-eps) << ", " << num(-c + eps) << ", "
        << num(a + eps) << ", " << num(T + eps) << "};\n";
    out << "s_yp[] = Surface In BoundingBox {" << num(-a - eps) << ", "
        << num(c - eps) << ", " << num(-eps) << ", " << num(a + eps) << ", "
        << num(c + eps) << ", " << num(T + eps) << "};\n";
    out << "s_yn[] = Surface In BoundingBox {" << num(-a - eps) << ", "
        << num(-c - eps) << ", " << num(-eps) << ", " << num(a + eps) << ", "
        << num(-c + eps) << ", " << num(T + eps) << "};\n";
    out << "s_dic[] = Surface In BoundingBox {" << num(-c - eps) << ", "
        << num(-c - eps) << ", " << num(T - eps) << ", " << num(c + eps) << ", "
        << num(c + eps) << ", " << num(T + eps) << "};\n";
    out << "Physical Surface(\"grip_x_pos\") = {s_xp[]};\n";
    out << "Physical Surface(\"grip_x_neg\") = {s_xn[]};\n";
    out << "Physical Surface(\"grip_y_pos\") = {s_yp[]};\n";
    out << "Physical Surface(\"grip_y_neg\") = {s_yn[]};\n";
    out << "Physical Surface(\"dic_roi_surface\") = {s_dic[]};\n";
  } else {
    out << "Physical Surface(\"specimen\") = {1};\n";
    out << "Physical Curve(\"grip_x_pos\") = {1};\n";
    out << "Physical Curve(\"grip_y_pos\") = {5};\n";
    out << "Physical Curve(\"grip_x_neg\") = {9};\n";
    out << "Physical Curve(\"grip_y_neg\") = {13};\n";
  }
  return geo;
}

}  // namespace

QList<SpecimenTemplateInfo> SpecimenMeshBuilder::templates() {
  return {
      {
          QStringLiteral("tensile_dogbone"),
          QString::fromUtf8("标准狗骨拉伸试样"),
          QStringLiteral("GB/T 228.1 / ASTM E8"),
          QString::fromUtf8(
              "板状/圆棒狗骨拉伸试样，支持三维大变形弹塑性颈缩（Total Lagrangian + F-bar）、"
              "虚拟载荷传感器（Load Cell）与虚拟引伸计工程应力-应变曲线。"),
          3,
          {2, 3},
          {QStringLiteral("specimen"), QStringLiteral("grip_bottom"),
           QStringLiteral("grip_top")},
          {
              {"geometry_mode", "flat"},
              {"gauge_length", 0.050},
              {"gauge_width", 0.0125},
              {"grip_width", 0.020},
              {"thickness", 0.004},
              {"grip_length", 0.030},
              {"fillet_radius", 0.012},
          },
          {QString::fromUtf8("大变形颈缩"), QString::fromUtf8("虚拟载荷传感器"),
           QString::fromUtf8("虚拟引伸计"), QString::fromUtf8("试验机量程预检")},
      },
      {
          QStringLiteral("ct_fracture"),
          QString::fromUtf8("CT 紧凑拉伸断裂试样"),
          QStringLiteral("GB/T 4161 / ASTM E399 / E1820"),
          QString::fromUtf8(
              "标准紧凑拉伸（Compact Tension）断裂韧性试样，内置裂尖局部网格加密、"
              "销孔加载与内置 DomainIntegral（J 积分 / K_I / K_II）断裂参量提取。"),
          2,
          {2, 3},
          {QStringLiteral("specimen"), QStringLiteral("pin_top"),
           QStringLiteral("pin_bottom"), QStringLiteral("crack_front"),
           QStringLiteral("back_face")},
          {
              {"width_W", 0.050},
              {"thickness_B", 0.025},
              {"crack_length_a", 0.025},
              {"pin_diameter", 0.0125},
              {"notch_height", 0.003},
          },
          {QString::fromUtf8("裂尖加密"), QString::fromUtf8("J 积分"),
           QString::fromUtf8("K_I/K_II 交互积分"), QString::fromUtf8("ASTM E399 预估")},
      },
      {
          QStringLiteral("senb_bending"),
          QString::fromUtf8("SENB 三点弯曲断裂试样"),
          QStringLiteral("GB/T 21143 / ASTM E1820 / E399"),
          QString::fromUtf8(
              "单边缺口三点弯曲（Single-Edge Notched Bend）断裂韧度试样，含左右滚轮支座、"
              "顶部中央压头、裂尖局部加密与 DomainIntegral J 积分 / K_I 提取。"),
          2,
          {2, 3},
          {QStringLiteral("specimen"), QStringLiteral("support_left"),
           QStringLiteral("support_right"), QStringLiteral("load_nose"),
           QStringLiteral("crack_front")},
          {
              {"width_W", 0.020},
              {"thickness_B", 0.010},
              {"span_S", 0.080},
              {"length_L", 0.088},
              {"crack_length_a", 0.010},
              {"notch_width", 0.0016},
          },
          {QString::fromUtf8("三点弯断裂"), QString::fromUtf8("裂尖加密"),
           QString::fromUtf8("J 积分 / K_I"), QString::fromUtf8("ASTM E1820")},
      },
      {
          QStringLiteral("compression_cylinder"),
          QString::fromUtf8("圆柱压缩接触试样"),
          QStringLiteral("GB/T 7314 / ASTM E9"),
          QString::fromUtf8(
              "圆柱压缩试样及上下刚性/变形压盘，采用非共节点独立体与 Mortar 库仑摩擦接触，"
              "真实再现端面摩擦引起的压缩鼓胀效应（Barreling）。"),
          3,
          {2, 3},
          {QStringLiteral("specimen"), QStringLiteral("platen_bottom"),
           QStringLiteral("platen_top"), QStringLiteral("specimen_bottom"),
           QStringLiteral("specimen_top"), QStringLiteral("platen_bottom_contact"),
           QStringLiteral("platen_top_contact"), QStringLiteral("base_fixed"),
           QStringLiteral("top_loading")},
          {
              {"diameter", 0.020},
              {"height", 0.030},
              {"include_platens", true},
              {"platen_diameter", 0.030},
              {"platen_height", 0.006},
          },
          {QString::fromUtf8("Mortar 摩擦接触"), QString::fromUtf8("压缩鼓胀"),
           QString::fromUtf8("压盘加载")},
      },
      {
          QStringLiteral("mt20_notched_plate"),
          QString::fromUtf8("MT2.0 异形带孔/双缺口试样"),
          QStringLiteral("Material Testing 2.0 (DIC-FEMU)"),
          QString::fromUtf8(
              "面向材料测试 2.0 范式的非对称双缺口+中心圆孔异形试样，单次单轴加载即可激发"
              "拉/剪/双轴复合非均匀应变场，输出虚拟 DIC 剖面与全场位移供本构反演。"),
          3,
          {2, 3},
          {QStringLiteral("specimen"), QStringLiteral("grip_bottom"),
           QStringLiteral("grip_top"), QStringLiteral("dic_roi_surface")},
          {
              {"variant", "double_notch_hole"},
              {"length", 0.120},
              {"width", 0.040},
              {"thickness", 0.003},
              {"hole_diameter", 0.010},
              {"notch_radius", 0.006},
              {"notch_offset", 0.014},
          },
          {QString::fromUtf8("MT2.0 异形试样"), QString::fromUtf8("多轴非均匀应变场"),
           QString::fromUtf8("虚拟 DIC 采样")},
      },
      {
          QStringLiteral("tmf_high_temp"),
          QString::fromUtf8("高温蠕变/热机械疲劳（TMF）试样"),
          QStringLiteral("GB/T 2039 / ASTM E2368"),
          QString::fromUtf8(
              "耦合传热与有限变形热-弹塑性力学的炉内高温试样，标距段施加高温炉温或热循环边界、"
              "夹持端水冷控温，内置全耦合热-结构有限元求解能力。"),
          3,
          {2, 3},
          {QStringLiteral("specimen"), QStringLiteral("grip_bottom"),
           QStringLiteral("grip_top"), QStringLiteral("furnace_surface")},
          {
              {"geometry_mode", "flat"},
              {"gauge_length", 0.050},
              {"gauge_width", 0.010},
              {"grip_width", 0.018},
              {"thickness", 0.004},
              {"grip_length", 0.030},
              {"fillet_radius", 0.010},
          },
          {QString::fromUtf8("热-结构耦合"), QString::fromUtf8("高温炉温度梯度"),
           QString::fromUtf8("TMF 同相/反相循环")},
      },
      {
          QStringLiteral("cruciform_biaxial"),
          QString::fromUtf8("ISO 16842 十字双轴拉伸试样"),
          QStringLiteral("ISO 16842 / 平面双轴多轴标准"),
          QString::fromUtf8(
              "面向平面双轴电液伺服试验机的正交四臂十字形试样，支持任意双轴加载比例 β=Fy/Fx"
              "（等双轴 1:1、平面应变 1:0.5、拉剪耦合），内置双轴载荷传感器与中心屈服轨迹分析。"),
          2,
          {2, 3},
          {QStringLiteral("specimen"), QStringLiteral("grip_x_neg"),
           QStringLiteral("grip_x_pos"), QStringLiteral("grip_y_neg"),
           QStringLiteral("grip_y_pos")},
          {
              {"arm_width", 0.030},
              {"total_span", 0.140},
              {"thickness", 0.003},
              {"fillet_radius", 0.012},
              {"biaxial_ratio", 1.0},
          },
          {QString::fromUtf8("四作动器同步双轴"), QString::fromUtf8("可调加载比 β"),
           QString::fromUtf8("双轴屈服面"), QString::fromUtf8("虚拟 DIC 全场")},
      },
  };
}

SpecimenTemplateInfo SpecimenMeshBuilder::template_info(
    const QString& template_id, bool* found) {
  const QString target = template_id.trimmed().toLower();
  for (const auto& tpl : templates()) {
    if (tpl.id == target) {
      if (found) *found = true;
      return tpl;
    }
  }
  if (found) *found = false;
  return SpecimenTemplateInfo();
}

QJsonObject SpecimenMeshBuilder::template_to_json(
    const SpecimenTemplateInfo& info) {
  QJsonObject obj;
  obj.insert("id", info.id);
  obj.insert("display_name", info.display_name);
  obj.insert("standard", info.standard);
  obj.insert("description", info.description);
  obj.insert("default_dim", info.default_dim);
  QJsonArray dims;
  for (int d : info.supported_dims) dims.append(d);
  obj.insert("supported_dims", dims);
  obj.insert("default_physical_groups",
             QJsonArray::fromStringList(info.default_physical_groups));
  obj.insert("default_geometry", QJsonObject::fromVariantMap(info.default_geometry));
  obj.insert("capabilities", QJsonArray::fromStringList(info.capabilities));
  return obj;
}

QString SpecimenMeshBuilder::find_gmsh_executable(const QString& preferred) {
  if (!preferred.trimmed().isEmpty() && QFileInfo::exists(preferred)) {
    return preferred;
  }
  const QString env = QString::fromLocal8Bit(qgetenv("GMP_GMSH_EXECUTABLE")).trimmed();
  if (!env.isEmpty() && QFileInfo::exists(env)) {
    return env;
  }
  const QString found = QStandardPaths::findExecutable(QStringLiteral("gmsh"));
  if (!found.isEmpty()) {
    return found;
  }
  for (const QString& candidate : {
           QStringLiteral("/opt/homebrew/bin/gmsh"),
           QStringLiteral("/usr/local/bin/gmsh"),
           QStringLiteral("/usr/bin/gmsh"),
       }) {
    if (QFileInfo::exists(candidate)) {
      return candidate;
    }
  }
  return QString();
}

QString SpecimenMeshBuilder::generate_geo_script(const SpecimenMeshSpec& spec,
                                                 SpecimenMeshOutcome* metadata,
                                                 QString* error) {
  bool found = false;
  const SpecimenTemplateInfo info = template_info(spec.template_id, &found);
  if (!found) {
    if (error) {
      *error = QStringLiteral("Unknown specimen template: %1").arg(spec.template_id);
    }
    return QString();
  }
  const int dim = (spec.dim == 2 || spec.dim == 3) ? spec.dim : info.default_dim;
  if (!info.supported_dims.contains(dim)) {
    if (error) {
      *error = QStringLiteral("Template '%1' does not support dim=%2")
                   .arg(info.id)
                   .arg(dim);
    }
    return QString();
  }

  QVariantMap merged = info.default_geometry;
  for (auto it = spec.geometry.constBegin(); it != spec.geometry.constEnd(); ++it) {
    merged.insert(it.key(), it.value());
  }

  if (info.id == QStringLiteral("tensile_dogbone")) {
    return generate_dogbone_geo(merged, dim, spec.mesh_size,
                                spec.refined_mesh_size, false, metadata, error);
  }
  if (info.id == QStringLiteral("tmf_high_temp")) {
    return generate_dogbone_geo(merged, dim, spec.mesh_size,
                                spec.refined_mesh_size, true, metadata, error);
  }
  if (info.id == QStringLiteral("ct_fracture")) {
    return generate_ct_fracture_geo(merged, dim, spec.mesh_size,
                                    spec.refined_mesh_size, metadata, error);
  }
  if (info.id == QStringLiteral("senb_bending")) {
    return generate_senb_bending_geo(merged, dim, spec.mesh_size,
                                     spec.refined_mesh_size, metadata, error);
  }
  if (info.id == QStringLiteral("compression_cylinder")) {
    return generate_compression_cylinder_geo(merged, dim, spec.mesh_size,
                                             spec.refined_mesh_size, metadata,
                                             error);
  }
  if (info.id == QStringLiteral("mt20_notched_plate")) {
    return generate_mt20_notched_geo(merged, dim, spec.mesh_size,
                                     spec.refined_mesh_size, metadata, error);
  }
  if (info.id == QStringLiteral("cruciform_biaxial")) {
    return generate_cruciform_biaxial_geo(merged, dim, spec.mesh_size,
                                          spec.refined_mesh_size, metadata,
                                          error);
  }
  if (error) {
    *error = QStringLiteral("Unhandled specimen template: %1").arg(info.id);
  }
  return QString();
}

bool SpecimenMeshBuilder::parse_msh2_manifest(const QString& msh_path,
                                              PhysicalGroupManifest* out,
                                              QString* error) {
  if (!out) {
    return false;
  }
  QFile file(msh_path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    if (error) {
      *error = QStringLiteral("Cannot open mesh file: %1").arg(msh_path);
    }
    return false;
  }

  PhysicalGroupManifest manifest;
  const QString abs_msh = QFileInfo(msh_path).absoluteFilePath();
  manifest.mesh_path = QFileInfo(msh_path).fileName();
  bool hash_ok = false;
  manifest.mesh_sha256 = sha256_file_hex(abs_msh, &hash_ok);
  if (!hash_ok) {
    if (error) {
      *error = QStringLiteral("Failed to hash mesh file: %1").arg(msh_path);
    }
    return false;
  }

  struct GroupAccum {
    QString name;
    int dim = -1;
    int phys_tag = 0;
    QSet<int> geom_entities;
    int element_count = 0;
  };
  QHash<QPair<int, int>, GroupAccum> groups_by_key;
  QList<QPair<int, int>> group_order;
  QHash<int, int> elem_type_counts;
  int max_dim = -1;

  QTextStream in(&file);
  while (!in.atEnd()) {
    const QString line = in.readLine().trimmed();
    if (line == QLatin1String("$PhysicalNames")) {
      const int count = in.readLine().trimmed().toInt();
      for (int i = 0; i < count && !in.atEnd(); ++i) {
        const QString entry_line = in.readLine().trimmed();
        static const QRegularExpression re(
            QStringLiteral("^(\\d+)\\s+(\\d+)\\s+\"([^\"]+)\"$"));
        const auto m = re.match(entry_line);
        if (!m.hasMatch()) continue;
        const int dim = m.captured(1).toInt();
        const int phys_tag = m.captured(2).toInt();
        const QString name = m.captured(3);
        const QPair<int, int> key(dim, phys_tag);
        GroupAccum acc;
        acc.name = name;
        acc.dim = dim;
        acc.phys_tag = phys_tag;
        groups_by_key.insert(key, acc);
        group_order.append(key);
      }
    } else if (line == QLatin1String("$Nodes")) {
      manifest.node_count = in.readLine().trimmed().toInt();
      for (int i = 0; i < manifest.node_count && !in.atEnd(); ++i) {
        in.readLine();
      }
    } else if (line == QLatin1String("$Elements")) {
      manifest.element_count = in.readLine().trimmed().toInt();
      for (int i = 0; i < manifest.element_count && !in.atEnd(); ++i) {
        const QString el_line = in.readLine().trimmed();
        const QStringList toks =
            el_line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (toks.size() < 5) continue;
        const int elem_type = toks[1].toInt();
        const int num_tags = toks[2].toInt();
        const int edim = msh2_elem_dim(elem_type);
        if (edim > max_dim) max_dim = edim;
        elem_type_counts[elem_type] = elem_type_counts.value(elem_type) + 1;
        if (num_tags >= 1 && toks.size() >= 3 + num_tags) {
          const int phys_tag = toks[3].toInt();
          const int geom_tag = (num_tags >= 2) ? toks[4].toInt() : phys_tag;
          const QPair<int, int> key(edim, phys_tag);
          auto it = groups_by_key.find(key);
          if (it != groups_by_key.end()) {
            it->element_count++;
            it->geom_entities.insert(geom_tag);
          }
        }
      }
    }
  }

  manifest.mesh_dim = max_dim;
  int dominant_type = -1;
  int dominant_count = -1;
  for (auto it = elem_type_counts.constBegin(); it != elem_type_counts.constEnd();
       ++it) {
    if (msh2_elem_dim(it.key()) != max_dim) continue;
    // MSH 2.2 codes 8–14 are complete second order, 16–19 incomplete.
    const int t = it.key();
    if ((t >= 8 && t <= 14) || (t >= 16 && t <= 19))
      manifest.has_second_order_elements = true;
    if (it.value() > dominant_count) {
      dominant_type = it.key();
      dominant_count = it.value();
    }
  }
  if (dominant_type >= 0) {
    manifest.element_type = msh2_elem_type_name(dominant_type);
  }

  for (const auto& key : group_order) {
    const GroupAccum& acc = groups_by_key.value(key);
    PhysicalGroupEntry entry;
    entry.name = acc.name;
    entry.dim = acc.dim;
    QList<int> tags = acc.geom_entities.values();
    std::sort(tags.begin(), tags.end());
    if (tags.isEmpty()) {
      tags.append(acc.phys_tag);
    }
    entry.tags = tags;
    entry.entity_count = std::max(1, static_cast<int>(tags.size()));
    entry.element_count = acc.element_count;
    if (entry.element_count > 0) {
      manifest.groups.append(entry);
    }
  }

  if (manifest.node_count <= 0 || manifest.element_count <= 0 ||
      manifest.mesh_dim < 1) {
    if (error) {
      *error = QStringLiteral("Parsed mesh is empty or invalid: %1").arg(msh_path);
    }
    return false;
  }

  *out = manifest;
  return true;
}

SpecimenMeshOutcome SpecimenMeshBuilder::build(const SpecimenMeshSpec& spec) {
  SpecimenMeshOutcome out;
  if (spec.output_msh_path.trimmed().isEmpty()) {
    out.error = QStringLiteral("output_msh_path is required.");
    return out;
  }

  QString geo_err;
  const QString geo_text = generate_geo_script(spec, &out, &geo_err);
  if (geo_text.isEmpty()) {
    out.error = geo_err.isEmpty() ? QStringLiteral("Failed to generate .geo script.")
                                  : geo_err;
    return out;
  }

  const QString gmsh_bin = find_gmsh_executable(spec.gmsh_executable);
  if (gmsh_bin.isEmpty()) {
    out.error = QStringLiteral(
        "Gmsh executable not found (install gmsh or set GMP_GMSH_EXECUTABLE).");
    return out;
  }

  const QFileInfo out_info(spec.output_msh_path);
  if (!QDir().mkpath(out_info.absolutePath())) {
    out.error = QStringLiteral("Failed to create output directory: %1")
                    .arg(out_info.absolutePath());
    return out;
  }

  QTemporaryDir temp_dir;
  QString geo_path = spec.geo_output_path.trimmed();
  if (geo_path.isEmpty()) {
    if (!temp_dir.isValid()) {
      out.error = QStringLiteral("Failed to create temporary directory for .geo.");
      return out;
    }
    geo_path = temp_dir.filePath(spec.template_id + QStringLiteral(".geo"));
  } else {
    QDir().mkpath(QFileInfo(geo_path).absolutePath());
  }

  {
    QSaveFile geo_file(geo_path);
    if (!geo_file.open(QIODevice::WriteOnly | QIODevice::Text)) {
      out.error = QStringLiteral("Failed to write .geo file: %1").arg(geo_path);
      return out;
    }
    geo_file.write(geo_text.toUtf8());
    if (!geo_file.commit()) {
      out.error = QStringLiteral("Failed to commit .geo file: %1").arg(geo_path);
      return out;
    }
  }

  QStringList args;
  args << geo_path;
  args << (out.mesh_dim == 3 ? QStringLiteral("-3") : QStringLiteral("-2"));
  args << QStringLiteral("-format") << QStringLiteral("msh2");
  if (spec.elem_order == 2) {
    args << QStringLiteral("-order") << QStringLiteral("2");
  }
  args << QStringLiteral("-o") << out_info.absoluteFilePath();

  QProcess proc;
  proc.setProcessChannelMode(QProcess::MergedChannels);
  proc.start(gmsh_bin, args);
  if (!proc.waitForStarted(10000)) {
    out.error = QStringLiteral("Failed to start gmsh (%1): %2")
                    .arg(gmsh_bin, proc.errorString());
    return out;
  }
  if (!proc.waitForFinished(120000)) {
    proc.kill();
    out.error = QStringLiteral("Gmsh meshing timed out after 120s.");
    return out;
  }

  out.gmsh_log = QString::fromUtf8(proc.readAll());
  if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
    out.error = QStringLiteral("Gmsh exited with code %1:\n%2")
                    .arg(proc.exitCode())
                    .arg(out.gmsh_log.right(1500));
    return out;
  }

  QString parse_err;
  if (!parse_msh2_manifest(out_info.absoluteFilePath(), &out.manifest,
                           &parse_err)) {
    out.error = parse_err;
    return out;
  }

  out.ok = true;
  out.used_gmsh = true;
  out.mesh_path = out_info.absoluteFilePath();
  out.geo_path = spec.geo_output_path.trimmed().isEmpty()
                     ? QString()
                     : QFileInfo(geo_path).absoluteFilePath();
  return out;
}

}  // namespace gmp
