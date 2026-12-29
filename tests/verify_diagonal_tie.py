"""E05AL. Verify the coincident warped panels and the inclined common edge."""
from verify_shared_tie import ROOT, check


if __name__ == "__main__":
    check(ROOT / "docs/p0-e05al", diagonal=True)
