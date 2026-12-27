#ifdef GMP_ENABLE_VTK_VIEWER
#include "CaeElementReader.h"
#include <QDataStream>
#include <QFile>
#include <QJsonObject>
#include <vtkCamera.h>
#include <vtkCommand.h>
#include <vtkDataSetMapper.h>
#include <vtkMath.h>
#include <vtkPolygon.h>
#include <vtkRenderer.h>

namespace gmp {
namespace {
constexpr auto topPrefix = "__gmp_section_top_";
constexpr auto faceName = "__gmp_section_faces";
} // namespace
void CaeSectionState::init(const QJsonObject &metadata, QString filename,
                           vtkRenderer *renderer, vtkDataSetMapper *target) {
  categories = metadata["categories"].toArray();
  frames = metadata["frames"].toArray();
  path = filename;
  for (const auto &category : categories) {
    auto points = category.toObject()["points"].toArray();
    auto location = [&](QString label, QJsonValue fallback) {
      for (auto pt : points)
        if (pt.toObject()["label"].toString().startsWith(label,
                                                         Qt::CaseInsensitive))
          return pt.toObject()["id"].toInt();
      return fallback.toObject()["id"].toInt();
    };
    selected.lower.insert(location("SNEG", points.first()));
    selected.upper.insert(location("SPOS", points.last()));
  }
  mapper = target;
  scene = renderer;
  observer = renderer->AddObserver(vtkCommand::StartEvent, this,
                                   &CaeSectionState::faceColors);
}
CaeSectionState::~CaeSectionState() {
  if (scene && observer)
    scene->RemoveObserver(observer);
}

bool CaeSectionState::populate(vtkMultiBlockDataSet *blocks, int frame) {
  fields.clear();
  dual.clear();
  QFile file(path);
  if (frame < 0 || frame >= frames.size() || !file.open(QIODevice::ReadOnly))
    return false;
  // Read the selected frame only, before display-group extraction. The sidecar
  // is keyed by original Exodus block and row, including repeated solver
  // labels.
  for (auto field : frames.at(frame).toArray()) {
    auto record = field.toObject();
    const bool both = selected.mode == Both && record["dual"].toBool();
    struct Column {
      QByteArray name;
      int width;
    };
    std::vector<Column> columns;
    int components = 0;
    for (auto entry : record["arrays"].toArray()) {
      auto a = entry.toArray();
      auto key = a.at(0).toString().toUtf8();
      int width = a.at(1).toInt();
      if (width != 1 && width != 3)
        return false;
      columns.push_back({key, width});
      components += width;
      fields.insert(key);
    }
    const qint64 start = record["start"].toInteger(),
                 end = record["end"].toInteger(), stride = 12 + 8 * components;
    if (start < 0 || end < start || end > file.size() ||
        (end - start) % stride || !file.seek(start))
      return false;
    struct Block {
      std::vector<vtkSmartPointer<vtkDataArray>> lower, upper;
      std::vector<bool> seen;
    };
    std::vector<Block> data(blocks->GetNumberOfBlocks());
    QDataStream stream(&file);
    std::vector<double> tuple(components);
    for (qint64 pos = start; pos < end; pos += stride) {
      quint32 b, row, layer;
      stream >> b >> row >> layer;
      for (auto &x : tuple)
        stream >> x;
      if (stream.status() != QDataStream::Ok || !b || b > data.size())
        return false;
      auto g = vtkUnstructuredGrid::SafeDownCast(blocks->GetBlock(b - 1));
      if (!g)
        continue;
      if (row >= g->GetNumberOfCells())
        return false;
      auto &block = data[b - 1];
      if (block.seen.empty()) {
        block.seen.resize(g->GetNumberOfCells());
        auto cd = g->GetCellData();
        for (const auto &col : columns) {
          auto a = cd->GetArray(col.name.constData());
          if (!a || a->GetNumberOfComponents() != col.width)
            return false;
          auto copy = [&](QByteArray name) {
            auto fresh = vtkSmartPointer<vtkDataArray>::Take(a->NewInstance());
            fresh->DeepCopy(a);
            fresh->SetName(name.constData());
            cd->AddArray(fresh);
            return fresh;
          };
          if (both)
            block.upper.push_back(copy(topPrefix + col.name));
          block.lower.push_back(copy(col.name));
        }
      }
      // Missing locations in later frames must never inherit the old value or
      // the default centroid. The opposite face can still have a valid sample.
      if (!block.seen[row]) {
        for (auto group : {&block.lower, &block.upper})
          for (auto &a : *group)
            for (int j = 0; j < a->GetNumberOfComponents(); ++j)
              a->SetComponent(row, j, std::numeric_limits<double>::quiet_NaN());
        block.seen[row] = true;
      }
      auto write = [&](auto &arrays) {
        int offset = 0;
        for (auto &a : arrays) {
          a->SetTuple(row, tuple.data() + offset);
          offset += a->GetNumberOfComponents();
        }
      };
      if (selected.active(layer))
        write(block.lower);
      if (both && selected.upper.contains(layer))
        write(block.upper);
    }
    // Unlayered solids in mixed meshes keep the same value on either side.
    // Otherwise vtkPadPartialBlockArrays would introduce zero-valued faces.
    if (both) {
      for (unsigned b = 0; b < data.size(); ++b) {
        if (!data[b].seen.empty())
          continue;
        auto g = vtkUnstructuredGrid::SafeDownCast(blocks->GetBlock(b));
        if (!g)
          continue;
        auto cd = g->GetCellData();
        for (const auto &col : columns) {
          auto original = cd->GetArray(col.name.constData());
          if (!original)
            return false;
          auto top =
              vtkSmartPointer<vtkDataArray>::Take(original->NewInstance());
          top->ShallowCopy(original);
          top->SetName((topPrefix + col.name).constData());
          cd->AddArray(top);
        }
      }
    }
  }
  return true;
}

QString CaeSectionState::configure(const QByteArray &name, int component,
                                   double *range) {
  dual.clear();
  missing = false;
  if (!fields.contains(name) || !mapper || !mapper->GetInput())
    return {};
  auto cd = mapper->GetInput()->GetCellData();
  auto upper = cd->GetArray((topPrefix + name).constData());
  auto valid = [](const double *r) {
    return std::isfinite(r[0]) && std::isfinite(r[1]) && r[0] <= r[1];
  };
  if (selected.mode == Both && upper) {
    dual = name;
    double span[2];
    upper->GetFiniteRange(span, component);
    if (valid(span)) {
      const bool bottom = valid(range);
      range[0] = bottom ? std::min(range[0], span[0]) : span[0];
      range[1] = bottom ? std::max(range[1], span[1]) : span[1];
    }
  }
  missing = !valid(range);
  QStringList lines;
  for (auto category : categories) {
    QStringList labels;
    auto add = [&](const QSet<int> &ids) {
      for (auto point : category.toObject()["points"].toArray()) {
        auto p = point.toObject();
        if (ids.contains(p["id"].toInt()))
          labels << QString::number(p["number"].toInt()) + " " +
                        p["label"].toString().section(',', 0, 0).left(14);
      }
    };
    if (selected.mode != Top)
      add(selected.lower);
    if (selected.mode == Top || !dual.isEmpty())
      add(selected.upper);
    lines << labels.join(" / ");
  }
  lines.removeDuplicates();
  return "\n" + lines.mid(0, 4).join("\n") + (lines.size() > 4 ? "\n..." : "") +
         (missing ? "\nNo data" : "");
}

// Conventional shells have one mid-surface. Keep the bottom arrays intact
// for probing and glyphs. Select the visible side per polygon, even for
// folded surfaces, perspective projection and a deformed mesh.
void CaeSectionState::faceColors(vtkObject *, unsigned long, void *) {
  if (dual.isEmpty() || !mapper || !scene || !mapper->GetScalarVisibility())
    return;
  auto grid = mapper->GetInput();
  if (!grid)
    return;
  auto cd = grid->GetCellData();
  auto base = cd->GetArray(dual.constData()),
       top = cd->GetArray((topPrefix + dual).constData());
  if (!base || !top)
    return;
  auto camera = scene->GetActiveCamera();
  auto colors = cd->GetArray(faceName);
  if (!colors || colors->GetNumberOfTuples() != base->GetNumberOfTuples() ||
      colors->GetNumberOfComponents() != base->GetNumberOfComponents()) {
    auto array = vtkSmartPointer<vtkDataArray>::Take(base->NewInstance());
    array->DeepCopy(base);
    array->SetName(faceName);
    cd->AddArray(array);
    colors = array;
  }
  if (colors->GetMTime() < std::max({camera->GetMTime(), grid->GetMTime(),
                                     base->GetMTime(), top->GetMTime()}) ||
      QByteArray(mapper->GetArrayName()) != faceName) {
    for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
      auto cell = grid->GetCell(i);
      double normal[3] = {}, eye[3];
      if (cell->GetCellDimension() == 2)
        vtkPolygon::ComputeNormal(cell->GetPoints(), normal);
      if (camera->GetParallelProjection())
        camera->GetViewPlaneNormal(eye);
      else
        vtkMath::Subtract(camera->GetPosition(),
                          grid->GetPoint(cell->GetPointId(0)), eye);
      colors->SetTuple(i, i, vtkMath::Dot(normal, eye) > 0 ? top : base);
    }
    colors->Modified();
    mapper->SelectColorArray(faceName);
  }
}
} // namespace gmp
#endif

