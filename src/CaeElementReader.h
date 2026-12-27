#pragma once

#include <map>
#include <vector>
#include <vtkCellData.h>
#include <vtkExodusIIReader.h>
#include <vtkExtractCells.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkUnstructuredGrid.h>

namespace gmp {
// Keep the submesh upstream of surface extraction, probing and tensor plots.
// An interior face must become visible when its neighbour is removed.
class CaeElementReader final : public vtkExodusIIReader {
public:
  static CaeElementReader *New();
  vtkTypeMacro(CaeElementReader, vtkExodusIIReader);
  using Rows = std::map<int, std::vector<vtkIdType>>;
  const Rows &cellRows() const { return rows; }
  void selectCells(const Rows &next) {
    if (rows != next) {
      rows = next;
      Modified();
    }
  }

private:
  Rows rows; // Exodus block id -> increasing local indices. Omit entire blocks.
  int RequestData(vtkInformation *info, vtkInformationVector **input,
                  vtkInformationVector *output) override {
    const int ok = Superclass::RequestData(info, input, output);
    if (!ok || rows.empty())
      return ok;
    auto data = vtkMultiBlockDataSet::GetData(output, 0);
    auto blocks = vtkMultiBlockDataSet::SafeDownCast(data->GetBlock(0));
    // The ODB converter assigns contiguous, one-based block IDs in file order.
    for (const auto &[id, keep] : rows) {
      auto grid =
          blocks && id > 0 && unsigned(id) <= blocks->GetNumberOfBlocks()
              ? vtkUnstructuredGrid::SafeDownCast(blocks->GetBlock(id - 1))
              : nullptr;
      if (!grid || keep.empty() || keep.back() >= grid->GetNumberOfCells()) {
        data->Initialize();
        return 0;
      }
      vtkNew<vtkExtractCells> subset;
      subset->SetInputData(grid);
      subset->SetCellIds(keep.data(), static_cast<vtkIdType>(keep.size()));
      subset->Update();
      auto result = subset->GetOutput();
      if (result->GetNumberOfCells() != static_cast<vtkIdType>(keep.size())) {
        data->Initialize();
        return 0;
      }
      result->GetCellData()->RemoveArray("vtkOriginalCellIds");
      blocks->SetBlock(id - 1, result);
    }
    return 1;
  }
};
} // namespace gmp
