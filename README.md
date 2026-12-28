# KutList

> [!WARNING]
> KutList is in early development. Version 0.1 is a development release: features, the
> project file format and the user interface can still change, and there will be bugs.
> Check the cutting plans before you cut expensive material, and please report problems in the
> [issue tracker](https://github.com/persei8/KutList/issues).

KutList optimizes cutting layouts for both sheet material (guillotine cuts) and linear stock such as bars and battens. It takes into account saw kerf, edge trim, grain direction, material and thickness, stock quantities with priorities, and edge banding with optional thickness compensation. For large sheets it can plan rough pre-cuts with a hand saw first. You can optimize for least waste, fewest cuts, fewest fence changes or lowest cost. Data entry works in spreadsheet-style tables, with copy and paste to and from LibreOffice, CSV import and full undo/redo. The output includes dimensioned cutting plans with statistics and costs, PDF plans, part labels with QR codes, and CSV, SVG and PNG exports. There is also a full-screen workshop mode, offcut stock management and a command-line tool.

Website and user guide: (https://persei8.github.io/KutList/)

[![CI](https://github.com/persei8/KutList/actions/workflows/ci.yml/badge.svg)](https://github.com/persei8/KutList/actions/workflows/ci.yml)
[![License: GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-blue.svg)](LICENSE)

It also handles linear cutting of bars and battens, edge banding, pre-cutting of large sheets with
a hand saw, offcut stock and a workshop mode that guides you cut by cut.

![Cutting plan](docs/screenshots/main.png)

**Status:** version 0.1.2 is a development release. The user interface is in English and German.

## Installing

Release builds are attached to the [releases](https://github.com/persei8/KutList/releases):

- **Linux:** Flatpak bundle, install with `flatpak install --user KutList-*.flatpak`
  (needs the `org.kde.Platform` runtime from Flathub), or the AppImage: `chmod +x KutList-*.AppImage`
  and start it. `ARGV0=kutlist-cli ./KutList-*.AppImage` runs the command line tool.
- **Windows:** zip archive, unpack and start `bin/kutlist.exe`
- **macOS (Apple Silicon):** dmg; the app is not signed, so open it the first time with
  right-click → Open

Builds of the latest commit are available as artifacts of the
[CI runs](https://github.com/persei8/KutList/actions/workflows/ci.yml) (GitHub login needed).
To build from source, see [Building](#building).

## Getting started

1. Enter your parts on the **Parts** tab (or paste them from a spreadsheet, or import a CSV file
   from the menu).
2. Enter the sheets you have on **Stock Sheets** (with the edge trim, if needed), and bars or
   battens on **Bar Parts** and **Bar Stock**.
3. Set the saw kerf and goal in **Project Settings** (menu, Ctrl+,), then
   press **Optimize** (F5).
4. Export the plan as PDF (Ctrl+P), print labels, or take the plan to the saw in workshop mode
   (F11).

An example project is in [`docs/examples/base-cabinet.kutlist`](docs/examples/base-cabinet.kutlist).

| Bars and offcuts | Workshop mode |
| --- | --- |
| ![Bars](docs/screenshots/bars.png) | ![Workshop mode](docs/screenshots/work.png) |

## Features

- Parts, stock sheets and edge bands in spreadsheet-like tables; grain and edge banding
  are shown as small symbols in the parts table (click the grain symbol to switch between none,
  along length and along width; click the edge symbol to choose the band per side)
- Material as a plain name and an optional thickness per part and stock sheet (a part without
  thickness takes that of the sheets of its material); parts are only placed on sheets of the same
  material and thickness
  - typing starts editing, Enter moves down (and adds a row at the end), Tab moves right
  - copy and paste of cell ranges to and from LibreOffice Calc (tab separated)
  - duplicate, swap length and width, delete, and change a column for all selected rows
  - full undo and redo
- CSV import of parts and stock sheets with column assignment (headers in English and German and
  common CSV exports of other cut list programs are recognized)
- Guillotine cutting (every cut runs through the whole piece) with
  - saw kerf and edge trim per stock sheet (the same on all four edges)
  - grain direction of parts and sheets
  - materials by name (parts go only on sheets of the same material)
  - stock quantities, unlimited stock and sheet priorities (use offcuts first)
  - goal: least waste, fewest cuts, fewest fence changes or lowest cost; optional direction of the first cut
- Pre-cut for large sheets: pieces larger than the table saw limit are first divided with rough
  cuts (hand saw). A rough cut takes the hand saw kerf plus its inaccuracy on both sides
  (defaults: limit 1500 × 800 mm, kerf 2.5 mm, inaccuracy 3 mm, so 8.5 mm per rough cut). The cut
  list has two phases: rough cuts, then per panel (A, B, …) the clean-up and fine cuts.
- Limited rip fence (optional, default 800 mm): pieces wider than the fence opens are cut with the
  remaining piece against the fence, the outer edges are trimmed first as a narrow strip, and cuts
  that do not work either way are marked for the guide rail. Where a part depends on the exact
  width of the piece, the workshop mode asks for the measured width and calculates the fence setting
- Edge banding per part side (L1, L2 along the length, W1, W2 along the width)
  - each edge band type has a thickness, a pre-milling allowance (material the edge bander mills
    off the panel edge before gluing, added to the cut size) and an optional height
  - parts whose band is not at least the minimum overhang (project setting, default 2 mm in total)
    higher than the part thickness are marked in the parts table
  - optional subtraction of the band thickness (project setting, can be switched off per part):
    `cut length = length − (t(W1) − a(W1)) − (t(W2) − a(W2))`, width analogous with L1 and L2.
    Example: 600 × 400 with a 2 mm band and 1 mm allowance on both long sides is cut at 600 × 398.
- Cutting plan per sheet: dimensions along the part edges, overall sheet dimensions, grain lines,
  edge bands, offcut sizes, rough cuts and panels, optional cut order
- Statistics: sheets, usage, offcut area, number and length of cuts, rough cuts, fence settings,
  edge band length per type, cost (prices per stock sheet, per m for edge bands and per bar)
- Offcut stock management: offcuts above a configurable minimum size (sheets: length and width,
  bars: length) are marked green in the plan; "Take Offcuts into Stock" adds them as stock rows
  with priority −1 (used first) and can remove the used sheets and bars from the stock
- Linear (1D) cutting for bars, battens and beams: own parts and stock tables, saw kerf, end trim per bar,
  several stock lengths, materials, priorities, prices; bar diagrams in the result, PDF, CSV,
  labels and workshop mode (length stop per piece)
- Workshop mode (F11): full screen, one cut per step with fence setting and length in large type;
  Space for the next cut, Backspace for the previous one, Down and Up to jump between panels
- Export: PDF cutting plan (summary with parts list, pre-cut page, sheet pages, numbered cut lists),
  part labels on A4 (3 × 8, 70 × 37 mm, with edge diagram and optional QR code), CSV parts list
  with positions, SVG and PNG per sheet
- Command line tool: `kutlist-cli project.kutlist --pdf plan.pdf --labels labels.pdf --qr --csv parts.csv --svg sheet --png sheet`
  (exit code 2 if parts could not be placed; they are listed with the reason on standard error)
- English user interface with German translation
- Optimization runs in the background with progress and cancel; optional automatic re-run
- Project files in JSON (`.kutlist`) with a format version for later migrations

## How the optimizer works

The core library (`src/core`, Qt Core only) runs many fast constructive packing runs with a
guillotine packer after Jukka Jylänki, "A Thousand Ways to Pack the Bin": different part orders
(area, longest side, perimeter, length, width and seeded random orders), fit heuristics and split
rules. A local search then swaps parts in the order of the best run, and a genetic search combines
the orders of the best runs (order crossover with a random swap). Every run uses a fixed seed, so
results are reproducible and independent of the number of threads. The cut sequence follows from the guillotine tree.

## Building

Requirements: CMake 3.22, a C++20 compiler, Qt ≥ 6.7 (Core, Gui, Qml, Quick, QuickControls2,
Widgets, Concurrent, Svg, Test), KDE Frameworks ≥ 6.16 (Extra CMake Modules, Kirigami, KI18n,
KCoreAddons, KConfig, optional KCrash, KIconThemes and Prison for QR codes), Kirigami Addons and
gettext (for the translations).

On Arch Linux:

```sh
sudo pacman -S cmake ninja extra-cmake-modules qt6-declarative qt6-svg kirigami kirigami-addons \
    ki18n kconfig kcoreaddons kcrash kiconthemes prison gettext
```

On KDE neon or Fedora install the corresponding `-dev`/`-devel` packages.

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
ctest --test-dir build --output-on-failure
./build/bin/kutlist [project.kutlist]
```

The core library and its tests can be built without KDE Frameworks:

```sh
cmake -B build-core -DBUILD_APP=OFF && cmake --build build-core && ctest --test-dir build-core
```

### Windows and macOS

CI builds Windows with MSYS2 UCRT64 (KDE Frameworks from MSYS2 packages, deployed with
`windeployqt6`) and macOS with Homebrew Qt; KDE Frameworks are built from source there with
`ci/build-kf.sh <prefix>`. The packages are uploaded as workflow artifacts (`kutlist-windows`,
`kutlist-macos` with a `.dmg`). They are not signed. These jobs run only for release tags (`v*`) or when the workflow is started by hand (`workflow_dispatch`).

### Flatpak

```sh
flatpak-builder --user --install --force-clean build-flatpak packaging/io.github.persei8.KutList.json
flatpak run io.github.persei8.KutList
```

## Project layout

| Path | Content |
| --- | --- |
| `src/core/` | `kutlistcore` library: data model, units, JSON I/O, optimizer, CSV import |
| `src/render/` | `kutlistrender` library: plan renderer and exporters (PDF, labels, CSV, SVG, PNG) |
| `src/app/` | C++ adapters (controller, table models, sheet view) and the application |
| `src/cli/` | `kutlist-cli` command line tool |
| `po/` | Translations (`po/de/kutlist.po`) |
| `src/app/qml/` | Kirigami user interface |
| `tests/` | QtTest unit tests and reference projects |
| `packaging/` | Flatpak manifest |
| `ci/` | Helper scripts for CI (KDE Frameworks build for macOS) |
| `docs/` | Screenshots and example projects |

## Translations

Strings are extracted with `Messages.sh` (KDE convention). To update the German translation:

```sh
XGETTEXT="xgettext --from-code=UTF-8 -C --kde -ci18n -ki18n:1 -ki18nc:1c,2 -ki18np:1,2 -ki18ncp:1c,2,3" podir=/tmp bash Messages.sh
msgmerge -U po/de/kutlist.po /tmp/kutlist.pot
```

## Keyboard shortcuts

| Key | Action |
| --- | --- |
| F5 | Optimize |
| F11 | Workshop mode |
| Ctrl+, | Project settings |
| Space or Enter on a grain / edge symbol | Switch grain / edit edge banding |
| Ctrl+P | Export the cutting plan as PDF |
| Ctrl+Z / Ctrl+Shift+Z | Undo / redo |
| Ctrl+C / Ctrl+V | Copy / paste cells |
| Ctrl+D | Duplicate selected rows |
| Delete | Delete selected rows |
| F2 or typing | Edit the current cell |

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Changes are listed in [CHANGELOG.md](CHANGELOG.md).

## License

GPL-3.0-or-later. See [LICENSE](LICENSE). Build files are BSD-3-Clause, metadata CC0-1.0
([REUSE](https://reuse.software) compliant).
