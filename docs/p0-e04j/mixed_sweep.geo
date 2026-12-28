SetFactory("OpenCASCADE");
Box(1)={0,0,0,44,24,10}; Cylinder(2)={22,12,-1,0,0,12,5};
v()=BooleanDifference{Volume{1};Delete;}{Volume{2};Delete;};
w()=Translate{54,0,0}{Duplicata{Volume{v()};}};
Physical Volume("Left")={v()}; Physical Volume("Right")={w()};
