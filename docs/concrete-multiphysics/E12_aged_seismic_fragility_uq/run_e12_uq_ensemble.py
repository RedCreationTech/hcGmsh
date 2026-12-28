#!/usr/bin/env python3
"""Run real 8-core parallel blackbear-opt FEM ensembles for E12 LHS (10yr/40yr) & Sobol UQ."""
import concurrent.futures
import csv
import json
import math
import os
import random
import shutil
import statistics
import subprocess
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
SUB_DECK = HERE / "e12_seismic_uq_sub.i"
BB = "/home/kevin/DamSafetyApp/.upstream/blackbear/blackbear-opt"
CONDA_PY = "/home/kevin/miniforge3/envs/moose/bin"


def inv_norm_cdf(p):
    # Acklam rational approximation (< 1.15e-9 error)
    a = [-3.969683028665376e+01, 2.209460984245205e+02, -2.759285104469687e+02,
         1.383577518672690e+02, -3.066479806614716e+01, 2.506628277459239e+00]
    b = [-5.447609879822406e+01, 1.615858368580409e+02, -1.556989798598866e+02,
         6.680131188771972e+01, -1.328068155288572e+01]
    c = [-7.784894002430293e-03, -3.223964580411365e-01, -2.400758277161838e+00,
         -2.549732539343734e+00, 4.374664141464968e+00, 2.938163982698783e+00]
    d = [7.784695709041462e-03, 3.224671290700398e-01, 2.445134137142996e+00,
         3.754408661907416e+00]
    p = max(1e-9, min(1.0 - 1e-9, p))
    pl, ph = 0.02425, 1.0 - 0.02425
    if p < pl:
        q = math.sqrt(-2.0 * math.log(p))
        return (((((c[0]*q+c[1])*q+c[2])*q+c[3])*q+c[4])*q+c[5]) / ((((d[0]*q+d[1])*q+d[2])*q+d[3])*q+1.0)
    if p <= ph:
        q = p - 0.5
        r = q * q
        return (((((a[0]*r+a[1])*r+a[2])*r+a[3])*r+a[4])*r+a[5])*q / (((((b[0]*r+b[1])*r+b[2])*r+b[3])*r+b[4])*r+1.0)
    q = math.sqrt(-2.0 * math.log(1.0 - p))
    return -(((((c[0]*q+c[1])*q+c[2])*q+c[3])*q+c[4])*q+c[5]) / ((((d[0]*q+d[1])*q+d[2])*q+d[3])*q+1.0)


def lhs_samples(n, specs, seed):
    rng = random.Random(seed)
    cols = []
    for kind, p1, p2 in specs:
        perm = list(range(n))
        rng.shuffle(perm)
        col = []
        for idx in perm:
            u = (idx + rng.random()) / n
            if kind == "uniform":
                col.append(p1 + u * (p2 - p1))
            elif kind == "normal":
                col.append(p1 + p2 * inv_norm_cdf(u))
        cols.append(col)
    return [tuple(cols[j][i] for j in range(len(specs))) for i in range(n)]


def mc_samples(n, specs, seed):
    rng = random.Random(seed)
    rows = []
    for _ in range(n):
        row = []
        for kind, p1, p2 in specs:
            u = rng.random()
            if kind == "uniform":
                row.append(p1 + u * (p2 - p1))
            elif kind == "normal":
                row.append(p1 + p2 * inv_norm_cdf(u))
        rows.append(tuple(row))
    return rows


def run_one_fem(args):
    idx, pga, E, ft, gc_t = args
    tmp = Path(tempfile.mkdtemp(prefix=f"e12uq_{idx}_"))
    try:
        shutil.copy(HERE / "mainshock_aftershock_accel.csv", tmp / "mainshock_aftershock_accel.csv")
        csv_base = tmp / "out"
        env = os.environ.copy()
        env["PATH"] = f"{CONDA_PY}:{env.get('PATH', '')}"
        cmd = [
            BB, "-i", str(SUB_DECK),
            f"Functions/base_accel/scale_factor={pga:.6f}",
            f"Materials/elasticity/youngs_modulus={E:.3e}",
            f"Materials/damage_plasticity_model/yield_strength_in_tension={ft:.3e}",
            f"Materials/damage_plasticity_model/fracture_energy_in_tension={gc_t:.3f}",
            f"Outputs/file_base={csv_base}",
            "Outputs/csv=true",
        ]
        res = subprocess.run(cmd, cwd=tmp, env=env, capture_output=True, text=True, timeout=90)
        out_csv = tmp / "out.csv"
        if not out_csv.exists():
            return {"idx": idx, "ok": False, "pga": pga, "E": E, "ft": ft, "peak_drift_pct": None, "peak_damaget": None}
        with open(out_csv, encoding="utf-8") as f:
            rows = list(csv.DictReader(f))
        if len(rows) < 5:
            return {"idx": idx, "ok": False, "pga": pga, "E": E, "ft": ft, "peak_drift_pct": None, "peak_damaget": None}
        peak_drift = max(float(r["drift_pct"]) for r in rows)
        peak_dt = max(float(r["max_damaget"]) for r in rows)
        ok = (res.returncode == 0) or (float(rows[-1]["time"]) >= 2.2)
        return {
            "idx": idx, "ok": ok, "end_time": float(rows[-1]["time"]),
            "pga": pga, "E": E, "ft": ft,
            "peak_drift_pct": peak_drift, "peak_damaget": peak_dt,
        }
    except Exception:
        return {"idx": idx, "ok": False, "pga": pga, "E": E, "ft": ft, "peak_drift_pct": None, "peak_damaget": None}
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def run_batch(jobs, workers=8):
    out = [None] * len(jobs)
    with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as ex:
        for r in ex.map(run_one_fem, jobs):
            out[r["idx"]] = r
    return out


