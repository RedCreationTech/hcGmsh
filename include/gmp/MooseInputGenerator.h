#pragma once

// v0.2 Stage 3 hc_simulation 过渡层（Q5 批复：逻辑边界先行）。
// MooseInputGenerator：模型树 → MOOSE .i 各块文本 + 生成报告的唯一实现
// 点。输入为纯数据（ProjectModelEntry 清单 + 解析好的上下文值），不依赖
// Qt Widgets/Gmsh/VTK/网络；状态栏/控制台/弹窗等 UI 呈现由 MainWindow
// 负责（经 Output 的警告通道回传）。实现逐字搬运自原 MainWindow 的
// build_*_block 系列（行为冻结红线：G1 项目生成 .i 必须逐字一致）。

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include "gmp/PhysicalGroupManifest.h"
#include "gmp/MooseMappingRegistry.h"
#include "gmp/ProjectStore.h"

namespace gmp {

class MooseInputGenerator {
 public:
  static constexpr auto pressureHistoryProblem =
      "# GMP-ISE generated nodal pressure history\n"
      "[Problem]\n  register_objects_from = GmpContactApp\n"
      "  library_name = libgmp_contact-opt.la\n[]\n";
  struct Input {
    QList<ProjectModelEntry> entries;  // 全部模型条目，保持模型树顺序
    QString displacements;             // [GlobalParams]（档案解析结果注入）
    QString application_profile_id;    // 生成报告用
    bool mapping_registry_loaded = false;
    MooseMappingRegistry mapping{};
    QString mapping_registry_version;  // 生成报告用
    QString input_mode;                // 生成报告用
    QString mesh_path;                 // 生成报告 [Mesh/file] 行
    PhysicalGroupManifest mesh_snapshot;  // 生成报告 Physical Groups 段
    // Reference areas are measured from the active mesh, never trusted from load fields.
    QMap<QString,double> pressure_areas;
    // Empty for uniform volume order. Populated from the active mesh only.
    struct MixedOrder {
      QMap<int, QStringList> blocks;
      QMap<QString, QSet<int>> sides;
      QMap<QString, QStringList> linear_corners;
      // Main, secondary. Populated only for verified MSH interfaces.
      QStringList tie;
      double tie_gap = 0, tie_default_tolerance = 0;
      int tie_nodes = 0, tie_edge_nodes = 0;
      // Changing the tolerance or adjustment changes the nodal map and guards.
      double tie_projection_limit = -1;
      bool tie_projection_adjust = true;
      QSet<quint64> tie_bound, tie_free, tie_shared;
      // A linear corner may also be a quadratic midside node. Classify
      // original MSH connectivity before any solver geometry conversion.
      QSet<quint64> tie_shared_mids;
      // Secondary nodes whose projection is supported by multiple main facets.
      QSet<quint64> tie_seams;
      // Main edges joining non-coplanar facets of a matched folded interface.
      int tie_folds = 0;
      // A nonplanar interface has no single normal or uniform gap. Count only
      // accepted projections with a nonzero initial displacement.
      bool tie_variable_gap = false;
      int tie_offset_nodes = 0;
      double tie_max_distance = 0;
      // Number of main facets on a verified common bilinear surface.
      int tie_bilinear = 0;
      QString tie_shared_selector;
      double tie_nearest_free = 0;
      QString tie_selector; // Covered facets, or secondary nodes for nodal ties.
      // MSH tags stay distinct from zero-based solver indices. Every index
      // used for a nodal equation is independently checked at INITIAL.
      QMap<quint64, QMap<quint64, double>> tie_weights;
      QMap<quint64, int> tie_indices;
      QMap<quint64, QString> tie_points;
      QStringList tie_transform;
      QString tie_adjust_error;
      QSet<QString> tie_adjacent;
      QString error;
    } mixed_order;
    QSet<QString> oriented_surfaces;
    bool chinese_ui = false;  // 警告文案语言（替代 l10n 依赖）
  };

  struct Output {
    QString mesh;  // Optional [Mesh] wrapper with model-owned mesh controls.
    QString functions;
    QString variables;
    QString materials;
    QString bcs;
    QString loads;  // [Kernels]（非 Pressure 载荷）
    QString outputs;
    QString executioner;  // 含 [Preconditioning/ 子文本（若有）
    QString global_params;
    QStringList physics_headers;  // 与 physics_blocks 对齐
    QStringList physics_blocks;
    QString interactions;  // [Contact]
    QString mortar_contact;  // Explicit pressure-dependent contact blocks
    QString tie_constraints;  // Generated [Constraints/gmp_tie_*] blocks
    QString aux_variables;
    QString aux_kernels;
    QString postprocessors;
    QString vector_postprocessors;
    QString times;
    QString times_header;
    QString generation_report;
    QStringList errors;
    QStringList console_warnings;  // 控制台警告（CDP 无 block 等）
    QString status_warning;        // 执行器多 Step 警告（控制台+状态栏双通道）
  };

  static Output generate(const Input& input);

  // 文本工具（W-03b/W-03d/W-03e 幂等 upsert 语义；自 MainWindow 匿名
  // 命名空间搬走，行为不变）。
  static QString upsert_generated_block(const QString& input,
                                        const QString& header,
                                        const QString& block_text);
  static QStringList generated_headers_with_prefix(const QString& input,
                                                   const QString& prefix);
  // MOOSE 值引用规则：含空格的值需单引号包裹（已带引号的原样返回）。
  static QString quote_moose_value_if_needed(const QString& value);

  // W-01b：Section 指派语义（材料 → 体组名解析）。供生成器内部与
  // MainWindow 默认参数通道共用；多组指派经 warnings 上报。
  static QString resolve_assigned_block(const QList<ProjectModelEntry>& entries,
                                        const QString& material_name,
                                        QStringList* warnings = nullptr);
};

}  // namespace gmp
