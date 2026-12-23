// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "projectcontroller.h"
#include "project.h"
#include "solution.h"
#include "units.h"

#include <QRegularExpression>
#ifdef HAVE_QTDBUS
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#endif
#include "tablemodels.h"

#include "csvimport.h"
#include "exporters.h"
#include "optimizer.h"
#include "projectio.h"
#include "stock.h"

#include <KConfigGroup>
#include <kconfig_version.h>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QFile>
#include <QSet>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QStringDecoder>
#include <QtConcurrent>

using namespace KutList;

namespace
{

/// Undo command that swaps whole project snapshots. Projects are small, so
/// this is simple and makes every operation (including paste and import)
/// undoable without per-operation code.
class SnapshotCommand : public QUndoCommand
{
public:
    SnapshotCommand(ProjectController *controller, Project before, Project after, const QString &text)
        : QUndoCommand(text)
        , m_controller(controller)
        , m_before(std::move(before))
        , m_after(std::move(after))
    {
    }

    void undo() override
    {
        m_controller->setProjectInternal(m_before);
    }
    void redo() override
    {
        m_controller->setProjectInternal(m_after);
    }

private:
    ProjectController *m_controller;
    Project m_before;
    Project m_after;
};

constexpr int kMaxRecentFiles = 10;

Project defaultProject()
{
    Project p;

    EdgeBand e;
    e.id = Project::newId();
    e.name = i18nc("Example edge band", "ABS 0.5 mm");
    e.thickness = fromMillimetres(0.5);
    e.height = fromMillimetres(22);
    e.allowance = p.defaultAllowance;
    e.pricePerMetre = 1;
    p.edgeBands.push_back(e);

    StockSheet s;
    s.name = i18nc("Example stock sheet", "Full sheet");
    s.length = fromMillimetres(2800);
    s.width = fromMillimetres(2070);
    s.quantity = 0;
    s.material = i18nc("default material", "Example stock material");
    s.thickness = fromMillimetres(19);
    s.grain = Grain::Length;
    s.price = 10;
    p.sheets.push_back(s);

    LinearStock b;
    b.name = i18nc("Example bar stock", "Full bar");
    b.length = fromMillimetres(2000);
    b.quantity = 0;
    b.material = i18nc("default bar stock", "Example bar material");
    b.price = 1;
    p.linearStock.push_back(b);

    return p;
}

QString readText(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = f.errorString();
        return {};
    }
    const QByteArray data = f.readAll();
    // Spreadsheets often export Latin-1; fall back to it if UTF-8 is invalid.
    QStringDecoder utf8(QStringDecoder::Utf8);
    QString text = utf8(data);
    if (utf8.hasError()) {
        text = QString::fromLatin1(data);
    }
    if (text.startsWith(QChar(0xFEFF))) {
        text.remove(0, 1);
    }
    return text;
}

QChar delimiterFromString(const QString &s, const QString &text)
{
    if (s == QLatin1String("tab")) {
        return QLatin1Char('\t');
    }
    if (s.size() == 1) {
        return s.at(0);
    }
    return CsvImport::detectDelimiter(text);
}

QStringList csvFieldNames()
{
    return {
        i18nc("csv import: do not import this column", "Ignore"),
        i18nc("csv import field", "Name"),
        i18nc("csv import field", "Length"),
        i18nc("csv import field", "Width"),
        i18nc("csv import field", "Quantity"),
        i18nc("csv import field", "Material"),
        i18nc("csv import field", "Grain"),
        i18nc("csv import field", "Edge L1"),
        i18nc("csv import field", "Edge L2"),
        i18nc("csv import field", "Edge W1"),
        i18nc("csv import field", "Edge W2"),
        i18nc("csv import field", "Use"),
        i18nc("csv import field", "Priority"),
        i18nc("csv import field", "Thickness"),
        i18nc("csv import field", "Price"),
    };
}

} // namespace

ProjectController::ProjectController(QObject *parent)
    : QObject(parent)
    , m_project(defaultProject())
{
    m_parts = new PartsModel(this);
    m_sheets = new SheetsModel(this);
    m_edgeBands = new EdgeBandsModel(this);
    m_linearParts = new LinearPartsModel(this);
    m_linearStock = new LinearStockModel(this);
    m_models = {m_parts, m_sheets, m_edgeBands, m_linearParts, m_linearStock};

    connect(&m_undoStack, &QUndoStack::cleanChanged, this, &ProjectController::modifiedChanged);
    connect(&m_undoStack, &QUndoStack::indexChanged, this, &ProjectController::undoStateChanged);

    m_progressTimer.setInterval(100);
    connect(&m_progressTimer, &QTimer::timeout, this, [this] {
        const int total = m_progressTotal.load();
        const double p = total > 0 ? double(m_progressDone.load()) / total : 0.0;
        if (!qFuzzyCompare(p + 1.0, m_progress + 1.0)) {
            m_progress = p;
            Q_EMIT progressChanged();
        }
    });

    m_autoTimer.setSingleShot(true);
    m_autoTimer.setInterval(800);
    connect(&m_autoTimer, &QTimer::timeout, this, &ProjectController::optimize);

    connect(&m_watcher, &QFutureWatcher<Solution>::finished, this, &ProjectController::onOptimizationFinished);
    // Row warnings in the parts table depend on the solution.
    auto refreshParts = [this] {
        m_parts->projectReplaced(m_project, m_project);
        m_linearParts->projectReplaced(m_project, m_project);
    };
    connect(this, &ProjectController::solutionChanged, this, refreshParts);
    connect(this, &ProjectController::solutionOutdatedChanged, this, refreshParts);

    loadSettings();
}

ProjectController::~ProjectController()
{
    m_cancel = true;
    m_watcher.waitForFinished();
}

PartsModel *ProjectController::parts() const
{
    return m_parts;
}
SheetsModel *ProjectController::sheets() const
{
    return m_sheets;
}
EdgeBandsModel *ProjectController::edgeBands() const
{
    return m_edgeBands;
}

void ProjectController::modify(const QString &actionText, const std::function<void(Project &)> &change)
{
    Project after = m_project;
    change(after);
    if (after == m_project) {
        // Still notify views so that rejected input is reverted in the cell.
        resetModels();
        return;
    }
    m_undoStack.push(new SnapshotCommand(this, m_project, std::move(after), actionText));
}

