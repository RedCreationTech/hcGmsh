#pragma once

#include "SketchPolyline.h"
#include "RevolutionSection.h"
#include <QWidget>
#include <gp_Pnt.hxx>
#include <gp_Vec.hxx>
#include <vtkActor.h>
#include <vtkCamera.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkNew.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkPropCollection.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkSmartPointer.h>

namespace gmp {
// A modal preview owns only its temporary actors. Do not switch the live
// document, selection, interaction style or the current Gmsh model.
class RevolutionPreview final : public QObject {
  vtkRenderer *scene_;
  vtkGenericOpenGLRenderWindow *window_;
  QWidget *overlay_;
  vtkSmartPointer<vtkCamera> saved_;
  vtkNew<vtkPoints> original_, displayed_, material_, tiltedMaterial_;
  struct Region {
    RevolutionSection frame;
    vtkIdType first, end, firstVertex, endVertex;
  };
  std::vector<Region> regions_;
  vtkActor *reference_ = nullptr;
  double lastAdvance_ = 0.;
  std::vector<vtkSmartPointer<vtkProp>> hidden_;
  std::vector<vtkSmartPointer<vtkActor>> actors_;
  vtkActor *rotation_[2]{}, *travel_[2]{};

  vtkActor *add(vtkPoints *points, vtkCellArray *lines, vtkCellArray *faces,
                const char *name, double r, double g, double b, float width) {
    points->GetData()->SetName(name);
    vtkNew<vtkPolyData> data;
    data->SetPoints(points);
    data->SetLines(lines);
    if (faces) data->SetPolys(faces);
    vtkNew<vtkPolyDataMapper> mapper;
    mapper->SetInputData(data);
    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->SetMapper(mapper);
    actor->PickableOff();
    actor->GetProperty()->SetColor(r, g, b);
    actor->GetProperty()->LightingOff();
    actor->GetProperty()->SetLineWidth(width);
    actors_.push_back(actor);
    scene_->AddActor(actor);
    return actor;
  }

