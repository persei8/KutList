// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.persei8.kutlist

/// Full screen view for the saw: one cut per step in large type.
/// Space, Enter or Right: next cut. Backspace or Left: previous.
/// Down: next panel. Up: start of the panel, then previous panel. Escape: close.
Kirigami.Page {
    id: page

    property var window: null
    readonly property var steps: ProjectController.workshopSteps()
    property int stepIndex: 0
    readonly property var step: steps.length > 0 ? steps[Math.min(stepIndex, steps.length - 1)] : null
    property int previousVisibility: Window.Windowed

    title: i18nc("@title", "Workshop Mode")
    padding: Kirigami.Units.largeSpacing * 2

    // Measured widths entered by the user, by step index.
    property var measurements: ({})
    readonly property bool measuring: step !== null && step.measure !== ""
    readonly property var measured: measuring ? ProjectController.measuredFence(step.sheet, step.cut, measureField.text) : null

    // The measured width is typed without clicking into the field first.
    function updateMeasuring() {
        if (measuring) {
            measureField.text = measurements[stepIndex] ?? step.measure
            measureField.forceActiveFocus()
            measureField.selectAll()
        } else {
            // The page is a focus scope: the hidden field would get the keys.
            measureField.focus = false
            forceActiveFocus()
        }
    }
    // Later, when the bindings to the new step are up to date.
    onStepIndexChanged: Qt.callLater(updateMeasuring)

    function next() {
        if (stepIndex < steps.length - 1) {
            ++stepIndex
        }
    }
    function previous() {
        if (stepIndex > 0) {
            --stepIndex
        }
    }
    // First steps of the panels: a pre-cut panel, the rough cuts of a sheet,
    // a sheet without pre-cut, or a bar.
    readonly property var panelStarts: {
        const starts = []
        for (let i = 0; i < steps.length; ++i) {
            const a = steps[i]
            const b = i > 0 ? steps[i - 1] : null
            if (!b || a.sheet !== b.sheet || a.bar !== b.bar || a.panel !== b.panel) {
                starts.push(i)
            }
        }
        return starts
    }
    readonly property int nextPanelStart: panelStarts.find(i => i > stepIndex) ?? -1
    // Start of the current panel, or of the previous one when already there.
    readonly property int previousPanelStart: panelStarts.filter(i => i < stepIndex).pop() ?? -1

    function nextPanel() {
        if (nextPanelStart >= 0) {
            stepIndex = nextPanelStart
        }
    }
    function previousPanel() {
        if (previousPanelStart >= 0) {
            stepIndex = previousPanelStart
        }
    }
    function restoreWindow() {
        if (window && window.visibility === Window.FullScreen) {
            if (previousVisibility === Window.Maximized) {
                window.maximizeAfterFullScreen = true
                window.showNormal()
            } else {
                window.visibility = previousVisibility
            }
        }
    }
    function close() {
        restoreWindow()
        applicationWindow().pageStack.layers.pop()
    }

    // The page can also be left with the back button of the layer, or
    // removed when a project is opened: always leave full screen.
    Component.onDestruction: restoreWindow()
    onVisibleChanged: {
        if (!visible) {
            restoreWindow()
        }
    }

    Component.onCompleted: {
        if (window) {
            previousVisibility = window.visibility
            window.showFullScreen()
        }
        updateMeasuring()
    }

    actions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Previous Panel")
            icon.name: "go-up"
            enabled: page.previousPanelStart >= 0
            onTriggered: page.previousPanel()
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Next Panel")
            icon.name: "go-down"
            enabled: page.nextPanelStart >= 0
            onTriggered: page.nextPanel()
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Previous Cut")
            icon.name: "go-previous"
            enabled: page.stepIndex > 0
            onTriggered: page.previous()
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Next Cut")
            icon.name: "go-next"
            enabled: page.stepIndex < page.steps.length - 1
            onTriggered: page.next()
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Close")
            icon.name: "window-close"
            onTriggered: page.close()
        }
    ]

    Keys.onPressed: event => {
        switch (event.key) {
        case Qt.Key_Space:
        case Qt.Key_Return:
        case Qt.Key_Enter:
        case Qt.Key_Right:
        case Qt.Key_PageDown:
            page.next()
            event.accepted = true
            break
        case Qt.Key_Backspace:
        case Qt.Key_Left:
        case Qt.Key_PageUp:
            page.previous()
            event.accepted = true
            break
        case Qt.Key_Down:
            page.nextPanel()
            event.accepted = true
            break
        case Qt.Key_Up:
            page.previousPanel()
            event.accepted = true
            break
        case Qt.Key_Escape:
            page.close()
            event.accepted = true
            break
        }
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        visible: page.step === null
        text: i18n("No cuts in the plan.")
    }

    RowLayout {
        anchors.fill: parent
        visible: page.step !== null
        spacing: Kirigami.Units.gridUnit

        ColumnLayout {
            Layout.preferredWidth: Math.max(Kirigami.Units.gridUnit * 18, page.width * 0.3)
            Layout.maximumWidth: Layout.preferredWidth
            Layout.fillWidth: false
            Layout.fillHeight: true
            spacing: Kirigami.Units.largeSpacing

            QQC2.Label {
                text: page.step ? i18nc("@info %1 current cut, %2 all cuts", "Cut %1 of %2", page.step.number, page.step.count) : ""
                color: Kirigami.Theme.disabledTextColor
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.5
            }
            QQC2.Label {
                Layout.fillWidth: true
                text: page.step ? page.step.sheetTitle : ""
                wrapMode: Text.Wrap
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.3
            }
            QQC2.Label {
                Layout.fillWidth: true
                text: page.step ? page.step.kind + (page.step.panel !== "" ? " · " + i18n("Panel %1", page.step.panel) : "") : ""
                wrapMode: Text.Wrap
                font.bold: true
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 2.5
                color: page.step && (page.step.rough || page.step.guideRail) ? "#e67e22" : Kirigami.Theme.textColor
            }
            QQC2.Label {
                Layout.fillWidth: true
                visible: text !== ""
                text: !page.step ? ""
                    : page.step.guideRail ? i18n("Not possible with the fence: mark the cut and use the guide rail.")
                    : page.step.farSide && page.step.takeOff !== "" ? i18nc("%1 width removed by a trim cut", "The edge to trim runs along the fence, %1 are cut off.", page.step.takeOff)
                    : page.step.farSide ? i18n("Remaining piece against the fence, the wanted piece is on the other side of the blade.")
                    : page.step.takeOff !== "" ? i18nc("%1 width removed by a trim cut", "Turn the piece: the edge to trim (%1) is at the blade.", page.step.takeOff)
                    : ""
                wrapMode: Text.Wrap
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.3
            }
            QQC2.Label {
                visible: page.measuring
                text: i18nc("@label", "Measure the width of the piece")
                color: Kirigami.Theme.disabledTextColor
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.5
            }
            RowLayout {
                visible: page.measuring
                QQC2.TextField {
                    id: measureField
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 9
                    horizontalAlignment: Text.AlignRight
                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 3
                    onTextEdited: page.measurements[page.stepIndex] = text
                    // Space, Enter, arrow and Page keys change the step, the others
                    // edit. With a modifier, Left and Right move the cursor.
                    Keys.onPressed: event => {
                        const plain = !(event.modifiers & (Qt.ShiftModifier | Qt.ControlModifier | Qt.AltModifier))
                        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_PageDown
                                || (event.key === Qt.Key_Right && plain)
                                || (event.key === Qt.Key_Space && ProjectController.unitSuffix === "mm")) {
                            if (page.measured.valid) {
                                page.next()
                            }
                            event.accepted = true
                        } else if (event.key === Qt.Key_PageUp || (event.key === Qt.Key_Left && plain)) {
                            page.previous()
                            event.accepted = true
                        } else if (event.key === Qt.Key_Down) {
                            page.nextPanel()
                            event.accepted = true
                        } else if (event.key === Qt.Key_Up) {
                            page.previousPanel()
                            event.accepted = true
                        }
                    }
                }
                QQC2.Label {
                    text: page.step ? "− " + page.step.deduct + " =" : ""
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 2
                }
            }
            QQC2.Label {
                Layout.fillWidth: true
                visible: page.measured !== null && page.measured.warning !== ""
                text: page.measured ? page.measured.warning : ""
                color: Kirigami.Theme.negativeTextColor
                wrapMode: Text.Wrap
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.3
            }
            QQC2.Label {
                visible: page.step && page.step.fence !== ""
                text: page.step && page.step.bar >= 0 ? i18nc("@label length stop on the saw", "Stop")
                    : page.step && page.step.guideRail ? i18nc("@label distance of the marked cut from the edge", "Mark at")
                    : page.step && page.step.trim ? i18nc("@label width removed by a trim cut", "Take off")
                    : i18nc("@label distance of the cut from the reference edge", "Fence")
                color: Kirigami.Theme.disabledTextColor
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.5
            }
            QQC2.Label {
                visible: page.step && page.step.fence !== ""
                text: page.measured ? (page.measured.valid ? page.measured.fence : "–") : (page.step ? page.step.fence : "")
                font.bold: true
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 5
            }
            QQC2.Label {
                text: page.step && page.step.bar >= 0 ? i18nc("@label name of the piece", "Part") : i18nc("@label length of the cut", "Length")
                color: Kirigami.Theme.disabledTextColor
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.5
            }
            QQC2.Label {
                text: page.step ? page.step.length : ""
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 3
            }
            QQC2.Label {
                visible: page.step && page.step.piece !== ""
                text: i18nc("@label size of the piece that is cut now", "Current piece")
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.5
            }
            QQC2.Label {
                visible: page.step && page.step.piece !== ""
                text: page.step ? page.step.piece : ""
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 2
            }
            Item {
                Layout.fillHeight: true
            }
            QQC2.ProgressBar {
                Layout.fillWidth: true
                from: 0
                to: Math.max(1, page.steps.length)
                value: page.stepIndex + 1
            }
            QQC2.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
                text: page.measuring ? i18n("Enter or Right: next cut · Left: previous · Down/Up: next/previous panel · Esc: close")
                                     : i18n("Space: next cut · Backspace: previous · Down/Up: next/previous panel · Esc: close")
            }
        }

        Item {
            id: viewArea
            Layout.fillWidth: true
            Layout.fillHeight: true

            readonly property bool isBar: page.step !== null && page.step.bar >= 0
            readonly property var sheet: page.step && !isBar ? ProjectController.resultSheets[page.step.sheet] : null
            readonly property real aspect: sheet ? sheet.aspect : 1

            BarView {
                visible: viewArea.isBar
                anchors.centerIn: parent
                width: parent.width
                height: Kirigami.Units.gridUnit * 6
                controller: ProjectController
                barIndex: page.step && viewArea.isBar ? page.step.bar : -1
                currentPiece: page.step && viewArea.isBar ? page.step.piece : -1
                textColor: Kirigami.Theme.textColor
                highlightColor: Kirigami.Theme.highlightColor
                fontPixelSize: Math.round(1.4 * (Kirigami.Theme.defaultFont.pixelSize > 0 ? Kirigami.Theme.defaultFont.pixelSize : Kirigami.Theme.defaultFont.pointSize * 4 / 3))
            }

            SheetView {
                visible: !viewArea.isBar
                anchors.centerIn: parent
                width: Math.min(parent.width, parent.height * viewArea.aspect)
                height: width / Math.max(0.1, viewArea.aspect)
                controller: ProjectController
                sheetIndex: page.step ? page.step.sheet : -1
                currentCut: page.step ? page.step.cut : -1
                interactive: false
                textColor: Kirigami.Theme.textColor
                highlightColor: Kirigami.Theme.highlightColor
                backgroundColor: Kirigami.Theme.backgroundColor
                fontPixelSize: Math.round(1.4 * (Kirigami.Theme.defaultFont.pixelSize > 0 ? Kirigami.Theme.defaultFont.pixelSize : Kirigami.Theme.defaultFont.pointSize * 4 / 3))
            }
        }
    }
}
