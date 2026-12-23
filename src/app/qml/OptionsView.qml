// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import io.github.persei8.kutlist

/// One page of the project settings (see the settings modules in Main.qml),
/// laid out like the configuration pages of other KDE applications.
Kirigami.ScrollablePage {
    id: root

    /// general, saw, precut, optimization, offcuts or edges
    required property string section

    // Re-read values whenever the project changes (undo, open, ...).
    function opt(key) {
        ProjectController.revision
        return ProjectController.option(key)
    }

    /// Text field for a length, with the unit after it.
    component LengthField: RowLayout {
        id: lengthField
        required property string key
        spacing: Kirigami.Units.smallSpacing
        QQC2.TextField {
            text: root.opt(lengthField.key)
            enabled: lengthField.enabled
            horizontalAlignment: Text.AlignRight
            Layout.preferredWidth: Kirigami.Units.gridUnit * 6
            onEditingFinished: ProjectController.setOption(lengthField.key, text)
        }
        QQC2.Label {
            text: ProjectController.unitSuffix
        }
    }

    /// Explanation below a setting.
    component Choice: QQC2.ComboBox {
        Layout.minimumWidth: Kirigami.Units.gridUnit * 14
    }

    component Hint: QQC2.Label {
        Layout.maximumWidth: Kirigami.Units.gridUnit * 26
        wrapMode: Text.Wrap
        font: Kirigami.Theme.smallFont
        color: Kirigami.Theme.disabledTextColor
    }

    ColumnLayout {
        spacing: 0

        // General
        Kirigami.FormLayout {
            visible: root.section === "general"
            Layout.fillWidth: true

            QQC2.TextField {
                Kirigami.FormData.label: i18nc("@label:textbox", "Project name:")
                text: root.opt("name")
                Layout.maximumWidth: Kirigami.Units.gridUnit * 16
                Layout.preferredWidth: Kirigami.Units.gridUnit * 16
                onEditingFinished: ProjectController.setOption("name", text)
            }
            Choice {
                Kirigami.FormData.label: i18nc("@label:listbox", "Unit:")
                model: [i18nc("unit", "Millimetres (mm)"), i18nc("unit", "Centimetres (cm)"), i18nc("unit", "Inches (in)")]
                currentIndex: root.opt("unit")
                onActivated: index => ProjectController.setOption("unit", index)
            }
            Item {
                Kirigami.FormData.isSection: true
            }
            QQC2.TextField {
                Kirigami.FormData.label: i18nc("@label:textbox", "Currency:")
                text: root.opt("currency")
                Layout.maximumWidth: Kirigami.Units.gridUnit * 6
                Layout.preferredWidth: Kirigami.Units.gridUnit * 6
                onEditingFinished: ProjectController.setOption("currency", text)
            }
            Hint {
                text: i18n("Enter prices in the Stock Sheets (per sheet), Edge Bands (per m) and Bar Stock (per piece) tables. Used sheets and bars are charged in full.")
            }
        }

        // Saw
        Kirigami.FormLayout {
            visible: root.section === "saw"
            Layout.fillWidth: true

            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox width of the saw cut", "Kerf (blade width):")
                key: "kerf"
            }
            Item {
                Kirigami.FormData.isSection: true
            }
            QQC2.CheckBox {
                id: fenceCheck
                Kirigami.FormData.label: i18nc("@label:checkbox", "Rip fence:")
                text: i18nc("@option:check", "Limited fence width")
                checked: root.opt("fenceEnabled")
                onToggled: ProjectController.setOption("fenceEnabled", checked)
            }
            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox", "Largest distance:")
                key: "fenceMax"
                enabled: fenceCheck.checked
            }
            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox", "Narrowest strip:")
                key: "fenceMinStrip"
                enabled: fenceCheck.checked
            }
            Hint {
                enabled: fenceCheck.checked
                text: i18n("Wider pieces are cut with the remaining piece against the fence. Edges are trimmed once the piece is narrow enough. Cuts that do not work either way are marked for the guide rail. Switch this off for a panel saw with a sliding table.")
            }
        }

        // Trim
        Kirigami.FormLayout {
            visible: root.section === "trim"
            Layout.fillWidth: true

            Item {
                Kirigami.FormData.isSection: true
                Kirigami.FormData.label: i18nc("@title:group trim settings", "Sheets")
            }
            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox trim of a sheet", "Top edge:")
                key: "trimTop"
            }
            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox trim of a sheet", "Bottom edge:")
                key: "trimBottom"
            }
            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox trim of a sheet", "Left edge:")
                key: "trimLeft"
            }
            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox trim of a sheet", "Right edge:")
                key: "trimRight"
            }
            Hint {
                text: i18n("Cut off at the edges of every sheet to get clean, straight edges.")
            }
            Item {
                Kirigami.FormData.isSection: true
                Kirigami.FormData.label: i18nc("@title:group trim settings", "Bars")
            }
            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox trim of a bar", "Start of each bar:")
                key: "barTrim"
            }
            Hint {
                text: i18n("Cut off at the start of every bar to get a clean, square end. The saw kerf is the same as for sheets.")
            }
        }

        // Pre-cut
        Kirigami.FormLayout {
            visible: root.section === "precut"
            Layout.fillWidth: true

            QQC2.CheckBox {
                id: preCutCheck
                Kirigami.FormData.label: i18nc("@label:checkbox", "Large sheets:")
                text: i18nc("@option:check", "Pre-cut with the hand saw")
                checked: root.opt("preCutEnabled")
                onToggled: ProjectController.setOption("preCutEnabled", checked)
            }
            Hint {
                text: i18n("Pieces larger than the table saw can handle are first divided with rough cuts, for example with a circular hand saw.")
            }
            Item {
                Kirigami.FormData.isSection: true
            }
            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox", "Table saw, longest piece:")
                key: "preCutMaxLength"
                enabled: preCutCheck.checked
            }
            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox", "Table saw, widest piece:")
                key: "preCutMaxWidth"
                enabled: preCutCheck.checked
            }
            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox", "Kerf of the hand saw:")
                key: "preCutKerf"
                enabled: preCutCheck.checked
            }
            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox", "Inaccuracy of a rough cut:")
                key: "preCutTolerance"
                enabled: preCutCheck.checked
            }
            Hint {
                enabled: preCutCheck.checked
                text: i18n("Each rough cut takes %1 %2: the hand saw kerf plus the inaccuracy on both sides. The panels are then trimmed and cut on the table saw.", root.opt("preCutGap"), ProjectController.unitSuffix)
            }
        }

        // Optimization
        Kirigami.FormLayout {
            visible: root.section === "optimization"
            Layout.fillWidth: true

            Choice {
                Kirigami.FormData.label: i18nc("@label:listbox", "Goal:")
                model: [i18nc("optimization goal", "Least waste"), i18nc("optimization goal", "Fewest cuts"), i18nc("optimization goal", "Fewest fence changes")]
                currentIndex: root.opt("objective")
                onActivated: index => ProjectController.setOption("objective", index)
            }
            Choice {
                Kirigami.FormData.label: i18nc("@label:listbox", "First cut:")
                model: [i18nc("first cut direction", "Automatic"), i18nc("first cut direction", "Along the sheet length (rip)"), i18nc("first cut direction", "Across the sheet (cross cut)")]
                currentIndex: root.opt("firstCut")
                onActivated: index => ProjectController.setOption("firstCut", index)
            }
            Item {
                Kirigami.FormData.isSection: true
            }
            QQC2.CheckBox {
                Kirigami.FormData.label: i18nc("@label:checkbox", "Consider:")
                text: i18nc("@option:check", "Material (parts only on sheets of the same material)")
                checked: root.opt("considerMaterial")
                onToggled: ProjectController.setOption("considerMaterial", checked)
            }
            QQC2.CheckBox {
                text: i18nc("@option:check", "Grain direction (parts with grain are not rotated against the sheet)")
                checked: root.opt("considerGrain")
                onToggled: ProjectController.setOption("considerGrain", checked)
            }
            QQC2.CheckBox {
                text: i18nc("@option:check", "Use only one sheet size per material")
                checked: root.opt("singleSheetSize")
                onToggled: ProjectController.setOption("singleSheetSize", checked)
            }
            Item {
                Kirigami.FormData.isSection: true
            }
            QQC2.SpinBox {
                Kirigami.FormData.label: i18nc("@label:spinbox", "Time limit (seconds):")
                from: 1
                to: 600
                editable: true
                value: Math.round(root.opt("timeLimit"))
                onValueModified: ProjectController.setOption("timeLimit", value)
            }
            QQC2.SpinBox {
                Kirigami.FormData.label: i18nc("@label:spinbox", "Random attempts:")
                from: 0
                to: 100000
                stepSize: 100
                editable: true
                value: root.opt("randomRuns")
                onValueModified: ProjectController.setOption("randomRuns", value)
            }
            QQC2.SpinBox {
                Kirigami.FormData.label: i18nc("@label:spinbox", "Improvement rounds (genetic search):")
                from: 0
                to: 10000
                stepSize: 10
                editable: true
                value: root.opt("generations")
                onValueModified: ProjectController.setOption("generations", value)
            }
            Item {
                Kirigami.FormData.isSection: true
            }
            QQC2.CheckBox {
                text: i18nc("@option:check", "Optimize automatically after changes")
                checked: ProjectController.autoOptimize
                onToggled: ProjectController.autoOptimize = checked
            }
        }

        // Offcuts
        Kirigami.FormLayout {
            visible: root.section === "offcuts"
            Layout.fillWidth: true

            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox", "Keep sheet offcuts from length:")
                key: "minOffcutLength"
            }
            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox", "Keep sheet offcuts from width:")
                key: "minOffcutWidth"
            }
            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox", "Keep bar offcuts from length:")
                key: "minBarOffcut"
            }
            Hint {
                text: i18n("Offcuts of at least this size are marked in the plan and can be taken into stock with “Take Offcuts into Stock”. They get priority −1, so they are used first.")
            }
        }

        // Edge banding
        Kirigami.FormLayout {
            visible: root.section === "edges"
            Layout.fillWidth: true

            QQC2.CheckBox {
                Kirigami.FormData.label: i18nc("@label:checkbox", "Edge band thickness:")
                text: i18nc("@option:check", "Subtract from the part size")
                checked: root.opt("subtractEdgeThickness")
                onToggled: ProjectController.setOption("subtractEdgeThickness", checked)
            }
            Hint {
                text: i18n("Parts are cut smaller by the band thickness, so that the finished size is right. Can be switched off per part.")
            }
            Item {
                Kirigami.FormData.isSection: true
            }
            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox", "Default pre-milling allowance:")
                key: "defaultAllowance"
            }
            Hint {
                text: i18n("Material that the edge bander mills off the panel edge before gluing the band on. It is added to the cut size on every banded side. Use 0 if you apply the bands by hand. Used for new edge bands; each edge band type has its own value.")
            }
            Item {
                Kirigami.FormData.isSection: true
            }
            LengthField {
                Kirigami.FormData.label: i18nc("@label:textbox", "Minimum band overhang:")
                key: "minEdgeOverhang"
            }
            Hint {
                text: i18n("The band must be higher than the part is thick by at least this much in total, so that it can be trimmed flush on both faces. Parts with a lower band are marked in the parts table. Only checked for edge bands with a height.")
            }
        }
    }
}
