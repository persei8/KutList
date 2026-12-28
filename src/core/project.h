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
/// L1/L2 are the two sides that run along the length of the part,
/// W1/W2 the two sides that run along its width (whichever is longer).
enum Edge {
    EdgeL1 = 0,
    EdgeL2 = 1,
    EdgeW1 = 2,
    EdgeW2 = 3,
    EdgeCount = 4,
};

/// A type of edge banding, e.g. "ABS 2 mm white".
struct KUTLISTCORE_EXPORT EdgeBand {
    QString id;
    QString name;
    Length thickness = 0; ///< thickness of the band
    /// Pre-milling allowance: material the edge bander mills off the panel
    /// edge before the band is glued on. Added to the cut size on every banded side.
    Length allowance = 0;
    Length height = 0; ///< band height, optional; checked against the part thickness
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
    QString material; ///< material name; parts go on sheets of the same material
    Length thickness = 0; ///< 0 = not specified
    Grain grain = Grain::None;
    int priority = 0; ///< lower values are used first (e.g. offcuts)
    Length trim = 0; ///< cut off at each of the four edges to get clean edges
    double price = 0.0; ///< optional price per sheet
    bool enabled = true;

    bool operator==(const StockSheet &) const = default;
};

/// A part to cut, given in finished dimensions.
struct KUTLISTCORE_EXPORT Part {
    QString name;
    Length length = 0;
    Length width = 0;
    int quantity = 1;
    QString material; ///< material name, matched with the sheets
    Length thickness = 0; ///< 0 = not specified
    Grain grain = Grain::None;
    std::array<QString, EdgeCount> edges; ///< edge band id per edge, empty = no banding
    bool subtractEdges = true; ///< per-part switch for edge thickness subtraction
    bool enabled = true;

    bool operator==(const Part &) const = default;
};

/// A bar, batten or beam in stock for linear (1D) cutting.
struct KUTLISTCORE_EXPORT LinearStock {
    QString name;
    Length length = 0;
    int quantity = 0; ///< 0 means unlimited
    QString material; ///< material name
    int priority = 0; ///< lower values are used first (e.g. offcuts)
    Length trim = 0; ///< cut off at the start of the bar (squaring the end)
    double price = 0.0; ///< optional price per piece
    bool enabled = true;

    bool operator==(const LinearStock &) const = default;
};

/// A piece to cut from a bar (1D).
struct KUTLISTCORE_EXPORT LinearPart {
    QString name;
    Length length = 0;
    int quantity = 1;
    QString material; ///< material name, matched with the bars
    bool enabled = true;

    bool operator==(const LinearPart &) const = default;
};

enum class Objective {
    MinimizeWaste, ///< fewest sheets / least waste, then large offcuts
    MinimizeCuts, ///< fewest cuts and shortest total cut length
    MinimizeFenceChanges, ///< fewest different fence settings at the saw
    MinimizeCost, ///< lowest total price of the sheets and bars, then fewest cuts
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

/// Rip fence of the table saw. Pieces wider than the fence opens are cut with
/// the remaining piece against the fence; what does not work either way is
/// left for the guide rail. Switched off e.g. for a panel saw with a large
/// sliding table.
struct KUTLISTCORE_EXPORT FenceLimit {
    bool enabled = false;
    Length max = 8000; ///< largest distance between fence and blade
    Length minStrip = 200; ///< narrowest strip between fence and blade

    /// True if the fence can be set to this distance.
    bool fits(Length distance) const
    {
        return distance >= minStrip && distance <= max;
    }

    bool operator==(const FenceLimit &) const = default;
};

struct KUTLISTCORE_EXPORT Project {
    static constexpr int FormatVersion = 4;

    QString name;
    Unit unit = Unit::Millimetre;
    Length kerf = 32; ///< saw blade width, 3.2 mm
    bool subtractEdgeThickness = true; ///< project-wide default, can be switched off per part
    Length defaultAllowance = 0; ///< default pre-milling allowance for new edge band types
    /// The band must be at least this much higher than the part is thick
    /// (in total, for both faces), so that it can be trimmed flush.
    Length minEdgeOverhang = 20;
    Options options;
    PreCut preCut;
    FenceLimit fence;
    QString currency = QStringLiteral("€");
    /// Offcuts at least this large (in either orientation) are worth keeping;
    /// they are marked in the plan and can be taken into stock.
    Length minOffcutLength = 3000;
    Length minOffcutWidth = 1000;
    /// Linear offcuts at least this long are kept.
    Length minBarOffcut = 3000;
    std::vector<LinearStock> linearStock;
    std::vector<LinearPart> linearParts;
    std::vector<EdgeBand> edgeBands;
    std::vector<StockSheet> sheets;
    std::vector<Part> parts;

    bool operator==(const Project &) const = default;

    const EdgeBand *edgeBand(const QString &id) const;

    /// Generates a new unique id for edge bands.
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
/// enabled for the project and the part) and the pre-milling allowance of the
/// band is added back:
///   cut length = length - (t(W1) - a(W1)) - (t(W2) - a(W2))
///   cut width  = width  - (t(L1) - a(L1)) - (t(L2) - a(L2))
/// With subtraction off only the allowance is added.
KUTLISTCORE_EXPORT CutSize cutSize(const Part &part, const Project &project);

/// Thickness used to match parts and sheets (0 = not specified). A part
/// without its own thickness takes the thickness of the sheets of its
/// material if they all have the same one.
KUTLISTCORE_EXPORT Length effectiveThickness(const Part &part, const Project &project);
KUTLISTCORE_EXPORT Length effectiveThickness(const StockSheet &sheet, const Project &project);

/// Key for matching material names: trimmed and case-insensitive.
KUTLISTCORE_EXPORT QString materialKey(const QString &name);

/// Indices of the stock sheets that can be used for a part but have no price.
/// Objective::MinimizeCost counts them as free.
KUTLISTCORE_EXPORT std::vector<int> sheetsWithoutPrice(const Project &project);
/// The same for bars: indices into Project::linearStock.
KUTLISTCORE_EXPORT std::vector<int> barsWithoutPrice(const Project &project);

/// Result of validating a part or sheet. The UI translates these codes.
enum class Problem {
    None,
    NonPositiveSize, ///< length or width <= 0
    InvalidQuantity,
    EdgeBandTooThick, ///< cut size <= 0 after subtracting edge bands
    UnknownEdgeBand,
    TrimTooLarge, ///< trims leave no usable area
};

KUTLISTCORE_EXPORT Problem validatePart(const Part &part, const Project &project);
KUTLISTCORE_EXPORT Problem validateSheet(const StockSheet &sheet);
KUTLISTCORE_EXPORT Problem validateLinearPart(const LinearPart &part, const Project &project);
KUTLISTCORE_EXPORT Problem validateLinearStock(const LinearStock &stock);

/// Edge bands on the part that are too low for its thickness: band height
/// < part thickness + Project::minEdgeOverhang. Bands without a height and
/// parts without a known thickness are not checked. Each band once.
KUTLISTCORE_EXPORT std::vector<const EdgeBand *> edgeBandsTooLow(const Part &part, const Project &project);

/// True if an offcut of this size is worth keeping (see Project::minOffcutLength).
KUTLISTCORE_EXPORT bool isUsableOffcut(Length a, Length b, const Project &project);

} // namespace KutList
