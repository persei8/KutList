// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "exporters.h"
#include "optimizer.h"
#include "projectio.h"

#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>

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

    void pdfListOverSeveralPages()
    {
        Project p = m_project;
        const Part part = p.parts[0];
        for (int i = 0; i < 80; ++i) {
            p.parts.push_back(part);
        }
        Export::PdfOptions o;
        QVERIFY(Export::writePlanPdf(p, m_solution, path("long.pdf"), o));
        QFile f(path("long.pdf"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray pdf = f.readAll();

        // Every page has a footer, also those that a list goes on to. Its grey is not used elsewhere.
        int pages = 0;
        int footers = 0;
        for (qsizetype at = 0; (at = pdf.indexOf("stream\n", at)) >= 0;) {
            at += 7;
            const qsizetype end = pdf.indexOf("endstream", at);
            if (end < 0) {
                break;
            }
            // qUncompress() expects the size in front of the data.
            const QByteArray content = qUncompress(QByteArray(4, '\0') + pdf.mid(at, end - at));
            pages += content.contains(" Tf") ? 1 : 0;
            footers += content.contains("0.46666") ? 1 : 0;
            at = end + 9;
        }
        QVERIFY(pages > int(m_solution.sheets.size()));
        QCOMPARE(footers, pages);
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