  // The same world-space curve is traversed in opposite directions. Give
  // its tip a solid cone so the arrow remains legible from oblique views.
  vtkActor *arrow(std::vector<gp_Pnt> path, double size, bool axial) {
    vtkNew<vtkPoints> points;
    points->SetDataTypeToDouble();
    vtkNew<vtkCellArray> lines, faces;
    lines->InsertNextCell(static_cast<int>(path.size()));
    for (const auto &p : path)
      lines->InsertCellPoint(points->InsertNextPoint(p.X(), p.Y(), p.Z()));
    const auto tip = path.back();
    const gp_Vec dir = gp_Vec(path[path.size()-2], tip).Normalized();
    const auto base = tip.Translated(dir * -size);
    const gp_Vec u = dir.Crossed(std::abs(dir.Z()) < .9 ? gp_Vec(0,0,1) : gp_Vec(1,0,0)).Normalized();
    const gp_Vec v = dir.Crossed(u);
    const vtkIdType first = points->GetNumberOfPoints();
    for (int k = 0; k < 20; ++k) {
      const double a = k * std::acos(-1.) / 10.;
      const auto p = base.Translated((u * std::cos(a) + v * std::sin(a)) * (.38 * size));
      points->InsertNextPoint(p.X(), p.Y(), p.Z());
      const vtkIdType tri[] = {first - 1, first + k, first + (k + 1) % 20};
      faces->InsertNextCell(3, tri);
    }
    if (axial) return add(points, lines, faces, "PitchDirection", .05, .98, 1., 4);
    return add(points, lines, faces, "RevolveDirection", 1., .63, .07, 4);
  }

public:
  RevolutionPreview(vtkRenderer *scene, vtkGenericOpenGLRenderWindow *window,
                    QWidget *overlay, const SketchDocument &doc, int axisId,
                    const double *view, const double *up, bool shell)
      : scene_(scene), window_(window),
        overlay_(overlay && overlay->isVisible() ? overlay : nullptr) {
    // Keep the live camera (and its modification time) untouched. Linked
    // viewports must never adopt this temporary fit or its projection.
    saved_ = scene_->GetActiveCamera();
    vtkNew<vtkCamera> camera;
    camera->DeepCopy(saved_);
    scene_->SetActiveCamera(camera);
    if (overlay_) overlay_->hide();
    auto props = scene_->GetViewProps();
    vtkCollectionSimpleIterator it;
    props->InitTraversal(it);
    while (auto prop = props->GetNextProp(it)) {
      if (!prop->GetVisibility()) continue;
      hidden_.emplace_back(prop);
      prop->VisibilityOff();
    }
    auto points = original_.GetPointer();
    points->SetDataTypeToDouble();
    vtkNew<vtkCellArray> lines, vertices, triangles;
    material_->SetDataTypeToDouble();
    // Cache the area or length centroid of each section once. Holes move with
    // their outer boundary, while disconnected sections tilt independently.
    for (const auto &contour : revolution_contours(doc, axisId, shell)) {
      const auto first = points->GetNumberOfPoints();
      for (const int id : contour.entities)
        if (auto entity = doc.entity(id))
          append_sketch_entity(*entity, points, lines, vertices);
      const auto offset = material_->GetNumberOfPoints();
      for (const auto &p : contour.vertices)
        material_->InsertNextPoint(p.X(), p.Y(), p.Z());
      for (auto t : contour.triangles) {
        const vtkIdType ids[] = {offset + t[0], offset + t[1], offset + t[2]};
        triangles->InsertNextCell(3, ids);
      }
      regions_.push_back({contour.section, first, points->GetNumberOfPoints(),
                          offset, material_->GetNumberOfPoints()});
    }
    if (regions_.empty())
      for (const auto &e : doc.entities())
        if (!e.is_construction()) append_sketch_entity(e, points, lines, vertices);
    if (triangles->GetNumberOfCells()) {
      tiltedMaterial_->SetDataTypeToDouble();
      tiltedMaterial_->DeepCopy(material_);
      auto fill = add(tiltedMaterial_, nullptr, triangles, "RevolveMaterial", 1., .81, .24, 1);
      fill->GetProperty()->SetOpacity(.56);
    }
    displayed_->SetDataTypeToDouble();
    displayed_->DeepCopy(points);
    add(displayed_, lines, nullptr, "RevolveProfile", 1., 1., .46, 3);
    reference_ = add(points, lines, nullptr, "SketchReference", .9, .94, 1., 1);
    reference_->GetProperty()->SetOpacity(.45);
    reference_->VisibilityOff();
    const auto *axis = doc.entity(axisId);
    const auto a = axis ? axis->p1 : SketchPoint2d{0,0};
    const auto b = axis ? axis->p2 : SketchPoint2d{0,1};
    const gp_Pnt origin(a.x, a.y, 0.);
    gp_Vec d(b.x-a.x, b.y-a.y, 0.);
    if (d.Magnitude() < 1.e-12 || !points->GetNumberOfPoints()) return;
    d.Normalize();
    gp_Vec radial(d.Y(), -d.X(), 0.);
    double low = 0, high = 0, reach = 0;
    for (vtkIdType i = 0; i < points->GetNumberOfPoints(); ++i) {
      double x[3];
      points->GetPoint(i, x);
      const gp_Vec delta(origin, gp_Pnt(x[0], x[1], 0.));
      const double along = delta.Dot(d), side = delta.Dot(radial);
      if (!i || along < low) low = along;
      if (!i || along > high) high = along;
      if (std::abs(reach) < std::abs(side)) reach = side;
    }
    if (reach < 0) radial.Reverse();
    const auto tangent = d.Crossed(radial);
    const double span = std::max({std::abs(reach), high-low, 1.e-6});
    const auto middle = origin.Translated(d * ((high+low)/2));
    // Reuse the part orientation. An edge-on orbit or end-on profile needs
    // an oblique view for the two independent directions to be readable.
    gp_Vec eye(-view[0], -view[1], -view[2]);
    if (std::abs(eye.Dot(d)) < .15 || std::abs(eye.Dot(d)) > .93 || std::abs(eye.Z()) < .15)
      eye = (radial * .54 + d * .48 + gp_Vec(0,0,1)).Normalized();

    // On the screen the circular arc reaches radius * |eye.d| along the
    // projected axis. Put both pitch tips beyond that interval, so neither
    // can obscure the turn tip after a flip.
    const double radius = std::abs(reach) + span * .16;
    const double cosine = std::abs(eye.Dot(d));
    const double clearance = (radius * cosine + .22 * span) / eye.Crossed(d).Magnitude();
    const double half = std::max((high-low)/2 + .34 * span, clearance);
    vtkNew<vtkPoints> ticks;
    ticks->SetDataTypeToDouble();
    vtkNew<vtkCellArray> dash;
    for (int i = 0; i < 24; ++i) {
      dash->InsertNextCell(2);
      for (double t : {double(i), i+.58}) {
        const auto p = middle.Translated(d * (half * (t/12.-1.)));
        dash->InsertCellPoint(ticks->InsertNextPoint(p.X(), p.Y(), p.Z()));
      }
    }
    add(ticks, dash, nullptr, "RevolveAxis", .89, .93, 1., 2);
    std::vector<gp_Pnt> turn, shift{middle.Translated(d * -half), middle.Translated(d * half)};
    for (int i = 0; i <= 80; ++i) {
      const double angle = (-58. + i * 2.5) * std::acos(-1.) / 180.;
      turn.push_back(middle.Translated((radial * std::cos(angle) + tangent * std::sin(angle)) *
                                      radius));
    }
    for (int i : {0,1}) {
      rotation_[i] = arrow(turn, span*.15, false);
      travel_[i] = arrow(shift, span*.15, true);
      std::reverse(turn.begin(), turn.end());
      std::reverse(shift.begin(), shift.end());
    }

    camera->SetFocalPoint(0.,0.,0.);
    camera->SetPosition(eye.X(), eye.Y(), eye.Z());
    if (std::abs(eye.Dot(gp_Vec(up[0],up[1],up[2]))) > .97)
      camera->SetViewUp(d.X(), d.Y(), 0.);
    else
      camera->SetViewUp(up[0],up[1],up[2]);
    camera->OrthogonalizeViewUp();
    camera->ParallelProjectionOn();
    scene_->ResetCamera();
    scene_->ResetCameraClippingRange();
  }

