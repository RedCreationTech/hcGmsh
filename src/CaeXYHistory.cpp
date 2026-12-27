#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeViewports.h"

namespace gmp {
void CaeViewports::historyOutput() {
  if (historyWindow) {
    historyWindow->raise();
    return;
  }
  const auto model = w->active_model_name_;
  const auto file = w->viewer_->current_file();
  auto job = lookup(model, file);
  auto csv = job.params.value("csv").toString();
  if (csv.isEmpty() && !file.isEmpty()) {
    QFileInfo path(file);
    csv = path.dir().filePath(path.completeBaseName() + ".csv");
  }
  QFile input(csv);
  auto unavailable = [this](QString msg) {
    w->statusBar()->showMessage(msg, 6000);
  };
  if (!input.open(QIODevice::ReadOnly | QIODevice::Text)) {
    unavailable("请先打开含历史输出的作业结果。");
    return;
  }
  auto fields = QString::fromUtf8(input.readLine()).trimmed().split(',');
  if (fields.size() < 2 || fields.first() != "time") {
    unavailable("历史输出要求 time 为首列。");
    return;
  }
  fields.removeFirst();
  fields.sort(Qt::CaseInsensitive);
  history::Reader source(csv, fields.first());
  std::vector<double> times;
  for (; source.valid; source.next())
    times.push_back(source.point.x());
  if (times.empty() || !source.error.isEmpty()) {
    unavailable(source.error.isEmpty() ? QString("无历史输出样本")
                                       : source.error);
    return;
  }
  auto data = std::make_shared<history::ActiveFrames>(
      job.params.value("step_times").toByteArray(), times);
  const auto contract =
      QJsonDocument::fromJson(job.params.value("units").toByteArray()).object();
  auto d = new QDialog(w, Qt::Tool);
  historyWindow = d;
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setObjectName("xyHistory");
  d->setWindowTitle("历史输出");
  d->resize(388, 362);
  connect(w->viewer_, &VtkViewer::viewportSourceChanging, d, &QDialog::reject);
  connect(w, &MainWindow::modelAboutToChange, d, &QDialog::reject);
  auto layout = new QVBoxLayout(d);
  auto title =
      new QLabel(model + " / " +
                 (job.name.isEmpty() ? QFileInfo(file).fileName() : job.name));
  title->setTextFormat(Qt::PlainText);
  title->setToolTip(csv);
  layout->addWidget(title);
  auto tabs = new QTabWidget;
  tabs->setObjectName("historyTabs");
  layout->addWidget(tabs);
  auto variables = new QWidget;
  tabs->addTab(variables, "变量");
  auto form = new QFormLayout(variables);
  auto filter = new QLineEdit;
  filter->setObjectName("historyFilter");
  filter->setPlaceholderText("支持 * 和 ?");
  form->addRow("名称过滤器", filter);
  auto list = new QListWidget;
  list->setObjectName("historyVariables");
  list->setSelectionMode(QAbstractItemView::ExtendedSelection);
  list->addItems(fields);
  list->setCurrentRow(0);
  form->addRow(list);
  connect(filter, &QLineEdit::textChanged, d, [=](QString key) {
    auto pattern = QRegularExpression::fromWildcard(
        key, Qt::CaseInsensitive,
        QRegularExpression::UnanchoredWildcardConversion);
    QListWidgetItem *first = nullptr;
    for (int i = 0; i < list->count(); ++i) {
      auto item = list->item(i);
      item->setHidden(!pattern.match(item->text()).hasMatch());
      if (item->isHidden())
        item->setSelected(false);
      else if (!first)
        first = item;
    }
    if (first && list->selectedItems().isEmpty())
      list->setCurrentItem(first);
  });
  auto steps = new QWidget;
  tabs->addTab(steps, "步 / 帧");
  auto rows = new QFormLayout(steps);
  auto selection = new QListWidget;
  selection->setObjectName("historySteps");
  for (const auto &s : std::as_const(data->steps)) {
    auto item = new QListWidgetItem(s.range.name, selection);
    item->setCheckState(Qt::Checked);
  }
  rows->addRow(selection);
  auto stride = new QSpinBox;
  stride->setObjectName("historyStride");
  stride->setRange(1, int(times.size()));
  rows->addRow("帧增量", stride);
  auto basis = new QComboBox;
  basis->setObjectName("historyBasis");
  basis->addItems({"总时间", "步时间"});
  rows->addRow("时间基准", basis);
  auto info = new QLabel;
  info->setTextFormat(Qt::PlainText);
  info->setWordWrap(true);
  info->setObjectName("historyMessage");
  layout->addWidget(info);
  auto commands = new QHBoxLayout;
  layout->addLayout(commands);
  auto add = [&](QString name, QString key) {
    auto b = new QPushButton(name);
    b->setObjectName(key);
    commands->addWidget(b);
    return b;
  };
  auto plot = add("绘制", "historyPlot");
  auto save = add("另存为…", "historySave");
  auto close = add("关闭", "historyClose");
  connect(close, &QPushButton::clicked, d, &QDialog::accept);
  auto read = [=](bool saveAs) {
    QStringList names;
    for (auto item : list->selectedItems())
      if (!item->isHidden())
        names << item->text();
    if (names.isEmpty()) {
      info->setText("请选择历史输出变量");
      return;
    }
    auto repo = w->cae_xy_;
    auto unit = contract["time"].toString();
    auto timed = basis->currentIndex() == 1;
    QMap<QString, xy::Series> draft;
    for (auto name : names) {
      history::Reader reader(csv, name);
      QList<QPointF> values;
      for (; reader.valid; reader.next()) {
        if (values.size() >= qsizetype(data->samples.size()) ||
            reader.point.x() != data->samples[values.size()]) {
          info->setText("历史输出的时间已变化，请重新打开。");
          return;
        }
        values << reader.point;
      }
      if (!reader.error.isEmpty() ||
          values.size() != qsizetype(data->samples.size())) {
        info->setText(reader.error.isEmpty() ? QString("历史输出不完整")
                                             : reader.error);
        return;
      }
      for (int k = 0; k < selection->count(); ++k) {
        if (selection->item(k)->checkState() != Qt::Checked)
          continue;
        const auto &r = data->steps[k].range;
        auto key = timed ? name + " / " + r.name : name;
        auto &s = draft[key];
        s.timeAxis = true;
        s.temporary = !saveAs;
        s.xLabel = basis->currentText() + " " + unit;
        s.yLabel = name + " " + history::unit(contract, name);
        for (int i = r.first; i <= r.last; i += stride->value()) {
          auto p = values.at(i);
          if (timed)
            p.rx() -= r.begin;
          if (s.points.isEmpty() || p.x() > s.points.last().x())
            s.points << p;
        }
      }
    }
    if (draft.isEmpty()) {
      info->setText("请至少选择一个分析步");
      return;
    }
    auto store = [=](QString prefix) {
      QStringList keys;
      QMap<QString, xy::Series> pending;
      for (auto it = draft.cbegin(); it != draft.cend(); ++it) {
        auto key = prefix.isEmpty()    ? it.key()
                   : draft.size() == 1 ? prefix
                                       : prefix + " / " + it.key();
        if (!saveAs) {
          key = "Temp-1";
          int count = 1;
          while (repo->curves.contains(key) || pending.contains(key))
            key = "Temp-" + QString::number(++count);
        } else if (repo->curves.contains(key)) {
          info->setText("名称已存在，请换一个名称");
          return;
        }
        keys << key;
        pending.insert(key, it.value());
      }
      repo->curves.insert(pending);
      if (saveAs)
        repo->sync(keys);
      else
        repo->plot(keys);
      info->setText(
          QString(saveAs ? "已保存 %1 条会话曲线" : "已绘制 %1 条临时曲线")
              .arg(keys.size()));
    };
    if (!saveAs) {
      store({});
      return;
    }
    auto ask = new QInputDialog(d);
    ask->setAttribute(Qt::WA_DeleteOnClose);
    ask->setWindowTitle("XY 数据另存为");
    ask->setLabelText(draft.size() == 1 ? "名称" : "名称前缀");
    ask->setTextValue(repo->nextName());
    ask->setOkButtonText("确定");
    ask->setCancelButtonText("取消");
    connect(ask, &QInputDialog::textValueSelected, d, [store](QString text) {
      if (!text.trimmed().isEmpty())
        store(text.trimmed());
    });
    ask->open();
  };
  connect(plot, &QPushButton::clicked, d, [=] { read(false); });
  connect(save, &QPushButton::clicked, d, [=] { read(true); });
  d->show();
}
} // namespace gmp
#endif
