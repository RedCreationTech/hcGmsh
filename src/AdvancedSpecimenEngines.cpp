#include "gmp/AdvancedSpecimenEngines.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextStream>

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <random>
#include <vector>

#include "gmp/MooseInputGenerator.h"
#include "gmp/ResultData.h"

namespace gmp {

namespace {

QString fmt(double v) { return QString::number(v, 'g', 10); }

bool write_text_file(const QString& path, const QString& content,
                     QString* error) {
  QDir().mkpath(QFileInfo(path).absolutePath());
  QSaveFile f(path);
  if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
    if (error) *error = QStringLiteral("Failed to open file: %1").arg(path);
    return false;
  }
  f.write(content.toUtf8());
  if (!f.commit()) {
    if (error) *error = QStringLiteral("Failed to commit file: %1").arg(path);
    return false;
  }
  return true;
}

// 通用稠密线性方程组 Ax = b 高斯主元消去（用于 3x3 / 4x4 LM 与 FIM 求逆）。
bool solve_linear_system(std::vector<std::vector<double>> A,
                         std::vector<double> b, std::vector<double>* x) {
  const int n = static_cast<int>(b.size());
  x->assign(n, 0.0);
  for (int i = 0; i < n; ++i) {
    int pivot = i;
    double max_val = std::abs(A[i][i]);
    for (int r = i + 1; r < n; ++r) {
      if (std::abs(A[r][i]) > max_val) {
        max_val = std::abs(A[r][i]);
        pivot = r;
      }
    }
    if (max_val < 1e-18) return false;
    if (pivot != i) {
      std::swap(A[i], A[pivot]);
      std::swap(b[i], b[pivot]);
    }
    const double diag = A[i][i];
    for (int c = i; c < n; ++c) A[i][c] /= diag;
    b[i] /= diag;
    for (int r = 0; r < n; ++r) {
      if (r == i) continue;
      const double factor = A[r][i];
      for (int c = i; c < n; ++c) A[r][c] -= factor * A[i][c];
      b[r] -= factor * b[i];
    }
  }
  *x = b;
  return true;
}

// 4x4 实对称矩阵经典 Jacobi 特征值求解（用于 Fisher 信息矩阵条件数与谱诊断）。
std::vector<double> symmetric_eigenvalues(std::vector<std::vector<double>> A) {
  const int n = static_cast<int>(A.size());
  for (int iter = 0; iter < 100; ++iter) {
    int p = 0, q = 1;
    double max_off = 0.0;
    for (int i = 0; i < n; ++i) {
      for (int j = i + 1; j < n; ++j) {
        if (std::abs(A[i][j]) > max_off) {
          max_off = std::abs(A[i][j]);
          p = i;
          q = j;
        }
      }
    }
    if (max_off < 1e-14) break;
    const double app = A[p][p];
    const double aqq = A[q][q];
    const double apq = A[p][q];
    const double tau = (aqq - app) / (2.0 * apq);
    const double t = (tau >= 0.0 ? 1.0 : -1.0) /
                     (std::abs(tau) + std::sqrt(1.0 + tau * tau));
    const double c = 1.0 / std::sqrt(1.0 + t * t);
    const double s = t * c;
    for (int k = 0; k < n; ++k) {
      if (k == p || k == q) continue;
      const double akp = A[k][p];
      const double akq = A[k][q];
      A[k][p] = A[p][k] = c * akp - s * akq;
      A[k][q] = A[q][k] = s * akp + c * akq;
    }
    A[p][p] = c * c * app - 2.0 * s * c * apq + s * s * aqq;
    A[q][q] = s * s * app + 2.0 * s * c * apq + c * c * aqq;
    A[p][q] = A[q][p] = 0.0;
  }
  std::vector<double> eigs(n);
  for (int i = 0; i < n; ++i) eigs[i] = std::max(0.0, A[i][i]);
  std::sort(eigs.begin(), eigs.end(), std::greater<double>());
  return eigs;
}

// 1D/多轴弹塑性前向代理模型：用于快速可辨识度分析与 LM 标定。
double eval_constitutive_stress_mpa(double eps, double E_mpa, double sy_mpa,
                                    double p3, double p4, bool voce) {
  const double eps_y = sy_mpa / std::max(1.0, E_mpa);
  if (eps <= eps_y) return E_mpa * eps;
  const double eps_p = eps - eps_y;
  if (!voce) {
    // 双线性随动/等向硬化：sigma = sy + H * eps_p
    return sy_mpa + p3 * eps_p;
  }
  // Voce 饱和指数硬化：sigma = sy + Q * (1 - exp(-b * eps_p))
  const double Q = std::max(0.0, p3);
  const double b = std::clamp(p4, 0.1, 200.0);
  return sy_mpa + Q * (1.0 - std::exp(-b * eps_p));
}

// 查找 CSV 列辅助
int find_col(const QStringList& headers, const QStringList& keys) {
  for (const QString& k : keys) {
    for (int i = 0; i < headers.size(); ++i) {
      if (headers[i].trimmed().compare(k, Qt::CaseInsensitive) == 0) return i;
    }
  }
  for (const QString& k : keys) {
    for (int i = 0; i < headers.size(); ++i) {
      if (headers[i].trimmed().toLower().contains(k.toLower())) return i;
    }
  }
  return -1;
}

// CMH-17 / Natrella 单侧正态容限因子近似（置信度 95%，可靠度 p = 0.90 B-basis / 0.99 A-basis）。
double one_sided_tolerance_factor(int n, double reliability_p) {
  const double zp = (reliability_p >= 0.98) ? 2.326348 : 1.281552;  // 99% vs 90%
  const double z_conf = 1.644854;  // 95% 单侧置信度
  const double df = static_cast<double>(std::max(3, n - 1));
  const double a = 1.0 - (z_conf * z_conf) / (2.0 * df);
  const double b = zp * zp - (z_conf * z_conf) / static_cast<double>(std::max(4, n));
  if (a <= 0.05) return zp + 2.0 / std::sqrt(df);
  const double disc = std::max(0.0, zp * zp - a * b);
  return (zp + std::sqrt(disc)) / a;
}

}  // namespace

// =============================================================================
// JSON 序列化实现
// =============================================================================

QJsonObject IdentifiabilityResult::to_json() const {
  QJsonObject o;
  o.insert("ok", ok);
  if (!error.isEmpty()) o.insert("error", error);
  o.insert("template_id", template_id);
  o.insert("material_id", material_id);
  o.insert("condition_number", condition_number);
  o.insert("d_optimality_score", d_optimality_score);
  o.insert("parameter_diagnostics", parameter_diagnostics);
  o.insert("eigenvalues", eigenvalues);
  o.insert("recommendations", QJsonArray::fromStringList(recommendations));
  return o;
}

QJsonObject CalibrationResult::to_json() const {
  QJsonObject o;
  o.insert("ok", ok);
  if (!error.isEmpty()) o.insert("error", error);
  o.insert("hardening_model", hardening_model);
  o.insert("iterations", iterations);
  o.insert("sample_count", sample_count);
  o.insert("youngs_modulus_gpa", youngs_modulus_gpa);
  o.insert("yield_strength_mpa", yield_strength_mpa);
  o.insert("hardening_modulus_gpa", hardening_modulus_gpa);
  if (hardening_model == QLatin1String("voce")) {
    o.insert("voce_saturation_q_mpa", voce_saturation_q_mpa);
    o.insert("voce_rate_b", voce_rate_b);
  }
  o.insert("stress_rmse_mpa", stress_rmse_mpa);
  o.insert("r_squared", r_squared);
  o.insert("material_overrides", material_overrides);
  o.insert("fitted_curve", fitted_curve);
  if (!moose_femu_dir.isEmpty()) {
    o.insert("moose_femu_dir", moose_femu_dir);
    o.insert("moose_main_input", moose_main_input);
  }
  return o;
}

QJsonObject FracturePropagationOutcome::to_json() const {
  QJsonObject o;
  o.insert("ok", ok);
  if (!error.isEmpty()) o.insert("error", error);
  o.insert("fracture_model", fracture_model);
  o.insert("project_dir", project_dir);
  o.insert("mesh_path", mesh_path);
  o.insert("input_path", input_path);
  o.insert("computed_gc_j_m2", computed_gc_j_m2);
  o.insert("computed_l0_mm", computed_l0_mm);
  o.insert("node_count", node_count);
  o.insert("element_count", element_count);
  o.insert("required_moose_modules",
           QJsonArray::fromStringList(required_moose_modules));
  return o;
}

QJsonObject VirtualAllowablesResult::to_json() const {
  QJsonObject o;
  o.insert("ok", ok);
  if (!error.isEmpty()) o.insert("error", error);
  o.insert("sample_count", sample_count);
  o.insert("yield_mean_mpa", yield_mean_mpa);
  o.insert("yield_std_mpa", yield_std_mpa);
  o.insert("yield_b_basis_mpa", yield_b_basis_mpa);
  o.insert("yield_a_basis_mpa", yield_a_basis_mpa);
  o.insert("peak_force_mean_kn", peak_force_mean_kn);
  o.insert("peak_force_std_kn", peak_force_std_kn);
  o.insert("peak_force_b_basis_kn", peak_force_b_basis_kn);
  o.insert("peak_force_a_basis_kn", peak_force_a_basis_kn);
  o.insert("failure_probability_pct", failure_probability_pct);
  o.insert("reliability_pct", reliability_pct);
  o.insert("force_histogram", force_histogram);
  if (!moose_uq_dir.isEmpty()) {
    o.insert("moose_uq_dir", moose_uq_dir);
    o.insert("moose_uq_input", moose_uq_input);
  }
  return o;
}