void ProjectController::setProjectInternal(const Project &project)
{
    const Project before = std::exchange(m_project, project);
    for (ProjectTableModel *m : m_models) {
        m->projectReplaced(before, m_project);
    }
    ++m_revision;
    Q_EMIT projectChanged();
    if (m_solution) {
        setSolutionOutdated(true);
    }
    if (m_autoOptimize) {
        m_autoTimer.start();
    }
}

void ProjectController::resetModels()
{
    for (ProjectTableModel *m : m_models) {
        m->projectReplaced(m_project, m_project);
    }
}

QString ProjectController::unitSuffix() const
{
    return unitToString(m_project.unit);
}

QStringList ProjectController::materialOptions(bool linear) const
{
    // Names already used in the project, as suggestions for the material cells.
    QStringList l;
    QSet<QString> seen;
    auto add = [&](const QString &name) {
        const QString n = name.trimmed();
        if (!n.isEmpty() && !seen.contains(KutList::materialKey(n))) {
            seen.insert(KutList::materialKey(n));
            l << n;
        }
    };
    if (linear) {
        for (const auto &b : m_project.linearStock) {
            add(b.material);
        }
        for (const auto &lp : m_project.linearParts) {
            add(lp.material);
        }
    } else {
        for (const auto &s : m_project.sheets) {
            add(s.material);
        }
        for (const auto &pt : m_project.parts) {
            add(pt.material);
        }
    }
    l.sort(Qt::CaseInsensitive);
    return l;
}

QStringList ProjectController::edgeBandOptions() const
{
    QStringList l{i18nc("no edge banding", "None")};
    for (const auto &e : m_project.edgeBands) {
        l << (e.name.isEmpty() ? i18nc("edge band without a name", "(unnamed)") : e.name);
    }
    return l;
}

QStringList ProjectController::grainOptions() const
{
    return {i18nc("grain direction", "None"), i18nc("grain direction", "Along length"), i18nc("grain direction", "Along width")};
}

int ProjectController::edgeBandOptionIndex(const QString &id) const
{
    for (size_t i = 0; i < m_project.edgeBands.size(); ++i) {
        if (m_project.edgeBands[i].id == id) {
            return int(i) + 1;
        }
    }
    return 0;
}

QString ProjectController::edgeBandIdForOption(int index) const
{
    if (index <= 0 || index > int(m_project.edgeBands.size())) {
        return {};
    }
    return m_project.edgeBands[index - 1].id;
}

QString ProjectController::displayName() const
{
    if (m_fileUrl.isEmpty()) {
        return i18nc("name of a project that was not saved yet", "Untitled");
    }
    return m_fileUrl.fileName();
}

bool ProjectController::isModified() const
{
    return !m_undoStack.isClean();
}

bool ProjectController::canUndo() const
{
    return m_undoStack.canUndo();
}

bool ProjectController::canRedo() const
{
    return m_undoStack.canRedo();
}

QString ProjectController::undoText() const
{
    return m_undoStack.undoText();
}

QString ProjectController::redoText() const
{
    return m_undoStack.redoText();
}

QString ProjectController::formatLength(Length l) const
{
    return KutList::formatLength(l, m_project.unit);
}

std::optional<Length> ProjectController::parseLength(const QString &text) const
{
    return KutList::parseLength(text, m_project.unit);
}

QString ProjectController::problemText(Problem problem)
{
    switch (problem) {
    case Problem::None:
        return {};
    case Problem::NonPositiveSize:
        return i18n("Length and width must be greater than zero.");
    case Problem::InvalidQuantity:
        return i18n("The quantity is not valid.");
    case Problem::EdgeBandTooThick:
        return i18n("The edge banding is thicker than the part.");
    case Problem::UnknownEdgeBand:
        return i18n("The edge band does not exist.");
    case Problem::TrimTooLarge:
        return i18n("The trim leaves no usable area on this sheet.");
    }
    return {};
}

QVariant ProjectController::option(const QString &key) const
{
    const Project &p = m_project;
    if (key == QLatin1String("name")) {
        return p.name;
    }
    if (key == QLatin1String("unit")) {
        return int(p.unit);
    }
    if (key == QLatin1String("kerf")) {
        return formatLength(p.kerf);
    }
    if (key == QLatin1String("trimTop")) {
        return formatLength(p.trim.top);
    }
    if (key == QLatin1String("trimBottom")) {
        return formatLength(p.trim.bottom);
    }
    if (key == QLatin1String("trimLeft")) {
        return formatLength(p.trim.left);
    }
    if (key == QLatin1String("trimRight")) {
        return formatLength(p.trim.right);
    }
    if (key == QLatin1String("subtractEdgeThickness")) {
        return p.subtractEdgeThickness;
    }
    if (key == QLatin1String("defaultAllowance")) {
        return formatLength(p.defaultAllowance);
    }
    if (key == QLatin1String("minEdgeOverhang")) {
        return formatLength(p.minEdgeOverhang);
    }
    if (key == QLatin1String("objective")) {
        return int(p.options.objective);
    }
    if (key == QLatin1String("firstCut")) {
        return int(p.options.firstCut);
    }
    if (key == QLatin1String("singleSheetSize")) {
        return p.options.singleSheetSize;
    }
    if (key == QLatin1String("considerMaterial")) {
        return p.options.considerMaterial;
    }
    if (key == QLatin1String("considerGrain")) {
        return p.options.considerGrain;
    }
    if (key == QLatin1String("timeLimit")) {
        return p.options.timeLimitMs / 1000.0;
    }
    if (key == QLatin1String("randomRuns")) {
        return p.options.randomRuns;
    }
    if (key == QLatin1String("generations")) {
        return p.options.generations;
    }
    if (key == QLatin1String("fenceEnabled")) {
        return p.fence.enabled;
    }
    if (key == QLatin1String("fenceMax")) {
        return formatLength(p.fence.max);
    }
    if (key == QLatin1String("fenceMinStrip")) {
        return formatLength(p.fence.minStrip);
    }
    if (key == QLatin1String("preCutEnabled")) {
        return p.preCut.enabled;
    }
    if (key == QLatin1String("preCutMaxLength")) {
        return formatLength(p.preCut.maxLength);
    }
    if (key == QLatin1String("preCutMaxWidth")) {
        return formatLength(p.preCut.maxWidth);
    }
    if (key == QLatin1String("preCutKerf")) {
        return formatLength(p.preCut.kerf);
    }
    if (key == QLatin1String("preCutTolerance")) {
        return formatLength(p.preCut.tolerance);
    }
    if (key == QLatin1String("preCutGap")) {
        return formatLength(p.preCut.gap());
    }
    if (key == QLatin1String("currency")) {
        return p.currency;
    }
    if (key == QLatin1String("minOffcutLength")) {
        return formatLength(p.minOffcutLength);
    }
    if (key == QLatin1String("minOffcutWidth")) {
        return formatLength(p.minOffcutWidth);
    }
    if (key == QLatin1String("minBarOffcut")) {
        return formatLength(p.minBarOffcut);
    }
    if (key == QLatin1String("barTrim")) {
        return formatLength(p.barTrim);
    }
    qWarning() << "Unknown option" << key;
    return {};
}

