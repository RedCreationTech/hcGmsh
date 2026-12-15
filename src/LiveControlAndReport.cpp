#include "gmp/AdvancedSpecimenEngines.h"

#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QTextStream>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace gmp {

namespace {

bool save_text(const QString& path, const QString& content, QString* error) {
  QDir().mkpath(QFileInfo(path).absolutePath());
  QSaveFile f(path);
  if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
    if (error) *error = QStringLiteral("Cannot open file for writing: %1").arg(path);
    return false;
  }
  f.write(content.toUtf8());
  if (!f.commit()) {
    if (error) *error = QStringLiteral("Cannot commit file: %1").arg(path);
    return false;
  }
  return true;
}

QString html_escape(const QString& in) {
  QString s = in;
  s.replace('&', "&amp;");
  s.replace('<', "&lt;");
  s.replace('>', "&gt;");
  s.replace('"', "&quot;");
  return s;
}

bool http_json_call(const QString& method, const QString& url_str,
                    const QJsonObject& body, int timeout_ms,
                    QJsonObject* resp_out, QString* err_out) {
  QNetworkAccessManager nam;
  nam.setTransferTimeout(timeout_ms);
  QNetworkRequest req{QUrl(url_str)};
  req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
  QNetworkReply* reply = nullptr;
  if (method == QLatin1String("GET")) {
    reply = nam.get(req);
  } else {
    reply = nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
  }
  QEventLoop loop;
  QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  QTimer::singleShot(timeout_ms + 500, &loop, &QEventLoop::quit);
  loop.exec();
  if (!reply->isFinished() || reply->error() != QNetworkReply::NoError) {
    if (err_out) {
      *err_out = reply->isFinished() ? reply->errorString()
                                     : QStringLiteral("HTTP request timed out");
    }
    reply->deleteLater();
    return false;
  }
  const QByteArray raw = reply->readAll();
  reply->deleteLater();
  if (resp_out) {
    const QJsonDocument doc = QJsonDocument::fromJson(raw);
    *resp_out = doc.isObject() ? doc.object()
                               : QJsonObject{{"raw", QString::fromUtf8(raw)}};
  }
  return true;
}

// 绘制高质量内联 SVG 载荷-位移 / 应力-应变叠加曲线（支持仿真与实测双曲线）
QString render_curve_svg(const QJsonArray& primary_pts,
                         const QJsonArray& secondary_pts,
                         const QString& x_key, const QString& y_key,
                         const QString& x_label, const QString& y_label,
                         const QString& primary_label,
                         const QString& secondary_label) {
  if (primary_pts.isEmpty() && secondary_pts.isEmpty()) return QString();

  double xmin = 1e30, xmax = -1e30, ymin = 1e30, ymax = -1e30;
  auto scan = [&](const QJsonArray& arr) {
    for (const auto& v : arr) {
      const auto o = v.toObject();
      const double x = o.value(x_key).toDouble();
      const double y = o.value(y_key).toDouble();
      xmin = std::min(xmin, x);
      xmax = std::max(xmax, x);
      ymin = std::min(ymin, y);
      ymax = std::max(ymax, y);
    }
  };
  scan(primary_pts);
  scan(secondary_pts);
  if (xmax <= xmin) xmax = xmin + 1.0;
  if (ymax <= ymin) ymax = ymin + 1.0;
  ymin = std::min(0.0, ymin);
  ymax *= 1.08;

  const double W = 560.0, H = 290.0;
  const double padL = 62.0, padR = 24.0, padT = 24.0, padB = 46.0;
  const double plotW = W - padL - padR;
  const double plotH = H - padT - padB;
  auto sx = [&](double x) { return padL + (x - xmin) / (xmax - xmin) * plotW; };
  auto sy = [&](double y) { return padT + plotH - (y - ymin) / (ymax - ymin) * plotH; };

  auto polyline_pts = [&](const QJsonArray& arr) {
    QStringList pts;
    for (const auto& v : arr) {
      const auto o = v.toObject();
      pts << QString("%1,%2")
                 .arg(sx(o.value(x_key).toDouble()), 0, 'f', 1)
                 .arg(sy(o.value(y_key).toDouble()), 0, 'f', 1);
    }
    return pts.join(' ');
  };

  QString svg;
  QTextStream out(&svg);
  out << "<svg viewBox=\"0 0 560 290\" width=\"100%\" style=\"background:#ffffff;border:1px solid #e2e8f0;border-radius:8px;\">\n";
  // 网格线与刻度
  for (int i = 0; i <= 4; ++i) {
    const double frac = static_cast<double>(i) / 4.0;
    const double yv = ymin + frac * (ymax - ymin);
    const double py = sy(yv);
    out << "<line x1=\"" << padL << "\" y1=\"" << py << "\" x2=\"" << (W - padR)
        << "\" y2=\"" << py << "\" stroke=\"#edf2f7\" stroke-width=\"1\"/>\n";
    out << "<text x=\"" << (padL - 8) << "\" y=\"" << (py + 4)
        << "\" text-anchor=\"end\" font-size=\"11\" fill=\"#64748b\">"
        << QString::number(yv, 'f', 1) << "</text>\n";
    const double xv = xmin + frac * (xmax - xmin);
    const double px = sx(xv);
    out << "<line x1=\"" << px << "\" y1=\"" << padT << "\" x2=\"" << px
        << "\" y2=\"" << (H - padB) << "\" stroke=\"#edf2f7\" stroke-width=\"1\"/>\n";
    out << "<text x=\"" << px << "\" y=\"" << (H - padB + 16)
        << "\" text-anchor=\"middle\" font-size=\"11\" fill=\"#64748b\">"
        << QString::number(xv, 'f', 2) << "</text>\n";
  }
  // 坐标轴
  out << "<line x1=\"" << padL << "\" y1=\"" << (H - padB) << "\" x2=\""
      << (W - padR) << "\" y2=\"" << (H - padB)
      << "\" stroke=\"#334155\" stroke-width=\"1.5\"/>\n";
  out << "<line x1=\"" << padL << "\" y1=\"" << padT << "\" x2=\"" << padL
      << "\" y2=\"" << (H - padB)
      << "\" stroke=\"#334155\" stroke-width=\"1.5\"/>\n";

  if (!secondary_pts.isEmpty()) {
    out << "<polyline fill=\"none\" stroke=\"#f97316\" stroke-width=\"2.2\" stroke-dasharray=\"6,4\" points=\""
        << polyline_pts(secondary_pts) << "\"/>\n";
  }
  if (!primary_pts.isEmpty()) {
    out << "<polyline fill=\"none\" stroke=\"#0284c7\" stroke-width=\"2.6\" points=\""
        << polyline_pts(primary_pts) << "\"/>\n";
  }

  // 轴标题与图例
  out << "<text x=\"" << (padL + plotW * 0.5) << "\" y=\"" << (H - 8)
      << "\" text-anchor=\"middle\" font-size=\"12\" font-weight=\"600\" fill=\"#1e293b\">"
      << html_escape(x_label) << "</text>\n";
  out << "<text x=\"16\" y=\"" << (padT + plotH * 0.5)
      << "\" text-anchor=\"middle\" font-size=\"12\" font-weight=\"600\" fill=\"#1e293b\" "
         "transform=\"rotate(-90 16 " << (padT + plotH * 0.5) << ")\">"
      << html_escape(y_label) << "</text>\n";

  // 右上角图例
  out << "<rect x=\"" << (W - padR - 175) << "\" y=\"" << (padT + 6)
      << "\" width=\"168\" height=\"" << (secondary_pts.isEmpty() ? 24 : 44)
      << "\" rx=\"4\" fill=\"#f8fafc\" stroke=\"#e2e8f0\"/>\n";
  out << "<line x1=\"" << (W - padR - 165) << "\" y1=\"" << (padT + 18)
      << "\" x2=\"" << (W - padR - 140) << "\" y2=\"" << (padT + 18)
      << "\" stroke=\"#0284c7\" stroke-width=\"2.6\"/>\n";
  out << "<text x=\"" << (W - padR - 134) << "\" y=\"" << (padT + 22)
      << "\" font-size=\"11\" fill=\"#0f172a\">" << html_escape(primary_label)
      << "</text>\n";
  if (!secondary_pts.isEmpty()) {
    out << "<line x1=\"" << (W - padR - 165) << "\" y1=\"" << (padT + 38)
        << "\" x2=\"" << (W - padR - 140) << "\" y2=\"" << (padT + 38)
        << "\" stroke=\"#f97316\" stroke-width=\"2.2\" stroke-dasharray=\"5,3\"/>\n";
    out << "<text x=\"" << (W - padR - 134) << "\" y=\"" << (padT + 42)
        << "\" font-size=\"11\" fill=\"#0f172a\">" << html_escape(secondary_label)
        << "</text>\n";
  }
  out << "</svg>\n";
  return svg;
}

