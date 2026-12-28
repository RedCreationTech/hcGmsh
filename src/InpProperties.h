#pragma once

#include "PlasticInput.h"
#include "ShellPlies.h"
#include <QBuffer>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QVariantMap>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace gmp {
// A deliberately small subset. Never silently discard plasticity, temperature
// dependence or orientation while presenting an editable elastic material.
struct InpProperties {
  struct Elastic {
    QString name;
    double modulus = 0, nu = 0, density = 0;
    PlasticTable plastic, cyclic;
    QVariantMap parameters(const QString &stressUnit,
                           const QString &densityUnit) const {
      static const QMap<QString, double> stress{
          {"Pa", 1}, {"MPa", 1e6}, {"GPa", 1e9}};
      static const QMap<QString, double> mass{
          {"kg/m³", 1}, {"t/mm³", 1e12}, {"g/cm³", 1e3}};
      double e = modulus * stress.value(stressUnit),
             rho = density * mass.value(densityUnit);
      if (!(e > 0) || (density > 0 && !(rho > 0)) || !std::isfinite(e) ||
          !std::isfinite(rho))
        return {};
      QVariantMap data{{"type", "ComputeIsotropicElasticityTensor"},
                       {"cae_managed", true},
                       {"youngs_modulus", e},
                       {"poissons_ratio", nu}};
      QVariantMap behavior;
      if (!plastic.rows.empty()) {
        behavior = plastic.behavior(stress.value(stressUnit));
        if (behavior.isEmpty())
          return {};
        if (!cyclic.rows.empty()) {
          auto law = cyclic.behavior(stress.value(stressUnit));
          if (law.empty())
            return {};
          behavior["cyclic_hardening"] = law;
        }
        data["type"] = "AbaqusMaterial";
      }
      if (density > 0) {
        // Remove the single rounding step from a decimal unit conversion.
        const double whole = std::round(rho);
        behavior["density"] =
            whole > 0 && std::abs(rho - whole) <=
                             std::numeric_limits<double>::epsilon() * rho
                ? whole
                : rho;
      }
      if (!behavior.isEmpty())
        data["cae_behavior"] = behavior;
      return data;
    }
  };
  struct Solid {
    QString part, set, material;
    int sourceLine = 0;
    QString label;
    QString type = "SolidSection";
    double thickness = 0;
    int points = 0;
    bool gauss = false, composite = false, symmetric = false;
    QString elementField;
    QVariantMap elementValues;
    bool distributed() const { return nodal || !elementField.isEmpty(); }
    bool nodal = false;
    QVariantMap nodalValues;
    bool preintegrated = false;
    QString idealization = "NO_IDEALIZATION";
    QString layup, orientationName;
    QVariantMap orientation;
    QVariantList plies;
    QVariantMap stack() const {
      QVariantMap data{{"type", "ShellSection"},
                       {"plies", plies},
                       {"symmetric", symmetric},
                       {"layup", layup}};
      if (!orientation.isEmpty())
        data["orientation"] = orientation;
      if (preintegrated) {
        data["integration_method"] = "BEFORE_ANALYSIS";
        data["idealization"] = idealization;
      } else
        data["section_integration"] = gauss ? "GAUSS" : "SIMPSON";
      return data;
    }
    QString category() const {
      if (composite)
        return "复合壳";
      return type == "ShellSection"      ? "壳"
             : type == "MembraneSection" ? "膜"
                                         : "实体";
    }
    QVariantMap parameters(const QString &name, const QString &blocks) const {
      QVariantMap p{{"type", type},
                    {"cae_section", true},
                    {"material", name},
                    {"block", blocks}};
      if (composite) {
        p.remove("material");
        p.insert(stack());
      } else if (preintegrated) {
        p["integration_method"] = "BEFORE_ANALYSIS";
        p["idealization"] = idealization;
      } else if (gauss) {
        p["section_integration"] = "GAUSS";
      }
      if (!elementField.isEmpty())
        p["element_thickness"] = elementValues;
      if (nodal)
        p["nodal_thickness"] = nodalValues;
      if (thickness > 0)
        p["thickness"] = thickness;
      if (points)
        p["integration_points"] = points;
      return p;
    }
  };
  struct ThicknessRow {
    int line;
    QStringList fields;
  };
  QList<ThicknessRow> thicknessRows;
  QMap<QString, element_thickness::Definition> scalarFields;
  QMap<QString, QString> distributionTables;
  shell_plies::Frames orientations;
  // Resolve labels only after mesh parsing, so that NSETs, element order
  // and midside nodes come from the same connectivity used by the viewport.
  void bindThickness(const QMap<QString, QSet<int>> &sets,
                     const QMap<int, QList<int>> &elements,
                     const QMap<int, QList<double>> &nodes, bool assembly) {
    if (assembly && !orientations.empty())
      throw std::runtime_error("装配坐标系需要转换到实例，请分部件导入");
    element_thickness::Fields resolved;
    auto resolveField = [&](const QString &key) {
      if (assembly)
        throw std::runtime_error("装配中单元分布需要分部件导入");
      if (!resolved.contains(key))
        resolved[key] = scalarFields.value(key).resolve(sets, elements);
      return resolved.value(key);
    };
    for (auto &s : sections) {
      if (!s.elementField.isEmpty())
        s.elementValues = resolveField(s.elementField);
      for (auto &row : s.plies) {
        auto ply = row.toMap();
        for (bool angle : {false, true}) {
          auto key = element_thickness::key(ply, angle);
          if (!key.isEmpty())
            ply[angle ? "element_angle" : "element_thickness"] =
                resolveField(key);
        }
        row = ply;
      }
    }
    if (std::none_of(sections.cbegin(), sections.cend(),
                     [](const auto &s) { return s.nodal; }))
      return;
    auto require = [](bool ok, QString why) {
      if (!ok)
        throw std::runtime_error(why.toStdString());
    };
    require(!assembly, "装配中各实例的节点厚度需分部件导入");
    QMap<int, double> values;
    for (const auto &row : thicknessRows) {
      const auto &f = row.fields;
      const auto prefix = QString("第 %1 行 · 节点厚度 · ").arg(row.line);
      auto labels = [&](QString field) {
        QList<int> ids;
        bool ok = false;
        int id = field.toInt(&ok);
        if (ok)
          ids << id;
        else {
          ids = sets.value("N:" + field).values();
          std::sort(ids.begin(), ids.end());
        }
        require(!ids.isEmpty(), prefix + "找不到节点集 " + field);
        return ids;
      };
      auto put = [&](int id, double t) {
        require(nodes.contains(id) && std::isfinite(t) && t > 0,
                prefix + "节点不存在或厚度无效 " + QString::number(id));
        values.insert(id, t);
      };
      const auto first = labels(f[0]);
      if (f.size() == 2) {
        const auto t = QString(f[1]).replace('D', 'E').toDouble();
        for (int id : first)
          put(id, t);
      } else {
        const auto last = labels(f[1]);
        const int count = f[2].toInt(), inc = f[3].toInt();
        require(count > 0 && count <= nodes.size() && inc != 0,
                prefix + "请检查区间数和增量");
        for (int i = 0; i < qMin(first.size(), last.size()); ++i) {
          int a = first[i], b = last[i];
          require(values.contains(a) && values.contains(b) &&
                      a + qint64(inc) * count == b,
                  prefix + "端点未定义或编号不连续");
          const double start = values.value(a), stop = values.value(b);
          for (int j = 1; j < count; ++j)
            put(int(a + qint64(j) * inc),
                start + (stop - start) * (double(j) / count));
        }
      }
    }
    for (auto &s : sections)
      if (s.nodal) {
        s.nodalValues.clear();
        for (int elem : sets.value("E:" + s.set.toUpper())) {
          for (int id : elements.value(elem)) {
            require(values.contains(id),
                    QString("%1 · 节点 %2 缺少厚度").arg(s.set).arg(id));
            s.nodalValues[QString::number(id)] = values.value(id);
          }
        }
        require(!s.nodalValues.empty(), "缺少节点厚度区域 " + s.set);
      }
  }
  QMap<QString, Elastic> materials;
  QList<Solid> sections;
  QString error, errorReason;
  int firstErrorLine = 0, lastErrorLine = 0;
  bool hasDensity = false;
  QStringList plasticSummary() const {
    QStringList lines;
    for (const auto &m : materials) {
      const auto &t = m.plastic;
      if (t.rows.empty())
        continue;
      lines << QString("%1 · %2 · %3 行%4%5 · 场变量 %6")
                   .arg(m.name, t.label())
                   .arg(t.rows.size())
                   .arg(t.rate ? " · 应变率" : "")
                   .arg(t.temperature ? " · 温度" : "")
                   .arg(t.fields);
      if (!t.rateLaw.empty())
        lines << QString("%1 · 应变率相关 · %2 · %3 行 · 场变量 %4")
                     .arg(m.name, t.rateLaw.label())
                     .arg(t.rateLaw.rows.size())
                     .arg(t.rateLaw.fields);
      if (t.recovery || t.rateLaw.chaboche())
        lines << "静态回复与 Chaboche 请通过模型 → 编辑关键字修改，应力量转为 "
                 "Pa。";
      if (!m.cyclic.rows.empty())
        lines << QString("%1 · %2 · %3 行 · 场变量 %4")
                     .arg(m.name, m.cyclic.label())
                     .arg(m.cyclic.rows.size())
                     .arg(m.cyclic.fields);
    }
    if (!lines.empty())
      lines << "屈服应力与模量使用相同源单位，均转为 "
               "Pa。塑性可编辑并预览关键字，当前 MOOSE 接口不支持此行为。";
    return lines;
  }
  QString description() const {
    for (const auto &s : sections)
      if (s.composite)
        return "截面";
    for (const auto &s : sections)
      if (s.type != "SolidSection")
        return "均质截面";
    return "实体截面";
  }
  bool available() const { return error.isEmpty() && !materials.empty(); }

