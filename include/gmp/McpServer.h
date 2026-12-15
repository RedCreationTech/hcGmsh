#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTcpServer>

#include "gmp/VirtualSpecimenService.h"

namespace gmp {

struct McpServerConfig {
  QString default_workspace;     // 默认试样项目输出目录
  QString lims_base_url;         // LIMS Facade 地址（默认继承 GMP_LIMS_BASE_URL 或 http://127.0.0.1:8200）
  QString gui_bridge_url;        // Live GUI Bridge 地址（空串表示纯无头模式）
  QString gui_bridge_token;      // 可选 GUI 桥 Bearer Token
  QString http_auth_token;       // 可选 Streamable HTTP Bearer Token
};

// hcGmsh MCP 协议核心处理器（支持 JSON-RPC 2.0 / MCP 2025-03-26 & 2024-11-05）。
// 可被 stdio 入口、Streamable HTTP 服务端及 CTest 单元测试直接驱动。
class McpServer : public QObject {
  Q_OBJECT
 public:
  explicit McpServer(const McpServerConfig& config = McpServerConfig(),
                     QObject* parent = nullptr);

  const McpServerConfig& config() const { return config_; }
  void set_config(const McpServerConfig& config) { config_ = config; }

  // 处理单条 JSON-RPC 2.0 请求。对于通知（无 id），返回空对象且 *has_response=false。
  QJsonObject handle_request(const QJsonObject& request,
                             bool* has_response = nullptr);

  // 直接按名称调用工具（便于测试与内部转发）。
  QJsonObject call_tool(const QString& name, const QJsonObject& arguments,
                        bool* is_error = nullptr);

  // 启动 Streamable HTTP 监听（POST /mcp, GET /healthz）。
  bool start_http(const QString& host, quint16 port, QString* error = nullptr);
  quint16 http_port() const;

 private:
  QJsonObject handle_initialize(const QJsonObject& params);
  QJsonObject handle_tools_list();
  QJsonObject handle_tools_call(const QJsonObject& params);
  QJsonObject handle_resources_list();
  QJsonObject handle_resources_read(const QJsonObject& params);
  QJsonObject handle_prompts_list();
  QJsonObject handle_prompts_get(const QJsonObject& params);

