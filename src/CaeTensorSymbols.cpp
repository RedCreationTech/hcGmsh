#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeTensorSymbols.h"
#include <array>
#include <vector>
#include <vtkCell.h>
#include <vtkCellData.h>
#include <vtkDoubleArray.h>
#include <vtkMath.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkPointData.h>
#include <vtkPolyData.h>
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
Six find(vtkDataSetAttributes *data, const QString &prefix) {
  Six arrays{};
  for (int i = 0; i < 6; ++i) {
    auto a = data->GetArray((prefix + components[i]).toUtf8().constData());
    if (!a || a->GetNumberOfComponents() != 1)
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
struct Frame {
  double value[3], axis[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  bool solve(const Six &a, vtkIdType i, double factor, bool direct) {
    double c[6];
    for (int j = 0; j < 6; ++j) {
      c[j] = a[j]->GetComponent(i, 0) * factor;
      if (!std::isfinite(c[j]))
        return false;
    }
    if (direct) {
      std::copy_n(c, 3, value);
      return true;
    }
    double m[3][3] = {
        {c[0], c[3], c[4]}, {c[3], c[1], c[5]}, {c[4], c[5], c[2]}};
    double *matrix[] = {m[0], m[1], m[2]},
           *vectors[] = {axis[0], axis[1], axis[2]};
    return vtkMath::Jacobi(matrix, value, vectors);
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
        if (!field.endsWith("11") || field.size() <= 2)
          continue;
        field.chop(2);
        auto key = (node ? "tensor:P:" : "tensor:C:") + field;
        if (!names.contains(key) && find(data, field)[0])
          names << key;
      }
    }
  return names;
}

bool evaluate(vtkMultiBlockDataSet *mesh, const Options &opts,
              vtkPolyData *output) {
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
    auto arrays = find(data, name(opts.field));
    if (!arrays[0])
      continue;
    const auto count =
        nodal ? grid->GetNumberOfPoints() : grid->GetNumberOfCells();
    for (auto a : arrays)
      if (a->GetNumberOfTuples() != count)
        return false;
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
    std::vector<double> weights;
    auto form = opts.form;
    if (form.mode == history::NumericForm::Phase)
      form.mode = history::NumericForm::Real;
    for (vtkIdType i = 0; i < count; ++i) {
      Frame frame;
      if (!frame.solve(arrays, i, opts.factor, direct))
        continue;
      int first = 0, last = 3;
      if (opts.quantity != AllPrincipal && opts.quantity != AllDirect) {
        first = direct ? opts.quantity - D11 : opts.quantity;
        if (opts.quantity == AbsMax)
          first = std::abs(frame.value[2]) > std::abs(frame.value[0]) ? 2 : 0;
        if (first < 0 || first > 2)
          return false;
        last = first + 1;
      }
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
        for (int k = first; k < last; ++k)
          for (int sign : {1, -1}) {
            points->InsertNextPoint(center);
            axes->InsertNextTuple3(sign * frame.axis[0][k],
                                   sign * frame.axis[1][k],
                                   sign * frame.axis[2][k]);
            values->InsertNextValue(frame.value[k]);
            heads->InsertNextValue(frame.value[k] < 0. ? 1. : 0.);
          }
      }
    }
  }
  output->Initialize();
  output->SetPoints(points);
  for (auto a : {axes.GetPointer(), values.GetPointer(), heads.GetPointer()})
    output->GetPointData()->AddArray(a);
  return points->GetNumberOfPoints() > 0;
}
} // namespace gmp::tensor
#endif
