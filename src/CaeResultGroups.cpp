#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeComplexField.h"
#include "CaeElementReader.h"
#include "CaeViewports.h"
#include "gmp/IconFactory.h"
#include "gmp/ResultViewport.h"
#include <cmath>
#include <vtkActor.h>
#include <vtkCompositeDataGeometryFilter.h>
#include <vtkExodusIIReader.h>
#include <vtkMultiBlockDataSet.h>
#include <vtkPolyData.h>
#include <vtkScalarBarActor.h>

namespace gmp {
namespace {
constexpr int GroupsFolder = QTreeWidgetItem::UserType + 670;
constexpr int SavedGroup = GroupsFolder + 1;
using Sets = QMap<QString, QSet<QString>>;
QPushButton *control(QBoxLayout *row, QString label, QString id,
                     std::function<void()> run) {
  auto b = new QPushButton(label);
  b->setObjectName(id);
  b->setAutoDefault(false);
  row->addWidget(b);
  QObject::connect(b, &QPushButton::clicked, b, std::move(run));
  return b;
}
QDialog *resultGroupPanel(QWidget *host, QString title, QString id) {
  auto d = new QDialog(host);
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setWindowTitle(title);
  d->setObjectName(id);
  d->move(host->mapToGlobal(QPoint(10, 92)));
  return d;
}
QListWidget *items(QString name) {
  auto l = new QListWidget;
  l->setObjectName(name);
  l->setSelectionMode(QAbstractItemView::ExtendedSelection);
  return l;
}
// A filter may reference a hidden field or a field different from the contour.
class ValuePanel final : public QWidget {
  QJsonObject fields;
  QLabel *caption;
  CaeXYWorkspace *workspace;
  bool phaseOnly(const QString &key) const {
    return fields[key].toObject()["complex"].toBool() &&
           workspace->numericForm().mode == history::NumericForm::Phase;
  }
  void updateCaption() {
    auto name = description(field, component);
    if (fields[field].toObject()["complex"].toBool())
      name += " · " + workspace->numericForm().label();
    caption->setText(name);
  }
  QString field;
  int component = 0;
  QComboBox *mode;
  QLineEdit *low, *high;
  QString description(const QString &key, int index) const {
    auto labels = fields[key].toObject()["labels"].toArray();
    auto name = key.mid(2);
    if (index < -1) {
      static const QStringList labels{"Mises",      "Tresca",   "压力",
                                      "第三不变量", "最大主值", "中间主值",
                                      "最小主值"};
      return name + " · " + labels.at(-index - 2);
    }
    if (index < 0)
      return name + " · 合量";
    return labels.isEmpty() ? name : labels.at(index).toString();
  }
  void choose() {
    auto dialog = resultGroupPanel(window(), "场输出", "groupFieldDialog");
    auto layout = new QVBoxLayout(dialog);
    auto tabs = new QTabWidget;
    auto page = new QWidget;
    auto grid = new QHBoxLayout(page);
    auto variables = items("groupVariables"),
         components = items("groupComponents");
    for (auto list : {variables, components}) {
      list->setSelectionMode(QAbstractItemView::SingleSelection);
      grid->addWidget(list);
    }
    tabs->addTab(page, "主变量");
    layout->addWidget(tabs);
    for (auto key : fields.keys()) {
      auto row = new QListWidgetItem(
          key.mid(2) + (key.startsWith("P:") ? " · 节点" : " · 单元节点"),
          variables);
      row->setData(Qt::UserRole, key);
    }
    auto update = [=] {
      components->clear();
      if (!variables->currentItem())
        return;
      auto key = variables->currentItem()->data(Qt::UserRole).toString();
      auto info = fields[key].toObject();
      auto add = [&](int i) {
        auto row = new QListWidgetItem(description(key, i), components);
        row->setData(Qt::UserRole, i);
        if (key == field && component == i)
          components->setCurrentItem(row);
      };
      if (!phaseOnly(key) && info["vector"].toBool())
        add(-1);
      auto supported = info["invariants"].toArray();
      for (int i = 0; i < int(std::size(resultValue::invariants)); ++i)
        if (!phaseOnly(key) &&
            supported.contains(QString::fromLatin1(resultValue::invariants[i])))
          add(-2 - i);
      for (int i = 0; i < std::max(1, int(info["labels"].toArray().size()));
           ++i)
        add(i);
      if (!components->currentItem())
        components->setCurrentRow(0);
    };
    connect(variables, &QListWidget::currentRowChanged, dialog, update);
    connect(workspace, &CaeXYWorkspace::numericFormChanged, dialog, update);
    variables->setCurrentRow(fields.keys().indexOf(field));
    auto actions = new QHBoxLayout;
    layout->addLayout(actions);
    control(actions, "确定", "groupFieldOK", [=] {
      if (!variables->currentItem() || !components->currentItem())
        return;
      field = variables->currentItem()->data(Qt::UserRole).toString();
      component = components->currentItem()->data(Qt::UserRole).toInt();
      updateCaption();
      dialog->accept();
    });
    control(actions, "取消", "groupFieldCancel", [=] { dialog->reject(); });
    dialog->resize(410, 310);
    dialog->open();
  }

public:
  ValuePanel(QJsonObject catalog, QString current, int index,
             CaeXYWorkspace *repo)
      : fields(catalog), workspace(repo) {
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto line = new QHBoxLayout;
    field = fields.contains(current) ? current : fields.keys().value(0);
    auto info = fields[field].toObject();
    if (info["vector"].toBool())
      component = (current == field && index >= 0 &&
                   index < info["labels"].toArray().size())
                      ? index
                      : -1;
    caption = new QLabel;
    auto refresh = [this] {
      if (component < 0 && phaseOnly(field))
        component = 0;
      updateCaption();
    };
    refresh();
    connect(workspace, &CaeXYWorkspace::numericFormChanged, this, refresh);
    caption->setObjectName("groupValueName");
    caption->setWordWrap(true);
    line->addWidget(caption, 1);
    control(line, "场输出…", "groupFieldOutput", [this] { choose(); });
    layout->addLayout(line);
    auto form = new QFormLayout;
    layout->addLayout(form);
    mode = new QComboBox;
    mode->setObjectName("groupBoundType");
    mode->addItems({"范围内", "范围外", "大于", "小于"});
    low = new QLineEdit;
    high = new QLineEdit;
    low->setObjectName("groupMinimum");
    high->setObjectName("groupMaximum");
    form->addRow("类型", mode);
    form->addRow("最小值", low);
    form->addRow("最大值", high);
    connect(mode, &QComboBox::currentIndexChanged, this, [this](int i) {
      low->setEnabled(i != 3);
      high->setEnabled(i != 2);
    });
    auto note = new QLabel("在当前帧的全部对象中筛选。范围内包含两个端点。");
    note->setWordWrap(true);
    layout->addWidget(note);
    layout->addStretch();
  }
  QString rule(bool nodes) const {
    bool a = true, b = true;
    auto min = low->isEnabled() ? low->text().trimmed().toDouble(&a) : 0.;
    auto max = high->isEnabled() ? high->text().trimmed().toDouble(&b) : 0.;
    if (!a || !b || !std::isfinite(min) || !std::isfinite(max) ||
        (mode->currentIndex() < 2 && min > max))
      return {};
    QJsonObject spec{{"field", field}, {"component", component},
                     {"nodes", nodes}, {"mode", mode->currentIndex()},
                     {"min", min},     {"max", max}};
    if (component < -1) {
      spec["component"] = -2;
      spec["invariant"] =
          QString::fromLatin1(resultValue::invariants[-component - 2]);
    }
    return "R:" + QString::fromUtf8(
                      QJsonDocument(spec).toJson(QJsonDocument::Compact));
  }
};

QStringList chosen(QListWidget *list) {
  QStringList values;
  for (auto row : list->selectedItems())
    if (!row->isHidden())
      values << row->text();
  return values;
}
using Members = QSet<QString>;
// Store names instead of pre-solve node tags. Mesh generators and Exodus
// may renumber points, even when their coordinates are unchanged.
static QMap<QString, int> tieSets(vtkExodusIIReader *r) {
  QMap<QString, int> sets;
  if (!r)
    return sets;
  QSet<QString> blocks;
  for (int i = 0; i < r->GetNumberOfElementBlockArrays(); ++i)
    blocks.insert(QString::fromUtf8(r->GetElementBlockArrayName(i)));
  if (!blocks.contains("gmp_main") || !blocks.contains("gmp_secondary")) {
    // Node-to-surface ties do not generate mortar blocks. Identify the
    // two displacement spaces before interpreting reserved internal sets.
    QSet<QString> fields;
    for (int i = 0; i < r->GetNumberOfPointResultArrays(); ++i)
      fields.insert(QString::fromUtf8(r->GetPointResultArrayName(i)));
    for (auto axis : {"x", "y", "z"})
      if (!fields.contains(QString("disp_") + axis) ||
          !fields.contains(QString("disp_") + axis + "_f"))
        return sets;
  }
  for (int i = 0; i < r->GetNumberOfNodeSetArrays(); ++i) {
    auto name = QString::fromUtf8(r->GetNodeSetArrayName(i));
    if (name != "gmp_tied" && name != "gmp_untied" && name != "gmp_shared")
      continue;
    if (sets.contains(name))
      return {};
    if (r->GetNumberOfEntriesInObject(vtkExodusIIReader::NODE_SET, i) > 0)
      sets[name] = i;
  }
  return sets;
}

// A sequence of operands and postfix operations keeps nested saved groups
// independent of name changes. No references to mutable library entries.
bool simpleMember(const QString &key) {
  return key.size() >= 3 &&
         (key.startsWith("I:") || key.startsWith("B:") || key == "T:gmp_tied" ||
          key == "T:gmp_untied" || key == "T:gmp_shared" ||
          (key.startsWith("R:") && resultValue::valid(key)) ||
          ((key.startsWith("E:") || key.startsWith("N:")) &&
           key.section(':', 1, 1).toInt() > 0 &&
           !key.section(':', 2).isEmpty()));
}
bool validExpression(const QString &key) {
  if (!key.startsWith("D:"))
    return false;
  const auto code = QJsonDocument::fromJson(key.mid(2).toUtf8()).array();
  int depth = 0;
  for (auto token : code) {
    if (token.isArray()) {
      const auto terms = token.toArray();
      if (terms.empty())
        return false;
      for (auto term : terms)
        if (!simpleMember(term.toString()))
          return false;
      ++depth;
    } else {
      auto op = token.toString();
      if (op == "invert" && depth > 0)
        continue;
      if (depth < 2 || (op != "add" && op != "remove" && op != "intersect" &&
                        op != "either"))
        return false;
      --depth;
    }
  }
  return depth == 1;
}
bool hasRules(const Members &members) {
  for (const auto &key : members)
    if (key.startsWith("R:") || key.startsWith("D:"))
      return true;
  return false;
}
QJsonArray expression(const Members &members) {
  QJsonArray code, plain;
  auto keys = members.values();
  std::sort(keys.begin(), keys.end());
  for (const auto &key : keys) {
    if (!key.startsWith("D:")) {
      plain.append(key);
      continue;
    }
    const bool combine = !code.empty();
    auto nested = QJsonDocument::fromJson(key.mid(2).toUtf8()).array();
    for (auto step : nested)
      code.append(step);
    if (combine)
      code.append("add");
  }
  if (!plain.empty()) {
    const bool combine = !code.empty();
    code.append(plain);
    if (combine)
      code.append("add");
  }
  return code;
}
Members combineGroups(const Members &left, const Members &right, QString op) {
  auto code = expression(left);
  const auto tail = expression(right);
  for (auto token : tail)
    code.append(token);
  code.append(op);
  return {"D:" + QString::fromUtf8(
                     QJsonDocument(code).toJson(QJsonDocument::Compact))};
}

QString elementKey(const QString &owner, int label) {
  return "E:" + QString::number(label) + ":" + owner;
}
QString nodeKey(const QString &owner, int label) {
  return "N:" + QString::number(label) + ":" + owner;
}
bool hasNodes(const Members &items) {
  return std::any_of(items.cbegin(), items.cend(),
                     [](const auto &key) { return key.startsWith("N:"); });
}
// Vertex set rows use the original file order. Persist only (instance,label).
struct NodeCatalog {
  QStringList owners;
  QJsonArray labels;
  explicit NodeCatalog(const QJsonObject &data)
      : labels(data["node_labels"].toArray()) {
    for (auto name : data["node_owners"].toArray())
      owners.append("I:" + name.toString());
  }
  template <class F> void visit(F accept) const {
    vtkIdType row = 0;
    for (int i = 0; i < owners.size(); ++i) {
      const auto owner = owners[i].mid(2);
      for (auto id : labels.at(i).toArray())
        accept(row++, nodeKey(owner, id.toInt()));
    }
  }
};
bool hasElements(const Members &items) {
  return std::any_of(items.cbegin(), items.cend(),
                     [](const auto &key) { return key.startsWith("E:"); });
}
// Whole instances stay compact until a Boolean operation mixes both levels.
Members expandInstances(Members items, const QStringList &keys,
                        const QJsonArray &blocks) {
  const auto whole = items;
  for (int i = 0; i < keys.size(); ++i) {
    if (!whole.contains(keys[i]))
      continue;
    items.remove(keys[i]);
    const auto owner = keys[i].mid(2);
    for (const auto &label : blocks.at(i).toArray())
      items.insert(elementKey(owner, label.toInt()));
  }
  return items;
}
Members matchingLabels(const QString &text, const QString &owner,
                       const QStringList &keys, const QJsonArray &blocks,
                       bool nodes = false) {
  struct Range {
    int first, last, step;
  };
  QVector<Range> ranges;
  for (const auto &token : text.split(',')) {
    const auto numbers = token.split(':');
    int first = numbers.first().toInt();
    int last = numbers.size() > 1 ? numbers[1].toInt() : first;
    int step = numbers.size() > 2 ? numbers[2].toInt() : 1;
    if (numbers.size() > 3 || first < 1 || last < first || step < 1)
      return {};
    ranges.append({first, last, step});
  }
  Members result;
  // Scan actual ODB labels. Never allocate a range up to an arbitrary input ID.
  for (int i = 0; i < keys.size(); ++i) {
    if (keys[i] != "I:" + owner)
      continue;
    for (auto number : blocks.at(i).toArray()) {
      int label = number.toInt();
      for (auto r : ranges)
        if (label >= r.first && label <= r.last &&
            (label - r.first) % r.step == 0) {
          result.insert(nodes ? nodeKey(owner, label)
                              : elementKey(owner, label));
          break;
        }
    }
  }
  return result;
}
bool validName(QString name) {
  return !name.isEmpty() && name.size() <= 80 && name.trimmed() == name &&
         !name.contains(QRegularExpression("[\\x00-\\x1f]"));
}
void nameGroup(QDialog *owner, const Sets &library, QString title,
               QString initial, std::function<void(QString)> accept) {
  auto d = resultGroupPanel(owner, title, "groupNameDialog");
  d->setWindowModality(Qt::WindowModal);
  auto l = new QVBoxLayout(d);
  auto field = new QLineEdit(initial);
  field->setObjectName("resultGroupName");
  field->setMaxLength(80);
  l->addWidget(new QLabel("名称"));
  l->addWidget(field);
  auto error = new QLabel;
  error->setObjectName("groupNameError");
  l->addWidget(error);
  auto buttons = new QHBoxLayout;
  l->addLayout(buttons);
  control(buttons, "确定", "groupNameOK", [=, &library] {
    auto name = field->text().trimmed();
    if (!validName(name) || library.contains(name)) {
      error->setText("请输入未使用的显示组名称");
      field->selectAll();
      return;
    }
    accept(name);
    d->accept();
  })->setDefault(true);
  control(buttons, "取消", "groupNameCancel", [=] { d->reject(); });
  d->resize(300, d->sizeHint().height());
  d->open();
  field->selectAll();
}
} // namespace

// Persist instance names, not transient file paths, flattened point indices or
// block offsets. An ODB instance can span several element families.
QStringList CaeViewports::blockKeys(VtkViewer *v) const {
  QStringList keys;
  if (!v || v->mode_ != VtkViewer::DataMode::Exodus || !v->reader_)
    return keys;
  auto r = v->reader_.GetPointer();
  const auto odb = odbFiles.value(v->current_file());
  auto owners =
      odb ? odb->params.value("block_instances").toStringList() : QStringList{};
  for (int i = 0; i < r->GetNumberOfElementBlockArrays(); ++i) {
    int id = r->GetObjectId(vtkExodusIIReader::ELEM_BLOCK, i);
    if (odb) {
      if (id < 1 || id > owners.size() || owners[id - 1].isEmpty())
        return {};
      keys << "I:" + owners[id - 1];
    } else {
      const char *name = r->GetElementBlockArrayName(i);
      keys << QString("B:%1:%2").arg(id).arg(
          QString::fromUtf8(name ? name : ""));
    }
  }
  return keys;
}

CaeViewports::Members CaeViewports::definitions(const GroupPlot &plot) const {
  auto result = plot.items;
  for (const auto &id : plot.names)
    result.unite(resultGroups.value(id));
  return result;
}

void CaeViewports::saveProbeGroup(QDialog *dialog, const QSet<QString> &keys) {
  if (keys.isEmpty())
    return;
  nameGroup(dialog, resultGroups, "创建显示组", {}, [this, keys](QString name) {
    resultGroups.insert(name, keys);
    w->refresh_results_navigation();
    updateGroupPlots();
  });
}

void CaeViewports::syncGroupHistory() {
  if (!undoGroup)
    return;
  const auto history = groupHistory.value(w->viewer_);
  undoGroup->defaultAction()->setEnabled(!history.undo.isEmpty());
  redoGroup->defaultAction()->setEnabled(!history.redo.isEmpty());
}
CaeViewports::GroupPlot CaeViewports::snapshotGroup(VtkViewer *v) const {
  auto p = groupPlots.value(v);
  // A deleted or edited group must not rewrite an earlier undo step.
  if (!p.all && !p.names.isEmpty())
    return {false, definitions(p), {}};
  return p;
}
QList<VtkViewer *> CaeViewports::groupPeers() const {
  QList<VtkViewer *> views;
  if (!shareGroups ||
      (groupEditor && groupEditor->property("editingGroup").toBool()) ||
      w->module_tabs_->currentIndex() != 11)
    return views;
  for (auto id : peers.keys()) {
    auto peer = peers.value(id);
    if (linked(id) && peer.module == 11 && !blockKeys(peer.viewer).empty())
      views << peer.viewer;
  }
  return views;
}

// Apply the same operation, never the source viewport's already clipped result.
bool CaeViewports::applyGroupOp(VtkViewer *v, const QString &op, Members set) {
  auto keys = blockKeys(v);
  auto plot = groupPlots.value(v);
  auto base = plot.all ? resolved(plot, keys, v) : definitions(plot);
  if (op == "添加")
    set.unite(base);
  else if (op != "替换") {
    // Complement is unary, including Either with the All item.
    if (op == "反转")
      set.clear();
    const bool dynamic = hasRules(base) || hasRules(set);
    set = combineGroups(base, set,
                        op == "反转"   ? "invert"
                        : op == "移除" ? "remove"
                        : op == "相交" ? "intersect"
                                       : "either");
    // Keep an expression for an empty result, distinct from invalid input.
    if (!dynamic) {
      bool valid = false;
      auto fixed = resolved({false, set, {}}, keys, v, &valid);
      if (!valid)
        return false;
      if (!fixed.isEmpty())
        set = fixed;
    }
  }
  return changeGroup(v, {false, set, {}});
}
bool CaeViewports::changeGroup(VtkViewer *v, const GroupPlot &plot) {
  cancelGroupPick();
  auto before = snapshotGroup(v);
  if (!displayResultGroup(v, plot))
    return false;
  auto &history = groupHistory[v];
  history.undo.append(before);
  history.redo.clear();
  syncGroupHistory();
  if (v == w->viewer_ && groupSummary)
    groupSummary();
  return true;
}
void CaeViewports::stepGroup(bool redo) {
  cancelGroupPick();
  auto v = w->viewer_;
  auto &history = groupHistory[v];
  auto &from = redo ? history.redo : history.undo;
  auto &to = redo ? history.undo : history.redo;
  if (from.empty() || w->cae_xy_->plotting())
    return;
  auto before = snapshotGroup(v);
  if (!displayResultGroup(v, from.last()))
    return;
  from.removeLast();
  to.append(before);
  syncGroupHistory();
  if (groupSummary)
    groupSummary();
}

void CaeViewports::refreshValueGroup(VtkViewer *v) {
  const auto plot = groupPlots.value(v);
  if (plot.all)
    return;
  if (hasRules(definitions(plot)))
    displayResultGroup(v, plot);
}

// The visible surface can be empty at one angle. Use the database catalog
// and the actual expression, including named groups and Boolean operands.
bool CaeViewports::complexGroup(VtkViewer *v, bool invariantsOnly) const {
  const auto plot = groupPlots.value(v);
  if (plot.all)
    return false;
  const auto odb = odbFiles.value(v->current_file());
  if (!odb)
    return false;
  const auto members = definitions(plot);
  if (!hasRules(members))
    return false;
  const auto fields = odb->elements["value_fields"].toObject();
  for (auto token : expression(members))
    for (auto term : token.toArray()) {
      const auto key = term.toString();
      if (!key.startsWith("R:"))
        continue;
      const auto rule = QJsonDocument::fromJson(key.mid(2).toUtf8()).object();
      if ((!invariantsOnly || rule["component"].toInt() < 0) &&
          fields[rule["field"].toString()].toObject()["complex"].toBool())
        return true;
    }
  return false;
}

bool CaeViewports::groupAllowsPhase() const {
  for (auto v : groupPlots.keys())
    if (complexGroup(v, true))
      return false;
  return true;
}

void CaeViewports::setValueOptions(resultValue::Options next) {
  valueOptions = next;
  for (auto v : groupPlots.keys()) {
    if (harmonic && scaled.contains(v) && complexGroup(v))
      drawScale(v);
    else
      refreshValueGroup(v);
  }
}

CaeViewports::Members CaeViewports::resolved(const GroupPlot &plot,
                                             const QStringList &keys,
                                             VtkViewer *v,
                                             bool *evaluated) const {
  if (evaluated)
    *evaluated = false;
  Members available(keys.begin(), keys.end());
  if (plot.all)
    return available;
  const auto members = definitions(plot);
  const auto odb = odbFiles.value(v->current_file());
  const auto blocks = odb ? odb->elements["labels"].toArray() : QJsonArray{};
  struct Selection {
    Members items;
    bool explicitNodes = false;
  };
  // The session form remains the static choice even during playback.
  // Only participating panes evaluate their rules at the displayed angle.
  auto form = w->cae_xy_->numericForm();
  if (harmonic && scaled.contains(v))
    form = {history::NumericForm::AtAngle,
            sequence.angle(movieOptions.fullCycle)};
  auto operand = [&](const Members &terms, Selection &out) {
    out.items = terms & available;
    for (const auto &term : terms)
      if (term.startsWith("T:")) {
        if (odb || !tieSets(v->reader_).contains(term.mid(2)))
          return false;
        out.items.insert(term);
      }
    for (const auto &term : terms) {
      if (!term.startsWith("R:"))
        continue;
      if (!odb || !resultValue::evaluate(
                      *odb, term, v->current_time_step_index(), valueOptions,
                      form, ComplexGeometry::SafeDownCast(v->geom_), out.items))
        return false;
      out.explicitNodes |= QJsonDocument::fromJson(term.mid(2).toUtf8())
                               .object()["nodes"]
                               .toBool();
    }
    if (odb && hasNodes(terms)) {
      out.explicitNodes = true;
      NodeCatalog(odb->elements).visit([&](vtkIdType, const QString &key) {
        if (terms.contains(key))
          out.items.insert(key);
      });
    }
    if (odb && hasElements(terms))
      for (int i = 0; i < keys.size(); ++i) {
        if (out.items.contains(keys[i]))
          continue;
        auto owner = keys[i].mid(2);
        for (auto label : blocks.at(i).toArray()) {
          auto key = elementKey(owner, label.toInt());
          if (terms.contains(key))
            out.items.insert(key);
        }
      }
    return true;
  };
  if (!std::any_of(members.cbegin(), members.cend(),
                   [](const QString &key) { return key.startsWith("D:"); })) {
    Selection result;
    if (!operand(members, result))
      return {};
    if (evaluated)
      *evaluated = hasRules(members);
    return result.items;
  }
  QVector<Selection> stack;
  const auto code = expression(members);
  for (auto token : code) {
    if (token.isArray()) {
      Members terms;
      for (auto term : token.toArray())
        terms.insert(term.toString());
      Selection value;
      if (!operand(terms, value))
        return {};
      stack.append(std::move(value));
      continue;
    }
    if (token.toString() == "invert" && !stack.isEmpty()) {
      auto &value = stack.last();
      Members universe = available;
      if (!odb && (value.items.contains("T:gmp_tied") ||
                   value.items.contains("T:gmp_untied") ||
                   value.items.contains("T:gmp_shared"))) {
        if ((value.items & available).isEmpty())
          universe.clear();
        for (const auto &name : tieSets(v->reader_).keys())
          universe.insert("T:" + name);
      }
      if (value.explicitNodes) {
        if (!odb)
          return {};
        // A pure node group is complemented against all nodes, including
        // orphan nodes. Mixed groups also complement their element subset.
        if (!hasElements(value.items) && (value.items & available).empty())
          universe.clear();
        NodeCatalog(odb->elements).visit([&](vtkIdType, const QString &key) {
          universe.insert(key);
        });
      }
      if (hasElements(value.items)) {
        universe = expandInstances(universe, keys, blocks);
        value.items = expandInstances(value.items, keys, blocks);
      }
      value.items = universe - value.items;
      continue;
    }
    if (stack.size() < 2)
      return {};
    auto right = stack.takeLast();
    auto &left = stack.last();
    const auto op = token.toString();
    if (op == "add")
      left.items.unite(right.items);
    else {
      if (right.explicitNodes && !left.explicitNodes && !left.items.empty()) {
        Members nodes;
        if (!odb || !resultValue::connectedNodes(*odb, left.items, nodes))
          return {};
        left.items.unite(nodes);
      }
      if (hasElements(left.items) || hasElements(right.items)) {
        left.items = expandInstances(left.items, keys, blocks);
        right.items = expandInstances(right.items, keys, blocks);
      }
      if (op == "remove")
        left.items.subtract(right.items);
      else if (op == "intersect")
        left.items.intersect(right.items);
      else if (op == "either")
        left.items = (left.items - right.items) | (right.items - left.items);
      else
        return {};
    }
    left.explicitNodes |= right.explicitNodes;
  }
  if (stack.size() != 1)
    return {};
  if (evaluated)
    *evaluated = true;
  return stack.first().items;
}

bool CaeViewports::displayResultGroup(VtkViewer *v, const GroupPlot &plot) {
  auto keys = blockKeys(v);
  bool evaluated = false;
  auto selected = resolved(plot, keys, v, &evaluated);
  if (selected.isEmpty() && !evaluated)
    return false;
  auto r = CaeElementReader::SafeDownCast(v->reader_);
  if (!r || !v->actor_)
    return false;
  constexpr int block = vtkExodusIIReader::ELEM_BLOCK;
  auto odb = odbFiles.value(v->current_file());
  auto blocks = odb ? odb->elements["labels"].toArray() : QJsonArray{};
  CaeElementReader::Indices points;
  const auto beforePoints = r->nodeRows();
  if (odb && hasNodes(selected)) {
    if (!r->GetGenerateImplicitNodeIdArray())
      return false;
    NodeCatalog(odb->elements).visit([&](vtkIdType row, const QString &key) {
      if (selected.contains(key))
        points.push_back(row);
    });
  }
  CaeElementReader::Rows rows;
  const auto beforeRows = r->cellRows();
  QVector<bool> before, enabled;
  const bool partial = hasElements(selected);
  for (int i = 0; i < keys.size(); ++i) {
    before.append(bool(r->GetObjectStatus(block, i)));
    bool whole = selected.contains(keys[i]);
    if (!whole && partial) {
      const int id = r->GetObjectId(block, i);
      auto labels = blocks.at(id - 1).toArray();
      auto owner = keys[i].mid(2);
      auto &keep = rows[id];
      for (int j = 0; j < labels.size(); ++j)
        if (selected.contains(elementKey(owner, labels.at(j).toInt())))
          keep.push_back(j);
      whole = !keep.empty();
      if (!whole || keep.size() == size_t(labels.size()))
        rows.erase(id);
    }
    enabled.append(whole);
  }
  const auto internal = odb ? QMap<QString, int>{} : tieSets(r);
  constexpr int nodeSet = vtkExodusIIReader::NODE_SET;
  for (auto it = internal.cbegin(); it != internal.cend(); ++it) {
    before.append(bool(r->GetObjectStatus(nodeSet, it.value())));
    enabled.append(selected.contains("T:" + it.key()));
  }
  if (before != enabled || beforeRows != rows || beforePoints != points) {
    auto change = [&](const auto &active, const auto &filter,
                      const auto &vertices) {
      for (int i = 0; i < keys.size(); ++i)
        r->SetObjectStatus(block, i, active[i]);
      int pos = keys.size();
      bool showNodes = !vertices.empty();
      for (int index : internal) {
        bool on = active[pos++];
        r->SetObjectStatus(nodeSet, index, on);
        showNodes |= on;
      }
      if (!internal.isEmpty() || r->nodeRows().empty() != vertices.empty()) {
        auto prop = v->actor_->GetProperty();
        prop->SetPointSize(showNodes ? 12 : 1);
        prop->SetRenderPointsAsSpheres(showNodes);
      }
      r->selectRows(filter, vertices);
      v->update_pipeline();
    };
    v->result_probe_id_ = -1;
    v->result_path_point_ids_.clear();
    if (selected.isEmpty()) {
      v->setProperty("resultGroupEmptyField", v->array_combo_->currentData());
      v->setProperty("resultGroupEmptyComponent",
                     v->result_viewport_->primary_component());
    }
    change(enabled, rows, points);
    if (!selected.isEmpty() && !v->geom_->GetOutput()->GetNumberOfPoints()) {
      change(before, beforeRows, beforePoints);
      return false;
    }
    if (selected.isEmpty()) {
      v->scalar_bar_->VisibilityOff();
    } else if (auto previous = v->property("resultGroupEmptyField");
               previous.isValid()) {
      const int index = v->array_combo_->findData(previous);
      if (index >= 0) {
        v->array_combo_->setCurrentIndex(index);
        const auto component = v->property("resultGroupEmptyComponent");
        if (component.isValid() && component.toInt() >= 0)
          v->result_viewport_->select_component(component.toInt());
      }
      v->setProperty("resultGroupEmptyField", {});
      v->setProperty("resultGroupEmptyComponent", {});
    }
    refreshCoordinateSystem(v);
    drawSymbols(v);
    v->renderer_->ResetCameraClippingRange();
    v->render_window_->Render();
    if (v == w->viewer_)
      syncFieldBar();
  }
  if (plot.all)
    groupPlots.remove(v);
  else
    groupPlots.insert(v, plot);
  return true;
}

void CaeViewports::updateGroupPlots() {
  for (auto v : groupPlots.keys()) {
    auto p = groupPlots.value(v);
    if (!displayResultGroup(v, p))
      displayResultGroup(v, {});
  }
}

void CaeViewports::editResultGroup(QString editing) {
  cancelGroupPick();
  auto v = w->viewer_;
  auto keys = blockKeys(v);
  if (keys.empty() || w->cae_xy_->plotting()) {
    w->statusBar()->showMessage("请先打开场结果。", 4000);
    return;
  }
  if (groupEditor) {
    groupEditor->raise();
    return;
  }
  endMovie();
  const bool edit = !editing.isEmpty();
  auto original = groupPlots.value(v);
  const auto priorHistory = groupHistory.value(v);
  if (edit && !displayResultGroup(v, {false, {}, {editing}})) {
    w->statusBar()->showMessage("此结果中没有匹配的成员。", 4000);
    return;
  }
  if (groupManager)
    groupManager->hide();
  auto d = resultGroupPanel(w, edit ? "编辑显示组 · " + editing : "创建显示组",
                            "resultGroupEditor");
  groupEditor = d;
  d->setProperty("editingGroup", edit);
  if (edit) {
    groupHistory.remove(v);
    syncGroupHistory();
  }
  auto layout = new QVBoxLayout(d);
  auto split = new QHBoxLayout;
  layout->addLayout(split);
  auto left = new QVBoxLayout, right = new QVBoxLayout;
  split->addLayout(left, 2);
  split->addLayout(right, 3);
  auto kind = items("resultGroupKind");
  kind->setSelectionMode(QAbstractItemView::SingleSelection);
  kind->addItems({"全部", keys.first().startsWith("I:") ? "部件实例" : "单元块",
                  "显示组"});
  const auto odb = odbFiles.value(v->current_file());
  const auto elements = odb ? odb->elements : QJsonObject{};
  const auto blocks = elements["labels"].toArray();
  if (!blocks.isEmpty() && blocks.size() == keys.size())
    kind->addItem("单元");
  const NodeCatalog nodes(elements);
  auto internal = odb ? QMap<QString, int>{} : tieSets(v->reader_);
  if (!nodes.labels.isEmpty() || !internal.isEmpty())
    kind->addItem("节点");
  auto internalRow = [=] {
    return !internal.isEmpty() && kind->currentRow() == 3;
  };
  kind->setFixedHeight(124);
  left->addWidget(new QLabel("项目"));
  left->addWidget(kind);
  left->addWidget(new QLabel("方法"));
  auto method = new QListWidget;
  method->setObjectName("resultGroupMethod");
  left->addWidget(method);
  auto numbers = new QWidget;
  auto form = new QVBoxLayout(numbers);
  form->setContentsMargins(0, 0, 0, 0);
  auto owner = new QComboBox;
  owner->setObjectName("resultGroupInstance");
  for (const auto &key : keys)
    if (owner->findText(key.mid(2)) < 0)
      owner->addItem(key.mid(2));
  auto labels = new QLineEdit;
  labels->setObjectName("resultGroupLabels");
  labels->setPlaceholderText("1, 5:20, 31:61:5");
  form->addWidget(new QLabel("部件实例"));
  form->addWidget(owner);
  form->addWidget(new QLabel("标签"));
  form->addWidget(labels);
  form->addWidget(new QLabel("逗号分隔，范围可指定增量"));
  form->addStretch();
  right->addWidget(numbers);
  const auto catalog = elements["value_fields"].toObject();
  auto values =
      new ValuePanel(catalog, v->array_combo_->currentData().toString(),
                     v->result_viewport_->primary_component(), w->cae_xy_);
  right->addWidget(values);
  auto filter = new QLineEdit;
  filter->setObjectName("resultGroupFilter");
  filter->setPlaceholderText("过滤器  *  ?");
  right->addWidget(filter);
  auto list = items("resultGroupItems");
  right->addWidget(list);
  auto picked = new QWidget;
  auto panel = new QVBoxLayout(picked);
  panel->setContentsMargins(0, 0, 0, 0);
  auto rows = items("groupPickRows");
  panel->addWidget(rows);
  auto selections = [=] {
    Members current;
    for (int i = 0; i < rows->count(); ++i)
      current.insert(rows->item(i)->data(Qt::UserRole).toString());
    return current;
  };
  auto preview = new QTimer(d);
  preview->setSingleShot(true);
  preview->setInterval(30);
  auto schedule = [=] { preview->start(); };
  auto collect = [=](bool add) {
    previewGroup(v, {});
    const auto previous = selections();
    auto restore = [=] {
      if (groupEditor == d) {
        d->show();
        d->raise();
        d->activateWindow();
        schedule();
      }
    };
    d->hide();
    beginGroupPick(
        kind->currentRow() == 4 ? 1 : 0, add ? Members{} : previous,
        [=](int, Members result) {
          if (groupEditor != d)
            return;
          if (add)
            result.unite(previous);
          rows->clear();
          auto ordered = result.values();
          std::sort(ordered.begin(), ordered.end());
          for (auto key : ordered) {
            auto item = new QListWidgetItem(
                key.section(':', 2) + " · " + key.section(':', 1, 1), rows);
            item->setData(Qt::UserRole, key);
          }
          rows->setCurrentRow(0);
          restore();
        },
        restore, "为显示组选择对象");
  };
  auto controls = new QHBoxLayout;
  panel->addLayout(controls);
  control(controls, "编辑选择…", "groupPickEdit", [=] { collect(false); });
  control(controls, "添加选择…", "groupPickAdd", [=] { collect(true); });
  control(panel, "删除选择", "groupPickDelete", [=] {
    for (auto item : rows->selectedItems())
      delete item;
  });
  right->addWidget(picked);
  auto common = new QCheckBox("仅显示联动视口的公共项");
  common->setObjectName("resultGroupCommon");
  auto highlight = new QCheckBox("在视口中高亮显示所选项");
  highlight->setObjectName("resultGroupHighlight");
  right->addWidget(common);
  right->addWidget(highlight);
  auto status = new QLabel;
  status->setObjectName("resultGroupStatus");
  status->setWordWrap(true);
  layout->addWidget(status);
  auto summary = [=] {
    auto members = resolved(groupPlots.value(v), keys, v);
    if (blocks.isEmpty()) {
      int count = 0, sets = 0;
      for (auto it = internal.cbegin(); it != internal.cend(); ++it)
        if (members.contains("T:" + it.key())) {
          count += v->reader_->GetNumberOfEntriesInObject(
              vtkExodusIIReader::NODE_SET, it.value());
          ++sets;
        }
      auto text = QString("当前视口 · 单元块 %1 / %2")
                      .arg(members.size() - sets)
                      .arg(keys.size());
      if (sets)
        text += QString(" · 已选节点 %1").arg(count);
      status->setText(text);
      return;
    }
    qsizetype n = 0, total = 0;
    for (int i = 0; i < keys.size(); ++i) {
      auto count = blocks.at(i).toArray().size();
      total += count;
      if (members.contains(keys[i]))
        n += count;
    }
    qsizetype explicitNodes = 0;
    for (const auto &key : members) {
      n += key.startsWith("E:");
      explicitNodes += key.startsWith("N:");
    }
    auto text = QString("当前视口 · 单元 %1 / %2").arg(n).arg(total);
    if (explicitNodes)
      text += QString(" · 已选节点 %1").arg(explicitNodes);
    if (members.isEmpty())
      text += " · 空显示组";
    status->setText(text);
  };
  groupSummary = [=] {
    summary();
    schedule();
  };
  connect(v->time_slider_, &QSlider::valueChanged, d, summary);
  enum Method { Labels, Type, Material, Section, Set, AllElements };
  const QStringList catalogs = {"", "types", "materials", "sections", "sets"};
  auto nodeCatalogKey = [=] {
    return method->currentItem() && method->currentItem()->text() == "内部集"
               ? QStringLiteral("internal_node_sets")
               : QStringLiteral("node_sets");
  };
  // Names are intersected independently of the members behind each name.
  auto filterItems = [=] {
    const auto targets = groupPeers();
    const int row = kind->currentRow(), how = method->currentRow();
    const bool byOwner = row >= 3 && !internalRow() && how == Labels;
    common->setVisible((!list->isHidden() || byOwner) && row != 2);
    common->setEnabled(!targets.isEmpty());
    const bool shared =
        common->isEnabled() && common->isChecked() && !common->isHidden();
    Members names;
    if (shared) {
      bool first = true;
      for (auto target : targets) {
        auto db = odbFiles.value(target->current_file());
        if (bool(db) != bool(odb))
          continue;
        QStringList available;
        if (internalRow())
          available = tieSets(target->reader_).keys();
        else if (byOwner || row == 1) {
          const auto otherKeys = row == 4 && db
                                     ? NodeCatalog(db->elements).owners
                                     : blockKeys(target);
          for (auto key : otherKeys)
            available << key.mid(2);
        } else if (db) {
          available =
              db->elements[row == 4 ? nodeCatalogKey() : catalogs.at(how)]
                  .toObject()
                  .keys();
        }
        const Members other(available.cbegin(), available.cend());
        names = first ? other : names & other;
        first = false;
      }
      if (first)
        common->setEnabled(false);
    }
    const bool narrow = shared && common->isEnabled();
    if (byOwner) {
      auto previous = owner->currentText();
      owner->clear();
      for (auto key : row == 4 ? nodes.owners : keys) {
        QString name = key.mid(2);
        if ((!narrow || names.contains(name)) && owner->findText(name) < 0)
          owner->addItem(name);
      }
      if (owner->findText(previous) >= 0)
        owner->setCurrentText(previous);
      else if (!previous.isEmpty())
        owner->setCurrentIndex(-1);
    }
    auto pattern =
        QRegularExpression::fromWildcard(filter->text(), Qt::CaseInsensitive);
    for (int i = 0; i < list->count(); ++i) {
      auto item = list->item(i);
      item->setHidden((narrow && !names.contains(item->text())) ||
                      (!filter->text().isEmpty() &&
                       !pattern.match(item->text()).hasMatch()));
      if (item->isHidden())
        item->setSelected(false);
    }
  };
  groupLinksChanged = filterItems;
  connect(link, &QAction::toggled, d, filterItems);
  connect(common, &QCheckBox::toggled, d, filterItems);
  connect(filter, &QLineEdit::textChanged, d, filterItems);
  auto updateMethod = [=] {
    const int row = kind->currentRow();
    const int how = method->currentRow();
    const bool showList =
        internalRow() || row == 1 || row == 2 ||
        (row == 3 && how > Labels && how < AllElements) ||
        (row == 4 && (how == 1 || nodeCatalogKey() == "internal_node_sets"));
    numbers->setVisible(row >= 3 && !internalRow() && how == Labels);
    const auto mode =
        method->currentItem() ? method->currentItem()->text() : QString{};
    values->setVisible(mode == "结果值");
    rows->clear();
    picked->setVisible(mode == "从视口拾取");
    if (mode == "从视口拾取")
      collect(false);
    {
      QSignalBlocker guard(filter);
      filter->clear();
    }
    filter->setVisible(showList);
    list->clear();
    list->setVisible(showList);
    if (row == 1) {
      for (int i = 0; i < owner->count(); ++i)
        list->addItem(owner->itemText(i));
    } else if (row == 2)
      list->addItems(resultGroups.keys());
    else if (internalRow()) {
      list->addItems(internal.keys());
      for (int i = 0; i < list->count(); ++i) {
        auto item = list->item(i);
        const auto n = v->reader_->GetNumberOfEntriesInObject(
            vtkExodusIIReader::NODE_SET, internal.value(item->text()));
        item->setToolTip(
            QString("%1 · %2 个节点")
                .arg(item->text() == "gmp_shared" ? "共享节点" :
                     item->text() == "gmp_tied" ? "已绑定" : "未绑定")
                .arg(n));
      }
    } else if (row == 4 && showList)
      list->addItems(elements[nodeCatalogKey()].toObject().keys());
    else if (row == 3 && showList)
      list->addItems(elements[catalogs.at(how)].toObject().keys());
    highlight->setVisible(internalRow() || (odb && row > 0));
    filterItems();
  };
  auto refresh = [=] {
    const QSignalBlocker block(method);
    method->clear();
    int row = kind->currentRow();
    if (internalRow())
      method->addItem("内部集");
    else if (row == 3)
      method->addItems({"单元标签", "单元类型", "材料指派", "截面指派",
                        "单元集", "所有单元"});
    else if (row == 4)
      method->addItems({"节点标签", "节点集", "所有节点"});
    else if (row > 0)
      method->addItem("从列表中选择");
    if (row == 4 && !elements["internal_node_sets"].toObject().isEmpty())
      method->addItem("内部集");
    if (row >= 3 && odb)
      method->addItem("从视口拾取");
    if (row >= 3 && !catalog.isEmpty())
      method->addItem("结果值");
    method->setCurrentRow(0);
    if (row == 1 || row >= 3) {
      const auto previous = owner->currentText();
      owner->clear();
      const auto &names = row == 4 ? nodes.owners : keys;
      for (const auto &key : names)
        if (owner->findText(key.mid(2)) < 0)
          owner->addItem(key.mid(2));
      if (owner->findText(previous) >= 0)
        owner->setCurrentText(previous);
    }
    updateMethod();
  };
  connect(method, &QListWidget::currentRowChanged, d, updateMethod);
  connect(kind, &QListWidget::currentRowChanged, d, refresh);
  method->setMinimumHeight(198);
  kind->setCurrentRow(1);
  auto viewportMembers = [=] {
    auto p = groupPlots.value(v);
    return p.all ? resolved(p, keys, v) : definitions(p);
  };
  auto selectFor = [=](VtkViewer *v) -> Members {
    const auto db = odbFiles.value(v->current_file());
    if (bool(db) != bool(odb))
      return {};
    const auto keys = blockKeys(v);
    const auto elements = db ? db->elements : QJsonObject{};
    const auto blocks = elements["labels"].toArray();
    const NodeCatalog nodes(elements);
    if (keys.isEmpty())
      return {};
    if (!kind->currentRow())
      return resolved({}, keys, v);
    Members pick;
    if (internalRow()) {
      const auto sets = tieSets(v->reader_);
      for (const auto &name : chosen(list)) {
        if (!sets.contains(name))
          return {};
        pick.insert("T:" + name);
      }
      return pick;
    }
    if (kind->currentRow() >= 3) {
      const bool node = kind->currentRow() == 4;
      if (picked->isVisible())
        return resolved({false, selections(), {}}, keys, v);
      if (values->isVisible()) {
        auto rule = values->rule(node);
        if (!rule.isEmpty())
          pick.insert(rule);
        return pick;
      }
      const int how = method->currentRow();
      if (node && how == 0)
        return matchingLabels(labels->text(), owner->currentText(),
                              nodes.owners, nodes.labels, true);
      if (node && how == 2) {
        nodes.visit([&](vtkIdType, const QString &key) { pick.insert(key); });
        return pick;
      }
      if (how < Labels || how > AllElements)
        return pick;
      if (how == Labels)
        return matchingLabels(labels->text(), owner->currentText(), keys,
                              blocks);
      if (how == AllElements)
        return resolved({}, keys, v);
      const auto groups =
          elements[node ? nodeCatalogKey() : catalogs.at(how)].toObject();
      for (const auto &id : chosen(list)) {
        if (!groups.contains(id))
          return {};
        const auto parts = groups[id].toObject();
        for (auto it = parts.begin(); it != parts.end(); ++it)
          for (auto label : it.value().toArray())
            pick.insert(node ? nodeKey(it.key(), label.toInt())
                             : elementKey(it.key(), label.toInt()));
      }
      return pick;
    }
    for (auto id : chosen(list)) {
      if (kind->currentRow() == 1) {
        auto name = keys.first().left(2) + id;
        if (!keys.contains(name))
          return {};
        pick.insert(name);
      } else
        pick.unite(resultGroups.value(id));
    }
    if (!hasRules(pick))
      return resolved({false, pick, {}}, keys, v);
    return pick;
  };
  auto selection = [=] { return selectFor(v); };
  connect(preview, &QTimer::timeout, d, [=] {
    if (groupEditor != d)
      return;
    Members members;
    if (highlight->isChecked() && highlight->isVisible())
      members = resolved({false, selection(), {}}, keys, v);
    previewGroup(v, members);
  });
  connect(highlight, &QCheckBox::toggled, d, schedule);
  connect(kind, &QListWidget::currentRowChanged, d, schedule);
  connect(method, &QListWidget::currentRowChanged, d, schedule);
  connect(list, &QListWidget::itemSelectionChanged, d, schedule);
  connect(rows->model(), &QAbstractItemModel::rowsRemoved, d, schedule);
  connect(owner, &QComboBox::currentIndexChanged, d, schedule);
  connect(labels, &QLineEdit::textChanged, d, schedule);
  connect(v->time_slider_, &QSlider::valueChanged, d, schedule);
  for (auto entry : values->findChildren<QLineEdit *>())
    connect(entry, &QLineEdit::textChanged, d, schedule);
  connect(values->findChild<QComboBox *>("groupBoundType"),
          &QComboBox::currentIndexChanged, d, schedule);
  connect(values->findChild<QPushButton *>("groupFieldOutput"),
          &QPushButton::clicked, d, [=] {
            if (auto dialog = d->findChild<QDialog *>("groupFieldDialog"))
              connect(dialog, &QDialog::finished, d, schedule);
          });
  auto ops = new QHBoxLayout;
  layout->addLayout(ops);
  for (QString op : {"替换", "添加", "移除", "相交", "异或"}) {
    control(ops, op, "resultGroupOp" + QString::number(ops->count()), [=] {
      auto set = selection();
      if (set.empty() && values->isVisible()) {
        status->setText("请输入有限数值，最小值不能大于最大值");
        return;
      }
      if (set.empty()) {
        status->setText(numbers->isVisible()
                            ? "请检查实例和标签，范围递增且增量须为正整数"
                            : "请选择当前结果中可用的对象");
        return;
      }
      const auto operation =
          op == "异或" && kind->currentRow() == 0 ? QStringLiteral("反转") : op;
      if (!applyGroupOp(v, operation, set)) {
        status->setText("当前帧没有可用的结果数据");
        return;
      }
      if (edit)
        return;
      int changed = 0;
      const auto targets = groupPeers();
      for (auto target : targets) {
        const auto other = selectFor(target);
        if (other.isEmpty())
          continue;
        if ((picked->isVisible() ||
             (kind->currentRow() >= 3 && !internalRow() &&
              method->currentRow() == Labels)) &&
            other != set)
          continue;
        if (applyGroupOp(target, operation, other))
          ++changed;
      }
      if (!targets.isEmpty())
        status->setText(
            status->text() +
            QString(" · 联动 %1 / %2").arg(changed).arg(targets.size()));
    });
  }
  auto line = new QHBoxLayout;
  layout->addLayout(line);
  if (edit) {
    control(line, "确定", "resultGroupOK", [=] {
      auto members = viewportMembers();
      if (members.empty())
        return;
      resultGroups[editing] = members;
      displayResultGroup(v, {false, {}, {editing}});
      updateGroupPlots();
      d->accept();
    });
  } else {
    auto save = [=](bool onlySelected) {
      auto members = onlySelected ? selection() : viewportMembers();
      if (members.empty()) {
        status->setText("请先选择对象");
        return;
      }
      nameGroup(d, resultGroups, onlySelected ? "选择另存为" : "显示组另存为",
                {}, [=](QString name) {
                  resultGroups.insert(name, members);
                  w->refresh_results_navigation();
                  if (kind->currentRow() == 2)
                    refresh();
                  status->setText("已保存到当前会话 · " + name);
                });
    };
    control(line, "另存为…", "resultGroupSave", [=] { save(false); });
    auto selected = control(line, "选择另存为…", "resultGroupSaveSelection",
                            [=] { save(true); });
    auto enableSave = [=] {
      const auto row = kind->currentRow();
      const auto how = method->currentRow();
      selected->setEnabled((row >= 3 && rows->count()) || values->isVisible() ||
                           !chosen(list).isEmpty() ||
                           (row == 3 && how == AllElements) ||
                           (row == 4 && how == 2) ||
                           (row >= 3 && !internalRow() && how == Labels &&
                            !labels->text().trimmed().isEmpty()));
    };
    enableSave();
    connect(rows->model(), &QAbstractItemModel::rowsInserted, d, enableSave);
    connect(rows->model(), &QAbstractItemModel::rowsRemoved, d, enableSave);
    connect(list, &QListWidget::itemSelectionChanged, d, enableSave);
    connect(kind, &QListWidget::currentRowChanged, d, enableSave);
    connect(method, &QListWidget::currentRowChanged, d, enableSave);
    connect(labels, &QLineEdit::textChanged, d, enableSave);
  }
  control(line, edit ? "取消" : "关闭", "resultGroupDismiss",
          [=] { d->reject(); });
  connect(d, &QDialog::finished, this, [=](int code) {
    groupEditor = nullptr;
    cancelGroupPick();
    groupSummary = {};
    groupLinksChanged = {};
    previewGroup(v, {});
    if (edit) {
      groupHistory[v] = priorHistory;
      if (code != QDialog::Accepted)
        displayResultGroup(v, original);
      else
        groupHistory[v].redo.clear();
      syncGroupHistory();
    }
    if (groupManager) {
      groupManager->reject();
      manageResultGroups();
    }
  });
  summary();
  d->resize(448, 400);
  d->show();
}

void CaeViewports::manageResultGroups() {
  cancelGroupPick();
  if (groupManager) {
    groupManager->raise();
    return;
  }
  if (groupEditor) {
    groupEditor->raise();
    return;
  }
  auto v = w->viewer_;
  if (blockKeys(v).empty() || w->cae_xy_->plotting()) {
    w->statusBar()->showMessage("请先打开场结果。", 4000);
    return;
  }
  endMovie();
  auto d = resultGroupPanel(w, "ODB 显示组管理器", "resultGroupManager");
  groupManager = d;
  connect(d, &QDialog::finished, this, [this] { groupManager = nullptr; });
  auto l = new QVBoxLayout(d);
  l->addWidget(new QLabel("显示组"));
  auto top = new QHBoxLayout;
  l->addLayout(top);
  auto saved = items("savedResultGroups");
  auto plotted = items("plottedResultGroups");
  top->addWidget(saved);
  auto controls = new QVBoxLayout;
  top->addLayout(controls);
  auto status = new QLabel;
  status->setWordWrap(true);
  status->setObjectName("groupManagerStatus");
  auto refresh = [=](QString focus = {}) {
    saved->clear();
    saved->addItems(resultGroups.keys());
    if (!focus.isEmpty())
      saved->setCurrentRow(resultGroups.keys().indexOf(focus));
    plotted->clear();
    plotted->addItems(groupPlots.value(v).names);
    status->setText(QString("已保存 %1 个显示组 · 当前视口 %2 个组实例")
                        .arg(saved->count())
                        .arg(plotted->count()));
  };
  auto plot = [=](bool add) {
    auto names = chosen(saved);
    if (names.empty())
      return;
    auto apply = [=](VtkViewer *target) {
      auto state = add ? groupPlots.value(target) : GroupPlot{false, {}, {}};
      state.all = false;
      for (auto name : names) {
        bool evaluated = false;
        auto members = resolved({false, {}, {name}}, blockKeys(target), target,
                                &evaluated);
        if (!evaluated && members.empty())
          return false;
        if (!state.names.contains(name))
          state.names << name;
      }
      return changeGroup(target, state);
    };
    if (!apply(v)) {
      status->setText("当前结果没有匹配的成员");
      return;
    }
    for (auto target : groupPeers())
      apply(target);
    refresh();
  };
  control(controls, "绘制", "resultGroupPlot", [=] { plot(false); });
  control(controls, "添加", "resultGroupAdd", [=] { plot(true); });
  control(controls, "创建…", "resultGroupCreate", [=] { editResultGroup(); });
  auto edit = [=] {
    if (chosen(saved).size() == 1)
      editResultGroup(chosen(saved).first());
  };
  connect(saved, &QListWidget::itemDoubleClicked, d, edit);
  auto modify = control(controls, "编辑…", "resultGroupEdit", edit);
  auto duplicate = [=](bool rename) {
    auto names = chosen(saved);
    if (names.size() != 1)
      return;
    auto old = names.first();
    nameGroup(d, resultGroups, rename ? "重命名显示组" : "复制显示组", old,
              [=](QString name) {
                resultGroups[name] = resultGroups.value(old);
                if (rename) {
                  resultGroups.remove(old);
                  for (auto &state : groupPlots)
                    for (auto &item : state.names)
                      if (item == old)
                        item = name;
                }
                w->refresh_results_navigation();
                refresh(name);
              });
  };
  auto copy =
      control(controls, "复制…", "resultGroupCopy", [=] { duplicate(false); });
  auto rename = control(controls, "重命名…", "resultGroupRename",
                        [=] { duplicate(true); });
  auto remove = control(controls, "删除…", "resultGroupDelete", [=] {
    auto names = chosen(saved);
    if (names.empty())
      return;
    auto confirm = resultGroupPanel(d, "删除显示组", "deleteResultGroups");
    auto layout = new QVBoxLayout(confirm);
    auto label = new QLabel("删除所选的 " + QString::number(names.size()) +
                            " 个会话显示组？");
    layout->addWidget(label);
    auto buttons = new QHBoxLayout;
    layout->addLayout(buttons);
    control(buttons, "是", "deleteGroupsYes", [=] {
      for (auto name : names) {
        resultGroups.remove(name);
        for (auto &state : groupPlots)
          state.names.removeAll(name);
      }
      updateGroupPlots();
      w->refresh_results_navigation();
      refresh();
      confirm->accept();
    });
    control(buttons, "否", "deleteGroupsNo", [=] { confirm->reject(); });
    confirm->open();
  });
  auto update = [=] {
    int count = chosen(saved).size();
    for (auto b : {modify, copy, rename})
      b->setEnabled(count == 1);
    remove->setEnabled(count > 0);
  };
  connect(saved, &QListWidget::itemSelectionChanged, d, update);
  update();
  l->addWidget(new QLabel("当前视口中的显示组实例"));
  plotted->setMaximumHeight(94);
  l->addWidget(plotted);
  l->addWidget(status);
  auto row = new QHBoxLayout;
  l->addLayout(row);
  control(row, "移除", "resultGroupRemove", [=] {
    auto state = groupPlots.value(v);
    for (auto name : chosen(plotted))
      state.names.removeAll(name);
    if (!displayResultGroup(v, state))
      displayResultGroup(v, {});
    refresh();
  });
  control(row, "关闭", "resultManagerClose", [=] { d->reject(); });
  refresh();
  d->resize(400, 460);
  d->show();
}

namespace {
QString groupsXml(const Sets &groups) {
  QString text;
  QXmlStreamWriter xml(&text);
  xml.setAutoFormatting(true);
  xml.writeStartDocument();
  xml.writeStartElement("gmp-display-groups");
  xml.writeAttribute("version", "1");
  for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
    xml.writeStartElement("group");
    xml.writeAttribute("name", it.key());
    auto members = it.value().values();
    std::sort(members.begin(), members.end());
    for (const auto &key : members)
      xml.writeTextElement("member", key);
    xml.writeEndElement();
  }
  xml.writeEndElement();
  xml.writeEndDocument();
  return xml.hasError() ? QString() : text;
}
bool readGroups(const QByteArray &text, Sets &groups) {
  QXmlStreamReader xml(text);
  QString name;
  bool root = false, closed = false;
  while (!xml.atEnd()) {
    auto token = xml.readNext();
    if (token == QXmlStreamReader::DTD ||
        token == QXmlStreamReader::EntityReference)
      return false;
    if (xml.isCharacters() && !xml.isWhitespace())
      return false;
    if (xml.isStartElement()) {
      if (!root) {
        if (xml.name() != u"gmp-display-groups" ||
            xml.attributes().value("version") != u"1")
          return false;
        root = true;
      } else if (xml.name() == u"group" && name.isEmpty()) {
        name = xml.attributes().value("name").toString();
        if (!validName(name) || groups.contains(name))
          return false;
        groups.insert(name, {});
      } else if (xml.name() == u"member" && !name.isEmpty()) {
        auto key = xml.readElementText();
        if (!simpleMember(key) && !validExpression(key))
          return false;
        groups[name].insert(key);
      } else
        return false;
    } else if (xml.isEndElement()) {
      if (xml.name() == u"group") {
        if (groups.value(name).isEmpty())
          return false;
        name.clear();
      } else if (xml.name() == u"gmp-display-groups")
        closed = true;
    }
  }
  return !xml.hasError() && closed && !groups.empty();
}
} // namespace

