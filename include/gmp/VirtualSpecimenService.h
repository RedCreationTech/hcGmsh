#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include "gmp/ApplicationProfile.h"
#include "gmp/ProjectDocument.h"
#include "gmp/ProjectStore.h"
#include "gmp/SnapshotService.h"
#include "gmp/SpecimenMeshBuilder.h"

namespace gmp {

// 内置工程材料卡（SI 单位：Pa, K, kg/m^3, W/(m·K), J/(kg·K)）。
struct SpecimenMaterialPreset {
  QString id;
  QString display_name;
  QString category;            // carbon_steel | stainless_steel | aluminum | titanium | superalloy
  double youngs_modulus = 210e9;       // Pa
  double poissons_ratio = 0.30;
  double yield_strength = 355e6;       // Pa (Rp0.2)
  double ultimate_strength = 600e6;    // Pa (Rm)
  double hardening_modulus = 1.8e9;    // Pa
  double fracture_strain = 0.18;       // 名义断后伸长率
  double fracture_toughness_kic = 55e6; // Pa*sqrt(m)
  double density = 7850.0;             // kg/m^3
  double thermal_conductivity = 49.8;  // W/(m·K)
  double specific_heat = 460.0;        // J/(kg·K)
  double thermal_expansion = 1.15e-5;  // 1/K
  double reference_temp_k = 293.15;    // K
  QString notes;
};

// 虚拟试样加载与控制参数（对应 MTS TestSuite / MOOSE 虚拟试验机语义）。
struct VirtualTestConfig {
  QString case_name = QStringLiteral("virtual_specimen_test");
  QString template_id = QStringLiteral("tensile_dogbone");
  int dim = 3;
  QVariantMap geometry;
  double mesh_size = 0.0;
  double refined_mesh_size = 0.0;
  int elem_order = 1;

  QString material_id = QStringLiteral("steel_45");
  QVariantMap material_overrides;  // 可覆写 youngs_modulus/yield_strength 等

  // 加载与控制模式：
  // displacement_ramp | cyclic_lcf | pid_strain_control
  QString loading_mode = QStringLiteral("displacement_ramp");
  double target_displacement = 0.004;   // m（压缩自动取负向；CT 取单侧销孔张开位移）
  double target_strain = 0.08;          // 仅 pid_strain_control 或自动推算位移时使用
  double end_time = 10.0;               // s
  int num_steps = 20;
  int cyclic_cycles = 3;                // cyclic_lcf 循环周次
  double friction_coefficient = 0.15;   // compression_cylinder 库仑摩擦系数
  bool elastic_only = false;            // true 时退化为纯线弹性（如线弹性 CT K_I）

  // TMF / 高温参数
  double furnace_temp_k = 873.15;       // 600°C
  double grip_temp_k = 323.15;          // 50°C
  QString tmf_phase = QStringLiteral("isothermal");  // isothermal | in_phase | out_of_phase

  // 试验机安全校核与在线控制
  double machine_capacity_kn = 0.0;     // <= 0 时自动推荐中机试验标准机型
  double max_stroke_mm = 100.0;
  bool enable_web_server_control = false;

  // 输出落盘路径
  QString workspace_dir;                // 项目输出根目录（必填）
  QString application_profile_id = QStringLiteral("hc_moose-opt");
  bool export_snapshot = true;
};

// 毫秒级解析预检结果（对标并超越 MTS TestSuite Virtual Specimen 防撞机预检）。
struct VirtualSpecimenEstimate {
  bool ok = false;
  QString error;
  QString template_id;
  QString material_id;
  double cross_section_area_mm2 = 0.0;
  double gauge_length_mm = 0.0;
  double elastic_stiffness_kn_per_mm = 0.0;
  double yield_force_kn = 0.0;
  double peak_force_kn = 0.0;
  double estimated_stroke_mm = 0.0;
  double nominal_strain_rate_per_s = 0.0;
  double thermal_strain_pct = 0.0;
  double ct_estimated_fq_kn = 0.0;
  double ct_shape_factor = 0.0;

