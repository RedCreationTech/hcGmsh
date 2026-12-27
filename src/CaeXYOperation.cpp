#include "CaeXYOperation.h"
#include "CaeXYProcessing.h"
#include <QRegularExpression>
#include <cmath>
#include <numeric>
#include <vector>

namespace gmp::xy {
namespace {
using Unary = double (*)(double);
const QMap<QString, Unary> functions{
    {"abs", std::abs},
    {"sqrt", std::sqrt},
    {"exp", std::exp},
    {"log", std::log},
    {"log10", std::log10},
    {"cos", std::cos},
    {"sin", std::sin},
    {"tan", std::tan},
    {"acos", std::acos},
    {"asin", std::asin},
    {"atan", std::atan},
    {"sinh", std::sinh},
    {"cosh", std::cosh},
    {"tanh", std::tanh},
    {"degreeToRadian", [](double x) { return x * std::acos(-1.) / 180.; }},
    {"radianToDegree", [](double x) { return x * 180. / std::acos(-1.); }}};
const QStringList unary{"currentAvg", "currentMax",    "currentMin",
                        "currentRng", "differentiate", "integrate",
                        "normalize",  "swap"};
const QStringList multiple{"append", "avg",  "maxEnvelope", "minEnvelope",
                           "rng",    "srss", "sum"};
[[noreturn]] void fail(QString msg) { throw msg; }
double checked(double x) {
  if (!std::isfinite(x))
    fail("运算结果无效，请检查定义域或数值范围");
  return x;
}
struct Value {
  Series data;
  double scalar = 0;
  Value(double x) : scalar(checked(x)) {}
  Value(Series s) : data(std::move(s)) {}
  bool number() const { return data.points.empty(); }
};
bool increasing(const Series &s) {
  for (int i = 1; i < s.points.size(); ++i)
    if (s.points[i].x() <= s.points[i - 1].x())
      return false;
  return true;
}
Series transform(QString op, const Series &s) {
  Series out = s;
  const auto &points = s.points;
  int n = points.size();
  if (op == "swap") {
    if (s.timeAxis)
      for (auto p : points)
        out.sampleTimes << p.x();
    out.timeAxis = false;
    std::swap(out.xLabel, out.yLabel);
    for (auto &p : out.points)
      p = {p.y(), p.x()};
    return out;
  }
  if (op == "differentiate" && (n < 3 || !increasing(s)))
    fail("微分要求至少三个横坐标严格递增的点");
  out.yLabel = op + "(" + s.yLabel + ")";
  double norm = 0, area = 0, mean = 0, lo = points[0].y(), hi = lo;
  if (op == "normalize") {
    for (auto p : points)
      norm = std::hypot(norm, p.y());
    if (!norm || !std::isfinite(norm))
      fail("无法归一化，请检查曲线范数");
  }
  for (int i = 0; i < n; ++i) {
    auto p = points[i];
    double y = p.y();
    if (op == "differentiate") {
      auto j = std::clamp(i, 1, n - 2);
      auto a = points[j - 1], b = points[j], c = points[j + 1];
      double first = (b.y() - a.y()) / (b.x() - a.x()),
             second = (c.y() - b.y()) / (c.x() - b.x());
      y = first + (second - first) * ((p.x() - a.x()) + (p.x() - b.x())) /
                      (c.x() - a.x());
    } else if (op == "integrate") {
      if (i)
        area +=
            (p.x() - points[i - 1].x()) * (.5 * p.y() + .5 * points[i - 1].y());
      y = area;
    } else if (op == "normalize")
      y /= norm;
    else if (op == "currentAvg") {
      mean += (y - mean) / (i + 1);
      y = mean;
    } else {
      lo = std::min(lo, y);
      hi = std::max(hi, y);
      y = op == "currentMax" ? hi : op == "currentMin" ? lo : hi - lo;
    }
    out.points[i].setY(checked(y));
  }
  return out;
}

// Pair equal grids row by row (including cyclic curves). Interpolate only
// when two grids actually differ, without mutating either input.
struct Sampler {
  const Value &value;
  int right = 0;
  double sample(int row, double x, bool same) {
    if (value.number())
      return value.scalar;
    const auto &pts = value.data.points;
    if (same)
      return pts[row].y();
    while (right < pts.size() && pts[right].x() < x)
      ++right;
    if (right == pts.size())
      return pts.last().y();
    if (!right || pts[right].x() == x)
      return pts[right].y();
    auto a = pts[right - 1], b = pts[right];
    auto t = (x - a.x()) / (b.x() - a.x());
    return checked((1 - t) * a.y() + t * b.y());
  }
};
double reduce(const QString &op, const std::vector<double> &v) {
  double a = v[0], b = v[1];
  if (op == "+")
    return a + b;
  if (op == "-")
    return a - b;
  if (op == "*")
    return a * b;
  if (op == "/") {
    if (b == 0)
      fail("除数为零");
    return a / b;
  }
  if (op == "power")
    return std::pow(a, b);
  if (op == "srss" || op == "vectorMagnitude") {
    double norm = 0;
    for (double x : v)
      norm = std::hypot(norm, x);
    return norm;
  }
  if (op == "sum" || op == "avg") {
    double total = std::accumulate(v.begin(), v.end(), 0.);
    return op == "avg" ? total / v.size() : total;
  }
  auto range = std::minmax_element(v.begin(), v.end());
  return op == "minEnvelope"   ? *range.first
         : op == "maxEnvelope" ? *range.second
                               : *range.second - *range.first;
}
Value applyOp(const QString &op, const QList<Value> &args) {
  const auto count = args.size();
  if (!count)
    fail("请选择运算对象");
  const auto &a = args.first();
  if (auto f = functions.value(op)) {
    if (count != 1)
      fail(op + " 需要一个参数");
    if (a.number())
      return f(a.scalar);
    auto out = a.data;
    for (auto &p : out.points)
      p.setY(checked(f(p.y())));
    out.yLabel = op + "(" + out.yLabel + ")";
    return out;
  }
  if (unary.contains(op)) {
    if (count != 1 || a.number())
      fail(op + " 需要一条曲线");
    return transform(op, a.data);
  }
  bool many = multiple.contains(op);
  bool combine = op == "combine";
  bool vector = op == "vectorMagnitude";
  if (!many && !combine && !vector && op != "power" && op != "+" && op != "-" &&
      op != "*" && op != "/")
    fail("未知运算符 " + op);
  if (many ? count < 2 : count != (vector ? 3 : 2))
    fail(op + " 参数数量不正确");
  const Series *base = nullptr;
  std::vector<Sampler> columns;
  bool same = true;
  for (const auto &v : args) {
    columns.push_back({v});
    if (v.number()) {
      if (combine || vector || op == "append" || op == "avg" || op == "srss")
        fail(op + " 需要曲线作为参数");
      continue;
    }
    const auto &s = v.data;
    if (!base) {
      base = &s;
      continue;
    }
    if (op != "append" && base->timeAxis && s.timeAxis &&
        base->xLabel != s.xLabel)
      fail("曲线时间基准或单位不一致");
    if (s.points.size() != base->points.size() ||
        !std::equal(s.points.cbegin(), s.points.cend(), base->points.cbegin(),
                    [](auto p, auto q) { return p.x() == q.x(); }))
      same = false;
  }
  if (op == "append") {
    Series out;
    out.timeUnit = base->timeUnit;
    out.xLabel = base->xLabel;
    out.yLabel = base->yLabel;
    bool time = true;
    for (const auto &v : args) {
      out.points += v.data.points;
      time = time && v.data.timeAxis && v.data.xLabel == out.xLabel;
      if (v.data.yLabel != out.yLabel)
        out.yLabel = "Y";
      if (v.data.xLabel != out.xLabel)
        out.xLabel = "X";
    }
    out.timeAxis = time && increasing(out);
    return out;
  }
  std::vector<double> values(count);
  if (!base) {
    for (int i = 0; i < count; ++i)
      values[i] = args[i].scalar;
    return reduce(op, values);
  }
  Series out;
  std::vector<double> grid;
  bool timed = base->timeAxis;
  for (const auto &v : args) {
    if (v.number())
      continue;
    timed = timed && v.data.timeAxis;
    if (!same) {
      if (!increasing(v.data))
        fail("不同采样网格需要严格递增的横坐标，无法消除回折歧义");
      for (auto p : v.data.points)
        grid.push_back(p.x());
    }
  }
  if (!same) {
    std::sort(grid.begin(), grid.end());
    grid.erase(std::unique(grid.begin(), grid.end()), grid.end());
  }
  out.xLabel = combine ? a.data.yLabel : base->xLabel;
  out.yLabel =
      combine ? args[1].data.yLabel
              : (count == 2 && (a.number() || args[1].number()) ? base->yLabel
                                                                : op + "(Y)");
  out.timeUnit = base->timeUnit;
  out.timeAxis = timed && !combine;
  if (same && !base->sampleTimes.isEmpty()) {
    out.sampleTimes = base->sampleTimes;
    for (const auto &v : args)
      if (!v.number() && (v.data.sampleTimes != base->sampleTimes ||
                          v.data.timeUnit != base->timeUnit))
        out.sampleTimes.clear();
  }
  const int n = same ? base->points.size() : grid.size();
  out.points.reserve(n);
  for (int i = 0; i < n; ++i) {
    double x = same ? base->points.at(i).x() : grid[i];
    for (int j = 0; j < count; ++j)
      values[j] = columns[j].sample(i, x, same);
    if (combine) {
      if (timed)
        out.sampleTimes << x;
      out.points << QPointF(values[0], values[1]);
    } else
      out.points << QPointF(x, checked(reduce(op, values)));
  }
  return out;
}

// Accept only quoted repository keys, numeric literals and the listed
// operators. Do not pass expressions to a language runtime.
class Parser {
  const QString &text;
  const QMap<QString, Series> &repo;
  int pos = 0;
  QChar peek() {
    while (pos < text.size() && text[pos].isSpace())
      ++pos;
    return pos < text.size() ? text[pos] : QChar();
  }
  bool take(QChar c) {
    if (peek() != c)
      return false;
    ++pos;
    return true;
  }
  Value expression(int depth, int minPriority = 0) {
    if (depth > 64)
      fail("表达式嵌套过深");
    auto left = primary(depth);
    while (true) {
      auto c = peek();
      int priority = c == '+' || c == '-' ? 1 : c == '*' || c == '/' ? 2 : -1;
      if (priority < minPriority)
        break;
      ++pos;
      left = applyOp(QString(c), {left, expression(depth + 1, priority + 1)});
    }
    return left;
  }
  QString identifier() {
    if (!peek().isLetter())
      return {};
    int start = pos;
    while (pos < text.size() &&
           (text[pos].isLetterOrNumber() || text[pos] == '_'))
      ++pos;
    return text.mid(start, pos - start);
  }
  Value processing(const QString &op, int depth) {
    const auto keys = filterArguments().contains(op)
                          ? filterArguments().value(op)
                          : processingArguments().value(op);
    auto v = expression(depth + 1);
    if (v.number())
      fail(op + " 的第一个参数需要 XY 数据");
    QVariantMap options;
    bool named = false;
    while (take(',')) {
      const int start = pos;
      QString key = identifier();
      if (!key.isEmpty() && take('=')) {
        named = true;
        if (!keys.contains(key) || options.contains(key))
          fail("参数未知或重复 " + key);
      } else {
        if (named || options.size() >= keys.size())
          fail("请检查参数数量和命名顺序");
        key = keys[options.size()];
        pos = start;
      }
      if (key == "component" || key == "typeOfFit" || key == "interpolation" ||
          key == "startCondition" || key == "endCondition" ||
          key == "backwardPass") {
        options.insert(key, identifier());
      } else {
        auto value = expression(depth + 1);
        if (!value.number())
          fail(key + " 必须是数值");
        options.insert(key, value.scalar);
      }
    }
    if (!take(')'))
      fail("请检查曲线运算的参数、逗号和右括号");
    return process(op, v.data, options);
  }
  Value primary(int depth) {
    if (take('-'))
      return applyOp("*", {-1., expression(depth + 1, 3)});
    if (take('+'))
      return expression(depth + 1, 3);
    if (take('(')) {
      auto value = expression(depth + 1);
      if (!take(')'))
        fail("缺少右括号");
      return value;
    }
    if (take('"')) {
      QString key;
      while (pos < text.size()) {
        auto c = text[pos++];
        if (c == '"') {
          auto it = repo.constFind(key);
          if (it == repo.cend() || it->temporary || it->points.empty())
            fail("找不到已保存的 XY 数据 " + key);
          return it.value();
        }
        if (c == '\\' && pos < text.size())
          c = text[pos++];
        key += c;
      }
      fail("名称缺少结束引号");
    }
    if (peek().isLetter()) {
      auto op = identifier();
      if (!take('('))
        fail("数据名称须加双引号，函数名后须加括号");
      if (processingArguments().contains(op) || filterArguments().contains(op))
        return processing(op, depth);
      QList<Value> args;
      if (!take(')')) {
        do {
          args << expression(depth + 1);
        } while (take(','));
        if (!take(')'))
          fail("请检查逗号和右括号");
      }
      return applyOp(op, args);
    }
    static const QRegularExpression literal(
        R"((?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?)");
    auto m = literal.match(text, pos, QRegularExpression::NormalMatch,
                           QRegularExpression::AnchorAtOffsetMatchOption);
    if (!m.hasMatch())
      fail(QString("请检查第 %1 个字符处的表达式").arg(pos + 1));
    pos = m.capturedEnd();
    bool ok;
    double v = m.captured().toDouble(&ok);
    if (!ok)
      fail("数值超出范围");
    return v;
  }

public:
  Parser(const QString &t, const QMap<QString, Series> &r) : text(t), repo(r) {}
  Series result() {
    auto v = expression(0);
    if (peek() != QChar() || pos != text.size())
      fail(QString("第 %1 个字符处有多余内容").arg(pos + 1));
    if (v.number())
      fail("表达式必须产生 XY 数据");
    return v.data;
  }
};
} // namespace
QStringList saveOperators(int count) {
  if (count == 1)
    return unary + functions.keys() + QStringList{"fit",
                                                  "interpolate",
                                                  "linearize(X, CONSTANT)",
                                                  "linearize(X, LINEAR)",
                                                  "smooth",
                                                  "smooth2"};
  auto names = multiple;
  if (count == 2)
    names << "combine" << "power";
  if (count == 3)
    names << "vectorMagnitude";
  names.sort();
  return names;
}
QStringList operators() {
  QStringList result;
  for (auto name : unary)
    result << name + "(X)";
  for (auto name : functions.keys())
    result << name + "(A)";
  for (auto name : multiple)
    result << name + (name == "avg" || name == "append" || name == "srss"
                          ? "(X,X,...)"
                          : "(A,A,...)");
  result << "combine(X,X)" << "power(A,A)" << "vectorMagnitude(X,X,X)";
  result << "fit(X)" << "interpolate(X)" << "linearize(X, CONSTANT)"
         << "linearize(X, LINEAR)" << "smooth(X, I)" << "smooth2(X, F)"
         << "truncate(X,F)";
  for (const auto &key : filterArguments().keys())
    result << key + (key.startsWith("chebyshev") ? "(X,F,F)"
                     : key == "decimateFilter"   ? "(X,I)"
                                                 : "(X,F)");
  result.sort();
  return QStringList{"+", "-", "*", "/", "1/"} + result;
}
QString quoteName(QString key) {
  key.replace("\\", "\\\\").replace("\"", "\\\"");
  return "\"" + key + "\"";
}
QString evaluate(const QString &text, const QMap<QString, Series> &data,
                 Series &result) {
  try {
    auto value = Parser(text, data).result();
    result = std::move(value);
    return {};
  } catch (const QString &message) {
    return message;
  }
}
} // namespace gmp::xy
