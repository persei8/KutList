#!/usr/bin/env bash
# SPDX-License-Identifier: CC0-1.0
# SPDX-FileCopyrightText: 2026 KutList contributors
# Builds the KDE Frameworks KutList needs from the KDE GitHub mirrors into a
# prefix. Used by the macOS and AppImage CI jobs, where no fitting KF6 packages exist.
# Usage: ci/build-kf.sh <prefix>
set -euo pipefail
PREFIX=$1
KF_VERSION=${KF_VERSION:-6.33.0}
ADDONS_VERSION=${ADDONS_VERSION:-1.16.2}
SRC=${SRC:-$PWD/kf-src}
mkdir -p "$SRC"

FLAGS=(
    -G Ninja -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_INSTALL_PREFIX="$PREFIX" -DCMAKE_PREFIX_PATH="$PREFIX;${CMAKE_PREFIX_PATH:-}"
    -DBUILD_TESTING=OFF -DBUILD_QCH=OFF -DBUILD_PYTHON_BINDINGS=OFF
    -DWITH_X11=OFF -DWITH_WAYLAND=OFF -DKWINDOWSYSTEM_X11=OFF -DKWINDOWSYSTEM_WAYLAND=OFF
    -DUSE_DBUS=OFF -DKCONFIG_USE_DBUS=OFF
    # Breeze icons compiled into a library that KIconThemes links: the app has
    # its icons wherever it runs (AppImage, macOS).
    -DUSE_BreezeIcons=ON -DWITH_ICON_GENERATION=OFF -DSKIP_INSTALL_ICONS=ON
    -DWITH_DMTX=OFF -DWITH_ZXING=OFF -DWITH_MULTIMEDIA=OFF -DWITH_QUICK=OFF
)

build() {
    local name=$1 tag=$2
    echo "::group::$name $tag"
    if [ ! -d "$SRC/$name" ]; then
        git clone --quiet --depth 1 --branch "$tag" "https://github.com/KDE/$name.git" "$SRC/$name"
    fi
    cmake -S "$SRC/$name" -B "$SRC/build-$name" "${FLAGS[@]}"
    cmake --build "$SRC/build-$name"
    cmake --install "$SRC/build-$name"
    echo "::endgroup::"
}

for fw in extra-cmake-modules kcoreaddons ki18n kconfig kguiaddons kcolorscheme karchive \
          kwidgetsaddons kwindowsystem kcrash breeze-icons kiconthemes kirigami prison; do
    build "$fw" "v$KF_VERSION"
done
if [ "$(uname -s)" = Linux ]; then
    # Kirigami Addons needs global shortcuts on Linux (AppImage job).
    build kglobalaccel "v$KF_VERSION"
fi
build kirigami-addons "v$ADDONS_VERSION"
