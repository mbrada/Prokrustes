# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later

<#
.SYNOPSIS
Signs Windows programs with the project's code signing certificate.

.DESCRIPTION
Signs with signtool, SHA-256 and a time stamp, which keeps the signatures valid after the
certificate expires. The certificate, with its private key, is the one in the current user's
certificate store whose SHA-1 thumbprint $env:BB_SIGN_THUMBPRINT gives: the public half is
packaging/windows/BleedBuddy-code-signing.cer, made by scripts/make-signing-cert.sh.
scripts/windows-installer.ps1 calls it for the programs and the image plugins it builds, and
makensis for the uninstaller and the installer.

.EXAMPLE
$env:BB_SIGN_THUMBPRINT = 'F875B99D82809A1CD5AF54CE2C7F6EA302ED5B35'
scripts\sign-windows.ps1 build\installer\stage\bin\bleedbuddy.exe
#>
param(
    [Parameter(Mandatory, ValueFromRemainingArguments)]
    [string[]]$Files
)
$ErrorActionPreference = 'Stop'

$thumbprint = $env:BB_SIGN_THUMBPRINT
if (-not $thumbprint) { throw 'BB_SIGN_THUMBPRINT names no certificate to sign with.' }

# On PATH in a Visual Studio developer prompt, else the newest Windows SDK's.
$signtool = (Get-Command signtool -ErrorAction SilentlyContinue).Source
if (-not $signtool) {
    $signtool = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\signtool.exe" `
        -ErrorAction SilentlyContinue | Sort-Object FullName | Select-Object -Last 1 -ExpandProperty FullName
}
if (-not $signtool) { throw 'No signtool: install the Windows SDK.' }

# The next time stamp server when one does not answer.
$servers = 'http://timestamp.digicert.com', 'http://timestamp.sectigo.com', 'http://time.certum.pl'
foreach ($server in $servers) {
    & $signtool sign /sha1 $thumbprint /s My /fd SHA256 /tr $server /td SHA256 `
        /d BleedBuddy /du https://bleedbuddy.miloslavbrada.cz @Files
    if ($LASTEXITCODE -eq 0) { exit 0 }
    Write-Warning "Signing with the time stamp of $server failed, exit code $LASTEXITCODE."
}
throw "Cannot sign $($Files -join ', ')."
