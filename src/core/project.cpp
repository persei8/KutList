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
    // Some cut list programs draw the length vertically: "v" is along the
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
    case Objective::MinimizeCost:
        return QStringLiteral("minCost");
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
    if (s == QLatin1String("minCost")) {
        return Objective::MinimizeCost;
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

Length effectiveThickness(const Part &part, const Project &project)
{
    if (part.thickness > 0) {
        return part.thickness;
    }
    // Not specified: the thickness of the sheets of this material, if they
    // all have the same one.
    const QString key = materialKey(part.material);
    Length found = 0;
    for (const StockSheet &s : project.sheets) {
        if (!s.enabled || s.thickness <= 0 || materialKey(s.material) != key) {
            continue;
        }
        if (found > 0 && found != s.thickness) {
            return 0;
        }
        found = s.thickness;
    }
    return found;
}

Length effectiveThickness(const StockSheet &sheet, const Project &)
{
    return sheet.thickness;
}

QString materialKey(const QString &name)
{
    return name.trimmed().toCaseFolded();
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
    for (const auto &e : part.edges) {
        if (!e.isEmpty() && !project.edgeBand(e)) {
            return Problem::UnknownEdgeBand;
        }
    }
    return Problem::None;
}

Problem validateSheet(const StockSheet &sheet)
{
    if (sheet.length <= 0 || sheet.width <= 0) {
        return Problem::NonPositiveSize;
    }
    if (sheet.quantity < 0) {
        return Problem::InvalidQuantity;
    }
    if (std::min(sheet.length, sheet.width) - 2 * sheet.trim <= 0) {
        return Problem::TrimTooLarge;
    }
    return Problem::None;
}

Problem validateLinearPart(const LinearPart &part, const Project &)
{
    if (part.length <= 0) {
        return Problem::NonPositiveSize;
    }
    if (part.quantity < 0) {
        return Problem::InvalidQuantity;
    }
    return Problem::None;
}

Problem validateLinearStock(const LinearStock &stock)
{
    if (stock.length <= 0) {
        return Problem::NonPositiveSize;
    }
    if (stock.quantity < 0) {
        return Problem::InvalidQuantity;
    }
    if (stock.length - stock.trim <= 0) {
        return Problem::TrimTooLarge;
    }
    return Problem::None;
}

std::vector<const EdgeBand *> edgeBandsTooLow(const Part &part, const Project &project)
{
    std::vector<const EdgeBand *> out;
    const Length thickness = effectiveThickness(part, project);
    if (thickness <= 0) {
        return out;
    }
    for (const auto &id : part.edges) {
        const EdgeBand *band = project.edgeBand(id);
        if (band && band->height > 0 && band->height < thickness + project.minEdgeOverhang
            && std::find(out.begin(), out.end(), band) == out.end()) {
            out.push_back(band);
        }
    }
    return out;
}

bool isUsableOffcut(Length a, Length b, const Project &project)
{
    const Length l = std::max(a, b);
    const Length w = std::min(a, b);
    return l >= project.minOffcutLength && w >= project.minOffcutWidth;
}

std::vector<int> sheetsWithoutPrice(const Project &project)
{
    std::vector<int> list;
    for (size_t i = 0; i < project.sheets.size(); ++i) {
        const StockSheet &s = project.sheets[i];
        if (!s.enabled || s.price > 0 || validateSheet(s) != Problem::None) {
            continue;
        }
        const bool used = std::any_of(project.parts.begin(), project.parts.end(), [&](const Part &part) {
            return part.enabled && part.quantity > 0 && part.length > 0 && part.width > 0
                && (!project.options.considerMaterial
                    || (materialKey(part.material) == materialKey(s.material) && effectiveThickness(part, project) == effectiveThickness(s, project)));
        });
        if (used) {
            list.push_back(int(i));
        }
    }
    return list;
}

std::vector<int> barsWithoutPrice(const Project &project)
{
    std::vector<int> list;
    for (size_t i = 0; i < project.linearStock.size(); ++i) {
        const LinearStock &s = project.linearStock[i];
        if (!s.enabled || s.price > 0 || validateLinearStock(s) != Problem::None) {
            continue;
        }
        const bool used = std::any_of(project.linearParts.begin(), project.linearParts.end(), [&](const LinearPart &part) {
            return part.enabled && part.quantity > 0 && part.length > 0
                && (!project.options.considerMaterial || materialKey(part.material) == materialKey(s.material));
        });
        if (used) {
            list.push_back(int(i));
        }
    }
    return list;
}

} // namespace KutList
