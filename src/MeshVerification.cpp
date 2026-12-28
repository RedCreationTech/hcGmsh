#include "StageCommandIcon.h"
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "HexJacobian.h"
#include "MeshFeaturePicker.h"
#include "MeshGeometricDeviation.h"
#include "ViewportInternal.h"
#include "gmp/GmshPanel.h"
#include "gmp/MainWindow.h"
#include "gmp/MoosePanel.h"
#include "gmp/PropertyEditor.h"
#include "gmp/StageLeftToolbar.h"
#include "gmp/VtkViewer.h"
#include <QVTKOpenGLNativeWidget.h>
#include <QtWidgets>
#include <array>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <numeric>
#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkCellPicker.h>
#include <vtkDataSetMapper.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkMeshQuality.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkStaticCellLocator.h>
#include <vtkTetra.h>
#include <vtkTriangle.h>

namespace gmp {
namespace {
using Grid = vtkSmartPointer<vtkUnstructuredGrid>;
constexpr double missing = std::numeric_limits<double>::quiet_NaN();
enum Metric {
  Tri,
  Tet,
  SmallTri,
  LargeTri,
  SmallQuad,
  LargeQuad,
  Aspect,
  Deviation,
  Shortest,
  Longest,
  Skew,
  Orthogonal,
  Warpage,
  Condition,
  Count
};
struct Limit {
  const char *name;
  const char *label;
  double value;
  bool low;
  bool enabled;
};
// Abaqus/CAE 2025 "Verifying your mesh", table 1. Edge sizes have no
// universal unit. Keep them off until the user supplies a limit.
constexpr Limit limits[] = {
    {"Tri", "三角形形状因子", .01, true, true},
    {"Tet", "四面体形状因子", .0001, true, true},
    {"SmallTri", "三角面最小内角 (°)", 5, true, true},
    {"LargeTri", "三角面最大内角 (°)", 170, false, true},
    {"SmallQuad", "四边面最小内角 (°)", 10, true, true},
    {"LargeQuad", "四边面最大内角 (°)", 160, false, true},
    {"Aspect", "长宽比", 10, false, true},
    {"Deviation", "几何偏差因子", .2, false, false},
    {"Shortest", "最短边", 0, true, false},
    {"Longest", "最长边", 1, false, false},
    {"Skew", "等角偏斜度", .9, false, false},
    {"Orthogonal", "中心正交性", .1, true, false},
    {"Warpage", "四边面翘曲角 (°)", 15, false, false},
    {"Condition", "最小有符号逆条件数", .1, true, false}};
static_assert(std::size(limits) == Count);
QString num(double n) {
  return std::isfinite(n) ? QString::number(n, 'g', 6) : "—";
}
struct Element {
  int tag = 0, region = 0, type = 0, physical = 0;
  double jac = missing, volume = missing, sicn = missing;
  std::array<double, Count> values;
  QString shape;
  bool bad = false;
};
void faceAngles(vtkCell *face, Element &e) {
  int n = face->GetNumberOfPoints();
  if (n == 4) {
    // Worst angle between triangle normals over both diagonals.
    double normals[4][3];
    for (int i = 0; i < 4; i++) {
      double a[3], b[3], c[3];
      face->GetPoints()->GetPoint(i, a);
      face->GetPoints()->GetPoint((i + 1) % 4, b);
      face->GetPoints()->GetPoint((i + 2) % 4, c);
      vtkTriangle::ComputeNormal(a, b, c, normals[i]);
    }
    for (int i = 0; i < 2; i++)
      e.values[Warpage] =
          std::fmax(e.values[Warpage],
                    vtkMath::DegreesFromRadians(vtkMath::AngleBetweenVectors(
                        normals[i], normals[i + 2])));
  }
  int small = n == 3 ? SmallTri : SmallQuad;
  int large = small + 1;
  for (int i = 0; i < n; i++) {
    double a[3], b[3], p[3];
    auto pts = face->GetPoints();
    pts->GetPoint(i, p);
    pts->GetPoint((i + n - 1) % n, a);
    pts->GetPoint((i + 1) % n, b);
    vtkMath::Subtract(a, p, a);
    vtkMath::Subtract(b, p, b);
    auto angle =
        vtkMath::DegreesFromRadians(vtkMath::AngleBetweenVectors(a, b));
    e.values[small] = std::fmin(e.values[small], angle);
    e.values[large] = std::fmax(e.values[large], angle);
  }
}
// Only translations of the same positively oriented, axis-aligned HEX8
// have the same key. A single displaced node must force a full evaluation.
// Read the original double coordinates, not a filtered viewport surface.
bool brickDimensions(vtkUnstructuredGrid *grid, vtkIdType cell,
                     std::array<double, 3> &lengths) {
  if (cell < 0 || grid->GetCellType(cell) != VTK_HEXAHEDRON)
    return false;
  const vtkIdType *ids = nullptr;
  vtkIdType count = 0;
  grid->GetCellPoints(cell, count, ids);
  if (count != 8)
    return false;
  double lower[3], upper[3];
  grid->GetPoint(ids[0], lower);
  grid->GetPoint(ids[6], upper);
  for (int axis = 0; axis < 3; ++axis) {
    lengths[axis] = upper[axis] - lower[axis];
    if (!(lengths[axis] > 0 && std::isfinite(lengths[axis])))
      return false;
    if (lower[axis] + lengths[axis] != upper[axis] ||
        upper[axis] - lengths[axis] != lower[axis])
      return false;
  }
  constexpr int corners[] = {0, 1, 3, 2, 4, 5, 7, 6};
  for (int i = 1; i < 8; ++i) {
    double point[3];
    grid->GetPoint(ids[i], point);
    for (int axis = 0; axis < 3; ++axis)
      if (point[axis] !=
          ((corners[i] & (1 << axis)) ? upper[axis] : lower[axis]))
        return false;
  }
  return true;
}
void metrics(vtkCell *cell, Element &e) {
  e.values.fill(missing);
  e.values[Condition] = e.sicn;
  double minLength = std::numeric_limits<double>::infinity(), maxLength = 0;
  for (int i = 0; i < cell->GetNumberOfEdges(); ++i) {
    auto edge = cell->GetEdge(i);
    double a[3], b[3];
    edge->GetPoints()->GetPoint(0, a);
    edge->GetPoints()->GetPoint(1, b);
    double len = std::sqrt(vtkMath::Distance2BetweenPoints(a, b));
    minLength = std::min(minLength, len);
    maxLength = std::max(maxLength, len);
  }
  e.values[Shortest] = minLength;
  e.values[Longest] = maxLength;
  if (minLength > 0)
    e.values[Aspect] = maxLength / minLength;
  if (cell->GetCellDimension() == 2)
    faceAngles(cell, e);
  else
    for (int i = 0; i < cell->GetNumberOfFaces(); i++)
      faceAngles(cell->GetFace(i), e);
  double pts[4][3], center[3];
  for (int i = 0; i < qMin<int>(4, cell->GetNumberOfPoints()); i++)
    cell->GetPoints()->GetPoint(i, pts[i]);
  switch (cell->GetCellType()) {
  case VTK_TETRA: {
    e.shape = QStringLiteral("Tet");
    double r2 = vtkTetra::Circumsphere(pts[0], pts[1], pts[2], pts[3], center);
    double vol = vtkMeshQuality::TetVolume(cell);
    e.values[Tet] =
        r2 > 0 ? std::abs(vol) * 9 * std::sqrt(3.) / (8 * std::pow(r2, 1.5))
               : 0;
    e.values[Skew] = vtkMeshQuality::TetEquiangleSkew(cell);
    break;
  }
  case VTK_TRIANGLE: {
    e.shape = QStringLiteral("Tri");
    auto area = vtkTriangle::TriangleArea(pts[0], pts[1], pts[2]);
    double product = 1;
    for (int i = 0; i < 3; i++)
      product *= vtkMath::Distance2BetweenPoints(pts[i], pts[(i + 1) % 3]);
    e.values[Tri] =
        product > 0 ? 64 * area * area * area / (3 * std::sqrt(3.) * product)
                    : 0;
    e.values[Skew] = vtkMeshQuality::TriangleEquiangleSkew(cell);
    break;
  }
  case VTK_QUAD:
    e.shape = QStringLiteral("Quad");
    e.values[Orthogonal] = 1 - vtkMeshQuality::QuadSkew(cell);
    e.values[Skew] = vtkMeshQuality::QuadEquiangleSkew(cell);
    break;
  case VTK_HEXAHEDRON:
    e.shape = QStringLiteral("Hex");
    e.values[Orthogonal] = 1 - vtkMeshQuality::HexSkew(cell);
    e.values[Skew] = vtkMeshQuality::HexEquiangleSkew(cell);
    break;
  case VTK_WEDGE:
    e.shape = QStringLiteral("Wedge");
    e.values[Skew] = vtkMeshQuality::WedgeEquiangleSkew(cell);
    break;
  case VTK_PYRAMID:
    e.shape = QStringLiteral("Pyramid");
    e.values[Skew] = vtkMeshQuality::PyramidEquiangleSkew(cell);
    break;
  }
}
struct Audit {
  QString file, hash, failure;
  int dim = 0, errors = 0, elongated = 0;
  QStringList firstBad;
  QList<Element> elements;
  Grid grid;
  QVariantList issues() const {
    QVariantList result;
    if (elongated && failure.isEmpty()) {
      result << QVariantMap{
          {"severity", "warning"},
          {"root", "Mesh"},
          {"stage", "mesh"},
          {"field", "Aspect ratio"},
          {"object", QFileInfo(file).fileName()},
          {"code", "MESH_ASPECT_WARNING"},
          {"verify_mesh", file},
          {"message", QString("网格验证 · %1 个单元长宽比超过 10，请复核")
                          .arg(elongated)}};
    }
    if (!errors && failure.isEmpty())
      return result;
    const auto message = failure.isEmpty()
                             ? QString("网格验证 · %1 个反转或退化单元 · 编号 "
                                       "%2 · 最小雅可比行列式或体积非正")
                                   .arg(errors)
                                   .arg(firstBad.join(", "))
                             : failure;
    result.prepend(
        QVariantMap{{"severity", "error"},
                    {"root", "Mesh"},
                    {"stage", "mesh"},
                    {"field", "Jacobian"},
                    {"object", QFileInfo(file).fileName()},
                    {"code", failure.isEmpty() ? "MESH_NONPOSITIVE_JACOBIAN"
                                               : "MESH_VERIFICATION_FAILED"},
                    {"message", message},
                    {"verify_mesh", file},
                    {"remedy", "网格 → 验证，定位异常单元并修复后重新检查"}});
    return result;
  }
};
QString fingerprint(QString path) {
  if (path.isEmpty())
    return {};
  QFile f(path);
  QCryptographicHash h(QCryptographicHash::Sha256);
  return f.open(QIODevice::ReadOnly) && h.addData(&f)
             ? QString::fromLatin1(h.result().toHex())
             : QString();
}
void require(bool valid, QString msg) {
  if (!valid)
    throw std::runtime_error(msg.toStdString());
}
int edgeOrder(int type) {
  if (type >= 2 && type <= 7)
    return 1;
  return quadraticCell(type) == VTK_EMPTY_CELL ? 0 : 2;
}

// Always evaluate the submitted file. The viewport's filtered/linearized
// cells cannot determine the validity of the full, possibly curved mesh.
Audit inspect(const QString &file, bool detailed, const QString &digest) {
  Audit result;
  result.file = file;
  result.hash = digest;
  try {
    require(!result.hash.isEmpty(), "无法读取待验证网格");
    ScopedGmshFileModel model(file);
    std::vector<int> types;
    std::vector<std::vector<size_t>> tags, nodes;
    for (int d : {3, 2, 1}) {
      gmsh::model::mesh::getElements(types, tags, nodes, d);
      if (!types.empty()) {
        result.dim = d;
        break;
      }
    }
    require(result.dim != 0, "网格没有可检查的单元");
    if (result.dim == 1) {
      require(!detailed, "一维单元不支持形状和体积检查");
      return result;
    }
    // The connectivity retrieved with getElements is not used by the quality
    // APIs. Release it before the display grid and per-cell metrics coexist.
    nodes.clear();
    Grid source;
    QHash<int, vtkIdType> byTag;
    if (detailed) {
      source = BuildGridFromCurrentGmshModel(true);
      require(source && source->GetNumberOfCells() > 0, "无法构建网格显示");
      byTag.reserve(source->GetNumberOfCells());
      qsizetype count = 0;
      for (const auto &group : tags)
        count += group.size();
      result.elements.reserve(count);
      auto ids = source->GetCellData()->GetArray("elem_tag");
      for (vtkIdType i = 0; i < source->GetNumberOfCells(); i++)
        byTag.insert(int(ids->GetTuple1(i)), i);
      result.grid = Grid::New();
      result.grid->Allocate(count);
      result.grid->SetPoints(source->GetPoints());
      if (auto tags = source->GetPointData()->GetArray("node_tag"))
        result.grid->GetPointData()->AddArray(tags);
    }
    vtkNew<vtkGenericCell> linear;
    for (size_t k = 0; k < types.size(); k++) {
      auto &ids = tags[k];
      if (ids.empty())
        continue;
      if (detailed && edgeOrder(types[k]) == 2) {
        int dim, degree, count, corners;
        std::string name;
        std::vector<double> coords;
        gmsh::model::mesh::getElementProperties(types[k], name, dim, degree,
                                                count, coords, corners);
        linear->SetCellType(VtkCellFromDimAndNodes(dim, corners));
        linear->GetPoints()->SetDataTypeToDouble();
        linear->GetPoints()->SetNumberOfPoints(corners);
      }
      const auto first = result.elements.size();
      std::vector<size_t> samples, sourceRows, sampleOf;
      if (detailed && types[k] == 5) {
        // Limit the dictionary for graded meshes. Other elements are sent to
        // Gmsh individually. Preflight never uses this display optimization.
        std::map<std::array<double, 3>, size_t> bricks;
        sampleOf.reserve(ids.size());
        for (size_t i = 0; i < ids.size(); ++i) {
          std::array<double, 3> dimensions;
          if (ids[i] <= size_t(INT_MAX) &&
              brickDimensions(source, byTag.value(int(ids[i]), -1),
                              dimensions)) {
            const auto existing = bricks.find(dimensions);
            if (existing != bricks.end()) {
              sampleOf.push_back(existing->second);
              continue;
            }
            if (bricks.size() < 1024)
              bricks.emplace(dimensions, samples.size());
          }
          sampleOf.push_back(samples.size());
          samples.push_back(ids[i]);
          sourceRows.push_back(i);
        }
        if (qEnvironmentVariableIsSet("GMP_SCREENSHOT_DIR"))
          qInfo() << "HEX8 quality evaluations" << samples.size() << "of"
                  << ids.size();
      }
      const auto &qualityIds = sampleOf.empty() ? ids : samples;
      auto quality = [&](const char *key) {
        std::vector<double> values;
        gmsh::model::mesh::getElementQualities(qualityIds, values, key);
        require(values.size() == qualityIds.size(),
                QString("无法计算 %1").arg(key));
        return values;
      };
      std::vector<double> jac;
      if (detailed && types[k] == 5) {
        auto read = [&](size_t tag, double (&points)[8][3]) {
          auto row = tag <= size_t(INT_MAX) ? byTag.value(int(tag), -1) : -1;
          if (row < 0 || source->GetCellType(row) != VTK_HEXAHEDRON)
            return false;
          const vtkIdType *indices = nullptr;
          vtkIdType n = 0;
          source->GetCellPoints(row, n, indices);
          if (n != 8)
            return false;
          for (int j = 0; j < 8; ++j)
            source->GetPoint(indices[j], points[j]);
          return true;
        };
        const auto count = mesh_ui::hexMinDetJac(qualityIds, read, jac);
        if (qEnvironmentVariableIsSet("GMP_SCREENSHOT_DIR"))
          qInfo() << "HEX8 minDetJac certified" << count << "adaptive"
                  << qualityIds.size() - count;
      } else
        jac = quality("minDetJac");
      auto vol = quality("volume");
      std::vector<double> sicn, minEdge, maxEdge;
      if (detailed)
        sicn = quality("minSICN");
      else {
        minEdge = quality("minEdge");
        maxEdge = quality("maxEdge");
      }
      for (size_t i = 0; i < ids.size(); i++) {
        const auto q = sampleOf.empty() ? i : sampleOf[i];
        if (!std::isfinite(jac[q]) || !std::isfinite(vol[q]))
          throw std::runtime_error(
              QString("单元 %1 无法评估").arg(ids[i]).toStdString());
        Element e;
        e.type = types[k];
        e.jac = jac[q];
        e.volume = vol[q];
        e.bad = jac[q] <= 0 || vol[q] <= 0;
        if (e.bad) {
          ++result.errors;
          if (result.firstBad.size() < 8)
            result.firstBad << QString::number(ids[i]);
        }
        if (!detailed) {
          if (!e.bad && maxEdge[i] > limits[Aspect].value * minEdge[i])
            ++result.elongated;
          continue;
        }
        auto cellId =
            ids[i] <= size_t(INT_MAX) ? byTag.value(int(ids[i]), -1) : -1;
        if (cellId < 0)
          throw std::runtime_error("无法映射单元编号");
        e.tag = int(ids[i]);
        e.sicn = sicn[q];
        e.region = int(
            source->GetCellData()->GetArray("entity_tag")->GetTuple1(cellId));
        if (auto physical = source->GetCellData()->GetArray("phys_id"))
          e.physical = int(physical->GetTuple1(cellId));
        auto cell = source->GetCell(cellId);
        // Shape metrics remain corner-based. Use the complete cell for
        // display, picking and deviation, and Gmsh for the full Jacobian.
        if (!sampleOf.empty() && sourceRows[q] != i) {
          const auto &other = result.elements.at(first + sourceRows[q]);
          e.shape = other.shape;
          e.values = other.values;
        } else if (!cell->IsLinear()) {
          for (int j = 0; j < linear->GetNumberOfPoints(); ++j) {
            linear->GetPointIds()->SetId(j, cell->GetPointId(j));
            linear->GetPoints()->SetPoint(j, cell->GetPoints()->GetPoint(j));
          }
          metrics(linear, e);
        } else
          metrics(cell, e);
        if (!e.bad && e.values[Aspect] > limits[Aspect].value)
          ++result.elongated;
        result.grid->InsertNextCell(cell->GetCellType(), cell->GetPointIds());
        result.elements << e;
      }
    }
  } catch (const std::exception &e) {
    result.failure = "网格验证失败 · " + QString::fromUtf8(e.what());
  } catch (...) {
    result.failure = "网格验证失败 · 请检查 MSH 文件和单元类型";
  }
  return result;
}
} // namespace

class MeshVerification final : public QObject {
  MainWindow *w;
  VtkViewer *v;
  QWidget *bar;
  QLabel *hint, *summary;
  QComboBox *scope, *method;
  QDoubleSpinBox *angle;
  std::unique_ptr<MeshSurfaceSelection> surfaceSelection;
  vtkNew<vtkActor> surfaceWire;
  MeshFeaturePicker edgePicker;
  QToolButton *closest;
  QWidget *choices;
  QPushButton *done;
  Qt::KeyboardModifiers pickKeys{};
  bool pickingEdges() const {
    return scope->currentIndex() == 5 && method->currentIndex() == 1 &&
           surfaceSelection;
  }
  void stopCycle() {
    edgePicker.reset();
    choices->hide();
    done->show();
  }
  void cancelCycle() {
    stopCycle();
    tell("已放弃候选，保留原选区");
  }
  void previewEdge(int delta, bool hover = false) {
    edgePicker.preview(
        v->vtk_widget_, "verifyEdgeHint",
        [this](vtkIdType cell, vtkIdType) {
          return QString("单元 %1").arg(data.elements[int(cell)].tag);
        },
        delta, hover);
  }
  void acceptEdge() {
    if (!pickingEdges())
      return;
    if (edgePicker.cycling() && !edgePicker.valid()) {
      stopCycle();
      tell("视角已变化，请重新选择特征边");
      return;
    }
    auto hits =
        edgePicker.resolve(*surfaceSelection, data.grid, angle->value(), true);
    stopCycle();
    if (hits.cells.isEmpty())
      return;
    QSet<int> adjacent;
    for (auto id : hits.cells)
      adjacent.insert(int(id));
    applySelection(-1, pickKeys, adjacent);
  }
  QToolButton *verify, *recall;
  QDialog *dialog;
  QTableWidget *table;
  // Snapshot the reasons at Highlight time. Only the visible page needs
  // localized strings, even when the check fails for the entire mesh.
  static_assert(Count < 32);
  struct ResultRow {
    int index;
    quint32 failed;
    bool error;
  };
  QString displayedSet;
  QList<ResultRow> rows;
  QSpinBox *page;
  static constexpr int perPage = 200;
  QCheckBox *transfer;
  QMap<QString, QVariantMap> tourSets;
  Audit original;
  QVariantMap pendingSets;
  QPushButton *refine;
  int located = -1;
  bool armed = false, remeshing = false;
  vtkNew<vtkCamera> beforeRepair;
  void resetRepair() {
    located = -1;
    armed = false;
    refine->setEnabled(false);
    refine->setText("局部重划…");
  }
  QCheckBox *errors, *warnings, *create;
  QLineEdit *setName;
  QComboBox *saved;
  struct Rule {
    QCheckBox *on;
    QDoubleSpinBox *value;
  };
  std::array<Rule, Count> rules;
  QSettings settings{"gmp-ise", "MeshVerification"};
  Audit data, cached;
  // Keep one recently closed grid for repeat inspection in this viewport.
  // A preflight always reads the submitted file independently.
  Audit recent;
  QTimer expiry;
  void dropRecent() {
    expiry.stop();
    recent = {};
  }
  void retainAudit() {
    dropRecent();
    constexpr quint64 budget = 384ull * 1024 * 1024;
    if (!data.grid || data.file != v->current_file() || deviationReady ||
        !pendingSets.isEmpty())
      return;
    const auto bytes = quint64(data.elements.capacity()) * sizeof(Element) +
                       quint64(data.grid->GetActualMemorySize()) * 1024;
    if (bytes > budget)
      return;
    recent = std::move(data);
    expiry.start();
  }
  // New meshes may precede the first project save. ProjectStore collects
  // these BREP files into the corresponding model workspace at save time.
  QTemporaryDir geometryFiles;
  bool deviationReady = false;
  QTreeWidgetItem *meshItem(const QString &file, const QString &hash) const {
    if (hash.isEmpty())
      return nullptr;
    const auto root = w->find_root_item("Mesh");
    const auto path = QFileInfo(file).canonicalFilePath();
    if (!root || path.isEmpty())
      return nullptr;
    for (int i = 0; i < root->childCount(); ++i) {
      auto item = root->child(i);
      const auto params = item->data(0, PropertyEditor::kParamsRole).toMap();
      if (params.value("sha256").toString() == hash &&
          QFileInfo(params.value("path").toString()).canonicalFilePath() ==
              path)
        return item;
    }
    return nullptr;
  }
  bool bindGeometry(const QString &file, const QString &hash,
                    const QByteArray &xao) {
    auto item = meshItem(file, hash);
    if (!item || !geometryFiles.isValid())
      return false;
    // Persist only the worker's inline OCC shape, never XML or file links.
    QXmlStreamReader xml(xao);
    QByteArray brep;
    while (!xml.atEnd()) {
      xml.readNext();
      if (xml.isStartElement() && xml.name() == u"shape" &&
          xml.attributes().value("format") == u"BREP") {
        brep = xml.readElementText().trimmed().toUtf8() + "\n";
        break;
      }
    }
    if (xml.hasError() || !brep.startsWith("CASCADE Topology "))
      return false;
    const auto digest = QString::fromLatin1(
        QCryptographicHash::hash(brep, QCryptographicHash::Sha256).toHex());
    QSaveFile target(geometryFiles.filePath("parent-" + digest + ".brep"));
    if (!target.open(QIODevice::WriteOnly) ||
        target.write(brep) != brep.size() || !target.commit())
      return false;
    auto params = item->data(0, PropertyEditor::kParamsRole).toMap();
    params["parent_brep"] = target.fileName();
    params["parent_brep_sha256"] = digest;
    return w->commit_object_edit(item, item->text(0), params);
  }
  QByteArray parentGeometry() const {
    auto item = meshItem(data.file, data.hash);
    if (!item)
      return {};
    const auto params = item->data(0, PropertyEditor::kParamsRole).toMap();
    const QString sha = params.value("parent_brep_sha256").toString();
    const QFileInfo info(params.value("parent_brep").toString());
    if (sha.size() != 64 || info.suffix() != "brep" || !info.isFile() ||
        info.isSymLink())
      return {};
    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly))
      return {};
    const auto shape = file.readAll();
    if (!shape.startsWith("CASCADE Topology ") ||
        QCryptographicHash::hash(shape, QCryptographicHash::Sha256).toHex() !=
            sha.toLatin1())
      return {};
    return shape;
  }
  bool hasGeometry() const {
    if (data.elements.empty() || parentGeometry().isEmpty())
      return false;
    return std::all_of(data.elements.cbegin(), data.elements.cend(),
                       [](const Element &e) { return edgeOrder(e.type) != 0; });
  }
  void clearStatistics() {
    for (const auto *key : {"deviationCount", "deviationMean", "deviationWorst",
                            "worstAspect", "smallQuad", "largeQuad", "tested",
                            "highlighted", "errors", "warnings",
                            "highlightedErrors", "highlightedWarnings"})
      summary->setProperty(key, QVariant());
  }
  bool measureDeviation() {
    if (!rules[Deviation].on->isChecked() || !rules[Deviation].on->isEnabled())
      return true;
    const auto nativeCad = parentGeometry();
    auto clearResults = [this] {
      resetRepair();
      paint();
      rows.clear();
      resetPages();
      clearStatistics();
    };
    if (nativeCad.isEmpty()) {
      clearResults();
      summary->setText("原几何缺失或已改变，请还原文件，或取消几何偏差因子。");
      return false;
    }
    if (deviationReady)
      return true;
    std::vector<int> regions;
    regions.reserve(data.elements.size());
    for (const auto &e : std::as_const(data.elements))
      regions.push_back(e.region);
    try {
      const auto values =
          mesh_ui::deviation::factors(data.grid, nativeCad, regions);
      for (qsizetype i = 0; i < data.elements.size(); ++i)
        data.elements[i].values[Deviation] = values.at(i);
      deviationReady = true;
      return true;
    } catch (const std::exception &ex) {
      log("几何偏差检查失败 · " + QString::fromUtf8(ex.what()));
    } catch (...) {
      log("几何偏差检查失败 · 无法读取几何或投影单元边");
    }
    clearResults();
    summary->setText(
        "无法可靠匹配原几何。请取消几何偏差因子后再检查其他指标。");
    return false;
  }
  bool active = false, oldActor = false, oldLegend = false;
  // Sorted, unique VTK rows. Whole-part selection stays contiguous and
  // checks over a small subset never need to scan the rest of the mesh.
  QList<int> selected;
  void selectAll() {
    selected.resize(data.elements.size());
    std::iota(selected.begin(), selected.end(), 0);
  }
  QStringList highlighted;
  vtkNew<vtkActor> base, red, yellow, focus;
  vtkNew<vtkCamera> savedCamera;
  QString input() const {
    auto path = w->moose_panel_->moose_settings()["mesh_path"].toString();
    if (!path.isEmpty())
      return path;
    auto r = w->find_root_item("Mesh");
    for (int i = r ? r->childCount() - 1 : -1; i >= 0; --i) {
      path = r->child(i)
                 ->data(0, PropertyEditor::kParamsRole)
                 .toMap()["path"]
                 .toString();
      if (QFileInfo::exists(path))
        return path;
    }
    return {};
  }
  bool msh(QString path) const {
    return QFileInfo(path).suffix().compare("msh", Qt::CaseInsensitive) == 0;
  }
  QVariantList preflight(QString path, bool scan) {
    if (!msh(path))
      return {};
    if (scan) {
      if (w->active_ui_context_.mesh_running) {
        cached = {};
        cached.file = path;
        cached.failure = "请等待网格生成结束后再检查";
        return {QVariantMap{{"code", "MESH_BUSY"},
                            {"root", "Mesh"},
                            {"severity", "error"},
                            {"message", "请等待网格生成结束后再检查"}}};
      }
      cached = inspect(path, false, fingerprint(path));
    }
    return cached.file == path ? cached.issues() : QVariantList{};
  }
  void tell(QString text) {
    hint->setText(text);
    w->statusBar()->showMessage(text, 5000);
  }
  void log(QString text) {
    w->console_->appendPlainText(text);
    w->console_->moveCursor(QTextCursor::End);
    w->console_->ensureCursorVisible();
  }
  void draw(vtkActor *actor, const QList<int> &rows, QColor color) {
    actor->SetVisibility(!rows.isEmpty());
    if (rows.empty()) {
      actor->SetMapper(nullptr);
      return;
    }
    Grid grid = data.grid;
    if (rows.size() != data.elements.size()) {
      grid = Grid::New();
      grid->Allocate(rows.size());
      grid->SetPoints(data.grid->GetPoints());
      for (int i : rows) {
        auto cell = data.grid->GetCell(i);
        grid->InsertNextCell(cell->GetCellType(), cell->GetPointIds());
      }
    }
    vtkNew<vtkDataSetMapper> mapper;
    if (pickingEdges())
      surfaceSelection->mapSkin(grid, mapper);
    else
      mapper->SetInputData(grid);
    mapper->ScalarVisibilityOff();
    actor->SetMapper(mapper);
    actor->PickableOff();
    auto p = actor->GetProperty();
    p->SetColor(color.redF(), color.greenF(), color.blueF());
    p->SetAmbient(.58);
    p->SetEdgeVisibility(!surfaceSelection || scope->currentIndex() < 4);
    // At subpixel cell sizes the outlines cover the entire fill. Keep
    // the classification visible there, with darker edges when zoomed in.
    const auto outline = color.darker(135);
    p->SetEdgeColor(outline.redF(), outline.greenF(), outline.blueF());
    p->SetLineWidth(2);
  }
  void paint(const QList<int> &bad = {}, const QList<int> &warn = {}) {
    focus->VisibilityOff();
    v->setProperty("verifyLocated", -1);
    draw(red, bad, QColor("#f23932"));
    draw(yellow, warn, QColor("#ffcf21"));
    base->GetProperty()->SetOpacity(bad.empty() && warn.empty() ? 1. : .28);
    QStringList tags;
    tags.reserve(bad.size() + warn.size());
    for (const auto *indices : {&bad, &warn})
      for (int i : *indices)
        tags << QString::number(data.elements.at(i).tag);
    highlighted = tags;
    v->setProperty("verifyHighlighted", tags);
    v->render_window_->Render();
  }
  void locate(int i) {
    if (!active || i < 0 || i >= data.elements.size())
      return;
    resetRepair();
    located = i;
    refine->setEnabled(w->refine_mesh_ &&
                       w->refine_mesh_(data.file, {}, false));
    draw(focus, {i}, QColor("#16d5fc"));
    focus->GetProperty()->SetRepresentationToWireframe();
    focus->GetProperty()->SetLineWidth(5);
    double bounds[6];
    data.grid->GetCellBounds(i, bounds);
    v->renderer_->ResetCamera(bounds);
    v->renderer_->GetActiveCamera()->Zoom(.75);
    v->renderer_->ResetCameraClippingRange();
    v->setProperty("verifyLocated", data.elements[i].tag);
    details(i);
    v->render_window_->Render();
  }
  void details(int i) {
    const auto &e = data.elements.at(i);
    QStringList fields;
    for (int j = 0; j < Count; j++)
      if (std::isfinite(e.values[j]))
        fields << QString(limits[j].label) + " " + num(e.values[j]);
    log(QString("%1 · 区域 %2 · 单元 %3 · %4 (Gmsh %5) · %6\n最小雅可比行列式 "
                "%7 · %8 %9 · minSICN %10\n%11")
            .arg(QFileInfo(data.file).fileName())
            .arg(e.region)
            .arg(e.tag)
            .arg(e.shape)
            .arg(e.type)
            .arg(e.bad          ? "错误"
                 : distorted(e) ? "警告"
                                : "几何检查通过")
            .arg(num(e.jac), data.dim == 3 ? "有向体积" : "面积", num(e.volume),
                 num(e.sicn), fields.join(" · ")));
  }
  void clearSelection() {
    stopCycle();
    selected.clear();
    dialog->hide();
    bar->show();
    if (scope->currentIndex() >= 3)
      tell("选择" + scope->currentText() + " · 检查相连单元，中键完成");
    else
      tell(scope->currentIndex() == 2 ? "选择单元查看质量信息 · 中键结束"
           : scope->currentIndex() == 1
               ? "选择几何区域 · Shift 加选，Ctrl 移除，中键完成"
               : "选择要验证的部件 · 中键完成");
    paint();
  }
  void close() {
    if (!active)
      return;
    active = false;
    stopCycle();
    bar->hide();
    if (w->statusBar()->currentMessage() == hint->text())
      w->statusBar()->clearMessage();
    hint->clear();
    dialog->hide();
    selected = {};
    highlighted = {};
    for (vtkActor *actor : {base.GetPointer(), red.GetPointer(),
                            yellow.GetPointer(), focus.GetPointer()}) {
      v->renderer_->RemoveActor(actor);
      actor->SetMapper(nullptr);
    }
    if (v->current_file() == data.file) {
      if (v->actor_ && w->module_tabs_->currentIndex() == 9)
        v->actor_->SetVisibility(oldActor);
      if (w->module_tabs_->currentIndex() == 9) {
        if (v->scalar_bar_)
          v->scalar_bar_->SetVisibility(oldLegend);
        v->vtk_widget_->setFocus(Qt::OtherFocusReason);
      }
      v->renderer_->GetActiveCamera()->DeepCopy(savedCamera);
    }
    rows = {};
    transfer->setChecked(false);
    v->renderer_->RemoveActor(surfaceWire);
    surfaceWire->SetMapper(nullptr);
    surfaceSelection.reset();
    retainAudit();
    data = Audit{};
    v->setProperty("verifyHighlighted", QStringList());
    v->setProperty("verifyLocated", -1);
    v->render_window_->Render();
  }
  QVariantMap savedSets(const QString &file, const QString &hash) const {
    if (auto item = meshItem(file, hash)) {
      const auto params = item->data(0, PropertyEditor::kParamsRole).toMap();
      auto stored = params.value("verification_sets").toMap();
      // YAML reads numeric labels back as integers. Normalize once here.
      for (auto it = stored.begin(); it != stored.end(); ++it) {
        QStringList tags;
        for (const auto &value : it.value().toList())
          tags << value.toString();
        it.value() = tags;
      }
      return stored;
    }
    if (hash.isEmpty())
      return {};
    if (qEnvironmentVariableIsSet("GMP_SCREENSHOT_DIR"))
      return tourSets.value(hash);
    return settings.value("sets/" + hash).toMap();
  }
  QVariantMap sets() const { return savedSets(data.file, data.hash); }
  bool storeSets(const QVariantMap &list) {
    if (auto item = meshItem(data.file, data.hash)) {
      auto params = item->data(0, PropertyEditor::kParamsRole).toMap();
      params["verification_sets"] = list;
      if (!w->commit_object_edit(item, item->text(0), params)) {
        log("无法保存验证集，请检查当前模型。");
        return false;
      }
      w->set_project_dirty(true);
    } else if (qEnvironmentVariableIsSet("GMP_SCREENSHOT_DIR"))
      tourSets[data.hash] = list;
    else
      settings.setValue("sets/" + data.hash, list);
    saved->clear();
    saved->addItems(list.keys());
    recall->setVisible(!list.empty());
    saved->setVisible(!list.empty());
    transfer->setVisible(!list.empty());
    return true;
  }
  // IDs are not stable across remeshing. Classify new centroids in the old
  // mesh, retaining the CAD region and physical group as additional guards.
  void migrate(const Audit &old, const QVariantMap &prior) {
    if (!old.grid || prior.empty() || old.dim != data.dim ||
        old.hash == data.hash)
      return;
    vtkNew<vtkStaticCellLocator> locator;
    locator->SetDataSet(old.grid);
    locator->BuildLocator();
    QHash<int, QStringList> members;
    for (auto it = prior.begin(); it != prior.end(); ++it)
      for (auto tag : it.value().toStringList())
        members[tag.toInt()] << it.key();
    QMap<QString, QStringList> matched;
    int missed = 0;
    for (int i = 0; i < data.elements.size(); ++i) {
      auto cell = data.grid->GetCell(i);
      double p[3] = {};
      const int n = cell->GetNumberOfPoints();
      for (int k = 0; k < n; ++k) {
        const auto pt = cell->GetPoints()->GetPoint(k);
        for (int a = 0; a < 3; a++)
          p[a] += pt[a] / n;
      }
      auto j = locator->FindCell(p);
      auto &e = data.elements.at(i);
      if (j < 0 || old.elements.at(j).region != e.region ||
          old.elements.at(j).physical != e.physical) {
        ++missed;
        continue;
      }
      for (const auto &name : members.value(old.elements.at(j).tag))
        matched[name] << QString::number(e.tag);
    }
    auto list = sets();
    int added = 0;
    for (auto it = matched.cbegin(); it != matched.cend(); ++it) {
      if (list.contains(it.key()))
        continue;
      list.insert(it.key(), it.value());
      ++added;
    }
    if (!storeSets(list))
      return;
    log(QString("按新单元中心迁移 %1/%2 个集，%3 "
                "个单元无可靠归属。空集与同名集跳过，原集保留。")
            .arg(added)
            .arg(prior.size())
            .arg(missed));
  }
  void start(QString file = {}, QString reportCode = {},
             bool recallSet = false) {
    if (active) {
      close();
      if (file.isEmpty() && !recallSet)
        return;
    }
    if (w->active_ui_context_.mesh_running || w->active_sketch_doc_) {
      tell("请先完成当前操作");
      return;
    }
    if (file.isEmpty())
      file = msh(v->current_file()) ? v->current_file() : input();
    if (!msh(file)) {
      tell("请先载入 Gmsh 的 .msh 网格");
      return;
    }
    if (w->end_element_directions_)
      w->end_element_directions_();
    if (w->end_mesh_controls_)
      w->end_mesh_controls_();
    if (w->end_display_group_)
      w->end_display_group_();
    const auto digest = fingerprint(file);
    const bool reuse = expiry.isActive() && recent.grid && !digest.isEmpty() &&
                       recent.file == file && recent.hash == digest;
    Audit audit;
    if (reuse)
      audit = std::move(recent);
    dropRecent();
    v->setProperty("verifyReused", reuse);
    if (recallSet && savedSets(file, digest).isEmpty()) {
      recall->hide();
      tell("当前网格没有匹配的验证集，请重新验证");
      return;
    }
    if (!reuse) {
      audit = inspect(file, true, digest);
      if (audit.failure.isEmpty() && fingerprint(file) != digest)
        audit.failure = "验证期间网格已改变，请重新选择并验证";
    }
    if (!audit.failure.isEmpty()) {
      tell(audit.failure);
      log(audit.failure);
      return;
    }
    if (file == input()) {
      cached = audit;
      cached.grid = nullptr;
      cached.elements = {};
      w->refresh_workflow_status();
    }
    w->module_tabs_->setCurrentIndex(9);
    w->mesh_work_window_->hide();
    if (v->current_file() != file || !v->actor_)
      v->set_mesh_file(file);
    if (!v->renderer_ || !v->actor_) {
      tell("无法打开网格视口");
      return;
    }
    data = std::move(audit);
    deviationReady = false;
    active = true;
    oldActor = v->actor_->GetVisibility();
    oldLegend = v->scalar_bar_ && v->scalar_bar_->GetVisibility();
    savedCamera->DeepCopy(v->renderer_->GetActiveCamera());
    v->actor_->VisibilityOff();
    if (v->scalar_bar_)
      v->scalar_bar_->VisibilityOff();
    vtkNew<vtkDataSetMapper> mapper;
    mapper->SetInputData(data.grid);
    mapper->ScalarVisibilityOff();
    base->SetMapper(mapper);
    auto p = base->GetProperty();
    p->SetColor(.39, .71, .92);
    p->SetAmbient(.40);
    p->EdgeVisibilityOn();
    p->SetEdgeColor(.10, .22, .35);
    p->SetLineWidth(1.8);
    for (vtkActor *actor : {base.GetPointer(), red.GetPointer(),
                            yellow.GetPointer(), focus.GetPointer()})
      v->renderer_->AddActor(actor);
    v->renderer_->ResetCameraClippingRange();
    scope->setCurrentIndex(0);
    closest->setChecked(true);
    clearSelection();
    auto list = sets();
    saved->clear();
    saved->addItems(list.keys());
    recall->setVisible(!list.empty());
    if (!reportCode.isEmpty() || recallSet) {
      selectAll();
      open();
      if (recallSet) {
        showSet();
        return;
      }
      const bool aspect = reportCode == "MESH_ASPECT_WARNING";
      (aspect ? warnings : errors)->setChecked(true);
      highlight(false);
      for (int i = 0; i < data.elements.size(); i++)
        if (aspect ? !data.elements[i].bad &&
                         data.elements[i].values[Aspect] > limits[Aspect].value
                   : data.elements[i].bad) {
          locate(i);
          break;
        }
    }
  }
  void select(int index, Qt::KeyboardModifiers modifiers, const double *where) {
    if (index < 0 || index >= data.elements.size()) {
      tell("请选择网格上的单元");
      return;
    }
    if (scope->currentIndex() == 2) {
      paint();
      draw(focus, {index}, QColor("#ffab3d"));
      base->GetProperty()->SetOpacity(.3);
      v->render_window_->Render();
      details(index);
      tell(QString("单元 %1 · 请继续选择，或按中键结束")
               .arg(data.elements[index].tag));
      return;
    }
    QSet<int> adjacent;
    const int kind = scope->currentIndex();
    if (kind == 3 && data.elements[index].physical <= 0) {
      tell("未找到所属物理组");
      return;
    }
    if (kind == 4 && method->currentIndex() == 1) {
      auto hits =
          surfaceSelection->fromFace(data.grid, index, where, angle->value());
      if (hits.cells.empty()) {
        tell("请点选网格外表面");
        return;
      }
      for (auto cell : hits.cells)
        adjacent.insert(int(cell));
    } else if (kind >= 4) {
      // Work on top-dimensional cells even when the file has no explicit
      // surface elements. Collect all cells sharing the picked face/edge.
      auto cell = data.grid->GetCell(index);
      const bool edge = kind == 5;
      vtkNew<vtkIdList> nodes;
      double best = std::numeric_limits<double>::infinity();
      for (int i = 0;
           i < (edge ? cell->GetNumberOfEdges() : cell->GetNumberOfFaces());
           ++i) {
        auto part = edge ? cell->GetEdge(i) : cell->GetFace(i);
        int sub = 0;
        double point[3], param[3], d = 0, weights[32];
        if (part->GetNumberOfPoints() > 32)
          continue;
        if (part->EvaluatePosition(where, point, sub, param, d, weights) >= 0 &&
            d < best) {
          nodes->DeepCopy(part->GetPointIds());
          best = d;
        }
      }
      adjacent << index;
      if (nodes->GetNumberOfIds()) {
        vtkNew<vtkIdList> linked;
        data.grid->GetCellNeighbors(index, nodes, linked);
        for (int n = 0; n < linked->GetNumberOfIds(); ++n)
          adjacent << int(linked->GetId(n));
      }
    }
    applySelection(index, modifiers, adjacent);
  }
  void applySelection(int index, Qt::KeyboardModifiers modifiers,
                      const QSet<int> &adjacent) {
    const int kind = scope->currentIndex();
    if (kind == 0) {
      if (modifiers & Qt::ControlModifier)
        selected.clear();
      else
        selectAll();
    } else {
      QList<int> incoming;
      if (kind >= 4) {
        incoming = adjacent.values();
        std::sort(incoming.begin(), incoming.end());
      } else {
        const auto &picked = data.elements.at(index);
        for (int i = 0; i < data.elements.size(); ++i) {
          const auto &e = data.elements.at(i);
          if (kind == 3 ? e.physical == picked.physical
                        : e.region == picked.region)
            incoming.append(i);
        }
      }
      if (modifiers & (Qt::ShiftModifier | Qt::ControlModifier)) {
        QList<int> combined;
        auto out = std::back_inserter(combined);
        if (modifiers & Qt::ControlModifier)
          std::set_difference(selected.cbegin(), selected.cend(),
                              incoming.cbegin(), incoming.cend(), out);
        else
          std::set_union(selected.cbegin(), selected.cend(), incoming.cbegin(),
                         incoming.cend(), out);
        selected = std::move(combined);
      } else
        selected = std::move(incoming);
    }
    paint({}, selected);
    tell(QString("已选择 %1 个单元 · 按中键或点完成").arg(selected.size()));
  }
  void complete() {
    if (scope->currentIndex() == 2) {
      close();
      return;
    }
    if (selected.empty()) {
      tell("请先选择待检查的区域");
      return;
    }
    open();
  }
  bool eventFilter(QObject *obj, QEvent *event) override {
    if (!active || obj != v->vtk_widget_)
      return false;
    if (event->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
      if (edgePicker.cycling())
        cancelCycle();
      else
        close();
      return true;
    }
    if (dialog->isVisible())
      return false;
    if (event->type() == QEvent::Leave && !edgePicker.cycling())
      edgePicker.reset();
    if (event->type() == QEvent::MouseMove && pickingEdges() &&
        !closest->isChecked() && !edgePicker.cycling()) {
      auto move = static_cast<QMouseEvent *>(event);
      if (move->buttons() == Qt::NoButton) {
        edgePicker.scan(*surfaceSelection, data.grid, v->vtk_widget_,
                        v->renderer_, move->position(), angle->value());
        previewEdge(0, true);
      } else
        edgePicker.reset();
    }
    if (event->type() != QEvent::MouseButtonPress)
      return false;
    auto e = static_cast<QMouseEvent *>(event);
    if (edgePicker.cycling()) {
      if (e->button() == Qt::MiddleButton)
        acceptEdge();
      else if (e->button() == Qt::RightButton) {
        auto menu = new QMenu(choices);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        for (auto b : choices->findChildren<QPushButton *>())
          menu->addAction(b->text(), b, &QPushButton::click);
        menu->popup(e->globalPosition().toPoint());
      }
      return true;
    }
    if (e->button() == Qt::MiddleButton) {
      edgePicker.reset();
      complete();
      return true;
    }
    if (e->button() != Qt::LeftButton)
      return false;
    if (pickingEdges()) {
      auto count = edgePicker.scan(*surfaceSelection, data.grid, v->vtk_widget_,
                                   v->renderer_, e->position(), angle->value());
      if (!count) {
        tell(edgePicker.nonManifold()
                 ? "此边连接两个以上的面，请改用逐个选择或选取相邻单元面"
                 : "未命中特征边，请靠近边段或调整角度");
        return true;
      }
      if (closest->isChecked() &&
          edgePicker.tied(*surfaceSelection, data.grid)) {
        tell("重合边或等深近邻，请关闭最近优先后选择");
        return true;
      }
      pickKeys = e->modifiers();
      if (count == 1 || closest->isChecked())
        acceptEdge();
      else {
        done->hide();
        choices->show();
        previewEdge(0);
        tell("切换候选边，中键确认");
      }
      return true;
    }
    vtkNew<vtkCellPicker> picker;
    picker->SetTolerance(.0005);
    picker->PickFromListOn();
    picker->AddPickList(base);
    auto s = v->render_window_->GetSize();
    auto p = e->position();
    picker->Pick(p.x() * s[0] / v->vtk_widget_->width(),
                 s[1] - 1 - p.y() * s[1] / v->vtk_widget_->height(), 0,
                 v->renderer_);
    select(int(picker->GetCellId()), e->modifiers(), picker->GetPickPosition());
    return true;
  }
  static bool fails(int j, double value, double threshold) {
    return limits[j].low ? value < threshold : value > threshold;
  }
  static bool distorted(const Element &e) {
    for (int j = 0; j < Count; j++)
      if (limits[j].enabled && fails(j, e.values[j], limits[j].value))
        return true;
    return false;
  }
  void defaults(bool restore) {
    auto opts = restore ? settings.value("criteria").toMap() : QVariantMap{};
    errors->setChecked(opts.value("Errors", true).toBool());
    warnings->setChecked(opts.value("Warnings", true).toBool());
    for (int j = 0; j < Count; j++) {
      QString key = limits[j].name;
      rules[j].on->setChecked(
          opts.value("use" + key, limits[j].enabled).toBool());
      rules[j].value->setValue(opts.value(key, limits[j].value).toDouble());
    }
  }
  void open() {
    clearStatistics();
    bar->hide();
    paint();
    create->setChecked(false);
    int n = 1;
    while (sets().contains("Set-" + QString::number(n)))
      n++;
    setName->setText("Set-" + QString::number(n));
    resetRepair();
    rows.clear();
    table->setRowCount(0);
    page->hide();
    for (int j = 0; j < Count; j++) {
      if (j == Deviation) {
        const bool enabled = hasGeometry();
        rules[j].on->setEnabled(enabled);
        rules[j].value->setEnabled(enabled && rules[j].on->isChecked());
        rules[j].on->setToolTip(
            enabled ? "单元边至原几何边或面的最大间隙与边长之比。仅统计有几何关"
                      "联的单元。"
                    : "需要一次或二次原生网格，原几何和网格文件须完整且未"
                      "被修改");
        continue;
      }
      bool applicable = false;
      for (int i : selected)
        if (std::isfinite(data.elements[i].values[j])) {
          applicable = true;
          break;
        }
      rules[j].on->setVisible(applicable);
      rules[j].value->setVisible(applicable);
    }
    summary->setText(QString("%1 · 已选 %2 个单元")
                         .arg(QFileInfo(data.file).fileName())
                         .arg(selected.size()));
    dialog->findChild<QTabWidget *>()->setCurrentIndex(0);
    saved->setVisible(saved->count() > 0);
    transfer->setVisible(saved->count() > 0);
    dialog->show();
    dialog->adjustSize();
    dialog->move(w->mapToGlobal(QPoint(10, 60)));
    dialog->raise();
    dialog->findChild<QPushButton *>("verifyHighlight")->setFocus();
  }
  void showSet() {
    clearStatistics();
    auto tags = sets().value(saved->currentText()).toStringList();
    QSet<QString> ids(tags.begin(), tags.end());
    QList<int> items;
    for (int i = 0; i < data.elements.size(); i++)
      if (ids.contains(QString::number(data.elements[i].tag)))
        items << i;
    paint({}, items);
    resetRepair();
    rows.clear();
    table->setRowCount(0);
    page->hide();
    summary->setText(
        QString("%1 · %2 个单元").arg(saved->currentText()).arg(items.size()));
    displayedSet = saved->currentText();
    for (int i : items)
      rows.append({i, 0, false});
    resetPages();
  }
  void resetPages() {
    QSignalBlocker guard(page);
    int pages = std::max(1, (int(rows.size()) + perPage - 1) / perPage);
    page->setRange(1, pages);
    page->setSuffix(QString(" / %1 页").arg(pages));
    page->setValue(1);
    page->setVisible(pages > 1);
    fillPage();
  }
  void fillPage() {
    table->setUpdatesEnabled(false);
    table->setRowCount(0);
    int first = (page->value() - 1) * perPage;
    for (int j = first; j < rows.size() && j < first + perPage; ++j) {
      const auto &r = rows.at(j);
      if (!displayedSet.isEmpty()) {
        addRow(r.index, "集合", displayedSet);
        continue;
      }
      const auto &e = data.elements.at(r.index);
      QStringList reason;
      if (r.error)
        reason << QString("最小雅可比 %1 · %2 %3")
                      .arg(num(e.jac), data.dim == 3 ? "体积" : "面积",
                           num(e.volume));
      for (int k = 0; k < Count; ++k)
        if (r.failed & (1u << k))
          reason << QString(limits[k].label) + " " + num(e.values[k]);
      if (reason.empty())
        reason << "超出默认形状限值";
      addRow(r.index, r.error ? "错误" : "警告", reason.join(" · "), r.error);
    }
    table->setUpdatesEnabled(true);
    table->scrollToTop();
  }
  void addRow(int i, QString severity, QString reason, bool error = false) {
    auto row = table->rowCount();
    table->insertRow(row);
    auto &e = data.elements.at(i);
    QStringList fields{QString::number(e.tag), severity, reason};
    for (int j = 0; j < 3; j++) {
      auto item = new QTableWidgetItem(fields[j]);
      item->setData(Qt::UserRole, i);
      item->setToolTip(reason);
      if (j == 1)
        item->setForeground(error ? QColor("#b52520") : QColor("#965e00"));
      table->setItem(row, j, item);
    }
  }

  void highlight(bool save = true) {
    if (fingerprint(data.file) != data.hash) {
      close();
      tell("网格文件已改变，请重新选择并验证");
      return;
    }
    auto list = sets();
    auto name = setName->text().trimmed();
    if (create->isChecked() && (name.isEmpty() || list.contains(name))) {
      summary->setText("请填写未使用的集合名称");
      return;
    }
    if (!measureDeviation())
      return;
    if (save && !qEnvironmentVariableIsSet("GMP_SCREENSHOT_DIR")) {
      QVariantMap opts{{"Errors", errors->isChecked()},
                       {"Warnings", warnings->isChecked()}};
      for (int j = 0; j < Count; j++) {
        QString key = limits[j].name;
        opts[key] = rules[j].value->value();
        opts["use" + key] = rules[j].on->isChecked();
      }
      settings.setValue("criteria", opts);
    }
    resetRepair();
    rows.clear();
    table->setRowCount(0);
    page->hide();
    v->renderer_->GetActiveCamera()->DeepCopy(savedCamera);
    v->renderer_->ResetCameraClippingRange();
    struct Stat {
      int n = 0, hits = 0;
      double sum = 0, worst = missing;
    };
    std::array<Stat, Count> stats{};
    QList<int> bad, warn;
    displayedSet.clear();
    const bool checkErrors = errors->isChecked(),
               checkWarnings = warnings->isChecked();
    std::array<double, Count> thresholds;
    QList<int> enabled;
    for (int j = 0; j < Count; ++j)
      if (rules[j].on->isChecked()) {
        enabled << j;
        thresholds[j] = rules[j].value->value();
      }
    QMap<QString, int> byShape;
    int secondOrder = 0, errorCount = 0, warningCount = 0;
    for (int i : selected) {
      const auto &e = data.elements.at(i);
      ++byShape[e.shape];
      if (edgeOrder(e.type) == 2)
        ++secondOrder;
      quint32 failed = 0;
      for (int j : std::as_const(enabled)) {
        const auto val = e.values[j];
        if (!std::isfinite(val))
          continue;
        auto &s = stats[j];
        s.sum += val;
        if (!s.n || fails(j, val, s.worst))
          s.worst = val;
        ++s.n;
        if (fails(j, val, thresholds[j])) {
          ++s.hits;
          failed |= (1u << j);
        }
      }
      // Analysis totals cover the selection, even with both filters off.
      // Independent size/shape failures can still highlight the same element.
      const bool isWarning = !e.bad && distorted(e);
      errorCount += e.bad;
      warningCount += isWarning;
      const bool isError = e.bad && checkErrors;
      if (!isError && !failed && !(checkWarnings && isWarning))
        continue;
      (isError ? bad : warn) << i;
      rows.append({i, failed, isError});
    }
    resetPages();
    paint(bad, warn);
    const int total = selected.size(), hits = rows.size();
    QString headline =
        QString("已检查 %1 · 高亮 %2 (%3%) · 红色 %4 · 黄色 %5\n"
                "分析检查 · 错误 %6 · 警告 %7")
            .arg(total)
            .arg(hits)
            .arg(100. * hits / total, 0, 'f', 1)
            .arg(bad.size())
            .arg(warn.size())
            .arg(errorCount)
            .arg(warningCount);
    QStringList shapes;
    if (secondOrder && secondOrder < selected.size())
      shapes << QString("线性 %1 · 二次 %2")
                    .arg(selected.size() - secondOrder)
                    .arg(secondOrder);
    for (auto i = byShape.begin(); i != byShape.end(); ++i)
      shapes << i.key() + " " + QString::number(i.value());
    const auto &gap = stats[Deviation];
    if (gap.n)
      shapes << QString("几何偏差 · %1 个单元 · 平均 %2 · 最差 %3")
                    .arg(gap.n)
                    .arg(num(gap.sum / gap.n), num(gap.worst));
    summary->setText(headline + "\n" + shapes.join(" · "));
    summary->setProperty("deviationCount", stats[Deviation].n);
    summary->setProperty("deviationWorst", stats[Deviation].worst);
    summary->setProperty("deviationMean",
                         stats[Deviation].n
                             ? stats[Deviation].sum / stats[Deviation].n
                             : missing);
    summary->setProperty("tested", total);
    summary->setProperty("worstAspect", stats[Aspect].worst);
    summary->setProperty("smallQuad", stats[SmallQuad].worst);
    summary->setProperty("largeQuad", stats[LargeQuad].worst);
    summary->setProperty("errors", errorCount);
    summary->setProperty("warnings", warningCount);
    summary->setProperty("highlighted", hits);
    summary->setProperty("highlightedErrors", int(bad.size()));
    summary->setProperty("highlightedWarnings", int(warn.size()));
    QStringList report;
    for (int j = 0; j < Count; j++) {
      auto s = stats[j];
      if (s.n)
        report << QString("%1 · 超限 %2/%3 · 平均 %4 · 最差 %5")
                      .arg(limits[j].label)
                      .arg(s.hits)
                      .arg(s.n)
                      .arg(num(s.sum / s.n), num(s.worst));
    }
    QString where = QFileInfo(data.file).fileName();
    if (scope->currentIndex() == 1) {
      QSet<int> regions;
      for (auto i : selected)
        regions << data.elements[i].region;
      QStringList tags;
      for (int tag : regions)
        tags << QString::number(tag);
      tags.sort();
      where += " · 区域 " + tags.join(", ");
    }
    log(where + " · " + headline + "\n" + report.join("\n"));
    if (create->isChecked() && hits) {
      list.insert(name, highlighted);
      if (!storeSets(list))
        return;
      saved->setCurrentText(name);
      recall->show();
      create->setChecked(false);
      log("已创建单元集 " + name);
    }
    if (hits)
      log("红色为错误，黄色为警告 · 点击列表中的编号定位");
  }
  void repair() {
    if (located < 0 || !w->refine_mesh_ ||
        data.hash != fingerprint(data.file) ||
        !w->refine_mesh_(data.file, {}, false)) {
      summary->setText("请重新生成自由网格并定位异常单元");
      resetRepair();
      return;
    }
    if (!armed) {
      summary->setText(QString("单元 %1 "
                               "附近尺寸减半，过渡区平滑并优化。重新生成整个自"
                               "由网格，原文件保留。")
                           .arg(data.elements[located].tag));
      refine->setText("确认重划");
      armed = true;
      return;
    }
    double b[6];
    data.grid->GetCellBounds(located, b);
    QVector3D center((b[0] + b[1]) / 2, (b[2] + b[3]) / 2, (b[4] + b[5]) / 2);
    auto path = data.file;
    pendingSets = transfer->isChecked() ? sets() : QVariantMap{};
    if (!pendingSets.empty())
      original = data;
    beforeRepair->DeepCopy(savedCamera);
    close();
    remeshing = true;
    if (!w->refine_mesh_(path, center, true)) {
      remeshing = false;
      original = {};
      pendingSets.clear();
    }
  }
  void buildDialog() {
    dialog = new QDialog(w, Qt::Tool);
    dialog->setWindowTitle("验证网格");
    dialog->setObjectName("meshVerifyDialog");
    connect(dialog, &QDialog::rejected, this, [this] { close(); });
    auto layout = new QVBoxLayout(dialog);
    layout->setSpacing(5);
    auto head = new QLabel("<b>验证网格</b>");
    layout->addWidget(head);
    auto tabs = new QTabWidget;
    tabs->setObjectName("verifyTabs");
    layout->addWidget(tabs);
    auto tab = [&](QString title) {
      auto page = new QWidget;
      tabs->addTab(page, title);
      auto grid = new QGridLayout(page);
      grid->setVerticalSpacing(4);
      grid->setColumnStretch(1, 1);
      return grid;
    };
    auto shape = tab("形状指标"), size = tab("尺寸指标"),
         analysis = tab("分析检查");
    for (int j = 0; j < Count; j++) {
      auto rule = limits[j];
      QString key = rule.name;
      auto check =
          new QCheckBox(QString(rule.label) + (rule.low ? " <" : " >"));
      check->setObjectName("enable" + key);
      if (j == Orthogonal)
        check->setToolTip("四边形和六面体中心的 1 − max |cos θ|，1 为正交");
      auto box = new QDoubleSpinBox;
      box->setObjectName("verify" + key);
      box->setDecimals(6);
      box->setRange(0, j == Tet || j == Tri || j == Skew || j == Orthogonal ? 1
                       : j >= SmallTri && j <= LargeQuad ? 180
                                                         : 1e10);
      if (j == Warpage)
        box->setMaximum(180);
      if (j == Condition)
        box->setRange(-1, 1);
      box->setEnabled(false);
      connect(check, &QCheckBox::toggled, box, [check, box](bool on) {
        box->setEnabled(check->isEnabled() && on);
      });
      auto page =
          j == Shortest || j == Longest || j == Deviation ? size : shape;
      auto row = page->rowCount();
      page->addWidget(check, row, 0);
      page->addWidget(box, row, 1);
      rules[j] = {check, box};
    }
    for (auto label : {"稳定时间增量", "最大声学频率"}) {
      auto b = new QCheckBox(label);
      b->setEnabled(false);
      b->setToolTip("当前网格不具备对应几何或分析信息");
      size->addWidget(b, size->rowCount(), 0, 1, 2);
    }
    errors = new QCheckBox("错误");
    errors->setObjectName("verifyErrors");
    errors->setStyleSheet("color:#b92122");
    warnings = new QCheckBox("警告");
    warnings->setObjectName("verifyWarnings");
    warnings->setStyleSheet("color:#925d00");
    analysis->addWidget(errors, 0, 0);
    analysis->addWidget(warnings, 0, 1);
    auto info = new QLabel(
        "本地几何检查\n\n最小雅可比行列式或体积、面积非正时阻止提交。超出默认形"
        "状限值时警告。\n\n取消勾选只隐藏对应的分析高亮，总数不变。"
        "形状和尺寸超限仍以黄色显示。未运行 Abaqus 输入处理器。");
    info->setWordWrap(true);
    analysis->addWidget(info, 1, 0, 1, 2);
    defaults(!qEnvironmentVariableIsSet("GMP_SCREENSHOT_DIR"));
    auto setsLine = new QHBoxLayout;
    layout->addLayout(setsLine);
    create = new QCheckBox("创建集");
    create->setObjectName("verifyCreateSet");
    setsLine->addWidget(create);
    setName = new QLineEdit;
    setName->setObjectName("verifySetName");
    setName->setEnabled(false);
    setsLine->addWidget(setName);
    connect(create, &QCheckBox::toggled, setName, &QWidget::setEnabled);
    saved = new QComboBox;
    saved->setObjectName("verifySets");
    saved->setMinimumContentsLength(6);
    saved->setToolTip("查看当前网格的本地单元集");
    setsLine->addWidget(saved);
    connect(saved, &QComboBox::activated, this, [this] { showSet(); });
    summary = new QLabel;
    summary->setObjectName("verifySummary");
    summary->setWordWrap(true);
    summary->setMinimumHeight(30);
    layout->addWidget(summary);
    table = new QTableWidget(0, 3);
    table->setObjectName("verifyResults");
    table->setHorizontalHeaderLabels({"单元", "等级", "检查结果"});
    table->verticalHeader()->hide();
    table->horizontalHeader()->setStretchLastSection(true);
    table->setColumnWidth(
        0, table->fontMetrics().horizontalAdvance("0000000000") + 16);
    table->setColumnWidth(1, 55);
    table->setFixedHeight(98);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(table);
    auto navigation = new QHBoxLayout;
    layout->addLayout(navigation);
    page = new QSpinBox;
    page->setObjectName("verifyPage");
    page->setPrefix("第 ");
    navigation->addWidget(page);
    connect(page, &QSpinBox::valueChanged, this, [this] { fillPage(); });
    transfer = new QCheckBox("重划时按单元中心迁移集");
    transfer->setObjectName("verifyTransfer");
    transfer->setToolTip(
        "仅限相同几何区域和物理组，保留旧集。边界可能变化，请复核。");
    navigation->addWidget(transfer);
    connect(table, &QTableWidget::cellClicked, this, [this](int row, int) {
      locate(table->item(row, 0)->data(Qt::UserRole).toInt());
    });
    auto bottom = new QHBoxLayout;
    layout->addLayout(bottom);
    auto button = [&](QString id, QString title, auto fn) {
      auto b = new QPushButton(title);
      b->setAutoDefault(false);
      b->setObjectName(id);
      bottom->addWidget(b);
      connect(b, &QPushButton::clicked, this, fn);
    };
    button("verifyHighlight", "高亮", [this] { highlight(); });
    button("verifyReselect", "重新选择", [this] { clearSelection(); });
    refine = new QPushButton("局部重划…");
    refine->setObjectName("verifyRefine");
    refine->setAutoDefault(false);
    refine->setToolTip(
        "仅适用于本次生成的自由网格。先点选下方异常列表中的单元。");
    connect(refine, &QPushButton::clicked, this, [this] { repair(); });
    bottom->addWidget(refine);
    button("verifyDefaults", "默认值", [this] { defaults(false); });
    button("verifyDismiss", "关闭", [this] { close(); });
    dialog->setMinimumWidth(364);
  }

