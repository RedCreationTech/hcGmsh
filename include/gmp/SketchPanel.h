#pragma once

#include <QWidget>

class QListWidget;

namespace gmp {

// Only manages saved sketches. All editing takes place in the viewport.
class SketchPanel : public QWidget {
  Q_OBJECT
 public:
  explicit SketchPanel(QWidget* parent = nullptr);

  // 供 MainWindow 用 refresh_module_node_list 刷新列表内容
  QListWidget* sketch_list() const { return list_; }

 signals:
  void new_sketch_requested();
  void open_edit_requested();
  void rename_requested();
  void duplicate_requested();
  void remove_requested();
  void refresh_requested();

 private:
  QListWidget* list_ = nullptr;
};

}  // namespace gmp
