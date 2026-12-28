#include "AssemblySources.h"
#include "SketchJunctions.h"
#include "SketchAxis.h"
#include "gmp/GmshPanel.h"
#include "gmp/MainWindow.h"
#include "gmp/ModelTreeAdapter.h"
#include "gmp/OccBridge.h"
#include "gmp/PropertyEditor.h"
#include "gmp/VtkViewer.h"
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QJsonArray>
#include <QPushButton>
#include <QToolButton>
#include <QPainter>
#include <QScreen>
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "RevolutionPreview.h"
#endif
#include <QRadioButton>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QShortcut>
#include <QStatusBar>
#include <QStyle>
#include <QTabBar>
#include <QTimer>
#include <QTreeWidget>
#include <QUuid>
#ifdef GMP_ENABLE_GMSH_GUI
#include <gmsh.h>
#include "FeaturePreviewMesh.h"
#endif
#include <cmath>

namespace gmp {
namespace {
using Item = QTreeWidgetItem;

QToolButton *directionButton(QDialog *owner, const QString &name, const QString &label) {
  auto button = new QToolButton(owner);
  button->setObjectName(name);
  button->setAccessibleName(label);
  button->setToolTip(label);
  button->setCheckable(true);
  // A paired arrow remains identifiable at high display scaling.
  QPixmap pixmap(48, 48);
  pixmap.setDevicePixelRatio(2);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(QPen(QColor("#205b99"), 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  for (int i = 0; i < 2; ++i) {
    painter.drawLine(4, 8, 20, 8);
    painter.drawPolyline(QPolygon({{16,4}, {20,8}, {16,12}}));
    painter.translate(24, 24);
    painter.rotate(180);
  }
  painter.end();
  button->setIcon(QIcon(pixmap));
  button->setIconSize(QSize(22,22));
  return button;
}
QString id(Item *item) {
  return item ? item->data(0, PropertyEditor::kObjectIdRole).toString()
              : QString();
}
QVariantMap params(Item *item) {
  return item->data(0, PropertyEditor::kParamsRole).toMap();
}
Item *named(Item *root, QString name) {
  Item *match = nullptr;
  for (int i = 0; root && i < root->childCount(); ++i)
    if (root->child(i)->text(0) == name) {
      if (match)
        return nullptr;
      match = root->child(i);
    }
  return match;
}
void show_row(QTreeWidget *tree, QString key) {
  if (key.isEmpty() || (tree->currentItem() &&
                        tree->currentItem()->data(0, Qt::UserRole) == key))
    return;
  for (QTreeWidgetItemIterator it(tree); *it; ++it) {
    if ((*it)->data(0, Qt::UserRole) == key && !(*it)->isHidden()) {
      if ((*it)->isSelected())
        tree->setCurrentItem(*it, 0, QItemSelectionModel::NoUpdate);
      else
        tree->setCurrentItem(*it);
      tree->scrollToItem(*it);
      return;
    }
  }
}
} // namespace

// Category roots are still consumed by the existing form and project adapters.
// Only stable IDs cross the boundary to the user-visible, grouped navigation.
void MainWindow::setup_part_tree() {
  auto tree = part_tree_;
  tree->setObjectName("partModelTree");
  tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
  tree->setHeaderHidden(true);
  tree->setIndentation(15);
  tree->setUniformRowHeights(true);
  tree->setExpandsOnDoubleClick(false);
  tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
  tree->header()->setStretchLastSection(false);
  auto refresh = new QTimer(tree);
  refresh->setSingleShot(true);
  connect(refresh, &QTimer::timeout, this, &MainWindow::refresh_part_tree);
  auto schedule = [refresh] { refresh->start(0); };
  auto model = model_tree_->model();
  connect(model, &QAbstractItemModel::rowsInserted, tree, schedule);
  connect(model, &QAbstractItemModel::rowsRemoved, tree, schedule);
  connect(model, &QAbstractItemModel::modelReset, tree, schedule);
  connect(model, &QAbstractItemModel::dataChanged, tree, schedule);
  connect(model_tree_filter_, &QLineEdit::textChanged, tree, schedule);
  auto source = [this](Item *row) -> Item * {
    return row ? model_tree_adapter_->item_for_id(
                     core::ObjectId(row->data(0, Qt::UserRole).toString()))
               : nullptr;
  };
  connect(tree, &QTreeWidget::currentItemChanged, this,
          [this, source](Item *row) {
            if (auto *item = source(row))
              model_tree_->setCurrentItem(item);
          });
  connect(model_tree_, &QTreeWidget::currentItemChanged, tree,
          [tree](Item *item) {
            QSignalBlocker block(tree);
            show_row(tree, id(item));
          });
  connect(tree, &QTreeWidget::itemActivated, this, [this, source](Item *row) {
    if (row && row->data(0, Qt::UserRole + 4).isValid() && cae_switch_model_) {
      const auto name = row->data(0, Qt::UserRole + 4).toString();
      if (name != active_model_name_) {
        QTimer::singleShot(0, this, [this, name] { cae_switch_model_(name); });
        return;
      }
    }
    if (auto *item = source(row)) {
      if (item->parent() == find_root_item("Sketches") && feature_action_) {
        auto *feature = source(row->parent());
        if (feature && feature->parent() == find_root_item("Features")) {
          feature_action_(feature,
                          params(feature)["path_sketch"] == item->text(0)
                              ? "path"
                              : "sketch");
          return;
        }
      }
      model_tree_->itemDoubleClicked(item, 0);
    } else if (row)
      row->setExpanded(!row->isExpanded());
  });
  auto rename = new QShortcut(QKeySequence(Qt::Key_F2), tree);
  rename->setContext(Qt::WidgetShortcut);
  connect(rename, &QShortcut::activated, this, [this, source, tree] {
    if (auto *item = source(tree->currentItem()))
      rename_item(item);
  });
  refresh_part_tree();
}

void MainWindow::refresh_part_tree() {
  auto tree = part_tree_;
  QSignalBlocker blocker(tree);
  QSet<QString> expanded;
  const bool initial = tree->topLevelItemCount() == 0;
  for (QTreeWidgetItemIterator it(tree); *it; ++it)
    if ((*it)->isExpanded())
      expanded << (*it)->data(0, Qt::UserRole + 1).toString();
  int scroll = tree->verticalScrollBar()->value();
  tree->clear();
  const auto names = database_models();
  auto models =
      new Item(tree, QStringList{QString("模型 (%1)").arg(names.size())});
  Item *model = nullptr;
  for (const auto &name : names) {
    auto entry = new Item(models, QStringList{name});
    entry->setData(0, Qt::UserRole + 4, name);
    if (name == active_model_name_) {
      model = entry;
      auto font = entry->font(0);
      font.setBold(true);
      entry->setFont(0, font);
    } else {
      entry->setToolTip(0, "双击切换到此模型");
    }
  }
  auto analysis = new Item(tree, QStringList{"分析"});
  auto mirror = [&](Item *parent, Item *src) {
    auto row = new Item(parent, QStringList{src->text(0)});
    row->setData(0, Qt::UserRole, id(src));
    row->setIcon(0, src->icon(0));
    auto status = src->data(0, PropertyEditor::kStatusRole).toString();
    if (status.compare("Stale", Qt::CaseInsensitive) == 0 ||
        status.compare("Invalid", Qt::CaseInsensitive) == 0) {
      row->setText(0, row->text(0) + "  · " + status);
      row->setForeground(0, QColor("#b54b19"));
    }
    row->setToolTip(0, src->text(0) + " " + status);
    return row;
  };
  auto parts = find_root_item("Parts"), sketches = find_root_item("Sketches"),
       features = find_root_item("Features");
  QHash<QString, Item *> owners;
  Item *unassigned = nullptr;
  Item *surfaces = nullptr;
  for (int i = 0; i < model_tree_->topLevelItemCount(); ++i) {
    auto root = model_tree_->topLevelItem(i);
    auto kind = root->data(0, PropertyEditor::kKindRole).toString();
    auto branch =
        mirror((kind == "Jobs" || kind == "Results" || kind == "Input Cases")
                   ? analysis
                   : model,
               root);
    if (root == features) {
      unassigned = branch;
      continue;
    }
    for (int j = 0; j < root->childCount(); ++j) {
      auto child = root->child(j);
      if (kind == "Selections" &&
          params(child).value("type") == "InstanceSurface") {
        if (!surfaces)
          surfaces = new Item(model, QStringList{"表面"});
        auto row = mirror(surfaces, child);
        row->setToolTip(0, surfaceSummary(params(child)) + "\n双击编辑表面");
        continue;
      }
      auto row = mirror(branch, child);
      if (kind == "Assembly" &&
          params(child).value("type") == "ModelInstance" &&
          params(child).value("visible", true).toBool()) {
        QList<InheritedAssemblySet> inherited;
        assemblyComponents(inactive_models_, params(child), {}, &inherited);
        QMap<QString, Item *> folders;
        for (const auto &set : inherited) {
          auto parent = row;
          QString path = id(child);
          bool surface = set.entry.params.value("type") == "InstanceSurface";
          for (const auto &name :
               set.path + QStringList{surface ? "表面" : "集"}) {
            path += "/" + name;
            if (!folders.contains(path)) {
              auto folder = new Item(parent, QStringList{name});
              folder->setData(0, Qt::UserRole + 5, path);
              folders.insert(path, folder);
            }
            parent = folders.value(path);
          }
          auto entry = new Item(parent, QStringList{set.entry.name});
          entry->setData(0, Qt::UserRole + 4, set.model);
          entry->setData(0, Qt::UserRole + 5, path + "/" + set.entry.id);
          entry->setToolTip(0,
                            QString("来自 %1 的只读%2，双击切换到源模型")
                                .arg(set.model, surface ? "表面" : "装配集"));
          auto fields = set.entry.params;
          if (surface)
            entry->setToolTip(0, entry->toolTip(0) + "\n" +
                                     surfaceSummary(fields));
          fields["name"] = set.entry.name;
          for (const auto &group : assemblyGroupSpecs(fields)) {
            auto name = group.toMap().value("name").toString();
            auto labels = set.path;
            labels.prepend(child->text(0));
            labels << name;
            const auto fullName = labels.join('.');
            const int dim = group.toMap().value("group_dim", -1).toInt();
            const auto title =
                QStringList{"顶点", "边", "面", "体"}.value(dim, "区域");
            auto detail = new Item(entry, QStringList{title});
            detail->setData(0, Qt::UserRole + 6, fullName);
            detail->setToolTip(0, fullName);
            detail->setData(0, Qt::AccessibleDescriptionRole, fullName);
          }
        }
      }
      if (kind == "Sections") {
        const auto refs = params(child).value("block").toString().split(
            ' ', Qt::SkipEmptyParts);
        for (const auto &ref : refs) {
          if (ref.startsWith("cell_") && !mesh_snapshot_.has_group(ref, 3)) {
            row->setForeground(0, QColor("#b54b19"));
            row->setText(0, row->text(0) + " · 区域过期");
            row->setToolTip(0,
                            ref + " · 请在截面指派管理器中删除过期指派后重选");
            break;
          }
        }
      }
      if (root != parts)
        continue;
      auto name = child->text(0);
      owners[name] = owners.contains(name) ? nullptr : row;
      auto showRegions = [&](int dim, QString field) {
        auto cells = params(child).value(field).toString().split(
            ' ', Qt::SkipEmptyParts);
        if (!cells.isEmpty()) {
          auto folder = new Item(row, QStringList{QString("%1 (%2)")
                                                      .arg(dim == 3   ? "体域"
                                                           : dim == 2 ? "面域"
                                                                      : "边域")
                                                      .arg(cells.size())});
          for (int k = 0; k < cells.size(); ++k) {
            auto region =
                new Item(folder, QStringList{QString("%1-%2")
                                                 .arg(dim == 3   ? "Cell"
                                                      : dim == 2 ? "Face"
                                                                 : "Edge")
                                                 .arg(k + 1)});
            region->setToolTip(0, cells[k]);
            region->setData(0, Qt::UserRole + 2, cells[k]);
            region->setData(0, Qt::UserRole + 3, id(child));
          }
        }
      };
      const int dim = params(child).value("region_dim", 3).toInt();
      showRegions(dim, dim == 3 ? "cell_groups" : "region_groups");
      if (dim == 3)
        showRegions(2, "shell_groups");
      auto unresolved = params(child).value("unresolved_sketch").toString();
      if (!unresolved.isEmpty())
        new Item(row, QStringList{unresolved + " · 草图重名，待关联"});
      auto ref = params(child).value("sketch").toString();
      bool owned = false;
      for (int j = 0; features && j < features->childCount(); ++j) {
        const auto f = params(features->child(j));
        if (f["part"] == name && f["sketch"] == ref) {
          owned = true;
          break;
        }
      }
      if (auto sketch = named(sketches, ref)) {
        if (!owned)
          mirror(row, sketch);
      } else if (!ref.isEmpty())
        new Item(row, QStringList{ref + " · 草图失效"});
    }
  }
  if (features && unassigned) {
    for (int i = 0; i < features->childCount(); ++i) {
      auto feature = features->child(i);
      auto data = params(feature);
      auto parent = owners.value(data.value("part").toString());
      auto row = mirror(parent ? parent : unassigned, feature);
      if (parent) {
        if (data["suppressed"].toBool()) {
          const bool failed = data["regeneration_failed"].toBool();
          // Keep the status visible even when the name fills a narrow tree.
          row->setIcon(0, tree->style()->standardIcon(
                              failed ? QStyle::SP_MessageBoxWarning : QStyle::SP_MediaPause));
          row->setForeground(0, QColor(failed ? "#a4480d" : "#727272"));
          row->setText(0, row->text(0) +
                              (failed ? "  · 重建失败，已抑制" : "  · 已抑制"));
        } else if (data["pending"].toBool()) {
          row->setText(0, row->text(0) + "  · 待重新生成");
          row->setForeground(0, QColor("#b54b19"));
        }
        for (auto field : {"sketch", "path_sketch"})
          if (auto sketch = named(sketches, data[field].toString()))
            mirror(row, sketch);
      }
      if (data.contains("unresolved_part")) {
        row->setToolTip(0, "部件重名，待关联 · " +
                               data["unresolved_part"].toString());
        row->setForeground(0, QColor("#b54b19"));
      } else if (data.value("type").toString() == "Extrude")
        row->setToolTip(0, QString("拉伸 %1 mm · %2")
                               .arg(data.value("distance").toString(),
                                    data.value("sketch").toString()));
      auto parents = data.value("additional_parents").toStringList();
      if (!data.value("parent_feature").toString().isEmpty())
        parents.prepend(data.value("parent_feature").toString());
      auto dependency = parents.join("、");
      QStringList details;
      if (!row->toolTip(0).isEmpty())
        details << row->toolTip(0);
      if (!dependency.isEmpty())
        details << "父特征 · " + dependency;
      if (data["suppressed"].toBool() && !data["regeneration_failed"].toBool())
        details << "已抑制 · 重新生成时保持抑制，可通过右键菜单恢复";
      if (data["regeneration_failed"].toBool()) {
        if (!data["regeneration_error"].toString().isEmpty())
          details << data["regeneration_error"].toString();
        details << "修正原因后重新生成，将自动尝试恢复此特征";
      }
      if (!details.empty())
        row->setToolTip(0, details.join('\n'));
    }
    unassigned->setText(0, "待关联特征");
    unassigned->setHidden(!unassigned->childCount());
  }
  const QString needle = model_tree_filter_->text().trimmed();
  std::function<bool(Item *)> visit = [&](Item *row) {
    auto key = row->data(0, Qt::UserRole).toString();
    if (key.isEmpty())
      key = row->data(0, Qt::UserRole + 5).toString();
    if (key.isEmpty())
      key = row->text(0);
    row->setData(0, Qt::UserRole + 1, key);
    bool match = row->text(0).contains(needle, Qt::CaseInsensitive) ||
                 row->data(0, Qt::UserRole + 6)
                     .toString()
                     .contains(needle, Qt::CaseInsensitive);
    for (int i = 0; i < row->childCount(); ++i)
      match = visit(row->child(i)) || match;
    if (!needle.isEmpty())
      row->setHidden(!match || (row == unassigned && !row->childCount()));
    row->setExpanded(
        !needle.isEmpty() || expanded.contains(key) ||
        (initial && (row == model || row == models || key == id(parts))));
    return match;
  };
  visit(models);
  visit(analysis);
  if (names.size() > 1 && needle.isEmpty())
    models->setExpanded(true);
  tree->verticalScrollBar()->setValue(scroll);
  show_row(tree, id(model_tree_->currentItem()));
}

void MainWindow::begin_part() { part_definition(nullptr); }

void MainWindow::part_definition(Item *part, const QString &source) {
  auto root = find_root_item("Parts");
  if (active_sketch_doc_ || !root)
    return;
  module_tabs_->setCurrentIndex(1);
  module_work_window_->hide();
  const auto saved = part ? params(part) : QVariantMap{};
  QDialog dialog(this);
  dialog.setWindowTitle(part ? "编辑部件" : "创建部件");
  dialog.setObjectName(part ? "editPartDialog" : "createPartDialog");
  auto layout = new QFormLayout(&dialog);
  auto name = new QLineEdit(
      part ? part->text(0)
           : unique_child_name(root,
                               QString("Part-%1").arg(root->childCount() + 1)),
      &dialog);
  name->setObjectName("partName");
  name->setReadOnly(part);
  name->selectAll();
  layout->addRow("名称", name);
  const auto group = [&](QString title, QString field, QStringList keys,
                         QStringList labels, bool horizontal = false) {
    auto box = new QGroupBox(title);
    auto row = new QBoxLayout(
        horizontal ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom, box);
    row->setSpacing(3);
    for (int i = 0; i < keys.size(); ++i) {
      auto button = new QRadioButton(labels[i], box);
      button->setObjectName("part" + keys[i]);
      button->setProperty("code", keys[i]);
      button->setChecked(saved.value(field, keys.first()).toString() ==
                         keys[i]);
      row->addWidget(button);
    }
    return box;
  };
  auto space = group("模型空间", "modeling_space", {"3D", "2D", "Axisymmetric"},
                     {"三维", "二维平面", "轴对称"}, true);
  layout->addRow(space);
  auto types = new QHBoxLayout;
  auto kind =
      group("类型", "part_type",
            {"Deformable", "DiscreteRigid", "AnalyticalRigid", "Eulerian"},
            {"可变形", "离散刚体", "解析刚体", "欧拉"});
  types->addWidget(kind);
  auto options = new QGroupBox("选项");
  auto extras = new QVBoxLayout(options);
  auto twist = new QCheckBox("包含扭转");
  twist->setObjectName("partTwist");
  twist->setChecked(saved.value("include_twist").toBool());
  auto none = new QLabel("没有可用的项");
  extras->addWidget(twist);
  extras->addWidget(none);
  types->addWidget(options);
  layout->addRow(types);
  auto base = new QGroupBox("基本特征");
  auto row = new QHBoxLayout(base);
  auto shape = group("形状", "base_shape", {"Solid", "Shell", "Wire", "Point"},
                     {"实体", "壳", "线", "点"});
  auto method = group("类型", "base_operation",
                      {"Extrude", "Revolve", "Sweep", "Planar", "Coordinates"},
                      {"拉伸", "旋转", "扫掠", "平面", "坐标"});
  row->addWidget(shape);
  row->addWidget(method);
  layout->addRow(base);
  auto size = new QDoubleSpinBox;
  size->setObjectName("partApproximateSize");
  size->setDecimals(3);
  size->setRange(.001, 10000);
  size->setValue(saved.value("approximate_size", 200.).toDouble());
  layout->addRow("近似尺寸", size);
  auto info = new QLabel;
  info->setWordWrap(true);
  info->setMinimumWidth(320);
  layout->addRow(info);
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  auto ok = buttons->button(QDialogButtonBox::Ok);
  ok->setText(part ? "确定" : "继续…");
  buttons->button(QDialogButtonBox::Cancel)->setText("取消");
  layout->addRow(buttons);
  auto selected = [](QGroupBox *box) {
    for (auto b : box->findChildren<QRadioButton *>())
      if (b->isChecked())
        return b->property("code").toString();
    return QString();
  };
  auto enable = [&](QGroupBox *box, QStringList allowed) {
    QRadioButton *first = nullptr;
    for (auto b : box->findChildren<QRadioButton *>()) {
      const bool valid = allowed.contains(b->property("code").toString());
      b->setEnabled(valid);
      if (valid && !first)
        first = b;
    }
    if (first && !allowed.contains(selected(box)))
      first->setChecked(true);
  };
  auto update = [&] {
    const auto dimension = selected(space);
    const bool three = dimension == "3D";
    QStringList kinds{"Deformable", "DiscreteRigid", "AnalyticalRigid"};
    if (three)
      kinds << "Eulerian";
    if (part &&
        (selected(kind) == "Eulerian" || selected(kind) == "AnalyticalRigid"))
      kinds = {selected(kind)};
    else if (part && !three && selected(shape) == "Shell")
      kinds = {"Deformable"};
    else if (part)
      kinds = {"Deformable", "DiscreteRigid"};
    enable(kind, kinds);
    const auto type = selected(kind);
    auto analytical = type == "AnalyticalRigid";
    auto euler = type == "Eulerian";
    auto axis = dimension == "Axisymmetric" && type == "Deformable";
    twist->setVisible(axis);
    none->setVisible(!axis);
    QStringList shapes;
    if (three && !analytical)
      shapes << "Solid";
    if (!euler && (three || type == "Deformable"))
      shapes << "Shell";
    if (!euler && (!analytical || !three))
      shapes << "Wire";
    if (!euler && !analytical)
      shapes << "Point";
    enable(shape, shapes);
    QStringList modes;
    if (selected(shape) == "Point")
      modes << "Coordinates";
    else if (three && selected(shape) != "Wire") {
      modes << "Extrude" << "Revolve";
      if (!analytical)
        modes << "Sweep";
    }
    if (selected(shape) != "Point" &&
        ((!analytical && selected(shape) != "Solid") || !three))
      modes << "Planar";
    enable(method, modes);
    base->setEnabled(!part);
    space->setEnabled(!part);
    bool valid = !name->text().trimmed().isEmpty() &&
                 (part || !child_name_exists(root, name->text().trimmed()));
    ok->setEnabled(valid);
    info->setText(
        !valid ? "请输入未使用的部件名称"
        : type == "DiscreteRigid" && selected(shape) == "Solid"
            ? "创建实例前，请将离散刚体实体的面转换为壳。"
        : type != "Deformable" || !three || selected(shape) != "Solid"
            ? "支持几何建模与预览。此类型的专用求解定义尚未接入。"
        : selected(method) == "Sweep"   ? "先绘制开放路径，再绘制闭合截面。"
        : selected(method) == "Revolve" ? "默认竖直构造线经过原点。可重绘或添加构造线，轮廓不可跨轴。"
                                        : "近似尺寸控制草图范围与网格间距。");
  };
  for (auto b : dialog.findChildren<QRadioButton *>())
    connect(b, &QRadioButton::clicked, &dialog, update);
  connect(name, &QLineEdit::textChanged, &dialog, update);
  connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  update();
  name->setFocus();
  if (!dialog.exec())
    return;
  QVariantMap settings{{"modeling_space", selected(space)},
                       {"part_type", selected(kind)},
                       {"base_shape", selected(shape)},
                       {"base_operation", selected(method)},
                       {"include_twist", selected(space) == "Axisymmetric" &&
                                             selected(kind) == "Deformable" &&
                                             twist->isChecked()},
                       {"approximate_size", size->value()}};
  if (part) {
    auto data = saved;
    data.insert(settings);
    if (data != saved)
      commit_object_edit(part, part->text(0), data, ModelSession::Confirm);
    return;
  }
  if (selected(shape) == "Point") {
    QScopedValueRollback<QString> draft(draft_part_name_,
                                        name->text().trimmed());
    QScopedValueRollback<QVariantMap> definition(draft_definition_, settings);
    edit_extrusion(nullptr);
    return;
  }
  auto sketch = named(find_root_item("Sketches"), source);
  start_part_sketch(name->text().trimmed(), settings,
                    sketch ? params(sketch)["data"].toString() : QString());
}

void MainWindow::save_standalone_sketch(const QString &name) {
  auto root = find_root_item("Sketches");
  if (!active_sketch_doc_ || !root)
    return;
  if (!active_sketch_doc_->entity_count() || name.isEmpty() ||
      child_name_exists(root, name)) {
    emit viewer_->sketch_prompt("请绘制二维轮廓并使用未占用的草图名称");
    return;
  }
  // Reacquire tree items after the structural edit.
  const auto active = id(active_sketch_item_);
  const auto selected = id(model_tree_->currentItem());
  auto item = add_child_item(root, name, "Sketches",
                             {{"type", "Sketch2D"},
                              {"plane", "XY"},
                              {"data", active_sketch_doc_->to_yaml_string()}});
  if (!active.isEmpty())
    active_sketch_item_ =
        model_tree_adapter_->item_for_id(core::ObjectId(active));
  if (auto original =
          model_tree_adapter_->item_for_id(core::ObjectId(selected)))
    model_tree_->setCurrentItem(original);
  emit viewer_->sketch_prompt(item ? "已另存独立草图 · " + name
                                   : "草图另存失败");
}

void MainWindow::retrieve_sketch() {
  auto root = find_root_item("Sketches");
  if (!active_sketch_doc_ || !root)
    return;
  QDialog dialog(this);
  dialog.setWindowTitle("添加草图");
  dialog.setObjectName("retrieveSketchDialog");
  QFormLayout layout(&dialog);
  auto list = new QComboBox;
  list->setObjectName("sourceSketch");
  layout.addRow("草图", list);
  for (int i = 0; i < root->childCount(); ++i) {
    auto child = root->child(i);
    if (child != active_sketch_item_ &&
        !params(child)["data"].toString().isEmpty() &&
        params(child).value("plane", "XY") == "XY")
      list->addItem(child->text(0), id(child));
  }
  if (!list->count()) {
    emit viewer_->sketch_prompt(
        "没有可添加的二维草图。三维实体不能直接作为草图。");
    return;
  }
  auto shared = new QCheckBox("关联原草图（共享修改）");
  shared->setObjectName("linkSketch");
  const bool canLink = active_sketch_doc_->empty() &&
                       editing_feature_id_.isEmpty() &&
                       !draft_part_name_.isEmpty() &&
                       draft_definition_.value("base_operation") == "Extrude" &&
                       draft_definition_.value("base_shape") == "Solid";
  shared->setEnabled(canLink);
  layout.addRow(shared);
  layout.addRow(
      new QLabel(canLink ? "默认叠加独立副本。关联时与原草图共用轮廓。"
                         : "将副本叠加到当前草图。仅空白实体拉伸可建立关联。"));
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Ok)->setText("确定");
  buttons->button(QDialogButtonBox::Cancel)->setText("取消");
  layout.addRow(buttons);
  connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  if (!dialog.exec())
    return;
  auto source = model_tree_adapter_->item_for_id(
      core::ObjectId(list->currentData().toString()));
  SketchDocument doc;
  if (!source || !doc.from_yaml_string(params(source)["data"].toString()) ||
      doc.empty()) {
    emit viewer_->sketch_prompt("草图为空或引用已失效");
    return;
  }
  if (shared->isChecked()) {
    *active_sketch_doc_ = doc;
    draft_definition_["linked_profile"] = id(source);
  } else {
    QHash<int, int> ids, shapes;
    auto draft = *active_sketch_doc_;
    if (doc.revolution_axis() && draft.revolution_axis()) {
      emit viewer_->sketch_prompt("草图已有旋转轴，请先删除原轴");
      return;
    }
    for (auto edge : doc.entities()) {
      if (!shapes.contains(edge.shape_id))
        shapes[edge.shape_id] = draft.create_shape_id();
      edge.shape_id = shapes[edge.shape_id];
      ids[edge.id] = draft.add_entity(edge);
    }
    for (auto c : doc.constraints()) {
      if (!ids.contains(c.entity1) ||
          (c.entity2 >= 0 && !ids.contains(c.entity2))) {
        emit viewer_->sketch_prompt("源草图的约束引用无效");
        return;
      }
      c.entity1 = ids[c.entity1];
      if (c.entity2 >= 0)
        c.entity2 = ids[c.entity2];
      draft.add_constraint(c);
    }
    draft_definition_.remove("linked_profile");
    *active_sketch_doc_ = std::move(draft);
  }
  viewer_->restore_sketch_step();
  emit viewer_->sketch_modified();
  emit viewer_->sketch_prompt((shared->isChecked()
                                   ? "已关联，完成后从特征编辑共享草图 · "
                                   : "已叠加独立副本 · ") +
                              source->text(0));
}

void MainWindow::start_part_sketch(const QString &name, QVariantMap settings,
                                   const QString &yaml,
                                   const QString &editing) {
  auto doc = std::make_unique<SketchDocument>();
  if (!yaml.isEmpty() && !doc->from_yaml_string(yaml)) {
    statusBar()->showMessage("无法读取特征草图", 5000);
    return;
  }
  module_tabs_->setCurrentIndex(0);
  module_work_window_->hide();
  if (editing.isEmpty() && yaml.isEmpty() && settings["base_operation"] == "Revolve")
    doc->add_entity(construction_line({}, 90., settings.value("approximate_size", 200).toDouble()));
  draft_part_name_ = name;
  draft_definition_ = settings;
  editing_feature_id_ = editing;
  active_sketch_doc_ = doc.release();
  active_sketch_item_ = nullptr;
  active_sketch_yaml_ = active_sketch_doc_->to_yaml_string();
  sketch_undo_stack_.clear();
  sketch_redo_stack_.clear();
#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
  if (settings["base_operation"] == "Revolve" && viewer_->renderer_) {
    auto camera = viewer_->renderer_->GetActiveCamera();
    camera->GetDirectionOfProjection(part_view_direction_);
    camera->GetViewUp(part_view_up_);
  }
#endif
  viewer_->set_sketch_document(active_sketch_doc_);
  viewer_->set_sketch_size(settings.value("approximate_size", 200).toDouble());
  sync_active_ui_context();
  update_command_availability();
  auto operation = settings.value("base_operation").toString();
  emit viewer_->sketch_prompt(name + (operation == "Sweep" && editing.isEmpty()
                                          ? " · 绘制开放路径后点击完成"
                                      : operation == "Revolve"
                                          ? " · 绘制单侧截面，多条构造线时完成后选轴"
                                          : " · 绘制轮廓后点击完成"));
}

bool MainWindow::edit_extrusion(Item *feature, NativeExtrusion *request) {
#ifdef GMP_ENABLE_GMSH_GUI
  auto parts = find_root_item("Parts"), features = find_root_item("Features"),
       sketches = find_root_item("Sketches");
  if (!parts || !features || !sketches)
    return false;
  if (request && feature)
    return false;
  auto warn = [&](const QString &title, const QString &message) {
    if (request)
      request->error = message;
    else
      QMessageBox::warning(this, title, message);
  };
  auto fp = feature ? params(feature) : QVariantMap{};
  QString partName = feature ? fp.value("part").toString() : draft_part_name_;
  auto part = feature ? named(parts, partName) : nullptr;
  auto settings = part ? params(part) : draft_definition_;
  if (request) {
    partName = request->name;
    settings = {{"modeling_space", "3D"},
                {"part_type", "Deformable"},
                {"base_shape", request->shape},
                {"base_operation", request->operation},
                {"include_twist", false},
                {"approximate_size", 200.},
                {"linked_profile", request->sketchId}};
  }
  const auto shape = settings.value("base_shape", "Solid").toString();
  const auto operation = settings.value("base_operation", "Extrude").toString();
  const bool revolving = operation == "Revolve";
  const bool sweep = operation == "Sweep";
  const bool planar = operation == "Planar";
  const bool point = operation == "Coordinates";
  const bool sketchEdit = feature && id(feature) == editing_feature_id_;
  const bool pathEdit =
      sketchEdit && draft_definition_.value("editing_path").toBool();
  const bool cutEdit = sketchEdit && fp["type"] == "CutExtrude";
  bool replay = feature && part &&
                (params(part).value("feature") != feature->text(0) ||
                 fp.value("pending").toBool());
  // A failed child can be suppressed while the base is the last active
  // operation. Editing the base must still retry that child.
  for (int i = 0; feature && part && !replay && i < features->childCount();
       ++i) {
    auto child = params(features->child(i));
    replay = child["part"] == partName && child["regeneration_failed"].toBool();
  }
  // Reuse the history transaction to keep shell surface groups and the
  // preview mesh consistent on both desktop and MCP edits.
  if (feature && part && revolving && shape == "Shell")
    replay = true;
  if (feature && (!part || (replay && !regenerate_part_))) {
    QMessageBox::information(
        this, "编辑特征", "该特征未关联到部件或已有后续特征，不能独立重建。");
    return false;
  }
  QString sketchName = feature
                           ? params(part).value("sketch").toString()
                           : unique_child_name(sketches, partName + "-Sketch");
  SketchDocument saved;
  auto doc = active_sketch_doc_;
  if (request) {
    auto source =
        model_tree_adapter_->item_for_id(core::ObjectId(request->sketchId));
    if (!source || source->parent() != sketches ||
        !saved.from_yaml_string(params(source)["data"].toString())) {
      request->error = "无法读取指定草图";
      return false;
    }
    doc = &saved;
  }
  QVariantList position;
  if (point) {
    sketchName.clear();
    doc = &saved;
    auto xyz = fp["coordinates"].toList();
    const int dims = settings["modeling_space"] == "3D" ? 3 : 2;
    QDialog prompt(this, Qt::Dialog | Qt::FramelessWindowHint);
    prompt.setObjectName("pointPrompt");
    auto row = new QHBoxLayout(&prompt);
    row->addWidget(new QLabel(dims == 3 ? "输入点的坐标 (X, Y, Z)"
                                        : "输入点的坐标 (X, Y)"));
    auto input = new QLineEdit;
    input->setObjectName("pointCoordinates");
    QStringList values;
    for (int i = 0; i < dims; ++i)
      values << QString::number(xyz.value(i).toDouble(), 'g', 15);
    input->setText(values.join(", "));
    input->selectAll();
    row->addWidget(input);
    auto done = new QPushButton("完成");
    done->setDefault(true);
    auto cancel = new QPushButton("取消");
    row->addWidget(done);
    row->addWidget(cancel);
    connect(cancel, &QPushButton::clicked, &prompt, &QDialog::reject);
    connect(done, &QPushButton::clicked, &prompt, [&] {
      auto fields = input->text().trimmed().split(
          QRegularExpression("[,，\\s]+"), Qt::SkipEmptyParts);
      position.clear();
      for (auto field : fields) {
        bool ok = false;
        double v = field.toDouble(&ok);
        if (!ok || !std::isfinite(v)) {
          position.clear();
          break;
        }
        position << v;
      }
      if (position.size() != dims ||
          (settings["modeling_space"] == "Axisymmetric" &&
           position[0].toDouble() < 0)) {
        input->setStyleSheet("border:1px solid #c33");
        input->selectAll();
        return;
      }
      if (dims == 2)
        position << 0.;
      prompt.accept();
    });
    prompt.move(viewer_->mapToGlobal(QPoint(8, viewer_->height() - 65)));
    if (!prompt.exec())
      return false;
  }
  if (feature && (!sketchEdit || pathEdit) && !point) {
    auto sketch = named(sketches, sketchName);
    if (!sketch ||
        !saved.from_yaml_string(params(sketch).value("data").toString())) {
      QMessageBox::warning(this, "编辑特征", "无法读取草图 " + sketchName);
      return false;
    }
    doc = &saved;
  }
  if (!doc)
    return false;
  if (sweep && !feature && !request && !draft_definition_.contains("path_yaml")) {
    if (!doc->profile_count() || !doc->closed_loops().empty()) {
      emit viewer_->sketch_prompt("请绘制一条连续的开放扫掠路径");
      return false;
    }
    draft_definition_["path_yaml"] = doc->to_yaml_string();
    doc->clear();
    active_sketch_yaml_ = doc->to_yaml_string();
    sketch_undo_stack_.clear();
    sketch_redo_stack_.clear();
    viewer_->set_sketch_document(doc);
    emit viewer_->sketch_prompt("绘制垂直于路径起点的闭合截面");
    return false;
  }
  if (!point && settings.value("modeling_space") == "Axisymmetric") {
    for (const auto &e : doc->profile_entities()) {
      if (e.type == SketchEntityType::Line
              ? std::min(e.p1.x, e.p2.x) < 0
              : e.type == SketchEntityType::Circle && e.center.x < e.radius) {
        emit viewer_->sketch_prompt("轴对称截面必须在 Y 轴右侧");
        return false;
      }
    }
  }
  const bool needsClosed = shape == "Solid" || (shape == "Shell" && planar);
  QSet<int> closed;
  for (auto &loop : doc->closed_loops())
    for (int id : loop)
      closed.insert(id);
  const auto junctions =
      needsClosed ? sketch_junctions(*doc) : QList<SketchJunction>{};
  if (!point && (!junctions.empty() || !doc->profile_count() ||
                 (needsClosed && (closed.isEmpty() ||
                                  closed.size() != doc->profile_count())))) {
    if (request) {
      request->error = "轮廓未闭合或含分支，请检查端点";
      return false;
    }
    if (!feature || sketchEdit) {
      QList<int> open;
      for (const auto &e : doc->entities())
        if (!e.is_construction() && !closed.contains(e.id))
          open << e.id;
      int branches = 0;
      for (auto &j : junctions) {
        if (j.degree > 2)
          ++branches;
        for (int id : j.edges)
          if (!open.contains(id))
            open << id;
      }
      emit viewer_->sketch_open_edges(open);
      emit viewer_->sketch_prompt(
          open.isEmpty()
              ? "请先绘制闭合轮廓"
              : QString("轮廓未闭合 · 开口 %1 · 分支 %2 · 检查标记点")
                    .arg(junctions.size() - branches)
                    .arg(branches));
    }
    if (feature && !sketchEdit)
      QMessageBox::warning(this, "编辑特征", "请先修复开放轮廓 " + sketchName);
    return false;
  }
  int axisId = 0;
  if (revolving && !cutEdit) {
    const int requested = request ? request->axisId : feature
        ? fp["axis_entity_id"].toInt() : settings["picked_axis"].toInt();
    axisId = doc->resolve_axis(requested);
    if (request) request->axisId = axisId;
    if (axisId < 0) {
      if (!requested && !feature && !request) {
        viewer_->set_sketch_tool(SketchToolPickAxis);
        emit viewer_->sketch_prompt("请选择一条构造线作为旋转轴");
      } else {
        warn("旋转轴", requested ? "旋转轴已失效，请检查草图构造线编号" :
                                   "有多条构造线，请用 axis_entity_id 选择旋转轴");
      }
      return false;
    }
    if (!axisId && !feature && !request) {
      emit viewer_->sketch_prompt("请先绘制旋转轴构造线");
      return false;
    }
  }
  // A feature sketch opened from the tree is a draft. In particular a
  // profile used by both a sweep and a revolution cannot be published by
  // updating just the part whose tree node was double-clicked.
  if (sketchEdit && !cutEdit && shape == "Solid" && regenerate_sketch_ &&
      QStringList{"Extrude", "Revolve", "Sweep"}.contains(fp["type"].toString())) {
    const auto ref = fp[pathEdit ? "path_sketch" : "sketch"].toString();
    QStringList direct;
    bool compound = false;
    for (int i = 0; i < features->childCount(); ++i) {
      auto row = features->child(i);
      const auto data = params(row);
      if (data["sketch"] != ref && data["path_sketch"] != ref)
        continue;
      const auto owner = data["part"].toString();
      auto parent = named(parts, owner);
      direct << owner + " / " + row->text(0);
      compound |= data["type"] != "Extrude" || !parent ||
                  params(parent)["feature"] != row->text(0) ||
                  data["cell_groups"].toString().simplified().contains(' ');
    }
    // Preserve the ordinary single-feature parameter dialog and the
    // existing depth confirmation for simple shared extrusions.
    if (compound && (direct.size() > 1 ||
                     fp["cell_groups"].toString().simplified().contains(' '))) {
      auto sketch = named(sketches, ref);
      if (!sketch || !active_sketch_doc_) {
        emit viewer_->sketch_prompt("找不到原草图，请取消并重新选择");
        return false;
      }
      const auto session = model_session_.session_id();
      const auto revision = model_session_.revision();
      const auto key = id(sketch);
      if (direct.size() > 1) {
        QMessageBox confirm(QMessageBox::Question, "编辑共享草图",
                            QString("修改“%1”将重新生成以下部件及其后续特征。\n\n%2")
                                .arg(ref, direct.join("\n")),
                            QMessageBox::Ok | QMessageBox::Cancel, this);
        confirm.setTextFormat(Qt::PlainText);
        confirm.setObjectName("sharedSketchImpact");
        confirm.button(QMessageBox::Ok)->setText("重新生成");
        confirm.button(QMessageBox::Cancel)->setText("取消");
        confirm.setDefaultButton(QMessageBox::Cancel);
        if (confirm.exec() != QMessageBox::Ok) {
          emit viewer_->sketch_prompt("已取消重新生成，草图更改尚未提交");
          return false;
        }
      }
      QStringList keep;
      for (;;) {
        if (!active_sketch_doc_ || model_session_.session_id() != session ||
            model_session_.revision() != revision) {
          emit viewer_->sketch_prompt("模型已改变，请取消并重新打开草图");
          return false;
        }
        auto current = model_tree_adapter_->item_for_id(core::ObjectId(key));
        if (!current || current->parent() != find_root_item("Sketches"))
          return false;
        const auto result = regenerate_sketch_(current, *active_sketch_doc_, false, keep);
        if (result["ok"].toBool())
          return true;
        if (result["code"] == "REGENERATION_CANCELLED") {
          emit viewer_->sketch_prompt("已取消重新生成，草图更改尚未提交");
          return false;
        }
        QStringList ids, failures;
        if (keep.isEmpty()) {
          for (const auto &entry : result["required_suppression_ids"].toArray()) {
            auto row = model_tree_adapter_->item_for_id(core::ObjectId(entry.toString()));
            if (!row || row->parent() != find_root_item("Features")) {
              ids.clear();
              failures.clear();
              break;
            }
            ids << entry.toString();
            QString line = params(row)["part"].toString() + " / " + row->text(0);
            for (const auto &cause : result["failures"].toArray()) {
              const auto failure = cause.toObject();
              if (failure["feature_id"] == entry) {
                line += "\n    " + failure["error"].toString();
                break;
              }
            }
            failures << line;
          }
        }
        QString message = result["failed_feature"].toString();
        if (!message.isEmpty())
          message += "\n";
        message += result["error"].toString();
        QMessageBox issue(QMessageBox::Warning, "重新生成失败", message,
                          QMessageBox::Cancel, this);
        issue.setTextFormat(Qt::PlainText);
        issue.setObjectName("sharedSketchFailure");
        issue.button(QMessageBox::Cancel)->setText("返回草图");
        issue.setDefaultButton(QMessageBox::Cancel);
        if (!ids.isEmpty()) {
          issue.setText(QString("重新生成失败。保留更改将抑制以下 %1 项特征。").arg(ids.size()));
          issue.setInformativeText(failures.join("\n") +
                                   "\n修正原因后会自动恢复。撤销更改将放弃本次草图编辑。");
          issue.addButton(QMessageBox::Discard)->setText("撤销更改");
          issue.addButton(QMessageBox::Ok)->setText("保留更改");
        } else
          issue.setInformativeText("原部件保持不变。请返回草图修正，或取消草图编辑。");
        const auto answer = issue.exec();
        if (answer == QMessageBox::Discard && !ids.isEmpty() &&
            active_sketch_doc_ && model_session_.session_id() == session &&
            model_session_.revision() == revision) {
          // No model edits have been published. Close using the original
          // profile rather than leaving the discarded draft in the viewport.
          auto original = model_tree_adapter_->item_for_id(core::ObjectId(key));
          auto owner = named(find_root_item("Parts"), partName);
          if (!original || !owner ||
              !active_sketch_doc_->from_yaml_string(params(original)["data"].toString()))
            return false;
          model_tree_->setCurrentItem(owner);
          return true;
        }
        if (answer != QMessageBox::Ok || ids.isEmpty()) {
          viewer_->restore_sketch_step();
          emit viewer_->sketch_prompt("未提交更改 · " + message.simplified());
          return false;
        }
        keep = ids;
      }
    }
  }
  const auto linked = settings.value("linked_profile").toString();
  if (!linked.isEmpty() && !feature) {
    auto source = model_tree_adapter_->item_for_id(core::ObjectId(linked));
    SketchDocument original;
    if (!source ||
        !original.from_yaml_string(params(source)["data"].toString()) ||
        original.to_yaml_string() != doc->to_yaml_string()) {
      if (request) {
        request->error = "关联草图已改变";
        return false;
      }
      emit viewer_->sketch_prompt(
          "关联轮廓与源草图不同，请撤销修改或重新添加独立副本");
      return false;
    }
    sketchName = source->text(0);
  }
  // This direct desktop edit only handles simple linked extrusions.
  // Reject a partial update if a dependent requires a history replay.
  QList<Item *> siblings;
  QStringList affected;
  if ((sketchEdit && !pathEdit && !cutEdit) || !linked.isEmpty()) {
    for (int i = 0; i < features->childCount(); ++i) {
      auto f = features->child(i);
      auto d = params(f);
      if (f == feature || (d.value("sketch") != sketchName &&
                           d.value("path_sketch") != sketchName))
        continue;
      auto owner = named(parts, d["part"].toString());
      // Linking a new base never edits the existing geometry. Subsequent
      // linked edits use the transaction that replays all dependent parts.
      if (request && shape == "Solid" && owner && !d["pending"].toBool() && !d["suppressed"].toBool() &&
          d["path_sketch"] != sketchName && params(owner)["feature"] == f->text(0) &&
          params(owner).value("base_shape", "Solid") == "Solid" &&
          QStringList{"Extrude", "Revolve", "Sweep"}.contains(d["type"].toString()))
        continue;
      if (!owner || d["type"] != "Extrude" ||
          params(owner).value("base_shape", "Solid") != "Solid" ||
          params(owner)["feature"] != f->text(0) || d["pending"].toBool() ||
          d["suppressed"].toBool() || d["path_sketch"] == sketchName ||
          operation != "Extrude" || shape != "Solid" || replay) {
        if (request) {
          request->error = "关联草图涉及复杂历史，请先另存独立草图";
          return false;
        }
        emit viewer_->sketch_prompt(
            "关联草图涉及复杂历史，请先另存独立草图再使用");
        return false;
      }
      siblings << f;
      affected << owner->text(0) + " / " + f->text(0);
    }
  }
  if (sketchEdit && !siblings.empty()) {
    affected.prepend(partName + " / " + feature->text(0));
    QMessageBox confirm(QMessageBox::Question, "编辑共享草图",
                        "将同时重新生成以下特征：\n" + affected.join("\n"),
                        QMessageBox::Ok | QMessageBox::Cancel, this);
    confirm.setObjectName("sharedSketchImpact");
    confirm.button(QMessageBox::Ok)->setText("重新生成");
    confirm.button(QMessageBox::Cancel)->setText("取消");
    confirm.setDefaultButton(QMessageBox::Cancel);
    if (confirm.exec() != QMessageBox::Ok)
      return false;
  }
  if (cutEdit)
    return regenerate_part_ &&
           regenerate_part_(feature, *doc, {});
  double distance = request ? request->depth : 0.;
  const bool pitchAllowed = revolving && (shape == "Solid" || shape == "Shell");
  QVariantMap rev = request ? request->revolution : QVariantMap{};
  if (!request) {
    QDialog dialog(this);
    dialog.setWindowTitle(feature     ? "编辑特征"
                          : revolving ? "编辑基本旋转"
                                      : "编辑基本拉伸");
    dialog.setObjectName("extrudeDialog");
    auto layout = new QFormLayout(&dialog);
    layout->addRow(new QLabel(dialog.windowTitle(), &dialog));
    layout->addRow("部件", new QLabel(partName, &dialog));
    layout->addRow("草图", new QLabel(sketchName, &dialog));
    layout->addRow("草图平面", new QLabel("XY"));
    layout->addRow("运算", new QLabel(revolving ? (axisId ? QString("旋转 · 构造线 %1").arg(axisId) : "旋转 · Y 轴")
                                      : planar  ? "平面"
                                      : sweep   ? "扫掠"
                                                : "拉伸 · 指定深度"));
    auto depth = new QDoubleSpinBox(&dialog);
    depth->setObjectName("extrudeDepth");
    depth->setDecimals(6);
    depth->setRange(1e-6, pitchAllowed ? 36000. : revolving ? 360. : 1e9);
    double old =
        fp.value(fp.value("pending").toBool() ? "pending_distance" : "distance",
                 revolving ? 360. : 10.)
            .toDouble();
    depth->setValue(std::abs(old));
    depth->setSuffix(revolving ? " °" : " mm");
    depth->selectAll();
    layout->addRow(revolving ? "角度" : "深度", depth);
    QAbstractButton *flip = nullptr;
    if (revolving) {
      flip = directionButton(&dialog, "featureFlip", "反转旋转方向");
      layout->addRow("旋转方向", flip);
    } else {
      flip = new QCheckBox("反向", &dialog);
      flip->setObjectName("featureFlip");
      layout->addRow(flip);
    }
    flip->setChecked(old < 0);
    QCheckBox *translate = nullptr, *normal = nullptr;
    QToolButton *reverse = nullptr;
    QDoubleSpinBox *pitch = nullptr;
    if (pitchAllowed) {
      auto values = fp;
      if (fp.value("pending").toBool()) values.insert(fp.value("pending_values").toMap());
      translate = new QCheckBox("包含平移", &dialog);
      translate->setObjectName("includeTranslation");
      translate->setChecked(values.value("pitch").toDouble() > 0.);
      pitch = new QDoubleSpinBox(&dialog);
      pitch->setObjectName("revolvePitch");
      pitch->setDecimals(6);
      pitch->setRange(1.e-6, 1.e9);
      pitch->setSuffix(" mm");
      pitch->setValue(translate->isChecked() ? values["pitch"].toDouble() : 10.);
      reverse = directionButton(&dialog, "flipPitch", "反转平移方向");
      reverse->setChecked(values.value("flip_pitch").toBool());
      normal = new QCheckBox(feature ? "将草图调整至路径法向" : "沿路径法向扫掠草图", &dialog);
      normal->setObjectName("normalToPath");
      normal->setChecked(values.value("normal_to_path").toBool());
      layout->addRow(translate);
      layout->addRow("螺距（每转）", pitch);
      layout->addRow("螺距方向", reverse);
      layout->addRow(normal);
    }
    QCheckBox *regenerate = nullptr;
    if (feature && ((operation == "Extrude" && shape == "Solid") || pitchAllowed) &&
        !sketchEdit) {
      regenerate = new QCheckBox("确定时重新生成", &dialog);
      regenerate->setObjectName("featureRegenerate");
      regenerate->setChecked(true);
      layout->addRow(regenerate);
    }
    if (planar || sweep) {
      layout->setRowVisible(depth, false);
      flip->hide();
    }
    auto buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText("确定");
    buttons->button(QDialogButtonBox::Cancel)->setText("取消");
    layout->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (pitchAllowed) {
      auto travel = new QLabel(&dialog);
      travel->setObjectName("axialTravel");
      layout->insertRow(layout->rowCount() - 1, travel);
      auto update = [=] {
        const bool on = translate->isChecked();
        pitch->setEnabled(on);
        reverse->setEnabled(on);
        normal->setEnabled(on);
        const bool valid = on || depth->value() <= 360.;
        buttons->button(QDialogButtonBox::Ok)->setEnabled(valid);
        const double delta = pitch->value() * depth->value() / 360.;
        travel->setText(!valid ? "转角超过 360° 时请启用平移" :
                        on ? QString("轴向总平移 %1 mm").arg(reverse->isChecked() ? -delta : delta)
                           : QString());
        travel->setVisible(on || !valid);
      };
      connect(translate, &QCheckBox::toggled, &dialog, update);
      connect(reverse, &QToolButton::toggled, &dialog, update);
      connect(depth, &QDoubleSpinBox::valueChanged, &dialog, update);
      connect(pitch, &QDoubleSpinBox::valueChanged, &dialog, update);
      update();
    }
    {
#ifdef GMP_ENABLE_VTK_VIEWER
      QScopedValueRollback<bool> localPreview(revolution_preview_active_, revolving);
      std::unique_ptr<RevolutionPreview> preview;
      if (revolving && viewer_->renderer_ && viewer_->render_window_) {
        auto camera = viewer_->renderer_->GetActiveCamera();
        const bool fromSketch = doc == active_sketch_doc_;
        preview = std::make_unique<RevolutionPreview>(
            viewer_->renderer_, viewer_->render_window_, viewer_->findChild<QWidget *>("sketchOverlay"),
            *doc, axisId, fromSketch ? part_view_direction_ : camera->GetDirectionOfProjection(),
            fromSketch ? part_view_up_ : camera->GetViewUp(), shape == "Shell");
        auto redraw = [=, current = preview.get()] {
          current->show(flip->isChecked(), translate && translate->isChecked(),
                        reverse && reverse->isChecked(),
                        normal && normal->isChecked() ? pitch->value() : 0.);
        };
        for (auto button : {flip, static_cast<QAbstractButton *>(translate),
                            static_cast<QAbstractButton *>(reverse),
                            static_cast<QAbstractButton *>(normal)})
          if (button) connect(button, &QAbstractButton::toggled, preview.get(), redraw);
        if (pitch) connect(pitch, &QDoubleSpinBox::valueChanged, preview.get(), redraw);
        redraw();
        // Anchor beside the whole viewport desktop. Centering on one tile
        // can cover both its profile and the comparison model next door.
        dialog.adjustSize();
        const auto screen = viewer_->screen()->availableGeometry();
        auto desktop = findChild<QWidget *>("viewportDesktop");
        const auto canvas = desktop ? desktop : viewer_;
        const auto left = canvas->mapToGlobal(QPoint(0,0)).x();
        const auto at = viewer_->mapToGlobal(viewer_->rect().center());
        const auto size = dialog.size();
        const auto x = qMax(mapToGlobal(QPoint(0,0)).x() + 6, left - size.width() - 10);
        dialog.move(qBound(screen.left(), x, qMax(screen.left(), screen.right() - size.width())),
                    qBound(screen.top(), at.y() - size.height()/2,
                           qMax(screen.top(), screen.bottom() - size.height())));
      }
#endif
      if (!(point || planar || sweep) && !dialog.exec())
        return false;
    }
    distance = depth->value() * (flip->isChecked() ? -1 : 1);
    if (pitchAllowed && (translate->isChecked() || fp.contains("pitch"))) {
      const bool on = translate->isChecked();
      rev = {{"pitch", on ? pitch->value() : 0.}, {"flip_pitch", on && reverse->isChecked()},
             {"normal_to_path", on && normal->isChecked()}};
    }
    if (regenerate && !regenerate->isChecked()) {
      if (pitchAllowed) fp["pending_values"] = rev;
      fp["pending"] = true;
      fp["pending_distance"] = distance;
      return commit_object_edit(feature, feature->text(0), fp,
                                ModelSession::Confirm);
    }
  }
  if (replay) {
    rev.insert("distance", distance);
    return regenerate_part_(feature, *doc, rev);
  }
  QDir folder(project_path_.isEmpty()
                  ? QDir::tempPath() + "/gmp_features"
                  : QFileInfo(project_path_).absolutePath() + "/features");
  if (!folder.mkpath(".")) {
    warn("拉伸", "无法创建特征目录");
    return false;
  }
  QString base =
      folder.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces));
  auto brep = base + ".brep";
  bool committed = false;
  auto cleanup = qScopeGuard([&] {
    if (!committed) {
      QFile::remove(brep);
      QFile::remove(base + ".msh");
    }
  });
  // Generate the active part last, so the current Gmsh model matches the
  // viewport. Every dependent and the sketch are committed in one edit batch.
  QList<ModelEdit> related;
  QStringList staged;
  auto cleanupRelated = qScopeGuard([&] {
    if (!committed)
      for (const auto &file : staged)
        QFile::remove(file);
  });
  if (sketchEdit)
    for (auto other : siblings) {
      auto d = params(other);
      auto owner = named(parts, d["part"].toString());
      auto prefix =
          folder.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces));
      staged << prefix + ".brep" << prefix + ".msh";
      auto built =
          extrude_sketch(*doc, d["distance"].toDouble(), prefix + ".brep");
      QString err;
      if (!built.ok || !mesh_current_model(prefix + ".msh", &err)) {
        emit viewer_->sketch_prompt("共享草图重建失败 · " + other->text(0) +
                                    " " + built.error + err);
        return false;
      }
      QVariantList volumes;
      for (int tag : built.gmsh_volume_tags)
        volumes << tag;
      for (auto obj : {owner, other}) {
        ModelEdit e;
        e.id = model_tree_adapter_->id_for_item(obj);
        e.action = ModelEdit::Patch;
        e.kind = obj == other ? "Features" : "Parts";
        e.name = obj->text(0);
        e.params = {{"brep", built.brep_path},
                    {"mesh", prefix + ".msh"},
                    {"gmsh_volume_tag", built.gmsh_volume_tag},
                    {"gmsh_volume_tags", volumes}};
        related << e;
      }
    }
  FeatureResult result;
  auto pathName = fp.value("path_sketch").toString();
  if (sweep) {
    auto pathItem = request
                        ? model_tree_adapter_->item_for_id(core::ObjectId(request->pathId))
                        : named(sketches, pathName);
    if (request) {
      if (!pathItem || pathItem->parent() != sketches ||
          params(pathItem).value("plane", "XY") != "XY") {
        request->error = "无法读取 XY 路径草图";
        return false;
      }
      pathName = pathItem->text(0);
    }
    SketchDocument path;
    if (!path.from_yaml_string(pathEdit ? active_sketch_doc_->to_yaml_string()
                               : pathItem
                                   ? params(pathItem)["data"].toString()
                                   : settings.value("path_yaml").toString())) {
      warn("扫掠", "无法读取路径草图");
      return false;
    }
    if (request) {
      const auto ends = sketch_junctions(path);
      if (ends.size() != 2 || ends[0].degree != 1 || ends[1].degree != 1 ||
          !path.closed_loops().empty()) {
        request->error = "路径需要一条无分支的连续开放曲线";
        return false;
      }
    }
    result = sweep_section(*doc, path, shape == "Solid", brep);
  } else if (point) {
    result = point_feature(position[0].toDouble(), position[1].toDouble(),
                           position[2].toDouble(), brep);
  } else if (shape != "Solid")
    result = section_sketch(*doc, shape, operation, distance, brep, axisId, RevolutionPitch::from(rev));
  else if (revolving)
    result = revolve_sketch(*doc, distance, brep, axisId, RevolutionPitch::from(rev));
  else
    result = extrude_sketch(*doc, distance, brep);
  if (!result.ok || result.brep_path.isEmpty()) {
    warn("创建特征",
         result.error.isEmpty() ? "无法写入部件几何" : result.error);
    return false;
  }
  const int dim = shape == "Solid" ? 3 : shape == "Shell" ? 2 : 1;
  QStringList regionNames;
