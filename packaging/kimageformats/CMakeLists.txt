# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

# The HEIF and AVIF plugins of KDE's KImageFormats (LGPL-2.1-or-later) for the packages,
# so that Qt reads HEIC photos from phones and AVIF pictures: kimg_heif and kimg_avif,
# built against the Qt that is packaged and copied into <build>/imageformats, from where
# scripts/appimage.sh and scripts/windows-installer.ps1 put them next to Qt's own.
#
# Configure it with the Qt to build against in CMAKE_PREFIX_PATH and vcpkg's toolchain
# file: vcpkg builds libheif with only the libde265 decoder (LGPL-3.0) and libavif with
# dav1d (BSD), as vcpkg.json here says, static and release only, so that each plugin is
# a single file that needs nothing but Qt. Extra CMake Modules and KImageFormats come
# from download.kde.org, checked against the hashes below.
#
#   cmake -S packaging/kimageformats -B build/kimageformats -G Ninja \
#       -DCMAKE_PREFIX_PATH=<Qt prefix> \
#       -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
#   cmake --build build/kimageformats
#
# Without vcpkg it builds against the system's libheif and libavif, linked dynamically:
# good for trying, not for a package, which would lack them.
cmake_minimum_required(VERSION 3.30)

# The host triplet named too, so that the tools vcpkg builds for it can be found below.
if(CMAKE_HOST_WIN32)
    set(VCPKG_HOST_TRIPLET x64-windows CACHE STRING "")
    set(VCPKG_TARGET_TRIPLET x64-windows-static-md-release CACHE STRING "")
else()
    set(VCPKG_HOST_TRIPLET x64-linux CACHE STRING "")
    set(VCPKG_TARGET_TRIPLET x64-linux-release CACHE STRING "")
endif()

project(ProkrustesImageFormats LANGUAGES C CXX)

include(ExternalProject)

set(KF_VERSION 6.33.0)
set(KF_URL https://download.kde.org/stable/frameworks/6.33)
set(ECM_SHA256 fac715dbed88a9faa8ca0c43d7c2fc83d748707a5038178c472ed469cef6fd12)
set(KIMAGEFORMATS_SHA256 e6d25e98bf638b709671d1668daf117b6217ea653147f863954edef1f93a1f03)

set(stage ${CMAKE_BINARY_DIR}/stage)
set(output ${CMAKE_BINARY_DIR}/imageformats)

# The prefix path as given, before the vcpkg toolchain adds to it; ExternalProject
# separates its lists with "|".
string(REPLACE ";" "|" prefix_path "$CACHE{CMAKE_PREFIX_PATH}")
# Release builds whatever this one is: the libraries are (MSVC's runtime has to match), and
# MSVC would otherwise default to Debug.
set(common_args
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_INSTALL_PREFIX=${stage}
    -DBUILD_TESTING=OFF
)
if(CMAKE_TOOLCHAIN_FILE)
    # The libraries vcpkg installed for this project, without a manifest of its own.
    list(APPEND common_args
        -DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}
        -DVCPKG_TARGET_TRIPLET=${VCPKG_TARGET_TRIPLET}
        -DVCPKG_INSTALLED_DIR=${VCPKG_INSTALLED_DIR}
        -DVCPKG_MANIFEST_MODE=OFF
    )
endif()

ExternalProject_Add(ecm
    URL ${KF_URL}/extra-cmake-modules-${KF_VERSION}.tar.xz
    URL_HASH SHA256=${ECM_SHA256}
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    CMAKE_ARGS ${common_args} -DBUILD_DOC=OFF
)

# pkg-config finds libheif, with what a static libheif needs besides itself (libde265):
# vcpkg's pkgconf, as Windows has none.
set(pkg_config_args -DPKG_CONFIG_ARGN=--static)
if(CMAKE_TOOLCHAIN_FILE)
    find_program(PKGCONF_EXECUTABLE pkgconf
        PATHS ${VCPKG_INSTALLED_DIR}/${VCPKG_HOST_TRIPLET}/tools/pkgconf NO_DEFAULT_PATH REQUIRED)
    list(APPEND pkg_config_args -DPKG_CONFIG_EXECUTABLE=${PKGCONF_EXECUTABLE})
endif()

set(plugins kimg_heif kimg_avif)
set(plugin_files)
foreach(plugin IN LISTS plugins)
    list(APPEND plugin_files <BINARY_DIR>/bin/imageformats/${plugin}${CMAKE_SHARED_MODULE_SUFFIX})
endforeach()

# Only the two plugins, with every other format and optional dependency left out. They
# are taken from the build tree, so without the run path of a build: they find Qt as the
# program loaded it.
ExternalProject_Add(kimageformats
    URL ${KF_URL}/kimageformats-${KF_VERSION}.tar.xz
    URL_HASH SHA256=${KIMAGEFORMATS_SHA256}
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    DEPENDS ecm
    LIST_SEPARATOR |
    CMAKE_ARGS ${common_args} ${pkg_config_args}
        -DCMAKE_PREFIX_PATH=${prefix_path}
        -DECM_DIR=${stage}/share/ECM/cmake
        -DCMAKE_SKIP_RPATH=ON
        -DKIMAGEFORMATS_HEIF=ON
        -DKIMAGEFORMATS_DDS=OFF
        -DKIMAGEFORMATS_JXL=OFF
        -DKIMAGEFORMATS_JP2=OFF
        -DKIMAGEFORMATS_ENABLE_JXR=OFF
        -DCMAKE_DISABLE_FIND_PACKAGE_KF6Archive=ON
        -DCMAKE_DISABLE_FIND_PACKAGE_OpenEXR=ON
        -DCMAKE_DISABLE_FIND_PACKAGE_LibRaw=ON
        -DCMAKE_DISABLE_FIND_PACKAGE_Qt6PrintSupport=ON
    BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --target ${plugins}
    INSTALL_COMMAND ${CMAKE_COMMAND} -E make_directory ${output}
        COMMAND ${CMAKE_COMMAND} -E copy ${plugin_files} ${output}
)