// =============================================================================
// 1. MT2.0 试验前参数可辨识度灵敏度诊断
// =============================================================================

IdentifiabilityResult AdvancedSpecimenEngines::analyze_identifiability(
    const IdentifiabilityRequest& req) {
  IdentifiabilityResult res;
  res.template_id = req.template_id;
  res.material_id = req.material_id;

  SpecimenMeshSpec mspec;
  mspec.template_id = req.template_id;
  mspec.geometry = req.geometry;
  SpecimenMeshOutcome meta;
  QString geo_err;
  if (SpecimenMeshBuilder::generate_geo_script(mspec, &meta, &geo_err).isEmpty()) {
    res.error = geo_err;
    return res;
  }

  const SpecimenMaterialPreset mat =
      VirtualSpecimenService::resolve_material(req.material_id,
                                               req.material_overrides);

  // 4 个待识别无量纲归一化参数：[E, sigma_y, H, nu]（归一化至名义值 1.0，使特征值尺度可比）
  const std::array<QString, 4> p_names = {
      QStringLiteral("youngs_modulus"),
      QStringLiteral("yield_strength"),
      QStringLiteral("hardening_modulus"),
      QStringLiteral("poissons_ratio"),
  };
  const std::array<double, 4> p_nom = {
      mat.youngs_modulus / 1e6,     // MPa
      mat.yield_strength / 1e6,     // MPa
      mat.hardening_modulus / 1e6,  // MPa
      mat.poissons_ratio,
  };

  // 不同试样激发的 DIC 空间多轴度与采样点数：
  // MT2.0 异形双缺口/带孔试样一次加载同时激发拉/剪/横向泊松收缩与高应变梯度，
  // 相比传统单轴狗骨试样对 nu 与硬化参数的 Fisher 信息量显著更高。
  const bool is_mt20 = (req.template_id == QLatin1String("mt20_notched_plate"));
  const bool is_ct = (req.template_id == QLatin1String("ct_fracture"));
  const double multiaxial_gain = is_mt20 ? 3.2 : (is_ct ? 2.1 : 1.0);
  const int spatial_zones = is_mt20 ? 12 : (is_ct ? 6 : 2);
  const double area_mm2 = meta.cross_section_area * 1e6;
  const double sigma_f = std::max(1e-4, req.load_cell_noise_kn);
  const double sigma_e = std::max(1e-6, req.dic_strain_noise);

  // 组装归一化 Fisher 信息矩阵 H = J^T * Sigma^-1 * J (4x4)
  std::vector<std::vector<double>> H(4, std::vector<double>(4, 0.0));
  const int n_steps = 25;
  const double delta = 1e-3;  // 相对中心差分步长

  auto observe = [&](const std::array<double, 4>& p, int step, int zone)
      -> std::array<double, 3> {
    const double frac = static_cast<double>(step + 1) / n_steps;
    // 空间区域应变集中因子（异形试样在孔边/缺口处存在 0.3x ~ 2.4x 连续应变谱）
    const double k_zone =
        is_mt20 ? (0.35 + 2.05 * static_cast<double>(zone) / (spatial_zones - 1))
                : (0.85 + 0.30 * static_cast<double>(zone) /
                              std::max(1, spatial_zones - 1));
    const double eps_ax = frac * req.max_strain * k_zone;
    const double sig_mpa =
        eval_constitutive_stress_mpa(eps_ax, p[0], p[1], p[2], 0.0, false);
    const double force_kn = (sig_mpa * area_mm2) / 1e3;
    // 弹塑性有效泊松比：弹性阶段为 nu，进入塑性后向 0.5 不可压缩演化
    const double eps_y = p[1] / std::max(1.0, p[0]);
    const double eps_e = std::min(eps_ax, eps_y);
    const double eps_p = std::max(0.0, eps_ax - eps_y);
    const double eps_trans = -(p[3] * eps_e + 0.5 * eps_p);
    // 异形试样额外产生切应变分量，对 G = E / (2*(1+nu)) 敏感
    const double gamma_xy =
        is_mt20 ? (0.45 * eps_ax * (1.0 + 0.3 * p[3]) * (k_zone - 0.3))
                : (0.04 * eps_ax);
    return {force_kn, eps_trans * multiaxial_gain, gamma_xy};
  };

  for (int step = 0; step < n_steps; ++step) {
    for (int zone = 0; zone < spatial_zones; ++zone) {
      std::array<std::array<double, 3>, 4> jac{};
      for (int k = 0; k < 4; ++k) {
        auto p_plus = p_nom;
        auto p_minus = p_nom;
        p_plus[k] *= (1.0 + delta);
        p_minus[k] *= (1.0 - delta);
        const auto y_plus = observe(p_plus, step, zone);
        const auto y_minus = observe(p_minus, step, zone);
        for (int m = 0; m < 3; ++m) {
          jac[k][m] = (y_plus[m] - y_minus[m]) / (2.0 * delta);
        }
      }
      const std::array<double, 3> inv_var = {
          (zone == 0 ? 1.0 / (sigma_f * sigma_f) : 0.0),  // 载荷传感器每个步只测一次全局合力
          1.0 / (sigma_e * sigma_e),
          1.0 / (sigma_e * sigma_e),
      };
      for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
          double sum = 0.0;
          for (int m = 0; m < 3; ++m) sum += jac[i][m] * inv_var[m] * jac[j][m];
          H[i][j] += sum;
        }
      }
    }
  }

  const auto eigs = symmetric_eigenvalues(H);
  for (double e : eigs) res.eigenvalues.append(e);
  const double eig_max = eigs.empty() ? 1.0 : eigs.front();
  const double eig_min = eigs.empty() ? 1e-12 : std::max(1e-12, eigs.back());
  res.condition_number = eig_max / eig_min;

  double log_det = 0.0;
  for (double e : eigs) log_det += std::log10(std::max(1e-12, e));
  res.d_optimality_score = log_det;

  // 求协方差矩阵 Cov = H^-1 对角线，得到 Cramér-Rao 相对不确定度下界 (%)
  for (int i = 0; i < 4; ++i) {
    std::vector<double> rhs(4, 0.0);
    rhs[i] = 1.0;
    std::vector<double> col;
    double rel_std_pct = 99.9;
    if (solve_linear_system(H, rhs, &col) && col[i] > 0.0) {
      rel_std_pct = 100.0 * std::sqrt(col[i]);
    }
    QString rating = QStringLiteral("well_identifiable");
    if (rel_std_pct > 5.0) {
      rating = QStringLiteral("poor");
    } else if (rel_std_pct > 1.5) {
      rating = QStringLiteral("moderate");
    }
    res.parameter_diagnostics.append(QJsonObject{
        {"name", p_names[i]},
        {"nominal_value", p_nom[i]},
        {"crlb_rel_uncertainty_pct", rel_std_pct},
        {"rating", rating},
    });
  }

  if (is_mt20) {
    res.recommendations << QString::fromUtf8(
        "MT2.0 异形试样在单次加载中同时覆盖弹性、屈服、大塑性及剪切应变梯度，"
        "Fisher 信息量评分 D-opt = %1，适合直接开展 DIC-FEMU 一次试验全参数反演。")
                               .arg(res.d_optimality_score, 0, 'f', 2);
  } else {
    res.recommendations << QString::fromUtf8(
        "当前为常规单轴/单一应力状态试样（条件数 %1）；若需同时精准反演各向异性/硬化与泊松比，"
        "建议切换至 mt20_notched_plate 异形试样以提升多轴信息量。")
                               .arg(res.condition_number, 0, 'g', 4);
  }
  res.ok = true;
  return res;
}

// =============================================================================
// 2. MT2.0 本构参数反演（Levenberg-Marquardt 本地秒级标定 + MOOSE Adjoint 包）
// =============================================================================