#ifdef GMP_ENABLE_GMSH_GUI
  const bool revolvedShell = shape == "Shell" && revolving;
  gmsh::vectorpair entities;
  if (!point) {
    gmsh::model::getEntities(entities, dim);
    if (revolvedShell && entities.empty()) {
      warn("旋转壳", "没有可用的壳面");
      return false;
    }
    const QString prefix = (dim == 3   ? "Cell_"
                            : dim == 2 ? "Face_"
                                       : "Edge_") +
                           QFileInfo(base).fileName().remove('-').left(12);
    try {
      for (const auto &entity : entities) {
        auto group = prefix + "_" + QString::number(regionNames.size() + 1);
        gmsh::model::addPhysicalGroup(dim, {entity.second}, -1,
                                      group.toStdString());
        regionNames << group;
      }
    } catch (...) {
      warn("创建特征", "无法建立部件物理区域");
      return false;
    }
  }
#endif
  QString mesh = base + ".msh", error;
  // Long, thin sweeps need samples around each circular section, regardless
  // of the full part's bounding box. Restore the user's meshing settings.
  const bool curvedSolid = shape == "Solid" && (revolving || sweep);
  double priorCurvature = 0.;
  if (curvedSolid || revolvedShell) {
    gmsh::option::getNumber("Mesh.MeshSizeFromCurvature", priorCurvature);
    gmsh::option::setNumber("Mesh.MeshSizeFromCurvature", qMax(revolvedShell ? 64. : 16., priorCurvature));
  }
  auto restoreCurvature = qScopeGuard([&] {
    if (curvedSolid || revolvedShell)
      gmsh::option::setNumber("Mesh.MeshSizeFromCurvature", priorCurvature);
  });
  const bool hollowHelix = curvedSolid && revolving && rev.value("pitch").toDouble() > 0. &&
      doc->closed_loops().size() > result.gmsh_volume_tags.size();
  if (!mesh_feature_preview(mesh, &error, hollowHelix)) {
    warn("部件预览", error);
    return false;
  }
  if (revolvedShell) {
    for (const auto &entity : entities) {
      std::vector<int> types;
      gmsh::model::mesh::getElementTypes(types, 2, entity.second);
      if (types.empty()) {
        warn("旋转壳", "壳面未生成二维网格");
        return false;
      }
    }
  }
  if (curvedSolid) {
    // A surface-only fallback is not a usable solid preview: physical
    // groups only select the volumes in this file.
    for (int tag : result.gmsh_volume_tags) {
      std::vector<int> types;
      gmsh::model::mesh::getElementTypes(types, 3, tag);
      if (types.empty()) {
        warn("部件预览", "体域未生成三维网格，请检查轮廓和路径");
        return false;
      }
    }
  }
  QVariantList tags;
  for (int tag : result.gmsh_volume_tags)
    tags << tag;
  QVariantMap geometry{{"sketch", sketchName},
                       {"brep", result.brep_path},
                       {"mesh", mesh},
                       {"gmsh_volume_tag", result.gmsh_volume_tag},
                       {"gmsh_volume_tags", tags}};
  if (!regionNames.isEmpty()) {
    geometry["region_dim"] = dim;
    geometry[dim == 3 ? "cell_groups" : "region_groups"] =
        regionNames.join(" ");
  }
  auto make = [&](QString kind, QString name, Item *item, QVariantMap data) {
    ModelEdit e;
    e.kind = kind;
    e.name = name;
    e.params = data;
    if (item) {
      e.id = model_tree_adapter_->id_for_item(item);
      e.action = ModelEdit::Patch;
    } else
      e.params = normalize_params_for_kind(kind, data);
    return e;
  };
  QList<ModelEdit> batch = related;
  if (sweep && !feature && !request) {
    pathName = unique_child_name(sketches, partName + "-Path");
    batch << make("Sketches", pathName, nullptr,
                  {{"type", "Sketch2D"},
                   {"plane", "XY"},
                   {"data", settings.value("path_yaml")}});
  }
  if (sketchEdit) {
    const auto ref = pathEdit ? pathName : sketchName;
    auto owner = named(sketches, ref);
    if (!owner)
      return false;
    batch << make("Sketches", ref, owner,
                  {{"data", active_sketch_doc_->to_yaml_string()}});
  }
  if (!feature && !point && linked.isEmpty())
    batch << make("Sketches", sketchName, nullptr,
                  {{"type", "Sketch2D"},
                   {"plane", "XY"},
                   {"data", doc->to_yaml_string()}});
  QString featureName =
      feature ? feature->text(0)
              : unique_child_name(features,
                                  shape + " " + operation.toLower() + "-1");
  auto pp = geometry;
  if (!feature) {
    pp.insert(settings);
    pp.remove("path_yaml");
    pp.remove("linked_profile");
    pp.remove("picked_axis");
  }
  pp.insert("type", "Part");
  pp.insert("feature", featureName);
  auto data = geometry;
  data.insert("type", operation);
  if (pitchAllowed) data.insert(rev);
  if (revolving && axisId > 0) data.insert("axis_entity_id", axisId);
  data.insert("plane", "XY");
  if (sweep)
    data.insert("path_sketch", pathName);
  if (point) {
    pp["coordinates"] = position;
    data["coordinates"] = position;
  } else if (!planar && !sweep)
    data.insert("distance", distance);
  data.insert("part", partName);
  batch << make("Features", featureName, feature, data)
        << make("Parts", partName, part, pp);
  auto change = apply_model_edits(batch, ModelSession::Draft);
  if (!change.ok) {
    warn("拉伸", change.error);
    return false;
  }
  committed = true;
  if (change.structural)
    model_tree_adapter_->project_document();
  part = named(find_root_item("Parts"), partName);
  if (!part)
    return false;
  if (request) {
    request->partId = id(part);
    request->featureId = id(named(find_root_item("Features"), featureName));
    module_tabs_->setCurrentIndex(1);
    module_work_window_->hide();
  }
  model_tree_->setCurrentItem(part);
  refresh_module_pages();
  gmsh_panel_->note_external_model_loaded("part: " + partName,
                                          result.brep_path);
  viewer_->set_mesh_file_from_current_model(mesh);
  if (feature || request) {
    viewer_->set_part_presentation(true);
    viewer_->apply_stage_view(4);
    viewer_->orbit_camera(-17, 9, 1.08);
  }
  statusBar()->showMessage(partName + " · 特征已生成", 4000);
  return true;
#else
  return false;
#endif
}
} // namespace gmp
