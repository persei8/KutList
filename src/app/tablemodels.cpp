// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "tablemodels.h"
#include "projectcontroller.h"

#include "csvimport.h"
#include "exporters.h"
#include "unplaced.h"

#include <KLocalizedString>

#include <QClipboard>
#include <QColor>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QLocale>
#include <QRegularExpression>

#include <algorithm>
#include <set>

using namespace KutList;

namespace
{
/// Parses a price; empty means "no price". Accepts a decimal comma.
bool writePrice(double &target, const QVariant &value)
{
    QString t = value.toString().trimmed();
    if (t.isEmpty()) {
        target = 0;
        return true;
    }
    t.replace(QLatin1Char(','), QLatin1Char('.'));
    bool ok = false;
    const double v = t.toDouble(&ok);
    if (!ok || v < 0) {
        return false;
    }
    target = v;
    return true;
}

/// True if the commas in the text are decimal commas of a single column,
/// e.g. "600,5\n300", as copied from the table with such a locale.
bool isSingleColumn(const QString &text)
{
    if (QLocale().decimalPoint() != QLatin1String(",")) {
        return false;
    }
    static const QRegularExpression number(QStringLiteral("^\\s*[-+]?\\d*(,\\d+)?\\s*$"));
    const QStringList lines = text.split(QLatin1Char('\n'));
    return std::all_of(lines.begin(), lines.end(), [](const QString &l) {
        return number.match(l).hasMatch();
    });
}

QString shortThickness()
{
    return i18nc("@title:column abbreviation of Thickness, as short as possible", "Thick.");
}

QString shortTrim()
{
    return i18nc("@title:column short for trim per edge or at the start of a bar", "Trim");
}

QString shortPriority()
{
    return i18nc("@title:column abbreviation of Priority, as short as possible", "Prio.");
}

/// "1 piece could not be placed." followed by the reason, if one is known.
QString unplacedText(const Project &p, int count, const UnplacedDiagnosis &d, const QString &material, bool bars)
{
    const QString head = i18np("1 piece could not be placed.", "%1 pieces could not be placed.", count);
    const QString reason = Export::unplacedReason(p, d, material, bars);
    return reason.isEmpty() ? head : head + QLatin1Char(' ') + reason;
}
} // namespace

namespace
{

QList<int> sortedUnique(const QList<int> &rows, int count)
{
    std::set<int> s;
    for (int r : rows) {
        if (r >= 0 && r < count) {
            s.insert(r);
        }
    }
    return QList<int>(s.begin(), s.end());
}

bool toBool(const QVariant &v)
{
    if (v.typeId() == QMetaType::QString) {
        const QString s = v.toString().trimmed().toLower();
        return !(s.isEmpty() || s == QLatin1String("0") || s == QLatin1String("false") || s == QLatin1String("no") || s == QLatin1String("nein"));
    }
    return v.toBool();
}

} // namespace

// ---------------------------------------------------------------------------
// ProjectTableModel

ProjectTableModel::ProjectTableModel(ProjectController *controller)
    : QAbstractTableModel(controller)
    , m_controller(controller)
{
}

int ProjectTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count(m_controller->project());
}

QString ProjectTableModel::kindName(Kind kind)
{
    switch (kind) {
    case Kind::Text:
        return QStringLiteral("text");
    case Kind::Length:
        return QStringLiteral("length");
    case Kind::Integer:
        return QStringLiteral("integer");
    case Kind::Number:
        return QStringLiteral("number");
    case Kind::Bool:
        return QStringLiteral("bool");
    case Kind::Material:
        return QStringLiteral("material");
    case Kind::EdgeBand:
        return QStringLiteral("edgeband");
    case Kind::Grain:
        return QStringLiteral("grain");
    case Kind::Edges:
        return QStringLiteral("edges");
    case Kind::Color:
        return QStringLiteral("color");
    case Kind::ReadOnly:
        return QStringLiteral("readonly");
    }
    return QStringLiteral("text");
}

QString ProjectTableModel::columnKind(int column) const
{
    return kindName(kind(column));
}

qreal ProjectTableModel::contentWidth(int column, const QFont &font) const
{
    switch (kind(column)) {
    case Kind::Bool:
    case Kind::Color:
    case Kind::Grain:
    case Kind::Edges:
        return 0; // drawn as symbols
    default:
        break;
    }
    const Project &p = m_controller->project();
    const QFontMetricsF metrics(font);
    qreal width = 0;
    for (int row = 0; row < count(p); ++row) {
        width = std::max(width, metrics.horizontalAdvance(display(p, row, column).toString()));
    }
    return width;
}

QString ProjectTableModel::columnTitle(int column) const
{
    return header(column);
}

QString ProjectTableModel::columnHelp(int) const
{
    return {};
}

QString ProjectTableModel::columnLabel(int column) const
{
    return shortHeader(column);
}

QString ProjectTableModel::shortHeader(int column) const
{
    return header(column);
}

QVariant ProjectTableModel::optionsFor(int column) const
{
    switch (kind(column)) {
    case Kind::Material:
        return m_controller->materialOptions(isLinear());
    case Kind::EdgeBand:
        return m_controller->edgeBandOptions();
    case Kind::Grain:
        return m_controller->grainOptions();
    default:
        return QStringList();
    }
}

QStringList ProjectTableModel::columnOptions(int column) const
{
    return optionsFor(column).toStringList();
}

