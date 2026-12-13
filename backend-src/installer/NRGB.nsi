; N/RGB installer - NSIS Modern UI 2 (MUI2), English only.
;
; Packages the standalone Win32 build staged in ..\dist\windows\
; (NRGB.exe + NRGB-core.exe, no Qt, no third-party DLLs). Stage it
; first with build_windows_release.bat (see installer\README.md).
;
; Rules honoured by this script:
;   - Per-user install (%LOCALAPPDATA%\Programs\NRGB), no admin
;     rights. The app saves nrgb-settings.json beside the EXE, so
;     the install folder must be writable by the normal user.
;   - License page comes before the component/directory choices.
;   - Desktop shortcut and "Start with Windows" are optional and
;     OFF by default; nothing turns on by itself after install.
;   - No vendor app (MSI Center, Armoury Crate, iCUE, Synapse, ...)
;     is closed, disabled or uninstalled. There is no process-kill
;     code in this script at all.
;   - No driver, RAM/SMBus backend, PawnIO or admin service is
;     installed. RAM is out of scope.
;   - Uninstall removes only the files this installer put down,
;     its shortcuts and its startup entry. User data beside the
;     EXE (nrgb-settings.json, profiles, logs) is left untouched.
;
; Version: read from the root VERSION file (single source of truth,
; same file CMake reads). Keep that file LF-terminated.
Unicode True
!searchparse /file "..\VERSION" "" APP_VERSION "$\n"

Name "N/RGB"
OutFile "..\dist\NRGB-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\NRGB"
InstallDirRegKey HKCU "Software\NRGB" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
BrandingText "N/RGB by Musa01"
VIProductVersion "${APP_VERSION}.0"
VIAddVersionKey "ProductName" "N/RGB"
VIAddVersionKey "CompanyName" "Musa01"
VIAddVersionKey "LegalCopyright" "Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0."
VIAddVersionKey "FileDescription" "N/RGB Setup - Universal RGB Ecosystem Controller"
VIAddVersionKey "FileVersion" "${APP_VERSION}"
VIAddVersionKey "ProductVersion" "${APP_VERSION}"

!include "MUI2.nsh"
!define MUI_ICON "..\assets\nrgb.ico"
!define MUI_UNICON "..\assets\nrgb.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "..\assets\wizard.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "..\assets\wizard.bmp"
!define MUI_HEADERIMAGE
!define MUI_HEADERIMAGE_BITMAP "..\assets\header.bmp"
!define MUI_HEADERIMAGE_RIGHT
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\NRGB.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Launch N/RGB"
; Launch tick OFF by default: nothing turns on by itself.
!define MUI_FINISHPAGE_RUN_NOTCHECKED
!define MUI_WELCOMEPAGE_TITLE "Welcome to N/RGB Setup"
!define MUI_WELCOMEPAGE_TEXT "N/RGB is a lightweight, offline RGB controller for your motherboard and ARGB headers.$\r$\n$\r$\nHardware colour control is implemented and software-tested, but visual confirmation on real hardware is still pending (UNVERIFIED). See docs\KNOWN-LIMITATIONS.md after installing.$\r$\n$\r$\nMotherboard safety comes first. Nothing turns on by itself after install - the desktop shortcut and startup options are off by default.$\r$\n$\r$\nClick Next to continue."
!define MUI_LICENSEPAGE_TEXT_TOP "Please read the license before choosing any options. N/RGB is free software under GPL-3.0; the copyright notice and credit must be kept."
!define MUI_COMPONENTSPAGE_TEXT_TOP "Choose the optional extras. Both are off by default - tick only what you want."
!define MUI_FINISHPAGE_TITLE "N/RGB is ready"
!define MUI_FINISHPAGE_TEXT "N/RGB has been installed.$\r$\n$\r$\nLighting is applied only to the devices you select. Visual hardware confirmation is still pending with the owner present, so physical colour stays UNVERIFIED until that test."

; Page order: welcome, then the license, then optional components,
; then the install folder. Nothing is chosen before the license.
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "..\LICENSE"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH

!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ; Per-user shortcuts and registry, matching the per-user install.
  SetShellVarContext current
FunctionEnd

Function un.onInit
  SetShellVarContext current
FunctionEnd

