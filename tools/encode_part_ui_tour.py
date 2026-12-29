"""Encode the CAE Qt tour from a fresh GMP_SCREENSHOT_DIR (FFmpeg with drawtext)."""
import argparse
from math import ceil
from bisect import bisect_left
from pathlib import Path
import subprocess
import tempfile


def caption_filter(work, number, label, start, end, *, single_group):
    # Keep the full group title in the chapter index. On a single-topic
    # recording only the action changes, so reserve the strip for that action.
    if single_group:
        label = label.split("    ", 1)[-1]
    (work / f"{number}.txt").write_text(label, encoding="utf-8")
    return ("drawtext=fontfile=font.ttc:fontsize=23:fontcolor=white:"
            f"x='max(225,min(255,w-text_w-24))':y=20:textfile={number}.txt:expansion=none:"
            f"enable='gte(t,{start})*lt(t,{end})'")


def encode(root, output, font, batch, captures=None):
    timeline = []
    labels = []
    duration = 0.0
    stages = {"R26B": (("post", "结果联动"),),
              "MCP": (("native", "桌面实录"), ("cases", "接口回执")),
              "R26": (("transfer", "宏管理器"), ("models", "视图与联动"), ("schedule","队列切换")),
              "R24": (("transfer", "文件与宏"), ("schedule", "调度与自测")),
              "R23": (("dispatch", "作业与恢复"), ("post", "重连与结果对比")),
              "R22": (("analysis", "分析与载荷"), ("contact", "接触与约束")),
              "R21": (("seeds", "播种与扫掠"), ("quality", "验证与修复")),
              "R20": (("placement", "定位与镜像"), ("patterns", "阵列与模型实例")),
              "R19B": (("regions", "多域恢复与局部集"), ("properties", "截面与沿程方向")),
              "R19": (("regions", "区域与截面指派"), ("properties", "材料与局部方向")),
              "R18B": (("cuts", "曲线加工与放样"), ("beams", "跨实例切分")),
              "R18": (("cuts", "面上加工与曲面切分"), ("beams", "三域梁定向加工")),
              "R17": (("interactions", "草图约束"), ("reuse", "曲线编辑")),
              "R16B": (("definitions", "实体转壳"), ("rebuild", "依赖与恢复")),
              "R16": (("definitions", "基体与刚体"), ("rebuild", "特征与恢复")),
              "R15": (("models", "模型库与视口"), ("post", "结果与会话")),
              "R14": (("quality", "退出验证"), ("display", "分层选择")),
              "R13": (("transfer", "格式与宏"), ("schedule", "调度与 MCP")),
              "R12": (("display", "显示组与帮助"), ("recovery", "恢复与性能")),
              "R11": (("dispatch", "作业与监控"), ("post", "结果与对比")),
              "R10": (("analysis", "分析定义"), ("contact", "接触与约束")),
              "R09": (("seeds", "网格播种"), ("quality", "扫掠与验证")),
              "R08": (("placement", "实例变换"), ("patterns", "装配阵列")),
              "R07": (("regions", "区域指派"), ("properties", "材料与截面")),
              "R06": (("beams", "工字梁"), ("methods", "切分方式")),
              "R05": (("cuts", "切削"), ("solids", "拉伸与布尔")),
              "R04": (("interactions", "草图"), ("reuse", "复用")),
              "R03": (("definitions", "部件"), ("rebuild", "特征")),
              "R02": (("models", "模型库"),),
              "R01": (("regions", "单体切分"), ("exchange", "交换与 MCP")),
              "A": (("sketch", "草图"), ("beam", "工字梁")),
              "B": (("cut", "开孔件"), ("regions", "无孔件")),
              "C": (("instances", "装配"), ("rebuild", "工字梁")),
              "P1C": (("steps", "分析设置"), ("jobs", "作业与结果")),
              "P1D": (("pattern", "圆周阵列"), ("profiles", "截面与材料")),
              "P2A": (("models", "模型与工况"), ("exchange", "导入与自测")),
              "P1B": (("sweep", "直梁扫掠"), ("free", "带孔件")),
              "P1A": (("verify", "网格验证"), ("repair", "提交预检"))}
    heading = f"{batch[:2]}  {batch[-1]}" if batch.startswith("P") else f"P0  {batch}"
    if captures:
        stages[batch] = captures
    if captures or batch.startswith("R"):
        heading = batch
    for stage, title in stages[batch]:
        folder = root / stage
        frames = sorted(folder.glob("*.jpg"), key=lambda p: int(p.stem))
        if not frames:
            raise ValueError(f"No frames in {folder}")
        stamps = [int(frame.stem) for frame in frames]
        start = stamps[0]
        holds = [0.0] * len(frames)
        previous = delay = 0.0
        for number, line in enumerate((folder / "steps.txt").read_text().splitlines()):
            stamp, message = line.split(" ", 1)
            t = max(0, int(stamp) - start) / 1000 if number else 0
            # Fast operations can finish between two captured frames. Hold the
            # last available frame so every R16 caption stays readable.
            if number and (captures or batch in ("R16", "R16B", "R17", "R18", "R18B", "R19", "R19B", "R20", "R21", "R22", "R23", "R24", "R26", "R26B", "MCP")):
                extra = max(0.0, 2.4 - (t - previous))
                holds[max(0, bisect_left(stamps, int(stamp)) - 1)] += extra
                delay += extra
            previous = t
            labels.append((duration + t + delay, f"{title}    {message}"))
        for i, frame in enumerate(frames):
            dt = ((int(frames[i + 1].stem) - int(frame.stem)) / 1000
                  if i + 1 < len(frames) else 1.2)
            dt += holds[i]
            name = str(frame.resolve()).replace("'", "'\\''")
            timeline.extend([f"file '{name}'", f"duration {dt:.3f}"])
            duration += dt
    timeline.append(timeline[-2])
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        (work / "frames.txt").write_text("\n".join(timeline))
        (work / "font.ttc").symlink_to(font.resolve(strict=True))
        filters = ["fps=20", "pad=ceil(iw/2)*2:ceil(ih/2)*2+64:0:64:color=0x142940",
                   "drawbox=x=0:y=0:w=8:h=64:color=0x21B4AA:t=fill",
                   "drawtext=fontfile=font.ttc:fontsize=19:fontcolor=0x83E1D7:"
                   f"x=28:y=22:text='GMP-ISE    /    {heading}'"]
        chapters = [";FFMETADATA1"]
        for i, (t, label) in enumerate(labels):
            end = labels[i + 1][0] if i + 1 < len(labels) else duration + 1
            if captures or batch in ("R19B", "R20", "R21", "R22", "R23", "R24", "R26", "R26B", "MCP"):
                # Match the first visible 20 fps frame of each caption.
                title = label.split("    ", 1)[-1]
                for char in "\\=;#":
                    title = title.replace(char, "\\" + char)
                start_ms = ceil(round(t * 1000) / 50) * 50
                stop_ms = (ceil(round(end * 1000) / 50) * 50
                           if i + 1 < len(labels) else round(duration * 1000))
                chapters.extend(["[CHAPTER]", "TIMEBASE=1/1000", f"START={start_ms}",
                                 f"END={stop_ms}", f"title={i+1:02d}  {title}"])
            filters.append(caption_filter(work, i, label, t, end,
                                          single_group=bool(captures) and len(stages[batch]) == 1))
        metadata = []
        limit = []
        if len(chapters) > 1:
            (work / "chapters.txt").write_text("\n".join(chapters) + "\n", encoding="utf-8")
            # The repeated final concat entry can extend the last hold twice.
            limit = ["-frames:v", str(round(duration * 20))]
            metadata = ["-f", "ffmetadata", "-i", "chapters.txt", "-map_chapters", "1"]
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "concat",
                        "-safe", "0", "-i", "frames.txt", *metadata, "-vf", ",".join(filters),
                        *limit, "-an", "-c:v", "libx264", "-crf", "16", "-pix_fmt", "yuv420p",
                        "-movflags", "+faststart", str(output.resolve())],
                       cwd=work, check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--batch", choices=("MCP", "R26B", "R26","R24", "R23", "R22", "R21", "R20", "R19B", "R19", "R18B", "R18", "R17", "R16B", "R16", "R15", "R14", "R13", "R12", "R11", "R10", "R09", "R08", "R07", "R06", "R05", "R04", "R03", "R02", "R01", "A", "B", "C", "P1A", "P1B", "P1C", "P1D", "P2A"), default="B")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--font", type=Path, default=Path("/System/Library/Fonts/STHeiti Medium.ttc"))
    args = parser.parse_args()
    output = args.output or Path("docs") / ("p0-" + args.batch.lower()) / "part-ui-tour.mp4"
    if args.batch.startswith("P1") and not args.output:
        output = Path(f"docs/p1-{args.batch[-1].lower()}/mesh-ui-tour.mp4")
    if args.batch in ("P1C", "P1D", "P2A") and not args.output:
        output = Path(f"docs/{args.batch[:2].lower()}-{args.batch[-1].lower()}/cae-ui-tour.mp4")
    if args.batch.startswith("R") and not args.output:
        output = Path(f"docs/p0-{args.batch.lower()}/cae-ui-tour.mp4")
    encode(args.folder, output, args.font, args.batch)
