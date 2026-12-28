#!/usr/bin/env python3
"""Generate real 2D three-phase concrete (Aggregate + ITZ + Mortar) meshes with Gmsh OCC."""
import math
import random
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent


def pack_aggregates(W, H, notch_box, r_min, r_max, target_frac, itz_t, seed=42):
    rng = random.Random(seed)
    aggs = []
    area_tot = W * H
    agg_area = 0.0
    margin = itz_t + 0.002 * max(W, H)
    nx0, nx1, ny0, ny1 = notch_box
    for _ in range(4000):
        if agg_area / area_tot >= target_frac:
            break
        r = rng.uniform(r_min, r_max)
        cx = rng.uniform(r + margin + 0.04 * W, W - r - margin - 0.04 * W)
        cy = rng.uniform(r + margin + 0.04 * H, H - r - margin - 0.04 * H)
        # Avoid notch region
        if (cx + r + itz_t > nx0 and cx - r - itz_t < nx1 and
                cy + r + itz_t > ny0 and cy - r - itz_t < ny1):
            continue
        ok = True
        for ox, oy, orad in aggs:
            if math.hypot(cx - ox, cy - oy) < (r + orad + 2.2 * itz_t + 0.015 * min(W, H)):
                ok = False
                break
        if ok:
            aggs.append((cx, cy, r))
            agg_area += math.pi * r * r
    return aggs


def build_notched_plate_geo(name, D, lc_fine, lc_coarse, seed=42):
    """Square D x D concrete plate with left-edge notch (a0 = 0.2*D) and 3-phase meso-structure."""
    W = D
    H = D
    notch_len = 0.20 * D
    notch_h = 0.025 * D
    itz_t = max(0.0012, 0.014 * D)
    aggs = pack_aggregates(
        W, H,
        notch_box=(-0.01 * D, notch_len + 0.05 * D, H / 2 - 0.10 * D, H / 2 + 0.10 * D),
        r_min=0.055 * D, r_max=0.105 * D, target_frac=0.28, itz_t=itz_t, seed=seed
    )
    geo = [
        'SetFactory("OpenCASCADE");',
        f'W = {W:.6f}; H = {H:.6f};',
        f'a0 = {notch_len:.6f}; nh = {notch_h:.6f};',
        'Rectangle(1) = {0, 0, 0, W, H};',
        'Rectangle(2) = {-0.001*W, H/2 - nh/2, 0, a0 + 0.001*W, nh};',
        'plate() = BooleanDifference{ Surface{1}; Delete; }{ Surface{2}; Delete; };',
    ]
    sid = 10
    agg_ids = []
    itz_outer_ids = []
    for cx, cy, r in aggs:
        geo.append(f'Disk({sid}) = {{{cx:.6f}, {cy:.6f}, 0, {r:.6f}}};')
        agg_ids.append(sid)
        sid += 1
        geo.append(f'Disk({sid}) = {{{cx:.6f}, {cy:.6f}, 0, {r + itz_t:.6f}}};')
        itz_outer_ids.append(sid)
        sid += 1

    agg_list = ", ".join(map(str, agg_ids))
    itz_list = ", ".join(map(str, itz_outer_ids))
    geo += [
        f'frag() = BooleanFragments{{ Surface{{plate()}}; Delete; }}{{ Surface{{{agg_list}, {itz_list}}}; Delete; }};',
        'eps = 1e-5;',
        'agg_surfs() = {}; itz_surfs() = {}; mortar_surfs() = {};',
        'For i In {0:#frag()-1}',
        '  s = frag(i);',
        '  cm() = CenterOfMass Surface{s};',
        '  area = Mass Surface{s};',
        '  is_agg = 0; is_itz = 0;',
    ]
    for cx, cy, r in aggs:
        a_agg = 3.141592653589793 * r * r
        a_itz = 3.141592653589793 * ((r + itz_t) ** 2 - r * r)
        geo += [
            f'  d = Sqrt((cm(0)-{cx:.6f})^2 + (cm(1)-{cy:.6f})^2);',
            f'  If (d < {0.25*r:.6f})',
            f'    If (Fabs(area - {a_agg:.8e}) < {0.12*a_agg:.8e})',
            '      is_agg = 1;',
            f'    ElseIf (Fabs(area - {a_itz:.8e}) < {0.25*a_itz:.8e})',
            '      is_itz = 1;',
            '    EndIf',
            '  EndIf',
        ]
    geo += [
        '  If (is_agg == 1)',
        '    agg_surfs() += {s};',
        '  ElseIf (is_itz == 1)',
        '    itz_surfs() += {s};',
        '  Else',
        '    mortar_surfs() += {s};',
        '  EndIf',
        'EndFor',
        'Physical Surface("aggregate", 1) = {agg_surfs()};',
        'Physical Surface("mortar", 2) = {mortar_surfs()};',
        'Physical Surface("itz", 3) = {itz_surfs()};',
        'bot_c() = Curve In BoundingBox{-eps, -eps, -eps, W+eps, eps, eps};',
        'top_c() = Curve In BoundingBox{-eps, H-eps, -eps, W+eps, H+eps, eps};',
        'Physical Curve("bottom", 10) = {bot_c()};',
        'Physical Curve("top", 11) = {top_c()};',
        f'Mesh.CharacteristicLengthMin = {lc_fine:.6f};',
        f'Mesh.CharacteristicLengthMax = {lc_coarse:.6f};',
        'Mesh.MshFileVersion = 2.2;',
        'Mesh 2;',
    ]
    geo_path = HERE / f"{name}.geo"
    msh_path = HERE / f"{name}.msh"
    geo_path.write_text("\n".join(geo) + "\n", encoding="utf-8")
    subprocess.run(["gmsh", "-2", "-v", "2", str(geo_path), "-o", str(msh_path)], check=True)
    print(f"GENERATED {msh_path.name}: D={D*1000:.0f}mm, aggs={len(aggs)}, size={msh_path.stat().st_size/1024:.1f} KB")


