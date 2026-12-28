SetFactory("OpenCASCADE");
Box(1)={0,0,0,30,24,10}; Box(2)={30,0,0,30,24,10};
For k In {0:3}
  Circle(101+k)={15,12,-1,5,k*Pi/2,(k+1)*Pi/2};
  Ellipse(201+k)={45,12,-1,7,4,k*Pi/2,(k+1)*Pi/2};
EndFor
Curve Loop(101)={101,102,103,104}; Plane Surface(101)={101};
Curve Loop(201)={201,202,203,204}; Plane Surface(201)={201};
a()=Extrude{0,0,12}{Surface{101};};
b()=Extrude{0,0,12}{Surface{201};};
l()=BooleanDifference{Volume{1};Delete;}{Volume{a(1)};Delete;};
r()=BooleanDifference{Volume{2};Delete;}{Volume{b(1)};Delete;};
v()=BooleanFragments{Volume{l()};Delete;}{Volume{r()};Delete;};
Recursive Delete { Curve{102:104,202:204}; }
Physical Volume("Left")={v(0)}; Physical Volume("Right")={v(1)};
