"""Verify a targeted Qt recording, then encode chapters and an offline review page."""
import argparse
import json
from pathlib import Path

from assemble_r14_r24 import digest, probe
from encode_part_ui_tour import encode
from render_cae_review import markdown, render

ROOT = Path(__file__).resolve().parents[1]


def build(batch, sessions, font):
    out = ROOT / "docs" / ("p0-" + batch.lower())
    note = (out / "verification.md").read_text(encoding="utf-8")
    film = out / (batch + ".mp4")
    stages, groups, checks, labels = [], [], [], []
    for spec in sessions:
        name, title, folder = spec.split("=", 2)
        work = Path(folder).resolve()
        frames, = work.glob("*/steps.txt")
        log = (work / "tour.log").read_text(encoding="utf-8")
        if name + " PASS" not in log or "FAILED" in log:
            raise ValueError(name)
        checks += [name] + [line for line in log.splitlines()
                            if " PASS" in line or "MCP 只读自测通过" in line]
        stages.append((frames.parent, title))
        groups.append(dict(id=frames.parent.name, title=title))
        for step in frames.read_text(encoding="utf-8").splitlines():
            labels.append((groups[-1], step.split(" ", 1)[1]))
    if not any("MCP" in line for line in checks) or not any(batch + " PASS" in line for line in checks):
        raise ValueError("Missing batch or MCP checks")
    encode(ROOT, film, font, batch, stages)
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
    args = parser.parse_args()
    build(args.batch, args.sessions, args.font)
