// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "layoutrenderer.h"

#include <QFontMetricsF>
#include <QHash>
#include <QPainter>
#include <QPainterPath>

using namespace KutList;

LayoutRenderer::LayoutRenderer(const Project &project, const SheetLayout &layout)
    : m_project(project)
    , m_layout(layout)
{
}

QTransform LayoutRenderer::transform(const QRectF &target) const
{
    if (m_layout.length <= 0 || m_layout.width <= 0 || target.isEmpty()) {
        return {};
    }
    const qreal scale = std::min(target.width() / qreal(m_layout.length), target.height() / qreal(m_layout.width));
    const qreal w = m_layout.length * scale;
    const qreal h = m_layout.width * scale;
    const qreal x0 = target.x() + (target.width() - w) / 2.0;
    const qreal y0 = target.y() + (target.height() - h) / 2.0;
    // Sheet y axis points up, screen y axis points down.
    QTransform t;
    t.translate(x0, y0 + h);
    t.scale(scale, -scale);
    return t;
}

QColor LayoutRenderer::materialColor(const QString &material, int partIndex)
{
    // Pastel colours; parts of one material share a hue, rows vary lightness slightly.
    const QString key = materialKey(material);
    const uint h = key.isEmpty() ? 30u : qHash(key) % 360u;
    const int lightness = 200 + (partIndex % 4) * 8;
    return QColor::fromHsl(int(h), 120, std::min(lightness, 235));
}

QRectF LayoutRenderer::sheetArea(const QRectF &target, const Style &style) const
{
    if (!style.showSheetDimensions) {
        return target;
    }
    const qreal m = style.fontPixelSize * 2.2;
    if (m_layout.roughPanels.empty()) {
        return target.adjusted(0, 0, -m, -m);
    }
    // Pre-cut dimension chains on all four sides, the overall dimensions
    // further out on the bottom and right.
    const qreal r = style.fontPixelSize * 2.0;
    return target.adjusted(r, r, -m - r, -m - r);
}

namespace
{
/// Font size for labels inside a rectangle of the given screen size, so that
/// small parts still get readable (but smaller) dimensions.
qreal labelFontSize(const QRectF &r, qreal preferred)
{
    return std::clamp(std::min(r.width(), r.height()) / 2.6, 6.0, preferred);
}

/// Draws the horizontal extent along the top edge and the vertical extent,
/// rotated, along the left edge, inside rectangle r (screen coordinates).
/// Returns the remaining inner area for further text.
QRectF drawEdgeDimensions(QPainter *painter, const QRectF &r, const QString &horizontal, const QString &vertical, qreal inset)
{
    const QFontMetricsF fm(painter->font());
    const qreal h = fm.height();
    QRectF inner = r.adjusted(inset, inset, -inset, -inset);
    const bool showH = fm.horizontalAdvance(horizontal) + 4 <= inner.width() && inner.height() >= h * 1.1;
    const bool showV = fm.horizontalAdvance(vertical) + 4 <= inner.height() - (showH ? h : 0) && inner.width() >= h * 1.1;
    if (showH) {
        painter->drawText(QRectF(inner.left() + (showV ? h : 0), inner.top(), inner.width() - (showV ? h : 0), h), Qt::AlignHCenter | Qt::AlignTop, horizontal);
    }
    if (!showV && showH && fm.horizontalAdvance(horizontal + vertical) + 24 <= inner.width()) {
        // Thin strip: the vertical extent does not fit rotated, put it upright at the left.
        painter->drawText(QRectF(inner.left(), inner.top(), inner.width(), h), Qt::AlignLeft | Qt::AlignTop, vertical);
    }
    if (showV) {
        const qreal top = inner.top() + (showH ? h : 0);
        const qreal len = inner.bottom() - top;
        painter->save();
        // After rotating by -90 degrees the text runs upwards and its "down" points right.
        painter->translate(inner.left(), top + len / 2.0);
        painter->rotate(-90);
        painter->drawText(QRectF(-len / 2.0, 0, len, h), Qt::AlignHCenter | Qt::AlignTop, vertical);
        painter->restore();
    }
    return inner.adjusted(showV ? h : 0, showH ? h : 0, 0, 0);
}

/// Parallel lines showing the grain direction inside rectangle r.
void drawGrain(QPainter *painter, const QRectF &r, bool alongX, const QColor &color, qreal spacing)
{
    if (spacing <= 0) {
        return;
    }
    painter->save();
    painter->setClipRect(r);
    painter->setPen(QPen(color, 0.8));
    if (alongX) {
        for (qreal y = r.top() + spacing / 2; y < r.bottom(); y += spacing) {
            painter->drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
        }
    } else {
        for (qreal x = r.left() + spacing / 2; x < r.right(); x += spacing) {
            painter->drawLine(QPointF(x, r.top()), QPointF(x, r.bottom()));
        }
    }
    painter->restore();
}

/// Dimension line with end ticks from a to b (screen coordinates), label centred beside it.
void drawDimensionLine(QPainter *painter, QPointF a, QPointF b, const QString &text, bool vertical)
{
    const QFontMetricsF fm(painter->font());
    const qreal tick = fm.height() * 0.35;
    painter->drawLine(a, b);
    if (vertical) {
        painter->drawLine(a + QPointF(-tick, 0), a + QPointF(tick, 0));
        painter->drawLine(b + QPointF(-tick, 0), b + QPointF(tick, 0));
        const qreal len = std::abs(b.y() - a.y());
        painter->save();
        painter->translate(a.x() + 2, (a.y() + b.y()) / 2.0);
        painter->rotate(-90);
        const QRectF textRect(-len / 2.0, 0, len, fm.height());
        painter->fillRect(QRectF(-fm.horizontalAdvance(text) / 2.0 - 2, 0, fm.horizontalAdvance(text) + 4, fm.height()), painter->background());
        painter->drawText(textRect, Qt::AlignHCenter | Qt::AlignTop, text);
        painter->restore();
    } else {
        painter->drawLine(a + QPointF(0, -tick), a + QPointF(0, tick));
        painter->drawLine(b + QPointF(0, -tick), b + QPointF(0, tick));
        const QRectF textRect(std::min(a.x(), b.x()), a.y() - fm.height() - 1, std::abs(b.x() - a.x()), fm.height());
        painter->drawText(textRect.translated(0, fm.height() + 2), Qt::AlignHCenter | Qt::AlignTop, text);
    }
}
} // namespace

