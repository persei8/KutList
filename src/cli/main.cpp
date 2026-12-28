// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

// Command line tool: optimizes a project and writes PDF, labels, CSV, SVG or PNG.

#include "exporters.h"
#include "kutlist-version.h"
#include "optimizer.h"
#include "projectio.h"
#include "unplaced.h"

#include <KLocalizedString>

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QLocale>
#include <QTextStream>

using namespace KutList;

int main(int argc, char *argv[])
{
    // Fonts and painting work without a display.
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
    QGuiApplication app(argc, argv);
    KLocalizedString::setApplicationDomain("kutlist");
    QCoreApplication::setApplicationName(QStringLiteral("kutlist-cli"));
    QCoreApplication::setApplicationVersion(QStringLiteral(KUTLIST_VERSION_STRING));

    QCommandLineParser parser;
    parser.setApplicationDescription(i18n("Optimizes a KutList project and exports the cutting plan."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("project"), i18n("Project file (.kutlist)"));
    const QCommandLineOption pdfOpt(QStringLiteral("pdf"), i18n("Write the cutting plan as PDF."), QStringLiteral("file"));
    const QCommandLineOption labelsOpt(QStringLiteral("labels"), i18n("Write part labels (A4, 3 × 8) as PDF."), QStringLiteral("file"));
    const QCommandLineOption qrOpt(QStringLiteral("qr"), i18n("Add QR codes to the labels."));
    const QCommandLineOption csvOpt(QStringLiteral("csv"), i18n("Write the placed parts as CSV."), QStringLiteral("file"));
    const QCommandLineOption svgOpt(QStringLiteral("svg"), i18n("Write each sheet as SVG: <prefix>-<n>.svg."), QStringLiteral("prefix"));
    const QCommandLineOption pngOpt(QStringLiteral("png"), i18n("Write each sheet as PNG: <prefix>-<n>.png."), QStringLiteral("prefix"));
    const QCommandLineOption timeOpt(QStringLiteral("time-limit"), i18n("Time limit of the optimization in seconds."), QStringLiteral("seconds"));
    const QCommandLineOption quietOpt({QStringLiteral("q"), QStringLiteral("quiet")}, i18n("Do not print the summary."));
    parser.addOptions({pdfOpt, labelsOpt, qrOpt, csvOpt, svgOpt, pngOpt, timeOpt, quietOpt});
    parser.process(app);

    QTextStream out(stdout);
    QTextStream err(stderr);
    if (parser.positionalArguments().size() != 1) {
        parser.showHelp(1);
    }
    const auto loaded = ProjectIO::load(parser.positionalArguments().constFirst());
    if (!loaded.ok) {
        err << i18n("Could not open the project: %1", loaded.error) << Qt::endl;
        return 1;
    }
    Project project = loaded.project;
    if (parser.isSet(timeOpt)) {
        project.options.timeLimitMs = int(parser.value(timeOpt).toDouble() * 1000.0);
    }

    const Solution solution = Optimizer::optimize(project);
    const Statistics &st = solution.stats;
    if (!parser.isSet(quietOpt)) {
        out << i18n("Sheets: %1", st.sheetCount) << Qt::endl;
        out << i18n("Parts: %1 placed, %2 not placed", st.partCount, st.unplacedCount) << Qt::endl;
        out << i18n("Usage: %1 %", QLocale().toString(st.usage() * 100.0, 'f', 1)) << Qt::endl;
        out << i18n("Cuts: %1, %2 m", st.cutCount, QLocale().toString(double(st.cutLength) / 1e4, 'f', 2)) << Qt::endl;
        if (st.roughCutCount > 0) {
            out << i18n("Rough cuts: %1, %2 m", st.roughCutCount, QLocale().toString(double(st.roughCutLength) / 1e4, 'f', 2)) << Qt::endl;
        }
        if (st.hasCost) {
            out << i18n("Cost: %1 %2", QLocale().toString(st.materialCost + st.edgeBandCost + st.linearCost, 'f', 2), project.currency) << Qt::endl;
        }
        if (st.barCount > 0 || st.linearUnplacedCount > 0) {
            out << i18n("Bars: %1, %2 pieces placed, %3 not placed, usage %4 %", st.barCount, st.linearPieceCount, st.linearUnplacedCount,
                        QLocale().toString(st.linearUsage() * 100.0, 'f', 1))
                << Qt::endl;
        }
        for (size_t i = 0; i < solution.sheets.size(); ++i) {
            out << QStringLiteral("  %1. %2: %3 %").arg(i + 1).arg(Export::sheetTitle(project, solution.sheets[i]), QLocale().toString(solution.sheets[i].usage() * 100.0, 'f', 1))
                << Qt::endl;
        }
    }

    // Parts that could not be placed, with the reason. Always shown (also
    // with --quiet): they explain exit code 2.
    auto reportUnplaced = [&](const QString &title, const std::vector<UnplacedPart> &list, auto partAt, bool bars) {
        if (list.empty()) {
            return;
        }
        err << title << Qt::endl;
        for (const UnplacedPart &u : list) {
            const auto &part = partAt(u.partIndex);
            const QString name = part.name.trimmed().isEmpty() ? i18nc("%1 row number in the table", "Row %1", u.partIndex + 1) : part.name;
            QString line = i18ncp("%2 part name", "%2: 1 piece not placed.", "%2: %1 pieces not placed.", u.count, name);
            const QString reason = Export::unplacedReason(project, diagnoseUnplaced(part, project), part.material, bars);
            if (!reason.isEmpty()) {
                line += QLatin1Char(' ') + reason;
            }
            err << QStringLiteral("  ") << line << Qt::endl;
        }
    };
    reportUnplaced(i18n("Parts not placed:"), solution.unplaced, [&](int i) -> const Part & { return project.parts[size_t(i)]; }, false);
    reportUnplaced(i18n("Bar parts not placed:"), solution.unplacedLinear, [&](int i) -> const LinearPart & { return project.linearParts[size_t(i)]; }, true);

    QString error;
    bool ok = true;
    auto check = [&](bool result) {
        if (!result) {
            err << error << Qt::endl;
            ok = false;
        }
    };
    if (parser.isSet(pdfOpt)) {
        check(Export::writePlanPdf(project, solution, parser.value(pdfOpt), Export::PdfOptions(), &error));
    }
    if (parser.isSet(labelsOpt)) {
        Export::LabelOptions lo;
        lo.qrCode = parser.isSet(qrOpt);
        if (lo.qrCode && !Export::hasQrSupport()) {
            err << i18n("QR codes are not available in this build.") << Qt::endl;
        }
        check(Export::writeLabelsPdf(project, solution, parser.value(labelsOpt), lo, &error));
    }
    if (parser.isSet(csvOpt)) {
        check(Export::writeTextFile(parser.value(csvOpt), Export::cutListCsv(project, solution), &error));
    }
    for (size_t i = 0; i < solution.sheets.size(); ++i) {
        if (parser.isSet(svgOpt)) {
            check(Export::writeSheetSvg(project, solution.sheets[i], QStringLiteral("%1-%2.svg").arg(parser.value(svgOpt)).arg(i + 1), &error));
        }
        if (parser.isSet(pngOpt)) {
            check(Export::writeSheetPng(project, solution.sheets[i], QStringLiteral("%1-%2.png").arg(parser.value(pngOpt)).arg(i + 1), 2000, &error));
        }
    }
    if (!ok) {
        return 1;
    }
    return solution.unplaced.empty() && solution.unplacedLinear.empty() ? 0 : 2;
}
