// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "optimizer.h"
#include "linearoptimizer.h"
#include "shuffle.h"

#include <QHash>

#include <algorithm>
#include <array>
#include <chrono>
#include <climits>
#include <limits>
#include <map>
#include <tuple>
#include <optional>
#include <random>
#include <thread>

namespace KutList
{

namespace
{

enum class Fit {
    BestArea,
    BestShortSide,
    BestLongSide,
};
constexpr std::array<Fit, 3> kFits = {Fit::BestArea, Fit::BestShortSide, Fit::BestLongSide};

enum class Split {
    ShorterLeftover,
    LongerLeftover,
    MinimizeArea,
    MaximizeArea,
};
constexpr std::array<Split, 4> kSplits = {Split::ShorterLeftover, Split::LongerLeftover, Split::MinimizeArea, Split::MaximizeArea};

enum class SortKey {
    Area,
    LongestSide,
    Perimeter,
    Length,
    Width,
};
constexpr std::array<SortKey, 5> kSortKeys = {SortKey::Area, SortKey::LongestSide, SortKey::Perimeter, SortKey::Length, SortKey::Width};

/// One part instance to place, in cut size.
struct Item {
    int partIndex = -1;
    int instance = 0;
    Length l = 0;
    Length w = 0;
    Grain grain = Grain::None;
};

/// Node of the guillotine cut tree. A node is either a free leaf, a part
/// leaf (placement >= 0) or an inner node that was cut into two children.
struct Node {
    Rect r;
    int depth = 0;
    int cut = 0; ///< 0 = none, 1 = horizontal (constant y), 2 = vertical (constant x)
    Length pos = 0;
    std::array<int, 2> child = {-1, -1};
    int placement = -1;
    bool rough = false; ///< the cut of this node is a pre-cut with the hand saw

    bool isFreeLeaf() const
    {
        return cut == 0 && placement < 0;
    }
};

struct PackedSheet {
    int stockPos = -1; ///< index into Group::stock
    std::vector<Node> nodes;
    std::vector<Placement> placements;
};

struct Group {
    std::vector<Item> items;
    std::vector<int> stock; ///< indices into Project::sheets
};

struct RunConfig {
    std::vector<int> order; ///< indices into Group::items
    Fit fit = Fit::BestArea;
    Split split = Split::ShorterLeftover;
    int singleStock = -1; ///< position in Group::stock, or -1
    /// When a part goes into an area larger than the table saw limit, first
    /// split off a panel as large as the table saw can take (few rough cuts),
    /// instead of cutting the part out of the large area directly.
    bool panels = false;
    /// Split every new sheet into table saw panels before packing (0 = off).
    /// Bits: 1 = vertical cut first, 2 = panels turned, 4 = equal panel sizes.
    int presplit = 0;
    /// Adaptive panels: fill a table saw panel with parts first, then cut it
    /// off the sheet at the size the parts actually need.
    bool adaptive = false;
    /// Lowest cost only: how many sheets of each size to take before others are
    /// tried, by position in Group::stock. Empty = always the smallest sheet.
    /// Whether a mix of sizes is cheap only shows once all parts are placed, so
    /// the search varies these numbers.
    std::vector<int> wanted = {};
    /// Lowest cost only: never take more sheets than this, by position in
    /// Group::stock, even if parts are left over. Empty = the stock quantities.
    std::vector<int> limit = {};
};

using Score = std::array<qint64, 8>;
using Search = std::array<qint64, 5>;

struct RunResult {
    std::vector<PackedSheet> sheets;
    std::vector<int> unplaced; ///< indices into Group::items
    Score score{};
    /// Guides the improvement search: like the score, but prefers layouts
    /// whose emptiest sheet holds little, as that sheet may be saved by a
    /// small change. The result is still chosen by the score.
    Search search{};
};

void buildCuts(const Project &project, const StockSheet &st, PackedSheet &s, SheetLayout &layout);
int countFenceChanges(const std::vector<Cut> &cuts);

class Packer
{
public:
    Packer(const Project &project, const Group &group)
        : m_project(project)
        , m_group(group)
    {
    }

    /// Number of sheets that a run may take, by position in Group::stock.
    std::vector<int> available(const RunConfig &cfg) const
    {
        std::vector<int> n(m_group.stock.size());
        for (size_t i = 0; i < n.size(); ++i) {
            const int q = m_project.sheets[m_group.stock[i]].quantity;
            n[i] = q <= 0 ? INT_MAX : q;
            if (!cfg.limit.empty()) {
                n[i] = std::min(n[i], cfg.limit[i]);
            }
        }
        return n;
    }

    /// Total price of the sheets in hundredths of the currency.
    qint64 cost(const RunResult &res) const
    {
        qint64 sum = 0;
        for (const PackedSheet &s : res.sheets) {
            sum += qRound64(m_project.sheets[m_group.stock[s.stockPos]].price * 100.0);
        }
        return sum;
    }

    RunResult run(const RunConfig &cfg) const
    {
        if (cfg.adaptive && m_project.preCut.enabled) {
            return runAdaptive(cfg);
        }
        RunResult res;
        std::vector<int> remaining = available(cfg);

        for (int idx : cfg.order) {
            const Item &item = m_group.items[idx];
            Candidate best;
            for (size_t s = 0; s < res.sheets.size(); ++s) {
                findInSheet(res.sheets[s], int(s), item, cfg.fit, best);
            }
            if (best.sheet < 0) {
                const int stockPos = chooseStock(item, remaining, cfg, res);
                if (stockPos < 0) {
                    res.unplaced.push_back(idx);
                    continue;
                }
                --remaining[stockPos];
                res.sheets.push_back(newSheet(stockPos));
                if (cfg.presplit > 0 && m_project.preCut.enabled) {
                    presplit(res.sheets.back(), 0, cfg.presplit - 1);
                    findInSheet(res.sheets.back(), int(res.sheets.size()) - 1, item, cfg.fit, best);
                    if (best.sheet < 0) {
                        // The part is larger than a panel: keep this sheet whole.
                        res.sheets.back() = newSheet(stockPos);
                    }
                }
                if (best.sheet < 0) {
                    findInSheet(res.sheets.back(), int(res.sheets.size()) - 1, item, cfg.fit, best);
                }
                Q_ASSERT(best.sheet >= 0);
                if (best.sheet < 0) {
                    res.unplaced.push_back(idx);
                    continue;
                }
            }
            int node = best.node;
            if (cfg.panels) {
                node = carvePanel(res.sheets[best.sheet], node, item, best.rotated);
            }
            place(res.sheets[best.sheet], node, item, best.rotated, cfg.split);
        }
        for (PackedSheet &s : res.sheets) {
            pruneEmptyRoughCuts(s);
        }
        res.score = score(res);
        res.search = search(res);
        return res;
    }

    /// True if the item fits on the table saw in some allowed orientation.
    bool fitsTableSaw(const Item &item) const
    {
        return m_project.preCut.fits(item.l, item.w);
    }

    /// Packing with adaptive panels. Each part first goes into the leftover
    /// of an existing panel. If there is none, a new panel is made: a trial
    /// packing fills a panel of the largest size the table saw takes with this
    /// and the following parts, the panel is shrunk to the area the parts
    /// use, and only then cut off the sheet with rough cuts. So the rough cuts
    /// follow the parts, and few panels hold many parts.
    RunResult runAdaptive(const RunConfig &cfg) const
    {
        RunResult res;
        std::vector<int> remaining = available(cfg);
        std::vector<char> done(m_group.items.size(), 0);

        for (size_t k = 0; k < cfg.order.size(); ++k) {
            const int idx = cfg.order[k];
            if (done[idx]) {
                continue;
            }
            const Item &item = m_group.items[idx];
            const bool oversized = !fitsTableSaw(item);
            Candidate best;
            // 1. Leftover space in an existing panel (or anywhere for an oversized part).
            for (size_t s = 0; s < res.sheets.size(); ++s) {
                findInSheet(res.sheets[s], int(s), item, cfg.fit, best, oversized ? Leaves::All : Leaves::Fine);
            }
            if (best.sheet >= 0) {
                place(res.sheets[best.sheet], best.node, item, best.rotated, cfg.split);
                done[idx] = 1;
                continue;
            }
            // 2. A large area of an existing sheet, else a new sheet.
            for (size_t s = 0; s < res.sheets.size(); ++s) {
                findInSheet(res.sheets[s], int(s), item, Fit::BestArea, best, Leaves::Rough);
            }
            if (best.sheet < 0) {
                const int stockPos = chooseStock(item, remaining, cfg, res);
                if (stockPos < 0) {
                    res.unplaced.push_back(idx);
                    done[idx] = 1;
                    continue;
                }
                --remaining[stockPos];
                res.sheets.push_back(newSheet(stockPos));
                findInSheet(res.sheets.back(), int(res.sheets.size()) - 1, item, Fit::BestArea, best);
                if (best.sheet < 0) {
                    res.unplaced.push_back(idx);
                    done[idx] = 1;
                    continue;
                }
            }
            PackedSheet &sheet = res.sheets[best.sheet];
            if (oversized || !isRough(sheet.nodes[best.node].r)) {
                place(sheet, best.node, item, best.rotated, cfg.split);
                done[idx] = 1;
                continue;
            }
            buildPanel(sheet, best.node, cfg, k, done);
        }
        for (PackedSheet &s : res.sheets) {
            pruneEmptyRoughCuts(s);
        }
        res.score = score(res);
        res.search = search(res);
        return res;
    }

    /// Makes a panel in the large free node n for item cfg.order[k] and as
    /// many following parts as fit; see runAdaptive().
    void buildPanel(PackedSheet &sheet, int n, const RunConfig &cfg, size_t k, std::vector<char> &done) const
    {
        const Rect r = sheet.nodes[n].r;
        const PreCut &pc = m_project.preCut;
        struct Trial {
            PackedSheet temp;
            std::vector<int> items;
            Length usedW = 0;
            Length usedH = 0;
            double value = -1;
        };
        Trial best;
        for (const auto &[a, b] : {std::pair{pc.maxLength, pc.maxWidth}, std::pair{pc.maxWidth, pc.maxLength}}) {
            Trial t;
            t.temp.stockPos = sheet.stockPos;
            Node root;
            root.r = Rect{0, 0, std::min(r.w, a), std::min(r.h, b)};
            root.depth = sheet.nodes[n].depth + 2;
            t.temp.nodes.push_back(root);
            Area area = 0;
            for (size_t j = k; j < cfg.order.size(); ++j) {
                const int idx = cfg.order[j];
                if (done[idx]) {
                    continue;
                }
                const Item &it = m_group.items[idx];
                if (j > k && !fitsTableSaw(it)) {
                    continue;
                }
                Candidate c;
                findInSheet(t.temp, 0, it, cfg.fit, c);
                if (c.sheet < 0) {
                    if (j == k) {
                        break; // the first part does not fit this panel shape
                    }
                    continue;
                }
                place(t.temp, c.node, it, c.rotated, cfg.split);
                t.items.push_back(idx);
                area += itemArea(it);
            }
            if (t.items.empty() || t.items.front() != cfg.order[k]) {
                continue;
            }
            for (const Placement &p : t.temp.placements) {
                t.usedW = std::max(t.usedW, p.rect.x + p.rect.w);
                t.usedH = std::max(t.usedH, p.rect.y + p.rect.h);
            }
            // Many parts in a dense panel.
            const double density = double(area) / double(t.usedW * t.usedH);
            t.value = double(area) * density;
            if (t.value > best.value) {
                best = std::move(t);
            }
        }
        if (best.value < 0) {
            // No panel shape takes the part: cut it out of the large area.
            const Item &item = m_group.items[cfg.order[k]];
            Candidate c;
            findInSheet(sheet, 0, item, cfg.fit, c);
            place(sheet, c.node >= 0 ? c.node : n, item, c.rotated, cfg.split);
            done[cfg.order[k]] = 1;
            return;
        }

        // Rough cuts: the panel at the bottom left of n, as small as the parts allow.
        const Length w = best.usedW;
        const Length h = best.usedH;
        bool horizontalFirst;
        if (sheet.nodes[n].depth == 0 && m_project.options.firstCut != FirstCut::Auto) {
            horizontalFirst = m_project.options.firstCut == FirstCut::AlongLength;
        } else {
            const Area hRest = std::max(r.w * (r.h - h), (r.w - w) * h);
            const Area vRest = std::max((r.w - w) * r.h, w * (r.h - h));
            horizontalFirst = hRest >= vRest;
        }
        const int panel = horizontalFirst ? cutVertical(sheet, cutHorizontal(sheet, n, h), w) : cutHorizontal(sheet, cutVertical(sheet, n, w), h);
        const Rect pr = sheet.nodes[panel].r;
        // Copy the trial packing into the panel, clipped to the panel size.
        const int depth = sheet.nodes[panel].depth;
        copyClipped(sheet, panel, best.temp, 0, pr, depth);
        for (int idx : best.items) {
            done[idx] = 1;
        }
    }

