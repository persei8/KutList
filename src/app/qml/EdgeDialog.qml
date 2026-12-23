// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.persei8.kutlist

/// Edge banding of one or several parts: one band type per side and the
/// option to subtract the band thickness.
Kirigami.Dialog {
    id: dialog

    required property var model
    property var rows: []
    readonly property bool multiple: rows.length > 1
    property var settings: ({})

    // With several rows the first entry keeps the current value of each row.
    readonly property var choices: multiple ? [i18nc("edge band choice for several parts", "(Keep)")].concat(ProjectController.edgeBandOptions) : ProjectController.edgeBandOptions
    readonly property int offset: multiple ? 1 : 0

    function openFor(rowList) {
        rows = rowList
        settings = model.edgeSettings(rowList[0])
        const edges = settings.edges ?? [0, 0, 0, 0]
        for (let i = 0; i < 4; ++i) {
            sideRepeater.itemAt(i).currentIndex = multiple ? 0 : edges[i]
        }
        subtractBox.checkState = multiple ? Qt.PartiallyChecked : (settings.subtract ? Qt.Checked : Qt.Unchecked)
        open()
    }

    function preview() {
        const out = []
        for (let i = 0; i < 4; ++i) {
            const item = sideRepeater.itemAt(i)
            const index = item ? item.currentIndex - offset : -1
            out.push(index > 0 ? "*" : "")
        }
        return out
    }

    title: multiple ? i18ncp("@title:window", "Edge Banding of 1 Part", "Edge Banding of %1 Parts", rows.length) : i18nc("@title:window", "Edge Banding")
    standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
    padding: Kirigami.Units.largeSpacing
    preferredWidth: Kirigami.Units.gridUnit * 24

    onAccepted: {
        const edges = []
        for (let i = 0; i < 4; ++i) {
            edges.push(sideRepeater.itemAt(i).currentIndex - offset)
        }
        const subtract = subtractBox.checkState === Qt.PartiallyChecked ? -1 : (subtractBox.checked ? 1 : 0)
        model.setEdgeSettings(rows, edges, subtract)
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        EdgesIcon {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
            Layout.preferredHeight: Kirigami.Units.gridUnit * 4
            sides: dialog.visible ? dialog.preview() : ["", "", "", ""]
        }

        GridLayout {
            columns: 2
            columnSpacing: Kirigami.Units.largeSpacing
            Layout.fillWidth: true

            Repeater {
                id: sideRepeater
                // Same order as the part edges: L1, L2, W1, W2.
                model: [
                    i18nc("@label:listbox edge L1, runs along the part length, left in the part symbol", "Edge L1 along the length (left)"),
                    i18nc("@label:listbox edge L2, runs along the part length, right in the part symbol", "Edge L2 along the length (right)"),
                    i18nc("@label:listbox edge W1, runs along the part width, at the bottom of the part symbol", "Edge W1 along the width (bottom)"),
                    i18nc("@label:listbox edge W2, runs along the part width, at the top of the part symbol", "Edge W2 along the width (top)")
                ]
                delegate: QQC2.ComboBox {
                    required property int index
                    required property string modelData
                    Layout.row: index
                    Layout.column: 1
                    Layout.fillWidth: true
                    model: dialog.choices
                    Accessible.name: modelData
                }
            }
            Repeater {
                model: sideRepeater.model
                delegate: ColumnLayout {
                    required property int index
                    required property string modelData
                    Layout.row: index
                    Layout.column: 0
                    spacing: 0
                    QQC2.Label {
                        text: modelData
                    }
                    QQC2.Label {
                        visible: !dialog.multiple
                        text: (index < 2 ? dialog.settings.length : dialog.settings.width) + " " + ProjectController.unitSuffix
                        color: Kirigami.Theme.disabledTextColor
                        font: Kirigami.Theme.smallFont
                    }
                }
            }
        }

        QQC2.CheckBox {
            id: subtractBox
            text: i18nc("@option:check", "Subtract the band thickness from the part size")
            tristate: dialog.multiple
        }
    }
}
