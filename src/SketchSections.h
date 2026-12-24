#pragma once
#include <TopoDS_Shape.hxx>
#include <vector>
namespace gmp {
class SketchDocument;
// Reuse the sketcher's loop nesting and exact arcs before applying the
// selected face's local frame. No temporary Gmsh model is created.
std::vector<TopoDS_Shape> sketch_sections(const SketchDocument &, bool shell);
} // namespace gmp
