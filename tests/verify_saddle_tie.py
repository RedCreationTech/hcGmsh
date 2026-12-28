"""E05AF check saddle interface kinematics, work, reactions and displayed groups."""
from verify_shared_tie import ROOT, check


if __name__ == "__main__":
    check(ROOT / "docs/p0-e05af", saddle=True)
