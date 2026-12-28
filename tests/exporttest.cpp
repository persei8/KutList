// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "exporters.h"
#include "layoutrenderer.h"
#include "optimizer.h"
#include "projectio.h"

#include <QFile>
#include <QImage>
#include <QPainter>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>

#include <cmath>

using namespace KutList;

class ExportTest : public QObject
{
    Q_OBJECT
private:
    Project m_project;
    Solution m_solution;
    QTemporaryDir m_dir;

    QString path(const char *name) const
    {
        return m_dir.filePath(QString::fromLatin1(name));
    }

private Q_SLOTS:
    void initTestCase()
    {
        const auto r = ProjectIO::load(QStringLiteral(KUTLIST_TEST_DATA "/cabinet.kutlist"));
        QVERIFY(r.ok);
        m_project = r.project;
        m_project.preCut.enabled = true;
        m_solution = Optimizer::optimize(m_project);
        QVERIFY(m_solution.stats.roughCutCount > 0);
    }

    void pdf()
    {
        QString error;
        QVERIFY2(Export::writePlanPdf(m_project, m_solution, path("plan.pdf"), Export::PdfOptions(), &error), qPrintable(error));
        QFile f(path("plan.pdf"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(f.read(5) == "%PDF-");
        QVERIFY(f.size() > 10000);
    }

    void labels()
    {
        Export::LabelOptions o;
        o.qrCode = Export::hasQrSupport();
        QVERIFY(Export::writeLabelsPdf(m_project, m_solution, path("labels.pdf"), o));
        QVERIFY(QFile(path("labels.pdf")).size() > 1000);
    }

    void images()
    {
        QVERIFY(Export::writeSheetSvg(m_project, m_solution.sheets[0], path("s.svg")));
        QFile f(path("s.svg"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(f.readAll().contains("<svg"));
        QVERIFY(Export::writeSheetPng(m_project, m_solution.sheets[0], path("s.png"), 800));
        const QImage img(path("s.png"));
        QCOMPARE(img.width(), 800);
    }

    void partColors()
    {
        const auto luminance = [](const QColor &c) {
            return 0.2126 * std::pow(c.redF(), 2.2) + 0.7152 * std::pow(c.greenF(), 2.2) + 0.0722 * std::pow(c.blueF(), 2.2);
        };
        const QColor darkInk = LayoutRenderer::Style().ink;
        for (int s = 0; s < ColorSchemeCount; ++s) {
            const ColorScheme scheme = colorSchemeFromInt(s);
            QCOMPARE(int(scheme), s);
            QSet<QRgb> seen;
            for (int i = 0; i < 40; ++i) {
                const QColor fill = LayoutRenderer::partColor(scheme, i, QStringLiteral("Oak"));
                if (scheme != ColorScheme::Material) {
                    QVERIFY2(!seen.contains(fill.rgb()), qPrintable(QStringLiteral("%1/%2").arg(s).arg(i)));
                }
                seen.insert(fill.rgb());
                const qreal a = luminance(fill) + 0.05;
                const qreal b = luminance(LayoutRenderer::inkFor(fill, darkInk)) + 0.05;
                QVERIFY2(std::max(a, b) / std::min(a, b) >= 3.9, qPrintable(fill.name()));
            }
        }
        // Different sheets differ in background and frame, in every palette.
        for (int s = 0; s < SheetPaletteCount; ++s) {
            const SheetPalette palette = sheetPaletteFromInt(s);
            QCOMPARE(int(palette), s);
            QSet<QRgb> sheets;
            QSet<QRgb> frames;
            for (int i = 0; i < 12; ++i) {
                const QColor fill = LayoutRenderer::sheetFill(palette, i);
                sheets.insert(fill.rgb());
                frames.insert(LayoutRenderer::sheetFrame(palette, i).rgb());
                // Sizes on offcuts are always written in dark ink.
                QVERIFY2((luminance(fill) + 0.05) / (luminance(darkInk) + 0.05) >= 4.5, qPrintable(fill.name()));
            }
            QCOMPARE(sheets.size(), 12);
            QCOMPARE(frames.size(), 12);
        }
        QCOMPARE(sheetPaletteFromInt(99), SheetPalette::Quiet);
        QCOMPARE(colorSchemeFromInt(99), ColorScheme::Standard);
        QCOMPARE(colorSchemeFromInt(-1), ColorScheme::Standard);
    }

    void barFrame()
    {
        // Bars of different kinds differ in the frame and in the background.
        Project p;
        p.linearStock.resize(2);
        p.linearParts.push_back({});
        LayoutRenderer::Style style;
        style.setColors({});
        QSet<QRgb> frames;
        QSet<QRgb> offcuts;
        for (int i = 0; i < 2; ++i) {
            BarLayout bar;
            bar.stockIndex = i;
            bar.length = 10000;
            bar.pieces.push_back({0, 0, 0, 5000});
            bar.offcut = 5000;
            QImage img(400, 60, QImage::Format_RGB32);
            img.fill(Qt::white);
            QPainter painter(&img);
            LayoutRenderer::paintBar(&painter, QRectF(img.rect()), p, bar, style);
            painter.end();
            QCOMPARE(img.pixelColor(100, 1), LayoutRenderer::sheetFrame(style.sheetPalette, i));
            QCOMPARE(img.pixelColor(1, 20), LayoutRenderer::sheetFrame(style.sheetPalette, i));
            frames.insert(img.pixel(100, 1));
            offcuts.insert(LayoutRenderer::sheetFill(style.sheetPalette, i).rgb());
        }
        QCOMPARE(frames.size(), 2);
        QCOMPARE(offcuts.size(), 2);
    }

    void csv()
    {
        const QString csv = Export::cutListCsv(m_project, m_solution);
        const QStringList lines = csv.trimmed().split(QLatin1Char('\n'));
        QCOMPARE(lines.size(), 1 + m_solution.stats.partCount);
        QVERIFY(csv.contains(QStringLiteral("Door")));
        // The door has bands on all four edges and a cut size of 714 x 594.
        QVERIFY(csv.contains(QStringLiteral(";716;596;19;714;594;")));
    }

    void cutDescriptions()
    {
        Cut c;
        c.vertical = false;
        c.offset = 5620;
        c.length = 20700;
        QCOMPARE(Export::cutKind(c), QStringLiteral("Rip cut"));
        QVERIFY(Export::cutDescription(m_project, c).contains(QStringLiteral("562")));
        c.method = CutMethod::FarSide;
        c.measure = 16882;
        c.deduct = 9232;
        QVERIFY(Export::fenceText(m_project, c).contains(QStringLiteral("923")));
        c.rough = true;
        QCOMPARE(Export::cutKind(c), QStringLiteral("Rough cut"));
    }
};

QTEST_MAIN(ExportTest)
#include "exporttest.moc"