QList<int> ProjectTableModel::bulkEditableColumns() const
{
    QList<int> cols;
    for (int c = 0; c < columnCount(); ++c) {
        if (kind(c) != Kind::ReadOnly && kind(c) != Kind::Edges) {
            cols << c;
        }
    }
    return cols;
}

QVariant ProjectTableModel::edit(const Project &p, int row, int column) const
{
    const Kind k = kind(column);
    if (k == Kind::EdgeBand || k == Kind::Grain) {
        // Combo box columns are edited by option index.
        return std::max(0, int(optionsFor(column).toStringList().indexOf(display(p, row, column).toString())));
    }
    return display(p, row, column);
}

KutList::Problem ProjectTableModel::problem(const Project &, int) const
{
    return Problem::None;
}

QString ProjectTableModel::warning(const Project &, int) const
{
    return {};
}

QVariant ProjectTableModel::data(const QModelIndex &index, int role) const
{
    const Project &p = m_controller->project();
    if (!index.isValid() || index.row() >= count(p) || index.column() >= columnCount()) {
        return {};
    }
    switch (role) {
    case Qt::DisplayRole:
        return display(p, index.row(), index.column());
    case Qt::EditRole:
        return edit(p, index.row(), index.column());
    case Qt::ToolTipRole:
    case ProblemRole:
        return ProjectController::problemText(problem(p, index.row()));
    case WarningRole:
        return warning(p, index.row());
    case KindRole:
        return kindName(kind(index.column()));
    case OptionsRole:
        return optionsFor(index.column());
    case PartIndexRole:
        return partIndex(index.row());
    default:
        return {};
    }
}

bool ProjectTableModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (role != Qt::EditRole || !index.isValid() || kind(index.column()) == Kind::ReadOnly) {
        return false;
    }
    bool ok = true;
    m_controller->modify(i18nc("@action undo text", "Edit %1", header(index.column())), [&](Project &p) {
        if (index.row() < count(p)) {
            ok = write(p, index.row(), index.column(), value);
        }
    });
    return ok;
}

Qt::ItemFlags ProjectTableModel::flags(const QModelIndex &index) const
{
    Qt::ItemFlags f = QAbstractTableModel::flags(index);
    if (index.isValid() && kind(index.column()) != Kind::ReadOnly) {
        f |= Qt::ItemIsEditable;
    }
    return f;
}

QVariant ProjectTableModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole) {
        return {};
    }
    if (orientation == Qt::Vertical) {
        return section + 1;
    }
    return header(section);
}

QHash<int, QByteArray> ProjectTableModel::roleNames() const
{
    QHash<int, QByteArray> roles = QAbstractTableModel::roleNames();
    roles[KindRole] = "kind";
    roles[ProblemRole] = "problem";
    roles[WarningRole] = "warning";
    roles[OptionsRole] = "options";
    roles[PartIndexRole] = "partIndex";
    return roles;
}

void ProjectTableModel::addRow()
{
    m_controller->modify(i18nc("@action undo text, %1 is e.g. 'part'", "Add %1", itemName()), [&](Project &p) {
        insertDefault(p, count(p));
    });
}

void ProjectTableModel::removeRowList(const QList<int> &rows)
{
    const QList<int> sorted = sortedUnique(rows, count(m_controller->project()));
    if (sorted.isEmpty()) {
        return;
    }
    m_controller->modify(i18nc("@action undo text", "Delete rows"), [&](Project &p) {
        for (auto it = sorted.rbegin(); it != sorted.rend(); ++it) {
            removeAt(p, *it);
        }
    });
}

void ProjectTableModel::duplicateRows(const QList<int> &rows)
{
    const QList<int> sorted = sortedUnique(rows, count(m_controller->project()));
    if (sorted.isEmpty()) {
        return;
    }
    m_controller->modify(i18nc("@action undo text", "Duplicate rows"), [&](Project &p) {
        // Duplicates are inserted right after their source rows.
        for (auto it = sorted.rbegin(); it != sorted.rend(); ++it) {
            duplicateAt(p, *it);
        }
    });
}

void ProjectTableModel::swapDimensions(const QList<int> &rows)
{
    const QList<int> sorted = sortedUnique(rows, count(m_controller->project()));
    if (sorted.isEmpty() || !canSwapDimensions()) {
        return;
    }
    m_controller->modify(i18nc("@action undo text", "Swap length and width"), [&](Project &p) {
        for (int r : sorted) {
            swapAt(p, r);
        }
    });
}

void ProjectTableModel::setColumnValue(const QList<int> &rows, int column, const QVariant &value)
{
    const QList<int> sorted = sortedUnique(rows, count(m_controller->project()));
    if (sorted.isEmpty() || column < 0 || column >= columnCount() || kind(column) == Kind::ReadOnly) {
        return;
    }
    m_controller->modify(i18nc("@action undo text", "Change %1", header(column)), [&](Project &p) {
        for (int r : sorted) {
            write(p, r, column, value);
        }
    });
}

