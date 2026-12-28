// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "exporters.h"
#include "layoutrenderer.h"

#include <KLocalizedString>

#include <QDate>
#include <QFontMetricsF>
#include <QImage>
#include <QLocale>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>
#include <QSvgGenerator>

#ifdef HAVE_PRISON
#include <Prison/Barcode>
#endif

#include <functional>

namespace KutList::Export
{

namespace
{

constexpr int kResolution = 300; // dpi of the PDF writer

qreal mm(qreal v)
{
    return v * kResolution / 25.4;
}

qreal pt(qreal v)
{
    return v * kResolution / 72.0;
}

QFont pdfFont(qreal points, bool bold = false)
{
    QFont f(QStringLiteral("Sans Serif"));
    f.setPixelSize(int(pt(points)));
    f.setBold(bold);
    return f;
}

QString partName(const Project &p, int partIndex)
{
    if (partIndex < 0 || partIndex >= int(p.parts.size())) {
        return {};
    }
    const Part &part = p.parts[partIndex];
    return part.name.isEmpty() ? i18n("Row %1", partIndex + 1) : part.name;
}

QString materialName(const Project &, const QString &material)
{
    return material.trimmed();
}

QString sizeText(const Project &p, Length a, Length b)
{
    return QStringLiteral("%1 × %2").arg(formatLength(a, p.unit), formatLength(b, p.unit));
}

QString edgesText(const Project &p, const Part &part)
{
    static const char *names[EdgeCount] = {"L1", "L2", "W1", "W2"};
    QStringList out;
    for (int e = 0; e < EdgeCount; ++e) {
        if (const EdgeBand *b = p.edgeBand(part.edges[e])) {
            out << QStringLiteral("%1: %2").arg(QLatin1String(names[e]), b->name);
        }
    }
    return out.join(QStringLiteral(", "));
}

QString money(const Project &p, double v)
{
    return QStringLiteral("%1 %2").arg(QLocale().toString(v, 'f', 2), p.currency);
}

/// Simple table writer with page breaks and a repeated header row.
class TableWriter
{
public:
    struct Column {
        QString title;
        qreal width; ///< fraction of the table width
        Qt::Alignment align = Qt::AlignLeft;
    };

    /// newPage starts a page for the rest of the table and returns the y below its title.
    TableWriter(QPainter &painter, std::function<qreal()> newPage, const QRectF &area, std::vector<Column> columns)
        : m_painter(painter)
        , m_newPage(std::move(newPage))
        , m_area(area)
        , m_columns(std::move(columns))
        , m_y(area.top())
    {
    }

    void setY(qreal y)
    {
        m_y = y;
    }
    qreal y() const
    {
        return m_y;
    }

    void header()
    {
        m_painter.setFont(pdfFont(8.5, true));
        drawRow(headerTitles(), true);
    }

    void row(const QStringList &cells)
    {
        m_painter.setFont(pdfFont(8.5));
        const qreal h = rowHeight();
        if (m_y + h > m_area.bottom()) {
            m_y = m_newPage();
            header();
            m_painter.setFont(pdfFont(8.5));
        }
        drawRow(cells, false);
    }

private:
    QStringList headerTitles() const
    {
        QStringList t;
        for (const auto &c : m_columns) {
            t << c.title;
        }
        return t;
    }

    qreal rowHeight() const
    {
        return QFontMetricsF(m_painter.font()).height() * 1.35;
    }

    void drawRow(const QStringList &cells, bool isHeader)
    {
        const qreal h = rowHeight();
        if (isHeader) {
            m_painter.fillRect(QRectF(m_area.left(), m_y, m_area.width(), h), QColor(0xee, 0xee, 0xee));
        }
        qreal x = m_area.left();
        const QFontMetricsF fm(m_painter.font());
        m_painter.setPen(Qt::black);
        for (size_t i = 0; i < m_columns.size(); ++i) {
            const qreal w = m_columns[i].width * m_area.width();
            const QRectF cell(x + mm(1), m_y, w - mm(2), h);
            const QString text = i < size_t(cells.size()) ? cells[int(i)] : QString();
            m_painter.drawText(cell, int(m_columns[i].align | Qt::AlignVCenter), fm.elidedText(text, Qt::ElideRight, cell.width()));
            x += w;
        }
        m_painter.setPen(QPen(QColor(0xcc, 0xcc, 0xcc), mm(0.2)));
        m_painter.drawLine(QPointF(m_area.left(), m_y + h), QPointF(m_area.right(), m_y + h));
        m_y += h;
    }

