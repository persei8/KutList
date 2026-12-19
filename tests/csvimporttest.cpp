// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "csvimport.h"

#include <QTest>

using namespace KutList;
using namespace KutList::CsvImport;

class CsvImportTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void delimiter()
    {
        QCOMPARE(detectDelimiter(QStringLiteral("a;b;c\n1;2;3\n")), QLatin1Char(';'));
        QCOMPARE(detectDelimiter(QStringLiteral("a\tb\n1\t2\n")), QLatin1Char('\t'));
        QCOMPARE(detectDelimiter(QStringLiteral("a,b\n1,2\n")), QLatin1Char(','));
    }

    void quoting()
    {
        const auto rows = parse(QStringLiteral("name,length\n\"Side, left\",720\n\"He said \"\"hi\"\"\",5\n\n"), QLatin1Char(','));
        QCOMPARE(rows.size(), 3);
        QCOMPARE(rows[1][0], QStringLiteral("Side, left"));
        QCOMPARE(rows[2][0], QStringLiteral("He said \"hi\""));
        QCOMPARE(rows[2][1], QStringLiteral("5"));
    }

    void guess()
    {
        QCOMPARE(guessField(QStringLiteral("Länge")), Field::Length);
        QCOMPARE(guessField(QStringLiteral("Breite")), Field::Width);
        QCOMPARE(guessField(QStringLiteral("Anzahl")), Field::Quantity);
        QCOMPARE(guessField(QStringLiteral("Name")), Field::Name);
        QCOMPARE(guessField(QStringLiteral("whatever")), Field::Ignore);
    }

    void importParts()
    {
        Project project;
        Material m;
        m.id = QStringLiteral("m1");
        m.name = QStringLiteral("Oak");
        project.materials.push_back(m);

        const QString text = QStringLiteral(
            "Name;Länge;Breite;Anzahl;Material;L1\n"
            "Side;720;560;2;oak;2\n"
            "Shelf;560,5;500;1;Birch;\n"
            "Broken;;500;1;;\n");
        const auto rows = parse(text, detectDelimiter(text));
        QList<Field> mapping;
        for (const QString &h : rows[0]) {
            mapping << guessField(h);
        }
        mapping[5] = Field::EdgeL1;
        const Result r = toParts(rows, mapping, true, project);
        QCOMPARE(r.parts.size(), size_t(2));
        QCOMPARE(r.skippedRows, 1);
        QCOMPARE(r.parts[0].quantity, 2);
        QCOMPARE(r.parts[0].materialId, QStringLiteral("m1"));
        QCOMPARE(r.parts[1].length, Length(5605));
        QCOMPARE(r.newMaterials.size(), size_t(1));
        QCOMPARE(r.newMaterials[0].name, QStringLiteral("Birch"));
        QCOMPARE(r.newEdgeBands.size(), size_t(1));
        QCOMPARE(r.newEdgeBands[0].thickness, Length(20));
        QCOMPARE(r.parts[0].edges[EdgeL1], r.newEdgeBands[0].id);
    }
};

QTEST_GUILESS_MAIN(CsvImportTest)
#include "csvimporttest.moc"
