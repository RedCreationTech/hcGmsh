#pragma once
#include "gmp/SketchDocument.h"
#include <string>

// The project file and the structured sketch API use the same names.
namespace gmp::sketch_names {
const char *entity_type_str(SketchEntityType);
std::string role_str(SketchPointRole);
SketchPointRole role_from_str(const std::string &);
const char *constraint_type_str(SketchConstraintType);
bool constraint_type_from_str(const std::string &, SketchConstraintType *);
} // namespace gmp::sketch_names
