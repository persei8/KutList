// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "optimizer.h"
#include "projectio.h"
#include "stock.h"

#include <QTest>

using namespace KutList;

namespace
{

Project barProject()
{
    Project p;
    p.kerf = 30;
    p.options.timeLimitMs = 0;
    p.options.randomRuns = 50;
    LinearStock s;
    s.name = QStringLiteral("Batten");
    s.length = 24000; // 2400 mm
    s.quantity = 0;
    p.linearStock.push_back(s);
    return p;
}

LinearPart piece(Length l, int qty)
{
    LinearPart lp;
    lp.name = QStringLiteral("P");
    lp.length = l;
    lp.quantity = qty;
    return lp;
}

/// Pieces lie on the bar in order, separated by at least the kerf, within the bar.
void verifyBars(const Project &p, const Solution &s)
{
    for (const BarLayout &b : s.bars) {
        Length pos = b.start;
        for (const BarPiece &pc : b.pieces) {
            QVERIFY(pc.x >= pos);
            QCOMPARE(pc.length, p.linearParts[pc.partIndex].length);
            pos = pc.x + pc.length + p.kerf;
        }
        QVERIFY(b.pieces.back().x + b.pieces.back().length <= b.length);
        QVERIFY(b.offcut >= 0);
    }
}

} // namespace

class LinearTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void exactFit()
    {
        Project p = barProject();
        p.kerf = 0;
        p.linearParts.push_back(piece(8000, 6)); // 6 x 800 mm = 2 bars
        const Solution s = Optimizer::optimize(p);
        QCOMPARE(s.bars.size(), size_t(2));
        QVERIFY(s.unplacedLinear.empty());
        QCOMPARE(s.stats.linearPieceCount, 6);
        QCOMPARE(s.stats.linearUsage(), 1.0);
        verifyBars(p, s);
    }

    void costObjective()
    {
        // One long bar wastes less, but two short ones are cheaper.
        Project p = barProject();
        p.kerf = 0;
        p.linearStock[0].price = 10;
        LinearStock small = p.linearStock[0];
        small.length = 15000;
        small.price = 4;
        p.linearStock.push_back(small);
        p.linearParts.push_back(piece(12000, 2));
        const Solution waste = Optimizer::optimize(p);
        QCOMPARE(waste.stats.linearCost, 10.0);
        p.options.objective = Objective::MinimizeCost;
        const Solution cost = Optimizer::optimize(p);
        QVERIFY(cost.unplacedLinear.empty());
        QCOMPARE(cost.stats.linearCost, 8.0);
        verifyBars(p, cost);

        // Limited stock is respected, no piece is left out to save money.
        p.linearStock[1].quantity = 1;
        const Solution limited = Optimizer::optimize(p);
        QVERIFY(limited.unplacedLinear.empty());
        QCOMPARE(limited.stats.linearCost, 10.0);

        // Bars with a better priority are still used first.
        p.linearStock[1].quantity = 0;
        p.linearStock[0].priority = -1;
        QCOMPARE(Optimizer::optimize(p).stats.linearCost, 10.0);
    }

    void barsWithoutPriceAreReported()
    {
        Project p = barProject();
        p.linearStock[0].material = QStringLiteral("Oak");
        p.linearStock.push_back(p.linearStock[0]);
        p.linearStock[1].price = 5;
        p.linearStock.push_back(p.linearStock[0]);
        p.linearStock[2].material = QStringLiteral("Pine"); // no part needs it
        p.linearParts.push_back(piece(5000, 1));
        p.linearParts[0].material = QStringLiteral("Oak");
        QCOMPARE(barsWithoutPrice(p), std::vector<int>{0});
    }

    void kerfNeedsRoom()
    {
        Project p = barProject();
        p.linearParts.push_back(piece(8000, 3)); // 3 x 800 + 2 x 3 mm kerf > 2400
        const Solution s = Optimizer::optimize(p);
        QCOMPARE(s.bars.size(), size_t(2));
        verifyBars(p, s);
    }

    void mixedLengthsAndShorterStock()
    {
        Project p = barProject();
        LinearStock shortBar;
        shortBar.name = QStringLiteral("Short");
        shortBar.length = 10000;
        shortBar.quantity = 0;
        p.linearStock.push_back(shortBar);
        p.linearParts.push_back(piece(15000, 2));
        p.linearParts.push_back(piece(8500, 1));
        p.linearParts.push_back(piece(4000, 3));
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.unplacedLinear.empty());
        verifyBars(p, s);
        // The 850 mm piece alone fits on a 1000 mm bar: some bar should be the short one
        // or the total stock length must be minimal (3 x 2400 would be wasteful).
        QVERIFY(s.stats.barLength <= 24000 * 2 + 10000);
    }

    void tooLongAndMaterials()
    {
        Project p = barProject();
        p.linearParts.push_back(piece(30000, 1)); // longer than any bar
        LinearPart oak = piece(5000, 1);
        oak.material = QStringLiteral("Oak"); // no oak stock
        p.linearParts.push_back(oak);
        const Solution s = Optimizer::optimize(p);
        QCOMPARE(s.unplacedLinear.size(), size_t(2));
        QCOMPARE(s.stats.linearUnplacedCount, 2);
    }

    void endTrimAndLimitedStock()
    {
        Project p = barProject();
        p.linearStock[0].trim = 100;
        p.linearStock[0].quantity = 1;
        p.linearParts.push_back(piece(11950, 2)); // 2 x 1195 + 3 mm kerf + 10 mm trim = 2403 > 2400
        const Solution s = Optimizer::optimize(p);
        QCOMPARE(s.bars.size(), size_t(1));
        QCOMPARE(s.stats.linearUnplacedCount, 1);
        QCOMPARE(s.bars[0].pieces[0].x, Length(100));
    }

    void deterministic()
    {
        Project p = barProject();
        for (int i = 0; i < 12; ++i) {
            p.linearParts.push_back(piece(2000 + 1311 * i % 9000, 1 + i % 3));
        }
        const Solution a = Optimizer::optimize(p);
        const Solution b = Optimizer::optimize(p);
        QCOMPARE(a.bars.size(), b.bars.size());
        for (size_t i = 0; i < a.bars.size(); ++i) {
            QCOMPARE(a.bars[i].pieces.size(), b.bars[i].pieces.size());
            QCOMPARE(a.bars[i].offcut, b.bars[i].offcut);
        }
        verifyBars(p, a);
    }

    void roundTrip()
    {
        Project p = barProject();
        p.linearStock[0].trim = 50;
        p.minBarOffcut = 2500;
        p.minOffcutLength = 4000;
        p.linearStock[0].price = 4.5;
        p.linearParts.push_back(piece(8000, 3));
        const auto r = ProjectIO::fromJson(ProjectIO::toJson(p));
        QVERIFY(r.ok);
        QVERIFY(r.project == p);
    }

    void takeOffcutsIntoStock()
    {
        Project p = barProject();
        p.linearStock[0].quantity = 3;
        p.linearParts.push_back(piece(15000, 1)); // leaves about 897 mm
        StockSheet sheet;
        sheet.name = QStringLiteral("Board");
        sheet.length = 28000;
        sheet.width = 20700;
        sheet.quantity = 2;
        p.sheets.push_back(sheet);
        Part part;
        part.name = QStringLiteral("Top");
        part.length = 20000;
        part.width = 6000;
        p.parts.push_back(part);
        const Solution s = Optimizer::optimize(p);
        QVERIFY(s.stats.usableOffcutCount >= 1);

        Project q = p;
        const StockUpdate u = takeIntoStock(q, s, true);
        QCOMPARE(u.sheetsUsed, 1);
        QCOMPARE(u.barsUsed, 1);
        QCOMPARE(q.sheets[0].quantity, 1);
        QCOMPARE(q.linearStock[0].quantity, 2);
        QCOMPARE(int(q.sheets.size()), 1 + u.sheetOffcutsAdded);
        QCOMPARE(u.barOffcutsAdded, 1);
        QCOMPARE(q.linearStock.back().priority, -1);
        QCOMPARE(q.linearStock.back().length, s.bars[0].offcut);
        for (size_t i = 1; i < q.sheets.size(); ++i) {
            QVERIFY(isUsableOffcut(q.sheets[i].length, q.sheets[i].width, q));
            QCOMPARE(q.sheets[i].priority, -1);
        }

        // The offcuts are used first in the next run.
        q.parts[0].length = 3000;
        q.parts[0].width = 3000;
        const Solution next = Optimizer::optimize(q);
        QVERIFY(next.sheets[0].stockIndex >= 1);
    }
};

QTEST_GUILESS_MAIN(LinearTest)
#include "lineartest.moc"