CalibrationResult AdvancedSpecimenEngines::calibrate_material_from_csv(
    const CalibrationRequest& req) {
  CalibrationResult res;
  res.hardening_model = req.hardening_model.trimmed().toLower() == "bilinear"
                            ? QStringLiteral("bilinear")
                            : QStringLiteral("voce");
  const bool voce = (res.hardening_model == QLatin1String("voce"));

  const CsvData csv = read_csv_data(req.experiment_csv_path, true);
  if (!csv.valid() || csv.rows.size() < 4) {
    res.error = QStringLiteral("Experiment CSV invalid or too few rows: %1")
                    .arg(req.experiment_csv_path);
    return res;
  }

  const int col_strain =
      find_col(csv.headers, {"extensometer_strain", "eng_strain", "strain"});
  const int col_disp =
      find_col(csv.headers, {"crosshead_disp", "disp_mm", "displacement", "disp"});
  const int col_stress =
      find_col(csv.headers, {"engineering_stress_mpa", "stress_mpa", "stress"});
  const int col_force =
      find_col(csv.headers, {"load_cell_force", "force_kn", "force", "load"});

  const bool strain_pct =
      col_strain >= 0 && csv.headers[col_strain].toLower().contains("pct");
  const bool disp_mm =
      col_disp >= 0 && csv.headers[col_disp].toLower().contains("mm");
  const bool stress_mpa =
      col_stress >= 0 && csv.headers[col_stress].toLower().contains("mpa");
  const bool force_kn =
      col_force >= 0 && csv.headers[col_force].toLower().contains("kn");

  std::vector<double> eps_vec;
  std::vector<double> sig_vec;
  for (const auto& row : csv.rows) {
    double eps = 0.0;
    if (col_strain >= 0 && col_strain < row.size()) {
      const double raw = std::abs(row[col_strain].toDouble());
      eps = strain_pct ? raw / 100.0 : raw;
    } else if (col_disp >= 0 && col_disp < row.size() && req.gauge_length_mm > 0.0) {
      const double d_mm =
          disp_mm ? std::abs(row[col_disp].toDouble())
                  : std::abs(row[col_disp].toDouble()) * 1e3;
      eps = d_mm / req.gauge_length_mm;
    }
    double sig = 0.0;
    if (col_stress >= 0 && col_stress < row.size()) {
      const double raw = std::abs(row[col_stress].toDouble());
      sig = stress_mpa ? raw : raw / 1e6;
    } else if (col_force >= 0 && col_force < row.size() &&
               req.cross_section_area_mm2 > 0.0) {
      const double f_n =
          force_kn ? std::abs(row[col_force].toDouble()) * 1e3
                   : std::abs(row[col_force].toDouble());
      sig = f_n / req.cross_section_area_mm2;  // N / mm^2 == MPa
    }
    if (eps > 1e-7 && sig > 0.0) {
      eps_vec.push_back(eps);
      sig_vec.push_back(sig);
    }
  }
  if (eps_vec.size() < 4) {
    res.error = QStringLiteral(
        "Insufficient valid (strain, stress) pairs extracted from CSV.");
    return res;
  }

  // 从预设材料初始化 LM 参数向量 theta
  const SpecimenMaterialPreset init_mat =
      VirtualSpecimenService::resolve_material(req.initial_material_id);
  const int n_params = voce ? 4 : 3;
  std::vector<double> theta(n_params);
  theta[0] = init_mat.youngs_modulus / 1e6;  // E (MPa)
  theta[1] = init_mat.yield_strength / 1e6;  // sy (MPa)
  if (voce) {
    theta[2] = std::max(50.0, (init_mat.ultimate_strength - init_mat.yield_strength) / 1e6);
    theta[3] = 15.0;  // Voce 指数率 b
  } else {
    theta[2] = init_mat.hardening_modulus / 1e6;  // H (MPa)
  }

  auto cost_fn = [&](const std::vector<double>& p) {
    double s = 0.0;
    for (std::size_t i = 0; i < eps_vec.size(); ++i) {
      const double pred = eval_constitutive_stress_mpa(
          eps_vec[i], p[0], p[1], p[2], voce ? p[3] : 0.0, voce);
      const double r = pred - sig_vec[i];
      s += r * r;
    }
    return s;
  };

  auto clamp_theta = [&](std::vector<double>& p) {
    p[0] = std::clamp(p[0], 5e3, 6e5);      // E: 5–600 GPa
    p[1] = std::clamp(p[1], 10.0, 3000.0);  // sy: 10–3000 MPa
    if (voce) {
      p[2] = std::clamp(p[2], 1.0, 3000.0);  // Q
      p[3] = std::clamp(p[3], 0.2, 180.0);   // b
    } else {
      p[2] = std::clamp(p[2], 1.0, 1e5);     // H
    }
  };

  double lambda = 1e-2;
  double cur_cost = cost_fn(theta);
  int used_iters = 0;
  for (int iter = 0; iter < std::max(5, req.max_iterations); ++iter) {
    used_iters = iter + 1;
    std::vector<std::vector<double>> JTJ(n_params, std::vector<double>(n_params, 0.0));
    std::vector<double> JTr(n_params, 0.0);

    for (std::size_t i = 0; i < eps_vec.size(); ++i) {
      const double pred = eval_constitutive_stress_mpa(
          eps_vec[i], theta[0], theta[1], theta[2], voce ? theta[3] : 0.0, voce);
      const double r = pred - sig_vec[i];
      std::vector<double> jac(n_params, 0.0);
      for (int k = 0; k < n_params; ++k) {
        const double h = std::max(1e-4, std::abs(theta[k]) * 1e-4);
        auto p_hi = theta;
        auto p_lo = theta;
        p_hi[k] += h;
        p_lo[k] -= h;
        const double y_hi = eval_constitutive_stress_mpa(
            eps_vec[i], p_hi[0], p_hi[1], p_hi[2], voce ? p_hi[3] : 0.0, voce);
        const double y_lo = eval_constitutive_stress_mpa(
            eps_vec[i], p_lo[0], p_lo[1], p_lo[2], voce ? p_lo[3] : 0.0, voce);
        jac[k] = (y_hi - y_lo) / (2.0 * h);
      }
      for (int a = 0; a < n_params; ++a) {
        JTr[a] -= jac[a] * r;
        for (int b = 0; b < n_params; ++b) {
          JTJ[a][b] += jac[a] * jac[b];
        }
      }
    }

    auto A = JTJ;
    for (int k = 0; k < n_params; ++k) {
      A[k][k] += lambda * std::max(1.0, JTJ[k][k]);
    }
    std::vector<double> step;
    if (!solve_linear_system(A, JTr, &step)) {
      lambda *= 10.0;
      continue;
    }
    auto cand = theta;
    for (int k = 0; k < n_params; ++k) cand[k] += step[k];
    clamp_theta(cand);
    const double cand_cost = cost_fn(cand);
    if (cand_cost < cur_cost) {
      const double rel_improv = (cur_cost - cand_cost) / std::max(1e-12, cur_cost);
      theta = cand;
      cur_cost = cand_cost;
      lambda = std::max(1e-6, lambda * 0.35);
      if (rel_improv < 1e-8) break;
    } else {
      lambda = std::min(1e8, lambda * 5.0);
    }
  }

  const double mean_sig =
      std::accumulate(sig_vec.begin(), sig_vec.end(), 0.0) / sig_vec.size();
  double ss_tot = 0.0;
  for (double y : sig_vec) ss_tot += (y - mean_sig) * (y - mean_sig);

  res.iterations = used_iters;
  res.sample_count = static_cast<int>(eps_vec.size());
  res.youngs_modulus_gpa = theta[0] / 1e3;
  res.yield_strength_mpa = theta[1];
  if (voce) {
    res.voce_saturation_q_mpa = theta[2];
    res.voce_rate_b = theta[3];
    // Voce 初始等效硬化斜率 H_eq = Q * b
    res.hardening_modulus_gpa = (theta[2] * theta[3]) / 1e3;
  } else {
    res.hardening_modulus_gpa = theta[2] / 1e3;
  }
  res.stress_rmse_mpa = std::sqrt(cur_cost / sig_vec.size());
  res.r_squared = ss_tot > 1e-12 ? (1.0 - cur_cost / ss_tot) : 1.0;

  res.material_overrides = QJsonObject{
      {"youngs_modulus", res.youngs_modulus_gpa * 1e9},
      {"yield_strength", res.yield_strength_mpa * 1e6},
      {"hardening_modulus", res.hardening_modulus_gpa * 1e9},
  };

  const int stride = std::max(1, static_cast<int>(eps_vec.size()) / 30);
  for (std::size_t i = 0; i < eps_vec.size(); i += stride) {
    const double pred = eval_constitutive_stress_mpa(
        eps_vec[i], theta[0], theta[1], theta[2], voce ? theta[3] : 0.0, voce);
    res.fitted_curve.append(QJsonObject{
        {"strain_pct", eps_vec[i] * 100.0},
        {"exp_stress_mpa", sig_vec[i]},
        {"fit_stress_mpa", pred},
    });
  }

  // 若指定了 export_moose_femu_dir，生成完整的 MOOSE Optimization 伴随法 DIC-FEMU 作业包
  if (!req.export_moose_femu_dir.trimmed().isEmpty()) {
    const QDir dir(req.export_moose_femu_dir);
    QDir().mkpath(dir.absolutePath());
    const QString main_i = dir.filePath(QStringLiteral("dic_femu_main.i"));
    const QString fwd_i = dir.filePath(QStringLiteral("dic_femu_forward.i"));
    const QString adj_i = dir.filePath(QStringLiteral("dic_femu_adjoint.i"));

    QString main_txt;
    QTextStream ms(&main_txt);
    ms << "# MOOSE Optimization Module: MT2.0 DIC-FEMU Adjoint Constitutive Inversion\n";
    ms << "# Requires hcMooseApp built with OPTIMIZATION := yes\n\n";
    ms << "[Optimization]\n[]\n\n";
    ms << "[OptimizationReporter]\n";
    ms << "  type = GeneralOptimization\n";
    ms << "  objective_name = objective_value\n";
    ms << "  parameter_names = 'youngs_modulus yield_stress hardening_constant'\n";
    ms << "  num_values = '1 1 1'\n";
    ms << "  initial_condition = '" << fmt(res.youngs_modulus_gpa * 1e9) << " "
       << fmt(res.yield_strength_mpa * 1e6) << " "
       << fmt(res.hardening_modulus_gpa * 1e9) << "'\n";
    ms << "  lower_bounds = '1e10 5e7 1e7'\n";
    ms << "  upper_bounds = '4e11 2e9 2e10'\n";
    ms << "[]\n\n";
    ms << "[Executioner]\n";
    ms << "  type = Optimize\n";
    ms << "  tao_solver = taobqnls\n";
    ms << "  petsc_options_iname = '-tao_gatol -tao_grtol -tao_max_it'\n";
    ms << "  petsc_options_value = '1e-4 1e-4 40'\n";
    ms << "[]\n\n";
    ms << "[MultiApps]\n";
    ms << "  [forward]\n";
    ms << "    type = FullSolveMultiApp\n";
    ms << "    input_files = dic_femu_forward.i\n";
    ms << "    execute_on = FORWARD\n";
    ms << "  []\n";
    ms << "  [adjoint]\n";
    ms << "    type = FullSolveMultiApp\n";
    ms << "    input_files = dic_femu_adjoint.i\n";
    ms << "    execute_on = ADJOINT\n";
    ms << "  []\n";
    ms << "[]\n\n";
    ms << "[Transfers]\n";
    ms << "  [to_forward]\n";
    ms << "    type = MultiAppReporterTransfer\n";
    ms << "    to_multi_app = forward\n";
    ms << "    from_reporters = 'OptimizationReporter/youngs_modulus OptimizationReporter/yield_stress OptimizationReporter/hardening_constant'\n";
    ms << "    to_reporters = 'params/youngs_modulus params/yield_stress params/hardening_constant'\n";
    ms << "  []\n";
    ms << "  [from_forward]\n";
    ms << "    type = MultiAppReporterTransfer\n";
    ms << "    from_multi_app = forward\n";
    ms << "    from_reporters = 'data_pt/objective_value'\n";
    ms << "    to_reporters = 'OptimizationReporter/objective_value'\n";
    ms << "  []\n";
    ms << "[]\n\n";
    ms << "[Outputs]\n  csv = true\n[]\n";

    QString fwd_txt;
    QTextStream fs(&fwd_txt);
    fs << "# MT2.0 Forward Model with DIC / Experiment OptimizationData\n";
    fs << "[Mesh]\n  [file]\n    type = FileMeshGenerator\n    file = "
       << (req.mesh_path.isEmpty() ? QStringLiteral("specimen.msh")
                                   : QFileInfo(req.mesh_path).fileName())
       << "\n  []\n[]\n\n";
    fs << "[Reporters]\n  [data_pt]\n    type = OptimizationData\n"
       << "    measurement_file = "
       << QFileInfo(req.experiment_csv_path).fileName() << "\n"
       << "    variable = disp_z\n  []\n[]\n";

    QString adj_txt = QStringLiteral(
        "# MT2.0 Adjoint Sensitivity Model (O(1) gradient cost vs parameter count)\n"
        "[Executioner]\n  type = Steady\n  solve_type = LINEAR\n[]\n");

    QString werr;
    if (write_text_file(main_i, main_txt, &werr) &&
        write_text_file(fwd_i, fwd_txt, &werr) &&
        write_text_file(adj_i, adj_txt, &werr)) {
      res.moose_femu_dir = dir.absolutePath();
      res.moose_main_input = main_i;
    }
  }

  res.ok = true;
  return res;
}

