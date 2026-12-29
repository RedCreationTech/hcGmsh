#include "../src/CaeActiveFrames.h"
#include "../src/CaeAnimation.h"
#include "../src/CaeComplexValue.h"
#include "../src/CaeHistory.h"
#include "../src/CaeHistoryReplay.h"
#include "../src/CaeJobProgress.h"
#include "../src/CaeJobLogStream.h"
#include "../src/CaeResultProjection.h"
#include "../src/CaeXYCurve.h"
#include "../src/CaeXYLayout.h"
#include "../src/CaeXYOperation.h"
#include "../src/ContactHistory.h"
#include "../src/InpAnalysis.h"
#include "../src/InpProperties.h"
#include "../src/PlasticKeywords.h"
#include "../src/StepView.h"
#include "gmp/InputWorkflow.h"
#include "gmp/MooseMappingRegistry.h"
#include "gmp/ProjectSchema.h"
#include "gmp/SpecimenMeshBuilder.h"
#include "gmp/ThermalPrism.h"
#include <QCoreApplication>
#include <QFile>
#include <QSet>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <cmath>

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
  {
    const QByteArray snapshot = R"([{"name":"A","begin":0,"end":4},{"name":"B","begin":4,"end":8}])";
    monitor::Progress progress(snapshot);
    const auto attempts = progress.parse(
        "Time Step 4, time = 4, dt = 1\nSolve Converged!\n"
        "Time Step 5, time = 5, dt = 1\n50 Nonlinear |R| = 7.265629e+03\nDIVERGED\n"
        "Time Step 5, time = 4.5, dt = 5e-1\n2 Nonlinear |R| = 9e-12\nSolve Converged!");
    CHECK(attempts.size() == 3 && attempts[0].step == "1" && attempts[0].local == "4");
    CHECK(attempts[1].failed && attempts[1].cells()[2] == "1U" && attempts[1].iteration == "50");
    CHECK(attempts[2].step == "2" && attempts[2].increment == "1" && attempts[2].attempt == "2" &&
          attempts[2].local == "0.5" && attempts[2].dt == "5e-1" && attempts[2].residual == "9e-12");
    const QString resume = "Time Step 6, time = 5.5, dt = 1";
    CHECK(progress.parse(resume).first().increment == "2");
    auto missing = monitor::Progress(snapshot).parse(resume).first();
    CHECK(missing.increment == "—" && missing.local == "1.5" && missing.step == "2");
    CHECK(progress.parse("Time Step 9, time = 9").first().step == "—");
    CHECK(monitor::Progress("invalid").parse(resume).first().local == "—");
    CHECK(monitor::Progress(QByteArray{}).parse(resume).first().increment == "6");
    CHECK(monitor::Progress(QByteArray{}).parse("0 Nonlinear |R| = 4\n1 Nonlinear |R| = 5e-8").size() == 2);
    // Move a failed attempt and its step boundary out of the 2000-line
    // tail. Retrying at a smaller time must not turn it into attempt one.
    monitor::LogStream stream;
    const QString start =
        "WARNING: first\nTime Step 4, time = 4, dt = 1\nSolve Converged!\n"
        "Time Step 5, time = 5, dt = 1\n50 Nonlinear |R| = 7.2e+03\nDIVERGED\n";
    const QString retry = "Time Step 5, time = 4.5, dt = 0.5\n";
    const QString common = QString("iteration\n").repeated(1000);
    CHECK(stream.accept(start + retry + common + "2 Nonlinear |R| = 9"));
    const QString second = retry + common + "2 Nonlinear |R| = 9e-12\nSolve Converged!\n" +
                           QString("next\n").repeated(997);
    CHECK(stream.accept(second) && stream.accept(second));
    CHECK(!stream.visible().contains("WARNING") && stream.records().count("WARNING") == 1);
    auto recovered = monitor::Progress(snapshot).parse(stream.records());
    CHECK(recovered.size() == 3 && recovered[1].cells()[2] == "1U" &&
          recovered[2].attempt == "2" && recovered[2].increment == "1" &&
          recovered[2].residual == "9e-12");
    const auto intact = stream.records();
    const QString gap = "Time Step 6, time = 5.5, dt = 1\n" + QString("linear\n").repeated(1999);
    CHECK(!stream.accept(gap) && stream.records() == intact);
    QTemporaryDir logs;
    QFile full(logs.filePath("solve.log"));
    CHECK(!stream.restore(full.fileName()) && stream.records() == intact);
    CHECK(full.open(QIODevice::WriteOnly));
    full.write((start + second + gap).toUtf8());
    full.close();
    CHECK(stream.restore(full.fileName()) && stream.accept(gap));
    recovered = monitor::Progress(snapshot).parse(stream.records());
    CHECK(recovered.size() == 4 && recovered[2].attempt == "2" &&
          recovered[3].step == "2" && recovered[3].increment == "2");
    CHECK(stream.accept("Time Step 0, time = 0\n") && !stream.records().contains("WARNING"));
    const auto saved = stream.saveMonitor(QDir(logs.path()), "job_AB-123");
    CHECK(!saved.isEmpty());
    monitor::LogStream offline;
    CHECK(offline.loadMonitor(saved, "job_AB-123") && offline.records() == stream.records());
    CHECK(!offline.loadMonitor(saved, "job_other") && !offline.accept(QString()));
    CHECK(stream.saveMonitor(QDir(logs.path()), "../other").isEmpty());
    CHECK(stream.restore(full.fileName()));
    CHECK(stream.saveMonitor(QDir(logs.path()), "job_AB-123") == saved);
    CHECK(offline.loadMonitor(saved, "job_AB-123") && offline.visible() == stream.visible() &&
          offline.records() == stream.records() && !offline.visible().contains("WARNING"));
    CHECK(monitor::Progress(snapshot).parse(offline.records())[2].attempt == "2");
    CHECK(QFile::resize(saved, QFileInfo(saved).size() - 1));
    CHECK(!offline.loadMonitor(saved, "job_AB-123") && offline.records() == stream.records());
    qInfo("E06BL PASS offline progress, cutback and diagnostics, stale job, unsafe name, torn cache");
    qInfo("E06BK PASS rolling cutback 1U/2, partial line, repeated reply, missing snapshot, gap restore, reset");
    qInfo("E06BI PASS boundaries, cutback, resumed and missing history, invalid snapshot, steady log");
  }
  {
    QTemporaryDir dir;
    CHECK(dir.isValid());
    const auto path = dir.filePath("model_early.csv");
    const QByteArray first = "time,F\n0,0\n6.5,113.28071707097\n";
    const QByteArray second = "6.5,113.28071707093\n10,44\n";
    const QJsonArray cuts{int(first.size()), int(first.size() + second.size())};
    auto replay = [&](QByteArray bytes, QJsonArray offsets) {
      QFile input(path);
      if (!input.open(QIODevice::WriteOnly) || input.write(bytes) != bytes.size())
        qFatal("Cannot prepare history fixture");
      input.close();
      return history::afterReplay(path, offsets);
    };
    const auto raw = first + second + "10,44\n11,1\n";
    const auto result = replay(raw, cuts);
    CHECK(result.path != path && result.times == QJsonArray({6.5, 10}));
    QFile saved(result.path), original(path);
    CHECK(saved.open(QIODevice::ReadOnly) && saved.readAll() == "time,F\n0,0\n" + second + "11,1\n");
    CHECK(original.open(QIODevice::ReadOnly) && original.readAll() == raw);
    original.close();
    CHECK(replay(raw, {cuts.first()}).path == path);
    CHECK(replay(raw, {cuts.last()}).path == path);
    CHECK(replay(first + "6.500001,5\n", cuts).path == path);
    CHECK(replay(first + "6,7\n", cuts).path == path);
    CHECK(replay(first + "6.5,nan\n", cuts).path == path);
    CHECK(replay(first + "6.5,4,7\n", cuts).path == path);
    CHECK(replay(first, cuts).path == path);
    CHECK(QDir(dir.path()).entryList({"recovered-*.csv"}).size() == 1);
    qInfo("E06BH PASS per-file replay, exact times, partial outputs, invalid rows and original bytes");
  }
  {
    const QStringList keys{"Initial", "A", "B", "C"}, names{"Initial", "Push", "Reverse", "Release"};
    auto definition = [](const QString &face) {
      QVariantMap p{{"type", "Contact"}, {"primary", "Base"}, {"secondary", face},
                    {"_cae_start", "A"}, {"contact_property_id", "Steel"}};
      step_view::setChanges(p, {{"B", QVariantMap{{"primary", "Base"}, {"secondary", face},
                                                  {"contact_property_id", "Rubber"}, {"_active", true}}},
                                {"C", QVariantMap{{"_active", false}}}});
      return p;
    };
    auto a = definition("Left"), b = definition("Right");
    auto history = [&](const QVariantMap &p, QString step = "A") {
      return contact::History(p, keys, names, step, true);
    };
    const auto h = history(a);
    CHECK(h.error.isEmpty() && h.conflict(history(b), keys, names).isEmpty());
    a["secondary"] = "Left Right";
    step_view::setChanges(a, h.updates);
    CHECK(step_view::at(a, keys, "Initial").isEmpty());
    CHECK(step_view::at(a, keys, "A").value("contact_property_id") == "Steel");
    const auto reverse = step_view::at(a, keys, "B");
    CHECK(reverse.value("secondary") == "Left Right" && reverse.value("contact_property_id") == "Rubber");
    CHECK(step_view::at(a, keys, "C").isEmpty());
    CHECK(history(b, "B").error.contains("Reverse") && !history(b, "Gone").error.isEmpty());
    CHECK(h.conflict(history(b, "Initial"), keys, names).contains("创建步"));
    step_view::setChanges(b, {{"B", QVariantMap{{"secondary", "Other"}}}});
    CHECK(history(b).error.contains("Reverse"));
    step_view::setChanges(b, {{"B", QVariantMap{{"contact_property_id", "Steel"}}}});
    CHECK(h.conflict(history(b), keys, names).contains("Reverse"));
    auto changed = h.updates;
    changed.remove("C");
    step_view::setChanges(b, changed);
    CHECK(h.conflict(history(b), keys, names).contains("Release"));
    for (QString raw : {"{", "[]", R"({"Gone":{}})", R"({"B":null})",
                         R"({"B":{"_active":"false"}})", R"({"B":{"type":"Tie"}})"}) {
      b["_cae_updates"] = raw;
      CHECK(!history(b).error.isEmpty());
    }
    qInfo("E05AY PASS merged surfaces across step overrides, property change, deactivate and reject conflicts");
  }
  {
    MooseInputGenerator::Input in;
    in.mesh_snapshot.mesh_sha256 = "mesh-v1";
    in.pressure_areas["End"] = .0025;
    ProjectModelEntry load;
    load.name = "Press";
    load.kind = "Loads";
    load.params = {{"type", "PressureAction"},
                   {"boundary", "End"},
                   {"factor", "99"},
                   {"pressure_total_force", "-10"},
                   {"pressure_mesh_sha256", "mesh-v1"},
                   {"function", "Ramp"}};
    in.entries << load;
    auto preview = [&] { return InputWorkflow::preview(in, {}, {}); };
    auto a = preview();
    CHECK(a.errors.empty());
    CHECK(a.generated.bcs.contains("factor = -4000") &&
          a.generated.bcs.contains("function = Ramp") &&
          !a.generated.bcs.contains("pressure_total"));
    in.mesh_snapshot.mesh_sha256 = "mesh-v2";
    CHECK(preview().text.isEmpty() &&
          preview().errors.join("").contains("网格"));
    in.mesh_snapshot.mesh_sha256 = "mesh-v1";
    in.pressure_areas["End"] = 0;
    CHECK(preview().text.isEmpty() &&
          preview().errors.join("").contains("面积"));
    in.entries[0].params.remove("pressure_total_force");
    in.entries[0].params.remove("pressure_mesh_sha256");
    in.oriented_surfaces.insert("End");
    CHECK(preview().text.isEmpty() &&
          preview().errors.join("").contains("选侧"));
    in.entries[0].kind = "Interactions";
    in.entries[0].params = {
        {"type", "Contact"}, {"primary", "A End"}, {"secondary", "B"}};
    CHECK(preview().text.isEmpty() &&
          preview().errors.join("").contains("接触"));
    qInfo("E05P PASS recompute signed pressure, reject stale mesh, invalid "
          "area and oriented pressure/contact preview");
  }
  {
    MooseInputGenerator::Input in;
    for (QString key : {"A", "B"}) {
      ProjectModelEntry contact;
      contact.name = "Pair" + key;
      contact.kind = "Interactions";
      contact.params = {{"type", "Contact"},
                        {"primary", "Main" + key},
                        {"secondary", "Secondary" + key},
                        {"formulation", "penalty"},
                        {"penalty", "1e8"},
                        {"normalize_penalty", key == "A"}};
      in.entries << contact;
    }
    auto preview = [&] { return InputWorkflow::preview(in, {}, {}); };
    auto deck = preview();
    CHECK(deck.errors.empty() &&
          deck.generated.interactions.contains("normalize_penalty = true") &&
          deck.generated.interactions.contains("normalize_penalty = false"));
    auto &b = in.entries[1].params;
    b["model"] = "coulomb";
    for (QString value : {"", "-0.1", "nan", "inf", "not-a-number"}) {
      b["friction_coefficient"] = value;
      auto invalid = preview();
      CHECK(invalid.text.isEmpty() &&
            invalid.errors.join("").contains("摩擦系数"));
    }
    b["friction_coefficient"] = "0.35";
    CHECK(preview().generated.interactions.count(
              "friction_coefficient = 0.35") == 1);
    b["model"] = "frictionless";
    CHECK(!preview().generated.interactions.contains("friction_coefficient"));
    qInfo("E05AN PASS reject invalid Coulomb coefficients and omit "
          "frictionless values");
    b["normalize_penalty"] = "bad";
    CHECK(preview().text.isEmpty() &&
          preview().errors.join("").contains("归一化"));
    b = in.entries.first().params;
    CHECK(preview().text.isEmpty() &&
          preview().errors.join("").contains("重复"));
    b["_cae_disabled"] = true;
    CHECK(preview().errors.empty() &&
          !preview().generated.interactions.contains("PairB"));
    qInfo(
        "E05AM PASS independent contact penalties, duplicate and suppression");
  }
  {
    MooseInputGenerator::Input in;
    in.mesh_path = "bar.msh";
    in.mesh_snapshot.mesh_dim = 3;
    int tag = 0;
    for (auto name : {"A", "B", "C", "D", "E", "gmp_mortar_1_union"})
      in.mesh_snapshot.groups.append({name, 2, {++tag}, 1, 4, {}});
    ProjectModelEntry pair;
    pair.name = "Merged";
    pair.kind = "Interactions";
    pair.params = {{"type", "Contact"}, {"primary", "B A"}, {"secondary", "C D"},
                   {"formulation", "penalty"}, {"penalty", "1e8"}, {"normalize_penalty", true}};
    in.entries << pair;
    pair.name = "Other";
    pair.params["primary"] = "A B";
    pair.params["secondary"] = "E";
    in.entries << pair;
    auto preview = [&] { return InputWorkflow::preview(in, {}, {}); };
    auto deck = preview();
    CHECK(deck.errors.isEmpty() && deck.text.count("type = ParsedGenerateSideset") == 2);
    CHECK(deck.text.count("included_boundaries = 'A B'") == 1 &&
          deck.text.count("included_boundaries = 'C D'") == 1 &&
          deck.text.count("primary = gmp_mortar_2_union") == 2 &&
          deck.text.contains("secondary = gmp_mortar_3_union") &&
          deck.text.count("replace = false") == 2);
    for (auto bad : {"C", "A", "D E", "E Missing", "E E"}) {
      in.entries[1].params["secondary"] = bad;
      CHECK(preview().text.isEmpty() && !preview().errors.empty());
    }
    in.entries[1].params["secondary"] = "E";
    in.oriented_surfaces.insert("D");
    CHECK(preview().errors.join("").contains("选侧"));
    qInfo("E05AV PASS primary and secondary unions, reuse, name collision, "
          "missing, repeated, conflicting and oriented members");
  }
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
  MooseInputGenerator::Input stages;
  auto addStage = [&](QString id, QString kind, QVariantMap params) {
    stages.entries << ProjectModelEntry{id, {}, id, kind, {}, params};
  };
  for (auto id : QStringList{"A", "B", "C"})
    addStage(id, "Steps",
             {{"type", "Transient"},
              {"_cae_join", id == "A"},
              {"_cae_switch", id == "A"},
              {"_cae_disabled", false},
              {"end_time", "2"},
              {"num_steps", "10"},
              {"dt", "1"}});
  QList<QPair<QString, QVariantMap>> timeline;
  for (auto &step : stages.entries)
    timeline.append({step.name, step.params});
  {
    auto entries = stages.entries;
    entries[0].params["end_time"] = "4";
    entries[2].params["end_time"] = "3";
    entries << ProjectModelEntry{"Steel", {}, "Steel", "InteractionProperties", {},
                                 {{"type", "ContactProperty"}, {"formulation", "mortar"},
                                  {"model", "coulomb"}, {"friction_pressures", "0 1000 2000"},
                                  {"friction_coefficients", "0.1 0.18 0.3"}}}
            << ProjectModelEntry{"Glide", {}, "Glide", "InteractionProperties", {},
                                 {{"type", "ContactProperty"}, {"formulation", "mortar"},
                                  {"model", "coulomb"}, {"friction_coefficient", "0.08"}}}
            << ProjectModelEntry{"Pair", {}, "Pair", "Interactions", {},
                                 {{"type", "Contact"}, {"primary", "Base"}, {"secondary", "Left"},
                                  {"_cae_start", "A"}, {"contact_property_id", "Steel"}}};
    auto &pair = entries.last().params;
    const QVariantMap reverse{{"contact_property_id", "Glide"}};
    step_view::FrictionSchedules laws;
    QStringList errors;
    auto project = [&](QVariantMap change) {
      errors.clear();
      step_view::setChanges(pair, {{"B", change}, {"C", QVariantMap{{"contact_property_id", "Steel"}}}});
      step_view::project(entries, &errors, nullptr, nullptr, nullptr, {}, &laws);
    };
    project(reverse);
    const auto cycle = laws.value("Pair").laws;
    CHECK(errors.empty() && cycle.size() == 3 && cycle.value(0).contains("x-") &&
          cycle.value(4).toDouble() == 0.08 && cycle.value(6) == cycle.value(0));
    CHECK(laws.value("Pair").rampEnds.empty());
    entries[1].params["_cae_force_ramp"] = true;
    project(reverse);
    const auto frozen = laws.value("Pair").previousPressureLaws;
    CHECK(errors.empty() && frozen.size() == 1 && frozen.value(4).contains("z-") &&
          !frozen.value(4).contains("x-") && laws.value("Pair").laws == cycle &&
          laws.value("Pair").rampEnds.value(4) == 6);
    auto &glide = entries[4].params;
    const auto constant = glide;
    glide.remove("friction_coefficient");
    glide["friction_pressures"] = "0 1200";
    glide["friction_coefficients"] = "0.05 0.1";
    entries[2].params["_cae_force_ramp"] = true;
    project(reverse);
    const auto tables = laws.value("Pair");
    CHECK(errors.empty() && tables.previousPressureLaws.size() == 2 &&
          tables.previousPressureLaws.value(4) == frozen.value(4) &&
          tables.previousPressureLaws.value(6).contains("(z-0)/1200") &&
          tables.laws.value(4).contains("(x-0)/1200") && tables.laws.value(6) == cycle.value(0));
    auto repeated = stages;
    repeated.application_profile_id = "hc_moose-opt";
    repeated.displacements = "disp_x disp_y disp_z";
    repeated.mesh_path = "bar.msh";
    repeated.mesh_snapshot.mesh_dim = 3;
    int tag = 0;
    for (auto name : {"Base", "Left", "Right"})
      repeated.mesh_snapshot.groups.append({name, 2, {++tag}, 1, 4, {}});
    repeated.entries = entries;
    repeated.entries.last().params["secondary"] = "Left Right";
    repeated.entries << ProjectModelEntry{"Field", {}, "Field", "Outputs", {},
                                           {{"output_exodus", true}}};
    const auto generated = InputWorkflow::preview(repeated, {}, {});
    if (!generated.errors.empty())
      qCritical() << generated.errors;
    CHECK(generated.errors.empty() && generated.text.count("type = GmpContactUnion") == 1 &&
          generated.text.contains("included_boundaries = 'Left Right'") &&
          generated.text.contains("pressure_snapshots = '4 6'") &&
          generated.text.contains("(now-6)/3") && generated.text.contains("(z-0)/1200") &&
          !generated.text.contains("ParsedGenerateSideset"));
    repeated.entries[1].params.remove("_cae_force_ramp");
    repeated.entries[2].params.remove("_cae_force_ramp");
    const auto instant = InputWorkflow::preview(repeated, generated.text, {});
    CHECK(instant.errors.empty() && !instant.text.contains("GmpContact") &&
          instant.text.count("type = ParsedGenerateSideset") == 1);
    qInfo("E05BD PASS consecutive pressure snapshots, distributed union and instantaneous reset");
    glide = constant;
    entries[1].params["_cae_force_ramp"] = false;
    entries[2].params["_cae_force_ramp"] = true;
    project(reverse);
    CHECK(errors.empty() && laws.value("Pair").rampEnds.size() == 1 &&
          laws.value("Pair").rampEnds.value(6) == 9 && laws.value("Pair").laws == cycle);
    entries[2].params["_cae_force_ramp"] = false;
    CHECK(laws.value("Pair").previousPressureLaws.empty());
    qInfo("E05BA PASS immediate and ramp into pressure table");
    qInfo("E05BC PASS saved pressure for table to constant and consecutive table ramps");
    project({{"contact_property_id", "Steel"}});
    CHECK(errors.empty() && laws.empty());
    for (auto change : QList<QVariantMap>{{{"_active", false}}, {{"secondary", "Right"}},
                                         {{"contact_property_id", "Missing"}}}) {
      project(change);
      CHECK(!errors.empty() && laws.empty());
    }
    entries[0].params["_cae_switch"] = false;
    project(reverse);
    CHECK(!errors.empty() && laws.empty());
    entries[0].params["_cae_disabled"] = true;
    entries[2].params["_cae_disabled"] = true;
    project(reverse);
    CHECK(errors.empty() && laws.empty());
    qInfo("E05AZ PASS pressure to constant and back, inactive, geometry, missing property, opt-out and single step");
  }
  auto frozen = history::stepTimes(timeline);
  auto ranges = history::fieldSteps(frozen.toUtf8(), {0, 1, 2, 3, 4, 5, 6});
  CHECK(ranges.size() == 3 && ranges[0].has(2) && ranges[1].has(2) &&
        ranges[1].first == 2 && ranges[1].offset == 0 && ranges[2].last == 6);
  auto sparse = history::fieldSteps(frozen.toUtf8(), {1, 5, 6});
  CHECK(sparse.size() == 2 && sparse[0].offset == 1 && sparse[1].name == "C" &&
        sparse[1].offset == 1);
  CHECK(history::fieldSteps(frozen.toUtf8(), {0, 1, 1}).isEmpty() &&
        history::fieldSteps(frozen.toUtf8(), {0, 7}).isEmpty() &&
        history::fieldSteps("invalid", {0, 2}).isEmpty());
  {
    xy::Series a, b, out;
    a.timeAxis = b.timeAxis = true;
    a.timeUnit = b.timeUnit = "ms";
    a.points = {{0, 0}, {1, 1}, {3, 9}};
    b.points = {{1, 4}, {2, 6}, {4, 10}};
    QMap<QString, xy::Series> data{{"a", a}, {"b", b}, {"k\\\"", a}};
    auto eval = [&](QString expr) {
      return xy::evaluate(expr, data, out).isEmpty();
    };
    CHECK(eval(R"(combine("a","b"))"));
    CHECK((out.points ==
           QList<QPointF>{{0, 4}, {1, 4}, {5, 6}, {9, 8}, {9, 10}}));
    CHECK(out.timeUnit == "ms");
    CHECK(!out.timeAxis && out.nearest(3.65) == 4 && out.nearest(2.5) == 2);
    CHECK((out.sampleTimes == QList<double>{0, 1, 2, 3, 4}));
    data.insert("curve", out);
    CHECK(eval(R"(-"curve" * 2 + 1e-1)") && out.nearest(4) == 4 &&
          out.points[4] == QPointF(9, -19.9));
    CHECK(eval(R"(integrate("a"))") && out.timeAxis &&
          out.points[2].y() == 10.5);
    CHECK(eval(R"(differentiate("a"))") && out.points[0].y() == 0 &&
          out.points[1].y() == 2 && out.points[2].y() == 6);
    CHECK(eval(R"(avg("a","b"))") && out.points[2] == QPointF(2, 5.5));
    CHECK(eval(R"(maxEnvelope("a","b",7))") && out.points[2].y() == 7);
    CHECK(eval(R"(minEnvelope("a","b",7))") && out.points[3].y() == 7);
    CHECK(eval(R"(currentRng(-"a"))") && out.points[2].y() == 9);
    CHECK(eval(R"(rng("a","b"))") && out.points[3].y() == 1);
    CHECK(eval(R"(srss("a","a","a","a"))") && out.points[2].y() == 18);
    CHECK(eval(R"(vectorMagnitude("a","a","a"))") &&
          std::abs(out.points[1].y() - std::sqrt(3.)) < 1e-13);
    CHECK(eval(R"(sqrt(power("a",2)))") && out.points == a.points);
    CHECK(eval(R"(append("a","b"))") && !out.timed() && out.points.size() == 6);
    CHECK(eval(R"(swap("a"))") && out.timed() &&
          out.points[2] == QPointF(9, 3));
    CHECK(eval(xy::quoteName("k\\\"")) && out.points == a.points);
    data["tmp"] = a;
    data["tmp"].temporary = true;
    for (auto text : {"\"tmp\"", "combine()", "combine(\"a\")", "\"a\" / 0",
                      "\"a\" / \"a\"", "foo(\"a\")", "\"a\"+", "1e400 * \"a\"",
                      "log(\"a\")", "sqrt(-\"b\")", "1", "\"a\" + \"curve\"",
                      "\"missing\"", "\"a\".clear()"})
      CHECK(!eval(text) && out.points == a.points);
    CHECK(!eval(QString(90, '-') + "\"a\""));
    CHECK(data["a"].points == a.points && data["b"].points == b.points);
    qInfo("E06I PASS union, interpolation, constant endpoints, cyclic timing, "
          "parser, calculus, envelopes and atomic rejection");
  }
  {
    xy::Series q, c, line, loop, out;
    q.timeAxis = true;
    q.points = {{0, 0}, {1, 1}, {3, 9}};
    c.points = {{0, 0}, {1, 1}, {3, 27}};
    line.points = {{0, 5}, {1, 3}, {2, 1}, {3, 3},
                   {4, 5}, {5, 7}, {6, 9}, {7, 7}};
    loop.points = {{1, 0}, {2, 1}, {1, 2}};
    loop.sampleTimes = {0, 1, 2};
    QMap<QString, xy::Series> data{
        {"q", q}, {"c", c}, {"line", line}, {"loop", loop}};
    auto eval = [&](QString e) { return xy::evaluate(e, data, out).isEmpty(); };
    auto near = [](double a, double b) { return std::abs(a - b) < 1.e-10; };
    CHECK(eval(R"(fit("q"))") && out.points.size() == 2 &&
          near(out.points[0].y(), -6. / 7) &&
          near(out.points.last().y(), 60. / 7));
    CHECK(eval(R"(fit("q",typeOfFit=SPLINE_INTERPOLATION))") &&
          out.points.size() == 100 && near(out.points[33].y(), 1));
    CHECK(eval(R"(fit("q",SPLINE_INTERPOLATION,7))") &&
          near(out.points[1].y(), .3125));
    CHECK(eval(R"(interpolate("q",-1))") && out.timeAxis &&
          out.points.size() == 4 && near(out.points[2].y(), 4));
    CHECK(eval(R"(interpolate("q",xIncrement=1/2, interpolation=LINEAR))") &&
          out.points.size() == 7 && near(out.points[4].y(), 5));
    CHECK(
        eval(R"(interpolate("c",0.5,CUBIC_SPLINE,startslope=0,endslope=27))"));
    for (auto v : out.points)
      CHECK(near(v.y(), std::pow(v.x(), 3)));
    CHECK(eval(R"(linearize("line",CONSTANT))") && out.points.size() == 2 &&
          near(out.points[0].y(), 34. / 7) &&
          near(out.points.last().y(), 34. / 7));
    CHECK(eval(R"(linearize("line",LINEAR))") &&
          near(out.points[0].y(), 67. / 49) &&
          near(out.points[1].y(), 409. / 49));
    CHECK(eval(R"(smooth("line"))") && near(out.points[0].y(), 3) &&
          near(out.points[2].y(), 3.4));
    CHECK(eval(R"(smooth2("loop"))") && out.sampleTimes == loop.sampleTimes &&
          near(out.points[2].y(), 1.6875));
    CHECK(eval(R"(truncate("q",2,startX=.5))") && out.points.size() == 3 &&
          near(out.points[0].y(), .5) && near(out.points.last().y(), 5));
    CHECK(eval(R"(truncate("q",2,truncOrder=1))") && out.points.size() == 2);
    CHECK(eval(R"(truncate("q",.5,truncOrder=3))") &&
          near(out.points.last().y(), .3125));
    CHECK(eval(R"(truncate("q",1.001))") && out.points.size() == 2);
    CHECK(eval(R"(smooth(interpolate("q"),1))") &&
          near(out.points[1].y(), 5. / 3));
    const auto before = out.points;
    for (QString e :
         {R"(truncate("q",1,startX=2))", R"(truncate("q",1,truncOrder=5))",
          R"(fit("c",numFitPoints=3,numFitPoints=4))",
          R"(fit("q",numFitPoints=1))", R"(interpolate("q",1e-10))",
          R"(linearize("q",LINEAR))", R"(linearize("line",INVALID))",
          R"(smooth("q",.1))", R"(smooth2("q",-1))", R"(fit("loop"))",
          R"(fit("q",typeOfFit=BAD))", R"(smooth("q",factor=1))",
          R"(smooth("q","q"))"})
      CHECK(!eval(e) && out.points == before);
    qInfo("E06J PASS least squares, natural and clamped splines, resampling, "
          "moments, smoothing, truncation, 13 atomic rejections");
  }
  {
    xy::Series wave, sparse, out, mixed;
    const double pi = std::acos(-1.);
    wave.timeAxis = true;
    mixed.timeAxis = true;
    for (int i = 0; i <= 1024; ++i) {
      wave.points.append(QPointF(i, std::sin(pi * i / 4)));
      mixed.points.append(
          QPointF(i, std::sin(pi * i / 32) + .4 * std::sin(15 * pi * i / 32)));
    }
    sparse.points = {{0, 0}, {1, 1}, {3, 2}};
    sparse.sampleTimes = {0, 2, 6};
    const QMap<QString, xy::Series> repo{
        {"X", wave}, {"data", sparse}, {"M", mixed}};
    auto run = [&](QString e) { return xy::evaluate(e, repo, out).isEmpty(); };
    auto close = [](double a, double b) { return std::abs(a - b) < 1.e-9; };
    // At cutoff the forward/reverse pair has the squared single-pass gain.
    QMap<QString, double> gains{
        {R"(butterworthFilter("X",.125))", .5},
        {R"(butterworthFilter("X",.125,filterOrder=8))", .5},
        {R"(sineButterworthFilter("X",.125))", .5},
        {R"(chebyshev1Filter("X",.125,.5))", .8},
        {R"(chebyshev2Filter("X",.125,.25))", .0625},
        {R"(saeGeneralFilter("X",.125))", .5}};
    for (auto expr : gains.keys()) {
      CHECK(run(expr) && out.timeAxis && out.points.size() == 1025);
      for (int i = 480; i < 544; ++i)
        CHECK(close(out.points[i].y(), wave.points[i].y() * gains[expr]));
    }
    for (auto pair : QList<QPair<int, int>>{
             {60, 100}, {100, 165}, {180, 300}, {600, 1000}, {1000, 1650}}) {
      CHECK(run(QString(R"(sae%1Filter("X",timeScaleFactor=.125/%2))")
                    .arg(pair.first)
                    .arg(pair.second)));
      CHECK(close(out.points[514].y(), .5));
    }
    CHECK(run(R"(butterworthFilter("X",.125,backwardPass=False))"));
    auto causal = out.points;
    CHECK(close(causal[512].y(), -std::sqrt(.5)));
    CHECK(
        run(R"(butterworthFilter("X",.125,endCondition=MIRROR,backwardPass=False))") &&
        out.points == causal);
    for (QString mode :
         {"ZERO", "CONSTANT", "MIRROR", "REVERSE_MIRROR", "TANGENTIAL"}) {
      CHECK(run(
          QString(
              R"(butterworthFilter("X"*0+2,.125,startCondition=%1,endCondition=%1))")
              .arg(mode)));
      CHECK(close(out.points[0].y(), 2) == (mode != "ZERO"));
      CHECK(close(out.points[1024].y(), 2) == (mode != "ZERO"));
    }
    CHECK(run(R"(butterworthFilter("data",.125,interpolation=LINEAR))"));
    CHECK((out.sampleTimes == QList<double>{0, 2, 4, 6}) &&
          out.points[2].x() == 2);
    CHECK(
        run(R"(sineButterworthFilter("data",.125,samplingFrequency=1,interpolation=CUBIC_SPLINE,endslope=1))") &&
        out.points.size() == 7);
    CHECK(run(R"(decimateFilter("M",4))") && out.points.size() == 257 &&
          out.points.last().x() == 1024);
    for (int i = 64; i < 192; ++i)
      CHECK(std::abs(out.points[i].y() - std::sin(pi * i / 8)) < .001);
    auto before = out.points;
    for (QString expr :
         {R"(decimateFilter("M",1))", R"(decimateFilter("M",2.5))",
          R"(decimateFilter("M",2,1))", R"(butterworthFilter("X",.5))",
          R"(butterworthFilter("X"))", R"(butterworthFilter("X",.1,3))",
          R"(butterworthFilter("X",.1,backwardPass=Maybe))",
          R"(butterworthFilter("X",.1,startCondition=BAD))",
          R"(sae60Filter("X",0))", R"(saeGeneralFilter("X",.1,filterOrder=8))",
          R"(chebyshev1Filter("X",.1,0))", R"(chebyshev2Filter("X",.1,1))",
          R"(sineButterworthFilter("X",.1,samplingFrequency=1e12))"})
      CHECK(!run(expr) && out.points == before);
    qInfo("E06K PASS 11 filters, cutoff gains, forward phase, five boundaries, "
          "irregular grids, alias rejection and 13 atomic failures");
  }
  {
    using Form = history::NumericForm;
    auto close = [](double a, double b) { return std::abs(a - b) < 1.e-10; };
    Form form;
    CHECK(form.mode == Form::Real && form.value({-3, 4}) == -3);
    form.mode = Form::AtAngle;
    for (auto pair : QList<QPair<double, double>>{{0, 3},
                                                  {90, -4},
                                                  {-90, 4},
                                                  {180, -3},
                                                  {270, 4},
                                                  {45, -std::sqrt(.5)}}) {
      form.angle = pair.first;
      CHECK(close(form.value({3, 4}), pair.second));
    }
    form.mode = Form::Phase;
    CHECK(close(form.value({0, -4}), -90) && close(form.value({-1, 1}), 135) &&
          close(form.value({-1, -1}), -135) && form.value({0, 0}) == 0);
    CHECK(form.axis("U1", "mm").contains("°") &&
          !form.axis("U1", "mm").contains("mm"));
    for (auto mode : {Form::Magnitude, Form::Maximum, Form::AbsMaximum,
                      Form::Minimum, Form::Imaginary}) {
      form.mode = mode;
      CHECK(form.value({-3, -4}) == (mode == Form::Minimum     ? -5
                                     : mode == Form::Imaginary ? -4
                                                               : 5));
    }
    for (QString header :
         {"frequency,U.real", "time,U.imag", "time,U,U.real,U.imag",
          "frequency,U.real,U.real,U.imag", "time,.real,.imag", "time,A,A",
          "freq,A"}) {
      CHECK(!history::Columns(header.split(',')).error.isEmpty());
    }
    {
      QTemporaryFile file;
      CHECK(file.open());
      file.write("time,force\n");
      for (int i = 0; i < 10000; ++i)
        file.write(QByteArray::number(i) + "," + QByteArray::number(2 * i) +
                   "\n");
      file.close();
      history::Reader reader(file.fileName(), "force");
      const auto plot = reader.plot({0, 5001, 5001.5, 9999, 11000});
      CHECK(plot.size() < 3000 && reader.frameSamples.size() == 3 &&
            reader.frameSamples.value(1) == QPointF(5001, 10002) &&
            !reader.frameSamples.contains(2) &&
            !reader.frameSamples.contains(4));
      history::Reader repeated(file.fileName(), "force");
      CHECK(!repeated.plot({0, 1, 1, 2}).empty() &&
            repeated.frameSamples.empty());
      qInfo("E05AN PASS exact frame history under decimation and missing "
            "samples");
    }
    history::Columns schema({"frequency", "X.imag", "Y", "X.real"});
    CHECK(schema.error.isEmpty() && schema.frequency() &&
          schema.paired.contains("X") && schema.names.size() == 2);
    auto read = [](QByteArray csv, QString field, bool paired, QString axis) {
      QTemporaryFile file;
      if (!file.open() || file.write(csv) != csv.size() || !file.flush())
        return QList<QPointF>();
      file.close();
      return history::Reader(file.fileName(), field, axis, paired,
                             {Form::Magnitude, 0})
          .plot();
    };
    auto csv = QByteArray("frequency,X.imag,Y,X.real\n2,-4,-5,3\n4,0,-3,1\n");
    CHECK(
        (read(csv, "X", true, "frequency") == QList<QPointF>{{2, 5}, {4, 1}}));
    CHECK((read(csv, "Y", false, "frequency") ==
           QList<QPointF>{{2, -5}, {4, -3}}));
    CHECK((read("time,A\n1,-1\n2,-2\n", "A", false, "time") ==
           QList<QPointF>{{1, -1}, {2, -2}}));
    for (auto tail :
         {"5,,2,3\n", "5,1,2,nan\n", "4,1,2,2\n", "6,inf,1,1\n", "5,1,2\n"})
      CHECK(read(csv + tail, "X", true, "frequency").isEmpty());
    qInfo("E06L PASS eight numeric forms, quadrant signs, paired columns, "
          "real-only values, five invalid tails and seven malformed headers");
  }
  {
    animation::Sequence seq;
    animation::Options options;
    options.scaleFrames = 5;
    CHECK(seq.prepareScale(options));
    for (bool full : {false, true}) {
      for (int i = 0; i <= 4; ++i) {
        seq.index = i;
        auto a = seq.angle(full);
        CHECK(a == (full ? -180. + 90 * i : 45. * i));
        history::NumericForm form{history::NumericForm::AtAngle, a};
        double r = a * std::acos(-1.) / 180.;
        CHECK(std::abs(form.value({3, 4}) -
                       (3 * std::cos(r) - 4 * std::sin(r))) < 1e-12);
      }
    }
    qInfo("E06M PASS half/full cycles, ten phase projections");
  }
  {
    using namespace tensor;
    const double c = std::sqrt(.5);
    const Basis plate{{{c, c, 0}, {-c, c, 0}, {0, 0, 1}}};
    const auto strain = rotate({0, 0, 0, 8, 0, 0}, globalAxes, plate, true);
    CHECK(std::abs(strain[0] - 4) < 1.e-12 &&
          std::abs(strain[1] + 4) < 1.e-12 && std::abs(strain[3]) < 1.e-12);
    const auto stress =
        rotate({14, 4, 4, 0, 0, 0}, {{{0, 1, 0}, {-1, 0, 0}, {0, 0, 1}}}, plate,
               false);
    CHECK(std::abs(stress[0] - 9) < 1.e-12 && std::abs(stress[3] - 5) < 1.e-12);
    Spatial space{System::Cylindrical, {0, 0, 0}, globalAxes, false};
    bool axis = false;
    auto delta = angularDelta(space, {-1, .01, 0}, {0, -.02, 3}, axis);
    CHECK(!axis && std::abs(delta[1] - 2 * std::atan(.01)) < 1.e-12 &&
          delta[2] == 3);
    space.system = System::Spherical;
    auto pole = polar(space, {0, 0, -2}, axis);
    CHECK(axis && pole[0] == 2 && pole[1] == 0 &&
          pole[2] == -std::acos(-1.) / 2);
    qInfo("E06AQ PASS rotated engineering shear, local stress, branch cut and "
          "spherical pole");
  }
  {
    using Form = history::NumericForm;
    animation::Sequence sequence;
    animation::Options opts;
    opts.scaleFrames = 9;
    CHECK(sequence.prepareScale(opts));
    for (bool full : {false, true}) {
      for (int k = 0; k <= 8; ++k) {
        sequence.index = k;
        const double theta = sequence.angle(full);
        const double rad = theta * std::acos(-1.) / 180.;
        const double c = std::cos(rad), s = std::sin(rad);
        const double q = resultValue::complexInvariant({5, 2, 2}, {0, 4}, 0,
                                                       {Form::AtAngle, theta});
        CHECK(std::abs(q - std::sqrt(9 * c * c + 16 * s * s + 12 * c * s)) <
              1.e-10);
        CHECK(std::abs(Form{Form::AtAngle, theta}.value({8, 6}) -
                       (8 * c - 6 * s)) < 1.e-10);
      }
    }
    qInfo("E06AP PASS 18 harmonic projections of Mises and signed shear");
  }
  {
    using namespace resultValue;
    using Form = history::NumericForm;
    // Orthogonal normal stresses separate invariant magnitude, a phase
    // projection and the extrema of the physical sinusoid.
    const Tensor a{3}, b{0, 4};
    for (int i : {-1, 0}) {
      CHECK(complexInvariant(a, b, i, {Form::Real}) == 3.);
      CHECK(complexInvariant(a, b, i, {Form::Imaginary}) == 4.);
      CHECK(complexInvariant(a, b, i, {Form::Magnitude}) == 5.);
      CHECK(std::isnan(complexInvariant(a, b, i, {Form::Phase})));
      CHECK(std::abs(complexInvariant(a, b, i, {Form::AtAngle, 45.}) -
                     std::sqrt(i < 0 ? 12.5 : 18.5)) < 1e-10);
      const double d = i < 0 ? 7 : std::sqrt(193.);
      for (auto mode : {Form::Maximum, Form::Minimum, Form::AbsMaximum})
        CHECK(std::abs(complexInvariant(a, b, i, {mode}) -
                       std::sqrt((25 + (mode == Form::Minimum ? -d : d)) / 2)) <
              1e-10);
    }
    for (int i = 0; i < 7; ++i) {
      const Tensor x{2, -4, 1, 4, 0, 0}, y{1, -2, .5, 2, 0, 0};
      CHECK(std::abs(complexInvariant(x, y, i, {Form::AtAngle, -90}) -
                     invariant(y, i)) < 1e-10);
      const double peak =
          std::max(std::abs(invariant(x, i)),
                   std::abs(invariant({-2, 4, -1, -4, 0, 0}, i)));
      CHECK(std::abs(complexInvariant(x, y, i, {Form::AbsMaximum}) -
                     std::hypot(1., .5) * peak) < 1e-9);
    }
    qInfo(
        "E06AO PASS complex forms, vector, seven invariants, non-grid extrema");
  }
  {
    using namespace resultValue;
    // Principal values +4, +1, -6. Construction includes shear and a
    // nonzero mean. Check conventional signs and large/small unit scales.
    for (double f : {1., 1.e140, 1.e-140}) {
      Tensor t{2 * f, -4 * f, f, 4 * f, 0, 0};
      const double expected[] = {
          std::sqrt(79.), 10., 1. / 3., std::cbrt(-442.), 4., 1., -6.};
      for (int i = 0; i < 7; ++i)
        CHECK(std::abs(invariant(t, i) / f - expected[i]) < 1.e-10);
    }
    for (int i = 0; i < 7; ++i) {
      CHECK(invariant({}, i) == 0.);
      CHECK(invariant({3, 3, 3, 0, 0, 0}, i) == (i == 2   ? -3.
                                                 : i >= 4 ? 3.
                                                          : 0.));
    }
    CHECK(invariant({2, 8, 2, 0, 0, 0}, 5) == 2 &&
          invariant({2, 8, 2, 0, 0, 0}, 4) == 8);
    qInfo("E06AN PASS seven tensor invariants, hydrostatic, zero and three "
          "scales");
  }
  {
    animation::Sequence clock;
    animation::Options options;
    options.byTime = true;
    const std::vector<double> sec{0, 1, 3}, ms{0, 500, 3000}, min{0, 1},
        hr{0, .025};
    CHECK(clock.prepare(options, {{&sec},
                                  {&ms, history::timeScale("ms")},
                                  {&min, history::timeScale("min")},
                                  {&hr, history::timeScale("h")}}));
    CHECK(clock.last == 180 && clock.step == .5 && clock.endTime == 90);
    clock.index = 3;
    CHECK(clock.frame(ms, true, .001) == 1);
    clock.index = 4;
    CHECK(clock.frame(ms, true, .001) == 2 && clock.frame(sec, true) == 1);
    clock.index = 61;
    CHECK(clock.frame(min, true, 60) == 1 && clock.frame(hr, true, 3600) == 0);
    CHECK(!clock.prepare(options, {{&hr, 0.}}));
    CHECK(!clock.prepare(options, {{&ms, std::numeric_limits<double>::max()}}));
    options.byTime = false;
    CHECK(clock.prepare(options, {{&ms, .001}, {&hr, 3600}}) &&
          clock.last == 2);
    qInfo("E07AB PASS seconds, milliseconds, minutes, hours, nearest frames, "
          "invalid scales and independent frame mode");
  }
  {
    xy::Series samples;
    samples.points = {{0, 0}, {1, 5}, {3, 4}};
    CHECK(samples.nearest(1.) == -1);
    samples.timeAxis = true;
    CHECK(samples.nearest(-1) == 0 && samples.nearest(1) == 1 &&
          samples.nearest(1.9) == 1 && samples.nearest(2) == 1 &&
          samples.nearest(2.1) == 2 && samples.nearest(4) == 2);
    CHECK(!samples.read(2, 0, 1, [](int, int) { return QString("1"); })
               .isEmpty() &&
          samples.points.size() == 3);
    qInfo("E06H PASS nearest saved samples, endpoints, earlier tie, rejected "
          "duplicate and static XY");
    using namespace animation;
    Options o;
    Sequence movie;
    const std::vector<double> slow{0, 1, 2, 3, 4, 5, 6},
        fast{0, .25, .5, .75, 1};
    CHECK(!o.fullCycle && movie.prepareScale(o) && movie.last == 6);
    for (int i = 0; i <= movie.last; ++i) {
      movie.index = i;
      CHECK(std::abs(movie.factor(false) - i / 6.) < 1.e-14);
      CHECK(std::abs(movie.factor(true) - (i - 3) / 3.) < 1.e-14);
    }
    Options scale;
    scale.scaleFrames = 1;
    CHECK(!movie.prepareScale(scale));
    scale.scaleFrames = 4;
    scale.mode = Mode::Backward;
    CHECK(movie.prepareScale(scale) && movie.index == 3 &&
          movie.factor(true) == 1.);
    CHECK(movie.advance(scale.mode) && movie.index == 2);
    CHECK(std::abs(movie.factor(true) - 1. / 3.) < 1.e-14);
    qInfo("E06G PASS scale factor endpoints, seven frames, reverse and invalid "
          "counts");
    CHECK(movie.prepare(o, {&slow, &fast}) && movie.last == 6);
    movie.index = 6;
    CHECK(movie.frame(fast, false) == 4);
    CHECK(movie.advance(Mode::Loop) && movie.index == 0);
    CHECK(movie.advance(Mode::Backward) && movie.index == 6);
    CHECK(movie.advance(Mode::Swing) && movie.index == 5);
    CHECK(!movie.advance(Mode::Once) && movie.index == 6);
    o.byTime = true;
    CHECK(movie.prepare(o, {&slow, &fast}) && movie.last == 24);
    movie.index = 2;
    CHECK(movie.frame(slow, true) == 0 && movie.frame(fast, true) == 2);
    o.minimum = .25;
    o.maximum = 1.1;
    o.increment = .25;
    CHECK(movie.prepare(o, {&slow, &fast}) && movie.last == 4 &&
          movie.time(4) == 1.1);
    CHECK(movie.atTime(1.08) == 4 && movie.atTime(.88) == 3);
    movie.index = 4;
    CHECK(movie.frame(slow, true) == 1 && movie.frame(fast, true) == 4);
    o.increment = 0;
    CHECK(!movie.prepare(o, {&slow, &fast}));
    o.increment = 1.e-20;
    CHECK(!movie.prepare(o, {&slow, &fast}));
    o.increment = .25;
    o.minimum = 1.2;
    CHECK(!movie.prepare(o, {&slow, &fast}));
    o.minimum = 0;
    const std::vector<double> bad{0, 1, 1};
    CHECK(!movie.prepare(o, {&slow, &bad}));
    qInfo("E06E PASS frame/time synchronization, clipped last increment, four "
          "modes and invalid bounds");
  }
  {
    history::ActiveFrames f(frozen.toUtf8(), {0, 1, 2, 3, 4, 5, 6});
    std::vector<int> ids;
    std::vector<double> times;
    CHECK(f.steps.size() == 3 && f.project(ids, times) && ids.size() == 7);
    f.steps[0].enabled.fill(false);
    CHECK(f.steps[1].active(2) && f.project(ids, times) && ids.front() == 2);
    f.duplicates();
    CHECK(!f.steps[1].active(2) && f.project(ids, times) && ids.front() == 3);
    CHECK(f.filter(false, false, 0, 6, 2) && f.project(ids, times) &&
          ids == std::vector<int>({0, 2, 4, 6}));
    CHECK(f.filter(true, true, 1, 5, 1) && f.project(ids, times) &&
          ids == std::vector<int>({2, 4}));
    CHECK(!f.filter(false, false, 0, 6, 0) &&
          !f.filter(false, false, 0, 6, 1.5));
    CHECK(!f.period(1, 0) && f.period(1, 4) && f.project(ids, times) &&
          times == std::vector<double>({2, 6}));
    CHECK(f.samples.at(4) == 4 && f.steps.at(2).start == 6);
    f.resetPeriods();
    CHECK(f.project(ids, times) && times.back() == 4);
    CHECK(f.filter(false, false, 8, 9, 1) && !f.project(ids, times));
    history::ActiveFrames raw({}, {0, .25, .5, .75, 1});
    CHECK(raw.filter(false, true, .25, 1, .5) && raw.project(ids, times) &&
          ids == std::vector<int>({1, 3}));
    history::ActiveFrames decimal({}, {0, .1, .2, .1 + .2});
    CHECK(decimal.filter(false, true, .1, .3, .1) &&
          decimal.project(ids, times) && ids == std::vector<int>({1, 2, 3}));
    qInfo("E06F PASS shared boundary selection, period, active subset, time "
          "and global increment");
  }
  {
    using Frames = history::ActiveFrames;
    QByteArray mixed =
        R"([{"name":"Modes","begin":0,"end":3.5,"domain":"modal","base_state":true,"frequencies":[null,10,20,20],"modes":[0,1,2,3]},{"name":"Sweep","begin":3.5,"end":6.5,"domain":"frequency","frequencies":[10,20,30]},{"name":"Riks","begin":6.5,"end":9,"domain":"arc","arc_lengths":[0,0.25,0.8],"load_factors":[0,0.7,0.45]}])";
    const std::vector<double> keys{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    Frames f(mixed, keys);
    CHECK(f.error.isEmpty() && f.steps.size() == 3 && f.hasNonTime());
    CHECK(!f.period(0, 1) && !f.period(1, 1) &&
          f.steps[1].periodLabel() == "-");
    CHECK(!f.period(2, 0) && f.period(2, 1.6) &&
          f.steps[2].coordinate(8) == .5 &&
          f.steps[2].domain.secondary[2] == .45);
    std::vector<int> ids;
    std::vector<double> axis;
    f.excludeBases();
    CHECK(f.project(ids, axis) && ids.front() == 1 && ids.size() == 9);
    CHECK(f.filter(false, Frames::FrequencyValue, 10, 30, 10) &&
          f.project(ids, axis) && ids == std::vector<int>({1, 2, 3, 4, 5, 6}));
    CHECK(f.filter(true, Frames::FrequencyValue, 20, 20, 1) &&
          f.project(ids, axis) && ids == std::vector<int>({2, 3, 5}));
    CHECK(f.filter(false, Frames::TimeValue, 0, 9, 1) && !f.project(ids, axis));
    f.resetPeriods();
    CHECK(f.steps[2].coordinate(8) == .25);
    for (auto bad : {QByteArray(mixed).replace("0.25", "0.9"),
                     QByteArray(mixed).replace("null", "0"),
                     QByteArray(mixed).replace("10,20,30", "10,20"),
                     QByteArray(mixed).replace("1,2,3", "1,1,3"),
                     QByteArray(mixed).replace("modal", "other"),
                     QByteArray(mixed).replace("3.5", "3")}) {
      Frames broken(bad, keys);
      CHECK(!broken.error.isEmpty() && broken.project(ids, axis) &&
            axis == keys);
    }
    qInfo("E06N PASS repeated frequency, base state, arc length, descending "
          "LPF, six invalid metadata cases");
  }
  {
    QByteArray data =
        R"([{"name":"Load","begin":0,"end":2.5,"frame_times":[0,0.5,1],"start_time":0,"period":1},{"name":"Release","begin":2.5,"end":5.5,"frame_times":[0,0.25,1],"start_time":1,"period":1}])";
    history::ActiveFrames f(data, {0, 1, 2, 3, 4, 5});
    std::vector<int> ids;
    std::vector<double> times;
    CHECK(f.annotated && f.project(ids, times) &&
          times == std::vector<double>({0, .5, 1, 1, 1.25, 2}));
    f.duplicates();
    CHECK(f.project(ids, times) && ids == std::vector<int>({0, 1, 2, 4, 5}));
    CHECK(f.period(0, 2) && f.project(ids, times) &&
          times == std::vector<double>({0, 1, 2, 2.25, 3}));
    history::ActiveFrames broken(data.replace("0,0.25,1", "0,0.25"),
                                 {0, 1, 2, 3, 4, 5});
    CHECK(!broken.annotated);
    qInfo("E06O PASS distinct time boundaries, duplicate filtering, period "
          "scaling, incomplete coordinates");
  }
  // Addresses use a zero-based analysis step followed by its local frame.
  CHECK(history::linkedFrame(ranges, {1, 1}) == 3);
  CHECK(history::linkedFrame(sparse, {2, 1}) == 1);
  CHECK(history::linkedFrame(sparse, {1, 1}) == -1);
  CHECK(history::linkedFrame(sparse, {2, 0}) == -1);
  CHECK(history::linkedFrame(sparse, {2, 3}) == -1);
  CHECK(history::linkedFrame(ranges, {1, 0}) == 2);
  CHECK(history::linkedFrame(ranges, {0, 2}) == 2);
  qInfo("E06D PASS step ordinal, shared base, sparse frames and absent steps");
  qInfo("E06C PASS shared base, sparse output, missing metadata, inconsistent "
        "times");
  timeline[1].second["_cae_disabled"] = true;
  auto active =
      QJsonDocument::fromJson(history::stepTimes(timeline).toUtf8()).array();
  CHECK(active.size() == 2 && active.at(1).toObject()["name"] == "C" &&
        active.at(1).toObject()["begin"] == 2 &&
        active.at(1).toObject()["end"] == 4);
  CHECK(QJsonDocument::fromJson(frozen.toUtf8())
            .array()
            .last()
            .toObject()["end"] == 6);
  timeline.front().second["_cae_join"] = false;
  CHECK(history::stepTimes(timeline).isEmpty());
  history::TimeWindow window{2000, 4000, history::timeScale("ms"), true};
  CHECK(window.contains(2000) && window.contains(4000) &&
        !window.contains(4010) && window.time(3000) == 1 &&
        history::timeScale("frames") == 0);
  qInfo("E06B PASS snapshot, suppressed step, mixed-unit local time");
  // Executable three-step case using the same TET4 mesh and HC materials.
  auto bar = stages;
  bar.displacements = model.displacements;
  bar.mesh_path = "bar.msh";
  for (auto &step : bar.entries) {
    step.params["solve_type"] = "PJFNK";
    step.params["nl_abs_tol"] = "1e-6";
    step.params["nl_rel_tol"] = "1e-10";
    step.params["petsc_options_iname"] = "-pc_type";
    step.params["petsc_options_value"] = "lu";
  }
  for (auto edit : ThermalPrism::recipe()) {
    if (QStringList{"Materials", "BC", "Variables", "Physics", "Outputs"}
            .contains(edit.kind)) {
      if (edit.kind == "Materials") {
        edit.params.remove("region_section");
        edit.params["block"] = "concrete";
      }
      bar.entries << ProjectModelEntry{edit.name, {}, edit.name,
                                       edit.kind, {}, edit.params};
    }
  }
  bar.entries
      << ProjectModelEntry{"R",
                           {},
                           "Axial",
                           "Functions",
                           {},
                           {{"type", "PiecewiseLinear"},
                            {"x", "0 2"},
                            {"y", "0 0.0004"},
                            {"_cae_time", "step"}}}
      << ProjectModelEntry{
             "P",
             {},
             "tip",
             "BC",
             {},
             {{"_cae_start", "A"},
              {"type", "FunctionDirichletBC"},
              {"function", "Axial"},
              {"boundary", "right"},
              {"variable", "disp_x"},
              {"_cae_updates",
               R"({"B":{"type":"DirichletBC","function":null,"value":"0.0001"},"C":{"_active":false}})"}}};
  auto job = InputWorkflow::preview(bar, {}, {});
  auto jobFields = parse(job.text);
  CHECK(job.errors.isEmpty() && jobFields["Executioner/end_time"] == "6" &&
        jobFields["BCs/gmp_load_2/function"] == "gmp_curve_1" &&
        jobFields["BCs/gmp_load_3/value"] == "0.0001");
  CHECK(jobFields["Controls/gmp_period_1/enable_objects"] == "*::gmp_load_2" &&
        jobFields["Controls/gmp_period_2/enable_objects"] == "*::gmp_load_3");
  if (app.arguments().size() == 3 && app.arguments()[1] == "--write-e05") {
    QFile deck(app.arguments()[2]);
    CHECK(deck.open(QIODevice::WriteOnly | QIODevice::NewOnly));
    auto bytes = job.text.toUtf8();
    CHECK(deck.write(bytes) == bytes.size() && deck.flush());
  }
  auto cantilever = bar;
  cantilever.entries.removeIf(
      [](const auto &e) { return e.id == "P" || e.id == "R"; });
  for (auto &e : cantilever.entries) {
    if (e.name == "T")
      e.params["initial_condition"] = "293.15";
    if (e.kind == "BC")
      e.params["boundary"] = "left";
    if (e.kind == "Physics")
      e.params["save_in_resid"] = true;
    if (e.kind == "Outputs" && e.params.value("output_csv").toBool()) {
      e.params["hist_boundary"] = "left";
      e.params["hist_reaction_force"] = true;
      e.params["field_outputs"] = "";
    }
  }
  auto unloaded = cantilever;
  {
    // A single curved HEX20 cut out of the mixed roof fixture. Keep the
    // pressure in force units and let the generator compute the pressure.
    auto m = unloaded;
    m.entries.removeIf(
        [](const auto &e) { return e.kind == "Steps" && e.name != "A"; });
    for (auto &e : m.entries) {
      auto &p = e.params;
      if (e.kind == "Steps") {
        p["_cae_join"] = false;
        p["_cae_switch"] = false;
        p["end_time"] = "1";
      }
      if (p.value("block") == "concrete")
        p["block"] = "Body";
      if (e.kind == "BC")
        p["boundary"] = "MixedRoof";
      if (p.value("hist_boundary") == "left")
        p["hist_boundary"] = "MixedRoof";
      if (p.value("boundary") == "right")
        p["boundary"] = "CurvedBase";
    }
    PhysicalGroupManifest mesh;
    CHECK(SpecimenMeshBuilder::parse_msh2_manifest(
        "tests/fixtures/cae/curved-hex20.msh", &mesh));
    CHECK(mesh.has_second_order_elements && mesh.element_type == "HEX20");
    mesh = PhysicalGroupManifest::from_variant_map(mesh.to_variant_map());
    CHECK(mesh.has_second_order_elements);
    auto yaml = project_schema::mesh_snapshot_to_yaml(mesh);
    m.mesh_snapshot = project_schema::mesh_snapshot_from_yaml(yaml);
    CHECK(m.mesh_snapshot.has_second_order_elements);
    m.pressure_areas["CurvedBase"] =
        .5 * (std::hypot(1., 1.4) + std::asinh(1.4) / 1.4);
    m.entries << ProjectModelEntry{
        "Press",
        {},
        "Press",
        "Loads",
        {},
        {{"type", "PressureAction"},
         {"boundary", "CurvedBase"},
         {"pressure_total_force", "-100"},
         {"pressure_mesh_sha256", mesh.mesh_sha256}}};
    auto deck = InputWorkflow::preview(m, {}, {});
    auto values = parse(deck.text);
    CHECK(deck.errors.empty() && values["AuxVariables/T/order"] == "FIRST" &&
          values["BCs/Pressure/Press/factor"].startsWith("-78.94811513"));
    for (auto axis : {"x", "y", "z"})
      CHECK(values[QString("AuxVariables/resid_%1/order").arg(axis)] ==
            "SECOND");
    {
      auto pair = m;
      pair.entries.removeIf([](const auto &e) {
        return e.params.value("role") == "scalar_postprocessor";
      });
      for (auto &e : pair.entries) {
        if (e.params.value("block") == "Body")
          e.params["block"] = "Curved Flat";
        if (e.kind == "Physics")
          e.params["block"] = "Curved Flat";
      }
      auto &layout = pair.mixed_order;
      layout.blocks = {{1, {"Flat"}}, {2, {"Curved"}}};
      layout.sides = {{"MixedRoof", {1, 2}}, {"CurvedBase", {1, 2}}};
      layout.linear_corners["MixedRoof"] = QStringList{"0 0 0", "0 1 0"};
      auto split = InputWorkflow::preview(pair, {}, {});
      if (!split.errors.empty())
        qWarning() << split.errors;
      CHECK(split.errors.empty());
      CHECK(split.text.count("type = ElementOrderConversionGenerator") == 1 &&
            split.text.count("type = SumPostprocessor") == 3 &&
            split.text.count("type = ExtraNodesetGenerator") == 1 &&
            split.text.contains("disp_z_f") &&
            split.text.count("factor = -78.94811513") == 2);
      {
        auto tied = pair;
        tied.application_profile_id = "hc_moose-opt";
        auto &m = tied.mixed_order;
        m.sides["Lower"] = {1};
        m.sides["Upper"] = {2};
        tied.entries << ProjectModelEntry{"bondid",
                                          {},
                                          "Bond",
                                          "Constraints",
                                          {},
                                          {{"type", "Tie"},
                                           {"primary", "Lower"},
                                           {"secondary", "Upper"},
                                           {"tie_method", "surface"}}};
        CHECK(!InputWorkflow::preview(tied, {}, {}).errors.empty());
        m.tie = QStringList{"Lower", "Upper"};
        {
          auto gap = tied;
          auto &layout = gap.mixed_order;
          layout.tie_gap = .04;
          layout.tie_default_tolerance = .141421;
          layout.tie_nodes = 13;
          layout.tie_transform
              << "    z_function = 'if(abs(z-0.04)<1e-10,z-0.04,z)'";
          auto &fields = gap.entries.last().params;
          auto shifted = InputWorkflow::preview(gap, {}, {});
          CHECK(shifted.errors.empty() &&
                shifted.text.contains("input = gmp_adjust") &&
                shifted.text.contains("enable_jit = false"));
          fields["tolerance"] = ".02";
          CHECK(InputWorkflow::preview(gap, {}, {})
                    .errors.join("")
                    .contains("超出位置容差"));
          fields["adjust"] = false;
          CHECK(!InputWorkflow::preview(gap, {}, {}).errors.empty());
          fields["tolerance"] = ".04";
          auto keep = InputWorkflow::preview(gap, shifted.text, {});
          CHECK(keep.errors.empty() && !keep.text.contains("gmp_adjust") &&
                keep.text.count("type = EqualValueConstraint") == 3);
          fields["adjust"] = true;
          auto again = InputWorkflow::preview(gap, keep.text, {});
          CHECK(again.errors.empty() &&
                again.text.count("type = ParsedNodeTransformGenerator") == 1);
          layout.tie_adjust_error = "invalid mesh";
          CHECK(!InputWorkflow::preview(gap, {}, {}).errors.empty());
          fields["adjust"] = false;
          CHECK(InputWorkflow::preview(gap, {}, {}).errors.empty());
          fields["tolerance"] = "-1";
          CHECK(!InputWorkflow::preview(gap, {}, {}).errors.empty());
        }
        {
          auto subset = tied;
          auto &layout = subset.mixed_order;
          layout.tie_nodes = 8;
          layout.tie_free = {21, 22, 25, 26, 28};
          layout.tie_nearest_free = .25;
          layout.tie_default_tolerance = .1118;
          layout.tie_selector = "if(x<(0.5),1,0)";
          auto partial = InputWorkflow::preview(subset, {}, {});
          CHECK(partial.errors.empty() &&
                partial.text.count("secondary_boundary = gmp_covered") == 3 &&
                partial.text.contains("included_boundaries = Upper") &&
                partial.text.contains("sidesets = gmp_covered"));
          CHECK(partial.text.count("type = NodeSetsFromSideSetsGenerator") ==
                    1 &&
                partial.text.count("type = ParsedGenerateNodeset") == 2 &&
                partial.text.contains("included_nodesets = gmp_covered") &&
                partial.text.contains("included_nodesets = Upper") &&
                partial.text.contains("excluded_nodesets = gmp_covered"));
          auto complete = InputWorkflow::preview(tied, partial.text, {});
          CHECK(complete.errors.isEmpty() &&
                !complete.text.contains("gmp_covered") &&
                !complete.text.contains("gmp_untied") &&
                complete.text.contains("new_nodeset_name = gmp_tied"));
          layout.sides["gmp_tied"] = {2};
          CHECK(!InputWorkflow::preview(subset, {}, {}).errors.empty());
          layout.sides.remove("gmp_tied");
          auto &fields = subset.entries.last().params;
          fields["tolerance"] = ".25";
          CHECK(InputWorkflow::preview(subset, {}, {})
                    .errors.join("")
                    .contains("边缘外"));
          fields["tolerance"] = ".24";
          CHECK(InputWorkflow::preview(subset, {}, {}).errors.empty());
          layout.tie_selector.clear();
          CHECK(!InputWorkflow::preview(subset, {}, {}).errors.empty());
        }
        auto run = InputWorkflow::preview(tied, {}, {});
        if (!run.errors.empty())
          qWarning() << run.errors;
        CHECK(run.errors.empty());
        CHECK(run.text.count("type = EqualValueConstraint") == 3 &&
              run.text.contains("lu mumps"));
        auto replay = InputWorkflow::preview(tied, run.text, {});
        CHECK(replay.errors.empty() &&
              replay.text.count("type = EqualValueConstraint") == 3 &&
              replay.text.count("type = LowerDBlockFromSidesetGenerator") == 2);
        auto untied = InputWorkflow::preview(
            pair,
            run.text +
                "\n[Constraints/gmp_tie_manual]\n  type = Preserved\n[]\n",
            {});
        CHECK(untied.text.contains("gmp_tie_manual"));
        CHECK(untied.errors.empty() &&
              !untied.text.contains("EqualValueConstraint") &&
              !untied.text.contains("gmp_lm_") &&
              !untied.text.contains("gmp_tied") &&
              !untied.text.contains("gmp_trace") &&
              !untied.text.contains("LowerDBlockFromSidesetGenerator"));
        tied.entries.last().params["tie_method"] = "node";
        CHECK(InputWorkflow::preview(tied, {}, {})
                  .errors.join("")
                  .contains("节点到面"));
        {
          auto nodal = tied;
          auto &n = nodal.mixed_order;
          n.tie_nodes = 1;
          n.tie_bound = {7};
          n.tie_indices = {{3, 0}, {4, 1}, {5, 2}, {7, 3}};
          n.tie_points = {
              {3, "0 0 0"}, {4, "1 0 0"}, {5, "0 1 0"}, {7, "0.3 0.2 0"}};
          n.tie_weights[7] = {{3, .5}, {4, .3}, {5, .2}};
          auto first = InputWorkflow::preview(nodal, run.text, {});
          CHECK(first.errors.empty() &&
                first.text.count("type = LinearNodalConstraint") == 3 &&
                first.text.count("type = Terminator") == 4 &&
                first.text.contains("secondary_node_ids = 3") &&
                !first.text.contains("EqualValueConstraint") &&
                !first.text.contains("gmp_lm_"));
          auto again = InputWorkflow::preview(nodal, first.text, {});
          CHECK(again.errors.empty() &&
                again.text.count("type = LinearNodalConstraint") == 3 &&
                again.text.count("type = NearestNodeNumberUO") == 4);
          auto off = InputWorkflow::preview(pair, again.text, {});
          CHECK(off.errors.empty() && !off.text.contains("gmp_tie_") &&
                !off.text.contains("gmp_id_"));
          auto seam = nodal;
          seam.mixed_order.tie_seams = {7};
          seam.mixed_order.tie_points[7] = "0.3 0 0";
          seam.mixed_order.tie_weights[7] = {{3, .7}, {4, .3}, {5, 0.}};
          auto onEdge = InputWorkflow::preview(seam, {}, {});
          CHECK(onEdge.errors.empty() &&
                onEdge.generated.generation_report.contains("共边投影 1"));
          auto saddle = nodal;
          saddle.mixed_order.tie_bilinear = 4;
          auto curved = InputWorkflow::preview(saddle, onEdge.text, {});
          CHECK(
              curved.errors.empty() &&
              curved.generated.generation_report.contains("双线性曲面 4 片") &&
              curved.text.count("type = LinearNodalConstraint") == 3);
          auto trimmed = saddle;
          trimmed.mixed_order.tie_free = {8};
          trimmed.mixed_order.tie_selector = "x<0.5";
          trimmed.mixed_order.tie_nearest_free = .625;
          auto partly = InputWorkflow::preview(trimmed, curved.text, {});
          CHECK(partly.errors.empty() &&
                partly.generated.generation_report.contains(
                    "最近未绑定距离 0.625") &&
                partly.text.contains("new_nodeset_name = gmp_untied") &&
                partly.text.count("type = LinearNodalConstraint") == 3);
          auto bevel = trimmed;
          bevel.mixed_order.tie_bilinear = 0;
          bevel.mixed_order.tie_folds = 2;
          auto partialFold = InputWorkflow::preview(bevel, partly.text, {});
          CHECK(partialFold.errors.empty() &&
                partialFold.generated.generation_report.contains("折边 2 段") &&
                partialFold.generated.generation_report.contains(
                    "最近未绑定距离 0.625") &&
                partialFold.text.contains("new_nodeset_name = gmp_untied") &&
                partialFold.text.count("type = LinearNodalConstraint") == 3);
          trimmed.mixed_order.tie_selector.clear();
          CHECK(InputWorkflow::preview(trimmed, {}, {})
                    .errors.join("")
                    .contains("边缘外"));
          saddle.mixed_order.tie_gap = .02;
          CHECK(InputWorkflow::preview(saddle, {}, {})
                    .errors.join("")
                    .contains("完全重合"));
          seam.mixed_order.tie_folds = 2;
          auto fold = InputWorkflow::preview(seam, onEdge.text, {});
          CHECK(fold.errors.empty() &&
                fold.generated.generation_report.contains("折边 2 段") &&
                fold.text.count("type = LinearNodalConstraint") == 3);
          seam.mixed_order.tie_gap = .01;
          CHECK(InputWorkflow::preview(seam, {}, {})
                    .errors.join("")
                    .contains("完全重合"));
          seam.mixed_order.tie_gap = 0;
          seam.mixed_order.tie_seams = {5};
          CHECK(InputWorkflow::preview(seam, {}, {})
                    .errors.join("")
                    .contains("共边投影节点"));
          auto connected = nodal;
          auto &shared = connected.mixed_order;
          shared.tie_shared = {3};
          shared.tie_shared_selector = "x<0.1";
          shared.tie_weights[3] = {{3, 1.}};
          auto joined = InputWorkflow::preview(connected, {}, {});
          CHECK(joined.errors.empty() &&
                joined.text.count("[Constraints/gmp_continuity_") == 3 &&
                joined.text.count("[Constraints/gmp_tie_") == 3 &&
                joined.text.contains("excluded_nodesets = gmp_shared") &&
                joined.text.contains("[gmp_q_owner]"));
          auto repeated = InputWorkflow::preview(connected, joined.text, {});
          CHECK(repeated.errors.empty() &&
                repeated.text.count("type = LinearNodalConstraint") == 6);
          auto cleared = InputWorkflow::preview(pair, repeated.text, {});
          CHECK(cleared.errors.empty() && !cleared.text.contains("gmp_continuity_") &&
                !cleared.text.contains("gmp_q_owner") && !cleared.text.contains("gmp_shared"));
          auto conforming = connected;
          auto &common = conforming.mixed_order;
          common.tie_bound.clear();
          common.tie_nodes = 0;
          common.tie_weights.remove(7);
          common.tie_shared_mids = {3};
          common.tie_shared_selector = "1";
          auto onlyShared = InputWorkflow::preview(conforming, joined.text, {});
          CHECK(onlyShared.errors.empty() &&
                !onlyShared.text.contains("gmp_tied") &&
                onlyShared.text.count("[Constraints/gmp_continuity_") == 3 &&
                !onlyShared.text.contains("[Constraints/gmp_tie_") &&
                onlyShared.text.contains("new_nodeset_name = gmp_shared"));
          CHECK(onlyShared.generated.generation_report.contains("1 个节点全部共享") &&
                onlyShared.generated.generation_report.contains("无需投影和初始调整"));
          auto back = InputWorkflow::preview(connected, onlyShared.text, {});
          CHECK(back.errors.empty() &&
                back.text.count("[Constraints/gmp_continuity_") == 3 &&
                back.text.count("[Constraints/gmp_tie_") == 3 &&
                back.text.count("new_nodeset_name = gmp_tied") == 1);
          common.tie_shared_selector = "x<0.1";
          CHECK(InputWorkflow::preview(conforming, {}, {})
                    .errors.join("")
                    .contains("全部共享"));
          common.tie_shared_selector = "1";
          common.tie_weights.remove(3);
          common.tie_weights[7] = {{7, 1.}};
          CHECK(InputWorkflow::preview(conforming, {}, {})
                    .errors.join("")
                    .contains("同一编号"));
          common.tie_weights.remove(7);
          common.tie_weights[3] = {{3, 1.}};
          common.tie_shared_mids.insert(7);
          CHECK(InputWorkflow::preview(conforming, {}, {})
                    .errors.join("")
                    .contains("共享边中点"));
          shared.tie_bound.insert(3);
          CHECK(!InputWorkflow::preview(connected, {}, {}).errors.empty());
          shared.tie_bound.remove(3);
          shared.tie_weights[3] = {{4, 1.}};
          CHECK(!InputWorkflow::preview(connected, {}, {}).errors.empty());
          auto edge = nodal;
          auto &map = edge.mixed_order;
          map.tie_projection_limit = .03;
          map.tie_edge_nodes = 1;
          map.tie_transform = {"    x_function = 'x-0.03'"};
          auto &fields = edge.entries.last().params;
          fields["adjust"] = true;
          fields["tolerance"] = .03;
          auto moved = InputWorkflow::preview(edge, {}, {});
          CHECK(moved.errors.empty() && moved.text.contains("gmp_adjust") &&
                moved.text.count("type = LinearNodalConstraint") == 3);
          fields["tolerance"] = .029;
          CHECK(InputWorkflow::preview(edge, {}, {})
                    .errors.join("")
                    .contains("重新计算节点投影"));
          fields["tolerance"] = .03;
          fields["adjust"] = false;
          CHECK(InputWorkflow::preview(edge, {}, {})
                    .errors.join("")
                    .contains("重新计算节点投影"));
          map.tie_projection_adjust = false;
          auto held = InputWorkflow::preview(edge, {}, {});
          CHECK(held.errors.empty() && !held.text.contains("gmp_adjust") &&
                held.text.count("type = LinearNodalConstraint") == 3);
          auto ridge = edge;
          auto &r = ridge.mixed_order;
          r.tie_folds = 2;
          r.tie_edge_nodes = 0;
          r.tie_variable_gap = true;
          r.tie_offset_nodes = 1;
          r.tie_max_distance = .03;
          auto separated = InputWorkflow::preview(ridge, {}, {});
          CHECK(separated.errors.empty() &&
                separated.generated.generation_report.contains(
                    "最大绑定距离 0.03") &&
                separated.generated.generation_report.contains("保留间隙") &&
                !separated.text.contains("gmp_adjust"));
          r.tie_folds = 0;
          r.tie_bilinear = 4;
          auto gappedSurface = InputWorkflow::preview(ridge, {}, {});
          CHECK(gappedSurface.errors.empty() &&
                gappedSurface.generated.generation_report.contains(
                    "双线性曲面 4 片") &&
                gappedSurface.generated.generation_report.contains("保留间隙"));
          r.tie_max_distance = .031;
          CHECK(InputWorkflow::preview(ridge, {}, {})
                    .errors.join("")
                    .contains("非平面投影距离"));
          n.tie_indices[3] = 1;
          CHECK(!InputWorkflow::preview(nodal, {}, {}).errors.empty());
          n.tie_indices[3] = 0;
          n.tie_weights[7][3] = .6;
          CHECK(!InputWorkflow::preview(nodal, {}, {}).errors.empty());
        }
        tied.entries.last().params["tie_method"] = "default";
        CHECK(InputWorkflow::preview(tied, {}, {}).errors.empty());
        tied.entries.last().params["secondary"] = "Missing";
        CHECK(!InputWorkflow::preview(tied, {}, {}).errors.empty());
      }
      for (auto &e : pair.entries)
        if (e.kind == "Physics")
          e.params["strain"] = "FINITE";
      CHECK(!InputWorkflow::preview(pair, {}, {}).errors.isEmpty());
      layout.error = "不同阶次共享节点";
      CHECK(InputWorkflow::preview(pair, {}, {})
                .errors.join("")
                .contains(layout.error));
    }
    m.mesh_snapshot.element_type = "HEX8";
    auto aux = [&] { return MooseInputGenerator::generate(m).aux_variables; };
    CHECK(aux().count("order = SECOND") == 3);
    yaml["summary"].remove("has_second_order_elements");
    m.mesh_snapshot = project_schema::mesh_snapshot_from_yaml(yaml);
    CHECK(!m.mesh_snapshot.has_second_order_elements &&
          aux().count("order = SECOND") == 3);
    m.mesh_snapshot.element_type = "Hexahedron 8";
    CHECK(!aux().contains("SECOND"));
    m.mesh_snapshot.element_type = "C3D8/C3D10";
    CHECK(aux().count("order = SECOND") == 3);
    if (app.arguments().size() == 3 && app.arguments()[1] == "--write-e05r") {
      QFile file(app.arguments()[2]);
      CHECK(file.open(QIODevice::WriteOnly | QIODevice::NewOnly));
      auto bytes = deck.text.toUtf8();
      CHECK(file.write(bytes) == bytes.size() && file.flush());
    }
    qInfo("E05R PASS second-order reactions, mixed order, snapshot and legacy "
          "fallback");
  }
  {
    auto m = unloaded;
    m.mesh_snapshot.mesh_sha256 = "mesh-v1";
    m.pressure_areas = {{"right", .0025}, {"ysym", .05}};
    m.entries << ProjectModelEntry{
        "press",
        {},
        "Press",
        "Loads",
        {},
        {{"type", "PressureAction"},
         {"boundary", "right"},
         {"factor", "99"},
         {"pressure_total_force", "100"},
         {"pressure_mesh_sha256", "mesh-v1"},
         {"_cae_start", "A"},
         {"_cae_updates",
          R"({"B":{"_active":false},"C":{"_active":true,"pressure_total_force":"-50","boundary":"ysym"}})"}}};
    auto preview = [&] { return InputWorkflow::preview(m, {}, {}); };
    auto a = preview();
    auto fields = parse(a.text);
    CHECK(a.errors.empty() &&
          fields["BCs/Pressure/gmp_load_1/factor"] == "40000" &&
          fields["BCs/Pressure/gmp_load_2/factor"] == "-1000" &&
          fields["BCs/Pressure/gmp_load_2/boundary"] == "ysym");
    CHECK(fields["Controls/gmp_period_1/enable_objects"] == "*::gmp_load_1" &&
          fields["Controls/gmp_period_1/start_time"] == "0" &&
          fields["Controls/gmp_period_1/end_time"] == "2" &&
          fields["Controls/gmp_period_2/enable_objects"] == "*::gmp_load_2" &&
          fields["Controls/gmp_period_2/start_time"] == "4" &&
          fields["Controls/gmp_period_2/end_time"] == "6");
    m.pressure_areas.remove("ysym");
    auto missing = preview();
    CHECK(missing.text.isEmpty() && missing.errors.join("").contains("面积"));
    qInfo(
        "E05Q PASS signed pressure on separate surfaces, gap and missing area");
  }
  cantilever.entries
      << ProjectModelEntry{"F",
                           {},
                           "Force",
                           "Loads",
                           {},
                           {{"type", "Concentrated"},
                            {"block", "concrete"},
                            {"point", "1 0.05 0.05"},
                            {"components", "120 -20 30"},
                            {"_cae_start", "A"},
                            {"_cae_updates", R"({"B":{"_active":false}})"}}}
      << ProjectModelEntry{"M",
                           {},
                           "Torque",
                           "Loads",
                           {},
                           {{"type", "Moment"},
                            {"block", "concrete"},
                            {"point", "1 0.05 0.05"},
                            {"point_b", "1 0 0.05"},
                            {"components", "0 0 0.5"},
                            {"_cae_start", "B"},
                            {"_cae_updates", R"({"C":{"_active":false}})"}}};
  auto forces = InputWorkflow::preview(cantilever, {}, {});
  auto pf = parse(forces.text);
  CHECK(forces.errors.empty() &&
        forces.text.count("type = ConstantPointSource") == 5 &&
        forces.text.count("type = TimePeriod") == 5);
  CHECK(pf["DiracKernels/gmp_load_1_cf_2/value"] == "-20" &&
        pf["DiracKernels/gmp_load_2_couple_1/value"] == "-10" &&
        pf["DiracKernels/gmp_load_2_couple_2/value"] == "10");
  CHECK(pf["Postprocessors/left_reaction_x/variable"] == "resid_x");
  CHECK(parse(InputWorkflow::preview(cantilever, forces.text, {}).text) == pf);
  auto manual = QStringLiteral(
      "[DiracKernels]\n  [custom]\n    type = FunctionDiracSource\n  []\n[]\n");
  auto duplicate = forces.text + "\n" + forces.generated.loads + "\n" + manual;
  auto regenerated = InputWorkflow::preview(cantilever, duplicate, {});
  CHECK(regenerated.text.count("type = ConstantPointSource") == 5 &&
        regenerated.text.contains(manual));
  auto cleared = InputWorkflow::preview(unloaded, forces.text, {});
  CHECK(cleared.errors.empty() && !cleared.text.contains("DiracKernels") &&
        !cleared.text.contains("gmp_period_"));
  if (app.arguments().size() == 3 && app.arguments()[1] == "--write-e05c") {
    QFile deck(app.arguments()[2]);
    CHECK(deck.open(QIODevice::WriteOnly | QIODevice::NewOnly));
    auto bytes = forces.text.toUtf8();
    CHECK(deck.write(bytes) == bytes.size() && deck.flush());
  }
  for (auto badVector : {"0 0 0", "0 1 1", "1 NaN 0", "1 0"}) {
    cantilever.entries.last().params["components"] = badVector;
    CHECK(!InputWorkflow::preview(cantilever, {}, {}).errors.empty());
  }
  cantilever.entries.last().params["components"] = "0.2 0 0.5";
  CHECK(InputWorkflow::preview(cantilever, {}, {})
            .text.count("type = ConstantPointSource") == 7);
  qInfo("E05C PASS vector forces, moments, regeneration and removal");
  {
    // Reconstruct both resultant and torque from the actual point sources
    // (including their signs and lever), independently of the projection.
    auto m = unloaded;
    auto couple = cantilever.entries.last();
    couple.params["components"] = "2 0 4";
    couple.params["_cae_start"] = "A";
    couple.params["function"] = "Pulse";
    couple.params["_cae_updates"] =
        R"({"B":{"components":"0 0 -3","force_ramp":true,"function":null},"C":{"_active":false,"_cf_unload":true}})";
    m.entries << couple
              << ProjectModelEntry{"Pulse",
                                   {},
                                   "Pulse",
                                   "Functions",
                                   {},
                                   {{"type", "PiecewiseLinear"},
                                    {"_cae_time", "total"},
                                    {"x", "0 4"},
                                    {"y", "0 1"}}};
    auto dynamic = InputWorkflow::preview(m, {}, {});
    const auto fields = parse(dynamic.text);
    CHECK(dynamic.errors.empty() && !fields.empty() &&
          dynamic.text.count("type = FunctionDiracSource") == 10 &&
          dynamic.text.count("type = TimePeriod") == 10 &&
          !dynamic.text.contains("force_profiles") &&
          !dynamic.text.contains("force_ramp"));
    int counts[3] = {};
    double net[3][2][3] = {}, torque[3][2][3] = {};
    for (int i = 1; i <= 10; i++) {
      const auto window = QString("Controls/gmp_period_%1/").arg(i);
      auto obj = fields.value(window + "enable_objects").section("::", 1);
      auto block = "DiracKernels/" + obj + "/";
      auto fn = "Functions/" + fields.value(block + "function") + "/";
      auto x = fields.value(fn + "x").split(' '),
           y = fields.value(fn + "y").split(' ');
      auto point = fields.value(block + "point").split(' ');
      auto axis = QStringList{"disp_x", "disp_y", "disp_z"}.indexOf(
          fields.value(block + "variable"));
      int k = fields.value(window + "start_time").toInt() / 2;
      CHECK(k >= 0 && k <= 2 && axis >= 0 && point.size() == 3 &&
            x.size() == 2 && y.size() == 2 && x[0].toDouble() == 2 * k &&
            x[1].toDouble() == (k ? 2 * k + 2 : 4) &&
            fields.value(window + "end_time").toInt() == 2 * k + 2);
      ++counts[k];
      for (int j = 0; j < 2; ++j) {
        double t = 2 * (k + j);
        double force =
            y[0].toDouble() + (t - x[0].toDouble()) /
                                  (x[1].toDouble() - x[0].toDouble()) *
                                  (y[1].toDouble() - y[0].toDouble());
        net[k][j][axis] += force;
        torque[k][j][(axis + 1) % 3] +=
            point[(axis + 2) % 3].toDouble() * force;
        torque[k][j][(axis + 2) % 3] -=
            point[(axis + 1) % 3].toDouble() * force;
      }
    }
    CHECK(counts[0] == 4 && counts[1] == 4 && counts[2] == 2);
    const double expected[4][3] = {{0, 0, 0}, {1, 0, 2}, {0, 0, -3}, {0, 0, 0}};
    for (int k = 0; k < 3; k++)
      for (int j = 0; j < 2; j++)
        for (int d = 0; d < 3; d++) {
          CHECK(std::abs(net[k][j][d]) < 1e-10);
          CHECK(std::abs(torque[k][j][d] - expected[k + j][d]) < 1e-10);
        }
    CHECK(parse(InputWorkflow::preview(m, dynamic.text, {}).text) == fields);
    auto bad = m;
    bad.entries[bad.entries.size() - 2].params["_cae_updates"] =
        R"({"B":{"components":"0 0 -3","force_ramp":true,"function":null,"point_b":"1 -1 0.05"}})";
    CHECK(!InputWorkflow::preview(bad, {}, {}).errors.empty());
    m.entries.last().params["_cae_time"] = "step";
    m.entries.last().params["x"] = "0 8";
    auto local = InputWorkflow::preview(m, {}, {});
    CHECK(local.errors.empty() && local.text.contains("y = '-20 60'") &&
          local.text.contains("y = '20 -60'") &&
          local.text.contains("y = '10 0'") &&
          local.text.contains("y = '-10 0'"));
    m.entries.last().params["type"] = "ParsedFunction";
    CHECK(!InputWorkflow::preview(m, {}, {}).errors.empty());
    qInfo("E05J PASS resultant zero and torque at all 6 interval endpoints, "
          "step and total curves, reversal, removal, changed lever and invalid "
          "curve rejection");
  }
  auto grouped = unloaded;
  grouped.mesh_snapshot.mesh_dim = 3;
  grouped.mesh_snapshot.mesh_sha256 = "test-mesh";
  grouped.mesh_snapshot.groups = {{"concrete", 3, {1}, 1, 6, {}},
                                  {"Edge", 0, {2}, 2, 2, {}}};
  const QVariantMap targets{
      {"5", QVariantMap{{"point", "1 0 0"}, {"block", "concrete"}}},
      {"7", QVariantMap{{"point", "1 0.05 0.05"}, {"block", "concrete"}}}};
  grouped.entries << ProjectModelEntry{
      "SetLoad",
      {},
      "SetLoad",
      "Loads",
      {},
      {{"type", "Concentrated"},
       {"node_mesh_sha256", "test-mesh"},
       {"node_set", "Edge"},
       {"node_targets", targets},
       {"components", "120 0 -30"},
       {"_cae_start", "A"},
       {"_cae_updates", R"({"B":{"_active":false}})"}}};
  auto setDeck = InputWorkflow::preview(grouped, {}, {});
  CHECK(setDeck.errors.empty() &&
        setDeck.text.count("type = ConstantPointSource") == 4 &&
        setDeck.text.count("type = TimePeriod") == 4);
  CHECK(parse(InputWorkflow::preview(grouped, setDeck.text, {}).text) ==
        parse(setDeck.text));
  {
    QFile file("tests/fixtures/cae/e05-amplitude.inp");
    CHECK(file.open(QIODevice::ReadOnly));
    auto deck = file.readAll();
    auto model = InpAnalysis::read(deck);
    QMap<QString, QSet<int>> sets{{"N:JOINT", {1, 2, 3}}};
    auto plan = model.resolveForces(sets, {});
    CHECK(model.warning.isEmpty() && model.steps.size() == 4 &&
          plan.error.isEmpty() && plan.timed.size() == 2 &&
          plan.vectors.empty());
    CHECK(plan.timed[0].params["function"] == "Rise" &&
          plan.timed[0].changes[2]["function"] == "Release" &&
          plan.timed[0].changes[3]["_active"] == false &&
          plan.timed[1].params["function"] == "Drift" &&
          plan.timed[1].changes[3].contains("function") &&
          plan.timed[1].changes[3]["function"].isNull());
    CHECK(!model.resolveForces(sets, {{2, 1 << 3}}).error.isEmpty());
    for (auto invalid :
         {"amplitude=Missing", "amplitude=Drift, amplitude=Rise", "follower"})
      CHECK(!InpAnalysis::read(
                 QByteArray(deck).replace("amplitude=rise", invalid))
                 .warning.isEmpty());
    auto repeated = InpAnalysis::read(
        QByteArray(deck).replace("Joint,3,-40", "Joint,1,-40"));
    CHECK(repeated.resolveForces(sets, {}).error.contains("OP=NEW"));
    auto reset = InpAnalysis::read(QByteArray(deck).replace("op=mod", "op=new"))
                     .resolveForces(sets, {});
    CHECK(reset.error.isEmpty() && reset.timed.size() == 4 &&
          reset.timed[0].changes[2]["_active"] == false &&
          reset.timed[1].changes[2]["_active"] == false);
    auto example = grouped;
    auto &load = example.entries.last().params;
    load["function"] = "RampForce";
    load["_cae_updates"] = R"({"B":{"function":null},"C":{"_active":false}})";
    example.entries << ProjectModelEntry{"Amp",
                                         {},
                                         "RampForce",
                                         "Functions",
                                         {},
                                         {{"type", "PiecewiseLinear"},
                                          {"_cae_time", "step"},
                                          {"x", "0 4"},
                                          {"y", "0 1"}}};
    auto preview = InputWorkflow::preview(example, {}, {});
    const auto props = parse(preview.text);
    CHECK(preview.errors.empty() && !props.empty() &&
          preview.text.count("type = FunctionDiracSource") == 4 &&
          preview.text.count("type = ConstantPointSource") == 4 &&
          preview.text.count("type = TimePeriod") == 8 &&
          props["Functions/gmp_cf_1/y"] == "0 60" &&
          props["Functions/gmp_cf_2/y"] == "0 -15" &&
          preview.text.count("function = gmp_cf_1\n") == 2 &&
          preview.text.count("function = gmp_cf_2\n") == 2);
    CHECK(parse(InputWorkflow::preview(example, preview.text, {}).text) ==
          props);
    auto replaced = InputWorkflow::preview(grouped, preview.text + manual, {});
    CHECK(replaced.text.contains(manual) &&
          replaced.text.count("type = FunctionDiracSource") == 1 &&
          !replaced.text.contains("gmp_cf_"));
    for (auto bad : {"0 1e308", "0 inf", "1"}) {
      example.entries.last().params["y"] = bad;
      CHECK(!InputWorkflow::preview(example, {}, {}).errors.empty());
    }
    example.entries.last().params["y"] = "0 1";
    example.entries.last().params["_cae_time"] = "total";
    for (auto invalid : {"0 0", "1 0", "0 nan", "-1 2"}) {
      example.entries.last().params["x"] = invalid;
      CHECK(!InputWorkflow::preview(example, {}, {}).errors.empty());
    }
    qInfo("E05H PASS independent step and total amplitudes, scaled vector and "
          "set, MOD, NEW, reset to constant, regeneration, overflow and "
          "missing curve");
  }
  {
    QFile file("tests/fixtures/cae/e05-add-curves.inp");
    CHECK(file.open(QIODevice::ReadOnly));
    auto deck = file.readAll();
    QMap<QString, QSet<int>> sets{{"N:TIPS", {4, 5}}};
    auto resolve = [&](const QByteArray &d) {
      return InpAnalysis::read(d).resolveForces(sets, {});
    };
    auto plan = resolve(deck);
    CHECK(plan.error.isEmpty() && plan.timed.size() == 2 &&
          plan.vectors.empty());
    CHECK(plan.timed[0].params["function"] == "Drift" &&
          plan.timed[0].params["components"] == "-100 0 0" &&
          plan.timed[1].params["function"] == "Short" &&
          plan.timed[1].params["components"] == "100 0 0");
    for (const auto &row : plan.timed)
      CHECK(row.step == 0 && row.set == "TIPS" && row.changes.size() == 1 &&
            row.changes[3]["_active"] == false &&
            row.changes[3]["_cf_unload"] == true);
    auto summary = plan.summary.join("\n");
    CHECK(summary.contains("Push 步末 · TIPS 每节点 CF1 = 75") &&
          summary.contains("Hold 步末 · TIPS 每节点 CF1 = 50") &&
          summary.contains("Continue 步末 · TIPS 每节点 CF1 = 25") &&
          !summary.contains("Off 步末"));
    auto cancelled =
        resolve(QByteArray(deck).replace("amplitude=Drift", "amplitude=Short"));
    CHECK(cancelled.error.isEmpty() && cancelled.timed.empty() &&
          cancelled.vectors.empty());
    auto merged =
        resolve(QByteArray(deck).replace("Tips,1,100", "Tips,1,25\nTips,1,75"));
    CHECK(merged.error.isEmpty() && merged.timed.size() == 2 &&
          merged.summary == plan.summary);
    auto scaled = resolve(QByteArray(deck).replace("0,0,1,1", "0,0,2,1"));
    CHECK(
        scaled.error.isEmpty() &&
        scaled.summary.join(" ").contains("Hold 步末 · TIPS 每节点 CF1 = 0") &&
        scaled.summary.join(" ").contains(
            "Continue 步末 · TIPS 每节点 CF1 = -25"));
    auto mixed =
        resolve(QByteArray(deck).replace("*Cload,amplitude=Short", "*Cload"));
    CHECK(mixed.error.isEmpty() && mixed.timed.size() == 2 &&
          mixed.timed[0].params["force_ramp"] == true &&
          mixed.timed[1].params["function"] == "Drift" &&
          !mixed.timed[1].params.contains("force_ramp"));
    auto bad = resolve(
        QByteArray(deck).replace("*Cload,op=NEW", "*Cload,op=MOD\nTips,1,30"));
    CHECK(bad.error.contains("OP=NEW") && bad.timed.empty());
    auto replaced = resolve(
        QByteArray(deck).replace("*Cload,op=NEW", "*Cload,op=NEW\nTips,1,30"));
    CHECK(replaced.error.isEmpty() && replaced.timed.size() == 3 &&
          replaced.timed[2].step == 3 &&
          replaced.timed[2].params["components"] == "30 0 0");
    CHECK(!InpAnalysis::read(deck)
               .resolveForces(sets, {{5, 1 << 1}})
               .error.isEmpty());
    CHECK(!resolve(QByteArray(deck)
                       .replace("Tips,1,100", "Tips,1,1e308")
                       .replace("0,0,1,1", "0,0,1,10"))
               .error.isEmpty());
    qInfo("E05K PASS different clocks at same DOF, equal coefficients cancel, "
          "three step totals, mixed ramp, invalid MOD and NEW replacement, "
          "conflict and overflow");
  }
  {
    auto picked = grouped;
    auto &force = picked.entries.last().params;
    force.remove("node_set");
    force["node_selection"] = "viewport";
    picked.mesh_snapshot.groups.removeLast();
    auto input = InputWorkflow::preview(picked, {}, {});
    CHECK(input.errors.empty() && parse(input.text) == parse(setDeck.text));
    for (const auto &bad : QList<QVariantMap>{
             {{"node_selection", "other"}},
             {{"node_set", "Edge"}},
             {{"node_mesh_sha256", "stale"}},
             {{"node_targets", QVariantMap{}}},
             {{"node_a", "5"}},
             {{"point", "0 0 0"}},
             {{"type", "Moment"}},
             {{"node_targets", QVariantMap{{"05", targets["5"]}}}}}) {
      auto invalid = picked;
      invalid.entries.last().params.insert(bad);
      auto out = MooseInputGenerator::generate(invalid);
      CHECK(!out.errors.empty() && !out.loads.contains("ConstantPointSource"));
    }
    qInfo("E05L PASS viewport and named sets give identical sources, stale "
          "mesh, malformed and mixed regions rejected");
  }
  for (const QVariantMap &broken : QList<QVariantMap>{
           {{"node_mesh_sha256", "stale"}},
           {{"node_set", "unknown"}},
           {{"node_targets", QVariantMap{}}},
           {{"node_targets",
             QVariantMap{{"5", targets["5"]}, {"0", targets["7"]}}}},
           {{"node_targets",
             QVariantMap{{"5", targets["5"]},
                         {"7", QVariantMap{{"point", "1 nan 0"},
                                           {"block", "concrete"}}}}}},
           {{"node_targets",
             QVariantMap{{"5", targets["5"]},
                         {"7", QVariantMap{{"point", "1 0 0"},
                                           {"block", "missing"}}}}}}}) {
    auto invalid = grouped;
    invalid.entries.last().params.insert(broken);
    auto failed = MooseInputGenerator::generate(invalid);
    CHECK(!failed.errors.empty() &&
          !failed.loads.contains("ConstantPointSource"));
  }
  qInfo("E05D PASS per-node force windows, regeneration and stale or invalid "
        "sets rejected");
  addStage("Ramp", "Functions",
           {{"type", "PiecewiseLinear"},
            {"x", "0 1 3"},
            {"y", "0 2 4"},
            {"_cae_time", "step"}});
  addStage("Heat", "Loads",
           {{"type", "BodyForce"},
            {"variable", "T"},
            {"value", "12"},
            {"block", "concrete"},
            {"function", "Ramp"},
            {"_cae_start", "A"},
            {"_cae_updates",
             R"({"B":{"value":"24","function":null},"C":{"_active":false}})"}});
  addStage("Moved", "BC",
           {{"type", "FunctionDirichletBC"},
            {"variable", "disp_x"},
            {"boundary", "left"},
            {"function", "Ramp"},
            {"amplitude_scale", "2"},
            {"_cae_start", "B"}});
  auto staged = InputWorkflow::preview(stages, "", {});
  CHECK(staged.errors.empty() && !staged.text.contains("_cae"));
  auto result = parse(staged.text);
  CHECK(result["Executioner/end_time"] == "6" &&
        result["Executioner/num_steps"] == "30");
  CHECK(result["Functions/gmp_curve_1/y"] == "0 2 3");
  CHECK(result["Kernels/gmp_load_2/value"] == "12" &&
        result["Kernels/gmp_load_3/value"] == "24");
  CHECK(!result.contains("Kernels/gmp_load_3/function"));
  CHECK(result["Functions/cae_scaled_gmp_load_5/x"] == "2 3 4" &&
        result["Functions/cae_scaled_gmp_load_5/y"] == "0 4 6");
  CHECK(result["Controls/gmp_period_1/start_time"] == "0" &&
        result["Controls/gmp_period_1/end_time"] == "2");
  CHECK(result["Controls/gmp_period_2/start_time"] == "2" &&
        result["Controls/gmp_period_2/end_time"] == "4");
  CHECK(result["Controls/gmp_period_3/start_time"] == "2" &&
        result["Controls/gmp_period_3/end_time"] == "6");
  CHECK(parse(InputWorkflow::preview(stages, staged.text, {}).text) == result);
  stages.entries[3].params["_cae_time"] = "total";
  auto total = InputWorkflow::preview(stages, staged.text, {});
  CHECK(total.errors.empty() && total.text.contains("x = '0 1 3'") &&
        !total.text.contains("gmp_curve_"));
  stages.entries[1].params["type"] = "Steady";
  CHECK(!InputWorkflow::preview(stages, {}, {}).errors.empty());
  stages.entries[1].params["type"] = "Transient";
  stages.entries[0].params["_cae_disabled"] = true;
  stages.entries[2].params["_cae_disabled"] = true;
  auto single = InputWorkflow::preview(stages, staged.text, {});
  CHECK(single.errors.empty() && !single.text.contains("Controls/gmp_period_"));
  qInfo("E05B PASS changed, disabled, delayed, clamped, total time, repeated "
        "generation and cleanup");
  QByteArray elasticInput =
      "*Solid "
      "Section,elset=A,material=Steel\n,\n*Material,name=Steel\n*Density\n7."
      "85D-9,\n*Elastic,type=ISOTROPIC\n210000,.3,\n";
  auto elastic = InpProperties::read(elasticInput);
  CHECK(elastic.available() && elastic.hasDensity &&
        elastic.materials["STEEL"].density == 7.85e-9 &&
        elastic.sections.first().material == "STEEL");
  for (auto tail :
       {"*Plastic\n1,2", "*Material,name=steel",
        "*Solid Section,elset=B,material=Missing", "10,0.2", "*Elastic\n10,0.3",
        "*Elastic,type=ENGINEERING CONSTANTS\n10,0.3"})
    CHECK(!InpProperties::read(elasticInput + tail).available());
  qInfo("E07B PASS density, isotropic, incompatible cards, duplicate and "
        "missing materials");
  auto steel = elastic.materials["STEEL"];
  CHECK(steel.parameters("MPa", "请选择").isEmpty() &&
        steel.parameters("", "kg/m³").isEmpty());
  auto converted = steel.parameters("MPa", "t/mm³");
  CHECK(converted["youngs_modulus"].toDouble() == 2.1e11 &&
        qAbs(converted["cae_behavior"].toMap()["density"].toDouble() - 7850) <
            1.e-8);
  {
    QFile file("tests/fixtures/cae/e07-plastic.inp");
    CHECK(file.open(QIODevice::ReadOnly));
    auto deck = InpProperties::read(file.readAll());
    CHECK(deck.available());
    auto m = deck.materials["STEEL"].parameters("MPa", "t/mm³");
    auto b = m["cae_behavior"].toMap();
    CHECK(m["type"] == "AbaqusMaterial" &&
          m["youngs_modulus"].toDouble() == 2.1e11 &&
          std::abs(b["density"].toDouble() - 7850) < 1.e-8 &&
          b["kind"].toInt() == 2);
    auto table = PlasticTable::fromBehavior(b);
    CHECK(table.rows.size() == 8 && table.rate && table.temperature &&
          !table.fields);
    CHECK(table.rows[4].join(",") == "275000000,0,10,20");
    auto cards = table.keywords().join("\n");
    CHECK(cards.count("*PLASTIC") == 2 &&
          cards.contains("*PLASTIC, RATE=10\n275000000, 0, 20"));
    auto reread = InpProperties::read(elasticInput + cards.toUtf8());
    CHECK(reread.available() &&
          reread.materials["STEEL"].plastic.rows == table.rows);
    for (auto tail : {"*Plastic", "*Plastic,hardening=COMBINED\n1,0",
                      "*Plastic, dependencies=6\n1,0", "*Plastic,rate=-1\n1,0",
                      "*Plastic\n1,0\n2,0", "*Plastic\n1,0,10\n2,0,5",
                      "*Plastic\n1,0\n*Plastic\n1,0", "*Plastic\n1,0\n2,0.5,20",
                      "*Plastic\n1,0,20\n2,.1,30", "*Plastic\nNaN,0",
                      "*Plastic,extrapolation=linear\n1,0",
                      "*Plastic,dependencies=1\n1,0,2"})
      CHECK(!InpProperties::read(elasticInput + tail).available());
    auto plain = InpProperties::read(elasticInput + "*Plastic\n250,0\n320,.02");
    CHECK(plain.available() && plain.materials["STEEL"].plastic.keywords().join(
                                   "|") == "*PLASTIC|250, 0|320, 0.02");
    auto multi = InpProperties::read(
        elasticInput + "*Plastic,dependencies=1\n2D2,0,,1\n180,0,,2\n*Plastic,"
                       "dependencies=1,rate=2\n220,0,,1");
    CHECK(multi.available());
    auto t = multi.materials["STEEL"].plastic;
    CHECK(t.fields == 1 && !t.temperature && t.rate && t.rows[0][2] == "0" &&
          t.keywords()[1] == "200, 0, , 1");
    auto overflow = InpProperties::read(elasticInput + "*Plastic\n1e305,0");
    CHECK(overflow.available() &&
          overflow.materials["STEEL"].parameters("GPa", "kg/m³").empty());
    qInfo("E07M PASS isotropic hardening, rate, temperature, field, "
          "conversion, keyword roundtrip and invalid groups");
  }
  {
    QFile file("tests/fixtures/cae/e07-cyclic.inp");
    CHECK(file.open(QIODevice::ReadOnly));
    auto deck = InpProperties::read(file.readAll());
    CHECK(deck.available());
    auto steel = deck.materials["STEEL"].parameters("MPa", "kg/m³");
    auto props = steel["cae_behavior"].toMap();
    auto table = PlasticTable::fromBehavior(props);
    auto law = PlasticTable::fromBehavior(props["cyclic_hardening"].toMap());
    CHECK(table.combined() && table.backstresses == 2 && table.parameters() &&
          table.temperature && table.rows.size() == 2);
    CHECK(table.rows[0].join(",") ==
          "250000000,15000000000,120,2500000000,0,20");
    CHECK(law.cyclic() && law.rows[0].join(",") == "250000000,-25000000,8,20");
    auto reread = InpProperties::read(
        elasticInput + (table.keywords() + law.keywords()).join("\n").toUtf8());
    CHECK(reread.available() &&
          reread.materials["STEEL"].plastic.rows == table.rows &&
          reread.materials["STEEL"].cyclic.rows == law.rows);
    for (QByteArray body :
         {"*Plastic,hardening=kinematic\n200,0,15\n250,.1,15\n170,0,200\n190,."
          "1,200",
          "*Plastic,hardening=multilinear "
          "kinematic,dependencies=1\n200,0,,1\n250,.1,,1\n270,.2,,1\n100,0,,"
          "2\n145,.1,,2\n160,.2,,2",
          "*Plastic,hardening=combined\n210,0\n230,.01\n*Cyclic "
          "Hardening\n200,0\n190,.02",
          "*Plastic,hardening=combined,datatype=stabilized\n200,0,.05,20\n250,."
          "01,.05,20\n220,0,.08,20\n260,.01,.08,20",
          "*Plastic,hardening=combined,data "
          "type=stabilized,dependencies=1\n200,0,,,5\n245,.01,,,5",
          "*Plastic,hardening=combined,data type=parameters,number "
          "backstresses=10,dependencies=1\n250,1,2,3,4,5,6,7\n8,9,10,11,12,13,"
          "14,15\n16,17,18,19,20,,1"}) {
      auto src = InpProperties::read(elasticInput + body);
      CHECK(src.available());
      auto m = src.materials["STEEL"];
      if (!m.cyclic.rows.empty())
        CHECK(m.cyclic.type == "TABULAR");
      auto text = (m.plastic.keywords() + m.cyclic.keywords()).join("\n");
      CHECK(!text.isEmpty());
      auto back = InpProperties::read(elasticInput + text.toUtf8());
      CHECK(back.available() &&
            back.materials["STEEL"].plastic.behavior() ==
                m.plastic.behavior() &&
            back.materials["STEEL"].cyclic.rows == m.cyclic.rows);
    }
    for (auto bad :
         {"*Plastic,hardening=kinematic\n250,0",
          "*Plastic,hardening=kinematic\n250,0\n270,.1\n290,.2",
          "*Plastic,hardening=kinematic,rate=1\n250,0\n270,.1",
          "*Plastic,hardening=multilinear kinematic\n250,0\n255,.1\n280,.2",
          "*Plastic,hardening=multilinear "
          "kinematic\n250,0,20\n260,.1,20\n265,.2,20\n180,0,200\n190,.1,200",
          "*Plastic,hardening=combined,number backstresses=11\n250,0\n280,.1",
          "*Plastic,hardening=combined,datatype=parameters\n250,10,-1",
          "*Plastic,hardening=combined,datatype=parameters\n250,10,1\n251,11,1",
          "*Plastic,hardening=combined,datatype=parameters,number "
          "backstresses=4\n250,10,1,11,2,12,3,13",
          "*Plastic,hardening=combined,datatype=stabilized\n250,0,-.05\n270,."
          "02,-.05",
          "*Plastic\n250,0\n*Cyclic Hardening,parameters\n250,-30,2",
          "*Plastic,hardening=combined,datatype=parameters\n250,100,0\n*Cyclic "
          "Hardening,parameters\n250,-251,2"})
      CHECK(!InpProperties::read(elasticInput + bad).available());
    qInfo("E07N PASS kinematic, multilinear, half cycle, stabilized, up to ten "
          "backstresses, cyclic table and parameters, units and round trips");
  }
  {
    QFile file("tests/fixtures/cae/e07-johnson-cook.inp");
    CHECK(file.open(QIODevice::ReadOnly));
    auto deck = InpProperties::read(file.readAll());
    CHECK(deck.available());
    auto steel = deck.materials["STEEL"].parameters("MPa", "kg/m³");
    auto b = steel["cae_behavior"].toMap();
    auto t = PlasticTable::fromBehavior(b);
    CHECK(t.johnson() &&
          b["data"] == "350000000, 500000000, 0.3, 1.1, 1500, 20" &&
          b["plastic_johnson_rate"] == "0.025, 1" &&
          steel["type"] == "AbaqusMaterial");
    auto reread =
        InpProperties::read(elasticInput + t.keywords().join("\n").toUtf8());
    CHECK(reread.available() &&
          reread.materials["STEEL"].plastic.behavior() == b);
    const QByteArray header = "*Plastic, hardening=JohnsonCook\n";
    const QByteArray rate = "\n*Rate Dependent, type=Johnson Cook\n";
    for (auto line : {"350,500,.3", "350,500,.3,0,,", "350,500,.3,,1500,20",
                      "3.5D2,5D2,.3,1,1500,-20"}) {
      auto plain = InpProperties::read(elasticInput + header + line);
      CHECK(plain.available());
      auto law = plain.materials["STEEL"].plastic;
      CHECK(law.rateLaw.empty() && law.keywords().size() == 2);
      auto back = InpProperties::read(elasticInput +
                                      law.keywords().join("\n").toUtf8());
      CHECK(back.available() &&
            back.materials["STEEL"].plastic.behavior() == law.behavior());
    }
    auto valid = elasticInput + header + "350,500,.3";
    auto thermal = InpProperties::read(valid + rate + "2.5D-2,1D-3,");
    CHECK(
        thermal.available() &&
        thermal.materials["STEEL"].plastic.behavior()["plastic_johnson_rate"] ==
            "0.025, 0.001");
    for (auto bad :
         {"350,500", "350,500,.3,1", "350,500,.3,1,1500", "350,500,.3,1,20,20",
          "350,500,.3,1,20,50", "350,500,.3,1,1500,20,8",
          "350,500,.3\n350,500,.3", "350,-500,.3", "350,500,nan"})
      CHECK(!InpProperties::read(elasticInput + header + bad).available());
    for (auto bad :
         {"", ".01", "-.2,1", ".2,0", ".2,inf", ".2,1,20", ".2,1\n.2,2",
          ".2,1\n*Rate dependent, type=Johnson Cook\n.2,2"})
      CHECK(!InpProperties::read(valid + rate + bad).available());
    CHECK(!InpProperties::read(elasticInput + rate + ".2,1").available());
    CHECK(!InpProperties::read(valid + "\n*Rate dependent, type=power law\n1,2")
               .available());
    CHECK(!InpProperties::read(
               elasticInput +
               "*Plastic,hardening=Johnson Cook,rate=1\n350,500,.3")
               .available());
    qInfo("E07O PASS Johnson-Cook units, optional temperatures, rate "
          "parameters, validation and keyword round trips");
  }
  {
    QFile file("tests/fixtures/cae/e07-rate.inp");
    CHECK(file.open(QIODevice::ReadOnly));
    auto deck = InpProperties::read(file.readAll());
    CHECK(deck.available());
    auto b = deck.materials["STEEL"]
                 .parameters("MPa", "kg/m³")["cae_behavior"]
                 .toMap();
    auto r = b["rate_dependent"].toMap();
    CHECK(b["data"] == "250000000, 0\n280000000, 0.1" &&
          r["type"] == "POWER LAW" && r["temperature"].toBool() &&
          r["fields"].toInt() == 1 &&
          r["data"] == "40, 5, 20, 1\n60, 4, 200, 1");
    const QByteArray iso = "*Plastic\n250,0\n";
    const QByteArray combo = "*Plastic,hardening=combined\n210,0\n230,.01\n";
    const QByteArray cyclic = "*Cyclic Hardening\n200,0\n220,.1\n";
    const QByteArray ratios =
        "*Rate Dependent,type=Yield "
        "Ratio,dependencies=1\n1,0,,1\n1.2,5,,1\n1,0,,2\n1.5,8,,2\n";
    for (const auto &body :
         {iso + ratios, combo + cyclic + ratios,
          combo + "*Rate Dependent\n40,5\n" + cyclic,
          iso + "*Rate Dependent, type=Johnson Cook\n.02,1\n",
          iso + "*RateDependent,dependencies=5\n4D1,5,25,1,2,3,4,5",
          combo + cyclic + "*Cyclic Hardening,rate=10\n230,0\n245,.1\n",
          iso + "*Rate Dependent,type=yield "
                "ratio\n1,0,20\n1.2,3,20\n1,0,100\n1.1,3,100"}) {
      auto src = InpProperties::read(elasticInput + body);
      CHECK(src.available());
      auto original = src.materials["STEEL"]
                          .parameters("MPa", "kg/m³")["cae_behavior"]
                          .toMap();
      auto table = PlasticTable::fromBehavior(original);
      auto lines = table.keywords();
      CHECK(!lines.empty());
      if (original.contains("cyclic_hardening")) {
        auto child =
            PlasticTable::fromBehavior(original["cyclic_hardening"].toMap());
        lines << child.keywords();
        if (child.rate)
          CHECK(child.rows.size() == 4 &&
                lines.contains("*CYCLIC HARDENING, RATE=10"));
      }
      if (body.contains(",,1"))
        CHECK(lines.contains("1.2, 5, , 1"));
      auto back = InpProperties::read(elasticInput + lines.join("\n").toUtf8());
      CHECK(back.available());
      auto restored = back.materials["STEEL"]
                          .parameters("Pa", "kg/m³")["cae_behavior"]
                          .toMap();
      CHECK(restored == original);
    }
    for (auto bad :
         {"*Rate Dependent\n0,2", "*Rate Dependent\n20,-1",
          "*Rate Dependent\n20,5\n30,6",
          "*Rate Dependent,dependencies=1\n40,5,2",
          "*Rate Dependent,dependencies=6\n40,5,,1,2,3,4,5,6",
          "*Rate Dependent, type=yield ratio\n1,0\n1.2,5\n1.3,5",
          "*Rate Dependent, type=yield ratio\n1.5,0",
          "*Rate Dependent, type=yield ratio\n1,-1",
          "*Rate Dependent\n40,5,200\n45,5,25",
          "*Rate Dependent\n40,5\n*Rate Dependent\n50,6",
          "*Rate Dependent, type=Johnson Cook\n.02,1,20",
          "*Rate Dependent,type=other\n1,2", "*Rate Dependent,foo=1\n2,3"})
      CHECK(!InpProperties::read(elasticInput + iso + bad).available());
    for (const auto &bad :
         {combo + "*Rate Dependent,type=Johnson Cook\n.02,1",
          combo + "*Cyclic Hardening,parameters,rate=10\n250,2,1",
          combo + cyclic + "*Cyclic Hardening,rate=10\n230,0\n" + ratios,
          combo + ratios + "*Cyclic Hardening,rate=1\n230,0",
          iso + "*Plastic,rate=1\n250,0\n" + ratios,
          iso + ratios + "*Plastic,rate=1\n250,0"})
      CHECK(!InpProperties::read(elasticInput + bad).available());
    qInfo("E07P PASS rate law compatibility, independent units, temperatures, "
          "fields, cyclic rates, keyword and behavior round trips");
  }
  {
    QFile file("tests/fixtures/cae/e07-recovery.inp");
    CHECK(file.open(QIODevice::ReadOnly));
    auto deck = InpProperties::read(file.readAll());
    CHECK(deck.available());
    auto steel = deck.materials["STEEL"].parameters("MPa", "kg/m³");
    auto b = steel["cae_behavior"].toMap();
    CHECK(PlasticKeywords::managed(b) &&
          b["plastic_static_recovery"].toBool() &&
          b["plastic_backstresses"] == 2);
    CHECK(b["data"] == "250000000, 15000000000, 120, 0.01, 90000000, 3, "
                       "2500000000, 2, 0.02, 60000000, 4, 300");
    b["conductivity"] = 10.;
    const auto original = PlasticKeywords::blocks(b);
    CHECK(original.size() == 1 && original[0].contains("STATIC RECOVERY") &&
          original[0].contains("2500000000, 2\n0.02, 60000000"));
    auto draft = original;
    draft[0].replace("90000000", "95000000");
    draft << "*Rate Dependent,type=chaboche\n,120000000,5,300";
    QVariantMap edited, restored;
    CHECK(PlasticKeywords::parse(draft, b, edited).isEmpty());
    CHECK(edited["rate_dependent"].toMap()["data"] == "1, 120000000, 5, 300" &&
          edited["conductivity"] == 10. &&
          PlasticKeywords::base(edited) == original);
    CHECK(PlasticKeywords::parse(original, edited, restored).isEmpty() &&
          restored == b);
    CHECK(!PlasticKeywords::parse({original[0] + "\n*Step"}, b, restored)
               .isEmpty() &&
          restored == b);
    CHECK(!PlasticKeywords::parse({original[0], "*Elastic\n1,.1"}, b, restored)
               .isEmpty());
    CHECK(
        PlasticKeywords::parse(
            {original[0], "*Rate Dependent,type=Chaboche\n1,0,2"}, b, restored)
            .contains("第 2 块第 2 行"));
    auto ch = InpProperties::read(elasticInput +
                                  "*Plastic\n210,0\n*Rate "
                                  "Dependent,type=Chaboche,dependencies=5\n,"
                                  "120,5,,1,2,3,4\n5\n2,130,6,,1,2,3,4\n6");
    CHECK(ch.available());
    auto behavior = ch.materials["STEEL"]
                        .parameters("MPa", "kg/m³")["cae_behavior"]
                        .toMap();
    auto law = behavior["rate_dependent"].toMap();
    CHECK(law["type"] == "CHABOCHE" &&
          law["data"] ==
              "1, 120000000, 5, 1, 2, 3, 4, 5\n2, 130000000, 6, 1, 2, 3, 4, 6");
    auto cards = PlasticKeywords::blocks(behavior);
    CHECK(cards.size() == 2 && cards[1].contains("5, , 1, 2, 3, 4\n5"));
    CHECK(PlasticKeywords::parse(cards, behavior, restored).isEmpty() &&
          restored == behavior);
    const QByteArray header =
        "*Plastic,hardening=combined,data type=parameters,static recovery";
    QStringList values{"250"};
    for (int k = 0; k < 10; ++k)
      values << "15000" << "120" << "0.05" << "90" << "3";
    values << "" << "1" << "2" << "3" << "4" << "5";
    QStringList rows;
    for (int i = 0; i < values.size(); i += 8)
      rows << values.mid(i, 8).join(",");
    auto ten = InpProperties::read(elasticInput + header +
                                   ",number backstresses=10,dependencies=5\n" +
                                   rows.join("\n").toUtf8());
    CHECK(ten.available());
    auto t = ten.materials["STEEL"].plastic;
    CHECK(t.recovery && t.width() == 56 && t.keywords().size() == 9);
    auto copy =
        InpProperties::read(elasticInput + t.keywords().join("\n").toUtf8());
    CHECK(copy.available() &&
          copy.materials["STEEL"].plastic.behavior() == t.behavior());
    for (auto bad :
         {"250,15000,120", "250,15000,120,-.01,90,3", "250,15000,120,.01,0,3",
          "250,15000,120,.01,90,0", "250,15000,120,.01,90,3,20,5"})
      CHECK(
          !InpProperties::read(elasticInput + header + "\n" + bad).available());
    for (auto bad :
         {"*Plastic,static recovery\n250,0",
          "*Plastic,hardening=combined,static recovery\n250,0\n260,.1",
          "*Plastic,hardening=combined,static recovery=yes,data "
          "type=parameters\n250,15000,120,.01,90,3",
          "*Plastic\n250,0\n*Rate Dependent,type=Chaboche\n1,0,3",
          "*Plastic\n250,0\n*Rate Dependent,type=Chaboche\n0,2,3",
          "*Plastic\n250,0\n*Rate "
          "Dependent,type=Chaboche,dependencies=5\n1,20,3,10,1,2,3,4"})
      CHECK(!InpProperties::read(elasticInput + bad).available());
    qInfo("E07Q PASS static recovery, ten backstresses, Chaboche units, "
          "continuation, keyword guards, discard and round trips");
  }
  {
    QFile file("tests/fixtures/cae/e07-buffers.inp");
    CHECK(file.open(QIODevice::ReadOnly));
    auto deck = InpProperties::read(file.readAll());
    CHECK(deck.available());
    auto b = deck.materials["STEEL"]
                 .parameters("MPa", "kg/m³")["cae_behavior"]
                 .toMap();
    auto original = PlasticKeywords::blocks(b);
    CHECK(original.size() == 25 && original[0].contains("250000000, 0") &&
          original[24].contains("274000000, 0"));
    auto draft = original;
    draft[0].replace("250000000", "252000000");
    draft[24].replace("274000000", "276000000");
    QVariantMap edited, generated;
    CHECK(PlasticKeywords::parse(draft, b, edited).isEmpty());
    CHECK(PlasticKeywords::generated(edited, generated).isEmpty() &&
          generated == b);
    auto m = original;
    m[12].replace("262000000", "265000000");
    auto property = [&](const QStringList &rows) {
      auto result =
          InpProperties::read(elasticInput + rows.join("\n").toUtf8());
      return result.materials["STEEL"].plastic.behavior();
    };
    generated = property(m);
    CHECK(PlasticKeywords::mergeProperty(edited, generated).isEmpty() &&
          !PlasticKeywords::hasConflicts(generated));
    auto combined = draft;
    combined[12] = m[12];
    CHECK(PlasticKeywords::blocks(generated) == combined &&
          PlasticKeywords::base(generated) == m);
    m[24].replace("274000000", "278000000");
    auto collision = property(m);
    CHECK(PlasticKeywords::mergeProperty(generated, collision).isEmpty() &&
          PlasticKeywords::hasConflicts(collision));
    auto marked = PlasticKeywords::display(collision);
    CHECK(marked.size() == 25 && marked[0] == draft[0] && marked[12] == m[12] &&
          marked[24].contains(m[24]) && marked[24].contains(draft[24]) &&
          marked[24].count("*Conflicts") == 2);
    QVariantMap resolved;
    CHECK(!PlasticKeywords::parse(marked, collision, resolved).isEmpty());
    marked[24] = draft[24];
    CHECK(PlasticKeywords::parse(marked, collision, resolved).isEmpty() &&
          !PlasticKeywords::hasConflicts(resolved) &&
          PlasticKeywords::blocks(resolved) == combined);
    CHECK(PlasticKeywords::base(resolved) == m);
    QVariantMap reset;
    CHECK(PlasticKeywords::parse(m, collision, reset).isEmpty() &&
          reset == property(m));
    CHECK(PlasticKeywords::merge(original, draft, draft) == draft);
    auto extra = original;
    extra.insert(1, "*PLASTIC, RATE=0.5\n251000000, 0");
    auto moved = PlasticKeywords::merge(original, extra, m);
    CHECK(moved.size() == 26 && moved[1] == extra[1] && moved[13] == m[12] &&
          moved[25] == m[24]);
    m.removeLast();
    auto deleted = PlasticKeywords::merge(original, draft, m);
    CHECK(deleted.size() == 25 && PlasticKeywords::conflict(deleted.last()));
    qInfo("E07R PASS rate-keyed merge, independent and overlapping changes, "
          "inserted and removed curves, conflict guard, resolution and reset");
  }
  {
    QFile file("tests/fixtures/cae/e07-fields.inp");
    CHECK(file.open(QIODevice::ReadOnly));
    auto deck = InpProperties::read(file.readAll());
    CHECK(deck.available());
    auto &plastic = deck.materials["STEEL"].plastic;
    CHECK(plastic.rows.size() == 2 && plastic.fields == 14 &&
          !plastic.temperature && plastic.rows.last().size() == 16 &&
          plastic.rows.first().last() == "14");
    CHECK(plastic.rateLaw.fields == 14 && plastic.rateLaw.temperature &&
          plastic.rateLaw.rows.size() == 2 &&
          plastic.rateLaw.rows.last().size() == 17 &&
          plastic.rateLaw.rows.last().last() == "24");
    for (int n : {5, 6, 12, 13, 14, 21, 22, 37, 256}) {
      auto deps = ", DEPENDENCIES=" + QByteArray::number(n) + "\n";
      auto line = [n](QByteArray data) {
        for (int i = 1; i <= n; ++i)
          data += "," + QByteArray::number(i);
        auto cols = data.split(',');
        QByteArray out;
        for (int i = 0; i < cols.size(); i += 8)
          out += cols.mid(i, 8).join(',') + "\n";
        return out;
      };
      QByteArray iso = "*Plastic" + deps + line("250,0,") + line("280,.1,");
      QByteArray combo = "*Plastic,hardening=combined,data type=stabilized" +
                         deps + line("250,0,0.2,300") + line("280,.1,0.2,300");
      for (auto cards :
           {iso + "*Rate Dependent" + deps + line("20,5,"),
            iso + "*Rate Dependent,type=Chaboche" + deps + line("1,30,4,400"),
            iso + "*Rate Dependent,type=yield ratio" + deps + line("1,0,"),
            combo + "*Cyclic Hardening,parameters" + deps + line("230,40,1,"),
            combo + "*Cyclic Hardening" + deps + line("230,0,310")}) {
        auto read = InpProperties::read(elasticInput + cards);
        CHECK(read.available());
        auto behavior = read.materials["STEEL"]
                            .parameters("MPa", "kg/m³")["cae_behavior"]
                            .toMap();
        auto blocks = PlasticKeywords::blocks(behavior);
        CHECK(blocks.size() == 2);
        for (const auto &s : blocks.join("\n").split('\n'))
          CHECK(s.startsWith('*') || s.split(',').size() <= 8);
        QVariantMap roundtrip;
        CHECK(PlasticKeywords::parse(blocks, behavior, roundtrip).isEmpty() &&
              roundtrip == behavior);
      }
    }
    QByteArray first =
        "*Plastic,dependencies=14\n250,0,,1,2,3,4,5\n6,7,8,9,10,11,12,13\n";
    for (auto suffix :
         {"", "14,15", "bad", "*Density\n9",
          "14\n*Rate "
          "Dependent,dependencies=14\n20,5,,1,2,3,4,5\n6,7,8,9,10,11,12,13\n"})
      CHECK(!InpProperties::read(elasticInput + first + suffix).available());
    CHECK(
        !InpProperties::read(elasticInput + "*Plastic,dependencies=257\n250,0")
             .available());
    qInfo("E07S PASS 5 to 256 fields, three hardening/rate cards, units, blank "
          "temperature, full continuation lines, invalid tails and round trip");
  }
  {
    xy::Series series;
    QList<QStringList> rows{
        {"1", "3.2D8"}, {"0", "2.5e8"}, {"1", "3.1E8"}, {"", ""}};
    auto read = [&](int x, int y) {
      return series.read(rows.size(), x, y,
                         [&](int r, int c) { return rows.at(r).at(c); });
    };
    CHECK(read(0, 1).isEmpty());
    CHECK(series.points ==
          QList<QPointF>({{1, 320000000}, {0, 250000000}, {1, 310000000}}));
    auto points = series.points;
    rows[2][1] = "";
    CHECK(read(0, 1).contains("第 3 行") && series.points == points);
    rows[2][1] = "1e400";
    CHECK(!read(0, 1).isEmpty() && series.points == points);
    CHECK(!read(0, 0).isEmpty());
    rows.clear();
    CHECK(!read(1, 0).isEmpty() && series.points == points);
    xy::Axis axis{50, 50};
    CHECK(axis.fraction(50) == .5 && axis.divisions(8) == 0);
    xy::Axis strain{0, .08};
    CHECK(strain.divisions(7) == 8 && strain.tick(1. / 8) == .01);
    axis.include(-1e308);
    axis.include(1e308);
    CHECK(axis.fraction(0) == .5 && axis.fraction(-1e308) == 0 &&
          axis.fraction(1e308) == 1 && axis.tick(.5) == 0);
    qInfo("E07T PASS ordered XY pairs, incomplete and nonfinite rejection, "
          "atomic capture, constant and extreme axes");
  }
  {
    xy::Plots p;
    p.byView[0] = {"A"};
    p.byView[1] = p.byView[0];
    p.byView[0].append("B");
    p.byView[0].swap(p.byView[1]);
    CHECK(p.byView[0] == QStringList{"A"} && p.byView[1].size() == 2);
    p.byView[3] = p.byView[1];
    p.rename("A", "C");
    CHECK(p.byView[0].first() == "C" && p.byView[1].first() == "C");
    p.prune({{"B", {}}});
    CHECK(p.byView[0].empty() && p.byView[1] == QStringList{"B"});
    CHECK(p.byView[3] == QStringList{"B"});
    p.byView.remove(1);
    CHECK(p.byView.size() == 2 && p.byView.contains(3));
    qInfo("E07Z PASS sparse viewport identities, shared rename and prune");
    qInfo("E07U PASS independent plot selection, shared rename and removal");
  }
  {
    xy::Scale scale;
    xy::Axis out;
    scale.kind = xy::Scale::Log;
    CHECK(scale.resolve({1, 1000}, out).isEmpty() && out.low == 0 &&
          out.high == 3);
    CHECK(!scale.resolve({0, 1}, out).isEmpty() && out.high == 3);
    scale.kind = xy::Scale::Db10;
    scale.reference = 10;
    CHECK(scale.resolve({1, 100}, out).isEmpty() && out.low == -10 &&
          out.high == 10);
    scale.kind = xy::Scale::Db20;
    CHECK(scale.resolve({1, 100}, out).isEmpty() && out.high == 20);
    scale.reference = 0;
    CHECK(!scale.resolve({1, 100}, out).isEmpty());
    scale = {};
    scale.autoMax = false;
    scale.max = 0;
    CHECK(!scale.resolve({0, 1}, out).isEmpty());
    scale.mode = xy::Scale::Increment;
    scale.max = .08;
    scale.increment = .03;
    CHECK(scale.resolve({0, .04}, out).isEmpty());
    auto t = scale.ticks(out, 3);
    CHECK(t.size() == 3 && std::abs(out.tick(t[2]) - .06) < 1.e-14);
    scale.increment = 1.e-12;
    CHECK(!scale.resolve({0, .04}, out).isEmpty());
    scale.mode = xy::Scale::Count;
    scale.count = 5;
    CHECK(scale.ticks(out, 9).size() == 5);
    xy::NumberLabel label{xy::NumberLabel::Engineering, 2};
    CHECK(label.text(250000000) == "250.00e+6" &&
          label.text(-.002) == "-2.00e-3");
    CHECK(label.text(999.999) == "1.00e+3");
    qInfo("E07V PASS linear, log10, dB reference, atomic invalid bounds, "
          "partial intervals, density guard and engineering format");
  }
  {
    xy::GridLayout grid;
    const QRectF box(30, 20, 800, 400);
    CHECK(grid.place(box) == box);
    grid.mode = xy::GridLayout::Square;
    grid.position.alignment = 8;
    CHECK(grid.place(box) == QRectF(530, 120, 300, 300));
    grid.mode = xy::GridLayout::Manual;
    grid.width = 50;
    grid.height = 25;
    for (int i = 0; i < 9; ++i) {
      grid.position.alignment = i;
      CHECK(grid.place(box) ==
            QRectF(30 + i % 3 * 200, 20 + i / 3 * 150, 400, 100));
    }
    grid.position.move(box, {400, 100}, {-80, 500});
    CHECK(grid.place(box) == QRectF(30, 320, 400, 100));
    grid.position.move(box, {400, 100}, {330, 95});
    CHECK(grid.place({0, 0, 400, 200}) == QRectF(150, 37.5, 200, 50));
    CHECK(grid.position.place(box, {999, 999}) == box);
    xy::Extremes e({{3, 40}, {4, 10}, {1, 40}, {2, 20}});
    CHECK(e.low == QPointF(4, 10) && e.high == QPointF(3, 40));
    qInfo("E07W PASS grid sizing, nine anchors, clipping, drag and resize, "
          "ordered XY extrema");
  }
  {
    xy::Curves curves{{"A", {}}, {"B", {}}};
    QStringList names{"A", "B"};
    curves["B"].frequency = 2;
    curves["B"].line = false;
    CHECK(!xy::common(curves, names, &xy::Curve::frequency));
    CHECK(!xy::common(curves, names, &xy::Curve::line));
    CHECK(xy::common(curves, names, &xy::Curve::width) == 2);
    CHECK(curves["B"].marked(0) && !curves["B"].marked(1) &&
          curves["B"].marked(2));
    curves["B"].frequency = 0;
    CHECK(!curves["B"].marked(2));
    CHECK(xy::distanceToSegment({5, 3}, {0, 0}, {10, 0}) == 3);
    CHECK(xy::distanceToSegment({-1, 0}, {0, 0}, {10, 0}) == 1);
    CHECK(xy::distanceToSegment({3, 4}, {0, 0}, {0, 0}) == 5);
    CHECK(xy::distanceToSegment({1, 1}, {2, 2}, {0, 0}) == 0);
    qInfo("E07X PASS mixed attributes, marker cadence and hit distance on "
          "finite, reversed and degenerate segments");
  }
  {
    const QByteArray m = "*Material,name=A\n*Elastic\n10,0.2\n";
    const QByteArray sh = "*Shell Section,elset=S,material=A\n";
    const QByteArray mb = "*Membrane Section,elset=M,material=A\n";
    auto props = InpProperties::read(m + sh + "1.D-2,\n" + mb + "2.5,\n");
    CHECK(props.error.isEmpty() && props.sections.size() == 2);
    CHECK(props.sections[0].thickness == .01 && props.sections[0].points == 5);
    CHECK(props.sections[1].thickness == 2.5 && props.sections[1].points == 0);
    for (auto bad :
         {"0", "-1", "nan", "2,2", "2,4", "2,101", "2,3,4", "1\n1", ""})
      CHECK(!InpProperties::read(m + sh + bad + "\n").error.isEmpty());
    CHECK(!InpProperties::read(m + mb + "1,3\n").error.isEmpty());
    // Composite rows formerly rejected by the homogeneous-only reader.
    const QByteArray card = "*Shell Section,composite,elset=S";
    auto ply = InpProperties::read(m + card + "\n1,3,A\n");
    CHECK(ply.error.isEmpty() && ply.sections[0].composite &&
          ply.sections[0].plies.size() == 1 && ply.sections[0].thickness == 1);
    const auto layers =
        card + ", symmetric, layup=Test, section integration=GAUSS\n";
    auto stack =
        InpProperties::read(m + layers + "0.5,,a,30,Face\n1,7,A,-45,Core\n");
    CHECK(stack.error.isEmpty() && stack.sections.size() == 1);
    auto &s = stack.sections[0];
    CHECK(s.thickness == 3 && s.gauss && s.symmetric && s.plies.size() == 2);
    CHECK(s.plies.first().toMap()["integration_points"].toInt() == 2 &&
          s.plies.first().toMap()["material"] == "A");
    auto round = InpProperties::read(
        m + shell_plies::keywords(s.stack(), "S").join("\n").toUtf8());
    CHECK(round.error.isEmpty() && round.sections[0].stack() == s.stack());
    for (auto bad : {"", "1,3,B,0,X", "0,,A,0,X", "1,8,A,0,X", "1,,A,axis,X",
                     "1,,A,0,X\n2,,A,0,x", "1,,A,0,X\n1,,A,0,Sym_X", "1,,A"})
      CHECK(!InpProperties::read(m + layers + bad + "\n").error.isEmpty());
    CHECK(!InpProperties::read(m + card + ",material=A\n1,3,A\n")
               .error.isEmpty());
    CHECK(!InpProperties::read(m + card + "\n1,4,A\n").error.isEmpty());
    auto simpson = InpProperties::read(m + card + "\n0.2,,A\n");
    CHECK(simpson.error.isEmpty() &&
          simpson.sections[0].plies[0].toMap()["integration_points"].toInt() ==
              3);
    auto single = InpProperties::read(
        m +
        "*Shell Section,elset=S,material=A,section integration=Gauss\n0.5\n");
    CHECK(single.error.isEmpty() && single.sections[0].gauss &&
          single.sections[0].points == 3);
    const auto general = QByteArray("*Shell General Section,elset=S,");
    for (const auto &option : shell_plies::idealizations()) {
      auto header = general + "composite, symmetric, layup=Panel";
      if (!option.keyword.isEmpty())
        header += ", " + option.keyword.toUtf8();
      auto model = InpProperties::read(
          m + header + "\n0.25,99,A,30,Face\n0.125,,A,-30,Inner\n");
      CHECK(model.error.isEmpty() && model.sections.size() == 1);
      auto &section = model.sections[0];
      CHECK(section.preintegrated && section.composite &&
            section.thickness == .75 && section.idealization == option.id &&
            !section.plies[0].toMap().contains("integration_points"));
      auto data = section.parameters({}, "S");
      CHECK(!data.contains("section_integration") &&
            !data.contains("material"));
      auto deck = shell_plies::keywords(data, "S").join("\n").toUtf8();
      CHECK(deck.contains("0.25, , A, 30, Face") && !deck.contains("99"));
      auto restored = InpProperties::read(m + deck);
      CHECK(restored.error.isEmpty() &&
            restored.sections.front().stack() == section.stack());
    }
    for (auto invalid : {"material=A,smear all layers\n1",
                         "material=A,bending only,membrane only\n1",
                         "material=A,section integration=gauss\n1",
                         "composite,material=A\n1,,A", "material=A\n1,5",
                         "composite,layup=X\n1,,A", "user\n1",
                         "composite,bending only=YES\n1,,A"})
      CHECK(!InpProperties::read(m + general + invalid + "\n").error.isEmpty());
    CHECK(!InpProperties::read(m + "*Plastic\n1,0\n" + general +
                               "composite\n1,,A\n")
               .error.isEmpty());
    auto hom =
        InpProperties::read(m + general + "material=A,membrane only\n0.75\n");
    CHECK(hom.error.isEmpty() && hom.sections[0].points == 0 &&
          hom.sections[0].idealization == "MEMBRANE" &&
          !hom.sections[0].composite);
    {
      const QMap<QString, QSet<int>> sets{{"E:S", {4}}, {"N:TIP", {5, 6}}};
      const QMap<int, QList<int>> cells{{4, {1, 2, 3, 4, 5, 6}}};
      QMap<int, QList<double>> nodes;
      for (int i = 1; i <= 6; ++i)
        nodes[i] = {double(i), 0., 0.};
      auto bind = [&](QByteArray input) {
        auto p = InpProperties::read(m + input);
        if (!p.error.isEmpty())
          throw std::runtime_error(p.error.toStdString());
        p.bindThickness(sets, cells, nodes, false);
        return p.sections.first().parameters("A", "S");
      };
      const QByteArray field =
          "*Nodal Thickness\n1,0.5\n4,2\nTip,1.25D0\n*Nodal "
          "Thickness,generate\n1,4,3,1\n";
      const QByteArray header =
          "*Shell Section, elset=S, material=A, nodal thickness\n,7\n";
      auto h = bind(header + field);
      auto values = h.value("nodal_thickness").toMap();
      CHECK(values.size() == 6 && values["3"].toDouble() == 1.5 &&
            values["5"].toDouble() == 1.25 &&
            h["integration_points"].toInt() == 7);
      auto membrane = bind(
          "*Membrane Section,elset=S,material=A,nodal thickness\n,\n" + field);
      auto layered = bind(
          general + "composite,nodal thickness\n0.125,,A\n0.375,,A\n" + field);
      QMap<int, double> map;
      CHECK(shell_plies::mergeNodal(h, map).isEmpty() &&
            shell_plies::mergeNodal(membrane, map).isEmpty() &&
            shell_plies::mergeNodal(layered, map).isEmpty());
      auto exported =
          shell_plies::keywords(layered, "S") + shell_plies::nodalCards(map);
      CHECK(bind(exported.join("\n").toUtf8()) == layered && map.size() == 6);
      h["nodal_thickness"] = QVariantMap{{"4", 1.}};
      CHECK(!shell_plies::mergeNodal(h, map).isEmpty());
      for (auto bad :
           {"", "*Nodal Thickness\n1,0\n", "*Nodal Thickness\n1,-1\n",
            "*Nodal Thickness\n1,1\n2,1\n3,1\n4,1\n5,1\n",
            "*Nodal Thickness\nmissing,1\n",
            "*Nodal Thickness,generate\n1,4,3,1\n"}) {
        bool rejected = false;
        try {
          bind(header + bad);
        } catch (const std::runtime_error &) {
          rejected = true;
        }
        CHECK(rejected);
      }
      qInfo("E07BW PASS nodal field, NSET, interpolation, membrane, composite, "
            "shared conflict and missing nodes");
    }
    {
      const QByteArray table = "*Distribution Table,name=LT\nLENGTH,\n";
      const QByteArray definition =
          "*Distribution,name=Gauge,location=element,table=lt\n";
      const QByteArray variable =
          "*Shell Section,elset=S,material=A,shell thickness=gauge\n,7\n";
      const auto membrane = QByteArray(
          "*Membrane Section,elset=M,material=A,membrane thickness=GAUGE\n");
      auto bind = [&](const QByteArray &input) {
        auto p = InpProperties::read(m + input);
        if (!p.error.isEmpty())
          throw std::runtime_error(p.error.toStdString());
        p.bindThickness({{"E:TIP", {4, 6}}},
                        {{4, {1, 2, 3}}, {6, {4, 5, 6}}, {8, {7, 8, 9}}}, {},
                        false);
        return p;
      };
      auto model = bind(variable + membrane + table + definition +
                        ",0.75\nTip,1.25\n6,1.5D0\n");
      auto skin = model.sections[0].parameters("A", "S");
      auto film = model.sections[1].parameters("A", "M");
      auto field = skin.value("element_thickness").toMap();
      auto overrides = field.value("overrides").toMap();
      CHECK(model.sections[0].points == 7 &&
            model.sections[1].thickness == .75 &&
            film["element_thickness"] == field && field["name"] == "Gauge" &&
            field["default"].toDouble() == .75 && overrides.size() == 2 &&
            overrides["4"].toDouble() == 1.25 &&
            overrides["6"].toDouble() == 1.5 && !overrides.contains("8"));
      element_thickness::Fields all;
      CHECK(element_thickness::collect(skin, all).isEmpty() &&
            element_thickness::collect(film, all).isEmpty() && all.size() == 1);
      auto cards = element_thickness::cards(all).join("\n").toUtf8() + "\n";
      CHECK(cards.contains("LENGTH\n") &&
            cards.endsWith(", 0.75\n4, 1.25\n6, 1.5\n"));
      auto plies = bind(cards + general +
                        "composite,shell thickness=Gauge\n0.25,,A\n0.5,,A\n")
                       .sections[0]
                       .parameters({}, "S");
      CHECK(plies["element_thickness"] == field &&
            shell_plies::keywords(plies, "S")[0].contains(
                "shell thickness=Gauge"));
      auto changed = field;
      changed["default"] = 2.;
      film["element_thickness"] = changed;
      CHECK(!element_thickness::collect(film, all).isEmpty());
      skin["nodal_thickness"] = QVariantMap{{"1", 1.}};
      CHECK(!element_thickness::collect(skin, all).isEmpty());
      auto uniform = bind(table + definition + ",0.8\n" + membrane);
      CHECK(
          uniform.sections[0].elementValues.value("overrides").toMap().empty());
      CHECK(InpProperties::read(m +
                                "*Membrane Section,elset=M,material=A,nodal "
                                "thickness\n*Nodal Thickness\n1,1\n")
                .error.isEmpty());
      for (auto bad : QList<QByteArray>{
               variable, table + definition + "4,1\n" + variable,
               table + definition + ",1\n,2\n" + variable,
               table + definition + ",0\n" + variable,
               table + definition + ",1\n99,2\n" + variable,
               table + definition + ",1\nMissing,3\n" + variable,
               cards + "*Shell Section,elset=S,material=A,nodal "
                       "thickness,shell thickness=Gauge\n1\n",
               QByteArray("*Distribution Table,name=LT\nANGLE\n") + definition +
                   ",1\n" + variable}) {
        bool rejected = false;
        try {
          bind(bad);
        } catch (const std::runtime_error &) {
          rejected = true;
        }
        CHECK(rejected);
      }
      {
        const QByteArray fields =
            table + definition +
            ",0.25\nTip,0.5\n6,0.75\n"
            "*Distribution,name=Liner,table=LT,location=element\n,0.5\n4,0.25\n"
            "*Distribution,name=Total,table=LT,location=element\n,1\n4,2.25\n";
        const QByteArray rows = "gauge,,A,0,Outer\nLiner,,A,45,Inner\n";
        for (auto header : {QByteArray("*Shell Section,elset=S,"), general}) {
          auto spec =
              bind(header + "composite,layup=Shield,shell thickness=Total\n" +
                   rows + fields);
          const auto data = spec.sections[0].parameters({}, "S");
          const auto stack = data.value("plies").toList();
          CHECK(stack.size() == 2 && data["thickness"].toDouble() == .75);
          CHECK(element_thickness::localPlies(stack, "4") ==
                QList<double>({.5, .25}));
          CHECK(element_thickness::localPlies(stack, "6") ==
                QList<double>({.75, .5}));
          CHECK(element_thickness::localPlies(stack, "8") ==
                QList<double>({.25, .5}));
          CHECK(element_thickness::localPlies(stack, "4", 2.25) ==
                QList<double>({1.5, .75}));
          element_thickness::Fields seen;
          CHECK(element_thickness::collect(data, seen).isEmpty() &&
                seen.size() == 3);
          auto output =
              element_thickness::cards(seen) + shell_plies::keywords(data, "S");
          CHECK(output.join("\n").contains("Gauge, ") &&
                bind(output.join("\n").toUtf8())
                        .sections[0]
                        .parameters({}, "S") == data);
          seen["LINER"]["default"] = .625;
          auto delta = element_thickness::updatedReferences(data, seen);
          CHECK(
              delta["thickness"].toDouble() == .875 &&
              delta["plies"].toList().last().toMap()["thickness"].toDouble() ==
                  .625);
          auto bad =
              InpProperties::read(m + fields + header +
                                  "composite,layup=Shield,symmetric\n" + rows);
          CHECK(bad.error.contains("对称"));
          CHECK(!InpProperties::read(m + header + "composite,layup=Shield\n" +
                                     rows)
                     .error.isEmpty());
        }
        auto single = bind(fields + general + "composite\nGauge,,A\n0.5,,A\n");
        CHECK(element_thickness::localPlies(single.sections[0].plies, "6") ==
              QList<double>({.75, .5}));
        auto nodalLayer = InpProperties::read(
            m + fields + general +
            "composite,nodal thickness\nGauge,,A\n0.5,,A\n*Nodal "
            "Thickness\n1,2\n2,2\n3,2\n");
        CHECK(nodalLayer.error.isEmpty());
        nodalLayer.bindThickness({{"E:S", {4}}, {"E:TIP", {4, 6}}},
                                 {{4, {1, 2, 3}}, {6, {4, 5, 6}}},
                                 {{1, {}}, {2, {}}, {3, {}}}, false);
        CHECK(nodalLayer.sections[0].nodalValues.size() == 3);
        const QByteArray baseFrame =
            "*Orientation,name=Base,system=RECTANGULAR\n1,0,0,0,1,0\n3,5\n";
        const QByteArray warp = "*Orientation,name=Warp,definition="
                                "coordinates\n11,1,0,10,1,1,10,1,0\n2,-1.5D1\n";
        const QByteArray lay =
            "*Shell Section,elset=S,composite,orientation=base,layup=Panel\n";
        auto props = bind(lay + "0.25,,A,warp,Face\n0.5,,A,45,Back\n" +
                          baseFrame + warp);
        auto frameData = props.sections.first().parameters({}, "S");
        const auto base = frameData["orientation"].toMap();
        const auto first = frameData["plies"].toList().first().toMap();
        CHECK(base["name"] == "Base" && base["normal_axis"].toInt() == 3 &&
              base["rotation"].toDouble() == 5);
        CHECK(base["points"].toList().size() == 9 &&
              base["points"].toList().last().toDouble() == 0);
        CHECK(
            first["angle"].toDouble() == -15 &&
            shell_plies::frameName(first) == "Warp" &&
            first["orientation"].toMap()["points"].toList().at(6).toDouble() ==
                10);
        shell_plies::Frames frames;
        CHECK(shell_plies::collectFrames(frameData, frames).isEmpty() &&
              frames.size() == 2);
        CHECK(shell_plies::collectFrames(frameData, frames).isEmpty() &&
              frames.size() == 2);
        auto directionDeck = (shell_plies::frameCards(frames, {}) +
                              shell_plies::keywords(frameData, "S"))
                                 .join("\n")
                                 .toUtf8();
        CHECK(directionDeck.count("*Orientation,") == 2 &&
              directionDeck.contains("A, Warp, Face") &&
              bind(directionDeck).sections.first().parameters({}, "S") ==
                  frameData);
        auto baseOnly =
            bind(baseFrame + general + "composite,orientation=Base\n1,,A,-45\n")
                .sections.first()
                .parameters({}, "S");
        CHECK(baseOnly["orientation"] == base);
        auto conflict = base;
        conflict["normal_axis"] = 1;
        baseOnly["orientation"] = conflict;
        CHECK(!shell_plies::collectFrames(baseOnly, frames).isEmpty());
        for (auto bad : QList<QByteArray>{
                 lay + "1,,A,missing,Face\n" + baseFrame,
                 lay + "1,,A,0,Face\n" + warp,
                 lay + "1,,A,warp,Face\n" + baseFrame + warp + warp,
                 baseFrame + warp + general + "composite\n1,,A,Warp\n",
                 baseFrame + baseFrame, "*Orientation,name=bad\n1,0,0,2,0,0\n",
                 "*Orientation,name=bad\n1,0,0,0,1,0,1,0,0\n",
                 "*Orientation,name=bad\n1,0,0,0,1,0\n4,0\n",
                 "*Orientation,name=bad\n1,0,0,0,1,0\n3,nan\n",
                 "*Orientation,name=bad\n1,0,0,0,1,0\n3,AngleField\n",
                 "*Orientation,name=bad,system=cylindrical\n1,0,0,1,0,0\n",
                 "*Orientation,name=bad,system=spherical\n1,2,3,1,2,3\n",
                 "*Orientation,name=bad,system=cylindrical\n1,0,0,0,1,0,0,0,"
                 "0\n",
                 "*Orientation,name=bad,system=spherical\n1,0,0,0,1,0,0,0,0\n",
                 "*Orientation,name=bad,system=spherical\n0,0,0,0,inf,0\n",
                 "*Orientation,name=bad,system=unknown\n1,0,0,0,1,0\n",
                 "*Orientation,name=bad\n",
                 "*Orientation,name=Gauge\n1,0,0,0,1,0\n" + fields})
          CHECK(!InpProperties::read(m + bad).error.isEmpty());
        qInfo("E07CA PASS named frames, origin, reference and ply override, "
              "deduplication, invalid basis, conflicting cards and roundtrip");
        for (const QByteArray system :
             {QByteArray("CYLINDRICAL"), QByteArray("SPHERICAL")}) {
          const QByteArray frame =
              "*Orientation,name=Polar,system=" + system.toLower() +
              "\n-28,1,10,-28,0,10\n2,-20\n";
          for (auto head : {QByteArray("*Shell Section,elset=S,"), general}) {
            const bool pre = head == general;
            auto test =
                bind(head + "composite,orientation=Polar\n0.25,,A,-45\n" +
                     (pre ? "0.5,,A,15\n" : "0.5,,A,polar\n") + frame);
            auto data = test.sections.first().parameters({}, "S");
            const auto polar = data["orientation"].toMap();
            CHECK(polar["points"].toList() ==
                      QVariantList({-28., 1., 10., -28., 0., 10.}) &&
                  polar["system"].toString() == QString::fromLatin1(system));
            CHECK(polar["normal_axis"].toInt() == 2 &&
                  polar["rotation"].toDouble() == -20);
            if (!pre)
              CHECK(data["plies"].toList().last().toMap()["orientation"] ==
                    polar);
            shell_plies::Frames seen;
            CHECK(shell_plies::collectFrames(data, seen).isEmpty() &&
                  seen.size() == 1);
            auto bytes = (shell_plies::frameCards(seen, {}) +
                          shell_plies::keywords(data, "S"))
                             .join("\n")
                             .toUtf8();
            CHECK(bytes.contains("system=" + system +
                                 "\n-28, 1, 10, -28, 0, 10\n2, -20\n"));
            CHECK(bind(bytes).sections.first().parameters({}, "S") == data);
          }
        }
        qInfo("E07CB PASS cylindrical and spherical two-point frames, both "
              "integration modes, invalid poles, deduplication and roundtrip");
        const QByteArray twist =
            "*Distribution,name=Twist,location=element,table=AT\n,0\nTip,-"
            "3D1\n6,22.5\n*Distribution Table,name=AT\nANGLE,\n";
        for (auto head : {QByteArray("*Shell Section,elset=S,"), general}) {
          auto input = head +
                       "composite,layup=Panel\nGauge,,A,Twist,Outer\n0.5,,A,"
                       "twist,Inner\n" +
                       fields + twist;
          auto data = bind(input).sections.first().parameters({}, "S");
          auto stack = data["plies"].toList();
          CHECK(stack.size() == 2 && !data["symmetric"].toBool());
          for (auto row : stack) {
            auto ply = row.toMap();
            CHECK(ply["element_angle"].toMap()["quantity"] == "ANGLE" &&
                  ply["angle"].toDouble() == 0);
            CHECK(element_thickness::at(ply, "4", true) == -30 &&
                  element_thickness::at(ply, "6", true) == 22.5 &&
                  element_thickness::at(ply, "8", true) == 0);
          }
          element_thickness::Fields both;
          CHECK(element_thickness::collect(data, both).isEmpty() &&
                both.size() == 2);
          auto output = (element_thickness::cards(both) +
                         shell_plies::keywords(data, "S"))
                            .join("\n")
                            .toUtf8();
          CHECK(output.count("name=Twist,") == 1 &&
                output.contains("\nANGLE\n") && output.contains("\nLENGTH\n"));
          CHECK(bind(output).sections.first().parameters({}, "S") == data);
          both["TWIST"]["default"] = -15.;
          auto delta = element_thickness::updatedReferences(data, both);
          CHECK(delta["thickness"] == data["thickness"] &&
                delta["plies"].toList().size() == 2);
          for (auto row : delta["plies"].toList())
            CHECK(row.toMap()["angle"].toDouble() == -15);
          auto single = bind(head + "composite\n0.1,,A,Twist\n" + twist)
                            .sections.first()
                            .parameters({}, "S");
          element_thickness::Fields only;
          CHECK(element_thickness::collect(single, only).isEmpty() &&
                only.size() == 1 &&
                !element_thickness::cards(only).contains("LENGTH"));
          CHECK(element_thickness::variablePlies(single["plies"].toList()));
          auto invalid = only["TWIST"];
          invalid["default"] = "bad";
          only.clear();
          CHECK(
              !element_thickness::collectField(invalid, only, true).isEmpty());
          for (auto bad :
               {"composite,symmetric\n1,,A,Twist\n", "composite\n1,,A,Gauge\n",
                "composite\nTwist,,A,0\n", "composite\n1,,A,absent\n"})
            CHECK(!InpProperties::read(m + head + bad + twist + fields)
                       .error.isEmpty());
          for (auto bad : {",0\n,1\n", ",nan\n", ",inf\n", ",x\n", "4,0\n",
                           ",1\n4,oops\n"})
            CHECK(
                !InpProperties::read(m + head +
                                     "composite\n1,,A,Twist\n*Distribution "
                                     "Table,name=AT\nANGLE\n*Distribution,name="
                                     "Twist,location=element,table=AT\n" +
                                     bad)
                     .error.isEmpty());
        }
        qInfo(
            "E07BZ PASS ANGLE, signed and zero, defaults and ELSET precedence, "
            "LENGTH separation, symmetry, shared update and roundtrip");
        qInfo("E07BY PASS ply distributions, two integration modes, default, "
              "scaling, symmetry, shared change and roundtrip");
      }
      qInfo("E07BX PASS scalar LENGTH distribution, default, ELSET precedence, "
            "membrane without data, conflicts and roundtrip");
    }
    qInfo("E07BV PASS general shell, four idealizations, reserved column and "
          "incompatible options");
    qInfo("E07BU PASS ordered layers, symmetry, materials, names, integration "
          "and roundtrip");
    const QMap<QString, QSet<int>> sets{{"E:S", {1}}, {"E:M", {2}}};
    auto plan = props.assign(sets, {}, {1, 2, 3}, {{1, "S4R"}, {2, "M3D4"}});
    CHECK(plan.unassigned == 1 && plan.materialGroups.empty());
    for (auto bad : {"", "M3D4"}) {
      bool rejected = false;
      QMap<int, QString> types{{2, "M3D4"}};
      if (*bad)
        types[1] = bad;
      try {
        props.assign(sets, {}, {1, 2, 3}, types);
      } catch (const std::runtime_error &e) {
        rejected = QString::fromUtf8(e.what()).contains("单元 1");
      }
      CHECK(rejected);
    }
    qInfo("E07BT PASS thickness, Simpson defaults, card and family checks");
  }
  auto pair = InpProperties::read("*Part,name=Block\n" + elasticInput);
  QMap<QString, QString> owners{
      {"LEFT", "BLOCK"}, {"RIGHT", "BLOCK"}, {"OTHER", "AUX"}};
  QMap<QString, QSet<int>> sets{
      {"E:LEFT.A", {1}}, {"E:RIGHT.A", {2}}, {"E:OTHER.A", {3}}};
  auto split = pair.assign(sets, owners, {1, 2, 3});
  CHECK(split.materialGroups["STEEL"].join(" ") == "LEFT.A RIGHT.A" &&
        split.physicalTags[1] == 1 && split.physicalTags[2] == 2 &&
        split.physicalTags[3] == 3 && split.unassigned == 1);
  auto flat = elastic.assign({{"E:A", {4, 9}}}, {}, {4, 9});
  CHECK(flat.unassigned == 0 && flat.groups.size() == 1 &&
        flat.physicalTags[9] == 1);
  auto rejects = [&](auto props, const auto &groups) {
    try {
      props.assign(groups, owners, {1, 2, 3});
    } catch (const std::runtime_error &) {
      return true;
    }
    return false;
  };
  auto missing = sets;
  missing.remove("E:LEFT.A");
  CHECK(rejects(pair, missing));
  {
    auto overlap = pair;
    overlap.sections.append(InpProperties::Solid{"Block", "B", "COPPER"});
    QMap<QString, QSet<int>> regions{{"E:LEFT.A", {1, 2}},
                                     {"E:LEFT.B", {2, 3}},
                                     {"E:RIGHT.A", {4, 5}},
                                     {"E:RIGHT.B", {5, 6}},
                                     {"N:GMP_SHARED_1", {9}}};
    auto map = overlap.assign(regions, owners, {1, 2, 3, 4, 5, 6});
    CHECK(map.overlapElements == 2 && map.groups.size() == 6 &&
          map.derived.size() == 6 && map.sectionGroups[0].size() == 4 &&
          map.sectionGroups[1].size() == 4 &&
          map.materialGroups["STEEL"].size() == 2 &&
          map.materialGroups["COPPER"].size() == 4 &&
          !map.groups.contains("GMP_SHARED_1"));
    for (int id = 1; id <= 6; ++id) {
      auto g = map.groups.at(map.physicalTags[id] - 1);
      CHECK(map.derived[g] == QSet<int>{id} &&
            map.materialGroups[id % 3 == 1 ? "STEEL" : "COPPER"].contains(g));
    }
    overlap.sections.append(InpProperties::Solid{"Block", "C", "TIN"});
    regions["E:LEFT.C"] = {2};
    regions["E:RIGHT.C"] = {5};
    auto triple = overlap.assign(regions, owners, {1, 2, 3, 4, 5, 6});
    CHECK(triple.overlapElements == 2 &&
          triple.materialGroups["TIN"].size() == 2 &&
          triple.materialGroups["COPPER"].size() == 2 &&
          triple.materialGroups["TIN"].contains(
              triple.groups.at(triple.physicalTags[2] - 1)));
    qInfo("E07F PASS disjoint physical regions, dual instance, triple overlap, "
          "last assignment and name collision");
  }
  {
    QFile deck("tests/fixtures/cae/e07-repeat.inp");
    CHECK(deck.open(QIODevice::ReadOnly));
    auto raw = deck.readAll();
    auto repeat = InpProperties::read(raw);
    CHECK(repeat.error.isEmpty() && repeat.sections.size() == 2 &&
          repeat.sections[0].label == "Bar-All" &&
          repeat.sections[1].label == "Bar-All-2" &&
          repeat.sections[1].sourceLine > repeat.sections[0].sourceLine);
    auto plan = repeat.assign({{"E:L.ALL", {1, 2}}, {"E:R.ALL", {3}}},
                              {{"L", "BAR"}, {"R", "BAR"}}, {1, 2, 3});
    CHECK(plan.overlapElements == 3 && plan.groups.size() == 2 &&
          plan.sectionGroups[0] == plan.sectionGroups[1] &&
          plan.materialGroups["STEEL"].empty() &&
          plan.materialGroups["COPPER"].size() == 2 &&
          plan.physicalTags[1] != plan.physicalTags[3]);
    raw.replace("*End Part",
                "*Solid Section,elset=All-2,material=Steel\n,\n*End Part");
    auto collision = InpProperties::read(raw);
    CHECK(collision.error.isEmpty() && collision.sections.size() == 3 &&
          collision.sections[1].label == "Bar-All-3" &&
          collision.sections[2].label == "Bar-All-2");
    qInfo("E07H PASS repeated ELSET, instance isolation, reserved names and "
          "source order");
  }
  pair.sections.append(pair.sections.first());
  CHECK(rejects(pair, sets));
  qInfo("E07C PASS scoped and flat sets, missing, unassigned, conflicting "
        "assignments");
  auto history = InpAnalysis::read(
      "*Boundary\nBASE,1,2\n*Step, name=Heat, INC=321, "
      "NLGEOM=NO\n*Static\n2.5D-2, 2.,,0.4\n*Boundary\nHold,3,,0.\n*End "
      "Step\n*Step\n*Static,DIRECT\n0.1,1\n*End Step");
  CHECK(history.warning.isEmpty() && history.steps.size() == 2 &&
        history.restraints.size() == 2);
  auto automatic = history.steps.first().params;
  CHECK(history.steps.first().name == "Heat" &&
        automatic["dt"].toDouble() == .025 &&
        automatic["num_steps"].toInt() == 321 &&
        automatic["dtmin"].toDouble() == 2e-5 &&
        automatic["dtmax"].toDouble() == .4 &&
        history.steps.last().name == "Step-2" &&
        !history.steps.last().params.contains("timestepper_type"));
  CHECK(history.restraints[0].step == -1 && history.restraints[1].step == 0 &&
        history.restraints[1].set == "HOLD");
  auto defaults = InpAnalysis::read("*Step\n*Static\n*End Step");
  CHECK(defaults.steps.size() == 1 &&
        defaults.steps.first().params.value("dt").toDouble() == 1 &&
        defaults.steps.first().params.value("num_steps").toInt() == 100);
  auto thrust =
      InpAnalysis::read("*Step,amplitude=STEP\n*Static,direct\n.25,1.\n*"
                        "Cload\nTop,1,-2.0\nTop,2,1\nTop,3,1D4\n*End Step");
  CHECK(thrust.warning.isEmpty() && thrust.forces.size() == 3 &&
        thrust.forces.first().value == -2 && thrust.forces.last().axis == 3 &&
        thrust.forces.last().step == 0 && thrust.forces.last().value == 10000 &&
        thrust.forces.last().set == "TOP");
  {
    auto analysis = InpAnalysis::read(
        "*Step,name=Push,amplitude=STEP\n*Static\n*Cload\nJOINT,1,100\n"
        "JOINT,1,20\nJOINT,3,-30\nPAIRLOAD,1,10\nPAIRLOAD,3,30\n*End Step");
    QMap<QString, QSet<int>> sets{{"N:JOINT", {1, 2, 3}},
                                  {"N:PAIRLOAD", {1, 2}}};
    auto plan = analysis.resolveForces(sets, {});
    CHECK(plan.error.isEmpty() && plan.vectors.size() == 1 &&
          plan.vectors[0]["JOINT"].join(" ") == "120 0 -30" &&
          plan.vectors[0]["PAIRLOAD"].join(" ") == "10 0 30" &&
          plan.summary.join(" ").count("CF1 = 130") == 2 &&
          plan.summary.join(" ").count("CF3 = 0") == 2);
    CHECK(!analysis.resolveForces(sets, {{2, 1 << 3}}).error.isEmpty());
    CHECK(!analysis.resolveForces({}, {}).error.isEmpty());
    auto later = analysis;
    later.steps << InpAnalysis::Step{"Hold", {}};
    later.forces.last().step = 1;
    CHECK(later.resolveForces(sets, {}).error.contains("跨步"));
    analysis.forces = {{"JOINT", 0, 1, -1}, {"JOINT", 0, 1, 1}};
    auto zero = analysis.resolveForces(sets, {});
    CHECK(zero.error.isEmpty() && zero.vectors.isEmpty() &&
          zero.summary.join(" ").contains("抵消"));
    analysis.forces = {{"JOINT", 0, 1, 1e308}, {"PAIRLOAD", 0, 1, 1e308}};
    CHECK(!analysis.resolveForces(sets, {}).error.isEmpty());
    analysis.forces = {{"JOINT", 0, 1, 1e308}, {"JOINT", 0, 1, 1e308}};
    CHECK(!analysis.resolveForces(sets, {}).error.isEmpty());
    qInfo("E05E PASS same-step superposition, cancellation, restrained DOF, "
          "missing set, overflow and later step rejection");
  }
  {
    auto deck =
        QByteArray("*Step,name=Push,amplitude=step\n*Static,direct\n.25,1\n"
                   "*Cload\nA,1,120\nA,3,-30\n*End Step\n"
                   "*Step,name=Trim,amplitude=step\n*Static,direct\n.25,1\n*"
                   "Cload, op=mod\nA,1,60\n*End Step\n"
                   "*Step,name=Hold\n*Static,direct\n.25,1\n*End Step\n"
                   "*Step,name=Off,amplitude=step\n*Static,direct\n.25,1\n*"
                   "Cload,op=new\n*End Step\n"
                   "*Step,name=Return,amplitude=step\n*Static,direct\n.25,1\n*"
                   "Cload,op=NEW\nA,3,45\n*Cload,op=new\nB,2,10\n*End Step");
    QMap<QString, QSet<int>> sets{{"N:A", {1, 2, 3}}, {"N:B", {1, 2}}};
    auto resolve = [&](QByteArray source) {
      return InpAnalysis::read(source).resolveForces(sets, {});
    };
    auto plan = resolve(deck);
    CHECK(plan.error.isEmpty() && plan.vectors.size() == 2 &&
          plan.vectors[0]["A"].join(" ") == "120 0 -30" &&
          plan.vectors[4]["B"].join(" ") == "0 10 0");
    CHECK(plan.changes[qMakePair(0, QString("A"))].size() == 2 &&
          plan.changes[qMakePair(0, QString("A"))][1]["_cf_mask"] == 1 &&
          plan.changes[qMakePair(0, QString("A"))][1]["components"] ==
              "60 0 -30" &&
          plan.changes[qMakePair(0, QString("A"))][3]["_active"] == false &&
          plan.vectors[4]["A"].join(" ") == "0 0 45");
    auto wrong = InpAnalysis::read(
        QByteArray(deck).replace("*Cload,op=new\nB", "*Cload\nB"));
    CHECK(!wrong.warning.isEmpty() && wrong.steps.isEmpty());
    CHECK(!resolve(QByteArray(deck).replace("A,1,120", "A,1,100\nA,1,20"))
               .error.isEmpty());
    auto repeated = resolve(QByteArray(deck)
                                .replace("A,1,120", "A,1,100\nA,1,20")
                                .replace("op=mod", "op=new"));
    CHECK(repeated.error.isEmpty() &&
          repeated.vectors[1]["A"].join(" ") == "60 0 0");
    auto joint = resolve(QByteArray(deck).replace("A,1,60", "B,1,60"));
    CHECK(joint.error.isEmpty() &&
          joint.summary.join(" ").count("CF1 = 180") == 2 &&
          joint.changes[qMakePair(1, QString("B"))][3]["_active"] == false);
    auto clear = resolve(QByteArray(deck).replace("A,1,60", "A,1,0"));
    CHECK(clear.error.isEmpty() &&
          clear.changes[qMakePair(0, QString("A"))][1]["components"] ==
              "0 0 -30");
    qInfo("E05F PASS MOD replaces one component, propagation, NEW clear and "
          "rebuild, overlapping sets, mixed OP and ambiguous redefinition");
  }
  {
    QFile file("tests/fixtures/cae/e05-force-ramp.inp");
    CHECK(file.open(QIODevice::ReadOnly));
    auto deck = file.readAll();
    auto a = InpAnalysis::read(deck);
    QMap<QString, QSet<int>> sets{{"N:JOINT", {1, 2, 3}}};
    auto plan = a.resolveForces(sets, {});
    CHECK(a.warning.isEmpty() && a.forces.size() == 4 && a.forces[0].ramp &&
          !a.forces[1].ramp && a.forces[2].ramp && a.forces[3].ramp &&
          a.steps[0].params["_cae_force_ramp"] == true);
    CHECK(plan.error.isEmpty() && plan.timed.size() == 2 &&
          plan.timed[0].params["force_ramp"] == true &&
          plan.timed[1].changes[2]["force_ramp"] == true &&
          plan.timed[1].changes[2]["function"].isNull() &&
          plan.timed[0].changes[3]["_cf_unload"] == true &&
          plan.timed[1].changes[3]["_active"] == false);
    auto step = InpAnalysis::read(QByteArray(deck).replace(
                                      "name=Off", "name=Off,amplitude=STEP"))
                    .resolveForces(sets, {});
    CHECK(!step.timed[0].changes[3].contains("_cf_unload") &&
          step.timed[0].changes[3]["_active"] == false);
    auto zero =
        InpAnalysis::read(QByteArray(deck).replace("Joint,1,-30", "Joint,1,0"))
            .resolveForces(sets, {});
    CHECK(zero.timed[0].changes[2]["_cf_unload"] == true &&
          !zero.timed[0].changes.contains(3));
    auto basic =
        InpAnalysis::read("*Step\n*Static\n*Cload\nTOP,1,10\n*End Step");
    CHECK(basic.warning.isEmpty() && basic.forces.size() == 1 &&
          basic.forces.first().ramp);
    auto ramped = grouped;
    auto &force = ramped.entries.last().params;
    force["force_ramp"] = true;
    force["_cae_updates"] =
        R"({"B":{"components":"-20 45 0","force_ramp":true},"C":{"_active":false,"_cf_unload":true}})";
    auto r = InputWorkflow::preview(ramped, {}, {});
    auto values = parse(r.text);
    CHECK(r.errors.isEmpty() && !values.isEmpty() &&
          r.text.count("type = TimePeriod") == 14 &&
          r.text.count("type = FunctionDiracSource") == 14 &&
          !r.text.contains("force_profile") &&
          values["Functions/gmp_cf_1/y"] == "0 120" &&
          values["Functions/gmp_cf_2/y"] == "0 -30" &&
          values["Functions/gmp_cf_3/y"] == "120 -20" &&
          values["Functions/gmp_cf_4/y"] == "0 45" &&
          values["Functions/gmp_cf_5/y"] == "-30 0" &&
          values["Functions/gmp_cf_6/y"] == "-20 0" &&
          values["Functions/gmp_cf_7/y"] == "45 0" &&
          values["Functions/gmp_cf_7/x"] == "4 6");
    CHECK(parse(InputWorkflow::preview(ramped, r.text, {}).text) == values);
    force.remove("force_ramp");
    force["function"] = "Short";
    force["_cae_updates"] =
        R"({"C":{"components":"0 0 10","force_ramp":true,"function":null}})";
    ramped.entries << ProjectModelEntry{"Short",
                                        {},
                                        "Short",
                                        "Functions",
                                        {},
                                        {{"type", "PiecewiseLinear"},
                                         {"x", "0 8"},
                                         {"y", "0 1"},
                                         {"_cae_time", "step"}}};
    auto local = InputWorkflow::preview(ramped, {}, {});
    CHECK(local.errors.empty() && local.text.contains("y = '30 0'") &&
          local.text.contains("y = '-7.5 10'"));
    ramped.entries.last().params["_cae_time"] = "total";
    auto total = InputWorkflow::preview(ramped, {}, {});
    CHECK(total.errors.empty() && total.text.contains("y = '60 0'") &&
          total.text.contains("y = '-15 10'"));
    ramped.entries.last().params["type"] = "ParsedFunction";
    CHECK(!InputWorkflow::preview(ramped, {}, {}).errors.empty());
    qInfo("E05I PASS static default, explicit ramp and instant, 3D vector "
          "reversal, local hold, total interpolation, OP=NEW decay, zero and "
          "regeneration");
  }
  for (auto unsupported :
       {"*Step\n*Static\n*Cload,amplitude=unknown\nTOP,1,10\n*End Step",
        "*Step,amplitude=STEP\n*Static\n*Cload\nTOP,4,10\n*End Step",
        "*Step,nlgeom=yes\n*Static\n*End Step",
        "*Step\n*Static\n-1,1\n*End Step", "*Step\n*Static\n.1,1",
        "*Transform,nset=Top\n1,0,0,0,1,0\n*Boundary\nTop,1,3",
        "*Boundary,op=NEW\nBASE,1,2", "*Boundary\nTop,1,3,2",
        "*Boundary\nB,4,6", "*Step\n*Static,Riks\n*End Step"}) {
    auto rejected = InpAnalysis::read(unsupported);
    CHECK(!rejected.warning.isEmpty() && rejected.steps.empty() &&
          rejected.restraints.empty());
  }
  qInfo("E07D PASS static increments, direct, defaults, node constraints, "
        "omissions");
  {
    QFile deck("tests/fixtures/cae/e07-displacement.inp");
    CHECK(deck.open(QIODevice::ReadOnly));
    auto input = deck.readAll();
    auto bc = InpAnalysis::read(input);
    CHECK(bc.warning.isEmpty() && bc.switchedBoundaries() &&
          bc.steps.size() == 3 && bc.restraints.size() == 6 &&
          bc.amplitudes.size() == 3);
    CHECK(bc.restraints[1].step == -1 && bc.restraints[3].step == 0 &&
          bc.restraints[3].amplitude == "LoadY" &&
          bc.restraints[4].amplitude == "Drift" &&
          bc.restraints.last().step == 2 && bc.restraints.last().first == 2 &&
          bc.restraints.last().amplitude == "Release" &&
          bc.amplitudes["DRIFT"].total && !bc.amplitudes["RELEASE"].total);
    auto bad = input;
    CHECK(
        !InpAnalysis::read(bad.replace("op=MOD", "op=NEW")).warning.isEmpty());
    bad = input;
    // Omitted amplitude now means a ramp. An explicit reference to a
    // missing table must still reject the entire analysis.
    auto omitted = InpAnalysis::read(bad.replace(",amplitude=Release", ""));
    CHECK(omitted.warning.isEmpty() && omitted.restraints.size() == 6 &&
          omitted.restraints.last().ramp &&
          omitted.restraints.last().magnitude == .002);
    bad = input;
    CHECK(!InpAnalysis::read(
               bad.replace(",amplitude=Release", ",amplitude=Missing"))
               .warning.isEmpty());
    qInfo("E07G PASS explicit step and total tables, MOD, missing table and "
          "unsupported NEW");
  }
  {
    QFile deck("tests/fixtures/cae/e07-analytic.inp");
    CHECK(deck.open(QIODevice::ReadOnly));
    auto analysis = InpAnalysis::read(deck.readAll());
    CHECK(analysis.warning.isEmpty() && analysis.amplitudes.size() == 3 &&
          analysis.steps.size() == 4);
    const auto wave = analysis.amplitudes["WAVE"],
               beat = analysis.amplitudes["BEAT"],
               fade = analysis.amplitudes["FADE"];
    CHECK(!wave.total && beat.total && !fade.total);
    auto near = [](double a, double b) { return std::abs(a - b) < 1e-12; };
    CHECK(wave.sample(.49) == .25 && wave.sample(.5) == .75 &&
          near(wave.sample(.75), .375 + .75 * std::sqrt(.5)) &&
          near(wave.sample(1), .5));
    CHECK(beat.sample(0) == .25 && beat.sample(.5) == .25 &&
          near(beat.sample(1), .25 + .5 * std::sqrt(.5)) &&
          near(beat.sample(2), .25 - .5 * std::sqrt(.5)));
    CHECK(fade.sample(.24) == 0 && fade.sample(.25) == 1 &&
          near(fade.sample(.75), std::exp(-1.)));
    for (auto curve : {wave, beat, fade}) {
      auto p = curve.parameters();
      auto a = AnalyticAmplitude::read(p);
      CHECK(a.error().isEmpty() && a.values == curve.analytic.values &&
            a.expression() == p["expression"]);
      QVariantMap bc{{"type", "FunctionDirichletBC"}, {"function", "A"},
                     {"_cae_start", "step"},          {"amplitude_scale", -.5},
                     {"variable", "disp_x"},          {"boundary", "TOP"}};
      double end;
      CHECK(step_view::displacementEnd(bc, {{"A", p}}, 1, 2, end) &&
            near(end, -.5 * curve.sample(curve.total ? 2 : 1)));
      QStringList errors;
      auto results = step_view::projectSingle(
          {{"step", {}, "Push", "Steps", {}, analysis.steps.first().params},
           {"fn", {}, "A", "Functions", {}, p},
           {"bc", {}, "Move", "BC", {}, bc}},
          &errors);
      CHECK(errors.empty() && results.size() == 4 &&
            results[2].params.size() == 2 &&
            results[2].params["expression"] == a.expression("t", -.5));
    }
    const QByteArray prefix = "*Amplitude,name=A,definition=";
    auto multi =
        InpAnalysis::read(prefix + "periodic\n5,1D0,0,0\n1,0,2,0,3,0,4,0\n5,0");
    CHECK(multi.warning.isEmpty() && multi.amplitudes["A"].sample(0) == 15);
    for (auto bad :
         {"periodic\n1,2,0,0", "periodic\n1.5,1,0,0\n1,0",
          "periodic\n1,0,0,0\n1,0", "periodic\n2,1,0,0\n1,0\n2,1",
          "periodic\n1,1,0,0\n1,2,3", "decay\n0,1,0,0",
          "decay\n0,1,0,1\n0,1,0,1", "decay,smooth=.1\n0,1,0,1",
          "modulated\n0,1,0,1", "modulated\n0,1,0,1,-1",
          "modulated\n0,1,0,1,nan", "modulated,time=OTHER\n0,1,0,1,1"})
      CHECK(!InpAnalysis::read(prefix + bad).warning.isEmpty());
    qInfo("E07L PASS periodic harmonic pairs, modulation, decay, onset, time "
          "bases, displacement scaling and malformed cards");
  }
  {
    QFile deck("tests/fixtures/cae/e07-smooth.inp");
    CHECK(deck.open(QIODevice::ReadOnly));
    auto imported = InpAnalysis::read(deck.readAll());
    CHECK(imported.warning.isEmpty() && imported.steps.size() == 4 &&
          imported.forces.size() == 5);
    auto rise = imported.amplitudes["RISE"],
         drift = imported.amplitudes["DRIFT"],
         release = imported.amplitudes["RELEASE"];
    CHECK(rise.smoothStep && !rise.total && drift.total && drift.smoothStep &&
          release.smoothStep);
    CHECK(rise.sample(-1) == 0 && rise.sample(1) == .103515625 &&
          rise.sample(2) == .5 && rise.sample(3) == .896484375 &&
          rise.sample(5) == 1);
    CHECK(release.sample(.125) == .92236328125 && release.sample(.5) == .25 &&
          release.sample(.875) == .02587890625);
    const QByteArray prefix = "*Amplitude,name=A,definition=Smooth Step";
    for (auto bad :
         {",smooth=0.1\n0,0,1,1", ",begin=1\n0,0,1,1", "\n1,1,1,2",
          "\n0,0,1,1\n2,2", "\n0,0\n1,1,2,2", "\n0,0,1,inf", "\n-1,1,0,2"})
      CHECK(!InpAnalysis::read(prefix + bad).warning.isEmpty());
    auto multi = InpAnalysis::read(prefix + "\n0,0,1,1,2,-1,3,2\n4,0");
    CHECK(multi.warning.isEmpty() &&
          multi.amplitudes["A"].sample(1.25) == .79296875);
    auto params = rise.parameters();
    double end = 0;
    QVariantMap bc{{"type", "FunctionDirichletBC"}, {"function", "A"},
                   {"_cae_start", "step"},          {"amplitude_scale", .5},
                   {"variable", "disp_x"},          {"boundary", "TOP"}};
    CHECK(step_view::displacementEnd(bc, {{"A", params}}, 1, 2, end) &&
          end == .0517578125);
    CHECK(step_view::displacementEnd(bc, {{"A", drift.parameters()}}, 1, 2,
                                     end) &&
          end == .25);
    QList<ProjectModelEntry> entries{
        {"step", {}, "Push", "Steps", {}, imported.steps.first().params},
        {"fn", {}, "A", "Functions", {}, params},
        {"bc", {}, "Move", "BC", {}, bc}};
    QStringList issues;
    auto result = step_view::projectSingle(entries, &issues);
    CHECK(issues.empty() && result.size() == 4 &&
          result[2].params["type"] == "ParsedFunction" &&
          result[2].params["expression"].toString().contains("0.5") &&
          result[2].params.size() == 2);
    entries[1].params["x"] = "0 0";
    step_view::projectSingle(entries, &issues);
    CHECK(!issues.empty());
    qInfo("E07K PASS quintic points, signed intervals, displacement scaling, "
          "step and total time, invalid data");
  }
  {
    QFile deck("tests/fixtures/cae/e07-interval.inp");
    CHECK(deck.open(QIODevice::ReadOnly));
    auto imported = InpAnalysis::read(deck.readAll());
    CHECK(imported.warning.isEmpty() && imported.steps.size() == 4 &&
          imported.forces.size() == 5);
    auto rise = imported.amplitudes.value("RISE"),
         drift = imported.amplitudes.value("DRIFT");
    CHECK(!rise.total && rise.interval == .5 && rise.smooth == .05 &&
          rise.times.join(" ") == "0.25 0.75 1.25" && rise.sample(0) == 0 &&
          rise.sample(1) == .75 && rise.sample(2) == 1);
    CHECK(drift.total && drift.times.join(" ") == "0 1 2 3 4" &&
          drift.sample(1.5) == .375 && drift.sample(4) == 1);
    const QByteArray prefix = "*Amplitude,name=A,definition=Equally spaced,";
    auto multi = InpAnalysis::read(
        prefix + "fixed interval=0.125\n0,1,2,3,4,5,6,7\n8,9");
    CHECK(multi.warning.isEmpty() &&
          multi.amplitudes["A"].times.last() == "1.125" &&
          multi.amplitudes["A"].sample(1) == 8);
    auto displacement = InpAnalysis::read(
        prefix + "fixed "
                 "interval=.5\n0,.25,1\n*Step\n*Static\n*Boundary,amplitude="
                 "a\nTOP,1,,0.2\n*End Step");
    CHECK(displacement.warning.isEmpty() &&
          displacement.restraints.size() == 1 &&
          displacement.restraints[0].amplitude == "A");
    QList<ProjectModelEntry> entries{
        {"step", {}, "Push", "Steps", {}, displacement.steps.first().params},
        {"fn",
         {},
         "A",
         "Functions",
         {},
         displacement.amplitudes["A"].parameters()},
        {"bc",
         {},
         "Move",
         "BC",
         {},
         {{"type", "FunctionDirichletBC"},
          {"_cae_start", "step"},
          {"function", "A"},
          {"amplitude_scale", 0.2},
          {"boundary", "TOP"},
          {"variable", "disp_x"}}}};
    QStringList problems;
    auto projected = step_view::projectSingle(entries, &problems);
    CHECK(problems.empty() && projected.size() == 4);
    CHECK(projected[2].params["x"] == "0 0.5 1" &&
          projected[2].params["y"] == "0 0.05 0.2" &&
          projected[3].params["function"] == projected[2].name);
    for (const auto &entry : projected)
      CHECK(!entry.params.contains("_cae_interval") &&
            !entry.params.contains("_cae_time"));
    for (auto bad :
         {"begin=0\n0,1", "fixed interval=0\n0,1", "fixed interval=-1\n0,1",
          "fixed interval=1,begin=-1\n1,2", "fixed interval=1,begin=1e24\n0,1",
          "fixed interval=1e308\n0,1,2", "fixed interval=1,smooth=.6\n1,2",
          "fixed interval=1,fixedinterval=2\n0,1",
          "fixed interval=1\n0,1,2,3,4,5,6,7,8", "fixed interval=1\n0,1\n2,3",
          "fixed interval=1\n0\n1,2", "fixed interval=1\n0,,1",
          "fixed interval=1\n0,NaN", "fixed interval=1\n0"}) {
      auto failed = InpAnalysis::read(prefix + bad);
      CHECK(!failed.warning.isEmpty() && failed.amplitudes.empty());
    }
    CHECK(!InpAnalysis::read("*Amplitude,name=B,fixed interval=1\n0,1,2,3")
               .warning.isEmpty());
    qInfo("E07J PASS step and total time, interpolation, multiline values, "
          "displacement, invalid definitions");
  }
  auto movement = InpAnalysis::read(
      "*Amplitude,name=Ramp,time=TOTAL TIME\n0.,0.,1.,0.5\n2.,1.\n"
      "*Step,amplitude=STEP\n*Static\n0.25,2\n*Boundary\nTip,1,,1D-5\n"
      "*Boundary,type=Displacement,amplitude=RAMP\nTip,3,3,-2D-5\n*End Step");
  CHECK(movement.warning.isEmpty() && movement.amplitudes.size() == 2 &&
        movement.restraints.size() == 2);
  CHECK(movement.restraints[0].amplitude == "Ramp_1" &&
        movement.amplitudes.value("RAMP_1").times.last() == "2" &&
        movement.restraints[1].magnitude == -2.e-5 &&
        movement.restraints[1].amplitude == "Ramp" &&
        movement.amplitudes.value("RAMP").total &&
        movement.amplitudes.value("RAMP").values.size() == 3);
  for (auto invalid :
       {"*Amplitude,name=A\n0,0,0,1",
        "*Amplitude,name=A,value=ABSOLUTE\n0,0,1,1", "*Amplitude,name=A\n0,0,1",
        "*Step\n*Static\n*Boundary\nTop,1,,bad\n*End Step",
        "*Step\n*Static\n*Boundary\nTop,1,,1\n*Boundary,amplitude=Ramp\nTop,2,,"
        "2\n*End Step",
        "*Step\n*Static\n*Boundary\nTop,1,,1\n*End "
        "Step\n*Step\n*Static\n*Boundary,op=NEW\n*End "
        "Step"}) {
    auto rejected = InpAnalysis::read(invalid);
    CHECK(!rejected.warning.isEmpty() && rejected.amplitudes.empty() &&
          rejected.restraints.empty() && rejected.steps.empty());
  }
  qInfo("E07E PASS displacement ramp, relative table, time span and "
        "unsupported definitions");
  {
    auto held = InpAnalysis::read("*Step\n*Static\n*Boundary\nTop,1,,1\n*End "
                                  "Step\n*Step\n*Static\n*End Step");
    CHECK(held.warning.isEmpty() && held.steps.size() == 2 &&
          held.restraints.size() == 1 && held.restraints[0].ramp &&
          held.amplitudes.empty() && held.switchedBoundaries());
    QFile f("tests/fixtures/cae/e07-ramp.inp");
    CHECK(f.open(QIODevice::ReadOnly));
    auto ramp = InpAnalysis::read(f.readAll());
    CHECK(ramp.warning.isEmpty() && ramp.steps.size() == 4 &&
          ramp.switchedBoundaries() && ramp.restraints.size() == 8 &&
          ramp.amplitudes.size() == 1);
    CHECK(!ramp.restraints[0].ramp && ramp.restraints[3].ramp &&
          ramp.restraints[3].magnitude == .002 && !ramp.restraints[4].ramp &&
          ramp.restraints[5].ramp && ramp.restraints[5].magnitude == -.001 &&
          ramp.restraints[6].ramp && ramp.restraints[7].ramp &&
          ramp.restraints[7].magnitude == 0);
    QList<ProjectModelEntry> source;
    for (auto name : QStringList{"A", "B", "C"}) {
      source << ProjectModelEntry{name,
                                  {},
                                  name,
                                  "Steps",
                                  {},
                                  {{"type", "Transient"},
                                   {"_cae_join", name == "A"},
                                   {"_cae_switch", name == "A"},
                                   {"_cae_disabled", false},
                                   {"end_time", name == "B" ? "2" : "1"},
                                   {"dt", "0.25"},
                                   {"num_steps", "100"}}};
    }
    source << ProjectModelEntry{"f",
                                {},
                                "Tab",
                                "Functions",
                                {},
                                {{"type", "PiecewiseLinear"},
                                 {"_cae_time", "step"},
                                 {"x", "0 4"},
                                 {"y", "0 1"}}};
    QVariantMap condition{{"_cae_start", "A"}, {"type", "FunctionDirichletBC"},
                          {"function", "Tab"}, {"amplitude_scale", "8"},
                          {"boundary", "tip"}, {"variable", "disp_y"}};
    QVariantMap change{{"type", "DirichletBC"},
                       {"value", "-1"},
                       {"function", QVariant()},
                       {"amplitude_scale", QVariant()},
                       {"displacement_ramp", true}};
    step_view::setChanges(condition, {{"C", change}});
    source << ProjectModelEntry{"bc", {}, "Tip", "BC", {}, condition};
    auto rampTable = [&](QString y, QString x) {
      QStringList issues;
      auto result = step_view::project(source, &issues);
      if (!issues.empty())
        return false;
      for (const auto &e : result)
        if (e.kind == "Functions" && e.params["x"] == x && e.params["y"] == y) {
          for (const auto &item : result)
            if (item.kind == "BC" && item.params["function"] == e.name &&
                !item.params.contains("displacement_ramp"))
              return true;
        }
      return false;
    };
    CHECK(rampTable("2 -1", "3 4"));
    source[3].params["_cae_time"] = "total";
    CHECK(rampTable("6 -1", "3 4"));
    source[1].params["end_time"] = "1";
    CHECK(rampTable("4 -1", "2 3"));
    source[1].params["_cae_disabled"] = true;
    CHECK(rampTable("2 -1", "1 2"));
    source[3].params["type"] = "ParsedFunction";
    QStringList errors;
    step_view::project(source, &errors);
    CHECK(errors.join(" ").contains("斜坡起点"));
    qInfo("E07I PASS default ramp despite STEP, return to zero, propagated "
          "local end, total interpolation, changed duration, suppression and "
          "unknown prior rejection");
  }
  qInfo("Native prism semantic input contract passed.");
}
