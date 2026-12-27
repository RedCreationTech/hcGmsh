#ifdef GMP_ENABLE_VTK_VIEWER
#include "CaeElementReader.h"
#include <QColor>
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <vtkBillboardTextActor3D.h>
#include <vtkCamera.h>
#include <vtkCommand.h>
#include <vtkDataSetMapper.h>
#include <vtkDoubleArray.h>
#include <vtkLookupTable.h>
#include <vtkMath.h>
#include <vtkPolygon.h>
#include <vtkRenderer.h>
#include <vtkScalarBarActor.h>
#include <vtkTextProperty.h>

namespace gmp {
namespace {
constexpr auto topPrefix = "__gmp_section_top_";
constexpr auto faceName = "__gmp_section_faces";
} // namespace
namespace {
const QStringList positionKeys = {"ip", "centroid", "node"};
constexpr auto plyName = "__gmp_section_ply";
} // namespace
bool CaeSectionState::selectPrimary(QByteArray name, int component) {
  if (primary == name && primaryComponent == component)
    return false;
  primary = name;
  primaryComponent = component;
  return selected.mode == Envelope;
}
bool CaeSectionState::available(const QByteArray &name, int position) const {
  if (position < 0 || position >= positionKeys.size() || name.isEmpty())
    return false;
  for (auto frame : frames)
    for (auto field : frame.toArray()) {
      auto record = field.toObject();
      auto range = record[positionKeys[position]].toArray();
      if (range.at(1).toInteger() <= range.at(0).toInteger())
        continue;
      for (auto column : record["arrays"].toArray())
        if (column.toArray().at(0).toString().toUtf8() == name)
          return true;
    }
  return false;
}
bool CaeSectionState::materialPoint(vtkCellData *data, long long row,
                                    int layer) const {
  if (!envelopeActive)
    return selected.active(layer);
  auto critical = data->GetArray(criticalName);
  return critical && int(critical->GetComponent(row, 0)) == layer;
}

// The converter stores the signed component tuple, in its original basis.
// A winning section point belongs to just one block/row. Equal scores choose
// the lower point number then the lower IP/node label, regardless of I/O order.
bool CaeSectionState::evaluate(vtkMultiBlockDataSet *blocks,
                               const QJsonObject &record, int components,
                               int column, int width) {
  const auto position = selected.position;
  const bool centroid = position == Centroid;
  auto range = record[positionKeys[position]].toArray();
  const auto start = range.at(0).toInteger(), end = range.at(1).toInteger();
  QFile input(centroid ? path
                       : QFileInfo(path).dir().filePath("fields.envelope"));
  const int stride = (centroid ? 12 : 16) + 8 * components;
  if (!input.open(QIODevice::ReadOnly) || start < 0 || end < start ||
      end > input.size() || (end - start) % stride || !input.seek(start))
    return false;
  struct Output {
    vtkSmartPointer<vtkDoubleArray> critical;
    std::vector<vtkDataArray *> columns;
  };
  std::vector<Output> out(blocks->GetNumberOfBlocks());
  for (unsigned b = 0; b < out.size(); ++b) {
    auto g = vtkUnstructuredGrid::SafeDownCast(blocks->GetBlock(b));
    if (!g)
      continue;
    auto &dest = out[b];
    auto cd = g->GetCellData();
    for (auto entry : record["arrays"].toArray()) {
      auto col = entry.toArray();
      auto array = cd->GetArray(col.at(0).toString().toUtf8().constData());
      if (!array || array->GetNumberOfComponents() != col.at(1).toInt())
        return false;
      dest.columns.push_back(array);
    }
    auto id = dest.critical = vtkSmartPointer<vtkDoubleArray>::New();
    id->SetName(criticalName);
    id->SetNumberOfComponents(3);
    id->SetNumberOfTuples(g->GetNumberOfCells());
    id->Fill(0.);
    cd->AddArray(id);
  }
  QDataStream stream(&input);
  std::vector<double> tuple(components);
  for (qint64 offset = start; offset < end; offset += stride) {
    quint32 b, row, layer, sample = 0;
    stream >> b >> row >> layer;
    if (!centroid)
      stream >> sample;
    for (auto &x : tuple)
      stream >> x;
    if (stream.status() != QDataStream::Ok || !b || b > out.size() || !layer)
      return false;
    auto &dest = out[b - 1];
    auto id = dest.critical;
    if (!id)
      continue;
    if (row >= id->GetNumberOfTuples())
      return false;
    double value = tuple[column];
    if (width == 3)
      value =
          primaryComponent >= 0 && primaryComponent < 3
              ? tuple[column + primaryComponent]
              : std::hypot(tuple[column], tuple[column + 1], tuple[column + 2]);
    if (!std::isfinite(value))
      continue;
    const double score = selected.criterion == AbsMax    ? std::abs(value)
                         : selected.criterion == Minimum ? -value
                                                         : value;
    auto last = id->GetTuple(row);
    if (last[0] &&
        (score < last[2] ||
         (score == last[2] &&
          (layer > last[0] || (layer == last[0] && sample >= last[1])))))
      continue;
    id->SetTuple3(row, layer, sample, score);
    int first = 0;
    for (auto array : dest.columns) {
      array->SetTuple(row, tuple.data() + first);
      first += array->GetNumberOfComponents();
    }
  }
  return true;
}
QString CaeSectionState::ply(int id) const {
  static const QRegularExpression named(
      R"((?:^|,)[[:space:]]*Ply[[:space:]]*=[[:space:]]*([^,]+))",
      QRegularExpression::CaseInsensitiveOption);
  for (auto category : categories) {
    auto c = category.toObject();
    for (auto point : c["points"].toArray()) {
      auto p = point.toObject();
      if (p["id"].toInt() != id)
        continue;
      auto match = named.match(p["label"].toString());
      if (match.hasMatch())
        return match.captured(1).trimmed();
      return c["name"].toString() + " / SP " +
             QString::number(p["number"].toInt());
    }
  }
  return {};
}
void CaeSectionState::clearLabels() {
  if (scene)
    for (auto &a : labels)
      scene->RemoveActor(a);
  labels.clear();
}

void CaeSectionState::decorate(vtkScalarBarActor *bar) {
  clearLabels();
  if (!scene || !mapper || !envelopeActive || (!showPlies && !colorPlies) ||
      !bar || !mapper->GetScalarVisibility())
    return;
  auto grid = mapper->GetInput();
  if (!grid)
    return;
  auto cd = grid->GetCellData();
  auto ids = cd->GetArray(criticalName);
  if (!ids)
    return;
  // Palette order is stable across frames and display groups. Section points
  // within one named ply share a colour. Unavailable samples have no label.
  QMap<int, int> codes;
  QStringList names;
  for (auto category : categories)
    for (auto point : category.toObject()["points"].toArray()) {
      int id = point.toObject()["id"].toInt();
      auto name = ply(id);
      if (!names.contains(name))
        names << name;
      codes.insert(id, names.indexOf(name));
    }
  vtkNew<vtkDoubleArray> index;
  index->SetName(plyName);
  index->SetNumberOfTuples(grid->GetNumberOfCells());
  index->Fill(std::numeric_limits<double>::quiet_NaN());
  for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
    int id = int(ids->GetComponent(i, 0));
    if (!codes.contains(id))
      continue;
    int code = codes[id];
    index->SetValue(i, code);
    if (!showPlies)
      continue;
    auto label = vtkSmartPointer<vtkBillboardTextActor3D>::New();
    auto cell = grid->GetCell(i);
    auto n = cell->GetNumberOfPoints();
    if (!n)
      continue;
    double center[3] = {};
    for (int k = 0; k < n; ++k) {
      double p[3];
      cell->GetPoints()->GetPoint(k, p);
      for (int j = 0; j < 3; ++j)
        center[j] += p[j] / n;
    }
    label->SetPosition(center);
    label->SetInput(names.at(code).toUtf8().constData());
    label->PickableOff();
    auto prop = label->GetTextProperty();
    prop->SetJustificationToCentered();
    prop->SetVerticalJustificationToCentered();
    prop->SetFontSize(16);
    prop->SetBackgroundColor(.06, .09, .14);
    prop->SetBackgroundOpacity(.78);
    scene->AddActor(label);
    labels.push_back(label);
  }
  if (!colorPlies || names.isEmpty())
    return;
  cd->AddArray(index);
  vtkNew<vtkLookupTable> colors;
  colors->SetNumberOfTableValues(names.size());
  colors->IndexedLookupOn();
  colors->Build();
  for (int i = 0; i < names.size(); ++i) {
    const auto color = QColor::fromHsv((196 + 137 * i) % 360, 188, 227);
    colors->SetTableValue(i, color.redF(), color.greenF(), color.blueF());
    colors->SetAnnotation(vtkVariant(double(i)), names[i].toStdString());
  }
  mapper->SelectColorArray(plyName);
  mapper->SetArrayComponent(0);
  mapper->SetLookupTable(colors);
  // VTK draws categorical annotations outside the bar, even when numeric
  // ticks are set to precede it. Reserve room for the longest visible name.
  if (bar->GetPosition()[0] > .5 && scene->GetSize()[0] > 0) {
    QFont font;
    font.setPixelSize(bar->GetAnnotationTextProperty()->GetFontSize());
    QFontMetrics metrics(font);
    int widest = 0;
    for (const auto &name : names)
      widest = std::max(widest, metrics.horizontalAdvance(name));
    // QFontMetrics reports logical pixels. VTK uses the device framebuffer.
    const double pixels = qGuiApp->devicePixelRatio() * (widest + 34);
    const double room = std::clamp(pixels / scene->GetSize()[0], .085, .4);
    bar->SetPosition(1. - bar->GetWidth() - room, bar->GetPosition()[1]);
  }
  bar->SetLookupTable(colors);
  bar->SetTitle(missing ? "Ply / No data" : "Ply");
}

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
  clearLabels();
  if (scene && observer)
    scene->RemoveObserver(observer);
}