    /// Copies node src of the trial sheet (and its subtree) into node dst of
    /// the real sheet, moved to the panel origin and clipped to the panel.
    void copyClipped(PackedSheet &sheet, int dst, const PackedSheet &temp, int src, const Rect &panel, int depth) const
    {
        auto clip = [&](const Rect &t) {
            const Length x0 = std::max(panel.x, panel.x + t.x);
            const Length y0 = std::max(panel.y, panel.y + t.y);
            const Length x1 = std::min(panel.x + panel.w, panel.x + t.x + t.w);
            const Length y1 = std::min(panel.y + panel.h, panel.y + t.y + t.h);
            return Rect{x0, y0, std::max<Length>(0, x1 - x0), std::max<Length>(0, y1 - y0)};
        };
        auto cutInside = [&](const Node &node) {
            return node.cut == 1 ? node.pos < panel.h : node.pos < panel.w;
        };
        // Skip cuts whose far side lies outside the panel.
        int cur = src;
        for (;;) {
            const Node &tn = temp.nodes[cur];
            if (tn.cut == 0) {
                break;
            }
            const int far = tn.child[1];
            if (far >= 0 && !clip(temp.nodes[far].r).isEmpty()) {
                break;
            }
            if (cutInside(tn)) {
                break; // only a sliver narrower than the kerf is cut off
            }
            cur = tn.child[0];
            if (cur < 0) {
                return;
            }
        }
        const Node &tn = temp.nodes[cur];
        Node &d = sheet.nodes[dst];
        d.r = clip(tn.r);
        d.depth = depth;
        d.cut = tn.cut;
        d.pos = tn.cut == 1 ? panel.y + tn.pos : (tn.cut == 2 ? panel.x + tn.pos : 0);
        d.rough = false;
        d.child = {-1, -1};
        d.placement = -1;
        if (tn.placement >= 0) {
            Placement p = temp.placements[tn.placement];
            p.rect.x += panel.x;
            p.rect.y += panel.y;
            sheet.nodes[dst].placement = int(sheet.placements.size());
            sheet.placements.push_back(p);
        }
        if (tn.cut == 0) {
            return;
        }
        std::array<int, 2> children = {-1, -1};
        for (int i = 0; i < 2; ++i) {
            const int c = tn.child[i];
            if (c < 0 || clip(temp.nodes[c].r).isEmpty()) {
                continue;
            }
            children[i] = addChild(sheet, clip(temp.nodes[c].r), depth + 1);
            copyClipped(sheet, children[i], temp, c, panel, depth + 1);
        }
        sheet.nodes[dst].child = children;
        if (children[0] < 0 || (children[1] < 0 && !cutInside(tn))) {
            // Only one side is left: no cut needed here.
            const int only = children[0] >= 0 ? children[0] : children[1];
            sheet.nodes[dst].cut = 0;
            sheet.nodes[dst].child = {-1, -1};
            if (only >= 0) {
                // Move the remaining child into this node.
                const Node moved = sheet.nodes[only];
                sheet.nodes[dst] = moved;
                sheet.nodes[dst].depth = depth;
                sheet.nodes[only] = Node{};
                sheet.nodes[only].r = Rect{};
            }
        }
    }

    /// Usable rectangle of a stock sheet.
    Rect usable(int stockIndex) const
    {
        const StockSheet &s = m_project.sheets[stockIndex];
        return Rect{s.trim, s.trim, s.length - 2 * s.trim, s.width - 2 * s.trim};
    }

    /// Removes rough cuts that only separate empty areas, so that unused
    /// parts of a pre-split sheet stay in one piece, and drops nodes that
    /// are no longer part of the tree.
    static void pruneEmptyRoughCuts(PackedSheet &s)
    {
        std::vector<char> used(s.nodes.size(), 0);
        // Children are always added after their parent: one backward pass.
        for (int i = int(s.nodes.size()) - 1; i >= 0; --i) {
            const Node &node = s.nodes[i];
            used[i] = node.placement >= 0 || (node.child[0] >= 0 && used[node.child[0]]) || (node.child[1] >= 0 && used[node.child[1]]);
        }
        for (Node &node : s.nodes) {
            if (node.cut != 0 && node.rough && !used[&node - s.nodes.data()]) {
                node.cut = 0;
                node.rough = false;
                node.child = {-1, -1};
            }
        }
        // Drop the nodes that are no longer reachable.
        std::vector<int> map(s.nodes.size(), -1);
        std::vector<Node> nodes;
        std::vector<int> stack = {0};
        while (!stack.empty()) {
            const int i = stack.back();
            stack.pop_back();
            map[i] = int(nodes.size());
            nodes.push_back(s.nodes[i]);
            for (int c : s.nodes[i].child) {
                if (c >= 0) {
                    stack.push_back(c);
                }
            }
        }
        for (Node &node : nodes) {
            for (int &c : node.child) {
                if (c >= 0) {
                    c = map[c];
                }
            }
        }
        s.nodes = std::move(nodes);
    }

    static Area itemArea(const Item &it)
    {
        return it.l * it.w;
    }

private:
    struct Candidate {
        int sheet = -1;
        int node = -1;
        bool rotated = false;
        std::array<Length, 2> score = {std::numeric_limits<Length>::max(), std::numeric_limits<Length>::max()};
    };

    /// Allowed orientations of an item on a sheet. Returns count and values.
    int orientations(const Item &item, int stockIndex, std::array<bool, 2> &out) const
    {
        const Grain sg = m_project.sheets[stockIndex].grain;
        if (m_project.options.considerGrain && item.grain != Grain::None && sg != Grain::None) {
            // Not rotated: the part's grain keeps its direction relative to the sheet axes.
            out[0] = item.grain != sg;
            return 1;
        }
        out[0] = false;
        if (item.l == item.w) {
            return 1;
        }
        out[1] = true;
        return 2;
    }

    enum class Leaves { All, Fine, Rough };

    void findInSheet(const PackedSheet &sheet, int sheetIdx, const Item &item, Fit fit, Candidate &best, Leaves leaves = Leaves::All) const
    {
        const int stockIndex = m_group.stock[sheet.stockPos];
        std::array<bool, 2> rots{};
        const int nRot = orientations(item, stockIndex, rots);
        for (size_t n = 0; n < sheet.nodes.size(); ++n) {
            const Node &node = sheet.nodes[n];
            if (!node.isFreeLeaf()) {
                continue;
            }
            if (leaves != Leaves::All && isRough(node.r) != (leaves == Leaves::Rough)) {
                continue;
            }
            for (int r = 0; r < nRot; ++r) {
                const Length pw = rots[r] ? item.w : item.l;
                const Length ph = rots[r] ? item.l : item.w;
                if (pw > node.r.w || ph > node.r.h) {
                    continue;
                }
                const Length lw = node.r.w - pw;
                const Length lh = node.r.h - ph;
                std::array<Length, 2> sc{};
                switch (fit) {
                case Fit::BestArea:
                    sc = {node.r.area() - pw * ph, std::min(lw, lh)};
                    break;
                case Fit::BestShortSide:
                    sc = {std::min(lw, lh), std::max(lw, lh)};
                    break;
                case Fit::BestLongSide:
                    sc = {std::max(lw, lh), std::min(lw, lh)};
                    break;
                }
                if (sc < best.score) {
                    best.score = sc;
                    best.sheet = sheetIdx;
                    best.node = int(n);
                    best.rotated = rots[r];
                }
            }
        }
    }

    /// Stock for a new sheet, with the wanted numbers of cfg if possible. They
    /// never override the priorities.
    int chooseStock(const Item &item, const std::vector<int> &remaining, const RunConfig &cfg, const RunResult &res) const
    {
        const int pos = smallestStock(item, remaining, cfg.singleStock);
        if (pos < 0 || cfg.wanted.empty()) {
            return pos;
        }
        std::vector<int> left = cfg.wanted;
        for (const PackedSheet &s : res.sheets) {
            --left[s.stockPos];
        }
        for (size_t i = 0; i < left.size(); ++i) {
            left[i] = std::min(left[i], remaining[i]);
        }
        const int wantedPos = smallestStock(item, left, cfg.singleStock);
        auto priority = [this](int p) {
            return m_project.sheets[m_group.stock[p]].priority;
        };
        return wantedPos >= 0 && priority(wantedPos) == priority(pos) ? wantedPos : pos;
    }

    int smallestStock(const Item &item, const std::vector<int> &remaining, int singleStock) const
    {
        int bestPos = -1;
        int bestPriority = INT_MAX;
        Area bestArea = std::numeric_limits<Area>::max();
        for (size_t i = 0; i < m_group.stock.size(); ++i) {
            if (remaining[i] <= 0 || (singleStock >= 0 && int(i) != singleStock)) {
                continue;
            }
            const int stockIndex = m_group.stock[i];
            const Rect u = usable(stockIndex);
            std::array<bool, 2> rots{};
            const int nRot = orientations(item, stockIndex, rots);
            bool fits = false;
            for (int r = 0; r < nRot; ++r) {
                const Length pw = rots[r] ? item.w : item.l;
                const Length ph = rots[r] ? item.l : item.w;
                fits = fits || (pw <= u.w && ph <= u.h);
            }
            if (!fits) {
                continue;
            }
            const int prio = m_project.sheets[stockIndex].priority;
            if (prio < bestPriority || (prio == bestPriority && u.area() < bestArea)) {
                bestPriority = prio;
                bestArea = u.area();
                bestPos = int(i);
            }
        }
        return bestPos;
    }

    PackedSheet newSheet(int stockPos) const
    {
        PackedSheet s;
        s.stockPos = stockPos;
        Node root;
        root.r = usable(m_group.stock[stockPos]);
        s.nodes.push_back(root);
        return s;
    }

    /// Splits node n with rough cuts into panels that the table saw can take.
    void presplit(PackedSheet &s, int n, int variant) const
    {
        const Rect r = s.nodes[n].r;
        if (!isRough(r)) {
            return;
        }
        const PreCut &pc = m_project.preCut;
        const bool verticalFirst = variant & 1;
        const Length a = (variant & 2) ? pc.maxWidth : pc.maxLength; // panel size along x
        const Length b = (variant & 2) ? pc.maxLength : pc.maxWidth; // panel size along y
        const bool equal = variant & 4;
        const Length gap = pc.gap();
        auto piece = [&](Length total, Length limit) {
            if (!equal) {
                return limit;
            }
            const Length count = (total + gap + limit + gap - 1) / (limit + gap);
            return (total - (count - 1) * gap) / count;
        };
        const bool cutY = verticalFirst ? r.w <= a : r.h > b;
        if (cutY && r.h > b) {
            cutHorizontal(s, n, piece(r.h, b));
        } else if (r.w > a) {
            cutVertical(s, n, piece(r.w, a));
        } else {
            cutHorizontal(s, n, piece(r.h, b));
        }
        if (s.nodes[n].cut == 0) {
            return;
        }
        const std::array<int, 2> children = s.nodes[n].child;
        for (int c : children) {
            if (c >= 0) {
                presplit(s, c, variant);
            }
        }
    }

    static int addChild(PackedSheet &s, const Rect &r, int depth)
    {
        if (r.isEmpty()) {
            return -1;
        }
        Node n;
        n.r = r;
        n.depth = depth;
        s.nodes.push_back(n);
        return int(s.nodes.size()) - 1;
    }

    /// A cut through a piece larger than the table saw limit is a rough cut.
    bool isRough(const Rect &r) const
    {
        return m_project.preCut.enabled && !m_project.preCut.fits(r.w, r.h);
    }

    /// Cuts node n horizontally so that the bottom part has height h.
    /// Returns the bottom child, or n itself if no cut is needed.
    int cutHorizontal(PackedSheet &s, int n, Length h) const
    {
        const Rect r = s.nodes[n].r;
        if (r.h <= h) {
            return n;
        }
        const int depth = s.nodes[n].depth + 1;
        const bool rough = isRough(r);
        const Length gap = rough ? m_project.preCut.gap() : m_project.kerf;
        const int bottom = addChild(s, Rect{r.x, r.y, r.w, h}, depth);
        const int top = addChild(s, Rect{r.x, r.y + h + gap, r.w, r.h - h - gap}, depth);
        Node &node = s.nodes[n];
        node.rough = rough;
        node.cut = 1;
        node.pos = r.y + h;
        node.child = {bottom, top};
        return bottom;
    }

