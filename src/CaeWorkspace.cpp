#include "SectionProfile.h"
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeDisplayGroup.h"
#include "CaeGeometry.h"
#include "CaeHistory.h"
#include "CaeHistoryReplay.h"
#include "CaeInterchange.h"
#include "CaeJobProgress.h"
#include "CaeJobLog.h"
#include "CaeJobJournal.h"
#include "CaeLoadNodes.h"
#include "CaeModelTransfer.h"
#include "CaeRemoteJob.h"
#include "CaeViewports.h"
#include "ContactPropertyEditor.h"
#include "ContactDetection.h"
#include "ContactSeparation.h"
#include "ContactCandidates.h"
#include "JobCheckpoint.h"
#include "MixedOrderMesh.h"
#include "PlasticKeywordEditor.h"
#include "PressureArea.h"
#include "StepView.h"
#include "TiePosition.h"
#include "gmp/GmshPanel.h"
#include "gmp/IconFactory.h"
#include "gmp/MainWindow.h"
#include "gmp/ModelTreeAdapter.h"
#include "gmp/MoosePanel.h"
#include "gmp/PropertyEditor.h"
#include "gmp/ResultViewport.h"
#include "gmp/SketchDocument.h"
#include "gmp/SnapshotService.h"
#include "gmp/VtkViewer.h"
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QScopeGuard>
#include <QScrollArea>
#include <QVTKOpenGLNativeWidget.h>
#include <QtWidgets>
#include <TopExp_Explorer.hxx>
#include <limits>
#include <optional>
#include <vtkActor.h>
#include <vtkCellData.h>
#include <vtkCellPicker.h>
#include <vtkCompositeDataIterator.h>
#include <vtkDataSetMapper.h>
#include <vtkExodusIIReader.h>
#include <vtkGenericCell.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkMeshQuality.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkPointData.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
#include <vtkStaticCellLocator.h>
#include <vtkUnstructuredGrid.h>

namespace gmp {
namespace {
using Row = QTreeWidgetItem;
using Data = QVariantMap;
using Action = std::function<void()>;
Data data(Row *r) {
  return r ? r->data(0, PropertyEditor::kParamsRole).toMap() : Data{};
}
QString id(Row *r) {
  return r ? r->data(0, PropertyEditor::kObjectIdRole).toString() : QString();
}
QString readText(QString file) {
  QFile f(file);
  if (file.isEmpty() || !f.open(QIODevice::ReadOnly))
    return "暂无对应文件";
  return QString::fromUtf8(f.read(1024 * 1024));
}
QString label(QString k) {
  static const QMap<QString, QString> words{
      {"Steps", "分析步"},
      {"BC", "边界条件"},
      {"Loads", "载荷"},
      {"field", "场输出请求"},
      {"history", "历史输出请求"},
      {"Interactions", "相互作用"},
      {"InteractionProperties", "相互作用属性"},
      {"Constraints", "约束"},
      {"Jobs", "作业"},
      {"Functions", "幅值"},
      {"Materials", "材料"},
      {"Sections", "截面"}};
  return words.value(k, k);
}
QString rootName(QString k) {
  return (k == "field" || k == "history") ? "Outputs" : k;
}
QStringList ids(const QList<Row *> &rows) {
  QStringList names{"Initial"};
  for (auto r : rows)
    names << id(r);
  return names;
}
class Curve : public QWidget {
  QList<QPointF> pts;
  std::optional<QPointF> marker;

public:
  Curve() { setMinimumHeight(128); }
  void set(QList<QPointF> p) {
    pts = p;
    marker.reset();
    update();
  }
  void highlight(std::optional<QPointF> point) {
    marker = point;
    update();
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.fillRect(rect(), QColor("#f6f9fd"));
    if (pts.isEmpty())
      return;
    QRectF r = rect().adjusted(88, 17, -26, -24);
    double xmax = pts.last().x(), xmin = pts.first().x(), lo = pts.first().y(),
           hi = lo;
    for (auto pt : pts) {
      lo = qMin(lo, pt.y());
      hi = qMax(hi, pt.y());
    }
    if (hi == lo) {
      hi += 1;
      lo -= 1;
    }
    if (xmax <= xmin)
      xmax = xmin + 1;
    p.setPen(QColor("#49607a"));
    p.drawLine(r.bottomLeft(), r.topLeft());
    p.drawLine(r.bottomLeft(), r.bottomRight());
    for (int i : {0, 1}) {
      p.drawText(4, i ? r.top() + 5 : r.bottom(),
                 QString::number(i ? hi : lo, 'g', 5));
      p.drawText(i ? r.right() - 12 : r.left(), r.bottom() + 17,
                 QString::number(i ? xmax : xmin));
    }
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(QColor("#1567a6"), 2));
    QPolygonF line;
    for (auto pt : pts)
      line << QPointF(r.left() + (pt.x() - xmin) / (xmax - xmin) * r.width(),
                      r.bottom() - (pt.y() - lo) / (hi - lo) * r.height());
    p.drawPolyline(line);
    if (marker) {
      const auto x =
          r.left() + (marker->x() - xmin) / (xmax - xmin) * r.width();
      const auto y = r.bottom() - (marker->y() - lo) / (hi - lo) * r.height();
      p.setPen(QPen(QColor("#9c4b00"), 1, Qt::DashLine));
      p.drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
      p.setPen(QPen(Qt::white, 1.5));
      p.setBrush(QColor("#d36900"));
      p.drawEllipse(QPointF(x, y), 5, 5);
    }
  }
};
} // namespace
class CaeWorkspace : public QObject {
  MainWindow *w;
  VtkViewer *v;
  CaeViewports *panes;
  QPointer<QDialog> box;
  std::unique_ptr<CaeDisplayGroup> groupView;
  void dismissGroup() {
    if (groupView && groupView->filtered()) {
      groupView->clearPick();
      box->hide();
      notice("已保留当前显示组 · 重新打开显示组可恢复全部");
    } else
      close();
    v->vtk_widget_->setFocus();
  }
  void displayGroup(QString part = {}) {
    if (w->module_tabs_->currentIndex() == 5)
      return;
    if (w->active_sketch_doc_) {
      notice("请先完成或取消草图，再选择几何");
      return;
    }
    if (part.isEmpty() && w->module_tabs_->currentIndex() == 11) {
      close();
      panes->editResultGroup();
      return;
    }
    if (part.isEmpty() && groupView && box) {
      show();
      return;
    }
    if (w->end_element_directions_)
      w->end_element_directions_();
    if (w->end_mesh_controls_)
      w->end_mesh_controls_();
    if (w->end_mesh_verification_)
      w->end_mesh_verification_();
    auto mesh = v->mode_ == VtkViewer::DataMode::Mesh
                    ? v->mesh_grid_
                    : vtkSmartPointer<vtkUnstructuredGrid>();
    auto parts = names("Parts");
    if (part.isEmpty() && (!mesh || w->module_tabs_->currentIndex() == 1)) {
      auto active = w->active_part_item();
      if (active && !data(active)["brep"].toString().isEmpty())
        part = active->text(0);
      else
        for (auto item : rows("Parts"))
          if (!data(item)["brep"].toString().isEmpty()) {
            part = item->text(0);
            break;
          }
    }
    auto l = window("创建显示组", 347);
    l->setSpacing(5);
    box->setProperty("helpTopic", 10);
    auto f = new QFormLayout;
    l->addLayout(f);
    auto source = choice(f, "来源", "groupSource", {});
    if (mesh)
      source->addItem("网格 · " + QFileInfo(v->current_file()).fileName(),
                      QString());
    for (auto n : parts)
      if (!data(row("Parts", n))["brep"].toString().isEmpty())
        source->addItem("部件 · " + n, n);
    if (!part.isEmpty() && part != "#mesh")
      source->setCurrentIndex(source->findData(part));
    connect(source, &QComboBox::activated, box, [=] {
      auto n = source->currentData().toString();
      displayGroup(n.isEmpty() ? QStringLiteral("#mesh") : n);
    });
    if (part == "#mesh") {
      part.clear();
      source->setCurrentIndex(0);
    }
    auto setup = [=](vtkSmartPointer<vtkUnstructuredGrid> grid, bool geo) {
      groupView =
          std::make_unique<CaeDisplayGroup>(v->renderer_, grid, l, status, geo);
      QFile file(geo ? data(row("Parts", part))["brep"].toString() : v->current_file());
      QCryptographicHash digest(QCryptographicHash::Sha256);
      QString key;
      if (file.open(QIODevice::ReadOnly) && digest.addData(&file))
        key = (geo ? "part/" + part : QString("mesh")) + "/" + digest.result().toHex();
      displaySetControls(l, w->display_groups_, key,
                         [this] { return groupView->capture(); },
                         [this](QJsonObject set) { return groupView->apply(set); },
                         [this](QString s) { notice(s); },
                         [this] { w->set_project_dirty(true); });
      if (key.isEmpty())
        notice("来源文件不可读，暂不能保存显示组");
    };
    if (!part.isEmpty()) {
      auto path = data(row("Parts", part))["brep"].toString();
      CaeGeometry geometry;
      CaeProgress task;
      if (task.run(w, "重建几何显示", part,
                   [&] { geometry.read(path, task, true); }) &&
          geometry.grid) {
        setup(geometry.grid, true);
      } else {
        notice(task.stop ? "已取消重建 · 已保留原视图"
                         : part + " · 重建显示失败 · " + task.error +
                               "。请修复 BREP 后重试");
      }
      button(l, "重新生成几何显示", "groupRebuild",
             [=] { displayGroup(part); });
    } else if (mesh && mesh->GetNumberOfCells())
      setup(mesh, false);
    else
      notice("当前无可选几何或网格，请先打开部件或网格。装配实例请在装配模块选"
             "择。");
    button(l, "关闭", "caeClose", [this] { dismissGroup(); });
    show();
  }
  void help(QWidget *target) {
    int tab = w->module_tabs_->currentIndex();
    const QList<int> topics = {1, 2, 3, 3, 3, 4, 5, 6, 7, 8, 9, 11, 11};
    int topic = topics.value(tab, 1);
    QString title;
    if (box && box->isVisible()) {
      title = box->windowTitle();
      if (box->property("helpTopic").isValid())
        topic = box->property("helpTopic").toInt();
      if (title.contains("导入与导出"))
        topic = 12;
      if (title.contains("作业"))
        topic = 9;
      if (title.contains("可视化") || title.contains("工况对比"))
        topic = 11;
      if (title.contains("模型管理") || title.contains("模型属性") ||
          title.contains("复制对象") || title.contains("修复模型引用"))
        topic = 13;
    }
    if (target && (target->objectName() == "caeDisplayGroups" ||
                   target->window()->objectName() == "instanceDisplayDialog" ||
                   (tab == 5 && w->findChild<QDialog *>("instanceDisplayDialog"))))
      topic = 10;
    if (target &&
        QStringList{"caeViewportTitle", "caePeerTitle", "viewportTile"}
            .contains(target->objectName()))
      topic = 13;
    if (w->active_sketch_doc_)
      topic = 1;
    if (w->help_browser_ && w->help_browser_->objectName() == "helpGuide") {
      QFile guide(":/guide.md");
      if (guide.open(QIODevice::ReadOnly))
        w->help_browser_->setMarkdown("## " +
                                      QString::fromUtf8(guide.readAll())
                                          .section("\n## ", topic, topic)
                                          .section("\n[播放", 0, 0));
    } else if (w->help_browser_)
      w->help_browser_->setSource(
          QUrl(QString("qthelp://gmp-ise.manual/manual/ch10-guide.html#s%1")
                   .arg(topic)));
    w->show_user_manual();
  }
  QLabel *status = nullptr;
  QTableWidget *table = nullptr;
  QString session;
  QString current;
  bool changing = false;
  QList<vtkSmartPointer<vtkActor>> overlays;
  QMap<vtkActor *, QString> targets;
  QPointer<QComboBox> picking;
  QPointer<QLineEdit> pickNode;
  std::unique_ptr<CaeLoadNodes> loadNodes;
  QPointer<CaeNodeTools> nodeTools;
  QMap<QString, QMenu *> menus;
  QList<Row *> rows(QString kind) const {
    QList<Row *> result;
    auto root = w->find_root_item(rootName(kind));
    if (!root)
      return result;
    // Existing projects stored ties and embedded regions under Interactions.
    if (kind == "Constraints") {
      auto legacy = w->find_root_item("Interactions");
      for (int i = 0; legacy && i < legacy->childCount(); ++i) {
        auto r = legacy->child(i);
        if (data(r)["type"] == "Tie" || data(r)["type"] == "Embedded")
          result << r;
      }
    }
    for (int i = 0; i < root->childCount(); ++i) {
      auto r = root->child(i);
      if (kind == "Interactions" &&
          (data(r)["type"] == "Tie" || data(r)["type"] == "Embedded"))
        continue;
      if (kind == "field" || kind == "history") {
        auto p = data(r);
        if (p.value("role") == "scalar_postprocessor")
          continue;
        auto role = step_view::key(p);
        if (role.isEmpty())
          role = p.value("hist_reaction_force").toString() == "true" ? "history"
                                                                     : "field";
        if (role != kind)
          continue;
      }
      result << r;
    }
    return result;
  }
  Row *row(QString k, QString name) const {
    for (auto r : rows(k))
      if (r->text(0) == name)
        return r;
    return nullptr;
  }
  QStringList names(QString k) const {
    QStringList list;
    for (auto r : rows(k))
      list << r->text(0);
    return list;
  }
  QStringList boundaries(bool volume = false) const {
    return w->mesh_snapshot_.group_names(w->mesh_snapshot_.mesh_dim -
                                         (volume ? 0 : 1));
  }
  void notice(QString s) {
    if (box && status)
      status->setText(s);
    w->statusBar()->showMessage(s, 6000);
  }
  std::optional<double> surfaceOpacity;
  vtkSmartPointer<vtkActor> nodeWire, nodeSkin;
  QList<vtkSmartPointer<vtkActor>> hiddenBySkin;
  void restoreNodeSkin() {
    if (nodeSkin)
      nodeSkin->VisibilityOff();
    for (const auto &actor : hiddenBySkin)
      actor->VisibilityOn();
    hiddenBySkin.clear();
  }
  void showNodeEdges(int method) {
    if (!loadNodes)
      return;
    restoreNodeSkin();
    if (method && !nodeWire) {
      nodeWire = vtkSmartPointer<vtkActor>::New();
      loadNodes->drawEdges(nodeWire);
      v->renderer_->AddActor(nodeWire);
      overlays << nodeWire;
    }
    if (nodeWire)
      nodeWire->SetVisibility(method != 0);
    if (method == 2) {
      if (!nodeSkin) {
        auto skin = vtkSmartPointer<vtkActor>::New();
        if (loadNodes->drawSkin(skin)) {
          nodeSkin = skin;
          v->renderer_->AddActor(skin);
          overlays << skin;
        }
      }
      if (nodeSkin) {
        auto hide = [this](vtkActor *actor) {
          if (actor && actor->GetVisibility()) {
            hiddenBySkin << actor;
            actor->VisibilityOff();
          }
        };
        hide(v->actor_);
        for (auto actor : targets.keys())
          hide(actor);
        nodeSkin->VisibilityOn();
      }
    }
    v->render_window_->Render();
  }
  vtkSmartPointer<vtkActor> exteriorNodes;
  QList<vtkSmartPointer<vtkActor>> tiePreviewSurfaces;
  void clearExteriorNodes() {
    if (!exteriorNodes)
      return;
    v->renderer_->RemoveActor(exteriorNodes);
    exteriorNodes = nullptr;
    for (const auto &actor : tiePreviewSurfaces)
      actor->GetProperty()->SetRepresentationToSurface();
    tiePreviewSurfaces.clear();
    v->render_window_->Render();
  }
  void clearActors() {
    if (loadNodes) {
      v->renderer_->RemoveActor(loadNodes->actor());
      loadNodes.reset();
    }
    restoreNodeSkin();
    nodeSkin = nullptr;
    nodeWire = nullptr;
    clearExteriorNodes();
    if (surfaceOpacity && v->actor_) {
      v->actor_->GetProperty()->SetOpacity(*surfaceOpacity);
      surfaceOpacity.reset();
    }
    for (auto a : overlays)
      v->renderer_->RemoveActor(a);
    targets.clear();
    if (!overlays.empty()) {
      overlays.clear();
      v->render_window_->Render();
    }
  }
  void close() {
    if (nodeTools) {
      w->removeToolBar(nodeTools);
      nodeTools->deleteLater();
      nodeTools = nullptr;
    }
    groupView.reset();
    pickNode = nullptr;
    picking = nullptr;
    clearActors();
    if (box) {
      if (box->property("caeVisualization").toBool())
        v->probe_enable_->setChecked(false);
      box->hide();
      box->deleteLater();
      box = nullptr;
    }
    status = nullptr;
    table = nullptr;
    updateJobManager = {};
  }
  QVBoxLayout *window(QString title, int width = 425) {
    close();
    session = w->model_session_.session_id();
    box = new QDialog(w, Qt::Tool);
    auto l = dialogLayout(box, title, width, status);
    connect(box, &QDialog::rejected, this, [this] {
      if (groupView)
        dismissGroup();
      else
        close();
    });
    return l;
  }
  static QVBoxLayout *dialogLayout(QDialog *dialog, QString title, int width,
                                   QLabel *&message) {
    dialog->setObjectName("caeDialog");
    dialog->setWindowTitle(title);
    auto l = new QVBoxLayout(dialog);
    l->setContentsMargins(13, 11, 13, 12);
    l->setSpacing(8);
    auto heading = new QLabel(title);
    heading->setStyleSheet("font-weight:bold;font-size:14px;color:#173959;"
                           "padding:4px;border-bottom:1px solid #adc3d9");
    l->addWidget(heading);
    message = new QLabel;
    message->setObjectName("caeMessage");
    message->setWordWrap(true);
    message->setStyleSheet("color:#325676;background:#edf4fc;padding:5px");
    l->addWidget(message);
    dialog->setFixedWidth(width);
    return l;
  }
  void show(bool keepInside = false) {
    box->adjustSize();
    int top = (keepInside || groupView)
                  ? qBound(36, w->height() - box->height() - 36, 99)
                  : 99;
    box->move(w->mapToGlobal(QPoint(13, top)));
    box->show();
    box->raise();
  }
  QPushButton *button(QLayout *l, QString text, QString key, Action fn) {
    auto b = new QPushButton(text);
    b->setObjectName(key);
    b->setMinimumHeight(26);
    l->addWidget(b);
    connect(b, &QPushButton::clicked, this, [this, fn] {
      if (box && session != w->model_session_.session_id()) {
        close();
        notice("工程已切换，请重新选择");
        return;
      }
      fn();
    });
    return b;
  }
  QHBoxLayout *line(QVBoxLayout *l) {
    auto r = new QHBoxLayout;
    l->addLayout(r);
    return r;
  }
  QLineEdit *edit(QFormLayout *f, QString text, QString key, QString val) {
    auto e = new QLineEdit(val);
    e->setObjectName(key);
    f->addRow(text, e);
    return e;
  }
  QComboBox *choice(QFormLayout *f, QString text, QString key,
                    QStringList options, QString val = {}) {
    auto c = new QComboBox;
    c->setObjectName(key);
    c->addItems(options);
    if (!val.isEmpty())
      c->setCurrentIndex(c->findText(val));
    f->addRow(text, c);
    return c;
  }
  QTableWidget *grid(QVBoxLayout *l, QStringList cols) {
    table = makeGrid(l, cols);
    return table;
  }
  static QTableWidget *makeGrid(QVBoxLayout *l, const QStringList &cols) {
    auto table = new QTableWidget(0, cols.size());
    table->setObjectName("caeTable");
    table->setHorizontalHeaderLabels(cols);
    table->verticalHeader()->hide();
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->setAlternatingRowColors(true);
    table->setFixedHeight(195);
    l->addWidget(table);
    return table;
  }
  void append(QStringList values) { appendRow(table, values); }
  static void appendRow(QTableWidget *table, const QStringList &values) {
    int n = table->rowCount();
    table->insertRow(n);
    int col = 0;
    for (auto s : values) {
      auto item = new QTableWidgetItem(s);
      item->setToolTip(s);
      if (s == "已传递")
        item->setForeground(QColor("#167649"));
      if (s == "已修改")
        item->setForeground(QColor("#175eac"));
      if (s == "已停用" || s == "未创建")
        item->setForeground(Qt::gray);
      table->setItem(n, col++, item);
    }
  }
  QString selected() {
    auto cell = table->item(table->currentRow(), 0);
    return cell ? cell->text() : QString();
  }
  bool validObjectName(const QString &name) {
    if (!QRegularExpression("^[\\p{L}_][\\p{L}\\p{N}_.-]*$")
             .match(name)
             .hasMatch() ||
        name == "Initial") {
      notice("名称须以字母或下划线开头，不能使用 Initial");
      return false;
    }
    return true;
  }
  bool save(QString kind, QString old, QString name, Data p, int index = -1) {
    if (!validObjectName(name))
      return false;
    QString k = rootName(kind);
    auto item = row(k, old);
    if ((!old.isEmpty() && !item) || (old != name && row(k, name))) {
      notice("名称重复或原对象已删除");
      return false;
    }
    QScopedValueRollback<bool> guard(changing, true);
    bool ok = item ? w->commit_object_edit(item, name, p)
                   : w->add_child_item(w->find_root_item(k), name, k, p,
                                       index) != nullptr;
    if (!ok)
      notice("未能保存，请核对名称与区域引用");
    else
      w->set_project_dirty(true);
    return ok;
  }
  QString stepName() {
    auto s = rows("Steps");
    if (!ids(s).contains(current))
      current = s.empty() ? "Initial" : id(s.last());
    for (auto r : s)
      if (id(r) == current)
        return r->text(0);
    return "Initial";
  }
  QString stepId(QString name) {
    auto r = row("Steps", name);
    return r ? id(r) : QString("Initial");
  }
  bool byStep(const QString &k) {
    return QStringList{"Loads", "BC", "field", "history", "Interactions"}
        .contains(k);
  }
  bool applyEdits(const QList<ModelEdit> &edits) {
    QScopedValueRollback<bool> guard(changing, true);
    auto change = w->apply_model_edits(edits, ModelSession::Draft);
    if (!change.ok) {
      notice(change.error);
      return false;
    }
    if (change.structural) {
      // Tree reconciliation deletes removed rows with selection signals
      // blocked.
      w->property_editor_->set_item(nullptr);
      w->model_tree_adapter_->project_document();
      w->property_editor_->set_item(w->model_tree_->currentItem());
    }
    w->refresh_module_pages();
    w->property_editor_->refresh_form_options();
    return true;
  }
  QList<Row *> dependents() const {
    QList<Row *> result;
    for (auto kind : {"Loads", "BC", "Outputs", "Interactions"})
      result.append(rows(kind));
    return result;
  }
  void moveStep(int direction) {
    auto name = selected();
    auto step = row("Steps", name);
    if (!step)
      return;
    auto list = rows("Steps");
    int from = list.indexOf(step), to = from + direction;
    if (to < 0 || to >= list.size()) {
      notice("不能移动到此位置");
      return;
    }
    list.move(from, to);
    auto keys = ids(list);
    for (auto r : dependents()) {
      auto p = data(r);
      auto origin = keys.indexOf(p.value("_cae_start", "Initial").toString());
      for (auto key : step_view::changes(p).keys())
        if (keys.indexOf(key) <= origin) {
          notice(r->text(0) + " 的修改不能早于创建步");
          return;
        }
    }
    ModelEdit edit;
    edit.action = ModelEdit::MoveStep;
    edit.id = core::ObjectId(id(step));
    edit.index = to;
    if (applyEdits({edit}))
      manager("Steps", name);
  }
  void removeDefinition(QString k, QString name) {
    auto item = row(k, name);
    if (!item)
      return;
    QString key = id(item);
    auto l = window("删除" + label(k));
    auto f = new QFormLayout;
    l->addLayout(f);
    QComboBox *target = nullptr;
    int refs = 0;
    if (k == "Steps") {
      auto steps = names(k);
      int offset = steps.indexOf(name);
      for (auto r : dependents())
        if (data(r)["_cae_start"] == key)
          ++refs;
      if (refs)
        target = choice(f, "创建步改为", "caeRebind", steps.mid(offset + 1));
    }
    notice("删除 " + name + "？" +
           (k == "Steps"
                ? QString(" 将丢弃仅在此步的修改。%1 个创建引用需要迁移。")
                      .arg(refs)
                : ""));
    auto a = line(l);
    button(a, "确定", "caeOK", [=] {
      if (id(row(k, name)) != key) {
        notice("对象已变化，请重新选择");
        return;
      }
      QList<ModelEdit> changes;
      if (k == "Steps") {
        if (target && target->currentIndex() < 0) {
          notice("没有可接收的后续步，请先创建后续步或删除引用");
          return;
        }
        auto list = ids(rows("Steps"));
        for (auto r : dependents()) {
          auto p = data(r);
          auto deltas = step_view::changes(p);
          bool changed = deltas.remove(key) > 0;
          if (p["_cae_start"] == key) {
            if (!target || !row("Steps", target->currentText())) {
              notice("请重新选择迁移步");
              return;
            }
            QString next = stepId(target->currentText());
            for (auto sid : deltas.keys())
              if (list.indexOf(sid) <= list.indexOf(next)) {
                notice(r->text(0) + " 在目标步或之前已有修改，请先恢复传递");
                return;
              }
            p["_cae_start"] = next;
            changed = true;
          }
          if (!changed)
            continue;
          step_view::setChanges(p, deltas);
          ModelEdit patch;
          patch.action = ModelEdit::Replace;
          patch.id = core::ObjectId(id(r));
          patch.name = r->text(0);
          patch.params = p;
          changes << patch;
        }
      }
      if (k == "Functions")
        for (auto r : dependents()) {
          if (data(r)["function"] == name) {
            notice("幅值仍被 " + r->text(0) + " 引用");
            return;
          }
          auto updates = step_view::changes(data(r));
          for (auto delta : updates)
            if (delta.toMap()["function"] == name) {
              notice("幅值仍被 " + r->text(0) + " 引用");
              return;
            }
        }
      if (k == "InteractionProperties") {
        auto users = propertyUsers(key);
        if (!users.isEmpty()) {
          notice("不能删除，以下相互作用仍在引用此属性：" + users.join("、"));
          return;
        }
      }
      ModelEdit remove;
      remove.action = ModelEdit::Remove;
      remove.id = core::ObjectId(key);
      changes << remove;
      if (applyEdits(changes)) {
        if (target)
          current = stepId(target->currentText());
        manager(k);
      }
    });
    button(a, "取消", "caeCancel", [=] { manager(k, name); });
    show();
  }
  void stepSelector() {
    // A previous toolbar may still be alive until its deferred deletion.
    for (auto selector : w->findChildren<QComboBox *>("caeCurrentStep")) {
      QSignalBlocker lock(selector);
      selector->clear();
      selector->addItems(QStringList{"Initial"} + names("Steps"));
      selector->setCurrentText(stepName());
    }
  }
  void previewStep(QString focus) {
    auto steps = names("Steps");
    if (steps.empty()) {
      notice("请先创建分析步");
      return;
    }
    if (!steps.contains(focus))
      focus = steps.first();
    auto layout = window("逐步输入预览", 605);
    auto form = new QFormLayout;
    layout->addLayout(form);
    auto step = choice(form, "分析步", "caePreviewStep", steps, focus);
    auto combined = new QCheckBox("预览连续求解输入");
    combined->setObjectName("caePreviewCombined");
    int active = 0;
    for (auto r : rows("Steps"))
      if (!data(r).value("_cae_disabled").toBool())
        ++active;
    combined->setEnabled(active > 1);
    layout->addWidget(combined);
    auto tabs = new QTabWidget;
    tabs->setObjectName("caePreviewTabs");
    QList<QPlainTextEdit *> pages;
    for (auto title : {"载荷与边界", "输出请求", "相互作用", "分析过程"}) {
      auto page = new QPlainTextEdit;
      page->setReadOnly(true);
      page->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
      page->setObjectName("caePreview" + QString::number(pages.size()));
      pages << page;
      tabs->addTab(page, title);
    }
    tabs->setMinimumHeight(305);
    layout->addWidget(tabs);
    auto refresh = [=] {
      // Project the selected step on a copy. Keep the entire ordered history.
      auto in = w->generator_input();
      auto sid = stepId(step->currentText());
      step->setEnabled(!combined->isChecked());
      if (!combined->isChecked()) {
        bool prior = true;
        for (auto &e : in.entries)
          if (e.kind == "Steps") {
            if (e.id == sid)
              prior = false;
            if (prior && !e.params.value("_cae_disabled").toBool())
              e.params["_cae_preview_prior"] = true;
            e.params["_cae_disabled"] = e.id != sid;
          }
      }
      auto out = MooseInputGenerator::generate(in);
      pages[0]->setPlainText(out.loads + out.bcs + out.functions);
      pages[1]->setPlainText(out.times + out.aux_kernels + out.postprocessors +
                             out.outputs);
      pages[2]->setPlainText(out.interactions + out.mortar_contact);
      pages[3]->setPlainText(out.executioner);
      static const QRegularExpression pressureTimes("pressure_snapshots = '([^']+)'");
      QStringList snapshots;
      auto matches = pressureTimes.globalMatch(out.mortar_contact);
      while (matches.hasNext())
        snapshots.append(matches.next().captured(1).split(' ', Qt::SkipEmptyParts));
      snapshots.removeDuplicates();
      std::sort(snapshots.begin(), snapshots.end(),
                [](const QString &a, const QString &b) { return a.toDouble() < b.toDouble(); });
      notice(out.errors.empty()
                 ? combined->isChecked()
                       ? (out.mortar_contact.contains("type = GmpStepContact")
                              ? QString("连续输入 · 保存节点压力的时刻为 %1，求解端需加载 GmpContact 扩展。")
                                    .arg(snapshots.join(' '))
                          : out.mortar_contact.contains("symbol_names = 'clock now'")
                              ? "连续输入 · 摩擦按分析步线性变化，在输出请求页核对起止时刻。"
                          : out.mortar_contact.contains("TimePostprocessor")
                              ? "连续输入 · 摩擦在换步后首个增量立即切换，在输出请求页核对同步时刻。"
                              : "连续输入 · 在分析过程页核对步边界和对象启停时间。")
                       : "按单步生成输入片段 · "
                         "不改变抑制状态，未执行求解或传递结果。"
                 : "不可生成完整输入 · " + out.errors.join(" / "));
    };
    connect(combined, &QCheckBox::toggled, box, refresh);
    connect(step, &QComboBox::currentIndexChanged, box, refresh);
    button(layout, "返回分析步管理器", "caePreviewBack",
           [=] { manager("Steps", step->currentText()); });
    refresh();
    show();
  }
  void historyControls(QString k, QStringList keys, QVBoxLayout *side,
                       QHBoxLayout *actions, QPushButton *editButton) {
    enum Change { Left, Right, Activate, Deactivate, Reset };
    auto apply = [=](Change change) {
      auto n = selected();
      auto r = row(k, n);
      auto i = keys.indexOf(current);
      if (!r || i < 0 || table->currentColumn() != i + 2)
        return;
      auto p = data(r);
      auto updates = step_view::changes(p);
      auto dest = current;
      auto origin = p.value("_cae_start", "Initial").toString();
      if (change == Left || change == Right) {
        dest = keys.value(i + (change == Left ? -1 : 1));
        if (dest.isEmpty())
          return;
        if (current == origin)
          origin = dest;
        else
          updates[dest] = updates.take(current);
      } else if (change == Deactivate) {
        // Reactivation propagates the preceding definition. Never resurrect
        // discarded modifications (including later explicit _active flags).
        for (auto j = i; j < keys.size(); ++j)
          updates.remove(keys[j]);
        Data off{{"_active", false}};
        if (k == "Loads" && step_view::pointLoadType(p.value("type")) &&
            data(row("Steps", stepName())).value("_cae_force_ramp").toBool())
          off["_cf_unload"] = true;
        updates[current] = off;
      } else {
        updates.remove(current);
      }
      p["_cae_start"] = origin;
      step_view::setChanges(p, updates);
      if (save(k, n, n, p)) {
        current = dest;
        manager(k, n);
      }
    };
    auto left = button(side, "左移", "caeMoveLeft", [=] { apply(Left); });
    auto right = button(side, "右移", "caeMoveRight", [=] { apply(Right); });
    auto activate =
        button(side, "激活", "caeActivate", [=] { apply(Activate); });
    auto disable =
        button(side, "停用", "caeDisable", [=] { apply(Deactivate); });
    disable->setToolTip("停用会丢弃本步和后续步的修改。激活时沿用前一步定义。");
    auto reset = button(actions, "恢复传递", "caeReset", [=] { apply(Reset); });
    auto refresh = [=] {
      auto state = [this](int c) {
        auto cell = table->item(table->currentRow(), c);
        return c >= 2 && cell ? cell->text() : QString();
      };
      int c = table->currentColumn();
      auto s = state(c);
      bool created = s == "已创建", modified = s == "已修改",
           propagated = s == "已传递";
      editButton->setEnabled(created || modified || propagated);
      bool allowInitial = k == "BC" || k == "Interactions";
      left->setEnabled((created && c > (allowInitial ? 2 : 3)) ||
                       (modified && state(c - 1) == "已传递"));
      right->setEnabled((created || modified) && state(c + 1) == "已传递");
      activate->setEnabled(s == "已停用");
      disable->setEnabled(propagated || modified);
      reset->setEnabled(modified);
      auto tip = s == "已停用" ? "已停用，可在此步激活并沿用前一步定义"
                 : disable->isEnabled()
                     ? "停用将丢弃本步及后续修改，激活后沿用前一步定义"
                 : created ? "双击编辑，或移动创建步"
                           : "请选择创建、修改、传递或首次停用的状态格";
      notice("当前分析步  " + stepName() + "  ·  " + tip);
    };
    connect(table, &QTableWidget::currentCellChanged, box, refresh);
    refresh();
  }
  monitor::JobJournal jobJournal() const {
    return {w->project_path_, w->model_workspace_,
            w->model_session_.metadata().value("project_uuid").toString()};
  }

  QList<Data> untrackedJobs() const {
    auto pending = jobJournal().pending();
    const auto jobs = rows("Jobs");
    pending.removeIf([&](const Data &p) {
      if (!validServer(p.value("server").toString(), p.value("cloud").toBool()))
        return true;
      for (auto r : jobs) {
        const auto current = data(r);
        if (current.value("job_id") == p.value("job_id") &&
            current.value("server") == p.value("server"))
          return true;
      }
      return false;
    });
    return pending;
  }

  void recoverMonitoring() {
    const auto pending = untrackedJobs();
    if (pending.isEmpty()) {
      manager("Jobs");
      return;
    }
    auto l = window("恢复作业监控", 820);
    grid(l, {"提交名称", "作业编号", "提交时间", "服务器"});
    for (const auto &p : pending)
      append({p.value("name").toString(), p.value("job_id").toString(),
              p.value("start_time").toString(), p.value("server").toString()});
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table->selectRow(0);
    auto actions = line(l);
    button(actions, "恢复记录", "caeRestoreReceipt", [=] {
      const auto index = table->currentRow();
      if (index < 0 || index >= pending.size() || !running.isEmpty())
        return;
      auto p = pending[index];
      if (!untrackedJobs().contains(p)) {
        notice("提交记录已变化，请返回作业管理器重新核对");
        return;
      }
      const auto name = w->unique_child_name(w->find_root_item("Jobs"), p.take("name").toString());
      const auto path = monitor::LogStream::monitorPath(QDir(p["workdir"].toString()),
                                                       p["job_id"].toString());
      if (QFileInfo(path).isFile())
        p["log"] = path;
      if (save("Jobs", {}, name, p)) {
        close();
        monitor(name);
      }
    });
    button(actions, "取消", "caeCancel", [this] { manager("Jobs"); });
    notice("下列作业已有服务器编号，尚未保存到当前模型。恢复记录后，点“重新连接”查询状态。同名作业将保留。");
    show();
  }

  void manager(QString k, QString focus = {}) {
    stepSelector();
    bool matrix = byStep(k);
    auto l = window(label(k) + "管理器", matrix        ? 750
                                         : k == "Jobs" ? 665
                                                       : 605);
    auto steps = rows("Steps");
    auto keys = ids(steps);
    QStringList heads{"名称", "类型"};
    if (matrix)
      heads << QStringList{"Initial"} << names("Steps");
    else if (k == "Steps")
      heads << "时间周期" << "状态";
    else if (k == "Jobs")
      heads << "状态" << "结果";
    else if (k == "InteractionProperties")
      heads << "切向行为" << "引用数";
    else if (k == "Constraints")
      heads << "主面 / 宿主" << "从面 / 内嵌区";
    QVBoxLayout *side = nullptr;
    if (matrix) {
      auto body = line(l);
      auto content = new QVBoxLayout;
      body->addLayout(content, 1);
      side = new QVBoxLayout;
      body->addLayout(side);
      grid(content, heads);
      table->setSelectionBehavior(QAbstractItemView::SelectItems);
    } else
      grid(l, heads);
    if (matrix)
      table->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    if (matrix && heads.size() > 5)
      table->horizontalHeader()->setSectionResizeMode(
          QHeaderView::ResizeToContents);
    if (k == "Steps")
      append({"Initial", "初始", "—", "始终有效"});
    int pos = -1;
    for (auto r : rows(k)) {
      auto p = data(r);
      QStringList values{r->text(0), p.value("type").toString()};
      if (matrix)
        for (auto step : keys) {
          QString state;
          step_view::at(p, keys, step, &state);
          values << state;
        }
      else if (k == "Steps")
        values << p.value("end_time").toString()
               << (p.value("_cae_disabled").toBool() ? "已抑制" : "活动");
      else if (k == "Jobs") {
        if (p.value("recover_pending").toBool())
          values[1] = "恢复分析";
        values << p.value("status").toString()
               << QFileInfo(p["exodus"].toString()).fileName();
      } else if (k == "Constraints")
        values << p["primary"].toString() << p["secondary"].toString();
      if (k == "field")
        values[1] = "场输出";
      if (k == "history")
        values[1] = p["hist_reaction_force"].toBool() ? "反力" : "平均位移";
      static const QMap<QString, QString> titles{
          {"Contact", "面面接触"},
          {"Gravity", "重力"},
          {"Moment", "力矩 · 等效力偶"},
          {"Concentrated", "集中力"},
          {"GeneralContact", "通用接触 · 仅定义"},
          {"Tie", "绑定"},
          {"Embedded", "内嵌区域"},
          {"PiecewiseLinear", "表格"},
          {"ParsedFunction", "解析表达式"},
          {"PressureAction", "面压力"},
          {"BodyForce", "体力"},
          {"DirichletBC", "指定位移 / 温度"},
          {"FunctionDirichletBC", "幅值边界"},
          {"Encastre", "固支"}};
      values[1] = titles.value(values[1], values[1]);
      if (k == "Constraints" && p["type"] == "Tie" && p["tie_method"] == "node")
        values[1] = "节点到面";
      if (k == "Functions" && p.contains("_cae_interval"))
        values[1] = "等间隔";
      if (k == "Functions" && p.value("_cae_smooth_step").toBool())
        values[1] = "平滑阶跃";
      if (k == "Functions" && p.contains("_cae_definition"))
        values[1] =
            AnalyticAmplitude::title(p.value("_cae_definition").toString());
      if (k == "Interactions" &&
          step_view::at(p, keys, current).value("sliding") == "small")
        values[1] = "小滑移 · 仅定义";
      if ((k == "Constraints" || k == "Interactions") &&
          p["_cae_disabled"].toBool())
        values[1] += "（抑制）";
      if (k == "Steps")
        values[1] = p.value("_cae_procedure", values[1]).toString();
      if (k == "InteractionProperties") {
        values[1] = "接触";
        values << propertyBehavior(p).label()
               << QString::number(propertyUsers(id(r)).size());
      }
      append(values);
      if (matrix) {
        for (int c = 2; c < values.size(); ++c)
          if (values[c] == "未创建" ||
              (c > 2 && values[c] == "已停用" && values[c - 1] == "已停用"))
            table->item(table->rowCount() - 1, c)->setText({});
      }
      if (r->text(0) == focus)
        pos = table->rowCount() - 1;
    }
    stepName();
    if (table->rowCount())
      table->setCurrentCell(pos < 0 ? table->rowCount() - 1 : pos,
                            matrix ? keys.indexOf(current) + 2 : 0);
    if (matrix)
      connect(table, &QTableWidget::currentCellChanged, box,
              [this, keys](int, int c, int, int) {
                if (c >= 2)
                  current = keys.value(c - 2);
                stepSelector();
              });
    if (k == "Steps" || k == "Constraints" || k == "Interactions") {
      auto more = line(l);
      if (k == "Steps") {
        button(more, "逐步输入预览…", "caePreviewSteps",
               [this] { previewStep(selected()); });
        button(more, "上移", "caeUp", [this] { moveStep(-1); });
        button(more, "下移", "caeDown", [this] { moveStep(1); });
      } else {
        button(more, "抑制 / 恢复", "caeSuppress", [=] {
          auto name = selected();
          auto r = row(k, name);
          if (!r)
            return;
          auto p = data(r);
          p["_cae_disabled"] = !p.value("_cae_disabled").toBool();
          if (k == "Constraints" && !p["_cae_disabled"].toBool() &&
              conflictingConstraint(name, p))
            return;
          if (save(k, name, name, p))
            manager(k, name);
        });
      }
    }
    auto actions = line(l);
    button(actions, "创建…", "caeNew", [this, k] { create(k); });
    auto modify = [this, k] {
      auto name = selected();
      if (!row(k, name)) {
        notice("请选择可编辑的行");
        return;
      }
      if (k == "Jobs")
        jobEditor(name);
      else
        editor(k, name);
    };
    auto editButton = button(matrix ? static_cast<QLayout *>(side) : actions,
                             "编辑…", "caeEdit", modify);
    connect(table, &QTableWidget::cellDoubleClicked, editButton,
            &QPushButton::click);
    if (k == "Steps") {
      button(actions, "复制…", "caeCopy", [this] {
        if (row("Steps", selected()))
          stepEditor({}, selected());
      });
      button(actions, "抑制 / 恢复", "caeSuppress", [this] {
        auto n = selected();
        auto r = row("Steps", n);
        if (!r)
          return;
        auto p = data(r);
        p["_cae_disabled"] = !p.value("_cae_disabled").toBool();
        if (save("Steps", n, n, p))
          manager("Steps", n);
      });
      QList<Row *> live;
      for (auto r : rows("Steps"))
        if (!data(r).value("_cae_disabled").toBool())
          live << r;
      if (live.size() > 1) {
        auto first = live.first();
        auto join = new QCheckBox("连续求解 · 使用相同分析过程和增量控制");
        join->setObjectName("caeJoin");
        join->setChecked(data(first).value("_cae_join").toBool());
        l->addWidget(join);
        auto change =
            new QCheckBox("按步切换载荷、边界条件与接触摩擦");
        change->setObjectName("caeSwitchSteps");
        change->setToolTip("载荷与边界条件按幅值时间跨度切换。同一拉格朗日接触对按分析步的默认载荷变化方式切换摩擦。");
        change->setEnabled(join->isChecked());
        change->setChecked(data(first).value("_cae_switch").toBool());
        l->addWidget(change);
        connect(change, &QCheckBox::clicked, box, [=](bool on) {
          auto p = data(first);
          p["_cae_switch"] = on;
          auto name = first->text(0);
          if (save("Steps", name, name, p))
            manager("Steps", name);
        });
        connect(join, &QCheckBox::clicked, box, [=](bool on) {
          auto p = data(first);
          p["_cae_join"] = on;
          auto name = first->text(0);
          if (save("Steps", name, name, p))
            manager("Steps", name);
        });
      }
      notice(
          "Initial "
          "为初始状态。默认只执行一个活动步，连续求解使用首个活动步的设置。");
    } else if (matrix) {
      historyControls(k, keys, side, actions, editButton);
    } else if (k == "Jobs") {
      box->setProperty("jobManager", true);
      const auto pending = untrackedJobs();
      if (!pending.isEmpty()) {
        auto recover = button(l, QString("恢复监控…  %1 份未保存的提交记录").arg(pending.size()),
                              "caeRecoverReceipts", [this] { recoverMonitoring(); });
        recover->setEnabled(running.isEmpty());
      }
      auto submitBtn =
          button(actions, "提交", "caeSubmit", [this] { submit(selected()); });
      auto write = button(actions, "写入输入", "caeWrite", [this] {
        auto n = selected();
        if (snapshot(n))
          monitor(n, true);
      });
      button(actions, "监控…", "caeMonitorJob",
             [this] { monitor(selected()); });
      auto kill =
          button(actions, "终止…", "caeKill", [this] { killJob(selected()); });
      auto result = button(actions, "结果", "caeResults",
                           [this] { results(selected()); });
      auto update = [=] {
        if (!table || !box || !box->property("jobManager").toBool())
          return;
        auto n = selected();
        auto d = data(row("Jobs", n));
        bool ready = !d.empty() && canStart(n, d) &&
                     !d["archived"].toBool() && !pendingRemote(d);
        for (const auto &receipt : pending)
          if (receipt.value("name") == n)
            ready = false;
        write->setEnabled(ready && !d["recover_pending"].toBool());
        submitBtn->setEnabled(ready);
        kill->setEnabled(canStop(n));
        result->setEnabled(hasResults(d));
        QString detail = d["job_id"].toString();
        if (d["status"] == "Waiting")
          detail = waiting(n) ? "本机等待提交 · " +
              QDateTime::fromString(d["scheduled_at"].toString(), Qt::ISODateWithMs)
                  .toLocalTime().toString("yyyy-MM-dd HH:mm:ss")
                             : "等待已中断，请核对时间后重新提交";
        notice(w->active_model_name_ + "  ·  " + d["description"].toString() +
               "  " + detail + "  " + d["reason"].toString());
      };
      connect(table, &QTableWidget::currentCellChanged, box, update);
      update();
      updateJobManager = [this, update] {
        for (int i = 0; i < table->rowCount(); ++i) {
          auto d = data(row("Jobs", table->item(i, 0)->text()));
          table->item(i, 2)->setText(d.value("status").toString());
          table->item(i, 3)->setText(QFileInfo(d.value("exodus").toString()).fileName());
        }
        update();
      };
    } else
      notice("选择对象后编辑，取消操作不写入模型。");
    if (k == "InteractionProperties") {
      button(actions, "复制…", "caeCopy",
             [this] { propertyDialog(selected(), "copy"); });
      button(actions, "重命名…", "caeRename",
             [this] { propertyDialog(selected(), "rename"); });
    }
    if (k != "Jobs")
      button(actions, "删除…", "caeDelete",
             [=] { removeDefinition(k, selected()); });
    button(actions, "关闭", "caeClose", [this] { close(); });
    show();
  }
  void create(QString k) {
    if (k == "Jobs") {
      jobEditor();
      return;
    }
    if (k == "Interactions" || k == "Constraints") {
      interaction(k, {});
      return;
    }
    if (k == "Steps") {
      stepEditor();
      return;
    }
    if (k == "Functions") {
      amplitudeEditor({});
      return;
    }
    editor(k, {});
  }
  void stepEditor(QString old = {}, QString copy = {}) {
    auto p = old.isEmpty() && copy.isEmpty()
                 ? w->default_params_for_kind("Steps")
                 : data(row("Steps", old.isEmpty() ? copy : old));
    bool createNew = old.isEmpty() && copy.isEmpty();
    auto l = window(createNew       ? "创建分析步"
                    : old.isEmpty() ? "复制分析步"
                                    : "编辑分析步",
                    465);
    auto f = new QFormLayout;
    l->addLayout(f);
    auto name =
        edit(f, "名称", "caeName",
             old.isEmpty()
                 ? w->unique_child_name(w->find_root_item("Steps"), "Step-1")
                 : old);
    auto after = choice(f, "插入到此步之后", "caeAfter",
                        QStringList{"Initial"} + names("Steps"),
                        copy.isEmpty() ? stepName() : copy);
    f->setRowVisible(after, old.isEmpty());
    auto category = choice(f, "过程类型", "caeCategory", {"通用", "线性扰动"});
    auto type = choice(f, "分析过程", "caeProcedure",
                       {"静力，通用", "瞬态", "稳态", "动态，显式", "热传导",
                        "温度-位移耦合", "频率提取", "静力，线性扰动"});
    type->setCurrentText(p.value("_cae_procedure", p.value("type") == "Steady"
                                                       ? "稳态"
                                                   : createNew ? "静力，通用"
                                                               : "瞬态")
                             .toString());
    type->setEnabled(createNew);
    f->setRowVisible(category, createNew);
    auto tabs = new QTabWidget;
    tabs->setObjectName("caeStepTabs");
    l->addWidget(tabs);
    auto page = [=](QString label) {
      auto page = new QWidget;
      tabs->addTab(page, label);
      return new QFormLayout(page);
    };
    auto form = page("基本"), inc = page("增量"), solver = page("其他");
    auto period = edit(form, "时间周期", "caePeriod",
                       p.value("end_time", "1").toString());
    auto mode = choice(inc, "类型", "caeIncrement", {"自动", "固定"},
                       p["timestepper_type"] == "IterationAdaptiveDT" ? "自动"
                                                                      : "固定");
    auto max = edit(inc, "最大增量步数", "caeMax",
                    p.value("num_steps", "100000").toString());
    auto dt = edit(inc, "初始增量", "caeDt", p.value("dt", "0.01").toString());
    auto low =
        edit(inc, "最小增量", "caeMin", p.value("dtmin", "1e-15").toString());
    auto high = edit(inc, "最大增量", "caeMaxDt",
                     p.value("dtmax", period->text()).toString());
    auto instantaneous = new QRadioButton("瞬时");
    auto ramp = new QRadioButton("在分析步内线性变化");
    instantaneous->setObjectName("caeStepInstantaneous");
    ramp->setObjectName("caeStepRamp");
    auto variation = new QVBoxLayout;
    variation->addWidget(instantaneous);
    variation->addWidget(ramp);
    solver->addRow("默认载荷随时间的变化", variation);
    ramp->setToolTip("设置新建集中力和力矩的默认幅值，并控制连续接触对的摩擦变化。上一步使用压力表时，线性变化需要求解端加载 GmpContact 扩展。");
    auto setVariation = [=] {
      const bool enabled = type->currentIndex() != 2;
      instantaneous->setEnabled(enabled);
      ramp->setEnabled(enabled);
      const bool linear = createNew ? type->currentIndex() == 0
                                    : p.value("_cae_force_ramp").toBool();
      (linear ? ramp : instantaneous)->setChecked(true);
    };
    setVariation();
    connect(type, &QComboBox::currentIndexChanged, box, setVariation);
    auto tol = edit(solver, "非线性相对容差", "caeRelTol",
                    p.value("nl_rel_tol", "1e-9").toString());
    auto iterations = edit(solver, "最大迭代次数", "caeIterations",
                           p.value("nl_max_its", "50").toString());
    auto display = [=] {
      bool transient = type->currentIndex() != 2;
      period->setEnabled(transient);
      tabs->setTabEnabled(1, transient);
      for (auto x : {low, high})
        inc->setRowVisible(x, mode->currentIndex() == 0);
      notice(
          type->currentIndex() == 4
              ? "瞬态热传导 · 使用 Transient。需另配温度变量、热传导与热容项。"
          : type->currentIndex() > 2 ? "当前过程尚无求解映射。请改选其他过程。"
          : type->currentIndex() == 0
              ? "采用准静态伪时间增量，需搭配 QuasiStatic 物理场。"
          : transient ? "映射 Transient。增量须在最小值和最大值之间。"
                      : "映射 Steady，不使用时间增量。");
    };
    connect(mode, &QComboBox::currentIndexChanged, box, display);
    connect(type, &QComboBox::currentIndexChanged, box, display);
    auto filter = [=] {
      auto list = qobject_cast<QListView *>(type->view());
      if (list)
        for (int i = 0; i < type->count(); ++i)
          list->setRowHidden(i, (i >= 6) != (category->currentIndex() == 1));
    };
    connect(category, &QComboBox::currentIndexChanged, box, [=](int i) {
      filter();
      type->setCurrentIndex(i ? 6 : 0);
    });
    filter();
    auto a = line(l);
    auto next = button(a, "继续…", "caeContinue", [] {});
    auto ok = button(a, "确定", "caeOK", [=]() mutable {
      auto fail = [=](int index, QLineEdit *x, QString reason) {
        tabs->setCurrentIndex(index);
        x->setFocus();
        x->selectAll();
        notice(reason);
      };
      auto good = [](QLineEdit *x) {
        double z = x->text().toDouble();
        return z > 0 && std::isfinite(z);
      };
      if (type->currentIndex() > 2 && type->currentIndex() != 4)
        return;
      p["type"] = type->currentIndex() == 2 ? "Steady" : "Transient";
      // Editing just the variation must not introduce control differences
      // in an existing sequence of imported transient steps.
      if (createNew || p.contains("_cae_procedure"))
        p["_cae_procedure"] = type->currentText();
      if (ramp->isEnabled() && ramp->isChecked())
        p["_cae_force_ramp"] = true;
      else
        p.remove("_cae_force_ramp");
      p["_cae_disabled"] = p.value("_cae_disabled", false);
      if (type->currentIndex() != 2) {
        if (!good(period))
          return fail(0, period, "周期必须为正数");
        if (!good(dt) || dt->text().toDouble() > period->text().toDouble())
          return fail(1, dt, "初始增量必须为正且不超过周期");
        if (max->text().toInt() < 1)
          return fail(1, max, "最大增量步数应为正整数");
        p["dt"] = dt->text();
        p["end_time"] = period->text();
        p["num_steps"] = max->text();
        if (!mode->currentIndex()) {
          if (!good(low) || low->text().toDouble() > dt->text().toDouble())
            return fail(1, low, "最小增量不能超过初始增量");
          if (!good(high) || high->text().toDouble() < dt->text().toDouble())
            return fail(1, high, "最大增量不能小于初始增量");
          p["dtmin"] = low->text();
          p["dtmax"] = high->text();
          p["timestepper_type"] = "IterationAdaptiveDT";
        } else
          for (auto key :
               {"dtmin", "dtmax", "timestepper_type", "optimal_iterations",
                "iteration_window", "growth_factor", "cutback_factor"})
            p.remove(key);
      } else
        for (auto key : {"dt", "end_time", "start_time", "scheme", "dtmin",
                         "dtmax", "timestepper_type", "num_steps",
                         "predictor_type", "optimal_iterations",
                         "iteration_window", "growth_factor", "cutback_factor"})
          p.remove(key);
      if (!good(tol))
        return fail(2, tol, "相对容差须为正数");
      if (iterations->text().toInt() < 1)
        return fail(2, iterations, "迭代次数应为正整数");
      p["nl_rel_tol"] = tol->text();
      if (createNew || p.contains("nl_max_its") || iterations->isModified())
        p["nl_max_its"] = iterations->text();
      auto n = name->text().trimmed();
      if (save("Steps", old, n, p, after->currentIndex())) {
        current = stepId(n);
        manager("Steps", n);
      }
    });
    button(a, "取消", "caeCancel", [this] { manager("Steps"); });
    auto advance = [=] {
      if (type->currentIndex() > 2 && type->currentIndex() != 4) {
        display();
        return;
      }
      tabs->show();
      next->hide();
      ok->show();
      f->setRowVisible(category, false);
      f->setRowVisible(after, false);
      type->setEnabled(false);
      box->setWindowTitle("编辑分析步");
      box->findChild<QLabel *>()->setText("编辑分析步");
      display();
      show();
    };
    connect(next, &QPushButton::clicked, box, advance);
    tabs->setVisible(!createNew);
    ok->setVisible(!createNew);
    next->setVisible(createNew);
    display();
    show();
  }
  void analyticEditor(QString old, QString name, AnalyticAmplitude curve,
                      bool total) {
    const bool periodic = curve.kind == "PERIODIC";
    const bool decay = curve.kind == "DECAY";
    auto l = window("编辑幅值", 460);
    auto f = new QFormLayout;
    l->addLayout(f);
    edit(f, "名称", "caeName", name)->setReadOnly(true);
    choice(f, "类型", "caeKind", {AnalyticAmplitude::title(curve.kind)})
        ->setEnabled(false);
    auto span = choice(f, "时间跨度", "caeSpan", {"分析步时间", "总时间"});
    span->setCurrentIndex(total ? 1 : 0);
    QList<QLineEdit *> fields;
    auto field = [&](QString label, QString id, int i, double fallback = 0) {
      auto e = edit(f, label, id,
                    QString::number(curve.values.value(i, fallback), 'g', 17));
      fields << e;
    };
    QTableWidget *coeff = nullptr;
    if (periodic) {
      field("圆频率 ω", "caeOmega", 1, 1);
      field("起始时间", "caeStartTime", 2);
      field("初始幅值", "caeInitialAmplitude", 3);
      coeff = grid(l, {"A（余弦系数）", "B（正弦系数）"});
      coeff->verticalHeader()->show();
      coeff->setEditTriggers(QAbstractItemView::AllEditTriggers);
      for (int i = 4; i + 1 < curve.values.size(); i += 2)
        append({AnalyticAmplitude::number(curve.values[i]),
                AnalyticAmplitude::number(curve.values[i + 1])});
      if (!coeff->rowCount())
        append({"0", "0"});
      auto actions = line(l);
      button(actions, "添加行", "caeAddRow", [=] {
        append({"", ""});
        coeff->setCurrentCell(coeff->rowCount() - 1, 0);
      });
      button(actions, "删除行", "caeRemoveRow", [=] {
        if (coeff->currentRow() >= 0)
          coeff->removeRow(coeff->currentRow());
      });
      notice("圆频率用弧度/时间表示。按谐波阶次逐行填写 A 和 B，首行为基频。");
    } else {
      field("初始幅值", "caeInitialAmplitude", 0);
      field("幅值", "caeMagnitude", 1, 1);
      field("起始时间", "caeStartTime", 2);
      if (decay) {
        field("衰减时间", "caeDecayTime", 3, 1);
        notice("到达起始时间时加上幅值，此后按指定时间常数指数衰减。");
      } else {
        field("圆频率 1", "caeOmega1", 3, 1);
        field("圆频率 2", "caeOmega2", 4, 1);
        notice("按两个正弦项的乘积调制幅值。圆频率用弧度/时间表示。");
      }
    }
    auto actions = line(l);
    button(actions, "确定", "caeOK", [=] {
      AnalyticAmplitude result{curve.kind, {}};
      if (periodic)
        result.values << double(coeff->rowCount());
      for (auto e : fields) {
        bool ok;
        auto x = e->text().toDouble(&ok);
        if (!ok || !std::isfinite(x)) {
          notice("请填写有限数值");
          e->setFocus();
          return;
        }
        result.values << x;
      }
      if (periodic)
        for (int i = 0; i < coeff->rowCount(); ++i)
          for (int j = 0; j < 2; ++j) {
            bool ok;
            auto x = coeff->item(i, j)->text().toDouble(&ok);
            if (!ok || !std::isfinite(x)) {
              notice("每一阶必须同时填写有限的 A、B 系数");
              coeff->setCurrentCell(i, j);
              return;
            }
            result.values << x;
          }
      auto problem = result.error();
      if (!problem.isEmpty()) {
        notice(problem);
        return;
      }
      if (save("Functions", old, name,
               result.parameters(span->currentIndex() == 1)))
        manager("Functions", name);
    });
    button(actions, "取消", "caeCancel", [=] { manager("Functions", old); });
    if (coeff) {
      box->layout()->activate();
      const int extra = box->sizeHint().height() + 105 - w->height();
      if (extra > 0)
        coeff->setFixedHeight(qMax(76, coeff->height() - extra));
    }
    show(true);
  }
  void amplitudeEditor(QString old) {
    auto p = data(row("Functions", old));
    if (p.contains("_cae_definition")) {
      auto curve = AnalyticAmplitude::read(p);
      if (!curve.error().isEmpty()) {
        notice(curve.error());
        return;
      }
      analyticEditor(old, old, curve, p.value("_cae_time") == "total");
      return;
    }
    auto l = window(old.isEmpty() ? "创建幅值" : "编辑幅值", 460);
    if (!old.isEmpty() && p["type"] != "PiecewiseLinear" &&
        p["type"] != "ParsedFunction") {
      notice("当前幅值类型不支持编辑，已保留原始定义");
      button(l, "关闭", "caeClose", [=] { manager("Functions", old); });
      show();
      return;
    }
    auto f = new QFormLayout;
    l->addLayout(f);
    auto name =
        edit(f, "名称", "caeName",
             old.isEmpty()
                 ? w->unique_child_name(w->find_root_item("Functions"), "Amp-1")
                 : old);
    name->setReadOnly(!old.isEmpty());
    auto type = choice(f, "类型", "caeKind",
                       {"表格", "等间隔", "周期", "调制", "指数衰减",
                        "平滑阶跃", "解析表达式"});
    type->setCurrentText(p.value("_cae_smooth_step").toBool() ? "平滑阶跃"
                         : p.contains("_cae_interval")        ? "等间隔"
                         : p["type"] == "ParsedFunction"      ? "解析表达式"
                                                              : "表格");
    for (QString key : {"PERIODIC", "MODULATED", "DECAY"})
      type->setItemData(type->findText(AnalyticAmplitude::title(key)), key);
    type->setEnabled(old.isEmpty());
    auto span = choice(f, "时间跨度", "caeSpan", {"分析步时间", "总时间"});
    span->setCurrentIndex(
        p.value("_cae_time", old.isEmpty() ? "step" : "total") == "total");
    auto expression = edit(f, "表达式", "caeExpression",
                           p.value("expression", "1").toString());
    auto smoothRow = new QHBoxLayout;
    auto smoothing = new QComboBox;
    smoothing->setObjectName("caeSmoothing");
    smoothing->addItems({"使用求解器默认值", "指定"});
    smoothing->setCurrentIndex(p.contains("_cae_smooth") ? 1 : 0);
    smoothRow->addWidget(smoothing, 1);
    auto fraction = new QLineEdit(p.value("_cae_smooth", .05).toString());
    fraction->setObjectName("caeSmoothValue");
    fraction->setAccessibleName("平滑系数");
    fraction->setMaximumWidth(104);
    smoothRow->addWidget(fraction);
    f->addRow("平滑", smoothRow);
    fraction->setToolTip(
        "平滑系数仅在需要时间导数的动态过程中生效，当前静力步保留设置。");
    auto tabs = new QTabWidget;
    auto sheet = new QWidget;
    auto dataLayout = new QVBoxLayout(sheet);
    tabs->addTab(sheet, "幅值数据");
    l->addWidget(tabs);
    auto controls = new QFormLayout;
    dataLayout->addLayout(controls);
    auto interval = edit(controls, "固定间隔", "caeFixedInterval",
                         p.value("_cae_interval", 1.).toString());
    auto t = grid(dataLayout, {"时间", "幅值"});
    t->setEditTriggers(QAbstractItemView::AllEditTriggers);
    auto xs = p.value("x", "0 1").toString().simplified().split(" ");
    auto ys = p.value("y", "0 1").toString().simplified().split(" ");
    for (int i = 0; i < xs.size(); ++i)
      append({xs[i], ys.value(i)});
    auto updateTimes = [=] {
      if (type->currentText() != "等间隔" || !t->rowCount())
        return;
      QSignalBlocker block(t);
      bool valid;
      const double begin = t->item(0, 0)->text().toDouble(&valid);
      const double delta = interval->text().toDouble();
      for (int i = 0; i < t->rowCount(); ++i) {
        auto item = t->item(i, 0);
        item->setFlags(item->flags().setFlag(Qt::ItemIsEditable, i == 0));
        if (i)
          item->setText(valid ? InpAnalysis::Table::timeAt(begin, delta, i)
                              : QString());
        item->setToolTip(i ? "按首行时间和固定间隔计算" : "输入首个时间");
      }
    };
    connect(interval, &QLineEdit::textChanged, box, updateTimes);
    connect(t, &QTableWidget::cellChanged, box, [=](int row, int column) {
      if (row == 0 && column == 0)
        updateTimes();
    });
    auto tools = line(dataLayout);
    button(tools, "添加行", "caeAddRow", [=] {
      const bool spaced = type->currentText() == "等间隔";
      append({spaced && !t->rowCount() ? "0" : "", ""});
      updateTimes();
      t->setCurrentCell(t->rowCount() - 1, spaced ? 1 : 0);
    });
    button(tools, "删除行", "caeRemoveRow", [=] {
      if (t->currentRow() >= 0) {
        t->removeRow(t->currentRow());
        updateTimes();
      }
    });
    auto a = line(l);
    auto next = button(a, "继续…", "caeContinue", [] {});
    auto ok = button(a, "确定", "caeOK", [=] {
      Data result = p;
      if (type->currentText() == "解析表达式") {
        if (expression->text().trimmed().isEmpty()) {
          notice("请输入表达式");
          return;
        }
        result["type"] = "ParsedFunction";
        result["expression"] = expression->text();
      } else {
        if (type->currentText() == "等间隔") {
          const double delta = interval->text().toDouble();
          if (!std::isfinite(delta) || delta <= 0) {
            notice("固定间隔必须为有限正数");
            interval->setFocus();
            return;
          }
          result["_cae_interval"] = delta;
          updateTimes();
        }
        result.remove("_cae_smooth");
        if (type->currentText() == "平滑阶跃")
          result["_cae_smooth_step"] = true;
        else if (smoothing->currentIndex() == 1) {
          bool valid;
          const double amount = fraction->text().toDouble(&valid);
          if (!valid || !std::isfinite(amount) || amount < 0 || amount > .5) {
            notice("平滑系数须在 0 到 0.5 之间");
            fraction->setFocus();
            return;
          }
          result["_cae_smooth"] = amount;
        }
        QStringList x, y;
        if (t->rowCount() < 2) {
          notice("至少需要两个时间点");
          return;
        }
        for (int i = 0; i < t->rowCount(); i++)
          for (int j = 0; j < 2; j++) {
            bool valid = false;
            auto v = t->item(i, j)->text().trimmed();
            auto z = v.toDouble(&valid);
            if (!valid || !std::isfinite(z) ||
                (!j && (z < 0 || (i && z <= x.last().toDouble())))) {
              t->setCurrentCell(i, j);
              notice("请输入有限数值，时间须非负且严格递增");
              return;
            }
            (j ? y : x) << v;
          }
        result["_cae_time"] = span->currentIndex() ? "total" : "step";
        result["type"] = "PiecewiseLinear";
        result["x"] = x.join(" ");
        result["y"] = y.join(" ");
      }
      auto n = name->text().trimmed();
      if (save("Functions", old, n, result))
        manager("Functions", n);
    });
    connect(smoothing, &QComboBox::currentIndexChanged, box,
            [=](int index) { fraction->setVisible(index == 1); });
    auto page = [=](bool ready) {
      const bool numeric = type->currentText() != "解析表达式";
      const bool spaced = type->currentText() == "等间隔";
      f->setRowVisible(expression, ready && !numeric);
      f->setRowVisible(span, ready && numeric);
      const bool smoothStep = type->currentText() == "平滑阶跃";
      f->setRowVisible(smoothRow, ready && numeric && !smoothStep);
      fraction->setVisible(ready && numeric && !smoothStep &&
                           smoothing->currentIndex() == 1);
      controls->setRowVisible(interval, spaced);
      tabs->setVisible(ready && numeric);
      if (spaced) {
        t->horizontalHeaderItem(0)->setText("时间 / 频率");
        updateTimes();
      }
      next->setVisible(!ready);
      ok->setVisible(ready);
      type->setEnabled(!ready);
      if (ready && smoothStep)
        notice("逐行输入时间和幅值。相邻点间按五次曲线过渡，各点的一阶和二阶导"
               "数均为零。");
      else if (ready && spaced)
        notice("填写固定间隔及首行时间，再逐行填写幅值。静力步采用线性插值，平"
               "滑系数仅保存。");
      else
        notice("分析步时间从创建或修改步起算，传递时保持步末值。总时间从分析起"
               "点连续计时。");
      if (ready && numeric) {
        // Keep both bottom actions in the work window on shorter displays.
        box->layout()->activate();
        const int overflow = box->sizeHint().height() + 105 - w->height();
        if (overflow > 0)
          t->setFixedHeight(qMax(100, t->height() - overflow));
      }
      show(true);
    };
    connect(next, &QPushButton::clicked, box, [=] {
      auto title = name->text().trimmed();
      if (!validObjectName(title)) {
        name->setFocus();
        name->selectAll();
        return;
      }
      if (row("Functions", title)) {
        notice("请输入未使用的幅值名称");
        return;
      }
      auto kind = type->currentData().toString();
      if (!kind.isEmpty()) {
        analyticEditor({}, title, {kind, {}}, false);
        return;
      }
      box->setWindowTitle("编辑幅值");
      box->findChild<QLabel *>()->setText("编辑幅值");
      name->setReadOnly(true);
      page(true);
    });
    button(a, "取消", "caeCancel", [=] { manager("Functions", old); });
    page(!old.isEmpty());
  }

  bool storeAt(QString k, QString old, QString name, Data base, Data patch,
               QString sid) {
    auto origin =
        base.value("_cae_start", old.isEmpty() ? sid : QString("Initial"))
            .toString();
    auto keys = ids(rows("Steps"));
    if (!keys.contains(sid) || !keys.contains(origin) ||
        keys.indexOf(sid) < keys.indexOf(origin)) {
      notice("无法在创建步之前修改，请检查创建步");
      return false;
    }
    if (sid == origin) {
      for (auto key : patch.keys())
        if (!patch[key].isValid())
          base.remove(key);
        else
          base[key] = patch[key];
    } else {
      auto updates = step_view::changes(base);
      if (k == "Interactions" && patch.value("type") == "Contact") {
        // Editing a property must not freeze the inherited geometry. Retain
        // an actual side change, including one made in an earlier period.
        const auto prior = step_view::at(base, keys, keys.at(keys.indexOf(sid) - 1));
        for (auto role : {"primary", "secondary"})
          if (prior.contains(role) && patch.value(role) == prior.value(role))
            patch.remove(role);
      }
      patch["_active"] = true;
      updates[sid] = patch;
      step_view::setChanges(base, updates);
    }
    base["_cae_start"] = origin;
    if (k == "field" || k == "history")
      base["_cae_request"] = k;
    if (!save(k, old, name, base))
      return false;
    current = sid;
    manager(k, name);
    return true;
  }
  void editor(QString k, QString old) {
    if (k == "InteractionProperties") {
      manager(k, old);
      propertyDialog(old, old.isEmpty() ? "create" : "edit");
      return;
    }
    if (k == "Steps") {
      stepEditor(old);
      return;
    }
    if (k == "Functions") {
      amplitudeEditor(old);
      return;
    }
    if (k == "Interactions" || k == "Constraints") {
      interaction(k, old);
      return;
    }
    bool field = k == "field", hist = k == "history", bc = k == "BC",
         output = field || hist;
    auto base = old.isEmpty() ? w->default_params_for_kind(rootName(k))
                              : data(row(k, old));

    auto keys = ids(rows("Steps"));
    stepName();
    if (old.isEmpty() && current == "Initial" && !bc && keys.size() > 1)
      current = keys[1];
    auto p = step_view::at(base, keys, current);
    if (!old.isEmpty() && p.empty()) {
      manager(k, old);
      notice("请选择已创建或活动的状态格。请先恢复已停用项。");
      return;
    }
    if (p.empty())
      p = base;
    auto l = window((old.isEmpty() ? "创建" : "编辑") + label(k), 460);
    auto f = new QFormLayout;
    l->addLayout(f);
    auto n = edit(f, "名称", "caeName",
                  old.isEmpty()
                      ? w->unique_child_name(w->find_root_item(rootName(k)),
                                             field  ? "F-Output-1"
                                             : hist ? "H-Output-1"
                                                    : k + "-1")
                      : old);
    auto steps = names("Steps");
    if (bc || (!old.isEmpty() && current == "Initial"))
      steps.prepend("Initial");
    auto step = choice(f, "分析步", "caeStep", steps, stepName());
    step->setEnabled(old.isEmpty());
    if (output) {
      auto details = new QWidget;
      auto content = new QVBoxLayout(details);
      content->setContentsMargins(0, 0, 0, 0);
      auto detailForm = new QFormLayout;
      content->addLayout(detailForm);
      l->addWidget(details);
      if (old.isEmpty()) {
        auto actions = line(l);
        auto next = button(actions, "继续…", "caeContinue", [] {});
        auto cancel = button(actions, "取消", "caeBack", [=] { manager(k); });
        details->hide();
        connect(next, &QPushButton::clicked, box, [=] {
          if (step->currentIndex() < 0) {
            notice("请先创建分析步");
            return;
          }
          next->hide();
          cancel->hide();
          step->setEnabled(false);
          box->findChild<QLabel *>()->setText("编辑" + label(k));
          details->show();
          show();
        });
      }
      l = content;
      f = detailForm;
      if (field) {
        auto zone = choice(f, "区域", "caeDomain",
                           QStringList{"整个模型"} + boundaries(true),
                           p.value("field_block", "整个模型").toString());
        auto frequency =
            choice(f, "频率", "caeFrequency", {"等时间间隔", "每个增量"});
        frequency->setCurrentIndex(p.contains("times_enabled") &&
                                   !p["times_enabled"].toBool() &&
                                   !old.isEmpty());
        auto value = edit(f, "时间间隔", "caeValue",
                          p.value("times_interval", "0.1").toString());
        auto cadence = [=] {
          f->setRowVisible(value, frequency->currentIndex() == 0);
        };
        connect(frequency, &QComboBox::currentIndexChanged, box, cadence);
        cadence();
        auto variable = edit(f, "材料变量", "caeVariable",
                             p.value("field_outputs").toString());
        connect(zone, &QComboBox::currentIndexChanged, box, [=](int i) {
          colorRegions(i > 0 ? zone->currentText() : "", "", true);
        });
        notice("Exodus 输出模型变量。所选体组只限制附加材料变量，如 "
               "DamageC、DamageT。同一个文件的场请求须统一频率。");
        auto a = line(l);
        button(a, "确定", "caeOK", [=] {
          if (step->currentIndex() < 0 || zone->currentIndex() < 0) {
            notice("请先创建分析步并选择有效区域");
            return;
          }
          auto vars = variable->text().simplified();
          if (!frequency->currentIndex() &&
              !(value->text().toDouble() > 0 &&
                std::isfinite(value->text().toDouble()))) {
            notice("间隔必须为有限正数");
            return;
          }
          if ((zone->currentIndex() > 0 && vars.isEmpty()) ||
              (!vars.isEmpty() &&
               !QRegularExpression(
                    "^[A-Za-z_][A-Za-z_0-9]*( [A-Za-z_][A-Za-z_0-9]*)*$")
                    .match(vars)
                    .hasMatch())) {
            notice("请选择附加材料变量，用空格分隔");
            return;
          }
          Data patch{
              {"times_enabled", frequency->currentIndex() ? "false" : "true"},
              {"times_interval", frequency->currentIndex()
                                     ? QVariant()
                                     : QVariant(value->text())},
              {"field_outputs", vars},
              {"output_exodus", "true"},
              {"field_block", zone->currentIndex()
                                  ? QVariant(zone->currentText())
                                  : QVariant()}};
          storeAt(k, old, n->text().trimmed(), base, patch,
                  stepId(step->currentText()));
        });
        button(a, "取消", "caeCancel", [=] { manager(k, old); });
      } else {
        auto type =
            choice(f, "变量", "caeKind", {"反力  RF1 / RF2 / RF3", "平均位移"});
        type->setCurrentIndex(p["hist_displacement_avg"] == "true");
        auto zone = choice(f, "区域", "caeRegion", boundaries(),
                           p["hist_boundary"].toString());
        choice(f, "频率", "caeFrequency", {"每个增量"});
        auto var = edit(f, "位移变量", "caeVariable",
                        p.value("hist_disp_variable", "disp_z").toString());
        auto repaint = [=] {
          f->setRowVisible(var, type->currentIndex());
          colorRegions(zone->currentText(), "", false);
        };
        for (auto c : {type, zone})
          connect(c, &QComboBox::currentIndexChanged, box, repaint);
        repaint();
        notice("写入 CSV。反力按边界残差求和，需物理场启用残差输出。");
        auto a = line(l);
        button(a, "拾取区域", "caePickRegion", [=] {
          picking = zone;
          notice("拾取边界，中键完成");
        });
        button(a, "确定", "caeOK", [=] {
          if (step->currentIndex() < 0 || zone->currentIndex() < 0 ||
              (type->currentIndex() && var->text().trimmed().isEmpty())) {
            notice("请选择分析步、有效区域和变量");
            return;
          }
          Data patch{
              {"hist_reaction_force", type->currentIndex() ? "false" : "true"},
              {"hist_displacement_avg",
               type->currentIndex() ? "true" : "false"},
              {"hist_boundary", zone->currentText()},
              {"hist_disp_variable", var->text().trimmed()},
              {"csv_execute_on", "initial timestep_end"},
              {"output_csv", "true"}};
          storeAt(k, old, n->text().trimmed(), base, patch,
                  stepId(step->currentText()));
        });
        button(a, "取消", "caeCancel", [=] { manager(k, old); });
      }
      show();
      return;
    }
    auto categories = choice(f, "类别", "caeCategory", {"力学", "热学"});
    QStringList types =
        bc ? QStringList{"DirichletBC", "Encastre", "Xsym",
                         "Ysym",        "Zsym",     "Temperature",
                         "NeumannBC",   "Rotation", "Antisymmetry"}
           : QStringList{"BodyForce",      "Pressure",    "HeatSource",
                         "PressureAction", "Gravity",     "Moment",
                         "Centrifugal",    "Concentrated"};
    QStringList labels =
        bc ? QStringList{"位移 / 转角 · 位移分量",
                         "固支 · 三维实体",
                         "对称 XSYMM",
                         "对称 YSYMM",
                         "对称 ZSYMM",
                         "温度",
                         "给定通量",
                         "转角",
                         "反对称"}
           : QStringList{"体力", "压力 · 单分量", "体热源", "压力 · 全分量",
                         "重力", "力矩",          "离心力", "集中力"};
    auto initial = p["type"].toString();
    if (initial == "FunctionDirichletBC")
      initial = "DirichletBC";
    if (initial == "DirichletBC" && p["variable"] == "T")
      initial = "Temperature";
    if (!types.contains(initial)) {
      notice("此对象类型暂不支持编辑，请保留原定义。");
      button(l, "关闭", "caeClose", [=] { manager(k, old); });
      show();
      return;
    }
    auto kind = choice(f, "所选步可用类型", "caeKind", labels);
    auto thermal = [=](int i) { return bc ? (i == 5 || i == 6) : i == 2; };
    int start = types.indexOf(initial);
    categories->setCurrentIndex(thermal(start));
    kind->setCurrentIndex(start);
    auto filter = [=] {
      auto view = qobject_cast<QListView *>(kind->view());
      if (view)
        for (int i = 0; i < kind->count(); ++i)
          view->setRowHidden(i, thermal(i) != bool(categories->currentIndex()));
    };
    connect(categories, &QComboBox::currentIndexChanged, box, [=](int i) {
      kind->setCurrentIndex(i ? (bc ? 5 : 2) : 0);
      filter();
    });
    filter();
    auto zone = choice(f, "区域", "caeRegion", {});
    auto var = edit(f, "变量 / 分量", "caeVariable",
                    p.value("variable", "u").toString());
    auto distribution =
        choice(f, "分布", "caePressureDistribution", {"均布", "总力"});
    if (p.contains("pressure_total_force"))
      distribution->setCurrentIndex(1);
    auto c1 = edit(f, "CF1", "caeC1", {});
    auto c2 = edit(f, "CF2", "caeC2", {});
    auto value =
        edit(f, "大小", "caeValue",
             p.value("amplitude_scale",
                     p.value("factor", p["type"] == "FunctionDirichletBC"
                                           ? QVariant("1")
                                           : p.value("value", "0")))
                 .toString());
    if (p.contains("pressure_total_force"))
      value->setText(p["pressure_total_force"].toString());
    auto pressureInfo = new QLabel;
    pressureInfo->setObjectName("caePressureInfo");
    pressureInfo->setWordWrap(true);
    f->addRow(pressureInfo);
    auto amp = choice(f, "幅值", "caeAmplitude",
                      QStringList{"恒定"} + names("Functions"),
                      p.value("function", "恒定").toString());
    amp->addItem("线性斜坡", "ramp");
    if (p.value(bc ? "displacement_ramp" : "force_ramp").toBool())
      amp->setCurrentIndex(amp->count() - 1);
    auto pointLoad = [=] {
      return step_view::pointLoadType(types.value(kind->currentIndex()));
    };
    if (!bc && old.isEmpty()) {
      auto defaultAmplitude = [=] {
        if (pointLoad() && data(row("Steps", step->currentText()))
                               .value("_cae_force_ramp")
                               .toBool())
          amp->setCurrentIndex(amp->count() - 1);
        else if (amp->currentData().toString() == "ramp")
          amp->setCurrentIndex(0);
      };
      connect(kind, &QComboBox::currentIndexChanged, box, defaultAmplitude);
      connect(step, &QComboBox::currentIndexChanged, box, defaultAmplitude);
    }
    auto firstNode =
        edit(f, "节点编号", "caeFirstNode", p["node_a"].toString());
    auto secondNode =
        edit(f, "力偶第二节点", "caeSecondNode", p["node_b"].toString());
    QList<QLineEdit *> components{c1, c2, value};
    if (pointLoad()) {
      auto parts = p["components"].toString().simplified().split(' ');
      auto axis =
          QStringList{"disp_x", "disp_y", "disp_z"}.indexOf(var->text());
      auto scalar = value->text();
      for (int j = 0; j < 3; j++)
        components[j]->setText(p.contains("components")
                                   ? parts.value(j)
                                   : (j == axis ? scalar : QString()));
    }
    auto setMode = std::make_shared<bool>(p.contains("node_set"));
    auto setPicker =
        choice(f, "节点集", "caeLoadNodeSet", w->mesh_snapshot_.group_names(0),
               p.value("node_set").toString());
    if (!*setMode ||
        p.value("node_mesh_sha256") != w->mesh_snapshot_.mesh_sha256)
      setPicker->setCurrentIndex(-1);
    auto usingSet = [=] {
      return *setMode && types[kind->currentIndex()] == "Concentrated";
    };
    auto viewportNodes = [=] {
      return types.value(kind->currentIndex()) == "Concentrated" && !usingSet();
    };
    const auto meshHash = w->mesh_snapshot_.mesh_sha256;
    auto totalForce = [=] {
      return types.value(kind->currentIndex()) == "PressureAction" &&
             distribution->currentIndex() == 1;
    };
    auto measure = [=] {
      pressureInfo->setProperty("areaError", QVariant());
      if (meshHash != w->mesh_snapshot_.mesh_sha256)
        return 0.;
      const auto region = zone->currentText();
      QMap<QString, QString> errors;
      auto area = pressure::exteriorAreas(w->mesh_snapshot_, {region}, &errors)
                      .value(region);
      if (errors.contains(region))
        pressureInfo->setProperty("areaError", errors.value(region));
      return area;
    };
    auto pressurePreview = [=] {
      if (types.value(kind->currentIndex()) != "PressureAction")
        return;
      qobject_cast<QLabel *>(f->labelForField(value))
          ->setText(totalForce() ? "总力" : "大小");
      if (!totalForce()) {
        pressureInfo->setText("输入单位面积上的压力，正值指向实体内部。");
        return;
      }
      const auto reason = pressureInfo->property("areaError").toString();
      if (!reason.isEmpty()) {
        pressureInfo->setText(reason);
        return;
      }
      auto area = pressureInfo->property("area").toDouble();
      bool ok = false;
      auto force = value->text().toDouble(&ok);
      pressureInfo->setText(
          !(area > 0.)
              ? "无法确认面积。请选取当前三维网格上有唯一相邻实体的外表面。"
          : !ok || !std::isfinite(force / area)
              ? "请输入有限的总力。"
              : QString("未变形面积 %1 · 均布压力 "
                        "%2\n总力除以初始面积，变形后合力可能改变。")
                    .arg(area, 0, 'g', 10)
                    .arg(force / area, 0, 'g', 10));
    };
    auto refreshArea = [=] {
      if (totalForce())
        pressureInfo->setProperty("area", measure());
      pressurePreview();
    };
    connect(distribution, &QComboBox::currentIndexChanged, box, refreshArea);
    connect(value, &QLineEdit::textChanged, box, pressurePreview);
    connect(zone, &QComboBox::currentIndexChanged, box, refreshArea);
    auto selectedNodes = [=](bool highlight = false) {
      if (!loadNodes ||
          !loadNodes->matches(v->mesh_grid_, w->mesh_snapshot_.mesh_sha256) ||
          QFileInfo(v->current_file()) !=
              QFileInfo(w->mesh_snapshot_.mesh_path))
        return QVariantMap{};
      auto points = loadNodes->resolve(firstNode->text(), highlight);
      // A confirmed rear edge must remain legible through the front skin.
      if (highlight && nodeSkin)
        nodeSkin->GetProperty()->SetOpacity(points.empty() ? 1. : .23);
      return points;
    };
    firstNode->setMaxLength(std::numeric_limits<int>::max());
    if (p.contains("node_selection") &&
        p.value("node_mesh_sha256") == meshHash) {
      auto labels = p.value("node_targets").toMap().keys();
      std::sort(labels.begin(), labels.end(),
                [](const QString &a, const QString &b) {
                  return a.toLongLong() < b.toLongLong();
                });
      firstNode->setText(labels.join(' '));
    }
    connect(firstNode, &QLineEdit::textChanged, box, [=] {
      if (loadNodes && viewportNodes()) {
        selectedNodes(true);
        v->render_window_->Render();
      }
    });
    auto nodePosition = [=](QString text) {
      bool valid = false;
      auto tag = text.toLongLong(&valid);
      if (valid && tag > 0)
        for (auto actor : overlays) {
          if (targets.value(actor) != zone->currentText())
            continue;
          auto grid = actor->GetMapper()->GetInput();
          auto tags = v->mesh_grid_->GetPointData()->GetArray("node_tag");
          if (!tags)
            continue;
          for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
            auto ids = grid->GetCell(i)->GetPointIds();
            for (vtkIdType j = 0; j < ids->GetNumberOfIds(); ++j) {
              auto n = ids->GetId(j);
              if (tags->GetTuple1(n) != tag)
                continue;
              double x[3];
              grid->GetPoint(n, x);
              return QString("%1 %2 %3")
                  .arg(x[0], 0, 'g', 17)
                  .arg(x[1], 0, 'g', 17)
                  .arg(x[2], 0, 'g', 17);
            }
          }
        }
      return QString();
    };
    auto surface = [=] {
      return bc || types[kind->currentIndex()].startsWith("Pressure");
    };
    auto nodal = [=] {
      return bc && types[kind->currentIndex()] != "NeumannBC";
    };
    auto regions = [=] {
      auto items = boundaries(!surface());
      if (nodal())
        items << w->mesh_snapshot_.group_names(0);
      if (types.value(kind->currentIndex()) == "Concentrated" &&
          items.size() > 1)
        items.prepend("全部实体");
      return items;
    };
    auto prompt = new QWidget(box);
    prompt->setObjectName("loadNodePrompt");
    auto methods = new QWidget(box);
    auto methodsRow = new QHBoxLayout(methods);
    methodsRow->setContentsMargins(0, 0, 0, 0);
    auto method = new QComboBox;
    method->setObjectName("loadPickMethod");
    method->setAccessibleName("节点选择方法");
    method->addItems({"逐个", "按角度", "按特征边"});
    auto angle = new QDoubleSpinBox;
    angle->setObjectName("loadPickAngle");
    angle->setAccessibleName("节点选择角度");
    angle->setRange(0, 90);
    angle->setDecimals(1);
    angle->setValue(20);
    angle->setSuffix("°");
    angle->hide();
    methodsRow->addWidget(new QLabel("选择节点"));
    methodsRow->addWidget(method);
    methodsRow->addWidget(angle);
    methodsRow->addStretch();
    l->insertWidget(2, methods);
    auto cycleRow = new QHBoxLayout(prompt);
    cycleRow->setContentsMargins(0, 0, 0, 0);
    l->insertWidget(2, prompt);
    prompt->hide();
    button(cycleRow, "上一个", "loadNodePrevious", [this] {
      if (loadNodes)
        loadNodes->cycle(v->vtk_widget_, -1);
    });
    button(cycleRow, "下一个", "loadNodeNext", [this] {
      if (loadNodes)
        loadNodes->cycle(v->vtk_widget_, 1);
    });
    button(cycleRow, "确定", "loadNodeAccept", [=] {
      if (!loadNodes)
        return;
      QString message;
      loadNodes->accept(firstNode, message);
      notice(message);
    });
    button(cycleRow, "取消", "loadNodeCancel", [this] {
      if (loadNodes)
        loadNodes->clearChoice();
      notice("已放弃候选，保留原选区");
    });
    auto paint = [=] {
      if (usingSet()) {
        colorRegions(setPicker->currentText(), "", true, false, false, true);
        return;
      }
      if (viewportNodes()) {
        colorRegions({}, {}, true);
        if (!targets.empty() && v->mesh_grid_) {
          auto block = zone->count() > 1 && zone->currentIndex() == 0
                           ? QString()
                           : zone->currentText();
          loadNodes = std::make_unique<CaeLoadNodes>(
              v->mesh_grid_, targets, block, meshHash,
              w->mesh_snapshot_.group(block).tags);
          loadNodes->setPrompt(prompt, method, angle);
          if (method->currentIndex())
            showNodeEdges(method->currentIndex());
          selectedNodes(true);
          v->renderer_->AddActor(loadNodes->actor());
          v->render_window_->Render();
        }
        return;
      }
      colorRegions(zone->currentText(), "", !surface(), false, false, nodal());
    };
    connect(zone, &QComboBox::currentIndexChanged, box, [=] {
      if (pickNode && viewportNodes() && !firstNode->text().isEmpty()) {
        firstNode->clear();
        notice("区域已切换，请在当前区域重新选择受力节点");
      }
      paint();
    });
    connect(setPicker, &QComboBox::currentIndexChanged, box, paint);
    auto a = line(l);
    auto sets = button(a, "集合…", "caeLoadSets", [] {});
    auto back = button(a, "上一步", "caeBack", [] {});
    auto next = button(a, "继续…", "caeContinue", [] {});
    auto ok = button(a, "确定", "caeOK", [=] {
      if (step->currentIndex() < 0 ||
          (usingSet() ? setPicker : zone)->currentIndex() < 0) {
        notice(usingSet() ? "请返回上一步，重新选择有效节点集"
                          : "请先选择分析步与有效物理组");
        return;
      }
      auto type = types[kind->currentIndex()];
      bool pressure = type.startsWith("Pressure"),
           fixed = type == "Encastre" || type.endsWith("sym");
      auto variable = var->text().trimmed();
      if (type == "Temperature")
        type = "DirichletBC";
      if (type == "Gravity" &&
          !QStringList{"disp_x", "disp_y", "disp_z"}.contains(variable)) {
        notice("重力分量须为 disp_x、disp_y 或 disp_z");
        return;
      }
      if (type.endsWith("sym")) {
        variable = "disp_" + type.left(1).toLower();
        type = "DirichletBC";
      }
      if (type == "Encastre" && w->mesh_snapshot_.mesh_dim != 3) {
        notice("此固支映射限三维实体");
        return;
      }
      bool valid;
      double magnitude = value->text().toDouble(&valid);
      if (!fixed && !pointLoad() && (!valid || !std::isfinite(magnitude))) {
        notice("请输入有限数值");
        return;
      }
      if (type != "PressureAction" && type != "Encastre" &&
          !QRegularExpression("^[a-zA-Z_][a-zA-Z_0-9]*$")
               .match(variable)
               .hasMatch()) {
        notice("请填写有效变量名");
        return;
      }
      Data patch{{"type", type},
                 {surface() ? "boundary" : "block", zone->currentText()},
                 {pressure ? "factor" : "value", fixed ? "0" : value->text()}};
      if (type != "PressureAction" && type != "Encastre")
        patch["variable"] = variable;
      if (!fixed && type != "NeumannBC") {
        if (amp->currentIndex() < 0) {
          notice("引用的幅值已失效，请重选");
          return;
        }
        if (pointLoad() && amp->currentData().toString() == "ramp") {
          patch["force_ramp"] = true;
        } else if (bc && amp->currentData().toString() == "ramp") {
          if (types[kind->currentIndex()] != "DirichletBC" ||
              step->currentText() == "Initial") {
            notice("线性斜坡只用于分析步中的位移分量");
            return;
          }
          patch["displacement_ramp"] = true;
        } else if (amp->currentIndex() > 0) {
          auto fn = amp->currentText();
          if (pointLoad() &&
              !step_view::scalableAmplitude(data(row("Functions", fn)))) {
            notice("集中力和力矩暂不支持自定义解析表达式");
            return;
          }
          patch["function"] = fn;
          if (bc) {
            if (magnitude != 1 &&
                !step_view::scalableAmplitude(data(row("Functions", fn)))) {
              notice("解析幅值只接受单位大小，请直接编辑表达式");
              return;
            }
            patch["type"] = "FunctionDirichletBC";
            patch["amplitude_scale"] = value->text();
            patch.remove("value");
          }
        }
      }
      if (pointLoad()) {
        QStringList vector;
        for (auto field : components) {
          auto text = field->text().trimmed();
          bool numeric;
          if (text.isEmpty())
            text = "0";
          if (!std::isfinite(text.toDouble(&numeric)) || !numeric) {
            notice("请填写有限数值，空白按零处理");
            field->setFocus();
            return;
          }
          vector << text;
        }
        patch.remove("variable");
        patch.remove("value");
        patch["components"] = vector.join(" ");
        if (viewportNodes()) {
          auto members = selectedNodes();
          if (members.empty()) {
            notice(
                "节点编号无效、重复或网格已变更，请返回上一步重选实体与节点");
            return;
          }
          patch.remove("block");
          patch["node_selection"] = "viewport";
          patch["node_targets"] = members;
          patch["node_mesh_sha256"] = meshHash;
          if (zone->count() > 1 && zone->currentIndex() > 0)
            patch["node_filter"] = zone->currentText();
        } else if (usingSet()) {
          patch.remove("block");
          patch["node_set"] = setPicker->currentText();
          patch["node_targets"] = nodeSetTargets(setPicker->currentText());
          patch["node_mesh_sha256"] = w->mesh_snapshot_.mesh_sha256;
        } else {
          patch["node_a"] = firstNode->text();
          patch["point"] = nodePosition(firstNode->text());
        }
        if (type == "Moment") {
          patch["node_b"] = secondNode->text();
          patch["point_b"] = nodePosition(secondNode->text());
        }
        QString problem;
        step_view::pointSources(patch, &problem, &w->mesh_snapshot_);
        if (!problem.isEmpty()) {
          notice(problem);
          return;
        }
      }
      if (pressure) {
        QVariantList groups;
        w->assembly_instance_specs(&groups);
        for (const auto &item : groups) {
          auto group = item.toMap();
          if (group.value("type") == "InstanceSurface" &&
              group.value("surface_side") == "Oriented" &&
              group.value("name") == zone->currentText()) {
            notice("当前压力映射不能保留表面选侧，请返回选择实体外表面");
            return;
          }
        }
      }
      if (totalForce()) {
        const double area = measure();
        if (!(area > 0.) || !std::isfinite(magnitude / area)) {
          auto reason = pressureInfo->property("areaError").toString();
          notice(reason.isEmpty()
                     ? "无法确认未变形面积，请重选当前网格上的实体外表面"
                     : reason);
          return;
        }
        patch["pressure_total_force"] = magnitude;
        patch["pressure_mesh_sha256"] = meshHash;
        patch["factor"] = QString::number(magnitude / area, 'g', 14);
      }
      if (type == "Pressure") {
        auto i = QStringList{"disp_x", "disp_y", "disp_z"}.indexOf(variable);
        if (i < 0) {
          notice("压力分量请选择 disp_x、disp_y 或 disp_z");
          return;
        }
        patch["component"] = QString::number(i);
      }
      for (auto key : {"pressure_total_force",
                       "pressure_mesh_sha256",
                       "components",
                       "node_set",
                       "node_selection",
                       "node_filter",
                       "node_targets",
                       "node_mesh_sha256",
                       "node_a",
                       "node_b",
                       "point",
                       "point_b",
                       "block",
                       "boundary",
                       "variable",
                       "value",
                       "factor",
                       "function",
                       "amplitude_scale",
                       "component",
                       "displacement_ramp",
                       "force_ramp"})
        if (!patch.contains(key))
          patch[key] = QVariant();
      storeAt(k, old, n->text().trimmed(), base, patch,
              stepId(step->currentText()));
    });
    button(a, "取消", "caeCancel", [=] { manager(k, old); });
    auto phase = std::make_shared<int>(0);
    auto page = [=](int i) {
      *phase = i;
      picking = nullptr;
      pickNode = nullptr;
      kind->setEnabled(!i);
      step->setEnabled(!i);
      n->setReadOnly(i > 0 && !old.isEmpty());
      f->setRowVisible(categories, i == 0);
      auto type = types[kind->currentIndex()];
      bool fixed = type == "Encastre" || type.endsWith("sym");
      bool selecting = i == 1 && viewportNodes();
      methods->setVisible(selecting);
      if (selecting && !nodeTools) {
        nodeTools = new CaeNodeTools(w);
        w->addToolBar(Qt::TopToolBarArea, nodeTools);
        auto reset = [this] {
          if (loadNodes) {
            loadNodes->cancelDrag();
            loadNodes->clearChoice();
          }
        };
        auto pickHelp = [=] {
          reset();
          int m = method->currentIndex();
          angle->setVisible(m > 0);
          showNodeEdges(m);
          notice(!m       ? "点选或拖框选择节点 · Shift 追加，Ctrl 移除"
                 : m == 1 ? "点选外表面节点，沿转角小于设定值的面扩选。"
                          : "点选特征边上的节点，面间转角须大于设定值。交叉处请"
                            "改点边段。");
        };
        connect(method, &QComboBox::currentIndexChanged, box, pickHelp);
        connect(angle, &QDoubleSpinBox::valueChanged, box, pickHelp);
        connect(nodeTools->closest, &QToolButton::toggled, box, [=](bool on) {
          reset();
          notice(
              on ? "单击选择最靠近屏幕的节点或特征边"
                 : "单击重叠节点或特征边，逐个预览。中键确认候选，再按中键完成"
                   "。");
        });
        connect(nodeTools->location, &QComboBox::currentIndexChanged, box, [=] {
          reset();
          notice("选择范围 · " + nodeTools->location->currentText() +
                 "。原选区保留，Shift 追加，Ctrl 移除。");
        });
        for (auto c : {nodeTools->shape, nodeTools->rule})
          connect(c, &QComboBox::currentIndexChanged, box, [=] {
            reset();
            notice(nodeTools->shape->currentIndex() == 2
                       ? "拖出首边，单击其余顶点，中键闭合多边形，再按中键完成"
                         "选择。"
                   : nodeTools->shape->currentIndex() == 1
                       ? "从圆心拖至圆周。Shift 追加，Ctrl 移除，中键完成。"
                       : "拖出矩形，Shift 追加，Ctrl 移除，中键完成。");
          });
      }
      if (nodeTools)
        nodeTools->setVisible(selecting);
      sets->setVisible(i == 1 && type == "Concentrated");
      sets->setText(usingSet() ? "返回视口选取" : "集合…");
      f->setRowVisible(setPicker, i > 0 && usingSet());
      setPicker->setEnabled(i == 1);
      f->setRowVisible(zone, i > 0 && !usingSet());
      f->setRowVisible(var, i == 2 && !fixed && type != "PressureAction" &&
                                !pointLoad());
      for (int j = 0; j < 3; j++) {
        auto field = components[j];
        if (j != 2)
          f->setRowVisible(field, i == 2 && pointLoad());
        auto prefix = type == "Moment" ? "CM" : "CF";
        qobject_cast<QLabel *>(f->labelForField(field))
            ->setText(pointLoad() ? QString("%1%2").arg(prefix).arg(j + 1)
                                  : "大小");
      }
      f->setRowVisible(value, i == 2 && !fixed);
      f->setRowVisible(distribution, i == 2 && type == "PressureAction");
      f->setRowVisible(pressureInfo, i == 2 && type == "PressureAction");
      f->setRowVisible(amp, i == 2 && !fixed && type != "NeumannBC");
      f->setRowVisible(firstNode, i > 0 && pointLoad() && !usingSet());
      f->setRowVisible(secondNode, i > 0 && type == "Moment");
      {
        bool showRamp = pointLoad() || (type == "DirichletBC" &&
                                        step->currentText() != "Initial");
        if (auto list = qobject_cast<QListView *>(amp->view()))
          list->setRowHidden(amp->count() - 1, !showRamp);
        if (!showRamp && amp->currentData().toString() == "ramp")
          amp->setCurrentIndex(0);
      }
      back->setVisible(i > 0 && (i == 2 || old.isEmpty()));
      next->setVisible(i != 2);
      ok->setVisible(i == 2);
      next->setText(i == 1 && !usingSet() ? "完成" : "继续…");
      if (i == 0) {
        clearActors();
        notice("选择分析步、类别和类型，单击继续选择区域。");
      }
      if (i == 1) {
        if (old.isEmpty() && !usingSet()) {
          QSignalBlocker blocker(zone);
          const auto previous = zone->currentText();
          zone->clear();
          zone->addItems(regions());
          if (viewportNodes() && !previous.isEmpty())
            zone->setCurrentText(previous);
          if (type == "Temperature" || type == "HeatSource")
            var->setText("T");
          else if (type == "Pressure" || type == "Gravity" || pointLoad())
            var->setText("disp_z");
        }
        picking = usingSet() ? nullptr : zone;
        paint();
        if (usingSet())
          notice(setPicker->count()
                     ? "选择已有节点集，确认高亮节点后单击继续。"
                     : "当前网格没有可用节点集，请返回视口选取。");
        else if (pointLoad()) {
          pickNode = firstNode;
          notice(type == "Moment"
                     ? "依次点取两个节点作为力臂，中键完成。也可输入编号。"
                     : "点选或拖框选择受力节点。Shift 追加，Ctrl "
                       "移除，中键完成。编号用空格分隔。");
        } else
          notice("在视口选择区域，中键完成，或从现有物理组选择后单击完成。");
      }
      if (i == 2) {
        if (zone->count() == 0) {
          QSignalBlocker blocker(zone);
          zone->addItems(regions());
          auto region = p[surface() ? "boundary" : "block"].toString();
          if (types.value(kind->currentIndex()) == "Concentrated") {
            region = p.value("node_filter", p.value("block", zone->itemText(0)))
                         .toString();
            if (zone->findText(region) < 0)
              region = zone->itemText(0);
          }
          zone->setCurrentIndex(zone->findText(region));
        }
        paint();
        refreshArea();
        notice(
            type == "Moment"
                ? "全局 CM1、CM2、CM3 · "
                  "力矩须垂直于两节点力臂。空白为零，幅值同时作用于两端等效力。"
            : usingSet()
                ? QString("对集合内每个节点分别施加 CF1、CF2、CF3，共 %1 "
                          "个节点。空白为零。")
                      .arg(w->mesh_snapshot_.group(setPicker->currentText())
                               .element_count)
            : type == "Concentrated"
                ? QString("视口选区 · %1 个节点。每节点分别施加 "
                          "CF1、CF2、CF3，空白为零。")
                      .arg(selectedNodes().size())
            : type == "Gravity"
                ? "输入带符号的加速度。须有密度材料属性，单位与模型一致。"
            : fixed ? "所选位移分量固定为零。"
                    : "修改仅作用于当前步及继承此设置的后续步。");
      }
      box->findChild<QLabel *>()->setText((i == 2   ? "编辑"
                                           : i == 1 ? "选择区域 · "
                                                    : "创建") +
                                          label(k));
      show();
    };
    auto advance = [=] {
      if (step->currentIndex() < 0) {
        notice("请先创建分析步");
        return;
      }
      if (kind->currentIndex() > (bc ? 6 : 4) && !pointLoad()) {
        notice("当前求解器没有此类型的输入映射，无法继续");
        return;
      }
      if (*phase == 1 && (usingSet() ? setPicker : zone)->currentIndex() < 0) {
        notice(usingSet() ? "请选择有效节点集" : "没有有效区域");
        return;
      }
      if (*phase == 1 && loadNodes && loadNodes->cycling()) {
        notice("请先确定或取消候选");
        return;
      }
      if (*phase == 1 && viewportNodes() && selectedNodes().empty()) {
        notice("请先选择有效节点。共享节点须指定实体，编号不能重复。");
        return;
      }
      page(*phase + 1);
    };
    connect(sets, &QPushButton::clicked, box, [=] {
      *setMode = !*setMode;
      page(1);
    });
    connect(next, &QPushButton::clicked, box, advance);
    connect(back, &QPushButton::clicked, box, [=] { page(*phase - 1); });
    page(old.isEmpty() ? 0 : 2);
  }
  // Region overlays share the mesh point IDs. A point on two different
  // material blocks needs explicit disambiguation before it can be loaded.
  QVariantMap nodeSetTargets(const QString &name) const {
    auto mesh = v->mesh_grid_;
    if (!mesh ||
        QFileInfo(v->current_file()) != QFileInfo(w->mesh_snapshot_.mesh_path))
      return {};
    auto tags = mesh->GetPointData()->GetArray("node_tag");
    if (!tags)
      return {};
    QHash<vtkIdType, QString> members;
    for (auto actor : overlays) {
      if (targets.value(actor) != name)
        continue;
      auto cells = actor->GetMapper()->GetInput();
      for (vtkIdType i = 0; i < cells->GetNumberOfCells(); ++i) {
        auto ids = cells->GetCell(i)->GetPointIds();
        if (ids->GetNumberOfIds() != 1)
          return {};
        members.insert(ids->GetId(0), QString());
      }
    }
    for (auto actor : overlays) {
      auto block = targets.value(actor);
      if (!w->mesh_snapshot_.has_group(block, w->mesh_snapshot_.mesh_dim))
        continue;
      auto cells = actor->GetMapper()->GetInput();
      for (vtkIdType i = 0; i < cells->GetNumberOfCells(); ++i) {
        auto ids = cells->GetCell(i)->GetPointIds();
        for (vtkIdType j = 0; j < ids->GetNumberOfIds(); ++j) {
          auto member = members.find(ids->GetId(j));
          if (member == members.end())
            continue;
          if (!member->isEmpty() && *member != block)
            return {};
          *member = block;
        }
      }
    }
    QVariantMap result;
    for (auto it = members.cbegin(); it != members.cend(); ++it) {
      double x[3];
      mesh->GetPoint(it.key(), x);
      auto point = QString("%1 %2 %3")
                       .arg(x[0], 0, 'g', 17)
                       .arg(x[1], 0, 'g', 17)
                       .arg(x[2], 0, 'g', 17);
      result.insert(QString::number(qint64(tags->GetTuple1(it.key()))),
                    QVariantMap{{"point", point}, {"block", it.value()}});
    }
    return result;
  }
  void colorRegions(QString first, QString second, bool volume,
                    bool includeEmbedded = false, bool contact = false,
                    bool includeNodes = false) {
    clearActors();
    auto mesh = v->mesh_grid_;
    if (!mesh ||
        QFileInfo(v->current_file()) != QFileInfo(w->mesh_snapshot_.mesh_path))
      return;
    auto tags = mesh->GetCellData()->GetArray("phys_id"),
         dims = mesh->GetCellData()->GetArray("phys_dim");
    if (!tags || !dims)
      return;
    // Gmsh may put a point entity in several physical groups. A single
    // phys_id per VTK cell cannot encode overlapping INP node sets.
    QJsonObject importedSets;
    QHash<int, vtkIdType> pointIds;
    if (includeNodes && !w->mesh_snapshot_.mesh_sha256.isEmpty()) {
      for (auto item : rows("Mesh")) {
        auto info = data(item);
        if (info.value("inp_mesh_hash") != w->mesh_snapshot_.mesh_sha256)
          continue;
        importedSets =
            QJsonDocument::fromJson(info.value("inp_sets").toByteArray())
                .object();
        break;
      }
      if (!importedSets.isEmpty())
        if (auto nodes = mesh->GetPointData()->GetArray("node_tag"))
          for (vtkIdType i = 0; i < mesh->GetNumberOfPoints(); ++i)
            pointIds.insert(int(nodes->GetTuple1(i)), i);
    }
    if (v->actor_ && contact) {
      surfaceOpacity = v->actor_->GetProperty()->GetOpacity();
      v->actor_->GetProperty()->SetOpacity(.17);
    }
    auto mainFaces = contact::faces(first), otherFaces = contact::faces(second);
    for (auto group : w->mesh_snapshot_.groups) {
      if (group.dim != w->mesh_snapshot_.mesh_dim - (volume ? 0 : 1) &&
          !(includeNodes && group.dim == 0) &&
          !(includeEmbedded && group.dim > 0))
        continue;
      vtkNew<vtkUnstructuredGrid> subset;
      subset->SetPoints(mesh->GetPoints());
      subset->Allocate();
      if (group.dim == 0 && importedSets.contains("N:" + group.name)) {
        if (group.name != first && group.name != second)
          continue;
        const auto members = importedSets.value("N:" + group.name).toArray();
        for (const auto &member : members) {
          auto idx = pointIds.value(member.toInt(), -1);
          if (idx >= 0)
            subset->InsertNextCell(VTK_VERTEX, 1, &idx);
        }
      } else {
        // Manifest tags are geometric entity IDs. Resolve the physical ID
        // by dimension and name in the mesh currently shown in the viewport.
        QSet<int> physicalIds;
        for (const auto &live : v->mesh_groups_)
          if (live.dim == group.dim && live.name == group.name)
            physicalIds.insert(live.id);
        if (physicalIds.isEmpty())
          continue;
        for (vtkIdType i = 0; i < mesh->GetNumberOfCells(); ++i)
          if (dims->GetTuple1(i) == group.dim &&
              physicalIds.contains(int(tags->GetTuple1(i))))
            subset->InsertNextCell(mesh->GetCellType(i),
                                   mesh->GetCell(i)->GetPointIds());
      }
      if (!subset->GetNumberOfCells())
        continue;
      vtkNew<vtkDataSetMapper> mapper;
      mapper->SetInputData(subset);
      mapper->ScalarVisibilityOff();
      mapper->SetResolveCoincidentTopologyToPolygonOffset();
      mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-2, -3);
      auto a = vtkSmartPointer<vtkActor>::New();
      a->SetMapper(mapper);
      const bool mainFace = group.name == first || (contact && mainFaces.contains(group.name));
      const bool otherFace = group.name == second || (contact && otherFaces.contains(group.name));
      auto c = mainFace ? QColor("#ee3149")
               : otherFace ? QColor("#c139db")
                                      : QColor("#72b8db");
      auto prop = a->GetProperty();
      prop->SetColor(c.redF(), c.greenF(), c.blueF());
      if (group.dim == 0) {
        prop->SetPointSize(group.name == first ? 13 : 7);
        prop->SetRenderPointsAsSpheres(true);
      }
      prop->SetAmbient(.55);
      bool chosen = mainFace || otherFace;
      if (contact && chosen) {
        prop->SetLineWidth(group.dim == 1 ? 5 : 2);
        prop->EdgeVisibilityOn();
        prop->SetEdgeColor(c.redF(), c.greenF(), c.blueF());
      }
      double opacity = chosen ? 1. : contact ? .05 : .25;
      if (chosen && includeEmbedded && group.dim == w->mesh_snapshot_.mesh_dim)
        opacity = .23;
      if (contact && chosen && !includeEmbedded && !second.isEmpty() &&
          !first.isEmpty())
        opacity = .65;
      prop->SetOpacity(opacity);
      v->renderer_->AddActor(a);
      overlays << a;
      targets[a] = group.name;
    }
    v->render_window_->Render();
  }
  bool eventFilter(QObject *o, QEvent *e) override {
    if ((e->type() == QEvent::ShortcutOverride ||
         e->type() == QEvent::KeyPress) &&
        static_cast<QKeyEvent *>(e)->key() == Qt::Key_F1) {
      auto target = qobject_cast<QWidget *>(o);
      if (target && target->window() != w->help_work_window_ &&
          (target == w || w->isAncestorOf(target) ||
           target->window()->parentWidget() == w)) {
        e->accept();
        if (e->type() == QEvent::KeyPress)
          help(target);
        return true;
      }
    }
    if (groupView && box && box->isVisible() && e->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape &&
        (o == v->vtk_widget_ || o == box || box->isAncestorOf(qobject_cast<QWidget *>(o)))) {
      if (!groupView->cancelPick())
        dismissGroup();
      return true;
    }
    if (pickNode && loadNodes && loadNodes->cycling() &&
        e->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape &&
        (o == v->vtk_widget_ || o == box ||
         box->isAncestorOf(qobject_cast<QWidget *>(o)))) {
      loadNodes->clearChoice();
      notice("已放弃候选，保留原选区");
      return true;
    }
    if (box && picking && e->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape &&
        (o == v->vtk_widget_ || o == box || box->isAncestorOf(qobject_cast<QWidget *>(o)))) {
      auto cancel = box->findChild<QPushButton *>("caeCancelPairPick");
      if (cancel && cancel->isVisible() && !picking->view()->isVisible()) {
        cancel->click();
        return true;
      }
    }
    if (o != v->vtk_widget_)
      return false;
    if (loadNodes && e->type() == QEvent::Leave)
      loadNodes->leave();
    if (groupView && box && box->isVisible())
      return groupView->eventOnView(v->vtk_widget_, e);
    if (!picking || !box)
      return false;
    if (e->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
      if (loadNodes) {
        if (loadNodes->cancelDrag()) {
          notice("已放弃本次拖选，保留原选区");
          return true;
        }
        box->findChild<QPushButton *>("caeCancel")->click();
        return true;
      }
      picking = nullptr;
      pickNode = nullptr;
      notice("已退出选取");
      return true;
    }
    if (loadNodes && nodeTools && pickNode &&
        (e->type() == QEvent::MouseButtonPress ||
         e->type() == QEvent::MouseMove ||
         e->type() == QEvent::MouseButtonRelease)) {
      QString message;
      if (loadNodes->handle(v->vtk_widget_, v->renderer_,
                            static_cast<QMouseEvent *>(e), pickNode, message,
                            *nodeTools)) {
        if (!message.isEmpty())
          notice(message);
        return true;
      }
    }
    if (e->type() != QEvent::MouseButtonPress)
      return false;
    auto event = static_cast<QMouseEvent *>(e);
    if (event->button() == Qt::MiddleButton) {
      if (!loadNodes && picking->objectName() != "caePairSurface") {
        picking = nullptr;
        pickNode = nullptr;
      }
      auto next = box->findChild<QPushButton *>("caeContinue");
      if (next && next->isVisible())
        next->click();
      else
        notice("选择已完成");
      return true;
    }
    if (event->button() != Qt::LeftButton)
      return false;
    vtkNew<vtkCellPicker> picker;
    picker->PickFromListOn();
    for (auto a : overlays)
      if (picking->objectName() != "caePairSurface" || picking->findText(targets.value(a)) >= 0)
        picker->AddPickList(a);
    auto p = event->position();
    auto size = v->render_window_->GetSize();
    picker->Pick(p.x() * size[0] / v->vtk_widget_->width(),
                 size[1] - 1 - p.y() * size[1] / v->vtk_widget_->height(), 0,
                 v->renderer_);
    auto hit = targets.value(picker->GetActor());
    if (pickNode) {
      auto id = picker->GetPointId();
      auto tags = v->mesh_grid_
                      ? v->mesh_grid_->GetPointData()->GetArray("node_tag")
                      : nullptr;
      if (!tags || id < 0 || id >= tags->GetNumberOfTuples() || hit.isEmpty() ||
          picking->findText(hit) < 0) {
        notice("未命中实体节点，请重选");
        return true;
      }
      auto tag = QString::number(qint64(tags->GetTuple1(id)));
      auto first = box->findChild<QLineEdit *>("caeFirstNode");
      auto second = box->findChild<QLineEdit *>("caeSecondNode");
      if (picking->currentText() != hit) {
        first->clear();
        second->clear();
        pickNode = first;
        picking->setCurrentText(hit);
      }
      pickNode->setText(tag);
      bool more = pickNode == first && second->isVisible();
      pickNode = more ? second : first;
      notice("已选节点 " + tag + (more ? " · 请选择第二节点" : " · 中键完成"));
      return true;
    }
    if (hit.isEmpty() || picking->findText(hit) < 0)
      notice("未命中物理组，请重选或使用下拉列表");
    else {
      auto c = picking;
      c->setCurrentText(hit);
      picking = c;
      notice("已选 " + hit + " · 中键完成");
    }
    return true;
  }
  // Distance from nodes of the secondary group to actual primary cells.
  // For embedded regions the entire node set must lie inside the host
  // tolerance.
  double separation(QString main, QString other, bool embedded,
                    QList<QPair<vtkIdType, double>> *distances = nullptr,
                    double *meanSize = nullptr) const {
    auto cells = [&](QString name) -> vtkDataSet * {
      for (auto a : overlays)
        if (targets.value(a) == name)
          return a->GetMapper()->GetInput();
      return nullptr;
    };
    auto host = cells(main), candidate = cells(other);
    if (!host || !candidate)
      return -1;
    vtkNew<vtkStaticCellLocator> locator;
    if (meanSize) {
      double sum = 0;
      int count = 0;
      for (vtkIdType i = 0; i < host->GetNumberOfCells(); ++i) {
        auto cell = host->GetCell(i);
        for (int j = 0; j < cell->GetNumberOfEdges(); ++j) {
          auto edge = cell->GetEdge(j);
          double a[3], b[3];
          edge->GetPoints()->GetPoint(0, a);
          edge->GetPoints()->GetPoint(1, b);
          sum += std::hypot(b[0] - a[0], b[1] - a[1], b[2] - a[2]);
          ++count;
        }
      }
      if (!count)
        return -1;
      *meanSize = sum / count;
    }
    locator->SetDataSet(host);
    locator->BuildLocator();
    vtkNew<vtkGenericCell> scratch;
    double d = embedded ? 0 : std::numeric_limits<double>::infinity();
    QSet<vtkIdType> seen;
    for (vtkIdType i = 0; i < candidate->GetNumberOfCells(); ++i) {
      auto pts = candidate->GetCell(i)->GetPointIds();
      for (vtkIdType j = 0; j < pts->GetNumberOfIds(); ++j) {
        auto id = pts->GetId(j);
        if (seen.contains(id))
          continue;
        seen.insert(id);
        double p[3], closest[3], dist;
        vtkIdType hit = -1;
        int sub;
        candidate->GetPoint(id, p);
        locator->FindClosestPoint(p, closest, scratch, hit, sub, dist);
        if (hit < 0)
          return -1;
        if (distances)
          distances->append({id, std::sqrt(dist)});
        d = embedded ? qMax(d, dist) : qMin(d, dist);
      }
    }
    return seen.isEmpty() ? -1 : std::sqrt(d);
  }
  QSet<vtkIdType> constrainedNodes(QString name) const {
    QSet<vtkIdType> nodes;
    const auto faces = contact::faces(name);
    for (auto actor : overlays)
      if (targets.value(actor) == name || faces.contains(targets.value(actor))) {
        auto grid = actor->GetMapper()->GetInput();
        for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
          auto ids = grid->GetCell(i)->GetPointIds();
          for (vtkIdType j = 0; j < ids->GetNumberOfIds(); ++j)
            nodes.insert(ids->GetId(j));
        }
      }
    return nodes;
  }
  bool conflictingConstraint(QString old, const Data &patch) {
    for (auto item : rows("Constraints")) {
      const auto other = data(item);
      if (item->text(0) == old || other.value("_cae_disabled").toBool())
        continue;
      if (other.value("secondary") == patch.value("secondary")) {
        notice(
            QString("重复约束 · 区域 %1 已由 %2 使用，请重选或先抑制原约束。")
                .arg(patch.value("secondary").toString(), item->text(0)));
        return true;
      }
      auto overlap = constrainedNodes(other.value("secondary").toString());
      overlap.intersect(constrainedNodes(patch.value("secondary").toString()));
      if (!overlap.empty()) {
        notice(QString("从域与 %1 共享 %2 个受约束节点，请重选或抑制原约束。")
                   .arg(item->text(0))
                   .arg(overlap.size()));
        return true;
      }
    }
    return false;
  }
  static TangentialBehavior propertyBehavior(const Data &p) {
    auto column = [&](const char *key) {
      return p.value(key).toString().simplified().split(' ',
                                                        Qt::SkipEmptyParts);
    };
    auto coefficients = column("friction_coefficients");
    return {p.value("model") == "coulomb",
            p.value("friction_coefficient", coefficients.value(0, "0.15"))
                .toString(),
            p.value("tangential_defined").toBool(),
            p.value("formulation") == "mortar",
            column("friction_pressures"),
            coefficients};
  }
  QStringList propertyUsers(const QString &key) const {
    QStringList users;
    for (auto pair : rows("Interactions"))
      if (contact::references(data(pair), key))
        users << pair->text(0);
    return users;
  }
  void propertyDialog(QString source, QString action,
                      QComboBox *selector = nullptr) {
    const QString k = "InteractionProperties";
    auto item = row(k, source);
    if (!item && action != "create")
      return;
    auto initial = data(item);
    auto original = id(item);
    auto write = [=](QString name, Data params) {
      auto old = action == "edit" || action == "rename" ? source : QString();
      if (!old.isEmpty() && id(row(k, old)) != original) {
        notice("原属性已变化，请重新选择");
        return;
      }
      if (!save(k, old, name, params))
        return;
      if (selector) {
        selector->addItem(name, id(row(k, name)));
        selector->setCurrentIndex(selector->count() - 1);
      } else
        manager(k, name);
    };
    auto open = [=](QString name) {
      auto editor = new ContactPropertyEditor(
          box, name, propertyBehavior(initial), false,
          initial.value("formulation", "penalty") == "penalty");
      connect(editor, &QDialog::accepted, box, [=] {
        auto behavior = editor->behavior();
        Data params{{"type", "ContactProperty"},
                    {"tangential_defined", behavior.defined},
                    {"model", behavior.coulomb ? "coulomb" : "frictionless"},
                    {"formulation", behavior.mortar             ? "mortar"
                                    : editor->penaltySelected() ? "penalty"
                                                                : "kinematic"}};
        behavior.write(params);
        write(name, params);
      });
      editor->show();
    };
    if (action == "edit") {
      open(source);
      return;
    }
    auto dialog = new QDialog(box, Qt::Tool);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::WindowModal);
    bool create = action == "create";
    dialog->setWindowTitle(create             ? "创建相互作用属性"
                           : action == "copy" ? "复制相互作用属性"
                                              : "重命名相互作用属性");
    auto form = new QFormLayout(dialog);
    auto name =
        edit(form, "名称", "caePropertyName",
             action == "rename"
                 ? source
                 : w->unique_child_name(w->find_root_item(k),
                                        create ? "IntProp-1" : source + "-1"));
    if (create)
      choice(form, "类型", "caePropertyType", {"接触"});
    auto hint = new QLabel;
    form->addRow(hint);
    auto controls = new QDialogButtonBox;
    controls->addButton(create ? "继续…" : "确定", QDialogButtonBox::AcceptRole)
        ->setObjectName("caePropertyNext");
    controls->addButton("取消", QDialogButtonBox::RejectRole)
        ->setObjectName("caePropertyBack");
    form->addRow(controls);
    connect(controls, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(controls, &QDialogButtonBox::accepted, dialog, [=] {
      auto title = name->text().trimmed();
      if (!validObjectName(title) || row(k, title)) {
        hint->setText("名称无效或已使用，请重新输入");
        name->selectAll();
        return;
      }
      dialog->accept();
      if (create)
        open(title);
      else
        write(title, initial);
    });
    name->selectAll();
    dialog->show();
  }
  void findContactPairs(bool ties) {
    auto outer = window("查找接触对", 720);
    auto panel = new QWidget;
    outer->addWidget(panel);
    auto layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    auto prompt = new QWidget;
    outer->addWidget(prompt);
    prompt->hide();
    auto instructions = new QVBoxLayout(prompt);
    instructions->setContentsMargins(0, 0, 0, 0);
    auto surface = new QComboBox;
    surface->setObjectName("caePairSurface");
    instructions->addWidget(surface);
    auto confirm = line(instructions);
    auto next = button(confirm, "确定", "caeContinue", [] {});
    auto abort = button(confirm, "取消", "caeCancelPairPick", [] {});
    const auto revision = w->model_session_.revision();
    auto tabs = new QTabWidget;
    tabs->setObjectName("caePairOptions");
    layout->addWidget(tabs);
    auto general = new QWidget;
    auto advanced = new QWidget;
    tabs->addTab(general, "常规");
    tabs->addTab(advanced, "高级");
    auto options = new QFormLayout(general);
    auto extra = new QFormLayout(advanced);
    auto angle = [](QFormLayout *form, QString label, QString key) {
      auto enabled = new QCheckBox(label);
      enabled->setObjectName(key);
      enabled->setChecked(true);
      auto degrees = new QLineEdit("20");
      degrees->setAccessibleName(label);
      degrees->setObjectName(key + "Angle");
      degrees->setToolTip("相邻面在公共边处的法向夹角，单位为度");
      form->addRow(enabled, degrees);
      connect(enabled, &QCheckBox::toggled, degrees, &QWidget::setEnabled);
      return qMakePair(enabled, degrees);
    };
    auto domain = choice(options, "搜索范围", "caePairDomain", {"全部命名网格表面"});
    domain->addItems(boundaries());
    auto limit = edit(options, "分离容差", "caePairDistance", "0.001");
    auto extend = angle(options, "按角度延伸每个检出的表面 (°)", "caePairExtend");
    auto combine = angle(extra, "合并夹角以内的接触对 (°)", "caePairAutoMerge");
    auto overclosed = new QCheckBox("包括过闭合表面");
    overclosed->setObjectName("caePairOverclosed");
    overclosed->setChecked(true);
    extra->addRow(overclosed);
    auto offset = new QCheckBox("包括不重叠的相对表面");
    offset->setObjectName("caePairOffset");
    extra->addRow(offset);
    auto property = choice(options, "默认相互作用属性", "caePairProperty", {"无摩擦"});
    for (auto item : rows("InteractionProperties"))
      property->addItem(item->text(0), id(item));
    auto search = new QPushButton("查找接触对");
    search->setObjectName("caeSearchPairs");
    layout->addWidget(search);
    auto controls = line(layout);
    auto existing = new QCheckBox("显示已有相互作用和绑定");
    existing->setObjectName("caeShowExistingPairs");
    controls->addWidget(existing);
    controls->addWidget(new QLabel("名称筛选"));
    auto filter = new QLineEdit;
    filter->setObjectName("caePairFilter");
    filter->setPlaceholderText("输入名称，按回车筛选");
    controls->addWidget(filter);
    auto candidates = grid(layout, ContactCandidates::headers());
    candidates->setFixedHeight(173);
    auto drafts = new ContactCandidates(candidates, property, filter, existing, ids(rows("Steps")),
                                        QStringList{"Initial"} + names("Steps"));
    auto tool = [=](QString key, QString label, QString icon, Action fn) {
      auto b = button(controls, {}, key, fn);
      b->setFixedWidth(32);
      b->setAccessibleName(label);
      b->setToolTip(label);
      b->setIcon(icons::get(icon));
      return b;
    };
    auto add = tool("caeAddPair", "添加", "tree_add", [] {});
    auto remove = tool("caeRemovePair", "删除", "tree_remove", [] {});
    auto visible = tool("caeHighlightPairs", "在视口中高亮显示", "apply_view", [] {});
    visible->setCheckable(true);
    visible->setChecked(true);
    auto cells = tool("caeEditCells", "编辑单元格…", "tree_rename", [] {});
    auto merge = tool("caeMergePairs", "合并", "bool_fuse", [] {});
    auto measure = tool("caeMeasurePair", "重新计算间隙…", "dim_distance", [] {});
    auto swap = tool("caeSwapCandidate", "交换主从面", "preview_merge", [] {});
    tool("caePairColumns", "编辑可见列…", "show_table_preview", [=] { drafts->columns(); });
    auto actions = line(layout);
    auto timer = new QTimer(box);
    auto commit = button(actions, "确定", "caeOK", [=] {
      if (revision != w->model_session_.revision()) {
        notice("模型已改变，请重新打开查找接触对");
        return;
      }
      QList<ModelEdit> batch;
      QSet<QString> used, mains, secondaries, edited;
      QSet<vtkIdType> tieNodes;
      auto properties = contact::index(w->collect_model_entries());
      for (int i = 0; i < candidates->rowCount(); ++i)
        if (drafts->changed(i)) {
          if (!drafts->objectId(i).isEmpty())
            edited.insert(drafts->objectId(i));
          for (const auto &key : drafts->absorbed(i))
            edited.insert(key);
        }
      // Validate the final set, not each change against its own saved row.
      for (auto kind : {"Interactions", "Constraints"})
        for (auto item : rows(kind)) {
          auto p = data(item);
          if (edited.contains(id(item)) || p.value("_cae_disabled").toBool() ||
              (p.value("type") != "Contact" && p.value("type") != "Tie"))
            continue;
          mains.unite(contact::faces(p.value("primary").toString()));
          const auto secondary = p.value("secondary").toString();
          secondaries.unite(contact::faces(secondary));
          if (p.value("type") == "Tie")
            tieNodes.unite(constrainedNodes(secondary));
        }
      auto rejectRow = [=](int i, const QString &reason) {
        filter->clear();
        drafts->filterRows();
        candidates->setCurrentCell(i, 0);
        notice(reason);
      };
      for (int i = 0; i < candidates->rowCount(); ++i) {
        if (!drafts->changed(i))
          continue;
        Data p = drafts->draft(i);
        const auto main = p["primary"].toString(), secondary = p["secondary"].toString();
        const bool tie = p["type"] == "Tie";
        if (!tie) {
          const auto h = drafts->history(i, drafts->changedSides(i));
          if (!h.error.isEmpty()) {
            rejectRow(i, h.error);
            return;
          }
        }
        ModelEdit change;
        change.kind = tie ? "Constraints" : "Interactions";
        change.name = candidates->item(i, 0)->text().trimmed();
        auto key = drafts->objectId(i);
        if (!key.isEmpty()) {
          change.action = drafts->converts(i) ? ModelEdit::ConvertPair : ModelEdit::Replace;
          change.id = core::ObjectId(key);
        }
        auto sibling = row(change.kind, change.name);
        if (!validObjectName(change.name) || (sibling && id(sibling) != key) ||
            used.contains(change.kind + "/" + change.name)) {
          rejectRow(i, "候选名称无效或重复，请修改第 " + QString::number(i + 1) + " 行");
          return;
        }
        used.insert(change.kind + "/" + change.name);
        if (!p.value("_cae_disabled").toBool()) {
          auto nodes = constrainedNodes(secondary);
          const auto a = contact::faces(main), b = contact::faces(secondary);
          if (a.intersects(b) || secondaries.intersects(b) || mains.intersects(b) ||
              secondaries.intersects(a) || nodes.intersects(tieNodes)) {
            rejectRow(i, "请检查 " + change.name + " 的主从面，避免重复使用从面");
            return;
          }
          mains.unite(a);
          secondaries.unite(b);
          if (tie)
            tieNodes.unite(nodes);
        }
        if (!tie && p.contains("contact_property_id")) {
          auto resolved = p;
          if (!contact::resolve(resolved, properties)) {
            rejectRow(i, "接触属性无效，请重新选择");
            return;
          }
          if (resolved.value("formulation") == "penalty") {
            if (!p.contains("penalty"))
              p["penalty"] = "1e12";
            if (!p.contains("normalize_penalty"))
              p["normalize_penalty"] = "true";
          }
        }
        change.params = key.isEmpty() ? w->normalize_params_for_kind(change.kind, p) : p;
        batch << change;
        for (const auto &key : drafts->absorbed(i)) {
          ModelEdit remove;
          remove.action = ModelEdit::Remove;
          remove.id = core::ObjectId(key);
          batch << remove;
        }
      }
      if (batch.empty()) {
        notice("请勾选新接触对或修改已有记录");
        return;
      }
      if (applyEdits(batch)) {
        current = "Initial";
        manager(batch.first().kind, batch.first().name);
      }
    });
    button(actions, "取消", "caeCancel", [this] { close(); });
    auto refresh = [=] {
      add->setEnabled(!timer->isActive());
      remove->setEnabled(!timer->isActive() && drafts->canRemove());
      merge->setEnabled(!timer->isActive() && drafts->selectedRows().size() >= 2);
      cells->setEnabled(!timer->isActive() && !drafts->selectedEditors().isEmpty());
      bool pending = false;
      for (int i = 0; i < candidates->rowCount(); ++i)
        pending |= drafts->changed(i);
      commit->setEnabled(!timer->isActive() && pending);
      int i = candidates->currentRow();
      swap->setEnabled(!timer->isActive() && i >= 0 && !candidates->isRowHidden(i));
      measure->setEnabled(swap->isEnabled());
    };
    auto highlight = [=] {
      int i = candidates->currentRow();
      if (visible->isChecked() && i >= 0 && !candidates->isRowHidden(i))
        colorRegions(candidates->item(i, 1)->text(), candidates->item(i, 2)->text(),
                     false, false, true);
      else
        clearActors();
      refresh();
    };
    connect(visible, &QPushButton::toggled, box, highlight);
    connect(remove, &QPushButton::clicked, box, [=] {
      drafts->removeSelected();
      highlight();
      notice("已删除所选新候选。已有相互作用和绑定请在管理器中删除。");
    });
    auto nameGenerator = [=] {
      const auto saved = names(ties ? "Constraints" : "Interactions");
      QSet<QString> used(saved.cbegin(), saved.cend());
      for (int i = 0; i < candidates->rowCount(); ++i)
        used.insert(candidates->item(i, ContactCandidates::Name)->text().trimmed());
      return [used, ties, serial = 0]() mutable {
        QString name;
        do {
          name = QString(ties ? "Tie-%1" : "Int-%1").arg(++serial);
        } while (used.contains(name));
        return name;
      };
    };
    auto primary = std::make_shared<QString>();
    auto chooseSurface = [=] {
      picking = surface;
      QSignalBlocker guard(surface);
      surface->clear();
      auto names = boundaries();
      names.removeAll(*primary);
      surface->addItems(names);
      surface->setCurrentIndex(-1);
      next->setEnabled(false);
      colorRegions(*primary, {}, false, false, true);
      notice(primary->isEmpty() ? "在视口选择主面（红色），然后单击确定或按中键"
                                : "主面 " + *primary + " · 选择从面（品红色），然后单击确定或按中键");
    };
    connect(surface, &QComboBox::currentTextChanged, box, [=](QString name) {
      next->setEnabled(!name.isEmpty());
      if (primary->isEmpty())
        colorRegions(name, {}, false, false, true);
      else
        colorRegions(*primary, name, false, false, true);
    });
    auto finishPick = [=] {
      picking = nullptr;
      prompt->hide();
      box->setFixedWidth(720);
      panel->show();
      highlight();
      show(true);
    };
    connect(abort, &QPushButton::clicked, box, [=] {
      finishPick();
      notice("已取消添加，候选表保持不变");
    });
    connect(add, &QPushButton::clicked, box, [=] {
      if (revision != w->model_session_.revision() || session != w->model_session_.session_id()) {
        notice("模型已改变，请重新打开查找接触对");
        return;
      }
      if (boundaries().size() < 2) {
        notice("需要至少两个命名网格表面");
        return;
      }
      primary->clear();
      panel->hide();
      prompt->show();
      box->setFixedWidth(342);
      chooseSurface();
      show(true);
    });
    connect(next, &QPushButton::clicked, box, [=] {
      if (revision != w->model_session_.revision() || session != w->model_session_.session_id()) {
        close();
        notice("模型已改变，请重新打开查找接触对");
        return;
      }
      const auto name = surface->currentText();
      if (name.isEmpty())
        return;
      if (primary->isEmpty()) {
        *primary = name;
        chooseSurface();
        return;
      }
      auto duplicate = [=](QString a, QString b) {
        auto x = contact::faces(a), y = contact::faces(b);
        return (x.contains(*primary) && y.contains(name)) ||
               (y.contains(*primary) && x.contains(name));
      };
      for (int i = 0; i < candidates->rowCount(); ++i)
        if (duplicate(candidates->item(i, 1)->text(), candidates->item(i, 2)->text())) {
          notice("该面对应的候选已存在，请重选从面");
          return;
        }
      for (auto kind : {"Interactions", "Constraints"})
        for (auto item : rows(kind)) {
          const auto p = data(item);
          if ((p["type"] == "Contact" || p["type"] == "Tie") &&
              duplicate(p["primary"].toString(), p["secondary"].toString())) {
            notice("已有相互作用或绑定使用这两个表面，请重选从面");
            return;
          }
        }
      auto nextName = nameGenerator();
      drafts->add(nextName(), *primary, name, -1., ties);
      const int i = candidates->rowCount() - 1;
      candidates->item(i, 0)->setData(ContactCandidates::Manual, true);
      filter->clear();
      drafts->filterRows();
      candidates->setCurrentCell(i, 0, QItemSelectionModel::ClearAndSelect);
      finishPick();
      notice("已添加 " + *primary + " → " + name + "，可重新计算间隙。确定后写入工程。");
    });
    connect(merge, &QPushButton::clicked, box, [=] {
      if (session != w->model_session_.session_id() || revision != w->model_session_.revision()) {
        notice("模型已改变，请重新打开查找接触对");
        return;
      }
      const auto error = drafts->mergeRows(boundaries());
      highlight();
      notice(error.isEmpty() ? "已分别合并主面和从面，沿用最上方一行的参数。确定后生效。" : error);
    });
    connect(cells, &QPushButton::clicked, box, [=] {
      if (session == w->model_session_.session_id())
        drafts->editCells(refresh);
    });
    connect(candidates, &QTableWidget::currentCellChanged, box, highlight);
    connect(candidates, &QTableWidget::itemChanged, box, refresh);
    connect(candidates, &QTableWidget::itemSelectionChanged, box, refresh);
    connect(swap, &QPushButton::clicked, box, [=] {
      int i = candidates->currentRow();
      if (i < 0)
        return;
      auto a = candidates->item(i, 1), b = candidates->item(i, 2);
      auto name = a->text();
      a->setText(b->text());
      b->setText(name);
      highlight();
      notice("主从面已交换，确定后生效。");
    });
    auto recalculate = [=](int i) {
      const auto current = [this, revision] {
        return session == w->model_session_.session_id() &&
               revision == w->model_session_.revision();
      };
      if (!current() || i < 0 || candidates->isRowHidden(i) || timer->isActive())
        return;
      const auto primary = candidates->item(i, ContactCandidates::Main)->text();
      const auto secondary = candidates->item(i, ContactCandidates::Secondary)->text();
      colorRegions(primary, secondary, false, false, true);
      auto surface = [&](const QString &name) {
        auto missing = contact::faces(name);
        auto combined = vtkSmartPointer<vtkUnstructuredGrid>::New();
        combined->Allocate();
        for (auto actor : overlays) {
          if (!missing.remove(targets.value(actor)))
            continue;
          auto grid = vtkUnstructuredGrid::SafeDownCast(actor->GetMapper()->GetInput());
          if (!grid)
            return vtkSmartPointer<vtkUnstructuredGrid>{};
          // All overlay cells reference the same viewport mesh point IDs.
          combined->SetPoints(grid->GetPoints());
          for (vtkIdType j = 0; j < grid->GetNumberOfCells(); ++j)
            combined->InsertNextCell(grid->GetCellType(j), grid->GetCell(j)->GetPointIds());
        }
        return missing.isEmpty() ? combined : vtkSmartPointer<vtkUnstructuredGrid>{};
      };
      const auto &mesh = w->mesh_snapshot_;
      QVariantMap source;
      for (auto item : rows("Mesh")) {
        const auto params = data(item);
        if (!mesh.mesh_sha256.isEmpty() && params.value("sha256") == mesh.mesh_sha256 &&
            QFileInfo(params.value("path").toString()) == QFileInfo(mesh.mesh_path)) {
          source = params;
          break;
        }
      }
      detection::recalculate(candidates, i, surface(primary), surface(secondary),
                             source, current, [this](QString msg) { notice(msg); });
    };
    connect(measure, &QPushButton::clicked, box, [=] { recalculate(candidates->currentRow()); });
    connect(candidates, &QWidget::customContextMenuRequested, box, [=](QPoint pos) {
      int i = candidates->rowAt(pos.y());
      int col = candidates->columnAt(pos.x());
      if (i >= 0 && col >= 0 && !candidates->item(i, col)->isSelected())
        candidates->setCurrentCell(i, col, QItemSelectionModel::ClearAndSelect);
      auto menu = new QMenu(candidates);
      menu->setObjectName("caePairMenu");
      menu->setAttribute(Qt::WA_DeleteOnClose);
      menu->addAction(add->icon(), "添加", add, &QPushButton::click)->setEnabled(add->isEnabled());
      menu->addAction(remove->icon(), "删除", remove, &QPushButton::click)
          ->setEnabled(i >= 0 && remove->isEnabled());
      menu->addAction(cells->icon(), "编辑单元格…", cells, &QPushButton::click)->setEnabled(
          i >= 0 && col >= 0 && cells->isEnabled());
      menu->addAction(merge->icon(), "合并", merge, &QPushButton::click)
          ->setEnabled(i >= 0 && col >= 0 && merge->isEnabled());
      menu->addAction(measure->icon(), "重新计算间隙…", box, [=] { recalculate(i); })
          ->setEnabled(i >= 0 && col >= 0 && !timer->isActive());
      menu->addAction("全选", candidates, &QTableWidget::selectAll);
      menu->addAction(swap->icon(), "交换主从面", box, [=] {
        candidates->setCurrentCell(i, col);
        swap->click();
      })->setEnabled(i >= 0 && col >= 0 && !timer->isActive());
      menu->addAction("编辑可见列…", drafts, &ContactCandidates::columns);
      menu->popup(candidates->viewport()->mapToGlobal(pos));
    });
    connect(filter, &QLineEdit::returnPressed, box, [=] {
      highlight();
      notice("名称筛选只改变显示。隐藏行中勾选的新对象和已修改的记录仍会提交。");
    });
    for (auto b : box->findChildren<QPushButton *>())
      b->setAutoDefault(false);
    auto scan = std::make_shared<detection::Search>(0.);
    auto reset = [=] {
      timer->stop();
      search->setText("查找接触对");
      {
        QSignalBlocker guard(candidates);
        for (int i = candidates->rowCount() - 1; i >= 0; --i)
          if (drafts->objectId(i).isEmpty() &&
              !candidates->item(i, 0)->data(ContactCandidates::Manual).toBool())
            candidates->removeRow(i);
      }
      drafts->filterRows();
      highlight();
      notice("按间隙和法向查找网格面。延伸可加入邻面，高级选项中的合并仅组合检出的接触对。");
    };
    connect(domain, &QComboBox::currentIndexChanged, box, reset);
    connect(limit, &QLineEdit::textChanged, box, reset);
    for (auto toggle : {extend.first, combine.first, overclosed, offset})
      connect(toggle, &QCheckBox::toggled, box, reset);
    for (auto field : {extend.second, combine.second})
      connect(field, &QLineEdit::textChanged, box, reset);
    connect(existing, &QCheckBox::toggled, box, [=](bool on) {
      if (on && !existing->property("loaded").toBool()) {
        const auto surfaces = boundaries();
        for (auto kind : {"Interactions", "Constraints"})
          for (auto item : rows(kind)) {
            const auto p = data(item);
            if (p.value("type") != "Contact" && p.value("type") != "Tie")
              continue;
            drafts->add(item->text(0), p.value("primary").toString(),
                        p.value("secondary").toString(), -1., p.value("type") == "Tie",
                        id(item), p, contact::validSide(p.value("primary").toString(), surfaces) &&
                            contact::validSide(p.value("secondary").toString(), surfaces));
          }
        existing->setProperty("loaded", true);
      }
      drafts->filterRows();
      highlight();
      notice(on ? "蓝色名称为已有对象。同列按 Shift 或 Ctrl 多选后可右键编辑。类型转换保留标识并重置专用参数。"
                : "已有记录暂时隐藏，其修改不会提交。再次勾选可恢复草稿。");
    });
    connect(property, &QComboBox::activated, box, [=](int index) {
      for (int i = 0; i < candidates->rowCount(); ++i)
        if (drafts->objectId(i).isEmpty())
          drafts->combo(i, ContactCandidates::Property)->setCurrentIndex(index);
    });
    connect(search, &QPushButton::clicked, box, [=] {
      const bool running = timer->isActive();
      reset();
      if (running) {
        notice("已停止搜索，工程未修改");
        return;
      }
      bool ok;
      double distance = limit->text().toDouble(&ok);
      if (!ok || !std::isfinite(distance) || distance < 0) {
        notice("分离容差必须为有限非负数");
        return;
      }
      if (revision != w->model_session_.revision() ||
          session != w->model_session_.session_id()) {
        notice("工程已改变，请重新打开查找接触对");
        return;
      }
      detection::SearchOptions config;
      auto readAngle = [&](const auto &control, double &value, int page) {
        if (!control.first->isChecked()) {
          value = -1.;
          return true;
        }
        bool valid;
        value = control.second->text().toDouble(&valid);
        if (valid && std::isfinite(value) && value >= 0 && value <= 180)
          return true;
        tabs->setCurrentIndex(page);
        control.second->setFocus();
        control.second->selectAll();
        notice("请输入 0 到 180 之间的角度");
        return false;
      };
      if (!readAngle(extend, config.extension, 0) ||
          !readAngle(combine, config.merge, 1))
        return;
      config.includeOverclosed = overclosed->isChecked();
      config.includeOffset = offset->isChecked();
      colorRegions({}, {}, false, false, true);
      *scan = detection::Search(distance, config);
      for (auto actor : overlays)
        scan->add(targets.value(actor), actor->GetMapper()->GetInput());
      if (overlays.isEmpty()) {
        notice("请先显示当前工程的三维命名网格表面");
        return;
      }
      scan->start();
      notice("正在查找接触对…");
      search->setText("停止");
      timer->start(1);
      refresh();
    });
    connect(timer, &QTimer::timeout, box, [=] {
      if (timer->parent() != box || !box->isVisible() || !scan->advance())
        return;
      timer->stop();
      search->setText("查找接触对");
      QSet<QPair<QString, QString>> taken;
      int count = 0;
      const auto scope = domain->currentIndex() ? domain->currentText() : QString();
      for (auto kind : {"Interactions", "Constraints"})
        for (auto item : rows(kind)) {
          auto p = data(item);
          if (p["type"] != "Contact" && p["type"] != "Tie")
            continue;
          auto a = p["primary"].toString(), b = p["secondary"].toString();
          for (const auto &main : contact::members(a))
            for (const auto &secondary : contact::members(b)) {
              taken.insert({main, secondary});
              taken.insert({secondary, main});
            }
        }
      for (int i = 0; i < candidates->rowCount(); ++i)
        if (candidates->item(i, 0)->data(ContactCandidates::Manual).toBool())
          for (const auto &a : contact::members(candidates->item(i, 1)->text()))
            for (const auto &b : contact::members(candidates->item(i, 2)->text())) {
              taken.insert({a, b});
              taken.insert({b, a});
            }
      auto nextName = nameGenerator();
      int crossed = 0;
      for (const auto &pair : scan->results(scope, taken)) {
        drafts->add(nextName(), pair.main, pair.secondary, pair.gap, ties);
        if (pair.overclosed) {
          ++crossed;
          auto gap = candidates->item(candidates->rowCount() - 1, ContactCandidates::Gap);
          gap->setForeground(QColor("#bd2026"));
          gap->setToolTip("过闭合 · 检出相交网格面，请检查初始位置");
        }
        ++count;
      }
      drafts->filterRows();
      highlight();
      notice(QString("新候选 %1 对，过闭合 %2 对，跳过 %3 个不支持的面。请核对红色主面和品红色从面。")
                 .arg(count).arg(crossed).arg(scan->skipped));
    });
    reset();
    show(true);
  }

  void interaction(QString k, QString old) {
    bool constraint = k == "Constraints";
    auto base =
        old.isEmpty() ? w->default_params_for_kind(k) : data(row(k, old));
    auto keys = ids(rows("Steps"));
    stepName();
    auto p = constraint ? base : step_view::at(base, keys, current);
    if (!old.isEmpty() &&
        ((constraint && p["type"] != "Tie" && p["type"] != "Embedded") ||
         (!constraint && !p.empty() && p["type"] != "Contact" &&
          p["type"] != "GeneralContact"))) {
      manager(k, old);
      notice("不支持编辑此类型，已保留原始定义");
      return;
    }
    if (!old.isEmpty() && p.isEmpty()) {
      manager(k, old);
      notice("请先选择活动的状态格");
      return;
    }
    auto l = window((old.isEmpty() ? "创建" : "编辑") + label(k), 476);
    auto f = new QFormLayout;
    l->addLayout(f);
    auto name =
        edit(f, "名称", "caeName",
             old.isEmpty()
                 ? w->unique_child_name(w->find_root_item(k),
                                        constraint ? "Constraint-1" : "Int-1")
                 : old);
    auto step = choice(f, "分析步", "caeStep",
                       QStringList{"Initial"} + names("Steps"), stepName());
    f->setRowVisible(step, !constraint);
    auto kind = choice(f, "类型", "caeKind",
                       constraint ? QStringList{"绑定", "内嵌区域", "耦合",
                                                "刚体", "方程", "连接器"}
                                  : QStringList{"表面与表面接触", "通用接触"});
    kind->setCurrentIndex((constraint && p["type"] == "Embedded") ||
                                  p["type"] == "GeneralContact"
                              ? 1
                              : 0);
    auto general = [=] { return !constraint && kind->currentIndex() == 1; };
    auto domain = choice(f, "包含的表面", "caeContactDomain",
                         {"所有外表面", "指定表面对"});
    domain->setCurrentIndex(p["domain"] == "pair");
    auto exclude = new QCheckBox("排除一对表面");
    exclude->setObjectName("caeExclude");
    exclude->setChecked(p.value("exclude").toBool());
    f->addRow(exclude);
    auto embedded = [=] { return constraint && kind->currentIndex() == 1; };
    auto a = choice(f, "主面", "caePrimary", {});
    auto b = choice(f, "从面", "caeSecondary", {});
    f->labelForField(a)->setStyleSheet("color:#c71835;font-weight:600");
    f->labelForField(b)->setStyleSheet("color:#a417b2;font-weight:600");
    auto tools = line(l);
    auto first = button(tools, "重选主区域", "caePickMain", [=] {
      colorRegions(a->currentText(), {}, embedded(), embedded(), true);
      picking = a;
      notice("选择主区域，中键完成");
    });
    auto second = button(tools, "重选从区域", "caePickSecond", [=] {
      colorRegions({}, b->currentText(), embedded(), embedded(), true);
      picking = b;
      notice("选择从区域，中键完成");
    });
    auto swap = button(tools, "交换", "caeSwap", [=] {
      auto main = a->currentText();
      a->setCurrentText(b->currentText());
      b->setCurrentText(main);
    });
    auto tabs = new QTabWidget;
    tabs->setObjectName("caeContactTabs");
    l->addWidget(tabs);
    auto page = new QWidget;
    tabs->addTab(page, constraint ? "约束选项" : "接触属性");
    auto options = new QFormLayout(page);
    auto local = p;
    if (local.contains("contact_property_id"))
      contact::resolve(local, contact::index(w->collect_model_entries()));
    auto behavior =
        std::make_shared<TangentialBehavior>(propertyBehavior(local));
    if (old.isEmpty())
      behavior->coulomb = false;
    auto propertyRow = new QWidget;
    auto propertyLine = new QHBoxLayout(propertyRow);
    propertyLine->setContentsMargins(0, 0, 0, 0);
    auto selector = new QComboBox;
    selector->setObjectName("caeInteractionProperty");
    selector->addItem("本接触对", QString());
    for (auto r : rows("InteractionProperties"))
      selector->addItem(r->text(0), id(r));
    auto ref = p.value("contact_property_id").toString();
    if (!ref.isEmpty() && selector->findData(ref) < 0)
      selector->addItem("引用失效 · 请重新选择", ref);
    selector->setCurrentIndex(selector->findData(ref));
    propertyLine->addWidget(selector, 1);
    auto createProperty = new QToolButton;
    createProperty->setIcon(icons::get("tree_add"));
    createProperty->setToolTip("创建相互作用属性");
    createProperty->setObjectName("caeCreateProperty");
    propertyLine->addWidget(createProperty);
    options->addRow("接触相互作用属性", propertyRow);
    connect(createProperty, &QToolButton::clicked, box,
            [=] { propertyDialog({}, "create", selector); });
    auto property = new QPushButton(behavior->label() + "…");
    property->setObjectName("caeContactProperty");
    property->setToolTip("编辑接触属性 · 力学 → 切向行为");
    options->addRow("切向行为", property);
    auto mode =
        choice(options, "约束实施方法", "caeFormulation", {"运动学", "罚函数"});
    mode->addItem("拉格朗日乘子");
    // The LM method and its pressure table are selected together in Tangential
    // Behavior.
    qobject_cast<QStandardItemModel *>(mode->model())
        ->item(2)
        ->setEnabled(false);
    mode->setCurrentIndex(behavior->mortar ? 2
                                           : local["formulation"] == "penalty");
    auto localMode = std::make_shared<int>(mode->currentIndex());
    connect(mode, &QComboBox::currentIndexChanged, box, [=](int i) {
      if (mode->isEnabled())
        *localMode = i;
    });
    auto displayProperty = [=] {
      bool linked = !constraint && !general() && selector->currentIndex() > 0;
      mode->setEnabled(!linked && !behavior->mortar);
      property->setEnabled(!linked);
      property->setToolTip(linked ? "请在相互作用属性管理器中修改共享属性"
                                  : "编辑接触属性 · 力学 → 切向行为");
      if (!linked) {
        property->setText(behavior->label() + "…");
        mode->setCurrentIndex(*localMode);
        return;
      }
      Data resolved{{"contact_property_id", selector->currentData()}};
      if (contact::resolve(resolved,
                           contact::index(w->collect_model_entries()))) {
        property->setText(propertyBehavior(resolved).label());
        mode->setCurrentIndex(resolved.value("formulation") == "mortar"
                                  ? 2
                                  : resolved.value("formulation") == "penalty");
      } else
        property->setText("属性失效，请重新指定");
    };
    connect(selector, &QComboBox::currentIndexChanged, box, displayProperty);
    connect(kind, &QComboBox::currentIndexChanged, box, displayProperty);
    displayProperty();
    connect(property, &QPushButton::clicked, box, [=] {
      auto editor = new ContactPropertyEditor(
          box, name->text(), *behavior, general(), mode->currentIndex() == 1);
      connect(editor, &QDialog::accepted, box, [=] {
        *behavior = editor->behavior();
        property->setText(behavior->label() + "…");
        if (!general()) {
          *localMode = behavior->mortar ? 2 : editor->penaltySelected() ? 1 : 0;
          displayProperty();
        }
      });
      editor->show();
    });
    auto penalty = edit(options, "罚刚度", "caePenalty",
                        p.value("penalty", "1e12").toString());
    auto normalize = new QCheckBox("按节点分摊面积归一化罚刚度");
    normalize->setObjectName("caeNormalizePenalty");
    normalize->setChecked(p.value("normalize_penalty", "true").toBool());
    normalize->setToolTip("节点到面接触。勾选后节点刚度为罚刚度乘以节点分摊面积"
                          "，取消后各节点直接使用输入值。");
    options->addRow(normalize);
    auto slide =
        choice(options, "滑移", "caeSliding", {"有限滑移", "小滑移 · 仅定义"});
    slide->setCurrentIndex(p["sliding"] == "small");
    auto definition = new QCheckBox("仅保存小滑移定义，暂停求解提交");
    definition->setObjectName("caeDefinition");
    definition->setChecked(slide->currentIndex());
    options->addRow(definition);
    const QStringList methods{"default", "node", "surface"};
    auto method = choice(options, "离散化方法", "caeTieMethod",
                         {"分析默认值", "节点到面", "面到面"});
    method->setCurrentIndex(methods.indexOf(p.value("tie_method", "default").toString()));
    auto tolMode = choice(options, "位置容差", "caeToleranceMode",
                          {"使用计算默认值", "指定距离"});
    tolMode->setCurrentIndex(p.contains("tolerance"));
    auto tolerance =
        edit(options, constraint ? "容差距离" : "切向容差", "caeTolerance",
             p.value(constraint ? "tolerance" : "tangential_tolerance", "0.001")
                 .toString());
    auto roundoff = edit(options, "权重舍入容差", "caeRoundoff",
                         p.value("roundoff", "1e-6").toString());
    auto fraction = edit(options, "外部容差比例", "caeFraction",
                         p.value("fraction", "0.05").toString());
    auto adjust = new QCheckBox("调整从面初始位置");
    adjust->setObjectName("caeAdjust");
    adjust->setChecked(p.value("adjust", true).toBool());
    options->addRow(adjust);
    auto search = new QWidget;
    auto searchForm = new QFormLayout(search);
    tabs->addTab(search, "区域检查");
    auto gap = edit(searchForm, "搜索距离", "caeSearchDistance", "0.001");
    auto detect = new QPushButton("查找邻近从面");
    detect->setObjectName("caeDetect");
    searchForm->addRow(detect);
    auto report = new QLabel;
    report->setWordWrap(true);
    report->setObjectName("caeGap");
    searchForm->addRow(report);
    auto tieSets = new QWidget;
    auto tieRow = new QHBoxLayout(tieSets);
    tieRow->setContentsMargins(0, 0, 0, 0);
    auto boundNodes = new QPushButton("绑定节点");
    auto freeNodes = new QPushButton("未绑定节点");
    boundNodes->setObjectName("caeTiedNodes");
    freeNodes->setObjectName("caeUntiedNodes");
    tieRow->addWidget(boundNodes);
    tieRow->addWidget(freeNodes);
    auto sharedNodes = new QPushButton;
    sharedNodes->setObjectName("caeSharedNodes");
    tieRow->addWidget(sharedNodes);
    searchForm->addRow(tieSets);
    auto sharedMids = new QPushButton;
    sharedMids->setObjectName("caeSharedMids");
    searchForm->addRow(sharedMids);
    // The wrapped tie summary and node labels grow after the dialog is
    // shown. Keep the nested form from clipping either row of buttons.
    tieRow->setSizeConstraint(QLayout::SetMinimumSize);
    for (auto *control : {detect, boundNodes, freeNodes, sharedNodes, sharedMids})
      control->setMinimumHeight(control->sizeHint().height());
    sharedMids->hide();
    tieSets->hide();
    auto pairNeeded = [=] {
      return !general() || domain->currentIndex() || exclude->isChecked();
    };
    auto fields = [=] {
      options->setRowVisible(propertyRow, !constraint && !general());
      options->setRowVisible(property, !constraint);
      options->setRowVisible(mode, !constraint && !general());
      options->setRowVisible(penalty, !constraint && !general() &&
                                          mode->currentIndex() == 1);
      options->setRowVisible(normalize, !constraint && !general() &&
                                            mode->currentIndex() == 1);
      options->setRowVisible(slide, !constraint && !general());
      options->setRowVisible(definition, !constraint && !general() &&
                                             slide->currentIndex());
      options->setRowVisible(fraction, embedded());
      options->setRowVisible(roundoff, embedded());
      searchForm->setRowVisible(gap, !embedded());
      qobject_cast<QLabel *>(options->labelForField(tolerance))
          ->setText(embedded()   ? "绝对外部容差"
                    : constraint ? "容差距离"
                                 : "切向容差");
      options->setRowVisible(tolMode, constraint);
      options->setRowVisible(
          tolerance, !general() && (constraint ? tolMode->currentIndex() != 0
                                               : mode->currentIndex() != 2));
      options->setRowVisible(method, constraint && !embedded());
      options->setRowVisible(adjust, constraint && !embedded());
      detect->setText(embedded() ? "检查内嵌节点与宿主" : "查找邻近从面");
    };
    for (auto c : {mode, tolMode, slide})
      connect(c, &QComboBox::currentIndexChanged, box, fields);
    struct TieCache {
      QVariantMap params;
      QStringList names;
      MooseInputGenerator::Input::MixedOrder layout;
    };
    auto cache = std::make_shared<TieCache>();
    auto displayTieSet = [=](QPushButton *source) {
      clearExteriorNodes();
      auto mesh = v->mesh_grid_;
      auto tags = mesh ? mesh->GetPointData()->GetArray("node_tag") : nullptr;
      const bool mids = source == sharedMids;
      const bool common = source == sharedNodes || mids;
      const bool bound = source == boundNodes;
      const auto &ids = mids ? cache->layout.tie_shared_mids :
                        common ? cache->layout.tie_shared :
                        bound ? cache->layout.tie_bound : cache->layout.tie_free;
      if (!tags || ids.isEmpty()) {
        report->setText("请加载匹配的网格");
        return;
      }
      vtkNew<vtkUnstructuredGrid> points;
      points->SetPoints(mesh->GetPoints());
      points->Allocate();
      auto nodeLabels = [](const auto &nodes) {
        constexpr int visibleTags = 16;
        auto sorted = nodes.values();
        std::sort(sorted.begin(), sorted.end());
        QStringList labels;
        for (auto tag : sorted.mid(0, visibleTags))
          labels << QString::number(tag);
        if (nodes.size() > visibleTags)
          labels << "…";
        return labels.join("、");
      };
      auto labels = nodeLabels(ids);
      if (bound && !cache->layout.tie_seams.isEmpty())
        labels += "（其中共边投影 " + nodeLabels(cache->layout.tie_seams) + "）";
      for (vtkIdType i=0; i<mesh->GetNumberOfPoints(); ++i)
        if (ids.contains(quint64(tags->GetTuple1(i))))
          points->InsertNextCell(VTK_VERTEX,1,&i);
      if (points->GetNumberOfCells()!=ids.size()) {
        report->setText("从面节点与视口网格不一致，请重新加载");
        return;
      }
      vtkNew<vtkDataSetMapper> mapper;
      mapper->SetInputData(points);
      exteriorNodes = vtkSmartPointer<vtkActor>::New();
      exteriorNodes->SetMapper(mapper);
      exteriorNodes->PickableOff();
      exteriorNodes->GetProperty()->SetPointSize(14);
      if (mids)
        exteriorNodes->GetProperty()->SetColor(1.,.45,.1);
      else if (common)
        exteriorNodes->GetProperty()->SetColor(.2,.8,1.);
      else
        exteriorNodes->GetProperty()->SetColor(bound ? .15 : 1.,bound ? .95 : .75,bound ? .4 : 0.);
      // Two translucent trace meshes can obscure interior points, especially
      // where their triangulations differ on a warped interface.
      for (const auto &actor : overlays) {
        auto *property = actor->GetProperty();
        if (property->GetRepresentation() == VTK_SURFACE &&
            property->GetEdgeVisibility()) {
          tiePreviewSurfaces << actor;
          property->SetRepresentationToWireframe();
        }
      }
      v->renderer_->AddActor(exteriorNodes);
      v->render_window_->Render();
      report->setText(QString("%1 %2 个 · %3").arg(mids ? "共享边中点（橙色）" : common ? "共享节点（蓝色）" : bound ? "绑定节点（绿色）" : "未绑定节点（黄色）")
                        .arg(ids.size()).arg(labels));
    };
    for (auto source : {boundNodes, freeNodes, sharedNodes, sharedMids})
      connect(source, &QPushButton::clicked, box, [=]{ displayTieSet(source); });
    auto tieHint = [=] {
      tieSets->hide();
      sharedMids->hide();
      if (constraint && !embedded()) {
        clearExteriorNodes();
        report->clear();
      }
      if (!constraint || embedded() || !tabs->isVisible() || a->currentText()==b->currentText())
        return;
      const bool nodal = method->currentIndex() == 1;
      if (!w->mesh_snapshot_.has_second_order_elements ||
          w->application_profile_.value("id")!="hc_moose-opt") {
        notice("当前绑定仅保存定义。求解需 HC 小应变混阶实体，非平面绑定请选择节点到面并检查覆盖范围。");
        return;
      }
      const QStringList names{a->currentText(), b->currentText()};
      QVariantMap options{{"adjust", adjust->isChecked()},
                          {"tie_method", methods.value(method->currentIndex())}};
      if (tolMode->currentIndex())
        options["tolerance"] = tolerance->text();
      const auto key = nodal ? options : QVariantMap{};
      if (cache->names != names || cache->params != key) {
        cache->params = key;
        cache->layout = mixedOrderMesh(w->mesh_snapshot_, names, nodal, options);
        cache->names = names;
      }
      const auto &pair = cache->layout;
      if (!pair.error.isEmpty())
        notice(pair.error);
      else if (pair.tie.isEmpty())
        notice("当前求解映射需要一阶主面和二阶从面。");
      else {
        const TiePosition position(pair, options);
        if (position.error.isEmpty() && (!pair.tie_bound.isEmpty() || !pair.tie_shared.isEmpty())) {
          boundNodes->setEnabled(!pair.tie_bound.isEmpty());
          boundNodes->setText(QString("绑定节点 (%1)").arg(pair.tie_nodes));
          freeNodes->setText(QString("未绑定节点 (%1)").arg(pair.tie_free.size()));
          freeNodes->setEnabled(!pair.tie_free.isEmpty());
          sharedNodes->setVisible(!pair.tie_shared.isEmpty());
          sharedNodes->setText(QString("共享节点 (%1)").arg(pair.tie_shared.size()));
          sharedMids->setVisible(!pair.tie_shared_mids.isEmpty());
          sharedMids->setText(QString("查看共享节点中的边中点 (%1)").arg(pair.tie_shared_mids.size()));
          tieSets->show();
        }
        notice(position.error.isEmpty() ? position.summary : position.error);
        if (tieSets->isVisibleTo(search)) {
          searchForm->activate();
          box->adjustSize();
        }
      }
    };
    connect(tabs, &QTabWidget::currentChanged, box, [=](int index) {
      if (constraint && !embedded() && index == 0) {
        clearExteriorNodes();
        report->clear();
      }
    });
    connect(method, &QComboBox::currentIndexChanged, box, tieHint);
    connect(tolMode, &QComboBox::currentIndexChanged, box, tieHint);
    connect(tolerance, &QLineEdit::textChanged, box, tieHint);
    connect(adjust, &QCheckBox::toggled, box, tieHint);
    auto paint = [=] {
      if (embedded() && !report->text().isEmpty())
        notice("区域已更新，请重新检查内嵌节点与宿主。");
      report->clear();
      auto main = a->isHidden() ? QString() : a->currentText();
      auto other = b->isHidden() ? QString() : b->currentText();
      colorRegions(main, other, embedded(), embedded(), true);
      tieHint();
    };
    for (auto c : {a, b})
      connect(c, &QComboBox::currentIndexChanged, box, paint);
    auto updateDomain = [=] {
      if (!general() || !tabs->isVisible())
        return;
      bool pair = pairNeeded();
      f->setRowVisible(exclude, !domain->currentIndex());
      f->setRowVisible(a, pair);
      f->setRowVisible(b, pair);
      auto prefix = domain->currentIndex() ? QString("包含") : QString("排除");
      qobject_cast<QLabel *>(f->labelForField(a))->setText(prefix + "面 1");
      qobject_cast<QLabel *>(f->labelForField(b))->setText(prefix + "面 2");
      if (pair)
        paint();
      else
        clearActors();
      show();
    };
    connect(domain, &QComboBox::currentIndexChanged, box, updateDomain);
    connect(exclude, &QCheckBox::toggled, box, updateDomain);
    auto hostCheck = [=] {
      clearExteriorNodes();
      bool ok;
      double relative = fraction->text().toDouble(&ok);
      if (!ok || !std::isfinite(relative) || relative < 0) {
        report->setText("外部容差比例须为非负数");
        return false;
      }
      double absolute =
          tolMode->currentIndex() ? tolerance->text().toDouble(&ok) : 0;
      if (!ok || !std::isfinite(absolute) || absolute < 0) {
        report->setText("绝对外部容差须为非负数");
        return false;
      }
      QList<QPair<vtkIdType, double>> distances;
      double size = 0;
      double d = separation(a->currentText(), b->currentText(), true,
                            &distances, &size);
      if (d < 0) {
        report->setText("请加载匹配的网格");
        return false;
      }
      double limit = relative * size;
      if (absolute > 0)
        limit = std::min(limit, absolute);
      bool inside = d <= limit;
      QString node;
      if (!inside) {
        auto mesh = v->mesh_grid_;
        auto tags = mesh->GetPointData()->GetArray("node_tag");
        vtkNew<vtkUnstructuredGrid> points;
        points->SetPoints(mesh->GetPoints());
        points->Allocate();
        QStringList labels;
        for (auto [id, distance] : distances) {
          if (distance <= limit)
            continue;
          points->InsertNextCell(VTK_VERTEX, 1, &id);
          if (labels.size() < 3) {
            double xyz[3];
            mesh->GetPoint(id, xyz);
            labels << QString("节点 %1 (%2, %3, %4)")
                          .arg(tags ? QString::number(tags->GetTuple1(id), 'g',
                                                      15)
                                    : QString("—"))
                          .arg(xyz[0])
                          .arg(xyz[1])
                          .arg(xyz[2]);
          }
        }
        node = QString("共 %1 个，").arg(points->GetNumberOfCells()) +
               labels.join("、");
        vtkNew<vtkDataSetMapper> mapper;
        mapper->SetInputData(points);
        exteriorNodes = vtkSmartPointer<vtkActor>::New();
        exteriorNodes->SetMapper(mapper);
        exteriorNodes->PickableOff();
        exteriorNodes->GetProperty()->SetPointSize(14);
        exteriorNodes->GetProperty()->SetColor(1, .75, 0);
        v->renderer_->AddActor(exteriorNodes);
        v->render_window_->Render();
      } else
        node = "无超差节点";
      report->setText(
          QString("%1 · %2\n最大节点距离 %3 · 容差 %4（按宿主平均边长）")
              .arg(inside ? "在宿主容差内" : "存在宿主外节点", node)
              .arg(d)
              .arg(limit));
      return inside;
    };
    auto resetCheck = [=] {
      if (embedded() && !report->text().isEmpty())
        notice("容差已更新，请重新检查内嵌节点与宿主。");
      clearExteriorNodes();
      report->clear();
    };
    for (auto x : {fraction, tolerance, gap})
      connect(x, &QLineEdit::textChanged, box, resetCheck);
    connect(tolMode, &QComboBox::currentIndexChanged, box, resetCheck);
    connect(detect, &QPushButton::clicked, box, [=] {
      if (embedded()) {
        hostCheck();
        notice(report->text());
        show();
        return;
      }
      clearExteriorNodes();
      bool valid;
      double limit = gap->text().toDouble(&valid);
      if (!valid || !std::isfinite(limit) || limit < 0) {
        report->setText("搜索距离须为有限非负数");
        return;
      }
      double best = std::numeric_limits<double>::infinity();
      QString match;
      for (int i = 0; i < b->count(); ++i) {
        QString candidate = b->itemText(i);
        if (candidate == a->currentText())
          continue;
        double d = separation(a->currentText(), candidate, false);
        if (d >= 0 && d <= limit && d < best) {
          best = d;
          match = candidate;
        }
      }
      if (match.isEmpty()) {
        report->setText("距离内没有找到从面，请检查网格或调整搜索距离");
        return;
      }
      b->setCurrentText(match);
      report->setText(QString("候选 %1 · 最近节点到面距离 %2，请复核方向")
                          .arg(match)
                          .arg(best));
    });
    auto actions = line(l);
    auto back = button(actions, "上一步", "caeBack", [] {});
    auto next = button(actions, "继续…", "caeContinue", [] {});
    auto ok = button(actions, "确定", "caeOK", [=] {
      if (pairNeeded() && (a->currentIndex() < 0 || b->currentIndex() < 0 ||
                           contact::faces(a->currentText()).intersects(
                               contact::faces(b->currentText())))) {
        notice("请指定两个不同的区域");
        return;
      }
      auto valid = [](QLineEdit *x, bool positive = false) {
        bool ok;
        auto v = x->text().toDouble(&ok);
        return ok && std::isfinite(v) && (positive ? v > 0 : v >= 0);
      };
      if (general()) {
        if (behavior->mortar) {
          notice("通用接触不支持拉格朗日摩擦，请重新选择切向行为");
          return;
        }
        if (!behavior->valid()) {
          notice("摩擦系数必须是非负数");
          return;
        }
        Data gc{
            {"type", "GeneralContact"},
            {"domain", domain->currentIndex() ? "pair" : "exterior"},
            {"exclude", !domain->currentIndex() && exclude->isChecked()},
            {"primary", pairNeeded() ? QVariant(a->currentText()) : QVariant()},
            {"secondary",
             pairNeeded() ? QVariant(b->currentText()) : QVariant()},
            {"model", behavior->coulomb ? "coulomb" : "frictionless"},
            {"friction_coefficient",
             behavior->coulomb ? QVariant(behavior->coefficient) : QVariant()}};
        storeAt(k, old, name->text().trimmed(), base, gc,
                stepId(step->currentText()));
        return;
      }
      if ((constraint ? tolMode->currentIndex() != 0
                      : mode->currentIndex() != 2) &&
          !valid(tolerance)) {
        notice("容差必须是非负数");
        return;
      }
      Data patch{{"primary", a->currentText()},
                 {"secondary", b->currentText()}};
      QString n = name->text().trimmed();
      if (constraint) {
        if (embedded()) {
          if (!valid(roundoff) || roundoff->text().toDouble() >= 1) {
            notice("权重舍入容差应在 [0, 1) 内");
            return;
          }
          if (!hostCheck()) {
            tabs->setCurrentIndex(1);
            notice(report->text());
            show();
            return;
          }
          patch["roundoff"] = roundoff->text();
          patch["fraction"] = fraction->text();
        }
        if (!p.value("_cae_disabled").toBool() &&
            conflictingConstraint(old, patch))
          return;
        patch["type"] = embedded() ? "Embedded" : "Tie";
        if (tolMode->currentIndex())
          patch["tolerance"] = tolerance->text();
        if (!embedded()) {
          if (method->currentIndex()<0) {
            notice("请选择支持的离散化方法");
            return;
          }
          patch["tie_method"] = methods[method->currentIndex()];
          patch["adjust"] = adjust->isChecked();
        }
        patch["_cae_disabled"] = p.value("_cae_disabled", false);
        if (save(k, old, n, patch))
          manager(k, n);
        return;
      }
      if (slide->currentIndex() && !definition->isChecked()) {
        notice("小滑移接触暂无求解映射，请确认仅保存定义或改为有限滑移");
        return;
      }
      if (!behavior->valid()) {
        notice("摩擦系数必须是非负数");
        return;
      }
      if (mode->currentIndex() == 1 && !valid(penalty, true)) {
        notice("罚刚度必须为正数");
        return;
      }
      if (!p.value("_cae_disabled").toBool()) {
        const auto sid = stepId(step->currentText());
        for (auto other : rows(k)) {
          if (other->text(0) == old)
            continue;
          const auto active = step_view::at(data(other), keys, sid);
          if (active.value("type") != "Contact" ||
              active.value("_cae_disabled").toBool())
            continue;
          const auto main = active.value("primary").toString();
          const auto secondary = active.value("secondary").toString();
          if (main == a->currentText() && secondary == b->currentText()) {
            notice("主从面与 " + other->text(0) + " 重复，请重新选择");
            return;
          }
          if (behavior->mortar &&
              (contact::faces(secondary).intersects(contact::faces(b->currentText())) ||
               contact::faces(main).intersects(contact::faces(b->currentText())) ||
               contact::faces(secondary).intersects(contact::faces(a->currentText())))) {
            notice("与 " + other->text(0) + " 冲突。拉格朗日接触可共用主面，从面须独立且不能兼作主面。");
            return;
          }
        }
      }
      const auto link = selector->currentData().toString();
      Data resolved{{"contact_property_id", link}};
      if (!link.isEmpty() &&
          !contact::resolve(resolved,
                            contact::index(w->collect_model_entries()))) {
        notice("接触属性不存在或参数无效，请重新指定");
        return;
      }
      patch["type"] = "Contact";
      patch["sliding"] = slide->currentIndex() ? QVariant("small") : QVariant();
      patch["formulation"] = behavior->mortar       ? "mortar"
                             : mode->currentIndex() ? "penalty"
                                                    : "kinematic";
      patch["model"] = behavior->coulomb ? "coulomb" : "frictionless";
      patch["tangential_tolerance"] = tolerance->text();
      for (auto key : {"friction_coefficient", "friction_pressures",
                       "friction_coefficients"})
        patch[key] = QVariant();
      if (link.isEmpty()) {
        Data law;
        behavior->write(law);
        patch.insert(law);
        if (behavior->mortar)
          patch["tangential_tolerance"] = QVariant();
      }
      patch["penalty"] =
          mode->currentIndex() == 1 ? QVariant(penalty->text()) : QVariant();
      patch["normalize_penalty"] =
          mode->currentIndex() == 1
              ? QVariant(normalize->isChecked() ? "true" : "false")
              : QVariant();
      patch["contact_property_id"] =
          link.isEmpty() ? QVariant() : QVariant(link);
      if (!link.isEmpty()) {
        for (auto key : {"model", "formulation", "friction_coefficient"})
          patch[key] = QVariant();
        patch["penalty"] = mode->currentIndex() == 1
                               ? penalty->text()
                               : p.value("penalty", "1e12").toString();
        patch["normalize_penalty"] = normalize->isChecked() ? "true" : "false";
      }
      storeAt(k, old, n, base, patch, stepId(step->currentText()));
    });
    button(actions, "取消", "caeCancel", [=] { manager(k, old); });
    auto stage = std::make_shared<int>(0);
    auto pairHint = [=] {
      const auto sid = stepId(step->currentText());
      QStringList shared;
      for (auto other : rows(k)) {
        if (other->text(0) == old)
          continue;
        const auto active = step_view::at(data(other), keys, sid);
        if (active.value("type") == "Contact" &&
            !active.value("_cae_disabled").toBool() &&
            active.value("primary") == a->currentText() &&
            active.value("secondary") != b->currentText())
          shared << other->text(0);
      }
      const auto pair = "当前主从面 · " + a->currentText() + " → " + b->currentText();
      return shared.empty() ? pair : pair + " · 与 " + shared.join("、") + " 共用主面";
    };
    if (!constraint)
      for (auto surface : {a, b})
        connect(surface, &QComboBox::currentTextChanged, box, [=] {
          if (*stage == 3 && !general())
            notice(pairHint());
        });
    auto display = [=](int i) {
      *stage = i;
      kind->setEnabled(!i);
      step->setEnabled(!i);
      f->setRowVisible(domain, i == 3 && general());
      f->setRowVisible(exclude, i == 3 && general() && !domain->currentIndex());
      tabs->setTabVisible(1, !general());
      back->setVisible(i > 0 && old.isEmpty());
      next->setVisible(i < 3);
      next->setText(i == 0 ? "继续…" : "完成");
      ok->setVisible(i == 3);
      tabs->setVisible(i == 3);
      first->setVisible(i == 3 && !general());
      second->setVisible(i == 3 && !general());
      swap->setVisible(i == 3 && !general() && !embedded());
      f->setRowVisible(a, i == 3 || i == (embedded() ? 2 : 1));
      f->setRowVisible(b, i == 3 || i == (embedded() ? 1 : 2));
      qobject_cast<QLabel *>(f->labelForField(a))
          ->setText(embedded() ? "宿主区域" : "主面");
      qobject_cast<QLabel *>(f->labelForField(b))
          ->setText(embedded() ? "内嵌区域" : "从面");
      if (i == 0) {
        picking = nullptr;
        clearActors();
        notice(constraint ? "选择约束类型。绑定可选面到面或节点到面。"
                          : "选择分析步和相互作用类型。");
      } else {
        if ((i == 1 && a->property("last").toString() != kind->currentText()) ||
            !a->count()) {
          a->setProperty("last", kind->currentText());
          auto main = boundaries(embedded()), other = main;
          if (!embedded() && !old.isEmpty()) {
            for (auto role : {"primary", "secondary"}) {
              const auto combined = p.value(role).toString();
              if (contact::members(combined).size() > 1 && contact::validSide(combined, other))
                main << combined;
            }
            other = main;
          }
          if (embedded())
            for (int dim = 1; dim < w->mesh_snapshot_.mesh_dim; ++dim)
              other.append(w->mesh_snapshot_.group_names(dim));
          for (auto c : {a, b}) {
            QSignalBlocker lock(c);
            c->clear();
            c->addItems(c == a ? main : other);
            auto original = p[c == a ? "primary" : "secondary"].toString();
            int choice = c->findText(original);
            c->setCurrentIndex(!old.isEmpty() ? choice : c == a ? 0 : 1);
          }
        }
        fields();
        paint();
        if (i == 3) {
          picking = nullptr;
          notice(general() ? "通用接触仅保存定义，当前求解映射不支持，提交前请"
                             "抑制或删除。"
                 : !constraint ? pairHint()
                 : embedded()
                     ? "内嵌区域仅保存定义。当前求解器不支持，提交前需抑制或删除。"
                     : "主面为红色，从面为品红色。提交前按应用档案校验。");
        } else {
          picking = (i == 1) != embedded() ? a : b;
          notice((embedded()
                      ? (i == 1 ? "选择内嵌区域" : "选择宿主区域")
                      : (i == 1 ? "选择主面（红色）" : "选择从面（品红色）")) +
                 QString(" · 中键完成或从列表选择后完成"));
        }
      }
      box->findChild<QLabel *>()->setText((i == 3 ? "编辑" : "创建") +
                                          label(k));
      show();
      if (i == 3)
        tieHint();
    };
    auto advance = [=] {
      if (general()) {
        display(3);
        updateDomain();
        return;
      }
      if (kind->currentIndex() > 1) {
        notice("当前求解映射不支持此类型，无法继续");
        return;
      }
      if (*stage == 2 && (a->currentText() == b->currentText() ||
                          a->currentIndex() < 0 || b->currentIndex() < 0)) {
        notice("请指定两个不同的区域");
        return;
      }
      display(*stage + 1);
    };
    connect(next, &QPushButton::clicked, box, advance);
    connect(back, &QPushButton::clicked, box,
            [=] { display(general() ? 0 : *stage - 1); });
    display(old.isEmpty() ? 0 : 3);
    if (!old.isEmpty())
      updateDomain();
  }
  std::function<void()> updateJobManager;
  QString running;
  int logStart = 0;
  bool terminating = false;
  // running identifies only the local MoosePanel process. Waiting jobs hold
  // independent snapshots and do not occupy either a solver or a queue slot.
  struct ScheduledJob {
    QString name, session, identity;
    QDateTime due;
    Data snapshot;
  };
  QList<ScheduledJob> scheduled;
  bool waiting(const QString &name) const {
    return std::any_of(scheduled.cbegin(), scheduled.cend(),
                       [&](const ScheduledJob &job) { return job.name == name; });
  }
  QHash<QString, QPointer<CaeRemoteJob>> remotes;
  QHash<QString, QPointer<QDialog>> monitors;
  bool activeJob(const QString &name) const {
    return !name.isEmpty() && (running == name || waiting(name) || remotes.value(name));
  }
  bool canStart(const QString &name, const Data &p) const {
    return !name.isEmpty() && running.isEmpty() && !activeJob(name) &&
           (remotes.isEmpty() || p.value("queue").toBool() || p.value("timing").toInt() > 0);
  }
  bool canStop(const QString &name) const {
    auto remote = remotes.value(name);
    return remote ? remote->canCancel() : waiting(name) ||
                                          (!name.isEmpty() && running == name && !terminating);
  }
  void closeMonitor(const QString &name) {
    if (auto dialog = monitors.take(name)) {
      dialog->hide();
      dialog->deleteLater();
    }
  }

  QTimer dispatchTimer;
  void dispatchDue() {
    if (scheduled.isEmpty() || QApplication::activeModalWidget() ||
        w->active_ui_context_.mesh_running)
      return;
    // Keep the original submission order for equal times. A busy local
    // solver must not delay a due remote submission.
    const auto now = QDateTime::currentDateTime();
    for (int i = 0; i < scheduled.size(); ++i) {
      const auto &next = scheduled.at(i);
      if (next.due > now)
        break;
      if (!next.snapshot.value("queue").toBool() &&
          (!running.isEmpty() || w->active_ui_context_.job_running))
        continue;
      const auto job = scheduled.takeAt(i);
      if (scheduled.isEmpty())
        dispatchTimer.stop();
      auto item = row("Jobs", job.name);
      if (!item || job.session != w->model_session_.session_id() ||
          id(item) != job.identity || data(item) != job.snapshot) {
        closeMonitor(job.name);
        if (updateJobManager)
          updateJobManager();
        notice("等待中的作业已变化，未提交 · " + job.name);
        return;
      }
      auto state = job.snapshot;
      state["status"] = "Submitted";
      state["start_time"] = now.toString(Qt::ISODateWithMs);
      if (save("Jobs", job.name, job.name, state))
        dispatch(job.name, false, {}, true);
      else
        refreshJob(job.name);
      return;
    }
  }
  bool validServer(QString address, bool cloud) const {
    auto url = QUrl(address, QUrl::StrictMode);
    return url.isValid() && (url.path().isEmpty() || url.path() == "/") &&
           !url.host().isEmpty() && url.userInfo().isEmpty() &&
           !url.hasQuery() && !url.hasFragment() &&
           (url.scheme() == "https" || (!cloud && url.scheme() == "http"));
  }
  bool pendingRemote(const Data &p) const {
    return p.value("queue").toBool() &&
           !p.value("job_id").toString().isEmpty() &&
           QStringList{"Submitted", "Running", "Downloading", "Disconnected"}
               .contains(p.value("status").toString());
  }
  void jobEditor(QString old = {}, QString proposed = {}) {
    auto p = data(row("Jobs", old));
    if (!old.isEmpty() &&
        (activeJob(old) || pendingRemote(p) || p["archived"].toBool())) {
      notice("运行中或已归档的作业不能修改");
      return;
    }
    if (old.isEmpty() && proposed.isEmpty()) {
      auto l = window("创建作业");
      auto f = new QFormLayout;
      l->addLayout(f);
      auto name =
          edit(f, "名称", "caeName",
               w->unique_child_name(w->find_root_item("Jobs"), "Job-1"));
      auto models = w->inactive_models_.keys();
      models.prepend(w->active_model_name_);
      auto model = choice(f, "来源 · 模型", "caeSource", models);
      notice("选择模型后继续设置分析作业。");
      auto a = line(l);
      button(a, "继续…", "caeContinue", [=] {
        auto n = name->text().trimmed();
        auto m = model->currentText();
        if (n.isEmpty() || (m == w->active_model_name_ && row("Jobs", n))) {
          notice("请输入未使用的作业名称");
          return;
        }
        if (m != w->active_model_name_ && !switchModel(m))
          return;
        jobEditor({}, n);
      });
      button(a, "取消", "caeCancel", [this] { manager("Jobs"); });
      show();
      return;
    }
    auto n = old.isEmpty() ? proposed : old;
    auto l = window("编辑作业 · " + n, 510);
    auto settings = w->moose_panel_->moose_settings();
    auto tabs = new QTabWidget;
    tabs->setObjectName("caeJobTabs");
    l->addWidget(tabs);
    auto page = [&](QString title) {
      auto tab = new QWidget;
      tabs->addTab(tab, title);
      return new QFormLayout(tab);
    };
    auto f = page("提交");
    auto types = new QHBoxLayout;
    auto full = new QRadioButton("完整分析");
    auto recovery = new QRadioButton("恢复分析");
    full->setObjectName("caeFullAnalysis");
    recovery->setObjectName("caeRecoverAnalysis");
    types->addWidget(full);
    types->addWidget(recovery);
    types->addStretch();
    f->addRow("作业类型", types);
    const auto steps = rows("Steps");
    const auto keys = ids(steps);
    QString firstStep = "Initial", firstName = "Initial";
    for (auto r : steps)
      if (!data(r).value("_cae_disabled").toBool()) {
        firstStep = id(r);
        firstName = r->text(0);
        break;
      }
    QStringList pairs;
    auto properties = contact::index(w->collect_model_entries());
    for (auto r : rows("Interactions")) {
      auto active = step_view::at(data(r), keys, firstStep);
      if (active.value("type") != "Contact" ||
          active.value("_cae_disabled").toBool())
        continue;
      const auto ref = active.value("contact_property_id").toString();
      if (!contact::resolve(active, properties)) {
        pairs << r->text(0) + " · 接触属性无效";
        continue;
      }
      QString method = "运动学";
      if (active.value("formulation") == "penalty") {
        auto scale = !active.contains("normalize_penalty")        ? "求解器默认"
                     : active.value("normalize_penalty").toBool() ? "按面积"
                                                                  : "逐节点";
        method = QString("罚刚度 %1 · %2")
                     .arg(active.value("penalty").toString(), scale);
      }
      if (active.value("formulation") == "mortar")
        method = "拉格朗日乘子";
      if (contact::hasTable(active))
        method += " · " + propertyBehavior(active).label();
      else if (active.value("model") == "coulomb")
        method += " · μ = " + active.value("friction_coefficient").toString();
      if (!ref.isEmpty())
        method = properties.value(ref).name + " · " + method;
      if (active.value("formulation") == "mortar" && !steps.empty()) {
        QString previous = contact::frictionExpression(active);
        bool previousTable = contact::hasTable(active);
        bool switching = false;
        for (auto step : steps) {
          const auto params = data(step);
          if (params.value("_cae_disabled").toBool())
            continue;
          if (id(step) == firstStep)
            switching = params.value("_cae_join").toBool() && params.value("_cae_switch").toBool();
          if (!switching)
            break;
          auto next = step_view::at(data(r), keys, id(step));
          const auto prop = next.value("contact_property_id").toString();
          if (!contact::resolve(next, properties) || next.value("formulation") != "mortar")
            break;
          const auto law = contact::frictionExpression(next);
          if (!law.isEmpty() && law != previous) {
            method += " → " + step->text(0) + " · ";
            if (!prop.isEmpty())
              method += properties.value(prop).name + " · ";
            method += contact::hasTable(next) ? propertyBehavior(next).label()
                                             : "μ = " + next.value("friction_coefficient").toString();
            method += !params.value("_cae_force_ramp").toBool() ? "（瞬时）"
                      : previousTable ? "（线性变化，需 GmpContact）" : "（线性变化）";
          }
          previousTable = contact::hasTable(next);
          previous = law;
        }
      }
      pairs << QString("%1 · %2 → %3 · %4")
                   .arg(r->text(0), active.value("primary").toString(),
                        active.value("secondary").toString(), method);
    }
    if (!pairs.empty()) {
      auto summary = new QLabel;
      summary->setObjectName("caeContactPairs");
      summary->setTextFormat(Qt::PlainText);
      summary->setWordWrap(true);
      summary->setText(
          pairs.mid(0, 2).join("\n") +
          (pairs.size() > 2
               ? QString("\n共 %1 对，悬停查看全部").arg(pairs.size())
               : QString()));
      summary->setToolTip(pairs.join("\n"));
      f->addRow(firstName + " · 主面 → 从面", summary);
    }
    if (w->mesh_snapshot_.has_second_order_elements) {
      const auto generated = w->generator_input();
      const auto &layout = generated.mixed_order;
      if (!layout.blocks.isEmpty() || !layout.error.isEmpty()) {
        auto info = new QLabel(layout.error.isEmpty()
          ? (layout.tie.isEmpty()
               ? "独立实体按原阶次求解位移与反力。仅求解几何补边中点，压力作用于初始面。"
               : QString("面到面绑定 %1 → %2 · 保留原阶次，三向平移采用拉格朗日乘子，需 MUMPS。")
                     .arg(layout.tie.first(),layout.tie.last()))
          : layout.error);
        if (!layout.tie.isEmpty())
          for (const auto &entry : generated.entries)
            if (entry.kind == "Constraints" && !entry.params.value("_cae_disabled").toBool() &&
                entry.params.value("type") == "Tie") {
              if (entry.params.value("tie_method") == "node")
                info->setText(QString("节点到面绑定 %1 → %2 · 逐点插值，计算前复核节点编号，需 PJFNK 与 MUMPS。")
                                  .arg(layout.tie.first(), layout.tie.last()));
              const TiePosition position(layout,entry.params);
              info->setText(info->text()+"\n"+(position.error.isEmpty() ? position.summary : position.error));
            }
        info->setObjectName("caeMixedOrder");
        info->setWordWrap(true);
        f->addRow("混阶小应变", info);
      }
    }
    const auto original = submittedSettings(p);
    const auto cp = checkpoint(p);
    const bool pending = p.value("recover_pending").toBool();
    recovery->setEnabled(canRecover(p, original, cp));
    recovery->setToolTip(recovery->isEnabled() ? cp.description()
                         : !cp.valid()
                             ? cp.problem
                             : "需要已中断的本地作业、原提交设置与检查点");
    (pending ? recovery : full)->setChecked(true);
    auto resumeInfo = new QLabel;
    resumeInfo->setObjectName("caeRecoveryDetails");
    resumeInfo->setTextFormat(Qt::PlainText);
    resumeInfo->setWordWrap(true);
    resumeInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);
    resumeInfo->setText(
        recovery->isEnabled()
            ? QString("本机立即续算 · %1 个进程 · 第 %2 次恢复\n%3 %4 --recover\n%5")
                  .arg(original.value("mpi_ranks", 1).toInt())
                  .arg(p.value("recoveries").toLongLong() + 1)
                  .arg(original.value("exec").toString(),
                       original.value("extra_args").toString(),
                       cp.description())
            : "恢复条件已变化。请核对原检查点，或改选完整分析。");
    f->addRow("原提交", resumeInfo);
    auto desc = edit(f, "描述", "caeDescription", p["description"].toString());
    auto location = choice(f, "运行模式", "caeTarget",
                           {"后台 · 本机", "队列 · LIMS", "队列 · 云端 LIMS"});
    location->setCurrentIndex(p["cloud"].toBool()   ? 2
                              : p["queue"].toBool() ? 1
                                                    : 0);
    auto server = edit(f, "服务器", "caeServer",
                       p.value("server", SimClient().base_url()).toString());
    auto queues = choice(f, "队列", "caeQueue", {});
    auto probeRow = new QWidget;
    auto probeBar = new QHBoxLayout(probeRow);
    probeBar->setContentsMargins(0, 0, 0, 0);
    auto probe = new QPushButton("检查队列");
    probe->setObjectName("queueCheck");
    auto response = new QLabel;
    response->setObjectName("queueStatus");
    response->setTextFormat(Qt::PlainText);
    response->setWordWrap(true);
    probeBar->addWidget(probe);
    probeBar->addWidget(response, 1);
    f->addRow(probeRow);
    auto network = new QNetworkAccessManager(box);
    auto endpoints =
        QJsonDocument::fromJson(qgetenv("GMP_CAE_QUEUES")).object();
    auto refreshQueues = [=] {
      QSignalBlocker guard(queues);
      queues->clear();
      queues->addItem("自定义地址", QString());
      bool cloud = location->currentIndex() == 2;
      for (auto it = endpoints.constBegin(); it != endpoints.constEnd(); ++it) {
        auto entry = it.value().toObject();
        auto url = it.value().isString() ? it.value().toString()
                                         : entry["url"].toString();
        if (!entry.empty() && entry["cloud"].toBool() != cloud)
          continue;
        if (!it.key().trimmed().isEmpty() && validServer(url, cloud) &&
            queues->findData(url) < 0)
          queues->addItem(it.key(), url);
      }
    };
    refreshQueues();
    auto destinations = std::make_shared<QStringList>(QStringList{
        "", SimClient().base_url(), qEnvironmentVariable("GMP_CAE_CLOUD_URL")});
    (*destinations)[location->currentIndex()] = server->text();
    connect(location, &QComboBox::currentIndexChanged, box,
            [=, last = location->currentIndex()](int n) mutable {
              (*destinations)[last] = server->text();
              last = n;
              refreshQueues();
              server->setText(destinations->at(n));
            });
    auto syncQueue = [=] {
      response->clear();
      response->setToolTip({});
      response->setProperty("generation",
                            response->property("generation").toInt() + 1);
      probe->setEnabled(true);
      queues->setCurrentIndex(qMax(0, queues->findData(server->text())));
    };
    syncQueue();
    connect(location, &QComboBox::currentIndexChanged, box, syncQueue);
    connect(queues, &QComboBox::currentIndexChanged, box, [=](int i) {
      if (i > 0)
        server->setText(queues->currentData().toString());
    });
    connect(server, &QLineEdit::textChanged, box, syncQueue);
    connect(probe, &QPushButton::clicked, box, [=] {
      QString address = server->text().trimmed();
      if (!validServer(address, location->currentIndex() == 2)) {
        response->setText("请检查地址，云端要求 HTTPS");
        return;
      }
      QUrl url(address);
      url.setPath("/api/sim/health");
      QNetworkRequest req(url);
      req.setTransferTimeout(6500);
      req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::ManualRedirectPolicy);
      auto reply = network->get(req);
      auto generation = response->property("generation");
      response->setText("正在查询服务与求解器…");
      probe->setEnabled(false);
      connect(reply, &QNetworkReply::finished, box, [=] {
        reply->deleteLater();
        if (generation != response->property("generation"))
          return;
        probe->setEnabled(true);
        auto body = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError ||
            reply->attribute(QNetworkRequest::HttpStatusCodeAttribute)
                    .toInt() != 200 ||
            body["status"] != "ok") {
          response->setText("检查失败，请核对服务地址或网络");
          response->setToolTip(reply->errorString());
          return;
        }
        auto keys = body["solvers"].toObject().keys();
        auto solver = w->moose_panel_->snapshot_profile().solver_program;
        const auto serviceDefault = body["default_solver_id"].toString();
        if (keys.contains(serviceDefault))
          keys.prepend("默认求解器 · " + serviceDefault);
        response->setToolTip(keys.join("\n"));
        response->setText(
            QString("在线 · %1 个求解器 · %2%3")
                .arg(body["solvers"].toObject().size())
                .arg(solver, keys.contains(solver) ? " 可用" : " 未确认"));
      });
    });
    auto timing =
        choice(f, "提交时间", "caeWhen", {"立即", "等待", "指定时间"});
    auto delay = new QHBoxLayout;
    const int seconds = p.value("wait_seconds", 60).toInt();
    auto interval = [delay](QString key, int limit, int value, QString unit) {
      auto spin = new QSpinBox;
      spin->setObjectName(key);
      spin->setRange(0, limit);
      spin->setSuffix(unit);
      spin->setValue(value);
      delay->addWidget(spin);
      return spin;
    };
    auto hours = interval("caeDelayHours", 168, seconds / 3600, " 小时");
    auto minutes = interval("caeDelayMinutes", 59, seconds / 60 % 60, " 分钟");
    auto extra = interval("caeDelaySeconds", 59, seconds % 60, " 秒");
    f->addRow("等待时长", delay);
    auto at = new QDateTimeEdit(QDateTime::currentDateTime().addSecs(300));
    at->setDisplayFormat("yyyy-MM-dd HH:mm:ss");
    at->setCalendarPopup(true);
    at->setObjectName("caeAt");
    auto saved = QDateTime::fromString(p["submit_at"].toString(), Qt::ISODate);
    if (saved.isValid())
      at->setDateTime(saved);
    f->addRow("本机时间", at);
    timing->setCurrentIndex(qBound(0, p["timing"].toInt(), 2));
    auto exec = edit(f, "可执行文件", "caeExec",
                     p.value("exec", settings["exec_path"]).toString());
    auto args = edit(f, "附加参数", "caeArgs",
                     p.value("extra_args", settings["extra_args"]).toString());
    auto parallel = page("并行化");
    auto multiple = new QCheckBox("使用多个处理器");
    multiple->setObjectName("caeMultipleProcessors");
    const int count = p.value("mpi_ranks", 1).toInt();
    multiple->setChecked(p.value("use_mpi", count > 1).toBool());
    parallel->addRow(multiple);
    auto ranks = new QSpinBox;
    ranks->setObjectName("caeMpiRanks");
    ranks->setRange(2, 1024);
    ranks->setValue(count);
    ranks->setEnabled(multiple->isChecked());
    connect(multiple, &QCheckBox::toggled, ranks, &QWidget::setEnabled);
    parallel->addRow("处理器数量（MPI）", ranks);
    auto change = [=] {
      const bool resume = recovery->isChecked();
      f->setRowVisible(resumeInfo, resume);
      f->setRowVisible(desc, !resume);
      f->setRowVisible(location, !resume);
      f->setRowVisible(timing, !resume);
      bool local = location->currentIndex() == 0;
      f->setRowVisible(delay, !resume && timing->currentIndex() == 1);
      f->setRowVisible(at, !resume && timing->currentIndex() == 2);
      f->setRowVisible(queues, !resume && !local);
      f->setRowVisible(probeRow, !resume && !local);
      f->setRowVisible(server, !resume && !local);
      f->setRowVisible(exec, !resume && local);
      f->setRowVisible(args, !resume && local);
      tabs->setTabEnabled(1, !resume && local);
      if (resume) {
        notice(!cp.interrupted.isEmpty()
                   ? "最新检查点写入中断，请核对恢复步号。提交时需再次确认。"
                   : "选择确定后回到管理器，提交时核对原输入和网格。");
        return;
      }
      if (recovery->isEnabled() && !cp.interrupted.isEmpty()) {
        notice(cp.interrupted + " 写入不完整。选择恢复分析可从 " + cp.base +
               " 续算。\n" + cp.interruptionReason);
        return;
      }
      if (!cp.valid() && !p.value("queue").toBool() &&
          (p.value("status") == "Failed" ||
           p.value("status") == "Terminated")) {
        notice("无法续算 · " + cp.problem);
        return;
      }
      notice(w->active_model_name_ + "  ·  完整分析  ·  " +
             (timing->currentIndex() ? "本机计时，到时提交。请保持当前工程打开"
              : local                ? "本地立即提交"
                                     : "每个队列使用独立的 LIMS 服务地址"));
    };
    connect(recovery, &QRadioButton::toggled, box, change);
    connect(timing, &QComboBox::currentIndexChanged, box, change);
    connect(location, &QComboBox::currentIndexChanged, box, change);
    change();
    auto a = line(l);
    button(a, "确定", "caeOK", [=]() mutable {
      if (recovery->isChecked()) {
        const auto latest = checkpoint(p);
        if (!recovery->isEnabled() || latest.base != cp.base ||
            !latest.valid()) {
          notice("请重新核对原作业与检查点。");
          return;
        }
        auto job = data(row("Jobs", old));
        if (submittedSettings(job) != original ||
            !canRecover(job, original, cp) ||
            job.value("input") != p.value("input")) {
          notice("作业已变化，请重新编辑。");
          return;
        }
        const auto stamp = latest.fingerprint();
        if (stamp.isEmpty() || (job.contains("checkpoint_stamp") &&
                                job.value("checkpoint_stamp") != stamp)) {
          notice("检查点内容已变化，无法续算。");
          return;
        }
        job["checkpoint_stamp"] = stamp;
        job["recover_pending"] = true;
        if (save("Jobs", old, n, job))
          manager("Jobs", n);
        return;
      }
      p.remove("recover_pending");
      bool cloud = location->currentIndex() == 2;
      if (location->currentIndex() &&
          !validServer(server->text().trimmed(), cloud)) {
        notice(cloud ? "云端队列需要不含凭据的 HTTPS 服务地址"
                     : "请输入不含凭据的 HTTP 或 HTTPS 服务地址");
        return;
      }
      if (timing->currentIndex() == 2 &&
          at->dateTime() <= QDateTime::currentDateTime()) {
        notice("指定时间必须晚于当前时间");
        return;
      }
      const int interval = hours->value() * 3600 + minutes->value() * 60 + extra->value();
      if (timing->currentIndex() == 1 && (interval < 1 || interval > 604800)) {
        notice("等待时长应大于零且不超过七天");
        return;
      }
      p["timing"] = timing->currentIndex();
      p["wait_seconds"] = interval;
      p["submit_at"] = at->dateTime().toString(Qt::ISODate);
      p["queue"] = location->currentIndex() != 0;
      p["cloud"] = cloud;
      p["queue_name"] =
          location->currentIndex() ? queues->currentText() : QString();
      p["type"] = cloud ? "云端" : p["queue"].toBool() ? "队列" : "本地";
      p["server"] = p["queue"].toBool() ? server->text().trimmed() : QString();
      p["description"] = desc->text();
      p["exec"] = exec->text().trimmed();
      p["extra_args"] = args->text();
      p["mpi_ranks"] = multiple->isChecked() ? ranks->value() : 1;
      p["use_mpi"] = multiple->isChecked();
      if (old.isEmpty())
        p["status"] = "Created";
      if (save("Jobs", old, n, p))
        manager("Jobs", n);
    });
    button(a, "取消", "caeCancel", [=] { manager("Jobs", old); });
    show();
  }
  bool snapshot(QString job) {
    auto r = row("Jobs", job);
    auto p = data(r);
    if (p.value("recover_pending").toBool()) {
      notice("恢复分析沿用原输入。写入新输入前请改选完整分析。");
      return false;
    }
    if (!r || p["archived"].toBool() || pendingRemote(p) ||
        !canStart(job, p) || w->active_ui_context_.job_running ||
        w->active_ui_context_.mesh_running) {
      notice("请选择可提交作业并等待当前任务结束");
      return false;
    }
    for (const auto &receipt : untrackedJobs())
      if (receipt.value("name") == job) {
        notice("该名称有未保存的提交记录，请先在作业管理器恢复监控");
        return false;
      }
    if (!w->validate_workflow_for_submit(false))
      return false;
    if (w->project_path_.isEmpty()) {
      notice("请先保存工程");
      return false;
    }
    if (!w->sync_model_to_input())
      return false;
    auto panel = w->moose_panel_;
    SnapshotExportRequest req;
    req.dest_parent =
        QFileInfo(w->project_path_).absoluteDir().filePath(".work/jobs");
    req.project_path = w->project_path_;
    req.input_path_text = "model.i";
    req.input_text = panel->input_text();
    req.profile = panel->snapshot_profile();
    req.unit_contract = w->unit_contract_;
    req.input_mode = panel->moose_settings()["input_mode"].toString();
    req.physical_groups = w->mesh_snapshot_;
    req.mesh_path_text = req.physical_groups.mesh_path;
    auto error =
        SnapshotService::preflight_error(req.profile, req.physical_groups);
    if (error.isEmpty())
      error = SnapshotService::normalize_refs(
          req.mesh_path_text, w->collect_material_file_sources(),
          &req.input_text, &req.file_sources, &req.file_roles);
    if (!error.isEmpty()) {
      notice(error);
      return false;
    }
    auto mesh = QFileInfo(req.mesh_path_text).fileName();
    req.file_sources.insert(mesh, req.mesh_path_text);
    auto out = SnapshotService::export_snapshot(req);
    if (!out.ok || !out.result.mesh_files.contains(mesh)) {
      notice("快照失败 · " + out.error);
      return false;
    }
    QDir folder(out.result.dir);
    if (!p["start_time"].toString().isEmpty()) {
      auto history = p;
      auto original = QJsonDocument::fromJson(
                          history.take("submitted_settings").toByteArray())
                          .toVariant()
                          .toMap();
      history.insert(original);
      history["archived"] = true;
      history["type"] = "历史";
      auto key = w->unique_child_name(w->find_root_item("Jobs"), job + ".run");
      if (!save("Jobs", {}, key, history))
        return false;
    }
    for (auto k : {"start_time", "scheduled_at", "duration", "exodus", "csv",
                   "log", "job_id", "state", "reason", "exit_code", "history",
                   "args", "solver_id", "snapshot_hash", "checkpoint_stamp",
                   "incomplete_checkpoint", "replay_csv_offset", "recoveries"})
      p.remove(k);
    p.remove("submitted_settings");
    clearHistories(p);
    p["status"] = "Created";
    p["mesh"] = folder.filePath(mesh);
    p["input"] = folder.filePath(out.result.input_file);
    p["workdir"] = folder.path();
    p["units"] = QString::fromUtf8(QJsonDocument::fromVariant(req.unit_contract)
                                       .toJson(QJsonDocument::Compact));
    p.remove("step_times");
    if (req.input_mode == "structured") {
      QList<QPair<QString, Data>> steps;
      for (auto step : rows("Steps"))
        steps.append({step->text(0), data(step)});
      auto times = history::stepTimes(steps);
      if (!times.isEmpty())
        p["step_times"] = times;
    }
    p["model"] = w->active_model_name_;
    if (!save("Jobs", job, job, p))
      return false;
    notice("已写入 " + p["input"].toString());
    return true;
  }
  void refreshJob(QString name) {
    if (monitors.value(name))
      monitor(name, true);
    if (updateJobManager)
      updateJobManager();
  }
  static QString snapshotHash(const Data &p) {
    QStringList hashes;
    for (auto key : {"input", "mesh"}) {
      QFile file(p.value(key).toString());
      QCryptographicHash hash(QCryptographicHash::Sha256);
      if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file))
        return {};
      hashes << QString::fromLatin1(hash.result().toHex());
    }
    return hashes.join('/');
  }
  static Data submittedSettings(const Data &p) {
    return QJsonDocument::fromJson(p.value("submitted_settings").toByteArray())
        .object()
        .toVariantMap();
  }
  static JobCheckpoint checkpoint(const Data &p) {
    auto cp = JobCheckpoint::inspect(p);
    if (cp.valid() && p.contains("checkpoint_stamp")) {
      const auto expected = p.value("checkpoint_stamp").toString();
      if (expected.isEmpty() || !expected.startsWith(cp.base + "/"))
        cp.problem = "检查点步号已变化，请核对原目录";
    }
    return cp;
  }
  static bool canRecover(const Data &p, const Data &settings,
                         const JobCheckpoint &cp) {
    if (p.value("archived").toBool() ||
        settings.value("exec").toString().trimmed().isEmpty() ||
        settings.value("queue").toBool() || p.value("queue").toBool() ||
        (p.value("status") != "Failed" && p.value("status") != "Terminated") ||
        !cp.valid() || p.value("snapshot_hash").toString().isEmpty())
      return false;
    for (const auto &arg :
         QProcess::splitCommand(settings.value("extra_args").toString()))
      if (arg == "--recover" || arg.startsWith("--recover="))
        return false;
    return true;
  }
  static void clearHistories(Data &p) {
    p.remove("replay_csv_offsets");
    p.remove("replayed_times");
    for (const auto &key : p.keys())
      if (key.startsWith("history_path_"))
        p.remove(key);
  }
  static QJsonArray replayPositions(const QJsonValue &saved) {
    // Older jobs recorded a single position per file.
    return saved.isDouble() ? QJsonArray{saved} : saved.toArray();
  }

  void recoverJob(QString name) {
    auto item = row("Jobs", name);
    const auto original = data(item);
    auto p = original;
    const auto settings = submittedSettings(p);
    auto cp = checkpoint(p);
    auto busy = [this] {
      return !running.isEmpty() || !remotes.isEmpty() || w->active_ui_context_.job_running ||
             w->active_ui_context_.mesh_running;
    };
    if (busy() || !canRecover(p, settings, cp) ||
        snapshotHash(p) != p["snapshot_hash"]) {
      notice("无法续算，请核查原输入、网格、检查点与提交设置。");
      return;
    }
    const auto stamp = cp.fingerprint();
    if (stamp.isEmpty() || (p.contains("checkpoint_stamp") &&
                            p.value("checkpoint_stamp") != stamp)) {
      notice("检查点内容已变化，无法续算。");
      return;
    }
    if (QMessageBox::question(
            box, "从检查点恢复分析",
            QString("%1 · %2\n%3\n使用原程序和原输入执行 "
                    "--recover，继续写入原目录。")
                .arg(name, settings["exec"].toString(), cp.description()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes)
      return;
    if (busy() || row("Jobs", name) != item || data(item) != original ||
        snapshotHash(p) != p["snapshot_hash"] ||
        checkpoint(p).fingerprint() != stamp) {
      notice("作业或原文件已变化，已取消恢复。");
      return;
    }
    p.remove("recover_pending");
    if (!cp.interrupted.isEmpty()) {
      const auto dir = QFileInfo(p["input"].toString()).absoluteDir();
      const auto files =
          dir.entryInfoList({"model_*.csv"}, QDir::Files | QDir::NoSymLinks);
      auto offsets = QJsonDocument::fromJson(p.value("replay_csv_offsets").toByteArray()).object();
      for (const auto &file : files) {
        const auto name = file.fileName();
        auto positions = replayPositions(offsets.value(name));
        if (positions.isEmpty() && files.size() == 1 && p.contains("replay_csv_offset"))
          positions.append(p.value("replay_csv_offset").toLongLong());
        if (!positions.contains(file.size()))
          positions.append(file.size());
        offsets.insert(name, positions);
      }
      p["replay_csv_offsets"] = QString::fromUtf8(
          QJsonDocument(offsets).toJson(QJsonDocument::Compact));
    }
    p.insert(settings);
    p["workdir"] = QFileInfo(p["input"].toString()).absolutePath();
    p["recoveries"] = p["recoveries"].toInt() + 1;
    p["status"] = "Submitted";
    for (auto k : {"exit_code", "reason", "duration", "log", "exodus", "csv"})
      p.remove(k);
    if (save("Jobs", name, name, p))
      dispatch(name, true, cp.legacy ? QString() : cp.base);
  }
  void submit(QString name, bool reconnect = false) {
    auto config = data(row("Jobs", name));
    if (reconnect ? (activeJob(name) || !pendingRemote(config)) : !canStart(name, config))
      return;
    if (!reconnect && config.value("recover_pending").toBool()) {
      recoverJob(name);
      return;
    }
    if (config["queue"].toBool() &&
        !validServer(config["server"].toString(), config["cloud"].toBool())) {
      notice("请先在作业编辑器中核对服务地址");
      return;
    }
    int mode = reconnect ? 0 : config["timing"].toInt();
    auto due =
        QDateTime::fromString(config["submit_at"].toString(), Qt::ISODate);
    if (mode < 0 || mode > 2 || (mode == 1 &&
        (config.value("wait_seconds").toInt() < 1 || config.value("wait_seconds").toInt() > 604800))) {
      notice("请编辑作业并核对提交时间和等待时长");
      return;
    }
    if (mode == 2 && (!due.isValid() || due <= QDateTime::currentDateTime())) {
      notice("指定时间已过，请编辑提交时间");
      return;
    }
    if (!reconnect && !snapshot(name))
      return;
    auto r = row("Jobs", name);
    auto p = data(r);
    if (!r)
      return;
    if (!reconnect) {
      Data config;
      for (auto key : {"server", "queue", "queue_name", "cloud", "timing",
                       "wait_seconds", "submit_at", "description", "exec",
                       "extra_args", "use_mpi", "mpi_ranks"})
        config[key] = p.value(key);
      if (!p["queue"].toBool())
        p["snapshot_hash"] = snapshotHash(p);
      p["submitted_settings"] = QString::fromUtf8(
          QJsonDocument::fromVariant(config).toJson(QJsonDocument::Compact));
      if (mode == 1)
        due = QDateTime::currentDateTime().addSecs(p["wait_seconds"].toInt());
      p["status"] = mode ? "Waiting" : "Submitted";
      if (mode)
        p["scheduled_at"] = due.toString(Qt::ISODateWithMs);
      else
        p["start_time"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    } else {
      p["status"] = "Submitted";
      p.remove("reason");
      p.remove("duration");
    }
    if (!save("Jobs", name, name, p))
      return;
    if (mode) {
      const auto item = row("Jobs", name);
      ScheduledJob job{name, w->model_session_.session_id(), id(item), due, data(item)};
      const auto pos = std::find_if(scheduled.cbegin(), scheduled.cend(),
                                    [&](const ScheduledJob &other) { return due < other.due; });
      scheduled.insert(pos - scheduled.cbegin(), job);
      if (!dispatchTimer.isActive())
        dispatchTimer.start(250);
      if (updateJobManager)
        updateJobManager();
      monitor(name, true);
      return;
    }
    dispatch(name);
  }
  void dispatch(QString name, bool recover = false, QString base = {},
                bool scheduledStart = false) {
    auto r = row("Jobs", name);
    auto p = data(r);
    const bool queued = p.value("queue").toBool();
    if (!queued) {
      running = name;
      terminating = false;
    }
    auto sid = w->model_session_.session_id();
    auto identity = id(r);
    const auto journal = jobJournal();
    auto report = [=](Data patch, bool done) {
      if (!patch.value("job_id").toString().isEmpty()) {
        auto receipt = p;
        receipt.insert(patch);
        if (!journal.remember(name, receipt))
          patch["reason"] = "无法保存本机提交记录，请立即保存工程并记下作业编号";
      }
      auto item = row("Jobs", name);
      if (w->model_session_.session_id() != sid || id(item) != identity ||
          !item) {
        if (queued && w->model_session_.session_id() != sid)
          return; // modelAboutToChange retired the old session's clients.
        if (queued) {
          if (auto client = remotes.take(name))
            client->deleteLater();
        } else
          running.clear();
        return;
      }
      auto old = data(item), d = old;
      d.insert(patch);
      if (done) {
        if (queued)
          remotes.remove(name);
        else
          running.clear();
        auto start =
            QDateTime::fromString(d["start_time"].toString(), Qt::ISODate);
        d["duration"] =
            QString::number(start.secsTo(QDateTime::currentDateTime())) + "s";
        if (d["status"] == "Disconnected") {
          d.remove("duration");
        } else if (d["log"].toString().isEmpty()) {
          QFile file(QFileInfo(d["input"].toString())
                         .absoluteDir()
                         .filePath("run.log"));
          if (file.open(QIODevice::WriteOnly)) {
            file.write(d["reason"].toString().toUtf8());
            d["log"] = file.fileName();
          }
        }
      }
      if (d != old && !w->commit_object_edit(item, name, d)) {
        notice("无法更新作业记录，请核对工程状态");
        return;
      }
      // Register output without activating the hidden file list or switching
      // modules.
      QSignalBlocker treeGuard(w->model_tree_);
      QSignalBlocker listGuard(w->results_list_);
      if (done && d["status"] == "Completed")
        for (auto key : {"exodus", "csv"})
          if (QFileInfo(d[key].toString()).isFile())
            w->upsert_result_item(d[key].toString(), name);
      if (done) {
        w->refresh_results_navigation();
        refreshJob(name);
      } else if (updateJobManager)
        updateJobManager();
    };
    if (queued) {
      auto client = new CaeRemoteJob(this, p, report);
      remotes.insert(name, client);
      if (updateJobManager)
        updateJobManager();
      if (!scheduledStart || monitors.value(name))
        monitor(name, true);
      client->start();
    } else {
      auto m = w->moose_panel_;
      if (updateJobManager)
        updateJobManager();
      logStart = m->log_text().size();
      w->cae_job_ = name;
      if (recover)
        p["extra_args"] = p["extra_args"].toString() + " --recover" +
                          (base.isEmpty() ? QString() : " \"" + base + "\"");
      m->run_snapshot(p);
      w->cae_job_.clear();
      if (!w->active_ui_context_.job_running && !running.isEmpty())
        report({{"status", "Failed"},
                {"reason", "启动失败，请检查本地程序与网格。"}},
               true);
      if (!scheduledStart || monitors.value(name))
        monitor(name, true);
    }
  }
  void killJob(QString name) {
    auto remote = remotes.value(name);
    if (!canStop(name))
      return;
    const auto before = data(row("Jobs", name));
    const auto sessionId = w->model_session_.session_id();
    const auto jobId = before.value("job_id").toString();
    const bool pending = waiting(name);
    QMessageBox confirmation(QMessageBox::Question, "终止作业",
            "确定终止 " + name + "？" +
                (pending ? "\n仅取消这份作业的等待，尚未提交。"
                 : remote ? "\n" + jobId + "\n关闭监控不会终止计算。"
                          : QString{}),
            QMessageBox::Yes | QMessageBox::No, w);
    confirmation.setDefaultButton(QMessageBox::No);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    confirmation.setOption(QMessageBox::Option::DontUseNativeDialog);
#endif
    if (confirmation.exec() != QMessageBox::Yes ||
        sessionId != w->model_session_.session_id() || !canStop(name) ||
        remote != remotes.value(name) || pending != waiting(name) ||
        jobId != data(row("Jobs", name)).value("job_id").toString())
      return;
    if (pending) {
      scheduled.removeIf([&](const ScheduledJob &job) { return job.name == name; });
      if (scheduled.isEmpty())
        dispatchTimer.stop();
      auto state = data(row("Jobs", name));
      state["status"] = "Terminated";
      state["reason"] = "已取消等待，尚未提交";
      save("Jobs", name, name, state);
      refreshJob(name);
      return;
    }
    if (remote)
      remote->cancel();
    else {
      terminating = true;
      w->moose_panel_->stop_job();
    }
    if (updateJobManager)
      updateJobManager();
  }
  void monitor(QString name, bool rebuild = false) {
    auto item = row("Jobs", name);
    if (!item)
      return;
    auto previous = monitors.value(name);
    if (previous && !rebuild) {
      previous->showNormal();
      previous->raise();
      previous->activateWindow();
      return;
    }
    const auto position = previous ? previous->pos() : QPoint();
    const int width = previous ? previous->width() : 790;
    const bool background = previous && !previous->isActiveWindow();
    closeMonitor(name);
    auto p = data(item);
    if (!activeJob(name) && pendingRemote(p)) {
      p["status"] = "Disconnected";
      const auto path = monitor::LogStream::monitorPath(QFileInfo(p["input"].toString()).absoluteDir(),
                                                       p["job_id"].toString());
      if (QFileInfo(path).isFile())
        p["log"] = path;
    }
    auto dialog = new QDialog(w, Qt::Tool);
    monitors.insert(name, dialog);
    dialog->setProperty("jobMonitor", name);
    connect(dialog, &QDialog::rejected, this, [this, name] { closeMonitor(name); });
    QLabel *message = nullptr;
    auto l = dialogLayout(dialog, "监控作业 · " + name, width, message);
    dialog->setMinimumWidth(590);
    dialog->setMaximumWidth(QWIDGETSIZE_MAX);
    if (p["queue"].toBool()) {
      auto destination = new QLabel;
      destination->setObjectName("jobEndpoint");
      destination->setTextFormat(Qt::PlainText);
      destination->setText(
          QString("提交目标 · %1  %2")
              .arg(p["queue_name"].toString(), p["server"].toString()));
      destination->setTextInteractionFlags(Qt::TextSelectableByMouse);
      destination->setWordWrap(true);
      l->addWidget(destination);
    }
    auto progress = makeGrid(l, {"分析步", "增量", "尝试", "迭代", "总时间", "步时间", "时间增量", "残差"});
    progress->setFixedHeight(183);
    progress->horizontalHeaderItem(2)->setToolTip("同一增量的求解尝试，U 表示未收敛");
    progress->horizontalHeaderItem(3)->setToolTip("最近一次非线性迭代编号");
    progress->horizontalHeader()->setSectionResizeMode(7, QHeaderView::ResizeToContents);
    gmp::monitor::Progress submitted(p.value("step_times").toByteArray());
    auto tabs = new QTabWidget;
    tabs->setObjectName("caeMonitor");
    l->addWidget(tabs);
    using LogView = gmp::monitor::LogView;
    auto page = [=](QString key, QString value = {}) {
      auto t = new LogView;
      t->setPlainText(value);
      t->setReadOnly(true);
      t->setFixedHeight(157);
      tabs->addTab(t, key);
      return t;
    };
    auto log = page("日志"), errors = page("错误"), warnings = page("警告");
    auto input = p["input"].toString(), mesh = p["mesh"].toString();
    auto inputPage = page("输入文件");
    inputPage->load(input, false);
    inputPage->setToolTip(input);
    LogView *previousLog = nullptr;
    QComboBox *attemptsBox = nullptr;
    QStringList histories;
    const auto extra = history::additionalOutputs(p);
    for (auto it = extra.cbegin(); it != extra.cend(); ++it)
      histories << it.key() + "  " + it.value();
    QStringList summary;
    const auto replayed = QJsonDocument::fromJson(p.value("replayed_times").toByteArray()).object();
    if (!replayed.isEmpty()) {
      summary << "以下时刻使用续算后的值，原始 CSV 已保留";
      for (auto it = replayed.begin(); it != replayed.end(); ++it) {
        QStringList times;
        for (const auto &time : it.value().toArray())
          times << QString::number(time.toDouble(), 'g', 15);
        summary << it.key() + "  t = " + times.join("、");
      }
      summary << "";
    }
    page("数据", summary.join("\n") + QString("网格  %1\n%2 bytes\n场结果  %3\n历史结果  %4")
                     .arg(mesh)
                     .arg(QFileInfo(mesh).size())
                     .arg(p["exodus"].toString(), histories.empty()
                                                      ? p["csv"].toString()
                                                      : histories.join("\n")));
    // Keep the live progress and error tabs scoped to the current attempt.
    const auto attempts = p.value("recoveries").toInt();
    if (attempts > 0 && !input.isEmpty() && !p["queue"].toBool()) {
      const auto dir = QFileInfo(input).absoluteDir();
      auto historyTab = new QWidget;
      auto layout = new QVBoxLayout(historyTab);
      attemptsBox = new QComboBox;
      attemptsBox->setObjectName("caePreviousAttempts");
      layout->addWidget(attemptsBox);
      previousLog = new LogView;
      previousLog->setObjectName("caePreviousLog");
      previousLog->setReadOnly(true);
      layout->addWidget(previousLog);
      tabs->addTab(historyTab, "历次日志");
      QMap<int, QString> logs;
      const QRegularExpression pattern(R"(^recover-([1-9][0-9]*)\.log$)");
      for (const auto &file : dir.entryList({"recover-*.log"}, QDir::Files | QDir::NoSymLinks)) {
        const int index = pattern.match(file).captured(1).toInt();
        if (index > 0 && index < attempts)
          logs.insert(index, file);
      }
      attemptsBox->addItem("首次提交 · run.log", "run.log");
      for (auto it = logs.cbegin(); it != logs.cend(); ++it)
        attemptsBox->addItem(QString("第 %1 次恢复 · %2").arg(it.key()).arg(it.value()), it.value());
      for (int i = 0; i < attemptsBox->count(); ++i) {
        const QFileInfo file(dir, attemptsBox->itemData(i).toString());
        if (file.isFile() && !file.isSymLink())
          submitted.parse(LogView::indexLog(file.filePath()));
      }
      auto loadLog = [=] {
        const QFileInfo file(dir, attemptsBox->currentData().toString());
        previousLog->load(file.isFile() && !file.isSymLink() ? file.filePath() : QString());
      };
      attemptsBox->setCurrentIndex(attemptsBox->count() - 1);
      connect(attemptsBox, &QComboBox::currentIndexChanged, previousLog, loadLog);
      loadLog();
    }
    auto search = line(l);
    auto term = new QLineEdit;
    term->setObjectName("caeLogSearch");
    term->setPlaceholderText("查找文本");
    term->setClearButtonEnabled(true);
    search->addWidget(term, 1);
    auto matchCase = new QCheckBox("区分大小写");
    matchCase->setObjectName("caeLogCase");
    search->addWidget(matchCase);
    auto pageLabel = new QLabel;
    pageLabel->setObjectName("caeLogPage");
    auto active = [=]() -> LogView * {
      return tabs->currentIndex() == 5 ? previousLog
                                      : static_cast<LogView *>(tabs->currentWidget());
    };
    auto prev = button(search, "上一页", "caeLogPageBack", [=] {
      active()->showPage(active()->page() - 1);
    });
    search->addWidget(pageLabel);
    auto next = button(search, "下一页", "caeLogPageNext", [=] {
      active()->showPage(active()->page() + 1);
    });
    auto updatePage = [=] {
      const auto remote = remotes.value(name);
      const auto view = active();
      const bool paged = view->pageCount() > 1;
      prev->setVisible(paged);
      next->setVisible(paged);
      prev->setEnabled(view->page() > 0);
      next->setEnabled(view->page() + 1 < view->pageCount());
      pageLabel->setText(paged ? QString("%1 / %2%3").arg(view->page() + 1).arg(view->pageCount())
                                       .arg(view->continuedLine() ? " · 续行" : "")
                         : view != log ? ""
                         : remote
                             ? (remote->usingCache() ? QString("正在重连 · 上次记录")
                                                     : ("实时 · 最近 2000 行 " + remote->logStatus()).trimmed())
                         : p["status"] == "Disconnected" ? "已断开 · 上次记录" : "");
    };
    auto findText = [=](bool back) {
      auto view = active();
      const auto cs = matchCase->isChecked() ? Qt::CaseSensitive : Qt::CaseInsensitive;
      const bool hit = view->search(term->text(), back, cs);
      updatePage();
      if (!hit)
        pageLabel->setText(term->text().isEmpty() ? "请输入文本" : "未找到");
    };
    button(search, "上一个", "caeLogPrevious", [=] { findText(true); });
    auto nextHit = button(search, "下一个", "caeLogNext", [=] { findText(false); });
    connect(term, &QLineEdit::returnPressed, nextHit, &QPushButton::click);
    for (auto b : {prev, next})
      connect(b, &QPushButton::clicked, dialog, updatePage);
    connect(tabs, &QTabWidget::currentChanged, dialog, updatePage);
    if (attemptsBox)
      connect(attemptsBox, &QComboBox::currentIndexChanged, dialog, updatePage);
    connect(term, &QLineEdit::textChanged, dialog, updatePage);
    connect(log, &QPlainTextEdit::textChanged, dialog, updatePage);
    updatePage();
    auto a = line(l);
    auto kill = button(a, "终止…", "caeKill", [=] { killJob(name); });
    auto detach = button(a, "断开监控", "caeDetach", [this, name] {
      if (auto remote = remotes.value(name))
        remote->detach();
    });
    if (!p["queue"].toBool() && !p["archived"].toBool() &&
        (p["status"] == "Failed" || p["status"] == "Terminated")) {
      auto recover =
          button(a, "恢复分析…", "caeRecover", [=] { recoverJob(name); });
      auto cp = checkpoint(p);
      recover->setEnabled(remotes.isEmpty() && running.isEmpty() &&
                          canRecover(p, submittedSettings(p), cp));
      recover->setToolTip(cp.description());
    }
    bool resume = pendingRemote(p);
    auto retry = button(a, resume ? "重新连接" : "重新提交", "caeRetry",
                        [=] { submit(name, resume); });
    retry->setEnabled((resume ? !activeJob(name) : canStart(name, p)) && !p["archived"].toBool() &&
                      !p.value("recover_pending").toBool());
    button(a, "结果", "caeResults", [=] {
      results(name);
    })->setEnabled(hasResults(p));
    button(a, "关闭", "caeBack", [=] {
      closeMonitor(name);
      if (!box || box->property("jobManager").toBool())
        manager("Jobs", name);
    });
    auto timer = new QTimer(dialog);
    auto refresh = [=] {
      if (monitors.value(name) != dialog)
        return;
      auto d = data(row("Jobs", name));
      bool live = activeJob(name);
      const auto remote = remotes.value(name);
      if (!live && pendingRemote(d)) {
        d["status"] = "Disconnected";
        d["state"] = QString();
        d["log"] = p.value("log");
      }
      if (!live)
        timer->stop();
      auto state = d["status"].toString();
      detach->setVisible(live && remote);
      detach->setEnabled(!d["job_id"].toString().isEmpty() &&
                         state != "Downloading");
      kill->setEnabled(canStop(name) && state != "Downloading");
      if (state == "Waiting")
        message->setText(live ? "本机等待提交 · " +
                                    QDateTime::fromString(d["scheduled_at"].toString(), Qt::ISODateWithMs)
                                        .toLocalTime().toString("yyyy-MM-dd HH:mm:ss")
                              : "等待已中断，请核对时间后重新提交");
      else
        message->setText(QString("%1   %2   %3   %4\n%5")
                   .arg(state, d["state"].toString(), d["job_id"].toString(),
                        d["duration"].toString(), d["reason"].toString()));
      QString text;
      if (!live && state != "Waiting") {
        if (state == "Disconnected") {
          gmp::monitor::LogStream saved;
          if (saved.loadMonitor(d["log"].toString(), d["job_id"].toString())) {
            log->setPlainText(saved.visible());
            log->moveCursor(QTextCursor::End);
            text = saved.records();
          } else
            log->setPlainText("暂无可核实的监控记录，请按原编号重新连接");
        } else
          text = log->load(d["log"].toString());
        updatePage();
      } else {
        text = state == "Waiting" ? QString("输入快照已就绪，尚未启动求解。")
               : remote ? remote->liveLog() : w->moose_panel_->log_text().mid(logStart);
        const bool queued = remote && state != "Waiting";
        const auto version = queued ? remote->logRevision() : 0;
        if (!queued)
          text = gmp::monitor::cleanLog(std::move(text));
        else if (tabs->currentWidget() == log)
          updatePage();
        if (log->toPlainText() == text && !text.isEmpty() &&
            log->property("logRevision").toULongLong() == version)
          return;
        log->setProperty("logRevision", QVariant::fromValue(version));
        log->setPlainText(text);
        log->moveCursor(QTextCursor::End);
        if (queued)
          text = remote->progressLog();
      }
      progress->setRowCount(0);
      QStringList err, warn;
      if (!d["reason"].toString().isEmpty() && state != "Disconnected" && !(live && remote))
        err << d["reason"].toString();
      for (auto s : text.split('\n')) {
        if (s.contains("error", Qt::CaseInsensitive) ||
            s.contains("fail", Qt::CaseInsensitive) ||
            s.contains("status=Crash"))
          err << s;
        if (s.contains("warn", Qt::CaseInsensitive))
          warn << s;
      }
      auto current = submitted;
      for (const auto &entry : current.parse(text)) {
        appendRow(progress, entry.cells());
        const int index = progress->rowCount() - 1;
        if (!entry.name.isEmpty())
          progress->item(index, 0)->setToolTip(entry.name);
        if (!entry.global.isEmpty())
          progress->item(index, 1)->setToolTip("求解器增量 " + entry.global);
        if (entry.failed) {
          progress->item(index, 2)->setForeground(QColor("#ac3516"));
          progress->item(index, 2)->setToolTip("该次尝试未收敛");
        }
      }
      progress->scrollToBottom();
      errors->setPlainText(err.join('\n'));
      warnings->setPlainText(warn.join('\n'));
      tabs->setTabText(1, QString(err.empty() ? "错误 (%1)" : "! 错误 (%1)").arg(err.size()));
      tabs->setTabText(2, QString(warn.empty() ? "警告 (%1)" : "! 警告 (%1)").arg(warn.size()));
      if (!live && state == "Failed")
        tabs->setCurrentIndex(1);
    };
    refresh();
    if (activeJob(name)) {
      connect(timer, &QTimer::timeout, dialog, refresh);
      timer->start(300);
    }
    dialog->adjustSize();
    dialog->resize(width, dialog->height());
    const int offset = (monitors.size() - 1) % 6;
    dialog->move(previous ? position : w->mapToGlobal(QPoint(13 + 35 * offset, 65 + 30 * offset)));
    if (background)
      dialog->setAttribute(Qt::WA_ShowWithoutActivating);
    dialog->show();
    if (!background)
      dialog->raise();
  }
  void qualityOverlay(QVBoxLayout *layout, QCheckBox *deform,
                      QComboBox *frame) {
    auto row = line(layout);
    auto enable = new QCheckBox("质量叠加 · 缩放雅可比 <");
    enable->setObjectName("caeResultQuality");
    row->addWidget(enable);
    auto limit = new QDoubleSpinBox;
    limit->setObjectName("caeQualityLimit");
    limit->setRange(-1, 1);
    limit->setSingleStep(.05);
    limit->setValue(.4);
    row->addWidget(limit);
    auto info = new QLabel;
    info->setObjectName("caeQualityCount");
    row->addWidget(info);
    auto actor = vtkSmartPointer<vtkActor>::New();
    actor->GetProperty()->SetRepresentationToWireframe();
    actor->GetProperty()->SetColor(1, .3, .05);
    actor->GetProperty()->SetLineWidth(2);
    actor->PickableOff();
    actor->VisibilityOff();
    v->renderer_->AddActor(actor);
    overlays << actor;
    auto update = [=] {
      actor->VisibilityOff();
      info->clear();
      if (enable->isChecked() && v->reader_) {
        vtkNew<vtkUnstructuredGrid> bad;
        vtkNew<vtkPoints> points;
        bad->SetPoints(points);
        vtkIdType total = 0;
        vtkSmartPointer<vtkCompositeDataIterator> it;
        it.TakeReference(v->reader_->GetOutput()->NewIterator());
        for (it->InitTraversal(); !it->IsDoneWithTraversal();
             it->GoToNextItem()) {
          auto grid =
              vtkUnstructuredGrid::SafeDownCast(it->GetCurrentDataObject());
          if (!grid)
            continue;
          for (vtkIdType i = 0; i < grid->GetNumberOfCells(); ++i) {
            int type = grid->GetCellType(i);
            if (type != VTK_TETRA && type != VTK_HEXAHEDRON)
              continue;
            auto cell = grid->GetCell(i);
            ++total;
            double value = type == VTK_TETRA
                               ? vtkMeshQuality::TetScaledJacobian(cell)
                               : vtkMeshQuality::HexScaledJacobian(cell);
            if (value >= limit->value())
              continue;
            vtkIdType ids[8];
            for (int j = 0; j < cell->GetNumberOfPoints(); ++j)
              ids[j] = points->InsertNextPoint(cell->GetPoints()->GetPoint(j));
            bad->InsertNextCell(type, cell->GetNumberOfPoints(), ids);
          }
        }
        auto n = bad->GetNumberOfCells();
        info->setProperty("count", n);
        info->setText(total ? QString("%1 / %2").arg(n).arg(total)
                            : "无适用单元");
        info->setToolTip("橙色线框为当前帧低于阈值的 TET4 / HEX8 单元");
        if (n) {
          vtkNew<vtkDataSetMapper> mapper;
          mapper->SetInputData(bad);
          mapper->ScalarVisibilityOff();
          actor->SetMapper(mapper);
          actor->VisibilityOn();
        }
      }
      v->render_window_->Render();
    };
    connect(enable, &QCheckBox::toggled, box, update);
    connect(limit, &QDoubleSpinBox::valueChanged, box, [=] {
      if (enable->isChecked())
        update();
    });
    connect(frame, &QComboBox::currentIndexChanged, box, [=] {
      if (enable->isChecked())
        update();
    });
    connect(deform, &QCheckBox::toggled, box, [=](bool on) {
      if (on)
        enable->setChecked(false);
      enable->setEnabled(!on);
    });
  }
  QPointer<QDialog> frameDialog;
  QString frameSource;
  QString selectedStep;
  void stepFrame() {
    if (frameDialog && frameDialog->isVisible()) {
      frameDialog->raise();
      return;
    }
    if (v->mode_ != VtkViewer::DataMode::Exodus || v->time_steps_.empty()) {
      notice("请先打开包含帧的场结果");
      return;
    }
    auto file = v->current_file();
    auto active = panes->selection();
    active.steps.removeIf([](const auto &s) { return !s.count(); });
    if (active.steps.isEmpty())
      return;
    QList<history::FieldStep> ranges;
    for (const auto &step : std::as_const(active.steps))
      ranges << step.range;
    bool hasSteps = active.annotated;
    if (frameSource != file)
      selectedStep.clear();
    frameSource = file;
    auto dialog = new QDialog(w, Qt::Tool);
    frameDialog = dialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("步 / 帧");
    dialog->setObjectName("resultStepFrame");
    auto layout = new QVBoxLayout(dialog);
    auto state = new QLabel;
    state->setObjectName("resultFrameStatus");
    state->setTextFormat(Qt::PlainText);
    layout->addWidget(state);
    auto lists = new QHBoxLayout;
    layout->addLayout(lists);
    auto list = [=](QString key, QStringList columns) {
      auto tree = new QTreeWidget;
      tree->setObjectName(key);
      tree->setHeaderLabels(columns);
      tree->setRootIsDecorated(false);
      tree->setSelectionMode(QAbstractItemView::SingleSelection);
      tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
      tree->setMinimumHeight(148);
      lists->addWidget(tree);
      return tree;
    };
    auto steps = list("resultSteps", {"分析步"});
    steps->setFixedWidth(152);
    auto frames = list("resultFrames", {"帧", "步时间", "总时间"});
    if (!hasSteps) {
      frames->hideColumn(1);
      auto info = new QLabel(
          active.error.isEmpty()
              ? "未找到匹配的分析步时间，按文件中的总时间列出全部帧。"
              : active.error + "，仅显示原始帧号。");
      info->setWordWrap(true);
      layout->addWidget(info);
    }
    int focus = 0;
    for (int k = 0; k < ranges.size(); ++k) {
      const auto &r = ranges[k];
      new QTreeWidgetItem(steps, QStringList{r.name});
      if (active.steps[k].active(v->current_time_step_index()) &&
          (r.name == selectedStep ||
           !active.steps[focus].active(v->current_time_step_index())))
        focus = k;
    }
    auto fill = [=](int k) {
      auto r = ranges[k];
      QSignalBlocker guard(frames);
      frames->clear();
      const auto &domain = active.steps[k].domain;
      using Domain = history::FrameDomain;
      QStringList columns{"帧", "步时间", "总时间"};
      if (domain.kind == Domain::Modal)
        columns = {"帧", "模态", "频率 (Hz)"};
      if (domain.kind == Domain::Frequency)
        columns = {"帧", "", "频率 (Hz)"};
      if (domain.kind == Domain::Arc)
        columns = {"帧", "弧长", "载荷比例因子"};
      frames->setHeaderLabels(columns);
      frames->setColumnHidden(1, !hasSteps || domain.kind == Domain::Frequency);
      frames->setColumnHidden(2, !active.error.isEmpty());
      for (int i = r.first; i <= r.last; ++i) {
        const auto &step = active.steps[k];
        if (!step.active(i))
          continue;
        double t = active.time(step, i);
        double local = i == r.first && !r.offset ? 0 : t - step.start;
        auto row = new QTreeWidgetItem(
            frames, QStringList{QString::number(i - r.first + r.offset),
                                QString::number(local, 'g', 10),
                                QString::number(t, 'g', 10)});
        int j = i - r.first;
        if (domain.isBase(j)) {
          row->setText(1, "-");
          row->setText(2, "基态");
        } else if (domain.kind != Domain::Time) {
          auto x = QString::number(step.coordinate(i), 'g', 10);
          auto y = QString::number(domain.secondary.value(j), 'g', 10);
          row->setText(1, domain.kind == Domain::Arc ? x : y);
          row->setText(2, domain.kind == Domain::Arc ? y : x);
        }
        row->setData(0, Qt::UserRole, i);
      }
    };
    auto frameRow = [=](int raw) -> QTreeWidgetItem * {
      for (int j = 0; j < frames->topLevelItemCount(); ++j) {
        auto row = frames->topLevelItem(j);
        if (row->data(0, Qt::UserRole).toInt() == raw)
          return row;
      }
      return nullptr;
    };
    auto sync = [=](int i) {
      if (!dialog->isVisible() || v->current_file() != file)
        return;
      int k = steps->indexOfTopLevelItem(steps->currentItem());
      if (k < 0 || !active.steps[k].active(i)) {
        k = 0;
        while (k < ranges.size() && !active.steps[k].active(i))
          ++k;
        if (k == ranges.size())
          return;
        QSignalBlocker guard(steps);
        steps->setCurrentItem(steps->topLevelItem(k));
        fill(k);
      }
      auto r = ranges[k];
      selectedStep = r.name;
      QSignalBlocker guard(frames);
      auto item = frameRow(i);
      if (!item)
        return;
      frames->setCurrentItem(item);
      frames->scrollToItem(item);
      state->setText(QString("%1   ·   帧 %2   ·   %3")
                         .arg(r.name, item->text(0),
                              active.error.isEmpty()
                                  ? active.label(active.steps[k], i)
                                  : active.error));
    };
    connect(frames, &QTreeWidget::currentItemChanged, dialog,
            [=](QTreeWidgetItem *item) {
              if (!item)
                return;
              auto r =
                  ranges.at(steps->indexOfTopLevelItem(steps->currentItem()));
              int i = item->data(0, Qt::UserRole).toInt();
              if (!dialog->property("opening").toBool())
                panes->selectFrame(i, r, hasSteps);
              sync(i);
            });
    connect(steps, &QTreeWidget::currentItemChanged, dialog,
            [=](QTreeWidgetItem *item) {
              if (!item)
                return;
              int k = steps->indexOfTopLevelItem(item);
              fill(k);
              int i = v->current_time_step_index();
              auto row = frameRow(i);
              frames->setCurrentItem(
                  row ? row
                      : frames->topLevelItem(frames->topLevelItemCount() - 1));
            });
    connect(v->time_slider_, &QSlider::valueChanged, dialog, sync);
    connect(v, &VtkViewer::active_frames_changed, dialog, &QDialog::close);
    connect(v, &VtkViewer::viewportSourceChanging, dialog, &QDialog::close);
    connect(w, &MainWindow::modelAboutToChange, dialog, &QDialog::close);
    connect(w->module_tabs_, &QTabBar::currentChanged, dialog, &QDialog::close);
    auto buttons = line(layout);
    auto field = new QPushButton("场输出…");
    field->setObjectName("resultFieldOutput");
    buttons->addWidget(field);
    connect(field, &QPushButton::clicked, panes, &CaeViewports::fieldOutput);
    buttons->addStretch();
    auto dismiss = new QPushButton("关闭");
    dismiss->setObjectName("resultFrameClose");
    buttons->addWidget(dismiss);
    connect(dismiss, &QPushButton::clicked, dialog, &QDialog::close);
    dialog->resize(470, 290);
    dialog->move(w->mapToGlobal(QPoint(10, 112)));
    dialog->show();
    dialog->setProperty("opening", true);
    steps->setCurrentItem(steps->topLevelItem(focus));
    dialog->setProperty("opening", false);
    sync(v->current_time_step_index());
  }
  static bool hasResults(const Data &job) {
    return job.value("status") == "Completed" &&
           (QFileInfo(job.value("exodus").toString()).isFile() ||
            QFileInfo(job.value("csv").toString()).isFile());
  }
  bool openOdb(QString path) {
    if (!allowSwitch())
      return false;
    QFileInfo source(path);
    if (!source.isFile() || !source.isReadable() ||
        source.suffix().toLower() != "odb") {
      notice("请选择可读取的 .odb 文件");
      return false;
    }
    path = source.canonicalFilePath();
    QList<std::shared_ptr<CaeOdbReader>> candidates;
    for (const auto &cached : std::as_const(panes->odbFiles)) {
      const auto &p = cached->params;
      if (p["odb"] == path && p["size"] == source.size() &&
          p["modified"] == source.lastModified())
        candidates.append(cached);
    }
    auto snapshot = std::make_shared<CaeOdbReader>();
    std::shared_ptr<CaeOdbReader> match;
    auto origin = w->model_session_.session_id();
    CaeProgress task;
    if (!task.run(w, "只读打开输出数据库", source.fileName(), [&] {
          for (const auto &cached : candidates) {
            if (task.stop)
              return;
            if (cached->inputsCurrent(task)) {
              match = cached;
              return;
            }
          }
          if (!task.stop)
            snapshot->open(path, task);
        })) {
      notice(task.stop ? "已取消打开，保留原视图"
                       : "打开 ODB 失败 · " + task.error);
      return false;
    }
    if (origin != w->model_session_.session_id())
      return false;
    if (match) {
      const auto &p = match->params;
      const auto file = p["exodus"].toString();
      if (!panes->odbFiles.contains(file))
        return false;
      results(p["display_name"].toString(), p);
      return v->current_file() == file;
    }
    auto &p = snapshot->params;
    auto file = p["exodus"].toString();
    QString name = source.fileName();
    int index = 1;
    auto labels = names("Jobs");
    for (auto &item : std::as_const(panes->odbFiles))
      labels << item->params["display_name"].toString();
    while (labels.contains(name))
      name = source.fileName() + QString(" (%1)").arg(++index);
    p["display_name"] = name;
    p["size"] = source.size();
    p["modified"] = source.lastModified();
    panes->odbFiles.insert(file, snapshot);
    results(name, p);
    if (v->current_file() != file)
      panes->odbFiles.remove(file);
    closeOdb->setEnabled(!panes->odbFiles.isEmpty());
    return v->current_file() == file;
  }
  void openDatabase() {
    auto dialog = new QFileDialog(w, "打开数据库");
    dialog->setObjectName("databaseFileDialog");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setOption(QFileDialog::DontUseNativeDialog);
    dialog->setFileMode(QFileDialog::ExistingFile);
    const QString odb = "输出数据库 (*.odb *.ODB)";
    dialog->setNameFilters({"所有数据库 (*.gmp.yaml *.yaml *.odb *.ODB)", odb,
                            "GMP 工程 (*.gmp.yaml *.yaml)"});
    if (!w->project_path_.isEmpty())
      dialog->setDirectory(QFileInfo(w->project_path_).absolutePath());
    if (w->module_tabs_->currentIndex() == 11)
      dialog->selectNameFilter(odb);
    auto readOnly = new QCheckBox("只读打开输出数据库", dialog);
    readOnly->setObjectName("odbReadOnly");
    readOnly->setChecked(true);
    readOnly->setEnabled(false);
    auto grid = qobject_cast<QGridLayout *>(dialog->layout());
    if (grid)
      grid->addWidget(readOnly, grid->rowCount(), 0, 1, grid->columnCount());
    dialog->setLabelText(QFileDialog::Accept, "打开");
    dialog->setLabelText(QFileDialog::Reject, "取消");
    connect(dialog, &QFileDialog::accepted, this, [=] {
      auto path = dialog->selectedFiles().value(0);
      if (path.isEmpty())
        return;
      if (QFileInfo(path).suffix().toLower() == "odb")
        openOdb(path);
      else if (w->load_project(path)) {
        w->statusBar()->showMessage("工程已打开", 2000);
        w->refresh_module_pages();
      }
    });
    dialog->open();
  }
  void results(QString name, Data odb = {}) {
    auto p = odb.isEmpty() ? data(row("Jobs", name)) : odb;
    QString file = p["exodus"].toString();
    if (hasResults(p) && !QFileInfo(file).isFile()) {
      close();
      w->module_tabs_->setCurrentIndex(11);
      panes->openHistoryJob(name);
      return;
    }
    if (!QFileInfo(file).isFile() || p["status"] != "Completed") {
      notice("该作业没有可用的场结果");
      return;
    }
    close();
    w->module_tabs_->setCurrentIndex(11);
    v->deform_enable_->setChecked(false);
    v->probe_enable_->setChecked(false);
    if (odb.isEmpty() || v->current_file() != file ||
        v->mode_ != VtkViewer::DataMode::Exodus)
      v->set_exodus_file(file);
    if (v->current_file() != file) {
      if (!odb.isEmpty()) {
        notice("未打开输出数据库，保留原结果");
        return;
      }
      manager("Jobs", name);
      notice(name + " · 未加载新结果，请检查文件后重试");
      return;
    }
    v->set_time_step_index(v->time_step_count() - 1);
    v->apply_stage_view(4);
    v->orbit_camera(-12, 5, 1.5);
    auto l = window("可视化 · " + name, 385);
    box->setProperty("caeVisualization", true);
    auto f = new QFormLayout;
    l->addLayout(f);
    QStringList available;
    QList<ResultSource> cases;
    for (auto src : sources()) {
      if (!QFileInfo(src.params["exodus"].toString()).isFile())
        continue;
      available << src.label();
      cases << src;
    }
    auto index = choice(f, "结果数据库", "caeDatabase", available,
                        w->active_model_name_ + " / " + name);
    index->setToolTip(file);
    for (int i = 0; i < cases.size(); ++i) {
      index->setItemData(i, cases[i].params["exodus"]);
      index->setItemData(i, i, Qt::UserRole + 1);
    }
    connect(index, &QComboBox::currentIndexChanged, box, [=](int i) {
      if (i < 0)
        return;
      auto src = cases[index->itemData(i, Qt::UserRole + 1).toInt()];
      if (src.model != w->active_model_name_ &&
          !switchModel(src.model, false, src.params["exodus"].toString()))
        return;
      results(src.name, src.params.contains("odb") ? src.params : Data{});
    });
    auto comparePane = new QComboBox;
    comparePane->setObjectName("caePeerResult");
    comparePane->addItem("选择要平铺的结果数据库…");
    for (bool same : {true, false})
      for (const auto &src : cases)
        if ((src.model == w->active_model_name_) == same &&
            (!same || src.params["exodus"] != file)) {
          comparePane->addItem(src.label(), src.params["exodus"]);
          comparePane->setItemData(comparePane->count() - 1, src.model,
                                   Qt::UserRole + 1);
        }
    if (comparePane->count() > 1) {
      f->addRow("垂直平铺", comparePane);
      connect(comparePane, &QComboBox::currentIndexChanged, box, [=](int i) {
        if (i <= 0)
          return;
        auto model = comparePane->itemData(i, Qt::UserRole + 1).toString();
        if (!panes->tileResult(model, comparePane->itemData(i).toString()))
          notice("无法载入所选结果文件");
        QSignalBlocker guard(comparePane);
        comparePane->setCurrentIndex(0);
      });
    } else
      delete comparePane;
    auto current = ResultSource{w->active_model_name_, name, p};
    auto units = current.contract();
    notice(QString("%1  ·  %2  %3 %4 %5")
               .arg(p.value("job_id", QFileInfo(file).fileName()).toString(),
                    units["name"].toString("单位未声明"),
                    units["length"].toString(), units["pressure"].toString(),
                    units["temperature"].toString()));
    if (!odb.isEmpty()) {
      QString summary = QString("只读 · %1 个实例 · %2 帧 · %3")
                            .arg(p["instances"].toStringList().size())
                            .arg(v->time_step_count())
                            .arg(p["fields"].toStringList().join("、"));
      auto skipped = p["skipped"].toStringList();
      if (!skipped.empty())
        summary += " · 未显示 " + skipped.join("、");
      notice(summary);
      index->setToolTip(p["odb"].toString());
    }
    auto frame = choice(f, "步 / 帧", "caeFrame", {});
    auto populate = [=] {
      if (v->current_file() != file)
        return;
      const QSignalBlocker guard(frame);
      frame->clear();
      for (int pos = 0; pos < v->playback_count(); ++pos) {
        int raw = v->frame_at(pos);
        frame->addItem(QString("帧 %1     %2")
                           .arg(raw)
                           .arg(v->result_viewport_->frame_label(
                               raw, v->playback_times()[pos])),
                       raw);
      }
      frame->setCurrentIndex(v->frame_position(v->current_time_step_index()));
    };
    populate();
    connect(v, &VtkViewer::active_frames_changed, frame, populate);
    connect(v, &VtkViewer::time_steps_changed, frame, populate);
    connect(frame, &QComboBox::currentIndexChanged, v, [=](int i) {
      if (i >= 0 && frame->isVisible() && v->current_file() == file &&
          frame->itemData(i).toInt() != v->current_time_step_index())
        v->set_time_step_index(frame->itemData(i).toInt());
    });
    connect(v->time_slider_, &QSlider::valueChanged, frame, [=](int i) {
      if (i >= 0 && frame->isVisible() && v->current_file() == file)
        frame->setCurrentIndex(frame->findData(i));
    });
    auto a = line(l);
    auto deformation = new QCheckBox("变形");
    deformation->setObjectName("caeDeform");
    deformation->setChecked(v->deform_enable_->isChecked());
    deformation->setFixedWidth(deformation->sizeHint().width());
    auto vectors = new QComboBox;
    vectors->setObjectName("caeVector");
    vectors->setModel(v->deform_vector_->model());
    vectors->setCurrentIndex(v->deform_vector_->currentIndex());
    a->addWidget(deformation);
    a->addWidget(vectors);
    auto scale = new QDoubleSpinBox;
    scale->setObjectName("caeScale");
    scale->setRange(v->deform_scale_->minimum(), v->deform_scale_->maximum());
    scale->setValue(v->deform_scale_->value());
    scale->setPrefix("× ");
    a->addWidget(scale);
    deformation->setEnabled(vectors->count() > 0);
    connect(deformation, &QCheckBox::toggled, v->deform_enable_,
            &QCheckBox::setChecked);
    connect(vectors, &QComboBox::activated, v->deform_vector_,
            &QComboBox::setCurrentIndex);
    connect(scale, &QDoubleSpinBox::valueChanged, v->deform_scale_,
            &QDoubleSpinBox::setValue);
    auto arrows = new QCheckBox("矢量");
    arrows->setObjectName("caeArrows");
    arrows->setFixedWidth(arrows->sizeHint().width());
    arrows->setEnabled(vectors->count() > 0);
    a->addWidget(arrows);
    qualityOverlay(l, deformation, frame);
    panes->bindSymbols(arrows);
    connect(v->deform_enable_, &QCheckBox::toggled, deformation,
            &QCheckBox::setChecked);
    auto tabs = new QTabWidget;
    tabs->setObjectName("caeXY");
    l->addWidget(tabs);
    auto history = new QWidget;
    tabs->addTab(history, "历史输出");
    auto h = new QVBoxLayout(history);
    auto csv = current.csv();
    QFile historyFile(csv);
    if (!csv.isEmpty() &&
        historyFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
      auto fields =
          QString::fromUtf8(historyFile.readLine()).trimmed().split(',');
      history::Columns columns(fields);
      auto col = new QComboBox;
      col->setObjectName("caeCurve");
      const auto requests = history::additionalOutputs(current.params);
      auto request = new QComboBox;
      request->setObjectName("caeHistoryRequest");
      request->setAccessibleName("历史输出请求");
      for (auto it = requests.cbegin(); it != requests.cend(); ++it)
        request->addItem(it.key(), it.value());
      request->setCurrentIndex(request->findData(csv));
      request->setVisible(requests.size() > 1);
      h->addWidget(request);
      h->addWidget(col);
      auto curve = new Curve;
      curve->setObjectName("caeHistoryCurve");
      h->addWidget(curve);
      auto summary = new QLabel;
      summary->setObjectName("caeCurveValue");
      h->addWidget(summary);
      auto active = std::make_shared<history::Columns>(columns);
      auto samples = std::make_shared<QMap<int, QPointF>>();
      auto describe = [=](QPointF point) {
        const bool paired = active->paired.contains(col->currentText());
        const auto numeric = w->cae_xy_->numericForm();
        return QString("%1 = %2 %3   ·   %4 = %5")
            .arg(paired ? col->currentText() + " · " + numeric.label()
                        : col->currentText())
            .arg(point.y(), 0, 'g', 8)
            .arg(paired && numeric.mode == history::NumericForm::Phase
                     ? QString("°")
                     : current.unit(col->currentText()),
                 active->axis)
            .arg(point.x(), 0, 'g', 10);
      };
      auto followFrame = [=] {
        if (v->current_file() != file || !odb.isEmpty() ||
            active->axis != "time" || !curve->property("samples").toInt())
          return;
        const auto raw =
            frame->currentIndex() < 0 ? -1 : frame->currentData().toInt();
        auto sample = samples->constFind(raw);
        if (sample == samples->cend()) {
          curve->highlight(std::nullopt);
          summary->setText("当前帧没有匹配的历史样本");
          return;
        }
        curve->highlight(sample.value());
        summary->setText(describe(sample.value()));
      };
      connect(frame, &QComboBox::currentIndexChanged, box, followFrame);
      connect(v, &VtkViewer::active_frames_changed, box, followFrame);
      auto update = [=] {
        samples->clear();
        const auto &columns = *active;
        bool paired = columns.paired.contains(col->currentText());
        history::Reader reader(request->currentData().toString().isEmpty()
                                   ? csv
                                   : request->currentData().toString(),
                               col->currentText(), columns.axis, paired,
                               w->cae_xy_->numericForm());
        const bool align = odb.isEmpty() && columns.axis == "time";
        auto points = align ? reader.plot(v->time_steps_) : reader.plot();
        curve->set(points);
        curve->setProperty("samples", points.size());
        if (!columns.error.isEmpty() || points.empty())
          summary->setText(!columns.error.isEmpty() ? columns.error
                           : reader.error.isEmpty() ? QString("无有效样本")
                                                    : reader.error);
        else if (align) {
          *samples = std::move(reader.frameSamples);
          followFrame();
        } else
          summary->setText("末样本 · " + describe(points.last()));
      };
      connect(v, &VtkViewer::time_steps_changed, box, [=] {
        if (v->current_file() == file)
          update();
      });
      auto loadRequest = [=] {
        QSignalBlocker guard(col);
        col->clear();
        if (request->currentIndex() >= 0) {
          QFile source(request->currentData().toString());
          if (!source.open(QIODevice::ReadOnly | QIODevice::Text)) {
            curve->set({});
            curve->setProperty("samples", 0);
            summary->setText("未找到历史输出文件");
            return;
          }
          *active = history::Columns(
              QString::fromUtf8(source.readLine()).trimmed().split(','));
        }
        if (active->error.isEmpty())
          col->addItems(active->names);
        update();
      };
      connect(request, &QComboBox::currentIndexChanged, box, loadRequest);
      connect(col, &QComboBox::currentIndexChanged, box, update);
      connect(w->cae_xy_, &CaeXYWorkspace::numericFormChanged, box, update);
      loadRequest();
    } else
      h->addWidget(new QLabel("未找到配套 CSV"));
    auto query = new QWidget;
    tabs->addTab(query, "探针 / 路径");
    auto q = new QVBoxLayout(query);
    auto modes = line(q);
    auto mode = new QComboBox;
    mode->setObjectName("caeProbeMode");
    mode->addItems({"节点", "单元", "路径点"});
    modes->addWidget(mode);
    v->probe_mode_->setCurrentIndex(0);
    connect(mode, &QComboBox::currentIndexChanged, v->probe_mode_,
            &QComboBox::setCurrentIndex);
    auto info = new QLabel;
    info->setWordWrap(true);
    info->setObjectName("caeProbeInfo");
    q->addWidget(info);
    auto graph = new Curve;
    graph->setObjectName("caePathPlot");
    q->addWidget(graph);
    auto caption = new QLabel;
    q->addWidget(caption);
    button(modes, "清除", "caeProbeClear",
           [this] { v->probe_clear_->click(); });
    button(modes, "绘制 XY", "caePlot", [=] {
      if (v->result_probe_id_ < 0 ||
          (mode->currentIndex() == 2 && v->result_path_point_ids_.size() < 2)) {
        caption->setText("请先拾取对象，路径至少需要两个节点");
        return;
      }
      bool prev = v->result_history_enabled_;
      v->set_result_history_enabled(true);
      auto plot = v->plot_snapshot();
      v->set_result_history_enabled(prev);
      auto series = plot["series"].toList().value(0).toMap();
      QList<QPointF> pts;
      for (auto p : series["points"].toList()) {
        auto pair = p.toList();
        if (pair.size() == 2)
          pts << QPointF(pair.first().toDouble(), pair.last().toDouble());
      }
      graph->set(pts);
      graph->setProperty("samples", pts.size());
      caption->setText(
          QString("%1  ·  %2  ·  %3 点")
              .arg(plot["x_label"].toString(), plot["y_label"].toString())
              .arg(pts.size()));
    });
    auto ticker = new QTimer(query);
    connect(ticker, &QTimer::timeout, query, [=] {
      if (query->isVisible() && info->text() != v->probe_info_->text()) {
        info->setText(v->probe_info_->text());
        graph->set({});
        caption->clear();
      }
    });
    ticker->start(120);
    connect(tabs, &QTabWidget::currentChanged, box,
            [=](int i) { v->probe_enable_->setChecked(i == 1); });
    auto buttons = line(l);
    button(buttons, "工况对比…", "caeCompare", [this] { compareJobs(); });
    if (!odb.isEmpty())
      button(buttons, "关闭", "caeBack", [this] { close(); });
    else
      button(buttons, "返回作业管理器", "caeBack", [=] {
        close();
        w->module_tabs_->setCurrentIndex(10);
        manager("Jobs", name);
      });
    show();
  }
  void route(QString k, QString name, bool createNew) {
    if (k == "Interactions" && !name.isEmpty() && !row(k, name) &&
        row("Constraints", name))
      k = "Constraints";
    if (k == "Outputs")
      k = row("history", name) ? "history" : "field";
    if (createNew)
      create(k);
    else if (name.isEmpty())
      manager(k);
    else if (k == "Jobs")
      monitor(name);
    else
      editor(k, name);
  }
  QStringList kinds(int tab) const {
    switch (tab) {
    case 6:
      return {"Steps", "field", "history"};
    case 7:
      return {"Interactions", "InteractionProperties", "Constraints"};
    case 8:
      return {"Loads", "BC", "Functions"};
    case 10:
      return {"Jobs"};
    default:
      return {};
    }
  }
  bool allowSwitch() {
    if (w->active_sketch_doc_ || !running.isEmpty() || !remotes.isEmpty() ||
        !scheduled.isEmpty() || w->active_job_item_ ||
        w->active_ui_context_.mesh_running ||
        w->transaction_manager_.inTransaction() || w->floating_property_form_) {
      notice("请先完成当前编辑、网格操作或作业");
      return false;
    }
    return true;
  }
  bool switchModel(QString name, bool removeOld = false,
                   const QString &resultFile = {}) {
    if (!allowSwitch() || !w->inactive_models_.contains(name))
      return false;
    if (!removeOld && panes->activatePinned(name, resultFile))
      return w->active_model_name_ == name;
    auto next = w->inactive_models_.value(name);
    next.inactive_models = w->inactive_models_;
    next.inactive_models.remove(name);
    if (!removeOld)
      next.inactive_models.insert(w->active_model_name_, w->capture_model());
    close();
    current.clear();
    const bool applied =
        w->apply_model(w->project_path_, std::move(next), true);
    // A model switch within the Load module keeps its existing toolbar.
    stepSelector();
    return applied;
  }
  void modelChanged() {
    w->set_project_dirty(true);
    w->refresh_work_context();
    w->refresh_part_tree();
  }
  ProjectData modelSnapshot(const QString &name) const {
    return name == w->active_model_name_ ? w->capture_model()
                                         : w->inactive_models_.value(name);
  }
  // Model attributes belong to the model, not the active solver profile.
  std::function<bool(Data &)> attributeForm(QVBoxLayout *l,
                                            const Data &initial) {
    auto f = new QFormLayout;
    l->addLayout(f);
    auto type = choice(f, "模型类型", "modelType", {"Standard & Explicit"});
    type->setEnabled(false);
    auto description =
        new QPlainTextEdit(initial.value("description").toString());
    description->setMaximumHeight(74);
    description->setObjectName("modelDescription");
    f->addRow("模型说明", description);
    auto constants = new QGroupBox("物理常数");
    l->addWidget(constants);
    auto form = new QFormLayout(constants);
    QMap<QString, QLineEdit *> fields;
    auto add = [&](QString name, QString title) {
      auto field = edit(form, title, name, initial.value(name).toString());
      field->setPlaceholderText("未指定");
      fields.insert(name, field);
    };
    add("absolute_zero", "绝对零度");
    add("stefan_boltzmann", "斯忒藩–玻尔兹曼常数");
    add("gas_constant", "通用气体常数");
    return [=](Data &values) {
      values = initial;
      values.insert("description", description->toPlainText().trimmed());
      for (auto it = fields.cbegin(); it != fields.cend(); ++it) {
        auto text = it.value()->text().trimmed();
        if (text.isEmpty()) {
          values.remove(it.key());
          continue;
        }
        bool ok = false;
        double value = text.toDouble(&ok);
        if (!ok || !qIsFinite(value) ||
            (it.key() != "absolute_zero" && value <= 0)) {
          notice("请输入有限数值，辐射常数和气体常数必须为正");
          it.value()->setFocus();
          it.value()->selectAll();
          return false;
        }
        values.insert(it.key(), value);
      }
      return true;
    };
  }
  void copyObjects() {
    if (!allowSwitch())
      return;
    auto names = w->database_models();
    if (names.size() < 2)
      return notice("请先创建另一个模型");
    auto l = window("复制对象", 488);
    auto f = new QFormLayout;
    l->addLayout(f);
    auto from = choice(f, "从模型", "copyFrom", names, w->active_model_name_);
    auto tree = new QTreeWidget;
    tree->setObjectName("copyTree");
    tree->setHeaderHidden(true);
    tree->setMaximumHeight(200);
    l->addWidget(tree);
    auto bottom = new QFormLayout;
    l->addLayout(bottom);
    auto to = choice(bottom, "复制到", "copyTo", {});
    auto prefix = edit(bottom, "新名称前缀", "copyPrefix", "");
    prefix->setPlaceholderText("可选，关联对象一同改名");
    auto actions = line(l);
    auto ok = new QPushButton("确定");
    ok->setObjectName("copyObjectsOK");
    actions->addWidget(ok);
    button(actions, "取消", "caeCancel", [this] { close(); });
    auto plan = [=] {
      CaeModelTransfer transfer;
      QSet<QString> keys;
      for (QTreeWidgetItemIterator it(tree); *it; ++it)
        if ((*it)->parent() && (*it)->checkState(0) == Qt::Checked)
          keys.insert((*it)->data(0, Qt::UserRole).toString());
      QString pre = prefix->text().trimmed();
      if (!QRegularExpression("^[\\p{L}\\p{N}_-]{0,40}$").match(pre).hasMatch())
        transfer.error = "前缀限文字、数字、下划线和连字符";
      else if (keys.empty())
        transfer.error = "展开类别并勾选需要复制的对象";
      else if (from->currentText() == to->currentText() ||
               to->currentText().isEmpty())
        transfer.error = "请选择另一目标模型";
      else
        transfer.plan(modelSnapshot(from->currentText()),
                      modelSnapshot(to->currentText()), keys, pre);
      return transfer;
    };
    auto preview = [=] {
      auto batch = plan();
      ok->setEnabled(batch.error.isEmpty() && !batch.edits.isEmpty());
      QString msg = batch.error;
      if (msg.isEmpty())
        msg = QString("将复制 %1 项").arg(batch.edits.size());
      if (!batch.dependencies.isEmpty())
        msg += " · 依赖 " + batch.dependencies.join("、");
      status->setToolTip(msg);
      notice(msg.left(130));
    };
    auto fill = [=] {
      QSignalBlocker block(tree), guard(to);
      to->clear();
      for (auto name : names)
        if (name != from->currentText())
          to->addItem(name);
      tree->clear();
      auto data = modelSnapshot(from->currentText());
      const QList<QPair<QString, QString>> kinds = {
          {"Parts", "部件"},    {"Assembly", "实例"}, {"Materials", "材料"},
          {"Sections", "截面"}, {"Sketches", "草图"}, {"Functions", "幅值"}};
      for (auto k : kinds) {
        auto category = new Row(tree, {k.second});
        category->setFlags(category->flags() | Qt::ItemIsAutoTristate |
                           Qt::ItemIsUserCheckable);
        category->setCheckState(0, Qt::Unchecked);
        for (const auto &entry : std::as_const(data.model_entries)) {
          if (entry.kind != k.first)
            continue;
          auto item = new Row(category, {entry.name});
          item->setData(0, Qt::UserRole, CaeModelTransfer::key(entry));
          item->setCheckState(0, Qt::Unchecked);
        }
        category->setDisabled(!category->childCount());
      }
      preview();
    };
    connect(from, &QComboBox::currentIndexChanged, box, fill);
    connect(to, &QComboBox::currentIndexChanged, box, preview);
    connect(tree, &QTreeWidget::itemChanged, box, preview);
    connect(prefix, &QLineEdit::textChanged, box, preview);
    connect(ok, &QPushButton::clicked, box, [=] {
      if (!allowSwitch() || session != w->model_session_.session_id())
        return;
      auto batch = plan();
      if (!batch.error.isEmpty() || batch.edits.empty())
        return preview();
      auto target = to->currentText();
      auto snapshot = modelSnapshot(target);
      auto path = w->project_path_;
      if (path.isEmpty()) {
        if (!w->unsaved_models_)
          w->unsaved_models_ = std::make_unique<QTemporaryDir>();
        if (!w->unsaved_models_->isValid())
          return notice("无法建立临时模型目录");
        path = w->unsaved_models_->filePath("unsaved.gmp.yaml");
      }
      auto dir = project_case_work_dir(
          ProjectStore::workspace_path(path, snapshot.workspace_id));
      auto cleanup = qScopeGuard([&] { batch.discard(); });
      if (!batch.stage(dir))
        return notice(batch.error);
      if (target == w->active_model_name_) {
        if (!applyEdits(batch.edits))
          return;
      } else {
        core::ProjectDocument doc;
        QString error;
        if (!ProjectStore::make_document(snapshot, &doc, &error))
          return notice(error);
        core::TransactionManager tx;
        ModelSession destination;
        destination.reset(snapshot.native_workflow,
                          snapshot.native_workflow.isEmpty());
        auto result = destination.apply(doc, tx, batch.edits, ModelValidator{},
                                        ModelSession::Draft);
        if (!result.ok)
          return notice(result.error);
        ProjectStore::capture_document(doc, &snapshot);
        snapshot.native_workflow = destination.metadata();
        w->inactive_models_.insert(target, snapshot);
      }
      cleanup.dismiss();
      close();
      modelChanged();
      notice(QString("已复制 %1 项到 %2").arg(batch.edits.size()).arg(target));
    });
    fill();
    show();
  }
  void resolveReferences() {
    if (!allowSwitch())
      return;
    auto l = window("修复模型引用", 474);
    auto f = new QFormLayout;
    l->addLayout(f);
    auto source = choice(f, "待关联对象", "referenceSource", {});
    auto target = choice(f, "候选对象", "referenceTarget", {});
    const QMap<QString, QString> types = {{"part", "Parts"},
                                          {"sketch", "Sketches"},
                                          {"feature", "Features"},
                                          {"parent_feature", "Features"}};
    auto locate = [this](QString uid) -> Row * {
      return w->model_tree_adapter_->item_for_id(core::ObjectId(uid));
    };
    for (auto kind : {"Features", "Parts", "Assembly"})
      for (auto r : rows(kind))
        for (auto key : types.keys()) {
          auto name = data(r).value("unresolved_" + key).toString();
          if (!name.isEmpty())
            source->addItem(r->text(0) + " · " + key + " → " + name,
                            QStringList{id(r), key});
        }
    if (auto currentItem = w->model_tree_->currentItem())
      for (int i = 0; i < source->count(); ++i)
        if (source->itemData(i).toStringList().value(0) == id(currentItem)) {
          source->setCurrentIndex(i);
          break;
        }
    auto actions = line(l);
    auto find = button(actions, "定位", "referenceLocate", [=] {
      if (auto r = locate(target->currentData().toString())) {
        QScopedValueRollback<bool> guard(changing, true);
        w->model_tree_->setCurrentItem(r);
        for (QTreeWidgetItemIterator it(w->part_tree_); *it; ++it)
          if ((*it)->data(0, Qt::UserRole).toString() == id(r)) {
            w->part_tree_->setCurrentItem(*it);
            w->part_tree_->scrollToItem(*it);
            break;
          }
        notice("已定位 " + r->text(0) + " · 尚未修改引用");
      }
    });
    auto confirm = button(actions, "确定", "referenceBind", [=] {
      if (!allowSwitch())
        return;
      auto ref = source->currentData().toStringList();
      Row *object = locate(ref.value(0)),
          *chosen = locate(target->currentData().toString());
      auto key = ref.value(1);
      if (!object || !chosen || object == chosen ||
          !data(object).contains("unresolved_" + key))
        return notice("候选已失效，请重新打开");
      auto p = data(object);
      p.remove("unresolved_" + key);
      p.remove("candidates_" + key);
      p.insert(key, chosen->text(0));
      ModelEdit update;
      update.action = ModelEdit::Replace;
      update.id = core::ObjectId(id(object));
      update.name = object->text(0);
      update.params = p;
      if (!applyEdits({update}))
        return;
      close();
      modelChanged();
      notice("已重新关联，请复核后续特征");
    });
    button(actions, "取消", "caeCancel", [this] { close(); });
    auto enable = [=] {
      bool available = target->currentIndex() >= 0;
      find->setEnabled(available);
      confirm->setEnabled(available);
    };
    auto fill = [=] {
      target->clear();
      auto ref = source->currentData().toStringList();
      auto key = ref.value(1);
      if (ref.empty()) {
        notice("当前模型没有待关联引用");
        enable();
        return;
      }
      auto p = data(locate(ref.first()));
      auto candidates = p.value("candidates_" + key)
                            .toString()
                            .split(',', Qt::SkipEmptyParts);
      for (auto r : rows(types.value(key))) {
        if (id(r) == ref.first() ||
            (!candidates.empty() && !candidates.contains(id(r))))
          continue;
        target->addItem(r->text(0) + "   ·   " + id(r).left(8), id(r));
      }
      target->setCurrentIndex(-1);
      target->setPlaceholderText("请手动选择，不自动匹配");
      notice(candidates.isEmpty()
                 ? "旧库未保存候选编号，请从同类对象中选择"
                 : "先选候选并定位，再点确定。取消保留待关联状态。");
      enable();
    };
    connect(source, &QComboBox::currentIndexChanged, box, fill);
    connect(target, &QComboBox::currentIndexChanged, box, enable);
    fill();
    show();
  }
  enum class ModelAction { Create, Copy, Rename, Delete, Attributes };
  void editModel(ModelAction action, QString source, bool fromManager) {
    if (!allowSwitch())
      return;
    const auto names = w->database_models();
    if (!names.contains(source))
      return;
    const bool active = source == w->active_model_name_;
    const auto done = [this, fromManager] {
      if (fromManager)
        models();
      else
        close();
    };
    if (action == ModelAction::Delete) {
      if (names.size() == 1) {
        notice("模型库至少需要保留一个模型");
        return;
      }
      if (QMessageBox::question(
              box ? box.data() : static_cast<QWidget *>(w), "删除模型",
              QString("删除模型“%1”及其作业记录？").arg(source),
              QMessageBox::Yes | QMessageBox::No,
              QMessageBox::No) != QMessageBox::Yes)
        return;
      if (active) {
        if (!switchModel(w->inactive_models_.firstKey(), true))
          return;
      } else {
        w->inactive_models_.remove(source);
        modelChanged();
      }
      panes->rename(source, {});
      done();
      return;
    }
    const bool attributes = action == ModelAction::Attributes;
    const bool copying = action == ModelAction::Copy;
    const bool renaming = action == ModelAction::Rename;
    auto l = window(copying    ? "复制模型"
                    : renaming ? "重命名模型"
                               : "编辑模型属性");
    auto form = new QFormLayout;
    l->addLayout(form);
    if (copying || renaming)
      form->addRow(copying ? "源模型" : "原名称", new QLabel(source));
    int index = 1;
    while (names.contains("Model-" + QString::number(index)))
      ++index;
    auto field =
        edit(form, renaming || copying ? "新名称" : "名称", "modelName",
             renaming ? source : "Model-" + QString::number(index));
    std::function<bool(Data &)> read;
    if (attributes || action == ModelAction::Create) {
      field->setEnabled(!attributes);
      if (attributes)
        field->setText(source);
      read = attributeForm(
          l, attributes ? modelSnapshot(source).model_attributes : Data{});
    }
    notice(read       ? "说明与常数保存到模型库。求解输入仍由当前应用档案定义。"
           : copying  ? "仅复制模型定义，作业和结果保留在源模型。"
           : renaming ? "修改模型名称，保留模型数据。"
                      : "在当前模型库中新建模型。");
    auto buttons = line(l);
    button(buttons, "确定", "caeOK", [=] {
      if (!allowSwitch())
        return;
      Data attrs;
      if (read && !read(attrs))
        return;
      if (attributes) {
        if (active)
          w->model_attributes_ = attrs;
        else
          w->inactive_models_[source].model_attributes = attrs;
        modelChanged();
        return done();
      }
      auto name = field->text().trimmed();
      if (!QRegularExpression("^[\\p{L}\\p{N}_-]{1,64}$")
               .match(name)
               .hasMatch()) {
        notice("名称限文字、数字、下划线和连字符");
        return;
      }
      if (renaming && name == source)
        return done();
      if (w->database_models().contains(name, Qt::CaseInsensitive)) {
        notice("模型名称已存在，请重新输入");
        field->selectAll();
        field->setFocus();
        return;
      }
      if (renaming) {
        if (active)
          w->active_model_name_ = name;
        else {
          auto data = w->inactive_models_.take(source);
          data.model_name = name;
          w->inactive_models_.insert(name, data);
        }
        panes->rename(source, name);
        modelChanged();
      } else {
        ProjectData data;
        if (copying) {
          data =
              active ? w->capture_model() : w->inactive_models_.value(source);
        } else {
          data.model_attributes = attrs;
          data.application_profile = w->application_profile_;
          data.unit_contract = w->unit_contract_;
          data.model_roots = w->capture_model().model_roots;
        }
        QString path = w->project_path_;
        if (path.isEmpty()) {
          if (!w->unsaved_models_)
            w->unsaved_models_ = std::make_unique<QTemporaryDir>();
          if (!w->unsaved_models_->isValid())
            return notice("无法建立临时模型目录");
          path = w->unsaved_models_->filePath("unsaved.gmp.yaml");
        }
        QString error;
        if (!ProjectStore::copy_definition(&data, path, &error))
          return notice(error);
        data.model_name = name;
        w->inactive_models_.insert(name, data);
        if (!switchModel(name)) {
          w->inactive_models_.remove(name);
          return;
        }
      }
      done();
    })->setDefault(true);
    button(buttons, "取消", "caeCancel", done);
    show();
    field->setFocus();
    field->selectAll();
  }
  void models() {
    auto l = window("模型管理器", 525);
    grid(l, {"名称", "状态", "作业"});
    for (const auto &name : w->database_models()) {
      bool active = name == w->active_model_name_;
      int jobs = active ? rows("Jobs").size() : 0;
      if (!active) {
        const auto &entries =
            w->inactive_models_.constFind(name)->model_entries;
        for (const auto &e : entries)
          if (e.kind == "Jobs")
            ++jobs;
      }
      append({name, active ? "当前" : "", QString::number(jobs)});
      if (active)
        table->selectRow(table->rowCount() - 1);
    }
    auto controls = line(l);
    auto selected = [this] {
      auto item = table->item(table->currentRow(), 0);
      return item ? item->text() : QString();
    };
    button(controls, "创建…", "createModel", [=] {
      editModel(ModelAction::Create, w->active_model_name_, true);
    });
    button(controls, "复制…", "copyModel",
           [=] { editModel(ModelAction::Copy, selected(), true); });
    button(controls, "重命名…", "renameModel",
           [=] { editModel(ModelAction::Rename, selected(), true); });
    button(controls, "编辑属性…", "modelAttributes",
           [=] { editModel(ModelAction::Attributes, selected(), true); });
    button(controls, "删除…", "deleteModel", [=] {
      editModel(ModelAction::Delete, selected(), true);
    })->setEnabled(table->rowCount() > 1);
    auto actions = line(l);
    button(actions, "设为当前", "switchModel", [=] {
      if (selected() == w->active_model_name_)
        close();
      else
        switchModel(selected());
    });
    button(actions, "复制对象…", "copyObjects", [this] {
      copyObjects();
    })->setEnabled(table->rowCount() > 1);
    button(actions, "修复引用…", "repairReferences",
           [this] { resolveReferences(); });
    button(actions, "工况对比…", "modelCompare", [this] { compareJobs(); });
    button(actions, "关闭", "caeClose", [this] { close(); });
    notice("当前模型库 · " + (w->project_path_.isEmpty()
                                  ? QString("未命名")
                                  : QFileInfo(w->project_path_).fileName()));
    show();
  }
  void editKeywords(const QString &name) {
    if (name != w->active_model_name_ && !switchModel(name))
      return;
    if (!allowSwitch())
      return;
    if (rows("Mesh").empty())
      return notice("请先生成或导入网格，再编辑关键字");
    QMap<QString, Data> materials;
    QMap<QString, QString> identity;
    for (auto r : rows("Materials")) {
      auto behavior = data(r).value("cae_behavior").toMap();
      if (behavior.value("kind").toInt() != 2)
        continue;
      if (PlasticKeywords::blocks(behavior).isEmpty())
        return notice(r->text(0) + " · 请先修复塑性数据");
      materials.insert(r->text(0), behavior);
      identity.insert(r->text(0), id(r));
    }
    if (materials.empty())
      return notice(
          "请先定义塑性材料。当前支持编辑塑性、循环硬化和应变率关键字");
    auto l = window("关键字编辑器 · " + name, 790);
    auto editor = new PlasticKeywordEditor(materials, status);
    l->addWidget(editor);
    auto actions = line(l);
    actions->addStretch();
    button(actions, "确定", "keywordOk", [=] {
      if (name != w->active_model_name_)
        return notice("模型已切换，请重新打开");
      QMap<QString, Data> live, changes;
      for (auto r : rows("Materials")) {
        const auto key = r->text(0);
        const auto behavior = data(r).value("cae_behavior").toMap();
        if (identity.value(key) == id(r) && materials.contains(key) &&
            behavior.value("kind").toInt() == 2)
          live.insert(key, behavior);
      }
      auto why = editor->changes(live, changes);
      if (!why.isEmpty())
        return notice(why);
      QList<ModelEdit> edits;
      for (auto it = changes.cbegin(); it != changes.cend(); ++it) {
        auto r = row("Materials", it.key());
        if (!r || id(r) != identity.value(it.key()) ||
            data(r).value("cae_behavior").toMap() != live.value(it.key()))
          return notice("材料已变更，请重新打开");
        ModelEdit change;
        change.action = ModelEdit::Patch;
        change.id = core::ObjectId(id(r));
        change.kind = "Materials";
        change.params["cae_behavior"] = it.value();
        edits.append(change);
      }
      if (!edits.empty() && !applyEdits(edits))
        return;
      close();
      if (!edits.empty())
        modelChanged();
    });
    button(actions, "取消", "keywordCancel", [this] { close(); });
    // Return in the buffer spin box navigates without accepting the dialog.
    for (auto b : box->findChildren<QPushButton *>())
      b->setAutoDefault(false);
    show(true);
  }
  void modelMenu() {
    auto menu = w->findChild<QMenu *>("modelMenu");
    if (!menu)
      return;
    auto before = menu->actions().first();
    auto create = new QAction("创建…", menu);
    connect(create, &QAction::triggered, this, [this] {
      editModel(ModelAction::Create, w->active_model_name_, false);
    });
    menu->insertAction(before, create);
    auto submenu = [=](QString label, ModelAction action) {
      auto sub = new QMenu(label, menu);
      menu->insertMenu(before, sub);
      connect(sub, &QMenu::aboutToShow, this, [=] {
        sub->clear();
        for (auto name : w->database_models())
          sub->addAction(name, this, [=] { editModel(action, name, false); })
              ->setEnabled(action != ModelAction::Delete ||
                           w->database_models().size() > 1);
      });
    };
    submenu("编辑属性", ModelAction::Attributes);
    auto keywords = new QMenu("编辑关键字", menu);
    keywords->setObjectName("modelKeywords");
    menu->insertMenu(before, keywords);
    connect(keywords, &QMenu::aboutToShow, this, [=] {
      keywords->clear();
      for (const auto &name : w->database_models())
        keywords->addAction(name, this, [=] { editKeywords(name); });
    });
    auto transfer = new QAction("复制对象…", menu);
    transfer->setObjectName("modelCopyObjects");
    connect(transfer, &QAction::triggered, this, [this] { copyObjects(); });
    menu->insertAction(before, transfer);
    auto repair = new QAction("修复引用…", menu);
    repair->setObjectName("modelRepairReferences");
    connect(repair, &QAction::triggered, this, [this] { resolveReferences(); });
    menu->insertAction(before, repair);
    submenu("复制模型", ModelAction::Copy);
    submenu("重命名", ModelAction::Rename);
    submenu("删除", ModelAction::Delete);
    auto manager = new QAction("管理器…", menu);
    manager->setObjectName("modelManagerAction");
    connect(manager, &QAction::triggered, this, [this] { models(); });
    menu->insertAction(before, manager);
    menu->insertSeparator(before);
  }
  struct ResultSource {
    QString model, name;
    Data params;
    QString csv() const {
      auto file = params.value("csv").toString();
      if (file.isEmpty() && !params.value("exodus").toString().isEmpty()) {
        QFileInfo e(params.value("exodus").toString());
        file = e.absoluteDir().filePath(e.completeBaseName() + ".csv");
      }
      return file;
    }
    QString label() const { return model + " / " + name; }
    QJsonObject contract() const {
      return QJsonDocument::fromJson(params.value("units").toByteArray())
          .object();
    }
    QString unit(QString field) const {
      return history::unit(contract(), field);
    }
  };
  QList<ResultSource> sources() const {
    QList<ResultSource> list;
    for (const auto &cached : std::as_const(panes->odbFiles))
      list.append({w->active_model_name_,
                   cached->params.value("display_name").toString(),
                   cached->params});
    for (auto item : rows("Jobs"))
      if (data(item)["status"] == "Completed")
        list.append({w->active_model_name_, item->text(0), data(item)});
    for (auto m = w->inactive_models_.cbegin(); m != w->inactive_models_.cend();
         ++m)
      for (auto &e : m->model_entries)
        if (e.kind == "Jobs" && e.params.value("status") == "Completed")
          list.append({m.key(), e.name, e.params});
    std::stable_partition(list.begin(), list.end(), [](const auto &src) {
      return !src.params.value("archived").toBool();
    });
    return list;
  }
  void compareJobs() {
    auto l = window("工况对比", 600);
    auto f = new QFormLayout;
    l->addLayout(f);
    QStringList labels, paths;
    QList<ResultSource> cases;
    for (auto src : sources()) {
      auto requests = history::additionalOutputs(src.params);
      if (requests.isEmpty())
        requests.insert(QFileInfo(src.csv()).fileName(), src.csv());
      for (auto it = requests.cbegin(); it != requests.cend(); ++it) {
        if (!QFileInfo(it.value()).isFile())
          continue;
        labels << src.label() + " · " + it.key();
        paths << it.value();
        src.params["csv"] = it.value();
        cases << src;
      }
    }
    QStringList files;
    for (const auto &src : cases)
      files << src.params.value("exodus").toString();
    box->setProperty("comparisonSources", files);
    f->setVerticalSpacing(4);
    auto addCase = [&](QString suffix, QComboBox *step) {
      auto row = new QHBoxLayout;
      auto source = new QComboBox;
      source->setObjectName("case" + suffix);
      source->addItems(labels);
      step->setObjectName("caseStep" + suffix);
      step->setAccessibleName("分析步 " + suffix);
      step->setToolTip("选择工况 " + suffix + " 的分析步");
      step->hide();
      for (auto combo : {source, step})
        combo->setSizeAdjustPolicy(
            QComboBox::AdjustToMinimumContentsLengthWithIcon);
      row->addWidget(source, 3);
      row->addWidget(step, 2);
      f->addRow("工况 " + suffix, row);
      return source;
    };
    auto stepA = new QComboBox;
    auto stepB = new QComboBox;
    auto a = addCase("A", stepA), b = addCase("B", stepB);
    if (labels.size() > 1)
      b->setCurrentIndex(1);
    auto timeMode = choice(f, "横坐标", "caseClock", {"总时间", "分析步时间"});
    auto field = choice(f, "共同变量", "caseField", {});
    auto unit = edit(f, "A 源单位（核对）", "caseUnit", "");
    auto unitB = edit(f, "B 源单位（核对）", "caseUnitB", "");
    auto output = choice(f, "显示单位", "caseOutput", {});
    auto page = new QSpinBox;
    page->setObjectName("casePage");
    page->setMinimum(1);
    page->setMaximum(1);
    f->addRow("页码（每页 500 点）", page);
    grid(l, {"时间", "A", "B", "B − A"})->setFixedHeight(165);
    auto actions = line(l);
    auto compare = button(actions, "比较相同时间点", "compareNow", [=] {
      table->setRowCount(0);
      if (unit->text().trimmed().isEmpty() || field->currentIndex() < 0 ||
          a->currentIndex() == b->currentIndex()) {
        notice("请选择不同工况的共有变量并核对源单位");
        return;
      }
      auto first = cases[a->currentIndex()], second = cases[b->currentIndex()];
      auto key = field->currentText();
      auto u = first.unit(key), v = second.unit(key);
      auto source = unit->text().trimmed(), other = unitB->text().trimmed();
      auto timeA = first.contract()["time"].toString(),
           timeB = second.contract()["time"].toString();
      auto sa = history::timeScale(timeA), sb = history::timeScale(timeB);
      if ((!sa || !sb) && (timeA != timeB || first.model != second.model)) {
        notice("缺少可换算的时间单位，已停止对比");
        return;
      }
      if (first.model != second.model && (u.isEmpty() || v.isEmpty())) {
        notice("缺少跨模型单位，已停止对比");
        return;
      }
      const bool local = timeMode->currentIndex() == 1;
      if (local && (stepA->currentIndex() < 1 || stepB->currentIndex() < 1)) {
        notice("按分析步时间比较时，请分别选择两个作业的分析步");
        return;
      }
      auto window = [&](QComboBox *step, double factor) {
        auto obj = step->currentData().toJsonObject();
        return history::TimeWindow{obj["begin"].toDouble(),
                                   obj["end"].toDouble(), factor, local};
      };
      auto wa = window(stepA, 1.), wb = window(stepB, sa ? sb / sa : 1.);
      if (other.isEmpty() || (!u.isEmpty() && source != u) ||
          (!v.isEmpty() && other != v)) {
        notice("源单位与作业声明不符，请分别核对 A 和 B");
        return;
      }
      auto dest = output->currentText();
      if (dest.isEmpty())
        dest = source;
      auto transform = [&](QString declared, QString from, double &scale,
                           double &offset) {
        scale = 1;
        offset = 0;
        if (dest == from)
          return true;
        if (declared.isEmpty())
          return false;
        history::Unit a{}, b{};
        for (auto x : history::compatible(from)) {
          if (x.name == from)
            a = x;
          if (x.name == dest)
            b = x;
        }
        if (!a.scale || !b.scale)
          return false;
        scale = a.scale / b.scale;
        offset = (a.offset - b.offset) / b.scale;
        return true;
      };
      double factor, offset, factorB, offsetB;
      if (!transform(u, source, factor, offset) ||
          !transform(v, other, factorB, offsetB)) {
        notice("不兼容或未知的单位，无法换算");
        return;
      }
      const auto selectedPage = page->value();
      auto pathA = first.csv(), pathB = second.csv();
      auto fmt = [](double val) { return QString::number(val, 'g', 10); };
      auto label = dest.isEmpty() ? source : dest;
      auto timeLabel = QString(local ? "分析步时间" : "总时间") +
                       (timeA.isEmpty() ? QString() : " (" + timeA + ")");
      table->setHorizontalHeaderLabels({timeLabel, "A (" + label + ")",
                                        "B (" + label + ")",
                                        "B − A (" + label + ")"});
      int count = 0;
      CaeProgress task;
      QList<QStringList> rows;
      auto scan = [&] {
        history::Reader x(pathA, key), y(pathB, key);
        while (!task.stop && (x.valid || y.valid)) {
          if (x.valid && !wa.contains(x.point.x())) {
            x.next();
            continue;
          }
          if (y.valid && !wb.contains(y.point.x())) {
            y.next();
            continue;
          }
          auto tx = wa.time(x.point.x()), ty = wb.time(y.point.x());
          if (!std::isfinite(tx) || !std::isfinite(ty)) {
            task.error = "时间换算溢出";
            return;
          }
          bool same =
              tx == ty ||
              ((local || wb.scale != 1.) &&
               std::abs(tx - ty) <= 8 * std::numeric_limits<double>::epsilon() *
                                        std::max(std::abs(tx), std::abs(ty)));
          if (!y.valid || (x.valid && !same && tx < ty)) {
            x.next();
            continue;
          }
          if (!x.valid || !same) {
            y.next();
            continue;
          }
          double av = x.point.y() * factor + offset,
                 bv = y.point.y() * factorB + offsetB;
          if (!std::isfinite(av) || !std::isfinite(bv) ||
              !std::isfinite(bv - av)) {
            task.error = "换算溢出";
            return;
          }
          if (count / 500 == selectedPage - 1)
            rows.append(QStringList{fmt(tx), fmt(av), fmt(bv), fmt(bv - av)});
          ++count;
          x.next();
          y.next();
        }
        task.error = !x.error.isEmpty() ? x.error : y.error;
      };
      if (QFileInfo(pathA).size() + QFileInfo(pathB).size() >= 1024 * 1024) {
        if (!task.run(box, "读取时程", key, scan)) {
          notice(task.stop ? "已取消比较，未写入部分结果" : task.error);
          return;
        }
      } else
        scan();
      if (!task.error.isEmpty()) {
        notice(task.error);
        return;
      }
      for (const auto &row : rows)
        append(row);
      QSignalBlocker guard(page);
      page->setMaximum(qMax(1, (count + 499) / 500));
      notice(QString("%1 · %2 → %3 · %4 个共同时间点 · 第 %5 / %6 页 · 不插值")
                 .arg(field->currentText(), source + " / " + other, label)
                 .arg(count)
                 .arg(page->value())
                 .arg(page->maximum()));
    });
    connect(page, &QSpinBox::valueChanged, box, [=] { compare->click(); });
    connect(output, &QComboBox::currentIndexChanged, box,
            [=] { table->setRowCount(0); });
    auto invalidate = [=]() {
      table->setRowCount(0);
      QSignalBlocker guard(page);
      page->setMaximum(1);
    };
    for (auto selector : {stepA, stepB, timeMode})
      connect(selector, &QComboBox::currentIndexChanged, box, invalidate);
    auto reset = [=] {
      table->setRowCount(0);
      unit->clear();
      field->clear();
      if (paths.size() < 2) {
        notice("当前模型库需有至少两个带 CSV 的已完成作业");
        compare->setEnabled(false);
        return;
      }
      auto populate = [&](QComboBox *step, const ResultSource &src) {
        step->clear();
        step->addItem("全部");
        double last = 0;
        auto intervals = QJsonDocument::fromJson(
                             src.params.value("step_times").toByteArray())
                             .array();
        for (auto item : intervals) {
          auto obj = item.toObject();
          double start = obj["begin"].toDouble(-1), end = obj["end"].toDouble();
          auto name = obj["name"].toString();
          if (name.isEmpty() || start != last || !(end > start)) {
            while (step->count() > 1)
              step->removeItem(1);
            break;
          }
          step->addItem(QString("%1  [%2, %3] %4")
                            .arg(name, QString::number(start),
                                 QString::number(end),
                                 src.contract()["time"].toString()),
                        obj);
          last = end;
        }
        step->setVisible(step->count() > 1);
      };
      populate(stepA, cases[a->currentIndex()]);
      populate(stepB, cases[b->currentIndex()]);
      timeMode->setCurrentIndex(0);
      f->setRowVisible(timeMode, stepA->count() > 1 && stepB->count() > 1);
      auto headers = [&](QComboBox *c) {
        auto path = paths[c->currentIndex()];
        c->setToolTip(path);
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
          return QStringList{};
        return QString::fromUtf8(file.readLine()).trimmed().split(',').mid(1);
      };
      auto first = headers(a), second = headers(b);
      for (auto key : first)
        if (second.contains(key))
          field->addItem(key);
      notice("同库工况 · 悬停查看 CSV 来源。按各自声明换算到共同单位后比较。");
    };
    for (auto combo : {a, b})
      connect(combo, &QComboBox::currentIndexChanged, box, reset);
    connect(field, &QComboBox::currentIndexChanged, box, [=] {
      table->setRowCount(0);
      unit->clear();
      unitB->clear();
      output->clear();
      if (field->currentIndex() < 0)
        return;
      auto src = cases[a->currentIndex()].unit(field->currentText());
      auto other = cases[b->currentIndex()].unit(field->currentText());
      unit->setText(src);
      unitB->setText(other);
      if (src.isEmpty() || other.isEmpty())
        return;
      for (auto u : history::compatible(src))
        output->addItem(u.name);
      output->setCurrentText(src);
    });
    for (auto editor : {unit, unitB})
      connect(editor, &QLineEdit::textChanged, box, [=] {
        table->setRowCount(0);
        QSignalBlocker guard(page);
        page->setMaximum(1);
        notice("实际单位由输入模型确定，比较前请核对");
      });
    button(actions, "关闭", "caeClose", [this] { close(); });
    reset();
    show();
    box->move(w->mapToGlobal(
        QPoint(13, qBound(24, w->height() - box->height() - 24, 99))));
  }

  QString recordSession;
  QJsonArray recorded;
  QHash<QString, QString> recordAliases;
  QStringList skipped;
  void captureMacro(const QList<ModelEdit> &edits,
                    const QJsonObject &writable) {
    if (recordSession != w->model_session_.session_id())
      return;
    for (const auto &e : edits) {
      if (recorded.size() > 64)
        return;
      const auto allowed = writable[e.kind].toArray();
      if (allowed.empty() || e.parent != core::ObjectId::root(e.kind) ||
          (e.kind == "Parts" && e.action != ModelEdit::Patch) ||
          e.action == ModelEdit::MoveStep ||
          e.action == ModelEdit::ConvertPair || e.action == ModelEdit::RestoreAssembly) {
        if (skipped.size() < 6)
          skipped << e.name;
        continue;
      }
      QJsonObject op;
      auto key = e.id.toString();
      if (e.action == ModelEdit::Create) {
        auto alias = QString("new_%1").arg(recorded.size());
        recordAliases[key] = alias;
        op = {{"op", "create"},
              {"alias", alias},
              {"kind", e.kind},
              {"name", e.name}};
      } else {
        if (recordAliases.contains(key))
          op["target_alias"] = recordAliases[key];
        else
          op["object_id"] = key;
        if (e.action == ModelEdit::Rename) {
          op["op"] = "rename";
          op["name"] = e.name;
        } else
          op["op"] = e.action == ModelEdit::Remove ? "delete" : "update";
      }
      if (e.action == ModelEdit::Create || e.action == ModelEdit::Patch) {
        QJsonObject fields;
        for (const auto &field : allowed) {
          auto k = field.toString();
          auto val = QJsonValue::fromVariant(e.params.value(k));
          if (val.isBool() || val.isDouble() || val.isString())
            fields.insert(k, val);
        }
        if (fields.empty() && e.action == ModelEdit::Patch) {
          if (skipped.size() < 6)
            skipped << e.name;
          continue;
        }
        op["set"] = fields;
      }
      recorded.append(op);
    }
  }
  QPointer<QDialog> recordingBanner;
  QString recordingName;
  QAction *stopRecording = nullptr;
  QAction *closeOdb = nullptr;
  QDir macroDir() const {
    auto path = w->property("profileDirectory").toString();
    if (path.isEmpty())
      path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(path + "/macros");
  }
  void macroManager(QString note = {}) {
    auto l = window("宏管理器", 500);
    box->setProperty("helpTopic", 12);
    auto files = new QListWidget;
    files->setObjectName("macroFiles");
    l->addWidget(files);
    files->setSelectionMode(QAbstractItemView::ExtendedSelection);
    auto reload = [=] {
      const auto previous = files->currentItem() ? files->currentItem()->text()
                                                 : recordingName + ".json";
      files->clear();
      files->addItems(macroDir().entryList(
          {"*.json"}, QDir::Files | QDir::NoSymLinks, QDir::Name));
      const auto matches = files->findItems(previous, Qt::MatchExactly);
      if (!matches.empty())
        files->setCurrentItem(matches.first());
      else
        files->setCurrentRow(0);
    };
    auto actions = line(l);
    auto create = button(actions, "创建…", "macroCreate", [this] {
      auto l = window("创建宏");
      auto f = new QFormLayout;
      l->addLayout(f);
      int number = 1;
      while (macroDir().exists(QString("Macro-%1.json").arg(number)))
        ++number;
      auto name = edit(f, "名称", "macroName", QString("Macro-%1").arg(number));
      auto actions = line(l);
      auto startButton = button(actions, "继续…", "macroContinue", [=] {
        auto n = name->text().trimmed();
        if (!QRegularExpression("^[A-Za-z0-9_-]{1,64}$").match(n).hasMatch() ||
            macroDir().exists(n + ".json")) {
          notice("请用字母、数字、下划线或短横线指定新名称");
          return;
        }
        auto state = w->native_model_rpc("cae_session_get", {});
        auto start = w->native_model_rpc("cae_model_read", state);
        if (!start["ok"].toBool()) {
          notice("无法读取模型");
          return;
        }
        recorded = {};
        recordAliases.clear();
        skipped.clear();
        recordSession = state["session_id"].toString();
        w->model_session_.on_committed =
            [this, fields = state["writable_fields"].toObject()](
                const QList<ModelEdit> &edits) { captureMacro(edits, fields); };
        recordingName = n;
        stopRecording->setVisible(true);
        close();
        auto banner = new QDialog(w, Qt::Tool | Qt::CustomizeWindowHint |
                                         Qt::WindowTitleHint);
        recordingBanner = banner;
        banner->setWindowTitle("正在录制宏");
        auto row = new QHBoxLayout(banner);
        row->addWidget(new QLabel("●  " + n));
        auto stop = new QPushButton("停止录制");
        stop->setObjectName("macroFinish");
        row->addWidget(stop);
        connect(stop, &QPushButton::clicked, this, [this] { finishMacro(); });
        connect(banner, &QDialog::rejected, this, [this] { finishMacro(); });
        banner->adjustSize();
        banner->move(w->mapToGlobal(
            QPoint(qMax(0, w->width() - banner->width() - 25), 110)));
        banner->show();
      });
      startButton->setDefault(true);
      button(actions, "取消", "macroCancel", [this] { macroManager(); });
      notice("请输入新的宏名称，不能覆盖已有宏。");
      show();
      name->setFocus();
      name->selectAll();
    });
    auto run = button(actions, "运行…", "macroRun", [=] {
      const auto selected = files->selectedItems();
      if (selected.size() != 1)
        return;
      QFile in(macroDir().filePath(selected.first()->text()));
      if (!in.open(QIODevice::ReadOnly) || in.size() > 256 * 1024) {
        notice("无法读取宏，请重新加载");
        return;
      }
      replay(QString::fromUtf8(in.readAll()));
    });
    auto remove = button(actions, "删除…", "macroDelete", [=] {
      QStringList names;
      for (auto item : files->selectedItems())
        names << item->text();
      if (names.empty() ||
          QMessageBox::question(box, "删除宏",
                                "删除后无法恢复。确定删除以下宏？\n" +
                                    names.join("\n"),
                                QMessageBox::Ok | QMessageBox::Cancel,
                                QMessageBox::Cancel) != QMessageBox::Ok)
        return;
      QStringList failed;
      for (const auto &n : names)
        if (!macroDir().remove(n))
          failed << n;
      reload();
      notice(failed.empty() ? QString("已删除 %1 个宏").arg(names.size())
                            : "删除失败 · " + failed.join("、"));
    });
    auto refresh = button(actions, "重新加载", "macroReload", reload);
    auto sync = [=] {
      bool idle = recordSession.isEmpty();
      auto count = files->selectedItems().size();
      create->setEnabled(idle);
      refresh->setEnabled(idle);
      run->setEnabled(idle && count == 1);
      remove->setEnabled(idle && count > 0);
    };
    connect(files, &QListWidget::itemSelectionChanged, box, sync);
    reload();
    sync();
    if (!recordSession.isEmpty())
      note = "正在录制 " + recordingName + "，请先停止录制";
    button(actions, "关闭", "caeClose", [this] { close(); });
    notice(note.isEmpty() ? "按顺序记录同一模型的创建、更新、重命名和删除。按“"
                            "文件 → 停止录制”保存 "
                            "JSON。仅包含 MCP 可写字段，已有对象按原 ID 回放。"
                          : note);
    show();
  }
  void finishMacro() {
    if (recordSession.isEmpty())
      return;
    if (recordingBanner) {
      recordingBanner->hide();
      recordingBanner->deleteLater();
      recordingBanner = nullptr;
    }
    w->model_session_.on_committed = {};
    stopRecording->setVisible(false);
    w->statusBar()->clearMessage();
    const bool changed = recordSession != w->model_session_.session_id();
    recordSession.clear();
    auto ops = recorded;
    auto ignored = skipped;
    recorded = {};
    recordAliases.clear();
    skipped.clear();
    if (changed) {
      macroManager("模型会话已切换，未保存跨模型录制");
      return;
    }
    auto bytes = QJsonDocument(ops).toJson();
    if (ops.isEmpty() || ops.size() > 64 || bytes.size() > 256 * 1024) {
      macroManager("没有可记录的对象操作，或超过 64 条 / 256 KiB 限制");
      return;
    }
    auto folder = macroDir();
    QFile file(folder.filePath(recordingName + ".json"));
    if (!folder.mkpath(".") ||
        !file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
      macroManager("未保存宏，请检查文件名或目录权限");
      return;
    }
    if (file.write(bytes) != bytes.size() || !file.flush()) {
      file.remove();
      macroManager("宏文件写入失败");
      return;
    }
    file.close();
    macroManager(
        QString("已记录 %1 个操作 · %2").arg(ops.size()).arg(recordingName) +
        (ignored.isEmpty() ? "" : " · 未记录 " + ignored.join("、")));
  }

  void replay(QString initial = {}) {
    auto l = window("运行脚本", 610);
    box->setProperty("helpTopic", 12);
    auto script = new QPlainTextEdit;
    script->setObjectName("caeScript");
    script->setFixedHeight(226);
    script->setPlaceholderText(
        "粘贴 cae_model_apply 的 operations 数组，或打开本地 JSON 文件");
    l->addWidget(script);
    auto history = new QPlainTextEdit;
    history->setObjectName("scriptHistory");
    history->setReadOnly(true);
    history->setFixedHeight(72);
    l->addWidget(history);
    auto actions = line(l);
    button(actions, "打开…", "openScript", [=] {
      auto loc = QFileDialog::getOpenFileName(box, "打开建模脚本", {},
                                              "JSON (*.json)");
      if (loc.isEmpty())
        return;
      QFile in(loc);
      if (!in.open(QIODevice::ReadOnly) || in.size() > 256 * 1024) {
        notice("请选择不超过 256 KiB 的 JSON 文件");
        return;
      }
      script->setPlainText(QString::fromUtf8(in.readAll()));
    });
    auto run = new QPushButton("执行");
    run->setObjectName("runScript");
    run->setEnabled(false);
    auto checked = std::make_shared<QJsonObject>();
    connect(script, &QPlainTextEdit::textChanged, box, [=] {
      run->setEnabled(false);
      *checked = QJsonObject{};
      notice("内容已变更，请先检查");
    });
    button(actions, "检查", "checkScript", [=] {
      run->setEnabled(false);
      *checked = QJsonObject{};
      QJsonParseError error;
      auto doc =
          QJsonDocument::fromJson(script->toPlainText().toUtf8(), &error);
      if (!doc.isArray() || doc.array().isEmpty() || doc.array().size() > 64) {
        notice("需要 1～64 条操作组成的 JSON 数组");
        return;
      }
      if (script->toPlainText().toUtf8().size() > 256 * 1024) {
        notice("脚本超过 256 KiB");
        return;
      }
      auto ops = doc.array();
      for (int i = 0; i < ops.size(); ++i) {
        auto op = ops.at(i).toObject();
        auto action = op["op"].toString();
        if (!QStringList{"create", "update", "rename", "delete"}.contains(
                action)) {
          notice(
              QString("第 %1 项 · 未支持的操作，请修改后重新检查").arg(i + 1));
          return;
        }
        if (action == "create" && op["alias"].toString().isEmpty()) {
          op["alias"] = QString("new_%1").arg(i);
          ops[i] = op;
        }
      }
      auto state = w->native_model_rpc("cae_session_get", {});
      if (!state["write_enabled"].toBool()) {
        notice("MCP 只读 · 需在工具菜单允许当前会话写入后再检查");
        return;
      }
      QJsonObject request{{"session_id", state["session_id"]},
                          {"project_uuid", state["project_uuid"]},
                          {"expected_revision", state["model_revision"]},
                          {"request_id", QUuid::createUuid().toString()},
                          {"dry_run", true},
                          {"operations", ops}};
      auto result = w->native_model_rpc("cae_model_apply", request);
      if (!result["ok"].toBool()) {
        auto reason = result["code"].toString() + " · " +
                      result["field"].toString() + " " +
                      result["error"].toString();
        notice("预检未通过 · " + reason + " · 请修正后重试");
        history->appendPlainText("未写入 · " + reason);
        return;
      }
      *checked = request;
      run->setEnabled(true);
      notice(QString("检查通过 · 将执行 %1 项操作 · 版本 %2 · 尚未写入")
                 .arg(doc.array().size())
                 .arg(state["model_revision"].toInteger()));
    });
    actions->addWidget(run);
    auto undo = new QPushButton("撤销本次执行");
    undo->setObjectName("undoScript");
    undo->setEnabled(false);
    actions->addWidget(undo);
    auto inverse = std::make_shared<QJsonObject>();
    connect(undo, &QPushButton::clicked, box, [=] {
      QScopedValueRollback<bool> guard(changing, true);
      auto result = w->native_model_rpc("cae_model_apply", *inverse);
      if (!result["ok"].toBool()) {
        notice("撤销未执行 · " + result["code"].toString());
        return;
      }
      undo->setEnabled(false);
      run->setEnabled(false);
      *checked = {};
      history->appendPlainText("已撤销本次执行");
      notice("已撤销执行 · 已失效的派生输入仍需重新生成");
    });
    connect(run, &QPushButton::clicked, box, [=] {
      run->setEnabled(false);
      if (checked->isEmpty())
        return;
      auto request = *checked;
      *checked = QJsonObject{};
      request["request_id"] =
          QUuid::createUuid().toString(QUuid::WithoutBraces);
      request["dry_run"] = false;
      const auto before = w->collect_model_entries();
      QScopedValueRollback<bool> guard(changing, true);
      auto result = w->native_model_rpc("cae_model_apply", request);
      if (!result["ok"].toBool()) {
        notice(result["code"].toString() + " · 请重新检查");
        return;
      }
      // Reconstruct scalar edits from the pre-commit document. Objects created
      // and deleted within this transaction never need a compensating edit.
      QJsonArray reverse;
      bool reversible = true;
      auto ops = request["operations"].toArray();
      QSet<QString> discarded;
      for (const auto &item : ops) {
        const auto op = item.toObject();
        if (op["op"] == "delete")
          discarded.insert(op["target_alias"].toString());
      }
      for (const auto &item : ops) {
        const auto op = item.toObject();
        if (op["op"] == "create") {
          auto alias = op["alias"].toString();
          if (discarded.contains(alias))
            continue;
          auto key = result["aliases"].toObject()[alias].toString();
          if (key.isEmpty()) {
            reversible = false;
            break;
          }
          reverse.prepend(QJsonObject{{"op", "delete"}, {"object_id", key}});
          continue;
        }
        if (op.contains("target_alias"))
          continue;
        const auto id = op["object_id"].toString();
        auto old = std::find_if(before.cbegin(), before.cend(),
                                [&](const auto &e) { return e.id == id; });
        if (old == before.cend() || op["op"] == "delete") {
          reversible = false;
          break;
        }
        if (op["op"] == "rename") {
          reverse.prepend(QJsonObject{
              {"op", "rename"}, {"object_id", id}, {"name", old->name}});
        } else {
          QJsonObject restore;
          for (const auto &field : op["set"].toObject().keys()) {
            auto value = QJsonValue::fromVariant(old->params.value(field));
            if (!value.isString() && !value.isDouble() && !value.isBool()) {
              reversible = false;
              break;
            }
            restore[field] = value;
          }
          reverse.prepend(QJsonObject{
              {"op", "update"}, {"object_id", id}, {"set", restore}});
        }
      }
      *inverse = request;
      (*inverse)["operations"] = reverse;
      (*inverse)["request_id"] = QUuid::createUuid().toString();
      (*inverse)["expected_revision"] = result["model_revision"];
      undo->setEnabled(reversible && !reverse.empty());
      auto text = QString("成功 · %1 项变更 · 版本 %2")
                      .arg(result["changed"].toArray().size())
                      .arg(result["model_revision"].toInteger());
      history->appendPlainText(text + " · " + request["request_id"].toString());
      for (auto id : result["changed"].toArray())
        history->appendPlainText(id.toString());
      notice(text);
      qInfo().noquote() << text;
    });
    button(actions, "关闭", "caeClose", [this] { close(); });
    script->setPlainText(initial);
    notice("MCP JSON · "
           "创建、更新、重命名和删除。整批检查后提交，可撤销创建和已有标量修改"
           "，删除既有对象不可撤销。");
    show();
  }

  // Exercise the distributed stdio server and its loopback bridge. Never
  // grant write access or start a listener on behalf of the user.
  void testMcp() {
    const auto port = w->mcp_bridge_port();
    if (!w->action_mcp_bridge_->isChecked() || !port) {
      notice("请在工具菜单启用 MCP Live Bridge，再运行只读自测");
      return;
    }
    const auto expected = w->native_model_rpc("cae_session_get", {});
    QPointer<QPushButton> start = box->findChild<QPushButton *>("mcpTest");
    auto process = new QProcess(box);
    start->setEnabled(false);
    notice("正在检查 MCP 握手、工具列表和当前工程…");
    auto finish = [this, process, start](QString message) {
      if (start && box && start->window() == box) {
        start->setEnabled(true);
        notice(message);
      }
      process->deleteLater();
    };
    connect(process, &QProcess::errorOccurred, process,
            [=](QProcess::ProcessError error) {
              if (error == QProcess::FailedToStart)
                finish("无法启动同目录的 gmp_mcp，请检查程序和运行库");
            });
    QTimer::singleShot(15000, process, [=] {
      if (process->state() != QProcess::NotRunning) {
        process->setProperty("timedOut", true);
        process->kill();
      }
    });
    auto send = [process](int id, QString method, QJsonObject params) {
      QJsonObject req{
          {"jsonrpc", "2.0"}, {"method", method}, {"params", params}};
      if (id)
        req.insert("id", id);
      process->write(QJsonDocument(req).toJson(QJsonDocument::Compact) + '\n');
    };
    connect(process, &QProcess::started, process, [=] {
      send(
          1, "initialize",
          {{"protocolVersion", "2025-03-26"},
           {"capabilities", QJsonObject{}},
           {"clientInfo", QJsonObject{{"name", "GMP-ISE"}, {"version", "1"}}}});
    });
    connect(
        process, &QProcess::readyReadStandardOutput, process,
        [=, next = 1]() mutable {
          while (process->canReadLine()) {
            const auto reply =
                QJsonDocument::fromJson(process->readLine()).object();
            const auto result = reply["result"].toObject();
            auto fail = [process](QString cause) {
              process->setProperty("failure", cause);
              process->closeWriteChannel();
            };
            if (reply["jsonrpc"] != "2.0" || reply["id"].toInt() != next ||
                result.isEmpty())
              return fail("MCP 响应格式或序号错误");
            switch (next++) {
            case 1:
              if (result["protocolVersion"] != "2025-03-26" ||
                  !result["capabilities"].toObject().contains("tools"))
                return fail("MCP 握手失败");
              send(0, "notifications/initialized", {});
              send(2, "tools/list", {});
              break;
            case 2: {
              QStringList names;
              for (auto tool : result["tools"].toArray())
                names << tool.toObject()["name"].toString();
              for (auto required : expected["capabilities"].toArray())
                if (!names.contains(required.toString()))
                  return fail("MCP 缺少工具 " + required.toString());
              send(3, "tools/call",
                   {{"name", "cae_session_get"}, {"arguments", QJsonObject{}}});
              break;
            }
            case 3:
            case 4: {
              auto text = result["content"]
                              .toArray()
                              .at(0)
                              .toObject()["text"]
                              .toString();
              auto data = QJsonDocument::fromJson(text.toUtf8()).object();
              if (result["isError"].toBool() || !data["ok"].toBool())
                return fail("MCP 读取失败，请检查本机桥接和令牌");
              for (auto field : {"session_id", "project_uuid", "model_revision",
                                 "write_enabled", "model_name"})
                if (data[field] != expected[field])
                  return fail("工程、版本或权限已变化，请重新自测");
              if (next == 4) {
                QJsonObject args{{"session_id", data["session_id"]},
                                 {"project_uuid", data["project_uuid"]}};
                send(4, "tools/call",
                     {{"name", "cae_model_read"}, {"arguments", args}});
              } else {
                process->setProperty("objects", data["objects"].toArray());
                if (!data["objects"].isArray())
                  return fail("MCP 未返回对象列表");
                process->closeWriteChannel();
              }
              break;
            }
            default:
              return fail("MCP 返回了多余的响应");
            }
          }
        });
    connect(process, &QProcess::finished, process,
            [=](int code, QProcess::ExitStatus exit) {
              if (process->property("timedOut").toBool())
                return finish("MCP 自测超时，请检查桥接后重试");
              if (process->property("failure").isValid())
                return finish(process->property("failure").toString());
              if (code || exit != QProcess::NormalExit ||
                  !process->property("objects").isValid())
                return finish("MCP 进程异常退出，请检查程序和运行库");
              if (!start || !box || start->window() != box)
                return;
              auto local = w->native_model_rpc("cae_model_read", expected);
              if (!local["ok"].toBool() ||
                  local["model_revision"] != expected["model_revision"] ||
                  local["write_enabled"] != expected["write_enabled"] ||
                  local["objects"].toArray() !=
                      process->property("objects").toJsonArray())
                return finish("MCP 与当前工程不一致，请重新自测");
              finish(QString("MCP 只读自测通过 · 握手、工具清单、会话和 %1 "
                             "个对象一致 · 版本 %2")
                         .arg(local["objects"].toArray().size())
                         .arg(local["model_revision"].toInteger()));
            });
    QString exe = QCoreApplication::applicationDirPath() + "/gmp_mcp";
#ifdef Q_OS_WIN
    exe += ".exe";
#endif
    process->start(exe, {"--stdio", "--gui-bridge",
                         QString("http://127.0.0.1:%1").arg(port)});
  }

  const QStringList transferFilters = {
      "Sketch (*.yaml *.yml)", "BREP (*.brep)", "STEP (*.step *.stp)",
      "IGES (*.iges *.igs)", "Abaqus Input File (*.inp)"};
  void importModel() {
    if (!allowSwitch())
      return;
    close();
    auto dialog = new QFileDialog(w, "导入模型");
    dialog->setObjectName("modelFileDialog");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setOption(QFileDialog::DontUseNativeDialog);
    dialog->setNameFilter(transferFilters.last());
    dialog->setFileMode(QFileDialog::ExistingFile);
    const auto origin = w->model_session_.session_id();
    connect(dialog, &QFileDialog::accepted, this, [=] {
      if (dialog->selectedFiles().isEmpty() ||
          origin != w->model_session_.session_id() || !allowSwitch())
        return;
      QFileInfo file(dialog->selectedFiles().first());
      auto source = std::make_shared<CaeInterchange>();
      CaeProgress task;
      if (!task.run(w, "导入模型", file.fileName(), [&] {
            source->convert(file.absoluteFilePath(), 4, false, 1, task, false,
                            false, true);
          })) {
        notice(task.stop ? "已取消导入，原模型未改变"
                         : "导入模型失败 · " + task.error);
        return;
      }
      if (origin != w->model_session_.session_id())
        return;
      auto l = window("导入模型", 545);
      auto f = new QFormLayout;
      l->addLayout(f);
      auto name = edit(f, "模型名称", "inpModelName", file.completeBaseName());
      auto modulus = choice(f, "源应力单位（含模量）", "inpModelE",
                            {"请选择", "Pa", "MPa", "GPa"});
      auto rho = choice(f, "源密度单位", "inpModelRho",
                        {"请选择", "kg/m³", "t/mm³", "g/cm³"});
      const auto &props = source->properties;
      f->setRowVisible(modulus, props.available());
      f->setRowVisible(rho, props.hasDensity);
      auto summary = new QPlainTextEdit;
      summary->setObjectName("inpModelReport");
      summary->setReadOnly(true);
      summary->setFixedHeight(110);
      QStringList lines{QString("%1 · %2 个节点 · %3 个体单元 · %4 个未指派")
                            .arg(file.fileName())
                            .arg(source->manifest.node_count)
                            .arg(source->manifest.element_count)
                            .arg(source->assignment.unassigned)};
      if (!source->shellTypeData.isEmpty()) {
        const auto label = source->manifest.mesh_dim == 3
                               ? QString("%1 个体单元").arg(source->manifest.element_count)
                               : QString("体单元");
        lines[0].replace(label, source->surfaceLabel + " · " + source->manifest.element_type);
      }
      for (int i = 0; i < props.sections.size(); ++i) {
        const auto &section = props.sections[i];
        lines << section.category() +
                     QString("截面 %1 → %2 · %3")
                         .arg(
                             section.set,
                             section.composite
                                 ? shell_plies::materials(section.stack())
                                       .join(" / ")
                                 : props.materials.value(section.material).name,
                             source->assignment.sectionGroups[i].join("、")) +
                     QString(" · 第 %1 行 · %2")
                         .arg(section.sourceLine)
                         .arg(section.label);
        if (!section.elementField.isEmpty()) {
          const auto &field = section.elementValues;
          lines.last() += QString(" · 单元分布 %1 · 默认 %2 · 覆盖 %3 个单元")
                              .arg(field.value("name").toString())
                              .arg(field.value("default").toDouble())
                              .arg(field.value("overrides").toMap().size());
        }
        if (section.nodal) {
          double lo = std::numeric_limits<double>::max(), hi = 0;
          for (const auto &t : section.nodalValues) {
            lo = qMin(lo, t.toDouble());
            hi = qMax(hi, t.toDouble());
          }
          lines.last() += QString(" · 节点厚度 %1～%2（%3 个节点）")
                              .arg(lo)
                              .arg(hi)
                              .arg(section.nodalValues.size());
        }
        if (section.thickness > 0 &&
            (!section.distributed() || section.composite))
          lines.last() += QString(section.distributed() ? " · 铺层基准厚度 %1"
                                                        : " · 厚度 %1")
                              .arg(section.thickness, 0, 'g', 15);
        if (section.composite)
          lines.last() +=
              QString(" · %1 层%2 · %3")
                  .arg(section.plies.size() * (section.symmetric ? 2 : 1))
                  .arg(section.symmetric ? "（对称）" : "",
                       section.preintegrated ? "分析前积分"
                       : section.gauss       ? "高斯"
                                             : "辛普森");
        if (section.preintegrated) {
          if (!section.composite)
            lines.last() += " · 分析前积分";
          lines.last() += " · " + shell_plies::idealLabel(section.idealization);
        }
        if (!section.orientation.isEmpty())
          lines.last() += " · 铺层方向 " +
                          section.orientation.value("name").toString() + " · " +
                          shell_plies::systemLabel(
                              section.orientation.value("system").toString());
        for (const auto &row : section.plies) {
          const auto ply = row.toMap();
          if (ply.contains("orientation")) {
            auto frame = ply.value("orientation").toMap();
            lines.last() +=
                QString(" · 层 %1 方向 %2（轴 %3，%4°）")
                    .arg(ply.value("name").toString(),
                         shell_plies::frameName(ply))
                    .arg(frame.value("normal_axis").toInt())
                    .arg(ply.value("angle").toDouble()) +
                " · " +
                shell_plies::systemLabel(frame.value("system").toString());
          }
          if (ply.contains("element_angle")) {
            const auto field = ply.value("element_angle").toMap();
            lines.last() += QString(" · 层 %1 旋转角场 %2（默认 %3°）")
                                .arg(ply.value("name").toString(),
                                     field.value("name").toString())
                                .arg(field.value("default").toDouble());
          }
          if (ply.contains("element_thickness")) {
            const auto field = ply.value("element_thickness").toMap();
            lines.last() += QString(" · 层 %1 厚度场 %2（默认 %3）")
                                .arg(ply.value("name").toString(),
                                     field.value("name").toString())
                                .arg(field.value("default").toDouble());
          }
        }
        if (section.points)
          lines.last() += QString(" · %1 %2 点")
                              .arg(section.gauss ? "高斯" : "辛普森")
                              .arg(section.points);
      }
      if (source->assignment.overlapElements)
        lines << QString("截面重叠 · %1 "
                         "个单元。最后一条指派生效，提交前请在截面指派管理器中"
                         "处理黄色重叠区域。")
                     .arg(source->assignment.overlapElements);
      lines << props.plasticSummary();
      auto ignored = source->losses;
      for (const auto &section : props.sections)
        if (section.nodal)
          ignored.removeAll("*NODALTHICKNESS");
      shell_plies::Frames usedFrames;
      for (const auto &s : props.sections)
        if (s.composite)
          shell_plies::collectFrames(s.stack(), usedFrames);
      if (!usedFrames.empty() && usedFrames.size() == props.orientations.size())
        ignored.removeAll("*ORIENTATION");
      QSet<QString> usedFields;
      for (const auto &s : props.sections) {
        if (!s.elementField.isEmpty())
          usedFields.insert(s.elementField);
        for (const auto &row : s.plies) {
          for (bool angle : {false, true}) {
            auto field = element_thickness::key(row.toMap(), angle);
            if (!field.isEmpty())
              usedFields.insert(field);
          }
        }
      }
      if (!usedFields.empty() &&
          usedFields.size() == props.scalarFields.size()) {
        ignored.removeAll("*DISTRIBUTIONTABLE");
        ignored.removeAll("*DISTRIBUTION");
      }
      ignored.removeAll("*PLASTIC");
      ignored.removeAll("*CYCLICHARDENING");
      ignored.removeAll("*RATEDEPENDENT");
      for (auto key : {"*MATERIAL", "*ELASTIC", "*DENSITY", "*SOLIDSECTION",
                       "*SHELLSECTION", "*SHELLGENERALSECTION",
                       "*MEMBRANESECTION", "*ASSEMBLY（展开为独立网格）"})
        ignored.removeAll(key);
      const auto &analysis = source->analysis;
      if (!analysis.warning.isEmpty())
        lines << analysis.warning;
      else {
        if (!analysis.steps.empty()) {
          for (auto key : {"*STEP", "*STATIC", "*ENDSTEP"})
            ignored.removeAll(key);
          for (const auto &step : analysis.steps)
            lines << QString("%1 · 静力，通用 · 周期 %2 · 初始增量 %3")
                         .arg(step.name,
                              step.params.value("end_time").toString(),
                              step.params.value("dt").toString());
        }
        if (!analysis.forces.empty() || !analysis.resetForces.empty()) {
          ignored.removeAll("*CLOAD");
          lines << QString("%1 "
                           "个节点集中力。节点集内每个节点施加"
                           "相同的分量。请核对力和长度单位。")
                       .arg(source->nodalLoads.size());
          lines << source->forceSummary;
          if (std::any_of(analysis.forces.cbegin(), analysis.forces.cend(),
                          [](const auto &f) { return f.ramp; }))
            lines << "集中力 · "
                     "线性斜坡从前一步实际终值加载到目标，传递时保持终值。";
        }
        if (analysis.steps.size() > 1 &&
            (!source->nodalLoads.empty() || analysis.switchedBoundaries()))
          lines << "已启用连续求解和按步切换，生成输入前请核对各步增量控制。";
        if (std::any_of(analysis.restraints.cbegin(),
                        analysis.restraints.cend(),
                        [](const auto &bc) { return bc.ramp; }))
          lines << "位移 · "
                   "线性斜坡，从前一步终值过渡到本步目标。未修改时保持终值，回"
                   "零仍约束该方向。";
        if (!analysis.amplitudes.empty()) {
          ignored.removeAll("*AMPLITUDE");
          lines << "相对幅值 · "
                   "位移沿用网格长度单位。默认线性加载转为表格，修改步周期后请"
                   "同步核对时间。";
          for (const auto &amp : analysis.amplitudes) {
            auto label = QString("%1 · %2 · %3 个时间点")
                             .arg(amp.name, amp.total ? "总时间" : "分析步时间")
                             .arg(amp.times.size());
            if (!amp.analytic.kind.isEmpty()) {
              label = amp.name +
                      (amp.total ? " · 总时间 · " : " · 分析步时间 · ") +
                      AnalyticAmplitude::title(amp.analytic.kind);
              if (amp.analytic.kind == "PERIODIC")
                label += QString(" · %1 阶").arg(amp.analytic.values.first());
              label +=
                  QString(" · 起始 %1").arg(amp.analytic.values[2], 0, 'g', 16);
            }
            if (amp.smoothStep)
              label += " · 平滑阶跃";
            if (amp.interval > 0)
              label += QString(" · 等间隔 %1 · 起始 %2")
                           .arg(amp.interval, 0, 'g', 16)
                           .arg(amp.times.first());
            if (amp.smooth >= 0)
              label += QString(" · 平滑 %1（静力步不用）").arg(amp.smooth);
            lines << label;
          }
        }
        if (!analysis.restraints.empty())
          ignored.removeAll("*BOUNDARY");
        for (const auto &bc : analysis.restraints)
          lines << (bc.step < 0 ? QString("Initial")
                                : analysis.steps.at(bc.step).name) +
                       " · " +
                       QString("节点集 %1 · %2 个节点 · U%3～U%4 %5")
                           .arg(bc.set)
                           .arg(source->manifest.group(bc.set).element_count)
                           .arg(bc.first)
                           .arg(bc.last)
                           .arg(
                               bc.ramp ? QString("线性斜坡 → %1")
                                             .arg(QString::number(bc.magnitude,
                                                                  'g', 16))
                               : bc.amplitude.isEmpty()
                                   ? QString("固定")
                                   : QString("%1 × %2").arg(
                                         QString::number(bc.magnitude, 'g', 16),
                                         bc.amplitude));
      }
      if (!ignored.empty())
        lines << "未导入 " + ignored.join("、");
      summary->setPlainText(lines.join("\n"));
      l->addWidget(summary);
      notice("将在当前模型库新建模型。实例展开为独立网格，坐标保留原值。请核对"
             "单位及未导入的分析定义。");
      auto actions = line(l);
      auto ok = button(actions, "确定", "inpModelOk", [=] {
        if (!allowSwitch())
          return;
        auto target = name->text().trimmed();
        if (!QRegularExpression("^[\\p{L}\\p{N}_-]{1,64}$")
                 .match(target)
                 .hasMatch() ||
            w->database_models().contains(target, Qt::CaseInsensitive)) {
          name->selectAll();
          name->setFocus();
          return notice("模型重名或名称无效，请使用 1 至 64 "
                        "个文字、数字、下划线或连字符");
        }
        ProjectData model;
        model.model_roots = w->capture_model().model_roots;
        model.application_profile = w->application_profile_;
        model.unit_contract = w->unit_contract_;
        model.mesh_snapshot = source->manifest;
        model.native_workflow = {{"version", 1}};
        auto add = [&](QString kind, QString title, Data params) {
          model.model_entries.append(
              ProjectModelEntry{core::ObjectId::generate().toString(),
                                {},
                                title,
                                kind,
                                "Ready",
                                params});
        };
        auto report = summary->toPlainText();
        if (source->properties.available())
          report += "\n源应力单位 " + modulus->currentText();
        if (source->properties.hasDensity)
          report += " · 源密度单位 " + rho->currentText();
        add("Parts", target,
            {{"type", "OrphanMesh"},
             {"region_dim", source->manifest.mesh_dim},
             {"mesh", source->output},
             {"cell_groups", source->assignment.groups.join(" ")}});
        add("Mesh", target,
            {{"type", "Mesh"},
             {"path", source->output},
             {"source_format", transferFilters.last()},
             {"inp_stress_unit", modulus->currentText()},
             {"inp_density_unit", rho->currentText()},
             {"inp_sets", source->setData},
             {"inp_mesh_hash", source->meshDigest},
             {"transfer_report", report},
             {"inp_original", source->originalDeck},
             {"inp_original_hash",
              QString::fromLatin1(
                  QCryptographicHash::hash(
                      QByteArray::fromBase64(source->originalDeck.toLatin1()),
                      QCryptographicHash::Sha256)
                      .toHex())}});
        if (!source->shellTypeData.isEmpty())
          model.model_entries.last().params["inp_shell_types"] =
              source->shellTypeData;
        const auto &properties = source->properties;
        for (auto it = properties.materials.cbegin();
             it != properties.materials.cend(); ++it) {
          auto params =
              it->parameters(modulus->currentText(), rho->currentText());
          if (params.isEmpty())
            return notice("材料参数换算失败 · " + it->name);
          const auto blocks = source->assignment.materialGroups.value(it.key());
          if (!blocks.empty())
            params["block"] = blocks.join(" ");
          add("Materials", it->name, params);
        }
        for (int i = 0; i < properties.sections.size(); ++i) {
          const auto &s = properties.sections[i];
          add("Sections", s.label,
              s.parameters(properties.materials.value(s.material).name,
                           source->assignment.sectionGroups[i].join(" ")));
        }
        QStringList ids;
        for (const auto &step : source->analysis.steps) {
          auto settings = step.params;
          if (ids.isEmpty() && source->analysis.steps.size() > 1 &&
              (!source->analysis.forces.empty() ||
               !source->analysis.resetForces.empty() ||
               source->analysis.switchedBoundaries())) {
            settings["_cae_join"] = true;
            settings["_cae_switch"] = true;
          }
          add("Steps", step.name, settings);
          ids << model.model_entries.last().id;
        }
        for (const auto &amp : source->analysis.amplitudes)
          add("Functions", amp.name, amp.parameters());
        auto definition = [](const InpAnalysis::Restraint &bc) -> Data {
          if (bc.ramp)
            return {{"type", "DirichletBC"},
                    {"value", QString::number(bc.magnitude, 'g', 16)},
                    {"displacement_ramp", true}};
          if (bc.amplitude.isEmpty())
            return {{"type", "DirichletBC"}, {"value", "0"}};
          return {{"type", "FunctionDirichletBC"},
                  {"function", bc.amplitude},
                  {"amplitude_scale", QString::number(bc.magnitude, 'g', 16)}};
        };
        for (const auto &series : source->boundaryHistories) {
          const auto &bc = source->analysis.restraints.at(series.firstRecord);
          auto boundary = definition(bc);
          boundary["boundary"] = bc.set;
          boundary["_cae_start"] =
              bc.step < 0 ? QString("Initial") : ids.at(bc.step);
          boundary["variable"] =
              QStringList{"disp_x", "disp_y", "disp_z"}[series.axis - 1];
          Data changes;
          for (auto record : series.revisions) {
            const auto &change = source->analysis.restraints.at(record);
            auto patch = definition(change);
            for (auto field :
                 {"value", "function", "amplitude_scale", "displacement_ramp"})
              if (!patch.contains(field))
                patch[field] = QVariant();
            changes[ids.at(change.step)] = patch;
          }
          if (!changes.empty())
            step_view::setChanges(boundary, changes);
          add("BC",
              QString("BC-%1-U%2").arg(series.firstRecord + 1).arg(series.axis),
              boundary);
        }
        int loadIndex = 0;
        for (const auto &load : source->nodalLoads) {
          auto params = load.params;
          if (params.contains("node_set"))
            params["node_mesh_sha256"] = source->meshDigest;
          params["_cae_start"] = ids.at(load.step);
          QVariantMap updates;
          for (auto it = load.changes.cbegin(); it != load.changes.cend(); ++it)
            updates[ids.at(it.key())] = it.value();
          if (!updates.empty())
            step_view::setChanges(params, updates);
          add("Loads", "Force-" + QString::number(++loadIndex), params);
        }
        QString path = w->project_path_;
        if (path.isEmpty()) {
          if (!w->unsaved_models_)
            w->unsaved_models_ = std::make_unique<QTemporaryDir>();
          if (!w->unsaved_models_->isValid())
            return notice("无法创建临时模型目录");
          path = w->unsaved_models_->filePath("unsaved.gmp.yaml");
        }
        QString error;
        if (!ProjectStore::copy_definition(&model, path, &error))
          return notice(error);
        model.model_name = target;
        w->inactive_models_.insert(target, model);
        if (!switchModel(target)) {
          w->inactive_models_.remove(target);
          QFile::remove(model.mesh_snapshot.mesh_path);
          return notice("无法切换至导入模型");
        }
        modelChanged();
        notice(QString("已导入模型 %1 · %2 个%4 · %3 个未指派单元")
                   .arg(target)
                   .arg(properties.sections.size())
                   .arg(source->assignment.unassigned)
                   .arg(properties.description()));
      });
      auto refresh = [=] {
        ok->setEnabled(
            !name->text().trimmed().isEmpty() &&
            (!source->properties.available() || modulus->currentIndex() > 0) &&
            (!source->properties.hasDensity || rho->currentIndex() > 0));
      };
      connect(name, &QLineEdit::textChanged, box, refresh);
      for (auto c : {modulus, rho})
        connect(c, &QComboBox::currentIndexChanged, box, refresh);
      button(actions, "取消", "inpModelCancel", [this] { close(); });
      refresh();
      ok->setDefault(true);
      show();
      name->selectAll();
      name->setFocus();
    });
    dialog->open();
  }
  void importPart() {
    if (w->active_sketch_doc_) {
      notice("请先完成或取消当前草图");
      return;
    }
    close();
    auto dialog = new QFileDialog(w, "导入部件");
    dialog->setObjectName("partFileDialog");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setOption(QFileDialog::DontUseNativeDialog);
    dialog->setNameFilters(transferFilters.mid(1));
    dialog->selectNameFilter(transferFilters[2]);
    dialog->setFileMode(QFileDialog::ExistingFile);
    connect(dialog, &QFileDialog::accepted, this, [=] {
      int k = transferFilters.indexOf(dialog->selectedNameFilter());
      if (k >= 1 && !dialog->selectedFiles().isEmpty())
        exchange(1, k, dialog->selectedFiles().first());
    });
    dialog->open();
  }
  void exchange(int direction = 0, int initial = 0, QString selectedFile = {}) {
    if (w->active_sketch_doc_) {
      notice("请先完成或取消当前草图");
      return;
    }
    auto l = window(direction == 1   ? "导入部件"
                    : direction == 2 ? "导出部件"
                                     : "导入与导出",
                    545);
    box->setProperty("helpTopic", 12);
    auto f = new QFormLayout;
    l->addLayout(f);
    auto format = choice(f, "对象", "exchangeKind",
                         {"草图 · YAML", "部件 · BREP", "部件 · STEP",
                          "部件 · IGES", "独立网格 · Abaqus INP"});
    auto list = choice(f, "导出源", "exchangeSource", names("Sketches"));
    auto path = edit(f, "文件", "exchangePath", "");
    auto original =
        new QCheckBox("导出导入时的 INP 原件（含分析定义，不含后续编辑）");
    original->setObjectName("exportOriginalInp");
    f->addRow(original);
    auto assigned =
        new QCheckBox("包含当前截面和弹性材料（源单位，不含分析步）");
    assigned->setObjectName("exportAssignedInp");
    f->addRow(assigned);
    connect(original, &QCheckBox::toggled, assigned, [=](bool on) {
      if (on)
        assigned->setChecked(false);
    });
    connect(assigned, &QCheckBox::toggled, original, [=](bool on) {
      if (on)
        original->setChecked(false);
    });
    connect(list, &QComboBox::currentTextChanged, box,
            [=](const QString &name) {
              original->setChecked(false);
              assigned->setChecked(false);
              auto source = row("Mesh", name);
              assigned->setEnabled(
                  source && rows("Mesh").size() == 1 &&
                  !data(source)["inp_stress_unit"].toString().isEmpty() &&
                  !rows("Sections").empty());
              original->setEnabled(
                  source &&
                  !data(source).value("inp_original").toString().isEmpty());
            });
    const auto filters = transferFilters;
    auto options = new QTabWidget;
    options->setObjectName("transferOptions");
    l->addWidget(options);
    auto page = [&](QString label) {
      auto tab = new QWidget;
      options->addTab(tab, label);
      return new QFormLayout(tab);
    };
    auto namesPage = page("名称与修复");
    auto nameField = edit(namesPage, "名称", "transferName", "");
    auto repair = new QCheckBox("修复几何并检查有效性");
    repair->setObjectName("transferRepair");
    namesPage->addRow(repair);
    auto attributes = page("部件属性");
    attributes->addRow("建模空间", new QLabel("三维"));
    attributes->addRow("类型", new QLabel("可变形"));
    auto split = choice(namesPage, "多体文件", "transferBodies",
                        {"合并为单个部件", "为每个实体创建独立部件"});
    auto meshOnly = new QCheckBox("仅导入网格与集合，忽略报告中的分析定义");
    meshOnly->setObjectName("transferMeshOnly");
    namesPage->addRow(meshOnly);
    auto elastic = new QCheckBox("同时导入材料与截面定义，忽略其余分析定义");
    elastic->setObjectName("transferElastic");
    namesPage->addRow(elastic);
    auto modulus = choice(namesPage, "源应力单位（含模量）", "transferModulus",
                          {"请选择", "Pa", "MPa", "GPa"});
    auto rho = choice(namesPage, "源密度单位", "transferDensity",
                      {"请选择", "kg/m³", "t/mm³", "g/cm³"});
    namesPage->setRowVisible(elastic, false);
    namesPage->setRowVisible(modulus, false);
    namesPage->setRowVisible(rho, false);
    auto scaling = page("缩放");
    auto multiply = new QCheckBox("所有长度乘以");
    multiply->setObjectName("transferMultiply");
    auto scale = new QDoubleSpinBox;
    scale->setObjectName("transferScale");
    scale->setDecimals(8);
    scale->setRange(.00000001, 1.e8);
    scale->setValue(1);
    scaling->addRow(multiply, scale);
    scale->setEnabled(false);
    connect(multiply, &QCheckBox::toggled, scale, &QWidget::setEnabled);
    auto group = line(l);
    button(group, "浏览…", "exchangeBrowse", [=] {
      if (direction == 2) {
        auto dest =
            QFileDialog::getSaveFileName(box, "导出部件", list->currentText(),
                                         filters.at(format->currentIndex()));
        if (!dest.isEmpty())
          path->setText(dest);
        return;
      }
      auto file = QFileDialog::getOpenFileName(
          box, "导入", {}, filters.at(format->currentIndex()));
      if (!file.isEmpty())
        path->setText(file);
    });
    auto scope = new QLabel;
    scope->setWordWrap(true);
    scope->setTextFormat(Qt::PlainText);
    if (direction == 1) {
      // Imported names and loss reports can be longer than the viewport.
      auto reportView = new QScrollArea;
      reportView->setObjectName("importReportView");
      reportView->setWidgetResizable(true);
      reportView->setFixedHeight(132);
      reportView->setWidget(scope);
      scope->setAlignment(Qt::AlignTop | Qt::AlignLeft);
      scope->setMargin(4);
      l->addWidget(reportView);
    } else
      l->addWidget(scope);
    scope->setObjectName("lossReport");
    connect(path, &QLineEdit::textChanged, box, [=](QString text) {
      nameField->setText(QFileInfo(text).completeBaseName());
    });
    auto explain = [=] {
      int k = format->currentIndex();
      list->clear();
      list->addItems(names(k == 4 ? "Mesh" : k ? "Parts" : "Sketches"));
      f->setRowVisible(list, direction != 1);
      f->setRowVisible(original, k == 4 && direction != 1);
      f->setRowVisible(assigned, k == 4 && direction != 1);
      options->setVisible(direction != 2 && k >= 2);
      repair->setVisible(k != 4);
      namesPage->setRowVisible(split, k != 4);
      namesPage->setRowVisible(meshOnly, k == 4);
      meshOnly->setChecked(false);
      options->setTabVisible(1, k != 4);
      options->setTabVisible(2, k != 4);
      options->setCurrentIndex(0);
      if (direction == 1)
        box->setWindowTitle("从 " + format->currentText().section(" · ", 1) +
                            " 文件创建部件");
      scope->setText(
          k == 4
              ? "支持独立线性与二次壳、M3D 膜或 C3D4、C3D8、C3D10、C3D20 与 MSH 2.2 "
                "ASCII。装配按实例展开并重新编号，保留数字集合。无单位。"
          : k ? "仅传递几何拓扑。CAD 按 mm "
                "交换，请核对工程单位、比例和拓扑变化。"
              : "仅传递二维图元和约束。导入为独立 XY "
                "草图，不含父面或特征关联。");
      path->clear();
      if (!selectedFile.isEmpty() && k == initial)
        path->setText(selectedFile);
    };
    format->setCurrentIndex(initial);
    connect(format, &QComboBox::currentIndexChanged, box, explain);
    explain();
    auto progress = new QProgressBar;
    l->addWidget(progress);
    progress->setRange(0, 100);
    progress->setValue(0);
    auto fields = line(l);
    auto clear = button(fields, "取消导入", "stopImport", [=] {
      exchange(direction, format->currentIndex());
      notice("已取消，模型未改变");
    });
    clear->setEnabled(false);
    auto ok = new QPushButton("确定导入");
    ok->setObjectName("acceptImport");
    ok->setEnabled(false);
    fields->addWidget(ok);
    auto exportFile = button(group, "导出…", "exportFile", [=] {
      int k = format->currentIndex();
      bool part = k != 0;
      auto p = data(row(k == 4 ? "Mesh"
                        : part ? "Parts"
                               : "Sketches",
                        list->currentText()));
      if (p.isEmpty()) {
        notice("请先选择导出源");
        return;
      }
      auto dest = path->text().trimmed();
      if (dest.isEmpty())
        dest = QFileDialog::getSaveFileName(box, "导出", list->currentText(),
                                            filters.at(k));
      if (dest.isEmpty())
        return;
      if (QFileInfo::exists(dest)) {
        notice("文件已存在，请选择新文件名");
        return;
      }
      QElapsedTimer timer;
      timer.start();
      bool saved = false;
      if (k == 4 && original->isChecked()) {
        auto bytes =
            QByteArray::fromBase64(p["inp_original"].toString().toLatin1(),
                                   QByteArray::AbortOnBase64DecodingErrors);
        if (bytes.isEmpty() ||
            QCryptographicHash::hash(bytes, QCryptographicHash::Sha256)
                    .toHex() != p["inp_original_hash"].toByteArray()) {
          notice("原文件缺失或摘要不一致，未导出");
          return;
        }
        QFile file(dest);
        if (file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
          saved = file.write(bytes) == bytes.size() && file.flush();
          if (!saved)
            file.remove();
        }
        if (saved)
          scope->setText("已保存原始 INP，未合并当前网格或分析设置的修改。");
      } else if (k >= 2) {
        CaeInterchange transfer;
        CaeProgress task;
        auto src = p.value(k == 4 ? "path" : "brep").toString();
        transfer.shellTypeData = p["inp_shell_types"].toString();
        transfer.setData = p["inp_sets"].toString();
        transfer.meshDigest = p["inp_mesh_hash"].toString();
        if (k == 4 && assigned->isChecked()) {
          if (rows("Mesh").size() != 1)
            return notice("请选择单一网格模型后再导出指派");
          transfer.stressUnit = p["inp_stress_unit"].toString();
          transfer.densityUnit = p["inp_density_unit"].toString();
          for (auto section : rows("Sections"))
            transfer.currentSections.append(data(section));
          for (auto material : rows("Materials"))
            transfer.currentMaterials.insert(material->text(0), data(material));
          if (transfer.currentSections.isEmpty())
            return notice("无当前截面可导出");
        }
        if (!task.run(box, "导出并回读", list->currentText(),
                      [&] { transfer.convert(src, k, true, 1, task); })) {
          notice(task.stop ? "已取消导出"
                           : task.error + " · 请核对源和目标格式后重试");
          return;
        }
        saved = QFile::copy(transfer.output, dest);
        if (saved)
          scope->setText(transfer.report);
      } else if (part)
        saved = QFile::copy(p["brep"].toString(), dest);
      else {
        auto content = p["data"].toByteArray();
        QFile file(dest);
        if (!content.isEmpty() &&
            file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
          saved = file.write(content) == content.size() && file.flush();
          if (!saved)
            file.remove();
        }
      }
      if (!saved) {
        notice("导出失败，请检查源和目标目录");
        return;
      }
      path->setText(dest);
      progress->setValue(100);
      notice(QString("已导出 %1 · %2 ms")
                 .arg(QFileInfo(dest).fileName())
                 .arg(timer.elapsed()));
    });
    auto inspect = button(group, "读取并预览", "inspectFile", [=] {
      auto file = path->text().trimmed();
      QFileInfo info(file);
      if (!info.isFile() || info.size() <= 0 ||
          (!format->currentIndex() && info.size() > 32 * 1024 * 1024)) {
        notice("请选取非空文件，草图 YAML 限制 32 MiB");
        return;
      }
      auto timer = std::make_shared<QElapsedTimer>();
      timer->start();
      clear->setEnabled(true);
      format->setEnabled(false);
      path->setEnabled(false);
      exportFile->setEnabled(false);
      box->findChild<QPushButton *>("inspectFile")->setEnabled(false);
      box->findChild<QPushButton *>("exchangeBrowse")->setEnabled(false);
      progress->setValue(10);
      notice("读取中 · 可取消");
      QPointer<QDialog> active = box;
      QTimer::singleShot(0, box, [=] {
        if (!active || box != active)
          return;
        Data p;
        QString kind, description;
        auto retry = [&](QString reason) {
          progress->setValue(0);
          path->setEnabled(true);
          exportFile->setEnabled(true);
          format->setEnabled(true);
          box->findChild<QPushButton *>("inspectFile")->setEnabled(true);
          box->findChild<QPushButton *>("exchangeBrowse")->setEnabled(true);
          notice(info.fileName() + " · 导入失败 · " + reason +
                 "。请核对格式或重新导出后重试");
        };
        std::shared_ptr<CaeInterchange> converted;
        int k = format->currentIndex();
        if (k >= 2) {
          converted = std::make_shared<CaeInterchange>();
          CaeProgress task;
          auto factor = multiply->isChecked() ? scale->value() : 1.;
          bool fix = repair->isChecked() && k != 4;
          bool separate = k != 4 && split->currentIndex() == 1;
          if (!task.run(active, "导入并校验", info.fileName(), [&] {
                converted->convert(file, k, false, factor, task, fix, separate);
              })) {
            retry(task.stop ? "已取消读取" : task.error);
            return;
          }
          split->setEnabled(false);
          if (!converted->originalDeck.isEmpty()) {
            p["inp_original"] = converted->originalDeck;
            p["inp_original_hash"] = QString::fromLatin1(
                QCryptographicHash::hash(
                    QByteArray::fromBase64(converted->originalDeck.toLatin1()),
                    QCryptographicHash::Sha256)
                    .toHex());
          }
          if (!converted->shellTypeData.isEmpty())
            p["inp_shell_types"] = converted->shellTypeData;
          if (!converted->setData.isEmpty() ||
              !converted->shellTypeData.isEmpty()) {
            p["inp_sets"] = converted->setData;
            p["inp_mesh_hash"] = converted->meshDigest;
          }
          multiply->setEnabled(false);
          scale->setEnabled(false);
          repair->setEnabled(false);
          kind = k == 4 ? "Mesh" : "Parts";
          p["type"] = k == 4 ? "Mesh" : "Part";
          p["transfer_report"] = converted->report;
          p["source_format"] = format->currentText();
          scope->setText(converted->report);
          description = format->currentText();
        } else if (format->currentIndex()) {
          CaeGeometry geometry;
          CaeProgress task;
          bool parsed = task.run(active, "读取 BREP", info.fileName(),
                                 [&] { geometry.read(file, task, false); });
          if (!active || box != active)
            return;
          if (!parsed) {
            retry(task.error);
            if (task.stop)
              notice("已取消读取 · 模型未改变，可以重新选取文件");
            return;
          }
          int faces = geometry.faces;
          kind = "Parts";
          description = QString("%1 个面").arg(faces);
          p = {{"type", "Part"}, {"brep", info.absoluteFilePath()}};
        } else {
          QFile source(file);
          if (!source.open(QIODevice::ReadOnly)) {
            retry("文件读取失败");
            return;
          }
          auto bytes = source.readAll();
          SketchDocument doc;
          QString error;
          if (!doc.from_yaml_string(QString::fromUtf8(bytes), &error) ||
              doc.entity_count() == 0) {
            retry("无有效草图图元 · " + error);
            return;
          }
          if (doc.to_yaml_string().trimmed() !=
              QString::fromUtf8(bytes).trimmed()) {
            retry("草图字段无法无损往返，导入已阻止，请使用本机导出的 YAML");
            return;
          }
          description = QString("%1 个图元，%2 条约束")
                            .arg(doc.entity_count())
                            .arg(doc.constraints().size());
          p = {{"type", "Sketch2D"},
               {"plane", "XY"},
               {"data", doc.to_yaml_string()}};
          kind = "Sketches";
        }
        notice(QString("%1 · 校验 %2 ms · 确认后加入模型")
                   .arg(description)
                   .arg(timer->elapsed()));
        progress->setValue(80);
        if (converted && !converted->losses.isEmpty()) {
          meshOnly->setChecked(false);
          notice("包含未传递的定义，请查看报告并确认仅导入网格");
          if (converted->properties.available()) {
            const auto &props = converted->properties;
            namesPage->setRowVisible(elastic, true);
            auto update = [=] {
              bool extra = elastic->isChecked(),
                   density = converted->properties.hasDensity;
              namesPage->setRowVisible(modulus, extra);
              namesPage->setRowVisible(rho, extra && density);
              ok->setEnabled(meshOnly->isChecked() ||
                             (extra && modulus->currentIndex() > 0 &&
                              (!density || rho->currentIndex() > 0)));
              if (extra)
                notice("核对源单位。模量转为 Pa，密度转为 "
                       "kg/m³。网格坐标保持原值，截面需重新指派。");
              else
                notice("包含未传递的定义，请确认导入范围");
              box->adjustSize();
              auto overflow = box->frameGeometry().bottom() -
                              w->mapToGlobal(w->rect().bottomLeft()).y() + 12;
              if (overflow > 0)
                box->move(box->pos() - QPoint(0, overflow));
            };
            auto exclusive = [=](QCheckBox *option, QCheckBox *other) {
              connect(option, &QCheckBox::toggled, ok, [=](bool on) {
                if (on) {
                  QSignalBlocker guard(other);
                  other->setChecked(false);
                }
                update();
              });
            };
            exclusive(elastic, meshOnly);
            exclusive(meshOnly, elastic);
            for (auto unit : {modulus, rho})
              connect(unit, &QComboBox::currentIndexChanged, ok, update);
            scope->setText(converted->report + "\n" +
                           props.plasticSummary().join("\n") +
                           QString("\n另可导入 %1 个材料、%2 "
                                   "个%3定义，不传递指派、分析步与边界。")
                               .arg(props.materials.size())
                               .arg(props.sections.size())
                               .arg(props.description()));
            update();
          } else {
            if (!converted->properties.error.isEmpty())
              scope->setText(converted->report + "\n材料不支持编辑导入 · " +
                             converted->properties.error);
            connect(meshOnly, &QCheckBox::toggled, ok,
                    &QPushButton::setEnabled);
          }
        } else
          ok->setEnabled(true);
        connect(ok, &QPushButton::clicked, box, [=]() mutable {
          if (session != w->model_session_.session_id() ||
              w->active_sketch_doc_) {
            close();
            notice("请在当前模型重新读取");
            return;
          }
          if (kind != "Sketches" &&
              (info.lastModified() != QFileInfo(file).lastModified() ||
               info.size() != QFileInfo(file).size())) {
            notice("文件已改变，请重新读取");
            return;
          }
          QElapsedTimer elapsed;
          elapsed.start();
          QString target =
              converted ? nameField->text().trimmed() : info.completeBaseName();
          QString stored;
          if (converted && !converted->parts.empty()) {
            QDir folder(project_case_work_dir(w->project_path_) + "/imports");
            if (w->project_path_.isEmpty() || !folder.mkpath(".")) {
              notice("请先保存工程并检查目录权限");
              return;
            }
            QList<ModelEdit> batch;
            QStringList files;
            auto cleanup = qScopeGuard([&] {
              for (const auto &path : files)
                QFile::remove(path);
            });
            for (auto src : converted->parts) {
              auto name = target + "-" + QString::number(batch.size() + 1);
              if (target.isEmpty() || row("Parts", name)) {
                notice("请输入不重复的部件名称 · " + name);
                return;
              }
              auto dest = folder.filePath(
                  QUuid::createUuid().toString(QUuid::WithoutBraces) + ".brep");
              if (!QFile::copy(src, dest)) {
                notice("拆分部件保存失败");
                return;
              }
              files << dest;
              p["brep"] = dest;
              ModelEdit edit;
              edit.kind = "Parts";
              edit.name = name;
              edit.params = w->normalize_params_for_kind("Parts", p);
              batch << edit;
            }
            if (!applyEdits(batch))
              return;
            cleanup.dismiss();
            exchange(direction, k);
            box->findChild<QLabel *>("lossReport")->setText(converted->report);
            notice(QString("已导入 %1 个独立部件 · %2-1 … %2-%1")
                       .arg(batch.size())
                       .arg(target));
            return;
          }
          if (converted) {
            if (target.isEmpty() || row(kind, target)) {
              notice("请输入不重复的名称");
              return;
            }
            QString base = w->project_path_.isEmpty()
                               ? QStandardPaths::writableLocation(
                                     QStandardPaths::AppLocalDataLocation)
                               : project_case_work_dir(w->project_path_);
            QDir folder(base + "/imports");
            stored = folder.filePath(
                QUuid::createUuid().toString(QUuid::WithoutBraces) +
                (k == 4 ? ".msh" : ".brep"));
            if (base.isEmpty() || !folder.mkpath(".") ||
                !QFile::copy(converted->output, stored)) {
              notice("无法保存转换结果，请检查目录权限");
              return;
            }
            p[k == 4 ? "path" : "brep"] = stored;
          }
          if (k == 4 && converted && elastic->isChecked()) {
            auto rollback = qScopeGuard([&] { QFile::remove(stored); });
            const auto &props = converted->properties;
            if (!props.available() || modulus->currentIndex() <= 0 ||
                (props.hasDensity && rho->currentIndex() <= 0)) {
              notice("请核对材料和源单位");
              return;
            }
            QList<ModelEdit> batch;
            ModelEdit mesh;
            mesh.kind = kind;
            mesh.name = target;
            p["transfer_report"] =
                converted->report + QString("\n此次同时导入 %1 个材料和 %2 "
                                            "个未指派%4，源应力单位 %3。")
                                        .arg(props.materials.size())
                                        .arg(props.sections.size())
                                        .arg(modulus->currentText())
                                        .arg(props.description());
            if (props.hasDensity)
              p["transfer_report"] = p["transfer_report"].toString() +
                                     "  密度单位 " + rho->currentText();
            mesh.params = w->normalize_params_for_kind(kind, p);
            batch << mesh;
            for (const auto &m : props.materials) {
              if (names("Materials").contains(m.name, Qt::CaseInsensitive)) {
                notice("材料重名，整批未写入 · " + m.name);
                return;
              }
              ModelEdit mat;
              mat.kind = "Materials";
              mat.name = m.name;
              mat.params =
                  m.parameters(modulus->currentText(), rho->currentText());
              if (mat.params.isEmpty())
                return notice("材料参数换算失败 · " + m.name);
              batch << mat;
            }
            QStringList used = names("Sections");
            for (const auto &s : props.sections) {
              ModelEdit section;
              section.kind = "Sections";
              section.name = target + "-" + s.label;
              if (used.contains(section.name, Qt::CaseInsensitive)) {
                notice("截面重名，整批未写入 · " + section.name);
                return;
              }
              used << section.name;
              section.params =
                  s.parameters(props.materials.value(s.material).name, {});
              batch << section;
            }
            if (!applyEdits(batch))
              return;
            rollback.dismiss();
            exchange(direction, k);
            box->findChild<QLabel *>("lossReport")
                ->setText(QString("已创建 %1 个材料、%2 "
                                  "个%3。未指派截面，未导入其他分析定义。")
                              .arg(props.materials.size())
                              .arg(props.sections.size())
                              .arg(props.description()));
            notice("已导入 " + target + " · 请在属性模块复核材料、截面与单位");
            return;
          }
          auto created =
              w->add_child_item(w->find_root_item(kind), target, kind, p);
          if (!created) {
            if (!stored.isEmpty())
              QFile::remove(stored);
            notice("创建失败，请复核模型");
            return;
          }
          auto name = created->text(0);
          w->model_tree_->setCurrentItem(created);
          exchange(direction, converted ? k : 0);
          if (converted)
            box->findChild<QLabel *>("lossReport")->setText(converted->report);
          box->findChild<QProgressBar *>()->setValue(100);
          notice(QString("已导入 %1 · %2 · 写入 %3 ms")
                     .arg(name, description)
                     .arg(elapsed.elapsed()));
        });
      });
    });
    auto report = button(group, "保存报告…", "saveTransferReport", [=] {
      auto file =
          QFileDialog::getSaveFileName(box, "保存转换报告", {}, "Text (*.txt)");
      if (file.isEmpty())
        return;
      QSaveFile out(file);
      auto content = (format->currentText() + "\n" + path->text() + "\n" +
                      scope->text() + "\n")
                         .toUtf8();
      if (!out.open(QIODevice::WriteOnly) ||
          out.write(content) != content.size() || !out.commit())
        notice("无法保存报告，请核对路径和权限");
      else
        notice("已保存 " + file);
    });
    auto enableReport = [=] {
      report->setEnabled(scope->text().contains("回读") &&
                         !path->text().isEmpty());
    };
    connect(path, &QLineEdit::textChanged, box,
            [=] { report->setEnabled(false); });
    connect(exportFile, &QPushButton::clicked, box, enableReport);
    connect(progress, &QProgressBar::valueChanged, box, enableReport);
    report->setEnabled(false);
    exportFile->setVisible(direction != 1);
    for (QWidget *item : QList<QWidget *>{inspect, clear, ok})
      item->setVisible(direction != 2);
    auto tools = line(l);
    button(tools, "操作帮助", "exchangeHelp", [=] { help(box); });
    button(tools, "重建显示…", "exchangeRebuild", [=] {
      if (!format->currentIndex() || format->currentIndex() == 4 ||
          list->currentText().isEmpty()) {
        notice("请选择已有 BREP 部件");
        return;
      }
      auto name = list->currentText();
      w->module_tabs_->setCurrentIndex(1);
      displayGroup(name);
    });
    button(tools, "运行脚本…", "caeReplay", [this] { replay(); });
    auto mcp = line(l);
    button(mcp, "MCP 只读自测", "mcpTest", [this] { testMcp(); });
    button(mcp, "读取 MCP 状态", "mcpRead", [=] {
      auto state = w->native_model_rpc("cae_session_get", {});
      auto reply = w->native_model_rpc("cae_model_read", state);
      if (!reply["ok"].toBool()) {
        notice("会话不可读");
        return;
      }
      auto total = reply["objects"].toArray().size();
      status->setProperty("count", total);
      notice(QString("MCP · %1 · 版本 %2 · %3 个对象 · %4 项诊断")
                 .arg(state["write_enabled"].toBool() ? "允许写入" : "只读")
                 .arg(state["model_revision"].toInteger())
                 .arg(total)
                 .arg(reply["diagnostics"].toArray().size()));
    });
    button(tools, "关闭", "caeClose", [this] { close(); });
    auto opacity = new QSlider(Qt::Horizontal);
    opacity->setObjectName("displayOpacity");
    opacity->setRange(5, 100);
    opacity->setValue(qRound(v->mesh_opacity_->value() * 100));
    f->addRow("网格不透明度", opacity);
    connect(opacity, &QSlider::valueChanged, box,
            [this](int pct) { v->mesh_opacity_->setValue(pct / 100.); });
    if (direction) {
      for (auto key : {"exchangeRebuild", "caeReplay", "mcpTest", "mcpRead"})
        box->findChild<QPushButton *>(key)->hide();
      f->setRowVisible(opacity, false);
    }
    notice(direction == 2 ? "选择导出源和目标格式，导出后核对回读报告"
                          : "选择文件，读取并核对内容后确认导入");
    show();
  }

  void profiles() {
    auto l = window("编辑轮廓", 410);
    auto f = new QFormLayout;
    l->addLayout(f);
    auto library =
        new QSettings(cae_profile::libraryPath(w), QSettings::IniFormat, box);
    auto pick = choice(f, "本机轮廓库", "profileLibrary",
                       QStringList{"新建…"} + library->childKeys());
    auto name = edit(f, "名称", "profileName",
                     "Profile-" + QString::number(pick->count()));
    auto shape =
        choice(f, "形状", "profileShape",
               {"矩形", "实心圆", "圆管", "箱形", "工字形", "槽钢", "角钢"});
    auto b = edit(f, "宽度 b", "profileB", "20"),
         h = edit(f, "高度 h", "profileH", "10"),
         t = edit(f, "壁厚 t", "profileT", "1");
    auto orient = edit(f, "局部轴转角 (°)", "profileRotation", "0");
    auto view = new QLabel;
    view->setAlignment(Qt::AlignCenter);
    l->addWidget(view);
    auto result = new QLabel;
    result->setObjectName("profileResult");
    l->addWidget(result);
    auto buttons = line(l);
    auto save = button(buttons, "保存轮廓", "profileSave", [=] {
      auto key = name->text().trimmed();
      if (!QRegularExpression("^[\\p{L}\\p{N}_-]{1,48}$")
               .match(key)
               .hasMatch() ||
          key == "General") {
        notice("名称限 1～48 个文字、数字、下划线或连字符");
        return;
      }
      if (library->contains(key) && pick->currentText() != key) {
        notice("名称重复，请另取名称");
        return;
      }
      library->setValue(key, QStringList{QString::number(shape->currentIndex()),
                                         b->text(), h->text(), t->text(),
                                         orient->text()});
      library->sync();
      if (library->status() != QSettings::NoError) {
        notice("轮廓库写入失败");
        return;
      }
      if (pick->findText(key) < 0)
        pick->addItem(key);
      pick->setCurrentText(key);
      notice("轮廓已保存 · 在梁截面中选用");
    });
    button(buttons, "关闭", "caeClose", [this] { close(); });
    auto update = [=] {
      int k = shape->currentIndex();
      bool round = k == 1 || k == 2, wall = k >= 2;
      f->setRowVisible(h, !round);
      f->setRowVisible(t, wall);
      qobject_cast<QLabel *>(f->labelForField(b))
          ->setText(round ? "外径 D" : "宽度 b");
      bool ok;
      double B = b->text().toDouble(), H = round ? B : h->text().toDouble(),
             T = wall ? t->text().toDouble() : 0,
             theta = orient->text().toDouble(&ok);
      save->setEnabled(false);
      view->clear();
      result->clear();
      result->setProperty("area", QVariant());
      result->setProperty("j", QVariant());
      if (!ok || !std::isfinite(theta) ||
          !(B > 0 && H > 0 && B <= 1e10 && H <= 1e10) ||
          (wall && !(T > 0 && T * (k == 3 || k == 2 ? 2 : 1) < B &&
                     T * (k == 6 ? 1 : 2) < H))) {
        notice("检查外形尺寸、壁厚及局部转角");
        return;
      }
      auto [A, ix, iy, ixy, J, x, y, path] = cae_profile::calculate(k, B, H, T);
      if (!(A > 0 && ix > 0 && iy > 0 && J > 0 && std::isfinite(J))) {
        notice("轮廓尺寸超出计算精度");
        return;
      }
      QPixmap img(360, 150);
      img.fill(QColor("#edf4fc"));
      QPainter p(&img);
      p.setRenderHint(QPainter::Antialiasing);
      p.translate(180, 75);
      p.rotate(-theta);
      double s = 63 / std::hypot(std::max(x, B - x), std::max(y, H - y));
      p.scale(s, -s);
      p.translate(-x, -y);
      p.fillPath(path, QColor("#689abb"));
      p.translate(x, y);
      p.scale(1 / s, -1 / s);
      p.setPen(QPen(Qt::red, 1.5));
      p.drawLine(0, 0, 50, 0);
      p.drawText(52, 4, "1");
      p.setPen(QPen(Qt::darkGreen, 1.5));
      p.drawLine(0, 0, 0, -50);
      p.drawText(3, -50, "2");
      p.end();
      view->setPixmap(img);
      result->setProperty("area", A);
      result->setProperty("j", J);
      result->setProperty("ix", ix);
      result->setProperty("iy", iy);
      result->setText(
          QString("A = %1    I₁ = %2    I₂ = %3\n扭转常数 J = %4")
              .arg(A)
              .arg(ix)
              .arg(iy)
              .arg(QString::number(J) + (cae_profile::thick(k, B, H, T)
                                             ? " (厚壁 · 截面有限元)"
                                         : k >= 3 ? " (薄壁近似)"
                                                  : "")));
      notice("形心局部轴 · 请采用一致单位制");
      save->setEnabled(true);
      box->adjustSize();
    };
    connect(pick, &QComboBox::currentIndexChanged, box, [=](int i) {
      auto values = library->value(pick->currentText()).toStringList();
      if (i == 0) {
        name->setText("Profile-" + QString::number(pick->count()));
        return;
      }
      if (values.size() != 5)
        return;
      name->setText(pick->currentText());
      shape->setCurrentIndex(values[0].toInt());
      b->setText(values[1]);
      h->setText(values[2]);
      t->setText(values[3]);
      orient->setText(values[4]);
    });
    for (auto e : {b, h, t, orient})
      connect(e, &QLineEdit::textChanged, box, update);
    connect(shape, &QComboBox::currentIndexChanged, box, update);
    update();
    show();
  }

  bool toolbar(int tab, QHBoxLayout *layout) {
    if (tab >= 2 && tab <= 4) {
      auto open = [this](QString id) {
        close();
        w->module_tabs_->setCurrentIndex(2);
        if (auto tool = w->findChild<QToolButton *>(id))
          tool->click();
      };
      if (!layout) {
        open(tab == 3 ? "newMaterial" : "newSection");
        return true;
      }
      button(layout, "材料…", "caeMaterial", [=] { open("newMaterial"); });
      button(layout, "截面…", "caeSection", [=] { open("newSection"); });
      button(layout, "轮廓…", "caeProfiles", [this] { profiles(); });
      button(layout, "指派管理器", "caeAssignments",
             [=] { open("sectionManager"); });
      layout->addStretch();
      return true;
    }
    if (tab == 11 || tab == 12) {
      if (!layout) {
        manager("Jobs");
        return true;
      }
      button(layout, "作业结果", "caeJobs", [this] {
        auto cached = panes->odbFiles.value(v->current_file());
        if (cached)
          results(cached->params["display_name"].toString(), cached->params);
        else
          manager("Jobs");
      });
      button(layout, "探查值…", "caeProbe", [this] {
        if (panes->odbFiles.contains(v->current_file())) {
          if (box && box->property("caeVisualization").toBool())
            close();
          panes->probeElements();
        } else {
          v->probe_enable_->toggle();
        }
      });
      layout->addStretch();
      return true;
    }
    auto list = kinds(tab);
    if (list.empty())
      return false;
    if (!layout) {
      manager(list.first());
      return true;
    }
    if (tab >= 6 && tab <= 8) {
      auto selector = new QComboBox;
      selector->setObjectName("caeCurrentStep");
      selector->addItems(QStringList{"Initial"} + names("Steps"));
      selector->setCurrentText(stepName());
      selector->setMinimumWidth(92);
      layout->addWidget(new QLabel("分析步"));
      layout->addWidget(selector);
      connect(selector, &QComboBox::activated, this, [this, selector](int) {
        current = stepId(selector->currentText());
        close();
      });
    }
    for (auto k : list)
      button(layout, label(k), "cae" + k, [=] { manager(k); });
    if (tab == 7)
      button(layout, "查找接触对…", "caeFindPairs", [this] { findContactPairs(false); });
    if (list.size() < 3)
      button(layout, "创建…", "caeCreate", [=] { create(list.first()); });
    layout->addStretch();
    return true;
  }

public:
  CaeWorkspace(MainWindow *host) : QObject(host), w(host), v(host->viewer_) {
    connect(&dispatchTimer, &QTimer::timeout, this, &CaeWorkspace::dispatchDue);
    qApp->installEventFilter(this);
    w->end_display_group_ = [this] {
      if (groupView)
        close();
    };
    connect(v, &VtkViewer::viewportSourceChanging, this, w->end_display_group_);
    auto display = w->findChild<QToolButton *>("caeDisplayGroups");
    auto tools = w->findChild<QMenu *>("toolsMenu");
    auto groupMenu = tools->addMenu("显示组");
    auto createGroup = groupMenu->addAction("创建…");
    createGroup->setObjectName("actionCreateDisplayGroup");
    connect(createGroup, &QAction::triggered, display, &QToolButton::click);
    v->vtk_widget_->setMouseTracking(true);
    connect(w, &MainWindow::modelAboutToChange, this, [this] {
      for (const auto &name : monitors.keys())
        closeMonitor(name);
      for (auto client : std::exchange(remotes, {}))
        if (client)
          client->deleteLater();
      dispatchTimer.stop();
      scheduled.clear();
      close();
    });
    connect(display, &QToolButton::clicked, this, [this] {
      if (w->module_tabs_->currentIndex() != 5)
        displayGroup();
    });
    connect(w->action_user_manual_, &QAction::triggered, this,
            [this] { help(QApplication::focusWidget()); });
    auto combo = w->findChild<QComboBox *>("workContextModel");
    auto file = w->findChild<QMenu *>("fileMenu");
    for (int i : {1, 2}) {
      auto menu = file->addMenu(i == 1 ? "导入" : "导出");
      if (i == 1) {
        auto model = menu->addAction("模型…");
        model->setObjectName("importModel");
        connect(model, &QAction::triggered, this, [this] { importModel(); });
      }
      auto action = menu->addAction("部件…");
      action->setObjectName(i == 1 ? "importPart" : "exportPart");
      connect(action, &QAction::triggered, this, [this, i] {
        if (i == 1)
          importPart();
        else
          exchange(i, 2);
      });
    }
    auto macros = file->addAction("宏管理器…");
    macros->setObjectName("macroManager");
    stopRecording = file->addAction("停止录制");
    stopRecording->setObjectName("macroStop");
    stopRecording->setVisible(false);
    connect(macros, &QAction::triggered, this, [this] { macroManager(); });
    connect(stopRecording, &QAction::triggered, this,
            [this] { finishMacro(); });
    auto run = file->addAction("运行脚本…");
    run->setObjectName("runCaeScript");
    connect(run, &QAction::triggered, this, [this] { replay(); });
    panes = new CaeViewports(w, [this](QString name) {
      if (!allowSwitch())
        return false;
      if (name == w->active_model_name_) {
        if (box && box->property("caeVisualization").toBool())
          close();
        return true;
      }
      return switchModel(name);
    });
    panes->setupResultGroups(groupMenu, file);
    auto probe = tools->addAction("查询…");
    probe->setObjectName("probeValuesAction");
    auto showProbe = [=](int tab) { probe->setVisible(tab == 11); };
    connect(w->module_tabs_, &QTabBar::currentChanged, this, showProbe);
    showProbe(w->module_tabs_->currentIndex());
    connect(probe, &QAction::triggered, this, [this] {
      auto d = new QDialog(w);
      d->setAttribute(Qt::WA_DeleteOnClose);
      d->setWindowTitle("查询");
      auto layout = new QVBoxLayout(d);
      button(layout, "探查值…", "queryProbeValues", [this, d] {
        d->accept();
        if (box && box->property("caeVisualization").toBool())
          close();
        panes->probeElements();
      });
      button(layout, "取消", "queryCancel", [d] { d->reject(); });
      d->open();
    });
    closeOdb = new QAction("关闭 ODB…", file);
    closeOdb->setObjectName("closeOdbAction");
    file->insertAction(w->action_save_, closeOdb);
    closeOdb->setEnabled(false);
    connect(closeOdb, &QAction::triggered, this, [this] {
      panes->closeOdbDialog([this](QString file) {
        closeOdb->setEnabled(panes->odbFiles.size() > 1);
        if (!box)
          return;
        if (box->property("caeVisualization").toBool()) {
          if (file == v->current_file()) {
            close();
            return;
          }
          for (auto key : {"caeDatabase", "caePeerResult"}) {
            auto combo = box->findChild<QComboBox *>(key);
            if (!combo)
              continue;
            QSignalBlocker guard(combo);
            const int i = combo->findData(file);
            if (i >= 0)
              combo->removeItem(i);
          }
        } else if (box->property("comparisonSources")
                       .toStringList()
                       .contains(file))
          close();
      });
    });
    modelMenu();
    auto axesMenu = tools->addMenu("坐标系");
    auto createAxes = axesMenu->addAction("创建…");
    createAxes->setObjectName("createSessionAxes");
    connect(createAxes, &QAction::triggered, panes,
            &CaeViewports::createCoordinateSystem);
    auto managerAxes = axesMenu->addAction("管理器…");
    managerAxes->setObjectName("manageSessionAxes");
    connect(managerAxes, &QAction::triggered, panes,
            [this] { panes->manageAxes(); });
    auto hideAxes = axesMenu->addAction("全部隐藏");
    hideAxes->setObjectName("hideSessionAxes");
    connect(hideAxes, &QAction::triggered, panes,
            [this] { panes->showCoordinateSystem(w->viewer_, {}); });
    auto resultMenu = w->menuBar()->addMenu("结果");
    auto frameAction = resultMenu->addAction("步 / 帧…");
    frameAction->setObjectName("resultStepFrameAction");
    connect(frameAction, &QAction::triggered, this, [this] { stepFrame(); });
    auto fields = resultMenu->addAction("场输出…");
    fields->setObjectName("resultFieldOutput");
    connect(fields, &QAction::triggered, panes, &CaeViewports::fieldOutput);
    auto sections = resultMenu->addAction("截面点…");
    sections->setObjectName("resultSectionPoints");
    connect(sections, &QAction::triggered, panes, &CaeViewports::sectionPoints);
    auto historyAction = resultMenu->addAction("历史输出…");
    historyAction->setObjectName("resultHistoryAction");
    connect(historyAction, &QAction::triggered, panes,
            &CaeViewports::historyOutput);
    auto activeAction = resultMenu->addAction("活动步 / 帧…");
    activeAction->setObjectName("resultActiveFramesAction");
    connect(activeAction, &QAction::triggered, panes,
            &CaeViewports::editFrames);
    auto displayOptions = w->view_menu_->addAction("ODB 显示选项…");
    displayOptions->setObjectName("odbDisplayOptions");
    connect(displayOptions, &QAction::triggered, this, [this] {
      auto dialog = new QDialog(QApplication::activeModalWidget()
                                    ? QApplication::activeModalWidget()
                                    : w);
      dialog->setWindowTitle("ODB 显示选项");
      dialog->setAttribute(Qt::WA_DeleteOnClose);
      auto layout = new QVBoxLayout(dialog);
      auto tabs = new QTabWidget;
      auto general = new QWidget;
      auto form = new QFormLayout(general);
      auto angle = new QSlider(Qt::Horizontal);
      angle->setRange(0, 180);
      angle->setTickInterval(20);
      angle->setTickPosition(QSlider::TicksBelow);
      angle->setObjectName("odbFeatureAngle");
      angle->setValue(panes->valueOptions.featureAngle);
      auto value = new QSpinBox;
      value->setRange(0, 180);
      value->setSuffix("°");
      value->setValue(angle->value());
      auto row = new QHBoxLayout;
      row->addWidget(angle);
      row->addWidget(value);
      form->addRow(
          new QLabel("按未变形网格的相邻壳单元法向夹角划分节点平均区域。"));
      form->addRow("特征角", row);
      tabs->addTab(general, "常规");
      layout->addWidget(tabs);
      auto buttons =
          new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply |
                               QDialogButtonBox::Cancel);
      layout->addWidget(buttons);
      auto apply = buttons->button(QDialogButtonBox::Apply);
      apply->setObjectName("odbAngleApply");
      apply->setText("应用");
      buttons->button(QDialogButtonBox::Ok)->setText("确定");
      buttons->button(QDialogButtonBox::Cancel)->setText("取消");
      buttons->button(QDialogButtonBox::Cancel)
          ->setObjectName("odbAngleCancel");
      QObject::connect(angle, &QSlider::valueChanged, value,
                       &QSpinBox::setValue);
      QObject::connect(value, &QSpinBox::valueChanged, angle,
                       &QSlider::setValue);
      auto commit = [this, angle] {
        auto next = panes->valueOptions;
        next.featureAngle = angle->value();
        panes->setValueOptions(next);
      };
      QObject::connect(apply, &QPushButton::clicked, dialog, commit);
      QObject::connect(buttons, &QDialogButtonBox::accepted, dialog,
                       [dialog, commit] {
                         commit();
                         dialog->accept();
                       });
      QObject::connect(buttons, &QDialogButtonBox::rejected, dialog,
                       &QDialog::reject);
      dialog->open();
    });
    auto options = resultMenu->addAction("选项…");
    options->setObjectName("resultOptionsAction");
    connect(options, &QAction::triggered, this, [this] {
      if (panes->coordinateDialog)
        panes->coordinateDialog->reject();
      auto odb = panes->odbFiles.value(w->viewer_->current_file());
      w->cae_xy_->resultOptions(panes, odb ? odb->params : QVariantMap{},
                                odb ? odb->datums
                                    : QMap<QString, SessionFrame>{});
    });
    auto updateMenu = [=](int tab) {
      displayOptions->setVisible(tab == 11);
      axesMenu->menuAction()->setVisible(tab == 11);
      fields->setVisible(tab == 11);
      resultMenu->menuAction()->setVisible(tab == 11 || tab == 12);
    };
    connect(w->module_tabs_, &QTabBar::currentChanged, this, updateMenu);
    updateMenu(w->module_tabs_->currentIndex());
    w->cae_switch_model_ = [this](QString name) { switchModel(name); };
    connect(combo, &QComboBox::activated, this, [this, combo](int i) {
      auto name = combo->itemText(i);
      if (name == w->active_model_name_)
        return;
      combo->setCurrentText(w->active_model_name_);
      w->cae_switch_model_(name);
    });
    connect(w->findChild<QToolButton *>("caeModels"), &QToolButton::clicked,
            this, [this] { models(); });
    connect(w->findChild<QToolButton *>("caeExchange"), &QToolButton::clicked,
            this, [this] { exchange(); });
    w->cae_toolbar_ = [this](int tab, QHBoxLayout *l) {
      return toolbar(tab, l);
    };
    w->cae_delete_ = [this](QString k, QString name) {
      removeDefinition(k, name);
    };
    w->cae_editor_ = [this](QString k, QString name, bool add) {
      if (k == "OpenDatabase") {
        openDatabase();
        return true;
      }
      if (k == "OdbFile")
        return openOdb(name);
      if (k == "Materials" || k == "Sections") {
        auto item = add ? nullptr : row(k, name);
        auto type = item ? data(item)["type"].toString() : QString();
        if (add || k == "Sections" ||
            type == "ComputeIsotropicElasticityTensor" ||
            type == "ComputeElasticityTensor" || type == "AbaqusCDP" ||
            type == "AbaqusMaterial") {
          w->module_tabs_->setCurrentIndex(2);
          if (item)
            w->model_tree_->setCurrentItem(item);
          if (k == "Sections" && !add) {
            if (auto action = w->findChild<QAction *>("editSection"))
              action->trigger();
          } else {
            auto id = k == "Sections" ? "newSection"
                      : add           ? "newMaterial"
                                      : "editElastic";
            if (auto button = w->findChild<QToolButton *>(id))
              button->click();
          }
          return true;
        }
      }
      if (k == "Results" || k == "ResultFile") {
        auto path =
            k == "Results" ? data(row(k, name))["path"].toString() : name;
        if (path.isEmpty()) {
          manager("Jobs");
          return true;
        }
        if (!QFileInfo(path).isFile()) {
          notice("结果文件不存在，请重新关联");
          return true;
        }
        auto ext = QFileInfo(path).suffix().toLower();
        if (ext == "odb") {
          openOdb(path);
          return true;
        }
        if (QStringList{"e", "exo", "exodus", "msh"}.contains(ext)) {
          for (auto job : rows("Jobs")) {
            if (data(job)["exodus"].toString() == path) {
              results(job->text(0));
              return true;
            }
          }
          close();
          w->module_tabs_->setCurrentIndex(11);
          if (ext == "msh")
            v->set_mesh_file(path);
          else
            v->set_exodus_file(path);
        } else if (QStringList{"csv", "txt", "log", "yaml", "yml"}.contains(
                       ext)) {
          auto l = window("结果 · " + QFileInfo(path).fileName(), 610);
          auto preview = new QPlainTextEdit(readText(path));
          preview->setReadOnly(true);
          l->addWidget(preview);
          notice("只读预览 · 最多显示前 1 MiB");
          button(l, "关闭", "caeClose", [this] { close(); });
          show();
        } else
          notice("当前格式不支持预览");
        return true;
      }
      if (!QStringList{"Steps", "BC", "Loads", "Outputs", "Interactions",
                       "Functions", "Constraints", "InteractionProperties",
                       "Jobs"}
               .contains(k))
        return false;
      if (k == "Outputs" &&
          data(row(k, name))["role"] == "scalar_postprocessor")
        return false;
      route(k, name, add);
      return true;
    };
    for (int tab : {6, 7, 8, 10})
      for (auto k : kinds(tab)) {
        auto m = k == "Jobs" ? w->findChild<QMenu *>("jobMenu") : nullptr;
        if (k == "Functions") {
          auto a = tools->addMenu(label(k));
          a->addAction("创建…", this, [this] {
             create("Functions");
           })->setObjectName("actionCreateAmplitude");
          a->addAction("管理器…", this, [this] {
             manager("Functions");
           })->setObjectName("actionAmplitudeManager");
          continue;
        }
        if (!m)
          m = w->menuBar()->addMenu(label(k));
        if (k == "Jobs") {
          for (auto action : m->actions())
            m->removeAction(action);
        }
        if (k != "Jobs") {
          m->menuAction()->setVisible(false);
          menus[k] = m;
        }
        m->addAction("创建…", this, [=] { create(k); });
        m->addAction("管理器…", this, [=] { manager(k); });
        if (k == "Interactions" || k == "Constraints")
          m->addAction("查找接触对…", this, [=] { findContactPairs(k == "Constraints"); })
              ->setObjectName(k + "FindPairs");
        if (k == "Jobs") {
          for (QString title : {"编辑", "提交", "监控", "终止", "结果"}) {
            auto sub = m->addMenu(title);
            connect(sub, &QMenu::aboutToShow, this, [=] {
              sub->clear();
              for (auto r : rows("Jobs")) {
                auto name = r->text(0);
                auto p = data(r);
                auto action = sub->addAction(name, this, [=] {
                  if (title == "监控")
                    monitor(name);
                  else if (title == "编辑")
                    jobEditor(name);
                  else if (title == "提交")
                    submit(name);
                  else if (title == "终止")
                    killJob(name);
                  else
                    results(name);
                });
                if (title == "终止")
                  action->setEnabled(canStop(name));
                if (title == "结果")
                  action->setEnabled(hasResults(p));
                if (title == "编辑" || title == "提交")
                  action->setEnabled((title == "编辑" ? !activeJob(name) : canStart(name, p)) &&
                                     !p["archived"].toBool() &&
                                     !pendingRemote(p));
              }
            });
          }
          m->addAction(w->findChild<QAction *>("validateWorkflowAction"));
          m->addAction(w->action_check_);
        }
      }
    auto change = [this](int tab) {
      if (tab == 11 || tab == 12) {
        w->visualization_work_window_->hide();
        w->results_work_window_->hide();
      }
      for (auto k : menus.keys())
        menus[k]->menuAction()->setVisible(kinds(tab).contains(k));
      if (!changing)
        close();
      if (!kinds(tab).empty()) {
        w->module_work_window_->hide();
        w->job_work_window_->hide();
      }
    };
    connect(w->module_tabs_, &QTabBar::currentChanged, this, change);
    connect(w->action_new_, &QAction::triggered, this, [this] {
      close();
      current.clear();
      stepSelector();
    });
    connect(w->moose_panel_, &MoosePanel::job_finished, this, [this] {
      if (running.isEmpty())
        return;
      auto name = running;
      running.clear();
      auto r = row("Jobs", name);
      if (!r)
        return;
      auto p = data(r);
      auto dir = QFileInfo(p["input"].toString()).absoluteDir();
      auto count = p["recoveries"].toInt();
      QFile log(dir.filePath(count ? QString("recover-%1.log").arg(count)
                                   : "run.log"));
      if (log.open(QIODevice::WriteOnly)) {
        log.write(w->moose_panel_->log_text().mid(logStart).toUtf8());
        log.close();
        p["log"] = log.fileName();
      }
      if (terminating)
        p["status"] = "Terminated";
      p.remove("checkpoint_stamp");
      p.remove("incomplete_checkpoint");
      if (p["status"] == "Failed" || p["status"] == "Terminated") {
        const auto stopped = JobCheckpoint::inspect(p, true);
        if (!stopped.interrupted.isEmpty())
          p["incomplete_checkpoint"] = stopped.interrupted;
        if (!stopped.base.isEmpty())
          p["checkpoint_stamp"] = stopped.fingerprint();
      }
      if (p["status"] == "Completed") {
        // A failed resume may itself have appended duplicate rows. Keep every
        // boundary until the job finishes or a new full run replaces it.
        const auto offsets =
            QJsonDocument::fromJson(p.value("replay_csv_offsets").toByteArray()).object();
        const auto singleOffset = p.take("replay_csv_offset").toLongLong();
        clearHistories(p);
        auto files = dir.entryList({"model_*.csv"},
                                   QDir::Files | QDir::NoSymLinks, QDir::Time);
        // Keep the generated default stable even when the last writer was
        // another output request. Vector postprocessor tables are not
        // histories.
        QMap<QString, QString> paths;
        QJsonObject replayed;
        for (const auto &file : files) {
          const auto path = dir.filePath(file);
          QFile input(path);
          if (files.size() > 1) {
            if (!input.open(QIODevice::ReadOnly))
              continue;
            const auto header = input.readLine();
            if (!header.startsWith("time,") && !header.startsWith("frequency,"))
              continue;
          }
          auto positions = replayPositions(offsets.value(file));
          if (positions.isEmpty() && files.size() == 1 && singleOffset > 0)
            positions.append(singleOffset);
          const auto result = history::afterReplay(path, positions);
          if (!result.times.isEmpty())
            replayed.insert(file, result.times);
          if (paths.isEmpty() || file == "model_history_csv.csv")
            p["csv"] = result.path;
          paths.insert(file, result.path);
        }
        if (!replayed.isEmpty())
          p["replayed_times"] = QString::fromUtf8(QJsonDocument(replayed).toJson(QJsonDocument::Compact));
        if (paths.size() > 1)
          for (auto it = paths.cbegin(); it != paths.cend(); ++it)
            p["history_path_" + it.key()] = it.value();
        if (paths.isEmpty() && !files.isEmpty())
          p["csv"] = dir.filePath(files.first());
      }
      w->commit_object_edit(r, name, p);
      if (p["status"] == "Completed") {
        QSignalBlocker treeGuard(w->model_tree_);
        QSignalBlocker listGuard(w->results_list_);
        QStringList outputs{p.value("exodus").toString(),
                            p.value("csv").toString()};
        outputs << history::additionalOutputs(p).values();
        outputs.removeDuplicates();
        for (const auto &path : outputs)
          if (QFileInfo(path).isFile())
            w->upsert_result_item(path, name);
        w->refresh_results_navigation();
      }
      refreshJob(name);
    });
  }
};
void MainWindow::setup_cae_workspace() { new CaeWorkspace(this); }
} // namespace gmp
#endif
