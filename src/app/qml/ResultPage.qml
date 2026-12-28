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
    required property Kirigami.Action settingsAction
    required property Kirigami.Action mainMenuAction
    property real zoom: 1.0
    // Labels in the plans: a bit larger than the default font, the theme's
    // small font is too small to read on the sheets.
    readonly property real planFontSize: Math.round(1.15 * (Kirigami.Theme.defaultFont.pixelSize > 0
                                                             ? Kirigami.Theme.defaultFont.pixelSize
                                                             : Kirigami.Theme.defaultFont.pointSize * 4 / 3))

    title: i18nc("@title:window result side of the main window", "Cutting Plan")

    // Optimizer options that are changed often, as a drop-down next to Optimize.
    function opt(key) {
        ProjectController.revision
        return ProjectController.option(key)
    }
    readonly property var goalNames: [i18nc("optimization goal", "Least waste"), i18nc("optimization goal", "Fewest cuts"), i18nc("optimization goal", "Fewest fence changes")]
    readonly property var firstCutNames: [i18nc("first cut direction", "Automatic"), i18nc("first cut direction", "Along the sheet length (rip)"), i18nc("first cut direction", "Across the sheet (cross cut)")]

    // A menu entry that selects one value of an optimizer option, shown as a
    // radio button (exclusive within its ButtonGroup).
    component OptionItem: QQC2.MenuItem {
        id: optionItem
        required property string key
        required property int value
        checkable: true
        checked: page.opt(key) == value
        onTriggered: ProjectController.setOption(key, value)
        Connections {
            target: optionItem.menu
            function onAboutToShow() {
                optionItem.checked = page.opt(optionItem.key) == optionItem.value
            }
        }
    }
    component MenuSection: Kirigami.Heading {
        level: 5
        leftPadding: Kirigami.Units.largeSpacing
        rightPadding: Kirigami.Units.largeSpacing
        topPadding: Kirigami.Units.smallSpacing
        bottomPadding: Kirigami.Units.smallSpacing
        opacity: 0.7
    }

    // Optimize as a split button: the arrow opens the goal and first cut choices.
    readonly property Kirigami.Action optimizeSplitAction: Kirigami.Action {
        text: page.optimizeAction.text
        icon.name: page.optimizeAction.icon.name
        enabled: page.optimizeAction.enabled
        onTriggered: page.optimizeAction.trigger()
        displayComponent: Component {
            Row {
                spacing: 0
                QQC2.ToolButton {
                    anchors.verticalCenter: parent.verticalCenter
                    action: page.optimizeAction
                    display: QQC2.AbstractButton.TextBesideIcon
                    QQC2.ToolTip.text: page.optimizeAction.tooltip
                    QQC2.ToolTip.visible: hovered && page.optimizeAction.tooltip.length > 0
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
                QQC2.ToolButton {
                    id: arrowButton
                    anchors.verticalCenter: parent.verticalCenter
                    icon.name: "arrow-down"
                    text: i18nc("@action:button", "Optimization Settings")
                    display: QQC2.AbstractButton.IconOnly
                    down: optionsMenu.visible || pressed
                    onClicked: optionsMenu.visible ? optionsMenu.close() : optionsMenu.popup(arrowButton, 0, arrowButton.height)
                    QQC2.ToolTip.text: i18nc("@info:tooltip %1 goal, %2 first cut", "Goal: %1\nFirst cut: %2", page.goalNames[page.opt("objective")] ?? "", page.firstCutNames[page.opt("firstCut")] ?? "")
                    QQC2.ToolTip.visible: hovered && !optionsMenu.visible
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                    QQC2.ButtonGroup { id: goalGroup }
                    QQC2.ButtonGroup { id: firstCutGroup }

                    QQC2.Menu {
                        id: optionsMenu
                        MenuSection { text: i18nc("@title:menu", "Goal") }
                        OptionItem { key: "objective"; value: 0; text: page.goalNames[0]; QQC2.ButtonGroup.group: goalGroup }
                        OptionItem { key: "objective"; value: 1; text: page.goalNames[1]; QQC2.ButtonGroup.group: goalGroup }
                        OptionItem { key: "objective"; value: 2; text: page.goalNames[2]; QQC2.ButtonGroup.group: goalGroup }
                        QQC2.MenuSeparator {}
                        MenuSection { text: i18nc("@title:menu", "First Cut") }
                        OptionItem { key: "firstCut"; value: 0; text: page.firstCutNames[0]; QQC2.ButtonGroup.group: firstCutGroup }
                        OptionItem { key: "firstCut"; value: 1; text: page.firstCutNames[1]; QQC2.ButtonGroup.group: firstCutGroup }
                        OptionItem { key: "firstCut"; value: 2; text: page.firstCutNames[2]; QQC2.ButtonGroup.group: firstCutGroup }
                    }
                }
            }
        }
    }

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
    readonly property Kirigami.Action stockAction: Kirigami.Action {
        text: i18nc("@action:button", "Take Offcuts into Stock…")
        icon.name: "archive-insert"
        displayHint: Kirigami.DisplayHint.IconOnly
        enabled: ProjectController.hasSolution && !ProjectController.solutionOutdated && !ProjectController.busy
        onTriggered: stockDialog.open()
    }
    readonly property Kirigami.Action cutOrderAction: Kirigami.Action {
        text: i18nc("@action:button", "Show Cut Order")
        icon.name: "format-list-ordered"
        displayHint: Kirigami.DisplayHint.IconOnly
        checkable: true
    }

    // Part colours, one of the ColorScheme values; exclusive in the group.
    readonly property QQC2.ActionGroup colorGroup: QQC2.ActionGroup {}
    readonly property QQC2.ActionGroup sheetPaletteGroup: QQC2.ActionGroup {}
    component ColorAction: Kirigami.Action {
        required property int scheme
        checkable: true
        checked: ProjectController.colorScheme === scheme
        onTriggered: ProjectController.colorScheme = scheme
        QQC2.ActionGroup.group: page.colorGroup
    }
    // Colours of the sheets, one of the SheetPalette values.
    component SheetPaletteAction: Kirigami.Action {
        required property int palette
        checkable: true
        checked: ProjectController.sheetPalette === palette
        onTriggered: ProjectController.sheetPalette = palette
        QQC2.ActionGroup.group: page.sheetPaletteGroup
    }
    readonly property Kirigami.Action colorsAction: Kirigami.Action {
        text: i18nc("@action:button part colours in the plan", "Colors")
        tooltip: i18nc("@info:tooltip", "Colors of the parts, sheets and bars in the plan and in exports")
        icon.name: "color-management"
        children: [
            ColorAction { scheme: 0; text: i18nc("@item:inmenu part colours", "Standard") },
            ColorAction { scheme: 1; text: i18nc("@item:inmenu part colours", "Basic Colors") },
            ColorAction { scheme: 2; text: i18nc("@item:inmenu part colours", "Muted") },
            ColorAction { scheme: 3; text: i18nc("@item:inmenu part colours", "Pastel") },
            ColorAction { scheme: 4; text: i18nc("@item:inmenu part colours", "Vivid") },
            ColorAction { scheme: 5; text: i18nc("@item:inmenu part colours", "By Material") },
            Kirigami.Action { separator: true },
            SheetPaletteAction { palette: 0; text: i18nc("@item:inmenu colours of the sheets and bars", "Sheets and Bars: Quiet") },
            SheetPaletteAction { palette: 1; text: i18nc("@item:inmenu colours of the sheets and bars", "Sheets and Bars: Natural") },
            SheetPaletteAction { palette: 2; text: i18nc("@item:inmenu colours of the sheets and bars", "Sheets and Bars: Strong") }
        ]
    }

    actions: [optimizeSplitAction, settingsAction, cancelAction, workshopAction, exportPdfAction, mainMenuAction]

    Kirigami.PromptDialog {
        id: stockDialog
        title: i18nc("@title:window", "Take Offcuts into Stock")
        subtitle: i18np("1 offcut of this plan is large enough to keep. It is added to the stock with priority −1, so it is used first.",
                        "%1 offcuts of this plan are large enough to keep. They are added to the stock with priority −1, so they are used first.",
                        visible ? ProjectController.usableOffcutCount() : 0)
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        QQC2.CheckBox {
            id: consumeCheck
            text: i18nc("@option:check", "Remove the used sheets and bars from the stock")
            checked: true
        }
        onAccepted: ProjectController.takeIntoStock(consumeCheck.checked)
    }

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

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            visible: ProjectController.unplacedLinearParts.length > 0
            type: Kirigami.MessageType.Warning
            text: {
                const list = ProjectController.unplacedLinearParts
                const names = list.map(u => u.count > 1 ? i18nc("%1 count, %2 name, %3 size", "%1 × %2 (%3)", u.count, u.name, u.size) : i18nc("%1 name, %2 size", "%1 (%2)", u.name, u.size))
                return i18np("1 bar part could not be placed: %2. It is marked in the bar parts table.", "%1 bar parts could not be placed: %2. They are marked in the bar parts table.", ProjectController.statistics.barUnplaced ?? 0, names.join(", "))
            }
        }

        // Statistics on the left, tools for viewing the plan on the right.
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: ProjectController.hasSolution
            spacing: Kirigami.Units.largeSpacing

            StatisticsBar {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
            }

            Kirigami.ActionToolBar {
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: maximumContentWidth
                Layout.maximumWidth: maximumContentWidth
                actions: [page.colorsAction, page.cutOrderAction, page.stockAction, page.zoomOutAction, page.zoomInAction]
            }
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

        footer: ColumnLayout {
            width: list.width
            visible: ProjectController.resultBars.length > 0
            spacing: Kirigami.Units.smallSpacing

            Kirigami.Heading {
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.topMargin: Kirigami.Units.largeSpacing
                level: 3
                text: i18nc("@title linear cutting", "Bars")
            }
            Repeater {
                model: ProjectController.resultBars
                delegate: ColumnLayout {
                    id: barDelegate
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    Layout.leftMargin: Kirigami.Units.largeSpacing
                    Layout.rightMargin: Kirigami.Units.largeSpacing
                    spacing: 0
                    RowLayout {
                        Layout.fillWidth: true
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: i18nc("@title %1 number, %2 bar name", "Bar %1: %2", barDelegate.index + 1, barDelegate.modelData.name)
                            elide: Text.ElideRight
                        }
                        QQC2.Label {
                            text: {
                                const d = barDelegate.modelData
                                const parts = [d.length]
                                if (d.material.length > 0) {
                                    parts.push(d.material)
                                }
                                parts.push(i18np("1 piece", "%1 pieces", d.pieces))
                                parts.push(i18nc("remaining length of a bar", "offcut %1", d.offcut))
                                parts.push(i18nc("usage percentage", "%1 % used", d.usage))
                                return parts.join(" · ")
                            }
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                    BarView {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 4
                        controller: ProjectController
                        barIndex: barDelegate.index
                        textColor: Kirigami.Theme.textColor
                        highlightColor: Kirigami.Theme.highlightColor
                        fontPixelSize: page.planFontSize
                    }
                }
            }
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
                        parts.push(i18nc("usage percentage", "%1 % used", d.usage))
                        return parts.join(" · ")
                    }
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideLeft
                }
            }

            Flickable {
                id: flick
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                readonly property real availableWidth: list.width - Kirigami.Units.largeSpacing * 2
                readonly property real maxHeight: list.height * 0.85
                // At zoom 100 % the whole sheet fits into the width and the
                // visible height, also for portrait sheets.
                readonly property real baseWidth: Math.max(Kirigami.Units.gridUnit * 4, Math.min(availableWidth, maxHeight * Math.max(0.1, sheetDelegate.modelData.aspect)))
                Layout.preferredWidth: Math.min(sheetView.width, availableWidth)
                Layout.fillWidth: false
                Layout.preferredHeight: Math.min(sheetView.height, maxHeight)
                contentWidth: sheetView.width
                contentHeight: sheetView.height
                clip: true
                readonly property bool scrollsX: contentWidth > width + 1
                readonly property bool scrollsY: contentHeight > height + 1
                // Only take the mouse wheel when the zoomed sheet really
                // scrolls in that direction; otherwise the page scrolls.
                interactive: scrollsX || scrollsY
                flickableDirection: scrollsX && scrollsY ? Flickable.HorizontalAndVerticalFlick : (scrollsX ? Flickable.HorizontalFlick : Flickable.VerticalFlick)
                boundsBehavior: Flickable.StopAtBounds
                QQC2.ScrollBar.horizontal: QQC2.ScrollBar {
                    policy: flick.scrollsX ? QQC2.ScrollBar.AsNeeded : QQC2.ScrollBar.AlwaysOff
                }
                QQC2.ScrollBar.vertical: QQC2.ScrollBar {
                    policy: flick.scrollsY ? QQC2.ScrollBar.AsNeeded : QQC2.ScrollBar.AlwaysOff
                }

                SheetView {
                    id: sheetView
                    controller: ProjectController
                    sheetIndex: sheetDelegate.index
                    width: flick.baseWidth * page.zoom
                    height: width / Math.max(0.1, sheetDelegate.modelData.aspect)
                    textColor: Kirigami.Theme.textColor
                    highlightColor: Kirigami.Theme.highlightColor
                    backgroundColor: Kirigami.Theme.backgroundColor
                    fontPixelSize: page.planFontSize
                    showCutOrder: cutOrderAction.checked
                    hoverSuspended: list.moving || flick.moving

                    // Own tooltip per sheet at the mouse: the attached
                    // ToolTip is shared by all sheets and lost its text.
                    QQC2.ToolTip {
                        parent: sheetView
                        visible: sheetView.hoverText.length > 0
                        text: sheetView.hoverText
                        delay: Kirigami.Units.toolTipDelay
                        x: Math.min(sheetView.hoverPosition.x + Kirigami.Units.gridUnit, sheetView.width - width)
                        y: sheetView.hoverPosition.y + Kirigami.Units.gridUnit
                    }
                }
            }
        }
    }
}
