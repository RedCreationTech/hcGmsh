"""Generate the MCP test casebook from the two isolated acceptance runs."""

from pathlib import Path
import argparse
import hashlib
import json
import re
import runpy
import subprocess as sp

from render_cae_review import markdown, render
from assemble_cae_acceptance import probe

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "docs/p0-mcp"
MOVIE = OUT / "MCP-45.mp4"
CONFIG = runpy.run_path(str(ROOT / "tests/mcp_acceptance.py"))
FIELDS = CONFIG["FIELDS"]
NAMES = [
    line.split("\t")
    for line in Path(__file__).with_name("mcp_cases.tsv").read_text().splitlines()
]
GROUPS = [
    "原生建模与人工交接",
    "模板与工程",
    "作业与回传",
    "网格与标定",
    "试验与联仿",
    "专项模型与交付",
    "隔离环境成功路径",
]
SPECIAL = [1, 2, 3, 4, 5, 6, 22, 30, 31]
EXTRA = {
    1: {},
    2: dict(session_id="$session", project_uuid="$project"),
    3: {},
    4: {},
    5: dict(action="preview"),
    6: dict(
        operations=[
            dict(op="update", object_id="$T", set={"initial_condition": "323.15"})
        ]
    ),
    22: dict(target="viewport"),
    30: dict(azimuth=9, elevation=2),
    31: dict(action="start", fps=10, output_path="$WORK/native/bridge.mp4"),
}


def chapter(n):
    if n in SPECIAL:
        return 0
    if n == 12:
        return 3
    if n == 28:
        return 2
    if n <= 15:
        return 1
    if n <= 19:
        return 2
    if n <= 26:
        return 3
    if n <= 38:
        return 4
    return 5 if n <= 45 else 6


def fmt(obj, indent=2):
    return json.dumps(obj, ensure_ascii=False, indent=indent)


def block(obj):
    return "\n```json\n" + fmt(obj) + "\n```\n"


