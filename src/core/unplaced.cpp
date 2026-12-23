// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "unplaced.h"

#include <algorithm>

namespace KutList
{

namespace
{

void addThickness(std::vector<Length> &list, Length t)
{
    if (std::find(list.begin(), list.end(), t) == list.end()) {
        list.push_back(t);
    }
}

} // namespace

UnplacedDiagnosis diagnoseUnplaced(const Part &part, const Project &project)
{
    UnplacedDiagnosis d;
    const CutSize cs = cutSize(part, project);
    if (cs.length <= 0 || cs.width <= 0) {
        d.reason = UnplacedReason::EdgeBandTooThick;
        return d;
    }

    // Sheets the optimizer would use for this part (see Optimizer::optimize).
    const bool considerMaterial = project.options.considerMaterial;
    const QString material = materialKey(part.material);
    const Length thickness = effectiveThickness(part, project);
    std::vector<const StockSheet *> matching;
    std::vector<Length> materialThicknesses;
    for (const StockSheet &s : project.sheets) {
        if (!s.enabled || validateSheet(s, project) != Problem::None) {
            continue;
        }
        if (considerMaterial) {
            if (materialKey(s.material) != material) {
                continue;
            }
            addThickness(materialThicknesses, effectiveThickness(s, project));
            if (effectiveThickness(s, project) != thickness) {
                continue;
            }
        }
        matching.push_back(&s);
    }
    std::sort(materialThicknesses.begin(), materialThicknesses.end());

    if (matching.empty()) {
        if (materialThicknesses.empty()) {
            d.reason = UnplacedReason::NoStockOfMaterial;
        } else {
            // effectiveThickness() is 0 for a part without thickness whose
            // material comes in several thicknesses.
            d.reason = part.thickness <= 0 && thickness <= 0 && materialThicknesses.size() > 1 ? UnplacedReason::ThicknessAmbiguous
                                                                                                : UnplacedReason::NoStockOfThickness;
            d.thicknesses = materialThicknesses;
            d.thickness = thickness;
        }
        return d;
    }

    const Trim &t = project.trim;
    bool fits = false;
    bool fitsRotated = false;
    Area bestArea = -1;
    int stockCount = 0;
    bool unlimited = false;
    for (const StockSheet *s : matching) {
        const Length ul = s->length - t.left - t.right;
        const Length uw = s->width - t.bottom - t.top;
        if (Area(ul) * Area(uw) > bestArea) {
            bestArea = Area(ul) * Area(uw);
            d.maxLength = ul;
            d.maxWidth = uw;
        }
        const bool straight = cs.length <= ul && cs.width <= uw;
        const bool rotated = cs.width <= ul && cs.length <= uw;
        if (project.options.considerGrain && part.grain != Grain::None && s->grain != Grain::None) {
            // Same rule as the packer: the grain of the part follows the sheet.
            fits = fits || (part.grain == s->grain ? straight : rotated);
            fitsRotated = fitsRotated || straight || rotated;
        } else {
            fits = fits || straight || rotated;
        }
        unlimited = unlimited || s->quantity == 0;
        stockCount += s->quantity;
    }
    if (!fits) {
        d.reason = fitsRotated ? UnplacedReason::GrainPreventsFit : UnplacedReason::TooLarge;
        return d;
    }
    if (!unlimited) {
        d.reason = UnplacedReason::NotEnoughStock;
        d.stockCount = stockCount;
    }
    return d;
}

UnplacedDiagnosis diagnoseUnplaced(const LinearPart &part, const Project &project)
{
    UnplacedDiagnosis d;
    const QString material = materialKey(part.material);
    bool any = false;
    bool fits = false;
    bool unlimited = false;
    int stockCount = 0;
    for (const LinearStock &s : project.linearStock) {
        if (!s.enabled || validateLinearStock(s, project) != Problem::None) {
            continue;
        }
        if (project.options.considerMaterial && materialKey(s.material) != material) {
            continue;
        }
        any = true;
        const Length usable = s.length - project.barTrim;
        d.maxLength = std::max(d.maxLength, usable);
        fits = fits || part.length <= usable;
        unlimited = unlimited || s.quantity == 0;
        stockCount += s.quantity;
    }
    if (!any) {
        d.reason = UnplacedReason::NoStockOfMaterial;
    } else if (!fits) {
        d.reason = UnplacedReason::TooLarge;
    } else if (!unlimited) {
        d.reason = UnplacedReason::NotEnoughStock;
        d.stockCount = stockCount;
    }
    return d;
}

} // namespace KutList
