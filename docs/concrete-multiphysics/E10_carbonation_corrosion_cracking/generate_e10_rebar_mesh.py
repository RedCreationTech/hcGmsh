#!/usr/bin/env python3
"""Generate Gmsh 4.15.2 OCC 2D concrete cover section with circular rebar hole for E10."""
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
GEO = HERE / "cover_rebar_section.geo"
OUT = HERE / "cover_rebar_section.msh"

GEO_TEXT = """SetFactory("OpenCASCADE");

W = 0.10;
H = 0.10;
cx = 0.05;
cy = 0.032;
r = 0.008;

rect = newreg;
Rectangle(rect) = {0, 0, 0, W, H};

hole = newreg;
Disk(hole) = {cx, cy, 0, r, r};

s[] = BooleanDifference{ Surface{rect}; Delete; }{ Surface{hole}; Delete; };
Physical Surface("concrete", 1) = {s[0]};

b[] = Boundary{ Surface{s[0]}; };
bottom[] = {};
top[] = {};
left[] = {};
right[] = {};
rebar[] = {};
For i In {0:#b[]-1}
  c = b[i];
  bb[] = BoundingBox Curve{c};
  If (Abs(bb[1]) < 1e-6 && Abs(bb[4]) < 1e-6)
    bottom[] += {c};
  ElseIf (Abs(bb[1] - H) < 1e-6 && Abs(bb[4] - H) < 1e-6)
    top[] += {c};
  ElseIf (Abs(bb[0]) < 1e-6 && Abs(bb[3]) < 1e-6)
    left[] += {c};
  ElseIf (Abs(bb[0] - W) < 1e-6 && Abs(bb[3] - W) < 1e-6)
    right[] += {c};
  Else
    rebar[] += {c};
  EndIf
EndFor

Physical Curve("bottom", 10) = {bottom[]};
Physical Curve("top", 11) = {top[]};
Physical Curve("left", 12) = {left[]};
Physical Curve("right", 13) = {right[]};
Physical Curve("rebar_hole", 14) = {rebar[]};

Field[1] = Box;
Field[1].VIn = 0.0016;
Field[1].VOut = 0.0045;
Field[1].XMin = 0.015;
Field[1].XMax = 0.085;
Field[1].YMin = -0.001;
Field[1].YMax = 0.052;
Field[1].Thickness = 0.012;
Background Field = 1;

Mesh.MshFileVersion = 2.2;
Mesh.CharacteristicLengthExtendFromBoundary = 0;
"""

def main():
    GEO.write_text(GEO_TEXT, encoding="utf-8")
    subprocess.run(["gmsh", str(GEO), "-2", "-o", str(OUT), "-v", "2"], check=True)
    # Quick summary of nodes & elements & physical names
    lines = OUT.read_text(encoding="utf-8").splitlines()
    in_names = False
    names = []
    nodes = 0
    for i, ln in enumerate(lines):
        if ln == "$PhysicalNames":
            in_names = True
            continue
        if ln == "$EndPhysicalNames":
            in_names = False
            continue
        if in_names and not ln.isdigit():
            names.append(ln)
        if ln == "$Nodes":
            nodes = int(lines[i + 1])
    print(f"WROTE {OUT} ({OUT.stat().st_size} bytes): nodes={nodes}, physical={names}")

if __name__ == "__main__":
    main()
