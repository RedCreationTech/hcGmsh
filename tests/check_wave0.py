"""Exercise Wave 0 references and reports without writing into the source tree."""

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
import verify_wave0 as wave


def write(path, header, rows):
    with path.open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(header.split())
        writer.writerows(rows)


def heat_step(old):
    # Independent 1D linear elements with a consistent mass matrix and backward Euler.
    mass = 2400 * 900 / (6 * 18000)
    stiffness = 2 * 40**2
    off = mass - stiffness
    diagonal = [4 * mass + 2 * stiffness] * 39
    rhs = [2000 + mass * (a + 4 * b + c) for a, b, c in zip(old, old[1:], old[2:])]
    rhs[0] -= off * 293.15
    rhs[-1] -= off * 373.15
    for i in range(1, len(rhs)):
        factor = off / diagonal[i - 1]
        diagonal[i] -= factor * off
        rhs[i] -= factor * rhs[i - 1]
    rhs[-1] /= diagonal[-1]
    for i in range(len(rhs) - 2, -1, -1):
        rhs[i] = (rhs[i] - off * rhs[i + 1]) / diagonal[i]
    return [293.15, *rhs, 373.15]


def fixtures(root):
    heat, beam, contact, thm = (root / name for name in wave.CASES)
    for mode, steps in (("steady", 1), ("transient", 20)):
        base = f"b1_{mode}_heat_out"
        history = []
        x = [i / 40 for i in range(41)]
        t = [293.15] * 41
        for step in range(1, steps + 1):
            t = [293.15 + 580 * p - 500 * p**2 for p in x] if mode == "steady" else heat_step(t)
            write(heat / f"{base}_profile_{step:04}.csv", "x T", zip(x, t))
            peak = max((a + b + abs(a - b) / math.sqrt(3)) / 2 for a, b in zip(t, t[1:]))
            history.append((step * 18000, t[20], (sum(t) - 333.15) / 40, peak))
        write(heat / f"{base}.csv", "time T_mid T_avg T_max", history)
    write(beam / "b2_hetero_beam_out.csv", "time tip_disp_y mid_disp_y max_sxx",
          [(1, -0.00489583333333, -0.00177083333333, 15e6)])
    write(beam / "b2_hetero_beam_out_profile_0001.csv", "x disp_y",
          [(i / 20, wave.beam_deflection(i / 20)) for i in range(41)])
    write(contact / "b3_contact_indentation_out.csv",
          "time punch_disp_y concrete_top_y max_vm contact_pressure_max",
          [(i / 10, -i * 1e-4, -j * 1e-5, j * 7e6, j * 9e6)
           for i in range(11) for j in [max(0, i - 5)]])
    write(thm / "b4_thm_concrete_out.csv", "time T_avg rh_avg stress_yy_avg",
          [(i * 86400, 30 + 4.5 * i, 0.725, -375000 * 4.5 * i) for i in range(1, 11)])
    for i in range(1, 11):
        write(thm / f"b4_thm_concrete_out_profile_{i:04}.csv", "x T rh stress_yy",
              [(j / 100, 30 + i * (30 - j) * 0.3, 0.5 + j * 0.015, -112500 * i * (30 - j))
               for j in range(31)])


def test():
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        verify = shutil.copy(SOURCE / "verify_wave0.py", root)
        solver = shutil.which("blackbear-opt")
        for name in wave.CASES:
            folder = root / name
            folder.mkdir()
            if solver:
                for deck in (SOURCE / name).glob("*.i"):
                    shutil.copy(deck, folder)
                    subprocess.run([solver, "-i", deck.name], cwd=folder, check=True)
        if not solver:
            print("Testing CSV fixtures without blackbear-opt")
            fixtures(root)
        subprocess.run([sys.executable, verify], check=True)
        for name in wave.CASES:
            assert json.loads((root / name / "verification.json").read_text())["passed"]
        # A single bad value must fail the run and refresh the case report.
        heat = root / "B1_transient_heat"
        write(heat / "b1_steady_heat_out.csv", "T_mid T_avg T_max", [(458.7, 416.48, 461.35)])
        result = subprocess.run([sys.executable, verify])
        assert result.returncode == 1
        report = json.loads((heat / "verification.json").read_text())
        assert not report["passed"] and "Steady temperature" in report["error"]


if __name__ == "__main__":
    test()