void ProjectTableModel::copyCells(const QList<int> &rows, const QList<int> &columns) const
{
    if (rows.isEmpty() || columns.isEmpty()) {
        return;
    }
    const Project &p = m_controller->project();
    const int r0 = *std::min_element(rows.begin(), rows.end());
    const int r1 = std::min(*std::max_element(rows.begin(), rows.end()), count(p) - 1);
    const int c0 = *std::min_element(columns.begin(), columns.end());
    const int c1 = std::min(*std::max_element(columns.begin(), columns.end()), columnCount() - 1);
    QStringList lines;
    for (int r = r0; r <= r1; ++r) {
        QStringList cells;
        for (int c = c0; c <= c1; ++c) {
            const QVariant v = display(p, r, c);
            if (kind(c) == Kind::Bool) {
                cells << (v.toBool() ? QStringLiteral("1") : QStringLiteral("0"));
            } else if (kind(c) == Kind::Edges) {
                cells << QString(); // the single sides are in the hidden edge columns
            } else {
                cells << v.toString().replace(QLatin1Char('\t'), QLatin1Char(' ')).replace(QLatin1Char('\n'), QLatin1Char(' '));
            }
        }
        lines << cells.join(QLatin1Char('\t'));
    }
    QGuiApplication::clipboard()->setText(lines.join(QLatin1Char('\n')) + QLatin1Char('\n'));
}

int ProjectTableModel::paste(int row, int column)
{
    return pasteText(row, column, QGuiApplication::clipboard()->text());
}

int ProjectTableModel::pasteText(int row, int column, const QString &text)
{
    if (text.trimmed().isEmpty()) {
        return 0;
    }
    const QChar delimiter = text.contains(QLatin1Char('\t')) || isSingleColumn(text) ? QLatin1Char('\t') : CsvImport::detectDelimiter(text);
    const QList<QStringList> rows = CsvImport::parse(text, delimiter);
    row = std::max(0, row);
    column = std::clamp(column, 0, columnCount() - 1);
    int changed = 0;
    m_controller->modify(i18nc("@action undo text", "Paste"), [&](Project &p) {
        for (int i = 0; i < rows.size(); ++i) {
            const int r = row + i;
            while (count(p) <= r) {
                insertDefault(p, count(p));
            }
            for (int j = 0; j < rows[i].size(); ++j) {
                const int c = column + j;
                if (c >= columnCount() || kind(c) == Kind::ReadOnly) {
                    continue;
                }
                QVariant value = rows[i][j].trimmed();
                const Kind k = kind(c);
                if (k == Kind::EdgeBand || k == Kind::Grain) {
                    // Pasted names are matched against the option texts.
                    const QStringList options = optionsFor(c).toStringList();
                    int idx = -1;
                    for (int o = 0; o < options.size(); ++o) {
                        if (options[o].compare(value.toString(), Qt::CaseInsensitive) == 0) {
                            idx = o;
                        }
                    }
                    if (k == Kind::Grain && idx < 0) {
                        idx = int(grainFromString(value.toString()));
                    }
                    if (idx < 0) {
                        continue;
                    }
                    value = idx;
                }
                write(p, r, c, value);
            }
            ++changed;
        }
    });
    return changed;
}

bool ProjectTableModel::writeLength(Length &target, const QVariant &value, bool allowZero) const
{
    const auto l = m_controller->parseLength(value.toString());
    if (!l || *l < 0 || (!allowZero && *l == 0)) {
        return false;
    }
    target = *l;
    return true;
}

bool ProjectTableModel::writeThickness(Length &target, const QVariant &value) const
{
    // Empty: thickness not specified.
    if (value.toString().trimmed().isEmpty()) {
        target = 0;
        return true;
    }
    Length t = 0;
    if (!writeLength(t, value, true)) {
        return false;
    }
    target = t;
    return true;
}

bool ProjectTableModel::writeInt(int &target, const QVariant &value, int minimum)
{
    bool ok = false;
    const int v = value.toString().trimmed().toInt(&ok);
    if (!ok || v < minimum) {
        return false;
    }
    target = v;
    return true;
}

void ProjectTableModel::projectReplaced(const Project &before, const Project &after)
{
    const int oldCount = count(before);
    const int newCount = count(after);
    if (oldCount == newCount) {
        if (newCount > 0) {
            Q_EMIT dataChanged(index(0, 0), index(newCount - 1, columnCount() - 1));
        }
        return;
    }
    // Rows were added or removed. Keep the view stable for the common cases.
    if (newCount > oldCount) {
        beginInsertRows({}, oldCount, newCount - 1);
        endInsertRows();
    } else {
        beginRemoveRows({}, newCount, oldCount - 1);
        endRemoveRows();
    }
    if (newCount > 0) {
        Q_EMIT dataChanged(index(0, 0), index(newCount - 1, columnCount() - 1));
    }
}

// ---------------------------------------------------------------------------
// PartsModel

int PartsModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QString PartsModel::itemName() const
{
    return i18nc("@item table row", "part");
}

int PartsModel::count(const Project &p) const
{
    return int(p.parts.size());
}

ProjectTableModel::Kind PartsModel::kind(int column) const
{
    switch (column) {
    case Enabled:
    case Subtract:
        return Kind::Bool;
    case Name:
        return Kind::Text;
    case Length:
    case Width:
    case Thickness:
        return Kind::Length;
    case Quantity:
        return Kind::Integer;
    case Material:
        return Kind::Material;
    case Grain:
        return Kind::Grain;
    case Edges:
        return Kind::Edges;
    case EdgeL1:
    case EdgeL2:
    case EdgeW1:
    case EdgeW2:
        return Kind::EdgeBand;
    default:
        return Kind::ReadOnly;
    }
}

QString PartsModel::header(int column) const
{
    switch (column) {
    case Enabled:
        return i18nc("@title:column part is used", "Use");
    case Name:
        return i18nc("@title:column", "Name");
    case Length:
        return i18nc("@title:column", "Length");
    case Width:
        return i18nc("@title:column", "Width");
    case Quantity:
        return i18nc("@title:column", "Qty");
    case Material:
        return i18nc("@title:column", "Material");
    case Thickness:
        return i18nc("@title:column", "Thickness");
    case Grain:
        return i18nc("@title:column", "Grain");
    case Edges:
        return i18nc("@title:column edge banding", "Edges");
    case EdgeL1:
        return i18nc("@title:column edge banding on L1, the first side along the part length", "Edge L1");
    case EdgeL2:
        return i18nc("@title:column edge banding on L2, the second side along the part length", "Edge L2");
    case EdgeW1:
        return i18nc("@title:column edge banding on W1, the first side along the part width", "Edge W1");
    case EdgeW2:
        return i18nc("@title:column edge banding on W2, the second side along the part width", "Edge W2");
    case Subtract:
        return i18nc("@title:column subtract edge band thickness", "Subtract");
    case CutSize:
        return i18nc("@title:column size after edge band subtraction", "Cut size");
    }
    return {};
}

QString PartsModel::shortHeader(int column) const
{
    return column == Thickness ? shortThickness() : header(column);
}

QVariant PartsModel::display(const Project &p, int row, int column) const
{
    const Part &pt = p.parts[row];
    switch (column) {
    case Enabled:
        return pt.enabled;
    case Name:
        return pt.name;
    case Length:
        return m_controller->formatLength(pt.length);
    case Width:
        return m_controller->formatLength(pt.width);
    case Quantity:
        return QString::number(pt.quantity);
    case Material:
        return pt.material;
    case Thickness: {
        // Without an own value the thickness of the material is shown.
        const KutList::Length t = effectiveThickness(pt, p);
        return t > 0 ? m_controller->formatLength(t) : QString();
    }
    case Grain:
        return m_controller->grainOptions().value(int(pt.grain));
    case Edges: {
        // One entry per side (L1, L2, W1, W2): empty = no band, otherwise the
        // band colour, or "*" for a band without colour.
        QStringList sides;
        for (int e = 0; e < KutList::EdgeCount; ++e) {
            const KutList::EdgeBand *b = p.edgeBand(pt.edges[e]);
            sides << (b ? (b->color.isEmpty() ? QStringLiteral("*") : b->color) : QString());
        }
        return sides;
    }
    case EdgeL1:
    case EdgeL2:
    case EdgeW1:
    case EdgeW2: {
        const int e = column - EdgeL1;
        return pt.edges[e].isEmpty() ? QString() : m_controller->edgeBandOptions().value(m_controller->edgeBandOptionIndex(pt.edges[e]));
    }
    case Subtract:
        return pt.subtractEdges;
    case CutSize: {
        const KutList::CutSize cs = cutSize(pt, p);
        return QStringLiteral("%1 × %2").arg(m_controller->formatLength(cs.length), m_controller->formatLength(cs.width));
    }
    }
    return {};
}

bool PartsModel::write(Project &p, int row, int column, const QVariant &value) const
{
    Part &pt = p.parts[row];
    switch (column) {
    case Enabled:
        pt.enabled = toBool(value);
        return true;
    case Name:
        pt.name = value.toString();
        return true;
    case Length:
        return writeLength(pt.length, value);
    case Width:
        return writeLength(pt.width, value);
    case Quantity:
        return writeInt(pt.quantity, value, 1);
    case Material:
        pt.material = value.toString().trimmed();
        return true;
    case Thickness:
        return writeThickness(pt.thickness, value);
    case Grain:
        pt.grain = KutList::Grain(std::clamp(value.toInt(), 0, 2));
        return true;
    case Edges:
        // Edited in the edge dialog; pasted text is ignored.
        return true;
    case EdgeL1:
    case EdgeL2:
    case EdgeW1:
    case EdgeW2:
        pt.edges[column - EdgeL1] = m_controller->edgeBandIdForOption(value.toInt());
        return true;
    case Subtract:
        pt.subtractEdges = toBool(value);
        return true;
    }
    return false;
}

KutList::Problem PartsModel::problem(const Project &p, int row) const
{
    return validatePart(p.parts[row], p);
}

QString PartsModel::warning(const Project &p, int row) const
{
    const Part &part = p.parts[row];
    if (!part.enabled || validatePart(part, p) != Problem::None) {
        return {};
    }
    QStringList out;
    if (const int n = m_controller->unplacedCount(row); n > 0) {
        out << unplacedText(p, n, diagnoseUnplaced(part, p), part.material, false);
    }
    const KutList::CutSize cs = cutSize(part, p);
    if (p.preCut.enabled && !p.preCut.fits(cs.length, cs.width)) {
        out << i18n("Larger than the table saw limit (%1 × %2 %3): has to be cut with the hand saw.",
                    m_controller->formatLength(p.preCut.maxLength),
                    m_controller->formatLength(p.preCut.maxWidth),
                    unitToString(p.unit));
    }
    for (const EdgeBand *band : edgeBandsTooLow(part, p)) {
        out << i18nc("%1 band name, %2 band height, %3 part thickness, %4 minimum overhang, %5 unit",
                     "Edge band “%1” is too low: %2 %5 for a part thickness of %3 %5 (minimum overhang %4 %5).",
                     band->name,
                     m_controller->formatLength(band->height),
                     m_controller->formatLength(effectiveThickness(part, p)),
                     m_controller->formatLength(p.minEdgeOverhang),
                     unitToString(p.unit));
    }
    return out.join(QLatin1Char('\n'));
}

