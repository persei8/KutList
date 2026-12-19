// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.persei8.kutlist

Kirigami.ScrollablePage {
    id: page

    required property Kirigami.Action optimizeAction
    required property Kirigami.Action workshopAction
    required property Kirigami.Action exportPdfAction
    property real zoom: 1.0

    title: i18nc("@title:window result side of the main window", "Cutting Plan")

    readonly property Kirigami.Action cancelAction: Kirigami.Action {
        text: i18nc("@action:button", "Cancel")
        icon.name: "process-stop"
        visible: ProjectController.busy
        onTriggered: ProjectController.cancel()
    }
    readonly property Kirigami.Action zoomInAction: Kirigami.Action {
        text: i18nc("@action:button", "Zoom In")
        icon.name: "zoom-in"
        displayHint: Kirigami.DisplayHint.IconOnly
        shortcut: StandardKey.ZoomIn
        enabled: ProjectController.hasSolution && page.zoom < 4
        onTriggered: page.zoom = Math.min(4, page.zoom * 1.25)
    }
    readonly property Kirigami.Action zoomOutAction: Kirigami.Action {
        text: i18nc("@action:button", "Zoom Out")
        icon.name: "zoom-out"
        displayHint: Kirigami.DisplayHint.IconOnly
        shortcut: StandardKey.ZoomOut
        enabled: ProjectController.hasSolution && page.zoom > 0.3
        onTriggered: page.zoom = Math.max(0.3, page.zoom / 1.25)
    }
    readonly property Kirigami.Action cutOrderAction: Kirigami.Action {
        text: i18nc("@action:button", "Show Cut Order")
        icon.name: "format-list-ordered"
        checkable: true
        displayHint: Kirigami.DisplayHint.AlwaysHide
    }

    actions: [optimizeAction, cancelAction, workshopAction, exportPdfAction, zoomInAction, zoomOutAction, cutOrderAction]

    header: ColumnLayout {
        spacing: 0

        QQC2.ProgressBar {
            Layout.fillWidth: true
            visible: ProjectController.busy
            from: 0
            to: 1
            value: ProjectController.progress
            indeterminate: ProjectController.progress <= 0
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            visible: ProjectController.hasSolution && ProjectController.solutionOutdated && !ProjectController.busy
            type: Kirigami.MessageType.Information
            text: i18n("The input has changed since the last optimization.")
            actions: [page.optimizeAction]
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            visible: ProjectController.unplacedParts.length > 0
            type: Kirigami.MessageType.Warning
            text: {
                const list = ProjectController.unplacedParts
                const names = list.map(u => u.count > 1 ? i18nc("%1 count, %2 name, %3 size", "%1 × %2 (%3)", u.count, u.name, u.size) : i18nc("%1 name, %2 size", "%1 (%2)", u.name, u.size))
                return i18np("1 part could not be placed: %2. It is marked in the parts table.", "%1 parts could not be placed: %2. They are marked in the parts table.", ProjectController.statistics.unplaced ?? 0, names.join(", "))
            }
        }

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            visible: (ProjectController.statistics.oversized ?? 0) > 0
            type: Kirigami.MessageType.Warning
            text: i18np("1 part is larger than the table saw limit and has to be cut with the hand saw. It is marked in the parts table and in the plan.",
                        "%1 parts are larger than the table saw limit and have to be cut with the hand saw. They are marked in the parts table and in the plan.",
                        ProjectController.statistics.oversized ?? 0)
        }

        StatisticsBar {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: ProjectController.hasSolution
        }

        Kirigami.Separator {
            Layout.fillWidth: true
            visible: ProjectController.hasSolution
        }
    }

    ListView {
        id: list
        model: ProjectController.resultSheets
        spacing: Kirigami.Units.largeSpacing
        topMargin: Kirigami.Units.largeSpacing
        bottomMargin: Kirigami.Units.largeSpacing
        reuseItems: false

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: !ProjectController.hasSolution
            icon.name: "transform-crop"
            text: ProjectController.busy ? i18n("Optimizing…") : i18n("No cutting plan yet")
            explanation: ProjectController.busy ? "" : i18n("Enter parts and stock sheets, then press Optimize.")
            helpfulAction: ProjectController.busy ? null : page.optimizeAction
        }

        delegate: ColumnLayout {
            id: sheetDelegate

            required property var modelData
            required property int index

            width: list.width
            spacing: Kirigami.Units.smallSpacing

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                Kirigami.Heading {
                    level: 4
                    text: i18nc("@title %1 number, %2 sheet name", "Sheet %1: %2", sheetDelegate.index + 1, sheetDelegate.modelData.name)
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                QQC2.Label {
                    text: {
                        const d = sheetDelegate.modelData
                        const parts = [d.size]
                        if (d.material.length > 0) {
                            parts.push(d.material)
                        }
                        parts.push(i18np("1 part", "%1 parts", d.parts))
                        parts.push(i18np("1 cut", "%1 cuts", d.cuts))
                        parts.push(i18nc("usage percentage", "%1 % used", (d.usage * 100).toFixed(1)))
                        return parts.join(" · ")
                    }
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideLeft
                }
            }

            Flickable {
                id: flick
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                readonly property real baseWidth: list.width - Kirigami.Units.largeSpacing * 2
                Layout.preferredHeight: Math.min(sheetView.height, list.height * 0.9)
                contentWidth: sheetView.width
                contentHeight: sheetView.height
                clip: true
                interactive: page.zoom > 1
                boundsBehavior: Flickable.StopAtBounds
                QQC2.ScrollBar.horizontal: QQC2.ScrollBar {}

                SheetView {
                    id: sheetView
                    controller: ProjectController
                    sheetIndex: sheetDelegate.index
                    width: flick.baseWidth * page.zoom
                    height: width / Math.max(0.1, sheetDelegate.modelData.aspect)
                    textColor: Kirigami.Theme.textColor
                    highlightColor: Kirigami.Theme.highlightColor
                    backgroundColor: Kirigami.Theme.backgroundColor
                    fontPixelSize: Math.max(8, Kirigami.Theme.smallFont.pixelSize > 0 ? Kirigami.Theme.smallFont.pixelSize : 11)
                    showCutOrder: cutOrderAction.checked

                    QQC2.ToolTip.visible: hoverText.length > 0
                    QQC2.ToolTip.text: hoverText
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
            }
        }
    }
}
