// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "projectcontroller.h"
#include "tablemodels.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QSignalSpy>
#include <QStandardPaths>
#include <QDir>
#include <QTemporaryFile>
#include <QTest>

using namespace KutList;

class ModelsTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        KLocalizedString::setApplicationDomain("kutlist");
    }

    void editAndUndo()
    {
        ProjectController c;
        PartsModel *parts = c.parts();
        QCOMPARE(parts->rowCount(), 0);
        parts->addRow();
        QCOMPARE(parts->rowCount(), 1);
        QVERIFY(parts->setData(parts->index(0, PartsModel::Length), QStringLiteral("600")));
        QVERIFY(parts->setData(parts->index(0, PartsModel::Width), QStringLiteral("400,5")));
        QCOMPARE(c.project().parts[0].length, Length(6000));
        QCOMPARE(c.project().parts[0].width, Length(4005));
        QVERIFY(c.isModified());

        // Invalid input is rejected and does not create an undo step.
        QVERIFY(!parts->setData(parts->index(0, PartsModel::Length), QStringLiteral("abc")));
        QCOMPARE(c.project().parts[0].length, Length(6000));

        c.undo();
        QCOMPARE(c.project().parts[0].width, Length(0));
        c.undo();
        c.undo();
        QCOMPARE(parts->rowCount(), 0);
        QVERIFY(!c.isModified());
        c.redo();
        QCOMPARE(parts->rowCount(), 1);
    }

    void colorScheme()
    {
        {
            ProjectController c;
            QSignalSpy spy(&c, &ProjectController::planColorsChanged);
            c.setColorScheme(3);
            QCOMPARE(c.colorScheme(), 3);
            QCOMPARE(spy.count(), 1);
            c.setColorScheme(99); // unknown: standard colours
            QCOMPARE(c.colorScheme(), 0);
            c.setColorScheme(2);
            c.setSheetPalette(1);
        }
        // Remembered for the next start.
        ProjectController c;
        QCOMPARE(c.colorScheme(), 2);
        QCOMPARE(c.sheetPalette(), 1);
        c.setColorScheme(0);
        c.setSheetPalette(0);
    }

    void preCutWarning()
    {
        ProjectController c;
        PartsModel *parts = c.parts();
        parts->addRow();
        QVERIFY(parts->setData(parts->index(0, PartsModel::Length), QStringLiteral("1800")));
        QVERIFY(parts->setData(parts->index(0, PartsModel::Width), QStringLiteral("600")));
        const QModelIndex idx = parts->index(0, PartsModel::Name);
        QVERIFY(parts->data(idx, ProjectTableModel::WarningRole).toString().isEmpty());
        c.setOption(QStringLiteral("preCutEnabled"), true);
        QVERIFY(!parts->data(idx, ProjectTableModel::WarningRole).toString().isEmpty());
        c.setOption(QStringLiteral("preCutMaxLength"), QStringLiteral("2000"));
        QVERIFY(parts->data(idx, ProjectTableModel::WarningRole).toString().isEmpty());
    }

    void edgeBandHeightWarning()
    {
        ProjectController c;
        PartsModel *parts = c.parts();
        parts->addRow();
        QVERIFY(parts->setData(parts->index(0, PartsModel::Length), QStringLiteral("600")));
        QVERIFY(parts->setData(parts->index(0, PartsModel::Width), QStringLiteral("400")));
        // Default project: 19 mm sheet, band 22 mm high, minimum overhang 2 mm.
        QCOMPARE(c.project().parts[0].thickness, fromMillimetres(19));
        parts->setData(parts->index(0, PartsModel::EdgeL1), 1);
        const QModelIndex idx = parts->index(0, PartsModel::Name);
        QVERIFY(parts->data(idx, ProjectTableModel::WarningRole).toString().isEmpty());

        c.setOption(QStringLiteral("minEdgeOverhang"), QStringLiteral("4"));
        QCOMPARE(c.option(QStringLiteral("minEdgeOverhang")).toString(), QStringLiteral("4"));
        QVERIFY(!parts->data(idx, ProjectTableModel::WarningRole).toString().isEmpty());

        QVERIFY(c.edgeBands()->setData(c.edgeBands()->index(0, EdgeBandsModel::Height), QStringLiteral("23")));
        QVERIFY(parts->data(idx, ProjectTableModel::WarningRole).toString().isEmpty());
    }

    void edgeBandsAndCutSize()
    {
        ProjectController c;
        PartsModel *parts = c.parts();
        parts->addRow();
        parts->setData(parts->index(0, PartsModel::Length), QStringLiteral("600"));
        parts->setData(parts->index(0, PartsModel::Width), QStringLiteral("400"));
        // Option 1 is the first edge band of the default project (ABS 2 mm, no allowance).
        parts->setData(parts->index(0, PartsModel::EdgeL1), 1);
        parts->setData(parts->index(0, PartsModel::EdgeL2), 1);
        QCOMPARE(parts->data(parts->index(0, PartsModel::CutSize)).toString(), QStringLiteral("600 × 399"));
        QCOMPARE(parts->data(parts->index(0, PartsModel::EdgeL1), Qt::EditRole).toInt(), 1);

        // Deleting the edge band clears the references.
        c.edgeBands()->removeRowList({0});
        QVERIFY(c.project().parts[0].edges[EdgeL1].isEmpty());
        QCOMPARE(parts->data(parts->index(0, PartsModel::CutSize)).toString(), QStringLiteral("600 × 400"));
    }

    void edgeDialogAndGrainCycle()
    {
        ProjectController c;
        PartsModel *parts = c.parts();
        parts->pasteText(0, PartsModel::Name, QStringLiteral("A\t600\t400\nB\t500\t300\n"));
        QVERIFY(parts->columnHidden(PartsModel::EdgeL1));
        QVERIFY(!parts->columnHidden(PartsModel::Edges));

        // Both rows in one undo step; -1 keeps a side.
        parts->setEdgeSettings({0, 1}, {1, 1, 0, -1}, 0);
        QCOMPARE(c.project().parts[1].edges[EdgeL2], c.project().edgeBands[0].id);
        QVERIFY(c.project().parts[1].edges[EdgeW1].isEmpty());
        QVERIFY(!c.project().parts[1].subtractEdges);
        const QStringList sides = parts->data(parts->index(0, PartsModel::Edges)).toStringList();
        QCOMPARE(sides.size(), 4);
        QVERIFY(!sides[0].isEmpty());
        QVERIFY(sides[2].isEmpty());
        const QVariantMap settings = parts->edgeSettings(0);
        QCOMPARE(settings.value(QStringLiteral("edges")).toList().value(1).toInt(), 1);
        QCOMPARE(settings.value(QStringLiteral("subtract")).toBool(), false);
        c.undo();
        QVERIFY(c.project().parts[0].edges[EdgeL1].isEmpty());
        QVERIFY(c.project().parts[1].subtractEdges);

        QCOMPARE(c.project().parts[0].grain, Grain::None);
        parts->cycleGrain(0);
        QCOMPARE(c.project().parts[0].grain, Grain::Length);
        parts->cycleGrain(0);
        QCOMPARE(c.project().parts[0].grain, Grain::Width);
        parts->cycleGrain(0);
        QCOMPARE(c.project().parts[0].grain, Grain::None);
    }

    void importStockSheetsCsv()
    {
        QTemporaryFile file(QDir::tempPath() + QStringLiteral("/sheetsXXXXXX.csv"));
        QVERIFY(file.open());
        file.write("\xEF\xBB\xBFLength,Width,Qty,Material,Label,Enabled,Grain direction,Top band,Left band,Bottom band,Right band\r\n"
                   "1100,820,3,Esche 19,,true,v,,,,\r\n");
        file.close();
        ProjectController c;
        const int sheetsBefore = c.sheets()->rowCount();
        const QUrl url = QUrl::fromLocalFile(file.fileName());
        const QVariantMap preview = c.csvPreview(url);
        QVERIFY(preview.value(QStringLiteral("hasHeader")).toBool());
        QCOMPARE(c.importCsv(url, QString(), preview.value(QStringLiteral("mapping")).toList(), true, QStringLiteral("sheets")), 1);
        QCOMPARE(c.sheets()->rowCount(), sheetsBefore + 1);
        QCOMPARE(c.project().sheets.back().quantity, 3);
        QCOMPARE(c.project().sheets.back().grain, Grain::Length);
        c.undo();
        QCOMPARE(c.sheets()->rowCount(), sheetsBefore);
    }

    void thickness()
    {
        ProjectController c;
        PartsModel *parts = c.parts();
        parts->addRow();
        // A new part takes material and thickness of the first sheet (19 mm).
        QCOMPARE(parts->data(parts->index(0, PartsModel::Thickness)).toString(), QStringLiteral("19"));
        QCOMPARE(c.project().parts[0].material, c.project().sheets[0].material);
        QVERIFY(parts->setData(parts->index(0, PartsModel::Thickness), QStringLiteral("18")));
        QCOMPARE(c.project().parts[0].thickness, Length(180));
        // Without an own value the thickness of the sheets of the material is shown.
        QVERIFY(parts->setData(parts->index(0, PartsModel::Thickness), QString()));
        QCOMPARE(c.project().parts[0].thickness, Length(0));
        QCOMPARE(parts->data(parts->index(0, PartsModel::Thickness)).toString(), QStringLiteral("19"));
        QVERIFY(!parts->setData(parts->index(0, PartsModel::Thickness), QStringLiteral("abc")));
    }

    void pasteFromSpreadsheet()
    {
        ProjectController c;
        PartsModel *parts = c.parts();
        const int n = parts->pasteText(0, PartsModel::Name, QStringLiteral("Side\t720\t560\t19\t2\nShelf\t560\t500\t\t3\n"));
        QCOMPARE(n, 2);
        QCOMPARE(parts->rowCount(), 2);
        QCOMPARE(c.project().parts[1].name, QStringLiteral("Shelf"));
        QCOMPARE(c.project().parts[1].quantity, 3);
        // One undo step for the whole paste.
        c.undo();
        QCOMPARE(parts->rowCount(), 0);
    }

    void bulkEditAndSwap()
    {
        ProjectController c;
        PartsModel *parts = c.parts();
        parts->pasteText(0, PartsModel::Name, QStringLiteral("A\t100\t50\nB\t200\t80\n"));
        parts->setColumnValue({0, 1}, PartsModel::Grain, 1);
        QCOMPARE(c.project().parts[0].grain, Grain::Length);
        QCOMPARE(c.project().parts[1].grain, Grain::Length);
        parts->swapDimensions({1});
        QCOMPARE(c.project().parts[1].length, Length(800));
        QCOMPARE(c.project().parts[1].width, Length(2000));
        QCOMPARE(c.project().parts[1].grain, Grain::Width);
        parts->duplicateRows({0});
        QCOMPARE(parts->rowCount(), 3);
        QCOMPARE(c.project().parts[1].name, QStringLiteral("A"));
    }

    void optimizeInBackground()
    {
        ProjectController c;
        c.parts()->pasteText(0, PartsModel::Name, QStringLiteral("A\t700\t500\t\t4\n"));
        c.setOption(QStringLiteral("timeLimit"), 1);
        QSignalSpy spy(&c, &ProjectController::solutionChanged);
        c.optimize();
        QVERIFY(c.isBusy());
        QVERIFY(spy.wait(10000));
        QVERIFY(c.hasSolution());
        QCOMPARE(c.statistics().value(QStringLiteral("parts")).toInt(), 4);
        QCOMPARE(c.resultSheets().size(), 1);
        QVERIFY(!c.isSolutionOutdated());
        c.parts()->setData(c.parts()->index(0, PartsModel::Quantity), QStringLiteral("5"));
        QVERIFY(c.isSolutionOutdated());
    }

    void columnHelp()
    {
        ProjectController c;
        QVERIFY(!c.sheets()->columnHelp(SheetsModel::Trim).isEmpty());
        QVERIFY(!c.sheets()->columnHelp(SheetsModel::Priority).isEmpty());
        QVERIFY(!c.linearStock()->columnHelp(LinearStockModel::Trim).isEmpty());
        QVERIFY(!c.linearStock()->columnHelp(LinearStockModel::Priority).isEmpty());
        QVERIFY(c.sheets()->columnHelp(SheetsModel::Name).isEmpty());
    }

    void decimalComma()
    {
        const QLocale before;
        QLocale::setDefault(QLocale(QLocale::German));
        ProjectController c;
        // A single column with decimal commas is not split at the comma.
        c.parts()->pasteText(0, PartsModel::Length, QStringLiteral("600,5\n300\n"));
        QCOMPARE(c.project().parts[0].length, KutList::Length(6005));
        QCOMPARE(c.project().parts[1].length, KutList::Length(3000));
        QCOMPARE(c.parts()->data(c.parts()->index(0, PartsModel::Length), Qt::DisplayRole).toString(), QStringLiteral("600,5"));
        // Several columns separated by commas still work.
        c.parts()->pasteText(0, PartsModel::Name, QStringLiteral("Side,700,400\n"));
        QCOMPARE(c.project().parts[0].length, KutList::Length(7000));
        QCOMPARE(c.project().parts[0].width, KutList::Length(4000));
        QLocale::setDefault(before);
    }

    void unplacedReasonInTable()
    {
        ProjectController c;
        c.sheets()->setData(c.sheets()->index(0, SheetsModel::Trim), QStringLiteral("10"));
        // Longer than the default 2800 mm sheet.
        c.parts()->pasteText(0, PartsModel::Name, QStringLiteral("Too long\t3000\t500\t\t1\n"));
        c.setOption(QStringLiteral("timeLimit"), 1);
        QSignalSpy spy(&c, &ProjectController::solutionChanged);
        c.optimize();
        QVERIFY(spy.wait(10000));
        QCOMPARE(c.unplacedCount(0), 1);
        const QString warning = c.parts()->data(c.parts()->index(0, PartsModel::Name), ProjectTableModel::WarningRole).toString();
        // The reason names the usable size of the sheet (trim subtracted).
        const Project &p = c.project();
        QCOMPARE(p.sheets[0].trim, fromMillimetres(10));
        const QString usable = c.formatLength(p.sheets[0].length - 2 * p.sheets[0].trim) + QStringLiteral(" × ")
            + c.formatLength(p.sheets[0].width - 2 * p.sheets[0].trim);
        QVERIFY2(warning.contains(usable), qPrintable(warning));
    }

    void firstStart()
    {
        KConfigGroup general = KSharedConfig::openConfig()->group(QStringLiteral("General"));
        const auto reset = [&] {
            general.deleteEntry("FirstStartDone");
            general.deleteEntry("AutoOptimize");
        };
        const auto asked = [] {
            return ProjectController().isFirstStart();
        };
        reset();
        QVERIFY(asked());
        // Settings of an earlier version: not a new user.
        general.writeEntry("AutoOptimize", false);
        QVERIFY(!asked());
        // Set by hand to see the dialog again, whatever else is there.
        general.writeEntry("FirstStartDone", false);
        QVERIFY(asked());
        // Closing the dialog is remembered.
        ProjectController().finishFirstStart();
        QVERIFY(!asked());
        reset();
    }
};

QTEST_MAIN(ModelsTest)
#include "modelstest.moc"
