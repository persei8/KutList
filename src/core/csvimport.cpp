// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "csvimport.h"

#include <array>
#include <climits>

namespace KutList::CsvImport
{

QChar detectDelimiter(const QString &text)
{
    const std::array<QChar, 4> candidates = {QLatin1Char('\t'), QLatin1Char(';'), QLatin1Char(','), QLatin1Char('|')};
    const QStringList lines = text.left(4096).split(QLatin1Char('\n'));
    QChar best = QLatin1Char(',');
    int bestScore = 0;
    for (QChar c : candidates) {
        // Prefer delimiters that occur on every line with the same count.
        int minCount = INT_MAX;
        int lineCount = 0;
        for (const QString &l : lines) {
            if (l.trimmed().isEmpty()) {
                continue;
            }
            minCount = std::min(minCount, int(l.count(c)));
            if (++lineCount >= 10) {
                break;
            }
        }
        if (lineCount > 0 && minCount != INT_MAX && minCount > bestScore) {
            bestScore = minCount;
            best = c;
        }
    }
    return best;
}

QList<QStringList> parse(const QString &text, QChar delimiter)
{
    QList<QStringList> rows;
    QStringList row;
    QString cell;
    bool inQuotes = false;
    bool cellStarted = false;
    const int n = int(text.size());
    for (int i = 0; i < n; ++i) {
        const QChar c = text.at(i);
        if (inQuotes) {
            if (c == QLatin1Char('"')) {
                if (i + 1 < n && text.at(i + 1) == QLatin1Char('"')) {
                    cell += QLatin1Char('"');
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                cell += c;
            }
            continue;
        }
        if (c == QLatin1Char('"') && !cellStarted) {
            inQuotes = true;
            cellStarted = true;
        } else if (c == delimiter) {
            row << cell;
            cell.clear();
            cellStarted = false;
        } else if (c == QLatin1Char('\r')) {
            // ignored, handled with \n
        } else if (c == QLatin1Char('\n')) {
            row << cell;
            cell.clear();
            cellStarted = false;
            rows << row;
            row.clear();
        } else {
            cell += c;
            cellStarted = true;
        }
    }
    if (cellStarted || !cell.isEmpty() || !row.isEmpty()) {
        row << cell;
        rows << row;
    }
    // A UTF-8 byte order mark (e.g. from Excel or cutlistoptimizer.com) is not part of the first cell.
    if (!rows.isEmpty() && !rows.first().isEmpty() && rows.first().first().startsWith(QChar(0xFEFF))) {
        rows.first().first().remove(0, 1);
    }
    // Drop completely empty rows.
    QList<QStringList> result;
    for (const QStringList &r : std::as_const(rows)) {
        bool empty = true;
        for (const QString &c : r) {
            empty = empty && c.trimmed().isEmpty();
        }
        if (!empty) {
            result << r;
        }
    }
    return result;
}

Field guessField(const QString &header)
{
    QString h = header;
    h.remove(QChar(0xFEFF));
    h = h.trimmed().toLower();
    auto any = [&](std::initializer_list<const char *> words) {
        for (const char *w : words) {
            if (h == QString::fromUtf8(w)) {
                return true;
            }
        }
        return false;
    };
    if (any({"name", "label", "description", "bezeichnung", "teil", "part"})) {
        return Field::Name;
    }
    if (any({"length", "len", "l", "länge", "laenge"})) {
        return Field::Length;
    }
    if (any({"width", "w", "b", "breite"})) {
        return Field::Width;
    }
    if (any({"quantity", "qty", "count", "anzahl", "menge", "stk", "stück"})) {
        return Field::Quantity;
    }
    if (any({"material"})) {
        return Field::Material;
    }
    if (any({"grain", "grain direction", "maserung", "faserrichtung"})) {
        return Field::Grain;
    }
    // cutlistoptimizer.com draws the length vertically, so left and right
    // are the long sides (left = L1, right = L2), top and bottom the short ones.
    if (any({"l1", "edge l1", "kante l1", "left band"})) {
        return Field::EdgeL1;
    }
    if (any({"l2", "edge l2", "kante l2", "right band"})) {
        return Field::EdgeL2;
    }
    if (any({"w1", "b1", "edge w1", "kante b1", "bottom band"})) {
        return Field::EdgeW1;
    }
    if (any({"w2", "b2", "edge w2", "kante b2", "top band"})) {
        return Field::EdgeW2;
    }
    if (any({"enabled", "active", "aktiv"})) {
        return Field::Enabled;
    }
    if (any({"priority", "priorität", "prioritaet"})) {
        return Field::Priority;
    }
    if (any({"thickness", "t", "d", "dicke", "stärke", "staerke", "materialstärke"})) {
        return Field::Thickness;
    }
    return Field::Ignore;
}

namespace
{
/// Id of the material with this name; unknown names create a new material in res.
QString findMaterial(const QString &name, const Project &project, Result &res)
{
    const QString n = name.trimmed();
    if (n.isEmpty()) {
        return {};
    }
    for (const auto &m : project.materials) {
        if (m.name.compare(n, Qt::CaseInsensitive) == 0) {
            return m.id;
        }
    }
    for (const auto &m : res.newMaterials) {
        if (m.name.compare(n, Qt::CaseInsensitive) == 0) {
            return m.id;
        }
    }
    Material m;
    m.id = Project::newId();
    m.name = n;
    res.newMaterials.push_back(m);
    return m.id;
}

bool parseEnabled(const QString &v)
{
    const QString l = v.toLower();
    return !(l == QLatin1String("0") || l == QLatin1String("false") || l == QLatin1String("no") || l == QLatin1String("nein"));
}
}

Result toParts(const QList<QStringList> &rows, const QList<Field> &mapping, bool hasHeader, const Project &project)
{
    Result res;
    auto findEdgeBand = [&](const QString &name) -> QString {
        const QString n = name.trimmed();
        if (n.isEmpty() || n == QLatin1String("0") || n == QLatin1String("-")) {
            return {};
        }
        for (const auto &e : project.edgeBands) {
            if (e.name.compare(n, Qt::CaseInsensitive) == 0) {
                return e.id;
            }
        }
        for (const auto &e : res.newEdgeBands) {
            if (e.name.compare(n, Qt::CaseInsensitive) == 0) {
                return e.id;
            }
        }
        EdgeBand e;
        e.id = Project::newId();
        e.name = n;
        e.allowance = project.defaultAllowance;
        // A name that is just a number (e.g. "2" or "0,4") is taken as thickness.
        if (auto t = parseLength(n, Unit::Millimetre)) {
            e.thickness = *t;
            e.name = n + QStringLiteral(" mm");
        }
        res.newEdgeBands.push_back(e);
        return e.id;
    };

    for (int r = hasHeader ? 1 : 0; r < rows.size(); ++r) {
        const QStringList &row = rows[r];
        Part p;
        bool hasLength = false;
        bool hasWidth = false;
        for (int c = 0; c < row.size() && c < mapping.size(); ++c) {
            const QString v = row[c].trimmed();
            switch (mapping[c]) {
            case Field::Ignore:
                break;
            case Field::Name:
                p.name = v;
                break;
            case Field::Length:
                if (auto l = parseLength(v, project.unit)) {
                    p.length = *l;
                    hasLength = *l > 0;
                }
                break;
            case Field::Width:
                if (auto l = parseLength(v, project.unit)) {
                    p.width = *l;
                    hasWidth = *l > 0;
                }
                break;
            case Field::Quantity: {
                bool ok = false;
                const int q = v.toInt(&ok);
                p.quantity = ok && q > 0 ? q : 1;
                break;
            }
            case Field::Material:
                p.materialId = findMaterial(v, project, res);
                break;
            case Field::Grain:
                p.grain = grainFromString(v);
                break;
            case Field::EdgeL1:
                p.edges[EdgeL1] = findEdgeBand(v);
                break;
            case Field::EdgeL2:
                p.edges[EdgeL2] = findEdgeBand(v);
                break;
            case Field::EdgeW1:
                p.edges[EdgeW1] = findEdgeBand(v);
                break;
            case Field::EdgeW2:
                p.edges[EdgeW2] = findEdgeBand(v);
                break;
            case Field::Enabled:
                p.enabled = parseEnabled(v);
                break;
            case Field::Priority:
                break;
            case Field::Thickness:
                if (auto t = parseLength(v, project.unit)) {
                    p.thickness = *t;
                }
                break;
            }
        }
        if (!hasLength || !hasWidth) {
            ++res.skippedRows;
            continue;
        }
        res.parts.push_back(p);
    }
    return res;
}

Result toSheets(const QList<QStringList> &rows, const QList<Field> &mapping, bool hasHeader, const Project &project)
{
    Result res;
    for (int r = hasHeader ? 1 : 0; r < rows.size(); ++r) {
        const QStringList &row = rows[r];
        StockSheet s;
        bool hasLength = false;
        bool hasWidth = false;
        for (int c = 0; c < row.size() && c < mapping.size(); ++c) {
            const QString v = row[c].trimmed();
            switch (mapping[c]) {
            case Field::Name:
                s.name = v;
                break;
            case Field::Length:
                if (auto l = parseLength(v, project.unit)) {
                    s.length = *l;
                    hasLength = *l > 0;
                }
                break;
            case Field::Width:
                if (auto l = parseLength(v, project.unit)) {
                    s.width = *l;
                    hasWidth = *l > 0;
                }
                break;
            case Field::Quantity: {
                const QString l = v.toLower();
                if (l == QStringLiteral("∞") || l == QLatin1String("unlimited") || l == QLatin1String("unbegrenzt")) {
                    s.quantity = 0;
                } else {
                    bool ok = false;
                    const int q = v.toInt(&ok);
                    s.quantity = ok && q >= 0 ? q : 1;
                }
                break;
            }
            case Field::Material:
                s.materialId = findMaterial(v, project, res);
                break;
            case Field::Grain:
                s.grain = grainFromString(v);
                break;
            case Field::Enabled:
                s.enabled = parseEnabled(v);
                break;
            case Field::Priority: {
                bool ok = false;
                const int pr = v.toInt(&ok);
                s.priority = ok ? pr : 0;
                break;
            }
            case Field::Thickness:
                if (auto t = parseLength(v, project.unit)) {
                    s.thickness = *t;
                }
                break;
            default:
                break;
            }
        }
        if (!hasLength || !hasWidth) {
            ++res.skippedRows;
            continue;
        }
        // Sheets from cutlistoptimizer.com have no name; use the material and size.
        if (s.name.isEmpty()) {
            QString material;
            for (const auto &m : project.materials) {
                material = m.id == s.materialId ? m.name : material;
            }
            for (const auto &m : res.newMaterials) {
                material = m.id == s.materialId ? m.name : material;
            }
            s.name = material;
        }
        res.sheets.push_back(s);
    }
    return res;
}

} // namespace KutList::CsvImport
