// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import org.kde.kirigami as Kirigami

/// Small part symbol with the grain direction: no lines, lines along the
/// length (vertical) or along the width (horizontal). Upright like the
/// edge symbol: width horizontal, length vertical.
Rectangle {
    id: root

    property int grain: 0 // 0 none, 1 along length, 2 along width
    property color lineColor: Kirigami.Theme.textColor

    implicitWidth: Kirigami.Units.iconSizes.small
    implicitHeight: Kirigami.Units.iconSizes.small * 1.4
    color: "transparent"
    border.color: Qt.alpha(lineColor, 0.6)
    border.width: 1

    Repeater {
        model: root.grain === 0 ? 0 : 3
        Rectangle {
            required property int index
            // Along the length: vertical lines; along the width: horizontal ones.
            readonly property bool vertical: root.grain === 1
            readonly property real step: (vertical ? root.width : root.height) / 4
            color: root.lineColor
            x: vertical ? Math.round(step * (index + 1)) : 2
            y: vertical ? 2 : Math.round(step * (index + 1))
            width: vertical ? 1 : root.width - 4
            height: vertical ? root.height - 4 : 1
        }
    }
}
