#pragma once
#include <QtWidgets>

namespace gmp {
inline void recordTourWindow(QWidget *window, QTimer &recorder,
                             QElapsedTimer &clock, QPoint &pointer,
                             const QString &clip) {
  QDir().mkpath(clip);
  clock.start();
  QObject::connect(&recorder, &QTimer::timeout, &recorder, [&, clip, window] {
    QImage frame(window->size(), QImage::Format_RGB32);
    frame.fill(Qt::white);
    QPainter paint(&frame);
    paint.drawPixmap(window->rect(), window->grab());
    // Qt does not promise a stacking order for topLevelWidgets(). Paint
    // child dialogs after their owners, with popup menus above both.
    QMap<int, QList<QWidget *>> layers;
    QList<QWidget *> menus;
    for (auto w : QApplication::topLevelWidgets()) {
      if (w->isVisible() &&
          (w->objectName() == "helpWorkspaceWindow" ||
           (w->parentWidget() &&
            ((qobject_cast<QDialog *>(w) && w->windowType() != Qt::Popup) ||
             qobject_cast<QMenu *>(w))))) {
        if (qobject_cast<QMenu *>(w)) {
          menus << w;
          continue;
        }
        int depth = 0;
        for (auto parent = w->parentWidget(); parent;
             parent = parent->parentWidget())
          depth += int(parent->isWindow());
        layers[depth] << w;
      }
    }
    auto draw = [&](QWidget *w) {
      auto r =
          QRect(window->mapFromGlobal(w->mapToGlobal(QPoint())), w->size());
      paint.drawPixmap(r, w->grab());
      paint.setPen(QColor("#8394a6"));
      paint.drawRect(r);
    };
    for (const auto &group : layers)
      for (auto w : group)
        draw(w);
    for (auto menu : menus)
      draw(menu);
    paint.setPen(QPen(QColor("#ffc13d"), 2));
    paint.setBrush(QColor(245, 154, 23, 65));
    paint.drawEllipse(pointer, 9, 9);
    paint.end();
    frame.save(clip + "/" + QString::number(clock.elapsed()) + ".jpg", "JPG",
               94);
  });
  recorder.start(100);
}
} // namespace gmp
