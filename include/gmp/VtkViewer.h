#pragma once

#include <QWidget>
#include <memory>
#include <QString>
#include <QDateTime>
#include <QList>
#include <QVariantMap>
#include <algorithm>
#include <vector>

#include "gmp/SketchDocument.h"
#include "gmp/ViewportSelection.h"

class QLabel;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QSlider;
class QPushButton;
class QTimer;
class QSpinBox;
class QFileSystemWatcher;
class QListWidget;

#ifdef GMP_ENABLE_VTK_VIEWER
class QVTKOpenGLNativeWidget;
class vtkGenericOpenGLRenderWindow;
class vtkRenderer;
class vtkExodusIIReader;
class vtkCompositeDataGeometryFilter;
class vtkMultiBlockDataSetAlgorithm;
class vtkDataSetSurfaceFilter;
class vtkPolyData;
class vtkUnstructuredGrid;
class vtkVertexGlyphFilter;
class vtkSphereSource;
class vtkTubeFilter;
class vtkShrinkFilter;
class vtkOutlineFilter;
class vtkAxesActor;
class vtkOrientationMarkerWidget;
class vtkThreshold;
class vtkPlane;
class vtkCutter;
class vtkDataSetMapper;
class vtkPolyDataMapper;
class vtkActor;
class vtkScalarBarActor;
class vtkLookupTable;
class vtkCellPicker;
class vtkCallbackCommand;
class vtkWarpVector;
class vtkInteractorStyle;
class vtkInteractorStyleImage;

#include <vtkSmartPointer.h>
#endif

class QStackedWidget;

namespace gmp {

struct PhysicalGroupManifest;

// 草图绘制工具 (VtkViewer::set_sketch_tool 参数,
// 与 StageLeftToolbar::sketch_tool_requested 信号的 int 值一一对应)
enum SketchTool {
  SketchToolSelect = 0,        // 选择 (点击单选, Shift+点击切换多选)
  SketchToolDrawLine = 1,      // 连续直线，中键结束
  SketchToolDrawCircle = 2,    // 圆心 + 半径点
  SketchToolDrawArc = 3,       // 三点式: 圆心 + 起点(定半径/起始角) + 终点角
  SketchToolDelete = 4,        // 点击删除图元
  SketchToolDrawRectangle = 5, // 两对角点轴对齐矩形 (生成 4 线 + 角点重合约束)
  SketchToolMove = 6,          // 默认移动完整图形；Alt/Option 移动子图元
  SketchToolTrim = 7,
  SketchToolSpline = 8,
  SketchToolAxis = 9,
  SketchToolHorizontalGuide = 10,
  SketchToolVerticalGuide = 11,
  SketchToolAngledGuide = 12,
  SketchToolPickAxis = 13,
  SketchToolThreePointArc = 14
};

class SketchViewport;
class MeshViewport;
class ResultViewport;

class VtkViewer : public QWidget {
  Q_OBJECT
 public:
  explicit VtkViewer(QWidget* parent = nullptr);
  ~VtkViewer() override;

  // 视口控制区(标量/网格/视图/...), 供 MainWindow 迁移到右侧边栏
  QWidget* control_tabs() const { return control_tabs_; }
  // 顶部文件/输出操作区, 同样迁移到右侧边栏
  QWidget* top_bar() const { return top_bar_; }

 public slots:
  // 2D 草图模式: 相机切到 XY 正交俯视(平行投影, +Z 看向原点, view-up +Y),
  // 交互样式换成二维草图样式(禁旋转，支持左键平移/缩放); 关闭后恢复
  // 透视投影与原样式。
  void set_2d_mode(bool on);
  bool is_2d_mode() const { return mode_2d_; }

