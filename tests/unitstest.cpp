// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "units.h"

#include <QLocale>
#include <QTest>

using namespace KutList;

class UnitsTest : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void initTestCase()
    {
        QLocale::setDefault(QLocale::c());
    }

    void conversions()
    {
        QCOMPARE(fromMillimetres(600.0), Length(6000));
        QCOMPARE(fromMillimetres(0.4), Length(4));
        QCOMPARE(fromUnit(1.0, Unit::Inch), Length(254));
        QCOMPARE(fromUnit(2.5, Unit::Centimetre), Length(250));
        QCOMPARE(toUnit(254, Unit::Inch), 1.0);
    }

    void format()
    {
        QCOMPARE(formatLength(6000, Unit::Millimetre), QStringLiteral("600"));
        QCOMPARE(formatLength(6005, Unit::Millimetre), QStringLiteral("600.5"));
        QCOMPARE(formatLength(6005, Unit::Centimetre), QStringLiteral("60.05"));
        QCOMPARE(formatLength(254, Unit::Inch), QStringLiteral("1"));
    }

    void formatLocale()
    {
        QLocale::setDefault(QLocale(QLocale::German));
        QCOMPARE(formatLength(6005, Unit::Millimetre), QStringLiteral("600,5"));
        QCOMPARE(formatLength(123456, Unit::Millimetre), QStringLiteral("12345,6")); // no thousands separator
        QCOMPARE(formatNumber(1234.5, 2), QStringLiteral("1234,50"));
        QCOMPARE(parseLength(formatLength(6005, Unit::Millimetre), Unit::Millimetre), std::optional<Length>(6005));
        QLocale::setDefault(QLocale::c());
    }

    void parse()
    {
        QCOMPARE(parseLength(QStringLiteral("600"), Unit::Millimetre), std::optional<Length>(6000));
        QCOMPARE(parseLength(QStringLiteral(" 60,5 "), Unit::Millimetre), std::optional<Length>(605));
        QCOMPARE(parseLength(QStringLiteral("23.5 mm"), Unit::Millimetre), std::optional<Length>(235));
        QCOMPARE(parseLength(QStringLiteral("2"), Unit::Inch), std::optional<Length>(508));
        QVERIFY(!parseLength(QStringLiteral("abc"), Unit::Millimetre).has_value());
        QVERIFY(!parseLength(QString(), Unit::Millimetre).has_value());
    }
};

QTEST_GUILESS_MAIN(UnitsTest)
#include "unitstest.moc"
