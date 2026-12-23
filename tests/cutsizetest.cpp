// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "project.h"

#include <QTest>

using namespace KutList;

class CutSizeTest : public QObject
{
    Q_OBJECT

    static Project projectWithBand(Length thickness, Length allowance)
    {
        Project p;
        EdgeBand e;
        e.id = QStringLiteral("abs2");
        e.name = QStringLiteral("ABS 2 mm");
        e.thickness = thickness;
        e.allowance = allowance;
        p.edgeBands.push_back(e);
        return p;
    }

    static Part part600x400()
    {
        Part pt;
        pt.length = fromMillimetres(600);
        pt.width = fromMillimetres(400);
        return pt;
    }

private Q_SLOTS:
    void noBanding()
    {
        const Project p = projectWithBand(20, 10);
        const CutSize cs = cutSize(part600x400(), p);
        QCOMPARE(cs.length, Length(6000));
        QCOMPARE(cs.width, Length(4000));
    }

    // Example from the plan: 600 x 400, 2 mm band on both long sides -> 600 x 396.
    void subtractWithoutAllowance()
    {
        const Project p = projectWithBand(20, 0);
        Part pt = part600x400();
        pt.edges[EdgeL1] = QStringLiteral("abs2");
        pt.edges[EdgeL2] = QStringLiteral("abs2");
        const CutSize cs = cutSize(pt, p);
        QCOMPARE(cs.length, Length(6000));
        QCOMPARE(cs.width, Length(3960));
    }

    // 2 mm band with 1 mm allowance on both long sides -> 600 x 398.
    void subtractWithAllowance()
    {
        const Project p = projectWithBand(20, 10);
        Part pt = part600x400();
        pt.edges[EdgeL1] = QStringLiteral("abs2");
        pt.edges[EdgeL2] = QStringLiteral("abs2");
        const CutSize cs = cutSize(pt, p);
        QCOMPARE(cs.length, Length(6000));
        QCOMPARE(cs.width, Length(3980));
    }

    // Subtraction switched off for the part: only the allowance applies -> 600 x 402.
    void allowanceOnly()
    {
        const Project p = projectWithBand(20, 10);
        Part pt = part600x400();
        pt.edges[EdgeL1] = QStringLiteral("abs2");
        pt.edges[EdgeL2] = QStringLiteral("abs2");
        pt.subtractEdges = false;
        const CutSize cs = cutSize(pt, p);
        QCOMPARE(cs.width, Length(4020));

        Project p2 = p;
        p2.subtractEdgeThickness = false;
        pt.subtractEdges = true;
        QCOMPARE(cutSize(pt, p2).width, Length(4020));
    }

    void shortSidesAffectLength()
    {
        const Project p = projectWithBand(20, 10);
        Part pt = part600x400();
        pt.edges[EdgeW1] = QStringLiteral("abs2");
        const CutSize cs = cutSize(pt, p);
        QCOMPARE(cs.length, Length(5990));
        QCOMPARE(cs.width, Length(4000));
    }

    void validation()
    {
        const Project p = projectWithBand(20, 0);
        Part pt = part600x400();
        QCOMPARE(validatePart(pt, p), Problem::None);
        pt.width = 0;
        QCOMPARE(validatePart(pt, p), Problem::NonPositiveSize);
        pt.width = 30;
        pt.edges[EdgeL1] = QStringLiteral("abs2");
        pt.edges[EdgeL2] = QStringLiteral("abs2");
        QCOMPARE(validatePart(pt, p), Problem::EdgeBandTooThick);
    }

    // 19 mm part, default minimum overhang 2 mm: a band needs at least 21 mm.
    void bandHeight()
    {
        Project p = projectWithBand(20, 0);
        QCOMPARE(p.minEdgeOverhang, Length(20));
        Part pt = part600x400();
        pt.thickness = fromMillimetres(19);
        pt.edges[EdgeL1] = QStringLiteral("abs2");
        pt.edges[EdgeW1] = QStringLiteral("abs2");

        // No height entered: not checked.
        QVERIFY(edgeBandsTooLow(pt, p).empty());

        p.edgeBands[0].height = fromMillimetres(21);
        QVERIFY(edgeBandsTooLow(pt, p).empty());

        p.edgeBands[0].height = fromMillimetres(20);
        const auto low = edgeBandsTooLow(pt, p);
        QCOMPARE(low.size(), size_t(1)); // used on two sides, reported once
        QCOMPARE(low[0]->id, QStringLiteral("abs2"));

        p.minEdgeOverhang = 0;
        QVERIFY(edgeBandsTooLow(pt, p).empty());
        p.edgeBands[0].height = fromMillimetres(18);
        QCOMPARE(edgeBandsTooLow(pt, p).size(), size_t(1));

        // Without a known thickness nothing is checked.
        pt.thickness = 0;
        QVERIFY(edgeBandsTooLow(pt, p).empty());

        // A part without thickness takes the one of the sheets of its material.
        pt.material = QStringLiteral("Oak");
        StockSheet s;
        s.material = QStringLiteral("Oak");
        s.thickness = fromMillimetres(19);
        p.sheets.push_back(s);
        QCOMPARE(edgeBandsTooLow(pt, p).size(), size_t(1));
    }
};

QTEST_GUILESS_MAIN(CutSizeTest)
#include "cutsizetest.moc"
