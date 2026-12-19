// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import io.github.persei8.kutlist

Kirigami.ApplicationWindow {
    id: root

    property url initialFile

    visible: true
    // Action to run after the user answered the "save changes?" question.
    property var pendingAction: null

    title: (ProjectController.modified ? "• " : "") + ProjectController.displayName + " — KutList"
    width: Kirigami.Units.gridUnit * 80
    height: Kirigami.Units.gridUnit * 48
    minimumWidth: Kirigami.Units.gridUnit * 30
    minimumHeight: Kirigami.Units.gridUnit * 24

    // Minimum width of the result column; the input column has its own size.
    pageStack.defaultColumnWidth: Kirigami.Units.gridUnit * 20
    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.ToolBar
    pageStack.initialPage: [inputPage, resultPage]

    Component.onCompleted: {
        // Let the user resize the input panel by dragging the separator.
        pageStack.columnView.columnResizeMode = Qt.binding(() => pageStack.wideMode ? Kirigami.ColumnView.DynamicColumns : Kirigami.ColumnView.SingleColumn)
        if (initialFile.toString() !== "") {
            ProjectController.open(initialFile)
        }
    }

    onClosing: close => {
        if (ProjectController.modified && pendingAction === null) {
            close.accepted = false
            askToSave(() => Qt.quit())
        }
    }

    function askToSave(action) {
        if (!ProjectController.modified) {
            action()
            return
        }
        pendingAction = action
        saveChangesDialog.open()
    }

    function runPending() {
        const action = pendingAction
        if (action) {
            action()
        }
        pendingAction = null
    }

    function save(then) {
        if (ProjectController.fileUrl.toString() === "") {
            saveDialog.then = then ?? null
            saveDialog.open()
        } else if (ProjectController.save() && then) {
            then()
        }
    }

    Connections {
        target: ProjectController
        function onMessage(text) {
            root.showPassiveNotification(text)
        }
        function onErrorOccurred(text) {
            errorMessage.text = text
            errorMessage.visible = true
        }
    }

    Kirigami.Action {
        id: newAction
        text: i18nc("@action", "New")
        icon.name: "document-new"
        shortcut: StandardKey.New
        onTriggered: root.askToSave(() => ProjectController.newProject())
    }
    Kirigami.Action {
        id: openAction
        text: i18nc("@action", "Open…")
        icon.name: "document-open"
        shortcut: StandardKey.Open
        onTriggered: root.askToSave(() => openDialog.open())
    }
    Kirigami.Action {
        id: saveAction
        text: i18nc("@action", "Save")
        icon.name: "document-save"
        shortcut: StandardKey.Save
        onTriggered: root.save()
    }
    Kirigami.Action {
        id: saveAsAction
        text: i18nc("@action", "Save As…")
        icon.name: "document-save-as"
        shortcut: StandardKey.SaveAs
        onTriggered: {
            saveDialog.then = null
            saveDialog.open()
        }
    }
    Kirigami.Action {
        id: importAction
        text: i18nc("@action", "Import Parts from CSV…")
        icon.name: "document-import"
        onTriggered: csvFileDialog.open()
    }
    Kirigami.Action {
        id: undoAction
        text: ProjectController.undoText.length > 0 ? i18nc("@action %1 is an action", "Undo: %1", ProjectController.undoText) : i18nc("@action", "Undo")
        icon.name: "edit-undo"
        shortcut: StandardKey.Undo
        enabled: ProjectController.canUndo
        onTriggered: ProjectController.undo()
    }
    Kirigami.Action {
        id: redoAction
        text: ProjectController.redoText.length > 0 ? i18nc("@action %1 is an action", "Redo: %1", ProjectController.redoText) : i18nc("@action", "Redo")
        icon.name: "edit-redo"
        shortcut: StandardKey.Redo
        enabled: ProjectController.canRedo
        onTriggered: ProjectController.redo()
    }
    Kirigami.Action {
        id: optimizeAction
        text: i18nc("@action", "Optimize")
        icon.name: "run-build"
        shortcut: "F5"
        enabled: !ProjectController.busy
        onTriggered: ProjectController.optimize()
    }

    Kirigami.Action {
        id: recentAction
        text: i18nc("@action:inmenu", "Open Recent")
        icon.name: "document-open-recent"
        enabled: ProjectController.recentFiles.length > 0
        children: recentInstantiator.actions
    }
    Kirigami.Action {
        id: separator1
        separator: true
    }
    Kirigami.Action {
        id: separator2
        separator: true
    }
    Kirigami.Action {
        id: separator3
        separator: true
    }
    Kirigami.Action {
        id: aboutAction
        text: i18nc("@action:inmenu", "About KutList")
        icon.name: "help-about"
        onTriggered: root.pageStack.pushDialogLayer(Qt.createComponent("org.kde.kirigamiaddons.formcard", "AboutPage"))
    }
    Kirigami.Action {
        id: quitAction
        text: i18nc("@action:inmenu", "Quit")
        icon.name: "application-exit"
        shortcut: StandardKey.Quit
        onTriggered: root.close()
    }

    globalDrawer: Kirigami.GlobalDrawer {
        isMenu: !Kirigami.Settings.isMobile
        actions: [newAction, openAction, recentAction, saveAction, saveAsAction, separator1, importAction, separator2, undoAction, redoAction, separator3, aboutAction, quitAction]
    }

    Instantiator {
        id: recentInstantiator
        property list<QtObject> actions
        model: ProjectController.recentFiles
        delegate: Kirigami.Action {
            required property string modelData
            text: ProjectController.fileNameForUrl(modelData)
            tooltip: modelData
            onTriggered: root.askToSave(() => ProjectController.open(modelData))
        }
        onObjectAdded: (index, object) => actions.push(object)
        onObjectRemoved: (index, object) => {
            const list = []
            for (let i = 0; i < actions.length; ++i) {
                if (actions[i] !== object) {
                    list.push(actions[i])
                }
            }
            actions = list
        }
    }

    InputPage {
        id: inputPage

        Kirigami.ColumnView.interactiveResizeEnabled: true
        Kirigami.ColumnView.minimumWidth: Kirigami.Units.gridUnit * 20
        Kirigami.ColumnView.maximumWidth: Math.max(Kirigami.Units.gridUnit * 20, root.width - root.pageStack.defaultColumnWidth)
        Kirigami.ColumnView.preferredWidth: ProjectController.inputPanelWidth > 0 ? ProjectController.inputPanelWidth : Kirigami.Units.gridUnit * 36
        Kirigami.ColumnView.onInteractiveResizingChanged: {
            if (!Kirigami.ColumnView.interactiveResizing) {
                ProjectController.inputPanelWidth = width
            }
        }
        undoAction: undoAction
        redoAction: redoAction
        importAction: importAction
    }

    ResultPage {
        id: resultPage
        Kirigami.ColumnView.fillWidth: true
        optimizeAction: optimizeAction
    }

    footer: Kirigami.InlineMessage {
        id: errorMessage
        type: Kirigami.MessageType.Error
        showCloseButton: true
        position: Kirigami.InlineMessage.Position.Footer
        visible: false
    }

    FileDialog {
        id: openDialog
        title: i18nc("@title:window", "Open Project")
        nameFilters: [i18n("KutList projects (*.kutlist)"), i18n("All files (*)")]
        onAccepted: ProjectController.open(selectedFile)
    }

    FileDialog {
        id: saveDialog
        property var then: null
        title: i18nc("@title:window", "Save Project")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "kutlist"
        nameFilters: [i18n("KutList projects (*.kutlist)")]
        onAccepted: {
            if (ProjectController.saveAs(selectedFile) && then) {
                then()
            }
            then = null
        }
        onRejected: then = null
    }

    FileDialog {
        id: csvFileDialog
        title: i18nc("@title:window", "Import Parts")
        nameFilters: [i18n("CSV and text files (*.csv *.tsv *.txt)"), i18n("All files (*)")]
        onAccepted: {
            csvImportDialog.fileUrl = selectedFile
            csvImportDialog.open()
        }
    }

    CsvImportDialog {
        id: csvImportDialog
    }

    Kirigami.PromptDialog {
        id: saveChangesDialog
        title: i18nc("@title:window", "Save Changes?")
        subtitle: i18n("The project has unsaved changes. Do you want to save them?")
        standardButtons: Kirigami.Dialog.Save | Kirigami.Dialog.Discard | Kirigami.Dialog.Cancel
        onAccepted: root.save(() => root.runPending())
        onDiscarded: {
            close()
            root.runPending()
        }
        onRejected: root.pendingAction = null
    }
}
