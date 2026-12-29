#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeViewports.h"
#include <algorithm>

namespace gmp {
QString CaeXYWorkspace::applyNumericForm(history::NumericForm form) {
  QMap<QString, xy::Series> draft;
  for (auto it = liveComplex.cbegin(); it != liveComplex.cend(); ++it) {
    auto s = curves.value(it.key());
    if (s.points.size() != it->pairs.size())
      return "临时曲线源数据已变化";
    for (int j = 0; j < s.points.size(); ++j) {
      double y = form.value(it->pairs[j]);
      if (!std::isfinite(y))
        return "复数投影超出数值范围，已保留当前显示";
      s.points[j].setY(y);
    }
    s.yLabel = form.axis(it->name, it->unit);
    draft.insert(it.key(), s);
  }
  numeric = form;
  if (!draft.empty()) {
    curves.insert(draft);
    renderPlots();
  }
  emit numericFormChanged();
  return {};
}

void CaeXYWorkspace::resultOptions(
    CaeViewports *panes, const QVariantMap &database,
    const QMap<QString, SessionFrame> &available) {
  if (resultDialog) {
    resultDialog->raise();
    return;
  }
  using Form = history::NumericForm;
  auto d = new QDialog(host, Qt::Tool);
  resultDialog = d;
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setObjectName("resultOptions");
  d->setWindowTitle("结果选项");
  auto layout = new QVBoxLayout(d);
  auto tabs = new QTabWidget;
  tabs->setObjectName("resultOptionsTabs");
  auto page = new QWidget;
  tabs->addTab(page, "复数形式");
  layout->addWidget(tabs);
  auto v = new QVBoxLayout(page);
  auto group = new QGroupBox("数值形式");
  v->addWidget(group);
  auto grid = new QVBoxLayout(group);
  auto choices = new QButtonGroup(group);
  auto angle = new QDoubleSpinBox;
  angle->setObjectName("complexAngle");
  angle->setRange(-360, 360);
  angle->setDecimals(6);
  angle->setSuffix("°");
  angle->setValue(numeric.angle);
  angle->setEnabled(numeric.mode == Form::AtAngle);
  auto labels = Form::names();
  for (int i = 0; i < labels.size(); ++i) {
    auto option = new QRadioButton(labels[i]);
    option->setObjectName("numericForm" + QString::number(i));
    choices->addButton(option, i);
    option->setChecked(i == numeric.mode);
    grid->addWidget(option);
    if (i == Form::AtAngle) {
      grid->addWidget(angle);
      connect(option, &QRadioButton::toggled, angle, &QWidget::setEnabled);
    }
  }
  auto msg = new QLabel;
  msg->setObjectName("numericFormWarning");
  msg->setWordWrap(true);
  msg->setStyleSheet("color:#a02b1d");
  v->addWidget(msg);
  const auto source = database.value("exodus").toString();
  const bool transformable =
      !database.value("tensor_fields").toStringList().isEmpty() ||
      !database.value("element_vectors").toStringList().isEmpty() ||
      !database.value("nodal_vectors").toStringList().isEmpty();
  auto transform = new QWidget(tabs);
  auto box = new QVBoxLayout(transform);
  box->setSpacing(4);
  auto defaults = new QRadioButton("默认");
  auto nodal = new QRadioButton("节点");
  nodal->setObjectName("transformNodal");
  const auto directionCount = database.value("nodal_count").toInt();
  const auto directionError = database.value("nodal_error").toString();
  const auto inputs = database.value("nodal_files").toStringList();
  nodal->setToolTip(inputs.join("\n"));
  auto user = new QRadioButton("用户指定");
  auto angular = new QRadioButton("角度");
  angular->setObjectName("transformAngular");
  const auto fields = database.value("angular_fields").toStringList();
  angular->setEnabled(!fields.isEmpty());
  if (fields.isEmpty())
    angular->setToolTip("需要实数节点位移 U 或坐标 COORD");
  defaults->setObjectName("transformDefault");
  user->setObjectName("transformUser");
  box->addWidget(new QLabel("变换类型"));
  box->addWidget(defaults);
  box->addWidget(nodal);
  box->addWidget(user);
  box->addWidget(angular);
  // Enter applies only the wildcard filter. Do not propagate it to the
  // default OK button installed by QDialogButtonBox when the dialog opens.
  class NameFilter final : public QLineEdit {
    void keyPressEvent(QKeyEvent *event) override {
      QLineEdit::keyPressEvent(event);
      if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        event->accept();
    }
  };
  auto filter = new NameFilter;
  filter->setObjectName("transformFilter");
  filter->setPlaceholderText("名称过滤器，按回车筛选");
  auto systems = new QListWidget;
  systems->setObjectName("transformSystems");
  auto search = new QHBoxLayout;
  search->addWidget(filter);
  auto pick = new QToolButton;
  pick->setObjectName("transformPick");
  pick->setToolTip("从视口选择坐标系");
  pick->setAccessibleName(pick->toolTip());
  QPixmap icon(20, 20);
  icon.fill(Qt::transparent);
  {
    QPainter painter(&icon);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(pick->palette().buttonText(), 1.5));
    painter.drawLine(5, 14, 5, 2);
    painter.drawLine(5, 14, 17, 14);
    painter.drawLine(5, 14, 1, 18);
    painter.setBrush(QColor("#4194e2"));
    painter.drawPolygon(
        QPolygon{QPoint(9, 5), QPoint(18, 8), QPoint(14, 10), QPoint(12, 14)});
  }
  pick->setIcon(icon);
  search->addWidget(pick);
  box->addLayout(search);
  box->addWidget(systems);
  auto details = new QLabel;
  details->setObjectName("transformDescription");
  details->setTextFormat(Qt::PlainText);
  details->setWordWrap(true);
  box->addWidget(details);
  auto warning = new QLabel;
  warning->setObjectName("transformWarning");
  warning->setStyleSheet("color:#a02b1d");
  warning->setWordWrap(true);
  box->addWidget(warning);
  connect(pick, &QToolButton::clicked, d, [=] {
    if (host->viewer_->current_file() != source) {
      warning->setText("当前数据库已切换，请重新打开结果选项");
      return;
    }
    panes->pickAxes(d, systems, warning);
  });
  auto saved = displayFrames.value(source);
  QList<tensor::Basis> axes{tensor::globalAxes};
  systems->addItem("全局直角坐标系");
  systems->item(0)->setData(Qt::UserRole, systems->item(0)->text());
  int selected = 0;
  for (auto it = available.cbegin(); it != available.cend(); ++it) {
    if (saved.name == it.key())
      selected = axes.size();
    axes.append(it->reference.basis);
    systems->addItem("* " + it.key());
    systems->item(systems->count() - 1)->setData(Qt::UserRole, it.key());
  }
  const auto local = sessionFrames.value(source);
  for (auto it = local.cbegin(); it != local.cend(); ++it) {
    if (saved.name == it.key())
      selected = axes.size();
    axes.append(it->reference.basis);
    systems->addItem(it.key());
    systems->item(systems->count() - 1)->setData(Qt::UserRole, it.key());
  }
  auto include = new QCheckBox("包括变形影响（可用时）");
  include->setObjectName("transformDeformation");
  include->setChecked(saved.includeDeformation);
  box->insertWidget(box->indexOf(systems) + 1, include);
  using Rigid = SessionFrame::Rigid;
  auto rigid = new QGroupBox("刚体变换");
  auto modes = new QVBoxLayout(rigid);
  auto primary = new QCheckBox("主变量");
  auto both = new QCheckBox("主变量和变形变量");
  primary->setObjectName("rigidPrimary");
  both->setObjectName("rigidBoth");
  modes->addWidget(primary);
  modes->addWidget(both);
  primary->setChecked(saved.rigid == Rigid::Primary);
  both->setChecked(saved.rigid == Rigid::Both);
  connect(primary, &QCheckBox::toggled, d, [=](bool on) {
    if (on)
      both->setChecked(false);
  });
  connect(both, &QCheckBox::toggled, d, [=](bool on) {
    if (on)
      primary->setChecked(false);
  });
  box->insertWidget(box->indexOf(include) + 1, rigid);
  auto describe = [=] {
    const auto item = systems->currentItem();
    auto key = item ? item->data(Qt::UserRole).toString() : QString();
    const auto frame =
        local.contains(key) ? local.value(key) : available.value(key);
    rigid->setEnabled(user->isChecked() && frame.motion != SessionFrame::Fixed);
    QString label =
        "默认使用单元局部方向和节点全局方向。星号表示数据库坐标系。";
    if (user->isChecked() && frame.system != tensor::System::Cartesian)
      label = frame.typeName() + "坐标系 · 1、2、3 分量对应 " +
              (frame.system == tensor::System::Cylindrical ? "R、θ、Z"
                                                           : "R、θ、φ") +
              "。按节点或形心位置投影，极轴处采用零角方向。";
    if (rigid->isEnabled())
      label = "刚体变换消除随动轴的平移和转动。选第二项时，变形变量 U "
              "同步显示相对位移。";
    if (nodal->isChecked()) {
      if (!directionError.isEmpty())
        label = "同名 INP 节点变换不可用，节点沿用全局方向。" + directionError;
      else if (directionCount && inputs.size() > 1)
        label =
            QString("已从 %1 个输入文件读取 %2 "
                    "个节点的固定方向。其余节点使用全局方向，单元保持默认。")
                .arg(inputs.size())
                .arg(directionCount);
      else if (directionCount)
        label =
            QString(
                "同名 INP 定义了 %1 "
                "个节点的固定局部方向。其余节点沿用全局方向，单元保持默认。")
                .arg(directionCount);
      else
        label = "未从同名 INP 读取到节点变换。节点使用全局方向，单元保持默认。";
    }
    if (angular->isChecked())
      label = "适用实数节点场 " + fields.join("、") +
              "。U 显示坐标差，COORD 显示坐标值。θ、φ "
              "用弧度，模长与变形使用原始矢量。";
    details->setText(label);
  };
  connect(systems, &QListWidget::currentRowChanged, d, describe);
  systems->setCurrentRow(selected);
  auto refresh = [=]() {
    const bool active = user->isChecked() || angular->isChecked();
    filter->setEnabled(active);
    pick->setEnabled(active);
    systems->setEnabled(active);
    include->setEnabled(user->isChecked());
    auto pattern = filter->property("appliedPattern").toString();
    const auto matcher = QRegularExpression::fromWildcard(
        pattern.isEmpty() ? "*" : pattern, Qt::CaseInsensitive);
    int first = -1;
    for (int i = 0; i < systems->count(); ++i) {
      auto item = systems->item(i);
      auto key = item->data(Qt::UserRole).toString();
      auto system = local.contains(key) ? local.value(key).system
                                        : available.value(key).system;
      item->setHidden((angular->isChecked() &&
                       (!i || system == tensor::System::Cartesian)) ||
                      !matcher.match(key).hasMatch());
      if (first < 0 && !item->isHidden())
        first = i;
    }
    if (!systems->currentItem() || systems->currentItem()->isHidden())
      systems->setCurrentRow(first);
    warning->setText(active && first < 0 ? "没有匹配的坐标系" : "");
    describe();
  };
  connect(filter, &QLineEdit::returnPressed, d, [=] {
    filter->setProperty("appliedPattern", filter->text().trimmed());
    refresh();
  });
  for (auto option : {defaults, nodal, user, angular})
    connect(option, &QRadioButton::toggled, d, [=](bool checked) {
      if (checked)
        refresh();
    });
  (saved.nodal     ? nodal
   : saved.angular ? angular
   : saved.target  ? user
                   : defaults)
      ->setChecked(true);
  if (transformable)
    tabs->addTab(transform, "变换");
  else
    transform->hide();
  auto computation = new QWidget(tabs);
  auto form = new QFormLayout(computation);
  auto average = new QCheckBox("在节点处平均单元输出");
  average->setObjectName("resultAverage");
  auto regions = new QCheckBox("使用区域边界（截面）");
  regions->setObjectName("resultRegions");
  auto threshold = new QSpinBox;
  threshold->setObjectName("resultThreshold");
  threshold->setRange(0, 100);
  average->setChecked(panes->valueOptions.average);
  regions->setChecked(panes->valueOptions.boundaries);
  threshold->setValue(panes->valueOptions.threshold);
  form->addRow(average);
  form->addRow(regions);
  auto edges = new QCheckBox("包括壳和膜的特征边界");
  edges->setObjectName("resultFeatureEdges");
  edges->setChecked(panes->valueOptions.featureEdges);
  auto edgeRow = new QHBoxLayout;
  edgeRow->addSpacing(18);
  edgeRow->addWidget(edges);
  auto editAngle = new QToolButton;
  editAngle->setText("特征角…");
  editAngle->setObjectName("resultEditFeatureAngle");
  edgeRow->addWidget(editAngle);
  form->addRow(edgeRow);
  connect(editAngle, &QToolButton::clicked, computation, [this] {
    if (auto action = host->findChild<QAction *>("odbDisplayOptions"))
      action->trigger();
  });
  auto displayed = new QCheckBox("仅对显示的单元求平均");
  displayed->setObjectName("resultDisplayedOnly");
  displayed->setChecked(panes->valueOptions.displayedOnly);
  form->addRow(displayed);
  auto before = new QRadioButton("平均前");
  auto after = new QRadioButton("平均后");
  before->setObjectName("resultBefore");
  after->setObjectName("resultAfter");
  (panes->valueOptions.after ? after : before)->setChecked(true);
  auto order = new QHBoxLayout;
  order->addWidget(before);
  order->addWidget(after);
  form->addRow("计算不变量和提取分量", order);
  form->addRow("平均阈值 (%)", threshold);
  auto note = new QLabel;
  note->setWordWrap(true);
  form->addRow(note);
  auto updateOrder = [=] {
    const bool enabled = average->isChecked();
    regions->setEnabled(enabled);
    edges->setEnabled(enabled && regions->isChecked());
    editAngle->setEnabled(edges->isEnabled() && edges->isChecked());
    displayed->setEnabled(enabled);
    before->setEnabled(enabled);
    after->setEnabled(enabled);
    threshold->setEnabled(enabled && before->isChecked());
    note->setText(!enabled ? "分别保留各单元对节点的贡献值。"
                  : after->isChecked()
                      ? "先平均节点贡献，再计算标量。不使用阈值。"
                      : "先计算标量，再按阈值平均。");
  };
  connect(average, &QCheckBox::toggled, computation, updateOrder);
  connect(regions, &QCheckBox::toggled, computation, updateOrder);
  connect(edges, &QCheckBox::toggled, computation, updateOrder);
  connect(after, &QRadioButton::toggled, computation, updateOrder);
  updateOrder();
  if (database.contains("block_instances"))
    tabs->addTab(computation, "计算");
  else
    computation->hide();
  auto buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply |
                           QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  auto set = [&](QDialogButtonBox::StandardButton key, QString id,
                 QString label) {
    auto b = buttons->button(key);
    b->setObjectName(id);
    b->setText(label);
    return b;
  };
  auto apply = [=] {
    if (choices->checkedId() == Form::Phase && !panes->groupAllowsPhase()) {
      tabs->setCurrentWidget(page);
      msg->setText("相位角仅适用于复数标量或分量。请先移除各视口显示组中的复数"
                   "合量和不变量筛选。");
      return false;
    }
    if (transformable && host->viewer_->current_file() != source) {
      tabs->setCurrentWidget(transform);
      warning->setText("当前数据库已切换，请重新打开结果选项");
      return false;
    }
    if (transformable && systems->isEnabled() && systems->currentRow() < 0) {
      tabs->setCurrentWidget(transform);
      warning->setText("请选择坐标系");
      return false;
    }
    const auto previous = displayFrames.value(source);
    if (transformable) {
      warning->clear();
      if (nodal->isChecked()) {
        Transform selection;
        selection.nodal = true;
        displayFrames[source] = selection;
      } else if (!defaults->isChecked()) {
        auto row = systems->currentRow();
        displayFrames[source] = {
            row ? systems->item(row)->data(Qt::UserRole).toString() : QString(),
            axes.at(row), include->isChecked(), angular->isChecked(),
            !rigid->isEnabled()    ? Rigid::Off
            : both->isChecked()    ? Rigid::Both
            : primary->isChecked() ? Rigid::Primary
                                   : Rigid::Off};
      } else
        displayFrames.remove(source);
    }
    angle->interpretText();
    auto error =
        applyNumericForm({Form::Mode(choices->checkedId()), angle->value()});
    if (!error.isEmpty()) {
      if (transformable)
        displayFrames[source] = previous;
      tabs->setCurrentWidget(page);
    }
    if (error.isEmpty()) {
      auto options = panes->valueOptions;
      if (database.contains("block_instances"))
        options = {average->isChecked(),   regions->isChecked(),
                   threshold->value(),     after->isChecked(),
                   displayed->isChecked(), edges->isChecked(),
                   options.featureAngle};
      panes->setValueOptions(options);
    }
    msg->setText(error);
    return error.isEmpty();
  };
  connect(set(QDialogButtonBox::Ok, "resultOptionsOK", "确定"),
          &QPushButton::clicked, d, [=] {
            if (apply())
              d->accept();
          });
  connect(set(QDialogButtonBox::Apply, "resultOptionsApply", "应用"),
          &QPushButton::clicked, d, [=] { apply(); });
  connect(set(QDialogButtonBox::Cancel, "resultOptionsCancel", "取消"),
          &QPushButton::clicked, d, &QDialog::reject);
  connect(host->module_tabs_, &QTabBar::currentChanged, d, [=](int tab) {
    if (tab != 11 && tab != 12)
      d->reject();
  });
  d->resize(transformable ? 328 : 272, d->sizeHint().height());
  d->move(host->mapToGlobal(
      QPoint(4, std::clamp(host->height() - d->height() - 44, 12, 112))));
  d->show();
}

