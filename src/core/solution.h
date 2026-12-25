// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#pragma once

#include "kutlistcore_export.h"
#include "units.h"

#include <QString>

#include <map>
#include <vector>

namespace KutList
{

/// Axis-aligned rectangle on a sheet. x runs along the sheet length,
/// y along the sheet width. The origin is the bottom left corner.
struct Rect {
    Length x = 0;
    Length y = 0;
    Length w = 0;
    Length h = 0;

    Area area() const
    {
        return w * h;
    }
    bool isEmpty() const
    {
        return w <= 0 || h <= 0;
    }
    bool contains(const Rect &o) const
    {
        return o.x >= x && o.y >= y && o.x + o.w <= x + w && o.y + o.h <= y + h;
    }
    bool intersects(const Rect &o) const
    {
        return o.x < x + w && x < o.x + o.w && o.y < y + h && y < o.y + o.h;
    }
    bool operator==(const Rect &) const = default;
};

/// One part instance placed on a sheet.
struct Placement {
    int partIndex = -1; ///< index into Project::parts
    int instance = 0; ///< 0-based copy number of that part
    Rect rect; ///< cut size as placed
    bool rotated = false; ///< true if the part length runs along the sheet width
};

/// How a cut is made at the saw (see FenceLimit).
enum class CutMethod {
    Fence, ///< the wanted piece runs along the fence
    FarSide, ///< too wide for the fence: the remaining piece (trim cuts: the rough edge) runs along the fence
    GuideRail, ///< not possible with the fence: mark and cut with a guide rail
};

/// A single guillotine cut. Cuts are stored in sawing order.
struct Cut {
    Length x = 0; ///< start point
    Length y = 0;
    Length length = 0;
    bool vertical = false; ///< true: cut runs along y (constant x); false: along x (constant y)
    int level = 0; ///< depth in the cut tree; 0 = trim and first cuts
    bool trim = false; ///< edge trim cut
    bool rough = false; ///< pre-cut with the hand saw (see PreCut)
    Length offset = 0; ///< distance from the reference edge of the piece being cut (fence setting), which can be on either side; trim cuts: width taken off
    int panel = -1; ///< index into SheetLayout::roughPanels for cuts inside a pre-cut panel
    Rect piece = {}; ///< the piece as it is before this cut (position on the sheet); empty if unknown
    CutMethod method = CutMethod::Fence;
    /// Distance between fence and blade, or from the reference edge to the
    /// mark (GuideRail). 0 for trim cuts planned without a fence limit.
    Length fence = 0;
    /// Planned width of the piece before the cut if it has to be measured,
    /// because the size of a part depends on it (FarSide); otherwise 0.
    Length measure = 0;
    /// The fence is set to the measured width minus this (wanted size + kerf).
    Length deduct = 0;
};

struct SheetLayout {
    int stockIndex = -1; ///< index into Project::sheets
    Length length = 0; ///< full sheet size
    Length width = 0;
    Rect usable; ///< sheet area inside the trims
    std::vector<Placement> placements;
    std::vector<Cut> cuts;
    std::vector<Rect> offcuts; ///< remaining free rectangles
    /// Pieces produced by the rough cuts that are then cut on the table saw
    /// (labelled A, B, C, ...), as they leave the hand saw: including the
    /// allowance that the trim cuts take off. Empty if no pre-cut was needed.
    std::vector<Rect> roughPanels;

    Area partsArea() const;
    Area offcutArea() const;
    Length cutLength() const;
    /// Ratio of parts area to sheet area, 0..1.
    double usage() const;
};

/// One piece cut from a bar (linear cutting).
struct BarPiece {
    int partIndex = -1; ///< index into Project::linearParts
    int instance = 0;
    Length x = 0; ///< start position on the bar
    Length length = 0;
};

/// Cutting layout of one bar.
struct BarLayout {
    int stockIndex = -1; ///< index into Project::linearStock
    Length length = 0; ///< full bar length
    Length start = 0; ///< usable start (after the end trim)
    std::vector<BarPiece> pieces;
    Length offcut = 0; ///< length of the remaining piece at the end
    Length used() const
    {
        Length l = 0;
        for (const auto &p : pieces) {
            l += p.length;
        }
        return l;
    }
};

struct UnplacedPart {
    int partIndex = -1;
    int count = 0;
};

struct Statistics {
    int sheetCount = 0;
    int partCount = 0; ///< placed part instances
    int unplacedCount = 0; ///< part instances that could not be placed
    Area sheetArea = 0; ///< total area of used sheets
    Area partsArea = 0;
    Area offcutArea = 0;
    Area trimArea = 0;
    Area kerfArea = 0; ///< everything else: saw kerf and slivers
    int cutCount = 0;
    Length cutLength = 0;
    std::map<QString, Length> edgeBandLength; ///< finished edge length per edge band id
    int roughCutCount = 0;
    Length roughCutLength = 0;
    Area toleranceArea = 0; ///< area lost to the extra width of rough cuts
    int oversizedCount = 0; ///< placed part instances larger than the table saw limit
    int guideRailCuts = 0; ///< cuts that are not possible with the fence (see FenceLimit)
    int fenceChanges = 0; ///< how often the fence is moved in sawing order (trims without a setting excluded)
    int fenceSettings = 0; ///< number of distinct fence settings over all cuts
    int barCount = 0;
    Length barLength = 0; ///< total length of the used bars
    Length linearPartsLength = 0;
    Length usableBarOffcutLength = 0; ///< offcuts at least Project::minBarOffcut long
    int linearPieceCount = 0;
    int linearUnplacedCount = 0;
    int usableOffcutCount = 0; ///< sheet offcuts worth keeping
    Area usableOffcutArea = 0;
    double linearCost = 0.0; ///< used bars times their price
    double linearUsage() const
    {
        return barLength > 0 ? double(linearPartsLength) / double(barLength) : 0.0;
    }
    double materialCost = 0.0; ///< used sheets times material price
    double edgeBandCost = 0.0;
    bool hasCost = false; ///< any price was set
    double usage() const
    {
        return sheetArea > 0 ? double(partsArea) / double(sheetArea) : 0.0;
    }
};

/// Label of a rough panel: A, B, ..., Z, AA, AB, ...
KUTLISTCORE_EXPORT QString panelLabel(int index);

struct Solution {
    std::vector<SheetLayout> sheets;
    std::vector<UnplacedPart> unplaced;
    std::vector<BarLayout> bars;
    std::vector<UnplacedPart> unplacedLinear; ///< partIndex refers to Project::linearParts
    Statistics stats;
    bool cancelled = false;
    int runs = 0; ///< number of packing runs evaluated

    bool isEmpty() const
    {
        return sheets.empty() && unplaced.empty() && bars.empty() && unplacedLinear.empty();
    }
};

} // namespace KutList
