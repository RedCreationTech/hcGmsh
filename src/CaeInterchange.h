#pragma once
#include "CaeProgress.h"
#include "InpAnalysis.h"
#include "InpProperties.h"
#include "QuadraticSolidOrder.h"
#include "ShellConnectivity.h"
#include "gmp/PhysicalGroupManifest.h"
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <IGESControl_Reader.hxx>
#include <IGESControl_Writer.hxx>
#include <NCollection_IndexedMap.hxx>
#include <NCollection_Sequence.hxx>
#include <QtCore>
#include <STEPControl_Reader.hxx>
#include <STEPControl_Writer.hxx>
#include <ShapeFix_Shape.hxx>
#include <TopExp.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS_Iterator.hxx>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <type_traits>
namespace gmp {
class CaeInterchange {
  static void require(bool ok, QString why) {
    if (!ok)
      throw std::runtime_error(why.toStdString());
  }
  struct Mesh {
    QMap<int, QList<double>> xyz;
    QMap<int, QList<int>> elements;
    // A four-node shell must never be mistaken for a tetrahedron.
    QMap<int, QString> shellTypes;
    QMap<int, QList<int>> groupEntities;
    QMap<int, int> groupDimensions;
    bool mixed() const {
      return !shellTypes.isEmpty() && shellTypes.size() < elements.size();
    }
    void validateTypes() const {
      for (auto it = shellTypes.cbegin(); it != shellTypes.cend(); ++it)
        require(elements.contains(it.key()) &&
                    shell_connectivity::arity(it.value()) > 0 &&
                    shell_connectivity::arity(it.value()) ==
                        elements.value(it.key()).size(),
                "壳单元编号或节点数不匹配");
    }
    // A physical group has exactly one dimension. Preserve the user's
    // possibly mixed ELSET in metadata and partition only the display groups.
    void partitionSurfaces(InpProperties::Assignment &assignment) {
      // Only split the remainder if it spans both dimensions. Assigned
      // regions are homogeneous by construction (see InpProperties::assign).
      const int remainder =
          assignment.unassigned ? int(assignment.groups.size()) : 0;
      bool hasSolid = false, hasSkin = false;
      for (auto it = assignment.physicalTags.cbegin();
           it != assignment.physicalTags.cend(); ++it) {
        const bool skin = shellTypes.contains(it.key());
        groupDimensions[it.value()] = skin ? 2 : 3;
        if (it.value() == remainder)
          (skin ? hasSkin : hasSolid) = true;
      }
      if (hasSolid && hasSkin) {
        auto surface = QString("UNASSIGNED_SURFACE");
        while (sets.contains("E:" + surface) || sets.contains("N:" + surface))
          surface.prepend('_');
        require(surface.size() <= 80, "未指派壳与膜单元组名称冲突");
        assignment.groups << surface;
        groupDimensions[remainder] = 3;
        groupDimensions[remainder + 1] = 2;
        for (auto it = shellTypes.cbegin(); it != shellTypes.cend(); ++it)
          if (assignment.physicalTags.value(it.key()) == remainder)
            assignment.physicalTags[it.key()] = remainder + 1;
      }
    }
    QMap<QString, QString> instances;
    QStringList nodeGroups;
    int surfaces = 0;
    QMap<QString, QSet<int>> sets;
    QStringList losses;
    // Internal connectivity is always Abaqus order. Gmsh midside nodes
    // follow a different edge traversal for second-order solids.
    static QList<int> reorder(const QList<int> &nodes, bool fromGmsh) {
      const auto order = quadraticSolidOrder(nodes.size());
      if (!order)
        return nodes;
      auto result = nodes;
      for (int i = 0; i < nodes.size(); ++i)
        if (fromGmsh)
          result[i] = nodes[order[i]];
        else
          result[order[i]] = nodes[i];
      return result;
    }
    void validateSets() const {
      for (auto it = sets.cbegin(); it != sets.cend(); ++it) {
        require(QRegularExpression("^[NE]:[A-Z_][A-Z0-9_.-]{0,79}$")
                        .match(it.key())
                        .hasMatch() &&
                    !it->isEmpty(),
                "集合名称无效或集合为空 " + it.key());
        for (int id : *it)
          require(it.key().startsWith("N:") ? xyz.contains(id)
                                            : elements.contains(id),
                  "集合引用缺失编号 " + it.key() + " / " + QString::number(id));
      }
    }
    QByteArray metadata() const {
      QJsonObject json;
      for (auto it = sets.cbegin(); it != sets.cend(); ++it) {
        auto ids = it->values();
        std::sort(ids.begin(), ids.end());
        QJsonArray members;
        for (int id : ids)
          members.append(id);
        json[it.key()] = members;
      }
      return QJsonDocument(json).toJson(QJsonDocument::Compact);
    }
    void restore(const QByteArray &bytes) {
      if (bytes.isEmpty())
        return;
      auto doc = QJsonDocument::fromJson(bytes);
      require(doc.isObject(), "集合元数据已损坏");
      auto map = doc.object();
      for (auto it = map.begin(); it != map.end(); ++it) {
        auto &members = sets[it.key()];
        for (auto id : it.value().toArray())
          members.insert(id.toInt());
      }
      validateSets();
    }
    // Parse part meshes independently. Local labels are scoped to each
    // instance, including when the same part occurs several times.
    void assembly(QFile &file, CaeProgress &task) {
      QMap<QString, Mesh> parts;
      QString part, instance, reference, group;
      QTemporaryFile body;
      bool inside = false, ended = false, generate = false;
      QMap<QString, QMap<int, int>> labels;
      QList<double> translation, rotation;
      auto option = [](QString line, QString key) {
        for (auto token : line.split(','))
          if (token.startsWith(key + "="))
            return token.mid(key.size() + 1);
        return QString();
      };
      auto validName = [](QString s) {
        return QRegularExpression("^[A-Z_][A-Z0-9_.-]{0,79}$")
            .match(s)
            .hasMatch();
      };
      auto appendInstance = [&] {
        const auto &source = parts.constFind(reference).value();
        instances.insert(instance, reference);
        gp_Trsf turn;
        if (!rotation.empty()) {
          auto &r = rotation;
          gp_Vec dir(r[3] - r[0], r[4] - r[1], r[5] - r[2]);
          require(std::isfinite(dir.Magnitude()) && dir.Magnitude() > 1e-14,
                  "旋转轴退化");
          turn.SetRotation(gp_Ax1(gp_Pnt(r[0], r[1], r[2]), gp_Dir(dir)),
                           r[6] * std::acos(-1.) / 180.);
        }
        auto &nodes = labels["N:" + instance];
        auto &cells = labels["E:" + instance];
        for (auto it = source.xyz.cbegin();
             it != source.xyz.cend() && !task.stop; ++it) {
          gp_Pnt point(it->at(0) + translation.value(0),
                       it->at(1) + translation.value(1),
                       it->at(2) + translation.value(2));
          if (!rotation.empty())
            point.Transform(turn);
          require(std::isfinite(point.X()) && std::isfinite(point.Y()) &&
                      std::isfinite(point.Z()),
                  "坐标溢出");
          int id = xyz.size() + 1;
          nodes[it.key()] = id;
          xyz[id] = {point.X(), point.Y(), point.Z()};
        }
        if (task.stop)
          return;
        for (auto it = source.elements.cbegin();
             it != source.elements.cend() && !task.stop; ++it) {
          int id = elements.size() + 1;
          cells[it.key()] = id;
          if (source.shellTypes.contains(it.key()))
            shellTypes[id] = source.shellTypes.value(it.key());
          for (int n : *it)
            elements[id] << nodes.value(n);
          sets["E:" + instance].insert(id);
        }
        if (task.stop)
          return;
        for (auto it = source.sets.cbegin(); it != source.sets.cend(); ++it) {
          auto name = it.key().left(2) + instance + "." + it.key().mid(2);
          require(!sets.contains(name), "集合重名 " + name);
          for (int n : *it)
            sets[name].insert((name.startsWith("N:") ? nodes : cells).value(n));
        }
        for (auto s : source.losses)
          if (!losses.contains(s))
            losses << s;
      };
      QString owner;
      while (!file.atEnd() && !task.stop) {
        auto raw = file.readLine();
        auto s = QString::fromUtf8(raw).trimmed().toUpper();
        if (s.startsWith("**") || s.isEmpty())
          continue;
        auto compact = s;
        compact.remove(' ');
        auto key = compact.section(',', 0, 0);
        require(!compact.contains("INPUT=") && !compact.contains("SYSTEM=") &&
                    key != "*INCLUDE",
                "不支持外部引用及局部坐标");
        if (!part.isEmpty()) {
          if (key != "*ENDPART") {
            require(key != "*PART" && key != "*ASSEMBLY" &&
                        body.write(raw) == raw.size(),
                    "部件结构或写入错误");
            continue;
          }
          require(body.flush(), "部件写入失败");
          body.close();
          parts[part].parse(body.fileName(), true, task);
          part.clear();
          continue;
        }
        if (!instance.isEmpty()) {
          if (key == "*ENDINSTANCE") {
            appendInstance();
            instance.clear();
            continue;
          }
          QList<double> values;
          for (auto item : s.split(',')) {
            bool ok;
            double v = item.toDouble(&ok);
            require(ok && std::isfinite(v), "实例变换数值无效");
            values << v;
          }
          if (values.size() == 3 && translation.isEmpty() && rotation.isEmpty())
            translation = values;
          else if (values.size() == 7 && rotation.isEmpty())
            rotation = values;
          else
            require(false, "实例需要三项平移量及可选七项旋转参数");
          continue;
        }
        if (!s.startsWith('*')) {
          if (!group.isEmpty()) {
            auto it = labels.constFind(owner);
            require(it != labels.cend(), "集合实例不存在 " + owner);
            auto fields = s.split(',');
            if (fields.last().trimmed().isEmpty())
              fields.removeLast();
            auto add = [&](int local) {
              require(it->contains(local), "实例集合编号不存在");
              sets[group].insert(it->value(local));
            };
            if (generate) {
              int a = fields.value(0).toInt(), b = fields.value(1).toInt(),
                  inc = fields.value(2).toInt();
              require(fields.size() == 3 && a > 0 && b >= a && inc > 0 &&
                          (b - a) % inc == 0 && (b - a) / inc < it->size(),
                      "集合范围无效");
              for (qint64 n = a; n <= b; n += inc)
                add(n);
            } else
              for (auto field : fields)
                add(field.toInt());
          } else
            require(!inside, "装配数据缺少关键字");
          continue;
        }
        group.clear();
        if (key == "*PART") {
          part = option(compact, "NAME");
          require(!inside && !ended && validName(part) &&
                      !parts.contains(part) && body.open() && body.resize(0) &&
                      body.seek(0),
                  "部件名称或位置无效");
        } else if (key == "*ASSEMBLY") {
          require(!inside && !ended, "重复装配");
          inside = true;
          losses << "*ASSEMBLY（展开为独立网格）";
        } else if (key == "*ENDASSEMBLY") {
          require(inside, "装配未开始");
          inside = false;
          ended = true;
        } else if (key == "*INSTANCE") {
          instance = option(compact, "NAME");
          reference = option(compact, "PART");
          require(inside && validName(instance) &&
                      !labels.contains("N:" + instance) &&
                      parts.contains(reference) && compact.count(',') == 2,
                  "实例或部件引用无效");
          translation.clear();
          rotation.clear();
        } else if (inside && (key == "*NSET" || key == "*ELSET")) {
          auto prefix = key == "*NSET" ? "N:" : "E:";
          owner = prefix + option(compact, "INSTANCE");
          group = prefix + option(compact, key.mid(1));
          generate = compact.split(',').contains("GENERATE");
          require(labels.contains(owner) && !sets.contains(group) &&
                      !compact.contains("UNSORTED"),
                  "实例集合重名或作用域无效");
          sets[group];
        } else if (key != "*HEADING") {
          require(!inside &&
                      QStringList{"*MATERIAL", "*DENSITY", "*ELASTIC", "*STEP",
                                  "*STATIC", "*ENDSTEP", "*BOUNDARY", "*CLOAD",
                                  "*DLOAD", "*OUTPUT", "*NODEOUTPUT",
                                  "*ELEMENTOUTPUT", "*AMPLITUDE", "*PLASTIC",
                                  "*CYCLICHARDENING", "*RATEDEPENDENT"}
                          .contains(key),
                  "不支持的装配关键字 " + key);
          if (!losses.contains(key))
            losses << key;
        }
      }
      if (task.stop)
        return;
      require(ended && !inside && instance.isEmpty() && part.isEmpty() &&
                  !elements.isEmpty(),
              "装配不完整");
      validateSets();
    }
    void parse(QString file, bool inp, CaeProgress &task) {
      QFile f(file);
      require(f.open(QIODevice::ReadOnly), "无法打开网格");
      if (inp) {
        while (!f.atEnd() && !task.stop) {
          auto line = f.readLine()
                          .trimmed()
                          .toUpper()
                          .replace(" ", "")
                          .split(',')
                          .first();
          if (line == "*ASSEMBLY") {
            require(f.seek(0), "文件无法定位");
            assembly(f, task);
            if (!task.stop)
              validateTypes();
            return;
          }
        }
        if (task.stop)
          return;
        require(f.seek(0), "文件无法定位");
      }
      QString block, group, elementType;
      bool generate = false;
      int partCount = 0;
      QMap<int, QString> volumes, pointSets;
      QMap<int, QSet<int>> physical;
      int definitions = 0;
      int arity = 0;
      int remaining = 0;
      int line = 0;
      while (!f.atEnd() && !task.stop) {
        auto s = QString::fromUtf8(f.readLine()).trimmed().toUpper();
        if (++line % 128 == 0)
          task.percent = 5 + int(45 * f.pos() / qMax<qint64>(1, f.size()));
        QString error =
            QString("第 %1 行 · 无效编号、坐标或连接关系").arg(line);
        if (s.isEmpty() || s.startsWith("**"))
          continue;
        if (inp && s.startsWith('*')) {
          s.remove(' ');
          auto key = s.section(',', 0, 0);
          // ORIENTATION describes a material basis, not a change of the
          // mesh coordinate system. InpProperties validates its definition.
          require(!s.contains("INPUT=") &&
                      (key == "*ORIENTATION" || !s.contains("SYSTEM=")),
                  "不支持外部数据或局部网格坐标系");
          group.clear();
          auto option = [&](QString key) {
            for (auto item : s.split(','))
              if (item.startsWith(key + "="))
                return item.mid(key.size() + 1);
            return QString{};
          };
          if (key == "*NODE" || key == "*ELEMENT") {
            block = key == "*NODE" ? "N" : "E";
            auto label = option(block == "N" ? "NSET" : "ELSET");
            if (!label.isEmpty())
              group = block + ":" + label;
            if (block == "E") {
              elementType = option("TYPE");
              arity = shell_connectivity::arity(elementType);
              if (!arity) {
                require(QStringList{"C3D4", "C3D8", "C3D10", "C3D20"}.contains(
                            elementType),
                        "不支持的单元 " + elementType);
                arity = elementType.mid(3).toInt();
              }
              definitions = 0;
            }
          } else if (key == "*NSET" || key == "*ELSET") {
            require(!s.contains("INSTANCE=") && !s.contains("UNSORTED") &&
                        !(key == "*NSET" && s.contains("ELSET=")),
                    "不支持实例、派生或无序集合");
            block = "S";
            group = (key == "*NSET" ? "N:" : "E:") + option(key.mid(1));
            generate = s.split(',').contains("GENERATE");
            sets[group];
          } else {
            block.clear();
            if (key == "*PART")
              require(++partCount == 1,
                      "多个部件的局部编号不能合并，请分部件导入");
            else if (key == "*HEADING") {
            } else if (!QStringList{"*ENDPART",         "*MATERIAL",
                                    "*DENSITY",         "*ELASTIC",
                                    "*SOLIDSECTION",    "*STEP",
                                    "*SHELLSECTION",    "*SHELLGENERALSECTION",
                                    "*ORIENTATION",     "*MEMBRANESECTION",
                                    "*NODALTHICKNESS",  "*DISTRIBUTIONTABLE",
                                    "*DISTRIBUTION",    "*STATIC",
                                    "*ENDSTEP",         "*BOUNDARY",
                                    "*CLOAD",           "*DLOAD",
                                    "*OUTPUT",          "*NODEOUTPUT",
                                    "*ELEMENTOUTPUT",   "*SURFACE",
                                    "*AMPLITUDE",       "*PLASTIC",
                                    "*CYCLICHARDENING", "*RATEDEPENDENT"}
                            .contains(key))
              require(false,
                      "不支持 " + key +
                          "，请导出单个部件的独立网格，装配位置不会自动应用");
            if (key != "*HEADING" && !losses.contains(key))
              losses << key;
          }
          continue;
        }
        if (!inp && s.startsWith('$')) {
          require(remaining == 0, error);
          block.clear();
          if (s == "$PHYSICALNAMES")
            block = "P";
          if (s == "$MESHFORMAT")
            require(f.readLine().trimmed() == "2.2 0 8",
                    "请选择 MSH 2.2 ASCII 网格");
          if (s == "$NODES" || s == "$ELEMENTS") {
            block = s == "$NODES" ? "N" : "E";
            remaining = f.readLine().trimmed().toInt();
            require(remaining > 0, error);
          }
          continue;
        }
        if (block == "P") {
          auto m = QRegularExpression(
                       (shellTypes.isEmpty() ? QString("^3") : QString("^[23]")) +
                       " +([0-9]+) +\"([A-Z_][A-Z0-9_.-]{0,79})\"$")
                       .match(s);
          if (m.hasMatch())
            volumes[m.captured(1).toInt()] = m.captured(2);
          if (s.startsWith("0 ")) {
            auto group =
                QRegularExpression(
                    R"rx(^0 +([0-9]+) +"([A-Z_][A-Z0-9_.-]{0,79})"$)rx")
                    .match(s);
            if (group.hasMatch())
              pointSets[group.captured(1).toInt()] = group.captured(2);
          }
          continue;
        }
        if (block.isEmpty())
          continue;
        if (!inp)
          require(--remaining >= 0, error);
        auto fields = inp ? s.split(',') : s.simplified().split(' ');
        if (block == "S") {
          if (fields.last().trimmed().isEmpty())
            fields.removeLast();
          require(!fields.empty(), error);
          if (generate) {
            require(fields.size() == 3, error);
            int a = fields[0].toInt(), b = fields[1].toInt(),
                inc = fields[2].toInt();
            require(
                a > 0 && b >= a && inc > 0 && (b - a) % inc == 0 &&
                    (b - a) / inc <
                        (group.startsWith("N:") ? xyz.size() : elements.size()),
                error);
            for (qint64 n = a; n <= b; n += inc)
              sets[group].insert(int(n));
          } else
            for (auto v : fields) {
              require(v.toInt() > 0, error);
              sets[group].insert(v.toInt());
            }
          continue;
        }
        if (inp && block == "E") {
          while (fields.last().trimmed().isEmpty() &&
                 fields.size() <= arity + 1 && !f.atEnd()) {
            fields.removeLast();
            ++line;
            auto more = QString::fromUtf8(f.readLine()).trimmed();
            require(!more.isEmpty() && !more.startsWith('*'), error);
            fields.append(more.split(','));
          }
          if (fields.last().trimmed().isEmpty())
            fields.removeLast();
        }
        auto id = fields.takeFirst().toInt();
        require(id > 0, error);
        if (!group.isEmpty())
          sets[group].insert(id);
        if (block == "N") {
          require(fields.size() == 3 && !xyz.contains(id), error);
          for (auto v : fields) {
            bool ok;
            auto n = v.toDouble(&ok);
            require(ok && std::isfinite(n), error);
            xyz[id] << n;
          }
        } else {
          if (!inp) {
            require(fields.size() >= 2, error);
            int type = fields.takeFirst().toInt();
            if (type == 15 && fields.size() == 4 && fields.first() == "2" &&
                pointSets.contains(fields[1].toInt())) {
              sets["N:" + pointSets.value(fields[1].toInt())].insert(
                  fields.last().toInt());
              continue;
            }
            if (shellTypes.contains(id)) {
              arity = shell_connectivity::arity(shellTypes.value(id));
              require(arity && type == shell_connectivity::mshType(arity),
                      "壳单元类型或编号与 INP 不匹配");
            } else {
              if (type == 1 || type == 2 || type == 3 || type == 8 ||
                  type == 9 || type == 10 || type == 16 || type == 15) {
                require(shellTypes.isEmpty(), "低维单元缺少原壳或膜类型");
                surfaces++;
                continue;
              }
              arity = type == 4    ? 4
                      : type == 5  ? 8
                      : type == 11 ? 10
                      : type == 17 ? 20
                                   : 0;
              require(arity > 0,
                      "不支持的 MSH 单元类型 " + QString::number(type));
            }
            bool ok;
            int tags = fields.takeFirst().toInt(&ok);
            require(ok && tags >= 0 && tags <= fields.size(), error);
            if (tags > 0)
              physical[fields[0].toInt()].insert(id);
            fields = fields.mid(tags);
          }
          require(fields.size() == arity && !elements.contains(id), error);
          QList<int> ids;
          for (auto v : fields) {
            int vertex = v.toInt();
            require(xyz.contains(vertex) && !ids.contains(vertex), error);
            ids << vertex;
          }
          if (inp && shell_connectivity::arity(elementType))
            shellTypes[id] = elementType;
          elements[id] =
              inp || shellTypes.contains(id) ? ids : reorder(ids, true);
          ++definitions;
        }
      }
      if (task.stop)
        return;
      if (inp && !elementType.isEmpty())
        require(definitions > 0, elementType + " 未找到单元连接");
      require(remaining == 0 && !elements.empty(), "未找到完整单元");
      validateTypes();
      for (auto it = physical.begin(); it != physical.end(); ++it)
        if (volumes.contains(it.key()))
          sets["E:" + volumes[it.key()]].unite(it.value());
      validateSets();
    }
    void write(QString path, bool inp,
               const InpProperties::Assignment &assignment = {}) {
      QFile file(path);
      require(file.open(QIODevice::WriteOnly | QIODevice::NewOnly),
              "无法创建网格");
      QTextStream out(&file);
      out.setRealNumberPrecision(17);
      if (inp)
        out << "*Node\n";
      else {
        out << "$MeshFormat\n2.2 0 8\n$EndMeshFormat\n";
        if (!assignment.groups.empty()) {
          out << "$PhysicalNames\n"
              << assignment.groups.size() + nodeGroups.size() << "\n";
          int tag = 0;
          for (auto name : assignment.groups) {
            ++tag;
            out << groupDimensions.value(tag) << " " << tag << " \""
                << name << "\"\n";
          }
          for (const auto &name : nodeGroups)
            out << "0 " << ++tag << " \"" << name << "\"\n";
          out << "$EndPhysicalNames\n";
        }
        out << "$Nodes\n" << xyz.size() << "\n";
      }
      for (auto i = xyz.cbegin(); i != xyz.cend(); ++i) {
        out << i.key();
        for (double v : i.value())
          out << (inp ? ", " : " ") << v;
        out << "\n";
      }
      if (!inp) {
        qint64 count = 0;
        for (const auto &name : nodeGroups)
          count += sets.value("N:" + name).size();
        require(count + elements.lastKey() <= std::numeric_limits<int>::max(),
                "节点集单元编号溢出");
        out << "$EndNodes\n$Elements\n" << elements.size() + count << "\n";
        // libMesh interprets Gmsh point elements as node set memberships.
        qint64 id = elements.lastKey();
        int tag = assignment.groups.size();
        for (const auto &name : nodeGroups) {
          ++tag;
          auto nodes = sets.value("N:" + name).values();
          std::sort(nodes.begin(), nodes.end());
          for (auto node : nodes)
            out << ++id << " 15 2 " << tag << " " << node << " " << node
                << "\n";
        }
      }
      QString last;
      QMap<QPair<int,int>,int> entityByType;
      groupEntities.clear();
      for (auto i = elements.cbegin(); i != elements.cend(); ++i) {
        int n = i.value().size();
        const auto type = shellTypes.value(i.key(), "C3D" + QString::number(n));
        if (inp && last != type)
          out << "*Element, type=" << type << "\n";
        last = type;
        out << i.key();
        if (!inp) {
          const int physical = assignment.physicalTags.value(i.key(), 1);
          const int msh = shellTypes.contains(i.key()) ? shell_connectivity::mshType(n)
                          : n == 4 ? 4 : n == 8 ? 5 : n == 10 ? 11 : 17;
          int entity = physical;
          if (!shellTypes.empty()) {
            // Gmsh can omit one quadrangle family from getElements when
            // QUAD8 and QUAD9 share an entity. Retain one physical group.
            const auto key = qMakePair(physical, msh);
            if (!entityByType.contains(key)) {
              const int next = int(entityByType.size()) + 1;
              entityByType.insert(key, next);
              groupEntities[physical] << next;
            }
            entity = entityByType.value(key);
          }
          out << " " << msh << " 2 " << physical << " " << entity;
        }
        auto nodes =
            inp || shellTypes.contains(i.key()) ? i.value() : reorder(i.value(), false);
        for (int j = 0; j < n; ++j) {
          if (inp && j == 15)
            out << ",\n";
          else
            out << (inp ? ", " : " ");
          out << nodes[j];
        }
        out << "\n";
      }
      if (!inp)
        out << "$EndElements\n";
      else
        for (auto it = sets.cbegin(); it != sets.cend(); ++it) {
          out << (it.key().startsWith("N:") ? "*Nset, nset=" : "*Elset, elset=")
              << it.key().mid(2) << "\n";
          auto ids = it->values();
          std::sort(ids.begin(), ids.end());
          for (int i = 0; i < ids.size(); ++i)
            out << ids[i]
                << ((i + 1) % 16 == 0 || i + 1 == ids.size() ? "\n" : ", ");
        }
      out.flush();
      require(out.status() == QTextStream::Ok && file.flush(), "网格写入失败");
    }
  };
  static QString stats(const TopoDS_Shape &shape) {
    require(!shape.IsNull(), "几何为空");
    NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> faces, solids;
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    TopExp::MapShapes(shape, TopAbs_SOLID, solids);
    require(faces.Extent() > 0 && BRepCheck_Analyzer(shape).IsValid(),
            "拓扑无效，请修复源几何");
    Bnd_Box b;
    BRepBndLib::AddOptimal(shape, b, false, false);
    auto d = b.CornerMax().XYZ() - b.CornerMin().XYZ();
    return QString("%1 体 · %2 面 · %3 × %4 × %5")
        .arg(solids.Extent())
        .arg(faces.Extent())
        .arg(d.X(), 0, 'g', 8)
        .arg(d.Y(), 0, 'g', 8)
        .arg(d.Z(), 0, 'g', 8);
  }
  static int depth(const TopoDS_Shape &shape) {
    if (shape.ShapeType() != TopAbs_COMPOUND &&
        shape.ShapeType() != TopAbs_COMPSOLID)
      return 0;
    int levels = 0;
    for (TopoDS_Iterator it(shape); it.More(); it.Next())
      levels = qMax(levels, depth(it.Value()));
    return levels + 1;
  }
  QStringList fileUnits;
  template <class Reader> TopoDS_Shape load(QString path) {
    Reader reader;
    require(reader.ReadFile(path.toUtf8().constData()) == IFSelect_RetDone &&
                reader.TransferRoots() > 0,
            "格式不符或未找到可转换的几何");
    if constexpr (std::is_same_v<Reader, STEPControl_Reader>) {
      NCollection_Sequence<TCollection_AsciiString> lengths, angles,
          solidAngles;
      reader.FileUnits(lengths, angles, solidAngles);
      for (int i = 1; i <= lengths.Length(); ++i)
        fileUnits << QString::fromLatin1(lengths.Value(i).ToCString());
    }
    return reader.OneShape();
  }

public:
  struct NodalLoad {
    int step;
    QVariantMap params;
    QMap<int, QVariantMap> changes;
  };
  QList<NodalLoad> nodalLoads;
  QStringList forceSummary;
  InpAnalysis analysis;
  struct BoundaryHistory {
    int firstRecord, axis;
    QList<int> revisions;
  };
  QList<BoundaryHistory> boundaryHistories;
  InpProperties properties;
  InpProperties::Assignment assignment;
  PhysicalGroupManifest manifest;
  QTemporaryDir folder;
  QString output, report, setData, meshDigest, originalDeck, shellTypeData;
  QString surfaceLabel;
  QString stressUnit, densityUnit;
  QList<QVariantMap> currentSections;
  QMap<QString, QVariantMap> currentMaterials;

