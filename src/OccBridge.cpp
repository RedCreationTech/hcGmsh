#include "gmp/OccBridge.h"
#include "SketchSections.h"
#include "SketchJunctions.h"
#include "RevolutionSection.h"
#include "SketchSpline.h"
#include <Geom_BSplineCurve.hxx>
#include <NCollection_Array1.hxx>
#include <NCollection_List.hxx>
#include <stdexcept>

#include <GCS.h>
#include <Geo.h>
#include <gmsh.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Check.hxx>
#include <BRepLib.hxx>
#include <BRepClass_FaceClassifier.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <gp_Pln.hxx>
#include <Geom2d_Line.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepOffsetAPI_MakePipe.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GC_MakeSegment.hxx>
#include <Standard_Failure.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Wire.hxx>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <gp_Ax1.hxx>
#include <gp_Ax2.hxx>
#include <gp_Ax3.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>
#include <sstream>
#include <utility>
#include <vector>

#include "gmp/SketchDocument.h"

namespace gmp {

// ---- WS3 内部辅助 (不导出) ----
namespace {

constexpr double kTwoPi = 2.0 * 3.14159265358979323846;
std::atomic<unsigned long long> feature_model_sequence{0};

// 确保 gmsh 已初始化 (与 occ_direct_call_smoke 相同模式)
void ensure_gmsh() {
  if (!gmsh::isInitialized())
    gmsh::initialize();
}

// 单个草图图元 -> OCC edge (草图为 XY 平面, 毫米, 弧度制)
TopoDS_Edge edge_from_entity(const SketchEntity& e) {
  switch (e.type) {
    case SketchEntityType::Line: {
      GC_MakeSegment seg(gp_Pnt(e.p1.x, e.p1.y, 0.0),
                         gp_Pnt(e.p2.x, e.p2.y, 0.0));
      return BRepBuilderAPI_MakeEdge(seg.Value());
    }
    case SketchEntityType::Spline: {
      int n = spline::spans(e);
      NCollection_Array1<gp_Pnt> poles(1, 3 * n + 1);
      NCollection_Array1<double> knots(1, n + 1);
      NCollection_Array1<int> mult(1, n + 1);
      for (int i = 0; i <= 3 * n; ++i)
        poles(i + 1) = gp_Pnt(e.poles[i].x, e.poles[i].y, 0.);
      for (int i = 0; i <= n; ++i) {
        knots(i + 1) = i;
        mult(i + 1) = (i == 0 || i == n) ? 4 : 3;
      }
      Handle(Geom_BSplineCurve) curve =
          new Geom_BSplineCurve(poles, knots, mult, 3);
      return BRepBuilderAPI_MakeEdge(curve);
    }
    case SketchEntityType::Circle: {
      const gp_Circ circ(
          gp_Ax2(gp_Pnt(e.center.x, e.center.y, 0.0), gp_Dir(0.0, 0.0, 1.0)),
          e.radius);
      return BRepBuilderAPI_MakeEdge(circ);
    }
    case SketchEntityType::Arc: {
      const gp_Circ circ(
          gp_Ax2(gp_Pnt(e.center.x, e.center.y, 0.0), gp_Dir(0.0, 0.0, 1.0)),
          e.radius);
      const double span = std::fmod(e.end_angle - e.start_angle, kTwoPi);
      // 首末角重合视为整圆 (closed_loops 中首尾同点的退化环)
      if (std::fabs(span) < 1e-12)
        return BRepBuilderAPI_MakeEdge(circ);
      double a2 = e.end_angle;
      if (a2 <= e.start_angle)
        a2 += kTwoPi;  // 逆时针为正, 归一化使 a2 > a1
      GC_MakeArcOfCircle arc(circ, e.start_angle, a2, Standard_True);
      return BRepBuilderAPI_MakeEdge(arc.Value());
    }
  }
  return TopoDS_Edge();
}

// 一个闭环 (closed_loops 返回的按邻接顺序的图元 id 列表) -> OCC wire
TopoDS_Wire wire_from_loop(const SketchDocument& doc,
                           const std::vector<int>& loop) {
  BRepBuilderAPI_MakeWire mw;
  for (const int id : loop) {
    const SketchEntity* e = doc.entity(id);
    if (!e)
      throw Standard_Failure("internal error: unknown entity id in loop");
    mw.Add(edge_from_entity(*e));
    if (!mw.IsDone())
      throw Standard_Failure("failed to connect profile edges into a wire");
  }
  return mw.Wire();
}

// Each planar loop is built on the same oriented support. Inside=true
// normalizes the wire regardless of the order in which it was drawn.
// Never infer nesting from a chord approximation or a section centroid.
std::vector<TopoDS_Face> faces_from_sketch(const SketchDocument& doc,
                                           QString* error,
                                           QStringList* keys = nullptr,
                                           std::vector<std::vector<int>>* contours = nullptr) {
  const auto loops = doc.closed_loops();
  if (loops.empty()) {
    *error = "no closed profile in sketch";
    return {};
  }
  struct LoopInfo {
    TopoDS_Face face;
    TopoDS_Wire boundary;
    Bnd_Box bounds;
    gp_Pnt witness;
    int depth = 0;
    std::vector<size_t> containers;
  };
  std::vector<LoopInfo> infos(loops.size());
  const gp_Pln plane(gp::XOY());
  constexpr double tolerance = 1.e-7;
  for (size_t i = 0; i < loops.size(); ++i) {
    auto &info = infos[i];
    BRepBuilderAPI_MakeFace maker(plane, wire_from_loop(doc, loops[i]), true);
    if (!maker.IsDone() || !BRepCheck_Analyzer(maker.Face()).IsValid()) {
      *error = QString("第 %1 个闭环无效，请检查自交及闭合位置").arg(i+1);
      return {};
    }
    info.face = maker.Face();
    info.boundary = BRepTools::OuterWire(info.face);
    info.witness = BRep_Tool::Pnt(TopoDS::Vertex(TopExp_Explorer(info.boundary, TopAbs_VERTEX).Current()));
    BRepBndLib::AddOptimal(info.boundary, info.bounds, false, false);
    info.bounds.SetGap(tolerance);
  }
  for (size_t i = 0; i < infos.size(); ++i) {
    for (size_t j = 0; j < i; ++j) {
      auto &a = infos[i], &b = infos[j];
      if (a.bounds.IsOut(b.bounds)) continue;
      // Only disjoint wires can be classified from a single boundary point.
      BRepExtrema_DistShapeShape gap(a.boundary, b.boundary);
      if (!gap.IsDone() || gap.Value() <= tolerance) {
        *error = QString("闭环 %1 与 %2 相交或相切，请在轮廓之间保留间隙").arg(j+1).arg(i+1);
        return {};
      }
      auto classify = [&](LoopInfo &child, size_t parent) {
        auto state = BRepClass_FaceClassifier(infos[parent].face, child.witness, tolerance).State();
        if (state == TopAbs_IN) {
          child.containers.push_back(parent);
          ++child.depth;
        }
        return state == TopAbs_IN || state == TopAbs_OUT;
      };
      if (!classify(a, j) || !classify(b, i)) {
        *error = "无法确定闭环内外关系，请检查轮廓间隙";
        return {};
      }
    }
  }
  std::vector<TopoDS_Face> faces;
  std::vector<int> face_index(infos.size(), -1);
  for (size_t i = 0; i < infos.size(); ++i) {
    if (infos[i].depth % 2 != 0) continue;
    face_index[i] = static_cast<int>(faces.size());
    faces.push_back(infos[i].face);
    if (contours) contours->push_back(loops[i]);
  }
  // Canonical entity sets preserve ownership under dimension changes,
  // traversal reversal and reordering, including a hole within an island.
  auto loopKey = [](std::vector<int> ids) {
    std::sort(ids.begin(), ids.end());
    QStringList tokens;
    for (int id : ids)
      tokens << QString::number(id);
    return tokens.join(',');
  };
  std::vector<QStringList> holes(faces.size());
  // 奇数层 -> 内孔, 加入最近偶数层容器 (孔线框取反向)
  for (size_t i = 0; i < infos.size(); ++i) {
    if (infos[i].depth % 2 == 0) {
      continue;
    }
    int parent = -1;
    for (size_t candidate : infos[i].containers)
      if (infos[candidate].depth == infos[i].depth - 1) {
        if (parent >= 0) {
          *error = "内孔对应多个外轮廓";
          return {};
        }
        parent = int(candidate);
      }
    if (parent < 0 || face_index[parent] < 0) {
      *error = "hole has no unique outer profile";
      return {};
    }
    const auto &hole = infos[i].boundary;
    BRepBuilderAPI_MakeFace adder(faces[face_index[parent]],
                                  TopoDS::Wire(hole.Reversed()));
    if (adder.IsDone()) {
      faces[face_index[parent]] = adder.Face();
      if (contours) {
        auto& ids = (*contours)[face_index[parent]];
        ids.insert(ids.end(), loops[i].begin(), loops[i].end());
      }
      if (keys)
        holes[face_index[parent]].append(loopKey(loops[i]));
    } else {
      *error = "failed to add a profile hole";
      return {};
    }
  }
  if (keys) {
    for (size_t i = 0; i < infos.size(); ++i) {
      if (face_index[i] < 0)
        continue;
      auto& inner = holes[face_index[i]];
      inner.sort();
      keys->append(loopKey(loops[i]) + "|" + inner.join(';'));
    }
  }
  if (faces.empty() && error->isEmpty()) {
    *error = "no valid outer profile found";
  }
  return faces;
}

// 多个特征结果合并: 单个直接返回, 多个打成 Compound
// (importShapes 会把 Compound 里的每个实体各自导入 gmsh)
TopoDS_Shape combine_shapes(const std::vector<TopoDS_Shape>& shapes) {
  if (shapes.empty()) {
    return TopoDS_Shape();
  }
  if (shapes.size() == 1) {
    return shapes.front();
  }
  TopoDS_Compound comp;
  BRep_Builder builder;
  builder.MakeCompound(comp);
  for (const auto& s : shapes) {
    builder.Add(comp, s);
  }
  return comp;
}

// 特征结果收尾: 可选落盘 brep + 临时 brep 回注 gmsh (brew gmsh 的
// importShapes 只认文件路径, 见 occ_direct_call_smoke 的注释)。
// 成功填 ok / gmsh_volume_tag / brep_path, 失败填 error 并返回 false。
bool finalize_feature(const TopoDS_Shape& shape, const QString& brep_out_path,
                      FeatureResult* res) {
  ensure_gmsh();
  const auto stamp =
      std::chrono::steady_clock::now().time_since_epoch().count();
  const auto sequence =
      feature_model_sequence.fetch_add(1, std::memory_order_relaxed);
  const std::string model_name = "gmp_feature_" + std::to_string(stamp) +
                                 "_" + std::to_string(sequence);
  // Gmsh 的 current model 只能按名称恢复；重名时 setCurrent() 会命中
  // 第一个同名模型，导致舞台临时读网格后回到旧特征甚至离散模型。
  gmsh::model::add(model_name);
  gmsh::model::setCurrent(model_name);
  res->gmsh_model_name = QString::fromStdString(model_name);

  // 用户指定路径落盘失败不致命: 仅不回显 brep_path
  if (!brep_out_path.isEmpty() &&
      BRepTools::Write(shape, brep_out_path.toUtf8().constData())) {
    res->brep_path = brep_out_path;
  }

  namespace fs = std::filesystem;
  const fs::path tmp = fs::temp_directory_path() /
                       ("gmp_ws3_feature_" + std::to_string(stamp) + "_" +
                        std::to_string(sequence) + ".brep");
  if (!BRepTools::Write(shape, tmp.string().c_str())) {
    res->error = "failed to serialize shape to brep";
    return false;
  }
  std::vector<std::pair<int, int> > dimTags;
  gmsh::model::occ::importShapes(tmp.string(), dimTags,
                                 /*highestDimOnly=*/true, /*format=*/"brep");
  fs::remove(tmp);
  gmsh::model::occ::synchronize();

  // 收集全部 volume。gmsh_volume_tag 保留首个值以兼容旧项目和单实体
  // 选择逻辑；多轮廓特征必须通过 gmsh_volume_tags 保留完整归属。
  int best_dim = -1;
  int best_tag = 0;
  for (const auto& dt : dimTags) {
    if (dt.first == 3) {
      res->gmsh_volume_tags.push_back(dt.second);
    }
    if (dt.first > best_dim) {
      best_dim = dt.first;
      best_tag = dt.second;
    }
  }
  std::sort(res->gmsh_volume_tags.begin(), res->gmsh_volume_tags.end());
  res->gmsh_volume_tags.erase(
      std::unique(res->gmsh_volume_tags.begin(), res->gmsh_volume_tags.end()),
      res->gmsh_volume_tags.end());
  if (!res->gmsh_volume_tags.empty()) {
    res->gmsh_volume_tag = res->gmsh_volume_tags.front();
  } else {
    res->gmsh_volume_tag = best_tag;
    if (best_tag > 0) {
      res->gmsh_volume_tags.push_back(best_tag);
    }
  }
  res->ok = true;
  return true;
}

QString occ_error(const Standard_Failure& f, const char* prefix) {
  const char* msg = f.GetMessageString();
  QString text = QString::fromUtf8(prefix);
  if (msg && *msg) {
    text += ": ";
    text += QString::fromUtf8(msg);
  }
  return text;
}

// 把 path 草图的全部 Line/Arc 按端点邻接排成单条开链 (按值返回图元)。
// v1 要求 path 恰好是一条连通链: 不支持分支、多条独立链, 也不支持整圆。
bool order_path_chain(const SketchDocument& path,
                      std::vector<SketchEntity>* chain, QString* error) {
  // entities() 按值返回, 先拷贝持有
  std::vector<SketchEntity> pool = path.profile_entities();
  for (const auto& e : pool) {
    if (e.type == SketchEntityType::Circle) {
      *error = "path sketch: full circles are not supported in v1";
      return false;
    }
  }
  if (pool.empty()) {
    *error = "path sketch is empty";
    return false;
  }

  constexpr double kTol = 1e-6;
  // 注意: 不能命名 near/far, Windows 头文件把它们定义为空的宏 (MSVC 编译炸)
  auto points_near = [](const SketchPoint2d& a, const SketchPoint2d& b) {
    return std::hypot(a.x - b.x, a.y - b.y) <= kTol;
  };

  chain->push_back(pool.front());
  pool.erase(pool.begin());
  bool grew = true;
  while (grew && !pool.empty()) {
    grew = false;
    SketchPoint2d head, tail;
    SketchDocument::point_at_role(chain->front(), SketchPointRole::Start, &head);
    SketchDocument::point_at_role(chain->back(), SketchPointRole::End, &tail);
    for (size_t i = 0; i < pool.size(); ++i) {
      SketchPoint2d s, t;
      SketchDocument::point_at_role(pool[i], SketchPointRole::Start, &s);
      SketchDocument::point_at_role(pool[i], SketchPointRole::End, &t);
      if (points_near(s, tail)) {
        chain->push_back(pool[i]);
      } else if (points_near(t, head)) {
        chain->insert(chain->begin(), pool[i]);
      } else {
        continue;
      }
      pool.erase(pool.begin() + static_cast<long>(i));
      grew = true;
      break;
    }
  }
  if (!pool.empty()) {
    *error = "path sketch must be a single connected chain of lines/arcs";
    return false;
  }
  return true;
}

}  // namespace

bool occ_direct_call_smoke() {
  try {
    if (!gmsh::isInitialized())
      gmsh::initialize();
    gmsh::model::add("occ_smoke");

    // 两个不同尺寸的圆截面 (z=0 处 R=10, z=30 处 R=5)
    const gp_Ax2 ax1(gp_Pnt(0., 0., 0.), gp_Dir(0., 0., 1.));
    const gp_Ax2 ax2(gp_Pnt(0., 0., 30.), gp_Dir(0., 0., 1.));
    const TopoDS_Edge e1 = BRepBuilderAPI_MakeEdge(gp_Circ(ax1, 10.));
    const TopoDS_Edge e2 = BRepBuilderAPI_MakeEdge(gp_Circ(ax2, 5.));
    const TopoDS_Wire w1 = BRepBuilderAPI_MakeWire(e1);
    const TopoDS_Wire w2 = BRepBuilderAPI_MakeWire(e2);

    // OCC 直调: 实体 loft
    BRepOffsetAPI_ThruSections thru(/*isSolid=*/Standard_True,
                                    /*ruled=*/Standard_False);
    thru.AddWire(w1);
    thru.AddWire(w2);
    thru.Build();
    if (!thru.IsDone())
      return false;

    // 转 BREP 字符串
    std::stringstream brep;
    BRepTools::Write(thru.Shape(), brep);

    // 回注 gmsh OCC 内核。brew gmsh 4.15 的 importShapes 只接受文件路径
    // (直接传 BREP 内容字符串会报 "File ... does not exist"),
    // 因此将 BREP 字符串落盘为临时文件再导入, 导入后删除。
    namespace fs = std::filesystem;
    const fs::path tmp =
        fs::temp_directory_path() / "gmp_ws0_occ_smoke.brep";
    {
      std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
      out << brep.str();
    }
    std::vector<std::pair<int, int> > dimTags;
    gmsh::model::occ::importShapes(tmp.string(), dimTags,
                                   /*highestDimOnly=*/true, /*format=*/"brep");
    fs::remove(tmp);
    gmsh::model::occ::synchronize();

    int volumes = 0;
    for (const auto& dt : dimTags) {
      if (dt.first == 3)
        ++volumes;
    }
    return volumes >= 1;
  } catch (...) {
    return false;
  }
}

bool planegcs_smoke() {
  try {
    // 最小约束系统: 两点 + 一条线段 + 一个 P2P 距离约束
    double p1x = 0., p1y = 0., p2x = 7., p2y = 1.;
    double dist = 10.;
    GCS::Point p1(&p1x, &p1y);
    GCS::Point p2(&p2x, &p2y);
    GCS::Line line;
    line.p1 = p1;
    line.p2 = p2;

    GCS::System sys;
    sys.addConstraintP2PDistance(line.p1, line.p2, &dist);

    std::vector<double*> params = {&p1x, &p1y, &p2x, &p2y};
    sys.declareUnknowns(params);
    sys.initSolution();
    const int ret = sys.solve();
    if (ret != GCS::Success && ret != GCS::Converged)
      return false;
    // planegcs 的 solve 在内部参数副本上迭代, 必须 applySolution()
    // 才能把解写回调用方传入的参数内存
    sys.applySolution();

    // 校验求解结果确实满足距离约束
    const double dx = p2x - p1x, dy = p2y - p1y;
    const double actual = std::sqrt(dx * dx + dy * dy);
    return std::fabs(actual - dist) < 1e-6;
  } catch (...) {
    return false;
  }
}

// ---- WS3: 草图特征操作 ----

FeatureResult point_feature(double x, double y, double z, const QString& path) {
  FeatureResult result;
  try {
    finalize_feature(BRepBuilderAPI_MakeVertex(gp_Pnt(x, y, z)).Shape(), path,
                     &result);
    result.gmsh_volume_tag = 0;
    result.gmsh_volume_tags.clear();
  } catch (const Standard_Failure& f) {
    result.error = occ_error(f, "无法创建点");
  } catch (const std::exception& e) {
    result.error = QString::fromUtf8(e.what());
  }
  return result;
}

// The embedded path lies on XY. The next sketch is drawn in the plane
// normal to the actual tangent at the path's first vertex.
static std::vector<TopoDS_Shape> sweep_pieces(const std::vector<TopoDS_Shape>& sections,
                                               const SketchDocument& path, QString& error) {
  std::vector<SketchEntity> chain;
  if (!order_path_chain(path, &chain, &error)) return {};
  BRepBuilderAPI_MakeWire wire;
  for (const auto& e : chain) {
    wire.Add(edge_from_entity(e));
    if (!wire.IsDone()) {
      error = "无法连接扫掠路径";
      return {};
    }
  }
  BRepAdaptor_Curve first(edge_from_entity(chain.front()));
  gp_Pnt origin;
  gp_Vec tangent;
  first.D1(first.FirstParameter(), origin, tangent);
  gp_Trsf move;
  move.SetDisplacement(gp_Ax3(),
                       gp_Ax3(origin, gp_Dir(tangent), gp_Dir(0, 0, 1)));
  std::vector<TopoDS_Shape> pieces;
  for (const auto& section : sections) {
    BRepOffsetAPI_MakePipe pipe(
        wire.Wire(), BRepBuilderAPI_Transform(section, move, true).Shape());
    if (!pipe.IsDone() || !BRepCheck_Analyzer(pipe.Shape()).IsValid()) {
      error = "请检查扫掠路径的连续性和截面尺寸";
      return {};
    }
    pieces.push_back(pipe.Shape());
  }
  return pieces;
}

FeatureResult sweep_section(const SketchDocument& profile,
                            const SketchDocument& path, bool solid,
                            const QString& brep) {
  FeatureResult result;
  try {
    std::vector<TopoDS_Shape> sections;
    if (solid) {
      for (const auto& f : faces_from_sketch(profile, &result.error))
        sections.push_back(f);
    } else {
      for (const auto& e : profile.profile_entities())
        sections.push_back(edge_from_entity(e));
    }
    const auto pieces = sweep_pieces(sections, path, result.error);
    if (!pieces.empty())
      finalize_feature(combine_shapes(pieces), brep, &result);
    if (!solid) {
      result.gmsh_volume_tag = 0;
      result.gmsh_volume_tags.clear();
    }
  } catch (const Standard_Failure& f) {
    result.error = occ_error(f, "无法扫掠");
  } catch (const std::exception& e) {
    result.error = QString::fromUtf8(e.what());
  }
  return result;
}

std::vector<TopoDS_Shape> sketch_sections(const SketchDocument& doc, bool shell) {
  std::vector<TopoDS_Shape> sections;
  if (shell) {
    for (const auto& edge : doc.profile_entities()) sections.push_back(edge_from_entity(edge));
  } else {
    QString error;
    for (const auto& face : faces_from_sketch(doc, &error)) sections.push_back(face);
    if (sections.empty()) throw std::runtime_error(error.toStdString());
  }
  return sections;
}

static gp_Ax1 sketch_axis(const SketchDocument& doc, int axis_id) {
  const int selected = doc.resolve_axis(axis_id);
  if (selected < 0) throw std::invalid_argument("请重新选择草图中的旋转轴");
  const auto* line = doc.entity(selected);
  if (!line) return gp_Ax1(gp_Pnt(), gp_Dir(0, 1, 0));
  const double x = line->p2.x - line->p1.x, y = line->p2.y - line->p1.y;
  if (line->type != SketchEntityType::Line || !(std::hypot(x, y) > 1e-6))
    throw std::invalid_argument("旋转轴必须是一条非零直线");
  return gp_Ax1(gp_Pnt(line->p1.x, line->p1.y, 0), gp_Dir(x, y, 0));
}

// Join edges before sweeping. A single tilt about the length centroid
// keeps adjacent faces sewn even when individual edges were drawn backwards.
std::vector<std::vector<int>> shell_chains(const SketchDocument& doc) {
  for (const auto& junction : sketch_junctions(doc))
    if (junction.degree > 2)
      throw std::invalid_argument("旋转壳截面不能有分支");
  auto remaining = doc.profile_entities();
  std::vector<std::vector<int>> chains;
  while (!remaining.empty()) {
    const auto seed = remaining.front();
    remaining.erase(remaining.begin());
    chains.push_back({seed.id});
    auto& ids = chains.back();
    SketchPoint2d head, tail;
    if (!SketchDocument::point_at_role(seed, SketchPointRole::Start, &head) ||
        !SketchDocument::point_at_role(seed, SketchPointRole::End, &tail)) continue;
    auto same = [](SketchPoint2d a, SketchPoint2d b) {
      return std::hypot(a.x-b.x, a.y-b.y) <= 1.e-6;
    };
    while (!same(head, tail)) {
      auto it = std::find_if(remaining.begin(), remaining.end(), [&](const auto& edge) {
        SketchPoint2d a, b;
        if (!SketchDocument::point_at_role(edge, SketchPointRole::Start, &a) ||
            !SketchDocument::point_at_role(edge, SketchPointRole::End, &b)) return false;
        if (same(a, tail) || same(b, tail)) {
          tail = same(a, tail) ? b : a;
          ids.push_back(edge.id);
        } else if (same(a, head) || same(b, head)) {
          head = same(a, head) ? b : a;
          ids.insert(ids.begin(), edge.id);
        } else return false;
        return true;
      });
      if (it == remaining.end()) break;
      remaining.erase(it);
    }
  }
  return chains;
}

std::vector<TopoDS_Shape> revolution_profiles(const SketchDocument& doc, bool shell) {
  if (!shell) return sketch_sections(doc, false);
  std::vector<TopoDS_Shape> result;
  for (const auto& chain : shell_chains(doc))
    result.push_back(wire_from_loop(doc, chain));
  return result;
}

FeatureResult section_sketch(const SketchDocument& doc, const QString& shape,
                             const QString& operation, double amount,
                             const QString& path, int axis_id, RevolutionPitch pitch) {
  FeatureResult result;
  try {
    std::vector<TopoDS_Shape> pieces;
    if (shape == "Shell" && operation == "Planar") {
      for (const auto& face : faces_from_sketch(doc, &result.error))
        pieces.push_back(face);
    } else if (shape == "Shell" && operation == "Revolve") {
      const auto axis = sketch_axis(doc, axis_id);
      for (const auto& wire : revolution_profiles(doc, true)) {
        auto shell = revolve_section(wire, amount, axis, pitch);
        if (shell.IsNull() || !TopExp_Explorer(shell, TopAbs_FACE).More() ||
            TopExp_Explorer(shell, TopAbs_SOLID).More())
          throw std::invalid_argument("旋转壳截面不可跨轴或退化为线");
        pieces.push_back(shell);
      }
      if (pieces.size() > 1 && !BRepAlgoAPI_Check(combine_shapes(pieces)).IsValid())
        throw std::invalid_argument("旋转壳面相交");
    } else {
      for (const auto& entity : doc.profile_entities()) {
        const auto edge = edge_from_entity(entity);
        if (operation == "Extrude")
          pieces.push_back(
              BRepPrimAPI_MakePrism(edge, gp_Vec(0, 0, amount)).Shape());
        else if (operation == "Revolve")
          pieces.push_back(
              BRepPrimAPI_MakeRevol(edge, sketch_axis(doc, axis_id),
                                    amount * kTwoPi / 360.)
                  .Shape());
        else
          pieces.push_back(edge);
      }
    }
    if (!pieces.empty()) {
      finalize_feature(combine_shapes(pieces), path, &result);
      result.gmsh_volume_tags.clear();
      result.gmsh_volume_tag = 0;
    }
  } catch (const Standard_Failure& f) {
    result.error = occ_error(f, "无法生成截面");
  } catch (const std::exception& e) {
    result.error = QString::fromUtf8(e.what());
  }
  return result;
}

static RevolutionSection section_frame(const TopoDS_Shape& face, const gp_Ax1& axis) {
  GProp_GProps area;
  if (face.ShapeType() == TopAbs_WIRE)
    BRepGProp::LinearProperties(face, area);
  else
    BRepGProp::SurfaceProperties(face, area);
  const gp_Pnt center = area.CentreOfMass();
  const gp_Vec direction(axis.Direction());
  const double axial = gp_Vec(axis.Location(), center).Dot(direction);
  const auto foot = axis.Location().Translated(direction * axial);
  const gp_Vec radial(foot, center);
  const double radius = radial.Magnitude();
  if (radius <= 1e-7)
    throw std::invalid_argument("螺旋截面中心过于接近旋转轴");
  return {center, radial};
}

std::vector<RevolutionContour> revolution_contours(const SketchDocument& doc, int axisId, bool shell) {
  try {
    const auto axis = sketch_axis(doc, axisId);
    if (shell) {
      std::vector<RevolutionContour> lines;
      for (const auto& ids : shell_chains(doc))
        lines.push_back({section_frame(wire_from_loop(doc, ids), axis), ids, {}, {}});
      return lines;
    }
    QString error;
    std::vector<std::vector<int>> groups;
    const auto faces = faces_from_sketch(doc, &error, nullptr, &groups);
    std::vector<RevolutionContour> result;
    for (size_t i = 0; i < faces.size(); ++i) {
      const auto &face = faces[i];
      result.push_back({section_frame(face, axis), std::move(groups[i]), {}, {}});
      auto &region = result.back();
      // Tessellate the trimmed face locally once per dialog. Reuse the
      // connectivity as the user changes pitch or flips either direction.
      Bnd_Box bounds;
      BRepBndLib::AddOptimal(face, bounds, false, false);
      BRepMesh_IncrementalMesh mesh(face, std::max(1.e-6,
          bounds.CornerMin().Distance(bounds.CornerMax()) * .00025), false, .12);
      TopLoc_Location loc;
      auto poly = BRep_Tool::Triangulation(face, loc);
      if (poly.IsNull()) continue;
      for (int k = 1; k <= poly->NbNodes(); ++k)
        region.vertices.push_back(poly->Node(k).Transformed(loc.Transformation()));
      for (int k = 1; k <= poly->NbTriangles(); ++k) {
        int a, b, c;
        poly->Triangle(k).Get(a, b, c);
        region.triangles.push_back({a-1, b-1, c-1});
      }
    }
    return result;
  } catch (const Standard_Failure&) {
    return {};
  } catch (const std::exception&) {
    return {};
  }
}

// A line in the unwrapped cylinder gives a helical spine through the
// section centroid. The Frenet frame rotates about the axis at constant
// advance. Reversing rotation must not reverse the chosen axial travel.
static TopoDS_Shape screw_shape(const TopoDS_Shape& face, const gp_Ax1& axis,
                                double angle_deg, RevolutionPitch pitch) {
  const auto initial = section_frame(face, axis);
  const gp_Vec direction(axis.Direction());
  const auto radial = initial.radial;
  const auto foot = initial.center.Translated(-radial);
  const double radius = radial.Magnitude();
  const double sign = angle_deg < 0 ? -1. : 1.;
  const double theta = std::abs(angle_deg) * kTwoPi / 360.;
  const double rise = pitch.advance / kTwoPi;
  const gp_Ax3 frame(foot, gp_Dir(direction * sign), gp_Dir(radial));
  Handle(Geom_CylindricalSurface) cylinder = new Geom_CylindricalSurface(frame, radius);
  Handle(Geom2d_Line) uv = new Geom2d_Line(gp_Pnt2d(0, 0), gp_Dir2d(1, sign * rise));
  auto edge = BRepBuilderAPI_MakeEdge(uv, cylinder, 0., theta * std::hypot(1., rise)).Edge();
  if (!BRepLib::BuildCurve3d(edge, 1.e-9, GeomAbs_C2, 14, 1000))
    throw std::invalid_argument("无法生成螺旋路径，请检查螺距和转角");
  const auto spine = BRepBuilderAPI_MakeWire(edge).Wire();
  TopoDS_Shape section = face;
  if (pitch.normal) {
    section = BRepBuilderAPI_Transform(face, initial.tilt(sign * pitch.advance), true).Shape();
  }
  BRepOffsetAPI_MakePipe pipe(spine, section, GeomFill_IsFrenet);
  if (!pipe.IsDone() || pipe.Shape().IsNull() ||
      !BRepCheck_Analyzer(pipe.Shape()).IsValid() || !BRepAlgoAPI_Check(pipe.Shape()).IsValid())
    throw std::invalid_argument("螺旋几何无效或自交，请检查截面与相邻圈间距");
  return pipe.Shape();
}

TopoDS_Shape revolve_section(const TopoDS_Shape& face, double angle_deg,
                                const gp_Ax1& axis, RevolutionPitch pitch) {
  // Measure signed distances in the axis frame. Projecting the world
  // bounding box would reject valid curved profiles near an oblique axis.
  const auto& d = axis.Direction();
  gp_Trsf local;
  local.SetTransformation(gp_Ax3(axis.Location(), gp_Dir(0, 0, 1), gp_Dir(d.Y(), -d.X(), 0)));
  Bnd_Box bounds;
  BRepBndLib::AddOptimal(BRepBuilderAPI_Transform(face, local).Shape(), bounds, false, false);
  if (bounds.CornerMin().X() < -1e-7 && bounds.CornerMax().X() > 1e-7)
    return {};
  if (pitch.advance != 0.) {
    if (bounds.CornerMin().X() <= 1.e-7 && bounds.CornerMax().X() >= -1.e-7)
      throw std::invalid_argument("带螺距旋转的截面不能接触旋转轴");
    if (std::abs(angle_deg) >= 360. && (pitch.normal || face.ShapeType() == TopAbs_WIRE) &&
        bounds.CornerMax().Y() - bounds.CornerMin().Y() >= std::abs(pitch.advance))
      throw std::invalid_argument("法向扫掠或旋转壳的螺距应大于截面轴向高度");
    if (std::abs(angle_deg) >= 360. && !pitch.normal &&
        bounds.CornerMax().Y() - bounds.CornerMin().Y() >= std::abs(pitch.advance)) {
      gp_Trsf shift;
      shift.SetTranslation(gp_Vec(axis.Direction()) * pitch.advance);
      BRepAlgoAPI_Common overlap(face, BRepBuilderAPI_Transform(face, shift, true).Shape());
      if (!overlap.IsDone() || TopExp_Explorer(overlap.Shape(), TopAbs_FACE).More())
        throw std::invalid_argument("螺距过小，相邻圈的截面重叠");
    }
    return screw_shape(face, axis, angle_deg, pitch);
  }
  BRepPrimAPI_MakeRevol rev(face, axis, angle_deg * kTwoPi / 360.);
  rev.Build();
  if (!rev.IsDone() || !BRepCheck_Analyzer(rev.Shape()).IsValid())
    return {};
  return rev.Shape();
}

QStringList profile_cell_keys(const SketchDocument& doc, const QString& operation,
                              double distance, const QString& brep_path,
                              const SketchDocument* path, int axis_id, RevolutionPitch pitch) {
  QString error;
  QStringList keys;
  const auto faces = faces_from_sketch(doc, &error, &keys);
  BRep_Builder builder;
  TopoDS_Shape saved;
  if (faces.empty() || keys.size() != int(faces.size()) ||
      !BRepTools::Read(saved, brep_path.toUtf8().constData(), builder))
    return {};
  TopTools_IndexedMapOfShape cells;
  TopExp::MapShapes(saved, TopAbs_SOLID, cells);
  if (cells.Extent() != keys.size())
    return {};
  auto volume = [](const TopoDS_Shape& body) {
    GProp_GProps props;
    BRepGProp::VolumeProperties(body, props);
    return props.Mass();
  };
  // The BREP and physical group list use the same cell order. Match each
  // saved solid to its reconstructed geometry, never to a nearest centroid. Two
  // concentric cells may even have identical centroids and volumes.
  // Boolean preparation may add p-curves to the input solids. Preserve
  // the imported BREP for subsequent feature identity checks.
  auto commonVolume = [&](const TopoDS_Shape& a, const TopoDS_Shape& b) {
    NCollection_List<TopoDS_Shape> left, right;
    left.Append(a);
    right.Append(b);
    BRepAlgoAPI_Common op;
    op.SetArguments(left);
    op.SetTools(right);
    op.SetNonDestructive(true);
    op.Build();
    return op.IsDone() ? volume(op.Shape()) : -1.;
  };
  std::vector<Bnd_Box> bounds(cells.Extent());
  for (int i = 1; i <= cells.Extent(); ++i) {
    BRepBndLib::Add(cells(i), bounds[i - 1]);
    for (int j = 1; j < i; ++j) {
      if (bounds[i - 1].IsOut(bounds[j - 1]))
        continue;
      const double overlap = commonVolume(cells(i), cells(j));
      if (overlap < 0 || overlap > 1e-9)
        return {};
    }
  }
  QStringList ordered;
  for (int i = 0; i < keys.size(); ++i)
    ordered.append(QString());
  std::vector<TopoDS_Shape> pipes;
  if (operation == "Sweep") {
    if (!path)
      return {};
    const std::vector<TopoDS_Shape> sections(faces.begin(), faces.end());
    pipes = sweep_pieces(sections, *path, error);
    if (pipes.size() != faces.size())
      return {};
  }
  for (int k = 0; k < keys.size(); ++k) {
    TopoDS_Shape body;
    if (operation == "Sweep")
      body = pipes[k];
    else if (operation == "Revolve")
      body = revolve_section(faces[k], distance, sketch_axis(doc, axis_id), pitch);
    else if (operation == "Extrude") {
      BRepPrimAPI_MakePrism prism(faces[k], gp_Vec(0, 0, distance));
      if (prism.IsDone())
        body = prism.Shape();
    }
    if (body.IsNull())
      return {};
    const double expected = volume(body);
    if (!(expected > 1e-9))
      return {};
    const double tolerance = expected * 1e-7;
    Bnd_Box box;
    BRepBndLib::Add(body, box);
    int found = -1;
    for (int i = 1; i <= cells.Extent(); ++i) {
      if (box.IsOut(bounds[i - 1]) ||
          std::abs(volume(cells(i)) - expected) > tolerance)
        continue;
      // Coincident toroidal seams can produce an empty Boolean common.
      // Compare complete, individually serialized solids at the same BREP
      // precision first. Never infer ownership from equal volumes alone.
      bool identical = false;
      if (operation == "Revolve") {
        std::stringstream stream;
        BRepTools::Write(body, stream);
        TopoDS_Shape roundTrip;
        BRepTools::Read(roundTrip, stream, builder);
        if (!roundTrip.IsNull()) {
          // A compound freezes its children. Normalize only that ownership
          // flag on the detached copy, keeping orientation and location.
          roundTrip.Free(cells(i).Free());
          std::ostringstream left, right;
          BRepTools::Write(cells(i), left);
          BRepTools::Write(roundTrip, right);
          identical = left.good() && right.good() && !left.str().empty() && left.str() == right.str();
        }
      }
      if (!identical) {
        const double common = commonVolume(cells(i), body);
        if (common < 0)
          return {};
        if (std::abs(common - expected) > tolerance)
          continue;
      }
      if (found >= 0 || !ordered[i - 1].isEmpty())
        return {};
      found = i - 1;
    }
    if (found < 0)
      return {};
    ordered[found] = keys[k];
  }
  return ordered;
}

FeatureResult extrude_sketch(const SketchDocument& doc, double distance,
                             const QString& brep_out_path) {
  FeatureResult res;
  try {
    if (distance == 0.0) {
      res.error = "extrusion distance must be non-zero";
      return res;
    }
    QString err;
    const auto faces = faces_from_sketch(doc, &err);
    if (faces.empty()) {
      res.error = err;
      return res;
    }
    // 沿 +Z 拉伸; 负值自动反向。每个闭环轮廓各自成体, 多体合并 Compound
    std::vector<TopoDS_Shape> solids;
    for (const auto& f : faces) {
      BRepPrimAPI_MakePrism prism(f, gp_Vec(0.0, 0.0, distance));
      prism.Build();
      if (!prism.IsDone()) {
        res.error = "extrude failed (invalid prism)";
        return res;
      }
      solids.push_back(prism.Shape());
    }
    finalize_feature(combine_shapes(solids), brep_out_path, &res);
  } catch (const Standard_Failure& f) {
    res.error = occ_error(f, "extrude failed");
  } catch (const std::exception& e) {
    res.error = QString::fromUtf8(e.what());
  }
  return res;
}

FeatureResult revolve_sketch(const SketchDocument& doc, double angle_deg,
                             const QString& brep_out_path, int axis_id, RevolutionPitch pitch) {
  FeatureResult res;
  try {
    if (!std::isfinite(angle_deg) || std::abs(angle_deg) < 1.e-6 || std::abs(angle_deg) > 36000. ||
        !std::isfinite(pitch.advance) || std::abs(pitch.advance) > 1.e9 ||
        (pitch.advance == 0. && (std::abs(angle_deg) > 360. || pitch.normal))) {
      res.error = "请检查转角与螺距设置";
      return res;
    }
    QString err;
    const auto faces = faces_from_sketch(doc, &err);
    if (faces.empty()) {
      res.error = err;
      return res;
    }
    const auto axis = sketch_axis(doc, axis_id);
    std::vector<TopoDS_Shape> solids;
    for (const auto& f : faces) {
      auto solid = revolve_section(f, angle_deg, axis, pitch);
      if (solid.IsNull()) {
        res.error = "旋转轮廓不能跨过旋转轴，请检查截面和旋转角度";
        return res;
      }
      solids.push_back(solid);
    }
    auto body = combine_shapes(solids);
    if (pitch.advance && solids.size() > 1 && !BRepAlgoAPI_Check(body).IsValid())
      throw std::invalid_argument("多个螺旋体相交");
    finalize_feature(body, brep_out_path, &res);
  } catch (const Standard_Failure& f) {
    // 轮廓与旋转轴相交时 OCC 通常在此抛异常
    res.error = occ_error(
        f, "revolve failed (profile must not cross the rotation axis)");
  } catch (const std::exception& e) {
    res.error = QString::fromUtf8(e.what());
  }
  return res;
}

FeatureResult loft_sketches(
    const std::vector<std::pair<const SketchDocument*, double>>& sections,
    bool solid, const QString& brep_out_path) {
  FeatureResult res;
  try {
    if (sections.size() < 2) {
      res.error = "loft needs at least two sections";
      return res;
    }
    BRepOffsetAPI_ThruSections thru(/*isSolid=*/solid ? Standard_True
                                                      : Standard_False,
                                    /*ruled=*/Standard_False);
    int index = 0;
    for (const auto& [doc, z_offset] : sections) {
      ++index;
      if (!doc) {
        res.error = QString("loft section %1 is null").arg(index);
        return res;
      }
      const auto loops = doc->closed_loops();
      if (loops.empty()) {
        res.error = QString("loft section %1: no closed profile").arg(index);
        return res;
      }
      // v1 限制: 放样每个截面只取第一个闭环 (多闭环截面间的配对规则暂不支持)
      TopoDS_Wire wire = wire_from_loop(*doc, loops.front());
      if (z_offset != 0.0) {
        gp_Trsf lift;
        lift.SetTranslation(gp_Vec(0.0, 0.0, z_offset));
        BRepBuilderAPI_Transform xform(wire, lift, /*Copy=*/Standard_True);
        wire = TopoDS::Wire(xform.Shape());
      }
      thru.AddWire(wire);
    }
    thru.Build();
    if (!thru.IsDone()) {
      res.error = "loft failed (ThruSections did not converge)";
      return res;
    }
    finalize_feature(thru.Shape(), brep_out_path, &res);
  } catch (const Standard_Failure& f) {
    res.error = occ_error(f, "loft failed");
  } catch (const std::exception& e) {
    res.error = QString::fromUtf8(e.what());
  }
  return res;
}

FeatureResult sweep_sketch(const SketchDocument& profile,
                           const SketchDocument& path,
                           const QString& brep_out_path) {
  FeatureResult res;
  try {
    QString err;
    const auto faces = faces_from_sketch(profile, &err);
    if (faces.empty()) {
      res.error = err;
      return res;
    }
    std::vector<SketchEntity> chain;
    if (!order_path_chain(path, &chain, &err)) {
      res.error = err;
      return res;
    }
    BRepBuilderAPI_MakeWire mw;
    for (const SketchEntity& e : chain) {
      mw.Add(edge_from_entity(e));
      if (!mw.IsDone()) {
        res.error = "failed to connect path edges into a wire";
        return res;
      }
    }
    // 每个轮廓面各自沿路径扫掠, 多体合并
    std::vector<TopoDS_Shape> solids;
    for (const auto& f : faces) {
      BRepOffsetAPI_MakePipe pipe(mw.Wire(), f);
      pipe.Build();
      if (!pipe.IsDone()) {
        res.error = "sweep failed (invalid pipe)";
        return res;
      }
      solids.push_back(pipe.Shape());
    }
    finalize_feature(combine_shapes(solids), brep_out_path, &res);
  } catch (const Standard_Failure& f) {
    res.error = occ_error(f, "sweep failed");
  } catch (const std::exception& e) {
    res.error = QString::fromUtf8(e.what());
  }
  return res;
}

} // namespace gmp