  struct Assignment {
    QStringList groups;
    QList<QStringList> sectionGroups;
    QMap<QString, QStringList> materialGroups;
    QMap<int, int> physicalTags;
    QMap<QString, QSet<int>> derived;
    int overlapElements = 0;
    int unassigned = 0;
  };

  // Instances reuse local element numbers. Resolve through the expanded sets,
  // never by comparing the original labels or by matching a name suffix.
  Assignment assign(const QMap<QString, QSet<int>> &sets,
                    const QMap<QString, QString> &instances,
                    const QList<int> &elements,
                    const QMap<int, QString> &shellTypes = {}) const {
    auto require = [](bool valid, QString why) {
      if (!valid)
        throw std::runtime_error(why.toStdString());
    };
    Assignment a;
    QStringList sources;
    QSet<QString> used;
    QMap<QString, int> lastCard;
    QList<int> owner;
    QSet<int> split;
    QMap<int, QList<int>> intersections;
    // Keep a single integer per element on the common non-overlap path.
    for (const auto &section : sections) {
      QStringList groups;
      if (!instances.empty() && !section.part.isEmpty()) {
        for (auto it = instances.cbegin(); it != instances.cend(); ++it)
          if (it.value() == section.part.toUpper())
            groups << it.key() + "." + section.set.toUpper();
      } else
        groups << section.set.toUpper();
      require(!groups.empty(), "截面部件未实例化 · " + section.part);
      for (const auto &name : groups) {
        const auto members = sets.constFind("E:" + name);
        require(members != sets.cend() && !members->isEmpty(),
                "找不到截面的单元集 · " + name);
        // Distinct input cards are ordered assignments. Never duplicate a
        // single card when expanding a part into its assembly instances.
        require(!lastCard.contains(name) ||
                    section.sourceLine > lastCard.value(name),
                "同一截面记录被重复展开或顺序错误 · " + name);
        lastCard[name] = section.sourceLine;
        used << name;
        int index = sources.size();
        sources << name;
        owner << a.sectionGroups.size();
        for (int id : *members) {
          const auto surface = shellTypes.constFind(id);
          const auto expected = surface == shellTypes.cend() ? "SolidSection"
                                : surface->startsWith("M3D") ? "MembraneSection"
                                                             : "ShellSection";
          if (section.type != expected)
            require(false, QString("第 %1 行 · %2截面与 %3 的单元 %4 类型不符")
                               .arg(section.sourceLine)
                               .arg(section.category(), name)
                               .arg(id));
          auto previous = a.physicalTags.constFind(id);
          if (previous == a.physicalTags.cend()) {
            a.physicalTags.insert(id, index);
          } else {
            auto &chain = intersections[id];
            if (chain.isEmpty())
              chain << previous.value();
            chain << index;
            split << previous.value() << index;
          }
        }
      }
      a.sectionGroups.append(QStringList{});
    }
    a.overlapElements = intersections.size();
    // MSH2 carries one physical tag per element. Preserve the original
    // ELSETs in metadata, and split only the affected sets by membership.
    auto uniqueName = [&](QString name) {
      while (sets.contains("E:" + name) || sets.contains("N:" + name) ||
             used.contains(name))
        name.prepend('_');
      require(name.size() <= 80, "截面分区名称冲突");
      used << name;
      return name;
    };
    auto addRegion = [&](const QString &name, const QList<int> &chain) {
      a.groups << name;
      for (auto source : chain)
        a.sectionGroups[owner[source]] << name;
      const auto &effective = sections[owner[chain.last()]];
      // Solver material blocks are volumes. Surface materials are linked
      // through their section, just as in the Property editor.
      if (effective.type == "SolidSection")
        a.materialGroups[effective.material] << name;
      return int(a.groups.size());
    };
    QMap<int, QSet<int>> exclusive;
    QMap<QList<int>, QSet<int>> shared;
    for (auto i = intersections.cbegin(); i != intersections.cend(); ++i)
      shared[i.value()].insert(i.key());
    for (auto i = a.physicalTags.cbegin(); i != a.physicalTags.cend(); ++i)
      if (split.contains(i.value()) && !intersections.contains(i.key()))
        exclusive[i.value()].insert(i.key());
    for (int i = 0; i < sources.size(); ++i) {
      if (!split.contains(i)) {
        int tag = addRegion(sources.at(i), {i});
        for (int id : *sets.constFind("E:" + sources.at(i)))
          a.physicalTags[id] = tag;
      } else if (exclusive.contains(i)) {
        auto name = uniqueName(QString("GMP_REGION_%1").arg(i + 1));
        int tag = addRegion(name, {i});
        a.derived[name] = exclusive.value(i);
        for (int id : exclusive.value(i))
          a.physicalTags[id] = tag;
      }
    }
    int serial = 0;
    for (auto i = shared.cbegin(); i != shared.cend(); ++i) {
      auto name = uniqueName(QString("GMP_SHARED_%1").arg(++serial));
      int tag = addRegion(name, i.key());
      a.derived[name] = i.value();
      for (int id : i.value())
        a.physicalTags[id] = tag;
    }
    for (int id : elements)
      if (!a.physicalTags.contains(id)) {
        if (!a.unassigned) {
          QString name = "UNASSIGNED";
          while (sets.contains("E:" + name) || sets.contains("N:" + name))
            name.prepend('_');
          require(name.size() <= 80, "未指派单元组名称冲突");
          a.groups << name;
        }
        ++a.unassigned;
        a.physicalTags[id] = a.groups.size();
      }
    require(a.physicalTags.size() == elements.size(), "截面引用缺失的单元");
    return a;
  }

