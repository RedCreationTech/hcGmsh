SetFactory("OpenCASCADE");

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
