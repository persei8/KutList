// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQml.Models
import org.kde.kirigami as Kirigami
import io.github.persei8.kutlist

/// Spreadsheet-like editor for one of the project tables.
///
/// Keyboard: arrows move, typing or F2 starts editing, Enter commits and
/// moves down (adding a row at the end), Tab commits and moves right,
/// Escape cancels, Ctrl+C / Ctrl+V copy and paste tab separated cells,
/// Ctrl+D duplicates and Delete removes the selected rows.
ColumnLayout {
    id: root

    required property var model
    property bool highlightParts: false
    property string emptyText
    property string emptyExplanation

    spacing: 0

    function selectedRows() {
        const rows = []
        const indexes = table.selectionModel.selectedIndexes
        for (let i = 0; i < indexes.length; ++i) {
            if (rows.indexOf(indexes[i].row) < 0) {
                rows.push(indexes[i].row)
            }
        }
        const current = table.selectionModel.currentIndex
        if (rows.length === 0 && current.valid) {
            rows.push(current.row)
        }
        return rows.sort((a, b) => a - b)
    }

    function selectedColumns() {
        const cols = []
        const indexes = table.selectionModel.selectedIndexes
        for (let i = 0; i < indexes.length; ++i) {
            if (cols.indexOf(indexes[i].column) < 0) {
                cols.push(indexes[i].column)
            }
        }
        const current = table.selectionModel.currentIndex
        if (cols.length === 0 && current.valid) {
            cols.push(current.column)
        }
        return cols.sort((a, b) => a - b)
    }

    function setCurrent(row, column) {
        if (row < 0 || column < 0 || row >= table.rows || column >= table.columns) {
            return
        }
        const idx = table.index(row, column)
        table.selectionModel.setCurrentIndex(idx, ItemSelectionModel.ClearAndSelect)
        table.positionViewAtCell(Qt.point(column, row), TableView.Contain)
        table.forceActiveFocus()
    }

    function moveAfterEdit(row, column, key) {
        if (key === Qt.Key_Tab) {
            if (column + 1 < table.columns) {
                setCurrent(row, column + 1)
            } else {
                setCurrent(Math.min(row + 1, table.rows - 1), 0)
            }
            return
        }
        // Enter: next row. New rows are only added with the Add action.
        root.setCurrent(Math.min(row + 1, table.rows - 1), column)
    }

    // Moves down after Enter, unless the user already moved elsewhere (e.g. by clicking).
    function afterCommit(row, column) {
        if (table.currentRow === row && table.currentColumn === column) {
            moveAfterEdit(row, column, Qt.Key_Return)
        }
    }

    function addRow() {
        root.model.addRow()
        Qt.callLater(() => root.setCurrent(table.rows - 1, 1))
    }

    function deleteSelectedRows() {
        const rows = selectedRows()
        if (rows.length === 0) {
            return
        }
        const current = table.selectionModel.currentIndex
        root.model.removeRowList(rows)
        table.selectionModel.clear()
        if (table.rows > 0) {
            Qt.callLater(() => root.setCurrent(Math.min(rows[0], table.rows - 1), current.valid ? current.column : 0))
        }
    }

    // Grain: none → along length → along width → none.
    function cycleGrain(row, column) {
        const value = root.model.data(root.model.index(row, column), Qt.EditRole) ?? 0
        root.model.setColumnValue([row], column, (value + 1) % 3)
    }

    // Opens the edge dialog for the selected rows if the row is selected,
    // otherwise for that row alone.
    function editEdges(row) {
        const rows = selectedRows()
        edgeDialog.openFor(rows.indexOf(row) >= 0 ? rows : [row])
    }

    function copy() {
        root.model.copyCells(selectedRows(), selectedColumns())
    }

    function paste() {
        const current = table.selectionModel.currentIndex
        const rows = selectedRows()
        const cols = selectedColumns()
        const row = rows.length > 0 ? rows[0] : table.rows
        const col = cols.length > 0 ? cols[0] : (current.valid ? current.column : 1)
        const n = root.model.paste(row, col)
        if (n > 0) {
            applicationWindow().showPassiveNotification(i18np("Pasted 1 row", "Pasted %1 rows", n))
        }
    }

    Kirigami.Action {
        id: addAction
        text: i18nc("@action:button %1 is e.g. part", "Add %1", root.model.itemName)
        icon.name: "list-add"
        onTriggered: root.addRow()
    }
    Kirigami.Action {
        id: duplicateAction
        text: i18nc("@action:button", "Duplicate")
        icon.name: "edit-copy"
        enabled: table.rows > 0
        onTriggered: root.model.duplicateRows(root.selectedRows())
    }
    Kirigami.Action {
        id: swapAction
        text: i18nc("@action:button", "Swap Length and Width")
        icon.name: "object-rotate-right"
        visible: root.model.canSwapDimensions
        enabled: table.rows > 0
        displayHint: Kirigami.DisplayHint.IconOnly
        onTriggered: root.model.swapDimensions(root.selectedRows())
    }
    Kirigami.Action {
        id: copyAction
        text: i18nc("@action:button", "Copy")
        icon.name: "edit-copy"
        displayHint: Kirigami.DisplayHint.AlwaysHide
        enabled: table.rows > 0
        onTriggered: root.copy()
    }
    Kirigami.Action {
        id: pasteAction
        text: i18nc("@action:button", "Paste")
        icon.name: "edit-paste"
        displayHint: Kirigami.DisplayHint.AlwaysHide
        onTriggered: root.paste()
    }
    Kirigami.Action {
        id: deleteAction
        text: i18nc("@action:button", "Delete Rows")
        icon.name: "edit-delete"
        enabled: table.rows > 0
        onTriggered: root.deleteSelectedRows()
    }

    Kirigami.ActionToolBar {
        Layout.fillWidth: true
        Layout.margins: Kirigami.Units.smallSpacing
        actions: [addAction, duplicateAction, swapAction, deleteAction, copyAction, pasteAction]
    }

    Kirigami.Separator {
        Layout.fillWidth: true
    }

    QQC2.HorizontalHeaderView {
        id: header
        Layout.fillWidth: true
        syncView: table
        clip: true
        resizableColumns: true
        delegate: QQC2.Label {
            required property int index
            readonly property string title: root.model.columnTitle(index)
            readonly property string help: root.model.columnHelp(index)
            text: root.model.columnLabel(index)
            font.bold: true
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            padding: Kirigami.Units.smallSpacing
            HoverHandler {
                id: headerHover
            }
            // Full title when it is abbreviated or cut off, and a short help.
            QQC2.ToolTip.visible: headerHover.hovered && (truncated || text !== title || help.length > 0)
            QQC2.ToolTip.text: help.length > 0 ? title + "\n" + help : title
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            background: Rectangle {
                color: Kirigami.Theme.alternateBackgroundColor
                Kirigami.Separator {
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                }
            }
        }
    }

    TableView {
        id: table

        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        focus: true
        model: root.model
        boundsBehavior: Flickable.StopAtBounds
        resizableColumns: true
        alternatingRows: true
        selectionBehavior: TableView.SelectCells
        selectionMode: TableView.ExtendedSelection
        editTriggers: TableView.DoubleTapped | TableView.EditKeyPressed | TableView.AnyKeyPressed | TableView.SelectedTapped
        keyNavigationEnabled: true
        pointerNavigationEnabled: true
        selectionModel: ItemSelectionModel {}

        // Columns are as narrow as their header and contents allow. Free space
        // goes to the text columns (name, material, edge band). When space is
        // short, the text columns shrink first, then the others down to their
        // contents (cutting off the header); only below that the table scrolls.
        // Columns the user resized keep their width.

        // Measured widths per column, see measure(). Filled on demand, because
        // the widths are asked for often and measuring reads all rows.
        property var measured: ({})

        function measure(column) {
            let m = measured[column]
            if (!m) {
                // Whole pixels, so that the cells and their symbols sit on the
                // pixel grid; one more for the separator line.
                const padding = 2 * Kirigami.Units.smallSpacing + 1
                const floor = Kirigami.Units.gridUnit * (stretches(column) ? 4 : 2)
                const content = Math.ceil(Math.max(floor, root.model.contentWidth(column, Kirigami.Theme.defaultFont) + padding))
                const title = Math.ceil(headerMetrics.advanceWidth(root.model.columnLabel(column)) + padding)
                m = { content: content, natural: Math.max(content, title) }
                measured[column] = m
            }
            return m
        }
        function remeasure() {
            measured = {}
            forceLayout()
        }
        function naturalWidth(column) {
            return measure(column).natural
        }
        function stretches(column) {
            const k = root.model.columnKind(column)
            return k === "text" || k === "material" || k === "edgeband"
        }
        function minimumWidth(column) {
            const natural = naturalWidth(column)
            const k = root.model.columnKind(column)
            if (k === "grain" || k === "edges" || k === "bool") {
                return natural // icons and check boxes, the header must stay readable
            }
            return stretches(column) ? Math.min(natural, Kirigami.Units.gridUnit * 5) : measure(column).content
        }
        columnWidthProvider: column => {
            if (root.model.columnHidden(column)) {
                return 0
            }
            const w = explicitColumnWidth(column)
            if (w >= 0) {
                return Math.round(w)
            }
            let used = 0
            let stretchSum = 0
            let stretchSlack = 0
            let otherSlack = 0
            for (let c = 0; c < columns; ++c) {
                if (root.model.columnHidden(c)) {
                    continue
                }
                const e = explicitColumnWidth(c)
                if (e >= 0) {
                    used += e
                    continue
                }
                const n = naturalWidth(c)
                used += n
                if (stretches(c)) {
                    stretchSum += n
                    stretchSlack += n - minimumWidth(c)
                } else {
                    otherSlack += n - minimumWidth(c)
                }
            }
            const natural = naturalWidth(column)
            const slack = natural - minimumWidth(column)
            const extra = width - used - 1
            if (extra >= 0) {
                return stretches(column) && stretchSum > 0 ? Math.floor(natural + extra * natural / stretchSum) : natural
            }
            const deficit = -extra
            if (stretches(column)) {
                return Math.floor(natural - slack * Math.min(1, deficit / Math.max(1, stretchSlack)))
            }
            const rest = deficit - stretchSlack
            return rest <= 0 ? natural : Math.floor(natural - slack * Math.min(1, rest / Math.max(1, otherSlack)))
        }
        onWidthChanged: Qt.callLater(forceLayout)

        FontMetrics {
            id: headerMetrics
            font.family: Kirigami.Theme.defaultFont.family
            font.pointSize: Kirigami.Theme.defaultFont.pointSize
            font.bold: true
            onFontChanged: Qt.callLater(table.remeasure)
        }
        Connections {
            target: root.model
            function onDataChanged() {
                Qt.callLater(table.remeasure)
            }
            function onRowsInserted() {
                Qt.callLater(table.remeasure)
            }
            function onRowsRemoved() {
                Qt.callLater(table.remeasure)
            }
        }
        // Whole pixels, so that the grain and edge symbols are drawn crisply.
        rowHeightProvider: () => Math.round(Kirigami.Units.gridUnit * 1.7)

        QQC2.ScrollBar.vertical: QQC2.ScrollBar {}
        QQC2.ScrollBar.horizontal: QQC2.ScrollBar {}

        Keys.onPressed: event => {
            if (event.matches(StandardKey.Copy)) {
                root.copy()
                event.accepted = true
            } else if (event.matches(StandardKey.Paste)) {
                root.paste()
                event.accepted = true
            } else if (event.key === Qt.Key_Delete) {
                root.deleteSelectedRows()
                event.accepted = true
            } else if (event.key === Qt.Key_D && (event.modifiers & Qt.ControlModifier)) {
                root.model.duplicateRows(root.selectedRows())
                event.accepted = true
            } else if (root.model.columnKind(table.currentColumn) === "grain"
                       && (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter)) {
                root.cycleGrain(table.currentRow, table.currentColumn)
                event.accepted = true
            } else if (root.model.columnKind(table.currentColumn) === "edges"
                       && (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_F2)) {
                root.editEdges(table.currentRow)
                event.accepted = true
            } else if (event.key === Qt.Key_Space && root.model.columnKind(table.currentColumn) === "bool") {
                const idx = table.selectionModel.currentIndex
                root.model.setColumnValue([idx.row], idx.column, !root.model.data(idx))
                event.accepted = true
            }
        }

        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: eventPoint => {
                const cell = table.cellAtPosition(eventPoint.position, true)
                if (cell.x >= 0 && cell.y >= 0) {
                    const idx = table.index(cell.y, cell.x)
                    if (!table.selectionModel.isSelected(idx)) {
                        table.selectionModel.setCurrentIndex(idx, ItemSelectionModel.ClearAndSelect)
                    }
                }
                contextMenu.popup()
            }
        }

        delegate: Rectangle {
            id: cell

            required property int row
            required property int column
            required property bool selected
            required property bool current
            required property bool editing
            required property var model
            required property var display
            required property string kind
            required property string problem
            required property var warning
            required property var options
            required property int partIndex

            readonly property bool rowHighlighted: root.highlightParts && partIndex >= 0 && partIndex === ProjectController.highlightedPart
            readonly property bool hasWarning: typeof warning === "string" && warning.length > 0
            readonly property bool numeric: kind === "length" || kind === "integer" || kind === "number"

            implicitWidth: Kirigami.Units.gridUnit * 4
            implicitHeight: Kirigami.Units.gridUnit * 1.7

            color: {
                if (selected) {
                    return Qt.alpha(Kirigami.Theme.highlightColor, 0.35)
                }
                if (rowHighlighted) {
                    return Qt.alpha(Kirigami.Theme.focusColor, 0.25)
                }
                if (problem.length > 0 && column !== 0) {
                    return Kirigami.Theme.negativeBackgroundColor
                }
                if (hasWarning && column !== 0) {
                    return Kirigami.Theme.neutralBackgroundColor
                }
                if (kind === "readonly") {
                    return Kirigami.Theme.alternateBackgroundColor
                }
                return row % 2 ? Qt.tint(Kirigami.Theme.backgroundColor, Qt.alpha(Kirigami.Theme.textColor, 0.03)) : Kirigami.Theme.backgroundColor
            }
            border.width: current ? 2 : 0
            border.color: Kirigami.Theme.focusColor

            Kirigami.Separator {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                opacity: 0.4
            }
            Kirigami.Separator {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                opacity: 0.4
            }

            QQC2.Label {
                anchors.fill: parent
                anchors.leftMargin: Kirigami.Units.smallSpacing
                anchors.rightMargin: Kirigami.Units.smallSpacing
                visible: cell.kind !== "bool" && cell.kind !== "color" && cell.kind !== "grain" && cell.kind !== "edges" && !cell.editing
                text: cell.display ?? ""
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
                horizontalAlignment: cell.numeric ? Text.AlignRight : Text.AlignLeft
                color: cell.kind === "readonly" ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.textColor
            }

            // Color cells: a click opens the color picker; typing a name
            // or #rrggbb still works with the keyboard.
            QQC2.AbstractButton {
                id: colorButton
                anchors.fill: parent
                visible: cell.kind === "color" && !cell.editing
                focusPolicy: Qt.NoFocus
                hoverEnabled: true
                onClicked: {
                    root.setCurrent(cell.row, cell.column)
                    colorDialog.row = cell.row
                    colorDialog.column = cell.column
                    colorDialog.selectedColor = (cell.display ?? "").length > 0 ? cell.display : "#c87533"
                    colorDialog.open()
                }
                contentItem: RowLayout {
                    anchors.leftMargin: Kirigami.Units.smallSpacing
                    Rectangle {
                        Layout.leftMargin: Kirigami.Units.smallSpacing
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        color: cell.kind === "color" && (cell.display ?? "").length > 0 ? cell.display : "transparent"
                        border.color: colorButton.hovered ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                        border.width: 1
                    }
                    // Only the swatch is shown, no text.
                    Item {
                        Layout.fillWidth: true
                    }
                }
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.text: i18nc("@info:tooltip", "Click to choose a color")
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            }

            QQC2.CheckBox {
                anchors.centerIn: parent
                visible: cell.kind === "bool"
                checked: cell.kind === "bool" && cell.display === true
                focusPolicy: Qt.NoFocus
                onToggled: cell.model.edit = checked
            }

            // Grain and edges are shown as symbols; a click cycles the grain
            // or opens the edge dialog.
            QQC2.AbstractButton {
                id: symbolButton
                anchors.fill: parent
                visible: (cell.kind === "grain" || cell.kind === "edges") && !cell.editing
                focusPolicy: Qt.NoFocus
                hoverEnabled: true
                contentItem: Item {
                    GrainIcon {
                        x: Math.round((parent.width - width) / 2)
                        y: Math.round((parent.height - height) / 2)
                        visible: cell.kind === "grain"
                        grain: cell.kind === "grain" ? (cell.model.edit ?? 0) : 0
                        lineColor: symbolButton.hovered ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                    }
                    EdgesIcon {
                        x: Math.round((parent.width - width) / 2)
                        y: Math.round((parent.height - height) / 2)
                        visible: cell.kind === "edges"
                        sides: cell.kind === "edges" ? (cell.display ?? []) : []
                        lineColor: symbolButton.hovered ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                    }
                }
                onClicked: {
                    const row = cell.row
                    const column = cell.column
                    if (cell.kind === "grain") {
                        root.setCurrent(row, column)
                        root.cycleGrain(row, column)
                    } else {
                        root.editEdges(row)
                    }
                }
                QQC2.ToolTip.visible: hovered && cell.problem.length === 0 && !cell.hasWarning
                QQC2.ToolTip.text: cell.kind === "grain" ? i18nc("@info:tooltip %1 is the grain direction", "Grain: %1 (click to change)", cell.display ?? "") : i18nc("@info:tooltip", "Click to edit the edge banding")
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
            }

            HoverHandler {
                id: hover
                onHoveredChanged: {
                    if (!root.highlightParts) {
                        return
                    }
                    if (hovered) {
                        ProjectController.highlightedPart = cell.partIndex
                    } else if (ProjectController.highlightedPart === cell.partIndex) {
                        ProjectController.highlightedPart = -1
                    }
                }
            }

            QQC2.ToolTip.visible: hover.hovered && (problem.length > 0 || hasWarning)
            QQC2.ToolTip.text: problem.length > 0 ? problem : (hasWarning ? warning : "")
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

            TableView.editDelegate: FocusScope {
                id: editor

                readonly property bool isCombo: cell.kind === "edgeband" || cell.kind === "grain"

                anchors.fill: parent
                focus: true

                // Emitted when Enter is pressed in the editor.
                TableView.onCommit: {
                    if (!isCombo && loader.item) {
                        cell.model.edit = cell.kind === "material" ? loader.item.editText : loader.item.text
                        Qt.callLater(root.afterCommit, cell.row, cell.column)
                    }
                }

                Loader {
                    id: loader
                    anchors.fill: parent
                    focus: true
                    sourceComponent: editor.isCombo ? comboEditor : (cell.kind === "material" ? materialEditor : (cell.kind === "bool" || cell.kind === "readonly" || cell.kind === "edges" ? null : textEditor))
                    // The edge symbol has no inline editor: open the dialog instead.
                    Component.onCompleted: {
                        if (cell.kind === "edges") {
                            const row = cell.row
                            Qt.callLater(() => {
                                table.closeEditor()
                                root.editEdges(row)
                            })
                        }
                    }
                }

                Component {
                    id: textEditor
                    QQC2.TextField {
                        text: cell.model.edit ?? ""
                        focus: true
                        horizontalAlignment: cell.numeric ? Text.AlignRight : Text.AlignLeft
                        Component.onCompleted: {
                            selectAll()
                            forceActiveFocus()
                        }
                        Keys.onPressed: event => {
                            if (event.key === Qt.Key_Tab) {
                                const row = cell.row
                                const column = cell.column
                                cell.model.edit = text
                                table.closeEditor()
                                root.moveAfterEdit(row, column, event.key)
                                event.accepted = true
                            }
                        }
                    }
                }

                // Material: free text with the names used so far as suggestions.
                Component {
                    id: materialEditor
                    QQC2.ComboBox {
                        editable: true
                        model: cell.options
                        focus: true
                        popup.width: Math.max(width, Kirigami.Units.gridUnit * 12)
                        Component.onCompleted: {
                            editText = cell.model.edit ?? ""
                            contentItem.selectAll()
                            forceActiveFocus()
                        }
                        onActivated: index => {
                            const row = cell.row
                            const column = cell.column
                            cell.model.edit = textAt(index)
                            table.closeEditor()
                            root.setCurrent(row, column)
                        }
                        Keys.onPressed: event => {
                            if (event.key === Qt.Key_Tab) {
                                const row = cell.row
                                const column = cell.column
                                cell.model.edit = editText
                                table.closeEditor()
                                root.moveAfterEdit(row, column, event.key)
                                event.accepted = true
                            }
                        }
                    }
                }

                Component {
                    id: comboEditor
                    QQC2.ComboBox {
                        model: cell.options
                        currentIndex: cell.model.edit ?? 0
                        focus: true
                        popup.width: Math.max(width, Kirigami.Units.gridUnit * 12)
                        Component.onCompleted: {
                            forceActiveFocus()
                            popup.open()
                        }
                        onActivated: index => {
                            const row = cell.row
                            const column = cell.column
                            cell.model.edit = index
                            table.closeEditor()
                            root.setCurrent(row, column)
                        }
                    }
                }
            }
        }

        Kirigami.PlaceholderMessage {
            // Parent to the view itself, not to its contentItem: the content
            // of an empty table has no width, so the message would vanish.
            parent: table
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: table.rows === 0
            text: root.emptyText
            explanation: root.emptyExplanation
            helpfulAction: addAction
        }
    }

    QQC2.Menu {
        id: contextMenu
        QQC2.MenuItem {
            action: addAction
        }
        QQC2.MenuItem {
            action: duplicateAction
        }
        QQC2.MenuItem {
            action: swapAction
            visible: root.model.canSwapDimensions
            height: visible ? implicitHeight : 0
        }
        QQC2.MenuSeparator {}
        QQC2.MenuItem {
            action: copyAction
        }
        QQC2.MenuItem {
            action: pasteAction
        }
        QQC2.MenuSeparator {}
        QQC2.MenuItem {
            action: deleteAction
        }
    }

    EdgeDialog {
        id: edgeDialog
        model: root.model
    }

    ColorDialog {
        id: colorDialog
        property int row: -1
        property int column: -1
        title: i18nc("@title:window", "Choose Color")
        onAccepted: root.model.setColumnValue([row], column, selectedColor.toString())
    }
}
