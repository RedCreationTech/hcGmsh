"""E05AB independently verify the split interface and displayed node sets."""
from verify_shared_tie import ROOT, check


if __name__ == "__main__":
    check(ROOT / "docs/p0-e05ab", split=True)
