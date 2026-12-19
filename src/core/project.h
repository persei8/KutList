// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#pragma once

#include "kutlistcore_export.h"
#include "units.h"

#include <QString>

#include <array>
#include <vector>

namespace KutList
{

/// Direction of the grain. "Length" means the grain runs along the length
/// of a part or sheet (the x axis of a sheet layout).
enum class Grain {
    None,
    Length,
    Width,
};

KUTLISTCORE_EXPORT QString grainToString(Grain g);
KUTLISTCORE_EXPORT Grain grainFromString(const QString &s);

/// Index of the four edges of a part.
/// L1/L2 are the two long sides (they run along the length),
/// W1/W2 are the two short sides (they run along the width).
enum Edge {
    EdgeL1 = 0,
    EdgeL2 = 1,
    EdgeW1 = 2,
    EdgeW2 = 3,
    EdgeCount = 4,
};

struct KUTLISTCORE_EXPORT Material {
    QString id;
    QString name;
    Length thickness = 0;
    double pricePerSquareMetre = 0.0; ///< optional, 0 = unknown

    bool operator==(const Material &) const = default;
};

/// A type of edge banding, e.g. "ABS 2 mm white".
struct KUTLISTCORE_EXPORT EdgeBand {
    QString id;
    QString name;
    Length thickness = 0; ///< thickness of the band
    Length allowance = 0; ///< machining allowance (e.g. for flush trimming), added back on banded edges
    Length height = 0; ///< band height, optional
    QString color; ///< display colour, "#rrggbb" or empty
    double pricePerMetre = 0.0; ///< optional, 0 = unknown

    bool operator==(const EdgeBand &) const = default;
};

/// A raw sheet in stock.
struct KUTLISTCORE_EXPORT StockSheet {
    QString name;
    Length length = 0;
    Length width = 0;
    int quantity = 1; ///< number of sheets available; 0 means unlimited
    QString materialId;
    Grain grain = Grain::None;
    int priority = 0; ///< lower values are used first (e.g. offcuts)
    bool enabled = true;

    bool operator==(const StockSheet &) const = default;
};

/// A part to cut, given in finished dimensions.
struct KUTLISTCORE_EXPORT Part {
    QString name;
    Length length = 0;
    Length width = 0;
    int quantity = 1;
    QString materialId;
    Grain grain = Grain::None;
    std::array<QString, EdgeCount> edges; ///< edge band id per edge, empty = no banding
    bool subtractEdges = true; ///< per-part switch for edge thickness subtraction
    bool enabled = true;

    bool operator==(const Part &) const = default;
};

enum class Objective {
    MinimizeWaste, ///< fewest sheets / least waste, then large offcuts
    MinimizeCuts, ///< fewest cuts and shortest total cut length
    MinimizeFenceChanges, ///< fewest different fence settings at the saw
};

KUTLISTCORE_EXPORT QString objectiveToString(Objective o);
KUTLISTCORE_EXPORT Objective objectiveFromString(const QString &s);

enum class FirstCut {
    Auto,
    AlongLength, ///< first cut runs parallel to the sheet length (rip into strips)
    AlongWidth, ///< first cut runs parallel to the sheet width (cross cut)
};

KUTLISTCORE_EXPORT QString firstCutToString(FirstCut f);
KUTLISTCORE_EXPORT FirstCut firstCutFromString(const QString &s);

struct KUTLISTCORE_EXPORT Options {
    Objective objective = Objective::MinimizeWaste;
    FirstCut firstCut = FirstCut::Auto;
    bool singleSheetSize = false; ///< use only one stock sheet size per material
    bool considerMaterial = true;
    bool considerGrain = true;
    int timeLimitMs = 2000;
    int randomRuns = 200; ///< number of random permutations tried in addition to sorted orders
    int generations = 30; ///< generations of the genetic improvement search, 0 = off
    quint32 seed = 1;

    bool operator==(const Options &) const = default;
};

/// Pre-cutting of sheets that are too large for the table saw. Pieces larger
/// than the limit are first divided with a rough cut (e.g. a circular hand
/// saw); the rough gap allows for the hand saw's kerf plus its inaccuracy on
/// both sides. The limit applies in both orientations.
struct KUTLISTCORE_EXPORT PreCut {
    bool enabled = false;
    Length maxLength = 15000; ///< 1500 mm
    Length maxWidth = 8000; ///< 800 mm
    Length kerf = 25; ///< kerf of the hand saw, 2.5 mm
    Length tolerance = 30; ///< inaccuracy of a rough cut, 3 mm, on each side

    /// Material lost to one rough cut.
    Length gap() const
    {
        return kerf + 2 * tolerance;
    }
    /// True if a piece of the given size can be handled on the table saw.
    bool fits(Length a, Length b) const
    {
        return (a <= maxLength && b <= maxWidth) || (a <= maxWidth && b <= maxLength);
    }

    bool operator==(const PreCut &) const = default;
};

/// Trim (edge clean-up cut) per sheet edge.
struct KUTLISTCORE_EXPORT Trim {
    Length top = 0;
    Length bottom = 0;
    Length left = 0;
    Length right = 0;

    bool operator==(const Trim &) const = default;
};

struct KUTLISTCORE_EXPORT Project {
    static constexpr int FormatVersion = 2;

    QString name;
    Unit unit = Unit::Millimetre;
    Length kerf = 32; ///< saw blade width, 3.2 mm
    Trim trim;
    bool subtractEdgeThickness = true; ///< project-wide default, can be switched off per part
    Length defaultAllowance = 10; ///< default machining allowance for new edge band types (1 mm)
    Options options;
    PreCut preCut;
    QString currency = QStringLiteral("€");
    std::vector<Material> materials;
    std::vector<EdgeBand> edgeBands;
    std::vector<StockSheet> sheets;
    std::vector<Part> parts;

    bool operator==(const Project &) const = default;

    const Material *material(const QString &id) const;
    const EdgeBand *edgeBand(const QString &id) const;

    /// Generates a new unique id for materials and edge bands.
    static QString newId();
};

/// Cut size of a part (the size the optimizer works with).
struct CutSize {
    Length length = 0;
    Length width = 0;
};

/// Computes the cut size from the finished size.
///
/// On every banded edge the band thickness is subtracted (if subtraction is
/// enabled for the project and the part) and the machining allowance of the
/// band is added back:
///   cut length = length - (t(W1) - a(W1)) - (t(W2) - a(W2))
///   cut width  = width  - (t(L1) - a(L1)) - (t(L2) - a(L2))
/// With subtraction off only the allowance is added.
KUTLISTCORE_EXPORT CutSize cutSize(const Part &part, const Project &project);

/// Result of validating a part or sheet. The UI translates these codes.
enum class Problem {
    None,
    NonPositiveSize, ///< length or width <= 0
    InvalidQuantity,
    EdgeBandTooThick, ///< cut size <= 0 after subtracting edge bands
    UnknownMaterial,
    UnknownEdgeBand,
    TrimTooLarge, ///< trims leave no usable area
};

KUTLISTCORE_EXPORT Problem validatePart(const Part &part, const Project &project);
KUTLISTCORE_EXPORT Problem validateSheet(const StockSheet &sheet, const Project &project);

} // namespace KutList
