#include "gmp/SketchPanel.h"

#include <QAbstractItemView>
#include <QButtonGroup>
#include <QDoubleSpinBox>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

#include "gmp/SketchDocument.h"
#include "gmp/IconFactory.h"
#include "gmp/L10n.h"
#include "gmp/VtkViewer.h"

namespace gmp {

SketchPanel::SketchPanel(QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(10, 10, 10, 10);
  layout->setSpacing(6);

  management_box_ = new QWidget(this);
  auto* management_layout = new QVBoxLayout(management_box_);
  management_layout->setContentsMargins(0, 0, 0, 0);
  management_layout->setSpacing(6);

  // 管理态页内标题/描述已删除（P0 审计 C1）：窗口标题已是 Sketch Editor。
  // 布局与其他模块页同构：顶部左对齐小按钮行 + 列表 stretch 撑满 + 底部五键行。
  auto* new_btn = new QPushButton("New Sketch", management_box_);
  new_btn->setObjectName("newSketchButton");
  new_btn->setIcon(gmp::icons::get("new_sketch"));
  auto* open_root_btn = new QPushButton("Open Sketches Root", management_box_);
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
      new QLabel("Current entries:", management_box_));
  list_ = new QListWidget(management_box_);
  list_->setSelectionMode(QAbstractItemView::SingleSelection);
  list_->setMinimumHeight(90);
  list_->setToolTip("Double click a sketch to open the 2D editor.");
  management_layout->addWidget(list_, 1);

  auto* open_selected_btn =
      new QPushButton("Open Selected Sketch", management_box_);
  open_selected_btn->setObjectName("openSketchSelectedButton");
  open_selected_btn->setIcon(gmp::icons::get("open_edit"));
  open_selected_btn->setToolTip(
      "Open the selected sketch for editing (2D view; drawing tools land in WS1).");
  auto* rename_btn = new QPushButton("Rename", management_box_);
  rename_btn->setObjectName("gmpIcon_rename");
  rename_btn->setIcon(gmp::icons::get("rename"));
  auto* duplicate_btn = new QPushButton("Duplicate", management_box_);
  duplicate_btn->setObjectName("gmpIcon_duplicate");
  duplicate_btn->setIcon(gmp::icons::get("duplicate"));
  auto* remove_btn = new QPushButton("Remove", management_box_);
  remove_btn->setObjectName("gmpIcon_remove");
  remove_btn->setIcon(gmp::icons::get("remove"));
  auto* refresh_btn = new QPushButton("Refresh", management_box_);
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
  layout->addWidget(management_box_, 1);

  // ---- WS1 编辑工具区 (默认隐藏, set_editing(true) 时显示) ----
  edit_box_ = new QWidget(this);
  auto* edit_layout = new QVBoxLayout(edit_box_);
  edit_layout->setContentsMargins(0, 6, 0, 0);
  edit_layout->setSpacing(6);

  edit_name_ = new QLabel(edit_box_);
  QFont nfont = edit_name_->font();
  nfont.setBold(true);
  edit_name_->setFont(nfont);
  edit_layout->addWidget(edit_name_);

  // 编辑器按“绘制工具 / 约束与尺寸”双栏排布，避免少量控件被通用工作窗
  // 拉成狭长的大面板。
  auto* controls_row = new QHBoxLayout();
  controls_row->setContentsMargins(0, 0, 0, 0);
  controls_row->setSpacing(12);
  auto* tool_column = new QWidget(edit_box_);
  auto* tool_layout = new QVBoxLayout(tool_column);
  tool_layout->setContentsMargins(0, 0, 0, 0);
  tool_layout->setSpacing(5);
  auto* setup_column = new QWidget(edit_box_);
  auto* setup_layout = new QVBoxLayout(setup_column);
  setup_layout->setContentsMargins(0, 0, 0, 0);
  setup_layout->setSpacing(5);
  controls_row->addWidget(tool_column, 1);
  controls_row->addWidget(setup_column, 1);

