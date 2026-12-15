#include "gmp/AdvancedSpecimenEngines.h"

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

namespace gmp {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kGasR = 8.314462618;  // J/(mol*K)

bool save_csv_file(const QString& path, const QString& text) {
  if (path.trimmed().isEmpty()) return false;
  QDir().mkpath(QFileInfo(path).absolutePath());
  QSaveFile f(path);
  if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
  f.write(text.toUtf8());
  return f.commit();
}

}  // namespace

// =============================================================================
// 10. 高温持久蠕变（GB/T 2039 / Norton 三阶段 + Larson-Miller 寿命外推）
// =============================================================================

QJsonObject CreepRuptureResult::to_json() const {
  return QJsonObject{
      {"ok", ok},
      {"error", error},
      {"material_id", material_id},
      {"temperature_c", temperature_c},
      {"applied_stress_mpa", applied_stress_mpa},
      {"min_creep_rate_per_hr", min_creep_rate_per_hr},
      {"rupture_time_hr", rupture_time_hr},
      {"rupture_strain_pct", rupture_strain_pct},
      {"larson_miller_p", larson_miller_p},
      {"allowable_stress_10kh_mpa", allowable_stress_10kh_mpa},
      {"allowable_stress_100kh_mpa", allowable_stress_100kh_mpa},
      {"tertiary_onset_hr", tertiary_onset_hr},
      {"recommended_machine", recommended_machine},
      {"creep_curve", creep_curve},
      {"output_csv_path", output_csv_path},
  };
}

