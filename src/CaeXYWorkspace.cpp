#if defined(GMP_ENABLE_GMSH_GUI) && defined(GMP_ENABLE_VTK_VIEWER)
#include "CaeXYWorkspace.h"
#include "CaeHistory.h"
#include "CaeXYAxisEditor.h"
#include "CaeXYChartEditor.h"
#include "CaeXYCurveEditor.h"
#include "MaterialDataTable.h"
#include "gmp/MainWindow.h"
#include "gmp/VtkViewer.h"
#include <QtWidgets>
namespace gmp {
namespace {
// An XY plot is a viewport display, not a new model/result source. Keep the
// VTK viewer alive so its camera, frame and active field remain unchanged.
class XYChart final : public QWidget {
  QStringList names;
  QList<xy::Series> curves;
  xy::ChartStyle axes;
  xy::Axis ranges[2];
  QRectF area, legendRect, legendTravel;
  QList<xy::Extremes> extremes;
  QPointF dragOffset;
  bool dragging = false;
  const xy::Curve &styleAt(int i) const {
    return axes.appearance.constFind(names[i]).value();
  }
  static QPen curvePen(const xy::Curve &style) {
    return QPen(QColor(style.lineColor), style.width,
                Qt::PenStyle(int(Qt::SolidLine) + style.pattern));
  }
  static void drawSymbol(QPainter &p, QPointF pt, const xy::Curve &s) {
    const double r = s.size * .5;
    p.save();
    p.translate(pt);
    p.setPen(QPen(QColor(s.symbolColor), 1.5));
    p.setBrush(s.shape >= 6 ? QColor(s.symbolColor) : QColor(Qt::white));
    switch (s.shape) {
    case 0:
    case 6:
      p.drawEllipse(QPointF(0, 0), r, r);
      break;
    case 1:
    case 7:
      p.drawRect(QRectF(-r, -r, 2 * r, 2 * r));
      break;
    case 2:
    case 8:
      p.drawPolygon(QPolygonF{{0, -r}, {r, r}, {-r, r}});
      break;
    case 3:
    case 9:
      p.drawPolygon(QPolygonF{{0, -r}, {r, 0}, {0, r}, {-r, 0}});
      break;
    case 4:
    case 5:
      if (s.shape == 5)
        p.rotate(45);
      p.drawLine(QPointF(0, -r), QPointF(0, r));
      p.drawLine(QPointF(-r, 0), QPointF(r, 0));
      break;
    }
    p.restore();
  }
  QString curveAt(QPointF pos) const {
    if (!area.contains(pos))
      return {};
    QString key;
    double best = 7.;
    for (int i = curves.size() - 1; i >= 0; --i) {
      const auto &s = styleAt(i);
      QPointF last;
      const auto &points = curves[i].points;
      for (int j = 0; j < points.size(); ++j) {
        auto pixel = map(points[j]);
        double d = std::numeric_limits<double>::infinity();
        if (s.marked(j) && area.contains(pixel))
          d = QLineF(pos, pixel).length() - s.size * .5;
        if (s.line && j > 0)
          d = qMin(d, xy::distanceToSegment(pos, last, pixel) - s.width * .5);
        if (d < best) {
          best = d;
          key = names[i];
        }
        last = pixel;
      }
    }
    return key;
  }
  void box(QPainter &p, QRectF r, const xy::Box &style) {
    if (style.fill)
      p.fillRect(r, style.background);
    if (style.border) {
      p.save();
      p.setBrush(Qt::NoBrush);
      p.setPen(style.outline);
      p.drawRect(r.adjusted(.5, .5, -.5, -.5));
      p.restore();
    }
  }
  QStringList legendValues(int i) const {
    const auto &l = axes.legend;
    if (!l.numbers)
      return {};
    auto number = [&](double v) {
      auto format = l.format;
      if (format.format == xy::NumberLabel::Scientific)
        format.digits = qMax(0, format.digits - 1);
      if (format.format == xy::NumberLabel::Engineering) {
        if (std::abs(v) > .001 && std::abs(v) < 1000)
          format.format = xy::NumberLabel::Automatic;
        else if (v != 0) {
          double e = std::floor(std::log10(std::abs(v)));
          format.digits =
              qMax(0, format.digits - 1 - int(e - 3 * std::floor(e / 3)));
        }
      }
      return format.text(v);
    };
    auto row = [&](QString label, QPointF p) {
      return label + "   " + number(p.y()) + "   @ X = " + number(p.x());
    };
    return {row("Min", extremes[i].low), row("Max", extremes[i].high)};
  }
  int legendLine() const {
    return QFontMetrics(axes.legend.textFont).height() + 5;
  }
  int titleLine() const {
    const auto &l = axes.legend;
    return l.showTitle && !l.title.isEmpty()
               ? QFontMetrics(l.titleFont).height() + 6
               : 0;
  }
  QSizeF measureLegend() const {
    auto &l = axes.legend;
    QFontMetrics metrics(l.textFont);
    int w = titleLine()
                ? QFontMetrics(l.titleFont).horizontalAdvance(l.title) + 16
                : 0;
    for (int i = 0; i < names.size(); ++i) {
      w = qMax(w, metrics.horizontalAdvance(styleAt(i).label(names[i])) + 49);
      for (auto &row : legendValues(i))
        w = qMax(w, metrics.horizontalAdvance(row) + 18);
    }
    return QSizeF(qMax(w, 106),
                  10 + titleLine() +
                      names.size() * (legendLine() * (l.numbers ? 3 : 1) + 4));
  }
  void arrange(QRectF plot) {
    const auto &l = axes.legend;
    legendRect = {};
    auto available = plot;
    auto size = measureLegend();
    const bool showLegend = l.visible && width() >= 320 && height() >= 150;
    if (showLegend && !l.inset) {
      // Reserve an outside band. Keep axes and labels on the chart side.
      auto fraction = l.position.fraction();
      bool middle = fraction.x() > .33 && fraction.x() < .67;
      if (middle && size.height() < height() * .45) {
        auto band = qMin(size.height() + 10, plot.height() * .55);
        if (fraction.y() >= .5) {
          available.adjust(0, band, 0, 0);
          legendTravel = QRectF(4, 40, width() - 8, band - 4);
        } else {
          available.adjust(0, 0, 0, -band);
          legendTravel = QRectF(4, height() - band, width() - 8, band - 4);
        }
      } else {
        double band =
            qMin(qMax(size.width() + 10., double(qMin(width() / 4, 210))),
                 plot.width() * .58);
        if (fraction.x() < .5) {
          available.adjust(band, 0, 0, 0);
          legendTravel = QRectF(4, 44, band - 8, height() - 50);
        } else {
          available.adjust(0, 0, -band, 0);
          legendTravel =
              QRectF(width() - band + 4, 44, band - 8, height() - 50);
        }
      }
    }
    area = axes.grid.place(available);
    if (showLegend) {
      if (l.inset)
        legendTravel = area.adjusted(5, 5, -5, -5);
      if (legendTravel.isValid())
        legendRect = l.position.place(legendTravel, size);
    }
    setProperty("plotArea", area);
    setProperty("plotAvailable", available);
    setProperty("legendArea", legendRect);
    setProperty("legendInset", l.inset);
  }
  void drawLegend(QPainter &p) {
    const auto &l = axes.legend;
    QStringList rows;
    if (!legendRect.isEmpty()) {
      p.save();
      p.setClipRect(legendRect);
      box(p, legendRect, l.box);
      double top = legendRect.top() + 5;
      const double left = legendRect.left() + 8;
      auto text = [&](QString s, int indent, int height) {
        auto w = legendRect.width() - 16 - indent;
        rows << s;
        p.drawText(
            QRectF(left + indent, top, w, height),
            Qt::AlignLeft | Qt::AlignVCenter,
            p.fontMetrics().elidedText(s, Qt::ElideRight, qMax(0, int(w))));
        top += height;
      };
      if (titleLine()) {
        p.setFont(l.titleFont);
        p.setPen(l.titleColor);
        text(l.title, 0, titleLine());
      }
      p.setFont(l.textFont);
      for (int i = 0; i < names.size(); ++i) {
        const auto &s = styleAt(i);
        double v = top + legendLine() / 2.;
        if (s.line) {
          p.setPen(curvePen(s));
          p.drawLine(QPointF(left, v), QPointF(left + 22, v));
        }
        if (s.symbol)
          drawSymbol(p, QPointF(left + 11, v), s);
        p.setPen(l.textColor);
        text(s.label(names[i]), 29, legendLine());
        for (auto &row : legendValues(i))
          text(row, 0, legendLine());
        top += 4;
      }
      p.restore();
    }
    setProperty("legendRows", rows);
  }
  void mousePressEvent(QMouseEvent *e) override {
    if (!moved || e->button() != Qt::LeftButton ||
        !legendRect.contains(e->position()))
      return;
    dragOffset = e->position() - legendRect.topLeft();
    dragging = true;
    QToolTip::hideText();
  }
  void mouseReleaseEvent(QMouseEvent *e) override {
    if (e->button() == Qt::LeftButton)
      dragging = false;
  }
  QPointF map(QPointF pt) const {
    auto f = [&](int i, double value) {
      auto v = axes.style[i].scale.transform(value);
      return std::clamp(ranges[i].fraction(v), -10000., 10000.);
    };
    return {area.left() + area.width() * f(0, pt.x()),
            area.bottom() - area.height() * f(1, pt.y())};
  }
  void mouseDoubleClickEvent(QMouseEvent *e) override {
    if (!edit || e->button() != Qt::LeftButton)
      return;
    auto pt = e->position();
    dragging = false;
    if (legendRect.contains(pt))
      editChart(true);
    else if (auto name = curveAt(pt); !name.isEmpty())
      editCurve(name);
    else if (pt.y() >= area.bottom() - 5 && pt.y() <= area.bottom() + 65 &&
             pt.x() >= area.left() && pt.x() <= area.right())
      edit(0);
    else if (pt.x() <= area.left() + 5 && pt.x() >= area.left() - 115 &&
             pt.y() >= area.top() && pt.y() <= area.bottom())
      edit(1);
    else
      editChart(false);
  }
  void drawAxis(QPainter &p, int i, bool grid) {
    const auto &s = axes.style[i];
    const auto &range = ranges[i];
    const bool horizontal = i == 0;
    int target = horizontal ? qBound(1, int(area.width() / 96), 8)
                            : qBound(1, int(area.height() / 48), 8);
    auto ticks = s.scale.ticks(range, target);
    auto point = [&](double f, double offset) {
      return horizontal ? QPointF(area.left() + area.width() * f,
                                  area.bottom() + offset)
                        : QPointF(area.left() - offset,
                                  area.bottom() - area.height() * f);
    };
    p.save();
    if (grid) {
      int major = 0, minor = 0;
      auto line = [&](double f) {
        p.drawLine(point(f, 0),
                   point(f, horizontal ? -area.height() : -area.width()));
      };
      p.setClipRect(area);
      if (axes.minor[i].shown) {
        p.setPen(axes.minor[i].line.pen());
        for (int k = 1; k < ticks.size(); ++k)
          for (int j = 1; j <= s.scale.minor; ++j) {
            line(ticks[k - 1] +
                 (ticks[k] - ticks[k - 1]) * j / (s.scale.minor + 1.));
            ++minor;
          }
      }
      if (axes.major[i].shown) {
        p.setPen(axes.major[i].line.pen());
        for (auto f : ticks) {
          line(f);
          ++major;
        }
      }
      setProperty(horizontal ? "xMajor" : "yMajor", major);
      setProperty(horizontal ? "xMinor" : "yMinor", minor);
      p.restore();
      return;
    }
    p.setPen(s.axis.pen());
    p.drawLine(point(0, 0), point(1, 0));
    auto tick = [&](double f, double length) {
      if (!s.placement)
        return;
      p.setPen(s.tick.pen());
      p.drawLine(point(f, s.placement == 2 ? 0 : -length),
                 point(f, s.placement == 1 ? 0 : length));
    };
    p.setFont(s.labelFont);
    const double gap = s.length + 3;
    QStringList numbers;
    for (int k = 0; k < ticks.size(); ++k) {
      double f = ticks[k];
      tick(f, s.length);
      if (k + 1 < ticks.size())
        for (int j = 1; j <= s.scale.minor; ++j)
          tick(f + (ticks[k + 1] - f) * j / (s.scale.minor + 1.),
               s.length * .55);
      if (!s.labelSide || !s.frequency || k % s.frequency)
        continue;
      auto value = s.label.text(s.scale.value(range.tick(f)));
      numbers << value;
      p.setPen(s.axis.color);
      const bool inside = s.labelSide == 1;
      auto pos = point(f, inside ? -gap : gap);
      auto height = QFontMetricsF(p.font()).height() + 3;
      if (horizontal) {
        double width =
            std::max(46., QFontMetricsF(p.font()).horizontalAdvance(value) + 6);
        auto left = qBound(0., pos.x() - width / 2,
                           std::max(0., double(this->width()) - width));
        p.drawText(QRectF(left, pos.y() - (inside ? height : 0), width, height),
                   Qt::AlignCenter, value);
      } else {
        auto width = inside ? area.width() : pos.x() - 23;
        p.drawText(QRectF(pos.x() - (inside ? 0 : width), pos.y() - height / 2,
                          width, height),
                   (inside ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter,
                   value);
      }
    }
    setProperty(horizontal ? "xNumbers" : "yNumbers", numbers);
    p.setFont(s.titleFont);
    p.setPen(s.titleColor);
    auto label = s.defaultTitle ? labels[i] : s.title;
    if (s.scale.kind >= xy::Scale::Db10)
      label += " (dB)";
    setProperty(horizontal ? "xTitle" : "yTitle", label);
    if (height() < 150) {
      p.restore();
      return;
    }
    if (horizontal)
      p.drawText(
          QRectF(area.left(),
                 area.bottom() + gap + QFontMetricsF(s.labelFont).height() + 5,
                 area.width(), QFontMetricsF(p.font()).height() + 4),
          Qt::AlignCenter, label);
    else {
      p.translate(area.left() - axisMargin + 4 +
                      QFontMetricsF(p.font()).height() / 2,
                  area.center().y());
      p.rotate(-90);
      p.drawText(QRectF(-area.height() / 2, -19, area.height(), 38),
                 Qt::AlignCenter, label);
    }
    p.restore();
  }
  void resizeEvent(QResizeEvent *e) override {
    QWidget::resizeEvent(e);
    // A narrow tile still has its viewport title and the main menu commands.
    bool tools = objectName() == "xyChart" && width() >= 470 && height() >= 150;
    for (int i = 0; i < layout()->count(); ++i) {
      if (auto widget = layout()->itemAt(i)->widget()) {
        const bool showBack = widget == back && objectName() == "xyChart" &&
                              width() >= back->sizeHint().width() + 80 &&
                              height() >= 150;
        widget->setVisible(widget == caption ? height() >= 150
                                             : tools || showBack);
      }
    }
  }
  void drawTracker(QPainter &p) {
    if (!cursor || times.empty())
      return;
    const auto &s = tracker;
    auto accent = palette().color(QPalette::Highlight);
    const auto &first = curves.constFirst();
    const auto nearest = first.nearest(*cursor);
    bool timeAxis = std::all_of(curves.cbegin(), curves.cend(),
                                [](const auto &s) { return s.timeAxis; });
    auto x = timeAxis ? map({*cursor, first.points.first().y()}).x()
             : curves.size() == 1 && nearest >= 0
                 ? map(first.points[nearest]).x()
                 : std::numeric_limits<double>::quiet_NaN();
    p.save();
    p.setClipRect(area.adjusted(-.5, -.5, .5, .5));
    if (s.line && std::isfinite(x)) {
      p.setPen(s.highlight ? QPen(accent, 2) : s.pen.pen());
      p.drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));
    }
    p.restore();
    if (s.symbol) {
      xy::Curve marker;
      marker.symbolColor = (s.highlight ? accent : s.color).name();
      marker.shape = s.highlight ? 6 : s.shape;
      marker.size = s.highlight ? 11 : s.size;
      for (const auto &series : std::as_const(curves)) {
        auto i = series.nearest(*cursor);
        if (i < 0)
          continue;
        auto pos = map(series.points[i]);
        if (area.adjusted(-.1, -.1, .1, .1).contains(pos))
          drawSymbol(p, pos, marker);
      }
    }
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.fillRect(rect(), QColor("#ffffff"));
    if (curves.isEmpty() || width() < 96 || height() < 36)
      return;
    const bool shortTile = height() < 150;
    box(p, QRectF(rect()).adjusted(0, shortTile ? 0 : 36, 0, 0), axes.chartBox);
    const auto &ys = axes.style[1], &xs = axes.style[0];
    int left = 106;
    if (ys.labelSide == 2) {
      QFontMetrics labels(ys.labelFont);
      for (auto f : ys.scale.ticks(ranges[1], 8)) {
        auto value = ys.label.text(ys.scale.value(ranges[1].tick(f)));
        left = qMax(left, labels.horizontalAdvance(value) + ys.length +
                              QFontMetrics(ys.titleFont).height() + 16);
      }
    }
    int bottom = qMax(62, xs.length + QFontMetrics(xs.titleFont).height() +
                              QFontMetrics(xs.labelFont).height() + 16);
    axisMargin = qMin(width() / 2, left);
    arrange(QRectF(
        rect().adjusted(axisMargin, shortTile ? 12 : 44, -qMin(width() / 8, 36),
                        -qMin(height() / 2, shortTile ? 30 : bottom))));
    box(p, area, axes.gridBox);
    for (bool grid : {true, false})
      for (int i = 0; i < 2; ++i)
        drawAxis(p, i, grid);
    p.setRenderHint(QPainter::Antialiasing);
    QStringList colors;
    QVariantList counts;
    for (int i = 0; i < curves.size(); ++i) {
      const auto &s = styleAt(i);
      const auto &pts = curves.at(i).points;
      colors << s.lineColor;
      if (s.line) {
        p.setPen(curvePen(s));
        QPolygonF path;
        path.reserve(pts.size());
        for (const auto &pt : pts)
          path << map(pt);
        p.save();
        p.setClipRect(area.adjusted(-.5, -.5, .5, .5));
        p.drawPolyline(path);
        p.restore();
      }
      int count = 0;
      if (s.symbol) {
        for (qsizetype j = 0; j < pts.size(); j += s.frequency) {
          auto pt = map(pts[j]);
          if (!area.adjusted(-.1, -.1, .1, .1).contains(pt))
            continue;
          drawSymbol(p, pt, s);
          ++count;
        }
      }
      counts << count;
    }
    setProperty("curveColors", colors);
    setProperty("symbolCounts", counts);
    drawTracker(p);
    drawLegend(p);
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    if (dragging && (e->buttons() & Qt::LeftButton)) {
      auto &pos = axes.legend.position;
      auto travel = axes.legend.inset ? legendTravel
                                      : QRectF(rect()).adjusted(4, 44, -4, -6);
      pos.move(travel, legendRect.size(), e->position() - dragOffset);
      moved(pos);
      update();
      return;
    }
    if (legendRect.contains(e->position())) {
      if (moved)
        setCursor(Qt::SizeAllCursor);
      QToolTip::showText(e->globalPosition().toPoint(),
                         Qt::convertFromPlainText(
                             property("legendRows").toStringList().join("\n")),
                         this);
      return;
    }
    unsetCursor();
    double best = 10;
    QString label;
    for (int i = 0; i < curves.size(); ++i)
      for (int j = 0; j < curves.at(i).points.size(); ++j) {
        const auto &s = styleAt(i);
        if (!s.line && !s.marked(j))
          continue;
        auto pt = curves.at(i).points[j];
        auto pos = map(pt);
        if (!area.adjusted(-.1, -.1, .1, .1).contains(pos))
          continue;
        double d = QLineF(pos, e->position()).length();
        if (d >= best)
          continue;
        best = d;
        label = QString("%1\nX = %2\nY = %3")
                    .arg(names[i], formatMaterialNumber(pt.x()),
                         formatMaterialNumber(pt.y()));
      }
    if (label.isEmpty())
      QToolTip::hideText();
    else
      QToolTip::showText(e->globalPosition().toPoint(),
                         Qt::convertFromPlainText(label), this);
  }

public:
  xy::Axis bounds[2];
  QString labels[2];
  int axisMargin = 106;
  std::function<void(int)> edit;
  std::function<void(bool)> editChart;
  std::function<void(QString)> editCurve;
  std::function<void(xy::Position)> moved;
  void configure(xy::ChartStyle &a) {
    for (int i = 0; i < 2; ++i) {
      auto &scale = a.style[i].scale;
      if (!scale.resolve(bounds[i], ranges[i]).isEmpty()) {
        // A different data series can invalidate log scale or a single
        // manual limit. Revert only the affected axis to automatic scaling.
        scale = {};
        scale.resolve(bounds[i], ranges[i]);
      }
    }
    axes = a;
    update();
  }
  QLabel *caption;
  QPushButton *back;
  XYChart() {
    setObjectName("xyChart");
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    setMouseTracking(true);
    auto top = new QHBoxLayout(this);
    top->setAlignment(Qt::AlignTop);
    caption = new QLabel;
    caption->setTextFormat(Qt::PlainText);
    caption->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    caption->setStyleSheet("font-weight:bold;color:#21354b");
    top->addWidget(caption, 1);
    back = new QPushButton("返回模型视图");
    back->setObjectName("xyBack");
    top->addWidget(back);
  }
  QString timeUnit;
  std::vector<double> times;
  std::optional<double> cursor;
  xy::Tracker tracker;
  void display(xy::ChartStyle &settings, int slot, const QStringList &keys,
               const QMap<QString, xy::Series> &source) {
    times.clear();
    cursor.reset();
    setProperty("trackerTime", QVariant());
    curves.clear();
    extremes.clear();
    dragging = false;
    names = keys;
    // Normalize a mixed plot only in its display copies. Saved XY data,
    // including the acquisition times of parametric curves, stay untouched.
    QSet<QString> units;
    for (const auto &name : names) {
      const auto &series = source.constFind(name).value();
      if (series.timed())
        units.insert(series.timeUnit);
    }
    bool mixed = units.size() > 1;
    bool incompatible = mixed && std::any_of(units.cbegin(), units.cend(),
                                             [](const QString &u) {
                                               return !history::timeScale(u);
                                             });
    timeUnit = units.empty() ? QString()
               : mixed       ? QString("s")
                             : *units.cbegin();
    for (const auto &name : names) {
      auto s = source.constFind(name).value();
      if (mixed && !incompatible && s.timed() && s.timeUnit != timeUnit) {
        const double factor = history::timeScale(s.timeUnit);
        if (s.timeAxis) {
          for (auto &p : s.points)
            p.rx() *= factor;
          s.xLabel = s.xLabel.chopped(s.timeUnit.size()) + timeUnit;
        } else {
          for (auto &t : s.sampleTimes)
            t *= factor;
        }
        s.timeUnit = timeUnit;
      }
      if (curves.empty()) {
        auto first = s.points.constFirst();
        bounds[0] = {first.x(), first.x()};
        bounds[1] = {first.y(), first.y()};
        labels[0] = s.xLabel;
        labels[1] = s.yLabel;
      }
      if (labels[0] != s.xLabel)
        labels[0] = "X";
      if (labels[1] != s.yLabel)
        labels[1] = "Y";
      curves << s;
      extremes.append(xy::Extremes(s.points));
      if (!s.timeAxis && s.timed())
        times.insert(times.end(), s.sampleTimes.cbegin(), s.sampleTimes.cend());
      for (auto p : std::as_const(s.points)) {
        if (s.timeAxis)
          times.push_back(p.x());
        bounds[0].include(p.x());
        bounds[1].include(p.y());
      }
    }
    if (incompatible)
      times.clear();
    if (!times.empty()) {
      std::sort(times.begin(), times.end());
      times.erase(std::unique(times.begin(), times.end()), times.end());
    }
    caption->setText(
        (incompatible ? QString("时间单位无法换算，无法同步播放 · ")
                      : QString()) +
        QString("XYPlot-%1    ").arg(slot + 1) + names.join("  /  "));
    caption->setToolTip(Qt::convertFromPlainText(names.join("\n")));
    setProperty("curves", names);
    if (!names.empty())
      configure(settings);
  }
};
QDialog *popup(QWidget *parent, QString title) {
  auto d = new QDialog(parent);
  d->setAttribute(Qt::WA_DeleteOnClose);
  d->setWindowTitle(title);
  d->setWindowModality(Qt::WindowModal);
  auto l = new QFormLayout(d);
  l->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
  d->setMinimumWidth(345);
  return d;
}
template <class Fn> void finish(QDialog *d, QString prefix, Fn accept) {
  auto l = static_cast<QFormLayout *>(d->layout());
  auto hint = new QLabel;
  hint->setObjectName(prefix + "Error");
  hint->setStyleSheet("color:#ad341a");
  hint->setTextFormat(Qt::PlainText);
  l->addRow(hint);
  for (auto spin : d->findChildren<QSpinBox *>())
    QObject::connect(spin, &QSpinBox::valueChanged, hint, &QLabel::clear);
  for (auto field : d->findChildren<QLineEdit *>())
    QObject::connect(field, &QLineEdit::textChanged, hint, &QLabel::clear);
  for (auto table : d->findChildren<QTableWidget *>())
    QObject::connect(table, &QTableWidget::cellChanged, hint, &QLabel::clear);
  auto b =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  auto ok = b->button(QDialogButtonBox::Ok),
       cancel = b->button(QDialogButtonBox::Cancel);
  ok->setText("确定");
  cancel->setText("取消");
  ok->setObjectName(prefix + "Ok");
  cancel->setObjectName(prefix + "Cancel");
  l->addRow(b);
  QObject::connect(b, &QDialogButtonBox::accepted, d, [=] {
    auto why = accept();
    if (!why.isEmpty())
      hint->setText(why);
    else
      d->accept();
  });
  QObject::connect(b, &QDialogButtonBox::rejected, d, &QDialog::reject);
  d->open();
}
QString checkName(QString key, const QMap<QString, xy::Series> &data) {
  if (key.isEmpty())
    return "请输入名称";
  if (data.contains(key))
    return "名称已存在，请换一个名称";
  return {};
}
QString value(QTableWidget *t, int r, int c) {
  auto i = t->item(r, c);
  return i ? i->text() : QString();
}
} // namespace