    QPainter &m_painter;
    std::function<qreal()> m_newPage;
    QRectF m_area;
    std::vector<Column> m_columns;
    qreal m_y;
};

/// Title of a list below other content of a page, like pageTitle(); returns the y below it.
qreal sectionTitle(QPainter &painter, const QRectF &area, qreal y, const QString &title)
{
    painter.setPen(Qt::black);
    painter.setFont(pdfFont(14, true));
    const qreal h = QFontMetricsF(painter.font()).height();
    painter.drawText(QRectF(area.left(), y, area.width(), h), Qt::AlignLeft | Qt::AlignVCenter, title);
    return y + h + mm(2);
}

/// Title line at the top of a page; returns the y below it.
qreal pageTitle(QPainter &painter, const QRectF &area, const QString &title, const QString &subtitle)
{
    painter.setPen(Qt::black);
    painter.setFont(pdfFont(14, true));
    const qreal h1 = QFontMetricsF(painter.font()).height();
    painter.drawText(QRectF(area.left(), area.top(), area.width(), h1), Qt::AlignLeft | Qt::AlignVCenter, title);
    painter.setFont(pdfFont(9));
    const qreal h2 = QFontMetricsF(painter.font()).height();
    painter.setPen(QColor(0x55, 0x55, 0x55));
    painter.drawText(QRectF(area.left(), area.top() + h1, area.width(), h2), Qt::AlignLeft | Qt::AlignVCenter, subtitle);
    painter.setPen(Qt::black);
    return area.top() + h1 + h2 + mm(4);
}

QString footerText(const Project &project)
{
    return i18nc("PDF footer: project name, date", "%1 · %2 · KutList",
                 project.name.isEmpty() ? i18n("Untitled") : project.name,
                 QLocale().toString(QDate::currentDate(), QLocale::ShortFormat));
}

void drawFooter(QPainter &painter, const QRectF &page, const QString &text, int pageNumber)
{
    painter.setFont(pdfFont(7.5));
    painter.setPen(QColor(0x77, 0x77, 0x77));
    const QRectF r(page.left(), page.bottom() + mm(2), page.width(), mm(5));
    painter.drawText(r, Qt::AlignLeft | Qt::AlignVCenter, text);
    painter.drawText(r, Qt::AlignRight | Qt::AlignVCenter, i18n("Page %1", pageNumber));
    painter.setPen(Qt::black);
}

LayoutRenderer::Style printStyle(qreal fontPoints)
{
    LayoutRenderer::Style style;
    style.fontPixelSize = pt(fontPoints);
    style.grainSpacing = mm(1.5);
    style.highlightedPart = -1;
    return style;
}

QString panelOf(const SheetLayout &layout, const Rect &r)
{
    for (size_t i = 0; i < layout.roughPanels.size(); ++i) {
        if (layout.roughPanels[i].contains(r)) {
            return panelLabel(int(i));
        }
    }
    return {};
}

} // namespace

QString cutKind(const Cut &cut)
{
    if (cut.rough) {
        return i18nc("kind of cut", "Rough cut");
    }
    if (cut.trim) {
        return i18nc("kind of cut", "Trim");
    }
    // A cut running along the sheet length (constant y) is a rip cut.
    return cut.vertical ? i18nc("kind of cut", "Cross cut") : i18nc("kind of cut", "Rip cut");
}

QString fenceText(const Project &project, const Cut &cut)
{
    if (cut.trim && cut.fence <= 0) {
        return {};
    }
    const QString fence = formatLength(cut.trim ? cut.fence : cut.offset, project.unit);
    if (cut.measure > 0) {
        return i18nc("fence setting: measured width of the piece minus %1", "measured − %1", formatLength(cut.deduct, project.unit));
    }
    switch (cut.method) {
    case CutMethod::FarSide:
        return i18nc("fence setting %1, the remaining piece runs along the fence", "%1 (far side)", fence);
    case CutMethod::GuideRail:
        return i18nc("distance %1 of the cut from the edge, not possible with the fence", "%1 (guide rail)", fence);
    case CutMethod::Fence:
        break;
    }
    return fence;
}

QString cutDescription(const Project &project, const Cut &cut)
{
    const QString unit = unitToString(project.unit);
    QString text = cutKind(cut);
    if (cut.panel >= 0) {
        text += QStringLiteral(" · ") + i18n("Panel %1", panelLabel(cut.panel));
    }
    if (cut.trim) {
        text += QStringLiteral(" · ") + i18nc("width removed by a trim cut", "Take off %1 %2", formatLength(cut.offset, project.unit), unit);
    }
    if (const QString fence = fenceText(project, cut); !fence.isEmpty()) {
        text += QStringLiteral(" · ") + i18nc("distance of the cut from the reference edge", "Fence %1 %2", fence, unit);
    }
    text += QStringLiteral(" · ") + i18nc("length of a cut", "Length %1 %2", formatLength(cut.length, project.unit), unit);
    return text;
}

QString sheetTitle(const Project &project, const SheetLayout &layout)
{
    QString name;
    if (layout.stockIndex >= 0 && layout.stockIndex < int(project.sheets.size())) {
        const StockSheet &s = project.sheets[layout.stockIndex];
        name = s.name.isEmpty() ? materialName(project, s.material) : s.name;
    }
    if (!name.isEmpty() && layout.stockIndex >= 0 && !project.sheets[layout.stockIndex].name.isEmpty()) {
        return name;
    }
    const QString size = sizeText(project, layout.length, layout.width);
    return name.isEmpty() ? size : QStringLiteral("%1 %2").arg(name, size);
}

bool writePlanPdf(const Project &project, const Solution &solution, const QString &path, const PdfOptions &options, QString *error)
{
    QPdfWriter writer(path);
    writer.setResolution(kResolution);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageOrientation(QPageLayout::Landscape);
    writer.setPageMargins(QMarginsF(12, 12, 12, 16), QPageLayout::Millimeter);
    writer.setTitle(project.name.isEmpty() ? i18n("Cutting plan") : project.name);
    writer.setCreator(QStringLiteral("KutList"));

    QPainter painter;
    if (!painter.begin(&writer)) {
        if (error) {
            *error = i18n("Could not write %1.", path);
        }
        return false;
    }
    const QRectF area(QPointF(0, 0), QSizeF(writer.width(), writer.height()));
    const QString unit = unitToString(project.unit);
    const QString footer = footerText(project);
    int pageNumber = 1;
    bool firstPage = true;
    auto newPage = [&] {
        if (!firstPage) {
            writer.newPage();
            ++pageNumber;
        }
        firstPage = false;
        drawFooter(painter, area, footer, pageNumber);
    };
    // Page for the rest of a list that does not fit on one page.
    auto continuePage = [&](const QString &title) {
        return [&, title] {
            newPage();
            return sectionTitle(painter, area, area.top(), i18nc("title of a list that goes on from the previous page", "%1 (continued)", title));
        };
    };
    const Statistics &st = solution.stats;

    if (options.partsList) {
        newPage();
        qreal y = pageTitle(painter,
                            area,
                            project.name.isEmpty() ? i18n("Cutting plan") : project.name,
                            i18n("%1 sheets · %2 parts · usage %3 % · %4 cuts · kerf %5 %6",
                                 st.sheetCount,
                                 st.partCount,
                                 QLocale().toString(st.usage() * 100.0, 'f', 1),
                                 st.cutCount,
                                 formatLength(project.kerf, project.unit),
                                 unit));
        painter.setFont(pdfFont(9));
        QStringList facts;
        facts << i18n("Cut length: %1 m", QLocale().toString(double(st.cutLength) / 1e4, 'f', 2));
        facts << i18n("Offcuts: %1 m²", QLocale().toString(double(st.offcutArea) / 1e8, 'f', 3));
        for (const auto &[id, length] : st.edgeBandLength) {
            const EdgeBand *b = project.edgeBand(id);
            facts << i18nc("edge band name: length", "%1: %2 m", b ? b->name : id, QLocale().toString(double(length) / 1e4, 'f', 2));
        }
        if (st.roughCutCount > 0) {
            facts << i18n("Rough cuts: %1 (%2 m)", st.roughCutCount, QLocale().toString(double(st.roughCutLength) / 1e4, 'f', 2));
        }
        if (st.hasCost) {
            facts << i18n("Material: %1", money(project, st.materialCost));
            if (st.edgeBandCost > 0) {
                facts << i18n("Edge banding: %1", money(project, st.edgeBandCost));
            }
            facts << i18n("Total: %1", money(project, st.materialCost + st.edgeBandCost));
        }
        const QFontMetricsF fm(painter.font());
        painter.drawText(QRectF(area.left(), y, area.width(), fm.height() * 2.5), Qt::TextWordWrap, facts.join(QStringLiteral(" · ")));
        y += fm.height() * 3;
        if (!solution.unplaced.empty()) {
            painter.setPen(QColor(0xc0, 0x39, 0x2b));
            QStringList names;
            for (const auto &u : solution.unplaced) {
                names << QStringLiteral("%1 × %2").arg(u.count).arg(partName(project, u.partIndex));
            }
            painter.drawText(QRectF(area.left(), y, area.width(), fm.height() * 2.5), Qt::TextWordWrap, i18n("Not placed: %1", names.join(QStringLiteral(", "))));
            painter.setPen(Qt::black);
            y += fm.height() * 3;
        }

        const QString listTitle = i18nc("@title", "Parts List");
        y = sectionTitle(painter, area, y, listTitle);
        TableWriter table(painter,
                          continuePage(listTitle),
                          area,
                          {{i18nc("column: row number", "No."), 0.05, Qt::AlignRight},
                           {i18n("Name"), 0.17},
                           {i18n("Material"), 0.14},
                           {i18n("Qty"), 0.05, Qt::AlignRight},
                           {i18n("Finished size (%1)", unit), 0.13, Qt::AlignRight},
                           {i18n("Cut size (%1)", unit), 0.13, Qt::AlignRight},
                           {i18n("Grain"), 0.08},
                           {i18n("Edge banding"), 0.25}});
        table.setY(y);
        table.header();
        for (size_t i = 0; i < project.parts.size(); ++i) {
            const Part &p = project.parts[i];
            if (!p.enabled || p.length <= 0 || p.width <= 0) {
                continue;
            }
            const CutSize cs = cutSize(p, project);
            const QString grain = p.grain == Grain::None ? QString() : (p.grain == Grain::Length ? i18n("Length") : i18n("Width"));
            table.row({QString::number(i + 1),
                       partName(project, int(i)),
                       materialName(project, p.material),
                       QString::number(p.quantity),
                       sizeText(project, p.length, p.width),
                       sizeText(project, cs.length, cs.width),
                       grain,
                       edgesText(project, p)});
        }
    }

    for (size_t si = 0; si < solution.sheets.size(); ++si) {
        const SheetLayout &layout = solution.sheets[si];
        const LayoutRenderer renderer(project, layout);
        const QString title = i18n("Sheet %1 of %2: %3", si + 1, solution.sheets.size(), sheetTitle(project, layout));
        const QString material = layout.stockIndex >= 0 ? materialName(project, project.sheets[layout.stockIndex].material) : QString();
        const QString subtitle = i18n("%1 %2 · %3 parts · usage %4 % · %5 cuts%6",
                                      sizeText(project, layout.length, layout.width),
                                      unit,
                                      layout.placements.size(),
                                      QLocale().toString(layout.usage() * 100.0, 'f', 1),
                                      layout.cuts.size(),
                                      material.isEmpty() ? QString() : QStringLiteral(" · ") + material);

        if (options.preCutPages && !layout.roughPanels.empty()) {
            newPage();
            const qreal y = pageTitle(painter, area, i18n("Pre-cut: %1", title), i18n("Cut these rough cuts with the hand saw first, then each panel on the table saw."));
            LayoutRenderer::Style style = printStyle(9);
            style.preCutView = true;
            style.showLabels = false;
            style.showOffcutSizes = false;
            renderer.paint(&painter, QRectF(area.left(), y, area.width(), area.bottom() - y - mm(30)), style);
            TableWriter table(painter,
                              continuePage(i18n("Pre-cut: %1", title)),
                              area,
                              {{i18n("Panel"), 0.1}, {i18n("Size (%1)", unit), 0.2, Qt::AlignRight}, {i18n("Parts"), 0.7}});
            table.setY(area.bottom() - mm(28));
            table.header();
            for (size_t pi = 0; pi < layout.roughPanels.size(); ++pi) {
                const Rect &r = layout.roughPanels[pi];
                QStringList names;
                for (const auto &pl : layout.placements) {
                    if (r.contains(pl.rect)) {
                        names << partName(project, pl.partIndex);
                    }
                }
                table.row({panelLabel(int(pi)), sizeText(project, r.w, r.h), names.join(QStringLiteral(", "))});
            }
        }

        newPage();
        const qreal y = pageTitle(painter, area, title, subtitle);
        LayoutRenderer::Style style = printStyle(8);
        style.showCutNumbers = options.cutLists;
        renderer.paint(&painter, QRectF(area.left(), y, area.width(), area.bottom() - y), style);

        if (options.cutLists && !layout.cuts.empty()) {
            newPage();
            const qreal ty = pageTitle(painter, area, i18n("Cut list: %1", title), project.fence.enabled
                                             ? i18n("Cuts in sawing order. Far side: the remaining piece runs along the fence, the wanted piece is on the other side of the blade. Measured: width of the piece before the cut.")
                                             : i18n("Cuts in sawing order. Fence: distance from the reference edge of the piece."));
            TableWriter table(painter,
                              continuePage(i18n("Cut list: %1", title)),
                              area,
                              {{i18nc("column: cut number", "No."), 0.06, Qt::AlignRight},
                               {i18n("Kind"), 0.16},
                               {i18n("Panel"), 0.08},
                               {i18n("Fence (%1)", unit), 0.22, Qt::AlignRight},
                               {i18n("Length (%1)", unit), 0.14, Qt::AlignRight},
                               {i18n("Done"), 0.08}});
            table.setY(ty);
            table.header();
            for (size_t ci = 0; ci < layout.cuts.size(); ++ci) {
                const Cut &c = layout.cuts[ci];
                table.row({QString::number(ci + 1),
                           c.trim ? QStringLiteral("%1 (−%2 %3)").arg(cutKind(c), formatLength(c.offset, project.unit), unit) : cutKind(c),
                           c.panel >= 0 ? panelLabel(c.panel) : QString(),
                           fenceText(project, c),
                           formatLength(c.length, project.unit),
                           QStringLiteral("☐")});
            }
        }
    }
    // Linear cutting: bars drawn to scale, several per page, with a piece list.
    if (!solution.bars.empty()) {
        newPage();
        qreal y = pageTitle(painter,
                            area,
                            i18nc("@title linear cutting", "Bars"),
                            i18n("%1 bars · %2 pieces · usage %3 % · kerf %4 %5",
                                 st.barCount,
                                 st.linearPieceCount,
                                 QLocale().toString(st.linearUsage() * 100.0, 'f', 1),
                                 formatLength(project.kerf, project.unit),
                                 unit));
        LayoutRenderer::Style style = printStyle(8);
        const qreal barH = mm(16);
        for (size_t bi = 0; bi < solution.bars.size(); ++bi) {
            const BarLayout &bar = solution.bars[bi];
            const qreal blockH = barH + pt(10) * 1.6;
            if (y + blockH > area.bottom()) {
                y = continuePage(i18nc("@title linear cutting", "Bars"))();
            }
            const LinearStock *stock = bar.stockIndex >= 0 && bar.stockIndex < int(project.linearStock.size()) ? &project.linearStock[bar.stockIndex] : nullptr;
            painter.setFont(pdfFont(9, true));
            const qreal th = QFontMetricsF(painter.font()).height();
            QStringList pieces;
            for (const BarPiece &pc : bar.pieces) {
                const LinearPart *lp = pc.partIndex >= 0 && pc.partIndex < int(project.linearParts.size()) ? &project.linearParts[pc.partIndex] : nullptr;
                pieces << QStringLiteral("%1 %2").arg(formatLength(pc.length, project.unit), lp ? lp->name : QString()).trimmed();
            }
            painter.drawText(QRectF(area.left(), y, area.width(), th),
                             Qt::AlignLeft | Qt::AlignVCenter,
                             i18n("Bar %1: %2 (%3 %4) · offcut %5 %4", bi + 1, stock ? stock->name : QString(), formatLength(bar.length, project.unit), unit,
                                  formatLength(bar.offcut, project.unit)));
            y += th;
            LayoutRenderer::paintBar(&painter, QRectF(area.left(), y, area.width(), barH), project, bar, style);
            y += barH + mm(3);
        }
    }

    if (firstPage) {
        newPage();
        pageTitle(painter, area, i18n("Cutting plan"), i18n("No sheets in the plan."));
    }
    painter.end();
    return true;
}

bool hasQrSupport()
{
#ifdef HAVE_PRISON
    return true;
#else
    return false;
#endif
}

bool writeLabelsPdf(const Project &project, const Solution &solution, const QString &path, const LabelOptions &options, QString *error)
{
    QPdfWriter writer(path);
    writer.setResolution(kResolution);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageOrientation(QPageLayout::Portrait);
    writer.setPageMargins(QMarginsF(0, 0, 0, 0), QPageLayout::Millimeter);
    writer.setTitle(i18n("Part labels"));
    writer.setCreator(QStringLiteral("KutList"));
    QPainter painter;
    if (!painter.begin(&writer)) {
        if (error) {
            *error = i18n("Could not write %1.", path);
        }
        return false;
    }
    const int cols = std::max(1, options.columns);
    const int rows = std::max(1, options.rows);
    const qreal labelW = mm(210.0) / cols;
    const qreal labelH = mm(297.0 - 1.0) / rows;
    const qreal top = mm(0.5);
    const qreal pad = mm(3);
    int slot = 0;
    const QString unit = unitToString(project.unit);

    for (size_t si = 0; si < solution.sheets.size(); ++si) {
        const SheetLayout &layout = solution.sheets[si];
        for (const Placement &pl : layout.placements) {
            if (pl.partIndex < 0 || pl.partIndex >= int(project.parts.size())) {
                continue;
            }
            if (slot == cols * rows) {
                writer.newPage();
                slot = 0;
            }
            const Part &part = project.parts[pl.partIndex];
            const QRectF cell(QPointF((slot % cols) * labelW, top + (slot / cols) * labelH), QSizeF(labelW, labelH));
            ++slot;
            QRectF inner = cell.adjusted(pad, pad, -pad, -pad);

#ifdef HAVE_PRISON
            if (options.qrCode) {
                if (auto qr = Prison::Barcode::create(Prison::QRCode)) {
                    const CutSize cs = cutSize(part, project);
                    qr->setData(QStringLiteral("KutList;%1;%2;%3x%4;%5;S%6")
                                    .arg(project.name, partName(project, pl.partIndex), formatLength(cs.length, project.unit), formatLength(cs.width, project.unit))
                                    .arg(pl.instance + 1)
                                    .arg(si + 1));
                    const qreal side = std::min(inner.height(), inner.width() * 0.35);
                    const QImage img = qr->toImage(QSizeF(side, side));
                    painter.drawImage(QRectF(inner.right() - side, inner.top(), side, side), img);
                    inner.setRight(inner.right() - side - mm(2));
                }
            }
#endif
            // Small diagram with the banded edges drawn thick.
            const qreal dw = std::min(mm(14), inner.width() * 0.3);
            const qreal dh = dw * 0.6;
            const QRectF diag(inner.right() - dw, inner.bottom() - dh, dw, dh);
            painter.setPen(QPen(Qt::black, mm(0.2)));
            painter.drawRect(diag);
            painter.setPen(QPen(Qt::black, mm(0.9), Qt::SolidLine, Qt::FlatCap));
            if (!part.edges[EdgeL1].isEmpty()) {
                painter.drawLine(diag.bottomLeft(), diag.bottomRight());
            }
            if (!part.edges[EdgeL2].isEmpty()) {
                painter.drawLine(diag.topLeft(), diag.topRight());
            }
            if (!part.edges[EdgeW1].isEmpty()) {
                painter.drawLine(diag.topLeft(), diag.bottomLeft());
            }
            if (!part.edges[EdgeW2].isEmpty()) {
                painter.drawLine(diag.topRight(), diag.bottomRight());
            }

            painter.setPen(Qt::black);
            painter.setFont(pdfFont(11, true));
            QFontMetricsF fm(painter.font());
            qreal y = inner.top();
            painter.drawText(QRectF(inner.left(), y, inner.width(), fm.height()), Qt::AlignLeft, fm.elidedText(partName(project, pl.partIndex), Qt::ElideRight, inner.width()));
            y += fm.height();
            painter.setFont(pdfFont(10, true));
            fm = QFontMetricsF(painter.font());
            painter.drawText(QRectF(inner.left(), y, inner.width(), fm.height()), Qt::AlignLeft, QStringLiteral("%1 %2").arg(sizeText(project, part.length, part.width), unit));
            y += fm.height();
            painter.setFont(pdfFont(7.5));
            fm = QFontMetricsF(painter.font());
            const CutSize cs = cutSize(part, project);
            QStringList lines;
            lines << i18n("Cut: %1 %2", sizeText(project, cs.length, cs.width), unit);
            const QString mat = materialName(project, part.material);
            if (!mat.isEmpty()) {
                lines << mat;
            }
            const QString panel = panelOf(layout, pl.rect);
            lines << (panel.isEmpty() ? i18n("Sheet %1 · %2 of %3", si + 1, pl.instance + 1, part.quantity)
                                      : i18n("Sheet %1 · panel %2 · %3 of %4", si + 1, panel, pl.instance + 1, part.quantity));
            const QString edges = edgesText(project, part);
            if (!edges.isEmpty()) {
                lines << edges;
            }
            for (const QString &l : std::as_const(lines)) {
                if (y + fm.height() > inner.bottom()) {
                    break;
                }
                const qreal w = (y + fm.height() > diag.top()) ? inner.width() - dw - mm(1) : inner.width();
                painter.drawText(QRectF(inner.left(), y, w, fm.height()), Qt::AlignLeft, fm.elidedText(l, Qt::ElideRight, w));
                y += fm.height();
            }
        }
    }
    // Labels for pieces cut from bars.
    for (size_t bi = 0; bi < solution.bars.size(); ++bi) {
        for (const BarPiece &pc : solution.bars[bi].pieces) {
            if (pc.partIndex < 0 || pc.partIndex >= int(project.linearParts.size())) {
                continue;
            }
            if (slot == cols * rows) {
                writer.newPage();
                slot = 0;
            }
            const LinearPart &lp = project.linearParts[pc.partIndex];
            const QRectF cell(QPointF((slot % cols) * labelW, top + (slot / cols) * labelH), QSizeF(labelW, labelH));
            ++slot;
            const QRectF inner = cell.adjusted(pad, pad, -pad, -pad);
            painter.setPen(Qt::black);
            painter.setFont(pdfFont(11, true));
            QFontMetricsF fm(painter.font());
            qreal y = inner.top();
            painter.drawText(QRectF(inner.left(), y, inner.width(), fm.height()), Qt::AlignLeft,
                             fm.elidedText(lp.name.isEmpty() ? i18n("Row %1", pc.partIndex + 1) : lp.name, Qt::ElideRight, inner.width()));
            y += fm.height();
            painter.setFont(pdfFont(10, true));
            fm = QFontMetricsF(painter.font());
            painter.drawText(QRectF(inner.left(), y, inner.width(), fm.height()), Qt::AlignLeft, QStringLiteral("%1 %2").arg(formatLength(lp.length, project.unit), unit));
            y += fm.height();
            painter.setFont(pdfFont(7.5));
            fm = QFontMetricsF(painter.font());
            QStringList lines;
            const QString mat = materialName(project, lp.material);
            if (!mat.isEmpty()) {
                lines << mat;
            }
            lines << i18n("Bar %1 · %2 of %3", bi + 1, pc.instance + 1, lp.quantity);
            for (const QString &l : std::as_const(lines)) {
                if (y + fm.height() > inner.bottom()) {
                    break;
                }
                painter.drawText(QRectF(inner.left(), y, inner.width(), fm.height()), Qt::AlignLeft, fm.elidedText(l, Qt::ElideRight, inner.width()));
                y += fm.height();
            }
        }
    }
    painter.end();
    return true;
}

bool writeSheetSvg(const Project &project, const SheetLayout &layout, const QString &path, QString *error)
{
    const int width = 1600;
    const int height = layout.length > 0 ? int(width * double(layout.width) / double(layout.length)) + 40 : 1000;
    QSvgGenerator gen;
    gen.setFileName(path);
    gen.setSize(QSize(width, height));
    gen.setViewBox(QRect(0, 0, width, height));
    gen.setTitle(sheetTitle(project, layout));
    gen.setDescription(QStringLiteral("KutList"));
    QPainter painter;
    if (!painter.begin(&gen)) {
        if (error) {
            *error = i18n("Could not write %1.", path);
        }
        return false;
    }
    painter.fillRect(QRect(0, 0, width, height), Qt::white);
    LayoutRenderer::Style style;
    style.fontPixelSize = 14;
    LayoutRenderer(project, layout).paint(&painter, QRectF(4, 4, width - 8, height - 8), style);
    painter.end();
    return true;
}

bool writeSheetPng(const Project &project, const SheetLayout &layout, const QString &path, int pixelWidth, QString *error)
{
    const int width = std::max(200, pixelWidth);
    const int height = layout.length > 0 ? int(width * double(layout.width) / double(layout.length)) + width / 40 : width / 2;
    QImage img(width, height, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::white);
    QPainter painter(&img);
    LayoutRenderer::Style style;
    style.fontPixelSize = std::max(11.0, width / 110.0);
    LayoutRenderer(project, layout).paint(&painter, QRectF(4, 4, width - 8, height - 8), style);
    painter.end();
    if (!img.save(path, "PNG")) {
        if (error) {
            *error = i18n("Could not write %1.", path);
        }
        return false;
    }
    return true;
}

QString cutListCsv(const Project &project, const Solution &solution)
{
    auto quote = [](QString s) -> QString {
        if (s.contains(QLatin1Char(';')) || s.contains(QLatin1Char('"')) || s.contains(QLatin1Char('\n'))) {
            s.replace(QLatin1Char('"'), QStringLiteral("\"\""));
            return QLatin1Char('"') + s + QLatin1Char('"');
        }
        return s;
    };
    QStringList lines;
    lines << QStringList{i18n("Sheet"),
                         i18n("Panel"),
                         i18n("Part"),
                         i18n("Copy"),
                         i18n("Material"),
                         i18n("Length"),
                         i18n("Width"),
                         i18n("Thickness"),
                         i18n("Cut length"),
                         i18n("Cut width"),
                         i18n("X"),
                         i18n("Y"),
                         i18n("Rotated"),
                         i18n("Edge banding")}
                 .join(QLatin1Char(';'));
    for (size_t si = 0; si < solution.sheets.size(); ++si) {
        const SheetLayout &layout = solution.sheets[si];
        for (const Placement &pl : layout.placements) {
            if (pl.partIndex < 0 || pl.partIndex >= int(project.parts.size())) {
                continue;
            }
            const Part &part = project.parts[pl.partIndex];
            const CutSize cs = cutSize(part, project);
            QStringList cells{QString::number(si + 1),
                              panelOf(layout, pl.rect),
                              partName(project, pl.partIndex),
                              QString::number(pl.instance + 1),
                              materialName(project, part.material),
                              formatLength(part.length, project.unit),
                              formatLength(part.width, project.unit),
                              effectiveThickness(part, project) > 0 ? formatLength(effectiveThickness(part, project), project.unit) : QString(),
                              formatLength(cs.length, project.unit),
                              formatLength(cs.width, project.unit),
                              formatLength(pl.rect.x, project.unit),
                              formatLength(pl.rect.y, project.unit),
                              pl.rotated ? i18n("yes") : i18n("no"),
                              edgesText(project, part)};
            for (QString &c : cells) {
                c = quote(c);
            }
            lines << cells.join(QLatin1Char(';'));
        }
    }
    for (size_t bi = 0; bi < solution.bars.size(); ++bi) {
        const BarLayout &bar = solution.bars[bi];
        for (const BarPiece &pc : bar.pieces) {
            if (pc.partIndex < 0 || pc.partIndex >= int(project.linearParts.size())) {
                continue;
            }
            const LinearPart &lp = project.linearParts[pc.partIndex];
            QStringList cells{i18nc("bar number in the CSV export", "Bar %1", bi + 1),
                              QString(),
                              lp.name.isEmpty() ? i18n("Row %1", pc.partIndex + 1) : lp.name,
                              QString::number(pc.instance + 1),
                              materialName(project, lp.material),
                              formatLength(lp.length, project.unit),
                              QString(),
                              QString(),
                              formatLength(pc.length, project.unit),
                              QString(),
                              formatLength(pc.x, project.unit),
                              QString(),
                              i18n("no"),
                              QString()};
            for (QString &c : cells) {
                c = quote(c);
            }
            lines << cells.join(QLatin1Char(';'));
        }
    }
    return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

bool writeTextFile(const QString &path, const QString &text, QString *error)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(text.toUtf8()) < 0 || !f.commit()) {
        if (error) {
            *error = i18n("Could not write %1: %2", path, f.errorString());
        }
        return false;
    }
    return true;
}

QString unplacedReason(const Project &p, const UnplacedDiagnosis &d, const QString &material, bool bars)
{
    const QString unit = unitToString(p.unit);
    auto fmtLength = [](const Project &project, Length l) {
        return formatLength(l, project.unit);
    };
    auto lengths = [&](const std::vector<Length> &list) {
        QStringList out;
        for (Length l : list) {
            out << fmtLength(p, l);
        }
        return out.join(QStringLiteral(", "));
    };
    QString reason;
    switch (d.reason) {
    case UnplacedReason::Unknown:
    case UnplacedReason::EdgeBandTooThick: // shown as a problem of the row
        break;
    case UnplacedReason::NoStockOfMaterial:
        if (bars) {
            reason = material.trimmed().isEmpty() ? i18n("There are no bars without a material in stock.")
                                                  : i18nc("%1 material", "There are no bars of “%1” in stock.", material);
        } else {
            reason = material.trimmed().isEmpty() ? i18n("There are no stock sheets without a material.")
                                                  : i18nc("%1 material", "There are no stock sheets of “%1”.", material);
        }
        break;
    case UnplacedReason::NoStockOfThickness:
        reason = i18nc("%1 material, %2 part thickness, %3 list of available thicknesses, %4 unit",
                       "There are no stock sheets of “%1” in %2 %4, only in %3 %4.",
                       material,
                       fmtLength(p, d.thickness),
                       lengths(d.thicknesses),
                       unit);
        break;
    case UnplacedReason::ThicknessAmbiguous:
        reason = i18nc("%1 material, %2 list of thicknesses, %3 unit",
                       "The sheets of “%1” come in several thicknesses (%2 %3): enter the thickness of the part.",
                       material,
                       lengths(d.thicknesses),
                       unit);
        break;
    case UnplacedReason::TooLarge:
        reason = bars ? i18nc("%1 usable length, %2 unit", "The piece is longer than the longest bar (%1 %2 usable).", fmtLength(p, d.maxLength), unit)
                      : i18nc("%1 × %2 usable size, %3 unit",
                              "The part is larger than the usable area of the largest stock sheet (%1 × %2 %3).",
                              fmtLength(p, d.maxLength),
                              fmtLength(p, d.maxWidth),
                              unit);
        break;
    case UnplacedReason::GrainPreventsFit:
        reason = i18n("The part would only fit rotated, but the grain direction does not allow that.");
        break;
    case UnplacedReason::NotEnoughStock:
        reason = bars ? i18np("The only matching bar is used up. Add more bars or leave the quantity empty (∞).",
                              "All %1 matching bars are used up. Add more bars or leave the quantity empty (∞).",
                              d.stockCount)
                      : i18np("The only matching stock sheet is used up. Add more sheets or leave the quantity empty (∞).",
                              "All %1 matching stock sheets are used up. Add more sheets or leave the quantity empty (∞).",
                              d.stockCount);
        break;
    }
    return reason;
}

} // namespace KutList::Export