  // ---- 草图编辑会话 (WS1) ----
  // 进入草图编辑: doc 为非拥有指针(由 MainWindow 持有), viewer 直接改它;
  // 进入时自动开 2D 模式并渲染草图; 传 nullptr 退出编辑并恢复 3D 视图。
  void set_sketch_document(SketchDocument* doc);
  // 显示草图的只读快照。viewer 内部复制文档，调用方可立即释放源对象；
  // 预览态保留 2D 舞台内容，但禁止绘制、删除、约束和尺寸修改。
  void set_sketch_preview(const SketchDocument* doc);
  SketchDocument* sketch_document() const { return sketch_doc_; }
  bool is_sketch_preview() const { return sketch_preview_only_; }
  // 切换当前绘制工具, 取值为 SketchTool 枚举; 切换会取消进行中的绘制
  void set_sketch_tool(int tool);
  int sketch_tool() const { return sketch_tool_; }
  // -1=草图工具接管左键，1=二维平移，2=二维缩放。
  int sketch_navigation_mode() const { return sketch_navigation_mode_; }
  // 当前选中图元 id 列表
  QList<int> sketch_selection() const { return sketch_selection_; }
  // 为当前选中图元添加几何约束 (type 为 SketchConstraintType 的 int 值:
  // Horizontal/Vertical/Parallel/Perpendicular/Coincident 等),
  // 选中图元数量/类型不满足时静默忽略; 成功后调用 SketchSolver::solve
  // 尝试求解(容忍失败)并发出 sketch_modified()
  void add_constraint_for_selection(int type);
  // 为选中图元添加 driving 尺寸约束 (type 为 Distance/Radius),
  // value 为目标值(必须 > 0); 同样尝试求解并发出 sketch_modified()
  void add_dimension_for_selection(int type, double value);
  // 外部(非交互)改动 doc 后请求重绘草图
  void refresh_sketch();
  QWidget* create_sketch_prompt(QWidget* parent);
  void restore_sketch_step();
  void set_sketch_size(double size);
  void set_part_presentation(bool enabled, bool mesh = false);
  void set_exodus_file(const QString& path);
  void set_exodus_history(const QStringList& paths);
  // 显式导入 Exodus 输入网格时提取 element block、node/side set 与
  // 网格计数，供 Section/BC/快照共用同一份 manifest。
  PhysicalGroupManifest read_exodus_mesh_manifest(const QString& path) const;
  // W-02b：轻量读取 Exodus 文件的可作为 MOOSE boundary 的集合名
  // （side set 为主；本类网格常以 node set 表达边界，故一并收录 node set）。
  // 读取失败返回空清单，不抛异常、不影响舞台当前状态。
  QStringList read_exodus_side_set_names(const QString& path) const;
  // 清空当前 3D 网格/结果管线与所有附属 actor；草图会话不受影响。
  void clear_stage_data();
  QString current_file() const { return current_file_; }
  bool has_stage_data() const { return !current_file_.isEmpty(); }
  bool stage_data_visible() const;
  int visible_mesh_entity_count(int dim) const;
  int current_mesh_dimension() const;
  bool save_screenshot(const QString& path);
  void set_mesh_file(const QString& path);
  // 网格由当前 Gmsh model 刚生成时直接取内存数据，避免为预览重新打开
  // .msh 并扰动仍需继续编辑/剖分的 OCC model。
  void set_mesh_file_from_current_model(const QString& path);
  void set_mesh_group_filter(int dim, int tag);
  void set_mesh_entity_filter(int dim, int tag);
  // 仅叠加高亮指定实体，不改变主网格过滤器；负值清除临时预览。
  void preview_mesh_entity(int dim, int tag, double view_x = 0.0,
                           double view_y = 0.0, double view_z = 0.0);
  bool is_mesh_entity_previewed(int dim, int tag) const;
  // 实体拾取即时预览是否真正产生了可见几何，并应用了与维度匹配的
  // 强调样式。用于 GUI 合同验证，避免只检查 dim/tag 状态而漏掉空输出。
  bool is_mesh_entity_preview_visible(int dim, int tag) const;
  QVariantMap viewer_settings() const;
  void apply_viewer_settings(const QVariantMap& settings);
  QString plot_snapshot_text() const;
  QString plot_stats_snapshot() const;
  QString table_snapshot_text() const;
  QString table_stats_snapshot() const;
  QVariantMap plot_snapshot() const;
  QVariantMap table_snapshot() const;
  void set_result_history_enabled(bool enabled);
  void retranslate_results();
  // 舞台左侧工具栏复用的轻量命令入口。
  void set_stage_interaction_mode(int mode);  // 0=旋转 1=平移 2=缩放
  void apply_stage_view(int preset);          // 0=适配 1=前 2=右 3=顶 4=轴测
  void set_stage_picking(bool enabled);
  void clear_stage_selection();
  void set_stage_slice(bool enabled);
  void cycle_stage_representation();

signals:
  void viewportSourceChanging();
  void resultGeometryReady();
  void sketch_finish_requested();
  void sketch_axis_picked(int id);
  void sketch_save_as_requested(const QString& name);
  void sketch_retrieve_requested();
  void sketch_conflict(const QList<int>& ids, const QString& reason);
  void sketch_cancel_requested();
  void sketch_prompt(const QString& message);
  void sketch_open_edges(const QList<int>& ids);
  void mesh_group_picked(int dim, int tag);
  void mesh_entity_picked(int dim, int tag);
  // 交互改动了草图 doc (增删图元/增删约束/求解回写), MainWindow 据此序列化
  void sketch_modified();
  // 草图选中集变化
  void sketch_selection_changed();
  // 草图工具的唯一状态回写入口；所有工具栏/面板据此同步高亮状态。
  void sketch_tool_changed(int tool);
  // 草图编辑中鼠标的世界坐标 (XY 平面, 毫米), 供面板显示
  void sketch_cursor_moved(double x, double y);
  void assembly_camera_changed();
  void stage_picking_changed(bool enabled);
  void stage_slice_changed(bool enabled);
  // 时间步集合或文件数据状态变化（加载/卸载/刷新后），供命令可用性刷新
  void time_steps_changed();
  void active_frames_changed();
  void result_data_changed();
  void result_history_progress(const QString& field, int completed,
                               int total);
  void stage_command_feedback(const QString& message);

