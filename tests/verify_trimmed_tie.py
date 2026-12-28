"""E05AG check trimmed interface kinematics, work, reactions and displayed groups."""
from verify_shared_tie import ROOT, check


if __name__ == "__main__":
    folder = ROOT / "docs/p0-e05ag"
    check(folder, trimmed=True)
    check(folder / "offset", trimmed=True, keep=True)
