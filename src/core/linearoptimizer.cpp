// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "linearoptimizer.h"
#include "shuffle.h"

#include <QHash>

#include <algorithm>
#include <array>
#include <climits>
#include <limits>
#include <map>
#include <random>

namespace KutList
{

namespace
{

struct Item {
    int partIndex = -1;
    int instance = 0;
    Length length = 0;
};

struct Group {
    std::vector<Item> items;
    std::vector<int> stock; ///< indices into Project::linearStock
};

struct OpenBar {
    int stockPos = -1;
    Length pos = 0; ///< start of the next piece
    Length end = 0; ///< bar length
    std::vector<int> items;
};

enum class Fit { First, Best };
enum class StockChoice { Longest, Shortest, Cheapest /* per length */ };

struct Config {
    std::vector<int> order;
    Fit fit = Fit::Best;
    StockChoice stock = StockChoice::Longest;
    /// Lowest cost only: how many bars of each kind to take before others are
    /// tried, by position in Group::stock. Empty = no such limits.
    std::vector<int> wanted = {};
};

using Score = std::array<qint64, 6>;

struct Result {
    std::vector<OpenBar> bars;
    std::vector<int> unplaced;
    Score score{};
};

class Packer
{
public:
    Packer(const Project &p, const Group &g)
        : m_p(p)
        , m_g(g)
        , m_byCost(p.options.objective == Objective::MinimizeCost)
    {
    }

    Length usable(int stockPos) const
    {
        const LinearStock &s = m_p.linearStock[m_g.stock[stockPos]];
        return s.length - s.trim;
    }

    /// Length a set of pieces needs on a bar, without the end trim.
    Length needed(const std::vector<int> &items) const
    {
        Length l = 0;
        for (int i : items) {
            l += m_g.items[i].length;
        }
        return l + m_p.kerf * Length(std::max<size_t>(items.size(), 1) - 1);
    }

    Result run(const Config &cfg) const
    {
        Result res;
        std::vector<int> remaining(m_g.stock.size());
        for (size_t i = 0; i < m_g.stock.size(); ++i) {
            const int q = m_p.linearStock[m_g.stock[i]].quantity;
            remaining[i] = q <= 0 ? INT_MAX : q;
        }
        for (int idx : cfg.order) {
            const Length len = m_g.items[idx].length;
            int best = -1;
            Length bestLeft = std::numeric_limits<Length>::max();
            for (size_t b = 0; b < res.bars.size(); ++b) {
                const OpenBar &bar = res.bars[b];
                if (bar.pos + len > bar.end) {
                    continue;
                }
                if (cfg.fit == Fit::First) {
                    best = int(b);
                    break;
                }
                const Length left = bar.end - bar.pos - len;
                if (left < bestLeft) {
                    bestLeft = left;
                    best = int(b);
                }
            }
            if (best < 0) {
                const int s = chooseStock(len, remaining, cfg, res);
                if (s < 0) {
                    res.unplaced.push_back(idx);
                    continue;
                }
                --remaining[s];
                OpenBar bar;
                bar.stockPos = s;
                bar.pos = m_p.linearStock[m_g.stock[s]].trim;
                bar.end = m_p.linearStock[m_g.stock[s]].length;
                res.bars.push_back(bar);
                best = int(res.bars.size()) - 1;
            }
            OpenBar &bar = res.bars[best];
            bar.items.push_back(idx);
            bar.pos += len + m_p.kerf;
        }
        downsize(res, remaining);
        res.score = score(res);
        return res;
    }

private:
    /// Stock for a new bar, with the wanted numbers of cfg if possible. They
    /// never override the priorities.
    int chooseStock(Length len, const std::vector<int> &remaining, const Config &cfg, const Result &res) const
    {
        const int pos = chooseStock(len, remaining, cfg.stock);
        if (pos < 0 || cfg.wanted.empty()) {
            return pos;
        }
        std::vector<int> left = cfg.wanted;
        for (const OpenBar &bar : res.bars) {
            --left[bar.stockPos];
        }
        for (size_t i = 0; i < left.size(); ++i) {
            left[i] = std::min(left[i], remaining[i]);
        }
        const int wantedPos = chooseStock(len, left, cfg.stock);
        return wantedPos >= 0 && stock(wantedPos).priority == stock(pos).priority ? wantedPos : pos;
    }

    const LinearStock &stock(int stockPos) const
    {
        return m_p.linearStock[m_g.stock[stockPos]];
    }

