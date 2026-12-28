#include "gmp/AssemblyGeometryService.h"

#include <QFileInfo>
#include <QMap>
#include <QSet>

#include <algorithm>
#include <set>
#include <stdexcept>

#ifdef GMP_ENABLE_GMSH_GUI
#include "InstanceBoundary.h"
#include "InstancePartition.h"
#include <QTemporaryDir>
#include <TopExp_Explorer.hxx>
#include <gmsh.h>
#endif

#include "gmp/PhysicalGroupService.h"

namespace gmp {

#ifdef GMP_ENABLE_GMSH_GUI
namespace {
// Match the operations in the Gmsh placement loop. OCC dilate and mirror
// convert analytic geometry to splines, even for a uniform scale. Rotations
// and translations leave the existing representation intact. The numerical
// surface integrals have to be taken on the same representation as the tag.
TopoDS_Shape forBoundaryMatch(TopoDS_Shape face, QVariantMap pose) {
  auto stretch = [&](double x, double y, double z) {
    gp_Mat matrix;
    matrix.SetDiagonal(x, y, z);
    face =
        BRepBuilderAPI_GTransform(face, gp_GTrsf(matrix, gp_XYZ(0, 0, 0)), true)
            .Shape();
  };
  const double x = pose.value("scale_x", 1.).toDouble();
  const double y = pose.value("scale_y", 1.).toDouble();
  const double z = pose.value("scale_z", 1.).toDouble();
  if (x != 1 || y != 1 || z != 1)
    stretch(x, y, z);
  if (pose.value("mirror_x").toBool())
    stretch(-1, 1, 1);
  for (auto key : {"scale_x", "scale_y", "scale_z", "mirror_x"})
    pose.remove(key);
  return instance_boundary::place(face, pose);
}
} // namespace
#endif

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
      QMap<int, QMap<QString, std::vector<int>>> regions;
      QMap<int, QMap<QString, instance_boundary::Measure>> boundaries;
      QMap<QString, gmsh::vectorpair> componentRoots;
      std::vector<int> shells;
      QString name;
      int dim = -1;
      std::vector<int> tags;
      double seed = 0;
    };
    QList<InstanceEntities> instance_groups;
    int visible_count = 0;
    QList<QPair<gmsh::vectorpair, double>> childSeeds;
    using BoundaryKeys = QMap<int, QSet<QString>>;
    QMap<QString, QMap<QString, BoundaryKeys>> requested;
    QMap<QString, QSet<int>> localInstances;
    for (const auto &set : sets) {
      const auto members = set.toMap().value("instance_regions").toMap();
      int dim = set.toMap().value("group_dim").toInt();
      for (auto i = members.cbegin(); i != members.cend(); ++i)
        for (const auto &ref : i.value().toStringList()) {
          if (ref.startsWith("@boundary:") && dim >= 0 && dim <= 2)
            requested[i.key()][instance_boundary::component(ref)][dim].insert(
                ref);
          else
            localInstances[i.key()].insert(dim);
        }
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
                             const QList<InstanceCell> &origins, int dim) {
        if (!localInstances.value(group.id).contains(dim))
          return;
        const bool skin = dim == 2 && leaf.value("source_dim").toInt() == 3;
        const auto available =
            std::count_if(entities.begin(), entities.end(),
                          [=](const auto &e) { return e.first == dim; });
        if (!available)
          return;
        const QString prefix =
            model ? leaf.value("component_path").toString() + "/" : QString();
        auto names = leaf.value(skin ? "source_shells" : "source_regions")
                         .toString()
                         .split(' ', Qt::SkipEmptyParts);
        if (model && !skin && names.empty())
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
        if (skin && !leaf.value("source_shell_faces").toString().isEmpty()) {
          auto mapped = leaf.value("source_shell_faces").toString().split(' ', Qt::SkipEmptyParts);
          for (auto &name : mapped)
            name.prepend(prefix);
          if (QSet<QString>(mapped.begin(), mapped.end()) != QSet<QString>(names.begin(), names.end()))
            throw std::runtime_error("壳面引用与源面组不一致");
          names = mapped;
        }
        if (dim == 3 && !origins.empty()) {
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
        if (dim == 3)
          TopExp::MapShapes(base, TopAbs_SOLID, shapes);
        else
          for (TopExp_Explorer f(base, TopAbs_FACE, TopAbs_SOLID); f.More();
               f.Next())
            shapes.Add(f.Current());
        if (shapes.Extent() != names.size() || names.size() != available)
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
          group.regions[dim][names[i]].push_back(match);
          if (dim == 3 && !origins.empty())
            for (const auto &key : origins[i].ancestors)
              group.regions[dim][names[i] + key].push_back(match);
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
        const bool mixed =
            !child.value("source_shells").toString().trimmed().isEmpty();
        if (planes.empty()) {
          gmsh::model::occ::importShapes(source.toStdString(), entities, !mixed,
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
          gmsh::model::occ::importShapes(file, entities, !mixed, "brep");
        }
        if (mixed) {
          // With highestDimOnly Gmsh excludes the free shell faces. Import
          // all dimensions, then remove solid boundaries and lower topology.
          gmsh::vectorpair roots;
          std::set<int> faces;
          for (auto [dim, tag] : entities) {
            if (dim == 3)
              roots.emplace_back(dim, tag);
            if (dim == 2)
              faces.insert(tag);
          }
          for (auto [dim, tag] : roots) {
            std::vector<int> loops;
            std::vector<std::vector<int>> walls;
            gmsh::model::occ::getSurfaceLoops(tag, loops, walls);
            for (const auto &loop : walls)
              for (int face : loop)
                faces.erase(std::abs(face));
          }
          if (faces.empty() || roots.empty())
            throw std::runtime_error("混合部件缺少实体或独立壳面");
          for (int tag : faces)
            roots.emplace_back(2, tag);
          entities = std::move(roots);
        }
        if (entities.empty())
          throw std::runtime_error("No geometry in assembly instance.");
        for (int dim : {3, 2})
          bindRegions(child, entities, partitioned, origins, dim);
        // Resolve only the requested boundary references on the current
        // source BREP. Reject ambiguous signatures instead of reusing a tag.
        const auto path =
            model ? child.value("component_path").toString() : QString();
        const auto byPath = requested.value(group.id);
        if (byPath.contains(path) || byPath.contains(QString())) {
          auto shape = partitioned;
          BRep_Builder builder;
          if (shape.IsNull() &&
              !BRepTools::Read(shape, source.toUtf8().constData(), builder))
            throw std::runtime_error("无法读取边界几何");
          auto resolve = [&](const TopoDS_Shape &sourceShape,
                             const QString &owner) {
            const auto wanted = byPath.value(owner);
            for (auto it = wanted.cbegin(); it != wanted.cend(); ++it) {
              int dim = it.key();
              auto resolveOne = [&](const TopoDS_Shape &part,
                                    const QString &key) {
                if (!it->contains(key))
                  return;
                if (group.boundaries[dim].contains(key))
                  throw std::runtime_error("实例边界存在重合项，请重新选取");
                auto placed = part;
                if (!owner.isEmpty()) {
                  placed = forBoundaryMatch(placed, child);
                  for (const auto &pose : child.value("parent_poses").toList())
                    placed = forBoundaryMatch(placed, pose.toMap());
                }
                group.boundaries[dim][key] = instance_boundary::measure(
                    forBoundaryMatch(placed, instance), dim);
              };
              if (dim == 2) {
                TopTools_IndexedDataMapOfShapeListOfShape faces;
                TopExp::MapShapesAndAncestors(sourceShape, TopAbs_FACE,
                                              TopAbs_SOLID, faces);
                for (int i = 1; i <= faces.Extent(); ++i) {
                  const auto &part = faces.FindKey(i);
                  if (!faces(i).IsEmpty())
                    resolveOne(part,
                               instance_boundary::reference(part, 2, owner));
                  if (faces(i).Extent() != 1 && faces(i).Extent() <= 2)
                    resolveOne(part, instance_boundary::sidedReference(faces, i,
                                                                       owner));
                }
                continue;
              }
              TopTools_IndexedMapOfShape shapes;
              instance_boundary::map(sourceShape, dim, shapes);
              for (int i = 1; i <= shapes.Extent(); ++i) {
                const auto &part = shapes(i);
                if (dim == 1 && BRep_Tool::Degenerated(TopoDS::Edge(part)))
                  continue;
                resolveOne(part,
                           instance_boundary::reference(part, dim, owner));
              }
            }
          };
          if (!path.isEmpty() && byPath.contains(path)) {
            group.componentRoots.insert(path, entities);
            resolve(shape, path);
          }
          // Older nested sets used the combined shape's coordinates.
          // Resolve those only when still unique across the entire model.
          if (byPath.contains(QString()))
            resolve(model ? instance_boundary::inModel(shape, child) : shape,
                    {});
        }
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
        } else if (entity.first == 2)
          group.shells.push_back(entity.second);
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
    for (auto &group : instance_groups) {
      if (group.boundaries.empty())
        continue;
      // Coincident interfaces can have identical centres, areas and bounds.
      // Descend from the exact leaf's roots after placement, once per leaf.
      using Levels = QMap<int, QSet<int>>;
      QMap<QString, Levels> cached;
      QMap<QString, QSet<int>> freeFaces;
      auto candidatesFor = [&](const QString &path, int dim, bool shell) {
        if (!cached.contains(path)) {
          auto &levels = cached[path];
          if (path.isEmpty()) {
            for (int tag : group.tags)
              levels[group.dim].insert(tag);
            for (int tag : group.shells)
              levels[2].insert(tag);
          } else {
            for (auto [d, tag] : group.componentRoots.value(path))
              levels[d].insert(tag);
          }
          freeFaces[path] = levels.value(2);
          for (int d = group.dim; d > 0; --d) {
            gmsh::vectorpair roots, children;
            for (int tag : levels.value(d))
              roots.emplace_back(d, tag);
            if (!roots.empty())
              gmsh::model::getBoundary(roots, children, false, false, false);
            for (auto [childDim, tag] : children)
              levels[childDim].insert(std::abs(tag));
          }
          levels[2].subtract(freeFaces.value(path));
        }
        return shell ? freeFaces.value(path) : cached[path].value(dim);
      };
      // Transformations can renumber lower-dimensional OCC entities.
      // Search the placed instance only, including shared interior faces.
      for (auto it = group.boundaries.cbegin(); it != group.boundaries.cend();
           ++it) {
        const int dim = it.key();
        // An old assembly-frame set and a new path-qualified set may
        // intentionally reference the same physical entity.
        QMap<QString, QSet<int>> claimedByPath;
        for (auto req = it->cbegin(); req != it->cend(); ++req) {
          const auto path = instance_boundary::component(req.key());
          // Ordinary boundary sets can intentionally name the very same
          // interface as an oriented surface.
          const auto signature = req.key().section("@component:", 0, 0);
          const bool shell = signature.contains("@shell:");
          const bool internal = signature.contains("@inner:");
          auto &claimed =
              claimedByPath[(internal ? "interface:" : "geometry:") + path];
          const auto candidates = candidatesFor(path, dim, shell);
          int match = -1;
          for (int tag : candidates) {
            double x, y, z, mass = 0;
            if (dim) {
              gmsh::model::occ::getCenterOfMass(dim, tag, x, y, z);
              gmsh::model::occ::getMass(dim, tag, mass);
            } else {
              std::vector<double> xyz;
              gmsh::model::getValue(0, tag, {}, xyz);
              x = xyz.at(0);
              y = xyz.at(1);
              z = xyz.at(2);
            }
            double scale =
                dim ? std::max(1., std::pow(std::abs(mass), 1. / dim)) : 1.;
            if (std::abs(mass - req->mass) > 1.e-7 * std::abs(mass) ||
                req->center.Distance(gp_Pnt(x, y, z)) > 1.e-7 * scale)
              continue;
            if (match >= 0)
              throw std::runtime_error("边界存在多个匹配项，请重新选取");
            match = tag;
          }
          if (match < 0 || claimed.contains(match))
            throw std::runtime_error("无法唯一匹配实例边界");
          claimed.insert(match);
          group.regions[dim][req.key()].push_back(match);
        }
      }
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
      if (!group.shells.empty())
        gmsh::model::addPhysicalGroup(2, group.shells, -1,
                                      (group.name + "_shells").toStdString());
      if (group.seed > 0) {
        gmsh::vectorpair vertices;
        auto seedEntities = top_entities;
        for (int tag : group.shells)
          seedEntities.emplace_back(2, tag);
        gmsh::model::getBoundary(seedEntities, vertices, false, false, true);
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

    QSet<QString> groupNames;
    for (const auto &g : instance_groups) {
      groupNames << g.name << g.name + "_surface";
      if (!g.shells.empty())
        groupNames << g.name + "_shells";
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
      if (fields.contains("inheritance_error"))
        fail(fields.value("inheritance_error").toString());
      if (groupNames.contains(label))
        fail("集合与现有物理组重名");
      groupNames.insert(label);
      for (const auto &id : fields["instance_ids"].toStringList()) {
        auto it = std::find_if(instance_groups.cbegin(), instance_groups.cend(),
                               [&](const auto &g) { return g.id == id; });
        if (it == instance_groups.cend() ||
            (it->dim != dim && !(dim == 2 && !it->shells.empty()) &&
             !(fields.contains("instance_regions") &&
               it->boundaries.contains(dim))))
          fail("集合成员缺失、隐藏或维度已改变，请检查实例");
        if (fields.contains("instance_regions")) {
          auto names =
              fields["instance_regions"].toMap().value(id).toStringList();
          if (names.isEmpty() || it->source.isEmpty() ||
              it->source != fields["region_parts"].toMap().value(id))
            fail("集合的源部件已改变");
          const auto available = it->regions.constFind(dim);
          for (const auto &g : names) {
            if (available == it->regions.cend() || !available->contains(g))
              fail("集合区域已失效 " + g);
            const auto &pieces = available->constFind(g).value();
            tags.insert(pieces.begin(), pieces.end());
          }
        } else {
          const auto &all = dim == it->dim ? it->tags : it->shells;
          tags.insert(all.begin(), all.end());
        }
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
