// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "optimizer.h"
#include "projectio.h"
#include "shuffle.h"

#include <QTest>

#include <map>
#include <random>

using namespace KutList;

namespace
{

Project baseProject(Length sheetL, Length sheetW, int sheetQty = 0)
{
    Project p;
    p.kerf = 0;
    p.options.timeLimitMs = 0;
    p.options.randomRuns = 20;
    StockSheet s;
    s.name = QStringLiteral("Sheet");
    s.length = sheetL;
    s.width = sheetW;
    s.quantity = sheetQty;
    p.sheets.push_back(s);
    return p;
}

Part makePart(Length l, Length w, int qty = 1, Grain grain = Grain::None)
{
    Part pt;
    pt.name = QStringLiteral("P");
    pt.length = l;
    pt.width = w;
    pt.quantity = qty;
    pt.grain = grain;
    return pt;
}

int placedCount(const Solution &s)
{
    int n = 0;
    for (const auto &sh : s.sheets) {
        n += int(sh.placements.size());
    }
    return n;
}

/// Checks bounds, overlaps, kerf spacing and that no cut runs through a part.
void verifyGeometry(const Project &p, const Solution &s)
{
    for (const auto &sh : s.sheets) {
        for (size_t i = 0; i < sh.placements.size(); ++i) {
            const Rect &a = sh.placements[i].rect;
            QVERIFY2(sh.usable.contains(a), "part outside usable area");
            for (size_t j = i + 1; j < sh.placements.size(); ++j) {
                const Rect &b = sh.placements[j].rect;
                QVERIFY2(!a.intersects(b), "overlapping parts");
                const Length gapX = std::max(b.x - (a.x + a.w), a.x - (b.x + b.w));
                const Length gapY = std::max(b.y - (a.y + a.h), a.y - (b.y + b.h));
                QVERIFY2(gapX >= p.kerf || gapY >= p.kerf, "parts closer than the kerf");
            }
            for (const Cut &c : sh.cuts) {
                if (c.vertical) {
                    const bool crossesX = c.x > a.x && c.x < a.x + a.w;
                    const bool overlapsY = c.y < a.y + a.h && a.y < c.y + c.length;
                    QVERIFY2(!(crossesX && overlapsY), "vertical cut through a part");
                } else {
                    const bool crossesY = c.y > a.y && c.y < a.y + a.h;
                    const bool overlapsX = c.x < a.x + a.w && a.x < c.x + c.length;
                    QVERIFY2(!(crossesY && overlapsX), "horizontal cut through a part");
                }
            }
        }
        for (const Rect &o : sh.offcuts) {
            QVERIFY(sh.usable.contains(o));
            for (const auto &pl : sh.placements) {
                QVERIFY2(!o.intersects(pl.rect), "offcut overlaps a part");
            }
        }
    }
}

} // namespace

class OptimizerTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void exactFit()
    {
        Project p = baseProject(10000, 5000);
        p.parts.push_back(makePart(5000, 5000, 2));
        const Solution s = Optimizer::optimize(p);
        QCOMPARE(s.sheets.size(), size_t(1));
        QCOMPARE(placedCount(s), 2);
        QVERIFY(s.unplaced.empty());
        QCOMPARE(s.stats.usage(), 1.0);
        verifyGeometry(p, s);
    }

    void kerfNeedsSpace()
    {
        Project p = baseProject(10000, 5000);
        p.kerf = 32;
        p.parts.push_back(makePart(5000, 5000, 2));
        const Solution s = Optimizer::optimize(p);
        QCOMPARE(s.sheets.size(), size_t(2));
        verifyGeometry(p, s);
    }

    void rotationAllowed()
    {
        Project p = baseProject(10000, 3000);
        p.parts.push_back(makePart(2000, 4000)); // fits only rotated
        const Solution s = Optimizer::optimize(p);
        QCOMPARE(placedCount(s), 1);
        QVERIFY(s.sheets[0].placements[0].rotated);
        verifyGeometry(p, s);
    }

    void grainBlocksRotation()
    {
        Project p = baseProject(10000, 3000);
        p.sheets[0].grain = Grain::Length;
        p.parts.push_back(makePart(2000, 4000, 1, Grain::Length));
        Solution s = Optimizer::optimize(p);
        QCOMPARE(placedCount(s), 0);
        QCOMPARE(s.unplaced.size(), size_t(1));

        // A part with grain across its width must be rotated on a sheet with grain along the length.
        p.parts[0] = makePart(2000, 4000, 1, Grain::Width);
        s = Optimizer::optimize(p);
        QCOMPARE(placedCount(s), 1);
        QVERIFY(s.sheets[0].placements[0].rotated);

        p.parts[0] = makePart(2000, 1000, 1, Grain::Width);
        s = Optimizer::optimize(p);
        QCOMPARE(placedCount(s), 1);
        QVERIFY(s.sheets[0].placements[0].rotated);

        p.options.considerGrain = false;
        p.parts[0] = makePart(2000, 4000, 1, Grain::Length);
        s = Optimizer::optimize(p);
        QCOMPARE(placedCount(s), 1);
    }

    void materials()
    {
        Project p = baseProject(10000, 5000);
        p.sheets[0].material = QStringLiteral("Oak");
        Part pa = makePart(1000, 1000);
        pa.material = QStringLiteral(" oak "); // names match trimmed and case-insensitive
        Part pb = makePart(1000, 1000);
        pb.material = QStringLiteral("Birch");
        p.parts = {pa, pb};
        Solution s = Optimizer::optimize(p);
        QCOMPARE(placedCount(s), 1);
        QCOMPARE(s.unplaced.size(), size_t(1));
        QCOMPARE(s.unplaced[0].partIndex, 1);

        p.options.considerMaterial = false;
        s = Optimizer::optimize(p);
        QCOMPARE(placedCount(s), 2);
    }

    void thickness()
    {
        Project p = baseProject(10000, 5000);
        p.sheets[0].material = QStringLiteral("Board");
        p.sheets[0].thickness = 190;
        StockSheet thin = p.sheets[0];
        thin.thickness = 160;
        p.sheets.push_back(thin);
        Part p19 = makePart(1000, 1000);
        p19.material = QStringLiteral("Board");
        p19.thickness = 190;
        Part p16 = p19;
        p16.thickness = 160;
        Part p12 = p19;
        p12.thickness = 120; // no sheet with 12 mm
        p.parts = {p19, p16, p12};
        const Solution s = Optimizer::optimize(p);
        QCOMPARE(placedCount(s), 2);
        QCOMPARE(s.unplaced.size(), size_t(1));
        QCOMPARE(s.unplaced[0].partIndex, 2);
        for (const SheetLayout &l : s.sheets) {
            for (const Placement &pl : l.placements) {
                QCOMPARE(effectiveThickness(p.parts[pl.partIndex], p), effectiveThickness(p.sheets[l.stockIndex], p));
            }
        }
    }

    // Pieces of equal width lie next to each other within a strip, so one
    // fence setting serves several cuts in a row.
    void equalPiecesAdjacent()
    {
        Project p = baseProject(28000, 20700);
        p.options.objective = Objective::MinimizeFenceChanges;
        Part a = makePart(5405, 3700);
        a.quantity = 8;
        Part b = makePart(3385, 3700);
        b.quantity = 8;
        p.parts = {a, b};
        const Solution s = Optimizer::optimize(p);
        verifyGeometry(p, s);
        QCOMPARE(placedCount(s), 16);
        for (const SheetLayout &l : s.sheets) {
            std::map<std::pair<Length, Length>, std::vector<std::pair<Length, Length>>> rows; // (y, h) -> (x, w)
            for (const Placement &pl : l.placements) {
                rows[{pl.rect.y, pl.rect.h}].push_back({pl.rect.x, pl.rect.w});
            }
            for (auto &[key, row] : rows) {
                std::sort(row.begin(), row.end());
                for (size_t i = 1; i < row.size(); ++i) {
                    QVERIFY2(row[i].second <= row[i - 1].second, "pieces of a strip are not sorted by width");
                }
            }
        }
    }

    void limitedStock()
    {
        Project p = baseProject(10000, 5000, 1);
        p.parts.push_back(makePart(6000, 4000, 3));
        const Solution s = Optimizer::optimize(p);
        QCOMPARE(s.sheets.size(), size_t(1));
        QCOMPARE(placedCount(s), 1);
        QCOMPARE(s.stats.unplacedCount, 2);
    }

    void priorityPrefersOffcuts()
    {
        Project p = baseProject(28000, 20700);
        StockSheet offcut;
        offcut.name = QStringLiteral("Offcut");
        offcut.length = 8000;
        offcut.width = 6000;
        offcut.quantity = 1;
        offcut.priority = -1;
        p.sheets.push_back(offcut);
        p.parts.push_back(makePart(7000, 5000));
        const Solution s = Optimizer::optimize(p);
        QCOMPARE(s.sheets.size(), size_t(1));
        QCOMPARE(s.sheets[0].stockIndex, 1);
    }

    void trimAndFirstCut()
    {
        Project p = baseProject(28000, 20700);
        p.kerf = 32;
        p.sheets[0].trim = 100;
        p.options.firstCut = FirstCut::AlongLength;
        p.parts.push_back(makePart(7000, 5000, 6));
        p.parts.push_back(makePart(3000, 2000, 10));
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        verifyGeometry(p, s);
        const auto &cuts = s.sheets[0].cuts;
        QCOMPARE(int(std::count_if(cuts.begin(), cuts.end(), [](const Cut &c) { return c.trim; })), 2);
        // The two reference edges come first; the others only border on waste.
        QVERIFY(cuts[0].trim && cuts[1].trim);
        const auto firstReal = std::find_if(cuts.begin(), cuts.end(), [](const Cut &c) { return !c.trim; });
        QVERIFY(firstReal != cuts.end());
        QVERIFY(!firstReal->vertical);
        QCOMPARE(firstReal->length, Length(28000 - 100));

        p.options.firstCut = FirstCut::AlongWidth;
        const Solution s2 = Optimizer::optimize(p);
        const auto &cuts2 = s2.sheets[0].cuts;
        const auto first2 = std::find_if(cuts2.begin(), cuts2.end(), [](const Cut &c) { return !c.trim; });
        QVERIFY(first2->vertical);
        QCOMPARE(first2->length, Length(20700 - 100));
    }

    void deterministic()
    {
        Project p = baseProject(28000, 20700);
        p.kerf = 40;
        p.options.randomRuns = 100;
        p.parts.push_back(makePart(7230, 5610, 3));
        p.parts.push_back(makePart(4170, 3310, 7));
        p.parts.push_back(makePart(9000, 1200, 5));
        p.parts.push_back(makePart(2500, 2500, 9));
        Optimizer::Control c1;
        c1.threads = 1;
        Optimizer::Control c4;
        c4.threads = 4;
        const Solution a = Optimizer::optimize(p, c1);
        const Solution b = Optimizer::optimize(p, c4);
        QCOMPARE(a.sheets.size(), b.sheets.size());
        for (size_t i = 0; i < a.sheets.size(); ++i) {
            QCOMPARE(a.sheets[i].placements.size(), b.sheets[i].placements.size());
            for (size_t j = 0; j < a.sheets[i].placements.size(); ++j) {
                QVERIFY(a.sheets[i].placements[j].rect == b.sheets[i].placements[j].rect);
                QCOMPARE(a.sheets[i].placements[j].partIndex, b.sheets[i].placements[j].partIndex);
            }
        }
        verifyGeometry(p, a);
    }

    void manyParts()
    {
        Project p = baseProject(28000, 20700);
        p.kerf = 32;
        p.options.randomRuns = 30;
        for (int i = 0; i < 20; ++i) {
            p.parts.push_back(makePart(1000 + 397 * i % 6000, 800 + 251 * i % 4000, 1 + i % 4));
        }
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        verifyGeometry(p, s);
        // Area bound: the solution cannot use fewer sheets than the area requires.
        Area partsArea = 0;
        for (const auto &pt : p.parts) {
            partsArea += pt.length * pt.width * pt.quantity;
        }
        QVERIFY(s.stats.partsArea == partsArea);
        QVERIFY(Area(s.sheets.size()) * 28000 * 20700 >= partsArea);
        QCOMPARE(s.stats.sheetArea, s.stats.partsArea + s.stats.offcutArea + s.stats.trimArea + s.stats.kerfArea);
    }

    void referenceCabinet()
    {
        const auto r = ProjectIO::load(QStringLiteral(KUTLIST_TEST_DATA "/cabinet.kutlist"));
        QVERIFY2(r.ok, qPrintable(r.error));
        const Project &p = r.project;
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        QCOMPARE(s.sheets.size(), size_t(2)); // one melamine, one HDF
        QCOMPARE(s.stats.partCount, 2 + 1 + 2 + 2 + 1 + 1); // disabled part excluded
        verifyGeometry(p, s);

        // Door 716 x 596 with 2 mm bands and 1 mm allowance on all edges: 714 x 594.
        bool foundDoor = false;
        for (const auto &sh : s.sheets) {
            for (const auto &pl : sh.placements) {
                if (pl.partIndex == 4) {
                    foundDoor = true;
                    const Length l = pl.rotated ? pl.rect.h : pl.rect.w;
                    const Length w = pl.rotated ? pl.rect.w : pl.rect.h;
                    QCOMPARE(l, Length(7140));
                    QCOMPARE(w, Length(5940));
                    QVERIFY(!pl.rotated); // grain along the length on both
                }
            }
        }
        QVERIFY(foundDoor);

        // Edge band lengths (finished sizes): abs2 on sides 2x720, bottom 562, shelves 2x560, door 2x716 + 2x596.
        QCOMPARE(s.stats.edgeBandLength.at(QStringLiteral("abs2")), Length((2 * 720 + 562 + 2 * 560 + 2 * 716 + 2 * 596) * 10));
        QCOMPARE(s.stats.edgeBandLength.at(QStringLiteral("abs04")), Length(2 * 562 * 10));
    }

    void cancel()
    {
        Project p = baseProject(28000, 20700);
        p.parts.push_back(makePart(1000, 1000, 50));
        std::atomic<bool> cancelFlag{true};
        Optimizer::Control c;
        c.cancel = &cancelFlag;
        const Solution s = Optimizer::optimize(p, c);
        QVERIFY(s.cancelled);
        QCOMPARE(placedCount(s), 50); // still a valid fallback solution
    }

    void invalidParts()
    {
        Project p = baseProject(10000, 5000);
        p.parts.push_back(makePart(0, 1000)); // incomplete row: ignored
        p.parts.push_back(makePart(20000, 1000)); // too large: unplaced
        const Solution s = Optimizer::optimize(p);
        QCOMPARE(s.unplaced.size(), size_t(1));
        QCOMPARE(s.unplaced[0].partIndex, 1);
        QVERIFY(s.sheets.empty());
    }

    void preCutDisabledIsUnchanged()
    {
        Project p = baseProject(28000, 20700);
        p.kerf = 32;
        for (int i = 0; i < 12; ++i) {
            p.parts.push_back(makePart(2000 + 731 * i % 9000, 1500 + 377 * i % 5000, 1 + i % 3));
        }
        const Solution a = Optimizer::optimize(p);
        p.preCut.maxLength = 5000;
        p.preCut.maxWidth = 3000;
        const Solution b = Optimizer::optimize(p);
        QCOMPARE(a.sheets.size(), b.sheets.size());
        for (size_t i = 0; i < a.sheets.size(); ++i) {
            QCOMPARE(a.sheets[i].placements.size(), b.sheets[i].placements.size());
            for (size_t j = 0; j < a.sheets[i].placements.size(); ++j) {
                QCOMPARE(a.sheets[i].placements[j].rect, b.sheets[i].placements[j].rect);
            }
            QVERIFY(b.sheets[i].roughPanels.empty());
        }
        QCOMPARE(b.stats.roughCutCount, 0);
    }

    void preCutGeometry()
    {
        Project p = baseProject(28000, 20700);
        p.kerf = 32;
        p.sheets[0].trim = 100;
        p.preCut.enabled = true;
        for (int i = 0; i < 14; ++i) {
            p.parts.push_back(makePart(2500 + 611 * i % 9000, 1500 + 433 * i % 4500, 1 + i % 3));
        }
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        verifyGeometry(p, s);
        QVERIFY(s.stats.roughCutCount > 0);
        const Length gap = p.preCut.gap();
        QCOMPARE(gap, Length(85));
        for (const auto &sh : s.sheets) {
            QVERIFY(!sh.roughPanels.empty());
            // Every panel fits on the table saw, unless it is a single oversized part.
            for (const Rect &panel : sh.roughPanels) {
                QVERIFY((Rect{0, 0, sh.length, sh.width}).contains(panel));
                // The limit applies to the trimmed size.
                const Length allowance = p.sheets[0].trim + p.preCut.tolerance;
                if (!p.preCut.fits(panel.w - allowance, panel.h - allowance)) {
                    int inside = 0;
                    for (const auto &pl : sh.placements) {
                        inside += panel.contains(pl.rect) ? 1 : 0;
                    }
                    QCOMPARE(inside, 1);
                }
            }
            // Every part lies in exactly one panel.
            for (const auto &pl : sh.placements) {
                int n = 0;
                for (const Rect &panel : sh.roughPanels) {
                    n += panel.contains(pl.rect) ? 1 : 0;
                }
                QCOMPARE(n, 1);
            }
            bool fineSeen = false;
            for (const Cut &c : sh.cuts) {
                if (c.rough) {
                    // Rough cuts come before all panel cuts.
                    QVERIFY2(!fineSeen, "rough cut after a fine cut");
                    QCOMPARE(c.panel, -1);
                    // The hand saw kerf separates the panels; the parts keep the
                    // inaccuracy as an additional distance on both sides.
                    const Length kerf = p.preCut.kerf;
                    const Length tol = p.preCut.tolerance;
                    const Rect kerfRect = c.vertical ? Rect{c.x, c.y, kerf, c.length} : Rect{c.x, c.y, c.length, kerf};
                    const Rect gapRect = c.vertical ? Rect{c.x - tol, c.y, gap, c.length} : Rect{c.x, c.y - tol, c.length, gap};
                    for (const auto &pl : sh.placements) {
                        QVERIFY2(!gapRect.intersects(pl.rect), "part inside a rough gap");
                    }
                    for (const Rect &panel : sh.roughPanels) {
                        QVERIFY2(!kerfRect.intersects(panel), "panel inside a rough cut");
                    }
                    continue;
                }
                if (c.panel >= 0) {
                    fineSeen = true;
                    // Fine cuts stay within their panel.
                    const Rect &panel = sh.roughPanels[c.panel];
                    const Rect line = c.vertical ? Rect{c.x, c.y, 0, c.length} : Rect{c.x, c.y, c.length, 0};
                    QVERIFY(line.x >= panel.x && line.x + line.w <= panel.x + panel.w);
                    QVERIFY(line.y >= panel.y && line.y + line.h <= panel.y + panel.h);
                }
            }
        }
        QVERIFY(s.stats.toleranceArea > 0);
    }

    void preCutTrimAllowance()
    {
        // One part of 1000 x 500 mm: the hand saw has to leave 3 mm more on the
        // two rough edges, which the trim cuts then take off, like the trim on
        // the two outer edges.
        Project p = baseProject(28000, 20700);
        p.sheets[0].trim = 100;
        p.preCut.enabled = true;
        p.parts.push_back(makePart(10000, 5000));
        const Solution s = Optimizer::optimize(p);
        QCOMPARE(s.sheets.size(), size_t(1));
        const auto &sh = s.sheets[0];
        QCOMPARE(sh.roughPanels.size(), size_t(1));
        const Rect &panel = sh.roughPanels[0];
        Length w = panel.w;
        Length h = panel.h;
        int trims = 0;
        int outerTrims = 0;
        for (const Cut &c : sh.cuts) {
            if (c.rough) {
                // The fence setting gives the untrimmed panel size.
                QCOMPARE(c.offset, c.vertical ? panel.w : panel.h);
            } else if (c.trim && c.panel == 0) {
                QVERIFY(c.offset == p.preCut.tolerance || c.offset == p.sheets[0].trim);
                (c.vertical ? w : h) -= c.offset;
                ++(c.offset == p.preCut.tolerance ? trims : outerTrims);
            }
        }
        QCOMPARE(trims, 2);
        QCOMPARE(outerTrims, 2);
        const Rect &part = sh.placements[0].rect;
        QVERIFY(w >= part.w && h >= part.h);
        QVERIFY(panel.w > part.w && panel.h > part.h);
    }

    void fenceLimitFarSide()
    {
        // 920 is too wide for an 800 mm fence, so it is cut with
        // the remaining 780.2 at the fence; the width has to be measured.
        Project p = baseProject(17034, 5000);
        p.kerf = 32;
        p.fence.enabled = true;
        p.parts = {makePart(9200, 5000), makePart(7620, 5000)};
        p.options.considerGrain = true;
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        QCOMPARE(s.sheets.size(), size_t(1));
        const auto &cuts = s.sheets[0].cuts;
        QCOMPARE(s.stats.guideRailCuts, 0);
        QCOMPARE(cuts.size(), size_t(2));
        QCOMPARE(cuts[0].method, CutMethod::FarSide);
        QCOMPARE(cuts[0].measure, Length(17034));
        QCOMPARE(cuts[0].deduct, Length(9232));
        QCOMPARE(cuts[0].fence, Length(7802));
        // The deviation ends up in the waste beside the second part.
        QCOMPARE(cuts[1].method, CutMethod::Fence);
        QCOMPARE(cuts[1].fence, Length(7620));
    }

    void fenceLimitTrim()
    {
        // The same parts on a sheet with 3 mm trim on all edges.
        Project p = baseProject(16912, 5060);
        p.kerf = 32;
        p.sheets[0].trim = 30;
        p.fence.enabled = true;
        p.parts = {makePart(9200, 5000), makePart(7620, 5000)};
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        QCOMPARE(s.sheets.size(), size_t(1));
        const auto &cuts = s.sheets[0].cuts;
        QCOMPARE(cuts.size(), size_t(5));
        // The long edges first, the sheet is narrow enough for the fence.
        QVERIFY(cuts[0].trim && !cuts[0].vertical);
        QVERIFY(cuts[1].trim && !cuts[1].vertical);
        // Cut apart with the rough edge of the narrower piece at the fence.
        QVERIFY(!cuts[2].trim);
        QCOMPARE(cuts[2].method, CutMethod::FarSide);
        QCOMPARE(cuts[2].fence, Length(7650));
        // The rough edges are trimmed on the smaller pieces.
        QVERIFY(cuts[3].trim);
        QCOMPARE(cuts[3].method, CutMethod::Fence);
        QCOMPARE(cuts[3].fence, Length(7620));
        QCOMPARE(cuts[3].offset, Length(30));
        // 920 stays too wide for the fence.
        QVERIFY(cuts[4].trim);
        QCOMPARE(cuts[4].method, CutMethod::GuideRail);
        QCOMPARE(cuts[4].fence, Length(9200));
    }

    void fenceLimitStrip()
    {
        // A part of 1246 x 396 on a sheet of 1513 x 416: the trim is cut off as
        // a strip at the fence, then the part is cut to size by measuring.
        Project p = baseProject(15130, 4160);
        p.kerf = 32;
        p.sheets[0].trim = 100;
        p.fence.enabled = true;
        p.fence.max = 8600;
        p.fence.minStrip = 50;
        p.parts = {makePart(12460, 3960)};
        const auto isStrip = [](const Cut &c) {
            return c.vertical && c.trim;
        };
        Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        QCOMPARE(s.stats.guideRailCuts, 0);
        auto cuts = s.sheets[0].cuts;
        auto strip = std::find_if(cuts.begin(), cuts.end(), isStrip);
        QVERIFY(strip != cuts.end());
        QCOMPARE(strip->method, CutMethod::FarSide);
        QCOMPARE(strip->offset, Length(100));
        QCOMPARE(strip->fence, Length(68)); // the blade takes the rest
        QCOMPARE(strip->measure, Length(0));
        auto toSize = std::find_if(strip, cuts.end(), [](const Cut &c) {
            return c.vertical && !c.trim;
        });
        QVERIFY(toSize != cuts.end());
        QCOMPARE(toSize->method, CutMethod::FarSide);
        QCOMPARE(toSize->measure, Length(15030));
        QCOMPARE(toSize->deduct, Length(12492));

        // Too little trim for a strip: the part moves into the waste.
        p.sheets[0].trim = 30;
        p.sheets[0].width = 4020;
        s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        verifyGeometry(p, s);
        QCOMPARE(s.stats.guideRailCuts, 0);
        QCOMPARE(s.sheets[0].placements[0].rect.x, Length(82));

        // No waste: only the second edge can be trimmed as a strip.
        p.sheets[0].length = 12460 + 60;
        s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        QVERIFY(s.stats.guideRailCuts > 0);
    }

    void fenceLimitTrimRelative()
    {
        // Narrow enough for the fence with its full width, but the first trim is
        // still a strip of 10 mm less the kerf; the second one gives the size.
        Project p = baseProject(6200, 4200);
        p.kerf = 32;
        p.sheets[0].trim = 100;
        p.fence.enabled = true;
        p.fence.minStrip = 50;
        p.parts = {makePart(6000, 4000)};
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        const auto &cuts = s.sheets[0].cuts;
        QCOMPARE(cuts.size(), size_t(4));
        for (const size_t i : {0, 2}) {
            QVERIFY(cuts[i].trim && cuts[i + 1].trim);
            QCOMPARE(cuts[i].method, CutMethod::FarSide);
            QCOMPARE(cuts[i].fence, Length(68));
            QCOMPARE(cuts[i].measure, Length(0));
            QCOMPARE(cuts[i + 1].method, CutMethod::Fence);
            QCOMPARE(cuts[i + 1].fence, cuts[i + 1].vertical ? Length(6000) : Length(4000));
        }
    }

    void fenceLimitGuideRail()
    {
        // Only 10 mm remain beside a part of 900 mm: too narrow for the fence.
        Project p = baseProject(9100, 5000);
        p.fence.enabled = true;
        p.parts = {makePart(9000, 5000)};
        const Solution s = Optimizer::optimize(p);
        QCOMPARE(s.stats.guideRailCuts, 1);
        QCOMPARE(s.sheets[0].cuts[0].method, CutMethod::GuideRail);
        QCOMPARE(s.sheets[0].cuts[0].fence, Length(9000));
        // Without the limit it is an ordinary cut.
        p.fence.enabled = false;
        QCOMPARE(Optimizer::optimize(p).stats.guideRailCuts, 0);
    }

    void shuffleIsPortable()
    {
        // Fixed result: the plans must be the same on all platforms.
        std::vector<int> v = {0, 1, 2, 3, 4, 5, 6, 7};
        std::mt19937 rng(1);
        shuffle(v, rng);
        QCOMPARE(v, (std::vector<int>{1, 2, 7, 0, 5, 4, 6, 3}));
    }

    void fenceLimitProperties()
    {
        // Several seeds, so that the checks do not depend on one particular plan.
        for (int run = 0; run < 32 * 5; ++run) {
            const int variant = run % 32;
            const bool preCut = variant & 1;
            Project p = baseProject(28000, 20700);
            p.options.seed = quint32(1 + run / 32);
            // Grouping the fence settings must keep the cuts possible.
            p.options.objective = variant & 2 ? Objective::MinimizeFenceChanges : Objective::MinimizeWaste;
            p.kerf = 32;
            p.sheets[0].trim = variant & 4 ? 0 : 100;
            p.preCut.enabled = preCut;
            p.fence.enabled = (variant & 24) != 24; // the last ones without a limit
            if (variant & 8) {
                p.fence.minStrip = 50; // the trims can be cut off as a strip
            } else if (variant & 16) {
                p.preCut.maxLength = 15000; // panels wider than the fence
                p.preCut.maxWidth = 12000;
            }
            for (int i = 0; i < 14; ++i) {
                p.parts.push_back(makePart(2500 + 611 * i % 9000, 1500 + 433 * i % 4500, 1 + i % 3));
            }
            const Solution s = Optimizer::optimize(p);
            QVERIFY(s.unplaced.empty());
            verifyGeometry(p, s);
            for (const auto &sh : s.sheets) {
                for (const Cut &c : sh.cuts) {
                    if (p.fence.enabled && !c.rough && c.method != CutMethod::GuideRail) {
                        QVERIFY(p.fence.fits(c.fence));
                    }
                    if (c.measure > 0) {
                        QCOMPARE(c.measure - c.deduct, c.fence);
                    }
                }
                // Replay the cuts: pieces are split in order; every part must end up exactly.
                // The real sheet is 2 mm larger than planned; that must end up in
                // the waste, never in a part.
                struct Piece {
                    Rect r;
                    Length errorX = 0;
                    Length errorY = 0;
                };
                std::vector<Piece> pieces = {Piece{Rect{0, 0, sh.length, sh.width}, 20, 20}};
                for (const Cut &c : sh.cuts) {
                    const Length kerf = c.rough ? p.preCut.kerf : p.kerf;
                    // The kerf of a trim cut lies outside the finished edge.
                    // If only a sliver is cut off the low edge, the cut starts
                    // beside the piece and only its kerf reaches into it.
                    int found = -1;
                    const Length reach = c.trim ? 0 : kerf;
                    for (size_t i = 0; i < pieces.size(); ++i) {
                        const Rect &r = pieces[i].r;
                        const bool spans = c.vertical ? r.y == c.y && r.h == c.length && c.x + reach > r.x && c.x < r.x + r.w
                                                      : r.x == c.x && r.w == c.length && c.y + reach > r.y && c.y < r.y + r.h;
                        if (spans) {
                            found = int(i);
                            break;
                        }
                    }
                    QVERIFY2(found >= 0, "cut does not run through a whole piece");
                    const Piece piece = pieces[found];
                    const Rect r = piece.r;
                    QCOMPARE(c.piece, r);
                    pieces.erase(pieces.begin() + found);
                    const Length start = c.vertical ? r.x : r.y;
                    const Length size = c.vertical ? r.w : r.h;
                    const Length pos = (c.vertical ? c.x : c.y) - start;
                    const bool lowTrim = c.trim && pos == c.offset;
                    const Length after = pos + (c.trim ? 0 : kerf);
                    const Length error = c.vertical ? piece.errorX : piece.errorY;
                    auto add = [&](Length from, Length to, Length e) {
                        if (to > from) {
                            pieces.push_back(c.vertical ? Piece{Rect{r.x + from, r.y, to - from, r.h}, e, piece.errorY}
                                                        : Piece{Rect{r.x, r.y + from, r.w, to - from}, piece.errorX, e});
                        }
                    };
                    // The fence gives the exact size of the piece next to it,
                    // or of the other one if the fence follows a measurement.
                    // A strip cut off at the fence leaves the deviation in the piece.
                    const bool stripOnly = c.trim && c.method == CutMethod::FarSide && c.measure == 0;
                    // Panels at the far edge of the sheet are cut from there, so
                    // the fence can be on either side.
                    const bool lowAtFence = pos == c.offset;
                    const bool lowExact = c.trim || lowAtFence == (c.measure == 0);
                    const bool highExact = c.trim || !lowExact;
                    QVERIFY(c.trim || lowAtFence || size - pos - kerf == c.offset);
                    if (!lowTrim) {
                        add(0, pos, lowExact && !stripOnly ? 0 : error);
                    }
                    if (!c.trim || lowTrim) {
                        add(after, size, highExact && !stripOnly ? 0 : error);
                    }
                }
                for (const auto &pl : sh.placements) {
                    const auto it = std::find_if(pieces.begin(), pieces.end(), [&](const Piece &piece) {
                        return piece.r == pl.rect;
                    });
                    QVERIFY2(it != pieces.end(), "part not cut to size");
                    // Without trim the parts can fill the sheet up to its edge.
                    // Then there is no waste that could take the deviation.
                    const bool untrimmed = p.sheets[0].trim == 0;
                    const bool edgeX = untrimmed && pl.rect.x + pl.rect.w == sh.length;
                    const bool edgeY = untrimmed && pl.rect.y + pl.rect.h == sh.width;
                    QVERIFY2((it->errorX == 0 || edgeX) && (it->errorY == 0 || edgeY), "deviation of the sheet ends up in a part");
                }
            }
        }
    }

    void fenceChangesGrouped()
    {
        // 3 x 3 equal parts, trims on all sides, too wide for the fence: each
        // strip needs 380 for the first piece and 370 for the others. The fence
        // must not move back and forth for every strip.
        Project p = baseProject(10419, 11364);
        p.kerf = 32;
        p.sheets[0].trim = 100;
        p.fence.enabled = true;
        p.sheets[0].grain = Grain::Width;
        p.parts = {makePart(3700, 3385, 9, Grain::Length)};
        p.options.objective = Objective::MinimizeFenceChanges;
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        QCOMPARE(s.sheets.size(), size_t(1));
        QCOMPARE(s.stats.guideRailCuts, 0);
        QCOMPARE(s.stats.fenceSettings, 4);
        QCOMPARE(s.stats.fenceChanges, 4);
    }

    void preCutFewRoughCuts()
    {
        // 12 small parts fit into one table saw panel of 1500 x 800 mm:
        // two rough cuts split it off, everything else is cut on the table saw.
        Project p = baseProject(28000, 20700);
        p.preCut.enabled = true;
        p.parts.push_back(makePart(3000, 2000, 12));
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        verifyGeometry(p, s);
        QCOMPARE(s.sheets.size(), size_t(1));
        QVERIFY2(s.stats.roughCutCount <= 2, qPrintable(QString::number(s.stats.roughCutCount)));
    }

    void preCutCloseToParts()
    {
        // Two chests of drawers; the last sheet only holds some drawer fronts.
        // A rough cut along the sheet with only waste behind it runs right
        // beside the parts, not at the table saw limit.
        Project p = baseProject(28000, 20700);
        p.kerf = 32;
        p.sheets[0].trim = 100;
        p.options.objective = Objective::MinimizeFenceChanges;
        p.options.firstCut = FirstCut::AlongLength;
        p.options.randomRuns = 500;
        p.preCut.enabled = true;
        p.preCut.maxLength = 15000;
        p.preCut.maxWidth = 12000;
        p.fence.enabled = true;
        p.fence.max = 8600;
        p.sheets[0].grain = Grain::Length;
        auto add = [&](Length length, Length width, int quantity) {
            Part part = makePart(length, width, quantity);
            part.grain = Grain::Length;
            p.parts.push_back(part);
        };
        add(12460, 3960, 4);
        add(9960, 3960, 4);
        add(9920, 4150, 4);
        add(9620, 3960, 4);
        add(3900, 2400, 16);
        add(9920, 2400, 2);
        add(5920, 2400, 16);
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        verifyGeometry(p, s);
        int checked = 0;
        for (const SheetLayout &sh : s.sheets) {
            for (const Cut &c : sh.cuts) {
                if (!c.rough || c.vertical || c.length < sh.length) {
                    continue;
                }
                Length used = 0;
                bool behind = false;
                for (const auto &pl : sh.placements) {
                    behind = behind || pl.rect.y > c.y;
                    used = std::max(used, pl.rect.y + pl.rect.h);
                }
                if (behind) {
                    continue;
                }
                ++checked;
                // At most the strip that the fence needs is left in between.
                const Length distance = c.y - used;
                QVERIFY2(distance <= p.preCut.tolerance + p.fence.minStrip + p.kerf, qPrintable(QString::number(distance)));
            }
        }
        QVERIFY(checked > 0);
    }

    void preCutPartsOutside()
    {
        // Panels made with the hand saw: the parts lie at the outer edges of
        // the sheet. Without trim only rough edges with a part are trimmed.
        for (const int variant : {0, 1, 2, 3}) {
            Project p = baseProject(28000, 20700);
            p.kerf = 32;
            p.sheets[0].trim = variant & 1 ? 100 : 0;
            p.fence.enabled = variant & 2;
            p.fence.max = 8600;
            p.fence.minStrip = 50;
            p.options.firstCut = FirstCut::AlongLength;
            p.preCut.enabled = true;
            p.preCut.maxLength = 15000;
            p.preCut.maxWidth = 12000;
            p.parts.push_back(makePart(5920, 2400, 10));
            p.parts.push_back(makePart(3900, 2400, 6));
            const Solution s = Optimizer::optimize(p);
            QVERIFY(s.unplaced.empty());
            verifyGeometry(p, s);
            const auto &sh = s.sheets[0];
            QVERIFY(sh.roughPanels.size() >= 2);
            for (size_t i = 0; i < sh.roughPanels.size(); ++i) {
                const Rect &panel = sh.roughPanels[i];
                Length left = sh.length;
                Length right = 0;
                for (const auto &pl : sh.placements) {
                    if (panel.contains(pl.rect)) {
                        left = std::min(left, pl.rect.x);
                        right = std::max(right, pl.rect.x + pl.rect.w);
                    }
                }
                const Length t = p.sheets[0].trim;
                const bool atLeft = panel.x <= t;
                const bool atRight = panel.x + panel.w >= sh.length - t;
                QVERIFY(atLeft || atRight);
                QCOMPARE(atLeft ? left : sh.length - right, t);
                bool fineSeen = false;
                for (const Cut &c : sh.cuts) {
                    if (c.panel != int(i) || !c.vertical) {
                        continue;
                    }
                    if (t == 0 && c.trim) {
                        QVERIFY2(c.x == left || c.x == right, "trimmed without need");
                    }
                    if (t > 0 && p.fence.enabled && c.trim && c.offset == t) {
                        QVERIFY2(!fineSeen, "outer edge not trimmed first");
                    }
                    fineSeen = fineSeen || !c.trim;
                }
            }
        }
    }

    void preCutDenseSheets()
    {
        // Drawer bottoms and backs of a chest of drawers: two dense sheets.
        // Adaptive panels keep it at about four rough cuts per sheet.
        Project p = baseProject(28000, 20700);
        p.kerf = 32;
        p.preCut.enabled = true;
        p.preCut.maxLength = 15000;
        p.preCut.maxWidth = 12000;
        p.parts.push_back(makePart(9910, 9720, 2));
        p.parts.push_back(makePart(12410, 9720, 2));
        p.parts.push_back(makePart(3385, 3700, 16));
        p.parts.push_back(makePart(9300, 3700, 2));
        p.parts.push_back(makePart(5405, 3700, 16));
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        verifyGeometry(p, s);
        QCOMPARE(s.sheets.size(), size_t(2));
        QVERIFY2(s.stats.roughCutCount <= 8, qPrintable(QString::number(s.stats.roughCutCount)));
        for (const auto &sh : s.sheets) {
            for (const auto &pl : sh.placements) {
                int n = 0;
                for (const Rect &panel : sh.roughPanels) {
                    n += panel.contains(pl.rect) ? 1 : 0;
                }
                QCOMPARE(n, 1);
            }
            for (const Rect &panel : sh.roughPanels) {
                // The limit applies to the trimmed size.
                QVERIFY(p.preCut.fits(panel.w - 2 * p.preCut.tolerance, panel.h - 2 * p.preCut.tolerance));
            }
        }
    }

    void preCutOversizedPart()
    {
        Project p = baseProject(28000, 20700);
        p.preCut.enabled = true;
        p.parts.push_back(makePart(20000, 6000)); // larger than 1500 x 800 mm
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        QCOMPARE(s.stats.oversizedCount, 1);
    }

    void fenceChangesObjective()
    {
        Project p = baseProject(28000, 20700);
        p.kerf = 32;
        p.options.objective = Objective::MinimizeFenceChanges;
        p.parts.push_back(makePart(6000, 4000, 6));
        p.parts.push_back(makePart(4000, 3000, 5));
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        verifyGeometry(p, s);
        QVERIFY(s.stats.fenceSettings > 0);
        p.options.objective = Objective::MinimizeWaste;
        const Solution w = Optimizer::optimize(p);
        QVERIFY(s.sheets.size() <= w.sheets.size());
        QVERIFY(s.stats.fenceSettings <= w.stats.fenceSettings);
    }

    void costObjective()
    {
        // Two small sheets have less waste, but the large one is cheaper.
        Project p = baseProject(10000, 5000);
        p.sheets[0].price = 30;
        StockSheet large = p.sheets[0];
        large.length = 25000;
        large.width = 10000;
        large.price = 50;
        p.sheets.push_back(large);
        p.parts.push_back(makePart(10000, 5000, 2));
        const Solution waste = Optimizer::optimize(p);
        QCOMPARE(waste.stats.materialCost, 60.0);
        p.options.objective = Objective::MinimizeCost;
        const Solution cost = Optimizer::optimize(p);
        QVERIFY(cost.unplaced.empty());
        verifyGeometry(p, cost);
        QCOMPARE(cost.stats.materialCost, 50.0);

        // Limited stock is respected, parts are never left out to save money.
        p.sheets[1].quantity = 1;
        p.parts[0].quantity = 7; // five fit on the large sheet
        const Solution limited = Optimizer::optimize(p);
        QVERIFY(limited.unplaced.empty());
        QCOMPARE(limited.stats.materialCost, 50.0 + 2 * 30.0);

        // Sheets with a better priority are still used first.
        p.parts[0].quantity = 2;
        p.sheets[0].priority = p.sheets[1].priority - 1;
        QCOMPARE(Optimizer::optimize(p).stats.materialCost, 60.0);
    }

    void costDoesNotDependOnTheSeed()
    {
        // Only some seeds found the cheapest set of sheets for these parts
        // before sets were tried one by one.
        Project p = baseProject(25000, 12100);
        p.kerf = 40;
        p.options.randomRuns = 100;
        p.options.generations = 20;
        p.options.objective = Objective::MinimizeCost;
        p.sheets[0].price = 28.0;
        p.sheets[0].grain = Grain::Length;
        auto addSheet = [&](Length l, Length w, double price) {
            StockSheet s = p.sheets[0];
            s.length = l;
            s.width = w;
            s.price = price;
            p.sheets.push_back(s);
        };
        addSheet(25000, 6000, 15.2);
        addSheet(20900, 8000, 15.5);
        addSheet(42000, 8000, 31.1);
        std::mt19937 rng(3);
        for (int i = 0; i < 9; ++i) {
            const Length l = 3000 + Length(rng() % 130) * 100;
            const Length w = 1500 + Length(rng() % 40) * 100;
            p.parts.push_back(makePart(l, w, 1 + int(rng() % 3), Grain::Length));
        }
        for (quint32 seed = 1; seed <= 4; ++seed) {
            p.options.seed = seed;
            const Solution s = Optimizer::optimize(p);
            QVERIFY(s.unplaced.empty());
            verifyGeometry(p, s);
            QCOMPARE(s.stats.materialCost, 43.2);
        }
    }

    void sheetsWithoutPriceAreReported()
    {
        Project p = baseProject(28000, 20700);
        p.sheets[0].material = QStringLiteral("Oak");
        p.sheets.push_back(p.sheets[0]);
        p.sheets[1].price = 20;
        p.sheets.push_back(p.sheets[0]);
        p.sheets[2].material = QStringLiteral("Birch"); // no part needs it
        p.sheets.push_back(p.sheets[0]);
        p.sheets[3].enabled = false;
        p.parts.push_back(makePart(6000, 4000));
        p.parts[0].material = QStringLiteral("Oak");
        QCOMPARE(sheetsWithoutPrice(p), std::vector<int>{0});
    }

    void geneticSearchIsDeterministic()
    {
        Project p = baseProject(28000, 20700);
        p.kerf = 32;
        p.options.generations = 10;
        for (int i = 0; i < 15; ++i) {
            p.parts.push_back(makePart(1500 + 517 * i % 7000, 900 + 233 * i % 4000, 1 + i % 3));
        }
        Optimizer::Control one;
        one.threads = 1;
        Optimizer::Control four;
        four.threads = 4;
        const Solution a = Optimizer::optimize(p, one);
        const Solution b = Optimizer::optimize(p, four);
        QCOMPARE(a.sheets.size(), b.sheets.size());
        for (size_t i = 0; i < a.sheets.size(); ++i) {
            QCOMPARE(a.sheets[i].placements.size(), b.sheets[i].placements.size());
            for (size_t j = 0; j < a.sheets[i].placements.size(); ++j) {
                QCOMPARE(a.sheets[i].placements[j].rect, b.sheets[i].placements[j].rect);
            }
        }
        verifyGeometry(p, a);
        p.options.generations = 0;
        const Solution c = Optimizer::optimize(p, one);
        QVERIFY(a.stats.sheetArea <= c.stats.sheetArea);
    }

    void costs()
    {
        Project p = baseProject(28000, 20700);
        p.sheets[0].material = QStringLiteral("Board");
        p.sheets[0].price = 57.0;
        EdgeBand b;
        b.id = QStringLiteral("b");
        b.name = QStringLiteral("Band");
        b.pricePerMetre = 0.5;
        p.edgeBands.push_back(b);
        Part pt = makePart(10000, 5000);
        pt.material = QStringLiteral("Board");
        pt.edges[EdgeL1] = b.id;
        pt.edges[EdgeL2] = b.id;
        p.parts.push_back(pt);
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.stats.hasCost);
        QVERIFY(qAbs(s.stats.materialCost - 57.0) < 1e-9);
        QVERIFY(qAbs(s.stats.edgeBandCost - 2 * 1.0 * 0.5) < 1e-9);
    }

    void panelLabels()
    {
        QCOMPARE(panelLabel(0), QStringLiteral("A"));
        QCOMPARE(panelLabel(25), QStringLiteral("Z"));
        QCOMPARE(panelLabel(26), QStringLiteral("AA"));
        QCOMPARE(panelLabel(27), QStringLiteral("AB"));
    }
};

QTEST_GUILESS_MAIN(OptimizerTest)
#include "optimizertest.moc"
