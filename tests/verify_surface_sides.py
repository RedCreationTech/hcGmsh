"""Compare face colors in the published E03J recording using FFmpeg."""
import hashlib
import json
from pathlib import Path
import subprocess

FOLDER = Path(__file__).resolve().parents[1] / "docs/p0-e03j"


def verify():
    movie = FOLDER / "E03J.mp4"
    timeline = json.loads((FOLDER / "timeline.json").read_text(encoding="utf-8"))
    if hashlib.sha256(movie.read_bytes()).hexdigest() != timeline["sha256"]:
        raise ValueError("MP4 does not match its cue sheet")
    rows = {row["id"]: row for row in timeline["rows"]}
    # Locations inside the projected faces, away from the outline, cursor
    # and prompt buttons on this recording's 1368 x 804 canvas.
    centers = {"interface": (820, 400), "top": (814, 266), "right": (926, 510)}
    for cue, offset, wanted in [
        ("E03J-04", .20, {"interface": "brown"}),
        ("E03J-06", .95, {"interface": "purple"}),
        ("E03J-10", .40, {"top": "brown", "right": "brown"}),
        ("E03J-11", .85, {"top": "brown", "right": "purple"}),
    ]:
        time = rows[cue]["end"] - offset
        frame = subprocess.check_output([
            "ffmpeg", "-v", "error", "-ss", str(time), "-i", str(movie),
            "-frames:v", "1", "-pix_fmt", "rgb24", "-f", "rawvideo", "-",
        ])
        if len(frame) != 1368 * 804 * 3:
            raise ValueError("Unexpected frame dimensions")
        for face, color in wanted.items():
            x, y = centers[face]
            matches = 0
            for v in range(y - 6, y + 7):
                for u in range(x - 6, x + 7):
                    i = 3 * (1368 * v + u)
                    r, g, b = frame[i:i + 3]
                    if color == "purple":
                        matches += b > r + 20 and r > g + 45
                    else:
                        matches += r > g + 45 and g > b + 25
            if matches < 140:
                raise ValueError(f"Expected {color} on {face} at {time:.2f}s, matched {matches}/169")
        print(f"Surface capture PASS {cue} at {time:.2f}s", *wanted.items())


if __name__ == "__main__":
    verify()
