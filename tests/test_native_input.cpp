#include "gmp/InputWorkflow.h"
#include "gmp/ThermalPrism.h"
#include "gmp/MooseMappingRegistry.h"
#include <QCoreApplication>
#include <QFile>
#include <QSet>

using namespace gmp;
#define CHECK(x) do { if (!(x)) { qCritical("Line %d: %s", __LINE__, #x); return 1; } } while (0)

// Normalize nested and slash headers independently of generator formatting.
static QMap<QString, QString> parse(const QString& text) {
  QMap<QString, QString> fields;
  QSet<QString> blocks;
  QStringList stack;
  for (const auto& line : text.split('\n')) {
    const auto token = line.section('#', 0, 0).trimmed();
    if (token.isEmpty()) continue;
    if (token == "[]") {
      if (stack.isEmpty()) return {};
      stack.removeLast();
    } else if (token.startsWith('[') && token.endsWith(']')) {
      stack << token.mid(1, token.size()-2);
      if (blocks.contains(stack.join('/'))) return {};
      blocks.insert(stack.join('/'));
    } else {
      if (stack.isEmpty() || !token.contains('=')) return {};
      const auto path = stack.join('/') + "/" + token.section('=', 0, 0).trimmed();
      if (fields.contains(path)) return {};
      fields[path] = token.section('=', 1).trimmed().remove('\'');
    }
  }
  if (!stack.isEmpty()) return {};
  return fields;
}

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  MooseMappingRegistry mapping;
  CHECK(mapping.load("templates/moose/mapping-hcmoose-v1.json"));
  CHECK(mapping.version() == "1.4.0" && mapping.has_object_type("Postprocessors", "SideAverageValue"));
  MooseInputGenerator::Input model;
  model.mapping = mapping;
  model.mesh_path = "bar.msh";
  model.displacements = "disp_x disp_y disp_z";
  model.application_profile_id = "hc_moose-opt";
  for (const auto& edit : ThermalPrism::recipe()) {
    ProjectModelEntry e;
    e.kind = edit.kind;
    e.name = edit.name;
    e.params = edit.params;
    model.entries << e;
  }
  CHECK(ThermalPrism::check(model.entries).isEmpty());
  auto generate = [&]() { return MooseInputGenerator::generate(model); };
  auto r20 = generate();
  CHECK(r20.errors.isEmpty());
  auto text = InputWorkflow::assemble(model, r20, {});
  auto fields = parse(text);
  if (fields.isEmpty()) qCritical().noquote() << text;
  CHECK(!fields.isEmpty());
  QFile baseline("tests/fixtures/native-m1/bar.i");
  CHECK(baseline.open(QIODevice::ReadOnly));
  const auto fixture = parse(baseline.readAll());
  CHECK(fixture.size() > 30);
  for (auto i = fixture.begin(); i != fixture.end(); ++i) {
    auto path = i.key();
    if (path.startsWith("BCs/right_x/") || path == "BCs/active" || path.startsWith("Outputs/")) continue;
    path.replace("Mesh/bar/", "Mesh/file/");
    if (fields.value(path) == i.value()) continue;
    bool numeric = false;
    const auto expected = i.value().toDouble(&numeric);
    if (!numeric || !fields.contains(path) || fields[path].toDouble() != expected) {
      qCritical().noquote() << path << fields.value(path) << "expected" << i.value() << text;
      return 1;
    }
  }
  CHECK(text.count("FileMeshGenerator") == 1 && !text.contains("[Variables]") &&
        !text.contains("right_x") && !text.contains("role =") && !text.contains("region_section"));
  CHECK(fields["Outputs/field_exodus/type"] == "Exodus" && fields["Outputs/history_csv/type"] == "CSV");
  for (const auto* mat : {"thermal","stress","elasticity"})
    CHECK(fields[QString("Materials/") + mat + "/block"] == "concrete");
  CHECK(r20.generation_report.contains("[AuxVariables/T/initial_condition]") &&
        r20.generation_report.contains("[Postprocessors/ux_right]"));
  CHECK(parse(InputWorkflow::assemble(model, generate(), text)) == fields);
  for (auto& e : model.entries) {
    if (e.name == "T") e.params["initial_condition"] = "323.15";
    e.params["display_unit"] = "internal_only";
    if (e.kind == "Steps") { e.params["dt"] = "1"; e.params["end_time"] = "42"; }
  }
  fields["AuxVariables/T/initial_condition"] = "323.15";
  CHECK(parse(InputWorkflow::assemble(model, generate(), text)) == fields);
  auto bad = model.entries;
  for (auto& e : bad) if (e.name == "left_x") e.params["boundary"] = "right";
  CHECK(!ThermalPrism::check(bad).isEmpty());
  model.entries.append(model.entries.last());
  CHECK(!generate().errors.isEmpty());
  model.entries.removeLast();
  for (auto& e : model.entries) if (e.name == "T") e.name = "stress_xx";
  CHECK(!generate().errors.isEmpty());
  model.entries.removeIf([](const auto& e) { return e.kind == "Outputs" || e.kind == "Variables"; });
  const auto cleaned = InputWorkflow::assemble(model, generate(), text);
  CHECK(!cleaned.contains("[Postprocessors]") && !cleaned.contains("[Outputs]") &&
        !cleaned.contains("[AuxVariables]"));
  qInfo("Native prism semantic input contract passed.");
}