  // 工具按钮组: int id 与 VtkViewer::SketchTool 一致
  tool_layout->addWidget(new QLabel("Tools:", tool_column));
  tool_group_ = new QButtonGroup(edit_box_);
  tool_group_->setExclusive(true);
  auto* tool_row1 = new QHBoxLayout();
  tool_row1->setContentsMargins(0, 0, 0, 0);
  auto* tool_row2 = new QHBoxLayout();
  tool_row2->setContentsMargins(0, 0, 0, 0);
  auto make_tool = [&](const QString& text, int id, const QString& tip,
                       QHBoxLayout* target) {
    auto* btn = new QPushButton(text, tool_column);
    btn->setObjectName(QString("sketchTool_%1").arg(id));
    QString icon_key;
    switch (id) {
      case SketchToolSelect: icon_key = "sketch_select"; break;
      case SketchToolMove: icon_key = "sketch_move"; break;
      case SketchToolDrawLine: icon_key = "sketch_line"; break;
      case SketchToolDrawCircle: icon_key = "sketch_circle"; break;
      case SketchToolDrawArc: icon_key = "sketch_arc"; break;
      case SketchToolDelete: icon_key = "sketch_delete"; break;
      case SketchToolDrawRectangle: icon_key = "sketch_rectangle"; break;
      default: break;
    }
    if (!icon_key.isEmpty()) {
      btn->setIcon(gmp::icons::get(icon_key));
    }
    btn->setCheckable(true);
    btn->setProperty("gmpSketchTool", true);
    btn->setIconSize(QSize(14, 14));
    // 收窄默认内边距，避免图标+文字撑宽后顶破草图编辑窗 640px 紧凑宽度合同。
    btn->setStyleSheet("QPushButton{padding:2px 4px;}");
    btn->setMinimumWidth(64);
    btn->setToolTip(tip);
    tool_group_->addButton(btn, id);
    target->addWidget(btn);
    return btn;
  };
  auto* select_btn = make_tool("Select", SketchToolSelect,
                               "Click a complete shape; Option/Alt selects one "
                               "sub-entity; combine with Shift for multi-selection.",
                               tool_row1);
  make_tool("Move", SketchToolMove,
            "Drag a complete shape. Hold Option/Alt to drag one sub-entity; "
            "combine with Shift for multi-selection.",
            tool_row1);
  make_tool("Line", SketchToolDrawLine,
            "Draw a line: click start point, then end point. Endpoints snap "
            "to existing points.",
            tool_row1);
  make_tool("Circle", SketchToolDrawCircle,
            "Draw a circle: click center, then a point on the radius.",
            tool_row1);
  make_tool("Arc", SketchToolDrawArc,
            "Draw an arc: click center, then start point (sets radius), then "
            "end angle.",
            tool_row2);
  make_tool("裁剪", SketchToolTrim, "悬停预览，点击裁剪，中键退出", tool_row2);
  make_tool("Delete", SketchToolDelete,
            "Click a complete shape to delete it; Option/Alt deletes one "
            "sub-entity. The Delete key removes the current selection.",
            tool_row2);
  make_tool("Rectangle", SketchToolDrawRectangle,
            "Draw an axis-aligned rectangle: click one corner, then the "
            "opposite corner. Creates 4 lines with coincident corners.",
            tool_row2);
  // 工具按钮统一宽度：以内容最宽者为基准，避免中英文/图标组合导致宽窄不一。
  int tool_btn_width = 0;
  const auto tool_btns = tool_group_->buttons();
  for (auto* b : tool_btns) {
    tool_btn_width = qMax(tool_btn_width, b->sizeHint().width());
  }
  for (auto* b : tool_btns) {
    b->setFixedWidth(tool_btn_width);
  }
  tool_row1->addStretch(1);
  tool_row2->addStretch(1);
  tool_layout->addLayout(tool_row1);
  tool_layout->addLayout(tool_row2);
  select_btn->setChecked(true);
  tool_status_label_ = new QLabel("Current tool: Select", tool_column);
  tool_status_label_->setObjectName("sketchCurrentTool");
  tool_status_label_->setProperty("gmpActiveTool", true);
  tool_layout->addWidget(tool_status_label_);
  auto* selection_hint = new QLabel(
      "Selection: shape by default; Option/Alt = sub-entity; Shift = multi-select.",
      tool_column);
  selection_hint->setWordWrap(true);
  selection_hint->setStyleSheet("color: #607086;");
  tool_layout->addWidget(selection_hint);
  tool_layout->addStretch(1);

