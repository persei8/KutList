// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "sheetview.h"
#include "layoutrenderer.h"
#include "projectcontroller.h"

#include <KLocalizedString>

#include <QPainter>

using namespace KutList;

SheetView::SheetView(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAcceptHoverEvents(true);
    setAntialiasing(true);
    connect(this, &SheetView::styleChanged, this, [this] {
        update();
    });
}

void SheetView::setController(ProjectController *controller)
{
    if (m_controller == controller) {
        return;
    }
    if (m_controller) {
        disconnect(m_controller, nullptr, this, nullptr);
    }
    m_controller = controller;
    if (m_controller) {
        connect(m_controller, &ProjectController::solutionChanged, this, [this] {
            update();
        });
        connect(m_controller, &ProjectController::planColorsChanged, this, [this] {
            update();
        });
        connect(m_controller, &ProjectController::highlightedPartChanged, this, [this] {
            // Repaint only the sheets that show the old or the new highlight.
            if (m_paintedHighlight >= 0 || (m_interactive && containsPart(m_controller->highlightedPart()))) {
                update();
            }
        });
    }
    Q_EMIT controllerChanged();
    update();
}

void SheetView::setSheetIndex(int index)
{
    if (m_sheetIndex == index) {
        return;
    }
    m_sheetIndex = index;
    Q_EMIT sheetIndexChanged();
    update();
}

void SheetView::paint(QPainter *painter)
{
    if (!m_controller || !m_controller->solution()) {
        return;
    }
    const Solution *s = m_controller->solution();
    if (m_sheetIndex < 0 || m_sheetIndex >= int(s->sheets.size())) {
        return;
    }
    LayoutRenderer renderer(m_controller->solutionProject(), s->sheets[m_sheetIndex]);
    LayoutRenderer::Style style;
    style.text = m_textColor;
    if (m_textColor.lightness() > 128) {
        // Dark colour scheme: the default dimension red is too dark on it.
        style.dimension = QColor(0xf4, 0x7c, 0x6e);
    }
    style.highlight = m_highlightColor;
    style.background = m_backgroundColor;
    style.fontPixelSize = m_fontPixelSize;
    style.setColors(m_controller->planColors());
    style.showLabels = m_showLabels;
    style.showCutNumbers = m_showCutOrder;
    style.highlightedPart = m_interactive ? m_controller->highlightedPart() : -1;
    m_paintedHighlight = containsPart(style.highlightedPart) ? style.highlightedPart : -1;
    style.currentCut = m_currentCut;
    renderer.paint(painter, boundingRect().adjusted(1, 1, -1, -1), style);
}

bool SheetView::containsPart(int partIndex) const
{
    if (partIndex < 0 || !m_controller || !m_controller->solution()) {
        return false;
    }
    const Solution *s = m_controller->solution();
    if (m_sheetIndex < 0 || m_sheetIndex >= int(s->sheets.size())) {
        return false;
    }
    for (const Placement &pl : s->sheets[m_sheetIndex].placements) {
        if (pl.partIndex == partIndex) {
            return true;
        }
    }
    return false;
}

void SheetView::setHoverSuspended(bool suspended)
{
    if (m_hoverSuspended == suspended) {
        return;
    }
    m_hoverSuspended = suspended;
    if (suspended) {
        clearHover();
    }
    Q_EMIT hoverSuspendedChanged();
}

void SheetView::clearHover()
{
    if (m_hoveredPart >= 0 && m_controller && m_controller->highlightedPart() == m_hoveredPart) {
        m_controller->setHighlightedPart(-1);
    }
    m_hoveredPart = -1;
    setHoverText({});
}

void SheetView::hoverMoveEvent(QHoverEvent *event)
{
    if (!m_interactive || m_hoverSuspended || !m_controller || !m_controller->solution()) {
        return;
    }
    m_hoverPosition = event->position();
    const Solution *s = m_controller->solution();
    if (m_sheetIndex < 0 || m_sheetIndex >= int(s->sheets.size())) {
        return;
    }
    const SheetLayout &layout = s->sheets[m_sheetIndex];
    const Project &p = m_controller->solutionProject();
    LayoutRenderer renderer(p, layout);
    // The room around the sheet depends on the font size, as in paint().
    LayoutRenderer::Style style;
    style.fontPixelSize = m_fontPixelSize;
    const int idx = renderer.placementAt(boundingRect().adjusted(1, 1, -1, -1), event->position(), style);
    const int partIndex = idx >= 0 ? layout.placements[idx].partIndex : -1;
    if (partIndex == m_hoveredPart) {
        return;
    }
    m_hoveredPart = partIndex;
    m_controller->setHighlightedPart(partIndex);
    if (idx < 0 || partIndex < 0 || partIndex >= int(p.parts.size())) {
        setHoverText({});
        return;
    }
    const Part &part = p.parts[partIndex];
    const CutSize cs = cutSize(part, p);
    const QString unit = unitToString(p.unit);
    setHoverText(i18nc("tooltip of a part in the cutting plan", "%1\nFinished size: %2 × %3 %4\nCut size: %5 × %6 %4%7",
                       part.name.isEmpty() ? i18n("Row %1", partIndex + 1) : part.name,
                       formatLength(part.length, p.unit),
                       formatLength(part.width, p.unit),
                       unit,
                       formatLength(cs.length, p.unit),
                       formatLength(cs.width, p.unit),
                       layout.placements[idx].rotated ? QStringLiteral("\n") + i18n("Rotated") : QString()));
}

void SheetView::hoverLeaveEvent(QHoverEvent *)
{
    clearHover();
}

void SheetView::setHoverText(const QString &text)
{
    if (m_hoverText == text) {
        return;
    }
    m_hoverText = text;
    Q_EMIT hoverTextChanged();
}

BarView::BarView(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &BarView::styleChanged, this, [this] {
        update();
    });
}

void BarView::setController(ProjectController *controller)
{
    if (m_controller == controller) {
        return;
    }
    if (m_controller) {
        disconnect(m_controller, nullptr, this, nullptr);
    }
    m_controller = controller;
    if (m_controller) {
        connect(m_controller, &ProjectController::solutionChanged, this, [this] {
            update();
        });
        connect(m_controller, &ProjectController::planColorsChanged, this, [this] {
            update();
        });
    }
    Q_EMIT controllerChanged();
    update();
}

void BarView::paint(QPainter *painter)
{
    if (!m_controller || !m_controller->solution()) {
        return;
    }
    const Solution *s = m_controller->solution();
    if (m_barIndex < 0 || m_barIndex >= int(s->bars.size())) {
        return;
    }
    LayoutRenderer::Style style;
    style.text = m_textColor;
    if (m_textColor.lightness() > 128) {
        // Dark colour scheme: the default dimension red is too dark on it.
        style.dimension = QColor(0xf4, 0x7c, 0x6e);
    }
    style.highlight = m_highlightColor;
    style.fontPixelSize = m_fontPixelSize;
    style.setColors(m_controller->planColors());
    LayoutRenderer::paintBar(painter, boundingRect().adjusted(1, 1, -1, -1), m_controller->solutionProject(), s->bars[m_barIndex], style, m_currentPiece);
}