void CaeViewports::transferResultGroups(bool save) {
  cancelGroupPick();
  if (sessionDialog) {
    sessionDialog->raise();
    return;
  }
  if (groupEditor) {
    groupEditor->raise();
    return;
  }
  if (groupManager)
    groupManager->reject();
  auto d =
      resultGroupPanel(w, save ? "保存会话对象与选项" : "加载会话对象与选项",
                       "resultSessionDialog");
  sessionDialog = d;
  connect(d, &QDialog::finished, this, [this] { sessionDialog = nullptr; });
  auto layout = new QVBoxLayout(d);
  auto target = new QGroupBox(save ? "目标" : "来源");
  auto options = new QVBoxLayout(target);
  layout->addWidget(target);
  auto file = new QRadioButton("文件（XML）");
  file->setObjectName("sessionFile");
  options->addWidget(file);
  auto line = new QHBoxLayout;
  options->addLayout(line);
  auto path = new QLineEdit;
  path->setObjectName("sessionFilePath");
  path->setPlaceholderText("GMP 显示组设置文件");
  line->addWidget(path);
  auto browse = control(line, "浏览…", "sessionBrowse", [=] {
    auto f = new QFileDialog(d, save ? "保存设置" : "加载设置",
                             QFileInfo(w->project_path_).absolutePath(),
                             "XML (*.xml)");
    f->setOption(QFileDialog::DontUseNativeDialog);
    f->setAttribute(Qt::WA_DeleteOnClose);
    f->setAcceptMode(save ? QFileDialog::AcceptSave : QFileDialog::AcceptOpen);
    f->setFileMode(save ? QFileDialog::AnyFile : QFileDialog::ExistingFile);
    f->setDefaultSuffix("xml");
    f->setOption(QFileDialog::DontConfirmOverwrite);
    connect(f, &QFileDialog::fileSelected, path, &QLineEdit::setText);
    f->open();
  });
  auto model = new QRadioButton("模型数据库（当前 GMP 工程）");
  model->setObjectName("sessionModel");
  options->addWidget(model);
  auto odb = new QRadioButton("ODB（只读）");
  odb->setEnabled(false);
  options->addWidget(odb);
  connect(file, &QRadioButton::toggled, path, &QWidget::setEnabled);
  connect(file, &QRadioButton::toggled, browse, &QWidget::setEnabled);
  file->setChecked(true);
  auto tree = new QTreeWidget;
  tree->setObjectName("sessionObjects");
  tree->setHeaderHidden(true);
  tree->setMaximumHeight(91);
  auto root = new QTreeWidgetItem(tree, QStringList{"对象"});
  root->setFlags(root->flags() | Qt::ItemIsUserCheckable |
                 Qt::ItemIsAutoTristate);
  auto category = new QTreeWidgetItem(root, QStringList{"显示组"});
  category->setCheckState(0, Qt::Unchecked);
  root->setExpanded(true);
  layout->addWidget(tree);
  auto replace = new QCheckBox("替换当前会话中的同名显示组");
  replace->setObjectName("sessionReplace");
  replace->setVisible(!save);
  layout->addWidget(replace);
  auto status =
      new QLabel(save ? "按类别保存所有结果显示组。保存至模型后还需保存工程。"
                      : "加载后可在显示组管理器中绘制。");
  status->setWordWrap(true);
  status->setObjectName("sessionNotice");
  layout->addWidget(status);
  auto row = new QHBoxLayout;
  layout->addLayout(row);
  control(row, "确定", "sessionOK", [=] {
    if (category->checkState(0) != Qt::Checked) {
      status->setText("请选择显示组");
      return;
    }
    auto name = path->text().trimmed();
    if (file->isChecked() && (!name.endsWith(".xml", Qt::CaseInsensitive) ||
                              QFileInfo(name).isDir())) {
      status->setText("请指定 XML 文件");
      return;
    }
    const QString storage = "visualization/v1";
    if (save) {
      auto text = groupsXml(resultGroups);
      if (text.isEmpty() || resultGroups.empty()) {
        status->setText("当前没有可保存的显示组");
        return;
      }
      if (file->isChecked()) {
        if (QFileInfo::exists(name) &&
            QMessageBox::question(d, "保存会话对象", "替换已有设置文件？",
                                  QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::No) != QMessageBox::Yes)
          return;
        QSaveFile output(name);
        auto bytes = text.toUtf8();
        if (!output.open(QIODevice::WriteOnly) ||
            output.write(bytes) != bytes.size() || !output.commit()) {
          status->setText("保存失败，请检查文件路径和权限");
          return;
        }
      } else {
        w->display_groups_.insert(storage, text);
        w->set_project_dirty(true);
      }
    } else {
      QByteArray bytes;
      if (file->isChecked()) {
        QFile input(name);
        if (!input.open(QIODevice::ReadOnly)) {
          status->setText("无法打开设置文件");
          return;
        }
        bytes = input.readAll();
      } else
        bytes = w->display_groups_.value(storage).toString().toUtf8();
      Sets imported;
      if (!readGroups(bytes, imported)) {
        status->setText("未找到有效的 GMP 显示组定义，保留原会话");
        return;
      }
      for (auto name : imported.keys())
        if (resultGroups.contains(name) && !replace->isChecked()) {
          status->setText("存在同名显示组，未加载。请确认是否替换。");
          return;
        }
      resultGroups.insert(imported);
      w->refresh_results_navigation();
      updateGroupPlots();
    }
    w->statusBar()->showMessage(save ? "显示组已保存" : "显示组已加载", 4000);
    d->accept();
  });
  control(row, "取消", "sessionCancel", [=] { d->reject(); });
  d->resize(400, d->sizeHint().height());
  d->open();
}