// 绘制虚拟许用值载荷概率直方图 + A-basis / B-basis 垂线 SVG
QString render_allowables_svg(const QJsonObject& allowables) {
  const QJsonArray hist = allowables.value("force_histogram").toArray();
  if (hist.isEmpty()) return QString();

  int max_c = 1;
  double lo = hist.first().toObject().value("bin_low_kn").toDouble();
  double hi = hist.last().toObject().value("bin_high_kn").toDouble();
  for (const auto& v : hist) {
    max_c = std::max(max_c, v.toObject().value("count").toInt());
  }
  if (hi <= lo) hi = lo + 1.0;

  const double W = 560.0, H = 240.0;
  const double padL = 50.0, padR = 20.0, padT = 26.0, padB = 40.0;
  const double plotW = W - padL - padR;
  const double plotH = H - padT - padB;
  auto sx = [&](double x) {
    return padL + std::clamp((x - lo) / (hi - lo), 0.0, 1.0) * plotW;
  };

  QString svg;
  QTextStream out(&svg);
  out << "<svg viewBox=\"0 0 560 240\" width=\"100%\" style=\"background:#ffffff;border:1px solid #e2e8f0;border-radius:8px;\">\n";
  const double barW = plotW / static_cast<double>(hist.size());
  for (int i = 0; i < hist.size(); ++i) {
    const int c = hist[i].toObject().value("count").toInt();
    const double bh = (static_cast<double>(c) / max_c) * plotH;
    out << "<rect x=\"" << (padL + i * barW + 2.0) << "\" y=\""
        << (padT + plotH - bh) << "\" width=\"" << std::max(4.0, barW - 4.0)
        << "\" height=\"" << bh << "\" fill=\"#93c5fd\" stroke=\"#2563eb\" stroke-width=\"1\"/>\n";
  }

  const double b_kn = allowables.value("peak_force_b_basis_kn").toDouble();
  const double a_kn = allowables.value("peak_force_a_basis_kn").toDouble();
  const double xb = sx(b_kn);
  const double xa = sx(a_kn);
  out << "<line x1=\"" << xb << "\" y1=\"" << padT << "\" x2=\"" << xb
      << "\" y2=\"" << (H - padB)
      << "\" stroke=\"#d97706\" stroke-width=\"2.2\" stroke-dasharray=\"5,3\"/>\n";
  out << "<text x=\"" << (xb + 4) << "\" y=\"" << (padT + 14)
      << "\" font-size=\"11\" font-weight=\"600\" fill=\"#b45309\">B-basis: "
      << QString::number(b_kn, 'f', 1) << " kN</text>\n";
  out << "<line x1=\"" << xa << "\" y1=\"" << padT << "\" x2=\"" << xa
      << "\" y2=\"" << (H - padB)
      << "\" stroke=\"#dc2626\" stroke-width=\"2.2\"/>\n";
  out << "<text x=\"" << (xa + 4) << "\" y=\"" << (padT + 30)
      << "\" font-size=\"11\" font-weight=\"600\" fill=\"#b91c1c\">A-basis: "
      << QString::number(a_kn, 'f', 1) << " kN</text>\n";

  out << "<line x1=\"" << padL << "\" y1=\"" << (H - padB) << "\" x2=\""
      << (W - padR) << "\" y2=\"" << (H - padB)
      << "\" stroke=\"#334155\" stroke-width=\"1.5\"/>\n";
  out << "<text x=\"" << (padL + plotW * 0.5) << "\" y=\"" << (H - 8)
      << "\" text-anchor=\"middle\" font-size=\"12\" font-weight=\"600\" fill=\"#1e293b\">"
      << "Peak Bearing Force Distribution (kN) - Monte Carlo Virtual Allowables</text>\n";
  out << "</svg>\n";
  return svg;
}

// 绘制试验机机架柔度补偿对比 SVG（横梁实测虚线 vs 柔度补偿实线）
QString render_compliance_svg(const QJsonObject& comp) {
  const QJsonArray pts = comp.value("comparison_curve").toArray();
  if (pts.size() < 2) return QString();
  double xmax = 1e-9, ymax = 1e-9;
  for (const auto& v : pts) {
    const auto o = v.toObject();
    xmax = std::max(xmax, std::max(o.value("crosshead_disp_mm").toDouble(),
                                   o.value("corrected_disp_mm").toDouble()));
    ymax = std::max(ymax, o.value("force_kn").toDouble());
  }
  const double W = 560.0, H = 240.0;
  const double padL = 56.0, padR = 20.0, padT = 26.0, padB = 40.0;
  const double pW = W - padL - padR, pH = H - padT - padB;
  auto sx = [&](double x) { return padL + std::clamp(x / xmax, 0.0, 1.0) * pW; };
  auto sy = [&](double y) { return padT + pH - std::clamp(y / ymax, 0.0, 1.0) * pH; };

  QString poly_raw, poly_corr;
  for (const auto& v : pts) {
    const auto o = v.toObject();
    const double f = o.value("force_kn").toDouble();
    poly_raw += QString("%1,%2 ").arg(sx(o.value("crosshead_disp_mm").toDouble()), 0, 'f', 1).arg(sy(f), 0, 'f', 1);
    poly_corr += QString("%1,%2 ").arg(sx(o.value("corrected_disp_mm").toDouble()), 0, 'f', 1).arg(sy(f), 0, 'f', 1);
  }
  QString svg;
  QTextStream out(&svg);
  out << "<svg viewBox=\"0 0 560 240\" width=\"100%\" style=\"background:#ffffff;border:1px solid #e2e8f0;border-radius:8px;\">\n";
  out << "<line x1=\"" << padL << "\" y1=\"" << (H - padB) << "\" x2=\"" << (W - padR) << "\" y2=\"" << (H - padB) << "\" stroke=\"#334155\" stroke-width=\"1.5\"/>\n";
  out << "<line x1=\"" << padL << "\" y1=\"" << padT << "\" x2=\"" << padL << "\" y2=\"" << (H - padB) << "\" stroke=\"#334155\" stroke-width=\"1.5\"/>\n";
  out << "<polyline fill=\"none\" stroke=\"#d97706\" stroke-width=\"2.2\" stroke-dasharray=\"6,4\" points=\"" << poly_raw << "\"/>\n";
  out << "<polyline fill=\"none\" stroke=\"#0284c7\" stroke-width=\"2.6\" points=\"" << poly_corr << "\"/>\n";
  out << "<text x=\"" << (padL + 10) << "\" y=\"" << (padT + 14) << "\" font-size=\"11\" font-weight=\"600\" fill=\"#0369a1\">— True Specimen (E="
      << QString::number(comp.value("corrected_modulus_gpa").toDouble(), 'f', 1) << " GPa)</text>\n";
  out << "<text x=\"" << (padL + 10) << "\" y=\"" << (padT + 30) << "\" font-size=\"11\" font-weight=\"600\" fill=\"#b45309\">-- Crosshead Raw (E="
      << QString::number(comp.value("apparent_modulus_gpa").toDouble(), 'f', 1) << " GPa, Err "
      << QString::number(comp.value("modulus_error_pct").toDouble(), 'f', 1) << "%)</text>\n";
  out << "<text x=\"" << (padL + pW * 0.5) << "\" y=\"" << (H - 8)
      << "\" text-anchor=\"middle\" font-size=\"12\" font-weight=\"600\" fill=\"#1e293b\">"
      << "Load-Frame Compliance Correction (K_frame="
      << QString::number(comp.value("frame_stiffness_kn_per_mm").toDouble(), 'f', 0)
      << " kN/mm, Max Frame Defl="
      << QString::number(comp.value("max_frame_deflection_mm").toDouble(), 'f', 3) << " mm)</text>\n";
  out << "</svg>\n";
  return svg;
}

// 绘制低周疲劳四象限应力-应变滞回环 SVG
QString render_hysteresis_svg(const QJsonObject& lcf) {
  const QJsonArray pts = lcf.value("hysteresis_loop").toArray();
  if (pts.size() < 4) return QString();
  double xmin = 1e9, xmax = -1e9, ymin = 1e9, ymax = -1e9;
  for (const auto& v : pts) {
    const auto o = v.toObject();
    const double x = o.value("strain_pct").toDouble();
    const double y = o.value("stress_mpa").toDouble();
    xmin = std::min(xmin, x); xmax = std::max(xmax, x);
    ymin = std::min(ymin, y); ymax = std::max(ymax, y);
  }
  const double dx = std::max(1e-6, xmax - xmin) * 1.15;
  const double dy = std::max(1e-6, ymax - ymin) * 1.15;
  const double cx = 0.5 * (xmin + xmax), cy = 0.5 * (ymin + ymax);
  xmin = cx - 0.5 * dx; xmax = cx + 0.5 * dx;
  ymin = cy - 0.5 * dy; ymax = cy + 0.5 * dy;

  const double W = 560.0, H = 260.0;
  const double padL = 56.0, padR = 20.0, padT = 26.0, padB = 40.0;
  const double pW = W - padL - padR, pH = H - padT - padB;
  auto sx = [&](double x) { return padL + (x - xmin) / (xmax - xmin) * pW; };
  auto sy = [&](double y) { return padT + pH - (y - ymin) / (ymax - ymin) * pH; };

  QString poly;
  for (const auto& v : pts) {
    const auto o = v.toObject();
    poly += QString("%1,%2 ").arg(sx(o.value("strain_pct").toDouble()), 0, 'f', 1)
                             .arg(sy(o.value("stress_mpa").toDouble()), 0, 'f', 1);
  }
  QString svg;
  QTextStream out(&svg);
  out << "<svg viewBox=\"0 0 560 260\" width=\"100%\" style=\"background:#ffffff;border:1px solid #e2e8f0;border-radius:8px;\">\n";
  // Zero crosshair axes
  const double x0 = sx(0.0), y0 = sy(0.0);
  if (x0 >= padL && x0 <= W - padR) {
    out << "<line x1=\"" << x0 << "\" y1=\"" << padT << "\" x2=\"" << x0 << "\" y2=\"" << (H - padB)
        << "\" stroke=\"#94a3b8\" stroke-width=\"1.2\" stroke-dasharray=\"4,3\"/>\n";
  }
  if (y0 >= padT && y0 <= H - padB) {
    out << "<line x1=\"" << padL << "\" y1=\"" << y0 << "\" x2=\"" << (W - padR) << "\" y2=\"" << y0
        << "\" stroke=\"#94a3b8\" stroke-width=\"1.2\" stroke-dasharray=\"4,3\"/>\n";
  }
  out << "<polygon fill=\"rgba(37,99,235,0.12)\" stroke=\"#2563eb\" stroke-width=\"2.4\" points=\"" << poly << "\"/>\n";
  out << "<text x=\"" << (padL + 8) << "\" y=\"" << (padT + 14) << "\" font-size=\"11\" font-weight=\"600\" fill=\"#1d4ed8\">"
      << "Wp = " << QString::number(lcf.value("hysteresis_energy_mj_per_mm3").toDouble(), 'f', 2)
      << " mJ/mm³ | Δεp/2 = " << QString::number(lcf.value("plastic_strain_amplitude_pct").toDouble(), 'f', 3)
      << "% | Coffin-Manson Nf ≈ " << QString::number(lcf.value("coffin_manson_estimated_cycles_nf").toDouble(), 'f', 0)
      << " cycles</text>\n";
  out << "<text x=\"" << (padL + pW * 0.5) << "\" y=\"" << (H - 8)
      << "\" text-anchor=\"middle\" font-size=\"12\" font-weight=\"600\" fill=\"#1e293b\">"
      << "LCF Cyclic Hysteresis Loop: Stress (MPa) vs. Strain (%)</text>\n";
  out << "</svg>\n";
  return svg;
}

