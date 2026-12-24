// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "units.h"

#include <QLocale>

#include <cmath>

namespace KutList
{

QString unitToString(Unit unit)
{
    switch (unit) {
    case Unit::Millimetre:
        return QStringLiteral("mm");
    case Unit::Centimetre:
        return QStringLiteral("cm");
    case Unit::Inch:
        return QStringLiteral("in");
    }
    return QStringLiteral("mm");
}

Unit unitFromString(const QString &s, Unit fallback)
{
    if (s == QLatin1String("mm")) {
        return Unit::Millimetre;
    }
    if (s == QLatin1String("cm")) {
        return Unit::Centimetre;
    }
    if (s == QLatin1String("in")) {
        return Unit::Inch;
    }
    return fallback;
}

QString unitSuffix(Unit unit)
{
    return unitToString(unit);
}

double toUnit(Length l, Unit unit)
{
    switch (unit) {
    case Unit::Millimetre:
        return l / 10.0;
    case Unit::Centimetre:
        return l / 100.0;
    case Unit::Inch:
        return l / 254.0;
    }
    return l / 10.0;
}

Length fromUnit(double value, Unit unit)
{
    double tenths = value * 10.0;
    switch (unit) {
    case Unit::Millimetre:
        tenths = value * 10.0;
        break;
    case Unit::Centimetre:
        tenths = value * 100.0;
        break;
    case Unit::Inch:
        tenths = value * 254.0;
        break;
    }
    return static_cast<Length>(std::llround(tenths));
}

QString formatNumber(double value, int decimals)
{
    return QString::number(value, 'f', decimals).replace(QLatin1Char('.'), QLocale().decimalPoint());
}

QString formatLength(Length l, Unit unit)
{
    const int decimals = unit == Unit::Millimetre ? 1 : (unit == Unit::Centimetre ? 2 : 3);
    QString s = QString::number(toUnit(l, unit), 'f', decimals);
    if (s.contains(QLatin1Char('.'))) {
        while (s.endsWith(QLatin1Char('0'))) {
            s.chop(1);
        }
        if (s.endsWith(QLatin1Char('.'))) {
            s.chop(1);
        }
    }
    if (s == QLatin1String("-0")) {
        s = QStringLiteral("0");
    }
    return s.replace(QLatin1Char('.'), QLocale().decimalPoint());
}

std::optional<Length> parseLength(const QString &text, Unit unit)
{
    QString t = text.trimmed();
    // Accept both decimal separators; users paste from spreadsheets in any locale.
    t.replace(QLatin1Char(','), QLatin1Char('.'));
    const QString suffix = unitSuffix(unit);
    if (t.endsWith(suffix)) {
        t.chop(suffix.size());
        t = t.trimmed();
    }
    bool ok = false;
    const double v = t.toDouble(&ok);
    if (!ok || !std::isfinite(v)) {
        return std::nullopt;
    }
    return fromUnit(v, unit);
}

QString formatArea(Area a, Unit unit)
{
    // 1 m² = 10^8 square tenths of a millimetre.
    if (unit == Unit::Inch) {
        // 1 ft² = 304.8 mm squared = 3048² square tenths.
        return formatNumber(a / (3048.0 * 3048.0), 2);
    }
    return formatNumber(a / 1.0e8, 3);
}

} // namespace KutList
