#pragma once

#include <limits>
#include <map>
#include <vector>
#include <vtkCellData.h>
#include <vtkExodusIIReader.h>
#include <vtkExtractCells.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkPointData.h>
#include <vtkUnstructuredGrid.h>

namespace gmp {
// Keep the submesh upstream of surface extraction, probing and tensor plots.
// An interior face must become visible when its neighbour is removed.
class CaeElementReader final : public vtkExodusIIReader {
public:
  static CaeElementReader *New();
  vtkTypeMacro(CaeElementReader, vtkExodusIIReader);
  using Indices = std::vector<vtkIdType>;
  using Rows = std::map<int, Indices>;
  const Rows &cellRows() const { return rows; }
  const Indices &nodeRows() const { return nodes; }
  const auto &connectedNodes() const { return connected; }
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
  std::vector<vtkSmartPointer<vtkDataArray>> connected;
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
  int RequestData(vtkInformation *info, vtkInformationVector **input,
                  vtkInformationVector *output) override {
    const int ok = Superclass::RequestData(info, input, output);
    connected.clear();
    if (!ok ||
        (rows.empty() && nodes.empty() && !GetGenerateImplicitNodeIdArray()))
      return ok;
    auto data = vtkMultiBlockDataSet::GetData(output, 0);
    auto blocks = vtkMultiBlockDataSet::SafeDownCast(data->GetBlock(0));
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
      auto pd = g->GetPointData();
      if (auto ids = pd->GetArray(GetImplicitNodeIdArrayName())) {
        connected.emplace_back(ids);
        pd->RemoveArray(GetImplicitNodeIdArrayName());
      }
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
      g->GetPointData()->RemoveArray(GetImplicitNodeIdArrayName());
      // Explicit vertices carry nodal values, never zero element stresses.
      auto cd = g->GetCellData();
      cd->Initialize();
      for (int j = 0; fields && j < fields->GetNumberOfArrays(); ++j) {
        auto src = fields->GetArray(j);
        if (!src || !src->GetName())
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
      return ok;
    }
    data->Initialize();
    return 0;
  }
};
} // namespace gmp
