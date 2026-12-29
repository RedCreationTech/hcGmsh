#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "ContactSeparation.h"
#include "ContactCandidates.h"
#include "ContactMeshGap.h"

#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <QtConcurrent/QtConcurrentRun>
#include <TopExp.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS_Compound.hxx>
#include <atomic>
#include <memory>
#include <sstream>
#include <vtkSmartPointer.h>
#include <vtkUnstructuredGrid.h>

namespace gmp::detection {
namespace {
using Cancel = std::atomic_bool;
using Mesh = vtkSmartPointer<vtkUnstructuredGrid>;
using Columns = ContactCandidates;

double distance(const TopoDS_Shape &a, const TopoDS_Shape &b) {
  BRepExtrema_DistShapeShape extrema(a, b);
  if (!extrema.IsDone() || !extrema.NbSolution())
    throw QString("无法求得几何最近点");
  return extrema.Value();
}

class ParentFaces {
  TopTools_IndexedMapOfShape faces;
  std::vector<Bnd_Box> bounds;

public:
  explicit ParentFaces(const QByteArray &bytes) {
    TopoDS_Shape shape;
    BRep_Builder builder;
    std::istringstream input(bytes.toStdString());
    BRepTools::Read(shape, input, builder);
    if (shape.IsNull())
      throw QString("无法读取原始几何");
    TopExp::MapShapes(shape, TopAbs_FACE, faces);
    bounds.resize(faces.Extent());
    for (int i = 1; i <= faces.Extent(); ++i)
      BRepBndLib::Add(faces(i), bounds[i - 1], false);
  }