// 绘制参数化 DOE / 网格收敛性扫描 SVG
QString render_doe_svg(const QJsonObject& doe) {
  const QJsonArray pts = doe.value("points").toArray();
  if (pts.size() < 2) return QString();
  double xmin = 1e18, xmax = -1e18, ymin = 1e18, ymax = -1e18;
  QVector<QPair<double, double>> xy;
  for (const auto& v : pts) {
    const auto o = v.toObject();
    const double x = o.value("param_value").toDouble();
    const double y = o.contains("moose_peak_force_kn")
                         ? o.value("moose_peak_force_kn").toDouble()
                         : o.value("estimated_peak_load_kn").toDouble();
    xy.append({x, y});
    xmin = std::min(xmin, x); xmax = std::max(xmax, x);
    ymin = std::min(ymin, y); ymax = std::max(ymax, y);
  }
  if (xmax <= xmin) xmax = xmin + 1.0;
  const double padY = std::max(0.5, (ymax - ymin) * 0.2);
  ymin = std::max(0.0, ymin - padY);
  ymax = ymax + padY;

  const double W = 560.0, H = 240.0;
  const double padL = 56.0, padR = 24.0, padT = 28.0, padB = 40.0;
  const double pW = W - padL - padR, pH = H - padT - padB;
  auto sx = [&](double x) { return padL + (x - xmin) / (xmax - xmin) * pW; };
  auto sy = [&](double y) { return padT + pH - (y - ymin) / (ymax - ymin) * pH; };

  QString poly;
  for (const auto& p : xy) {
    poly += QString("%1,%2 ").arg(sx(p.first), 0, 'f', 1).arg(sy(p.second), 0, 'f', 1);
  }
  QString svg;
  QTextStream out(&svg);
  out << "<svg viewBox=\"0 0 560 240\" width=\"100%\" style=\"background:#ffffff;border:1px solid #e2e8f0;border-radius:8px;\">\n";
  out << "<line x1=\"" << padL << "\" y1=\"" << (H - padB) << "\" x2=\"" << (W - padR) << "\" y2=\"" << (H - padB) << "\" stroke=\"#334155\" stroke-width=\"1.5\"/>\n";
  out << "<line x1=\"" << padL << "\" y1=\"" << padT << "\" x2=\"" << padL << "\" y2=\"" << (H - padB) << "\" stroke=\"#334155\" stroke-width=\"1.5\"/>\n";
  out << "<polyline fill=\"none\" stroke=\"#0f766e\" stroke-width=\"2.6\" points=\"" << poly << "\"/>\n";
  for (int i = 0; i < xy.size(); ++i) {
    const double px = sx(xy[i].first), py = sy(xy[i].second);
    out << "<circle cx=\"" << px << "\" cy=\"" << py << "\" r=\"4.5\" fill=\"#14b8a6\" stroke=\"#0f766e\" stroke-width=\"1.5\"/>\n";
    out << "<text x=\"" << px << "\" y=\"" << (py - 8) << "\" text-anchor=\"middle\" font-size=\"10\" fill=\"#0f172a\">"
        << QString::number(xy[i].second, 'f', 2) << " kN</text>\n";
  }
  const QString param = doe.value("sweep_param").toString();
  const QString raw_mode = doe.value("mode").toString();
  const QString mode_label =
      (raw_mode == QLatin1String("moose")) ? QStringLiteral("FEA Solver") : raw_mode;
  QString badge = QString("DOE Sweep: %1 (%2 pts, %3)")
                      .arg(param)
                      .arg(xy.size())
                      .arg(mode_label);
  if (doe.contains("mesh_convergence_delta_pct")) {
    badge += QString(" | Mesh Δ=%1% (%2)")
                 .arg(doe.value("mesh_convergence_delta_pct").toDouble(), 0, 'f', 2)
                 .arg(doe.value("mesh_converged_under_2pct").toBool() ? "Converged <2%" : "Refine");
  }
  out << "<text x=\"" << (padL + pW * 0.5) << "\" y=\"" << (H - 8)
      << "\" text-anchor=\"middle\" font-size=\"12\" font-weight=\"600\" fill=\"#1e293b\">"
      << html_escape(badge) << "</text>\n";
  out << "</svg>\n";
  return svg;
}

// 绘制电液伺服 PID 闭环跟踪 SVG（目标指令虚线 vs 实际作动器响应实线）
QString render_servo_pid_svg(const QJsonObject& pid) {
  const QJsonArray pts = pid.value("tracking_curve").toArray();
  if (pts.size() < 3) return QString();
  double tmin = 1e9, tmax = -1e9, ymin = 1e9, ymax = -1e9;
  for (const auto& v : pts) {
    const auto o = v.toObject();
    const double t = o.value("time_s").toDouble();
    const double c = o.value("cmd_mm").toDouble();
    const double a = o.value("actual_mm").toDouble();
    tmin = std::min(tmin, t);
    tmax = std::max(tmax, t);
    ymin = std::min(ymin, std::min(c, a));
    ymax = std::max(ymax, std::max(c, a));
  }
  const double dt = std::max(1e-6, tmax - tmin);
  const double dy = std::max(1e-6, ymax - ymin) * 1.18;
  const double cy = 0.5 * (ymin + ymax);
  ymin = cy - 0.5 * dy;
  ymax = cy + 0.5 * dy;

  const double W = 560.0, H = 240.0;
  const double padL = 56.0, padR = 20.0, padT = 26.0, padB = 40.0;
  const double pW = W - padL - padR, pH = H - padT - padB;
  auto sx = [&](double t) { return padL + (t - tmin) / dt * pW; };
  auto sy = [&](double y) { return padT + pH - (y - ymin) / (ymax - ymin) * pH; };

  QString poly_cmd, poly_act;
  for (const auto& v : pts) {
    const auto o = v.toObject();
    const double t = o.value("time_s").toDouble();
    poly_cmd += QString("%1,%2 ").arg(sx(t), 0, 'f', 1).arg(sy(o.value("cmd_mm").toDouble()), 0, 'f', 1);
    poly_act += QString("%1,%2 ").arg(sx(t), 0, 'f', 1).arg(sy(o.value("actual_mm").toDouble()), 0, 'f', 1);
  }
  QString svg;
  QTextStream out(&svg);
  out << "<svg viewBox=\"0 0 560 240\" width=\"100%\" style=\"background:#ffffff;border:1px solid #e2e8f0;border-radius:8px;\">\n";
  out << "<line x1=\"" << padL << "\" y1=\"" << (H - padB) << "\" x2=\"" << (W - padR) << "\" y2=\"" << (H - padB) << "\" stroke=\"#334155\" stroke-width=\"1.5\"/>\n";
  out << "<line x1=\"" << padL << "\" y1=\"" << padT << "\" x2=\"" << padL << "\" y2=\"" << (H - padB) << "\" stroke=\"#334155\" stroke-width=\"1.5\"/>\n";
  out << "<polyline fill=\"none\" stroke=\"#d97706\" stroke-width=\"2.0\" stroke-dasharray=\"6,4\" points=\"" << poly_cmd << "\"/>\n";
  out << "<polyline fill=\"none\" stroke=\"#0284c7\" stroke-width=\"2.5\" points=\"" << poly_act << "\"/>\n";
  out << "<text x=\"" << (padL + 10) << "\" y=\"" << (padT + 14) << "\" font-size=\"11\" font-weight=\"600\" fill=\"#0369a1\">"
      << "— Actual Actuator | -- Target Command | RMS="
      << QString::number(pid.value("rms_tracking_error_mm").toDouble(), 'f', 4)
      << " mm | Lag=" << QString::number(pid.value("phase_lag_deg").toDouble(), 'f', 1) << "°</text>\n";
  out << "<text x=\"" << (padL + pW * 0.5) << "\" y=\"" << (H - 8)
      << "\" text-anchor=\"middle\" font-size=\"12\" font-weight=\"600\" fill=\"#1e293b\">"
      << "Servo PID Closed-Loop Tracking ("
      << html_escape(pid.value("machine_model_id").toString("SINOMACH"))
      << ", Status: " << html_escape(pid.value("stability_status").toString().toUpper())
      << ", Kp=" << QString::number(pid.value("recommended_kp").toDouble(), 'f', 1) << ")</text>\n";
  out << "</svg>\n";
  return svg;
}