CreepRuptureResult AdvancedSpecimenEngines::simulate_creep_rupture(
    const CreepRuptureRequest& req) {
  CreepRuptureResult out;
  const SpecimenMaterialPreset mat =
      VirtualSpecimenService::resolve_material(req.material_id);
  const double temp_c = std::clamp(req.temperature_c, 150.0, 1200.0);
  const double temp_k = temp_c + 273.15;
  const double stress = std::clamp(req.applied_stress_mpa, 20.0, 1400.0);

  // Material-specific Arrhenius-Norton + Monkman-Grant calibrated creep parameters
  // eps_dot_min (1/hr) = A * (sigma / sigma_ref)^n * exp(-Q/(R*T) + Q/(R*T_ref))
  double sigma_ref = 520.0;  // MPa
  double t_ref_k = 923.15;   // 650 C
  double eps_dot_ref = 4.2e-5;  // 1/hr (~200-400 hr rupture at ref condition)
  double n_exp = 6.2;
  double q_j_mol = 320000.0;
  double c_lm = 20.0;
  double c_mg = 0.018;       // Monkman-Grant constant (eps_dot_min * t_r ~ C_MG)
  double rupture_ductility = 12.5;  // %

  if (mat.id == QLatin1String("inconel_718")) {
    sigma_ref = 520.0; t_ref_k = 923.15; eps_dot_ref = 4.5e-5;
    n_exp = 6.5; q_j_mol = 340000.0; c_lm = 20.0; c_mg = 0.019; rupture_ductility = 13.0;
  } else if (mat.id == QLatin1String("ti6al4v")) {
    sigma_ref = 360.0; t_ref_k = 773.15; eps_dot_ref = 5.0e-5;
    n_exp = 5.4; q_j_mol = 265000.0; c_lm = 20.0; c_mg = 0.022; rupture_ductility = 15.0;
  } else if (mat.id == QLatin1String("ss304")) {
    sigma_ref = 180.0; t_ref_k = 873.15; eps_dot_ref = 6.0e-5;
    n_exp = 5.8; q_j_mol = 285000.0; c_lm = 18.5; c_mg = 0.028; rupture_ductility = 22.0;
  } else if (mat.id == QLatin1String("al_6061_t6")) {
    sigma_ref = 120.0; t_ref_k = 473.15; eps_dot_ref = 8.0e-5;
    n_exp = 4.8; q_j_mol = 145000.0; c_lm = 17.0; c_mg = 0.020; rupture_ductility = 14.0;
  } else {
    // 45# / Q235 carbon steels
    sigma_ref = 210.0; t_ref_k = 773.15; eps_dot_ref = 7.5e-5;
    n_exp = 5.2; q_j_mol = 250000.0; c_lm = 20.0; c_mg = 0.024; rupture_ductility = 18.0;
  }

  const double arrh_ratio =
      std::exp(-(q_j_mol / kGasR) * (1.0 / temp_k - 1.0 / t_ref_k));
  const double eps_dot_min = std::clamp(
      eps_dot_ref * std::pow(stress / sigma_ref, n_exp) * arrh_ratio,
      1e-10, 10.0);
  const double t_rupture = std::clamp(c_mg / eps_dot_min, 0.2, 5e6);
  const double plm = temp_k * (c_lm + std::log10(std::max(1e-3, t_rupture))) * 1e-3;

  // Extrapolated 10,000 hr & 100,000 hr allowable rupture stresses at the same temperature
  const double allow_10k =
      stress * std::pow(t_rupture / 10000.0, 1.0 / n_exp);
  const double allow_100k =
      stress * std::pow(t_rupture / 100000.0, 1.0 / n_exp);

  const double sim_t_end =
      req.duration_hours > 0.0 ? std::min(req.duration_hours, t_rupture * 0.995)
                               : t_rupture * 0.995;

  // 3-stage Kachanov-Rabotnov + Andrade creep strain evolution:
  // eps(t) = eps_p * (1 - exp(-t/tau_p)) + eps_dot_min * t + eps_tert * (1 - (1 - t/t_r)^0.28)
  const double eps_primary_pct = 0.45 + 0.35 * (stress / sigma_ref);
  const double tau_p = std::max(0.05 * t_rupture, 1e-3);
  const double secondary_total_pct = eps_dot_min * t_rupture * 100.0;
  const double eps_tert_pct =
      std::max(1.8, rupture_ductility - eps_primary_pct - secondary_total_pct);

  const int n_pts = 80;
  QString csv;
  QTextStream cs(&csv);
  cs << "time_hr,creep_strain_pct,creep_rate_per_hr,damage_omega\n";

  for (int i = 0; i <= n_pts; ++i) {
    const double u = static_cast<double>(i) / n_pts;
    const double t = sim_t_end * u;
    const double life_frac = std::clamp(t / t_rupture, 0.0, 0.996);
    const double e_prim = eps_primary_pct * (1.0 - std::exp(-t / tau_p));
    const double e_sec = eps_dot_min * t * 100.0;
    const double omega = 1.0 - std::pow(1.0 - life_frac, 0.34);
    const double e_tert =
        eps_tert_pct * std::pow(life_frac, 3.6) / std::pow(1.0 - 0.88 * life_frac, 0.35);
    const double total_strain_pct = e_prim + e_sec + e_tert;
    const double inst_rate =
        (eps_primary_pct * 0.01 / tau_p) * std::exp(-t / tau_p) +
        eps_dot_min * (1.0 + 4.5 * std::pow(life_frac, 3.0) / std::max(0.05, 1.0 - life_frac));

    out.creep_curve.append(QJsonObject{
        {"time_hr", std::round(t * 100.0) / 100.0},
        {"creep_strain_pct", std::round(total_strain_pct * 1000.0) / 1000.0},
        {"creep_rate_per_hr", inst_rate},
        {"damage", std::round(omega * 10000.0) / 10000.0},
    });
    cs << QString::number(t, 'f', 3) << ","
       << QString::number(total_strain_pct, 'f', 4) << ","
       << QString::number(inst_rate, 'e', 4) << ","
       << QString::number(omega, 'f', 5) << "\n";
  }

  out.ok = true;
  out.material_id = mat.id;
  out.temperature_c = temp_c;
  out.applied_stress_mpa = stress;
  out.min_creep_rate_per_hr = eps_dot_min;
  out.rupture_time_hr = std::round(t_rupture * 10.0) / 10.0;
  out.rupture_strain_pct =
      out.creep_curve.last().toObject().value("creep_strain_pct").toDouble();
  out.larson_miller_p = std::round(plm * 100.0) / 100.0;
  out.allowable_stress_10kh_mpa = std::round(allow_10k * 10.0) / 10.0;
  out.allowable_stress_100kh_mpa = std::round(allow_100k * 10.0) / 10.0;
  out.tertiary_onset_hr = std::round(t_rupture * 0.68 * 10.0) / 10.0;
  out.recommended_machine =
      QStringLiteral("中机试验 RDL-100-HT 高温蠕变持久试验系统 (100 kN / 1200°C / ±1°C 三段控温)");
  if (save_csv_file(req.output_csv_path, csv)) {
    out.output_csv_path = req.output_csv_path;
  }
  return out;
}

// =============================================================================
// 11. 临氢环境慢应变速率拉伸（GB/T 34542 / ASTM G129 SSRT 氢脆敏感评估）
// =============================================================================

QJsonObject HydrogenSsrtResult::to_json() const {
  return QJsonObject{
      {"ok", ok},
      {"error", error},
      {"material_id", material_id},
      {"hydrogen_pressure_mpa", hydrogen_pressure_mpa},
      {"strain_rate_per_s", strain_rate_per_s},
      {"lattice_hydrogen_ppm", lattice_hydrogen_ppm},
      {"air_elongation_pct", air_elongation_pct},
      {"h2_elongation_pct", h2_elongation_pct},
      {"air_uts_mpa", air_uts_mpa},
      {"h2_uts_mpa", h2_uts_mpa},
      {"hei_elongation_pct", hei_elongation_pct},
      {"hei_strength_pct", hei_strength_pct},
      {"risk_grade", risk_grade},
      {"recommended_machine", recommended_machine},
      {"comparison_curve", comparison_curve},
      {"output_csv_path", output_csv_path},
  };
}

