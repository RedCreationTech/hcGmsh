#pragma once
#include "CaeMovingFrame.h"
#include "CaeXYCurve.h"
#include "CaeXYLayout.h"
#include <QFont>
#include <QObject>
#include <QPen>
#include <QPointer>
#include <QVariantMap>
#include <vector>
class QAction;
class QDialog;
class QListWidget;
class QMenu;
class QTableWidget;
class QWidget;

namespace gmp {
class CaeViewports;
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
struct Tracker {
  bool highlight = true, line = true, symbol = true;
  AxisStyle::Line pen{QColor("#ae1670"), 0, 2};
  int shape = 6, size = 11;
  QColor color = QColor("#ae1670");
};
struct Box {
  bool border = false, fill = false;
  QColor outline = QColor("#52647c"), background = Qt::white;
};
struct GridLine {
  bool shown = true;
  AxisStyle::Line line{QColor("#dfe6ef"), 0, 1};
};
struct ChartStyle {
  Curves appearance;
  AxisStyle style[2];
  GridLayout grid;
  GridLine major[2], minor[2]{{false, {QColor("#dfe6ef"), 2, 1}},
                              {false, {QColor("#dfe6ef"), 2, 1}}};
  Box gridBox, chartBox;
  struct Legend {
    bool visible = true, inset = false, numbers = false, showTitle = false;
    Position position{2, false, 1, 1};
    Box box;
    NumberLabel format;
    QString title;
    QColor titleColor = QColor("#21354b"), textColor = QColor("#21354b");
    QFont titleFont, textFont;
    Legend() { titleFont.setBold(true); }
  } legend;
};

} // namespace xy
class MainWindow;
// Session data lives outside the project, results archives and MCP model.
class CaeXYWorkspace final : public QObject {
  Q_OBJECT
  history::NumericForm numeric;
  struct Transform {
    QString name;
    tensor::Target target;
    bool includeDeformation = true;
    bool angular = false;
    SessionFrame::Rigid rigid = SessionFrame::Rigid::Off;
    bool nodal = false;
  };
  QMap<QString, Transform> displayFrames;
  QMap<QString, QMap<QString, SessionFrame>> sessionFrames;
  QPointer<QDialog> resultDialog;
  QMap<QString, history::ComplexSamples> liveComplex;
  QString applyNumericForm(history::NumericForm form);
  MainWindow *host;
  QWidget *modelView, *chart;
  QMenu *plotMenu;
  QPointer<QDialog> manager;
  QListWidget *list = nullptr;
  QMap<QString, xy::Series> curves;
  friend class CaeViewports;
  xy::Plots plots;
  QMap<int, xy::ChartStyle> styles;
  QPointer<QDialog> optionsEditor, operationDialog;
  void operate();
  void updateOperands();
  void saveXY(QDialog *, const QMap<QString, xy::Series> &, const QStringList &,
              bool history);
  void preview(const QMap<QString, xy::Series> &, const QStringList &,
               const QMap<QString, history::ComplexSamples> &live = {});
  QAction *axisAction, *chartAction, *legendAction, *curveAction;
  QStringList palette{"#135cb2", "#c53a20", "#007b65",
                      "#793bb1", "#a8630a", "#0d869b"};
  QStringList treeCurves;
  void editChart(bool legend);
  struct Display {
    QWidget *model, *plot;
  };
  QMap<int, Display> peers;
  bool exchanging = false;
  int slot = 0;
  QWidget *attachPeer(QWidget *model);
  QString timelineUnit(int id) const;
  const std::vector<double> &timeline(int id) const;
  void track(int id, std::optional<double> time, const xy::Tracker &style);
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
  void resultOptions(CaeViewports *panes, const QVariantMap &database,
                     const QMap<QString, SessionFrame> &available);
  history::NumericForm numericForm() const { return numeric; }
  Q_SIGNAL void numericFormChanged();
  void fromTable(QTableWidget *grid);
  void manage(QString focus = {});
  void plot(QStringList names);
  void editAxis(int index);
  void editCurve(QString focus = {});
  void editAutoColors();
  QStringList plotted() const { return plots.byView.value(slot); }
  bool plotting() const { return !plotted().empty(); }
  const auto &data() const { return curves; }
};
} // namespace gmp
