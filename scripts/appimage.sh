#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Miloslav Brada
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds the Linux AppImage, BleedBuddy-<version>-x86_64.AppImage: a release build
# installed into an AppDir, with Qt and the other libraries it needs bundled by
# linuxdeploy and its Qt plugin (downloaded into build/appimage-tools on first use).
# An AppImage runs on systems with the same glibc as the one it was built on or a
# newer one, so CI builds it on the oldest Ubuntu it supports.
#
# Qt comes from qmake: $QMAKE, else $QT_ROOT_DIR/bin/qmake (as install-qt-action
# sets it), else qmake6 or qmake on PATH. Give it a Qt with the qtwayland, qtsvg,
# qtimageformats, qtpdf, qttools (with qtdeclarative) and qttranslations parts: Wayland
# sessions, whose window decorations need Qt SVG, TIFF and WebP pictures, PDF pages as
# pictures, and the translations; linuxdeploy's Qt plugin brings Qt's own when
# qttranslations is there.
# HEIC and AVIF pictures come from the plugins of KImageFormats, which
# packaging/kimageformats builds with vcpkg: vcpkg comes from $VCPKG_ROOT, else
# $VCPKG_INSTALLATION_ROOT (as GitHub's runners set it); it needs nasm.
# The version is the tag on HEAD without its "v", else <project version>-<commit>;
# $BB_VERSION overrides it.
#
# Usage: scripts/appimage.sh [output directory, default build/appimage]
set -euo pipefail

if [[ ${1-} == -h || ${1-} == --help ]]; then
    sed -n '4,22p' "$0" | sed 's/^# \{0,1\}//'
    exit 0
fi
die() { echo "appimage.sh: $*" >&2; exit 1; }

root=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-$root/build/appimage}
mkdir -p "$out"
out=$(cd "$out" && pwd)
build=$root/build/appimage-release
imageformats=$root/build/appimage-kimageformats
tools=$root/build/appimage-tools
appdir=$out/AppDir
app_id=cz.miloslavbrada.BleedBuddy

qmake=${QMAKE:-}
if [[ -z $qmake && -n ${QT_ROOT_DIR:-} ]]; then
    qmake=$QT_ROOT_DIR/bin/qmake
fi
if [[ -z $qmake ]]; then
    qmake=$(command -v qmake6 || command -v qmake || true)
fi
[[ -n $qmake && -x $qmake ]] || die "no qmake found; set QMAKE to the one of the Qt to bundle"
qt_prefix=$("$qmake" -query QT_INSTALL_PREFIX)
qt_plugins=$("$qmake" -query QT_INSTALL_PLUGINS)
echo "Qt $("$qmake" -query QT_VERSION) from $qt_prefix"
vcpkg_root=${VCPKG_ROOT:-${VCPKG_INSTALLATION_ROOT:-}}
vcpkg_toolchain=$vcpkg_root/scripts/buildsystems/vcpkg.cmake
[[ -n $vcpkg_root && -f $vcpkg_toolchain ]] ||
    die "no vcpkg for the HEIC and AVIF plugins; set VCPKG_ROOT"

version=${BB_VERSION:-}
if [[ -z $version ]]; then
    if tag=$(git -C "$root" describe --tags --exact-match --match 'v*' 2>/dev/null); then
        version=${tag#v}
    else
        version=$(sed -n 's/^    VERSION \([0-9.]*\)$/\1/p' "$root/CMakeLists.txt")
        version=$version-$(git -C "$root" rev-parse --short HEAD)
    fi
fi
echo "BleedBuddy $version"

# linuxdeploy and its Qt plugin, the continuous builds: the tagged releases are older
# than the Qt versions BleedBuddy builds with.
mkdir -p "$tools"
for tool in linuxdeploy linuxdeploy-plugin-qt; do
    file=$tools/$tool-x86_64.AppImage
    if [[ ! -x $file ]]; then
        curl -fsSL -o "$file.part" \
            "https://github.com/linuxdeploy/$tool/releases/download/continuous/$tool-x86_64.AppImage"
        chmod +x "$file.part"
        mv "$file.part" "$file"
    fi
done
# Without FUSE, as in containers, the tools unpack themselves instead of mounting.
export APPIMAGE_EXTRACT_AND_RUN=1
export PATH=$tools:$PATH

cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_PREFIX_PATH="$qt_prefix"
cmake --build "$build"
rm -rf "$appdir"
DESTDIR=$appdir cmake --install "$build"
# appimagetool reads AppStream metadata under its older name only.
ln -s "$app_id.metainfo.xml" "$appdir/usr/share/metainfo/$app_id.appdata.xml"

# HEIC and AVIF: the plugins of KImageFormats, next to Qt's own image plugins.
cmake -S "$root/packaging/kimageformats" -B "$imageformats" -G Ninja \
    -DCMAKE_PREFIX_PATH="$qt_prefix" -DCMAKE_TOOLCHAIN_FILE="$vcpkg_toolchain"
cmake --build "$imageformats"
mkdir -p "$appdir/usr/plugins/imageformats"
kimg_plugins=()
for plugin in kimg_heif kimg_avif; do
    cp "$imageformats/imageformats/$plugin.so" "$appdir/usr/plugins/imageformats/"
    kimg_plugins+=(--deploy-deps-only "$appdir/usr/plugins/imageformats/$plugin.so")
done

# Platform plugins besides xcb: Wayland, and offscreen, which bleedbuddy-cli uses
# so that it needs no display.
plugins=()
for plugin in "$qt_plugins"/platforms/libqwayland*.so "$qt_plugins"/platforms/libqoffscreen.so; do
    if [[ -e $plugin ]]; then
        plugins+=("$(basename "$plugin")")
    fi
done
EXTRA_PLATFORM_PLUGINS=$(IFS=';'; echo "${plugins[*]}")
export EXTRA_PLATFORM_PLUGINS
export QMAKE=$qmake
# The installed programs have no RPATH, so linuxdeploy finds Qt as the loader would:
# without this, a system Qt would come along in place of the one given.
LD_LIBRARY_PATH=$("$qmake" -query QT_INSTALL_LIBS)${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
export LD_LIBRARY_PATH
export LDAI_OUTPUT=$out/BleedBuddy-$version-x86_64.AppImage
export LINUXDEPLOY_OUTPUT_VERSION=$version

linuxdeploy-x86_64.AppImage --appdir "$appdir" \
    --executable "$appdir/usr/bin/bleedbuddy" \
    --executable "$appdir/usr/bin/bleedbuddy-cli" \
    --desktop-file "$appdir/usr/share/applications/$app_id.desktop" \
    --custom-apprun "$root/packaging/linux/AppRun" \
    "${kimg_plugins[@]}" \
    --plugin qt
# The AppImage's own icon, which file managers draw as its thumbnail, at 256 px:
# linuxdeploy takes the SVG, which must not be, or the 64 px one.
ln -sf "usr/share/icons/hicolor/256x256/apps/$app_id.png" "$appdir/$app_id.png"
linuxdeploy-x86_64.AppImage --appdir "$appdir" --output appimage
echo "$LDAI_OUTPUT"
