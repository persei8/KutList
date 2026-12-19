// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import org.kde.kirigami as Kirigami

/// Small part symbol with the grain direction: no lines, lines along the
/// length (horizontal) or along the width (vertical).
Rectangle {
    id: root

    property int grain: 0 // 0 none, 1 along length, 2 along width
    property color lineColor: Kirigami.Theme.textColor

    implicitWidth: Kirigami.Units.iconSizes.small * 1.4
    implicitHeight: Kirigami.Units.iconSizes.small
    color: "transparent"
    border.color: Qt.alpha(lineColor, 0.6)
    border.width: 1

    Repeater {
        model: root.grain === 0 ? 0 : 3
        Rectangle {
            required property int index
            readonly property real step: (root.grain === 1 ? root.height : root.width) / 4
            color: root.lineColor
            x: root.grain === 1 ? 2 : Math.round(step * (index + 1))
            y: root.grain === 1 ? Math.round(step * (index + 1)) : 2
            width: root.grain === 1 ? root.width - 4 : 1
            height: root.grain === 1 ? 1 : root.height - 4
        }
    }
}
