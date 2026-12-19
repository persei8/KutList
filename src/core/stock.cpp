// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#include "stock.h"

#include <map>

namespace KutList
{

StockUpdate takeIntoStock(Project &project, const Solution &solution, bool consumeStock)
{
    StockUpdate u;
    std::map<int, int> sheetUse;
    std::map<int, int> barUse;
    std::vector<StockSheet> newSheets;
    std::vector<LinearStock> newBars;

    for (size_t si = 0; si < solution.sheets.size(); ++si) {
        const SheetLayout &layout = solution.sheets[si];
        if (layout.stockIndex < 0 || layout.stockIndex >= int(project.sheets.size())) {
            continue;
        }
        const StockSheet &from = project.sheets[layout.stockIndex];
        ++sheetUse[layout.stockIndex];
        for (const Rect &o : layout.offcuts) {
            if (!isUsableOffcut(o.w, o.h, project)) {
                continue;
            }
            // The offcut keeps its orientation relative to the sheet, so the grain stays valid.
            StockSheet s;
            s.name = QStringLiteral("%1 %2 × %3").arg(from.name.isEmpty() ? QStringLiteral("Offcut") : from.name, formatLength(o.w, project.unit), formatLength(o.h, project.unit));
            s.length = o.w;
            s.width = o.h;
            s.quantity = 1;
            s.materialId = from.materialId;
            s.grain = from.grain;
            s.priority = -1;
            newSheets.push_back(s);
            ++u.sheetOffcutsAdded;
        }
    }
    for (const BarLayout &bar : solution.bars) {
        if (bar.stockIndex < 0 || bar.stockIndex >= int(project.linearStock.size())) {
            continue;
        }
        const LinearStock &from = project.linearStock[bar.stockIndex];
        ++barUse[bar.stockIndex];
        if (bar.offcut >= project.minBarOffcut && bar.offcut > 0) {
            LinearStock b;
            b.name = QStringLiteral("%1 %2").arg(from.name.isEmpty() ? QStringLiteral("Offcut") : from.name, formatLength(bar.offcut, project.unit));
            b.length = bar.offcut;
            b.quantity = 1;
            b.materialId = from.materialId;
            b.priority = -1;
            newBars.push_back(b);
            ++u.barOffcutsAdded;
        }
    }
    for (const auto &[index, count] : sheetUse) {
        u.sheetsUsed += count;
        if (consumeStock && project.sheets[index].quantity > 0) {
            project.sheets[index].quantity = std::max(0, project.sheets[index].quantity - count);
            if (project.sheets[index].quantity == 0) {
                // 0 would mean unlimited: switch the row off instead.
                project.sheets[index].enabled = false;
            }
        }
    }
    for (const auto &[index, count] : barUse) {
        u.barsUsed += count;
        if (consumeStock && project.linearStock[index].quantity > 0) {
            project.linearStock[index].quantity = std::max(0, project.linearStock[index].quantity - count);
            if (project.linearStock[index].quantity == 0) {
                project.linearStock[index].enabled = false;
            }
        }
    }
    project.sheets.insert(project.sheets.end(), newSheets.begin(), newSheets.end());
    project.linearStock.insert(project.linearStock.end(), newBars.begin(), newBars.end());
    return u;
}

} // namespace KutList
