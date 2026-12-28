"""E05AC verify all-shared mixed elements and the saved result group."""
from verify_shared_tie import ROOT, check


if __name__ == "__main__":
    check(ROOT / "docs/p0-e05ac", full=True)
