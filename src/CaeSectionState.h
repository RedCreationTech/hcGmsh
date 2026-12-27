#pragma once
#include <QJsonArray>
#include <QSet>
#include <QString>
#include <vtkWeakPointer.h>

class vtkMultiBlockDataSet;
class vtkDataSetMapper;
class vtkRenderer;
class vtkObject;
namespace gmp {
// One reader per viewport. Never mutate the shared database or VTK's cached
// Exodus arrays when a user changes the active through-thickness locations.
class CaeSectionState {
public:
  enum Mode { Bottom, Top, Both };
  struct Selection {
    Mode mode = Bottom;
    QSet<int> lower, upper;
    bool active(int id) const {
      return !id || (mode == Top ? upper : lower).contains(id);
    }
  };
  Selection selected;
  QJsonArray categories;
  void init(const QJsonObject &, QString, vtkRenderer *, vtkDataSetMapper *);
  ~CaeSectionState();
  bool populate(vtkMultiBlockDataSet *, int);
  QString configure(const QByteArray &, int, double *);
  bool missing = false;

private:
  QString path;
  QJsonArray frames;
  vtkWeakPointer<vtkRenderer> scene;
  vtkWeakPointer<vtkDataSetMapper> mapper;
  unsigned long observer = 0;
  QSet<QByteArray> fields;
  QByteArray dual;
  void faceColors(vtkObject *, unsigned long, void *);
};
} // namespace gmp
