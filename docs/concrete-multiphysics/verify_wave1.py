#!/usr/bin/env python3
"""Validate default blackbear-opt CSV outputs beside the Wave 1 input files."""

import csv
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parent
DAY = 86400
T0 = 293.15
FULL_RISE = 1.05e8 / (2400 * 950)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def near(value, expected, tolerance, label):
    require(abs(value - expected) <= tolerance,
            f"{label}: got {value:.10g}, expected {expected:.10g} ± {tolerance:g}")


def read(path, fields):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        reader = csv.DictReader(stream, skipinitialspace=True, strict=True)
        missing = set(fields.split()) - set(reader.fieldnames or [])
        require(not missing, f"{path.name} missing columns {sorted(missing)}")
        rows = []
        for i, row in enumerate(reader, 2):
            try:
                values = {key: float(val) for key, val in row.items()}
            except (TypeError, ValueError):
                raise ValueError(f"{path.name} invalid data on line {i}") from None
            require(all(map(math.isfinite, values.values())), f"{path.name} nonfinite line {i}")
            rows.append(values)
    require(rows, f"{path.name} is empty")
    return rows


def history(folder, deck, fields, dt, end):
    rows = read(folder / f"{deck}_out.csv", "time " + fields)
    if rows[0]["time"] == 0:
        rows = rows[1:]
    steps = math.ceil(end / dt - 1e-10)
    require(len(rows) == steps, f"expected {steps} completed steps, found {len(rows)}")
    for i, row in enumerate(rows, 1):
        expected = min(i * dt, end)
        near(row["time"], expected, max(1e-13, expected * 1e-9), f"time at step {i}")
    return rows


def increasing(rows, key):
    old = 0
    for row in rows:
        value = row[key]
        require(old - 1e-9 <= value <= 1 + 1e-9, f"{key} decreased or out of bounds at {row['time']}")
        old = value


def adiabatic_reference(t, previous):
    # Eliminate T using exact energy conservation. Solve the scalar backward
    # Euler equation independently of both output columns by bisection.
    u = t / 43200
    lo, hi = previous, 1.0
    for _ in range(55):
        a = (lo + hi) / 2
        temp = T0 + FULL_RISE * a
        increment = (1 - a) * u * math.exp(-u + 4000 * (1 / T0 - 1 / temp)) / 3
        if a - previous > increment:
            hi = a
        else:
            lo = a
    return (lo + hi) / 2


def check_heat(folder, deck):
    unit = deck == "e1_unit_adiabatic"
    extra = "rise_exact error_K" if unit else "T_surf delta_T surf_syy max_tensile_syy"
    rows = history(folder, deck, "T_core degree_core " + extra, 14400, 7 * DAY)
    increasing(rows, "degree_core")
    previous = 0
    rates = []
    for row in rows:
        rates.append((row["degree_core"] - previous) * 1.05e8 / 14400)
        previous = row["degree_core"]
    peak_hour = (rates.index(max(rates)) + 1) * 4
    rise = max(r["T_core"] for r in rows) - T0
    require(12 <= peak_hour <= 24 and 25 <= rise <= 45, "unexpected hydration peak or core rise")
    metrics = dict(peak_rise_K=rise, peak_heat_rate_W_m3=max(rates), peak_rate_hour=peak_hour)
    if unit:
        a, worst = 0, 0
        for r in rows:
            a = adiabatic_reference(r["time"], a)
            near(r["degree_core"], a, 1e-7, "adiabatic degree")
            near(r["rise_exact"], FULL_RISE * a, 1e-5, "predicted rise")
            near(r["error_K"], 0, 1e-5, "reported energy error")
            worst = max(worst, abs(r["T_core"] - T0 - FULL_RISE * a))
        near(worst, 0, 1e-5, "maximum temperature error")
        return dict(metrics, max_error_K=worst, full_hydration_rise_K=FULL_RISE)

    prefix = deck + "_out_profile_"
    profiles = {int(p.stem[len(prefix):]): p for p in folder.glob(prefix + "*.csv")
                if p.stem[len(prefix):].isdigit()}
    require(set(range(1, 43)).issubset(profiles), "expected line profiles for steps 1 through 42")
    relief = []
    for step, r in enumerate(rows, 1):
        line = read(profiles[step], "x T stress_yy")
        require(len(line) == 26, f"profile {step} must have 26 points")
        for i, p in enumerate(line):
            near(p["x"], i / 25, 1e-8, f"profile {step} x[{i}]")
        near(line[0]["T"], r["T_core"], 1e-5, "profile core")
        near(line[-1]["T"], r["T_surf"], 1e-5, "profile surface")
        near(line[-1]["stress_yy"], r["surf_syy"], 1, "profile surface stress")
        relief.append(r["surf_syy"] - line[0]["stress_yy"])
        near(r["delta_T"], r["T_core"] - r["T_surf"], 1e-5, "gradient")
        require(r["max_tensile_syy"] >= r["surf_syy"] - 1, "invalid maximum stress")
        require(r["delta_T"] >= -1e-5 and r["T_surf"] >= T0 - 1e-5, "reversed heat flux")
    require(min(r["surf_syy"] for r in rows) < -1e5, "missing thermal restraint")
    require(max(relief) > 1e5, "surface should be less compressed than the core")
    return dict(metrics, peak_delta_K=max(r["delta_T"] for r in rows),
                peak_surface_minus_core_syy_Pa=max(relief),
                max_syy_Pa=max(r["max_tensile_syy"] for r in rows),
                min_surface_syy_Pa=min(r["surf_syy"] for r in rows))


def check_calibration(folder, deck):
    common = "stress_xx strain_xx damage_index"
    if deck.endswith("_bar"):
        rows = history(folder, deck, common + " react_x disp_x band_damage outer_damage", 1e-7, 2e-5)
        increasing(rows, "damage_index")
        r = rows[-1]
        near(r["disp_x"], 2e-5, 1e-10, "end travel")
        near(r["strain_xx"], 2e-4, 1e-7, "average strain")
        require(0 <= r["outer_damage"] < r["band_damage"] - 0.1 <= 0.9,
                "damage did not localize at the center")
        peak = max(abs(p["react_x"]) for p in rows)
        require(600 < peak < 750 and abs(r["react_x"]) < peak, "unexpected force response")
        return dict(peak_reaction_N=peak, band_damage=r["band_damage"], outer_damage=r["outer_damage"])

    tension = "tension" in deck
    sign = 1 if tension else -1
    mazars = "mazars" in deck
    if mazars:
        dt, end = (1e-5, 5e-4) if tension else (5e-5, 0.004)
    else:
        common += " volumetric_strain plastic_strain_xx"
        dt, end = (2, 100) if tension else (10, 500)
    rows = history(folder, deck, common, dt, end)
    increasing(rows, "damage_index")
    for r in rows:
        eps = sign * r["time"] * (1 if mazars else 0.005 / end)
        near(r["strain_xx"], eps, 1e-8, "axial strain")
        require(sign * r["stress_xx"] > 0, "incorrect axial stress sign")
        if mazars:
            # Compression activates the two lateral positive principal strains.
            k = eps if tension else -math.sqrt(2) * 0.2 * eps
            a, b = (0.87, 20000) if tension else (0.65, 2150)
            d = 0 if k <= 1e-4 else 1 - 1e-4 * (1 - a) / k - a * math.exp(-b * (k - 1e-4))
            near(r["damage_index"], d, 1e-5, "Mazars damage")
            near(r["stress_xx"], 30e9 * eps * (1 - d), 100, "Mazars stress (Pa)")
    peak = max(abs(r["stress_xx"]) for r in rows)
    last = rows[-1]
    require(last["damage_index"] > 0 and abs(last["stress_xx"]) < peak, "no softening")
    if mazars:
        return dict(peak_abs_stress_Pa=peak, final_damage=last["damage_index"])
    # BlackBear test/tests/damage_plasticity_model/gold/uniaxial_*_out.csv
    near(rows[0]["stress_xx"], sign * 3.17, 1e-4, "elastic stress (MPa)")
    require(sign * last["plastic_strain_xx"] > 0, "missing plastic strain")
    if not deck.endswith("_high"):
        near(peak, 3.49466936 if tension else 28.45121989, 0.01, "CDP peak (MPa)")
        near(last["stress_xx"], 0.88136184 if tension else -3.22425505, 0.01, "CDP tail (MPa)")
        near(last["volumetric_strain"], 0.00330014 if tension else 0.00448447, 1e-5, "CDP volume")
    return dict(peak_abs_stress_MPa=peak, final_damage=last["damage_index"],
                volumetric_strain=last["volumetric_strain"])


CUBE_DAYS = {"free": 2.5, "uniaxial_5mpa": 2.5, "uniaxial_50mpa": 2.5,
             "biaxial_5mpa": 2.5, "dt_coarse": 20, "dt_medium": 5, "dt_fine": 1}


def check_asr(folder, deck):
    case = deck[len("e7_asr_"):]
    fields = "damage_index stress_xx stress_yy stress_zz "
    if case == "cylinder_full":
        fields += "ASR_ex ASR_vstrain ASR_strain_xx ASR_strain_yy ASR_strain_zz steel_hoop"
        rows = history(folder, deck, fields, 5 * DAY, 365 * DAY)
        increasing(rows, "ASR_ex")
        increasing(rows, "damage_index")
        r = rows[-1]
        require(r["ASR_vstrain"] > 0 and r["damage_index"] > 0, "no concrete expansion or damage")
        require(r["stress_yy"] < 0 and r["steel_hoop"] > 0, "check axial loading and ring contact")
        return r

    fields += "ASR_extent ASR_volumetric_strain ASR_xx ASR_yy ASR_zz strain_xx strain_yy strain_zz"
    rows = history(folder, deck, fields, CUBE_DAYS[case] * DAY, 365 * DAY)
    for key in ("damage_index", "ASR_extent", "ASR_volumetric_strain"):
        increasing(rows, key)
    loads = {"uniaxial_5mpa": (-5, 0), "uniaxial_50mpa": (-50, 0), "biaxial_5mpa": (-5, -5)}
    sx, sy = loads.get(case, (0, 0))
    for r in rows:
        for axis, load in zip("xyz", (sx, sy, 0)):
            near(r["stress_" + axis * 2], load * 1e6, 10, f"{axis} traction (Pa)")
        near(r["ASR_xx"] + r["ASR_yy"] + r["ASR_zz"], r["ASR_volumetric_strain"],
             1e-9, "ASR trace")
        if not sx:
            near(r["ASR_xx"], r["ASR_zz"], 1e-9, "free isotropy")
            near(r["ASR_yy"], r["ASR_zz"], 1e-9, "free isotropy")
            near(r["strain_xx"], r["ASR_xx"], 1e-9, "stress-free strain")
            near(r["ASR_volumetric_strain"], 0.00262 * 0.98**4 * r["ASR_extent"],
                 1e-9, "free ASR volume")
    final = rows[-1]
    require(0 < final["ASR_volumetric_strain"] <= 0.00262, "invalid ASR volume")
    metrics = dict(final, dt_days=CUBE_DAYS[case])
    if sx:
        require(final["ASR_zz"] > final["ASR_xx"], "missing confinement response")
        near(final["ASR_yy"], final["ASR_xx" if sy else "ASR_zz"], 1e-8, "load symmetry")
    else:
        require(final["ASR_extent"] > 0.95, "incomplete free ASR reaction")
        # In free expansion the unconfined update adds each accepted increment
        # to an equivalent strain. Include the entire threshold-crossing step.
        previous = total = small = 0
        for r in rows:
            increment = r["ASR_xx"] - previous
            if r["ASR_xx"] > 1e-4:
                total += increment
                if 0 < increment < 1e-6:
                    small += increment
            previous = r["ASR_xx"]
        full = total / (total + 3e-3)
        filtered = (total - small) / (total - small + 3e-3)
        metrics.update(subthreshold_strain=small, damage_all_increments=full,
                       damage_filtered=filtered, damage_deficit=full - final["damage_index"])
        require(min(abs(final["damage_index"] - d) for d in (full, filtered)) < 1e-4,
                "damage inconsistent with either free microcracking update")
    return metrics


def compare(group, cases):
    if group == "E1":
        insulated, exposed = cases["e1_insulated"], cases["e1_exposed"]
        reduction = exposed["peak_delta_K"] - insulated["peak_delta_K"]
        require(reduction > 0 and insulated["peak_rise_K"] > exposed["peak_rise_K"],
                "insulation should reduce core-surface difference and retain heat")
        return {"gradient_reduction_K": reduction}
    if group == "E4":
        extra = (cases["e4_cdp_comp_dilatancy_high"]["volumetric_strain"]
                 - cases["e4_cdp_uniaxial_compression"]["volumetric_strain"])
        require(extra > 1e-5, "higher dilatancy did not increase volumetric strain")
        return {"extra_volumetric_strain": extra}

    free = cases["e7_asr_free"]
    weak = cases["e7_asr_uniaxial_5mpa"]
    strong = cases["e7_asr_uniaxial_50mpa"]
    biaxial = cases["e7_asr_biaxial_5mpa"]
    require(strong["ASR_xx"] < weak["ASR_xx"] < free["ASR_xx"] < weak["ASR_zz"]
            < biaxial["ASR_zz"], "unexpected direction of ASR redistribution")
    return {"biaxial_to_free_z_ratio": biaxial["ASR_zz"] / free["ASR_zz"]}


def compare_steps(steps):
    damage = [r["damage_index"] for r in steps]
    return {
        "damage_spread": max(damage) - min(damage),
        "damage_minus_1d": {str(r["dt_days"]): r["damage_index"] - damage[-1] for r in steps},
        "volume_minus_1d": {str(r["dt_days"]): r["ASR_volumetric_strain"]
                            - steps[-1]["ASR_volumetric_strain"] for r in steps},
        "consistent_with_increment_loss": any(r["damage_deficit"] > 1e-4 for r in steps),
    }


SUITES = {
    "E1_hydration_thermal_stress": (check_heat, [
        "e1_unit_adiabatic", "e1_insulated", "e1_exposed"]),
    "E4_mazars_cdp_calibration": (check_calibration, [
        "e4_mazars_tension_unit", "e4_mazars_compression_unit", "e4_mazars_tensile_bar",
        "e4_cdp_uniaxial_tension", "e4_cdp_uniaxial_compression", "e4_cdp_comp_dilatancy_high"]),
    "E7_confined_asr_wald": (check_asr, ["e7_asr_" + case for case in CUBE_DAYS] +
                             ["e7_asr_cylinder_full"]),
}


def main(root=ROOT):
    failed = False
    for name, (check, decks) in SUITES.items():
        folder = root / name
        cases, errors = {}, {}
        for deck in decks:
            try:
                cases[deck] = check(folder, deck)
            except (OSError, ValueError, csv.Error) as exc:
                errors[deck] = str(exc)
        comparison = {}
        if not errors:
            try:
                comparison = compare(name[:2], cases)
            except ValueError as exc:
                errors["comparison"] = str(exc)
        # The time-step study remains useful if the larger contact run is pending.
        study = ["e7_asr_dt_" + size for size in ("coarse", "medium", "fine")]
        if all(key in cases for key in study):
            comparison["issue_454"] = compare_steps([cases[key] for key in study])
        report = dict(passed=not errors, cases=cases, comparison=comparison, errors=errors)
        target = folder / "verification.json"
        target.write_text(json.dumps(report, indent=2, allow_nan=False) + "\n", encoding="utf-8")
        print(f"{name}: {'FAIL' if errors else 'PASS'} ({len(cases)}/{len(decks)} decks) -> {target}")
        failed |= bool(errors)
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
