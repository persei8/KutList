// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#pragma once

#include "colorscheme.h"
#include "project.h"
#include "solution.h"

#include <QFutureWatcher>
#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QUndoStack>
#include <QUrl>
#include <QVariant>

#include <atomic>
#include <functional>
#include <memory>

#include "tablemodels.h"

/// Central object of the application: owns the project, the undo stack, the
/// table models and the optimization result. Exposed to QML as a singleton.
class ProjectController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(PartsModel *parts READ parts CONSTANT)
    Q_PROPERTY(SheetsModel *sheets READ sheets CONSTANT)
    Q_PROPERTY(EdgeBandsModel *edgeBands READ edgeBands CONSTANT)
    Q_PROPERTY(LinearPartsModel *linearParts READ linearParts CONSTANT)
    Q_PROPERTY(LinearStockModel *linearStock READ linearStock CONSTANT)
    /// Bars of the current solution: list of {index, name, material, length, pieces, offcut, usage}.
    Q_PROPERTY(QVariantList resultBars READ resultBars NOTIFY solutionChanged)
    Q_PROPERTY(QVariantList unplacedLinearParts READ unplacedLinearParts NOTIFY solutionChanged)

    /// Increases on every project change; QML bindings on options depend on it.
    Q_PROPERTY(int revision READ revision NOTIFY projectChanged)
    Q_PROPERTY(QString unitSuffix READ unitSuffix NOTIFY projectChanged)
    Q_PROPERTY(QStringList edgeBandOptions READ edgeBandOptions NOTIFY projectChanged)
    Q_PROPERTY(QStringList grainOptions READ grainOptions CONSTANT)

    Q_PROPERTY(QUrl fileUrl READ fileUrl NOTIFY fileUrlChanged)
    Q_PROPERTY(QString displayName READ displayName NOTIFY fileUrlChanged)
    Q_PROPERTY(bool modified READ isModified NOTIFY modifiedChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoStateChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoStateChanged)
    Q_PROPERTY(QString undoText READ undoText NOTIFY undoStateChanged)
    Q_PROPERTY(QString redoText READ redoText NOTIFY undoStateChanged)
    Q_PROPERTY(QStringList recentFiles READ recentFiles NOTIFY recentFilesChanged)
    /// True on the very first start, when there are no settings yet.
    Q_PROPERTY(bool firstStart READ isFirstStart NOTIFY firstStartChanged)

    Q_PROPERTY(bool busy READ isBusy NOTIFY busyChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(bool hasSolution READ hasSolution NOTIFY solutionChanged)
    Q_PROPERTY(bool solutionOutdated READ isSolutionOutdated NOTIFY solutionOutdatedChanged)
    Q_PROPERTY(QVariantList resultSheets READ resultSheets NOTIFY solutionChanged)
    Q_PROPERTY(QVariantList unplacedParts READ unplacedParts NOTIFY solutionChanged)
    Q_PROPERTY(QVariantMap statistics READ statistics NOTIFY solutionChanged)
    Q_PROPERTY(bool autoOptimize READ autoOptimize WRITE setAutoOptimize NOTIFY autoOptimizeChanged)
    /// Part colours in the plan and the exports, a ColorScheme value.
    Q_PROPERTY(int colorScheme READ colorScheme WRITE setColorScheme NOTIFY planColorsChanged)
    /// Background and frame colours of the sheets, a SheetPalette value.
    Q_PROPERTY(int sheetPalette READ sheetPalette WRITE setSheetPalette NOTIFY planColorsChanged)
    /// Width of the input panel set by the user, 0 = default. Stored in the app config.
    Q_PROPERTY(double inputPanelWidth READ inputPanelWidth WRITE setInputPanelWidth NOTIFY inputPanelWidthChanged)

    /// True if part labels can carry QR codes (built with KF6 Prison).
    Q_PROPERTY(bool qrSupported READ qrSupported CONSTANT)

    /// Part index (into the project parts) that is highlighted in table and plan, or -1.
    Q_PROPERTY(int highlightedPart READ highlightedPart WRITE setHighlightedPart NOTIFY highlightedPartChanged)

public:
    explicit ProjectController(QObject *parent = nullptr);
    ~ProjectController() override;

    const KutList::Project &project() const
    {
        return m_project;
    }

    /// Applies a change to a copy of the project and pushes it on the undo stack.
    /// Does nothing if the change leaves the project unchanged.
    void modify(const QString &actionText, const std::function<void(KutList::Project &)> &change);

    /// Replaces the project without undo (used by the undo commands).
    void setProjectInternal(const KutList::Project &project);

    PartsModel *parts() const;
    SheetsModel *sheets() const;
    EdgeBandsModel *edgeBands() const;
    LinearPartsModel *linearParts() const
    {
        return m_linearParts;
    }
    LinearStockModel *linearStock() const
    {
        return m_linearStock;
    }
    QVariantList resultBars() const;
    QVariantList unplacedLinearParts() const;
    int unplacedLinearCount(int partIndex) const;
    /// Takes usable offcuts into stock and optionally removes the used stock.
    Q_INVOKABLE void takeIntoStock(bool consumeStock);
    /// Number of offcuts that takeIntoStock would add.
    Q_INVOKABLE int usableOffcutCount() const;

    int revision() const
    {
        return m_revision;
    }
    QString unitSuffix() const;
    /// Material names used in the project, as suggestions. Sheet materials
    /// (parts, stock sheets) and bar materials (linear parts, bar stock) are
    /// kept apart.
    QStringList materialOptions(bool linear) const;
    QStringList edgeBandOptions() const;
    QStringList grainOptions() const;

    /// Option index in edgeBandOptions for an id, 0 = none.
    int edgeBandOptionIndex(const QString &id) const;
    QString edgeBandIdForOption(int index) const;

    QUrl fileUrl() const
    {
        return m_fileUrl;
    }
    QString displayName() const;
    bool isModified() const;
    bool canUndo() const;
    bool canRedo() const;
    QString undoText() const;
    QString redoText() const;
    QStringList recentFiles() const
    {
        return m_recentFiles;
    }

    bool isBusy() const
    {
        return m_busy;
    }
    double progress() const
    {
        return m_progress;
    }
    bool hasSolution() const
    {
        return m_solution != nullptr;
    }
    bool isSolutionOutdated() const
    {
        return m_solutionOutdated;
    }
    QVariantList resultSheets() const;
    QVariantList unplacedParts() const;
    QVariantMap statistics() const;
    bool autoOptimize() const
    {
        return m_autoOptimize;
    }
    void setAutoOptimize(bool on);
    int colorScheme() const
    {
        return int(m_planColors.parts);
    }
    void setColorScheme(int scheme);
    int sheetPalette() const
    {
        return int(m_planColors.sheets);
    }
    void setSheetPalette(int palette);
    const PlanColors &planColors() const
    {
        return m_planColors;
    }
    double inputPanelWidth() const
    {
        return m_inputPanelWidth;
    }
    void setInputPanelWidth(double width);

    int highlightedPart() const
    {
        return m_highlightedPart;
    }
    void setHighlightedPart(int part);

    /// The solution and the project it was computed from (indices refer to it).
    const KutList::Solution *solution() const
    {
        return m_solution.get();
    }
    const KutList::Project &solutionProject() const
    {
        return m_solutionProject;
    }

    QString formatLength(KutList::Length l) const;
    /// Number of unplaced copies of a part in the current (not outdated) solution.
    int unplacedCount(int partIndex) const;
    std::optional<KutList::Length> parseLength(const QString &text) const;
    static QString problemText(KutList::Problem problem);

    // Options and project settings, accessed by key from QML.
    Q_INVOKABLE QVariant option(const QString &key) const;
    Q_INVOKABLE void setOption(const QString &key, const QVariant &value);

    Q_INVOKABLE void newProject();
    Q_INVOKABLE bool open(const QUrl &url);
    /// Loads the built-in example project as an untitled project.
    Q_INVOKABLE bool openExample();
    /// Records that the first-start question has been answered.
    Q_INVOKABLE void finishFirstStart();
    bool isFirstStart() const
    {
        return m_firstStart;
    }
    Q_INVOKABLE bool save();
    Q_INVOKABLE bool saveAs(const QUrl &url);
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void clearRecentFiles();
    /// Path to show for a file: the real path on the host for files from the Flatpak document portal.
    Q_INVOKABLE QString displayPathForUrl(const QUrl &url) const;

    Q_INVOKABLE void optimize();
    Q_INVOKABLE void cancel();

    /// Reads a CSV file and returns {ok, error, delimiter, headers, preview, mapping, fieldNames}.
    Q_INVOKABLE QVariantMap csvPreview(const QUrl &url, const QString &delimiter = QString());
    /// Imports parts from a CSV file. mapping holds a field index per column.
    /// Returns the number of imported parts, or -1 on error.
    /// target is "parts" or "sheets".
    Q_INVOKABLE int importCsv(const QUrl &url, const QString &delimiter, const QVariantList &mapping, bool hasHeader, const QString &target = QStringLiteral("parts"));

    Q_INVOKABLE QString fileNameForUrl(const QUrl &url) const;

    bool qrSupported() const;
    // Export of the current solution. Each returns false and emits errorOccurred on failure.
    Q_INVOKABLE bool exportPdf(const QUrl &url, bool partsList, bool cutLists, bool preCutPages);
    Q_INVOKABLE bool exportLabels(const QUrl &url, bool qrCode);
    Q_INVOKABLE bool exportCsv(const QUrl &url);
    /// Writes all sheets as SVG or PNG (by file extension); several sheets get "-1", "-2", ... appended.
    Q_INVOKABLE bool exportImages(const QUrl &url);

    /// All cuts of the solution in sawing order for the workshop mode:
    /// list of {sheet, cut, number, count, kind, text, sheetTitle}.
    Q_INVOKABLE QVariantList workshopSteps() const;
    /// Fence setting for a cut whose piece was measured (see Cut::measure):
    /// {valid, fence, warning}. text is the entered width.
    Q_INVOKABLE QVariantMap measuredFence(int sheet, int cut, const QString &text) const;

Q_SIGNALS:
    void projectChanged();
    void fileUrlChanged();
    void modifiedChanged();
    void undoStateChanged();
    void recentFilesChanged();
    void busyChanged();
    void progressChanged();
    void solutionChanged();
    void solutionOutdatedChanged();
    void autoOptimizeChanged();
    void planColorsChanged();
    void inputPanelWidthChanged();
    void firstStartChanged();
    void highlightedPartChanged();
    /// Shown as a passive notification in the UI.
    void message(const QString &text);
    void errorOccurred(const QString &text);

private:
    void setFileUrl(const QUrl &url);
    void replaceProject(const KutList::Project &project, const QUrl &url);
    void addRecentFile(const QUrl &url);
    void loadSettings();
    void saveSettings() const;
    void setSolutionOutdated(bool outdated);
    void onOptimizationFinished();
    void resetModels();

    KutList::Project m_project;
    int m_revision = 0;
    QUndoStack m_undoStack;
    QUrl m_fileUrl;
    QStringList m_recentFiles;
    mutable QHash<QString, QString> m_hostPaths; ///< document portal id → host path

    std::vector<ProjectTableModel *> m_models;
    PartsModel *m_parts = nullptr;
    SheetsModel *m_sheets = nullptr;
    EdgeBandsModel *m_edgeBands = nullptr;
    LinearPartsModel *m_linearParts = nullptr;
    LinearStockModel *m_linearStock = nullptr;

    bool m_busy = false;
    bool m_restartPending = false;
    double m_progress = 0.0;
    std::atomic<bool> m_cancel{false};
    std::atomic<int> m_progressDone{0};
    std::atomic<int> m_progressTotal{0};
    QTimer m_progressTimer;
    QTimer m_autoTimer;
    QFutureWatcher<KutList::Solution> m_watcher;
    KutList::Project m_runningProject;
    std::unique_ptr<KutList::Solution> m_solution;
    KutList::Project m_solutionProject;
    bool m_solutionOutdated = false;
    bool m_autoOptimize = false;
    PlanColors m_planColors;
    double m_inputPanelWidth = 0;
    bool m_firstStart = false;
    int m_highlightedPart = -1;
};
