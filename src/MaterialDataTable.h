#pragma once
#include "CaeXYWorkspace.h"
#include "RateTable.h"
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QSet>
#include <QSpinBox>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <algorithm>

namespace gmp {
// Commit the count before rebuilding the table, without accepting the dialog.
class MaterialFieldCount final : public QSpinBox {
  void keyPressEvent(QKeyEvent *event) override {
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
      interpretText();
      event->accept();
      return;
    }
    QSpinBox::keyPressEvent(event);
  }

public:
  MaterialFieldCount() {
    setRange(0, maxMaterialFields);
    setKeyboardTracking(false);
  }
};

// The editors keep hidden drafts in stable logical columns. All spreadsheet
// operations must address the visible column order, including after a mode
// change.
class MaterialDataTable final : public QTableWidget {
  CaeXYWorkspace *xy;
  QList<int> columns() const {
    QList<int> out;
    for (int i = 0; i < columnCount(); ++i) {
      int c = horizontalHeader()->logicalIndex(i);
      if (!isColumnHidden(c))
        out << c;
    }
    return out;
  }
  void advance() {
    auto cols = columns();
    int next = cols.indexOf(currentColumn()) + 1, row = currentRow();
    if (row < 0 || cols.empty())
      return;
    if (next >= cols.size()) {
      next = 0;
      if (++row == rowCount())
        insertRow(row);
    }
    setCurrentCell(row, cols[next]);
  }
  class Numbers final : public QStyledItemDelegate {
    MaterialDataTable *grid;

