#pragma once
#include "InpProperties.h"
#include <algorithm>

namespace gmp {
// Restrict editing to cards that the material importer can round-trip.
// Never pass an unrelated keyword through the permissive full-deck reader.
struct PlasticKeywords {
  static bool managed(const QVariantMap &b) {
    return b.contains("keyword_base") ||
           b.value("plastic_static_recovery").toBool() ||
           b.value("rate_dependent").toMap().value("type") == "CHABOCHE";
  }
  static QString card(const QString &block) {
    return block.trimmed()
        .section('\n', 0, 0)
        .section(',', 0, 0)
        .toUpper()
        .remove(' ');
  }
  static QStringList split(const QString &text) {
    QStringList result;
    for (const auto &line : text.split('\n', Qt::SkipEmptyParts)) {
      if (line.startsWith('*'))
        result << line;
      else if (!result.empty())
        result.last() += "\n" + line;
    }
    return result;
  }
  static QStringList blocks(const QVariantMap &b) {
    auto t = PlasticTable::fromBehavior(b);
    auto lines = t.keywords();
    if (lines.empty() || t.cyclic())
      return {};
    if (b.contains("cyclic_hardening")) {
      const auto law =
          PlasticTable::fromBehavior(b.value("cyclic_hardening").toMap());
      const auto extra = law.keywords();
      if (!law.cyclic() || (law.rate && !t.rateLaw.empty()) || !t.combined() ||
          extra.empty())
        return {};
      lines << extra;
    }
    return split(lines.join("\n"));
  }
  static QStringList base(const QVariantMap &b) {
    return b.contains("keyword_base")
               ? split(b.value("keyword_base").toString())
               : blocks(b);
  }
  static QString parse(const QStringList &draft, const QVariantMap &before,
                       QVariantMap &after) {
    if (draft.isEmpty())
      return "请保留塑性定义";
    for (const auto &block : draft) {
      if (!QStringList{"*PLASTIC", "*RATEDEPENDENT", "*CYCLICHARDENING"}
               .contains(card(block)))
        return "仅支持 PLASTIC、RATE DEPENDENT 和 CYCLIC HARDENING，每块一张卡";
      for (const auto &line : block.trimmed().split('\n').mid(1))
        if (line.trimmed().startsWith('*'))
          return "请用下方插入增加独立的关键字块";
    }
    // Already normalized to Pa. The synthetic elastic context is discarded.
    const QByteArray context = "*Material,name=Draft\n*Elastic\n1,0.3\n";
    auto src = InpProperties::read(context + draft.join("\n").toUtf8());
    if (!src.available()) {
      int offset = context.count('\n');
      for (int i = 0; i < draft.size(); ++i) {
        int count = draft[i].count('\n') + 1;
        if (src.firstErrorLine > offset &&
            src.firstErrorLine <= offset + count) {
          auto range = QString::number(src.firstErrorLine - offset);
          int last = qMin(src.lastErrorLine, offset + count);
          if (last > src.firstErrorLine)
            range += "～" + QString::number(last - offset);
          return QString("第 %1 块第 %2 行 · ").arg(i + 1).arg(range) +
                 src.errorReason;
        }
        offset += count;
      }
      return src.errorReason;
    }
    auto b = src.materials.value("DRAFT")
                 .parameters("Pa", "kg/m³")
                 .value("cae_behavior")
                 .toMap();
    auto current = blocks(b);
    if (b.value("kind").toInt() != 2 || current.size() != draft.size())
      return "关键字无法完整回读";
    const auto initial = base(before);
    // Generated blocks may be edited but not deleted or replaced by another
    // type.
    auto remaining = current;
    for (const auto &original : initial) {
      auto it = std::find_if(
          remaining.begin(), remaining.end(),
          [&](const QString &s) { return card(s) == card(original); });
      if (it == remaining.end())
        return "不能删除模型生成的关键字";
      remaining.erase(it);
    }
    if (current != initial)
      b["keyword_base"] = initial.join("\n");
    for (auto it = before.cbegin(); it != before.cend(); ++it)
      if (!it.key().startsWith("plastic_") &&
          !QStringList{"data", "kind", "keyword_base", "rate_dependent",
                       "cyclic_hardening"}
               .contains(it.key()))
        b.insert(it.key(), it.value());
    after = b;
    return {};
  }
};
} // namespace gmp
