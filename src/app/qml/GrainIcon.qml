// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick

/// Small part symbol with the grain direction: no lines, lines along the
/// length (vertical) or along the width (horizontal). Upright like the
/// edge symbol: width horizontal, length vertical.
PartSymbol {
    id: root

    property int grain: 0 // 0 none, 1 along length, 2 along width

    Repeater {
        model: root.grain === 0 ? 0 : 3
        Rectangle {
            required property int index
            // Along the length: vertical lines; along the width: horizontal ones.
            readonly property bool vertical: root.grain === 1
            readonly property real step: (vertical ? root.frameWidth : root.frameHeight) / 4
            readonly property real inset: root.snap(2)
            color: root.lineColor
            x: vertical ? root.snap(step * (index + 1)) : inset
            y: vertical ? inset : root.snap(step * (index + 1))
            width: vertical ? root.hair : root.frameWidth - 2 * inset
            height: vertical ? root.frameHeight - 2 * inset : root.hair
        }
    }
}
