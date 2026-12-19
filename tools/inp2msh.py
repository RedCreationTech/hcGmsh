#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
inp2msh.py -- Abaqus inp -> gmsh 2.2 msh 参考转换器（Python3 标准库单文件，零依赖）。

来源与验证基线
    本文件固化自已验证的参考实现（WSL ~/verify-p2/inp2msh.py）。该实现曾在
    真实模型 ZZ.inp（2.4 MB，9 零件 33 实例）上对照 Abaqus datacheck 基线
    逐项验证 9/9 PASS（每零件单元数、总单元数去重、全局 bbox、全部六面体
    detJ、8 个独立弹簧节点、弹簧传力链 BEAM MPC pivot、接触面 quad 数、
    BC 节点集、合并统计；验证记录 ~/verify-p2/verify_report.txt）。
    落地时做了最小整理：仅移除参考实现中针对 ZZ 模型的硬编码（块/面/BC
    名称表、基线校验、MOOSE p1.i 补丁生成），全部改由输入文件推导；解析、
    变换、合并、detJ、弹簧链等核心逻辑逐行保持原样。

用法
    python tools/inp2msh.py <input.inp> <output.msh> [--json mapping.json]
                            [--sets sets.json]
    Windows 侧无 `python` 命令时可用 `py -3` 或 `python3` 代替（CMake 的
    find_package(Python3) 会自动定位其一）。