    /// Cuts node n vertically so that the left part has width w.
    int cutVertical(PackedSheet &s, int n, Length w) const
    {
        const Rect r = s.nodes[n].r;
        if (r.w <= w) {
            return n;
        }
        const int depth = s.nodes[n].depth + 1;
        const bool rough = isRough(r);
        const Length gap = rough ? m_project.preCut.gap() : m_project.kerf;
        const int left = addChild(s, Rect{r.x, r.y, w, r.h}, depth);
        const int right = addChild(s, Rect{r.x + w + gap, r.y, r.w - w - gap, r.h}, depth);
        Node &node = s.nodes[n];
        node.rough = rough;
        node.cut = 2;
        node.pos = r.x + w;
        node.child = {left, right};
        return left;
    }

    /// If node n is too large for the table saw, rough-cuts a panel that the
    /// table saw can take and that holds the part, at the bottom left of n.
    /// The panel is made as large as possible, so that later parts fit into
    /// it as well and only few rough cuts are needed. Returns the panel node,
    /// or n if no rough cut is needed or the part itself is too large.
    int carvePanel(PackedSheet &s, int n, const Item &item, bool rotated) const
    {
        const Rect r = s.nodes[n].r;
        if (!isRough(r)) {
            return n;
        }
        const Length pw = rotated ? item.w : item.l;
        const Length ph = rotated ? item.l : item.w;
        const PreCut &pc = m_project.preCut;
        Length bestW = 0;
        Length bestH = 0;
        int bestCuts = 3;
        for (const auto &[a, b] : {std::pair{pc.maxLength, pc.maxWidth}, std::pair{pc.maxWidth, pc.maxLength}}) {
            const Length w = std::min(r.w, a);
            const Length h = std::min(r.h, b);
            if (w < pw || h < ph) {
                continue;
            }
            const int cuts = int(w < r.w) + int(h < r.h);
            if (cuts < bestCuts || (cuts == bestCuts && w * h > bestW * bestH)) {
                bestCuts = cuts;
                bestW = w;
                bestH = h;
            }
        }
        if (bestCuts > 2) {
            return n; // the part is larger than the table saw limit
        }
        bool horizontalFirst;
        if (s.nodes[n].depth == 0 && m_project.options.firstCut != FirstCut::Auto) {
            horizontalFirst = m_project.options.firstCut == FirstCut::AlongLength;
        } else {
            // Keep the larger remainder in one piece.
            const Area hRest = std::max(r.w * (r.h - bestH), (r.w - bestW) * bestH);
            const Area vRest = std::max((r.w - bestW) * r.h, bestW * (r.h - bestH));
            horizontalFirst = hRest >= vRest;
        }
        if (horizontalFirst) {
            return cutVertical(s, cutHorizontal(s, n, bestH), bestW);
        }
        return cutHorizontal(s, cutVertical(s, n, bestW), bestH);
    }

    void place(PackedSheet &s, int n, const Item &item, bool rotated, Split split) const
    {
        const Length pw = rotated ? item.w : item.l;
        const Length ph = rotated ? item.l : item.w;
        const Rect f = s.nodes[n].r;
        const Length lw = f.w - pw;
        const Length lh = f.h - ph;

        bool horizontalFirst = true;
        switch (split) {
        case Split::ShorterLeftover:
            horizontalFirst = lw <= lh;
            break;
        case Split::LongerLeftover:
            horizontalFirst = lw > lh;
            break;
        case Split::MaximizeArea:
            horizontalFirst = pw * lh > lw * ph;
            break;
        case Split::MinimizeArea:
            horizontalFirst = pw * lh <= lw * ph;
            break;
        }
        if (s.nodes[n].depth == 0) {
            if (m_project.options.firstCut == FirstCut::AlongLength) {
                horizontalFirst = true;
            } else if (m_project.options.firstCut == FirstCut::AlongWidth) {
                horizontalFirst = false;
            }
        }

        int partNode = n;
        if (horizontalFirst) {
            partNode = cutVertical(s, cutHorizontal(s, n, ph), pw);
        } else {
            partNode = cutHorizontal(s, cutVertical(s, n, pw), ph);
        }
        const Rect pr = s.nodes[partNode].r;
        Placement p;
        p.partIndex = item.partIndex;
        p.instance = item.instance;
        p.rect = Rect{pr.x, pr.y, pw, ph};
        p.rotated = rotated;
        s.nodes[partNode].placement = int(s.placements.size());
        s.placements.push_back(p);
    }

    Search search(const RunResult &res) const
    {
        Area unplacedArea = 0;
        for (int idx : res.unplaced) {
            unplacedArea += itemArea(m_group.items[idx]);
        }
        Area usedArea = 0;
        Area minFill = std::numeric_limits<Area>::max();
        for (const auto &s : res.sheets) {
            const StockSheet &st = m_project.sheets[m_group.stock[s.stockPos]];
            usedArea += st.length * st.width;
            Area fill = 0;
            for (const Placement &p : s.placements) {
                fill += p.rect.area();
            }
            minFill = std::min(minFill, fill);
        }
        const qint64 unplaced = qint64(res.unplaced.size());
        const qint64 sheets = qint64(res.sheets.size());
        if (m_project.options.objective == Objective::MinimizeCost) {
            return {unplaced, unplacedArea, cost(res), usedArea, minFill};
        }
        if (m_project.options.objective == Objective::MinimizeWaste) {
            return {unplaced, unplacedArea, usedArea, sheets, minFill};
        }
        return {unplaced, unplacedArea, sheets, usedArea, minFill};
    }

    Score score(const RunResult &res) const
    {
        Area unplacedArea = 0;
        for (int idx : res.unplaced) {
            unplacedArea += itemArea(m_group.items[idx]);
        }
        Area usedArea = 0;
        Area largestOffcut = 0;
        qint64 cutCount = 0;
        Length cutLength = 0;
        qint64 roughCount = 0;
        Length roughLength = 0;
        qint64 fenceChanges = 0;
        std::vector<Length> fences;
        const bool countFences = m_project.options.objective == Objective::MinimizeFenceChanges;
        for (const auto &s : res.sheets) {
            const StockSheet &st = m_project.sheets[m_group.stock[s.stockPos]];
            usedArea += st.length * st.width;
            for (const auto &n : s.nodes) {
                if (n.isFreeLeaf()) {
                    largestOffcut = std::max(largestOffcut, n.r.area());
                } else if (n.cut != 0) {
                    const Length l = n.cut == 1 ? n.r.w : n.r.h;
                    if (n.rough) {
                        ++roughCount;
                        roughLength += l;
                    } else {
                        ++cutCount;
                        cutLength += l;
                        if (countFences) {
                            fences.push_back(n.cut == 1 ? n.pos - n.r.y : n.pos - n.r.x);
                        }
                    }
                }
            }
        }
        const qint64 unplaced = qint64(res.unplaced.size());
        if (m_project.fence.enabled) {
            // Cuts that do not work with the fence need the hand saw as well.
            for (const auto &s : res.sheets) {
                const int stockIndex = m_group.stock[s.stockPos];
                SheetLayout layout;
                layout.usable = usable(stockIndex);
                PackedSheet sheet = s; // buildCuts may move parts
                buildCuts(m_project, m_project.sheets[stockIndex], sheet, layout);
                for (const Cut &c : layout.cuts) {
                    if (c.method == CutMethod::GuideRail) {
                        ++roughCount;
                        roughLength += c.length;
                    }
                }
                fenceChanges += countFences ? countFenceChanges(layout.cuts) : 0;
            }
        }
        const qint64 sheets = qint64(res.sheets.size());
        switch (m_project.options.objective) {
        case Objective::MinimizeCuts:
            return {unplaced, unplacedArea, sheets, roughCount, cutCount + roughCount, cutLength + roughLength, roughLength, usedArea};
        case Objective::MinimizeFenceChanges: {
            std::sort(fences.begin(), fences.end());
            // With a fence limit the real sequence is known, otherwise the
            // number of different settings is a good estimate.
            const qint64 distinct = m_project.fence.enabled ? fenceChanges : std::unique(fences.begin(), fences.end()) - fences.begin();
            return {unplaced, unplacedArea, sheets, roughCount, distinct, usedArea, cutCount, roughLength};
        }
        case Objective::MinimizeCost:
            return {unplaced, unplacedArea, cost(res), roughCount, cutCount + roughCount, cutLength + roughLength, usedArea, -largestOffcut};
        case Objective::MinimizeWaste:
            break;
        }
        // Hand saw cuts are slow and inaccurate: as few as possible, right
        // after the number and area of the sheets.
        return {unplaced, unplacedArea, usedArea, sheets, roughCount, -largestOffcut, roughLength, cutCount + roughCount};
    }

    const Project &m_project;
    const Group &m_group;
};

std::vector<int> sortedOrder(const Group &g, SortKey key)
{
    std::vector<int> order(g.items.size());
    for (size_t i = 0; i < order.size(); ++i) {
        order[i] = int(i);
    }
    auto primary = [key](const Item &it) -> Length {
        switch (key) {
        case SortKey::Area:
            return it.l * it.w;
        case SortKey::LongestSide:
            return std::max(it.l, it.w);
        case SortKey::Perimeter:
            return it.l + it.w;
        case SortKey::Length:
            return it.l;
        case SortKey::Width:
            return it.w;
        }
        return 0;
    };
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        const Item &ia = g.items[a];
        const Item &ib = g.items[b];
        const Length pa = primary(ia);
        const Length pb = primary(ib);
        if (pa != pb) {
            return pa > pb;
        }
        const Length sa = std::max(ia.l, ia.w);
        const Length sb = std::max(ib.l, ib.w);
        return sa > sb;
    });
    return order;
}

/// Small random change of a run for the local search.
void mutate(RunConfig &cfg, std::mt19937 &rng)
{
    const size_t n = cfg.order.size();
    const size_t a = rng() % n;
    const size_t b = rng() % n;
    if (rng() % 2) {
        std::swap(cfg.order[a], cfg.order[b]);
    } else if (a < b) {
        std::rotate(cfg.order.begin() + a, cfg.order.begin() + a + 1, cfg.order.begin() + b + 1);
    } else {
        std::rotate(cfg.order.begin() + b, cfg.order.begin() + a, cfg.order.begin() + a + 1);
    }
    if (rng() % 16 == 0) {
        cfg.split = kSplits[rng() % kSplits.size()];
    }
    if (rng() % 16 == 0) {
        cfg.fit = kFits[rng() % kFits.size()];
    }
}

std::vector<RunConfig> deterministicConfigs(const Project &project, const Group &g)
{
    std::vector<int> stockChoices = {-1};
    if (project.options.singleSheetSize && g.stock.size() > 1) {
        stockChoices.clear();
        for (size_t i = 0; i < g.stock.size(); ++i) {
            stockChoices.push_back(int(i));
        }
    }
    std::vector<RunConfig> configs;
    for (SortKey key : kSortKeys) {
        const std::vector<int> order = sortedOrder(g, key);
        for (Fit fit : kFits) {
            for (Split split : kSplits) {
                for (int stock : stockChoices) {
                    configs.push_back(RunConfig{order, fit, split, stock, false, 0});
                    if (project.preCut.enabled) {
                        configs.push_back(RunConfig{order, fit, split, stock, true, 0});
                        configs.push_back(RunConfig{order, fit, split, stock, false, 0, true});
                        for (int variant = 1; variant <= 8; ++variant) {
                            configs.push_back(RunConfig{order, fit, split, stock, false, variant});
                        }
                    }
                }
            }
        }
    }
    return configs;
}

/// Random number of wanted sheets of one size: often none, sometimes any number.
int randomWanted(std::mt19937 &rng)
{
    const int v = int(rng() % 8);
    return v < 3 ? 0 : (v == 7 ? INT_MAX : v - 2);
}