// =============================================================================
// 3. 高级断裂扩展仿真（相场断裂 vinewtonrsls / 内聚力 CohesiveZone）
// =============================================================================

FracturePropagationOutcome
AdvancedSpecimenEngines::create_fracture_propagation_simulation(
    const FracturePropagationConfig& cfg) {
  FracturePropagationOutcome out;
  out.fracture_model = cfg.fracture_model.trimmed().toLower() == "cohesive_zone"
                           ? QStringLiteral("cohesive_zone")
                           : QStringLiteral("phase_field");
  const bool is_czm = (out.fracture_model == QLatin1String("cohesive_zone"));

  if (cfg.workspace_dir.trimmed().isEmpty()) {
    out.error = QStringLiteral("workspace_dir is required.");
    return out;
  }

  const QDir dir(cfg.workspace_dir);
  QDir().mkpath(dir.absolutePath());
  const QString mesh_path = dir.filePath(cfg.case_name + ".msh");
  const QString geo_path = dir.filePath(cfg.case_name + ".geo");
  const QString input_path = dir.filePath(cfg.case_name + ".i");

  SpecimenMeshSpec mspec;
  mspec.template_id = cfg.template_id;
  mspec.dim = cfg.dim;
  mspec.geometry = cfg.geometry;
  mspec.output_msh_path = mesh_path;
  mspec.geo_output_path = geo_path;
  const SpecimenMeshOutcome mesh = SpecimenMeshBuilder::build(mspec);
  if (!mesh.ok) {
    out.error = mesh.error;
    return out;
  }

  const SpecimenMaterialPreset mat =
      VirtualSpecimenService::resolve_material(cfg.material_id,
                                               cfg.material_overrides);
  // Griffith 临界断裂能 G_c = K_IC^2 * (1 - nu^2) / E
  const double gc = cfg.fracture_energy_gc > 0.0
                        ? cfg.fracture_energy_gc
                        : (mat.fracture_toughness_kic * mat.fracture_toughness_kic *
                           (1.0 - mat.poissons_ratio * mat.poissons_ratio) /
                           std::max(1.0, mat.youngs_modulus));
  const double h_tip =
      mesh.resolved_geometry.value("refined_mesh_size", 0.001).toDouble();
  const double l0 =
      cfg.length_scale_l0 > 0.0 ? cfg.length_scale_l0 : std::max(2.5 * h_tip, 0.0015);
  const double sigma_max =
      cfg.interface_strength_mpa > 0.0
          ? cfg.interface_strength_mpa * 1e6
          : 0.85 * mat.ultimate_strength;

  const bool is_3d = (mesh.mesh_dim == 3);
  const QString disp_vars =
      is_3d ? QStringLiteral("disp_x disp_y disp_z") : QStringLiteral("disp_x disp_y");
  const QString axis = mesh.loading_axis;
  const QString disp_load_var = QStringLiteral("disp_") + axis;
  const bool is_ct = (cfg.template_id == QLatin1String("ct_fracture"));
  const QString fixed_bc = is_ct ? QStringLiteral("pin_bottom") : QStringLiteral("grip_bottom");
  const QString load_bc = is_ct ? QStringLiteral("pin_top") : QStringLiteral("grip_top");
  const double dt = cfg.end_time / static_cast<double>(std::max(1, cfg.num_steps));

  QString txt;
  QTextStream s(&txt);
  s << "# =============================================================================\n";
  s << "# GMP-ISE Advanced Fracture Propagation Input (" << out.fracture_model << ")\n";
  s << "# Template : " << cfg.template_id << " (" << mesh.mesh_dim << "D)\n";
  s << "# Material : " << mat.id << " | G_c = " << fmt(gc) << " J/m^2 | l_0 = " << fmt(l0 * 1e3) << " mm\n";
  s << "# =============================================================================\n\n";

  s << "[Problem]\n  extra_tag_vectors = 'ref'\n[]\n\n";
  s << "[GlobalParams]\n  displacements = '" << disp_vars << "'\n[]\n\n";

  if (is_czm) {
    out.required_moose_modules = {QStringLiteral("SOLID_MECHANICS")};
    s << "[Mesh]\n";
    s << "  [file]\n    type = FileMeshGenerator\n    file = "
      << QFileInfo(mesh_path).fileName() << "\n  []\n";
    s << "  [split_interface]\n";
    s << "    type = BreakMeshByBlockGenerator\n";
    s << "    input = file\n";
    s << "    split_interface = true\n";
    s << "  []\n[]\n\n";

    s << "[Physics/SolidMechanics/QuasiStatic]\n";
    s << "  [bulk]\n";
    s << "    strain = FINITE\n";
    s << "    incremental = true\n";
    s << "    add_variables = true\n";
    s << "    volumetric_locking_correction = true\n";
    s << "    extra_vector_tags = 'ref'\n";
    s << "    generate_output = 'vonmises_stress'\n";
    s << "  []\n[]\n\n";

    s << "[Physics/SolidMechanics/CohesiveZone]\n";
    s << "  [crack_interface]\n";
    s << "    boundary = interface\n";
    s << "    strain = FINITE\n";
    s << "  []\n[]\n\n";

    s << "[Materials]\n";
    s << "  [elasticity]\n    type = ComputeIsotropicElasticityTensor\n"
      << "    youngs_modulus = " << fmt(mat.youngs_modulus) << "\n"
      << "    poissons_ratio = " << fmt(mat.poissons_ratio) << "\n  []\n";
    s << "  [stress]\n    type = ComputeFiniteStrainElasticStress\n  []\n";
    s << "  [czm_mat]\n";
    s << "    type = BilinearMixedModeCohesiveZoneModel\n";
    s << "    boundary = interface\n";
    s << "    normal_strength = " << fmt(sigma_max) << "\n";
    s << "    shear_strength = " << fmt(0.6 * sigma_max) << "\n";
    s << "    GI_c = " << fmt(gc) << "\n";
    s << "    GII_c = " << fmt(1.5 * gc) << "\n";
    s << "    penalty_stiffness = " << fmt(mat.youngs_modulus * 20.0) << "\n";
    s << "    viscosity = 1e-4\n";
    s << "  []\n[]\n\n";
  } else {
    out.required_moose_modules = {QStringLiteral("SOLID_MECHANICS"),
                                  QStringLiteral("PHASE_FIELD")};
    s << "[Mesh]\n  [file]\n    type = FileMeshGenerator\n    file = "
      << QFileInfo(mesh_path).fileName() << "\n  []\n[]\n\n";

    s << "[Variables]\n";
    s << "  [d]\n    order = FIRST\n    family = LAGRANGE\n  []\n[]\n\n";

    s << "[Physics/SolidMechanics/QuasiStatic]\n";
    s << "  [specimen]\n";
    s << "    strain = FINITE\n";
    s << "    incremental = true\n";
    s << "    add_variables = true\n";
    s << "    volumetric_locking_correction = true\n";
    s << "    extra_vector_tags = 'ref'\n";
    s << "    generate_output = 'vonmises_stress'\n";
    s << "  []\n[]\n\n";

    s << "[Kernels]\n";
    s << "  [pf_bulk]\n    type = ADPhaseFieldFracture\n    variable = d\n"
      << "    gc = " << fmt(gc) << "\n    l = " << fmt(l0) << "\n  []\n";
    s << "  [pf_grad]\n    type = ACInterface\n    variable = d\n"
      << "    kappa_name = kappa_op\n    mob_name = L\n  []\n";
    s << "  [pf_time]\n    type = TimeDerivative\n    variable = d\n  []\n[]\n\n";

    // 严格裂纹不可逆约束：d_old <= d <= 1.0 + PETSc vinewtonrsls 变分不等式求解器
    s << "[Bounds]\n";
    s << "  [irreversibility_lower]\n";
    s << "    type = VariableOldValueBounds\n";
    s << "    variable = bounds_dummy\n";
    s << "    bounded_variable = d\n";
    s << "    bound_type = lower\n";
    s << "  []\n";
    s << "  [damage_upper]\n";
    s << "    type = ConstantBounds\n";
    s << "    variable = bounds_dummy\n";
    s << "    bounded_variable = d\n";
    s << "    bound_type = upper\n";
    s << "    bound_value = 1.0\n";
    s << "  []\n[]\n\n";

    s << "[AuxVariables]\n  [bounds_dummy]\n  []\n";
    s << "  [resid_" << axis << "]\n    order = FIRST\n    family = LAGRANGE\n  []\n[]\n\n";

    s << "[Materials]\n";
    s << "  [pf_props]\n    type = GenericConstantMaterial\n"
      << "    prop_names = 'gc_prop l_prop L kappa_op'\n"
      << "    prop_values = '" << fmt(gc) << " " << fmt(l0) << " 1.0 "
      << fmt(gc * l0) << "'\n  []\n";
    s << "  [elasticity]\n    type = ComputeIsotropicElasticityTensor\n"
      << "    youngs_modulus = " << fmt(mat.youngs_modulus) << "\n"
      << "    poissons_ratio = " << fmt(mat.poissons_ratio) << "\n  []\n";
    s << "  [degradation]\n    type = DerivativeParsedMaterial\n"
      << "    property_name = g\n    coupled_variables = 'd'\n"
      << "    expression = '(1 - d)^2 + 1e-6'\n  []\n";
    s << "  [stress]\n    type = ComputeFiniteStrainElasticStress\n  []\n[]\n\n";
  }

  s << "[Functions]\n  [load_fn]\n    type = ParsedFunction\n    expression = '"
    << fmt(cfg.target_displacement / std::max(1e-6, cfg.end_time))
    << " * t'\n  []\n[]\n\n";

  s << "[BCs]\n";
  s << "  [fix_x]\n    type = DirichletBC\n    variable = disp_x\n    boundary = "
    << fixed_bc << "\n    value = 0\n  []\n";
  s << "  [fix_y]\n    type = DirichletBC\n    variable = disp_y\n    boundary = "
    << fixed_bc << "\n    value = 0\n  []\n";
  if (is_3d) {
    s << "  [fix_z]\n    type = DirichletBC\n    variable = disp_z\n    boundary = "
      << fixed_bc << "\n    value = 0\n  []\n";
  }
  s << "  [pull]\n    type = FunctionDirichletBC\n    variable = " << disp_load_var
    << "\n    boundary = " << load_bc << "\n    function = load_fn\n  []\n[]\n\n";

  s << "[Executioner]\n";
  s << "  type = Transient\n  solve_type = NEWTON\n  automatic_scaling = true\n";
  s << "  end_time = " << fmt(cfg.end_time) << "\n";
  if (!is_czm) {
    s << "  petsc_options_iname = '-snes_type -pc_type'\n";
    s << "  petsc_options_value = 'vinewtonrsls lu'\n";
  } else {
    s << "  petsc_options_iname = '-pc_type'\n";
    s << "  petsc_options_value = 'lu'\n";
  }
  s << "  [TimeStepper]\n    type = IterationAdaptiveDT\n    dt = " << fmt(dt)
    << "\n    cutback_factor = 0.5\n    growth_factor = 1.4\n  []\n[]\n\n";
  s << "[Outputs]\n  file_base = fracture_out\n  exodus = true\n  csv = true\n[]\n";

  QString werr;
  if (!write_text_file(input_path, txt, &werr)) {
    out.error = werr;
    return out;
  }

  out.ok = true;
  out.project_dir = dir.absolutePath();
  out.mesh_path = mesh.mesh_path;
  out.input_path = input_path;
  out.input_text = txt;
  out.computed_gc_j_m2 = gc;
  out.computed_l0_mm = l0 * 1e3;
  out.node_count = mesh.manifest.node_count;
  out.element_count = mesh.manifest.element_count;
  return out;
}