  // Entity numbers can change on BREP import. Resolve each facet using all
  // its nodes on the trimmed face, rejecting ambiguous or missing mappings.
  TopoDS_Compound resolve(vtkUnstructuredGrid *mesh, const Cancel &stop) const {
    QHash<vtkIdType, QSet<int>> memberships;
    QSet<int> used;
    for (vtkIdType i = 0; i < mesh->GetNumberOfCells(); ++i) {
      auto ids = mesh->GetCell(i)->GetPointIds();
      QSet<int> matches;
      for (vtkIdType j = 0; j < ids->GetNumberOfIds(); ++j) {
        if (stop)
          throw QString();
        const auto id = ids->GetId(j);
        if (!memberships.contains(id)) {
          const auto xyz = mesh_distance::pointAt(mesh->GetPoints(), id);
          gp_Pnt point(xyz[0], xyz[1], xyz[2]);
          auto vertex = BRepBuilderAPI_MakeVertex(point).Vertex();
          auto &set = memberships[id];
          for (int k = 1; k <= faces.Extent(); ++k) {
            if (bounds[k - 1].IsOut(point))
              continue;
            if (distance(vertex, faces(k)) <= 1.e-7)
              set.insert(k);
          }
        }
        if (!j)
          matches = memberships.value(id);
        else
          matches.intersect(memberships.value(id));
        if (matches.empty())
          break;
      }
      if (matches.size() != 1)
        throw QString("网格面与原始几何无法唯一对应，请检查网格或选择网格计算");
      used.unite(matches);
    }
    if (used.empty())
      throw QString("没有可用的几何面");
    BRep_Builder builder;
    TopoDS_Compound result;
    builder.MakeCompound(result);
    for (auto id : used)
      builder.Add(result, faces(id));
    return result;
  }
};

struct Result {
  double gap = -1.;
  QString error;
};

Result calculate(const Mesh &first, const Mesh &second,
                 const QVariantMap &source, bool geometry, const Cancel &stop) {
  try {
    double value;
    if (geometry) {
      QFile cad(source.value("parent_brep").toString());
      QFile mesh(source.value("path").toString());
      QCryptographicHash hash(QCryptographicHash::Sha256);
      if (!mesh.open(QIODevice::ReadOnly) || !hash.addData(&mesh) ||
          hash.result().toHex() != source.value("sha256").toByteArray() ||
          QFileInfo(cad).isSymLink() || !cad.open(QIODevice::ReadOnly))
        throw QString("网格或原始几何已改变，请重新载入");
      auto bytes = cad.readAll();
      if (QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex() !=
          source.value("parent_brep_sha256").toByteArray())
        throw QString("原始几何校验失败，间隙未更新");
      ParentFaces model(bytes);
      auto a = model.resolve(first, stop);
      auto b = model.resolve(second, stop);
      value = distance(a, b);
    } else {
      value = mesh_distance::meshGap(first, second, stop);
    }
    if (!std::isfinite(value) || value < 0.)
      throw QString("间隙无效");
    return {value, {}};
  } catch (const QString &error) {
    return {-1., error};
  } catch (...) {
    return {-1., "无法计算选定表面的间隙，原值已保留"};
  }
}
} // namespace

void recalculate(QTableWidget *table, int row, vtkDataSet *primary,
                 vtkDataSet *secondary, const QVariantMap &source,
                 std::function<bool()> current,
                 std::function<void(QString)> report) {
  auto a = vtkUnstructuredGrid::SafeDownCast(primary);
  auto b = vtkUnstructuredGrid::SafeDownCast(secondary);
  if (!a || !b || a == b) {
    report("请在当前网格中选择两个有效的命名表面");
    return;
  }
  const QPersistentModelIndex cell(table->model()->index(row, Columns::Gap));
  auto dialog = new QDialog(table, Qt::Tool);
  dialog->setWindowModality(Qt::WindowModal);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle("重新计算间隙");
  auto layout = new QVBoxLayout(dialog);
  auto title = new QLabel(table->item(row, Columns::Main)->text() + "  /  " +
                          table->item(row, Columns::Secondary)->text());
  title->setTextFormat(Qt::PlainText);
  title->setWordWrap(true);
  layout->addWidget(title);
  auto mesh = new QRadioButton("网格");
  auto geometry = new QRadioButton("几何");
  mesh->setObjectName("caeGapMesh");
  geometry->setObjectName("caeGapGeometry");
  mesh->setChecked(true);
  const bool bound =
      source.value("parent_brep_sha256").toString().size() == 64 &&
      QFileInfo(source.value("parent_brep").toString()).isFile();
  geometry->setEnabled(bound);
  layout->addWidget(mesh);
  layout->addWidget(geometry);
  auto message =
      new QLabel(bound ? "网格计算使用离散面。几何计算使用关联的原始面。"
                       : "当前网格没有关联的原始几何。");
  message->setObjectName("caeGapMessage");
  message->setWordWrap(true);
  message->setMinimumWidth(285);
  layout->addWidget(message);
  auto buttons = new QDialogButtonBox;
  auto ok = buttons->addButton("确定", QDialogButtonBox::AcceptRole);
  ok->setObjectName("caeGapOK");
  buttons->addButton("取消", QDialogButtonBox::RejectRole)
      ->setObjectName("caeGapCancel");
  layout->addWidget(buttons);

  const Mesh originalA = a, originalB = b;
  auto cancel = std::make_shared<Cancel>(false);
  QObject::connect(buttons, &QDialogButtonBox::rejected, dialog,
                   &QDialog::reject);
  QObject::connect(dialog, &QDialog::rejected, dialog,
                   [cancel] { *cancel = true; });
  QObject::connect(dialog, &QObject::destroyed, [cancel] { *cancel = true; });
  QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
    if (!current() || !cell.isValid()) {
      message->setText("模型已改变，请重新打开查找接触对");
      return;
    }
    const bool byGeometry = geometry->isChecked();
    ok->setEnabled(false);
    mesh->setEnabled(false);
    geometry->setEnabled(false);
    message->setText("正在计算两个表面之间的最近距离…");
    auto first = Mesh::New(), second = Mesh::New();
    first->DeepCopy(originalA);
    second->DeepCopy(originalB);
    auto watcher = new QFutureWatcher<Result>(dialog);
    QObject::connect(watcher, &QFutureWatcher<Result>::finished, dialog, [=] {
      const auto result = watcher->result();
      watcher->deleteLater();
      if (*cancel || !cell.isValid())
        return;
      if (!current()) {
        message->setText("模型已改变，间隙未更新");
        return;
      }
      if (result.gap < 0.) {
        message->setText(result.error);
        mesh->setEnabled(true);
        geometry->setEnabled(bound);
        ok->setEnabled(true);
        return;
      }
      auto value = table->item(cell.row(), cell.column());
      value->setData(Qt::DisplayRole, result.gap);
      if (result.gap > 0)
        value->setData(Qt::ForegroundRole, QVariant());
      const QString method = byGeometry ? "几何" : "网格";
      value->setToolTip(method + " · " + QString::number(result.gap, 'g', 12));
      table->setCurrentItem(value);
      table->scrollToItem(value);
      report(QString("%1间隙 %2，仅更新当前行。")
                 .arg(method)
                 .arg(result.gap, 0, 'g', 8));
      dialog->accept();
    });
    watcher->setFuture(
        QtConcurrent::run([first, second, source, byGeometry, cancel] {
          return calculate(first, second, source, byGeometry, *cancel);
        }));
  });
  dialog->show();
}
} // namespace gmp::detection
#endif
