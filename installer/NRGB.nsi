; N/RGB installer — Modern UI 2 (MUI2), N logo, license page,
; optional desktop shortcut + optional startup (both default OFF),
; clean progress, finish page with "Launch N/RGB" tick.
Unicode True
Name "N/RGB"
OutFile "..\..\your_files\NRGB-Setup.exe"
InstallDir "$PROGRAMFILES64\NRGB"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
BrandingText "N/RGB by Dawood Musa"
VIProductVersion "0.9.0.0"
VIAddVersionKey "ProductName" "N/RGB"
VIAddVersionKey "CompanyName" "Dawood Musa"
VIAddVersionKey "LegalCopyright" "Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0."
VIAddVersionKey "FileDescription" "N/RGB Setup - Universal RGB Ecosystem Controller"
VIAddVersionKey "FileVersion" "0.9.0"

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
!define MUI_WELCOMEPAGE_TITLE "Welcome to N/RGB Setup"
!define MUI_WELCOMEPAGE_TEXT "N/RGB is a lightweight, offline RGB controller for your motherboard and ARGB headers.$\r$\n$\r$\nMotherboard safety comes first. Nothing turns on by itself after install - desktop shortcut and startup are optional and off by default.$\r$\n$\r$\nClick Next to continue."
!define MUI_LICENSEPAGE_TEXT_TOP "Please read the license. N/RGB is free software under GPL-3.0; credit to Dawood Musa is required."
!define MUI_COMPONENTSPAGE_TEXT_TOP "Choose the optional extras. Both are off by default - tick only what you want."
!define MUI_FINISHPAGE_TITLE "N/RGB is ready"
!define MUI_FINISHPAGE_TEXT "N/RGB has been installed.$\r$\n$\r$\nLighting is applied only to the devices you select. Visual hardware confirmation is pending with the owner present."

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

Section "N/RGB (required)" SecMain
  SectionIn RO
  SetOutPath "$INSTDIR"
  File "..\dist\windows\NRGB.exe"
  File "..\dist\windows\NRGB-core.exe"
  SetOutPath "$INSTDIR\data"
  File "..\data\device-database.json"
  File "..\data\research-catalog.json"
  SetOutPath "$INSTDIR"
  File "..\docs\USER-MANUAL.md"
  File "..\docs\KNOWN-LIMITATIONS.md"
  File "..\docs\RELEASE-NOTES-v0.9.0.md"
  File "..\LICENSE"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateDirectory "$SMPROGRAMS\N-RGB"
  CreateShortcut "$SMPROGRAMS\N-RGB\N-RGB.lnk" "$INSTDIR\NRGB.exe" "" "$INSTDIR\NRGB.exe" 0
  CreateShortcut "$SMPROGRAMS\N-RGB\Uninstall N-RGB.lnk" "$INSTDIR\Uninstall.exe" "" "$INSTDIR\NRGB.exe" 0
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "DisplayName" "N/RGB"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "UninstallString" "$INSTDIR\Uninstall.exe"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "DisplayIcon" "$INSTDIR\NRGB.exe"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "DisplayVersion" "0.9.0"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "Publisher" "Dawood Musa"
SectionEnd

Section /o "Desktop shortcut" SecDesktop
  CreateShortcut "$DESKTOP\N-RGB.lnk" "$INSTDIR\NRGB.exe" "" "$INSTDIR\NRGB.exe" 0
SectionEnd

Section /o "Start with Windows" SecStartup
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "NRGB" '"$INSTDIR\NRGB.exe"'
SectionEnd

LangString DESC_SecMain ${LANG_ENGLISH} "The N/RGB app, Start menu shortcut and license. Required."
LangString DESC_SecDesktop ${LANG_ENGLISH} "Put an N/RGB shortcut on the desktop. Optional, off by default."
LangString DESC_SecStartup ${LANG_ENGLISH} "Open N/RGB automatically when Windows starts. Optional, off by default."
!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecMain} $(DESC_SecMain)
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} $(DESC_SecDesktop)
  !insertmacro MUI_DESCRIPTION_TEXT ${SecStartup} $(DESC_SecStartup)
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "NRGB"
  Delete "$DESKTOP\N-RGB.lnk"
  Delete "$SMPROGRAMS\N-RGB\N-RGB.lnk"
  Delete "$SMPROGRAMS\N-RGB\Uninstall N-RGB.lnk"
  RMDir "$SMPROGRAMS\N-RGB"
  Delete "$INSTDIR\NRGB.exe"
  Delete "$INSTDIR\NRGB-core.exe"
  Delete "$INSTDIR\USER-MANUAL.md"
  Delete "$INSTDIR\KNOWN-LIMITATIONS.md"
  Delete "$INSTDIR\RELEASE-NOTES-v0.9.0.md"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\data\device-database.json"
  Delete "$INSTDIR\data\research-catalog.json"
  RMDir "$INSTDIR\data"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB"
SectionEnd
