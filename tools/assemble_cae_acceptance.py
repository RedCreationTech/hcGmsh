"""Build a chaptered, local R01–R13 acceptance video and its absolute time index."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile


TITLES = (
    "平面切分与 MCP", "模型与上下文", "部件与特征", "草图", "面上加工",
    "复杂切分", "区域与属性", "装配", "网格", "分析定义", "作业和结果",
    "通用体验", "互通和自动化",
)


def probe(path):
    return json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-select_streams", "v:0", "-show_streams",
        "-show_chapters", "-of", "json", str(path)
    ]))


def clock(ticks):
    minutes, frames = divmod(ticks, 1200)
    return f"{minutes:02d}:{frames/20:05.2f}"


def assemble(docs):
    output = docs / "p0-r13"
    target = output / "cae-r01-r13.mp4"
    concat = []
    meta = [";FFMETADATA1"]
    overview = ["| 批次 | 总片时段（分:秒） | 分批验收与差距 |", "|---|---|---|"]
    rows = []
    total = 0
    for number, title in enumerate(TITLES, 1):
        batch = f"R{number:02d}"
        folder = docs / f"p0-{batch.lower()}"
        video = folder / "cae-ui-tour.mp4"
        info = probe(video)["streams"][0]
        if (info["width"], info["height"], info["avg_frame_rate"], info["codec_name"]) != (1368, 804, "20/1", "h264"):
            raise ValueError(f"Incompatible recording: {video}")
        concat.append("file '" + video.as_posix().replace("'", "'\\''") + "'")
        end = total + int(info["nb_frames"])
        meta += ["[CHAPTER]", "TIMEBASE=1/20", f"START={total}", f"END={end}", f"title={batch} {title}"]
        overview.append(f"| {batch} | [{clock(total)}–{clock(end)}]({target.name}#t={total/20:.2f},{end/20:.2f}) | [{title}](../{folder.name}/verification.md) |")
        source = (folder / "verification.md").read_text(encoding="utf-8")
        entries = re.findall(r"^\| (R\d+-\d+) \| \[?(\d+\.\d+)–(\d+\.\d+).*? \| (.+) \|$", source, re.M)
        cursor = total
        for index, (key, a, b, text) in enumerate(entries, 1):
            start = total + round(float(a)*20)
            stop = total + round(float(b)*20)
            if key != f"{batch}-{index:02d}" or start != cursor or stop <= start:
                raise ValueError(f"Invalid interval at {key}")
            rows.append(f"| {key} | [{start/20:.2f}–{stop/20:.2f}]({target.name}#t={start/20:.2f},{stop/20:.2f}) | {clock(start)} | {text} |")
            cursor = stop
        if cursor != end:
            raise ValueError(f"Video length mismatch at {batch}")
        total = end
    with tempfile.TemporaryDirectory(dir=output) as tmp:
        tmp = Path(tmp)
        (tmp/"list").write_text("\n".join(concat)+"\n", encoding="utf-8")
        (tmp/"chapters").write_text("\n".join(meta)+"\n", encoding="utf-8")
        merged = tmp / target.name
        subprocess.run([
            "ffmpeg", "-v", "error", "-f", "concat", "-safe", "0", "-i", str(tmp/"list"),
            "-f", "ffmetadata", "-i", str(tmp/"chapters"), "-map", "0:v:0", "-map_chapters", "1",
            "-c:v", "copy", "-movflags", "+faststart", str(merged)
        ], check=True)
        result = probe(merged)
        if len(result["chapters"]) != len(TITLES) or int(result["streams"][0]["nb_frames"]) != total:
            raise ValueError("Chapter or frame count mismatch")
        subprocess.run(["ffmpeg", "-v", "error", "-xerror", "-i", str(merged), "-f", "null", "-"], check=True)
        merged.replace(target)
    digest = hashlib.sha256(target.read_bytes()).hexdigest()
    summary = [
        "# CAE R01～R13 验收总片索引", "",
        f"[本机总片]({target.name}) · {clock(total)} · {total} 帧 · 20 fps · {len(rows)} 个连续片段 · [待验项](../CAE交互改造剩余任务清单.md)", "",
        "总片按实施顺序无重编码拼接各批真实巡览。早期界面反映当批版本，后续修改以对应新片为准。各批使用独立工程，未在最终版本重跑全量巡览。视频留在本机。", "",
        *overview, "", "## 按操作定位", "",
        "表内秒数均从总片零秒起算。点击时间链接定位，播放器不支持片段链接时手动跳到右侧分秒位置。", "",
        "| 编号 | 总片起止秒 | 开始分秒 | 操作 |", "|---|---|---|---|", *rows, "",
        f"SHA-256 为 `{digest}`。原始分批录像齐全时，可在仓库根目录执行 `python3 tools/assemble_cae_acceptance.py` 重新生成。", ""
    ]
    (output/"combined.md").write_text("\n".join(summary), encoding="utf-8")
    print(summary[2])


if __name__ == "__main__":
    assemble(Path(__file__).resolve().parents[1] / "docs")
