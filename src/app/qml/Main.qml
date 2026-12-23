// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.kde.kirigamiaddons.settings as KirigamiSettings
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

    // Set when leaving full screen to a maximized window. Going straight from
    // full screen to maximized ends up as a normal window on Wayland (KWin),
    // so leave full screen first and maximize once the window is normal.
    property bool maximizeAfterFullScreen: false
    onVisibilityChanged: {
        if (maximizeAfterFullScreen && visibility === Window.Windowed) {
            maximizeAfterFullScreen = false
            showMaximized()
        }
    }

    Component.onCompleted: {
        // Let the user resize the input panel by dragging the separator.
        pageStack.columnView.columnResizeMode = Qt.binding(() => pageStack.wideMode ? Kirigami.ColumnView.DynamicColumns : Kirigami.ColumnView.SingleColumn)
        if (initialFile.toString() !== "") {
            ProjectController.open(initialFile)
            ProjectController.finishFirstStart()
        } else if (ProjectController.firstStart) {
            Qt.callLater(firstStartDialog.open)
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

    // The About page gets its own window instead of pushDialogLayer(): Kirigami
    // gives that window a fixed 50×30 grid-unit size and destroys it on close,
    // which makes the page's bindings throw TypeErrors while it is torn down.
    // This window is sized to the content and only hidden on close, then reused.
    property Kirigami.ApplicationWindow aboutWindow: null

    function showAboutPage() {
        if (Kirigami.Settings.isMobile) {
            pageStack.pushDialogLayer(Qt.createComponent("org.kde.kirigamiaddons.formcard", "AboutPage"))
            return
        }
        if (!aboutWindow) {
            // Shown by the window itself once its content is laid out.
            aboutWindow = aboutWindowComponent.createObject(root)
            return
        }
        aboutWindow.present()
    }

    Component {
        id: aboutWindowComponent

        Kirigami.ApplicationWindow {
            id: aboutWindow

            transientParent: root
            // A window-modal dialog becomes a sheet without title bar on macOS.
            modality: Qt.platform.os === "osx" ? Qt.ApplicationModal : Qt.WindowModal
            flags: Qt.Dialog | Qt.CustomizeWindowHint | Qt.WindowTitleHint | Qt.WindowCloseButtonHint
            title: aboutPage.title
            // The cards are at most 30 grid units wide.
            width: Kirigami.Units.gridUnit * 32
            height: Kirigami.Units.gridUnit * 30
            minimumWidth: Kirigami.Units.gridUnit * 24
            minimumHeight: Kirigami.Units.gridUnit * 15

            pageStack.initialPage: FormCard.AboutPage {
                id: aboutPage
            }

            function present() {
                show()
                raise()
                requestActivate()
            }

            // The window is visible from creation (Kirigami's default): a hidden
            // window does not finish its layout, so text wrapping and thus the
            // content height are only known once it is shown. On Wayland,
            // several resizes in quick succession race with the compositor's
            // configure events and an older size can win, so the height is set
            // exactly once, after the layout has settled.
            function fitHeight() {
                const flickable = aboutPage.flickable
                if (!flickable || flickable.contentHeight <= 0) {
                    return
                }
                // Space used by the toolbar around the scroll view.
                const chrome = height - flickable.height
                // The page's padding is applied as flickable margins, which
                // scroll together with the content.
                const content = flickable.contentHeight + flickable.topMargin + flickable.bottomMargin
                const maxHeight = Screen.desktopAvailableHeight * 0.85
                height = Math.min(Math.ceil(content + chrome), maxHeight)
            }

            property bool settled: false
            Timer {
                id: settleTimer
                interval: 100
                running: true
                onTriggered: {
                    if (aboutWindow.settled) {
                        return
                    }
                    aboutWindow.settled = true
                    aboutWindow.fitHeight()
                    aboutWindow.present()
                }
            }
            Connections {
                target: aboutPage.flickable
                enabled: !aboutWindow.settled
                function onContentHeightChanged() { settleTimer.restart() }
                function onHeightChanged() { settleTimer.restart() }
            }
            // Show the window anyway if the layout keeps changing.
            Timer {
                interval: 1000
                running: true
                onTriggered: settleTimer.triggered()
            }

            Shortcut {
                sequences: [StandardKey.Cancel]
                onActivated: aboutWindow.close()
            }
        }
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
        onTriggered: {
            csvImportDialog.target = "parts"
            csvFileDialog.open()
        }
    }
    Kirigami.Action {
        id: importSheetsAction
        text: i18nc("@action", "Import Stock Sheets from CSV…")
        icon.name: "document-import"
        onTriggered: {
            csvImportDialog.target = "sheets"
            csvFileDialog.open()
        }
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
        id: exportPdfAction
        text: i18nc("@action:inmenu", "Cutting Plan as PDF…")
        icon.name: "application-pdf"
        shortcut: "Ctrl+P"
        enabled: ProjectController.hasSolution
        onTriggered: exportDialog.start("pdf")
    }
    Kirigami.Action {
        id: exportLabelsAction
        text: i18nc("@action:inmenu", "Part Labels as PDF…")
        icon.name: "tag"
        enabled: ProjectController.hasSolution
        onTriggered: exportDialog.start("labels")
    }
    Kirigami.Action {
        id: exportLabelsQrAction
        text: i18nc("@action:inmenu", "Part Labels with QR Codes as PDF…")
        icon.name: "view-barcode-qr"
        visible: ProjectController.qrSupported
        enabled: ProjectController.hasSolution
        onTriggered: exportDialog.start("labelsQr")
    }
    Kirigami.Action {
        id: exportCsvAction
        text: i18nc("@action:inmenu", "Parts List as CSV…")
        icon.name: "text-csv"
        enabled: ProjectController.hasSolution
        onTriggered: exportDialog.start("csv")
    }
    Kirigami.Action {
        id: exportImagesAction
        text: i18nc("@action:inmenu", "Sheets as SVG or PNG…")
        icon.name: "image-x-generic"
        enabled: ProjectController.hasSolution
        onTriggered: exportDialog.start("images")
    }
    Kirigami.Action {
        id: exportAction
        text: i18nc("@action:inmenu", "Export")
        icon.name: "document-export"
        enabled: ProjectController.hasSolution
        children: [exportPdfAction, exportLabelsAction, exportLabelsQrAction, exportCsvAction, exportImagesAction]
    }
    Kirigami.Action {
        id: workshopAction
        text: i18nc("@action", "Workshop Mode")
        icon.name: "view-fullscreen"
        shortcut: "F11"
        enabled: ProjectController.hasSolution && !ProjectController.busy
        onTriggered: root.pageStack.layers.push(Qt.createComponent("io.github.persei8.kutlist", "WorkshopPage"), {
            window: root
        })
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
        id: settingsAction
        text: i18nc("@action", "Project Settings…")
        icon.name: "configure"
        shortcut: "Ctrl+,"
        onTriggered: settingsView.open()
    }

    // Project settings as a KDE configuration window with a page list.
    component SettingsModule: KirigamiSettings.ConfigurationModule {
        page: () => Qt.createComponent("io.github.persei8.kutlist", "OptionsView")
        initialProperties: () => ({
            section: moduleId,
            title: text
        })
    }
    KirigamiSettings.ConfigurationView {
        id: settingsView
        window: root
        title: i18nc("@title:window", "Project Settings")
        modules: [
            SettingsModule {
                moduleId: "general"
                text: i18nc("@title:tab settings page", "General")
                icon.name: "document-properties"
            },
            SettingsModule {
                moduleId: "saw"
                text: i18nc("@title:tab settings page", "Saw")
                icon.name: "tools"
            },
            SettingsModule {
                moduleId: "trim"
                text: i18nc("@title:tab settings page", "Trim")
                icon.name: "transform-crop"
            },
            SettingsModule {
                moduleId: "precut"
                text: i18nc("@title:tab settings page", "Pre-cut")
                icon.name: "edit-cut"
            },
            SettingsModule {
                moduleId: "optimization"
                text: i18nc("@title:tab settings page", "Optimization")
                icon.name: "games-config-options"
            },
            SettingsModule {
                moduleId: "offcuts"
                text: i18nc("@title:tab settings page", "Offcuts")
                icon.name: "archive-insert"
            },
            SettingsModule {
                moduleId: "edges"
                text: i18nc("@title:tab settings page", "Edge Banding")
                icon.name: "format-border-set-all"
            }
        ]
    }
    Kirigami.Action {
        id: aboutAction
        text: i18nc("@action:inmenu", "About KutList")
        icon.name: "help-about"
        onTriggered: root.showAboutPage()
    }
    Kirigami.Action {
        id: quitAction
        text: i18nc("@action:inmenu", "Quit")
        icon.name: "application-exit"
        shortcut: StandardKey.Quit
        onTriggered: root.close()
    }

    // Main menu as a hamburger button at the right end of the toolbar,
    // like other KDE applications (no global drawer on the left).
    Kirigami.Action {
        id: mainMenuAction
        text: i18nc("@action:button", "Main Menu")
        icon.name: "application-menu"
        displayHint: Kirigami.DisplayHint.IconOnly | Kirigami.DisplayHint.KeepVisible
        children: [newAction, openAction, recentAction, saveAction, saveAsAction, separator1, importAction, importSheetsAction, exportAction, separator2, undoAction, redoAction, separator3, workshopAction, settingsAction, aboutAction, quitAction]
    }

    Instantiator {
        id: recentInstantiator
        property list<QtObject> actions
        model: ProjectController.recentFiles
        delegate: Kirigami.Action {
            required property string modelData
            text: ProjectController.fileNameForUrl(modelData)
            tooltip: ProjectController.displayPathForUrl(modelData)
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
        mainMenuAction: mainMenuAction
        showMainMenu: !root.pageStack.wideMode
    }

    ResultPage {
        id: resultPage
        Kirigami.ColumnView.fillWidth: true
        optimizeAction: optimizeAction
        workshopAction: workshopAction
        exportPdfAction: exportPdfAction
        settingsAction: settingsAction
        mainMenuAction: mainMenuAction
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
        title: csvImportDialog.target === "sheets" ? i18nc("@title:window", "Import Stock Sheets") : i18nc("@title:window", "Import Parts")
        nameFilters: [i18n("CSV and text files (*.csv *.tsv *.txt)"), i18n("All files (*)")]
        onAccepted: {
            csvImportDialog.fileUrl = selectedFile
            csvImportDialog.open()
        }
    }

    CsvImportDialog {
        id: csvImportDialog
    }

    FileDialog {
        id: exportDialog
        property string kind: "pdf"

        function baseName() {
            const name = ProjectController.displayName
            return name.endsWith(".kutlist") ? name.slice(0, -8) : name
        }
        function start(k) {
            kind = k
            const folder = ProjectController.fileUrl.toString() !== "" ? ProjectController.fileUrl.toString().replace(/[^/]*$/, "") : ""
            const suffix = {
                pdf: ".pdf",
                labels: "-labels.pdf",
                labelsQr: "-labels.pdf",
                csv: ".csv",
                images: ".svg"
            }[k]
            if (folder !== "") {
                currentFolder = folder
            }
            selectedFile = (folder !== "" ? folder : currentFolder.toString() + "/") + encodeURIComponent(baseName() + suffix)
            open()
        }

        title: i18nc("@title:window", "Export")
        fileMode: FileDialog.SaveFile
        nameFilters: {
            switch (kind) {
            case "csv":
                return [i18n("CSV files (*.csv)")]
            case "images":
                return [i18n("SVG images (*.svg)"), i18n("PNG images (*.png)")]
            default:
                return [i18n("PDF documents (*.pdf)")]
            }
        }
        onAccepted: {
            switch (kind) {
            case "pdf":
                ProjectController.exportPdf(selectedFile, true, true, true)
                break
            case "labels":
                ProjectController.exportLabels(selectedFile, false)
                break
            case "labelsQr":
                ProjectController.exportLabels(selectedFile, true)
                break
            case "csv":
                ProjectController.exportCsv(selectedFile)
                break
            case "images":
                ProjectController.exportImages(selectedFile)
                break
            }
        }
    }

    Kirigami.PromptDialog {
        id: firstStartDialog
        title: i18nc("@title:window", "Welcome to KutList")
        subtitle: i18n("Do you want to start with an empty project or look at an example project first?")
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action {
                text: i18nc("@action:button", "Open Example")
                icon.name: "document-open"
                onTriggered: {
                    ProjectController.openExample()
                    firstStartDialog.close()
                }
            },
            Kirigami.Action {
                text: i18nc("@action:button", "New Project")
                icon.name: "document-new"
                onTriggered: firstStartDialog.close()
            }
        ]
        // Closing the dialog in any way keeps the new, empty project.
        onClosed: ProjectController.finishFirstStart()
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