 private slots:
  void on_time_changed(int index);
  void on_array_changed(int index);
  void on_reload();
  void on_open_file();
  void on_apply_range();
  void on_preset_changed(int index);
  void on_repr_changed(int index);
  void on_auto_refresh_toggled(bool enabled);
  void on_auto_refresh_tick();

 public:
  // 时间步回放公共接口：供顶部“播放/暂停”工具驱动动画。
  int time_step_count() const {
#ifdef GMP_ENABLE_VTK_VIEWER
    return static_cast<int>(time_steps_.size());
#else
    return 0;
#endif
  }
  // Public reader indices remain absolute, even with a sparse display sequence.
  int playback_count() const {
    return active_frames_.empty() ? time_step_count() : int(active_frames_.size());
  }
  int frame_position(int raw) const {
    if (active_frames_.empty()) return raw;
    auto it = std::lower_bound(active_frames_.begin(), active_frames_.end(), raw);
    return std::min(int(it - active_frames_.begin()), playback_count() - 1);
  }
  int frame_at(int position) const {
    return active_frames_.empty() ? position :
        active_frames_.at(qBound(0, position, playback_count() - 1));
  }
#ifdef GMP_ENABLE_VTK_VIEWER
  const std::vector<double>& playback_times() const {
    return active_times_.empty() ? time_steps_ : active_times_;
  }
#endif
  int current_time_step_index() const;
  void set_time_step_index(int index);
  bool select_scalar_array(const QString& preferred_name);
  QString current_scalar_array() const;
  void orbit_camera(double azimuth_deg, double elevation_deg = 0.0,
                    double zoom = 1.0);

 private:
  void init_vtk();
  void update_pipeline();
  void refresh_time_only();
  void refresh_from_disk();
  void update_time_steps_from_reader(bool keep_index);
  void populate_arrays();
  void apply_representation();
  void apply_lookup_table();
  void set_refresh_enabled(bool enabled);
  void setup_watcher(const QString& file_path);
  void schedule_reload();
  void load_file(const QString& path);
  void update_nodes_visibility();
  void set_mesh_file_impl(const QString& path, bool use_current_gmsh_model);
  void update_mesh_pipeline();
  void update_mesh_controls();
  void apply_mesh_visuals();
  void handle_pick(int x, int y);
  void update_selection_pipeline();
  void update_scene_extras();
  void apply_scalar_bar_pos();
  void apply_view_preset(int preset);
  void update_vector_list();
  void update_deformation_pipeline();
  void update_vector_tab();
  // Plot/Table 控制页已删除, 这两个函数只重算缓存文本,
  // 供 Results 工作窗经 plot_snapshot_text()/table_snapshot_text() 读取
  void update_plot_view();
  void update_table_view();

  // ---- 草图编辑内部实现 (非 VTK 构建下为空实现) ----
  void rebuild_sketch_actors();    // 全量重建草图/选中高亮 actor
  void update_sketch_preview();    // 仅重建橡皮筋预览 actor
  void sketch_press(const SketchPoint2d& pt, bool shift,
                    bool subentity);  // 左键按下；Alt/Option 选择子图元
  void sketch_move(const SketchPoint2d& pt);               // 鼠标移动(预览/坐标)
  void sketch_release();                                   // 完成一次图元拖动
  void sketch_delete_selected();
  bool sketch_display_to_world(int x, int y, SketchPoint2d* out) const;
  double sketch_pick_tol() const;  // 拾取/吸附容差 (世界单位, 约 10 像素)
  SketchPoint2d sketch_snap(const SketchPoint2d& pt) const;  // 端点吸附
  void set_sketch_selection(const QList<int>& ids);
  void solve_sketch_and_refresh();  // 调 SketchSolver(容忍失败) + 重绘 + 发信号