  // 几何约束按钮: int id 与 SketchConstraintType 一致
  setup_layout->addWidget(new QLabel("Constraints:", setup_column));
  auto* c_row1 = new QHBoxLayout();
  c_row1->setContentsMargins(0, 0, 0, 0);
  auto* c_row2 = new QHBoxLayout();
  c_row2->setContentsMargins(0, 0, 0, 0);
  auto make_constraint = [&](const QString& text, SketchConstraintType type,
                             const QString& tip, QHBoxLayout* target) {
    auto* btn = new QPushButton(text, setup_column);
    QString icon_key;
    switch (type) {
      case SketchConstraintType::Horizontal: icon_key = "constraint_horizontal"; break;
      case SketchConstraintType::Vertical: icon_key = "constraint_vertical"; break;
      case SketchConstraintType::Parallel: icon_key = "constraint_parallel"; break;
      case SketchConstraintType::Perpendicular: icon_key = "constraint_perpendicular"; break;
      case SketchConstraintType::Coincident: icon_key = "constraint_coincident"; break;
      default: break;
    }
    if (!icon_key.isEmpty()) {
      btn->setObjectName(QString("gmpIcon_%1").arg(icon_key));
      btn->setIcon(gmp::icons::get(icon_key));
    }
    btn->setToolTip(tip);
    target->addWidget(btn);
    connect(btn, &QPushButton::clicked, this,
            [this, type]() { emit constraint_requested(static_cast<int>(type)); });
  };
  make_constraint("Horizontal", SketchConstraintType::Horizontal,
                  "Make the selected line horizontal.", c_row1);
  make_constraint("Vertical", SketchConstraintType::Vertical,
                  "Make the selected line vertical.", c_row1);
  make_constraint("Parallel", SketchConstraintType::Parallel,
                  "Make two selected lines parallel.", c_row1);
  make_constraint("Perpendicular", SketchConstraintType::Perpendicular,
                  "Make two selected lines perpendicular.", c_row2);
  make_constraint("Coincident", SketchConstraintType::Coincident,
                  "Snap the nearest endpoints of two selected entities "
                  "together.", c_row2);
  c_row1->addStretch(1);
  c_row2->addStretch(1);
  setup_layout->addLayout(c_row1);
  setup_layout->addLayout(c_row2);

  // driving 尺寸: 选中线 -> Distance; 选中圆/弧 -> Radius
  setup_layout->addWidget(new QLabel("Dimension:", setup_column));
  auto* d_row = new QHBoxLayout();
  d_row->setContentsMargins(0, 0, 0, 0);
  dim_value_ = new QDoubleSpinBox(setup_column);
  dim_value_->setMaximumWidth(110);
  dim_value_->setRange(0.0001, 1e7);
  dim_value_->setDecimals(4);
  dim_value_->setValue(10.0);
  dim_value_->setToolTip("Target value for the driving dimension (mm).");
  auto* dim_dist_btn = new QPushButton("Add Distance", setup_column);
  dim_dist_btn->setObjectName("gmpIcon_dim_distance");
  dim_dist_btn->setIcon(gmp::icons::get("dim_distance"));
  dim_dist_btn->setToolTip("Add a driving distance (length) dimension to the "
                           "selected line.");
  auto* dim_radius_btn = new QPushButton("Add Radius", setup_column);
  dim_radius_btn->setObjectName("gmpIcon_dim_radius");
  dim_radius_btn->setIcon(gmp::icons::get("dim_radius"));
  dim_radius_btn->setToolTip("Add a driving radius dimension to the selected "
                             "circle or arc.");
  d_row->addWidget(dim_value_);
  d_row->addWidget(dim_dist_btn);
  d_row->addWidget(dim_radius_btn);
  d_row->addStretch(1);
  setup_layout->addLayout(d_row);
  setup_layout->addStretch(1);
  edit_layout->addLayout(controls_row);

  // 光标世界坐标 + 状态提示
  auto* feedback_row = new QHBoxLayout();
  feedback_row->setContentsMargins(0, 0, 0, 0);
  cursor_label_ = new QLabel("Cursor: --", edit_box_);
  feedback_row->addWidget(cursor_label_);
  status_label_ = new QLabel(edit_box_);
  status_label_->setWordWrap(true);
  feedback_row->addWidget(status_label_, 1);
  edit_layout->addLayout(feedback_row);

  // 撤销/重做与完成编辑同处底部操作行；主操作保持合理宽度。
  auto* ur_row = new QHBoxLayout();
  ur_row->setContentsMargins(0, 0, 0, 0);
  undo_btn_ = new QPushButton("Undo", edit_box_);
  undo_btn_->setObjectName("gmpIcon_undo");
  undo_btn_->setIcon(gmp::icons::get("undo"));
  undo_btn_->setToolTip("Undo the last sketch change (Cmd/Ctrl+Z).");
  undo_btn_->setEnabled(false);
  redo_btn_ = new QPushButton("Redo", edit_box_);
  redo_btn_->setObjectName("gmpIcon_redo");
  redo_btn_->setIcon(gmp::icons::get("redo"));
  redo_btn_->setToolTip("Redo the last undone change (Cmd/Ctrl+Shift+Z).");
  redo_btn_->setEnabled(false);
  ur_row->addWidget(undo_btn_);
  ur_row->addWidget(redo_btn_);
  ur_row->addStretch(1);
  auto* finish_btn = new QPushButton("Finish Edit", edit_box_);
  finish_btn->setObjectName("finishSketchEditButton");
  finish_btn->setIcon(gmp::icons::get("finish"));
  finish_btn->setProperty("gmpPrimaryAction", true);
  finish_btn->setMinimumWidth(120);
  finish_btn->setMaximumWidth(160);
  finish_btn->setToolTip("Close the sketch editor and return to the 3D view.");
  ur_row->addWidget(finish_btn);
  edit_layout->addLayout(ur_row);

