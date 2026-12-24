#include "gmp/GmshPanel.h"
#include "gmp/MainWindow.h"
#include "gmp/ModelTreeAdapter.h"
#include "gmp/OccBridge.h"
#include "gmp/PropertyEditor.h"
#include "gmp/SketchPanel.h"
#include "gmp/VtkViewer.h"
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QShortcut>
#include <QStatusBar>
#include <QTabBar>
#include <QTimer>
#include <QTreeWidget>
#include <QUuid>

namespace gmp {
namespace {
using Item = QTreeWidgetItem;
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
    if (auto *item = source(row))
      model_tree_->itemDoubleClicked(item, 0);
    else if (row)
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
  auto models = new Item(tree, QStringList{QString("模型 (%1)").arg(names.size())});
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
      auto row = mirror(branch, child);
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
      auto cells = params(child)
                       .value("cell_groups")
                       .toString()
                       .split(' ', Qt::SkipEmptyParts);
      if (!cells.isEmpty()) {
        auto folder =
            new Item(row, QStringList{QString("体域 (%1)").arg(cells.size())});
        for (int k = 0; k < cells.size(); ++k) {
          auto region =
              new Item(folder, QStringList{QString("Cell-%1").arg(k + 1)});
          region->setToolTip(0, cells[k]);
          region->setData(0, Qt::UserRole + 2, cells[k]);
          region->setData(0, Qt::UserRole + 3, id(child));
        }
      }
      auto unresolved = params(child).value("unresolved_sketch").toString();
      if (!unresolved.isEmpty())
        new Item(row, QStringList{unresolved + " · 草图重名，待关联"});
      auto ref = params(child).value("sketch").toString();
      if (auto sketch = named(sketches, ref))
        mirror(row, sketch);
      else if (!ref.isEmpty())
        new Item(row, QStringList{ref + " · 草图失效"});
    }
  }
  if (features && unassigned) {
    for (int i = 0; i < features->childCount(); ++i) {
      auto feature = features->child(i);
      auto data = params(feature);
      auto parent = owners.value(data.value("part").toString());
      auto row = mirror(parent ? parent : unassigned, feature);
      if (data.contains("unresolved_part")) {
        row->setToolTip(0, "部件重名，待关联 · " + data["unresolved_part"].toString());
        row->setForeground(0, QColor("#b54b19"));
      } else if (data.value("type").toString() == "Extrude")
        row->setToolTip(0, QString("拉伸 %1 mm · %2")
                               .arg(data.value("distance").toString(),
                                    data.value("sketch").toString()));
    }
    unassigned->setText(0, "待关联特征");
    unassigned->setHidden(!unassigned->childCount());
  }
  const QString needle = model_tree_filter_->text().trimmed();
  std::function<bool(Item *)> visit = [&](Item *row) {
    auto key = row->data(0, Qt::UserRole).toString();
    if (key.isEmpty())
      key = row->text(0);
    row->setData(0, Qt::UserRole + 1, key);
    bool match = row->text(0).contains(needle, Qt::CaseInsensitive);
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
  if (names.size() > 1 && needle.isEmpty()) models->setExpanded(true);
  tree->verticalScrollBar()->setValue(scroll);
  show_row(tree, id(model_tree_->currentItem()));
}

