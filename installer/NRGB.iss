; N/RGB installer - Inno Setup 6 script, English only.
;
; Packages the standalone Win32 build staged in ..\dist\windows\
; (NRGB.exe + NRGB-core.exe, no Qt, no third-party DLLs). Stage it
; first with build_windows_release.bat (see installer\README.md).
; This is the alternative to installer\NRGB.nsi; both package the
; same files the same way. Ship only one of the two installers.
;
; Rules honoured by this script:
;   - Per-user install (%LOCALAPPDATA%\Programs\NRGB), no admin
;     rights. The app saves nrgb-settings.json beside the EXE, so
;     the install folder must be writable by the normal user.
;   - The license page is shown before the task/directory choices.
;   - Desktop shortcut and "Start with Windows" are optional tasks,
;     both UNCHECKED by default; nothing turns on by itself.
;   - No vendor app (MSI Center, Armoury Crate, iCUE, Synapse, ...)
;     is closed, disabled or uninstalled: CloseApplications and
;     RestartApplications are off and there is no process-kill code.
;   - No driver, RAM/SMBus backend, PawnIO or admin service is
;     installed. RAM is out of scope.
;   - Uninstall removes only the files this installer put down,
;     its shortcuts and its startup entry. User data beside the
;     EXE (nrgb-settings.json, profiles, logs) is left untouched:
;     there is deliberately no [UninstallDelete] section.
;
; Version: keep MyAppVersion in sync with the root VERSION file
; (the single source of truth that CMake and the NSIS script read).

#define MyAppName "N/RGB"
#define MyAppVersion "0.11.0"
#define MyAppPublisher "Musa01"
#define MyAppExeName "NRGB.exe"
#define MyAppCoreExeName "NRGB-core.exe"

[Setup]
; Never change AppId - upgrades and uninstall are recognised by it.
AppId={{7E6AD728-3730-4EDC-966D-CF5280CFA900}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppCopyright=Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0.
DefaultDirName={localappdata}\Programs\NRGB
DefaultGroupName=N-RGB
DisableProgramGroupPage=yes
; Per-user install: no administrator password is requested, and no
; override dialog offers an admin install - per-user only, always.
PrivilegesRequired=lowest
OutputDir=..\dist
OutputBaseFilename=NRGB-Setup-Inno
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
SetupIconFile=..\assets\nrgb.ico
WizardImageFile=..\assets\wizard.bmp
WizardSmallImageFile=..\assets\header.bmp
; License page before any optional choices are offered.
LicenseFile=..\LICENSE
; Never close or restart any application - vendor RGB apps included.
; Close N/RGB yourself before upgrading if it is running.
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
Name: "desktopicon"; Description: "Create a desktop shortcut"; \
    GroupDescription: "Shortcuts:"; Flags: unchecked
Name: "autostart"; Description: "Start with Windows, minimized (optional)"; \
    GroupDescription: "Startup:"; Flags: unchecked

[Files]
; Standalone Win32 build staged by build_windows_release.bat.
Source: "..\dist\windows\{#MyAppExeName}"; DestDir: "{app}"; \
    Flags: ignoreversion
Source: "..\dist\windows\{#MyAppCoreExeName}"; DestDir: "{app}"; \
    Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\VERSION"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\CHANGELOG.md"; DestDir: "{app}"; Flags: ignoreversion
; Device database (4 verified records + identification records)
; and the research catalog. Identification is not support.
Source: "..\data\device-database.json"; DestDir: "{app}\data"; \
    Flags: ignoreversion
Source: "..\data\research-catalog.json"; DestDir: "{app}\data"; \
    Flags: ignoreversion
; Docs shipped with the app.
Source: "..\docs\USER-MANUAL.md"; DestDir: "{app}\docs"; \
    Flags: ignoreversion
Source: "..\docs\KNOWN-LIMITATIONS.md"; DestDir: "{app}\docs"; \
    Flags: ignoreversion
Source: "..\docs\BACKENDS-AND-SDK.md"; DestDir: "{app}\docs"; \
    Flags: ignoreversion
Source: "..\docs\HARDWARE-MATRIX.md"; DestDir: "{app}\docs"; \
    Flags: ignoreversion
Source: "..\docs\RELEASE-NOTES-v{#MyAppVersion}.md"; \
    DestDir: "{app}\docs"; Flags: ignoreversion

[Icons]
Name: "{group}\N-RGB"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Uninstall N-RGB"; Filename: "{uninstallexe}"
Name: "{autodesktop}\N-RGB"; Filename: "{app}\{#MyAppExeName}"; \
    Tasks: desktopicon

[Registry]
; Only when the user ticks the autostart task (unchecked by
; default). Value name and command match what the app itself
; writes from its Settings page ("N/RGB", quoted path,
; --minimized), so the app toggle and the uninstaller manage the
; same entry; uninstall removes it (uninsdeletevalue).
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; \
    ValueType: string; ValueName: "N/RGB"; \
    ValueData: """{app}\{#MyAppExeName}"" --minimized"; \
    Flags: uninsdeletevalue; Tasks: autostart

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Launch {#MyAppName} now"; \
    Flags: nowait postinstall skipifsilent unchecked

; No [UninstallDelete] on purpose: settings, profiles and logs the
; user created beside the EXE are user data and survive uninstall.
; Delete the install folder by hand if you want them gone too.
