# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

<#
.SYNOPSIS
Builds the Windows installer, Prokrustes-<version>-x64-setup.exe.

.DESCRIPTION
A release build installed into a staging folder together with the MSVC runtime, Qt
deployed next to the programs by windeployqt, and NSIS packing it all with
packaging/windows/prokrustes.nsi, plus the list of files its uninstaller removes.

Run it from a Visual Studio x64 developer prompt. Qt comes from $env:QT_ROOT_DIR (as
install-qt-action sets it) or the qmake on PATH; give it a Qt with qtimageformats, for
TIFF and WebP pictures, and qtpdf, for PDF pages as pictures. makensis comes from PATH or
the folder NSIS installs into.
lcms2, qpdf, libpng and libtiff come from vcpkg: set CMAKE_TOOLCHAIN_FILE to vcpkg's
toolchain file.
vcpkg also builds libheif and libavif for the plugins of KImageFormats that read HEIC
and AVIF pictures (packaging/kimageformats).
The translations need Qt's qttools and qttranslations parts.

The version is the tag on HEAD without its "v", else <project version>-<commit>;
$env:PK_VERSION overrides it.

When $env:PK_SIGN_THUMBPRINT names the code signing certificate in the current user's
certificate store, scripts/sign-windows.ps1 signs both programs, the image plugins built
here, the uninstaller and the installer with it.

.PARAMETER Output
Folder for the installer, build\installer by default.

.PARAMETER CMakeArgs
More arguments for configuring, such as '-DVCPKG_TARGET_TRIPLET=x64-windows-static-md'.

.EXAMPLE
scripts\windows-installer.ps1 -CMakeArgs '-DVCPKG_TARGET_TRIPLET=x64-windows-static-md'
#>
param(
    [string]$Output = '',
    [string[]]$CMakeArgs = @()
)
$ErrorActionPreference = 'Stop'

# Runs a program and stops when it fails.
function Invoke-Checked {
    $program, $arguments = $args
    & $program @arguments
    if ($LASTEXITCODE -ne 0) { throw "$program failed with exit code $LASTEXITCODE" }
}

# Runs a program for its output, stderr included, as text; Windows PowerShell would stop
# at the first line on stderr. $LASTEXITCODE tells how it ended.
function Get-Output {
    $ErrorActionPreference = 'Continue'
    $program, $arguments = $args
    & $program @arguments 2>&1 | ForEach-Object { "$_" }
}

$root = Split-Path -Parent $PSScriptRoot
if (-not $Output) { $Output = Join-Path $root 'build\installer' }
New-Item -ItemType Directory -Force $Output | Out-Null
$Output = (Resolve-Path $Output).Path
$build = Join-Path $root 'build\installer-release'
$imageFormats = Join-Path $root 'build\installer-kimageformats'
$stage = Join-Path $Output 'stage'

if (-not $env:CMAKE_TOOLCHAIN_FILE) {
    throw "No vcpkg: set CMAKE_TOOLCHAIN_FILE to vcpkg's toolchain file."
}

$qmake = if ($env:QT_ROOT_DIR) { Join-Path $env:QT_ROOT_DIR 'bin\qmake.exe' }
         else { (Get-Command qmake -ErrorAction SilentlyContinue).Source }
if (-not $qmake -or -not (Test-Path $qmake)) {
    throw "No qmake: set QT_ROOT_DIR or put Qt's bin folder on PATH."
}
$qtPrefix = & $qmake -query QT_INSTALL_PREFIX
$windeployqt = Join-Path (& $qmake -query QT_INSTALL_BINS) 'windeployqt.exe'
Write-Output "Qt $(& $qmake -query QT_VERSION) from $qtPrefix"

$makensis = (Get-Command makensis -ErrorAction SilentlyContinue).Source
if (-not $makensis) {
    $makensis = @(${env:ProgramFiles(x86)}, $env:ProgramFiles) |
        ForEach-Object { Join-Path $_ 'NSIS\makensis.exe' } |
        Where-Object { Test-Path $_ } | Select-Object -First 1
}
if (-not $makensis) { throw 'No makensis: install NSIS from https://nsis.sourceforge.io.' }

