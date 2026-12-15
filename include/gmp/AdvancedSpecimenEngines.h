#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include "gmp/SpecimenMeshBuilder.h"
#include "gmp/VirtualSpecimenService.h"

namespace gmp {

// =============================================================================
// 1. MT2.0 试验前参数可辨识度灵敏度诊断（Fisher Information / CRLB）
// =============================================================================
struct IdentifiabilityRequest {
  QString template_id = QStringLiteral("mt20_notched_plate");
  QString material_id = QStringLiteral("ss304");
  QVariantMap geometry;
  QVariantMap material_overrides;
  double max_strain = 0.08;
  double dic_strain_noise = 1.5e-4;    // 典型 DIC 应变测量噪声 (~150 microstrain)
  double load_cell_noise_kn = 0.05;    // 载荷传感器噪声 (kN)
};

struct IdentifiabilityResult {
  bool ok = false;
  QString error;
  QString template_id;
  QString material_id;
  double condition_number = 0.0;
  double d_optimality_score = 0.0;  // log10(det(FIM)) 综合信息量评分
  QJsonArray parameter_diagnostics; // [{name, nominal, rel_uncertainty_pct, rating}]
  QJsonArray eigenvalues;
  QStringList recommendations;
  QJsonObject to_json() const;
};

// =============================================================================
// 2. MT2.0 本构参数反演（本地快速 LM 标定 + MOOSE Optimization 伴随法作业包）
// =============================================================================
struct CalibrationRequest {
  QString experiment_csv_path;
  QString initial_material_id = QStringLiteral("steel_45");
  double cross_section_area_mm2 = 0.0;  // 可选：CSV 不含应力列时使用
  double gauge_length_mm = 0.0;         // 可选：CSV 不含应变列时使用
  QString hardening_model = QStringLiteral("voce");  // bilinear | voce
  int max_iterations = 60;
  // 可选：同步生成 MOOSE optimization 伴随法 DIC-FEMU 远端作业目录
  QString export_moose_femu_dir;
  QString mesh_path;
};

struct CalibrationResult {
  bool ok = false;
  QString error;
  QString hardening_model;
  int iterations = 0;
  int sample_count = 0;
  double youngs_modulus_gpa = 0.0;
  double yield_strength_mpa = 0.0;
  double hardening_modulus_gpa = 0.0;  // bilinear H 或等效初始硬化斜率
  double voce_saturation_q_mpa = 0.0;  // Voce Q
  double voce_rate_b = 0.0;            // Voce b
  double stress_rmse_mpa = 0.0;
  double r_squared = 0.0;
  QJsonObject material_overrides;      // 可直接回传给 create_specimen_simulation
  QJsonArray fitted_curve;             // [{strain_pct, exp_stress_mpa, fit_stress_mpa}]
  QString moose_femu_dir;              // 若请求导出，返回 MOOSE 伴随反演作业目录
  QString moose_main_input;
  QJsonObject to_json() const;
};

// =============================================================================
// 3. 高级断裂扩展仿真（相场断裂 vinewtonrsls / 内聚力 CohesiveZone）
// =============================================================================
struct FracturePropagationConfig {
  QString case_name = QStringLiteral("fracture_propagation_demo");
  QString template_id = QStringLiteral("ct_fracture");  // ct_fracture | mt20_notched_plate | tensile_dogbone
  QString fracture_model = QStringLiteral("phase_field");  // phase_field | cohesive_zone
  int dim = 2;
  QVariantMap geometry;
  QString material_id = QStringLiteral("al_6061_t6");
  QVariantMap material_overrides;
  double target_displacement = 0.0025;  // m
  double end_time = 10.0;
  int num_steps = 40;
  double length_scale_l0 = 0.0;         // <= 0 时自动按 2.5 * h_tip 计算
  double fracture_energy_gc = 0.0;      // <= 0 时按 K_IC^2*(1-nu^2)/E 自动推算
  double interface_strength_mpa = 0.0;  // cohesive_zone 界面起裂强度，<=0 自动按 0.8*Rm
  QString workspace_dir;
};

struct FracturePropagationOutcome {
  bool ok = false;
  QString error;
  QString fracture_model;
  QString project_dir;
  QString mesh_path;
  QString input_path;
  QString input_text;
  double computed_gc_j_m2 = 0.0;
  double computed_l0_mm = 0.0;
  int node_count = 0;
  int element_count = 0;
  QStringList required_moose_modules;
  QJsonObject to_json() const;
};

// =============================================================================
// 4. 贝叶斯虚拟许用值（Virtual Allowables: A-basis / B-basis + MOOSE UQ 包）
// =============================================================================
struct VirtualAllowablesRequest {
  QString template_id = QStringLiteral("tensile_dogbone");
  QString material_id = QStringLiteral("ti6al4v");
  QVariantMap geometry;
  QVariantMap material_overrides;
  // 离散度系数（CV，例如 0.04 = 4%）
  double yield_cv = 0.045;
  double ultimate_cv = 0.035;
  double modulus_cv = 0.025;
  double geometry_cv = 0.010;
  double design_service_load_kn = 0.0;  // 若 > 0，计算服役载荷下的可靠度与失效概率
  int monte_carlo_samples = 2000;
  int equivalent_batch_size = 30;       // 用于 CMH-17 / MMPDS 容限因子 k_A / k_B
  int random_seed = 20261215;
  QString export_moose_uq_dir;          // 可选：导出 MOOSE stochastic_tools (AffineInvariantDES) 作业包
};

struct VirtualAllowablesResult {
  bool ok = false;
  QString error;
  int sample_count = 0;
  double yield_mean_mpa = 0.0;
  double yield_std_mpa = 0.0;
  double yield_b_basis_mpa = 0.0;       // 90% 可靠度 / 95% 置信度
  double yield_a_basis_mpa = 0.0;       // 99% 可靠度 / 95% 置信度
  double peak_force_mean_kn = 0.0;
  double peak_force_std_kn = 0.0;
  double peak_force_b_basis_kn = 0.0;
  double peak_force_a_basis_kn = 0.0;
  double failure_probability_pct = 0.0;
  double reliability_pct = 100.0;
  QJsonArray force_histogram;           // [{bin_low_kn, bin_high_kn, count}]
  QString moose_uq_dir;
  QString moose_uq_input;
  QJsonObject to_json() const;
};

// =============================================================================
// 5. 活着的虚拟试验机（WebServerControl 在线交互）+ FMI 2.0 / HSRC 联仿包
// =============================================================================
struct LiveControlStepRequest {
  QString base_url;          // 例如 http://127.0.0.1:19000（或传 port_file 自动读取）
  QString port_file;
  QString action = QStringLiteral("status");  // status | get_postprocessors | set_and_continue | continue | terminate
  QStringList postprocessor_names;
  QVariantMap controllable_updates;  // {path: value}，如 {"Functions/load_waveform/scale_factor": 0.5}
  int timeout_ms = 5000;
};

struct LiveControlStepResult {
  bool ok = false;
  QString error;
  QString base_url;
  QString action;
  bool waiting = false;
  QString current_flag;
  QJsonObject postprocessors;
  QJsonObject raw_response;
  QJsonObject to_json() const;
};

struct FmuHsrcExportRequest {
  QString case_name = QStringLiteral("moose_virtual_rig");
  QString moose_input_path;
  QString mesh_path;
  QString output_dir;
  QString moose_executable = QStringLiteral("hc_moose-opt");
  double communication_step_s = 0.05;
  int hsrc_max_iterations = 8;
  double hsrc_rms_tolerance = 0.02;
};

struct FmuHsrcExportResult {
  bool ok = false;
  QString error;
  QString output_dir;
  QString fmu_script_path;
  QString hsrc_driver_path;
  QString build_script_path;
  QString readme_path;
  QStringList generated_files;
  QJsonObject to_json() const;
};

// =============================================================================
// 6. 中机试验客户级交互式 HTML/SVG 试验仿真报告
// =============================================================================
struct TestReportRequest {
  QString title = QString::fromUtf8("虚拟试样仿真与对标分析报告");
  QString customer_name = QString::fromUtf8("中机试验装备股份有限公司");
  QString template_id;
  QString material_id;
  QString output_html_path;
  QJsonObject build_summary;          // create_specimen_simulation 输出（可选）
  QJsonObject estimate_summary;       // estimate_virtual_specimen 输出（可选）
  QJsonObject metrics_summary;        // extract_test_metrics 输出（可选）
  QJsonObject comparison_summary;     // compare_with_experiment_csv 输出（可选）
  QJsonObject calibration_summary;    // calibrate_material_from_csv 输出（可选）
  QJsonObject allowables_summary;     // compute_virtual_allowables 输出（可选）
  QJsonObject compliance_summary;     // correct_machine_compliance 输出（可选）
  QJsonObject hysteresis_summary;     // analyze_cyclic_fatigue_hysteresis 输出（可选）
  QJsonObject doe_summary;            // run_specimen_doe_sweep 输出（可选）
  QJsonObject servo_pid_summary;      // simulate_servo_pid_tracking 输出（可选）
  QJsonObject yield_locus_summary;    // compute_biaxial_yield_locus 输出（可选）
  QJsonObject creep_summary;          // simulate_creep_rupture 输出（可选）
  QJsonObject hydrogen_summary;       // simulate_hydrogen_embrittlement 输出（可选）
  QJsonObject hsrc_summary;           // run_hsrc_hybrid_iteration 输出（可选）
  QString viewport_image_base64;      // 可选：Live GUI 3D 视口截图（直接内嵌报告）
};

struct TestReportResult {
  bool ok = false;
  QString error;
  QString html_path;
  qint64 file_size_bytes = 0;
  QJsonObject to_json() const;
};

// =============================================================================
// 7. 端到端数字孪生闭环自动标定（实测 CSV -> 本构反演 -> 前后误差对比 -> 虚拟许用值）
// =============================================================================
struct AutoTwinCalibrationRequest {
  QString experiment_csv_path;
  QString template_id = QStringLiteral("tensile_dogbone");
  QString initial_material_id = QStringLiteral("steel_45");
  QVariantMap geometry;
  QString hardening_model = QStringLiteral("voce");  // voce | bilinear
  double cross_section_area_mm2 = 0.0;
  double gauge_length_mm = 0.0;
  double yield_cv = 0.04;
  int monte_carlo_samples = 1500;
  QString output_dir;  // 导出对标 CSV 与标定材料卡 JSON
};

struct AutoTwinCalibrationResult {
  bool ok = false;
  QString error;
  double baseline_rmse_mpa = 0.0;
  double calibrated_rmse_mpa = 0.0;
  double rmse_reduction_pct = 0.0;
  double r_squared = 0.0;
  QString comparison_csv_path;
  QString calibrated_card_json_path;
  CalibrationResult calibration;
  IdentifiabilityResult identifiability;
  VirtualAllowablesResult allowables;
  QJsonArray overlay_curve;  // [{strain_pct, exp_stress_mpa, baseline_stress_mpa, calibrated_stress_mpa}]
  QJsonObject to_json() const;
};

// =============================================================================
// 8. ISO 16842 平面双轴屈服面分析（Hill48 各向异性 vs. von Mises 各向同性）
// =============================================================================
struct BiaxialYieldLocusRequest {
  QString material_id = QStringLiteral("ss304");
  QVariantMap material_overrides;
  double arm_width_mm = 30.0;
  double thickness_mm = 3.0;
  double r0 = 1.65;       // 轧制方向 0° Lankford 厚向异性系数
  double r45 = 1.25;      // 45° Lankford 系数
  double r90 = 1.95;      // 横向 90° Lankford 系数
  double machine_axis_capacity_kn = 100.0;  // 单轴作动器额定载荷 (默认 SDS-100-BIAX)
  QString output_csv_path;
};

struct BiaxialYieldLocusResult {
  bool ok = false;
  QString error;
  QString material_id;
  double sigma0_mpa = 0.0;
  double r0 = 1.0;
  double r45 = 1.0;
  double r90 = 1.0;
  double r_bar = 1.0;                     // 平均厚向异性系数 r̄ = (r0 + 2*r45 + r90)/4
  double delta_r = 0.0;                   // 平面各向异性 Δr = (r0 - 2*r45 + r90)/2
  double hill_F = 0.5;
  double hill_G = 0.5;
  double hill_H = 0.5;
  double equibiaxial_ratio = 1.0;         // σ_b / σ_0
  double transverse_ratio = 1.0;          // σ_90 / σ_0
  double pure_shear_ratio = 0.577;        // τ_y / σ_0
  double max_axis_load_kn = 0.0;
  QJsonArray hill48_locus;                // [{angle_deg, sigma_x_mpa, sigma_y_mpa, triaxiality}]
  QJsonArray vonmises_locus;              // [{angle_deg, sigma_x_mpa, sigma_y_mpa}]
  QJsonArray test_paths;                  // 5 条标准 ISO 16842 十字试验路径与作动器力
  QString output_csv_path;
  QJsonObject to_json() const;
};

// =============================================================================
// 9. 中机试验 LIMS / 上位机一体化白标交付包导出
// =============================================================================
struct LimsBundleRequest {
  QString case_name = QStringLiteral("sinomach_digital_twin");
  QString customer_name = QString::fromUtf8("中机试验装备股份有限公司");
  VirtualTestConfig specimen_config;
  QString output_dir;
  double target_frequency_hz = 1.0;
  QJsonObject build_summary;
  QJsonObject estimate_summary;
  QJsonObject metrics_summary;
  QJsonObject comparison_summary;
  QJsonObject calibration_summary;
  QJsonObject allowables_summary;
  QJsonObject compliance_summary;
  QJsonObject hysteresis_summary;
  QJsonObject doe_summary;
  QJsonObject servo_pid_summary;
  QJsonObject yield_locus_summary;
  QJsonObject creep_summary;
  QJsonObject hydrogen_summary;
  QJsonObject hsrc_summary;
  QString viewport_image_base64;
};

struct LimsBundleResult {
  bool ok = false;
  QString error;
  QString bundle_dir;
  QString manifest_json_path;
  QString report_html_path;
  QString procedure_md_path;
  QString waveform_csv_path;
  QString servo_pid_json_path;
  QString material_card_json_path;
  QJsonArray files;  // [{name, path, size_bytes, sha256}]
  QJsonObject to_json() const;
};

// =============================================================================
// 10. 高温持久蠕变（GB/T 2039 / Norton 三阶段 + Larson-Miller 寿命外推）
// =============================================================================
struct CreepRuptureRequest {
  QString material_id = QStringLiteral("inconel_718");
  double temperature_c = 650.0;
  double applied_stress_mpa = 520.0;
  double duration_hours = 0.0;  // <= 0 自动推进至断裂寿命
  QString output_csv_path;
};

struct CreepRuptureResult {
  bool ok = false;
  QString error;
  QString material_id;
  double temperature_c = 0.0;
  double applied_stress_mpa = 0.0;
  double min_creep_rate_per_hr = 0.0;
  double rupture_time_hr = 0.0;
  double rupture_strain_pct = 0.0;
  double larson_miller_p = 0.0;
  double allowable_stress_10kh_mpa = 0.0;
  double allowable_stress_100kh_mpa = 0.0;
  double tertiary_onset_hr = 0.0;
  QString recommended_machine;
  QJsonArray creep_curve;  // [{time_hr, creep_strain_pct, creep_rate_per_hr, damage}]
  QString output_csv_path;
  QJsonObject to_json() const;
};

// =============================================================================
// 11. 临氢环境慢应变速率拉伸（GB/T 34542 / ASTM G129 SSRT 氢脆敏感评估）
// =============================================================================
struct HydrogenSsrtRequest {
  QString material_id = QStringLiteral("steel_45");
  double hydrogen_pressure_mpa = 35.0;  // 35 MPa / 70 MPa 高压氢环境
  double temperature_c = 25.0;
  double strain_rate_per_s = 1e-5;
  QString output_csv_path;
};

struct HydrogenSsrtResult {
  bool ok = false;
  QString error;
  QString material_id;
  double hydrogen_pressure_mpa = 0.0;
  double strain_rate_per_s = 0.0;
  double lattice_hydrogen_ppm = 0.0;
  double air_elongation_pct = 0.0;
  double h2_elongation_pct = 0.0;
  double air_uts_mpa = 0.0;
  double h2_uts_mpa = 0.0;
  double hei_elongation_pct = 0.0;     // 断后伸长率损失指数 (%)
  double hei_strength_pct = 0.0;       // 抗拉强度损失指数 (%)
  QString risk_grade;                  // immune | low | moderate | severe
  QString recommended_machine;
  QJsonArray comparison_curve;         // [{strain_pct, air_stress_mpa, h2_stress_mpa}]
  QString output_csv_path;
  QJsonObject to_json() const;
};

// =============================================================================
// 12. Chaboche 多背应力循环随动硬化与非对称棘轮效应仿真
// =============================================================================
struct ChabocheRatchetingRequest {
  QString material_id = QStringLiteral("ss304");
  double mean_stress_mpa = 95.0;
  double stress_amplitude_mpa = 235.0;
  int num_cycles = 8;
  QString output_csv_path;
};

struct ChabocheRatchetingResult {
  bool ok = false;
  QString error;
  QString material_id;
  double mean_stress_mpa = 0.0;
  double stress_amplitude_mpa = 0.0;
  int num_cycles = 0;
  double first_cycle_peak_strain_pct = 0.0;
  double final_peak_strain_pct = 0.0;
  double total_ratcheting_strain_pct = 0.0;
  double steady_ratcheting_rate_pct_per_cycle = 0.0;
  double mean_hysteresis_energy_mj_per_mm3 = 0.0;
  QString shakedown_regime;  // elastic_shakedown | plastic_shakedown | progressive_ratcheting
  QJsonArray ratcheting_curve;  // [{strain_pct, stress_mpa, cycle}]
  QJsonArray cycle_summary;     // [{cycle, peak_strain_pct, ratchet_strain_pct, energy_mj_mm3}]
  QString output_csv_path;
  QJsonObject to_json() const;
};

// =============================================================================
// 13. 多批次贝叶斯后验更新与主动学习补测推荐（Bayesian Active Learning）
// =============================================================================
struct BayesianActiveLearningRequest {
  QString material_id = QStringLiteral("ti6al4v");
  double prior_yield_mean_mpa = 0.0;
  double prior_yield_std_mpa = 0.0;
  QJsonArray observed_batches;  // [{batch_id, yield_mpa, temp_c, strain_rate}]
  double target_ci_half_width_mpa = 15.0;
};

struct BayesianActiveLearningResult {
  bool ok = false;
  QString error;
  QString material_id;
  int observed_count = 0;
  double prior_mean_mpa = 0.0;
  double prior_std_mpa = 0.0;
  double prior_a_basis_mpa = 0.0;
  double posterior_mean_mpa = 0.0;
  double posterior_std_mpa = 0.0;
  double posterior_a_basis_mpa = 0.0;
  double posterior_b_basis_mpa = 0.0;
  double ci_reduction_pct = 0.0;
  double allowable_gain_mpa = 0.0;
  QString recommended_next_test;
  QJsonArray candidate_experiments;  // [{condition, expected_info_gain, projected_a_basis_gain_mpa, cost_efficiency}]
  QJsonObject to_json() const;
};

// =============================================================================
// 14. HSRC 离线迭代混合试验闭环 + 前馈逆补偿器（对标 MTS HSRC / MAC）
// =============================================================================
struct HsrcHybridIterationRequest {
  QString case_name = QStringLiteral("sinomach_hsrc_hybrid");
  QString template_id = QStringLiteral("tensile_dogbone");
  QString material_id = QStringLiteral("steel_45");
  int max_iterations = 8;
  double rms_tolerance_pct = 1.5;
  double actuator_lag_ms = 18.0;
  double cross_coupling_gain = 0.14;
  bool enable_mac_compensator = true;
  QString output_csv_path;
};

struct HsrcHybridIterationResult {
  bool ok = false;
  QString error;
  QString case_name;
  bool converged = false;
  int iterations_run = 0;
  double initial_rms_error_pct = 0.0;
  double final_rms_error_pct = 0.0;
  double error_reduction_pct = 0.0;
  double peak_force_kn = 0.0;
  bool mac_compensator_enabled = true;
  QJsonArray convergence_history;  // [{iteration, disp_rms_err_pct, force_rms_err_pct, peak_lag_ms}]
  QJsonArray interface_curve;      // [{time_s, target_mm, iter1_mm, final_mm, force_kn}]
  QString output_csv_path;
  QJsonObject to_json() const;
};

class AdvancedSpecimenEngines {
 public:
  static IdentifiabilityResult analyze_identifiability(
      const IdentifiabilityRequest& req);