  QString current_file_;
  bool mode_2d_ = false;  // 2D 草图模式标志(非 VTK 构建下也保留, 便于状态查询)

  // ---- 草图编辑会话状态 (非 VTK 构建下同样保留, 保证 stub 可编译) ----
  SketchDocument* sketch_doc_ = nullptr;  // 编辑态非拥有；预览态指向下方快照
  SketchDocument sketch_preview_doc_;     // 完成编辑后的只读舞台快照
  bool sketch_preview_only_ = false;
  int sketch_tool_ = SketchToolSelect;
  int sketch_navigation_mode_ = -1;
  QList<int> sketch_selection_;           // 选中图元 id
  SketchPoint2d sketch_cursor_{};         // 最近一次鼠标世界坐标
  friend class SketchInteraction;
  friend class PartOperations;
  friend class AssemblyWorkflow;
  friend class CaeWorkspace;
  friend class CaeViewports;
  friend class MeshControls;
  friend class MeshVerification;
  friend class MainWindow;
  bool part_presentation_ = false;
  bool mesh_presentation_ = false;
  bool sketch_exact_ = false;
  bool sketch_grid_snap_ = true;
  bool sketch_preselect_ = true;
  bool sketch_bypass_ = false;
  int sketch_snap_pixels_ = 10;
  double sketch_auto_grid_ = 5;
  QString sketch_snap_label_;
  double sketch_snap_grid() const;
  double sketch_grid_ = 5;
  double sketch_guide_degrees_ = 0.;
  bool sketch_guide_ready_ = false;
  int sketch_chain_first_ = -1;
  SketchPoint2d sketch_chain_start_{};
  int sketch_stage_ = 0;                  // 绘制进度: 0=待首点 1/2=已定锚点
  SketchPoint2d sketch_anchor1_{};        // 第一个锚点 (线起点/圆心)
  SketchPoint2d sketch_anchor2_{};        // 第二个锚点 (弧起点, 定半径/起始角)
  bool sketch_dragging_ = false;
  bool sketch_drag_changed_ = false;
  SketchPoint2d sketch_drag_anchor_{};
  std::vector<SketchEntity> sketch_drag_entities_;
  QLabel* file_label_ = nullptr;
  QPushButton* open_btn_ = nullptr;
  QComboBox* array_combo_ = nullptr;
  QComboBox* preset_combo_ = nullptr;
  QComboBox* repr_combo_ = nullptr;
  QComboBox* scalar_bar_pos_combo_ = nullptr;
  QWidget* control_tabs_ = nullptr;
  QWidget* top_bar_ = nullptr;
  QComboBox* control_nav_ = nullptr;
  QStackedWidget* control_stack_ = nullptr;
  int scalar_bar_pos_ = 0;  // 0=右下 1=右上 2=左下 3=左上
  QCheckBox* auto_range_ = nullptr;
  QCheckBox* auto_refresh_ = nullptr;
  QCheckBox* show_nodes_ = nullptr;
  QCheckBox* show_quality_ = nullptr;
  QCheckBox* show_faces_ = nullptr;
  QCheckBox* show_edges_ = nullptr;
  QCheckBox* show_shell_ = nullptr;
  QLabel* mesh_legend_ = nullptr;
  QComboBox* mesh_group_ = nullptr;
  QComboBox* mesh_dim_ = nullptr;
  QComboBox* mesh_entity_ = nullptr;
  QComboBox* mesh_type_ = nullptr;
  QDoubleSpinBox* mesh_opacity_ = nullptr;
  QDoubleSpinBox* mesh_shrink_ = nullptr;
  QCheckBox* mesh_scalar_bar_ = nullptr;
  QCheckBox* pick_enable_ = nullptr;
  QComboBox* pick_mode_ = nullptr;
  QPushButton* pick_clear_ = nullptr;
  QLabel* pick_info_ = nullptr;
  QCheckBox* show_axes_ = nullptr;
  QCheckBox* show_outline_ = nullptr;
  QComboBox* view_combo_ = nullptr;
  QPushButton* view_apply_ = nullptr;
  QCheckBox* slice_enable_ = nullptr;
  QComboBox* slice_axis_ = nullptr;
  QSlider* slice_slider_ = nullptr;
  QSpinBox* refresh_ms_ = nullptr;
  QTimer* refresh_timer_ = nullptr;
  QTimer* debounce_timer_ = nullptr;
  QFileSystemWatcher* watcher_ = nullptr;
  qint64 last_file_size_ = -1;
  QDateTime last_file_mtime_;
  bool pending_reload_ = false;
  QDoubleSpinBox* range_min_ = nullptr;
  QDoubleSpinBox* range_max_ = nullptr;
  QSlider* time_slider_ = nullptr;
  QLabel* time_label_ = nullptr;
  QPushButton* reload_btn_ = nullptr;
  QComboBox* output_combo_ = nullptr;
  QPushButton* output_pick_ = nullptr;
  QCheckBox* probe_enable_ = nullptr;
  QComboBox* probe_mode_ = nullptr;
  QPushButton* probe_clear_ = nullptr;
  QLabel* probe_info_ = nullptr;
  qlonglong result_probe_id_ = -1;
  bool result_probe_point_ = true;
  QList<qlonglong> result_path_point_ids_;
  QCheckBox* deform_enable_ = nullptr;
  QComboBox* deform_vector_ = nullptr;
  QDoubleSpinBox* deform_scale_ = nullptr;
  QComboBox* vector_array_combo_ = nullptr;
  QCheckBox* vector_auto_sync_deform_ = nullptr;
  QPushButton* vector_apply_to_deform_ = nullptr;
  QLabel* vector_info_ = nullptr;
  QString cached_plot_text_;
  QString cached_plot_stats_;
  QString cached_table_text_;
  QString cached_table_stats_;
  QVariantMap cached_plot_data_;
  QVariantMap cached_table_data_;
  std::vector<int> active_frames_;
  std::vector<double> active_times_;
  bool result_history_enabled_ = false;
  int table_rows_ = 100;  // 表格预览行数(10~5000), 随 viewer_settings 持久化

#ifdef GMP_ENABLE_VTK_VIEWER
  QVTKOpenGLNativeWidget* vtk_widget_ = nullptr;
  std::vector<double> time_steps_;

