// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "projectio.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

namespace KutList::ProjectIO
{

namespace
{

const QString kFormat = QStringLiteral("kutlist");
const char *const kEdgeKeys[EdgeCount] = {"l1", "l2", "w1", "w2"};

QJsonValue len(Length l)
{
    // Integers stay integers in the file, e.g. 600 instead of 600.0.
    if (l % 10 == 0) {
        return QJsonValue(static_cast<qint64>(l / 10));
    }
    return QJsonValue(toMillimetres(l));
}

Length readLen(const QJsonObject &o, const char *key, Length fallback = 0)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (!v.isDouble()) {
        return fallback;
    }
    return fromMillimetres(v.toDouble());
}

QJsonObject trimToJson(const Trim &t)
{
    return {{QStringLiteral("top"), len(t.top)},
            {QStringLiteral("bottom"), len(t.bottom)},
            {QStringLiteral("left"), len(t.left)},
            {QStringLiteral("right"), len(t.right)}};
}

} // namespace

QJsonObject toJson(const Project &p)
{
    QJsonObject root;
    root[QStringLiteral("format")] = kFormat;
    root[QStringLiteral("version")] = Project::FormatVersion;
    root[QStringLiteral("name")] = p.name;
    root[QStringLiteral("unit")] = unitToString(p.unit);
    root[QStringLiteral("kerf")] = len(p.kerf);
    root[QStringLiteral("trim")] = trimToJson(p.trim);
    root[QStringLiteral("subtractEdgeThickness")] = p.subtractEdgeThickness;
    root[QStringLiteral("defaultAllowance")] = len(p.defaultAllowance);

    QJsonObject opt;
    opt[QStringLiteral("objective")] = objectiveToString(p.options.objective);
    opt[QStringLiteral("firstCut")] = firstCutToString(p.options.firstCut);
    opt[QStringLiteral("singleSheetSize")] = p.options.singleSheetSize;
    opt[QStringLiteral("considerMaterial")] = p.options.considerMaterial;
    opt[QStringLiteral("considerGrain")] = p.options.considerGrain;
    opt[QStringLiteral("timeLimitMs")] = p.options.timeLimitMs;
    opt[QStringLiteral("randomRuns")] = p.options.randomRuns;
    opt[QStringLiteral("generations")] = p.options.generations;
    opt[QStringLiteral("seed")] = static_cast<qint64>(p.options.seed);
    root[QStringLiteral("options")] = opt;

    QJsonObject pre;
    pre[QStringLiteral("enabled")] = p.preCut.enabled;
    pre[QStringLiteral("maxLength")] = len(p.preCut.maxLength);
    pre[QStringLiteral("maxWidth")] = len(p.preCut.maxWidth);
    pre[QStringLiteral("kerf")] = len(p.preCut.kerf);
    pre[QStringLiteral("tolerance")] = len(p.preCut.tolerance);
    root[QStringLiteral("preCut")] = pre;
    root[QStringLiteral("currency")] = p.currency;

    QJsonArray materials;
    for (const auto &m : p.materials) {
        QJsonObject o;
        o[QStringLiteral("id")] = m.id;
        o[QStringLiteral("name")] = m.name;
        o[QStringLiteral("thickness")] = len(m.thickness);
        if (m.pricePerSquareMetre > 0) {
            o[QStringLiteral("pricePerSquareMetre")] = m.pricePerSquareMetre;
        }
        materials.append(o);
    }
    root[QStringLiteral("materials")] = materials;

    QJsonArray bands;
    for (const auto &e : p.edgeBands) {
        QJsonObject o;
        o[QStringLiteral("id")] = e.id;
        o[QStringLiteral("name")] = e.name;
        o[QStringLiteral("thickness")] = len(e.thickness);
        o[QStringLiteral("allowance")] = len(e.allowance);
        if (e.height > 0) {
            o[QStringLiteral("height")] = len(e.height);
        }
        if (!e.color.isEmpty()) {
            o[QStringLiteral("color")] = e.color;
        }
        if (e.pricePerMetre > 0) {
            o[QStringLiteral("pricePerMetre")] = e.pricePerMetre;
        }
        bands.append(o);
    }
    root[QStringLiteral("edgeBands")] = bands;

    QJsonArray sheets;
    for (const auto &s : p.sheets) {
        QJsonObject o;
        o[QStringLiteral("name")] = s.name;
        o[QStringLiteral("length")] = len(s.length);
        o[QStringLiteral("width")] = len(s.width);
        o[QStringLiteral("quantity")] = s.quantity;
        if (!s.materialId.isEmpty()) {
            o[QStringLiteral("material")] = s.materialId;
        }
        o[QStringLiteral("grain")] = grainToString(s.grain);
        if (s.priority != 0) {
            o[QStringLiteral("priority")] = s.priority;
        }
        if (!s.enabled) {
            o[QStringLiteral("enabled")] = false;
        }
        sheets.append(o);
    }
    root[QStringLiteral("sheets")] = sheets;

    QJsonArray parts;
    for (const auto &pt : p.parts) {
        QJsonObject o;
        o[QStringLiteral("name")] = pt.name;
        o[QStringLiteral("length")] = len(pt.length);
        o[QStringLiteral("width")] = len(pt.width);
        o[QStringLiteral("quantity")] = pt.quantity;
        if (!pt.materialId.isEmpty()) {
            o[QStringLiteral("material")] = pt.materialId;
        }
        o[QStringLiteral("grain")] = grainToString(pt.grain);
        QJsonObject edges;
        for (int i = 0; i < EdgeCount; ++i) {
            if (!pt.edges[i].isEmpty()) {
                edges[QLatin1String(kEdgeKeys[i])] = pt.edges[i];
            }
        }
        if (!edges.isEmpty()) {
            o[QStringLiteral("edges")] = edges;
        }
        if (!pt.subtractEdges) {
            o[QStringLiteral("subtractEdges")] = false;
        }
        if (!pt.enabled) {
            o[QStringLiteral("enabled")] = false;
        }
        parts.append(o);
    }
    root[QStringLiteral("parts")] = parts;
    return root;
}