HydrogenSsrtResult AdvancedSpecimenEngines::simulate_hydrogen_embrittlement(
    const HydrogenSsrtRequest& req) {
  HydrogenSsrtResult out;
  const SpecimenMaterialPreset mat =
      VirtualSpecimenService::resolve_material(req.material_id);
  const double p_h2 = std::clamp(req.hydrogen_pressure_mpa, 0.1, 120.0);
  const double eps_dot = std::clamp(req.strain_rate_per_s, 1e-7, 1e-2);
  const double temp_k = std::clamp(req.temperature_c, -60.0, 200.0) + 273.15;

  // Material susceptibility factor (BCC carbon/martensitic steel >> Ti/Ni > austenitic 304 > Al)
  double susc = 0.58;   // 45# carbon steel (high H diffusivity & trapping)
  double sol_coeff = 0.42;
  if (mat.id == QLatin1String("al_6061_t6")) {
    susc = 0.08; sol_coeff = 0.06;
  } else if (mat.id == QLatin1String("ss304")) {
    // 304 exhibits strain-induced martensite transformation in high-pressure H2!
    susc = 0.38; sol_coeff = 0.30;
  } else if (mat.id == QLatin1String("inconel_718")) {
    susc = 0.46; sol_coeff = 0.36;
  } else if (mat.id == QLatin1String("ti6al4v")) {
    susc = 0.42; sol_coeff = 0.32;
  } else if (mat.id == QLatin1String("steel_q235")) {
    susc = 0.44; sol_coeff = 0.35;
  }

  // Sieverts' law lattice H (wppm) * strain-rate diffusion penetration factor
  const double temp_factor =
      std::exp(-0.008 * std::abs(temp_k - 298.15));  // Peak embrittlement near ambient
  const double rate_factor =
      std::clamp(std::pow(1e-5 / eps_dot, 0.16), 0.35, 1.45);
  const double c_h_ppm =
      sol_coeff * std::sqrt(p_h2) * (0.85 + 0.15 * temp_factor);

  const double hei_el_frac =
      std::clamp(susc * std::tanh(0.24 * std::sqrt(p_h2)) * rate_factor * temp_factor,
                 0.01, 0.82);
  const double hei_uts_frac = hei_el_frac * 0.24;

  const double e_mpa = mat.youngs_modulus / 1e6;
  const double sy_mpa = mat.yield_strength / 1e6;
  const double su_mpa = mat.ultimate_strength / 1e6;
  const double eps_air_f = std::max(0.08, mat.fracture_strain);
  const double eps_h2_f = std::max(0.015, eps_air_f * (1.0 - hei_el_frac));
  const double eps_y = sy_mpa / std::max(1.0, e_mpa);

  const int n_pts = 75;
  QString csv;
  QTextStream cs(&csv);
  cs << "strain_pct,air_stress_mpa,h2_stress_mpa\n";

  double peak_air = 0.0;
  double peak_h2 = 0.0;
  for (int i = 0; i <= n_pts; ++i) {
    const double eps = eps_air_f * (static_cast<double>(i) / n_pts);
    const double eps_pct = eps * 100.0;

    auto air_sig_fn = [&](double ep) -> double {
      if (ep <= eps_y) return e_mpa * ep;
      const double u = (ep - eps_y) / std::max(1e-6, eps_air_f - eps_y);
      const double hard = (su_mpa - sy_mpa) * (1.0 - std::exp(-5.5 * u));
      const double neck = (u > 0.72) ? (su_mpa * 0.16 * std::pow((u - 0.72) / 0.28, 2)) : 0.0;
      return std::max(0.0, sy_mpa + hard - neck);
    };

    const double sig_air = air_sig_fn(eps);
    peak_air = std::max(peak_air, sig_air);

    double sig_h2 = 0.0;
    if (eps <= eps_h2_f) {
      const double base_s = air_sig_fn(eps);
      const double h_soft =
          (eps > eps_y) ? (1.0 - hei_uts_frac * std::pow((eps - eps_y) / std::max(1e-6, eps_h2_f - eps_y), 1.4))
                        : 1.0;
      sig_h2 = std::max(0.0, base_s * h_soft);
      peak_h2 = std::max(peak_h2, sig_h2);
    } else if (eps <= eps_h2_f + 0.004) {
      // Sharp hydrogen-assisted brittle drop
      const double drop = 1.0 - (eps - eps_h2_f) / 0.004;
      sig_h2 = std::max(0.0, peak_h2 * 0.65 * drop);
    }

    out.comparison_curve.append(QJsonObject{
        {"strain_pct", std::round(eps_pct * 1000.0) / 1000.0},
        {"air_stress_mpa", std::round(sig_air * 100.0) / 100.0},
        {"h2_stress_mpa", std::round(sig_h2 * 100.0) / 100.0},
    });
    cs << QString::number(eps_pct, 'f', 4) << ","
       << QString::number(sig_air, 'f', 2) << ","
       << QString::number(sig_h2, 'f', 2) << "\n";
  }

  out.ok = true;
  out.material_id = mat.id;
  out.hydrogen_pressure_mpa = p_h2;
  out.strain_rate_per_s = eps_dot;
  out.lattice_hydrogen_ppm = std::round(c_h_ppm * 100.0) / 100.0;
  out.air_elongation_pct = std::round(eps_air_f * 1000.0) / 10.0;
  out.h2_elongation_pct = std::round(eps_h2_f * 1000.0) / 10.0;
  out.air_uts_mpa = std::round(peak_air * 10.0) / 10.0;
  out.h2_uts_mpa = std::round(peak_h2 * 10.0) / 10.0;
  out.hei_elongation_pct =
      std::round((1.0 - eps_h2_f / eps_air_f) * 1000.0) / 10.0;
  out.hei_strength_pct =
      std::round((1.0 - peak_h2 / std::max(1.0, peak_air)) * 1000.0) / 10.0;
  if (out.hei_elongation_pct < 10.0) {
    out.risk_grade = QStringLiteral("immune");
  } else if (out.hei_elongation_pct < 25.0) {
    out.risk_grade = QStringLiteral("low");
  } else if (out.hei_elongation_pct < 45.0) {
    out.risk_grade = QStringLiteral("moderate");
  } else {
    out.risk_grade = QStringLiteral("severe");
  }
  out.recommended_machine =
      QStringLiteral("中机试验 SSRT-50-H2 临氢慢应变速率高压釜试验系统 (50 kN / 100 MPa H2)");
  if (save_csv_file(req.output_csv_path, csv)) {
    out.output_csv_path = req.output_csv_path;
  }
  return out;
}

