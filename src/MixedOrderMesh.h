#pragma once

#include "ScopedGmshFileModel.h"
#include "gmp/MooseInputGenerator.h"
#include "gmp/MooseSnapshot.h"
#include <map>
#include <set>

namespace gmp {
// Only split independent bodies. Shared degrees of freedom would require a
// constraint between the two approximation spaces, even at coincident nodes.
inline MooseInputGenerator::Input::MixedOrder
mixedOrderMesh(const PhysicalGroupManifest &mesh) {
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
        return reject("仅支持独立的 TET4、TET10、HEX8 和 HEX20 区域");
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
          if (owner.emplace(node, order).first->second != order)
            return reject("不同阶次共享节点，请统一交界面阶次");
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
        if (!apart)
          return reject("不同阶次的包围盒相交，无法确认实体独立，请统一阶次");
      }
      boxes.push_back(box);
    }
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
      std::vector<size_t> nodes;
      std::vector<double> xyz;
      m::getNodesForPhysicalGroup(dim, tag, nodes, xyz);
      for (size_t i = 0; i < nodes.size(); ++i) {
        if (!owner.count(nodes[i]))
          return reject(name + " 含未关联的面节点");
        auto order = owner.at(nodes[i]);
        layout.sides[name].insert(order);
        if (order == 1)
          layout.linear_corners[name]
              << QString("%1 %2 %3")
                     .arg(QString::number(xyz.at(3 * i), 'g', 17),
                          QString::number(xyz.at(3 * i + 1), 'g', 17),
                          QString::number(xyz.at(3 * i + 2), 'g', 17));
      }
    }
    return layout;
  } catch (...) {
    return reject("无法识别体组或阶次，请检查网格");
  }
}
} // namespace gmp