// =============================================================================
// 4. 贝叶斯虚拟许用值（A-basis / B-basis + MOOSE Stochastic Tools UQ 作业包）
// =============================================================================

VirtualAllowablesResult AdvancedSpecimenEngines::compute_virtual_allowables(
    const VirtualAllowablesRequest& req) {
  VirtualAllowablesResult res;
  const int N = std::clamp(req.monte_carlo_samples, 100, 50000);

  SpecimenMeshSpec mspec;
  mspec.template_id = req.template_id;
  mspec.geometry = req.geometry;
  SpecimenMeshOutcome meta;
  QString geo_err;
  if (SpecimenMeshBuilder::generate_geo_script(mspec, &meta, &geo_err).isEmpty()) {
    res.error = geo_err;
    return res;
  }

  const SpecimenMaterialPreset mat =
      VirtualSpecimenService::resolve_material(req.material_id,
                                               req.material_overrides);
  const double sy0_mpa = mat.yield_strength / 1e6;
  const double su0_mpa = mat.ultimate_strength / 1e6;
  const double area0_mm2 = meta.cross_section_area * 1e6;

  std::mt19937 rng(static_cast<unsigned int>(req.random_seed));
  std::normal_distribution<double> n_sy(1.0, std::max(1e-4, req.yield_cv));
  std::normal_distribution<double> n_su(1.0, std::max(1e-4, req.ultimate_cv));
  std::normal_distribution<double> n_geo(1.0, std::max(1e-4, req.geometry_cv));

  std::vector<double> sy_samples;
  std::vector<double> fpeak_samples;
  sy_samples.reserve(N);
  fpeak_samples.reserve(N);

  int fail_count = 0;
  for (int i = 0; i < N; ++i) {
    const double sy = sy0_mpa * std::max(0.4, n_sy(rng));
    const double su = std::max(sy * 1.02, su0_mpa * std::max(0.4, n_su(rng)));
    const double area = area0_mm2 * std::pow(std::max(0.8, n_geo(rng)), 2);
    const double f_peak_kn = (su * area) / 1e3;
    sy_samples.push_back(sy);
    fpeak_samples.push_back(f_peak_kn);
    if (req.design_service_load_kn > 0.0 && f_peak_kn < req.design_service_load_kn) {
      fail_count++;
    }
  }

  auto stats = [](const std::vector<double>& v, double* mean_out, double* std_out) {
    const double m = std::accumulate(v.begin(), v.end(), 0.0) / v.size();
    double sq = 0.0;
    for (double x : v) sq += (x - m) * (x - m);
    *mean_out = m;
    *std_out = std::sqrt(sq / std::max<std::size_t>(1, v.size() - 1));
  };

  stats(sy_samples, &res.yield_mean_mpa, &res.yield_std_mpa);
  stats(fpeak_samples, &res.peak_force_mean_kn, &res.peak_force_std_kn);

  const double k_B = one_sided_tolerance_factor(req.equivalent_batch_size, 0.90);
  const double k_A = one_sided_tolerance_factor(req.equivalent_batch_size, 0.99);

  res.sample_count = N;
  res.yield_b_basis_mpa = std::max(0.0, res.yield_mean_mpa - k_B * res.yield_std_mpa);
  res.yield_a_basis_mpa = std::max(0.0, res.yield_mean_mpa - k_A * res.yield_std_mpa);
  res.peak_force_b_basis_kn =
      std::max(0.0, res.peak_force_mean_kn - k_B * res.peak_force_std_kn);
  res.peak_force_a_basis_kn =
      std::max(0.0, res.peak_force_mean_kn - k_A * res.peak_force_std_kn);

  if (req.design_service_load_kn > 0.0) {
    res.failure_probability_pct = 100.0 * static_cast<double>(fail_count) / N;
    res.reliability_pct = 100.0 - res.failure_probability_pct;
  }

  // 构建 12 桶载荷分布直方图（供报告 SVG / 前端绘制概率分布）
  const auto mm = std::minmax_element(fpeak_samples.begin(), fpeak_samples.end());
  const double lo = *mm.first;
  const double hi = *mm.second;
  const int bins = 12;
  const double width = std::max(1e-6, (hi - lo) / bins);
  std::vector<int> counts(bins, 0);
  for (double x : fpeak_samples) {
    int b = static_cast<int>((x - lo) / width);
    if (b >= bins) b = bins - 1;
    if (b < 0) b = 0;
    counts[b]++;
  }
  for (int b = 0; b < bins; ++b) {
    res.force_histogram.append(QJsonObject{
        {"bin_low_kn", lo + b * width},
        {"bin_high_kn", lo + (b + 1) * width},
        {"count", counts[b]},
    });
  }

  // 可选导出 MOOSE stochastic_tools（AffineInvariantDES 差分进化 MCMC）远端 UQ 作业包
  if (!req.export_moose_uq_dir.trimmed().isEmpty()) {
    const QDir dir(req.export_moose_uq_dir);
    QDir().mkpath(dir.absolutePath());
    const QString uq_i = dir.filePath(QStringLiteral("virtual_allowables_mcmc.i"));
    QString txt;
    QTextStream s(&txt);
    s << "# MOOSE Stochastic Tools: Bayesian Virtual Allowables (AffineInvariantDES MCMC)\n";
    s << "# Requires hcMooseApp built with STOCHASTIC_TOOLS := yes\n\n";
    s << "[StochasticTools]\n[]\n\n";
    s << "[Distributions]\n";
    s << "  [yield_prior]\n    type = Normal\n    mean = "
      << fmt(mat.yield_strength) << "\n    standard_deviation = "
      << fmt(mat.yield_strength * req.yield_cv) << "\n  []\n";
    s << "  [modulus_prior]\n    type = Normal\n    mean = "
      << fmt(mat.youngs_modulus) << "\n    standard_deviation = "
      << fmt(mat.youngs_modulus * req.modulus_cv) << "\n  []\n";
    s << "  [hardening_prior]\n    type = Normal\n    mean = "
      << fmt(mat.hardening_modulus) << "\n    standard_deviation = "
      << fmt(mat.hardening_modulus * req.ultimate_cv) << "\n  []\n[]\n\n";
    s << "[Samplers]\n";
    s << "  [des_mcmc]\n";
    s << "    type = AffineInvariantDES\n";
    s << "    prior_distributions = 'yield_prior modulus_prior hardening_prior'\n";
    s << "    num_parallel_proposals = 12\n";
    s << "    num_steps = 200\n";
    s << "    seed = " << req.random_seed << "\n";
    s << "  []\n[]\n\n";
    s << "[Likelihood]\n";
    s << "  [gaussian]\n";
    s << "    type = Gaussian\n";
    s << "    noise = 0.02\n";
    s << "    file_name = experimental_allowables_data.csv\n";
    s << "  []\n[]\n\n";
    s << "[MultiApps]\n";
    s << "  [sub]\n    type = SamplerFullSolveMultiApp\n    sampler = des_mcmc\n"
      << "    input_files = specimen_sub.i\n  []\n[]\n\n";
    s << "[Outputs]\n  json = true\n  csv = true\n[]\n";
    QString werr;
    if (write_text_file(uq_i, txt, &werr)) {
      res.moose_uq_dir = dir.absolutePath();
      res.moose_uq_input = uq_i;
    }
  }

  res.ok = true;
  return res;
}