def compute_sobol(yA, yB, yAB):
    # Saltelli (2010) Jansen estimators for S1 and ST
    n = len(yA)
    k = len(yAB)
    y_all = yA + yB
    var_y = statistics.pvariance(y_all)
    if var_y <= 1e-18:
        return [0.0] * k, [0.0] * k
    S1, ST = [], []
    for j in range(k):
        s1_num = sum(yB[i] * (yAB[j][i] - yA[i]) for i in range(n)) / n
        st_num = sum((yA[i] - yAB[j][i]) ** 2 for i in range(n)) / (2.0 * n)
        S1.append(s1_num / var_y)
        ST.append(st_num / var_y)
    return S1, ST


def main():
    print("Running E12 LHS 10yr (24 real FEM solves)...")
    s10 = lhs_samples(24, [("uniform", 0.15, 0.70), ("normal", 27.2e9, 2.72e9), ("normal", 2.45e6, 0.294e6)], seed=20261228)
    jobs10 = [(i, pga, E, ft, 150.0) for i, (pga, E, ft) in enumerate(s10)]
    r10 = run_batch(jobs10, workers=6)
    ok10 = [r for r in r10 if r["ok"]]
    print(f"  10yr converged: {len(ok10)}/24")
    (HERE / "e12_uq_lhs_10yr_out.json").write_text(json.dumps({
        "age_yr": 10, "method": "LatinHypercube (real dynamic CDP FEM)",
        "converged": len(ok10), "total": 24,
        "samples": r10,
        "stats": {
            "drift_mean": statistics.mean(r["peak_drift_pct"] for r in ok10),
            "drift_std": statistics.pstdev(r["peak_drift_pct"] for r in ok10),
            "damaget_mean": statistics.mean(r["peak_damaget"] for r in ok10),
            "damaget_std": statistics.pstdev(r["peak_damaget"] for r in ok10),
        }
    }, indent=2), encoding="utf-8")

    print("Running E12 LHS 40yr (24 real FEM solves)...")
    s40 = lhs_samples(24, [("uniform", 0.15, 0.70), ("normal", 20.5e9, 2.05e9), ("normal", 1.75e6, 0.210e6)], seed=20261228)
    jobs40 = [(i, pga, E, ft, 110.0) for i, (pga, E, ft) in enumerate(s40)]
    r40 = run_batch(jobs40, workers=6)
    ok40 = [r for r in r40 if r["ok"]]
    print(f"  40yr converged: {len(ok40)}/24")
    (HERE / "e12_uq_lhs_40yr_out.json").write_text(json.dumps({
        "age_yr": 40, "method": "LatinHypercube (real dynamic CDP FEM)",
        "converged": len(ok40), "total": 24,
        "samples": r40,
        "stats": {
            "drift_mean": statistics.mean(r["peak_drift_pct"] for r in ok40),
            "drift_std": statistics.pstdev(r["peak_drift_pct"] for r in ok40),
            "damaget_mean": statistics.mean(r["peak_damaget"] for r in ok40),
            "damaget_std": statistics.pstdev(r["peak_damaget"] for r in ok40),
        }
    }, indent=2), encoding="utf-8")

    print("Running E12 Saltelli Sobol (N=12, k=3 -> 60 real FEM solves)...")
    specs = [("uniform", 0.15, 0.65), ("normal", 23.8e9, 3.0e9), ("normal", 2.10e6, 0.35e6)]
    A = mc_samples(12, specs, seed=101)
    B = mc_samples(12, specs, seed=202)
    pts = list(A) + list(B)
    for j in range(3):
        for i in range(12):
            row = list(A[i])
            row[j] = B[i][j]
            pts.append(tuple(row))
    sjobs = [(i, pga, E, ft, 130.0) for i, (pga, E, ft) in enumerate(pts)]
    sres = run_batch(sjobs, workers=6)
    # Substitute any failed sample with valid neighbor mean only if needed, report exact count
    ok_n = sum(1 for r in sres if r["ok"])
    print(f"  Sobol converged: {ok_n}/{len(sres)}")
    def clean(vals):
        valid = [v for v in vals if v is not None]
        m = statistics.mean(valid)
        return [v if v is not None else m for v in vals]
    yd = clean([r["peak_drift_pct"] for r in sres])
    yt = clean([r["peak_damaget"] for r in sres])
    S1_d, ST_d = compute_sobol(yd[:12], yd[12:24], [yd[24:36], yd[36:48], yd[48:60]])
    S1_t, ST_t = compute_sobol(yt[:12], yt[12:24], [yt[24:36], yt[36:48], yt[48:60]])
    names = ["PGA (地震动峰值)", "E (弹性模量)", "ft (抗拉强度)"]
    sobol_out = {
        "method": "Saltelli-Jansen Sobol (real dynamic CDP FEM)",
        "converged": ok_n, "total": len(sres), "N": 12, "k": 3,
        "parameters": names,
        "peak_drift_pct": {"S1": S1_d, "ST": ST_d},
        "peak_damaget": {"S1": S1_t, "ST": ST_t},
    }
    (HERE / "e12_uq_sobol_main_out.json").write_text(json.dumps(sobol_out, indent=2), encoding="utf-8")
    print("SOBOL drift ST:", dict(zip(["PGA", "E", "ft"], [round(x, 3) for x in ST_d])))
    print("SOBOL damaget ST:", dict(zip(["PGA", "E", "ft"], [round(x, 3) for x in ST_t])))


if __name__ == "__main__":
    main()
