#pragma once

#include "CaeSectionState.h"
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <vtkCellData.h>
#include <vtkExodusIIReader.h>
#include <vtkDoubleArray.h>
#include <vtkExtractCells.h>
#include <vtkIdTypeArray.h>
#include <vtkInformation.h>
#include <vtkInformationVector.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkPointData.h>
#include <vtkStreamingDemandDrivenPipeline.h>
#include <vtkUnstructuredGrid.h>

namespace gmp {
// Keep the submesh upstream of surface extraction, probing and tensor plots.
// An interior face must become visible when its neighbour is removed.
class CaeElementReader final : public vtkExodusIIReader {
public:
  static CaeElementReader *New();
  vtkTypeMacro(CaeElementReader, vtkExodusIIReader);
  std::unique_ptr<CaeSectionState> sections;
  using Indices = std::vector<vtkIdType>;
  using Rows = std::map<int, Indices>;
  const Rows &cellRows() const { return rows; }
  const Indices &nodeRows() const { return nodes; }
  void selectRows(const Rows &next, const Indices &points) {
    if (rows != next || nodes != points) {
      rows = next;
      if (nodes.empty() != points.empty())
        SetObjectStatus(NODE_SET, 0, !points.empty());
      nodes = points;
      Modified();
    }
  }

private:
  Rows rows; // Exodus block id -> increasing local indices. Omit entire blocks.
  Indices nodes;
  static bool extract(vtkMultiBlockDataSet *blocks, unsigned index,
                      const Indices &keep) {
    auto grid = blocks && index < blocks->GetNumberOfBlocks()
                    ? vtkUnstructuredGrid::SafeDownCast(blocks->GetBlock(index))
                    : nullptr;
    if (!grid || keep.empty() || keep.back() >= grid->GetNumberOfCells())
      return false;
    vtkNew<vtkExtractCells> subset;
    subset->SetInputData(grid);
    subset->SetCellIds(keep.data(), static_cast<vtkIdType>(keep.size()));
    subset->Update();
    auto result = subset->GetOutput();
    if (result->GetNumberOfCells() != static_cast<vtkIdType>(keep.size()))
      return false;
    result->GetCellData()->RemoveArray("vtkOriginalCellIds");
    blocks->SetBlock(index, result);
    return true;
  }
  // Carry solver rows through vtkExtractCells and surface extraction. A
  // surface face and its parent volume have different VTK cell ids.
  void pickRows(vtkUnstructuredGrid *grid, unsigned block,
                const Indices *subset) {
    auto pd = grid->GetPointData();
    if (auto ids = pd->GetArray(GetImplicitNodeIdArrayName())) {
      vtkNew<vtkIdTypeArray> points;
      points->SetName("__gmp_pick_node");
      points->SetNumberOfTuples(grid->GetNumberOfPoints());
      for (vtkIdType j = 0; j < grid->GetNumberOfPoints(); ++j)
        points->SetValue(j, static_cast<vtkIdType>(ids->GetTuple1(j)) - 1);
      pd->AddArray(points);
      pd->RemoveArray(GetImplicitNodeIdArrayName());
    }
    vtkNew<vtkIdTypeArray> cells;
    cells->SetName("__gmp_pick_cell");
    cells->SetNumberOfComponents(2);
    cells->SetNumberOfTuples(grid->GetNumberOfCells());
    for (vtkIdType j = 0; j < grid->GetNumberOfCells(); ++j) {
      cells->SetValue(2 * j, block);
      cells->SetValue(2 * j + 1, subset ? subset->at(j) : j);
    }
    grid->GetCellData()->AddArray(cells);
  }
  // Exodus interleaves disp_x and disp_x_f, so VTK cannot group the
  // components. Keep both scalar fields, but never add the displacement
  // twice on nodes shared before or during geometry order conversion.
  static void mixedDisplacement(vtkUnstructuredGrid *grid) {
    auto pd = grid->GetPointData();
    auto owner = pd->GetArray("gmp_q_owner");
    if (owner && (owner->GetNumberOfComponents()!=1 ||
                  owner->GetNumberOfTuples()!=grid->GetNumberOfPoints()))
      return;
    if (pd->HasArray("disp") || !pd->HasArray("disp_x_f") ||
        (!owner && !pd->HasArray("gmp_lm_") && !pd->HasArray("resid_x_f")))
      return;
    vtkDataArray *components[6];
    int next = 0;
    for (const auto *key : {"disp_x", "disp_y", "disp_z", "disp_x_f",
                            "disp_y_f", "disp_z_f"}) {
      auto array = pd->GetArray(key);
      if (!array || array->GetNumberOfComponents() != 1 ||
          array->GetNumberOfTuples() != grid->GetNumberOfPoints())
        return;
      components[next++] = array;
    }
    vtkNew<vtkDoubleArray> u;
    u->SetName("disp");
    u->SetNumberOfComponents(3);
    u->SetNumberOfTuples(grid->GetNumberOfPoints());
    for (vtkIdType j = 0; j < grid->GetNumberOfPoints(); ++j) {
      double value[3];
      bool linear = false, quadratic = false;
      for (int k = 0; k < 3; ++k) {
        auto q = components[k]->GetTuple1(j);
        auto f = components[k + 3]->GetTuple1(j);
        linear |= f != 0;
        quadratic |= q != 0;
        value[k] = owner ? (owner->GetTuple1(j) > 0 ? q : f) : q + f;
      }
      if (!owner && linear && quadratic)
        return;
      u->SetTypedTuple(j, value);
    }
    pd->AddArray(u);
  }
  int RequestData(vtkInformation *info, vtkInformationVector **input,
                  vtkInformationVector *output) override {
    const int ok = Superclass::RequestData(info, input, output);
    if (!ok)
      return ok;
    auto data = vtkMultiBlockDataSet::GetData(output, 0);
    auto blocks = vtkMultiBlockDataSet::SafeDownCast(data->GetBlock(0));
    for (unsigned i = 0; blocks && i < blocks->GetNumberOfBlocks(); ++i)
      if (auto grid = vtkUnstructuredGrid::SafeDownCast(blocks->GetBlock(i)))
        mixedDisplacement(grid);
    // Native vertex sets need the same merged vector as the solid blocks.
    // The solver emits disp_* and disp_*_f separately even for node sets.
    if (!GetGenerateImplicitNodeIdArray() && GetNumberOfNodeSetArrays())
      for (unsigned i = 1; i < data->GetNumberOfBlocks(); ++i) {
        auto sets = vtkMultiBlockDataSet::SafeDownCast(data->GetBlock(i));
        for (unsigned j = 0; sets && j < sets->GetNumberOfBlocks(); ++j)
          if (auto grid = vtkUnstructuredGrid::SafeDownCast(sets->GetBlock(j)))
            mixedDisplacement(grid);
      }
    if (!sections && rows.empty() && nodes.empty() && !GetGenerateImplicitNodeIdArray())
      return ok;
    if (sections) {
      auto time = vtkStreamingDemandDrivenPipeline::UPDATE_TIME_STEP();
      auto metadata = output->GetInformationObject(0);
      int frame =
          metadata->Has(time) ? int(metadata->Get(time)) : GetTimeStep();
      if (!blocks || !sections->populate(blocks, frame)) {
        data->Initialize();
        return 0;
      }
    }
    // The ODB converter assigns contiguous, one-based block IDs in file order.
    for (const auto &[id, keep] : rows) {
      if (id < 1 || !extract(blocks, id - 1, keep)) {
        data->Initialize();
        return 0;
      }
    }
    if (!GetGenerateImplicitNodeIdArray())
      return ok;
    vtkCellData *fields = nullptr;
    for (unsigned i = 0; blocks && i < blocks->GetNumberOfBlocks(); ++i) {
      auto g = vtkUnstructuredGrid::SafeDownCast(blocks->GetBlock(i));
      if (!g)
        continue;
      fields = g->GetCellData();
      auto it = rows.find(i + 1);
      pickRows(g, i + 1, it == rows.end() ? nullptr : &it->second);
    }
    if (nodes.empty())
      return ok;
    // Converted files contain only element blocks and one optional vertex
    // set. Do not assume a VTK version-specific index for the latter.
    for (unsigned i = 1; i < data->GetNumberOfBlocks(); ++i) {
      auto sets = vtkMultiBlockDataSet::SafeDownCast(data->GetBlock(i));
      if (!sets || !sets->GetNumberOfBlocks() || !sets->GetBlock(0))
        continue;
      if (!extract(sets, 0, nodes))
        break;
      auto g = vtkUnstructuredGrid::SafeDownCast(sets->GetBlock(0));
      // Explicit vertices carry nodal values, never zero element stresses.
      auto cd = g->GetCellData();
      cd->Initialize();
      for (int j = 0; fields && j < fields->GetNumberOfArrays(); ++j) {
        auto src = fields->GetArray(j);
        if (!src || !src->GetName() ||
            std::string(src->GetName()) == "__gmp_pick_cell")
          continue;
        vtkSmartPointer<vtkDataArray> a;
        a.TakeReference(src->NewInstance());
        a->SetName(src->GetName());
        a->SetNumberOfComponents(src->GetNumberOfComponents());
        a->SetNumberOfTuples(g->GetNumberOfCells());
        a->Fill(src->GetDataType() == VTK_DOUBLE ||
                        src->GetDataType() == VTK_FLOAT
                    ? std::numeric_limits<double>::quiet_NaN()
                    : 0.);
        cd->AddArray(a);
      }
      pickRows(g, 0, nullptr);
      return ok;
    }
    data->Initialize();
    return 0;
  }
};
} // namespace gmp