  public:
    explicit Numbers(MaterialDataTable *table)
        : QStyledItemDelegate(table), grid(table) {}
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &,
                          const QModelIndex &) const override {
      auto edit = new QLineEdit(parent);
      edit->setFrame(false);
      edit->setValidator(new QRegularExpressionValidator(
          QRegularExpression(
              R"([+-]?(?:[0-9]+\.?[0-9]*|\.[0-9]+)(?:[EeDd][+-]?[0-9]+)?)"),
          edit));
      connect(edit, &QLineEdit::inputRejected, edit,
              [] { QApplication::beep(); });
      return edit;
    }
    bool eventFilter(QObject *obj, QEvent *event) override {
      if (event->type() == QEvent::KeyPress &&
          enter(static_cast<QKeyEvent *>(event))) {
        auto edit = qobject_cast<QLineEdit *>(obj);
        if (edit && (edit->text().isEmpty() || edit->hasAcceptableInput())) {
          emit commitData(edit);
          emit closeEditor(edit, NoHint);
          grid->advance();
        } else
          QApplication::beep();
        return true;
      }
      return QStyledItemDelegate::eventFilter(obj, event);
    }
  };
  static bool enter(QKeyEvent *e) {
    return e->key() == Qt::Key_Enter || e->key() == Qt::Key_Return;
  }
  void copyCells(bool cut, bool copy) {
    auto cols = columns();
    QStringList lines;
    for (int i = 0; i < rowCount(); ++i) {
      QStringList cells;
      for (int c : cols) {
        if (!selectionModel()->isSelected(model()->index(i, c)))
          continue;
        auto cell = item(i, c);
        cells << (cell ? cell->text() : QString());
        if (cell && cut)
          cell->setText({});
      }
      if (!cells.empty())
        lines << cells.join('\t');
    }
    if (copy && !lines.empty())
      QApplication::clipboard()->setText(lines.join('\n'));
  }
  QString put(QString text, int row, int start) {
    const auto cols = columns();
    if (row < 0 || start < 0 || start >= cols.size())
      return "请选择起始单元格";
    // Bound row growth before allocating QTableWidget's dense cell array.
    constexpr int maxCells = 4000000;
    if ((text.count('\n') + 1 + row) * columnCount() > maxCells)
      return "数据量过大，请分批导入或减少列数";
    const QRegularExpression delimiter("[ ,\\t]");
    QList<QStringList> data;
    text.replace("\r\n", "\n").replace('\r', '\n');
    if (text.endsWith('\n'))
      text.chop(1);
    for (auto line : text.split('\n')) {
      auto cells = line.split(delimiter);
      if (start + cells.size() > cols.size())
        return QString("第 %1 行超出可见列数").arg(data.size() + 1);
      for (int j = 0; j < cells.size(); ++j) {
        double x;
        if (!cells[j].isEmpty() && !parseMaterialNumber(cells[j], x))
          return QString("第 %1 行第 %2 列须为有限数值")
              .arg(data.size() + 1)
              .arg(j + 1);
      }
      data << cells;
    }
    // Validate the entire block first. Failed reads leave every draft intact.
    if (row + data.size() > rowCount())
      setRowCount(row + data.size());
    setCurrentCell(row, cols[start]);
    for (auto &cells : data) {
      for (int j = 0; j < cells.size(); ++j)
        setItem(row, cols[start + j], new QTableWidgetItem(cells[j]));
      ++row;
    }
    return {};
  }
  void paste() {
    auto why = put(QApplication::clipboard()->text(), currentRow(),
                   columns().indexOf(currentColumn()));
    if (!why.isEmpty())
      QMessageBox::warning(this, "粘贴", why);
  }
  void readFile(int r, int c) {
    auto dialog = new QDialog(this);
    dialog->setWindowTitle("从 ASCII 文件读取数据");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowModality(Qt::WindowModal);
    auto form = new QFormLayout(dialog);
    auto path = new QLineEdit;
    path->setObjectName("asciiPath");
    path->setMinimumWidth(300);
    auto browse = new QPushButton("浏览…");
    auto fileRow = new QHBoxLayout;
    fileRow->addWidget(path);
    fileRow->addWidget(browse);
    form->addRow("文件", fileRow);
    connect(browse, &QPushButton::clicked, dialog, [=] {
      auto name =
          QFileDialog::getOpenFileName(dialog, "选择 ASCII 文件", path->text());
      if (!name.isEmpty())
        path->setText(name);
    });
    auto row = new QSpinBox, col = new QSpinBox;
    row->setObjectName("asciiRow");
    col->setObjectName("asciiColumn");
    row->setRange(1, rowCount() + 1);
    col->setRange(1, columns().size());
    row->setValue(r + 1);
    col->setValue(columns().indexOf(c) + 1);
    form->addRow("开始读取到表格行", row);
    form->addRow("开始读取到表格列", col);
    auto error = new QLabel;
    error->setObjectName("asciiError");
    error->setStyleSheet("color:#ad341a");
    form->addRow(error);
    auto actions =
        new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    actions->button(QDialogButtonBox::Ok)->setObjectName("asciiOk");
    actions->button(QDialogButtonBox::Ok)->setText("确定");
    actions->button(QDialogButtonBox::Cancel)->setText("取消");
    form->addRow(actions);
    connect(actions, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(actions, &QDialogButtonBox::accepted, dialog, [=] {
      QFile f(path->text());
      if (!QFileInfo(f).isFile() || !f.open(QIODevice::ReadOnly))
        return error->setText("无法打开数据文件");
      if (f.size() > 64 * 1024 * 1024)
        return error->setText("单个表格文件不能超过 64 MiB");
      auto text = QString::fromUtf8(f.readAll());
      if (f.error() != QFileDevice::NoError || text.trimmed().isEmpty())
        return error->setText("未读到有效数据");
      auto why = put(text, row->value() - 1, col->value() - 1);
      if (!why.isEmpty())
        return error->setText(why);
      dialog->accept();
    });
    dialog->open();
  }
  void keyPressEvent(QKeyEvent *e) override {
    if (enter(e))
      return advance();
    if (e->matches(QKeySequence::Copy))
      return copyCells(false, true);
    if (e->matches(QKeySequence::Cut))
      return copyCells(true, true);
    if (e->matches(QKeySequence::Paste))
      return paste();
    if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace)
      return copyCells(true, false);
    QTableWidget::keyPressEvent(e);
  }
  void contextMenuEvent(QContextMenuEvent *e) override {
    auto idx = indexAt(e->pos());
    if (idx.isValid() && !selectionModel()->isSelected(idx))
      setCurrentIndex(idx);
    const int row = idx.isValid() ? idx.row() : currentRow(),
              col = idx.isValid() ? idx.column() : currentColumn();
    auto menu = new QMenu(this);
    menu->setObjectName("materialTableMenu");
    menu->setAttribute(Qt::WA_DeleteOnClose);
    auto action = [&](QString label, auto fn) {
      auto a = menu->addAction(label);
      connect(a, &QAction::triggered, this, fn);
      return a;
    };
    auto add = [this](int i) {
      insertRow(i);
      setCurrentCell(i, 0);
    };
    action("在上方插入行", [=] { add(qMax(0, row)); });
    action("在下方插入行", [=] { add(row + 1); });
    action("删除行", [this] {
      const auto selected = selectionModel()->selectedIndexes();
      QSet<int> rows;
      for (auto i : selected)
        rows.insert(i.row());
      auto sorted = rows.values();
      std::sort(sorted.begin(), sorted.end(), std::greater<int>());
      for (int i : sorted)
        removeRow(i);
    })->setObjectName("materialDeleteRows");
    menu->addSeparator();
    action("从文件读取…", [=] {
      readFile(row, col);
    })->setObjectName("materialReadFile");
    action("剪切", [this] { copyCells(true, true); });
    action("复制", [this] { copyCells(false, true); });
    action("粘贴", [=] {
      if (row >= 0)
        setCurrentCell(row, col);
      paste();
    });
    menu->addSeparator();
    if (xy)
      action("创建 XY 数据…", [this] {
        xy->fromTable(this);
      })->setObjectName("materialCreateXY");
    action("清空表格", [this] {
      clearContents();
      setRowCount(1);
    });
    menu->popup(e->globalPos());
  }

public:
  explicit MaterialDataTable(int count, CaeXYWorkspace *session)
      : QTableWidget(0, count), xy(session) {
    setItemDelegate(new Numbers(this));
    setSelectionMode(QAbstractItemView::ContiguousSelection);
  }
};
} // namespace gmp
