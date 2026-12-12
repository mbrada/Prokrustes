; SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
; SPDX-License-Identifier: GPL-3.0-or-later
;
; The Windows installer, built by scripts/windows-installer.ps1, which calls
;   makensis /DVERSION=<shown version> /DPRODUCT_VERSION=<x.y.z> /DSTAGE=<programs and Qt>
;            /DUNINSTALL_LIST=<Delete and RMDir lines> /DOUTFILE=<setup.exe> [/DSIGN] bleedbuddy.nsi
; It speaks the languages BleedBuddy does: English, Czech, Polish and Slovak.
; It installs for all users into Program Files, with a Start menu entry, an optional desktop
; shortcut and the .bbjob job file type, and adds BleedBuddy to "Open with" for pictures.
; The uninstaller removes only what the installer put there: UNINSTALL_LIST names the files.
; Saved as UTF-8 with a byte order mark, which NSIS needs for the texts with diacritics.

Unicode true
ManifestDPIAware true
SetCompressor /SOLID lzma

!include MUI2.nsh
!include LogicLib.nsh
!include WinVer.nsh
!include x64.nsh
!include FileFunc.nsh

!ifndef VERSION | PRODUCT_VERSION | STAGE | UNINSTALL_LIST | OUTFILE
  !error "Build it with scripts/windows-installer.ps1, which defines these."
!endif

!define APP "BleedBuddy"
!define EXE "bleedbuddy.exe"
!define PUBLISHER "Miloslav Brada"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP}"
!define APP_PATH_KEY "Software\Microsoft\Windows\CurrentVersion\App Paths\${EXE}"
!define JOB_TYPE "BleedBuddy.Job"
!define ROOT "${__FILEDIR__}\..\.."

; With SIGN, scripts/sign-windows.ps1 signs the uninstaller before it is packed and the
; installer once written, with the certificate $BB_SIGN_THUMBPRINT names; %1 is the file.
!ifdef SIGN
  !define SIGN_COMMAND 'powershell -NoProfile -ExecutionPolicy Bypass -File "${ROOT}\scripts\sign-windows.ps1" "%1"'
  !uninstfinalize '${SIGN_COMMAND}' = 0
  !finalize '${SIGN_COMMAND}' = 0
!endif

Name "${APP}"
OutFile "${OUTFILE}"
InstallDir "$PROGRAMFILES64\${APP}"
InstallDirRegKey HKLM "${UNINSTALL_KEY}" "InstallLocation"
RequestExecutionLevel admin
BrandingText "${APP} ${VERSION}"

VIProductVersion "${PRODUCT_VERSION}.0"
VIFileVersion "${PRODUCT_VERSION}.0"
VIAddVersionKey /LANG=0 "ProductName" "${APP}"
VIAddVersionKey /LANG=0 "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=0 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=0 "FileDescription" "${APP} Setup"
VIAddVersionKey /LANG=0 "CompanyName" "${PUBLISHER}"
VIAddVersionKey /LANG=0 "LegalCopyright" "Copyright (C) 2026 ${PUBLISHER}, GPL-3.0-or-later"

!define MUI_ICON "${ROOT}\src\app\icons\bleedbuddy.ico"
!define MUI_UNICON "${ROOT}\src\app\icons\bleedbuddy.ico"
!define MUI_ABORTWARNING
!define MUI_COMPONENTSPAGE_NODESC

; The GPL asks for no acceptance, so the licence page only informs.
!define MUI_LICENSEPAGE_TEXT_BOTTOM "$(LicenseNote)"
!define MUI_LICENSEPAGE_BUTTON "$(^NextBtn)"

; Through Explorer, so that BleedBuddy does not run with the installer's administrator rights.
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_FUNCTION RunBleedBuddy

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${ROOT}\LICENSE"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

; The first is the fallback for systems in other languages.
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Czech"
!insertmacro MUI_LANGUAGE "Polish"
!insertmacro MUI_LANGUAGE "Slovak"

LangString LicenseNote ${LANG_ENGLISH} "BleedBuddy is free software: you may use it for any purpose, and share and change it under these terms."
LangString LicenseNote ${LANG_CZECH} "BleedBuddy je svobodný software: smíte ho používat k čemukoli a za těchto podmínek šířit a upravovat."
LangString LicenseNote ${LANG_POLISH} "BleedBuddy jest wolnym oprogramowaniem: możesz go używać w dowolnym celu oraz rozpowszechniać i zmieniać na tych warunkach."
LangString LicenseNote ${LANG_SLOVAK} "BleedBuddy je slobodný softvér: môžete ho používať na akýkoľvek účel a za týchto podmienok šíriť a upravovať."
LangString DesktopSection ${LANG_ENGLISH} "Desktop shortcut"
LangString DesktopSection ${LANG_CZECH} "Zástupce na ploše"
LangString DesktopSection ${LANG_POLISH} "Skrót na pulpicie"
LangString DesktopSection ${LANG_SLOVAK} "Odkaz na pracovnej ploche"
LangString JobsSection ${LANG_ENGLISH} "Open job files (.bbjob)"
LangString JobsSection ${LANG_CZECH} "Otevírat soubory úloh (.bbjob)"
LangString JobsSection ${LANG_POLISH} "Otwieraj pliki zadań (.bbjob)"
LangString JobsSection ${LANG_SLOVAK} "Otvárať súbory úloh (.bbjob)"
LangString JobType ${LANG_ENGLISH} "BleedBuddy job"
LangString JobType ${LANG_CZECH} "Úloha BleedBuddy"
LangString JobType ${LANG_POLISH} "Zadanie BleedBuddy"
LangString JobType ${LANG_SLOVAK} "Úloha BleedBuddy"
LangString NeedsWindows10 ${LANG_ENGLISH} "BleedBuddy needs 64-bit Windows 10 or newer."
LangString NeedsWindows10 ${LANG_CZECH} "BleedBuddy potřebuje 64bitové Windows 10 nebo novější."
LangString NeedsWindows10 ${LANG_POLISH} "BleedBuddy wymaga 64-bitowego systemu Windows 10 lub nowszego."
LangString NeedsWindows10 ${LANG_SLOVAK} "BleedBuddy potrebuje 64-bitový systém Windows 10 alebo novší."