def build_senb_beam_geo(name="meso_senb_beam", seed=77):
    """Notched 3-point bending concrete beam (240mm x 60mm) with 3-phase meso-structure."""
    W, H = 0.240, 0.060
    notch_x, notch_w, notch_h = W / 2.0, 0.004, 0.015
    itz_t = 0.0012
    aggs = pack_aggregates(
        W, H,
        notch_box=(notch_x - 0.010, notch_x + 0.010, -0.002, notch_h + 0.006),
        r_min=0.0045, r_max=0.0085, target_frac=0.26, itz_t=itz_t, seed=seed
    )
    geo = [
        'SetFactory("OpenCASCADE");',
        f'W = {W:.6f}; H = {H:.6f};',
        f'nx = {notch_x:.6f}; nw = {notch_w:.6f}; nh = {notch_h:.6f};',
        'Rectangle(1) = {0, 0, 0, W, H};',
        'Rectangle(2) = {nx - nw/2, -0.001, 0, nw, nh + 0.001};',
        'beam() = BooleanDifference{ Surface{1}; Delete; }{ Surface{2}; Delete; };',
    ]
    sid = 10
    agg_ids, itz_ids = [], []
    for cx, cy, r in aggs:
        geo.append(f'Disk({sid}) = {{{cx:.6f}, {cy:.6f}, 0, {r:.6f}}};')
        agg_ids.append(sid); sid += 1
        geo.append(f'Disk({sid}) = {{{cx:.6f}, {cy:.6f}, 0, {r + itz_t:.6f}}};')
        itz_ids.append(sid); sid += 1

    agg_list = ", ".join(map(str, agg_ids))
    itz_list = ", ".join(map(str, itz_ids))
    geo += [
        f'frag() = BooleanFragments{{ Surface{{beam()}}; Delete; }}{{ Surface{{{agg_list}, {itz_list}}}; Delete; }};',
        'eps = 1e-5;',
        'agg_surfs() = {}; itz_surfs() = {}; mortar_surfs() = {};',
        'For i In {0:#frag()-1}',
        '  s = frag(i);',
        '  cm() = CenterOfMass Surface{s};',
        '  area = Mass Surface{s};',
        '  is_agg = 0; is_itz = 0;',
    ]
    for cx, cy, r in aggs:
        a_agg = 3.141592653589793 * r * r
        a_itz = 3.141592653589793 * ((r + itz_t) ** 2 - r * r)
        geo += [
            f'  d = Sqrt((cm(0)-{cx:.6f})^2 + (cm(1)-{cy:.6f})^2);',
            f'  If (d < {0.25*r:.6f})',
            f'    If (Fabs(area - {a_agg:.8e}) < {0.12*a_agg:.8e})',
            '      is_agg = 1;',
            f'    ElseIf (Fabs(area - {a_itz:.8e}) < {0.25*a_itz:.8e})',
            '      is_itz = 1;',
            '    EndIf',
            '  EndIf',
        ]
    geo += [
        '  If (is_agg == 1)',
        '    agg_surfs() += {s};',
        '  ElseIf (is_itz == 1)',
        '    itz_surfs() += {s};',
        '  Else',
        '    mortar_surfs() += {s};',
        '  EndIf',
        'EndFor',
        'Physical Surface("aggregate", 1) = {agg_surfs()};',
        'Physical Surface("mortar", 2) = {mortar_surfs()};',
        'Physical Surface("itz", 3) = {itz_surfs()};',
        'Mesh.CharacteristicLengthMin = 0.0022;',
        'Mesh.CharacteristicLengthMax = 0.0038;',
        'Mesh.MshFileVersion = 2.2;',
        'Mesh 2;',
    ]
    geo_path = HERE / f"{name}.geo"
    msh_path = HERE / f"{name}.msh"
    geo_path.write_text("\n".join(geo) + "\n", encoding="utf-8")
    subprocess.run(["gmsh", "-2", "-v", "2", str(geo_path), "-o", str(msh_path)], check=True)
    print(f"GENERATED {msh_path.name}: 240x60mm SENB, aggs={len(aggs)}, size={msh_path.stat().st_size/1024:.1f} KB")


if __name__ == "__main__":
    build_notched_plate_geo("meso_tension_50mm", 0.050, lc_fine=0.0018, lc_coarse=0.0028, seed=42)
    build_notched_plate_geo("meso_tension_100mm", 0.100, lc_fine=0.0030, lc_coarse=0.0048, seed=42)
    build_notched_plate_geo("meso_tension_200mm", 0.200, lc_fine=0.0055, lc_coarse=0.0085, seed=42)
    build_senb_beam_geo("meso_senb_beam", seed=77)
