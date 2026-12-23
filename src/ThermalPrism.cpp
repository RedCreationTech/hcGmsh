#include "gmp/ThermalPrism.h"

#include <QSet>
#include <cmath>

namespace gmp {
namespace {
const QStringList groups{"concrete", "left", "right", "ysym", "zsym"};
const QStringList rules{"volume", "x_min", "x_max", "y_min", "z_min"};
}

QList<ModelEdit> ThermalPrism::recipe() {
  QList<ModelEdit> edits;
  auto add = [&](QString kind, QString name, QVariantMap params) {
    ModelEdit edit;
    edit.name = name;
    edit.kind = kind;
    edit.params = params;
    edit.alias = kind + "/" + name;
    edits.append(edit);
  };
  add("Parts", "bar", {{"type", "ThermalPrism"}, {"length", "1"},
      {"width", "0.05"}, {"height", "0.05"}, {"mesh_size", "0.025"}});
  add("Assembly", "bar-1", {{"type", "PartInstance"}, {"part", "bar"},
      {"translate_x", "0"}, {"translate_y", "0"}, {"translate_z", "0"},
      {"rotate_x", "0"}, {"rotate_y", "0"}, {"rotate_z", "0"},
      {"scale_x", "1"}, {"scale_y", "1"}, {"scale_z", "1"},
      {"visible", "true"}, {"order", "1"}});
  for (int i = 0; i < groups.size(); ++i)
    add("Selections", groups[i], {{"type", "PrismRegion"}, {"rule", rules[i]},
                                  {"dim", i == 0 ? "3" : "2"}, {"instance", "bar-1"}});
  add("Variables", "T", {{"role", "auxiliary"}, {"initial_condition", "313.15"},
                          {"family", "LAGRANGE"}, {"order", "FIRST"}});
  add("Materials", "elasticity", {{"type", "ComputeIsotropicElasticityTensor"},
       {"youngs_modulus", "30000000000"}, {"poissons_ratio", "0.2"}});
  add("Sections", "concrete_section", {{"type", "SolidSection"},
       {"material", "elasticity"}, {"block", "concrete"}});
  add("Materials", "thermal", {{"type", "ComputeThermalExpansionEigenstrain"},
       {"temperature", "T"}, {"stress_free_temperature", "293.15"},
       {"thermal_expansion_coeff", "1e-5"}, {"eigenstrain_name", "thermal_expansion"},
       {"region_section", "concrete_section"}});
  add("Materials", "stress", {{"type", "ComputeLinearElasticStress"},
                              {"region_section", "concrete_section"}});
  add("Physics", "solid", {{"action", "QuasiStatic"}, {"block", "concrete"},
       {"strain", "SMALL"}, {"add_variables", "true"}, {"automatic_eigenstrain_names", "true"},
       {"generate_output", "stress_xx stress_yy stress_zz"}});
  auto bc = [&](QString name, QString variable, QString face) {
    add("BC", name, {{"type", "DirichletBC"}, {"boundary", face},
                     {"variable", variable}, {"value", "0"}});
  };
  bc("left_x", "disp_x", "left");
  bc("sym_y", "disp_y", "ysym");
  bc("sym_z", "disp_z", "zsym");
  add("Steps", "steady", {{"type", "Steady"}, {"solve_type", "PJFNK"},
      {"nl_abs_tol", "1e-6"}, {"nl_rel_tol", "1e-10"},
      {"petsc_options_iname", "-pc_type"}, {"petsc_options_value", "lu"}});
  add("Outputs", "files", {{"type", "Exodus"}, {"field_outputs", ""},
                            {"output_exodus", "true"}, {"output_csv", "true"}});
  auto average = [&](QString name, QString variable, QString boundary = {}) {
    QVariantMap params{{"role", "scalar_postprocessor"}, {"variable", variable},
        {"execute_on", "TIMESTEP_END"},
        {"type", boundary.isEmpty() ? "ElementAverageValue" : "SideAverageValue"}};
    if (!boundary.isEmpty()) params.insert("boundary", boundary);
    add("Outputs", name, params);
  };
  average("T_mean", "T");
  average("ux_right", "disp_x", "right");
  average("sxx_mean", "stress_xx");
  return edits;
}

bool ThermalPrism::active(const QList<ProjectModelEntry>& entries) {
  for (const auto& e : entries)
    if ((e.kind == "Parts" && e.params.value("type") == "ThermalPrism") ||
        (e.kind == "Selections" && e.params.value("type") == "PrismRegion")) return true;
  return false;
}

QVariantMap ThermalPrism::geometry(const QList<ProjectModelEntry>& entries) {
  QVariantMap part, instance;
  QString name, instance_name;
  QSet<QString> selections;
  for (const auto& e : entries) {
    if (e.kind == "Parts") {
      if (!part.isEmpty() || e.params.value("type") != "ThermalPrism") return {};
      part = e.params;
      name = e.name;
    }
    if (e.kind == "Assembly") {
      if (!instance.isEmpty()) return {};
      instance = e.params;
      instance_name = e.name;
    }
  }
  if (part.isEmpty() || instance.value("type") != "PartInstance" || instance.value("part") != name || instance.value("visible") != "true")
    return {};
  for (const auto* axis : {"x", "y", "z"}) {
    for (const auto* prefix : {"translate_", "rotate_", "scale_"}) {
      bool ok = false;
      const QString key = QString(prefix) + axis;
      if (instance.value(key).toDouble(&ok) != (key.startsWith("scale") ? 1 : 0) || !ok)
        return {};
    }
  }
  for (const auto& e : entries) {
    if (e.kind != "Selections") continue;
    const int i = groups.indexOf(e.name);
    if (i < 0 || e.params.value("type") != "PrismRegion" || e.params.value("rule") != rules[i] || e.params.value("instance") != instance_name ||
        e.params.value("dim").toInt() != (i == 0 ? 3 : 2)) return {};
    selections.insert(e.name);
  }
  if (selections.size() != groups.size() || !FieldContext{}.validate("Parts", part).isEmpty()) return {};
  return part;
}

QString ThermalPrism::check(const QList<ProjectModelEntry>& entries) {
  if (geometry(entries).isEmpty())
    return "Expected one untransformed prism and its five named geometric selections.";
  QMap<QString, QList<ProjectModelEntry>> by_kind;
  QMap<QString, QVariantMap> materials, stats;
  QSet<QString> constraints;
  int files = 0;
  for (const auto& e : entries) {
    by_kind[e.kind] << e;
    const auto& p = e.params;
    if (e.kind == "Materials") materials.insert(p.value("type").toString(), p);
    if (e.kind == "BC") {
      bool ok = false;
      if (p.value("type") != "DirichletBC" || p.value("value").toDouble(&ok) != 0 || !ok)
        return "Free expansion requires zero displacement symmetry conditions.";
      constraints.insert(p.value("boundary").toString() + "/" + p.value("variable").toString());
    }
    if (e.kind == "Outputs") {
      if (p.value("role") == "scalar_postprocessor") stats[e.name] = p;
      else if (p.value("output_exodus").toBool() && p.value("output_csv").toBool()) ++files;
    }
  }
  if (constraints != QSet<QString>{"left/disp_x", "ysym/disp_y", "zsym/disp_z"} ||
      by_kind["BC"].size() != 3 || !by_kind["Loads"].isEmpty() || !by_kind["Interactions"].isEmpty())
    return "Use only left/disp_x, ysym/disp_y and zsym/disp_z. Keep right free.";
  if (by_kind["Steps"].size() != 1 || by_kind["Steps"].first().params.value("type") != "Steady")
    return "The free expansion case requires one Steady step.";
  const auto step = by_kind["Steps"].first().params;
  if (!QStringList{"PJFNK", "NEWTON"}.contains(step.value("solve_type").toString()) ||
      step.value("petsc_options_iname").toString().simplified().split(' ', Qt::SkipEmptyParts).size() !=
      step.value("petsc_options_value").toString().simplified().split(' ', Qt::SkipEmptyParts).size())
    return "Check solve_type and the paired PETSc options.";
  for (const auto* key : {"nl_abs_tol", "nl_rel_tol"}) {
    const double value = step.value(key).toDouble();
    if (!std::isfinite(value) || value <= 0) return QString(key) + " must be positive.";
  }
  if (by_kind["Physics"].size() != 1) return "Expected one solid mechanics action.";
  const auto solid = by_kind["Physics"].first().params;
  if (solid.value("action") != "QuasiStatic" || solid.value("strain") != "SMALL" ||
      solid.value("block") != "concrete" || !solid.value("automatic_eigenstrain_names").toBool() ||
      !solid.value("add_variables").toBool()) return "Check the small-strain solid action.";
  for (const auto* field : {"stress_xx", "stress_yy", "stress_zz"})
    if (!solid.value("generate_output").toString().split(' ').contains(field))
      return "Missing required stress output.";
  if (by_kind["Variables"].size() != 1 || by_kind["Variables"].first().params.value("role") != "auxiliary")
    return "A prescribed auxiliary temperature is required.";
  const auto variable = by_kind["Variables"].first();
  if (variable.params.value("family") != "LAGRANGE" || variable.params.value("order") != "FIRST" ||
      variable.params.value("initial_condition").toDouble() < 0)
    return "Use a first-order Lagrange temperature in kelvin.";
  const QString temperature = variable.name;
  const auto thermal = materials.value("ComputeThermalExpansionEigenstrain");
  if (by_kind["Sections"].size() != 1 || by_kind["Materials"].size() != 3 ||
      !materials.contains("ComputeLinearElasticStress") ||
      !materials.contains("ComputeIsotropicElasticityTensor") ||
      thermal.value("temperature") != temperature || !thermal.contains("stress_free_temperature"))
    return "Check the three concrete materials and temperature reference.";
  const auto section = by_kind["Sections"].first();
  for (const auto& e : by_kind["Materials"]) {
    const bool elasticity = e.params.value("type") == "ComputeIsotropicElasticityTensor";
    if (section.params.value("block") != "concrete" ||
        (elasticity ? section.params.value("material") != e.name
                    : e.params.value("region_section") != section.name) ||
        (!e.params.value("block").toString().isEmpty() && e.params.value("block") != "concrete"))
      return "All three materials must resolve to the same concrete volume.";
  }
  if (files != 1 || stats["T_mean"].value("variable") != temperature ||
      stats["sxx_mean"].value("variable") != "stress_xx" ||
      stats["ux_right"].value("variable") != "disp_x" ||
      stats["ux_right"].value("boundary") != "right" ||
      stats["ux_right"].value("type") != "SideAverageValue" ||
      stats["T_mean"].value("type") != "ElementAverageValue" ||
      stats["sxx_mean"].value("type") != "ElementAverageValue")
    return "Check Exodus, CSV, T_mean, ux_right and sxx_mean.";
  return {};
}
}  // namespace gmp
