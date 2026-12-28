// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "layoutrenderer.h"

#include <QFontMetricsF>
#include <QHash>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <array>
#include <cmath>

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

QColor LayoutRenderer::partColor(ColorScheme scheme, int partIndex, const QString &material)
{
    using Palette = std::array<QRgb, 10>;
    static constexpr Palette standard = {0x4472c4, 0xed7d31, 0x70ad47, 0xc0504d, 0xffc000, 0x8064a2, 0x4bacc6, 0x9c6b30, 0xd977a8, 0xa5a552};
    static constexpr Palette basic = {0x1976d2, 0xd32f2f, 0x388e3c, 0xfbc02d, 0x7b1fa2, 0xf57c00, 0x0097a7, 0x795548, 0xd81b60, 0xafb42b};
    static constexpr Palette muted = {0x7a9cc6, 0xd9a679, 0x8fb996, 0xc98686, 0xd9c97c, 0xa08bb8, 0x7fb5b5, 0xa88f7a, 0xcfa0bc, 0xa9b07a};
    static constexpr Palette pastel = {0xa9c9f0, 0xf9cfa3, 0xb5e0b0, 0xf5b5b0, 0xf7eda3, 0xd3bfea, 0xa8e0e0, 0xd9c3ae, 0xf5c2de, 0xd5de9f};

    const int i = std::max(0, partIndex);
    const auto pick = [i](const Palette &palette) {
        // With more rows than colours the palette repeats in other shades.
        static constexpr std::array<int, 4> shades = {0, -28, 20, -50};
        const QColor c = QColor(palette[i % palette.size()]).toHsl();
        const int shade = shades[(i / palette.size()) % shades.size()];
        return QColor::fromHsl(std::max(0, c.hslHue()), c.hslSaturation(), std::clamp(c.lightness() + shade, 40, 235));
    };

    switch (scheme) {
    case ColorScheme::Basic:
        return pick(basic);
    case ColorScheme::Muted:
        return pick(muted);
    case ColorScheme::Pastel:
        return pick(pastel);
    case ColorScheme::Vivid:
        // The golden angle keeps the hues of neighbouring rows far apart, the
        // lightness steps separate rows that get a similar hue.
        return QColor::fromHsl(int(std::fmod(i * 137.508, 360.0)), 235, 105 + (i % 4) * 20);
    case ColorScheme::Material: {
        // Parts of one material share a hue, rows vary lightness slightly.
        const QString key = materialKey(material);
        const uint h = key.isEmpty() ? 30u : qHash(key) % 360u;
        return QColor::fromHsl(int(h), 120, 200 + (i % 4) * 8);
    }
    case ColorScheme::Standard:
        break;
    }
    return pick(standard);
}

namespace
{
/// Quiet background and strong frame colours for the rows of the stock table.
struct StockColor {
    QRgb fill;
    QRgb frame;
};
using StockPalette = std::array<StockColor, 12>;
constexpr StockPalette quietPalette = {{
    {0xe8dcc4, 0x8a6d3b}, // wood
    {0xcbdef0, 0x2f6ea8}, // blue
    {0xd0e6c8, 0x4b8a3a}, // green
    {0xf0d3d3, 0xa83c3c}, // red
    {0xdcd2ee, 0x6b4ca0}, // violet
    {0xf4ecb8, 0xc9a800}, // yellow
    {0xc2e6e1, 0x1f8a80}, // teal
    {0xdcdee0, 0x6b7075}, // grey
    {0xf9d3ae, 0xe07a1f}, // orange
    {0xf0cde6, 0xb03a92}, // pink
    {0xe0ecb0, 0x8fae1b}, // lime
    {0xc4c9ee, 0x3b46a0}, // indigo
}};
constexpr StockPalette naturalPalette = {{
    {0xe8dcc4, 0x8a6d3b}, // beech
    {0xc3d3d6, 0x4a7a87}, // water
    {0xcfdab0, 0x5f7a35}, // moss
    {0xe6b79c, 0xb04f26}, // terracotta
    {0xcdbfd0, 0x66507a}, // heather
    {0xf0e4b0, 0xc49a1c}, // straw
    {0xc2a284, 0x5a3620}, // walnut
    {0xd8d5cf, 0x7a7670}, // stone
    {0xe0bcbc, 0x963f48}, // cherry
    {0xb3c4a6, 0x2f5233}, // forest
    {0xf3cf9f, 0xd98420}, // honey
    {0xb9c2c6, 0x34454d}, // slate
}};
constexpr StockPalette strongPalette = {{
    {0xdfc08a, 0x7a5a22}, // wood
    {0x8fbce6, 0x1f5c96}, // blue
    {0x9ed08c, 0x357a24}, // green
    {0xee9f9f, 0x982a2a}, // red
    {0xbfa6e4, 0x56368f}, // violet
    {0xf2dc62, 0xb08f00}, // yellow
    {0x82d0c6, 0x136e65}, // teal
    {0xb4babf, 0x50565b}, // grey
    {0xf7b068, 0xc4600c}, // orange
    {0xe8a0d0, 0x96287a}, // pink
    {0xc6dc60, 0x728c10}, // lime
    {0x9aa4e4, 0x2c3688}, // indigo
}};

const StockColor &stockColor(SheetPalette palette, int stockIndex)
{
    const StockPalette &colors = palette == SheetPalette::Natural ? naturalPalette : palette == SheetPalette::Strong ? strongPalette : quietPalette;
    return colors[std::max(0, stockIndex) % colors.size()];
}
} // namespace

