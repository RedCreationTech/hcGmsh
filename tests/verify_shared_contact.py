"""E05AO. Two contact pairs share a law but have separate penalty scales."""
from pathlib import Path

from verify_friction_slide import check

if __name__ == "__main__":
    check(Path(__file__).resolve().parents[1] / "docs/p0-e05ao", shared=True)
