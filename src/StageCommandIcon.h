#pragma once
#include "gmp/IconFactory.h"
#include <QAction>
#include <QToolButton>

namespace gmp {
inline void stageCommandIcon(QToolButton* button, const QString& label) {
  const auto icon = icons::toolbar("stage_" + button->objectName());
  if (auto* action = button->defaultAction()) {
    action->setIcon(icon);
    action->setToolTip(label);
  }
  button->setIcon(icon);
  button->setToolButtonStyle(Qt::ToolButtonIconOnly);
  button->setIconSize(QSize(22, 22));
  button->setToolTip(label);
  button->setAccessibleName(label);
}
}  // namespace gmp
