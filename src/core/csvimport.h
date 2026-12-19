// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#pragma once

#include "kutlistcore_export.h"
#include "project.h"

#include <QChar>
#include <QList>
#include <QString>
#include <QStringList>

namespace KutList
{

/// Import of parts and stock sheets from CSV files or tab separated clipboard
/// text (e.g. copied from LibreOffice Calc or exported from cutlistoptimizer.com).
namespace CsvImport
{

/// Fields of a part that a CSV column can be mapped to.
enum class Field {
    Ignore,
    Name,
    Length,
    Width,
    Quantity,
    Material,
    Grain,
    EdgeL1,
    EdgeL2,
    EdgeW1,
    EdgeW2,
    Enabled,
    Priority, ///< stock sheets only
    Thickness,
};

/// Guesses the delimiter from the first lines: tab, semicolon, comma or pipe.
KUTLISTCORE_EXPORT QChar detectDelimiter(const QString &text);

/// Parses delimited text into rows of cells. Supports quoted cells with
/// embedded delimiters, doubled quotes and line breaks.
KUTLISTCORE_EXPORT QList<QStringList> parse(const QString &text, QChar delimiter);

/// Guesses the field of a column from its header text (English and German).
KUTLISTCORE_EXPORT Field guessField(const QString &header);

struct Result {
    std::vector<Part> parts;
    std::vector<StockSheet> sheets;
    std::vector<Material> newMaterials; ///< materials referenced by name that did not exist yet
    std::vector<EdgeBand> newEdgeBands;
    int skippedRows = 0; ///< rows without valid length or width
};

/// Converts parsed rows into parts. Materials and edge bands are matched
/// by name (case-insensitive) against the project; unknown names create new
/// entries. Lengths are interpreted in the project's unit.
KUTLISTCORE_EXPORT Result toParts(const QList<QStringList> &rows, const QList<Field> &mapping, bool hasHeader, const Project &project);

/// Converts parsed rows into stock sheets. Edge band columns are ignored.
/// A quantity of 0, "∞" or "unlimited" means unlimited stock.
KUTLISTCORE_EXPORT Result toSheets(const QList<QStringList> &rows, const QList<Field> &mapping, bool hasHeader, const Project &project);

} // namespace CsvImport
} // namespace KutList
