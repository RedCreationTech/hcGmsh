#include "gmp/SketchPanel.h"

#include <QAbstractItemView>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

#include "gmp/IconFactory.h"

namespace gmp {

SketchPanel::SketchPanel(QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(10, 10, 10, 10);
  layout->setSpacing(6);

  auto* management = new QWidget(this);
  auto* management_layout = new QVBoxLayout(management);
  management_layout->setContentsMargins(0, 0, 0, 0);
  management_layout->setSpacing(6);

  // 管理态页内标题/描述已删除（P0 审计 C1）：窗口标题已是 Sketch Editor。
  // 布局与其他模块页同构：顶部左对齐小按钮行 + 列表 stretch 撑满 + 底部五键行。
  auto* new_btn = new QPushButton("New Sketch", management);
  new_btn->setObjectName("newSketchButton");
  new_btn->setIcon(gmp::icons::get("new_sketch"));
  auto* open_root_btn = new QPushButton("Open Sketches Root", management);
  open_root_btn->setObjectName("gmpIcon_open_root");
  open_root_btn->setIcon(gmp::icons::get("open_root"));
  open_root_btn->setToolTip("Select the Sketches root node in the model tree.");
  auto* top_row = new QHBoxLayout();
  top_row->setContentsMargins(0, 0, 0, 0);
  top_row->addWidget(new_btn);
  top_row->addWidget(open_root_btn);
  top_row->addStretch(1);
  management_layout->addLayout(top_row);

  management_layout->addWidget(
      new QLabel("Current entries:", management));
  list_ = new QListWidget(management);
  list_->setSelectionMode(QAbstractItemView::SingleSelection);
  list_->setMinimumHeight(90);
  list_->setToolTip("Double click a sketch to open the 2D editor.");
  management_layout->addWidget(list_, 1);

  auto* open_selected_btn =
      new QPushButton("Open Selected Sketch", management);
  open_selected_btn->setObjectName("openSketchSelectedButton");
  open_selected_btn->setIcon(gmp::icons::get("open_edit"));
  open_selected_btn->setToolTip(
      "在视口中编辑选中的草图。");
  auto* rename_btn = new QPushButton("Rename", management);
  rename_btn->setObjectName("gmpIcon_rename");
  rename_btn->setIcon(gmp::icons::get("rename"));
  auto* duplicate_btn = new QPushButton("Duplicate", management);
  duplicate_btn->setObjectName("gmpIcon_duplicate");
  duplicate_btn->setIcon(gmp::icons::get("duplicate"));
  auto* remove_btn = new QPushButton("Remove", management);
  remove_btn->setObjectName("gmpIcon_remove");
  remove_btn->setIcon(gmp::icons::get("remove"));
  auto* refresh_btn = new QPushButton("Refresh", management);
  refresh_btn->setObjectName("gmpIcon_refresh");
  refresh_btn->setIcon(gmp::icons::get("refresh"));
  auto* row = new QHBoxLayout();
  row->setContentsMargins(0, 0, 0, 0);
  row->addWidget(open_selected_btn);
  row->addWidget(rename_btn);
  row->addWidget(duplicate_btn);
  row->addWidget(remove_btn);
  row->addStretch(1);
  row->addWidget(refresh_btn);
  management_layout->addLayout(row);
  // stretch(1) 交给管理态列表区，让列表撑满模块页剩余高度。
  layout->addWidget(management, 1);

  connect(new_btn, &QPushButton::clicked, this,
          &SketchPanel::new_sketch_requested);
  connect(open_selected_btn, &QPushButton::clicked, this,
          &SketchPanel::open_edit_requested);
  connect(rename_btn, &QPushButton::clicked, this,
          &SketchPanel::rename_requested);
  connect(duplicate_btn, &QPushButton::clicked, this,
          &SketchPanel::duplicate_requested);
  connect(remove_btn, &QPushButton::clicked, this,
          &SketchPanel::remove_requested);
  connect(refresh_btn, &QPushButton::clicked, this,
          &SketchPanel::refresh_requested);
}

}  // namespace gmp
