#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""inp2msh_mini 定向用例断言脚本。

运行 tools/inp2msh.py 处理夹具 tests/fixtures/abaqus_stack_mini.inp（单位 mm，
输出 m），对夹具注释中的手算期望逐项断言（见夹具头部注释，此处期望值同样
写死，两边可对照）：

  1. 节点合并：38 -> 34，merged=4，4 个双节点簇；合并后网格坐标两两不同
     （贴合面重合节点对为 0）；
  2. 实例变换：Block-2 局部节点经 Rodrigues 公式逐点复核（独立重实现，
     1e-12 容差），角点 19 号 = (3,-2,1) mm = (0.003,-0.002,0.001) m；
  3. 单元：8 个六面体（去重后），独立重算各单元中心 detJ 全正且
     = (0.5e-3)^3 = 1.25e-10；
  4. 物理组：体块 Part_BLOCK__STEEL（type 5）；面组 SURF_SBot1/STop1/
     STie1/STie2 quad 数 4/4/1/1（type 3）；点组 BC_FIX 6 节点（type 15）；
  5. mapping.json：弹簧传力链 spring_1001（spring_nodes=[33,34]，
     pivot_side_A_new_id=2，k=50000 N/mm = 5e7 N/m）及 ties/contact/
     mpcs/boundaries/amplitude/material 记录；sets.json BC_FIX 列表。

