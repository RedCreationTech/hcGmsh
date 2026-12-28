#pragma once
#include "CaeActiveFrames.h"
#include "CaeAnimation.h"
#include "CaeCameraMotion.h"
#include <optional>
#include "CaeHistory.h"
#include "CaeOdbReader.h"
#include "CaeResultValue.h"
#include "CaeTensorSymbols.h"
#include "CaeXYWorkspace.h"
#include "gmp/L10n.h"
#include "gmp/MainWindow.h"
#include "gmp/PropertyEditor.h"
#include "gmp/VtkViewer.h"
#include <QVTKOpenGLNativeWidget.h>
#include <QtWidgets>
#include <climits>
#include <utility>
#include <vtkCamera.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkWeakPointer.h>

namespace gmp {
// Only the current pane can issue model edits. Each peer has its own
// VTK pipeline, camera and file, never a screenshot or a second model session.
class CaeViewports final : public QObject {
  MainWindow *w;
  QSplitter *canvas;
  QWidget *active;
  QLabel *title;

  QAction *maximize, *restoreAction, *deleteCurrent;
  QAction *nextPane, *previousPane;
  std::function<bool(QString)> activate;

  int slot = 0;
  bool maximized = false;
  QList<int> previousSizes;
  bool selected = false, busy = false;

