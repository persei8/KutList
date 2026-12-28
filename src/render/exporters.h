// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 KutList contributors

#pragma once

#include "colorscheme.h"
#include "project.h"
#include "solution.h"
#include "unplaced.h"

#include <QString>

/// Export of cutting plans: PDF, labels, SVG, PNG and CSV.
namespace KutList::Export
{

struct PdfOptions {
    bool partsList = true; ///< summary page with statistics and the parts list
    bool cutLists = true; ///< numbered cut list after each sheet
    bool preCutPages = true; ///< pre-cut overview per sheet when rough cuts exist
    PlanColors colors;
};

/// Writes the cutting plan: summary, one page per sheet, cut lists.
bool writePlanPdf(const Project &project, const Solution &solution, const QString &path, const PdfOptions &options, QString *error = nullptr);

struct LabelOptions {
    int columns = 3;
    int rows = 8; ///< 3 x 8 labels of 70 x 37 mm on A4
    bool qrCode = false; ///< needs KF6 Prison
};

/// Writes one label per placed part instance on A4 label sheets.
bool writeLabelsPdf(const Project &project, const Solution &solution, const QString &path, const LabelOptions &options, QString *error = nullptr);

/// True if QR codes can be generated.
bool hasQrSupport();

/// Writes one sheet layout as SVG.
bool writeSheetSvg(const Project &project, const SheetLayout &layout, const QString &path, QString *error = nullptr, const PlanColors &colors = {});

/// Writes one sheet layout as PNG with the given width in pixels.
bool writeSheetPng(const Project &project, const SheetLayout &layout, const QString &path, int pixelWidth = 2000, QString *error = nullptr,
                   const PlanColors &colors = {});

/// One row per placed part instance with its sheet, position and sizes.
QString cutListCsv(const Project &project, const Solution &solution);

/// Writes text (UTF-8) to a file atomically.
bool writeTextFile(const QString &path, const QString &text, QString *error = nullptr);

/// Human readable kind of a cut: "Rough cut", "Trim", "Rip cut", "Cross cut".
QString cutKind(const Cut &cut);

/// Short description of a cut for cut lists and the workshop mode, e.g.
/// "Rip cut · fence 562 mm · length 2070 mm".
QString cutDescription(const Project &project, const Cut &cut);

/// Fence setting of a cut with its unit left out, e.g. "562", "762 (far side)",
/// "measured − 923.2" or "920 (guide rail)". Empty for trims without one.
QString fenceText(const Project &project, const Cut &cut);

/// Name of a sheet layout, e.g. "Melamine 2800 × 2070".
QString sheetTitle(const Project &project, const SheetLayout &layout);

/// Translated reason why a part (bars = false) or bar part (bars = true)
/// could not be placed, e.g. "There are no stock sheets of “Oak”.". Empty
/// if no specific reason is known.
QString unplacedReason(const Project &project, const UnplacedDiagnosis &diagnosis, const QString &material, bool bars);

} // namespace KutList::Export
