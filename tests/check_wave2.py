#!/usr/bin/env python3
"""Targeted CTest for Wave 2 concrete multiphysics benchmarks (E2, E3, E8)."""
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WAVE_DIR = ROOT / "docs/concrete-multiphysics"

REQUIRED_DECKS = [
    "E2_maqbeth_thermal_moisture/e2_maqbeth_kodur_mensi.i",
    "E2_maqbeth_thermal_moisture/e2_maqbeth_asce_mensi.i",
    "E2_maqbeth_thermal_moisture/e2_maqbeth_eurocode_mensi.i",
    "E2_maqbeth_thermal_moisture/e2_maqbeth_kodur_xi.i",
    "E2_maqbeth_thermal_moisture/e2_maqbeth_kodur_bazant.i",
    "E3_restrained_ring_shrinkage_creep/e3_shrinkage_unit.i",
    "E3_restrained_ring_shrinkage_creep/e3_logcreep_unit.i",
    "E3_restrained_ring_shrinkage_creep/e3_ring_elastic_shrinkage.i",
    "E3_restrained_ring_shrinkage_creep/e3_ring_creep_shrinkage.i",
    "E8_rebar_bondslip_restraint/e8_rebar_pullout_0deg.i",
    "E8_rebar_bondslip_restraint/e8_rebar_pullout_45deg.i",
    "E8_rebar_bondslip_restraint/e8_plain_asr_beam.i",
    "E8_rebar_bondslip_restraint/e8_reinforced_asr_beam.i",
]


def main():
    for rel in REQUIRED_DECKS:
        p = WAVE_DIR / rel
        assert p.exists(), f"Missing Wave 2 deck: {p}"
        txt = p.read_text(encoding="utf-8")
        assert txt.count("[") == txt.count("]"), f"Unbalanced HIT brackets in {p}"

    subprocess.run([sys.executable, str(WAVE_DIR / "verify_wave2.py")], check=True)

    for suite in ("E2_maqbeth_thermal_moisture", "E3_restrained_ring_shrinkage_creep", "E8_rebar_bondslip_restraint"):
        vj = json.loads((WAVE_DIR / suite / "verification.json").read_text(encoding="utf-8"))
        assert vj.get("passed") is True, f"{suite} verification failed"

    print("check_wave2 PASS (13 decks + 3 verification.json suites)")


if __name__ == "__main__":
    main()
