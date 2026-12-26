#pragma once
#include "CaeHistory.h"
#include "gmp/L10n.h"
#include "gmp/MainWindow.h"
#include "gmp/PropertyEditor.h"
#include "gmp/VtkViewer.h"
#include <QVTKOpenGLNativeWidget.h>
#include <QtWidgets>
#include <vtkCamera.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkRenderer.h>

namespace gmp {
// Only the current pane can issue model edits. The second pane has its own
// VTK pipeline, camera and file, never a screenshot or a second model session.
class CaeViewports final : public QObject {
  MainWindow *w;
  QSplitter *canvas;
  QWidget *active, *other = nullptr;
  QLabel *title, *secondary = nullptr;
  VtkViewer *peer = nullptr;
  QToolButton *toggle;
  std::function<bool(QString)> activate;
  QString pinned;
  int slot = 0;
  bool selected = false, busy = false;
  int peerModule = 9;

  static QString camera(VtkViewer *view) {
    auto c = view->renderer_->GetActiveCamera();
    QStringList state;
    for (auto v : {c->GetPosition(), c->GetFocalPoint(), c->GetViewUp()})
      for (int n = 0; n < 3; ++n)
        state << QString::number(v[n], 'g', 17);
    state << QString::number(c->GetParallelScale(), 'g', 17)
          << QString::number(c->GetParallelProjection());
    return state.join(',');
  }
  static void restoreCamera(VtkViewer *view, const QString &text) {
    auto parts = text.split(',');
    if (parts.size() != 11)
      return;
    double p[11];
    for (int i = 0; i < 11; ++i) {
      bool ok;
      p[i] = parts[i].toDouble(&ok);
      if (!ok || !qIsFinite(p[i]))
        return;
    }
    if (p[9] <= 0)
      return;
    auto c = view->renderer_->GetActiveCamera();
    c->SetPosition(p);
    c->SetFocalPoint(p + 3);
    c->SetViewUp(p + 6);
    c->SetParallelScale(p[9]);
    c->SetParallelProjection(p[10] != 0);
    view->renderer_->ResetCameraClippingRange();
    view->render_window_->Render();
  }
  void caption(QLabel *label, int pos, QString model, VtkViewer *view,
               bool current) {
    QString file = view->current_file();
    const bool zh = l10n::current_language() == l10n::Language::Chinese;
    const QString name =
        QString(zh ? "视口 %1   ·   模型 %2" : "Viewport %1   ·   Model %2")
            .arg(pos + 1)
            .arg(model);
    QString job;
    QVariantMap result;
    if (!file.isEmpty() && other && other->isVisible()) {
      if (model == w->active_model_name_) {
        if (auto root = w->find_root_item("Jobs"))
          for (int i = 0; i < root->childCount(); ++i) {
            auto row = root->child(i);
            if (row->data(0, PropertyEditor::kParamsRole)
                    .toMap()
                    .value("exodus") == file) {
              job = row->text(0);
              result = row->data(0, PropertyEditor::kParamsRole).toMap();
              break;
            }
          }
      } else {
        auto m = w->inactive_models_.constFind(model);
        if (m != w->inactive_models_.cend())
          for (const auto &e : m->model_entries)
            if (e.kind == "Jobs" && e.params.value("exodus") == file) {
              job = e.name;
              result = e.params;
              break;
            }
      }
    }
    const QString source = job.isEmpty() ? QFileInfo(file).fileName() : job;
    label->setProperty("job", job);
    label->setProperty("model", model);
    label->setProperty("source", file);
    auto field = view->array_combo_->currentData().toString().section(':', -1);
    auto contract =
        QJsonDocument::fromJson(result.value("units").toByteArray()).object();
    auto unit = history::unit(contract, field);
    if (field == "T")
      unit = contract["temperature"].toString();
    if (field.startsWith("disp", Qt::CaseInsensitive))
      unit = contract["length"].toString();
    label->setProperty("unit", unit);
    label->setProperty("field", field);
    label->setProperty("frame", view->current_time_step_index());
    label->setToolTip(QStringList{name, job, result.value("job_id").toString(),
                                  result.value("input").toString(), file,
                                  result.value("units").toString()}
                          .join("\n"));
    auto text = name;
    if (!source.isEmpty() && other && other->isVisible())
      text = QString(zh ? "视口 %1   ·   %2   ·   模型 %3" : "Viewport %1   ·   %2   ·   Model %3")
                 .arg(pos + 1).arg(source, model);
    if (!job.isEmpty())
      text += QString("  ·  %1 %2  ·  F%3")
                  .arg(field, unit)
                  .arg(view->current_time_step_index());
    label->setText(label->fontMetrics().elidedText(
        text, Qt::ElideMiddle, qMax(80, label->width() - 22)));
    auto bg = current ? (selected ? "#1068a7" : "#50565e") : "#d7dce2";
    const auto style = QString("background:%1;color:%2;padding:3px 8px;")
                           .arg(bg, current ? "white" : "#233649");
    if (label->styleSheet() != style)
      label->setStyleSheet(style);
  }
  void watch(VtkViewer *viewer) {
    auto changed = [this] {
      if (!busy && !pinned.isEmpty())
        refresh();
    };
    connect(viewer->time_slider_, &QSlider::valueChanged, this, changed);
    connect(viewer->array_combo_, &QComboBox::currentIndexChanged, this,
            changed);
  }
  void ensurePeer() {
    if (peer)
      return;
    other = new QWidget(canvas);
    other->setObjectName("caePeerPane");
    other->setMinimumWidth(100);
    auto layout = new QVBoxLayout(other);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    secondary = new QLabel;
    secondary->setObjectName("caePeerTitle");
    secondary->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    secondary->setTextFormat(Qt::PlainText);
    layout->addWidget(secondary);
    peer = new VtkViewer(other);
    peer->setObjectName("caePeerViewer");
    watch(peer);
    peer->control_nav_->parentWidget()->hide();
    peer->set_result_history_enabled(false);
    peer->setMinimumSize(0, 0);
    peer->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    layout->addWidget(peer, 1);
    canvas->addWidget(other);
  }
  void loadPeer(const QVariantMap &settings, const QString &pose) {
    peer->clear_stage_data();
    auto file = settings.value("current_file").toString();
    if (QFileInfo(file).isFile()) {
      peer->apply_viewer_settings(settings);
      peer->set_part_presentation(peerModule != 11 && peerModule != 12,
                                  peerModule == 9);
      restoreCamera(peer, pose);
    }
    refresh();
  }
  void tile(Qt::Orientation axis, QString name, int side = 0,
            QString pose = {}) {
    if (!w->database_models().contains(name))
      return;
    ensurePeer();
    slot = side;
    pinned = name;
    canvas->setOrientation(axis);
    canvas->insertWidget(slot, active);
    other->show();
    canvas->setSizes({500, 500});
    peer->init_vtk();
    w->viewer_->init_vtk();
    if (name == w->active_model_name_) {
      peerModule = w->module_tabs_->currentIndex();
      loadPeer(w->viewer_->viewer_settings(),
               pose.isEmpty() ? camera(w->viewer_) : pose);
    } else {
      const auto &model = w->inactive_models_.constFind(name).value();
      auto settings = model.viewer_settings;
      if ((peerModule == 9 ||
           (peerModule != 11 && peerModule != 12 &&
            !QFileInfo(settings.value("current_file").toString()).isFile())) &&
          QFileInfo(model.mesh_snapshot.mesh_path).isFile())
        settings["current_file"] = model.mesh_snapshot.mesh_path;
      loadPeer(settings, pose);
      // When opening a new pair, align by output time, never by frame
      // number. Restoring a saved layout still honors both saved frames.
      auto source = w->viewer_;
      int frame = source->current_time_step_index();
      if (peerModule == 11 && frame >= 0 &&
          frame < int(source->time_steps_.size())) {
        for (int i = 0; i < int(peer->time_steps_.size()); ++i) {
          if (peer->time_steps_[i] != source->time_steps_[frame])
            continue;
          peer->set_time_step_index(i);
          break;
        }
      }
    }
    refresh();
  }
  void changePane() {
    if (busy || pinned.isEmpty())
      return;
    QScopedValueRollback<bool> lock(busy, true);
    auto old = w->active_model_name_;
    auto file = peer->current_file();
    auto time = peer->current_time_step_index();
    auto oldTime = w->viewer_->current_time_step_index();
    auto pose = camera(w->viewer_), nextPose = camera(peer);
    const auto settings = w->viewer_->viewer_settings();
    int tab = w->module_tabs_->currentIndex();
    if (!activate(pinned))
      return;
    if (pinned == old || (peerModule == 9 && !file.isEmpty() &&
                          file != w->viewer_->current_file()))
      w->viewer_->apply_viewer_settings(peer->viewer_settings());
    pinned = old;
    slot = 1 - slot;
    canvas->insertWidget(slot, active);
    w->module_tabs_->setCurrentIndex(peerModule);
    peerModule = tab;
    loadPeer(settings, pose);
    peer->set_time_step_index(oldTime);
    w->viewer_->set_time_step_index(time);
    restoreCamera(w->viewer_, nextPose);
    selected = true;
    refresh();
    w->viewer_->vtk_widget_->setFocus();
  }
  void single() {
    if (other) {
      other->hide();
      peer->clear_stage_data();
    }
    slot = 0;
    selected = false;
    pinned.clear();
    refresh();
  }
  QVariantMap capture() const {
    if (pinned.isEmpty())
      return {};
    return {{"other_model", pinned},
            {"other_job", secondary->property("job")},
            {"other_array", peer->array_combo_->currentData()},
            {"active_side", slot},
            {"horizontal", canvas->orientation() == Qt::Vertical},
            {"camera", camera(w->viewer_)},
            {"other_camera", camera(peer)},
            {"module", w->module_tabs_->currentIndex()},
            {"other_module", peerModule},
            {"time", w->viewer_->current_time_step_index()},
            {"other_time", peer->current_time_step_index()}};
  }
  void restore(const QVariantMap &layout) {
    single();
    auto name = layout.value("other_model").toString();
    if (name.isEmpty() || !w->database_models().contains(name))
      return;
    int tab = layout.value("module", 9).toInt();
    if (w->module_selector_->findData(tab) >= 0)
      w->module_tabs_->setCurrentIndex(tab);
    peerModule = layout.value("other_module", 9).toInt();
    if (w->module_selector_->findData(peerModule) < 0)
      peerModule = 9;
    tile(layout.value("horizontal").toBool() ? Qt::Vertical : Qt::Horizontal,
         name, layout.value("active_side").toInt() == 1,
         layout.value("other_camera").toString());
    if (name == w->active_model_name_ &&
        !layout.value("other_job").toString().isEmpty()) {
      auto root = w->find_root_item("Jobs");
      QString file;
      for (int i = 0; root && i < root->childCount(); ++i) {
        auto r = root->child(i);
        if (r->text(0) == layout.value("other_job").toString())
          file = r->data(0, PropertyEditor::kParamsRole)
                     .toMap()
                     .value("exodus")
                     .toString();
      }
      if (!QFileInfo(file).isFile()) {
        single();
        return;
      }
      loadPeer(
          {{"current_file", file}, {"array_key", layout.value("other_array")}},
          layout.value("other_camera").toString());
    }
    peer->set_time_step_index(layout.value("other_time").toInt());
    w->viewer_->set_time_step_index(layout.value("time").toInt());
    restoreCamera(w->viewer_, layout.value("camera").toString());
  }
  bool eventFilter(QObject *o, QEvent *e) override {
    if (busy || w->teardown_)
      return false;
    if (e->type() == QEvent::Resize && (o == title || o == secondary))
      QTimer::singleShot(0, this, [this] { refresh(); });
    if (e->type() == QEvent::MouseButtonPress &&
        static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton) {
      if (!pinned.isEmpty() &&
          (o == secondary || o == peer->vtk_widget_ || o == other)) {
        changePane();
        return true;
      }
      bool now = o == title;
      if (now != selected) {
        selected = now;
        refresh();
      }
    }
    return false;
  }

public:
  CaeViewports(MainWindow *host, std::function<bool(QString)> fn)
      : QObject(host), w(host), activate(std::move(fn)) {
    canvas = w->findChild<QSplitter *>("caeCanvas");
    active = canvas->widget(0);
    title = active->findChild<QLabel *>("caeViewportTitle");
    watch(w->viewer_);
    auto menu = new QMenu("视口", w);
    menu->setObjectName("viewportMenu");
    w->menuBar()->insertMenu(w->view_menu_->menuAction(), menu);
    auto action = [&](QString label, QString key, auto fn) {
      auto a = menu->addAction(label);
      a->setObjectName(key);
      connect(a, &QAction::triggered, this, [this, fn] {
        if (busy)
          return;
        fn();
        w->set_project_dirty(true);
      });
      return a;
    };
    auto create = action("创建", "viewportCreate", [this] {
      if (pinned.isEmpty())
        tile(Qt::Horizontal, w->active_model_name_);
      else
        w->statusBar()->showMessage("当前支持两个视口", 3500);
    });
    for (auto axis : {Qt::Horizontal, Qt::Vertical})
      action(axis == Qt::Horizontal ? "垂直平铺" : "水平平铺",
             axis == Qt::Horizontal ? "tileVertically" : "tileHorizontally",
             [this, axis] {
               if (!pinned.isEmpty()) {
                 canvas->setOrientation(axis);
                 canvas->setSizes({500, 500});
                 return;
               }
               peerModule = w->module_tabs_->currentIndex();
               tile(axis, w->inactive_models_.empty()
                              ? w->active_model_name_
                              : w->inactive_models_.firstKey());
             });
    auto maximize =
        action("最大化当前视口", "viewportMaximize", [this] { single(); });
    toggle = new QToolButton(title->parentWidget());
    toggle->setObjectName("viewportTile");
    toggle->setToolTip("垂直平铺或最大化当前视口");
    auto head = new QHBoxLayout;
    head->setSpacing(0);
    auto layout = qobject_cast<QVBoxLayout *>(active->layout());
    layout->removeWidget(title);
    layout->insertLayout(0, head);
    head->addWidget(title, 1);
    head->addWidget(toggle);
    connect(toggle, &QToolButton::clicked, this, [this, menu, maximize] {
      if (pinned.isEmpty())
        menu->findChild<QAction *>("tileVertically")->trigger();
      else
        maximize->trigger();
    });
    connect(menu, &QMenu::aboutToShow, this, [=] {
      create->setEnabled(pinned.isEmpty());
      maximize->setEnabled(!pinned.isEmpty());
    });
    w->capture_viewports_ = [this] { return capture(); };
    w->restore_viewports_ = [this](const QVariantMap &m) { restore(m); };
    w->refresh_viewport_titles_ = [this] { refresh(); };
    connect(w->viewer_, &VtkViewer::viewportSourceChanging, this,
            [this] { QTimer::singleShot(0, this, [this] { refresh(); }); });
    qApp->installEventFilter(this);
    refresh();
  }
  void refresh() {
    if (w->teardown_)
      return;
    toggle->setText(pinned.isEmpty() ? "平铺" : "最大化");
    caption(title, slot, w->active_model_name_, w->viewer_, true);
    if (!pinned.isEmpty())
      caption(secondary, 1 - slot, pinned, peer, false);
  }
  bool tileResult(QString file) {
    if (!QFileInfo(file).isFile())
      return false;
    tile(Qt::Horizontal, w->active_model_name_);
    loadPeer({{"current_file", file},
              {"array_key", w->viewer_->array_combo_->currentData()}},
             camera(w->viewer_));
    if (peer->current_file() != file) {
      single();
      return false;
    }
    peer->set_time_step_index(peer->time_step_count() - 1);
    w->set_project_dirty(true);
    refresh();
    return true;
  }
  bool activatePinned(const QString &name) {
    if (busy || name != pinned || name == w->active_model_name_)
      return false;
    changePane();
    return true;
  }
  void rename(QString from, QString to) {
    if (pinned != from)
      return;
    if (to.isEmpty())
      single();
    else {
      pinned = to;
      refresh();
    }
  }
};
} // namespace gmp