void MainWindow::begin_part() {
  if (active_sketch_doc_)
    return;
  auto root = find_root_item("Parts");
  if (!root)
    return;
  module_tabs_->setCurrentIndex(1);
  module_work_window_->hide();
  QDialog dialog(this);
  dialog.setWindowTitle("创建部件");
  dialog.setObjectName("createPartDialog");
  auto layout = new QFormLayout(&dialog);
  auto name = new QLineEdit(
      unique_child_name(root, QString("Part-%1").arg(root->childCount() + 1)),
      &dialog);
  name->setObjectName("partName");
  name->selectAll();
  layout->addRow("名称", name);
  auto options = [&](QString title, QStringList values,
                     bool horizontal = false) {
    auto group = new QGroupBox(title, &dialog);
    auto row = new QBoxLayout(
        horizontal ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom, group);
    row->setSpacing(3);
    for (int i = 0; i < values.size(); ++i) {
      auto button = new QRadioButton(values[i], group);
      button->setChecked(!i);
      button->setEnabled(!i);
      if (i)
        button->setToolTip("当前基础特征流程仅支持三维可变形实体拉伸");
      row->addWidget(button);
    }
    return group;
  };
  layout->addRow(options("模型空间", {"三维", "二维平面", "轴对称"}, true));
  auto kind = new QHBoxLayout;
  kind->addWidget(options("类型", {"可变形", "离散刚体", "解析刚体", "欧拉"}));
  auto extra = new QGroupBox("选项", &dialog);
  auto extraLayout = new QVBoxLayout(extra);
  extraLayout->addWidget(new QLabel("没有可用的项", extra));
  kind->addWidget(extra);
  layout->addRow(kind);
  auto baseGroup = new QGroupBox("基本特征", &dialog);
  auto baseRow = new QHBoxLayout(baseGroup);
  baseRow->addWidget(options("形状", {"实体", "壳", "线", "点"}));
  baseRow->addWidget(options("类型", {"拉伸", "旋转", "扫掠"}));
  layout->addRow(baseGroup);
  auto size = new QDoubleSpinBox(&dialog);
  size->setRange(.01, 1e8);
  size->setValue(200);
  size->setSuffix(" mm");
  layout->addRow("大约尺寸", size);
  auto buttons = new QDialogButtonBox(
      QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
  buttons->button(QDialogButtonBox::Ok)->setText("继续…");
  buttons->button(QDialogButtonBox::Cancel)->setText("取消");
  layout->addRow(buttons);
  connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  connect(name, &QLineEdit::textChanged, &dialog,
          [this, buttons, root](QString s) {
            buttons->button(QDialogButtonBox::Ok)
                ->setEnabled(!s.trimmed().isEmpty() &&
                             !child_name_exists(root, s.trimmed()));
          });
  if (!dialog.exec())
    return;
  module_tabs_->setCurrentIndex(0);
  module_work_window_->hide();
  draft_part_name_ = name->text().trimmed();
  active_sketch_doc_ = new SketchDocument;
  active_sketch_item_ = nullptr;
  active_sketch_yaml_ = active_sketch_doc_->to_yaml_string();
  sketch_undo_stack_.clear();
  sketch_redo_stack_.clear();
  sketch_panel_->set_editing(true, draft_part_name_);
  viewer_->set_sketch_document(active_sketch_doc_);
  viewer_->set_sketch_size(size->value());
  sync_active_ui_context();
  update_command_availability();
  emit viewer_->sketch_prompt(draft_part_name_ + " · 绘制闭合轮廓后点击完成");
}

bool MainWindow::edit_extrusion(Item *feature) {
#ifdef GMP_ENABLE_GMSH_GUI
  auto parts = find_root_item("Parts"), features = find_root_item("Features"),
       sketches = find_root_item("Sketches");
  if (!parts || !features || !sketches)
    return false;
  auto fp = feature ? params(feature) : QVariantMap{};
  QString partName = feature ? fp.value("part").toString() : draft_part_name_;
  auto part = feature ? named(parts, partName) : nullptr;
  const bool replay =
      feature && part && params(part).value("feature") != feature->text(0);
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
  if (feature) {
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
  QSet<int> closed;
  for (auto &loop : doc->closed_loops())
    for (int id : loop)
      closed.insert(id);
  if (closed.isEmpty() || closed.size() != doc->entity_count()) {
    if (!feature) {
      QList<int> open;
      for (const auto &e : doc->entities())
        if (!closed.contains(e.id))
          open << e.id;
      emit viewer_->sketch_open_edges(open);
      emit viewer_->sketch_prompt(
          open.isEmpty() ? "请先绘制闭合轮廓"
                         : QString("轮廓未闭合 · 检查标红的 %1 条边及端点")
                               .arg(open.size()));
    }
    if (feature)
      QMessageBox::warning(this, "编辑特征", "请先修复开放轮廓 " + sketchName);
    return false;
  }
  QDialog dialog(this);
  dialog.setWindowTitle(feature ? "编辑特征" : "编辑基本拉伸");
  dialog.setObjectName("extrudeDialog");
  auto layout = new QFormLayout(&dialog);
  layout->addRow(new QLabel(dialog.windowTitle(), &dialog));
  layout->addRow("部件", new QLabel(partName, &dialog));
  layout->addRow("草图", new QLabel(sketchName, &dialog));
  auto depth = new QDoubleSpinBox(&dialog);
  depth->setObjectName("extrudeDepth");
  depth->setDecimals(6);
  depth->setRange(1e-6, 1e9);
  double old = fp.value("distance", 10.).toDouble();
  depth->setValue(std::abs(old));
  depth->setSuffix(" mm");
  depth->selectAll();
  layout->addRow("深度", depth);
  auto flip = new QCheckBox("反向", &dialog);
  flip->setChecked(old < 0);
  layout->addRow(flip);
  if (feature) {
    auto regenerate = new QCheckBox("确定时重新生成", &dialog);
    regenerate->setChecked(true);
    regenerate->setEnabled(false);
    regenerate->setToolTip("此流程在确定时同步生成几何");
    layout->addRow(regenerate);
  }
  auto buttons = new QDialogButtonBox(
      QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
  buttons->button(QDialogButtonBox::Ok)->setText("确定");
  buttons->button(QDialogButtonBox::Cancel)->setText("取消");
  layout->addRow(buttons);
  connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  if (!dialog.exec())
    return false;
  const double distance = depth->value() * (flip->isChecked() ? -1 : 1);
  if (replay)
    return regenerate_part_(feature, *doc, distance);
  QDir folder(project_path_.isEmpty()
                  ? QDir::tempPath() + "/gmp_features"
                  : QFileInfo(project_path_).absolutePath() + "/features");
  if (!folder.mkpath(".")) {
    QMessageBox::warning(this, "拉伸", "无法创建特征目录");
    return false;
  }
  QString base =
      folder.filePath(QUuid::createUuid().toString(QUuid::WithoutBraces));
  auto result = extrude_sketch(*doc, distance, base + ".brep");
  if (!result.ok) {
    QMessageBox::warning(this, "拉伸", result.error);
    return false;
  }
  QString mesh = base + ".msh", error;
  if (!mesh_current_model(mesh, &error)) {
    QMessageBox::warning(this, "拉伸预览", error);
    return false;
  }
  QVariantList tags;
  for (int tag : result.gmsh_volume_tags)
    tags << tag;
  QVariantMap geometry{{"sketch", sketchName},
                       {"brep", result.brep_path},
                       {"mesh", mesh},
                       {"gmsh_volume_tag", result.gmsh_volume_tag},
                       {"gmsh_volume_tags", tags}};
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
  QList<ModelEdit> batch;
  if (!feature)
    batch << make("Sketches", sketchName, nullptr,
                  {{"type", "Sketch2D"},
                   {"plane", "XY"},
                   {"data", doc->to_yaml_string()}});
  QString featureName = feature
                            ? feature->text(0)
                            : unique_child_name(features, "Solid extrude-1");
  auto pp = geometry;
  pp.insert("type", "Part");
  pp.insert("feature", featureName);
  auto data = geometry;
  data.insert("type", "Extrude");
  data.insert("distance", distance);
  data.insert("part", partName);
  batch << make("Features", featureName, feature, data)
        << make("Parts", partName, part, pp);
  auto change = apply_model_edits(batch, ModelSession::Draft);
  if (!change.ok) {
    QMessageBox::warning(this, "拉伸", change.error);
    return false;
  }
  if (change.structural)
    model_tree_adapter_->project_document();
  part = named(parts, partName);
  if (!part)
    return false;
  model_tree_->setCurrentItem(part);
  refresh_module_pages();
  gmsh_panel_->note_external_model_loaded("part: " + partName,
                                          result.brep_path);
  viewer_->set_mesh_file_from_current_model(mesh);
  if (feature) {
    viewer_->set_part_presentation(true);
    viewer_->apply_stage_view(4);
    viewer_->orbit_camera(-17, 9, 1.08);
  }
  statusBar()->showMessage(
      QString("%1 · 拉伸 %2 mm").arg(partName).arg(distance), 4000);
  return true;
#else
  return false;
#endif
}
} // namespace gmp