    /// Price in hundredths of the currency.
    qint64 price(int stockPos) const
    {
        return qRound64(stock(stockPos).price * 100.0);
    }

    int chooseStock(Length len, const std::vector<int> &remaining, StockChoice choice) const
    {
        int best = -1;
        for (size_t i = 0; i < m_g.stock.size(); ++i) {
            if (remaining[i] <= 0 || usable(int(i)) < len) {
                continue;
            }
            if (best < 0) {
                best = int(i);
                continue;
            }
            const LinearStock &a = m_p.linearStock[m_g.stock[i]];
            const LinearStock &b = m_p.linearStock[m_g.stock[best]];
            if (a.priority != b.priority) {
                if (a.priority < b.priority) {
                    best = int(i);
                }
                continue;
            }
            if (choice == StockChoice::Cheapest) {
                // Price per usable length, compared without division.
                if (price(int(i)) * usable(best) < price(best) * usable(int(i))) {
                    best = int(i);
                }
                continue;
            }
            if (choice == StockChoice::Longest ? a.length > b.length : a.length < b.length) {
                best = int(i);
            }
        }
        return best;
    }

    /// Replaces each bar by the shortest (or cheapest) available stock that still holds its pieces.
    void downsize(Result &res, std::vector<int> &remaining) const
    {
        for (OpenBar &bar : res.bars) {
            const Length need = needed(bar.items);
            int best = bar.stockPos;
            for (size_t i = 0; i < m_g.stock.size(); ++i) {
                if (int(i) == bar.stockPos || remaining[i] <= 0 || usable(int(i)) < need) {
                    continue;
                }
                const LinearStock &a = m_p.linearStock[m_g.stock[i]];
                const LinearStock &b = m_p.linearStock[m_g.stock[best]];
                if (a.priority < b.priority || (a.priority == b.priority && better(int(i), best))) {
                    best = int(i);
                }
            }
            if (best != bar.stockPos) {
                ++remaining[bar.stockPos];
                --remaining[best];
                bar.stockPos = best;
                bar.end = m_p.linearStock[m_g.stock[best]].length;
            }
        }
    }

    /// True if stock a is the better one for pieces that fit on both.
    bool better(int a, int b) const
    {
        if (m_byCost && price(a) != price(b)) {
            return price(a) < price(b);
        }
        return stock(a).length < stock(b).length;
    }

    Score score(const Result &res) const
    {
        Length unplacedLength = 0;
        for (int i : res.unplaced) {
            unplacedLength += m_g.items[i].length;
        }
        Length total = 0;
        Length largestOffcut = 0;
        qint64 cost = 0;
        for (const OpenBar &bar : res.bars) {
            total += bar.end;
            cost += m_byCost ? price(bar.stockPos) : 0;
            largestOffcut = std::max(largestOffcut, usable(bar.stockPos) - needed(bar.items));
        }
        return {qint64(res.unplaced.size()), unplacedLength, cost, total, qint64(res.bars.size()), -largestOffcut};
    }