QColor LayoutRenderer::sheetFill(SheetPalette palette, int stockIndex)
{
    return QColor(stockColor(palette, stockIndex).fill);
}

QColor LayoutRenderer::sheetFrame(SheetPalette palette, int stockIndex)
{
    return QColor(stockColor(palette, stockIndex).frame);
}

void LayoutRenderer::Style::setColors(const PlanColors &colors)
{
    colorScheme = colors.parts;
    sheetPalette = colors.sheets;
    setStock(0);
}

void LayoutRenderer::Style::setStock(int stockIndex)
{
    sheet = sheetFill(sheetPalette, stockIndex);
    trim = sheet.darker(133);
    frame = sheetFrame(sheetPalette, stockIndex);
}

QColor LayoutRenderer::inkFor(const QColor &fill, const QColor &darkInk)
{
    const auto linear = [](qreal v) {
        return std::pow(v, 2.2);
    };
    const auto luminance = [&linear](const QColor &c) {
        return 0.2126 * linear(c.redF()) + 0.7152 * linear(c.greenF()) + 0.0722 * linear(c.blueF());
    };
    // Whichever of dark ink and white has the higher contrast ratio.
    const qreal l = luminance(fill) + 0.05;
    return l / (luminance(darkInk) + 0.05) >= 1.05 / l ? darkInk : QColor(Qt::white);
}

namespace
{
/// Width of the frame around a sheet.
qreal frameWidth(const LayoutRenderer::Style &style)
{
    return std::max(3.0, style.fontPixelSize * 0.4);
}
} // namespace

QRectF LayoutRenderer::sheetArea(const QRectF &fullTarget, const Style &style) const
{
    const qreal frame = frameWidth(style);
    const QRectF target = fullTarget.adjusted(frame, frame, -frame, -frame);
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

void LayoutRenderer::paint(QPainter *painter, const QRectF &fullTarget, const Style &baseStyle) const
{
    Style style = baseStyle;
    style.setStock(m_layout.stockIndex);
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
    // A frame outside the sheet keeps it visible when parts cover all of it.
    const qreal frame = frameWidth(style);
    painter->fillRect(sheetRect.adjusted(-frame, -frame, frame, frame), style.frame);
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
        QColor fill = partColor(style.colorScheme, pl.partIndex, part ? part->material : QString());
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
            const QColor ink = inkFor(fill, style.ink);
            painter->setPen(ink);
            const qreal inset = 2 + (part->edges[0].isEmpty() && part->edges[1].isEmpty() && part->edges[2].isEmpty() && part->edges[3].isEmpty()
                                         ? 0
                                         : std::clamp(std::min(r.width(), r.height()) * 0.06, 2.0, 4.0));
            const QRectF inner = drawEdgeDimensions(painter, r, formatLength(pl.rect.w, m_project.unit), formatLength(pl.rect.h, m_project.unit), inset);

            // Name in the middle, in a muted colour, rotated for tall parts.
            const QString name = part->name.isEmpty() ? QStringLiteral("#%1").arg(pl.partIndex + 1) : part->name;
            const QFontMetricsF nfm(f);
            QColor muted = ink;
            muted.setAlphaF(0.85);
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
        const qreal gap = frame + style.fontPixelSize * 0.5;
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
                            const qreal y = sheetRect.top() - frame - r + 1;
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
                            const qreal x = sheetRect.left() - frame - r + 1;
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

void LayoutRenderer::paintBar(QPainter *painter, const QRectF &target, const Project &project, const BarLayout &bar, const Style &baseStyle, int currentPiece)
{
    Style style = baseStyle;
    style.setStock(bar.stockIndex);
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
    // The same frame as around sheets shows the kind of bar when parts cover all of it.
    const qreal frame = frameWidth(style);
    const QRectF barRect = QRectF(target.left(), target.top(), target.width(), target.height() - dimH).adjusted(frame, frame, -frame, -frame);
    const qreal scale = barRect.width() / qreal(bar.length);
    auto xAt = [&](Length x) {
        return barRect.left() + qreal(x) * scale;
    };

    painter->fillRect(barRect.adjusted(-frame, -frame, frame, frame), style.frame);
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
        QColor fill = partColor(style.colorScheme, pc.partIndex, lp ? lp->material : QString());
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
        const QColor ink = inkFor(fill, style.ink);
        painter->setPen(ink);
        const QString len = formatLength(pc.length, project.unit);
        const QString name = lp->name.isEmpty() ? QStringLiteral("#%1").arg(pc.partIndex + 1) : lp->name;
        const QRectF inner = r.adjusted(2, 1, -2, -1);
        if (inner.height() >= fm.height() * 2 && fm.horizontalAdvance(len) <= inner.width()) {
            painter->drawText(QRectF(inner.left(), inner.top(), inner.width(), fm.height()), Qt::AlignHCenter | Qt::AlignTop, len);
            QColor muted = ink;
            muted.setAlphaF(0.85);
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
        const qreal y = barRect.bottom() + frame + fm.height() * 0.4;
        drawDimensionLine(painter, QPointF(barRect.left(), y), QPointF(barRect.right(), y), formatLength(bar.length, project.unit), false);
    }
    painter->restore();
}
