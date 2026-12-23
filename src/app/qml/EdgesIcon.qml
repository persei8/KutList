// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import org.kde.kirigami as Kirigami

/// Small part symbol with the banded sides drawn thick. The part stands
/// upright: the width runs horizontally and the length vertically, so L1 is
/// left, L2 right, W1 bottom and W2 top (as in the CSV import). The cutting
/// plan draws the length horizontally instead.
Rectangle {
    id: root

    /// One entry per side (L1, L2, W1, W2): empty = no band, "*" = band
    /// without colour, otherwise the band colour.
    property var sides: ["", "", "", ""]
    property color lineColor: Kirigami.Theme.textColor
    readonly property real band: Math.max(3, Math.round(width / 5))

    // Light band colours (white, beige) would look like an unbanded side,
    // so those are drawn in a wood tone.
    function sideColor(i) {
        const s = sides[i] ?? ""
        if (s === "*" || s.length === 0) {
            return "#b5651d"
        }
        const c = Qt.color(s)
        return c.hslLightness > 0.6 ? "#b5651d" : c
    }
    function banded(i) {
        return (sides[i] ?? "").length > 0
    }

    implicitWidth: Kirigami.Units.iconSizes.small
    implicitHeight: Kirigami.Units.iconSizes.small * 1.4
    color: "transparent"
    border.color: Qt.alpha(lineColor, 0.6)
    border.width: 1

    Rectangle { // L1, left
        visible: root.banded(0)
        color: root.sideColor(0)
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        width: root.band
    }
    Rectangle { // L2, right
        visible: root.banded(1)
        color: root.sideColor(1)
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        width: root.band
    }
    Rectangle { // W1, bottom
        visible: root.banded(2)
        color: root.sideColor(2)
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: root.band
    }
    Rectangle { // W2, top
        visible: root.banded(3)
        color: root.sideColor(3)
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: root.band
    }
}
