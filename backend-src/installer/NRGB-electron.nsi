Unicode True
Name "N/RGB"
OutFile "/home/hatch/workspace/nrgb-electron/project/dist/NRGB-Setup-1.3.0.exe"
InstallDir "$LOCALAPPDATA\Programs\NRGB"
InstallDirRegKey HKCU "Software\NRGB" "InstallDir"
RequestExecutionLevel user
SetCompressor lzma
VIProductVersion "1.3.0.0"
VIAddVersionKey "ProductName" "N/RGB"
VIAddVersionKey "FileVersion" "1.3.0"
VIAddVersionKey "CompanyName" "Musa01"
VIAddVersionKey "LegalCopyright" "Copyright (c) Dawood Musa"
Page directory
Page instfiles
UninstPage uninstConfirm
UninstPage instfiles
Section "Install"
  SetOutPath "$INSTDIR"
  File /r "/home/hatch/workspace/nrgb-electron/project/dist/win-unpacked/*.*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKCU "Software\NRGB" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "DisplayName" "N/RGB"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "UninstallString" "$INSTDIR\Uninstall.exe"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "DisplayVersion" "1.3.0"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB" "Publisher" "Musa01"
  CreateShortcut "$DESKTOP\N-RGB.lnk" "$INSTDIR\NRGB.exe"
  CreateDirectory "$SMPROGRAMS\N-RGB"
  CreateShortcut "$SMPROGRAMS\N-RGB\N-RGB.lnk" "$INSTDIR\NRGB.exe"
  CreateShortcut "$SMPROGRAMS\N-RGB\Uninstall.lnk" "$INSTDIR\Uninstall.exe"
SectionEnd
Section "Uninstall"
  RMDir /r "$INSTDIR"
  Delete "$DESKTOP\N-RGB.lnk"
  RMDir /r "$SMPROGRAMS\N-RGB"
  DeleteRegKey HKCU "Software\NRGB"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\NRGB"
SectionEnd
