"""Rebuild the offline acceptance film and feature index from the original captures."""
import hashlib
import json
from pathlib import Path
import re
import subprocess as sp
import tempfile

from assemble_cae_acceptance import probe

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "docs/p0-r14-r24"
FILM = OUT / "CAE-R14-R24.mp4"
BATCHES = '14 15 16 16b 17 18 18b 19 19b 20 21 22 23 24'.split()


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def build():
    OUT.mkdir(exist_ok=True)
    total = 0
    rows, groups, sources = [], [], []
    for batch in BATCHES:
        key = "R" + batch.upper()
        path = OUT.parent / ("p0-r" + batch)
        movie = path / "cae-ui-tour.mp4"
        doc = (path / "verification.md").read_text(encoding="utf-8")
        checksum = digest(movie)
        info = probe(movie)["streams"][0]
        if checksum not in doc or (info["width"], info["height"], info["avg_frame_rate"],
                                   info["codec_name"]) != (1368, 804, "20/1", "h264"):
            raise ValueError(f"Unexpected recording: {movie}")
        sources.append("file '" + movie.as_posix().replace("'", "'\\''") + "'")
        title = doc.splitlines()[0].split("·")[-1].replace("# R"+batch[:2], "").replace("验收","").strip()
        groups.append(dict(id=key, title=title, start=total / 20, sha256=checksum,
                           ref=f"../{path.name}/verification.md"))
        records = re.findall(r"^\| (R\d+B?-\d+) \| \[?(\d+\.\d+)–(\d+\.\d+).*? \| (.+) \|$", doc, re.M)
        cursor = total
        for n, (code, a, b, text) in enumerate(records, 1):
            start, end = (total + round(float(x) * 20) for x in (a,b))
            if code != f"{key}-{n:02d}" or cursor != start or end <= start:
                raise ValueError(f"Discontinuous timestamp: {code}")
            rows.append(dict(id=code, group=key, title=text, start=start/20, end=end/20))
            cursor = end
        total += int(info["nb_frames"])
        if total != cursor:
            raise ValueError(f"Incomplete index for {key}: {total} vs {cursor}")
    assemble(OUT, FILM, groups, rows, sources)


def assemble(out, film, groups, rows, sources):
    total = round(rows[-1]["end"] * 20)
    meta = [";FFMETADATA1"]
    for row in rows:
        start, end = (round(row[k] * 20) for k in ("start", "end"))
        code, text = row["id"], row["title"]
        escaped = re.sub(r'([\\;#=])', r'\\\1', text)
        meta += ["[CHAPTER]", "TIMEBASE=1/20", f"START={start}", f"END={end}", f"title={code}  {escaped}"]
    with tempfile.TemporaryDirectory(dir=out) as temp:
        temp = Path(temp)
        (temp/"list").write_text("\n".join(sources)+"\n",encoding="utf-8")
        (temp/"meta").write_text("\n".join(meta)+"\n",encoding="utf-8")
        movie = temp / film.name
        sp.run(["ffmpeg","-v","error","-f","concat","-safe","0","-i",str(temp/"list"),
                "-f","ffmetadata","-i",str(temp/"meta"),"-map","0:v:0","-map_chapters","1",
                "-c:v","copy","-movflags","+faststart",str(movie)],check=True)
        test = probe(movie)
        if int(test["streams"][0]["nb_frames"]) != total or len(test["chapters"]) != len(rows):
            raise ValueError("Invalid video length or chapter count")
        for row, chap in zip(rows, test["chapters"]):
            if (chap["tags"]["title"] != row["id"]+"  "+row["title"] or
                any(abs(float(chap[k+"_time"])-row[k]) > .001 for k in ("start","end"))):
                raise ValueError(row)
        sp.run(["ffmpeg","-v","error","-xerror","-i",str(movie),"-f","null","-"],check=True)
        movie.replace(film)
    print(len(groups),len(rows),total,total/20)
    data = dict(movie=film.name, sha256=digest(film), groups=groups, rows=rows)
    (out/"timeline.json").write_text(json.dumps(data,ensure_ascii=False,indent=2)+"\n",encoding="utf-8")
    return data


if __name__ == "__main__":
    build()
