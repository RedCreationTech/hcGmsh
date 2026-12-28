"""Targeted offline acceptance for voiced source films in GMP-ISE-Review.zip."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import argparse
import json
import tempfile
import re
from zipfile import ZipFile

from narrate_cae_review import DOCS, RATE, VOICE, digest, embed, probe, run


def check_movie(item):
    movie, sha, expected = item
    if not sha or sha != digest(movie):
        raise ValueError(f"Wrong recording hash {movie}")
    streams = probe(movie)["streams"]
    sound, = [s for s in streams if s["codec_type"] == "audio"]
    sub, = [s for s in streams if s["codec_type"] == "subtitle"]
    if (sound["codec_name"] != "aac" or sound["tags"]["handler_name"] != f"{VOICE} {RATE}"
            or sub["codec_name"] != "mov_text" or sub["tags"]["language"] != "zho"):
        raise ValueError(f"Unexpected audio or subtitle format {movie}")
    srt = run("ffmpeg", "-v", "error", "-xerror", "-i", str(movie), "-map", "0:s:0",
              "-f", "srt", "-").decode("utf-8")
    cues = re.findall(r"([\d:,]+) --> ([\d:,]+)\n([^\n]+)", srt)
    if not cues or (expected and len(cues) != len(expected)):
        raise ValueError(f"Caption count {movie}")

    def seconds(stamp):
        h, m, s = stamp.replace(",", ".").split(":")
        return int(h)*3600 + int(m)*60 + float(s)

    # Decode once at reduced rate. Check every caption contains speech energy,
    # even if the audio stream reports a correct duration.
    pcm = run("ffmpeg", "-v", "error", "-xerror", "-i", str(movie), "-map", "0:a:0",
              "-ar", "8000", "-ac", "1", "-f", "s16le", "-")
    samples = memoryview(pcm).cast("h")
    last = 0.
    for i, (a, b, text) in enumerate(cues):
        start, end = seconds(a), seconds(b)
        if start < last or end <= start or end > len(samples)/8000 + .05:
            raise ValueError(f"Invalid caption interval {movie} {i+1}")
        if expected:
            x, y, line = expected[i]
            if abs(x-start) > .002 or abs(y-end) > .002 or text != line:
                raise ValueError(f"Caption drift {movie} {i+1}")
        if max(map(abs, samples[round(start*8000):round(end*8000):4])) < 240:
            raise ValueError(f"Silent cue {movie} {i+1}")
        last = end
    return len(cues)


def verify(archive):
    with tempfile.TemporaryDirectory() as work, ZipFile(archive) as z:
        expected = {}
        movies = {n for n in z.namelist() if n.endswith(".mp4")}
        for key in (k for k in z.namelist() if k.endswith("/timeline.json")):
            data = json.loads(z.read(key))
            base = Path(key).parent
            html = z.read((base/"index.html").as_posix()).decode("utf-8")
            voice = data["voice"]
            if (embed(data) not in html or "data.voice?.cues" not in html or
                    voice["name"] != VOICE or voice["rate"] != RATE or
                    len(voice["cues"]) != len(data["rows"])):
                raise ValueError(f"Player or narration metadata mismatch {key}")
            for row, (start, end, text) in zip(data["rows"], voice["cues"]):
                if not (text and row["start"] <= start < end <= row["end"] + .001):
                    raise ValueError(f"Cue outside action {key} {row['id']}")
            expected[(base/data["movie"]).as_posix()] = data["sha256"], voice["cues"]
            for name, sha in voice["supporting"].items():
                expected[(base/name).as_posix()] = sha, None
        if not movies or movies != set(expected):
            raise ValueError(f"Unaccounted films: {movies.symmetric_difference(expected)}")
        paths = [(Path(z.extract(k, work)), *expected[k]) for k in sorted(movies)]
        with ThreadPoolExecutor(max_workers=3) as pool:
            counts = list(pool.map(check_movie, paths))
        print(f"PASS {len(paths)} movies, {sum(counts)} narrated cues, {VOICE} {RATE}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path, nargs="?", default=DOCS/"GMP-ISE-Review.zip")
    verify(parser.parse_args().archive)
