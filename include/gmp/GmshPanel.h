#pragma once

#include <functional>

#include <QWidget>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVariantList>
#include <QList>
#include <vector>

#include "gmp/PhysicalGroupService.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;
class QLineEdit;
class QPlainTextEdit;
class QLabel;
class QPushButton;
class QTableWidget;

namespace gmp {

struct MeshJobSpec;
class GmshPanel : public QWidget {
  Q_OBJECT
 public:
 explicit GmshPanel(QWidget* parent = nullptr);
  ~GmshPanel() override;

  void show_prism_settings(const QVariantMap& prism);
  void set_prism_provider(std::function<QVariantMap()> f) { prism_provider_ = std::move(f); }
  void set_model_token(std::function<QString()> token) { model_token_ = std::move(token); }
 public slots:
  void generate_mesh();
  void set_external_busy(bool busy);
  void set_mesh_generation_dim(int dim);
  QVariantMap gmsh_settings() const;
  void apply_gmsh_settings(const QVariantMap& settings);
  // 注入已生成/已保存网格的 Physical Group 清单。几何模型本身不持有
  // 子进程生成的离散单元，统计表需要以该清单恢复稳定的单元数。
  void set_physical_group_manifest(const QVariantMap& manifest);
  void select_physical_group(int dim, int tag);
  void apply_entity_pick(int dim, int tag);
  bool import_geometry(const QString& path, bool auto_mesh);
  // 外部通道（部件特征/装配等）把几何导入 Gmsh 模型后调用：
  // 同步面板状态（视为已加载、取消示例盒、刷新实体/物理组列表），
  // 否则“生成网格”会按空模型处理——清空模型改画示例盒。
  void note_external_model_loaded(const QString& label,
                                  const QString& source_path = QString());
  void restore_external_models(const QVariantMap& sources,
                               const QString& selected_label);
  void select_external_model(const QString& label);
  // Phase 5 / W-01d: configure and build an assembly model from persisted
  // Part-instance records. Each record contains name/source_path plus
  // translation, Euler rotation (degrees), scale, visibility, and order.
  void set_assembly_instances(const QVariantList& instances, const QVariantList& sets = {});
  bool build_assembly(QString* error = nullptr);
  // 新建项目时清除上一个项目持有的 Assembly 专用 Physical Group 定义。
  void reset_project_physical_groups();
  void set_mesh_output_path(const QString& path);
  // 最近一次几何导入的失败原因；成功或尚未导入时为空。
  QString last_import_error() const { return last_import_error_; }

 protected:
  bool eventFilter(QObject* obj, QEvent* event) override;

 signals:
  void mesh_generation_started();
  void mesh_generation_finished(bool success, const QString& message);
  void mesh_written(const QString& path);
  // Exact OCC geometry sent to the mesh worker, bound to the committed mesh.
  void mesh_geometry_available(const QString& path, const QString& sha256,
                               const QByteArray& xao);
  // W-00b：网格写出后回读物理组清单 + 网格摘要 + 文件 SHA-256，
  // 供 MainWindow 填充 mesh_snapshot_ 与 Mesh 树节点摘要。
  void mesh_manifest(const QVariantMap& manifest);
  void boundary_groups(const QStringList& names);
  void volume_groups(const QStringList& names);
  void physical_group_selected(int dim, int tag);
  // 实体选择对话框请求主舞台临时高亮；(-1, -1) 表示清除预览。
  void entity_preview_requested(int dim, int tag, double view_x,
                                double view_y, double view_z);
  // 用户修改 Physical Group 后通知项目层更新未保存状态。
  void physical_groups_changed();

 private slots:
  void on_open_geometry();
  void on_clear_model();
  void on_pick_output();
  void on_generate();
  void on_export_geometry();
  void on_entity_size_apply();
  void on_entity_size_clear();
  void on_add_primitive();
  void on_apply_translate();
  void on_apply_rotate();
  void on_apply_scale();
  void on_apply_boolean_fuse();
  void on_apply_boolean_cut();
  void on_apply_boolean_intersect();
  void on_entity_dim_changed(int index);
  void on_physical_group_selected(int index);
  void on_physical_group_add();
  void on_physical_group_update();
  void on_physical_group_delete();
  void on_physical_group_refresh();
  void on_field_apply();
  void on_field_clear();
  void on_field_refresh();

