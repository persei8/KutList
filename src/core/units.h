// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#pragma once

#include "kutlistcore_export.h"

#include <QString>

#include <cstdint>
#include <optional>

namespace KutList
{

/// All lengths are stored as integers in tenths of a millimetre.
/// This avoids rounding errors when summing parts, kerf and trims.
using Length = std::int64_t;

/// Area in square tenths of a millimetre.
using Area = std::int64_t;

constexpr Length fromMillimetres(double mm)
{
    return static_cast<Length>(mm >= 0 ? mm * 10.0 + 0.5 : mm * 10.0 - 0.5);
}

constexpr double toMillimetres(Length l)
{
    return static_cast<double>(l) / 10.0;
}

/// Display unit. Only affects presentation, never storage.
enum class Unit {
    Millimetre,
    Centimetre,
    Inch,
};

KUTLISTCORE_EXPORT QString unitToString(Unit unit);
KUTLISTCORE_EXPORT Unit unitFromString(const QString &s, Unit fallback = Unit::Millimetre);

/// Unit suffix for display, e.g. "mm" or "in".
KUTLISTCORE_EXPORT QString unitSuffix(Unit unit);

/// Converts a length to a value in the given unit.
KUTLISTCORE_EXPORT double toUnit(Length l, Unit unit);

/// Converts a value in the given unit to a length.
KUTLISTCORE_EXPORT Length fromUnit(double value, Unit unit);

/// Formats a number with the decimal separator of the user's locale. No
/// thousands separators, so that the text can be edited and parsed again.
KUTLISTCORE_EXPORT QString formatNumber(double value, int decimals);

/// Formats a length in the given unit (see formatNumber) without suffix, trimming trailing zeros.
KUTLISTCORE_EXPORT QString formatLength(Length l, Unit unit);

/// Parses user input such as "600", "60,5" or "23.5" in the given unit.
/// Returns std::nullopt if the text is not a number.
KUTLISTCORE_EXPORT std::optional<Length> parseLength(const QString &text, Unit unit);

/// Formats an area in square metres (or square feet for inches).
KUTLISTCORE_EXPORT QString formatArea(Area a, Unit unit);

} // namespace KutList