  static CalibrationResult calibrate_material_from_csv(
      const CalibrationRequest& req);

  static FracturePropagationOutcome create_fracture_propagation_simulation(
      const FracturePropagationConfig& cfg);

  static VirtualAllowablesResult compute_virtual_allowables(
      const VirtualAllowablesRequest& req);

  static LiveControlStepResult interact_live_moose_control(
      const LiveControlStepRequest& req);

  static FmuHsrcExportResult export_fmu_hsrc_package(
      const FmuHsrcExportRequest& req);

  static TestReportResult generate_html_test_report(
      const TestReportRequest& req);

  static AutoTwinCalibrationResult auto_calibrate_digital_twin(
      const AutoTwinCalibrationRequest& req);

  static BiaxialYieldLocusResult compute_biaxial_yield_locus(
      const BiaxialYieldLocusRequest& req);

  static LimsBundleResult export_sinomach_lims_bundle(
      const LimsBundleRequest& req);

  static CreepRuptureResult simulate_creep_rupture(
      const CreepRuptureRequest& req);

  static HydrogenSsrtResult simulate_hydrogen_embrittlement(
      const HydrogenSsrtRequest& req);

  static ChabocheRatchetingResult simulate_chaboche_ratcheting(
      const ChabocheRatchetingRequest& req);

  static BayesianActiveLearningResult update_bayesian_allowables_active_learning(
      const BayesianActiveLearningRequest& req);

  static HsrcHybridIterationResult run_hsrc_hybrid_iteration(
      const HsrcHybridIterationRequest& req);
};

}  // namespace gmp
