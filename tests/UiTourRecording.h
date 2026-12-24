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
    for (auto w : QApplication::topLevelWidgets()) {
      if (w->isVisible() &&
          (w->objectName() == "helpWorkspaceWindow" ||
           (w->parentWidget() &&
            ((qobject_cast<QDialog *>(w) && w->windowType() != Qt::Popup) ||
             qobject_cast<QMenu *>(w))))) {
        auto r =
            QRect(window->mapFromGlobal(w->mapToGlobal(QPoint())), w->size());
        paint.drawPixmap(r, w->grab());
        paint.setPen(QColor("#8394a6"));
        paint.drawRect(r);
      }
    }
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