 private:
  friend class MeshControls;
  std::function<void(MeshJobSpec&)> apply_mesh_controls_;
  void ensure_gmsh();
  bool activate_model(int index);
  void update_entity_summary();
  void update_entity_list();
  void update_physical_group_list();
  void update_physical_group_table();
  QString selected_physical_group_key() const;
  void update_field_list();
  void update_geometry_controls();
  void update_primitive_controls();
  int infer_mesh_dim() const;
  QString pick_entities_dialog(int dim_filter,
                               const QString& title,
                               const QString& current_text);
  std::vector<int> resolve_entity_tags(int dim_filter,
                                       const QString& text) const;
  // W-02a：PG 创建/更新前置校验（名称非空、同维度唯一、实体非空、维度一致）。
  // exclude_tag 用于 Update 时豁免组自身（允许名称不变）；校验失败填充
  // error（按当前语言中/英），调用方不得再触碰 gmsh 状态。
  bool validate_physical_group_input(int dim, int exclude_tag,
                                     QString* error) const;
  // Phase 5 / §4.2：Assembly 专用作用面组以“所属实例 + 几何签名”持久化，
  // 重建后不依赖可能变化的裸 Gmsh tag。
  void remember_custom_physical_group(const QString& name, int dim,
                                      const std::vector<int>& tags);
  void forget_custom_physical_group(const QString& name);
  void restore_custom_physical_groups();
  QString assembly_owner_for_entity(int dim, int tag) const;
  std::vector<int> assembly_owner_entities(const QString& owner,
                                           int dim) const;
  QVariantList entity_bounding_box(int dim, int tag) const;
  QVariantList entity_preview_direction(int dim, int tag,
                                        const QString& owner) const;
  void populate_transform_entity_templates(int dim_filter);
  void populate_boolean_entity_templates(int dim_filter);
  void refresh_occ_entity_template_lists();
  void validate_entity_input(QLineEdit* input, int dim_filter,
                            bool occ_only = false);
  QStringList invalid_entity_tokens(const QString& text, int dim_filter,
                                   bool occ_only) const;
  void append_entity_template(QLineEdit* target, const QString& token);
  // TASK-V02-040：DimTagToken/解析实现下沉到 PhysicalGroupService，
  // 此处保留别名以维持既有签名。
  using DimTagToken = PhysicalGroupService::DimTagToken;
  std::vector<DimTagToken> parse_dim_tag_tokens(const QString& text) const;
  std::vector<std::pair<int, int>> resolve_dim_tags(
      int dim_filter, const std::vector<DimTagToken>& tokens) const;
  std::vector<std::pair<int, int>> resolve_occ_dim_tags(
      int dim_filter, const std::vector<DimTagToken>& tokens) const;
  void append_log(const QString& text);
  void set_mesh_generation_running(bool running);
  QString last_import_error_;
  // 部件/装配通道交给网格面板的模型身份。文件预览和生成结果回读都会
  // 临时切换 Gmsh current model，正式生成前后必须按名称恢复。
  QString external_model_name_;
  QVariantList assembly_instances_;
  QVariantList assembly_sets_;
  // TASK-V02-040：自定义组定义/恢复/校验下沉到 PhysicalGroupService。
  PhysicalGroupService physical_group_service_;
  QHash<QString, int> physical_group_element_counts_;
  QVariantList physical_group_manifest_groups_;

  QComboBox* model_selector_ = nullptr;
  QLineEdit* geo_path_ = nullptr;
  QLabel* entity_summary_ = nullptr;
  QPlainTextEdit* entity_list_ = nullptr;
  QComboBox* entity_dim_ = nullptr;
  QCheckBox* auto_mesh_on_import_ = nullptr;
  QCheckBox* auto_reload_geometry_ = nullptr;
  QCheckBox* use_sample_box_ = nullptr;
  QDoubleSpinBox* size_x_ = nullptr;
  QDoubleSpinBox* size_y_ = nullptr;
  QDoubleSpinBox* size_z_ = nullptr;
  QDoubleSpinBox* mesh_size_ = nullptr;
  QComboBox* mesh_dim_ = nullptr;
  QComboBox* elem_order_ = nullptr;
  QComboBox* msh_version_ = nullptr;
  QCheckBox* optimize_ = nullptr;
  QComboBox* high_order_opt_ = nullptr;
  QComboBox* entity_size_dim_ = nullptr;
  QLineEdit* entity_size_ids_ = nullptr;
  QDoubleSpinBox* entity_size_value_ = nullptr;
  QPushButton* entity_size_apply_ = nullptr;
  QPushButton* entity_size_clear_ = nullptr;

