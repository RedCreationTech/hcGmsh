SetFactory("OpenCASCADE");
Box(1)={0,0,0,30,24,10}; Box(2)={30,0,0,30,24,10};
Cylinder(3)={15,12,-1,0,0,12,5};
Disk(40)={45,12,-1,7,4};
b()=Extrude{0,0,12}{Surface{40};};
l()=BooleanDifference{Volume{1};Delete;}{Volume{3};Delete;};
r()=BooleanDifference{Volume{2};Delete;}{Volume{b(1)};Delete;};
v()=BooleanFragments{Volume{l()};Delete;}{Volume{r()};Delete;};
Physical Volume("Left")={v(0)}; Physical Volume("Right")={v(1)};
