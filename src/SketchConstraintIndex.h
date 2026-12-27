#pragma once

#include <QRectF>
#include <algorithm>
#include <vector>

namespace gmp::auto_constraints::detail {
// A balanced bounds tree for contact boxes, directions and radii. Bounds
// are closed even for points and axis-aligned segments (empty to QRectF).
class CandidateIndex {
  struct Node {
    double left, top, right, bottom;
    int first, last; // representative entity and maximum selection index
    int a = -1, b = -1;
    bool connected = true;
  };
  std::vector<Node> tree;
  int root = -1;
  int build(int begin, int end) {
    if (end - begin == 1)
      return begin;
    Node parent = tree[begin];
    for (int i = begin + 1; i < end; ++i) {
      const auto &n = tree[i];
      parent.left = std::min(parent.left, n.left);
      parent.right = std::max(parent.right, n.right);
      parent.top = std::min(parent.top, n.top);
      parent.bottom = std::max(parent.bottom, n.bottom);
      parent.last = std::max(parent.last, n.last);
    }
    const bool byX = parent.right - parent.left >= parent.bottom - parent.top;
    const int mid = begin + (end - begin) / 2;
    std::nth_element(tree.begin() + begin, tree.begin() + mid,
                     tree.begin() + end, [byX](const Node &x, const Node &y) {
                       return byX ? x.left + x.right < y.left + y.right
                                  : x.top + x.bottom < y.top + y.bottom;
                     });
    parent.a = build(begin, mid);
    parent.b = build(mid, end);
    parent.connected = false;
    tree.push_back(parent);
    return int(tree.size()) - 1;
  }

public:
  void add(const QRectF &r, int i) {
    tree.push_back({r.left(), r.top(), r.right(), r.bottom(), i, i});
  }
  void build() {
    if (!tree.empty()) {
      tree.reserve(2 * tree.size());
      root = build(0, int(tree.size()));
    }
  }

  template <class Same>
  void collect(const QRectF &r, double eps, int i, std::vector<int> &out,
               Same same) {
    auto visit = [&](auto &recurse, int id) -> void {
      auto &n = tree[id];
      if (n.last <= i || r.left() > n.right + eps || n.left > r.right() + eps ||
          r.top() > n.bottom + eps || n.top > r.bottom() + eps ||
          (n.connected && same(i, n.first)))
        return;
      if (n.a < 0) {
        out.push_back(n.first);
        return;
      }
      recurse(recurse, n.a);
      recurse(recurse, n.b);
      // Components only merge during one inference pass. Once a whole
      // subtree is connected, we can prune it with one membership check.
      if (!n.connected && tree[n.a].connected && tree[n.b].connected)
        n.connected = same(tree[n.a].first, tree[n.b].first);
    };
    if (root >= 0)
      visit(visit, root);
  }
};
} // namespace gmp::auto_constraints::detail
