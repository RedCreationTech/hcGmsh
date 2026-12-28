#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeComplexField.h"
#include "CaeElementReader.h"
#include "CaeNodalProbe.h"
#include "CaeNodePick.h"
#include "CaeViewports.h"
#include "gmp/ResultViewport.h"
#include <cmath>
#include <tuple>
#include <vtkActor.h>
#include <vtkBillboardTextActor3D.h>
#include <vtkCellPicker.h>
#include <vtkCompositeDataGeometryFilter.h>
#include <vtkDataSetMapper.h>
#include <vtkMath.h>
#include <vtkPointPicker.h>
#include <vtkPolyData.h>
#include <vtkTextProperty.h>

namespace gmp {
namespace {
using State = CaeSectionState;
using Key = QPair<int, int>; // One-based Exodus block and zero-based solver row
const QStringList positions = {"积分点", "形心", "单元节点", "单元面"};
const QStringList rangesByPosition = {"ip", "centroid", "node", "face"};
QString number(double v) {
  return std::isfinite(v) ? QString::number(v, 'g', 12) : QStringLiteral("—");
}
struct Element {
  Key key;
  int label;
  QString instance;
  vtkIdType face;
  bool node = false;
  QString member() const {
    return (node ? "N:" : "E:") + QString::number(label) + ":" + instance;
  }
};
struct Reading {
  QString section, ply, site, value;
};

// Index the selected field once per frame and position. Never infer an IP
// from the displayed contour: the mapper can hold the front face, an
// interpolated value, or the maximum at another section point.
class ProbeData {
  const CaeOdbReader &db;
  QJsonArray nodeBlocks, links;
  QList<qsizetype> ends;
  QHash<int, QJsonObject> points;
  QHash<Key, QList<qint64>> offsets;
  QFile stream, mesh;
  int position = -1, width = 0, column = -1, component = -1;
  QString field;
  QStringList columns;
  bool layered = false;
  vtkSmartPointer<vtkDataSet> grid;
  QHash<Key, int> critical;
  QString connectivity(const Element &e) {
    auto info = links.at(e.key.first - 1).toArray();
    int n = info.at(1).toInt();
    qint64 base = info.at(0).toInteger(-1);
    if (n < 1 || n > 256 || base < 0 ||
        !mesh.seek(base + qint64(4) * e.key.second * n))
      return {};
    QDataStream input(&mesh);
    QStringList labels;
    for (int i = 0; i < n; ++i) {
      quint32 row;
      input >> row;
      if (input.status() != QDataStream::Ok || !row)
        return {};
      auto b =
          std::lower_bound(ends.cbegin(), ends.cend(), row) - ends.cbegin();
      if (b >= ends.size())
        return {};
      int label = nodeBlocks.at(b)
                      .toArray()
                      .at(row - 1 - (b ? ends[b - 1] : 0))
                      .toInt();
      if (!label)
        return {};
      labels << QString::number(label);
    }
    return labels.join(", ");
  }
  QString formatted(const QVector<double> &values, int mode) const {
    if (!mode) {
      if (width == 1)
        return number(values[column]);
      if (component >= 0 && component < width)
        return number(values[column + component]);
      return number(
          std::hypot(values[column], values[column + 1], values[column + 2]));
    }
    if (width == 3)
      return QString("%1, %2, %3")
          .arg(number(values[column]), number(values[column + 1]),
               number(values[column + 2]));
    auto prefix = field.left(field.size() - 2);
    auto get = [&](QString suffix) {
      return values.value(columns.indexOf(prefix + suffix), 0.);
    };
    double a = get("11"), b = get("22"), c = get("33");
    if (mode == 1)
      return QString("%1, %2, %3").arg(number(a), number(b), number(c));
    double m[3][3] = {{a, get("12"), get("13")},
                      {get("12"), b, get("23")},
                      {get("13"), get("23"), c}};
    double eigen[3], axes[3][3];
    vtkMath::Diagonalize3x3(m, eigen, axes);
    std::sort(eigen, eigen + 3);
    return QString("%1, %2, %3")
        .arg(number(eigen[2]), number(eigen[1]), number(eigen[0]));
  }

public:
  QMap<QString, Element> visible;
  QHash<vtkIdType, QString> faces;
  QStringList instances;
  QString message;
  bool direct = false, principal = false, vector = false;
  explicit ProbeData(const CaeOdbReader &source)
      : db(source), mesh(db.directory.filePath("fields.e")) {
    nodeBlocks = db.elements["node_labels"].toArray();
    links = db.elements["connectivity"].toArray();
    for (auto block : nodeBlocks)
      ends.append(ends.value(ends.size() - 1) + block.toArray().size());
    if (!mesh.open(QIODevice::ReadOnly))
      links = {};
    auto meta = db.elements["section_points"].toObject();
    for (auto category : meta["categories"].toArray())
      for (auto p : category.toObject()["points"].toArray())
        points.insert(p.toObject()["id"].toInt(), p.toObject());
  }
  bool nodal = false;
  resultValue::NodalProbe probe;
  void loadNodes(vtkDataSet *surface, vtkFieldData *metadata, int frame,
                 QString name, int comp, int mode, QString deform,
                 resultValue::Options options, history::NumericForm form,
                 const ComplexGeometry *geometry,
                 const QSet<QString> *displayed, State *state) {
    nodal = true;
    visible.clear();
    faces.clear();
    message.clear();
    instances.clear();
    stream.close();
    offsets.clear();
    if (!probe.load(db, frame, name, comp, mode, deform, options, form,
                    geometry, displayed, state))
      message =
          probe.layered && state->selected.displayMode() == State::Envelope
              ? "节点探查请先选择截面位置或铺层。"
          : probe.layered && geometry && geometry->displayAxes
              ? "壳节点探查请先恢复默认坐标系。"
              : "此帧无可读取的节点场或单元节点贡献。";
    else if (probe.layered && options.average && options.boundaries &&
             options.featureEdges)
      message = QString("壳特征边界 · 未变形夹角大于 %1° 时分别列出节点贡献。")
                    .arg(options.featureAngle);
    direct = principal = probe.tensor;
    vector = probe.vector;
    field = probe.title;
    auto owners = db.elements["node_owners"].toArray();
    auto ids = metadata ? metadata->GetArray("__gmp_pick_node") : nullptr;
    QStringList keys;
    for (int b = 0; b < nodeBlocks.size(); ++b) {
      auto owner = owners.at(b).toString();
      instances.append(owner);
      for (auto label : nodeBlocks.at(b).toArray()) {
        Element e{{0, int(keys.size())}, label.toInt(), owner, -1, true};
        keys << e.member();
        visible.insert(keys.last(), e);
      }
    }
    if (ids && surface &&
        ids->GetNumberOfTuples() == surface->GetNumberOfPoints()) {
      for (vtkIdType i = 0; i < ids->GetNumberOfTuples(); ++i) {
        auto index = qsizetype(ids->GetTuple1(i));
        if (index < 0 || index >= keys.size())
          continue;
        const auto &key = keys.at(index);
        faces.insert(i, key);
        visible[key].face = i;
      }
    }
  }
  QStringList nodeCells(const Element &e) const {
    int i = e.key.second;
    auto labels = [](const QList<int> &numbers) {
      QStringList text;
      for (int n : numbers)
        text << QString::number(n);
      return text.join(", ");
    };
    auto coords = [i](const auto &xyz) {
      QStringList text;
      for (const auto &column : xyz) {
        if (i >= column.size())
          return QString("—");
        text << number(column[i]);
      }
      return text.join(", ");
    };
    QStringList sources, values, sections;
    for (const auto &r : probe.samples.value(i)) {
      sources << labels(r.sources);
      sections << r.section;
      QStringList text;
      for (int j = 0; j < probe.columns; ++j)
        text << number(r.values[j]);
      values << text.join(", ");
    }
    QStringList row{{},
                    e.instance,
                    QString::number(e.label),
                    coords(probe.original),
                    coords(probe.deformed),
                    labels(probe.adjacent.value(i)),
                    sources.join("\n"),
                    values.isEmpty() ? QString("—") : values.join("\n")};
    if (probe.layered)
      row << sections.join("\n");
    return row;
  }
  QString nodes(const Element &e) { return connectivity(e); }
  QString valueTitle(int mode) const {
    if (mode == 2)
      return "最大, 中间, 最小主值";
    if (mode == 1)
      return vector ? (nodal && probe.columns == 2 ? "1, 2" : "1, 2, 3")
                    : field.left(field.size() - 2) + " (11, 22, 33)";
    return field.isEmpty() ? QString("场输出") : field;
  }
  // Build a list from the exterior geometry, including only visible elements.
  // Stable ODB identities survive display group extraction and repeated labels.
  void load(vtkDataSet *surface, vtkFieldData *metadata, State *state,
            int frame, QString name, int comp, int pos) {
    nodal = false;
    probe = {};
    visible.clear();
    faces.clear();
    instances.clear();
    critical.clear();
    offsets.clear();
    message.clear();
    stream.close();
    grid = surface;
    field = name;
    component = comp;
    direct = principal = vector = layered = false;
    position = pos;
    column = -1;
    width = 0;
    columns.clear();
    auto ids = metadata ? metadata->GetArray("__gmp_pick_cell") : nullptr;
    if (!grid || !ids || ids->GetNumberOfComponents() != 2 ||
        ids->GetNumberOfTuples() != grid->GetNumberOfCells()) {
      message = "当前视口无可探查的外表面单元。";
      return;
    }
    auto owners = db.params.value("block_instances").toStringList();
    auto labels = db.elements["labels"].toArray();
    auto winners = grid->GetCellData()->GetArray(State::criticalName);
    for (vtkIdType i = 0; i < ids->GetNumberOfTuples(); ++i) {
      int b = int(ids->GetComponent(i, 0)), row = int(ids->GetComponent(i, 1));
      Element e{{b, row},
                labels.at(b - 1).toArray().at(row).toInt(),
                owners.value(b - 1),
                i};
      if (!e.label || e.instance.isEmpty())
        continue;
      auto member = e.member();
      faces.insert(i, member);
      if (visible.contains(member))
        continue;
      visible.insert(member, e);
      if (!instances.contains(e.instance))
        instances.append(e.instance);
      if (winners)
        critical.insert(e.key, int(winners->GetComponent(i, 0)));
    }
    if (field.isEmpty()) {
      message = "当前为节点变量，仅显示单元标签和连接关系。";
      return;
    }
    auto frames = db.elements["section_points"].toObject()["frames"].toArray();
    QJsonObject record;
    for (auto v : frames.at(frame).toArray()) {
      auto r = v.toObject();
      for (auto col : r["arrays"].toArray())
        if (col.toArray().at(0).toString() == name)
          record = r;
    }
    layered = !record.isEmpty();
    if (!layered) {
      if (position != State::Centroid)
        message = "当前单元场仅可读取形心值。";
      return;
    }
    if (!state || !record.contains("centroid")) {
      message = "此场没有可读取的实数截面点记录。";
      return;
    }
    for (auto col : record["arrays"].toArray()) {
      auto a = col.toArray();
      int n = a.at(1).toInt();
      if (n != 1 && n != 3) {
        message = "无效的场分量。";
        return;
      }
      if (a.at(0).toString() == name) {
        column = columns.size();
        width = n;
      }
      for (int j = 0; j < n; ++j)
        columns << a.at(0).toString();
    }
    if (column < 0)
      return;
    vector = width == 3;
    // Only expose tensor operations for a complete stress tensor. Strain
    // requires separate handling of the engineering shear convention.
    direct = columns.contains("S11") && columns.contains("S22") &&
             columns.contains("S33") && field.startsWith("S");
    principal = direct && columns.contains("S12") &&
                (columns.contains("S13") == columns.contains("S23"));
    bool centroid = pos == State::Centroid;
    auto range = record[rangesByPosition.value(pos)].toArray();
    qint64 start = range.at(0).toInteger(-1), end = range.at(1).toInteger(-1);
    if (start < 0 || start >= end) {
      message = "当前帧没有该位置的场输出。";
      return;
    }
    int stride = (centroid ? 12 : 16) + 8 * columns.size();
    stream.setFileName(db.directory.filePath(centroid ? "fields.sections"
                                                      : "fields.envelope"));
    if (!stream.open(QIODevice::ReadOnly) || end > stream.size() ||
        (end - start) % stride || !stream.seek(start)) {
      message = "截面点数据不可读。";
      return;
    }
    QDataStream input(&stream);
    for (qint64 offset = start; offset < end; offset += stride) {
      quint32 block, row, layer;
      input >> block >> row >> layer;
      if (input.status() != QDataStream::Ok ||
          input.skipRawData(stride - 12) != stride - 12) {
        offsets.clear();
        message = "截面点记录不完整。";
        return;
      }
      Key key{int(block), int(row)};
      bool active = state->selected.displayMode() == State::Envelope
                        ? critical.value(key) == int(layer)
                        : state->active(int(layer));
      if (active)
        offsets[key].append(offset);
    }
  }
  QList<Reading> read(const Element &e, int mode) {
    QList<Reading> rows;
    if (!layered && position == State::Centroid && !field.isEmpty()) {
      auto a = grid->GetCellData()->GetArray(field.toUtf8().constData());
      if (a && e.face < a->GetNumberOfTuples()) {
        int n = a->GetNumberOfComponents();
        double v = n == 3 && component < 0
                       ? std::hypot(a->GetComponent(e.face, 0),
                                    a->GetComponent(e.face, 1),
                                    a->GetComponent(e.face, 2))
                       : a->GetComponent(e.face, component >= 0 && component < n
                                                     ? component
                                                     : 0);
        rows.append(Reading{{}, {}, "形心", number(v)});
      }
    }
    QMap<int, Reading> ordered;
    for (auto offset : offsets.value(e.key)) {
      if (!stream.seek(offset + 8))
        return {};
      QDataStream input(&stream);
      quint32 layer, site = 0;
      input >> layer;
      if (position != State::Centroid)
        input >> site;
      QVector<double> values(columns.size());
      for (auto &v : values)
        input >> v;
      if (input.status() != QDataStream::Ok)
        return {};
      auto point = points.value(int(layer));
      ordered.insert(int(site),
                     Reading{QString::number(point["number"].toInt()),
                             point["ply"].toString(),
                             site ? QString::number(site) : QString("形心"),
                             formatted(values, mode)});
    }
    if (!ordered.isEmpty())
      return ordered.values();
    if (rows.isEmpty())
      rows.append(Reading{{}, {}, {}, "—"});
    return rows;
  }
};

class ElementProbe final : public QDialog {
  QWidget *view;
  vtkRenderer *scene;
  vtkNew<vtkCellPicker> picker;
  vtkNew<vtkPointPicker> points;
  QTableWidget *table;
  QLabel *readout, *message;
  QCheckBox *all;
  QPushButton *write;
  QLineEdit *labels;
  QComboBox *instances, *groups, *method;
  QString hover;
  QStringList stored;
  QSet<QString> annotated;
  QList<vtkSmartPointer<vtkBillboardTextActor3D>> actors;
  int currentColumn = 7;
  QStringList headers() const {
    if (data.nodal) {
      QStringList names{
          "标注",       "部件实例",
          "节点",       "原始坐标",
          "变形后坐标", "共享单元",
          "贡献单元",   data.valueTitle(components->currentIndex())};
      if (data.probe.layered)
        names << "截面点 / 铺层";
      return names;
    }
    return {"标注",
            "部件实例",
            "单元",
            "连接关系",
            "截面点",
            "铺层",
            position->currentText(),
            data.valueTitle(components->currentIndex())};
  }
  QStringList cells(const QString &key) {
    if (!data.visible.contains(key))
      return {};
    auto e = data.visible.value(key);
    if (e.node)
      return data.nodeCells(e);
    auto rows = data.read(e, components->currentIndex());
    if (rows.isEmpty())
      return {};
    QStringList sites, values;
    for (auto row : rows) {
      sites << row.site;
      values << row.value;
    }
    return {{},
            e.instance,
            QString::number(e.label),
            data.nodes(e),
            rows.first().section,
            rows.first().ply,
            sites.join("\n"),
            values.join("\n")};
  }
  void paintRow(int row, QString key) {
    auto text = cells(key);
    if (!row)
      readout->setText(headers().at(currentColumn) + "   " +
                       text.value(currentColumn).replace('\n', "  ·  "));
    for (int i = 0; i < table->columnCount(); ++i) {
      auto cell = new QTableWidgetItem(text.value(i));
      cell->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
      if (!row) {
        auto f = cell->font();
        f.setBold(true);
        cell->setFont(f);
        cell->setBackground(QColor("#e8f4ff"));
      } else if (i == 0) {
        cell->setFlags(cell->flags() | Qt::ItemIsUserCheckable);
        cell->setCheckState(annotated.contains(key) ? Qt::Checked
                                                    : Qt::Unchecked);
      }
      cell->setToolTip(cell->text());
      table->setItem(row, i, cell);
    }
    table->resizeRowToContents(row);
  }
  void clearAnnotations() {
    for (auto actor : actors)
      scene->RemoveActor(actor);
    actors.clear();
  }
  void redraw() {
    bool dirty = !actors.isEmpty();
    clearAnnotations();
    auto grid = surface();
    if (grid) {
      for (auto key : stored) {
        if (!annotated.contains(key) || !data.visible.contains(key))
          continue;
        auto e = data.visible.value(key);
        double centre[3];
        if (e.node) {
          if (e.face < 0 || e.face >= grid->GetNumberOfPoints())
            continue;
          grid->GetPoint(e.face, centre);
        } else {
          auto cell = grid->GetCell(e.face);
          if (!cell)
            continue;
          auto bounds = cell->GetBounds();
          for (int i = 0; i < 3; ++i)
            centre[i] = .5 * (bounds[2 * i] + bounds[2 * i + 1]);
        }
        auto actor = vtkSmartPointer<vtkBillboardTextActor3D>::New();
        auto text = e.instance + " / " + QString::number(e.label) + "\n" +
                    cells(key).value(7);
        actor->SetInput(text.toUtf8().constData());
        actor->SetPosition(centre);
        actor->PickableOff();
        actor->UseBoundsOff();
        actor->GetTextProperty()->SetFontSize(15);
        actor->GetTextProperty()->SetColor(1., 1., .1);
        actor->GetTextProperty()->SetShadow(true);
        scene->AddActor(actor);
        actors << actor;
      }
    }
    if (dirty || !actors.isEmpty())
      scene->GetRenderWindow()->Render();
  }
  void preview(QString key) {
    if (hover == key)
      return;
    hover = key;
    highlight(key);
    QSignalBlocker hold(table);
    paintRow(0, hover);
  }
  void add(const QStringList &keys, bool replace = false) {
    if (replace) {
      stored.clear();
      annotated.clear();
    }
    for (const auto &key : keys)
      if (data.visible.contains(key) && !stored.contains(key))
        stored << key;
    rebuild();
    if (!stored.isEmpty())
      table->scrollToBottom();
  }
  void editTable(QPoint point) {
    auto menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    auto columns = menu->addMenu("编辑可见列");
    auto names = headers();
    for (int i = 1; i < names.size(); ++i) {
      auto action = columns->addAction(names[i]);
      action->setObjectName("probeColumn" + QString::number(i));
      action->setCheckable(true);
      action->setChecked(!table->isColumnHidden(i));
      connect(action, &QAction::toggled, this,
              [this, i](bool on) { table->setColumnHidden(i, !on); });
    }
    auto remove = menu->addAction("删除");
    remove->setObjectName("probeDelete");
    connect(remove, &QAction::triggered, this, [this] {
      QSet<QString> drop;
      for (auto cell : table->selectedItems())
        if (cell->row() > 0)
          drop.insert(stored.at(cell->row() - 1));
      stored.removeIf([&](const auto &k) { return drop.contains(k); });
      annotated.subtract(drop);
      rebuild();
    });
    auto clear = menu->addAction("清空");
    clear->setObjectName("probeClear");
    connect(clear, &QAction::triggered, this, [this] { add({}, true); });
    for (bool asc : {true, false}) {
      auto sort = menu->addAction(
          QString("按%1号%2").arg(headers()[2], asc ? "升序" : "降序"));
      connect(sort, &QAction::triggered, this, [this, asc] {
        std::stable_sort(stored.begin(), stored.end(),
                         [this, asc](const auto &a, const auto &b) {
                           return asc ? data.visible.value(a).label <
                                            data.visible.value(b).label
                                      : data.visible.value(a).label >
                                            data.visible.value(b).label;
                         });
        rebuild();
      });
    }
    auto group = menu->addAction("创建显示组…");
    group->setObjectName("probeCreateGroup");
    group->setEnabled(!stored.empty());
    connect(group, &QAction::triggered, this, [this] {
      saveGroup(QSet<QString>(stored.cbegin(), stored.cend()));
    });
    menu->popup(table->viewport()->mapToGlobal(point));
  }
  void report() {
    auto d = new QDialog(this);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setWindowTitle("报告探查值");
    auto f = new QFormLayout(d);
    auto path = new QLineEdit("abaqus.rpt");
    path->setObjectName("probeReportFile");
    auto select = new QPushButton("选择…");
    auto top = new QHBoxLayout;
    top->addWidget(path);
    top->addWidget(select);
    f->addRow("文件名", top);
    connect(select, &QPushButton::clicked, d, [=] {
      auto name = QFileDialog::getSaveFileName(
          d, "选择报告文件", path->text(), "报告 (*.rpt);;文本 (*.txt)",
          nullptr, QFileDialog::DontConfirmOverwrite);
      if (!name.isEmpty())
        path->setText(name);
    });
    auto append = new QCheckBox("追加到文件");
    append->setObjectName("probeAppend");
    append->setChecked(true);
    f->addRow(append);
    auto warning = new QLabel;
    warning->setWordWrap(true);
    f->addRow(warning);
    auto buttons =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setObjectName("probeReportOK");
    buttons->button(QDialogButtonBox::Ok)->setText("确定");
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    f->addRow(buttons);
    connect(buttons, &QDialogButtonBox::rejected, d, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, d, [=] {
      auto name = path->text().trimmed();
      auto suffix = QFileInfo(name).suffix().toLower();
      if (suffix != "rpt" && suffix != "txt") {
        warning->setText("请选择 .rpt 或 .txt 报告文件。");
        return;
      }
      QByteArray body;
      QTextStream out(&body);
      out << "\n"
          << context->text() << '\t'
          << (data.nodal ? kind->currentText() : position->currentText())
          << '\n';
      out << headers().mid(1).join('\t') << '\n';
      for (auto key : stored) {
        if (!data.visible.contains(key))
          continue;
        const auto e = data.visible.value(key);
        if (e.node) {
          auto row = data.nodeCells(e);
          auto sources = row[6].split('\n'), values = row[7].split('\n');
          auto sections = row.value(8).split('\n');
          for (int i = 0; i < values.size(); ++i) {
            out << row.mid(1, 5).join('\t') << '\t' << sources.value(i) << '\t'
                << values[i];
            if (data.probe.layered)
              out << '\t'
                  << (sections.value(i).isEmpty() ? QString("—")
                                                  : sections.value(i));
            out << '\n';
          }
          continue;
        }
        const auto conn = data.nodes(e);
        for (auto row : data.read(e, components->currentIndex()))
          out << e.instance << '\t' << e.label << '\t' << conn << '\t'
              << row.section << '\t' << row.ply << '\t' << row.site << '\t'
              << row.value << '\n';
      }
      out.flush();
      if (append->isChecked()) {
        QFile file(name);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Append) ||
            file.write(body) != body.size() || !file.flush()) {
          warning->setText(file.errorString());
          return;
        }
      } else {
        if (QFile::exists(name) &&
            QMessageBox::question(d, "覆盖报告", "覆盖已有报告文件？",
                                  QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::No) != QMessageBox::Yes)
          return;
        QSaveFile file(name);
        if (!file.open(QIODevice::WriteOnly) ||
            file.write(body) != body.size() || !file.commit()) {
          warning->setText(file.errorString());
          return;
        }
      }
      message->setText("已写入 " + QFileInfo(name).fileName());
      d->accept();
    });
    d->resize(460, d->sizeHint().height());
    d->open();
  }
  bool eventFilter(QObject *o, QEvent *event) override {
    if (o != view || !isVisible() || QApplication::activeModalWidget())
      return false;
    if (event->type() == QEvent::Leave) {
      preview({});
      return false;
    }
    auto t = event->type();
    if (t != QEvent::MouseMove && t != QEvent::MouseButtonPress &&
        t != QEvent::MouseButtonRelease)
      return false;
    auto mouse = static_cast<QMouseEvent *>(event);
    if (mouse->button() == Qt::MiddleButton) {
      if (t == QEvent::MouseButtonRelease)
        reject();
      return true;
    }
    if (method->currentIndex() != 0 ||
        (t != QEvent::MouseMove && mouse->button() != Qt::LeftButton))
      return false;
    if (t == QEvent::MouseButtonPress)
      return true;
    sync();
    auto size = scene->GetRenderWindow()->GetSize();
    const auto p = mouse->position();
    bool hit = picker->Pick(
        p.x() * size[0] / view->width(),
        (view->height() - 1 - p.y()) * size[1] / view->height(), 0, scene);
    if (data.nodal) {
      auto grid = surface();
      auto id = hit ? picker->GetPointId() : -1;
      if (id < 0 &&
          points->Pick(p.x() * size[0] / view->width(),
                       (view->height() - 1 - p.y()) * size[1] / view->height(),
                       0, scene))
        id = points->GetPointId();
      id = frontNode(scene, grid, id);
      if (id >= 0) {
        double xyz[3];
        grid->GetPoint(id, xyz);
        scene->SetWorldPoint(xyz[0], xyz[1], xyz[2], 1.);
        scene->WorldToDisplay();
        auto q = scene->GetDisplayPoint();
        if (std::hypot(p.x() - q[0] * view->width() / size[0],
                       p.y() - view->height() + 1 +
                           q[1] * view->height() / size[1]) > 10.)
          id = -1;
      }
      preview(data.faces.value(id));
    } else
      preview(hit ? data.faces.value(picker->GetCellId()) : QString());
    if (t == QEvent::MouseButtonRelease && !hover.isEmpty())
      add({hover});
    return true;
  }
  void reject() override {
    if (!stored.empty() &&
        QMessageBox::question(this, "取消探查",
                              "退出探查将清除表中的数据。是否继续？",
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes)
      return;
    done(QDialog::Rejected);
  }

public:
  QLabel *context;
  QComboBox *position, *components, *kind;
  ProbeData data;
  std::function<vtkDataSet *()> surface;
  std::function<void(QString)> highlight;
  std::function<void()> sync;
  std::function<QSet<QString>(QString)> members;
  std::function<void(QSet<QString>)> saveGroup;
  void rebuild() {
    QSignalBlocker hold(table);
    stored.removeIf(
        [this](const auto &key) { return !data.visible.contains(key); });
    annotated.intersect(QSet<QString>(stored.cbegin(), stored.cend()));
    auto names = headers();
    if (currentColumn >= names.size())
      currentColumn = 7;
    if (table->columnCount() != names.size()) {
      table->setColumnCount(names.size());
      if (names.size() == 9) {
        table->setColumnWidth(8, 122);
        if (width() < 925)
          resize(925, height());
      }
    }
    table->setHorizontalHeaderLabels(names);
    table->setRowCount(int(stored.size()) + 1);
    paintRow(0, hover);
    for (int i = 0; i < stored.size(); ++i)
      paintRow(i + 1, stored[i]);
    all->setEnabled(!stored.isEmpty());
    all->setChecked(!stored.isEmpty() && annotated.size() == stored.size());
    write->setEnabled(!stored.isEmpty());
    message->setText(data.message);
    redraw();
  }
  void reload(QStringList names) {
    preview({});
    auto update = [](QComboBox *box, const QStringList &items) {
      QSignalBlocker hold(box);
      auto current = box->currentText();
      box->clear();
      box->addItems(items);
      if (items.contains(current))
        box->setCurrentText(current);
    };
    update(instances, data.instances);
    update(groups, names);
    QSignalBlocker hold(components);
    auto model = qobject_cast<QStandardItemModel *>(components->model());
    model->item(1)->setText(data.vector ? "全部" : "全部直接分量");
    model->item(1)->setEnabled(data.direct || data.vector);
    model->item(2)->setEnabled(data.principal);
    if (!model->item(components->currentIndex())->isEnabled())
      components->setCurrentIndex(0);
    rebuild();
  }
  ElementProbe(QWidget *parent, QWidget *widget, vtkRenderer *renderer,
               vtkActor *model, const CaeOdbReader &db)
      : QDialog(parent), view(widget), scene(renderer), data(db) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle("探查值");
    setObjectName("elementProbe");
    auto layout = new QVBoxLayout(this);
    auto line = [layout]() {
      auto row = new QHBoxLayout;
      layout->addLayout(row);
      return row;
    };
    auto output = line();
    context = new QLabel;
    context->setTextFormat(Qt::PlainText);
    context->setObjectName("probeContext");
    context->setWordWrap(true);
    output->addWidget(context, 1);
    for (auto id : {"resultStepFrameAction", "resultFieldOutput",
                    "resultSectionPoints"}) {
      auto action = parent->findChild<QAction *>(id);
      if (!action)
        continue;
      auto button = new QToolButton;
      button->setDefaultAction(action);
      output->addWidget(button);
    }
    auto settings = line();
    auto choice = [settings](QString title, QString id, QStringList values) {
      auto b = new QComboBox;
      b->setObjectName(id);
      b->addItems(values);
      settings->addWidget(new QLabel(title));
      settings->addWidget(b, 1);
      return b;
    };
    kind = choice("探查", "probeKind", {"单元", "节点"});
    components =
        choice("分量", "probeComponents", {"已选", "全部直接分量", "全部主值"});
    position = choice("位置", "probePosition", positions);
    auto positionLabel = settings->itemAt(settings->count() - 2)->widget();
    qobject_cast<QStandardItemModel *>(position->model())
        ->item(3)
        ->setEnabled(false);
    auto source = line();
    method = new QComboBox;
    method->setObjectName("probeMethod");
    method->addItems({"从视口选择", "键入标签", "选择显示组"});
    source->addWidget(method);
    auto help = new QLabel("悬停预览，左键保留，中键退出");
    source->addWidget(help);
    auto owner = new QLabel("部件实例");
    source->addWidget(owner);
    instances = new QComboBox;
    instances->setObjectName("probeInstance");
    source->addWidget(instances);
    labels = new QLineEdit;
    labels->setObjectName("probeLabels");
    labels->setPlaceholderText("单元号，逗号分隔后回车");
    source->addWidget(labels, 1);
    groups = new QComboBox;
    groups->setObjectName("probeGroups");
    source->addWidget(groups);
    source->addStretch();
    auto choose = [=] {
      int i = method->currentIndex();
      help->setVisible(i == 0);
      owner->setVisible(i == 1);
      instances->setVisible(i == 1);
      labels->setVisible(i == 1);
      groups->setVisible(i == 2);
      preview({});
      if (i == 1)
        labels->setFocus();
    };
    choose();
    connect(method, &QComboBox::currentIndexChanged, this, choose);
    connect(labels, &QLineEdit::returnPressed, this, [this] {
      QStringList list;
      for (auto item : labels->text().split(',')) {
        bool ok = false;
        int label = item.trimmed().toInt(&ok);
        auto key = (data.nodal ? "N:" : "E:") + QString::number(label) + ":" +
                   instances->currentText();
        if (!ok || !data.visible.contains(key)) {
          message->setText((data.nodal ? "当前实例中找不到节点 "
                                       : "当前实例中找不到可见单元 ") +
                           item);
          return;
        }
        list << key;
      }
      add(list);
      labels->clear();
    });
    connect(groups, &QComboBox::activated, this, [this] {
      auto selection = members(groups->currentText());
      QStringList list;
      for (auto e : data.visible)
        if (selection.contains(e.member()) ||
            selection.contains("I:" + e.instance))
          list << e.member();
      add(list, true);
    });
    readout = new QLabel;
    readout->setTextFormat(Qt::PlainText);
    readout->setWordWrap(true);
    readout->setObjectName("probeReadout");
    layout->addWidget(readout);
    table = new QTableWidget(1, 8);
    table->setObjectName("probeTable");
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionsClickable(true);
    table->horizontalHeader()->setMinimumSectionSize(38);
    const int sizes[] = {50, 85, 48, 115, 62, 74, 80, 153};
    for (int i = 0; i < 8; ++i)
      table->setColumnWidth(i, sizes[i]);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(table, &QWidget::customContextMenuRequested, this,
            &ElementProbe::editTable);
    connect(table->horizontalHeader(), &QHeaderView::sectionClicked, this,
            [this](int i) {
              if (i == 0)
                all->click();
              else {
                currentColumn = i;
                QSignalBlocker hold(table);
                paintRow(0, hover);
              }
            });
    connect(table, &QTableWidget::itemChanged, this,
            [this](QTableWidgetItem *item) {
              if (item->column() || item->row() < 1)
                return;
              auto key = stored.at(item->row() - 1);
              if (item->checkState() == Qt::Checked)
                annotated.insert(key);
              else
                annotated.remove(key);
              all->setChecked(annotated.size() == stored.size());
              redraw();
            });
    layout->addWidget(table);
    message = new QLabel;
    message->setTextFormat(Qt::PlainText);
    message->setObjectName("probeMessage");
    message->setWordWrap(true);
    layout->addWidget(message);
    auto footer = line();
    all = new QCheckBox("标注全部");
    all->setObjectName("probeAnnotateAll");
    footer->addWidget(all);
    connect(all, &QCheckBox::clicked, this, [this](bool on) {
      annotated.clear();
      if (on)
        for (auto key : stored)
          annotated.insert(key);
      rebuild();
    });
    footer->addStretch();
    write = new QPushButton("写入文件…");
    write->setObjectName("probeWrite");
    auto cancel = new QPushButton("取消");
    cancel->setObjectName("probeCancel");
    for (auto b : {write, cancel}) {
      b->setAutoDefault(false);
      footer->addWidget(b);
    }
    connect(cancel, &QPushButton::clicked, this, &ElementProbe::reject);
    connect(write, &QPushButton::clicked, this, &ElementProbe::report);
    connect(
        kind, &QComboBox::currentIndexChanged, this,
        [this, positionLabel](int i) {
          if (!stored.isEmpty()) {
            // Nested modal event processing must see the committed selection.
            // Otherwise a refresh while dismissing "No" drops the old rows.
            QSignalBlocker hold(kind);
            kind->setCurrentIndex(data.nodal ? 1 : 0);
            if (QMessageBox::question(this, "切换探查对象",
                                      "切换将清空已保留的探查值。是否继续？",
                                      QMessageBox::Yes | QMessageBox::No,
                                      QMessageBox::No) != QMessageBox::Yes)
              return;
            kind->setCurrentIndex(i);
          }
          position->setVisible(!i);
          positionLabel->setVisible(!i);
          labels->clear();
          labels->setPlaceholderText(i ? "节点号，逗号分隔后回车"
                                       : "单元号，逗号分隔后回车");
          table->setColumnWidth(4, i ? 126 : 62);
          sync();
        });
    connect(components, &QComboBox::currentIndexChanged, this, [this] {
      if (data.nodal)
        sync();
      else
        rebuild();
    });
    points->SetTolerance(.012);
    points->PickFromListOn();
    points->AddPickList(model);
    picker->SetTolerance(.0005);
    picker->PickFromListOn();
    picker->AddPickList(model);
    connect(this, &QDialog::finished, this, [this] {
      view->removeEventFilter(this);
      clearAnnotations();
      highlight({});
      scene->GetRenderWindow()->Render();
    });
  }
};
} // namespace
void CaeViewports::probeElements() {
  if (probeDialog && probeDialog->isVisible()) {
    probeDialog->raise();
    return;
  }
  auto v = w->viewer_;
  auto db = odbFiles.value(v->current_file());
  auto reader = CaeElementReader::SafeDownCast(v->reader_);
  if (!db || !reader || !v->mapper_ || !v->actor_ || w->cae_xy_->plotting()) {
    w->statusBar()->showMessage("请先打开输出数据库，显示场输出。", 4000);
    return;
  }
  cancelGroupPick();
  if (groupEditor)
    groupEditor->reject();
  v->probe_enable_->setChecked(false);
  auto d = new ElementProbe(w, v->vtk_widget_, v->renderer_, v->actor_, *db);
  probeDialog = d;
  d->surface = [v] { return v->mapper_ ? v->mapper_->GetInput() : nullptr; };
  d->highlight = [this, v](QString key) {
    previewGroup(v, key.isEmpty() ? Members{} : Members{key});
  };
  d->saveGroup = [this, d](Members keys) { saveProbeGroup(d, keys); };
  d->members = [this, v, d, db](QString name) {
    auto keys =
        resolved({false, resultGroups.value(name), {}}, blockKeys(v), v);
    if (d->data.nodal)
      resultValue::connectedNodes(*db, keys, keys);
    return keys;
  };
  if (!reader->sections)
    d->position->setCurrentIndex(State::Centroid);
  auto steps = ranges(w->active_model_name_, v);
  auto signature = [this, v, d, reader] {
    auto form = w->cae_xy_->numericForm();
    return std::make_tuple(
        v->current_time_step_index(), d->position->currentIndex(),
        v->array_combo_->currentData().toString(),
        v->result_viewport_->primary_component(), reader->GetMTime(),
        resultGroups.keys(),
        d->kind->currentIndex() ? d->components->currentIndex() : 0,
        d->kind->currentIndex(), valueOptions.average, valueOptions.boundaries,
        valueOptions.threshold, valueOptions.after, valueOptions.displayedOnly,
        valueOptions.featureEdges, valueOptions.featureAngle, form.mode,
        form.angle, v->deform_vector_->currentData().toString(),
        v->geom_->GetMTime());
  };
  d->sync = [=, last = std::optional<decltype(signature())>{}]() mutable {
    if (v->reader_ != reader || w->cae_xy_->plotting()) {
      d->done(QDialog::Rejected);
      return;
    }
    auto state = signature();
    if (last == state)
      return;
    auto [frame, pos, field, comp, time, keys, mode, nodal, average, boundaries,
          threshold, after, only, edges, edgeAngle, numeric, angle, deform,
          modified] = state;
    auto output = v->geom_->GetOutput();
    if (nodal) {
      auto plot = snapshotGroup(v);
      Members shown;
      bool restrictToPlot = only && average && !plot.all;
      if (restrictToPlot)
        shown = resolved(plot, blockKeys(v), v);
      d->data.loadNodes(
          d->surface(), output ? output->GetFieldData() : nullptr, frame, field,
          comp, mode, deform, valueOptions, {numeric, angle},
          ComplexGeometry::SafeDownCast(v->geom_),
          restrictToPlot ? &shown : nullptr, reader->sections.get());
    } else
      d->data.load(d->surface(), output ? output->GetFieldData() : nullptr,
                   reader->sections.get(), frame,
                   field.startsWith("C:") ? field.mid(2) : QString(), comp,
                   pos);
    QString step = QString("帧 %1").arg(frame);
    for (auto s : steps)
      if (s.has(frame))
        step =
            QString("%1   帧 %2").arg(s.name).arg(frame - s.first + s.offset);
    d->context->setText(QString("场输出   %1   %2").arg(step, field.mid(2)));
    d->reload(keys);
    last = signature();
  };
  auto tick = new QTimer(d);
  connect(tick, &QTimer::timeout, d, [d] { d->sync(); });
  connect(d->position, &QComboBox::currentIndexChanged, d, [d] { d->sync(); });
  connect(d, &QDialog::finished, tick, &QTimer::stop);
  auto finish = [d] {
    if (d->isVisible())
      d->done(QDialog::Rejected);
  };
  connect(v, &VtkViewer::viewportSourceChanging, d, finish);
  connect(w->module_tabs_, &QTabBar::currentChanged, d, finish);
  for (auto action : plotActions)
    connect(action, &QAction::triggered, d, finish);
  d->sync();
  v->vtk_widget_->installEventFilter(d);
  d->resize(728, 424);
  d->move(w->mapToGlobal(QPoint(8, 136)));
  d->show();
  tick->start(90);
}
} // namespace gmp
#endif