#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeViewports.h"
namespace gmp {
void CaeViewports::sectionPoints() {
  if (sectionDialog && sectionDialog->isVisible()) {
    sectionDialog->raise();
    return;
  }
  auto v = w->viewer_;
  auto reader = CaeElementReader::SafeDownCast(v->reader_);
  if (!reader || !reader->sections || w->cae_xy_->plotting()) {
    w->statusBar()->showMessage("请先打开含壳截面点输出的数据库。", 4000);
    return;
  }
  auto &state = *reader->sections;
  auto d = new QDialog(w);
  sectionDialog = d;
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setWindowTitle("截面点");
  d->setObjectName("sectionPointDialog");
  auto layout = new QVBoxLayout(d);
  auto form = new QFormLayout;
  layout->addLayout(form);
  auto method = new QRadioButton("类别");
  method->setChecked(true);
  form->addRow("选择方法", method);
  auto locations = new QHBoxLayout;
  auto modes = new QButtonGroup(d);
  modes->addButton(new QRadioButton("底部"), CaeSectionState::Bottom);
  modes->addButton(new QRadioButton("顶部"), CaeSectionState::Top);
  modes->addButton(new QRadioButton("顶部和底部"), CaeSectionState::Both);
  for (auto button : modes->buttons()) {
    button->setObjectName("sectionMode" + QString::number(modes->id(button)));
    locations->addWidget(button);
  }
  modes->button(state.selected.mode)->setChecked(true);
  form->addRow("活动位置", locations);
  auto categories = state.categories;
  auto table = new QTableWidget(categories.size(), 3);
  table->setObjectName("sectionCategories");
  table->setHorizontalHeaderLabels({"类别", "底部位置", "顶部位置"});
  table->verticalHeader()->hide();
  table->setSelectionMode(QAbstractItemView::ExtendedSelection);
  table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  layout->addWidget(table);
  auto points = [categories](int row) {
    return categories.at(row).toObject()["points"].toArray();
  };
  auto fill = [](QTableWidgetItem *cell, QJsonObject pt) {
    cell->setData(Qt::UserRole, pt["id"].toInt());
    cell->setData(Qt::UserRole + 1, pt["label"].toString());
    cell->setText(QString("%1 · %2")
                      .arg(pt["number"].toInt())
                      .arg(pt["label"].toString()));
    cell->setToolTip(cell->text());
  };
  for (int row = 0; row < table->rowCount(); ++row) {
    auto title =
        new QTableWidgetItem(categories.at(row).toObject()["name"].toString());
    title->setFlags(Qt::ItemIsEnabled);
    title->setToolTip(title->text());
    table->setItem(row, 0, title);
    for (int col : {1, 2}) {
      auto cell = new QTableWidgetItem;
      table->setItem(row, col, cell);
      auto &ids = col == 1 ? state.selected.lower : state.selected.upper;
      for (auto value : points(row)) {
        auto pt = value.toObject();
        if (ids.contains(pt["id"].toInt()))
          fill(cell, pt);
      }
    }
  }
  layout->addWidget(new QLabel("横截面中可用的截面点"));
  auto list = new QListWidget;
  list->setObjectName("sectionAvailable");
  layout->addWidget(list);
  auto available = [=] {
    QSignalBlocker hold(list);
    list->clear();
    auto cells = table->selectedItems();
    if (cells.isEmpty())
      return;
    QStringList labels;
    QString common = cells.first()->data(Qt::UserRole + 1).toString();
    for (auto cell : cells) {
      QStringList saved;
      for (auto value : points(cell->row()))
        saved << value.toObject()["label"].toString();
      if (cell == cells.first())
        labels = saved;
      else
        labels.removeIf([&](auto text) { return !saved.contains(text); });
      if (common != cell->data(Qt::UserRole + 1).toString())
        common.clear();
    }
    list->addItems(labels);
    if (!common.isEmpty())
      list->setCurrentRow(labels.indexOf(common));
  };
  connect(table, &QTableWidget::itemSelectionChanged, d, available);
  connect(list, &QListWidget::currentTextChanged, d, [=](const QString &name) {
    for (auto cell : table->selectedItems())
      for (auto value : points(cell->row())) {
        auto pt = value.toObject();
        if (pt["label"].toString() == name) {
          fill(cell, pt);
          break;
        }
      }
  });
  auto update = [=](int mode) {
    {
      QSignalBlocker hold(table);
      table->clearSelection();
      for (int row = 0; row < table->rowCount(); ++row)
        for (int col : {1, 2})
          table->item(row, col)->setFlags(
              mode == CaeSectionState::Both || mode == col - 1
                  ? Qt::ItemIsSelectable | Qt::ItemIsEnabled
                  : Qt::NoItemFlags);
      table->setCurrentCell(0, mode == CaeSectionState::Top ? 2 : 1,
                            QItemSelectionModel::ClearAndSelect);
    }
    available();
  };
  connect(modes, &QButtonGroup::idClicked, d, update);
  update(modes->checkedId());
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply |
                           QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  auto apply = buttons->button(QDialogButtonBox::Apply);
  apply->setObjectName("sectionApply");
  apply->setText("应用");
  buttons->button(QDialogButtonBox::Ok)->setText("确定");
  buttons->button(QDialogButtonBox::Ok)->setObjectName("sectionOK");
  buttons->button(QDialogButtonBox::Cancel)->setText("取消");
  buttons->button(QDialogButtonBox::Cancel)->setObjectName("sectionCancel");
  auto commit = [=] {
    if (w->viewer_ != v || v->reader_ != reader) {
      d->reject();
      return;
    }
    CaeSectionState::Selection next;
    next.mode = CaeSectionState::Mode(modes->checkedId());
    for (int row = 0; row < table->rowCount(); ++row) {
      next.lower.insert(table->item(row, 1)->data(Qt::UserRole).toInt());
      next.upper.insert(table->item(row, 2)->data(Qt::UserRole).toInt());
    }
    reader->sections->selected = next;
    reader->Modified();
    v->refresh_time_only();
    if (symbolSpecs.value(v).plots)
      drawSymbols(v);
    if (reader->sections->missing)
      w->statusBar()->showMessage("当前帧没有所选截面点的场输出。", 4000);
    v->render_window_->Render();
  };
  connect(apply, &QPushButton::clicked, d, commit);
  connect(buttons, &QDialogButtonBox::accepted, d, [=] {
    commit();
    d->accept();
  });
  connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::reject);
  connect(v, &VtkViewer::viewportSourceChanging, d, &QDialog::reject);
  connect(v, &QObject::destroyed, d, &QDialog::reject);
  connect(w->module_tabs_, &QTabBar::currentChanged, d, &QDialog::reject);
  d->resize(492, 395);
  d->move(w->mapToGlobal(QPoint(12, 140)));
  d->show();
}
} // namespace gmp
#endif
