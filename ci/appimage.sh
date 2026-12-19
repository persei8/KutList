#!/usr/bin/env bash
# SPDX-License-Identifier: CC0-1.0
# SPDX-FileCopyrightText: 2026 KutList contributors
# Packs an installed KutList build into an AppImage with linuxdeploy and its
# Qt plugin. Used by the AppImage CI job.
# Usage: ci/appimage.sh <build dir> <KF prefix> <version>
# The build must be configured with CMAKE_INSTALL_PREFIX=/usr.
# Environment: QMAKE (qmake of the Qt to bundle), TOOLS (cache dir for linuxdeploy)
set -euo pipefail
BUILD=$(realpath "$1")
KF=$(realpath "$2")
VERSION=$3
TOOLS=${TOOLS:-$PWD/appimage-tools}
APPDIR=$PWD/AppDir
ARCH=x86_64

mkdir -p "$TOOLS"
for tool in linuxdeploy linuxdeploy-plugin-qt; do
    file="$TOOLS/$tool-$ARCH.AppImage"
    if [ ! -x "$file" ]; then
        repo=$tool
        curl -fsSL -o "$file" "https://github.com/linuxdeploy/$repo/releases/download/continuous/$tool-$ARCH.AppImage"
        chmod +x "$file"
    fi
done
export PATH=$TOOLS:$PATH
# No FUSE on CI runners and in containers.
export APPIMAGE_EXTRACT_AND_RUN=1
QT_PLUGINS=$("$QMAKE" -query QT_INSTALL_PLUGINS)

rm -rf "$APPDIR"
DESTDIR="$APPDIR" cmake --install "$BUILD"

# KDE Frameworks: libraries, QML modules and translations from the KF prefix.
mkdir -p "$APPDIR/usr/qml/org/kde" "$APPDIR/usr/share/locale"
KF_QML=$(find "$KF" -maxdepth 6 -type d -path "*/qml/org/kde" | head -1)
if [ -z "$KF_QML" ]; then
    echo "No QML modules found in $KF" >&2
    exit 1
fi
cp -a "$KF_QML/." "$APPDIR/usr/qml/org/kde/"
# Only the catalogs of the frameworks, not those of other software in the prefix.
for mo in "$KF"/share/locale/*/LC_MESSAGES/{ki18n6,kirigami6,kirigami-addons6,kcoreaddons6,kconfig6,kiconthemes6,kwidgetsaddons6,kcolorscheme6,prison6}.mo "$KF"/share/locale/*/LC_MESSAGES/*6_qt.qm; do
    [ -f "$mo" ] || continue
    dir="$APPDIR/usr/share/locale/${mo#"$KF"/share/locale/}"
    mkdir -p "$(dirname "$dir")"
    cp "$mo" "$dir"
done

# AppRun: find translations and data in the AppImage, then start KutList.
# KUTLIST_RUN=cli starts the command line tool instead.
cat > "$PWD/AppRun" <<'EOF'
#!/bin/sh
HERE=$(dirname "$(readlink -f "$0")")
export XDG_DATA_DIRS="$HERE/usr/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
export QML_IMPORT_PATH="$HERE/usr/qml"
case "$(basename "${ARGV0:-$0}")" in
    kutlist-cli*) exec "$HERE/usr/bin/kutlist-cli" "$@" ;;
esac
exec "$HERE/usr/bin/kutlist" "$@"
EOF
chmod +x "$PWD/AppRun"

export QML_SOURCES_PATHS=$PWD/src/app/qml
export QML_MODULES_PATHS=$APPDIR/usr/qml
export EXTRA_QT_MODULES="svg;waylandclient"
# Wayland platform plugins: their names differ between Qt versions.
wayland=()
for p in libqwayland.so libqwayland-generic.so libqwayland-egl.so; do
    [ -f "$QT_PLUGINS/platforms/$p" ] && wayland+=("$p")
done
EXTRA_PLATFORM_PLUGINS=$(IFS=';'; echo "${wayland[*]}")
export EXTRA_PLATFORM_PLUGINS
export LD_LIBRARY_PATH="$KF/lib:$KF/lib64:$KF/lib/x86_64-linux-gnu:$("$QMAKE" -query QT_INSTALL_LIBS):${LD_LIBRARY_PATH:-}"
export LDAI_OUTPUT="KutList-$VERSION-$ARCH.AppImage"
export LINUXDEPLOY_OUTPUT_VERSION=$VERSION

# Wayland buffer integrations (wayland-egl etc.): the Qt plugin of linuxdeploy
# leaves them out, without them Qt Quick cannot create an OpenGL context on Wayland.
for dir in wayland-graphics-integration-client wayland-decoration-client wayland-shell-integration; do
    if [ -d "$QT_PLUGINS/$dir" ]; then
        mkdir -p "$APPDIR/usr/plugins/$dir"
        cp -a "$QT_PLUGINS/$dir/." "$APPDIR/usr/plugins/$dir/"
    fi
done

qml_plugins=()
while IFS= read -r -d '' so; do
    qml_plugins+=(--deploy-deps-only "$so")
done < <(find "$APPDIR/usr/qml" "$APPDIR/usr/plugins" -name '*.so' -print0)

linuxdeploy-$ARCH.AppImage --appdir "$APPDIR" \
    --executable "$APPDIR/usr/bin/kutlist" \
    --executable "$APPDIR/usr/bin/kutlist-cli" \
    --desktop-file "$APPDIR/usr/share/applications/io.github.persei8.KutList.desktop" \
    --icon-file "$APPDIR/usr/share/icons/hicolor/scalable/apps/io.github.persei8.KutList.svg" \
    --custom-apprun "$PWD/AppRun" \
    "${qml_plugins[@]}" \
    --plugin qt --output appimage
ls -la "$LDAI_OUTPUT"