  enum class DataMode { None, Exodus, Mesh };
  DataMode mode_ = DataMode::None;

  struct MeshGroup {
    int dim = 0;
    int id = 0;
    QString name;
  };
  struct MeshEntity {
    int dim = 0;
    int tag = 0;
  };
  std::vector<MeshGroup> mesh_groups_;
  std::vector<int> mesh_elem_types_;
  std::vector<MeshEntity> mesh_entities_;
  // TASK-V02-050：选择/过滤/预览状态下沉到共享底座 ViewportSelection。
  gmp::ViewportSelection selection_;
  // TASK-V02-050：三视口职责委托（facade 保留共享场景状态，见 §13）。
  std::unique_ptr<gmp::SketchViewport> sketch_viewport_;
  std::unique_ptr<gmp::MeshViewport> mesh_viewport_;
  std::unique_ptr<gmp::ResultViewport> result_viewport_;
  friend class SketchViewport;
  friend class MeshViewport;
  friend class ResultViewport;
  bool preview_visual_active_ = false;
  int preview_saved_scalar_visibility_ = 1;
  bool preview_saved_scalar_bar_visibility_ = false;
  double preview_saved_actor_color_[3] = {1.0, 1.0, 1.0};

  vtkSmartPointer<vtkGenericOpenGLRenderWindow> render_window_;
  vtkSmartPointer<vtkRenderer> renderer_;
  // Borrowed only while the assembly module owns the visible scene.
  vtkRenderer* assembly_renderer_ = nullptr;
  bool assembly_picking_ = false;
  vtkSmartPointer<vtkExodusIIReader> reader_;
  // Exodus 多块输出在扁平化前补齐"部分块变量"（0 填充缺失块），见实现注释
  vtkSmartPointer<vtkMultiBlockDataSetAlgorithm> block_pad_;
  vtkSmartPointer<vtkCompositeDataGeometryFilter> geom_;
  vtkSmartPointer<vtkUnstructuredGrid> mesh_grid_;
  vtkSmartPointer<vtkDataSetSurfaceFilter> mesh_geom_;
  vtkSmartPointer<vtkShrinkFilter> mesh_shrink_filter_;
  vtkSmartPointer<vtkThreshold> mesh_dim_threshold_;
  vtkSmartPointer<vtkThreshold> mesh_group_threshold_;
  vtkSmartPointer<vtkThreshold> mesh_type_threshold_;
  vtkSmartPointer<vtkThreshold> mesh_entity_dim_threshold_;
  vtkSmartPointer<vtkThreshold> mesh_entity_tag_threshold_;
  vtkSmartPointer<vtkThreshold> mesh_select_dim_threshold_;
  vtkSmartPointer<vtkThreshold> mesh_select_group_threshold_;
  vtkSmartPointer<vtkThreshold> mesh_select_cell_threshold_;
  vtkSmartPointer<vtkThreshold> mesh_select_entity_dim_threshold_;
  vtkSmartPointer<vtkThreshold> mesh_select_entity_tag_threshold_;
  vtkSmartPointer<vtkDataSetSurfaceFilter> mesh_select_geom_;
  vtkSmartPointer<vtkPolyData> mesh_select_occ_geometry_;
  vtkSmartPointer<vtkSphereSource> mesh_select_point_source_;
  vtkSmartPointer<vtkTubeFilter> mesh_select_curve_tube_;
  vtkSmartPointer<vtkDataSetMapper> mesh_select_mapper_;
  vtkSmartPointer<vtkActor> mesh_select_actor_;
  vtkSmartPointer<vtkPlane> mesh_slice_plane_;
  vtkSmartPointer<vtkCutter> mesh_slice_cutter_;
  vtkSmartPointer<vtkDataSetMapper> mapper_;
  vtkSmartPointer<vtkActor> actor_;
  vtkSmartPointer<vtkVertexGlyphFilter> nodes_filter_;
  vtkSmartPointer<vtkPolyDataMapper> nodes_mapper_;
  vtkSmartPointer<vtkActor> nodes_actor_;
  vtkSmartPointer<vtkScalarBarActor> scalar_bar_;
  vtkSmartPointer<vtkLookupTable> lut_;
  vtkSmartPointer<vtkOutlineFilter> outline_filter_;
  vtkSmartPointer<vtkPolyDataMapper> outline_mapper_;
  vtkSmartPointer<vtkActor> outline_actor_;
  vtkSmartPointer<vtkAxesActor> axes_actor_;
  vtkSmartPointer<vtkOrientationMarkerWidget> axes_marker_;
  vtkSmartPointer<vtkCellPicker> picker_;
  vtkSmartPointer<vtkCallbackCommand> pick_callback_;
  vtkSmartPointer<vtkWarpVector> warp_filter_;
  vtkSmartPointer<vtkInteractorStyle> style_3d_;
  vtkSmartPointer<vtkInteractorStyleImage> style_2d_;

