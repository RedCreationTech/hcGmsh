"""Verify a targeted Qt recording, then encode chapters and an offline review page."""
import argparse
import json
import re
from pathlib import Path
import subprocess
import tempfile

from assemble_r14_r24 import digest, probe
from encode_part_ui_tour import encode
from render_cae_review import markdown, render

ROOT = Path(__file__).resolve().parents[1]


def build(batch, sessions, font, discard_frames=False):
    out = ROOT / "docs" / ("p0-" + batch.lower())
    note = (out / "verification.md").read_text(encoding="utf-8")
    captures = {}
    stages, groups, checks, labels = [], [], [], []
    for spec in sessions:
        name, title, folder = spec.split("=", 2)
        work = Path(folder).resolve()
        frames, = work.glob("*/steps.txt")
        log = (work / "tour.log").read_text(encoding="utf-8")
        # A successful rollback test can log the MCP code REGENERATION_FAILED.
        # Keep rejecting standalone failure markers such as "[tour] FAILED".
        if name + " PASS" not in log or re.search(r"\bFAILED\b", log):
            raise ValueError(name)
        checks += [name] + [line for line in log.splitlines()
                            if " PASS" in line or "MCP 只读自测通过" in line]
        if discard_frames:
            if frames.is_symlink() or frames.parent.is_symlink():
                raise ValueError("Refusing to clean a linked capture directory")
            for path in frames.parent.glob("*.jpg"):
                if path.stem.isdecimal() and path.is_file() and not path.is_symlink():
                    captures[path] = path.stat()
        stages.append((frames.parent, title))
        groups.append(dict(id=frames.parent.name, title=title))
        for step in frames.read_text(encoding="utf-8").splitlines():
            labels.append((groups[-1], step.split(" ", 1)[1]))
    if not any("MCP" in line for line in checks) or not any(batch + " PASS" in line for line in checks):
        raise ValueError("Missing batch or MCP checks")
    # A failed encode or incomplete timeline must not replace the last good run.
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        staged = Path(tmp)
        publish(staged, batch, font, stages, labels, groups, checks, note)
        for name in (batch + ".mp4", "timeline.json", "checks.txt", "index.html"):
            (staged / name).replace(out / name)
    for path, original in captures.items():
        if path.parent.is_symlink() or path.is_symlink() or not path.exists():
            continue
        current = path.stat()
        if (current.st_dev, current.st_ino, current.st_mtime_ns, current.st_size) == (
                original.st_dev, original.st_ino, original.st_mtime_ns, original.st_size):
            path.unlink()


def publish(out, batch, font, stages, labels, groups, checks, note):
    film = out / (batch + ".mp4")
    encode(ROOT, film, font, batch, stages)
    subprocess.run(["ffmpeg", "-v", "error", "-xerror", "-i", str(film), "-f", "null", "-"],
                   check=True)
    info = probe(film)
    if len(info["chapters"]) != len(labels):
        raise ValueError("Incomplete film")
    rows = []
    for i, (chapter, (group, label)) in enumerate(zip(info["chapters"], labels), 1):
        assert chapter["tags"]["title"] == f"{i:02d}  {label}"
        start, end = (float(chapter[k + "_time"]) for k in ("start", "end"))
        if i == len(labels):
            end = int(info["streams"][0]["nb_frames"]) / 20
        assert end > start and (not rows or rows[-1]["end"] == start)
        group.setdefault("start", start)
        rows.append(dict(id=f"{batch}-{i:02d}", group=group["id"], title=label, start=start, end=end))
    data = dict(movie=film.name, sha256=digest(film), groups=groups, rows=rows)
    (out / "timeline.json").write_text(json.dumps(data, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
    (out / "checks.txt").write_text("\n".join(checks)+"\n", encoding="utf-8")
    render(out, note.splitlines()[0].lstrip("# "), batch, "选择操作定位实录。下方列出复测步骤、验收依据与待验证范围。",
           data, {g["id"]: markdown(note) for g in groups})
    print(batch, len(rows), end, data["sha256"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("batch")
    parser.add_argument("sessions", nargs="+", help="step=title=GMP_SCREENSHOT_DIR")
    parser.add_argument("--font", type=Path, default=Path("/System/Library/Fonts/STHeiti Medium.ttc"))
    parser.add_argument("--discard-frames", action="store_true",
                        help="Delete the input timestamp JPEGs only after video and report verification")
    args = parser.parse_args()
    build(args.batch, args.sessions, args.font, args.discard_frames)
