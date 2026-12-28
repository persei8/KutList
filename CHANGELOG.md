# Changelog

All notable changes to KutList are listed here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), versions follow
[Semantic Versioning](https://semver.org/).

## [Unreleased]

### Changed

- The same project now gives the same plan on Linux, Windows and macOS. Plans can therefore differ from those of earlier versions
- Every row of the parts table gets its own colour in the plan, the bars and the exports. The Colors menu above the plan switches between standard, basic, muted, pastel and vivid colours or one colour per material. Labels switch to white on dark colours
- Sheets and bars have a frame, so that they stay visible when parts cover them completely. Every row of the stock tables has its own background and frame colour, so that different sheets and bars are easy to tell apart. The Colors menu offers quiet, natural and strong colours for them

### Fixed

- Pre-cutting: if the waste beside a part was narrower than the kerf, the cut could be missing from the plan, or the workshop mode showed it without the piece to be cut

## [0.1.2] - 2026-12-25

### Added

- Workshop mode: the piece to be cut is outlined with its size, the rest of the sheet is faded
- Workshop mode: jump to the next or previous panel, sheet or bar (buttons, or Down and Up)
- Limited rip fence (Project Settings, saw section):
  - pieces that are too wide are cut with the remaining piece against the fence; the workshop mode
    asks for the measured width where the size of a part depends on it
  - the outer edges of the sheet are trimmed first, as a strip with the fence set to the trim less
    the kerf; the fence is only set to the remaining width where that is a finished size
  - if the trim is too narrow for a strip, the parts are moved into the waste where possible
  - cuts that are not possible with the fence are marked for the guide rail
- On the very first start KutList asks whether to start with an empty project or with the example project (base cabinet)
- Edge band height check: parts whose band is not higher than the part thickness by at least the
  minimum overhang (Project Settings → Edge Banding, default 2 mm) are marked in the parts table
- Parts and bar parts that could not be placed show the reason in the table: no stock of the
  material, no sheet in the part's thickness, thickness missing although the material comes in
  several thicknesses, larger than the largest sheet or bar, grain does not allow rotating, or all
  matching stock used up; `kutlist-cli` lists them with the reason on standard error

### Changed

- The trim is now set per stock sheet (one value for all four edges) and per bar in stock, in the tables, instead of in the project settings; the default is 0. Older projects are converted: every sheet gets the largest of the four former values. Projects saved now can not be opened with 0.1.1
- Pre-cutting: the parts of a panel lie at the outer edges of the sheet and the waste beside the rough cut; rough edges are only trimmed where a part touches them
- Without a limited rip fence the sheet edges are now also trimmed only where parts lie, and with pre-cutting on the panels instead of on the whole sheet
- Pre-cutting: rough cuts with only waste behind them run right beside the parts, so the waste stays in one large offcut and the panels are smaller
- Goal “Fewest fence changes”: cuts with the same fence setting follow each other within a panel, also across strips; the statistics show how often the fence is moved
- Table columns are only as wide as their header and contents; “Thickness” and “Priority” are
  abbreviated in the header, with the full title as tooltip
- Stock tables: the header tooltips of “Trim” and “Priority” explain what the values do
- Parts table and edge banding dialog: the grain and edge symbols show the part upright (width
  horizontal, length vertical), so the edges along the length are left and right; the sides are
  named after length and width (L1, L2, W1, W2) instead of long and short side
- The edge band allowance is now described as what it is: the pre-milling allowance that the edge
  bander mills off the panel edge before gluing, added to the cut size

### Fixed

- Pre-cut: the panel sizes and the fence settings of the rough cuts did not include the allowance that is trimmed off afterwards, so the panels came out too small; trim cuts now show how much they take off
- Lengths, areas and prices now use the decimal separator of the system's number format, also when it differs from the language of the user interface; both comma and point are still accepted as input
- Self-compiled builds that are not installed showed a generic icon instead of the KutList logo

## [0.1.1] - 2026-12-21

### Changed

- Separate material suggestions for the sheet and the bar tables
- Edge Bands tab next to the sheet tabs; Enter no longer adds a new row automatically
- New example data in a new project
- Cutting plans: smoother scrolling, tooltips at the mouse position, larger labels that follow
  the default font; inner scroll bars only when a zoomed sheet really scrolls
- About window sized to its content

### Fixed

- AppImage aborted on Wayland ("Failed to load client buffer integration: wayland-egl")
- Missing icons in the AppImage and on macOS (Breeze icons are bundled now); plan labels with
  the wrong font size in the AppImage
- Maximized window state was not restored after leaving workshop full-screen on Wayland
- Placeholder of empty tables was positioned incorrectly
- Recent files: real path of files opened through the Flatpak document portal, no duplicates
- Error messages in the log when the About window was closed

## [0.1.0] - 2026-12-19

First public version.

### Added

- Parts, stock sheets and edge bands in spreadsheet-like tables (material as a plain name, price per stock sheet) with undo/redo,
  multi-row editing and copy/paste from spreadsheets
- CSV import of parts and stock sheets with column assignment (also exports of other cut list programs)
- Optional thickness per part and stock sheet
- Guillotine optimizer with saw kerf, edge trim, grain direction, materials, stock quantities and
  priorities; optimization goals least waste, fewest cuts and fewest fence changes; genetic search
- Pre-cut of sheets that are larger than the table saw limit (rough cuts with a hand saw); the optimizer splits off panels as large as the table saw takes, so that only the necessary rough cuts are made
- Edge banding per part side with band thickness and machining allowance
- Offcut stock management: usable offcuts are marked and can be taken into stock
- Linear (1D) cutting of bars, battens and beams with kerf and end trim
- Cutting plans with dimensions along the part edges, grain lines, cut order and statistics
  (usage, cuts, edge band length, cost)
- Workshop mode (F11) that shows one cut at a time
- Export: PDF cutting plan, labels with QR codes, CSV, SVG and PNG
- `kutlist-cli` command line tool
- Cutting plans that stay readable in dark colour schemes; tables that follow the panel width
- German translation
- Builds for Linux (Flatpak, AppImage), Windows and macOS in CI

[Unreleased]: https://github.com/persei8/KutList/compare/v0.1.1...HEAD
[0.1.1]: https://github.com/persei8/KutList/compare/v0.1.0...v0.1.1
[0.1.0]: https://github.com/persei8/KutList/releases/tag/v0.1.0