void CaeViewports::appendGroupTree(QTreeWidget *tree) {
  auto folder = new QTreeWidgetItem(
      tree, QStringList{"显示组", QString::number(resultGroups.size())},
      GroupsFolder);
  folder->setToolTip(0, "双击创建显示组");
  for (const auto &name : resultGroups.keys()) {
    auto row = new QTreeWidgetItem(folder, QStringList{name}, SavedGroup);
    row->setToolTip(0, name);
  }
  folder->setExpanded(true);
}

bool CaeViewports::activateGroupRow(QTreeWidgetItem *item) {
  if (!item || (item->type() != GroupsFolder && item->type() != SavedGroup))
    return false;
  if (w->module_tabs_->currentIndex() != 11)
    w->statusBar()->showMessage("请在可视化模块打开场结果。", 4000);
  else
    editResultGroup(item->type() == SavedGroup ? item->text(0) : QString());
  return true;
}

void CaeViewports::plotSavedGroups(const QStringList &names) {
  if (!changeGroup(w->viewer_, {false, {}, names}))
    w->statusBar()->showMessage("此结果中没有匹配的成员。", 4000);
  else
    for (auto target : groupPeers())
      changeGroup(target, {false, {}, names});
}

bool CaeViewports::groupTreeMenu(QMenu *menu, QTreeWidgetItem *item) {
  if (item->type() != GroupsFolder && item->type() != SavedGroup)
    return false;
  const bool folder = item->type() == GroupsFolder;
  QStringList names;
  if (!folder) {
    for (auto row : item->treeWidget()->selectedItems())
      if (row->type() == SavedGroup)
        names << row->text(0);
    if (!names.contains(item->text(0)))
      names = {item->text(0)};
  }
  // The tree may be rebuilt by a frame change while the popup is open.
  auto add = [this, menu, names](QString label, QString id, auto fn) {
    auto a = menu->addAction(label);
    a->setObjectName("treeGroup" + id);
    a->setEnabled(w->module_tabs_->currentIndex() == 11);
    connect(a, &QAction::triggered, this, [this, names, fn] {
      if (w->module_tabs_->currentIndex() != 11)
        return;
      for (const auto &name : names)
        if (!resultGroups.contains(name))
          return;
      fn();
    });
    return a;
  };
  if (folder)
    menu->setDefaultAction(
        add("创建…", "Create", [this] { editResultGroup(); }));
  else {
    if (names.size() == 1)
      menu->setDefaultAction(add(
          "编辑…", "Edit", [this, names] { editResultGroup(names.first()); }));
    auto apply = [this, names](QString op) {
      if (groupEditor || groupManager || w->cae_xy_->plotting() ||
          blockKeys(w->viewer_).empty()) {
        w->statusBar()->showMessage("请关闭显示组窗口并打开场结果。", 4000);
        return;
      }
      endMovie();
      if (op.isEmpty()) {
        plotSavedGroups(names);
        return;
      }
      const auto members = definitions({false, {}, names});
      if (!applyGroupOp(w->viewer_, op, members)) {
        w->statusBar()->showMessage("此结果中没有匹配的成员。", 4000);
        return;
      }
      for (auto target : groupPeers())
        applyGroupOp(target, op, members);
    };
    add("绘制", "Plot", [apply] { apply({}); });
    menu->addSeparator();
    int i = 0;
    for (QString op : {"替换", "添加", "移除", "相交", "异或"})
      add(op, "Op" + QString::number(i++), [apply, op] { apply(op); });
    menu->addSeparator();
  }
  add("管理器…", "Manager", [this] { manageResultGroups(); });
  return true;
}

