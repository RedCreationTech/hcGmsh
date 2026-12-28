#pragma once

#include "MortarSurface.h"
#include "ScopedGmshFileModel.h"
#include "gmp/MooseInputGenerator.h"
#include "gmp/MooseSnapshot.h"
#include <map>
#include <set>

namespace gmp {
// Keep displacement spaces separate. A coincident interface requires an
// explicit, geometrically verified tie.
inline MooseInputGenerator::Input::MixedOrder
mixedOrderMesh(const PhysicalGroupManifest &mesh, const QStringList &tie = {},
               bool nodal = false, const QVariantMap &options = {}) {
  MooseInputGenerator::Input::MixedOrder layout;
  auto reject = [&](QString error) {
    layout.error = "混阶实体 · " + error;
    return layout;
  };
  namespace m = gmsh::model::mesh;
  try {
    bool ok = false;
    if (sha256_file_hex(mesh.mesh_path, &ok) != mesh.mesh_sha256 || !ok)
      return reject("无法确认网格版本，请重新导入");
    double area = 0;
    if (!tie.isEmpty()) {
      if (tie.size() != 2 || tie.first() == tie.last())
        return reject("请选择两个不同的绑定面");
      const auto areas = pressure::exteriorAreas(
          mesh, {tie.first(), tie.last()}, nullptr, true);
      area = areas.value(tie.first());
      if (!(area > 0.) || !(areas.value(tie.last()) > 0.))
        return reject("绑定面必须为完整实体外表面");
    }
    ScopedGmshFileModel file(mesh.mesh_path);
    std::vector<int> types;
    m::getElementTypes(types, 3);
    if (types.size() < 2)
      return {};
    std::map<int, int> orders;
    std::set<int> unique;
    for (int type : types) {
      std::string name;
      int dim, order, count, corners;
      std::vector<double> local;
      m::getElementProperties(type, name, dim, order, count, local, corners);
      orders[type] = order;
      unique.insert(order);
    }
    if (unique.size() < 2)
      return {};
    for (int type : types)
      if (type != 4 && type != 5 && type != 11 && type != 17)
        return reject("仅支持 TET4、TET10、HEX8 和 HEX20 区域");
    gmsh::vectorpair volumes;
    gmsh::model::getEntities(volumes, 3);
    std::map<size_t, int> owner;
    QMap<QString, int> labels;
    struct Box {
      double lo[3], hi[3];
      int order;
    };
    std::vector<Box> boxes;
    for (auto [dim, entity] : volumes) {
      m::getElementTypes(types, dim, entity);
      if (types.empty())
        continue;
      std::vector<int> physical;
      gmsh::model::getPhysicalGroupsForEntity(dim, entity, physical);
      if (physical.size() != 1)
        return reject("每个实体须属于唯一体组");
      std::string label;
      gmsh::model::getPhysicalName(dim, physical.front(), label);
      auto name = QString::fromStdString(label);
      if (name.isEmpty() || name.contains(' '))
        return reject("请给每个体组设置不含空格的名称");
      int order = orders.at(types.front());
      if (labels.value(name, order) != order)
        return reject(name + " 同一体组含多种阶次");
      labels[name] = order;
      if (!layout.blocks[order].contains(name))
        layout.blocks[order] << name;
      for (int type : types) {
        if (orders.at(type) != order)
          return reject(name + " 同一实体含多种阶次");
        std::vector<size_t> cells, nodes;
        m::getElementsByType(type, cells, nodes, entity);
        for (auto node : nodes)
          if (owner.emplace(node, order).first->second != order) {
            if (tie.isEmpty())
              return reject(
                  "不同阶次共享节点，请在交界面创建节点到面绑定或统一阶次");
            layout.tie_shared.insert(node);
          }
      }
      Box box;
      box.order = order;
      auto &a = box.lo, &b = box.hi;
      gmsh::model::getBoundingBox(dim, entity, a[0], a[1], a[2], b[0], b[1],
                                  b[2]);
      for (const auto &other : boxes) {
        if (other.order == order)
          continue;
        bool apart = false;
        for (int i = 0; i < 3; ++i)
          apart |= a[i] > other.hi[i] || b[i] < other.lo[i];
        if (!apart && tie.isEmpty())
          return reject("不同阶次的包围盒相交，请为重合界面创建绑定或统一阶次");
      }
      boxes.push_back(box);
    }
    QMap<QString, int> tags;
    gmsh::vectorpair sides;
    gmsh::model::getPhysicalGroups(sides, 2);
    for (auto [dim, tag] : sides) {
      std::string label;
      gmsh::model::getPhysicalName(dim, tag, label);
      auto name = QString::fromStdString(label);
      if (name.isEmpty())
        continue;
      if (name.startsWith("gmp_side_"))
        return reject("请更换保留的边界前缀 gmp_side_");
      if (layout.sides.contains(name))
        return reject("重复边界名称 " + name);
      tags[name] = tag;
      std::vector<size_t> nodes;
      std::vector<double> xyz;
      m::getNodesForPhysicalGroup(dim, tag, nodes, xyz);
      // A shared corner alone does not identify a face's interpolation
      // order. Its remaining nodes (or the facet type) determine the side.
      QSet<int> sideOrders;
      if (!layout.tie_shared.isEmpty()) {
        std::vector<int> entities;
        gmsh::model::getEntitiesForPhysicalGroup(dim, tag, entities);
        for (auto surface : entities) {
          m::getElementTypes(types, dim, surface);
          for (int type : types) {
            std::string kind;
            int d, order, count, corners;
            std::vector<double> local;
            m::getElementProperties(type, kind, d, order, count, local, corners);
            sideOrders.insert(order);
          }
        }
      }
      for (size_t i = 0; i < nodes.size(); ++i) {
        if (!owner.count(nodes[i]))
          return reject(name + " 含未关联的面节点");
        auto order = owner.at(nodes[i]);
        if (layout.tie_shared.contains(nodes[i])) {
          if (sideOrders.size() != 1)
            return reject(name + " 共享节点所属面阶次不唯一，请分别建面");
          order = *sideOrders.cbegin();
        }
        layout.sides[name].insert(order);
        if (order == 1)
          layout.linear_corners[name]
              << QString("%1 %2 %3")
                     .arg(QString::number(xyz.at(3 * i), 'g', 17),
                          QString::number(xyz.at(3 * i + 1), 'g', 17),
                          QString::number(xyz.at(3 * i + 2), 'g', 17));
      }
    }
    if (!tie.isEmpty()) {
      if (layout.sides.value(tie.first()) != QSet<int>{1} ||
          layout.sides.value(tie.last()) != QSet<int>{2})
        return reject("请选择一阶主面和二阶从面，可点交换更正顺序");
      if (!nodal && !layout.tie_shared.isEmpty())
        return reject("共享节点请改用节点到面，避免重复绑定共享节点");
      if (!mortar::matchPlanes(tags.value(tie.first()), tags.value(tie.last()),
                               area, nodal, options, owner, layout))
        return reject(layout.error.isEmpty()
                          ? QString("绑定需两侧实体分离、平行面投影轮廓沿从面单"
                                    "元边界且边中点居中")
                          : layout.error);
      if (nodal &&
          !mortar::solverIndices(mesh.mesh_path, owner, layout.tie_indices))
        return reject("节点到面需要可核对体单元顺序的 MSH 2.2 文本网格");
      layout.tie = tie;
    }
    return layout;
  } catch (...) {
    return reject("无法识别体组或阶次，请检查网格");
  }
}
} // namespace gmp