; Lists a file type for BleedBuddy under "Open with".
!macro OpensType extension
  WriteRegStr HKLM "Software\Classes\Applications\${EXE}\SupportedTypes" "${extension}" ""
!macroend

Section "${APP}" ProgramSection
  SectionIn RO
  SetOutPath "$INSTDIR"
  ; An earlier version leaves first, so that none of its files stays behind.
  ${If} ${FileExists} "$INSTDIR\uninstall.exe"
    ExecWait '"$INSTDIR\uninstall.exe" /S _?=$INSTDIR'
  ${EndIf}
  File /r "${STAGE}\*.*"
  File /oname=LICENSE.txt "${ROOT}\LICENSE"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  CreateShortcut "$SMPROGRAMS\${APP}.lnk" "$INSTDIR\${EXE}"

  ; Apps & features
  WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayName" "${APP}"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "Publisher" "${PUBLISHER}"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\${EXE}"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKLM "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegStr HKLM "${UNINSTALL_KEY}" "URLInfoAbout" "https://bleedbuddy.miloslavbrada.cz/"
  WriteRegStr HKLM "${UNINSTALL_KEY}" "HelpLink" "https://github.com/mbrada/BleedBuddy"
  WriteRegDWORD HKLM "${UNINSTALL_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINSTALL_KEY}" "NoRepair" 1
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  WriteRegDWORD HKLM "${UNINSTALL_KEY}" "EstimatedSize" $0

  ; "bleedbuddy" in the Run dialog, and BleedBuddy under "Open with" for pictures.
  WriteRegStr HKLM "${APP_PATH_KEY}" "" "$INSTDIR\${EXE}"
  WriteRegStr HKLM "Software\Classes\Applications\${EXE}" "FriendlyAppName" "${APP}"
  WriteRegStr HKLM "Software\Classes\Applications\${EXE}\shell\open\command" "" '"$INSTDIR\${EXE}" "%1"'
  !insertmacro OpensType ".jpg"
  !insertmacro OpensType ".jpeg"
  !insertmacro OpensType ".png"
  !insertmacro OpensType ".tif"
  !insertmacro OpensType ".tiff"
  !insertmacro OpensType ".webp"
  !insertmacro OpensType ".bmp"
SectionEnd

Section "$(DesktopSection)" DesktopSection
  CreateShortcut "$DESKTOP\${APP}.lnk" "$INSTDIR\${EXE}"
SectionEnd

Section "$(JobsSection)" JobsSection
  WriteRegStr HKLM "Software\Classes\.bbjob" "" "${JOB_TYPE}"
  WriteRegStr HKLM "Software\Classes\.bbjob" "Content Type" "application/x-bleedbuddy-job"
  WriteRegStr HKLM "Software\Classes\${JOB_TYPE}" "" "$(JobType)"
  WriteRegStr HKLM "Software\Classes\${JOB_TYPE}\DefaultIcon" "" "$INSTDIR\${EXE},0"
  WriteRegStr HKLM "Software\Classes\${JOB_TYPE}\shell\open\command" "" '"$INSTDIR\${EXE}" "%1"'
  !insertmacro OpensType ".bbjob"
SectionEnd

Section "-Refresh"
  ; Explorer picks up the new icons and file types.
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd

Section "Uninstall"
  !include "${UNINSTALL_LIST}"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\${APP}.lnk"
  Delete "$DESKTOP\${APP}.lnk"

  DeleteRegKey HKLM "${UNINSTALL_KEY}"
  DeleteRegKey HKLM "${APP_PATH_KEY}"
  DeleteRegKey HKLM "Software\Classes\Applications\${EXE}"
  ReadRegStr $0 HKLM "Software\Classes\.bbjob" ""
  ${If} $0 == "${JOB_TYPE}"
    DeleteRegKey HKLM "Software\Classes\.bbjob"
  ${EndIf}
  DeleteRegKey HKLM "Software\Classes\${JOB_TYPE}"
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd

Function .onInit
  ${IfNot} ${RunningX64}
  ${OrIfNot} ${AtLeastWin10}
    MessageBox MB_ICONSTOP "$(NeedsWindows10)" /SD IDOK
    Abort
  ${EndIf}
  SetRegView 64
  SetShellVarContext all
FunctionEnd

Function un.onInit
  SetRegView 64
  SetShellVarContext all
FunctionEnd

Function RunBleedBuddy
  Exec '"$WINDIR\explorer.exe" "$INSTDIR\${EXE}"'
FunctionEnd
