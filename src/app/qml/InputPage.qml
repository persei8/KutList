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
        // Tabs keep their natural width; the bar scrolls when the panel is narrow.
        Component.onCompleted: {
            for (let i = 0; i < count; ++i) {
                itemAt(i).width = Qt.binding(() => Math.max(itemAt(i).implicitWidth, tabBar.width / tabBar.count))
            }
        }
        QQC2.TabButton {
            text: i18nc("@title:tab", "Parts")
            icon.name: "view-list-details"
        }
        QQC2.TabButton {
            text: i18nc("@title:tab", "Stock Sheets")
            icon.name: "view-grid"
        }
        QQC2.TabButton {
            text: i18nc("@title:tab pieces cut from bars (1D)", "Bar Parts")
            icon.name: "format-list-unordered"
        }
        QQC2.TabButton {
            text: i18nc("@title:tab bars, battens and beams in stock (1D)", "Bar Stock")
            icon.name: "view-list-text"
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
            model: ProjectController.linearParts
            emptyText: i18n("No bar parts")
            emptyExplanation: i18n("Pieces to cut from bars, battens or beams (linear cutting). Only the length matters.")
        }
        EditableTable {
            model: ProjectController.linearStock
            emptyText: i18n("No bars in stock")
            emptyExplanation: i18n("Bars, battens or beams you have in stock, with their length. A quantity of ∞ means unlimited.")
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
