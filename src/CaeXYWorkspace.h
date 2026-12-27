#pragma once
#include "CaeXYAxis.h"
#include <QFont>
#include <QObject>
#include <QPen>
#include <QPointer>
class QAction;
class QDialog;
class QListWidget;
class QMenu;
class QTableWidget;
class QWidget;

namespace gmp {
namespace xy {
struct AxisStyle {
  Scale scale;
  NumberLabel label;
  bool defaultTitle = true;
  QString title;
  int placement = 2, length = 5, labelSide = 2, frequency = 1;
  struct Line {
    QColor color = QColor("#21354b");
    int style = 0, width = 1;
    QPen pen() const {
      return QPen(color, width, Qt::PenStyle(int(Qt::SolidLine) + style));
    }
  } axis, tick;
  QColor titleColor = QColor("#21354b");
  QFont titleFont, labelFont;
  AxisStyle() { titleFont.setBold(true); }
};
struct Axes {
  AxisStyle style[2];
};

} // namespace xy
class MainWindow;
// Session data lives outside the project, results archives and MCP model.
class CaeXYWorkspace final : public QObject {
  MainWindow *host;
  QWidget *modelView, *chart;
  QMenu *plotMenu;
  QPointer<QDialog> manager;
  QListWidget *list = nullptr;
  QMap<QString, xy::Series> curves;
  friend class CaeViewports;
  xy::Plots plots;
  xy::Axes axes[2];
  QPointer<QDialog> axisEditor;
  QAction *axisAction;
  QWidget *peerView = nullptr, *peerChart = nullptr;
  bool exchanging = false;
  int slot = 0;
  void attachPeer(QWidget *model);
  void renderPlots();
  QString nextName() const;
  QStringList selected() const;
  void sync(QStringList select);
  void edit(QString name);
  void duplicate(QString name, bool rename);
  void remove(QStringList names);
  void restoreView();

public:
  CaeXYWorkspace(MainWindow *w, QWidget *model);
  void fromTable(QTableWidget *grid);
  void manage(QString focus = {});
  void plot(QStringList names);
  void editAxis(int index);
  bool plotting() const { return !plots.current.empty(); }
  const auto &data() const { return curves; }
};
} // namespace gmp
