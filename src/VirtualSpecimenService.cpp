#include "gmp/VirtualSpecimenService.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextStream>

#include <algorithm>
#include <cmath>

#include "gmp/MooseInputGenerator.h"
#include "gmp/MooseSnapshot.h"
#include "gmp/PropertyBag.h"
#include "gmp/ResultData.h"

namespace gmp {

namespace {

constexpr double kPi = 3.14159265358979323846;

QString sanitize_id(const QString& raw, const QString& fallback) {
  QString s = raw.trimmed();
  s.replace(QRegularExpression("[^A-Za-z0-9_-]+"), "_");
  while (s.startsWith('_')) s.remove(0, 1);
  while (s.endsWith('_')) s.chop(1);
  return s.isEmpty() ? fallback : s;
}

double override_double(const QVariantMap& m, const QString& key, double def) {
  if (!m.contains(key)) return def;
  bool ok = false;
  const double v = m.value(key).toDouble(&ok);
  return (ok && std::isfinite(v)) ? v : def;
}

double recommend_machine_frame_kn(double peak_force_kn) {
  // 中机试验常见标准万能/疲劳试验机量程档位 (kN)，保持 20%–80% 最佳测力区间。
  const double target = peak_force_kn / 0.72;
  const QList<double> frames = {5.0,   10.0,  20.0,  50.0,   100.0,
                                200.0, 300.0, 600.0, 1000.0, 2000.0};
  for (double f : frames) {
    if (f >= target) return f;
  }
  return std::ceil(target / 500.0) * 500.0;
}

// ASTM E399 紧凑拉伸试样无量纲几何形状因子 f(a/W)。
double astm_e399_ct_shape_factor(double alpha) {
  const double a = std::clamp(alpha, 0.2, 0.8);
  const double num = (2.0 + a) *
                     (0.886 + 4.64 * a - 13.32 * a * a + 14.72 * a * a * a -
                      5.6 * a * a * a * a);
  const double den = std::pow(1.0 - a, 1.5);
  return num / den;
}

QString fmt(double v) { return QString::number(v, 'g', 10); }

QString fmt_pt(const std::array<double, 3>& p) {
  return QString("'%1 %2 %3'").arg(fmt(p[0]), fmt(p[1]), fmt(p[2]));
}

ProjectModelEntry make_entry(const QString& kind, const QString& name,
                             const QVariantMap& params,
                             const QString& status = QStringLiteral("ready")) {
  ProjectModelEntry e;
  e.id = core::ObjectId::generate().toString();
  e.kind = kind;
  e.name = name;
  e.status = status;
  e.params = params;
  return e;
}

// 按虚拟试验配置生成结构化且 hc_moose-opt 可直接解析的 MOOSE .i 文本。
QString generate_specimen_moose_input(const VirtualTestConfig& cfg,
                                      const SpecimenMaterialPreset& mat,
                                      const SpecimenMeshOutcome& mesh,
                                      const QString& mesh_file_ref) {
  const bool is_3d = (mesh.mesh_dim == 3);
  const QString axis = mesh.loading_axis;  // "z" (3D) 或 "y" (2D/CT)
  const QString disp_vars =
      is_3d ? QStringLiteral("disp_x disp_y disp_z") : QStringLiteral("disp_x disp_y");
  const QString disp_load_var = QStringLiteral("disp_") + axis;
  const QString resid_load_var = QStringLiteral("resid_") + axis;
  const bool is_ct = (cfg.template_id == QStringLiteral("ct_fracture"));
  const bool is_senb = (cfg.template_id == QStringLiteral("senb_bending"));
  const bool is_comp = (cfg.template_id == QStringLiteral("compression_cylinder"));
  const bool is_tmf = (cfg.template_id == QStringLiteral("tmf_high_temp"));
  const bool is_biaxial = (cfg.template_id == QStringLiteral("cruciform_biaxial"));
  const double biaxial_beta =
      override_double(mesh.resolved_geometry, QStringLiteral("biaxial_ratio"), 1.0);
  const bool has_platens =
      is_comp && mesh.manifest.has_group(QStringLiteral("platen_top"));

  const double dt =
      cfg.end_time / static_cast<double>(std::max(1, cfg.num_steps));
  const double disp_mag = std::abs(cfg.target_displacement);
  const double signed_disp = (is_comp || is_senb) ? -disp_mag : disp_mag;

  QString fixed_boundary = QStringLiteral("grip_bottom");
  QString load_boundary = QStringLiteral("grip_top");
  if (is_ct) {
    fixed_boundary = QStringLiteral("pin_bottom");
    load_boundary = QStringLiteral("pin_top");
  } else if (is_senb) {
    fixed_boundary = QStringLiteral("support_left");
    load_boundary = QStringLiteral("load_nose");
  } else if (is_biaxial) {
    fixed_boundary = QStringLiteral("grip_x_neg");
    load_boundary = QStringLiteral("grip_x_pos");
  } else if (has_platens) {
    fixed_boundary = QStringLiteral("base_fixed");
    load_boundary = QStringLiteral("top_loading");
  }

  QString out;
  QTextStream s(&out);

  s << "# =============================================================================\n";
  s << "# GMP-ISE Virtual Specimen Simulation Input (generated via MCP / hcGmsh)\n";
  s << "# Template : " << cfg.template_id << " (" << mesh.mesh_dim << "D)\n";
  s << "# Material : " << mat.id << " (" << mat.display_name << ")\n";
  s << "# Loading  : " << cfg.loading_mode << " (target_disp = " << fmt(signed_disp) << " m)\n";
  s << "# =============================================================================\n\n";

  // [Problem]：声明残差向量标签用于精确提取虚拟载荷传感器（Load Cell）节点合力。
  s << "[Problem]\n";
  s << "  extra_tag_vectors = 'ref'\n";
  s << "[]\n\n";

  s << "[GlobalParams]\n";
  s << "  displacements = '" << disp_vars << "'\n";
  s << "[]\n\n";

  s << "[Mesh]\n";
  if (has_platens) {
    s << "  patch_update_strategy = iteration\n";
  }
  s << "  [file]\n";
  s << "    type = FileMeshGenerator\n";
  s << "    file = " << MooseInputGenerator::quote_moose_value_if_needed(mesh_file_ref) << "\n";
  s << "  []\n";
  s << "[]\n\n";

  // TMF / 高温试验：添加温度主变量与传热控制方程
  if (is_tmf) {
    s << "[Variables]\n";
    s << "  [T]\n";
    s << "    order = FIRST\n";
    s << "    family = LAGRANGE\n";
    s << "    initial_condition = " << fmt(mat.reference_temp_k) << "\n";
    s << "  []\n";
    s << "[]\n\n";

    s << "[Kernels]\n";
    s << "  [heat_conduction]\n";
    s << "    type = HeatConduction\n";
    s << "    variable = T\n";
    s << "  []\n";
    s << "  [heat_time]\n";
    s << "    type = HeatConductionTimeDerivative\n";
    s << "    variable = T\n";
    s << "  []\n";
    s << "[]\n\n";
  }

  // 现代固体力学 Physics 块（有限变形 + 体积自锁修正 + 残差标签）
  s << "[Physics/SolidMechanics/QuasiStatic]\n";
  s << "  [specimen_mechanics]\n";
  s << "    strain = FINITE\n";
  s << "    incremental = true\n";
  s << "    add_variables = true\n";
  s << "    volumetric_locking_correction = true\n";
  if (is_tmf) {
    s << "    automatic_eigenstrain_names = true\n";
  }
  s << "    extra_vector_tags = 'ref'\n";
  s << "    save_in = '"
    << (is_3d ? QStringLiteral("resid_x resid_y resid_z")
              : QStringLiteral("resid_x resid_y"))
    << "'\n";
  if (has_platens) {
    s << "    block = 'specimen platen_bottom platen_top'\n";
  } else {
    s << "    block = specimen\n";
  }
  s << "    generate_output = 'vonmises_stress stress_xx stress_yy"
    << (is_3d ? " stress_zz" : "") << " strain_xx strain_yy"
    << (is_3d ? " strain_zz" : "") << "'\n";
  s << "  []\n";
  s << "[]\n\n";

  // 辅助变量（通过 QuasiStatic save_in 捕获精确 Dirichlet 支反力，构成虚拟载荷传感器）
  s << "[AuxVariables]\n";
  s << "  [resid_x]\n    order = FIRST\n    family = LAGRANGE\n  []\n";
  s << "  [resid_y]\n    order = FIRST\n    family = LAGRANGE\n  []\n";
  if (is_3d) {
    s << "  [resid_z]\n    order = FIRST\n    family = LAGRANGE\n  []\n";
  }
  s << "[]\n\n";

  // 加载波形函数
  s << "[Functions]\n";
  QString base_wave_expr;
  if (cfg.loading_mode == QStringLiteral("cyclic_lcf")) {
    const double omega =
        2.0 * kPi * static_cast<double>(std::max(1, cfg.cyclic_cycles)) /
        std::max(1e-6, cfg.end_time);
    base_wave_expr = QString("%1 * sin(%2 * t)").arg(fmt(signed_disp), fmt(omega));
  } else {
    base_wave_expr =
        QString("%1 * t").arg(fmt(signed_disp / std::max(1e-6, cfg.end_time)));
  }
  s << "  [load_waveform]\n";
  s << "    type = ParsedFunction\n";
  s << "    expression = '" << base_wave_expr << "'\n";
  s << "  []\n";
  if (is_biaxial) {
    s << "  [biaxial_x_pos]\n";
    s << "    type = ParsedFunction\n";
    s << "    expression = '0.5 * (" << base_wave_expr << ")'\n";
    s << "  []\n";
    s << "  [biaxial_x_neg]\n";
    s << "    type = ParsedFunction\n";
    s << "    expression = '-0.5 * (" << base_wave_expr << ")'\n";
    s << "  []\n";
    s << "  [biaxial_y_pos]\n";
    s << "    type = ParsedFunction\n";
    s << "    expression = '" << fmt(0.5 * biaxial_beta) << " * (" << base_wave_expr << ")'\n";
    s << "  []\n";
    s << "  [biaxial_y_neg]\n";
    s << "    type = ParsedFunction\n";
    s << "    expression = '" << fmt(-0.5 * biaxial_beta) << " * (" << base_wave_expr << ")'\n";
    s << "  []\n";
  }
  if (is_tmf) {
    const double dT = cfg.furnace_temp_k - mat.reference_temp_k;
    s << "  [furnace_temp_fn]\n";
    s << "    type = ParsedFunction\n";
    if (cfg.tmf_phase == QStringLiteral("in_phase")) {
      const double omega =
          2.0 * kPi * static_cast<double>(std::max(1, cfg.cyclic_cycles)) /
          std::max(1e-6, cfg.end_time);
      s << "    expression = '" << fmt(mat.reference_temp_k) << " + "
        << fmt(0.5 * dT) << " * (1 - cos(" << fmt(omega) << " * t))'\n";
    } else if (cfg.tmf_phase == QStringLiteral("out_of_phase")) {
      const double omega =
          2.0 * kPi * static_cast<double>(std::max(1, cfg.cyclic_cycles)) /
          std::max(1e-6, cfg.end_time);
      s << "    expression = '" << fmt(cfg.furnace_temp_k) << " - "
        << fmt(0.5 * dT) << " * (1 - cos(" << fmt(omega) << " * t))'\n";
    } else {
      s << "    expression = '" << fmt(mat.reference_temp_k) << " + " << fmt(dT)
        << " * min(1.0, t / " << fmt(0.2 * cfg.end_time) << ")'\n";
    }
    s << "  []\n";
  }
  s << "[]\n\n";

  // 本构材料链
  s << "[Materials]\n";
  s << "  [specimen_elasticity]\n";
  s << "    type = ComputeIsotropicElasticityTensor\n";
  s << "    block = specimen\n";
  s << "    youngs_modulus = " << fmt(mat.youngs_modulus) << "\n";
  s << "    poissons_ratio = " << fmt(mat.poissons_ratio) << "\n";
  s << "  []\n";

  if (cfg.elastic_only || is_ct) {
    s << "  [specimen_stress]\n";
    s << "    type = ComputeFiniteStrainElasticStress\n";
    s << "    block = specimen\n";
    s << "  []\n";
  } else {
    s << "  [specimen_plasticity]\n";
    s << "    type = IsotropicPlasticityStressUpdate\n";
    s << "    block = specimen\n";
    s << "    yield_stress = " << fmt(mat.yield_strength) << "\n";
    s << "    hardening_constant = " << fmt(mat.hardening_modulus) << "\n";
    s << "  []\n";
    s << "  [specimen_stress]\n";
    s << "    type = ComputeMultipleInelasticStress\n";
    s << "    block = specimen\n";
    s << "    inelastic_models = 'specimen_plasticity'\n";
    s << "    perform_finite_strain_rotations = true\n";
    s << "  []\n";
  }

  if (has_platens) {
    s << "  [platen_elasticity]\n";
    s << "    type = ComputeIsotropicElasticityTensor\n";
    s << "    block = 'platen_bottom platen_top'\n";
    s << "    youngs_modulus = 2.1e11\n";
    s << "    poissons_ratio = 0.3\n";
    s << "  []\n";
    s << "  [platen_stress]\n";
    s << "    type = ComputeFiniteStrainElasticStress\n";
    s << "    block = 'platen_bottom platen_top'\n";
    s << "  []\n";
  }

  if (is_tmf) {
    s << "  [thermal_props]\n";
    s << "    type = HeatConductionMaterial\n";
    s << "    block = specimen\n";
    s << "    thermal_conductivity = " << fmt(mat.thermal_conductivity) << "\n";
    s << "    specific_heat = " << fmt(mat.specific_heat) << "\n";
    s << "  []\n";
    s << "  [density]\n";
    s << "    type = GenericConstantMaterial\n";
    s << "    block = specimen\n";
    s << "    prop_names = 'density'\n";
    s << "    prop_values = '" << fmt(mat.density) << "'\n";
    s << "  []\n";
    s << "  [thermal_expansion]\n";
    s << "    type = ComputeThermalExpansionEigenstrain\n";
    s << "    block = specimen\n";
    s << "    temperature = T\n";
    s << "    thermal_expansion_coeff = " << fmt(mat.thermal_expansion) << "\n";
    s << "    stress_free_temperature = " << fmt(mat.reference_temp_k) << "\n";
    s << "    eigenstrain_name = thermal_expansion\n";
    s << "  []\n";
  }
  s << "[]\n\n";

  // 边界条件
  s << "[BCs]\n";
  if (is_biaxial) {
    // 十字双轴四臂对称加载（中心零刚体漂移，正交双向比例加载 β）
    s << "  [drive_x_pos]\n    type = FunctionDirichletBC\n    variable = disp_x\n"
      << "    boundary = grip_x_pos\n    function = biaxial_x_pos\n  []\n";
    s << "  [drive_x_neg]\n    type = FunctionDirichletBC\n    variable = disp_x\n"
      << "    boundary = grip_x_neg\n    function = biaxial_x_neg\n  []\n";
    s << "  [guide_x_arms_y]\n    type = DirichletBC\n    variable = disp_y\n"
      << "    boundary = 'grip_x_pos grip_x_neg'\n    value = 0\n  []\n";
    s << "  [drive_y_pos]\n    type = FunctionDirichletBC\n    variable = disp_y\n"
      << "    boundary = grip_y_pos\n    function = biaxial_y_pos\n  []\n";
    s << "  [drive_y_neg]\n    type = FunctionDirichletBC\n    variable = disp_y\n"
      << "    boundary = grip_y_neg\n    function = biaxial_y_neg\n  []\n";
    s << "  [guide_y_arms_x]\n    type = DirichletBC\n    variable = disp_x\n"
      << "    boundary = 'grip_y_pos grip_y_neg'\n    value = 0\n  []\n";
    if (is_3d) {
      s << "  [guide_biaxial_z]\n    type = DirichletBC\n    variable = disp_z\n"
        << "    boundary = 'grip_x_pos grip_x_neg grip_y_pos grip_y_neg'\n    value = 0\n  []\n";
    }
  } else {
    s << "  [fix_bottom_x]\n";
    s << "    type = DirichletBC\n";
    s << "    variable = disp_x\n";
    s << "    boundary = " << fixed_boundary << "\n";
    s << "    value = 0\n";
    s << "  []\n";
    s << "  [fix_bottom_y]\n";
    s << "    type = DirichletBC\n";
    s << "    variable = disp_y\n";
    s << "    boundary = " << fixed_boundary << "\n";
    s << "    value = 0\n";
    s << "  []\n";
    if (is_3d) {
      s << "  [fix_bottom_z]\n";
      s << "    type = DirichletBC\n";
      s << "    variable = disp_z\n";
      s << "    boundary = " << fixed_boundary << "\n";
      s << "    value = 0\n";
      s << "  []\n";
    }
    if (is_senb) {
      s << "  [roller_right_y]\n";
      s << "    type = DirichletBC\n";
      s << "    variable = disp_y\n";
      s << "    boundary = support_right\n";
      s << "    value = 0\n";
      s << "  []\n";
      if (is_3d) {
        s << "  [roller_right_z]\n";
        s << "    type = DirichletBC\n";
        s << "    variable = disp_z\n";
        s << "    boundary = support_right\n";
        s << "    value = 0\n";
        s << "  []\n";
      }
    }

    // 加载端横向约束（夹具对中防偏载）
    if (axis == QStringLiteral("z")) {
      s << "  [guide_top_x]\n";
      s << "    type = DirichletBC\n";
      s << "    variable = disp_x\n";
      s << "    boundary = " << load_boundary << "\n";
      s << "    value = 0\n";
      s << "  []\n";
      s << "  [guide_top_y]\n";
      s << "    type = DirichletBC\n";
      s << "    variable = disp_y\n";
      s << "    boundary = " << load_boundary << "\n";
      s << "    value = 0\n";
      s << "  []\n";
    } else {
      s << "  [guide_top_x]\n";
      s << "    type = DirichletBC\n";
      s << "    variable = disp_x\n";
      s << "    boundary = " << load_boundary << "\n";
      s << "    value = 0\n";
      s << "  []\n";
    }

    if (cfg.loading_mode == QStringLiteral("pid_strain_control")) {
      s << "  [actuator_drive]\n";
      s << "    type = PostprocessorDirichletBC\n";
      s << "    variable = " << disp_load_var << "\n";
      s << "    boundary = " << load_boundary << "\n";
      s << "    postprocessor = pid_actuator_cmd\n";
      s << "  []\n";
    } else {
      s << "  [actuator_drive]\n";
      s << "    type = FunctionDirichletBC\n";
      s << "    variable = " << disp_load_var << "\n";
      s << "    boundary = " << load_boundary << "\n";
      s << "    function = load_waveform\n";
      s << "  []\n";
    }
  }

  if (is_tmf) {
    s << "  [grip_cooling]\n";
    s << "    type = DirichletBC\n";
    s << "    variable = T\n";
    s << "    boundary = 'grip_bottom grip_top'\n";
    s << "    value = " << fmt(cfg.grip_temp_k) << "\n";
    s << "  []\n";
    if (mesh.manifest.has_group(QStringLiteral("furnace_surface"))) {
      s << "  [furnace_heating]\n";
      s << "    type = FunctionDirichletBC\n";
      s << "    variable = T\n";
      s << "    boundary = furnace_surface\n";
      s << "    function = furnace_temp_fn\n";
      s << "  []\n";
    }
  }
  s << "[]\n\n";

  // 压盘摩擦接触（圆柱压缩鼓胀效应）
  if (has_platens) {
    s << "[Contact]\n";
    s << "  [top_platen_contact]\n";
    s << "    primary = platen_top_contact\n";
    s << "    secondary = specimen_top\n";
    s << "    model = coulomb\n";
    s << "    formulation = mortar\n";
    s << "    friction_coefficient = " << fmt(cfg.friction_coefficient) << "\n";
    s << "  []\n";
    s << "  [bottom_platen_contact]\n";
    s << "    primary = platen_bottom_contact\n";
    s << "    secondary = specimen_bottom\n";
    s << "    model = coulomb\n";
    s << "    formulation = mortar\n";
    s << "    friction_coefficient = " << fmt(cfg.friction_coefficient) << "\n";
    s << "  []\n";
    s << "[]\n\n";
  }

  // CT / SENB 断裂韧性 DomainIntegral（J 积分 + K_I / K_II）
  if ((is_ct || is_senb) && mesh.manifest.has_group(QStringLiteral("crack_front"))) {
    const double r_in1 = 0.06 * mesh.specimen_width;
    const double r_in2 = 0.10 * mesh.specimen_width;
    const double r_out1 = 0.14 * mesh.specimen_width;
    const double r_out2 = 0.20 * mesh.specimen_width;
    s << "[DomainIntegral]\n";
    s << "  integrals = 'JIntegral InteractionIntegralKI InteractionIntegralKII'\n";
    s << "  boundary = crack_front\n";
    s << "  crack_direction_method = CrackDirectionVector\n";
    s << "  crack_direction_vector = '" << (is_senb ? "0 1 0" : "1 0 0") << "'\n";
    s << "  2d = " << (is_3d ? "false" : "true") << "\n";
    if (!is_3d) {
      s << "  axis_2d = 2\n";
    }
    s << "  radius_inner = '" << fmt(r_in1) << " " << fmt(r_in2) << "'\n";
    s << "  radius_outer = '" << fmt(r_out1) << " " << fmt(r_out2) << "'\n";
    s << "  youngs_modulus = " << fmt(mat.youngs_modulus) << "\n";
    s << "  poissons_ratio = " << fmt(mat.poissons_ratio) << "\n";
    s << "  incremental = true\n";
    s << "[]\n\n";
  }

  // PID 闭环应变控制与可选 WebServerControl（活着的虚拟试验机）
  if (cfg.loading_mode == QStringLiteral("pid_strain_control") ||
      cfg.enable_web_server_control) {
    s << "[Controls]\n";
    if (cfg.loading_mode == QStringLiteral("pid_strain_control")) {
      s << "  [extensometer_pid]\n";
      s << "    type = PIDTransientControl\n";
      s << "    postprocessor = extensometer_strain\n";
      s << "    target = " << fmt(cfg.target_strain) << "\n";
      s << "    K_proportional = " << fmt(mesh.gauge_length * 0.8) << "\n";
      s << "    K_integral = " << fmt(mesh.gauge_length * 0.25) << "\n";
      s << "    K_derivative = 0.0\n";
      s << "    parameter_pp = pid_actuator_cmd\n";
      s << "    maximum_output_value = " << fmt(std::max(disp_mag * 2.0, 0.02)) << "\n";
      s << "    minimum_output_value = " << fmt(is_comp ? -std::max(disp_mag * 2.0, 0.02) : 0.0) << "\n";
      s << "    reset_integral_windup = true\n";
      s << "  []\n";
    }
    if (cfg.enable_web_server_control) {
      s << "  [web_server]\n";
      s << "    type = WebServerControl\n";
      s << "    port = 18460\n";
      s << "    execute_on = 'INITIAL TIMESTEP_BEGIN TIMESTEP_END'\n";
      s << "  []\n";
    }
    s << "[]\n\n";
  }

  // 虚拟试验机传感器后处理（Load Cell + 引伸计 + 工程/真应力应变）
  s << "[Postprocessors]\n";
  if (cfg.loading_mode == QStringLiteral("pid_strain_control")) {
    s << "  [pid_actuator_cmd]\n";
    s << "    type = Receiver\n";
    s << "    default = 0\n";
    s << "  []\n";
  }
  if (is_3d) {
    s << "  [load_cell_force]\n";
    s << "    type = NodalSum\n";
    s << "    variable = " << resid_load_var << "\n";
    s << "    boundary = " << load_boundary << "\n";
    s << "  []\n";
  } else {
    // 2D 平面应变支反力单位为 N/m，乘以真实试样厚度 B/T 还原等效三维载荷传感器力 (N)
    s << "  [raw_reaction_per_thickness]\n";
    s << "    type = NodalSum\n";
    s << "    variable = " << resid_load_var << "\n";
    s << "    boundary = " << load_boundary << "\n";
    s << "  []\n";
    s << "  [load_cell_force]\n";
    s << "    type = ParsedPostprocessor\n";
    s << "    pp_names = 'raw_reaction_per_thickness'\n";
    s << "    expression = 'raw_reaction_per_thickness * "
      << fmt(std::max(1e-6, mesh.specimen_thickness)) << "'\n";
    s << "  []\n";
  }
  s << "  [crosshead_disp]\n";
  s << "    type = AverageNodalVariableValue\n";
  s << "    variable = " << disp_load_var << "\n";
  s << "    boundary = " << load_boundary << "\n";
  s << "  []\n";
  s << "  [ext_disp_top]\n";
  s << "    type = PointValue\n";
  s << "    variable = " << disp_load_var << "\n";
  s << "    point = " << fmt_pt(mesh.ext_point_top) << "\n";
  s << "  []\n";
  s << "  [ext_disp_bot]\n";
  s << "    type = PointValue\n";
  s << "    variable = " << disp_load_var << "\n";
  s << "    point = " << fmt_pt(mesh.ext_point_bottom) << "\n";
  s << "  []\n";
  s << "  [extensometer_strain]\n";
  s << "    type = ParsedPostprocessor\n";
  s << "    pp_names = 'ext_disp_top ext_disp_bot'\n";
  s << "    expression = '(ext_disp_top - ext_disp_bot) / "
    << fmt(std::max(1e-6, mesh.gauge_length)) << "'\n";
  s << "  []\n";
  s << "  [engineering_stress_MPa]\n";
  s << "    type = ParsedPostprocessor\n";
  s << "    pp_names = 'load_cell_force'\n";
  s << "    expression = 'abs(load_cell_force) / "
    << fmt(std::max(1e-9, mesh.cross_section_area) * 1e6) << "'\n";
  s << "  []\n";
  s << "  [max_vonmises_stress]\n";
  s << "    type = ElementExtremeValue\n";
  s << "    variable = vonmises_stress\n";
  s << "    value_type = max\n";
  s << "  []\n";
  if (is_biaxial) {
    if (is_3d) {
      s << "  [load_cell_force_y]\n    type = NodalSum\n    variable = resid_y\n"
        << "    boundary = grip_y_pos\n  []\n";
    } else {
      s << "  [raw_reaction_y_per_thickness]\n    type = NodalSum\n    variable = resid_y\n"
        << "    boundary = grip_y_pos\n  []\n";
      s << "  [load_cell_force_y]\n    type = ParsedPostprocessor\n"
        << "    pp_names = 'raw_reaction_y_per_thickness'\n"
        << "    expression = 'raw_reaction_y_per_thickness * "
        << fmt(std::max(1e-6, mesh.specimen_thickness)) << "'\n  []\n";
    }
    const std::array<double, 3> center_pt = {
        0.0, 0.0, is_3d ? (0.5 * mesh.specimen_thickness) : 0.0};
    s << "  [center_stress_xx]\n    type = PointValue\n    variable = stress_xx\n"
      << "    point = " << fmt_pt(center_pt) << "\n  []\n";
    s << "  [center_stress_yy]\n    type = PointValue\n    variable = stress_yy\n"
      << "    point = " << fmt_pt(center_pt) << "\n  []\n";
  }
  s << "[]\n\n";

  // 虚拟 DIC 线采样（标距/缺口/韧带剖面）
  s << "[VectorPostprocessors]\n";
  s << "  [virtual_dic_profile]\n";
  s << "    type = LineValueSampler\n";
  s << "    variable = '" << disp_load_var << " vonmises_stress'\n";
  s << "    start_point = " << fmt_pt(mesh.dic_line_start) << "\n";
  s << "    end_point = " << fmt_pt(mesh.dic_line_end) << "\n";
  s << "    num_points = 41\n";
  s << "    sort_by = " << (is_ct ? "x" : axis) << "\n";
  s << "    execute_on = 'FINAL'\n";
  s << "  []\n";
  s << "[]\n\n";

  // 求解器配置（隐式全耦合 + 自适应步长回退）
  s << "[Preconditioning]\n";
  s << "  [smp]\n";
  s << "    type = SMP\n";
  s << "    full = true\n";
  s << "  []\n";
  s << "[]\n\n";

  s << "[Executioner]\n";
  s << "  type = Transient\n";
  s << "  solve_type = " << (is_tmf ? "PJFNK" : "NEWTON") << "\n";
  s << "  automatic_scaling = true\n";
  s << "  start_time = 0.0\n";
  s << "  end_time = " << fmt(cfg.end_time) << "\n";
  s << "  dtmax = " << fmt(dt) << "\n";
  s << "  nl_rel_tol = 1e-6\n";
  s << "  nl_abs_tol = 1e-8\n";
  s << "  nl_max_its = 25\n";
  s << "  l_max_its = 100\n";
  s << "  petsc_options_iname = '-pc_type'\n";
  s << "  petsc_options_value = 'lu'\n";
  s << "  [TimeStepper]\n";
  s << "    type = IterationAdaptiveDT\n";
  s << "    dt = " << fmt(dt) << "\n";
  s << "    optimal_iterations = 15\n";
  s << "    iteration_window = 5\n";
  s << "    growth_factor = 1.5\n";
  s << "    cutback_factor = 0.5\n";
  s << "  []\n";
  s << "[]\n\n";

  s << "[Outputs]\n";
  s << "  file_base = specimen_out\n";
  s << "  exodus = true\n";
  s << "  csv = true\n";
  s << "[]\n";
  return out;
}

int find_column(const QStringList& headers, const QStringList& candidates) {
  for (const QString& cand : candidates) {
    for (int i = 0; i < headers.size(); ++i) {
      if (headers[i].trimmed().compare(cand, Qt::CaseInsensitive) == 0) {
        return i;
      }
    }
  }
  for (const QString& cand : candidates) {
    for (int i = 0; i < headers.size(); ++i) {
      if (headers[i].trimmed().toLower().contains(cand.toLower())) {
        return i;
      }
    }
  }
  return -1;
}

double interp_linear(const QVector<double>& xs, const QVector<double>& ys,
                     double x) {
  if (xs.isEmpty() || xs.size() != ys.size()) return 0.0;
  if (x <= xs.first()) return ys.first();
  if (x >= xs.last()) return ys.last();
  auto it = std::lower_bound(xs.begin(), xs.end(), x);
  const int idx = static_cast<int>(it - xs.begin());
  if (idx <= 0) return ys.first();
  const double x0 = xs[idx - 1];
  const double x1 = xs[idx];
  const double y0 = ys[idx - 1];
  const double y1 = ys[idx];
  if (std::abs(x1 - x0) < 1e-15) return y0;
  return y0 + (y1 - y0) * ((x - x0) / (x1 - x0));
}

}  // namespace

QJsonObject VirtualSpecimenEstimate::to_json() const {
  QJsonObject o;
  o.insert("ok", ok);
  if (!error.isEmpty()) o.insert("error", error);
  o.insert("template_id", template_id);
  o.insert("material_id", material_id);
  o.insert("cross_section_area_mm2", cross_section_area_mm2);
  o.insert("gauge_length_mm", gauge_length_mm);
  o.insert("elastic_stiffness_kn_per_mm", elastic_stiffness_kn_per_mm);
  o.insert("yield_force_kn", yield_force_kn);
  o.insert("peak_force_kn", peak_force_kn);
  o.insert("estimated_stroke_mm", estimated_stroke_mm);
  o.insert("nominal_strain_rate_per_s", nominal_strain_rate_per_s);
  o.insert("thermal_strain_pct", thermal_strain_pct);
  if (ct_estimated_fq_kn > 0.0) {
    o.insert("ct_estimated_fq_kn", ct_estimated_fq_kn);
    o.insert("ct_shape_factor", ct_shape_factor);
  }
  o.insert("evaluated_machine_capacity_kn", evaluated_machine_capacity_kn);
  o.insert("recommended_machine_capacity_kn", recommended_machine_capacity_kn);
  o.insert("load_utilization_pct", load_utilization_pct);
  o.insert("stroke_utilization_pct", stroke_utilization_pct);
  o.insert("safety_status", safety_status);
  o.insert("warnings", QJsonArray::fromStringList(warnings));
  o.insert("recommendations", QJsonArray::fromStringList(recommendations));
  o.insert("preview_curve", preview_curve);
  return o;
}

QJsonObject VirtualSpecimenBuildOutcome::to_json() const {
  QJsonObject o;
  o.insert("ok", ok);
  if (!error.isEmpty()) o.insert("error", error);
  o.insert("project_path", project_path);
  o.insert("mesh_path", mesh_path);
  o.insert("geo_path", geo_path);
  o.insert("input_path", input_path);
  o.insert("snapshot_dir", snapshot_dir);
  o.insert("mesh_dim", mesh_outcome.mesh_dim);
  o.insert("loading_axis", mesh_outcome.loading_axis);
  o.insert("node_count", mesh_outcome.manifest.node_count);
  o.insert("element_count", mesh_outcome.manifest.element_count);
  o.insert("element_type", mesh_outcome.manifest.element_type);
  o.insert("mesh_sha256", mesh_outcome.manifest.mesh_sha256);
  o.insert("physical_groups",
           QJsonArray::fromStringList(mesh_outcome.manifest.group_names()));
  o.insert("resolved_geometry",
           QJsonObject::fromVariantMap(mesh_outcome.resolved_geometry));
  o.insert("estimate", estimate.to_json());
  o.insert("validation_warnings",
           QJsonArray::fromStringList(validation_warnings));
  o.insert("validation_errors", QJsonArray::fromStringList(validation_errors));
  o.insert("generation_report", generation_report);
  if (!snapshot_manifest.isEmpty()) {
    o.insert("snapshot_manifest", snapshot_manifest);
  }
  return o;
}

QJsonObject MechanicalMetricsResult::to_json() const {
  QJsonObject o;
  o.insert("ok", ok);
  if (!error.isEmpty()) o.insert("error", error);
  o.insert("csv_path", csv_path);
  o.insert("sample_count", sample_count);
  o.insert("youngs_modulus_gpa", youngs_modulus_gpa);
  o.insert("yield_strength_rp02_mpa", yield_strength_rp02_mpa);
  o.insert("ultimate_strength_rm_mpa", ultimate_strength_rm_mpa);
  o.insert("peak_force_kn", peak_force_kn);
  o.insert("displacement_at_peak_mm", displacement_at_peak_mm);
  o.insert("max_strain_pct", max_strain_pct);
  if (has_fracture_metrics) {
    o.insert("peak_j_integral_kj_m2", peak_j_integral_kj_m2);
    o.insert("peak_ki_mpa_sqrt_m", peak_ki_mpa_sqrt_m);
  }
  o.insert("curve_summary", curve_summary);
  return o;
}

QJsonObject ExperimentComparisonResult::to_json() const {
  QJsonObject o;
  o.insert("ok", ok);
  if (!error.isEmpty()) o.insert("error", error);
  o.insert("aligned_points", aligned_points);
  o.insert("stiffness_error_pct", stiffness_error_pct);
  o.insert("yield_error_pct", yield_error_pct);
  o.insert("peak_load_error_pct", peak_load_error_pct);
  o.insert("curve_rmse_kn", curve_rmse_kn);
  o.insert("curve_nrmse_pct", curve_nrmse_pct);
  o.insert("simulation_metrics", simulation_metrics.to_json());
  o.insert("experiment_metrics", experiment_metrics.to_json());
  return o;
}

QList<SpecimenMaterialPreset> VirtualSpecimenService::material_presets() {
  return {
      {
          QStringLiteral("steel_45"),
          QString::fromUtf8("45# 优质碳素结构钢"),
          QStringLiteral("carbon_steel"),
          210e9, 0.30, 355e6, 600e6, 1.8e9, 0.16, 55e6,
          7850.0, 49.8, 460.0, 1.15e-5, 293.15,
          QString::fromUtf8("GB/T 699 典型轴类/紧固件钢材，适合拉伸颈缩与压缩接触演示"),
      },
      {
          QStringLiteral("steel_q235"),
          QString::fromUtf8("Q235B 碳素结构钢"),
          QStringLiteral("carbon_steel"),
          206e9, 0.30, 235e6, 410e6, 1.2e9, 0.25, 70e6,
          7850.0, 50.0, 470.0, 1.20e-5, 293.15,
          QString::fromUtf8("GB/T 700 通用工程结构钢，延性好、颈缩特征明显"),
      },
      {
          QStringLiteral("ss304"),
          QString::fromUtf8("304 奥氏体不锈钢"),
          QStringLiteral("stainless_steel"),
          193e9, 0.29, 215e6, 580e6, 2.4e9, 0.40, 110e6,
          7930.0, 16.2, 500.0, 1.72e-5, 293.15,
          QString::fromUtf8("高加工硬化率，适合 MT2.0 异形多轴标定与大变形演示"),
      },
      {
          QStringLiteral("al_6061_t6"),
          QString::fromUtf8("6061-T6 铝合金"),
          QStringLiteral("aluminum"),
          68.9e9, 0.33, 276e6, 310e6, 0.65e9, 0.12, 29e6,
          2700.0, 167.0, 896.0, 2.36e-5, 293.15,
          QString::fromUtf8("轻量化结构铝合金，适合 CT 断裂韧性与航空试样演示"),
      },
      {
          QStringLiteral("ti6al4v"),
          QString::fromUtf8("TC4 (Ti-6Al-4V) 钛合金"),
          QStringLiteral("titanium"),
          113.8e9, 0.342, 880e6, 950e6, 1.1e9, 0.10, 75e6,
          4430.0, 6.7, 526.0, 8.6e-6, 293.15,
          QString::fromUtf8("航空航天高强钛合金，高屈强比、大吨位试验机校核典型材料"),
      },
      {
          QStringLiteral("inconel_718"),
          QString::fromUtf8("GH4169 / Inconel 718 高温合金"),
          QStringLiteral("superalloy"),
          199e9, 0.29, 1030e6, 1240e6, 2.0e9, 0.12, 95e6,
          8190.0, 11.4, 435.0, 1.48e-5, 293.15,
          QString::fromUtf8("航空发动机涡轮盘经典镍基高温合金，适合 600°C 高温蠕变与 TMF 演示"),
      },
  };
}

SpecimenMaterialPreset VirtualSpecimenService::resolve_material(
    const QString& material_id, const QVariantMap& overrides,
    bool* preset_found) {
  const QString key = material_id.trimmed().toLower();
  SpecimenMaterialPreset mat = material_presets().first();
  bool found = false;
  for (const auto& preset : material_presets()) {
    if (preset.id == key) {
      mat = preset;
      found = true;
      break;
    }
  }
  if (preset_found) *preset_found = found;

  mat.youngs_modulus =
      override_double(overrides, "youngs_modulus", mat.youngs_modulus);
  mat.poissons_ratio =
      override_double(overrides, "poissons_ratio", mat.poissons_ratio);
  mat.yield_strength =
      override_double(overrides, "yield_strength", mat.yield_strength);
  mat.ultimate_strength =
      override_double(overrides, "ultimate_strength", mat.ultimate_strength);
  mat.hardening_modulus =
      override_double(overrides, "hardening_modulus", mat.hardening_modulus);
  mat.fracture_strain =
      override_double(overrides, "fracture_strain", mat.fracture_strain);
  mat.fracture_toughness_kic = override_double(
      overrides, "fracture_toughness_kic", mat.fracture_toughness_kic);
  mat.density = override_double(overrides, "density", mat.density);
  mat.thermal_conductivity = override_double(
      overrides, "thermal_conductivity", mat.thermal_conductivity);
  mat.specific_heat =
      override_double(overrides, "specific_heat", mat.specific_heat);
  mat.thermal_expansion =
      override_double(overrides, "thermal_expansion", mat.thermal_expansion);
  return mat;
}

QJsonObject VirtualSpecimenService::material_to_json(
    const SpecimenMaterialPreset& mat) {
  QJsonObject o;
  o.insert("id", mat.id);
  o.insert("display_name", mat.display_name);
  o.insert("category", mat.category);
  o.insert("youngs_modulus_gpa", mat.youngs_modulus / 1e9);
  o.insert("poissons_ratio", mat.poissons_ratio);
  o.insert("yield_strength_mpa", mat.yield_strength / 1e6);
  o.insert("ultimate_strength_mpa", mat.ultimate_strength / 1e6);
  o.insert("hardening_modulus_gpa", mat.hardening_modulus / 1e9);
  o.insert("fracture_strain_pct", mat.fracture_strain * 100.0);
  o.insert("fracture_toughness_kic_mpa_sqrt_m",
           mat.fracture_toughness_kic / 1e6);
  o.insert("density_kg_m3", mat.density);
  o.insert("thermal_conductivity_w_mk", mat.thermal_conductivity);
  o.insert("specific_heat_j_kgk", mat.specific_heat);
  o.insert("thermal_expansion_per_k", mat.thermal_expansion);
  o.insert("notes", mat.notes);
  return o;
}

VirtualSpecimenEstimate VirtualSpecimenService::estimate(
    const VirtualTestConfig& config) {
  VirtualSpecimenEstimate est;
  est.template_id = config.template_id;
  est.material_id = config.material_id;

  SpecimenMeshSpec mesh_spec;
  mesh_spec.template_id = config.template_id;
  mesh_spec.dim = config.dim;
  mesh_spec.geometry = config.geometry;
  mesh_spec.mesh_size = config.mesh_size;
  mesh_spec.refined_mesh_size = config.refined_mesh_size;

  SpecimenMeshOutcome meta;
  QString geo_err;
  const QString geo =
      SpecimenMeshBuilder::generate_geo_script(mesh_spec, &meta, &geo_err);
  if (geo.isEmpty()) {
    est.error = geo_err;
    return est;
  }

  const SpecimenMaterialPreset mat =
      resolve_material(config.material_id, config.material_overrides);

  // 高温模量与屈服强度经验折减（TMF / 高温演示更贴近物理真实）
  double temp_scale = 1.0;
  if (config.template_id == QStringLiteral("tmf_high_temp")) {
    const double dT = std::max(0.0, config.furnace_temp_k - mat.reference_temp_k);
    temp_scale = std::max(0.55, 1.0 - 0.00035 * dT);
    est.thermal_strain_pct = mat.thermal_expansion * dT * 100.0;
  }
  const double E = mat.youngs_modulus * temp_scale;
  const double sy = mat.yield_strength * temp_scale;
  const double su = mat.ultimate_strength * temp_scale;
  const double H = mat.hardening_modulus * temp_scale;

  est.cross_section_area_mm2 = meta.cross_section_area * 1e6;
  est.gauge_length_mm = meta.gauge_length * 1e3;
  est.estimated_stroke_mm = std::abs(config.target_displacement) * 1e3;
  if (est.estimated_stroke_mm <= 1e-6) {
    est.estimated_stroke_mm = std::max(1.0, config.target_strain * est.gauge_length_mm);
  }
  est.nominal_strain_rate_per_s =
      (est.estimated_stroke_mm / std::max(1e-3, est.gauge_length_mm)) /
      std::max(1e-3, config.end_time);

  if (config.template_id == QStringLiteral("ct_fracture")) {
    const double W = meta.specimen_width;
    const double B = meta.specimen_thickness;
    const double alpha = meta.crack_length / std::max(1e-6, W);
    const double f_aW = astm_e399_ct_shape_factor(alpha);
    est.ct_shape_factor = f_aW;
    // K_I = P / (B * sqrt(W)) * f(a/W) => P_Q = K_IC * B * sqrt(W) / f(a/W)
    const double fq_n =
        mat.fracture_toughness_kic * B * std::sqrt(W) / std::max(1e-6, f_aW);
    est.ct_estimated_fq_kn = fq_n / 1e3;
    est.yield_force_kn = est.ct_estimated_fq_kn * 0.85;
    est.peak_force_kn = est.ct_estimated_fq_kn * 1.15;
    // ASTM E1820 近似弹性柔度刚度
    const double E_eff = E / (1.0 - mat.poissons_ratio * mat.poissons_ratio);
    const double compliance_m_per_n =
        (1.0 / (E_eff * B)) * std::pow((1.0 + alpha) / (1.0 - alpha), 2) *
        (2.163 + 12.219 * alpha - 20.065 * alpha * alpha -
         0.9925 * alpha * alpha * alpha + 20.609 * std::pow(alpha, 4) -
         9.9314 * std::pow(alpha, 5));
    est.elastic_stiffness_kn_per_mm =
        (1.0 / std::max(1e-12, compliance_m_per_n)) * 1e-6;
  } else if (config.template_id == QStringLiteral("senb_bending")) {
    const double W = meta.specimen_width;
    const double B = meta.specimen_thickness;
    const double S = meta.gauge_length;
    const double alpha = meta.crack_length / std::max(1e-6, W);
    // ASTM E1820 / E399 SENB shape factor f(a/W)
    const double f_senb =
        (3.0 * std::sqrt(alpha) *
         (1.99 - alpha * (1.0 - alpha) *
                     (2.15 - 3.93 * alpha + 2.7 * alpha * alpha))) /
        (2.0 * (1.0 + 2.0 * alpha) * std::pow(1.0 - alpha, 1.5));
    est.ct_shape_factor = f_senb;
    // K_I = (P * S) / (B * W^(3/2)) * f(a/W) => P_Q = K_IC * B * W^(3/2) / (S * f)
    const double fq_n = mat.fracture_toughness_kic * B * std::pow(W, 1.5) /
                        std::max(1e-9, S * f_senb);
    est.ct_estimated_fq_kn = fq_n / 1e3;
    est.yield_force_kn = est.ct_estimated_fq_kn * 0.85;
    est.peak_force_kn = est.ct_estimated_fq_kn * 1.15;
    // Cracked beam bending stiffness approximation
    const double k_beam_n_per_m =
        (4.0 * E * B * std::pow(W * (1.0 - 0.55 * alpha), 3)) /
        std::max(1e-9, S * S * S);
    est.elastic_stiffness_kn_per_mm = k_beam_n_per_m * 1e-6;
  } else if (config.template_id == QStringLiteral("cruciform_biaxial")) {
    const double beta =
        override_double(meta.resolved_geometry, QStringLiteral("biaxial_ratio"), 1.0);
    // Plane-stress biaxial effective stiffness & von Mises yield factor:
    // sigma_eq = sigma_x * sqrt(1 - beta + beta^2)
    const double vm_factor =
        std::max(0.5, std::sqrt(std::max(0.25, 1.0 - beta + beta * beta)));
    const double biaxial_stiff_factor =
        1.0 / std::max(0.4, 1.0 - mat.poissons_ratio * std::clamp(beta, -1.0, 1.0));
    est.elastic_stiffness_kn_per_mm =
        (E * meta.cross_section_area / std::max(1e-6, meta.total_length)) *
        biaxial_stiff_factor * 1e-6;
    est.yield_force_kn = ((sy / vm_factor) * meta.cross_section_area) / 1e3;
    est.peak_force_kn = ((su / vm_factor) * meta.cross_section_area) / 1e3;
  } else {
    est.elastic_stiffness_kn_per_mm =
        (E * meta.cross_section_area / std::max(1e-6, meta.gauge_length)) * 1e-6;
    est.yield_force_kn = (sy * meta.cross_section_area) / 1e3;
    // 压缩含端面摩擦鼓胀修正系数 (~1.08)
    const double comp_factor =
        (config.template_id == QStringLiteral("compression_cylinder"))
            ? (1.0 + 0.4 * config.friction_coefficient)
            : 1.0;
    est.peak_force_kn = (su * meta.cross_section_area * comp_factor) / 1e3;
  }

  est.recommended_machine_capacity_kn =
      recommend_machine_frame_kn(est.peak_force_kn);
  est.evaluated_machine_capacity_kn = config.machine_capacity_kn > 0.0
                                          ? config.machine_capacity_kn
                                          : est.recommended_machine_capacity_kn;
  est.load_utilization_pct =
      100.0 * est.peak_force_kn / std::max(1e-3, est.evaluated_machine_capacity_kn);
  est.stroke_utilization_pct =
      100.0 * est.estimated_stroke_mm / std::max(1.0, config.max_stroke_mm);

  if (est.load_utilization_pct >= 95.0 || est.stroke_utilization_pct >= 95.0) {
    est.safety_status = QStringLiteral("overload_risk");
    if (est.load_utilization_pct >= 95.0) {
      est.warnings << QString::fromUtf8(
                          "过载风险：预估峰值载荷 %1 kN 接近或超过所选试验机量程 %2 kN（占比 %3%），建议切换至 %4 kN 机型或缩小试样截面。")
                          .arg(est.peak_force_kn, 0, 'f', 2)
                          .arg(est.evaluated_machine_capacity_kn, 0, 'f', 1)
                          .arg(est.load_utilization_pct, 0, 'f', 1)
                          .arg(est.recommended_machine_capacity_kn, 0, 'f', 0);
    }
    if (est.stroke_utilization_pct >= 95.0) {
      est.warnings << QString::fromUtf8(
                          "行程超限风险：目标位移 %1 mm 超出安全行程 %2 mm。")
                          .arg(est.estimated_stroke_mm, 0, 'f', 2)
                          .arg(config.max_stroke_mm, 0, 'f', 1);
    }
  } else if (est.load_utilization_pct >= 80.0 || est.load_utilization_pct < 10.0) {
    est.safety_status = QStringLiteral("caution");
    if (est.load_utilization_pct >= 80.0) {
      est.warnings << QString::fromUtf8(
                          "量程偏紧：预估峰值载荷占试验机量程 %1%，建议校核过载保护限位或升级至 %2 kN 机型。")
                          .arg(est.load_utilization_pct, 0, 'f', 1)
                          .arg(est.recommended_machine_capacity_kn, 0, 'f', 0);
    } else {
      est.warnings << QString::fromUtf8(
                          "测力分辨率偏低：预估峰值载荷仅占试验机量程 %1%，建议选用 %2 kN 小量程传感器以提高精度。")
                          .arg(est.load_utilization_pct, 0, 'f', 1)
                          .arg(est.recommended_machine_capacity_kn, 0, 'f', 0);
    }
  } else {
    est.safety_status = QStringLiteral("safe");
    est.recommendations << QString::fromUtf8(
                               "量程匹配良好：预估峰值载荷 %1 kN，适配 %2 kN 试验机（载荷占比 %3%，安全裕度 %4%）。")
                               .arg(est.peak_force_kn, 0, 'f', 2)
                               .arg(est.evaluated_machine_capacity_kn, 0, 'f', 0)
                               .arg(est.load_utilization_pct, 0, 'f', 1)
                               .arg(100.0 - est.load_utilization_pct, 0, 'f', 1);
  }

  // 生成 25 点毫秒级解析预演曲线（对标 MTS 虚拟试样即时预演）
  const double eps_y = sy / std::max(1.0, E);
  const double eps_max = std::max(
      eps_y * 2.0,
      est.estimated_stroke_mm / std::max(1e-3, est.gauge_length_mm));
  const int n_pts = 25;
  for (int i = 0; i < n_pts; ++i) {
    const double frac = static_cast<double>(i) / static_cast<double>(n_pts - 1);
    const double eps = frac * eps_max;
    double stress_pa = 0.0;
    if (eps <= eps_y || config.elastic_only) {
      stress_pa = E * eps;
    } else {
      const double eps_p = eps - eps_y;
      const double hardened = sy + H * eps_p;
      // 超过峰值后引入轻微工程软化（颈缩提示）
      if (hardened <= su) {
        stress_pa = hardened;
      } else {
        const double over = (hardened - su) / std::max(1.0, su);
        stress_pa = su * std::max(0.75, 1.0 - 0.18 * over);
      }
    }
    const double disp_mm = eps * est.gauge_length_mm;
    const double force_kn =
        (config.template_id == QStringLiteral("ct_fracture"))
            ? std::min(est.peak_force_kn, est.elastic_stiffness_kn_per_mm * disp_mm)
            : (stress_pa * meta.cross_section_area) / 1e3;
    QJsonObject pt;
    pt.insert("disp_mm", disp_mm);
    pt.insert("force_kn", force_kn);
    pt.insert("eng_strain_pct", eps * 100.0);
    pt.insert("eng_stress_mpa", stress_pa / 1e6);
    est.preview_curve.append(pt);
  }

  est.ok = true;
  return est;
}

VirtualSpecimenBuildOutcome VirtualSpecimenService::create_simulation(
    const VirtualTestConfig& config) {
  VirtualSpecimenBuildOutcome out;

  // 1. 先执行毫秒级预检
  out.estimate = estimate(config);
  if (!out.estimate.ok) {
    out.error = out.estimate.error;
    return out;
  }

  if (config.workspace_dir.trimmed().isEmpty()) {
    out.error = QStringLiteral("workspace_dir is required.");
    return out;
  }

  const QString safe_case = sanitize_id(config.case_name, config.template_id);
  const QDir base_dir(config.workspace_dir);
  if (!QDir().mkpath(base_dir.absolutePath())) {
    out.error = QStringLiteral("Failed to create workspace directory: %1")
                    .arg(base_dir.absolutePath());
    return out;
  }

  const QString project_path =
      base_dir.filePath(safe_case + QStringLiteral(".gmp.yaml"));
  const QString case_work_dir = project_case_work_dir(project_path);
  QDir().mkpath(case_work_dir);

  const QString mesh_path =
      QDir(case_work_dir).filePath(safe_case + QStringLiteral(".msh"));
  const QString geo_path =
      QDir(case_work_dir).filePath(safe_case + QStringLiteral(".geo"));
  const QString input_path =
      QDir(case_work_dir).filePath(safe_case + QStringLiteral(".i"));

  // 2. 生成 OpenCASCADE / Gmsh 试样网格
  SpecimenMeshSpec mesh_spec;
  mesh_spec.template_id = config.template_id;
  mesh_spec.dim = config.dim;
  mesh_spec.geometry = config.geometry;
  mesh_spec.mesh_size = config.mesh_size;
  mesh_spec.refined_mesh_size = config.refined_mesh_size;
  mesh_spec.elem_order = config.elem_order;
  mesh_spec.output_msh_path = mesh_path;
  mesh_spec.geo_output_path = geo_path;

  out.mesh_outcome = SpecimenMeshBuilder::build(mesh_spec);
  if (!out.mesh_outcome.ok) {
    out.error = out.mesh_outcome.error;
    return out;
  }

  // 3. 加载应用档案（默认 hc_moose-opt）
  ApplicationProfileRegistry prof_reg;
  prof_reg.reload();
  ApplicationProfile profile = prof_reg.profile(config.application_profile_id);
  if (!profile.valid) {
    profile = prof_reg.profile(QStringLiteral("hc_moose-opt"));
  }
  if (!profile.valid && !prof_reg.profiles().isEmpty()) {
    profile = prof_reg.profiles().first();
  }
  if (!profile.valid) {
    out.error = QStringLiteral("No valid MOOSE ApplicationProfile found.");
    return out;
  }

  // 4. 生成 MOOSE .i 文件（使用绝对网格路径供 GUI 浏览，快照导出时由 SnapshotService 归一化）
  const SpecimenMaterialPreset mat =
      resolve_material(config.material_id, config.material_overrides);
  const QString input_text = generate_specimen_moose_input(
      config, mat, out.mesh_outcome, out.mesh_outcome.mesh_path);

  {
    QSaveFile f(input_path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
      out.error = QStringLiteral("Failed to write MOOSE input: %1").arg(input_path);
      return out;
    }
    f.write(input_text.toUtf8());
    if (!f.commit()) {
      out.error = QStringLiteral("Failed to commit MOOSE input: %1").arg(input_path);
      return out;
    }
  }

  // 5. 组装符合 schema v2 的 ProjectData + ProjectDocument 并落盘 .gmp.yaml
  ProjectData pdata;
  pdata.schema_version = 2;
  pdata.application_profile = {
      {"id", profile.id},
      {"display_name", profile.display_name},
      {"version", profile.version},
      {"solver_program", profile.solver_program},
      {"solver_id", profile.solver_id},
      {"mapping_version", profile.mapping_version},
  };
  pdata.unit_contract = {
      {"name", "SI"},
      {"length", "m"},
      {"force", "N"},
      {"time", "s"},
      {"mass", "kg"},
      {"pressure", "Pa"},
      {"temperature", "K"},
  };
  pdata.mesh_snapshot = out.mesh_outcome.manifest;
  pdata.model_roots = {
      "Parts",        "Materials", "Sections",   "Assembly", "Steps",
      "Interactions", "Loads",     "BC",         "Functions", "Variables",
      "Physics",      "Mesh",      "Selections", "Outputs",
      "VectorPostprocessors",      "Input Cases", "Jobs",    "Results",
  };

  // 添加模型树核心对象，便于在 gmp_ise 打开时直接浏览全部建模语义
  pdata.model_entries << make_entry(
      "Parts", safe_case + "_part",
      {
          {"template_id", config.template_id},
          {"geometry_source", geo_path},
          {"dim", out.mesh_outcome.mesh_dim},
      });
  pdata.model_entries << make_entry(
      "Mesh", safe_case + "_mesh",
      {
          {"path", out.mesh_outcome.mesh_path},
          {"dim", out.mesh_outcome.mesh_dim},
          {"nodes", out.mesh_outcome.manifest.node_count},
          {"elements", out.mesh_outcome.manifest.element_count},
          {"element_type", out.mesh_outcome.manifest.element_type},
      },
      QStringLiteral("Generated"));
  pdata.model_entries << make_entry(
      "Materials", mat.id,
      {
          {"type", config.elastic_only ? "ComputeIsotropicElasticityTensor"
                                       : "IsotropicPlasticityStressUpdate"},
          {"block", "specimen"},
          {"youngs_modulus", fmt(mat.youngs_modulus)},
          {"poissons_ratio", fmt(mat.poissons_ratio)},
          {"yield_stress", fmt(mat.yield_strength)},
          {"hardening_constant", fmt(mat.hardening_modulus)},
      });
  pdata.model_entries << make_entry(
      "Sections", "specimen_section",
      {
          {"material", mat.id},
          {"block", "specimen"},
      });
  pdata.model_entries << make_entry(
      "Physics", "specimen_mechanics",
      {
          {"action", "QuasiStatic"},
          {"block", "specimen"},
          {"strain", "FINITE"},
          {"incremental", "true"},
          {"volumetric_locking_correction", "true"},
          {"add_variables", "true"},
          {"generate_output", "vonmises_stress stress_xx stress_yy"},
      });
  pdata.model_entries << make_entry(
      "Steps", "virtual_test_step",
      {
          {"type", "Transient"},
          {"start_time", "0.0"},
          {"end_time", fmt(config.end_time)},
          {"dt", fmt(config.end_time / std::max(1, config.num_steps))},
          {"solve_type", "NEWTON"},
          {"automatic_scaling", "true"},
          {"timestepper_type", "IterationAdaptiveDT"},
          {"preconditioning_type", "SMP"},
          {"preconditioning_full", "true"},
      });
  pdata.model_entries << make_entry(
      "Outputs", "virtual_test_outputs",
      {
          {"field_outputs", "vonmises_stress"},
          {"output_exodus", "true"},
          {"output_csv", "true"},
          {"file_base", "specimen_out"},
      });

  // 汇总生成报告
  QStringList report_lines;
  report_lines << "GMP-ISE Virtual Specimen Generation Report (MCP)";
  report_lines << QString("Template: %1 (%2D, axis=%3)")
                      .arg(config.template_id)
                      .arg(out.mesh_outcome.mesh_dim)
                      .arg(out.mesh_outcome.loading_axis);
  report_lines << QString("Material: %1 (%2)")
                      .arg(mat.id, mat.display_name);
  report_lines << QString("Profile: %1 (solver=%2)")
                      .arg(profile.id, profile.solver_program);
  report_lines << QString("Mesh: %1 (%2 nodes, %3 elements, %4)")
                      .arg(out.mesh_outcome.mesh_path)
                      .arg(out.mesh_outcome.manifest.node_count)
                      .arg(out.mesh_outcome.manifest.element_count)
                      .arg(out.mesh_outcome.manifest.element_type);
  report_lines << QString("Physical Groups: %1")
                      .arg(out.mesh_outcome.manifest.group_names().join(", "));
  report_lines << QString("Fast Precheck: F_y=%1 kN, F_peak=%2 kN, status=%3")
                      .arg(out.estimate.yield_force_kn, 0, 'f', 2)
                      .arg(out.estimate.peak_force_kn, 0, 'f', 2)
                      .arg(out.estimate.safety_status);
  out.generation_report = report_lines.join('\n');

  pdata.gmsh_settings = {
      {"output_path", out.mesh_outcome.mesh_path},
      {"physical_group_manifest", out.mesh_outcome.manifest.to_variant_map()},
  };
  pdata.moose_settings = {
      {"mesh_path", out.mesh_outcome.mesh_path},
      {"input_path", input_path},
      {"input_text", input_text},
      {"structured_input", input_text},
      {"generation_report", out.generation_report},
      {"input_mode", "expert"},
  };

  ProjectStore store;
  QString save_err;
  if (!store.save_file(project_path, pdata, &save_err)) {
    out.error = QStringLiteral("Failed to save project file: %1").arg(save_err);
    return out;
  }

  // 6. 校验与可选导出 Snapshot v2
  const QString preflight =
      SnapshotService::preflight_error(profile, out.mesh_outcome.manifest);
  if (!preflight.isEmpty()) {
    out.validation_errors << preflight;
  }
  const auto manifest_issues = out.mesh_outcome.manifest.validate();
  for (const auto& issue : manifest_issues) {
    if (issue.severity == QLatin1String("error")) {
      out.validation_errors << issue.message;
    } else {
      out.validation_warnings << issue.message;
    }
  }
  out.validation_warnings << out.estimate.warnings;

  if (config.export_snapshot && out.validation_errors.isEmpty()) {
    QString norm_input = input_text;
    QMap<QString, QString> file_sources;
    QMap<QString, QString> file_roles;
    const QString norm_err = SnapshotService::normalize_refs(
        out.mesh_outcome.mesh_path, {}, &norm_input, &file_sources, &file_roles);
    if (!norm_err.isEmpty()) {
      out.validation_errors << norm_err;
    } else {
      SnapshotExportRequest req;
      req.dest_parent = case_work_dir;
      req.input_text = norm_input;
      req.input_path_text = input_path;
      req.mesh_path_text = out.mesh_outcome.mesh_path;
      req.input_mode = QStringLiteral("expert");
      req.project_path = project_path;
      req.profile = profile;
      req.unit_contract = pdata.unit_contract;
      req.file_sources = file_sources;
      req.file_roles = file_roles;
      req.physical_groups = out.mesh_outcome.manifest;
      req.generator_version = QStringLiteral("gmp-mcp-specimen-1.0");

      const SnapshotExportOutcome snap = SnapshotService::export_snapshot(req);
      if (snap.ok) {
        out.snapshot_dir = snap.result.dir;
        out.snapshot_manifest = snap.result.manifest;
      } else {
        out.validation_warnings
            << QStringLiteral("Snapshot export skipped: %1").arg(snap.error);
      }
    }
  }

  out.ok = out.validation_errors.isEmpty();
  if (!out.ok) {
    out.error = out.validation_errors.join(QStringLiteral("; "));
  }
  out.project_path = project_path;
  out.mesh_path = out.mesh_outcome.mesh_path;
  out.geo_path = out.mesh_outcome.geo_path;
  out.input_path = input_path;
  out.input_text = input_text;
  return out;
}

MechanicalMetricsResult VirtualSpecimenService::extract_metrics_from_csv(
    const QString& csv_path, double cross_section_area_m2,
    double gauge_length_m) {
  MechanicalMetricsResult res;
  res.csv_path = csv_path;

  const CsvData csv = read_csv_data(csv_path, true);
  if (!csv.valid() || csv.rows.size() < 2) {
    res.error = csv.errors.isEmpty()
                    ? QStringLiteral("CSV has fewer than 2 rows: %1").arg(csv_path)
                    : csv.errors.join(QStringLiteral("; "));
    return res;
  }

  const int col_force =
      find_column(csv.headers, {"load_cell_force", "force_kn", "force", "load", "reaction"});
  const int col_disp =
      find_column(csv.headers, {"crosshead_disp", "disp_mm", "displacement", "disp"});
  const int col_strain =
      find_column(csv.headers, {"extensometer_strain", "eng_strain", "strain"});
  const int col_stress =
      find_column(csv.headers, {"engineering_stress_mpa", "stress_mpa", "stress"});
  const int col_j = find_column(csv.headers, {"j_1", "j_2", "jintegral", "j_integral"});
  const int col_ki =
      find_column(csv.headers, {"ii_ki_1", "ii_ki_2", "k_i_1", "interactionintegralki", "k_i"});

  const bool force_is_kn =
      col_force >= 0 && csv.headers[col_force].toLower().contains("kn");
  const bool disp_is_mm =
      col_disp >= 0 && csv.headers[col_disp].toLower().contains("mm");
  const bool strain_is_pct =
      col_strain >= 0 && csv.headers[col_strain].toLower().contains("pct");
  const bool stress_is_mpa =
      col_stress >= 0 && csv.headers[col_stress].toLower().contains("mpa");

  QVector<double> disps_mm;
  QVector<double> forces_kn;
  QVector<double> strains;
  QVector<double> stresses_mpa;

  for (const auto& row : csv.rows) {
    double f_kn = 0.0;
    if (col_force >= 0 && col_force < row.size()) {
      const double raw = std::abs(row[col_force].toDouble());
      f_kn = force_is_kn ? raw : raw / 1e3;
    }
    double d_mm = 0.0;
    if (col_disp >= 0 && col_disp < row.size()) {
      const double raw = std::abs(row[col_disp].toDouble());
      d_mm = disp_is_mm ? raw : raw * 1e3;
    }
    double eps = 0.0;
    if (col_strain >= 0 && col_strain < row.size()) {
      const double raw = std::abs(row[col_strain].toDouble());
      eps = strain_is_pct ? raw / 100.0 : raw;
    } else if (gauge_length_m > 0.0) {
      eps = (d_mm * 1e-3) / gauge_length_m;
    }
    double sig_mpa = 0.0;
    if (col_stress >= 0 && col_stress < row.size()) {
      const double raw = std::abs(row[col_stress].toDouble());
      sig_mpa = stress_is_mpa ? raw : raw / 1e6;
    } else if (cross_section_area_m2 > 0.0) {
      sig_mpa = (f_kn * 1e3) / (cross_section_area_m2 * 1e6);
    }

    if (col_j >= 0 && col_j < row.size()) {
      res.has_fracture_metrics = true;
      res.peak_j_integral_kj_m2 =
          std::max(res.peak_j_integral_kj_m2, std::abs(row[col_j].toDouble()) / 1e3);
    }
    if (col_ki >= 0 && col_ki < row.size()) {
      res.has_fracture_metrics = true;
      res.peak_ki_mpa_sqrt_m =
          std::max(res.peak_ki_mpa_sqrt_m, std::abs(row[col_ki].toDouble()) / 1e6);
    }

    disps_mm.append(d_mm);
    forces_kn.append(f_kn);
    strains.append(eps);
    stresses_mpa.append(sig_mpa);
  }

  res.sample_count = static_cast<int>(forces_kn.size());
  int peak_idx = 0;
  for (int i = 0; i < res.sample_count; ++i) {
    if (forces_kn[i] > res.peak_force_kn) {
      res.peak_force_kn = forces_kn[i];
      peak_idx = i;
    }
    if (stresses_mpa[i] > res.ultimate_strength_rm_mpa) {
      res.ultimate_strength_rm_mpa = stresses_mpa[i];
    }
    if (strains[i] * 100.0 > res.max_strain_pct) {
      res.max_strain_pct = strains[i] * 100.0;
    }
  }
  res.displacement_at_peak_mm = disps_mm[peak_idx];

  // 初始弹性段线性回归求弹性模量 E (GPa)
  double sum_e2 = 0.0;
  double sum_es = 0.0;
  const double elastic_cap =
      res.ultimate_strength_rm_mpa > 0.0 ? 0.35 * res.ultimate_strength_rm_mpa : 1e30;
  int elastic_pts = 0;
  for (int i = 0; i < res.sample_count; ++i) {
    if (strains[i] > 1e-6 && stresses_mpa[i] > 0.0 &&
        stresses_mpa[i] <= elastic_cap) {
      sum_e2 += strains[i] * strains[i];
      sum_es += strains[i] * stresses_mpa[i];
      elastic_pts++;
    }
  }
  if (elastic_pts >= 1 && sum_e2 > 1e-18) {
    res.youngs_modulus_gpa = (sum_es / sum_e2) / 1e3;  // MPa -> GPa
  } else {
    // 稀疏时间步回退：若首非零点已超 0.35*Rm，取首非零点割线模量
    for (int i = 0; i < res.sample_count; ++i) {
      if (strains[i] > 1e-6 && stresses_mpa[i] > 0.0) {
        res.youngs_modulus_gpa = (stresses_mpa[i] / strains[i]) / 1e3;
        break;
      }
    }
  }

  // 0.2% 规定塑性延伸强度 Rp0.2 交点求解
  if (res.youngs_modulus_gpa > 0.0) {
    const double E_mpa = res.youngs_modulus_gpa * 1e3;
    for (int i = 1; i < res.sample_count; ++i) {
      const double off0 = E_mpa * (strains[i - 1] - 0.002);
      const double off1 = E_mpa * (strains[i] - 0.002);
      const double d0 = stresses_mpa[i - 1] - off0;
      const double d1 = stresses_mpa[i] - off1;
      if (d0 >= 0.0 && d1 <= 0.0 && std::abs(d0 - d1) > 1e-12) {
        const double t = d0 / (d0 - d1);
        res.yield_strength_rp02_mpa =
            stresses_mpa[i - 1] + t * (stresses_mpa[i] - stresses_mpa[i - 1]);
        break;
      }
    }
  }

  // 最多输出 30 点摘要曲线
  const int step = std::max(1, res.sample_count / 30);
  for (int i = 0; i < res.sample_count; i += step) {
    QJsonObject pt;
    pt.insert("disp_mm", disps_mm[i]);
    pt.insert("force_kn", forces_kn[i]);
    pt.insert("eng_strain_pct", strains[i] * 100.0);
    pt.insert("eng_stress_mpa", stresses_mpa[i]);
    res.curve_summary.append(pt);
  }

  res.ok = true;
  return res;
}

ExperimentComparisonResult VirtualSpecimenService::compare_with_experiment_csv(
    const QString& sim_csv_path, const QString& exp_csv_path,
    double cross_section_area_m2, double gauge_length_m) {
  ExperimentComparisonResult cmp;
  cmp.simulation_metrics = extract_metrics_from_csv(
      sim_csv_path, cross_section_area_m2, gauge_length_m);
  if (!cmp.simulation_metrics.ok) {
    cmp.error = QStringLiteral("Simulation CSV error: %1")
                    .arg(cmp.simulation_metrics.error);
    return cmp;
  }
  cmp.experiment_metrics = extract_metrics_from_csv(
      exp_csv_path, cross_section_area_m2, gauge_length_m);
  if (!cmp.experiment_metrics.ok) {
    cmp.error = QStringLiteral("Experiment CSV error: %1")
                    .arg(cmp.experiment_metrics.error);
    return cmp;
  }

  auto extract_xy = [](const QJsonArray& arr, QVector<double>* xs,
                       QVector<double>* ys) {
    QList<QPair<double, double>> pts;
    for (const auto& v : arr) {
      const QJsonObject o = v.toObject();
      pts.append({o.value("disp_mm").toDouble(), o.value("force_kn").toDouble()});
    }
    std::sort(pts.begin(), pts.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& p : pts) {
      xs->append(p.first);
      ys->append(p.second);
    }
  };

  QVector<double> sim_x, sim_y, exp_x, exp_y;
  extract_xy(cmp.simulation_metrics.curve_summary, &sim_x, &sim_y);
  extract_xy(cmp.experiment_metrics.curve_summary, &exp_x, &exp_y);

  const double x_min = std::max(sim_x.first(), exp_x.first());
  const double x_max = std::min(sim_x.last(), exp_x.last());
  if (x_max <= x_min) {
    cmp.error = QStringLiteral(
        "Simulation and experiment displacement ranges do not overlap.");
    return cmp;
  }

  const int N = 40;
  double sum_sq = 0.0;
  for (int i = 0; i < N; ++i) {
    const double x = x_min + (x_max - x_min) * (static_cast<double>(i) / (N - 1));
    const double ys = interp_linear(sim_x, sim_y, x);
    const double ye = interp_linear(exp_x, exp_y, x);
    sum_sq += (ys - ye) * (ys - ye);
  }
  cmp.aligned_points = N;
  cmp.curve_rmse_kn = std::sqrt(sum_sq / static_cast<double>(N));
  const double denom_peak = std::max(1e-6, cmp.experiment_metrics.peak_force_kn);
  cmp.curve_nrmse_pct = 100.0 * cmp.curve_rmse_kn / denom_peak;

  if (cmp.experiment_metrics.youngs_modulus_gpa > 1e-6) {
    cmp.stiffness_error_pct =
        100.0 *
        (cmp.simulation_metrics.youngs_modulus_gpa -
         cmp.experiment_metrics.youngs_modulus_gpa) /
        cmp.experiment_metrics.youngs_modulus_gpa;
  }
  if (cmp.experiment_metrics.yield_strength_rp02_mpa > 1e-6) {
    cmp.yield_error_pct =
        100.0 *
        (cmp.simulation_metrics.yield_strength_rp02_mpa -
         cmp.experiment_metrics.yield_strength_rp02_mpa) /
        cmp.experiment_metrics.yield_strength_rp02_mpa;
  }
  if (cmp.experiment_metrics.peak_force_kn > 1e-6) {
    cmp.peak_load_error_pct =
        100.0 *
        (cmp.simulation_metrics.peak_force_kn -
         cmp.experiment_metrics.peak_force_kn) /
        cmp.experiment_metrics.peak_force_kn;
  }

  cmp.ok = true;
  return cmp;
}

QJsonObject ComplianceCorrectionResult::to_json() const {
  QJsonObject o;
  o.insert("ok", ok);
  if (!error.isEmpty()) o.insert("error", error);
  o.insert("mode", mode);
  o.insert("frame_stiffness_kn_per_mm", frame_stiffness_kn_per_mm);
  o.insert("max_force_kn", max_force_kn);
  o.insert("max_frame_deflection_mm", max_frame_deflection_mm);
  o.insert("raw_stiffness_kn_per_mm", raw_stiffness_kn_per_mm);
  o.insert("corrected_stiffness_kn_per_mm", corrected_stiffness_kn_per_mm);
  o.insert("apparent_modulus_gpa", apparent_modulus_gpa);
  o.insert("corrected_modulus_gpa", corrected_modulus_gpa);
  o.insert("modulus_error_pct", modulus_error_pct);
  o.insert("sample_count", sample_count);
  if (!corrected_csv_path.isEmpty()) {
    o.insert("corrected_csv_path", corrected_csv_path);
  }
  o.insert("comparison_curve", comparison_curve);
  return o;
}

ComplianceCorrectionResult VirtualSpecimenService::correct_machine_compliance(
    const QString& csv_path, double frame_stiffness_kn_per_mm,
    const QString& mode, double cross_section_area_m2, double gauge_length_m,
    const QString& output_csv_path) {
  ComplianceCorrectionResult out;
  out.mode = (mode == QLatin1String("simulate_crosshead"))
                 ? QStringLiteral("simulate_crosshead")
                 : QStringLiteral("remove_compliance");
  out.frame_stiffness_kn_per_mm = frame_stiffness_kn_per_mm;

  if (frame_stiffness_kn_per_mm <= 1e-6) {
    out.error = QStringLiteral("frame_stiffness_kn_per_mm must be > 0.");
    return out;
  }

  const MechanicalMetricsResult base = extract_metrics_from_csv(
      csv_path, cross_section_area_m2, gauge_length_m);
  if (!base.ok || base.curve_summary.size() < 2) {
    out.error = base.error.isEmpty()
                    ? QStringLiteral("Insufficient CSV points for compliance correction.")
                    : base.error;
    return out;
  }

  QVector<double> raw_d, corr_d, forces, stresses_mpa;
  double max_f = 0.0;
  double inferred_area_mm2 =
      cross_section_area_m2 > 0.0 ? cross_section_area_m2 * 1e6 : 0.0;
  double inferred_gauge_mm =
      gauge_length_m > 0.0 ? gauge_length_m * 1e3 : 0.0;

  for (const QJsonValue& v : base.curve_summary) {
    const QJsonObject pt = v.toObject();
    const double d = pt.value("disp_mm").toDouble();
    const double f = pt.value("force_kn").toDouble();
    const double s = pt.value("eng_stress_mpa").toDouble();
    const double e_pct = pt.value("eng_strain_pct").toDouble();
    const double delta_frame = f / frame_stiffness_kn_per_mm;
    max_f = std::max(max_f, std::abs(f));

    if (inferred_area_mm2 <= 0.0 && std::abs(s) > 1e-6 && std::abs(f) > 1e-6) {
      // stress_mpa = force_N / area_mm2 = (f * 1000) / area_mm2
      inferred_area_mm2 = (std::abs(f) * 1000.0) / std::abs(s);
    }
    if (inferred_gauge_mm <= 0.0 && std::abs(e_pct) > 1e-6 && std::abs(d) > 1e-6) {
      inferred_gauge_mm = std::abs(d) / (std::abs(e_pct) / 100.0);
    }

    if (out.mode == QLatin1String("simulate_crosshead")) {
      raw_d.append(d + delta_frame);
      corr_d.append(d);
    } else {
      raw_d.append(d);
      corr_d.append(std::max(0.0, d - delta_frame));
    }
    forces.append(f);
    stresses_mpa.append(s);
  }

  if (inferred_gauge_mm <= 0.0) inferred_gauge_mm = 50.0;
  if (inferred_area_mm2 <= 0.0) inferred_area_mm2 = 60.0;

  // Least-squares elastic stiffness in [10%, 45%] peak load window
  auto fit_stiffness = [&](const QVector<double>& x, const QVector<double>& y) {
    double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0;
    int n = 0;
    for (int i = 0; i < x.size(); ++i) {
      if (max_f > 1e-6 && (y[i] < 0.08 * max_f || y[i] > 0.50 * max_f)) continue;
      sx += x[i];
      sy += y[i];
      sxx += x[i] * x[i];
      sxy += x[i] * y[i];
      ++n;
    }
    if (n < 2) {
      sx = sy = sxx = sxy = 0.0;
      n = std::min<int>(4, x.size());
      for (int i = 0; i < n; ++i) {
        sx += x[i];
        sy += y[i];
        sxx += x[i] * x[i];
        sxy += x[i] * y[i];
      }
    }
    const double denom = n * sxx - sx * sx;
    if (std::abs(denom) < 1e-12) return 0.0;
    return (n * sxy - sx * sy) / denom;
  };

  out.max_force_kn = max_f;
  out.max_frame_deflection_mm = max_f / frame_stiffness_kn_per_mm;
  out.raw_stiffness_kn_per_mm = fit_stiffness(raw_d, forces);
  out.corrected_stiffness_kn_per_mm = fit_stiffness(corr_d, forces);

  // K (kN/mm) = E (GPa) * A (mm^2) / L (mm)  =>  E (GPa) = K * L / A
  out.apparent_modulus_gpa =
      out.raw_stiffness_kn_per_mm * inferred_gauge_mm / inferred_area_mm2;
  out.corrected_modulus_gpa =
      out.corrected_stiffness_kn_per_mm * inferred_gauge_mm / inferred_area_mm2;
  if (out.corrected_modulus_gpa > 1e-6) {
    out.modulus_error_pct =
        100.0 * (out.apparent_modulus_gpa - out.corrected_modulus_gpa) /
        out.corrected_modulus_gpa;
  }
  out.sample_count = forces.size();

  QString out_csv = output_csv_path.trimmed();
  if (out_csv.isEmpty()) {
    const QFileInfo fi(csv_path);
    out_csv = fi.dir().filePath(fi.completeBaseName() +
                                QStringLiteral("_compliance_corrected.csv"));
  }
  QDir().mkpath(QFileInfo(out_csv).absolutePath());
  QFile f_out(out_csv);
  if (f_out.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
    QTextStream ts(&f_out);
    ts << "time,crosshead_disp_mm,frame_deflection_mm,corrected_disp_mm,force_kn,"
          "eng_strain,eng_stress_mpa\n";
    for (int i = 0; i < forces.size(); ++i) {
      const double t =
          forces.size() > 1 ? static_cast<double>(i) / (forces.size() - 1) : 0.0;
      const double f_def = forces[i] / frame_stiffness_kn_per_mm;
      const double eps = corr_d[i] / inferred_gauge_mm;
      const double sig = (forces[i] * 1000.0) / inferred_area_mm2;
      ts << QString::number(t, 'g', 8) << ","
         << QString::number(raw_d[i], 'g', 8) << ","
         << QString::number(f_def, 'g', 8) << ","
         << QString::number(corr_d[i], 'g', 8) << ","
         << QString::number(forces[i], 'g', 8) << ","
         << QString::number(eps, 'g', 8) << ","
         << QString::number(sig, 'g', 8) << "\n";
      QJsonObject pt;
      pt.insert("crosshead_disp_mm", raw_d[i]);
      pt.insert("frame_deflection_mm", f_def);
      pt.insert("corrected_disp_mm", corr_d[i]);
      pt.insert("force_kn", forces[i]);
      pt.insert("eng_strain_pct", eps * 100.0);
      pt.insert("eng_stress_mpa", sig);
      out.comparison_curve.append(pt);
    }
    f_out.close();
    out.corrected_csv_path = out_csv;
  }

  out.ok = true;
  return out;
}

QJsonObject CyclicHysteresisResult::to_json() const {
  QJsonObject o;
  o.insert("ok", ok);
  if (!error.isEmpty()) o.insert("error", error);
  o.insert("csv_path", csv_path);
  o.insert("sample_count", sample_count);
  o.insert("peak_tensile_force_kn", peak_tensile_force_kn);
  o.insert("peak_compressive_force_kn", peak_compressive_force_kn);
  o.insert("max_stress_mpa", max_stress_mpa);
  o.insert("min_stress_mpa", min_stress_mpa);
  o.insert("stress_amplitude_mpa", stress_amplitude_mpa);
  o.insert("mean_stress_mpa", mean_stress_mpa);
  o.insert("stress_ratio_r", stress_ratio_r);
  o.insert("max_strain_pct", max_strain_pct);
  o.insert("min_strain_pct", min_strain_pct);
  o.insert("total_strain_amplitude_pct", total_strain_amplitude_pct);
  o.insert("plastic_strain_amplitude_pct", plastic_strain_amplitude_pct);
  o.insert("hysteresis_energy_mj_per_mm3", hysteresis_energy_mj_per_mm3);
  o.insert("coffin_manson_estimated_cycles_nf",
           coffin_manson_estimated_cycles_nf);
  o.insert("hysteresis_loop", hysteresis_loop);
  return o;
}

CyclicHysteresisResult VirtualSpecimenService::analyze_cyclic_hysteresis(
    const QString& csv_path, double youngs_modulus_gpa,
    double fatigue_ductility_coeff, double fatigue_ductility_exp) {
  CyclicHysteresisResult out;
  out.csv_path = csv_path;
  QFile f(csv_path);
  if (csv_path.trimmed().isEmpty() ||
      !f.open(QIODevice::ReadOnly | QIODevice::Text)) {
    out.error = QStringLiteral("Cannot open cyclic CSV: %1").arg(csv_path);
    return out;
  }
  QTextStream in(&f);
  if (in.atEnd()) {
    out.error = QStringLiteral("Cyclic CSV is empty.");
    return out;
  }
  const QStringList headers = in.readLine().split(',');
  auto find_col = [&](const QStringList& keys) -> int {
    for (const QString& k : keys) {
      for (int i = 0; i < headers.size(); ++i) {
        if (headers[i].trimmed().toLower().contains(k)) return i;
      }
    }
    return -1;
  };
  const int c_time = find_col({"time"});
  const int c_disp = find_col({"crosshead_disp", "disp_mm", "load_disp", "disp"});
  const int c_strain = find_col({"extensometer_strain", "eng_strain", "strain"});
  const int c_force = find_col({"load_cell_force", "reaction_force", "force_kn", "force"});
  const int c_stress = find_col({"engineering_stress", "eng_stress", "stress_mpa", "stress"});

  if (c_strain < 0 && c_disp < 0) {
    out.error = QStringLiteral("Cyclic CSV lacks strain/displacement column.");
    return out;
  }
  if (c_stress < 0 && c_force < 0) {
    out.error = QStringLiteral("Cyclic CSV lacks stress/force column.");
    return out;
  }

  const bool force_in_kn =
      c_force >= 0 && headers[c_force].trimmed().toLower().contains("_kn");
  const bool disp_in_mm =
      c_disp >= 0 && headers[c_disp].trimmed().toLower().contains("_mm");

  QVector<double> times, disps_mm, strains, forces_kn, stresses_mpa;
  while (!in.atEnd()) {
    const QString line = in.readLine().trimmed();
    if (line.isEmpty()) continue;
    const QStringList parts = line.split(',');
    if (parts.size() < 2) continue;
    bool ok_num = false;
    const double t = c_time >= 0 ? parts.value(c_time).toDouble(&ok_num) : times.size();
    const double d_raw = c_disp >= 0 ? parts.value(c_disp).toDouble() : 0.0;
    const double d_mm = disp_in_mm ? d_raw : d_raw * 1e3;
    const double eps = c_strain >= 0 ? parts.value(c_strain).toDouble() : (d_mm / 50.0);
    const double f_raw = c_force >= 0 ? parts.value(c_force).toDouble() : 0.0;
    const double f_kn = force_in_kn ? f_raw : f_raw * 1e-3;
    double sig_mpa =
        c_stress >= 0 ? parts.value(c_stress).toDouble() : (f_kn * 1000.0 / 50.0);
    if (c_force >= 0 && f_kn < 0.0 && sig_mpa > 0.0) {
      sig_mpa = -sig_mpa;
    }
    times.append(t);
    disps_mm.append(d_mm);
    strains.append(eps);
    forces_kn.append(f_kn);
    stresses_mpa.append(sig_mpa);
  }
  if (strains.size() < 4) {
    out.error = QStringLiteral("Cyclic CSV needs at least 4 samples.");
    return out;
  }

  out.sample_count = strains.size();
  out.peak_tensile_force_kn = *std::max_element(forces_kn.begin(), forces_kn.end());
  out.peak_compressive_force_kn = *std::min_element(forces_kn.begin(), forces_kn.end());
  out.max_stress_mpa = *std::max_element(stresses_mpa.begin(), stresses_mpa.end());
  out.min_stress_mpa = *std::min_element(stresses_mpa.begin(), stresses_mpa.end());
  out.stress_amplitude_mpa = 0.5 * (out.max_stress_mpa - out.min_stress_mpa);
  out.mean_stress_mpa = 0.5 * (out.max_stress_mpa + out.min_stress_mpa);
  out.stress_ratio_r =
      std::abs(out.max_stress_mpa) > 1e-6 ? (out.min_stress_mpa / out.max_stress_mpa) : -1.0;

  const double eps_max = *std::max_element(strains.begin(), strains.end());
  const double eps_min = *std::min_element(strains.begin(), strains.end());
  out.max_strain_pct = eps_max * 100.0;
  out.min_strain_pct = eps_min * 100.0;
  const double total_amp = 0.5 * (eps_max - eps_min);
  const double E_mpa = std::max(1000.0, youngs_modulus_gpa * 1000.0);
  const double elastic_amp = out.stress_amplitude_mpa / E_mpa;
  const double plastic_amp = std::max(0.0, total_amp - elastic_amp);
  out.total_strain_amplitude_pct = total_amp * 100.0;
  out.plastic_strain_amplitude_pct = plastic_amp * 100.0;

  // Signed loop work integral W_p = |∮ σ dε| in MPa = MJ/m^3 = mJ/mm^3
  double loop_energy = 0.0;
  for (int i = 1; i < strains.size(); ++i) {
    const double d_eps = strains[i] - strains[i - 1];
    const double s_mid = 0.5 * (stresses_mpa[i] + stresses_mpa[i - 1]);
    loop_energy += s_mid * d_eps;
  }
  out.hysteresis_energy_mj_per_mm3 = std::abs(loop_energy);

  // Coffin-Manson: Δε_p / 2 = ε'_f * (2 N_f)^c
  if (plastic_amp > 1e-6 && fatigue_ductility_coeff > 1e-6 &&
      fatigue_ductility_exp < -1e-3) {
    const double two_nf =
        std::pow(plastic_amp / fatigue_ductility_coeff, 1.0 / fatigue_ductility_exp);
    out.coffin_manson_estimated_cycles_nf = std::min(1e9, std::max(1.0, 0.5 * two_nf));
  } else {
    out.coffin_manson_estimated_cycles_nf = 1e7;  // High-cycle elastic endurance regime
  }

  const int stride = std::max<int>(1, strains.size() / 48);
  for (int i = 0; i < strains.size(); i += stride) {
    QJsonObject pt;
    pt.insert("time", times[i]);
    pt.insert("disp_mm", disps_mm[i]);
    pt.insert("force_kn", forces_kn[i]);
    pt.insert("strain_pct", strains[i] * 100.0);
    pt.insert("stress_mpa", stresses_mpa[i]);
    out.hysteresis_loop.append(pt);
  }
  out.ok = true;
  return out;
}

QJsonObject TestingMachineProfile::to_json() const {
  QJsonObject o;
  o.insert("model_id", model_id);
  o.insert("display_name", display_name);
  o.insert("series", series);
  o.insert("capacity_kn", capacity_kn);
  o.insert("max_stroke_mm", max_stroke_mm);
  o.insert("frame_stiffness_kn_per_mm", frame_stiffness_kn_per_mm);
  o.insert("max_frequency_hz", max_frequency_hz);
  o.insert("max_furnace_temp_c", max_furnace_temp_c);
  o.insert("accuracy_class", accuracy_class);
  o.insert("notes", notes);
  return o;
}

QJsonObject MachineRecommendationResult::to_json() const {
  QJsonObject o;
  o.insert("ok", ok);
  if (!error.isEmpty()) o.insert("error", error);
  o.insert("recommended_model_id", recommended_model_id);
  o.insert("recommended_display_name", recommended_display_name);
  o.insert("recommended_capacity_kn", recommended_capacity_kn);
  o.insert("load_utilization_pct", load_utilization_pct);
  o.insert("predicted_compliance_error_pct", predicted_compliance_error_pct);
  o.insert("recommended_grip", recommended_grip);
  o.insert("recommended_extensometer", recommended_extensometer);
  o.insert("selection_reasons", QJsonArray::fromStringList(selection_reasons));
  o.insert("candidates", candidates);
  return o;
}

QJsonObject TestProcedureResult::to_json() const {
  QJsonObject o;
  o.insert("ok", ok);
  if (!error.isEmpty()) o.insert("error", error);
  o.insert("standard_ref", standard_ref);
  o.insert("control_method", control_method);
  o.insert("procedure_md_path", procedure_md_path);
  o.insert("waveform_csv_path", waveform_csv_path);
  o.insert("procedure_json_path", procedure_json_path);
  o.insert("load_alarm_kn", load_alarm_kn);
  o.insert("stroke_alarm_mm", stroke_alarm_mm);
  o.insert("extensometer_removal_strain_pct", extensometer_removal_strain_pct);
  o.insert("waveform_points", waveform_points);
  o.insert("machine_recommendation", machine_recommendation);
  o.insert("steps", steps);
  return o;
}

QList<TestingMachineProfile> VirtualSpecimenService::testing_machine_catalog() {
  return {
      {"DNS-10", "中机试验 DNS-10 电子万能试验机 (10 kN)", "electromechanical",
       10.0, 600.0, 45.0, 0.0, 25.0, "0.5级 (ISO 7500-1 / JJG 139)",
       "适用于薄膜、小截面铝合金、高分子与微载荷精密力学测试"},
      {"DNS-50", "中机试验 DNS-50 电子万能试验机 (50 kN)", "electromechanical",
       50.0, 800.0, 140.0, 0.0, 25.0, "0.5级 (ISO 7500-1 / JJG 139)",
       "常规金属薄板、复合材料标准拉伸/弯曲/剥离主力机型"},
      {"DNS-100", "中机试验 DNS-100 电子万能试验机 (100 kN)", "electromechanical",
       100.0, 1000.0, 220.0, 0.0, 25.0, "0.5级 (ISO 7500-1 / JJG 139)",
       "试验室标准主力机型，覆盖 GB/T 228.1 / 7314 / MT2.0 常规金属试样"},
      {"DNS-300", "中机试验 DNS-300 电子万能试验机 (300 kN)", "electromechanical",
       300.0, 1000.0, 420.0, 0.0, 25.0, "0.5级 (ISO 7500-1 / JJG 139)",
       "高强钢、大截面棒材及高刚度压缩试验"},
      {"SDS-100", "中机试验 SDS-100 电液伺服动静万能试验机 (100 kN / 50 Hz)",
       "servo_hydraulic", 100.0, 150.0, 260.0, 50.0, 25.0,
       "0.5级动态闭环 (ASTM E467 / E606)",
       "支持 CT 疲劳预制裂纹、低周疲劳滞回环 (LCF) 及高频疲劳测试"},
      {"SDS-250", "中机试验 SDS-250 电液伺服动静万能试验机 (250 kN / 30 Hz)",
       "servo_hydraulic", 250.0, 150.0, 480.0, 30.0, 25.0,
       "0.5级动态闭环 (ASTM E467 / E399)",
       "大载荷断裂韧度 CT/SE(B)、钛合金/高强钢低周疲劳与混合试验"},
      {"SDS-100-BIAX", "中机试验 SDS-100-BIAX 平面双轴电液伺服试验系统 (4×100 kN / 30 Hz)",
       "planar_biaxial", 100.0, 120.0, 280.0, 30.0, 25.0,
       "0.5级四作动器同步闭环 (ISO 16842)",
       "正交四作动器中心防偏移控制，支持十字试样任意双轴加载比与屈服面测试"},
      {"RDL-100-HT", "中机试验 RDL-100-HT 高温蠕变与 TMF 热机械疲劳系统 (100 kN / 1200°C)",
       "high_temp_tmf", 100.0, 120.0, 210.0, 10.0, 1200.0,
       "0.5级 + ±1°C 炉温控制 (ASTM E2368 / GB/T 2039)",
       "配置三段式对开高温炉、水冷液压夹具与高频感应/同反相 TMF 控制器"},
      {"SSRT-50-H2", "中机试验 SSRT-50-H2 临氢慢应变速率高压釜试验系统 (50 kN / 100 MPa H2)",
       "hydrogen_ssrt", 50.0, 100.0, 165.0, 0.0, 200.0,
       "0.5级 + 10^-7 s^-1 超慢速伺服 (GB/T 34542 / ASTM G129)",
       "配 100 MPa 防氢脆高压釜、内置载荷传感器与激光引伸计，专用于储氢/输氢材料评估"},
      {"WAW-1000", "中机试验 WAW-1000 微机控制电液伺服万能试验机 (1000 kN)",
       "heavy_universal", 1000.0, 250.0, 950.0, 0.0, 25.0,
       "0.5级重载机架 (GB/T 228.1 / 7314)",
       "大规格棒材、重载圆柱压缩与高吨位结构件测试"},
  };
}

MachineRecommendationResult VirtualSpecimenService::recommend_testing_machine(
    const VirtualTestConfig& config, double target_frequency_hz) {
  MachineRecommendationResult out;
  const VirtualSpecimenEstimate est = estimate(config);
  if (!est.ok) {
    out.error = est.error;
    return out;
  }

  const bool needs_furnace =
      (config.template_id == QLatin1String("tmf_high_temp"));
  const bool needs_biaxial =
      (config.template_id == QLatin1String("cruciform_biaxial"));
  const double req_temp_c =
      needs_furnace ? std::max(25.0, config.furnace_temp_k - 273.15) : 25.0;
  const bool needs_dynamic =
      (config.loading_mode == QLatin1String("cyclic_lcf") ||
       config.template_id == QLatin1String("ct_fracture") ||
       config.template_id == QLatin1String("senb_bending") ||
       needs_biaxial ||
       target_frequency_hz > 0.1);
  const double req_freq =
      needs_dynamic ? std::max(1.0, target_frequency_hz) : 0.0;

  // 配套夹具与引伸计推荐
  if (config.template_id == QLatin1String("ct_fracture")) {
    out.recommended_grip = QStringLiteral("ASTM E399 专用双耳 U 型销孔拉伸夹具 (配淬火加载销)");
    out.recommended_extensometer = QStringLiteral("COD 裂纹张开位移夹式引伸计 (0.5级, 刀口距 5/10 mm)");
  } else if (config.template_id == QLatin1String("senb_bending")) {
    out.recommended_grip = QStringLiteral("ASTM E1820 三点弯曲滚轮支座 (跨距可调 4W) + R5 加载压头");
    out.recommended_extensometer = QStringLiteral("COD 裂纹张开位移夹式引伸计 (0.5级, 积分刀口安装)");
  } else if (config.template_id == QLatin1String("cruciform_biaxial")) {
    out.recommended_grip = QStringLiteral("四通道液压防滑平推双轴夹具 (配激光中心零漂移联动)");
    out.recommended_extensometer = QStringLiteral("3D Stereo-DIC 光学双轴全场应变仪 (同步采集 ε_xx/ε_yy/γ_xy)");
  } else if (config.template_id == QLatin1String("compression_cylinder")) {
    out.recommended_grip = QStringLiteral("自调心球面碳化钨/淬火钢上下压盘 (配对中刻度环)");
    out.recommended_extensometer = QStringLiteral("压缩微变形平均引伸计 / 激光非接触视频引伸计");
  } else if (config.template_id == QLatin1String("mt20_notched_plate")) {
    out.recommended_grip = QStringLiteral("液压平推防滑楔形夹具 (保证宽板零滑移与对中)");
    out.recommended_extensometer = QStringLiteral("2D/3D 数字图像相关光学全场应变系统 (Stereo-DIC)");
  } else if (config.template_id == QLatin1String("tmf_high_temp")) {
    out.recommended_grip = QStringLiteral("水冷耐热合金螺纹/液压夹头 + 三段式对开高温炉");
    out.recommended_extensometer = QStringLiteral("耐高温氧化铝陶瓷杆引伸计 (1200°C, 标距 25 mm)");
  } else {
    out.recommended_grip = QStringLiteral("液压平推楔形拉伸夹具 (配锯齿/V 型颚板)");
    out.recommended_extensometer = QStringLiteral("0.5级电子接触式引伸计 (标距 50 mm, 量程 25 mm) 或视频引伸计");
  }

  struct ScoredRig {
    TestingMachineProfile profile;
    double score = 0.0;
    bool compatible = true;
    double util_pct = 0.0;
    double comp_err_pct = 0.0;
    QStringList reasons;
  };
  QList<ScoredRig> scored;

  const double req_force = std::max(0.1, est.peak_force_kn);
  const double req_stroke = std::max(0.1, est.estimated_stroke_mm);
  const double k_spec = std::max(0.0, est.elastic_stiffness_kn_per_mm);

  for (const auto& m : testing_machine_catalog()) {
    ScoredRig s;
    s.profile = m;
    s.util_pct = 100.0 * req_force / m.capacity_kn;
    if (k_spec > 1e-6 && m.frame_stiffness_kn_per_mm > 1e-6) {
      // Without extensometer: K_app = 1 / (1/K_spec + 1/K_frame) => err = -K_spec/(K_spec+K_frame)
      s.comp_err_pct =
          -100.0 * k_spec / (k_spec + m.frame_stiffness_kn_per_mm);
    }

    double sc = 100.0;
    if (s.util_pct > 90.0) {
      s.compatible = false;
      sc -= 120.0;
      s.reasons << QString("载荷利用率 %1% 超出安全上限 (90%)").arg(s.util_pct, 0, 'f', 1);
    } else if (s.util_pct >= 15.0 && s.util_pct <= 75.0) {
      sc += 25.0;
      s.reasons << QString("处于 JJG 139 / ISO 7500-1 黄金精度量程带 (%1%)").arg(s.util_pct, 0, 'f', 1);
    } else if (s.util_pct < 10.0) {
      sc -= 25.0;
      s.reasons << QString("量程偏大 (利用率 %1% < 10%)，低载分辨力下降").arg(s.util_pct, 0, 'f', 1);
    } else {
      sc += 5.0;
      s.reasons << QString("载荷利用率 %1% (安全可用)").arg(s.util_pct, 0, 'f', 1);
    }

    if (req_stroke > m.max_stroke_mm * 0.85) {
      s.compatible = false;
      sc -= 80.0;
      s.reasons << QString("行程不足 (%1 mm / %2 mm)").arg(req_stroke, 0, 'f', 1).arg(m.max_stroke_mm, 0, 'f', 0);
    }

    if (needs_furnace) {
      if (m.max_furnace_temp_c >= req_temp_c) {
        sc += 40.0;
        s.reasons << QString("满足 %1°C 高温炉与水冷夹持需求 (最高 %2°C)").arg(req_temp_c, 0, 'f', 0).arg(m.max_furnace_temp_c, 0, 'f', 0);
      } else {
        s.compatible = false;
        sc -= 150.0;
        s.reasons << QString("无高温炉配置，无法执行 %1°C TMF 试验").arg(req_temp_c, 0, 'f', 0);
      }
    } else if (m.series == QLatin1String("high_temp_tmf")) {
      sc -= 20.0;  // Reserve specialized high-temp furnace rigs for elevated-temperature tests
    }

    if (needs_biaxial) {
      if (m.series == QLatin1String("planar_biaxial")) {
        sc += 65.0;
        s.reasons << QStringLiteral("四作动器正交平面双轴架构，原生满足 ISO 16842 十字试样中心对称加载");
      } else {
        s.compatible = false;
        sc -= 150.0;
        s.reasons << QStringLiteral("单轴主机无法执行正交四臂双轴比例加载");
      }
    } else if (m.series == QLatin1String("planar_biaxial")) {
      sc -= 30.0;
    }

    if (needs_dynamic) {
      if (m.max_frequency_hz >= req_freq) {
        sc += 35.0;
        s.reasons << QString("具备 %1 Hz 动态电液伺服闭环能力 (满足疲劳/预裂纹)").arg(m.max_frequency_hz, 0, 'f', 0);
      } else {
        s.compatible = false;
        sc -= 100.0;
        s.reasons << QStringLiteral("准静态电子万能机，不适用于循环疲劳/高频预裂纹");
      }
    } else if (m.series == QLatin1String("electromechanical") && !needs_furnace) {
      sc += 10.0;  // Electromechanical rigs are cost/precision-optimal for quasi-static tests
    }

    // Prefer stiffer frames to minimize crosshead compliance error
    sc -= std::min(15.0, std::abs(s.comp_err_pct) * 0.15);
    s.score = sc;
    scored.append(s);
  }

  std::sort(scored.begin(), scored.end(),
            [](const ScoredRig& a, const ScoredRig& b) {
              if (a.compatible != b.compatible) return a.compatible > b.compatible;
              return a.score > b.score;
            });

  if (scored.isEmpty()) {
    out.error = QStringLiteral("Testing machine catalog is empty.");
    return out;
  }

  const auto& best = scored.first();
  out.ok = true;
  out.recommended_model_id = best.profile.model_id;
  out.recommended_display_name = best.profile.display_name;
  out.recommended_capacity_kn = best.profile.capacity_kn;
  out.load_utilization_pct = best.util_pct;
  out.predicted_compliance_error_pct = best.comp_err_pct;
  out.selection_reasons = best.reasons;

  for (const auto& s : scored) {
    QJsonObject c = s.profile.to_json();
    c.insert("compatible", s.compatible);
    c.insert("match_score", std::round(s.score * 10.0) / 10.0);
    c.insert("load_utilization_pct", std::round(s.util_pct * 10.0) / 10.0);
    c.insert("predicted_compliance_error_pct",
             std::round(s.comp_err_pct * 10.0) / 10.0);
    c.insert("reasons", QJsonArray::fromStringList(s.reasons));
    out.candidates.append(c);
  }
  return out;
}

TestProcedureResult VirtualSpecimenService::generate_test_procedure(
    const VirtualTestConfig& config, const QString& output_dir,
    double target_frequency_hz) {
  TestProcedureResult out;
  const VirtualSpecimenEstimate est = estimate(config);
  if (!est.ok) {
    out.error = est.error;
    return out;
  }
  const MachineRecommendationResult rec =
      recommend_testing_machine(config, target_frequency_hz);
  out.machine_recommendation = rec.to_json();

  const SpecimenMaterialPreset mat =
      resolve_material(config.material_id, config.material_overrides);

  if (config.template_id == QLatin1String("ct_fracture")) {
    out.standard_ref = QStringLiteral("ASTM E399-23 / GB/T 4161-2007");
    out.control_method = QStringLiteral("位移/K 速率闭环控制 (0.55–2.75 MPa·√m/s) + 5% 割线法判定 F_Q");
    out.extensometer_removal_strain_pct = 0.0;  // Clip gauge stays on until fracture/pop-in
  } else if (config.template_id == QLatin1String("senb_bending")) {
    out.standard_ref = QStringLiteral("ASTM E1820-23 / GB/T 21143-2014");
    out.control_method = QStringLiteral("三点弯压头位移速率控制 (0.5 mm/min) + 卸载柔度法/单试样 J-R 阻力曲线");
    out.extensometer_removal_strain_pct = 0.0;
  } else if (config.template_id == QLatin1String("cruciform_biaxial")) {
    out.standard_ref = QStringLiteral("ISO 16842:2021 (金属薄板十字试样平面双轴拉伸标准)");
    out.control_method = QStringLiteral("四作动器等速对称中心零漂移位移/载荷比例闭环 (β = Fy/Fx) + Stereo-DIC 同步");
    out.extensometer_removal_strain_pct = 0.0;
  } else if (config.template_id == QLatin1String("compression_cylinder")) {
    out.standard_ref = QStringLiteral("GB/T 7314-2017 / ASTM E9");
    out.control_method = QStringLiteral("横梁位移速率控制 (应变率 ≤ 0.001 s^-1) + 压盘接触润滑/对中校核");
    out.extensometer_removal_strain_pct = 2.0;
  } else if (config.template_id == QLatin1String("mt20_notched_plate")) {
    out.standard_ref = QStringLiteral("Material Testing 2.0 (DIC-FEMU 异形多轴标定规程)");
    out.control_method = QStringLiteral("准静态位移控制 + 同步触发 2D/3D Stereo-DIC 全场散斑采集 (2 Hz)");
    out.extensometer_removal_strain_pct = 0.0;  // Optical non-contact DIC
  } else if (config.template_id == QLatin1String("tmf_high_temp")) {
    out.standard_ref = QStringLiteral("ASTM E2368-10 / GB/T 2039");
    out.control_method = QStringLiteral("热-机同/反相闭环控制 (炉温 ±1°C 均热 15 min 后启动机械应变循环)");
    out.extensometer_removal_strain_pct = 0.0;
  } else if (config.loading_mode == QLatin1String("cyclic_lcf")) {
    out.standard_ref = QStringLiteral("ASTM E606 / GB/T 15248-2008");
    out.control_method = QStringLiteral("全应变幅对称三角/正弦波闭环控制 (R_ε = -1, f = 0.2–1.0 Hz)");
    out.extensometer_removal_strain_pct = 0.0;
  } else {
    out.standard_ref = QStringLiteral("GB/T 228.1-2021 (方法 A 应变速率控制) / ASTM E8");
    out.control_method = QStringLiteral("阶段 1 弹性/屈服段 0.00025 s^-1 (闭环引伸计) -> 阶段 2 强化段 0.0067 s^-1");
    out.extensometer_removal_strain_pct = 1.5;
  }

  out.load_alarm_kn = std::min(rec.recommended_capacity_kn * 0.92,
                               std::max(est.peak_force_kn * 1.25, 5.0));
  out.stroke_alarm_mm = std::max(est.estimated_stroke_mm * 1.5, 5.0);

  auto add_step = [&](int idx, const QString& phase, const QString& action,
                      const QString& criterion) {
    out.steps.append(QJsonObject{
        {"step", idx},
        {"phase", phase},
        {"action", action},
        {"acceptance_criterion", criterion},
    });
  };
  add_step(1, "装夹与对中",
           QString("安装 %1 与 %2，施加预载荷 2% F_max 消除间隙并清零载荷/位移")
               .arg(rec.recommended_grip, rec.recommended_extensometer),
           "同轴度弯曲应变偏差 < 5%");
  add_step(2, "安全限位设置",
           QString("控制器设置载荷上限保护 %1 kN、行程保护 ±%2 mm、断样自动停机阈值 20% 骤降")
               .arg(out.load_alarm_kn, 0, 'f', 1)
               .arg(out.stroke_alarm_mm, 0, 'f', 2),
           "防撞机/防传感器过载联锁激活");
  add_step(3, "正式加载与采集",
           QString("执行 %1；以 20 Hz 同步采集 Load Cell、引伸计/DIC 与时间戳")
               .arg(out.control_method),
           QString("数据无丢帧；%1 预估峰值约 %2 kN")
               .arg(mat.display_name)
               .arg(est.peak_force_kn, 0, 'f', 2));
  add_step(4, "后处理与虚实对标",
           QString("导出实测 CSV，调用 compare_with_experiment_csv 与 correct_machine_compliance (K_frame=%1 kN/mm) 校核虚实误差")
               .arg(rec.candidates.isEmpty()
                        ? 220.0
                        : rec.candidates.first().toObject().value("frame_stiffness_kn_per_mm").toDouble(),
                    0, 'f', 0),
           "弹性模量与峰值载荷虚实误差 < 5%");

  QString dir_path = output_dir.trimmed();
  if (dir_path.isEmpty()) {
    dir_path = QDir::temp().filePath("gmp_test_procedures");
  }
  QDir().mkpath(dir_path);
  const QString stem = config.case_name.trimmed().isEmpty()
                           ? config.template_id
                           : config.case_name.trimmed();
  out.procedure_md_path = QDir(dir_path).filePath(stem + "_test_procedure.md");
  out.waveform_csv_path = QDir(dir_path).filePath(stem + "_actuator_waveform.csv");
  out.procedure_json_path = QDir(dir_path).filePath(stem + "_test_procedure.json");

  // Write actuator command waveform CSV
  const int n_pts = 41;
  const double disp_mm = config.target_displacement * 1e3;
  const double gauge_mm = std::max(10.0, est.gauge_length_mm);
  const double base_temp_c = 23.0;
  const double target_temp_c =
      (config.template_id == QLatin1String("tmf_high_temp"))
          ? (config.furnace_temp_k - 273.15)
          : 23.0;
  {
    QFile wf(out.waveform_csv_path);
    if (!wf.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
      out.error = QStringLiteral("Failed to write waveform CSV: %1")
                      .arg(out.waveform_csv_path);
      return out;
    }
    QTextStream ts(&wf);
    ts << "step,time_s,target_disp_mm,target_strain,target_temp_c,load_limit_kn,phase_tag\n";
    for (int i = 0; i < n_pts; ++i) {
      const double u = static_cast<double>(i) / (n_pts - 1);
      const double t = u * config.end_time;
      double d = disp_mm * u;
      double temp = target_temp_c;
      QString tag = QStringLiteral("monotonic_ramp");
      if (config.loading_mode == QLatin1String("cyclic_lcf")) {
        const double cyc = std::max(1, config.cyclic_cycles);
        d = disp_mm * std::sin(2.0 * 3.141592653589793 * cyc * u);
        tag = (d >= 0.0) ? QStringLiteral("lcf_tension") : QStringLiteral("lcf_compression");
      } else if (config.template_id == QLatin1String("tmf_high_temp")) {
        if (u < 0.25) {
          d = 0.0;
          temp = base_temp_c + (target_temp_c - base_temp_c) * (u / 0.25);
          tag = QStringLiteral("furnace_heatup");
        } else {
          const double v = (u - 0.25) / 0.75;
          d = disp_mm * v;
          temp = target_temp_c;
          tag = QStringLiteral("tmf_loading");
        }
      }
      ts << i << "," << QString::number(t, 'f', 4) << ","
         << QString::number(d, 'f', 5) << ","
         << QString::number(d / gauge_mm, 'f', 6) << ","
         << QString::number(temp, 'f', 2) << ","
         << QString::number(out.load_alarm_kn, 'f', 2) << ","
         << tag << "\n";
    }
    out.waveform_points = n_pts;
  }

  // Write human-readable SOP Markdown
  {
    QFile mf(out.procedure_md_path);
    if (mf.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
      QTextStream ms(&mf);
      ms << "# 中机试验标准力学试验作业指导书 (SOP)\n\n"
         << "- **算例标识**: `" << stem << "`\n"
         << "- **试样模板 / 材料**: `" << config.template_id << "` / " << mat.display_name << "\n"
         << "- **依据标准**: " << out.standard_ref << "\n"
         << "- **控制模式**: " << out.control_method << "\n"
         << "- **推荐主机**: **" << rec.recommended_display_name << "**（量程利用率 "
         << QString::number(rec.load_utilization_pct, 'f', 1) << "%）\n"
         << "- **推荐夹具**: " << rec.recommended_grip << "\n"
         << "- **推荐引伸计 / 传感器**: " << rec.recommended_extensometer << "\n"
         << "- **安全联锁限位**: 载荷上限 `" << QString::number(out.load_alarm_kn, 'f', 2)
         << " kN`｜行程上限 `±" << QString::number(out.stroke_alarm_mm, 'f', 2) << " mm`\n"
         << "- **无引伸计横梁柔度预测误差**: `"
         << QString::number(rec.predicted_compliance_error_pct, 'f', 1) << "%`\n\n"
         << "## 标准执行步骤\n\n";
      for (const auto& sv : out.steps) {
        const auto so = sv.toObject();
        ms << so.value("step").toInt() << ". **" << so.value("phase").toString()
           << "**：" << so.value("action").toString() << "（验收判据："
           << so.value("acceptance_criterion").toString() << "）\n";
      }
      ms << "\n## 控制器目标波形文件\n\n- `" << out.waveform_csv_path
         << "` (" << out.waveform_points << " 采样点)\n";
    }
  }

  // Write machine-readable JSON protocol
  {
    QFile jf(out.procedure_json_path);
    if (jf.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
      jf.write(QJsonDocument(out.to_json()).toJson(QJsonDocument::Indented));
    }
  }

  out.ok = true;
  return out;
}

QJsonObject ServoPidSimulationResult::to_json() const {
  return QJsonObject{
      {"ok", ok},
      {"error", error},
      {"waveform", waveform},
      {"machine_model_id", machine_model_id},
      {"frame_stiffness_kn_per_mm", frame_stiffness_kn_per_mm},
      {"specimen_stiffness_kn_per_mm", specimen_stiffness_kn_per_mm},
      {"used_kp", used_kp},
      {"used_ki", used_ki},
      {"used_kd", used_kd},
      {"recommended_kp", recommended_kp},
      {"recommended_ki", recommended_ki},
      {"recommended_kd", recommended_kd},
      {"rms_tracking_error_mm", rms_tracking_error_mm},
      {"max_tracking_error_mm", max_tracking_error_mm},
      {"overshoot_pct", overshoot_pct},
      {"phase_lag_deg", phase_lag_deg},
      {"valve_saturation_pct", valve_saturation_pct},
      {"peak_force_kn", peak_force_kn},
      {"stability_status", stability_status},
      {"recommendations", QJsonArray::fromStringList(recommendations)},
      {"output_csv_path", output_csv_path},
      {"tracking_curve", tracking_curve},
  };
}

ServoPidSimulationResult VirtualSpecimenService::simulate_servo_pid_tracking(
    const ServoPidSimulationRequest& req) {
  ServoPidSimulationResult out;
  out.waveform = req.waveform.trimmed().isEmpty() ? QStringLiteral("sine_lcf")
                                                  : req.waveform.trimmed().toLower();
  const VirtualSpecimenEstimate est = estimate(req.specimen_config);
  if (!est.ok) {
    out.error = est.error;
    return out;
  }
  const MachineRecommendationResult rec =
      recommend_testing_machine(req.specimen_config, req.frequency_hz);
  out.machine_model_id = rec.recommended_model_id;

  double k_frame = req.frame_stiffness_kn_per_mm;
  if (k_frame <= 0.0 && !rec.candidates.isEmpty()) {
    k_frame = rec.candidates.first()
                  .toObject()
                  .value("frame_stiffness_kn_per_mm")
                  .toDouble(220.0);
  }
  if (k_frame <= 0.0) k_frame = 220.0;
  const double k_spec = std::max(1.0, est.elastic_stiffness_kn_per_mm);
  const double k_eff = (k_frame * k_spec) / (k_frame + k_spec);
  out.frame_stiffness_kn_per_mm = k_frame;
  out.specimen_stiffness_kn_per_mm = k_spec;

  // Coupled IMC auto-tuned PID baseline scaled by plant stiffness & valve bandwidth
  const double bw_hz = std::clamp(req.valve_bandwidth_hz, 5.0, 150.0);
  const double omega_n = 2.0 * kPi * bw_hz;
  const double zeta = std::clamp(req.damping_ratio, 0.25, 1.5);
  const double stiff_ratio = std::clamp(k_eff / std::max(1.0, k_frame), 0.1, 1.0);
  out.recommended_kp =
      std::round((1.25 * bw_hz * (1.0 - 0.18 * stiff_ratio)) * 100.0) / 100.0;
  out.recommended_ki =
      std::round((0.35 * out.recommended_kp) * 100.0) / 100.0;
  out.recommended_kd =
      std::round((0.006 * out.recommended_kp / std::max(5.0, bw_hz)) * 10000.0) / 10000.0;

  out.used_kp = req.kp > 0.0 ? req.kp : out.recommended_kp;
  out.used_ki = req.ki >= 0.0 && req.kp > 0.0 ? req.ki : out.recommended_ki;
  out.used_kd = req.kd >= 0.0 && req.kp > 0.0 ? req.kd : out.recommended_kd;

  const double amp_mm =
      std::max(0.05, std::abs(req.specimen_config.target_displacement) * 1e3);
  const double freq_hz = std::clamp(req.frequency_hz, 0.05, 50.0);
  const double duration_s = std::clamp(req.duration_s, 0.2, 60.0);
  const double fs = std::clamp(req.sample_rate_hz, 50.0, 2000.0);
  const double dt = 1.0 / fs;
  const int n_steps = std::max(20, static_cast<int>(std::round(duration_s * fs)));
  const double vmax = std::max(1.0, req.max_velocity_mm_s);
  const double yield_disp_mm =
      std::max(0.05, est.yield_force_kn / std::max(1.0, k_spec));
  const double k_plastic = k_spec * 0.06;

  // Deterministic LCG sensor noise (reproducible for CI & demos)
  quint64 rng = 0x5EED1234ULL;
  auto next_noise = [&]() -> double {
    rng = rng * 6364136223846793005ULL + 1442695040888963407ULL;
    const double u =
        static_cast<double>((rng >> 33) & 0x7FFFFFFFULL) / 2147483647.0;
    return (2.0 * u - 1.0) * std::max(0.0, req.sensor_noise_mm);
  };

  auto command_at = [&](double t) -> double {
    if (out.waveform == QLatin1String("ramp")) {
      const double u = std::clamp(t / std::max(1e-6, duration_s), 0.0, 1.0);
      return amp_mm * u;
    }
    if (out.waveform == QLatin1String("triangle_lcf")) {
      const double phase = std::fmod(t * freq_hz, 1.0);
      if (phase < 0.25) return amp_mm * (4.0 * phase);
      if (phase < 0.75) return amp_mm * (2.0 - 4.0 * phase);
      return amp_mm * (4.0 * phase - 4.0);
    }
    return amp_mm * std::sin(2.0 * kPi * freq_hz * t);
  };

  // Closed-loop substepped servo valve + nonlinear yielding specimen reaction dynamics
  double x = 0.0;        // actual actuator displacement (mm)
  double v = 0.0;        // actual actuator velocity (mm/s)
  double integ = 0.0;
  double prev_err = 0.0;
  double prev_cmd_ff = 0.0;
  double sum_sq_err = 0.0;
  double max_err = 0.0;
  double max_actual = 0.0;
  double max_cmd = 0.0;
  double peak_force = 0.0;
  int sat_count = 0;

  double first_cmd_peak_t = -1.0;
  double first_act_peak_t = -1.0;
  double prev_cmd_val = -1e18;
  double prev_act_val = -1e18;
  bool cmd_rising = true;
  bool act_rising = true;

  struct SampleRow {
    double t;
    double cmd;
    double act;
    double force_kn;
    double err;
    double valve_pct;
  };
  QVector<SampleRow> rows;
  rows.reserve(n_steps + 1);

  const int substeps = 8;
  const double h = dt / static_cast<double>(substeps);
  const double valve_alpha = 1.0 - std::exp(-omega_n * zeta * h);

  for (int i = 0; i <= n_steps; ++i) {
    const double t = i * dt;
    const double cmd = command_at(t);
    const double cmd_vel_ff = (i == 0) ? 0.0 : (cmd - prev_cmd_ff) / dt;
    prev_cmd_ff = cmd;
    const double meas = x + next_noise();
    const double err = cmd - meas;
    integ = std::clamp(integ + err * dt, -amp_mm * 2.0, amp_mm * 2.0);
    const double deriv = (i == 0) ? 0.0 : (err - prev_err) / dt;
    prev_err = err;

    // Velocity command from PID controller + light command velocity feedforward (standard on SINOMACH/MTS rigs)
    const double u_raw =
        out.used_kp * err + out.used_ki * integ + out.used_kd * deriv +
        0.55 * cmd_vel_ff;
    const double u_sat = std::clamp(u_raw, -vmax, vmax);
    const bool is_sat = (std::abs(u_raw) > vmax * 0.995);
    if (is_sat) ++sat_count;
    const double valve_pct = 100.0 * std::abs(u_sat) / vmax;

    double force_kn = 0.0;
    for (int s = 0; s < substeps; ++s) {
      const double abs_x = std::abs(x);
      if (abs_x <= yield_disp_mm) {
        force_kn = k_eff * x;
      } else {
        const double sign = (x >= 0.0) ? 1.0 : -1.0;
        force_kn = sign * (k_eff * yield_disp_mm + k_plastic * (abs_x - yield_disp_mm));
      }
      const double load_disturb =
          (force_kn / std::max(10.0, rec.recommended_capacity_kn)) * (0.025 * vmax);
      const double v_target = std::clamp(u_sat - load_disturb, -vmax, vmax);
      v += (v_target - v) * valve_alpha;
      x += v * h;
    }

    const double true_err = cmd - x;
    sum_sq_err += true_err * true_err;
    max_err = std::max(max_err, std::abs(true_err));
    max_actual = std::max(max_actual, std::abs(x));
    max_cmd = std::max(max_cmd, std::abs(cmd));
    peak_force = std::max(peak_force, std::abs(force_kn));

    if (first_cmd_peak_t < 0.0 && i > 2) {
      if (cmd_rising && cmd < prev_cmd_val && prev_cmd_val > amp_mm * 0.5) {
        first_cmd_peak_t = (i - 1) * dt;
      }
      cmd_rising = (cmd >= prev_cmd_val);
    }
    if (first_act_peak_t < 0.0 && i > 2) {
      if (act_rising && x < prev_act_val && prev_act_val > amp_mm * 0.4) {
        first_act_peak_t = (i - 1) * dt;
      }
      act_rising = (x >= prev_act_val);
    }
    prev_cmd_val = cmd;
    prev_act_val = x;

    rows.append({t, cmd, x, force_kn, true_err, valve_pct});
  }

  out.rms_tracking_error_mm =
      std::sqrt(sum_sq_err / static_cast<double>(std::max<qsizetype>(1, rows.size())));
  out.max_tracking_error_mm = max_err;
  out.overshoot_pct =
      max_cmd > 1e-6 ? std::max(0.0, (max_actual - max_cmd) / max_cmd * 100.0)
                     : 0.0;
  out.valve_saturation_pct =
      100.0 * static_cast<double>(sat_count) /
      static_cast<double>(std::max<qsizetype>(1, rows.size()));
  out.peak_force_kn = peak_force;
  if (out.waveform != QLatin1String("ramp") && first_cmd_peak_t >= 0.0 &&
      first_act_peak_t >= first_cmd_peak_t) {
    out.phase_lag_deg =
        std::min(180.0, (first_act_peak_t - first_cmd_peak_t) * freq_hz * 360.0);
  }

  // Stability classification & actionable controller tuning recommendations
  if (out.valve_saturation_pct >= 15.0) {
    out.stability_status = QStringLiteral("saturated");
    out.recommendations
        << QString("伺服阀流量饱和占比达 %1%，建议降低目标频率至 ≤ %2 Hz 或升级更大通径伺服阀。")
               .arg(out.valve_saturation_pct, 0, 'f', 1)
               .arg(std::max(0.1, freq_hz * 0.6), 0, 'f', 2);
  } else if (out.overshoot_pct > 15.0) {
    out.stability_status = QStringLiteral("oscillatory");
    out.recommendations
        << QString("超调量 %1% 偏高，存在屈服瞬间失稳风险，建议将 Kp 降至 %2 并启用增益调度。")
               .arg(out.overshoot_pct, 0, 'f', 1)
               .arg(out.recommended_kp, 0, 'f', 1);
  } else if (out.overshoot_pct > 5.0 || out.phase_lag_deg > 12.0) {
    out.stability_status = QStringLiteral("underdamped");
    out.recommendations
        << QString("相位滞后 %1° / 超调 %2%，建议开启速度前馈或调整 PID 至 (%3 / %4 / %5)。")
               .arg(out.phase_lag_deg, 0, 'f', 1)
               .arg(out.overshoot_pct, 0, 'f', 1)
               .arg(out.recommended_kp, 0, 'f', 1)
               .arg(out.recommended_ki, 0, 'f', 1)
               .arg(out.recommended_kd, 0, 'f', 3);
  } else {
    out.stability_status = QStringLiteral("stable");
    out.recommendations
        << QString("闭环跟踪优异：RMS 误差仅 %1 mm，无阀芯饱和，可直接下发中机试验控制器执行。")
               .arg(out.rms_tracking_error_mm, 0, 'f', 4);
  }

  // Downsample tracking_curve to <= 120 points for fast JSON/UI rendering
  const int stride = std::max(1, static_cast<int>(rows.size()) / 120);
  for (int i = 0; i < rows.size(); i += stride) {
    const auto& r = rows[i];
    out.tracking_curve.append(QJsonObject{
        {"time_s", std::round(r.t * 10000.0) / 10000.0},
        {"cmd_mm", std::round(r.cmd * 10000.0) / 10000.0},
        {"actual_mm", std::round(r.act * 10000.0) / 10000.0},
        {"force_kn", std::round(r.force_kn * 1000.0) / 1000.0},
        {"error_mm", std::round(r.err * 10000.0) / 10000.0},
        {"valve_pct", std::round(r.valve_pct * 10.0) / 10.0},
    });
  }

  // Export CSV if requested
  if (!req.output_csv_path.trimmed().isEmpty()) {
    QDir().mkpath(QFileInfo(req.output_csv_path).absolutePath());
    QFile f(req.output_csv_path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
      QTextStream ts(&f);
      ts << "time_s,cmd_mm,actual_mm,force_kn,error_mm,valve_pct\n";
      for (const auto& r : rows) {
        ts << QString::number(r.t, 'f', 5) << ","
           << QString::number(r.cmd, 'f', 5) << ","
           << QString::number(r.act, 'f', 5) << ","
           << QString::number(r.force_kn, 'f', 4) << ","
           << QString::number(r.err, 'f', 5) << ","
           << QString::number(r.valve_pct, 'f', 2) << "\n";
      }
      out.output_csv_path = req.output_csv_path;
    }
  }

  out.ok = true;
  return out;
}

}  // namespace gmp
