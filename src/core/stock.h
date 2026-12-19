// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#pragma once

#include "project.h"
#include "solution.h"

namespace KutList
{

/// Result of booking a cutting plan into the stock.
struct StockUpdate {
    int sheetOffcutsAdded = 0;
    int barOffcutsAdded = 0;
    int sheetsUsed = 0;
    int barsUsed = 0;
};

/// Takes a cutting plan into the stock: usable offcuts (see isUsableOffcut and
/// Project::minBarOffcut) become new stock items with priority -1, so that
/// they are used first. If consumeStock is set, the used sheets and bars are
/// removed from limited stock quantities. Indices in the solution must refer
/// to this project (the solution must not be outdated).
KUTLISTCORE_EXPORT StockUpdate takeIntoStock(Project &project, const Solution &solution, bool consumeStock);

} // namespace KutList