// 绘制 ISO 16842 平面双轴屈服面对比 SVG（Hill48 各向异性实线 vs von Mises 虚线）
QString render_yield_locus_svg(const QJsonObject& yl) {
  const QJsonArray h_pts = yl.value("hill48_locus").toArray();
  const QJsonArray v_pts = yl.value("vonmises_locus").toArray();
  if (h_pts.size() < 8) return QString();
  double lim = 1.0;
  for (const auto& v : h_pts) {
    const auto o = v.toObject();
    lim = std::max(lim, std::max(std::abs(o.value("sigma_x_mpa").toDouble()),
                                 std::abs(o.value("sigma_y_mpa").toDouble())));
  }
  for (const auto& v : v_pts) {
    const auto o = v.toObject();
    lim = std::max(lim, std::max(std::abs(o.value("sigma_x_mpa").toDouble()),
                                 std::abs(o.value("sigma_y_mpa").toDouble())));
  }
  lim *= 1.18;
  const double W = 560.0, H = 280.0;
  const double cx = 280.0, cy = 136.0;
  const double half = 104.0;
  auto sx = [&](double x) { return cx + (x / lim) * half; };
  auto sy = [&](double y) { return cy - (y / lim) * half; };

  QString poly_h, poly_v;
  for (const auto& v : h_pts) {
    const auto o = v.toObject();
    poly_h += QString("%1,%2 ").arg(sx(o.value("sigma_x_mpa").toDouble()), 0, 'f', 1)
                               .arg(sy(o.value("sigma_y_mpa").toDouble()), 0, 'f', 1);
  }
  for (const auto& v : v_pts) {
    const auto o = v.toObject();
    poly_v += QString("%1,%2 ").arg(sx(o.value("sigma_x_mpa").toDouble()), 0, 'f', 1)
                               .arg(sy(o.value("sigma_y_mpa").toDouble()), 0, 'f', 1);
  }
  QString svg;
  QTextStream out(&svg);
  out << "<svg viewBox=\"0 0 560 280\" width=\"100%\" style=\"background:#ffffff;border:1px solid #e2e8f0;border-radius:8px;\">\n";
  out << "<line x1=\"" << (cx - half - 18) << "\" y1=\"" << cy << "\" x2=\"" << (cx + half + 18) << "\" y2=\"" << cy << "\" stroke=\"#94a3b8\" stroke-width=\"1.2\" stroke-dasharray=\"4,3\"/>\n";
  out << "<line x1=\"" << cx << "\" y1=\"" << (cy - half - 10) << "\" x2=\"" << cx << "\" y2=\"" << (cy + half + 10) << "\" stroke=\"#94a3b8\" stroke-width=\"1.2\" stroke-dasharray=\"4,3\"/>\n";
  if (!poly_v.isEmpty()) {
    out << "<polygon fill=\"none\" stroke=\"#d97706\" stroke-width=\"2.0\" stroke-dasharray=\"6,4\" points=\"" << poly_v << "\"/>\n";
  }
  out << "<polygon fill=\"rgba(2,132,199,0.12)\" stroke=\"#0284c7\" stroke-width=\"2.5\" points=\"" << poly_h << "\"/>\n";
  for (const auto& pv : yl.value("test_paths").toArray()) {
    const auto po = pv.toObject();
    out << "<circle cx=\"" << sx(po.value("sigma_x_mpa").toDouble())
        << "\" cy=\"" << sy(po.value("sigma_y_mpa").toDouble())
        << "\" r=\"4\" fill=\"#10b981\" stroke=\"#ffffff\" stroke-width=\"1.2\"/>\n";
  }
  out << "<text x=\"16\" y=\"20\" font-size=\"11\" font-weight=\"600\" fill=\"#0369a1\">— Hill48 Anisotropic (r̄="
      << QString::number(yl.value("r_bar").toDouble(), 'f', 2)
      << ", σb/σ0=" << QString::number(yl.value("equibiaxial_ratio").toDouble(), 'f', 3)
      << ")</text>\n";
  out << "<text x=\"16\" y=\"36\" font-size=\"11\" font-weight=\"600\" fill=\"#b45309\">-- von Mises Isotropic (σ0="
      << QString::number(yl.value("sigma0_mpa").toDouble(), 'f', 0) << " MPa)</text>\n";
  out << "<text x=\"" << cx << "\" y=\"" << (H - 8)
      << "\" text-anchor=\"middle\" font-size=\"12\" font-weight=\"600\" fill=\"#1e293b\">"
      << "ISO 16842 Biaxial Yield Locus (σ_xx vs. σ_yy, MPa) — 5 Cruciform Test Paths</text>\n";
  out << "</svg>\n";
  return svg;
}

// 绘制高温持久蠕变三阶段曲线 SVG（GB/T 2039 / Larson-Miller）
QString render_creep_svg(const QJsonObject& creep) {
  const QJsonArray pts = creep.value("creep_curve").toArray();
  if (pts.size() < 4) return QString();
  double xmax = 1e-6, ymax = 1e-6;
  for (const auto& v : pts) {
    const auto o = v.toObject();
    xmax = std::max(xmax, o.value("time_hr").toDouble());
    ymax = std::max(ymax, o.value("creep_strain_pct").toDouble());
  }
  const double W = 560.0, H = 240.0;
  const double padL = 56.0, padR = 20.0, padT = 26.0, padB = 40.0;
  const double pW = W - padL - padR, pH = H - padT - padB;
  auto sx = [&](double x) { return padL + std::clamp(x / xmax, 0.0, 1.0) * pW; };
  auto sy = [&](double y) { return padT + pH - std::clamp(y / (ymax * 1.1), 0.0, 1.0) * pH; };
  QString poly;
  for (const auto& v : pts) {
    const auto o = v.toObject();
    poly += QString("%1,%2 ").arg(sx(o.value("time_hr").toDouble()), 0, 'f', 1)
                             .arg(sy(o.value("creep_strain_pct").toDouble()), 0, 'f', 1);
  }
  const double xt = sx(creep.value("tertiary_onset_hr").toDouble());
  QString svg;
  QTextStream out(&svg);
  out << "<svg viewBox=\"0 0 560 240\" width=\"100%\" style=\"background:#ffffff;border:1px solid #e2e8f0;border-radius:8px;\">\n";
  out << "<line x1=\"" << padL << "\" y1=\"" << (H - padB) << "\" x2=\"" << (W - padR) << "\" y2=\"" << (H - padB) << "\" stroke=\"#334155\" stroke-width=\"1.5\"/>\n";
  out << "<line x1=\"" << padL << "\" y1=\"" << padT << "\" x2=\"" << padL << "\" y2=\"" << (H - padB) << "\" stroke=\"#334155\" stroke-width=\"1.5\"/>\n";
  out << "<line x1=\"" << xt << "\" y1=\"" << padT << "\" x2=\"" << xt << "\" y2=\"" << (H - padB) << "\" stroke=\"#dc2626\" stroke-width=\"1.5\" stroke-dasharray=\"5,3\"/>\n";
  out << "<polyline fill=\"none\" stroke=\"#ea580c\" stroke-width=\"2.6\" points=\"" << poly << "\"/>\n";
  out << "<text x=\"" << (padL + 10) << "\" y=\"" << (padT + 14) << "\" font-size=\"11\" font-weight=\"600\" fill=\"#c2410c\">"
      << "t_r = " << QString::number(creep.value("rupture_time_hr").toDouble(), 'f', 1)
      << " h | P_LM = " << QString::number(creep.value("larson_miller_p").toDouble(), 'f', 2)
      << " | σ_10kh = " << QString::number(creep.value("allowable_stress_10kh_mpa").toDouble(), 'f', 1) << " MPa</text>\n";
  out << "<text x=\"" << (padL + pW * 0.5) << "\" y=\"" << (H - 8)
      << "\" text-anchor=\"middle\" font-size=\"12\" font-weight=\"600\" fill=\"#1e293b\">"
      << "High-Temperature Creep Rupture Curve (GB/T 2039, "
      << QString::number(creep.value("temperature_c").toDouble(), 'f', 0) << "°C / "
      << QString::number(creep.value("applied_stress_mpa").toDouble(), 'f', 0) << " MPa)</text>\n";
  out << "</svg>\n";
  return svg;
}

