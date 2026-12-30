#include "gmp/IconFactory.h"

#include <QApplication>
#include <QDebug>
#include <QHash>
#include <QPainter>
#include <QPalette>
#include <QSet>
#include <QWidget>

#include "QtAwesome.h"

namespace gmp::icons {

namespace {

fa::QtAwesome* g_awesome = nullptr;
QSet<QString> g_warned_keys;

// "另存为"图标：软盘 + 右下角加号角标（区别于树节点草图的 pen-to-square）。
class SaveAsPainter : public fa::QtAwesomeIconPainter {
 public:
  void paint(fa::QtAwesome* awesome, QPainter* painter, const QRect& rect,
             QIcon::Mode /*mode*/, QIcon::State /*state*/,
             const QVariantMap& options) override {
    const QColor base =
        options.value("color").value<QColor>().isValid()
            ? options.value("color").value<QColor>()
            : painter->pen().color();
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const int draw = qRound(rect.height() * 0.86);
    painter->setPen(base);
    painter->setFont(awesome->font(fa::fa_solid, draw));
    painter->drawText(rect, QChar(static_cast<int>(fa::fa_floppy_disk)),
                      QTextOption(Qt::AlignLeft | Qt::AlignVCenter));
    // 角标：圆形底 + 加号，表达"另存/副本"。
    const int badge = qMax(8, qRound(rect.height() * 0.42));
    const QPointF center(rect.left() + draw * 0.82, rect.bottom() - badge * 0.62);
    painter->setPen(Qt::NoPen);
    painter->setBrush(base);
    painter->drawEllipse(center, badge / 2.0, badge / 2.0);
    painter->setPen(QColor(255, 255, 255));
    painter->setFont(awesome->font(fa::fa_solid, qRound(badge * 0.8)));
    painter->drawText(QRectF(center.x() - badge, center.y() - badge,
                             badge * 2, badge * 2),
                      QChar(static_cast<int>(fa::fa_plus)),
                      QTextOption(Qt::AlignCenter));
    painter->restore();
  }
};

// 键名（snake_case 英文动作名）→ Font Awesome 7 Free 字形名。
// 字形名逐一核对过 QtAwesomeStringGenerated.h（QtAwesome main @ 3d9064a）。
const QHash<QString, QString>& mapping() {
  static const QHash<QString, QString> kMap = {
      // ---- 项目 / 文件 ----
      {"open_root", "folder-tree"},
      {"manual", "book-open"},
      {"open_parts_root", "folder-tree"},
      {"open_selected", "folder-open"},
      {"rename", "pen"},
      {"duplicate", "copy"},
      {"create_instance", "copy"},
      {"remove", "trash-can"},
      {"trash", "trash-can"},
      {"refresh", "arrows-rotate"},
      {"reload", "arrows-rotate"},
      {"rescan", "arrows-rotate"},
      // ---- 草图 ----
      {"new_sketch", "pen-to-square"},
      {"open_edit", "pen"},
      {"edit_selected", "pen"},
      {"sketch_select", "arrow-pointer"},
      {"sketch_move", "arrows-up-down-left-right"},
      {"sketch_line", "slash"},
      {"sketch_circle", "circle"},
      {"sketch_arc", "circle-half-stroke"},
      {"sketch_rectangle", "square"},
      {"sketch_delete", "eraser"},
      // ---- 约束 / 标注 ----
      {"constraint_horizontal", "arrows-left-right"},
      {"constraint_vertical", "arrows-up-down"},
      {"constraint_parallel", "grip-lines"},
      {"constraint_perpendicular", "arrow-turn-down"},
      {"constraint_coincident", "circle-dot"},
      {"dim_distance", "arrows-left-right-to-line"},
      {"dim_radius", "compass-drafting"},
      // ---- 通用编辑 ----
      {"undo", "rotate-left"},
      {"redo", "rotate-right"},
      {"retry", "rotate-right"},
      {"finish", "check"},
      {"apply", "check"},
      {"clear", "eraser"},
      {"clear_x", "xmark"},
      {"select_all", "check-double"},
      {"cancel", "xmark"},
      {"remove_selected", "xmark"},
      {"clear_selection", "xmark"},
      // ---- 部件 / 装配 ----
      {"new_part", "cube"},
      {"add_primitive", "cube"},
      {"generate_3d", "cube"},
      {"open_gmsh_panel", "table-cells"},
      {"insert_mesh_block", "table-cells"},
      {"generate_2d", "table-cells"},
      {"feat_extrude", "cubes"},
      {"feat_revolve", "arrows-rotate"},
      {"rotate", "arrows-rotate"},
      {"feat_loft", "layer-group"},
      {"slice", "layer-group"},
      {"feat_sweep", "route"},
      {"apply_groups", "object-group"},
      {"bool_fuse", "object-group"},
      {"add_param", "plus"},
      {"pg_add", "plus"},
      {"add_csv", "plus"},
      {"remove_param", "minus"},
      {"bool_cut", "minus"},
      {"go_to_node", "arrow-turn-up"},
      // ---- 材料 / 属性 / 截面 ----
      {"new_material", "flask"},
      {"new_cdp_material", "atom"},
      {"open_property_editor", "sliders"},
      {"new_section", "crop-simple"},
      {"build_assembly", "puzzle-piece"},
      // ---- 分析步 / 相互作用 / 载荷 / BC ----
      {"add_static_step", "square-plus"},
      {"add_transient_step", "clock"},
      {"add_step_preset", "wand-magic-sparkles"},
      {"add_interaction", "link"},
      {"add_surface_contact", "handshake"},
      {"add_generic_load", "weight-hanging"},
      {"add_surface_pressure", "compress"},
      {"bool_intersect", "compress"},
      {"open_bc_root", "flag"},
      {"insert_bcs_from_groups", "flag"},
      {"add_thermal_source", "fire"},
      // ---- 几何工具 ----
      {"open_geometry", "folder-open"},
      {"result_folder", "folder-open"},
      {"clear_model", "broom"},
      {"translate", "up-down-left-right"},
      {"scale", "up-right-and-down-left-from-center"},
      // ---- 物理组 ----
      {"pg_update", "file-pen"},
      {"pg_delete", "trash-can"},
      {"clear_stage_filter", "filter-circle-xmark"},
      {"reset_filters", "filter-circle-xmark"},
      {"clear_filters", "filter-circle-xmark"},
      // ---- 网格 ----
      {"generate_mesh", "gears"},
      {"export_geometry", "file-export"},
      {"write_input", "file-export"},
      // ---- 结果 / 输出 ----
      {"pick_output", "file-arrow-up"},
      {"load_selected", "file-arrow-up"},
      {"run", "play"},
      {"run_job", "person-running"},
      {"play", "play"},
      {"stop", "stop"},
      {"open_log", "file-lines"},
      {"open_as_text", "file-lines"},
      {"open_result", "chart-simple"},
      {"refresh_files", "arrows-rotate"},
      {"download", "file-arrow-down"},
      // ---- 远程作业 ----
      {"submit_job", "paper-plane"},
      {"remote_artifact", "box-open"},
      // ---- 模板 / 快照 ----
      {"apply_template", "clone"},
      {"preview_merge", "code-merge"},
      {"export_snapshot", "camera"},
      {"screenshot", "camera"},
      {"validate_workflow", "clipboard-check"},
      {"check_input", "file-circle-check"},
      {"verify_package", "circle-check"},
      // ---- 结果面板 ----
      {"apply_view", "eye"},
      {"open_in_viewer", "eye"},
      {"preview_mesh", "eye"},
      {"apply_deform", "wave-square"},
      {"import_result_file", "file-import"},
      {"import_exodus", "file-import"},
      {"import_task_dir", "boxes-stacked"},
      {"relocate", "map-location-dot"},
      {"preview", "magnifying-glass"},
      {"new_compare", "window-restore"},
      {"pin_preview", "thumbtack"},
      {"import_csv", "file-csv"},
      {"export_csv", "file-csv"},
      {"compare_curves", "code-compare"},
      {"export_png", "image"},
      {"export_svg", "file-code"},
      {"copy_image", "copy"},
      {"latest", "forward-step"},
      {"step_next", "forward-step"},
      {"prev_page", "chevron-left"},
      {"next_page", "chevron-right"},
      // ---- 项目 ----
      {"new_project", "file-circle-plus"},
      {"open_project", "folder-open"},
      {"save", "floppy-disk"},
      {"save_as", "save_as_icon"},
      {"sync_model", "arrows-spin"},
      {"cycle_display", "images"},
      {"pick", "crosshairs"},
      // ---- 回放 ----
      {"pause", "pause"},
      {"step_prev", "backward-step"},
      {"focus_viewport", "bullseye"},
      {"show_plot_preview", "chart-line"},
      {"show_table_preview", "table"},
      // ---- 舞台左侧工具条（StageLeftToolbar） ----
      {"collapse", "angles-left"},
      {"expand", "angles-right"},
      {"zoom", "magnifying-glass-plus"},
      {"fit", "expand"},
      // 方向视图实际由 pngOverrides() 的 Z-up 变体 PNG 提供；此处字形仅为
      // 删除覆盖条目后的回退占位。
      {"front", "cube"},
      {"right", "cube"},
      {"top", "cube"},
      {"iso", "cube"},
      // ---- 模型树根节点（build_model_tree） ----
      {"tree_parts", "cube"},
      {"tree_sketches", "pen-to-square"},
      {"tree_features", "cubes"},
      {"tree_datums", "anchor"},
      {"tree_materials", "flask"},
      {"tree_sections", "crop-simple"},
      {"tree_assembly", "puzzle-piece"},
      {"tree_physics", "atom"},
      {"tree_steps", "list-ol"},
      {"tree_bc", "flag"},
      {"tree_loads", "weight-hanging"},
      {"tree_functions", "wave-square"},
      {"tree_variables", "square-root-variable"},
      {"tree_outputs", "file-export"},
      {"tree_mesh", "table-cells"},
      {"tree_jobs", "briefcase"},
      {"tree_results", "chart-simple"},
      {"tree_interactions", "link"},
      {"tree_constraints", "lock"},
      {"tree_selections", "crosshairs"},
      {"tree_input_cases", "file-export"},
      // ---- 模型树状态列（refresh_tree_statuses，第 2 列状态图标） ----
      {"status_failed", "stop"},
      {"status_running", "play"},
      {"status_success", "check"},
      {"status_invalid", "arrows-rotate"},
      {"status_generated", "file-export"},
      {"status_unconfigured", "chart-simple"},
      // ---- 树操作行按钮 ----
      {"tree_add", "plus"},
      {"tree_rename", "pen"},
      {"tree_duplicate", "copy"},
      {"tree_remove", "trash-can"},
  };
  return kMap;
}

// Abaqus/CAE 2021 原始 PNG 覆盖层（替换记录见 doc/Abaqus图标替换记录.md）：
// 功能键 → ":/icons/abaqus/<file>"。get() 命中覆盖层时优先返回位图图标，
// 未命中的键回退到下方 Font Awesome 字形映射（保留原字形作对照/回退）。
const QHash<QString, QString>& pngOverrides() {
  static const QHash<QString, QString> kPng = {
      // ---- 项目 / 文件 ----
      {"new_project", "icoR_fileNew.png"},
      {"open_project", "icoR_fileOpen.png"},
      {"save", "icoR_fileSave.png"},
      {"rename", "icoR_edit.png"},
      {"remove", "icoR_delete.png"},
      {"trash", "icoR_delete.png"},
      {"refresh", "icoR_fileReload.png"},
      {"reload", "icoR_fileReload.png"},
      {"rescan", "icoR_fileReload.png"},
      {"open_root", "icoR_modelSmall.png"},
      // ---- 草图 ----
      {"sketch_select", "icoR_select.png"},
      {"sketch_move", "icoR_viewPan.png"},
      {"sketch_line", "icoR_partWirePoint.png"},
      {"sketch_circle", "icoR_dtmAxisThreePointCircle.png"},
      {"sketch_rectangle", "icoR_dragRectangle.png"},
      {"sketch_delete", "icoR_delete.png"},
      // ---- 通用编辑 ----
      {"undo", "icoR_undo.png"},
      {"redo", "icoR_redo.png"},
      {"retry", "icoR_redo.png"},
      {"select_all", "icoR_addAll.png"},
      {"cancel", "icoR_closeX.png"},
      {"clear_x", "icoR_closeX.png"},
      // ---- 部件 / 特征 / 装配 ----
      // Module toolboxes use the action ID to keep menu and button in sync.
      {"caeProfiles", "icoR_profile.png"},
      {"caeProbe", "icoR_probe.png"},
      {"caehistory", "icoR_historyOutput.png"},
      {"caeFunctions", "icoR_amplitude.png"},
      {"stage_solidExtrude", "icoR_partSolidExtrude.png"},
      {"stage_shellExtrude", "icoR_partShellExtrude.png"},
      {"stage_shellFromSolid", "icoR_partShellFromSolid.png"},
      {"stage_cutExtrude", "icoR_partCutExtrude.png"},
      {"stage_cellPartition", "icoR_createPartition.png"},
      {"stage_newMaterial", "icoR_material.png"},
      {"stage_editElastic", "icoR_edit.png"},
      {"stage_newSection", "icoR_section.png"},
      {"stage_assignSection", "icoR_sectionAssign.png"},
      {"stage_sectionManager", "icoR_manager.png"},
      {"stage_materialOrientation", "icoR_assignMaterialOrientation.png"},
      {"stage_beamOrientation", "icoR_assignBeamOrientation.png"},
      {"stage_previewInput", "icoR_annotationText.png"},
      {"stage_instanceDelete", "icoR_delete.png"},
      {"stage_instanceCreate", "icoR_partInstance.png"},
      {"stage_instanceTranslate", "icoR_instanceTranslate.png"},
      {"stage_instanceRotate", "icoR_instanceRotate.png"},
      {"stage_instanceMirror", "icoR_partMirror.png"},
      {"stage_instanceLinear", "icoR_patternLinear.png"},
      {"stage_instanceRadial", "icoR_patternRadial.png"},
      {"stage_instanceSet", "icoR_displayGroupCreate.png"},
      {"stage_instancePartition", "icoR_createPartition.png"},
      {"stage_instanceBuild", "icoR_featureRegenerate.png"},
      {"stage_instanceIsolate", "icoR_displayGroupReplace.png"},
      {"stage_mcPartSeed", "icoR_meshSeedInstance.png"},
      {"stage_mcEdgeSeed", "icoR_meshSeedEdges.png"},
      {"stage_mcControls", "icoR_meshControls.png"},
      {"stage_mcType", "icoR_meshElementType.png"},
      {"stage_mcGenerate", "icoR_meshInstance.png"},
      {"stage_meshVerify", "icoR_meshVerify.png"},
      {"stage_verifySavedSets", "icoR_elementSetSmall.png"},
      {"new_part", "icoR_part.png"},
      {"feat_extrude", "icoR_partSolidExtrude.png"},
      {"feat_revolve", "icoR_partSolidRevolve.png"},
      {"feat_sweep", "icoR_partSolidSweep.png"},
      {"feat_loft", "icoR_partSolidLoft.png"},
      {"create_instance", "icoR_partInstance.png"},
      {"build_assembly", "icoR_partInstance.png"},
      {"bool_fuse", "icoR_instanceMergeCut.png"},
      {"translate", "icoR_instanceTranslate.png"},
      {"scale", "icoR_animScaleFactor.png"},
      // ---- 网格 ----
      {"generate_mesh", "icoR_meshControls.png"},
      {"open_gmsh_panel", "icoR_meshControls.png"},
      {"insert_mesh_block", "icoR_meshControls.png"},
      {"generate_2d", "icoR_meshControls.png"},
      // ---- 材料 / 属性 / 截面 ----
      {"new_material", "icoR_material.png"},
      {"new_cdp_material", "icoR_materialAdd.png"},
      {"new_section", "icoR_section.png"},
      // ---- 分析步 / 相互作用 / 载荷 / BC ----
      {"add_static_step", "icoR_step.png"},
      {"add_transient_step", "icoR_step.png"},
      {"add_interaction", "icoR_interaction.png"},
      {"add_surface_contact", "icoR_contactPairFind.png"},
      {"add_generic_load", "icoR_load.png"},
      {"open_bc_root", "icoR_boundaryCondition.png"},
      {"insert_bcs_from_groups", "icoR_boundaryCondition.png"},
      {"add_thermal_source", "icoR_predefinedField.png"},
      // ---- 结果 / 作业 / 回放 ----
      {"run", "icoR_framePlay.png"},
      {"play", "icoR_framePlay.png"},
      {"run_job", "icoR_job.png"},
      {"submit_job", "icoR_job.png"},
      {"stop", "icoR_stop.png"},
      {"pause", "icoR_framePause.png"},
      {"step_prev", "icoR_framePrevious.png"},
      {"step_next", "icoR_frameNext.png"},
      {"latest", "icoR_frameNext.png"},
      {"import_result_file", "icoR_fileOpenBlue.png"},
      {"import_exodus", "icoR_fileOpenBlue.png"},
      {"preview_merge", "icoR_swap.png"},
      // ---- 舞台左侧工具条（视图） ----
      {"zoom", "icoR_viewZoom.png"},
      {"fit", "icoR_viewFit.png"},
      // 方向视图 Z-up 变体：由 Abaqus 原版 PNG 替换轴字母生成
      //（front←viewLeft 互换、right←viewBack 换竖臂、top=viewFront 原样、
      //  iso 三轴循环改字），布局/位置/字号与原版完全一致。
      {"front", "icoR_viewFront_zup.png"},
      {"right", "icoR_viewRight_zup.png"},
      {"top", "icoR_viewTop_zup.png"},
      {"iso", "icoR_viewIso_zup.png"},
      // ---- 模型树根节点 ----
      {"tree_parts", "icoR_partSmall.png"},
      {"tree_features", "icoR_featureSmall.png"},
      {"tree_datums", "icoR_createCsys.png"},
      {"tree_materials", "icoR_material.png"},
      {"tree_sections", "icoR_section.png"},
      {"tree_assembly", "icoR_partInstance.png"},
      {"tree_physics", "icoR_analyticalField.png"},
      {"tree_steps", "icoR_step.png"},
      {"tree_bc", "icoR_boundaryCondition.png"},
      {"tree_loads", "icoR_load.png"},
      {"tree_outputs", "icoR_fieldOutput.png"},
      {"tree_mesh", "icoR_meshSmall.png"},
      {"tree_jobs", "icoR_jobSmall.png"},
      {"tree_interactions", "icoR_interaction.png"},
      {"tree_constraints", "icoR_constraint.png"},
      {"tree_selections", "icoR_selectInsideCrossing.png"},
      {"tree_input_cases", "icoR_fieldOutput.png"},
      // ---- 模型树状态列 ----
      {"status_failed", "icoR_error.png"},
      {"status_running", "icoR_framePlay.png"},
      {"status_invalid", "icoR_warning.png"},
      // ---- 树操作行按钮 ----
      {"tree_add", "icoR_add.png"},
      {"tree_rename", "icoR_edit.png"},
      {"tree_remove", "icoR_delete.png"},
      // ---- 物理组 ----
      {"pg_update", "icoR_edit.png"},
      {"pg_delete", "icoR_delete.png"},
  };
  return kPng;
}

} // namespace

void init(QWidget* paletteAnchor) {
  if (g_awesome) {
    return;
  }
  g_awesome = new fa::QtAwesome(qApp);
  g_awesome->initFontAwesome();
  g_awesome->give("save_as_icon", new SaveAsPainter());

  // 方向视图 front/right/top/iso 为 Z-up 变体 PNG（由 Abaqus 原版
  // 图标替换字母生成，见 doc/Abaqus图标替换记录.md 2.9 节），经
  // pngOverrides() 命中，无需在此注册字形。

  const QPalette palette =
      paletteAnchor ? paletteAnchor->palette() : QApplication::palette();
  // 浅色主题下纯黑图标视觉重量过重，用深灰中和；深色主题保持文字色。
  const QColor text =
      palette.color(QPalette::Normal, QPalette::Text);
  const QColor iconColor =
      text.lightness() > 128 ? QColor(0x44, 0x44, 0x44) : text;
  // 强调色与全局 QSS 一致（播放进度条滑块 #2f6fed，MainWindow 样式表），
  // 保证选中/激活图标与既有高亮元素同色。
  const QColor highlight(0x2f, 0x6f, 0xed);
  g_awesome->setDefaultOption("color", iconColor);
  g_awesome->setDefaultOption("color-disabled",
                              palette.color(QPalette::Disabled, QPalette::Text));
  g_awesome->setDefaultOption("color-active", highlight);
  g_awesome->setDefaultOption("color-selected", highlight);
  // 可勾选按钮的选中态（On）同样用主题色，如草图工具、固定预览曲线。
  g_awesome->setDefaultOption("color-on", highlight);
  g_awesome->setDefaultOption("scale-factor", 0.8);
}

QStringList auditBlankGlyphs() {
  // 开发工具：渲染映射表全部字形，报告在 FA7 Free 字体中实际缺失
  // （渲染为空白）的字形。GMP_ICON_AUDIT=1 时由 main 调用。
  QStringList blank;
  if (!g_awesome) {
    init();
  }
  QSet<QString> seen;
  for (auto it = mapping().constBegin(); it != mapping().constEnd(); ++it) {
    const QString& glyph = it.value();
    if (seen.contains(glyph)) {
      continue;
    }
    seen.insert(glyph);
    const QImage image =
        g_awesome->icon(glyph).pixmap(24, 24).toImage();
    bool has_pixel = false;
    for (int y = 0; y < image.height() && !has_pixel; ++y) {
      for (int x = 0; x < image.width(); ++x) {
        if (qAlpha(image.pixel(x, y)) > 0) {
          has_pixel = true;
          break;
        }
      }
    }
    if (!has_pixel) {
      blank << glyph;
    }
  }
  return blank;
}

QIcon get(const QString& key, Size size) {
  Q_UNUSED(size); // 字体图标可缩放，目标尺寸由渲染方按 int(size) 取值
  if (!g_awesome) {
    init();
  }
  if (key == "stage_elementNormal" || key == "stage_elementTangent") {
    QPixmap image(64, 64);
    image.fill(Qt::transparent);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2, 2);
    p.setPen(QPen(QColor("#523460"), 1.5));
    if (key == "stage_elementNormal") {
      p.setBrush(QColor("#bd713b"));
      p.drawPolygon(QPolygonF{{2, 22}, {12, 15}, {30, 20}, {20, 28}});
      p.translate(16, 20);
      p.rotate(-90);
    } else {
      p.drawArc(QRectF(-6, 16, 44, 30), 42 * 16, 96 * 16);
      p.translate(6, 12);
    }
    p.setPen(QPen(QColor("#008da8"), 3, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(0, 0, 16, 0);
    p.drawLine(16, 0, 11, -5);
    p.drawLine(16, 0, 11, 5);
    p.end();
    return QIcon(image);
  }
  const auto png = pngOverrides().constFind(key);
  if (png != pngOverrides().constEnd()) {
    return QIcon(":/icons/abaqus/" + png.value());
  }
  const auto it = mapping().constFind(key);
  if (it == mapping().constEnd()) {
    if (!g_warned_keys.contains(key)) {
      g_warned_keys.insert(key);
      qWarning() << "[gmp::icons] unknown icon key:" << key;
    }
    return QIcon();
  }
  return g_awesome->icon(it.value());
}

QIcon toolbar(const QString& key) { return get(key, Size::Toolbar); }

} // namespace gmp::icons