RunConfig randomConfig(const Project &project, const Group &g, const std::vector<int> &stockChoices, quint32 seed, int run)
{
    std::mt19937 rng(seed * 2654435761u + quint32(run) * 40503u + 17u);
    RunConfig cfg;
    cfg.order.resize(g.items.size());
    for (size_t i = 0; i < cfg.order.size(); ++i) {
        cfg.order[i] = int(i);
    }
    shuffle(cfg.order, rng);
    cfg.fit = kFits[rng() % kFits.size()];
    cfg.split = kSplits[rng() % kSplits.size()];
    cfg.singleStock = stockChoices[rng() % stockChoices.size()];
    // Separate stream, so that the order, fit and split do not depend on
    // whether pre-cutting is enabled.
    std::mt19937 rng2(seed * 40503u + quint32(run) * 2654435761u + 91u);
    cfg.panels = project.preCut.enabled && rng2() % 2 == 0;
    cfg.presplit = project.preCut.enabled ? int(rng2() % 9) : 0;
    cfg.adaptive = project.preCut.enabled && rng2() % 3 == 0;
    if (project.options.objective == Objective::MinimizeCost && g.stock.size() > 1) {
        // Separate stream again, the other goals are not affected.
        std::mt19937 rng3(seed * 7919u + quint32(run) * 104729u + 5u);
        for (size_t i = 0; i < g.stock.size(); ++i) {
            cfg.wanted.push_back(randomWanted(rng3));
        }
    }
    return cfg;
}

/// All sets of sheets (numbers by position in Group::stock) that are cheaper
/// than maxCost, large enough for the parts and cannot be extended by another
/// sheet without reaching maxCost. The smaller sets need not be tried: what
/// fits there also fits in one of these. Sheets that are to be used before
/// others stay as in the known solution.
std::vector<std::vector<int>> cheaperSheetSets(const Project &project, const Group &g, const Packer &packer, const RunResult &known, qint64 maxCost)
{
    constexpr size_t kMaxSets = 5000;
    const size_t n = g.stock.size();
    auto sheet = [&](size_t i) -> const StockSheet & {
        return project.sheets[g.stock[i]];
    };
    int lastPriority = INT_MIN;
    for (size_t i = 0; i < n; ++i) {
        lastPriority = std::max(lastPriority, sheet(i).priority);
    }
    const std::vector<int> available = packer.available(RunConfig{});
    std::vector<int> set(n, 0);
    for (const PackedSheet &s : known.sheets) {
        ++set[s.stockPos];
    }
    std::vector<qint64> price(n);
    std::vector<size_t> open; // positions whose number is varied
    qint64 cost = 0;
    Area area = 0;
    for (size_t i = 0; i < n; ++i) {
        price[i] = qRound64(sheet(i).price * 100.0);
        if (sheet(i).priority == lastPriority && price[i] > 0) {
            set[i] = 0;
            open.push_back(i);
            continue;
        }
        if (sheet(i).priority == lastPriority) {
            set[i] = std::min(available[i], int(g.items.size())); // free
        }
        cost += set[i] * price[i];
        area += set[i] * packer.usable(g.stock[i]).area();
    }
    Area needed = 0;
    for (const Item &it : g.items) {
        needed += it.l * it.w;
    }
    std::vector<std::vector<int>> sets;
    auto extend = [&](auto &&self, size_t k, qint64 c, Area a) -> void {
        if (sets.size() >= kMaxSets) {
            return;
        }
        if (k == open.size()) {
            const bool extendable = std::any_of(open.begin(), open.end(), [&](size_t i) {
                return set[i] < available[i] && c + price[i] < maxCost;
            });
            if (!extendable && c < maxCost && a >= needed) {
                sets.push_back(set);
            }
            return;
        }
        const size_t i = open[k];
        const Area sheetArea = packer.usable(g.stock[i]).area();
        for (set[i] = 0; set[i] <= available[i] && c + set[i] * price[i] < maxCost; ++set[i]) {
            self(self, k + 1, c + set[i] * price[i], a + set[i] * sheetArea);
        }
        set[i] = 0;
    };
    extend(extend, 0, cost, area);
    return sets;
}

/// Runs fn(i) for i in [0, n) on a pool of threads.
template<typename Fn>
void parallelFor(int n, int threads, const std::atomic<bool> &stop, Fn fn)
{
    if (n <= 0) {
        return;
    }
    threads = std::max(1, std::min(threads, n));
    std::atomic<int> next{0};
    auto worker = [&] {
        for (;;) {
            if (stop.load(std::memory_order_relaxed)) {
                return;
            }
            const int i = next.fetch_add(1);
            if (i >= n) {
                return;
            }
            fn(i);
        }
    };
    if (threads == 1) {
        worker();
        return;
    }
    std::vector<std::thread> pool;
    pool.reserve(threads);
    for (int t = 0; t < threads; ++t) {
        pool.emplace_back(worker);
    }
    for (auto &t : pool) {
        t.join();
    }
}

bool hasPlacement(const PackedSheet &s, int n)
{
    const Node &node = s.nodes[n];
    if (node.placement >= 0) {
        return true;
    }
    for (int c : node.child) {
        if (c >= 0 && hasPlacement(s, c)) {
            return true;
        }
    }
    return false;
}

/// Moves a subtree of the cut tree by d along x (axis 2) or y (axis 1).
void translateSubtree(PackedSheet &s, int n, int axis, Length d)
{
    std::vector<int> stack = {n};
    while (!stack.empty()) {
        const int i = stack.back();
        stack.pop_back();
        if (i < 0) {
            continue;
        }
        Node &node = s.nodes[i];
        (axis == 2 ? node.r.x : node.r.y) += d;
        if (node.cut == axis) {
            node.pos += d;
        }
        if (node.placement >= 0) {
            Rect &r = s.placements[node.placement].rect;
            (axis == 2 ? r.x : r.y) += d;
        }
        stack.push_back(node.child[0]);
        stack.push_back(node.child[1]);
    }
}

/// Reorders the pieces of each strip so that pieces of equal size lie next
/// to each other, largest first. In a guillotine layout the pieces cut off
/// one after another along a strip are independent subtrees, so they can be
/// swapped without changing waste or the number of cuts; equal sizes in a row
/// need only one fence setting.
void groupEqualPieces(PackedSheet &s, Length kerf, Length roughGap)
{
    const int count = int(s.nodes.size());
    std::vector<bool> chained(count, false);
    for (int i = 0; i < count; ++i) {
        const Node &n = s.nodes[i];
        const int next = n.child[1];
        if (n.cut != 0 && next >= 0 && s.nodes[next].cut == n.cut && s.nodes[next].rough == n.rough) {
            chained[next] = true;
        }
    }
    for (int head = 0; head < count; ++head) {
        const int axis = s.nodes[head].cut;
        if (axis == 0 || chained[head]) {
            continue;
        }
        // Rough cuts (hand saw) and fine cuts have different gaps; a chain
        // only contains cuts of one kind.
        const bool rough = s.nodes[head].rough;
        const Length gap = rough ? roughGap : kerf;
        // Chain of cuts in the same direction: each cut separates one piece
        // (child 0) from the rest (child 1).
        std::vector<int> chain = {head};
        for (int next = s.nodes[head].child[1]; next >= 0 && s.nodes[next].cut == axis && s.nodes[next].rough == rough; next = s.nodes[next].child[1]) {
            chain.push_back(next);
        }
        if (chain.size() < 2) {
            continue;
        }
        auto size = [&](int node) {
            const Rect &r = s.nodes[node].r;
            return axis == 2 ? r.w : r.h;
        };
        std::vector<int> pieces;
        for (int c : chain) {
            pieces.push_back(s.nodes[c].child[0]);
        }
        std::vector<int> sorted = pieces;
        std::stable_sort(sorted.begin(), sorted.end(), [&](int a, int b) {
            return size(a) > size(b);
        });
        if (sorted == pieces) {
            continue;
        }
        const Rect headRect = s.nodes[head].r;
        const Length end = axis == 2 ? headRect.x + headRect.w : headRect.y + headRect.h;
        Length cur = axis == 2 ? headRect.x : headRect.y;
        for (size_t k = 0; k < chain.size(); ++k) {
            const int piece = sorted[k];
            const Length pieceStart = axis == 2 ? s.nodes[piece].r.x : s.nodes[piece].r.y;
            translateSubtree(s, piece, axis, cur - pieceStart);
            // Keep the cut levels consistent: the piece now hangs below chain node k.
            const int depthDelta = s.nodes[chain[k]].depth + 1 - s.nodes[piece].depth;
            if (depthDelta != 0) {
                std::vector<int> stack = {piece};
                while (!stack.empty()) {
                    const int i = stack.back();
                    stack.pop_back();
                    if (i >= 0) {
                        s.nodes[i].depth += depthDelta;
                        stack.push_back(s.nodes[i].child[0]);
                        stack.push_back(s.nodes[i].child[1]);
                    }
                }
            }
            Node &cn2 = s.nodes[chain[k]];
            (axis == 2 ? cn2.r.x : cn2.r.y) = cur;
            (axis == 2 ? cn2.r.w : cn2.r.h) = end - cur;
            cn2.child[0] = piece;
            cn2.pos = cur + size(piece);
            cur += size(piece) + gap;
        }
    }
}

/// Orders the cuts of a panel (or whole sheet) for the fence of the table saw,
/// which may have a limited opening. The positions of the cut tree stay as they are; only the order,
/// the edge that runs along the fence and the time of the trim cuts change:
///  - a piece that is too wide is cut with the remaining piece at the fence;
///  - edges are trimmed to a finished size as soon as the piece is narrow
///    enough for the fence;
///  - an outer edge of the sheet that is the reference edge is trimmed first
///    of all: it is straight, so a strip can be cut off with it at the fence;
///  - if it never gets narrow enough, the rough edge runs along the fence and
///    a strip is cut off first; a later measured cut brings the piece to size;
///  - cuts that are not possible either way are left for the guide rail.
class FenceSequencer
{
public:
    /// Material still to be trimmed off, per axis (0 = x, 1 = y) and side
    /// (0 = low, 1 = high edge).
    using Allowance = std::array<std::array<Length, 2>, 2>;

    /// outer: per axis, the low edge is an edge of the sheet, not a rough cut.
    FenceSequencer(const FenceLimit &limit, Length kerf, const PackedSheet &sheet, int panel, const std::array<bool, 2> &outer, std::vector<Cut> &cuts)
        : m_limit(limit)
        , m_kerf(kerf)
        , m_outer(outer)
        , m_s(sheet)
        , m_panel(panel)
        , m_cuts(cuts)
    {
    }

    void process(int n, Allowance e)
    {
        if (n < 0 || !hasPlacement(m_s, n)) {
            return;
        }
        trim(n, 1, e);
        trim(n, 0, e);
        const int cut = m_s.nodes[n].cut;
        if (cut == 0) {
            return;
        }
        // The pieces cut off one after another along the same axis; they can
        // be cut off from both ends.
        const int axis = axisOf(cut);
        std::vector<Piece> pieces;
        int cur = n;
        while (cur >= 0 && m_s.nodes[cur].cut == cut) {
            const Node &node = m_s.nodes[cur];
            pieces.push_back(Piece{node.child[0], low(node.r, axis), node.pos});
            cur = node.child[1];
        }
        pieces.push_back(Piece{cur, pieces.back().high + m_kerf, high(m_s.nodes[n].r, axis)});
        divide(pieces, 0, pieces.size() - 1, n, axis, e);
    }

private:
    struct Piece {
        int node = -1; ///< -1: only a sliver is left
        Length low = 0;
        Length high = 0;
    };

    static int axisOf(int cut)
    {
        return cut == 2 ? 0 : 1;
    }
    static Length low(const Rect &r, int axis)
    {
        return axis == 0 ? r.x : r.y;
    }
    static Length high(const Rect &r, int axis)
    {
        return axis == 0 ? r.x + r.w : r.y + r.h;
    }
    static Length edge(const Rect &r, int axis, int side)
    {
        return side == 0 ? low(r, axis) : high(r, axis);
    }

    /// True if a part in the subtree has an edge at this position.
    bool touches(int n, int axis, int side, Length position) const
    {
        if (n < 0) {
            return false;
        }
        const Node &node = m_s.nodes[n];
        if (node.placement >= 0) {
            return edge(m_s.placements[node.placement].rect, axis, side) == position;
        }
        return touches(node.child[0], axis, side, position) || touches(node.child[1], axis, side, position);
    }

    /// True if the edge can not wait for a later cut that makes the piece
    /// narrower along the axis: a part extends over the full width.
    bool trimDue(int n, int axis) const
    {
        if (n < 0) {
            return false;
        }
        const Node &node = m_s.nodes[n];
        if (node.cut == 0) {
            return node.placement >= 0;
        }
        return axisOf(node.cut) != axis && (trimDue(node.child[0], axis) || trimDue(node.child[1], axis));
    }