// 绘制临氢 SSRT 空气 vs 高压氢对比 SVG（GB/T 34542）
QString render_hydrogen_svg(const QJsonObject& h2) {
  const QJsonArray pts = h2.value("comparison_curve").toArray();
  if (pts.size() < 4) return QString();
  double xmax = 1e-6, ymax = 1e-6;
  for (const auto& v : pts) {
    const auto o = v.toObject();
    xmax = std::max(xmax, o.value("strain_pct").toDouble());
    ymax = std::max(ymax, std::max(o.value("air_stress_mpa").toDouble(),
                                   o.value("h2_stress_mpa").toDouble()));
  }
  const double W = 560.0, H = 240.0;
  const double padL = 56.0, padR = 20.0, padT = 26.0, padB = 40.0;
  const double pW = W - padL - padR, pH = H - padT - padB;
  auto sx = [&](double x) { return padL + std::clamp(x / xmax, 0.0, 1.0) * pW; };
  auto sy = [&](double y) { return padT + pH - std::clamp(y / (ymax * 1.12), 0.0, 1.0) * pH; };
  QString poly_air, poly_h2;
  for (const auto& v : pts) {
    const auto o = v.toObject();
    const double x = o.value("strain_pct").toDouble();
    poly_air += QString("%1,%2 ").arg(sx(x), 0, 'f', 1).arg(sy(o.value("air_stress_mpa").toDouble()), 0, 'f', 1);
    const double sh = o.value("h2_stress_mpa").toDouble();
    if (sh > 0.0 || x < 0.5) {
      poly_h2 += QString("%1,%2 ").arg(sx(x), 0, 'f', 1).arg(sy(sh), 0, 'f', 1);
    }
  }
  QString svg;
  QTextStream out(&svg);
  out << "<svg viewBox=\"0 0 560 240\" width=\"100%\" style=\"background:#ffffff;border:1px solid #e2e8f0;border-radius:8px;\">\n";
  out << "<line x1=\"" << padL << "\" y1=\"" << (H - padB) << "\" x2=\"" << (W - padR) << "\" y2=\"" << (H - padB) << "\" stroke=\"#334155\" stroke-width=\"1.5\"/>\n";
  out << "<line x1=\"" << padL << "\" y1=\"" << padT << "\" x2=\"" << padL << "\" y2=\"" << (H - padB) << "\" stroke=\"#334155\" stroke-width=\"1.5\"/>\n";
  out << "<polyline fill=\"none\" stroke=\"#0284c7\" stroke-width=\"2.5\" points=\"" << poly_air << "\"/>\n";
  out << "<polyline fill=\"none\" stroke=\"#dc2626\" stroke-width=\"2.4\" stroke-dasharray=\"6,3\" points=\"" << poly_h2 << "\"/>\n";
  out << "<text x=\"" << (padL + 10) << "\" y=\"" << (padT + 14) << "\" font-size=\"11\" font-weight=\"600\" fill=\"#0369a1\">— Air Reference (δ="
      << QString::number(h2.value("air_elongation_pct").toDouble(), 'f', 1) << "%)</text>\n";
  out << "<text x=\"" << (padL + 10) << "\" y=\"" << (padT + 30) << "\" font-size=\"11\" font-weight=\"600\" fill=\"#b91c1c\">-- "
      << QString::number(h2.value("hydrogen_pressure_mpa").toDouble(), 'f', 0)
      << " MPa H₂ (δ=" << QString::number(h2.value("h2_elongation_pct").toDouble(), 'f', 1)
      << "%, HEI=" << QString::number(h2.value("hei_elongation_pct").toDouble(), 'f', 1) << "%)</text>\n";
  out << "<text x=\"" << (padL + pW * 0.5) << "\" y=\"" << (H - 8)
      << "\" text-anchor=\"middle\" font-size=\"12\" font-weight=\"600\" fill=\"#1e293b\">"
      << "Hydrogen Embrittlement SSRT (GB/T 34542, Risk: "
      << html_escape(h2.value("risk_grade").toString().toUpper()) << ")</text>\n";
  out << "</svg>\n";
  return svg;
}

// 绘制 HSRC 混合试验多轮误差收敛 SVG
QString render_hsrc_svg(const QJsonObject& hsrc) {
  const QJsonArray hist = hsrc.value("convergence_history").toArray();
  if (hist.size() < 2) return QString();
  double ymax = 1.0;
  for (const auto& v : hist) {
    ymax = std::max(ymax, v.toObject().value("disp_rms_err_pct").toDouble());
  }
  const double W = 560.0, H = 220.0;
  const double padL = 56.0, padR = 20.0, padT = 26.0, padB = 40.0;
  const double pW = W - padL - padR, pH = H - padT - padB;
  auto sx = [&](int i) {
    return padL + (static_cast<double>(i) / std::max(1, static_cast<int>(hist.size()) - 1)) * pW;
  };
  auto sy = [&](double y) { return padT + pH - std::clamp(y / (ymax * 1.15), 0.0, 1.0) * pH; };
  QString poly;
  for (int i = 0; i < hist.size(); ++i) {
    poly += QString("%1,%2 ").arg(sx(i), 0, 'f', 1)
                             .arg(sy(hist[i].toObject().value("disp_rms_err_pct").toDouble()), 0, 'f', 1);
  }
  QString svg;
  QTextStream out(&svg);
  out << "<svg viewBox=\"0 0 560 220\" width=\"100%\" style=\"background:#ffffff;border:1px solid #e2e8f0;border-radius:8px;\">\n";
  out << "<line x1=\"" << padL << "\" y1=\"" << (H - padB) << "\" x2=\"" << (W - padR) << "\" y2=\"" << (H - padB) << "\" stroke=\"#334155\" stroke-width=\"1.5\"/>\n";
  out << "<line x1=\"" << padL << "\" y1=\"" << padT << "\" x2=\"" << padL << "\" y2=\"" << (H - padB) << "\" stroke=\"#334155\" stroke-width=\"1.5\"/>\n";
  out << "<polyline fill=\"none\" stroke=\"#7c3aed\" stroke-width=\"2.6\" points=\"" << poly << "\"/>\n";
  for (int i = 0; i < hist.size(); ++i) {
    const double val = hist[i].toObject().value("disp_rms_err_pct").toDouble();
    out << "<circle cx=\"" << sx(i) << "\" cy=\"" << sy(val) << "\" r=\"4\" fill=\"#8b5cf6\"/>\n";
    out << "<text x=\"" << sx(i) << "\" y=\"" << (sy(val) - 7) << "\" text-anchor=\"middle\" font-size=\"10\" fill=\"#334155\">"
        << QString::number(val, 'f', 2) << "%</text>\n";
  }
  out << "<text x=\"" << (padL + pW * 0.5) << "\" y=\"" << (H - 8)
      << "\" text-anchor=\"middle\" font-size=\"12\" font-weight=\"600\" fill=\"#1e293b\">"
      << "HSRC + MAC Feedforward Hybrid Convergence ("
      << QString::number(hsrc.value("initial_rms_error_pct").toDouble(), 'f', 2)
      << "% → " << QString::number(hsrc.value("final_rms_error_pct").toDouble(), 'f', 2)
      << "% in " << hsrc.value("iterations_run").toInt() << " iters)</text>\n";
  out << "</svg>\n";
  return svg;
}

}  // namespace

// =============================================================================
// JSON 序列化
// =============================================================================

QJsonObject LiveControlStepResult::to_json() const {
  QJsonObject o;
  o.insert("ok", ok);
  if (!error.isEmpty()) o.insert("error", error);
  o.insert("base_url", base_url);
  o.insert("action", action);
  o.insert("waiting", waiting);
  if (!current_flag.isEmpty()) o.insert("current_flag", current_flag);
  if (!postprocessors.isEmpty()) o.insert("postprocessors", postprocessors);
  if (!raw_response.isEmpty()) o.insert("raw_response", raw_response);
  return o;
}

QJsonObject FmuHsrcExportResult::to_json() const {
  QJsonObject o;
  o.insert("ok", ok);
  if (!error.isEmpty()) o.insert("error", error);
  o.insert("output_dir", output_dir);
  o.insert("fmu_script_path", fmu_script_path);
  o.insert("hsrc_driver_path", hsrc_driver_path);
  o.insert("build_script_path", build_script_path);
  o.insert("readme_path", readme_path);
  o.insert("generated_files", QJsonArray::fromStringList(generated_files));
  return o;
}

QJsonObject TestReportResult::to_json() const {
  QJsonObject o;
  o.insert("ok", ok);
  if (!error.isEmpty()) o.insert("error", error);
  o.insert("html_path", html_path);
  o.insert("file_size_bytes", static_cast<qint64>(file_size_bytes));
  return o;
}

// =============================================================================
// 5A. 活着的虚拟试验机：MOOSE WebServerControl REST 客户端
// =============================================================================

