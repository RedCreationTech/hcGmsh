#include "gmp/AssemblyGeometryService.h"

#include <QFileInfo>
#include <QMap>
#include <QSet>

#include <algorithm>
#include <set>
#include <stdexcept>

#ifdef GMP_ENABLE_GMSH_GUI
#include "InstancePartition.h"
#include <QTemporaryDir>
#include <TopExp_Explorer.hxx>
#include <gmsh.h>
#endif

#include "gmp/PhysicalGroupService.h"

namespace gmp {

AssemblyBuildResult
AssemblyGeometryService::build(const QVariantList &instances,
                               PhysicalGroupService *groups,
                               const QVariantList &sets) {
  AssemblyBuildResult result;
#ifndef GMP_ENABLE_GMSH_GUI
  Q_UNUSED(instances);
  Q_UNUSED(groups);
  Q_UNUSED(sets);
  result.error = "Gmsh is not enabled in this build.";
  return result;
#else
  if (instances.isEmpty()) {
    result.error = "No assembly instances are configured.";
    return result;
  }

  QList<QVariantMap> sorted_instances;
  for (const QVariant& value : instances) {
    sorted_instances.append(value.toMap());
  }
  std::stable_sort(sorted_instances.begin(), sorted_instances.end(),
                   [](const QVariantMap& lhs, const QVariantMap& rhs) {
                     return lhs.value("order").toInt() <
                            rhs.value("order").toInt();
                   });

  try {
    gmsh::clear();
    gmsh::model::add("assembly");

    struct InstanceEntities {
      QString id;
      QString source;
      QMap<QString, std::vector<int>> regions;
      QString name;
      int dim = -1;
      std::vector<int> tags;
      double seed = 0;
    };
    QList<InstanceEntities> instance_groups;
    int visible_count = 0;
    QList<QPair<gmsh::vectorpair, double>> childSeeds;
    QMap<QString, int> localInstances;
    for (const auto &set : sets) {
      const auto members = set.toMap().value("instance_regions").toMap();
      for (auto i = members.cbegin(); i != members.cend(); ++i)
        localInstances.insert(i.key(), set.toMap().value("group_dim").toInt());
    }
    for (const QVariantMap& instance : sorted_instances) {
      const QString visible =
          instance.value("visible", "true").toString().trimmed().toLower();
      if (visible == "false" || visible == "0") {
        continue;
      }
      const QString name = instance.value("name").toString().trimmed();
      auto place = [&](const QVariantMap& instance, const gmsh::vectorpair& imported) {
        const double sx = instance.value("scale_x", "1").toDouble();
        const double sy = instance.value("scale_y", "1").toDouble();
        const double sz = instance.value("scale_z", "1").toDouble();
        if (sx <= 0.0 || sy <= 0.0 || sz <= 0.0) {
          throw std::runtime_error(
              QString("Instance '%1' scale must be positive.").arg(name).toStdString());
        }
        if (sx != 1.0 || sy != 1.0 || sz != 1.0) {
          gmsh::model::occ::dilate(imported, 0.0, 0.0, 0.0, sx, sy, sz);
        }
        if (instance.value("mirror_x").toBool())
          gmsh::model::occ::mirror(imported, 1, 0, 0, 0);
        const double pi = 3.14159265358979323846;
        const double rx = instance.value("rotate_x", "0").toDouble() * pi / 180.0;
        const double ry = instance.value("rotate_y", "0").toDouble() * pi / 180.0;
        const double rz = instance.value("rotate_z", "0").toDouble() * pi / 180.0;
        if (rx != 0.0) {
          gmsh::model::occ::rotate(imported, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, rx);
        }
        if (ry != 0.0) {
          gmsh::model::occ::rotate(imported, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, ry);
        }
        if (rz != 0.0) {
          gmsh::model::occ::rotate(imported, 0.0, 0.0, 0.0, 0.0, 0.0, 1.0, rz);
        }
        gmsh::model::occ::translate(
            imported, instance.value("translate_x", "0").toDouble(),
            instance.value("translate_y", "0").toDouble(),
            instance.value("translate_z", "0").toDouble());

      };
      const bool model = instance.value("type") == "ModelInstance";
      const auto sources = model ? instance.value("components").toList() : QVariantList{instance};
      if (sources.isEmpty())
        throw std::runtime_error("Source model missing, empty or cyclic.");
      // Match the source geometry before placement. The same part can be
      // imported many times, each time with a different set of numeric tags.
      InstanceEntities group;
      group.id = instance.value("instance_id").toString();
      group.source = instance.value("source_id").toString();
      if (model)
        group.source = instance.value("model_workspace").toString();
      auto bindRegions = [&](const QVariantMap &leaf,
                             const gmsh::vectorpair &entities,
                             TopoDS_Shape base,
                             const QList<InstanceCell> &origins) {
        if (!localInstances.contains(group.id) ||
            (model && leaf.value("source_dim").toInt() !=
                          localInstances.value(group.id)))
          return;
        const QString prefix =
            model ? leaf.value("component_path").toString() + "/" : QString();
        auto names = leaf.value("source_regions")
                         .toString()
                         .split(' ', Qt::SkipEmptyParts);
        if (model && names.empty())
          names << "whole";
        for (auto &name : names)
          name.prepend(prefix);
        if (QSet<QString>(names.begin(), names.end()).size() != names.size())
          throw std::runtime_error("局部区域名称重复");
        BRep_Builder builder;
        if (base.IsNull() &&
            !BRepTools::Read(
                base, leaf.value("source_path").toString().toUtf8().constData(),
                builder))
          throw std::runtime_error("局部集源几何已改变，请重新选区");
        if (!origins.empty()) {
          QStringList inherited;
          for (const auto &cell : origins) {
            int index = cell.origin;
            if (index < 0 || index >= names.size())
              throw std::runtime_error("切分前局部区域数量已改变");
            inherited << names[index];
          }
          names = inherited;
        }
        TopTools_IndexedMapOfShape shapes;
        const int dim = TopExp_Explorer(base, TopAbs_SOLID).More() ? 3 : 2;
        TopExp::MapShapes(base, dim == 3 ? TopAbs_SOLID : TopAbs_FACE, shapes);
        if (shapes.Extent() != names.size() ||
            names.size() != int(entities.size()))
          throw std::runtime_error("局部集区域数量不符，请核对源部件");
        QSet<int> claimed;
        for (int i = 0; i < names.size(); ++i) {
          GProp_GProps props;
          if (dim == 3)
            BRepGProp::VolumeProperties(shapes(i + 1), props);
          else
            BRepGProp::SurfaceProperties(shapes(i + 1), props);
          int match = -1;
          for (auto [d, tag] : entities) {
            if (d != dim)
              continue;
            double x, y, z, mass;
            gmsh::model::occ::getCenterOfMass(d, tag, x, y, z);
            gmsh::model::occ::getMass(d, tag, mass);
            if (std::abs(mass - props.Mass()) > 1e-7 * std::abs(mass) ||
                props.CentreOfMass().Distance(gp_Pnt(x, y, z)) >
                    1e-7 * std::max(1., std::pow(std::abs(mass), 1. / dim)))
              continue;
            if (match >= 0)
              throw std::runtime_error("局部区域存在多个匹配项");
            match = tag;
          }
          if (match < 0 || claimed.contains(match))
            throw std::runtime_error("无法唯一匹配局部区域");
          claimed.insert(match);
          group.regions[names[i]].push_back(match);
          if (!origins.empty())
            for (const auto &key : origins[i].ancestors)
              group.regions[names[i] + key].push_back(match);
        }
      };
      gmsh::vectorpair imported;
      for (const auto &value : sources) {
        const auto child = value.toMap();
        const auto source = child.value("source_path").toString();
        if (name.isEmpty() || !QFileInfo(source).isFile())
          throw std::runtime_error(
              QString("Instance '%1' has no readable Part BREP source.")
                  .arg(name)
                  .toStdString());
        gmsh::vectorpair entities;
        TopoDS_Shape partitioned;
        QList<InstanceCell> origins;
        auto planes = child.value("instance_planes").toList();
        if (planes.empty()) {
          gmsh::model::occ::importShapes(source.toStdString(), entities, true,
                                         "brep");
        } else {
          QTemporaryDir temp;
          auto file = temp.filePath("partition.brep").toStdString();
          TopoDS_Shape base;
          BRep_Builder builder;
          if (!child.value("independent").toBool() || !temp.isValid() ||
              !BRepTools::Read(base, source.toUtf8().constData(), builder))
            throw std::runtime_error("无法读取独立实例的源几何");
          try {
            partitioned = partitionInstance(
                base, planes,
                localInstances.contains(group.id) ? &origins : nullptr);
            if (!BRepTools::Write(partitioned, file.c_str()))
              throw std::runtime_error("无法写入实例切分几何");
          } catch (const Standard_Failure &) {
            throw std::runtime_error("实例切分失败，请复核源部件");
          }
          gmsh::model::occ::importShapes(file, entities, true, "brep");
        }
        if (entities.empty())
          throw std::runtime_error("No geometry in assembly instance.");
        bindRegions(child, entities, partitioned, origins);
        if (model) {
          place(child, entities);
          for (const auto &pose : child.value("parent_poses").toList())
            place(pose.toMap(), entities);
          if (child.value("independent").toBool() &&
              child.value("mesh_size").toDouble() > 0)
            childSeeds.append({entities, child.value("mesh_size").toDouble()});
        }
        imported.insert(imported.end(), entities.begin(), entities.end());
      }
      place(instance, imported);
      int top_dim = -1;
      for (const auto& entity : imported) {
        top_dim = std::max(top_dim, entity.first);
      }
      group.name = name;
      if (instance.value("independent").toBool())
        group.seed = instance.value("mesh_size").toDouble();
      group.dim = top_dim;
      for (const auto& entity : imported) {
        if (entity.first == top_dim) {
          group.tags.push_back(entity.second);
        }
      }
      instance_groups.append(group);
      ++visible_count;
    }
    if (visible_count == 0) {
      throw std::runtime_error("No visible assembly instances are configured.");
    }

    gmsh::model::occ::synchronize();
    for (const auto &source : childSeeds) {
      gmsh::vectorpair vertices;
      gmsh::model::getBoundary(source.first, vertices, false, false, true);
      gmsh::model::mesh::setSize(vertices, source.second);
    }
    for (const auto& group : instance_groups) {
      if (group.dim < 0 || group.tags.empty()) {
        continue;
      }
      const int volume_group =
          gmsh::model::addPhysicalGroup(group.dim, group.tags);
      gmsh::model::setPhysicalName(group.dim, volume_group,
                                   group.name.toStdString());

      gmsh::vectorpair top_entities;
      for (int tag : group.tags) {
        top_entities.emplace_back(group.dim, tag);
      }
      if (group.seed > 0) {
        gmsh::vectorpair vertices;
        gmsh::model::getBoundary(top_entities, vertices, false, false, true);
        gmsh::model::mesh::setSize(vertices, group.seed);
      }
      gmsh::vectorpair boundary;
      gmsh::model::getBoundary(top_entities, boundary, true, false, false);
      std::set<int> boundary_tags;
      for (const auto& entity : boundary) {
        if (entity.first == group.dim - 1) {
          boundary_tags.insert(std::abs(entity.second));
        }
      }
      if (!boundary_tags.empty()) {
        const std::vector<int> tags(boundary_tags.begin(), boundary_tags.end());
        const int surface_group =
            gmsh::model::addPhysicalGroup(group.dim - 1, tags);
        gmsh::model::setPhysicalName(group.dim - 1, surface_group,
                                     (group.name + "_surface").toStdString());
      }
    }

    // Resolve every member against this build, never reuse numeric Gmsh tags.
    for (const auto &set : sets) {
      auto fields = set.toMap();
      auto label = fields.value("name").toString();
      int dim = fields["group_dim"].toInt();
      std::set<int> tags;
      auto fail = [&](QString reason) {
        throw std::runtime_error((label + " · " + reason).toStdString());
      };
      for (auto &g : instance_groups)
        if (g.name == label || g.name + "_surface" == label)
          fail("集合与实例物理组重名");
      for (const auto &id : fields["instance_ids"].toStringList()) {
        auto it = std::find_if(instance_groups.cbegin(), instance_groups.cend(),
                               [&](const auto &g) { return g.id == id; });
        if (it == instance_groups.cend() || it->dim != dim)
          fail("集合成员缺失、隐藏或维度已改变，请检查实例");
        if (fields.contains("instance_regions")) {
          auto names =
              fields["instance_regions"].toMap().value(id).toStringList();
          if (names.isEmpty() || it->source.isEmpty() ||
              it->source != fields["region_parts"].toMap().value(id))
            fail("集合的源部件已改变");
          for (const auto &g : names) {
            if (!it->regions.contains(g))
              fail("集合区域已失效 " + g);
            const auto &pieces = it->regions[g];
            tags.insert(pieces.begin(), pieces.end());
          }
        } else
          tags.insert(it->tags.begin(), it->tags.end());
      }
      if (tags.empty())
        fail("集合没有有效成员");
      gmsh::model::addPhysicalGroup(dim,
                                    std::vector<int>(tags.begin(), tags.end()),
                                    -1, label.toStdString());
    }

    // 用户定义的接触/固定/加载专用面组在默认实例组之后恢复。恢复逻辑
    // 只接受所属实例内几何签名一致的实体，防止 Part 修改后把旧组静默
    // 绑定到同 tag 的另一张面。
    if (groups) {
      groups->restore(&result.log_lines);
    }

    result.ok = true;
    result.visible_count = visible_count;
    return result;
  } catch (const std::exception& ex) {
    try {
      gmsh::clear();
    } catch (...) {
    }
    result.ok = false;
    result.error = QString::fromUtf8(ex.what());
    qWarning("Assembly build failed: %s", ex.what());
    return result;
  }
#endif
}

}  // namespace gmp