void ProjectController::setOption(const QString &key, const QVariant &value)
{
    auto setLength = [&](Length &target) {
        const auto l = parseLength(value.toString());
        if (l && *l >= 0) {
            target = *l;
        }
    };
    modify(i18nc("@action undo text", "Change settings"), [&](Project &p) {
        if (key == QLatin1String("name")) {
            p.name = value.toString();
        } else if (key == QLatin1String("unit")) {
            p.unit = Unit(std::clamp(value.toInt(), 0, 2));
        } else if (key == QLatin1String("kerf")) {
            setLength(p.kerf);
        } else if (key == QLatin1String("trimTop")) {
            setLength(p.trim.top);
        } else if (key == QLatin1String("trimBottom")) {
            setLength(p.trim.bottom);
        } else if (key == QLatin1String("trimLeft")) {
            setLength(p.trim.left);
        } else if (key == QLatin1String("trimRight")) {
            setLength(p.trim.right);
        } else if (key == QLatin1String("subtractEdgeThickness")) {
            p.subtractEdgeThickness = value.toBool();
        } else if (key == QLatin1String("defaultAllowance")) {
            setLength(p.defaultAllowance);
        } else if (key == QLatin1String("minEdgeOverhang")) {
            setLength(p.minEdgeOverhang);
        } else if (key == QLatin1String("objective")) {
            p.options.objective = Objective(std::clamp(value.toInt(), 0, 2));
        } else if (key == QLatin1String("firstCut")) {
            p.options.firstCut = FirstCut(std::clamp(value.toInt(), 0, 2));
        } else if (key == QLatin1String("singleSheetSize")) {
            p.options.singleSheetSize = value.toBool();
        } else if (key == QLatin1String("considerMaterial")) {
            p.options.considerMaterial = value.toBool();
        } else if (key == QLatin1String("considerGrain")) {
            p.options.considerGrain = value.toBool();
        } else if (key == QLatin1String("timeLimit")) {
            p.options.timeLimitMs = std::clamp(int(value.toDouble() * 1000.0), 100, 600000);
        } else if (key == QLatin1String("randomRuns")) {
            p.options.randomRuns = std::clamp(value.toInt(), 0, 100000);
        } else if (key == QLatin1String("generations")) {
            p.options.generations = std::clamp(value.toInt(), 0, 10000);
        } else if (key == QLatin1String("fenceEnabled")) {
            p.fence.enabled = value.toBool();
        } else if (key == QLatin1String("fenceMax")) {
            setLength(p.fence.max);
        } else if (key == QLatin1String("fenceMinStrip")) {
            setLength(p.fence.minStrip);
        } else if (key == QLatin1String("preCutEnabled")) {
            p.preCut.enabled = value.toBool();
        } else if (key == QLatin1String("preCutMaxLength")) {
            setLength(p.preCut.maxLength);
        } else if (key == QLatin1String("preCutMaxWidth")) {
            setLength(p.preCut.maxWidth);
        } else if (key == QLatin1String("preCutKerf")) {
            setLength(p.preCut.kerf);
        } else if (key == QLatin1String("preCutTolerance")) {
            setLength(p.preCut.tolerance);
        } else if (key == QLatin1String("currency")) {
            p.currency = value.toString().trimmed();
        } else if (key == QLatin1String("minOffcutLength")) {
            setLength(p.minOffcutLength);
        } else if (key == QLatin1String("minOffcutWidth")) {
            setLength(p.minOffcutWidth);
        } else if (key == QLatin1String("minBarOffcut")) {
            setLength(p.minBarOffcut);
        } else if (key == QLatin1String("barTrim")) {
            setLength(p.barTrim);
        } else {
            qWarning() << "Unknown option" << key;
        }
    });
    // Rejected values: make sure the UI shows the stored value again.
    ++m_revision;
    Q_EMIT projectChanged();
}

void ProjectController::newProject()
{
    cancel();
    m_undoStack.clear();
    setProjectInternal(defaultProject());
    m_solution.reset();
    setSolutionOutdated(false);
    Q_EMIT solutionChanged();
    setFileUrl({});
    m_undoStack.setClean();
    Q_EMIT modifiedChanged();
}

bool ProjectController::open(const QUrl &url)
{
    const QString path = url.isLocalFile() ? url.toLocalFile() : url.toString();
    const auto result = ProjectIO::load(path);
    if (!result.ok) {
        Q_EMIT errorOccurred(i18n("Could not open %1: %2", url.fileName(), result.error));
        return false;
    }
    replaceProject(result.project, url);
    addRecentFile(url);
    return true;
}

bool ProjectController::openExample()
{
    // Embedded from docs/examples, see src/app/CMakeLists.txt.
    const auto result = ProjectIO::load(QStringLiteral(":/examples/base-cabinet.kutlist"));
    if (!result.ok) {
        Q_EMIT errorOccurred(i18n("Could not open the example project: %1", result.error));
        return false;
    }
    // Untitled, so that saving asks for a file name.
    replaceProject(result.project, {});
    return true;
}

void ProjectController::replaceProject(const Project &project, const QUrl &url)
{
    cancel();
    m_undoStack.clear();
    setProjectInternal(project);
    m_solution.reset();
    setSolutionOutdated(false);
    Q_EMIT solutionChanged();
    setFileUrl(url);
    m_undoStack.setClean();
    Q_EMIT modifiedChanged();
}

void ProjectController::finishFirstStart()
{
    if (!m_firstStart) {
        return;
    }
    m_firstStart = false;
    saveSettings();
    Q_EMIT firstStartChanged();
}

bool ProjectController::save()
{
    if (m_fileUrl.isEmpty()) {
        return false;
    }
    return saveAs(m_fileUrl);
}