  void show(bool reverse, bool translate, bool reversePitch, double normalPitch) {
    const double advance = translate && !regions_.empty()
                               ? (reverse == reversePitch ? normalPitch : -normalPitch)
                               : 0.;
    if (advance != lastAdvance_) {
      // Always start from the same plane. Reversing twice must not
      // accumulate rotations or change the underlying sketch.
      for (const auto &region : regions_) {
        const auto tilt = region.frame.tilt(advance);
        auto move = [&](vtkPoints *from, vtkPoints *to, vtkIdType begin, vtkIdType end) {
          for (auto i = begin; i < end; ++i) {
            double p[3];
            from->GetPoint(i, p);
            const auto q = gp_Pnt(p[0], p[1], p[2]).Transformed(tilt);
            to->SetPoint(i, q.X(), q.Y(), q.Z());
          }
        };
        move(original_, displayed_, region.first, region.end);
        move(material_, tiltedMaterial_, region.firstVertex, region.endVertex);
      }
      displayed_->Modified();
      tiltedMaterial_->Modified();
      reference_->SetVisibility(advance != 0.);
      scene_->ResetCameraClippingRange();
      lastAdvance_ = advance;
    }
    for (int i : {0,1}) {
      if (rotation_[i]) rotation_[i]->SetVisibility(i == int(reverse));
      if (travel_[i]) travel_[i]->SetVisibility(translate && i == int(reversePitch));
    }
    window_->Render();
  }

  ~RevolutionPreview() {
    for (auto &actor : actors_) scene_->RemoveActor(actor);
    for (auto &prop : hidden_) prop->VisibilityOn();
    scene_->SetActiveCamera(saved_);
    if (overlay_) overlay_->show();
    window_->Render();
  }
};
} // namespace gmp