  QComboBox* primitive_kind_ = nullptr;
  QDoubleSpinBox* prim_x_ = nullptr;
  QDoubleSpinBox* prim_y_ = nullptr;
  QDoubleSpinBox* prim_z_ = nullptr;
  QDoubleSpinBox* prim_dx_ = nullptr;
  QDoubleSpinBox* prim_dy_ = nullptr;
  QDoubleSpinBox* prim_dz_ = nullptr;
  QDoubleSpinBox* prim_radius_ = nullptr;
  QPushButton* prim_add_btn_ = nullptr;

  QComboBox* transform_dim_ = nullptr;
  QLineEdit* transform_ids_ = nullptr;
  QComboBox* transform_template_ = nullptr;
  QDoubleSpinBox* trans_dx_ = nullptr;
  QDoubleSpinBox* trans_dy_ = nullptr;
  QDoubleSpinBox* trans_dz_ = nullptr;
  QDoubleSpinBox* rot_x_ = nullptr;
  QDoubleSpinBox* rot_y_ = nullptr;
  QDoubleSpinBox* rot_z_ = nullptr;
  QDoubleSpinBox* rot_ax_ = nullptr;
  QDoubleSpinBox* rot_ay_ = nullptr;
  QDoubleSpinBox* rot_az_ = nullptr;
  QDoubleSpinBox* rot_angle_ = nullptr;
  QDoubleSpinBox* scale_cx_ = nullptr;
  QDoubleSpinBox* scale_cy_ = nullptr;
  QDoubleSpinBox* scale_cz_ = nullptr;
  QDoubleSpinBox* scale_x_ = nullptr;
  QDoubleSpinBox* scale_y_ = nullptr;
  QDoubleSpinBox* scale_z_ = nullptr;

  QComboBox* boolean_dim_ = nullptr;
  QLineEdit* boolean_obj_ids_ = nullptr;
  QLineEdit* boolean_tool_ids_ = nullptr;
  QComboBox* boolean_obj_template_ = nullptr;
  QComboBox* boolean_tool_template_ = nullptr;
  QCheckBox* boolean_remove_obj_ = nullptr;
  QCheckBox* boolean_remove_tool_ = nullptr;

  QComboBox* phys_group_list_ = nullptr;
  QComboBox* phys_group_dim_ = nullptr;
  QLineEdit* phys_group_name_ = nullptr;
  QLineEdit* phys_group_entities_ = nullptr;
  QPushButton* phys_group_add_ = nullptr;
  QPushButton* phys_group_update_ = nullptr;
  QPushButton* phys_group_delete_ = nullptr;
  QLabel* phys_group_feedback_ = nullptr;
  QTableWidget* phys_group_table_ = nullptr;

  QComboBox* field_dim_ = nullptr;
  QLineEdit* field_entities_ = nullptr;
  QDoubleSpinBox* field_dist_min_ = nullptr;
  QDoubleSpinBox* field_dist_max_ = nullptr;
  QDoubleSpinBox* field_size_min_ = nullptr;
  QDoubleSpinBox* field_size_max_ = nullptr;
  QPlainTextEdit* field_list_ = nullptr;
  QList<QPushButton*> mesh_generate_buttons_;
  std::function<QVariantMap()> prism_provider_;
  std::function<QString()> model_token_;
  bool mesh_generation_running_ = false;
  bool mesh_external_busy_ = false;

  QComboBox* algo2d_ = nullptr;
  QComboBox* algo3d_ = nullptr;
  QComboBox* mesh_topology_mode_ = nullptr;
  QSpinBox* smoothing_ = nullptr;

  QLineEdit* output_path_ = nullptr;
  QPlainTextEdit* log_ = nullptr;
  QSet<QLineEdit*> entity_inputs_;
  QLineEdit* active_entity_input_ = nullptr;
  bool gmsh_ready_ = false;
  bool model_loaded_ = false;
};

}  // namespace gmp
