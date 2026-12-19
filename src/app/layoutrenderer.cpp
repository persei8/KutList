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

QColor LayoutRenderer::materialColor(const QString &materialId, int partIndex)
{
    // Pastel colours; parts of one material share a hue, rows vary lightness slightly.
    const uint h = materialId.isEmpty() ? 30u : qHash(materialId) % 360u;
    const int lightness = 200 + (partIndex % 4) * 8;
    return QColor::fromHsl(int(h), 120, std::min(lightness, 235));
}

void LayoutRenderer::paint(QPainter *painter, const QRectF &target, const Style &style) const
{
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

    // Offcuts: hatched.
    QFont font = painter->font();
    font.setPixelSize(int(style.fontPixelSize));
    painter->setFont(font);
    const QFontMetricsF fm(font);
    for (const Rect &o : m_layout.offcuts) {
        const QRectF r = mapRect(o);
        painter->fillRect(r, style.sheet);
        QBrush hatch(style.sheet.darker(140), Qt::BDiagPattern);
        painter->fillRect(r, hatch);
        if (style.showOffcutSizes && r.width() > fm.horizontalAdvance(QStringLiteral("0000 × 0000")) && r.height() > fm.height() * 1.5) {
            painter->setPen(style.text);
            const QString text = QStringLiteral("%1 × %2").arg(formatLength(o.w, m_project.unit), formatLength(o.h, m_project.unit));
            painter->drawText(r, Qt::AlignCenter, text);
        }
    }

    // Parts.
    for (size_t i = 0; i < m_layout.placements.size(); ++i) {
        const Placement &pl = m_layout.placements[i];
        const QRectF r = mapRect(pl.rect);
        const Part *part = pl.partIndex >= 0 && pl.partIndex < int(m_project.parts.size()) ? &m_project.parts[pl.partIndex] : nullptr;
        const bool highlighted = pl.partIndex == style.highlightedPart;
        QColor fill = materialColor(part ? part->materialId : QString(), pl.partIndex);
        if (highlighted) {
            fill = style.highlight.lighter(150);
        }
        painter->fillRect(r, fill);
        painter->setPen(QPen(highlighted ? style.highlight : fill.darker(170), highlighted ? 2.0 : 1.0));
        painter->drawRect(r.adjusted(0.5, 0.5, -0.5, -0.5));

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
            painter->setPen(style.text);
            const QString name = part->name.isEmpty() ? QStringLiteral("#%1").arg(pl.partIndex + 1) : part->name;
            const Length lenAlongX = pl.rect.w;
            const Length lenAlongY = pl.rect.h;
            const QString size = QStringLiteral("%1 × %2").arg(formatLength(pl.rotated ? lenAlongY : lenAlongX, m_project.unit),
                                                               formatLength(pl.rotated ? lenAlongX : lenAlongY, m_project.unit));
            const QRectF inner = r.adjusted(3, 2, -3, -2);
            const bool vertical = r.height() > r.width() * 1.6 && fm.horizontalAdvance(size) > r.width();
            painter->save();
            QRectF textRect = inner;
            if (vertical) {
                painter->translate(inner.center());
                painter->rotate(-90);
                textRect = QRectF(-inner.height() / 2, -inner.width() / 2, inner.height(), inner.width());
            }
            const bool twoLines = textRect.height() >= fm.height() * 2.1;
            if (twoLines) {
                painter->drawText(textRect, Qt::AlignCenter, fm.elidedText(name, Qt::ElideRight, textRect.width()) + QLatin1Char('\n') + size);
            } else if (textRect.height() >= fm.height() * 0.9) {
                const QString one = fm.horizontalAdvance(name + QStringLiteral("  ") + size) <= textRect.width() ? name + QStringLiteral("  ") + size
                                                                                                               : fm.elidedText(name, Qt::ElideRight, textRect.width());
                painter->drawText(textRect, Qt::AlignCenter, one);
            }
            painter->restore();
        }
    }

    if (style.showCutNumbers) {
        painter->setPen(QPen(Qt::red, 1));
        int n = 1;
        for (const Cut &c : m_layout.cuts) {
            const QPointF a = t.map(QPointF(qreal(c.x), qreal(c.y)));
            const QPointF b = t.map(c.vertical ? QPointF(qreal(c.x), qreal(c.y + c.length)) : QPointF(qreal(c.x + c.length), qreal(c.y)));
            painter->drawLine(a, b);
            painter->drawText((a + b) / 2, QString::number(n++));
        }
    }

    painter->setPen(QPen(style.text, 1));
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(sheetRect.adjusted(0.5, 0.5, -0.5, -0.5));
    painter->restore();
}

int LayoutRenderer::placementAt(const QRectF &target, const QPointF &point) const
{
    const QTransform t = transform(target);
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
