SetFactory("OpenCASCADE");
Box(1)={0,0,0,30,20,10}; Box(2)={30,0,0,30,20,10};
v()=BooleanFragments{Volume{1};Delete;}{Volume{2};Delete;};
Physical Volume("Left")={v(0)}; Physical Volume("Right")={v(1)};
Box(3)={72,0,0,30,20,10}; Physical Volume("Separate")={3};
