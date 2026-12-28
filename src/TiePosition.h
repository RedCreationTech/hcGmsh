#pragma once
#include "gmp/MooseInputGenerator.h"
#include <cmath>
#include <limits>

namespace gmp {
struct TiePosition {
  QString error, summary;
  bool move = false;

  TiePosition(const MooseInputGenerator::Input::MixedOrder &layout,
              const QVariantMap &params) {
    const bool nodal = params.value("tie_method") == "node";
    if (nodal && (layout.tie_nodes != layout.tie_bound.size() ||
                  (layout.tie_nodes == 0 && (layout.tie_shared.isEmpty() ||
                                             !layout.tie_free.isEmpty())) ||
                  layout.tie_weights.size() !=
                      layout.tie_nodes + layout.tie_shared.size())) {
      error = "节点到面绑定缺少可验证的主面插值权重";
      return;
    }
    bool ok = false;
    const double limit =
        params.value("tolerance", layout.tie_default_tolerance).toDouble(&ok);
    const double gap = layout.tie_gap;
    if (!ok || !std::isfinite(limit) || limit < 0 || !std::isfinite(gap) ||
        gap < 0) {
      error = "绑定位置容差必须是非负有限数";
      return;
    }
    const bool adjust = params.value("adjust", true).toBool();
    if (nodal && layout.tie_projection_limit >= 0 &&
        (layout.tie_projection_limit != limit ||
         layout.tie_projection_adjust != adjust)) {
      error = "位置容差或初始调整已变更，请重新计算节点投影";
      return;
    }
    if ((layout.tie_folds || layout.tie_bilinear) &&
        (layout.tie_folds < 0 || layout.tie_bilinear < 0 ||
         (layout.tie_folds && layout.tie_bilinear) || !nodal || gap != 0)) {
      error =
          "非平面绑定需节点到面，曲面须在共同区域完全重合，折面须逐点计算间隙";
      return;
    }
    if (layout.tie_fold_gap) {
      if (!layout.tie_folds || layout.tie_edge_nodes ||
          layout.tie_fold_offsets < 0 ||
          layout.tie_fold_offsets > layout.tie_nodes ||
          !std::isfinite(layout.tie_fold_max_distance) ||
          layout.tie_fold_max_distance < 0 ||
          layout.tie_fold_max_distance > limit ||
          (layout.tie_fold_offsets > 0) != (layout.tie_fold_max_distance > 0)) {
        error = "请重新核对折面投影距离和位置容差";
        return;
      }
      summary = QString("位置容差 %1 · 最大绑定距离 %2")
                    .arg(limit)
                    .arg(layout.tie_fold_max_distance, 0, 'g', 9);
    } else
      summary = QString("初始间隙 %1 · 位置容差 %2").arg(gap).arg(limit);
    if (nodal)
      summary.prepend(
          QString("节点到面 · %1 个投影节点 · ").arg(layout.tie_nodes));
    const auto surfaceSummary =
        layout.tie_bilinear
            ? QString(" · 双线性曲面 %1 片").arg(layout.tie_bilinear)
        : layout.tie_folds ? QString(" · 折边 %1 段").arg(layout.tie_folds)
                           : QString();
    summary += surfaceSummary;
    if (!layout.tie_seams.isEmpty()) {
      if (!nodal || !layout.tie_bound.contains(layout.tie_seams) ||
          layout.tie_free.intersects(layout.tie_seams)) {
        error = "共边投影节点必须属于绑定组";
        return;
      }
      summary += QString(" · 其中共边投影 %1").arg(layout.tie_seams.size());
    }
    if (!layout.tie_shared.contains(layout.tie_shared_mids)) {
      error = "共享边中点必须属于共享节点集";
      return;
    }
    if (!layout.tie_shared.isEmpty()) {
      if (!nodal || layout.tie_shared_selector.isEmpty() || gap > 0 ||
          layout.tie_shared.intersects(layout.tie_bound) ||
          layout.tie_shared.intersects(layout.tie_free)) {
        error = "共享节点与绑定投影范围冲突";
        return;
      }
      for (auto id : layout.tie_shared) {
        auto it = layout.tie_weights.constFind(id);
        if (it == layout.tie_weights.cend() || it->size() != 1 ||
            it->value(id) != 1.) {
          error = "共享节点必须按同一编号传递位移";
          return;
        }
      }
      if (!layout.tie_nodes) {
        if (layout.tie_shared_selector != "1" || layout.tie_edge_nodes) {
          error = "全部共享时不能筛除共享节点或进行边缘投影";
          return;
        }
        summary =
            QString("节点到面 · %1 个节点全部共享（角点 %2，边中点 %3）"
                    " · 无需投影和初始调整 · 位置容差 %4")
                .arg(layout.tie_shared.size())
                .arg(layout.tie_shared.size() - layout.tie_shared_mids.size())
                .arg(layout.tie_shared_mids.size())
                .arg(limit) +
            surfaceSummary;
        return;
      }
      summary +=
          QString(" · 共享角点 %1")
              .arg(layout.tie_shared.size() - layout.tie_shared_mids.size());
      if (!layout.tie_shared_mids.isEmpty())
        summary +=
            QString(" · 共享边中点 %1").arg(layout.tie_shared_mids.size());
      summary += "，不重复绑定";
    }
    if (gap - limit > 8 * std::numeric_limits<double>::epsilon() * gap) {
      error = QString("初始间隙 %1 超出位置容差 %2，无法提交绑定")
                  .arg(gap)
                  .arg(limit);
      return;
    }
    if (!layout.tie_free.isEmpty()) {
      if (layout.tie_selector.isEmpty() ||
          !std::isfinite(layout.tie_nearest_free) ||
          layout.tie_nearest_free <= limit) {
        error = QString("位置容差包含主面边缘外的从面节点（最近距离 "
                        "%1），请减小容差或沿边界切分")
                    .arg(layout.tie_nearest_free);
        return;
      }
      summary += QString(" · 绑定 %1，未绑定 %2")
                     .arg(layout.tie_nodes)
                     .arg(layout.tie_free.size());
      if (layout.tie_bilinear || layout.tie_folds)
        summary += QString(" · 最近未绑定距离 %1")
                       .arg(layout.tie_nearest_free, 0, 'g', 9);
    }
    if (layout.tie_edge_nodes)
      summary += QString(" · 边缘投影 %1").arg(layout.tie_edge_nodes);
    const int changes = gap > 0               ? layout.tie_nodes
                        : layout.tie_fold_gap ? layout.tie_fold_offsets
                                              : layout.tie_edge_nodes;
    move = changes && adjust;
    if (move) {
      error = layout.tie_adjust_error;
      if (error.isEmpty() &&
          (layout.tie_transform.isEmpty() || layout.tie_nodes <= 0))
        error = "无法确认从面初始调整范围";
      summary += QString(" · 调整 %1 个从面节点").arg(changes);
    } else if (layout.tie_edge_nodes) {
      summary += " · 保留偏移";
    } else if (gap > 0 || layout.tie_fold_offsets)
      summary += " · 保留间隙";
    else if (layout.tie_free.isEmpty())
      summary += (layout.tie_bilinear || layout.tie_folds)
                     ? " · 从面节点已匹配，无需调整初始位置"
                     : " · 重合面已匹配，无需调整初始位置";
  }
};
} // namespace gmp