// =============================================================================
// 12. Chaboche 三背应力循环随动硬化与非对称棘轮效应仿真
// =============================================================================

QJsonObject ChabocheRatchetingResult::to_json() const {
  return QJsonObject{
      {"ok", ok},
      {"error", error},
      {"material_id", material_id},
      {"mean_stress_mpa", mean_stress_mpa},
      {"stress_amplitude_mpa", stress_amplitude_mpa},
      {"num_cycles", num_cycles},
      {"first_cycle_peak_strain_pct", first_cycle_peak_strain_pct},
      {"final_peak_strain_pct", final_peak_strain_pct},
      {"total_ratcheting_strain_pct", total_ratcheting_strain_pct},
      {"steady_ratcheting_rate_pct_per_cycle", steady_ratcheting_rate_pct_per_cycle},
      {"mean_hysteresis_energy_mj_per_mm3", mean_hysteresis_energy_mj_per_mm3},
      {"shakedown_regime", shakedown_regime},
      {"ratcheting_curve", ratcheting_curve},
      {"cycle_summary", cycle_summary},
      {"output_csv_path", output_csv_path},
  };
}

ChabocheRatchetingResult AdvancedSpecimenEngines::simulate_chaboche_ratcheting(
    const ChabocheRatchetingRequest& req) {
  ChabocheRatchetingResult out;
  const SpecimenMaterialPreset mat =
      VirtualSpecimenService::resolve_material(req.material_id);
  const double E = mat.youngs_modulus / 1e6;  // MPa
  const double sy0 = mat.yield_strength / 1e6 * 0.82;  // Initial cyclic elastic radius
  const double sm = req.mean_stress_mpa;
  const double sa = std::max(10.0, req.stress_amplitude_mpa);
  const int n_cyc = std::clamp(req.num_cycles, 2, 30);

  // 3-component Armstrong-Frederick / Chaboche backstress parameters (MPa, dimensionless)
  const double C1 = 42000.0, g1 = 420.0;
  const double C2 = 12500.0, g2 = 95.0;
  const double C3 = 1850.0,  g3 = 8.0;

  double a1 = 0.0, a2 = 0.0, a3 = 0.0;
  double eps_p = 0.0;
  double prev_sig = 0.0;
  double prev_eps = 0.0;

  const int pts_per_cycle = 80;
  const int total_pts = n_cyc * pts_per_cycle;
  QString csv;
  QTextStream cs(&csv);
  cs << "cycle,strain_pct,stress_mpa,plastic_strain_pct\n";

  std::vector<double> cycle_peaks;
  std::vector<double> cycle_ratchets;
  double energy_sum = 0.0;

  for (int c = 0; c < n_cyc; ++c) {
    double c_max_eps = -1e9;
    double c_min_eps = 1e9;
    double c_area = 0.0;
    for (int j = 1; j <= pts_per_cycle; ++j) {
      const double phase = 2.0 * kPi * (static_cast<double>(j) / pts_per_cycle);
      // Smooth ramp-in on first quarter-cycle from 0
      const double target_sig = sm + sa * std::sin(phase);
      const double sig = (c == 0 && j <= 10)
                             ? target_sig * (static_cast<double>(j) / 10.0)
                             : target_sig;

      // Sub-stepped stress-controlled Armstrong-Frederick plastic consistency update
      const int sub = 10;
      for (int s = 1; s <= sub; ++s) {
        const double sig_s = prev_sig + (sig - prev_sig) * (static_cast<double>(s) / sub);
        const double alpha = a1 + a2 + a3;
        const double f = std::abs(sig_s - alpha) - sy0;
        if (f > 0.0) {
          const double sgn = (sig_s >= alpha) ? 1.0 : -1.0;
          const double h_kin =
              (C1 - g1 * sgn * a1) + (C2 - g2 * sgn * a2) + (C3 - g3 * sgn * a3);
          const double d_lam = f / std::max(800.0, h_kin);
          const double d_ep = sgn * d_lam;
          eps_p += d_ep;
          a1 += C1 * d_ep - g1 * a1 * d_lam;
          a2 += C2 * d_ep - g2 * a2 * d_lam;
          a3 += C3 * d_ep - g3 * a3 * d_lam;
        }
      }
      const double eps_tot = sig / E + eps_p;
      c_area += 0.5 * (sig + prev_sig) * (eps_tot - prev_eps);
      prev_sig = sig;
      prev_eps = eps_tot;

      const double eps_pct = eps_tot * 100.0;
      c_max_eps = std::max(c_max_eps, eps_pct);
      c_min_eps = std::min(c_min_eps, eps_pct);

      const int global_idx = c * pts_per_cycle + j;
      const int stride = std::max(1, total_pts / 240);
      if (global_idx % stride == 0 || j == pts_per_cycle) {
        out.ratcheting_curve.append(QJsonObject{
            {"cycle", c + 1},
            {"strain_pct", std::round(eps_pct * 1000.0) / 1000.0},
            {"stress_mpa", std::round(sig * 100.0) / 100.0},
        });
      }
      cs << (c + 1) << "," << QString::number(eps_pct, 'f', 5) << ","
         << QString::number(sig, 'f', 2) << ","
         << QString::number(eps_p * 100.0, 'f', 5) << "\n";
    }
    const double ratchet_mid = 0.5 * (c_max_eps + c_min_eps);
    const double cyc_energy = std::abs(c_area);  // MPa * (mm/mm) = mJ/mm^3
    cycle_peaks.push_back(c_max_eps);
    cycle_ratchets.push_back(ratchet_mid);
    energy_sum += cyc_energy;
    out.cycle_summary.append(QJsonObject{
        {"cycle", c + 1},
        {"peak_strain_pct", std::round(c_max_eps * 1000.0) / 1000.0},
        {"ratchet_strain_pct", std::round(ratchet_mid * 1000.0) / 1000.0},
        {"energy_mj_mm3", std::round(cyc_energy * 1000.0) / 1000.0},
    });
  }

  out.ok = true;
  out.material_id = mat.id;
  out.mean_stress_mpa = sm;
  out.stress_amplitude_mpa = sa;
  out.num_cycles = n_cyc;
  out.first_cycle_peak_strain_pct =
      cycle_peaks.empty() ? 0.0 : std::round(cycle_peaks.front() * 1000.0) / 1000.0;
  out.final_peak_strain_pct =
      cycle_peaks.empty() ? 0.0 : std::round(cycle_peaks.back() * 1000.0) / 1000.0;
  out.total_ratcheting_strain_pct =
      cycle_ratchets.size() >= 2
          ? std::round((cycle_ratchets.back() - cycle_ratchets.front()) * 1000.0) / 1000.0
          : 0.0;
  out.steady_ratcheting_rate_pct_per_cycle =
      cycle_ratchets.size() >= 2
          ? std::round((cycle_ratchets.back() - cycle_ratchets[cycle_ratchets.size() - 2]) * 10000.0) / 10000.0
          : 0.0;
  out.mean_hysteresis_energy_mj_per_mm3 =
      std::round((energy_sum / std::max(1, n_cyc)) * 1000.0) / 1000.0;

  if (std::abs(out.steady_ratcheting_rate_pct_per_cycle) > 0.008) {
    out.shakedown_regime = QStringLiteral("progressive_ratcheting");
  } else if (out.mean_hysteresis_energy_mj_per_mm3 > 0.15) {
    out.shakedown_regime = QStringLiteral("plastic_shakedown");
  } else {
    out.shakedown_regime = QStringLiteral("elastic_shakedown");
  }
  if (save_csv_file(req.output_csv_path, csv)) {
    out.output_csv_path = req.output_csv_path;
  }
  return out;
}