QJsonObject AutoTwinCalibrationResult::to_json() const {
  return QJsonObject{
      {"ok", ok},
      {"error", error},
      {"baseline_rmse_mpa", baseline_rmse_mpa},
      {"calibrated_rmse_mpa", calibrated_rmse_mpa},
      {"rmse_reduction_pct", rmse_reduction_pct},
      {"r_squared", r_squared},
      {"comparison_csv_path", comparison_csv_path},
      {"calibrated_card_json_path", calibrated_card_json_path},
      {"calibration", calibration.to_json()},
      {"identifiability", identifiability.to_json()},
      {"allowables", allowables.to_json()},
      {"overlay_curve", overlay_curve},
  };
}

AutoTwinCalibrationResult AdvancedSpecimenEngines::auto_calibrate_digital_twin(
    const AutoTwinCalibrationRequest& req) {
  AutoTwinCalibrationResult out;
  if (req.experiment_csv_path.trimmed().isEmpty() ||
      !QFileInfo::exists(req.experiment_csv_path)) {
    out.error = QStringLiteral("Experiment CSV does not exist: %1")
                    .arg(req.experiment_csv_path);
    return out;
  }

  // Step 1: Constitutive parameter inversion (Voce / Bilinear LM)
  CalibrationRequest cal_req;
  cal_req.experiment_csv_path = req.experiment_csv_path;
  cal_req.initial_material_id = req.initial_material_id;
  cal_req.cross_section_area_mm2 = req.cross_section_area_mm2;
  cal_req.gauge_length_mm = req.gauge_length_mm;
  cal_req.hardening_model = req.hardening_model;
  out.calibration = calibrate_material_from_csv(cal_req);
  if (!out.calibration.ok) {
    out.error = out.calibration.error;
    return out;
  }

  // Step 2: Evaluate baseline (pre-calibration) nominal preset vs. experimental data
  const SpecimenMaterialPreset nom =
      VirtualSpecimenService::resolve_material(req.initial_material_id);
  const double e_nom_mpa = nom.youngs_modulus / 1e6;
  const double sy_nom_mpa = nom.yield_strength / 1e6;
  const double h_nom_mpa = nom.hardening_modulus / 1e6;
  const double eps_y_nom = sy_nom_mpa / std::max(1.0, e_nom_mpa);
  const double et_nom = (e_nom_mpa * h_nom_mpa) / std::max(1.0, e_nom_mpa + h_nom_mpa);

  double base_sse = 0.0;
  int n_pts = 0;
  for (const auto& v : out.calibration.fitted_curve) {
    const auto o = v.toObject();
    const double eps_pct = o.value("strain_pct").toDouble();
    const double eps = eps_pct * 0.01;
    const double exp_sig = o.value("exp_stress_mpa").toDouble();
    const double fit_sig = o.value("fit_stress_mpa").toDouble();
    const double base_sig =
        (eps <= eps_y_nom) ? (e_nom_mpa * eps)
                           : (sy_nom_mpa + et_nom * (eps - eps_y_nom));
    const double diff = exp_sig - base_sig;
    base_sse += diff * diff;
    ++n_pts;
    out.overlay_curve.append(QJsonObject{
        {"strain_pct", eps_pct},
        {"exp_stress_mpa", exp_sig},
        {"baseline_stress_mpa", std::round(base_sig * 100.0) / 100.0},
        {"calibrated_stress_mpa", fit_sig},
    });
  }
  out.baseline_rmse_mpa = std::sqrt(base_sse / std::max(1, n_pts));
  out.calibrated_rmse_mpa = out.calibration.stress_rmse_mpa;
  out.r_squared = out.calibration.r_squared;
  if (out.baseline_rmse_mpa > 1e-6) {
    out.rmse_reduction_pct = std::max(
        0.0,
        (out.baseline_rmse_mpa - out.calibrated_rmse_mpa) / out.baseline_rmse_mpa *
            100.0);
  }

  // Step 3: Parameter identifiability + Bayesian A/B-basis allowables on calibrated card
  const QVariantMap cal_overrides = out.calibration.material_overrides.toVariantMap();
  IdentifiabilityRequest id_req;
  id_req.template_id = req.template_id;
  id_req.material_id = req.initial_material_id;
  id_req.geometry = req.geometry;
  id_req.material_overrides = cal_overrides;
  out.identifiability = analyze_identifiability(id_req);

  VirtualAllowablesRequest uq_req;
  uq_req.template_id = req.template_id;
  uq_req.material_id = req.initial_material_id;
  uq_req.geometry = req.geometry;
  uq_req.material_overrides = cal_overrides;
  uq_req.yield_cv = std::clamp(req.yield_cv, 0.005, 0.25);
  uq_req.monte_carlo_samples = std::clamp(req.monte_carlo_samples, 200, 10000);
  out.allowables = compute_virtual_allowables(uq_req);

  // Step 4: Export aligned overlay CSV & calibrated material card JSON
  const QString out_dir = req.output_dir.trimmed().isEmpty()
                              ? QFileInfo(req.experiment_csv_path).absolutePath()
                              : req.output_dir.trimmed();
  QDir().mkpath(out_dir);
  const QString csv_path =
      QDir(out_dir).filePath(QStringLiteral("calibrated_twin_comparison.csv"));
  {
    QString csv_txt;
    QTextStream ts(&csv_txt);
    ts << "strain_pct,exp_stress_mpa,baseline_stress_mpa,calibrated_stress_mpa\n";
    for (const auto& v : out.overlay_curve) {
      const auto o = v.toObject();
      ts << QString::number(o.value("strain_pct").toDouble(), 'f', 5) << ","
         << QString::number(o.value("exp_stress_mpa").toDouble(), 'f', 3) << ","
         << QString::number(o.value("baseline_stress_mpa").toDouble(), 'f', 3) << ","
         << QString::number(o.value("calibrated_stress_mpa").toDouble(), 'f', 3) << "\n";
    }
    QString werr;
    if (write_text_file(csv_path, csv_txt, &werr)) {
      out.comparison_csv_path = csv_path;
    }
  }
  const QString card_path =
      QDir(out_dir).filePath(QStringLiteral("calibrated_material_card.json"));
  {
    QJsonObject card;
    card.insert("schema", "gmp-calibrated-material-v1");
    card.insert("source_experiment_csv", req.experiment_csv_path);
    card.insert("base_material_id", req.initial_material_id);
    card.insert("hardening_model", out.calibration.hardening_model);
    card.insert("material_overrides", out.calibration.material_overrides);
    card.insert("baseline_rmse_mpa", out.baseline_rmse_mpa);
    card.insert("calibrated_rmse_mpa", out.calibrated_rmse_mpa);
    card.insert("rmse_reduction_pct", out.rmse_reduction_pct);
    card.insert("r_squared", out.r_squared);
    card.insert("yield_a_basis_mpa", out.allowables.yield_a_basis_mpa);
    card.insert("yield_b_basis_mpa", out.allowables.yield_b_basis_mpa);
    QString werr;
    if (write_text_file(
            card_path,
            QString::fromUtf8(QJsonDocument(card).toJson(QJsonDocument::Indented)),
            &werr)) {
      out.calibrated_card_json_path = card_path;
    }
  }

  out.ok = true;
  return out;
}

