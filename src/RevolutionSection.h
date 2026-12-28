#pragma once
#include <gp_Ax1.hxx>
#include <TopoDS_Shape.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>
#include <array>
#include <cmath>
#include <vector>

namespace gmp {
class SketchDocument;
struct RevolutionPitch;
// Build the tool in the local sketch plane before transforming to a support face.
std::vector<TopoDS_Shape> revolution_profiles(const SketchDocument& doc, bool shell);
TopoDS_Shape revolve_section(const TopoDS_Shape& profile, double angle,
                             const gp_Ax1& axis, RevolutionPitch pitch);

// In wire traversal order, used to protect the assignment of shell face groups.
std::vector<std::vector<int>> shell_chains(const SketchDocument& doc);

// Use the area centroid including holes for a face, the length centroid for a wire.
// The pitch sign and rotation sign independently determine the initial tilt.
struct RevolutionSection {
  gp_Pnt center;
  gp_Vec radial;
  gp_Trsf tilt(double signedAdvance) const {
    gp_Trsf transform;
    if (signedAdvance != 0.)
      transform.SetRotation(gp_Ax1(center, gp_Dir(radial)),
                            std::atan2(signedAdvance / (2. * std::acos(-1.)), radial.Magnitude()));
    return transform;
  }
};

struct RevolutionContour {
  RevolutionSection section;
  std::vector<int> entities;
  std::vector<gp_Pnt> vertices;
  std::vector<std::array<int, 3>> triangles;
};

// Geometry only. Does not change the Gmsh model or create feature files.
std::vector<RevolutionContour> revolution_contours(const SketchDocument& doc, int axisId, bool shell = false);
} // namespace gmp
