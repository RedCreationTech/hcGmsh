#pragma once
#include "CaeHistory.h"
#include "CaeXYWorkspace.h"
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

  QAction *maximize, *restoreAction, *deleteCurrent;
  QAction *nextPane, *previousPane, *paneEntries[2];
  std::function<bool(QString)> activate;
  QString pinned;
  int slot = 0;
  bool maximized = false;
  QList<int> previousSizes;
  bool selected = false, busy = false;
  int peerModule = 9;

  // Geometry belongs to the numbered viewport. The editable VTK/XY widgets
  // can swap roles when the user selects a different title.
  struct Placement {
    QRect normal;
    QPoint icon{-1, -1};
    bool minimized = false;
  };
  Placement positions[2];
  QWidget *desktop;
  bool floating = false;
  int dragging = -1;
  QPoint pressPoint, dragOrigin;
  struct Buttons {
    QToolButton *minimize, *zoom, *remove;
  };
  Buttons primary{}, alternate{};
  void place() {
    if (!floating)
      return;
    auto fit = [this](QRect r) {
      r.setSize(r.size().boundedTo(desktop->size()));
      r.moveLeft(qBound(0, r.left(), desktop->width() - r.width()));
      r.moveTop(qBound(0, r.top(), desktop->height() - r.height()));
      return r;
    };
    const int h = qMax(26, title->sizeHint().height());
    const int width = qMin(218, desktop->width());
    auto draw = [&](QWidget *pane, int i) {
      auto &p = positions[i];
      const bool mini = p.minimized;
      auto body = pane->layout()->itemAt(1)->widget();
      body->setVisible(!mini);
      QRect r = p.normal;
      if (mini) {
        QPoint origin = p.icon;
        if (origin.x() < 0) {
          origin = QPoint(0, desktop->height() - h);
          if (positions[1 - i].minimized && positions[1 - i].icon.x() >= 0 &&
              QRect(origin, QSize(width, h))
                  .intersects(QRect(positions[1 - i].icon, QSize(width, h))))
            origin.ry() -= h + 3;
          p.icon = origin;
        }
        r = QRect(origin, QSize(width, h));
      }
      pane->setGeometry(fit(maximized && i == slot ? desktop->rect() : r));
      pane->setVisible(!maximized || i == slot);
    };
    if (!pinned.isEmpty())
      draw(other, 1 - slot);
    draw(active, slot);
    active->raise();
  }
  void floatPanes() {
    if (floating)
      return;
    clearPick();
    // Removing one child immediately expands its neighbour in QSplitter.
    // Snapshot both rectangles before reparenting either one.
    positions[slot].normal = active->geometry();
    if (!pinned.isEmpty())
      positions[1 - slot].normal = other->geometry();
    auto move = [this](QWidget *pane) {
      pane->setParent(desktop);
      pane->setAutoFillBackground(true);
      pane->show();
    };
    move(active);
    if (!pinned.isEmpty())
      move(other);
    canvas->hide();
    floating = true;
  }
  void dockPanes() {
    if (!floating)
      return;
    floating = false;
    dragging = -1;
    auto dock = [&](QWidget *pane) {
      canvas->addWidget(pane);
      pane->layout()->itemAt(1)->widget()->show();
      pane->show();
    };
    dock(active);
    if (other && other->parentWidget() != canvas)
      dock(other);
    canvas->insertWidget(slot, active);
    canvas->show();
    if (other)
      other->setVisible(!pinned.isEmpty());
    canvas->setSizes({500, 500});
  }
  void arrange(bool cascade, Qt::Orientation axis) {
    setMaximized(false);
    clearPick();
    bool pair = !pinned.isEmpty();
    bool all =
        !positions[slot].minimized && (!pair || !positions[1 - slot].minimized);
    if (all && (!cascade || !pair)) {
      dockPanes();
      canvas->setOrientation(axis);
      canvas->setSizes({500, 500});
    } else {
      floatPanes();
      int offset = all ? qMax(30, title->sizeHint().height() + 6) : 0;
      QRect base = desktop->rect().adjusted(0, 0, -offset, -offset);
      if (!positions[slot].minimized)
        positions[slot].normal = base.translated(offset, offset);
      if (pair && !positions[1 - slot].minimized)
        positions[1 - slot].normal = base;
      place();
    }
    refresh();
  }
  void minimizePane(bool current) {
    const int index = current ? slot : 1 - slot;
    auto &p = positions[index];
    if (p.minimized && !current) {
      changePane();
      if (slot != index)
        return;
    }
    setMaximized(false);
    floatPanes();
    p.minimized = !p.minimized;
    place();
    refresh();
    w->set_project_dirty(true);
  }
  Buttons controls(QWidget *pane, QLabel *label, bool current) {
    auto layout = static_cast<QVBoxLayout *>(pane->layout());
    layout->removeWidget(label);
    auto head = new QHBoxLayout;
    head->setSpacing(0);
    layout->insertLayout(0, head);
    head->addWidget(label, 1);
    auto button = [&](QString id, QString hint, QStyle::StandardPixmap icon) {
      auto b = new QToolButton(pane);
      b->setObjectName(id);
      b->setToolTip(hint);
      b->setAccessibleName(hint);
      b->setAutoRaise(true);
      b->setFixedSize(24, 23);
      b->setIcon(b->style()->standardIcon(icon));
      head->addWidget(b);
      return b;
    };
    auto min = button(current ? "viewportMinimize" : "peerMinimize", "最小化",
                      QStyle::SP_TitleBarMinButton);
    auto zoom = button(current ? "viewportTile" : "peerMaximize", "最大化",
                       QStyle::SP_TitleBarMaxButton);
    auto del = button(current ? "viewportDelete" : "peerDelete", "删除视口",
                      QStyle::SP_TitleBarCloseButton);
    connect(min, &QToolButton::clicked, this, [this, current] {
      if (!busy)
        minimizePane(current);
    });
    connect(zoom, &QToolButton::clicked, this, [this, current] {
      if (busy)
        return;
      if (!current) {
        auto before = slot;
        changePane();
        if (before == slot)
          return;
      }
      if (pinned.isEmpty()) {
        if (positions[slot].minimized)
          minimizePane(true);
        else {
          // The single-pane shortcut also opens a second model for comparison.
          if (!w->cae_xy_->plots.current.empty())
            createViewport(Qt::Horizontal);
          else {
            peerModule = w->module_tabs_->currentIndex();
            tile(Qt::Horizontal, w->inactive_models_.empty()
                                     ? w->active_model_name_
                                     : w->inactive_models_.firstKey());
          }
          w->set_project_dirty(true);
        }
      } else if (maximized)
        restoreAction->trigger();
      else
        maximize->trigger();
    });
    connect(del, &QToolButton::clicked, this, [this, current] {
      if (busy || pinned.isEmpty())
        return;
      if (current)
        deleteCurrent->trigger();
      else {
        single();
        w->set_project_dirty(true);
      }
    });
    return {min, zoom, del};
  }
  void syncButtons(Buttons b, int i) {
    auto update = [](QToolButton *btn, QString label,
                     QStyle::StandardPixmap icon) {
      if (btn->accessibleName() == label)
        return;
      btn->setAccessibleName(label);
      btn->setToolTip(label);
      btn->setIcon(btn->style()->standardIcon(icon));
    };
    bool mini = positions[i].minimized;
    update(b.minimize, mini ? "还原" : "最小化",
           mini ? QStyle::SP_TitleBarNormalButton
                : QStyle::SP_TitleBarMinButton);
    if (maximized && i == slot)
      update(b.zoom, "还原", QStyle::SP_TitleBarNormalButton);
    else if (pinned.isEmpty() && !mini)
      update(b.zoom, "创建并垂直平铺", QStyle::SP_TitleBarUnshadeButton);
    else
      update(b.zoom, "最大化", QStyle::SP_TitleBarMaxButton);
    b.remove->setEnabled(!pinned.isEmpty());
  }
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
    if (auto xy = w->cae_xy_) {
      const auto &names = current ? xy->plots.current : xy->plots.peer;
      if (!names.empty()) {
        text = QString(zh ? "视口 %1   ·   XYPlot-%1   ·   "
                          : "Viewport %1   ·   XYPlot-%1   ·   ")
                   .arg(pos + 1) +
               names.join(" / ");
        label->setToolTip(Qt::convertFromPlainText(text));
      }
    }
    if (positions[pos].minimized)
      text = QString(zh ? "视口 %1" : "Viewport %1").arg(pos + 1);
    label->setText(label->fontMetrics().elidedText(
        text, Qt::ElideMiddle, qMax(80, label->width() - 22)));
    auto bg = current ? (selected ? "#1068a7" : "#50565e") : "#d7dce2";
    const auto style = QString("background:%1;color:%2;padding:3px 8px;")
                           .arg(bg, current ? "white" : "#233649");
    if (label->styleSheet() != style)
      label->setStyleSheet(style);
  }
  QAction *link = nullptr;
  QTimer mirror;
  vtkMTimeType observed = 0;
  bool both[2] = {true, true};
  bool shareCamera = true, shareField = true, shareFrame = true;

  bool linked() const {
    return !maximized &&
           (!w->cae_xy_ || (w->cae_xy_->plots.current.empty() &&
                            w->cae_xy_->plots.peer.empty())) &&
           link && link->isChecked() && both[0] && both[1] &&
           !pinned.isEmpty() && !busy && !w->teardown_ &&
           !w->viewer_->is_2d_mode() && !peer->is_2d_mode();
  }
  void watchActiveCamera() {
    if (!linked() || !shareCamera || !w->viewer_->renderer_ || !peer->renderer_)
      return;
    auto from = w->viewer_->renderer_->GetActiveCamera();
    if (observed == from->GetMTime())
      return;
    observed = from->GetMTime();
    auto to = peer->renderer_->GetActiveCamera();
    to->DeepCopy(from);
    peer->renderer_->ResetCameraClippingRange();
    peer->render_window_->Render();
  }
  void linkDialog() {
    auto dialog = new QDialog(w);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("联动视口管理器");
    auto layout = new QVBoxLayout(dialog);
    auto choice = [](QLayout *layout, QString text, QString name,
                     bool checked) {
      auto b = new QCheckBox(text);
      b->setChecked(checked);
      b->setObjectName(name);
      layout->addWidget(b);
      return b;
    };
    auto enabled = choice(layout, "联动视口", "linkEnabled", link->isChecked());
    auto list = new QGroupBox("参与联动的视口");
    layout->addWidget(list);
    auto panes = new QHBoxLayout(list);
    auto a = choice(panes, "视口 1", "linkFirst", both[0]);
    auto b = choice(panes, "视口 2", "linkSecond", both[1]);
    b->setEnabled(!pinned.isEmpty());
    auto group = new QGroupBox("选项");
    layout->addWidget(group);
    auto options = new QVBoxLayout(group);
    auto view =
        choice(options, "视图操作与旋转中心", "linkCamera", shareCamera);
    auto field = choice(options, "场输出", "linkField", shareField);
    auto frame = choice(options, "帧选择", "linkFrame", shareFrame);
    auto tools = new QHBoxLayout;
    options->addLayout(tools);
    for (bool all : {true, false}) {
      auto toggle = new QPushButton(all ? "全选" : "全部取消");
      toggle->setObjectName(all ? "linkAll" : "linkNone");
      toggle->setAutoDefault(false);
      tools->addWidget(toggle);
      connect(toggle, &QPushButton::clicked, dialog, [=] {
        for (auto option : {view, field, frame})
          option->setChecked(all);
      });
    }
    layout->addWidget(new QLabel("场输出与帧仅在对方有相应变量或帧时联动。"));
    auto buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    buttons->button(QDialogButtonBox::Ok)->setObjectName("linkOK");
    buttons->button(QDialogButtonBox::Cancel)->setObjectName("linkCancel");
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
      both[0] = a->isChecked();
      both[1] = b->isChecked();
      shareCamera = view->isChecked();
      shareField = field->isChecked();
      shareFrame = frame->isChecked();
      observed = 0;
      link->setChecked(enabled->isChecked());
      dialog->accept();
    });
    dialog->open();
  }

  struct SavedView {
    QString pose;
    double angle = 30;
    bool fit = true;
  };
  QMap<int, SavedView> views;
  QList<QAction *> viewActions;
  int pickingView = -1;
  void saveView(VtkViewer *source) {
    auto dialog = new QDialog(w);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("保存视图");
    auto layout = new QVBoxLayout(dialog);
    auto group = new QGroupBox("缩放与位置");
    layout->addWidget(group);
    auto options = new QVBoxLayout(group);
    auto fit = new QRadioButton("自动适配");
    auto current = new QRadioButton("保存当前位置");
    current->setObjectName("saveCurrent");
    fit->setChecked(true);
    options->addWidget(fit);
    options->addWidget(current);
    auto list = new QListWidget;
    list->setObjectName("viewNames");
    layout->addWidget(new QLabel("视图名称"));
    layout->addWidget(list);
    for (auto a : viewActions)
      list->addItem(a->text());
    list->setCurrentRow(7);
    auto buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    buttons->button(QDialogButtonBox::Ok)->setObjectName("saveViewOK");
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    const SavedView snap{camera(source),
                         source->renderer_->GetActiveCamera()->GetViewAngle(),
                         true};
    connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
      auto i = list->currentRow();
      if (i < 0)
        return;
      views[i] = snap;
      views[i].fit = fit->isChecked();
      viewActions[i]->setEnabled(true);
      dialog->accept();
    });
    dialog->open();
  }
  void chooseView(VtkViewer *target, int i) {
    if (!target->renderer_ || target->is_2d_mode()) {
      w->statusBar()->showMessage("请在三维视口使用视图工具", 3500);
      return;
    }
    if (i == 11) {
      saveView(target);
      return;
    }
    auto apply = [&](VtkViewer *dest) {
      auto renderer = dest->renderer_;
      auto c = renderer->GetActiveCamera();
      if (views.contains(i)) {
        auto saved = views.value(i);
        restoreCamera(dest, saved.pose);
        c->SetViewAngle(saved.angle);
        if (saved.fit)
          renderer->ResetCamera();
      } else {
        static const double from[][3] = {{0, 0, 1},  {0, 0, -1}, {0, 1, 0},
                                         {0, -1, 0}, {-1, 0, 0}, {1, 0, 0},
                                         {1, 1, 1}};
        const auto &p = from[i];
        c->SetFocalPoint(0, 0, 0);
        c->SetPosition(p[0], p[1], p[2]);
        c->SetViewUp(0, p[1] != 0 && p[0] == 0 ? 0 : 1, p[0] == 0 ? -p[1] : 0);
        c->OrthogonalizeViewUp();
        renderer->ResetCamera();
      }
      renderer->ResetCameraClippingRange();
      dest->render_window_->Render();
    };
    apply(target);
    if (linked() && shareCamera) {
      apply(target == peer ? w->viewer_ : peer);
      observed = w->viewer_->renderer_->GetActiveCamera()->GetMTime();
    }
  }
  void toolbar() {
    auto bar = new QToolBar("视图", w);
    bar->setObjectName("caeViewsBar");
    w->addToolBar(bar);
    bar->hide();
    if (auto menu = w->findChild<QMenu *>("toolbarVisibilityMenu"))
      menu->addAction(bar->toggleViewAction());
    auto save = w->view_menu_->addAction("保存视图…");
    save->setObjectName("saveView");
    const QStringList labels = {"前",     "后",     "顶",    "底",
                                "左",     "右",     "等轴",  "用户 1",
                                "用户 2", "用户 3", "用户 4"};
    for (int i = 0; i <= labels.size(); ++i) {
      QAction *a = save;
      if (i < labels.size()) {
        a = bar->addAction(labels[i]);
        a->setObjectName("customView" + QString::number(i));
        a->setEnabled(i < 7);
        viewActions << a;
      } else
        bar->addAction(save);
      connect(a, &QAction::triggered, this, [this, i] {
        if (pinned.isEmpty())
          chooseView(w->viewer_, i);
        else {
          pickingView = i;
          canvas->setCursor(Qt::CrossCursor);
          w->statusBar()->showMessage("单击目标视口，Esc 取消");
        }
      });
    }
    bar->addSeparator();
    bar->addAction(link);
  }
  void clearPick() {
    if (pickingView < 0)
      return;
    pickingView = -1;
    canvas->unsetCursor();
    w->statusBar()->clearMessage();
  }

  void watch(VtkViewer *viewer) {
    if (viewer == w->viewer_) {
      connect(viewer->time_slider_, &QSlider::valueChanged, this,
              [this](int frame) {
                if (linked() && shareFrame &&
                    w->module_tabs_->currentIndex() == 11 && peerModule == 11 &&
                    frame >= 0 && frame < peer->time_step_count())
                  peer->set_time_step_index(frame);
              });
      connect(viewer->array_combo_, &QComboBox::currentIndexChanged, this,
              [this, viewer] {
                if (!linked() || !shareField ||
                    w->module_tabs_->currentIndex() != 11 || peerModule != 11)
                  return;
                auto value = viewer->array_combo_->currentData();
                int i = peer->array_combo_->findData(value);
                if (value.isValid() && i >= 0)
                  peer->array_combo_->setCurrentIndex(i);
              });
    }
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
    alternate = controls(other, secondary, false);
    auto body = new QWidget(other);
    auto content = new QVBoxLayout(body);
    content->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(body, 1);
    peer = new VtkViewer(body);
    peer->setObjectName("caePeerViewer");
    watch(peer);
    peer->control_nav_->parentWidget()->hide();
    peer->set_result_history_enabled(false);
    peer->setMinimumSize(0, 0);
    peer->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    content->addWidget(peer, 1);
    w->cae_xy_->attachPeer(peer);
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
    dockPanes();
    positions[0] = positions[1] = {};
    ensurePeer();
    maximized = false;
    slot = side;
    auto xy = w->cae_xy_;
    if (xy->slot != side)
      xy->styles[side] = xy->styles[xy->slot];
    xy->slot = side;
    xy->plots.peer.clear();
    xy->styles[1 - side] = {};
    xy->renderPlots();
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
  void createViewport(Qt::Orientation axis) {
    auto xy = w->cae_xy_;
    if (!w->database_models().contains(w->active_model_name_))
      return;
    tile(axis, w->active_model_name_, 1);
    xy->styles[0] = xy->styles[1];
    xy->plots.peer = xy->plots.current;
    xy->renderPlots();
  }
  void setMaximized(bool on) {
    if (pinned.isEmpty() || maximized == on)
      return;
    clearPick();
    maximized = on;
    if (floating) {
      positions[slot].minimized = false;
      place();
      refresh();
      return;
    }
    if (on) {
      previousSizes = canvas->sizes();
      other->hide();
    } else {
      other->show();
      canvas->setSizes(previousSizes);
    }
    refresh();
  }
  void changePane() {
    if (busy || pinned.isEmpty())
      return;
    QScopedValueRollback<bool> lock(busy, true);
    auto xy = w->cae_xy_;
    // Moving the editable VTK pipeline emits transient model and source
    // changes.
    QScopedValueRollback<bool> exchange(xy->exchanging, true);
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
    if (floating)
      place();
    else
      canvas->insertWidget(slot, active);
    w->module_tabs_->setCurrentIndex(peerModule);
    peerModule = tab;
    loadPeer(settings, pose);
    peer->set_time_step_index(oldTime);
    w->viewer_->set_time_step_index(time);
    restoreCamera(w->viewer_, nextPose);
    selected = true;
    xy->slot = slot;
    xy->plots.current.swap(xy->plots.peer);
    xy->renderPlots();
    if (xy->plots.current.empty())
      w->viewer_->vtk_widget_->setFocus();
    else
      xy->chart->setFocus();
  }
  void single() {
    clearPick();
    dockPanes();
    positions[0] = positions[1] = {};
    if (other) {
      other->hide();
      peer->clear_stage_data();
    }
    slot = 0;
    selected = false;
    pinned.clear();
    maximized = false;
    if (auto xy = w->cae_xy_) {
      xy->styles[0] = xy->styles[xy->slot];
      xy->styles[1] = {};
      xy->slot = 0;
      xy->plots.peer.clear();
      xy->renderPlots();
    } else
      refresh();
  }
  QVariantMap capture() const {
    if (pinned.isEmpty())
      return {};
    return {{"other_model", pinned},
            {"other_job", secondary->property("job")},
            {"other_array", peer->array_combo_->currentData()},
            {"active_side", slot},
            {"maximized", maximized},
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
    if (w->cae_xy_) {
      w->cae_xy_->restoreView();
      w->cae_xy_->styles[0] = {};
    }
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
    setMaximized(layout.value("maximized").toBool());
  }
  bool eventFilter(QObject *o, QEvent *e) override {
    if (busy || w->teardown_)
      return false;
    // Some native menus and tab widgets consume Ctrl+Tab as focus traversal.
    // Limit the fallback to this workspace, leaving dialogs and popups alone.
    if (e->type() == QEvent::KeyPress && nextPane->isEnabled() &&
        !QApplication::activeModalWidget() &&
        !QApplication::activePopupWidget()) {
      auto target = qobject_cast<QWidget *>(o);
      auto key = static_cast<QKeyEvent *>(e);
      if (target && target->window() == w &&
          nextPane->shortcuts().contains(QKeySequence(key->keyCombination()))) {
        nextPane->trigger();
        return true;
      }
    }
    if (o == desktop && e->type() == QEvent::Resize && floating)
      place();
    if (floating && (o == title || o == secondary) && !maximized &&
        pickingView < 0) {
      if (e->type() == QEvent::MouseButtonPress) {
        auto m = static_cast<QMouseEvent *>(e);
        if (m->button() == Qt::LeftButton) {
          dragging = o == title ? slot : 1 - slot;
          pressPoint = m->globalPosition().toPoint();
          dragOrigin = (o == title ? active : other)->pos();
        }
      } else if (e->type() == QEvent::MouseMove && dragging == slot) {
        auto m = static_cast<QMouseEvent *>(e);
        if (m->buttons().testFlag(Qt::LeftButton)) {
          auto point = dragOrigin + m->globalPosition().toPoint() - pressPoint;
          auto &p = positions[slot];
          if (p.minimized)
            p.icon = QPoint(qMax(0, point.x()), point.y());
          else
            p.normal.moveTopLeft(point);
          place();
          if (p.minimized)
            p.icon = active->pos();
          else
            p.normal.moveTopLeft(active->pos());
          return true;
        }
      } else if (e->type() == QEvent::MouseButtonRelease)
        dragging = -1;
    }
    if (pickingView >= 0) {
      if (e->type() == QEvent::KeyPress &&
          static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
        clearPick();
        return true;
      }
      if (e->type() == QEvent::MouseButtonPress &&
          static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton) {
        VtkViewer *target =
            (o == w->viewer_->vtk_widget_ || o == title)         ? w->viewer_
            : peer && (o == peer->vtk_widget_ || o == secondary) ? peer
                                                                 : nullptr;
        const int selection = pickingView;
        clearPick();
        if (target) {
          chooseView(target, selection);
          return true;
        }
      }
    }
    if (e->type() == QEvent::Resize && (o == title || o == secondary))
      QTimer::singleShot(0, this, [this] { refresh(); });
    if (e->type() == QEvent::MouseButtonPress &&
        static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton) {
      if (!pinned.isEmpty() && (o == secondary || o == peer->vtk_widget_ ||
                                o == other || o == w->cae_xy_->peerChart)) {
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
    desktop = canvas->parentWidget();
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
        createViewport(Qt::Horizontal);
      else
        w->statusBar()->showMessage("当前支持两个视口", 3500);
    });
    auto cascade = action("级联", "viewportCascade",
                          [this] { arrange(true, canvas->orientation()); });
    for (auto axis : {Qt::Horizontal, Qt::Vertical})
      action(axis == Qt::Horizontal ? "垂直平铺" : "水平平铺",
             axis == Qt::Horizontal ? "tileVertically" : "tileHorizontally",
             [this, axis] { arrange(false, axis); });
    maximize = action("最大化当前视口", "viewportMaximize",
                      [this] { setMaximized(true); });
    restoreAction = action("还原当前视口", "viewportRestore", [this] {
      if (positions[slot].minimized)
        minimizePane(true);
      else
        setMaximized(false);
    });
    deleteCurrent = action("删除当前视口", "viewportDeleteCurrent", [this] {
      if (pinned.isEmpty())
        return;
      setMaximized(false);
      const int before = slot;
      changePane();
      if (slot != before)
        single();
    });
    menu->addSeparator();
    link = menu->addAction("联动视口");
    link->setObjectName("linkViewports");
    link->setCheckable(true);
    connect(&mirror, &QTimer::timeout, this, [this] { watchActiveCamera(); });
    connect(link, &QAction::toggled, this, [this](bool on) {
      observed = 0;
      if (on)
        mirror.start(33);
      else
        mirror.stop();
    });
    auto manager = menu->addAction("联动视口管理器…");
    manager->setObjectName("linkManager");
    connect(manager, &QAction::triggered, this, [this] { linkDialog(); });
    menu->addSeparator();
    auto select = [this](int index) {
      if (index != slot && !pinned.isEmpty()) {
        setMaximized(false);
        changePane();
      }
      selected = false;
      refresh();
    };
    auto cycle = [this, select] { select(1 - slot); };
    nextPane = action("下一视口", "viewportNext", cycle);
    previousPane = action("上一视口", "viewportPrevious", cycle);
#ifdef Q_OS_MACOS
    nextPane->setShortcut(QKeySequence(Qt::META | Qt::Key_Tab));
#else
    nextPane->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Tab),
                            QKeySequence(Qt::CTRL | Qt::Key_F6)});
#endif
    menu->addSeparator();
    for (int i = 0; i < 2; ++i) {
      auto entry = action(QString("视口 %1").arg(i + 1),
                          QString("selectViewport%1").arg(i + 1),
                          [select, i] { select(i); });
      entry->setCheckable(true);
      paneEntries[i] = entry;
    }
    toolbar();
    w->findChild<QToolBar *>("caeViewsBar")->addAction(cascade);
    primary = controls(active, title, true);
    connect(menu, &QMenu::aboutToShow, this, [=] {
      create->setEnabled(pinned.isEmpty());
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
    nextPane->setEnabled(!pinned.isEmpty());
    previousPane->setEnabled(!pinned.isEmpty());
    paneEntries[1]->setVisible(!pinned.isEmpty());
    for (int i = 0; i < 2; ++i)
      paneEntries[i]->setChecked(i == slot);
    syncButtons(primary, slot);
    if (!pinned.isEmpty())
      syncButtons(alternate, 1 - slot);
    maximize->setEnabled(!pinned.isEmpty() && !maximized);
    restoreAction->setEnabled(maximized || positions[slot].minimized);
    deleteCurrent->setEnabled(!pinned.isEmpty());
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
