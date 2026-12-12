; N/RGB installer — Inno Setup script (Stage 12 packaging)
; Version 0.4.0 (VERSION file aur CMakeLists.txt se sync rakho)
;
; Build se pehle PC par:
;   1. Qt6/MSVC se Release build banao (docs/DEVELOPER.md)
;   2. build\deploy\ mein NRGB.exe + windeployqt ka output rakho
;   3. Inno Setup 6 se ye script compile karo (installer/README.md)
;
; Qawaid (Dawood / PROJECT-SPEC.md):
;   - Per-user install, admin nahi chahiye
;   - Koi vendor app (MSI Center, Armoury Crate, ...) band/disable/
;     uninstall NAHI hoti — CloseApplications band hai, koi process
;     kill karne wala code is script mein hai hi nahi
;   - Koi RAM/SMBus driver, PawnIO ya admin service install NAHI hoti
;   - Autostart OPTIONAL, checkbox default UNTICK (Dawood ka order):
;     install honay se app khud Windows ke saath start nahi hogi

#define MyAppName "N/RGB"
#define MyAppVersion "0.4.0"
#define MyAppPublisher "N/RGB"
#define MyAppExeName "NRGB.exe"

[Setup]
; AppId kabhi mat badlo — upgrade/uninstall isi se pehchana jata hai
AppId={{7E6AD728-3730-4EDC-966D-CF5280CFA900}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={localappdata}\Programs\NRGB
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
; Per-user install: admin password nahi maanga jayega
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
OutputDir=..\dist
OutputBaseFilename=NRGB-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
; Vendor apps ko haath nahi lagana: koi app band karne ki koshish nahi
CloseApplications=no
RestartApplications=no
UninstallDisplayName={#MyAppName}
UninstallDisplayIcon={app}\{#MyAppExeName}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Desktop par shortcut banao"; \
    GroupDescription: "Shortcuts:"; Flags: unchecked
Name: "autostart"; Description: "Windows ke saath khud start ho, tray mein minimize (optional)"; \
    GroupDescription: "Startup:"; Flags: unchecked

[Files]
; Qt deploy output: NRGB.exe + Qt DLLs/plugins (windeployqt)
Source: "..\build\deploy\*"; DestDir: "{app}"; \
    Flags: ignoreversion recursesubdirs createallsubdirs
; Verified device database (sirf 4 records; research catalog bhi saath)
Source: "..\data\device-database.json"; DestDir: "{app}\data"; Flags: ignoreversion
Source: "..\data\research-catalog.json"; DestDir: "{app}\data"; Flags: ignoreversion
; Docs user ke paas bhi hon
Source: "..\docs\USER-MANUAL.md"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "..\docs\KNOWN-LIMITATIONS.md"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "..\VERSION"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\CHANGELOG.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\{#MyAppName} Uninstall"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; \
    Tasks: desktopicon

[Registry]
; Sirf user checkbox tick kare to registry entry lagegi (--minimized ke
; saath seedha tray mein); default untick hai, uninstall par hat jati hai
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; \
    ValueType: string; ValueName: "N/RGB"; \
    ValueData: """{app}\{#MyAppExeName}"" --minimized"; \
    Flags: uninsdeletevalue; Tasks: autostart

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Abhi {#MyAppName} chalao"; \
    Flags: nowait postinstall skipifsilent unchecked

[UninstallDelete]
; App ki apni bachi hui files saaf karo; user profiles/config ko
; chupke se nahi mitana — wo user ka data hai
Type: files; Name: "{app}\*.log"
