// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "optimizer.h"
#include "projectio.h"

#include <QTest>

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
        Material a;
        a.id = QStringLiteral("a");
        Material b;
        b.id = QStringLiteral("b");
        p.materials = {a, b};
        p.sheets[0].materialId = QStringLiteral("a");
        Part pa = makePart(1000, 1000);
        pa.materialId = QStringLiteral("a");
        Part pb = makePart(1000, 1000);
        pb.materialId = QStringLiteral("b");
        p.parts = {pa, pb};
        Solution s = Optimizer::optimize(p);
        QCOMPARE(placedCount(s), 1);
        QCOMPARE(s.unplaced.size(), size_t(1));
        QCOMPARE(s.unplaced[0].partIndex, 1);

        p.options.considerMaterial = false;
        s = Optimizer::optimize(p);
        QCOMPARE(placedCount(s), 2);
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
        p.trim = Trim{100, 100, 100, 100};
        p.options.firstCut = FirstCut::AlongLength;
        p.parts.push_back(makePart(7000, 5000, 6));
        p.parts.push_back(makePart(3000, 2000, 10));
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplaced.empty());
        verifyGeometry(p, s);
        const auto &cuts = s.sheets[0].cuts;
        QCOMPARE(int(std::count_if(cuts.begin(), cuts.end(), [](const Cut &c) { return c.trim; })), 4);
        const auto firstReal = std::find_if(cuts.begin(), cuts.end(), [](const Cut &c) { return !c.trim; });
        QVERIFY(firstReal != cuts.end());
        QVERIFY(!firstReal->vertical);
        QCOMPARE(firstReal->length, Length(28000 - 200));

        p.options.firstCut = FirstCut::AlongWidth;
        const Solution s2 = Optimizer::optimize(p);
        const auto &cuts2 = s2.sheets[0].cuts;
        const auto first2 = std::find_if(cuts2.begin(), cuts2.end(), [](const Cut &c) { return !c.trim; });
        QVERIFY(first2->vertical);
        QCOMPARE(first2->length, Length(20700 - 200));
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
};

QTEST_GUILESS_MAIN(OptimizerTest)
#include "optimizertest.moc"
