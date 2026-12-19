// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#pragma once

#include "kutlistcore_export.h"
#include "project.h"
#include "solution.h"

#include <atomic>
#include <functional>

namespace KutList
{

/// Two-dimensional guillotine cutting optimizer.
///
/// The optimizer runs many fast constructive packing runs (guillotine packer
/// after Jukka Jylänki, "A Thousand Ways to Pack the Bin") with different part
/// orders, fit heuristics and split rules, followed by a local search on the
/// best order, and keeps the best solution according to the objective.
///
/// Results are deterministic for a given project and seed as long as no time
/// limit cuts the search short (timeLimitMs <= 0 disables the limit).
class KUTLISTCORE_EXPORT Optimizer
{
public:
    /// Called from worker threads with the number of finished and total runs.
    using ProgressCallback = std::function<void(int done, int total)>;

    struct Control {
        const std::atomic<bool> *cancel = nullptr;
        ProgressCallback progress;
        int threads = 0; ///< 0 = number of hardware threads
    };

    static Solution optimize(const Project &project);
    static Solution optimize(const Project &project, const Control &control);

    /// Computes statistics of a solution. Exposed for tests.
    static Statistics computeStatistics(const Project &project, const Solution &solution);
};

} // namespace KutList