  double evaluated_machine_capacity_kn = 100.0;
  double recommended_machine_capacity_kn = 100.0;
  double load_utilization_pct = 0.0;
  double stroke_utilization_pct = 0.0;
  QString safety_status = QStringLiteral("safe");  // safe | caution | overload_risk
  QStringList warnings;
  QStringList recommendations;
  QJsonArray preview_curve;  // [{disp_mm, force_kn, eng_strain_pct, eng_stress_mpa}]

  QJsonObject to_json() const;
};

// 完整试样仿真装配结果。
struct VirtualSpecimenBuildOutcome {
  bool ok = false;
  QString error;
  QString project_path;       // 生成的 .gmp.yaml（可直接用 gmp_ise 打开）
  QString mesh_path;          // 生成的 .msh
  QString geo_path;           // 保留的 .geo
  QString input_path;         // 生成的 MOOSE .i
  QString input_text;
  QString generation_report;
  QString snapshot_dir;       // 导出的 Snapshot v2 目录（若启用）
  QJsonObject snapshot_manifest;
  SpecimenMeshOutcome mesh_outcome;
  VirtualSpecimenEstimate estimate;
  QStringList validation_warnings;
  QStringList validation_errors;

  QJsonObject to_json() const;
};

// 虚拟试验力学指标提取结果。
struct MechanicalMetricsResult {
  bool ok = false;
  QString error;
  QString csv_path;
  int sample_count = 0;
  double youngs_modulus_gpa = 0.0;
  double yield_strength_rp02_mpa = 0.0;
  double ultimate_strength_rm_mpa = 0.0;
  double peak_force_kn = 0.0;
  double displacement_at_peak_mm = 0.0;
  double max_strain_pct = 0.0;
  double peak_j_integral_kj_m2 = 0.0;
  double peak_ki_mpa_sqrt_m = 0.0;
  bool has_fracture_metrics = false;
  QJsonArray curve_summary;  // 降采样曲线点（供 AI / 前端直接绘图）
  QJsonObject to_json() const;
};

// 仿真与物理试验机实测 CSV 对比结果。
struct ExperimentComparisonResult {
  bool ok = false;
  QString error;
  int aligned_points = 0;
  double stiffness_error_pct = 0.0;
  double yield_error_pct = 0.0;
  double peak_load_error_pct = 0.0;
  double curve_rmse_kn = 0.0;
  double curve_nrmse_pct = 0.0;
  MechanicalMetricsResult simulation_metrics;
  MechanicalMetricsResult experiment_metrics;
  QJsonObject to_json() const;
};

// 试验机机架柔度（Load-Frame Compliance）补偿与横梁/引伸计误差分析结果。
struct ComplianceCorrectionResult {
  bool ok = false;
  QString error;
  QString mode;  // remove_compliance | simulate_crosshead
  double frame_stiffness_kn_per_mm = 0.0;
  double max_force_kn = 0.0;
  double max_frame_deflection_mm = 0.0;
  double raw_stiffness_kn_per_mm = 0.0;
  double corrected_stiffness_kn_per_mm = 0.0;
  double apparent_modulus_gpa = 0.0;
  double corrected_modulus_gpa = 0.0;
  double modulus_error_pct = 0.0;
  int sample_count = 0;
  QString corrected_csv_path;
  QJsonArray comparison_curve;
  QJsonObject to_json() const;
};

// 低周疲劳（LCF）循环滞回环能量耗散与 Coffin-Manson 寿命预估结果。
struct CyclicHysteresisResult {
  bool ok = false;
  QString error;
  QString csv_path;
  int sample_count = 0;
  double peak_tensile_force_kn = 0.0;
  double peak_compressive_force_kn = 0.0;
  double max_stress_mpa = 0.0;
  double min_stress_mpa = 0.0;
  double stress_amplitude_mpa = 0.0;
  double mean_stress_mpa = 0.0;
  double stress_ratio_r = -1.0;
  double max_strain_pct = 0.0;
  double min_strain_pct = 0.0;
  double total_strain_amplitude_pct = 0.0;
  double plastic_strain_amplitude_pct = 0.0;
  double hysteresis_energy_mj_per_mm3 = 0.0;
  double coffin_manson_estimated_cycles_nf = 0.0;
  QJsonArray hysteresis_loop;
  QJsonObject to_json() const;
};

// 中机试验 / 通用试验机型号档案（用于智能选型、夹具配套与柔度预测）。
struct TestingMachineProfile {
  QString model_id;                // 如 DNS-100, SDS-100, RDL-100-HT
  QString display_name;
  QString series;                  // electromechanical | servo_hydraulic | high_temp_tmf | heavy_universal
  double capacity_kn = 100.0;
  double max_stroke_mm = 150.0;
  double frame_stiffness_kn_per_mm = 220.0;
  double max_frequency_hz = 0.0;   // 0 表示准静态机型
  double max_furnace_temp_c = 25.0;
  QString accuracy_class = QStringLiteral("0.5级 (ISO 7500-1 / JJG 139)");
  QString notes;
  QJsonObject to_json() const;
};

struct MachineRecommendationResult {
  bool ok = false;
  QString error;
  QString recommended_model_id;
  QString recommended_display_name;
  double recommended_capacity_kn = 100.0;
  double load_utilization_pct = 0.0;
  double predicted_compliance_error_pct = 0.0;
  QString recommended_grip;
  QString recommended_extensometer;
  QStringList selection_reasons;
  QJsonArray candidates;  // 按综合适配度降序排列的候选机型列表
  QJsonObject to_json() const;
};

// 标准试验规程（GB/T / ASTM SOP + 控制器目标波形 CSV）导出结果。
struct TestProcedureResult {
  bool ok = false;
  QString error;
  QString standard_ref;
  QString control_method;
  QString procedure_md_path;
  QString waveform_csv_path;
  QString procedure_json_path;
  double load_alarm_kn = 0.0;
  double stroke_alarm_mm = 0.0;
  double extensometer_removal_strain_pct = 0.0;
  int waveform_points = 0;
  QJsonObject machine_recommendation;
  QJsonArray steps;
  QJsonObject to_json() const;
};

// 电液伺服 / 电子万能试验机 PID 闭环与作动器饱和仿真请求与结果。
struct ServoPidSimulationRequest {
  VirtualTestConfig specimen_config;
  QString waveform = QStringLiteral("sine_lcf");  // ramp | sine_lcf | triangle_lcf
  double frequency_hz = 1.0;          // 循环波形频率 (Hz)
  double duration_s = 3.0;            // 总仿真时长 (s)
  double sample_rate_hz = 200.0;      // 控制器离散采样率 (Hz)
  double kp = 0.0;                    // <= 0 时按试样+机架耦合刚度自动整定
  double ki = 0.0;
  double kd = 0.0;
  double valve_bandwidth_hz = 35.0;   // 伺服阀/驱动器闭环带宽 (Hz)
  double damping_ratio = 0.72;        // 作动器等效阻尼比
  double max_velocity_mm_s = 40.0;    // 作动器最大速率 / 伺服阀流量饱和上限
  double frame_stiffness_kn_per_mm = 0.0;  // <= 0 时自动取推荐中机试验机型刚度
  double sensor_noise_mm = 0.002;     // 位移传感器白噪声幅值 (mm)
  QString output_csv_path;            // 可选：导出闭环跟踪 CSV
};

struct ServoPidSimulationResult {
  bool ok = false;
  QString error;
  QString waveform;
  QString machine_model_id;
  double frame_stiffness_kn_per_mm = 220.0;
  double specimen_stiffness_kn_per_mm = 0.0;
  double used_kp = 0.0;
  double used_ki = 0.0;
  double used_kd = 0.0;
  double recommended_kp = 0.0;
  double recommended_ki = 0.0;
  double recommended_kd = 0.0;
  double rms_tracking_error_mm = 0.0;
  double max_tracking_error_mm = 0.0;
  double overshoot_pct = 0.0;
  double phase_lag_deg = 0.0;
  double valve_saturation_pct = 0.0;
  double peak_force_kn = 0.0;
  QString stability_status = QStringLiteral("stable");  // stable | underdamped | saturated | oscillatory
  QStringList recommendations;
  QString output_csv_path;
  QJsonArray tracking_curve;  // [{time_s, cmd_mm, actual_mm, force_kn, error_mm, valve_pct}]
  QJsonObject to_json() const;
};

class VirtualSpecimenService {
 public:
  static QList<SpecimenMaterialPreset> material_presets();
  static SpecimenMaterialPreset resolve_material(
      const QString& material_id, const QVariantMap& overrides = QVariantMap(),
      bool* preset_found = nullptr);
  static QJsonObject material_to_json(const SpecimenMaterialPreset& mat);

