// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import io.github.persei8.kutlist

/// Project settings and optimizer options.
QQC2.ScrollView {
    id: root

    // Re-read values whenever the project changes (undo, open, ...).
    function opt(key) {
        ProjectController.revision
        return ProjectController.option(key)
    }

    component LengthField: FormCard.FormTextFieldDelegate {
        id: field
        required property string key
        text: root.opt(key)
        trailing: QQC2.Label {
            text: ProjectController.unitSuffix
            color: Kirigami.Theme.disabledTextColor
            rightPadding: Kirigami.Units.smallSpacing
        }
        onEditingFinished: ProjectController.setOption(key, text)
    }

    contentWidth: availableWidth

    ColumnLayout {
        width: root.availableWidth
        spacing: 0

        FormCard.FormHeader {
            title: i18nc("@title:group", "Project")
        }
        FormCard.FormCard {
            FormCard.FormTextFieldDelegate {
                label: i18nc("@label:textbox", "Name")
                text: root.opt("name")
                onEditingFinished: ProjectController.setOption("name", text)
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormComboBoxDelegate {
                text: i18nc("@label:listbox", "Unit")
                model: [i18nc("unit", "Millimetres (mm)"), i18nc("unit", "Centimetres (cm)"), i18nc("unit", "Inches (in)")]
                currentIndex: root.opt("unit")
                onActivated: index => ProjectController.setOption("unit", index)
            }
        }

        FormCard.FormHeader {
            title: i18nc("@title:group", "Saw")
        }
        FormCard.FormCard {
            LengthField {
                key: "kerf"
                label: i18nc("@label:textbox width of the saw cut", "Kerf (blade width)")
            }
            FormCard.FormDelegateSeparator {}
            LengthField {
                key: "trimTop"
                label: i18nc("@label:textbox", "Trim, top edge")
            }
            LengthField {
                key: "trimBottom"
                label: i18nc("@label:textbox", "Trim, bottom edge")
            }
            LengthField {
                key: "trimLeft"
                label: i18nc("@label:textbox", "Trim, left edge")
            }
            LengthField {
                key: "trimRight"
                label: i18nc("@label:textbox", "Trim, right edge")
            }
        }

        FormCard.FormHeader {
            title: i18nc("@title:group", "Pre-cut")
        }
        FormCard.FormCard {
            FormCard.FormSwitchDelegate {
                id: preCutSwitch
                text: i18nc("@option:check", "Pre-cut large sheets")
                description: i18n("Pieces larger than the table saw can handle are first divided with rough cuts, for example with a circular hand saw.")
                checked: root.opt("preCutEnabled")
                onToggled: ProjectController.setOption("preCutEnabled", checked)
            }
            FormCard.FormDelegateSeparator {}
            LengthField {
                key: "preCutMaxLength"
                enabled: preCutSwitch.checked
                label: i18nc("@label:textbox", "Largest piece on the table saw, length")
            }
            LengthField {
                key: "preCutMaxWidth"
                enabled: preCutSwitch.checked
                label: i18nc("@label:textbox", "Largest piece on the table saw, width")
            }
            LengthField {
                key: "preCutKerf"
                enabled: preCutSwitch.checked
                label: i18nc("@label:textbox", "Kerf of the hand saw")
            }
            LengthField {
                key: "preCutTolerance"
                enabled: preCutSwitch.checked
                label: i18nc("@label:textbox", "Inaccuracy of a rough cut")
            }
            FormCard.FormTextDelegate {
                enabled: preCutSwitch.checked
                description: i18n("Each rough cut takes %1 %2: the hand saw kerf plus the inaccuracy on both sides. The panels are then trimmed and cut on the table saw.", root.opt("preCutGap"), ProjectController.unitSuffix)
            }
        }

        FormCard.FormHeader {
            title: i18nc("@title:group", "Offcuts")
        }
        FormCard.FormCard {
            LengthField {
                key: "minOffcutLength"
                label: i18nc("@label:textbox", "Keep sheet offcuts from length")
            }
            LengthField {
                key: "minOffcutWidth"
                label: i18nc("@label:textbox", "Keep sheet offcuts from width")
            }
            LengthField {
                key: "minBarOffcut"
                label: i18nc("@label:textbox", "Keep bar offcuts from length")
            }
            FormCard.FormTextDelegate {
                description: i18n("Offcuts of at least this size are marked in the plan and can be taken into stock with “Take Offcuts into Stock”. They get priority −1, so they are used first.")
            }
        }

        FormCard.FormHeader {
            title: i18nc("@title:group linear cutting", "Bars")
        }
        FormCard.FormCard {
            LengthField {
                key: "barTrim"
                label: i18nc("@label:textbox", "End trim of each bar")
            }
            FormCard.FormTextDelegate {
                description: i18n("Cut off at the start of every bar to get a clean, square end. The saw kerf is the same as for sheets.")
            }
        }

        FormCard.FormHeader {
            title: i18nc("@title:group", "Costs")
        }
        FormCard.FormCard {
            FormCard.FormTextFieldDelegate {
                label: i18nc("@label:textbox", "Currency")
                text: root.opt("currency")
                onEditingFinished: ProjectController.setOption("currency", text)
            }
            FormCard.FormTextDelegate {
                description: i18n("Enter prices in the Materials (per m²), Edge Bands (per m) and Bar Stock (per piece) tables. Used sheets and bars are charged in full.")
            }
        }

        FormCard.FormHeader {
            title: i18nc("@title:group", "Edge Banding")
        }
        FormCard.FormCard {
            FormCard.FormSwitchDelegate {
                text: i18nc("@option:check", "Subtract edge band thickness")
                description: i18n("Parts are cut smaller by the band thickness, so that the finished size is right. Can be switched off per part.")
                checked: root.opt("subtractEdgeThickness")
                onToggled: ProjectController.setOption("subtractEdgeThickness", checked)
            }
            FormCard.FormDelegateSeparator {}
            LengthField {
                key: "defaultAllowance"
                label: i18nc("@label:textbox", "Default machining allowance for new edge bands")
            }
            FormCard.FormTextDelegate {
                description: i18n("The allowance is added on every banded side, for example to trim the band flush. Each edge band type has its own value.")
            }
        }

        FormCard.FormHeader {
            title: i18nc("@title:group", "Optimization")
        }
        FormCard.FormCard {
            FormCard.FormComboBoxDelegate {
                text: i18nc("@label:listbox", "Goal")
                model: [i18nc("optimization goal", "Least waste"), i18nc("optimization goal", "Fewest cuts"), i18nc("optimization goal", "Fewest fence changes")]
                currentIndex: root.opt("objective")
                onActivated: index => ProjectController.setOption("objective", index)
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormComboBoxDelegate {
                text: i18nc("@label:listbox", "First cut")
                model: [i18nc("first cut direction", "Automatic"), i18nc("first cut direction", "Along the sheet length (rip)"), i18nc("first cut direction", "Across the sheet (cross cut)")]
                currentIndex: root.opt("firstCut")
                onActivated: index => ProjectController.setOption("firstCut", index)
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                text: i18nc("@option:check", "Consider material")
                description: i18n("Place parts only on sheets of the same material.")
                checked: root.opt("considerMaterial")
                onToggled: ProjectController.setOption("considerMaterial", checked)
            }
            FormCard.FormSwitchDelegate {
                text: i18nc("@option:check", "Consider grain direction")
                description: i18n("Parts with grain are not rotated against the grain of the sheet.")
                checked: root.opt("considerGrain")
                onToggled: ProjectController.setOption("considerGrain", checked)
            }
            FormCard.FormSwitchDelegate {
                text: i18nc("@option:check", "Use only one sheet size per material")
                checked: root.opt("singleSheetSize")
                onToggled: ProjectController.setOption("singleSheetSize", checked)
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSpinBoxDelegate {
                label: i18nc("@label:spinbox", "Time limit (seconds)")
                from: 1
                to: 600
                value: Math.round(root.opt("timeLimit"))
                onValueModified: ProjectController.setOption("timeLimit", value)
            }
            FormCard.FormSpinBoxDelegate {
                label: i18nc("@label:spinbox", "Random attempts")
                from: 0
                to: 100000
                stepSize: 100
                value: root.opt("randomRuns")
                onValueModified: ProjectController.setOption("randomRuns", value)
            }
            FormCard.FormSpinBoxDelegate {
                label: i18nc("@label:spinbox", "Improvement rounds (genetic search)")
                from: 0
                to: 10000
                stepSize: 10
                value: root.opt("generations")
                onValueModified: ProjectController.setOption("generations", value)
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                text: i18nc("@option:check", "Optimize automatically after changes")
                checked: ProjectController.autoOptimize
                onToggled: ProjectController.autoOptimize = checked
            }
        }

        Item {
            Layout.preferredHeight: Kirigami.Units.gridUnit
        }
    }
}