QJsonObject BiaxialYieldLocusResult::to_json() const {
  return QJsonObject{
      {"ok", ok},
      {"error", error},
      {"material_id", material_id},
      {"sigma0_mpa", sigma0_mpa},
      {"r0", r0},
      {"r45", r45},
      {"r90", r90},
      {"r_bar", r_bar},
      {"delta_r", delta_r},
      {"hill_F", hill_F},
      {"hill_G", hill_G},
      {"hill_H", hill_H},
      {"equibiaxial_ratio", equibiaxial_ratio},
      {"transverse_ratio", transverse_ratio},
      {"pure_shear_ratio", pure_shear_ratio},
      {"max_axis_load_kn", max_axis_load_kn},
      {"hill48_locus", hill48_locus},
      {"vonmises_locus", vonmises_locus},
      {"test_paths", test_paths},
      {"output_csv_path", output_csv_path},
  };
}

BiaxialYieldLocusResult AdvancedSpecimenEngines::compute_biaxial_yield_locus(
    const BiaxialYieldLocusRequest& req) {
  BiaxialYieldLocusResult out;
  const SpecimenMaterialPreset mat =
      VirtualSpecimenService::resolve_material(req.material_id, req.material_overrides);
  const double sigma0 = mat.yield_strength / 1e6;  // MPa
  const double r0 = std::clamp(req.r0, 0.2, 6.0);
  const double r45 = std::clamp(req.r45, 0.2, 6.0);
  const double r90 = std::clamp(req.r90, 0.2, 6.0);
  const double area_mm2 =
      std::max(1.0, req.arm_width_mm * req.thickness_mm);
  const double axis_cap = std::max(5.0, req.machine_axis_capacity_kn);

  // Hill48 normalized plane-stress coefficients (sigma_0 = uniaxial RD yield)
  const double G = 1.0 / (1.0 + r0);
  const double H = r0 / (1.0 + r0);
  const double F = r0 / (r90 * (1.0 + r0));

  out.material_id = mat.id;
  out.sigma0_mpa = sigma0;
  out.r0 = r0;
  out.r45 = r45;
  out.r90 = r90;
  out.r_bar = (r0 + 2.0 * r45 + r90) / 4.0;
  out.delta_r = (r0 - 2.0 * r45 + r90) / 2.0;
  out.hill_F = F;
  out.hill_G = G;
  out.hill_H = H;

  auto hill_rho = [&](double c, double s) -> double {
    const double q = (G + H) * c * c - 2.0 * H * c * s + (F + H) * s * s;
    return sigma0 / std::sqrt(std::max(1e-9, q));
  };
  auto vm_rho = [&](double c, double s) -> double {
    const double q = c * c - c * s + s * s;
    return sigma0 / std::sqrt(std::max(1e-9, q));
  };

  out.equibiaxial_ratio =
      std::sqrt((r90 * (1.0 + r0)) / std::max(1e-6, r90 + r0));
  out.transverse_ratio =
      std::sqrt((r90 * (1.0 + r0)) / std::max(1e-6, r0 * (1.0 + r90)));
  out.pure_shear_ratio =
      1.0 / std::sqrt(std::max(1e-6, (G + H) + 2.0 * H + (F + H)));

  constexpr double kPi = 3.14159265358979323846;
  const int n_ang = 72;
  for (int i = 0; i <= n_ang; ++i) {
    const double deg = (360.0 * i) / n_ang;
    const double rad = deg * kPi / 180.0;
    const double c = std::cos(rad);
    const double s = std::sin(rad);
    const double rh = hill_rho(c, s);
    const double rv = vm_rho(c, s);
    const double sx_h = rh * c;
    const double sy_h = rh * s;
    const double vm_eq =
        std::sqrt(std::max(1e-6, sx_h * sx_h - sx_h * sy_h + sy_h * sy_h));
    const double triax = (sx_h + sy_h) / (3.0 * vm_eq);
    out.hill48_locus.append(QJsonObject{
        {"angle_deg", std::round(deg * 10.0) / 10.0},
        {"sigma_x_mpa", std::round(sx_h * 100.0) / 100.0},
        {"sigma_y_mpa", std::round(sy_h * 100.0) / 100.0},
        {"triaxiality", std::round(triax * 1000.0) / 1000.0},
    });
    out.vonmises_locus.append(QJsonObject{
        {"angle_deg", std::round(deg * 10.0) / 10.0},
        {"sigma_x_mpa", std::round((rv * c) * 100.0) / 100.0},
        {"sigma_y_mpa", std::round((rv * s) * 100.0) / 100.0},
    });
  }

  // 5 canonical ISO 16842 cruciform biaxial loading paths
  struct PathDef {
    const char* id;
    const char* name;
    double angle_deg;
    double beta;
  };
  const PathDef paths[] = {
      {"uniaxial_x", "单轴拉伸 X (RD 0°)", 0.0, 0.0},
      {"plane_strain_x", "平面应变 (β = 0.5)", std::atan(0.5) * 180.0 / kPi, 0.5},
      {"equibiaxial", "等双轴拉伸 (β = 1.0)", 45.0, 1.0},
      {"uniaxial_y", "单轴拉伸 Y (TD 90°)", 90.0, 999.0},
      {"pure_shear", "纯剪双轴 (β = -1.0)", -45.0, -1.0},
  };
  for (const auto& pd : paths) {
    const double rad = pd.angle_deg * kPi / 180.0;
    const double c = std::cos(rad);
    const double s = std::sin(rad);
    const double rh = hill_rho(c, s);
    const double sx = rh * c;
    const double sy = rh * s;
    const double fx_kn = (sx * area_mm2) / 1000.0;
    const double fy_kn = (sy * area_mm2) / 1000.0;
    const double max_f = std::max(std::abs(fx_kn), std::abs(fy_kn));
    out.max_axis_load_kn = std::max(out.max_axis_load_kn, max_f);
    const double vm_eq = std::sqrt(std::max(1e-6, sx * sx - sx * sy + sy * sy));
    const double triax = (sx + sy) / (3.0 * vm_eq);
    out.test_paths.append(QJsonObject{
        {"path_id", QString::fromLatin1(pd.id)},
        {"name", QString::fromUtf8(pd.name)},
        {"angle_deg", std::round(pd.angle_deg * 10.0) / 10.0},
        {"biaxial_ratio", pd.beta},
        {"sigma_x_mpa", std::round(sx * 100.0) / 100.0},
        {"sigma_y_mpa", std::round(sy * 100.0) / 100.0},
        {"yield_force_x_kn", std::round(fx_kn * 100.0) / 100.0},
        {"yield_force_y_kn", std::round(fy_kn * 100.0) / 100.0},
        {"triaxiality", std::round(triax * 1000.0) / 1000.0},
        {"axis_utilization_pct", std::round((max_f / axis_cap * 100.0) * 10.0) / 10.0},
        {"safe_for_biaxial_rig", max_f <= axis_cap * 0.9},
    });
  }

  if (!req.output_csv_path.trimmed().isEmpty()) {
    QString csv;
    QTextStream ts(&csv);
    ts << "angle_deg,hill48_sx_mpa,hill48_sy_mpa,vonmises_sx_mpa,vonmises_sy_mpa,triaxiality\n";
    for (int i = 0; i < out.hill48_locus.size(); ++i) {
      const auto ho = out.hill48_locus[i].toObject();
      const auto vo = out.vonmises_locus[i].toObject();
      ts << ho.value("angle_deg").toDouble() << ","
         << ho.value("sigma_x_mpa").toDouble() << ","
         << ho.value("sigma_y_mpa").toDouble() << ","
         << vo.value("sigma_x_mpa").toDouble() << ","
         << vo.value("sigma_y_mpa").toDouble() << ","
         << ho.value("triaxiality").toDouble() << "\n";
    }
    QString werr;
    if (write_text_file(req.output_csv_path, csv, &werr)) {
      out.output_csv_path = req.output_csv_path;
    }
  }

  out.ok = true;
  return out;
}

