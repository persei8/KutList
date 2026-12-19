#! /usr/bin/env bash
# SPDX-License-Identifier: CC0-1.0
# SPDX-FileCopyrightText: 2026 KutList contributors
# Extracts translatable strings into kutlist.pot (KDE convention).
$XGETTEXT $(find src -name '*.cpp' -o -name '*.h' -o -name '*.qml') -o $podir/kutlist.pot