public:
  MeshVerification(MainWindow *main, QVBoxLayout *center, QVBoxLayout *tools)
      : QObject(main), w(main), v(w->viewer_) {
    if (qEnvironmentVariableIsSet("GMP_SCREENSHOT_DIR")) {
      settings.beginGroup("tour/" + QUuid::createUuid().toString());
      connect(qApp, &QCoreApplication::aboutToQuit, this,
              [this] { settings.remove(""); });
    }
    bar = new QWidget;
    center->addWidget(bar);
    auto line = new QHBoxLayout(bar);
    auto cancel = new QPushButton("取消");
    cancel->setObjectName("verifyCancel");
    line->addWidget(cancel);
    connect(cancel, &QPushButton::clicked, this, [this] { close(); });
    line->addWidget(new QLabel("选择要验证的区域"));
    scope = new QComboBox;
    scope->setObjectName("verifyScope");
    scope->addItems(
        {"部件", "几何区域", "单元", "实例 / 物理组", "单元面", "单元边"});
    line->addWidget(scope);
    method = new QComboBox;
    method->setObjectName("verifyPickMethod");
    method->setAccessibleName("选择方法");
    method->addItems({"逐个", "按角度"});
    method->hide();
    line->addWidget(method);
    angle = new QDoubleSpinBox;
    angle->setObjectName("verifyPickAngle");
    angle->setAccessibleName("选择角度");
    angle->setRange(0, 90);
    angle->setDecimals(1);
    angle->setSuffix("°");
    angle->setValue(20);
    angle->hide();
    line->addWidget(angle);
    closest = new QToolButton;
    closest->setObjectName("verifyClosest");
    closest->setToolTip("最近优先 · 关闭后可轮选前后各层的特征边");
    closest->setAccessibleName("最近优先");
    closest->setIcon(icons::toolbar("pick"));
    closest->setCheckable(true);
    closest->setChecked(true);
    closest->hide();
    line->addWidget(closest);
    hint = new QLabel;
    hint->setObjectName("verifyPrompt");
    line->addWidget(hint, 1);
    hint->setMinimumWidth(30);
    hint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    choices = new QWidget;
    auto row = new QHBoxLayout(choices);
    row->setContentsMargins(0, 0, 0, 0);
    auto option = [&](QString name, QString title, auto fn) {
      auto b = new QPushButton(title);
      b->setObjectName(name);
      row->addWidget(b);
      connect(b, &QPushButton::clicked, this, fn);
    };
    option("verifyPrevious", "上一个", [this] { previewEdge(-1); });
    option("verifyNext", "下一个", [this] { previewEdge(1); });
    option("verifyAccept", "确定", [this] { acceptEdge(); });
    option("verifyDrop", "放弃", [this] { cancelCycle(); });
    choices->hide();
    line->addWidget(choices);
    done = new QPushButton("完成");
    line->addWidget(done);
    bar->hide();
    connect(done, &QPushButton::clicked, this, [this] { complete(); });
    connect(angle, &QDoubleSpinBox::valueChanged, this, [this] {
      if (edgePicker.cycling())
        cancelCycle();
      else
        edgePicker.reset();
    });
    connect(closest, &QToolButton::toggled, this, [this](bool on) {
      stopCycle();
      if (active)
        tell(on ? "优先选择最靠近屏幕的特征边"
                : "点选特征边，逐个确认前后候选");
    });
    connect(method, &QComboBox::currentIndexChanged, this, [this](int m) {
      stopCycle();
      closest->setVisible(m && scope->currentIndex() == 5);
      if (active && surfaceSelection && surfaceSelection->curvedDisplay()) {
        // Only feature-edge mode picks via projected original edges. All
        // other modes need the original cell IDs on the pickable mapper.
        auto mapper = vtkDataSetMapper::SafeDownCast(base->GetMapper());
        if (pickingEdges())
          surfaceSelection->mapSkin(data.grid, mapper);
        else
          mapper->SetInputData(data.grid);
        paint({}, selected);
      }
      angle->setVisible(m && scope->currentIndex() >= 4);
      if (active)
        tell(!m ? "逐个选择 · Shift 加选，Ctrl 移除"
             : scope->currentIndex() == 5
                 ? "点选特征边 · Shift 加选，Ctrl 移除"
                 : "点选相邻面 · 转角达到设定值时停止");
    });
    connect(scope, &QComboBox::currentIndexChanged, this, [this](int i) {
      method->setCurrentIndex(0);
      method->setItemText(1, i == 5 ? "按特征边" : "按角度");
      method->setVisible(i >= 4);
      if (active) {
        if (i >= 4 && !surfaceSelection) {
          surfaceSelection = std::make_unique<MeshSurfaceSelection>(data.grid);
          surfaceSelection->drawEdges(data.grid, surfaceWire);
          v->renderer_->AddActor(surfaceWire);
        }
        surfaceWire->SetVisibility(i >= 4);
        base->GetProperty()->SetEdgeVisibility(i < 4);
        clearSelection();
      }
    });
    buildDialog();
    expiry.setSingleShot(true);
    expiry.setInterval(60000);
    connect(&expiry, &QTimer::timeout, this, [this] { dropRecent(); });
    w->end_mesh_verification_ = [this] { close(); };
    auto menu = w->findChild<QMenu *>("meshMenu");
    auto action = menu->addAction("验证…");
    action->setObjectName("actionMeshVerify");
    action->setIconText("验证");
    connect(action, &QAction::triggered, this, [this] { start(); });
    verify = new QToolButton;
    verify->setDefaultAction(action);
    verify->setObjectName("meshVerify");
    recall = new QToolButton;
    recall->setText("集");
    recall->setToolTip("查看验证时保存的单元集");
    recall->setObjectName("verifySavedSets");
    for (auto b : {verify, recall}) {
      stageCommandIcon(b, b == verify ? QStringLiteral("网格 → 验证…") : b->toolTip());
      b->setFixedSize(36, 33);
      b->setAutoRaise(true);
      b->hide();
      tools->insertWidget(tools->count() - 1, b, 0, Qt::AlignHCenter);
    }
    connect(recall, &QToolButton::clicked, this,
            [this] { start({}, {}, true); });
    auto refreshRecall = [this] {
      if (active)
        return;
      const auto file = v->current_file();
      recall->setVisible(w->module_tabs_->currentIndex() == 9 && msh(file) &&
                         !savedSets(file, fingerprint(file)).isEmpty());
    };
    connect(w->module_tabs_, &QTabBar::currentChanged, this,
            [this, refreshRecall](int tab) {
              if (tab != 9) {
                close();
                dropRecent();
              }
              verify->setVisible(tab == 9);
              refreshRecall();
            });
    connect(v, &VtkViewer::viewportSourceChanging, this, refreshRecall,
            Qt::QueuedConnection);
    connect(w->stage_left_toolbar_,
            &StageLeftToolbar::interaction_mode_requested, this,
            [this] { close(); });
    connect(w->stage_left_toolbar_, &StageLeftToolbar::picking_toggled, this,
            [this] { close(); });
    connect(v, &VtkViewer::viewportSourceChanging, this, [this] {
      close();
      dropRecent();
    });
    connect(w->gmsh_panel_, &GmshPanel::mesh_geometry_available, this,
            [this](const QString &path, const QString &hash,
                   const QByteArray &xao) {
              if (!bindGeometry(path, hash, xao))
                log("未能保存原几何，当前网格的几何偏差因子不可用。");
            });
    connect(w, &MainWindow::modelAboutToChange, this, [this] {
      close();
      dropRecent();
      cached = {};
      recall->hide();
    });
    connect(w->stage_left_toolbar_, &StageLeftToolbar::mesh_workspace_requested,
            this, [this] { close(); });
    connect(w->stage_left_toolbar_, &StageLeftToolbar::mesh_generate_requested,
            this, [this] { close(); });
    connect(w->gmsh_panel_, &GmshPanel::mesh_generation_finished, this,
            [this](bool success) {
              if (!remeshing)
                return;
              remeshing = false;
              auto old = std::move(original);
              auto prior = std::move(pendingSets);
              if (!success) {
                tell("重划失败，原网格已保留");
                return;
              }
              auto path =
                  w->gmsh_panel_->gmsh_settings()["output_path"].toString();
              QTimer::singleShot(0, this, [this, path, old, prior] {
                if (w->module_tabs_->currentIndex() != 9 ||
                    v->current_file() != path)
                  return;
                v->renderer_->GetActiveCamera()->DeepCopy(beforeRepair);
                start(path);
                if (!active)
                  return;
                migrate(old, prior);
                selectAll();
                open();
                highlight(false);
                auto issues = preflight(path, true);
                log(QString("重划后复查 · %1 个单元 · 预检 %2 项")
                        .arg(data.elements.size())
                        .arg(issues.size()));
              });
            });
    connect(w->gmsh_panel_, &GmshPanel::mesh_written, this, [this] {
      close();
      dropRecent();
      cached = {};
      recall->hide();
    });
    connect(w->action_preview_mesh_, &QAction::triggered, this,
            [this] { close(); });
    connect(w->action_mesh_, &QAction::triggered, this, [this] { close(); });
    connect(w->model_tree_, &QTreeWidget::currentItemChanged, this, [this] {
      if (active)
        close();
    });
    v->vtk_widget_->installEventFilter(this);
    w->mesh_quality_issues_ = [this](bool scan) {
      return preflight(input(), scan);
    };
    w->locate_mesh_issue_ = [this](const QVariantMap &issue) {
      start(issue["verify_mesh"].toString(), issue["code"].toString());
    };
    w->moose_panel_->set_mesh_preflight([this](const QString &file) {
      auto result = preflight(file, true);
      return result.empty() || result.first().toMap()["severity"] != "error"
                 ? QString()
                 : result.first().toMap()["message"].toString() +
                       "。请通过网格 → 验证定位。";
    });
  }
};
void MainWindow::setup_mesh_verification(QVBoxLayout *center,
                                         QVBoxLayout *tools) {
  if (viewer_->vtk_widget_)
    new MeshVerification(this, center, tools);
}
} // namespace gmp
#endif
