// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "projectio.h"

#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

using namespace KutList;

class ProjectIOTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void loadReference()
    {
        const auto r = ProjectIO::load(QStringLiteral(KUTLIST_TEST_DATA "/cabinet.kutlist"));
        QVERIFY2(r.ok, qPrintable(r.error));
        const Project &p = r.project;
        QCOMPARE(p.name, QStringLiteral("Base cabinet 600"));
        QCOMPARE(p.kerf, Length(32));
        QCOMPARE(p.sheets[0].trim, Length(100));
        QCOMPARE(p.defaultAllowance, Length(10));
        // Version 1 file: the material list is converted to names on the items.
        QCOMPARE(p.sheets[0].material, QStringLiteral("Melamine white 19 mm"));
        QCOMPARE(p.sheets[0].thickness, Length(190));
        QCOMPARE(p.parts[0].material, p.sheets[0].material);
        QCOMPARE(p.parts[0].thickness, Length(190));
        QCOMPARE(p.edgeBands.size(), size_t(2));
        QCOMPARE(p.edgeBands[1].thickness, Length(4));
        QCOMPARE(p.sheets.size(), size_t(2));
        QCOMPARE(p.sheets[0].quantity, 0);
        QCOMPARE(p.sheets[0].grain, Grain::Length);
        QCOMPARE(p.parts.size(), size_t(7));
        QCOMPARE(p.parts[4].edges[EdgeW2], QStringLiteral("abs2"));
        QVERIFY(!p.parts[6].enabled);
        QCOMPARE(p.options.timeLimitMs, 0);
    }

    void oldMaterialsAreConverted()
    {
        const QByteArray json = R"({
            "format": "kutlist", "version": 2,
            "materials": [ { "id": "m1", "name": "Birch plywood", "thickness": 18, "pricePerSquareMetre": 20 } ],
            "sheets": [ { "name": "S", "length": 2500, "width": 1250, "material": "m1" } ],
            "parts": [ { "name": "P", "length": 500, "width": 300, "material": "m1", "thickness": 12 } ],
            "linearParts": [ { "name": "L", "length": 500, "material": "m1" } ]
        })";
        const auto r = ProjectIO::deserialize(json);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.project.sheets[0].material, QStringLiteral("Birch plywood"));
        QCOMPARE(r.project.sheets[0].thickness, Length(180));
        QCOMPARE(r.project.sheets[0].price, 62.5); // 2.5 m × 1.25 m × 20
        QCOMPARE(r.project.parts[0].material, QStringLiteral("Birch plywood"));
        QCOMPARE(r.project.parts[0].thickness, Length(120)); // own value kept
        QCOMPARE(r.project.linearParts[0].material, QStringLiteral("Birch plywood"));
        // Written back without the material list.
        QVERIFY(!ProjectIO::toJson(r.project).contains(QStringLiteral("materials")));
    }

    void oldTrimIsConverted()
    {
        // Up to version 3 the trim was a project setting.
        const auto r = ProjectIO::deserialize(R"({
            "format": "kutlist", "version": 3, "barTrim": 5,
            "trim": { "top": 10, "bottom": 0, "left": 12, "right": 10 },
            "sheets": [ { "name": "S", "length": 2500, "width": 1250 } ],
            "linearStock": [ { "name": "B", "length": 2400 } ]
        })");
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.project.sheets[0].trim, Length(120));
        QCOMPARE(r.project.linearStock[0].trim, Length(50));
        const QJsonObject json = ProjectIO::toJson(r.project);
        QVERIFY(!json.contains(QStringLiteral("trim")));
        QVERIFY(!json.contains(QStringLiteral("barTrim")));
        QVERIFY(ProjectIO::fromJson(json).project == r.project);
        // Without a value there is no trim.
        const auto none = ProjectIO::deserialize(R"({ "format": "kutlist", "version": 4, "sheets": [ { "length": 2500, "width": 1250 } ] })");
        QCOMPARE(none.project.sheets[0].trim, Length(0));
    }

    void roundTrip()
    {
        const auto r = ProjectIO::load(QStringLiteral(KUTLIST_TEST_DATA "/cabinet.kutlist"));
        QVERIFY(r.ok);
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("copy.kutlist"));
        QString error;
        QVERIFY2(ProjectIO::save(r.project, path, &error), qPrintable(error));
        const auto r2 = ProjectIO::load(path);
        QVERIFY2(r2.ok, qPrintable(r2.error));
        QVERIFY(r.project == r2.project);
    }

    void minEdgeOverhang()
    {
        Project p;
        QCOMPARE(p.minEdgeOverhang, Length(20));
        // Older files without the key get the default.
        const auto old = ProjectIO::deserialize(R"({ "format": "kutlist", "version": 3 })");
        QVERIFY2(old.ok, qPrintable(old.error));
        QCOMPARE(old.project.minEdgeOverhang, Length(20));
        p.minEdgeOverhang = 15;
        const auto r = ProjectIO::deserialize(ProjectIO::serialize(p));
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.project.minEdgeOverhang, Length(15));
    }

    void rejectInvalid()
    {
        QVERIFY(!ProjectIO::deserialize("not json").ok);
        QVERIFY(!ProjectIO::deserialize(R"({"format":"other","version":1})").ok);
        QVERIFY(!ProjectIO::deserialize(R"({"format":"kutlist"})").ok);
        QVERIFY(!ProjectIO::deserialize(R"({"format":"kutlist","version":999})").ok);
        QVERIFY(ProjectIO::deserialize(R"({"format":"kutlist","version":1})").ok);
    }

    void version1HasPreCutDisabled()
    {
        const auto r = ProjectIO::load(QStringLiteral(KUTLIST_TEST_DATA "/cabinet.kutlist"));
        QVERIFY(r.ok);
        QVERIFY(!r.project.preCut.enabled);
        QCOMPARE(r.project.preCut.maxLength, Length(15000));
    }

    void preCutRoundTrip()
    {
        Project p;
        p.preCut.enabled = true;
        p.preCut.maxLength = 12000;
        p.preCut.maxWidth = 6000;
        p.preCut.kerf = 20;
        p.preCut.tolerance = 15;
        p.fence.enabled = true;
        p.fence.max = 6500;
        p.fence.minStrip = 150;
        p.options.objective = Objective::MinimizeFenceChanges;
        p.options.generations = 7;
        EdgeBand b;
        b.id = QStringLiteral("b");
        b.pricePerMetre = 0.25;
        p.edgeBands.push_back(b);
        const auto r = ProjectIO::fromJson(ProjectIO::toJson(p));
        QVERIFY(r.ok);
        QVERIFY(r.project == p);
    }

    void costObjectiveRoundTrip()
    {
        Project p;
        p.options.objective = Objective::MinimizeCost;
        const auto r = ProjectIO::fromJson(ProjectIO::toJson(p));
        QVERIFY(r.ok);
        QCOMPARE(r.project.options.objective, Objective::MinimizeCost);
    }

    void decimalsAreKept()
    {
        Project p;
        Part pt;
        pt.length = 6005;
        pt.width = 4000;
        p.parts.push_back(pt);
        const QJsonObject json = ProjectIO::toJson(p);
        const auto r = ProjectIO::fromJson(json);
        QVERIFY(r.ok);
        QCOMPARE(r.project.parts[0].length, Length(6005));
        QCOMPARE(r.project.parts[0].width, Length(4000));
    }
};

QTEST_GUILESS_MAIN(ProjectIOTest)
#include "projectiotest.moc"
