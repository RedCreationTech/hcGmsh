#include "ContactFaces.h"
#include "gmp/ThermalPrism.h"
#include "gmp/ModelValidator.h"
#include "StepView.h"
#include "ShellPlies.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <cmath>

#include "gmp/ProjectDocument.h"

namespace gmp {

QString field_issue_code(const QString& reason) {
  if (reason.contains("reference", Qt::CaseInsensitive) || reason.contains("Physical Group"))
    return "INVALID_REFERENCE";
  if (reason.contains("not supported")) return "UNSUPPORTED_FIELD";
  if (reason.contains("name must be unique", Qt::CaseInsensitive)) return "DUPLICATE_NAME";
  return "INVALID_FIELD";
}

QList<ProjectModelEntry> model_entries(const core::ProjectDocument& document) {
  QList<ProjectModelEntry> entries;
  for (const QVariant& value : document.to_variant_list()) {
    const QVariantMap object = value.toMap();
    const QString parent_id = object.value("parent").toString();
    if (parent_id.isEmpty()) {
      continue;
    }
    ProjectModelEntry entry;
    entry.id = object.value("id").toString();
    entry.name = object.value("name").toString();
    entry.kind = object.value("kind").toString();
    entry.status = object.value("status").toString();
    entry.params = object.value("params").toMap();
    if (parent_id != core::ObjectId::root(entry.kind).toString()) {
      entry.parent_id = parent_id;
    }
    entries.append(entry);
  }
  return entries;
}

FieldContext ModelValidator::field_context(const QList<ProjectModelEntry>& entries) const {
  FieldContext fields;
  fields.material_types = material_types;
  fields.physics_actions = physics_actions;
  fields.hc = profile == "hc_moose-opt";
  int dim = mesh.mesh_dim;
  if (dim < 0) {
    for (const auto& group : mesh.groups) dim = qMax(dim, group.dim);
  }
  fields.boundaries = mesh.group_names(qMax(0, dim - 1));
  fields.volumes = mesh.group_names(dim);
  for (const auto& entry : entries) {
    if (entry.kind == "Materials") fields.materials << entry.name;
    if (entry.kind == "Parts") fields.parts << entry.name;
    if (entry.kind == "Variables") fields.variables << entry.name;
  }
  return fields;
}

QStringList FieldContext::validate(const QString& kind,
                                            const QVariantMap& params) const {
  QStringList missing;
  auto require_key = [&missing, &params](const QString& key) {
    if (params.value(key).toString().trimmed().isEmpty()) {
      missing << key;
    }
  };
  if (kind == "Variables" && !params.value("role").toString().isEmpty() &&
      params.value("role") != "primary" && params.value("role") != "auxiliary")
    missing << "role must be primary or auxiliary";
  if (kind == "Parts" && params.value("type") == "ThermalPrism") {
    for (const auto* key : {"length", "width", "height", "mesh_size"}) {
      bool ok = false;
      const double value = params.value(key).toDouble(&ok);
      if (!ok || !std::isfinite(value) || value <= 0) missing << QString(key) + " must be > 0";
    }
  } else if (kind == "Materials") {
    require_key("type");
    const QStringList blocks =
        params.value("block")
            .toString()
            .split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    for (const auto& block : blocks) {
      if (!volumes.contains(block)) {
        missing << "block must reference an existing volume Physical Group";
        break;
      }
    }
    const QString type = params.value("type").toString();
    if (!type.isEmpty() && !material_types.isEmpty() && !material_types.contains(type))
      missing << "type is not supported by the active application";
    if (type == "GenericConstantMaterial") {
      require_key("prop_names");
      require_key("prop_values");
      const QStringList names = params.value("prop_names")
                                    .toString()
                                    .split(QRegularExpression("\\s+"),
                                           Qt::SkipEmptyParts);
      const QStringList values = params.value("prop_values")
                                     .toString()
                                     .split(QRegularExpression("\\s+"),
                                            Qt::SkipEmptyParts);
      if (!names.isEmpty() && !values.isEmpty() &&
          names.size() != values.size()) {
        missing << "prop_names/prop_values count mismatch";
      }
    } else if (type == "ParsedMaterial") {
      require_key("expression");
      require_key("property_name");
    } else if (type == "HeatConductionMaterial") {
      require_key("thermal_conductivity");
      require_key("specific_heat");
    } else if (type == "ComputeElasticityTensor") {
      require_key("C_ijkl");
    } else if (type == "ComputeIsotropicElasticityTensor") {
      require_key("youngs_modulus");
      require_key("poissons_ratio");
      const QString young_text =
          params.value("youngs_modulus").toString().trimmed();
      bool young_ok = false;
      const double young = young_text.toDouble(&young_ok);
      if (!young_text.isEmpty() && (!young_ok || !std::isfinite(young) || young <= 0.0)) {
        missing << "youngs_modulus must be > 0";
      }
      const QString poisson_text =
          params.value("poissons_ratio").toString().trimmed();
      bool poisson_ok = false;
      const double poisson = poisson_text.toDouble(&poisson_ok);
      if (!poisson_text.isEmpty() &&
          (!poisson_ok || !std::isfinite(poisson) || poisson <= -1.0 || poisson >= 0.5)) {
        missing << "poissons_ratio must be between -1 and 0.5";
      }
    } else if (type == "ComputeSmallStrain") {
      require_key("displacements");
    } else if (type == "ComputeThermalExpansionEigenstrain") {
      require_key("thermal_expansion_coeff");
      require_key("temperature");
      require_key("eigenstrain_name");
      for (const auto* key : {"thermal_expansion_coeff", "stress_free_temperature"}) {
        if (!params.contains(key)) continue;
        bool ok = false;
        const double number = params.value(key).toString().toDouble(&ok);
        if (!ok || !std::isfinite(number))
          missing << QString(key) + " must be finite";
      }
    } else if (type == "AbaqusCDP") {
      // W-03a：CDP 三件套表单合同（v01 验收基线）。youngs_modulus 在
      // params 中为 SI 求解值（Pa），表单以 MPa 显示。
      require_key("youngs_modulus");
      require_key("poissons_ratio");
      require_key("dilation_angle");
      require_key("eccentricity");
      require_key("biaxial_to_uniaxial_compression_ratio");
      require_key("tensile_meridian_ratio");
      require_key("viscosity");
      require_key("tension_recovery");
      require_key("compression_recovery");
      require_key("maximum_substeps");
      require_key("compression_hardening_file");
      require_key("compression_damage_file");
      require_key("tension_stiffening_file");
      require_key("tension_damage_file");
    }
  } else if (kind == "Variables" && (params.contains("initial_condition") || params.value("role") == "auxiliary")) {
    bool ok = false;
    const double initial = params.value("initial_condition").toString().toDouble(&ok);
    if (!ok || !std::isfinite(initial)) missing << "initial_condition must be finite";
  } else if (kind == "Sections") {
    require_key("type");
    element_thickness::Fields elementFields;
    auto fieldIssue = element_thickness::collect(params, elementFields);
    if (!fieldIssue.isEmpty()) missing << fieldIssue;
    QMap<int, double> nodeThickness;
    auto thicknessIssue = shell_plies::mergeNodal(params, nodeThickness);
    if (!thicknessIssue.isEmpty()) missing << thicknessIssue;
    if (!params.contains("plies")) {
      auto issue=shell_plies::methodError(params);
      if (!issue.isEmpty()) missing << issue;
    }
    if (params.contains("plies")) {
      double total = 0;
      auto why = shell_plies::validate(params, total);
      if (!why.isEmpty()) missing << why;
      if (params.value("type") != "ShellSection" ||
          !qFuzzyCompare(total, params.value("thickness").toDouble()))
        missing << "复合壳类型或总厚度不一致";
    } else {
      require_key("material");
    }
    for (const auto& name : shell_plies::materials(params))
      if (!name.isEmpty() && !materials.contains(name)) {
        missing << "material reference";
        break;
      }
  } else if (kind == "Steps") {
    const QString type = params.value("type").toString();
    if (type.isEmpty()) {
      require_key("type");
    } else if (type == "Transient") {
      require_key("dt");
      require_key("end_time");
      bool ok_dt = false;
      const double dt = params.value("dt").toString().toDouble(&ok_dt);
      if (!ok_dt || !std::isfinite(dt) || dt <= 0.0) {
        missing << "dt must be > 0";
      }
      bool ok_end = false;
      const double end_time =
          params.value("end_time").toString().toDouble(&ok_end);
      if (!ok_end || !std::isfinite(end_time) || end_time <= 0.0) {
        missing << "end_time must be > 0";
      }
    }
    const QString predictor = params.value("predictor_type").toString().trimmed();
    if (!predictor.isEmpty()) {
      if (type != "Transient" || predictor != "SimplePredictor") {
        missing << "SimplePredictor requires a Transient Step";
      }
      bool ok = false;
      const double scale = params.value("predictor_scale").toString().toDouble(&ok);
      if (!ok || !std::isfinite(scale)) missing << "predictor_scale must be finite";
    }
  } else if (kind == "Mesh") {
    const QString strategy = params.value("patch_update_strategy").toString().trimmed();
    if (!strategy.isEmpty() && strategy != "iteration") {
      missing << "patch_update_strategy must be iteration or unset";
    }
  } else if (kind == "Functions") {
    // W-03c：ParsedFunction 需 expression；PiecewiseLinear 需 x/y 数据对
    // 且个数一致（复载曲线）。
    const QString type = params.value("type").toString();
    if (type == "PiecewiseLinear") {
      require_key("x");
      require_key("y");
      const QStringList xs =
          params.value("x").toString().split(QRegularExpression("\\s+"),
                                             Qt::SkipEmptyParts);
      const QStringList ys =
          params.value("y").toString().split(QRegularExpression("\\s+"),
                                             Qt::SkipEmptyParts);
      if (!xs.isEmpty() && !ys.isEmpty() && xs.size() != ys.size()) {
        missing << "x/y count mismatch";
      }
    } else {
      require_key("expression");
    }
  } else if (kind == "BC") {
    const QString type = params.value("type").toString();
    require_key("variable");
    require_key("boundary");
    if (type == "FunctionDirichletBC") {
      require_key("function");
    } else {
      require_key("value");
    }
  } else if (kind == "Loads") {
    const QString type = params.value("type").toString();
    if (type != "TensorMechanics" && type != "PressureAction") {
      require_key("variable");
    }
    if (type == "Gravity") {
      bool ok;
      const double acceleration =
          params.value("value").toString().toDouble(&ok);
      if (!ok || !std::isfinite(acceleration))
        missing << "value must be a finite acceleration";
      if (!QStringList{"disp_x", "disp_y", "disp_z"}.contains(
              params.value("variable").toString()))
        missing << "variable must reference a displacement component";
    } else if (type == "BodyForce" || type == "HeatSource") {
      if (params.value("value").toString().trimmed().isEmpty() &&
          params.value("function").toString().trimmed().isEmpty()) {
        missing << "value or function";
      }
    } else if (type == "MatDiffusion") {
      require_key("diffusivity");
    } else if (type == "TensorMechanics") {
      require_key("displacements");
    } else if (type == "Pressure" || type == "PressureAction") {
      const QString variable = params.value("variable").toString().trimmed();
      if (type == "Pressure" && !variable.isEmpty() &&
          !(variables.contains(variable) || QStringList{"disp_x", "disp_y", "disp_z"}.contains(variable))) {
        missing << "variable must reference a displacement variable";
      }
      require_key("boundary");
      const QStringList boundaries =
          params.value("boundary")
              .toString()
              .split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
      for (const auto& boundary : boundaries) {
        if (!this->boundaries.contains(boundary)) {
          missing << (hc
              ? "boundary must reference an existing mesh boundary group"
              : "boundary must reference an existing 2D Physical Group");
          break;
        }
      }
      if (params.value("factor").toString().trimmed().isEmpty() &&
          params.value("function").toString().trimmed().isEmpty()) {
        missing << "factor or function";
      }
      const QString component = params.value("component").toString().trimmed();
      if (type == "Pressure" && !component.isEmpty()) {
        bool ok = false;
        const int value = component.toInt(&ok);
        if (!ok || value < 0 || value > 2) {
          missing << "component must be 0, 1, or 2";
        }
      }
    }
  } else if (kind == "Interactions") {
    const QString type = params.value("type").toString();
    require_key("type");
    if (type == "Contact") {
      require_key("model");
      require_key("formulation");
      require_key("primary");
      require_key("secondary");
      const QString primary = params.value("primary").toString().trimmed();
      const QString secondary = params.value("secondary").toString().trimmed();
      if (!primary.isEmpty() && !contact::validSide(primary, this->boundaries)) {
        missing << (hc
            ? "primary must reference an existing mesh boundary group"
            : "primary must reference an existing 2D Physical Group");
      }
      if (!secondary.isEmpty() && !contact::validSide(secondary, this->boundaries)) {
        missing << (hc
            ? "secondary must reference an existing mesh boundary group"
            : "secondary must reference an existing 2D Physical Group");
      }
      if (contact::faces(primary).intersects(contact::faces(secondary))) {
        missing << "primary and secondary must differ";
      }
      if (hc &&
          params.value("formulation").toString() == "penalty") {
        bool ok = false;
        const double penalty = params.value("penalty").toString().toDouble(&ok);
        if (!ok || !std::isfinite(penalty) || penalty <= 0.0) {
          missing << "penalty must be finite and > 0";
        }
      }
      const QString friction =
          params.value("friction_coefficient").toString().trimmed();
      if (contact::hasTable(params) ||
          params.value("formulation") == "mortar") {
        if (!hc || contact::frictionExpression(params).isEmpty())
          missing << "invalid mortar friction law or pressure table";
      } else if (params.value("model").toString() == "coulomb" &&
                 friction.isEmpty()) {
        missing << "friction_coefficient";
      } else if (!friction.isEmpty()) {
        bool ok = false;
        const double value = friction.toDouble(&ok);
        if (!ok || !std::isfinite(value) || value < 0.0) {
          missing << "friction_coefficient must be finite and >= 0";
        }
      }
    }
  } else if (kind == "Physics") {
    // W-03b：Physics action 合同（v01）。block 允许暂空（生成侧警告），
    // action/strain 必填。
    require_key("action");
    const QString action = params.value("action").toString();
    if (!action.isEmpty() && !physics_actions.isEmpty() && !physics_actions.contains(action))
      missing << "action is not supported by the active application";
    require_key("strain");
  } else if (kind == "Outputs" && params.value("role") == "scalar_postprocessor") {
    require_key("variable");
    if (params.value("type") == "SideAverageValue") require_key("boundary");
    else if (params.value("type") != "ElementAverageValue") missing << "type is not supported";
    if (params.value("execute_on") != "TIMESTEP_END") missing << "execute_on must be TIMESTEP_END";
  } else if (kind == "Outputs") {
    // W-03d：勾选历史输出套餐后面组必填；Times 勾选后间隔必填；
    // 极值套餐勾选后变量列表必填。
    const auto enabled = [&params](const QString& key) {
      return params.value(key).toString().trimmed() == "true";
    };
    if (enabled("hist_reaction_force") || enabled("hist_displacement_avg")) {
      require_key("hist_boundary");
    }
    if (enabled("times_enabled")) {
      require_key("times_interval");
    }
    if (enabled("hist_extremum")) {
      require_key("hist_extremum_variables");
    }
  } else if (kind == "VectorPostprocessors") {
    require_key("type");
    require_key("variable");
    require_key("start_point");
    require_key("end_point");
    require_key("num_points");
    require_key("sort_by");
  } else if (kind == "Assembly") {
    const bool model = params.value("type") == "ModelInstance";
    require_key(model ? "model" : "part");
    const QString part = params.value("part").toString().trimmed();
    if (!model && !part.isEmpty() && !parts.contains(part)) {
      missing << "part reference";
    }
    for (const QString& key : {"translate_x", "translate_y", "translate_z",
                               "rotate_x", "rotate_y", "rotate_z", "scale_x",
                               "scale_y", "scale_z", "order"}) {
      bool ok = false;
      const double value = params.value(key).toString().toDouble(&ok);
      if (!ok) {
        missing << key + " must be numeric";
      } else if (key.startsWith("scale_") && value <= 0.0) {
        missing << key + " must be > 0";
      }
    }
  }
  return missing;
}

QVariantList ModelValidator::validate(const QList<ProjectModelEntry>& source) const {
  QStringList step_issues;
  QMap<qsizetype, ProjectModelEntry> step_sources;
  const auto entries =
      step_view::project(source, &step_issues, &step_sources, nullptr, &mesh, verified_tie);
  const auto fields_context = field_context(entries);
  QMap<QString, QList<ProjectModelEntry>> entries_by_kind;
  for (const ProjectModelEntry& entry : entries) {
    entries_by_kind[entry.kind].append(entry);
  }
  auto child_count = [&](const QString& kind) { return entries_by_kind.value(kind).size(); };
  QVariantList issues;
  auto add_issue = [&](const QString& severity, const QString& root,
                             const QString& object, const QString& field,
                             const QString& message) {
    QString id;
    for (const auto& entry : entries_by_kind.value(root)) {
      if (entry.name == object) { id = entry.id; break; }
    }
    const QString code = severity == "warning" ? "WORKFLOW_WARNING" :
        field.isEmpty() ? "MISSING_OBJECT" :
        field == "status" ? "STALE_OBJECT" : field_issue_code(message);
    issues.append(QVariantMap{{"code", code}, {"object_id", id},
                              {"stage", root == "Mesh" ? "mesh" : "model"},
                              {"remedy", QString("Review %1/%2 %3").arg(root, object, field)},
                              {"severity", severity},
                              {"root", root},
                              {"object", object},
                              {"field", field},
                              {"message", message}});
  };
  auto require_children = [&](const QString& root,
                                              const QString& message) {
    if (child_count(root) == 0) {
      add_issue("error", root, QString(), QString(), message);
    }
  };

  if (profile.trimmed().isEmpty()) {
    add_issue("error", "Application Profile", QString(), "profile",
              "Select an application profile before generating or submitting.");
  }
  if (!mapping.is_loaded()) {
    add_issue("error", "Application Profile", QString(), "mapping_registry",
              "The application mapping registry is not loaded.");
  }

  require_children("Materials", "At least one material is required.");
  const bool hc_profile = profile ==
                          QStringLiteral("hc_moose-opt");
  if (ThermalPrism::active(entries)) {
    const auto error = ThermalPrism::check(entries);
    if (!error.isEmpty()) add_issue("error", "Parts", "bar", "thermal_prism", error);
    if (!hc_profile) add_issue("error", "Application Profile", {}, "profile", "Select hc_moose-opt.");
  }
  if (!hc_profile) {
    require_children("Sections", "Assign a material to a physical volume.");
    require_children("Physics", "Configure a supported Physics action.");
  } else if (child_count("Physics") == 0) {
    require_children("VectorPostprocessors",
                     "Configure the MC01 line sampler before submission.");
  }
  require_children("Steps", "Configure at least one analysis Step.");
  require_children("Outputs", "Configure field/history output before submission.");
  if (child_count("BC") == 0 && child_count("Loads") == 0) {
    add_issue("error", "BC", QString(), QString(),
              "Configure at least one BC or Load; no placeholder is created automatically.");
  }

  QString mesh_path;
  const QList<ProjectModelEntry> meshes = entries_by_kind.value("Mesh");
  for (int row = meshes.size() - 1; row >= 0; --row) {
      const QString candidate = meshes.at(row).params.value("path").toString();
      if (!candidate.trimmed().isEmpty()) {
        mesh_path = candidate;
        break;
      }
  }
  if (mesh_path.isEmpty()) {
    mesh_path = this->mesh_path;
  }
  if (mesh_path.trimmed().isEmpty()) {
    add_issue("error", "Mesh", QString(), "path",
              "Generate or import a mesh before submission.");
  } else if (!QFileInfo::exists(mesh_path)) {
    add_issue("error", "Mesh", QFileInfo(mesh_path).fileName(), "path",
              "The selected mesh file does not exist: " + mesh_path);
  }
  for (const auto& entry : meshes) {
    if (native && entry.status.compare("stale", Qt::CaseInsensitive) == 0 &&
        QFileInfo(entry.params.value("path").toString()).absoluteFilePath() ==
        QFileInfo(mesh_path).absoluteFilePath())
      add_issue("error", "Mesh", entry.name, "status", "Regenerate the stale mesh.");
  }
  if (hc_profile) {
    for (const auto& mesh : meshes) {
      if (QFileInfo(mesh.params.value("path").toString()).absoluteFilePath() ==
          QFileInfo(mesh_path).absoluteFilePath()) {
        for (const auto& error : fields_context.validate("Mesh", mesh.params)) {
          add_issue("error", "Mesh", mesh.name, "patch_update_strategy", error);
        }
      }
    }
  }
  if (mesh.groups.isEmpty()) {
    add_issue("error", "Mesh", QString(), "physical_groups",
              "The mesh has no persisted Physical Group manifest.");
  } else {
    for (const auto& group : mesh.groups) {
      if (!group.is_valid()) {
        add_issue("error", "Mesh", group.name, "physical_groups",
                  "Physical Group is empty or invalid.");
      }
    }
  }
  if (mesh.mesh_dim < 1 || mesh.mesh_dim > 3) {
    add_issue("error", "Mesh", QString(), "mesh_dim",
              "The persisted mesh dimension is missing or invalid.");
  }
  static const QRegularExpression sha256_re("^[0-9a-fA-F]{64}$");
  if (!sha256_re.match(mesh.mesh_sha256).hasMatch()) {
    add_issue("error", "Mesh", QString(), "mesh_sha256",
              "The persisted mesh fingerprint is missing; regenerate the mesh.");
  }
  if (!mesh_path.isEmpty() && !mesh.mesh_path.isEmpty() &&
      QFileInfo(mesh_path).canonicalFilePath() !=
          QFileInfo(mesh.mesh_path).canonicalFilePath()) {
    add_issue("error", "Mesh", QString(), "physical_groups",
              "The Physical Group manifest belongs to a different mesh file; "
              "regenerate or re-import the selected mesh.");
  }

  const QStringList roots_to_validate = {
      "Materials", "Sections", "Assembly", "Physics", "Functions", "Variables",
      "Steps",     "BC",       "Loads",    "Interactions", "VectorPostprocessors", "Outputs"};
  for (const auto& root_name : roots_to_validate) {
    QSet<QString> names;
    for (const ProjectModelEntry& entry : entries_by_kind.value(root_name)) {
      const QString name = entry.name.trimmed();
      if (name.isEmpty()) {
        add_issue("error", root_name, QString(), "name",
                  "Object name must not be empty.");
      } else if (names.contains(name)) {
        add_issue("error", root_name, name, "name",
                  "Object name must be unique within its category.");
      }
      names.insert(name);
      const QVariantMap params = entry.params;
      if (root_name == "Materials" && params.value("cae_managed").toBool() &&
          params.value("block").toString().trimmed().isEmpty())
        continue;
      {
        const QStringList fields = fields_context.validate(root_name, params);
        for (const auto& field : fields) {
          add_issue("error", root_name, name, field.section(' ', 0, 0),
                    QString("Required or invalid field: %1").arg(field));
        }
      }
      const QString status = entry.status.toLower();
      if (status.contains("stale") || status.contains("invalid") ||
          status.contains("outdated")) {
        add_issue("error", root_name, name, "status",
                  "Object is stale or invalid; refresh its upstream dependency.");
      }
    }
  }

  const int volume_dim = mesh.mesh_dim;
  const int boundary_dim = volume_dim > 0 ? volume_dim - 1 : -1;
  auto check_group = [&](const QString& root,
                                        const QString& object,
                                        const QString& field,
                                        const QString& name, int dim) {
    const QStringList names = name.split(QRegularExpression("\\s+"),
                                         Qt::SkipEmptyParts);
    for (const auto& group_name : names) {
      if (!mesh.has_group(group_name, dim)) {
        add_issue(
            "error", root, object, field,
            QString("Physical Group '%1' (dimension %2) is not present in the mesh.")
                .arg(group_name)
                .arg(dim));
      }
    }
  };

  QSet<QString> material_names;
  for (const ProjectModelEntry& entry : entries_by_kind.value("Materials")) {
    material_names.insert(entry.name);
    if (entry.params.value("cae_behavior")
            .toMap()
            .contains("keyword_conflicts"))
      add_issue("error", "Materials", entry.name, "cae_behavior",
                "存在 *Conflicts，请先在模型菜单中解决关键字冲突");
    if (!entry.params.value("cae_behavior").toMap().isEmpty() &&
        !entry.params.value("block").toString().isEmpty())
      add_issue("error", "Materials", entry.name, "type",
                "当前 MOOSE 接口不支持此材料行为，请在属性关键字中核对");
  }

  for (const ProjectModelEntry& entry : entries_by_kind.value("Sections")) {
      const QVariantMap params = entry.params;
      const QStringList groups = params.value("block").toString().split(
          QRegularExpression("\\s+"), Qt::SkipEmptyParts);
      if (groups.isEmpty() && !params.value("cae_section").toBool()) {
        add_issue("error", "Sections", entry.name, "block",
                  "Select at least one physical volume and apply it.");
      }
      for (const auto& group : groups) {
        if (params.value("cae_section").toBool() && params.value("type") != "SolidSection")
          add_issue("error", "Sections", entry.name, "type",
                    group + " · 当前 MOOSE 接口不支持此面或线截面，请在属性关键字中核对");
        else
          check_group("Sections", entry.name, "block", group, volume_dim);
      }
      for (const auto& material : shell_plies::materials(params)) {
        if (!material.isEmpty() && !material_names.contains(material)) {
          add_issue("error", "Sections", entry.name, "material",
                    QString("Referenced Material '%1' does not exist.").arg(material));
        } else if (shell_plies::before(params)) {
          for (const auto& m : entries_by_kind.value("Materials"))
            if (m.name == material && !shell_plies::linearElastic(m.params))
              add_issue("error", "Sections", entry.name, "material",
                        "分析前积分要求线弹性材料 · " + material);
        }
      }
  }
  for (const ProjectModelEntry& entry : entries_by_kind.value("Physics")) {
      const QString group = entry.params.value("block").toString();
      if (group.trimmed().isEmpty()) {
        add_issue("error", "Physics", entry.name, "block",
                  "Select a physical volume for the Physics action.");
      } else {
        check_group("Physics", entry.name, "block", group, volume_dim);
      }
  }

  QSet<QString> function_names;
  for (const ProjectModelEntry& entry : entries_by_kind.value("Functions")) {
    function_names.insert(entry.name);
  }
  QSet<QString> variable_names;
  const QStringList displacement_names = displacements.split(
      QRegularExpression("\\s+"), Qt::SkipEmptyParts);
  for (const auto& name : displacement_names) {
    variable_names.insert(name);
  }
  for (const auto& action : entries_by_kind.value("Physics"))
    for (const auto& name : action.params.value("generate_output").toString().simplified().split(' ', Qt::SkipEmptyParts))
      variable_names.insert(name);
  for (const ProjectModelEntry& entry : entries_by_kind.value("Variables")) {
    variable_names.insert(entry.name);
  }
  for (const ProjectModelEntry& entry : entries_by_kind.value("Materials")) {
    if (entry.params.value("type").toString() ==
        "ComputeThermalExpansionEigenstrain") {
      const QString temperature =
          entry.params.value("temperature").toString().trimmed();
      if (!temperature.isEmpty() && !variable_names.contains(temperature)) {
        add_issue("error", "Materials", entry.name, "temperature",
                  "Thermal expansion must reference an existing temperature variable.");
      }
    }
  }
  QSet<QString> constrained_boundary_dofs;
  for (const ProjectModelEntry& entry : entries_by_kind.value("BC")) {
      const QVariantMap params = entry.params;
      const QString bc_type = params.value("type").toString();
      const bool nodal_bc = bc_type == "DirichletBC" ||
                            bc_type == "FunctionDirichletBC";
      for (const auto& boundary : params.value("boundary").toString().split(
               QRegularExpression("\\s+"), Qt::SkipEmptyParts)) {
        const int dim = nodal_bc && mesh.has_group(boundary, 0)
                            ? 0 : boundary_dim;
        check_group("BC", entry.name, "boundary", boundary, dim);
      }
      const QString variable = params.value("variable").toString();
      if (!variable.isEmpty() && !variable_names.contains(variable)) {
        add_issue("error", "BC", entry.name, "variable",
                  QString("Referenced Variable '%1' does not exist.")
                      .arg(variable));
      }
      if (params.value("type").toString() == "FunctionDirichletBC") {
        const QString function = params.value("function").toString();
        if (!function.isEmpty() && !function_names.contains(function)) {
          add_issue("error", "BC", entry.name, "function",
                    QString("Referenced Function '%1' does not exist.").arg(function));
        }
      }
      const QStringList boundaries =
          params.value("boundary")
              .toString()
              .split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
      for (const auto& boundary : boundaries) {
        constrained_boundary_dofs.insert(
            boundary + "\n" + params.value("variable").toString());
      }
  }
  for (const ProjectModelEntry& entry : entries_by_kind.value("Loads")) {
      const QVariantMap params = entry.params;
      const QString function = params.value("function").toString();
      if (!function.isEmpty() && !function_names.contains(function)) {
        add_issue("error", "Loads", entry.name, "function",
                  QString("Referenced Function '%1' does not exist.").arg(function));
      }
      const QString boundary = params.value("boundary").toString();
      if (!boundary.isEmpty()) {
        check_group("Loads", entry.name, "boundary", boundary, boundary_dim);
      }
      const QString variable = params.value("variable").toString();
      if (!variable.isEmpty() && !variable_names.contains(variable)) {
        add_issue("error", "Loads", entry.name, "variable",
                  QString("Referenced Variable '%1' does not exist.")
                      .arg(variable));
      }
      const QString type = params.value("type").toString();
      const bool pressure = type == "Pressure" || type == "PressureAction";
      if (pressure &&
          (!supports_bcs ||
           !mapping.has_object_type("BCs", type))) {
        add_issue("error", "Loads", entry.name, "type",
                  "Pressure is not supported by the active application profile/mapping.");
      }
      if (pressure) {
        const QStringList boundaries =
            params.value("boundary")
                .toString()
                .split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        for (const auto& group : boundaries) {
          const QStringList variables = type == "PressureAction"
              ? displacement_names : QStringList{params.value("variable").toString()};
          for (const auto& variable : variables) {
            if (constrained_boundary_dofs.contains(group + "\n" + variable)) {
              add_issue(
                  "error", "Loads", entry.name, "boundary/variable",
                  "Pressure conflicts with a prescribed BC on the same boundary and variable.");
            }
          }
        }
      }
  }
  {
    QSet<QString> contact_pairs;
    for (const ProjectModelEntry& entry :
         entries_by_kind.value("Interactions")) {
      const QVariantMap params = entry.params;
      const QString type = params.value("type").toString();
      if (type != "Contact" ||
          !supports_contact ||
          !mapping.has_object_type("Contact", type)) {
        add_issue("error", "Interactions", entry.name, "type",
                  QString("Interaction type '%1' is not supported by the active application profile/mapping.")
                      .arg(type));
        continue;
      }
      const QString primary = params.value("primary").toString().trimmed();
      const QString secondary =
          params.value("secondary").toString().trimmed();
      check_group("Interactions", entry.name, "primary", primary,
                  boundary_dim);
      check_group("Interactions", entry.name, "secondary", secondary,
                  boundary_dim);
      if (contact::faces(primary).intersects(contact::faces(secondary))) {
        add_issue("error", "Interactions", entry.name, "secondary",
                  "Primary and secondary contact surfaces must differ.");
      }
      const QString pair = primary + "\n" + secondary;
      if (!primary.isEmpty() && !secondary.isEmpty() &&
          contact_pairs.contains(pair)) {
        add_issue("error", "Interactions", entry.name, "primary/secondary",
                  "The same primary/secondary contact pair is already defined.");
      }
      contact_pairs.insert(pair);
    }
  }
  for (const ProjectModelEntry& entry : entries_by_kind.value("Outputs")) {
      const QVariantMap params = entry.params;
      if (params.value("role") == "scalar_postprocessor") {
        if (!variable_names.contains(params.value("variable").toString()))
          add_issue("error", "Outputs", entry.name, "variable", "Invalid variable reference.");
        const bool side = params.value("type") == "SideAverageValue";
        const QString field = side ? "boundary" : "block";
        check_group("Outputs", entry.name, field, params.value(field).toString(),
                    side ? boundary_dim : volume_dim);
      }
      if (params.value("history_profile").toString() ==
          "cdp_uniaxial_z") {
        check_group("Outputs", entry.name, "history_profile", "top",
                    boundary_dim);
        check_group("Outputs", entry.name, "history_profile", "bottom",
                    boundary_dim);
      }
      const QString boundary = entry.params.value("hist_boundary").toString();
      if (!boundary.isEmpty()) {
        check_group("Outputs", entry.name, "hist_boundary", boundary,
                    boundary_dim);
      }
      const auto region = params.value("field_block").toString();
      if (!region.isEmpty()) check_group("Outputs", entry.name, "field_block", region, mesh.mesh_dim);
      if (params.value("hist_displacement_avg").toBool() || params.value("hist_disp_avg").toBool()) {
        const QString variable = params.value("hist_disp_variable").toString();
        if (!variable.isEmpty() && !variable_names.contains(variable)) {
          add_issue("error", "Outputs", entry.name,
                    "hist_disp_variable",
                    QString("Referenced Variable '%1' does not exist.")
                        .arg(variable));
        }
      }
  }
  if (child_count("Steps") > 1) {
    add_issue("warning", "Steps", QString(), "sequence",
              "Multiple Steps are saved, but this phase generates only the first Step.");
  }

  const auto sources = material_sources;
  const QStringList file_keys = {"compression_hardening_file",
                                 "compression_damage_file",
                                 "tension_stiffening_file",
                                 "tension_damage_file"};
  for (const ProjectModelEntry& entry : entries_by_kind.value("Materials")) {
      const QVariantMap params = entry.params;
      if (params.value("type").toString() != "AbaqusCDP") {
        continue;
      }
      for (const auto& key : file_keys) {
        const QString path = params.value(key).toString();
        if (!path.isEmpty() && !QFileInfo::exists(path) &&
            !sources.contains(QFileInfo(path).fileName())) {
          add_issue("error", "Materials", entry.name, key,
                    "Material data file does not exist: " + path);
        }
      }
  }
  if (!tie_position_error.isEmpty())
    for (const auto &e : entries_by_kind.value("Constraints"))
      if (e.params.value("type") == "Tie")
        add_issue("error", "Constraints", e.name, "tolerance", tie_position_error);
  for (qsizetype i = 0; i < step_issues.size(); ++i) {
    auto object = step_sources.value(i);
    add_issue("error", object.kind.isEmpty() ? QString("Steps") : object.kind,
              object.name, "sequence", step_issues[i]);
    if (!object.id.isEmpty()) {
      auto issue = issues.last().toMap();
      issue["object_id"] = object.id;
      issues.last() = issue;
    }
  }
  return issues;
}

}  // namespace gmp
