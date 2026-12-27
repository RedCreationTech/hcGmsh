#pragma once
#include "CaeXYData.h"
#include <QObject>
#include <QPointer>
class QDialog;
class QListWidget;
class QMenu;
class QTableWidget;
class QWidget;

namespace gmp {
class MainWindow;
// Session data lives outside the project, results archives and MCP model.
class CaeXYWorkspace final : public QObject {
  MainWindow *host;
  QWidget *modelView, *chart;
  QMenu *plotMenu;
  QPointer<QDialog> manager;
  QListWidget *list = nullptr;
  QMap<QString, xy::Series> curves;
  QStringList plotted;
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
  const auto &data() const { return curves; }
};
} // namespace gmp
