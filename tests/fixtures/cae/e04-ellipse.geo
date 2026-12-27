SetFactory("OpenCASCADE");
Point(1)={0,0,0};Point(2)={20,0,0};Point(3)={0,2,0};
Line(1)={1,2};Ellipse(2)={2,1,2,3};Line(3)={3,1};
Curve Loop(1)={1,2,3};Plane Surface(1)={1};Physical Surface("Oval")={1};
