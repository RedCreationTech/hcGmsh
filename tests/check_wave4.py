#!/usr/bin/env python3
"""Targeted CTest for Wave 4 concrete durability, extreme-env & seismic UQ benchmarks (E9-E12)."""
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WAVE_DIR = ROOT / "docs/concrete-multiphysics"

REQUIRED_DECKS = [
    "E9_nernst_planck_chloride/e9_natural_diffusion.i",
    "E9_nernst_planck_chloride/e9_ece_extraction.i",
    "E9_nernst_planck_chloride/e9_evap_clogging_guard.i",
    "E10_carbonation_corrosion_cracking/e10_carbonation_183d.i",
    "E10_carbonation_corrosion_cracking/e10_rust_expansion_pf_main.i",
    "E10_carbonation_corrosion_cracking/e10_rust_expansion_pf_sub.i",
    "E11_freezethaw_rive_damage/e11_freezethaw_cyclic.i",
    "E11_freezethaw_rive_damage/e11_rive_shield_nocreep.i",
    "E11_freezethaw_rive_damage/e11_rive_shield_elastic.i",
    "E11_freezethaw_rive_damage/e11_rive_shield_creep.i",
    "E12_aged_seismic_fragility_uq/e12_asr_age_10yr.i",
    "E12_aged_seismic_fragility_uq/e12_asr_age_40yr.i",
    "E12_aged_seismic_fragility_uq/e12_seismic_10yr.i",
    "E12_aged_seismic_fragility_uq/e12_seismic_40yr.i",
    "E12_aged_seismic_fragility_uq/e12_seismic_uq_sub.i",
    "E12_aged_seismic_fragility_uq/e12_uq_lhs_10yr.i",
    "E12_aged_seismic_fragility_uq/e12_uq_lhs_40yr.i",
    "E12_aged_seismic_fragility_uq/e12_uq_sobol_main.i",
]


def main():
    for rel in REQUIRED_DECKS:
        p = WAVE_DIR / rel
        assert p.exists(), f"Missing Wave 4 deck: {p}"
        txt = p.read_text(encoding="utf-8")
        assert txt.count("[") == txt.count("]"), f"Unbalanced HIT brackets in {p}"

    mesh = WAVE_DIR / "E10_carbonation_corrosion_cracking/cover_rebar_section.msh"
    assert mesh.exists() and mesh.stat().st_size > 1000, f"Missing E10 mesh: {mesh}"

    gm = WAVE_DIR / "E12_aged_seismic_fragility_uq/mainshock_aftershock_accel.csv"
    assert gm.exists() and gm.stat().st_size > 500, f"Missing E12 ground motion: {gm}"

    subprocess.run([sys.executable, str(WAVE_DIR / "verify_wave4.py")], check=True)

    for suite in (
        "E9_nernst_planck_chloride",
        "E10_carbonation_corrosion_cracking",
        "E11_freezethaw_rive_damage",
        "E12_aged_seismic_fragility_uq",
    ):
        vj = json.loads((WAVE_DIR / suite / "verification.json").read_text(encoding="utf-8"))
        assert vj.get("passed") is True, f"{suite} verification failed"

    print("check_wave4 PASS (18 input files + Gmsh mesh + ground motion + 4 verification.json suites)")


if __name__ == "__main__":
    main()
