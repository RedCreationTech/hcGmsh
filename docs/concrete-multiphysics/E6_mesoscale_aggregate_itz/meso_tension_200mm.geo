SetFactory("OpenCASCADE");
W = 0.200000; H = 0.200000;
a0 = 0.040000; nh = 0.005000;
Rectangle(1) = {0, 0, 0, W, H};
Rectangle(2) = {-0.001*W, H/2 - nh/2, 0, a0 + 0.001*W, nh};
plate() = BooleanDifference{ Surface{1}; Delete; }{ Surface{2}; Delete; };
Disk(10) = {0.135739, 0.126706, 0, 0.013232};
Disk(11) = {0.135739, 0.126706, 0, 0.016032};
Disk(12) = {0.031200, 0.142635, 0, 0.019094};
Disk(13) = {0.031200, 0.142635, 0, 0.021894};
Disk(14) = {0.077374, 0.051203, 0, 0.017981};
Disk(15) = {0.077374, 0.051203, 0, 0.020781};
Disk(16) = {0.083464, 0.107085, 0, 0.020731};
Disk(17) = {0.083464, 0.107085, 0, 0.023531};
Disk(18) = {0.129469, 0.034575, 0, 0.016774};
Disk(19) = {0.129469, 0.034575, 0, 0.019574};
Disk(20) = {0.161223, 0.093923, 0, 0.014956};
Disk(21) = {0.161223, 0.093923, 0, 0.017756};
Disk(22) = {0.112717, 0.159811, 0, 0.013627};
Disk(23) = {0.112717, 0.159811, 0, 0.016427};
Disk(24) = {0.166496, 0.155072, 0, 0.015537};
Disk(25) = {0.166496, 0.155072, 0, 0.018337};
Disk(26) = {0.081310, 0.174945, 0, 0.011586};
Disk(27) = {0.081310, 0.174945, 0, 0.014386};
Disk(28) = {0.170246, 0.035987, 0, 0.012574};
Disk(29) = {0.170246, 0.035987, 0, 0.015374};
Disk(30) = {0.125326, 0.073817, 0, 0.011700};
Disk(31) = {0.125326, 0.073817, 0, 0.014500};
Disk(32) = {0.027895, 0.061314, 0, 0.012991};
Disk(33) = {0.027895, 0.061314, 0, 0.015791};
Disk(34) = {0.041022, 0.024959, 0, 0.013567};
Disk(35) = {0.041022, 0.024959, 0, 0.016367};
frag() = BooleanFragments{ Surface{plate()}; Delete; }{ Surface{10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30, 32, 34, 11, 13, 15, 17, 19, 21, 23, 25, 27, 29, 31, 33, 35}; Delete; };
eps = 1e-5;
agg_surfs() = {}; itz_surfs() = {}; mortar_surfs() = {};
For i In {0:#frag()-1}
  s = frag(i);
  cm() = CenterOfMass Surface{s};
  area = Mass Surface{s};
  is_agg = 0; is_itz = 0;
  d = Sqrt((cm(0)-0.135739)^2 + (cm(1)-0.126706)^2);
  If (d < 0.003308)
    If (Fabs(area - 5.50057266e-04) < 6.60068719e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 2.57421478e-04) < 6.43553695e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.031200)^2 + (cm(1)-0.142635)^2);
  If (d < 0.004774)
    If (Fabs(area - 1.14540102e-03) < 1.37448122e-04)
      is_agg = 1;
    ElseIf (Fabs(area - 3.60554637e-04) < 9.01386593e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.077374)^2 + (cm(1)-0.051203)^2);
  If (d < 0.004495)
    If (Fabs(area - 1.01577281e-03) < 1.21892738e-04)
      is_agg = 1;
    ElseIf (Fabs(area - 3.40975291e-04) < 8.52438228e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.083464)^2 + (cm(1)-0.107085)^2);
  If (d < 0.005183)
    If (Fabs(area - 1.35019651e-03) < 1.62023581e-04)
      is_agg = 1;
    ElseIf (Fabs(area - 3.89351661e-04) < 9.73379152e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.129469)^2 + (cm(1)-0.034575)^2);
  If (d < 0.004193)
    If (Fabs(area - 8.83890304e-04) < 1.06066836e-04)
      is_agg = 1;
    ElseIf (Fabs(area - 3.19725288e-04) < 7.99313221e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.161223)^2 + (cm(1)-0.093923)^2);
  If (d < 0.003739)
    If (Fabs(area - 7.02747505e-04) < 8.43297006e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 2.87755393e-04) < 7.19388483e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.112717)^2 + (cm(1)-0.159811)^2);
  If (d < 0.003407)
    If (Fabs(area - 5.83414079e-04) < 7.00096895e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 2.64376112e-04) < 6.60940280e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.166496)^2 + (cm(1)-0.155072)^2);
  If (d < 0.003884)
    If (Fabs(area - 7.58398485e-04) < 9.10078182e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 2.97975437e-04) < 7.44938593e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.081310)^2 + (cm(1)-0.174945)^2);
  If (d < 0.002897)
    If (Fabs(area - 4.21738704e-04) < 5.06086445e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 2.28467872e-04) < 5.71169681e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.170246)^2 + (cm(1)-0.035987)^2);
  If (d < 0.003144)
    If (Fabs(area - 4.96728859e-04) < 5.96074631e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 2.45849206e-04) < 6.14623015e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.125326)^2 + (cm(1)-0.073817)^2);
  If (d < 0.002925)
    If (Fabs(area - 4.30033366e-04) < 5.16040040e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 2.30462630e-04) < 5.76156574e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.027895)^2 + (cm(1)-0.061314)^2);
  If (d < 0.003248)
    If (Fabs(area - 5.30218713e-04) < 6.36262456e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 2.53184961e-04) < 6.32962403e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.041022)^2 + (cm(1)-0.024959)^2);
  If (d < 0.003392)
    If (Fabs(area - 5.78216653e-04) < 6.93859984e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 2.63305817e-04) < 6.58264543e-05)
      is_itz = 1;
    EndIf
  EndIf
  If (is_agg == 1)
    agg_surfs() += {s};
  ElseIf (is_itz == 1)
    itz_surfs() += {s};
  Else
    mortar_surfs() += {s};
  EndIf
EndFor
Physical Surface("aggregate", 1) = {agg_surfs()};
Physical Surface("mortar", 2) = {mortar_surfs()};
Physical Surface("itz", 3) = {itz_surfs()};
bot_c() = Curve In BoundingBox{-eps, -eps, -eps, W+eps, eps, eps};
top_c() = Curve In BoundingBox{-eps, H-eps, -eps, W+eps, H+eps, eps};
Physical Curve("bottom", 10) = {bot_c()};
Physical Curve("top", 11) = {top_c()};
Mesh.CharacteristicLengthMin = 0.005500;
Mesh.CharacteristicLengthMax = 0.008500;
Mesh.MshFileVersion = 2.2;
Mesh 2;
