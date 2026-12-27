#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeViewports.h"
#include "gmp/ResultViewport.h"

namespace gmp {
using animation::Mode;
using animation::Options;

QList<int> CaeViewports::movieCharts() const {
  QList<int> ids;
  auto repo = w->cae_xy_;
  if (scaling || !repo || w->module_tabs_->currentIndex() != 11)
    return ids;
  if (repo->timeline(slot).size() > 1)
    ids << slot;
  for (auto it = peers.cbegin(); it != peers.cend(); ++it) {
    if (it->module != 11 || repo->timeline(it.key()).size() < 2)
      continue;
    if (link->isChecked() && (!shareAnimation || excluded.contains(slot) ||
                              excluded.contains(it.key())))
      continue;
    ids << it.key();
  }
  return ids;
}
QList<VtkViewer *> CaeViewports::movieViews() const {
  auto xy = w->cae_xy_;
  auto activeView = w->viewer_;
  if (!xy || w->module_tabs_->currentIndex() != 11)
    return {};
  QList<VtkViewer *> result;
  if ((!harmonic || hasComplex(activeView)) && !xy->plotting() &&
      activeView->mode_ == VtkViewer::DataMode::Exodus &&
      activeView->playback_count() >= (scaling ? 1 : 2))
    result << activeView;
  // Without a link group all eligible result panes participate. With one,
  // unselected views stay independent, including an unselected active pane.
  for (auto it = peers.cbegin(); it != peers.cend(); ++it) {
    const auto &p = it.value();
    if ((harmonic && !hasComplex(p.viewer)) || p.module != 11 ||
        p.viewer->mode_ != VtkViewer::DataMode::Exodus ||
        p.viewer->playback_count() < (scaling ? 1 : 2) ||
        !xy->plots.byView.value(it.key()).empty())
      continue;
    if (link->isChecked() && (!shareAnimation || excluded.contains(slot) ||
                              excluded.contains(it.key())))
      continue;
    result << p.viewer;
  }
  return result;
}

// Read the submitted unit contract once per rebuild, never on a timer tick.
// An unlabelled database can retain its native clock but cannot be combined
// with a different or known time unit.
bool CaeViewports::movieClock(MovieSequence &next) const {
  QSet<QString> units;
  auto factor = [&](const QString &unit) {
    units.insert(unit);
    double scale = history::timeScale(unit);
    return scale ? scale : 1.;
  };
  QHash<VtkViewer *, QString> models;
  for (const auto &p : peers)
    models.insert(p.viewer, p.model);
  for (auto v : movieViews()) {
    const auto params =
        lookup(models.value(v, w->active_model_name_), v->current_file())
            .params;
    auto contract =
        QJsonDocument::fromJson(params.value("units").toByteArray()).object();
    next.fields.insert(v, factor(contract.value("time").toString()));
  }
  for (int id : movieCharts())
    next.charts.insert(id, factor(w->cae_xy_->timelineUnit(id)));
  for (const auto &unit : std::as_const(units)) {
    if (!history::timeScale(unit)) {
      next.unit = unit;
      return units.size() == 1;
    }
  }
  if (!units.empty())
    next.unit = "s";
  return true;
}

bool CaeViewports::prepareMovie(const Options &options,
                                MovieSequence &next) const {
  auto repo = w->cae_xy_;
  if (!repo)
    return false;
  if (scaling)
    return !repo->plotting() && movieViews().contains(w->viewer_) &&
           next.prepareScale(options);
  if (repo->plotting() ? repo->timeline(slot).size() < 2
                       : !movieViews().contains(w->viewer_))
    return false;
  if (options.byTime && !movieClock(next))
    return false;
  std::vector<MovieSequence::Track> tracks;
  for (auto v : movieViews()) {
    if (options.byTime && !v->result_viewport_->time_based())
      return false;
    tracks.emplace_back(&v->playback_times(), next.fields.value(v, 1.));
  }
  for (int id : movieCharts())
    tracks.emplace_back(&repo->timeline(id), next.charts.value(id, 1.));
  return next.prepare(options, tracks);
}

void CaeViewports::moviePlaying(bool play) {
  if (play)
    w->playback_timer_->start(qRound(1000. / movieOptions.fps));
  else
    w->playback_timer_->stop();
  playButton->setIcon(play ? w->action_playback_pause_->icon()
                           : w->action_playback_play_->icon());
  playButton->setToolTip(play ? "暂停" : "播放");
}

void CaeViewports::movieFrame(int position) {
  const auto views = movieViews();
  const auto charts = movieCharts();
  w->playback_timer_->setProperty("xyAnimation", !charts.empty());
  if (views.isEmpty() && charts.isEmpty()) {
    endMovie();
    return;
  }
  QScopedValueRollback<bool> guard(seeking, true);
  sequence.index = qBound(0, position, sequence.last);
  if (scaling) {
    if (harmonic)
      movieTitle->setText("谐波动画");
    for (auto v : scaled.keys())
      if (!views.contains(v))
        restoreScale(v);
    for (auto v : views)
      drawScale(v);
    auto factor = sequence.factor(movieOptions.fullCycle);
    counter->setText(
        QString(harmonic ? "帧 %1 / %2    相位 %3°" : "帧 %1 / %2    比例 %3")
            .arg(sequence.index)
            .arg(sequence.last)
            .arg(harmonic ? sequence.angle(movieOptions.fullCycle) : factor, 0,
                 'g', 6));
    counter->setProperty("index", sequence.index);
    return;
  }
  for (auto v : views)
    v->set_time_step_index(
        v->frame_at(sequence.frame(v->playback_times(), movieOptions.byTime,
                                   sequence.fields.value(v, 1.))));
  auto repo = w->cae_xy_;
  for (auto it = repo->plots.byView.cbegin(); it != repo->plots.byView.cend();
       ++it) {
    auto id = it.key();
    std::optional<double> time;
    if (charts.contains(id)) {
      auto &track = repo->timeline(id);
      time = movieOptions.byTime
                 ? sequence.time(sequence.index) / sequence.charts.value(id, 1.)
                 : track[sequence.frame(track, false)];
    }
    repo->track(id, time, tracker);
  }
  const QSignalBlocker blocker(w->playback_slider_);
  w->playback_slider_->setValue(
      w->viewer_->frame_position(w->viewer_->current_time_step_index()));
  counter->setText(
      movieOptions.byTime
          ? QString("时间  %1 %2")
                .arg(sequence.time(sequence.index), 0, 'g', 10)
                .arg(sequence.unit)
                .trimmed()
          : QString("帧  %1 / %2").arg(sequence.index).arg(sequence.last));
  counter->setProperty("index", sequence.index);
  refresh();
}

void CaeViewports::endMovie() {
  if (!movieActive)
    return;
  movieActive = false;
  w->playback_timer_->setProperty("xyAnimation", false);
  if (auto repo = w->cae_xy_)
    for (int id : repo->plots.byView.keys())
      repo->track(id, {}, tracker);
  resetScale();
  moviePlaying(false);
  w->playback_timer_->setInterval(150);
  if (selectorDialog)
    selectorDialog->reject();
  if (optionsDialog)
    optionsDialog->reject();
  player->hide();
  prompt->hide();
  for (auto widget : std::as_const(displacedControls))
    if (widget)
      widget->show();
  displacedControls.clear();
}

void CaeViewports::beginMovie(bool scale, bool phase) {
  if (movieActive && (scaling != scale || harmonic != phase))
    endMovie();
  scaling = scale;
  harmonic = phase;
  if (!scaling && movieOptions.byTime)
    for (auto view : movieViews())
      if (!view->result_viewport_->time_based())
        movieOptions.byTime = false;
  MovieSequence next;
  if (!prepareMovie(movieOptions, next)) {
    resetScale();
    w->statusBar()->showMessage("请检查场结果、时间范围和时间增量。", 4000);
    animationOptions();
    return;
  }
  sequence = next;
  movieTitle->setText(harmonic  ? "谐波动画"
                      : scaling ? "比例因子动画 · 仅显示缩放"
                                : "时间历程动画");
  w->playback_timer_->setProperty("scaleAnimation", scaling);
  if (!movieActive) {
    // Make room on the context bar without compressing the field controls.
    for (auto key :
         {"playbackToolGroup", "workContextAppLabel", "workContextAppProfile",
          "workContextObjectLabel", "workContextObject"}) {
      auto widget = w->findChild<QWidget *>(key);
      if (widget && !widget->isHidden()) {
        displacedControls.append(widget);
        widget->hide();
      }
    }
    movieActive = true;
    player->show();
    prompt->show();
  }
  movieFrame(sequence.index);
  moviePlaying(true);
}

bool CaeViewports::movieEvent(MainWindow::PlaybackEvent event) {
  using Event = MainWindow::PlaybackEvent;
  if (!movieActive) {
    if (event != Event::Play || w->module_tabs_->currentIndex() != 11)
      return false;
    beginMovie();
    return true;
  }
  switch (event) {
  case Event::Play:
    if (movieOptions.mode == Mode::Once && sequence.index == sequence.last)
      movieFrame(0);
    moviePlaying(true);
    break;
  case Event::Pause:
    moviePlaying(false);
    break;
  case Event::Stop:
    movieFrame(0);
    endMovie();
    break;
  case Event::Tick:
    if (!busy && !seeking) {
      bool again = sequence.advance(movieOptions.mode);
      movieFrame(sequence.index);
      if (!again)
        moviePlaying(false);
    }
    break;
  }
  return true;
}

void CaeViewports::animationTools() {
  auto menu = w->menuBar()->addMenu("动画");
  menu->setObjectName("animateMenu");
  auto scale = menu->addAction("比例因子");
  scale->setObjectName("animateScale");
  connect(scale, &QAction::triggered, this, [this] { beginMovie(true); });
  auto phase = menu->addAction("谐波");
  phase->setObjectName("animateHarmonic");
  connect(phase, &QAction::triggered, this, [this] { beginMovie(true, true); });
  auto start = menu->addAction("时间历程");
  start->setObjectName("animateHistory");
  connect(start, &QAction::triggered, this, [this] { beginMovie(); });
  auto options = new QAction("动画…", w);
  options->setObjectName("animateOptions");
  connect(options, &QAction::triggered, this, &CaeViewports::animationOptions);
  auto update = [this, menu, start, scale, phase, options](int tab) {
    if (tab != 11)
      endMovie();
    menu->menuAction()->setVisible(tab == 11);
    auto repo = w->cae_xy_;
    bool plot = repo && repo->plotting();
    start->setEnabled(tab == 11 && (plot ? repo->timeline(slot).size() > 1
                                         : w->viewer_->playback_count() > 1));
    scale->setEnabled(tab == 11 && !plot && w->viewer_->playback_count() > 0);
    phase->setEnabled(scale->isEnabled() && hasComplex(w->viewer_));
    options->setVisible(tab == 11);
  };
  connect(menu, &QMenu::aboutToShow, this,
          [=] { update(w->module_tabs_->currentIndex()); });
  connect(w->viewer_, &VtkViewer::resultGeometryReady, this, [=] {
    QTimer::singleShot(0, this,
                       [=] { update(w->module_tabs_->currentIndex()); });
  });
  w->xy_plots_changed_ = [this, update] {
    if (w->teardown_)
      return;
    update(w->module_tabs_->currentIndex());
    if (!busy && !seeking)
      rebuildMovie();
  };
  connect(w->module_tabs_, &QTabBar::currentChanged, this, update);
  connect(w->viewer_, &VtkViewer::active_frames_changed, this,
          [=] { update(w->module_tabs_->currentIndex()); });
  connect(w->viewer_, &VtkViewer::time_steps_changed, this,
          [=] { update(w->module_tabs_->currentIndex()); });
  connect(w->viewer_, &VtkViewer::viewportSourceChanging, this,
          &CaeViewports::endMovie);
  update(w->module_tabs_->currentIndex());
  w->result_playback_ = [this](auto event) { return movieEvent(event); };
  auto bar = w->findChild<QWidget *>("moduleBar");
  player = new QWidget(bar);
  player->setObjectName("moviePlayer");
  auto row = new QHBoxLayout(player);
  row->setContentsMargins(0, 0, 0, 0);
  row->setSpacing(1);
  auto tool = [&](QString key, QIcon icon, QString text, auto fn) {
    auto b = new QToolButton;
    b->setObjectName(key);
    b->setAutoRaise(true);
    b->setIcon(icon);
    b->setToolTip(text);
    b->setFixedSize(25, 25);
    connect(b, &QToolButton::clicked, this, fn);
    row->addWidget(b);
    return b;
  };
  playButton =
      tool("moviePlay", w->action_playback_play_->icon(), "播放", [this] {
        movieEvent(w->playback_timer_->isActive()
                       ? MainWindow::PlaybackEvent::Pause
                       : MainWindow::PlaybackEvent::Play);
      });
  tool("movieFirst", w->action_playback_first_->icon(), "首帧",
       [this] { navigate(-2); });
  tool("moviePrevious", w->action_playback_prev_->icon(), "上一帧",
       [this] { navigate(-1); });
  tool("movieNext", w->action_playback_next_->icon(), "下一帧",
       [this] { navigate(1); });
  tool("movieLast", w->action_playback_last_->icon(), "末帧",
       [this] { navigate(2); });
  tool("movieSelector",
       w->style()->standardIcon(QStyle::SP_FileDialogDetailedView), "帧选择器",
       [this] { frameSelector(); });
  bar->layout()->addWidget(player);
  player->hide();
  prompt = new QWidget;
  auto line = new QHBoxLayout(prompt);
  line->setContentsMargins(0, 0, 0, 0);
  movieTitle = new QLabel;
  line->addWidget(movieTitle);
  // Permanent playback controls can occupy the entire status bar. Keep a
  // paused frame's picked value beside the angle until navigation resumes.
  connect(w->viewer_, &VtkViewer::stage_command_feedback, this,
          [this](const QString &message) {
            if (harmonic && movieActive && !w->playback_timer_->isActive() &&
                w->viewer_->probe_enable_->isChecked() &&
                message.startsWith("探针 · "))
              movieTitle->setText("谐波动画  " + message);
          });
  movieTitle->setObjectName("movieTitle");
  counter = new QLabel;
  counter->setObjectName("movieCounter");
  line->addWidget(counter);
  auto edit = new QPushButton("动画选项…");
  edit->setObjectName("movieOptions");
  connect(edit, &QPushButton::clicked, options, &QAction::trigger);
  line->addWidget(edit);
  auto done = new QPushButton("完成");
  done->setObjectName("movieDone");
  connect(done, &QPushButton::clicked, this, &CaeViewports::endMovie);
  line->addWidget(done);
  w->statusBar()->addPermanentWidget(prompt);
  prompt->hide();
  connect(link, &QAction::toggled, this, &CaeViewports::rebuildMovie);
}

void CaeViewports::rebuildMovie() {
  if (!movieActive)
    return;
  MovieSequence next;
  if (!prepareMovie(movieOptions, next)) {
    endMovie();
    w->statusBar()->showMessage("当前视口范围已改变，请重新设置时间历程。",
                                4000);
    return;
  }
  int i = !scaling && movieOptions.byTime
              ? next.atTime(sequence.time(sequence.index))
              : sequence.index;
  next.direction = sequence.direction;
  sequence = next;
  movieFrame(i);
}

void CaeViewports::frameSelector() {
  if (!movieActive)
    return;
  moviePlaying(false);
  if (selectorDialog) {
    selectorDialog->raise();
    return;
  }
  auto d = new QDialog(w);
  selectorDialog = d;
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setWindowTitle("帧选择器");
  auto layout = new QGridLayout(d);
  auto timed = !scaling && movieOptions.byTime;
  layout->addWidget(
      new QLabel(timed ? QString("时间 %1").arg(sequence.unit).trimmed()
                       : QString("帧")),
      0, 0);
  auto input = new QLineEdit;
  input->setObjectName("moviePosition");
  input->setMaximumWidth(108);
  layout->addWidget(input, 1, 0);
  auto labels = new QHBoxLayout;
  auto text = [this, timed](int i) {
    return timed ? QString::number(sequence.time(i), 'g', 15)
                 : QString::number(i);
  };
  labels->addWidget(new QLabel(text(0)));
  labels->addStretch();
  labels->addWidget(new QLabel(text(sequence.last)));
  layout->addLayout(labels, 0, 1);
  auto slider = new QSlider(Qt::Horizontal);
  slider->setObjectName("movieSlider");
  slider->setRange(0, sequence.last);
  slider->setMinimumWidth(285);
  slider->setValue(sequence.index);
  input->setText(text(sequence.index));
  layout->addWidget(slider, 1, 1);
  connect(slider, &QSlider::valueChanged, d, [=](int i) {
    input->setText(text(i));
    movieFrame(i);
  });
  connect(input, &QLineEdit::editingFinished, d, [=] {
    bool ok = false;
    double v = timed ? input->text().toDouble(&ok) : input->text().toInt(&ok);
    if (ok && std::isfinite(v))
      slider->setValue(timed ? sequence.atTime(v) : int(v));
    input->setText(text(slider->value()));
  });
  auto close = new QPushButton("关闭");
  close->setObjectName("movieSelectorClose");
  close->setAutoDefault(false);
  connect(close, &QPushButton::clicked, d, &QDialog::accept);
  layout->addWidget(close, 2, 1, Qt::AlignRight);
  d->open();
}

void CaeViewports::animationOptions() {
  if (optionsDialog) {
    optionsDialog->raise();
    return;
  }
  auto d = new QDialog(w);
  optionsDialog = d;
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setWindowTitle("动画选项");
  d->resize(379, 304);
  d->move(w->mapToGlobal(QPoint(10, 112)));
  auto layout = new QVBoxLayout(d);
  auto tabs = new QTabWidget;
  tabs->setObjectName("movieTabs");
  layout->addWidget(tabs);
  auto playback = new QWidget;
  tabs->addTab(playback, "播放器");
  auto playerLayout = new QVBoxLayout(playback);
  auto rate = new QSlider(Qt::Horizontal);
  rate->setObjectName("movieRate");
  rate->setRange(1, 100);
  rate->setValue(movieOptions.fps);
  auto rateText = new QLabel;
  auto displayRate = [rateText](int fps) {
    rateText->setText(QString("帧率  %1 帧/秒").arg(fps));
  };
  displayRate(rate->value());
  connect(rate, &QSlider::valueChanged, d, displayRate);
  playerLayout->addWidget(rateText);
  playerLayout->addWidget(rate);
  auto modes = new QButtonGroup(d);
  auto mode = [&](Mode m, QString key, QString name) {
    auto choice = new QRadioButton(name);
    choice->setObjectName(key);
    modes->addButton(choice, int(m));
    choice->setChecked(m == movieOptions.mode);
    playerLayout->addWidget(choice);
  };
  mode(Mode::Once, "movieOnce", "播放一次");
  mode(Mode::Loop, "movieLoop", "循环");
  mode(Mode::Backward, "movieBackward", "反向循环");
  mode(Mode::Swing, "movieSwing", "往复");
  auto history = new QWidget;
  tabs->addTab(history, "时间历程");
  auto form = new QFormLayout(history);
  auto frame = new QRadioButton("按帧");
  frame->setObjectName("movieFrameBased");
  auto time = new QRadioButton("按时间");
  time->setObjectName("movieTimeBased");
  bool timed = true;
  for (auto view : movieViews())
    timed &= view->result_viewport_->time_based();
  MovieSequence clock;
  const bool compatible = movieClock(clock);
  timed &= compatible;
  time->setEnabled(timed);
  frame->setChecked(!timed || !movieOptions.byTime);
  time->setChecked(timed && movieOptions.byTime);
  form->addRow(frame, time);
  auto setting = [&](QString name, QString key, std::optional<double> current) {
    auto automatic = new QCheckBox("自动计算");
    automatic->setObjectName(key + "Auto");
    automatic->setChecked(!current);
    auto field = new QLineEdit;
    field->setObjectName(key);
    if (current)
      field->setText(QString::number(*current, 'g', 15));
    auto update = [=] {
      automatic->setEnabled(time->isChecked());
      field->setEnabled(time->isChecked() && !automatic->isChecked());
    };
    connect(time, &QRadioButton::toggled, d, update);
    connect(automatic, &QCheckBox::toggled, d, update);
    update();
    auto line = new QHBoxLayout;
    line->addWidget(automatic);
    line->addWidget(field);
    form->addRow(name, line);
    return [=](std::optional<double> &value) {
      if (automatic->isChecked()) {
        value.reset();
        return true;
      }
      bool ok = false;
      double number = field->text().toDouble(&ok);
      if (!ok || !std::isfinite(number))
        return false;
      value = number;
      return true;
    };
  };
  auto step = setting("时间增量", "movieIncrement", movieOptions.increment);
  auto lo = setting("最小时间", "movieMin", movieOptions.minimum);
  auto hi = setting("最大时间", "movieMax", movieOptions.maximum);
  auto note = new QLabel(
      !compatible
          ? QString("时间单位缺失或无法换算，请按帧播放或排除相关视口。")
      : !timed
          ? QString("活动帧包含非时间坐标，请按帧播放。")
          : QString("共同时间轴（%1），显示最接近的已保存帧。")
                .arg(clock.unit.isEmpty() ? QString("原始单位") : clock.unit));
  note->setObjectName("movieTimeNote");
  note->setWordWrap(true);
  form->addRow(note);
  auto scaleTab = new QWidget;
  tabs->addTab(scaleTab, "比例因子 / 谐波");
  auto scaleLayout = new QVBoxLayout(scaleTab);
  auto cycle = new QGroupBox("相对缩放");
  auto choices = new QHBoxLayout(cycle);
  auto half = new QRadioButton("半周期");
  auto full = new QRadioButton("全周期");
  half->setObjectName("scaleHalf");
  full->setObjectName("scaleFull");
  half->setChecked(!movieOptions.fullCycle);
  full->setChecked(movieOptions.fullCycle);
  choices->addWidget(half);
  choices->addWidget(full);
  scaleLayout->addWidget(cycle);
  auto count = new QSpinBox;
  count->setObjectName("scaleFrames");
  count->setRange(2, std::numeric_limits<int>::max() - 1);
  count->setValue(movieOptions.scaleFrames);
  auto row = new QFormLayout;
  row->addRow("帧数", count);
  scaleLayout->addLayout(row);
  auto info = new QLabel;
  auto explain = [=] {
    info->setText(full->isChecked()
                      ? "比例因子 −1 至 1，谐波相位 −180° 至 180°。"
                      : "比例因子 0 至 1，谐波相位 0° 至 180°。");
  };
  connect(full, &QRadioButton::toggled, d, explain);
  explain();
  scaleLayout->addWidget(info);
  scaleLayout->addStretch();
  if (scaling)
    tabs->setCurrentWidget(scaleTab);
  auto xyTab = new QWidget;
  tabs->addTab(xyTab, "XY");
  auto xyLayout = new QVBoxLayout(xyTab);
  auto check = [&](QString key, QString text, bool on) {
    auto b = new QCheckBox(text);
    b->setObjectName(key);
    b->setChecked(on);
    xyLayout->addWidget(b);
    return b;
  };
  auto highlight =
      check("trackerHighlight", "使用高亮方式绘制", tracker.highlight);
  auto line = check("trackerLine", "显示线", tracker.line);
  auto controls = [&](QString name, QStringList labels, int index, int size,
                      QColor color) {
    auto widget = new QWidget;
    auto row = new QHBoxLayout(widget);
    row->setContentsMargins(12, 0, 0, 0);
    auto type = new QComboBox;
    type->setObjectName(name + "Style");
    type->addItems(labels);
    type->setCurrentIndex(index);
    auto width = new QComboBox;
    width->setObjectName(name + "Size");
    bool symbol = name == "trackerSymbol";
    for (int i = 1; i <= (symbol ? 24 : 6); ++i)
      width->addItem(QString::number(i));
    width->setCurrentIndex(size - 1);
    auto sample = new QPushButton;
    sample->setObjectName(name + "Color");
    sample->setFixedSize(36, 22);
    auto choose = [sample](QColor c) {
      sample->setProperty("color", c);
      sample->setStyleSheet("background-color:" + c.name() +
                            ";border:1px solid #596779;");
    };
    choose(color);
    connect(sample, &QPushButton::clicked, d, [=] {
      auto c = QColorDialog::getColor(sample->property("color").value<QColor>(),
                                      d, "选择颜色");
      if (c.isValid())
        choose(c);
    });
    row->addWidget(new QLabel(symbol ? "符号" : "样式"));
    row->addWidget(type, 1);
    row->addWidget(new QLabel(symbol ? "大小" : "粗细"));
    row->addWidget(width);
    row->addWidget(sample);
    xyLayout->addWidget(widget);
    return widget;
  };
  auto lc =
      controls("trackerLine", {"实线", "虚线", "点线", "点划线", "双点划线"},
               tracker.pen.style, tracker.pen.width, tracker.pen.color);
  auto symbol = check("trackerSymbol", "显示符号", tracker.symbol);
  auto sc = controls("trackerSymbol",
                     {"圆", "方形", "三角形", "菱形", "加号", "叉号", "实心圆",
                      "实心方形", "实心三角形", "实心菱形"},
                     tracker.shape, tracker.size, tracker.color);
  xyLayout->addStretch();
  auto enable = [=] {
    lc->setEnabled(!highlight->isChecked() && line->isChecked());
    sc->setEnabled(!highlight->isChecked() && symbol->isChecked());
  };
  for (auto b : {highlight, line, symbol})
    connect(b, &QCheckBox::toggled, d, enable);
  enable();
  auto readTracker = [=] {
    auto index = [=](QString key) {
      return xyTab->findChild<QComboBox *>(key)->currentIndex();
    };
    auto color = [=](QString key) {
      return xyTab->findChild<QPushButton *>(key)
          ->property("color")
          .value<QColor>();
    };
    tracker.highlight = highlight->isChecked();
    tracker.line = line->isChecked();
    tracker.symbol = symbol->isChecked();
    tracker.pen = {color("trackerLineColor"), index("trackerLineStyle"),
                   1 + index("trackerLineSize")};
    tracker.shape = index("trackerSymbolStyle");
    tracker.size = index("trackerSymbolSize") + 1;
    tracker.color = color("trackerSymbolColor");
  };
  auto warning = new QLabel;
  warning->setWordWrap(true);
  warning->setObjectName("movieError");
  warning->setStyleSheet("color:#a02b1d");
  layout->addWidget(warning);
  using Box = QDialogButtonBox;
  auto buttons = new Box(Box::Ok | Box::Apply | Box::Cancel);
  if (l10n::current_language() == l10n::Language::Chinese) {
    buttons->button(Box::Ok)->setText("确定");
    buttons->button(Box::Apply)->setText("应用");
    buttons->button(Box::Cancel)->setText("取消");
  }
  buttons->button(Box::Ok)->setObjectName("movieOK");
  buttons->button(Box::Apply)->setObjectName("movieApply");
  buttons->button(Box::Cancel)->setObjectName("movieCancel");
  layout->addWidget(buttons);
  auto commit = [=] {
    Options opts = movieOptions;
    opts.mode = Mode(modes->checkedId());
    opts.fps = rate->value();
    opts.fullCycle = full->isChecked();
    opts.scaleFrames = count->value();
    opts.byTime = time->isChecked();
    MovieSequence next;
    if ((opts.byTime &&
         (!step(opts.increment) || !lo(opts.minimum) || !hi(opts.maximum))) ||
        ((movieActive ||
          (w->cae_xy_->plotting() ? w->cae_xy_->timeline(slot).size() > 1
                                  : w->viewer_->playback_count() > 1)) &&
         !prepareMovie(opts, next))) {
      warning->setText("请检查结果帧。时间增量应为正数，最小时间须小于最大时间"
                       "，且两者均在结果范围内。");
      return false;
    }
    warning->clear();
    bool restart = opts.byTime != movieOptions.byTime ||
                   opts.minimum != movieOptions.minimum ||
                   opts.maximum != movieOptions.maximum ||
                   opts.increment != movieOptions.increment;
    if (scaling)
      restart = opts.scaleFrames != movieOptions.scaleFrames ||
                opts.fullCycle != movieOptions.fullCycle;
    readTracker();
    movieOptions = opts;
    if (movieActive) {
      if (!restart) {
        next.index = std::min(next.last, sequence.index);
        next.direction = sequence.direction;
      }
      sequence = next;
      movieFrame(sequence.index);
      if (w->playback_timer_->isActive())
        moviePlaying(true);
    }
    return true;
  };
  connect(buttons->button(Box::Apply), &QPushButton::clicked, d, commit);
  connect(buttons, &Box::accepted, d, [=] {
    if (commit())
      d->accept();
  });
  connect(buttons, &Box::rejected, d, &QDialog::reject);
  d->open();
}
} // namespace gmp
#endif