bool ProjectController::saveAs(const QUrl &url)
{
    QString path = url.isLocalFile() ? url.toLocalFile() : url.toString();
    QUrl target = url;
    if (QFileInfo(path).suffix().isEmpty()) {
        path += QStringLiteral(".kutlist");
        target = QUrl::fromLocalFile(path);
    }
    QString error;
    if (!ProjectIO::save(m_project, path, &error)) {
        Q_EMIT errorOccurred(i18n("Could not save %1: %2", target.fileName(), error));
        return false;
    }
    setFileUrl(target);
    addRecentFile(target);
    m_undoStack.setClean();
    Q_EMIT modifiedChanged();
    Q_EMIT message(i18n("Saved %1", target.fileName()));
    return true;
}

void ProjectController::undo()
{
    m_undoStack.undo();
}

void ProjectController::redo()
{
    m_undoStack.redo();
}

void ProjectController::setFileUrl(const QUrl &url)
{
    if (m_fileUrl == url) {
        return;
    }
    m_fileUrl = url;
    Q_EMIT fileUrlChanged();
}

QString ProjectController::displayPathForUrl(const QUrl &url) const
{
    if (!url.isLocalFile()) {
        return url.toDisplayString();
    }
    const QString path = url.toLocalFile();
#ifdef HAVE_QTDBUS
    // Inside Flatpak, files opened with the file dialog come through the
    // document portal as /run/flatpak/doc/<id>/<name> (or /run/user/<uid>/doc/...).
    // Ask the portal for the path on the host.
    static const QRegularExpression docPath(QStringLiteral("^/run/(?:flatpak|user/\\d+)/doc/([^/]+)/"));
    const QRegularExpressionMatch m = docPath.match(path);
    if (m.hasMatch()) {
        auto cached = m_hostPaths.constFind(m.captured(1));
        if (cached != m_hostPaths.constEnd()) {
            return cached.value().isEmpty() ? path : cached.value();
        }
        QString host;
        QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.portal.Documents"),
                                                           QStringLiteral("/org/freedesktop/portal/documents"),
                                                           QStringLiteral("org.freedesktop.portal.Documents"),
                                                           QStringLiteral("GetHostPaths"));
        call << QStringList{m.captured(1)};
        const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, 2000);
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            // a{say}: document id → host path as a null-terminated byte string.
            const QDBusArgument arg = reply.arguments().constFirst().value<QDBusArgument>();
            arg.beginMap();
            while (!arg.atEnd()) {
                QString id;
                QByteArray bytes;
                arg.beginMapEntry();
                arg >> id >> bytes;
                arg.endMapEntry();
                if (id == m.captured(1)) {
                    host = QString::fromLocal8Bit(bytes.constData());
                }
            }
            arg.endMap();
        }
        m_hostPaths.insert(m.captured(1), host);
        return host.isEmpty() ? path : host;
    }
#endif
    return path;
}

void ProjectController::addRecentFile(const QUrl &url)
{
    const QString s = url.toString();
    // The same file can come back under another portal path; keep one entry.
    const QString display = displayPathForUrl(url);
    m_recentFiles.removeIf([&](const QString &entry) {
        return entry == s || displayPathForUrl(QUrl(entry)) == display;
    });
    m_recentFiles.prepend(s);
    while (m_recentFiles.size() > kMaxRecentFiles) {
        m_recentFiles.removeLast();
    }
    saveSettings();
    Q_EMIT recentFilesChanged();
}

void ProjectController::clearRecentFiles()
{
    m_recentFiles.clear();
    saveSettings();
    Q_EMIT recentFilesChanged();
}

QString ProjectController::fileNameForUrl(const QUrl &url) const
{
    return url.fileName();
}

void ProjectController::loadSettings()
{
    const KConfigGroup general = KSharedConfig::openConfig()->group(QStringLiteral("General"));
    // Checked by key: the General group itself also exists in kdeglobals.
    // Earlier versions already wrote AutoOptimize, so existing users are not asked.
    m_firstStart = !general.hasKey("FirstStartDone") && !general.hasKey("AutoOptimize");
    m_autoOptimize = general.readEntry("AutoOptimize", false);
    m_inputPanelWidth = general.readEntry("InputPanelWidth", 0.0);
    m_recentFiles = KSharedConfig::openConfig()->group(QStringLiteral("RecentFiles")).readEntry("Files", QStringList());
}

void ProjectController::saveSettings() const
{
    auto config = KSharedConfig::openConfig();
    config->group(QStringLiteral("General")).writeEntry("AutoOptimize", m_autoOptimize);
    config->group(QStringLiteral("General")).writeEntry("InputPanelWidth", m_inputPanelWidth);
    if (!m_firstStart) {
        config->group(QStringLiteral("General")).writeEntry("FirstStartDone", true);
    }
    config->group(QStringLiteral("RecentFiles")).writeEntry("Files", m_recentFiles);
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
    config->syncNow();
#else
    config->sync();
#endif
}

void ProjectController::setAutoOptimize(bool on)
{
    if (m_autoOptimize == on) {
        return;
    }
    m_autoOptimize = on;
    saveSettings();
    Q_EMIT autoOptimizeChanged();
    if (on && (!m_solution || m_solutionOutdated)) {
        m_autoTimer.start();
    }
}

void ProjectController::setInputPanelWidth(double width)
{
    if (qFuzzyCompare(m_inputPanelWidth, width)) {
        return;
    }
    m_inputPanelWidth = width;
    saveSettings();
    Q_EMIT inputPanelWidthChanged();
}

void ProjectController::setHighlightedPart(int part)
{
    if (m_highlightedPart == part) {
        return;
    }
    m_highlightedPart = part;
    Q_EMIT highlightedPartChanged();
}

void ProjectController::setSolutionOutdated(bool outdated)
{
    if (m_solutionOutdated == outdated) {
        return;
    }
    m_solutionOutdated = outdated;
    Q_EMIT solutionOutdatedChanged();
}

void ProjectController::optimize()
{
    m_autoTimer.stop();
    if (m_busy) {
        // Restart with the current project once the running job has stopped.
        m_restartPending = true;
        m_cancel = true;
        return;
    }
    m_runningProject = m_project;
    m_cancel = false;
    m_progressDone = 0;
    m_progressTotal = 0;
    m_progress = 0.0;
    m_busy = true;
    Q_EMIT busyChanged();
    Q_EMIT progressChanged();
    m_progressTimer.start();

    const Project project = m_runningProject;
    m_watcher.setFuture(QtConcurrent::run([this, project]() {
        Optimizer::Control control;
        control.cancel = &m_cancel;
        control.progress = [this](int done, int total) {
            m_progressDone = done;
            m_progressTotal = total;
        };
        return Optimizer::optimize(project, control);
    }));
}

