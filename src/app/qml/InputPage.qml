// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.persei8.kutlist

Kirigami.Page {
    id: page

    required property Kirigami.Action undoAction
    required property Kirigami.Action redoAction
    required property Kirigami.Action importAction

    title: i18nc("@title:window input side of the main window", "Input")
    padding: 0

    actions: [
        undoAction,
        redoAction,
        importAction
    ]

    header: QQC2.TabBar {
        id: tabBar
        QQC2.TabButton {
            text: i18nc("@title:tab", "Parts")
            icon.name: "view-list-details"
        }
        QQC2.TabButton {
            text: i18nc("@title:tab", "Stock Sheets")
            icon.name: "view-grid"
        }
        QQC2.TabButton {
            text: i18nc("@title:tab", "Edge Bands")
            icon.name: "format-border-set-external"
        }
        QQC2.TabButton {
            text: i18nc("@title:tab", "Materials")
            icon.name: "color-management"
        }
        QQC2.TabButton {
            text: i18nc("@title:tab", "Options")
            icon.name: "configure"
        }
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: tabBar.currentIndex

        EditableTable {
            model: ProjectController.parts
            highlightParts: true
            emptyText: i18n("No parts yet")
            emptyExplanation: i18n("Add parts with the button above, paste them from a spreadsheet, or import a CSV file.")
        }
        EditableTable {
            model: ProjectController.sheets
            emptyText: i18n("No stock sheets")
            emptyExplanation: i18n("Add the raw sheets you have in stock. A quantity of ∞ means unlimited.")
        }
        EditableTable {
            model: ProjectController.edgeBands
            emptyText: i18n("No edge bands")
            emptyExplanation: i18n("Edge band types with thickness and machining allowance. Parts reference them per side.")
        }
        EditableTable {
            model: ProjectController.materials
            emptyText: i18n("No materials")
            emptyExplanation: i18n("Parts are only placed on sheets of the same material.")
        }
        OptionsView {}
    }
}