    /// True if a part at this edge stays too wide (or narrow) for the fence,
    /// so that the edge can not be trimmed with the part at the fence.
    bool staysOutOfRange(int n, int axis, int side) const
    {
        if (n < 0) {
            return false;
        }
        const Node &node = m_s.nodes[n];
        if (node.cut == 0) {
            return node.placement >= 0 && !m_limit.fits(high(node.r, axis) - low(node.r, axis));
        }
        if (axisOf(node.cut) == axis) {
            return staysOutOfRange(node.child[side], axis, side);
        }
        return staysOutOfRange(node.child[0], axis, side) || staysOutOfRange(node.child[1], axis, side);
    }

    Cut makeCut(int n, int axis, Length position, const Allowance &e) const
    {
        const Rect &r = m_s.nodes[n].r;
        Cut c;
        c.level = m_s.nodes[n].depth;
        c.panel = m_panel;
        c.vertical = axis == 0;
        if (c.vertical) {
            c.x = position;
            c.y = r.y - e[1][0];
            c.length = r.h + e[1][0] + e[1][1];
        } else {
            c.x = r.x - e[0][0];
            c.y = position;
            c.length = r.w + e[0][0] + e[0][1];
        }
        return c;
    }

    void trim(int n, int axis, Allowance &e)
    {
        const Rect &r = m_s.nodes[n].r;
        const Length size = high(r, axis) - low(r, axis);
        auto wanted = [&](int side) {
            return e[axis][side] > 0 && touches(n, axis, side, edge(r, axis, side));
        };
        auto cutEdge = [&](int side, CutMethod method) {
            Cut c = makeCut(n, axis, edge(r, axis, side), e);
            c.trim = true;
            c.method = method;
            c.offset = e[axis][side];
            c.fence = size + e[axis][1 - side];
            if (method == CutMethod::FarSide) {
                // The rough edge is at the fence. The rest keeps the deviation
                // of the width; it has to be measured if no later cut fixes that.
                c.fence = e[axis][side] - m_kerf;
                if (e[axis][1 - side] == 0 && touches(n, axis, 1 - side, edge(r, axis, 1 - side))) {
                    c.measure = size + e[axis][side];
                    c.deduct = size + m_kerf;
                }
            }
            m_cuts.push_back(c);
            e[axis][side] = 0;
        };
        for (;;) {
            // Usually a strip is cut off the outer edge, whatever the width of
            // the piece is. The fence is only set to the width that remains if
            // that is a finished size: parts reach the clean opposite edge.
            const bool finished = e[axis][1] == 0 && touches(n, axis, 1, edge(r, axis, 1));
            if (wanted(0) && m_outer[axis] && !finished && m_limit.fits(e[axis][0] - m_kerf)) {
                cutEdge(0, CutMethod::FarSide);
                continue;
            }
            int side = -1;
            for (int i = 1; i >= 0; --i) {
                if (wanted(i) && m_limit.fits(size + e[axis][1 - i])) {
                    side = i;
                }
            }
            if (side >= 0) {
                cutEdge(side, CutMethod::Fence);
                continue;
            }
            for (int i = 1; i >= 0; --i) {
                if (wanted(i) && m_limit.fits(e[axis][i] - m_kerf) && staysOutOfRange(n, axis, i)) {
                    side = i;
                }
            }
            if (side >= 0) {
                cutEdge(side, CutMethod::FarSide);
                continue;
            }
            side = wanted(0) ? 0 : (wanted(1) ? 1 : -1);
            if (side < 0 || !trimDue(n, axis)) {
                return;
            }
            cutEdge(side, CutMethod::GuideRail);
        }
    }

    /// Cuts the pieces first..last of node n apart. e: allowances of the whole.
    void divide(const std::vector<Piece> &pieces, size_t first, size_t last, int n, int axis, Allowance e)
    {
        while (first < last) {
            const Length start = pieces[first].low - e[axis][0];
            const Length end = pieces[last].high + e[axis][1];
            // Fence distances of the cut behind piece i.
            auto fromLow = [&](size_t i) {
                return pieces[i].high - start;
            };
            auto fromHigh = [&](size_t i) {
                return end - pieces[i].high - m_kerf;
            };
            // Usual order first, then from the other end, then anywhere.
            size_t at = first;
            CutMethod method = CutMethod::GuideRail;
            if (m_limit.fits(fromLow(first))) {
                method = CutMethod::Fence;
            } else if (m_limit.fits(fromHigh(last - 1))) {
                at = last - 1;
                method = CutMethod::FarSide;
            } else {
                for (size_t i = first; i < last && method == CutMethod::GuideRail; ++i) {
                    if (m_limit.fits(fromLow(i))) {
                        at = i;
                        method = CutMethod::Fence;
                    } else if (m_limit.fits(fromHigh(i))) {
                        at = i;
                        method = CutMethod::FarSide;
                    }
                }
            }
            Cut c = makeCut(n, axis, pieces[at].high, e);
            c.method = method;
            c.fence = method == CutMethod::FarSide ? fromHigh(at) : fromLow(at);
            c.offset = c.fence;
            if (method == CutMethod::FarSide && measureNeeded(pieces, first, at, last, axis, e)) {
                c.measure = end - start;
                c.deduct = fromLow(at) + m_kerf;
            }
            m_cuts.push_back(c);

            Allowance lowPart = e;
            lowPart[axis][1] = 0;
            Allowance highPart = e;
            highPart[axis][0] = 0;
            if (method == CutMethod::FarSide) {
                divide(pieces, at + 1, last, n, axis, highPart);
                last = at;
                e = lowPart;
            } else {
                divide(pieces, first, at, n, axis, lowPart);
                first = at + 1;
                e = highPart;
            }
        }
        process(pieces[first].node, e);
    }

    /// After a cut from the far side behind piece at, the pieces first..at keep
    /// whatever is left. That matters if a part ends at the new edge and no
    /// later cut brings it to size. Measuring moves the deviation into the
    /// piece at the fence. If that has no waste to take it, the whole width
    /// was already made exact by an earlier cut.
    bool measureNeeded(const std::vector<Piece> &pieces, size_t first, size_t at, size_t last, int axis, const Allowance &e) const
    {
        if (e[axis][1] == 0 && touches(pieces[last].node, axis, 1, pieces[last].high)) {
            return false;
        }
        const Piece &p = pieces[at];
        if (!touches(p.node, axis, 1, p.high)) {
            return false;
        }
        if (first < at) {
            return true; // the pieces fill the remaining width without waste
        }
        return !(e[axis][0] > 0 && trimDue(p.node, axis) && touches(p.node, axis, 0, p.low));
    }

    const FenceLimit &m_limit;
    const Length m_kerf;
    const std::array<bool, 2> m_outer;
    const PackedSheet &m_s;
    const int m_panel;
    std::vector<Cut> &m_cuts;
};

/// Moves everything in the subtree of node n away from its low edge (axis
/// 0 = x, 1 = y). The waste at the high edge gets smaller by the distance.
/// Returns false if there is not enough of it; the sheet is then unusable.
bool shiftContents(PackedSheet &s, int n, int axis, Length distance)
{
    auto start = [axis](Rect &r) -> Length & {
        return axis == 0 ? r.x : r.y;
    };
    auto size = [axis](Rect &r) -> Length & {
        return axis == 0 ? r.w : r.h;
    };
    const Length end = start(s.nodes[n].r) + size(s.nodes[n].r);
    std::vector<int> stack = {n};
    while (!stack.empty()) {
        Node &node = s.nodes[stack.back()];
        stack.pop_back();
        const bool atEnd = start(node.r) + size(node.r) == end;
        start(node.r) += distance;
        if (atEnd) {
            size(node.r) -= distance;
            if (size(node.r) <= 0) {
                return false;
            }
        }
        if (node.placement >= 0) {
            Rect &r = s.placements[node.placement].rect;
            start(r) += distance;
            if (start(r) + size(r) > end) {
                return false;
            }
        }
        if (node.cut == (axis == 0 ? 2 : 1)) {
            node.pos += distance;
            if (node.pos >= end) {
                return false;
            }
        }
        for (int child : node.child) {
            if (node.cut != 0 && child >= 0) {
                stack.push_back(child);
            }
        }
    }
    return true;
}

qsizetype guideRailCuts(const std::vector<Cut> &cuts)
{
    return std::count_if(cuts.begin(), cuts.end(), [](const Cut &c) {
        return c.method == CutMethod::GuideRail;
    });
}

/// Cuts of node n (a panel or the whole sheet) in sawing order. raw: the
/// piece with its rough edges. If the low edge has too little allowance to cut
/// it off as a strip, the parts are moved into the waste on the other side
/// where that saves cuts with the guide rail. outer: see FenceSequencer.
std::vector<Cut> fenceCuts(const Project &project, PackedSheet &s, int n, int panel, const Rect &raw, const std::array<bool, 2> &outer)
{
    // Without a limit every distance is possible.
    const FenceLimit limit = project.fence.enabled ? project.fence : FenceLimit{true, std::numeric_limits<Length>::max(), 0};
    auto run = [&](const PackedSheet &sheet) {
        const Rect &r = sheet.nodes[n].r;
        std::vector<Cut> cuts;
        FenceSequencer(limit, project.kerf, sheet, panel, outer, cuts)
            .process(n, {{{r.x - raw.x, raw.x + raw.w - r.x - r.w}, {r.y - raw.y, raw.y + raw.h - r.y - r.h}}});
        return cuts;
    };
    std::vector<Cut> best = run(s);
    if (guideRailCuts(best) == 0) {
        return best;
    }
    const PackedSheet original = s;
    const Rect &r = original.nodes[n].r;
    const std::array<Length, 2> allowance = {r.x - raw.x, r.y - raw.y};
    const Length strip = project.fence.minStrip + project.kerf;
    for (int axes = 1; axes <= 3 && guideRailCuts(best) > 0; ++axes) {
        PackedSheet moved = original;
        bool ok = true;
        for (int axis = 0; axis < 2; ++axis) {
            if (axes & (1 << axis)) {
                ok = ok && allowance[axis] > 0 && allowance[axis] < strip && shiftContents(moved, n, axis, strip - allowance[axis]);
            }
        }
        if (!ok) {
            continue;
        }
        std::vector<Cut> cuts = run(moved);
        if (guideRailCuts(cuts) < guideRailCuts(best)) {
            best = std::move(cuts);
            s = std::move(moved);
        }
    }
    return best;
}

/// Fence setting of a cut for counting changes. Measured cuts always need a
/// new setting; guide rail and rough cuts do not use the fence (0).
int countFenceChanges(const std::vector<Cut> &cuts)
{
    int changes = 0;
    Length current = 0;
    for (const Cut &c : cuts) {
        if (c.rough || c.method == CutMethod::GuideRail || c.fence <= 0) {
            continue;
        }
        if (c.measure > 0 || c.fence != current) {
            ++changes;
        }
        current = c.measure > 0 ? 0 : c.fence;
    }
    return changes;
}

/// Follows a sequence of cuts and keeps the pieces they produce.
class CutReplay
{
public:
    struct Piece {
        Rect r;
        int from = -1; ///< index of the cut that produced it, -1: the whole
    };

    explicit CutReplay(const Rect &whole)
        : m_pieces{Piece{whole, -1}}
    {
    }

    /// Cuts the piece the cut runs through and returns it as it was before,
    /// or nothing if there is no such piece.
    std::optional<Piece> apply(const Cut &c, int index, Length kerf)
    {
        const Length middle = (c.vertical ? c.y : c.x) + c.length / 2;
        // If only a sliver narrower than the kerf is cut off the low edge, the
        // cut starts beside the piece and only its kerf reaches into it.
        auto find = [&](Length reach) {
            return std::find_if(m_pieces.begin(), m_pieces.end(), [&](const Piece &p) {
                const Rect &r = p.r;
                return c.vertical ? c.x + reach > r.x && c.x < r.x + r.w && middle > r.y && middle < r.y + r.h
                                  : c.y + reach > r.y && c.y < r.y + r.h && middle > r.x && middle < r.x + r.w;
            });
        };
        auto it = find(0);
        if (it == m_pieces.end() && !c.trim) {
            it = find(kerf);
        }
        if (it == m_pieces.end()) {
            return std::nullopt;
        }
        const Piece piece = *it;
        const Rect &r = piece.r;
        m_pieces.erase(it);
        const Length size = c.vertical ? r.w : r.h;
        const Length pos = c.vertical ? c.x - r.x : c.y - r.y;
        const bool lowTrim = c.trim && pos == c.offset;
        const Length after = c.trim ? pos : pos + kerf;
        auto add = [&](Length a, Length b) {
            if (b > a) {
                m_pieces.push_back(Piece{c.vertical ? Rect{r.x + a, r.y, b - a, r.h} : Rect{r.x, r.y + a, r.w, b - a}, index});
            }
        };
        if (!lowTrim) {
            add(0, pos);
        }
        if (!c.trim || lowTrim) {
            add(after, size);
        }
        return piece;
    }

private:
    std::vector<Piece> m_pieces;
};

