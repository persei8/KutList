// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#pragma once

#include "colorscheme.h"
#include "project.h"
#include "solution.h"

#include <QColor>
#include <QRectF>
#include <QTransform>

class QPainter;

/// Draws one sheet layout with QPainter. Used by the on-screen view and,
/// later, by PDF export, so that both look the same.
class LayoutRenderer
{
public:
    struct Style {
        /// Applies the chosen part and sheet colours.
        void setColors(const PlanColors &colors);
        /// Sets sheet, trim and frame for a sheet from the given row of the stock table.
        void setStock(int stockIndex);

        ColorScheme colorScheme = ColorScheme::Standard;
        SheetPalette sheetPalette = SheetPalette::Quiet;
        QColor background = Qt::white;
        QColor text = Qt::black;
        /// Text drawn on top of sheets and offcuts. Their fills are always
        /// light, so this stays dark in a dark colour scheme. On parts it is
        /// replaced by white where the fill is too dark, see inkFor().
        QColor ink = QColor(0x23, 0x26, 0x29);
        QColor sheet = QColor(0xe8, 0xdc, 0xc4);
        QColor trim = QColor(0xb0, 0xa8, 0x98);
        QColor frame = QColor(0x8a, 0x6d, 0x3b);
        QColor highlight = QColor(0x3d, 0xae, 0xe9);
        QColor edgeBand = QColor(0x23, 0x26, 0x29);
        QColor dimension = QColor(0xc0, 0x39, 0x2b);
        QColor rough = QColor(0xe6, 0x7e, 0x22);
        QColor usableOffcut = QColor(0x27, 0xae, 0x60);
        bool showLabels = true;
        bool showOffcutSizes = true;
        bool showCutNumbers = false;
        /// Overall sheet dimensions drawn outside the sheet (bottom and right).
        bool showSheetDimensions = true;
        /// Pre-cut overview: panels with their sizes, only rough cuts.
        bool preCutView = false;
        /// Workshop mode: index of the current cut, -1 = off.
        int currentCut = -1;
        int highlightedPart = -1;
        qreal fontPixelSize = 11;
        qreal grainSpacing = 7; ///< distance of the grain lines, 0 = no grain lines
    };

    LayoutRenderer(const KutList::Project &project, const KutList::SheetLayout &layout);

    /// Area of the target that the sheet itself is drawn into, leaving room
    /// for its frame, the overall dimensions and the pre-cut (rough cut) dimensions.
    QRectF sheetArea(const QRectF &target, const Style &style) const;

    /// Transform from sheet coordinates (tenths of mm, y up) to the target rectangle.
    QTransform transform(const QRectF &target) const;

    void paint(QPainter *painter, const QRectF &target, const Style &style) const;

    /// Index of the placement at a point in target coordinates, or -1.
    int placementAt(const QRectF &target, const QPointF &point, const Style &style) const;

    /// Draws one bar of a linear cutting plan into target: pieces with their
    /// lengths, kerfs, end trim and the offcut. currentPiece highlights a cut
    /// (workshop mode), -1 = none.
    static void paintBar(QPainter *painter, const QRectF &target, const KutList::Project &project, const KutList::BarLayout &bar, const Style &style,
                         int currentPiece = -1);

    /// Fill colour for a row of the parts table, stable across runs.
    static QColor partColor(ColorScheme scheme, int partIndex, const QString &material);

    /// Background colour of a sheet from the given row of the stock table.
    static QColor sheetFill(SheetPalette palette, int stockIndex);

    /// Colour of the frame around a sheet: a stronger tone of its background.
    static QColor sheetFrame(SheetPalette palette, int stockIndex);

    /// Text colour that is readable on a part fill: darkInk or white.
    static QColor inkFor(const QColor &fill, const QColor &darkInk);

private:
    const KutList::Project &m_project;
    const KutList::SheetLayout &m_layout;
};