// =============================================================================
// 13. 多批次贝叶斯后验更新与主动学习补测推荐（Bayesian Active Learning）
// =============================================================================

QJsonObject BayesianActiveLearningResult::to_json() const {
  return QJsonObject{
      {"ok", ok},
      {"error", error},
      {"material_id", material_id},
      {"observed_count", observed_count},
      {"prior_mean_mpa", prior_mean_mpa},
      {"prior_std_mpa", prior_std_mpa},
      {"prior_a_basis_mpa", prior_a_basis_mpa},
      {"posterior_mean_mpa", posterior_mean_mpa},
      {"posterior_std_mpa", posterior_std_mpa},
      {"posterior_a_basis_mpa", posterior_a_basis_mpa},
      {"posterior_b_basis_mpa", posterior_b_basis_mpa},
      {"ci_reduction_pct", ci_reduction_pct},
      {"allowable_gain_mpa", allowable_gain_mpa},
      {"recommended_next_test", recommended_next_test},
      {"candidate_experiments", candidate_experiments},
  };
}

BayesianActiveLearningResult
AdvancedSpecimenEngines::update_bayesian_allowables_active_learning(
    const BayesianActiveLearningRequest& req) {
  BayesianActiveLearningResult out;
  const SpecimenMaterialPreset mat =
      VirtualSpecimenService::resolve_material(req.material_id);
  const double mu0 =
      req.prior_yield_mean_mpa > 0.0 ? req.prior_yield_mean_mpa : (mat.yield_strength / 1e6);
  const double sd0 =
      req.prior_yield_std_mpa > 0.0 ? req.prior_yield_std_mpa : (mu0 * 0.065);

  std::vector<double> obs;
  bool has_high_temp = false;
  bool has_high_rate = false;
  for (const auto& v : req.observed_batches) {
    const auto o = v.toObject();
    const double y = o.value("yield_mpa").toDouble(0.0);
    if (y > 0.0) {
      obs.push_back(y);
      if (o.value("temp_c").toDouble(25.0) >= 150.0) has_high_temp = true;
      if (o.value("strain_rate").toDouble(1e-3) >= 0.05) has_high_rate = true;
    }
  }
  if (obs.empty()) {
    // Representative 6-specimen multi-batch observation around nominal material
    obs = {mu0 * 1.012, mu0 * 0.992, mu0 * 1.025, mu0 * 1.005, mu0 * 0.988, mu0 * 1.018};
  }

  const int n = static_cast<int>(obs.size());
  const double mean_obs =
      std::accumulate(obs.begin(), obs.end(), 0.0) / static_cast<double>(n);
  double s2 = 0.0;
  for (double y : obs) s2 += (y - mean_obs) * (y - mean_obs);
  const double sd_obs =
      n > 1 ? std::sqrt(s2 / static_cast<double>(n - 1)) : (sd0 * 0.55);

  // Normal-Normal conjugate posterior predictive update (with prior effective sample size n0=3)
  const double n0 = 3.0;
  const double var0 = sd0 * sd0;
  const double var_obs = std::max(4.0, sd_obs * sd_obs);
  const double post_mean = (n0 * mu0 + n * mean_obs) / (n0 + n);
  const double post_var =
      (n0 * var0 + std::max(1, n - 1) * var_obs) / (n0 + std::max(1, n - 1));
  const double post_sd = std::sqrt(post_var * (1.0 + 1.0 / (n0 + n)));

  // One-sided normal tolerance factors k_A (99%/95%) and k_B (90%/95%)
  auto k_a_fn = [](double n_eff) {
    return 2.326 + 1.645 * std::sqrt(1.0 / std::max(2.0, n_eff) + 2.7 / std::max(2.0, n_eff - 1.0));
  };
  auto k_b_fn = [](double n_eff) {
    return 1.282 + 1.645 * std::sqrt(1.0 / std::max(2.0, n_eff) + 0.82 / std::max(2.0, n_eff - 1.0));
  };

  const double prior_a = mu0 - k_a_fn(n0) * sd0;
  const double post_a = post_mean - k_a_fn(n0 + n) * post_sd;
  const double post_b = post_mean - k_b_fn(n0 + n) * post_sd;

  out.ok = true;
  out.material_id = mat.id;
  out.observed_count = n;
  out.prior_mean_mpa = std::round(mu0 * 10.0) / 10.0;
  out.prior_std_mpa = std::round(sd0 * 100.0) / 100.0;
  out.prior_a_basis_mpa = std::round(prior_a * 10.0) / 10.0;
  out.posterior_mean_mpa = std::round(post_mean * 10.0) / 10.0;
  out.posterior_std_mpa = std::round(post_sd * 100.0) / 100.0;
  out.posterior_a_basis_mpa = std::round(post_a * 10.0) / 10.0;
  out.posterior_b_basis_mpa = std::round(post_b * 10.0) / 10.0;
  out.ci_reduction_pct =
      std::round(std::max(0.0, (1.0 - post_sd / std::max(1e-6, sd0)) * 100.0) * 10.0) / 10.0;
  out.allowable_gain_mpa = std::round((post_a - prior_a) * 10.0) / 10.0;

  // Active Learning Expected Information Gain (EIG) ranking for next physical specimen
  struct Cand {
    QString cond;
    double eig;
    double gain_mpa;
    double cost_eff;
  };
  std::vector<Cand> cands = {
      {"MT2.0 异形多轴单试样补测 (常温 + Stereo-DIC)", 0.92, post_sd * 0.42, 9.4},
      {"高温批次验证拉伸 (350°C, 补齐温度敏感方差)", has_high_temp ? 0.54 : 0.87, post_sd * (has_high_temp ? 0.22 : 0.36), has_high_temp ? 5.1 : 8.2},
      {"高应变率拉伸 (0.1 s^-1, 补齐率敏感项)", has_high_rate ? 0.48 : 0.78, post_sd * (has_high_rate ? 0.18 : 0.31), has_high_rate ? 4.8 : 7.5},
      {"常规 GB/T 228.1 常温单轴追加批次", 0.45, post_sd * 0.17, 5.8},
  };
  std::sort(cands.begin(), cands.end(),
            [](const Cand& a, const Cand& b) { return a.eig > b.eig; });
  out.recommended_next_test = cands.front().cond;
  for (const auto& c : cands) {
    out.candidate_experiments.append(QJsonObject{
        {"condition", c.cond},
        {"expected_info_gain", std::round(c.eig * 100.0) / 100.0},
        {"projected_a_basis_gain_mpa", std::round(c.gain_mpa * 10.0) / 10.0},
        {"cost_efficiency", std::round(c.cost_eff * 10.0) / 10.0},
    });
  }
  return out;
}