LoadResult fromJson(const QJsonObject &root)
{
    LoadResult r;
    if (root.value(QStringLiteral("format")).toString() != kFormat) {
        r.error = QStringLiteral("Not a KutList project file.");
        return r;
    }
    const int version = root.value(QStringLiteral("version")).toInt(0);
    if (version < 1) {
        r.error = QStringLiteral("Missing or invalid version field.");
        return r;
    }
    if (version > Project::FormatVersion) {
        r.error = QStringLiteral("The file was written by a newer version of KutList.");
        return r;
    }
    // Version 1 files have no pre-cut settings; the defaults (disabled) apply.

    Project &p = r.project;
    p.name = root.value(QStringLiteral("name")).toString();
    p.unit = unitFromString(root.value(QStringLiteral("unit")).toString());
    p.kerf = readLen(root, "kerf", p.kerf);
    const QJsonObject trim = root.value(QStringLiteral("trim")).toObject();
    p.trim.top = readLen(trim, "top");
    p.trim.bottom = readLen(trim, "bottom");
    p.trim.left = readLen(trim, "left");
    p.trim.right = readLen(trim, "right");
    p.subtractEdgeThickness = root.value(QStringLiteral("subtractEdgeThickness")).toBool(true);
    p.defaultAllowance = readLen(root, "defaultAllowance", p.defaultAllowance);

    const QJsonObject opt = root.value(QStringLiteral("options")).toObject();
    const Options defaults;
    p.options.objective = objectiveFromString(opt.value(QStringLiteral("objective")).toString());
    p.options.firstCut = firstCutFromString(opt.value(QStringLiteral("firstCut")).toString());
    p.options.singleSheetSize = opt.value(QStringLiteral("singleSheetSize")).toBool(defaults.singleSheetSize);
    p.options.considerMaterial = opt.value(QStringLiteral("considerMaterial")).toBool(defaults.considerMaterial);
    p.options.considerGrain = opt.value(QStringLiteral("considerGrain")).toBool(defaults.considerGrain);
    p.options.timeLimitMs = opt.value(QStringLiteral("timeLimitMs")).toInt(defaults.timeLimitMs);
    p.options.randomRuns = opt.value(QStringLiteral("randomRuns")).toInt(defaults.randomRuns);
    p.options.generations = opt.value(QStringLiteral("generations")).toInt(defaults.generations);
    p.options.seed = static_cast<quint32>(opt.value(QStringLiteral("seed")).toInteger(defaults.seed));

    if (root.contains(QStringLiteral("preCut"))) {
        const QJsonObject pre = root.value(QStringLiteral("preCut")).toObject();
        const PreCut d;
        p.preCut.enabled = pre.value(QStringLiteral("enabled")).toBool(false);
        p.preCut.maxLength = readLen(pre, "maxLength", d.maxLength);
        p.preCut.maxWidth = readLen(pre, "maxWidth", d.maxWidth);
        p.preCut.kerf = readLen(pre, "kerf", d.kerf);
        p.preCut.tolerance = readLen(pre, "tolerance", d.tolerance);
    }
    p.currency = root.value(QStringLiteral("currency")).toString(p.currency);

    for (const QJsonValue &v : root.value(QStringLiteral("materials")).toArray()) {
        const QJsonObject o = v.toObject();
        Material m;
        m.id = o.value(QStringLiteral("id")).toString();
        if (m.id.isEmpty()) {
            m.id = Project::newId();
        }
        m.name = o.value(QStringLiteral("name")).toString();
        m.thickness = readLen(o, "thickness");
        m.pricePerSquareMetre = o.value(QStringLiteral("pricePerSquareMetre")).toDouble(0.0);
        p.materials.push_back(m);
    }

    for (const QJsonValue &v : root.value(QStringLiteral("edgeBands")).toArray()) {
        const QJsonObject o = v.toObject();
        EdgeBand e;
        e.id = o.value(QStringLiteral("id")).toString();
        if (e.id.isEmpty()) {
            e.id = Project::newId();
        }
        e.name = o.value(QStringLiteral("name")).toString();
        e.thickness = readLen(o, "thickness");
        e.allowance = readLen(o, "allowance");
        e.height = readLen(o, "height");
        e.color = o.value(QStringLiteral("color")).toString();
        e.pricePerMetre = o.value(QStringLiteral("pricePerMetre")).toDouble(0.0);
        p.edgeBands.push_back(e);
    }

    for (const QJsonValue &v : root.value(QStringLiteral("sheets")).toArray()) {
        const QJsonObject o = v.toObject();
        StockSheet s;
        s.name = o.value(QStringLiteral("name")).toString();
        s.length = readLen(o, "length");
        s.width = readLen(o, "width");
        s.quantity = o.value(QStringLiteral("quantity")).toInt(1);
        s.materialId = o.value(QStringLiteral("material")).toString();
        s.grain = grainFromString(o.value(QStringLiteral("grain")).toString());
        s.priority = o.value(QStringLiteral("priority")).toInt(0);
        s.enabled = o.value(QStringLiteral("enabled")).toBool(true);
        p.sheets.push_back(s);
    }

    for (const QJsonValue &v : root.value(QStringLiteral("parts")).toArray()) {
        const QJsonObject o = v.toObject();
        Part pt;
        pt.name = o.value(QStringLiteral("name")).toString();
        pt.length = readLen(o, "length");
        pt.width = readLen(o, "width");
        pt.quantity = o.value(QStringLiteral("quantity")).toInt(1);
        pt.materialId = o.value(QStringLiteral("material")).toString();
        pt.grain = grainFromString(o.value(QStringLiteral("grain")).toString());
        const QJsonObject edges = o.value(QStringLiteral("edges")).toObject();
        for (int i = 0; i < EdgeCount; ++i) {
            pt.edges[i] = edges.value(QLatin1String(kEdgeKeys[i])).toString();
        }
        pt.subtractEdges = o.value(QStringLiteral("subtractEdges")).toBool(true);
        pt.enabled = o.value(QStringLiteral("enabled")).toBool(true);
        p.parts.push_back(pt);
    }

    r.ok = true;
    return r;
}

QByteArray serialize(const Project &project)
{
    return QJsonDocument(toJson(project)).toJson(QJsonDocument::Indented);
}

LoadResult deserialize(const QByteArray &data)
{
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        LoadResult r;
        r.error = err.error != QJsonParseError::NoError ? err.errorString() : QStringLiteral("Root is not an object.");
        return r;
    }
    return fromJson(doc.object());
}

bool save(const Project &project, const QString &path, QString *error)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = f.errorString();
        }
        return false;
    }
    f.write(serialize(project));
    if (!f.commit()) {
        if (error) {
            *error = f.errorString();
        }
        return false;
    }
    return true;
}

LoadResult load(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        LoadResult r;
        r.error = f.errorString();
        return r;
    }
    return deserialize(f.readAll());
}

} // namespace KutList::ProjectIO