void LayoutRenderer::paint(QPainter *painter, const QRectF &fullTarget, const Style &style) const
{
    const QRectF target = sheetArea(fullTarget, style);
    const QTransform t = transform(target);
    if (t.isIdentity()) {
        return;
    }
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    auto mapRect = [&](const Rect &r) {
        return t.mapRect(QRectF(qreal(r.x), qreal(r.y), qreal(r.w), qreal(r.h)));
    };

    // Sheet with trim area.
    const QRectF sheetRect = mapRect(Rect{0, 0, m_layout.length, m_layout.width});
    painter->fillRect(sheetRect, style.trim);
    const QRectF usableRect = mapRect(m_layout.usable);
    // Kerf and slivers show in the sheet colour, slightly darker than offcuts.
    painter->fillRect(usableRect, style.sheet.darker(115));

    const Grain sheetGrain = m_layout.stockIndex >= 0 && m_layout.stockIndex < int(m_project.sheets.size()) ? m_project.sheets[m_layout.stockIndex].grain : Grain::None;
    // Offcuts: hatched, or with the sheet grain.
    QFont font = painter->font();
    font.setPixelSize(int(style.fontPixelSize));
    painter->setFont(font);
    const QFontMetricsF fm(font);
    for (const Rect &o : m_layout.offcuts) {
        const QRectF r = mapRect(o);
        painter->fillRect(r, style.sheet);
        if (sheetGrain != Grain::None) {
            // Offcuts keep the grain of the sheet; show it instead of the hatch.
            drawGrain(painter, r, sheetGrain == Grain::Length, style.sheet.darker(125), style.grainSpacing);
        } else {
            QBrush hatch(style.sheet.darker(140), Qt::BDiagPattern);
            painter->fillRect(r, hatch);
        }
        if (style.showOffcutSizes) {
            QColor c = style.ink;
            c.setAlphaF(0.6);
            painter->setPen(c);
            QFont f = font;
            f.setPixelSize(int(labelFontSize(r, style.fontPixelSize * 0.9)));
            painter->setFont(f);
            drawEdgeDimensions(painter, r, formatLength(o.w, m_project.unit), formatLength(o.h, m_project.unit), 2);
            painter->setFont(font);
        }
        if (isUsableOffcut(o.w, o.h, m_project)) {
            // Worth keeping: green frame.
            painter->setPen(QPen(style.usableOffcut, 2.0));
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(r.adjusted(1.5, 1.5, -1.5, -1.5));
        }
    }

    // Parts.
    for (size_t i = 0; i < m_layout.placements.size(); ++i) {
        const Placement &pl = m_layout.placements[i];
        const QRectF r = mapRect(pl.rect);
        const Part *part = pl.partIndex >= 0 && pl.partIndex < int(m_project.parts.size()) ? &m_project.parts[pl.partIndex] : nullptr;
        const bool highlighted = pl.partIndex == style.highlightedPart;
        QColor fill = materialColor(part ? part->material : QString(), pl.partIndex);
        if (highlighted) {
            fill = style.highlight.lighter(150);
        }
        painter->fillRect(r, fill);
        // Grain as fine lines in its direction. Grain "Length" runs along the
        // part length, which is the sheet x axis unless the part is rotated.
        if (part && part->grain != Grain::None) {
            const bool alongX = (part->grain == Grain::Length) != pl.rotated;
            drawGrain(painter, r, alongX, fill.darker(120), style.grainSpacing);
        }
        painter->setPen(QPen(highlighted ? style.highlight : fill.darker(170), highlighted ? 2.0 : 1.0));
        painter->drawRect(r.adjusted(0.5, 0.5, -0.5, -0.5));
        if (m_project.preCut.enabled && !m_project.preCut.fits(pl.rect.w, pl.rect.h)) {
            // Too large for the table saw: marked in the pre-cut colour.
            painter->setPen(QPen(style.rough, 3.0, Qt::DotLine));
            painter->drawRect(r.adjusted(2, 2, -2, -2));
        }

        // Edge banding as thick lines on the banded sides. Without rotation the
        // part length runs along x: L1 = bottom, L2 = top, W1 = left, W2 = right.
        // With rotation: L1 = left, L2 = right, W1 = bottom, W2 = top.
        if (part) {
            const qreal bandWidth = std::clamp(std::min(r.width(), r.height()) * 0.06, 2.0, 4.0);
            QPen bandPen(style.edgeBand, bandWidth, Qt::SolidLine, Qt::FlatCap);
            for (int e = 0; e < EdgeCount; ++e) {
                const EdgeBand *band = m_project.edgeBand(part->edges[e]);
                if (!band) {
                    continue;
                }
                bandPen.setColor(band->color.isEmpty() ? style.edgeBand : QColor(band->color).darker(160));
                painter->setPen(bandPen);
                enum Side { Bottom, Top, Left, Right };
                static constexpr Side normal[EdgeCount] = {Bottom, Top, Left, Right};
                static constexpr Side rotated[EdgeCount] = {Left, Right, Bottom, Top};
                const Side side = pl.rotated ? rotated[e] : normal[e];
                const qreal o = bandWidth / 2.0;
                switch (side) {
                case Bottom: // sheet bottom = screen bottom
                    painter->drawLine(QPointF(r.left(), r.bottom() - o), QPointF(r.right(), r.bottom() - o));
                    break;
                case Top:
                    painter->drawLine(QPointF(r.left(), r.top() + o), QPointF(r.right(), r.top() + o));
                    break;
                case Left:
                    painter->drawLine(QPointF(r.left() + o, r.top()), QPointF(r.left() + o, r.bottom()));
                    break;
                case Right:
                    painter->drawLine(QPointF(r.right() - o, r.top()), QPointF(r.right() - o, r.bottom()));
                    break;
                }
            }
        }

        if (style.showLabels && part) {
            // Dimensions along the edges they measure: the extent along x at the
            // top, the extent along y at the left. This matches what is measured
            // at the saw and avoids mixing up length and width.
            QFont f = font;
            f.setPixelSize(int(labelFontSize(r, style.fontPixelSize)));
            painter->setFont(f);
            painter->setPen(style.ink);
            const qreal inset = 2 + (part->edges[0].isEmpty() && part->edges[1].isEmpty() && part->edges[2].isEmpty() && part->edges[3].isEmpty()
                                         ? 0
                                         : std::clamp(std::min(r.width(), r.height()) * 0.06, 2.0, 4.0));
            const QRectF inner = drawEdgeDimensions(painter, r, formatLength(pl.rect.w, m_project.unit), formatLength(pl.rect.h, m_project.unit), inset);

            // Name in the middle, in a muted colour, rotated for tall parts.
            const QString name = part->name.isEmpty() ? QStringLiteral("#%1").arg(pl.partIndex + 1) : part->name;
            const QFontMetricsF nfm(f);
            QColor muted = style.ink;
            muted.setAlphaF(0.55);
            painter->setPen(muted);
            const bool vertical = inner.height() > inner.width() && nfm.horizontalAdvance(name) > inner.width();
            painter->save();
            QRectF textRect = inner;
            if (vertical) {
                painter->translate(inner.center());
                painter->rotate(-90);
                textRect = QRectF(-inner.height() / 2, -inner.width() / 2, inner.height(), inner.width());
            }
            if (textRect.height() >= nfm.height() * 0.9 && textRect.width() >= nfm.horizontalAdvance(QStringLiteral("M…"))) {
                painter->drawText(textRect, Qt::AlignCenter, nfm.elidedText(name, Qt::ElideRight, textRect.width()));
            }
            painter->restore();
            painter->setFont(font);
        }
    }

    // Pre-cut panels: dashed outline and a letter in the corner.
    if (!m_layout.roughPanels.empty()) {
        QFont bold = font;
        bold.setBold(true);
        bold.setPixelSize(int(style.fontPixelSize * 1.3));
        for (size_t i = 0; i < m_layout.roughPanels.size(); ++i) {
            const QRectF r = mapRect(m_layout.roughPanels[i]);
            painter->setPen(QPen(style.rough, 1.5, Qt::DashLine));
            painter->setBrush(Qt::NoBrush);
            painter->drawRect(r);
            const QString label = panelLabel(int(i));
            painter->setFont(bold);
            const QFontMetricsF bfm(bold);
            const QRectF box(r.left() + 2, r.bottom() - bfm.height() - 2, bfm.horizontalAdvance(label) + 6, bfm.height());
            painter->fillRect(box, style.rough);
            painter->setPen(Qt::white);
            painter->drawText(box, Qt::AlignCenter, label);
            if (style.preCutView) {
                painter->setPen(style.ink);
                const QString size = QStringLiteral("%1 × %2").arg(formatLength(m_layout.roughPanels[i].w, m_project.unit),
                                                                   formatLength(m_layout.roughPanels[i].h, m_project.unit));
                painter->fillRect(QRectF(r.center().x() - bfm.horizontalAdvance(size) / 2 - 4, r.center().y() - bfm.height() / 2, bfm.horizontalAdvance(size) + 8, bfm.height()),
                                  QColor(255, 255, 255, 200));
                painter->drawText(r, Qt::AlignCenter, size);
            }
            painter->setFont(font);
        }
    }

    // Cuts: rough cuts always, fine cuts with numbers on request or in the
    // workshop mode (current cut highlighted, earlier cuts greyed out).
    const bool workshop = style.currentCut >= 0;
    if (workshop && style.currentCut < int(m_layout.cuts.size()) && m_layout.cuts[style.currentCut].piece.area() > 0) {
        // The piece to be cut now stands out, everything else is faded.
        const QRectF piece = mapRect(m_layout.cuts[style.currentCut].piece);
        QPainterPath others;
        others.addRect(sheetRect);
        QPainterPath current;
        current.addRect(piece);
        QColor fade = style.background;
        fade.setAlphaF(0.75);
        painter->fillPath(others.subtracted(current), fade);
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(style.text, 3.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        painter->drawRect(piece);
    }
    for (size_t i = 0; i < m_layout.cuts.size(); ++i) {
        const Cut &c = m_layout.cuts[i];
        const bool current = workshop && int(i) == style.currentCut;
        if (!c.rough && !style.showCutNumbers && !current) {
            continue;
        }
        if (style.preCutView && !c.rough) {
            continue;
        }
        // The cut is the kerf after position c.x / c.y; draw its centre line.
        const Length gap = c.rough ? m_project.preCut.kerf : (c.trim ? 0 : m_project.kerf);
        const qreal mid = qreal(gap) / 2.0;
        const QPointF a = t.map(c.vertical ? QPointF(qreal(c.x) + mid, qreal(c.y)) : QPointF(qreal(c.x), qreal(c.y) + mid));
        const QPointF b = t.map(c.vertical ? QPointF(qreal(c.x) + mid, qreal(c.y + c.length)) : QPointF(qreal(c.x + c.length), qreal(c.y) + mid));
        QColor color = c.rough ? style.rough : style.dimension;
        qreal width = c.rough ? std::max(2.0, gap * std::abs(t.m11())) : 1.0;
        if (workshop) {
            if (int(i) < style.currentCut) {
                color = QColor(128, 128, 128, 140);
            } else if (current) {
                color = style.highlight;
                width = std::max(width, 4.0);
            } else if (!c.rough) {
                continue;
            }
        }
        painter->setPen(QPen(color, width, c.rough && !current ? Qt::DashLine : Qt::SolidLine, Qt::FlatCap));
        painter->drawLine(a, b);
        if (style.showCutNumbers || current) {
            const QString num = QString::number(i + 1);
            const QFontMetricsF nfm(font);
            const QRectF box(QPointF(0, 0), QSizeF(nfm.horizontalAdvance(num) + 6, nfm.height()));
            const QRectF placed = box.translated((a + b) / 2 - box.center());
            painter->fillRect(placed, current ? style.highlight : color);
            painter->setPen(Qt::white);
            painter->drawText(placed, Qt::AlignCenter, num);
        }
    }

    painter->setPen(QPen(style.text, 1));
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(sheetRect.adjusted(0.5, 0.5, -0.5, -0.5));

    if (style.showSheetDimensions) {
        painter->setBackground(style.background);
        const qreal gap = style.fontPixelSize * 0.5;
        qreal outer = 0; // extra distance of the overall dimensions
        if (!m_layout.roughPanels.empty()) {
            // Pre-cut panels as dimension chains outside the sheet: along each
            // sheet edge, the panels that touch it. This gives the position of
            // every hand saw cut that reaches the edge.
            const QRectF u = mapRect(m_layout.usable);
            const qreal tol = std::max<qreal>(2.0, m_project.preCut.gap() * std::abs(t.m11()) + 1.5);
            const qreal r = style.fontPixelSize * 2.0;
            outer = r;
            painter->setPen(QPen(style.rough, 1));
            for (int edge = 0; edge < 4; ++edge) { // top, bottom, left, right
                for (const Rect &panel : m_layout.roughPanels) {
                    const QRectF pr = mapRect(panel);
                    switch (edge) {
                    case 0:
                        if (pr.top() - u.top() <= tol) {
                            const qreal y = sheetRect.top() - r + 1;
                            drawDimensionLine(painter, QPointF(pr.left(), y), QPointF(pr.right(), y), formatLength(panel.w, m_project.unit), false);
                        }
                        break;
                    case 1:
                        if (u.bottom() - pr.bottom() <= tol) {
                            const qreal y = sheetRect.bottom() + gap;
                            drawDimensionLine(painter, QPointF(pr.left(), y), QPointF(pr.right(), y), formatLength(panel.w, m_project.unit), false);
                        }
                        break;
                    case 2:
                        if (pr.left() - u.left() <= tol) {
                            const qreal x = sheetRect.left() - r + 1;
                            drawDimensionLine(painter, QPointF(x, pr.bottom()), QPointF(x, pr.top()), formatLength(panel.h, m_project.unit), true);
                        }
                        break;
                    case 3:
                        if (u.right() - pr.right() <= tol) {
                            const qreal x = sheetRect.right() + gap;
                            drawDimensionLine(painter, QPointF(x, pr.bottom()), QPointF(x, pr.top()), formatLength(panel.h, m_project.unit), true);
                        }
                        break;
                    }
                }
            }
        }
        painter->setPen(QPen(style.dimension, 1));
        drawDimensionLine(painter, QPointF(sheetRect.left(), sheetRect.bottom() + gap + outer), QPointF(sheetRect.right(), sheetRect.bottom() + gap + outer),
                          formatLength(m_layout.length, m_project.unit), false);
        drawDimensionLine(painter, QPointF(sheetRect.right() + gap + outer, sheetRect.bottom()), QPointF(sheetRect.right() + gap + outer, sheetRect.top()),
                          formatLength(m_layout.width, m_project.unit), true);
    }
    painter->restore();
}

int LayoutRenderer::placementAt(const QRectF &target, const QPointF &point, const Style &style) const
{
    const QTransform t = transform(sheetArea(target, style));
    bool invertible = false;
    const QTransform inv = t.inverted(&invertible);
    if (!invertible) {
        return -1;
    }
    const QPointF p = inv.map(point);
    for (size_t i = 0; i < m_layout.placements.size(); ++i) {
        const Rect &r = m_layout.placements[i].rect;
        if (p.x() >= r.x && p.x() <= r.x + r.w && p.y() >= r.y && p.y() <= r.y + r.h) {
            return int(i);
        }
    }
    return -1;
}

void LayoutRenderer::paintBar(QPainter *painter, const QRectF &target, const Project &project, const BarLayout &bar, const Style &style, int currentPiece)
{
    if (bar.length <= 0 || target.isEmpty()) {
        return;
    }
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    QFont font = painter->font();
    font.setPixelSize(int(style.fontPixelSize));
    painter->setFont(font);
    const QFontMetricsF fm(font);
    // Room below the bar for the overall length.
    const qreal dimH = style.showSheetDimensions ? fm.height() * 1.7 : 0;
    const QRectF barRect(target.left(), target.top(), target.width(), target.height() - dimH);
    const qreal scale = barRect.width() / qreal(bar.length);
    auto xAt = [&](Length x) {
        return barRect.left() + qreal(x) * scale;
    };

    painter->fillRect(barRect, style.sheet.darker(115));
    if (bar.start > 0) {
        painter->fillRect(QRectF(barRect.left(), barRect.top(), xAt(bar.start) - barRect.left(), barRect.height()), style.trim);
    }
    // Offcut at the end.
    if (bar.offcut > 0) {
        const QRectF r(xAt(bar.length - bar.offcut), barRect.top(), qreal(bar.offcut) * scale, barRect.height());
        painter->fillRect(r, style.sheet);
        painter->fillRect(r, QBrush(style.sheet.darker(140), Qt::BDiagPattern));
        QColor c = style.ink;
        c.setAlphaF(bar.offcut >= project.minBarOffcut ? 0.9 : 0.6);
        painter->setPen(c);
        const QString t = formatLength(bar.offcut, project.unit);
        if (fm.horizontalAdvance(t) + 4 <= r.width()) {
            painter->drawText(r, Qt::AlignCenter, t);
        }
    }
    for (size_t i = 0; i < bar.pieces.size(); ++i) {
        const BarPiece &pc = bar.pieces[i];
        const QRectF r(xAt(pc.x), barRect.top(), qreal(pc.length) * scale, barRect.height());
        const LinearPart *lp = pc.partIndex >= 0 && pc.partIndex < int(project.linearParts.size()) ? &project.linearParts[pc.partIndex] : nullptr;
        QColor fill = materialColor(lp ? lp->material : QString(), pc.partIndex);
        const bool current = int(i) == currentPiece;
        if (current) {
            fill = style.highlight.lighter(150);
        } else if (currentPiece >= 0 && int(i) < currentPiece) {
            fill = fill.lighter(115);
        }
        painter->fillRect(r, fill);
        painter->setPen(QPen(current ? style.highlight : fill.darker(170), current ? 2.0 : 1.0));
        painter->drawRect(r.adjusted(0.5, 0.5, -0.5, -0.5));
        if (!style.showLabels || !lp) {
            continue;
        }
        painter->setPen(style.ink);
        const QString len = formatLength(pc.length, project.unit);
        const QString name = lp->name.isEmpty() ? QStringLiteral("#%1").arg(pc.partIndex + 1) : lp->name;
        const QRectF inner = r.adjusted(2, 1, -2, -1);
        if (inner.height() >= fm.height() * 2 && fm.horizontalAdvance(len) <= inner.width()) {
            painter->drawText(QRectF(inner.left(), inner.top(), inner.width(), fm.height()), Qt::AlignHCenter | Qt::AlignTop, len);
            QColor muted = style.ink;
            muted.setAlphaF(0.55);
            painter->setPen(muted);
            painter->drawText(QRectF(inner.left(), inner.top() + fm.height(), inner.width(), inner.height() - fm.height()), Qt::AlignCenter,
                              fm.elidedText(name, Qt::ElideRight, inner.width()));
        } else if (fm.horizontalAdvance(len + QStringLiteral("  ") + name) <= inner.width()) {
            painter->drawText(inner, Qt::AlignCenter, len + QStringLiteral("  ") + name);
        } else if (fm.horizontalAdvance(len) <= inner.width()) {
            painter->drawText(inner, Qt::AlignCenter, len);
        }
    }
    painter->setPen(QPen(style.text, 1));
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(barRect.adjusted(0.5, 0.5, -0.5, -0.5));
    if (style.showSheetDimensions) {
        painter->setPen(QPen(style.dimension, 1));
        const qreal y = barRect.bottom() + fm.height() * 0.4;
        drawDimensionLine(painter, QPointF(barRect.left(), y), QPointF(barRect.right(), y), formatLength(bar.length, project.unit), false);
    }
    painter->restore();
}