void CaeViewports::setupResultGroups(QMenu *menu, QMenu *file) {
  auto bar = new QToolBar("显示组", w);
  bar->setObjectName("caeResultGroupBar");
  w->addToolBar(bar);
  if (auto tools = w->findChild<QMenu *>("toolbarVisibilityMenu"))
    tools->addAction(bar->toggleViewAction());
  // Use toolbar actions so narrow windows can still expose every command
  // in the overflow menu. Keep the button IDs for keyboard and tour clients.
  bar->setIconSize(QSize(16, 16));
  bar->setToolButtonStyle(Qt::ToolButtonIconOnly);
  auto tool = [&](QString text, QString id, QString icon, QString tip,
                  std::function<void()> run) {
    auto action = bar->addAction(icons::get(icon), text);
    action->setToolTip(tip);
    auto b = qobject_cast<QToolButton *>(bar->widgetForAction(action));
    b->setObjectName(id);
    b->setAccessibleName(tip);
    connect(action, &QAction::triggered, this, std::move(run));
    return b;
  };
  for (bool remove : {false, true}) {
    QString text = remove ? "移除所选" : "替换所选";
    tool(text, remove ? "groupPickRemove" : "groupPickReplace",
         remove ? "remove_selected" : "tree_selections", text + " · 从视口拾取",
         [=] {
           if (groupEditor)
             groupEditor->reject();
           if (groupManager)
             groupManager->reject();
           auto v = w->viewer_;
           beginGroupPick(
               -1, {},
               [=](int, Members set) {
                 const auto op =
                     remove ? QStringLiteral("移除") : QStringLiteral("替换");
                 if (!applyGroupOp(v, op, set)) {
                   w->statusBar()->showMessage("无法应用所选对象。", 4000);
                   return;
                 }
                 for (auto other : groupPeers())
                   if (resolved({false, set, {}}, blockKeys(other), other) ==
                       set)
                     applyGroupOp(other, op, set);
               },
               {}, text);
         });
  }
  tool("反转", "groupInvert", "preview_merge", "反转显示组", [this] {
    auto v = w->viewer_;
    auto keys = blockKeys(v);
    if (keys.empty() || w->cae_xy_->plotting())
      return;
    if (applyGroupOp(v, "反转", {}))
      for (auto other : groupPeers())
        applyGroupOp(other, "反转", {});
  });
  tool("全部显示", "groupAll", "apply_view", "替换为全部对象", [this] {
    if (!blockKeys(w->viewer_).empty() && !w->cae_xy_->plotting() &&
        changeGroup(w->viewer_, {}))
      for (auto other : groupPeers())
        changeGroup(other, {});
  });
  bar->addSeparator();
  undoGroup = tool("撤销", "groupUndo", "undo", "撤销显示组操作",
                   [this] { stepGroup(false); });
  redoGroup = tool("重做", "groupRedo", "redo", "重做显示组操作",
                   [this] { stepGroup(true); });
  syncGroupHistory();
  connect(w->module_tabs_, &QTabBar::currentChanged, bar,
          [bar](int tab) { bar->setVisible(tab == 11); });
  bar->setVisible(w->module_tabs_->currentIndex() == 11);

  auto edit = menu->addMenu("编辑");
  auto plot = menu->addMenu("绘制");
  auto manager = menu->addAction("管理器…");
  manager->setObjectName("actionManageResultGroups");
  connect(manager, &QAction::triggered, this,
          &CaeViewports::manageResultGroups);
  auto update = [=] {
    bool visible = w->module_tabs_->currentIndex() == 11;
    edit->menuAction()->setVisible(visible);
    plot->menuAction()->setVisible(visible);
    manager->setVisible(visible);
    for (auto m : {edit, plot}) {
      m->clear();
      m->setEnabled(!resultGroups.empty());
      for (const auto &id : resultGroups.keys()) {
        auto a = m->addAction(QString(id).replace("&", "&&"));
        connect(a, &QAction::triggered, this, [=] {
          if (m == edit)
            editResultGroup(id);
          else
            plotSavedGroups({id});
        });
      }
    }
  };
  connect(menu, &QMenu::aboutToShow, this, update);
  connect(w->module_tabs_, &QTabBar::currentChanged, this, [=] {
    cancelGroupPick();
    if (groupEditor)
      groupEditor->reject();
    if (groupManager)
      groupManager->reject();
  });
  for (bool save : {true, false}) {
    auto action = file->addAction(save ? "保存会话对象…" : "加载会话对象…");
    action->setObjectName(save ? "saveSessionObjects" : "loadSessionObjects");
    connect(action, &QAction::triggered, this,
            [=] { transferResultGroups(save); });
  }
}
} // namespace gmp
#endif