  static InpProperties read(QByteArray deck) {
    InpProperties result;
    QBuffer file(&deck);
    file.open(QIODevice::ReadOnly);
    QString part, current, card;
    int line = 0, startLine = 0;
    QString activeTable, activeField, activeOrientation;
    int directionLines = 0;
    bool generateThickness = false;
    bool pending = false;
    PlasticInput hardening;
    auto fail = [&](QString why) {
      result.firstErrorLine = startLine;
      result.lastErrorLine = line;
      result.errorReason = why;
      result.error = QString("第 %1 行 · %2").arg(line).arg(why);
      return result;
    };
    const QRegularExpression name("^[A-Za-z_][A-Za-z_0-9.-]*$");
    while (!file.atEnd()) {
      ++line;
      auto raw = QString::fromUtf8(file.readLine()).trimmed();
      if (raw.isEmpty() || raw.startsWith("**"))
        continue;
      if (!hardening.incomplete())
        startLine = line;
      if (raw.startsWith('*')) {
        if (card == "*ORIENTATION" && !directionLines)
          return fail("缺少坐标系数据行");
        if (pending || hardening.incomplete())
          return fail(card.endsWith("SECTION") ? "缺少截面厚度"
                                               : "缺少材料参数");
        auto args = raw.split(',');
        card = args.takeFirst().simplified().toUpper().remove(' ');
        QMap<QString, QString> options;
        for (auto arg : args) {
          auto key = arg.section('=', 0, 0).trimmed().toUpper();
          if (card == "*PLASTIC" || card == "*CYCLICHARDENING" ||
              card == "*SHELLSECTION" || card == "*MEMBRANESECTION" ||
              card == "*SHELLGENERALSECTION")
            key.remove(' ');
          if (options.contains(key))
            return fail("重复选项 " + key);
          options.insert(key, arg.section('=', 1).trimmed());
        }
        if (card == "*PART")
          part = options.value("NAME");
        if (card == "*ENDPART")
          part.clear();
        if (card == "*ORIENTATION") {
          const auto label = options.take("NAME");
          activeOrientation = label.toUpper();
          auto system = options.take("SYSTEM").toUpper();
          auto def = options.take("DEFINITION").toUpper();
          if (!element_thickness::validName(label) ||
              result.orientations.contains(activeOrientation))
            return fail("坐标系名称无效或重复");
          if (!options.empty() ||
              (!system.isEmpty() && system != "RECTANGULAR" &&
               !shell_plies::polarSystem(system)) ||
              (!def.isEmpty() && def != "COORDINATES"))
            return fail("仅支持按坐标定义的直角、柱面或球面坐标系");
          result.orientations.insert(
              activeOrientation,
              QVariantMap{{"name", label},
                          {"system",
                           system.isEmpty() ? QString("RECTANGULAR") : system},
                          {"normal_axis", 1},
                          {"rotation", 0.}});
          directionLines = 0;
          current.clear();
        } else if (card == "*DISTRIBUTIONTABLE") {
          activeTable = options.take("NAME").toUpper();
          if (!options.empty() || !element_thickness::validName(activeTable) ||
              result.distributionTables.contains(activeTable))
            return fail("分布表名称无效或重复");
          result.distributionTables.insert(activeTable, QString{});
        } else if (card == "*DISTRIBUTION") {
          auto label = options.take("NAME");
          activeField = label.toUpper();
          auto table = options.take("TABLE").toUpper();
          if (!element_thickness::validName(label) ||
              result.scalarFields.contains(activeField) ||
              !element_thickness::validName(table) ||
              options.take("LOCATION").toUpper() != "ELEMENT" ||
              !options.empty())
            return fail("请提供唯一的单元分布名称、位置和分布表");
          result.scalarFields[activeField] = {label, table};
        } else if (card == "*NODALTHICKNESS") {
          generateThickness = options.contains("GENERATE");
          if (!options.take("GENERATE").isEmpty() || !options.empty())
            return fail("节点厚度只支持显式行或 GENERATE");
        } else if (card == "*MATERIAL") {
          QString label = options.value("NAME");
          current = label.toUpper();
          if (options.size() != 1 || !name.match(label).hasMatch() ||
              result.materials.contains(current))
            return fail("材料名称无效、重复或含额外选项");
          result.materials.insert(current, Elastic{label});
        } else if (card == "*ELASTIC" || card == "*DENSITY") {
          if (current.isEmpty() ||
              (!options.empty() &&
               !(card == "*ELASTIC" && options.size() == 1 &&
                 options.value("TYPE").toUpper() == "ISOTROPIC")))
            return fail("仅支持常数各向同性弹性与常数密度");
          pending = true;
        } else if (card == "*PLASTIC" || card == "*CYCLICHARDENING") {
          if (current.isEmpty())
            return fail("硬化定义缺少所属材料");
          auto &m = result.materials[current];
          bool cyclic = card == "*CYCLICHARDENING";
          if (cyclic && !m.plastic.combined())
            return fail("循环硬化须在组合硬化之后定义");
          auto why =
              hardening.begin(cyclic ? m.cyclic : m.plastic, cyclic, options);
          if (!why.isEmpty())
            return fail(why);
          pending = true;
        } else if (card == "*RATEDEPENDENT") {
          if (current.isEmpty() ||
              result.materials[current].plastic.rows.empty())
            return fail("请先定义塑性硬化");
          auto &m = result.materials[current];
          auto why = m.plastic.rateLaw.begin(
              m.plastic.model, m.plastic.rate || m.cyclic.rate, options);
          if (!why.isEmpty())
            return fail(why);
          pending = true;
        } else if (card == "*SOLIDSECTION" || card == "*SHELLSECTION" ||
                   card == "*MEMBRANESECTION" ||
                   card == "*SHELLGENERALSECTION") {
          auto set = options.value("ELSET");
          const bool general = card == "*SHELLGENERALSECTION";
          const bool shell = general || card == "*SHELLSECTION";
          if (general && options.contains("SECTIONINTEGRATION"))
            return fail("分析前积分不接受厚度积分规则");
          const bool composite = shell && options.contains("COMPOSITE");
          const auto integration =
              shell ? options.take("SECTIONINTEGRATION").toUpper() : QString();
          if (!integration.isEmpty() && integration != "GAUSS" &&
              integration != "SIMPSON")
            return fail("未知的厚度积分规则");
          if (!name.match(set).hasMatch() ||
              (!part.isEmpty() && !name.match(part).hasMatch()))
            return fail("截面需要有效的单元集和部件名");
          options.remove("ELSET");
          Solid def{part, set, {}, line, {}};
          if (card != "*SOLIDSECTION" && options.contains("NODALTHICKNESS")) {
            if (!options.take("NODALTHICKNESS").isEmpty())
              return fail("NODAL THICKNESS 不应带值");
            def.nodal = true;
          }
          const auto thicknessKey =
              shell ? "SHELLTHICKNESS" : "MEMBRANETHICKNESS";
          if (card != "*SOLIDSECTION" && options.contains(thicknessKey)) {
            def.elementField = options.take(thicknessKey).toUpper();
            if (def.nodal || !element_thickness::validName(def.elementField))
              return fail("请指定单元分布名，且不能同时设置节点厚度");
          }
          def.preintegrated = general;
          if (general) {
            for (const auto &choice : shell_plies::idealizations()) {
              auto key = choice.keyword;
              key.remove(' ');
              if (key.isEmpty() || !options.contains(key))
                continue;
              if (def.idealization != "NO_IDEALIZATION" ||
                  !options.take(key).isEmpty())
                return fail("当前壳截面编辑器只接受一项无参数理想化选项");
              if (!composite && choice.id == "SMEAR_ALL_LAYERS")
                return fail("铺层均化仅适用于复合壳");
              def.idealization = choice.id;
            }
          }
          def.gauss = integration == "GAUSS";
          def.composite = composite;
          if (composite) {
            def.symmetric = options.contains("SYMMETRIC");
            def.layup = options.take("LAYUP");
            if (options.contains("ORIENTATION")) {
              def.orientationName = options.take("ORIENTATION").toUpper();
              if (!element_thickness::validName(def.orientationName))
                return fail("铺层方向名称无效");
            }
            if (!options.take("COMPOSITE").isEmpty() ||
                !options.take("SYMMETRIC").isEmpty())
              return fail("COMPOSITE 和 SYMMETRIC 不应带值");
          } else {
            def.material = options.take("MATERIAL").toUpper();
            if (def.material.isEmpty())
              return fail("均质截面需要材料");
          }
          if (!options.empty())
            return fail("暂不支持截面选项 " + options.firstKey());
          result.sections.append(def);
          if (card != "*SOLIDSECTION") {
            result.sections.last().type =
                shell ? "ShellSection" : "MembraneSection";
            // Variable-thickness membranes do not require a data line.
            pending = shell || !def.distributed();
          }
          current.clear();
        } else
          current.clear();
        continue;
      }
      if (card == "*ORIENTATION") {
        auto &frame = result.orientations[activeOrientation];
        auto parts = raw.toUpper().split(',');
        for (auto &item : parts)
          item = item.trimmed().replace('D', 'E');
        while (!parts.empty() && parts.last().isEmpty())
          parts.removeLast();
        if (directionLines == 0) {
          const bool polar =
              shell_plies::polarSystem(frame.value("system").toString());
          if (polar && parts.size() != 6)
            return fail("柱面或球面方向只接受极轴两点的六个坐标");
          if (parts.size() != 6 && parts.size() != 9)
            return fail("直角坐标系需要 A、B 两点和可选原点 C");
          QVariantList values;
          for (auto x : parts) {
            if (!element_thickness::validScalar(x, true))
              return fail("坐标必须为有限数");
            values << x.toDouble();
          }
          if (!polar && values.size() == 6)
            values << 0. << 0. << 0.;
          frame["points"] = values;
        } else if (directionLines == 1) {
          if (parts.empty() || parts.size() > 2)
            return fail("请指定法向轴与可选旋转角");
          if (!parts.at(0).isEmpty())
            frame["normal_axis"] = parts.at(0).toInt();
          if (parts.size() == 2) {
            if (!element_thickness::validScalar(parts.at(1), true))
              return fail("坐标系的附加旋转仅支持有限数值");
            frame["rotation"] = parts.at(1).toDouble();
          }
        } else
          return fail("坐标系数据行过多");
        ++directionLines;
        auto why = shell_plies::frameError(frame);
        if (!why.isEmpty())
          return fail(why);
        continue;
      }
      if (card == "*DISTRIBUTIONTABLE") {
        auto &kind = result.distributionTables[activeTable];
        const auto column =
            raw.toUpper().remove(' ').remove(QRegularExpression(",$"));
        if (!kind.isEmpty() || (column != "LENGTH" && column != "ANGLE"))
          return fail("分布表应为单列 LENGTH 或 ANGLE");
        kind = column;
        continue;
      }
      if (card == "*DISTRIBUTION") {
        auto f = raw.toUpper().split(',');
        while (!f.empty() && f.last().trimmed().isEmpty())
          f.removeLast();
        if (f.size() != 2)
          return fail("单元分布需要编号或单元集及数值两列");
        auto &field = result.scalarFields[activeField];
        auto key = f[0].trimmed();
        bool ok = false;
        const double scalar = f[1].replace('D', 'E').toDouble(&ok);
        if (!ok || !std::isfinite(scalar))
          return fail("分布值必须为有限数");
        if (key.isEmpty()) {
          if (std::isfinite(field.fallback))
            return fail("默认值只能定义一次");
          field.fallback = scalar;
        } else {
          if (!std::isfinite(field.fallback))
            return fail("首行须留空编号并指定默认值");
          field.entries.append({key, scalar});
        }
        continue;
      }
      if (card == "*NODALTHICKNESS") {
        auto f = raw.toUpper().split(',');
        for (auto &x : f)
          x = x.trimmed();
        while (!f.empty() && f.last().isEmpty())
          f.removeLast();
        if (f.size() != (generateThickness ? 4 : 2) || f.contains(QString()))
          return fail("请检查节点厚度的列数");
        result.thicknessRows.append(ThicknessRow{line, f});
        continue;
      }
      if (card == "*SHELLSECTION" || card == "*MEMBRANESECTION" ||
          card == "*SHELLGENERALSECTION") {
        auto &s = result.sections.last();
        if (s.composite) {
          auto fields = raw.split(',');
          for (auto &value : fields)
            value = value.trimmed();
          while (!fields.empty() && fields.last().isEmpty())
            fields.removeLast();
          if (fields.size() < 3 || fields.size() > 5)
            return fail("复合壳需要厚度、积分点、材料及可选角度和层名");
          auto numeric = [](QString x) {
            return x.toUpper().replace('D', 'E');
          };
          bool ok = false;
          auto thickness = numeric(fields[0]).toDouble(&ok);
          const bool byField = !ok && element_thickness::validName(fields[0]);
          if (!byField && (!ok || !std::isfinite(thickness) || thickness <= 0))
            return fail("铺层厚度需要正数或单元分布名");
          ok = true;
          int points = 0;
          if (!s.preintegrated) {
            points =
                fields[1].isEmpty() ? (s.gauss ? 2 : 3) : fields[1].toInt(&ok);
            if (!ok || !shell_plies::validCount(points, s.gauss, true))
              return fail("铺层积分点数无效");
          }
          auto angle = fields.value(3).isEmpty()
                           ? 0.
                           : numeric(fields.at(3)).toDouble(&ok);
          const bool angleField =
              !ok && element_thickness::validName(fields.value(3));
          if (!angleField && (!ok || !std::isfinite(angle)))
            return fail("铺层旋转角需要有限数或角度分布名");
          QVariantMap ply{{"material", fields[2]},
                          {"thickness", thickness},
                          {"angle", angle},
                          {"name", fields.value(4)}};
          if (angleField)
            ply["angle_field"] = fields[3].toUpper();
          if (byField)
            ply["thickness_field"] = fields[0].toUpper();
          if (!s.preintegrated)
            ply["integration_points"] = points;
          s.plies << ply;
          pending = false;
          continue;
        }
        if (card == "*MEMBRANESECTION" && s.distributed())
          continue;
        if (!pending)
          return fail("均质截面只接受一行厚度参数");
        auto fields = raw.toUpper().replace('D', 'E').split(',');
        while (!fields.empty() && fields.last().trimmed().isEmpty())
          fields.removeLast();
        bool ok = false;
        if (s.distributed() && fields.value(0).trimmed().isEmpty()) {
          if (fields.empty())
            fields.append("1");
          else
            fields[0] = "1";
        }
        s.thickness = fields.value(0).toDouble(&ok);
        if (!ok || !std::isfinite(s.thickness) || s.thickness <= 0 ||
            fields.size() > (card == "*SHELLSECTION" ? 2 : 1))
          return fail("请检查均质截面的正厚度和参数列数");
        if (card == "*SHELLSECTION") {
          s.points =
              fields.size() == 1 ? (s.gauss ? 3 : 5) : fields.at(1).toInt(&ok);
          if (!ok || !shell_plies::validCount(s.points, s.gauss, false))
            return fail(s.gauss ? "高斯积分点数须为 2 至 15"
                                : "辛普森积分点数须为 3 至 99 的奇数");
        }
        pending = false;
        continue;
      }
      if (card == "*SOLIDSECTION" && !raw.remove(',').trimmed().isEmpty())
        return fail("不支持附加截面数据");
      if (card == "*PLASTIC" || card == "*CYCLICHARDENING") {
        auto &m = result.materials[current];
        auto why =
            hardening.line(card == "*PLASTIC" ? m.plastic : m.cyclic, raw);
        if (!why.isEmpty())
          return fail(why);
        pending = false;
        continue;
      }
      if (card == "*RATEDEPENDENT") {
        auto why =
            hardening.rateLine(result.materials[current].plastic.rateLaw, raw);
        if (!why.isEmpty())
          return fail(why);
        pending = false;
        continue;
      }
      if (card != "*ELASTIC" && card != "*DENSITY")
        continue;
      if (!pending)
        return fail("不支持材料参数表");
      pending = false;
      auto values = raw.toUpper().replace('D', 'E').split(',');
      while (!values.empty() && values.last().trimmed().isEmpty())
        values.removeLast();
      bool ok = false;
      auto number = values.value(0).toDouble(&ok);
      if (!ok || !std::isfinite(number) || number <= 0)
        return fail("需要有限正数");
      auto &m = result.materials[current];
      if (card == "*DENSITY") {
        if (values.size() != 1 || m.density)
          return fail("密度数据重复或含附加变量");
        m.density = number;
        result.hasDensity = true;
      } else {
        auto nu = values.value(1).toDouble(&ok);
        if (values.size() != 2 || m.modulus || !ok || !(nu > -1 && nu < .5))
          return fail("弹性参数无效或重复");
        m.modulus = number;
        m.nu = nu;
      }
    }
    if (pending || hardening.incomplete())
      return fail(card.endsWith("SECTION") ? "缺少截面厚度" : "缺少材料参数");
    if (card == "*ORIENTATION" && !directionLines)
      return fail("缺少坐标系数据行");
    for (auto it = result.orientations.cbegin();
         it != result.orientations.cend(); ++it)
      if (result.scalarFields.contains(it.key()))
        return fail("方向和分布重名 · " + it.key());
    for (auto &m : result.materials) {
      if (!m.modulus)
        return fail("缺少弹性参数 " + m.name);
      if (!m.plastic.rows.empty()) {
        if (m.cyclic.rate && !m.plastic.rateLaw.empty())
          return fail("循环硬化分速率曲线与应变率子选项不能并用");
        auto why = m.plastic.complete();
        if (!why.isEmpty())
          return fail(m.name + " · " + why);
      }
    }
    // A field can precede its table. Delay dimensional checks until both are
    // known.
    for (auto &field : result.scalarFields) {
      const auto kind = result.distributionTables.value(field.table);
      if (kind.isEmpty() || !std::isfinite(field.fallback))
        return fail("缺少默认值或分布表 · " + field.name);
      field.angle = kind == "ANGLE";
      if (!field.angle &&
          (field.fallback <= 0 ||
           std::any_of(field.entries.cbegin(), field.entries.cend(),
                       [](auto &entry) { return entry.second <= 0; })))
        return fail("厚度分布必须为有限正数 · " + field.name);
    }
    QSet<QString> reserved, assigned;
    for (auto &s : result.sections) {
      if (!s.elementField.isEmpty() &&
          (!result.scalarFields.contains(s.elementField) ||
           result.scalarFields.value(s.elementField).angle)) {
        startLine = line = s.sourceLine;
        return fail("截面需要单元厚度分布 LENGTH · " + s.elementField);
      }
      if (s.type == "MembraneSection" && s.distributed())
        s.thickness =
            s.nodal ? 1. : result.scalarFields.value(s.elementField).fallback;
      if (s.composite) {
        startLine = line = s.sourceLine;
        if (!s.orientationName.isEmpty()) {
          if (!result.orientations.contains(s.orientationName))
            return fail("找不到铺层方向 · " + s.orientationName);
          s.orientation = result.orientations.value(s.orientationName);
        }
        for (auto &row : s.plies) {
          auto ply = row.toMap();
          for (bool angle : {false, true}) {
            const auto label =
                ply.take(angle ? "angle_field" : "thickness_field").toString();
            if (label.isEmpty())
              continue;
            if (angle && result.orientations.contains(label)) {
              const auto &frame = result.orientations[label];
              ply["orientation"] = frame;
              ply["angle"] = frame.value("rotation");
              continue;
            }
            if (!result.scalarFields.contains(label) ||
                result.scalarFields.value(label).angle != angle)
              return fail(QString(angle ? "找不到铺层 ANGLE 分布或命名方向 · "
                                        : "铺层需要 LENGTH 分布 · ") +
                          label);
            const auto &def = result.scalarFields[label];
            ply[angle ? "element_angle" : "element_thickness"] = def.field();
            ply[angle ? "angle" : "thickness"] = def.fallback;
          }
          auto key = ply["material"].toString().toUpper();
          if (!result.materials.contains(key))
            return fail("找不到铺层材料 " + key);
          if (s.preintegrated &&
              !result.materials.value(key).plastic.rows.empty())
            return fail("分析前积分要求线弹性铺层材料 " + key);
          ply["material"] = result.materials.value(key).name;
          row = ply;
        }
        auto why = shell_plies::validate(s.stack(), s.thickness);
        if (!why.isEmpty())
          return fail(why);
      } else if (!result.materials.contains(s.material))
        return fail("找不到截面引用的材料 " + s.material);
      else if (s.preintegrated &&
               !result.materials.value(s.material).plastic.rows.empty())
        return fail("分析前积分要求线弹性材料 " + s.material);
      s.label = s.part.isEmpty() ? s.set : s.part + "-" + s.set;
      reserved.insert(s.label.toUpper());
    }
    // Keep original labels available even when a later ELSET is named A-2.
    QMap<QString, int> suffix;
    for (auto &s : result.sections) {
      const auto base = s.label;
      auto key = base.toUpper();
      if (assigned.contains(key)) {
        auto &n = suffix[key];
        if (n == 0)
          n = 1;
        do {
          s.label = base + "-" + QString::number(++n);
        } while (reserved.contains(s.label.toUpper()) ||
                 assigned.contains(s.label.toUpper()));
      }
      assigned.insert(s.label.toUpper());
    }
    return result;
  }
};
} // namespace gmp
