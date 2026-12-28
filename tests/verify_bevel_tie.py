"""E05AH check bevel interface kinematics, work, reactions and displayed groups."""
from verify_shared_tie import ROOT, check


if __name__ == "__main__":
    folder = ROOT / "docs/p0-e05ah"
    check(folder, bevel=True)
    check(folder / "offset", bevel=True, keep=True)
