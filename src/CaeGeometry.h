#pragma once
#include "CaeProgress.h"
#include <BRepAdaptor_Curve.hxx>
#include <BRepBndLib.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <GCPnts_QuasiUniformDeflection.hxx>
#include <Message_ProgressIndicator.hxx>
#include <NCollection_IndexedMap.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS.hxx>
#include <vtkCellData.h>
#include <vtkIntArray.h>
#include <vtkPoints.h>
#include <vtkUnstructuredGrid.h>

namespace gmp {
// Never pass the live shape or the global Gmsh model to the display worker.
class CaeGeometry {
  class Indicator final : public Message_ProgressIndicator {
    CaeProgress &task;
    int start, span;

  public:
    Indicator(CaeProgress &t, int first, int width)
        : task(t), start(first), span(width) {}
    Standard_Boolean UserBreak() override { return task.stop.load(); }
    void Show(const Message_ProgressScope &, Standard_Boolean) override {
      task.percent = start + int(GetPosition() * span);
    }
  };

public:
  int faces = 0;
  vtkSmartPointer<vtkUnstructuredGrid> grid;
  void read(QString path, CaeProgress &task, bool build) {
    BRep_Builder builder;
    TopoDS_Shape shape;
    Handle(Indicator) progress = new Indicator(task, 1, build ? 28 : 95);
    if (!BRepTools::Read(shape, path.toUtf8().constData(), builder,
                         progress->Start()) ||
        shape.IsNull()) {
      task.error = "无法读取 BREP 几何";
      return;
    }
    if (task.stop)
      return;
    NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> faceMap,
        edgeMap, vertexMap, solids;
    TopExp::MapShapes(shape, TopAbs_FACE, faceMap);
    faces = faceMap.Extent();
    if (!faces) {
      task.error = "未找到可显示的面";
      return;
    }
    if (!build || task.stop)
      return;
    TopExp::MapShapes(shape, TopAbs_SOLID, solids);
    TopExp::MapShapes(shape, TopAbs_EDGE, edgeMap);
    TopExp::MapShapes(shape, TopAbs_VERTEX, vertexMap);
    BRepTools::Clean(shape);
    Bnd_Box bounds;
    BRepBndLib::Add(shape, bounds);
    IMeshTools_Parameters opts;
    opts.Deflection =
        qMax(1.e-7, bounds.CornerMin().Distance(bounds.CornerMax()) * 0.00025);
    opts.Angle = .18;
    progress = new Indicator(task, 30, 42);
    BRepMesh_IncrementalMesh mesh(shape, opts, progress->Start());
    if (task.stop)
      return;
    if (!mesh.IsDone()) {
      task.error = "曲面三角化失败";
      return;
    }
    grid = vtkSmartPointer<vtkUnstructuredGrid>::New();
    vtkNew<vtkPoints> points;
    points->SetDataTypeToDouble();
    grid->SetPoints(points);
    vtkNew<vtkIntArray> dims, tags, owners;
    dims->SetName("entity_dim");
    tags->SetName("entity_tag");
    owners->SetName("solid_id");
    for (auto arr : {dims.GetPointer(), tags.GetPointer(), owners.GetPointer()})
      grid->GetCellData()->AddArray(arr);
    auto point = [&](gp_Pnt p) {
      return points->InsertNextPoint(p.X(), p.Y(), p.Z());
    };
    auto add = [&](int dim, int tag, int owner,
                   std::initializer_list<vtkIdType> ids) {
      int types[] = {VTK_VERTEX, VTK_LINE, VTK_TRIANGLE};
      grid->InsertNextCell(types[dim], ids.size(), ids.begin());
      dims->InsertNextValue(dim);
      tags->InsertNextValue(tag);
      owners->InsertNextValue(owner);
    };
    QVector<int> parent(faces + 1);
    for (int i = 1; i <= solids.Extent() && !task.stop; ++i)
      for (TopExp_Explorer e(solids(i), TopAbs_FACE); e.More(); e.Next())
        parent[faceMap.FindIndex(e.Current())] = i;
    for (int i = 1; i <= faces && !task.stop; ++i) {
      task.percent = 72 + int(14. * i / faces);
      TopLoc_Location loc;
      auto f = TopoDS::Face(faceMap(i));
      auto tri = BRep_Tool::Triangulation(f, loc);
      if (tri.IsNull()) {
        task.error = QString("面 %1 缺少三角化数据").arg(i);
        return;
      }
      auto offset = points->GetNumberOfPoints() - 1;
      for (int j = 1; j <= tri->NbNodes(); ++j)
        point(tri->Node(j).Transformed(loc.Transformation()));
      for (int j = 1; j <= tri->NbTriangles(); ++j) {
        int a, b, c;
        tri->Triangle(j).Get(a, b, c);
        if (f.Orientation() == TopAbs_REVERSED)
          std::swap(b, c);
        add(2, i, parent[i], {offset + a, offset + b, offset + c});
      }
    }
    for (int i = 1; i <= edgeMap.Extent() && !task.stop; ++i) {
      task.percent = 86 + int(11. * i / edgeMap.Extent());
      auto edge = TopoDS::Edge(edgeMap(i));
      if (BRep_Tool::Degenerated(edge))
        continue;
      BRepAdaptor_Curve curve(edge);
      GCPnts_QuasiUniformDeflection samples(curve, opts.Deflection);
      if (!samples.IsDone() || !samples.NbPoints())
        continue;
      auto last = point(samples.Value(1));
      for (int j = 2; j <= samples.NbPoints(); ++j) {
        auto next = point(samples.Value(j));
        add(1, i, 0, {last, next});
        last = next;
      }
    }
    for (int i = 1; i <= vertexMap.Extent() && !task.stop; ++i)
      add(0, i, 0, {point(BRep_Tool::Pnt(TopoDS::Vertex(vertexMap(i))))});
    task.percent = 100;
  }
};
} // namespace gmp
