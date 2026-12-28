"""E05V partial coverage, free nodal forces and equilibrium check."""
from verify_tied_pressure import ROOT, verify


if __name__ == "__main__":
    folder = ROOT / "docs/p0-e05v"
    deck = (folder / "model.i").read_text(encoding="utf-8")
    if (deck.count("secondary_boundary = gmp_covered") != 3 or
            "included_boundaries = Upper" not in deck or
            "sidesets = gmp_covered" not in deck):
        raise ValueError("Missing restricted secondary mortar space")
    verify(folder, ROOT / "tests/fixtures/cae/partial-pressure.msh", label="E05V", partial=True)
