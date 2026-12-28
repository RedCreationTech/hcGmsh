"""E05AD verify the L-shaped mixed mesh, free nodes and overlapping projections."""
from verify_shared_tie import ROOT, check


if __name__ == "__main__":
    check(ROOT / "docs/p0-e05ad", notched=True)