  // Geometry belongs to the numbered viewport. The editable VTK/XY widgets
  // can swap roles when the user selects a different title.
  struct Placement {
    QRect normal;
    QPoint icon{-1, -1};
    bool minimized = false;
  };
  QMap<int, Placement> positions{{0, {}}};
  QWidget *desktop;
  bool floating = false;
  int dragging = -1;
  QPoint pressPoint, dragOrigin;
  struct Buttons {
    QToolButton *minimize, *zoom, *remove;
    QLabel *chain;
  };
  struct Peer {
    QWidget *pane = nullptr;
    QLabel *label = nullptr;
    VtkViewer *viewer = nullptr;
    QWidget *chart = nullptr;
    Buttons buttons{};
    int module = 9;
    QString model;
  };
  // A number identifies a viewport even when the editable pipeline moves.
  // A single dormant viewer can be reused when toggling result comparisons.
  QMap<int, Peer> peers;
  Peer spare;
  Buttons primary{};
  QMap<int, QAction *> entries;
  QMenu *menu;
  int nextId = 1;
  int allocateId() {
    // Imported viewport numbers can be sparse or near the integer limit.
    if (nextId >= INT_MAX - 1)
      nextId = 0;
    while (positions.contains(nextId))
      ++nextId;
    return nextId++;
  }
  QWidget *panel(int id) const {
    return id == slot ? active : peers.value(id).pane;
  }
  int identity(QWidget *pane) const {
    return pane->property("viewportNumber").toInt() - 1;
  }
  void place() {
    if (!floating)
      return;
    auto fit = [this](QRect r) {
      r.setSize(r.size().boundedTo(desktop->size()));
      r.moveLeft(qBound(0, r.left(), desktop->width() - r.width()));
      r.moveTop(qBound(0, r.top(), desktop->height() - r.height()));
      return r;
    };
    int h = qMax(26, title->sizeHint().height()),
        width = qMin(218, desktop->width());
    for (int id : positions.keys()) {
      auto pane = panel(id);
      auto &p = positions[id];
      pane->layout()->itemAt(1)->widget()->setVisible(!p.minimized);
      QRect r = p.normal;
      if (p.minimized) {
        if (p.icon.x() < 0) {
          for (int y = desktop->height() - h; y >= 0; y -= h + 3) {
            QRect candidate(0, y, width, h);
            bool free = true;
            for (const auto &other : std::as_const(positions))
              if (other.minimized && other.icon.x() >= 0 &&
                  candidate.intersects(QRect(other.icon, candidate.size())))
                free = false;
            if (free) {
              p.icon = candidate.topLeft();
              break;
            }
          }
        }
        r = QRect(p.icon, QSize(width, h));
      }
      pane->setGeometry(fit(maximized && id == slot ? desktop->rect() : r));
      pane->setVisible(!maximized || id == slot);
    }
    active->raise();
  }
  void floatPanes() {
    if (floating)
      return;
    clearPick();
    for (int id : positions.keys())
      positions[id].normal = panel(id)->geometry();
    for (int id : positions.keys()) {
      auto pane = panel(id);
      pane->setParent(desktop);
      pane->setAutoFillBackground(true);
      pane->show();
    }
    canvas->hide();
    floating = true;
  }
  void dockPanes() {
    dragging = -1;
    floating = false;
    int i = 0;
    for (int id : positions.keys()) {
      auto pane = panel(id);
      if (canvas->indexOf(pane) != i)
        canvas->insertWidget(i, pane);
      ++i;
      pane->layout()->itemAt(1)->widget()->show();
      pane->setVisible(!maximized || id == slot);
    }
    canvas->show();
  }
  void arrange(bool cascade, Qt::Orientation axis) {
    setMaximized(false);
    clearPick();
    QList<int> visible, icons;
    for (int id : positions.keys())
      (positions[id].minimized ? icons : visible).append(id);
    if (icons.isEmpty() && (!cascade || visible.size() < 2)) {
      dockPanes();
      canvas->setOrientation(axis);
      canvas->setSizes(QList<int>(visible.size(), 500));
    } else {
      floatPanes();
      const int n = visible.size();
      if (cascade && visible.removeOne(slot))
        visible.append(slot);
      const int offset =
          qMax(0, qMin(qMax(30, title->sizeHint().height() + 6),
                       (qMin(desktop->width(), desktop->height()) - 100) /
                           qMax(1, n - 1)));
      for (int k = 0; k < n; ++k) {
        int id = visible[k];
        QRect r = desktop->rect();
        if (cascade) {
          int shrink = offset * (n - 1);
          r = r.adjusted(0, 0, -shrink, -shrink)
                  .translated(k * offset, k * offset);
        } else if (axis == Qt::Horizontal)
          r.setCoords(k * r.width() / n, 0, (k + 1) * r.width() / n - 1,
                      r.bottom());
        else
          r.setCoords(0, k * r.height() / n, r.right(),
                      (k + 1) * r.height() / n - 1);
        positions[id].normal = r;
        panel(id)->raise();
      }
      for (int id : icons)
        panel(id)->raise();
      place();
    }
    refresh();
  }
  void minimizePane(int id) {
    if (!positions.contains(id))
      return;
    if (positions[id].minimized && id != slot) {
      changePane(id);
      if (slot != id)
        return;
    }
    setMaximized(false);
    floatPanes();
    positions[id].minimized = !positions[id].minimized;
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
    auto chain = new QLabel(pane);
    chain->setObjectName("viewportLinkIndicator");
    chain->setAccessibleName("联动视口");
    chain->setToolTip("联动视口");
    QPixmap glyph(40, 40);
    glyph.setDevicePixelRatio(2.);
    glyph.fill(Qt::transparent);
    QPainter paint(&glyph);
    paint.setRenderHint(QPainter::Antialiasing);
    paint.translate(10, 10);
    paint.rotate(-45);
    paint.setPen(QPen(QColor("#cf2030"), 2., Qt::SolidLine, Qt::RoundCap));
    for (int x : {-10, 1})
      paint.drawRoundedRect(QRectF(x, -3.5, 9, 7), 3.5, 3.5);
    paint.drawLine(-4, 0, 4, 0);
    paint.end();
    chain->setPixmap(glyph);
    chain->hide();
    head->addWidget(chain);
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
    connect(min, &QToolButton::clicked, this, [this, pane] {
      if (!busy)
        minimizePane(identity(pane));
    });
    connect(zoom, &QToolButton::clicked, this, [this, pane, current] {
      if (busy)
        return;
      if (!current) {
        auto before = slot;
        changePane(identity(pane));
        if (before == slot)
          return;
      }
      if (peers.empty()) {
        if (positions[slot].minimized)
          minimizePane(slot);
        else {
          // The single-pane shortcut also opens a second model for comparison.
          if (w->cae_xy_->plotting())
            createViewport(Qt::Horizontal);
          else {
            addPeer(allocateId(),
                    w->inactive_models_.empty()
                        ? w->active_model_name_
                        : w->inactive_models_.firstKey(),
                    w->module_tabs_->currentIndex());
            arrange(false, Qt::Horizontal);
            w->cae_xy_->renderPlots();
          }
          w->set_project_dirty(true);
        }
      } else if (maximized)
        restoreAction->trigger();
      else
        maximize->trigger();
    });
    connect(del, &QToolButton::clicked, this, [this, pane, current] {
      if (busy || peers.empty())
        return;
      if (current)
        deleteCurrent->trigger();
      else {
        removePane(identity(pane));
      }
    });
    return {min, zoom, del, chain};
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
    b.chain->setVisible(link->isChecked() && !excluded.contains(i));
    bool mini = positions[i].minimized;
    update(b.minimize, mini ? "还原" : "最小化",
           mini ? QStyle::SP_TitleBarNormalButton
                : QStyle::SP_TitleBarMinButton);
    if (maximized && i == slot)
      update(b.zoom, "还原", QStyle::SP_TitleBarNormalButton);
    else if (peers.empty() && !mini)
      update(b.zoom, "创建并垂直平铺", QStyle::SP_TitleBarUnshadeButton);
    else
      update(b.zoom, "最大化", QStyle::SP_TitleBarMaxButton);
    b.remove->setEnabled(!peers.empty());
  }
  static QString camera(VtkViewer *view) {
    auto c = view->renderer_->GetActiveCamera();
    QStringList state;
    for (auto v : {c->GetPosition(), c->GetFocalPoint(), c->GetViewUp()})
      for (int n = 0; n < 3; ++n)
        state << QString::number(v[n], 'g', 17);
    state << QString::number(c->GetParallelScale(), 'g', 17)
          << QString::number(c->GetParallelProjection());
    if (c->GetViewAngle() != 30.)
      state << QString::number(c->GetViewAngle(), 'g', 17);
    return state.join(',');
  }
  static void restoreCamera(VtkViewer *view, const QString &text) {
    auto parts = text.split(',');
    if (parts.size() != 11 && parts.size() != 12)
      return;
    double p[12];
    for (int i = 0; i < parts.size(); ++i) {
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
    c->SetViewAngle(parts.size() == 12 ? p[11] : 30.);
    view->renderer_->ResetCameraClippingRange();
    view->render_window_->Render();
  }
  struct ResultJob {
    QString name;
    QVariantMap params;
  };
  ResultJob lookup(const QString &model, const QString &file,
                   const QString &job = {}) const {
    if (job.isEmpty() && odbFiles.contains(file)) {
      auto p = odbFiles.value(file)->params;
      return {p.value("display_name").toString(), p};
    }
    auto matches = [&](const QString &name, const QVariantMap &params) {
      return !job.isEmpty()
                 ? name == job
                 : (!file.isEmpty() && params.value("exodus") == file);
    };
    if (model == w->active_model_name_) {
      auto root = w->find_root_item("Jobs");
      for (int i = 0; root && i < root->childCount(); ++i) {
        auto row = root->child(i);
        auto params = row->data(0, PropertyEditor::kParamsRole).toMap();
        if (matches(row->text(0), params))
          return {row->text(0), params};
      }
    } else {
      auto m = w->inactive_models_.constFind(model);
      if (m != w->inactive_models_.cend())
        for (const auto &e : m->model_entries)
          if (e.kind == "Jobs" && matches(e.name, e.params))
            return {e.name, e.params};
    }
    return {};
  }
  void caption(QLabel *label, int pos, QString model, VtkViewer *view,
               bool current) {
    QString file = view->current_file();
    const bool zh = l10n::current_language() == l10n::Language::Chinese;
    const QString name =
        QString(zh ? "视口 %1   ·   模型 %2" : "Viewport %1   ·   Model %2")
            .arg(pos + 1)
            .arg(model);
    const auto [job, result] = lookup(model, file);
    label->setProperty("jobId", result.value("job_id"));
    const QString source = job.isEmpty() ? QFileInfo(file).fileName() : job;
    label->setProperty("job", job);
    label->setProperty("model", model);
    label->setProperty("source", file);
    auto field = view->array_combo_->currentData().toString().section(':', -1);
    const auto sym = symbolSpecs.value(view);
    if (sym.plots && !(sym.plots & (Contours | Symbols)))
      field = (sym.plots & Warped)
                  ? view->deform_vector_->currentData().toString()
                  : QString();
    if (tensor::isTensor(sym.name) && sym.visible())
      field = tensor::name(sym.name) + " " +
              tensor::refinements(sym.name).value(sym.component + 1);
    else if (sym.visible())
      field =
          tensor::name(sym.name) +
          (sym.component < 0 ? QString() : QString::number(sym.component + 1));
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
    if (!source.isEmpty() && !peers.empty() && !maximized)
      text = QString(zh ? "视口 %1   ·   %2   ·   模型 %3" : "Viewport %1   ·   %2   ·   Model %3")
                 .arg(pos + 1).arg(source, model);
    if (!job.isEmpty() && !peers.empty() && !maximized)
      text = QString(zh ? "视口 %1  %2/%3" : "Viewport %1  %2/%3")
                 .arg(pos + 1)
                 .arg(model, job);
    if (!job.isEmpty())
      text += QString("  %1 %2  F%3")
                  .arg(field, unit)
                  .arg(view->current_time_step_index());
    if (auto xy = w->cae_xy_) {
      auto names = xy->plots.byView.value(pos);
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
  QTimer mirror, outputLinks;
  // Coalesce changes while peer widgets are being swapped or rebuilt.
  void updateOutputLinks() {
    if (historyWindow || fieldDialog)
      outputLinks.start(0);
  }
  QList<int> outputPeers(bool history) const {
    QList<int> result;
    if (!link || !link->isChecked() || maximized || excluded.contains(slot) ||
        (!history && !shareField))
      return result;
    for (auto it = peers.cbegin(); it != peers.cend(); ++it) {
      const auto &p = it.value();
      if (p.module == 11 && !excluded.contains(it.key()) &&
          !p.viewer->current_file().isEmpty() && (history || linked(it.key())))
        result << it.key();
    }
    return result;
  }
  int fieldWidth(VtkViewer *, const QString &) const;
  void syncPrimary();
  std::optional<CaeCameraMotion> previousCamera;
  void rememberCamera() {
    previousCamera.reset();
    if (link->isChecked() && shareCamera && w->viewer_->renderer_)
      previousCamera.emplace(w->viewer_->renderer_->GetActiveCamera());
  }
  QSet<int> excluded;
  bool shareCamera = true, shareField = true, shareFrame = true;

  bool shareAnimation = true, shareGroups = true, shareSections = true;
  animation::Options movieOptions;
  struct MovieSequence : animation::Sequence {
    QHash<VtkViewer *, double> fields;
    QHash<int, double> charts;
    QString unit;
  } sequence;
  bool movieClock(MovieSequence &) const;
  QWidget *player = nullptr, *prompt = nullptr;
  QToolButton *playButton = nullptr;
  QLabel *counter = nullptr;
  QPointer<QDialog> optionsDialog, selectorDialog;
  bool movieActive = false, scaling = false, harmonic = false;
  bool hasComplex(VtkViewer *v) const;
  struct ScalePlot;
  QHash<VtkViewer *, std::shared_ptr<ScalePlot>> scaled;
  using Members = QSet<QString>;
  struct GroupPlot {
    // Unnamed viewport content plus any plotted named group instances.
    bool all = true;
    Members items;
    QStringList names;
  };
  using GroupLibrary = QMap<QString, Members>;
  GroupLibrary resultGroups;
  void appendGroupTree(QTreeWidget *);
  bool groupTreeMenu(QMenu *, QTreeWidgetItem *);
  bool activateGroupRow(QTreeWidgetItem *);
  void plotSavedGroups(const QStringList &);
  QHash<VtkViewer *, GroupPlot> groupPlots;
  struct GroupHistory {
    QList<GroupPlot> undo, redo;
  };
  QHash<VtkViewer *, GroupHistory> groupHistory;
  QToolButton *undoGroup = nullptr, *redoGroup = nullptr;
  std::function<void()> groupSummary, groupLinksChanged, sectionLinksChanged;
  std::function<void(VtkViewer *)> captureSections(VtkViewer *);
  QList<VtkViewer *> groupPeers() const;
  bool applyGroupOp(VtkViewer *, const QString &, Members);
  void previewGroup(VtkViewer *, const Members &);
  vtkSmartPointer<vtkActor> groupPreview;
  QPointer<QWidget> groupPicker;
  void cancelGroupPick() {
    if (groupPicker)
      groupPicker->close();
  }
  void beginGroupPick(int kind, Members initial,
                      std::function<void(int, Members)> done,
                      std::function<void()> cancel, QString title);
  void syncGroupHistory();
  GroupPlot snapshotGroup(VtkViewer *) const;
  bool changeGroup(VtkViewer *, const GroupPlot &);
  void stepGroup(bool redo);
  QPointer<QDialog> groupEditor, groupManager, sessionDialog;
  QStringList blockKeys(VtkViewer *) const;
  Members definitions(const GroupPlot &) const;
  Members resolved(const GroupPlot &, const QStringList &, VtkViewer *,
                   bool *evaluated = nullptr) const;
  void refreshValueGroup(VtkViewer *);
  bool complexGroup(VtkViewer *, bool invariantsOnly = false) const;
  bool displayResultGroup(VtkViewer *, const GroupPlot &);
  void manageResultGroups();
  void transferResultGroups(bool);
  void updateGroupPlots();

  struct SymbolStyle {
    int size = 6, intervals = 12, thickness = 0, head = 1, density = 100,
        spectrum = 0;
    bool screen = false, uniform = false, constant = false;
    QColor color = Qt::red;
    std::optional<double> minimum, maximum;
    bool labels = false;
    QColor textColor = Qt::yellow;
    QFont font{"Verdana", 10};
    xy::NumberLabel number{xy::NumberLabel::Scientific, 2};
  };
  // Adjacent bits distinguish undeformed and deformed placement per plot type.
  enum PlotState {
    Original = 1,
    Warped = 2,
    ContourU = 4,
    ContourD = 8,
    SymbolU = 16,
    SymbolD = 32,
    MaterialU = 64,
    MaterialD = 128,
    Materials = MaterialU | MaterialD,
    Contours = ContourU | ContourD,
    Symbols = SymbolU | SymbolD,
    UndeformedPlots = Original | ContourU | SymbolU | MaterialU,
    DeformedPlots = Warped | ContourD | SymbolD | MaterialD
  };
  struct SuperimposeStyle {
    bool translucent = true, wire = false, edges = true;
    double opacity = .3;
    int offset = 0;
    double delta[3] = {};
    QColor face = Qt::white, edge = Qt::black;
  };
  struct MaterialStyle {
    SymbolStyle arrows;
    std::array<bool, 3> shown{true, true, true};
    std::array<QColor, 3> colors{Qt::cyan, Qt::yellow, Qt::red};
    MaterialStyle() {
      arrows.head = 0;
      arrows.intervals = 3;
    }
  };
  struct SymbolSpec {
    MaterialStyle material;
    QString name;
    int component = -1;
    int plots = 0;
    bool multiple = false;
    bool visible() const { return plots & Symbols; }
    SymbolStyle style, tensorStyle;
    SuperimposeStyle super;
    std::optional<SuperimposeStyle> common;
  };
  struct SymbolLayer;
  QHash<VtkViewer *, SymbolSpec> symbolSpecs;
  QHash<VtkViewer *, std::shared_ptr<SymbolLayer>> layers;
  QHash<VtkViewer *, std::shared_ptr<SymbolLayer>> materialLayers;
  QPointer<QDialog> materialDialog;
  void materialOptions();
  QPointer<QDialog> sectionDialog;
  void removeMaterial(VtkViewer *);
  void drawMaterial(VtkViewer *, bool);
  bool materialData(VtkViewer *, vtkPolyData *, bool);
  QPointer<QCheckBox> arrowToggle;
  QPointer<QDialog> fieldDialog;
  bool sharePlotState = true, sharePlotOptions = true;
  QPointer<QDialog> symbolDialog;
  QComboBox *fieldType = nullptr, *primaryBox = nullptr, *variableBox = nullptr,
            *refinement = nullptr;
  QToolButton *syncPlot = nullptr;
  void setupFieldBar();
  void syncFieldBar();
  void chooseSymbol(const QString &, int);
  void chooseDeformation(const QString &);
  void symbolOptions();
  void symbolMenu();
  struct ShapeLayer;
  QHash<VtkViewer *, std::shared_ptr<ShapeLayer>> shapes;
  QHash<int, QAction *> plotActions;
  QAction *multiPlot = nullptr;
  QPointer<QDialog> superDialog;
  int plotState(VtkViewer *) const;
  void selectPlot(int request, bool replace = false);
  void updatePlotActions();
  void shapeMenu(QMenu *);
  QHash<VtkViewer *, vtkSmartPointer<vtkProperty>> originalProperties;
  void shapeOptions(bool common);
  static void applyStyle(vtkProperty *, const SuperimposeStyle &);
  void removeShape(VtkViewer *);
  vtkPolyData *drawShapes(VtkViewer *, vtkPolyData *);
  bool changingPlot = false;
  void drawSymbols(VtkViewer *);
  void removeSymbols(VtkViewer *);
  void restoreSymbols(VtkViewer *, SymbolSpec);
  QStringList symbolNames(VtkViewer *) const;
  QLabel *movieTitle = nullptr;
  void drawScale(VtkViewer *);
  void restoreScale(VtkViewer *);
  void resetScale();
  void watchScale(VtkViewer *);
  QList<QPointer<QWidget>> displacedControls;
  QList<VtkViewer *> movieViews() const;
  QList<int> movieCharts() const;
  xy::Tracker tracker;
  QPointer<QDialog> historyWindow;
  QString historyJob;
  bool prepareMovie(const animation::Options &, MovieSequence &) const;
  bool movieEvent(MainWindow::PlaybackEvent);
  void movieFrame(int);
  void rebuildMovie();
  void moviePlaying(bool);
  void endMovie();
  void beginMovie(bool scale = false, bool phase = false);
  void animationOptions();
  void frameSelector();
  void animationTools();
  QHash<QString, history::ActiveFrames> filters;
  QPointer<QDialog> activeDialog;
  void restoreFrames(VtkViewer *);
  bool applyFrames(const history::ActiveFrames &);
  void appendFrames(QTreeWidget *);
  bool frameMenu(QMenu *, QTreeWidgetItem *);
  bool shareNavigation = true, shareSelection = true, seeking = false;
  QList<history::FieldStep> ranges(QString model, VtkViewer *view) const {
    auto info = lookup(model, view->current_file());
    return history::fieldSteps(info.params.value("step_times").toByteArray(),
                               view->time_steps_);
  }
  void linkSelection(int frame, int ordinal = -1, int local = -1) {
    if (seeking || busy || !shareFrame || !shareSelection ||
        !link->isChecked() || frame < 0 ||
        w->module_tabs_->currentIndex() != 11)
      return;
    if (ordinal < 0) {
      for (const auto &r : ranges(w->active_model_name_, w->viewer_)) {
        if (!r.has(frame))
          continue;
        ordinal = r.ordinal;
        local = frame - r.first + r.offset;
        break;
      }
    }
    for (int id : peers.keys()) {
      auto &p = peers[id];
      if (!linked(id) || p.module != 11)
        continue;
      const auto steps = ranges(p.model, p.viewer);
      // Use raw frame numbers only if neither archive supplies step metadata.
      int target = ordinal < 0 && steps.empty()
                       ? frame
                       : history::linkedFrame(steps, {ordinal, local});
      if (target >= 0 && target < p.viewer->time_step_count() &&
          p.viewer->frame_at(p.viewer->frame_position(target)) == target)
        p.viewer->set_time_step_index(target);
    }
  }
  void navigate(int command) {
    if (movieActive) {
      moviePlaying(false);
      movieFrame(command == -2  ? 0
                 : command == 2 ? sequence.last
                                : sequence.index + command);
      return;
    }
    QScopedValueRollback<bool> guard(seeking, true);
    auto advance = [command](VtkViewer *view) {
      int last = view->playback_count() - 1;
      if (last < 0)
        return;
      view->set_time_step_index(view->frame_at(
          command == -2 ? 0
          : command == 2
              ? last
              : qBound(0,
                       view->frame_position(view->current_time_step_index()) +
                           command,
                       last)));
    };
    advance(w->viewer_);
    if (!shareFrame || !shareNavigation ||
        w->module_tabs_->currentIndex() != 11)
      return;
    for (int id : peers.keys())
      if (linked(id) && peers[id].module == 11)
        advance(peers[id].viewer);
  }
  bool linked(int id) const {
    if (maximized || busy || w->teardown_ || !link || !link->isChecked() ||
        excluded.contains(slot) || excluded.contains(id) || !peers.contains(id))
      return false;
    auto xy = w->cae_xy_;
    return !xy->plotting() && xy->plots.byView.value(id).empty() &&
           !w->viewer_->is_2d_mode() && !peers.value(id).viewer->is_2d_mode();
  }
  void watchActiveCamera() {
    // A transient feature preview is not a user navigation command.
    if (!link->isChecked() || w->revolution_preview_active_ || !shareCamera || peers.empty() || busy || w->teardown_ ||
        !w->viewer_->renderer_)
      return;
    const CaeCameraMotion current(w->viewer_->renderer_->GetActiveCamera());
    if (previousCamera && *previousCamera == current)
      return;
    const auto before = std::exchange(previousCamera, current);
    if (!before)
      return;
    for (int id : peers.keys()) {
      auto peer = peers[id].viewer;
      if (!linked(id) || !peer->renderer_)
        continue;
      before->apply(current, peer->renderer_->GetActiveCamera());
      peer->renderer_->ResetCameraClippingRange();
      peer->render_window_->Render();
    }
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
    QMap<int, QCheckBox *> selectedPanes;
    for (int id : positions.keys())
      selectedPanes[id] = choice(panes, QString("视口 %1").arg(id + 1),
                                 id == 0   ? "linkFirst"
                                 : id == 1 ? "linkSecond"
                                           : QString("linkPane%1").arg(id + 1),
                                 !excluded.contains(id));
    auto group = new QGroupBox("选项");
    layout->addWidget(group);
    auto options = new QVBoxLayout(group);
    auto anim = choice(options, "动画", "linkAnimation", shareAnimation);
    auto groups = choice(options, "显示组", "linkDisplayGroups", shareGroups);
    auto view =
        choice(options, "视图操作与旋转中心", "linkCamera", shareCamera);
    auto field = choice(options, "场输出", "linkField", shareField);
    auto sections =
        choice(options, "截面点", "linkSectionPoints", shareSections);
    auto appearance =
        choice(options, "绘图选项", "linkPlotOptions", sharePlotOptions);
    auto states = choice(options, "绘图状态", "linkPlotState", sharePlotState);
    auto frame = choice(options, "帧", "linkFrame", shareFrame);
    auto frameOptions = new QHBoxLayout;
    frameOptions->setContentsMargins(20, 0, 0, 0);
    options->addLayout(frameOptions);
    auto navigation =
        choice(frameOptions, "帧导航", "linkNavigation", shareNavigation);
    auto selection =
        choice(frameOptions, "帧选择", "linkSelection", shareSelection);
    for (auto option : {navigation, selection}) {
      option->setEnabled(frame->isChecked());
      connect(frame, &QCheckBox::toggled, option, &QCheckBox::setEnabled);
    }
    navigation->setToolTip("首帧、上一帧、下一帧和末帧分别作用于各视口");
    selection->setToolTip(
        "按分析步顺序和步内帧号选择。没有对应帧的视口保持原值");
    auto tools = new QHBoxLayout;
    options->addLayout(tools);
    for (bool all : {true, false}) {
      auto toggle = new QPushButton(all ? "全选" : "全部取消");
      toggle->setObjectName(all ? "linkAll" : "linkNone");
      toggle->setAutoDefault(false);
      tools->addWidget(toggle);
      connect(toggle, &QPushButton::clicked, dialog, [=] {
        for (auto option : {anim, groups, view, field, sections, appearance,
                            states, frame, navigation, selection})
          option->setChecked(all);
      });
    }
    layout->addWidget(new QLabel("场输出与帧仅在对方有相应变量或帧时联动。"));
    auto buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel |
                             QDialogButtonBox::Apply);
    layout->addWidget(buttons);
    auto apply = buttons->button(QDialogButtonBox::Apply);
    apply->setObjectName("linkApply");
    if (l10n::current_language() == l10n::Language::Chinese) {
      apply->setText("应用");
      buttons->button(QDialogButtonBox::Ok)->setText("确定");
      buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    }
    buttons->button(QDialogButtonBox::Ok)->setObjectName("linkOK");
    buttons->button(QDialogButtonBox::Cancel)->setObjectName("linkCancel");
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    auto commit = [=] {
      shareAnimation = anim->isChecked();
      shareGroups = groups->isChecked();
      excluded.clear();
      for (int id : selectedPanes.keys())
        if (!selectedPanes[id]->isChecked())
          excluded.insert(id);
      shareCamera = view->isChecked();
      shareField = field->isChecked();
      shareSections = sections->isChecked();
      sharePlotOptions = appearance->isChecked();
      sharePlotState = states->isChecked();
      shareFrame = frame->isChecked();
      shareSelection = selection->isChecked();
      shareNavigation = navigation->isChecked();
      rememberCamera();
      refresh();
      if (link->isChecked() == enabled->isChecked())
        rebuildMovie();
      else
        link->setChecked(enabled->isChecked());
      updateOutputLinks();
      if (sectionLinksChanged)
        sectionLinksChanged();
      if (groupLinksChanged)
        groupLinksChanged();
    };
    connect(apply, &QPushButton::clicked, dialog, commit);
    connect(buttons, &QDialogButtonBox::accepted, dialog, [=] {
      commit();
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
    if (shareCamera) {
      bool sync = target == w->viewer_;
      for (int id : peers.keys())
        if (peers[id].viewer == target && linked(id))
          sync = true;
      if (!sync)
        return;
      if (target != w->viewer_)
        apply(w->viewer_);
      for (int id : peers.keys())
        if (linked(id) && peers[id].viewer != target)
          apply(peers[id].viewer);
      rememberCamera();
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
        if (peers.empty())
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
    watchScale(viewer);
    connect(viewer, &VtkViewer::time_steps_changed, this,
            &CaeViewports::updateOutputLinks);
    connect(viewer, &VtkViewer::time_steps_changed, this, [this, viewer] {
      restoreFrames(viewer);
      if (viewer == w->viewer_) {
        w->update_command_availability();
        w->refresh_results_navigation();
      }
    });
    if (viewer == w->viewer_) {
      connect(viewer->time_slider_, &QSlider::valueChanged, this,
              [this](int frame) { linkSelection(frame); });
      connect(viewer->array_combo_, &QComboBox::currentIndexChanged, this,
              &CaeViewports::syncPrimary);
    }
    auto changed = [this, viewer] {
      if (busy || w->teardown_)
        return;
      if (!peers.empty())
        refresh();
      else if (viewer == w->viewer_)
        caption(title, slot, w->active_model_name_, viewer, true);
    };
    connect(viewer->time_slider_, &QSlider::valueChanged, this, changed);
    connect(viewer->array_combo_, &QComboBox::currentIndexChanged, this,
            changed);
  }
  Peer makePeer() {
    if (spare.pane)
      return std::exchange(spare, Peer{});
    Peer p;
    auto other = p.pane = new QWidget(canvas);
    other->setObjectName("caePeerPane");
    other->setMinimumWidth(100);
    auto layout = new QVBoxLayout(other);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    p.label = new QLabel;
    p.label->setObjectName("caePeerTitle");
    p.label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    p.label->setTextFormat(Qt::PlainText);
    layout->addWidget(p.label);
    p.buttons = controls(other, p.label, false);
    auto body = new QWidget(other);
    auto content = new QVBoxLayout(body);
    content->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(body, 1);
    auto peer = p.viewer = new VtkViewer(body);
    peer->setObjectName("caePeerViewer");
    watch(peer);
    peer->control_nav_->parentWidget()->hide();
    peer->set_result_history_enabled(false);
    peer->setMinimumSize(0, 0);
    peer->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    content->addWidget(peer, 1);
    p.chart = w->cae_xy_->attachPeer(peer);
    return p;
  }
  void loadPeer(Peer &p, const QVariantMap &settings, const QString &pose) {
    auto peer = p.viewer;
    peer->clear_stage_data();
    auto file = settings.value("current_file").toString();
    if (QFileInfo(file).isFile()) {
      peer->apply_viewer_settings(settings);
      peer->set_part_presentation(p.module != 11 && p.module != 12,
                                  p.module == 9);
      restoreCamera(peer, pose);
    }
  }
  void addPeer(int id, QString name, int module, QString pose = {},
               QVariantMap settings = {}) {
    QScopedValueRollback<bool> lock(busy, true);
    endMovie();
    auto p = makePeer();
    p.model = name;
    p.module = module;
    peers.insert(id, p);
    updateOutputLinks();
    positions[id] = {};
    nextId = qMax(id + 1, nextId);
    w->cae_xy_->peers[id] = {p.viewer, p.chart};
    dockPanes();
    p.viewer->init_vtk();
    w->viewer_->init_vtk();
    if (!settings.empty()) {
      loadPeer(p, settings, pose);
    } else if (name == w->active_model_name_) {
      loadPeer(p, w->viewer_->viewer_settings(),
               pose.isEmpty() ? camera(w->viewer_) : pose);
    } else {
      const auto &model = w->inactive_models_.constFind(name).value();
      settings = model.viewer_settings;
      if ((module == 9 ||
           (module != 11 && module != 12 &&
            !QFileInfo(settings.value("current_file").toString()).isFile())) &&
          QFileInfo(model.mesh_snapshot.mesh_path).isFile())
        settings["current_file"] = model.mesh_snapshot.mesh_path;
      loadPeer(p, settings, pose);
      auto source = w->viewer_;
      int frame = source->current_time_step_index();
      if (module == 11 && frame >= 0 &&
          frame < int(source->time_steps_.size())) {
        for (int i = 0; i < int(p.viewer->time_steps_.size()); ++i) {
          if (p.viewer->time_steps_[i] != source->time_steps_[frame])
            continue;
          p.viewer->set_time_step_index(i);
          break;
        }
      }
    }
  }
  void createViewport(Qt::Orientation axis) {
    auto xy = w->cae_xy_;
    if (!w->database_models().contains(w->active_model_name_))
      return;
    setMaximized(false);
    clearPick();
    cancelGroupPick();
    if (groupEditor)
      groupEditor->reject();
    watchActiveCamera();
    int old = slot;
    slot = allocateId();
    positions[slot] = {};
    xy->slot = slot;
    xy->styles[slot] = xy->styles.value(old);
    xy->plots.byView[slot] = xy->plots.byView.value(old);
    const auto placement = positions[old];
    addPeer(old, w->active_model_name_, w->module_tabs_->currentIndex());
    if (w->module_tabs_->currentIndex() == 11) {
      auto duplicate = peers[old].viewer;
      groupHistory[duplicate] = groupHistory.take(w->viewer_);
      syncGroupHistory();
      duplicate->set_time_step_index(w->viewer_->current_time_step_index());
      if (groupPlots.contains(w->viewer_))
        displayResultGroup(duplicate, groupPlots.value(w->viewer_));
      captureSections(w->viewer_)(duplicate);
      restoreSymbols(duplicate, symbolSpecs.value(w->viewer_));
    }
    rememberCamera();
    positions[old] = placement;
    selected = false;
    arrange(false, axis);
    xy->renderPlots();
  }
  void setMaximized(bool on) {
    if (peers.empty() || maximized == on)
      return;
    clearPick();
    watchActiveCamera();
    maximized = on;
    updateOutputLinks();
    if (floating) {
      positions[slot].minimized = false;
      place();
    } else {
      if (on)
        previousSizes = canvas->sizes();
      for (auto &p : peers)
        p.pane->setVisible(!on);
      if (!on)
        canvas->setSizes(previousSizes);
    }
    refresh();
  }
  void changePane(int id) {
    if (busy || !peers.contains(id))
      return;
    watchActiveCamera();
    endMovie();
    QScopedValueRollback<bool> lock(busy, true);
    auto xy = w->cae_xy_;
    if (xy->resultDialog)
      xy->resultDialog->reject();
    QScopedValueRollback<bool> exchange(xy->exchanging, true);
    Peer p = peers.value(id);
    auto peer = p.viewer;
    auto old = w->active_model_name_;
    auto file = peer->current_file();
    auto time = peer->current_time_step_index();
    auto oldTime = w->viewer_->current_time_step_index();
    auto pose = camera(w->viewer_), nextPose = camera(peer);
    const auto settings = w->viewer_->viewer_settings();
    int tab = w->module_tabs_->currentIndex();
    const auto targetSettings = peer->viewer_settings();
    cancelGroupPick();
    if (groupEditor)
      groupEditor->reject();
    const auto oldHistory = groupHistory.value(w->viewer_),
               newHistory = groupHistory.value(peer);
    auto oldGroup = groupPlots.value(w->viewer_),
         newGroup = groupPlots.value(peer);
    auto currentSections = captureSections(w->viewer_),
         targetSections = captureSections(peer);
    auto currentSymbols = symbolSpecs.value(w->viewer_),
         targetSymbols = symbolSpecs.value(peer);
    if (p.module == 11 && !file.isEmpty() && !QFileInfo(file).isFile()) {
      w->statusBar()->showMessage("该视口的场结果文件已不可用", 4000);
      return;
    }
    if (!activate(p.model))
      return;
    // A model may have several open databases. Its last active file can
    // differ from the selected pane even if both jobs are still available.
    if (p.module == 11 && file.isEmpty()) {
      w->viewer_->clear_stage_data();
      emit w->viewer_->time_steps_changed();
    } else if (p.model == old ||
               ((p.module == 9 || p.module == 11) && !file.isEmpty()))
      w->viewer_->apply_viewer_settings(targetSettings);
    p.model = old;
    std::swap(tab, p.module);
    auto sizes = canvas->sizes();
    peers.remove(id);
    peers.insert(slot, p);
    xy->peers[slot] = xy->peers.take(id);
    xy->slot = slot = id;
    if (floating)
      place();
    else {
      dockPanes();
      canvas->setSizes(sizes);
    }
    w->module_tabs_->setCurrentIndex(tab);
    loadPeer(p, settings, pose);
    peer->set_time_step_index(oldTime);
    w->viewer_->set_time_step_index(time);
    if (!oldGroup.all)
      displayResultGroup(peer, oldGroup);
    if (!newGroup.all)
      displayResultGroup(w->viewer_, newGroup);
    groupHistory[peer] = oldHistory;
    groupHistory[w->viewer_] = newHistory;
    syncGroupHistory();
    currentSections(peer);
    targetSections(w->viewer_);
    restoreSymbols(peer, currentSymbols);
    restoreSymbols(w->viewer_, targetSymbols);
    syncFieldBar();
    restoreCamera(w->viewer_, nextPose);
    rememberCamera();
    selected = true;
    xy->renderPlots();
    if (!xy->plotting())
      w->viewer_->vtk_widget_->setFocus();
    else
      xy->chart->setFocus();
  }
  void releasePeer(int id) {
    endMovie();
    auto p = peers.take(id);
    updateOutputLinks();
    positions.remove(id);
    excluded.remove(id);
    auto xy = w->cae_xy_;
    xy->peers.remove(id);
    xy->plots.byView.remove(id);
    xy->styles.remove(id);
    p.pane->hide();
    p.pane->setProperty("viewportNumber", QVariant());
    p.pane->setParent(desktop);
    p.viewer->clear_stage_data();
    if (spare.pane)
      p.pane->deleteLater();
    else
      spare = p;
  }
  void removePane(int id) {
    if (busy || peers.empty() || !positions.contains(id))
      return;
    setMaximized(false);
    if (id == slot) {
      int next = peers.firstKey();
      for (int k : peers.keys())
        if (!positions[k].minimized) {
          next = k;
          break;
        }
      changePane(next);
      if (id == slot)
        return;
    }
    clearPick();
    releasePeer(id);
    if (peers.empty()) {
      positions[slot] = {};
      dockPanes();
    } else if (floating)
      place();
    else
      arrange(false, canvas->orientation());
    w->cae_xy_->renderPlots();
    w->set_project_dirty(true);
  }
  void single() {
    clearPick();
    QScopedValueRollback<bool> lock(busy, true);
    for (int id : peers.keys())
      releasePeer(id);
    selected = maximized = false;
    excluded.clear();
    auto xy = w->cae_xy_;
    if (xy->optionsEditor)
      xy->optionsEditor->close();
    auto names = xy->plotted();
    auto style = xy->styles.value(slot);
    xy->styles.clear();
    xy->styles[0] = style;
    xy->plots.byView.clear();
    xy->plots.byView[0] = names;
    xy->slot = slot = 0;
    nextId = 1;
    positions = {{0, {}}};
    dockPanes();
    xy->renderPlots();
  }
  QVariantMap capture() const {
    if (peers.empty())
      return {};
    QVariantList others;
    for (auto it = peers.cbegin(); it != peers.cend(); ++it) {
      const auto &p = it.value();
      others << QVariantMap{
          {"id", it.key()},
          {"other_model", p.model},
          {"other_job", p.label->property("job")},
          {"other_job_id", p.label->property("jobId")},
          {"other_array", p.viewer->array_combo_->currentData()},
          {"other_camera", camera(p.viewer)},
          {"other_module", p.module},
          {"other_time", p.viewer->current_time_step_index()}};
    }
    // Keep the original two-view fields readable by older project loaders.
    auto layout = others.first().toMap();
    layout["active_side"] = slot;
    layout["maximized"] = maximized;
    layout["horizontal"] = canvas->orientation() == Qt::Vertical;
    layout["camera"] = camera(w->viewer_);
    layout["module"] = w->module_tabs_->currentIndex();
    layout["time"] = w->viewer_->current_time_step_index();
    layout["peers"] = others;
    return layout;
  }
  void restore(const QVariantMap &layout) {
    single();
    auto xy = w->cae_xy_;
    xy->restoreView();
    xy->styles[0] = {};
    if (layout.empty())
      return;
    auto rows = layout.value("peers").toList();
    int current = layout.value("active_side").toInt();
    if (current < 0 || current >= INT_MAX - 1)
      return;
    if (rows.empty()) {
      if (current > 1)
        return;
      auto old = layout;
      old["id"] = 1 - current;
      rows << old;
    }
    int tab = layout.value("module", 9).toInt();
    if (w->module_selector_->findData(tab) >= 0)
      w->module_tabs_->setCurrentIndex(tab);
    positions.clear();
    positions[current] = {};
    slot = xy->slot = current;
    nextId = current + 1;
    for (auto row : rows) {
      auto record = row.toMap();
      auto name = record.value("other_model").toString();
      int id = record.value("id", -1).toInt();
      if (id < 0 || id >= INT_MAX - 1 || positions.contains(id) ||
          !w->database_models().contains(name))
        continue;
      int module = record.value("other_module", 9).toInt();
      if (w->module_selector_->findData(module) < 0)
        module = 9;
      QVariantMap settings;
      auto job = record.value("other_job").toString();
      if (!job.isEmpty()) {
        auto info = lookup(name, {}, job);
        auto file = info.params.value("exodus").toString();
        auto key = record.value("other_job_id").toString();
        if (!QFileInfo(file).isFile() ||
            (!key.isEmpty() && info.params.value("job_id") != key))
          continue;
        settings = {{"current_file", file},
                    {"array_key", record.value("other_array")}};
      }
      addPeer(id, name, module, record.value("other_camera").toString(),
              settings);
      peers[id].viewer->set_time_step_index(record.value("other_time").toInt());
    }
    if (peers.empty()) {
      single();
      return;
    }
    arrange(false, layout.value("horizontal").toBool() ? Qt::Vertical
                                                       : Qt::Horizontal);
    xy->renderPlots();
    w->viewer_->set_time_step_index(layout.value("time").toInt());
    restoreCamera(w->viewer_, layout.value("camera").toString());
    rememberCamera();
    setMaximized(layout.value("maximized").toBool());
  }
  bool eventFilter(QObject *o, QEvent *e) override {
    if (busy || w->teardown_)
      return false;
    if (o == w->results_navigation_tree_ && e->type() == QEvent::KeyPress) {
      auto key = static_cast<QKeyEvent *>(e);
      if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) &&
          !(key->modifiers() & ~Qt::KeypadModifier) &&
          activateGroupRow(w->results_navigation_tree_->currentItem()))
        return true;
    }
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
    int targetId = -1;
    bool header = o == title;
    if (e->type() == QEvent::MouseButtonPress ||
        e->type() == QEvent::MouseMove ||
        e->type() == QEvent::MouseButtonRelease ||
        e->type() == QEvent::Resize) {
      if (o == title || o == w->viewer_->vtk_widget_)
        targetId = slot;
      else
        for (auto it = peers.cbegin(); it != peers.cend(); ++it) {
          const auto &p = it.value();
          if (o == p.label || o == p.viewer->vtk_widget_ || o == p.pane ||
              o == p.chart) {
            targetId = it.key();
            header = o == p.label;
            break;
          }
        }
    }
    if (floating && header && !maximized && pickingView < 0) {
      if (e->type() == QEvent::MouseButtonPress) {
        auto m = static_cast<QMouseEvent *>(e);
        if (m->button() == Qt::LeftButton) {
          dragging = targetId;
          pressPoint = m->globalPosition().toPoint();
          dragOrigin = panel(targetId)->pos();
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
            targetId == slot ? w->viewer_ : peers.value(targetId).viewer;
        const int selection = pickingView;
        clearPick();
        if (target) {
          chooseView(target, selection);
          return true;
        }
      }
    }
    if (e->type() == QEvent::Resize && header)
      QTimer::singleShot(0, this, [this] { refresh(); });
    if (e->type() == QEvent::MouseButtonPress &&
        static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton) {
      if (targetId >= 0 && targetId != slot) {
        changePane(targetId);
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
  void pickAxes(QDialog *, QListWidget *, QLabel *);
  void createCoordinateSystem();
  void showCoordinateSystem(VtkViewer *v, const QString &name);
  void refreshCoordinateSystem(VtkViewer *v, double factor = 1.);
  QPointer<QDialog> coordinateDialog;
  void manageAxes(bool database = false, QString focus = {});

private:
  struct AxesDisplay {
    QString applied;
    QSet<QString> shown, highlight;
    QMap<QString, vtkSmartPointer<vtkProp>> axes, titles;
  };
  QMap<VtkViewer *, AxesDisplay> displays;
  QPointer<QDialog> axesManager, axesEdit;
  void populateManager(QString focus = {});
  void editAxes(QStringList names, bool rename);
  void appendAxes(QTreeWidget *);
  bool axesMenu(QMenu *, QTreeWidgetItem *);
  void highlightAxes();
  void renderAxes(VtkViewer *, const QSet<QString> *preview = nullptr);
  void clearAxes(VtkViewer *);

public:
  // Temporary, read-only databases never become editable Jobs.
  QMap<QString, std::shared_ptr<CaeOdbReader>> odbFiles;
  resultValue::Options valueOptions;
  void setValueOptions(resultValue::Options);
  bool groupAllowsPhase() const;
  void setupResultGroups(QMenu *, QMenu *);
  void editResultGroup(QString name = {});
  void closeOdbDialog(std::function<void(QString)> detach);
  history::ActiveFrames selection() const;
  void editFrames();
  void historyOutput();
  void openHistoryJob(QString name) {
    if (historyWindow)
      historyWindow->close();
    historyWindow.clear();
    w->viewer_->clear_stage_data();
    historyJob = name;
    historyOutput();
  }
  void sectionPoints();
  void probeElements();
  QPointer<QDialog> probeDialog;
  void saveProbeGroup(QDialog *, const QSet<QString> &);
  void contourOptions();
  QPointer<QDialog> contourDialog;
  void fieldOutput();
  void bindSymbols(QCheckBox *);
  CaeViewports(MainWindow *host, std::function<bool(QString)> fn)
      : QObject(host), w(host), activate(std::move(fn)) {
    canvas = w->findChild<QSplitter *>("caeCanvas");
    desktop = canvas->parentWidget();
    active = canvas->widget(0);
    title = active->findChild<QLabel *>("caeViewportTitle");
    w->append_result_frames_ = [this](auto tree) {
      appendAxes(tree);
      appendGroupTree(tree);
      appendFrames(tree);
    };
    connect(w->results_navigation_tree_, &QTreeWidget::itemDoubleClicked, this,
            &CaeViewports::activateGroupRow);
    connect(w->results_navigation_tree_, &QTreeWidget::itemSelectionChanged,
            this, &CaeViewports::highlightAxes);
    connect(w->navigation_tabs_, &QTabWidget::currentChanged, this,
            [this](int) { highlightAxes(); });
    w->result_frames_menu_ = [this](auto m, auto item) {
      return groupTreeMenu(m, item) || axesMenu(m, item) || frameMenu(m, item);
    };
    connect(w->viewer_, &VtkViewer::viewportSourceChanging, this,
            [this] { historyJob.clear(); });
    connect(w, &MainWindow::modelAboutToChange, this,
            [this] { historyJob.clear(); });
    watch(w->viewer_);
    menu = new QMenu("视口", w);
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
    action("创建", "viewportCreate",
           [this] { createViewport(Qt::Horizontal); });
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
        minimizePane(slot);
      else
        setMaximized(false);
    });
    deleteCurrent = action("删除当前视口", "viewportDeleteCurrent",
                           [this] { removePane(slot); });
    menu->addSeparator();
    link = menu->addAction("联动视口");
    link->setObjectName("linkViewports");
    link->setCheckable(true);
    outputLinks.setSingleShot(true);
    connect(&mirror, &QTimer::timeout, this, [this] { watchActiveCamera(); });
    connect(link, &QAction::toggled, this, [this](bool on) {
      updateOutputLinks();
      rememberCamera();
      refresh();
      if (on)
        mirror.start(33);
      else
        mirror.stop();
    });
    auto manager = menu->addAction("联动视口管理器…");
    manager->setObjectName("linkManager");
    connect(manager, &QAction::triggered, this, [this] { linkDialog(); });
    menu->addSeparator();
    auto cycle = [this](int direction) {
      auto ids = positions.keys();
      selectPane(
          ids[(ids.indexOf(slot) + direction + ids.size()) % ids.size()]);
    };
    nextPane = action("下一视口", "viewportNext", [cycle] { cycle(1); });
    previousPane =
        action("上一视口", "viewportPrevious", [cycle] { cycle(-1); });
#ifdef Q_OS_MACOS
    nextPane->setShortcut(QKeySequence(Qt::META | Qt::Key_Tab));
#else
    nextPane->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Tab),
                            QKeySequence(Qt::CTRL | Qt::Key_F6)});
#endif
    menu->addSeparator();
    toolbar();
    w->findChild<QToolBar *>("caeViewsBar")->addAction(cascade);
    primary = controls(active, title, true);
    setupFieldBar();
    symbolMenu();
    animationTools();
    w->navigate_result_frames_ = [this](int delta) { navigate(delta); };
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
    nextPane->setEnabled(!peers.empty());
    previousPane->setEnabled(!peers.empty());
    maximize->setEnabled(!peers.empty() && !maximized);
    restoreAction->setEnabled(maximized || positions[slot].minimized);
    deleteCurrent->setEnabled(!peers.empty());
    for (int id : entries.keys())
      if (!positions.contains(id))
        delete entries.take(id);
    for (int id : positions.keys()) {
      if (!entries.contains(id)) {
        auto entry = menu->addAction(QString("视口 %1").arg(id + 1));
        entry->setObjectName(QString("selectViewport%1").arg(id + 1));
        entry->setCheckable(true);
        entries.insert(id, entry);
        connect(entry, &QAction::triggered, this,
                [this, id] { selectPane(id); });
      }
      entries[id]->setChecked(id == slot);
      auto pane = panel(id);
      if (!pane)
        continue;
      pane->setProperty("viewportNumber", id + 1);
      if (id == slot) {
        syncButtons(primary, id);
        caption(title, id, w->active_model_name_, w->viewer_, true);
      } else {
        auto &p = peers[id];
        syncButtons(p.buttons, id);
        caption(p.label, id, p.model, p.viewer, false);
      }
    }
  }
  void selectPane(int id) {
    if (busy || !positions.contains(id))
      return;
    if (id != slot) {
      setMaximized(false);
      changePane(id);
    }
    selected = false;
    refresh();
  }
  void selectFrame(int frame, const history::FieldStep &step, bool hasSteps) {
    if (!scaling)
      endMovie();
    {
      QScopedValueRollback<bool> guard(seeking, true);
      w->viewer_->set_time_step_index(frame);
    }
    linkSelection(frame, hasSteps ? step.ordinal : -1,
                  frame - step.first + step.offset);
    if (scaling)
      movieFrame(sequence.index);
  }
  bool tileResult(QString model, QString file) {
    if (!w->database_models().contains(model) || !QFileInfo(file).isFile())
      return false;
    setMaximized(false);
    int id = allocateId();
    addPeer(id, model, 11, camera(w->viewer_),
            {{"current_file", file},
             {"array_key", w->viewer_->array_combo_->currentData()}});
    auto peer = peers[id].viewer;
    if (peer->current_file() != file) {
      releasePeer(id);
      refresh();
      return false;
    }
    peer->set_time_step_index(peer->time_step_count() - 1);
    arrange(false, Qt::Horizontal);
    // When tiling another database the previous panes also become narrower.
    for (const auto &pane : std::as_const(peers))
      if (pane.module == 11 && !pane.viewer->current_file().isEmpty())
        pane.viewer->apply_stage_view(0);
    w->cae_xy_->renderPlots();
    w->set_project_dirty(true);
    return true;
  }
  bool activatePinned(const QString &name, const QString &file = {}) {
    if (busy || name == w->active_model_name_)
      return false;
    for (int id : peers.keys())
      if (peers[id].model == name &&
          (file.isEmpty() || peers[id].viewer->current_file() == file)) {
        changePane(id);
        return true;
      }
    return false;
  }
  void rename(QString from, QString to) {
    for (int id : peers.keys())
      if (peers[id].model == from) {
        if (to.isEmpty())
          removePane(id);
        else
          peers[id].model = to;
      }
    refresh();
  }
};
} // namespace gmp
