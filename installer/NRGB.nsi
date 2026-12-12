; N/RGB installer — pehla test version. Install/uninstall, Start menu.
Unicode True
Name "N/RGB"
OutFile "..\..\your_files\NRGB-Setup.exe"
InstallDir "$PROGRAMFILES64\NRGB"
RequestExecutionLevel admin
SetCompressor /SOLID lzma

LicenseData "..\LICENSE"
Page license
Page directory
Page instfiles
UninstPage uninstConfirm
UninstPage instfiles

Section "N/RGB" SecMain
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
  CreateShortcut "$SMPROGRAMS\N-RGB\N-RGB.lnk" "$INSTDIR\NRGB.exe"
  CreateShortcut "$SMPROGRAMS\N-RGB\Uninstall N-RGB.lnk" "$INSTDIR\Uninstall.exe"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "DisplayName" "N/RGB"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "UninstallString" "$INSTDIR\Uninstall.exe"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "DisplayVersion" "0.9.0-test"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "Publisher" "Dawood Musa"
SectionEnd

Section "Uninstall"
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
