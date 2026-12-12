#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# Catches before a push what the usual local build misses and CI does not:
#
#   qt68      builds and tests with Qt 6.8, the oldest supported version, which lacks
#             API that newer Qt has. Installed with aqtinstall (via uvx) when missing.
#   sanitize  builds and tests with the system Qt under AddressSanitizer, UBSan and
#             libstdc++ assertions: MSVC Debug aborts on undefined behaviour that a
#             plain GCC build lets pass.
#
# Both treat warnings as errors and run the tests under the C.UTF-8 locale, as CI does.
#
#   scripts/check.sh [qt68] [sanitize]      with no argument, both
#
# BB_QT68_DIR names a Qt 6.8 install to use (default ~/Qt/6.8.3/gcc_64).
# Builds go to build/check-<name> and are reused by later runs.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
qt68_version=6.8.3
qt68_dir="${BB_QT68_DIR:-$HOME/Qt/$qt68_version/gcc_64}"

export LC_ALL=C.UTF-8

usage() {
    sed -n '/^# Catches/,/^# Builds go/s/^# \{0,1\}//p' "${BASH_SOURCE[0]}"
}

# configure_build_test <name> <cmake arguments...>
configure_build_test() {
    local name=$1
    shift
    local dir="$root/build/check-$name"
    echo "==> $name: $dir"
    cmake -S "$root" -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Debug \
        -DCMAKE_COMPILE_WARNING_AS_ERROR=ON "$@"
    cmake --build "$dir"
    ctest --test-dir "$dir" --output-on-failure --parallel "$(nproc)"
}

ensure_qt68() {
    [[ -f "$qt68_dir/lib/cmake/Qt6Svg/Qt6SvgConfig.cmake" &&
       -f "$qt68_dir/lib/cmake/Qt6Pdf/Qt6PdfConfig.cmake" &&
       -f "$qt68_dir/lib/cmake/Qt6LinguistTools/Qt6LinguistToolsConfig.cmake" ]] && return
    if [[ -n "${BB_QT68_DIR:-}" ]]; then
        echo "error: no Qt with Qt SVG, Qt PDF and Qt Linguist in BB_QT68_DIR=$BB_QT68_DIR" >&2
        exit 1
    fi
    if ! command -v uvx > /dev/null; then
        echo "error: Qt $qt68_version is not in $qt68_dir and uvx is missing to install it;" >&2
        echo "       install uv, or point BB_QT68_DIR at a Qt 6.8 for gcc_64" >&2
        exit 1
    fi
    echo "==> installing Qt $qt68_version into $HOME/Qt"
    # qtbase holds every module BleedBuddy uses but Qt SVG, which draws the icons of the
    # actions and SVG pictures, and Qt PDF, which renders PDF pages; qttools has lrelease
    # for the translations, which needs qtdeclarative, and qttranslations Qt's own. The
    # rest of Qt would add over 1 GB.
    # aqt writes aqtinstall.log where it runs: next to Qt, not into the source tree.
    mkdir -p "$HOME/Qt"
    (cd "$HOME/Qt" && uvx --from aqtinstall aqt install-qt linux desktop "$qt68_version" \
        linux_gcc_64 --archives qtbase icu qtsvg qttools qtdeclarative qttranslations \
        --modules qtpdf --outputdir "$HOME/Qt")
}

check_qt68() {
    ensure_qt68
    # Qt6_DIR as well as the prefix, so the system Qt cannot stand in for it.
    configure_build_test qt68 "-DCMAKE_PREFIX_PATH=$qt68_dir" "-DQt6_DIR=$qt68_dir/lib/cmake/Qt6"
}

check_sanitize() {
    local flags="-fsanitize=address,undefined -fno-sanitize-recover=undefined"
    # The system Qt is not instrumented and leaks on exit by design: report no leaks.
    ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 \
        configure_build_test sanitize \
        "-DCMAKE_CXX_FLAGS=-D_GLIBCXX_ASSERTIONS $flags" \
        "-DCMAKE_EXE_LINKER_FLAGS=$flags" "-DCMAKE_SHARED_LINKER_FLAGS=$flags"
}

checks=("$@")
[[ ${#checks[@]} -gt 0 ]] || checks=(qt68 sanitize)
for check in "${checks[@]}"; do
    case "$check" in
        qt68 | sanitize) ;;
        -h | --help) usage; exit 0 ;;
        *) usage >&2; exit 2 ;;
    esac
done

for check in "${checks[@]}"; do
    "check_$check"
done
echo "==> all checks passed: ${checks[*]}"
