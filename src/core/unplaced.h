// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#pragma once

#include "project.h"

#include <vector>

namespace KutList
{

/// Why a part could not be placed. The UI translates these codes.
enum class UnplacedReason {
    Unknown, ///< no specific reason found (e.g. the optimizer ran out of time)
    EdgeBandTooThick, ///< cut size <= 0 after subtracting the edge bands
    NoStockOfMaterial, ///< no usable stock of the part's material
    NoStockOfThickness, ///< stock of the material exists, but not in the part's thickness
    ThicknessAmbiguous, ///< part has no thickness and the sheets of its material differ
    TooLarge, ///< larger than the usable area of every matching sheet (or longer than every bar)
    GrainPreventsFit, ///< would fit rotated, but the grain direction does not allow it
    NotEnoughStock, ///< it fits, but all matching stock is used up
};

struct UnplacedDiagnosis {
    UnplacedReason reason = UnplacedReason::Unknown;
    /// Thicknesses available in the part's material (NoStockOfThickness,
    /// ThicknessAmbiguous), sorted and without duplicates.
    std::vector<Length> thicknesses;
    /// Thickness of the part used for matching (NoStockOfThickness).
    Length thickness = 0;
    /// Largest usable size of the matching stock (TooLarge): length × width
    /// of the sheet with the largest usable area, or the usable bar length.
    Length maxLength = 0;
    Length maxWidth = 0;
    /// Number of matching stock pieces (NotEnoughStock).
    int stockCount = 0;
};

/// Finds out why copies of a part were not placed, using the same matching
/// rules as the optimizer (material, thickness, trim, grain). Meant to be
/// called for parts that the optimizer reported as unplaced.
KUTLISTCORE_EXPORT UnplacedDiagnosis diagnoseUnplaced(const Part &part, const Project &project);

/// The same for a bar part (linear cutting).
KUTLISTCORE_EXPORT UnplacedDiagnosis diagnoseUnplaced(const LinearPart &part, const Project &project);

} // namespace KutList
