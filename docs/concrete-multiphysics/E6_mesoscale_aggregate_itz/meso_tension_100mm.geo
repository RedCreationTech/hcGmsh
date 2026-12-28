SetFactory("OpenCASCADE");
W = 0.100000; H = 0.100000;
a0 = 0.020000; nh = 0.002500;
Rectangle(1) = {0, 0, 0, W, H};
Rectangle(2) = {-0.001*W, H/2 - nh/2, 0, a0 + 0.001*W, nh};
plate() = BooleanDifference{ Surface{1}; Delete; }{ Surface{2}; Delete; };
Disk(10) = {0.067870, 0.063353, 0, 0.006616};
Disk(11) = {0.067870, 0.063353, 0, 0.008016};
Disk(12) = {0.015600, 0.071317, 0, 0.009547};
Disk(13) = {0.015600, 0.071317, 0, 0.010947};
Disk(14) = {0.038687, 0.025602, 0, 0.008991};
Disk(15) = {0.038687, 0.025602, 0, 0.010391};
Disk(16) = {0.041732, 0.053542, 0, 0.010366};
Disk(17) = {0.041732, 0.053542, 0, 0.011766};
Disk(18) = {0.064735, 0.017287, 0, 0.008387};
Disk(19) = {0.064735, 0.017287, 0, 0.009787};
Disk(20) = {0.080612, 0.046961, 0, 0.007478};
Disk(21) = {0.080612, 0.046961, 0, 0.008878};
Disk(22) = {0.056359, 0.079905, 0, 0.006814};
Disk(23) = {0.056359, 0.079905, 0, 0.008214};
Disk(24) = {0.083248, 0.077536, 0, 0.007769};
Disk(25) = {0.083248, 0.077536, 0, 0.009169};
Disk(26) = {0.040655, 0.087472, 0, 0.005793};
Disk(27) = {0.040655, 0.087472, 0, 0.007193};
Disk(28) = {0.085123, 0.017994, 0, 0.006287};
Disk(29) = {0.085123, 0.017994, 0, 0.007687};
Disk(30) = {0.062663, 0.036908, 0, 0.005850};
Disk(31) = {0.062663, 0.036908, 0, 0.007250};
Disk(32) = {0.013947, 0.030657, 0, 0.006496};
Disk(33) = {0.013947, 0.030657, 0, 0.007896};
Disk(34) = {0.020511, 0.012480, 0, 0.006783};
Disk(35) = {0.020511, 0.012480, 0, 0.008183};
frag() = BooleanFragments{ Surface{plate()}; Delete; }{ Surface{10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30, 32, 34, 11, 13, 15, 17, 19, 21, 23, 25, 27, 29, 31, 33, 35}; Delete; };
eps = 1e-5;
agg_surfs() = {}; itz_surfs() = {}; mortar_surfs() = {};
For i In {0:#frag()-1}
  s = frag(i);
  cm() = CenterOfMass Surface{s};
  area = Mass Surface{s};
  is_agg = 0; is_itz = 0;
  d = Sqrt((cm(0)-0.067870)^2 + (cm(1)-0.063353)^2);
  If (d < 0.001654)
    If (Fabs(area - 1.37514317e-04) < 1.65017180e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 6.43553695e-05) < 1.60888424e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.015600)^2 + (cm(1)-0.071317)^2);
  If (d < 0.002387)
    If (Fabs(area - 2.86350254e-04) < 3.43620305e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 9.01386593e-05) < 2.25346648e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.038687)^2 + (cm(1)-0.025602)^2);
  If (d < 0.002248)
    If (Fabs(area - 2.53943203e-04) < 3.04731844e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 8.52438228e-05) < 2.13109557e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.041732)^2 + (cm(1)-0.053542)^2);
  If (d < 0.002591)
    If (Fabs(area - 3.37549127e-04) < 4.05058953e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 9.73379152e-05) < 2.43344788e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.064735)^2 + (cm(1)-0.017287)^2);
  If (d < 0.002097)
    If (Fabs(area - 2.20972576e-04) < 2.65167091e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 7.99313221e-05) < 1.99828305e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.080612)^2 + (cm(1)-0.046961)^2);
  If (d < 0.001870)
    If (Fabs(area - 1.75686876e-04) < 2.10824252e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 7.19388483e-05) < 1.79847121e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.056359)^2 + (cm(1)-0.079905)^2);
  If (d < 0.001703)
    If (Fabs(area - 1.45853520e-04) < 1.75024224e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 6.60940280e-05) < 1.65235070e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.083248)^2 + (cm(1)-0.077536)^2);
  If (d < 0.001942)
    If (Fabs(area - 1.89599621e-04) < 2.27519546e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 7.44938593e-05) < 1.86234648e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.040655)^2 + (cm(1)-0.087472)^2);
  If (d < 0.001448)
    If (Fabs(area - 1.05434676e-04) < 1.26521611e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 5.71169681e-05) < 1.42792420e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.085123)^2 + (cm(1)-0.017994)^2);
  If (d < 0.001572)
    If (Fabs(area - 1.24182215e-04) < 1.49018658e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 6.14623015e-05) < 1.53655754e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.062663)^2 + (cm(1)-0.036908)^2);
  If (d < 0.001462)
    If (Fabs(area - 1.07508342e-04) < 1.29010010e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 5.76156574e-05) < 1.44039144e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.013947)^2 + (cm(1)-0.030657)^2);
  If (d < 0.001624)
    If (Fabs(area - 1.32554678e-04) < 1.59065614e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 6.32962403e-05) < 1.58240601e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.020511)^2 + (cm(1)-0.012480)^2);
  If (d < 0.001696)
    If (Fabs(area - 1.44554163e-04) < 1.73464996e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 6.58264543e-05) < 1.64566136e-05)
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
Mesh.CharacteristicLengthMin = 0.003000;
Mesh.CharacteristicLengthMax = 0.004800;
Mesh.MshFileVersion = 2.2;
Mesh 2;
