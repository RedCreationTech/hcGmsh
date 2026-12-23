// Quarter cross-section of a 1 x 0.10 x 0.10 m prism, using y=0 and z=0 as symmetry planes.
SetFactory("OpenCASCADE");
L = 1;
b = 0.05;
eps = 1e-6;
Box(1) = {0, 0, 0, L, b, b};
left() = Surface In BoundingBox{-eps,-eps,-eps, eps,b+eps,b+eps};
right() = Surface In BoundingBox{L-eps,-eps,-eps, L+eps,b+eps,b+eps};
ysym() = Surface In BoundingBox{-eps,-eps,-eps, L+eps,eps,b+eps};
zsym() = Surface In BoundingBox{-eps,-eps,-eps, L+eps,b+eps,eps};
Physical Volume("concrete", 1) = {1};
Physical Surface("left", 2) = {left()};
Physical Surface("right", 3) = {right()};
Physical Surface("ysym", 4) = {ysym()};
Physical Surface("zsym", 5) = {zsym()};
Mesh.MeshSizeMin = 0.025;
Mesh.MeshSizeMax = 0.025;
Mesh.MshFileVersion = 2.2;
Mesh.Binary = 0;
