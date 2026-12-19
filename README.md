# KutList

KutList is a cut list optimizer for sheet goods, built with Qt 6, KDE Frameworks 6 and Kirigami.
It distributes parts on stock sheets and creates cutting plans with little waste, offline and
without limits on the number of calculations.

**Status:** early development (milestones M1 to M4 of the plan: scaffold, core library, input UI,
result UI). PDF export, translations and the first Flatpak release are next.

## Features

- Parts, stock sheets, edge bands and materials in spreadsheet-like tables
  - typing starts editing, Enter moves down (and adds a row at the end), Tab moves right
  - copy and paste of cell ranges to and from LibreOffice Calc (tab separated)
  - duplicate, swap length and width, delete, and change a column for all selected rows
  - full undo and redo
- CSV import with column assignment (headers in English and German are recognized)
- Guillotine cutting (every cut runs through the whole piece) with
  - saw kerf and edge trim per sheet side
  - grain direction of parts and sheets
  - materials (parts go only on sheets of the same material)
  - stock quantities, unlimited stock and sheet priorities (use offcuts first)
  - goal: least waste or fewest cuts, optional direction of the first cut
- Edge banding per part side (L1, L2 along the length, W1, W2 along the width)
  - each edge band type has a thickness and a machining allowance
  - optional subtraction of the band thickness (project setting, can be switched off per part):
    `cut length = length − (t(W1) − a(W1)) − (t(W2) − a(W2))`, width analogous with L1 and L2.
    Example: 600 × 400 with a 2 mm band and 1 mm allowance on both long sides is cut at 600 × 398.
- Cutting plan per sheet with labels, offcut sizes, edge bands and optional cut order
- Statistics: sheets, usage, offcut area, number and length of cuts, edge band length per type
- Optimization runs in the background with progress and cancel; optional automatic re-run
- Project files in JSON (`.kutlist`) with a format version for later migrations

## How the optimizer works

The core library (`src/core`, Qt Core only) runs many fast constructive packing runs with a
guillotine packer after Jukka Jylänki, "A Thousand Ways to Pack the Bin": different part orders
(area, longest side, perimeter, length, width and seeded random orders), fit heuristics and split
rules. A local search then swaps parts in the order of the best run. Every run uses a fixed seed,
so results are reproducible. The cut sequence follows from the guillotine tree.

## Building

Requirements: CMake 3.22, a C++20 compiler, Qt ≥ 6.7 (Core, Gui, Qml, Quick, QuickControls2,
Widgets, Concurrent, Test), KDE Frameworks ≥ 6.16 (Extra CMake Modules, Kirigami, KI18n,
KCoreAddons, KConfig, optional KCrash and KIconThemes) and Kirigami Addons.

On Arch Linux:

```sh
sudo pacman -S cmake ninja extra-cmake-modules qt6-declarative kirigami kirigami-addons \
    ki18n kconfig kcoreaddons kcrash kiconthemes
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

### Flatpak

```sh
flatpak-builder --user --install --force-clean build-flatpak packaging/io.github.persei8.KutList.json
flatpak run io.github.persei8.KutList
```

## Project layout

| Path | Content |
| --- | --- |
| `src/core/` | `kutlistcore` library: data model, units, JSON I/O, optimizer, CSV import |
| `src/app/` | C++ adapters (controller, table models, plan renderer) and the application |
| `src/app/qml/` | Kirigami user interface |
| `tests/` | QtTest unit tests and reference projects |
| `packaging/` | Flatpak manifest |

## Keyboard shortcuts

| Key | Action |
| --- | --- |
| F5 | Optimize |
| Ctrl+Z / Ctrl+Shift+Z | Undo / redo |
| Ctrl+C / Ctrl+V | Copy / paste cells |
| Ctrl+D | Duplicate selected rows |
| Delete | Delete selected rows |
| F2 or typing | Edit the current cell |

## License

GPL-3.0-or-later. See [LICENSE](LICENSE). Build files are BSD-3-Clause, metadata CC0-1.0.