LiveControlStepResult AdvancedSpecimenEngines::interact_live_moose_control(
    const LiveControlStepRequest& req) {
  LiveControlStepResult res;
  res.action = req.action.trimmed().toLower();

  QString base = req.base_url.trimmed();
  if (base.isEmpty() && !req.port_file.trimmed().isEmpty()) {
    QFile pf(req.port_file);
    if (pf.open(QIODevice::ReadOnly | QIODevice::Text)) {
      const QString port_str = QString::fromUtf8(pf.readAll()).trimmed();
      if (!port_str.isEmpty()) {
        base = QStringLiteral("http://127.0.0.1:") + port_str;
      }
    }
  }
  while (base.endsWith('/')) base.chop(1);
  res.base_url = base;
  if (base.isEmpty()) {
    res.error = QStringLiteral(
        "Provide base_url (e.g. http://127.0.0.1:19000) or port_file.");
    return res;
  }

  // 查询 /waiting 状态（MOOSE WebServerControl 标准状态接口）
  QJsonObject wait_resp;
  QString err;
  if (!http_json_call("GET", base + "/waiting", QJsonObject(), req.timeout_ms,
                      &wait_resp, &err)) {
    res.error = QStringLiteral("WebServerControl /waiting failed: %1").arg(err);
    return res;
  }
  res.waiting = wait_resp.value("waiting").toBool(false);
  res.current_flag = wait_resp.value("execute_on_flag").toString();
  res.raw_response = wait_resp;

  if (res.action == QLatin1String("status")) {
    res.ok = true;
    return res;
  }

  if (res.action == QLatin1String("get_postprocessors") ||
      !req.postprocessor_names.isEmpty()) {
    for (const QString& name : req.postprocessor_names) {
      QJsonObject pp_resp;
      QString perr;
      if (http_json_call("POST", base + "/get/postprocessor",
                         QJsonObject{{"name", name}}, req.timeout_ms, &pp_resp,
                         &perr)) {
        res.postprocessors.insert(name, pp_resp.value("value"));
      } else {
        res.postprocessors.insert(name, QJsonObject{{"error", perr}});
      }
    }
    if (res.action == QLatin1String("get_postprocessors")) {
      res.ok = true;
      return res;
    }
  }

  if (res.action == QLatin1String("set_and_continue")) {
    for (auto it = req.controllable_updates.constBegin();
         it != req.controllable_updates.constEnd(); ++it) {
      QJsonObject set_body;
      set_body.insert("name", it.key());
      set_body.insert("value", QJsonValue::fromVariant(it.value()));
      set_body.insert("type", it.value().metaType().id() == QMetaType::Bool
                                  ? "bool"
                                  : "Real");
      QJsonObject set_resp;
      if (!http_json_call("POST", base + "/set/controllable", set_body,
                          req.timeout_ms, &set_resp, &err)) {
        res.error =
            QStringLiteral("Failed to set controllable '%1': %2").arg(it.key(), err);
        return res;
      }
    }
    QJsonObject cont_resp;
    if (!http_json_call("GET", base + "/continue", QJsonObject(), req.timeout_ms,
                        &cont_resp, &err)) {
      res.error = QStringLiteral("Failed to /continue: %1").arg(err);
      return res;
    }
    res.raw_response = cont_resp;
    res.ok = true;
    return res;
  }

  if (res.action == QLatin1String("continue")) {
    QJsonObject cont_resp;
    if (!http_json_call("GET", base + "/continue", QJsonObject(), req.timeout_ms,
                        &cont_resp, &err)) {
      res.error = QStringLiteral("Failed to /continue: %1").arg(err);
      return res;
    }
    res.raw_response = cont_resp;
    res.ok = true;
    return res;
  }

  if (res.action == QLatin1String("terminate")) {
    QJsonObject term_resp;
    if (!http_json_call("GET", base + "/terminate", QJsonObject(),
                        req.timeout_ms, &term_resp, &err)) {
      res.error = QStringLiteral("Failed to /terminate: %1").arg(err);
      return res;
    }
    res.raw_response = term_resp;
    res.ok = true;
    return res;
  }

  res.error = QStringLiteral("Unknown action: %1").arg(req.action);
  return res;
}

// =============================================================================
// 5B. Track 2：MOOSEFMU (FMI 2.0) + HSRC 离线迭代混合试验包导出器
// =============================================================================

FmuHsrcExportResult AdvancedSpecimenEngines::export_fmu_hsrc_package(
    const FmuHsrcExportRequest& req) {
  FmuHsrcExportResult res;
  if (req.output_dir.trimmed().isEmpty()) {
    res.error = QStringLiteral("output_dir is required.");
    return res;
  }
  const QDir dir(req.output_dir);
  QDir().mkpath(dir.absolutePath());

  const QString input_name = req.moose_input_path.isEmpty()
                                 ? QStringLiteral("specimen.i")
                                 : QFileInfo(req.moose_input_path).fileName();
  if (!req.moose_input_path.isEmpty() && QFileInfo::exists(req.moose_input_path)) {
    QFile::remove(dir.filePath(input_name));
    QFile::copy(req.moose_input_path, dir.filePath(input_name));
    res.generated_files << dir.filePath(input_name);
  }
  if (!req.mesh_path.isEmpty() && QFileInfo::exists(req.mesh_path)) {
    const QString mesh_name = QFileInfo(req.mesh_path).fileName();
    QFile::remove(dir.filePath(mesh_name));
    QFile::copy(req.mesh_path, dir.filePath(mesh_name));
    res.generated_files << dir.filePath(mesh_name);
  }

  // 1. MOOSEFMU (FMI 2.0 Co-Simulation Slave) Python 封装
  const QString fmu_py = dir.filePath(QStringLiteral("moose_specimen_fmu.py"));
  QString fmu_code;
  QTextStream fs(&fmu_code);
  fs << "\"\"\"FMI 2.0 Co-Simulation wrapper for hcMooseApp Virtual Specimen.\n"
     << "Build with: pythonfmu build -f moose_specimen_fmu.py\n"
     << "Import generated .fmu into Simulink / Amesim / ADAMS / 电液伺服台架控制器.\n"
     << "\"\"\"\n"
     << "from pythonfmu import Fmi2Causality, Fmi2Slave, Real\n"
     << "import os, subprocess, time, urllib.request, json\n\n"
     << "class MooseSpecimenFMU(Fmi2Slave):\n"
     << "    author = 'RedCreationTech / hcGmsh'\n"
     << "    description = 'High-fidelity MOOSE specimen digital twin (FMI 2.0 Co-Simulation)'\n\n"
     << "    def __init__(self, **kwargs):\n"
     << "        super().__init__(**kwargs)\n"
     << "        self.actuator_cmd_m = 0.0\n"
     << "        self.load_cell_force_n = 0.0\n"
     << "        self.extensometer_strain = 0.0\n"
     << "        self.register_variable(Real('actuator_cmd_m', causality=Fmi2Causality.input))\n"
     << "        self.register_variable(Real('load_cell_force_n', causality=Fmi2Causality.output))\n"
     << "        self.register_variable(Real('extensometer_strain', causality=Fmi2Causality.output))\n"
     << "        self._proc = None\n"
     << "        self._base_url = None\n\n"
     << "    def enter_initialization_mode(self):\n"
     << "        port_file = os.path.join(self.resources, 'web_server_port.txt')\n"
     << "        if os.path.exists(port_file): os.remove(port_file)\n"
     << "        self._proc = subprocess.Popen([\n"
     << "            '" << req.moose_executable << "', '-i', os.path.join(self.resources, '" << input_name << "')\n"
     << "        ], cwd=self.resources)\n"
     << "        for _ in range(100):\n"
     << "            if os.path.exists(port_file) and os.path.getsize(port_file) > 0:\n"
     << "                port = open(port_file).read().strip()\n"
     << "                self._base_url = f'http://127.0.0.1:{port}'\n"
     << "                break\n"
     << "            time.sleep(0.05)\n\n"
     << "    def _post(self, path, payload=None):\n"
     << "        data = json.dumps(payload or {}).encode('utf-8')\n"
     << "        req = urllib.request.Request(self._base_url + path, data=data, headers={'Content-Type': 'application/json'})\n"
     << "        with urllib.request.urlopen(req, timeout=10) as r:\n"
     << "            return json.loads(r.read().decode('utf-8'))\n\n"
     << "    def do_step(self, current_time: float, step_size: float) -> bool:\n"
     << "        if not self._base_url: return False\n"
     << "        self._post('/set/controllable', {'name': 'Postprocessors/pid_actuator_cmd/default', 'value': float(self.actuator_cmd_m), 'type': 'Real'})\n"
     << "        urllib.request.urlopen(self._base_url + '/continue', timeout=10).read()\n"
     << "        self.load_cell_force_n = float(self._post('/get/postprocessor', {'name': 'load_cell_force'}).get('value', 0.0))\n"
     << "        self.extensometer_strain = float(self._post('/get/postprocessor', {'name': 'extensometer_strain'}).get('value', 0.0))\n"
     << "        return True\n\n"
     << "    def terminate(self):\n"
     << "        if self._base_url:\n"
     << "            try: urllib.request.urlopen(self._base_url + '/terminate', timeout=3).read()\n"
     << "            except Exception: pass\n"
     << "        if self._proc: self._proc.terminate()\n";

  // 2. MTS HSRC 对标：非实时离线迭代混合试验调度脚本
  const QString hsrc_py = dir.filePath(QStringLiteral("hsrc_hybrid_driver.py"));
  QString hsrc_code;
  QTextStream hs(&hsrc_code);
  hs << "#!/usr/bin/env python3\n"
     << "\"\"\"Offline Iterative Hybrid Simulation Driver (Benchmarking MTS HSRC).\n"
     << "Couples physical testing machine response CSV with MOOSE numerical substructure\n"
     << "via damped Fixed-Point / Inverse-FRF iteration until interface RMS < tolerance.\n"
     << "\"\"\"\n"
     << "import json, math, sys\n\n"
     << "MAX_ITERS = " << req.hsrc_max_iterations << "\n"
     << "RMS_TOL = " << req.hsrc_rms_tolerance << "\n"
     << "RELAXATION_GAIN = 0.65\n\n"
     << "def run_hsrc_iteration(target_force_kn, physical_measure_fn, moose_substructure_fn):\n"
     << "    drive_cmd = list(target_force_kn)\n"
     << "    history = []\n"
     << "    for it in range(1, MAX_ITERS + 1):\n"
     << "        f_phys = physical_measure_fn(drive_cmd)\n"
     << "        f_num = moose_substructure_fn(drive_cmd)\n"
     << "        # HSRC 界面响应残差：物理台架实测与数值子结构耦合响应逼近目标谱\n"
     << "        f_hybrid = [0.5 * (fp + fn) for fp, fn in zip(f_phys, f_num)]\n"
     << "        errs = [t - fh for t, fh in zip(target_force_kn, f_hybrid)]\n"
     << "        rms = math.sqrt(sum(e * e for e in errs) / max(1, len(errs)))\n"
     << "        peak = max(1e-6, max(abs(x) for x in target_force_kn))\n"
     << "        nrms = rms / peak\n"
     << "        history.append({'iteration': it, 'rms_kn': rms, 'nrms': nrms})\n"
     << "        if nrms <= RMS_TOL:\n"
     << "            return {'converged': True, 'iterations': it, 'nrms': nrms, 'drive_cmd': drive_cmd, 'history': history}\n"
     << "        drive_cmd = [u + RELAXATION_GAIN * e for u, e in zip(drive_cmd, errs)]\n"
     << "    return {'converged': False, 'iterations': MAX_ITERS, 'history': history, 'drive_cmd': drive_cmd}\n\n"
     << "if __name__ == '__main__':\n"
     << "    # Demo dry-run proving convergence without hardware attached\n"
     << "    target = [10.0 * math.sin(0.2 * k) for k in range(20)]\n"
     << "    res = run_hsrc_iteration(target, lambda u: [0.92 * x for x in u], lambda u: [0.96 * x for x in u])\n"
     << "    print(json.dumps(res, indent=2))\n";

  const QString build_sh = dir.filePath(QStringLiteral("build_fmu.sh"));
  const QString build_txt = QString(
      "#!/usr/bin/env bash\nset -euo pipefail\n"
      "pythonfmu build -f moose_specimen_fmu.py %1\n"
      "echo 'Built FMU ready for Simulink / Amesim / ADAMS co-simulation.'\n")
      .arg(input_name);

  const QString readme = dir.filePath(QStringLiteral("README.md"));
  const QString readme_txt = QString::fromUtf8(
      "# %1 — FMI 2.0 (MOOSEFMU) 与 HSRC 非实时迭代混合试验联仿包\n\n"
      "- `moose_specimen_fmu.py`：基于 `pythonfmu` 与 MOOSE `WebServerControl` 的 FMI 2.0 联合仿真封装，通信步长 `%2 s`，可直接导入 Simulink / Amesim / ADAMS 与中机试验电液伺服台架模型联仿。\n"
      "- `hsrc_hybrid_driver.py`：对标 MTS HSRC 的非实时离线迭代混合试验调度器（最大迭代 `%3` 次，界面残差容差 `%4`）。\n"
      "- `build_fmu.sh`：一键打包 `.fmu` 脚本。\n")
      .arg(req.case_name)
      .arg(req.communication_step_s)
      .arg(req.hsrc_max_iterations)
      .arg(req.hsrc_rms_tolerance);

  QString err;
  if (!save_text(fmu_py, fmu_code, &err) || !save_text(hsrc_py, hsrc_code, &err) ||
      !save_text(build_sh, build_txt, &err) || !save_text(readme, readme_txt, &err)) {
    res.error = err;
    return res;
  }

  res.ok = true;
  res.output_dir = dir.absolutePath();
  res.fmu_script_path = fmu_py;
  res.hsrc_driver_path = hsrc_py;
  res.build_script_path = build_sh;
  res.readme_path = readme;
  res.generated_files << fmu_py << hsrc_py << build_sh << readme;
  return res;
}