bool CaeSectionState::populate(vtkMultiBlockDataSet *blocks, int frame) {
  envelopeActive = false;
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
    int components = 0, column = -1, primaryWidth = 0;
    for (auto entry : record["arrays"].toArray()) {
      auto a = entry.toArray();
      auto key = a.at(0).toString().toUtf8();
      int width = a.at(1).toInt();
      if (width != 1 && width != 3)
        return false;
      if (key == primary) {
        column = components;
        primaryWidth = width;
      }
      columns.push_back({key, width});
      components += width;
      fields.insert(key);
    }
    const bool envelope =
        selected.mode == Envelope && column >= 0 && record.contains("centroid");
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
      if (!envelope && selected.active(layer))
        write(block.lower);
      if (both && selected.upper.contains(layer))
        write(block.upper);
    }
    if (envelope) {
      envelopeActive = true;
      if (!evaluate(blocks, record, components, column, primaryWidth))
        return false;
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
  if (envelopeActive && name == primary) {
    missing = !valid(range);
    static const QStringList criteria = {"Abs Max", "Max", "Min"},
                             positions = {"IP", "Centroid", "Element Nodal"};
    return "\n" + criteria.at(selected.criterion) + " / " +
           positions.at(selected.position) + (missing ? "\nNo data" : "");
  }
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
  if (mapper)
    for (auto &label : labels)
      label->SetVisibility(mapper->GetScalarVisibility());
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
void CaeViewports::contourOptions() {
  if (contourDialog && contourDialog->isVisible()) {
    contourDialog->raise();
    return;
  }
  auto v = w->viewer_;
  auto reader = CaeElementReader::SafeDownCast(v->reader_);
  if (!reader || !reader->sections || w->cae_xy_->plotting()) {
    w->statusBar()->showMessage("请先打开包含壳截面点的场输出。", 4000);
    return;
  }
  auto d = new QDialog(w);
  d->setWindowTitle("云图选项");
  d->setAttribute(Qt::WA_DeleteOnClose);
  contourDialog = d;
  auto layout = new QVBoxLayout(d);
  auto tabs = new QTabWidget;
  auto other = new QWidget;
  tabs->addTab(other, "其他");
  layout->addWidget(tabs);
  auto page = new QVBoxLayout(other);
  auto group = new QGroupBox("复合铺层包络");
  page->addWidget(group);
  auto choices = new QVBoxLayout(group);
  auto labels = new QCheckBox("显示符合判据的铺层标签");
  auto colors = new QCheckBox("按符合判据的铺层着色");
  labels->setObjectName("criticalPlyLabels");
  colors->setObjectName("criticalPlyColors");
  labels->setChecked(reader->sections->showPlies);
  colors->setChecked(reader->sections->colorPlies);
  choices->addWidget(labels);
  choices->addWidget(colors);
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply |
                           QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  auto apply = buttons->button(QDialogButtonBox::Apply);
  apply->setObjectName("plyApply");
  apply->setText("应用");
  buttons->button(QDialogButtonBox::Ok)->setText("确定");
  buttons->button(QDialogButtonBox::Ok)->setObjectName("plyOK");
  buttons->button(QDialogButtonBox::Cancel)->setText("取消");
  buttons->button(QDialogButtonBox::Cancel)->setObjectName("plyCancel");
  auto commit = [=] {
    if (w->viewer_ != v || v->reader_ != reader) {
      d->reject();
      return;
    }
    reader->sections->showPlies = labels->isChecked();
    reader->sections->colorPlies = colors->isChecked();
    v->on_array_changed(v->array_combo_->currentIndex());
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
  d->move(w->mapToGlobal(QPoint(12, 140)));
  d->show();
}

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
  auto envelope = new QRadioButton("包络");
  modes->addButton(envelope, CaeSectionState::Envelope);
  for (auto button : modes->buttons()) {
    button->setObjectName("sectionMode" + QString::number(modes->id(button)));
    locations->addWidget(button);
  }
  modes->button(state.selected.mode)->setChecked(true);
  form->addRow("活动位置", locations);
  auto panel = new QWidget;
  auto settings = new QFormLayout(panel);
  auto criterion = new QComboBox;
  criterion->setObjectName("sectionCriterion");
  criterion->addItems({"绝对值最大", "最大", "最小"});
  criterion->setCurrentIndex(state.selected.criterion);
  settings->addRow("判据", criterion);
  auto position = new QComboBox;
  position->setObjectName("sectionPosition");
  position->addItems({"积分点", "形心", "单元节点"});
  auto refreshPosition = [=] {
    if (v->reader_ != reader)
      return;
    auto key = v->array_combo_->currentData().toString();
    int first = -1;
    int current = position->currentIndex();
    auto items = qobject_cast<QStandardItemModel *>(position->model());
    for (int i = 0; i < position->count(); ++i) {
      const bool enabled = key.startsWith("C:") &&
                           reader->sections->available(key.mid(2).toUtf8(), i);
      items->item(i)->setEnabled(enabled);
      if (enabled && first < 0)
        first = i;
    }
    envelope->setEnabled(first >= 0);
    envelope->setToolTip(first < 0
                             ? QString("请先选择具有截面点输出的实数单元场。")
                             : QString());
    if (current < 0 || !items->item(current)->isEnabled())
      position->setCurrentIndex(first);
    if (first < 0 && envelope->isChecked())
      modes->button(CaeSectionState::Bottom)->click();
  };
  position->setCurrentIndex(state.selected.position);
  refreshPosition();
  connect(v->array_combo_, &QComboBox::currentIndexChanged, d, refreshPosition);
  settings->addRow("位置", position);
  layout->addWidget(panel);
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
  auto caption = new QLabel("横截面中可用的截面点");
  layout->addWidget(caption);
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
    bool active = mode == CaeSectionState::Envelope;
    panel->setVisible(active);
    table->setVisible(!active);
    caption->setVisible(!active);
    list->setVisible(!active);
    if (d->isVisible()) {
      layout->activate();
      d->resize(d->width(), active ? d->minimumSizeHint().height() : 395);
    }
    if (active)
      return;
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
    if (next.mode == CaeSectionState::Envelope &&
        position->currentIndex() < 0) {
      w->statusBar()->showMessage("请按当前的场输出重新选择包络位置。", 4000);
      return;
    }
    next.criterion = CaeSectionState::Criterion(criterion->currentIndex());
    next.position = position->currentIndex() < 0
                        ? CaeSectionState::Integration
                        : CaeSectionState::Position(position->currentIndex());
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
  d->resize(492, envelope->isChecked() ? d->minimumSizeHint().height() : 395);
  d->move(w->mapToGlobal(QPoint(12, 140)));
  d->show();
}
} // namespace gmp
#endif