/// Fills Cut::piece of all cuts of a sheet.
void assignPieces(const Project &project, SheetLayout &layout)
{
    CutReplay replay(Rect{0, 0, layout.length, layout.width});
    for (size_t i = 0; i < layout.cuts.size(); ++i) {
        Cut &c = layout.cuts[i];
        if (const auto piece = replay.apply(c, int(i), c.rough ? project.preCut.kerf : project.kerf)) {
            c.piece = piece->r;
        }
    }
}

/// Reorders the cuts of one panel (or whole sheet) from index begin on, so
/// that cuts with the same fence setting follow each other. A cut only has to
/// wait for the cut that produces its piece, so e.g. all strips are cut to
/// their first piece before the fence is moved.
void groupFenceSettings(std::vector<Cut> &cuts, size_t begin, const Rect &whole, Length kerf)
{
    struct Step {
        Cut cut;
        int parent = -1;
        Length fence = 0; ///< 0: does not use the fence
        bool done = false;
    };
    CutReplay replay(whole);
    std::vector<Step> steps;
    for (size_t i = begin; i < cuts.size(); ++i) {
        const Cut &c = cuts[i];
        const int index = int(steps.size());
        Step step{c, index - 1, c.fence, false};
        const auto piece = replay.apply(c, index, kerf);
        if (!piece) {
            return; // not a plain guillotine sequence: keep the order
        }
        step.parent = piece->from;
        if (c.method == CutMethod::GuideRail) {
            step.fence = 0;
        } else if (c.trim && c.fence <= 0) {
            step.fence = (c.vertical ? piece->r.w : piece->r.h) - c.offset;
        }
        steps.push_back(step);
    }

    const int count = int(steps.size());
    auto ready = [&](int i) {
        return !steps[i].done && (steps[i].parent < 0 || steps[steps[i].parent].done);
    };
    // Number of cuts with this setting that stay blocked by other settings.
    auto blocked = [&](Length fence) {
        std::vector<bool> reached(count, false);
        int n = 0;
        for (int i = 0; i < count; ++i) { // parents come before their children
            if (steps[i].done) {
                reached[i] = true;
            } else if (steps[i].fence == fence) {
                reached[i] = steps[i].parent < 0 || reached[steps[i].parent];
                n += reached[i] ? 0 : 1;
            }
        }
        return n;
    };
    Length current = -1;
    for (int k = 0; k < count; ++k) {
        int next = -1;
        for (int i = 0; i < count && next < 0; ++i) {
            if (ready(i) && (steps[i].fence == 0 || (steps[i].fence == current && steps[i].cut.measure == 0))) {
                next = i;
            }
        }
        if (next < 0) {
            // Move the fence: preferably to a setting that is then finished.
            int fewest = 0;
            for (int i = 0; i < count; ++i) {
                if (!ready(i)) {
                    continue;
                }
                const int n = steps[i].cut.measure > 0 ? 0 : blocked(steps[i].fence);
                if (next < 0 || n < fewest) {
                    next = i;
                    fewest = n;
                }
            }
        }
        steps[next].done = true;
        if (steps[next].fence > 0) {
            current = steps[next].cut.measure > 0 ? -1 : steps[next].fence;
        }
        cuts[begin + size_t(k)] = steps[next].cut;
    }
}

/// Largest coordinate of a part edge in the subtree of node n, or -1 without
/// parts (axis 1 = y, 2 = x, like Node::cut).
Length partsEnd(const PackedSheet &s, int n, int axis)
{
    if (n < 0) {
        return -1;
    }
    const Node &node = s.nodes[n];
    if (node.placement >= 0) {
        const Rect &r = s.placements[node.placement].rect;
        return axis == 2 ? r.x + r.w : r.y + r.h;
    }
    return std::max(partsEnd(s, node.child[0], axis), partsEnd(s, node.child[1], axis));
}

/// Shortens the subtree of node n so that it ends at end. No part may lie
/// beyond that. Cuts that only separated waste there are removed.
void clipSubtree(PackedSheet &s, int n, int axis, Length end)
{
    // A cut at or behind the new end is no longer needed: its low piece
    // takes the place of the node.
    while (s.nodes[n].cut == axis && s.nodes[n].pos >= end) {
        const int depth = s.nodes[n].depth;
        s.nodes[n] = Node(s.nodes[s.nodes[n].child[0]]);
        s.nodes[n].depth = depth;
    }
    Node &node = s.nodes[n];
    (axis == 2 ? node.r.w : node.r.h) = end - (axis == 2 ? node.r.x : node.r.y);
    if (node.cut == 0) {
        return;
    }
    for (int i = node.cut == axis ? 1 : 0; i < 2; ++i) {
        int &child = node.child[i];
        if (child < 0) {
            continue;
        }
        const Rect &r = s.nodes[child].r;
        if ((axis == 2 ? r.x : r.y) >= end) {
            child = -1; // only a sliver is left
        } else {
            clipSubtree(s, child, axis, end);
        }
    }
}

/// Moves rough cuts with only waste behind them to the parts, so that the
/// waste stays in one piece and the panels get smaller. Returns false if
/// nothing changed.
bool tightenRoughCuts(PackedSheet &s)
{
    bool changed = false;
    std::vector<int> stack = {0};
    while (!stack.empty()) {
        const int n = stack.back();
        stack.pop_back();
        if (n < 0 || !s.nodes[n].rough) {
            continue;
        }
        const int axis = s.nodes[n].cut;
        const auto [piece, waste] = s.nodes[n].child;
        const Length end = partsEnd(s, piece, axis);
        const Length distance = s.nodes[n].pos - end;
        if (end >= 0 && distance > 0 && waste >= 0 && s.nodes[waste].isFreeLeaf()) {
            clipSubtree(s, piece, axis, end);
            s.nodes[n].pos = end;
            Rect &r = s.nodes[waste].r;
            (axis == 2 ? r.x : r.y) -= distance;
            (axis == 2 ? r.w : r.h) += distance;
            changed = true;
        }
        stack.push_back(waste);
        stack.push_back(piece);
    }
    return changed;
}

/// Moves panels from the middle of the sheet to its edge: if a piece lies
/// between a rough cut and waste that reaches the edge of the usable area u,
/// the two change places. The panel then has a straight outer edge.
void movePanelsOutwards(PackedSheet &s, const Rect &u)
{
    for (Node &node : s.nodes) {
        if (!node.rough || node.child[0] < 0 || node.child[1] < 0) {
            continue;
        }
        const bool x = node.cut == 2;
        const Length low = x ? node.r.x : node.r.y;
        const Length high = low + (x ? node.r.w : node.r.h);
        const bool middle = low > (x ? u.x : u.y) && high == (x ? u.x + u.w : u.y + u.h);
        if (!middle || !s.nodes[node.child[1]].isFreeLeaf() || !hasPlacement(s, node.child[0])) {
            continue;
        }
        const auto [piece, waste] = node.child;
        const Length pieceSize = x ? s.nodes[piece].r.w : s.nodes[piece].r.h;
        const Length wasteSize = x ? s.nodes[waste].r.w : s.nodes[waste].r.h;
        translateSubtree(s, waste, node.cut, -((x ? s.nodes[waste].r.x : s.nodes[waste].r.y) - low));
        translateSubtree(s, piece, node.cut, high - pieceSize - low);
        node.pos = low + wasteSize;
        node.child = {waste, piece};
    }
}

/// Mirrors the contents of node n (a panel) inside its rectangle along the
/// axis (0 = x, 1 = y), together with its cuts from index begin on. The cut
/// positions in the tree are not updated: call it when the cuts are done.
void mirrorPanel(PackedSheet &s, int n, int axis, Length kerf, std::vector<Cut> &cuts, size_t begin)
{
    const Rect panel = s.nodes[n].r;
    const Length sum = axis == 0 ? 2 * panel.x + panel.w : 2 * panel.y + panel.h;
    auto mirror = [&](Rect &r) {
        if (axis == 0) {
            r.x = sum - r.x - r.w;
        } else {
            r.y = sum - r.y - r.h;
        }
    };
    std::vector<int> stack = {n};
    while (!stack.empty()) {
        const int i = stack.back();
        stack.pop_back();
        if (i < 0) {
            continue;
        }
        Node &node = s.nodes[i];
        mirror(node.r);
        if (node.placement >= 0) {
            mirror(s.placements[node.placement].rect);
        }
        stack.insert(stack.end(), node.child.begin(), node.child.end());
    }
    for (size_t i = begin; i < cuts.size(); ++i) {
        Cut &c = cuts[i];
        Length &start = axis == 0 ? c.x : c.y;
        if (c.vertical != (axis == 0)) {
            start = sum - start - c.length;
        } else {
            // The position of a cut is the low side of the kerf, but that of a
            // trim cut the finished edge.
            start = sum - start - (c.trim ? 0 : kerf);
        }
    }
}

/// Fills cuts and rough panels of a layout from the cut tree.
void buildCuts(const Project &project, const StockSheet &st, PackedSheet &s, SheetLayout &layout)
{
    std::vector<Cut> &cuts = layout.cuts;
    const Rect &u = layout.usable;
    movePanelsOutwards(s, u);

    // The sheet edges are trimmed on the panels, not on the whole sheet.
    const Rect outer{0, 0, st.length, st.width};
    const Length tol = project.preCut.tolerance;
    // The cut tree holds the clean sizes after trimming. The piece the hand
    // saw has to leave is larger by the inaccuracy on every rough edge, that
    // is every edge not on the usable sheet boundary. Edges on the boundary
    // keep the trim of the sheet.
    auto untrimmed = [&](const Rect &r) {
        const Length x0 = r.x > u.x ? std::max(u.x, r.x - tol) : outer.x;
        const Length y0 = r.y > u.y ? std::max(u.y, r.y - tol) : outer.y;
        const Length x1 = r.x + r.w < u.x + u.w ? std::min(u.x + u.w, r.x + r.w + tol) : outer.x + outer.w;
        const Length y1 = r.y + r.h < u.y + u.h ? std::min(u.y + u.h, r.y + r.h + tol) : outer.y + outer.h;
        return Rect{x0, y0, x1 - x0, y1 - y0};
    };
    auto roughCut = [&](const Node &node) {
        const Rect r = untrimmed(node.r);
        Cut c;
        c.level = node.depth;
        c.rough = true;
        c.vertical = node.cut == 2;
        if (c.vertical) {
            c.x = std::min(node.pos + tol, r.x + r.w);
            c.y = r.y;
            c.length = r.h;
            c.offset = c.x - r.x;
        } else {
            c.x = r.x;
            c.y = std::min(node.pos + tol, r.y + r.h);
            c.length = r.w;
            c.offset = c.y - r.y;
        }
        c.fence = c.offset;
        return c;
    };

    // Two phases: first all rough cuts (hand saw), then each panel on the
    // table saw. Without rough cuts the whole sheet is the only piece.
    std::vector<int> panels;
    std::vector<int> stack = {0};
    while (!stack.empty()) {
        const int i = stack.back();
        stack.pop_back();
        const Node &node = s.nodes[i];
        if (node.cut != 0 && node.rough) {
            cuts.push_back(roughCut(node));
            if (node.child[1] >= 0) {
                stack.push_back(node.child[1]);
            }
            if (node.child[0] >= 0) {
                stack.push_back(node.child[0]);
            }
        } else if (hasPlacement(s, i)) {
            panels.push_back(i);
        }
    }
    for (int n : panels) {
        const Rect r = s.nodes[n].r;
        const Rect raw = untrimmed(r);
        int panel = -1;
        if (s.nodes[0].rough) {
            panel = int(layout.roughPanels.size());
            layout.roughPanels.push_back(raw);
        }
        const size_t begin = cuts.size();
        // The parts lie at the low edges. If only the high edge is an edge of
        // the sheet, the panel is planned mirrored: the parts then lie at the
        // straight outer edge, and the waste beside the rough cut, which often
        // needs no trimming then.
        const std::array<bool, 2> lowOuter = {r.x == u.x, r.y == u.y};
        const std::array<bool, 2> flip = {!lowOuter[0] && r.x + r.w == u.x + u.w, !lowOuter[1] && r.y + r.h == u.y + u.h};
        Rect planned = raw;
        if (flip[0]) {
            planned.x = 2 * r.x + r.w - raw.x - raw.w;
        }
        if (flip[1]) {
            planned.y = 2 * r.y + r.h - raw.y - raw.h;
        }
        std::vector<Cut> panelCuts = fenceCuts(project, s, n, panel, planned, {lowOuter[0] || flip[0], lowOuter[1] || flip[1]});
        if (!project.fence.enabled) {
            for (Cut &c : panelCuts) {
                if (c.trim) {
                    // Without a limit a trim is only given as the width to take off.
                    c.method = CutMethod::Fence;
                    c.fence = 0;
                }
            }
        }
        cuts.insert(cuts.end(), panelCuts.begin(), panelCuts.end());
        if (project.options.objective == Objective::MinimizeFenceChanges) {
            groupFenceSettings(cuts, begin, planned, project.kerf);
        }
        // fenceCuts() may have moved the low edge of the contents; mirror
        // around the panel as it was.
        s.nodes[n].r = r;
        for (int axis = 0; axis < 2; ++axis) {
            if (flip[axis]) {
                mirrorPanel(s, n, axis, project.kerf, cuts, begin);
            }
        }
    }
}

} // namespace