def prepare(cli, gui):
    tools = json.loads((cli / "tools.json").read_text())
    # This archived chapter has fixed case numbers. Project files have their own E07AC recording.
    if len(tools) == 54:
        assert [t["name"] for t in tools[-2:]] == ["cae_part_revolve", "cae_part_sweep"]
        tools = tools[:-2]
    if len(tools) == 52:
        assert [t["name"] for t in tools[-2:]] == ["cae_part_faces", "cae_part_machine"]
        tools = tools[:-2]
    if len(tools) == 50:
        assert tools[-1]["name"] == "cae_sketch_edit"
        tools = tools[:-1]
    if len(tools) == 49:
        assert [t["name"] for t in tools[-2:]] == ["cae_sketch_draw", "cae_part_extrude"]
        tools = tools[:-2]
    if len(tools) == 47:
        assert [t["name"] for t in tools[-2:]] == ["cae_project_save_as", "cae_project_create"]
        tools = tools[:-2]
    assert [t["name"] for t in tools] == [r[0] for r in NAMES] and len(tools) == 45
    passed = (cli / "passed.txt").read_text().splitlines()
    assert len(passed) == 39 and set(passed) == set(CONFIG["EXPECTED_ERRORS"]) | set(
        FIELDS
    )
    log = (gui / "tour.log").read_text()
    assert "M2 native prism contract passed" in log and "FAILED" not in log
    video = gui / "native/bridge.mp4"
    info = probe(video)["streams"][0]
    assert "PASS MCP PNG control recording " + info["nb_frames"] in log
    sp.run(
        ["ffmpeg", "-v", "error", "-xerror", "-i", str(video), "-f", "null", "-"],
        check=True,
    )
    mesh = re.search(r"M2 mesh (\d+) nodes, (\d+) elements, ([a-f0-9]{64})", log)
    evidence = {
        1: "原生工具清单，已授权隔离副本",
        2: "取消后对象数组一致",
        3: "21 个别名，3 个材料，5 个区域",
        4: f"{mesh[1]} 节点，{mesh[2]} 单元，5 个物理组",
        5: "313.15 K，重复生成只保留一份输入",
        6: "323.15 K，与人工修改后的输入一致",
        22: "PNG 内容成功解码",
        30: "六次旋转和等轴复位调用通过",
        31: f"{info['nb_frames']} 帧，{info['width']} × {info['height']}，已完整解码",
    }
    cases = []
    for n, ((name, title, prompt, expected), tool) in enumerate(zip(NAMES, tools), 1):
        schema = tool["inputSchema"]
        if n in SPECIAL:
            params = EXTRA[n].copy()
            if 3 <= n <= 6:
                params.update(
                    session_id="$session",
                    project_uuid="$project",
                    expected_revision="$revision",
                    request_id="$fresh",
                )
            actual = {"桌面断言": evidence[n]}
            kind = "桌面实测"
        else:
            raw = (cli / (name + ".json")).read_text().replace(str(cli), "$WORK")
            record = json.loads(raw)
            params = record["request"]
            obj = record["response"]
            if name in CONFIG["EXPECTED_ERRORS"]:
                actual = dict(ok=False, error=obj["error"])
                kind = "预期拒绝"
            else:
                actual = dict(ok=True)
                for k in FIELDS[name].split():
                    v = obj[k]
                    if isinstance(v, list) and k not in ["errors", "physical_groups"]:
                        actual[k + ".length"] = len(v)
                    else:
                        actual[k] = v
                if n == 18:
                    actual["job.state"] = obj["job"]["state"]
                if n == 11:
                    actual["a_over_W"] = obj["resolved_geometry"]["a_over_W"]
                kind = "正向实测"
        assert set(schema.get("required", [])) <= set(params), name
        cases.append(
            dict(
                n=n,
                name=name,
                title=title,
                prompt=prompt,
                expected=expected,
                kind=kind,
                params=params,
                actual=actual,
                group=chapter(n),
                schema=schema,
            )
        )
    isolated = json.loads((cli / "isolated.json").read_text())
    for n, (original, title, prompt, expected) in enumerate([
        (16, "本机测试接收端", "仅向测试脚本本机临时端口上传 CT-25 快照，核对输入、网格及返回的模拟编号。",
         "测试服务校验清单、两份文件内容和工程 ID 后返回 HTTP 201。不得使用生产地址。"),
        (27, "本机模拟控制端", "读取模拟控制端的等待状态及载荷传感器数值，不改变求解状态。",
         "等待状态为真，读到测试端预设的 18450.5。未访问生产控制端。"),
        (17, "本地参考计算", "用仓库参考程序计算独立的 Heat-40 热膨胀算例，并检查 CSV 和 Exodus。",
         "进程退出码为 0，共 9 帧，末帧 333.15 K、0.400 mm。使用参考程序，未调用生产 MOOSE。"),
    ], 46):
        source = cases[original - 1]
        name = source["name"]
        sample = isolated[name]
        assert set(source["schema"].get("required", [])) <= set(sample["params"])
        cases.append(dict(n=n, name=name, title=title, prompt=prompt, expected=expected,
                          kind="隔离正向", group=chapter(n), schema=source["schema"], **sample))
    OUT.mkdir(exist_ok=True)
    (OUT / "cases.json").write_text(fmt(cases) + "\n")
    (OUT / "checks.txt").write_text(
        "\n".join(
            l
            for l in log.splitlines()
            if "PASS MCP" in l
            or "M2 mesh" in l
            or "M2 native" in l
            or "CAE editor" in l
        )
        + "\n"
        + "\n".join(
            "PASS "
            + name
            + " "
            + ("negative" if name in CONFIG["EXPECTED_ERRORS"] else "positive")
            for name in passed
        )
        + "".join("\nPASS " + name + " isolated" for name in isolated)
        + "\n"
    )


def case_doc(c):
    text = (
        f"""## TEST-{c["n"]:03}　{c["title"]} · {c["kind"]}

工具 `{c["name"]}`

> {c["prompt"]}

**预期**　{c["expected"]}

**调用参数**　"""
        + block(c["params"])
        + "\n**实测摘要**　"
        + block(c["actual"])
    )
    if c["n"] == 31:
        text += '\n录制开始后调用镜头工具，最后传入 `{"action":"stop"}` 并检查输出。\n'
    if c["n"] in (22, 30, 31):
        text += "\n无界面模式也已测试，断开桥接时按预期拒绝。\n"
    if c["n"] in [13, 14, 15, 16, 17, 28]:
        text += "\n在 TEST-011 已生成 CT-25 的同一进程中运行。跨会话时请显式传入文件路径。\n"
    if c["n"] in [18, 19]:
        text += "\n使用已授权且已完成的作业替换示例编号。不要重复提交。\n"
    if 2 <= c["n"] <= 6:
        text += "\n先获取当前会话并替换参数中的占位符，版本号传整数。只在隔离测试副本操作。\n"
    props = c["schema"]["properties"]
    if props:
        text += "\n| 字段 | 类型 | 必填 | 用途 |\n|---|---|---|---|\n"
        for key, v in props.items():
            purpose = v.get("description", "").replace("|", " / ").replace("\n", " ")
            text += f"| `{key}` | {v.get('type', '')} | {'是' if key in c['schema'].get('required', []) else '否'} | {purpose} |\n"
    return text


