// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

/// Sets one column of all selected rows to the same value.
Kirigami.Dialog {
    id: dialog

    required property var model
    property var rows: []
    readonly property var columns: model.bulkEditableColumns()
    readonly property int column: columns[columnBox.currentIndex] ?? -1
    readonly property string kind: column >= 0 ? model.columnKind(column) : "text"
    readonly property bool isCombo: kind === "material" || kind === "edgeband" || kind === "grain"

    title: i18ncp("@title:window", "Change 1 Row", "Change %1 Rows", rows.length)
    standardButtons: Kirigami.Dialog.Apply | Kirigami.Dialog.Cancel
    padding: Kirigami.Units.largeSpacing
    preferredWidth: Kirigami.Units.gridUnit * 22

    onApplied: {
        let value
        if (isCombo) {
            value = valueCombo.currentIndex
        } else if (kind === "bool") {
            value = valueCheck.checked
        } else {
            value = valueField.text
        }
        model.setColumnValue(rows, column, value)
        close()
    }

    onOpened: valueField.text = ""

    Kirigami.FormLayout {
        QQC2.ComboBox {
            id: columnBox
            Kirigami.FormData.label: i18nc("@label:listbox", "Column:")
            model: dialog.columns.map(c => dialog.model.columnTitle(c))
        }
        QQC2.ComboBox {
            id: valueCombo
            visible: dialog.isCombo
            Kirigami.FormData.label: i18nc("@label:listbox", "New value:")
            model: dialog.isCombo ? dialog.model.columnOptions(dialog.column) : []
        }
        QQC2.CheckBox {
            id: valueCheck
            visible: dialog.kind === "bool"
            Kirigami.FormData.label: i18nc("@label:checkbox", "New value:")
        }
        QQC2.TextField {
            id: valueField
            visible: !dialog.isCombo && dialog.kind !== "bool"
            Kirigami.FormData.label: i18nc("@label:textbox", "New value:")
            onAccepted: dialog.applied()
        }
    }
}