  // ---- 草图渲染/交互 (WS1) ----
  vtkSmartPointer<vtkPolyDataMapper> sketch_mapper_;         // 全部图元
  vtkSmartPointer<vtkActor> part_edges_;
  vtkSmartPointer<vtkActor> sketch_actor_;
  vtkSmartPointer<vtkPolyDataMapper> sketch_sel_mapper_;     // 选中高亮
  vtkSmartPointer<vtkActor> sketch_sel_actor_;
  vtkSmartPointer<vtkPolyDataMapper> sketch_preview_mapper_; // 橡皮筋预览
  vtkSmartPointer<vtkActor> sketch_preview_actor_;
  vtkSmartPointer<vtkCallbackCommand> sketch_move_callback_; // 鼠标移动观察器
  vtkSmartPointer<vtkCallbackCommand> sketch_release_callback_;
  vtkSmartPointer<vtkCallbackCommand> sketch_key_callback_;  // Delete 键观察器
  // 草图会话期间暂存的 3D 场景 actor 可见性 (退出会话时恢复),
  // 避免 2D 草图与 3D 网格/结果叠显
  bool pre_sketch_vis_main_ = false;
  bool pre_sketch_vis_nodes_ = false;
  bool pre_sketch_vis_outline_ = false;
  bool pre_sketch_vis_scalar_bar_ = false;
  bool pre_sketch_vis_select_ = false;
  bool first_render_ = true;
  bool pipeline_ready_ = false;
  bool actor_added_ = false;
  bool mesh_quality_ready_ = false;
  double mesh_bounds_[6] = {0, 0, 0, 0, 0, 0};
#endif
};

}  // namespace gmp