// =============================================================================
// 6. 中机试验客户级交互式 HTML/SVG 仿真试验报告生成器
// =============================================================================

TestReportResult AdvancedSpecimenEngines::generate_html_test_report(
    const TestReportRequest& req) {
  TestReportResult res;
  if (req.output_html_path.trimmed().isEmpty()) {
    res.error = QStringLiteral("output_html_path is required.");
    return res;
  }

  const QJsonObject est = req.estimate_summary.isEmpty()
                              ? req.build_summary.value("estimate").toObject()
                              : req.estimate_summary;
  const QJsonObject metrics =
      req.metrics_summary.isEmpty()
          ? req.comparison_summary.value("simulation_metrics").toObject()
          : req.metrics_summary;
  const QJsonObject exp_metrics =
      req.comparison_summary.value("experiment_metrics").toObject();

  // 选择用于绘制 SVG 曲线的数据源（优先真实仿真/实测，否则回退秒级解析预演曲线）
  const QJsonArray sim_curve =
      metrics.value("curve_summary").toArray().isEmpty()
          ? est.value("preview_curve").toArray()
          : metrics.value("curve_summary").toArray();
  const QJsonArray exp_curve = exp_metrics.value("curve_summary").toArray();

  const QString ld_svg = render_curve_svg(
      sim_curve, exp_curve, "disp_mm", "force_kn", "Displacement (mm)",
      "Load Cell Force (kN)", "GMP Virtual Twin", "Physical Test Machine");
  const QString ss_svg = render_curve_svg(
      sim_curve, exp_curve, "eng_strain_pct", "eng_stress_mpa",
      "Extensometer Strain (%)", "Engineering Stress (MPa)",
      "GMP Virtual Twin", "Physical Test Machine");
  const QString allow_svg = render_allowables_svg(req.allowables_summary);
  const QString comp_svg = render_compliance_svg(req.compliance_summary);
  const QString lcf_svg = render_hysteresis_svg(req.hysteresis_summary);
  const QString doe_svg = render_doe_svg(req.doe_summary);
  const QString servo_svg = render_servo_pid_svg(req.servo_pid_summary);
  const QString yield_svg = render_yield_locus_svg(req.yield_locus_summary);
  const QString creep_svg = render_creep_svg(req.creep_summary);
  const QString hydrogen_svg = render_hydrogen_svg(req.hydrogen_summary);
  const QString hsrc_svg = render_hsrc_svg(req.hsrc_summary);

  const QString safety = est.value("safety_status").toString("safe");
  const QString safety_color =
      (safety == "overload_risk") ? "#dc2626"
      : (safety == "caution")     ? "#d97706"
                                  : "#16a34a";

  QString html;
  QTextStream h(&html);
  h << "<!DOCTYPE html>\n<html lang=\"zh-CN\">\n<head>\n<meta charset=\"UTF-8\">\n"
    << "<title>" << html_escape(req.title) << "</title>\n"
    << "<style>\n"
    << "body{font-family:-apple-system,BlinkMacSystemFont,'PingFang SC','Segoe UI',sans-serif;margin:0;background:#f1f5f9;color:#0f172a;line-height:1.55;}\n"
    << ".wrap{max-width:1120px;margin:24px auto;background:#fff;border-radius:14px;box-shadow:0 10px 30px rgba(15,23,42,.08);overflow:hidden;}\n"
    << ".hero{background:linear-gradient(135deg,#0f172a 0%,#1e3a5f 60%,#0369a1 100%);color:#fff;padding:28px 36px;}\n"
    << ".hero h1{margin:0 0 6px;font-size:24px;letter-spacing:.3px;}\n"
    << ".hero .meta{opacity:.88;font-size:13px;display:flex;gap:20px;flex-wrap:wrap;}\n"
    << ".sec{padding:24px 36px;border-top:1px solid #e2e8f0;}\n"
    << ".sec h2{margin:0 0 14px;font-size:17px;color:#0f172a;border-left:4px solid #0284c7;padding-left:10px;}\n"
    << ".kpis{display:grid;grid-template-columns:repeat(auto-fit,minmax(185px,1fr));gap:14px;}\n"
    << ".kpi{background:#f8fafc;border:1px solid #e2e8f0;border-radius:10px;padding:14px 16px;}\n"
    << ".kpi .lbl{font-size:12px;color:#64748b;}\n"
    << ".kpi .val{font-size:22px;font-weight:700;color:#0f172a;margin-top:4px;}\n"
    << ".badge{display:inline-block;padding:2px 10px;border-radius:999px;color:#fff;font-size:12px;font-weight:600;}\n"
    << ".grid2{display:grid;grid-template-columns:1fr 1fr;gap:18px;}\n"
    << "@media(max-width:860px){.grid2{grid-template-columns:1fr;}}\n"
    << "table{width:100%;border-collapse:collapse;font-size:13px;}\n"
    << "th,td{border:1px solid #e2e8f0;padding:8px 10px;text-align:left;}\n"
    << "th{background:#f8fafc;color:#334155;font-weight:600;}\n"
    << ".mono{font-family:ui-monospace,SFMono-Regular,Menlo,monospace;font-size:12px;word-break:break-all;}\n"
    << ".footer{padding:16px 36px;background:#f8fafc;color:#64748b;font-size:12px;text-align:center;border-top:1px solid #e2e8f0;}\n"
    << "</style>\n</head>\n<body>\n<div class=\"wrap\">\n";

  h << "<div class=\"hero\">\n<h1>" << html_escape(req.title) << "</h1>\n"
    << "<div class=\"meta\">"
    << "<span>客户单位：" << html_escape(req.customer_name) << "</span>"
    << "<span>试样模板：" << html_escape(req.template_id.isEmpty() ? est.value("template_id").toString("-") : req.template_id) << "</span>"
    << "<span>材料卡：" << html_escape(req.material_id.isEmpty() ? est.value("material_id").toString("-") : req.material_id) << "</span>"
    << "<span>生成时间：" << QDateTime::currentDateTime().toString(Qt::ISODate) << "</span>"
    << "</div>\n</div>\n";

  // KPI 总览
  h << "<div class=\"sec\"><h2>一、核心试验力学与安全校核指标</h2><div class=\"kpis\">\n";
  auto kpi = [&](const QString& label, const QString& value) {
    h << "<div class=\"kpi\"><div class=\"lbl\">" << html_escape(label)
      << "</div><div class=\"val\">" << value << "</div></div>\n";
  };
  const double peak_f = metrics.value("peak_force_kn").toDouble(
      est.value("peak_force_kn").toDouble());
  const double fy_kn = est.value("yield_force_kn").toDouble();
  const double e_gpa = metrics.value("youngs_modulus_gpa").toDouble();
  const double rp02 = metrics.value("yield_strength_rp02_mpa").toDouble();
  const double rm = metrics.value("ultimate_strength_rm_mpa").toDouble();
  kpi("预估/实测峰值载荷 Fmax", QString::number(peak_f, 'f', 2) + " kN");
  if (fy_kn > 0.0) kpi("屈服载荷 Fy", QString::number(fy_kn, 'f', 2) + " kN");
  if (e_gpa > 0.0) kpi("弹性模量 E", QString::number(e_gpa, 'f', 1) + " GPa");
  if (rp02 > 0.0) kpi("规定塑性延伸强度 Rp0.2", QString::number(rp02, 'f', 1) + " MPa");
  if (rm > 0.0) kpi("抗拉强度 Rm", QString::number(rm, 'f', 1) + " MPa");
  kpi("试验机量程安全态",
      QString("<span class=\"badge\" style=\"background:%1\">%2 (%3 kN)</span>")
          .arg(safety_color, html_escape(safety),
               QString::number(est.value("evaluated_machine_capacity_kn").toDouble(100.0), 'f', 0)));
  if (req.comparison_summary.value("ok").toBool()) {
    kpi("仿真-实测全曲线 NRMSE",
        QString::number(req.comparison_summary.value("curve_nrmse_pct").toDouble(), 'f', 2) + "%");
  }
  if (req.allowables_summary.value("ok").toBool()) {
    kpi("B-basis / A-basis 承载许用值",
        QString("%1 / %2 kN")
            .arg(req.allowables_summary.value("peak_force_b_basis_kn").toDouble(), 0, 'f', 1)
            .arg(req.allowables_summary.value("peak_force_a_basis_kn").toDouble(), 0, 'f', 1));
  }
  h << "</div></div>\n";

  // 2D 虚拟传感器与实测对标曲线
  if (!ld_svg.isEmpty() || !ss_svg.isEmpty()) {
    h << "<div class=\"sec\"><h2>二、虚拟载荷传感器与虚拟引伸计曲线</h2><div class=\"grid2\">\n";
    h << "<div>" << ld_svg << "</div>\n";
    h << "<div>" << ss_svg << "</div>\n";
    h << "</div></div>\n";
  }

  // 3D Live GUI 视口截图（如有）
  if (!req.viewport_image_base64.trimmed().isEmpty()) {
    h << "<div class=\"sec\"><h2>三、三维有限元云图与网格视口</h2>"
      << "<img src=\"data:image/png;base64," << req.viewport_image_base64.trimmed()
      << "\" style=\"max-width:100%;border:1px solid #e2e8f0;border-radius:8px;\"/></div>\n";
  }

  // MT2.0 标定结果（如有）
  if (req.calibration_summary.value("ok").toBool()) {
    h << "<div class=\"sec\"><h2>MT2.0 本构参数反演标定结果</h2><table>\n"
      << "<tr><th>硬化模型</th><th>弹性模量 E (GPa)</th><th>屈服强度 σy (MPa)</th>"
      << "<th>硬化模量 H (GPa)</th><th>拟合 RMSE (MPa)</th><th>决定系数 R²</th></tr>\n"
      << "<tr><td>" << html_escape(req.calibration_summary.value("hardening_model").toString())
      << "</td><td>" << QString::number(req.calibration_summary.value("youngs_modulus_gpa").toDouble(), 'f', 2)
      << "</td><td>" << QString::number(req.calibration_summary.value("yield_strength_mpa").toDouble(), 'f', 2)
      << "</td><td>" << QString::number(req.calibration_summary.value("hardening_modulus_gpa").toDouble(), 'f', 3)
      << "</td><td>" << QString::number(req.calibration_summary.value("stress_rmse_mpa").toDouble(), 'f', 2)
      << "</td><td>" << QString::number(req.calibration_summary.value("r_squared").toDouble(), 'f', 5)
      << "</td></tr></table></div>\n";
  }

  // 虚拟许用值分布（如有）
  if (!allow_svg.isEmpty()) {
    h << "<div class=\"sec\"><h2>贝叶斯 / 蒙特卡洛虚拟许用值（Virtual Allowables）</h2>\n"
      << allow_svg << "</div>\n";
  }

  // 试验机机架柔度补偿分析（如有）
  if (!comp_svg.isEmpty()) {
    h << "<div class=\"sec\"><h2>试验机机架柔度补偿与横梁误差分析（Load-Frame Compliance）</h2>\n"
      << comp_svg << "</div>\n";
  }

  // 低周疲劳滞回环与寿命分析（如有）
  if (!lcf_svg.isEmpty()) {
    h << "<div class=\"sec\"><h2>低周疲劳循环滞回环与 Coffin-Manson 寿命预估（LCF Hysteresis）</h2>\n"
      << lcf_svg << "</div>\n";
  }

  // 参数化 DOE 与网格收敛性验证（如有）
  if (!doe_svg.isEmpty()) {
    h << "<div class=\"sec\"><h2>参数化虚拟试验矩阵与网格收敛性验证（DOE Sweep）</h2>\n"
      << doe_svg << "</div>\n";
  }

  // 电液伺服 PID 闭环跟踪与阀饱和分析（如有）
  if (!servo_svg.isEmpty()) {
    h << "<div class=\"sec\"><h2>电液伺服 PID 闭环跟踪与控制器整定（Servo PID Tracking）</h2>\n"
      << servo_svg << "</div>\n";
  }

  // ISO 16842 平面双轴屈服面与五路径载荷包络（如有）
  if (!yield_svg.isEmpty()) {
    h << "<div class=\"sec\"><h2>ISO 16842 平面双轴屈服面分析（Hill48 vs. von Mises）</h2>\n"
      << yield_svg << "</div>\n";
  }

  // 高温持久蠕变（如有）
  if (!creep_svg.isEmpty()) {
    h << "<div class=\"sec\"><h2>高温持久蠕变三阶段演化与 Larson-Miller 寿命外推</h2>\n"
      << creep_svg << "</div>\n";
  }

  // 临氢 SSRT 氢脆敏感评估（如有）
  if (!hydrogen_svg.isEmpty()) {
    h << "<div class=\"sec\"><h2>临氢慢应变速率拉伸（SSRT）与氢脆敏感指数评估</h2>\n"
      << hydrogen_svg << "</div>\n";
  }

  // HSRC 迭代混合试验收敛（如有）
  if (!hsrc_svg.isEmpty()) {
    h << "<div class=\"sec\"><h2>HSRC 离线迭代混合试验与前馈逆补偿收敛曲线</h2>\n"
      << hsrc_svg << "</div>\n";
  }

  // 工程溯源表
  if (!req.build_summary.isEmpty()) {
    h << "<div class=\"sec\"><h2>仿真工程与不可变快照溯源（Contract v2）</h2><table>\n"
      << "<tr><th>条目</th><th>值</th></tr>\n"
      << "<tr><td>项目文件 (.gmp.yaml)</td><td class=\"mono\">"
      << html_escape(req.build_summary.value("project_path").toString()) << "</td></tr>\n"
      << "<tr><td>试样网格 (.msh)</td><td class=\"mono\">"
      << html_escape(req.build_summary.value("mesh_path").toString()) << " ("
      << req.build_summary.value("node_count").toInt() << " nodes / "
      << req.build_summary.value("element_count").toInt() << " elements, "
      << html_escape(req.build_summary.value("element_type").toString()) << ")</td></tr>\n"
      << "<tr><td>网格 SHA-256</td><td class=\"mono\">"
      << html_escape(req.build_summary.value("mesh_sha256").toString()) << "</td></tr>\n"
      << "<tr><td>求解输入配置 (.i)</td><td class=\"mono\">"
      << html_escape(req.build_summary.value("input_path").toString()) << "</td></tr>\n"
      << "<tr><td>Snapshot v2 目录</td><td class=\"mono\">"
      << html_escape(req.build_summary.value("snapshot_dir").toString()) << "</td></tr>\n"
      << "</table></div>\n";
  }

  h << "<div class=\"footer\">Generated by GMP-ISE 虚拟试样数字孪生仿真平台 · 自主多物理场有限元求解内核</div>\n"
    << "</div>\n</body>\n</html>\n";

  QString err;
  if (!save_text(req.output_html_path, html, &err)) {
    res.error = err;
    return res;
  }
  const QFileInfo fi(req.output_html_path);
  res.ok = true;
  res.html_path = fi.absoluteFilePath();
  res.file_size_bytes = fi.size();
  return res;
}

}  // namespace gmp