void PartsModel::insertDefault(Project &p, int at) const
{
    Part pt;
    pt.length = 0;
    pt.width = 0;
    // New parts inherit the material of the previous row, which is what
    // users usually want when entering a list.
    if (at > 0 && at <= int(p.parts.size())) {
        pt.material = p.parts[at - 1].material;
        pt.grain = p.parts[at - 1].grain;
    } else if (!p.sheets.empty()) {
        pt.material = p.sheets.front().material;
        pt.thickness = p.sheets.front().thickness;
    }
    p.parts.insert(p.parts.begin() + at, pt);
}

void PartsModel::removeAt(Project &p, int row) const
{
    p.parts.erase(p.parts.begin() + row);
}

void PartsModel::duplicateAt(Project &p, int row) const
{
    p.parts.insert(p.parts.begin() + row + 1, p.parts[row]);
}

void PartsModel::swapAt(Project &p, int row) const
{
    Part &pt = p.parts[row];
    std::swap(pt.length, pt.width);
    // Edges follow the sides: the sides along the length become the sides along the width.
    std::swap(pt.edges[KutList::EdgeL1], pt.edges[KutList::EdgeW1]);
    std::swap(pt.edges[KutList::EdgeL2], pt.edges[KutList::EdgeW2]);
    if (pt.grain == KutList::Grain::Length) {
        pt.grain = KutList::Grain::Width;
    } else if (pt.grain == KutList::Grain::Width) {
        pt.grain = KutList::Grain::Length;
    }
}

QVariantMap PartsModel::edgeSettings(int row) const
{
    const Project &p = m_controller->project();
    if (row < 0 || row >= count(p)) {
        return {};
    }
    const Part &pt = p.parts[row];
    QVariantList edges;
    for (int e = 0; e < KutList::EdgeCount; ++e) {
        edges << (pt.edges[e].isEmpty() ? 0 : m_controller->edgeBandOptionIndex(pt.edges[e]));
    }
    return {
        {QStringLiteral("edges"), edges},
        {QStringLiteral("subtract"), pt.subtractEdges},
        {QStringLiteral("length"), m_controller->formatLength(pt.length)},
        {QStringLiteral("width"), m_controller->formatLength(pt.width)},
    };
}

void PartsModel::setEdgeSettings(const QList<int> &rows, const QVariantList &edges, int subtract)
{
    if (rows.isEmpty()) {
        return;
    }
    QList<QString> ids(KutList::EdgeCount);
    QList<bool> set(KutList::EdgeCount, false);
    for (int e = 0; e < KutList::EdgeCount && e < edges.size(); ++e) {
        const int option = edges[e].toInt();
        if (option >= 0) {
            set[e] = true;
            ids[e] = m_controller->edgeBandIdForOption(option);
        }
    }
    m_controller->modify(i18nc("@action undo text", "Edit edge banding"), [&](Project &p) {
        for (int row : rows) {
            if (row < 0 || row >= count(p)) {
                continue;
            }
            Part &pt = p.parts[row];
            for (int e = 0; e < KutList::EdgeCount; ++e) {
                if (set[e]) {
                    pt.edges[e] = ids[e];
                }
            }
            if (subtract >= 0) {
                pt.subtractEdges = subtract > 0;
            }
        }
    });
}

void PartsModel::cycleGrain(int row)
{
    const Project &p = m_controller->project();
    if (row < 0 || row >= count(p)) {
        return;
    }
    setColumnValue({row}, Grain, (int(p.parts[row].grain) + 1) % 3);
}

// ---------------------------------------------------------------------------
// SheetsModel

int SheetsModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QString SheetsModel::itemName() const
{
    return i18nc("@item table row", "sheet");
}

int SheetsModel::count(const Project &p) const
{
    return int(p.sheets.size());
}

ProjectTableModel::Kind SheetsModel::kind(int column) const
{
    switch (column) {
    case Enabled:
        return Kind::Bool;
    case Name:
        return Kind::Text;
    case Length:
    case Width:
    case Thickness:
    case Trim:
        return Kind::Length;
    case Quantity:
    case Priority:
        return Kind::Integer;
    case Material:
        return Kind::Material;
    case Grain:
        return Kind::Grain;
    case Price:
        return Kind::Number;
    }
    return Kind::ReadOnly;
}

QString SheetsModel::header(int column) const
{
    switch (column) {
    case Enabled:
        return i18nc("@title:column sheet is used", "Use");
    case Name:
        return i18nc("@title:column", "Name");
    case Length:
        return i18nc("@title:column", "Length");
    case Width:
        return i18nc("@title:column", "Width");
    case Quantity:
        return i18nc("@title:column", "Qty");
    case Material:
        return i18nc("@title:column", "Material");
    case Thickness:
        return i18nc("@title:column", "Thickness");
    case Grain:
        return i18nc("@title:column", "Grain");
    case Trim:
        return i18nc("@title:column cut off at each edge of a sheet", "Trim per edge");
    case Priority:
        return i18nc("@title:column lower is used first", "Priority");
    case Price:
        return i18nc("@title:column price of one sheet", "Price");
    }
    return {};
}

