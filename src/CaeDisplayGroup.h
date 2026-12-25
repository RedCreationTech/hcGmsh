#pragma once
#include "CaeDisplaySets.h"
#include <vtkActor.h>
#include <vtkActorCollection.h>
#include <vtkCamera.h>
#include <vtkCellData.h>
#include <vtkCellPicker.h>
#include <vtkDataSetMapper.h>
#include <vtkPointData.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderer.h>
#include <vtkUnstructuredGrid.h>
namespace gmp {
// A display group is a projection. It must never delete cells from the model,
// renumber an element, or change the current selection used by a solver input.
class CaeDisplayGroup : public QAbstractListModel {
  using Grid = vtkSmartPointer<vtkUnstructuredGrid>;
  using Actor = vtkSmartPointer<vtkActor>;
  vtkSmartPointer<vtkRenderer> renderer;
  const int savedOffset = vtkMapper::GetResolveCoincidentTopology();
  vtkNew<vtkCamera> previous;
  vtkNew<vtkCellPicker> picker;
  QHash<vtkIdType, QList<vtkIdType>> cellsById;
  QVector<Actor> saved;
  Grid source;
  Actor base, marked, hover;
  QComboBox *kind;
  QLabel *info;
  QPointer<QListView> list;
  QSlider *opacity;
  QPushButton *undo, *redo;
  QVector<vtkIdType> ids, shown, tags;
  QHash<vtkIdType, int> lookup;
  QSet<vtkIdType> hidden, selected;
  QList<QSet<vtkIdType>> past, future;
  struct ViewState {
    QSet<vtkIdType> hidden;
    QList<QSet<vtkIdType>> past, future;
  };
  QHash<int, ViewState> layers;
  int previousLayer = -1;
  bool changing = false;
  vtkIdType hot = -1;
  enum Layer { Part, Solid, Face, Edge, Vertex, Node, Element };
  int layer() const { return kind->currentData().toInt(); }
  QString label(vtkIdType id) const {
    return kind->currentText() + "  " + QString::number(id);
  }
  int rowCount(const QModelIndex &parent = {}) const override {
    return parent.isValid() ? 0 : ids.size();
  }
  QVariant data(const QModelIndex &idx, int role) const override {
    if (!idx.isValid() || idx.row() >= ids.size())
      return {};
    auto id = ids[idx.row()];
    if (role == Qt::DisplayRole)
      return label(id) + (hidden.contains(id) ? "   ·   已隐藏" : "");
    if (role == Qt::ForegroundRole && hidden.contains(id))
      return QColor("#8491a0");
    return {};
  }
  void indexGrid() {
    beginResetModel();
    ids.clear();
    tags.clear();
    lookup.clear();
    cellsById.clear();
    auto attrs = source->GetCellData();
    auto dim = attrs->GetArray("entity_dim"),
         tag = attrs->GetArray("entity_tag");
    auto elem = attrs->GetArray("elem_tag"),
         solid = attrs->GetArray("solid_id");
    auto node = source->GetPointData()->GetArray("node_tag");
    int top = dim ? int(dim->GetRange()[1]) : 3;
    auto count = layer() == Node ? source->GetNumberOfPoints()
                                 : source->GetNumberOfCells();
    for (vtkIdType i = 0; i < count; ++i) {
      vtkIdType key = -1;
      if (layer() == Node)
        key = node ? vtkIdType(node->GetTuple1(i)) : i + 1;
      else {
        int d = dim ? int(dim->GetTuple1(i))
                    : source->GetCell(i)->GetCellDimension();
        if (layer() == Part && d == top)
          key = 1;
        else if (layer() == Element && d == top)
          key = elem ? vtkIdType(elem->GetTuple1(i)) : i + 1;
        else if (layer() == Solid && solid && d == 2)
          key = vtkIdType(solid->GetTuple1(i));
        else if (layer() >= Solid && layer() <= Vertex && tag &&
                 d == 4 - layer())
          key = vtkIdType(tag->GetTuple1(i));
      }
      tags << key;
      if (key > 0)
        cellsById[key].append(i);
      if (key > 0 && !lookup.contains(key)) {
        lookup.insert(key, ids.size());
        ids << key;
      }
    }
    endResetModel();
  }
  Grid subset(const QSet<vtkIdType> *filter = nullptr) {
    auto g = Grid::New();
    g->SetPoints(source->GetPoints());
    vtkNew<vtkIdList> cell;
    if (!filter)
      shown.clear();
    auto append = [&](vtkIdType i) {
      auto key = tags[i];
      if (key <= 0 || hidden.contains(key))
        return;
      if (layer() == Node)
        g->InsertNextCell(VTK_VERTEX, 1, &i);
      else {
        source->GetCellPoints(i, cell);
        g->InsertNextCell(source->GetCellType(i), cell);
      }
      if (!filter)
        shown << key;
    };
    if (filter) {
      for (auto key : *filter)
        for (auto i : cellsById.value(key))
          append(i);
    } else
      for (vtkIdType i = 0; i < tags.size(); ++i)
        append(i);
    return g;
  }
  Actor make(double r, double g, double b) {
    Actor actor = Actor::New();
    vtkNew<vtkDataSetMapper> mapper;
    mapper->ScalarVisibilityOff();
    actor->SetMapper(mapper);
    actor->GetProperty()->SetColor(r, g, b);
    actor->GetProperty()->SetAmbient(.36);
    actor->SetVisibility(false);
    renderer->AddActor(actor);
    return actor;
  }
  void paint(Actor actor, Grid grid) {
    auto mapper = vtkDataSetMapper::SafeDownCast(actor->GetMapper());
    mapper->SetInputData(grid);
    actor->SetVisibility(grid->GetNumberOfCells() > 0);
    auto prop = actor->GetProperty();
    prop->SetLineWidth(actor == base ? 2 : 4);
    prop->SetPointSize(actor == base ? 6 : 11);
    prop->SetEdgeVisibility(layer() == Element);
    if (actor != base) {
      mapper->SetResolveCoincidentTopologyToPolygonOffset();
      mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-2, -2);
    }
  }
  void render() { renderer->GetRenderWindow()->Render(); }
  void summary() {
    info->setText((hot >= 0 ? "预选 " + label(hot) + "    " : "") +
                  QString("已选 %1    可见 %2 / %3")
                      .arg(selected.size())
                      .arg(ids.size() - hidden.size())
                      .arg(ids.size()));
    info->setProperty("visibleCount", ids.size() - hidden.size());
    info->setProperty("selectedCount", selected.size());
    undo->setEnabled(!past.empty());
    redo->setEnabled(!future.empty());
  }
  void mark() {
    selected.clear();
    for (auto idx : list->selectionModel()->selectedRows())
      selected.insert(ids[idx.row()]);
    paint(marked, subset(&selected));
    hot = -1;
    hover->VisibilityOff();
    summary();
    render();
  }
  void refresh(bool fit = false) {
    changing = true;
    list->clearSelection();
    selected.clear();
    hot = -1;
    marked->VisibilityOff();
    hover->VisibilityOff();
    paint(base, subset());
    if (fit && base->GetVisibility())
      renderer->ResetCamera(base->GetBounds());
    if (!ids.empty())
      emit dataChanged(index(0), index(ids.size() - 1));
    summary();
    changing = false;
    render();
  }
  void change(int op) {
    if (op < 3 && selected.isEmpty()) {
      info->setText("请在视口或列表中选择对象");
      return;
    }
    if (op == 4 || op == 5) {
      auto &from = op == 4 ? past : future;
      if (from.isEmpty())
        return;
      (op == 4 ? future : past).append(hidden);
      hidden = from.takeLast();
    } else {
      auto next = hidden;
      if (op == 0)
        next.unite(selected);
      if (op == 1) {
        next = QSet<vtkIdType>(ids.begin(), ids.end());
        next.subtract(selected);
      }
      if (op == 2)
        next.subtract(selected);
      if (op == 3)
        next.clear();
      if (next == hidden)
        return;
      past << hidden;
      if (past.size() > 20)
        past.removeFirst();
      hidden = next;
      future.clear();
    }
    refresh();
  }
  void resetLayer() {
    changing = true;
    bool first = previousLayer < 0;
    if (!first)
      layers.insert(previousLayer, {hidden, past, future});
    previousLayer = layer();
    auto state = layers.take(previousLayer);
    hidden = state.hidden;
    past = state.past;
    future = state.future;
    selected.clear();
    indexGrid();
    refresh(first);
  }

public:
  CaeDisplayGroup(vtkRenderer *scene, Grid g, QVBoxLayout *layout,
                  QLabel *status, bool geometry)
      : renderer(scene), source(g), info(status) {
    previous->DeepCopy(scene->GetActiveCamera());
    auto actors = scene->GetActors();
    actors->InitTraversal();
    while (auto actor = actors->GetNextActor())
      if (actor->GetVisibility()) {
        saved.append(actor);
        actor->VisibilityOff();
      }
    base = make(.48, .72, .86);
    marked = make(1, .35, .08);
    hover = make(1, .85, .18);
    marked->PickableOff();
    hover->PickableOff();
    picker->PickFromListOn();
    picker->AddPickList(base);
    kind = new QComboBox;
    kind->setObjectName("displayType");
    QStringList labels = {"部件", "体", "面", "边", "点", "节点", "单元"};
    auto attrs = source->GetCellData();
    auto dims = attrs->GetArray("entity_dim");
    QSet<int> available;
    if (dims)
      for (vtkIdType i = 0; i < dims->GetNumberOfTuples(); i++)
        available.insert(int(dims->GetTuple1(i)));
    auto solid = attrs->GetArray("solid_id");
    for (int i = 0; i < labels.size(); ++i)
      if (i == Part || (i >= Node && !geometry) ||
          (i >= Solid && i <= Vertex && available.contains(4 - i)) ||
          (i == Solid && solid && solid->GetRange()[1] > 0))
        kind->addItem(labels[i], i);
    kind->setCurrentIndex(qMax(0, kind->findData(geometry ? Face : Element)));
    auto form = new QFormLayout;
    layout->addLayout(form);
    form->addRow("项目", kind);
    opacity = new QSlider(Qt::Horizontal);
    opacity->setObjectName("groupOpacity");
    opacity->setRange(5, 100);
    opacity->setValue(100);
    form->addRow("不透明度", opacity);
    list = new QListView;
    list->setObjectName("displayItems");
    list->setUniformItemSizes(true);
    list->setAlternatingRowColors(true);
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list->setModel(this);
    list->setFixedHeight(142);
    layout->addWidget(list);
    auto tip = new QLabel(
        "单击选择 · Shift 追加 · Ctrl 移除\n中键完成选择，Esc 清除选择");
    layout->addWidget(tip);
    QHBoxLayout *line = nullptr;
    QStringList names = {"移除", "替换 / 隔离", "添加", "全部", "撤销", "重做"};
    QStringList keys = {"Remove", "Replace", "Add", "All", "Undo", "Redo"};
    for (int i = 0; i < 6; i++) {
      if (!(i % 3)) {
        line = new QHBoxLayout;
        layout->addLayout(line);
      }
      auto btn = new QPushButton(names[i]);
      line->addWidget(btn);
      btn->setObjectName("group" + keys[i]);
      if (i == 4)
        undo = btn;
      if (i == 5)
        redo = btn;
      connect(btn, &QPushButton::clicked, this, [this, i] { change(i); });
    }
    connect(list->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, [this] {
              if (!changing)
                mark();
            });
    connect(kind, &QComboBox::currentIndexChanged, this,
            [this] { resetLayer(); });
    connect(opacity, &QSlider::valueChanged, this, [this](int n) {
      base->GetProperty()->SetOpacity(n * .01);
      render();
    });
    resetLayer();
  }
  bool filtered() const { return !hidden.empty() || opacity->value() != 100; }
  void clearPick() {
    list->clearSelection();
    mark();
  }
  bool cancelPick() {
    if (selected.empty())
      return false;
    clearPick();
    return true;
  }
  QJsonObject capture() const {
    QJsonArray visible;
    for (auto id : ids)
      if (!hidden.contains(id))
        visible.append(QString::number(id));
    return {{"layer", layer()}, {"ids", visible}};
  }
  bool apply(const QJsonObject &record) {
    int target = kind->findData(record.value("layer").toInt(-1));
    auto members = record.value("ids").toArray();
    if (target < 0 || members.empty())
      return false;
    int old = kind->currentIndex();
    kind->setCurrentIndex(target);
    QSet<vtkIdType> keep;
    for (auto value : members) {
      bool ok = false;
      auto id = value.toString().toLongLong(&ok);
      if (!ok || !lookup.contains(id)) {
        kind->setCurrentIndex(old);
        return false;
      }
      keep.insert(id);
    }
    selected = keep;
    change(1);
    clearPick();
    return true;
  }
  ~CaeDisplayGroup() override {
    changing = true;
    if (list)
      list->setModel(nullptr);
    vtkMapper::SetResolveCoincidentTopology(savedOffset);
    for (auto actor : {base, marked, hover})
      renderer->RemoveActor(actor);
    for (auto actor : saved)
      actor->VisibilityOn();
    renderer->GetActiveCamera()->DeepCopy(previous);
    if (renderer->GetRenderWindow())
      render();
  }
  bool eventOnView(QWidget *view, QEvent *event) {
    if (event->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
      clearPick();
      return true;
    }
    if (event->type() == QEvent::Leave) {
      hot = -1;
      hover->VisibilityOff();
      summary();
      render();
      return false;
    }
    bool move = event->type() == QEvent::MouseMove;
    if (!move && event->type() != QEvent::MouseButtonPress)
      return false;
    auto e = static_cast<QMouseEvent *>(event);
    if (move && e->buttons() != Qt::NoButton)
      return false;
    if (!move && e->button() == Qt::MiddleButton) {
      hot = -1;
      hover->VisibilityOff();
      summary();
      render();
      list->setFocus();
      return true;
    }
    if (!move && e->button() != Qt::LeftButton)
      return false;

    picker->SetTolerance(layer() == Node || layer() == Vertex ? .007 : .003);
    auto size = renderer->GetRenderWindow()->GetSize();
    auto p = e->position();
    picker->Pick(p.x() * size[0] / view->width(),
                 size[1] - 1 - p.y() * size[1] / view->height(), 0, renderer);
    auto tag = shown.value(picker->GetCellId(), -1);
    if (move) {
      if (hot != tag) {
        hot = tag;
        if (hot >= 0) {
          QSet<vtkIdType> one{hot};
          paint(hover, subset(&one));
        } else
          hover->VisibilityOff();
        summary();
        render();
      }
      return true;
    }
    if (tag >= 0) {
      auto idx = index(lookup.value(tag));
      auto op = e->modifiers() & Qt::ControlModifier
                    ? QItemSelectionModel::Deselect
                : e->modifiers() & Qt::ShiftModifier
                    ? QItemSelectionModel::Select
                    : QItemSelectionModel::ClearAndSelect;
      list->selectionModel()->select(idx, op | QItemSelectionModel::Rows);
      list->scrollTo(idx);
    } else if (!e->modifiers())
      list->clearSelection();
    return true;
  }
};
} // namespace gmp