  // The mesh file and the property appendix are built in the same temporary
  // directory. Never copy a partial deck or fall back to the archived source.
  void appendAssignments(const Mesh &mesh) {
    const double stress =
        QMap<QString, double>{{"Pa", 1}, {"MPa", 1e6}, {"GPa", 1e9}}.value(
            stressUnit);
    const double mass =
        QMap<QString, double>{{"kg/m³", 1}, {"t/mm³", 1e12}, {"g/cm³", 1e3}}
            .value(densityUnit);
    require(stress > 0, "缺少源应力单位，无法导出材料");
    QByteArray cards;
    QTextStream out(&cards);
    // Keep the decimal fields short without losing round-trip precision.
    const auto number = [](double v) {
      return QString::number(v, 'g', QLocale::FloatingPointShortest);
    };
    QSet<QString> written;
    element_thickness::Fields fields;
    shell_plies::Frames frames;
    for (const auto &section : currentSections)
      if (!section.value("block").toString().trimmed().isEmpty()) {
        auto why = shell_plies::collectFrames(section, frames);
        require(why.isEmpty(), why);
        why = element_thickness::collect(section, fields);
        require(why.isEmpty(), why);
      }
    for (const auto &line : shell_plies::frameCards(frames, fields))
      out << line << "\n";
    for (const auto &line : element_thickness::cards(fields))
      out << line << "\n";
    QMap<int, double> nodal;
    for (const auto &section : currentSections) {
      const auto groups = section.value("block").toString().simplified().split(
          ' ', Qt::SkipEmptyParts);
      if (groups.isEmpty())
        continue;
      const auto issue = shell_plies::mergeNodal(section, nodal);
      require(issue.isEmpty(), issue);
      const auto option = shell_plies::nodalOption(section) +
                          element_thickness::option(section);
      if (section.contains("nodal_thickness")) {
        auto field = section.value("nodal_thickness").toMap();
        QSet<int> required;
        for (const auto &group : groups)
          for (int element : mesh.sets.value("E:" + group.toUpper()))
            for (int node : mesh.elements.value(element))
              required.insert(node);
        for (int id : required)
          require(field.contains(QString::number(id)),
                  QString("节点 %1 缺少厚度，请重新编辑截面").arg(id));
        require(required.size() == field.size(),
                "节点厚度与当前指派不符，请重新编辑截面");
      }
      const auto method = shell_plies::methodError(section);
      require(method.isEmpty(), method);
      const auto name = section.value("material").toString();
      for (const auto &materialName : shell_plies::materials(section)) {
        const auto &name = materialName;
        if (written.contains(name))
          continue;
        auto m = currentMaterials.value(name);
        auto behavior = m.value("cae_behavior").toMap();
        bool validDensity = true, validNu = false;
        const double rho = behavior.contains("density")
                               ? behavior.take("density").toDouble(&validDensity)
                               : 0.;
        const double nu = m["poissons_ratio"].toDouble(&validNu);
        require(m["type"] == "ComputeIsotropicElasticityTensor" &&
                    validNu && validDensity && behavior.isEmpty() &&
                    std::isfinite(rho) && rho >= 0 &&
                    QRegularExpression("^[A-Za-z_][A-Za-z_0-9.-]{0,79}$")
                        .match(name)
                        .hasMatch(),
                "仅支持常数各向同性弹性和常数密度，检查材料与名称 · " + name);
        out << "*Material, name=" << name << "\n*Elastic\n"
            << number(m["youngs_modulus"].toDouble() / stress) << ", "
            << number(nu) << "\n";
        if (rho > 0) {
          require(mass > 0, "密度源单位未知");
          out << "*Density\n" << number(rho / mass) << "\n";
        }
        written << name;
      }
      const auto type = section.value("type").toString();
      const auto family =
          QMap<QString, QString>{{"SolidSection", "Solid"},
                                 {"ShellSection", "Shell"},
                                 {"MembraneSection", "Membrane"}}
              .value(type);
      require(!family.isEmpty(), "暂不支持此截面 · " + type);
      for (const auto &group : groups) {
        require(mesh.sets.contains("E:" + group.toUpper()),
                "截面区域已失效 · " + group);
        if (section.contains("plies")) {
          double total = 0;
          const auto issue = shell_plies::validate(section, total);
          require(issue.isEmpty(), issue);
          require(
              family == "Shell" &&
                  qFuzzyCompare(total, section.value("thickness").toDouble()),
              "复合壳厚度或类型不匹配");
          out << shell_plies::keywords(section, group).join("\n") << "\n";
          continue;
        }
        if (shell_plies::before(section)) {
          out << "*Shell General Section, elset=" << group
              << ", material=" << name << option
              << shell_plies::generalOption(section) << "\n"
              << number(section.value("thickness").toDouble()) << "\n";
          continue;
        }
        out << "*" << family << " Section, elset=" << group
            << (section.value("section_integration") == "GAUSS"
                    ? ", section integration=GAUSS"
                    : "")
            << ", material=" << name << option << "\n";
        if (family == "Membrane" && !option.isEmpty())
          continue;
        if (family != "Solid")
          out << number(section.value("thickness").toDouble());
        if (family == "Shell")
          out << ", " << section.value("integration_points", 5).toInt();
        out << (family == "Solid" ? ",\n" : "\n");
      }
    }
    for (const auto &line : shell_plies::nodalCards(nodal))
      out << line << "\n";
    out.flush();
    require(!written.isEmpty(), "没有生效的截面指派");
    QFile file(output);
    require(file.open(QIODevice::Append) && file.write(cards) == cards.size() &&
                file.flush(),
            "写入当前截面失败");
    file.close();
    require(file.open(QIODevice::ReadOnly), "无法回读当前截面");
    require(file.size() <= 16 * 1024 * 1024,
            "当前模型超过 16 MiB，无法作为带属性的模型回读");
    auto parsed = InpProperties::read(file.readAll());
    require(parsed.error.isEmpty(), parsed.error);
    require(parsed.materials.size() == written.size() && !parsed.sections.empty(),
            "材料与截面回读不完整");
    parsed.assign(mesh.sets, {}, mesh.elements.keys(), mesh.shellTypes);
    parsed.bindThickness(mesh.sets, mesh.elements, mesh.xyz, false);
  }
  QStringList losses, parts;
  static QString digest(QString path) {
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    require(file.open(QIODevice::ReadOnly) && hash.addData(&file),
            "无法核对网格");
    return QString::fromLatin1(hash.result().toHex());
  }
  void convert(QString file, int k, bool exporting, double scale,
               CaeProgress &task, bool repair = false, bool split = false,
               bool model = false) {
    require(folder.isValid(), "临时目录不可写");
    output = folder.filePath(k == 4 ? (exporting ? "mesh.inp" : "mesh.msh")
                             : !exporting ? "shape.brep"
                             : k == 2     ? "shape.step"
                                          : "shape.igs");
    if (k == 4) {
      Mesh mesh, verified;
      if (!exporting && QFileInfo(file).size() <= 16 * 1024 * 1024) {
        QFile src(file);
        require(src.open(QIODevice::ReadOnly), "无法读取 INP");
        auto bytes = src.readAll();
        require(bytes.size() == src.size(), "INP 读取不完整");
        properties = InpProperties::read(bytes);
        if (model)
          analysis = InpAnalysis::read(bytes);
        originalDeck = QString::fromLatin1(bytes.toBase64());
        file = folder.filePath("source.inp");
        QFile snapshot(file);
        require(snapshot.open(QIODevice::WriteOnly) &&
                    snapshot.write(bytes) == bytes.size() && snapshot.flush(),
                "INP 快照失败");
      }
      if (exporting && !shellTypeData.isEmpty()) {
        require(!meshDigest.isEmpty() && digest(file) == meshDigest,
                "壳网格已改变，请重新导入");
        const auto types =
            QJsonDocument::fromJson(shellTypeData.toUtf8()).object();
        require(!types.empty(), "缺少壳单元类型");
        for (auto it = types.begin(); it != types.end(); ++it)
          mesh.shellTypes[it.key().toInt()] = it.value().toString();
      }
      mesh.parse(file, !exporting, task);
      if (!exporting && !model && properties.available()) {
        try {
          properties.bindThickness(mesh.sets, mesh.elements, mesh.xyz,
                                   !mesh.instances.empty());
        } catch (const std::runtime_error &e) {
          properties.error = QString::fromUtf8(e.what());
        }
      }
      if (!exporting && !mesh.shellTypes.isEmpty()) {
        QJsonObject types;
        for (auto it = mesh.shellTypes.cbegin(); it != mesh.shellTypes.cend();
             ++it)
          types[QString::number(it.key())] = it.value();
        shellTypeData = QString::fromUtf8(
            QJsonDocument(types).toJson(QJsonDocument::Compact));
        verified.shellTypes = mesh.shellTypes;
        require(!model || (analysis.steps.isEmpty() &&
                           analysis.restraints.isEmpty() &&
                           analysis.forces.isEmpty()),
                "含壳或膜的模型暂不支持导入分析步、约束或载荷");
      }
      if (task.stop)
        return;
      if (exporting && !setData.isEmpty()) {
        require(!meshDigest.isEmpty() && digest(file) == meshDigest,
                "网格已改变，无法沿用原集合，请重新导入");
        mesh.restore(setData.toUtf8());
      }
      if (model) {
        require(!exporting && !originalDeck.isEmpty(),
                "模型导入限 16 MiB 以内的 INP");
        require(properties.error.isEmpty(), properties.error);
        assignment = properties.assign(mesh.sets, mesh.instances,
                                       mesh.elements.keys(), mesh.shellTypes);
        properties.bindThickness(mesh.sets, mesh.elements, mesh.xyz,
                                 !mesh.instances.empty());
        const int firstUnassigned = int(assignment.groups.size());
        mesh.partitionSurfaces(assignment);
        for (auto it = assignment.derived.cbegin();
             it != assignment.derived.cend(); ++it)
          mesh.sets.insert("E:" + it.key(), it.value());
        for (auto it = mesh.sets.cbegin(); it != mesh.sets.cend(); ++it)
          if (it.key().startsWith("N:")) {
            const auto name = it.key().mid(2);
            require(!assignment.groups.contains(name),
                    "节点集与实体区域同名 · " + name);
            mesh.nodeGroups << name;
          }
        require(mesh.nodeGroups.size() + assignment.groups.size() < 65535,
                "物理组数量过多");
        QMap<int, int> dofs;
        // Only the exact same set and DOF can modify an existing condition.
        // Different sets sharing a constrained node must still be rejected.
        QMap<QPair<QString, int>, int> histories;
        boundaryHistories.clear();
        for (int record = 0; record < analysis.restraints.size(); ++record) {
          const auto &bc = analysis.restraints.at(record);
          auto ns = mesh.sets.constFind("N:" + bc.set);
          require(ns != mesh.sets.cend(), "边界引用不存在的节点集 · " + bc.set);
          for (int axis = bc.first; axis <= bc.last; ++axis) {
            auto key = qMakePair(bc.set, axis);
            if (histories.contains(key)) {
              auto &series = boundaryHistories[histories.value(key)];
              int last = series.revisions.empty() ? series.firstRecord
                                                  : series.revisions.last();
              require(analysis.restraints.at(last).step < bc.step,
                      "同一步重复约束节点自由度 · " + bc.set);
              require(bc.ramp || !bc.amplitude.isEmpty(),
                      "跨步重定义位移需要斜坡或表格幅值 · " + bc.set);
              series.revisions << record;
              continue;
            }
            for (auto node : *ns) {
              require(!(dofs[node] & (1 << axis)),
                      "重复约束节点自由度 · " + bc.set);
              dofs[node] |= 1 << axis;
            }
            histories.insert(key, boundaryHistories.size());
            boundaryHistories.append(BoundaryHistory{record, axis, {}});
          }
        }
        if (!analysis.forces.empty() || !analysis.resetForces.empty()) {
          const auto plan = analysis.resolveForces(mesh.sets, dofs);
          require(plan.error.isEmpty(), plan.error);
          forceSummary = plan.summary;
          const auto &vectors = plan.vectors;
          QMap<int, int> region;
          for (auto it = mesh.elements.cbegin(); it != mesh.elements.cend();
               ++it)
            for (auto node : *it) {
              int tag = assignment.physicalTags.value(it.key());
              if (!region.contains(node))
                region[node] = tag;
              else if (region.value(node) != tag)
                region[node] = -1;
            }
          auto placeForce = [&](const QString &target, QVariantMap params) {
            QVariantMap targets;
            for (int node : mesh.sets.value("N:" + target)) {
              int tag = region.value(node);
              require(tag > 0, "集中力节点缺少唯一的实体区域 · " +
                                   QString::number(node));
              QStringList coords;
              for (auto coordinate : mesh.xyz.value(node))
                coords << QString::number(coordinate, 'g', 17);
              targets.insert(
                  QString::number(node),
                  QVariantMap{{"point", coords.join(" ")},
                              {"block", assignment.groups[tag - 1]}});
            }
            require(!targets.empty(), "集中力节点集为空 · " + target);
            params["type"] = "Concentrated";
            if (targets.size() == 1) {
              params.insert(targets.first().toMap());
              params["node_a"] = targets.firstKey();
            } else {
              params["node_set"] = target;
              params["node_targets"] = targets;
            }
            return params;
          };
          for (auto step = vectors.cbegin(); step != vectors.cend(); ++step)
            for (auto it = step->cbegin(); it != step->cend(); ++it)
              nodalLoads.append(
                  {step.key(),
                   placeForce(it.key(), {{"components", it.value().join(" ")}}),
                   plan.changes.value({step.key(), it.key()})});
          for (const auto &row : plan.timed)
            nodalLoads.append(
                {row.step, placeForce(row.set, row.params), row.changes});
        }
        if (assignment.unassigned) {
          QMap<int, QSet<int>> remainder;
          for (auto it = assignment.physicalTags.cbegin();
               it != assignment.physicalTags.cend(); ++it)
            if (it.value() >= firstUnassigned)
              remainder[it.value()].insert(it.key());
          for (auto it = remainder.cbegin(); it != remainder.cend(); ++it) {
            // Reuse an exported remainder only if its membership is exact.
            // A user's unrelated UNASSIGNED set must not be overwritten.
            auto &name = assignment.groups[it.key() - 1];
            auto candidate = name;
            while (candidate.startsWith('_')) {
              candidate.remove(0, 1);
              if (!mesh.sets.contains("N:" + candidate) &&
                  mesh.sets.value("E:" + candidate) == it.value())
                name = candidate;
            }
            mesh.sets["E:" + name] = it.value();
          }
        }
      }
      mesh.write(output, exporting, assignment);
      if (exporting && !currentSections.empty())
        appendAssignments(mesh);
      verified.parse(output, exporting, task);
      if (task.stop)
        return;
      if (!exporting)
        meshDigest = digest(output);
      if (model) {
        manifest.mesh_path = output;
        manifest.mesh_sha256 = meshDigest;
        manifest.mesh_dim = mesh.shellTypes.size() == mesh.elements.size() ? 2 : 3;
        manifest.node_count = mesh.xyz.size();
        manifest.element_count = mesh.elements.size();
        int tag = 0;
        for (const auto &name : assignment.groups) {
          const auto key = "E:" + name;
          require(verified.sets.value(key) == mesh.sets.value(key),
                  "MSH 截面分区回读不一致 · " + name);
          ++tag;
          const auto entities = mesh.groupEntities.value(tag, QList<int>{tag});
          manifest.groups.append(
              PhysicalGroupEntry{name,
                                 mesh.groupDimensions.value(tag),
                                 entities,
                                 int(entities.size()),
                                 int(verified.sets.value(key).size()),
                                 {}});
        }
      }
      if (model) {
        int tag = assignment.groups.size();
        for (const auto &name : mesh.nodeGroups) {
          const auto key = "N:" + name;
          require(verified.sets.value(key) == mesh.sets.value(key),
                  "MSH 节点集回读不一致 · " + name);
          const int count = verified.sets.value(key).size();
          manifest.groups.append(
              PhysicalGroupEntry{name, 0, {++tag}, count, count, {}});
        }
      }
      if (!exporting && !mesh.sets.empty()) {
        setData = QString::fromUtf8(mesh.metadata());

        verified.restore(setData.toUtf8());
      }
      require(mesh.xyz == verified.xyz && mesh.elements == verified.elements &&
                  mesh.shellTypes == verified.shellTypes &&
                  mesh.sets == verified.sets,
              "节点、连接或集合回读不一致");
      losses = mesh.losses;
      QStringList types;
      for (auto it = mesh.elements.cbegin(); it != mesh.elements.cend(); ++it) {
        auto name = mesh.shellTypes.value(it.key(),
                                          "C3D" + QString::number(it->size()));
        if (!types.contains(name))
          types << name;
      }
      if (model)
        manifest.element_type = types.join("/");
      report =
          QString(
              "回读一致 · %1 节点 · %2 体单元 (%3) · %4 个集合。坐标原值，INP "
              "无单位。未传递 %5 个低维单元及未命名分组。")
              .arg(mesh.xyz.size())
              .arg(mesh.elements.size())
              .arg(types.join("/"))
              .arg(mesh.sets.size())
              .arg(mesh.surfaces);
      if (!mesh.shellTypes.isEmpty()) {
        const auto membranes = types.filter("M3D").size();
        surfaceLabel = !membranes ? "壳单元"
                       : types.filter(QRegularExpression("^S")).isEmpty()
                           ? "膜单元"
                           : "壳与膜单元";
        if (mesh.mixed())
          surfaceLabel = QString("%1 个体单元 · %2 个%3")
                             .arg(mesh.elements.size() - mesh.shellTypes.size())
                             .arg(mesh.shellTypes.size())
                             .arg(surfaceLabel);
        report.replace(
            QString("%1 体单元").arg(mesh.elements.size()),
            mesh.mixed()
                ? surfaceLabel
                : QString("%1 %2").arg(mesh.elements.size()).arg(surfaceLabel));
      }
      if (!mesh.sets.empty())
        report +=
            "\n工程保留（非独立 MSH） " + mesh.sets.keys().mid(0, 6).join("、");
      if (!exporting)
        report += originalDeck.isEmpty()
                      ? "\n超过 16 MiB，工程不保留原文件，请自行留存。"
                      : "\n保留 INP 原件，可单独导出。编辑不会写回原件。";
      if (exporting && !currentSections.empty())
        report +=
            "\n已回读当前截面和弹性材料 · " + stressUnit + "，不含分析步。";
      if (!losses.empty())
        report += "\n仅导入网格时将忽略 " + losses.join("、");
      return;
    }
    auto cad = [&](QString path) {
      return k == 2 ? load<STEPControl_Reader>(path)
                    : load<IGESControl_Reader>(path);
    };
    auto brep = [](QString path) {
      TopoDS_Shape shape;
      BRep_Builder builder;
      require(BRepTools::Read(shape, path.toUtf8().constData(), builder),
              "BREP 读取失败");
      return shape;
    };
    task.percent = 5;
    auto shape = exporting ? brep(file) : cad(file);
    if (task.stop)
      return;
    task.percent = 35;
    if (repair && !exporting) {
      ShapeFix_Shape fixer(shape);
      fixer.Perform();
      shape = fixer.Shape();
    }
    auto before = stats(shape);
    if (!exporting && scale != 1.0) {
      gp_Trsf tr;
      tr.SetScale(gp_Pnt(0, 0, 0), scale);
      shape = BRepBuilderAPI_Transform(shape, tr, true).Shape();
    }
    if (!exporting && split) {
      NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> solids,
          faces, used;
      TopExp::MapShapes(shape, TopAbs_SOLID, solids);
      TopExp::MapShapes(shape, TopAbs_FACE, faces);
      require(solids.Extent() > 0, "未找到实体，请选择合并导入");
      for (int i = 1; i <= solids.Extent(); ++i) {
        if (task.stop)
          return;
        const auto &solid = solids.FindKey(i);
        TopExp::MapShapes(solid, TopAbs_FACE, used);
        auto part = folder.filePath(QString("body-%1.brep").arg(i));
        require(BRepTools::Write(solid, part.toUtf8().constData()) &&
                    stats(solid) == stats(brep(part)),
                "拆分部件回读失败");
        parts << part;
      }
      require(used.Extent() == faces.Extent(),
              "存在独立曲面，请选择合并导入以保留");
    }
    bool ok = false;
    auto path = output.toUtf8();
    if (!exporting)
      ok = BRepTools::Write(shape, path.constData());
    else if (k == 2) {
      STEPControl_Writer writer;
      ok = writer.Transfer(shape, STEPControl_AsIs) == IFSelect_RetDone &&
           writer.Write(path.constData()) == IFSelect_RetDone;
    } else {
      IGESControl_Writer writer("MM", 1);
      ok = writer.AddShape(shape) && writer.Write(path.constData());
    }
    require(ok, "写入失败");
    task.percent = 80;
    if (task.stop)
      return;
    auto after = stats(exporting ? cad(output) : brep(output));
    report = (repair ? QString("修复后 ") : QString()) +
             QString("转换前 %1\n回读后 %2\nCAD 按 mm 读取，倍率 "
                     "%3。%4不传递材料、集合、载荷、装配关系和特征历史。")
                 .arg(before, after)
                 .arg(exporting ? 1. : scale)
                 .arg(before == after || (!exporting && scale != 1.)
                          ? ""
                          : "尺寸或拓扑统计有变化。");
    if (!fileUnits.empty())
      report += "\nSTEP 文件单位 " + fileUnits.join("/");
    report +=
        QString(" · 几何复合层级 %1 · %2。装配名、约束与实例引用不重建。")
            .arg(depth(shape))
            .arg(parts.empty() ? "单个部件"
                               : QString("拆成 %1 个部件").arg(parts.size()));
  }
};
} // namespace gmp
