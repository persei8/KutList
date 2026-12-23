// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import org.kde.kirigami as Kirigami

/// Base of the small part symbols (grain, edges): an upright frame whose
/// lines fall exactly on device pixels.
///
/// With fractional scaling (e.g. 120 %) table cells rarely start on a whole
/// device pixel, and a one pixel line is then drawn one or two pixels wide
/// depending on where it lands. So the frame is moved by the fraction of a
/// device pixel that its position in the window is off, checked before
/// every frame (the table scrolls), and the children use snap() and hair
/// for their own coordinates. Children are placed in the frame.
Item {
    id: root

    default property alias content: frame.data
    property color lineColor: Kirigami.Theme.textColor

    /// The window's ratio; Screen.devicePixelRatio is rounded up on Wayland
    /// with fractional scaling.
    readonly property real dpr: Window.window && Window.window.devicePixelRatio > 0 ? Window.window.devicePixelRatio : 1
    /// One device pixel (two on a 2× screen), in logical pixels.
    readonly property real hair: Math.max(1, Math.round(dpr)) / dpr
    function snap(v) {
        return Math.round(v * dpr) / dpr
    }

    /// Size of the frame, snapped to device pixels.
    readonly property real frameWidth: snap(width)
    readonly property real frameHeight: snap(height)

    property real dx: 0
    property real dy: 0
    function align() {
        if (!Window.window || !visible) {
            return
        }
        const p = mapToItem(null, 0, 0)
        const x = (Math.round(p.x * dpr) - p.x * dpr) / dpr
        const y = (Math.round(p.y * dpr) - p.y * dpr) / dpr
        // Compare first: setting the same value would trigger a new frame.
        if (Math.abs(x - dx) > 1e-4) {
            dx = x
        }
        if (Math.abs(y - dy) > 1e-4) {
            dy = y
        }
    }
    Connections {
        target: root.Window.window
        function onAfterAnimating() {
            root.align()
        }
    }
    Component.onCompleted: align()

    implicitWidth: Kirigami.Units.iconSizes.small
    implicitHeight: Math.round(Kirigami.Units.iconSizes.small * 1.4)

    Rectangle {
        id: frame
        x: root.dx
        y: root.dy
        width: root.frameWidth
        height: root.frameHeight
        color: "transparent"
        border.color: Qt.alpha(root.lineColor, 0.6)
        border.width: root.hair
    }
}
