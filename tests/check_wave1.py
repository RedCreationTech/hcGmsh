"""Targeted Wave 1 deck and verifier regression. Only temporary files receive results."""

import csv
import json
import math
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

SOURCE = Path(__file__).resolve().parents[1] / "docs" / "concrete-multiphysics"
sys.path.insert(0, str(SOURCE))
import verify_wave1 as wave


def write(folder, stem, columns, rows):
    with (folder / (stem + ".csv")).open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(columns.split())
        writer.writerows(rows)


def heat_fixtures(folder):
    rows = []
    degree = 0
    for step in range(1, 43):
        u = step / 3
        new = degree
        for _ in range(40):
            temp = 293.15 + new * 105 / 2.28
            k = u * math.exp(-u + 4000 / 293.15 - 4000 / temp) / 3
            new = (degree + k) / (1 + k)
        degree = new
        rows.append((14400 * step, temp, degree, temp - 293.15, 0))
    write(folder, "e1_unit_adiabatic_out", "time T_core degree_core rise_exact error_K", rows)
    for mode, scale, drop in [("insulated", 0.95, 0.3), ("exposed", 0.9, 0.7)]:
        history = []
        name = f"e1_{mode}_out"
        for step, (time, _, a, rise, _) in enumerate(rows, 1):
            core = 293.15 + scale * rise
            delta = drop * rise
            stress = -3e5 * (core - delta - 293.15)
            history.append((time, core, a, core - delta, delta, stress, stress))
            write(folder, f"{name}_profile_{step:04}", "x T stress_yy",
                  [(j / 25, core - delta * j / 25, stress - 3e5 * delta * (1 - j / 25))
                   for j in range(26)])
        write(folder, name, "time T_core degree_core T_surf delta_T surf_syy max_tensile_syy", history)


def calibration_fixtures(folder):
    fields = "time strain_xx stress_xx damage_index"
    for mode, n, dt, sign in [("tension", 50, 1e-5, 1), ("compression", 80, 5e-5, -1)]:
        rows = []
        for i in range(1, n + 1):
            strain = sign * dt * i
            k = strain if sign > 0 else -strain * math.sqrt(0.08)
            a, b = (0.87, 20000) if sign > 0 else (0.65, 2150)
            intact = min(1, (1 - a) * 1e-4 / k + a * math.exp(b * (1e-4 - k)))
            rows.append((dt * i, strain, strain * 30e9 * intact, 1 - intact))
        write(folder, f"e4_mazars_{mode}_unit_out", fields, rows)
    write(folder, "e4_mazars_tensile_bar_out", fields + " disp_x react_x band_damage outer_damage",
          [(i * 1e-7, i * 1e-6, 1e6, i / 2000, i * 1e-7, min(i, 200 - i) * 6.6, i / 210, 0)
           for i in range(1, 201)])
    for case, dt, sign, peak, tail, volume in [
            ("uniaxial_tension", 2, 1, 3.49467, 0.88136, 0.00330014),
            ("uniaxial_compression", 10, -1, 28.45122, 3.22426, 0.00448447),
            ("comp_dilatancy_high", 10, -1, 28.45, 3.22, 0.009)]:
        write(folder, f"e4_cdp_{case}_out", fields + " volumetric_strain plastic_strain_xx",
              [(i * dt, sign * i * 1e-4, sign * (3.17 if i == 1 else tail if i == 50 else peak),
                i / 60, volume * i / 50, sign * i * 5e-5) for i in range(1, 51)])


def asr_fixtures(folder):
    fields = "time damage_index stress_xx stress_yy stress_zz "
    for case, dt in wave.CUBE_DAYS.items():
        sx, sy, weights = {
            "uniaxial_5mpa": (-5e6, 0, (0.12, 0.44, 0.44)),
            "uniaxial_50mpa": (-50e6, 0, (0.02, 0.49, 0.49)),
            "biaxial_5mpa": (-5e6, -5e6, (0.15, 0.15, 0.7)),
        }.get(case, (0, 0, (1 / 3,) * 3))
        rows = []
        old = accepted = 0
        for i in range(1, math.ceil(365 / dt) + 1):
            day = min(365, i * dt)
            extent = 1 - math.exp(-day / 55)
            v = 0.00262 * 0.98**4 * extent
            x, y, z = [v * w for w in weights]
            if z > 1e-4 and z - old >= 1e-6:
                accepted += z - old
            old = z
            rows.append((day * 86400, accepted / (accepted + 0.003), sx, sy, 0,
                         extent, v, x, y, z, x, y, z))
        write(folder, f"e7_asr_{case}_out", fields + "ASR_extent ASR_volumetric_strain "
              "ASR_xx ASR_yy ASR_zz strain_xx strain_yy strain_zz", rows)
    write(folder, "e7_asr_cylinder_full_out", fields +
          "ASR_ex ASR_vstrain ASR_strain_xx ASR_strain_yy ASR_strain_zz steel_hoop",
          [(i * 432000, i / 200, -1e6, -20e6, -1e6, i / 100, 0.001, 5e-4, 0, 5e-4, 5e6)
           for i in range(1, 74)])


def test():
    solver = shutil.which("blackbear-opt")
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp) / "docs" / SOURCE.name
        for name, (_, decks) in wave.SUITES.items():
            folder = root / name
            folder.mkdir(parents=True)
            for stem in decks:
                src = SOURCE / name / (stem + ".i")
                text = src.read_text()
                assert "exodus = true" in text and "csv = true" in text
                if "mesh_contact.e" in text:
                    mesh = Path(text.split("file = ")[1].splitlines()[0])
                    (folder / mesh).parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy(src.parent / mesh, folder / mesh)
                if solver:
                    shutil.copy(src, folder)
                    subprocess.run([solver, "-i", src.name], cwd=folder, check=True)
        heat, calibration, asr = (root / name for name in wave.SUITES)
        if not solver:
            print("blackbear-opt unavailable, testing CSV fixtures")
            heat_fixtures(heat)
            calibration_fixtures(calibration)
            asr_fixtures(asr)
        status = wave.main(root)
        reports = [json.loads((root / name / "verification.json").read_text()) for name in wave.SUITES]
        assert status == 0 and all(r["passed"] for r in reports), [r["errors"] for r in reports]
        if not solver:
            assert reports[2]["comparison"]["issue_454"]["consistent_with_increment_loss"]
        # Corrupt a temperature without changing the solver's reported error.
        path = heat / "e1_unit_adiabatic_out.csv"
        with path.open() as stream:
            rows = list(csv.reader(stream))
        rows[-1][rows[0].index("T_core")] = "300"
        with path.open("w", newline="") as stream:
            csv.writer(stream).writerows(rows)
        (asr / "e7_asr_cylinder_full_out.csv").unlink()
        assert wave.main(root) == 1
        assert "e1_unit_adiabatic" in json.loads((heat / "verification.json").read_text())["errors"]
        partial = json.loads((asr / "verification.json").read_text())
        assert not partial["passed"] and "issue_454" in partial["comparison"]


if __name__ == "__main__":
    test()
