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
        QCOMPARE(p.trim.left, Length(100));
        QCOMPARE(p.defaultAllowance, Length(10));
        QCOMPARE(p.materials.size(), size_t(2));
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

    void rejectInvalid()
    {
        QVERIFY(!ProjectIO::deserialize("not json").ok);
        QVERIFY(!ProjectIO::deserialize(R"({"format":"other","version":1})").ok);
        QVERIFY(!ProjectIO::deserialize(R"({"format":"kutlist"})").ok);
        QVERIFY(!ProjectIO::deserialize(R"({"format":"kutlist","version":999})").ok);
        QVERIFY(ProjectIO::deserialize(R"({"format":"kutlist","version":1})").ok);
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
