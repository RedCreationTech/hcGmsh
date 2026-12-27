#pragma once
#include <cmath>
#include <vtkCamera.h>
#include <vtkDataSet.h>
#include <vtkMatrix4x4.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>

namespace gmp {
inline vtkIdType frontNode(vtkRenderer *renderer, vtkDataSet *surfaceGrid,
                           vtkIdType id) {
  if (!surfaceGrid || id < 0 || id >= surfaceGrid->GetNumberOfPoints())
    return -1;
  auto size = renderer->GetRenderWindow()->GetSize();
  // At a silhouette the ray can miss the face by a fraction of a pixel.
  // vtkPointPicker can then return the back vertex. Resolve only projected
  // ties, keeping the picker's original lateral hit and snap tolerance.
  auto camera = renderer->GetActiveCamera();
  auto transform = camera->GetCompositeProjectionTransformMatrix(
      renderer->GetTiledAspectRatio(), 0., 1.);
  auto projectVertex = [&](vtkIdType i, double *q) {
    double point[4] = {0., 0., 0., 1.};
    surfaceGrid->GetPoint(i, point);
    transform->MultiplyPoint(point, q);
    if (q[3] <= 0. || q[2] < 0. || q[2] > q[3])
      return false;
    for (int j = 0; j < 3; ++j)
      q[j] /= q[3];
    return true;
  };
  double anchor[4];
  if (!projectVertex(id, anchor))
    return -1;
  double nearest = anchor[2];
  for (vtkIdType i = 0; i < surfaceGrid->GetNumberOfPoints(); ++i) {
    double q[4];
    if (!projectVertex(i, q) || q[2] >= nearest)
      continue;
    // NDC width is two units. Limit each difference to half a device pixel.
    if (std::abs(q[0] - anchor[0]) * size[0] <= 1. &&
        std::abs(q[1] - anchor[1]) * size[1] <= 1.) {
      nearest = q[2];
      id = i;
    }
  }
  return id;
}
} // namespace gmp
