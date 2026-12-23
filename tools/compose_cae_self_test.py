"""Assemble the local CAE recordings with chapter markers, then decode all frames."""
import json
from pathlib import Path
import subprocess
import tempfile


CHAPTERS = [
    ("p0-a/part", "草图、约束与基础特征"),
    ("p0-b/part", "切削、切分及属性指派"),
    ("p0-c/part", "装配、重建及失败恢复"),
    ("p1-a/mesh", "网格验证与修复预检"),
    ("p1-b/mesh", "播种、控制与单元类型"),
    ("p1-c/cae", "分析步、相互作用与作业结果"),
    ("p1-d/cae", "圆周阵列、材料与轮廓"),
    ("p2-a/cae", "模型、工况与数据交换"),
]


def probe(path):
    raw = subprocess.check_output([
        "ffprobe", "-v", "error", "-show_streams", "-show_chapters",
        "-of", "json", str(path),
    ])
    return json.loads(raw)


def main():
    docs = Path(__file__).resolve().parents[1] / "docs"
    output = docs / "cae-ui-self-test.mp4"
    files, chapters, total = [], [";FFMETADATA1"], 0
    pixel_format = None
    with tempfile.TemporaryDirectory(dir=docs) as tmp:
        work = Path(tmp)
        for key, title in CHAPTERS:
            path = docs / (key + "-ui-tour.mp4")
            stream, = probe(path)["streams"]
            pixel_format = pixel_format or stream["pix_fmt"]
            if (stream["width"], stream["height"], stream["codec_name"],
                    stream["r_frame_rate"], stream["pix_fmt"]) != (
                        1368, 804, "h264", "20/1", pixel_format):
                raise ValueError(f"Unexpected capture parameters in {path}")
            files.append(f"file '../{path.relative_to(docs)}'")
            end = total + int(stream["nb_frames"])
            chapters.extend(["[CHAPTER]", "TIMEBASE=1/20", f"START={total}",
                             f"END={end}", f"title={title}"])
            print(f"{total // 1200:02d}:{total // 20 % 60:02d} {title}")
            total = end
        (work / "list.txt").write_text("\n".join(files) + "\n")
        (work / "chapters.txt").write_text("\n".join(chapters) + "\n")
        movie = work / output.name
        subprocess.run([
            "ffmpeg", "-v", "error", "-xerror", "-f", "concat", "-safe", "0",
            "-i", "list.txt", "-f", "ffmetadata", "-i", "chapters.txt",
            "-map", "0:v", "-map_chapters", "1", "-c", "copy",
            "-movflags", "+faststart", str(movie),
        ], cwd=work, check=True)
        info = probe(movie)
        if (len(info["chapters"]) != len(CHAPTERS) or
                int(info["streams"][0]["nb_frames"]) != total):
            raise ValueError("Frame or chapter count mismatch")
        subprocess.run(["ffmpeg", "-v", "error", "-xerror", "-i", str(movie),
                        "-map", "0:v", "-f", "null", "-"], check=True)
        movie.replace(output)
        print(f"{total} frames, {total / 20:.2f} seconds, {output}")


if __name__ == "__main__":
    main()
