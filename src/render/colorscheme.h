// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#pragma once

/// Fill colours of the parts in the plan. The values are stored in the
/// settings, so only append new ones.
enum class ColorScheme {
    Standard, ///< office chart colours, one per part
    Basic, ///< strong primary colours, one per part
    Muted, ///< soft, greyed colours, one per part
    Pastel, ///< light colours, one per part (saves ink)
    Vivid, ///< fully saturated colours, one per part
    Material, ///< one pastel hue per material
};

constexpr int ColorSchemeCount = 6;

/// The scheme for a stored number, Standard if it is unknown.
constexpr ColorScheme colorSchemeFromInt(int value)
{
    return value >= 0 && value < ColorSchemeCount ? ColorScheme(value) : ColorScheme::Standard;
}

/// Colours of the sheets and bars: every row of the stock tables gets its own
/// background and frame. Also stored in the settings, so only append new ones.
enum class SheetPalette {
    Quiet, ///< light tints that stay behind the parts
    Natural, ///< wood and earth tones
    Strong, ///< clearly coloured backgrounds
};

constexpr int SheetPaletteCount = 3;

/// The palette for a stored number, Quiet if it is unknown.
constexpr SheetPalette sheetPaletteFromInt(int value)
{
    return value >= 0 && value < SheetPaletteCount ? SheetPalette(value) : SheetPalette::Quiet;
}

/// The colours the user chose for the plan.
struct PlanColors {
    ColorScheme parts = ColorScheme::Standard;
    SheetPalette sheets = SheetPalette::Quiet;
};
