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
    if (gap - limit > 8 * std::numeric_limits<double>::epsilon() * gap) {
      error = QString("初始间隙 %1 超出位置容差 %2，无法提交绑定")
                  .arg(gap)
                  .arg(limit);
      return;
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
    else
      summary += " · 重合面已匹配，无需调整初始位置";
  }
};
} // namespace gmp