QString panelLabel(int index)
{
    QString label;
    ++index;
    while (index > 0) {
        --index;
        label.prepend(QChar(u'A' + index % 26));
        index /= 26;
    }
    return label;
}

Area SheetLayout::partsArea() const
{
    Area a = 0;
    for (const auto &p : placements) {
        a += p.rect.area();
    }
    return a;
}

Area SheetLayout::offcutArea() const
{
    Area a = 0;
    for (const auto &r : offcuts) {
        a += r.area();
    }
    return a;
}

Length SheetLayout::cutLength() const
{
    Length l = 0;
    for (const auto &c : cuts) {
        l += c.length;
    }
    return l;
}

double SheetLayout::usage() const
{
    const Area total = length * width;
    return total > 0 ? double(partsArea()) / double(total) : 0.0;
}

Solution Optimizer::optimize(const Project &project)
{
    return optimize(project, Control{});
}

Solution Optimizer::optimize(const Project &project, const Control &control)
{
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    const int timeLimit = project.options.timeLimitMs;
    const std::atomic<bool> noCancel{false};
    const std::atomic<bool> &cancel = control.cancel ? *control.cancel : noCancel;
    const int threads = control.threads > 0 ? control.threads : int(std::max(1u, std::thread::hardware_concurrency()));

    auto timeUp = [&] {
        return timeLimit > 0 && std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count() >= timeLimit;
    };

    Solution solution;
    std::map<int, int> unplaced; // partIndex -> count

    // Build groups of items and stock sheets: parts go only on sheets of the
    // same material and thickness (unless materials are ignored).
    std::vector<Group> groups;
    QHash<QString, int> groupOfMaterial;
    auto keyFor = [&](const QString &material, Length thickness) {
        return project.options.considerMaterial ? materialKey(material) + QLatin1Char('|') + QString::number(thickness) : QString();
    };
    auto groupFor = [&](const QString &key) -> int {
        auto it = groupOfMaterial.find(key);
        if (it != groupOfMaterial.end()) {
            return *it;
        }
        groups.emplace_back();
        groupOfMaterial.insert(key, int(groups.size()) - 1);
        return int(groups.size()) - 1;
    };
    for (size_t pi = 0; pi < project.parts.size(); ++pi) {
        const Part &part = project.parts[pi];
        if (!part.enabled || part.quantity < 1) {
            continue;
        }
        if (part.length <= 0 || part.width <= 0) {
            // Incomplete table rows are ignored rather than reported as unplaced.
            continue;
        }
        const CutSize cs = cutSize(part, project);
        if (cs.length <= 0 || cs.width <= 0) {
            unplaced[int(pi)] += part.quantity;
            continue;
        }
        Group &g = groups[groupFor(keyFor(part.material, effectiveThickness(part, project)))];
        for (int q = 0; q < part.quantity; ++q) {
            g.items.push_back(Item{int(pi), q, cs.length, cs.width, part.grain});
        }
    }
    for (size_t si = 0; si < project.sheets.size(); ++si) {
        const StockSheet &s = project.sheets[si];
        if (!s.enabled || validateSheet(s) != Problem::None) {
            continue;
        }
        const QString key = keyFor(s.material, effectiveThickness(s, project));
        auto it = groupOfMaterial.find(key);
        if (it != groupOfMaterial.end()) {
            groups[*it].stock.push_back(int(si));
        }
    }

    // Plan the work for progress reporting.
    const int randomRuns = std::max(0, project.options.randomRuns);
    const int localSearchIterations = randomRuns;
    std::vector<std::vector<RunConfig>> detConfigs(groups.size());
    int total = 0;
    for (size_t gi = 0; gi < groups.size(); ++gi) {
        if (groups[gi].stock.empty() || groups[gi].items.empty()) {
            continue;
        }
        detConfigs[gi] = deterministicConfigs(project, groups[gi]);
        total += int(detConfigs[gi].size()) + randomRuns + localSearchIterations + std::max(0, project.options.generations) * 24;
    }
    std::atomic<int> done{0};
    auto tick = [&](int n = 1) {
        const int d = done.fetch_add(n) + n;
        if (control.progress) {
            control.progress(std::min(d, total), total);
        }
    };

    std::atomic<bool> stop{false};
    for (size_t gi = 0; gi < groups.size(); ++gi) {
        const Group &g = groups[gi];
        if (g.items.empty()) {
            continue;
        }
        if (g.stock.empty()) {
            for (const Item &it : g.items) {
                unplaced[it.partIndex] += 1;
            }
            continue;
        }
        const Packer packer(project, g);

        // Phase 1: deterministic sorted runs and seeded random runs, in parallel.
        const std::vector<RunConfig> &det = detConfigs[gi];
        std::vector<int> stockChoices = {-1};
        if (project.options.singleSheetSize && g.stock.size() > 1) {
            stockChoices.clear();
            for (size_t i = 0; i < g.stock.size(); ++i) {
                stockChoices.push_back(int(i));
            }
        }
        const int nRuns = int(det.size()) + randomRuns;
        struct Eval {
            Search search;
            Score score;
            bool operator<(const Eval &o) const
            {
                return std::tie(search, score) < std::tie(o.search, o.score);
            }
        };
        std::vector<std::optional<Eval>> scores(nRuns);
        auto configFor = [&](int i) {
            return i < int(det.size()) ? det[i] : randomConfig(project, g, stockChoices, project.options.seed + quint32(gi) * 7919u, i - int(det.size()));
        };
        parallelFor(nRuns, threads, stop, [&](int i) {
            if (cancel.load(std::memory_order_relaxed)) {
                stop = true;
                return;
            }
            if (i >= int(det.size()) && timeUp()) {
                return;
            }
            const RunResult r = packer.run(configFor(i));
            scores[i] = Eval{r.search, r.score};
            tick();
        });
        solution.runs += int(std::count_if(scores.begin(), scores.end(), [](const auto &s) {
            return s.has_value();
        }));

        int bestIdx = -1;
        int guideIdx = -1;
        for (int i = 0; i < nRuns; ++i) {
            if (!scores[i]) {
                continue;
            }
            if (bestIdx < 0 || scores[i]->score < scores[bestIdx]->score) {
                bestIdx = i;
            }
            if (guideIdx < 0 || *scores[i] < *scores[guideIdx]) {
                guideIdx = i;
            }
        }
        if (bestIdx < 0) {
            // Cancelled before anything ran: fall back to the first configuration.
            bestIdx = 0;
            guideIdx = 0;
        }
        RunConfig bestCfg = configFor(bestIdx);
        RunResult best = packer.run(bestCfg);
        // The improvement search follows the search key; the best result by
        // score is kept along the way.
        RunConfig guideCfg = configFor(guideIdx);
        RunResult guide = packer.run(guideCfg);
        auto guideLess = [](const Search &as, const Score &a, const Search &bs, const Score &b) {
            return std::tie(as, a) < std::tie(bs, b);
        };

        // Phase 2: local search on the order (swap two items), from several
        // starting points: the best run by search key and, with pre-cutting,
        // the best runs that split large sheets into table saw panels. Each
        // chain keeps its way of splitting, so that layouts with few rough
        // cuts get a chance to become as dense as the others.
        if (g.items.size() > 1) {
            std::vector<int> starts = {guideIdx};
            if (project.preCut.enabled) {
                int presplitIdx = -1;
                int panelsIdx = -1;
                int adaptiveIdx = -1;
                for (int i = 0; i < nRuns; ++i) {
                    if (!scores[i]) {
                        continue;
                    }
                    const RunConfig c = configFor(i);
                    int &slot = c.adaptive ? adaptiveIdx : (c.presplit > 0 ? presplitIdx : (c.panels ? panelsIdx : guideIdx));
                    if (&slot != &guideIdx && (slot < 0 || *scores[i] < *scores[slot])) {
                        slot = i;
                    }
                }
                for (int i : {adaptiveIdx, presplitIdx, panelsIdx}) {
                    if (i >= 0 && i != guideIdx) {
                        starts.push_back(i);
                    }
                }
            }
            struct Chain {
                RunConfig guideCfg;
                RunResult guide;
                RunConfig bestCfg;
                RunResult best;
                int runs = 0;
                bool started = false;
            };
            std::vector<Chain> chains(starts.size());
            parallelFor(int(starts.size()), threads, stop, [&](int c) {
                Chain &ch = chains[c];
                ch.guideCfg = configFor(starts[c]);
                ch.guide = packer.run(ch.guideCfg);
                ch.bestCfg = ch.guideCfg;
                ch.best = ch.guide;
                ch.started = true;
                std::mt19937 rng(project.options.seed * 97u + quint32(gi) + 1u + quint32(c) * 7u);
                for (int it = 0; it < localSearchIterations; ++it) {
                    if (cancel.load(std::memory_order_relaxed) || timeUp()) {
                        break;
                    }
                    RunConfig cand = ch.guideCfg;
                    const size_t a = rng() % cand.order.size();
                    const size_t b = rng() % cand.order.size();
                    if (a == b) {
                        continue;
                    }
                    std::swap(cand.order[a], cand.order[b]);
                    RunResult r = packer.run(cand);
                    ++ch.runs;
                    if (r.score < ch.best.score) {
                        ch.best = r;
                        ch.bestCfg = cand;
                    }
                    if (!guideLess(ch.guide.search, ch.guide.score, r.search, r.score)) {
                        ch.guide = std::move(r);
                        ch.guideCfg = std::move(cand);
                    }
                    if (c == 0) {
                        tick();
                    }
                }
            });
            for (Chain &ch : chains) {
                solution.runs += ch.runs;
                if (ch.started && ch.best.score < best.score) {
                    best = std::move(ch.best);
                    bestCfg = std::move(ch.bestCfg);
                }
            }
            if (!chains.empty() && chains.front().started) {
                guide = std::move(chains.front().guide);
                guideCfg = std::move(chains.front().guideCfg);
            }
        }

        // Phase 3: genetic improvement search. The population starts with the
        // best runs of phase 1; children combine the orders of two parents
        // (order crossover) and get a random swap. All random choices are
        // made before the parallel evaluation, so results are deterministic.
        const int generations = std::max(0, project.options.generations);
        if (generations > 0 && g.items.size() > 2 && !cancel.load() && !timeUp()) {
            constexpr int kPopulation = 24;
            std::vector<int> ranked;
            for (int i = 0; i < nRuns; ++i) {
                if (scores[i]) {
                    ranked.push_back(i);
                }
            }
            std::stable_sort(ranked.begin(), ranked.end(), [&](int a, int b) {
                return *scores[a] < *scores[b];
            });
            struct Individual {
                RunConfig cfg;
                Search search;
                Score score;
            };
            std::vector<Individual> population;
            population.push_back({guideCfg, guide.search, guide.score});
            population.push_back({bestCfg, best.search, best.score});
            for (int i = 0; i < int(ranked.size()) && int(population.size()) < kPopulation; ++i) {
                population.push_back({configFor(ranked[i]), scores[ranked[i]]->search, scores[ranked[i]]->score});
            }
            Score bestGa = best.score;
            RunConfig bestGaCfg = bestCfg;
            std::mt19937 rng(project.options.seed * 131u + quint32(gi) * 17u + 5u);
            const size_t n = g.items.size();
            for (int gen = 0; gen < generations; ++gen) {
                if (cancel.load(std::memory_order_relaxed) || timeUp()) {
                    break;
                }
                auto pick = [&]() -> const Individual & {
                    const Individual &a = population[rng() % population.size()];
                    const Individual &b = population[rng() % population.size()];
                    return !guideLess(b.search, b.score, a.search, a.score) ? a : b;
                };
                std::vector<Individual> children(kPopulation);
                for (auto &child : children) {
                    const Individual &pa = pick();
                    const Individual &pb = pick();
                    child.cfg = pa.cfg;
                    // Order crossover: keep a slice of parent a, fill the rest in the order of parent b.
                    size_t lo = rng() % n;
                    size_t hi = rng() % n;
                    if (lo > hi) {
                        std::swap(lo, hi);
                    }
                    std::vector<char> used(n, 0);
                    for (size_t k = lo; k <= hi; ++k) {
                        used[pa.cfg.order[k]] = 1;
                    }
                    size_t pos = 0;
                    for (int v : pb.cfg.order) {
                        if (used[v]) {
                            continue;
                        }
                        if (pos == lo) {
                            pos = hi + 1;
                        }
                        child.cfg.order[pos++] = v;
                    }
                    if (rng() % 2 == 0) {
                        std::swap(child.cfg.order[rng() % n], child.cfg.order[rng() % n]);
                    }
                    if (!child.cfg.wanted.empty() && rng() % 3 == 0) {
                        child.cfg.wanted[rng() % child.cfg.wanted.size()] = randomWanted(rng);
                    }
                    if (rng() % 8 == 0) {
                        child.cfg.split = kSplits[rng() % kSplits.size()];
                    }
                    if (project.preCut.enabled && rng() % 8 == 0) {
                        child.cfg.panels = !child.cfg.panels;
                    }
                    if (project.preCut.enabled && rng() % 8 == 0) {
                        child.cfg.presplit = int(rng() % 9);
                    }
                    if (project.preCut.enabled && rng() % 8 == 0) {
                        child.cfg.adaptive = !child.cfg.adaptive;
                    }
                }
                parallelFor(kPopulation, threads, stop, [&](int i) {
                    const RunResult r = packer.run(children[i].cfg);
                    children[i].search = r.search;
                    children[i].score = r.score;
                });
                for (const auto &c : children) {
                    if (c.score < bestGa) {
                        bestGa = c.score;
                        bestGaCfg = c.cfg;
                    }
                }
                solution.runs += kPopulation;
                tick(kPopulation);
                for (auto &c : children) {
                    population.push_back(std::move(c));
                }
                std::stable_sort(population.begin(), population.end(), [&](const Individual &a, const Individual &b) {
                    return guideLess(a.search, a.score, b.search, b.score);
                });
                population.resize(kPopulation);
            }
            if (bestGa < best.score) {
                bestCfg = bestGaCfg;
                best = packer.run(bestCfg);
            }
        }

        // Phase 4, lowest cost only: try to fit all parts on cheaper sets of
        // sheets. With a fixed set the parts left over show how close a run
        // is, which the price of the used sheets alone does not.
        if (project.options.objective == Objective::MinimizeCost && best.unplaced.empty() && generations > 0) {
            // The other groups need some of the time as well.
            const auto phaseStart = Clock::now();
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(phaseStart - start).count();
            const qint64 budget = std::max<qint64>(0, timeLimit - elapsed) / qint64(groups.size() - gi);
            auto phaseOver = [&] {
                return cancel.load(std::memory_order_relaxed)
                    || (timeLimit > 0 && std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - phaseStart).count() >= budget);
            };
            constexpr int kSets = 24; // sets that are searched thoroughly
            const int iterations = std::max(8000, generations * 80);
            const std::vector<RunConfig> &starts = detConfigs[gi];
            for (int round = 0; !phaseOver(); ++round) {
                const std::vector<std::vector<int>> sets = cheaperSheetSets(project, g, packer, best, packer.cost(best));
                struct Attempt {
                    RunConfig cfg;
                    RunResult result;
                    bool done = false;
                };
                std::vector<Attempt> attempts(sets.size());
                parallelFor(int(sets.size()), threads, stop, [&](int i) {
                    Attempt &a = attempts[i];
                    for (size_t c = 0; c < starts.size() && !phaseOver(); ++c) {
                        RunConfig cfg = starts[c];
                        cfg.limit = sets[i];
                        RunResult r = packer.run(cfg);
                        if (!a.done || r.score < a.result.score) {
                            a.cfg = std::move(cfg);
                            a.result = std::move(r);
                            a.done = true;
                        }
                    }
                });
                std::erase_if(attempts, [](const Attempt &a) {
                    return !a.done;
                });
                std::stable_sort(attempts.begin(), attempts.end(), [](const Attempt &a, const Attempt &b) {
                    return a.result.score[1] < b.result.score[1]; // area left over
                });
                if (attempts.empty()) {
                    break;
                }
                // Several searches with other random numbers if there are few sets.
                const int nSets = std::min(int(attempts.size()), kSets);
                const int nChains = std::max(nSets, 8);
                std::vector<Attempt> chains(nChains);
                parallelFor(nChains, threads, stop, [&](int c) {
                    Attempt &a = chains[c];
                    a = attempts[c % nSets];
                    std::mt19937 rng(project.options.seed * 193u + quint32(gi) * 29u + quint32(round) * 1009u + quint32(c) * 13u + 11u);
                    for (int it = 0; it < iterations && !a.result.unplaced.empty() && !phaseOver(); ++it) {
                        RunConfig cfg = a.cfg;
                        mutate(cfg, rng);
                        RunResult r = packer.run(cfg);
                        if (r.score[1] <= a.result.score[1]) {
                            a.cfg = std::move(cfg);
                            a.result = std::move(r);
                        }
                    }
                });
                int found = -1;
                for (int c = 0; c < nChains; ++c) {
                    if (chains[c].result.score < best.score && (found < 0 || chains[c].result.score < chains[found].result.score)) {
                        found = c;
                    }
                }
                if (found < 0) {
                    break;
                }
                best = std::move(chains[found].result);
                bestCfg = std::move(chains[found].cfg);
            }

            // The set is settled now: look for a plan with fewer cuts on it.
            struct Chain {
                RunConfig cfg;
                RunResult result;
            };
            std::vector<Chain> chains(8, Chain{bestCfg, best});
            parallelFor(int(chains.size()), threads, stop, [&](int c) {
                Chain &ch = chains[c];
                std::mt19937 rng(project.options.seed * 389u + quint32(gi) * 41u + quint32(c) * 17u + 23u);
                for (int it = 0; it < iterations / 4 && !phaseOver(); ++it) {
                    RunConfig cfg = ch.cfg;
                    mutate(cfg, rng);
                    RunResult r = packer.run(cfg);
                    if (r.score <= ch.result.score) {
                        ch.cfg = std::move(cfg);
                        ch.result = std::move(r);
                    }
                }
            });
            for (Chain &ch : chains) {
                if (ch.result.score < best.score) {
                    best = std::move(ch.result);
                    bestCfg = std::move(ch.cfg);
                }
            }
        }

        // Convert the best run into sheet layouts.
        for (PackedSheet &ps : best.sheets) {
            const int stockIndex = g.stock[ps.stockPos];
            const StockSheet &st = project.sheets[stockIndex];
            auto layoutOf = [&](PackedSheet &sheet) {
                groupEqualPieces(sheet, project.kerf, project.preCut.gap());
                SheetLayout l;
                l.stockIndex = stockIndex;
                l.length = st.length;
                l.width = st.width;
                l.usable = packer.usable(stockIndex);
                buildCuts(project, st, sheet, l); // may move parts into the waste
                return l;
            };
            // Rough cuts as close to the parts as possible, unless a limited
            // fence then needs more cuts with the guide rail: it may need some
            // waste beside the parts (see fenceCuts()).
            PackedSheet tight = ps;
            SheetLayout layout = layoutOf(ps);
            if (tightenRoughCuts(tight)) {
                Packer::pruneEmptyRoughCuts(tight); // drops the nodes that were cut away
                SheetLayout l = layoutOf(tight);
                if (guideRailCuts(l.cuts) <= guideRailCuts(layout.cuts)) {
                    ps = std::move(tight);
                    layout = std::move(l);
                }
            }
            layout.placements = ps.placements;
            for (const Node &n : ps.nodes) {
                if (n.isFreeLeaf()) {
                    layout.offcuts.push_back(n.r);
                }
            }
            assignPieces(project, layout);
            solution.sheets.push_back(std::move(layout));
        }
        for (int idx : best.unplaced) {
            unplaced[g.items[idx].partIndex] += 1;
        }
    }

    for (const auto &[partIndex, count] : unplaced) {
        solution.unplaced.push_back(UnplacedPart{partIndex, count});
    }
    LinearOptimizer::optimize(project, solution, cancel);
    solution.cancelled = cancel.load();
    solution.stats = computeStatistics(project, solution);
    if (control.progress && !solution.cancelled) {
        control.progress(total, total);
    }
    return solution;
}

