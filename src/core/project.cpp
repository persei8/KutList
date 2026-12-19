// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "project.h"

#include <algorithm>

#include <QUuid>

namespace KutList
{

QString grainToString(Grain g)
{
    switch (g) {
    case Grain::None:
        return QStringLiteral("none");
    case Grain::Length:
        return QStringLiteral("length");
    case Grain::Width:
        return QStringLiteral("width");
    }
    return QStringLiteral("none");
}

Grain grainFromString(const QString &s)
{
    const QString l = s.trimmed().toLower();
    // cutlistoptimizer.com draws the length vertically: "v" is along the
    // length, "h" along the width.
    if (l == QLatin1String("length") || l == QLatin1String("v")) {
        return Grain::Length;
    }
    if (l == QLatin1String("width") || l == QLatin1String("h")) {
        return Grain::Width;
    }
    return Grain::None;
}

QString objectiveToString(Objective o)
{
    switch (o) {
    case Objective::MinimizeCuts:
        return QStringLiteral("minCuts");
    case Objective::MinimizeFenceChanges:
        return QStringLiteral("minFenceChanges");
    case Objective::MinimizeWaste:
        break;
    }
    return QStringLiteral("minWaste");
}

Objective objectiveFromString(const QString &s)
{
    if (s == QLatin1String("minCuts")) {
        return Objective::MinimizeCuts;
    }
    if (s == QLatin1String("minFenceChanges")) {
        return Objective::MinimizeFenceChanges;
    }
    return Objective::MinimizeWaste;
}

QString firstCutToString(FirstCut f)
{
    switch (f) {
    case FirstCut::Auto:
        return QStringLiteral("auto");
    case FirstCut::AlongLength:
        return QStringLiteral("alongLength");
    case FirstCut::AlongWidth:
        return QStringLiteral("alongWidth");
    }
    return QStringLiteral("auto");
}

FirstCut firstCutFromString(const QString &s)
{
    if (s == QLatin1String("alongLength")) {
        return FirstCut::AlongLength;
    }
    if (s == QLatin1String("alongWidth")) {
        return FirstCut::AlongWidth;
    }
    return FirstCut::Auto;
}

const Material *Project::material(const QString &id) const
{
    if (id.isEmpty()) {
        return nullptr;
    }
    for (const auto &m : materials) {
        if (m.id == id) {
            return &m;
        }
    }
    return nullptr;
}

const EdgeBand *Project::edgeBand(const QString &id) const
{
    if (id.isEmpty()) {
        return nullptr;
    }
    for (const auto &e : edgeBands) {
        if (e.id == id) {
            return &e;
        }
    }
    return nullptr;
}

QString Project::newId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
}

namespace
{
Length thicknessOf(Length own, const QString &materialId, const Project &project)
{
    if (own > 0) {
        return own;
    }
    const Material *m = project.material(materialId);
    return m ? m->thickness : 0;
}
}

Length effectiveThickness(const Part &part, const Project &project)
{
    return thicknessOf(part.thickness, part.materialId, project);
}

Length effectiveThickness(const StockSheet &sheet, const Project &project)
{
    return thicknessOf(sheet.thickness, sheet.materialId, project);
}

CutSize cutSize(const Part &part, const Project &project)
{
    const bool subtract = project.subtractEdgeThickness && part.subtractEdges;
    auto delta = [&](int edge) -> Length {
        const EdgeBand *band = project.edgeBand(part.edges[edge]);
        if (!band) {
            return 0;
        }
        // Positive delta enlarges the part.
        return (subtract ? -band->thickness : 0) + band->allowance;
    };
    CutSize s;
    s.length = part.length + delta(EdgeW1) + delta(EdgeW2);
    s.width = part.width + delta(EdgeL1) + delta(EdgeL2);
    return s;
}

Problem validatePart(const Part &part, const Project &project)
{
    if (part.length <= 0 || part.width <= 0) {
        return Problem::NonPositiveSize;
    }
    if (part.quantity < 1) {
        return Problem::InvalidQuantity;
    }
    const CutSize cs = cutSize(part, project);
    if (cs.length <= 0 || cs.width <= 0) {
        return Problem::EdgeBandTooThick;
    }
    if (!part.materialId.isEmpty() && !project.material(part.materialId)) {
        return Problem::UnknownMaterial;
    }
    for (const auto &e : part.edges) {
        if (!e.isEmpty() && !project.edgeBand(e)) {
            return Problem::UnknownEdgeBand;
        }
    }
    return Problem::None;
}

Problem validateSheet(const StockSheet &sheet, const Project &project)
{
    if (sheet.length <= 0 || sheet.width <= 0) {
        return Problem::NonPositiveSize;
    }
    if (sheet.quantity < 0) {
        return Problem::InvalidQuantity;
    }
    if (sheet.length - project.trim.left - project.trim.right <= 0 || sheet.width - project.trim.top - project.trim.bottom <= 0) {
        return Problem::TrimTooLarge;
    }
    if (!sheet.materialId.isEmpty() && !project.material(sheet.materialId)) {
        return Problem::UnknownMaterial;
    }
    return Problem::None;
}

Problem validateLinearPart(const LinearPart &part, const Project &project)
{
    if (part.length <= 0) {
        return Problem::NonPositiveSize;
    }
    if (part.quantity < 0) {
        return Problem::InvalidQuantity;
    }
    if (!part.materialId.isEmpty() && !project.material(part.materialId)) {
        return Problem::UnknownMaterial;
    }
    return Problem::None;
}

Problem validateLinearStock(const LinearStock &stock, const Project &project)
{
    if (stock.length <= 0) {
        return Problem::NonPositiveSize;
    }
    if (stock.quantity < 0) {
        return Problem::InvalidQuantity;
    }
    if (stock.length - project.barTrim <= 0) {
        return Problem::TrimTooLarge;
    }
    if (!stock.materialId.isEmpty() && !project.material(stock.materialId)) {
        return Problem::UnknownMaterial;
    }
    return Problem::None;
}

bool isUsableOffcut(Length a, Length b, const Project &project)
{
    const Length l = std::max(a, b);
    const Length w = std::min(a, b);
    return l >= project.minOffcutLength && w >= project.minOffcutWidth;
}

} // namespace KutList
