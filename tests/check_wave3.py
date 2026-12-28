#!/usr/bin/env python3
"""Targeted CTest for Wave 3 concrete fracture & meso-scale benchmarks (E5, E6)."""
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WAVE_DIR = ROOT / "docs/concrete-multiphysics"

REQUIRED_DECKS = [
    "E5_quasibrittle_fracture_pf_czm/e5_czm_mode1_unit.i",
    "E5_quasibrittle_fracture_pf_czm/e5_czm_mode2_unit.i",
    "E5_quasibrittle_fracture_pf_czm/e5_pf_mode1_sen_main.i",
    "E5_quasibrittle_fracture_pf_czm/e5_pf_mode1_sen_sub.i",
    "E5_quasibrittle_fracture_pf_czm/e5_pf_mode2_sen_main.i",
    "E5_quasibrittle_fracture_pf_czm/e5_pf_mode2_sen_sub.i",
    "E5_quasibrittle_fracture_pf_czm/e5_pf_czm_l12_main.i",
    "E5_quasibrittle_fracture_pf_czm/e5_pf_czm_l12_sub.i",
    "E6_mesoscale_aggregate_itz/e6_meso_tension_50mm_main.i",
    "E6_mesoscale_aggregate_itz/e6_meso_tension_50mm_sub.i",
    "E6_mesoscale_aggregate_itz/e6_meso_tension_100mm_main.i",
    "E6_mesoscale_aggregate_itz/e6_meso_tension_100mm_sub.i",
    "E6_mesoscale_aggregate_itz/e6_meso_tension_200mm_main.i",
    "E6_mesoscale_aggregate_itz/e6_meso_tension_200mm_sub.i",
    "E6_mesoscale_aggregate_itz/e6_meso_senb_main.i",
    "E6_mesoscale_aggregate_itz/e6_meso_senb_sub.i",
]

REQUIRED_MESHES = [
    "E6_mesoscale_aggregate_itz/meso_tension_50mm.msh",
    "E6_mesoscale_aggregate_itz/meso_tension_100mm.msh",
    "E6_mesoscale_aggregate_itz/meso_tension_200mm.msh",
    "E6_mesoscale_aggregate_itz/meso_senb_beam.msh",
]


def main():
    for rel in REQUIRED_DECKS:
        p = WAVE_DIR / rel
        assert p.exists(), f"Missing Wave 3 deck: {p}"
        txt = p.read_text(encoding="utf-8")
        assert txt.count("[") == txt.count("]"), f"Unbalanced HIT brackets in {p}"

    for rel in REQUIRED_MESHES:
        p = WAVE_DIR / rel
        assert p.exists() and p.stat().st_size > 1000, f"Missing Wave 3 mesh: {p}"

    subprocess.run([sys.executable, str(WAVE_DIR / "verify_wave3.py")], check=True)

    for suite in ("E5_quasibrittle_fracture_pf_czm", "E6_mesoscale_aggregate_itz"):
        vj = json.loads((WAVE_DIR / suite / "verification.json").read_text(encoding="utf-8"))
        assert vj.get("passed") is True, f"{suite} verification failed"

    print("check_wave3 PASS (16 input files + 4 Gmsh meshes + 2 verification.json suites)")


if __name__ == "__main__":
    main()