void ProjectController::cancel()
{
    m_autoTimer.stop();
    m_restartPending = false;
    if (m_busy) {
        m_cancel = true;
    }
}

void ProjectController::onOptimizationFinished()
{
    m_progressTimer.stop();
    m_busy = false;
    Q_EMIT busyChanged();

    const bool restart = m_restartPending;
    m_restartPending = false;
    Solution result = m_watcher.result();
    if (!restart) {
        // A cancelled run still holds the best solution found so far.
        m_solution = std::make_unique<Solution>(std::move(result));
        m_solutionProject = m_runningProject;
        setSolutionOutdated(!(m_solutionProject == m_project));
        m_progress = 1.0;
        Q_EMIT progressChanged();
        Q_EMIT solutionChanged();
        if (m_solution->cancelled) {
            Q_EMIT message(i18n("Optimization cancelled. Showing the best result found so far."));
        }
    } else {
        optimize();
    }
}

QVariantList ProjectController::resultSheets() const
{
    QVariantList list;
    if (!m_solution) {
        return list;
    }
    const Project &p = m_solutionProject;
    for (size_t i = 0; i < m_solution->sheets.size(); ++i) {
        const SheetLayout &s = m_solution->sheets[i];
        const StockSheet &stock = p.sheets[s.stockIndex];
        QVariantMap e;
        e[QStringLiteral("index")] = int(i);
        e[QStringLiteral("name")] = stock.name;
        e[QStringLiteral("material")] = stock.material;
        e[QStringLiteral("size")] = QStringLiteral("%1 × %2 %3").arg(KutList::formatLength(s.length, p.unit), KutList::formatLength(s.width, p.unit), unitToString(p.unit));
        e[QStringLiteral("aspect")] = s.width > 0 ? double(s.length) / double(s.width) : 1.0;
        e[QStringLiteral("parts")] = int(s.placements.size());
        e[QStringLiteral("cuts")] = int(s.cuts.size());
        e[QStringLiteral("usage")] = s.usage();
        e[QStringLiteral("panels")] = int(s.roughPanels.size());
        list << e;
    }
    return list;
}

QVariantList ProjectController::unplacedParts() const
{
    QVariantList list;
    if (!m_solution) {
        return list;
    }
    const Project &p = m_solutionProject;
    for (const UnplacedPart &u : m_solution->unplaced) {
        const Part &part = p.parts[u.partIndex];
        const CutSize cs = cutSize(part, p);
        QVariantMap e;
        e[QStringLiteral("partIndex")] = u.partIndex;
        e[QStringLiteral("name")] = part.name.isEmpty() ? i18n("Row %1", u.partIndex + 1) : part.name;
        e[QStringLiteral("count")] = u.count;
        e[QStringLiteral("size")] = QStringLiteral("%1 × %2").arg(KutList::formatLength(cs.length, p.unit), KutList::formatLength(cs.width, p.unit));
        list << e;
    }
    return list;
}

QVariantMap ProjectController::statistics() const
{
    QVariantMap m;
    if (!m_solution) {
        return m;
    }
    const Project &p = m_solutionProject;
    const Statistics &st = m_solution->stats;
    const QString areaUnit = p.unit == Unit::Inch ? QStringLiteral("ft²") : QStringLiteral("m²");
    auto area = [&](Area a) {
        return QStringLiteral("%1 %2").arg(KutList::formatArea(a, p.unit), areaUnit);
    };
    auto percent = [&](Area a) {
        return st.sheetArea > 0 ? QLocale().toString(100.0 * double(a) / double(st.sheetArea), 'f', 1) + QStringLiteral(" %") : QString();
    };
    m[QStringLiteral("sheets")] = st.sheetCount;
    m[QStringLiteral("parts")] = st.partCount;
    m[QStringLiteral("unplaced")] = st.unplacedCount;
    m[QStringLiteral("sheetArea")] = area(st.sheetArea);
    m[QStringLiteral("partsArea")] = area(st.partsArea);
    m[QStringLiteral("usage")] = percent(st.partsArea);
    m[QStringLiteral("offcutArea")] = area(st.offcutArea);
    m[QStringLiteral("offcutPercent")] = percent(st.offcutArea);
    m[QStringLiteral("trimArea")] = area(st.trimArea);
    m[QStringLiteral("kerfArea")] = area(st.kerfArea);
    m[QStringLiteral("cuts")] = st.cutCount;
    // Cut length is shown in metres (or feet), which is what saw operators think in.
    m[QStringLiteral("cutLength")] = p.unit == Unit::Inch ? QStringLiteral("%1 ft").arg(st.cutLength / 3048.0, 0, 'f', 1)
                                                         : QStringLiteral("%1 m").arg(st.cutLength / 10000.0, 0, 'f', 2);
    m[QStringLiteral("runs")] = m_solution->runs;
    m[QStringLiteral("roughCuts")] = st.roughCutCount;
    m[QStringLiteral("roughCutLength")] = p.unit == Unit::Inch ? QStringLiteral("%1 ft").arg(st.roughCutLength / 3048.0, 0, 'f', 1)
                                                              : QStringLiteral("%1 m").arg(st.roughCutLength / 10000.0, 0, 'f', 2);
    m[QStringLiteral("fenceChanges")] = st.fenceChanges;
    m[QStringLiteral("guideRailCuts")] = st.guideRailCuts;
    m[QStringLiteral("toleranceArea")] = area(st.toleranceArea);
    m[QStringLiteral("oversized")] = st.oversizedCount;
    m[QStringLiteral("fenceSettings")] = st.fenceSettings;
    m[QStringLiteral("hasCost")] = st.hasCost;
    m[QStringLiteral("usableOffcuts")] = st.usableOffcutCount;
    m[QStringLiteral("usableOffcutArea")] = area(st.usableOffcutArea);
    m[QStringLiteral("bars")] = st.barCount;
    m[QStringLiteral("barPieces")] = st.linearPieceCount;
    m[QStringLiteral("barUsage")] = st.barLength > 0 ? QLocale().toString(100.0 * st.linearUsage(), 'f', 1) + QStringLiteral(" %") : QString();
    m[QStringLiteral("barLength")] = p.unit == Unit::Inch ? QStringLiteral("%1 ft").arg(st.barLength / 3048.0, 0, 'f', 1)
                                                         : QStringLiteral("%1 m").arg(st.barLength / 10000.0, 0, 'f', 2);
    m[QStringLiteral("usableBarOffcutLength")] = p.unit == Unit::Inch ? QStringLiteral("%1 ft").arg(st.usableBarOffcutLength / 3048.0, 0, 'f', 1)
                                                                     : QStringLiteral("%1 m").arg(st.usableBarOffcutLength / 10000.0, 0, 'f', 2);
    m[QStringLiteral("barUnplaced")] = st.linearUnplacedCount;
    auto money = [&](double v) {
        return QStringLiteral("%1 %2").arg(QLocale().toString(v, 'f', 2), p.currency);
    };
    m[QStringLiteral("materialCost")] = money(st.materialCost);
    m[QStringLiteral("edgeBandCost")] = money(st.edgeBandCost);
    m[QStringLiteral("totalCost")] = money(st.materialCost + st.edgeBandCost + st.linearCost);
    m[QStringLiteral("linearCost")] = money(st.linearCost);

    QVariantList bands;
    for (const auto &[id, length] : st.edgeBandLength) {
        const EdgeBand *e = p.edgeBand(id);
        QVariantMap b;
        b[QStringLiteral("name")] = e ? e->name : id;
        b[QStringLiteral("length")] = p.unit == Unit::Inch ? QStringLiteral("%1 ft").arg(length / 3048.0, 0, 'f', 1)
                                                          : QStringLiteral("%1 m").arg(length / 10000.0, 0, 'f', 2);
        bands << b;
    }
    m[QStringLiteral("edgeBands")] = bands;
    return m;
}