  // 秒级解析试算与试验机量程/行程防撞机预检。
  static VirtualSpecimenEstimate estimate(const VirtualTestConfig& config);

  // 端到端建立高保真试样仿真：
  // 1. 生成参数化 OCC/Gmsh 试样网格与 PhysicalGroupManifest；
  // 2. 装配 ProjectData + ProjectDocument (schema v2) 并写入 .gmp.yaml；
  // 3. 生成含虚拟 Load Cell / 引伸计 / DIC / Contact / DomainIntegral 的 .i；
  // 4. 校验并导出 Snapshot v2（可直接提交 LIMS/C06 远程求解）。
  static VirtualSpecimenBuildOutcome create_simulation(
      const VirtualTestConfig& config);

  // 从虚拟试验 CSV 输出中自动提取国标/ASTM 力学指标。
  static MechanicalMetricsResult extract_metrics_from_csv(
      const QString& csv_path, double cross_section_area_m2 = 0.0,
      double gauge_length_m = 0.0);

  // 对比仿真 CSV 与物理试验机实测 CSV。
  static ExperimentComparisonResult compare_with_experiment_csv(
      const QString& sim_csv_path, const QString& exp_csv_path,
      double cross_section_area_m2 = 0.0, double gauge_length_m = 0.0);

  // 试验机机架柔度补偿（横梁位移 δ_crosshead = δ_specimen + F / K_frame）：
  // - remove_compliance: 从横梁位移中剔除机架弹性变形，还原真实试样模量与曲线；
  // - simulate_crosshead: 将机架柔度叠加到虚拟试验曲线上，量化无引伸计横梁测量的模量偏差。
  static ComplianceCorrectionResult correct_machine_compliance(
      const QString& csv_path, double frame_stiffness_kn_per_mm,
      const QString& mode = QStringLiteral("remove_compliance"),
      double cross_section_area_m2 = 0.0, double gauge_length_m = 0.0,
      const QString& output_csv_path = QString());

