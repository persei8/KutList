// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "optimizer.h"
#include "unplaced.h"

#include <QTest>

using namespace KutList;

namespace
{

// 1000 × 500 mm sheet of "Oak" in 19 mm, no trim and kerf.
Project sheetProject(int quantity = 0)
{
    Project p;
    p.kerf = 0;
    p.trim = Trim{};
    p.options.timeLimitMs = 0;
    p.options.randomRuns = 5;
    p.options.generations = 0;
    StockSheet s;
    s.name = QStringLiteral("Oak sheet");
    s.length = fromMillimetres(1000);
    s.width = fromMillimetres(500);
    s.quantity = quantity;
    s.material = QStringLiteral("Oak");
    s.thickness = fromMillimetres(19);
    p.sheets.push_back(s);
    return p;
}

Part oakPart(double l, double w, int quantity = 1)
{
    Part pt;
    pt.name = QStringLiteral("P");
    pt.length = fromMillimetres(l);
    pt.width = fromMillimetres(w);
    pt.quantity = quantity;
    pt.material = QStringLiteral("Oak");
    pt.thickness = fromMillimetres(19);
    return pt;
}

int unplacedOf(const Solution &s, int partIndex)
{
    for (const auto &u : s.unplaced) {
        if (u.partIndex == partIndex) {
            return u.count;
        }
    }
    return 0;
}

} // namespace

class UnplacedTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void noStockOfMaterial()
    {
        Project p = sheetProject();
        Part pt = oakPart(300, 200);
        pt.material = QStringLiteral("Birch");
        p.parts.push_back(pt);
        QCOMPARE(unplacedOf(Optimizer::optimize(p), 0), 1);
        QCOMPARE(diagnoseUnplaced(pt, p).reason, UnplacedReason::NoStockOfMaterial);

        // A disabled sheet does not count.
        p.parts[0].material = QStringLiteral("oak "); // matched case-insensitively and trimmed
        p.sheets[0].enabled = false;
        QCOMPARE(diagnoseUnplaced(p.parts[0], p).reason, UnplacedReason::NoStockOfMaterial);
    }

    void noStockOfThickness()
    {
        Project p = sheetProject();
        StockSheet thin = p.sheets[0];
        thin.thickness = fromMillimetres(12);
        p.sheets.push_back(thin);
        Part pt = oakPart(300, 200);
        pt.thickness = fromMillimetres(18);
        p.parts.push_back(pt);
        QCOMPARE(unplacedOf(Optimizer::optimize(p), 0), 1);
        const UnplacedDiagnosis d = diagnoseUnplaced(pt, p);
        QCOMPARE(d.reason, UnplacedReason::NoStockOfThickness);
        QCOMPARE(d.thickness, fromMillimetres(18));
        QCOMPARE(d.thicknesses, (std::vector<Length>{fromMillimetres(12), fromMillimetres(19)}));
    }

    void thicknessAmbiguous()
    {
        Project p = sheetProject();
        StockSheet thin = p.sheets[0];
        thin.thickness = fromMillimetres(12);
        p.sheets.push_back(thin);
        Part pt = oakPart(300, 200);
        pt.thickness = 0;
        p.parts.push_back(pt);
        QCOMPARE(unplacedOf(Optimizer::optimize(p), 0), 1);
        QCOMPARE(diagnoseUnplaced(pt, p).reason, UnplacedReason::ThicknessAmbiguous);
    }

    void tooLarge()
    {
        Project p = sheetProject();
        p.trim = Trim{fromMillimetres(10), fromMillimetres(10), fromMillimetres(10), fromMillimetres(10)};
        Part pt = oakPart(990, 300); // 980 mm usable
        p.parts.push_back(pt);
        QCOMPARE(unplacedOf(Optimizer::optimize(p), 0), 1);
        const UnplacedDiagnosis d = diagnoseUnplaced(pt, p);
        QCOMPARE(d.reason, UnplacedReason::TooLarge);
        QCOMPARE(d.maxLength, fromMillimetres(980));
        QCOMPARE(d.maxWidth, fromMillimetres(480));
    }

    void grainPreventsFit()
    {
        Project p = sheetProject();
        p.sheets[0].grain = Grain::Length;
        // 400 × 800 only fits rotated, but its grain runs along its length.
        Part pt = oakPart(400, 800);
        pt.grain = Grain::Length;
        p.parts.push_back(pt);
        QCOMPARE(unplacedOf(Optimizer::optimize(p), 0), 1);
        QCOMPARE(diagnoseUnplaced(pt, p).reason, UnplacedReason::GrainPreventsFit);

        // Grain along the width may be rotated onto the sheet: placed.
        p.parts[0].grain = Grain::Width;
        QCOMPARE(unplacedOf(Optimizer::optimize(p), 0), 0);
    }

    void notEnoughStock()
    {
        Project p = sheetProject(1);
        StockSheet second = p.sheets[0];
        second.quantity = 1;
        p.sheets.push_back(second);
        Part pt = oakPart(600, 400, 3); // one per sheet
        p.parts.push_back(pt);
        QCOMPARE(unplacedOf(Optimizer::optimize(p), 0), 1);
        const UnplacedDiagnosis d = diagnoseUnplaced(pt, p);
        QCOMPARE(d.reason, UnplacedReason::NotEnoughStock);
        QCOMPARE(d.stockCount, 2);
    }

    void edgeBandTooThick()
    {
        Project p = sheetProject();
        EdgeBand e;
        e.id = QStringLiteral("e");
        e.thickness = fromMillimetres(2);
        p.edgeBands.push_back(e);
        Part pt = oakPart(300, 3);
        pt.edges[EdgeL1] = QStringLiteral("e");
        pt.edges[EdgeL2] = QStringLiteral("e");
        QCOMPARE(diagnoseUnplaced(pt, p).reason, UnplacedReason::EdgeBandTooThick);
    }

    void bars()
    {
        Project p;
        p.kerf = 0;
        p.barTrim = fromMillimetres(5);
        LinearStock b;
        b.length = fromMillimetres(2400);
        b.quantity = 1;
        b.material = QStringLiteral("Pine");
        p.linearStock.push_back(b);

        LinearPart lp;
        lp.length = fromMillimetres(1000);
        lp.quantity = 3;
        lp.material = QStringLiteral("Pine");
        p.linearParts.push_back(lp);
        Solution s = Optimizer::optimize(p);
        QCOMPARE(s.unplacedLinear.size(), size_t(1));
        UnplacedDiagnosis d = diagnoseUnplaced(lp, p);
        QCOMPARE(d.reason, UnplacedReason::NotEnoughStock);
        QCOMPARE(d.stockCount, 1);

        p.linearParts[0].length = fromMillimetres(2396);
        p.linearParts[0].quantity = 1;
        d = diagnoseUnplaced(p.linearParts[0], p);
        QCOMPARE(d.reason, UnplacedReason::TooLarge);
        QCOMPARE(d.maxLength, fromMillimetres(2395));

        p.linearParts[0].material = QStringLiteral("Spruce");
        QCOMPARE(diagnoseUnplaced(p.linearParts[0], p).reason, UnplacedReason::NoStockOfMaterial);

        // Unlimited stock: no reason to report.
        p.linearParts[0].material = QStringLiteral("Pine");
        p.linearParts[0].length = fromMillimetres(1000);
        p.linearStock[0].quantity = 0;
        QCOMPARE(diagnoseUnplaced(p.linearParts[0], p).reason, UnplacedReason::Unknown);
    }
};

QTEST_GUILESS_MAIN(UnplacedTest)
#include "unplacedtest.moc"
