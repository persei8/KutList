// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.persei8.kutlist

/// Summary figures of the current solution.
Flow {
    id: root

    readonly property var stats: ProjectController.statistics

    spacing: Kirigami.Units.largeSpacing

    component Figure: ColumnLayout {
        property alias label: labelItem.text
        property alias value: valueItem.text
        property string toolTip
        spacing: 0
        QQC2.Label {
            id: valueItem
            font.bold: true
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.2
        }
        QQC2.Label {
            id: labelItem
            color: Kirigami.Theme.disabledTextColor
            font: Kirigami.Theme.smallFont
        }
        HoverHandler {
            id: hover
        }
        QQC2.ToolTip.visible: hover.hovered && toolTip.length > 0
        QQC2.ToolTip.text: toolTip
        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
    }

    Figure {
        label: i18nc("@label statistics", "Sheets")
        value: root.stats.sheets ?? 0
        toolTip: i18n("Total sheet area: %1", root.stats.sheetArea ?? "")
    }
    Figure {
        label: i18nc("@label statistics", "Parts")
        value: root.stats.parts ?? 0
        toolTip: i18n("Parts area: %1", root.stats.partsArea ?? "")
    }
    Figure {
        label: i18nc("@label statistics, share of the sheet area used by parts", "Usage")
        value: root.stats.usage ?? ""
    }
    Figure {
        label: i18nc("@label statistics, reusable remaining pieces", "Offcuts")
        value: root.stats.offcutArea ?? ""
        toolTip: i18n("%1 of the sheet area. Trim: %2, kerf and slivers: %3", root.stats.offcutPercent ?? "", root.stats.trimArea ?? "", root.stats.kerfArea ?? "")
    }
    Figure {
        label: i18nc("@label statistics", "Cuts")
        value: root.stats.cuts ?? 0
        toolTip: i18n("Total cut length: %1", root.stats.cutLength ?? "")
    }
    Figure {
        label: i18nc("@label statistics", "Cut length")
        value: root.stats.cutLength ?? ""
    }
    Figure {
        visible: (root.stats.roughCuts ?? 0) > 0
        label: i18nc("@label statistics, pre-cuts with the hand saw", "Rough cuts")
        value: root.stats.roughCuts ?? 0
        toolTip: i18n("Rough cut length: %1. Area lost to the inaccuracy allowance: %2", root.stats.roughCutLength ?? "", root.stats.toleranceArea ?? "")
    }
    Figure {
        label: i18nc("@label statistics, number of different fence positions", "Fence settings")
        value: root.stats.fenceSettings ?? 0
        toolTip: i18n("Number of different fence settings for the fine cuts. The fence is moved %1 times.", root.stats.fenceChanges ?? 0)
    }
    Figure {
        visible: (root.stats.guideRailCuts ?? 0) > 0
        label: i18nc("@label statistics, cuts that do not work with the rip fence", "Guide rail cuts")
        value: root.stats.guideRailCuts ?? 0
        toolTip: i18n("Cuts that are not possible with the limited fence width")
    }
    Figure {
        visible: (root.stats.usableOffcuts ?? 0) > 0
        label: i18nc("@label statistics, offcuts large enough to keep", "Usable offcuts")
        value: root.stats.usableOffcuts ?? 0
        toolTip: i18n("Area: %1. Bar offcuts to keep: %2", root.stats.usableOffcutArea ?? "", root.stats.usableBarOffcutLength ?? "")
    }
    Figure {
        visible: (root.stats.bars ?? 0) > 0
        label: i18nc("@label statistics, bars used for linear cutting", "Bars")
        value: root.stats.bars ?? 0
        toolTip: i18n("Total bar length: %1. Usage: %2", root.stats.barLength ?? "", root.stats.barUsage ?? "")
    }
    Figure {
        visible: (root.stats.bars ?? 0) > 0
        label: i18nc("@label statistics, share of bar length used by pieces", "Bar usage")
        value: root.stats.barUsage ?? ""
    }
    Figure {
        visible: root.stats.hasCost ?? false
        label: i18nc("@label statistics", "Cost")
        value: root.stats.totalCost ?? ""
        toolTip: i18n("Material: %1, edge banding: %2, bars: %3", root.stats.materialCost ?? "", root.stats.edgeBandCost ?? "", root.stats.linearCost ?? "")
    }
    Repeater {
        model: root.stats.edgeBands ?? []
        delegate: Figure {
            required property var modelData
            label: modelData.name
            value: modelData.length
            toolTip: i18n("Edge band length (finished part sizes, without overhang)")
        }
    }
}
