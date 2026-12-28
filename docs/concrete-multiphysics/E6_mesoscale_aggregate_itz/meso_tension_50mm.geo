SetFactory("OpenCASCADE");
W = 0.050000; H = 0.050000;
a0 = 0.010000; nh = 0.001250;
Rectangle(1) = {0, 0, 0, W, H};
Rectangle(2) = {-0.001*W, H/2 - nh/2, 0, a0 + 0.001*W, nh};
plate() = BooleanDifference{ Surface{1}; Delete; }{ Surface{2}; Delete; };
Disk(10) = {0.033698, 0.031500, 0, 0.003308};
Disk(11) = {0.033698, 0.031500, 0, 0.004508};
Disk(12) = {0.019503, 0.013145, 0, 0.004495};
Disk(13) = {0.019503, 0.013145, 0, 0.005695};
Disk(14) = {0.020987, 0.026719, 0, 0.005183};
Disk(15) = {0.020987, 0.026719, 0, 0.006383};
Disk(16) = {0.032163, 0.009098, 0, 0.004193};
Disk(17) = {0.032163, 0.009098, 0, 0.005393};
Disk(18) = {0.016413, 0.041092, 0, 0.003274};
Disk(19) = {0.016413, 0.041092, 0, 0.004474};
Disk(20) = {0.041221, 0.039317, 0, 0.002799};
Disk(21) = {0.041221, 0.039317, 0, 0.003999};
Disk(22) = {0.040513, 0.022916, 0, 0.003375};
Disk(23) = {0.040513, 0.022916, 0, 0.004575};
Disk(24) = {0.009682, 0.007391, 0, 0.003381};
Disk(25) = {0.009682, 0.007391, 0, 0.004581};
Disk(26) = {0.028165, 0.043164, 0, 0.003496};
Disk(27) = {0.028165, 0.043164, 0, 0.004696};
Disk(28) = {0.007279, 0.035569, 0, 0.003384};
Disk(29) = {0.007279, 0.035569, 0, 0.004584};
Disk(30) = {0.043354, 0.011702, 0, 0.003083};
Disk(31) = {0.043354, 0.011702, 0, 0.004283};
Disk(32) = {0.030691, 0.020012, 0, 0.003185};
Disk(33) = {0.030691, 0.020012, 0, 0.004385};
frag() = BooleanFragments{ Surface{plate()}; Delete; }{ Surface{10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30, 32, 11, 13, 15, 17, 19, 21, 23, 25, 27, 29, 31, 33}; Delete; };
eps = 1e-5;
agg_surfs() = {}; itz_surfs() = {}; mortar_surfs() = {};
For i In {0:#frag()-1}
  s = frag(i);
  cm() = CenterOfMass Surface{s};
  area = Mass Surface{s};
  is_agg = 0; is_itz = 0;
  d = Sqrt((cm(0)-0.033698)^2 + (cm(1)-0.031500)^2);
  If (d < 0.000827)
    If (Fabs(area - 3.43785791e-05) < 4.12542950e-06)
      is_agg = 1;
    ElseIf (Fabs(area - 2.94658282e-05) < 7.36645706e-06)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.019503)^2 + (cm(1)-0.013145)^2);
  If (d < 0.001124)
    If (Fabs(area - 6.34858008e-05) < 7.61829609e-06)
      is_agg = 1;
    ElseIf (Fabs(area - 3.84180225e-05) < 9.60450563e-06)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.020987)^2 + (cm(1)-0.026719)^2);
  If (d < 0.001296)
    If (Fabs(area - 8.43872818e-05) < 1.01264738e-05)
      is_agg = 1;
    ElseIf (Fabs(area - 4.36012049e-05) < 1.09003012e-05)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.032163)^2 + (cm(1)-0.009098)^2);
  If (d < 0.001048)
    If (Fabs(area - 5.52431440e-05) < 6.62917728e-06)
      is_agg = 1;
    ElseIf (Fabs(area - 3.61412365e-05) < 9.03530912e-06)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.016413)^2 + (cm(1)-0.041092)^2);
  If (d < 0.000818)
    If (Fabs(area - 3.36701894e-05) < 4.04042273e-06)
      is_agg = 1;
    ElseIf (Fabs(area - 2.92075194e-05) < 7.30187986e-06)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.041221)^2 + (cm(1)-0.039317)^2);
  If (d < 0.000700)
    If (Fabs(area - 2.46070777e-05) < 2.95284932e-06)
      is_agg = 1;
    ElseIf (Fabs(area - 2.56255329e-05) < 6.40638322e-06)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.040513)^2 + (cm(1)-0.022916)^2);
  If (d < 0.000844)
    If (Fabs(area - 3.57744435e-05) < 4.29293322e-06)
      is_agg = 1;
    ElseIf (Fabs(area - 2.99671455e-05) < 7.49178639e-06)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.009682)^2 + (cm(1)-0.007391)^2);
  If (d < 0.000845)
    If (Fabs(area - 3.59052290e-05) < 4.30862748e-06)
      is_agg = 1;
    ElseIf (Fabs(area - 3.00136113e-05) < 7.50340282e-06)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.028165)^2 + (cm(1)-0.043164)^2);
  If (d < 0.000874)
    If (Fabs(area - 3.84051547e-05) < 4.60861856e-06)
      is_agg = 1;
    ElseIf (Fabs(area - 3.08860501e-05) < 7.72151253e-06)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.007279)^2 + (cm(1)-0.035569)^2);
  If (d < 0.000846)
    If (Fabs(area - 3.59784818e-05) < 4.31741781e-06)
      is_agg = 1;
    ElseIf (Fabs(area - 3.00395997e-05) < 7.50989993e-06)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.043354)^2 + (cm(1)-0.011702)^2);
  If (d < 0.000771)
    If (Fabs(area - 2.98578856e-05) < 3.58294627e-06)
      is_agg = 1;
    ElseIf (Fabs(area - 2.77681523e-05) < 6.94203807e-06)
      is_itz = 1;
    EndIf
  EndIf
  d = Sqrt((cm(0)-0.030691)^2 + (cm(1)-0.020012)^2);
  If (d < 0.000796)
    If (Fabs(area - 3.18615095e-05) < 3.82338114e-06)
      is_agg = 1;
    ElseIf (Fabs(area - 2.85353968e-05) < 7.13384919e-06)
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
Mesh.CharacteristicLengthMin = 0.001800;
Mesh.CharacteristicLengthMax = 0.002800;
Mesh.MshFileVersion = 2.2;
Mesh 2;