CaeXYWorkspace::CaeXYWorkspace(MainWindow *w, QWidget *model)
    : QObject(w), host(w), modelView(model) {
  auto view = new XYChart;
  chart = view;
  chart->hide();
  auto layout = static_cast<QVBoxLayout *>(model->parentWidget()->layout());
  layout->addWidget(chart, 1);
  connect(view->back, &QPushButton::clicked, this,
          &CaeXYWorkspace::restoreView);
  auto tools = w->findChild<QMenu *>("toolsMenu");
  auto xy = tools->addMenu("XY 数据");
  xy->setObjectName("xyMenu");
  auto create = xy->addAction("创建…");
  create->setObjectName("xyCreateAction");
  connect(create, &QAction::triggered, this, [this] {
    auto d = popup(host, "创建 XY 数据");
    auto form = static_cast<QFormLayout *>(d->layout());
    auto radio = new QRadioButton("结果数据库历史输出");
    radio->setChecked(true);
    form->addRow("来源", radio);
    auto operations = new QRadioButton("对 XY 数据进行运算");
    operations->setObjectName("xyOperateSource");
    form->addRow("", operations);
    auto next = new QPushButton("继续…");
    next->setObjectName("xyContinue");
    auto cancel = new QPushButton("取消");
    form->addRow(next, cancel);
    connect(next, &QPushButton::clicked, d, [this, d, operations] {
      bool calc = operations->isChecked();
      d->accept();
      if (calc) {
        operate();
        return;
      }
      host->findChild<QAction *>("resultHistoryAction")->trigger();
    });
    connect(cancel, &QPushButton::clicked, d, &QDialog::reject);
    d->open();
  });
  auto manageAction = xy->addAction("管理器…");
  manageAction->setObjectName("xyManagerAction");
  connect(manageAction, &QAction::triggered, this, [this] { manage(); });
  plotMenu = xy->addMenu("绘制");
  plotMenu->setObjectName("xyPlotMenu");
  plotMenu->setEnabled(false);
  auto options = w->menuBar()->addMenu("选项");
  options->setObjectName("xyOptionsRoot");
  if (auto animation = w->findChild<QAction *>("animateOptions"))
    options->addAction(animation);
  if (auto contour = w->findChild<QAction *>("contourOptionsAction"))
    options->addAction(contour);
  if (auto symbols = w->findChild<QAction *>("symbolOptionsAction"))
    options->addAction(symbols);
  if (auto material = w->findChild<QAction *>("materialOptionsAction"))
    options->addAction(material);
  if (auto common = w->findChild<QAction *>("commonPlotOptions"))
    options->addAction(common);
  if (auto super = w->findChild<QAction *>("superimposeOptions"))
    options->addAction(super);
  auto xyOptions = options->addMenu("XY 选项");
  xyOptions->setObjectName("xyOptions");
  auto tool = [&](QString label, QString key, auto command) {
    auto action = xyOptions->addAction(label);
    action->setObjectName(key + "Action");
    action->setEnabled(false);
    connect(action, &QAction::triggered, this, command);
    auto button = new QToolButton;
    button->setDefaultAction(action);
    button->setToolButtonStyle(Qt::ToolButtonTextOnly);
    button->setObjectName(key + "Tool");
    auto row = static_cast<QHBoxLayout *>(view->layout());
    row->insertWidget(row->count() - 1, button);
    return action;
  };
  axisAction = tool("坐标轴…", "xyAxis", [this] { editAxis(0); });
  curveAction = tool("曲线…", "xyCurve", [this] { editCurve(); });
  view->editCurve = [this](QString name) { editCurve(name); };
  chartAction = tool("图表…", "xyChart", [this] { editChart(false); });
  legendAction = tool("图表图例…", "xyLegend", [this] { editChart(true); });
  view->edit = [this](int i) { editAxis(i); };
  view->editChart = [this](bool legend) { editChart(legend); };
  view->moved = [this](xy::Position pos) {
    if (optionsEditor)
      optionsEditor->close();
    styles[slot].legend.position = pos;
  };
  auto update = [this, xy, options](int tab) {
    bool visual = tab == 11 || tab == 12;
    xy->menuAction()->setVisible(visual);
    options->menuAction()->setVisible(visual);
    if (!visual) {
      restoreView();
      if (manager)
        manager->hide();
    }
  };
  connect(host->module_tabs_, &QTabBar::currentChanged, this, update);
  update(host->module_tabs_->currentIndex());
  connect(host, &MainWindow::modelAboutToChange, this,
          &CaeXYWorkspace::restoreView);
  connect(host->viewer_, &VtkViewer::viewportSourceChanging, this,
          &CaeXYWorkspace::restoreView);
}
QWidget *CaeXYWorkspace::attachPeer(QWidget *model) {
  auto view = new XYChart;

  view->setObjectName("xyPeerChart");
  view->back->setObjectName("xyPeerBack");
  view->back->hide();
  view->caption->setAttribute(Qt::WA_TransparentForMouseEvents);
  view->hide();
  static_cast<QVBoxLayout *>(model->parentWidget()->layout())
      ->addWidget(view, 1);
  return view;
}
void CaeXYWorkspace::editAxis(int index) {
  if (!plotting() || index < 0 || index > 1)
    return;
  if (optionsEditor)
    optionsEditor->close();
  auto view = static_cast<XYChart *>(chart);
  auto &settings = styles[slot];
  optionsEditor =
      new xy::AxisEditor(host, settings, view->bounds, view->labels, index,
                         [view, &settings] { view->configure(settings); });
  optionsEditor->show();
  optionsEditor->raise();
}
void CaeXYWorkspace::editChart(bool legend) {
  if (!plotting())
    return;
  if (optionsEditor)
    optionsEditor->close();
  auto view = static_cast<XYChart *>(chart);
  auto &settings = styles[slot];
  optionsEditor =
      new xy::ChartEditor(host, settings, slot, legend,
                          [view, &settings] { view->configure(settings); });
  optionsEditor->show();
  optionsEditor->raise();
}
void CaeXYWorkspace::editCurve(QString focus) {
  if (!plotting() || (!focus.isEmpty() && !plots.byView[slot].contains(focus)))
    return;
  if (optionsEditor)
    optionsEditor->close();
  auto view = static_cast<XYChart *>(chart);
  auto &settings = styles[slot];
  optionsEditor =
      new xy::CurveEditor(host, settings.appearance, plots.byView[slot], focus,
                          [view, &settings] { view->configure(settings); });
  optionsEditor->show();
  optionsEditor->raise();
}
void CaeXYWorkspace::editAutoColors() {
  if (optionsEditor)
    optionsEditor->close();
  optionsEditor = new xy::AutoColors(host, palette);
  optionsEditor->open();
}
QString CaeXYWorkspace::timelineUnit(int id) const {
  auto plot = id == slot ? chart : peers.value(id).plot;
  return plot ? static_cast<XYChart *>(plot)->timeUnit : QString();
}
const std::vector<double> &CaeXYWorkspace::timeline(int id) const {
  auto plot = id == slot ? chart : peers.value(id).plot;
  static const std::vector<double> empty;
  return plot && !plots.byView.value(id).isEmpty()
             ? static_cast<XYChart *>(plot)->times
             : empty;
}
void CaeXYWorkspace::track(int id, std::optional<double> time,
                           const xy::Tracker &style) {
  auto plot = static_cast<XYChart *>(id == slot ? chart : peers.value(id).plot);
  if (!plot || (!time && !plot->cursor))
    return;
  plot->cursor = time;
  plot->tracker = style;
  plot->setProperty("trackerTime", time ? QVariant(*time) : QVariant());
  plot->update();
}
void CaeXYWorkspace::renderPlots() {
  // A plotted, unsaved history belongs to the visible plots only.
  QSet<QString> visible;
  for (const auto &names : std::as_const(plots.byView))
    for (const auto &name : names)
      visible.insert(name);
  for (auto it = curves.begin(); it != curves.end();) {
    if (it->temporary && !visible.contains(it.key())) {
      for (auto &style : styles)
        style.appearance.remove(it.key());
      liveComplex.remove(it.key());
      it = curves.erase(it);
    } else
      ++it;
  }
  if (optionsEditor)
    optionsEditor->close();
  if (treeCurves != plots.byView[slot]) {
    treeCurves = plots.byView[slot];
    for (auto a : {axisAction, chartAction, legendAction, curveAction})
      a->setEnabled(plotting());
    QTimer::singleShot(0, this, [this] {
      if (!host->teardown_)
        host->refresh_results_navigation();
    });
  }
  auto render = [this](QWidget *view, QWidget *plot, int side,
                       const QStringList &names) {
    if (!plot || (names.empty() && plot->isHidden()))
      return;
    static_cast<XYChart *>(plot)->display(styles[side], side, names, curves);
    view->setVisible(names.empty());
    plot->setVisible(!names.empty());
  };
  render(modelView, chart, slot, plots.byView[slot]);
  for (auto it = peers.cbegin(); it != peers.cend(); ++it)
    render(it->model, it->plot, it.key(), plots.byView[it.key()]);
  if (host->xy_plots_changed_)
    host->xy_plots_changed_();
  if (host->refresh_viewport_titles_)
    host->refresh_viewport_titles_();
}
void CaeXYWorkspace::restoreView() {
  if (exchanging || plots.byView[slot].empty())
    return;
  plots.byView[slot].clear();
  renderPlots();
}
QString CaeXYWorkspace::nextName() const {
  int n = 1;
  while (curves.contains("XYData-" + QString::number(n)))
    ++n;
  return "XYData-" + QString::number(n);
}
void CaeXYWorkspace::fromTable(QTableWidget *grid) {
  QList<int> cols;
  for (int i = 0; i < grid->columnCount(); ++i) {
    int c = grid->horizontalHeader()->logicalIndex(i);
    if (!grid->isColumnHidden(c))
      cols << c;
  }
  if (cols.size() < 2)
    return;
  auto d = popup(grid, "从表格创建 XY 数据");
  auto form = static_cast<QFormLayout *>(d->layout());
  auto name = new QLineEdit(nextName());
  name->setObjectName("xyName");
  form->addRow("名称", name);
  auto spin = [&](QString id, QString label, int index) {
    auto s = new QSpinBox;
    s->setObjectName(id);
    s->setRange(1, cols.size());
    s->setValue(index);
    auto row = new QHBoxLayout;
    auto text = new QLabel;
    text->setMinimumWidth(150);
    row->addWidget(s);
    row->addWidget(text, 1);
    auto change = [=](int i) {
      text->setText(grid->horizontalHeaderItem(cols[i - 1])->text());
    };
    connect(s, &QSpinBox::valueChanged, text, change);
    change(index);
    form->addRow(label, row);
    return s;
  };
  auto x = spin("xyX", "X 值列号", 1), y = spin("xyY", "Y 值列号", 2);
  form->addRow(
      new QLabel("按表格从左至右的可见列编号。数据仅保留在本次会话。"));
  finish(d, "xyCreate", [=]() -> QString {
    auto key = name->text().trimmed();
    auto why = checkName(key, curves);
    if (!why.isEmpty())
      return why;
    int a = cols[x->value() - 1], b = cols[y->value() - 1];
    xy::Series s{grid->horizontalHeaderItem(a)->text(),
                 grid->horizontalHeaderItem(b)->text(),
                 {}};
    why = s.read(grid->rowCount(), a, b,
                 [=](int r, int c) { return value(grid, r, c); });
    if (!why.isEmpty())
      return why;
    curves.insert(key, s);
    sync({key});
    host->statusBar()->showMessage(
        QString("已创建 %1 · %2 点。可视化 → 工具 → XY 数据 → 绘制")
            .arg(key)
            .arg(s.points.size()),
        5500);
    return {};
  });
}
void CaeXYWorkspace::plot(QStringList names) {
  if (names.empty())
    return;
  for (const auto &n : names)
    if (!curves.contains(n))
      return;
  if (host->module_tabs_->currentIndex() != 12)
    host->module_tabs_->setCurrentIndex(11);
  if (host->module_tabs_->currentIndex() != 11 &&
      host->module_tabs_->currentIndex() != 12)
    return;
  auto &appearance = styles[slot].appearance;
  for (int i = 0; i < names.size(); ++i) {
    const auto &name = names[i];
    if (!appearance.contains(name)) {
      xy::Curve style;
      style.pattern = (i / palette.size()) % 5;
      style.symbol = curves.constFind(name)->points.size() <= 180;
      appearance.insert(name, style);
    }
    auto &s = appearance[name];
    if (s.autoLine)
      s.lineColor = palette[i % palette.size()];
    if (s.autoSymbol)
      s.symbolColor = palette[i % palette.size()];
  }
  plots.byView[slot] = std::move(names);
  renderPlots();
}
QStringList CaeXYWorkspace::selected() const {
  QStringList result;
  if (manager)
    for (auto item : list->selectedItems())
      result << item->text();
  return result;
}
void CaeXYWorkspace::sync(QStringList select) {
  updateOperands();
  host->refresh_results_navigation();
  plotMenu->clear();
  plotMenu->setEnabled(std::any_of(curves.cbegin(), curves.cend(),
                                   [](const auto &s) { return !s.temporary; }));
  if (manager)
    list->clear();
  for (auto it = curves.cbegin(); it != curves.cend(); ++it) {
    if (it->temporary)
      continue;
    auto name = it.key();
    auto action = plotMenu->addAction(QString(name).replace("&", "&&"));
    action->setData(name);
    connect(action, &QAction::triggered, this, [this, name] { plot({name}); });
    if (manager) {
      auto item = new QListWidgetItem(name, list);
      item->setToolTip(QString("%1 · %2 / %3 · %4 点")
                           .arg(name, it->yLabel, it->xLabel)
                           .arg(it->points.size()));
      item->setSelected(select.contains(name));
    }
  }
  plots.prune(curves);
  renderPlots();
}
void CaeXYWorkspace::manage(QString focus) {
  if (host->module_tabs_->currentIndex() != 12)
    host->module_tabs_->setCurrentIndex(11);
  if (host->module_tabs_->currentIndex() != 11 &&
      host->module_tabs_->currentIndex() != 12)
    return;
  if (!manager) {
    auto d = new QDialog(host, Qt::Tool);
    manager = d;
    d->setObjectName("xyManager");
    d->setWindowTitle("XY 数据管理器");
    auto body = new QVBoxLayout(d);
    body->addWidget(new QLabel("XY 数据管理器   ·   当前会话"));
    auto area = new QHBoxLayout;
    body->addLayout(area);
    list = new QListWidget;
    list->setObjectName("xyList");
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list->setMinimumWidth(176);
    area->addWidget(list);
    auto buttons = new QVBoxLayout;
    area->addLayout(buttons);
    auto button = [&](QString text, QString id, auto fn) {
      auto b = new QPushButton(text);
      b->setObjectName(id);
      b->setAutoDefault(false);
      buttons->addWidget(b);
      connect(b, &QPushButton::clicked, d, fn);
      return b;
    };
    button("创建…", "xyManagerCreate",
           [this] { host->findChild<QAction *>("xyCreateAction")->trigger(); });
    auto show = button("绘制", "xyPlot", [this] { plot(selected()); });
    auto modify =
        button("编辑…", "xyEdit", [this] { edit(selected().value(0)); });
    auto copy = button("复制…", "xyCopy",
                       [this] { duplicate(selected().value(0), false); });
    auto rename = button("重命名…", "xyRename",
                         [this] { duplicate(selected().value(0), true); });
    auto del = button("删除…", "xyDelete", [this] { remove(selected()); });
    buttons->addStretch();
    button("关闭", "xyClose", [d] { d->hide(); });
    auto detail = new QLabel;
    detail->setTextFormat(Qt::PlainText);
    detail->setWordWrap(true);
    body->addWidget(detail);
    auto update = [=] {
      auto keys = selected();
      for (auto b : {modify, copy, rename})
        b->setEnabled(keys.size() == 1);
      for (auto b : {show, del})
        b->setEnabled(!keys.empty());
      if (keys.size() == 1)
        detail->setText(list->selectedItems().first()->toolTip());
      else
        detail->setText(curves.isEmpty()
                            ? "请先在材料表中右键创建 XY 数据"
                            : QString("已选择 %1 条曲线").arg(keys.size()));
    };
    connect(list, &QListWidget::itemSelectionChanged, d, update);
    connect(list, &QListWidget::itemDoubleClicked, d,
            [this](QListWidgetItem *i) { plot({i->text()}); });
    sync(focus.isEmpty() ? plots.byView[slot] : QStringList{focus});
    update();
    d->resize(316, 300);
    d->move(host->mapToGlobal(QPoint(16, 127)));
  } else if (!focus.isEmpty() || !plots.byView[slot].empty()) {
    const auto selection =
        focus.isEmpty() ? plots.byView[slot] : QStringList{focus};
    for (int i = 0; i < list->count(); ++i)
      list->item(i)->setSelected(selection.contains(list->item(i)->text()));
  }
  manager->show();
  manager->raise();
}
void CaeXYWorkspace::edit(QString name) {
  if (!curves.contains(name))
    return;
  auto d = popup(manager, "编辑 XY 数据 · " + name);
  auto form = static_cast<QFormLayout *>(d->layout());
  auto table = new MaterialDataTable(2, nullptr);
  table->setObjectName("xyEditTable");
  auto s = curves.value(name);
  table->setHorizontalHeaderLabels({"X · " + s.xLabel, "Y · " + s.yLabel});
  table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  table->setRowCount(s.points.size());
  for (int i = 0; i < s.points.size(); ++i) {
    table->setItem(i, 0,
                   new QTableWidgetItem(formatMaterialNumber(s.points[i].x())));
    table->setItem(i, 1,
                   new QTableWidgetItem(formatMaterialNumber(s.points[i].y())));
  }
  form->addRow(table);
  if (!s.sampleTimes.empty())
    form->addRow(new QLabel("修改坐标后将解除与原始时间的关联。"));
  finish(d, "xyEdit", [=]() -> QString {
    auto data = s;
    auto why = data.read(table->rowCount(), 0, 1,
                         [=](int r, int c) { return value(table, r, c); });
    if (!why.isEmpty())
      return why;
    curves.insert(name, data);
    sync({name});
    return {};
  });
}
void CaeXYWorkspace::duplicate(QString name, bool rename) {
  if (!curves.contains(name))
    return;
  auto d = popup(manager, rename ? "重命名 XY 数据" : "复制 XY 数据");
  auto form = static_cast<QFormLayout *>(d->layout());
  auto text = new QLineEdit(rename ? name : nextName());
  text->setObjectName("xyNewName");
  text->selectAll();
  form->addRow("新名称", text);
  finish(d, "xyName", [=]() -> QString {
    auto key = text->text().trimmed();
    if (rename && key == name)
      return {};
    auto why = checkName(key, curves);
    if (!why.isEmpty())
      return why;
    curves.insert(key, curves.value(name));
    if (rename) {
      curves.remove(name);
      plots.rename(name, key);
      for (auto &style : styles)
        if (style.appearance.contains(name))
          style.appearance.insert(key, style.appearance.take(name));
    }
    sync({key});
    return {};
  });
}
void CaeXYWorkspace::remove(QStringList names) {
  if (names.empty())
    return;
  auto d = popup(manager, "删除 XY 数据");
  auto note = new QLabel("从当前会话中删除以下数据？\n" + names.join("\n"));
  note->setTextFormat(Qt::PlainText);
  static_cast<QFormLayout *>(d->layout())->addRow(note);
  finish(d, "xyDelete", [=]() -> QString {
    for (auto name : names) {
      curves.remove(name);
      for (auto &style : styles)
        style.appearance.remove(name);
    }
    sync({});
    return {};
  });
}
} // namespace gmp
#endif
