#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeResultProjection.h"
#include <algorithm>
#include <array>
#include <vector>
#include <vtkCell.h>
#include <vtkCellData.h>
#include <vtkDoubleArray.h>
#include <vtkMath.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
#include <vtkSmartPointer.h>
#include <vtkUnstructuredGrid.h>

namespace gmp::tensor {
QStringList refinements(const QString &id) {
  const auto base = name(id);
  return {"全部主分量",   "最大主值",  "中间主值",  "最小主值", "最大绝对主值",
          "全部直接分量", base + "11", base + "22", base + "33"};
}
namespace {
constexpr const char *components[] = {"11", "22", "33", "12", "13", "23"};
using Six = std::array<vtkDataArray *, 6>;
Six find(vtkDataSetAttributes *data, const QString &prefix,
         const QString &suffix = {}) {
  Six arrays{};
  for (int i = 0; i < 6; ++i) {
    auto a =
        data->GetArray((prefix + components[i] + suffix).toUtf8().constData());
    if (!a || a->GetNumberOfComponents() != 1 ||
        (!suffix.isEmpty() &&
         data->HasArray((prefix + components[i]).toUtf8().constData())))
      return {};
    arrays[i] = a;
  }
  return arrays;
}
std::vector<vtkUnstructuredGrid *> blocks(vtkMultiBlockDataSet *mesh) {
  std::vector<vtkUnstructuredGrid *> result;
  // Exodus block 0 contains elements. Side sets and node sets would duplicate
  // results.
  auto elements = mesh && mesh->GetNumberOfBlocks()
                      ? vtkMultiBlockDataSet::SafeDownCast(mesh->GetBlock(0))
                      : nullptr;
  if (elements)
    for (unsigned i = 0; i < elements->GetNumberOfBlocks(); ++i)
      if (auto grid = vtkUnstructuredGrid::SafeDownCast(elements->GetBlock(i)))
        result.push_back(grid);
  return result;
}
using Coeff = std::array<double, 6>;
using Form = history::NumericForm;
// Only the ODB bridge emits these axes. A plain Exodus field stays in
// its original global basis. Preserve the raw engineering components for
// contours and halve shear once before rotating or solving for invariants.
struct Orientation {
  vtkDataArray *first = nullptr, *second = nullptr;
  bool engineering = false;
  explicit Orientation(vtkDataSetAttributes *data)
      : first(data->GetArray("__gmp_Na")), second(data->GetArray("__gmp_Nb")) {}
  Orientation(vtkDataSetAttributes *data, const QString &prefix) {
    for (auto kind : {QString("__gmp_E"), QString("__gmp_T")}) {
      first = data->GetArray((kind + "a." + prefix).toUtf8().constData());
      second = data->GetArray((kind + "b." + prefix).toUtf8().constData());
      if (first || second) {
        engineering = kind.endsWith('E');
        break;
      }
    }
  }
  bool valid(vtkIdType count) const {
    for (auto a : {first, second})
      if (!a || a->GetNumberOfComponents() != 3 ||
          a->GetNumberOfTuples() != count)
        return false;
    return true;
  }
  Basis axes(vtkIdType i) const {
    if (!first)
      return globalAxes;
    Basis basis;
    first->GetTuple(i, basis[0].data());
    second->GetTuple(i, basis[1].data());
    vtkMath::Normalize(basis[0].data());
    vtkMath::Cross(basis[0].data(), basis[1].data(), basis[2].data());
    vtkMath::Normalize(basis[2].data());
    vtkMath::Cross(basis[2].data(), basis[0].data(), basis[1].data());
    return basis;
  }
};

struct Frame {
  double value[3], axis[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  int dominant() const {
    return std::abs(value[2]) > std::abs(value[0]) ? 2 : 0;
  }
  bool solve(const Coeff &c, bool direct) {
    if (direct) {
      std::copy_n(c.begin(), 3, value);
      return true;
    }
    double m[3][3] = {
        {c[0], c[3], c[4]}, {c[3], c[1], c[5]}, {c[4], c[5], c[2]}};
    double *matrix[] = {m[0], m[1], m[2]},
           *vectors[] = {axis[0], axis[1], axis[2]};
    return vtkMath::Jacobi(matrix, value, vectors);
  }
};
// Find each ranked principal value at its own extremum. The associated
// directions need not form an orthogonal basis across different phases.
bool envelope(const Coeff &re, const Coeff &im, Form::Mode mode, Frame &out) {
  auto at = [&](double angle, Frame &f) {
    Coeff c;
    const double x = std::cos(angle), y = -std::sin(angle);
    for (int j = 0; j < 6; ++j)
      c[j] = x * re[j] + y * im[j];
    return f.solve(c, false);
  };
  auto score = [mode](double v) {
    return mode == Form::Minimum ? -v : mode == Form::Maximum ? v : std::abs(v);
  };
  constexpr int samples = 72;
  const double step = 2. * std::acos(-1.) / samples;
  std::array<Frame, samples> sweep;
  for (int i = 0; i < samples; ++i)
    if (!at(i * step, sweep[i]))
      return false;
  for (int k = 0; k < 3; ++k) {
    auto take = [&](const Frame &f) {
      out.value[k] =
          mode == Form::AbsMaximum ? std::abs(f.value[k]) : f.value[k];
      for (int j = 0; j < 3; ++j)
        out.axis[j][k] = f.axis[j][k];
    };
    take(sweep[0]);
    for (int i = 0; i < samples; ++i) {
      double v = score(sweep[i].value[k]);
      if (v > score(out.value[k]))
        take(sweep[i]);
      // Refine local maxima including those straddling the wrap-around.
      if (v <= score(sweep[(i + samples - 1) % samples].value[k]) ||
          v < score(sweep[(i + 1) % samples].value[k]))
        continue;
      double lo = (i - 1) * step, hi = (i + 1) * step;
      for (int it = 0; it < 36; ++it) {
        Frame left, right;
        double x = lo + (hi - lo) / 3., y = hi - (hi - lo) / 3.;
        if (!at(x, left) || !at(y, right))
          return false;
        if (score(left.value[k]) < score(right.value[k]))
          lo = x;
        else
          hi = y;
      }
      Frame best;
      if (!at((lo + hi) * .5, best))
        return false;
      if (score(best.value[k]) > score(out.value[k]))
        take(best);
    }
  }
  return true;
}

bool project(const Six &a, const Six &b, vtkIdType index, const Options &opts,
             Frame &frame, double &cycleBound, const Basis &source,
             const Target &target, bool engineering) {
  const bool direct = opts.quantity >= AllDirect;
  Coeff re, im{};
  double sum = 0;
  for (int j = 0; j < 6; ++j) {
    re[j] = a[j]->GetComponent(index, 0) * opts.factor;
    if (b[0])
      im[j] = b[j]->GetComponent(index, 0) * opts.factor;
    if (!std::isfinite(re[j]) || !std::isfinite(im[j]))
      return false;
  }
  if (engineering || target) {
    re = rotate(re, source, target, engineering);
    if (b[0])
      im = rotate(im, source, target, engineering);
  }
  if (b[0]) {
    for (int j = 0; j < 6; ++j) {
      const auto amp = std::hypot(re[j], im[j]);
      if (direct &&
          (opts.quantity == AllDirect ? j < 3 : j == opts.quantity - D11))
        cycleBound = std::max(cycleBound, amp);
      sum += (j < 3 ? 1. : 2.) * amp * amp;
    }
  }
  if (!b[0])
    return frame.solve(re, direct);
  // The symmetric Frobenius norm bounds every eigenvalue through a cycle.
  if (!direct)
    cycleBound = std::max(cycleBound, std::sqrt(sum));
  const auto form = opts.form;
  if (!direct && form.mode == Form::Magnitude) {
    Frame imag;
    if (!frame.solve(re, false) || !imag.solve(im, false))
      return false;
    // Evaluate an invariant on each part before combining magnitudes.
    // The dominant rank can change between the real and imaginary tensors.
    if (opts.quantity == AbsMax) {
      const int r = frame.dominant(), i = imag.dominant();
      const auto amplitude = std::hypot(frame.value[r], imag.value[i]);
      const bool imaginaryOnly = frame.value[r] == 0.;
      if (imaginaryOnly)
        frame = imag;
      std::fill_n(frame.value, 3, 0.);
      frame.value[imaginaryOnly ? i : r] = amplitude;
      return true;
    }
    // Magnitude has no unique phase axis.
    if (std::all_of(re.begin(), re.end(), [](double x) { return x == 0.; })) {
      frame = imag;
      for (double &v : frame.value)
        v = std::abs(v);
    } else
      for (int k = 0; k < 3; ++k)
        frame.value[k] = std::hypot(frame.value[k], imag.value[k]);
    return true;
  }
  if (!direct && form.mode >= Form::Minimum)
    return envelope(re, im, form.mode, frame);
  if (!direct && form.mode == Form::Phase)
    return frame.solve(re, false);
  Coeff c;
  for (int j = 0; j < 6; ++j)
    c[j] = form.value({re[j], im[j]});
  return frame.solve(c, direct);
}
} // namespace
Basis Spatial::at(const double *p, bool *singular) const {
  std::array<double, 3> r;
  for (int j = 0; j < 3; ++j)
    r[j] = p[j] - origin[j];
  const auto &z = reference[2];
  auto theta = reference[1];
  vtkMath::Cross(z.data(), r.data(), theta.data());
  const double distance = vtkMath::Norm(r.data());
  // On the polar axis the azimuth is undefined. Use the zero-angle
  // meridian of the datum, keeping a right-handed frame at both poles.
  if (vtkMath::Normalize(theta.data()) <= 1.e-12 * distance) {
    theta = reference[1];
    if (singular)
      *singular = true;
  }
  if (system == System::Cylindrical) {
    vtkMath::Cross(theta.data(), z.data(), r.data());
    return {r, theta, z};
  }
  if (!distance)
    return reference;
  for (auto &v : r)
    v /= distance;
  auto phi = z;
  vtkMath::Cross(r.data(), theta.data(), phi.data());
  return {r, theta, phi};
}

namespace {
constexpr auto centersName = "__gmp_centroid";
vtkDataArray *displacements(vtkDataSet *grid) {
  auto u = grid->GetPointData()->GetArray("U");
  return u && u->GetNumberOfComponents() == 3 &&
                 u->GetNumberOfTuples() == grid->GetNumberOfPoints()
             ? u
             : nullptr;
}
void translate(double *p, vtkDataArray *u, vtkIdType i, vtkCell *cell,
               const double *weights) {
  if (!u)
    return;
  for (vtkIdType k = 0; k < (cell ? cell->GetNumberOfPoints() : 1); ++k) {
    auto node = cell ? cell->GetPointId(k) : i;
    for (int j = 0; j < 3; ++j)
      p[j] += (cell ? weights[k] : 1.) * u->GetComponent(node, j);
  }
}
} // namespace
// Surface extraction duplicates each solid's tensor onto exterior facets.
// Carry the physical center through extraction, never rotate per facet.
void attachCenters(vtkDataSet *grid, bool deformed) {
  auto data = grid->GetCellData();
  bool oriented = false;
  for (int k = 0; k < data->GetNumberOfArrays(); ++k) {
    if (auto a = data->GetArray(k); a && a->GetNumberOfComponents() == 3) {
      oriented = true;
      break;
    }
  }
  if (!oriented)
    return;
  auto u = deformed ? displacements(grid) : nullptr;
  vtkNew<vtkDoubleArray> centers;
  centers->SetName(centersName);
  centers->SetNumberOfComponents(3);
  centers->SetNumberOfTuples(grid->GetNumberOfCells());
  std::vector<double> weights;
  for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
    auto cell = grid->GetCell(i);
    if (!cell || !cell->GetNumberOfPoints())
      return;
    weights.resize(cell->GetNumberOfPoints());
    double natural[3], p[3];
    int sub = cell->GetParametricCenter(natural);
    cell->EvaluateLocation(sub, natural, p, weights.data());
    translate(p, u, i, cell, weights.data());
    centers->SetTuple(i, p);
  }
  data->AddArray(centers);
}

// Preprocessing transforms are fixed at the original node coordinates.
// Extract after VTK surface filtering, which can reorder and duplicate nodes.
void extractNodalAxes(vtkPolyData *surface, bool enabled,
                      std::vector<Basis> &nodes) {
  auto data = surface->GetPointData();
  Orientation directions(data);
  const auto count = surface->GetNumberOfPoints();
  if (enabled && directions.valid(count)) {
    nodes.reserve(count);
    for (vtkIdType i = 0; i < count; ++i)
      nodes.push_back(directions.axes(i));
  }
  data->RemoveArray("__gmp_Na");
  data->RemoveArray("__gmp_Nb");
}

void transformSurface(vtkPolyData *surface, const Target &target,
                      const std::optional<Spatial> &space,
                      const std::vector<Basis> &nodes, bool &singular) {
  auto centers = surface->GetCellData()->GetArray(centersName);
  if (centers && (centers->GetNumberOfComponents() != 3 ||
                  centers->GetNumberOfTuples() != surface->GetNumberOfCells()))
    centers = nullptr;
  for (bool nodal : {false, true}) {
    vtkDataSetAttributes *data = surface->GetPointData();
    if (!nodal)
      data = surface->GetCellData();
    QStringList hidden;
    const Target display = nodal && !target ? Target(globalAxes) : target;
    for (int i = 0; i < data->GetNumberOfArrays(); ++i) {
      QString key = QString::fromUtf8(data->GetArrayName(i));
      if (!key.startsWith("__gmp_Ea.") && !key.startsWith("__gmp_Ta."))
        continue;
      QString field = key.mid(9);
      Orientation local(data, field);
      const auto count =
          nodal ? surface->GetNumberOfPoints() : surface->GetNumberOfCells();
      if (!local.valid(count))
        continue;
      hidden << key << QString::fromUtf8(local.second->GetName());
      if (!display)
        continue;
      for (auto suffix : {"", ".real", ".imag"}) {
        auto input = find(data, field, suffix);
        if (!input[0] || std::any_of(input.begin(), input.end(), [&](auto a) {
              return a->GetNumberOfTuples() != count;
            }))
          continue;
        std::array<vtkNew<vtkDoubleArray>, 6> result;
        for (int k = 0; k < 6; ++k) {
          result[k]->SetName(input[k]->GetName());
          result[k]->SetNumberOfTuples(count);
        }
        for (vtkIdType j = 0; j < count; ++j) {
          Coeff c;
          for (int k = 0; k < 6; ++k)
            c[k] = input[k]->GetComponent(j, 0);
          auto destination = display;
          if (nodal && !nodes.empty())
            destination = nodes[j];
          if (space && !nodal && centers) {
            double p[3];
            centers->GetTuple(j, p);
            destination = space->at(p, &singular);
          }
          c = rotate(c, local.axes(j), destination, local.engineering);
          for (int k = 0; k < 6; ++k)
            result[k]->SetValue(j,
                                c[k] * (local.engineering && k >= 3 ? 2. : 1.));
        }
        for (auto &a : result)
          data->AddArray(a);
      }
    }
    // Element vectors are stored in global axes. Rotate each phasor half
    // before the complex form is applied, as for nodal vectors.
    if (!nodal && target) {
      for (int i = 0; i < data->GetNumberOfArrays(); ++i) {
        auto a = data->GetArray(i);
        if (!a || !a->GetName() || a->GetNumberOfComponents() != 3 ||
            QByteArray(a->GetName()).startsWith("__gmp_"))
          continue;
        vtkNew<vtkDoubleArray> out;
        out->SetName(a->GetName());
        out->SetNumberOfComponents(3);
        out->SetNumberOfTuples(a->GetNumberOfTuples());
        for (vtkIdType j = 0; j < a->GetNumberOfTuples(); ++j) {
          auto basis = *target;
          if (space && centers) {
            double p[3];
            centers->GetTuple(j, p);
            basis = space->at(p, &singular);
          }
          std::array<double, 3> vector;
          a->GetTuple(j, vector.data());
          for (int k = 0; k < 3; ++k)
            out->SetComponent(j, k, dot(basis[k], vector));
        }
        data->AddArray(out);
      }
    }
    if (!nodal && centers)
      data->RemoveArray(centersName);
    for (const auto &key : hidden)
      data->RemoveArray(key.toUtf8().constData());
  }
}

namespace {
vtkDataArray *cellVector(vtkDataSetAttributes *data, const QString &key) {
  auto a = data->GetArray(key.toUtf8().constData());
  return a && a->GetNumberOfComponents() == 3 ? a : nullptr;
}

// One signed arrow per volume cell, independent of exterior face count.
// Rotate both phasors at the physical centroid before taking a numeric form.
struct VectorArrow {
  std::array<double, 3> direction{};
  double value = 0;
  bool project(vtkDataArray *real, vtkDataArray *imag, vtkIdType i,
               const Basis &basis, const Options &opts, double &cycleBound) {
    std::array<double, 3> re, im{};
    real->GetTuple(i, re.data());
    if (imag)
      imag->GetTuple(i, im.data());
    double bound = 0;
    for (int j = 0; j < 3; ++j) {
      if (opts.quantity >= 0 && j != opts.quantity)
        continue;
      const double a = dot(basis[j], re), b = dot(basis[j], im);
      const double c = opts.factor * (imag ? opts.form.value({a, b}) : a);
      if (!std::isfinite(c))
        return false;
      value = opts.quantity < 0 ? std::hypot(value, c) : c;
      bound = std::hypot(bound, a, b);
      for (int k = 0; k < 3; ++k)
        direction[k] += c * basis[j][k];
    }
    if (imag)
      cycleBound = std::max(cycleBound, bound);
    return true;
  }
};
} // namespace

QStringList fields(vtkMultiBlockDataSet *mesh) {
  QStringList names;
  for (auto grid : blocks(mesh))
    for (bool node : {true, false}) {
      vtkDataSetAttributes *data = grid->GetPointData();
      if (!node)
        data = grid->GetCellData();
      for (int i = 0; i < data->GetNumberOfArrays(); ++i) {
        QString field = QString::fromUtf8(data->GetArrayName(i));
        if (!node && !field.startsWith("__gmp_") && cellVector(data, field)) {
          const bool complex =
              field.endsWith(".real") || field.endsWith(".imag");
          if (complex) {
            field.chop(5);
            if (field.isEmpty() || data->HasArray(field.toUtf8().constData()) ||
                !cellVector(data, field + ".real") ||
                !cellVector(data, field + ".imag"))
              continue;
          }
          const auto key = (complex ? "vphase:C:" : "vector:C:") + field;
          if (!names.contains(key))
            names << key;
          continue;
        }
        bool paired = field.endsWith("11.real");
        if (paired)
          field.chop(5);
        if (!field.endsWith("11") || field.size() <= 2)
          continue;
        field.chop(2);
        auto key = QString(paired ? "phasor:" : "tensor:") +
                   (node ? "P:" : "C:") + field;
        if (names.contains(key))
          continue;
        if (paired
                ? find(data, field, ".real")[0] && find(data, field, ".imag")[0]
                : find(data, field)[0] != nullptr)
          names << key;
      }
    }
  return names;
}

bool evaluate(vtkMultiBlockDataSet *mesh, const Options &opts,
              vtkPolyData *output, double &cycleBound) {
  cycleBound = 0;
  const bool paired = isComplex(opts.field);
  const bool vectorPlot = isCellVector(opts.field);
  if (vectorPlot && (opts.quantity < -1 || opts.quantity > 2))
    return false;
  const bool nodal = atNodes(opts.field);
  const bool direct = opts.quantity >= AllDirect;
  vtkNew<vtkPoints> points;
  points->SetDataTypeToDouble();
  vtkNew<vtkDoubleArray> axes, values, heads;
  axes->SetName("SymbolDirection");
  axes->SetNumberOfComponents(3);
  values->SetName("SymbolValue");
  heads->SetName("Compression");
  for (auto grid : blocks(mesh)) {
    auto pd = grid->GetPointData();
    vtkDataSetAttributes *data = pd;
    if (!nodal)
      data = grid->GetCellData();
    const auto count =
        nodal ? grid->GetNumberOfPoints() : grid->GetNumberOfCells();
    Six arrays{}, imag{};
    if (vectorPlot) {
      arrays[0] = cellVector(data, name(opts.field) + (paired ? ".real" : ""));
      if (paired)
        imag[0] = cellVector(data, name(opts.field) + ".imag");
    } else {
      arrays = find(data, name(opts.field), paired ? ".real" : "");
      if (paired)
        imag = find(data, name(opts.field), ".imag");
    }
    if (!arrays[0] || (paired && !imag[0]))
      continue;
    for (int j = 0; j < (vectorPlot ? 1 : 6); ++j)
      if (arrays[j]->GetNumberOfTuples() != count ||
          (paired && imag[j]->GetNumberOfTuples() != count))
        return false;
    Orientation local(data, name(opts.field));
    if ((local.first || local.second) && !local.valid(count))
      return false;
    Orientation directions(pd);
    const bool useNodes = nodal && opts.nodalAxes && directions.valid(count);
    Target target = opts.target;
    if (nodal && local.first && !target)
      target = globalAxes;
    auto vector = [&](QString suffix) {
      auto a = pd->GetArray((opts.displacement + suffix).toUtf8().constData());
      return a && a->GetNumberOfComponents() == 3 &&
                     a->GetNumberOfTuples() == grid->GetNumberOfPoints()
                 ? a
                 : nullptr;
    };
    auto u = vector(""), re = vector(".real"), im = vector(".imag");
    if (opts.warped && !u && !(re && im))
      return false;
    auto positionU =
        opts.space && opts.space->deformed ? displacements(grid) : nullptr;
    std::vector<double> weights;
    auto form = opts.form;
    if (form.mode == history::NumericForm::Phase)
      form.mode = history::NumericForm::Real;
    for (vtkIdType i = 0; i < count; ++i) {
      double p[3], delta[3] = {};
      vtkCell *cell = nullptr;
      if (nodal)
        grid->GetPoint(i, p);
      else {
        cell = grid->GetCell(i);
        if (!cell || !cell->GetNumberOfPoints())
          continue;
        weights.resize(cell->GetNumberOfPoints());
        double natural[3];
        int sub = cell->GetParametricCenter(natural);
        cell->EvaluateLocation(sub, natural, p, weights.data());
      }
      if (useNodes)
        target = directions.axes(i);
      else if (opts.space) {
        double position[] = {p[0], p[1], p[2]};
        translate(position, positionU, i, cell, weights.data());
        target = opts.space->at(position);
      }
      Frame frame;
      VectorArrow vectorArrow;
      int first = 0, last = 3;
      if (vectorPlot) {
        if (!vectorArrow.project(arrays[0], imag[0], i,
                                 target ? *target : globalAxes, opts,
                                 cycleBound))
          continue;
      } else {
        const auto source = local.axes(i);
        if (!project(arrays, imag, i, opts, frame, cycleBound, source, target,
                     local.engineering))
          continue;
        const auto &display = target ? *target : source;
        // Glyph vectors always live in the world coordinates of the viewport.
        for (int k = 0; k < 3; ++k) {
          double world[3] = {};
          for (int j = 0; j < 3; ++j)
            for (int a = 0; a < 3; ++a)
              world[j] += display[a][j] * frame.axis[a][k];
          for (int j = 0; j < 3; ++j)
            frame.axis[j][k] = world[j];
        }
        if (opts.quantity != AllPrincipal && opts.quantity != AllDirect) {
          first = direct ? opts.quantity - D11 : opts.quantity;
          if (opts.quantity == AbsMax)
            first = frame.dominant();
          if (first < 0 || first > 2)
            return false;
          last = first + 1;
        }
      }
      if (opts.warped) {
        for (int j = 0; j < (nodal ? 1 : cell->GetNumberOfPoints()); ++j) {
          auto index = nodal ? i : cell->GetPointId(j);
          const double weight = nodal ? 1. : weights[j];
          for (int c = 0; c < 3; ++c)
            delta[c] += weight * (u ? u->GetComponent(index, c)
                                    : form.value({re->GetComponent(index, c),
                                                  im->GetComponent(index, c)}));
        }
      }
      if (opts.warped && opts.rigid)
        opts.rigid->displacement(p, delta);
      for (bool warp : {true, false}) {
        if (warp ? !opts.warped : !opts.original)
          continue;
        double center[3];
        for (int j = 0; j < 3; ++j)
          center[j] = p[j] + (warp ? opts.deformation * opts.factor * delta[j]
                                   : opts.offset[j]);
        if (!std::isfinite(center[0]) || !std::isfinite(center[1]) ||
            !std::isfinite(center[2]))
          continue;
        if (vectorPlot) {
          auto arrow = vectorArrow.direction;
          if (warp && opts.rigid)
            opts.rigid->rotate(arrow.data());
          points->InsertNextPoint(center);
          axes->InsertNextTuple(arrow.data());
          values->InsertNextValue(vectorArrow.value);
          continue;
        }
        for (int k = first; k < last; ++k)
          for (int sign : {1, -1}) {
            points->InsertNextPoint(center);
            double arrow[] = {sign * frame.axis[0][k], sign * frame.axis[1][k],
                              sign * frame.axis[2][k]};
            if (warp && opts.rigid)
              opts.rigid->rotate(arrow);
            axes->InsertNextTuple(arrow);
            values->InsertNextValue(frame.value[k]);
            heads->InsertNextValue(frame.value[k] < 0. ? 1. : 0.);
          }
      }
    }
  }
  output->Initialize();
  output->SetPoints(points);
  output->GetPointData()->AddArray(axes);
  output->GetPointData()->AddArray(values);
  if (!vectorPlot)
    output->GetPointData()->AddArray(heads);
  return points->GetNumberOfPoints() > 0;
}
} // namespace gmp::tensor
#endif
