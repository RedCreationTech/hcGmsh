#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeComplexField.h"
#include "CaeElementReader.h"
#include "CaeViewports.h"
#include <algorithm>
#include <vtkCell.h>
#include <vtkCellData.h>
#include <vtkDoubleArray.h>
#include <vtkExodusIIReader.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkUnstructuredGrid.h>

namespace gmp {
// The ODB bridge records explicit integration point axes, in solver order.
// Shape functions move each origin independently, even for interior elements.
bool CaeViewports::materialData(VtkViewer *v, vtkPolyData *out,
                                bool reference) {
  auto warn = [&](QString reason) {
    if (v == w->viewer_)
      w->statusBar()->showMessage(reason, 5000);
    return false;
  };
  auto db = odbFiles.value(v->current_file());
  if (!db || !v->reader_)
    return false;
  const auto range = db->elements["material_offsets"]
                         .toArray()
                         .at(v->current_time_step_index())
                         .toArray();
  qint64 start = range.at(0).toInteger(), end = range.at(1).toInteger();
  if (start == end)
    return warn(
        "当前帧没有可用的积分点材料方向。请检查单元类型、截面点和方向输出。");
  QFile file(db->directory.filePath("fields.orient"));
  const bool layered = db->elements["section_axes"].toBool();
  const int stride = layered ? 64 : 60;
  if (!file.open(QIODevice::ReadOnly) || start < 0 || end < start ||
      (end - start) % stride || end > file.size() || !file.seek(start))
    return warn("积分点方向记录不完整。");
  auto blocks =
      vtkMultiBlockDataSet::SafeDownCast(v->reader_->GetOutput()->GetBlock(0));
  if (!blocks)
    return false;
  const auto spec = symbolSpecs.value(v);
  const bool deformed = spec.plots & MaterialD;
  auto geom = ComplexGeometry::SafeDownCast(v->geom_);
  history::NumericForm numeric;
  if (geom)
    numeric = geom->form;
  double scale = v->deform_scale_->value();
  if (scaled.contains(v)) {
    if (harmonic)
      numeric = {history::NumericForm::AtAngle,
                 sequence.angle(movieOptions.fullCycle)};
    else
      scale *= sequence.factor(movieOptions.fullCycle);
  }
  if (numeric.mode == history::NumericForm::Phase)
    numeric.mode = history::NumericForm::Real;
  const bool relative =
      geom && geom->relativeShape() && v->deform_vector_->currentData() == "U";
  auto reader = CaeElementReader::SafeDownCast(v->reader_);
  if (!reader)
    return false;
  struct Grid {
    vtkUnstructuredGrid *grid = nullptr;
    vtkDataArray *u = nullptr, *re = nullptr, *im = nullptr;
    const CaeElementReader::Indices *subset = nullptr;
  };
  std::vector<Grid> visible(blocks->GetNumberOfBlocks());
  for (unsigned b = 0; b < blocks->GetNumberOfBlocks(); ++b) {
    auto &g = visible[b];
    g.grid = vtkUnstructuredGrid::SafeDownCast(blocks->GetBlock(b));
    if (!g.grid)
      continue;
    auto it = reader->cellRows().find(b + 1);
    if (it != reader->cellRows().end())
      g.subset = &it->second;
    if (!deformed)
      continue;
    auto get = [&](QString suffix) {
      auto key = v->deform_vector_->currentData().toString() + suffix;
      auto a = g.grid->GetPointData()->GetArray(key.toUtf8().constData());
      return a && a->GetNumberOfComponents() == 3 &&
                     a->GetNumberOfTuples() == g.grid->GetNumberOfPoints()
                 ? a
                 : nullptr;
    };
    g.u = get("");
    g.re = get(".real");
    g.im = get(".imag");
    if (!g.u && !(g.re && g.im))
      return warn("当前帧缺少变形变量。");
  }
  vtkNew<vtkPoints> points;
  points->SetDataTypeToDouble();
  vtkNew<vtkDoubleArray> vectors, axis, identity;
  vectors->SetName("MaterialDirection");
  vectors->SetNumberOfComponents(3);
  axis->SetName("MaterialAxis");
  identity->SetName("MaterialPoint");
  identity->SetNumberOfComponents(4);
  QDataStream stream(&file);
  stream.setFloatingPointPrecision(QDataStream::SinglePrecision);
  std::vector<double> weights;
  for (qint64 pos = start; pos < end; pos += stride) {
    quint32 layer = 0;
    if (layered)
      stream >> layer;
    quint32 b, row, ip;
    stream >> b >> row >> ip;
    double natural[3];
    tensor::Basis basis;
    for (auto &x : natural)
      stream >> x;
    for (auto &a : basis)
      for (auto &x : a)
        stream >> x;
    if (stream.status() != QDataStream::Ok || !b || b > visible.size())
      return warn("积分点方向记录损坏。");
    auto &g = visible[b - 1];
    if (!g.grid)
      continue;
    vtkIdType cellId = row;
    if (g.subset) {
      auto it = std::lower_bound(g.subset->begin(), g.subset->end(), row);
      if (it == g.subset->end() || *it != row)
        continue;
      cellId = it - g.subset->begin();
    }
    if (cellId >= g.grid->GetNumberOfCells())
      continue;
    if (layer &&
        (!reader->sections || !reader->sections->materialPoint(
                                  g.grid->GetCellData(), cellId, layer)))
      continue;
    // Sample a whole triad and both shapes together, independent of filtering.
    quint32 hash = (b * 73856093u) ^ (row * 19349663u) ^ (ip * 83492791u);
    if (hash % 100 >= unsigned(spec.material.arrows.density))
      continue;
    auto cell = g.grid->GetCell(cellId);
    weights.resize(cell->GetNumberOfPoints());
    int sub = 0;
    double p[3], delta[3] = {};
    cell->EvaluateLocation(sub, natural, p, weights.data());
    if (deformed) {
      for (int j = 0; j < cell->GetNumberOfPoints(); ++j) {
        auto node = cell->GetPointId(j);
        for (int k = 0; k < 3; ++k)
          delta[k] +=
              weights[j] * (g.u ? g.u->GetComponent(node, k)
                                : numeric.value({g.re->GetComponent(node, k),
                                                 g.im->GetComponent(node, k)}));
      }
      if (relative)
        geom->correction->displacement(p, delta);
    }
    for (bool warp : {false, true}) {
      if (!(spec.plots & (warp ? MaterialD : MaterialU)))
        continue;
      double origin[3];
      for (int k = 0; k < 3; ++k)
        origin[k] =
            p[k] + (warp ? scale * delta[k]
                    : reference && spec.super.offset
                        ? spec.super.delta[spec.super.offset == 1 ? 0 : k]
                        : 0.);
      for (int k = 0; k < 3; ++k)
        if (spec.material.shown[k]) {
          auto direction = basis[k];
          if (warp && relative)
            geom->correction->rotate(direction.data());
          points->InsertNextPoint(origin);
          vectors->InsertNextTuple(direction.data());
          axis->InsertNextValue(k + 1);
          identity->InsertNextTuple4(b, row, ip, warp);
        }
    }
  }
  if (range.at(2).toInt())
    warn("部分积分点的材料方向缺失、重复或暂不支持，已略过。");
  out->Initialize();
  out->SetPoints(points);
  out->GetPointData()->AddArray(vectors);
  out->GetPointData()->AddArray(axis);
  out->GetPointData()->AddArray(identity);
  return points->GetNumberOfPoints() > 0;
}

void CaeViewports::materialOptions() {
  if (materialDialog && materialDialog->isVisible()) {
    materialDialog->raise();
    return;
  }
  auto v = w->viewer_;
  if (!odbFiles.contains(v->current_file()) || w->cae_xy_->plotting()) {
    w->statusBar()->showMessage("请先打开包含材料方向的输出数据库。", 4000);
    return;
  }
  auto d = new QDialog(w);
  materialDialog = d;
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setWindowTitle("材料方向绘图选项");
  const auto material = symbolSpecs.value(v).material;
  auto layout = new QVBoxLayout(d);
  auto group = new QGroupBox("材料方向三轴");
  layout->addWidget(group);
  auto form = new QFormLayout(group);
  std::array<QCheckBox *, 3> visible;
  std::array<QPushButton *, 3> colors;
  for (int k = 0; k < 3; ++k) {
    const auto key = "materialAxis" + QString::number(k + 1);
    auto toggle = visible[k] = new QCheckBox(QString("%1 轴").arg(k + 1));
    toggle->setObjectName(key);
    toggle->setChecked(material.shown[k]);
    auto swatch = colors[k] = new QPushButton;
    swatch->setObjectName(key + "Color");
    auto paint = [swatch](QColor c) {
      swatch->setProperty("color", c);
      swatch->setStyleSheet(
          QString("background:%1;border:1px solid #566471; min-height:20px;")
              .arg(c.name()));
    };
    paint(material.colors[k]);
    swatch->setEnabled(toggle->isChecked());
    connect(toggle, &QCheckBox::toggled, swatch, &QWidget::setEnabled);
    connect(swatch, &QPushButton::clicked, d, [=] {
      auto picker =
          new QColorDialog(swatch->property("color").value<QColor>(), d);
      picker->setOption(QColorDialog::DontUseNativeDialog);
      picker->setAttribute(Qt::WA_DeleteOnClose);
      picker->setObjectName(key + "Picker");
      connect(picker, &QColorDialog::colorSelected, swatch, paint);
      picker->open();
    });
    form->addRow(toggle, swatch);
  }
  auto slider = [&](QString label, QString key, int low, int high, int value) {
    auto row = new QHBoxLayout;
    auto bar = new QSlider(Qt::Horizontal);
    bar->setObjectName(key);
    bar->setRange(low, high);
    bar->setValue(value);
    auto number = new QSpinBox;
    number->setRange(low, high);
    number->setValue(value);
    connect(bar, &QSlider::valueChanged, number, &QSpinBox::setValue);
    connect(number, &QSpinBox::valueChanged, bar, &QSlider::setValue);
    row->addWidget(bar);
    row->addWidget(number);
    form->addRow(label, row);
    return bar;
  };
  auto combo = [&](QString label, QString key, QStringList values, int value) {
    auto box = new QComboBox;
    box->setObjectName(key);
    box->addItems(values);
    box->setCurrentIndex(value);
    form->addRow(label, box);
    return box;
  };
  auto style = material.arrows;
  auto size = slider("尺寸", "materialSize", 0, 30, style.size);
  auto basis =
      combo("基准", "materialBasis", {"模型尺寸", "屏幕尺寸"}, style.screen);
  auto width = combo("粗细", "materialWidth", {"极细", "细", "中", "粗"},
                     style.thickness);
  auto head = combo("箭头", "materialHead", {"无", "线框", "填充"}, style.head);
  auto density =
      slider("符号密度 (%)", "materialDensity", 1, 100, style.density);
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply |
                           QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  auto apply = buttons->button(QDialogButtonBox::Apply);
  apply->setText("应用");
  apply->setObjectName("materialApply");
  buttons->button(QDialogButtonBox::Ok)->setText("确定");
  buttons->button(QDialogButtonBox::Ok)->setObjectName("materialOK");
  buttons->button(QDialogButtonBox::Cancel)->setText("取消");
  buttons->button(QDialogButtonBox::Cancel)->setObjectName("materialCancel");
  auto commit = [=] {
    MaterialStyle next;
    for (int k = 0; k < 3; ++k) {
      next.shown[k] = visible[k]->isChecked();
      next.colors[k] = colors[k]->property("color").value<QColor>();
    }
    next.arrows.size = size->value();
    next.arrows.screen = basis->currentIndex() == 1;
    next.arrows.thickness = width->currentIndex();
    next.arrows.head = head->currentIndex();
    next.arrows.density = density->value();
    auto set = [&](VtkViewer *target) {
      auto spec = symbolSpecs.value(target);
      spec.material = next;
      restoreSymbols(target, spec);
    };
    set(v);
    if (sharePlotOptions)
      for (int id : peers.keys())
        if (linked(id) && peers[id].module == 11)
          set(peers[id].viewer);
  };
  connect(apply, &QPushButton::clicked, d, commit);
  connect(buttons, &QDialogButtonBox::accepted, d, [=] {
    commit();
    d->accept();
  });
  connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::reject);
  connect(w->module_tabs_, &QTabBar::currentChanged, d, &QDialog::reject);
  d->resize(360, 350);
  d->show();
}
} // namespace gmp
#endif