Statistics Optimizer::computeStatistics(const Project &project, const Solution &solution)
{
    Statistics st;
    std::vector<Length> fences;
    st.sheetCount = int(solution.sheets.size());
    for (const auto &s : solution.sheets) {
        const Area sheetArea = s.length * s.width;
        st.sheetArea += sheetArea;
        st.trimArea += sheetArea - s.usable.area();
        st.partsArea += s.partsArea();
        st.offcutArea += s.offcutArea();
        st.cutCount += int(s.cuts.size());
        st.cutLength += s.cutLength();
        st.partCount += int(s.placements.size());
        if (s.stockIndex >= 0 && s.stockIndex < int(project.sheets.size())) {
            if (const double price = project.sheets[s.stockIndex].price; price > 0) {
                st.materialCost += price;
                st.hasCost = true;
            }
        }
        st.fenceChanges += countFenceChanges(s.cuts);
        for (const auto &c : s.cuts) {
            if (c.rough) {
                ++st.roughCutCount;
                st.roughCutLength += c.length;
                st.toleranceArea += c.length * 2 * project.preCut.tolerance;
            } else if (c.method == CutMethod::GuideRail) {
                ++st.guideRailCuts;
            } else if (c.fence > 0) {
                fences.push_back(c.fence);
            }
        }
        for (const auto &p : s.placements) {
            if (p.partIndex < 0 || p.partIndex >= int(project.parts.size())) {
                continue;
            }
            if (project.preCut.enabled && !project.preCut.fits(p.rect.w, p.rect.h)) {
                ++st.oversizedCount;
            }
            const Part &part = project.parts[p.partIndex];
            for (int e = 0; e < EdgeCount; ++e) {
                if (part.edges[e].isEmpty() || !project.edgeBand(part.edges[e])) {
                    continue;
                }
                const Length edgeLength = (e == EdgeL1 || e == EdgeL2) ? part.length : part.width;
                st.edgeBandLength[part.edges[e]] += edgeLength;
            }
        }
    }
    st.kerfArea = st.sheetArea - st.partsArea - st.offcutArea - st.trimArea;
    for (const auto &s : solution.sheets) {
        for (const Rect &o : s.offcuts) {
            if (isUsableOffcut(o.w, o.h, project)) {
                ++st.usableOffcutCount;
                st.usableOffcutArea += o.area();
            }
        }
    }
    st.barCount = int(solution.bars.size());
    for (const auto &b : solution.bars) {
        st.barLength += b.length;
        st.linearPartsLength += b.used();
        st.linearPieceCount += int(b.pieces.size());
        if (b.offcut >= project.minBarOffcut) {
            st.usableBarOffcutLength += b.offcut;
        }
        if (b.stockIndex >= 0 && b.stockIndex < int(project.linearStock.size()) && project.linearStock[b.stockIndex].price > 0) {
            st.linearCost += project.linearStock[b.stockIndex].price;
            st.hasCost = true;
        }
    }
    for (const auto &u : solution.unplacedLinear) {
        st.linearUnplacedCount += u.count;
    }
    std::sort(fences.begin(), fences.end());
    st.fenceSettings = int(std::unique(fences.begin(), fences.end()) - fences.begin());
    for (const auto &[id, length] : st.edgeBandLength) {
        if (const EdgeBand *b = project.edgeBand(id); b && b->pricePerMetre > 0) {
            st.edgeBandCost += double(length) / 1e4 * b->pricePerMetre;
            st.hasCost = true;
        }
    }
    for (const auto &u : solution.unplaced) {
        st.unplacedCount += u.count;
    }
    return st;
}

} // namespace KutList