$projectVersion = (Select-String -Path (Join-Path $root 'CMakeLists.txt') `
    -Pattern '^\s+VERSION (\d+\.\d+\.\d+)$').Matches[0].Groups[1].Value
$version = $env:PK_VERSION
if (-not $version) {
    $tag = Get-Output git -C $root describe --tags --exact-match --match 'v*'
    if ($LASTEXITCODE -eq 0 -and $tag) {
        $version = $tag.Substring(1)
    } else {
        $version = "$projectVersion-$(git -C $root rev-parse --short HEAD)"
    }
}
Write-Output "Prokrustes $version"

Invoke-Checked cmake -S $root -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release `
    -DBUILD_TESTING=OFF "-DCMAKE_PREFIX_PATH=$qtPrefix" @CMakeArgs
Invoke-Checked cmake --build $build
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
Invoke-Checked cmake --install $build --prefix $stage
$bin = Join-Path $stage 'bin'

# Qt next to the programs, with its own translations in the languages Prokrustes speaks.
# Left out: the software OpenGL it never draws with, the shader compilers Windows has, and
# the Visual C++ Redistributable, as CMake installs its DLLs.
$options = @('--release', '--translations', 'cs,pl,sk', '--no-opengl-sw',
             '--no-system-d3d-compiler', '--no-compiler-runtime')
if ((Get-Output $windeployqt --help) -match '--no-system-dxc-compiler') {
    $options += '--no-system-dxc-compiler'
}
Invoke-Checked $windeployqt @options (Join-Path $bin 'prokrustes.exe') `
    (Join-Path $bin 'prokrustes-cli.exe')
# prokrustes-cli draws without a display, on the offscreen platform windeployqt leaves out.
Copy-Item (Join-Path (& $qmake -query QT_INSTALL_PLUGINS) 'platforms\qoffscreen.dll') `
    (Join-Path $bin 'platforms')

# HEIC and AVIF: the plugins of KImageFormats, next to Qt's own image plugins.
Invoke-Checked cmake -S (Join-Path $root 'packaging\kimageformats') -B $imageFormats -G Ninja `
    "-DCMAKE_PREFIX_PATH=$qtPrefix" "-DCMAKE_TOOLCHAIN_FILE=$env:CMAKE_TOOLCHAIN_FILE"
Invoke-Checked cmake --build $imageFormats
$plugins = @('kimg_heif.dll', 'kimg_avif.dll') |
    ForEach-Object { Join-Path $bin "imageformats\$_" }
foreach ($plugin in $plugins) {
    Copy-Item (Join-Path $imageFormats "imageformats\$(Split-Path -Leaf $plugin)") $plugin
}

$sign = @()
if ($env:PK_SIGN_THUMBPRINT) {
    Invoke-Checked powershell -NoProfile -ExecutionPolicy Bypass `
        -File (Join-Path $PSScriptRoot 'sign-windows.ps1') `
        (Join-Path $bin 'prokrustes.exe') (Join-Path $bin 'prokrustes-cli.exe') @plugins
    $sign = @('/DSIGN') # the uninstaller and the installer, by makensis
}

# What the uninstaller removes: every file installed, then the folders, deepest first.
$files = Get-ChildItem -Recurse -File $bin | ForEach-Object { $_.FullName.Substring($bin.Length + 1) }
$folders = Get-ChildItem -Recurse -Directory $bin |
    ForEach-Object { $_.FullName.Substring($bin.Length + 1) } |
    Sort-Object -Property Length -Descending
$list = Join-Path $Output 'uninstall-files.nsh'
$lines = @('; Written by scripts/windows-installer.ps1: what the uninstaller removes.') +
    @($files | ForEach-Object { "Delete `"`$INSTDIR\$_`"" }) +
    @($folders | ForEach-Object { "RMDir `"`$INSTDIR\$_`"" })
[System.IO.File]::WriteAllLines($list, [string[]]$lines, [System.Text.UTF8Encoding]::new($true))

$setup = Join-Path $Output "Prokrustes-$version-x64-setup.exe"
Invoke-Checked $makensis /V3 "/DVERSION=$version" "/DPRODUCT_VERSION=$projectVersion" `
    "/DSTAGE=$bin" "/DUNINSTALL_LIST=$list" "/DOUTFILE=$setup" @sign `
    (Join-Path $root 'packaging\windows\prokrustes.nsi')
Write-Output $setup
