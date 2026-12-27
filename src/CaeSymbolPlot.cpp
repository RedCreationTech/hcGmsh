#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeComplexField.h"
#include "CaeViewports.h"
#include "gmp/ResultViewport.h"
#include <cmath>
#include <vtkActor.h>
#include <vtkActor2D.h>
#include <vtkArrowSource.h>
#include <vtkBitArray.h>
#include <vtkCellArray.h>
#include <vtkCommand.h>
#include <vtkDataSetMapper.h>
#include <vtkDoubleArray.h>
#include <vtkExodusIIReader.h>
#include <vtkGlyph3DMapper.h>
#include <vtkImageData.h>
#include <vtkImageMapper.h>
#include <vtkLookupTable.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkPlane.h>
#include <vtkPlaneCollection.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkProperty.h>
#include <vtkScalarBarActor.h>
#include <vtkStringArray.h>
#include <vtkTextProperty.h>

namespace gmp {
// The actor belongs to the viewport, independently of the lifetime of the
// field-output editor. Never replace a solver array with a display component.
struct CaeViewports::SymbolLayer {
  vtkNew<vtkGlyph3DMapper> glyph;
  vtkNew<vtkActor> actor;
  vtkNew<vtkPolyData> data;
  vtkNew<vtkDoubleArray> arrows, values;
  vtkNew<vtkLookupTable> colors;
  vtkNew<vtkScalarBarActor> legend;
  vtkNew<vtkArrowSource> solid, inverted;
  vtkNew<vtkPolyData> wire, inward;
  vtkNew<vtkDoubleArray> lengths;
  vtkNew<vtkBitArray> mask;
  vtkWeakPointer<vtkRenderer> renderer;
  unsigned long observer = 0;
  double fraction = 0.;
  // One transparent Qt text layer per viewport, not one VTK actor per arrow.
  // Reproject after camera changes, including screen-relative symbol scaling.
  vtkNew<vtkActor2D> textActor;
  vtkNew<vtkImageMapper> textMapper;
  vtkNew<vtkImageData> image;
  vtkNew<vtkStringArray> strings;
  QPointer<QWidget> widget;
  QFont font;
  QColor ink;
  vtkMTimeType lastCamera = 0;
  void paintLabels() {
    if (!textActor->GetVisibility())
      return;
    auto camera = renderer->GetActiveCamera();
    const int *size = renderer->GetSize();
    if (!size[0] || !size[1])
      return;
    if (lastCamera == camera->GetMTime() &&
        image->GetDimensions()[0] == size[0] &&
        image->GetDimensions()[1] == size[1])
      return;
    lastCamera = camera->GetMTime();
    image->SetDimensions(size[0], size[1], 1);
    image->AllocateScalars(VTK_UNSIGNED_CHAR, 4);
    QImage canvas(static_cast<uchar *>(image->GetScalarPointer()), size[0],
                  size[1], QImage::Format_RGBA8888);
    canvas.fill(Qt::transparent);
    QPainter painter(&canvas);
    auto scaledFont = font;
    if (widget && widget->width() > 0)
      scaledFont.setPixelSize(
          std::max(1, qRound(double(QFontInfo(font).pixelSize()) * size[0] /
                             widget->width())));
    painter.setFont(scaledFont);
    auto metrics = painter.fontMetrics();
    auto project = [&](double p[3]) {
      renderer->SetWorldPoint(p[0], p[1], p[2], 1.);
      renderer->WorldToDisplay();
      auto pt = renderer->GetDisplayPoint();
      return QPointF(pt[0] - renderer->GetOrigin()[0],
                     pt[1] - renderer->GetOrigin()[1]);
    };
    // A coarse occupancy grid keeps placement bounded on dense models.
    const int cell = std::max(1, metrics.height() / 2);
    const int columns = size[0] / cell + 1;
    QBitArray occupied(columns * (size[1] / cell + 1));
    auto reserve = [&](QRect area) {
      if (!canvas.rect().contains(area))
        return false;
      for (bool mark : {false, true})
        for (int y = area.top() / cell; y <= area.bottom() / cell; ++y)
          for (int x = area.left() / cell; x <= area.right() / cell; ++x) {
            if (mark)
              occupied.setBit(y * columns + x);
            else if (occupied.testBit(y * columns + x))
              return false;
          }
      return true;
    };
    auto planes = glyph->GetClippingPlanes();
    for (vtkIdType i = 0; i < data->GetNumberOfPoints(); ++i) {
      if (!mask->GetValue(i))
        continue;
      double p[3], d[3];
      data->GetPoint(i, p);
      arrows->GetTuple(i, d);
      double norm = std::hypot(d[0], d[1], d[2]);
      if (!(norm > 0.))
        continue;
      auto start = project(p);
      for (int j = 0; j < 3; ++j)
        p[j] += glyph->GetScaleFactor() * lengths->GetValue(i) * (d[j] / norm);
      bool clipped = false;
      if (planes)
        for (int j = 0; j < planes->GetNumberOfItems(); ++j)
          if (planes->GetItem(j)->EvaluateFunction(p) < 0.)
            clipped = true;
      if (clipped)
        continue;
      auto end = project(p);
      auto depth = renderer->GetDisplayPoint()[2];
      if (depth < 0. || depth > 1. || !canvas.rect().contains(end.toPoint()))
        continue;
      auto label = QString::fromStdString(strings->GetValue(i));
      int width = metrics.horizontalAdvance(label);
      QPoint offset;
      for (int k = 0; k < 4; ++k) {
        bool left = (end.x() < start.x()) != bool(k & 2);
        bool below = (end.y() < start.y()) != bool(k & 1);
        QPoint candidate(left ? -width - 3 : 3,
                         below ? -metrics.ascent() - 1 : metrics.descent() + 1);
        if (!k)
          offset = candidate;
        if (reserve(
                QRect(end.toPoint() + candidate - QPoint(0, metrics.descent()),
                      QSize(width, metrics.height())))) {
          offset = candidate;
          break;
        }
      }
      double dx = offset.x(), dy = offset.y();
      painter.save();
      painter.translate(end);
      painter.scale(1, -1);
      painter.setPen(QColor(0, 0, 0, 180));
      painter.drawText(QPointF(dx + 1, 1 - dy), label);
      painter.setPen(ink);
      painter.drawText(QPointF(dx, -dy), label);
      painter.restore();
    }
    painter.end();
    image->Modified();
  }
  void refresh() {
    if (fraction > 0.)
      screenScale();
    paintLabels();
  }
  void screenScale() {
    auto camera = renderer->GetActiveCamera();
    double span = 2 * camera->GetParallelScale();
    if (!camera->GetParallelProjection())
      span = 2 * camera->GetDistance() *
             std::tan(qDegreesToRadians(camera->GetViewAngle() * .5));
    glyph->SetScaleFactor(span * fraction);
  }
  void basis(vtkRenderer *r, const SymbolStyle &style, double model,
             double peak) {
    const bool showText = style.labels && style.size > 0;
    textActor->SetVisibility(showText);
    strings->Initialize();
    if (showText) {
      lastCamera = 0;
      font = style.font;
      ink = style.textColor;
      for (vtkIdType i = 0; i < data->GetNumberOfPoints(); ++i)
        strings->InsertNextValue(
            mask->GetValue(i)
                ? style.number.text(values->GetValue(i)).toStdString()
                : std::string{});
      data->GetPointData()->AddArray(strings);
    } else {
      data->GetPointData()->RemoveArray("SymbolLabel");
      image->Initialize();
    }
    if (observer && !style.screen && !showText) {
      renderer->RemoveObserver(observer);
      observer = 0;
    }
    if (!observer && (style.screen || showText)) {
      renderer = r;
      observer = renderer->AddObserver(vtkCommand::StartEvent, this,
                                       &SymbolLayer::refresh);
    }
    const double ratio = peak > 0 ? .01 * style.size / peak : 0.;
    fraction = style.screen ? ratio : 0.;
    if (style.screen && fraction > 0.)
      screenScale();
    else
      glyph->SetScaleFactor(model * ratio);
  }
  ~SymbolLayer() {
    if (observer && renderer)
      renderer->RemoveObserver(observer);
  }
  int lastHead = -1, lastThickness = -1;
  void appearance(const SymbolStyle &style) {
    if (lastHead != style.head || lastThickness != style.thickness) {
      lastHead = style.head;
      lastThickness = style.thickness;
      if (style.head == 2) {
        solid->SetShaftRadius(.015 + .009 * style.thickness);
        inverted->SetShaftRadius(solid->GetShaftRadius());
        inverted->InvertOn();
        glyph->SetSourceConnection(0, solid->GetOutputPort());
        glyph->SetSourceConnection(1, inverted->GetOutputPort());
      } else {
        vtkNew<vtkPoints> nodes;
        vtkNew<vtkCellArray> lines;
        nodes->InsertNextPoint(0, 0, 0);
        nodes->InsertNextPoint(1, 0, 0);
        lines->InsertNextCell(2);
        lines->InsertCellPoint(0);
        lines->InsertCellPoint(1);
        if (style.head == 1)
          for (int d : {-1, 1})
            for (int axis : {0, 1}) {
              auto end = nodes->InsertNextPoint(.73, axis ? 0 : .095 * d,
                                                axis ? .095 * d : 0);
              lines->InsertNextCell(2);
              lines->InsertCellPoint(1);
              lines->InsertCellPoint(end);
            }
        wire->SetPoints(nodes);
        wire->SetLines(lines);
        vtkNew<vtkPoints> reversed;
        for (vtkIdType i = 0; i < nodes->GetNumberOfPoints(); ++i) {
          auto p = nodes->GetPoint(i);
          reversed->InsertNextPoint(1. - p[0], p[1], p[2]);
        }
        inward->SetPoints(reversed);
        inward->SetLines(lines);
        glyph->SetSourceData(0, wire);
        glyph->SetSourceData(1, inward);
        actor->GetProperty()->SetLineWidth(1. + style.thickness);
      }
    }
    glyph->SetScalarVisibility(!style.uniform);
    legend->SetVisibility(!style.uniform);
    actor->SetVisibility(style.size > 0);
    auto c = style.color;
    actor->GetProperty()->SetColor(c.redF(), c.greenF(), c.blueF());
    colors->SetNumberOfTableValues(style.intervals);
    colors->SetHueRange(style.spectrum == 1 ? 0. : .667,
                        style.spectrum == 1 ? .667 : 0.);
    double saturation = style.spectrum == 2 ? 0 : 1;
    colors->SetSaturationRange(saturation, saturation);
    colors->SetValueRange(style.spectrum == 2 ? .15 : 1., 1.);
    colors->Build();
  }
  SymbolLayer() {
    strings->SetName("SymbolLabel");
    textMapper->SetInputData(image);
    textMapper->SetColorWindow(255);
    textMapper->SetColorLevel(127.5);
    textActor->SetMapper(textMapper);
    textActor->PickableOff();
    textActor->VisibilityOff();
    mask->SetName("SymbolMask");
    glyph->SetMaskArray(mask->GetName());
    glyph->MaskingOn();
    lengths->SetName("SymbolLength");
    glyph->SetScaleModeToScaleByMagnitude();
    glyph->SetOrientationArray("SymbolDirection");
    glyph->SetScaleArray(lengths->GetName());
    glyph->SetScalarModeToUsePointFieldData();
    glyph->SelectColorArray("SymbolValue");
    glyph->SetColorModeToMapScalars();
    glyph->SetLookupTable(colors);
    glyph->UseLookupTableScalarRangeOn();
    glyph->SetInputData(data);
    arrows->SetName("SymbolDirection");
    arrows->SetNumberOfComponents(3);
    values->SetName("SymbolValue");
    colors->SetHueRange(.667, 0);
    colors->Build();
    actor->SetMapper(glyph);
    actor->PickableOff();
    legend->SetLookupTable(colors);
    // Keep a short title such as U1 from filling the entire bar when
    // toggling the extra RT or AT line.
    legend->SetUnconstrainedFontSize(1);
    legend->GetTitleTextProperty()->SetFontSize(14);
    legend->GetLabelTextProperty()->SetFontSize(12);
    legend->SetBarRatio(.26);
    legend->SetNumberOfLabels(5);
    legend->SetLabelFormat("%.3g");
    legend->SetPosition(.81, .16);
    legend->SetWidth(.17);
    legend->SetHeight(.66);
    legend->PickableOff();
  }
};
void CaeViewports::removeMaterial(VtkViewer *v) {
  if (auto old = materialLayers.take(v))
    v->renderer_->RemoveActor(old->actor);
}
void CaeViewports::drawMaterial(VtkViewer *v, bool referenceShape) {
  const auto spec = symbolSpecs.value(v);
  if (!(spec.plots & Materials)) {
    removeMaterial(v);
    return;
  }
  auto &ptr = materialLayers[v];
  if (!ptr) {
    ptr = std::make_shared<SymbolLayer>();
    v->renderer_->AddActor(ptr->actor);
  }
  auto &layer = *ptr;
  if (!materialData(v, layer.data, referenceShape)) {
    removeMaterial(v);
    return;
  }
  const auto &style = spec.material.arrows;
  layer.appearance(style);
  layer.glyph->SetOrientationArray("MaterialDirection");
  layer.glyph->SelectColorArray("MaterialAxis");
  layer.glyph->MaskingOff();
  layer.glyph->SetScaleModeToNoDataScaling();
  layer.colors->SetRange(1., 3.);
  for (int k = 0; k < 3; ++k) {
    const auto c = spec.material.colors[k];
    layer.colors->SetTableValue(k, c.redF(), c.greenF(), c.blueF());
  }
  double b[6];
  v->geom_->GetOutput()->GetBounds(b);
  const auto model = std::max({b[1] - b[0], b[3] - b[2], b[5] - b[4]});
  layer.basis(v->renderer_, style, model, 1.);
  layer.glyph->SetClippingPlanes(v->actor_->GetMapper()->GetClippingPlanes());
}
QStringList CaeViewports::symbolNames(VtkViewer *v) const {
  QStringList names;
  if (v->mode_ != VtkViewer::DataMode::Exodus || !v->geom_)
    return names;
  auto data = v->geom_->GetOutput()->GetPointData();
  for (int i = 0; i < data->GetNumberOfArrays(); ++i) {
    auto a = data->GetArray(i);
    if (a && a->GetName() && a->GetNumberOfComponents() == 3)
      names << QString::fromUtf8(a->GetName());
  }
  if (v->reader_)
    names.append(tensor::fields(v->reader_->GetOutput()));
  return names;
}
void CaeViewports::removeSymbols(VtkViewer *v) {
  if (auto layer = layers.take(v)) {

    v->renderer_->RemoveActor(layer->actor);
    v->renderer_->RemoveViewProp(layer->legend);
    v->renderer_->RemoveViewProp(layer->textActor);
  }
  if (v == w->viewer_ && arrowToggle) {
    QSignalBlocker lock(arrowToggle);
    arrowToggle->setChecked(false);
  }
}
void CaeViewports::drawSymbols(VtkViewer *v) {
  const auto spec = symbolSpecs.value(v);
  if (!spec.plots && !shapes.contains(v) && !layers.contains(v) &&
      !materialLayers.contains(v))
    return;
  auto mapper = vtkDataSetMapper::SafeDownCast(v->actor_->GetMapper());
  if (!mapper)
    return;
  mapper->Update();
  auto surface = vtkPolyData::SafeDownCast(mapper->GetInput());
  if (!surface)
    return;
  auto referenceShape = drawShapes(v, surface);
  drawMaterial(v, referenceShape != nullptr);
  if (!spec.visible()) {
    removeSymbols(v);
    return;
  }
  auto field =
      surface->GetPointData()->GetArray(spec.name.toUtf8().constData());
  const bool tensorPlot = tensor::isTensor(spec.name);
  const bool cellVector = tensor::isCellVector(spec.name);
  auto at = ComplexGeometry::angularKey(spec.name, spec.component);
  auto geometry = ComplexGeometry::SafeDownCast(v->geom_);
  auto scalar = geometry && geometry->angularReady()
                    ? surface->GetPointData()->GetArray(at.constData())
                    : nullptr;
  if (!tensorPlot && !cellVector &&
      (!field || field->GetNumberOfComponents() != 3 ||
       field->GetNumberOfTuples() != surface->GetNumberOfPoints())) {
    removeSymbols(v);
    return;
  }
  auto &ptr = layers[v];
  if (!ptr) {
    ptr = std::make_shared<SymbolLayer>();
    ptr->widget = v->vtk_widget_;
    v->renderer_->AddActor(ptr->actor);
    v->renderer_->AddViewProp(ptr->textActor);
    v->renderer_->AddViewProp(ptr->legend);
  }
  auto &layer = *ptr;
  auto base = v->geom_->GetOutput();
  auto &style = tensorPlot ? spec.tensorStyle : spec.style;
  double peak = 0.;
  QString symbolForm;
  layer.glyph->SetSourceIndexing(tensorPlot);
  if (tensorPlot || cellVector) {
    tensor::Options opts;
    opts.field = spec.name;
    opts.quantity = spec.component;
    opts.original = spec.plots & SymbolU;
    opts.warped = spec.plots & SymbolD;
    opts.displacement = v->deform_vector_->currentData().toString();
    opts.deformation = v->deform_scale_->value();
    if (auto geom = ComplexGeometry::SafeDownCast(v->geom_)) {
      opts.form = geom->form;
      if (geom->relativeShape() && opts.displacement == "U")
        opts.rigid = &*geom->correction;
      opts.nodalAxes = geom->nodal;
      opts.target = geom->displayAxes;
      opts.space = geom->space;
    }
    if (scaled.contains(v)) {
      if (harmonic)
        opts.form = {history::NumericForm::AtAngle,
                     sequence.angle(movieOptions.fullCycle)};
      else
        opts.factor = sequence.factor(movieOptions.fullCycle);
    }
    if (referenceShape && spec.super.offset)
      for (int j = 0; j < 3; ++j)
        opts.offset[j] = spec.super.delta[spec.super.offset == 1 ? 0 : j];
    double cycleBound = 0;
    if (tensor::isComplex(spec.name)) {
      if (tensorPlot && opts.form.mode == history::NumericForm::Phase &&
          spec.component < tensor::AllDirect)
        symbolForm = "Real (phase N/A)";
      else {
        const QStringList forms = {"Magnitude", "Phase (deg)", "Real",
                                   "Imaginary", "Angle",       "Env Min",
                                   "Env Max",   "Env Max Abs"};
        symbolForm = opts.form.mode == history::NumericForm::AtAngle
                         ? QString("%1 deg").arg(opts.form.angle)
                         : forms.at(opts.form.mode);
      }
    }
    if (!v->reader_ || !tensor::evaluate(v->reader_->GetOutput(), opts,
                                         layer.data, cycleBound)) {
      removeSymbols(v);
      if (v == w->viewer_)
        w->statusBar()->showMessage("此帧缺少可显示的符号变量或位移数据。",
                                    4000);
      return;
    }
    if (tensorPlot)
      layer.glyph->SetSourceIndexArray("Compression");
    auto fields = layer.data->GetPointData();
    layer.arrows->ShallowCopy(fields->GetArray("SymbolDirection"));
    layer.values->ShallowCopy(fields->GetArray("SymbolValue"));
    layer.arrows->SetName("SymbolDirection");
    layer.values->SetName("SymbolValue");
    double range[2];
    // ShallowCopy can retain the previous array's cached range until
    // Modified().
    fields->GetArray("SymbolValue")->GetFiniteRange(range);
    if (harmonic && scaled.contains(v) && cycleBound > 0.)
      peak = cycleBound;
    else if (opts.factor != 0.)
      peak = std::max(std::abs(range[0]), std::abs(range[1])) /
             std::abs(opts.factor);
  } else {
    layer.data->ShallowCopy(surface);
    const vtkIdType size = field->GetNumberOfTuples();
    vtkIdType n = size;
    if (referenceShape && (spec.plots & SymbolU)) {
      if (spec.plots & SymbolD) {
        // Both sets use the same magnitudes and a single color legend.
        vtkNew<vtkPoints> pts;
        pts->SetDataTypeToDouble();
        n += size;
        pts->SetNumberOfPoints(n);
        for (vtkIdType i = 0; i < size; ++i) {
          pts->SetPoint(i, surface->GetPoint(i));
          pts->SetPoint(size + i, referenceShape->GetPoint(i));
        }
        // Do not expose point arrays with only one shape's tuple count.
        layer.data->Initialize();
        layer.data->SetPoints(pts);
      } else
        layer.data->SetPoints(referenceShape->GetPoints());
    }
    layer.arrows->SetNumberOfTuples(n);
    layer.values->SetNumberOfTuples(n);

    auto reference =
        base->GetPointData()->GetArray(spec.name.toUtf8().constData());
    auto physical = reference;
    if (scalar)
      reference = base->GetPointData()->GetArray(at.constData());
    if (reference) {
      double range[2];
      reference->GetFiniteRange(range, scalar ? 0 : spec.component);
      peak = std::max(std::abs(range[0]), std::abs(range[1]));
    }
    if (harmonic && scaled.contains(v)) {
      auto geom = ComplexGeometry::SafeDownCast(v->geom_);
      if (geom)
        peak = geom->amplitude("P:" + spec.name, spec.component, peak);
    }
    for (vtkIdType i = 0; i < n; ++i) {
      double a[3];
      field->GetTuple(i % size, a);
      double value = std::hypot(a[0], a[1], a[2]);
      if (spec.component >= 0) {
        if (scalar)
          a[spec.component] = scalar->GetComponent(i % size, 0);
        value = a[spec.component];
        for (int c = 0; c < 3; ++c)
          if (c != spec.component)
            a[c] = 0.;
      }
      if (geometry && (geometry->hasNodeAxes() || scalar)) {
        tensor::Basis axes;
        if (scalar) {
          // COORD may be supplied independently of U. Orient each arrow at
          // its own physical endpoint before applying the plot scale.
          const auto id = i % size;
          double p[3];
          physical->GetTuple(id, p);
          if (spec.name == "U") {
            double origin[3];
            base->GetPoint(id, origin);
            for (int j = 0; j < 3; ++j)
              p[j] += origin[j];
          }
          axes = geometry->angularSpace->at(p);
        } else
          axes = geometry->nodeAxes(i % size);
        const double local[] = {a[0], a[1], a[2]};
        for (int j = 0; j < 3; ++j)
          a[j] = local[0] * axes[0][j] + local[1] * axes[1][j] +
                 local[2] * axes[2][j];
      }
      if (geometry && geometry->relativeShape() &&
          geometry->includeDeformation &&
          v->deform_vector_->currentData() == "U" && (spec.plots & SymbolD) &&
          i < size)
        geometry->correction->rotate(a);
      layer.arrows->SetTuple(i, a);
      layer.values->SetValue(i, value);
    }
  }
  auto n = layer.data->GetNumberOfPoints();
  layer.mask->SetNumberOfTuples(n);
  layer.lengths->SetNumberOfTuples(n);
  for (vtkIdType i = 0; i < n; ++i) {
    auto value = layer.values->GetValue(i);
    layer.lengths->SetValue(i, style.constant ? 1. : std::abs(value));
    // Keep each pair and all directions at a tensor location together.
    vtkIdType index = 0;
    if (tensorPlot) {
      int axes = spec.component == tensor::AllPrincipal ||
                         spec.component == tensor::AllDirect
                     ? 3
                     : 1;
      index = i / (2 * axes * ((spec.plots & Symbols) == Symbols ? 2 : 1));
    } else if (cellVector)
      index = i / ((spec.plots & Symbols) == Symbols ? 2 : 1);
    else
      index = i % surface->GetNumberOfPoints();
    quint32 sample = quint32(index + 1) * 2654435761u;
    layer.mask->SetValue(i, std::isfinite(value) && value != 0. &&
                                (!style.minimum || value > *style.minimum) &&
                                (!style.maximum || value <= *style.maximum) &&
                                (sample >> 16) * 100u <
                                    quint32(style.density) * 65536u);
  }
  layer.mask->Modified();
  layer.lengths->Modified();
  layer.data->GetPointData()->AddArray(layer.mask);
  layer.data->GetPointData()->AddArray(layer.lengths);
  layer.arrows->Modified();
  layer.values->Modified();
  layer.data->GetPointData()->AddArray(layer.arrows);
  layer.data->GetPointData()->AddArray(layer.values);
  double range[2];
  layer.values->GetFiniteRange(range);
  if (!(range[1] > range[0])) {
    range[0] = std::min(0., range[0]);
    range[1] = std::max(0., range[1]);
    if (!(range[1] > range[0])) {
      range[0] = 0;
      range[1] = 1;
    }
  }
  if (style.minimum)
    range[0] = *style.minimum;
  if (style.maximum)
    range[1] = *style.maximum;
  // A one-sided bound can exclude a whole frame. Never invert the LUT.
  const bool validRange = range[0] < range[1];
  if (validRange)
    layer.colors->SetRange(range);
  layer.appearance(style);
  if (!validRange)
    layer.legend->VisibilityOff();
  double b[6];
  base->GetBounds(b);
  const auto model = std::max({b[1] - b[0], b[3] - b[2], b[5] - b[4]});
  layer.basis(v->renderer_, style, model, style.constant ? 1. : peak);
  layer.glyph->SetClippingPlanes(mapper->GetClippingPlanes());
  auto title =
      tensor::name(spec.name) +
      (spec.component < 0 ? " RESULTANT" : QString::number(spec.component + 1));
  if (tensorPlot) {
    const QStringList captions = {"Principal",
                                  "Max Principal",
                                  "Mid Principal",
                                  "Min Principal",
                                  "Max Abs",
                                  "Direct",
                                  "11",
                                  "22",
                                  "33"};
    title = tensor::name(spec.name) + " " + captions.value(spec.component + 1);
    title += tensor::atNodes(spec.name) ? " (Nodal)" : " (Centroid)";
  } else if (cellVector)
    title += " (Centroid)";
  if (!symbolForm.isEmpty())
    title += "\n" + symbolForm;
  if (scalar && geometry)
    title += geometry->angularLabel(spec.component);
  if (!tensorPlot && geometry)
    title += geometry->rigidLabel(spec.name);
  layer.legend->SetTitle(title.toUtf8().constData());
  layer.legend->SetPosition(spec.plots & Contours ? .025 : .81, .16);
  if (v == w->viewer_ && arrowToggle) {
    QSignalBlocker lock(arrowToggle);
    arrowToggle->setChecked(true);
  }
}
void CaeViewports::restoreSymbols(VtkViewer *v, SymbolSpec spec) {
  if (!spec.name.isEmpty() && !symbolNames(v).contains(spec.name)) {
    SymbolSpec cleared;
    cleared.material = spec.material;
    cleared.style = spec.style;
    cleared.tensorStyle = spec.tensorStyle;
    spec = cleared;
  }
  symbolSpecs[v] = spec;
  if (v == w->viewer_)
    updatePlotActions();
  if (!spec.plots && !shapes.contains(v) && !layers.contains(v) &&
      !materialLayers.contains(v))
    return;
  if (scaled.contains(v))
    drawScale(v);
  else {
    drawSymbols(v);
    v->render_window_->Render();
  }
}
void CaeViewports::bindSymbols(QCheckBox *box) {
  arrowToggle = box;
  box->setChecked(symbolSpecs.value(w->viewer_).visible());
  box->setEnabled(!symbolNames(w->viewer_).isEmpty());
  connect(box, &QCheckBox::toggled, this, [this, box](bool on) {
    if (arrowToggle == box)
      selectPlot(w->viewer_->deform_enable_->isChecked()
                     ? (on ? SymbolD : ContourD)
                     : (on ? SymbolU : ContourU),
                 true);
  });
}
void CaeViewports::symbolMenu() {
  auto options = new QAction("符号…", w);
  options->setObjectName("symbolOptionsAction");
  connect(options, &QAction::triggered, this, &CaeViewports::symbolOptions);
  auto menu = w->menuBar()->addMenu("绘图");
  menu->setObjectName("fieldPlotMenu");
  shapeMenu(menu);
  auto show = [menu](int tab) { menu->menuAction()->setVisible(tab == 11); };
  connect(w->module_tabs_, &QTabBar::currentChanged, this, show);
  show(w->module_tabs_->currentIndex());
}
void CaeViewports::fieldOutput() {
  auto v = w->viewer_;
  if (fieldDialog && fieldDialog->isVisible()) {
    fieldDialog->raise();
    fieldDialog->activateWindow();
    return;
  }
  if (v->mode_ != VtkViewer::DataMode::Exodus || w->cae_xy_->plotting()) {
    w->statusBar()->showMessage("请先打开场结果。", 4000);
    return;
  }
  auto dialog = new QDialog(w);
  fieldDialog = dialog;
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle("场输出");
  dialog->setObjectName("fieldOutputDialog");
  auto layout = new QVBoxLayout(dialog);
  auto tabs = new QTabWidget;
  tabs->setObjectName("fieldOutputTabs");
  layout->addWidget(tabs);
  auto add = [&](QString title, QString id, QComboBox *source) {
    auto list = new QListWidget;
    list->setObjectName(id);
    for (int i = 0; i < source->count(); ++i) {
      auto item = new QListWidgetItem(source->itemText(i), list);
      item->setData(Qt::UserRole, source->itemData(i));
    }
    list->setCurrentRow(source->currentIndex());
    tabs->addTab(list, title);
    return list;
  };
  auto primary = add("主变量", "fieldPrimary", v->array_combo_);
  auto deformation = add("变形变量", "fieldDeformed", v->deform_vector_);
  auto symbols = new QWidget;
  tabs->addTab(symbols, "符号变量");
  auto grid = new QGridLayout(symbols);
  auto list = new QTreeWidget;
  list->setObjectName("symbolNames");
  list->setHeaderLabels({"名称", "描述"});
  list->setRootIsDecorated(false);
  auto geometry = ComplexGeometry::SafeDownCast(v->geom_);
  auto selected = symbolSpecs.value(v);
  auto current = selected.name.isEmpty()
                     ? v->deform_vector_->currentData().toString()
                     : selected.name;
  auto filter = new QCheckBox("仅列出以下位置有结果的变量");
  filter->setObjectName("symbolFilter");
  auto location = new QComboBox;
  location->setObjectName("symbolLocation");
  location->addItems({"节点", "单元形心"});
  location->setEnabled(false);
  grid->addWidget(filter, 0, 0, 1, 2);
  grid->addWidget(location, 0, 2);
  for (auto id : symbolNames(v)) {
    bool complex = geometry && geometry->contains("P:" + id);
    QString description =
        tensor::isTensor(id)
            ? (tensor::atNodes(id) ? "节点张量" : "单元形心张量")
        : tensor::isCellVector(id) ? "单元形心矢量"
        : complex                  ? "* 节点矢量"
                                   : "节点矢量";
    if (tensor::isComplex(id))
      description.prepend("* ");
    auto row =
        new QTreeWidgetItem(list, QStringList{tensor::name(id), description});
    row->setData(0, Qt::UserRole, id);
    if (current == id)
      list->setCurrentItem(row);
  }
  grid->addWidget(list, 1, 0, 1, 3);
  auto vectors = new QGroupBox("矢量");
  auto tensors = new QGroupBox("张量");
  auto vectorBox = new QVBoxLayout(vectors);
  auto tensorBox = new QVBoxLayout(tensors);
  auto addRadio = [](QVBoxLayout *box, QString label, QString key) {
    auto option = new QRadioButton(label);
    option->setObjectName(key);
    box->addWidget(option);
    return option;
  };
  auto resultant = addRadio(vectorBox, "合量", "symbolResultant");
  auto component = addRadio(vectorBox, "选定分量", "symbolSelected");
  vectorBox->addStretch();
  auto principal = addRadio(tensorBox, "全部主分量", "tensorPrincipal");
  auto onePrincipal = addRadio(tensorBox, "选定主分量", "tensorOnePrincipal");
  auto direct = addRadio(tensorBox, "全部直接分量", "tensorDirect");
  auto oneDirect = addRadio(tensorBox, "选定直接分量", "tensorOneDirect");
  auto components = new QListWidget;
  components->setObjectName("symbolComponents");
  components->setMaximumHeight(118);
  grid->addWidget(vectors, 2, 0, 2, 1);
  grid->addWidget(tensors, 2, 1, 2, 1);
  grid->addWidget(new QLabel("分量"), 2, 2);
  grid->addWidget(components, 3, 2);
  auto updateComponents = [=] {
    components->clear();
    auto row = list->currentItem();
    if (!row)
      return;
    auto id = row->data(0, Qt::UserRole).toString();
    int selectedIndex = id == selected.name ? selected.component : -1;
    bool tensorField = tensor::isTensor(id);
    bool diagonal = oneDirect->isChecked() || direct->isChecked();
    if (tensorField) {
      components->addItems(
          tensor::refinements(id).mid(diagonal ? 6 : 1, diagonal ? 3 : 4));
      if (diagonal)
        selectedIndex -= tensor::D11;
    } else
      for (int i = 1; i <= 3; ++i)
        components->addItem(tensor::name(id) + QString::number(i));
    components->setCurrentRow(selectedIndex >= 0 &&
                                      selectedIndex < components->count()
                                  ? selectedIndex
                                  : 0);
    components->setEnabled(
        tensorField ? (oneDirect->isChecked() || onePrincipal->isChecked())
                    : component->isChecked());
  };
  auto refresh = [=] {
    auto row = list->currentItem();
    auto key = row ? row->data(0, Qt::UserRole).toString() : QString();
    bool tensorField = tensor::isTensor(key);
    vectors->setEnabled(row && !tensorField);
    tensors->setEnabled(tensorField);
    int c = selected.name == key ? selected.component : -1;
    if (tensorField) {
      (c < 0                    ? principal
       : c < tensor::AllDirect  ? onePrincipal
       : c == tensor::AllDirect ? direct
                                : oneDirect)
          ->setChecked(true);
    } else
      (c < 0 ? resultant : component)->setChecked(true);
    updateComponents();
  };
  for (auto radio :
       {resultant, component, principal, onePrincipal, direct, oneDirect})
    connect(radio, &QRadioButton::toggled, dialog, [=](bool on) {
      if (on)
        updateComponents();
    });
  auto common = new QCheckBox("仅显示联动视口的公共变量");
  common->setObjectName("fieldCommon");
  layout->addWidget(common);
  auto notice = new QLabel("没有符合条件的变量");
  notice->setObjectName("fieldEmpty");
  layout->addWidget(notice);
  auto filterRows = [=] {
    const auto ids = outputPeers(false);
    common->setEnabled(!ids.isEmpty());
    const bool shared = common->isEnabled() && common->isChecked();
    for (auto box : {primary, deformation}) {
      QListWidgetItem *first = nullptr;
      for (int i = 0; i < box->count(); ++i) {
        auto row = box->item(i);
        auto name = row->data(Qt::UserRole).toString();
        auto key = box == primary ? name : "P:" + name;
        bool visible = true;
        if (shared) {
          const int width = fieldWidth(v, key);
          visible = width && std::all_of(ids.cbegin(), ids.cend(), [&](int id) {
                      auto other = peers[id].viewer;
                      auto source = box == primary ? other->array_combo_
                                                   : other->deform_vector_;
                      return source->findData(name) >= 0 &&
                             fieldWidth(other, key) == width;
                    });
        }
        row->setHidden(!visible);
        if (visible && !first)
          first = row;
      }
      if (!box->currentItem() || box->currentItem()->isHidden())
        box->setCurrentItem(first);
    }
    QSet<QString> sharedSymbols;
    if (shared) {
      auto names = symbolNames(v);
      sharedSymbols = QSet<QString>(names.cbegin(), names.cend());
      for (int id : ids) {
        names = symbolNames(peers[id].viewer);
        sharedSymbols.intersect(QSet<QString>(names.cbegin(), names.cend()));
      }
    }
    location->setEnabled(filter->isChecked());
    QTreeWidgetItem *first = nullptr;
    for (int i = 0; i < list->topLevelItemCount(); ++i) {
      auto row = list->topLevelItem(i);
      auto key = row->data(0, Qt::UserRole).toString();
      row->setHidden((shared && !sharedSymbols.contains(key)) ||
                     (filter->isChecked() &&
                      tensor::atNodes(key) != (location->currentIndex() == 0)));
      if (!first && !row->isHidden())
        first = row;
    }
    if (!list->currentItem() || list->currentItem()->isHidden())
      list->setCurrentItem(first);
  };
  connect(filter, &QCheckBox::toggled, dialog, filterRows);
  connect(location, &QComboBox::currentIndexChanged, dialog, filterRows);
  connect(list, &QTreeWidget::currentItemChanged, dialog, refresh);
  connect(common, &QCheckBox::toggled, dialog, filterRows);
  connect(&outputLinks, &QTimer::timeout, dialog, filterRows);
  filterRows();
  refresh();
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply |
                           QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  auto apply = buttons->button(QDialogButtonBox::Apply);
  auto ok = buttons->button(QDialogButtonBox::Ok);
  auto cancel = buttons->button(QDialogButtonBox::Cancel);
  apply->setObjectName("fieldApply");
  apply->setText("应用");
  ok->setObjectName("fieldOK");
  ok->setText("确定");
  cancel->setObjectName("fieldCancel");
  cancel->setText("取消");
  auto enabled = [=] {
    bool valid = tabs->currentIndex() == 0 ? primary->currentItem() != nullptr
                 : tabs->currentIndex() == 1
                     ? deformation->currentItem() != nullptr
                     : list->currentItem() != nullptr;
    notice->setVisible(!valid);
    apply->setEnabled(valid);
    ok->setEnabled(valid);
  };
  for (auto box : {primary, deformation})
    connect(box, &QListWidget::currentItemChanged, dialog, enabled);
  connect(tabs, &QTabWidget::currentChanged, dialog, enabled);
  connect(list, &QTreeWidget::currentItemChanged, dialog, enabled);
  if (selected.visible())
    tabs->setCurrentIndex(2);
  else if (selected.plots & Warped)
    tabs->setCurrentIndex(1);
  enabled();
  auto commit = [=] {
    if (tabs->currentIndex() != 2) {
      auto source =
          tabs->currentIndex() == 0 ? v->array_combo_ : v->deform_vector_;
      auto chosen = tabs->currentIndex() == 0 ? primary : deformation;
      auto key = chosen->currentItem()->data(Qt::UserRole);
      int i = source->findData(key);
      if (i < 0)
        return;
      if (tabs->currentIndex() == 1)
        chooseDeformation(key.toString());
      else if (i == source->currentIndex())
        syncPrimary();
      else
        source->setCurrentIndex(i);
      return;
    }
    auto id = list->currentItem()->data(0, Qt::UserRole).toString();
    int quantity = component->isChecked() ? components->currentRow() : -1;
    if (tensor::isTensor(id)) {
      quantity = principal->isChecked() ? tensor::AllPrincipal
                 : direct->isChecked()
                     ? tensor::AllDirect
                     : components->currentRow() +
                           (oneDirect->isChecked() ? tensor::D11 : 0);
    }
    chooseSymbol(id, quantity);
  };
  connect(apply, &QPushButton::clicked, dialog, commit);
  connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
    commit();
    dialog->accept();
  });
  connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
  dialog->resize(535, 435);
  dialog->show();
}
} // namespace gmp
#endif
