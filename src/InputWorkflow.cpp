#include "gmp/InputWorkflow.h"
#include "gmp/ThermalPrism.h"
#include "gmp/MooseSnapshot.h"

#include <QRegularExpression>
#include <QDateTime>

namespace gmp {

QVariantMap InputWorkflow::registration(const QVariantMap& settings, const QVariantMap& previous,
                                        qint64 revision) {
  const QString path = settings.value("input_path").toString();
  bool ok = false;
  const QString digest = path.isEmpty() ? QString() : sha256_file_hex(path, &ok);
  const auto timestamp = ok && previous.value("input_sha256") == digest
      ? previous.value("generated_at").toString() : QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
  return {{"input_sha256", digest}, {"model_revision", revision}, {"path", path},
          {"template_key", settings.value("template_key")}, {"generated_at", timestamp},
          {"status", "Generated"}};
}

InputWorkflow::Preview InputWorkflow::preview(const Generator::Input& model, QString source,
                                              const QVariantList& issues) {
  Preview result;
  result.generated = Generator::generate(model);
  result.errors = result.generated.errors;
  // Replace only the exact generated registration, preserving custom Problem blocks.
  source.remove(Generator::pressureHistoryProblem);
  if (result.generated.mortar_contact.contains(Generator::pressureHistoryProblem) &&
      source.contains(QRegularExpression(R"((?m)^\s*\[Problem\])")))
    result.errors << "已有自定义 Problem 块，请先核对 GmpContact 扩展注册，避免覆盖。";
  if (ThermalPrism::active(model.entries)) {
    for (const auto& issue : issues) {
      const auto fields = issue.toMap();
      if (fields.value("severity") == "error")
        result.errors << fields.value("root").toString() + ": " + fields.value("message").toString();
    }
    bool ok = false;
    if (model.mesh_path.isEmpty() || sha256_file_hex(model.mesh_path, &ok) != model.mesh_snapshot.mesh_sha256 || !ok)
      result.errors << "Mesh fingerprint mismatch. Regenerate the prism mesh.";
    if (model.input_mode != "structured")
      result.errors << "Switch to structured input mode before generating a prism.";
    source.clear();  // No inherited demo kernels or automatic boundary conditions.
  }
  if (result.errors.isEmpty()) result.text = assemble(model, result.generated, source).trimmed() + "\n";
  return result;
}

QString InputWorkflow::upsert_block(const QString& input,
                                 const QString& block_name,
                                 const QString& block_text) {
  const QString trimmed = block_text.trimmed();
  QString out = input;
  // 顶层 MOOSE 块及其闭合行都必须一起替换。旧实现只匹配到根级
  // `[]` 之前，导致每次同步都会遗留一个孤立的 `[]`。
  const QRegularExpression open_re(
      QString(R"((?m)^\[%1\][ \t]*\r?$)")
          .arg(QRegularExpression::escape(block_name)));
  const QRegularExpression close_re(R"((?m)^\[\][ \t]*\r?$)");
  const auto open = open_re.match(out);
  const auto close = open.hasMatch()
                         ? close_re.match(out, open.capturedEnd())
                         : QRegularExpressionMatch();
  if (open.hasMatch() && close.hasMatch()) {
    int replace_end = close.capturedEnd();
    if (replace_end < out.size() && out.at(replace_end) == '\n') {
      ++replace_end;
    }
    // 顺手清理由旧替换逻辑已经产生、且紧邻当前根闭合行的孤立 `[]`。
    while (replace_end < out.size()) {
      const auto extra = close_re.match(
          out, replace_end, QRegularExpression::NormalMatch,
          QRegularExpression::AnchorAtOffsetMatchOption);
      if (!extra.hasMatch()) {
        break;
      }
      replace_end = extra.capturedEnd();
      if (replace_end < out.size() && out.at(replace_end) == '\n') {
        ++replace_end;
      }
    }
    out.replace(open.capturedStart(), replace_end - open.capturedStart(),
                trimmed.isEmpty() ? QString() : trimmed + "\n");
  } else {
    // 模型树中没有该类对象时，空块意味着删除既有受管块；若输入中本来
    // 就没有该块，则无需改动。
    if (trimmed.isEmpty()) {
      return input;
    }
    out = out.trimmed();
    if (!out.isEmpty()) {
      out += "\n\n";
    }
    out += trimmed;
    out += "\n";
  }
  // 删除块可能把其前后空行拼成三行以上，统一保持块间一个空行。
  out.replace(QRegularExpression("\\n{3,}"), "\n\n");
  if (!out.trimmed().isEmpty()) {
    out = out.trimmed() + "\n";
  }
  return out;
}

QString InputWorkflow::inject_mesh_block(const QString& input,
                                      const QString& mesh_path,
                                      const QString& patch_update_strategy) {
  const QString block = patch_update_strategy.isEmpty() ? QStringList({
      "[Mesh/file]",
      "  type = FileMeshGenerator",
      QString("  file = %1").arg(MooseInputGenerator::quote_moose_value_if_needed(mesh_path)),
      "[]",
  }).join('\n') : QString("[Mesh]\n  patch_update_strategy = %1\n  [file]\n"
                         "    type = FileMeshGenerator\n    file = %2\n  []\n[]")
                     .arg(patch_update_strategy,
                          MooseInputGenerator::quote_moose_value_if_needed(mesh_path));

  // 旧式顶层 [Mesh] 块（含 FileMesh/GeneratedMesh 及其子块）整体升级替换，
  // 不并存两个网格定义。
  QStringList lines = input.split('\n');
  int start = -1;
  int end = -1;
  for (int i = 0; i < lines.size(); ++i) {
    if (lines[i].trimmed() == "[Mesh]") {
      start = i;
      for (int j = i + 1; j < lines.size(); ++j) {
        // 只接受列 0 的结束符。旧式 [Mesh] 可能包含缩进子块，若用
        // trimmed() 判断会误把内层 "  []" 当成整个 [Mesh] 的结尾，
        // 替换后遗留第二个顶层 []。
        if (lines[j].trimmed() == "[]" &&
            !lines[j].startsWith(' ') && !lines[j].startsWith('\t')) {
          end = j;
          break;
        }
      }
      break;
    }
  }

  if (start >= 0 && end >= start) {
    lines.erase(lines.begin() + start, lines.begin() + end + 1);
    lines.insert(start, block);
    return lines.join('\n');
  }

  // 已有 [Mesh/...] 子块（无顶层包装）时按 upsert 语义整体替换。
  // 同时兼容并清理由旧缺陷生成、紧跟在 Mesh 子块后的孤立第二个 []。
  start = -1;
  end = -1;
  for (int i = 0; i < lines.size(); ++i) {
    if (!lines[i].startsWith(' ') && !lines[i].startsWith('\t') &&
        lines[i].trimmed().startsWith("[Mesh/")) {
      start = i;
      for (int j = i + 1; j < lines.size(); ++j) {
        if (lines[j].trimmed() == "[]" &&
            !lines[j].startsWith(' ') && !lines[j].startsWith('\t')) {
          end = j;
          break;
        }
      }
      break;
    }
  }
  if (start >= 0 && end >= start) {
    if (end + 1 < lines.size() && lines[end + 1].trimmed() == "[]" &&
        !lines[end + 1].startsWith(' ') &&
        !lines[end + 1].startsWith('\t')) {
      ++end;
    }
    lines.erase(lines.begin() + start, lines.begin() + end + 1);
    lines.insert(start, block);
    return lines.join('\n');
  }

  // Prepend if not found.
  return block + "\n\n" + input;
}

QString InputWorkflow::assemble(const Generator::Input& model,
                                const Generator::Output& generated, QString input) {
  const QString functions = generated.functions;
  const QString variables = generated.variables;
  const QString materials = generated.materials;
  const QString bcs = generated.bcs;
  // Dirac sources and body loads have independent roots. Replacing both
  // through the Kernels header duplicated point sources after regeneration.
  const auto split = generated.loads.indexOf("[DiracKernels]");
  const QString kernels = generated.loads.left(split);
  const QString dirac = split < 0 ? QString() : generated.loads.mid(split);
  const QString outputs = generated.outputs;
  QString executioner = generated.executioner;
  // Remove only time controls emitted by this workflow. Preserve user controls.
  for (const auto &header :
       Generator::generated_headers_with_prefix(input, "Controls/gmp_period_"))
    input = Generator::upsert_generated_block(input, header, {});
  // Replace preconditioners as independent top-level blocks.
  for (const auto& header : MooseInputGenerator::generated_headers_with_prefix(input, "Preconditioning/"))
    input = MooseInputGenerator::upsert_generated_block(input, header, {});
  // Mortar contact creates multiple top-level child blocks across roots.
  // Remove just our reserved children, including on switch back to penalty.
  static const QRegularExpression mortarContact(
      R"((?m)^\[(?:Mesh|Functions|Variables|Constraints|UserObjects|Postprocessors)/gmp_mortar_[0-9]+_[A-Za-z0-9]+\]\r?\n(?:  [^\r\n]*\r?\n)+\[\]\r?(?:\n|$))");
  input.remove(mortarContact);
  input.remove(Generator::pressureHistoryProblem);
  if (!model.mesh_path.isEmpty()) input = inject_mesh_block(input, model.mesh_path);
  // Suppressing or reselecting the tie must not leave any old multipliers.
  // Keep manual constraints outside the reserved generated namespace.
  for (const auto& header :
       Generator::generated_headers_with_prefix(input, "Constraints/gmp_tie_"))
    if (QStringList{"Constraints/gmp_tie_x", "Constraints/gmp_tie_y",
                    "Constraints/gmp_tie_z"}.contains(header))
      input = Generator::upsert_generated_block(input, header, {});
  // Remove the generated nodal equations and guards in one pass. Do not
  // consume unrelated user-defined constraints or user objects.
  static const QRegularExpression nodalTie(
      R"((?m)^\[(?:Constraints/gmp_(?:tie|continuity)_[xyz]|UserObjects/gmp_tie_(?:find|guard))_[0-9]+\]\r?\n(?:  [^\r\n]*\r?\n)+\[\]\r?(?:\n|$))");
  input.remove(nodalTie);
  if (!generated.tie_constraints.isEmpty())
    input += "\n" + generated.tie_constraints;
  input = upsert_block(input, "Functions", functions);
  input = upsert_block(input, "Variables", variables);
  input = upsert_block(input, "Materials", materials);
  input = upsert_block(input, "BCs", bcs);
  input = upsert_block(input, "Kernels", kernels);
  // Older versions could append a second generated root. Only remove roots
  // matching our point-source template, leaving hand-written sources alone.
  static const QRegularExpression generatedPoints(
      R"((?m)^\[DiracKernels\]\r?\n(?:  \[[^\r\n]+\]\r?\n)"
      R"((?:    type = ConstantPointSource\r?\n(?:    block = [^\r\n]+\r?\n)?)"
      R"(    point = [^\r\n]+\r?\n(?:    point_not_found_behavior = ERROR\r?\n)?)"
      R"(    value = [^\r\n]+\r?\n|    type = FunctionDiracSource\r?\n)"
      R"((?:    block = [^\r\n]+\r?\n)?    function = gmp_cf_[0-9]+\r?\n)"
      R"(    point = [^\r\n]+\r?\n    point_not_found_behavior = ERROR\r?\n))"
      R"(    variable = disp_[xyz]\r?\n  \[\]\r?\n)+)"
      R"(\[\]\r?(?:\n|$))");
  input.remove(generatedPoints);
  if (!dirac.isEmpty())
    input += "\n\n" + dirac;
  input = upsert_block(input, "Outputs", outputs);
  input = upsert_block(input, "Executioner", executioner);
  {
    if (!generated.mesh.isEmpty()) {
      // apply_model_blocks first canonicalizes the file mesh. Replace it with
      // one wrapper containing both the file generator and mesh-level controls.
      for (const auto& header : MooseInputGenerator::generated_headers_with_prefix(input, "Mesh/")) {
        input = MooseInputGenerator::upsert_generated_block(input, header, QString());
      }
      input = MooseInputGenerator::upsert_generated_block(input, "Mesh", generated.mesh);
    }
    if (!generated.physics_headers.isEmpty()) {
      input = MooseInputGenerator::upsert_generated_block(
          input, "GlobalParams", generated.global_params);
      for (int i = 0; i < generated.physics_headers.size(); ++i) {
        input = MooseInputGenerator::upsert_generated_block(
            input, generated.physics_headers.at(i),
            generated.physics_blocks.at(i));
      }
    } else {
      input = MooseInputGenerator::upsert_generated_block(input, "GlobalParams",
                                                          QString());
    }
    input = MooseInputGenerator::upsert_generated_block(
        input, "Contact", generated.interactions);
    // 删除已从模型树移除或改名的 Physics action，避免旧 action 与新
    // action 同时残留在输入中。
    for (const auto& header :
         MooseInputGenerator::generated_headers_with_prefix(
             input, "Physics/SolidMechanics/")) {
      if (!generated.physics_headers.contains(header)) {
        input = MooseInputGenerator::upsert_generated_block(input, header,
                                                            QString());
      }
    }
    // 当前模型没有任何变量时，模板遗留的 IC 也不可能有效。IC 尚无
    // 独立模型树节点，因此在这一明确条件下清理旧 [ICs]。
    if (variables.trimmed().isEmpty()) {
      input = MooseInputGenerator::upsert_generated_block(input, "ICs",
                                                          QString());
    }
    input = MooseInputGenerator::upsert_generated_block(input, "AuxVariables",
                                                        generated.aux_variables);
    input = MooseInputGenerator::upsert_generated_block(input, "AuxKernels",
                                                        generated.aux_kernels);
    input = MooseInputGenerator::upsert_generated_block(input, "Postprocessors",
                                                        generated.postprocessors);
    input = MooseInputGenerator::upsert_generated_block(
        input, "VectorPostprocessors", generated.vector_postprocessors);
    const QString& times = generated.times;
    const QString& times_header = generated.times_header;
    for (const auto& header :
         MooseInputGenerator::generated_headers_with_prefix(input, "Times/")) {
      if (header != times_header) {
        input = MooseInputGenerator::upsert_generated_block(input, header,
                                                            QString());
      }
    }
    if (!times_header.isEmpty()) {
      input = MooseInputGenerator::upsert_generated_block(input, times_header,
                                                          times);
    }
  }
  if (!generated.mortar_contact.isEmpty())
    input += "\n" + generated.mortar_contact;
  return input;
}

}  // namespace gmp