  edit_box_->setVisible(false);
  layout->addWidget(edit_box_);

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

  connect(tool_group_, &QButtonGroup::idClicked, this,
          &SketchPanel::tool_selected);
  connect(dim_dist_btn, &QPushButton::clicked, this, [this]() {
    emit dimension_requested(static_cast<int>(SketchConstraintType::Distance),
                             dim_value_->value());
  });
  connect(dim_radius_btn, &QPushButton::clicked, this, [this]() {
    emit dimension_requested(static_cast<int>(SketchConstraintType::Radius),
                             dim_value_->value());
  });
  connect(finish_btn, &QPushButton::clicked, this,
          &SketchPanel::finish_edit_requested);
  connect(undo_btn_, &QPushButton::clicked, this,
          &SketchPanel::undo_requested);
  connect(redo_btn_, &QPushButton::clicked, this,
          &SketchPanel::redo_requested);
}

void SketchPanel::set_editing(bool editing, const QString& sketch_name) {
  editing_ = editing;
  if (edit_box_) {
    edit_box_->setVisible(editing);
  }
  if (management_box_) {
    management_box_->setVisible(!editing);
  }
  if (editing) {
    if (edit_name_) {
      edit_name_->setText(QString("Editing: %1").arg(sketch_name));
    }
    if (status_label_) {
      status_label_->clear();
    }
    if (cursor_label_) {
      cursor_label_->setText("Cursor: --");
    }
    // 进入编辑默认回到 Select 工具, 并通知外部同步视口工具
    set_tool_checked(SketchToolSelect);
    emit tool_selected(SketchToolSelect);
    set_undo_redo_state(false, false);  // 栈由 MainWindow 在新会话清空
  }
}

void SketchPanel::set_tool_checked(int tool) {
  if (!tool_group_) {
    return;
  }
  if (tool < 0) {
    tool_group_->setExclusive(false);
    for (auto* button : tool_group_->buttons()) {
      button->setChecked(false);
    }
    tool_group_->setExclusive(true);
    if (tool_status_label_) {
      tool_status_label_->setText(
          l10n::current_language() == l10n::Language::Chinese
              ? QString::fromUtf8("当前交互：视图导航")
              : QString("Current interaction: View navigation"));
    }
    return;
  }
  if (auto* button = tool_group_->button(tool)) {
    button->setChecked(true);
  }
  if (tool_status_label_) {
    const QStringList english = {"Select", "Line", "Circle", "Arc",
                                 "Delete", "Rectangle", "Move", "Auto-trim"};
    const QStringList chinese = {QString::fromUtf8("选择"),
                                 QString::fromUtf8("直线"),
                                 QString::fromUtf8("圆"),
                                 QString::fromUtf8("圆弧"),
                                 QString::fromUtf8("删除"),
                                 QString::fromUtf8("矩形"),
                                 QString::fromUtf8("移动"), "自动裁剪"};
    const bool zh = l10n::current_language() == l10n::Language::Chinese;
    const QString name = (zh ? chinese : english).value(tool, "-");
    tool_status_label_->setText(
        zh ? QString::fromUtf8("当前工具：%1").arg(name)
           : QString("Current tool: %1").arg(name));
  }
}

void SketchPanel::set_undo_redo_state(bool can_undo, bool can_redo) {
  if (undo_btn_) {
    undo_btn_->setEnabled(can_undo);
  }
  if (redo_btn_) {
    redo_btn_->setEnabled(can_redo);
  }
}

void SketchPanel::set_cursor_pos(double x, double y) {
  if (cursor_label_) {
    cursor_label_->setText(QString("Cursor: %1, %2 mm")
                               .arg(x, 0, 'f', 3)
                               .arg(y, 0, 'f', 3));
  }
}

void SketchPanel::set_status_text(const QString& text) {
  if (status_label_) {
    status_label_->setText(text);
  }
}

}  // namespace gmp
