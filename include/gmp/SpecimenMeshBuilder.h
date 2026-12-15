#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <array>

#include "gmp/PhysicalGroupManifest.h"

namespace gmp {

// 参数化标准试样模板元数据（面向中机试验 / GB/T / ASTM / MT2.0）。
struct SpecimenTemplateInfo {
  QString id;              // tensile_dogbone | ct_fracture | compression_cylinder | mt20_notched_plate | tmf_high_temp
  QString display_name;    // 中文展示名
  QString standard;        // GB/T 228.1 / ASTM E8 等
  QString description;
  int default_dim = 3;
  QList<int> supported_dims;
  QStringList default_physical_groups;
  QVariantMap default_geometry;  // SI 单位 (m)
  QStringList capabilities;      // 展示亮点标签
};

// 参数化试样网格生成请求。
struct SpecimenMeshSpec {
  QString template_id = QStringLiteral("tensile_dogbone");
  int dim = 3;                    // 2 或 3
  QVariantMap geometry;           // SI 单位 (m)，缺失键自动回落模板默认值
  double mesh_size = 0.0;         // <= 0 时按试样尺寸自动计算
  double refined_mesh_size = 0.0; // 标距段/裂尖/缺口局部加密尺寸（<= 0 自动）
  int elem_order = 1;             // 1 或 2
  QString output_msh_path;        // 输出 .msh 绝对路径
  QString geo_output_path;        // 可选：保留 .geo 脚本路径，空则写临时目录
  QString gmsh_executable;        // 可选：显式指定 gmsh 可执行文件
};

// 参数化试样网格生成结果（含虚拟传感器锚点与 PhysicalGroupManifest）。
struct SpecimenMeshOutcome {
  bool ok = false;
  QString error;
  QString mesh_path;
  QString geo_path;
  QString gmsh_log;
  bool used_gmsh = false;
  int mesh_dim = 3;
  QString loading_axis = QStringLiteral("z");  // 3D: z, 2D: y
  double cross_section_area = 0.0;             // 有效承载截面积 (m^2)
  double gauge_length = 0.0;                   // 标距长度 (m)
  double total_length = 0.0;                   // 试样总长度/高度 (m)
  double crack_length = 0.0;                   // CT 试样裂纹长度 a (m)
  double specimen_width = 0.0;                 // CT 宽度 W 或板宽 (m)
  double specimen_thickness = 0.0;             // 厚度 B / T (m)
  std::array<double, 3> ext_point_bottom = {0.0, 0.0, 0.0};
  std::array<double, 3> ext_point_top = {0.0, 0.0, 0.0};
  std::array<double, 3> dic_line_start = {0.0, 0.0, 0.0};
  std::array<double, 3> dic_line_end = {0.0, 0.0, 0.0};
  std::array<double, 3> crack_tip = {0.0, 0.0, 0.0};
  QVariantMap resolved_geometry;
  PhysicalGroupManifest manifest;
};

class SpecimenMeshBuilder {
 public:
  static QList<SpecimenTemplateInfo> templates();
  static SpecimenTemplateInfo template_info(const QString& template_id,
                                            bool* found = nullptr);
  static QJsonObject template_to_json(const SpecimenTemplateInfo& info);

  // 查找系统可用 gmsh 可执行文件。
  static QString find_gmsh_executable(const QString& preferred = QString());

  // 生成 OpenCASCADE .geo 脚本（供审计、复现与测试），并填充几何度量与锚点。
  static QString generate_geo_script(const SpecimenMeshSpec& spec,
                                     SpecimenMeshOutcome* metadata,
                                     QString* error = nullptr);

  // 生成试样网格：优先调用 Gmsh (OpenCASCADE 内核) 生成 MSH 2.2，
  // 并解析 $PhysicalNames/$Nodes/$Elements 组装完整 PhysicalGroupManifest。
  static SpecimenMeshOutcome build(const SpecimenMeshSpec& spec);

  // 解析 MSH 2.2 文件，提取物理组、节点/单元计数与 SHA-256 清单。
  static bool parse_msh2_manifest(const QString& msh_path,
                                  PhysicalGroupManifest* out,
                                  QString* error = nullptr);
};

}  // namespace gmp
