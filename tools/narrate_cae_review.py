"""Give the original CAE MP4s timed Xiaoxiao speech and switchable subtitles."""
import asyncio
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from array import array

VOICE = "zh-CN-XiaoxiaoNeural"
RATE = "+20%"
HZ = 24000
ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"


def digest(path):
    sha = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            sha.update(chunk)
    return sha.hexdigest()


def clip(cache, line):
    key = hashlib.sha256((VOICE + RATE + line).encode()).hexdigest()
    return cache / (key + ".pcm")


def run(*args, **options):
    return subprocess.run(args, check=True, stdout=subprocess.PIPE, **options).stdout


def trim(samples):
    # Edge MP3 contains a short leading delay and sentence pauses. Retain
    # the edges of the spoken sounds. Never accelerate or truncate speech.
    window = HZ // 100
    active = [i for i in range(0, len(samples), window)
              if max(map(abs, samples[i:i+window])) > 110]
    if not active:
        raise ValueError("Empty speech")
    return samples[max(0, active[0]-5*window):active[-1]+9*window].tobytes()


async def synthesize(lines, cache, workers=3):
    import edge_tts
    lines = sorted({line for line in lines if not clip(cache, line).exists()})
    print("Xiaoxiao new phrases", len(lines), flush=True)
    work = asyncio.Semaphore(workers)

    async def batch(items):
        async with work:
            for attempt in range(3):
                try:
                    text = "".join(line + "。" for line in items)
                    tts = edge_tts.Communicate(text, VOICE, rate=RATE, boundary="SentenceBoundary")
                    audio, starts, spoken = bytearray(), [], []
                    async for event in tts.stream():
                        if event["type"] == "audio":
                            audio.extend(event["data"])
                        elif event["type"] == "SentenceBoundary":
                            starts.append(round(event["offset"] * HZ / 1.e7))
                            spoken.append(event["text"].strip())
                    if spoken != [x + "。" for x in items]:
                        raise ValueError("Unexpected speech boundaries")
                    samples = array("h", run("ffmpeg", "-v", "error", "-i", "pipe:0",
                                               "-ac", "1", "-ar", str(HZ), "-f", "s16le",
                                               "pipe:1", input=audio))
                    # Cut in the pause before each reported onset. Verify the
                    # boundary is quiet, otherwise retry the sentences separately.
                    cuts = [0] + [t - HZ//8 for t in starts[1:]] + [len(samples)]
                    if any(max(map(abs, samples[t-240:t+240])) > 200 for t in cuts[1:-1]):
                        raise ValueError("Uncertain sentence break")
                    parts = [trim(samples[a:b]) for a, b in zip(cuts, cuts[1:])]
                    for line, part in zip(items, parts):
                        dest = clip(cache, line)
                        dest.with_suffix(".tmp").write_bytes(part)
                        dest.with_suffix(".tmp").replace(dest)
                    print("Voiced", len(list(cache.glob("*.pcm"))), flush=True)
                    return
                except ValueError:
                    if len(items) > 1:
                        break
                    raise
                except Exception:
                    if attempt == 2:
                        raise
                    await asyncio.sleep(3 * (attempt+1))
        mid = len(items)//2
        await batch(items[:mid])
        await batch(items[mid:])

    await asyncio.gather(*(batch(lines[i:i+25]) for i in range(0, len(lines), 25)))


def phrase(title, seconds):
    # Favor whole actions over reading IDs and menu separators out loud.
    text = re.sub(r"^\d+\s+[a-z]+_\w+\s+", "", title.strip())
    text = re.sub(r"([A-Za-z0-9_-]+\.)+(inp|odb|msh|csv|e|yaml|json)\b", "文件", text)
    for old, new in (("→", "，"), ("·", "，"), ("；", "，"), ("。", "，"),
                     ("Ctrl", "控制键"), ("Esc", "退出键"), ("Shift", "上档键"),
                     ("°", "度"), (" mm", "毫米"), (" MPa", "兆帕"),
                     (" GPa", "吉帕"), ("TET10", "十节点四面体"),
                     ("TET4", "四面体"), ("HEX8", "六面体")):
        text = text.replace(old, new)
    text = re.sub(r"\s+", "", text).strip("，")
    parts = [x for x in text.split("，") if x]
    if not parts:
        raise ValueError(title)
    if parts[0] in ("文件", "网格", "工具", "视图", "模型", "编辑", "绘图",
                    "种子", "装配", "形状", "实体", "切削", "特征", "右键", "交换") and len(parts)>1:
        parts[:2] = [parts[0] + "，" + parts[1]]
    budget = min(30, max(4, int((seconds - .28)*4.7)))
    answer = parts[0]
    for part in parts[1:]:
        if len(answer) + 1 + len(part) > budget:
            break
        answer += "，" + part
    return answer


def inventory():
    from package_cae_review import VOLUMES
    for folder, *_ in VOLUMES:
        path = DOCS / folder / "timeline.json"
        data = json.loads(path.read_text(encoding="utf-8"))
        yield path.parent / data["movie"], data["rows"]


def probe(path):
    return json.loads(run("ffprobe", "-v", "error", "-of", "json", "-show_entries",
                          "stream=codec_type,codec_name,nb_frames,duration:stream_tags=language,handler_name:"
                          "chapter=start_time,end_time:chapter_tags=title", str(path)))


def supporting_rows(path):
    if path.name == "bridge.mp4":
        return [dict(start=0., end=4.7, title="通过桌面桥接，查看棱柱的四面体网格")]
    rows = [dict(start=float(c["start_time"]), end=float(c["end_time"]),
                 title=re.sub(r"^\d+\s+", "", c["tags"]["title"]))
            for c in probe(path)["chapters"]]
    if not rows:
        raise ValueError(f"Missing action times for {path}")
    return rows


def caption_time(t):
    seconds, ms = divmod(round(t * 1000), 1000)
    minutes, seconds = divmod(seconds, 60)
    hours, minutes = divmod(minutes, 60)
    return f"{hours:02}:{minutes:02}:{seconds:02},{ms:03}"


def video_digest(path):
    return run("ffmpeg", "-v", "error", "-i", str(path), "-map", "0:v:0",
               "-c", "copy", "-f", "hash", "-hash", "sha256", "-")


def validate(src, dest, count):
    before, after = probe(src), probe(dest)
    if before.get("chapters", []) != after.get("chapters", []):
        raise ValueError(f"Chapter mismatch {src}")
    streams = {s["codec_type"]: s for s in after["streams"]}
    orig = next(s for s in before["streams"] if s["codec_type"] == "video")
    if (orig["nb_frames"] != streams["video"]["nb_frames"] or
            video_digest(src) != video_digest(dest)):
        raise ValueError(f"Picture mismatch {src}")
    if (streams["audio"]["codec_name"] != "aac" or
            abs(float(streams["audio"]["duration"]) - float(orig["duration"])) > .05 or
            streams["subtitle"]["codec_name"] != "mov_text" or
            len(re.findall(rb" --> ", run("ffmpeg", "-v", "error", "-i", str(dest),
                                          "-map", "0:s:0", "-f", "srt", "-"))) != count):
        raise ValueError(f"Track mismatch {src}")


def mux(path, dest, rows, script, cache):
    info = probe(path)
    if any(s["codec_type"] in ("audio", "subtitle") for s in info["streams"]):
        raise ValueError(f"Refusing to overwrite existing tracks on {path}")
    duration = float(next(s for s in info["streams"] if s["codec_type"] == "video")["duration"])
    cues, captions = [], []
    with tempfile.TemporaryDirectory(dir=dest.parent) as work:
        raw, srt = Path(work)/"speech.pcm", Path(work)/"captions.srt"
        with raw.open("wb") as out:
            for i, row in enumerate(rows, 1):
                line = script[row["title"]]
                payload = clip(cache, line).read_bytes()
                span = len(payload) / (2*HZ)
                start, end = row["start"], min(duration, row["end"])
                if span > end - start or start < 0:
                    raise ValueError(f"Speech does not fit {path} {i} {line}")
                onset = round(start + min(.10, (end-start-span)/2), 3)
                finish = min(end, round(onset + max(1.1, span+.18), 3))
                if cues and cues[-1][1] > onset:
                    raise ValueError(f"Overlapping cues {path} {i}")
                out.seek(round(onset*HZ)*2)
                out.write(payload)
                cues.append([onset, finish, line])
                captions.append(f"{i}\n{caption_time(onset)} --> {caption_time(finish)}\n{line}\n\n")
            out.truncate(round(duration*HZ)*2)
        srt.write_text("".join(captions), encoding="utf-8")
        run("ffmpeg", "-nostdin", "-v", "error", "-xerror", "-i", str(path),
            "-f", "s16le", "-ar", str(HZ), "-ac", "1", "-i", str(raw), "-i", str(srt),
            "-map", "0:v:0", "-map", "1:a:0", "-map", "2:s:0", "-map_chapters", "0",
            "-c:v", "copy", "-c:a", "aac", "-b:a", "64k", "-c:s", "mov_text",
            "-metadata:s:a:0", "language=zho", "-metadata:s:a:0", f"handler_name={VOICE} {RATE}",
            "-metadata:s:s:0", "language=zho", "-metadata:s:s:0", "handler_name=中文操作字幕",
            "-disposition:s:0", "default", "-movflags", "+faststart", str(dest))
    validate(path, dest, len(rows))
    return cues


def embed(data):
    return json.dumps(data, ensure_ascii=False).replace("</", "<\\/")


def update_page(page, old, new):
    text = page.read_text(encoding="utf-8")
    if text.count(embed(old)) != 1:
        raise ValueError(f"Timeline and player differ: {page}")
    text = text.replace(embed(old), embed(new))
    if "data.voice?.cues" not in text:
        template = Path(__file__).with_name("cae_review.html").read_text(encoding="utf-8")
        block = template.split("// Narration start\n")[1].split("// Narration end")[0]
        text = text.replace("v.src=data.movie;", block.rstrip())
        text = text.replace("const key='gmp.review.'+data.sha256;",
                            "const key='gmp.review.'+(data.voice?.source||data.sha256);")
    if "data.voice?.cues" not in text:
        raise ValueError(f"No caption renderer in {page}")
    return text


def pending():
    for movie, rows in inventory():
        base = movie.parent
        data = json.loads((base/"timeline.json").read_text(encoding="utf-8"))
        if digest(movie) != data["sha256"]:
            raise ValueError(f"Update the original recording index first: {movie}")
        voice = data.get("voice", {})
        extras = sorted(f for f in base.glob("*.mp4") if f != movie)
        if voice:
            if (voice["name"] != VOICE or voice["rate"] != RATE or
                    len(voice["cues"]) != len(rows) or
                    voice["supporting"] != {f.name: digest(f) for f in extras}):
                raise ValueError(f"Review changed narration or auxiliary tracks: {movie}")
            continue
        yield data, [(movie, rows)] + [(f, supporting_rows(f)) for f in extras]


def commit_files(pairs, backup):
    """Keep the original sources until every video and player has passed."""
    backup.mkdir()
    undo = []
    try:
        for index, (source, replacement) in enumerate(pairs):
            original = backup / str(index)
            os.link(source, original)
            undo.append((original, source))
            replacement.replace(source)
    except BaseException:
        for original, source in reversed(undo):
            original.replace(source)
        raise


def render_volume(plan, stage, lines, cache):
    data, movies = plan
    base = movies[0][0].parent
    target = stage / base.name
    target.mkdir()
    files = []
    support = {}
    for path, rows in movies:
        dest = target / path.name
        cues = mux(path, dest, rows, lines, cache)
        if path.name == data["movie"]:
            main, checksum = cues, digest(dest)
        else:
            support[path.name] = digest(dest)
        files.append((path, dest))
    updated = dict(data, sha256=checksum,
                   voice=dict(name=VOICE, rate=RATE, source=data["sha256"],
                              cues=main, supporting=support))
    (target/"timeline.json").write_text(json.dumps(updated, ensure_ascii=False, indent=2),
                                        encoding="utf-8")
    (target/"index.html").write_text(update_page(base/"index.html", data, updated),
                                     encoding="utf-8")
    files.extend((base/name, target/name) for name in ("timeline.json", "index.html"))
    print("Verified", base.name, len(main), flush=True)
    return files


def fit(lines, limits, cache):
    for _ in range(4):
        asyncio.run(synthesize(lines.values(), cache))
        over = [k for k, line in lines.items()
                if clip(cache, line).stat().st_size/(2*HZ) > limits[k] - .04]
        if not over:
            return
        for title in over:
            text = lines[title]
            if "，" not in text:
                raise ValueError(f"Shorter wording needed for {limits[title]} s: {title} / {text}")
            lines[title] = text.rsplit("，", 1)[0]
    raise ValueError("Check narration length")


def produce(cache, stage, overrides):
    from concurrent.futures import ThreadPoolExecutor
    plans = list(pending())
    if not plans:
        print("All source recordings already narrated")
        return
    limits = {}
    for _, movies in plans:
        for _, rows in movies:
            for row in rows:
                key = row["title"]
                length = row["end"] - row["start"]
                limits[key] = min(limits.get(key, length), length)
    lines = {k: overrides.get(k, phrase(k, v)) for k, v in limits.items()}
    cache.mkdir(exist_ok=True)
    fit(lines, limits, cache)
    with ThreadPoolExecutor(max_workers=3) as pool:
        changes = list(pool.map(lambda plan: render_volume(plan, stage, lines, cache), plans))
    commit_files([pair for volume in changes for pair in volume], stage/"backup")
    print("Narrated", len(plans), "volumes")


def ensure_sources():
    # Ordinary repacks are offline. Install speech dependencies only if
    # a newly recorded source needs speech and the current Python lacks them.
    if next(pending(), None) is None:
        return
    try:
        import edge_tts
    except ImportError:
        if not shutil.which("uv"):
            raise RuntimeError("Install edge-tts==7.4.2 to narrate new recordings")
        subprocess.run(["uv", "run", "--no-project", "--with", "edge-tts==7.4.2",
                        "python", "-B", str(Path(__file__).resolve())], check=True)
    else:
        main([])


def main(argv):
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--script", type=Path, help="JSON mapping from action title to spoken text")
    parser.add_argument("--cache", type=Path, help="Reuse voice clips during an interrupted build")
    args = parser.parse_args(argv)
    overrides = json.loads(args.script.read_text(encoding="utf-8")) if args.script else {}
    with tempfile.TemporaryDirectory(prefix=".narration-", dir=DOCS) as work:
        stage = Path(work)
        produce(args.cache or stage/"audio", stage, overrides)


if __name__ == "__main__":
    main(sys.argv[1:])
