#pragma once
#include <QJsonArray>
#include <QSet>
#include <QString>
#include <vector>
#include <vtkSmartPointer.h>
#include <vtkWeakPointer.h>
class vtkScalarBarActor;
class vtkBillboardTextActor3D;
class vtkCellData;

class vtkMultiBlockDataSet;
class vtkDataSetMapper;
class vtkRenderer;
class vtkObject;
namespace gmp {
// One reader per viewport. Never mutate the shared database or VTK's cached
// Exodus arrays when a user changes the active through-thickness locations.
class CaeSectionState {
public:
  enum Mode { Bottom, Top, Both, Envelope };
  enum PlyLocation { Lowest, Middle, Highest, Extremes };
  QSet<QString> plies() const;
  enum Criterion { AbsMax, Maximum, Minimum };
  enum Position { Integration, Centroid, ElementNode };
  static constexpr auto criticalName = "__gmp_section_critical";
  bool selectPrimary(QByteArray name, int component);
  bool available(const QByteArray &, int position) const;
  bool materialPoint(vtkCellData *, long long row, int layer) const;
  void decorate(vtkScalarBarActor *);
  bool showPlies = false, colorPlies = false;
  struct Selection {
    Mode mode = Bottom;
    Criterion criterion = AbsMax;
    Position position = Integration;
    QSet<int> lower, upper;
    QString ply;
    PlyLocation location = Middle;
    Mode displayMode() const {
      if (ply.isEmpty())
        return mode;
      return location == Extremes ? Both : location == Highest ? Top : Bottom;
    }
    bool active(int id) const {
      return !id || (mode == Top ? upper : lower).contains(id);
    }
  };
  Selection selected;
  bool linkFrom(const CaeSectionState &);
  bool active(int id) const {
    return selected.ply.isEmpty() ? selected.active(id)
                                  : !id || materialLayers.contains(id);
  }
  QJsonArray categories;
  void init(const QJsonObject &, QString, vtkRenderer *, vtkDataSetMapper *);
  ~CaeSectionState();
  bool populate(vtkMultiBlockDataSet *, int);
  QString configure(const QByteArray &, int, double *);
  bool missing = false;

private:
  QSet<int> materialLayers;
  Selection resolvePly(const QJsonObject &) const;
  QString path;
  QJsonArray frames;
  vtkWeakPointer<vtkRenderer> scene;
  vtkWeakPointer<vtkDataSetMapper> mapper;
  unsigned long observer = 0;
  QSet<QByteArray> fields;
  QByteArray dual, primary;
  int primaryComponent = -1;
  bool envelopeActive = false;
  std::vector<vtkSmartPointer<vtkBillboardTextActor3D>> labels;
  void clearLabels();
  bool evaluate(vtkMultiBlockDataSet *, const QJsonObject &, int, int, int);
  QString ply(int id) const;
  void faceColors(vtkObject *, unsigned long, void *);
};
} // namespace gmp