QVariantMap ProjectController::csvPreview(const QUrl &url, const QString &delimiter)
{
    QVariantMap result;
    QString error;
    const QString text = readText(url.isLocalFile() ? url.toLocalFile() : url.toString(), &error);
    if (!error.isEmpty()) {
        result[QStringLiteral("ok")] = false;
        result[QStringLiteral("error")] = error;
        return result;
    }
    const QChar delim = delimiterFromString(delimiter, text);
    const QList<QStringList> rows = CsvImport::parse(text, delim);
    int columns = 0;
    for (const QStringList &r : rows) {
        columns = std::max(columns, int(r.size()));
    }
    QVariantList preview;
    for (int i = 0; i < std::min(int(rows.size()), 8); ++i) {
        QStringList r = rows[i];
        while (r.size() < columns) {
            r << QString();
        }
        preview << QVariant(r);
    }
    QVariantList mapping;
    bool anyGuessed = false;
    for (int c = 0; c < columns; ++c) {
        const auto f = rows.isEmpty() ? CsvImport::Field::Ignore : CsvImport::guessField(rows[0].value(c));
        anyGuessed = anyGuessed || f != CsvImport::Field::Ignore;
        mapping << int(f);
    }
    if (!anyGuessed) {
        // No header recognized: assume name, length, width, quantity.
        const QList<CsvImport::Field> fallback = {CsvImport::Field::Name, CsvImport::Field::Length, CsvImport::Field::Width, CsvImport::Field::Quantity};
        for (int c = 0; c < columns && c < fallback.size(); ++c) {
            mapping[c] = int(fallback[c]);
        }
    }
    QString delimName = QString(delim);
    if (delim == QLatin1Char('\t')) {
        delimName = QStringLiteral("tab");
    }
    result[QStringLiteral("ok")] = true;
    result[QStringLiteral("delimiter")] = delimName;
    result[QStringLiteral("columns")] = columns;
    result[QStringLiteral("rows")] = int(rows.size());
    result[QStringLiteral("preview")] = preview;
    result[QStringLiteral("mapping")] = mapping;
    result[QStringLiteral("hasHeader")] = anyGuessed;
    result[QStringLiteral("fieldNames")] = csvFieldNames();
    return result;
}

int ProjectController::importCsv(const QUrl &url, const QString &delimiter, const QVariantList &mapping, bool hasHeader, const QString &target)
{
    QString error;
    const QString text = readText(url.isLocalFile() ? url.toLocalFile() : url.toString(), &error);
    if (!error.isEmpty()) {
        Q_EMIT errorOccurred(i18n("Could not read %1: %2", url.fileName(), error));
        return -1;
    }
    const QList<QStringList> rows = CsvImport::parse(text, delimiterFromString(delimiter, text));
    QList<CsvImport::Field> fields;
    for (const QVariant &v : mapping) {
        fields << CsvImport::Field(std::clamp(v.toInt(), 0, int(CsvImport::Field::Price)));
    }
    if (target == QLatin1String("sheets")) {
        const CsvImport::Result r = CsvImport::toSheets(rows, fields, hasHeader, m_project);
        if (r.sheets.empty()) {
            Q_EMIT errorOccurred(i18n("No stock sheets found in %1. Check the column assignment.", url.fileName()));
            return 0;
        }
        modify(i18nc("@action undo text", "Import stock sheets from CSV"), [&](Project &p) {
            p.sheets.insert(p.sheets.end(), r.sheets.begin(), r.sheets.end());
        });
        if (r.skippedRows > 0) {
            Q_EMIT message(i18np("Imported %2 stock sheets, skipped 1 row without size.",
                                 "Imported %2 stock sheets, skipped %1 rows without size.",
                                 r.skippedRows,
                                 int(r.sheets.size())));
        } else {
            Q_EMIT message(i18np("Imported 1 stock sheet.", "Imported %1 stock sheets.", int(r.sheets.size())));
        }
        return int(r.sheets.size());
    }
    const CsvImport::Result r = CsvImport::toParts(rows, fields, hasHeader, m_project);
    if (r.parts.empty()) {
        Q_EMIT errorOccurred(i18n("No parts found in %1. Check the column assignment.", url.fileName()));
        return 0;
    }
    modify(i18nc("@action undo text", "Import CSV"), [&](Project &p) {
        p.edgeBands.insert(p.edgeBands.end(), r.newEdgeBands.begin(), r.newEdgeBands.end());
        p.parts.insert(p.parts.end(), r.parts.begin(), r.parts.end());
    });
    if (r.skippedRows > 0) {
        Q_EMIT message(i18np("Imported %2 parts, skipped 1 row without size.", "Imported %2 parts, skipped %1 rows without size.", r.skippedRows, int(r.parts.size())));
    } else {
        Q_EMIT message(i18np("Imported 1 part.", "Imported %1 parts.", int(r.parts.size())));
    }
    return int(r.parts.size());
}