    const Project &m_p;
    const Group &m_g;
    const bool m_byCost;
};

/// Random number of wanted bars of one kind: often none, sometimes any number.
int randomWanted(std::mt19937 &rng, int items)
{
    const int v = int(rng() % 4);
    return v == 0 ? 0 : (v == 1 ? INT_MAX : 1 + int(rng() % quint32(std::clamp(items, 1, 12))));
}

} // namespace

void LinearOptimizer::optimize(const Project &project, Solution &solution, const std::atomic<bool> &cancel)
{
    std::vector<Group> groups;
    QHash<QString, int> groupOf;
    std::map<int, int> unplaced;
    auto groupFor = [&](const QString &material) {
        const QString key = project.options.considerMaterial ? materialKey(material) : QString();
        auto it = groupOf.find(key);
        if (it != groupOf.end()) {
            return *it;
        }
        groups.emplace_back();
        groupOf.insert(key, int(groups.size()) - 1);
        return int(groups.size()) - 1;
    };
    for (size_t i = 0; i < project.linearParts.size(); ++i) {
        const LinearPart &lp = project.linearParts[i];
        if (!lp.enabled || lp.length <= 0 || lp.quantity < 1) {
            continue;
        }
        Group &g = groups[groupFor(lp.material)];
        for (int q = 0; q < lp.quantity; ++q) {
            g.items.push_back(Item{int(i), q, lp.length});
        }
    }
    for (size_t i = 0; i < project.linearStock.size(); ++i) {
        const LinearStock &s = project.linearStock[i];
        if (!s.enabled || validateLinearStock(s) != Problem::None) {
            continue;
        }
        const QString key = project.options.considerMaterial ? materialKey(s.material) : QString();
        auto it = groupOf.find(key);
        if (it != groupOf.end()) {
            groups[*it].stock.push_back(int(i));
        }
    }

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
        std::vector<int> sorted(g.items.size());
        for (size_t i = 0; i < sorted.size(); ++i) {
            sorted[i] = int(i);
        }
        std::stable_sort(sorted.begin(), sorted.end(), [&](int a, int b) {
            return g.items[a].length > g.items[b].length;
        });

        std::mt19937 rng(project.options.seed * 7919u + quint32(gi) * 31u + 3u);
        Config bestCfg{sorted, Fit::Best, StockChoice::Longest};
        Result best = packer.run(bestCfg);
        auto consider = [&](Config cfg) {
            Result r = packer.run(cfg);
            ++solution.runs;
            if (r.score < best.score) {
                best = std::move(r);
                bestCfg = std::move(cfg);
            }
        };
        for (Fit fit : {Fit::First, Fit::Best}) {
            for (StockChoice sc : {StockChoice::Longest, StockChoice::Shortest}) {
                consider(Config{sorted, fit, sc});
            }
        }
        const bool byCost = project.options.objective == Objective::MinimizeCost && g.stock.size() > 1;
        if (byCost) {
            for (Fit fit : {Fit::First, Fit::Best}) {
                consider(Config{sorted, fit, StockChoice::Cheapest});
            }
        }
        const int runs = std::max(0, project.options.randomRuns);
        for (int r = 0; r < runs && !cancel.load(std::memory_order_relaxed); ++r) {
            Config cfg = bestCfg;
            shuffle(cfg.order, rng);
            cfg.fit = rng() % 2 ? Fit::Best : Fit::First;
            cfg.stock = rng() % 2 ? StockChoice::Longest : StockChoice::Shortest;
            if (byCost) {
                if (rng() % 2) {
                    cfg.order = sorted; // the mix of bars matters more than the order
                }
                if (rng() % 3 == 0) {
                    cfg.stock = StockChoice::Cheapest;
                }
                cfg.wanted.resize(g.stock.size());
                for (int &w : cfg.wanted) {
                    w = randomWanted(rng, int(g.items.size()));
                }
            }
            consider(std::move(cfg));
        }
        // Local search: swap two pieces in the order of the best run.
        if (g.items.size() > 1) {
            for (int r = 0; r < runs && !cancel.load(std::memory_order_relaxed); ++r) {
                Config cfg = bestCfg;
                std::swap(cfg.order[rng() % cfg.order.size()], cfg.order[rng() % cfg.order.size()]);
                if (byCost && rng() % 2) {
                    cfg.wanted.resize(g.stock.size(), INT_MAX);
                    cfg.wanted[rng() % cfg.wanted.size()] = randomWanted(rng, int(g.items.size()));
                }
                Result res = packer.run(cfg);
                ++solution.runs;
                if (res.score <= best.score) {
                    best = std::move(res);
                    bestCfg = std::move(cfg);
                }
            }
        }

        for (const OpenBar &bar : best.bars) {
            BarLayout layout;
            layout.stockIndex = g.stock[bar.stockPos];
            layout.length = bar.end;
            layout.start = project.linearStock[layout.stockIndex].trim;
            Length pos = layout.start;
            // Longest pieces first on the bar.
            std::vector<int> items = bar.items;
            std::stable_sort(items.begin(), items.end(), [&](int a, int b) {
                return g.items[a].length > g.items[b].length;
            });
            for (int i : items) {
                const Item &it = g.items[i];
                layout.pieces.push_back(BarPiece{it.partIndex, it.instance, pos, it.length});
                pos += it.length + project.kerf;
            }
            layout.offcut = std::max<Length>(0, layout.length - pos);
            solution.bars.push_back(std::move(layout));
        }
        for (int i : best.unplaced) {
            unplaced[g.items[i].partIndex] += 1;
        }
    }
    for (const auto &[partIndex, count] : unplaced) {
        solution.unplacedLinear.push_back(UnplacedPart{partIndex, count});
    }
}

} // namespace KutList