QString SheetsModel::columnHelp(int column) const
{
    switch (column) {
    case Trim:
        return i18nc("@info:tooltip", "Cut off at all four edges of the sheet to get clean, straight edges. 0 = no trim.");
    case Priority:
        return i18nc("@info:tooltip", "Sheets with a lower number are used first, e.g. −1 for offcuts.");
    default:
        return {};
    }
}

QString SheetsModel::shortHeader(int column) const
{
    switch (column) {
    case Thickness:
        return shortThickness();
    case Trim:
        return shortTrim();
    case Priority:
        return shortPriority();
    default:
        return header(column);
    }
}

QVariant SheetsModel::display(const Project &p, int row, int column) const
{
    const StockSheet &s = p.sheets[row];
    switch (column) {
    case Enabled:
        return s.enabled;
    case Name:
        return s.name;
    case Length:
        return m_controller->formatLength(s.length);
    case Width:
        return m_controller->formatLength(s.width);
    case Quantity:
        return s.quantity == 0 ? QStringLiteral("∞") : QString::number(s.quantity);
    case Material:
        return s.material;
    case Thickness: {
        const KutList::Length t = effectiveThickness(s, p);
        return t > 0 ? m_controller->formatLength(t) : QString();
    }
    case Grain:
        return m_controller->grainOptions().value(int(s.grain));
    case Trim:
        return m_controller->formatLength(s.trim);
    case Priority:
        return QString::number(s.priority);
    case Price:
        return s.price > 0 ? KutList::formatNumber(s.price, 2) : QString();
    }
    return {};
}

QVariant SheetsModel::edit(const Project &p, int row, int column) const
{
    if (column == Quantity) {
        return QString::number(p.sheets[row].quantity);
    }
    return ProjectTableModel::edit(p, row, column);
}

bool SheetsModel::write(Project &p, int row, int column, const QVariant &value) const
{
    StockSheet &s = p.sheets[row];
    switch (column) {
    case Enabled:
        s.enabled = toBool(value);
        return true;
    case Name:
        s.name = value.toString();
        return true;
    case Length:
        return writeLength(s.length, value);
    case Width:
        return writeLength(s.width, value);
    case Quantity: {
        const QString t = value.toString().trimmed();
        if (t == QStringLiteral("∞") || t.isEmpty()) {
            s.quantity = 0;
            return true;
        }
        return writeInt(s.quantity, value, 0);
    }
    case Material:
        s.material = value.toString().trimmed();
        return true;
    case Thickness:
        return writeThickness(s.thickness, value);
    case Grain:
        s.grain = KutList::Grain(std::clamp(value.toInt(), 0, 2));
        return true;
    case Trim:
        if (value.toString().trimmed().isEmpty()) {
            s.trim = 0;
            return true;
        }
        return writeLength(s.trim, value, true);
    case Priority: {
        bool ok = false;
        const int v = value.toString().trimmed().toInt(&ok);
        if (ok) {
            s.priority = v;
        }
        return ok;
    }
    case Price:
        return writePrice(s.price, value);
    }
    return false;
}

KutList::Problem SheetsModel::problem(const Project &p, int row) const
{
    return validateSheet(p.sheets[row]);
}

void SheetsModel::insertDefault(Project &p, int at) const
{
    StockSheet s;
    s.name = i18nc("default name of a new stock sheet", "Sheet");
    s.length = fromMillimetres(2800);
    s.width = fromMillimetres(2070);
    s.quantity = 0;
    if (at > 0 && at <= int(p.sheets.size())) {
        s.material = p.sheets[at - 1].material;
        s.thickness = p.sheets[at - 1].thickness;
    }
    p.sheets.insert(p.sheets.begin() + at, s);
}

void SheetsModel::removeAt(Project &p, int row) const
{
    p.sheets.erase(p.sheets.begin() + row);
}

void SheetsModel::duplicateAt(Project &p, int row) const
{
    p.sheets.insert(p.sheets.begin() + row + 1, p.sheets[row]);
}

void SheetsModel::swapAt(Project &p, int row) const
{
    StockSheet &s = p.sheets[row];
    std::swap(s.length, s.width);
    if (s.grain == KutList::Grain::Length) {
        s.grain = KutList::Grain::Width;
    } else if (s.grain == KutList::Grain::Width) {
        s.grain = KutList::Grain::Length;
    }
}

// ---------------------------------------------------------------------------
// EdgeBandsModel

int EdgeBandsModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QString EdgeBandsModel::itemName() const
{
    return i18nc("@item table row", "edge band");
}

int EdgeBandsModel::count(const Project &p) const
{
    return int(p.edgeBands.size());
}

ProjectTableModel::Kind EdgeBandsModel::kind(int column) const
{
    switch (column) {
    case Name:
        return Kind::Text;
    case Thickness:
    case Allowance:
    case Height:
        return Kind::Length;
    case Color:
        return Kind::Color;
    case Price:
        return Kind::Number;
    }
    return Kind::ReadOnly;
}

QString EdgeBandsModel::header(int column) const
{
    switch (column) {
    case Name:
        return i18nc("@title:column", "Name");
    case Thickness:
        return i18nc("@title:column", "Thickness");
    case Allowance:
        return i18nc("@title:column pre-milling allowance of an edge band", "Allowance");
    case Height:
        return i18nc("@title:column edge band height", "Height");
    case Color:
        return i18nc("@title:column", "Color");
    case Price:
        return i18nc("@title:column", "Price per m");
    }
    return {};
}

