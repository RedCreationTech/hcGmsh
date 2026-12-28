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
    if (nodal && (layout.tie_nodes < 1 ||
                  layout.tie_weights.size() != layout.tie_nodes)) {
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
    summary = QString("初始间隙 %1 · 位置容差 %2").arg(gap).arg(limit);
    if (nodal)
      summary.prepend(
          QString("节点到面 · %1 个投影节点 · ").arg(layout.tie_nodes));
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
    }
    move = gap > 0 && params.value("adjust", true).toBool();
    if (move) {
      error = layout.tie_adjust_error;
      if (error.isEmpty() &&
          (layout.tie_transform.isEmpty() || layout.tie_nodes <= 0))
        error = "无法确认从面初始调整范围";
      summary += QString(" · 调整 %1 个从面节点").arg(layout.tie_nodes);
    } else if (gap > 0)
      summary += " · 保留间隙";
    else if (layout.tie_free.isEmpty())
      summary += " · 重合面已匹配，无需调整初始位置";
  }
};
} // namespace gmp
