// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#pragma once

#include "project.h"
#include "solution.h"

#include <atomic>

namespace KutList
{

/// Linear (1D) cutting of bars, battens and beams. Fills Solution::bars and
/// Solution::unplacedLinear. Deterministic for a given project.
class KUTLISTCORE_EXPORT LinearOptimizer
{
public:
    static void optimize(const Project &project, Solution &solution, const std::atomic<bool> &cancel);
};

} // namespace KutList