def finish(gui):
    cases = json.loads((OUT / "cases.json").read_text())
    film = probe(MOVIE)
    assert film["streams"][0]["avg_frame_rate"]=="20/1"
    groups, rows, docs = [], [], {}
    start = 0
    first = len((gui / "native/steps.txt").read_text().splitlines())
    captions = film["chapters"]
    assert len(captions) == first + 39
    bycase = {}
    last = -1
    for i, item in enumerate(captions):
        title = item["tags"]["title"].split("  ", 1)[1]
        m = re.match(r"^(\d\d)  ", title)
        n = int(m[1]) if m else None
        if n is not None:
            assert n not in bycase
            bycase[n] = i
        if i >= first:
            assert n and n not in SPECIAL
        g = 0 if i < first else chapter(n)
        start = float(item["start_time"])
        end = (
            float(item["end_time"])
            if i + 1 < len(captions)
            else int(film["streams"][0]["nb_frames"]) / 20
        )
        key = f"MCP-{g + 1}"
        if last != g:
            assert last < g
            groups.append(dict(id=key, title=GROUPS[g], start=start))
            last = g
        ref = "TEST-%03d" % n if n else "FLOW-%02d" % (i + 1)
        rows.append(dict(id=ref, group=key, title=title, start=start, end=end, doc=ref))
        if not n:
            docs[ref] = markdown(
                "## "
                + title
                + "\n\n检查棱柱示例在人工编辑、网格校验和保存重开时的行为。详见 TEST-001～006。"
            )
    assert set(bycase) == set(range(1, 49))
    data = dict(
        movie=MOVIE.name,
        sha256=hashlib.sha256(MOVIE.read_bytes()).hexdigest(),
        groups=groups,
        rows=rows,
    )
    (OUT / "timeline.json").write_text(fmt(data) + "\n")
    intro = (OUT / "README.md").read_text().split("## 用例目录")[0]
    body = (
        intro
        + "## 用例目录\n\n| 用例 | 工具 | 覆盖方式 | 演示秒数 |\n|---|---|---|---|\n"
    )
    for c in cases:
        r = rows[bycase[c["n"]]]
        body += f"| {r['id']} | [`{c['name']}`](index.html#{r['id']}) | {c['kind']} | [{r['start']:.2f}–{r['end']:.2f}]({MOVIE.name}#t={r['start']},{r['end']}) |\n"
    for c in cases:
        text = case_doc(c)
        body += "\n" + text.rstrip() + "\n"
        docs["TEST-%03d" % c["n"]] = markdown(text)
    (OUT / "README.md").write_text(body)
    intro_html = (
        "<details><summary>测试环境、调用顺序与复现命令</summary>"
        + markdown(intro)
        + "</details>"
    )
    render(
        OUT,
        "MCP 功能与测试手册",
        "MCP / 45",
        "45 个工具，48 个用例，另有 5 段交接检查。第七章用本地测试服务及参考程序复测成功路径。前段为桌面实录，随后逐项展示实测请求与回执。搜索工具名或编号，向下查看参数和判据。",
        data,
        {k: intro_html + v for k, v in docs.items()},
    )
    sp.run(
        ["ffmpeg", "-v", "error", "-xerror", "-i", str(MOVIE), "-f", "null", "-"],
        check=True,
    )
    print(len(rows), rows[-1]["end"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("phase", choices=["prepare", "finish"])
    parser.add_argument("cli", type=Path)
    parser.add_argument("gui", type=Path)
    args = parser.parse_args()
    if args.phase == "prepare":
        prepare(args.cli.resolve(), args.gui.resolve())
    else:
        finish(args.gui.resolve())