Section "N/RGB (required)" SecMain
  SectionIn RO
  SetOutPath "$INSTDIR"
  File "..\dist\windows\NRGB.exe"
  File "..\dist\windows\NRGB-core.exe"
  File "..\LICENSE"
  File "..\VERSION"
  File "..\CHANGELOG.md"
  SetOutPath "$INSTDIR\data"
  File "..\data\device-database.json"
  File "..\data\research-catalog.json"
  File "..\data\asus-motherboards.json"
  SetOutPath "$INSTDIR\docs"
  File "..\docs\USER-MANUAL.md"
  File "..\docs\KNOWN-LIMITATIONS.md"
  File "..\docs\BACKENDS-AND-SDK.md"
  File "..\docs\HARDWARE-MATRIX.md"
  File "..\docs\RELEASE-NOTES-v${APP_VERSION}.md"
  File "..\docs\ASUS-COMPATIBILITY-MATRIX.md"
  File "..\docs\RAM-COMPATIBILITY-MATRIX.md"
  File "..\docs\ASUS-SDK-LICENSING.md"
  File "..\docs\ASUS-SECURITY-PERFORMANCE.md"
  File "..\docs\BENCHMARK-REPORT-v0.14.1.md"
  File "..\docs\ECOSYSTEM-SYNC-REPORT.md"
  File "..\docs\NAVIGATION-RESPONSIVE-FLICKER-v0.14.1.md"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateDirectory "$SMPROGRAMS\N-RGB"
  CreateShortcut "$SMPROGRAMS\N-RGB\N-RGB.lnk" "$INSTDIR\NRGB.exe" "" "$INSTDIR\NRGB.exe" 0
  CreateShortcut "$SMPROGRAMS\N-RGB\Uninstall N-RGB.lnk" "$INSTDIR\Uninstall.exe" "" "$INSTDIR\NRGB.exe" 0
  WriteRegStr HKCU "Software\NRGB" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "DisplayName" "N/RGB"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "DisplayIcon" "$INSTDIR\NRGB.exe"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "DisplayVersion" "${APP_VERSION}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "Publisher" "Musa01"
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "NoRepair" 1
SectionEnd

Section /o "Desktop shortcut" SecDesktop
  CreateShortcut "$DESKTOP\N-RGB.lnk" "$INSTDIR\NRGB.exe" "" "$INSTDIR\NRGB.exe" 0
SectionEnd

Section /o "Start with Windows" SecStartup
  ; Value name and command match what the app itself writes from its
  ; Settings page ("N/RGB", quoted path, --minimized), so the app
  ; toggle and the uninstaller manage the same entry.
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "N/RGB" '"$INSTDIR\NRGB.exe" --minimized'
SectionEnd

LangString DESC_SecMain ${LANG_ENGLISH} "The N/RGB app, Start menu shortcut, license and docs. Required."
LangString DESC_SecDesktop ${LANG_ENGLISH} "Put an N/RGB shortcut on the desktop. Optional, off by default."
LangString DESC_SecStartup ${LANG_ENGLISH} "Open N/RGB automatically when Windows starts, minimized. Optional, off by default."
!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecMain} $(DESC_SecMain)
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} $(DESC_SecDesktop)
  !insertmacro MUI_DESCRIPTION_TEXT ${SecStartup} $(DESC_SecStartup)
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  ; Remove only what this installer created. User data beside the
  ; EXE (nrgb-settings.json and its .bak, profiles, logs) is NOT
  ; deleted; RMDir without /r leaves the folder in place if such
  ; files remain, which is intentional.
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "N/RGB"
  Delete "$DESKTOP\N-RGB.lnk"
  Delete "$SMPROGRAMS\N-RGB\N-RGB.lnk"
  Delete "$SMPROGRAMS\N-RGB\Uninstall N-RGB.lnk"
  RMDir "$SMPROGRAMS\N-RGB"
  Delete "$INSTDIR\NRGB.exe"
  Delete "$INSTDIR\NRGB-core.exe"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\VERSION"
  Delete "$INSTDIR\CHANGELOG.md"
  Delete "$INSTDIR\docs\USER-MANUAL.md"
  Delete "$INSTDIR\docs\KNOWN-LIMITATIONS.md"
  Delete "$INSTDIR\docs\BACKENDS-AND-SDK.md"
  Delete "$INSTDIR\docs\HARDWARE-MATRIX.md"
  Delete "$INSTDIR\docs\RELEASE-NOTES-v${APP_VERSION}.md"
  Delete "$INSTDIR\docs\ASUS-COMPATIBILITY-MATRIX.md"
  Delete "$INSTDIR\docs\RAM-COMPATIBILITY-MATRIX.md"
  Delete "$INSTDIR\docs\ASUS-SDK-LICENSING.md"
  Delete "$INSTDIR\docs\ASUS-SECURITY-PERFORMANCE.md"
  Delete "$INSTDIR\docs\BENCHMARK-REPORT-v0.14.1.md"
  Delete "$INSTDIR\docs\ECOSYSTEM-SYNC-REPORT.md"
  Delete "$INSTDIR\docs\NAVIGATION-RESPONSIVE-FLICKER-v0.14.1.md"
  RMDir "$INSTDIR\docs"
  Delete "$INSTDIR\data\device-database.json"
  Delete "$INSTDIR\data\research-catalog.json"
  Delete "$INSTDIR\data\asus-motherboards.json"
  RMDir "$INSTDIR\data"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB"
  DeleteRegKey HKCU "Software\NRGB"
SectionEnd