namespace gmp {

bool mesh_current_model(const QString& msh_out_path, QString* error) {
  ensure_gmsh();
  if (error) {
    error->clear();
  }

  // 每次自动剖分都从干净的网格状态开始。generate() 抛出异常时 Gmsh
  // 可能已经留下部分 1D/2D 单元；直接重试会把残留继续参与剖分，最终表现为
  // 大量自相交边和无休止的 "Splitting those edges and trying again"。
  auto clear_mesh = []() {
    gmsh::model::mesh::clear();
  };

  try {
    clear_mesh();
  } catch (const std::exception& e) {
    if (error) {
      *error = QString("Failed to reset the existing mesh: %1")
                   .arg(QString::fromUtf8(e.what()));
    }
    return false;
  }

  // 壳/面几何直接生成 2D；只有存在体时才先生成 3D。
  std::vector<std::pair<int, int>> volumes;
  try {
    gmsh::model::getEntities(volumes, 3);
  } catch (const std::exception& e) {
    if (error) {
      *error = QString("Failed to inspect the current geometry: %1")
                   .arg(QString::fromUtf8(e.what()));
    }
    return false;
  }
  const int target_dimension = volumes.empty() ? 2 : 3;

  bool meshed = false;
  QString primary_error;
  try {
    gmsh::model::mesh::generate(target_dimension);
    meshed = true;
  } catch (const std::exception& e) {
    primary_error = QString::fromUtf8(e.what());

    // 无论是否回退，都必须丢弃本次失败留下的部分网格。
    try {
      clear_mesh();
    } catch (const std::exception& clear_error) {
      if (error) {
        *error = QString("%1; failed to clear the partial mesh: %2")
                     .arg(primary_error, QString::fromUtf8(clear_error.what()));
      }
      return false;
    }

    // generate(3) 本身包含 1D/2D 剖分。若错误已经明确发生在周期面或
    // 低维网格，再调用 generate(2) 只会重复同一失败路径；此时快速失败，
    // 让用户修正几何/周期约束。其他纯 3D 算法错误仍允许降级显示表面网格。
    const QString lower_error = primary_error.toLower();
    const bool low_dimension_failure =
        lower_error.contains("periodic surface") ||
        lower_error.contains("intersections in the 1d mesh") ||
        lower_error.contains("1d mesh") || lower_error.contains("2d mesh");
    const bool may_fallback_to_surface =
        target_dimension == 3 && !low_dimension_failure;

    if (may_fallback_to_surface) {
      try {
        gmsh::model::mesh::generate(2);
        meshed = true;
      } catch (const std::exception& fallback_error) {
        try {
          clear_mesh();
        } catch (...) {
          // 保留两个剖分错误；下一次调用还会在入口再次尝试清理。
        }
        if (error) {
          *error = QString("3D mesh failed: %1; 2D fallback failed: %2")
                       .arg(primary_error,
                            QString::fromUtf8(fallback_error.what()));
        }
      }
    } else if (error) {
      *error = low_dimension_failure
                   ? QString("%1; partial mesh cleared and repeated 2D "
                             "fallback skipped")
                         .arg(primary_error)
                   : primary_error;
    }
  }
  if (!meshed) {
    return false;
  }
  try {
    gmsh::write(msh_out_path.toStdString());
  } catch (const std::exception& e) {
    if (error) {
      *error = QString::fromUtf8(e.what());
    }
    return false;
  }
  return true;
}

} // namespace gmp
