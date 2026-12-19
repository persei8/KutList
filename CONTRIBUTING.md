# Contributing to KutList

Thank you for your interest in KutList. Bug reports, ideas, translations and code are welcome.

## Reporting bugs and requesting features

Use the [issue tracker](https://github.com/persei8/KutList/issues). For an optimizer or plan
problem, please attach the `.kutlist` project file (File → Save) and describe what you expected.

## Code

- C++20, Qt 6 and KDE Frameworks 6; the user interface is Kirigami (QML).
- `src/core` must only depend on Qt Core, so the optimizer stays testable and usable without a GUI.
- Lengths are stored as integers in 1/10 mm (`KutList::Length`); never use floating point for
  stored dimensions.
- Follow the existing code style (KDE Frameworks style, 4 spaces, `m_` for members).
- Code, comments, commit messages and user interface texts are in English. Wrap user-visible
  strings in `i18n()` / `i18nc()` with a context where the meaning is not obvious.
- Add or update a test in `tests/` for every change in `src/core` or `src/render`.
- Every new file starts with an SPDX header (`GPL-3.0-or-later` for code,
  `BSD-3-Clause` for build files, `CC0-1.0` for metadata). Check with `reuse lint`.

Build and test as described in the [README](README.md#building), then open a pull request
against `main`. CI must be green.

## Translations

Translations live in `po/<language>/kutlist.po`. See [README](README.md#translations) for how to
update the template. New languages are welcome: copy the template to `po/<language>/kutlist.po`
and translate it with any PO editor (e.g. Lokalize).

## Releasing (maintainers)

1. Update `CHANGELOG.md`, the version in `CMakeLists.txt` and the `<release>` entry in
   `src/app/io.github.persei8.KutList.metainfo.xml`.
2. Tag the commit: `git tag -a v0.1.0 -m "KutList 0.1.0" && git push origin v0.1.0`.
3. The release job of the CI workflow builds the Flatpak bundle, the Windows zip and the macOS
   dmg and attaches them to a GitHub release.

## License

By contributing you agree that your contribution is licensed under the license of the file you
change (GPL-3.0-or-later for code).