  // 15 个核心工具实现
  QJsonObject tool_list_specimen_templates();
  QJsonObject tool_list_material_presets();
  QJsonObject tool_check_simulation_backend(const QJsonObject& args);
  QJsonObject tool_estimate_virtual_specimen(const QJsonObject& args);
  QJsonObject tool_create_specimen_simulation(const QJsonObject& args,
                                              bool* is_error);
  QJsonObject tool_build_specimen_mesh(const QJsonObject& args, bool* is_error);
  QJsonObject tool_get_moose_input_preview(const QJsonObject& args,
                                           bool* is_error);
  QJsonObject tool_validate_simulation_workflow(const QJsonObject& args,
                                                bool* is_error);
  QJsonObject tool_export_job_snapshot(const QJsonObject& args, bool* is_error);
  QJsonObject tool_submit_remote_job(const QJsonObject& args, bool* is_error);
  QJsonObject tool_run_local_moose_job(const QJsonObject& args, bool* is_error);
  QJsonObject tool_get_job_status(const QJsonObject& args, bool* is_error);
  QJsonObject tool_fetch_job_results(const QJsonObject& args, bool* is_error);
  QJsonObject tool_extract_test_metrics(const QJsonObject& args,
                                        bool* is_error);
  QJsonObject tool_compare_with_experiment_csv(const QJsonObject& args,
                                               bool* is_error);
  QJsonObject tool_capture_viewport_snapshot(const QJsonObject& args,
                                             bool* is_error);
  // Phase 2–4 高级工具（MT2.0 / 断裂扩展 / 虚拟许用值 / 在线控制 / FMI-HSRC / 客户报告）
  QJsonObject tool_analyze_specimen_identifiability(const QJsonObject& args,
                                                    bool* is_error);
  QJsonObject tool_calibrate_material_from_csv(const QJsonObject& args,
                                               bool* is_error);
  QJsonObject tool_create_fracture_propagation_simulation(
      const QJsonObject& args, bool* is_error);
  QJsonObject tool_compute_virtual_allowables(const QJsonObject& args,
                                              bool* is_error);
  QJsonObject tool_interact_live_moose_control(const QJsonObject& args,
                                               bool* is_error);
  QJsonObject tool_export_fmu_hsrc_package(const QJsonObject& args,
                                           bool* is_error);
  QJsonObject tool_generate_test_report(const QJsonObject& args,
                                        bool* is_error);
  // Phase 5 工业闭环与 GUI 编排工具（视口/曲线/录制、机架柔度补偿、参数 DOE 扫描）
  QJsonObject tool_control_gui_viewport(const QJsonObject& args,
                                        bool* is_error);
  QJsonObject tool_record_gui_video(const QJsonObject& args, bool* is_error);
  QJsonObject tool_correct_machine_compliance(const QJsonObject& args,
                                              bool* is_error);
  QJsonObject tool_run_specimen_doe_sweep(const QJsonObject& args,
                                          bool* is_error);
  QJsonObject tool_analyze_cyclic_fatigue_hysteresis(const QJsonObject& args,
                                                     bool* is_error);
  // Phase 8 中机试验主机选型与国标/ASTM 试验规程波形包
  QJsonObject tool_recommend_testing_machine(const QJsonObject& args,
                                             bool* is_error);
  QJsonObject tool_generate_test_procedure(const QJsonObject& args,
                                           bool* is_error);
  // Phase 11 伺服 PID 闭环跟踪仿真与数字孪生实测自动标定闭环
  QJsonObject tool_simulate_servo_pid_tracking(const QJsonObject& args,
                                               bool* is_error);
  QJsonObject tool_auto_calibrate_digital_twin(const QJsonObject& args,
                                               bool* is_error);
  // Phase 12 ISO 16842 平面双轴屈服面与中机 LIMS 一体化白标交付包
  QJsonObject tool_compute_biaxial_yield_locus(const QJsonObject& args,
                                               bool* is_error);
  QJsonObject tool_export_sinomach_lims_bundle(const QJsonObject& args,
                                               bool* is_error);
  // Phase 13–14 高温蠕变 / 临氢 SSRT / Chaboche 棘轮 / 贝叶斯主动学习 / HSRC 混合迭代
  QJsonObject tool_simulate_creep_rupture(const QJsonObject& args,
                                          bool* is_error);
  QJsonObject tool_simulate_hydrogen_embrittlement(const QJsonObject& args,
                                                   bool* is_error);
  QJsonObject tool_simulate_chaboche_ratcheting(const QJsonObject& args,
                                                bool* is_error);
  QJsonObject tool_update_bayesian_allowables_active_learning(
      const QJsonObject& args, bool* is_error);
  QJsonObject tool_run_hsrc_hybrid_iteration(const QJsonObject& args,
                                             bool* is_error);

  // Live GUI Bridge HTTP 转发辅助（无 GUI 在线时静默回退无头）
  bool call_gui_bridge(const QString& method, const QJsonObject& params,
                       QJsonObject* result, QString* error = nullptr,
                       int timeout_ms = 4000);
  bool probe_gui_bridge(QJsonObject* health = nullptr);

  void on_http_connection();
  void process_http_socket(QTcpSocket* socket);

  McpServerConfig config_;
  QString session_id_;
  QString latest_project_path_;
  QString latest_mesh_path_;
  QString latest_input_path_;
  QString latest_input_text_;
  QString latest_report_;
  QString latest_snapshot_dir_;
  QString latest_job_id_;
  QString latest_result_csv_;
  QJsonObject latest_build_json_;
  QJsonObject latest_estimate_json_;
  QJsonObject latest_metrics_json_;
  QJsonObject latest_comparison_json_;
  QJsonObject latest_calibration_json_;
  QJsonObject latest_allowables_json_;
  QJsonObject latest_compliance_json_;
  QJsonObject latest_hysteresis_json_;
  QJsonObject latest_doe_json_;
  QJsonObject latest_servo_pid_json_;
  QJsonObject latest_yield_locus_json_;
  QJsonObject latest_creep_json_;
  QJsonObject latest_hydrogen_json_;
  QJsonObject latest_hsrc_json_;
  QTcpServer* http_server_ = nullptr;
};

}  // namespace gmp
