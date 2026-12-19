// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.persei8.kutlist

/// Lets the user assign CSV columns to part or stock sheet fields before importing.
Kirigami.Dialog {
    id: dialog

    property url fileUrl
    property string target: "parts" // or "sheets"
    property var preview: ({})
    property var mapping: []
    readonly property var delimiters: ["auto", ";", ",", "tab", "|"]

    title: target === "sheets" ? i18nc("@title:window", "Import Stock Sheets from CSV") : i18nc("@title:window", "Import Parts from CSV")
    preferredWidth: Kirigami.Units.gridUnit * 50
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Cancel

    customFooterActions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Import")
            icon.name: "document-import"
            enabled: dialog.preview.ok === true && dialog.mapping.indexOf(2) >= 0 && dialog.mapping.indexOf(3) >= 0
            onTriggered: {
                const d = delimiterBox.currentIndex === 0 ? (dialog.preview.delimiter ?? "") : dialog.delimiters[delimiterBox.currentIndex]
                if (ProjectController.importCsv(dialog.fileUrl, d, dialog.mapping, headerCheck.checked, dialog.target) > 0) {
                    dialog.close()
                }
            }
        }
    ]

    function reload() {
        const d = delimiterBox.currentIndex <= 0 ? "" : delimiters[delimiterBox.currentIndex]
        preview = ProjectController.csvPreview(fileUrl, d)
        mapping = preview.mapping ?? []
        headerCheck.checked = preview.hasHeader ?? false
    }

    onOpened: {
        delimiterBox.currentIndex = 0
        reload()
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: dialog.preview.ok === false
            type: Kirigami.MessageType.Error
            text: dialog.preview.error ?? ""
        }

        RowLayout {
            QQC2.Label {
                text: i18nc("@label:listbox", "Separator:")
            }
            QQC2.ComboBox {
                id: delimiterBox
                model: [i18nc("csv separator", "Detect"), i18nc("csv separator", "Semicolon"), i18nc("csv separator", "Comma"), i18nc("csv separator", "Tab"), i18nc("csv separator", "Pipe")]
                onActivated: dialog.reload()
            }
            QQC2.CheckBox {
                id: headerCheck
                text: i18nc("@option:check", "First row is a header")
            }
            Item {
                Layout.fillWidth: true
            }
            QQC2.Label {
                text: i18np("1 row", "%1 rows", dialog.preview.rows ?? 0)
                color: Kirigami.Theme.disabledTextColor
            }
        }

        QQC2.Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: dialog.target === "sheets"
                  ? i18n("Assign a field to each column. Length and width are required and use the project unit (%1). Unknown materials are created by name; a quantity of 0 or ∞ means unlimited.", ProjectController.unitSuffix)
                  : i18n("Assign a field to each column. Length and width are required and use the project unit (%1). Unknown materials and edge bands are created by name.", ProjectController.unitSuffix)
        }

        QQC2.ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 14
            contentWidth: grid.implicitWidth

            GridLayout {
                id: grid
                columns: Math.max(1, dialog.preview.columns ?? 1)
                rowSpacing: Kirigami.Units.smallSpacing
                columnSpacing: Kirigami.Units.smallSpacing

                Repeater {
                    model: dialog.preview.columns ?? 0
                    delegate: QQC2.ComboBox {
                        required property int index
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 8
                        model: dialog.preview.fieldNames ?? []
                        currentIndex: dialog.mapping[index] ?? 0
                        onActivated: i => {
                            const m = dialog.mapping.slice()
                            m[index] = i
                            dialog.mapping = m
                        }
                    }
                }

                Repeater {
                    model: {
                        const cells = []
                        const rows = dialog.preview.preview ?? []
                        for (let r = 0; r < rows.length; ++r) {
                            for (let c = 0; c < rows[r].length; ++c) {
                                cells.push({ text: rows[r][c], header: r === 0 && headerCheck.checked })
                            }
                        }
                        return cells
                    }
                    delegate: QQC2.Label {
                        required property var modelData
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 8
                        text: modelData.text
                        font.bold: modelData.header
                        elide: Text.ElideRight
                    }
                }
            }
        }
    }
}
