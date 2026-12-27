#pragma once
#include "CaeXYAxis.h"
#include <QRectF>

namespace gmp::xy {
// The controls measure Y upwards from the lower left. Store a fraction of
// the available travel so a dragged legend survives resizing and tiling.
struct Position {
  int alignment = 4;
  bool manual = false;
  double x = .5, y = .5;
  QPointF fraction() const {
    if (manual)
      return {x, y};
    return {(alignment % 3) * .5, 1. - (alignment / 3) * .5};
  }
  QRectF place(QRectF box, QSizeF size) const {
    size = size.boundedTo(box.size());
    auto f = fraction();
    return {box.left() + f.x() * (box.width() - size.width()),
            box.top() + (1 - f.y()) * (box.height() - size.height()),
            size.width(), size.height()};
  }
  void move(QRectF box, QSizeF size, QPointF origin) {
    auto ratio = [](double distance, double span) {
      return span > 0 ? std::clamp(distance / span, 0., 1.) : 0.;
    };
    x = ratio(origin.x() - box.left(), box.width() - size.width());
    y = ratio(box.bottom() - origin.y() - size.height(),
              box.height() - size.height());
    manual = true;
  }
};
struct GridLayout {
  enum Mode { Fit, Square, Manual } mode = Fit;
  int size = 75, width = 90, height = 90;
  Position position;
  QRectF place(QRectF available) const {
    QSizeF dimensions = available.size();
    if (mode == Square) {
      double side = qMin(available.width(), available.height()) * size / 100.;
      dimensions = {side, side};
    } else if (mode == Manual)
      dimensions = {available.width() * width / 100.,
                    available.height() * height / 100.};
    return position.place(available, dimensions);
  }
};
struct Extremes {
  QPointF low, high;
  explicit Extremes(const QList<QPointF> &points)
      : low(points.first()), high(low) {
    for (auto p : points) {
      if (p.y() < low.y())
        low = p;
      if (p.y() > high.y())
        high = p;
    }
  }
};
} // namespace gmp::xy
