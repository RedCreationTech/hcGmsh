#pragma once
#include <QToolButton>
#include <QPainter>

namespace gmp {
inline QToolButton *directionButton(QWidget *owner, const QString &name, const QString &label) {
  auto button = new QToolButton(owner);
  button->setObjectName(name);
  button->setAccessibleName(label);
  button->setToolTip(label);
  button->setCheckable(true);
  // A paired arrow remains identifiable at high display scaling.
  QPixmap pixmap(48, 48);
  pixmap.setDevicePixelRatio(2);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(QPen(QColor("#205b99"), 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  for (int i = 0; i < 2; ++i) {
    painter.drawLine(4, 8, 20, 8);
    painter.drawPolyline(QPolygon({{16,4}, {20,8}, {16,12}}));
    painter.translate(24, 24);
    painter.rotate(180);
  }
  painter.end();
  button->setIcon(QIcon(pixmap));
  button->setIconSize(QSize(22,22));
  return button;
}
} // namespace gmp