读取子集
    C3D8* 六面体零件、*Instance 平移/绕轴旋转（Rodrigues，轴取两点定义的
    方向，过原点旋转后平移）、装配层 *Node/*Nset/*Elset/*Surface(type=
    ELEMENT, face S1~S6)、*Tie/*Contact Pair/*MPC/*Spring + SPRINGA 单元、
    *Boundary/*Amplitude/*Material 常数记录。inp 坐标按 mm 读入，输出网格
    坐标为 m（x1e-3）。重合节点按 1e-12 m 容差并查集合并。

输出
    <output.msh>    gmsh 2.2 ASCII：体块 type 5、接触/贴合面 quad type 3、
                    BC 点 type 15；物理组命名 Part_<part>__<mat>、
                    SURF_<abaqus 面名>、BC_<边界节点集名>
    mapping.json    全局 id 映射、合并统计、detJ 报告、弹簧传力链、pivot
                    节点号、ties/contact/MPC/boundary/amplitude/material 记录
    sets.json       BC 节点集（合并后新编号）

与参考实现的命名差异：弹簧链 pivot 键由模型相关的 pivot_erban_new_id /
pivot_xljb_new_id 改为 pivot_side_A_new_id / pivot_side_B_new_id（side A =
SPRINGA 单元第一个节点端；参考实现中 A 端即 erban 侧）。

未做的事：GUI 集成留待后续（如在 GmshPanel/导入菜单中挂接本工具，
需另行设计交互与错误呈现）；当前仅作为命令行工具与定向 ctest 用例存在。
"""

import argparse
import io
import json
import math
import os
import sys
from collections import OrderedDict

# Windows CI 控制台默认 cp1252，打印中文路径/文案会 UnicodeEncodeError
# 中断构建；统一按 UTF-8 输出（不可编码字符降级替换）。同 tools/build_manual.py。
for _stream in (sys.stdout, sys.stderr):
    if hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")

SCALE = 1e-3          # mm -> m
TOL = 12              # coordinate rounding decimals (m) for coincidence merge

HEX_TYPES = {"C3D8", "C3D8R", "C3D8H", "C3D8I", "C3D8RH", "C3D8IH"}

# Abaqus C3D8 face -> 1-based node numbers
FACEMAP = {
    "S1": (1, 2, 3, 4),
    "S2": (5, 8, 7, 6),
    "S3": (1, 5, 6, 2),
    "S4": (2, 6, 7, 3),
    "S5": (3, 7, 8, 4),
    "S6": (4, 8, 5, 1),
}


# ---------------------------------------------------------------- parsing ---

class Part(object):
    def __init__(self, name):
        self.name = name
        self.nodes = {}          # local id -> (x,y,z) mm
        self.elems = {}          # local id -> [8 nids]
        self.nsets = {}          # name -> [ids]
        self.elsets = {}
        self.section = None      # (elset, material)
        self.hex_type = None


class Instance(object):
    def __init__(self, name, part):
        self.name = name
        self.part = part
        self.t = (0.0, 0.0, 0.0)
        self.rot = None          # (a1, a2, angle_deg)


def parse_params(s):
    out = {}
    for tok in s.split(","):
        tok = tok.strip()
        if "=" in tok:
            k, v = tok.split("=", 1)
            out[k.strip().lower()] = v.strip()
    return out


def expand_ids(rows, generate):
    ids = []
    if generate:
        for r in rows:
            v = [int(float(x)) for x in r.replace(",", " ").split()]
            a, b = v[0], v[1]
            st = v[2] if len(v) > 2 else 1
            ids.extend(range(a, b + 1, st))
    else:
        for r in rows:
            ids.extend(int(float(x)) for x in r.replace(",", " ").split())
    return ids


def parse_inp(path, log):
    with io.open(path, "rb") as f:
        text = f.read().decode("gb18030", errors="replace")
    lines = text.splitlines()
    n = len(lines)
    i = 0

    parts = OrderedDict()
    instances = []
    asm_nodes = {}
    asm_nsets = []      # (name, instance|None, [ids])
    asm_elsets = []
    surfaces_elem = OrderedDict()   # name -> [(elset, face)]
    surfaces_node = OrderedDict()
    ties = []           # (name, s1, s2)
    contact_pairs = []
    mpcs = []           # (type, s1, s2)
    springs = []        # dicts
    spring_stiffness = {}   # elset -> value (appears before the *Element block)
    boundaries = []
    amplitudes = {}
    materials = {}

    mode = "model"      # model | part | assembly | post
    cur_part = None
    kw = None           # current keyword name
    params = {}
    ignored = OrderedDict()

    def data_block(j):
        rows = []
        while j < n and not lines[j].lstrip().startswith("*"):
            s = lines[j].strip()
            if s:
                rows.append(s)
            j += 1
        return rows, j

    while i < n:
        raw = lines[i]
        s = raw.strip()
        if not s or s.startswith("**"):
            i += 1
            continue
        if s.startswith("*"):
            low = s.lower()
            kwname = low.split(",")[0].strip()
            params = parse_params(s[len(kwname):]) if "," in low else {}
            kw = kwname
            i += 1

            if kw == "*part":
                mode = "part"
                cur_part = Part(params["name"])
                parts[cur_part.name] = cur_part
            elif kw == "*end part":
                mode = "model"
                cur_part = None
            elif kw == "*assembly":
                mode = "assembly"
            elif kw == "*end assembly":
                mode = "post"
            elif kw == "*node":
                rows, i = data_block(i)
                tgt = cur_part.nodes if mode == "part" else asm_nodes
                for r in rows:
                    v = [x.strip() for x in r.split(",")]
                    if len(v) < 4:
                        log.append("WARN bad node line: %r" % r)
                        continue
                    tgt[int(float(v[0]))] = (float(v[1]), float(v[2]), float(v[3]))
                continue
            elif kw == "*element":
                etype = params.get("type", "").upper()
                elset = params.get("elset")
                rows, i = data_block(i)
                if etype in HEX_TYPES:
                    if mode == "part" and cur_part:
                        cur_part.hex_type = etype
                        for r in rows:
                            v = [int(float(x)) for x in r.replace(",", " ").split()]
                            cur_part.elems[v[0]] = v[1:9]
                    else:
                        for r in rows:
                            v = [int(float(x)) for x in r.replace(",", " ").split()]
                            log.append("WARN: hex element outside part ignored: %s" % v[0])
                elif etype == "SPRINGA":
                    for r in rows:
                        v = [int(float(x)) for x in r.replace(",", " ").split()]
                        springs.append({"elset": elset, "elem_id": v[0],
                                        "nodes": (v[1], v[2]), "stiffness": None})
                else:
                    ignored["*Element " + etype] = ignored.get("*Element " + etype, 0) + 1
                continue
            elif kw in ("*nset", "*elset"):
                is_nset = kw == "*nset"
                name = params.get("nset") or params.get("elset")
                inst = params.get("instance")
                gen = any(t.strip() == "generate" for t in low.split(","))
                rows, i = data_block(i)
                ids = expand_ids(rows, gen)
                if mode == "part" and cur_part:
                    (cur_part.nsets if is_nset else cur_part.elsets)[name] = ids
                elif mode == "assembly":
                    (asm_nsets if is_nset else asm_elsets).append((name, inst, ids))
                continue
            elif kw == "*solid section":
                if cur_part is not None:
                    cur_part.section = (params.get("elset"), params.get("material"))
                rows, i = data_block(i)
                continue
            elif kw == "*instance":
                inst = Instance(params["name"], params["part"])
                instances.append(inst)
                rows, i = data_block(i)
                if len(rows) >= 1:
                    v = [float(x) for x in rows[0].replace(",", " ").split()]
                    inst.t = (v[0], v[1], v[2])
                if len(rows) >= 2:
                    v = [float(x) for x in rows[1].replace(",", " ").split()]
                    inst.rot = ((v[0], v[1], v[2]), (v[3], v[4], v[5]), v[6])
                continue
            elif kw == "*surface":
                name = params.get("name")
                stype = params.get("type", "ELEMENT").upper()
                rows, i = data_block(i)
                if stype == "ELEMENT":
                    members = []
                    for r in rows:
                        v = [x.strip() for x in r.split(",")]
                        members.append((v[0], v[1].strip()))
                    surfaces_elem[name] = members
                else:
                    surfaces_node[name] = rows
                continue
            elif kw == "*tie":
                rows, i = data_block(i)
                if rows:
                    v = [x.strip() for x in rows[0].split(",")]
                    ties.append((params.get("name"), v[0], v[1]))
                continue
            elif kw == "*contact pair":
                rows, i = data_block(i)
                if rows:
                    v = [x.strip() for x in rows[0].split(",")]
                    contact_pairs.append((v[0], v[1]))
                continue
            elif kw == "*mpc":
                rows, i = data_block(i)
                for r in rows:
                    v = [x.strip() for x in r.split(",")]
                    mpcs.append((v[0].upper(), v[1], v[2]))
                continue
            elif kw == "*spring":
                elset = params.get("elset")
                rows, i = data_block(i)
                stiff = None
                for r in rows:
                    for x in r.replace(",", " ").split():
                        try:
                            stiff = float(x)
                            break
                        except ValueError:
                            pass
                    if stiff is not None:
                        break
                spring_stiffness[elset] = stiff
                continue
            elif kw == "*boundary":
                rows, i = data_block(i)
                for r in rows:
                    v = [x.strip() for x in r.split(",")]
                    boundaries.append({"set": v[0], "dofs": v[1:],
                                       "amplitude": params.get("amplitude")})
                continue
            elif kw == "*amplitude":
                name = params.get("name")
                rows, i = data_block(i)
                vals = []
                for r in rows:
                    vals.extend(float(x) for x in r.replace(",", " ").split())
                amplitudes[name] = vals
                continue
            elif kw == "*material":
                name = params.get("name")
                materials[name] = {"model": None, "data": []}
                cur_mat = name
                continue
            elif kw in ("*elastic", "*plastic", "*hyperelastic"):
                rows, i = data_block(i)
                if kw == "*hyperelastic":
                    materials[cur_mat]["model"] = ("mooney-rivlin" if "mooney" in low
                                                   else low.split(",")[1].strip())
                for r in rows:
                    materials[cur_mat]["data"].append(
                        [float(x) for x in r.replace(",", " ").split()])
                continue
            elif kw in ("*heading", "*preprint", "*end instance", "*step",
                        "*static", "*end step", "*output", "*restart",
                        "*surface interaction", "*friction", "*surface behavior"):
                rows, i = data_block(i)
                continue
            else:
                ignored[kw] = ignored.get(kw, 0) + 1
                rows, i = data_block(i)
                continue
        else:
            # stray data line without keyword context
            log.append("WARN stray line %d: %r" % (i + 1, s[:60]))
            i += 1

    for sp in springs:
        if sp["stiffness"] is None:
            sp["stiffness"] = spring_stiffness.get(sp["elset"])

    return dict(parts=parts, instances=instances, asm_nodes=asm_nodes,
                asm_nsets=asm_nsets, asm_elsets=asm_elsets,
                surfaces_elem=surfaces_elem, surfaces_node=surfaces_node,
                ties=ties, contact_pairs=contact_pairs, mpcs=mpcs,
                springs=springs, boundaries=boundaries, amplitudes=amplitudes,
                materials=materials, ignored=ignored)


# ------------------------------------------------------------- transforms ---

def rot_matrix(a1, a2, deg):
    ax = (a2[0] - a1[0], a2[1] - a1[1], a2[2] - a1[2])
    nn = math.sqrt(ax[0] ** 2 + ax[1] ** 2 + ax[2] ** 2)
    kx, ky, kz = ax[0] / nn, ax[1] / nn, ax[2] / nn
    th = math.radians(deg)
    c, s, C = math.cos(th), math.sin(th), 1.0 - math.cos(th)
    return (
        (c + kx * kx * C, kx * ky * C - kz * s, kx * kz * C + ky * s),
        (ky * kx * C + kz * s, c + ky * ky * C, ky * kz * C - kx * s),
        (kz * kx * C - ky * s, kz * ky * C + kx * s, c + kz * kz * C),
    )


def apply(R, t, p, scale=SCALE):
    x = R[0][0] * p[0] + R[0][1] * p[1] + R[0][2] * p[2] + t[0]
    y = R[1][0] * p[0] + R[1][1] * p[1] + R[1][2] * p[2] + t[1]
    z = R[2][0] * p[0] + R[2][1] * p[1] + R[2][2] * p[2] + t[2]
    return (x * scale, y * scale, z * scale)


# ---------------------------------------------------------- union-find ------


class UF(object):
    def __init__(self, n):
        self.p = list(range(n + 1))

    def find(self, x):
        p = self.p
        while p[x] != x:
            p[x] = p[p[x]]
            x = p[x]
        return x

    def union(self, a, b):
        ra, rb = self.find(a), self.find(b)
        if ra != rb:
            if rb < ra:
                ra, rb = rb, ra
            self.p[rb] = ra


# --------------------------------------------------------------- detJ -------

ISO = [(-1, -1, -1), (1, -1, -1), (1, 1, -1), (-1, 1, -1),
       (-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)]
GP = [(-1 / math.sqrt(3), -1 / math.sqrt(3), -1 / math.sqrt(3)),
      (1 / math.sqrt(3), -1 / math.sqrt(3), -1 / math.sqrt(3)),
      (1 / math.sqrt(3), 1 / math.sqrt(3), -1 / math.sqrt(3)),
      (-1 / math.sqrt(3), 1 / math.sqrt(3), -1 / math.sqrt(3)),
      (-1 / math.sqrt(3), -1 / math.sqrt(3), 1 / math.sqrt(3)),
      (1 / math.sqrt(3), -1 / math.sqrt(3), 1 / math.sqrt(3)),
      (1 / math.sqrt(3), 1 / math.sqrt(3), 1 / math.sqrt(3)),
      (-1 / math.sqrt(3), 1 / math.sqrt(3), 1 / math.sqrt(3))]


def dNdxi(xi, eta, zeta):
    # dN/dxi, dN/deta, dN/dzeta at a point for the 8 hex nodes (Abaqus order)
    out = []
    for (a, b, c) in ISO:
        out.append((a * (1 + b * eta) * (1 + c * zeta) / 8.0,
                    b * (1 + a * xi) * (1 + c * zeta) / 8.0,
                    c * (1 + a * xi) * (1 + b * eta) / 8.0))
    return out


def hex_detJ(coords8, pt):
    xi, eta, zeta = pt
    ds = dNdxi(xi, eta, zeta)
    J = [[0.0] * 3 for _ in range(3)]
    for i in range(8):
        x, y, z = coords8[i]
        d = ds[i]
        J[0][0] += x * d[0]; J[0][1] += x * d[1]; J[0][2] += x * d[2]
        J[1][0] += y * d[0]; J[1][1] += y * d[1]; J[1][2] += y * d[2]
        J[2][0] += z * d[0]; J[2][1] += z * d[1]; J[2][2] += z * d[2]
    return (J[0][0] * (J[1][1] * J[2][2] - J[1][2] * J[2][1])
            - J[0][1] * (J[1][0] * J[2][2] - J[1][2] * J[2][0])
            + J[0][2] * (J[1][0] * J[2][1] - J[1][1] * J[2][0]))


# ------------------------------------------------------------------ main ----

def convert(inp_path, out_msh, json_path=None, sets_path=None):
    log = []

    D = parse_inp(inp_path, log)
    parts = D["parts"]
    instances = D["instances"]

    # ---- derived group tables (取代参考实现中 ZZ 模型的硬编码名称表) ----
    # 体块：每个含单元零件一个块，名 Part_<part>__<mat>，零件文件序编号
    part_block = OrderedDict()
    for pname, part in parts.items():
        if not part.elems:
            continue
        if part.section is not None and part.section[1]:
            mat = part.section[1]
        else:
            mat = "NOSECTION"
            log.append("WARN part %s has no *Solid Section material" % pname)
        part_block[pname] = "Part_%s__%s" % (pname, mat)
    BLOCK_ORDER = list(part_block.values())
    SURF_ORDER = ["SURF_" + s for s in D["surfaces_elem"]]
    # BC 节点集：*Boundary 数据行首列（节点集名）按首次出现去重
    bc_names = []
    for b in D["boundaries"]:
        if b["set"] not in bc_names:
            bc_names.append(b["set"])
    BC_ORDER = ["BC_" + s for s in bc_names]

    # ---- instance transforms
    inst_xform = OrderedDict()
    for inst in instances:
        R = ((1, 0, 0), (0, 1, 0), (0, 0, 1))
        if inst.rot is not None:
            R = rot_matrix(inst.rot[0], inst.rot[1], inst.rot[2])
        inst_xform[inst.name] = (R, inst.t)

    # ---- assign pre-merge global ids: instances in file order, then assembly
    old_id = {}     # (inst_name, local_nid) -> pre-merge gid ; inst "__ASSEMBLY__"
    coords = {}     # pre-merge gid -> (x,y,z) m
    gid = 0
    id_map_pre = OrderedDict()
    for inst in instances:
        part = parts[inst.part]
        R, t = inst_xform[inst.name]
        m = {}
        for lid in sorted(part.nodes):
            gid += 1
            coords[gid] = apply(R, t, part.nodes[lid])
            old_id[(inst.name, lid)] = gid
            m[lid] = gid
        id_map_pre[inst.name] = m
    m = {}
    for lid in sorted(D["asm_nodes"]):
        gid += 1
        coords[gid] = tuple(v * SCALE for v in D["asm_nodes"][lid])
        old_id[("__ASSEMBLY__", lid)] = gid
        m[lid] = gid
    id_map_pre["__ASSEMBLY__"] = m
    n_nodes_pre = gid

    # ---- union-find coincidence merge (tolerance 1e-12 m)
    uf = UF(n_nodes_pre)
    keymap = {}
    for g in range(1, n_nodes_pre + 1):
        k = tuple(round(v, TOL) for v in coords[g])
        if k in keymap:
            uf.union(g, keymap[k])
        else:
            keymap[k] = g
    clusters = {}
    for g in range(1, n_nodes_pre + 1):
        clusters.setdefault(uf.find(g), []).append(g)

    final = {}          # pre-merge gid -> new gid
    root_new = {}       # uf root -> new gid
    new_coords = {}     # new gid -> coords
    ng = 0
    for g in range(1, n_nodes_pre + 1):
        r = uf.find(g)
        if r not in root_new:
            ng += 1
            root_new[r] = ng
            new_coords[ng] = coords[r]
        final[g] = root_new[r]
    n_nodes_post = ng
    n_merged_away = n_nodes_pre - n_nodes_post

    id_map = OrderedDict()
    for name, m in id_map_pre.items():
        id_map[name] = {str(lid): final[g] for lid, g in m.items()}

    # ---- element blocks
    hexes = []           # (block, [8 new ids], inst, local eid)
    per_block_count = OrderedDict((b, 0) for b in BLOCK_ORDER)
    per_part_elems = OrderedDict((p, 0) for p in part_block)
    for inst in instances:
        part = parts[inst.part]
        if inst.part not in part_block:
            continue
        block = part_block[inst.part]
        for eid in sorted(part.elems):
            conn = [final[old_id[(inst.name, nid)]] for nid in part.elems[eid]]
            hexes.append((block, conn, inst.name, eid))
            per_part_elems[inst.part] += 1
            per_block_count[block] += 1

    # dedupe by (block, sorted connectivity)
    seen = set()
    hexes_dedup = []
    n_dup = 0
    for block, conn, iname, eid in hexes:
        key = (block, tuple(sorted(conn)))
        if key in seen:
            n_dup += 1
            continue
        seen.add(key)
        hexes_dedup.append((block, conn, iname, eid))
    # fix block counts after dedup
    per_block_count = OrderedDict((b, 0) for b in BLOCK_ORDER)
    for block, conn, iname, eid in hexes_dedup:
        per_block_count[block] += 1

    # ---- detJ on all unique hexes
    min_c, min_g, n_neg = float("inf"), float("inf"), 0
    for block, conn, iname, eid in hexes_dedup:
        c8 = [new_coords[nid] for nid in conn]
        dc = hex_detJ(c8, (0.0, 0.0, 0.0))
        min_c = min(min_c, dc)
        if dc <= 0:
            n_neg += 1
        for gp in GP:
            min_g = min(min_g, hex_detJ(c8, gp))

    # ---- contact surface quads
    # index assembly elsets by name (a name may repeat with different instances)
    elset_blocks = OrderedDict()
    for name, inst, ids in D["asm_elsets"]:
        elset_blocks.setdefault(name, []).append((inst, ids))

    surf_members = {}
    for sname in SURF_ORDER:
        abq = sname[len("SURF_"):]     # 去掉 "SURF_" 前缀还原 Abaqus 面名
        members = D["surfaces_elem"].get(abq, [])
        quads = []
        seen_q = set()
        for elset, face in members:
            for inst_name, ids in elset_blocks.get(elset, []):
                part = parts[[i.part for i in instances if i.name == inst_name][0]]
                for eid in ids:
                    if eid not in part.elems:
                        log.append("WARN surface %s: elset %s eid %d not a hex" % (sname, elset, eid))
                        continue
                    conn = part.elems[eid]
                    gconn = [final[old_id[(inst_name, nid)]] for nid in conn]
                    fq = tuple(gconn[i - 1] for i in FACEMAP[face])
                    k = tuple(sorted(fq))
                    if k in seen_q:
                        continue
                    seen_q.add(k)
                    quads.append(fq)
        surf_members[sname] = quads

    # ---- BC point sets (assembly nsets; instance=None -> assembly nodes)
    nset_map = {}
    for name, inst, ids in D["asm_nsets"]:
        nset_map.setdefault(name, []).append((inst, ids))

    def resolve_nset(name):
        out = []
        for inst, ids in nset_map.get(name, []):
            for nid in ids:
                key = (inst, nid) if inst else ("__ASSEMBLY__", nid)
                if key not in old_id:
                    log.append("WARN nset %s: id %s not found" % (name, key))
                    continue
                out.append(final[old_id[key]])
        return sorted(set(out))

    resolved_nsets = OrderedDict()
    for name in nset_map:
        resolved_nsets[name] = resolve_nset(name)

    bc_sets = OrderedDict()
    for bc, abq in zip(BC_ORDER, bc_names):
        bc_sets[bc] = resolve_nset(abq)
        if not bc_sets[bc]:
            log.append("WARN boundary set %s resolved to 0 nodes" % abq)

    # ---- springs: force chains via BEAM MPCs
    # assembly node -> spring index / side
    spring_elem = {}
    for sp in D["springs"]:
        a, b = sp["nodes"]
        spring_elem[sp["elem_id"]] = (a, b)

    def spring_of_node(nid):
        for eid, (a, b) in spring_elem.items():
            if nid == a or nid == b:
                return eid, ("A" if nid == a else "B")
        return None, None

    chains = OrderedDict()
    for (mtype, s1, s2) in D["mpcs"]:
        if mtype != "BEAM":
            continue
        # s2 = single assembly node set
        ids2 = []
        for inst, ids in nset_map.get(s2, []):
            ids2.extend(ids)
        if not ids2:
            continue
        eid, side = spring_of_node(ids2[0])
        if eid is None:
            continue
        # pivot = first node of s1 (structural side)
        inst1, ids1 = nset_map[s1][0]
        pivot_local = ids1[0]
        pivot_pre = old_id[(inst1, pivot_local)]
        pivot_new = final[pivot_pre]
        ch = chains.setdefault("spring_%d" % eid, {"spring_nodes": None,
                                                   "beam_mpcs": [], "stiffness_N_per_m": None})
        ch["beam_mpcs"].append({
            "pivot_set": s1, "inst": inst1, "pivot_node_local": pivot_local,
            "pivot_node_new_id": pivot_new,
            "assembly_node": ids2[0], "side": side})
    for sp in D["springs"]:
        ch = chains.get("spring_%d" % sp["elem_id"])
        if ch is None:
            ch = chains["spring_%d" % sp["elem_id"]] = {"spring_nodes": None,
                                                        "beam_mpcs": [], "stiffness_N_per_m": None}
        a, b = sp["nodes"]
        ch["spring_nodes"] = [final[old_id[("__ASSEMBLY__", a)]],
                              final[old_id[("__ASSEMBLY__", b)]]]
        ch["stiffness_N_per_mm"] = sp["stiffness"]
        ch["stiffness_N_per_m"] = sp["stiffness"] * 1000.0 if sp["stiffness"] else None
    for k, ch in chains.items():
        pivots = {e["side"]: e for e in ch["beam_mpcs"]}
        ch["pivot_side_A_new_id"] = pivots["A"]["pivot_node_new_id"] if "A" in pivots else None
        ch["pivot_side_B_new_id"] = pivots["B"]["pivot_node_new_id"] if "B" in pivots else None

    # ---- bbox
    xs = [c[0] for c in new_coords.values()]
    ys = [c[1] for c in new_coords.values()]
    zs = [c[2] for c in new_coords.values()]
    bbox = (max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs))

    # ================================================================ msh ===
    phys_vol = {b: i + 1 for i, b in enumerate(BLOCK_ORDER)}
    phys_surf = {s: 1001 + i for i, s in enumerate(SURF_ORDER)}
    phys_bc = {b: 2001 + i for i, b in enumerate(BC_ORDER)}

    elems_out = []       # (type, [tags], [nodes])
    for block in BLOCK_ORDER:
        for b, conn, iname, eid in hexes_dedup:
            if b == block:
                elems_out.append((5, [phys_vol[block], phys_vol[block]], conn))
    for sname in SURF_ORDER:
        for fq in surf_members[sname]:
            elems_out.append((3, [phys_surf[sname], phys_surf[sname]], list(fq)))
    for bc, ids in bc_sets.items():
        for nid in ids:
            elems_out.append((15, [phys_bc[bc], phys_bc[bc]], [nid]))

    with io.open(out_msh, "w", encoding="utf-8", newline="\n") as f:
        w = f.write
        w("$MeshFormat\n2.2 0 8\n$EndMeshFormat\n")
        nphys = len(phys_vol) + len(phys_surf) + len(phys_bc)
        w("$PhysicalNames\n%d\n" % nphys)
        for b in BLOCK_ORDER:
            w('3 %d "%s"\n' % (phys_vol[b], b))
        for s in SURF_ORDER:
            w('2 %d "%s"\n' % (phys_surf[s], s))
        for b in BC_ORDER:
            w('0 %d "%s"\n' % (phys_bc[b], b))
        w("$EndPhysicalNames\n")
        w("$Nodes\n%d\n" % n_nodes_post)
        for nid in range(1, n_nodes_post + 1):
            x, y, z = new_coords[nid]
            w("%d %s %s %s\n" % (nid, repr(x), repr(y), repr(z)))
        w("$EndNodes\n")
        w("$Elements\n%d\n" % len(elems_out))
        for eid, (etype, tags, conn) in enumerate(elems_out, 1):
            w("%d %d %d %s %s\n" % (eid, etype, len(tags),
                                    " ".join(str(t) for t in tags),
                                    " ".join(str(n) for n in conn)))
        w("$EndElements\n")

    # ============================================================== jsons ===
    spring_nodes_report = []
    for sp in D["springs"]:
        for side, a in zip("AB", sp["nodes"]):
            g = final[old_id[("__ASSEMBLY__", a)]]
            # did it merge with structural nodes?
            root = uf.find(old_id[("__ASSEMBLY__", a)])
            partners = [x for x in clusters[root] if x != old_id[("__ASSEMBLY__", a)]]
            partner_desc = []
            inv = {v: k for k, v in old_id.items()}
            for p in partners:
                partner_desc.append({"inst": inv[p][0], "local": inv[p][1], "new_id": final[p]})
            spring_nodes_report.append({
                "spring_elem": sp["elem_id"], "side": side, "assembly_node": a,
                "new_id": g,
                "coord_m": [round(v, 12) for v in new_coords[g]],
                "merged_with": partner_desc})

    mapping = OrderedDict([
        ("source_inp", inp_path),
        ("units", "meters (inp mm x 1e-3)"),
        ("instances", [{"name": i.name, "part": i.part,
                        "translation_mm": list(i.t),
                        "rotation": ({"axis_point1_mm": list(i.rot[0]),
                                      "axis_point2_mm": list(i.rot[1]),
                                      "angle_deg": i.rot[2]} if i.rot else None)}
                       for i in instances]),
        ("id_map", id_map),
        ("merge", OrderedDict([
            ("nodes_before", n_nodes_pre),
            ("nodes_after", n_nodes_post),
            ("clusters_total", len(clusters)),
            ("clusters_multi_node", sum(1 for c in clusters.values() if len(c) > 1)),
            ("largest_cluster", max(len(c) for c in clusters.values())),
            ("nodes_merged_away", n_merged_away),
            ("tolerance_m", 10 ** (-TOL)),
        ])),
        ("elements", OrderedDict([
            ("hexes_before_dedup", len(hexes)),
            ("hexes_after_dedup", len(hexes_dedup)),
            ("duplicate_hexes_removed", n_dup),
            ("quads_total", sum(len(v) for v in surf_members.values())),
            ("point_elements_total", sum(len(v) for v in bc_sets.values())),
            ("elements_total", len(elems_out)),
        ])),
        ("per_block_hex_count", per_block_count),
        ("per_part_element_instances", per_part_elems),
        ("detJ", OrderedDict([
            ("hex_node_order", "Abaqus C3D8 (1-4 bottom, 5-8 top), written as gmsh type 5 directly"),
            ("min_at_center", min_c),
            ("min_at_gauss", min_g),
            ("n_nonpositive_center", n_neg),
        ])),
        ("surfaces_quad_count", OrderedDict((s, len(surf_members[s])) for s in SURF_ORDER)),
        ("bc_set_sizes", OrderedDict((b, len(v)) for b, v in bc_sets.items())),
        ("nsets_resolved", resolved_nsets),
        ("spring_nodes", spring_nodes_report),
        ("spring_chains", chains),
        ("ties", [{"name": n, "slave": a, "master": b} for n, a, b in D["ties"]]),
        ("contact_pairs", [{"slave": a, "master": b} for a, b in D["contact_pairs"]]),
        ("mpcs", [{"type": t, "s1": a, "s2": b} for t, a, b in D["mpcs"]]),
        ("boundaries", D["boundaries"]),
        ("amplitudes", {k: v for k, v in D["amplitudes"].items()}),
        ("materials", D["materials"]),
        ("ignored_keywords", D["ignored"]),
        ("parse_warnings", log),
        ("bbox_m", {"x": bbox[0], "y": bbox[1], "z": bbox[2]}),
    ])
    if json_path:
        with io.open(json_path, "w", encoding="utf-8") as f:
            json.dump(mapping, f, ensure_ascii=False, indent=1)

    if sets_path:
        setsj = OrderedDict((b, v) for b, v in bc_sets.items())
        with io.open(sets_path, "w", encoding="utf-8") as f:
            json.dump(setsj, f, indent=1)

    print("nodes %d -> %d (merged %d)" % (n_nodes_pre, n_nodes_post, n_merged_away))
    print("hexes %d -> %d (dup %d), quads %d, points %d"
          % (len(hexes), len(hexes_dedup), n_dup,
             sum(len(v) for v in surf_members.values()),
             sum(len(v) for v in bc_sets.values())))
    print("bbox", bbox)
    print("detJ min center %.4e gauss %.4e neg %d" % (min_c, min_g, n_neg))
    print("wrote %s" % out_msh)

    return mapping


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Abaqus inp -> gmsh 2.2 msh reference converter (stdlib only).")
    ap.add_argument("input", help="input Abaqus .inp path")
    ap.add_argument("output", help="output gmsh .msh path (2.2 ASCII)")
    ap.add_argument("--json", metavar="mapping.json", default=None,
                    help="write full conversion report (id map, merge stats, detJ, spring chains)")
    ap.add_argument("--sets", metavar="sets.json", default=None,
                    help="write BC node sets (post-merge numbering)")
    args = ap.parse_args(argv)

    out_msh = args.output
    outdir = os.path.dirname(os.path.abspath(out_msh))
    if outdir:
        os.makedirs(outdir, exist_ok=True)
    convert(args.input, out_msh, json_path=args.json, sets_path=args.sets)


if __name__ == "__main__":
    main()