QString EdgeBandsModel::shortHeader(int column) const
{
    return column == Thickness ? shortThickness() : header(column);
}

QVariant EdgeBandsModel::display(const Project &p, int row, int column) const
{
    const EdgeBand &e = p.edgeBands[row];
    switch (column) {
    case Name:
        return e.name;
    case Thickness:
        return m_controller->formatLength(e.thickness);
    case Allowance:
        return m_controller->formatLength(e.allowance);
    case Height:
        return e.height > 0 ? m_controller->formatLength(e.height) : QString();
    case Color:
        return e.color;
    case Price:
        return e.pricePerMetre > 0 ? KutList::formatNumber(e.pricePerMetre, 2) : QString();
    }
    return {};
}

bool EdgeBandsModel::write(Project &p, int row, int column, const QVariant &value) const
{
    EdgeBand &e = p.edgeBands[row];
    switch (column) {
    case Name:
        e.name = value.toString();
        return true;
    case Thickness:
        return writeLength(e.thickness, value, true);
    case Allowance:
        return writeLength(e.allowance, value, true);
    case Height:
        if (value.toString().trimmed().isEmpty()) {
            e.height = 0;
            return true;
        }
        return writeLength(e.height, value, true);
    case Color: {
        const QString c = value.toString().trimmed();
        if (c.isEmpty()) {
            e.color.clear();
            return true;
        }
        const QColor color = QColor::fromString(c);
        if (!color.isValid()) {
            return false;
        }
        e.color = color.name();
        return true;
    }
    case Price:
        return writePrice(e.pricePerMetre, value);
    }
    return false;
}

void EdgeBandsModel::insertDefault(Project &p, int at) const
{
    EdgeBand e;
    e.id = Project::newId();
    e.name = i18nc("default name of a new edge band", "Edge band %1", p.edgeBands.size() + 1);
    e.thickness = fromMillimetres(2);
    e.allowance = p.defaultAllowance;
    p.edgeBands.insert(p.edgeBands.begin() + at, e);
}

void EdgeBandsModel::removeAt(Project &p, int row) const
{
    const QString id = p.edgeBands[row].id;
    p.edgeBands.erase(p.edgeBands.begin() + row);
    // Remove references so that parts do not point to a missing band.
    for (Part &pt : p.parts) {
        for (QString &e : pt.edges) {
            if (e == id) {
                e.clear();
            }
        }
    }
}

void EdgeBandsModel::duplicateAt(Project &p, int row) const
{
    EdgeBand e = p.edgeBands[row];
    e.id = Project::newId();
    e.name = i18nc("name of a copied item", "%1 (copy)", e.name);
    p.edgeBands.insert(p.edgeBands.begin() + row + 1, e);
}

// ---------------------------------------------------------------------------
// LinearPartsModel

int LinearPartsModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QString LinearPartsModel::itemName() const
{
    return i18nc("@item table row, a piece cut from a bar", "piece");
}

int LinearPartsModel::count(const Project &p) const
{
    return int(p.linearParts.size());
}

ProjectTableModel::Kind LinearPartsModel::kind(int column) const
{
    switch (column) {
    case Enabled:
        return Kind::Bool;
    case Name:
        return Kind::Text;
    case Length:
        return Kind::Length;
    case Quantity:
        return Kind::Integer;
    case Material:
        return Kind::Material;
    }
    return Kind::ReadOnly;
}

QString LinearPartsModel::header(int column) const
{
    switch (column) {
    case Enabled:
        return i18nc("@title:column part is used", "Use");
    case Name:
        return i18nc("@title:column", "Name");
    case Length:
        return i18nc("@title:column", "Length");
    case Quantity:
        return i18nc("@title:column", "Qty");
    case Material:
        return i18nc("@title:column", "Material");
    }
    return {};
}

QVariant LinearPartsModel::display(const Project &p, int row, int column) const
{
    const LinearPart &lp = p.linearParts[row];
    switch (column) {
    case Enabled:
        return lp.enabled;
    case Name:
        return lp.name;
    case Length:
        return m_controller->formatLength(lp.length);
    case Quantity:
        return QString::number(lp.quantity);
    case Material:
        return lp.material;
    }
    return {};
}

bool LinearPartsModel::write(Project &p, int row, int column, const QVariant &value) const
{
    LinearPart &lp = p.linearParts[row];
    switch (column) {
    case Enabled:
        lp.enabled = toBool(value);
        return true;
    case Name:
        lp.name = value.toString();
        return true;
    case Length:
        return writeLength(lp.length, value);
    case Quantity:
        return writeInt(lp.quantity, value, 1);
    case Material:
        lp.material = value.toString().trimmed();
        return true;
    }
    return false;
}

KutList::Problem LinearPartsModel::problem(const Project &p, int row) const
{
    return validateLinearPart(p.linearParts[row], p);
}

QString LinearPartsModel::warning(const Project &p, int row) const
{
    const LinearPart &lp = p.linearParts[row];
    if (!lp.enabled || validateLinearPart(lp, p) != Problem::None) {
        return {};
    }
    const int n = m_controller->unplacedLinearCount(row);
    return n > 0 ? unplacedText(p, n, diagnoseUnplaced(lp, p), lp.material, true) : QString();
}