  // 低周疲劳滞回环解析（Green 闭环积分求塑性耗散功 + Coffin-Manson 寿命估算）。
  static CyclicHysteresisResult analyze_cyclic_hysteresis(
      const QString& csv_path, double youngs_modulus_gpa = 210.0,
      double fatigue_ductility_coeff = 0.45,
      double fatigue_ductility_exp = -0.58);

  // 中机试验（SINOMACH）机型选型库与自动适配推荐（含夹具/引伸计/机架柔度误差预测）。
  static QList<TestingMachineProfile> testing_machine_catalog();
  static MachineRecommendationResult recommend_testing_machine(
      const VirtualTestConfig& config, double target_frequency_hz = 0.0);

  // 生成符合 GB/T 228.1 / ASTM E399 / E606 / E2368 / ISO 16842 的标准试验规程（SOP + 控制波形 CSV）。
  static TestProcedureResult generate_test_procedure(
      const VirtualTestConfig& config, const QString& output_dir,
      double target_frequency_hz = 0.0);

  // 电液伺服 / 电子万能试验机 PID 闭环跟踪、作动器速率饱和与自动整定仿真。
  static ServoPidSimulationResult simulate_servo_pid_tracking(
      const ServoPidSimulationRequest& req);
};

}  // namespace gmp