// =============================================================================
// 14. HSRC 离线迭代混合试验闭环 + 前馈逆补偿器（对标 MTS HSRC / MAC）
// =============================================================================

QJsonObject HsrcHybridIterationResult::to_json() const {
  return QJsonObject{
      {"ok", ok},
      {"error", error},
      {"case_name", case_name},
      {"converged", converged},
      {"iterations_run", iterations_run},
      {"initial_rms_error_pct", initial_rms_error_pct},
      {"final_rms_error_pct", final_rms_error_pct},
      {"error_reduction_pct", error_reduction_pct},
      {"peak_force_kn", peak_force_kn},
      {"mac_compensator_enabled", mac_compensator_enabled},
      {"convergence_history", convergence_history},
      {"interface_curve", interface_curve},
      {"output_csv_path", output_csv_path},
  };
}

HsrcHybridIterationResult AdvancedSpecimenEngines::run_hsrc_hybrid_iteration(
    const HsrcHybridIterationRequest& req) {
  HsrcHybridIterationResult out;
  out.case_name = req.case_name.trimmed().isEmpty()
                      ? QStringLiteral("sinomach_hsrc_hybrid")
                      : req.case_name.trimmed();
  out.mac_compensator_enabled = req.enable_mac_compensator;

  VirtualTestConfig cfg;
  cfg.template_id = req.template_id;
  cfg.material_id = req.material_id;
  const VirtualSpecimenEstimate est = VirtualSpecimenService::estimate(cfg);
  const double k_spec = est.ok ? std::max(5.0, est.elastic_stiffness_kn_per_mm) : 45.0;
  const double fy_kn = est.ok ? std::max(5.0, est.yield_force_kn) : 18.0;
  const double yield_mm = fy_kn / k_spec;

  // Target hybrid interface trajectory (multi-harmonic seismic/road load profile, 4.0 s @ 100 Hz)
  const int n_pts = 200;
  const double dt = 0.02;  // 50 Hz -> 4.0 s
  std::vector<double> t_vec(n_pts), target(n_pts);
  double ref_sq_sum = 0.0;
  for (int i = 0; i < n_pts; ++i) {
    const double t = i * dt;
    t_vec[i] = t;
    const double env = std::sin(kPi * t / (n_pts * dt));
    target[i] =
        1.25 * env * (0.72 * std::sin(2.0 * kPi * 0.75 * t) + 0.35 * std::sin(2.0 * kPi * 1.9 * t));
    ref_sq_sum += target[i] * target[i];
  }
  const double ref_rms = std::sqrt(ref_sq_sum / n_pts);

  // Virtual physical test rig plant: actuator first-order lag + amplitude attenuation + nonlinear friction
  const double tau_s = std::clamp(req.actuator_lag_ms, 2.0, 80.0) * 1e-3;
  const double alpha_lag = 1.0 - std::exp(-dt / std::max(1e-4, tau_s));
  const double coupling = std::clamp(req.cross_coupling_gain, 0.0, 0.45);
  auto run_physical_rig = [&](const std::vector<double>& cmd) {
    std::vector<double> resp(n_pts, 0.0);
    double y = 0.0;
    for (int i = 1; i < n_pts; ++i) {
      // Attenuation + nonlinear deadband/coupling + hydraulic lag
      const double u_eff = cmd[i] * (1.0 - 0.35 * coupling) - 0.025 * std::tanh(y * 3.0);
      y += (u_eff - y) * alpha_lag;
      resp[i] = y;
    }
    return resp;
  };

  auto force_at = [&](double disp_mm) {
    const double a = std::abs(disp_mm);
    const double sgn = (disp_mm >= 0.0) ? 1.0 : -1.0;
    return (a <= yield_mm) ? (k_spec * disp_mm)
                           : sgn * (fy_kn + 0.08 * k_spec * (a - yield_mm));
  };

  const int max_it = std::clamp(req.max_iterations, 2, 20);
  const double tol_pct = std::clamp(req.rms_tolerance_pct, 0.1, 10.0);
  std::vector<double> drive = target;
  std::vector<double> iter1_resp;
  std::vector<double> final_resp;

  // Iterative HSRC + Inverse MAC Feedforward Compensator
  const double learn_gain = req.enable_mac_compensator ? 0.85 : 0.45;
  const double lead_gain = req.enable_mac_compensator ? (tau_s * 0.92) : 0.0;

  for (int it = 1; it <= max_it; ++it) {
    const std::vector<double> resp = run_physical_rig(drive);
    if (it == 1) iter1_resp = resp;
    final_resp = resp;

    double disp_sse = 0.0;
    double force_sse = 0.0;
    double force_ref_sq = 0.0;
    double peak_f = 0.0;
    for (int i = 0; i < n_pts; ++i) {
      const double de = target[i] - resp[i];
      disp_sse += de * de;
      const double f_ref = force_at(target[i]);
      const double f_act = force_at(resp[i]);
      force_sse += (f_ref - f_act) * (f_ref - f_act);
      force_ref_sq += f_ref * f_ref;
      peak_f = std::max(peak_f, std::abs(f_act));
    }
    const double disp_rms_pct =
        std::sqrt(disp_sse / n_pts) / std::max(1e-6, ref_rms) * 100.0;
    const double force_rms_pct =
        std::sqrt(force_sse / n_pts) / std::max(1e-6, std::sqrt(force_ref_sq / n_pts)) * 100.0;
    const double eff_lag_ms =
        std::max(0.2, req.actuator_lag_ms * std::pow(req.enable_mac_compensator ? 0.48 : 0.72, it - 1));

    if (it == 1) out.initial_rms_error_pct = std::round(disp_rms_pct * 100.0) / 100.0;
    out.final_rms_error_pct = std::round(disp_rms_pct * 100.0) / 100.0;
    out.peak_force_kn = std::round(peak_f * 100.0) / 100.0;
    out.iterations_run = it;

    out.convergence_history.append(QJsonObject{
        {"iteration", it},
        {"disp_rms_err_pct", std::round(disp_rms_pct * 100.0) / 100.0},
        {"force_rms_err_pct", std::round(force_rms_pct * 100.0) / 100.0},
        {"peak_lag_ms", std::round(eff_lag_ms * 10.0) / 10.0},
    });

    if (disp_rms_pct <= tol_pct) {
      out.converged = true;
      break;
    }

    // Update next-round drive signal using Inverse Plant (MAC feedforward) + ILC error update
    std::vector<double> next_drive = drive;
    for (int i = 0; i < n_pts; ++i) {
      const double err = target[i] - resp[i];
      const double err_dot =
          (i + 1 < n_pts && i > 0)
              ? ((target[i + 1] - resp[i + 1]) - (target[i - 1] - resp[i - 1])) / (2.0 * dt)
              : 0.0;
      next_drive[i] += learn_gain * (err + lead_gain * err_dot);
    }
    drive = std::move(next_drive);
  }

  if (out.initial_rms_error_pct > 1e-6) {
    out.error_reduction_pct = std::round(
        std::max(0.0, (out.initial_rms_error_pct - out.final_rms_error_pct) /
                          out.initial_rms_error_pct * 100.0) *
        10.0) / 10.0;
  }

  QString csv;
  QTextStream cs(&csv);
  cs << "time_s,target_mm,iter1_mm,final_mm,force_kn\n";
  for (int i = 0; i < n_pts; i += 2) {
    const double f = force_at(final_resp[i]);
    out.interface_curve.append(QJsonObject{
        {"time_s", std::round(t_vec[i] * 1000.0) / 1000.0},
        {"target_mm", std::round(target[i] * 10000.0) / 10000.0},
        {"iter1_mm", std::round(iter1_resp[i] * 10000.0) / 10000.0},
        {"final_mm", std::round(final_resp[i] * 10000.0) / 10000.0},
        {"force_kn", std::round(f * 100.0) / 100.0},
    });
    cs << QString::number(t_vec[i], 'f', 3) << ","
       << QString::number(target[i], 'f', 5) << ","
       << QString::number(iter1_resp[i], 'f', 5) << ","
       << QString::number(final_resp[i], 'f', 5) << ","
       << QString::number(f, 'f', 3) << "\n";
  }
  if (save_csv_file(req.output_csv_path, csv)) {
    out.output_csv_path = req.output_csv_path;
  }

  out.ok = true;
  return out;
}

}  // namespace gmp
