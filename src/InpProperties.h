#pragma once

#include "PlasticInput.h"
#include <QBuffer>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QVariantMap>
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
    QString category() const {
      return type == "ShellSection"      ? "壳"
             : type == "MembraneSection" ? "膜"
                                         : "实体";
    }
    QVariantMap parameters(const QString &name, const QString &blocks) const {
      QVariantMap p{{"type", type},
                    {"cae_section", true},
                    {"material", name},
                    {"block", blocks}};
      if (thickness > 0)
        p["thickness"] = thickness;
      if (points)
        p["integration_points"] = points;
      return p;
    }
  };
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
        if (pending || hardening.incomplete())
          return fail(card.endsWith("SECTION") ? "缺少截面厚度"
                                               : "缺少材料参数");
        auto args = raw.split(',');
        card = args.takeFirst().simplified().toUpper().remove(' ');
        QMap<QString, QString> options;
        for (auto arg : args) {
          auto key = arg.section('=', 0, 0).trimmed().toUpper();
          if (card == "*PLASTIC" || card == "*CYCLICHARDENING")
            key.remove(' ');
          if (options.contains(key))
            return fail("重复选项 " + key);
          options.insert(key, arg.section('=', 1).trimmed());
        }
        if (card == "*PART")
          part = options.value("NAME");
        if (card == "*ENDPART")
          part.clear();
        if (card == "*MATERIAL") {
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
                   card == "*MEMBRANESECTION") {
          auto set = options.value("ELSET");
          if (options.size() != 2 || !name.match(set).hasMatch() ||
              !options.contains("MATERIAL") ||
              (!part.isEmpty() && !name.match(part).hasMatch()))
            return fail("均质截面需要有效的单元集和材料，暂不映射复合铺层、方向"
                        "等附加选项");
          result.sections.append(
              {part, set, options["MATERIAL"].toUpper(), line, {}});
          if (card != "*SOLIDSECTION") {
            result.sections.last().type =
                card == "*SHELLSECTION" ? "ShellSection" : "MembraneSection";
            pending = true;
          }
          current.clear();
        } else
          current.clear();
        continue;
      }
      if (card == "*SHELLSECTION" || card == "*MEMBRANESECTION") {
        if (!pending)
          return fail("均质截面只接受一行厚度参数");
        auto &s = result.sections.last();
        auto fields = raw.toUpper().replace('D', 'E').split(',');
        while (!fields.empty() && fields.last().trimmed().isEmpty())
          fields.removeLast();
        bool ok = false;
        s.thickness = fields.value(0).toDouble(&ok);
        if (!ok || !std::isfinite(s.thickness) || s.thickness <= 0 ||
            fields.size() > (card == "*SHELLSECTION" ? 2 : 1))
          return fail("请检查均质截面的正厚度和参数列数");
        if (card == "*SHELLSECTION") {
          s.points = fields.size() == 1 ? 5 : fields.at(1).toInt(&ok);
          if (!ok || s.points < 3 || s.points > 99 || !(s.points % 2))
            return fail("辛普森积分点数须为 3 至 99 的奇数");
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
    QSet<QString> reserved, assigned;
    for (auto &s : result.sections) {
      if (!result.materials.contains(s.material))
        return fail("找不到截面引用的材料 " + s.material);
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