bool ProjectController::qrSupported() const
{
    return KutList::Export::hasQrSupport();
}

namespace
{
QString localPath(const QUrl &url)
{
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}
}

bool ProjectController::exportPdf(const QUrl &url, bool partsList, bool cutLists, bool preCutPages)
{
    if (!m_solution) {
        return false;
    }
    KutList::Export::PdfOptions o;
    o.partsList = partsList;
    o.cutLists = cutLists;
    o.preCutPages = preCutPages;
    QString error;
    if (!KutList::Export::writePlanPdf(m_solutionProject, *m_solution, localPath(url), o, &error)) {
        Q_EMIT errorOccurred(error);
        return false;
    }
    Q_EMIT message(i18n("Exported %1", url.fileName()));
    return true;
}

bool ProjectController::exportLabels(const QUrl &url, bool qrCode)
{
    if (!m_solution) {
        return false;
    }
    KutList::Export::LabelOptions o;
    o.qrCode = qrCode;
    QString error;
    if (!KutList::Export::writeLabelsPdf(m_solutionProject, *m_solution, localPath(url), o, &error)) {
        Q_EMIT errorOccurred(error);
        return false;
    }
    Q_EMIT message(i18n("Exported %1", url.fileName()));
    return true;
}

bool ProjectController::exportCsv(const QUrl &url)
{
    if (!m_solution) {
        return false;
    }
    QString error;
    if (!KutList::Export::writeTextFile(localPath(url), KutList::Export::cutListCsv(m_solutionProject, *m_solution), &error)) {
        Q_EMIT errorOccurred(error);
        return false;
    }
    Q_EMIT message(i18n("Exported %1", url.fileName()));
    return true;
}

bool ProjectController::exportImages(const QUrl &url)
{
    if (!m_solution || m_solution->sheets.empty()) {
        return false;
    }
    const QString path = localPath(url);
    const QFileInfo info(path);
    const bool svg = info.suffix().compare(QLatin1String("svg"), Qt::CaseInsensitive) == 0;
    const size_t n = m_solution->sheets.size();
    for (size_t i = 0; i < n; ++i) {
        QString target = path;
        if (n > 1) {
            target = info.dir().filePath(QStringLiteral("%1-%2.%3").arg(info.completeBaseName()).arg(i + 1).arg(info.suffix()));
        }
        QString error;
        const bool ok = svg ? KutList::Export::writeSheetSvg(m_solutionProject, m_solution->sheets[i], target, &error)
                            : KutList::Export::writeSheetPng(m_solutionProject, m_solution->sheets[i], target, 2400, &error);
        if (!ok) {
            Q_EMIT errorOccurred(error);
            return false;
        }
    }
    Q_EMIT message(i18np("Exported %1 sheet", "Exported %1 sheets", int(n)));
    return true;
}

QVariantMap ProjectController::measuredFence(int sheet, int cut, const QString &text) const
{
    QVariantMap result{{QStringLiteral("valid"), false}, {QStringLiteral("fence"), QString()}, {QStringLiteral("warning"), QString()}};
    if (!m_solution || sheet < 0 || sheet >= int(m_solution->sheets.size()) || cut < 0 || cut >= int(m_solution->sheets[sheet].cuts.size())) {
        return result;
    }
    const Project &p = m_solutionProject;
    const Cut &c = m_solution->sheets[sheet].cuts[cut];
    const auto measured = KutList::parseLength(text, p.unit);
    if (!measured || *measured <= c.deduct) {
        result[QStringLiteral("warning")] = i18n("Enter the measured width of the piece.");
        return result;
    }
    const Length fence = *measured - c.deduct;
    const QString unit = unitToString(p.unit);
    result[QStringLiteral("valid")] = true;
    result[QStringLiteral("fence")] = QStringLiteral("%1 %2").arg(KutList::formatLength(fence, p.unit), unit);
    // Rough edges are off by up to the inaccuracy; allow 1 mm for measuring.
    const Length tolerance = (p.preCut.enabled ? 2 * p.preCut.tolerance : 0) + 10;
    if (!p.fence.fits(fence)) {
        result[QStringLiteral("warning")] = i18n("The fence can not be set to this distance. Use the guide rail.");
    } else if (std::abs(*measured - c.measure) > tolerance) {
        result[QStringLiteral("warning")] = i18nc("%1 planned width, %2 unit", "Far from the planned width of %1 %2. Is this the right piece?", KutList::formatLength(c.measure, p.unit), unit);
    }
    return result;
}

