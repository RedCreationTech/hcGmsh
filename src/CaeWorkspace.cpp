#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "StepView.h"
#include "gmp/GmshPanel.h"
#include "gmp/MainWindow.h"
#include "gmp/MoosePanel.h"
#include "gmp/PropertyEditor.h"
#include "gmp/VtkViewer.h"
#include <QVTKOpenGLNativeWidget.h>
#include <QtWidgets>
#include <vtkActor.h>
#include <vtkCellData.h>
#include <vtkCellPicker.h>
#include <vtkDataSetMapper.h>
#include <vtkGenericOpenGLRenderWindow.h>
#include <vtkProperty.h>
#include <vtkRenderer.h>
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
  static const QMap<QString, QString> words{{"Steps", "分析步"},
                                            {"BC", "边界条件"},
                                            {"Loads", "载荷"},
                                            {"field", "场输出请求"},
                                            {"history", "历史输出请求"},
                                            {"Interactions", "相互作用"},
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

public:
  Curve() { setMinimumHeight(128); }
  void set(QList<QPointF> p) {
    pts = p;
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
  }
};
} // namespace
class CaeWorkspace : public QObject {
  MainWindow *w;
  VtkViewer *v;
  QPointer<QDialog> box;
  QLabel *status = nullptr;
  QTableWidget *table = nullptr;
  QString session;
  QString current;
  bool changing = false;
  QList<vtkSmartPointer<vtkActor>> overlays;
  QMap<vtkActor *, QString> targets;
  QPointer<QComboBox> picking;
  QMap<QString, QMenu *> menus;
  QList<Row *> rows(QString kind) const {
    QList<Row *> result;
    auto root = w->find_root_item(rootName(kind));
    if (!root)
      return result;
    for (int i = 0; i < root->childCount(); ++i) {
      auto r = root->child(i);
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
  void clearActors() {
    for (auto a : overlays)
      v->renderer_->RemoveActor(a);
    targets.clear();
    if (!overlays.empty()) {
      overlays.clear();
      v->render_window_->Render();
    }
    picking = nullptr;
  }
  void close() {
    clearActors();
    if (box) {
      box->hide();
      box->deleteLater();
      box = nullptr;
    }
    status = nullptr;
    table = nullptr;
  }
  QVBoxLayout *window(QString title, int width = 425) {
    close();
    session = w->model_session_.session_id();
    box = new QDialog(w, Qt::Tool);
    box->setObjectName("caeDialog");
    box->setWindowTitle(title);
    auto l = new QVBoxLayout(box);
    l->setContentsMargins(13, 11, 13, 12);
    l->setSpacing(8);
    auto heading = new QLabel(title);
    heading->setStyleSheet("font-weight:bold;font-size:14px;color:#173959;"
                           "padding:4px;border-bottom:1px solid #adc3d9");
    l->addWidget(heading);
    status = new QLabel;
    status->setObjectName("caeMessage");
    status->setWordWrap(true);
    status->setStyleSheet("color:#325676;background:#edf4fc;padding:5px");
    l->addWidget(status);
    box->setFixedWidth(width);
    connect(box, &QDialog::rejected, this, [this] { close(); });
    return l;
  }
  void show() {
    box->adjustSize();
    box->move(w->mapToGlobal(QPoint(13, 99)));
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
    table = new QTableWidget(0, cols.size());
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
  void append(QStringList values) {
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
  bool save(QString kind, QString old, QString name, Data p, int index = -1) {
    if (!QRegularExpression("^[\\p{L}_][\\p{L}\\p{N}_.-]*$")
             .match(name)
             .hasMatch() ||
        name == "Initial") {
      notice("名称须以字母或下划线开头，不能使用 Initial");
      return false;
    }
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
    return QStringList{"Loads", "BC", "field", "history"}.contains(k);
  }
  void manager(QString k, QString focus = {}) {
    auto l = window(label(k) + "管理器", k == "Jobs" ? 665 : 605);
    bool matrix = byStep(k);
    auto steps = rows("Steps");
    auto keys = ids(steps);
    QStringList heads{"名称", "类型"};
    if (matrix)
      heads << QStringList{"Initial"} << names("Steps");
    else if (k == "Steps")
      heads << "时间周期" << "状态";
    else if (k == "Jobs")
      heads << "状态" << "结果";
    else if (k == "Interactions")
      heads << "主面 / 宿主" << "从面 / 内嵌区";
    grid(l, heads);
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
      else if (k == "Jobs")
        values << p.value("status").toString()
               << QFileInfo(p["exodus"].toString()).fileName();
      else if (k == "Interactions")
        values << p["primary"].toString() << p["secondary"].toString();
      append(values);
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
                notice("当前分析步  " + stepName() + "  ·  双击状态格编辑");
              });
    auto actions = line(l);
    button(actions, "创建…", "caeNew", [this, k] { create(k); });
    auto modify = [this, k] {
      auto name = selected();
      if (!row(k, name)) {
        notice("请选择可编辑的行");
        return;
      }
      if (k == "Jobs")
        monitor(name);
      else
        editor(k, name);
    };
    connect(table, &QTableWidget::cellDoubleClicked, box,
            [modify] { modify(); });
    button(actions, k == "Jobs" ? "监控…" : "编辑…", "caeEdit", modify);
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
      notice("Initial 为初始状态。当前求解器一次只执行一个活动分析步。");
    } else if (matrix) {
      for (bool reset : {false, true})
        button(actions, reset ? "恢复传递" : "停用 / 恢复",
               reset ? "caeReset" : "caeDisable", [this, k, reset] {
                 auto n = selected();
                 auto r = row(k, n);
                 if (!r)
                   return;
                 auto p = data(r);
                 auto keys = ids(rows("Steps"));
                 auto origin = p.value("_cae_start", "Initial").toString();
                 if (keys.indexOf(current) <= keys.indexOf(origin)) {
                   notice("请选择创建步之后的状态格");
                   return;
                 }
                 auto updates = step_view::changes(p);
                 if (reset)
                   updates.remove(current);
                 else {
                   auto delta = updates[current].toMap();
                   delta["_active"] = step_view::at(p, keys, current).isEmpty();
                   updates[current] = delta;
                 }
                 p["_cae_start"] = origin;
                 step_view::setChanges(p, updates);
                 if (save(k, n, n, p))
                   manager(k, n);
               });
      notice("当前分析步  " + stepName() +
             "  ·  选择状态格修改、停用或恢复传递");
    } else if (k == "Jobs") {
      button(actions, "提交", "caeSubmit", [this] { submit(selected()); });
      button(actions, "结果", "caeResults", [this] { results(selected()); });
      button(actions, "写入输入", "caeWrite", [this] { snapshot(selected()); });
      notice("创建后单独提交。写入输入保存本次输入和网格副本。");
    } else
      notice("选择对象后编辑，取消操作不写入模型。");
    button(actions, "关闭", "caeClose", [this] { close(); });
    show();
  }
  void create(QString k) {
    if (k == "Jobs") {
      jobEditor();
      return;
    }
    if (k == "Interactions") {
      interaction({});
      return;
    }
    if (k == "Steps") {
      stepEditor();
      return;
    }
    editor(k, {});
  }
  void stepEditor(QString old = {}, QString copy = {}) {
    auto p = old.isEmpty() && copy.isEmpty()
                 ? w->default_params_for_kind("Steps")
                 : data(row("Steps", old.isEmpty() ? copy : old));
    auto l =
        window(old.isEmpty() ? (copy.isEmpty() ? "创建分析步" : "复制分析步")
                             : "编辑分析步");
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
    after->setEnabled(old.isEmpty());
    auto type = choice(f, "分析过程", "caeProcedure", {"Transient", "Steady"},
                       p.value("type", "Transient").toString());
    auto tabs = new QTabWidget;
    l->addWidget(tabs);
    auto basic = new QWidget;
    auto increments = new QWidget;
    tabs->addTab(basic, "基本");
    tabs->addTab(increments, "增量");
    auto form = new QFormLayout(basic);
    auto dtForm = new QFormLayout(increments);
    auto period = edit(form, "时间周期", "caePeriod",
                       p.value("end_time", "1").toString());
    auto dt =
        edit(dtForm, "初始增量", "caeDt", p.value("dt", "0.01").toString());
    auto max = edit(dtForm, "最大增量步数", "caeMax",
                    p.value("num_steps", "100000").toString());
    auto update = [=] {
      tabs->setTabEnabled(1, type->currentIndex() == 0);
      period->setEnabled(type->currentIndex() == 0);
    };
    connect(type, &QComboBox::currentIndexChanged, box, update);
    update();
    notice("瞬态参数使用现有 Transient 映射。模态、显式及扰动过程暂不可用。");
    auto a = line(l);
    button(a, "确定", "caeOK", [=]() mutable {
      if (type->currentIndex() < 0) {
        notice("当前过程未接入");
        return;
      }
      p["type"] = type->currentText();
      p["_cae_disabled"] = p.value("_cae_disabled", false);
      if (type->currentIndex() == 0) {
        if (!(period->text().toDouble() > 0 && dt->text().toDouble() > 0 &&
              dt->text().toDouble() <= period->text().toDouble() &&
              max->text().toInt() > 0)) {
          notice("周期和增量须为正，且初始增量不能超过周期");
          return;
        }
        p["dt"] = dt->text();
        p["end_time"] = period->text();
        p["num_steps"] = max->text();
      } else
        for (auto key :
             {"dt", "end_time", "start_time", "scheme", "dtmin", "dtmax",
              "timestepper_type", "num_steps", "predictor_type"})
          p.remove(key);
      auto n = name->text().trimmed();
      if (save("Steps", old, n, p, after->currentIndex())) {
        current = stepId(n);
        manager("Steps", n);
      }
    });
    button(a, "取消", "caeCancel", [this] { manager("Steps"); });
    show();
  }

  void editor(QString k, QString old) {
    if (k == "Steps") {
      stepEditor(old);
      return;
    }
    if (k == "Interactions") {
      interaction(old);
      return;
    }
    auto base = old.isEmpty() ? w->default_params_for_kind(rootName(k))
                              : data(row(k, old));
    auto keys = ids(rows("Steps"));
    stepName();
    if (current == "Initial" && k != "BC" && byStep(k) && keys.size() > 1)
      current = keys[1];
    auto p = step_view::at(base, keys, current);
    if (p.empty())
      p = base;
    bool field = k == "field", hist = k == "history", bc = k == "BC";
    auto l = window((old.isEmpty() ? "创建" : "编辑") + label(k));
    auto f = new QFormLayout;
    l->addLayout(f);
    auto n = edit(f, "名称", "caeName",
                  old.isEmpty() ? w->unique_child_name(
                                      w->find_root_item(rootName(k)), k + "-1")
                                : old);
    QStringList steps = names("Steps");
    if (bc)
      steps.prepend("Initial");
    auto step = choice(f, "分析步", "caeStep", steps, stepName());
    if (step->currentIndex() < 0 && step->count())
      step->setCurrentIndex(0);
    step->setEnabled(old.isEmpty());
    QComboBox *type = nullptr, *zone = nullptr, *amplitude = nullptr;
    QLineEdit *value = nullptr, *variable = nullptr;
    if (field) {
      type = choice(f, "区域", "caeDomain", {"当前物理场的块区域"});
      value = edit(f, "等时间间隔", "caeValue",
                   p.value("times_interval", "0.1").toString());
      variable = edit(f, "材料变量", "caeVariable",
                      p.value("field_outputs").toString());
      notice(
          "Exodus 场输出。附加变量使用现有 CDP 映射，空白表示没有附加变量。");
    } else if (hist) {
      type = choice(f, "变量", "caeKind", {"反力  RF1 / RF2 / RF3", "平均位移"},
                    {});
      type->setCurrentIndex(p["hist_displacement_avg"] == "true" ? 1 : 0);
      zone = choice(f, "区域", "caeRegion", boundaries(),
                    p["hist_boundary"].toString());
      choice(f, "频率", "caeFrequency", {"每个增量"});
      variable = edit(f, "位移变量", "caeVariable",
                      p.value("hist_disp_variable", "disp_z").toString());
      notice("历史输出写入 CSV。反力使用所选边界的残差求和。");
    } else {
      auto options =
          bc ? QStringList{"DirichletBC", "FunctionDirichletBC", "NeumannBC"}
             : QStringList{"BodyForce", "Pressure", "HeatSource"};
      auto initial = p["type"].toString();
      if (!initial.isEmpty() && !options.contains(initial))
        options << initial;
      type = choice(f, "类型", "caeKind", options, initial);
      zone = choice(f, "区域", "caeRegion", {}, {});
      auto update = [=] {
        bool surface = bc || type->currentText().startsWith("Pressure");
        zone->clear();
        zone->addItems(boundaries(!surface));
        auto name = p[surface ? "boundary" : "block"].toString();
        if (zone->findText(name) >= 0)
          zone->setCurrentText(name);
      };
      connect(type, &QComboBox::currentIndexChanged, box, update);
      update();
      variable = edit(f, "变量", "caeVariable", p["variable"].toString());
      value = edit(f, "大小", "caeValue",
                   p.value("factor", p.value("value", "0")).toString());
      amplitude = choice(f, "幅值", "caeAmplitude",
                         QStringList{"恒定"} + names("Functions"),
                         p["function"].toString());
      notice("创建步之后的修改只作用于当前步及后续继承步。");
    }
    auto a = line(l);
    button(a, "确定", "caeOK", [=]() mutable {
      if (step->currentIndex() < 0) {
        notice("请先创建分析步");
        return;
      }
      auto sid = stepId(step->currentText());
      auto origin =
          base.value("_cae_start", old.isEmpty() ? sid : QString("Initial"))
              .toString();
      if (keys.indexOf(sid) < keys.indexOf(origin)) {
        notice("无法在创建步之前修改");
        return;
      }
      Data patch;
      if (zone && zone->currentText().isEmpty()) {
        notice("未选择有效物理组，请检查网格清单");
        return;
      }
      if (field) {
        if (!(value->text().toDouble() > 0)) {
          notice("间隔必须为正");
          return;
        }
        patch = {{"times_enabled", "true"},
                 {"times_interval", value->text()},
                 {"field_outputs", variable->text().trimmed()},
                 {"output_exodus", "true"}};
        if (auto r = row("Steps", step->currentText()))
          patch["times_end"] = data(r).value("end_time", "1");
      } else if (hist) {
        patch = {
            {"hist_reaction_force", type->currentIndex() ? "false" : "true"},
            {"hist_displacement_avg", type->currentIndex() ? "true" : "false"},
            {"hist_boundary", zone->currentText()},
            {"hist_disp_variable", variable->text()},
            {"csv_execute_on", "initial timestep_end"},
            {"output_csv", "true"}};
      } else {
        bool valid;
        double x = value->text().toDouble(&valid);
        if (!valid || !std::isfinite(x) ||
            variable->text().trimmed().isEmpty()) {
          notice("请填写变量和有限数值");
          return;
        }
        bool pressure = type->currentText().startsWith("Pressure");
        patch = {{"type", type->currentText()},
                 {"variable", variable->text().trimmed()},
                 {pressure ? "factor" : "value", value->text()},
                 {bc || pressure ? "boundary" : "block", zone->currentText()}};
        if (amplitude->currentIndex() > 0)
          patch["function"] = amplitude->currentText();
        if (type->currentText() == "FunctionDirichletBC" &&
            !patch.contains("function")) {
          notice("请选择幅值函数");
          return;
        }
        for (auto name : {"block", "boundary", "factor", "function", "value"})
          if (!patch.contains(name))
            patch[name] = QVariant();
      }
      if (sid == origin) {
        for (auto key : patch.keys())
          if (!patch[key].isValid())
            base.remove(key);
          else
            base[key] = patch[key];
      } else {
        auto updates = step_view::changes(base);
        patch["_active"] = true;
        updates[sid] = patch;
        step_view::setChanges(base, updates);
      }
      base["_cae_start"] = origin;
      if (hist || field)
        base["_cae_request"] = k;
      auto name = n->text().trimmed();
      if (save(k, old, name, base)) {
        current = sid;
        manager(k, name);
      }
    });
    button(a, "取消", "caeCancel", [this, k] { manager(k); });
    show();
  }
  void colorRegions(QString first, QString second, bool volume) {
    clearActors();
    auto mesh = v->mesh_grid_;
    if (!mesh ||
        QFileInfo(v->current_file()) != QFileInfo(w->mesh_snapshot_.mesh_path))
      return;
    auto tags = mesh->GetCellData()->GetArray("phys_id"),
         dims = mesh->GetCellData()->GetArray("phys_dim");
    if (!tags || !dims)
      return;
    for (auto group : w->mesh_snapshot_.groups) {
      if (group.dim != w->mesh_snapshot_.mesh_dim - (volume ? 0 : 1))
        continue;
      vtkNew<vtkUnstructuredGrid> subset;
      subset->SetPoints(mesh->GetPoints());
      subset->Allocate();
      for (vtkIdType i = 0; i < mesh->GetNumberOfCells(); ++i)
        if (dims->GetTuple1(i) == group.dim &&
            group.tags.contains(int(tags->GetTuple1(i))))
          subset->InsertNextCell(mesh->GetCellType(i),
                                 mesh->GetCell(i)->GetPointIds());
      if (!subset->GetNumberOfCells())
        continue;
      vtkNew<vtkDataSetMapper> mapper;
      mapper->SetInputData(subset);
      mapper->ScalarVisibilityOff();
      mapper->SetResolveCoincidentTopologyToPolygonOffset();
      mapper->SetRelativeCoincidentTopologyPolygonOffsetParameters(-2, -3);
      auto a = vtkSmartPointer<vtkActor>::New();
      a->SetMapper(mapper);
      auto c = group.name == first    ? QColor("#ee3149")
               : group.name == second ? QColor("#c139db")
                                      : QColor("#72b8db");
      auto prop = a->GetProperty();
      prop->SetColor(c.redF(), c.greenF(), c.blueF());
      prop->SetAmbient(.55);
      prop->SetOpacity(group.name == first || group.name == second ? 1 : .25);
      v->renderer_->AddActor(a);
      overlays << a;
      targets[a] = group.name;
    }
    v->render_window_->Render();
  }
  bool eventFilter(QObject *o, QEvent *e) override {
    if (!picking || o != v->vtk_widget_ || !box)
      return false;
    if (e->type() == QEvent::KeyPress &&
        static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
      picking = nullptr;
      notice("已退出选取");
      return true;
    }
    if (e->type() != QEvent::MouseButtonPress)
      return false;
    auto event = static_cast<QMouseEvent *>(e);
    if (event->button() == Qt::MiddleButton) {
      picking = nullptr;
      notice("选择已完成");
      return true;
    }
    if (event->button() != Qt::LeftButton)
      return false;
    vtkNew<vtkCellPicker> picker;
    picker->PickFromListOn();
    for (auto a : overlays)
      picker->AddPickList(a);
    auto p = event->position();
    auto size = v->render_window_->GetSize();
    picker->Pick(p.x() * size[0] / v->vtk_widget_->width(),
                 size[1] - 1 - p.y() * size[1] / v->vtk_widget_->height(), 0,
                 v->renderer_);
    auto hit = targets.value(picker->GetActor());
    if (hit.isEmpty())
      notice("未命中物理组，请重选或使用下拉列表");
    else {
      auto c = picking;
      c->setCurrentText(hit);
      picking = c;
      notice("已选 " + hit + " · 中键完成");
    }
    return true;
  }
  void interaction(QString old) {
    auto p = old.isEmpty() ? w->default_params_for_kind("Interactions")
                           : data(row("Interactions", old));
    auto l =
        window(old.isEmpty() ? "创建相互作用 / 约束" : "编辑相互作用 / 约束");
    auto f = new QFormLayout;
    l->addLayout(f);
    auto n = edit(
        f, "名称", "caeName",
        old.isEmpty()
            ? w->unique_child_name(w->find_root_item("Interactions"), "Int-1")
            : old);
    auto type =
        choice(f, "类型", "caeKind", {"表面与表面接触", "绑定", "内嵌区域"});
    type->setCurrentIndex(p["type"] == "Tie"        ? 1
                          : p["type"] == "Embedded" ? 2
                                                    : 0);
    auto a = choice(f, "主面", "caePrimary", {});
    auto b = choice(f, "从面", "caeSecondary", {});
    auto tools = line(l);
    button(tools, "重选红色区域", "caePickMain", [this, a] {
      picking = a;
      notice("选择主区域，中键完成");
    });
    button(tools, "重选品红区域", "caePickSecond", [this, b] {
      picking = b;
      notice("选择从区域，中键完成");
    });
    button(tools, "交换", "caeSwap", [=] {
      auto i = a->currentIndex();
      a->setCurrentIndex(b->currentIndex());
      b->setCurrentIndex(i);
    });
    auto form = new QFormLayout;
    l->addLayout(form);
    auto friction = edit(form, "摩擦系数", "caeFriction",
                         p.value("friction_coefficient", "0.2").toString());
    auto tolerance = edit(form, "位置容差", "caeTolerance",
                          p.value("tolerance", "0.001").toString());
    auto repaint = [=] {
      if (a->currentIndex() >= 0 && a->currentIndex() != b->currentIndex())
        notice("主区域 " + a->currentText() + "  ·  从区域 " +
               b->currentText() +
               (type->currentIndex() ? "  ·  仅保存定义，不支持求解" : ""));
      colorRegions(a->currentText(), b->currentText(),
                   type->currentIndex() == 2);
    };
    auto update = [=] {
      bool embedded = type->currentIndex() == 2;
      qobject_cast<QLabel *>(f->labelForField(a))
          ->setText(embedded ? "宿主区域" : "主面");
      qobject_cast<QLabel *>(f->labelForField(b))
          ->setText(embedded ? "内嵌区域" : "从面");
      for (auto c : {a, b}) {
        QSignalBlocker lock(c);
        c->clear();
        c->addItems(boundaries(embedded));
        auto value = p[c == a ? "primary" : "secondary"].toString();
        c->setCurrentIndex(c->findText(value) >= 0 ? c->findText(value)
                           : c == a                ? 0
                                                   : 1);
      }
      form->setRowVisible(friction, type->currentIndex() == 0);
      form->setRowVisible(tolerance, type->currentIndex() != 0);
      notice(type->currentIndex()
                 ? "仅保存约束定义，当前输入映射不支持，提交会被阻止。"
                 : "主面为红色，从面为品红色。接触支持由应用档案校验。");
      repaint();
    };
    connect(type, &QComboBox::currentIndexChanged, box, update);
    for (auto c : {a, b})
      connect(c, &QComboBox::currentIndexChanged, box, repaint);
    update();
    auto buttons = line(l);
    button(buttons, "确定", "caeOK", [=]() mutable {
      if (a->currentIndex() < 0 || b->currentIndex() < 0 ||
          a->currentText() == b->currentText()) {
        notice("请指定两个不同的区域");
        return;
      }
      bool valid;
      auto number = (type->currentIndex() ? tolerance : friction)
                        ->text()
                        .toDouble(&valid);
      if (!valid || !std::isfinite(number) || number < 0) {
        notice("请输入非负数");
        return;
      }
      if (type->currentIndex())
        p = {{"type", type->currentIndex() == 1 ? "Tie" : "Embedded"},
             {"tolerance", QString::number(number)}};
      else {
        if (p["type"] != "Contact")
          p = w->default_params_for_kind("Interactions");
        p["friction_coefficient"] = QString::number(number);
      }
      p["primary"] = a->currentText();
      p["secondary"] = b->currentText();
      auto name = n->text().trimmed();
      if (save("Interactions", old, name, p))
        manager("Interactions", name);
    });
    button(buttons, "取消", "caeCancel", [this] { manager("Interactions"); });
    show();
  }

  QString running;
  int logStart = 0;
  Data previousPaths;
  void jobEditor() {
    auto l = window("创建作业");
    auto f = new QFormLayout;
    l->addLayout(f);
    auto name = edit(f, "名称", "caeName",
                     w->unique_child_name(w->find_root_item("Jobs"), "Job-1"));
    choice(f, "来源", "caeSource",
           {QFileInfo(w->project_path_).completeBaseName().isEmpty()
                ? "当前模型"
                : QFileInfo(w->project_path_).completeBaseName()});
    auto exec = edit(f, "本地求解器", "caeExec",
                     w->moose_panel_->moose_settings()["exec_path"].toString());
    notice("创建只登记作业，提交时检查模型并保存独立输入与网格。");
    auto a = line(l);
    button(a, "确定", "caeOK", [=] {
      auto n = name->text().trimmed();
      if (save("Jobs", {}, n,
               {{"type", "本地分析"},
                {"status", "Created"},
                {"exec", exec->text()}}))
        manager("Jobs", n);
    });
    button(a, "取消", "caeCancel", [this] { manager("Jobs"); });
    show();
  }
  bool snapshot(QString job) {
    auto r = row("Jobs", job);
    if (!r || data(r)["status"] != "Created") {
      notice("请新建作业，以保留已有运行记录");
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
    auto p = data(row("Jobs", job));
    auto settings = w->moose_panel_->moose_settings();
    auto mesh = settings["mesh_path"].toString();
    QDir folder(QFileInfo(w->project_path_).absolutePath() + "/.work/jobs/" +
                QUuid::createUuid().toString(QUuid::Id128));
    auto dest = folder.filePath(QFileInfo(mesh).fileName());
    auto input = folder.filePath("model.i");
    if (mesh.isEmpty() || !folder.mkpath(".") || !QFile::copy(mesh, dest)) {
      notice("无法保存网格副本");
      return false;
    }
    auto text = w->moose_panel_->input_text();
    text.replace(mesh, dest);
    QSaveFile out(input);
    auto bytes = text.toUtf8();
    if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() ||
        !out.commit()) {
      notice("无法写入输入");
      return false;
    }
    p["mesh"] = dest;
    p["input"] = input;
    p["workdir"] = folder.path();
    if (!save("Jobs", job, job, p))
      return false;
    notice("已写入 " + input);
    return true;
  }
  void submit(QString job) {
    if (w->active_ui_context_.job_running ||
        w->active_ui_context_.mesh_running) {
      notice("已有任务运行中");
      return;
    }
    if (!snapshot(job))
      return;
    auto p = data(row("Jobs", job));
    auto m = w->moose_panel_;
    auto exec = p["exec"].toString();
    if (!QFileInfo(exec).isExecutable() &&
        QStandardPaths::findExecutable(exec).isEmpty()) {
      notice("找不到本地求解器，未启动作业");
      return;
    }
    auto before = m->moose_settings();
    for (auto key : {"input_path", "workdir", "mesh_path", "exec_path"})
      previousPaths[key] = before[key];
    m->apply_moose_settings({{"input_path", p["input"]},
                             {"workdir", p["workdir"]},
                             {"mesh_path", p["mesh"]},
                             {"exec_path", exec}});
    logStart = m->log_text().size();
    w->cae_job_ = job;
    running = job;
    m->run_job();
    w->cae_job_.clear();
    if (!w->active_ui_context_.job_running) {
      running.clear();
      m->apply_moose_settings(previousPaths);
      notice("未启动，请检查预检和本地配置");
      return;
    }
    monitor(job);
  }
  void monitor(QString name) {
    auto item = row("Jobs", name);
    if (!item)
      return;
    auto p = data(item);
    auto l = window("监控作业 · " + name, 520);
    notice(QString("状态  %1     耗时  %2")
               .arg(p["status"].toString(), p["duration"].toString()));
    auto tabs = new QTabWidget;
    tabs->setObjectName("caeMonitor");
    l->addWidget(tabs);
    for (auto key : {"log", "input", "mesh", "exodus"}) {
      QString path = p[key].toString();
      auto text = new QPlainTextEdit;
      text->setReadOnly(true);
      text->setFixedHeight(205);
      text->setPlainText(
          QString(key) == "exodus" ? path : path + "\n" + readText(path));
      if (QString(key) == "log" && running == name) {
        auto timer = new QTimer(text);
        connect(timer, &QTimer::timeout, text, [this, text, name] {
          if (name == running)
            text->setPlainText(w->moose_panel_->log_text().mid(logStart));
        });
        timer->start(700);
      }
      tabs->addTab(text, QStringList{"日志", "输入文件", "网格", "结果文件"}.at(
                             tabs->count()));
    }
    auto a = line(l);
    button(a, "终止", "caeKill", [this] {
      w->moose_panel_->stop_job();
    })->setEnabled(running == name);
    button(a, "结果", "caeResults", [=] { results(name); });
    button(a, "返回", "caeBack", [=] { manager("Jobs", name); });
    show();
  }
  void results(QString name) {
    auto p = data(row("Jobs", name));
    QString file = p["exodus"].toString();
    if (!QFileInfo::exists(file) || file.isEmpty()) {
      notice("该作业没有可用的场结果");
      return;
    }
    close();
    w->module_tabs_->setCurrentIndex(11);
    v->set_exodus_file(file);
    v->apply_stage_view(4);
    v->orbit_camera(-12, 5, 1.55);
    auto l = window("可视化 · " + name, 360);
    notice(QFileInfo(file).fileName() + "  ·  原始结果单位");
    auto f = new QFormLayout;
    l->addLayout(f);
    auto vars = choice(f, "主变量", "caeField", {});
    vars->setModel(v->array_combo_->model());
    vars->setCurrentIndex(v->array_combo_->currentIndex());
    connect(vars, &QComboBox::currentIndexChanged, v->array_combo_,
            &QComboBox::setCurrentIndex);
    auto a = line(l);
    for (auto pair : QList<QPair<QString, QCheckBox *>>{
             {"变形", v->deform_enable_}, {"探针", v->probe_enable_}}) {
      auto b = new QCheckBox(pair.first);
      b->setChecked(pair.second->isChecked());
      b->setEnabled(pair.second->isEnabled());
      a->addWidget(b);
      connect(b, &QCheckBox::toggled, pair.second, &QCheckBox::setChecked);
    }
    auto scale = edit(f, "变形系数", "caeScale",
                      QString::number(v->deform_scale_->value()));
    connect(scale, &QLineEdit::editingFinished, box,
            [=] { v->deform_scale_->setValue(scale->text().toDouble()); });
    auto csv = p["csv"].toString();
    if (csv.isEmpty())
      csv = QFileInfo(file).absolutePath() + "/" +
            QFileInfo(file).completeBaseName() + ".csv";
    if (QFileInfo::exists(csv)) {
      auto lines = readText(csv).split('\n', Qt::SkipEmptyParts);
      if (!lines.isEmpty()) {
        auto fields = lines.takeFirst().trimmed().split(',');
        auto col = choice(f, "时程", "caeCurve", fields.mid(1));
        auto curve = new Curve;
        l->addWidget(curve);
        auto update = [=] {
          QList<QPointF> points;
          for (auto line : lines) {
            auto parts = line.split(',');
            bool okX, okY;
            double x = parts.value(0).toDouble(&okX),
                   y = parts.value(col->currentIndex() + 1).toDouble(&okY);
            if (okX && okY)
              points << QPointF(x, y);
          }
          curve->set(points);
          curve->setProperty("samples", points.size());
        };
        connect(col, &QComboBox::currentIndexChanged, box, update);
        update();
      }
    }
    button(l, "返回作业管理器", "caeBack", [=] {
      close();
      w->module_tabs_->setCurrentIndex(10);
      manager("Jobs", name);
    });
    show();
  }
  void route(QString k, QString name, bool createNew) {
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
      return {"Interactions"};
    case 8:
      return {"Loads", "BC"};
    case 10:
      return {"Jobs"};
    default:
      return {};
    }
  }
  void profiles() {
    auto l = window("编辑轮廓", 410);
    auto f = new QFormLayout;
    l->addLayout(f);
    auto folder = w->property("profileDirectory").toString();
    if (folder.isEmpty())
      folder =
          QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    auto library =
        new QSettings(folder + "/profiles.ini", QSettings::IniFormat, box);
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
      notice("已保存到本机轮廓库 · 未指派线域");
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
      if (!ok || !std::isfinite(theta) ||
          !(B > 0 && H > 0 && B <= 1e10 && H <= 1e10) ||
          (wall && !(T > 0 && T * (k == 3 || k == 2 ? 2 : 1) < B &&
                     T * (k == 6 ? 1 : 2) < H))) {
        notice("检查外形尺寸、壁厚及局部转角");
        return;
      }
      double A = 0, ix = 0, iy = 0, x = 0, y = 0;
      QPainterPath path;
      path.setFillRule(Qt::WindingFill);
      auto rect = [&](double u, double v, double a, double z) {
        double area = a * z;
        A += area;
        x += area * (u + a / 2);
        y += area * (v + z / 2);
        ix += area * (z * z / 12 + std::pow(v + z / 2, 2));
        iy += area * (a * a / 12 + std::pow(u + a / 2, 2));
        path.addRect(u, v, a, z);
      };
      if (round) {
        double d = k == 2 ? B - 2 * T : 0;
        A = std::acos(-1.) * (B * B - d * d) / 4;
        ix = iy = A * (B * B + d * d) / 16;
        x = y = B / 2;
        path.setFillRule(Qt::OddEvenFill);
        path.addEllipse(QRectF(0, 0, B, B));
        if (d > 0)
          path.addEllipse(QRectF(T, T, d, d));
      } else {
        if (k == 0)
          rect(0, 0, B, H);
        else {
          rect(0, 0, B, T);
          if (k != 6)
            rect(0, H - T, B, T);
          rect(k == 4 ? (B - T) / 2 : 0, T, T, H - (k == 6 ? 1 : 2) * T);
          if (k == 3)
            rect(B - T, T, T, H - 2 * T);
        }
        x /= A;
        y /= A;
        ix -= A * y * y;
        iy -= A * x * x;
      }
      if (!(A > 0 && ix > 0 && iy > 0)) {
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
      result->setProperty("ix", ix);
      result->setProperty("iy", iy);
      result->setText(QString("A = %1    I₁ = %2    I₂ = %3\n扭转常数 J = %4")
                          .arg(A)
                          .arg(ix)
                          .arg(iy)
                          .arg(round ? QString::number(ix + iy) : "未校核"));
      notice("形心局部轴 · 尺寸采用一致单位制 · 梁截面尚无求解映射");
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
      auto combo = new QComboBox;
      combo->setObjectName("caePrimaryField");
      combo->setMaximumWidth(185);
      combo->setModel(v->array_combo_->model());
      combo->setCurrentIndex(v->array_combo_->currentIndex());
      connect(combo, &QComboBox::activated, v->array_combo_,
              &QComboBox::setCurrentIndex);
      connect(v->array_combo_, &QComboBox::currentIndexChanged, combo,
              &QComboBox::setCurrentIndex);
      layout->addWidget(new QLabel("主变量"));
      layout->addWidget(combo);
      button(layout, "作业结果", "caeJobs", [this] { manager("Jobs"); });
      button(layout, "探针", "caeProbe",
             [this] { v->probe_enable_->toggle(); });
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
    for (auto k : list)
      button(layout, label(k), "cae" + k, [=] { manager(k); });
    if (list.size() < 3)
      button(layout, "创建…", "caeCreate", [=] { create(list.first()); });
    layout->addStretch();
    return true;
  }

public:
  CaeWorkspace(MainWindow *host) : QObject(host), w(host), v(host->viewer_) {
    v->vtk_widget_->installEventFilter(this);
    w->cae_toolbar_ = [this](int tab, QHBoxLayout *l) {
      return toolbar(tab, l);
    };
    w->cae_editor_ = [this](QString k, QString name, bool add) {
      if (!QStringList{"Steps", "BC", "Loads", "Outputs", "Interactions",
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
        if (!m)
          m = w->menuBar()->addMenu(label(k));
        if (k != "Jobs") {
          m->menuAction()->setVisible(false);
          menus[k] = m;
        }
        m->addAction("创建…", this, [=] { create(k); });
        m->addAction("管理器…", this, [=] { manager(k); });
      }
    auto change = [this](int tab) {
      if (tab == 11 || tab == 12) {
        v->array_list_->parentWidget()->hide();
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
    });
    connect(w->moose_panel_, &MoosePanel::job_finished, this, [this] {
      if (running.isEmpty())
        return;
      auto name = running;
      running.clear();
      auto r = row("Jobs", name);
      auto p = data(r);
      QString file = QDir(p["workdir"].toString()).filePath("run.log");
      QFile log(file);
      if (r && log.open(QIODevice::WriteOnly)) {
        log.write(w->moose_panel_->log_text().mid(logStart).toUtf8());
        p["log"] = file;
        w->commit_object_edit(r, name, p);
      }
      w->moose_panel_->apply_moose_settings(previousPaths);
      previousPaths.clear();
      if (box && box->windowTitle().contains(name))
        monitor(name);
    });
  }
};
void MainWindow::setup_cae_workspace() { new CaeWorkspace(this); }
} // namespace gmp
#endif