void LinearPartsModel::insertDefault(Project &p, int at) const
{
    LinearPart lp;
    lp.length = 0;
    if (at > 0 && at <= int(p.linearParts.size())) {
        lp.material = p.linearParts[at - 1].material;
    }
    p.linearParts.insert(p.linearParts.begin() + at, lp);
}

void LinearPartsModel::removeAt(Project &p, int row) const
{
    p.linearParts.erase(p.linearParts.begin() + row);
}

void LinearPartsModel::duplicateAt(Project &p, int row) const
{
    p.linearParts.insert(p.linearParts.begin() + row + 1, p.linearParts[row]);
}

// ---------------------------------------------------------------------------
// LinearStockModel

int LinearStockModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QString LinearStockModel::itemName() const
{
    return i18nc("@item table row", "bar");
}

int LinearStockModel::count(const Project &p) const
{
    return int(p.linearStock.size());
}

ProjectTableModel::Kind LinearStockModel::kind(int column) const
{
    switch (column) {
    case Enabled:
        return Kind::Bool;
    case Name:
        return Kind::Text;
    case Length:
    case Trim:
        return Kind::Length;
    case Quantity:
    case Priority:
        return Kind::Integer;
    case Material:
        return Kind::Material;
    case Price:
        return Kind::Number;
    }
    return Kind::ReadOnly;
}

QString LinearStockModel::header(int column) const
{
    switch (column) {
    case Enabled:
        return i18nc("@title:column sheet is used", "Use");
    case Name:
        return i18nc("@title:column", "Name");
    case Length:
        return i18nc("@title:column", "Length");
    case Quantity:
        return i18nc("@title:column", "Qty");
    case Material:
        return i18nc("@title:column", "Material");
    case Trim:
        return i18nc("@title:column cut off at the start of a bar", "Trim at the start");
    case Priority:
        return i18nc("@title:column lower is used first", "Priority");
    case Price:
        return i18nc("@title:column price of one bar", "Price");
    }
    return {};
}

QString LinearStockModel::columnHelp(int column) const
{
    switch (column) {
    case Trim:
        return i18nc("@info:tooltip", "Cut off at the start of the bar to get a clean, square end. 0 = no trim.");
    case Priority:
        return i18nc("@info:tooltip", "Bars with a lower number are used first, e.g. −1 for offcuts.");
    default:
        return {};
    }
}

QString LinearStockModel::shortHeader(int column) const
{
    switch (column) {
    case Trim:
        return shortTrim();
    case Priority:
        return shortPriority();
    default:
        return header(column);
    }
}

QVariant LinearStockModel::display(const Project &p, int row, int column) const
{
    const LinearStock &b = p.linearStock[row];
    switch (column) {
    case Enabled:
        return b.enabled;
    case Name:
        return b.name;
    case Length:
        return m_controller->formatLength(b.length);
    case Quantity:
        return b.quantity == 0 ? QStringLiteral("∞") : QString::number(b.quantity);
    case Material:
        return b.material;
    case Trim:
        return m_controller->formatLength(b.trim);
    case Priority:
        return QString::number(b.priority);
    case Price:
        return b.price > 0 ? KutList::formatNumber(b.price, 2) : QString();
    }
    return {};
}

QVariant LinearStockModel::edit(const Project &p, int row, int column) const
{
    if (column == Quantity) {
        return QString::number(p.linearStock[row].quantity);
    }
    return ProjectTableModel::edit(p, row, column);
}

bool LinearStockModel::write(Project &p, int row, int column, const QVariant &value) const
{
    LinearStock &b = p.linearStock[row];
    switch (column) {
    case Enabled:
        b.enabled = toBool(value);
        return true;
    case Name:
        b.name = value.toString();
        return true;
    case Length:
        return writeLength(b.length, value);
    case Quantity: {
        const QString t = value.toString().trimmed();
        if (t == QStringLiteral("∞") || t.isEmpty()) {
            b.quantity = 0;
            return true;
        }
        return writeInt(b.quantity, value, 0);
    }
    case Material:
        b.material = value.toString().trimmed();
        return true;
    case Trim:
        if (value.toString().trimmed().isEmpty()) {
            b.trim = 0;
            return true;
        }
        return writeLength(b.trim, value, true);
    case Priority: {
        bool ok = false;
        const int v = value.toString().trimmed().toInt(&ok);
        if (ok) {
            b.priority = v;
        }
        return ok;
    }
    case Price:
        return writePrice(b.price, value);
    }
    return false;
}

KutList::Problem LinearStockModel::problem(const Project &p, int row) const
{
    return validateLinearStock(p.linearStock[row]);
}

void LinearStockModel::insertDefault(Project &p, int at) const
{
    LinearStock b;
    b.name = i18nc("default name of a new bar in stock", "Bar");
    b.length = fromMillimetres(2400);
    b.quantity = 0;
    if (at > 0 && at <= int(p.linearStock.size())) {
        b.material = p.linearStock[at - 1].material;
    }
    p.linearStock.insert(p.linearStock.begin() + at, b);
}

void LinearStockModel::removeAt(Project &p, int row) const
{
    p.linearStock.erase(p.linearStock.begin() + row);
}

void LinearStockModel::duplicateAt(Project &p, int row) const
{
    p.linearStock.insert(p.linearStock.begin() + row + 1, p.linearStock[row]);
}

