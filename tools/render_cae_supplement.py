"""Rebuild the follow-up film and review page from the two Qt captures."""
from pathlib import Path

from assemble_r14_r24 import assemble, digest, probe
from render_cae_review import markdown, render


def build():
    out = Path(__file__).resolve().parents[1] / "docs/p0-r26"
    text = (out / "verification.md").read_text(encoding="utf-8")
    groups, rows, sources = [], [], []
    sections = {
        1: ("MAC", "宏与撤销"),
        27: ("VUE", "视图与模型库"),
        57: ("JOB", "队列与调度"),
        63: ("RES", "后处理与双结果联动"),
    }
    offset = 0
    for filename in ["cae-ui-tour.mp4", "results.mp4"]:
        movie = out / filename
        sources.append("file '" + movie.as_posix().replace("'", "'\\''") + "'")
        info = probe(movie)
        stream = info["streams"][0]
        assert stream["avg_frame_rate"] == "20/1" and digest(movie) in text
        frames = int(stream["nb_frames"])
        first = len(rows)
        for chapter in info["chapters"]:
            number = len(rows) + 1
            start, end = (round(float(chapter[k + "_time"]) * 20) for k in ("start", "end"))
            assert start == (round(rows[-1]["end"] * 20) - offset if rows else 0)
            if number in sections:
                key, title = sections[number]
                groups.append(dict(id=key, title=title, start=(offset + start) / 20))
            label, description = chapter["tags"]["title"].split("  ", 1)
            assert int(label) == number - first
            rows.append(dict(id=f"{key}-{label}", group=key, title=description,
                             start=(offset + start) / 20, end=(offset + end) / 20))
        offset += frames
        assert round(rows[-1]["end"] * 20) == offset
    assert len(rows) == 81
    data = assemble(out, out / "CAE-R25-R26.mp4", groups, rows, sources)
    intro, results = text.split("## 双结果联动专项")
    docs = {g["id"]: markdown(intro if g["id"] != "RES" else
                             "## 双结果联动专项" + results.split("SHA-256")[0]) for g in groups}
    render(out, "宏、视口与队列实测", "R25 – R26",
           "复核两份工作清单的新增操作。目录使用合片时间，说明里的链接按两段原片定位。", data, docs)


if __name__ == "__main__":
    build()