void CaeViewports::historyOutput() {
  if (historyWindow) {
    historyWindow->raise();
    return;
  }
  const auto model = w->active_model_name_;
  const auto file = w->viewer_->current_file();
  auto job = lookup(model, file, file.isEmpty() ? historyJob : QString());
  auto historyPath = [](const ResultJob &entry, const QString &source) {
    auto path = entry.params.value("csv").toString();
    if (path.isEmpty() && !source.isEmpty()) {
      QFileInfo file(source);
      path = file.dir().filePath(file.completeBaseName() + ".csv");
    }
    return path;
  };
  auto csv = historyPath(job, file);
  struct Channel {
    QString path, field;
    bool paired;
    std::shared_ptr<history::ActiveFrames> frames;
  };
  // A single job may have several history output requests. Never impose
  // the primary CSV sampling rate on the other requests.
  auto inventory = [=](const ResultJob &entry, const QString &path,
                       bool headersOnly, QString &axis, QString &error) {
    QMap<QString, Channel> channels;
    auto files = history::additionalOutputs(entry.params);
    if (files.isEmpty())
      files.insert(QString(), path);
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
      QFile input(it.value());
      if (!input.open(QIODevice::ReadOnly | QIODevice::Text)) {
        error = "请先打开含历史输出的作业结果。";
        return channels;
      }
      history::Columns columns(
          QString::fromUtf8(input.readLine()).trimmed().split(','));
      if (!columns.error.isEmpty()) {
        error = columns.error;
        return channels;
      }
      if (axis.isEmpty())
        axis = columns.axis;
      if (axis != columns.axis) {
        error = "历史输出横坐标类型不同";
        return channels;
      }
      std::shared_ptr<history::ActiveFrames> frames;
      if (!headersOnly) {
        const auto field = columns.names.first();
        history::Reader source(it.value(), field, axis,
                               columns.paired.contains(field));
        std::vector<double> times;
        for (; source.valid; source.next())
          times.push_back(source.point.x());
        if (times.empty() || !source.error.isEmpty()) {
          error =
              source.error.isEmpty() ? QString("无历史输出样本") : source.error;
          return channels;
        }
        frames = std::make_shared<history::ActiveFrames>(
            columns.frequency()
                ? QByteArray()
                : entry.params.value("step_times").toByteArray(),
            times);
      }
      for (const auto &name : columns.names) {
        const auto label = it.key().isEmpty() ? name : name + " · " + it.key();
        channels.insert(label, Channel{it.value(), name,
                                       columns.paired.contains(name), frames});
      }
    }
    return channels;
  };
  QString axis, error;
  const auto channels = inventory(job, csv, false, axis, error);
  if (!error.isEmpty() || channels.isEmpty()) {
    w->statusBar()->showMessage(error, 6000);
    return;
  }
  auto fields = channels.keys();
  fields.sort(Qt::CaseInsensitive);
  const bool frequency = axis == "frequency";
  // Each request may cover only part of the same job. A step's ordinal in
  // the submission snapshot is stable even if a CSV omits all its samples.
  QMap<int, QString> stepNames;
  const bool annotated = channels.first().frames->annotated;
  int maxSamples = 0;
  bool hasPairs = false;
  for (const auto &channel : channels) {
    hasPairs |= channel.paired;
    maxSamples = std::max(maxSamples, int(channel.frames->samples.size()));
    if (channel.frames->annotated != annotated || !channel.frames->error.isEmpty()) {
      w->statusBar()->showMessage("历史输出与分析步范围不匹配", 6000);
      return;
    }
    for (const auto &step : channel.frames->steps)
      stepNames.insert(step.range.ordinal, step.range.name);
  }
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
  if (hasPairs) {
    auto formLabel = new QLabel;
    formLabel->setObjectName("historyNumericForm");
    auto updateForm = [=] {
      formLabel->setText("复数形式 · " + w->cae_xy_->numericForm().label());
    };
    connect(w->cae_xy_, &CaeXYWorkspace::numericFormChanged, d, updateForm);
    updateForm();
    layout->addWidget(formLabel);
  }
  auto tabs = new QTabWidget;
  tabs->setObjectName("historyTabs");
  layout->addWidget(tabs);
  auto variables = new QWidget;
  tabs->addTab(variables, "变量");
  auto form = new QFormLayout(variables);
  auto filter = new QLineEdit;
  filter->setObjectName("historyFilter");
  filter->setPlaceholderText("支持 * 和 ?");
  auto search = new QHBoxLayout;
  search->addWidget(filter);
  auto tip = new QToolButton;
  tip->setObjectName("historyFilterTip");
  tip->setText("?");
  tip->setToolTip("查看名称过滤示例");
  tip->setAccessibleName(tip->toolTip());
  search->addWidget(tip);
  form->addRow("名称过滤器", search);
  connect(tip, &QToolButton::clicked, d, [=] {
    auto help = new QDialog(d);
    help->setAttribute(Qt::WA_DeleteOnClose);
    help->setWindowTitle("名称过滤示例");
    auto box = new QVBoxLayout(help);
    box->addWidget(
        new QLabel("可输入名称片段，忽略大小写。\n\n"
                   "*  匹配任意多个字符，例如 *_mean\n"
                   "?  匹配一个字符，例如 reaction_?\n\n"
                   "清空文本可取消名称过滤。公共变量筛选仍然有效。"));
    auto close = new QPushButton("关闭");
    close->setObjectName("historyTipClose");
    box->addWidget(close, 0, Qt::AlignRight);
    connect(close, &QPushButton::clicked, help, &QDialog::accept);
    help->open();
  });
  auto list = new QListWidget;
  list->setObjectName("historyVariables");
  list->setSelectionMode(QAbstractItemView::ExtendedSelection);
  list->addItems(fields);
  for (int i = 0; i < list->count(); ++i) {
    auto item = list->item(i);
    if (channels.value(item->text()).paired)
      item->setToolTip("复数分量 · 在结果 → 选项中选择数值形式");
  }
  auto orderOfSelection = std::make_shared<QStringList>();
  connect(list, &QListWidget::itemSelectionChanged, d, [=] {
    QStringList selected;
    for (auto item : list->selectedItems())
      selected << item->text();
    orderOfSelection->removeIf(
        [&](const QString &key) { return !selected.contains(key); });
    for (const auto &key : selected)
      if (!orderOfSelection->contains(key))
        *orderOfSelection << key;
  });
  list->setCurrentRow(0);
  form->addRow(list);
  auto common = new QCheckBox("仅显示联动视口的公共变量");
  common->setObjectName("historyCommon");
  form->addRow(common);
  auto steps = new QWidget;
  tabs->addTab(steps, "步 / 帧");
  auto rows = new QFormLayout(steps);
  auto selection = new QListWidget;
  selection->setObjectName("historySteps");
  for (auto it = stepNames.cbegin(); it != stepNames.cend(); ++it) {
    auto item = new QListWidgetItem(it.value(), selection);
    item->setData(Qt::UserRole, it.key());
    item->setCheckState(Qt::Checked);
  }
  rows->addRow(selection);
  auto stride = new QSpinBox;
  stride->setObjectName("historyStride");
  stride->setRange(1, maxSamples);
  rows->addRow("帧增量", stride);
  auto basis = new QComboBox;
  basis->setObjectName("historyBasis");
  if (frequency)
    basis->addItem("频率");
  else
    basis->addItems({"总时间", "步时间"});
  basis->setEnabled(!frequency);
  rows->addRow(frequency ? "横坐标" : "时间基准", basis);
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
  // Read only peer headers when links change. A missing or invalid history
  // must not silently drop a viewport from the intersection.
  auto shared = std::make_shared<QSet<QString>>();
  auto restrictRows = [=] {
    const bool narrow = common->isEnabled() && common->isChecked();
    auto pattern = QRegularExpression::fromWildcard(
        filter->text(), Qt::CaseInsensitive,
        QRegularExpression::UnanchoredWildcardConversion);
    QListWidgetItem *first = nullptr;
    for (int i = 0; i < list->count(); ++i) {
      auto item = list->item(i);
      item->setHidden((narrow && !shared->contains(item->text())) ||
                      !pattern.match(item->text()).hasMatch());
      if (item->isHidden())
        item->setSelected(false);
      else if (!first)
        first = item;
    }
    if (first && list->selectedItems().isEmpty())
      list->setCurrentItem(first, QItemSelectionModel::ClearAndSelect);
    if (!first) {
      list->setCurrentRow(-1);
      orderOfSelection->clear();
    }
    plot->setEnabled(first != nullptr);
    save->setEnabled(first != nullptr);
    info->setText(first                         ? QString{}
                  : narrow && shared->isEmpty() ? "联动视口没有公共历史变量"
                                                : "没有符合过滤条件的历史变量");
  };
  auto updateCommon = [=] {
    const auto ids = outputPeers(true);
    common->setEnabled(!ids.isEmpty());
    common->setToolTip({});
    if (common->isEnabled() && common->isChecked()) {
      *shared = QSet<QString>(fields.cbegin(), fields.cend());
      for (int id : ids) {
        auto &peer = peers[id];
        auto source = peer.viewer->current_file();
        auto peerJob = lookup(peer.model, source);
        auto peerAxis = axis;
        QString problem;
        const auto other = inventory(peerJob, historyPath(peerJob, source),
                                     true, peerAxis, problem);
        if (!problem.isEmpty()) {
          common->setToolTip(
              QString("视口 %1 的历史输出不可用或横坐标类型不同").arg(id + 1));
          shared->clear();
          break;
        }
        shared->removeIf([&](const QString &name) {
          return !other.contains(name) ||
                 other.value(name).paired != channels.value(name).paired;
        });
      }
    }
    restrictRows();
  };
  connect(common, &QCheckBox::toggled, d, updateCommon);
  connect(&outputLinks, &QTimer::timeout, d, updateCommon);
  connect(filter, &QLineEdit::textChanged, d, restrictRows);
  updateCommon();
  auto read = [=](bool saveAs) {
    auto names = *orderOfSelection;
    if (names.isEmpty()) {
      info->setText("请选择历史输出变量");
      return;
    }
    if (common->isEnabled() && common->isChecked()) {
      // Files can be replaced while this modeless dialog is open. Never
      // substitute an automatically selected row for the user's selection.
      updateCommon();
      if (names != *orderOfSelection) {
        info->setText(common->toolTip().isEmpty() ? "公共变量已变化，请重新选择"
                                                  : common->toolTip());
        return;
      }
    }
    auto repo = w->cae_xy_;
    auto unit = frequency ? contract["frequency"].toString("Hz")
                          : contract["time"].toString();
    auto numeric = repo->numericForm();
    QMap<QString, history::ComplexSamples> live;
    auto timed = basis->currentIndex() == 1;
    info->setToolTip({});
    QSet<int> selectedSteps;
    for (int k = 0; k < selection->count(); ++k)
      if (selection->item(k)->checkState() == Qt::Checked)
        selectedSteps.insert(selection->item(k)->data(Qt::UserRole).toInt());
    if (selectedSteps.isEmpty()) {
      info->setText("请至少选择一个分析步");
      return;
    }
    QStringList missing;
    QMap<QString, xy::Series> draft;
    QStringList order;
    for (auto name : names) {
      const auto channel = channels.value(name);
      const auto &frames = channel.frames;
      bool paired = channel.paired;
      auto yUnit = history::unit(contract, channel.field);
      history::Reader reader(channel.path, channel.field, axis, paired,
                             numeric);
      QList<QPointF> raw;
      QList<QPointF> values;
      for (; reader.valid; reader.next()) {
        if (values.size() >= qsizetype(frames->samples.size()) ||
            reader.point.x() != frames->samples[values.size()]) {
          info->setText("历史输出的横坐标已变化，请重新打开。");
          return;
        }
        values << reader.point;
        if (paired && !saveAs)
          raw << reader.pair;
      }
      if (!reader.error.isEmpty() ||
          values.size() != qsizetype(frames->samples.size())) {
        info->setText(reader.error.isEmpty() ? QString("历史输出不完整")
                                             : reader.error);
        return;
      }
      bool found = false;
      for (const auto &step : frames->steps) {
        const auto &r = step.range;
        if (!selectedSteps.contains(r.ordinal))
          continue;
        found = true;
        auto key = timed ? name + " / " + r.name : name;
        if (!draft.contains(key))
          order << key;
        auto &s = draft[key];
        s.timeAxis = !frequency;
        if (!frequency)
          s.timeUnit = unit;
        s.temporary = !saveAs;
        s.xLabel = basis->currentText() + " " + unit;
        s.yLabel =
            paired ? numeric.axis(name, yUnit) : (name + " " + yUnit).trimmed();
        if (paired && !saveAs && !live.contains(key))
          live.insert(key, {name, yUnit, {}});
        for (int i = r.first; i <= r.last; i += stride->value()) {
          auto p = values.at(i);
          if (timed)
            p.rx() -= r.begin;
          if (s.points.isEmpty() || p.x() > s.points.last().x()) {
            s.points << p;
            if (paired && !saveAs)
              live[key].pairs << raw.at(i);
          }
        }
      }
      if (!found)
        missing << name;
    }
    info->setToolTip(missing.join("\n"));
    if (draft.isEmpty()) {
      info->setText("选中的变量在所选分析步内无样本");
      return;
    }
    const auto skipped = missing.isEmpty() ? QString()
        : QString("%1 个变量在所选步无样本").arg(missing.size());
    if (saveAs) {
      info->setText(skipped);
      repo->saveXY(d, draft, order, true);
    } else {
      repo->preview(draft, order, live);
      auto message = QString("已绘制 %1 条临时曲线").arg(order.size());
      if (!skipped.isEmpty())
        message += " · " + skipped;
      info->setText(message);
    }
  };
  connect(plot, &QPushButton::clicked, d, [=] { read(false); });
  connect(save, &QPushButton::clicked, d, [=] { read(true); });
  if (hasPairs)
    d->move(w->mapToGlobal(QPoint(395, 112)));
  d->show();
}
} // namespace gmp
#endif
