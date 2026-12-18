; N/RGB 2.2 Inno Setup script (Windows x64)
#define MyAppName "N/RGB"
#define MyAppVersion "2.2"
#define MyAppPublisher "Musa01"
#define MyAppExeName "NRGB.exe"
#ifndef PublishDir
  #define PublishDir "..\publish"
#endif
#ifndef OutputDir
  #define OutputDir "..\dist"
#endif

[Setup]
AppId={{8F4E2C1A-9D3B-4B7E-A123-7C9E4F5B2010}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppCopyright=Copyright (C) Dawood Musa
VersionInfoVersion=2.2.0.0
VersionInfoCompany=Musa01
VersionInfoDescription=N/RGB Setup
VersionInfoProductName=N/RGB
VersionInfoProductVersion=2.2.0.0
DefaultDirName={localappdata}\Programs\NRGB
DefaultGroupName=NRGB
DisableProgramGroupPage=yes
OutputDir={#OutputDir}
OutputBaseFilename=NRGB-Setup-2.2-win-x64
SetupIconFile=..\NRGB-WinUI\Assets\icon.ico
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName={#MyAppName} {#MyAppVersion}
LicenseFile=..\LICENSE

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#PublishDir}\*"; DestDir: "{app}"; Excludes: "nrgb-backend.log"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\NRGB"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Uninstall NRGB"; Filename: "{uninstallexe}"
Name: "{autodesktop}\NRGB"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent

