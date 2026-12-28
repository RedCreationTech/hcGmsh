#!/usr/bin/env python3
"""Run after blackbear-opt -i <deck>.i in each case directory, including both B1 decks."""

import csv
import json
import math
from pathlib import Path


def require(condition, message):
    if not condition:
        raise ValueError(message)


def near(value, target, tolerance, label):
    require(abs(value - target) <= tolerance,
            f"{label} = {value:.9g}, expected {target:.9g} ± {tolerance:.3g}")


def read_csv(path, fields):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        reader = csv.DictReader(stream, skipinitialspace=True, strict=True)
        missing = set(fields.split()) - set(reader.fieldnames or [])
        require(not missing, f"{path.name} missing {sorted(missing)}")
        rows = []
        for line, row in enumerate(reader, 2):
            try:
                values = {key: float(row[key]) for key in fields.split()}
            except (ValueError, TypeError):
                raise ValueError(f"{path.name} line {line} has invalid data") from None
            require(all(map(math.isfinite, values.values())),
                    f"{path.name} line {line} has nonfinite data")
            rows.append(values)
    require(rows, f"{path.name} is empty")
    return rows


def history(folder, deck, fields, steps, dt):
    rows = read_csv(folder / f"{deck}_out.csv", "time " + fields)
    if rows[0]["time"] == 0:
        rows = rows[1:]
    require(len(rows) == steps, f"{deck} expected {steps} completed steps, found {len(rows)}")
    for i, row in enumerate(rows, 1):
        near(row["time"], i * dt, 1e-7, f"{deck} step {i} time")
    return rows


def profile(folder, deck, fields, length, count, step=1):
    prefix = f"{deck}_out_profile_"
    paths = [p for p in folder.glob(prefix + "*.csv")
             if p.stem[len(prefix):].isdigit() and int(p.stem[len(prefix):]) == step]
    require(len(paths) == 1, f"{deck} expected one profile for step {step}, found {len(paths)}")
    rows = read_csv(paths[0], "x " + fields)
    require(len(rows) == count, f"{paths[0].name} expected {count} points")
    for i, row in enumerate(rows):
        near(row["x"], length * i / (count - 1), 1e-8, f"{paths[0].name} x[{i}]")
    return rows


def steady_heat(x):
    return 293.15 + 80 * x + 500 * x * (1 - x)


def transient_heat(x, step, continuous=False):
    # Sine series for the initial deficit from steady state. Each mode decays
    # by backward Euler or, for the continuous-time check, by an exponential.
    deficit = 0.0
    for n in range(1, 101):
        k = math.pi * n
        sign = (-1) ** n
        amplitude = -160 * sign / k + 2000 * (1 - sign) / k**3
        rate = 2 * k**2 * 18000 / (2400 * 900)
        decay = math.exp(-step * rate) if continuous else (1 + rate) ** (-step)
        deficit += amplitude * math.sin(k * x) * decay
    return steady_heat(x) - deficit


def check_heat(folder):
    fields = "T_mid T_avg T_max"
    steady = read_csv(folder / "b1_steady_heat_out.csv", fields)[-1]
    line = profile(folder, "b1_steady_heat", "T", 1, 41)
    errors = [abs(p["T"] / steady_heat(p["x"]) - 1) for p in line]
    errors.append(abs(steady["T_mid"] / 458.15 - 1))
    require(max(errors) < 0.001, f"Steady temperature error {max(errors):.5%} exceeds limit")
    near(steady["T_avg"], 333.15 + 500 / 6, 0.4, "Steady mean temperature")
    near(steady["T_max"], steady_heat(0.58), 0.4, "Steady peak temperature")

    rows = history(folder, "b1_transient_heat", fields, 20, 18000)
    worst = 0.0
    for step, row in enumerate(rows, 1):
        line = profile(folder, "b1_transient_heat", "T", 1, 41, step)
        temperatures = [p["T"] for p in line]
        error = max(abs(p["T"] - transient_heat(p["x"], step)) for p in line)
        worst = max(worst, error)
        near(error, 0, 0.5, f"Step {step} backward Euler profile error (K)")
        near(row["T_mid"], temperatures[20], 0.002, f"Step {step} midpoint")
        mean = (sum(temperatures) - (temperatures[0] + temperatures[-1]) / 2) / 40
        near(row["T_avg"], mean, 0.002, f"Step {step} mean")
        # ElementExtremeValue samples inside elements, including near the hot end.
        peak = max(max(a, b) - abs(a - b) * (1 - 1 / math.sqrt(3)) / 2
                   for a, b in zip(temperatures, temperatures[1:]))
        near(row["T_max"], peak, 0.01, f"Step {step} quadrature maximum")
    exact = transient_heat(0.5, 20, continuous=True)
    near(rows[-1]["T_mid"], exact, 2, "Final midpoint vs continuous solution (K)")
    return {"steady_mid_K": steady["T_mid"], "steady_max_error_pct": 100 * max(errors),
            "transient_mid_K": rows[-1]["T_mid"], "continuous_mid_K": exact,
            "max_backward_euler_error_K": worst}


def beam_deflection(x):
    # Integrate -(x-s) w (2-s)^2 / (2 E(s) I) over both segments.
    def integral(s):
        return (2 - s)**4 / 4 + (x - 2) * (2 - s)**3 / 3

    interface = integral(min(1, x))
    return -50000 / (2 * (0.2**3 / 12)) * (
        (integral(0) - interface) / 30e9 + (interface - integral(x)) / 45e9)


def check_beam(folder):
    row = read_csv(folder / "b2_hetero_beam_out.csv", "tip_disp_y mid_disp_y max_sxx")[-1]
    line = profile(folder, "b2_hetero_beam", "disp_y", 2, 41)
    tip = beam_deflection(2)
    near(line[0]["disp_y"], 0, 1e-9, "Clamp displacement")
    for key, i in (("mid_disp_y", 20), ("tip_disp_y", 40)):
        reference = beam_deflection(i / 20)
        near(row[key], reference, 0.03 * abs(reference), key)
        near(row[key], line[i]["disp_y"], 1e-7, key + " vs profile")
    error = max(abs(p["disp_y"] - beam_deflection(p["x"])) for p in line)
    near(error, 0, 0.03 * abs(tip), "Beam profile error (m)")
    # The clamp introduces a local stress concentration around the nominal 15 MPa.
    require(10e6 < row["max_sxx"] < 35e6, "Peak bending stress outside 10–35 MPa")
    return {"tip_m": row["tip_disp_y"], "reference_tip_m": tip,
            "mid_m": row["mid_disp_y"], "reference_mid_m": beam_deflection(1),
            "max_profile_error_m": error, "max_sxx_Pa": row["max_sxx"]}


def check_contact(folder):
    fields = "punch_disp_y concrete_top_y max_vm contact_pressure_max"
    rows = history(folder, "b3_contact_indentation", fields, 10, 0.1)
    previous = 0.0
    for row in rows:
        t = row["time"]
        pressure = row["contact_pressure_max"]
        near(row["punch_disp_y"], -0.001 * t, 1e-8, f"Punch stroke at t={t}")
        if t <= 0.5:
            near(pressure, 0, 1e3, f"Pressure before loading at t={t}")
            near(row["concrete_top_y"], 0, 1e-8, f"Precontact motion at t={t}")
            near(row["max_vm"], 0, 1e4, f"Precontact stress at t={t}")
        else:
            # Normalized penalty stiffness times overtravel bounds the pressure scale.
            travel = 0.001 * t - 0.0005
            require(pressure > previous and 0.5 < pressure / (1e11 * travel) < 1.2,
                    f"Unexpected contact pressure {pressure:g} Pa at t={t}")
            require(-travel < row["concrete_top_y"] < 0, f"Invalid compression at t={t}")
            require(0.1 * pressure < row["max_vm"] < 5 * pressure,
                    f"Invalid von Mises stress at t={t}")
            previous = pressure
    return {"stroke_m": rows[-1]["punch_disp_y"], "mean_top_motion_m": rows[-1]["concrete_top_y"],
            "max_pressure_Pa": previous, "max_vm_Pa": rows[-1]["max_vm"]}


def check_thm(folder):
    rows = history(folder, "b4_thm_concrete", "T_avg rh_avg stress_yy_avg", 10, 86400)
    for day, row in enumerate(rows, 1):
        line = profile(folder, "b4_thm_concrete", "T rh stress_yy", 0.3, 31, day)
        for point, temp, rh in ((line[0], 30 + 9 * day, 0.5), (line[-1], 30, 0.95)):
            near(point["T"], temp, 0.001, f"Day {day} surface temperature")
            near(point["rh"], rh, 1e-5, f"Day {day} surface humidity")
        require(all(25 <= p["T"] <= 120.001 and 0 <= p["rh"] <= 1 for p in line),
                f"Day {day} temperature or humidity outside physical limits")
        for key in ("T", "rh"):
            mean = (sum(p[key] for p in line) - (line[0][key] + line[-1][key]) / 2) / 30
            near(row[key + "_avg"], mean, 1e-4, f"Day {day} mean {key}")
        # Free in x, restrained in y and z. Mean stress is -E alpha ΔT / (1 - nu).
        stress = -30e9 * 1e-5 * (row["T_avg"] - 30) / (1 - 0.2)
        near(row["stress_yy_avg"], stress, 0.02 * abs(stress), f"Day {day} mean stress")
        # Element stresses sampled on a face can come from either adjacent element.
        for i, point in enumerate(line):
            adjacent = line[max(0, i - 1):i + 2]
            jump = max(abs(p["T"] - point["T"]) for p in adjacent)
            near(point["stress_yy"], -375000 * (point["T"] - 30),
                 375000 * (0.51 * jump + 0.01), f"Day {day} stress at x={point['x']}")
    require(30 < line[15]["T"] < 120 and 0.5 < rows[-1]["rh_avg"] < 0.95
            and line[1]["rh"] < 0.95,
            "Expected interior heating and drying")
    return {"mean_T_C": rows[-1]["T_avg"], "mean_rh": rows[-1]["rh_avg"],
            "mean_stress_yy_Pa": rows[-1]["stress_yy_avg"], "reference_stress_yy_Pa": stress}


CASES = {
    "B1_transient_heat": check_heat,
    "B2_hetero_beam": check_beam,
    "B3_contact_indentation": check_contact,
    "B4_thm_porous_concrete": check_thm,
}


def main():
    failed = False
    for name, check in CASES.items():
        folder = Path(__file__).resolve().parent / name
        try:
            report = {"case": name, "passed": True, "metrics": check(folder)}
        except (OSError, ValueError, csv.Error) as exc:
            failed = True
            message = f"Missing {Path(exc.filename).name}" if isinstance(exc, FileNotFoundError) else str(exc)
            report = {"case": name, "passed": False, "error": message}
        print(name, report.get("error", "PASS"))
        if folder.is_dir():
            (folder / "verification.json").write_text(
                json.dumps(report, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
