// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.persei8.kutlist

/// Project settings: optimizer options and materials. Opened from the menu.
Kirigami.Page {
    id: page

    title: i18nc("@title:window", "Project Settings")
    padding: 0

    header: QQC2.TabBar {
        id: tabBar
        QQC2.TabButton {
            text: i18nc("@title:tab", "Options")
            icon.name: "configure"
        }
        QQC2.TabButton {
            text: i18nc("@title:tab", "Materials")
            icon.name: "color-management"
        }
    }

    StackLayout {
        anchors.fill: parent
        currentIndex: tabBar.currentIndex

        OptionsView {}
        EditableTable {
            model: ProjectController.materials
            emptyText: i18n("No materials")
            emptyExplanation: i18n("Parts are only placed on sheets of the same material.")
        }
    }
}