用法：check_inp2msh_mini.py [输出目录]（ctest 传入构建目录子目录；缺省用临时目录）
"""

import json
import math
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FIXTURE = ROOT / "tests" / "fixtures" / "abaqus_stack_mini.inp"
TOOL = ROOT / "tools" / "inp2msh.py"

# Windows 控制台默认 cp1252，打印中文断言信息会 UnicodeEncodeError；按 UTF-8 输出。
for _stream in (sys.stdout, sys.stderr):
    if hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")

FAILURES = []
CHECKS = [0]


def check(cond, msg):
    CHECKS[0] += 1
    if cond:
        print("  ok  %s" % msg)
    else:
        FAILURES.append(msg)
        print("  FAIL %s" % msg)


# ------------------------------------------------------------------ msh ---

def read_msh(path):
    """最小 gmsh 2.2 读取：物理组表 + 节点 + 单元（忽略其余 section）。"""
    phys = {}           # name -> (dim, tag)
    nodes = {}          # nid -> (x,y,z)
    elems = []          # (etype, tag, [nids])
    with open(path, encoding="utf-8") as f:
        sect = None
        first = True
        for line in f:
            s = line.strip()
            if s.startswith("$"):
                sect = s
                first = True
                continue
            if sect == "$PhysicalNames":
                if first:
                    first = False
                    continue
                v = s.split(None, 2)
                phys[v[2].strip('"')] = (int(v[0]), int(v[1]))
            elif sect == "$Nodes":
                if first:
                    first = False
                    continue
                v = s.split()
                nodes[int(v[0])] = (float(v[1]), float(v[2]), float(v[3]))
            elif sect == "$Elements":
                if first:
                    first = False
                    continue
                v = s.split()
                etype, ntags = int(v[1]), int(v[2])
                tag = int(v[3])
                nids = [int(x) for x in v[3 + ntags:]]
                elems.append((etype, tag, nids))
    return phys, nodes, elems


# ------------------------------------------------- 独立复核实现（不复用工具代码） ---

def rodrigues_rotate(p, a1, a2, deg, t, scale=1e-3):
    """Rodrigues 公式独立重实现：轴取两点方向（过原点旋转）后平移，再乘单位换算。"""
    k = (a2[0] - a1[0], a2[1] - a1[1], a2[2] - a1[2])
    nn = math.sqrt(sum(c * c for c in k))
    k = tuple(c / nn for c in k)
    th = math.radians(deg)
    c, s = math.cos(th), math.sin(th)
    C = 1.0 - c
    kx, ky, kz = k
    R = (
        (c + kx * kx * C, kx * ky * C - kz * s, kx * kz * C + ky * s),
        (ky * kx * C + kz * s, c + ky * ky * C, ky * kz * C - kx * s),
        (kz * kx * C - ky * s, kz * ky * C + kx * s, c + kz * kz * C),
    )
    return tuple(scale * (R[i][0] * p[0] + R[i][1] * p[1] + R[i][2] * p[2] + t[i])
                 for i in range(3))


def hex_detJ_center(coords8):
    """1mm 线性六面体中心 detJ 独立重算（Abaqus C3D8 等参，中心点 dN/dxi=a/8）。"""
    signs = [(-1, -1, -1), (1, -1, -1), (1, 1, -1), (-1, 1, -1),
             (-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)]
    J = [[0.0] * 3 for _ in range(3)]
    for (x, y, z), (a, b, c) in zip(coords8, signs):
        J[0][0] += x * a / 8.0; J[0][1] += x * b / 8.0; J[0][2] += x * c / 8.0
        J[1][0] += y * a / 8.0; J[1][1] += y * b / 8.0; J[1][2] += y * c / 8.0
        J[2][0] += z * a / 8.0; J[2][1] += z * b / 8.0; J[2][2] += z * c / 8.0
    return (J[0][0] * (J[1][1] * J[2][2] - J[1][2] * J[2][1])
            - J[0][1] * (J[1][0] * J[2][2] - J[1][2] * J[2][0])
            + J[0][2] * (J[1][0] * J[2][1] - J[1][1] * J[2][0]))


# ------------------------------------------------------------------ main ---

def main():
    if len(sys.argv) > 1:
        outdir = Path(sys.argv[1])
    else:
        outdir = Path(tempfile.mkdtemp(prefix="inp2msh_mini_"))
    outdir.mkdir(parents=True, exist_ok=True)
    msh = outdir / "mini.msh"
    mapping_p = outdir / "mapping.json"
    sets_p = outdir / "sets.json"

    print("== 运行转换器 ==")
    subprocess.run([sys.executable, str(TOOL), str(FIXTURE), str(msh),
                    "--json", str(mapping_p), "--sets", str(sets_p)],
                   check=True, cwd=str(ROOT))

    phys, nodes, elems = read_msh(msh)
    mapping = json.load(open(mapping_p, encoding="utf-8"))
    setsj = json.load(open(sets_p, encoding="utf-8"))

    # ---- 1. 节点合并 ----------------------------------------------------
    print("== 1. 节点合并 ==")
    mg = mapping["merge"]
    check(mg["nodes_before"] == 38, "合并前节点数 = 38 (18x2 实例 + 2 装配弹簧节点)")
    check(mg["nodes_after"] == 34, "合并后节点数 = 34（手算：38 - 4 对重合）")
    check(mg["nodes_merged_away"] == 4, "merged_away = 4（贴合面 4 个重合节点对）")
    check(mg["clusters_multi_node"] == 4 and mg["largest_cluster"] == 2,
          "4 个双节点簇，最大簇 = 2")
    check(len(nodes) == 34, "msh $Nodes 节点数 = 34")
    rounded = [tuple(round(c, 12) for c in xyz) for xyz in nodes.values()]
    check(len(set(rounded)) == len(rounded), "合并后坐标两两不同（重合节点对为 0）")

    # ---- 2. 实例变换 ----------------------------------------------------
    print("== 2. 实例变换（Rodrigues 独立复核） ==")
    check(mapping["instances"][0]["translation_mm"] == [0.0, 0.0, 0.0]
          and mapping["instances"][0]["rotation"] is None,
          "Block-1 为纯平移实例（无旋转行）")
    rot = mapping["instances"][1]["rotation"]
    check(rot["angle_deg"] == 180.0
          and rot["axis_point1_mm"] == [1.0, 0.0, 0.0]
          and rot["axis_point2_mm"] == [1.0, 1.0, 0.0],
          "Block-2 旋转记录 = 绕 (1,0,0)->(1,1,0) 轴 180°")
    # Block-2 全部 18 个局部节点逐点复核（夹具节点表，mm）
    block2_local = {
        1: (0., 0., 0.), 2: (1., 0., 0.), 3: (2., 0., 0.),
        4: (0., 1., 0.), 5: (1., 1., 0.), 6: (2., 1., 0.),
        7: (0., 2., 0.), 8: (1., 2., 0.), 9: (2., 2., 0.),
        10: (0., 0., 1.), 11: (1., 0., 1.), 12: (2., 0., 1.),
        13: (0., 1., 1.), 14: (1., 1., 1.), 15: (2., 1., 1.),
        16: (0., 2., 1.), 17: (1., 2., 1.), 18: (2., 2., 1.),
    }
    idmap_b2 = {int(k): v for k, v in mapping["id_map"]["Block-2"].items()}
    t2 = (3.0, -2.0, 1.0)
    a1, a2 = (1.0, 0.0, 0.0), (1.0, 1.0, 0.0)
    worst = 0.0
    for lid, p in block2_local.items():
        expect = rodrigues_rotate(p, a1, a2, 180.0, t2)
        got = nodes[idmap_b2[lid]]
        worst = max(worst, max(abs(e - g) for e, g in zip(expect, got)))
    check(worst <= 1e-12, "Block-2 全部 18 节点 Rodrigues 复核 max|err| = %.2e <= 1e-12" % worst)
    n19 = nodes[19]
    check(max(abs(c - e) for c, e in zip(n19, (0.003, -0.002, 0.001))) <= 1e-9,
          "旋转实例角点 19 号 = (0.003,-0.002,0.001) m（(3,-2,1) mm 换算，1e-9 容差）")
    # 合并方向抽查：Block-2 局部 18 (2,2,1)->(1,0,0) 应并入 Block-1 局部 2 号新节点
    check(idmap_b2[18] == 2 and nodes[2] == (0.001, 0.0, 0.0),
          "Block-2 局部 18 合并至新节点 2 = (0.001,0,0) m")

    # ---- 3. 单元与 detJ --------------------------------------------------
    print("== 3. 单元数与 detJ ==")
    el = mapping["elements"]
    check(el["hexes_before_dedup"] == 8 and el["hexes_after_dedup"] == 8
          and el["duplicate_hexes_removed"] == 0,
          "六面体 8 个（两实例各 4，去重后仍为 8）")
    check(el["elements_total"] == 24 and el["quads_total"] == 10
          and el["point_elements_total"] == 6,
          "总单元 24 = 8 六面体 + 10 quad + 6 点")
    vol_tag = phys["Part_BLOCK__STEEL"][1]
    hexes = [e for e in elems if e[0] == 5]
    check(len(hexes) == 8 and all(e[1] == vol_tag for e in hexes),
          "msh 中 8 个 type 5 单元全部挂在 Part_BLOCK__STEEL")
    dets = [hex_detJ_center([nodes[n] for n in e[2]]) for e in hexes]
    check(all(d > 0 for d in dets), "独立重算 8 个单元中心 detJ 全正")
    check(all(abs(d - 1.25e-10) < 1e-19 for d in dets),
          "detJ = (0.5e-3)^3 = 1.25e-10（1mm 立方体手算值）")
    check(mapping["detJ"]["n_nonpositive_center"] == 0
          and mapping["detJ"]["min_at_center"] > 0,
          "mapping detJ 报告：无非正 detJ，min>0")

    # ---- 4. 物理组 -------------------------------------------------------
    print("== 4. 物理组 ==")
    check(("Part_BLOCK__STEEL" in phys) and phys["Part_BLOCK__STEEL"][0] == 3,
          "体块物理组 Part_BLOCK__STEEL 存在（dim 3）")
    for name, nq in (("SURF_SBot1", 4), ("SURF_STop1", 4),
                     ("SURF_STie1", 1), ("SURF_STie2", 1)):
        tag = phys[name][1]
        got = sum(1 for e in elems if e[0] == 3 and e[1] == tag)
        check(phys[name][0] == 2 and got == nq,
              "面组 %s quad 数 = %d（手算）" % (name, nq))
    bc_tag = phys["BC_FIX"][1]
    npts = sum(1 for e in elems if e[0] == 15 and e[1] == bc_tag)
    check(phys["BC_FIX"][0] == 0 and npts == 6,
          "点组 BC_FIX（dim 0）节点数 = 6（FIX=generate 1,16,3 手算）")

    # ---- 5. mapping / sets 记录 -------------------------------------------
    print("== 5. mapping.json / sets.json ==")
    chain = mapping["spring_chains"].get("spring_1001")
    check(chain is not None and chain["spring_nodes"] == [33, 34],
          "弹簧链 spring_1001：spring_nodes = [33,34]（装配节点 1,2 新号）")
    check(chain["pivot_side_A_new_id"] == 2,
          "pivot 节点号 = 2（DRIVE 首节点 Block-1 局部 2）")
    check(chain["stiffness_N_per_mm"] == 50000.0
          and chain["stiffness_N_per_m"] == 5e7,
          "弹簧刚度 50000 N/mm = 5e7 N/m")
    check(len(chain["beam_mpcs"]) == 1
          and chain["beam_mpcs"][0]["assembly_node"] == 1
          and chain["beam_mpcs"][0]["side"] == "A",
          "BEAM MPC 记录：SpringEnd(装配节点1) 接弹簧 A 端")
    check(mapping["bc_set_sizes"].get("BC_FIX") == 6,
          "mapping bc_set_sizes BC_FIX = 6")
    check(setsj.get("BC_FIX") == [1, 4, 7, 10, 13, 16],
          "sets.json BC_FIX = [1,4,7,10,13,16]（x=0 面 6 节点）")
    check(mapping["nsets_resolved"].get("DRIVE") == [2, 3],
          "显式 nset DRIVE 解析为 [2,3]")
    check(len(mapping["ties"]) == 1 and mapping["ties"][0]["name"] == "Tie-1",
          "*Tie 记录 Tie-1（STie2 -> STie1）")
    check(len(mapping["contact_pairs"]) == 1, "*Contact Pair 记录 1 条")
    check(any(m["type"] == "BEAM" for m in mapping["mpcs"]), "*MPC BEAM 记录存在")
    check(len(mapping["boundaries"]) == 2
          and all(b["set"] == "FIX" and b["amplitude"] == "Amp-1"
                  for b in mapping["boundaries"]),
          "*Boundary 两行（FIX，amplitude=Amp-1）解析记录")
    check(mapping["amplitudes"].get("Amp-1") == [0.0, 0.0, 1.0, 1.0],
          "*Amplitude 数据行解析记录")
    check(mapping["materials"].get("STEEL", {}).get("data") == [[200000.0, 0.3]],
          "*Material/*Elastic 常数解析记录（STEEL 200000,0.3）")
    bbox = mapping["bbox_m"]
    check(abs(bbox["x"] - 0.003) < 1e-12 and abs(bbox["y"] - 0.004) < 1e-12,
          "bbox x=0.003 y=0.004 m（mm->m 换算生效）")
    check(max(max(abs(c) for c in xyz) for xyz in nodes.values()) <= 0.0031,
          "全部坐标量级为 m（最大 0.003 = 3 mm）")

    # ------------------------------------------------------------------ 汇总
    print("=" * 60)
    if FAILURES:
        print("FAILED: %d/%d 项断言失败" % (len(FAILURES), CHECKS[0]))
        for f in FAILURES:
            print("  - %s" % f)
        return 1
    print("PASS: %d 项断言全部通过（输出目录 %s）" % (CHECKS[0], outdir))
    return 0


if __name__ == "__main__":
    sys.exit(main())