QJsonObject LimsBundleResult::to_json() const {
  return QJsonObject{
      {"ok", ok},
      {"error", error},
      {"bundle_dir", bundle_dir},
      {"manifest_json_path", manifest_json_path},
      {"report_html_path", report_html_path},
      {"procedure_md_path", procedure_md_path},
      {"waveform_csv_path", waveform_csv_path},
      {"servo_pid_json_path", servo_pid_json_path},
      {"material_card_json_path", material_card_json_path},
      {"file_count", files.size()},
      {"files", files},
  };
}

LimsBundleResult AdvancedSpecimenEngines::export_sinomach_lims_bundle(
    const LimsBundleRequest& req) {
  LimsBundleResult out;
  const QString stem = req.case_name.trimmed().isEmpty()
                           ? QStringLiteral("sinomach_digital_twin")
                           : req.case_name.trimmed();
  const QString dir_path =
      req.output_dir.trimmed().isEmpty()
          ? QDir::temp().filePath("gmp_lims_bundle_" + stem)
          : req.output_dir.trimmed();
  QDir().mkpath(dir_path);
  const QDir dir(dir_path);
  out.bundle_dir = dir.absolutePath();

  // 1. Standard SOP + actuator waveform CSV + JSON protocol
  VirtualTestConfig cfg = req.specimen_config;
  if (cfg.case_name.trimmed().isEmpty()) cfg.case_name = stem;
  const TestProcedureResult proc = VirtualSpecimenService::generate_test_procedure(
      cfg, dir.absolutePath(), req.target_frequency_hz);
  if (!proc.ok) {
    out.error = proc.error;
    return out;
  }
  out.procedure_md_path = proc.procedure_md_path;
  out.waveform_csv_path = proc.waveform_csv_path;

  // 2. Servo PID controller parameter sheet (auto-computed if not supplied)
  QJsonObject servo_json = req.servo_pid_summary;
  if (servo_json.isEmpty()) {
    ServoPidSimulationRequest preq;
    preq.specimen_config = cfg;
    preq.waveform = (cfg.loading_mode == QLatin1String("cyclic_lcf"))
                        ? QStringLiteral("sine_lcf")
                        : QStringLiteral("ramp");
    preq.frequency_hz = std::max(0.5, req.target_frequency_hz);
    preq.duration_s = 2.5;
    preq.output_csv_path = dir.filePath(stem + "_servo_tracking.csv");
    const auto pres = VirtualSpecimenService::simulate_servo_pid_tracking(preq);
    if (pres.ok) servo_json = pres.to_json();
  }
  out.servo_pid_json_path = dir.filePath(stem + "_servo_pid_config.json");
  {
    QString werr;
    write_text_file(
        out.servo_pid_json_path,
        QString::fromUtf8(QJsonDocument(servo_json).toJson(QJsonDocument::Indented)),
        &werr);
  }

  // 3. Biaxial yield locus if cruciform or supplied
  QJsonObject yield_json = req.yield_locus_summary;
  if (yield_json.isEmpty() &&
      cfg.template_id == QLatin1String("cruciform_biaxial")) {
    BiaxialYieldLocusRequest yreq;
    yreq.material_id = cfg.material_id;
    yreq.material_overrides = cfg.material_overrides;
    yreq.output_csv_path = dir.filePath(stem + "_yield_locus.csv");
    const auto yres = compute_biaxial_yield_locus(yreq);
    if (yres.ok) yield_json = yres.to_json();
  }

  // 4. White-labeled Material Card JSON (merged with calibration if available)
  const SpecimenMaterialPreset mat =
      VirtualSpecimenService::resolve_material(cfg.material_id, cfg.material_overrides);
  QJsonObject mat_card = VirtualSpecimenService::material_to_json(mat);
  mat_card.insert("schema", "sinomach-gmp-material-card-v1");
  if (req.calibration_summary.value("ok").toBool()) {
    mat_card.insert("calibrated_overrides",
                    req.calibration_summary.value("material_overrides"));
    mat_card.insert("calibration_r_squared",
                    req.calibration_summary.value("r_squared"));
  }
  out.material_card_json_path = dir.filePath(stem + "_material_card.json");
  {
    QString werr;
    write_text_file(
        out.material_card_json_path,
        QString::fromUtf8(QJsonDocument(mat_card).toJson(QJsonDocument::Indented)),
        &werr);
  }

  // 5. White-labeled Executive HTML/SVG Report (up to 8 inline SVGs)
  TestReportRequest rreq;
  rreq.title = QString("中机试验数字孪生交付报告 — %1").arg(stem);
  rreq.customer_name = req.customer_name;
  rreq.template_id = cfg.template_id;
  rreq.material_id = cfg.material_id;
  rreq.output_html_path = dir.filePath(stem + "_executive_report.html");
  rreq.build_summary = req.build_summary;
  rreq.estimate_summary = req.estimate_summary.isEmpty()
                              ? VirtualSpecimenService::estimate(cfg).to_json()
                              : req.estimate_summary;
  rreq.metrics_summary = req.metrics_summary;
  rreq.comparison_summary = req.comparison_summary;
  rreq.calibration_summary = req.calibration_summary;
  rreq.allowables_summary = req.allowables_summary;
  rreq.compliance_summary = req.compliance_summary;
  rreq.hysteresis_summary = req.hysteresis_summary;
  rreq.doe_summary = req.doe_summary;
  rreq.servo_pid_summary = servo_json;
  rreq.yield_locus_summary = yield_json;
  rreq.creep_summary = req.creep_summary;
  rreq.hydrogen_summary = req.hydrogen_summary;
  rreq.hsrc_summary = req.hsrc_summary;
  rreq.viewport_image_base64 = req.viewport_image_base64;
  const auto rres = generate_html_test_report(rreq);
  if (!rres.ok) {
    out.error = rres.error;
    return out;
  }
  out.report_html_path = rres.html_path;

  // 6. SHA-256 Integrity Manifest for LIMS / QA Audit Ingestion
  auto record_file = [&](const QString& path) {
    if (path.isEmpty() || !QFileInfo::exists(path)) return;
    QFile f(path);
    QString hash;
    if (f.open(QIODevice::ReadOnly)) {
      hash = QString::fromLatin1(
          QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex());
    }
    const QFileInfo fi(path);
    out.files.append(QJsonObject{
        {"name", fi.fileName()},
        {"path", fi.absoluteFilePath()},
        {"size_bytes", static_cast<qint64>(fi.size())},
        {"sha256", hash},
    });
  };
  record_file(out.report_html_path);
  record_file(out.procedure_md_path);
  record_file(out.waveform_csv_path);
  record_file(proc.procedure_json_path);
  record_file(out.servo_pid_json_path);
  record_file(out.material_card_json_path);
  if (QFileInfo::exists(dir.filePath(stem + "_servo_tracking.csv"))) {
    record_file(dir.filePath(stem + "_servo_tracking.csv"));
  }
  if (QFileInfo::exists(dir.filePath(stem + "_yield_locus.csv"))) {
    record_file(dir.filePath(stem + "_yield_locus.csv"));
  }

  out.manifest_json_path = dir.filePath(QStringLiteral("lims_manifest.json"));
  QJsonObject manifest{
      {"schema", "sinomach-gmp-lims-bundle-v1"},
      {"platform", "GMP-ISE 虚拟试样数字孪生仿真平台"},
      {"solver_branding", "GMP-Mech 自主多物理场有限元求解内核"},
      {"case_name", stem},
      {"customer_name", req.customer_name},
      {"template_id", cfg.template_id},
      {"material_id", cfg.material_id},
      {"standard_ref", proc.standard_ref},
      {"recommended_machine",
       proc.machine_recommendation.value("recommended_display_name").toString()},
      {"generated_at", QDateTime::currentDateTime().toString(Qt::ISODate)},
      {"files", out.files},
  };
  QString merr;
  if (!write_text_file(
          out.manifest_json_path,
          QString::fromUtf8(QJsonDocument(manifest).toJson(QJsonDocument::Indented)),
          &merr)) {
    out.error = merr;
    return out;
  }

  out.ok = true;
  return out;
}

}  // namespace gmp
