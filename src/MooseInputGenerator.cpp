#include "ContactFaces.h"
#include <QSet>
#include <QJsonArray>
#include <algorithm>
#include "gmp/MooseInputGenerator.h"
#include "StepView.h"
#include "TiePosition.h"

#include <QFileInfo>
#include <QRegularExpression>

namespace gmp {

namespace {

using EntryView = QList<const ProjectModelEntry*>;

EntryView entries_of(const QList<ProjectModelEntry>& entries,
                     const QString& kind) {
  EntryView out;
  for (const auto& entry : entries) {
    if (entry.kind == kind) {
      out.append(&entry);
    }
  }
  return out;
}

// W-03d：Outputs 套餐命名空间键（旧通用路径与通用子块输出时跳过）。
const QStringList kOutputsPackageKeys = {
    "field_outputs",          "history_profile",
    "hist_reaction_force",
    "hist_displacement_avg",  "hist_extremum",
    "hist_boundary",          "hist_disp_variable",
    "hist_extremum_variables", "hist_extremum_types",
    "times_enabled",          "times_name",
    "times_start",            "times_end",
    "times_interval",         "output_exodus",
    "output_csv",             "csv_execute_on",
    "file_base"};

QString build_block_from_root(const EntryView& items, const QString& block_name,
                              const QString& default_type,
                              const QStringList& skip_keys) {
  if (items.isEmpty()) {
    return QString();
  }
  QString out;
  out += QString("[%1]\n").arg(block_name);
  for (const auto* child : items) {
    const QString name = child->name;
    out += QString("  [%1]\n").arg(name);
    const QVariantMap params = child->params;
    QString type = params.value("type").toString();
    if (type.isEmpty()) {
      type = default_type;
    }
    if (!type.isEmpty()) {
      out += QString("    type = %1\n").arg(type);
    }
    for (auto it = params.begin(); it != params.end(); ++it) {
      if (it.key() == "type") {
        continue;
      }
      if (skip_keys.contains(it.key()) || it.key() == "region_section" || it.key() == "role") {
        continue;
      }
      out += QString("    %1 = %2\n")
                 .arg(it.key())
                 .arg(MooseInputGenerator::quote_moose_value_if_needed(
                     it.value().toString()));
    }
    out += "  []\n";
  }
  out += "[]\n";
  return out;
}

QString build_functions_block(const EntryView& items) {
  if (items.isEmpty()) {
    return QString();
  }
  QString out;
  out += "[Functions]\n";
  for (const auto* child : items) {
    const QString name = child->name;
    out += QString("  [%1]\n").arg(name);
    const QVariantMap params = child->params;
    QString type = params.value("type").toString();
    if (type.isEmpty()) {
      type = "ParsedFunction";
    }
    out += QString("    type = %1\n").arg(type);
    const bool piecewise = (type == "PiecewiseLinear");
    for (auto it = params.begin(); it != params.end(); ++it) {
      if (it.key() == "type") {
        continue;
      }
      // 函数类型切换后项目数据中可能保留另一类型的字段。表单虽会隐藏
      // 不适用字段，生成器仍需按当前 type 过滤，避免 PiecewiseLinear
      // 输出无效 expression，或 ParsedFunction 输出无效 x/y。
      if ((piecewise && it.key() == "expression") ||
          (!piecewise && (it.key() == "x" || it.key() == "y"))) {
        continue;
      }
      QString value = it.value().toString();
      if (piecewise && (it.key() == "x" || it.key() == "y")) {
        // v01 复载曲线写法：x/y 数据对始终单引号包裹。
        const QString trimmed = value.trimmed();
        if (!trimmed.startsWith('\'') && !trimmed.startsWith('"')) {
          value = "'" + trimmed + "'";
        }
      }
      out += QString("    %1 = %2\n").arg(it.key()).arg(value);
    }
    out += "  []\n";
  }
  out += "[]\n";
  return out;
}

QString build_variables_block(const EntryView& items, const QString& root = "Variables") {
  if (items.isEmpty()) {
    return QString();
  }
  QString out;
  out += "[" + root + "]\n";
  for (const auto* child : items) {
    const QString name = child->name;
    out += QString("  [%1]\n").arg(name);
    const QVariantMap params = child->params;
    const QString order = params.value("order", "FIRST").toString();
    const QString family = params.value("family", "LAGRANGE").toString();
    out += QString("    order = %1\n").arg(order);
    out += QString("    family = %1\n").arg(family);
    for (auto it = params.begin(); it != params.end(); ++it) {
      if (it.key() == "role" || it.key() == "order" || it.key() == "family" ||
          it.key() == "type") {
        continue;
      }
      out += QString("    %1 = %2\n")
                 .arg(it.key())
                 .arg(it.value().toString());
    }
    out += "  []\n";
  }
  out += "[]\n";
  return out;
}

QString build_mesh_block(const MooseInputGenerator::Input& input) {
  // Match the active mesh by path: projects can retain older mesh entries.
  for (const auto* mesh : entries_of(input.entries, "Mesh")) {
    if (QFileInfo(mesh->params.value("path").toString()).absoluteFilePath() !=
        QFileInfo(input.mesh_path).absoluteFilePath()) {
      continue;
    }
    const QString strategy =
        mesh->params.value("patch_update_strategy").toString().trimmed();
    if (strategy.isEmpty() || input.mesh_path.isEmpty()) return QString();
    return QString("[Mesh]\n  patch_update_strategy = %1\n  [file]\n"
                   "    type = FileMeshGenerator\n    file = %2\n  []\n[]\n")
        .arg(strategy, MooseInputGenerator::quote_moose_value_if_needed(input.mesh_path));
  }
  return QString();
}

QString build_bcs_block(const EntryView& items,
                        const EntryView& load_items, bool partitioned = false) {
  bool has_pressure = false;
  for (const auto* child : load_items) {
    has_pressure = has_pressure ||
                   child->params.value("type").toString() == "Pressure" ||
                   child->params.value("type").toString() == "PressureAction";
  }
  if (items.isEmpty() && !has_pressure) {
    return QString();
  }
  QString out;
  out += "[BCs]\n";
  auto append_bc = [&out](const ProjectModelEntry* child, bool pressure) {
    const QString name = child->name;
    out += QString("  [%1]\n").arg(name);
    const QVariantMap params = child->params;
    QString type = params.value("type").toString();
    if (type.isEmpty()) {
      type = pressure ? "Pressure" : "DirichletBC";
    }
    out += QString("    type = %1\n").arg(type);
    for (auto it = params.begin(); it != params.end(); ++it) {
      if (it.key() == "type") {
        continue;
      }
      // W-03c：type 切换后 params 中可能滞留互斥旧键，按类型过滤。
      if (type == "FunctionDirichletBC" && it.key() == "value") {
        continue;
      }
      if (type == "DirichletBC" && it.key() == "function") {
        continue;
      }
      if (type == "Pressure" &&
          !QStringList{"variable", "boundary", "factor", "function",
                       "component", "use_displaced_mesh"}
               .contains(it.key())) {
        continue;
      }
      if (type == "Pressure" && it.value().toString().trimmed().isEmpty()) {
        continue;
      }
      out += QString("    %1 = %2\n")
                 .arg(it.key())
                 .arg(MooseInputGenerator::quote_moose_value_if_needed(
                     it.value().toString()));
    }
    out += "  []\n";
  };
  for (const auto* child : items) {
    append_bc(child, false);
  }
  for (const auto* child : load_items) {
    if (child->params.value("type").toString() == "Pressure") {
      append_bc(child, true);
    }
  }
  // Official Pressure action creates a BC for every displacement component,
  // including follower-pressure coupling on the deformed surface.
  bool opened_pressure_action = false;
  for (const auto* child : load_items) {
    if (child->params.value("type").toString() != "PressureAction") continue;
    if (!opened_pressure_action) {
      out += "  [Pressure]\n";
      opened_pressure_action = true;
    }
    out += QString("    [%1]\n").arg(child->name);
    for (const auto& key : {"boundary", "function", "factor", "use_displaced_mesh", "displacements"}) {
      if (!partitioned && QLatin1String(key) == "displacements") continue;
      const QString value = child->params.value(key).toString().trimmed();
      if (!value.isEmpty()) {
        out += QString("      %1 = %2\n").arg(
            QLatin1String(key), MooseInputGenerator::quote_moose_value_if_needed(value));
      }
    }
    out += "    []\n";
  }
  if (opened_pressure_action) out += "  []\n";
  out += "[]\n";
  return out;
}

bool is_point_source(const QVariantMap &p) {
  return p.value("type") == "ConstantPointSource" ||
         p.value("type") == "FunctionDiracSource";
}

QString build_loads_block(const EntryView& items) {
  QString blocks;
  for (bool point : {false, true}) {
    QString out;
    for (const auto *child : items) {
      if (is_point_source(child->params) != point)
        continue;
      if (child->params.value("type").toString() == "Pressure" ||
          child->params.value("type").toString() == "PressureAction") {
        continue;
      }
      if (out.isEmpty()) {
        out = point ? "[DiracKernels]\n" : "[Kernels]\n";
      }
      const QVariantMap params = child->params;
      out += QString("  [%1]\n").arg(child->name);
      out += QString("    type = %1\n")
                 .arg(params.value("type", "BodyForce").toString());
      for (auto it = params.begin(); it != params.end(); ++it) {
        if (it.key() == "type" || it.key() == "section" ||
            it.value().toString().trimmed().isEmpty()) {
          continue;
        }
        out +=
            QString("    %1 = %2\n")
                .arg(it.key(), MooseInputGenerator::quote_moose_value_if_needed(
                                   it.value().toString()));
      }
      out += "  []\n";
    }
    if (!out.isEmpty()) {
      out += "[]\n";
    }
    blocks += out;
  }
  return blocks;
}

// Build an additional sideset per distinct union, without renaming the
// physical groups used by loads or output requests. Only rewrite the
// solver's copy of the entries. UI and MCP retain the source names.
QString projectContactSurfaces(const MooseInputGenerator::Input &input,
                               QList<ProjectModelEntry> &pairs,
                               bool pressureHistory,
                               MooseInputGenerator::Output &out) {
  QString previous = "file";
  QMap<QString, QString> unions;
  const auto &mesh = input.mesh_snapshot;
  const auto names = mesh.group_names(mesh.mesh_dim - 1);
  QSet<QString> primary, secondary;
  for (auto &pair : pairs) {
    auto &p = pair.params;
    if (p.value("type") != "Contact")
      continue;
    const auto a = contact::faces(p.value("primary").toString());
    const auto b = contact::faces(p.value("secondary").toString());
    if (a.intersects(b) || a.intersects(secondary) || b.intersects(primary) ||
        b.intersects(secondary))
      out.errors << pair.name + " · 接触的从面须独立且不能兼作主面";
    primary.unite(a);
    secondary.unite(b);
    for (auto role : {"primary", "secondary"}) {
      const auto side = p.value(role).toString();
      auto parts = contact::members(side);
      if (parts.size() < 2)
        continue;
      if (input.mesh_path.isEmpty() || !input.mixed_order.blocks.isEmpty() ||
          !input.mixed_order.tie.isEmpty() || !contact::validSide(side, names) ||
          side.contains(QRegularExpression(R"(['"\[\]#\$\r\n])")) ||
          parts.removeDuplicates()) {
        out.errors << pair.name + " · 合并面需要有效的独立网格边界和单一阶次";
        continue;
      }
      parts.sort();
      const auto set = parts.join(' ');
      if (!unions.contains(set)) {
        int index = unions.size() + 1;
        QString group;
        do {
          group = QString("gmp_mortar_%1_union").arg(index++);
        } while (names.contains(group) || unions.values().contains(group));
        // ParsedGenerateSideset cannot form a distributed union. When the
        // step law already needs GmpContact, copy sides by membership instead.
        if (pressureHistory)
          out.mortar_contact +=
              QString("[Mesh/%1]\n  type = GmpContactUnion\n  input = %2\n"
                      "  included_boundaries = '%3'\n  new_sideset_name = %1\n[]\n")
                  .arg(group, previous, set);
        else
          out.mortar_contact +=
            QString("[Mesh/%1]\n  type = ParsedGenerateSideset\n  input = %2\n"
                    "  combinatorial_geometry = '1'\n  included_boundaries = '%3'\n"
                    "  new_sideset_name = %1\n  replace = false\n[]\n")
                .arg(group, previous, set);
        unions.insert(set, group);
        previous = group;
      }
      p[role] = unions.value(set);
    }
  }
  return previous;
}

// The Contact action only supports a constant coefficient. Explicit LM
// objects evaluate the friction function at the current contact pressure.
void buildMortarContact(const MooseInputGenerator::Input &input,
                        const EntryView &items, QString previous,
                        const step_view::FrictionSchedules &friction,
                        MooseInputGenerator::Output &out) {
  QMap<double, QString> boundaries;
  int serial = 0;
  QMap<QString, QString> mainBlocks;
  QSet<QString> secondarySides;
  for (const auto *pair : items) {
    const auto &p = pair->params;
    if (p.value("formulation") != "mortar")
      continue;
    if (!serial &&
        (input.application_profile_id != "hc_moose-opt" ||
         input.mesh_snapshot.mesh_dim != 3 || input.mesh_path.isEmpty() ||
         input.displacements.simplified() != "disp_x disp_y disp_z" ||
         !out.interactions.isEmpty() || !input.mixed_order.blocks.isEmpty() ||
         !input.mixed_order.tie.isEmpty())) {
      out.errors << "拉格朗日摩擦需要 HC "
                    "三维实体和三向位移，不能混用其他接触、绑定或混阶。";
      return;
    }
    auto mu = contact::frictionExpression(p);
    if (mu.isEmpty()) {
      out.errors << pair->name + " · 摩擦系数或压力表无效";
      return;
    }
    const QString prefix = QString("gmp_mortar_%1_").arg(++serial);
    for (const auto &name : {"primary", "secondary"}) {
      const auto side = p.value(name).toString().trimmed();
      const bool main = QString(name) == "primary";
      if (side.isEmpty() || side.contains(QRegularExpression(R"([\s'\[\]#])"))) {
        out.errors << pair->name + " · 请选择单个有效的主面和从面";
        return;
      }
      // A main surface owns one lower-dimensional block. Multipliers and
      // weighted velocities are defined independently on each secondary.
      if (secondarySides.contains(side) || (!main && mainBlocks.contains(side))) {
        out.errors << pair->name + " · 拉格朗日接触的从面须独立且不能兼作主面 · " + side;
        return;
      }
      if (main && mainBlocks.contains(side))
        continue;
      const QString block = prefix + (main ? "main" : "secondary");
      if (main)
        mainBlocks.insert(side, block);
      else
        secondarySides.insert(side);
      out.mortar_contact +=
          QString("[Mesh/%1]\n  type = LowerDBlockFromSidesetGenerator\n"
                  "  input = %2\n  sidesets = %3\n  new_block_name = %1\n[]\n")
              .arg(block, previous, side);
      previous = block;
    }
    QString symbols;
    const auto schedule = friction.value(pair->id);
    const auto &laws = schedule.laws;
    const bool history = !schedule.previousPressureLaws.empty();
    QString constraint = "ComputeFrictionalForceLMMechanicalContact";
    if (history) {
      if (!out.mortar_contact.startsWith(MooseInputGenerator::pressureHistoryProblem))
        out.mortar_contact.prepend(MooseInputGenerator::pressureHistoryProblem);
      QStringList times;
      for (double start : schedule.previousPressureLaws.keys())
        times << QString::number(start, 'g', 17);
      constraint = "GmpStepContact\n  pressure_snapshots = '" + times.join(' ') + "'";
      out.generation_report += pair->name + " · 保存步末节点压力，求解端需加载 GmpContact 扩展\n";
    }
    if (!laws.empty()) {
      const auto clock = prefix + "clock";
      const auto now = prefix + "now";
      const bool ramp = !schedule.rampEnds.empty();
      for (const auto &entry : input.entries)
        if (entry.name == clock || (ramp && entry.name == now)) {
          out.errors << pair->name + " · 分析时间名称已使用 " + entry.name;
          return;
        }
      // The contact kernel passes pressure in x and zero in t. Keep the
      // last converged time through retries and switch after the boundary.
      out.mortar_contact +=
          QString("[Postprocessors/%1]\n  type = TimePostprocessor\n"
                  "  execute_on = 'INITIAL TIMESTEP_END'\n  outputs = none\n[]\n").arg(clock);
      if (ramp) {
        // TIMESTEP_BEGIN supplies the time of this attempted increment.
        // Never extrapolate it from a nominal dt (adaptive cuts and retries).
        out.mortar_contact +=
            QString("[Postprocessors/%1]\n  type = TimePostprocessor\n"
                    "  execute_on = 'INITIAL TIMESTEP_BEGIN'\n  outputs = none\n[]\n").arg(now);
        symbols = QString("  symbol_names = 'clock now'\n  symbol_values = '%1 %2'\n")
                      .arg(clock, now);
      } else {
        symbols = QString("  symbol_names = 'clock'\n  symbol_values = '%1'\n").arg(clock);
      }
      for (auto it = laws.cbegin(); it != laws.cend(); ++it) {
        if (it.key() == 0.)
          continue;
        const auto boundary = QString::number(it.key(), 'g', 17);
        boundaries.insert(it.key(), boundary);
        auto target = it.value();
        if (schedule.rampEnds.contains(it.key())) {
          const double end = schedule.rampEnds.value(it.key());
          const auto stop = QString::number(end, 'g', 17);
          boundaries.insert(end, stop);
          auto previousLaw = it;
          const auto start = schedule.previousPressureLaws.value(it.key(), (--previousLaw).value());
          target = QString("(%1)+((%2)-(%1))*min(1,max(0,(now-%3)/%4))")
                       .arg(start, target, boundary, QString::number(end - it.key(), 'g', 17));
          out.generation_report += pair->name + " · 摩擦线性变化 " + boundary + " → " + stop + "\n";
        }
        mu = QString("if(clock>=%1,%2,%3)").arg(boundary, target, mu);
      }
    }
    out.mortar_contact += QString("[Functions/%1mu]\n  type = %4\n"
                                  "%2  expression = '%3'\n[]\n")
                              .arg(prefix, symbols, mu, history ? "GmpStepFriction" : "ParsedFunction");
    const QString common =
        QString("  primary_boundary = %1\n  secondary_boundary = %2\n"
                "  primary_subdomain = %4\n  secondary_subdomain = "
                "%3secondary\n")
            .arg(p.value("primary").toString().trimmed(),
                 p.value("secondary").toString().trimmed(), prefix,
                 mainBlocks.value(p.value("primary").toString().trimmed()));
    const QString disp =
        "  disp_x = disp_x\n  disp_y = disp_y\n  disp_z = disp_z\n";
    const QString components[] = {"n", "t1", "t2"};
    for (const auto &part : components)
      out.mortar_contact += QString("[Variables/%1%2]\n  block = %1secondary\n "
                                    " use_dual = true\n[]\n")
                                .arg(prefix, part);
    out.mortar_contact +=
        QString(
            "[UserObjects/%1vel]\n  type = LMWeightedVelocitiesUserObject\n"
            "%2  lm_variable_normal = %1n\n  lm_variable_tangential_one = "
            "%1t1\n"
            "  lm_variable_tangential_two = %1t2\n  secondary_variable = "
            "disp_x\n%3[]\n"
            "[Constraints/%1law]\n  type = "
            "%4\n"
            "%2  variable = %1n\n%3  use_displaced_mesh = true\n  "
            "function_friction = %1mu\n"
            "  c = 1e6\n  c_t = 1e6\n  friction_lm = %1t1\n  friction_lm_dir = "
            "%1t2\n"
            "  weighted_gap_uo = %1vel\n  weighted_velocities_uo = %1vel\n[]\n")
            .arg(prefix, common, disp, constraint);
    for (const auto &part : components) {
      const bool normal = part == "n";
      for (QString axis : {"x", "y", "z"})
        out.mortar_contact +=
            QString(
                "[Constraints/%1%2%3]\n  type = %4MortarMechanicalContact\n"
                "%5  variable = %1%2\n  secondary_variable = disp_%3\n  "
                "component = %3\n"
                "  use_displaced_mesh = true\n  compute_lm_residuals = false\n"
                "  weighted_%6_uo = %1vel\n%7[]\n")
                .arg(prefix, part, axis, normal ? "Normal" : "Tangential",
                     common, normal ? "gap" : "velocities",
                     part == "t2" ? "  direction = direction_2\n" : "");
    }
    out.generation_report += pair->name + " · 接触压力 " + prefix +
                             "n · 切向乘子 " + prefix + "t1 / " + prefix +
                             "t2\n";
  }
  if (!boundaries.empty()) {
    if (!out.outputs.startsWith("[Outputs]\n") || out.outputs.contains("sync_times")) {
      out.errors << "按步切换摩擦需要启用输出，且不能同时指定其他同步时刻";
      return;
    }
    const auto times = boundaries.values().join(' ');
    out.outputs.insert(QStringLiteral("[Outputs]\n").size(), "  sync_times = '" + times + "'\n");
    out.generation_report += "接触摩擦 · 换步和斜坡同步时刻 · " + times + "\n";
  }
  if (serial && !out.executioner.contains("[Preconditioning/"))
    out.executioner +=
        "\n[Preconditioning/smp]\n  type = SMP\n  full = true\n[]\n";
}

QString build_interactions_block(const EntryView& items) {
  if (items.isEmpty()) {
    return QString();
  }
  QString out;
  const QStringList ordered_keys = {
      "primary",          "secondary",        "model",
      "formulation",      "friction_coefficient",
      "normal_smoothing_distance", "tangential_tolerance",
      "penalty",          "normalize_penalty"};
  for (const auto* child : items) {
    const QVariantMap params = child->params;
    if (params.value("type").toString() != "Contact" ||
        params.value("formulation") == "mortar") {
      continue;
    }
    if (out.isEmpty()) {
      out = "[Contact]\n";
    }
    out += QString("  [%1]\n").arg(child->name);
    for (const auto& key : ordered_keys) {
      const QString value = params.value(key).toString().trimmed();
      if (value.isEmpty() ||
          (key == "friction_coefficient" &&
           params.value("model").toString() != "coulomb")) {
        continue;
      }
      out += QString("    %1 = %2\n")
                 .arg(key,
                      MooseInputGenerator::quote_moose_value_if_needed(value));
    }
    out += "  []\n";
  }
  if (!out.isEmpty()) {
    out += "[]\n";
  }
  return out;
}

// W-01b：Section 指派语义。在 Sections 条目中查找 material==material_name
// 的子项，取其 block 列表（空格分隔）的第一个体组名；多组指派时经
// warnings 提示（由调用方决定呈现）。无指派返回空串。
QString resolve_assigned_block_in(const EntryView& section_items,
                                  const QString& material_name,
                                  QStringList* warnings) {
  const QString target = material_name.trimmed();
  if (target.isEmpty()) {
    return QString();
  }
  QStringList assigned;
  for (const auto* child : section_items) {
    const QVariantMap params = child->params;
    if (params.value("material").toString().trimmed() != target) {
      continue;
    }
    const QStringList groups =
        params.value("block")
            .toString()
            .split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    for (const auto& group : groups) {
      if (!assigned.contains(group)) {
        assigned << group;
      }
    }
  }
  if (assigned.size() > 1 && warnings) {
    warnings->append(
        QString("Warning: material '%1' is assigned to multiple physical "
                "volumes (%2); using '%3'.")
            .arg(target, assigned.join(", "), assigned.first()));
  }
  return assigned.isEmpty() ? QString() : assigned.first();
}

QString build_materials_block(const EntryView& items,
                              const EntryView& section_items,
                              QStringList* warnings) {
  if (items.isEmpty()) {
    return QString();
  }
  bool has_cdp = false;
  for (const auto* child : items) {
    if (child->params.value("type").toString() == "AbaqusCDP") {
      has_cdp = true;
      break;
    }
  }
  if (!has_cdp) {
    return build_block_from_root(items, "Materials", "GenericConstantMaterial",
                                 {});
  }

  // W-03a：type=AbaqusCDP 子项生成 v01 式三对象；其余子项保持通用生成。
  const QStringList cdp_scalars = {"maximum_substeps",
                                   "maximum_strain_increment",
                                   "enable_performance_diagnostics",
                                   "youngs_modulus",
                                   "poissons_ratio",
                                   "dilation_angle",
                                   "eccentricity",
                                   "biaxial_to_uniaxial_compression_ratio",
                                   "tensile_meridian_ratio",
                                   "viscosity",
                                   "tension_recovery",
                                   "compression_recovery"};
  const QStringList cdp_files = {"compression_hardening_file",
                                 "compression_damage_file",
                                 "tension_stiffening_file",
                                 "tension_damage_file"};
  const QStringList skip_keys = {
      "type", "block", "section", "status", "state", "unit_factor_stress",
      // 从其他材料类型切换到 CDP 的旧项目可能仍保存这些字段；它们都不
      // 属于 AbaqusCDPStressUpdate，生成时必须过滤。
      "prop_names", "prop_values", "expression", "property_name",
      "coupled_variables", "fill_method", "C_ijkl",
      "thermal_expansion_coeff", "temperature", "stress_free_temperature",
      "eigenstrain_name", "displacements"};
  QString out;
  out += "[Materials]\n";
  for (const auto* child : items) {
    const QString name = child->name;
    const QVariantMap params = child->params;
    const QString type = params.value("type").toString();
    if (type != "AbaqusCDP") {
      out += QString("  [%1]\n").arg(name);
      out += QString("    type = %1\n")
                 .arg(type.isEmpty() ? QString("GenericConstantMaterial")
                                     : type);
      for (auto it = params.begin(); it != params.end(); ++it) {
        if (it.key() == "type") {
          continue;
        }
        const auto value = it.value().toString();
        out += QString("    %1 = %2\n")
                   .arg(it.key(),
                        it.key() == "block"
                            ? MooseInputGenerator::quote_moose_value_if_needed(
                                  value)
                            : value);
      }
      out += "  []\n";
      continue;
    }

    // block 取子项的 block/section 指派参数；均无则查 Sections 根的
    // 材料↔体组指派（W-01b Section 指派语义）；再无则留空字符串并警告。
    QString block = params.value("block").toString().trimmed();
    if (block.isEmpty()) {
      block = params.value("section").toString().trimmed();
    }
    if (block.isEmpty()) {
      block = resolve_assigned_block_in(section_items, name, warnings);
    }
    if (block.isEmpty() && warnings) {
      warnings->append(
          QString("Warning: CDP material '%1' has no block/section "
                  "assignment; emitting an empty block parameter (assign a "
                  "section/physical volume before running).")
              .arg(name));
    }
    const QString stress_update = name + "_cdp_stress_update";
    out += QString("  [%1_elasticity]\n").arg(name);
    out += "    type = ComputeIsotropicElasticityTensor\n";
    out += QString("    block = '%1'\n").arg(block);
    out += QString("    youngs_modulus = %1\n")
               .arg(params.value("youngs_modulus").toString());
    out += QString("    poissons_ratio = %1\n")
               .arg(params.value("poissons_ratio").toString());
    out += "  []\n";
    out += QString("  [%1_stress]\n").arg(name);
    out += "    type = ComputeMultipleInelasticStress\n";
    out += QString("    block = '%1'\n").arg(block);
    out += QString("    inelastic_models = %1\n").arg(stress_update);
    out += "    perform_finite_strain_rotations = false\n";
    out += "  []\n";
    out += QString("  [%1]\n").arg(stress_update);
    out += "    type = AbaqusCDPStressUpdate\n";
    out += QString("    block = '%1'\n").arg(block);
    for (const auto& key : cdp_scalars) {
      const QString value = params.value(key).toString();
      if (!value.isEmpty()) {
        out += QString("    %1 = %2\n").arg(key).arg(value);
      }
    }
    for (const auto& key : cdp_files) {
      const QString value = params.value(key).toString().trimmed();
      if (!value.isEmpty()) {
        // CSV 以 basename 相对引用；绝对来源经 file_sources 通道打包。
        out += QString("    %1 = %2\n")
                   .arg(key)
                   .arg(QFileInfo(value).fileName());
      }
    }
    // 透传其余非空自定义键（高级参数），跳过表单/元数据键。
    const QStringList consumed = cdp_scalars + cdp_files + skip_keys;
    for (auto it = params.begin(); it != params.end(); ++it) {
      if (consumed.contains(it.key())) {
        continue;
      }
      const QString value = it.value().toString();
      if (value.isEmpty()) {
        continue;
      }
      out += QString("    %1 = %2\n").arg(it.key()).arg(value);
    }
    out += "  []\n";
  }
  out += "[]\n";
  return out;
}

QString build_executioner_block(const EntryView& items, bool chinese_ui,
                                QStringList* warnings,
                                QString* status_warning) {
  if (items.isEmpty()) {
    return QString();
  }
  const auto* step = items.first();
  const QVariantMap params = step->params;
  QString type = params.value("type").toString();
  if (type.isEmpty()) {
    type = "Transient";
  }

  // W-03e：v01 口径键分组。timestepper_*/preconditioning_* 为表单命名
  // 空间键，分别落入 [TimeStepper] 子块与 [Preconditioning/smp] 块。
  const QStringList timestepper_keys = {"timestepper_type", "optimal_iterations",
                                        "iteration_window", "growth_factor",
                                        "cutback_factor"};
  const QStringList preconditioning_keys = {"preconditioning_type",
                                            "preconditioning_full"};
  // Executioner 级有序输出（v01 验收基线顺序）。
  const QStringList ordered_keys = {"start_time",      "end_time",
                                    "solve_type",      "line_search",
                                    "automatic_scaling",
                                    "nl_rel_tol",      "nl_abs_tol",
                                    "nl_max_its",      "num_steps",
                                    "dtmin",           "dtmax",
                                    "petsc_options_iname",
                                    "petsc_options_value"};
  const bool has_timestepper = type != "Steady" &&
      !params.value("timestepper_type").toString().trimmed().isEmpty();

  QStringList consumed = QStringList{"type", "status", "state"} +
                         timestepper_keys + preconditioning_keys + ordered_keys;
  if (type == "Steady") consumed << "dt";
  consumed << "scheme";
  consumed << "predictor_type" << "predictor_scale";
  if (has_timestepper) {
    // dt 在 v01 中位于 [TimeStepper] 子块；无 timestepper_type 时（demo
    // 旧数据）dt 保持 Executioner 级平铺。
    consumed << "dt";
  }

  QString out;
  out += "[Executioner]\n";
  out += QString("  type = %1\n").arg(type);
  if (type.compare("Transient", Qt::CaseInsensitive) == 0) {
    QString scheme = params.value("scheme").toString().trimmed();
    if (scheme.isEmpty()) {
      scheme = "implicit-euler";
    }
    out += QString("  scheme = %1\n").arg(scheme);
  }
  for (const auto& key : ordered_keys) {
    if (type == "Steady" && QStringList{"start_time","end_time","num_steps","dtmin","dtmax"}.contains(key))
      continue;
    const QString value = params.value(key).toString().trimmed();
    if (!value.isEmpty()) {
      out += QString("  %1 = %2\n").arg(key).arg(
          MooseInputGenerator::quote_moose_value_if_needed(value));
    }
  }
  // 透传其余键（demo 旧键 dt/scheme/l_max_its/l_tol 等），保持旧通用行为。
  for (auto it = params.begin(); it != params.end(); ++it) {
    if (consumed.contains(it.key())) {
      continue;
    }
    out += QString("  %1 = %2\n")
               .arg(it.key())
               .arg(MooseInputGenerator::quote_moose_value_if_needed(
                   it.value().toString()));
  }
  if (has_timestepper) {
    out += "  [TimeStepper]\n";
    out += QString("    type = %1\n")
               .arg(params.value("timestepper_type").toString().trimmed());
    const QStringList ts_keys = {"dt", "optimal_iterations", "iteration_window",
                                 "growth_factor", "cutback_factor"};
    for (const auto& key : ts_keys) {
      const QString value = params.value(key).toString().trimmed();
      if (!value.isEmpty()) {
        out += QString("    %1 = %2\n").arg(key).arg(value);
      }
    }
    out += "  []\n";
  }
  const QString predictor = params.value("predictor_type").toString().trimmed();
  if (type == "Transient" && !predictor.isEmpty()) {
    out += "  [Predictor]\n";
    out += QString("    type = %1\n").arg(predictor);
    const QString scale = params.value("predictor_scale").toString().trimmed();
    if (!scale.isEmpty()) out += QString("    scale = %1\n").arg(scale);
    out += "  []\n";
  }
  out += "[]\n";
  const QString preconditioning_type =
      params.value("preconditioning_type").toString().trimmed();
  if (!preconditioning_type.isEmpty()) {
    // v01 口径：[Preconditioning/smp] 独立块（type=SMP full=true）。
    out += "\n[Preconditioning/smp]\n";
    out += QString("  type = %1\n").arg(preconditioning_type);
    const QString full =
        params.value("preconditioning_full").toString().trimmed();
    if (!full.isEmpty()) {
      out += QString("  full = %1\n").arg(full);
    }
    out += "[]\n";
  }
  if (items.size() > 1) {
    // v01 口径：多 Step 不支持串联执行，明示而非静默取第一个。
    const QString warning =
        chinese_ui ? QString::fromUtf8(
                         "警告：检测到多个 Step；不支持串联执行，仅取第一个 "
                         "Step 生成 [Executioner]。")
                   : QString("Warning: multiple Steps found; chained execution "
                             "is not supported, only the first Step is used for "
                             "[Executioner].");
    if (warnings) {
      warnings->append(warning);
    }
    if (status_warning) {
      *status_warning = warning;
    }
  }
  return out;
}

QString build_physics_action_block(const ProjectModelEntry* child,
                                   QString* header, QStringList* warnings) {
  if (!child) {
    return QString();
  }
  const QVariantMap params = child->params;
  QString action = params.value("action").toString().trimmed();
  if (action.isEmpty()) {
    action = "QuasiStatic";
  }
  const QString name = child->name;
  const QString block_header =
      QString("Physics/SolidMechanics/%1/%2").arg(action, name);
  if (header) {
    *header = block_header;
  }
  const QString block = params.value("block").toString().trimmed();
  if (block.isEmpty() && warnings) {
    warnings->append(
        QString("Warning: Physics action '%1' has no block assignment; "
                "emitting an empty block parameter (assign a section/"
                "physical volume before running).")
            .arg(name));
  }
  const bool save_in_resid =
      params.value("save_in_resid").toString().trimmed() == "true";
  QString out;
  out += QString("[%1]\n").arg(block_header);
  // v01 验收基线顺序：volumetric_locking_correction / add_variables /
  // incremental / block / strain / generate_output / save_in。
  for (const auto& key : {"volumetric_locking_correction", "add_variables",
                          "incremental"}) {
    const QString value = params.value(key).toString().trimmed();
    if (!value.isEmpty()) {
      out += QString("  %1 = %2\n").arg(QString::fromLatin1(key), value);
    }
  }
  out += QString("  block = %1\n").arg(
      MooseInputGenerator::quote_moose_value_if_needed(block));
  const QString strain = params.value("strain").toString().trimmed();
  if (!strain.isEmpty()) {
    out += QString("  strain = %1\n").arg(strain);
  }
  const QString generate_output =
      params.value("generate_output").toString().trimmed();
  if (!generate_output.isEmpty()) {
    // v01 多行折行风格简化为单行（语义等价）。
    out += QString("  generate_output = '%1'\n").arg(generate_output);
  }
  if (save_in_resid) {
    out += "  save_in = 'resid_x resid_y resid_z'\n";
  }
  // 透传其余非空自定义键（高级参数），跳过表单/元数据键。
  const QStringList consumed = {"action",
                                "block",
                                "volumetric_locking_correction",
                                "add_variables",
                                "incremental",
                                "strain",
                                "generate_output",
                                "save_in_resid",
                                "status",
                                "state"};
  for (auto it = params.begin(); it != params.end(); ++it) {
    if (consumed.contains(it.key())) {
      continue;
    }
    const QString value = it.value().toString().trimmed();
    if (value.isEmpty()) {
      continue;
    }
    out += QString("  %1 = %2\n").arg(
        it.key(), MooseInputGenerator::quote_moose_value_if_needed(value));
  }
  out += "[]\n";
  return out;
}

bool physics_save_in_resid(const EntryView& physics_items) {
  for (const auto* child : physics_items) {
    if (child->params.value("save_in_resid").toString().trimmed() == "true") {
      return true;
    }
  }
  return false;
}

QString physics_block_group(const EntryView& physics_items,
                            const EntryView& material_items,
                            const EntryView& section_items,
                            QStringList* warnings) {
  // AuxKernels 的 block：优先取第一个 Physics 子项的 block 参数；
  // 无 Physics 子项时回退到第一个 CDP 材料的 Section 指派体组。
  for (const auto* child : physics_items) {
    const QString block =
        child->params.value("block").toString().trimmed();
    if (!block.isEmpty()) {
      return block.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts)
          .value(0);
    }
  }
  for (const auto* child : material_items) {
    if (child->params.value("type").toString() == "AbaqusCDP") {
      const QString block =
          resolve_assigned_block_in(section_items, child->name, warnings);
      if (!block.isEmpty()) {
        return block;
      }
    }
  }
  return QString();
}

QVariantMap outputs_package_config(const EntryView& output_items) {
  // W-03d：合并 Outputs 根各套餐子项的勾选项（带 field_outputs 键的视为
  // 套餐子项；demo 旧式子项无该键不参与）。布尔取或、列表去重合并、
  // 标量取第一个非空。
  QVariantMap cfg;
  QStringList field_vars;
  QStringList extremum_vars;
  QStringList extremum_types;
  QString history_profile;
  bool hist_reaction = false;
  bool hist_disp_avg = false;
  bool hist_extremum = false;
  QString hist_boundary;
  QString disp_variable;
  bool times_enabled = false;
  QString times_name;
  QString times_start;
  QString times_end;
  QString times_interval;
  bool exodus_on = false;
  bool csv_on = false;
  bool any_exodus_key = false;
  bool any_csv_key = false;
  QString csv_execute_on;
  QString file_base;
  auto split_list = [](const QString& raw) {
    return raw.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
  };
  for (const auto* child : output_items) {
    const QVariantMap params = child->params;
    if (!params.contains("field_outputs")) {
      continue;
    }
    for (const auto& var : split_list(params.value("field_outputs")
                                          .toString())) {
      if (!field_vars.contains(var)) {
        field_vars << var;
      }
    }
    const auto enabled = [&params](const QString& key) {
      return params.value(key).toString().trimmed() == "true";
    };
    const QString candidate_profile =
        params.value("history_profile").toString().trimmed();
    if (!candidate_profile.isEmpty() && candidate_profile != "custom") {
      history_profile = candidate_profile;
    } else if (history_profile.isEmpty()) {
      history_profile = candidate_profile;
    }
    hist_reaction = hist_reaction || enabled("hist_reaction_force");
    hist_disp_avg = hist_disp_avg || enabled("hist_displacement_avg");
    hist_extremum = hist_extremum || enabled("hist_extremum");
    if (hist_boundary.isEmpty()) {
      hist_boundary = params.value("hist_boundary").toString().trimmed();
    }
    if (disp_variable.isEmpty()) {
      disp_variable = params.value("hist_disp_variable").toString().trimmed();
    }
    for (const auto& var : split_list(
             params.value("hist_extremum_variables").toString())) {
      if (!extremum_vars.contains(var)) {
        extremum_vars << var;
      }
    }
    if (extremum_types.isEmpty()) {
      extremum_types = split_list(
          params.value("hist_extremum_types").toString());
    }
    times_enabled = times_enabled || enabled("times_enabled");
    if (times_name.isEmpty()) {
      times_name = params.value("times_name").toString().trimmed();
    }
    if (times_start.isEmpty()) {
      times_start = params.value("times_start").toString().trimmed();
    }
    if (times_end.isEmpty()) {
      times_end = params.value("times_end").toString().trimmed();
    }
    if (times_interval.isEmpty()) {
      times_interval = params.value("times_interval").toString().trimmed();
    }
    if (params.contains("output_exodus")) {
      any_exodus_key = true;
      exodus_on = exodus_on || enabled("output_exodus");
    }
    if (params.contains("output_csv")) {
      any_csv_key = true;
      csv_on = csv_on || enabled("output_csv");
    }
    if (csv_execute_on.isEmpty()) {
      csv_execute_on = params.value("csv_execute_on").toString().trimmed();
    }
    if (file_base.isEmpty()) {
      file_base = params.value("file_base").toString().trimmed();
    }
  }
  // 旧式子项（无套餐键）被勾选套餐时缺省补 Exodus（v01 落盘语义）。
  if (!any_exodus_key) {
    exodus_on = true;
  }
  const bool package_active = (any_csv_key && csv_on) || !field_vars.isEmpty() ||
                              history_profile == "cdp_uniaxial_z" ||
                              hist_reaction ||
                              hist_disp_avg || hist_extremum || times_enabled ||
                              !csv_execute_on.isEmpty();
  cfg.insert("field_outputs", field_vars);
  cfg.insert("history_profile", history_profile);
  cfg.insert("hist_reaction_force", hist_reaction);
  cfg.insert("hist_displacement_avg", hist_disp_avg);
  cfg.insert("hist_extremum", hist_extremum);
  cfg.insert("hist_boundary", hist_boundary);
  cfg.insert("hist_disp_variable",
             disp_variable.isEmpty() ? QString("disp_z") : disp_variable);
  cfg.insert("hist_extremum_variables", extremum_vars);
  cfg.insert("hist_extremum_types",
             extremum_types.isEmpty() ? QStringList{"min", "max"}
                                      : extremum_types);
  cfg.insert("times_enabled", times_enabled);
  cfg.insert("times_name", times_name.isEmpty()
                               ? QString("field_output_times")
                               : times_name);
  cfg.insert("times_start", times_start.isEmpty() ? QString("0") : times_start);
  cfg.insert("times_end", times_end.isEmpty() ? QString("1") : times_end);
  cfg.insert("times_interval",
             times_interval.isEmpty() ? QString("0.01") : times_interval);
  cfg.insert("output_exodus", exodus_on);
  cfg.insert("output_csv", csv_on);
  cfg.insert("csv_execute_on", csv_execute_on);
  cfg.insert("file_base", file_base);
  cfg.insert("package_active", package_active);
  return cfg;
}

QString build_outputs_block(const EntryView& items,
                            const QVariantMap& cfg) {
  if (items.isEmpty()) {
    return QString();
  }
  if (!cfg.value("package_active").toBool()) {
    // 未勾任何套餐：保持旧行为（demo 流程不受影响）。
    return build_block_from_root(items, "Outputs", "Exodus",
                                 kOutputsPackageKeys);
  }
  QString out;
  out += "[Outputs]\n";
  // 旧式子项（无套餐键）按通用子块输出，保留既有语义。
  for (const auto* child : items) {
    const QVariantMap params = child->params;
    if (params.contains("field_outputs")) {
      continue;
    }
    out += QString("  [%1]\n").arg(child->name);
    QString type = params.value("type").toString();
    if (type.isEmpty()) {
      type = "Exodus";
    }
    out += QString("    type = %1\n").arg(type);
    for (auto it = params.begin(); it != params.end(); ++it) {
      if (it.key() == "type" || kOutputsPackageKeys.contains(it.key())) {
        continue;
      }
      out += QString("    %1 = %2\n").arg(it.key(), it.value().toString());
    }
    out += "  []\n";
  }
  const bool times = cfg.value("times_enabled").toBool();
  const QString times_name = cfg.value("times_name").toString();
  const QString file_base = cfg.value("file_base").toString();
  bool exodus_on = cfg.value("output_exodus").toBool();
  const bool csv_on = cfg.value("output_csv").toBool();
  if (!exodus_on && !csv_on) {
    exodus_on = true;  // 兜底：勾选套餐后至少保留一路落盘。
  }
  auto emit_output_subblock = [&](const QString& name, const QString& type,
                                  const QString& execute_on,
                                  bool sync_to_times) {
    out += QString("  [%1]\n").arg(name);
    out += QString("    type = %1\n").arg(type);
    out += QString("    execute_on = '%1'\n").arg(execute_on);
    if (times && sync_to_times) {
      out += QString("    sync_times_object = %1\n").arg(times_name);
      out += "    sync_only = true\n";
    }
    if (!file_base.isEmpty()) {
      out += QString("    file_base = %1\n").arg(file_base);
    }
    out += "  []\n";
  };
  if (exodus_on) {
    emit_output_subblock("field_exodus", "Exodus", "initial timestep_end",
                         true);
  }
  if (csv_on) {
    // CSV is already a time history. Syncing it to a Times object makes MOOSE
    // emit one numbered copy per output time, flooding the result directory.
    const QString csv_execute_on =
        cfg.value("csv_execute_on").toString().trimmed();
    emit_output_subblock("history_csv", "CSV",
                         csv_execute_on.isEmpty() ? "initial timestep_end"
                                                  : csv_execute_on, false);
  }
  out += "[]\n";
  return out;
}

// QuasiStaticSolidMechanicsPhysics uses SECOND for auto-created
// displacements if any top-dimensional element is quadratic. save_in must
// have exactly the same FE type. Older snapshots only report the dominant
// element name, and INP imports use a slash-separated list.
bool quadratic_displacements(const PhysicalGroupManifest& mesh,
                             const EntryView& physics) {
  if (std::none_of(physics.begin(), physics.end(), [](const auto* p) {
        return p->params.value("add_variables").toBool();
      }))
    return false;
  if (mesh.has_second_order_elements) return true;
  static const QRegularExpression quadratic(
      R"(^(EDGE3|TRI6|QUAD[89]|TET10|HEX2[07]|PRISM1[58]|WEDGE1[58]|PYRAMID1[34]|C3D(10|15|20|27)R?|S(6|8|9)R?|LINE3|TRIANGLE6|QUADRILATERAL[89]|TETRAHEDRON10|HEXAHEDRON2[07])$)");
  for (auto name : mesh.element_type.toUpper().split('/'))
    if (quadratic.match(name.remove(' ')).hasMatch()) return true;
  return false;
}

QString build_aux_variables_block(const QVariantMap& cfg,
                                  const EntryView& physics_items,
                                  const PhysicalGroupManifest& mesh) {
  const QStringList field_vars = cfg.value("field_outputs").toStringList();
  // resid_*：Physics save_in_resid=true 或勾选反力历史输出时生成
  // （普通变量，非 MONOMIAL）。
  const bool resid =
      physics_save_in_resid(physics_items) ||
      cfg.value("hist_reaction_force").toBool();
  if (!resid && field_vars.isEmpty()) {
    return QString();
  }
  QString out;
  out += "[AuxVariables]\n";
  if (resid) {
    const bool second = quadratic_displacements(mesh, physics_items);
    for (const auto& axis : {"x", "y", "z"}) {
      out += QString("  [resid_%1]\n").arg(QLatin1String(axis));
      if (second) out += "    order = SECOND\n";
      out += "  []\n";
    }
  }
  for (const auto& var : field_vars) {
    out += QString("  [%1]\n").arg(var);
    out += "    order = CONSTANT\n";
    out += "    family = MONOMIAL\n";
    out += "  []\n";
  }
  out += "[]\n";
  return out;
}

QString build_aux_kernels_block(const QVariantMap& cfg,
                                const EntryView& physics_items,
                                const EntryView& material_items,
                                const EntryView& section_items,
                                QStringList* warnings) {
  const QStringList field_vars = cfg.value("field_outputs").toStringList();
  if (field_vars.isEmpty()) {
    return QString();
  }
  const auto regions = cfg.value("field_regions").toMap();
  const QString block = regions.size() == field_vars.size() ? QString() :
      physics_block_group(physics_items, material_items, section_items, warnings);
  if (block.isEmpty() && regions.size() != field_vars.size() && warnings) {
    warnings->append(
        "Warning: field output AuxKernels have no block (no Physics block "
        "or CDP section assignment); emitting an empty block parameter.");
  }
  QString out;
  out += "[AuxKernels]\n";
  for (const auto& var : field_vars) {
    // cdp_* 命名约定：DamageC/DamageT 同名，其余 cdp_<名>。
    const QString property = (var == "DamageC" || var == "DamageT")
                                 ? var
                                 : QString("cdp_%1").arg(var);
    out += QString("  [%1]\n").arg(var);
    out += "    type = MaterialRealAux\n";
    out += QString("    variable = %1\n").arg(var);
    out += QString("    property = %1\n").arg(property);
    out += QString("    block = '%1'\n").arg(regions.value(var, block).toString());
    out += "    execute_on = 'initial timestep_end'\n";
    out += "  []\n";
  }
  out += "[]\n";
  return out;
}

QString build_postprocessors_block(const QVariantMap& cfg,
                                   QStringList* warnings) {
  if (cfg.value("history_profile").toString() == "cdp_uniaxial_z") {
    return QString::fromUtf8(R"([Postprocessors]
  [min_stress_zz]
    type = ElementExtremeValue
    variable = stress_zz
    value_type = min
  []
  [RP1_Force]
    type = NodalSum
    variable = resid_z
    boundary = top
  []
  [Bottom_Force]
    type = NodalSum
    variable = resid_z
    boundary = bottom
  []
  [Top_Force_X]
    type = NodalSum
    variable = resid_x
    boundary = top
  []
  [Top_Force_Y]
    type = NodalSum
    variable = resid_y
    boundary = top
  []
  [RP1_Displacement]
    type = AverageNodalVariableValue
    variable = disp_z
    boundary = top
  []
  [max_damagec]
    type = ElementExtremeValue
    variable = DamageC
    value_type = max
  []
  [max_damaget]
    type = ElementExtremeValue
    variable = DamageT
    value_type = max
  []
  [max_mises]
    type = ElementExtremeValue
    variable = vonmises_stress
    value_type = max
  []
  [max_stress_zz]
    type = ElementExtremeValue
    variable = stress_zz
    value_type = max
  []
  [max_local_iterations]
    type = ElementExtremeValue
    variable = local_iterations
    value_type = max
  []
  [max_accepted_substeps]
    type = ElementExtremeValue
    variable = accepted_substeps
    value_type = max
  []
  [max_jacobian_fallbacks]
    type = ElementExtremeValue
    variable = jacobian_fallbacks
    value_type = max
  []
[]
)");
  }
  const bool hist_reaction = cfg.value("hist_reaction_force").toBool();
  const bool hist_disp_avg = cfg.value("hist_displacement_avg").toBool();
  const bool hist_extremum = cfg.value("hist_extremum").toBool();
  if (!hist_reaction && !hist_disp_avg && !hist_extremum) {
    return QString();
  }
  const QString boundary = cfg.value("hist_boundary").toString();
  if ((hist_reaction || hist_disp_avg) && boundary.isEmpty() && warnings) {
    warnings->append(
        "Warning: history output package (reaction force / displacement "
        "average) needs a boundary; skipped the boundary-based "
        "postprocessors.");
  }
  QString out;
  out += "[Postprocessors]\n";
  if (hist_reaction && !boundary.isEmpty()) {
    for (const auto& axis : {"x", "y", "z"}) {
      out += QString("  [%1_reaction_%2]\n").arg(boundary, QLatin1String(axis));
      out += "    type = NodalSum\n";
      out += QString("    variable = resid_%1\n").arg(QLatin1String(axis));
      out += QString("    boundary = %1\n").arg(boundary);
      out += "  []\n";
    }
  }
  if (hist_disp_avg && !boundary.isEmpty()) {
    out += QString("  [%1_disp_avg]\n").arg(boundary);
    out += "    type = AverageNodalVariableValue\n";
    out += QString("    variable = %1\n")
               .arg(cfg.value("hist_disp_variable").toString());
    out += QString("    boundary = %1\n").arg(boundary);
    out += "  []\n";
  }
  if (hist_extremum) {
    const QStringList vars =
        cfg.value("hist_extremum_variables").toStringList();
    const QStringList types = cfg.value("hist_extremum_types").toStringList();
    for (const auto& var : vars) {
      for (const auto& value_type : types) {
        out += QString("  [%1_%2]\n").arg(value_type, var.toLower());
        out += "    type = ElementExtremeValue\n";
        out += QString("    variable = %1\n").arg(var);
        out += QString("    value_type = %1\n").arg(value_type);
        out += "  []\n";
      }
    }
  }
  out += "[]\n";
  return out;
}

QString build_times_block(const QVariantMap& cfg, QString* header) {
  if (!cfg.value("times_enabled").toBool()) {
    return QString();
  }
  const QString name = cfg.value("times_name").toString();
  if (header) {
    *header = QString("Times/%1").arg(name);
  }
  QString out;
  out += QString("[Times/%1]\n").arg(name);
  out += "  type = TimeIntervalTimes\n";
  out += QString("  start_time = %1\n").arg(cfg.value("times_start").toString());
  out += QString("  end_time = %1\n").arg(cfg.value("times_end").toString());
  out += QString("  time_interval = %1\n")
             .arg(cfg.value("times_interval").toString());
  out += "[]\n";
  return out;
}

}  // namespace

QString MooseInputGenerator::resolve_assigned_block(
    const QList<ProjectModelEntry>& entries, const QString& material_name,
    QStringList* warnings) {
  return resolve_assigned_block_in(entries_of(entries, "Sections"),
                                   material_name, warnings);
}

namespace {

// libMesh needs second-order geometry throughout the system, but converting
// the approximation space as well would change stiffness and reaction sums.
// Keep the FE spaces separate and apply the original pressure to both sides.
QString splitSolidOrders(const MooseInputGenerator::Input &input,
                         const QVariantMap &cfg, const QString &controls,
                         MooseInputGenerator::Output &out) {
  const auto &layout = input.mixed_order;
  if (!layout.error.isEmpty())
    return layout.error;
  if (layout.blocks.isEmpty())
    return layout.tie.isEmpty() ? QString() : QString("绑定缺少混阶体组");
  auto entries = [&](QString kind) { return entries_of(input.entries, kind); };
  const auto physics = entries("Physics");
  const auto axes = QStringList{"x", "y", "z"};
  const auto vars = QStringList{"disp_x", "disp_y", "disp_z"};
  if (physics.size() != 1 ||
      input.displacements.simplified() != vars.join(' ') ||
      !out.interactions.isEmpty() || !controls.isEmpty() ||
      !out.variables.isEmpty() || !out.vector_postprocessors.isEmpty())
    return "混阶实体仅支持三维小应变静力分析，不能混用接触、步切换或自定义"
           "变量";
  const auto p = physics.first()->params;
  auto blocks = layout.blocks.value(1) + layout.blocks.value(2);
  auto requested = p.value("block").toString().simplified().split(' ');
  blocks.sort();
  requested.sort();
  if (blocks != requested || layout.blocks.size() != 2 ||
      !layout.blocks.contains(1) || !layout.blocks.contains(2) ||
      p.value("action", "QuasiStatic") != "QuasiStatic" ||
      p.value("strain") != "SMALL" || !p.value("add_variables").toBool() ||
      p.contains("save_in") || p.value("use_displaced_mesh").toBool())
    return "混阶实体需由同一小应变静力设置覆盖全部体组，自动创建位移且使用初始"
           "几何";
  int histories = 0;
  QString support;
  for (auto *e : entries("Outputs")) {
    if (e->params.value("hist_reaction_force").toBool()) {
      ++histories;
      support = e->params.value("hist_boundary").toString();
    }
    if (e->params.value("role") == "scalar_postprocessor")
      return "混阶实体暂不支持额外标量统计";
  }
  if (histories > 1 || cfg.value("hist_extremum").toBool() ||
      cfg.value("hist_displacement_avg").toBool() ||
      cfg.value("history_profile") == "cdp_uniaxial_z" ||
      !cfg.value("field_outputs").toStringList().isEmpty())
    return "混阶实体请使用默认场输出和至多一个支座反力请求";
  if (histories && layout.sides.value(support).isEmpty())
    return "混阶实体缺少有效反力边界";
  bool adjustTie = false, nodal = false;
  const auto &tie = layout.tie;
  if (!tie.isEmpty()) {
    const auto constraints = entries("Constraints");
    if (tie.size() != 2 || constraints.size() != 1 ||
        tie.first() == tie.last() ||
        input.application_profile_id != "hc_moose-opt" ||
        layout.sides.value(tie.first()) != QSet<int>{1} ||
        layout.sides.value(tie.last()) != QSet<int>{2})
      return "混阶绑定需要一对已验证的一阶主面和二阶从面";
    const auto &fields = constraints.first()->params;
    nodal = fields.value("tie_method") == "node";
    const TiePosition position(layout, fields);
    if (!position.error.isEmpty())
      return position.error;
    adjustTie = position.move;
    if (adjustTie)
      for (auto *e : entries("Loads"))
        if (layout.tie_adjacent.contains(e->params.value("boundary").toString()))
          return e->name + " · 调整从面会改变载荷面，请关闭初始调整或重新划分网格";
    for (auto *e : entries("BC") + entries("Loads"))
      if (tie.contains(e->params.value("boundary").toString()))
        return e->name + " · 绑定面不能同时作为混阶位移或压力边界";
    if (histories && tie.contains(support))
      return "请在绑定面以外的支座提取反力";
    for (auto name : {"gmp_main", "gmp_secondary"})
      if (blocks.contains(name))
        return "绑定体组名称冲突 " + QString(name);
    // The multiplier system has a zero diagonal. A diagonal-only
    // preconditioner or unpivoted LU breaks the coupling.
    auto steps = entries("Steps");
    if (steps.size() != 1)
      return "混阶绑定需要一个活动分析步";
    auto step = *steps.first();
    auto &s = step.params;
    if (nodal && s.value("solve_type", "PJFNK") != "PJFNK")
      return "节点到面绑定需要 PJFNK 求解";
    const auto names = s.value("petsc_options_iname").toString().simplified();
    const auto values = s.value("petsc_options_value").toString().simplified();
    if (!((names.isEmpty() && values.isEmpty()) ||
          (names == "-pc_type" && values == "lu") ||
          (names == "-pc_type -pc_factor_mat_solver_type" &&
           values == "lu mumps")) ||
        s.value("preconditioning_type", "SMP") != "SMP" ||
        !s.value("preconditioning_full", true).toBool())
      return "混阶绑定需要完整 SMP 和 MUMPS 直接求解，当前预处理设置冲突";
    s["petsc_options_iname"] = "-pc_type -pc_factor_mat_solver_type";
    s["petsc_options_value"] = "lu mumps";
    s["preconditioning_type"] = "SMP";
    s["preconditioning_full"] = true;
    out.executioner =
        build_executioner_block({&step}, input.chinese_ui, nullptr, nullptr);
  }
  const bool residual = histories || physics_save_in_resid(physics);
  const auto quote = MooseInputGenerator::quote_moose_value_if_needed;
  QString mesh = out.mesh.isEmpty()
                     ? QString("[Mesh]\n  [file]\n    type = "
                               "FileMeshGenerator\n    file = %1\n  []\n")
                           .arg(quote(input.mesh_path))
                     : out.mesh.left(out.mesh.lastIndexOf("[]"));
  QString meshInput = "file";
  QStringList selected = tie;
  if (!nodal && !tie.isEmpty() && !layout.tie_free.isEmpty()) {
    // Exclude uncovered facets from the multiplier space. Leaving them in
    // and relying on mortar search can release nodes on the shared edge.
    if (layout.sides.contains("gmp_covered"))
      return "绑定边界名称冲突 gmp_covered";
    mesh += QString("  [gmp_covered]\n    type = ParsedGenerateSideset\n"
                    "    input = file\n    included_boundaries = %1\n"
                    "    new_sideset_name = gmp_covered\n"
                    "    combinatorial_geometry = '%2'\n    enable_jit = false\n  []\n")
                .arg(quote(tie.last()), layout.tie_selector);
    selected.last() = meshInput = "gmp_covered";
  }
  // Keep the coordinate transform deterministic across solver hosts. With
  // JIT active the tested HC build lost even untouched support coordinates.
  if (adjustTie)
    mesh += "  [gmp_adjust]\n    type = ParsedNodeTransformGenerator\n"
            "    enable_jit = false\n    input = " + meshInput + "\n" +
            layout.tie_transform.join('\n') + "\n  []\n";
  mesh += QString("  [gmp_geometry]\n    type = ElementOrderConversionGenerator\n    "
                  "input = %1\n    conversion_type = SECOND_ORDER_NONFULL\n  []\n")
              .arg(adjustTie ? QString("gmp_adjust") : meshInput);
  QString previous = "gmp_geometry";
  QMap<QString, QString> boundaries;
  QString variables = "[Variables]\n", auxiliary = "[AuxVariables]\n", sums;
  QList<ProjectModelEntry> copies;
  QSet<QString> names;
  QStringList headers{"Physics/SolidMechanics/QuasiStatic"};
  QStringList actions{"[Physics/SolidMechanics/QuasiStatic]\n  displacements = "
                      "'disp_x disp_y disp_z'\n  add_variables = false\n[]\n"};
  QMap<QString, QStringList> partials;
  for (int order : {2, 1}) {
    const QString suffix = order == 2 ? "" : "_f";
    const QString block = layout.blocks.value(order).join(' ');
    auto region = [&](const QString &name, bool nodal) {
      // Promoted mids have no FIRST displacement DOF. Restrict nodal
      // constraints and sums to the original linear corner coordinates.
      const bool corners = order == 1 && nodal;
      const auto key = QString::number(corners ? 0 : order) + "/" + name;
      if (boundaries.contains(key))
        return boundaries.value(key);
      auto id = "gmp_side_" + QString::number(boundaries.size() + 1);
      mesh += QString("  [%1]\n    input = %2\n").arg(id, previous);
      if (corners)
        mesh += QString("    type = ExtraNodesetGenerator\n    coord = '%1'\n  "
                        "  new_boundary = %2\n")
                    .arg(layout.linear_corners.value(name).join(';'), id);
      else
        mesh +=
            QString(
                "    type = ParsedGenerateSideset\n    combinatorial_geometry "
                "= 1\n    included_subdomains = %1\n    included_boundaries = "
                "%2\n    new_sideset_name = %3\n")
                .arg(quote(block), quote(name), id);
      mesh += "  []\n";
      previous = id;
      boundaries[key] = id;
      return id;
    };
    QStringList disp, resid;
    for (auto axis : axes) {
      disp << "disp_" + axis + suffix;
      resid << "resid_" + axis + suffix;
      auto var = [&](QString name) {
        return QString("  [%1]\n    order = %2\n    block = %3\n  []\n")
            .arg(name, order == 2 ? "SECOND" : "FIRST", quote(block));
      };
      variables += var(disp.last());
      if (residual)
        auxiliary += var(resid.last());
      if (histories && layout.sides.value(support).contains(order)) {
        QString name = "support_" + axis + suffix;
        partials[axis] << name;
        sums += QString("  [%1]\n    type = NodalSum\n    boundary = %2\n    "
                        "variable = %3\n  []\n")
                    .arg(name, region(support, true), resid.last());
      }
    }
    auto solid = *physics.first();
    solid.name += suffix;
    solid.params["add_variables"] = false;
    solid.params["block"] = block;
    solid.params["displacements"] = disp.join(' ');
    solid.params["save_in_resid"] = false;
    if (residual)
      solid.params["save_in"] = resid.join(' ');
    QString header;
    actions << build_physics_action_block(&solid, &header, nullptr);
    headers << header;
    for (auto *original : entries("BC") + entries("Loads")) {
      auto e = *original;
      const bool pressure = e.kind == "Loads";
      auto &params = e.params;
      auto name = params.value("boundary").toString();
      auto type = params.value("type").toString();
      if (layout.sides.value(name).isEmpty())
        return e.name + " · 未识别混阶面组 " + name;
      if (!layout.sides.value(name).contains(order))
        continue;
      if (pressure) {
        if (type != "PressureAction" ||
            params.value("use_displaced_mesh").toBool())
          return e.name + " · 混阶实体仅支持初始面全分量压力";
        params["displacements"] = disp.join(' ');
        params["use_displaced_mesh"] = false;
      } else {
        auto v = params.value("variable").toString();
        if (!vars.contains(v) ||
            (type != "DirichletBC" && type != "FunctionDirichletBC"))
          return e.name + " · 混阶实体仅支持指定位移边界";
        params["variable"] = v + suffix;
      }
      params["boundary"] = region(name, !pressure);
      e.name += suffix;
      if (names.contains(e.name))
        return "混阶边界名称冲突 " + e.name;
      names.insert(e.name);
      copies << e;
    }
  }
  if (!tie.isEmpty()) {
    // Build the result sets from the solved sidesets. Exodus renumbers
    // points, so the original MSH tags cannot be used as result row IDs.
    for (auto name : {"gmp_tied", "gmp_untied", "gmp_shared"})
      if (layout.sides.contains(name) ||
          input.mesh_snapshot.group_names(0).contains(name))
        return "绑定内部节点集名称冲突 " + QString(name);
    mesh += QString("  [gmp_trace]\n    type = NodeSetsFromSideSetsGenerator\n"
                    "    input = %1\n  []\n")
                .arg(previous);
    previous = "gmp_trace";
    auto nodeSet = [&](const QString &name, const QString &included,
                       const QString &excluded) {
      mesh += QString("  [%1]\n    type = ParsedGenerateNodeset\n"
                      "    input = %2\n    new_nodeset_name = %1\n"
                      "    included_nodesets = %3\n")
                  .arg(name, previous, quote(included));
      if (!excluded.isEmpty())
        mesh += "    excluded_nodesets = " + quote(excluded) + "\n";
      const auto test =
          name == "gmp_shared" ? layout.tie_shared_selector
          : nodal && name == "gmp_tied" && !layout.tie_free.empty()
              ? layout.tie_selector
              : QStringLiteral("1");
      mesh += "    expression = '" + test + "'\n    enable_jit = false\n  []\n";
      previous = name;
    };
    const bool shared = !layout.tie_shared.isEmpty();
    if (shared) {
      nodeSet("gmp_shared", tie.last(), {});
      // The geometry conversion reuses some quadratic edge nodes. Mark
      // which displacement field owns these points, even for zero values.
      auxiliary +=
          QString("  [gmp_q_owner]\n    order = SECOND\n    block = %1\n"
                  "    initial_condition = 1\n  []\n")
              .arg(quote(layout.blocks.value(2).join(' ')));
    }
    if (!shared || !layout.tie_bound.isEmpty())
      nodeSet("gmp_tied", selected.last(),
              shared ? QString("gmp_shared") : QString());
    if (!layout.tie_free.isEmpty())
      nodeSet("gmp_untied", tie.last(),
              shared  ? QString("gmp_tied gmp_shared")
              : nodal ? QString("gmp_tied")
                      : selected.last());
    if (nodal) {
      QSet<int> used;
      QSet<quint64> checked;
      for (auto tag : layout.tie_weights.keys()) {
        const auto &weights = layout.tie_weights.value(tag);
        const bool common = layout.tie_shared.contains(tag);
        if (!common && (!layout.tie_bound.contains(tag) ||
                        (weights.size() != 3 && weights.size() != 4)))
          return "节点到面缺少有效投影";
        QStringList primary, values;
        double sum = 0;
        for (auto it = weights.cbegin(); it != weights.cend(); ++it) {
          if (!std::isfinite(it.value()) || it.value() < 0 || it.value() > 1 ||
              layout.tie_bound.contains(it.key()) ||
              layout.tie_free.contains(it.key()))
            return "节点到面插值权重无效";
          sum += it.value();
          primary << QString::number(layout.tie_indices.value(it.key(), -1));
          values << QString::number(it.value(), 'g', 17);
        }
        if (std::abs(sum - 1) > 1e-10)
          return "节点到面权重之和不为一";
        auto tags = weights.keys();
        tags << tag;
        for (auto point : tags) {
          if (checked.contains(point))
            continue;
          const int index = layout.tie_indices.value(point, -1);
          if (index < 0 || used.contains(index) ||
              layout.tie_points.value(point).isEmpty())
            return "无法核对节点到面绑定的求解节点编号";
          checked.insert(point);
          used.insert(index);
          // The same coordinates occur on both bodies. Check each candidate
          // index on its own boundary after the solver prepares the mesh.
          out.tie_constraints +=
              QString("[UserObjects/gmp_tie_find_%1]\n  type = "
                      "NearestNodeNumberUO\n"
                      "  point = '%2'\n  boundary = %3\n  execute_on = "
                      "INITIAL\n[]\n"
                      "[UserObjects/gmp_tie_guard_%1]\n  type = Terminator\n"
                      "  expression = 'gmp_id_%1!=%1'\n  execute_on = INITIAL\n"
                      "  execution_order_group = 2\n  error_level = ERROR\n"
                      "  message = 'Tie node index mismatch: %1'\n[]\n")
                  .arg(index)
                  .arg(layout.tie_points.value(point),
                       quote(layout.tie_shared.contains(point)
                                 ? QString("gmp_shared")
                             : point == tag ? tie.last()
                                            : tie.first()));
          sums +=
              QString("  [gmp_id_%1]\n    type = NearestNodeNumber\n"
                      "    nearest_node_number_uo = gmp_tie_find_%1\n"
                      "    execute_on = INITIAL\n    outputs = none\n  []\n")
                  .arg(index);
        }
        // Kinematic transfers the secondary residual with transposed weights.
        // The penalty parameter scales the equation, not a spring stiffness.
        for (const auto &axis : axes)
          out.tie_constraints +=
              QString("[Constraints/gmp_%5_%1_%2]\n  type = "
                      "LinearNodalConstraint\n"
                      "  variable = disp_%1_f\n  variable_secondary = disp_%1\n"
                      "  primary = '%3'\n  secondary_node_ids = %2\n  weights "
                      "= '%4'\n"
                      "  formulation = kinematic\n  penalty = 3e10\n[]\n")
                  .arg(axis, QString::number(layout.tie_indices.value(tag)),
                       primary.join(' '), values.join(' '),
                       common ? "continuity" : "tie");
      }
    } else {
      const QStringList lower{"gmp_main", "gmp_secondary"};
      for (int i = 0; i < 2; ++i) {
        mesh +=
            QString("  [%1]\n    type = LowerDBlockFromSidesetGenerator\n"
                    "    input = %2\n    new_block_name = %1\n    sidesets = "
                    "%3\n  []\n")
                .arg(lower[i], previous, quote(selected[i]));
        previous = lower[i];
      }
      for (auto axis : axes) {
        variables += QString("  [gmp_lm_%1]\n    block = gmp_secondary\n"
                             "    order = SECOND\n  []\n")
                         .arg(axis);
        out.tie_constraints +=
            QString("[Constraints/gmp_tie_%1]\n  type = EqualValueConstraint\n"
                    "  primary_boundary = %2\n  secondary_boundary = %3\n"
                    "  primary_subdomain = gmp_main\n  secondary_subdomain = "
                    "gmp_secondary\n"
                    "  variable = gmp_lm_%1\n  secondary_variable = disp_%1\n"
                    "  primary_variable = disp_%1_f\n  use_displaced_mesh = "
                    "false\n[]\n")
                .arg(axis, quote(selected.first()), quote(selected.last()));
      }
    }
  }
  for (auto it = partials.cbegin(); it != partials.cend(); ++it)
    sums += QString("  [%1_reaction_%2]\n    type = SumPostprocessor\n    "
                    "values = '%3'\n  []\n")
                .arg(support, it.key(), it.value().join(' '));
  out.postprocessors =
      sums.isEmpty() ? QString() : "[Postprocessors]\n" + sums + "[]\n";
  out.global_params.clear();
  out.physics_headers = headers;
  out.physics_blocks = actions;
  out.mesh = mesh + "[]\n";
  out.variables = variables + "[]\n";
  out.aux_variables = (residual || !layout.tie_shared.isEmpty())
                          ? auxiliary + "[]\n"
                          : QString();
  out.bcs =
      build_bcs_block(entries_of(copies, "BC"), entries_of(copies, "Loads"), true);
  return {};
}
QString build_generation_report(const MooseInputGenerator::Input& input) {
  QStringList lines;
  lines << "GMP-ISE Model Tree Generation Report";
  lines << QString("Application profile: %1")
               .arg(input.application_profile_id.isEmpty()
                        ? QString("(not selected)")
                        : input.application_profile_id);
  lines << QString("Mapping registry: %1")
               .arg(input.mapping_registry_loaded
                        ? input.mapping_registry_version
                        : QString("(not loaded)"));
  lines << QString("Input mode: %1")
               .arg(input.input_mode.isEmpty() ? QString("structured")
                                               : input.input_mode);
  lines << QString();

  auto append_children = [&lines](const QList<ProjectModelEntry>& all_items,
                                  const QString& root_name,
                                  const QString& block_root) {
    for (const auto& entry : all_items) {
      const ProjectModelEntry* child = &entry;
      if (child->kind != root_name) {
        continue;
      }
      lines << QString("[%1/%2] <- Model Tree %3/%2")
                   .arg(block_root, child->name, root_name);
    }
  };

  if (!input.mesh_path.isEmpty()) {
    lines << QString("[Mesh/file] <- Mesh path %1").arg(input.mesh_path);
    for (const auto* mesh : entries_of(input.entries, "Mesh")) {
      if (QFileInfo(mesh->params.value("path").toString()).absoluteFilePath() ==
              QFileInfo(input.mesh_path).absoluteFilePath() &&
          !mesh->params.value("patch_update_strategy").toString().isEmpty()) {
        lines << QString("[Mesh] patch_update_strategy <- Model Tree Mesh/%1").arg(mesh->name);
      }
    }
  }
  for (const auto* child : entries_of(input.entries, "Materials")) {
    if (child->params.value("type").toString() == "AbaqusCDP") {
      lines << QString("[Materials/%1_elasticity] <- Model Tree Materials/%1")
                   .arg(child->name);
      lines << QString("[Materials/%1_stress] <- Model Tree Materials/%1")
                   .arg(child->name);
      lines << QString("[Materials/%1_cdp_stress_update] <- Model Tree Materials/%1")
                   .arg(child->name);
    } else {
      lines << QString("[Materials/%1] <- Model Tree Materials/%1")
                   .arg(child->name);
    }
  }
  for (const auto* child : entries_of(input.entries, "Sections")) {
    lines << QString("Section %1: material=%2 -> Physical Volume(s)=%3")
                 .arg(child->name, child->params.value("material").toString(),
                      child->params.value("block").toString());
  }
  for (const auto* child : entries_of(input.entries, "Physics")) {
    QString header;
    build_physics_action_block(child, &header, nullptr);
    if (!header.isEmpty()) {
      lines << QString("[%1] <- Model Tree Physics/%2")
                   .arg(header, child->name);
    }
  }
  append_children(input.entries, "Functions", "Functions");
  for (auto* child : entries_of(input.entries, "Variables")) {
    const QString root = child->params.value("role") == "auxiliary" ? "AuxVariables" : "Variables";
    lines << QString("[%1/%2] <- Model Tree Variables/%2").arg(root, child->name);
    if (child->params.contains("initial_condition"))
      lines << QString("[%1/%2/initial_condition] <- Variables/%2.initial_condition").arg(root, child->name);
  }
  append_children(input.entries, "BC", "BCs");
  for (const auto* child : entries_of(input.entries, "Loads")) {
    lines << QString("[%1/%2] <- Model Tree Loads/%2 (Physical Group=%3)")
                 .arg(child->params.value("type").toString() == "PressureAction"
                          ? "BCs/Pressure"
                      : child->params.value("type").toString() == "Pressure"
                          ? "BCs"
                      : is_point_source(child->params) ? "DiracKernels"
                                                       : "Kernels",
                      child->name, child->params.value("boundary").toString());
  }
  for (const auto* child : entries_of(input.entries, "Interactions")) {
    lines << QString("[Contact/%1] <- Model Tree Interactions/%1 "
                     "(primary=%2, secondary=%3, mapping=Contact/Contact)")
                 .arg(child->name, child->params.value("primary").toString(),
                      child->params.value("secondary").toString());
  }
  const EntryView steps = entries_of(input.entries, "Steps");
  if (!steps.isEmpty()) {
    lines << QString("[Executioner] <- Model Tree Steps/%1")
                 .arg(steps.first()->name);
    const QVariantMap& params = steps.first()->params;
    if (params.value("type").toString() == "Transient" &&
        !params.value("timestepper_type").toString().isEmpty()) {
      lines << QString("[Executioner/TimeStepper] <- Model Tree Steps/%1")
                   .arg(steps.first()->name);
    }
    if (!params.value("preconditioning_type").toString().isEmpty()) {
      lines << QString("[Preconditioning/smp] <- Model Tree Steps/%1")
                   .arg(steps.first()->name);
    }
    if (params.value("type").toString() == "Transient" &&
        !params.value("predictor_type").toString().isEmpty()) {
      lines << QString("[Executioner/Predictor] <- Model Tree Steps/%1")
                   .arg(steps.first()->name);
    }
    if (steps.size() > 1) {
      lines << QString("WARNING: %1 Steps saved; only the first is generated in this phase.")
                   .arg(steps.size());
    }
  }
  const EntryView outputs = entries_of(input.entries, "Outputs");
  if (!outputs.isEmpty()) {
    for (const auto* child : outputs) {
      if (child->params.value("role") == "scalar_postprocessor") {
        lines << QString("[Postprocessors/%1] <- Model Tree Outputs/%1").arg(child->name);
        continue;
      }
      lines << QString("[Outputs] package <- Model Tree Outputs/%1")
                   .arg(child->name);
    }
    lines << "[AuxVariables]/[AuxKernels]/[Postprocessors]/[Times] <- Outputs package";
  }
  if (!input.mesh_snapshot.groups.isEmpty()) {
    lines << QString();
    lines << "Physical Groups:";
    for (const auto& group : input.mesh_snapshot.groups) {
      lines << QString("- %1 (dim=%2, entities=%3, elements=%4)")
                   .arg(group.name)
                   .arg(group.dim)
                   .arg(group.entity_count)
                   .arg(group.element_count);
    }
  }
  return lines.join("\n");
}

}  // namespace

QString MooseInputGenerator::quote_moose_value_if_needed(const QString& value) {
  const QString trimmed = value.trimmed();
  if (trimmed.isEmpty() || trimmed.startsWith('\'') ||
      trimmed.startsWith('"')) {
    return value;
  }
  if (trimmed.contains(QRegularExpression("\\s"))) {
    return "'" + trimmed + "'";
  }
  return value;
}

QString MooseInputGenerator::upsert_generated_block(const QString& input,
                                                    const QString& header,
                                                    const QString& block_text) {
  const QString trimmed = block_text.trimmed();
  if (header.trimmed().isEmpty()) {
    return input;
  }
  if (!trimmed.isEmpty() && input.contains(trimmed)) {
    return input;
  }
  const QStringList lines = input.split('\n');
  const QString open_line = "[" + header + "]";
  int start = -1;
  for (int i = 0; i < lines.size(); ++i) {
    if (lines[i].trimmed() == open_line) {
      start = i;
      break;
    }
  }
  if (start < 0) {
    if (trimmed.isEmpty()) {
      return input;
    }
    QString out = input.trimmed();
    if (!out.isEmpty()) {
      out += "\n\n";
    }
    out += trimmed;
    out += "\n";
    return out;
  }
  int end = static_cast<int>(lines.size());  // 不含：替换区间 [start, end)
  for (int i = start + 1; i < lines.size(); ++i) {
    // 顶层收尾行：列 0 的 []（嵌套子块的收尾行带缩进，不会命中）。
    if (lines.at(i) == "[]") {
      end = i + 1;
      break;
    }
  }
  QStringList out_lines = lines.mid(0, start);
  if (!trimmed.isEmpty()) {
    out_lines += trimmed.split('\n');
  }
  out_lines += lines.mid(end);
  QString out = out_lines.join('\n');
  out.replace(QRegularExpression("\\n{3,}"), "\n\n");
  return out.trimmed().isEmpty() ? QString() : out.trimmed() + "\n";
}

QStringList MooseInputGenerator::generated_headers_with_prefix(
    const QString& input, const QString& prefix) {
  QStringList headers;
  const QRegularExpression header_re(R"((?m)^\[([^\]\r\n]+)\][ \t]*\r?$)");
  auto matches = header_re.globalMatch(input);
  while (matches.hasNext()) {
    const QString header = matches.next().captured(1);
    if (header.startsWith(prefix) && !headers.contains(header)) {
      headers << header;
    }
  }
  return headers;
}

MooseInputGenerator::Output MooseInputGenerator::generate(const Input& source) {
  Output out;
  Input input = source;
  QString controls;
  step_view::FrictionSchedules friction;
  input.entries = step_view::project(source.entries, &out.errors, nullptr,
                                     &controls, &source.mesh_snapshot, source.mixed_order.tie, &friction);
  // Check projected definitions too, including step overrides and inherited
  // surfaces.
  const auto beforeSideChecks = out.errors.size();
  QMap<QPair<QString, QString>, QString> contactPairs;
  auto oriented = source.oriented_surfaces;
  for (const auto &e : source.entries)
    if (e.kind == "Selections" && e.params.value("type") == "InstanceSurface" &&
        e.params.value("surface_side") == "Oriented")
      oriented.insert(e.name);
  for (auto &e : input.entries) {
    auto &p = e.params;
    const auto type = p.value("type").toString();
    auto checkSide = [&](QString key, QString role) {
      for (auto boundary :
           p.value(key).toString().simplified().split(' ', Qt::SkipEmptyParts))
        if (oriented.contains(boundary))
          out.errors << e.name + " · 当前" + role + "映射不能保留表面选侧 · " +
                            boundary;
    };
    if (e.kind == "Constraints") {
      checkSide("primary", "绑定");
      checkSide("secondary", "绑定");
    }
    if (e.kind == "Interactions") {
      checkSide("primary", "接触");
      checkSide("secondary", "接触");
      if (type == "Contact") {
        const auto pair =
            qMakePair(p.value("primary").toString().simplified(),
                      p.value("secondary").toString().simplified());
        if (!pair.first.isEmpty() && !pair.second.isEmpty()) {
          if (contactPairs.contains(pair))
            out.errors << e.name + " · 主从面与 " + contactPairs.value(pair) +
                              " 重复";
          contactPairs.insert(pair, e.name);
        }
        if (contact::hasTable(p) || p.value("formulation") == "mortar") {
          if (contact::frictionExpression(p).isEmpty())
            out.errors
                << e.name + " · 压力须非负且严格递增，摩擦系数须非负，至少两行";
        } else if (p.value("model") == "coulomb") {
          bool ok = false;
          const double mu =
              p.value("friction_coefficient").toString().toDouble(&ok);
          if (!ok || !std::isfinite(mu) || mu < 0.)
            out.errors << e.name + " · 摩擦系数必须是有限的非负数";
        }
        if (p.contains("normalize_penalty")) {
          auto scale =
              p.value("normalize_penalty").toString().trimmed().toLower();
          if (scale != "true" && scale != "false" && scale != "1" &&
              scale != "0")
            out.errors << e.name + " · 罚刚度归一化选项无效";
        }
      }
    }
    if (e.kind != "Loads")
      continue;
    if (type == "Pressure" || type == "PressureAction")
      checkSide("boundary", "压力");
    if (!p.contains("pressure_total_force") &&
        !p.contains("pressure_mesh_sha256"))
      continue;
    const auto boundary = p.value("boundary").toString().trimmed();
    const auto area = source.pressure_areas.value(boundary);
    bool ok = false;
    const auto force = p.take("pressure_total_force").toDouble(&ok);
    const auto fingerprint = p.take("pressure_mesh_sha256").toString();
    if (type != "PressureAction" || !ok || !std::isfinite(force))
      out.errors << e.name + " · 总力必须是全分量压力的有限数值";
    else if (fingerprint.isEmpty() ||
             fingerprint != source.mesh_snapshot.mesh_sha256)
      out.errors << e.name + " · 网格已改变，请重新确认总力区域";
    else if (!(area > 0.) || !std::isfinite(area) ||
             !std::isfinite(force / area))
      out.errors << e.name + " · 无法确认未变形实体外表面面积 · " + boundary;
    else
      p["factor"] = QString::number(force / area, 'g', 14);
  }
  // The step preview also reads individual blocks. Never expose a stale
  // pressure factor or an unsigned interaction there.
  if (out.errors.size() != beforeSideChecks)
    return out;
  // Property definitions without an effective region must never become
  // global materials. Abaqus-only behaviors have no implicit MOOSE equivalent.
  for (auto it = input.entries.begin(); it != input.entries.end();) {
    auto& params = it->params;
    if (it->kind == "Materials") {
      const bool managed = params.take("cae_managed").toBool();
      const auto behavior = params.take("cae_behavior").toMap();
      if (behavior.contains("keyword_conflicts")) {
        out.errors << it->name +
                          " · 存在 *Conflicts，请先在模型菜单中解决关键字冲突";
        it = input.entries.erase(it);
        continue;
      }
      if (managed && params.value("block").toString().trimmed().isEmpty()) {
        it = input.entries.erase(it);
        continue;
      }
      if (!behavior.isEmpty() || params.value("type") == "AbaqusMaterial") {
        out.errors << it->name + " · 当前 MOOSE 接口不支持此材料行为，请核对属性关键字";
        it = input.entries.erase(it);
        continue;
      }
    } else if (it->kind == "Sections" && params.value("cae_section").toBool() &&
               params.value("type") != "SolidSection" &&
               !params.value("block").toString().isEmpty()) {
      out.errors << it->name + " · 当前 MOOSE 接口不支持此截面类型";
    }
    ++it;
  }
  QStringList provenance;
  // Limit the new projection to the native prism. Keep legacy advanced parameters intact.
  const auto parts = entries_of(source.entries, "Parts");
  if (std::any_of(parts.begin(), parts.end(), [](auto* p) { return p->params.value("type") == "ThermalPrism"; })) {
    const auto sections = entries_of(source.entries, "Sections");
    for (auto& entry : input.entries) {
      auto& params = entry.params;
      QString block = entry.kind;
      QString type = params.value("type").toString();
      QString path = block + "/" + entry.name;
      QStringList internal;
      if (entry.kind == "Materials") {
        for (auto* section : sections) {
          if (section->name != params.value("region_section") &&
              section->params.value("material") != entry.name) continue;
          params["block"] = section->params.value("block");
          provenance << QString("[%1/block] <- Sections/%2.block").arg(path, section->name);
        }
      } else if (entry.kind == "Physics") {
        type = params.value("action").toString();
        path = "Physics/SolidMechanics/" + type + "/" + entry.name;
        internal << "action" << "save_in_resid";
      } else if (entry.kind == "Steps") {
        path = block = "Executioner";
      } else if (entry.kind == "BC") {
        block = "BCs";
        path = block + "/" + entry.name;
      } else if (entry.kind == "Variables" && params.value("role") == "auxiliary") {
        block = "AuxVariables";
        type = "MooseVariable";
        path = block + "/" + entry.name;
        internal << "role";
      } else if (entry.kind == "Outputs" && params.value("role") == "scalar_postprocessor") {
        block = "Postprocessors";
        path = block + "/" + entry.name;
        internal << "role";
      } else continue;
      const auto schema = input.mapping.object_schema(block, type);
      if (schema.isEmpty()) {
        out.errors << "No HC mapping for " + block + "/" + type;
        continue;
      }
      QStringList allowed;
      for (const auto* list : {"required_params", "optional_params"})
        for (const auto& field : schema.value(list).toArray()) allowed << field.toString();
      for (const auto& key : params.keys()) {
        if (internal.contains(key)) continue;
        if (!allowed.contains(key) || params.value(key).toString().isEmpty()) {
          params.remove(key);
          continue;
        }
        if ((entry.kind == "Materials" && key == "block") ||
            (entry.kind == "Variables" && key == "initial_condition")) continue;
        provenance << QString("[%1/%2] <- %3/%4.%2").arg(path, key, entry.kind, entry.name);
      }
    }
  }
  out.mesh = build_mesh_block(input);
  const EntryView functions = entries_of(input.entries, "Functions");
  EntryView variables, auxiliary, statistics, outputs;
  for (auto* v : entries_of(input.entries, "Variables"))
    (v->params.value("role") == "auxiliary" ? auxiliary : variables) << v;
  for (auto* v : entries_of(input.entries, "Outputs"))
    (v->params.value("role") == "scalar_postprocessor" ? statistics : outputs) << v;
  const EntryView materials = entries_of(input.entries, "Materials");
  const EntryView sections = entries_of(input.entries, "Sections");
  const EntryView bcs = entries_of(input.entries, "BC");
  const EntryView loads = entries_of(input.entries, "Loads");
  QList<ProjectModelEntry> contactEntries;
  for (auto *pair : entries_of(input.entries, "Interactions"))
    contactEntries.append(*pair);
  const bool pressureHistory = std::any_of(friction.cbegin(), friction.cend(),
      [](const auto &schedule) { return !schedule.previousPressureLaws.empty(); });
  const auto contactMesh = projectContactSurfaces(input, contactEntries, pressureHistory, out);
  const EntryView interactions = entries_of(contactEntries, "Interactions");
  const EntryView steps = entries_of(input.entries, "Steps");
  const EntryView physics = entries_of(input.entries, "Physics");
  const EntryView vector_postprocessors =
      entries_of(input.entries, "VectorPostprocessors");

  out.functions = build_functions_block(functions);
  out.variables = build_variables_block(variables);
  out.materials =
      build_materials_block(materials, sections, &out.console_warnings);
  out.bcs = build_bcs_block(bcs, loads);
  out.loads = build_loads_block(loads);
  QVariantMap outputs_cfg = outputs_package_config(outputs);
  QVariantMap regions;
  EntryView histories;
  for (auto* request : outputs) {
    const auto& p = request->params;
    const auto region = p.value("field_block").toString();
    if (!region.isEmpty()) {
      if (!input.mesh_snapshot.group_names(input.mesh_snapshot.mesh_dim).contains(region))
        out.errors << request->name + " · 输出区域已失效 " + region;
      for (const auto& var : p.value("field_outputs").toString().simplified().split(' ', Qt::SkipEmptyParts))
        regions[var] = region;
    }
    if (p.value("hist_displacement_avg").toBool() || p.value("hist_reaction_force").toBool())
      histories << request;
  }
  outputs_cfg["field_regions"] = regions;
  out.outputs = build_outputs_block(outputs, outputs_cfg);
  // A continuous primary couples the two sets of LM rows. Unpivoted
  // PETSc LU can hit a zero pivot during the first contact increment.
  EntryView effectiveSteps = steps;
  ProjectModelEntry pivoted;
  QSet<QString> mortarMains;
  for (const auto *pair : interactions) {
    if (pair->params.value("formulation") != "mortar")
      continue;
    const auto main = pair->params.value("primary").toString().trimmed();
    if (contactMesh == "file" && !mortarMains.contains(main)) {
      mortarMains.insert(main);
      continue;
    }
    if (steps.size() != 1) {
      out.errors << "共用主面的拉格朗日接触需要一个活动分析步";
      break;
    }
    pivoted = *steps.first();
    auto &p = pivoted.params;
    const auto names = p.value("petsc_options_iname").toString().simplified();
    const auto values = p.value("petsc_options_value").toString().simplified();
    if (!((names.isEmpty() && values.isEmpty()) ||
          (names == "-pc_type" && values == "lu") ||
          (names == "-pc_type -pc_factor_mat_solver_type" && values == "lu mumps")) ||
        p.value("preconditioning_type", "SMP") != "SMP" ||
        !p.value("preconditioning_full", true).toBool()) {
      out.errors << "共用主面的拉格朗日接触需要完整 SMP 和 MUMPS，当前预处理设置冲突";
      break;
    }
    p["petsc_options_iname"] = "-pc_type -pc_factor_mat_solver_type";
    p["petsc_options_value"] = "lu mumps";
    effectiveSteps = {&pivoted};
    break;
  }
  out.executioner = build_executioner_block(effectiveSteps, input.chinese_ui,
                                            &out.console_warnings,
                                            &out.status_warning);
  out.executioner += controls;
  if (!physics.isEmpty()) {
    out.global_params = QString("[GlobalParams]\n  displacements = '%1'\n[]\n")
                            .arg(input.displacements);
    for (const auto* child : physics) {
      QString header;
      const QString block =
          build_physics_action_block(child, &header, &out.console_warnings);
      out.physics_headers << header;
      out.physics_blocks << block;
    }
  }
  out.interactions = build_interactions_block(interactions);
  out.aux_variables = build_aux_variables_block(outputs_cfg, physics, input.mesh_snapshot);
  out.aux_kernels = build_aux_kernels_block(outputs_cfg, physics, materials,
                                            sections, &out.console_warnings);

  auto merge = [](QString& root, const QString& extra) {
    if (extra.isEmpty()) return;
    root = root.isEmpty() ? extra : root.left(root.lastIndexOf("[]")) + extra.mid(extra.indexOf('\n') + 1);
  };
  // A request owns its region and displacement variable. Retain legacy
  // package output for single requests and custom CDP history profiles.
  if (histories.size() > 1 && outputs_cfg.value("history_profile") != "cdp_uniaxial_z") {
    auto shared = outputs_cfg;
    shared["hist_reaction_force"] = shared["hist_displacement_avg"] = false;
    out.postprocessors = build_postprocessors_block(shared, &out.console_warnings);
    for (auto* request : histories) {
      auto cfg = outputs_package_config({request});
      cfg["hist_extremum"] = false;
      merge(out.postprocessors, build_postprocessors_block(cfg, &out.console_warnings));
    }
  } else {
    if (histories.size() > 1) out.errors << "专用 CDP 历史套餐不能混用其他历史请求";
    out.postprocessors = build_postprocessors_block(outputs_cfg, &out.console_warnings);
  }
  const bool split = !input.mixed_order.blocks.isEmpty();
  const auto splitError = splitSolidOrders(input, outputs_cfg, controls, out);
  if (!splitError.isEmpty()) {
    out.errors << splitError;
    return out;
  }
  merge(out.aux_variables, build_variables_block(auxiliary, "AuxVariables"));
  for (auto* stat : statistics) {
    const bool side = stat->params.value("type") == "SideAverageValue";
    QStringList skip = stat->params.keys();
    for (const auto& key : QStringList{"variable", "execute_on", side ? "boundary" : "block"})
      if (!stat->params.value(key).toString().isEmpty()) skip.removeAll(key);
    merge(out.postprocessors, build_block_from_root({stat}, "Postprocessors", {}, skip));
  }
  QSet<QString> names;
  auto unique = [&](const QString& name) {
    if (names.contains(name)) out.errors << "Duplicate generated name: " + name;
    names.insert(name);
  };
  for (auto* action : physics) {
    if (!split && action->params.value("add_variables").toBool())
      for (const auto& name : input.displacements.simplified().split(' ', Qt::SkipEmptyParts))
        unique(name);
    for (const auto& name : action->params.value("generate_output").toString().simplified().split(' ', Qt::SkipEmptyParts))
      unique(name);
  }
  const QRegularExpression child(R"((?m)^  \[([^\]\n]+)\])");
  auto check_names = [&](const QString& text) {
    auto matches = child.globalMatch(text);
    while (matches.hasNext()) unique(matches.next().captured(1));
  };
  check_names(out.variables);
  check_names(out.aux_variables);
  names.clear();
  check_names(out.postprocessors);
  out.vector_postprocessors = build_block_from_root(
      vector_postprocessors, "VectorPostprocessors", "LineValueSampler", {});
  out.times = build_times_block(outputs_cfg, &out.times_header);
  out.generation_report = build_generation_report(input);
  buildMortarContact(input, interactions, contactMesh, friction, out);
  if (!effectiveSteps.empty() && effectiveSteps.first() == &pivoted)
    out.generation_report += "共用主面 · 完整 SMP 和 MUMPS 直接求解。\n";
  if (split)
    out.generation_report += "\n混阶小应变 · 按体组保留位移阶次，仅求解几何补边中点，按初始面施压。\n";
  if (!out.tie_constraints.isEmpty()) {
    out.generation_report +=
        QString(input.mixed_order.tie_weights.isEmpty()
                    ? "绑定 %1 → %2 · 面到面，三方向拉格朗日乘子，完整 SMP 与 "
                      "MUMPS。\n"
                    : "绑定 %1 → %2 · "
                      "节点到面，三向运动学约束，初始节点编号核对，PJFNK 与 "
                      "MUMPS。\n")
            .arg(input.mixed_order.tie.first(), input.mixed_order.tie.last());
    out.generation_report += TiePosition(input.mixed_order, entries_of(input.entries, "Constraints").first()->params).summary + "\n";
  }
  if (!provenance.isEmpty()) out.generation_report += "\n" + provenance.join("\n") + "\n";
  return out;
}

}  // namespace gmp