QVariantList ProjectController::workshopSteps() const
{
    QVariantList list;
    if (!m_solution) {
        return list;
    }
    const Project &p = m_solutionProject;
    int total = 0;
    for (const auto &s : m_solution->sheets) {
        total += int(s.cuts.size());
    }
    int number = 0;
    for (size_t si = 0; si < m_solution->sheets.size(); ++si) {
        const SheetLayout &s = m_solution->sheets[si];
        for (size_t ci = 0; ci < s.cuts.size(); ++ci) {
            const Cut &c = s.cuts[ci];
            QVariantMap e;
            e[QStringLiteral("sheet")] = int(si);
            e[QStringLiteral("cut")] = int(ci);
            e[QStringLiteral("number")] = ++number;
            e[QStringLiteral("count")] = total;
            e[QStringLiteral("cutsOnSheet")] = int(s.cuts.size());
            e[QStringLiteral("kind")] = KutList::Export::cutKind(c);
            e[QStringLiteral("rough")] = c.rough;
            e[QStringLiteral("panel")] = c.panel >= 0 ? panelLabel(c.panel) : QString();
            const QString takeOff = QStringLiteral("%1 %2").arg(KutList::formatLength(c.offset, p.unit), unitToString(p.unit));
            // Trims without a fence setting only tell how much to take off.
            const bool onlyTakeOff = c.trim && c.fence <= 0;
            e[QStringLiteral("trim")] = onlyTakeOff;
            e[QStringLiteral("fence")] = onlyTakeOff ? takeOff : QStringLiteral("%1 %2").arg(KutList::formatLength(c.fence, p.unit), unitToString(p.unit));
            e[QStringLiteral("takeOff")] = c.trim && !onlyTakeOff ? takeOff : QString();
            e[QStringLiteral("piece")] = c.piece.area() > 0
                ? QStringLiteral("%1 × %2 %3").arg(KutList::formatLength(c.piece.w, p.unit), KutList::formatLength(c.piece.h, p.unit), unitToString(p.unit))
                : QString();
            e[QStringLiteral("farSide")] = c.method == CutMethod::FarSide;
            e[QStringLiteral("guideRail")] = c.method == CutMethod::GuideRail;
            e[QStringLiteral("measure")] = c.measure > 0 ? KutList::formatLength(c.measure, p.unit) : QString();
            e[QStringLiteral("deduct")] = c.measure > 0 ? KutList::formatLength(c.deduct, p.unit) : QString();
            e[QStringLiteral("length")] = QStringLiteral("%1 %2").arg(KutList::formatLength(c.length, p.unit), unitToString(p.unit));
            e[QStringLiteral("text")] = KutList::Export::cutDescription(p, c);
            e[QStringLiteral("sheetTitle")] = i18n("Sheet %1 of %2: %3", si + 1, m_solution->sheets.size(), KutList::Export::sheetTitle(p, s));
            e[QStringLiteral("bar")] = -1;
            list << e;
        }
    }
    // Bars: one step per piece; the stop is set to the piece length.
    for (size_t bi = 0; bi < m_solution->bars.size(); ++bi) {
        const BarLayout &b = m_solution->bars[bi];
        const LinearStock &stock = p.linearStock[b.stockIndex];
        for (size_t pi = 0; pi < b.pieces.size(); ++pi) {
            const BarPiece &pc = b.pieces[pi];
            const LinearPart &lp = p.linearParts[pc.partIndex];
            QVariantMap e;
            e[QStringLiteral("sheet")] = -1;
            e[QStringLiteral("cut")] = -1;
            e[QStringLiteral("bar")] = int(bi);
            e[QStringLiteral("piece")] = int(pi);
            e[QStringLiteral("number")] = ++number;
            e[QStringLiteral("kind")] = i18nc("kind of cut on a bar", "Cut to length");
            e[QStringLiteral("rough")] = false;
            e[QStringLiteral("trim")] = false;
            e[QStringLiteral("takeOff")] = QString();
            e[QStringLiteral("piece")] = QString();
            e[QStringLiteral("farSide")] = false;
            e[QStringLiteral("guideRail")] = false;
            e[QStringLiteral("measure")] = QString();
            e[QStringLiteral("deduct")] = QString();
            e[QStringLiteral("panel")] = QString();
            e[QStringLiteral("fence")] = QStringLiteral("%1 %2").arg(KutList::formatLength(pc.length, p.unit), unitToString(p.unit));
            e[QStringLiteral("length")] = lp.name.isEmpty() ? i18n("Row %1", pc.partIndex + 1) : lp.name;
            e[QStringLiteral("sheetTitle")] = i18n("Bar %1 of %2: %3 (%4 %5)", bi + 1, m_solution->bars.size(), stock.name, KutList::formatLength(b.length, p.unit), unitToString(p.unit));
            list << e;
        }
    }
    for (QVariant &v : list) {
        QVariantMap m = v.toMap();
        m[QStringLiteral("count")] = number;
        v = m;
    }
    return list;
}

int ProjectController::unplacedCount(int partIndex) const
{
    if (!m_solution || m_solutionOutdated) {
        return 0;
    }
    for (const auto &u : m_solution->unplaced) {
        if (u.partIndex == partIndex) {
            return u.count;
        }
    }
    return 0;
}

int ProjectController::unplacedLinearCount(int partIndex) const
{
    if (!m_solution || m_solutionOutdated) {
        return 0;
    }
    for (const auto &u : m_solution->unplacedLinear) {
        if (u.partIndex == partIndex) {
            return u.count;
        }
    }
    return 0;
}

QVariantList ProjectController::resultBars() const
{
    QVariantList list;
    if (!m_solution) {
        return list;
    }
    const Project &p = m_solutionProject;
    for (size_t i = 0; i < m_solution->bars.size(); ++i) {
        const BarLayout &b = m_solution->bars[i];
        const LinearStock &stock = p.linearStock[b.stockIndex];
        QVariantMap e;
        e[QStringLiteral("index")] = int(i);
        e[QStringLiteral("name")] = stock.name;
        e[QStringLiteral("material")] = stock.material;
        e[QStringLiteral("length")] = QStringLiteral("%1 %2").arg(KutList::formatLength(b.length, p.unit), unitToString(p.unit));
        e[QStringLiteral("pieces")] = int(b.pieces.size());
        e[QStringLiteral("offcut")] = QStringLiteral("%1 %2").arg(KutList::formatLength(b.offcut, p.unit), unitToString(p.unit));
        e[QStringLiteral("usage")] = b.length > 0 ? double(b.used()) / double(b.length) : 0.0;
        list << e;
    }
    return list;
}

QVariantList ProjectController::unplacedLinearParts() const
{
    QVariantList list;
    if (!m_solution) {
        return list;
    }
    const Project &p = m_solutionProject;
    for (const auto &u : m_solution->unplacedLinear) {
        if (u.partIndex < 0 || u.partIndex >= int(p.linearParts.size())) {
            continue;
        }
        const LinearPart &lp = p.linearParts[u.partIndex];
        QVariantMap e;
        e[QStringLiteral("name")] = lp.name.isEmpty() ? i18n("Row %1", u.partIndex + 1) : lp.name;
        e[QStringLiteral("size")] = QStringLiteral("%1 %2").arg(KutList::formatLength(lp.length, p.unit), unitToString(p.unit));
        e[QStringLiteral("count")] = u.count;
        list << e;
    }
    return list;
}

int ProjectController::usableOffcutCount() const
{
    if (!m_solution || m_solutionOutdated) {
        return 0;
    }
    Project copy = m_project;
    const StockUpdate u = KutList::takeIntoStock(copy, *m_solution, false);
    return u.sheetOffcutsAdded + u.barOffcutsAdded;
}

void ProjectController::takeIntoStock(bool consumeStock)
{
    if (!m_solution || m_solutionOutdated) {
        return;
    }
    StockUpdate result;
    const Solution solution = *m_solution;
    modify(i18nc("@action undo text", "Take offcuts into stock"), [&](Project &p) {
        result = KutList::takeIntoStock(p, solution, consumeStock);
    });
    Q_EMIT message(i18n("Added %1 sheet offcuts and %2 bar offcuts to the stock.", result.sheetOffcutsAdded, result.barOffcutsAdded));
}
